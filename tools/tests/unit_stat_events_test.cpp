// 4.1910 the stat events' update fields against AzerothCore 4e80596 UpdateFields.h, and which event each field raises
// (unit_stat_events.hpp).
#include "game/unit_stat_events.hpp"
#include "game/update_field_table.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
int main(int argc, char** argv) {
    assert(argc == 2);
    UpdateFieldTable table; assert(table.loadFromJson(argv[1])); setActiveUpdateFieldTable(&table);
    constexpr uint16_t objectEnd = 6;   // OBJECT_END
    assert(fieldIndex(UF::UNIT_FIELD_BASEATTACKTIME) == objectEnd + 0x38 && fieldIndex(UF::UNIT_FIELD_RANGEDATTACKTIME) == objectEnd + 0x3A);
    assert(fieldIndex(UF::UNIT_FIELD_MINDAMAGE) == objectEnd + 0x40 && fieldIndex(UF::UNIT_FIELD_MAXDAMAGE) == objectEnd + 0x41);
    assert(fieldIndex(UF::UNIT_FIELD_MINOFFHANDDAMAGE) == objectEnd + 0x42 && fieldIndex(UF::UNIT_FIELD_MAXOFFHANDDAMAGE) == objectEnd + 0x43);
    assert(fieldIndex(UF::UNIT_FIELD_RESISTANCES) == objectEnd + 0x5D);
    constexpr uint16_t unitEnd = objectEnd + 0x008E;   // UNIT_END; 4.1929 PLAYER_PET_SPELL_POWER = UNIT_END + 0x0499
    assert(fieldIndex(UF::PLAYER_FIELD_MOD_DAMAGE_DONE_POS) == unitEnd + 0x03FF && fieldIndex(UF::PLAYER_PET_SPELL_POWER) == unitEnd + 0x0499);
    assert(fieldIndex(UF::UNIT_FIELD_MINRANGEDDAMAGE) == objectEnd + 0x7B && fieldIndex(UF::UNIT_FIELD_MAXRANGEDDAMAGE) == objectEnd + 0x7C);
    UnitStatEventFields f;
    f.baseAttackTime = fieldIndex(UF::UNIT_FIELD_BASEATTACKTIME); f.rangedAttackTime = fieldIndex(UF::UNIT_FIELD_RANGEDATTACKTIME);
    f.minDamage = fieldIndex(UF::UNIT_FIELD_MINDAMAGE); f.maxDamage = fieldIndex(UF::UNIT_FIELD_MAXDAMAGE);
    f.minOffhandDamage = fieldIndex(UF::UNIT_FIELD_MINOFFHANDDAMAGE); f.maxOffhandDamage = fieldIndex(UF::UNIT_FIELD_MAXOFFHANDDAMAGE);
    f.minRangedDamage = fieldIndex(UF::UNIT_FIELD_MINRANGEDDAMAGE); f.maxRangedDamage = fieldIndex(UF::UNIT_FIELD_MAXRANGEDDAMAGE);
    f.armor = fieldIndex(UF::UNIT_FIELD_RESISTANCES);
    assert(unitStatEventsFor(f, 62) == kUnitStatAttackSpeed && unitStatEventsFor(f, 63) == kUnitStatAttackSpeed);
    assert(unitStatEventsFor(f, 64) == kUnitStatRangedDamage && unitStatEventsFor(f, 129) == kUnitStatRangedDamage);
    for (uint16_t k : {70, 71, 72, 73}) assert(unitStatEventsFor(f, k) == kUnitStatDamage);
    assert(unitStatEventsFor(f, 99) == kUnitStatDefense && unitStatEventsFor(f, 100) == 0 && unitStatEventsFor(f, 0xFFFF) == 0);
    UnitStatEventFields none; assert(unitStatEventsFor(none, 62) == 0);   // an expansion without these fields
    assert(weaponSkillLine(43) && weaponSkillLine(473) && !weaponSkillLine(kDefenseSkillLine) && !weaponSkillLine(164));
    std::cout << "PASS unit stat events: AC field offsets, UNIT_DAMAGE / _RANGEDDAMAGE / _ATTACK_SPEED / _DEFENSE, weapon skills" << std::endl;
}
