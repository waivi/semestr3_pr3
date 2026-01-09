#include "siem_agent.h"
#include "event_utils.h"
#include "event_processor.h"
#include "persistent_buffer.h"
#include "inotify_wrapper.h"
#include "../../include/client.h"
#include <fstream>
#include <iostream>
#include <sstream>
#include <chrono>
#include <thread>
#include <iomanip>
#include <csignal>
#include <atomic>

using namespace std;

atomic<bool> global_running{true};

void signal_handler(int signal) {
    if (signal == SIGINT || signal == SIGTERM) {
        cout << "\nSignal " << signal << " received, shutting down gracefully..." << endl;
        global_running = false;
    }
}

DBResponse sendDBRequest(DBClient* db_client, const string& database, 
                         const string& collection, const Vector<SecurityEvent>& events) {
    DBResponse response;
    response.status = "error";
    response.count = 0;
    response.message = "Not implemented";
    
    if (!db_client || !db_client->isConnected()) {
        response.message = "DB client not connected";
        return response;
    }
    
    db_client->setDatabase(database);
    
    size_t success_count = 0;
    for (size_t i = 0; i < events.size(); ++i) {
        string event_json = events[i].toJson();
        if (db_client->insert(collection, event_json)) {
            success_count++;
        }
    }
    
    if (success_count > 0) {
        response.status = "success";
        response.count = success_count;
        response.message = "Sent " + to_string(success_count) + " events";
    } else {
        response.message = "Failed to send any events";
    }
    
    return response;
}

void setupSignalHandlers() {
    struct sigaction sa;
    sa.sa_handler = signal_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGTERM, &sa, nullptr);
    signal(SIGPIPE, SIG_IGN);
}

SIEMAgent::SIEMAgent(const string& config_path)
    : config(AgentConfig::loadFromFile(config_path)),
      running(false),
      stop_requested(false) {

    cout << "---------SIEMAgent Constructor---------" << endl;
    cout << "Agent ID: " << config.agent_id << endl;

    config.batch_size = 50;
    config.send_interval = 2;
    config.max_buffer_size = 5000;

    processor = new EventProcessor(config.exclude_patterns);
    buffer = new PersistentBuffer(config.max_buffer_size, config.persistent_buffer_path);
    db_client = new DBClient(config.server_host, config.server_port);

    cout << "Adjusted settings: batch_size=" << config.batch_size
         << ", send_interval=" << config.send_interval << endl;

    cout << "Enabled sources from config:" << endl;
    for (size_t i = 0; i < config.enabled_sources.size(); i++) {
        string path;
        if (config.source_paths.get(config.enabled_sources[i], path)) {
            cout << "  - " << config.enabled_sources[i] << ": " << path << endl;
        }
    }

    setupSignalHandlers();
    initializeCollectors();
    cout << "---------SIEMAgent Constructor Complete---------" << endl;
}

SIEMAgent::~SIEMAgent() {
    cout << "---------SIEMAgent Destructor---------" << endl;
    
    if (running) {
        stop();
    }
    
    delete processor;
    delete buffer;
    delete db_client;
    
    for (size_t i = 0; i < collectors.size(); i++) {
        delete collectors[i];
    }
    
    cout << "---------SIEMAgent Destroyed---------" << endl;
}

void SIEMAgent::initializeCollectors() {
    cout << "---------initializeCollectors()---------" << endl;
    cout << "Enabled sources: " << config.enabled_sources.size() << endl;

    for (size_t i = 0; i < config.enabled_sources.size(); i++) {
        string source_name = config.enabled_sources[i];
        string source_path;

        if (config.source_paths.get(source_name, source_path)) {
            cout << "  Source " << i << ": " << source_name << " -> " << source_path << endl;

            if (source_path.find('*') == string::npos) {
                ifstream test_file(source_path);
                if (test_file.is_open()) {
                    cout << "    File exists: YES" << endl;
                    test_file.close();
                } else {
                    cout << "    File exists: NO (will monitor for creation)" << endl;
                }
            }

            LogCollector* collector = new LogCollector(source_name, source_path);
            collectors.push_back(collector);
        } else {
            cout << "  ERROR: No path found for source: " << source_name << endl;
        }
    }

    cout << "Total collectors created: " << collectors.size() << endl;
    cout << "---------initializeCollectors() Complete---------" << endl;
}

bool SIEMAgent::connectToDB() {
    cout << "---------connectToDB()---------" << endl;
    cout << "Connecting to " << config.server_host << ":" << config.server_port << endl;

    bool connected = db_client->connect(config.database);
    if (connected) {
        cout << "DB connection SUCCESS" << endl;
    } else {
        cout << "DB connection FAILED" << endl;
    }

    return connected;
}

DBResponse SIEMAgent::sendEventsToDB(const Vector<SecurityEvent>& events) {
    DBResponse response;
    response.status = "error";
    response.count = 0;
    
    if (events.empty()) {
        response.message = "No events to send";
        return response;
    }
    
    cout << "Sending " << events.size() << " events to DB" << endl;
    
    response = sendDBRequest(db_client, config.database, config.collection, events);
    
    if (response.status == "success") {
        logMessage("Successfully sent " + to_string(response.count) + " events to DB");
    } else {
        logMessage("Failed to send events: " + response.message, "ERROR");
        buffer->addEvents(events);
    }
    
    return response;
}

void SIEMAgent::logMessage(const string& message, const string& level) {
    time_t now = time(nullptr);
    char time_buf[100];
    strftime(time_buf, sizeof(time_buf), "%Y-%m-%d %H:%M:%S", localtime(&now));

    string log_entry = string(time_buf) + " [" + level + "] " + message;

    cout << log_entry << endl;

    ofstream log_file(config.log_file, ios::app);
    if (log_file.is_open()) {
        log_file << log_entry << endl;
        log_file.close();
    }
}

bool SIEMAgent::start() {
    cout << "---------SIEMAgent::start()---------" << endl;
    logMessage("Starting SIEM Agent: " + config.agent_id);

    if (!connectToDB()) {
        logMessage("DB connect failed", "ERROR");
        cout << "---------SIEMAgent::start() FAILED---------" << endl;
        return false;
    }

    logMessage("DB connected");
    running = true;

    monitor_thread = thread(&SIEMAgent::monitoringLoop, this);
    sender_thread = thread(&SIEMAgent::sendingLoop, this);

    cout << "---------SIEMAgent::start() SUCCESS---------" << endl;
    return true;
}

void SIEMAgent::stop() {
    if (stop_requested) return;
    stop_requested = true;
    
    cout << "---------SIEMAgent::stop()---------" << endl;
    logMessage("Stopping SIEM Agent gracefully");
    
    running = false;
    
    if (monitor_thread.joinable()) {
        monitor_thread.join();
    }
    
    if (sender_thread.joinable()) {
        sender_thread.join();
    }
    
    cout << "Threads joined, disconnecting DB..." << endl;
    db_client->disconnect();
    
    if (!collectors.empty() && collectors[0]) {
        collectors[0]->savePosition();
    }
    
    cout << "---------SIEMAgent::stop() Complete---------" << endl;
}

void SIEMAgent::run() {
    if (!running) {
        logMessage("Agent not started", "ERROR");
        return;
    }

    cout << "---------SIEMAgent::run() Started---------" << endl;
    cout << "Number of collectors: " << collectors.size() << endl;
    cout << "Send interval: " << config.send_interval << " seconds" << endl;
    cout << "Batch size: " << config.batch_size << endl;
    cout << "Max buffer size: " << config.max_buffer_size << endl;

    logMessage("SIEM Agent running");

    while (running && global_running && !stop_requested) {
        this_thread::sleep_for(chrono::seconds(1));

        static int counter = 0;
        if (++counter % 30 == 0) {
            logMessage("Agent status: buffer size = " + to_string(buffer->size()) +
                      ", running = " + (running ? "yes" : "no"));
        }
    }

    cout << "---------SIEMAgent::run() Ended---------" << endl;
}

void SIEMAgent::monitoringLoop() {
    cout << "Monitoring loop started" << endl;

    InotifyWrapper inotify;

    for (size_t i = 0; i < collectors.size(); i++) {
        string path;
        if (config.source_paths.get(collectors[i]->getSourceName(), path)) {
            if (path.find('*') == string::npos) {
                inotify.addWatch(path, IN_MODIFY | IN_CREATE);
            }
        }
    }

    auto last_collection_time = chrono::steady_clock::now();

    while (running && global_running && !stop_requested) {
        auto events = inotify.readEvents(1000);

        if (!events.empty()) {
            cout << "Inotify detected " << events.size() << " changes" << endl;
        }

        auto now = chrono::steady_clock::now();
        if (!events.empty() ||
            chrono::duration_cast<chrono::seconds>(now - last_collection_time).count() >= 10) {

            cout << "Collecting logs..." << endl;

            for (size_t i = 0; i < collectors.size(); i++) {
                Vector<SecurityEvent> raw_events = collectors[i]->collectNewEvents();
                cout << "Collected " << raw_events.size() << " raw events from "
                     << collectors[i]->getSourceName() << endl;

                for (size_t j = 0; j < raw_events.size(); j++) {
                    SecurityEvent processed = processor->processEvent(
                        raw_events[j],
                        raw_events[j].raw_log,
                        config.agent_id
                    );

                    if (!processed.source.empty()) {
                        if (processed.timestamp.empty()) {
                            auto now = chrono::system_clock::now();
                            auto time_t_now = chrono::system_clock::to_time_t(now);
                            stringstream ss;
                            ss << put_time(gmtime(&time_t_now), "%Y-%m-%dT%H:%M:%SZ");
                            processed.timestamp = ss.str();
                        }

                        buffer->addEvent(processed);
                    }
                }

                if (!raw_events.empty()) {
                    logMessage("Collected " + to_string(raw_events.size()) +
                              " events from " + collectors[i]->getSourceName());
                }
            }

            last_collection_time = now;
        }

        this_thread::sleep_for(chrono::milliseconds(100));
    }

    cout << "Monitoring loop ended" << endl;
}

void SIEMAgent::sendingLoop() {
    cout << "Sending loop started" << endl;

    while (running && global_running && !stop_requested) {
        size_t current_size = buffer->size();

        if (current_size > 0) {
            if (db_client->isConnected()) {
                cout << "[SENDING] Connection OK" << endl;
            } else {
                if (!connectToDB()) {
                    cout << "[SENDING] Reconnect failed, waiting..." << endl;
                    this_thread::sleep_for(chrono::seconds(5));
                    continue;
                }
            }

            size_t batch_size = min((size_t)500, current_size);
            Vector<SecurityEvent> to_send = buffer->getBatch(batch_size);

            if (!to_send.empty()) {
                sendEventsToDB(to_send);
            }
        }

        this_thread::sleep_for(chrono::milliseconds(500));
    }

    cout << "Sending loop ended" << endl;
}