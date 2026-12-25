#pragma once
// the spoken languages and the skill line each is known by: AzerothCore 4e80596 lang_description
// (Globals/ObjectMgr.cpp:231) pairs every Language with its SKILL_LANG_* line (SharedDefines.h:3115-3221). A character
// knows a language while it has that skill, so the chat language menu (GetNumLanguages / GetLanguageByIndex) reads the
// skill list, and a change to the language skills is the stock client's LANGUAGE_LIST_CHANGED (ChatFrame.lua:4343
// rebuilds the menu on it).
#include <cstdint>

namespace wowee::game {

struct LanguageSkill {
    uint32_t skillLine;
    uint32_t languageId;
    const char* name;   // Languages.dbc's name
};

inline constexpr LanguageSkill kLanguageSkills[] = {
    {109, 1, "Orcish"},     {113, 2, "Darnassian"}, {115, 3, "Taurahe"},     {111, 6, "Dwarvish"},
    {98, 7, "Common"},      {139, 8, "Demonic"},    {140, 9, "Titan"},       {137, 10, "Thalassian"},
    {138, 11, "Draconic"},  {141, 12, "Kalimag"},   {313, 13, "Gnomish"},    {315, 14, "Troll"},
    {673, 33, "Gutterspeak"}, {759, 35, "Draenei"},
};

inline const LanguageSkill* languageForSkill(uint32_t skillLine) {
    for (const auto& l : kLanguageSkills)
        if (l.skillLine == skillLine) return &l;
    return nullptr;
}

}  // namespace wowee::game
