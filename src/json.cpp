#include "json.h"
#include <cctype>
#include <cstdlib>
#include <sstream>

namespace {
struct Parser {
    const std::string& s;
    size_t i = 0;
    explicit Parser(const std::string& str) : s(str) {}

    void ws() { while (i < s.size() && std::isspace((unsigned char)s[i])) ++i; }
    bool eat(char c) { ws(); if (i < s.size() && s[i] == c) { ++i; return true; } return false; }

    JVal value() {
        ws();
        if (i >= s.size()) return JVal();
        char c = s[i];
        if (c == '{') return object();
        if (c == '[') return array();
        if (c == '"') { JVal v; v.type = JVal::STR; v.str = string(); return v; }
        if (c == 't' || c == 'f' || c == 'n') {
            JVal v;
            if (s.compare(i, 4, "true") == 0) { v.type = JVal::BOOL; v.b = true; i += 4; }
            else if (s.compare(i, 5, "false") == 0) { v.type = JVal::BOOL; v.b = false; i += 5; }
            else if (s.compare(i, 4, "null") == 0) { v.type = JVal::NUL; i += 4; }
            else ++i;
            return v;
        }
        return numberVal();
    }

    JVal object() {
        JVal v; v.type = JVal::OBJ;
        ++i; // {
        ws();
        if (i < s.size() && s[i] == '}') { ++i; return v; }
        while (i < s.size()) {
            ws();
            std::string key = string();
            eat(':');
            v.obj[key] = value();
            ws();
            if (i < s.size() && s[i] == ',') { ++i; continue; }
            if (i < s.size() && s[i] == '}') { ++i; break; }
            break;
        }
        return v;
    }

    JVal array() {
        JVal v; v.type = JVal::ARR;
        ++i; // [
        ws();
        if (i < s.size() && s[i] == ']') { ++i; return v; }
        while (i < s.size()) {
            v.arr.push_back(value());
            ws();
            if (i < s.size() && s[i] == ',') { ++i; continue; }
            if (i < s.size() && s[i] == ']') { ++i; break; }
            break;
        }
        return v;
    }

    static void appendUtf8(std::string& out, unsigned cp) {
        if (cp < 0x80) out += (char)cp;
        else if (cp < 0x800) { out += (char)(0xC0 | (cp >> 6)); out += (char)(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) {
            out += (char)(0xE0 | (cp >> 12));
            out += (char)(0x80 | ((cp >> 6) & 0x3F));
            out += (char)(0x80 | (cp & 0x3F));
        } else {
            out += (char)(0xF0 | (cp >> 18));
            out += (char)(0x80 | ((cp >> 12) & 0x3F));
            out += (char)(0x80 | ((cp >> 6) & 0x3F));
            out += (char)(0x80 | (cp & 0x3F));
        }
    }

    std::string string() {
        ws();
        std::string out;
        if (i >= s.size() || s[i] != '"') return out;
        ++i;
        while (i < s.size()) {
            char c = s[i++];
            if (c == '"') break;
            if (c != '\\') { out += c; continue; }
            if (i >= s.size()) break;
            char e = s[i++];
            switch (e) {
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u': {
                    unsigned cp = 0;
                    for (int k = 0; k < 4 && i < s.size(); ++k, ++i) {
                        char h = s[i];
                        cp = cp * 16 + (unsigned)(std::isdigit((unsigned char)h) ? h - '0'
                            : (std::tolower((unsigned char)h) - 'a' + 10));
                    }
                    appendUtf8(out, cp);
                    break;
                }
                default: out += e; break;
            }
        }
        return out;
    }

    JVal numberVal() {
        JVal v; v.type = JVal::NUM;
        size_t start = i;
        while (i < s.size() && (std::isdigit((unsigned char)s[i]) || s[i] == '-' || s[i] == '+'
            || s[i] == '.' || s[i] == 'e' || s[i] == 'E')) ++i;
        if (start < i) v.num = std::strtod(s.substr(start, i - start).c_str(), nullptr);
        else ++i;
        return v;
    }
};
}

JVal jsonParse(const std::string& text) {
    Parser p(text);
    return p.value();
}

std::string jsonEscape(const std::string& s) {
    std::string out = "\"";
    for (char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default: out += c; break;
        }
    }
    out += '"';
    return out;
}
