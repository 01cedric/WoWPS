// Isle of Conquest host runtime (BattlegroundIC): the rules of LocalIsleOfConquest ticked with the host's
// elapsed time, the seven banners and six keep gates every viewer sees, the banner clicks, the spirit guides of
// the captured points (AddSpiritGuide / the assault's DelCreature), the keeps' bosses and guards, the siege buffs
// of the refinery and the quarry, the reinforcements of a player's death and the honor of the resources and the
// boss. 4.950 the vehicles (keep cannons, the workshop's demolishers and siege engine, the docks' glaive throwers
// and catapults), the Seaforium piles and charges and the gate damage of both. The gunships follow.
struct LocalIcRuntime {
    LocalIsleOfConquest rules;
    uint64_t world=0;
    uint8_t rewardMaxLevel=0;
    double carryMs=0;
    // Slots 0..6 the banners (kLocalIcNodes order), 7..12 the gates (kLocalIcGates order).
    std::array<LocalTransientObjectView,kLocalIcNodeCount+kLocalIcGateCount> objects{};
    // BG_IC_NPC_SPIRIT_GUIDE_1 + i: 0..4 the docks, hangar, workshop and the two keeps (node - 2), 5..6 the
    // last-resort guides of each team; the team each one serves (Neutral: none).
    std::array<uint64_t,7> guides{};
    std::array<LocalIcTeam,7> guideTeams{};
    std::array<uint64_t,2> bosses{};   // Overlord Agmar, High Commander Halford Wyrmbane
    std::array<uint64_t,8> guards{};   // four Kor'kron guards, four 7th Legion infantry
    // the match clock of the vehicles' respawnMap (GameTime + VEHICLE_RESPAWN_TIME).
    uint64_t clockMs=0;
    // A BgCreatures slot: its creature (0 after DelCreature) and its respawnMap time (0: none).
    struct Vehicle { uint64_t guid=0, respawnAt=0; };
    std::array<uint64_t,kLocalIcKeepCannonCount> cannons{};
    std::array<std::array<Vehicle,kLocalIcDemolisherCount>,2> demolishers{}; // by team
    std::array<Vehicle,2> sieges{};
    std::array<std::array<Vehicle,kLocalIcGlaiveCount>,2> glaives{};
    std::array<std::array<Vehicle,kLocalIcCatapultCount>,2> catapults{};
    // The workshop's two Seaforium piles (present while the workshop has an owner) and the keeps' eight huge
    // piles; a used pile returns after kLocalIcPileRespawnMs (0: present).
    LocalIcTeam workshopPileTeam=LocalIcTeam::Neutral;
    std::array<LocalTransientObjectView,kLocalIcWorkshopPileCount> workshopPiles{};
    std::array<uint32_t,kLocalIcWorkshopPileCount> workshopPileRespawnMs{};
    std::array<LocalTransientObjectView,kLocalIcHugePileCount> hugePiles{};
    std::array<uint32_t,kLocalIcHugePileCount> hugePileRespawnMs{};
    struct Charge { LocalTransientObjectView view; uint64_t owner=0; uint8_t team=2; uint32_t armMs=0; bool huge=false; };
    std::vector<Charge> charges;
};
static constexpr size_t kLocalIcDynamicObjectViews=32;
static constexpr size_t kLocalIcObjectViews=kLocalIcNodeCount+kLocalIcGateCount+kLocalIcWorkshopPileCount+kLocalIcHugePileCount+kLocalIcDynamicObjectViews;
// BG_IC_NpcSpawnlocs' keep creatures.
struct LocalIcCreatureSpawn { uint32_t entry; LocalIcPosition at; };
static constexpr std::array<LocalIcCreatureSpawn,2> kLocalIcBosses={{
    {kLocalIcHordeBoss,{1295.44f,-765.733f,70.0541f,0.0f}},{kLocalIcAllianceBoss,{224.983f,-831.573f,60.9034f,0.0f}}}};
static constexpr std::array<LocalIcCreatureSpawn,8> kLocalIcGuards={{
    {34918,{1296.01f,-773.256f,69.958f,0.292168f}},{34918,{1295.94f,-757.756f,69.9587f,6.02165f}},
    {34918,{1295.09f,-760.927f,69.9587f,5.94311f}},{34918,{1295.13f,-769.7f,69.95f,0.34f}},
    {34919,{223.969f,-822.958f,60.8151f,0.46337f}},{34919,{224.211f,-826.952f,60.8188f,6.25961f}},
    {34919,{223.119f,-838.386f,60.8145f,5.64857f}},{34919,{223.889f,-835.102f,60.8201f,6.21642f}}}};
std::map<uint64_t,LocalIcRuntime> conquestObjectives;
// Battleground::HandleKillPlayer's deaths, queued by recordPvpDeath and counted at the next tick.
struct LocalIcDeath { uint64_t match=0, victim=0, killer=0; };
std::vector<LocalIcDeath> pendingConquestDeaths;
size_t conquestReservedObjectViews() const {
    size_t count=0;for(const auto& entry:conquestObjectives)if(!entry.second.rules.finished())count+=kLocalIcObjectViews;return count;
}
static LocalIcTeam localIcTeamOf(uint8_t team){return team==0?LocalIcTeam::Alliance:team==1?LocalIcTeam::Horde:LocalIcTeam::Neutral;}
static LocalSaPosition localIcAsSa(const LocalIcPosition& p){return {p.x,p.y,p.z,p.orientation};}
std::vector<LocalTransientObjectView> conquestObjectViews() const {
    std::vector<LocalTransientObjectView> result;
    for(const auto& [match,state]:conquestObjectives) {
        const auto world=std::find_if(pvpInstances.begin(),pvpInstances.end(),[&](const auto& w){return w.match==match;});
        if(state.rules.finished()||!activePvpMatches.count(match)||world==pvpInstances.end()||world->arena||
           world->mapId!=kLocalIsleOfConquestMap)continue;
        for(size_t i=0;i<kLocalIcNodeCount;++i) { // the point's current banner; a closed keep's not selectable
            auto banner=state.objects[i];banner.entry=state.rules.nodes()[i].entry;
            banner.flags=state.rules.canInteract(i)?0u:kLocalGoFlagNotSelectable;result.push_back(banner);
        }
        for(size_t i=0;i<kLocalIcGateCount;++i) {
            auto gate=state.objects[kLocalIcNodeCount+i];const auto st=state.rules.gates()[i].state;
            gate.flags=st==LocalIcGateState::Destroyed?kLocalGoFlagDestroyed:st==LocalIcGateState::Damaged?kLocalGoFlagDamaged:0u;
            result.push_back(gate);
        }
        if(state.workshopPileTeam!=LocalIcTeam::Neutral) // 4.950
            for(size_t i=0;i<kLocalIcWorkshopPileCount;++i)if(!state.workshopPileRespawnMs[i])result.push_back(state.workshopPiles[i]);
        for(size_t i=0;i<kLocalIcHugePileCount;++i)if(!state.hugePileRespawnMs[i])result.push_back(state.hugePiles[i]);
        for(const auto& charge:state.charges)result.push_back(charge.view);
    }
    return result;
}
// The guide each slot should carry: the team it serves, at its point's spirit guide position.
static uint32_t localIcGuideEntry(LocalIcTeam team){return team==LocalIcTeam::Alliance?13116u:team==LocalIcTeam::Horde?13117u:0u;}
static const LocalIcPosition& localIcGuidePosition(size_t slot){return kLocalIcSpiritGuides[slot+2];}
// AddSpiritGuide / DelCreature for every slot whose served team changed; the ghosts at a replaced guide move on.
bool syncConquestSpiritGuides(uint64_t match,std::string& error) {
    const auto reject=[&](const char* why){error=why;return false;};
    const auto state=conquestObjectives.find(match);
    const auto world=std::find_if(pvpInstances.begin(),pvpInstances.end(),[&](const auto& w){return w.match==match;});
    if(state==conquestObjectives.end()||world==pvpInstances.end()||world->arena||world->mapId!=kLocalIsleOfConquestMap)
        return reject("No Isle of Conquest objective authority for spirit guides");
    auto& s=state->second;
    for(size_t slot=0;slot<s.guides.size();++slot) {
        const auto want=localIcGuideEntry(s.guideTeams[slot]);
        const auto* existing=s.guides[slot]?npc(s.guides[slot]):nullptr;
        if(existing&&existing->entry==want)continue;
        if(s.guides[slot]) {
            if(existing) {
                AbRetiringSpiritGuide retiring;retiring.match=match;retiring.guide=existing->guid;retiring.epoch=existing->combatEpoch;
                if(const auto wave=bgResurrectionWaves.find(match);wave!=bgResurrectionWaves.end()) {
                    for(const auto& ticket:wave->second.waiting)if(ticket.second.guide==retiring.guide)retiring.tickets.push_back(ticket.second);
                    for(const auto& ticket:wave->second.pending)if(ticket.guide==retiring.guide)retiring.tickets.push_back(ticket);
                    std::erase_if(wave->second.waiting,[&](const auto& ticket){return ticket.second.guide==retiring.guide;});
                    std::erase_if(wave->second.pending,[&](const auto& ticket){return ticket.guide==retiring.guide;});
                }
                abRetiringSpiritGuides.push_back(std::move(retiring));
            }
            s.guides[slot]=0;
        }
        if(!want)continue;
        const auto* definition=content->npc(want);
        if(!definition||!definition->health||!definition->displayId||!(npcBaseFlags(*definition)&0x8000u))
            return reject("Missing actual Isle of Conquest spirit guide creature template/model/flags");
        const auto guid=spawnStrandCreature(*world,want,localIcAsSa(localIcGuidePosition(slot)),0,0);
        if(!guid)return reject("No creature capacity for Isle of Conquest spirit guides");
        if(auto* n=npc(guid))n->bgSpiritChannel=true;
        s.guides[slot]=guid;
    }
    error.clear();return true;
}
// TurnBosses: the keeps' bosses not selectable and passive until a gate falls (the reference also hides them).
static constexpr uint32_t kLocalIcBossHiddenFlags=0x2u|0x02000000u; // UNIT_FLAG_NON_ATTACKABLE | UNIT_FLAG_NOT_SELECTABLE
void conquestTurnBosses(LocalIcRuntime& state,bool on) {
    for(const auto guid:state.bosses)if(auto* b=guid?npc(guid):nullptr) {
        const auto* def=content->npc(b->entry);
        b->npcUnitFlagsOverride=true;b->npcUnitFlags=(def?def->unitFlags:0u)|(on?0u:kLocalIcBossHiddenFlags);
    }
}
// RewardHonorToTeam(amount): the raw honor through the AB award path.
void awardConquestTeam(uint64_t match,LocalIcTeam team,uint32_t honor,const std::vector<LocalRealmPlayer*>& players) {
    if(team==LocalIcTeam::Neutral||!honor)return;
    LocalAbRewardEvent event;event.team=uint8_t(team);event.honorAwards=1;event.honorPerAward=honor;event.map=kLocalIsleOfConquestMap;
    awardArathiBasinTeam(match,event,players);
}
// CastSpellOnTeam / RemoveAuraOnTeam of the refinery's and quarry's siege buffs.
void conquestTeamBuff(const LocalPvpInstance& world,LocalIcTeam team,uint32_t spellId,bool apply,const std::vector<LocalRealmPlayer*>& players) {
    const auto* d=content->spell(spellId);
    for(auto* p:players) {
        if(!p||p->mapId!=world.mapId||p->instanceId!=world.id)continue;
        const auto member=std::find_if(world.members.begin(),world.members.end(),[&](const auto& m){return m.guid==p->guid&&!m.departed&&m.team<2;});
        if(member==world.members.end()||localIcTeamOf(member->team)!=team)continue;
        if(apply){if(d&&d->triggeredOnly&&d->unsupportedReason.empty()&&!p->dead)(void)localApplyItemTriggeredAura(*p,*content,*d,p->guid);}
        else std::erase_if(p->statAuras,[&](const auto& a){return a.spellId==spellId;});
    }
}
// HandleKillPlayer: a player's death by an enemy player costs the victim's team a reinforcement.
void conquestPlayerKilled(LocalPvpInstance& world,uint64_t victim,uint64_t killer,const std::vector<LocalRealmPlayer*>& players) {
    if(world.arena||world.mapId!=kLocalIsleOfConquestMap||!killer||killer==victim)return;
    const auto state=conquestObjectives.find(world.match);
    if(state==conquestObjectives.end()||state->second.rules.finished())return;
    const auto v=std::find_if(world.members.begin(),world.members.end(),[&](const auto& m){return m.guid==victim&&!m.departed&&m.team<2;});
    const auto k=std::find_if(world.members.begin(),world.members.end(),[&](const auto& m){return m.guid==killer&&!m.departed&&m.team<2;});
    if(v==world.members.end()||k==world.members.end()||v->team==k->team)return;
    (void)state->second.rules.playerKilled(localIcTeamOf(v->team),localIcTeamOf(k->team));
    handleConquestEvents(state->second,world,players);
}
// HandleKillUnit: a boss's death ends the match (WINNER_HONOR_AMOUNT to the winners).
void conquestUnitKilled(const LocalRealmNpc& n,const std::vector<LocalRealmPlayer*>& players) {
    // a vehicle a player destroyed: Xinef's respawnMap (demolishers, siege engines, glaive throwers and
    // catapults; not the keep cannons).
    if(localIcVehicleEntry(n.entry)&&n.entry!=kLocalIcKeepCannonEntry)
        for(auto& [match,state]:conquestObjectives) {
            const auto mark=[&](LocalIcRuntime::Vehicle& v){if(v.guid==n.guid)v.respawnAt=state.clockMs+kLocalIcVehicleRespawnMs;};
            for(auto& team:state.demolishers)for(auto& v:team)mark(v);
            for(auto& v:state.sieges)mark(v);
            for(auto& team:state.glaives)for(auto& v:team)mark(v);
            for(auto& team:state.catapults)for(auto& v:team)mark(v);
        }
    if(n.entry!=kLocalIcAllianceBoss&&n.entry!=kLocalIcHordeBoss)return;
    for(auto& [match,state]:conquestObjectives) {
        if(std::find(state.bosses.begin(),state.bosses.end(),n.guid)==state.bosses.end())continue;
        LocalPvpInstance* world=nullptr;for(auto& w:pvpInstances)if(w.match==match){world=&w;break;}
        if(!world||!state.rules.bossKilled(n.entry))continue;
        handleConquestEvents(state,*world,players);
    }
}
// The host's side of the rules' events.
void handleConquestEvents(LocalIcRuntime& state,LocalPvpInstance& world,const std::vector<LocalRealmPlayer*>& players) {
    bool guides=false,views=false;
    for(const auto& event:state.rules.drainEvents()) {
        switch(event.kind) {
            case LocalIcEventKind::NodeCaptured: case LocalIcEventKind::NodeDefended: // HandleCapturedNodes
                if(event.index>=size_t(LocalIcNodeId::Docks)){state.guideTeams[event.index-2]=event.team;guides=true;}
                conquestCapturedVehicles(state,world,event.index,event.team,event.recapture,players); // 4.950
                if(event.index==size_t(LocalIcNodeId::Refinery)||event.index==size_t(LocalIcNodeId::Quarry)) {
                    const auto spell=event.index==size_t(LocalIcNodeId::Refinery)?kLocalIcOilRefinerySpell:kLocalIcQuarrySpell;
                    conquestTeamBuff(world,localIcOther(event.team),spell,false,players);
                    conquestTeamBuff(world,event.team,spell,true,players);
                }
                views=true;break;
            case LocalIcEventKind::NodeAssaulted: // HandleContestedNodes: the previous owners lose the siege buff
                conquestContestedVehicles(state,event.index,event.team,players); // 4.950
                if(event.index==size_t(LocalIcNodeId::Refinery)||event.index==size_t(LocalIcNodeId::Quarry))
                    conquestTeamBuff(world,localIcOther(event.team),event.index==size_t(LocalIcNodeId::Refinery)?kLocalIcOilRefinerySpell:kLocalIcQuarrySpell,false,players);
                views=true;break;
            case LocalIcEventKind::ReviveRelocate: // the assaulted point's guide leaves (not the refinery's or quarry's)
                if(event.index>=size_t(LocalIcNodeId::Docks)){state.guideTeams[event.index-2]=LocalIcTeam::Neutral;guides=true;}
                break;
            case LocalIcEventKind::DocksRespawnCheck: case LocalIcEventKind::WorkshopRespawnCheck: // 4.950
                conquestRespawnVehicles(state,world,event.kind==LocalIcEventKind::DocksRespawnCheck,event.team,players);break;
            case LocalIcEventKind::ResourceTick: awardConquestTeam(world.match,event.team,kLocalIcResourceHonor,players);break;
            case LocalIcEventKind::GateDestroyed: conquestTurnBosses(state,true);views=true;break;
            case LocalIcEventKind::DoorsClosed: case LocalIcEventKind::GateDamaged: views=true;break;
            case LocalIcEventKind::MatchEnded:
                if(event.boss)awardConquestTeam(world.match,event.team,kLocalIcWinnerHonor,players);
                if(uint8_t(event.team)<2)battlegroundWinAchievements(world.match,uint8_t(event.team),players);
                views=true;break;
            default: break;
        }
        LOG_INFO("[LOCAL_IC] event match=",world.match," kind=",unsigned(event.kind)," index=",unsigned(event.index)," team=",unsigned(event.team));
    }
    if(guides&&!state.rules.finished()) {
        std::string error;if(!syncConquestSpiritGuides(world.match,error))LOG_WARNING("[LOCAL_IC] spirit guides match=",world.match,": ",error);
    }
    if(views)++transientObjectsRevision;
}
// GetClosestGraveyard with the graveyards' game_graveyard positions.
uint32_t conquestClosestGraveyard(const LocalIsleOfConquest& rules,LocalIcTeam team,float x,float y) const {
    std::array<LocalIcPosition,kLocalIcNodeCount+2> at{};
    for(size_t i=0;i<at.size();++i) {
        if(!kLocalIcGraveyardIds[i])continue;
        const auto grave=std::find_if(graveyards.begin(),graveyards.end(),[&](const auto& g){
            return g.id==kLocalIcGraveyardIds[i]&&g.mapId==kLocalIsleOfConquestMap;});
        if(grave==graveyards.end())return 0;
        at[i]={grave->x,grave->y,grave->z,0};
    }
    return rules.closestGraveyard(team,x,y,at);
}
bool tickIsleOfConquestObjectives(float seconds,const std::vector<LocalRealmPlayer*>& players) {
    if(!std::isfinite(seconds)||seconds<=0)return false;
    bool changed=false;
    for(const auto death:std::exchange(pendingConquestDeaths,{}))
        for(auto& w:pvpInstances)if(w.match==death.match){conquestPlayerKilled(w,death.victim,death.killer,players);changed=true;break;}
    for(auto& [match,state]:conquestObjectives) {
        if(!activePvpMatches.count(match)||state.rules.finished())continue;
        LocalPvpInstance* world=nullptr;for(auto& w:pvpInstances)if(w.match==match){world=&w;break;}
        if(!world||world->arena||world->mapId!=kLocalIsleOfConquestMap)continue;
        state.carryMs+=double(seconds)*1000.0;
        const auto diff=uint32_t(std::min(state.carryMs,86400000.0));state.carryMs-=diff;
        if(!diff)continue;
        // STATUS_IN_PROGRESS: the active match (the director's start delay already passed) opens the doors.
        if(state.rules.status()==LocalIcStatus::NotStarted)(void)state.rules.setInProgress();
        state.clockMs+=diff;
        if(tickConquestBombs(*world,state,diff,players))changed=true; // 4.950 (its gate events drain with the rules')
        const auto before=state.rules.nodes();const auto gates=state.rules.gates();const auto pools=state.rules.reinforcements();
        (void)state.rules.advance(diff);
        handleConquestEvents(state,*world,players);
        changed=changed||before!=state.rules.nodes()||gates!=state.rules.gates()||pools!=state.rules.reinforcements();
    }
    return changed;
}

// BattlegroundIC's vehicles. A slot's vehicle in its team's faction (SetFaction(BG_IC_Factions[team])).
static uint32_t localIcFaction(LocalIcTeam team){return kLocalIcFactions[team==LocalIcTeam::Horde?1:0];}
static size_t localIcTeamIndex(LocalIcTeam team){return team==LocalIcTeam::Horde?1:0;}
bool conquestVehicleInUse(uint64_t guid,const std::vector<LocalRealmPlayer*>& players) const {
    return std::any_of(players.begin(),players.end(),[&](const auto* p){return p&&p->vehicleGuid==guid;});
}
// AddCreature unless GetCreature finds the slot's creature (alive or dead).
void conquestAddVehicle(LocalIcRuntime::Vehicle& slot,const LocalPvpInstance& world,uint32_t entry,const LocalIcPosition& at,LocalIcTeam team) {
    if(slot.guid&&npc(slot.guid))return;
    slot.guid=spawnStrandCreature(world,entry,localIcAsSa(at),localIcFaction(team),0);
    if(!slot.guid)LOG_WARNING("[LOCAL_IC] vehicle spawn failed entry=",entry);
}
// DelCreature of an unused vehicle (respawnMap.erase).
void conquestRemoveUnusedVehicle(LocalIcRuntime::Vehicle& slot,const std::vector<LocalRealmPlayer*>& players) {
    if(!slot.guid||!npc(slot.guid)||conquestVehicleInUse(slot.guid,players))return;
    despawnStrandCreature(slot.guid,players);slot.respawnAt=0;
}
// HandleCapturedNodes: the docks (not on a recapture) bring the team's glaive throwers and catapults; the workshop
// its demolishers, the siege engine (the other team's unused one dies, the new one's respawnMap set) and the
// Seaforium piles in the owner's faction.
void conquestCapturedVehicles(LocalIcRuntime& state,const LocalPvpInstance& world,uint8_t node,LocalIcTeam team,bool recapture,const std::vector<LocalRealmPlayer*>& players) {
    if(team==LocalIcTeam::Neutral)return;
    const auto t=localIcTeamIndex(team);
    if(node==size_t(LocalIcNodeId::Docks)) {
        if(recapture)return;
        for(size_t i=0;i<kLocalIcGlaiveCount;++i)conquestAddVehicle(state.glaives[t][i],world,kLocalIcGlaiveThrowerEntries[t],kLocalIcDocksGlaives[i],team);
        for(size_t i=0;i<kLocalIcCatapultCount;++i)conquestAddVehicle(state.catapults[t][i],world,kLocalIcCatapultEntry,kLocalIcDocksCatapults[i],team);
    } else if(node==size_t(LocalIcNodeId::Workshop)) {
        for(size_t i=0;i<kLocalIcDemolisherCount;++i)conquestAddVehicle(state.demolishers[t][i],world,kLocalIcDemolisherEntry,kLocalIcWorkshopVehicles[i],team);
        auto& opposite=state.sieges[1-t];
        if(auto* o=opposite.guid?npc(opposite.guid):nullptr;o&&!o->dead&&o->health&&!conquestVehicleInUse(o->guid,players))
            killNpcByNpc(*o,*o,players); // Unit::Kill(oppositeSiege, oppositeSiege): no killer, no respawnMap
        conquestAddVehicle(state.sieges[t],world,kLocalIcSiegeEngineEntries[t],kLocalIcWorkshopVehicles[4],team);
        if(state.sieges[t].guid)state.sieges[t].respawnAt=state.clockMs+kLocalIcVehicleRespawnMs;
        state.workshopPileTeam=team;state.workshopPileRespawnMs.fill(0);
        for(size_t i=0;i<kLocalIcWorkshopPileCount;++i) {
            const auto& at=kLocalIcWorkshopPiles[i];
            state.workshopPiles[i]={nextEyeOfTheStormObjectGuid(),kLocalIcBombsEntry,kLocalIsleOfConquestMap,world.id,at.x,at.y,at.z,at.orientation};
        }
        ++transientObjectsRevision;
    }
}
// HandleContestedNodes: the previous owners' unused docks or workshop vehicles leave, the workshop's piles too.
void conquestContestedVehicles(LocalIcRuntime& state,uint8_t node,LocalIcTeam assaulter,const std::vector<LocalRealmPlayer*>& players) {
    if(assaulter==LocalIcTeam::Neutral)return;
    const auto previous=1-localIcTeamIndex(assaulter);
    if(node==size_t(LocalIcNodeId::Docks)) {
        for(auto& v:state.glaives[previous])conquestRemoveUnusedVehicle(v,players);
        for(auto& v:state.catapults[previous])conquestRemoveUnusedVehicle(v,players);
    } else if(node==size_t(LocalIcNodeId::Workshop)) {
        state.workshopPileTeam=LocalIcTeam::Neutral;++transientObjectsRevision;
        for(auto& v:state.demolishers[previous])conquestRemoveUnusedVehicle(v,players);
        conquestRemoveUnusedVehicle(state.sieges[previous],players);
    }
}
// PostUpdateImpl's checks: a dead vehicle of the owner whose respawnMap time passed is relocated and respawned.
// The workshop's check skips its demolishers while the siege engine is dead without a due respawn (the
// reference's continue).
bool conquestRespawnVehicle(LocalIcRuntime& state,LocalIcRuntime::Vehicle& slot,const LocalPvpInstance& world,uint32_t entry,const LocalIcPosition& at,LocalIcTeam team,const std::vector<LocalRealmPlayer*>& players) {
    const auto* v=slot.guid?npc(slot.guid):nullptr;
    if(!v||(!v->dead&&v->health))return true;
    if(!slot.respawnAt||state.clockMs<slot.respawnAt)return false;
    despawnStrandCreature(slot.guid,players);slot.respawnAt=0;
    slot.guid=spawnStrandCreature(world,entry,localIcAsSa(at),localIcFaction(team),0);
    LOG_INFO("[LOCAL_IC] vehicle respawned entry=",entry," match=",world.match);
    return true;
}
void conquestRespawnVehicles(LocalIcRuntime& state,const LocalPvpInstance& world,bool docks,LocalIcTeam team,const std::vector<LocalRealmPlayer*>& players) {
    if(team==LocalIcTeam::Neutral)return;
    const auto t=localIcTeamIndex(team);
    if(docks) {
        for(size_t i=0;i<kLocalIcCatapultCount;++i)(void)conquestRespawnVehicle(state,state.catapults[t][i],world,kLocalIcCatapultEntry,kLocalIcDocksCatapults[i],team,players);
        for(size_t i=0;i<kLocalIcGlaiveCount;++i)(void)conquestRespawnVehicle(state,state.glaives[t][i],world,kLocalIcGlaiveThrowerEntries[t],kLocalIcDocksGlaives[i],team,players);
        return;
    }
    if(!conquestRespawnVehicle(state,state.sieges[t],world,kLocalIcSiegeEngineEntries[t],kLocalIcWorkshopVehicles[4],team,players))return;
    for(size_t i=0;i<kLocalIcDemolisherCount;++i)(void)conquestRespawnVehicle(state,state.demolishers[t][i],world,kLocalIcDemolisherEntry,kLocalIcWorkshopVehicles[i],team,players);
}
// Spell::EffectGameObjectDamage at every keep gate in range (GameObject::IsInRange3d) for a team's source.
bool damageConquestGatesAt(LocalPvpInstance& world,LocalIcRuntime& state,LocalIcTeam team,uint32_t spellId,float x,float y,float z,const std::vector<LocalRealmPlayer*>& players) {
    const auto* spec=localIcBuildingDamage(spellId);
    if(!spec||state.rules.finished()||team==LocalIcTeam::Neutral)return false;
    bool changed=false;
    for(size_t i=0;i<kLocalIcGateCount;++i) {
        const auto* t=objectTemplate(kLocalIcGates[i].entry);if(!t)continue;
        const auto* bounds=localFindGameObjectDisplayBounds(gameObjectBounds,t->displayId);
        const auto& at=kLocalIcGates[i].at;
        if(!localSaGameObjectInRange3d(bounds!=nullptr,bounds?bounds->minimum:std::array<float,3>{},bounds?bounds->maximum:std::array<float,3>{},
                                       t->size,LocalSaPosition{at.x,at.y,at.z,at.orientation},x,y,z,spec->radius))continue;
        changed=state.rules.damageGate(i,spec->damage,team)||changed;
    }
    if(changed)handleConquestEvents(state,world,players);
    return changed;
}
// A vehicle projectile's impact (the shooter's team).
bool damageConquestGates(LocalRealmPlayer& source,uint32_t spellId,float x,float y,float z,const std::vector<LocalRealmPlayer*>& players) {
    auto* world=scoreWorld(source);
    if(!localIcBuildingDamage(spellId)||!world||world->arena||world->mapId!=kLocalIsleOfConquestMap||!activePvpMatches.count(world->match))return false;
    const auto found=conquestObjectives.find(world->match);
    if(found==conquestObjectives.end()||found->second.rules.finished())return false;
    const auto member=std::find_if(world->members.begin(),world->members.end(),[&](const auto& m){return m.guid==source.guid&&!m.departed&&m.team<2;});
    if(member==world->members.end())return false;
    return damageConquestGatesAt(*world,found->second,localIcTeamOf(member->team),spellId,x,y,z,players);
}
static bool conquestChargeRoom(const LocalIcRuntime& state){return state.charges.size()<kLocalIcDynamicObjectViews;}
// GameObject::Use of a Seaforium pile (a consumable GOOBER casting its CREATE_ITEM spell): the pile's faction
// must be the user's, the item's MaxCount and the bags allow it; the pile comes back 10 s later.
bool takeConquestBomb(LocalIcRuntime& state,LocalRealmPlayer& p,LocalIcTeam team,uint64_t object,std::string& result) {
    const auto reject=[&](const char* why){result=why;return false;};
    const LocalTransientObjectView* at=nullptr;uint32_t* respawn=nullptr;LocalIcTeam owner=LocalIcTeam::Neutral;uint32_t item=0;
    if(state.workshopPileTeam!=LocalIcTeam::Neutral)
        for(size_t i=0;i<kLocalIcWorkshopPileCount;++i)if(!state.workshopPileRespawnMs[i]&&state.workshopPiles[i].guid==object)
            {at=&state.workshopPiles[i];respawn=&state.workshopPileRespawnMs[i];owner=state.workshopPileTeam;item=kLocalIcBombItem;}
    for(size_t i=0;i<kLocalIcHugePileCount;++i)if(!state.hugePileRespawnMs[i]&&state.hugePiles[i].guid==object)
        {at=&state.hugePiles[i];respawn=&state.hugePileRespawnMs[i];owner=localIcHugePileTeam(i);item=kLocalIcHugeBombItem;}
    if(!at)return reject("That is not an Isle of Conquest objective");
    if(owner!=team)return reject("You can't use that");
    const auto* definition=objectTemplate(at->entry);
    if(!definition||!localAbBannerWithinUseRadius(p.x,p.y,p.z,{at->x,at->y,at->z,at->orientation},definition->size))return reject("You are too far away");
    const auto* def=content->item(item);
    if(!def)return reject("Seaforium Bombs are not available");
    if(def->maxCount&&totalItem(p,item)>=def->maxCount)return reject("You can't carry any more of those items");
    if(!addItem(p,*content,item,1))return reject("Inventory is full");
    *respawn=kLocalIcPileRespawnMs;++transientObjectsRevision;
    LOG_INFO("[LOCAL_IC] seaforium taken by=",p.guid," item=",item);
    result=def->name;return true;
}
// Place (Huge) Seaforium Bomb: the charge 5 yd in front of the caster (TARGET_DEST_CASTER_FRONT), the item spent.
bool placeConquestCharge(const LocalPvpInstance& world,LocalIcRuntime& state,LocalRealmPlayer& p,uint8_t team,uint32_t item,std::string& result) {
    const auto reject=[&](const char* why){result=why;return false;};
    if(!totalItem(p,item))return reject("Item is not in your inventory");
    if(!conquestChargeRoom(state))return reject("Too many Seaforium charges");
    const bool huge=item==kLocalIcHugeBombItem;const auto entry=huge?kLocalIcHugeChargeEntry:kLocalIcChargeEntry;
    const auto* definition=objectTemplate(entry);
    if(!definition||!definition->displayId)return reject("Missing actual Seaforium charge template");
    LocalIcRuntime::Charge charge;
    const float x=p.x+kLocalIcChargeDistance*std::cos(p.orientation),y=p.y+kLocalIcChargeDistance*std::sin(p.orientation);
    charge.view={nextEyeOfTheStormObjectGuid(),entry,world.mapId,world.id,x,y,p.z,p.orientation};
    if(!charge.view.guid)return reject("Cannot allocate Seaforium charge identity");
    removeItem(p,item,1);
    charge.owner=p.guid;charge.team=team;charge.armMs=kLocalIcChargeArmMs;charge.huge=huge;
    state.charges.push_back(charge);++transientObjectsRevision;
    LOG_INFO("[LOCAL_IC] seaforium placed by=",p.guid," huge=",huge," at=",x,",",y,",",p.z);
    result=huge?"Huge Seaforium Bomb placed":"Seaforium Bomb placed";return true;
}
// The piles' respawn and the charges' blast (the bomb trap's 10 s): the fire at the enemies within 10 yd, the
// building damage at the enemy gates.
bool tickConquestBombs(LocalPvpInstance& world,LocalIcRuntime& state,uint32_t diff,const std::vector<LocalRealmPlayer*>& players) {
    bool changed=false;
    const auto count=[&](uint32_t& ms){if(!ms)return;ms-=std::min(ms,diff);if(!ms){changed=true;++transientObjectsRevision;}};
    for(auto& ms:state.workshopPileRespawnMs)count(ms);
    for(auto& ms:state.hugePileRespawnMs)count(ms);
    std::vector<LocalIcRuntime::Charge> blowing;
    for(auto& charge:state.charges){charge.armMs-=std::min(charge.armMs,diff);if(!charge.armMs)blowing.push_back(charge);}
    std::erase_if(state.charges,[](const auto& charge){return !charge.armMs;});
    for(const auto& charge:blowing) {
        changed=true;++transientObjectsRevision;
        auto* owner=player(charge.owner,players);
        if(owner&&(owner->mapId!=world.mapId||owner->instanceId!=world.id))owner=nullptr;
        const uint8_t level=owner?owner->level:80;
        const auto spell=charge.huge?kLocalIcHugeBlastSpell:kLocalIcBlastSpell;
        LOG_INFO("[LOCAL_IC] seaforium blast match=",world.match," owner=",charge.owner," huge=",charge.huge);
        for(auto* p:players) {
            if(!p||p->mapId!=world.mapId||p->instanceId!=world.id||p->dead||p->ghost||!p->health)continue;
            const auto member=std::find_if(world.members.begin(),world.members.end(),[&](const auto& m){return m.guid==p->guid&&!m.departed&&m.team<2;});
            if(member==world.members.end()||member->team==charge.team)continue;
            const float dx=p->x-charge.view.x,dy=p->y-charge.view.y,dz=p->z-charge.view.z;
            if(dx*dx+dy*dy+dz*dz>kLocalIcBlastRadius*kLocalIcBlastRadius)continue;
            blastPlayerBySpell(*p,owner,charge.owner,level,spell,charge.huge?kLocalIcHugeBlastDamage:kLocalIcBlastDamage,kLocalIcBlastSchoolMask,players);
        }
        (void)damageConquestGatesAt(world,state,localIcTeamOf(charge.team),spell,charge.view.x,charge.view.y,charge.view.z,players);
    }
    return changed;
}
