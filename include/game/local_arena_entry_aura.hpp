#pragma once
#include "game/local_gameplay.hpp"
#include "game/local_proc_rules.hpp"
#include "game/local_arena_entry_items.hpp"

namespace wowee::game {
// Unit::RemoveArenaAuras at the reviewed AzerothCore pin. Positivity is
// application-specific; callers must derive it from the actual holder, not
// infer it from duration or from the caster being the player.
inline bool localAuraRemovedOnArenaEntry(const LocalSpellDefinition& spell,bool positive) {
    return spell.sourceRemoveEnteringArena||
        (!spell.sourceAllowEnteringArena&&!spell.passive&&!spell.itemPassiveUse/* P13 an on-use passive aura */&&(positive||!spell.deathPersistent));
}
// Only owner-stored applications. Periodic authority rows and pet holders
// require their own commit-boundary reconciliation, not UI-vector erasure.
inline void localRemoveArenaEntryStoredAuras(LocalRealmPlayer& player,const LocalWorldContent& content) {
    std::erase_if(player.statAuras,[&](const auto& aura){
        const auto* spell=content.spell(aura.spellId);
        return spell&&!localArenaRetainsItemEnchantAura(player,content,*spell)&&
            localAuraRemovedOnArenaEntry(*spell,!localNegativeTimedAura(*spell));
    });
    std::erase_if(player.areaEmitters,[&](const auto& aura){
        const auto* spell=content.spell(aura.spellId);
        return spell&&localAuraRemovedOnArenaEntry(*spell,true);
    });
}
} // namespace wowee::game
