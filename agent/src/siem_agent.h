#ifndef SIEM_AGENT_H
#define SIEM_AGENT_H

#include "siem_agent_types.h"
#include "log_collector.h"
#include <string>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <thread>
#include <vector>

class PersistentBuffer;
class DBClient;
class EventProcessor;

class SIEMAgent {
private:
    AgentConfig config;
    std::atomic<bool> running;
    EventProcessor* processor;
    PersistentBuffer* buffer;
    DBClient* db_client;
    Vector<LogCollector*> collectors;
    std::thread monitor_thread;
    std::thread sender_thread;
    std::condition_variable cv;
    std::mutex cv_mutex;
    bool stop_requested;

public:
    SIEMAgent(const std::string& config_path);
    ~SIEMAgent();

    bool start();
    void stop();
    void run();

private:
    void initializeCollectors();
    bool connectToDB();
    DBResponse sendEventsToDB(const Vector<SecurityEvent>& events);
    void logMessage(const std::string& message, const std::string& level = "INFO");
    void monitoringLoop();
    void sendingLoop();
    void handleLogRotation(const std::string& source_name);
};

#endif