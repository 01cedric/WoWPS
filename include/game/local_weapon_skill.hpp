#pragma once
// the weapon and defense skills (Player::UpdateCombatSkills, UpdateWeaponSkill, UpdateDefense,
// Unit::GetWeaponSkillValue / GetDefenseSkillValue): SKILL_RANGE_LEVEL skills whose maximum is level * 5.
// A skill the character holds no row for is at its maximum (a character from before 4.1022, or a starting
// skill); a weapon skill learned from a weapon master starts at 1 (SpellMgr's SpellLearnSkill value).
#include "game/local_melee.hpp"
#include "game/local_equipment.hpp"
#include <algorithm>
namespace wowee::game {
inline constexpr uint16_t kLocalSkillDefense = 95, kLocalSkillUnarmed = 162, kLocalSkillFistWeapons = 473;
/// ItemTemplate::GetSkill of a weapon subclass (0 for a fishing pole or anything else).
inline uint16_t localWeaponSubclassSkill(uint32_t subclass) {
    switch (subclass) {
    case 0: return 44; case 1: return 172; case 2: return 45; case 3: return 46; case 4: return 54; case 5: return 160;
    case 6: return 229; case 7: return 43; case 8: return 55; case 10: return 136; case 13: return 473; case 15: return 173;
    case 16: return 176; case 18: return 226; case 19: return 228; default: return 0;
    }
}
/// SkillLine.dbc's names of these lines (enUS).
inline const char* localCombatSkillName(uint16_t skill) {
    switch (skill) {
    case 43: return "Swords"; case 44: return "Axes"; case 45: return "Bows"; case 46: return "Guns"; case 54: return "Maces";
    case 55: return "Two-Handed Swords"; case 95: return "Defense"; case 136: return "Staves"; case 160: return "Two-Handed Maces";
    case 162: return "Unarmed"; case 172: return "Two-Handed Axes"; case 173: return "Daggers"; case 176: return "Thrown";
    case 226: return "Crossbows"; case 228: return "Wands"; case 229: return "Polearms"; case 473: return "Fist Weapons"; default: return nullptr;
    }
}
inline uint16_t localSkillMaxForLevel(const LocalRealmPlayer& p) { return uint16_t(std::min<uint32_t>(400, uint32_t(p.level) * 5u)); }
inline uint16_t localCombatSkillValue(const LocalRealmPlayer& p, uint16_t skill) {
    const auto max = localSkillMaxForLevel(p);
    for (const auto& [id, value] : p.weaponSkills) if (id == skill) return std::min(value, max);
    return max;
}
/// IsInFeralForm: a druid's cat or bear form (the skill is maximised in it).
inline bool localFeralForm(const LocalRealmPlayer& p) {
    return p.classId == 11 && p.formSpellId && p.resourceType != LocalResourceType::Mana;
}
/// The skill of the hand's attack (GetWeaponForAttack): its weapon's, the main hand's unarmed without one, none for an
/// empty off hand.
inline uint16_t localAttackSkill(const LocalRealmPlayer& p, bool offHand) {
    const auto slot = localEquipmentIndex(offHand ? LocalEquipmentSlot::OffHand : LocalEquipmentSlot::MainHand);
    const uint32_t id = slot < p.equipment.size() ? p.equipment[slot] : 0;
    const auto* item = id ? localMeleeItem(id) : nullptr;
    if (item && item->itemClass == 2) return localWeaponSubclassSkill(item->subclass);
    return offHand ? 0 : kLocalSkillUnarmed;
}
/// How far GetWeaponSkillValue falls below GetMaxSkillValueForLevel against a creature (0 in feral form).
inline float localWeaponSkillDeficit(const LocalRealmPlayer& p, bool offHand) {
    if (localFeralForm(p)) return 0.f;
    const auto skill = localAttackSkill(p, offHand);
    return skill ? float(localSkillMaxForLevel(p) - localCombatSkillValue(p, skill)) : 0.f;
}
inline float localDefenseSkillDeficit(const LocalRealmPlayer& p) {
    return float(localSkillMaxForLevel(p) - localCombatSkillValue(p, kLocalSkillDefense));
}
/// Player::UpdateSkill by `step` points (CONFIG_SKILL_GAIN_WEAPON / _DEFENSE, 1 by default) of a skill below its
/// maximum, capped at it.
inline bool localRaiseCombatSkill(LocalRealmPlayer& p, uint16_t skill, uint16_t step = 1) {
    const auto max = localSkillMaxForLevel(p);
    for (auto it = p.weaponSkills.begin(); it != p.weaponSkills.end(); ++it) if (it->first == skill) {
        if (it->second >= max) return false;
        it->second = uint16_t(std::min<uint32_t>(uint32_t(it->second) + step, max));
        if (it->second >= 400) p.weaponSkills.erase(it); // nothing left to track
        return true;
    }
    return false;
}
/// UpdateCombatSkills' chance (percent) for the skill: 3 * (mob level - gray level, at least 3) * (max - value) / level,
/// a weapon skill raised by 2 % per point of intellect.
inline float localCombatSkillChance(const LocalRealmPlayer& p, uint16_t value, uint8_t mobLevel, float intellect, bool defence) {
    const uint16_t max = localSkillMaxForLevel(p);
    if (!p.level || value >= max) return 0.f;
    const uint8_t gray = p.level <= 5 ? 0 : p.level <= 39 ? uint8_t(p.level - 5 - p.level / 10) : p.level <= 59 ? uint8_t(p.level - 1 - p.level / 5) : uint8_t(p.level - 9);
    const uint8_t mob = std::min<uint32_t>(mobLevel, uint32_t(p.level) + 5);
    const int lvldif = std::max(3, int(mob) - int(gray));
    float chance = float(3 * lvldif * int(max - value)) / float(p.level);
    if (!defence) chance += chance * 0.02f * intellect;
    return std::max(1.0f, chance);
}
}
