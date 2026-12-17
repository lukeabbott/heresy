#pragma once
// Parser for the room templates in room_templates.hpp.
#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>
#include "room_templates.hpp"

struct RoomTemplate {
    std::string name;
    std::string tags;
    float ceil = 4.0f;
    int width = 0, height = 0;
    std::vector<std::string> rows;   // every row padded with '#' to width
};

namespace rooms_detail {
inline std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r");
    if (a == std::string::npos) return std::string();
    size_t b = s.find_last_not_of(" \t\r");
    return s.substr(a, b - a + 1);
}
}

inline RoomTemplate parseRoomTemplate(const char* text) {
    RoomTemplate t;
    const std::string s(text);
    bool body = false;
    size_t pos = 0;
    while (pos <= s.size()) {
        size_t nl = s.find('\n', pos);
        size_t end = (nl == std::string::npos) ? s.size() : nl;
        std::string line = rooms_detail::trim(s.substr(pos, end - pos));
        pos = (nl == std::string::npos) ? s.size() + 1 : nl + 1;
        if (line.empty()) continue;
        if (body) {
            t.rows.push_back(line);
            continue;
        }
        if (line == "---") { body = true; continue; }
        size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        std::string key = rooms_detail::trim(line.substr(0, colon));
        std::string val = rooms_detail::trim(line.substr(colon + 1));
        if (key == "name") t.name = val;
        else if (key == "tags") t.tags = val;
        else if (key == "ceil") t.ceil = std::stof(val);
    }
    t.height = (int)t.rows.size();
    t.width = 0;
    for (const auto& r : t.rows) t.width = std::max(t.width, (int)r.size());
    for (auto& r : t.rows) r.resize((size_t)t.width, '#');
    return t;
}

inline std::vector<RoomTemplate> loadRoomTemplates() {
    std::vector<RoomTemplate> out;
    for (int i = 0; i < ROOM_TEMPLATE_COUNT; i++) out.push_back(parseRoomTemplate(ROOM_TEMPLATES[i]));
    return out;
}
