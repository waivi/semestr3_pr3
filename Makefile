CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -Iinclude -I/usr/include/nlohmann
LDFLAGS_SERVER = -pthread
LDFLAGS_CLIENT = -lreadline

# Исходные файлы
SERVER_SRCS = src/server.cpp src/server_main.cpp src/database.cpp src/collection.cpp src/document.cpp src/parser.cpp
CLIENT_SRCS = src/client.cpp src/client_main.cpp src/database.cpp src/collection.cpp src/document.cpp src/parser.cpp

# Объектные файлы
SERVER_OBJS = $(SERVER_SRCS:.cpp=.o)
CLIENT_OBJS = $(CLIENT_SRCS:.cpp=.o)

all: db_server db_client

db_server: $(SERVER_OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS_SERVER)

db_client: $(CLIENT_OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS_CLIENT)

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	rm -f db_server db_client src/*.o

.PHONY: all clean