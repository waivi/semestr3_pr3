#include "server.h"
#include <iostream>

int main(int argc, char* argv[]) {
    int port = 8080;
    int timeout = 30;
    
    if (argc > 1) {
        try {
            port = std::stoi(argv[1]);
        } catch (const std::exception& e) {
            std::cerr << "Invalid port number. Using default port " << port << std::endl;
        }
    }
    
    if (argc > 2) {
        try {
            timeout = std::stoi(argv[2]);
        } catch (const std::exception& e) {
            std::cerr << "Invalid timeout. Using default timeout " << timeout << " seconds" << std::endl;
        }
    }
    
    std::cout << "Starting NoSQL Database Server" << std::endl;
    std::cout << "Port: " << port << std::endl;
    std::cout << "Client timeout: " << timeout << " seconds" << std::endl;
    std::cout << "Press Ctrl+C to stop the server." << std::endl;
    
    try {
        DBServer server(port, timeout);
        server.run();
    } catch (const std::exception& e) {
        std::cerr << "Server error: " << e.what() << std::endl;
        return 1;
    }
    
    return 0;
}