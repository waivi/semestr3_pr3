#include "event_utils.h"
#include "JsonParser.h"
#include <fstream>
#include <iostream>
#include <sstream>
#include <iomanip>
#include <unistd.h>
#include <pwd.h>
#include <sys/stat.h>
#include <dirent.h>
#include <cstring>

using namespace std;

string getHostname() {
    char hostname[256];
    if (gethostname(hostname, sizeof(hostname)) == 0) {
        return string(hostname);
    }
    return "unknown";
}

string formatTimestamp(time_t time) {
    struct tm* gm_time = gmtime(&time);
    char timestamp_buffer[100];
    strftime(timestamp_buffer, sizeof(timestamp_buffer), "%Y-%m-%dT%H:%M:%SZ", gm_time);
    return string(timestamp_buffer);
}

string SecurityEvent::toJson() const {
    ostringstream json;
    json << "{";

    auto addField = [&json](const string& name, const string& value, bool first = false) {
        if (!first) json << ",";

        string escaped;
        for (char c : value) {
            if (c == '"') {
                escaped += "\\\"";
            } else if (c == '\\') {
                escaped += "\\\\";
            } else if (c == '\n') {
                escaped += "\\n";
            } else if (c == '\r') {
                escaped += "\\r";
            } else if (c == '\t') {
                escaped += "\\t";
            } else if (c >= 0 && c < 32) {
                continue;
            } else {
                escaped += c;
            }
        }

        json << "\"" << name << "\":\"" << escaped << "\"";
    };

    addField("timestamp", timestamp, true);
    addField("hostname", hostname);
    addField("source", source);
    addField("event_type", event_type);
    addField("severity", severity);
    addField("user", user);
    addField("process", process);
    addField("command", command);
    addField("raw_log", raw_log);
    addField("agent_id", agent_id);

    json << "}";

    string result = json.str();
    int quote_count = 0;
    for (char c : result) {
        if (c == '"') quote_count++;
    }

    if (quote_count % 2 != 0) {
        cerr << "WARNING: Unbalanced quotes in JSON: " << quote_count << endl;
        if (quote_count % 2 != 0) {
            result += "\"";
        }
    }

    return result;
}

HashMap<string, string> SecurityEvent::toHashMap() const {
    HashMap<string, string> map;

    map.put("timestamp", timestamp);
    map.put("hostname", hostname);
    map.put("source", source);
    map.put("event_type", event_type);
    map.put("severity", severity);
    map.put("user", user);
    map.put("process", process);
    map.put("command", command);
    map.put("raw_log", raw_log);
    map.put("agent_id", agent_id);

    return map;
}

AgentConfig AgentConfig::loadFromFile(const string& config_path) {
    AgentConfig config;

    config.server_host = "127.0.0.1";
    config.server_port = 8080;
    config.database = "security_db";
    config.collection = "security_events";
    config.agent_id = "agent-" + getHostname() + "-01";
    config.log_file = "/var/log/siem_agent.log";
    config.send_interval = 30;
    config.batch_size = 100;
    config.max_buffer_size = 1000;
    config.persistent_buffer_path = "/var/lib/siem_agent/buffer";

    JsonParser parser;

    ifstream config_file(config_path);
    if (config_file.is_open()) {
        cout << "Loading config from: " << config_path << endl;
        stringstream buffer;
        buffer << config_file.rdbuf();
        string json_content = buffer.str();
        config_file.close();

        if (!json_content.empty()) {
            try {
                HashMap<string, string> config_map = parser.parse(json_content);

                string server_str;
                if (config_map.get("server", server_str)) {
                    HashMap<string, string> server_map = parser.parse(server_str);

                    string value;
                    if (server_map.get("host", value)) {
                        config.server_host = value;
                    }

                    if (server_map.get("port", value)) {
                        try {
                            config.server_port = stoi(value);
                        } catch (...) {
                            cerr << "WARNING: Invalid port, using default" << endl;
                        }
                    }
                }

                string agent_str;
                if (config_map.get("agent", agent_str)) {
                    HashMap<string, string> agent_map = parser.parse(agent_str);

                    string value;
                    if (agent_map.get("id", value)) {
                        config.agent_id = value;
                    }
                }

                string sender_str;
                if (config_map.get("sender", sender_str)) {
                    HashMap<string, string> sender_map = parser.parse(sender_str);

                    string value;
                    if (sender_map.get("batch_size", value)) {
                        try {
                            config.batch_size = stoi(value);
                        } catch (...) {
                            cerr << "WARNING: Invalid batch_size, using default" << endl;
                        }
                    }

                    if (sender_map.get("send_interval", value)) {
                        try {
                            config.send_interval = stoi(value);
                        } catch (...) {
                            cerr << "WARNING: Invalid send_interval, using default" << endl;
                        }
                    }
                }

                string buffer_str;
                if (config_map.get("buffer", buffer_str)) {
                    HashMap<string, string> buffer_map = parser.parse(buffer_str);

                    string value;
                    if (buffer_map.get("max_memory_events", value)) {
                        try {
                            config.max_buffer_size = stoi(value);
                        } catch (...) {
                            cerr << "WARNING: Invalid max_buffer_size, using default" << endl;
                        }
                    }

                    if (buffer_map.get("disk_path", value)) {
                        config.persistent_buffer_path = value;
                    }
                }

                string sources_str;
                if (config_map.get("sources", sources_str)) {
                    cout << "Parsing sources array..." << endl;

                    Vector<HashMap<string, string>> sources_array = parser.parseArray(sources_str);

                    for (size_t i = 0; i < sources_array.size(); i++) {
                        HashMap<string, string> source_obj = sources_array[i];

                        string name, enabled_str;
                        if (source_obj.get("name", name)) {
                            bool enabled = true;
                            if (source_obj.get("enabled", enabled_str)) {
                                enabled = (enabled_str == "true");
                            }

                            if (enabled) {
                                config.enabled_sources.push_back(name);
                                cout << "  Added source: " << name << endl;

                                string path, path_pattern;
                                if (source_obj.get("path", path)) {
                                    config.source_paths.put(name, path);
                                    cout << "    Path: " << path << endl;
                                }
                                else if (source_obj.get("path_pattern", path_pattern)) {
                                    config.source_paths.put(name, path_pattern);
                                    cout << "    Path pattern: " << path_pattern << endl;

                                    if (name == "bash_history") {
                                        string users_str;
                                        if (source_obj.get("users", users_str)) {
                                            Vector<HashMap<string, string>> users_array = parser.parseArray(users_str);

                                            for (size_t j = 0; j < users_array.size(); j++) {
                                                HashMap<string, string> user_obj = users_array[j];
                                                auto items = user_obj.items();
                                                if (!items.empty()) {
                                                    string user = items[0].first;

                                                    string actual_path = path_pattern;
                                                    size_t pos = actual_path.find("{USER}");
                                                    if (pos != string::npos) {
                                                        actual_path.replace(pos, 6, user);
                                                    }

                                                    ifstream test_file(actual_path);
                                                    if (test_file.is_open()) {
                                                        config.source_paths.put(name + "_" + user, actual_path);
                                                        cout << "      User " << user << ": " << actual_path << " [EXISTS]" << endl;
                                                        test_file.close();
                                                    } else {
                                                        cout << "      User " << user << ": " << actual_path << " [NOT FOUND]" << endl;
                                                    }
                                                }
                                            }
                                        } else {
                                            config.source_paths.put(name, path_pattern);
                                        }
                                    } else {
                                        config.source_paths.put(name, path_pattern);
                                    }
                                }
                            }
                        }
                    }
                }

                cout << "\nConfig loaded successfully:" << endl;
                cout << "  Agent ID: " << config.agent_id << endl;
                cout << "  Server: " << config.server_host << ":" << config.server_port << endl;
                cout << "  Database: " << config.database << "." << config.collection << endl;
                cout << "  Sources found: " << config.enabled_sources.size() << endl;
                cout << "  Source paths in map: " << config.source_paths.size() << endl;

                auto path_items = config.source_paths.items();
                for (size_t i = 0; i < path_items.size(); i++) {
                    cout << "    " << path_items[i].first << " -> " << path_items[i].second << endl;
                }

            } catch (const exception& e) {
                cerr << "Config parse error: " << e.what() << endl;
                cerr << "Using default configuration" << endl;
            }
        }
    } else {
        cerr << "WARNING: Cannot open config file '" << config_path << "', using defaults" << endl;
    }

    if (config.enabled_sources.empty()) {
        cout << "No sources configured, using defaults" << endl;
        config.enabled_sources.push_back("auditd");
        config.enabled_sources.push_back("syslog");
        config.enabled_sources.push_back("auth");

        config.source_paths.put("auditd", "/var/log/audit/audit.log");
        config.source_paths.put("syslog", "/var/log/syslog");
        config.source_paths.put("auth", "/var/log/auth.log");
    }

    return config;
}