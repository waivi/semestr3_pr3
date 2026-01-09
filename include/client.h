
#ifndef CLIENT_H
#define CLIENT_H

#include <string>
#include <nlohmann/json.hpp>

using Document = nlohmann::json;

class DBClient {
public:
    DBClient(const std::string& host = "localhost", int port = 8080, int timeout_seconds = 30);
    ~DBClient();
    
    bool connect(const std::string& database = "default");
    void disconnect();
    bool isConnected() const;
    
    bool insert(const std::string& collection, const std::string& json_document);
    bool insert(const std::string& collection, const Document& document);
    
    Document find(const std::string& collection, const std::string& query_json = "{}");
    
    size_t remove(const std::string& collection, const std::string& query_json);
    
    void setDatabase(const std::string& database);
    std::string getCurrentDatabase() const;
    
    void setTimeout(int seconds);
    int getTimeout() const;
    
private:
    int socket_fd;
    std::string host;
    int port;
    std::string current_database;
    bool connected;
    int timeout_seconds;
    
    bool connectToServer();
    std::string sendRequest(const Document& request);
    
    bool checkConnection();
    bool reconnect();
};

#endif