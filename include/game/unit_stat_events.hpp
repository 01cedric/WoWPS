#pragma once
// P19 the stat events the 3.3.5a client raises from a unit's update fields, which the original PaperDollFrame and
// PetPaperDollFrame redraw on (PaperDollFrame.lua:124-130 and 187, PetPaperDollFrame.lua:16-22):
//   UNIT_DAMAGE        UNIT_FIELD_MIN/MAXDAMAGE, MIN/MAXOFFHANDDAMAGE
//   UNIT_RANGEDDAMAGE  UNIT_FIELD_RANGEDATTACKTIME, MIN/MAXRANGEDDAMAGE
//   UNIT_ATTACK_SPEED  UNIT_FIELD_BASEATTACKTIME (main and off hand)
//   UNIT_DEFENSE       the armor (UNIT_FIELD_RESISTANCES[0]) and, for the player, the Defense skill
//   UNIT_ATTACK        the player's weapon skills (the sheet's attack rating is the weapon skill, UnitAttackBothHands)
// Field offsets: AzerothCore 4e80596 UpdateFields.h (OBJECT_END 6 + 0x38 / 0x3A / 0x40-0x43 / 0x5D / 0x7B-0x7C).
#include <cstdint>
#include <initializer_list>

namespace wowee::game {

enum UnitStatEvent : uint8_t {
    kUnitStatDamage = 0x01, kUnitStatRangedDamage = 0x02, kUnitStatAttackSpeed = 0x04, kUnitStatDefense = 0x08,
};

/// The resolved field indices (0xFFFF where the active expansion's table has no such field).
struct UnitStatEventFields {
    uint16_t baseAttackTime = 0xFFFF, rangedAttackTime = 0xFFFF, minDamage = 0xFFFF, maxDamage = 0xFFFF,
             minOffhandDamage = 0xFFFF, maxOffhandDamage = 0xFFFF, minRangedDamage = 0xFFFF, maxRangedDamage = 0xFFFF,
             armor = 0xFFFF;
};

/// The events one changed field raises.
inline uint8_t unitStatEventsFor(const UnitStatEventFields& f, uint16_t key) {
    if (key == 0xFFFF) return 0;
    const auto in = [key](std::initializer_list<uint16_t> keys) {
        for (auto k : keys) if (k != 0xFFFF && k == key) return true;
        return false;
    };
    uint8_t out = 0;
    if (in({f.minDamage, f.maxDamage, f.minOffhandDamage, f.maxOffhandDamage})) out |= kUnitStatDamage;
    if (in({f.rangedAttackTime, f.minRangedDamage, f.maxRangedDamage})) out |= kUnitStatRangedDamage;
    if (f.baseAttackTime != 0xFFFF && (key == f.baseAttackTime || key == uint16_t(f.baseAttackTime + 1))) out |= kUnitStatAttackSpeed;
    if (in({f.armor})) out |= kUnitStatDefense;
    return out;
}

/// SkillLine.dbc weapon skills (category 6) - the lines whose value is the sheet's attack rating.
inline bool weaponSkillLine(uint32_t skill) {
    switch (skill) {
        case 43: case 44: case 45: case 46: case 54: case 55: case 136: case 160: case 162: case 172:
        case 173: case 176: case 226: case 228: case 229: case 473: return true;
        default: return false;
    }
}
inline constexpr uint32_t kDefenseSkillLine = 95;

} // namespace wowee::game
