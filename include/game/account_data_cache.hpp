#pragma once
// account data (SMSG_ACCOUNT_DATA_TIMES / CMSG_UPDATE_ACCOUNT_DATA) as the 3.3.5a client keeps it: the eight
// AccountDataType slots, which of them are per character (PER_CHARACTER_CACHE_MASK 0xEA, WorldSession.h), the WTF
// cache file each one is written to, and the text formats of the three this client reads back - the config cache
// ("SET name "value""), the bindings cache ("bind KEY COMMAND") and the macro cache ("MACRO id "name" icon" / body /
// "END"). Pure functions, no I/O, so both the game handler and the Lua layer share one reading of each format.
#include <array>
#include <cctype>
#include <cstdint>
#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace wowee::game::account_data {

enum Slot : uint32_t {
    GlobalConfig = 0, CharacterConfig = 1, GlobalBindings = 2, CharacterBindings = 3,
    GlobalMacros = 4, CharacterMacros = 5, CharacterLayout = 6, CharacterChat = 7,
};
inline constexpr uint32_t kPerCharacterMask = 0xEA; // AccountDataType PER_CHARACTER_CACHE_MASK

inline bool perCharacter(uint32_t slot) { return slot < 8 && (kPerCharacterMask & (1u << slot)); }

/// The file name the reference client writes the slot to under WTF/Account/<ACCOUNT>[/<realm>/<character>].
inline const char* cacheFileName(uint32_t slot) {
    switch (slot) {
        case GlobalConfig: case CharacterConfig: return "config-cache.wtf";
        case GlobalBindings: case CharacterBindings: return "bindings-cache.wtf";
        case GlobalMacros: case CharacterMacros: return "macros-cache.txt";
        case CharacterLayout: return "layout-local.txt";
        case CharacterChat: return "chat-cache.txt";
        default: return "unknown-cache.txt";
    }
}

inline std::string trimLine(std::string s) {
    while (!s.empty() && (s.back() == '\r' || s.back() == '\n' || s.back() == ' ' || s.back() == '\t')) s.pop_back();
    size_t at = 0;
    while (at < s.size() && (s[at] == ' ' || s[at] == '\t')) ++at;
    return s.substr(at);
}

/// Config cache: one `SET name "value"` per line. Names are compared lower case, as the CVar store keys them.
inline std::vector<std::pair<std::string, std::string>> parseConfig(const std::string& text) {
    std::vector<std::pair<std::string, std::string>> out;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        line = trimLine(line);
        if (line.size() < 5 || (line.compare(0, 4, "SET ") != 0 && line.compare(0, 4, "set ") != 0)) continue;
        const size_t nameEnd = line.find(' ', 4);
        if (nameEnd == std::string::npos) continue;
        std::string name = line.substr(4, nameEnd - 4);
        for (char& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
        std::string value = trimLine(line.substr(nameEnd + 1));
        if (value.size() >= 2 && value.front() == '"' && value.back() == '"') value = value.substr(1, value.size() - 2);
        if (!name.empty()) out.emplace_back(std::move(name), std::move(value));
    }
    return out;
}
inline std::string writeConfig(const std::map<std::string, std::string>& values) {
    std::string out;
    for (const auto& [name, value] : values) {
        if (value.find('"') != std::string::npos || value.find('\n') != std::string::npos) continue;
        out += "SET " + name + " \"" + value + "\"\n";
    }
    return out;
}

/// Bindings cache: `bind KEY COMMAND` per line (BINDINGMODE and other lines are skipped). A command bound to two
/// keys appears twice, first key first.
inline std::vector<std::pair<std::string, std::string>> parseBindings(const std::string& text) {
    std::vector<std::pair<std::string, std::string>> out;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        line = trimLine(line);
        if (line.compare(0, 5, "bind ") != 0) continue;
        const size_t keyEnd = line.find(' ', 5);
        if (keyEnd == std::string::npos) continue;
        std::string key = line.substr(5, keyEnd - 5);
        std::string command = trimLine(line.substr(keyEnd + 1));
        if (!key.empty() && !command.empty()) out.emplace_back(std::move(key), std::move(command));
    }
    return out;
}
inline std::string writeBindings(const std::map<std::string, std::array<std::string, 2>>& commands) {
    std::string out = "BINDINGMODE 0\n";
    for (const auto& [command, keys] : commands)
        for (const auto& key : keys)
            if (!key.empty()) out += "bind " + key + " " + command + "\n";
    return out;
}

/// Macro cache: `MACRO <index> "<name>" <icon file>`, the body lines, `END`.
struct Macro { uint32_t id = 0; std::string name, icon, body; };
inline std::vector<Macro> parseMacros(const std::string& text) {
    std::vector<Macro> out;
    std::istringstream in(text);
    std::string line;
    Macro* open = nullptr;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (open) {
            if (trimLine(line) == "END") { if (!open->body.empty() && open->body.back() == '\n') open->body.pop_back(); open = nullptr; continue; }
            open->body += line + "\n";
            continue;
        }
        const std::string head = trimLine(line);
        if (head.compare(0, 6, "MACRO ") != 0) continue;
        Macro m;
        std::istringstream h(head.substr(6));
        h >> m.id;
        const size_t q1 = head.find('"'), q2 = q1 == std::string::npos ? q1 : head.find('"', q1 + 1);
        if (q1 == std::string::npos || q2 == std::string::npos) continue;
        m.name = head.substr(q1 + 1, q2 - q1 - 1);
        m.icon = trimLine(head.substr(q2 + 1));
        out.push_back(std::move(m));
        open = &out.back();
    }
    return out;
}
inline std::string writeMacros(const std::vector<Macro>& macros) {
    std::string out;
    for (const auto& m : macros) {
        out += "MACRO " + std::to_string(m.id) + " \"" + m.name + "\" " + m.icon + "\n";
        out += m.body;
        if (!m.body.empty() && m.body.back() != '\n') out += "\n";
        out += "END\n";
    }
    return out;
}

/// The cache stores the icon file name without its directory (INV_Misc_QuestionMark); this client keeps the path.
inline std::string iconFileOf(const std::string& path) {
    const size_t slash = path.find_last_of("\\/");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}
inline std::string iconPathOf(const std::string& file) {
    if (file.empty() || file.find('\\') != std::string::npos || file.find('/') != std::string::npos) return file;
    return "Interface\\Icons\\" + file;
}

} // namespace wowee::game::account_data
