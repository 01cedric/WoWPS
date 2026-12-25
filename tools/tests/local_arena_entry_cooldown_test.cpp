#include "game/local_arena_entry_cooldown.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;

int main() {
    for(uint32_t recovery:{0u,599999u,600000u,600001u})
        for(uint32_t category:{0u,599999u,600000u,600001u})
            for(uint32_t maximum:{0u,599999u,600000u,600001u})
                for(bool infinite:{false,true})for(bool overrideRestriction:{false,true}) {
                    LocalSpellDefinition spell;
                    spell.sourceRecoveryTimeMs=recovery;
                    spell.sourceCategoryRecoveryTimeMs=category;
                    spell.sourceIgnoreArenaRestrictions=overrideRestriction;
                    const bool expected=overrideRestriction||
                        (recovery<600000u&&category<600000u&&maximum<600000u&&!infinite);
                    assert(localArenaEntryCooldownRemoved(spell,maximum,infinite)==expected);
                    // NOT_IN_ARENA controls casting, not cooldown removal.
                    spell.sourceNotInArena=true;
                    assert(localArenaEntryCooldownRemoved(spell,maximum,infinite)==expected);
                }
    std::cout<<"PASS Arena cooldown predicate boundaries and override precedence; pure rule only, no authority duration/host/save/category/pet evidence\n";
}
