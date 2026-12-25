// 4.1915 COMBAT_TEXT_UPDATE as Blizzard_CombatText.lua reads it (combat_text_events.hpp).
#include "game/combat_text_events.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
using V = std::vector<std::string>;
int main() {
    using T = CombatTextEntry;
    assert(combatTextUpdateFor(T::MELEE_DAMAGE, 120, 0, "", 0)->args == V({"DAMAGE", "120"}));
    assert(combatTextUpdateFor(T::CRIT_DAMAGE, 300, 0, "", 0)->args == V({"DAMAGE_CRIT", "300"}));
    assert(combatTextUpdateFor(T::CRIT_DAMAGE, 300, 133, "", 0)->args == V({"SPELL_DAMAGE_CRIT", "300"}));
    assert(combatTextUpdateFor(T::PERIODIC_DAMAGE, 40, 172, "", 0)->args == V({"SPELL_DAMAGE", "40"}));
    assert(combatTextUpdateFor(T::HEAL, 500, 2050, "Anduin", 0)->args == V({"HEAL", "Anduin", "500"}));   // data = healer, arg3 = amount
    assert(combatTextUpdateFor(T::CRIT_HEAL, 900, 2050, "Anduin", 0)->args == V({"HEAL_CRIT", "Anduin", "900"}));
    assert(combatTextUpdateFor(T::DODGE, 0, 0, "", 0)->args == V({"DODGE"}) && combatTextUpdateFor(T::RESIST, 0, 116, "", 0)->args == V({"SPELL_RESIST"}));
    assert(combatTextUpdateFor(T::ENERGIZE, 15, 0, "", 1)->args == V({"ENERGIZE", "15", "RAGE"}));
    assert(!combatTextUpdateFor(T::ENERGIZE, 15, 0, "", 4) && !combatTextUpdateFor(T::XP_GAIN, 10, 0, "", 0));   // happiness; XP is not this column's
    assert(combatTextUpdateFor(T::HONOR_GAIN, 21, 0, "", 0)->args == V({"HONOR_GAINED", "21"}));
    for (auto t : {T::MELEE_DAMAGE, T::HEAL, T::MISS, T::HONOR_GAIN}) assert(combatTextUpdateFor(t, 1, 0, "x", 0)->name == "COMBAT_TEXT_UPDATE");
    std::cout << "PASS combat text events: COMBAT_TEXT_UPDATE message types and arguments" << std::endl;
}
