#include "client.h"
#include <iostream>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <cerrno>

DBClient::DBClient(const std::string& host, int port, int timeout_seconds) 
    : socket_fd(-1), host(host), port(port), current_database(""), 
      connected(false), timeout_seconds(timeout_seconds) {}

DBClient::~DBClient() {
    disconnect();
}

bool DBClient::connect(const std::string& database) {
    if (!connectToServer()) {
        return false;
    }
    
    current_database = database;
    connected = true;
    return true;
}

bool DBClient::connectToServer() {
    socket_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_fd < 0) {
        std::cerr << "Failed to create socket" << std::endl;
        return false;
    }
    
    // таймаут на сокет
    if (timeout_seconds > 0) {
        struct timeval timeout;
        timeout.tv_sec = timeout_seconds;
        timeout.tv_usec = 0;
        
        if (setsockopt(socket_fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) < 0) {
            std::cerr << "Failed to set receive timeout" << std::endl;
        }
        
        if (setsockopt(socket_fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)) < 0) {
            std::cerr << "Failed to set send timeout" << std::endl;
        }
    }
    
    sockaddr_in server_addr;
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(port);
    
    // Используем 127.0.0.1 для localhost
    std::string ip_address = host;
    if (host == "localhost") {
        ip_address = "127.0.0.1";
    }

    if (inet_pton(AF_INET, ip_address.c_str(), &server_addr.sin_addr) <= 0) {
        std::cerr << "Invalid address: " << host << std::endl;
        close(socket_fd);
        return false;
    }
    
    if (::connect(socket_fd, (sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        std::cerr << "Failed to connect to server" << std::endl;
        close(socket_fd);
        return false;
    }
    
    return true;
}

void DBClient::disconnect() {
    if (socket_fd >= 0) {
        close(socket_fd);
        socket_fd = -1;
    }
    connected = false;
}

// Проверка соединения с сервером
bool DBClient::checkConnection() {
    if (!connected || socket_fd < 0) {
        return false;
    }
    
    // Используем poll для проверки состояния сокета
    struct pollfd pfd;
    pfd.fd = socket_fd;
    pfd.events = POLLOUT | POLLERR | POLLHUP;
    pfd.revents = 0;
    
    int result = poll(&pfd, 1, 100); // 100ms timeout для проверки
    
    if (result < 0) {
        // Ошибка при проверке
        std::cerr << "Connection check failed: poll error" << std::endl;
        connected = false;
        return false;
    } else if (result == 0) {
        // Таймаут - соединение вероятно живое
        return true;
    } else {
        // Проверяем события
        if (pfd.revents & POLLERR || pfd.revents & POLLHUP || pfd.revents & POLLNVAL) {
            std::cerr << "Connection lost" << std::endl;
            connected = false;
            return false;
        }
        return true;
    }
}

// Попытка переподключения
bool DBClient::reconnect() {
    std::cerr << "Attempting to reconnect..." << std::endl;
    
    disconnect();
    
    if (!connectToServer()) {
        std::cerr << "Reconnection failed" << std::endl;
        return false;
    }
    
    connected = true;
    std::cerr << "Reconnected successfully" << std::endl;
    return true;
}

std::string DBClient::sendRequest(const nlohmann::json& request) {
    if (!connected) {
        std::cerr << "Not connected to server" << std::endl;
        return "";
    }
    
    // Проверяем соединение перед отправкой
    if (!checkConnection()) {
        std::cerr << "Connection lost, attempting to reconnect..." << std::endl;
        if (!reconnect()) {
            return "";
        }
    }
    
    std::string request_str = request.dump();
    
    if (send(socket_fd, request_str.c_str(), request_str.length(), 0) < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            std::cerr << "Send timeout after " << timeout_seconds << " seconds" << std::endl;
        } else {
            std::cerr << "Failed to send request: " << strerror(errno) << std::endl;
        }
        
        // Пробуем переподключиться при ошибке отправки
        connected = false;
        return "";
    }
    
    char buffer[4096];
    memset(buffer, 0, sizeof(buffer));
    
    ssize_t bytes_received = recv(socket_fd, buffer, sizeof(buffer) - 1, 0);
    if (bytes_received <= 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            std::cerr << "Receive timeout after " << timeout_seconds << " seconds" << std::endl;
        } else {
            std::cerr << "Failed to receive response: " << strerror(errno) << std::endl;
        }
        
        // Пробуем переподключиться при ошибке получения
        connected = false;
        return "";
    }
    
    return std::string(buffer, bytes_received);
}

bool DBClient::insert(const std::string& collection, const std::string& json_document) {
    try {
        nlohmann::json doc = nlohmann::json::parse(json_document);
        return insert(collection, doc);
    } catch (const std::exception& e) {
        std::cerr << "JSON parse error: " << e.what() << std::endl;
        return false;
    }
}

bool DBClient::insert(const std::string& collection, const nlohmann::json& document) {
    nlohmann::json request;
    request["database"] = current_database;
    request["operation"] = "insert";
    request["collection"] = collection;
    request["data"] = nlohmann::json::array({document});
    
    std::string response_str = sendRequest(request);
    
    if (response_str.empty()) {
        return false;
    }
    
    try {
        nlohmann::json response = nlohmann::json::parse(response_str);
        return response["status"] == "success";
    } catch (const std::exception& e) {
        std::cerr << "Invalid response: " << e.what() << std::endl;
        return false;
    }
}

nlohmann::json DBClient::find(const std::string& collection, const std::string& query_json) {
    nlohmann::json request;
    request["database"] = current_database;
    request["operation"] = "find";
    request["collection"] = collection;
    
    if (query_json != "{}") {
        try {
            request["query"] = nlohmann::json::parse(query_json);
        } catch (const std::exception& e) {
            std::cerr << "Invalid query JSON: " << e.what() << std::endl;
            return nlohmann::json::object();
        }
    }
    
    std::string response_str = sendRequest(request);
    
    if (response_str.empty()) {
        return nlohmann::json::object();
    }
    
    try {
        nlohmann::json response = nlohmann::json::parse(response_str);
        return response;
    } catch (const std::exception& e) {
        std::cerr << "Invalid response: " << e.what() << std::endl;
        return nlohmann::json::object();
    }
}

size_t DBClient::remove(const std::string& collection, const std::string& query_json) {
    nlohmann::json request;
    request["database"] = current_database;
    request["operation"] = "delete";
    request["collection"] = collection;
    
    try {
        request["query"] = nlohmann::json::parse(query_json);
    } catch (const std::exception& e) {
        std::cerr << "Invalid query JSON: " << e.what() << std::endl;
        return 0;
    }
    
    std::string response_str = sendRequest(request);
    
    if (response_str.empty()) {
        return 0;
    }
    
    try {
        nlohmann::json response = nlohmann::json::parse(response_str);
        if (response["status"] == "success") {
            return response["count"];
        }
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Invalid response: " << e.what() << std::endl;
        return 0;
    }
}

void DBClient::setDatabase(const std::string& database) {
    current_database = database;
}

std::string DBClient::getCurrentDatabase() const {
    return current_database;
}

bool DBClient::isConnected() const {
    return connected;
}

void DBClient::setTimeout(int seconds) {
    timeout_seconds = seconds;
    
    if (connected && socket_fd >= 0) {
        struct timeval timeout;
        timeout.tv_sec = timeout_seconds;
        timeout.tv_usec = 0;
        
        if (setsockopt(socket_fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) < 0) {
            std::cerr << "Failed to update receive timeout" << std::endl;
        }
        
        if (setsockopt(socket_fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)) < 0) {
            std::cerr << "Failed to update send timeout" << std::endl;
        }
    }
}

int DBClient::getTimeout() const {
    return timeout_seconds;
}