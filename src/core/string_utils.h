#pragma once

#include <cctype>
#include <climits>
#include <string>

namespace xyzedit {

inline bool is_int(const std::string& s) {
    try { std::stoi(s); return true; }
    catch (...) { return false; }
}

inline bool is_num(const std::string& s) {
    try { std::stod(s); return true; }
    catch (...) { return false; }
}

inline bool parse_int_strict(const std::string& s, int& out) {
    try {
        size_t pos = 0;
        long long v = std::stoll(s, &pos);
        if (pos != s.size()) return false;
        if (v < static_cast<long long>(INT_MIN) || v > static_cast<long long>(INT_MAX))
            return false;
        out = static_cast<int>(v);
        return true;
    } catch (...) {
        return false;
    }
}

inline std::string trim_copy(const std::string& s) {
    size_t b = 0;
    while (b < s.size() && std::isspace(static_cast<unsigned char>(s[b]))) b++;
    size_t e = s.size();
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) e--;
    return s.substr(b, e - b);
}

}  // namespace xyzedit
