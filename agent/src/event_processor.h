#ifndef EVENT_PROCESSOR_H
#define EVENT_PROCESSOR_H

#include <string>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <thread>
#include <cstdint>
#include "hash_map.h"
#include "vector.h"

struct SecurityEvent;
std::string generateEventId(const SecurityEvent& event);

class EventProcessor {
private:
    Vector<std::string> exclude_patterns;
    void processAuditdDetails(const std::string& log_line, SecurityEvent& event);
    void processSyslogDetails(const std::string& log_line, SecurityEvent& event);
    void processBashHistoryDetails(const std::string& log_line,
                                   SecurityEvent& event,
                                   const std::string& username);

public:
    EventProcessor(const Vector<std::string>& filters);

    SecurityEvent processLogLine(const std::string& source,
                               const std::string& log_line,
                               const std::string& agent_id);

    SecurityEvent processEvent(SecurityEvent& base_event,
                              const std::string& log_line,
                              const std::string& agent_id);

    SecurityEvent processAuditdLog(const std::string& log_line, const std::string& agent_id);
    SecurityEvent processSyslog(const std::string& log_line, const std::string& agent_id);
    SecurityEvent processBashHistory(const std::string& log_line, const std::string& agent_id,
                                   const std::string& username);
    std::string normalizeTimestamp(const std::string& timestamp);
    void testParsing();
    void validateEvent(const SecurityEvent& event, const std::string& context = "");

private:
    bool shouldExclude(const std::string& log_line);
    std::string determineEventType(const std::string& source, const std::string& log_line);
    std::string determineSeverity(const std::string& event_type, const std::string& log_line);
    std::string extractUser(const std::string& log_line);
    std::string extractProcess(const std::string& log_line);
    std::string extractCommand(const std::string& log_line);
    std::string extractAuditdField(const std::string& log_line, const std::string& field);
    std::string extractSyslogUser(const std::string& log_line);
    std::string validateAndFixUsername(const std::string& username, const std::string& log_line);
    std::string extractTimestampFromLog(const std::string& source, const std::string& log_line);
    bool isTimestampOrInvalidUsername(const std::string& str);
    std::string decodeProctitle(const std::string& proctitle);
    std::string extractExecveCommand(const std::string& log_line);
};

#endif