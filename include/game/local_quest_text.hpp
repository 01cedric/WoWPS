#pragma once
// the quest dialog texts' client tokens (the reference's client expands them in the quest frame):
// $N / $n the character's name, $B / $b a line break, $C / $c its class, $R / $r its race (capitalized /
// lower case), $G male:female; by its gender.
#include "game/local_gameplay.hpp"
#include <cctype>
#include <string>

namespace wowee::game {
inline std::string localQuestTextExpand(const LocalRealmPlayer& p, const std::string& text) {
    static constexpr const char* races[] = {"", "Human", "Orc", "Dwarf", "Night Elf", "Undead", "Tauren", "Gnome", "Troll", "Goblin", "Blood Elf", "Draenei"};
    static constexpr const char* classes[] = {"", "Warrior", "Paladin", "Hunter", "Rogue", "Priest", "Death Knight", "Shaman", "Mage", "Warlock", "", "Druid"};
    const auto lower = [](std::string s) { for (auto& ch : s) ch = char(std::tolower(static_cast<unsigned char>(ch))); return s; };
    std::string out; out.reserve(text.size() + 32);
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '$' || i + 1 >= text.size()) { out += text[i]; continue; }
        const char t = text[i + 1];
        if (t == 'N' || t == 'n') { out += p.name; ++i; }
        else if (t == 'B' || t == 'b') { out += '\n'; ++i; }
        else if (t == 'C' || t == 'c') { const std::string v = p.classId < 12 ? classes[p.classId] : ""; out += t == 'c' ? lower(v) : v; ++i; }
        else if (t == 'R' || t == 'r') { const std::string v = p.race < 12 ? races[p.race] : ""; out += t == 'r' ? lower(v) : v; ++i; }
        else if (t == 'G' || t == 'g') {
            const auto colon = text.find(':', i + 2), end = text.find(';', i + 2);
            if (colon == std::string::npos || end == std::string::npos || colon > end) { out += text[i]; continue; }
            out += p.gender == 1 ? text.substr(colon + 1, end - colon - 1) : text.substr(i + 2, colon - i - 2);
            i = end;
        } else out += text[i];
    }
    return out;
}
}
