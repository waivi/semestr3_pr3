#include "server.h"
#include <iostream>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cstring>

DatabaseManager::~DatabaseManager() {
    std::lock_guard<std::mutex> lock(db_mutex);
    for (auto& pair : databases) {
        delete pair.second;
    }
}

Database* DatabaseManager::getDatabase(const std::string& db_name) {
    std::lock_guard<std::mutex> lock(db_mutex);
    
    auto it = databases.find(db_name);
    if (it != databases.end()) {
        return it->second;
    }
    
    Database* db = new Database(db_name);
    databases[db_name] = db;
    return db;
}

void DatabaseManager::closeDatabase(const std::string& db_name) {
    std::lock_guard<std::mutex> lock(db_mutex);
    
    auto it = databases.find(db_name);
    if (it != databases.end()) {
        delete it->second;
        databases.erase(it);
    }
}

std::string RequestProcessor::processRequest(const std::string& request_json) {
    try {
        nlohmann::json request = nlohmann::json::parse(request_json);
        
        if (!request.contains("database") || !request.contains("operation")) {
            return handleError("Invalid request format: missing required fields");
        }
        
        std::string operation = request["operation"];
        
        if (operation == "insert") {
            return handleInsert(request);
        } else if (operation == "find") {
            return handleFind(request);
        } else if (operation == "delete") {
            return handleDelete(request);
        } else {
            return handleError("Unknown operation: " + operation);
        }
        
    } catch (const std::exception& e) {
        return handleError(std::string("JSON parsing error: ") + e.what());
    }
}

std::string RequestProcessor::handleInsert(const nlohmann::json& request) {
    std::string db_name = request["database"];
    Database* db = db_manager.getDatabase(db_name);
    
    if (!request.contains("data")) {
        return handleError("Insert operation requires 'data' field");
    }
    
    nlohmann::json response;
    size_t inserted_count = 0;
    
    for (const auto& doc : request["data"]) {
        DocumentWrapper wrapper(doc);
        std::string collection = request.value("collection", "default");
        Collection& coll = db->getCollection(collection);
        
        if (coll.insert(wrapper)) {
            inserted_count++;
        }
    }
    
    response["status"] = "success";
    response["message"] = "Inserted " + std::to_string(inserted_count) + " documents";
    response["count"] = inserted_count;
    
    return response.dump();
}

std::string RequestProcessor::handleFind(const nlohmann::json& request) {
    std::string db_name = request["database"];
    Database* db = db_manager.getDatabase(db_name);
    
    std::string collection = request.value("collection", "default");
    Collection& coll = db->getCollection(collection);
    
    Vector<DocumentWrapper> results;
    
    if (request.contains("query")) {
        std::string query_json = request["query"].dump();
        results = coll.find(query_json);
    } else {
        results = coll.findAll();
    }
    
    nlohmann::json response;
    response["status"] = "success";
    response["message"] = "Fetched " + std::to_string(results.size()) + " documents from " + db_name;
    response["count"] = results.size();
    
    nlohmann::json data_array = nlohmann::json::array();
    for (size_t i = 0; i < results.size(); ++i) {
        data_array.push_back(results[i].getRawDocument());
    }
    response["data"] = data_array;
    
    return response.dump();
}

std::string RequestProcessor::handleDelete(const nlohmann::json& request) {
    std::string db_name = request["database"];
    Database* db = db_manager.getDatabase(db_name);
    
    std::string collection = request.value("collection", "default");
    Collection& coll = db->getCollection(collection);
    
    if (!request.contains("query")) {
        return handleError("Delete operation requires 'query' field");
    }
    
    std::string query_json = request["query"].dump();
    size_t deleted_count = coll.remove(query_json);
    
    nlohmann::json response;
    response["status"] = "success";
    response["message"] = "Deleted " + std::to_string(deleted_count) + " documents";
    response["count"] = deleted_count;
    
    return response.dump();
}

std::string RequestProcessor::handleError(const std::string& message) {
    nlohmann::json response;
    response["status"] = "error";
    response["message"] = message;
    response["count"] = 0;
    return response.dump();
}

ConnectionHandler::ConnectionHandler(int socket, DatabaseManager& manager, std::atomic<bool>& run_flag, int timeout_seconds)
    : client_socket(socket), db_manager(manager), running(run_flag), timeout_seconds(timeout_seconds) {}

void ConnectionHandler::operator()() {
    char buffer[4096];
    RequestProcessor processor(db_manager);
    
    // установка таймаута на сокет
    if (timeout_seconds > 0) {
        struct timeval timeout;
        timeout.tv_sec = timeout_seconds;
        timeout.tv_usec = 0;
        
        if (setsockopt(client_socket, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) < 0) {
            std::cerr << "Failed to set receive timeout on client socket" << std::endl;
        }
    }
    
    while (running) {
        memset(buffer, 0, sizeof(buffer));
        ssize_t bytes_received = recv(client_socket, buffer, sizeof(buffer) - 1, 0);
        
        if (bytes_received <= 0) {
            if (bytes_received == 0) {
                std::cout << "Client disconnected" << std::endl;
            } else if (errno == EAGAIN || errno == EWOULDBLOCK) {
                std::cout << "Client timeout after " << timeout_seconds << " seconds of inactivity" << std::endl;
            } else {
                std::cerr << "Receive error: " << strerror(errno) << std::endl;
            }
            break;
        }
        
        std::string request(buffer, bytes_received);
        std::string response = processor.processRequest(request);
        
        ssize_t bytes_sent = send(client_socket, response.c_str(), response.length(), 0);
        if (bytes_sent < 0) {
            std::cerr << "Failed to send response to client" << std::endl;
            break;
        }
    }
    
    close(client_socket);
    std::cout << "Connection handler finished for socket " << client_socket << std::endl;
}

DBServer::DBServer(int port, int client_timeout) 
    : server_port(port), client_timeout(client_timeout), running(false) {}

DBServer::~DBServer() {
    stop();
}

void DBServer::run() {
    running = true;
    
    int server_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (server_socket < 0) {
        std::cerr << "Failed to create socket" << std::endl;
        return;
    }
    
    //установка опции повторного использования адреса
    int opt = 1;
    if (setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        std::cerr << "Failed to set socket options" << std::endl;
        close(server_socket);
        return;
    }
    
    if (client_timeout > 0) {// установка таймаута на серверный сокет
        struct timeval timeout;
        timeout.tv_sec = client_timeout;
        timeout.tv_usec = 0;
        
        if (setsockopt(server_socket, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) < 0) {
            std::cerr << "Failed to set receive timeout on server socket" << std::endl;
        }
    }
    
    sockaddr_in server_addr;
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(server_port);
    
    if (bind(server_socket, (sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        std::cerr << "Failed to bind socket" << std::endl;
        close(server_socket);
        return;
    }
    
    if (listen(server_socket, 10) < 0) {
        std::cerr << "Failed to listen on socket" << std::endl;
        close(server_socket);
        return;
    }
    
    std::cout << "Database server started on port " << server_port << std::endl;
    std::cout << "Client timeout: " << client_timeout << " seconds" << std::endl;
    std::cout << "Press Ctrl+C to stop the server." << std::endl;
    
    acceptConnections(server_socket);
    
    close(server_socket);
}

void DBServer::acceptConnections(int server_socket) {
    while (running) {
        sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);
        
        int client_socket = accept(server_socket, (sockaddr*)&client_addr, &client_len);
        
        if (client_socket < 0) {
            if (running && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
                std::cerr << "Failed to accept connection: " << strerror(errno) << std::endl;
            }
            continue;
        }
        
        std::cout << "New connection from " << inet_ntoa(client_addr.sin_addr) 
                  << ":" << ntohs(client_addr.sin_port) << std::endl;
        
        //запуск обработчика соединения в отдельном потоке
        worker_threads.emplace_back(ConnectionHandler(client_socket, db_manager, std::ref(running), client_timeout));
        
        worker_threads.back().detach(); //отсоединение потока для автоматической очистки
    }
}

void DBServer::stop() {
    running = false;
    
    // ждем завершения всех потоков
    for (auto& thread : worker_threads) {
        if (thread.joinable()) {
            thread.join();
        }
    }
    worker_threads.clear();
}

void DBServer::setClientTimeout(int seconds) {
    client_timeout = seconds;
}