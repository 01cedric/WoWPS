// Inside LocalGameplay::Impl. Session-side authority shared by positive spell
// producers; outside PvP, preserve the existing original-faction checks.
bool pvpMap(uint32_t id) const {
    const auto* map=definition(maps,id);
    return map&&(map->instanceType==3||map->instanceType==4);
}
LocalPvpRelation pvpRelation(const LocalRealmPlayer& source,const LocalRealmPlayer& target) const {
    return localPvpRelation(pvpInstances,source,target,pvpMap(source.mapId),pvpMap(target.mapId));
}
bool friendlyPlayer(const LocalRealmPlayer& source,const LocalRealmPlayer& target,bool requireFaction=false) const {
    const auto assigned=pvpRelation(source,target);
    if(assigned!=LocalPvpRelation::Unrelated)return assigned==LocalPvpRelation::Ally;
    const auto* a=definition(factions,playerFactionId(source)); // P15 a script's faction override too
    const auto* b=definition(factions,playerFactionId(target));
    if(!a||!b)return !requireFaction;
    return factionRelation(*a,*b)<=0&&factionRelation(*b,*a)<=0;
}
bool samePlayerRaid(const LocalRealmPlayer& source,const LocalRealmPlayer& target) const {
    const auto assigned=pvpRelation(source,target);
    if(assigned!=LocalPvpRelation::Unrelated)return assigned==LocalPvpRelation::Ally;
    return source.guid==target.guid||(partyOf(source.guid)&&partyOf(source.guid)==partyOf(target.guid));
}
bool samePlayerParty(const LocalRealmPlayer& source,const LocalRealmPlayer& target) const {
    const auto assigned=pvpRelation(source,target);
    // Unit::IsInPartyWith: in a raid only the same subgroup (Group::SameSubGroup).
    if(assigned==LocalPvpRelation::Unrelated)
        return source.guid==target.guid||(partyOf(source.guid)&&partyOf(source.guid)==partyOf(target.guid)&&subgroupOf(source.guid)==subgroupOf(target.guid));
    if(assigned!=LocalPvpRelation::Ally)return false;
    // Session BG raid layout: reservePvpInstance canonicalizes its membership.
    // Each side fills stable five-person subgroups. A party-only spell must not
    // accidentally target all forty members merely because raid spells can.
    const auto world=std::find_if(pvpInstances.begin(),pvpInstances.end(),
        [&](const auto& row){return row.id==source.instanceId;});
    if(world==pvpInstances.end())return false;
    const auto member=std::find_if(world->members.begin(),world->members.end(),
        [&](const auto& row){return row.guid==source.guid;});
    if(member==world->members.end())return false;
    size_t a=0,b=0;
    for(const auto& row:world->members)if(row.team==member->team) {
        if(row.guid<source.guid)++a;
        if(row.guid<target.guid)++b;
    }
    return a/5==b/5;
}
