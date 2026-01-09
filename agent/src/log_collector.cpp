#include "log_collector.h"
#include "event_utils.h"
#include "JsonParser.h"
#include <fstream>
#include <iostream>
#include <sstream>
#include <chrono>
#include <unistd.h>
#include <sys/stat.h>
#include <dirent.h>
#include <cstring>
#include <regex>
#include <sys/inotify.h>
#include <poll.h>
#include <algorithm>

using namespace std;

HashMap<string, size_t> LogCollector::file_positions;
HashMap<string, string> LogCollector::file_inodes;

LogCollector::LogCollector(const string& name, const string& path, const string& pat)
    : source_name(name), log_path(path), pattern(pat), inotify_fd(-1), watch_fd(-1) {

    cout << "LogCollector created: " << name << " -> " << path << endl;

    if (pattern.empty()) {
        setupInotify();
    }

    loadPosition();
}

LogCollector::~LogCollector() {
    if (inotify_fd >= 0 && watch_fd >= 0) {
        inotify_rm_watch(inotify_fd, watch_fd);
    }
    if (inotify_fd >= 0) {
        close(inotify_fd);
    }
}

string LogCollector::extractUsernameFromPath(const string& path) {
    size_t home_pos = path.rfind("/home/");
    if (home_pos != string::npos) {
        size_t after_home = home_pos + 6; 
        size_t next_slash = path.find('/', after_home);
        if (next_slash != string::npos) {
            string username = path.substr(after_home, next_slash - after_home);
            if (!username.empty() && username != "." && username != "..") {
                return username;
            }
        }
    }
    size_t last_slash = path.find_last_of('/');
    if (last_slash == string::npos || last_slash == 0) {
        return "unknown";
    }

    size_t prev_slash = path.substr(0, last_slash).find_last_of('/');
    if (prev_slash == string::npos) {
        return "unknown";
    }

    string username = path.substr(prev_slash + 1, last_slash - prev_slash - 1);
    if (!username.empty() && username != "." && username != "..") {
        return username;
    }

    return "unknown";
}

bool LogCollector::setupInotify() {
    inotify_fd = inotify_init1(IN_NONBLOCK);
    if (inotify_fd < 0) {
        cerr << "ERROR: Failed to initialize inotify for " << source_name
             << " (" << strerror(errno) << ")" << endl;
        return false;
    }

    struct stat st;
    if (stat(log_path.c_str(), &st) != 0) {
        cerr << "WARNING: Log file does not exist yet: " << log_path << endl;
    }

    watch_fd = inotify_add_watch(inotify_fd, log_path.c_str(),
                                 IN_MODIFY | IN_DELETE_SELF | IN_MOVE_SELF | IN_CREATE);

    if (watch_fd < 0) {
        cerr << "ERROR: Failed to add inotify watch for " << log_path
             << " (" << strerror(errno) << ")" << endl;
        close(inotify_fd);
        inotify_fd = -1;
        return false;
    }

    cout << "Inotify setup for " << log_path << " (wd=" << watch_fd << ")" << endl;
    return true;
}

bool LogCollector::checkForChanges() {
    if (inotify_fd < 0) {
        return false;
    }

    struct pollfd pfd;
    pfd.fd = inotify_fd;
    pfd.events = POLLIN;

    int ret = poll(&pfd, 1, 0);

    if (ret > 0 && (pfd.revents & POLLIN)) {
        char buffer[4096];
        ssize_t bytes_read = read(inotify_fd, buffer, sizeof(buffer));
        if (bytes_read > 0) {
            return true;
        }
    }

    return false;
}

Vector<SecurityEvent> LogCollector::collectNewEvents() {
    Vector<SecurityEvent> events;

    if (!pattern.empty()) {
        Vector<string> paths = expandPathPattern();
        for (size_t i = 0; i < paths.size(); i++) {
            string current_path = paths[i];
            Vector<SecurityEvent> path_events = readFromSpecificPath(current_path);
            for (size_t j = 0; j < path_events.size(); j++) {
                events.push_back(path_events[j]);
            }
        }
        return events;
    }

    struct stat st;
    if (stat(log_path.c_str(), &st) != 0) {
        cerr << "ERROR: Log file does not exist: " << log_path << endl;
        return events;
    }

    string position_key = source_name + "_" + log_path;
    size_t last_position = 0;
    if (!file_positions.get(position_key, last_position)) {
        last_position = 0;
    }

    string current_inode = to_string(st.st_ino);
    string saved_inode;
    file_inodes.get(position_key, saved_inode);

    if (!saved_inode.empty() && current_inode != saved_inode) {
        cout << "Log rotation detected for " << log_path
             << ", inode changed from " << saved_inode << " to " << current_inode << endl;
        last_position = 0;
    }
    if ((size_t)st.st_size < last_position) {
        cout << "Log truncation detected for " << log_path
             << ", resetting position to 0" << endl;
        last_position = 0;
    }

    cout << "Reading " << log_path << " from position " << last_position
     << ", file size: " << st.st_size << endl;

    if (last_position == (size_t)st.st_size) {
        return events;
    }

    ifstream log_file(log_path);
    if (!log_file.is_open()) {
        cerr << "ERROR: Cannot open log: " << log_path << endl;
        return events;
    }

    log_file.seekg(last_position);
    string line;
    size_t lines_read = 0;

    string file_timestamp = formatTimestamp(st.st_mtime);
    
    while (getline(log_file, line)) {
        SecurityEvent event;
        event.source = source_name;
        event.raw_log = line;

        if (source_name.find("bash_history") != string::npos) {
            event.user = extractUsernameFromPath(log_path);
            event.timestamp = file_timestamp;
        }

        events.push_back(event);
        lines_read++;
    }

    if (lines_read > 0) {
        last_position = log_file.tellg();
        if (last_position == (size_t)-1) {
            last_position = st.st_size;
        }
        file_positions.put(position_key, last_position);
        file_inodes.put(position_key, current_inode);
        savePosition();
        cout << "Collected " << lines_read << " lines from " << source_name
             << ", new position: " << last_position << "/" << st.st_size << endl;
    } else {
        last_position = st.st_size;
        file_positions.put(position_key, last_position);
        file_inodes.put(position_key, current_inode);
        savePosition();
    }

    log_file.close();

    return events;
}

Vector<string> LogCollector::expandPathPattern() {
    Vector<string> paths;

    if (pattern.find('*') == string::npos) {
        paths.push_back(pattern);
        return paths;
    }

    size_t star_pos = pattern.find('*');
    if (star_pos != string::npos) {
        string dir_pattern = pattern.substr(0, star_pos);
        size_t slash_pos = pattern.find('/', star_pos);
        string file_pattern;
        if (slash_pos != string::npos) {
            file_pattern = pattern.substr(slash_pos + 1);
        } else {
            file_pattern = pattern.substr(star_pos + 1);
        }

        DIR* dir = opendir(dir_pattern.c_str());
        if (dir) {
            struct dirent* entry;
            while ((entry = readdir(dir)) != nullptr) {
                if (entry->d_type == DT_DIR) {
                    string username = entry->d_name;
                    if (username != "." && username != "..") {
                        string home_dir = dir_pattern + username;
                        string bash_history = home_dir + "/" + file_pattern;

                        struct stat st;
                        if (stat(bash_history.c_str(), &st) == 0 && S_ISREG(st.st_mode)) {
                            paths.push_back(bash_history);
                        }
                    }
                }
            }
            closedir(dir);
        }
    }

    return paths;
}

Vector<SecurityEvent> LogCollector::readFromSpecificPath(const string& specific_path) {
    Vector<SecurityEvent> events;

    struct stat st;
    if (stat(specific_path.c_str(), &st) != 0) {
        return events;
    }

    string position_key = source_name + "_" + specific_path;
    size_t last_position = 0;
    if (!file_positions.get(position_key, last_position)) {
        last_position = 0;
    }

    string current_inode = to_string(st.st_ino);
    string saved_inode;
    file_inodes.get(position_key, saved_inode);

    if (!saved_inode.empty() && current_inode != saved_inode) {
        cout << "Log rotation detected for " << specific_path
             << ", inode changed from " << saved_inode << " to " << current_inode << endl;
        last_position = 0;
    }

    if (last_position > (size_t)st.st_size) {
        last_position = 0;
    }

    ifstream log_file(specific_path);
    if (!log_file.is_open()) {
        return events;
    }

    log_file.seekg(last_position);
    string line;
    size_t lines_read = 0;

    string file_timestamp = formatTimestamp(st.st_mtime);

    while (getline(log_file, line)) {
        SecurityEvent event;
        event.source = source_name;
        event.raw_log = line;

        if (source_name.find("bash_history") != string::npos) {
            event.user = extractUsernameFromPath(specific_path);
            event.timestamp = file_timestamp;
        }

        events.push_back(event);
        lines_read++;
    }

    if (lines_read > 0) {
        last_position = log_file.tellg();
        if (last_position == (size_t)-1) {
            last_position = st.st_size;
        }
        file_positions.put(position_key, last_position);
        file_inodes.put(position_key, current_inode);
        savePosition();
    }

    log_file.close();

    return events;
}

bool LogCollector::savePosition() {
    JsonParser parser;
    HashMap<string, string> position_map;

    auto items = file_positions.items();
    for (size_t i = 0; i < items.size(); i++) {
        string key = items[i].first;
        size_t position = items[i].second;

        string inode;
        file_inodes.get(key, inode);

        string save_key = key + ":pos";
        string save_value = to_string(position) + ":" + inode;

        position_map.put(save_key, save_value);
    }

    string pos_file = "/tmp/siem_positions.json";
    ofstream file(pos_file);
    if (file.is_open()) {
        string json = "{";
        auto pos_items = position_map.items();
        for (size_t i = 0; i < pos_items.size(); i++) {
            if (i > 0) json += ",";
            json += "\"" + pos_items[i].first + "\":\"" + pos_items[i].second + "\"";
        }
        json += "}";

        file << json;
        file.close();
        return true;
    }

    return false;
}

bool LogCollector::loadPosition() {
    JsonParser parser;
    string pos_file = "/tmp/siem_positions.json";

    ifstream file(pos_file);
    if (!file.is_open()) {
        return false;
    }

    stringstream buffer;
    buffer << file.rdbuf();
    string json_content = buffer.str();
    file.close();

    if (!json_content.empty()) {
        try {
            HashMap<string, string> position_map = parser.parse(json_content);

            auto items = position_map.items();
            for (size_t i = 0; i < items.size(); i++) {
                string key = items[i].first;
                string value = items[i].second;

                if (key.find(":pos") != string::npos) {
                    string original_key = key.substr(0, key.length() - 4);

                    size_t colon_pos = value.find(':');
                    if (colon_pos != string::npos) {
                        string position_str = value.substr(0, colon_pos);
                        string inode = value.substr(colon_pos + 1);

                        try {
                            size_t pos = stoull(position_str);
                            file_positions.put(original_key, pos);

                            if (!inode.empty()) {
                                file_inodes.put(original_key, inode);
                            }
                        } catch (...) {
                            file_positions.put(original_key, 0);
                        }
                    } else {
                        try {
                            size_t pos = stoull(value);
                            file_positions.put(original_key, pos);
                        } catch (...) {
                            file_positions.put(original_key, 0);
                        }
                    }
                }
            }

            return true;
        } catch (const exception& e) {
            cerr << "Load position error: " << e.what() << endl;
        }
    }

    return false;
}

bool LogCollector::handleFileRotation(const string& path) {
    string position_key = source_name + "_" + path;

    file_positions.put(position_key, 0);

    file_inodes.remove(position_key);

    cout << "Handled file rotation for " << path << endl;
    return true;
}

void LogCollector::updateFilePosition(const string& path, size_t position) {
    string position_key = source_name + "_" + path;
    file_positions.put(position_key, position);

    struct stat st;
    if (stat(path.c_str(), &st) == 0) {
        string inode = to_string(st.st_ino);
        file_inodes.put(position_key, inode);
    }

    savePosition();
}