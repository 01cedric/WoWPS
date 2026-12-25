#pragma once
#include "game/local_gameplay.hpp"

namespace wowee::game {
inline bool hasLocalRuneActivation(const LocalSpellDefinition& d) {
    for(const auto& effect:d.runeActivations)if(effect.active)return true;
    return false;
}
inline bool validLocalRuneActivationDefinition(const LocalSpellDefinition& d) {
    if(!hasLocalRuneActivation(d)||!d.unsupportedReason.empty()||d.passive||
       d.id==45529||d.id==47568||d.spellFamily!=15||d.allowableClasses!=32||
       d.spellFamilyFlags!=std::array<uint32_t,3>{}||d.areaKind||
       d.proc.effect!=LocalProcEffect::None||d.maxAuraStacks!=1||
       (d.resourceType!=5&&d.resourceType!=6)||d.activateBloodRunes||d.activateUnholyRunes)return false;
    for(const auto& effect:d.runeActivations)if(effect.active&&
        (!validLocalRuneType(effect.type)||effect.count>6))return false;
    return true;
}
// Launch effects run in effect-index order before REAL aura application.
// Check the entire descriptor first, then publish both arrays atomically.
// Zero authored count means one; READY runes retain their existing grace.
inline std::optional<uint8_t> activateLocalRuneEffects(LocalRealmPlayer& p,
        const LocalSpellDefinition& d,bool combat) {
    if(p.classId!=6||p.dead||!p.health||!validLocalRuneActivationDefinition(d)||
       !validLocalRunes(p.runeCooldownMs)||!validLocalRuneTypes(p.runeTypes))return {};
    auto cooldowns=p.runeCooldownMs;auto grace=p.runeGraceMs;uint8_t mask=0;
    for(const auto& effect:d.runeActivations)if(effect.active) {
        const auto activated=activateLocalRunesByType(p.classId,cooldowns,grace,
            p.runeTypes,effect.type,effect.count,combat);
        if(!activated)return {};
        mask|=*activated;
    }
    p.runeCooldownMs=cooldowns;p.runeGraceMs=grace;return mask;
}
}
