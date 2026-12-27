#pragma once
#include <string>
#include <vector>
#include <map>

// Tiny JSON reader/writer - just enough for GLB metadata and save_data.json.
struct JVal {
    enum Type { NUL, BOOL, NUM, STR, ARR, OBJ } type = NUL;
    bool b = false;
    double num = 0.0;
    std::string str;
    std::vector<JVal> arr;
    std::map<std::string, JVal> obj;

    const JVal* get(const std::string& key) const {
        auto it = obj.find(key);
        return it == obj.end() ? nullptr : &it->second;
    }
    double number(const std::string& key, double def = 0.0) const {
        const JVal* v = get(key);
        return (v && v->type == NUM) ? v->num : def;
    }
    int integer(const std::string& key, int def = 0) const {
        return (int)number(key, def);
    }
    std::string text(const std::string& key, const std::string& def = "") const {
        const JVal* v = get(key);
        return (v && v->type == STR) ? v->str : def;
    }
};

JVal jsonParse(const std::string& text);
std::string jsonEscape(const std::string& s);
