#pragma once
#include "game/local_gameplay.hpp"
namespace wowee::game {
struct LocalRegenerationRates {
    double healthSpiritPerSecond=0,healthItemPerSecond=0;
    double manaSpiritCoefficient=0,manaPerSecond=0,manaInterruptedPerSecond=0;
    // GetTotalAuraModifier(SPELL_AURA_MOD_REGEN): the timed auras' health
    // per 5 s (food), added to each 2 s tick out of combat.
    int64_t healthAuraPer5=0;
    // GetTotalAuraModifier(SPELL_AURA_MOD_HEALTH_REGEN_IN_COMBAT): added to
    // every 2 s tick, in combat too (Troll's Blood).
    int64_t healthAlwaysPerTick=0;
    // Player::Regenerate: no rage or runic power decays out of combat
    // while the character holds SPELL_AURA_INTERRUPT_REGEN.
    bool interruptRegen=false;
    // GetTotalAuraModifierByMiscValue(SPELL_AURA_MOD_POWER_REGEN_PERCENT, POWER_ENERGY): Adrenaline Rush.
    int32_t energyRegenPct=0;
    // GetTotalAuraModifierByMiscValue(SPELL_AURA_MOD_POWER_REGEN, POWER_RAGE): rage tenths per 5 s,
    // in combat too (Anger Management).
    int32_t rageTenthsPer5=0;
    // GetTotalAuraModifierByMiscValue(SPELL_AURA_MOD_POWER_REGEN, POWER_RUNIC_POWER): runic power units
    // per 5 s, counted in combat only (Butchery).
    int32_t runicTenthsPer5=0;
    bool sourceValues=false;
};
// Base spirit + direct equipped stats + supported unconditional learned-rank
// mana-regeneration talents. Shared by host ticks, hidden druid mana and UI.
// Timed aura credit is applied separately over each aura's actual remaining
// lifetime, never counted again here. manaSpiritCoefficient excludes fixed MP5.
LocalRegenerationRates localRegenerationRates(const LocalRealmPlayer&,const LocalWorldContent&);
uint32_t localRegenerationAuraManaPer5(const LocalRealmPlayer&,const LocalWorldContent&);
}
