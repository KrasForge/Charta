#pragma once

#include <cstddef>
#include <fstream>
#include <sstream>
#include <string>

namespace IKore::charta_internal {

inline std::string trimSpace(const std::string& raw) {
    const std::size_t lo = raw.find_first_not_of(" \t\r\n");
    if (lo == std::string::npos) return {};
    return raw.substr(lo, raw.find_last_not_of(" \t\r\n") - lo + 1);
}

template <typename Fn>
inline void parseKeyValueLines(const std::string& text, Fn&& onEntry) {
    std::istringstream stream(text);
    std::string line;
    while (std::getline(stream, line)) {
        const std::string clean = trimSpace(line);
        if (clean.empty() || clean[0] == '#' || clean[0] == ';') continue;
        const std::size_t sep = clean.find('=');
        if (sep == std::string::npos) continue;
        onEntry(trimSpace(clean.substr(0, sep)), trimSpace(clean.substr(sep + 1)));
    }
}

inline bool writeTextFile(const std::string& path, const std::string& body) {
    std::ofstream file(path, std::ios::trunc);
    if (!file) return false;
    file << body;
    return static_cast<bool>(file);
}

inline bool readTextFile(const std::string& path, std::string& out) {
    std::ifstream file(path);
    if (!file) return false;
    std::ostringstream buf;
    buf << file.rdbuf();
    out = buf.str();
    return true;
}

} // namespace IKore::charta_internal
