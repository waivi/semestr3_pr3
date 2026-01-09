#ifndef LOG_COLLECTOR_H
#define LOG_COLLECTOR_H

#include "siem_agent_types.h"
#include <string>

class LogCollector {
private:
    std::string source_name;
    std::string log_path;
    std::string pattern;
    int inotify_fd;
    int watch_fd;
    static HashMap<std::string, size_t> file_positions;
    static HashMap<std::string, std::string> file_inodes; 

public:
    LogCollector(const std::string& name, const std::string& path, const std::string& pattern = "");
    ~LogCollector();

    Vector<SecurityEvent> collectNewEvents();
    bool setupInotify();
    std::string extractUsernameFromPath(const std::string& path);
    bool checkForChanges();
    std::string getSourceName() const { return source_name; }
    
    bool savePosition();

private:
    bool loadPosition();
    Vector<SecurityEvent> readFromSpecificPath(const std::string& specific_path);
    Vector<std::string> expandPathPattern();
    bool handleFileRotation(const std::string& path); 
    void updateFilePosition(const std::string& path, size_t position); 
};

#endif