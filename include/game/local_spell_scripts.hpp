#pragma once
#include "game/local_gameplay.hpp"
#include <cstdint>
namespace wowee::game {
// the reference's spell scripts (spell_script_names) this realm carries
// for character spells. A negative id there binds every rank through
// SpellInfo::GetFirstRankSpell, a positive id binds that spell alone.
enum class LocalSpellScript : uint8_t { None, CurseOfAgony, Rend, ChainHeal, HeroicStrike, Execute, Slam };
inline LocalSpellScript localSpellScript(const LocalSpellDefinition& d) {
    switch(d.firstRankSpell?d.firstRankSpell:d.id) {
    case 980:return LocalSpellScript::CurseOfAgony; // -980 spell_warl_curse_of_agony
    case 772:return LocalSpellScript::Rend;         // -772 spell_warr_rend
    case 1064:return LocalSpellScript::ChainHeal;   // -1064 spell_sha_chain_heal
    case 5308:return LocalSpellScript::Execute;     // -5308 spell_warr_execute
    case 1464:return LocalSpellScript::Slam;        // -1464 spell_warr_slam
    default:break;
    }
    switch(d.id) {
    case 29707:case 30324:case 47449:case 47450:return LocalSpellScript::HeroicStrike; // spell_warr_heroic_strike, ranks 10-13 only
    default:return LocalSpellScript::None;
    }
}
// spell_warl_curse_of_agony: AfterEffectApply keeps the applied amount, and
// OnEffectUpdatePeriodic (before each tick, AuraEffect::Update) sets ticks 1-4
// to half of it, 5-8 to all of it, 9-12 to (amount + 1) x 3 / 2 and 13 on
// (the glyphed ticks) to twice of it.
inline uint32_t localCurseOfAgonyTickAmount(uint32_t amount,uint32_t tick) {
    if(tick>=13)return uint32_t(std::min<uint64_t>(uint64_t(amount)*2,0x7fffffffu));
    if(tick>=9)return uint32_t(std::min<uint64_t>((uint64_t(amount)+1)*3/2,0x7fffffffu));
    if(tick>=5)return amount;
    return amount/2;
}
// spell_warr_heroic_strike: the target holds a SPELL_AURA_MOD_DECREASE_SPEED
// from a warrior's Piercing Howl or Dazed (family flags[1] 0x20 | 0x200000),
// a generic daze (icon 15 with a daze or snare mechanic on the spell or an
// effect), Aftermath (18118), Blast Wave or Avenger's Shield.
inline bool localHeroicStrikeDazedBy(const LocalSpellDefinition& s) {
    constexpr uint32_t kIconGenericDaze=15;constexpr uint8_t kMechanicSnare=11,kMechanicDaze=27;
    if(s.spellFamily==4&&(s.spellFamilyFlags[1]&(0x20u|0x200000u)))return true;
    if(s.iconId==kIconGenericDaze) {
        const auto daze=[&](uint8_t m){return m==kMechanicDaze||m==kMechanicSnare;};
        if(daze(s.mechanic)||daze(s.effectMechanic[0])||daze(s.effectMechanic[1])||daze(s.effectMechanic[2]))return true;
    }
    return s.id==18118||(s.spellFamily==3&&(s.spellFamilyFlags[1]&0x40u))||(s.spellFamily==10&&(s.spellFamilyFlags[2]&0x4000u));
}
}
