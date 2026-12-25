#pragma once
#include "game/local_pet_spell_book.hpp"
#include <optional>
namespace wowee::game {
struct LocalPetLearnSpellInfo {
    bool autocastable=false,passive=false;
    uint32_t firstRank=0;uint8_t rank=0;
    std::vector<uint32_t> talentRanks;
    bool hasTalentPosition=false; // Source talent branch still applies when TalentEntry is missing.
};
// AC4e80596 Pet::addSpell. Lookup must provide actual Source metadata.
// Hooks own world/durable side effects, NOT optional no-op substitutes:
// invalidateSavedSpell, removeSpell(id,isTalent), passiveOrActionBar,
// reconcileAuraState and addTalentCost, in Source order.
template<class Lookup,class Hooks> bool localAddPetSpell(LocalPetSpellBook& book,
    uint32_t id,pet::ActionType active,LocalPetSpellState state,
    LocalPetSpellType type,Lookup lookup,Hooks& hooks) {
    const auto info=lookup(id);
    if(!info){if(state==LocalPetSpellState::Unchanged)hooks.invalidateSavedSpell(id);return false;}
    auto existing=book.spells.find(id);
    if(existing!=book.spells.end()) {
        if(existing->second.state==LocalPetSpellState::Removed){book.spells.erase(existing);state=LocalPetSpellState::Changed;}
        else if(state==LocalPetSpellState::Unchanged&&existing->second.state!=LocalPetSpellState::Unchanged) {
            existing->second.state=LocalPetSpellState::Unchanged;
            book.toggleAutocast(id,info->autocastable,active==pet::ActionType::Enabled);return false;
        } else return false;
    }
    LocalPetKnownSpell learned{active,state,type};
    if(active==pet::ActionType::Decide)learned.active=info->autocastable?pet::ActionType::Disabled:pet::ActionType::Passive;
    if(info->hasTalentPosition||!info->talentRanks.empty()) {
        for(auto rankId:info->talentRanks)if(rankId&&rankId!=id&&book.hasSpell(rankId))hooks.removeSpell(rankId,true);
    } else if(info->firstRank) {
        for(const auto& [oldId,oldSpell]:book.spells) {
            if(oldSpell.state==LocalPetSpellState::Removed)continue;
            const auto oldInfo=lookup(oldId);
            if(!oldInfo||oldId==id||oldInfo->firstRank!=info->firstRank)continue;
            if(info->rank<=oldInfo->rank)return false;
            learned.active=oldSpell.active;
            if(learned.active==pet::ActionType::Enabled)book.toggleAutocast(oldId,oldInfo->autocastable,false);
            hooks.removeSpell(oldId,false);break;
        }
    }
    book.spells[id]=learned;
    hooks.passiveOrActionBar(id,info->passive);
    hooks.reconcileAuraState(id);
    book.toggleAutocast(id,info->autocastable,learned.active==pet::ActionType::Enabled);
    hooks.addTalentCost(id);return true;
}
}
