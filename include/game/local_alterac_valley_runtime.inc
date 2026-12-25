// Alterac Valley host runtime (BattlegroundAV): the rules of LocalAlteracValley fed with the banner
// clicks and the player kills, the fifteen node banners every viewer sees, the spirit guides of the held
// graveyards and the two main ones, the honor and reputation rewards and the match end.
struct LocalAvRuntime {
    LocalAlteracValley rules;
    uint64_t world=0;
    uint8_t rewardMaxLevel=0;
    std::array<LocalTransientObjectView,kLocalAvNodeCount> banners{}; // at BG_AV_ObjectPos[node]; the entry follows the node
    std::array<uint64_t,kLocalAvSpiritPlaces> guides{};               // AV_CPLACE_SPIRIT_*: seven nodes, the two main ones
    std::array<uint64_t,2> mineBosses{};                               // 4.912 the boss of each mine's current owner
    std::array<LocalAvTeam,2> mineBossOwners{LocalAvTeam::Neutral,LocalAvTeam::Neutral}; // the owners the bosses stand for
    // the quest chests (BG_AV_OBJECT_MINE_SUPPLY_N/S, BG_AV_OBJECT_FROSTWOLF/STORMPIKE_BANNER): the placed
    // object of each slot, the ms until a looted one returns, whether the slot was placed once.
    std::array<uint64_t,24> questObjects{};
    std::array<uint32_t,24> questObjectRespawnMs{};
    std::array<bool,24> questObjectPlaced{};
};
// BattlegroundAV::SetupBattleground's quest chests at BG_AV_ObjectPos: the ten Irondeep Supplies
// (AV_OPLACE_MINE_SUPPLY_N 127-136), the twelve Coldtooth Supplies (AV_OPLACE_MINE_SUPPLY_S 137-148) and the
// Frostwolf and Stormpike Banners (AV_OPLACE_FROSTWOLF_BANNER 159, AV_OPLACE_STORMPIKE_BANNER 160).
static constexpr uint32_t kLocalAvIrondeepSupplies=178785u,kLocalAvColdtoothSupplies=178784u; // BG_AV_OBJECTID_MINE_N / _S
static uint32_t localAvQuestObjectEntry(size_t slot) {
    return slot<10?kLocalAvIrondeepSupplies:slot<22?kLocalAvColdtoothSupplies:slot==22?179025u:179024u;
}
static size_t localAvQuestObjectPlace(size_t slot){return slot<22?127+slot:slot==22?159:160;}
// StartingEventOpenDoors: SpawnBGObject(MINE_SUPPLY, RESPAWN_IMMEDIATELY, 5 * MINUTE) - a looted supply crate (consumable)
// returns after five minutes; a banner (chest restock time 1 s, not consumable) stays, so a looted one returns at once.
static uint32_t localAvQuestObjectRespawnMs(size_t slot){return slot<22?300000u:1000u;}
// BattlegroundAV::PlayerCanDoMineQuest (GameObject::ActivateToQuest, Player::SendLoot): a mine's supplies only
// for the team that owns that mine.
bool alteracValleyMineQuestAllowed(const LocalTransientObject& o,const LocalRealmPlayer& p) const {
    if(o.mapId!=kLocalAlteracValleyMap||(o.entry!=kLocalAvIrondeepSupplies&&o.entry!=kLocalAvColdtoothSupplies))return true;
    const auto* world=pvpWorldFor(p);
    if(!world||world->arena||world->mapId!=kLocalAlteracValleyMap||world->id!=o.instanceId)return true;
    const auto found=alteracObjectives.find(world->match);
    if(found==alteracObjectives.end())return true;
    const auto member=std::find_if(world->members.begin(),world->members.end(),[&](const auto& m){return m.guid==p.guid&&!m.departed&&m.team<2;});
    if(member==world->members.end())return false;
    const size_t mine=o.entry==kLocalAvIrondeepSupplies?0:1; // AV_NORTH_MINE, AV_SOUTH_MINE
    return found->second.rules.mines()[mine]==(member->team==0?LocalAvTeam::Alliance:LocalAvTeam::Horde);
}
// the quest chests' placement and their return after a loot (the summoned-chest use path despawns a looted one).
bool tickAlteracValleyQuestObjects(LocalAvRuntime& state,const LocalPvpInstance& world,uint32_t ms,const std::vector<LocalRealmPlayer*>& players) {
    bool changed=false;
    for(size_t slot=0;slot<state.questObjects.size();++slot) {
        if(state.questObjects[slot]&&transientObject(state.questObjects[slot]))continue;
        if(state.questObjects[slot]){state.questObjects[slot]=0;state.questObjectRespawnMs[slot]=localAvQuestObjectRespawnMs(slot);}
        if(state.questObjectPlaced[slot]) {
            if(state.questObjectRespawnMs[slot]>ms){state.questObjectRespawnMs[slot]-=ms;continue;}
            state.questObjectRespawnMs[slot]=0;
        }
        const auto& pos=kLocalAvObjectPos[localAvQuestObjectPlace(slot)];
        // RESPAWN_ONE_DAY: the object stays for the match (removed with the battleground).
        if(auto* o=placeObject({0,0,world.mapId,world.id,0},localAvQuestObjectEntry(slot),pos.x,pos.y,pos.z,pos.orientation,86400000u,false,0,0,players)) {
            state.questObjects[slot]=o->guid;state.questObjectPlaced[slot]=true;changed=true;
        } else {state.questObjectPlaced[slot]=true;state.questObjectRespawnMs[slot]=60000u;} // a refused placement is retried
    }
    return changed;
}
static constexpr size_t kLocalAvObjectViews=kLocalAvNodeCount;
std::map<uint64_t,LocalAvRuntime> alteracObjectives;
size_t alteracValleyReservedObjectViews() const {
    size_t count=0;for(const auto& entry:alteracObjectives)if(!entry.second.rules.finished())count+=kLocalAvObjectViews;return count;
}
std::vector<LocalTransientObjectView> alteracValleyObjectViews() const {
    std::vector<LocalTransientObjectView> result;
    for(const auto& [match,state]:alteracObjectives) {
        const auto world=std::find_if(pvpInstances.begin(),pvpInstances.end(),[&](const auto& w){return w.match==match;});
        if(state.rules.finished()||!activePvpMatches.count(match)||world==pvpInstances.end()||world->arena||
           world->mapId!=kLocalAlteracValleyMap)continue;
        for(size_t node=0;node<kLocalAvNodeCount;++node) {
            auto banner=state.banners[node];banner.entry=localAvBannerEntry(node,state.rules.nodes()[node]);
            if(banner.entry)result.push_back(banner);
        }
    }
    return result;
}
// PopulateNode / EventPlayerAssaultsPoint: a node graveyard's guide stands for its owner while the node is
// controlled; a lost guide moves the ghosts waiting at it (RelocateDeadPlayers, the shared retiring path).
bool syncAlteracValleySpiritGuides(uint64_t match,std::string& error) {
    const auto reject=[&](const char* why){error=why;return false;};
    const auto state=alteracObjectives.find(match);
    const auto world=std::find_if(pvpInstances.begin(),pvpInstances.end(),[&](const auto& w){return w.match==match;});
    if(state==alteracObjectives.end()||world==pvpInstances.end()||world->arena||world->mapId!=kLocalAlteracValleyMap)
        return reject("No Alterac Valley objective authority for spirit guides");
    auto identities=state->second.guides;
    std::vector<std::pair<size_t,LocalRealmNpc>> staged;
    uint32_t serial=nextNpcSummonSerial;
    for(size_t slot=0;slot<kLocalAvSpiritPlaces;++slot) {
        const auto* existing=identities[slot]?npc(identities[slot]):nullptr;
        if(identities[slot]&&(!existing||existing->mapId!=world->mapId||existing->instanceId!=world->id||
            existing->dead||!existing->health||!existing->combatEpoch||!(npcEffectiveFlags(*existing)&0x8000u)))
            return reject("Alterac Valley guide lifecycle changed; explicit rebuild required");
        const auto entry=localAvSpiritGuideEntry(state->second.rules,slot);
        if(!entry||(existing&&existing->entry==entry))continue;
        const auto* definition=content->npc(entry);
        if(!definition||!definition->health||!definition->displayId||!(npcBaseFlags(*definition)&0x8000u))
            return reject("Missing actual Alterac Valley spirit guide creature template/model/flags");
        if(npcs.size()+staged.size()+1>MaxNpcs||npcs.size()+staged.size()+1>npcs.capacity())
            return reject("No creature capacity for Alterac Valley spirit guides");
        const auto& pos=kLocalAvCreaturePos[slot];
        LocalNpcSpawn spawn;spawn.entry=entry;spawn.mapId=world->mapId;
        spawn.x=pos.x;spawn.y=pos.y;spawn.z=pos.z;spawn.orientation=pos.orientation;
        bool allocated=false;
        for(size_t attempt=0;attempt<MaxNpcs+8;++attempt) {
            serial=(serial+1)&0x3fffffffu;if(!serial)serial=1;
            spawn.id=0x40000000u|serial;
            const auto guid=NpcPrefix|(uint64_t(world->id)<<32)|spawn.id;
            if(npc(guid)||std::any_of(staged.begin(),staged.end(),[&](const auto& n){return n.second.guid==guid;})||
                std::any_of(content->spawns.begin(),content->spawns.end(),[&](const auto& s){return s.id==spawn.id;}))continue;
            allocated=true;break;
        }
        if(!allocated)return reject("Alterac Valley spirit guide identity allocation exhausted");
        auto actor=makeNpcAtEpoch(spawn,world->id,allocateNpcEpoch());actor.bgSpiritChannel=true;
        staged.emplace_back(slot,std::move(actor));
    }
    for(size_t slot=0;slot<kLocalAvSpiritPlaces;++slot)if(identities[slot]) {
        const auto* existing=npc(identities[slot]);
        if(localAvSpiritGuideEntry(state->second.rules,slot)==existing->entry)continue;
        AbRetiringSpiritGuide retiring;retiring.match=match;retiring.guide=existing->guid;retiring.epoch=existing->combatEpoch;
        if(const auto wave=bgResurrectionWaves.find(match);wave!=bgResurrectionWaves.end()) {
            for(const auto& ticket:wave->second.waiting)if(ticket.second.guide==retiring.guide)retiring.tickets.push_back(ticket.second);
            for(const auto& ticket:wave->second.pending)if(ticket.guide==retiring.guide)retiring.tickets.push_back(ticket);
            std::erase_if(wave->second.waiting,[&](const auto& ticket){return ticket.second.guide==retiring.guide;});
            std::erase_if(wave->second.pending,[&](const auto& ticket){return ticket.guide==retiring.guide;});
        }
        abRetiringSpiritGuides.push_back(std::move(retiring));identities[slot]=0;
    }
    for(auto& [slot,actor]:staged){identities[slot]=actor.guid;npcs.push_back(std::move(actor));}
    state->second.guides=identities;nextNpcSummonSerial=serial;error.clear();return true;
}
// ChangeMineOwner: the mine's boss for its owner stands at AV_CPLACE_MINE_*_3; a changed owner replaces it
// (a dead one stays a corpse until then). The miners and the south mine's vermin are not placed.
bool syncAlteracValleyMineBosses(uint64_t match,std::string& error) {
    const auto reject=[&](const char* why){error=why;return false;};
    const auto state=alteracObjectives.find(match);
    const auto world=std::find_if(pvpInstances.begin(),pvpInstances.end(),[&](const auto& w){return w.match==match;});
    if(state==alteracObjectives.end()||world==pvpInstances.end()||world->arena||world->mapId!=kLocalAlteracValleyMap)
        return reject("No Alterac Valley objective authority for the mines");
    auto identities=state->second.mineBosses;
    uint32_t serial=nextNpcSummonSerial;
    for(size_t mine=0;mine<2;++mine) {
        const auto entry=localAvMineBossEntry(state->second.rules,mine);
        const auto* existing=identities[mine]?npc(identities[mine]):nullptr;
        if(existing&&existing->entry==entry)continue;
        const auto* definition=content->npc(entry);
        if(!definition||!definition->health||!definition->displayId)return reject("Missing actual Alterac Valley mine boss template");
        if(npcs.size()+1>MaxNpcs||npcs.size()+1>npcs.capacity())return reject("No creature capacity for an Alterac Valley mine boss");
        const auto& pos=kLocalAvCreaturePos[kLocalAvMineBossPlaces[mine]];
        LocalNpcSpawn spawn;spawn.entry=entry;spawn.mapId=world->mapId;
        spawn.x=pos.x;spawn.y=pos.y;spawn.z=pos.z;spawn.orientation=pos.orientation;
        bool allocated=false;
        for(size_t attempt=0;attempt<MaxNpcs+8;++attempt) {
            serial=(serial+1)&0x3fffffffu;if(!serial)serial=1;
            spawn.id=0x40000000u|serial;
            const auto guid=NpcPrefix|(uint64_t(world->id)<<32)|spawn.id;
            if(npc(guid)||std::any_of(content->spawns.begin(),content->spawns.end(),[&](const auto& s){return s.id==spawn.id;}))continue;
            allocated=true;break;
        }
        if(!allocated)return reject("Alterac Valley mine boss identity allocation exhausted");
        if(existing){const auto old=existing->guid;std::erase_if(npcs,[&](const auto& n){return n.guid==old;});}
        auto actor=makeNpcAtEpoch(spawn,world->id,allocateNpcEpoch());
        identities[mine]=actor.guid;npcs.push_back(std::move(actor));
    }
    state->second.mineBosses=identities;state->second.mineBossOwners=state->second.rules.mines();
    nextNpcSummonSerial=serial;error.clear();return true;
}
// RewardHonorToTeam(GetBonusHonorFromKill(kills)) and RewardReputationToTeam(730/729, amount) through the shared path.
void awardAlteracValleyTeam(uint64_t match,const LocalAvReward& reward,uint8_t maxLevel,const std::vector<LocalRealmPlayer*>& players) {
    if(reward.team==LocalAvTeam::Neutral||(!reward.kills&&!reward.reputation))return;
    LocalAbRewardEvent event;event.team=uint8_t(reward.team);event.map=kLocalAlteracValleyMap;
    if(reward.kills&&maxLevel){event.honorAwards=1;event.honorPerAward=localWsgBonusHonor(maxLevel,reward.kills);}
    event.reputation=reward.reputation;
    awardArathiBasinTeam(match,event,players);
}
// Battleground::HandleKillPlayer: the victim's team loses a reinforcement.
void alteracValleyPlayerKilled(const LocalPvpInstance& world,const LocalRealmPlayer& victim) {
    if(world.arena||world.mapId!=kLocalAlteracValleyMap||!activePvpMatches.count(world.match))return;
    const auto found=alteracObjectives.find(world.match);
    const auto member=std::find_if(world.members.begin(),world.members.end(),[&](const auto& m){return m.guid==victim.guid&&!m.departed&&m.team<2;});
    if(found==alteracObjectives.end()||member==world.members.end())return;
    found->second.rules.killPlayer(member->team==0?LocalAvTeam::Alliance:LocalAvTeam::Horde);
}
// BattlegroundAV::HandleKillUnit: a general's death ends the match for the killers, a captain's costs
// its side a hundred reinforcements (the mine bosses follow with the mine populations).
void alteracValleyUnitKilled(const LocalRealmNpc& n,const LocalRealmPlayer& killer) {
    if(n.mapId!=kLocalAlteracValleyMap)return;
    const auto* world=pvpWorldFor(killer);
    if(!world||world->arena||world->mapId!=kLocalAlteracValleyMap||world->id!=n.instanceId||!activePvpMatches.count(world->match))return;
    const auto found=alteracObjectives.find(world->match);
    if(found==alteracObjectives.end())return;
    auto& rules=found->second.rules;
    switch(n.entry) {
        // BattlegroundAV::HandleKillUnit: a general's death casts 23658 (QUEST_COMPLETE 7141/7142) on the other team.
        case 11948u:(void)rules.killBoss(LocalAvTeam::Alliance);    // Vanndar Stormpike
            battlegroundTeamQuestReward(world->match,1,{7141u,7142u},{const_cast<LocalRealmPlayer*>(&killer)});break;
        case 11946u:(void)rules.killBoss(LocalAvTeam::Horde);       // Drek'Thar
            battlegroundTeamQuestReward(world->match,0,{7141u,7142u},{const_cast<LocalRealmPlayer*>(&killer)});break;
        case 11949u:(void)rules.killCaptain(LocalAvTeam::Alliance);break; // Captain Balinda Stonehearth
        case 11947u:(void)rules.killCaptain(LocalAvTeam::Horde);break;    // Captain Galvangar
        default: {
            // a mine's boss: ChangeMineOwner to the killer's side and SCORE_MINES_CAPTURED.
            const auto mine=localAvMineOfBoss(n.entry);
            if(mine>=2||found->second.mineBosses[mine]!=n.guid)return;
            const auto member=std::find_if(world->members.begin(),world->members.end(),[&](const auto& m){return m.guid==killer.guid&&!m.departed&&m.team<2;});
            if(member==world->members.end())return;
            if(rules.changeMineOwner(mine,member->team==0?LocalAvTeam::Alliance:LocalAvTeam::Horde))
                if(auto* row=scoreRow(*const_cast<LocalPvpInstance*>(world),killer.guid))localPvpScoreAdd(row->minesCaptured,uint32_t(1));
            npcKillCredit(killer,13796u); // 4.1097 KilledMonsterCredit(BG_AV_QUEST_CREDIT_MINE)
        }
    }
    LOG_INFO("[LOCAL_AV] unit killed match=",world->match," entry=",n.entry," by=",killer.guid);
}
bool tickAlteracValleyObjectives(float seconds,const std::vector<LocalRealmPlayer*>& players) {
    if(!std::isfinite(seconds)||seconds<=0)return false;
    bool changed=false;
    for(auto& [match,state]:alteracObjectives) {
        if(!activePvpMatches.count(match))continue;
        const auto world=std::find_if(pvpInstances.begin(),pvpInstances.end(),[&](const auto& w){return w.match==match;});
        if(world==pvpInstances.end()||world->arena||world->mapId!=kLocalAlteracValleyMap)continue;
        if(!state.rules.finished()) // 4.1667 the mine supplies and the quest banners
            changed=tickAlteracValleyQuestObjects(state,*world,uint32_t(std::min(double(seconds)*1000.0,3600000.0)),players)||changed;
        const auto oldNodes=state.rules.nodes();
        const auto oldMines=state.mineBossOwners;
        const auto oldScores=std::array<int32_t,2>{state.rules.score(LocalAvTeam::Alliance),state.rules.score(LocalAvTeam::Horde)};
        const bool wasFinished=state.rules.finished();
        if(!wasFinished)(void)state.rules.advance(double(seconds)*1000.0);
        for(const auto& event:state.rules.drainEvents())
            LOG_INFO("[LOCAL_AV] event match=",match," kind=",unsigned(event.kind)," index=",unsigned(event.index)," team=",unsigned(event.team));
        for(const auto& reward:state.rules.drainRewards())awardAlteracValleyTeam(match,reward,state.rewardMaxLevel,players);
        if(!wasFinished&&state.rules.finished()&&uint8_t(state.rules.winner())<2)
            battlegroundWinAchievements(match,uint8_t(state.rules.winner()),players);
        const bool nodesChanged=oldNodes!=state.rules.nodes();
        if(nodesChanged||wasFinished!=state.rules.finished())++transientObjectsRevision;
        if(nodesChanged&&!state.rules.finished()) {
            std::string error;
            if(!syncAlteracValleySpiritGuides(match,error))LOG_WARNING("[LOCAL_AV] spirit guides match=",match,": ",error);
        }
        if(oldMines!=state.rules.mines()&&!state.rules.finished()) { // 4.912 the new owner's boss (a kill or the reclaim)
            std::string error;
            if(!syncAlteracValleyMineBosses(match,error))LOG_WARNING("[LOCAL_AV] mine bosses match=",match,": ",error);
            changed=true;
        }
        changed=changed||nodesChanged||wasFinished!=state.rules.finished()||
            oldScores[0]!=state.rules.score(LocalAvTeam::Alliance)||oldScores[1]!=state.rules.score(LocalAvTeam::Horde);
    }
    return changed;
}
