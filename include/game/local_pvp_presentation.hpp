#pragma once
#include "game/local_pvp_relations.hpp"
#include "game/local_battleground_snapshot.hpp"
#include "game/local_target_selection.hpp"
namespace wowee::game {
// Presentation only: input must be the admitted, owner-bound host BG view.
// The authority attack producer still checks its own reserved-world membership.
inline LocalPvpRelation localPvpViewRelation(const LocalRealmPlayer& owner,
        const LocalRealmPlayer& target,const LocalBgOwnerView& view) {
    if(view.owner!=owner.guid||!validLocalBgOwnerView(view))return LocalPvpRelation::Invalid;
    const LocalBgQueueView* slot=nullptr;
    for(const auto& candidate:view.slots)if(candidate.match&&candidate.instanceId&&
            candidate.map==owner.mapId&&candidate.instanceId==owner.instanceId) {
        if(slot)return LocalPvpRelation::Invalid;
        slot=&candidate;
    }
    if(!slot)return LocalPvpRelation::Unrelated;
    if(target.mapId!=owner.mapId||target.instanceId!=owner.instanceId)return LocalPvpRelation::Invalid;
    const LocalBgParticipant* self=nullptr;const LocalBgParticipant* other=nullptr;
    for(const auto& member:view.players) {
        if(member.guid==owner.guid)self=&member;
        if(member.guid==target.guid)other=&member;
    }
    if(!self||!other||!self->accepted||!self->entered||!other->accepted||!other->entered||self->team!=slot->team)
        return LocalPvpRelation::Invalid;
    return self->team==other->team?LocalPvpRelation::Ally:LocalPvpRelation::Enemy;
}
// Any two actual humans, from the same admitted owner-bound host view. Both
// sides are relative to the owner; equal sides imply allies, unequal enemies.
inline LocalPvpRelation localPvpViewPairRelation(const LocalRealmPlayer& owner,
        const LocalRealmPlayer& first,const LocalRealmPlayer& second,const LocalBgOwnerView& view) {
    const auto left=localPvpViewRelation(owner,first,view);
    const auto right=localPvpViewRelation(owner,second,view);
    if(left==LocalPvpRelation::Unrelated&&right==LocalPvpRelation::Unrelated)return LocalPvpRelation::Unrelated;
    if((left!=LocalPvpRelation::Ally&&left!=LocalPvpRelation::Enemy)||
       (right!=LocalPvpRelation::Ally&&right!=LocalPvpRelation::Enemy))return LocalPvpRelation::Invalid;
    return left==right?LocalPvpRelation::Ally:LocalPvpRelation::Enemy;
}
// Prefer an actual admitted opposing human in a PvP world; otherwise preserve
// the established NPC/quest target selection, with deterministic GUID ties.
inline uint64_t nearestLivingLocalPvpTarget(const LocalRealmPlayer& owner,
        const std::vector<LocalRealmPlayer>& players,const LocalBgOwnerView& view,
        const std::vector<LocalRealmNpc>& npcs,float range=40.f) {
    uint64_t best=0;float squared=range*range;
    if(!std::isfinite(range)||range<0)return 0;
    for(const auto& target:players) {
        if(!target.guid||target.dead||target.ghost||!target.health||
           localPvpViewRelation(owner,target,view)!=LocalPvpRelation::Enemy)continue;
        const float dx=target.x-owner.x,dy=target.y-owner.y,dz=target.z-owner.z;
        const float distance=dx*dx+dy*dy+dz*dz;
        if(!std::isfinite(distance)||distance>squared)continue;
        if(!best||distance<squared||target.guid<best){best=target.guid;squared=distance;}
    }
    return best?best:nearestLivingLocalTarget(owner,npcs,range);
}
} // namespace wowee::game
