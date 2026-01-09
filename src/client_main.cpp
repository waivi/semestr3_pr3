#include "client.h"
#include <iostream>
#include <string>
#include <readline/readline.h>
#include <readline/history.h>
#include <algorithm>
#include <cctype>

void printHelp() {
    std::cout << "\nAvailable commands:" << std::endl;
    std::cout << "  insert <collection> <json_document>  - Insert document" << std::endl;
    std::cout << "  find <collection> [query_json]       - Find documents (empty query for all)" << std::endl;
    std::cout << "  delete <collection> <query_json>     - Delete documents" << std::endl;
    std::cout << "  use <database>                       - Switch to another database" << std::endl;
    std::cout << "  timeout <seconds>                    - Set operation timeout" << std::endl;
    std::cout << "  status                               - Show connection status" << std::endl;
    std::cout << "  exit                                 - Exit the client" << std::endl;
    std::cout << "  help                                 - Show this help" << std::endl;
}

void trim(std::string& str) { //убираем лишние пробелы
    str.erase(str.begin(), std::find_if(str.begin(), str.end(), [](unsigned char ch) {
        return !std::isspace(ch);
    }));
    
    str.erase(std::find_if(str.rbegin(), str.rend(), [](unsigned char ch) {
        return !std::isspace(ch);
    }).base(), str.end());
}

void processCommand(DBClient& client, const std::string& command) {
    size_t space_pos = command.find(' ');
    std::string cmd = (space_pos == std::string::npos) ? command : command.substr(0, space_pos);
    std::string args = (space_pos == std::string::npos) ? "" : command.substr(space_pos + 1);
    
    if (cmd == "insert") {
        size_t second_space = args.find(' ');
        if (second_space == std::string::npos) {
            std::cout << "Usage: insert <collection> <json_document>" << std::endl;
            return;
        }
        
        std::string collection = args.substr(0, second_space);
        std::string json_doc = args.substr(second_space + 1);
        
        trim(json_doc);
        if (json_doc.front() == '\'' && json_doc.back() == '\'') {
            json_doc = json_doc.substr(1, json_doc.length() - 2);
        }
        if (json_doc.front() == '"' && json_doc.back() == '"') {
            json_doc = json_doc.substr(1, json_doc.length() - 2);
        }
        
        if (client.insert(collection, json_doc)) {
            std::cout << "Document inserted successfully." << std::endl;
        } else {
            std::cout << "Failed to insert document." << std::endl;
        }
        
    } else if (cmd == "find") {
        size_t second_space = args.find(' ');
        std::string collection, query;
        
        if (second_space == std::string::npos) {
            collection = args;
            query = "{}";
        } else {
            collection = args.substr(0, second_space);
            query = args.substr(second_space + 1);
        }
        
        trim(query);
        if (query.front() == '\'' && query.back() == '\'') {
            query = query.substr(1, query.length() - 2);
        }
        if (query.front() == '"' && query.back() == '"') {
            query = query.substr(1, query.length() - 2);
        }
        
        auto response = client.find(collection, query);
        
        if (response.contains("status") && response["status"] == "success") {
            size_t count = response["count"];
            std::cout << "Found " << count << " documents:" << std::endl;
            
            if (response.contains("data")) {
                for (const auto& doc : response["data"]) {
                    std::cout << doc.dump(4) << std::endl;
                }
            }
        } else {
            std::cout << "Find operation failed: " << response.value("message", "Unknown error") << std::endl;
        }
        
    } else if (cmd == "delete") {
        size_t second_space = args.find(' ');
        if (second_space == std::string::npos) {
            std::cout << "Usage: delete <collection> <query_json>" << std::endl;
            return;
        }
        
        std::string collection = args.substr(0, second_space);
        std::string query = args.substr(second_space + 1);
        
        trim(query);
        if (query.front() == '\'' && query.back() == '\'') {
            query = query.substr(1, query.length() - 2);
        }
        if (query.front() == '"' && query.back() == '"') {
            query = query.substr(1, query.length() - 2);
        }
        
        size_t deleted = client.remove(collection, query);
        std::cout << "Deleted " << deleted << " documents." << std::endl;
        
    } else if (cmd == "use") {
        if (args.empty()) {
            std::cout << "Usage: use <database_name>" << std::endl;
            return;
        }
        
        client.setDatabase(args);
        std::cout << "Switched to database: " << args << std::endl;
        
    } else if (cmd == "timeout") {
        if (args.empty()) {
            std::cout << "Current timeout: " << client.getTimeout() << " seconds" << std::endl;
        } else {
            try {
                int timeout = std::stoi(args);
                if (timeout < 1) {
                    std::cout << "Timeout must be at least 1 second" << std::endl;
                } else {
                    client.setTimeout(timeout);
                    std::cout << "Timeout set to " << timeout << " seconds" << std::endl;
                }
            } catch (const std::exception& e) {
                std::cout << "Invalid timeout value. Must be a number." << std::endl;
            }
        }
        
    } else if (cmd == "status") {
        if (client.isConnected()) {
            std::cout << "Status: Connected" << std::endl;
            std::cout << "Current database: " << client.getCurrentDatabase() << std::endl;
            std::cout << "Timeout: " << client.getTimeout() << " seconds" << std::endl;
        } else {
            std::cout << "Status: Disconnected" << std::endl;
        }
        
    } else if (cmd == "help") {
        printHelp();
        
    } else if (cmd == "exit") {
        std::cout << "Goodbye!" << std::endl;
        exit(0);
        
    } else {
        std::cout << "Unknown command. Type 'help' for available commands." << std::endl;
    }
}

int main(int argc, char* argv[]) {
    std::string host = "localhost";
    int port = 8080;
    std::string database = "default";
    int timeout = 30;
    
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--host" && i + 1 < argc) {
            host = argv[++i];
        } else if (arg == "--port" && i + 1 < argc) {
            port = std::stoi(argv[++i]);
        } else if (arg == "--database" && i + 1 < argc) {
            database = argv[++i];
        } else if (arg == "--timeout" && i + 1 < argc) {
            timeout = std::stoi(argv[++i]);
        } else if (arg == "--help") {
            std::cout << "Usage: " << argv[0] << " [--host HOST] [--port PORT] [--database DB] [--timeout SECONDS]" << std::endl;
            return 0;
        }
    }
    
    std::cout << "Connecting to " << host << ":" << port << " (database: " << database << ", timeout: " << timeout << "s)" << std::endl;
    
    DBClient client(host, port, timeout);
    if (!client.connect(database)) {
        std::cerr << "Failed to connect to server." << std::endl;
        return 1;
    }
    
    std::cout << "Connected successfully!" << std::endl;
    std::cout << "Type 'help' for available commands." << std::endl;
    
    while (true) {
        char* input = readline("> ");
        if (!input) break;
        
        std::string command(input);
        free(input);
        
        if (!command.empty()) {
            add_history(command.c_str());
            processCommand(client, command);
        }
    }
    
    return 0;
}