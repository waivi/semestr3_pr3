#ifndef JSON_PARSER_H
#define JSON_PARSER_H

#include <string>
#include "hash_map.h"
#include "vector.h"

class JsonParser {
private:
    std::string jsonStr;
    size_t pos;
    
    void skipWhitespace();
    std::string parsestring();
    double parseNumber();
    bool parseBoolean();
    void parseNull();
    Vector<std::string> parsestringArray(); 
    HashMap<std::string, std::string> parseSingleObject();
    bool isPotentialValidNumber(const std::string& str);
    std::string getCurrentNumberString();
    
public:
    JsonParser() : pos(0) {}
    
    HashMap<std::string, std::string> parseObject();
    Vector<HashMap<std::string, std::string>> parseArray(const std::string& json);
    HashMap<std::string, std::string> parse(const std::string& json);
    std::string extractJsonValue(const std::string& json); 
    
    Vector<std::string> parseStringArray(const std::string& json);
};

#endif