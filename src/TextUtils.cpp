#include "TextUtils.h"

#include <cstdio>
#include <fstream>

using namespace std;

namespace textutils {

string trim(const string& text) {
    size_t begin = 0, end = text.size();
    while (begin < end && (text[begin] == ' ' || text[begin] == '\t' || text[begin] == '\r' || text[begin] == '\n')) ++begin;
    while (end > begin && (text[end - 1] == ' ' || text[end - 1] == '\t' || text[end - 1] == '\r' || text[end - 1] == '\n')) --end;
    return text.substr(begin, end - begin);
}

string toLower(const string& text) {
    string out = text;
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return out;
}

string toUpper(const string& text) {
    string out = text;
    for (char& c : out) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    }
    return out;
}

bool isIdentifierChar(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

bool isDigit(char c) { return c >= '0' && c <= '9'; }

vector<string> split(const string& text, char separator) {
    vector<string> parts;
    string current;
    for (char c : text) {
        if (c == separator) {
            parts.push_back(current);
            current.clear();
        } else {
            current += c;
        }
    }
    parts.push_back(current);
    return parts;
}

bool equalsIgnoreCase(const string& a, const string& b) { return toLower(a) == toLower(b); }

string padRight(const string& text, size_t width) {
    return text.size() >= width ? text : text + string(width - text.size(), ' ');
}

string padLeft(const string& text, size_t width) {
    return text.size() >= width ? text : string(width - text.size(), ' ') + text;
}

string formatFixed(double value, int decimals) {
    char buffer[64];
    snprintf(buffer, sizeof(buffer), "%.*f", decimals, value);
    return buffer;
}

bool fileExists(const string& path) {
    ifstream in(path);
    return static_cast<bool>(in);
}

string resolveProjectPath(const string& path) {
    if (path.empty() || fileExists(path)) return path;
    const bool absolute = path[0] == '/' || path[0] == '\\' || (path.size() > 1 && path[1] == ':');
    if (absolute) return path;
    const char* prefixes[] = {"../", "../../"};
    for (const char* prefix : prefixes) {
        const string candidate = string(prefix) + path;
        if (fileExists(candidate)) return candidate;
    }
    return path;
}

}  // namespace textutils
