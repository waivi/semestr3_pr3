#ifndef SERVER_H
#define SERVER_H

#include <string>
#include <atomic>
#include <thread>
#include <vector>
#include <mutex>
#include <unordered_map>
#include <nlohmann/json.hpp>

#include "database.h"

using Document = nlohmann::json;

class DatabaseManager {
public:
    ~DatabaseManager();
    
    Database* getDatabase(const std::string& db_name);
    void closeDatabase(const std::string& db_name);
    
private:
    std::mutex db_mutex;
    std::unordered_map<std::string, Database*> databases;
};

class RequestProcessor {
public:
    RequestProcessor(DatabaseManager& manager) : db_manager(manager) {}
    
    std::string processRequest(const std::string& request_json);
    
private:
    DatabaseManager& db_manager;
    
    std::string handleInsert(const Document& request);
    std::string handleFind(const Document& request);
    std::string handleDelete(const Document& request);
    std::string handleError(const std::string& message);
};

class ConnectionHandler {
public:
    ConnectionHandler(int socket, DatabaseManager& manager, std::atomic<bool>& run_flag, int timeout_seconds = 30);
    void operator()();
    
private:
    int client_socket;
    DatabaseManager& db_manager;
    std::atomic<bool>& running;
    int timeout_seconds;
};

class DBServer {
public:
    DBServer(int port = 8080, int client_timeout = 30);
    ~DBServer();
    
    void run();
    void stop();
    void setClientTimeout(int seconds);
    
private:
    int server_port;
    int client_timeout;
    std::atomic<bool> running;
    std::vector<std::thread> worker_threads;
    DatabaseManager db_manager;
    
    void acceptConnections(int server_socket);
};

#endif 