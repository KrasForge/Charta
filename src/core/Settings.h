#pragma once

#include "core/detail/TextUtil.h"

#include <cstddef>
#include <fstream>
#include <map>
#include <sstream>
#include <string>

namespace IKore {

class Settings {
public:
    void setBool(const std::string& key, bool value) { entries_[key] = value ? "true" : "false"; }
    void setInt(const std::string& key, int value) { entries_[key] = std::to_string(value); }
    void setFloat(const std::string& key, float value) {
        std::ostringstream oss;
        oss << value;
        entries_[key] = oss.str();
    }
    void setString(const std::string& key, const std::string& value) { entries_[key] = value; }

    bool has(const std::string& key) const { return entries_.find(key) != entries_.end(); }
    void clear() { entries_.clear(); }
    std::size_t size() const { return entries_.size(); }

    bool getBool(const std::string& key, bool defaultValue = false) const {
        const auto it = entries_.find(key);
        if (it == entries_.end()) return defaultValue;
        const auto& v = it->second;
        return v == "true" || v == "1" || v == "on" || v == "yes";
    }

    int getInt(const std::string& key, int defaultValue = 0) const {
        const auto it = entries_.find(key);
        if (it == entries_.end()) return defaultValue;
        try {
            return std::stoi(it->second);
        } catch (...) {
            return defaultValue;
        }
    }

    float getFloat(const std::string& key, float defaultValue = 0.0f) const {
        const auto it = entries_.find(key);
        if (it == entries_.end()) return defaultValue;
        try {
            return std::stof(it->second);
        } catch (...) {
            return defaultValue;
        }
    }

    std::string getString(const std::string& key, const std::string& defaultValue = "") const {
        const auto it = entries_.find(key);
        return it == entries_.end() ? defaultValue : it->second;
    }

    std::string serialize() const {
        std::string out;
        for (const auto& [k, v] : entries_) out += k + "=" + v + "\n";
        return out;
    }

    void load(const std::string& text) {
        charta_internal::parseKeyValueLines(text, [this](const std::string& k, const std::string& v) {
            if (!k.empty()) entries_[k] = v;
        });
    }

    bool saveToFile(const std::string& path) const { return charta_internal::writeTextFile(path, serialize()); }

    bool loadFromFile(const std::string& path) {
        std::string raw;
        if (!charta_internal::readTextFile(path, raw)) return false;
        load(raw);
        return true;
    }

private:
    std::map<std::string, std::string> entries_;
};

} // namespace IKore
