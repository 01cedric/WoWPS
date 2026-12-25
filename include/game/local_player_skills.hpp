#pragma once
// A character's weapon and armor skills as AzerothCore 4e80596 keeps
// them. Player::LearnDefaultSkills gives the playercreateinfo_skills rows of
// the character's race and class; Player::learnSkillRewardedSpells teaches the
// SkillLineAbility spells of those skills with them (and again at every login,
// Player::_LoadSkills), so a rogue knows Dual Wield and a death knight Parry
// and Plate Mail from creation. A spell learned later whose SkillLineAbility
// row is SKILL_LINE_ABILITY_LEARNED_ON_SKILL_LEARN teaches its skill with it
// (Player::_addSpell) - the trainer's Plate Mail and Mail. Player::CanUseItem
// refuses an item whose skill (ItemTemplate::GetSkill) the character lacks.
// The tables come from generate_player_create_skills.py.

#include "game/local_gameplay.hpp"

#include <algorithm>
#include <cstdint>
#include <iterator>

namespace wowee::game {

struct LocalPlayerCreateSkillRow { uint32_t raceMask, classMask; uint16_t skill; };
struct LocalInnateSkillSpellRow { uint32_t spell; uint16_t skill; uint32_t raceMask, classMask; };
inline constexpr LocalPlayerCreateSkillRow kLocalPlayerCreateSkills[] = {
#define LOCAL_PLAYER_CREATE_SKILLS
#include "game/local_player_create_skills_generated.inc"
#undef LOCAL_PLAYER_CREATE_SKILLS
};
inline constexpr LocalInnateSkillSpellRow kLocalInnateSkillSpells[] = {
#define LOCAL_INNATE_SKILL_SPELLS
#include "game/local_player_create_skills_generated.inc"
#undef LOCAL_INNATE_SKILL_SPELLS
};
// SkillLineAbility's weapon and armor rows and SkillRaceClassInfo's.
inline constexpr LocalInnateSkillSpellRow kLocalProficiencySpellLines[] = {
#define LOCAL_PROFICIENCY_SPELL_LINES
#include "game/local_player_create_skills_generated.inc"
#undef LOCAL_PROFICIENCY_SPELL_LINES
};
inline constexpr LocalPlayerCreateSkillRow kLocalSkillRaceClassInfo[] = {
#define LOCAL_SKILL_RACE_CLASS_INFO
#include "game/local_player_create_skills_generated.inc"
#undef LOCAL_SKILL_RACE_CLASS_INFO
};

/// A row's race and class masks (zero: every one) against the character's.
inline bool localPlayerCreateFits(const LocalRealmPlayer& p, uint32_t raceMask, uint32_t classMask) {
    if (!p.race || p.race > 32 || !p.classId || p.classId > 32) return false;
    return (!raceMask || (raceMask & (1u << (p.race - 1)))) && (!classMask || (classMask & (1u << (p.classId - 1))));
}
/// A weapon or armor skill the character was created with.
inline bool localPlayerInnateSkill(const LocalRealmPlayer& p, uint32_t skill) {
    for (const auto& row : kLocalPlayerCreateSkills)
        if (row.skill == skill && localPlayerCreateFits(p, row.raceMask, row.classMask)) return true;
    return false;
}
/// A spell those created skills teach (Player::learnSkillRewardedSpells).
inline bool localPlayerInnateSpell(const LocalRealmPlayer& p, uint32_t spell) {
    const auto lo = std::lower_bound(std::begin(kLocalInnateSkillSpells), std::end(kLocalInnateSkillSpells), spell,
        [](const LocalInnateSkillSpellRow& row, uint32_t id) { return row.spell < id; });
    for (auto it = lo; it != std::end(kLocalInnateSkillSpells) && it->spell == spell; ++it)
        if (localPlayerCreateFits(p, it->raceMask, it->classMask) && localPlayerInnateSkill(p, it->skill)) return true;
    return false;
}

/// 4.39 Player::IsSpellFitByClassAndRace of a weapon or armor line's spell:
/// a SkillLineAbility row whose race and class masks fit, and a
/// SkillRaceClassInfo row of its line for the race and class
/// (GetSkillRaceClassInfo). A spell without such rows fits everyone.
inline bool localSpellFitsClassAndRace(const LocalRealmPlayer& p, uint32_t spell) {
    const auto lo = std::lower_bound(std::begin(kLocalProficiencySpellLines), std::end(kLocalProficiencySpellLines), spell,
        [](const LocalInnateSkillSpellRow& row, uint32_t id) { return row.spell < id; });
    if (lo == std::end(kLocalProficiencySpellLines) || lo->spell != spell) return true;
    for (auto it = lo; it != std::end(kLocalProficiencySpellLines) && it->spell == spell; ++it) {
        if (!localPlayerCreateFits(p, it->raceMask, it->classMask)) continue;
        for (const auto& info : kLocalSkillRaceClassInfo)
            if (info.skill == it->skill && localPlayerCreateFits(p, info.raceMask, info.classMask)) return true;
    }
    return false;
}

/// ItemTemplate::GetSkill: the skill an item class and subclass needs (0: none).
inline uint32_t localItemSkill(uint32_t itemClass, uint32_t subClass) {
    constexpr uint16_t weapon[] = {44, 172, 45, 46, 54, 160, 229, 43, 55, 0, 136, 0, 0, 473, 0, 173, 176, 253, 226, 228, 356};
    constexpr uint16_t armor[] = {0, 415, 414, 413, 293, 0, 433, 0, 0, 0, 0};
    if (itemClass == 2) return subClass < std::size(weapon) ? weapon[subClass] : 0;
    if (itemClass == 4) return subClass < std::size(armor) ? armor[subClass] : 0;
    return 0;
}

/// Player::HasSkill of a weapon or armor skill: created with it, or taught it
/// by a known spell (the spell's proficiencySkill) - 4.39 a weapon master's
/// weapon skill among them.
inline bool localPlayerHasProficiencySkill(const LocalRealmPlayer& p, const LocalWorldContent& c, uint32_t skill) {
    if (localPlayerInnateSkill(p, skill)) return true;
    // a fishing pole's skill is the profession's (GetSkillValue(SKILL_FISHING)).
    for (const auto& profession : p.professions) if (profession.skillId == skill && profession.current) return true;
    for (const auto id : p.knownSpells)
        if (const auto* d = c.spell(id); d && d->proficiencySkill == skill && d->unsupportedReason.empty()) return true;
    return false;
}

/// A known passive (learned, or taught by a created skill) that answers `has`.
template <class Has>
inline bool localPlayerKnowsPassive(const LocalRealmPlayer& p, const LocalWorldContent& c, Has has) {
    for (const auto id : p.knownSpells)
        if (const auto* d = c.spell(id); d && d->passive && d->unsupportedReason.empty() && has(*d)) return true;
    for (const auto& row : kLocalInnateSkillSpells)
        if (const auto* d = c.spell(row.spell); d && d->passive && d->unsupportedReason.empty() && has(*d) &&
            localPlayerInnateSpell(p, row.spell)) return true;
    return false;
}

} // namespace wowee::game
