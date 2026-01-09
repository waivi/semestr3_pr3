#ifndef SIEM_AGENT_TYPES_H
#define SIEM_AGENT_TYPES_H

#include <string>
#include "hash_map.h"
#include "vector.h"

struct DBResponse {
    std::string status;
    std::string message;
    size_t count;
};

struct AgentConfig {
    std::string server_host;
    int server_port;
    std::string database;
    std::string collection;
    std::string agent_id;
    std::string log_file;
    int send_interval;
    int batch_size;
    int max_buffer_size;
    Vector<std::string> enabled_sources;
    HashMap<std::string, std::string> source_paths;
    Vector<std::string> exclude_patterns;
    std::string persistent_buffer_path;

    static AgentConfig loadFromFile(const std::string& config_path);
};

struct SecurityEvent {
    std::string timestamp;
    std::string hostname;
    std::string source;
    std::string event_type;
    std::string severity;
    std::string user;
    std::string process;
    std::string command;
    std::string raw_log;
    std::string agent_id;

    std::string toJson() const;
    HashMap<std::string, std::string> toHashMap() const;
};

#endif