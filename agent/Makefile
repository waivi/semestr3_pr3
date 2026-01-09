# File: agent/Makefile

CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -g -O2 -I./src -I../../include -I/usr/include -I/home/valentina/coding/запас/pr3/include
LDFLAGS = -pthread

# Исходные файлы агента
AGENT_SRCS = src/siem_agent.cpp \
			 src/log_collector.cpp \
			 src/siem_agent_types.cpp \
             src/event_processor.cpp \
             src/inotify_wrapper.cpp \
             src/persistent_buffer.cpp \
             src/JsonParser.cpp \
             src/siem_agent_main.cpp

# Объектные файлы агента
AGENT_OBJS = $(AGENT_SRCS:src/%.cpp=build/%.o)

# Правильный путь к файлу client.cpp
CLIENT_SRCS = /home/valentina/coding/запас/pr3/src/client.cpp

# Объектные файлы клиента
CLIENT_OBJS = build/client.o

# Цель по умолчанию
all: directories bin/siem_agent

# Создание директорий
directories:
	mkdir -p build
	mkdir -p bin

# Сборка агента
bin/siem_agent: $(AGENT_OBJS) $(CLIENT_OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)
	@echo "Build successful!"

# Компиляция исходников агента
build/%.o: src/%.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

# Компиляция клиента СУБД
build/client.o: $(CLIENT_SRCS)
	$(CXX) $(CXXFLAGS) -c $< -o $@

# Очистка
clean:
	rm -rf build/* bin/*
	@echo "Cleaned build directory"

# Проверка файлов
check:
	@echo "Checking files..."
	@ls -la $(CLIENT_SRCS) || echo "ERROR: client.cpp not found at $(CLIENT_SRCS)"
	@for file in $(AGENT_SRCS); do \
		if [ -f "$$file" ]; then \
			echo "✓ $$file"; \
		else \
			echo "✗ $$file (not found)"; \
		fi \
	done

# Установка в систему
install: bin/siem_agent
	cp bin/siem_agent /usr/local/bin/
	cp siem_config.json /etc/siem_agent/config.json
	mkdir -p /var/log/siem_agent
	mkdir -p /var/lib/siem_agent
	@echo "Installation complete"

# Запуск теста
test: bin/siem_agent
	./bin/siem_agent --config siem_config.json

# Запуск в демоне
run-daemon: bin/siem_agent
	./bin/siem_agent --config siem_config.json --daemon

.PHONY: all clean install test run-daemon directories check