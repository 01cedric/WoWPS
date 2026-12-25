#pragma once
#include "game/local_gameplay.hpp"

namespace wowee::game {
// Session authority only. Neither the race, ordinary party nor client status
// packet grants membership. Death does not change the assigned side, so this
// relation is also used by corpse/resurrection admission.
enum class LocalPvpRelation : uint8_t { Unrelated, Ally, Enemy, Invalid };

inline LocalPvpRelation localPvpRelation(const std::vector<LocalPvpInstance>& worlds,
                                        const LocalRealmPlayer& source,
                                        const LocalRealmPlayer& target,
                                        bool sourcePvpMap, bool targetPvpMap) {
    const auto worldFor=[&](uint32_t instance)->const LocalPvpInstance* {
        if(!instance)return nullptr;
        for(const auto& world:worlds)if(world.id==instance)return &world;
        return nullptr;
    };
    const auto* left=worldFor(source.instanceId);
    const auto* right=worldFor(target.instanceId);
    if(!left && !right)
        return sourcePvpMap || targetPvpMap ? LocalPvpRelation::Invalid : LocalPvpRelation::Unrelated;
    if(!left || left!=right || source.mapId!=left->mapId || target.mapId!=left->mapId ||
       !source.guid || !target.guid)return LocalPvpRelation::Invalid;
    const LocalPvpMember* a=nullptr;const LocalPvpMember* b=nullptr;
    for(const auto& member:left->members) {
        if(member.guid==source.guid){if(a)return LocalPvpRelation::Invalid;a=&member;}
        if(member.guid==target.guid){if(b)return LocalPvpRelation::Invalid;b=&member;}
    }
    if(!a || !b || a->departed || b->departed || a->team>1 || b->team>1)return LocalPvpRelation::Invalid;
    return a->team==b->team?LocalPvpRelation::Ally:LocalPvpRelation::Enemy;
}
} // namespace wowee::game
