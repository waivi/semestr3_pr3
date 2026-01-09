#ifndef EVENT_UTILS_H
#define EVENT_UTILS_H

#include "siem_agent_types.h"
#include <string>

// Вспомогательные функции
std::string getHostname();
std::string formatTimestamp(time_t time);
void setupSignalHandlers();
std::string escapeJsonString(const std::string& input);

#endif