// Strand of the Ancients host runtime (BattlegroundSA): the rules of LocalStrandOfTheAncients ticked
// with the host's elapsed time, the gates, sigils, Titan Relic, flagpoles, graveyard flags and defender
// portals every viewer sees, gate damage from the building-damage spells, the flag and relic clicks, the
// defenders' portals, the spirit guides of the five graveyards, the round change (TeleportPlayers) and the
// honor of the match end.
struct LocalSaRuntime {
    LocalStrandOfTheAncients rules;
    uint64_t world=0;
    uint8_t rewardMaxLevel=0;
    double carryMs=0;
    // Slots 0..5 the gates, 6..10 the sigils, 11 the Titan Relic, 12..14 the flagpoles, 15..17 the graveyard
    // flags (kLocalSaFlags order), 18..22 the defenders' portals.
    std::array<LocalTransientObjectView,23> objects{};
    std::array<uint64_t,kLocalSaGraveyardCount> guides{}; // BG_SA_MAXNPC + i: the spirit guide at each graveyard
    // BG_SA_GUN_1..10, BG_SA_DEMOLISHER_1..8 and the two used-demolisher salesmen (Sparklight, Rigspark).
    std::array<uint64_t,kLocalSaCannonCount> cannons{};
    std::array<uint64_t,kLocalSaDemolisherCount> demolishers{};
    std::array<uint64_t,2> salesmen{};
    // the Seaforium bomb piles (BG_SA_BOMB + i, one use each round), the placed charges arming for their
    // blast and the piles a dying carrier drops (Drop Seaforium Charge, 30 s).
    std::array<LocalTransientObjectView,kLocalSaBombCount> bombs{};
    std::array<bool,kLocalSaBombCount> bombTaken{};
    struct Charge { LocalTransientObjectView view; uint64_t owner=0; uint8_t team=0; uint32_t armMs=0; };
    struct DroppedBomb { LocalTransientObjectView view; uint32_t remainingMs=0; };
    std::vector<Charge> charges;
    std::vector<DroppedBomb> dropped;
    std::set<uint64_t> deadCarriers; // PROC_FLAG_DEATH fires once a death
};
// The fixed views, the 68 piles and a bounded room for the charges and dropped piles of the match.
static constexpr size_t kLocalSaFixedObjectViews=23,kLocalSaDynamicObjectViews=32;
static constexpr size_t kLocalSaObjectViews=kLocalSaFixedObjectViews+kLocalSaBombCount+kLocalSaDynamicObjectViews;
static constexpr uint32_t kLocalGoFlagNotSelectable=0x10u,kLocalGoFlagDamaged=0x200u,kLocalGoFlagDestroyed=0x400u;
std::map<uint64_t,LocalSaRuntime> strandObjectives;
size_t strandReservedObjectViews() const {
    size_t count=0;for(const auto& entry:strandObjectives)if(!entry.second.rules.finished())count+=kLocalSaObjectViews;return count;
}
static LocalSaTeam localSaTeamOf(uint8_t team){return team==0?LocalSaTeam::Alliance:team==1?LocalSaTeam::Horde:LocalSaTeam::Neutral;}
// The spirit guide a graveyard's owner places (AddSpiritGuide(i + BG_SA_MAXNPC, ..., GraveyardStatus[i])).
static uint32_t localSaSpiritGuideEntry(const LocalStrandOfTheAncients& rules,size_t gy) {
    if(gy>=kLocalSaGraveyardCount)return 0;
    const auto owner=rules.graveyards()[gy];
    return owner==LocalSaTeam::Alliance?13116u:owner==LocalSaTeam::Horde?13117u:0u;
}
std::vector<LocalTransientObjectView> strandObjectViews() const {
    std::vector<LocalTransientObjectView> result;
    for(const auto& [match,state]:strandObjectives) {
        const auto world=std::find_if(pvpInstances.begin(),pvpInstances.end(),[&](const auto& w){return w.match==match;});
        if(state.rules.finished()||!activePvpMatches.count(match)||world==pvpInstances.end()||world->arena||
           world->mapId!=kLocalStrandOfTheAncientsMap)continue;
        const auto& rules=state.rules;
        for(size_t i=0;i<kLocalSaGateCount;++i) { // GO_FLAG_DAMAGED / GO_FLAG_DESTROYED by the destructible state
            auto gate=state.objects[i];const auto st=rules.gates()[i].state;
            gate.flags=st==LocalSaGateState::Destroyed?kLocalGoFlagDestroyed:st==LocalSaGateState::Damaged?kLocalGoFlagDamaged:0u;
            result.push_back(gate);
            // DestroyGate's DelObject(i + 9): the sigil leaves with its gate.
            if(i<kLocalSaSigils.size()&&st!=LocalSaGateState::Destroyed)result.push_back(state.objects[6+i]);
        }
        auto relic=state.objects[11];relic.flags=rules.canInteractWithRelic()?0u:kLocalGoFlagNotSelectable;result.push_back(relic);
        for(size_t i=0;i<3;++i)result.push_back(state.objects[12+i]);
        for(size_t i=0;i<kLocalSaFlags.size();++i) { // the owner's banner: the Alliance entry, Horde one less
            auto flag=state.objects[15+i];const auto owner=rules.graveyards()[size_t(kLocalSaFlags[i].graveyard)];
            flag.entry=kLocalSaFlags[i].allianceEntry-(owner==LocalSaTeam::Horde?1u:0u);
            flag.flags=rules.canInteractWithFlag(kLocalSaFlags[i].graveyard)?0u:kLocalGoFlagNotSelectable;
            result.push_back(flag);
        }
        for(size_t i=0;i<kLocalSaDefenderPortals.size();++i)result.push_back(state.objects[18+i]);
        for(size_t i=0;i<kLocalSaBombCount;++i)if(!state.bombTaken[i])result.push_back(state.bombs[i]); // 4.945
        for(const auto& charge:state.charges)result.push_back(charge.view);
        for(const auto& pile:state.dropped)result.push_back(pile.view);
    }
    return result;
}
// AddSpiritGuide at each graveyard for its owner; a graveyard taken by the attackers (CaptureGraveyard) or
// handed back by ResetObjs replaces its guide, the ghosts waiting at the old one move on (the retiring path).
bool syncStrandSpiritGuides(uint64_t match,std::string& error) {
    const auto reject=[&](const char* why){error=why;return false;};
    const auto state=strandObjectives.find(match);
    const auto world=std::find_if(pvpInstances.begin(),pvpInstances.end(),[&](const auto& w){return w.match==match;});
    if(state==strandObjectives.end()||world==pvpInstances.end()||world->arena||world->mapId!=kLocalStrandOfTheAncientsMap)
        return reject("No Strand of the Ancients objective authority for spirit guides");
    auto identities=state->second.guides;
    std::vector<std::pair<size_t,LocalRealmNpc>> staged;
    uint32_t serial=nextNpcSummonSerial;
    for(size_t gy=0;gy<kLocalSaGraveyardCount;++gy) {
        const auto* existing=identities[gy]?npc(identities[gy]):nullptr;
        if(identities[gy]&&(!existing||existing->mapId!=world->mapId||existing->instanceId!=world->id||
            existing->dead||!existing->health||!existing->combatEpoch||!(npcEffectiveFlags(*existing)&0x8000u)))
            return reject("Strand of the Ancients guide lifecycle changed; explicit rebuild required");
        const auto entry=localSaSpiritGuideEntry(state->second.rules,gy);
        if(!entry||(existing&&existing->entry==entry))continue;
        const auto* definition=content->npc(entry);
        if(!definition||!definition->health||!definition->displayId||!(npcBaseFlags(*definition)&0x8000u))
            return reject("Missing actual Strand of the Ancients spirit guide creature template/model/flags");
        const auto grave=std::find_if(graveyards.begin(),graveyards.end(),[&](const auto& g){
            return g.id==kLocalSaGraveyardEntries[gy]&&g.mapId==world->mapId;});
        if(grave==graveyards.end()||!std::isfinite(grave->x)||!std::isfinite(grave->y)||!std::isfinite(grave->z))
            return reject("Missing actual Strand of the Ancients graveyard");
        if(npcs.size()+staged.size()+1>MaxNpcs||npcs.size()+staged.size()+1>npcs.capacity())
            return reject("No creature capacity for Strand of the Ancients spirit guides");
        LocalNpcSpawn spawn;spawn.entry=entry;spawn.mapId=world->mapId;
        spawn.x=grave->x;spawn.y=grave->y;spawn.z=grave->z;spawn.orientation=kLocalSaGraveyardOrientations[gy];
        bool allocated=false;
        for(size_t attempt=0;attempt<MaxNpcs+8;++attempt) {
            serial=(serial+1)&0x3fffffffu;if(!serial)serial=1;
            spawn.id=0x40000000u|serial;
            const auto guid=NpcPrefix|(uint64_t(world->id)<<32)|spawn.id;
            if(npc(guid)||std::any_of(staged.begin(),staged.end(),[&](const auto& n){return n.second.guid==guid;})||
                std::any_of(content->spawns.begin(),content->spawns.end(),[&](const auto& s){return s.id==spawn.id;}))continue;
            allocated=true;break;
        }
        if(!allocated)return reject("Strand of the Ancients spirit guide identity allocation exhausted");
        auto actor=makeNpcAtEpoch(spawn,world->id,allocateNpcEpoch());actor.bgSpiritChannel=true;
        staged.emplace_back(gy,std::move(actor));
    }
    for(size_t gy=0;gy<kLocalSaGraveyardCount;++gy)if(identities[gy]) {
        const auto* existing=npc(identities[gy]);
        if(localSaSpiritGuideEntry(state->second.rules,gy)==existing->entry)continue;
        AbRetiringSpiritGuide retiring;retiring.match=match;retiring.guide=existing->guid;retiring.epoch=existing->combatEpoch;
        if(const auto wave=bgResurrectionWaves.find(match);wave!=bgResurrectionWaves.end()) {
            for(const auto& ticket:wave->second.waiting)if(ticket.second.guide==retiring.guide)retiring.tickets.push_back(ticket.second);
            for(const auto& ticket:wave->second.pending)if(ticket.guide==retiring.guide)retiring.tickets.push_back(ticket);
            std::erase_if(wave->second.waiting,[&](const auto& ticket){return ticket.second.guide==retiring.guide;});
            std::erase_if(wave->second.pending,[&](const auto& ticket){return ticket.guide==retiring.guide;});
        }
        abRetiringSpiritGuides.push_back(std::move(retiring));identities[gy]=0;
    }
    for(auto& [gy,actor]:staged){identities[gy]=actor.guid;npcs.push_back(std::move(actor));}
    state->second.guides=identities;nextNpcSummonSerial=serial;error.clear();return true;
}
// the seats a vehicle template carries: the catalog's vehicles.idx row, else a content spawn's.
bool strandVehicleSeats(uint32_t entry,LocalNpcSpawn& spawn) const {
    if(content->catalog)if(const auto* v=content->catalog->vehicleBoarding(entry)) {
        spawn.vehicleId=v->vehicleId;spawn.vehicleSeatCount=v->seats;spawn.vehicleControllerSeat=v->controller;spawn.vehicleSeatOffsets=v->offsets;return true;
    }
    for(const auto& s:content->spawns)if(s.entry==entry&&s.vehicleId&&s.vehicleSeatCount) {
        spawn.vehicleId=s.vehicleId;spawn.vehicleSeatCount=s.vehicleSeatCount;spawn.vehicleControllerSeat=s.vehicleControllerSeat;
        spawn.vehicleSeatOffsets=s.vehicleSeatOffsets;return true;
    }
    return false;
}
// Battleground::AddCreature with the script's faction (SetFaction) and unit flags; the vehicle's seats.
uint64_t spawnStrandCreature(const LocalPvpInstance& world,uint32_t entry,const LocalSaPosition& at,uint32_t faction,uint32_t addFlags) {
    const auto* def=content->npc(entry);
    if(!def||!def->health||!def->displayId||npcs.size()+1>MaxNpcs||npcs.size()+1>npcs.capacity())return 0;
    LocalNpcSpawn spawn;spawn.entry=entry;spawn.mapId=world.mapId;spawn.x=at.x;spawn.y=at.y;spawn.z=at.z;spawn.orientation=at.orientation;
    const bool vehicle=entry==kLocalSaCannonEntry||entry==kLocalSaDemolisherEntry||localIcVehicleEntry(entry)||localWgVehicleEntry(entry)||entry==kLocalWgTowerCannonEntry; // 4.950 IC, 4.953/4.954 WG
    if(vehicle&&!strandVehicleSeats(entry,spawn))return 0;
    uint32_t serial=nextNpcSummonSerial;bool allocated=false;
    for(size_t attempt=0;attempt<MaxNpcs+8;++attempt) {
        serial=(serial+1)&0x3fffffffu;if(!serial)serial=1;
        spawn.id=0x40000000u|serial;
        const auto guid=NpcPrefix|(uint64_t(world.id)<<32)|spawn.id;
        if(npc(guid)||std::any_of(content->spawns.begin(),content->spawns.end(),[&](const auto& s){return s.id==spawn.id;}))continue;
        allocated=true;break;
    }
    if(!allocated)return 0;
    auto actor=makeNpcAtEpoch(spawn,world.id,allocateNpcEpoch());
    if(faction)actor.npcFactionOverride=faction;
    if(addFlags){actor.npcUnitFlagsOverride=true;actor.npcUnitFlags=def->unitFlags|addFlags;}
    const auto guid=actor.guid;npcs.push_back(std::move(actor));nextNpcSummonSerial=serial;
    return guid;
}
// Battleground::DelCreature: the riders leave first.
void despawnStrandCreature(uint64_t& guid,const std::vector<LocalRealmPlayer*>& players) {
    if(!guid)return;
    for(auto* p:players)if(p&&p->vehicleGuid==guid) {
        p->vehicleGuid=0;p->vehicleId=0;p->vehicleSeat=0;p->vehicleControl=false;p->vehicleMoveAllowance=0;++p->positionRevision;
    }
    std::erase_if(vehicleProjectiles,[&](const auto& shot){return shot.sourceGuid==guid;});
    std::erase_if(npcs,[&](const auto& n){return n.guid==guid;});
    guid=0;
}
static constexpr uint32_t kLocalSaUnitFlagsLocked=0x2u|0x02000000u; // UNIT_FLAG_NON_ATTACKABLE | UNIT_FLAG_NOT_SELECTABLE
// ResetObjs' creatures: the ten cannons for the defenders, the four beach demolishers for the attackers
// (OverrideGunFaction), locked until the round starts (DemolisherStartState(true)).
void resetStrandCreatures(LocalSaRuntime& state,const LocalPvpInstance& world,const std::vector<LocalRealmPlayer*>& players) {
    for(auto& g:state.cannons)despawnStrandCreature(g,players);
    for(auto& g:state.demolishers)despawnStrandCreature(g,players);
    for(auto& g:state.salesmen)despawnStrandCreature(g,players);
    const auto attackers=kLocalSaFactions[size_t(state.rules.attackers())&1u],defenders=kLocalSaFactions[size_t(state.rules.defenders())&1u];
    for(size_t i=0;i<kLocalSaCannonCount;++i)state.cannons[i]=spawnStrandCreature(world,kLocalSaCannonEntry,kLocalSaCannons[i],defenders,0);
    for(size_t i=0;i<4;++i)state.demolishers[i]=spawnStrandCreature(world,kLocalSaDemolisherEntry,kLocalSaDemolishers[i],attackers,kLocalSaUnitFlagsLocked);
}
// DemolisherStartState: the beach demolishers locked in the warm-up, free from the round's start.
void strandDemolisherStartState(LocalSaRuntime& state,bool start) {
    for(size_t i=0;i<4;++i)if(auto* d=state.demolishers[i]?npc(state.demolishers[i]):nullptr) {
        const auto* def=content->npc(d->entry);
        d->npcUnitFlagsOverride=true;d->npcUnitFlags=(def?def->unitFlags:0u)|(start?kLocalSaUnitFlagsLocked:0u);
    }
}
// CaptureGraveyard's creatures: the west (left) graveyard brings Rigspark and demolishers 7-8, the east (right)
// one Sparklight and demolishers 5-6, for the attackers.
void strandGraveyardCreatures(LocalSaRuntime& state,const LocalPvpInstance& world,LocalSaGraveyardId gy,const std::vector<LocalRealmPlayer*>& players) {
    if(gy!=LocalSaGraveyardId::Left&&gy!=LocalSaGraveyardId::Right)return;
    const bool left=gy==LocalSaGraveyardId::Left;
    const auto attackers=kLocalSaFactions[size_t(state.rules.attackers())&1u];
    auto& salesman=state.salesmen[left?1:0];despawnStrandCreature(salesman,players);
    salesman=spawnStrandCreature(world,left?kLocalSaRigsparkEntry:kLocalSaSparklightEntry,left?kLocalSaRigspark:kLocalSaSparklight,0,0);
    for(const size_t slot:left?std::array<size_t,2>{6,7}:std::array<size_t,2>{4,5}) {
        despawnStrandCreature(state.demolishers[slot],players);
        state.demolishers[slot]=spawnStrandCreature(world,kLocalSaDemolisherEntry,kLocalSaDemolishers[slot],attackers,0);
    }
}
// HandleKillUnit: a demolisher's killer scores SCORE_DESTROYED_DEMOLISHER; Not Even a Scratch is lost.
void strandUnitKilled(const LocalRealmNpc& n,const LocalRealmPlayer& killer) {
    if(n.entry!=kLocalSaDemolisherEntry)return;
    for(auto& [match,state]:strandObjectives) {
        const auto slot=size_t(std::find(state.demolishers.begin(),state.demolishers.end(),n.guid)-state.demolishers.begin());
        if(slot>=kLocalSaDemolisherCount)continue;
        state.rules.demolisherKilled(slot);
        for(auto& w:pvpInstances)if(w.match==match)if(auto* row=scoreRow(w,killer.guid))localPvpScoreAdd(row->flagCaptures,uint32_t(1));
        LOG_INFO("[LOCAL_SA] demolisher destroyed match=",match," slot=",slot," by=",killer.guid);
    }
}
// GetClosestGraveyard with the graveyards' game_graveyard positions; the WorldSafeLocs id or 0.
uint32_t strandClosestGraveyard(const LocalStrandOfTheAncients& rules,LocalSaTeam team,float x,float y) const {
    std::array<LocalSaPosition,kLocalSaGraveyardCount> at{};
    for(size_t gy=0;gy<kLocalSaGraveyardCount;++gy) {
        const auto grave=std::find_if(graveyards.begin(),graveyards.end(),[&](const auto& g){
            return g.id==kLocalSaGraveyardEntries[gy]&&g.mapId==kLocalStrandOfTheAncientsMap;});
        if(grave==graveyards.end())return 0;
        at[gy]={grave->x,grave->y,grave->z,0};
    }
    const int gy=rules.closestGraveyard(team,x,y,at);
    return gy<0?0u:kLocalSaGraveyardEntries[size_t(gy)];
}
// RewardHonorToTeam(GetBonusHonorFromKill(n)) through the AB award path (honor only).
void awardStrandTeam(uint64_t match,LocalSaTeam team,uint8_t kills,uint8_t maxLevel,const std::vector<LocalRealmPlayer*>& players) {
    if(team==LocalSaTeam::Neutral||!kills||!maxLevel)return;
    LocalAbRewardEvent event;event.team=uint8_t(team);event.honorAwards=1;event.honorPerAward=localWsgBonusHonor(maxLevel,kills);
    event.map=kLocalStrandOfTheAncientsMap;
    awardArathiBasinTeam(match,event,players);
}
// UpdatePlayerScore(SCORE_BONUS_HONOR, GetBonusHonorFromKill(1)) for one player.
void awardStrandPlayer(LocalPvpInstance& world,LocalRealmPlayer& p,uint8_t maxLevel) {
    const auto honor=localWsgBonusHonor(maxLevel,1);if(!honor)return;
    auto* row=scoreRow(world,p.guid);if(!row)return;
    p.honorPoints=p.afkInactiveMs?p.honorPoints:localAddHonorPoints(p.honorPoints,honor);localPvpScoreAdd(row->bonusHonor,honor);
    if(!p.afkInactiveMs)localPushKillRecord(p,{0,honor,0,kLocalKillPvpCredit,0,0}); // P20 LAN268 RewardHonor(nullptr, 1, honor)
    if(p.level<80)experience(p,*content,uint32_t(float(honor)*(3.0f+float(p.level)*0.30f))); // 4.1017 RewardHonor's battleground experience
}
// GameObject::ModifyHealth from Spell::EffectGameObjectDamage at every gate within the spell's area of the
// destination; the caster's team must be the attackers' (the gates carry the defenders' faction). The
// destroying player scores SCORE_DESTROYED_WALL and, for a ring's first gate, the bonus honor.
bool damageStrandGates(LocalRealmPlayer& source,uint32_t spellId,float x,float y,float z) {
    auto* world=scoreWorld(source);
    if(!localSaBuildingDamage(spellId)||!world||world->arena||world->mapId!=kLocalStrandOfTheAncientsMap||!activePvpMatches.count(world->match))return false;
    const auto found=strandObjectives.find(world->match);
    if(found==strandObjectives.end()||found->second.rules.finished())return false;
    const auto member=std::find_if(world->members.begin(),world->members.end(),[&](const auto& m){return m.guid==source.guid&&!m.departed&&m.team<2;});
    if(member==world->members.end())return false;
    return damageStrandGatesAt(*world,found->second,localSaTeamOf(member->team),&source,spellId,x,y,z);
}
// Spell::EffectGameObjectDamage at every gate in range for a team's source (the GO_DESTRUCTIBLE events credit
// the source player, when it is still a member: SCORE_DESTROYED_WALL and the honor of a destroyed gate).
bool damageStrandGatesAt(LocalPvpInstance& world,LocalSaRuntime& state,LocalSaTeam team,LocalRealmPlayer* candidate,uint32_t spellId,float x,float y,float z) {
    const auto* spec=localSaBuildingDamage(spellId);
    if(!spec||state.rules.finished())return false;
    bool changed=false;
    for(size_t i=0;i<kLocalSaGateCount;++i) {
        const auto* t=objectTemplate(kLocalSaGates[i].entry);if(!t)continue;
        const auto* bounds=localFindGameObjectDisplayBounds(gameObjectBounds,t->displayId);
        const auto& at=kLocalSaGates[i].at;
        if(!localSaGameObjectInRange3d(bounds!=nullptr,bounds?bounds->minimum:std::array<float,3>{},bounds?bounds->maximum:std::array<float,3>{},
                                       t->size,at,x,y,z,spec->radius))continue;
        changed=state.rules.damageGate(i,spec->damage,team)||changed;
    }
    const auto member=std::find_if(world.members.begin(),world.members.end(),[&](const auto& m){return candidate&&m.guid==candidate->guid&&!m.departed&&m.team<2;});
    LocalRealmPlayer* source=member!=world.members.end()?candidate:nullptr;const uint64_t sourceGuid=source?source->guid:0;
    for(const auto& event:state.rules.drainEvents()) {
        if(event.kind==LocalSaEventKind::GateDestroyed) {
            if(source)if(auto* row=scoreRow(world,source->guid))localPvpScoreAdd(row->flagReturns,uint32_t(1)); // SCORE_DESTROYED_WALL
            if(source&&event.honor)awardStrandPlayer(world,*source,state.rewardMaxLevel);
            LOG_INFO("[LOCAL_SA] gate destroyed match=",world.match," gate=",unsigned(event.index)," by=",sourceGuid);
        } else if(event.kind==LocalSaEventKind::GateDamaged)
            LOG_INFO("[LOCAL_SA] gate damaged match=",world.match," gate=",unsigned(event.index)," by=",sourceGuid);
    }
    if(changed)++transientObjectsRevision;
    return changed;
}
// Seaforium Blast 52408 at an enemy character within its 7 yd (TARGET_UNIT_DEST_AREA_ENEMY): 1250 fire
// through the trap's owner (GameObject::CastSpell's trigger at the owner's level) - immunity, resilience, the
// partial resist and the absorbs.
void strandBlastPlayer(LocalRealmPlayer& target,const LocalRealmPlayer* owner,uint64_t ownerGuid,uint8_t ownerLevel,const std::vector<LocalRealmPlayer*>& players) {
    blastPlayerBySpell(target,owner,ownerGuid,ownerLevel,kLocalSaBlastSpell,kLocalSaBlastDamage,kLocalSaBlastSchoolMask,players);
}
// the same for any bomb's blast (Isle of Conquest's Seaforium Blasts).
void blastPlayerBySpell(LocalRealmPlayer& target,const LocalRealmPlayer* owner,uint64_t ownerGuid,uint8_t ownerLevel,uint32_t spellId,uint32_t baseDamage,uint8_t schoolMask,const std::vector<LocalRealmPlayer*>& players) {
    if(target.dead||target.ghost||!target.health)return;
    const auto& c=*content;const auto* d=c.spell(spellId);
    if(playerImmuneToSchool(target,schoolMask)) {
        LocalCombatEvent immune{0,ownerGuid,target.guid,spellId,target.mapId,target.instanceId,0,0,0,LocalCombatEventKind::SpellDamage};
        immune.outcome=LocalMeleeOutcome::Immune;immune.attackType=LocalCombatAttackType::Magic;immune.spellTypeMask=1;immune.schoolMask=schoolMask;
        emitCombatEvent(immune,players);return;
    }
    uint32_t amount=baseDamage;
    if(const auto resilience=humanResilienceBonus(target,2))amount=localHumanResilienceDamage(amount,*resilience,false);
    const auto resisted=playerPartialResist(target,ownerLevel,amount,schoolMask,d);
    const auto damage=absorbPlayerDamage(target,amount-resisted,schoolMask);const auto absorbed=amount-resisted-damage;
    npcBreakControlsOnDamage(target,d,damage);stats(target,c,false);
    const auto effective=std::min(damage,target.health);
    if(owner)engageHumanCombat(const_cast<LocalRealmPlayer&>(*owner),target);
    if(damage&&damage>=target.health) {
        killPlayerByScript(target,players,ownerGuid,damage);humanCombatUntil.erase(target.guid);
    } else if(damage) {
        target.health-=damage;humanTakeDirectHit(target,damage,d,absorbed>0); // 4.1488
        if(ownerGuid)recordPvpDamage(ownerGuid,target,damage);
        localRewardRage(target,damage+absorbed,0,false);
    }
    LocalCombatEvent event{0,ownerGuid,target.guid,spellId,target.mapId,target.instanceId,amount,effective,absorbed,
                           LocalCombatEventKind::SpellDamage,target.dead};
    event.outcome=LocalMeleeOutcome::Hit;event.attackType=LocalCombatAttackType::Magic;event.spellTypeMask=1;
    event.schoolMask=schoolMask;event.resisted=resisted;
    emitCombatEvent(event,players);
}
// The bomb views a match still has room for (the dynamic room of kLocalSaObjectViews).
static bool strandBombRoom(const LocalSaRuntime& state){return state.charges.size()+state.dropped.size()<kLocalSaDynamicObjectViews;}
// GameObject::Use of a pile (GAMEOBJECT_TYPE_SPELLCASTER, one charge): Retrieve Seaforium's CREATE_ITEM, the
// item's MaxCount (EQUIP_ERR_CANT_CARRY_MORE_OF_THIS) and room in the bags; the used pile leaves.
bool takeStrandBomb(LocalSaRuntime& state,LocalRealmPlayer& p,uint64_t object,std::string& result) {
    const auto reject=[&](const char* why){result=why;return false;};
    size_t pile=kLocalSaBombCount;for(size_t i=0;i<kLocalSaBombCount;++i)if(!state.bombTaken[i]&&state.bombs[i].guid==object)pile=i;
    const auto dropped=std::find_if(state.dropped.begin(),state.dropped.end(),[&](const auto& d){return d.view.guid==object;});
    if(pile==kLocalSaBombCount&&dropped==state.dropped.end())return reject("That is not a Strand of the Ancients objective");
    const auto& at=pile<kLocalSaBombCount?state.bombs[pile]:dropped->view;
    const auto* definition=objectTemplate(kLocalSaBombEntry);
    if(!definition||!localAbBannerWithinUseRadius(p.x,p.y,p.z,{at.x,at.y,at.z,at.orientation},definition->size))return reject("You are too far away");
    const auto* item=content->item(kLocalSaChargeItem);
    if(!item)return reject("Massive Seaforium Charge is not available");
    if(item->maxCount&&totalItem(p,kLocalSaChargeItem)>=item->maxCount)return reject("You can't carry any more of those items");
    if(!addItem(p,*content,kLocalSaChargeItem,1))return reject("Inventory is full");
    if(pile<kLocalSaBombCount)state.bombTaken[pile]=true;else state.dropped.erase(dropped);
    ++transientObjectsRevision;
    LOG_INFO("[LOCAL_SA] seaforium taken by=",p.guid," pile=",pile);
    result="Massive Seaforium Charge";return true;
}
// Place Seaforium Charge 52410 from the item: the charge at the caster (EffectTransmitted), the item spent.
bool placeStrandCharge(const LocalPvpInstance& world,LocalSaRuntime& state,LocalRealmPlayer& p,uint8_t team,std::string& result) {
    const auto reject=[&](const char* why){result=why;return false;};
    if(!totalItem(p,kLocalSaChargeItem))return reject("Item is not in your inventory");
    if(!strandBombRoom(state))return reject("Too many Seaforium charges");
    const auto* definition=objectTemplate(kLocalSaChargeEntry);
    if(!definition||!definition->displayId)return reject("Missing actual Seaforium charge template");
    LocalSaRuntime::Charge charge;
    charge.view={nextEyeOfTheStormObjectGuid(),kLocalSaChargeEntry,world.mapId,world.id,p.x,p.y,p.z,p.orientation};
    if(!charge.view.guid)return reject("Cannot allocate Seaforium charge identity");
    removeItem(p,kLocalSaChargeItem,1);
    charge.owner=p.guid;charge.team=team;charge.armMs=kLocalSaChargeArmMs;
    state.charges.push_back(charge);++transientObjectsRevision;
    LOG_INFO("[LOCAL_SA] seaforium placed by=",p.guid," at=",p.x,",",p.y,",",p.z);
    result="Massive Seaforium Charge placed";return true;
}
// The charges arm and blow (GO_READY -> GO_ACTIVATED: the blast at the enemies and the gates), the dropped piles
// expire, and a carrier's death drops a pile (Carrying Seaforium's PROC_FLAG_DEATH: Drop Seaforium Charge).
bool tickStrandBombs(LocalPvpInstance& world,LocalSaRuntime& state,uint32_t diff,const std::vector<LocalRealmPlayer*>& players) {
    bool changed=false;
    std::vector<LocalSaRuntime::Charge> blowing;
    for(auto& charge:state.charges){charge.armMs-=std::min(charge.armMs,diff);if(!charge.armMs)blowing.push_back(charge);}
    std::erase_if(state.charges,[](const auto& charge){return !charge.armMs;});
    for(const auto& charge:blowing) {
        changed=true;++transientObjectsRevision;
        auto* owner=player(charge.owner,players);
        if(owner&&(owner->mapId!=world.mapId||owner->instanceId!=world.id))owner=nullptr;
        const uint8_t level=owner?owner->level:80;
        LOG_INFO("[LOCAL_SA] seaforium blast match=",world.match," owner=",charge.owner);
        for(auto* p:players) {
            if(!p||p->mapId!=world.mapId||p->instanceId!=world.id||p->dead||p->ghost||!p->health)continue;
            const auto member=std::find_if(world.members.begin(),world.members.end(),[&](const auto& m){return m.guid==p->guid&&!m.departed&&m.team<2;});
            if(member==world.members.end()||member->team==charge.team)continue;
            const float dx=p->x-charge.view.x,dy=p->y-charge.view.y,dz=p->z-charge.view.z;
            if(dx*dx+dy*dy+dz*dz>kLocalSaBlastRadius*kLocalSaBlastRadius)continue;
            strandBlastPlayer(*p,owner,charge.owner,level,players);
        }
        (void)damageStrandGatesAt(world,state,localSaTeamOf(charge.team),owner,kLocalSaBlastSpell,charge.view.x,charge.view.y,charge.view.z);
    }
    for(auto& pile:state.dropped)pile.remainingMs-=std::min(pile.remainingMs,diff);
    if(std::erase_if(state.dropped,[](const auto& pile){return !pile.remainingMs;})){changed=true;++transientObjectsRevision;}
    for(auto* p:players) {
        if(!p||p->mapId!=world.mapId||p->instanceId!=world.id)continue;
        if(!p->dead&&!p->ghost&&p->health){state.deadCarriers.erase(p->guid);continue;}
        if(!totalItem(*p,kLocalSaChargeItem)||!state.deadCarriers.insert(p->guid).second||!strandBombRoom(state))continue;
        LocalSaRuntime::DroppedBomb pile;
        pile.view={nextEyeOfTheStormObjectGuid(),kLocalSaBombEntry,world.mapId,world.id,p->x,p->y,p->z,p->orientation};
        if(!pile.view.guid)continue;
        pile.remainingMs=kLocalSaDroppedBombMs;state.dropped.push_back(pile);changed=true;++transientObjectsRevision;
        LOG_INFO("[LOCAL_SA] seaforium dropped by=",p->guid);
    }
    return changed;
}
// TeleportPlayers: every member resurrected at full health, its powers reset and its combat stopped,
// Preparation in the second warm-up, at its team's entrance (the boats until they sail; this realm has no
// SA boats, so the attackers wait on the beach).
void teleportStrandPlayers(LocalSaRuntime& state,const LocalPvpInstance& world,const std::vector<LocalRealmPlayer*>& players) {
    const auto* prep=state.rules.status()==LocalSaStatus::SecondWarmup?content->spell(kLocalSaPreparationSpell):nullptr;
    for(auto* p:players) {
        if(!p||p->mapId!=world.mapId||p->instanceId!=world.id)continue;
        const auto member=std::find_if(world.members.begin(),world.members.end(),[&](const auto& m){return m.guid==p->guid&&!m.departed&&m.team<2;});
        if(member==world.members.end())continue;
        if(p->dead||p->ghost||!p->health) { // ResurrectPlayer(1.0f)
            p->dead=false;p->ghost=false;p->corpseValid=false;p->deadTimer=0;
            p->corpseMapId=p->corpseInstanceId=p->corpseZoneId=0;p->corpseX=p->corpseY=p->corpseZ=p->corpseOrientation=0;
            localClearResurrectOffer(*p);
        }
        stats(*p,*content,true);
        p->health=std::max(1u,p->maxHealth); // ResetAllPowers
        p->mana=(p->resourceType==LocalResourceType::Mana||p->resourceType==LocalResourceType::Energy)?p->maxMana:0;
        p->rageTenths=0;p->runicPowerTenths=0;
        if(prep&&prep->triggeredOnly&&prep->unsupportedReason.empty())(void)localApplyItemTriggeredAura(*p,*content,*prep,p->guid);
        const auto team=localSaTeamOf(member->team);
        auto at=state.rules.entrance(team);
        if(team==state.rules.attackers())at=kLocalSaBeachEntrance;
        p->x=at.x;p->y=at.y;p->z=at.z;p->orientation=at.orientation;
        p->attackTarget=0;p->portalCooldown=2;++p->positionRevision;finishLocalTeleport(*p,*content);
    }
    regionTimer=1;
}
bool tickStrandOfTheAncientsObjectives(float seconds,const std::vector<LocalRealmPlayer*>& players) {
    if(!std::isfinite(seconds)||seconds<=0)return false;
    bool changed=false;
    for(auto& [match,state]:strandObjectives) {
        if(!activePvpMatches.count(match)||state.rules.finished())continue;
        LocalPvpInstance* world=nullptr;for(auto& w:pvpInstances)if(w.match==match){world=&w;break;}
        if(!world||world->arena||world->mapId!=kLocalStrandOfTheAncientsMap)continue;
        state.carryMs+=double(seconds)*1000.0;
        const auto diff=uint32_t(std::min(state.carryMs,86400000.0));state.carryMs-=diff;
        if(!diff)continue;
        const auto oldGraveyards=state.rules.graveyards();
        const auto oldGates=state.rules.gates();
        const auto oldStatus=state.rules.status();
        // UpdateDemolisherSpawns sees the dead demolishers.
        for(size_t i=0;i<kLocalSaDemolisherCount;++i)if(state.demolishers[i])
            if(const auto* d=npc(state.demolishers[i]);!d||d->dead||!d->health)state.rules.demolisherDied(i);
        if(tickStrandBombs(*world,state,diff,players))changed=true; // 4.945 (its gate events drain before the round's)
        (void)state.rules.advance(diff);
        for(const auto& event:state.rules.drainEvents()) {
            switch(event.kind) {
                case LocalSaEventKind::RoundStarted:
                    // The battleground's STATUS_IN_PROGRESS after the start delay; Preparation leaves in round two.
                    state.rules.setInProgress(true);strandDemolisherStartState(state,false);
                    if(event.index)for(auto* p:players)if(p&&p->mapId==world->mapId&&p->instanceId==world->id)localRemoveTemporaryPvpPreparation(*p);
                    break;
                case LocalSaEventKind::RoundOneEnded: // ResetObjs adds the piles anew (the players' own charges stay)
                    state.bombTaken.fill(false);++transientObjectsRevision;
                    resetStrandCreatures(state,*world,players);teleportStrandPlayers(state,*world,players);break;
                case LocalSaEventKind::DemolisherRespawn: // relocated to its spawn and respawned
                    if(event.index<kLocalSaDemolisherCount&&state.demolishers[event.index]) {
                        despawnStrandCreature(state.demolishers[event.index],players);
                        state.demolishers[event.index]=spawnStrandCreature(*world,kLocalSaDemolisherEntry,kLocalSaDemolishers[event.index],
                            kLocalSaFactions[size_t(state.rules.attackers())&1u],0);
                    }
                    break;
                case LocalSaEventKind::EndOfRoundCast:
                    if(const auto* end=content->spell(kLocalSaEndOfRoundSpell);end&&end->triggeredOnly&&end->unsupportedReason.empty())
                        for(auto* p:players)if(p&&p->mapId==world->mapId&&p->instanceId==world->id&&!p->dead)
                            (void)localApplyItemTriggeredAura(*p,*content,*end,p->guid);
                    break;
                case LocalSaEventKind::MatchEnded: {
                    // BattlegroundSA::EndBattleground: GetBonusHonorFromKill(1) to the winner, (2) to each team.
                    awardStrandTeam(match,event.team,1,state.rewardMaxLevel,players);
                    awardStrandTeam(match,LocalSaTeam::Alliance,2,state.rewardMaxLevel,players);
                    awardStrandTeam(match,LocalSaTeam::Horde,2,state.rewardMaxLevel,players);
                    if(uint8_t(event.team)<2)battlegroundWinAchievements(match,uint8_t(event.team),players);
                    break;
                }
                default: break;
            }
            LOG_INFO("[LOCAL_SA] event match=",match," kind=",unsigned(event.kind)," index=",unsigned(event.index)," team=",unsigned(event.team));
        }
        const bool graveyardsChanged=oldGraveyards!=state.rules.graveyards();
        if(graveyardsChanged&&!state.rules.finished()) {
            std::string error;
            if(!syncStrandSpiritGuides(match,error))LOG_WARNING("[LOCAL_SA] spirit guides match=",match,": ",error);
        }
        const bool viewsChanged=graveyardsChanged||oldGates!=state.rules.gates()||oldStatus!=state.rules.status();
        if(viewsChanged)++transientObjectsRevision;
        changed=changed||viewsChanged;
    }
    return changed;
}
