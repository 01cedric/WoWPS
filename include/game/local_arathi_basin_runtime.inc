// Host-owned rules only; visitor interaction, worldobjects, resurrection,
// score projection and rewards still gate actual Arathi Basin admission.
bool syncArathiBasinSpiritGuides(uint64_t match,std::string& error) {
    const auto reject=[&](const char* why){error=why;return false;};
    const auto state=arathiBasinObjectives.find(match);
    const auto world=std::find_if(pvpInstances.begin(),pvpInstances.end(),[&](const auto& w){return w.match==match;});
    if(state==arathiBasinObjectives.end()||world==pvpInstances.end()||world->arena||world->mapId!=kLocalArathiBasinMap)
        return reject("No Arathi Basin objective authority for spirit guides");
    for(const uint32_t id:{895u,894u,893u,897u,896u,898u,899u}) {
        const auto grave=std::find_if(graveyards.begin(),graveyards.end(),[&](const auto& g){return g.id==id&&g.mapId==world->mapId;});
        if(grave==graveyards.end()||!std::isfinite(grave->x)||!std::isfinite(grave->y)||!std::isfinite(grave->z))
            return reject("Missing actual Arathi Basin graveyard for guide lifecycle");
    }
    const auto desired=localAbSpiritGuideLayout(state->second);
    const auto registered=arathiBasinSpiritGuideGuids.find(match);
    std::array<uint64_t,7> identities{};
    if(registered!=arathiBasinSpiritGuideGuids.end())identities=registered->second;
    std::vector<std::pair<size_t,LocalRealmNpc>> staged;
    uint32_t serial=nextNpcSummonSerial;
    // Validate and stage all required replacements before publishing authority.
    for(size_t i=0;i<desired.size();++i) {
        const auto* existing=identities[i]?npc(identities[i]):nullptr;
        if(identities[i]&&(!existing||existing->mapId!=world->mapId||existing->instanceId!=world->id||
            existing->dead||!existing->health||!existing->combatEpoch||!(npcEffectiveFlags(*existing)&0x8000u)))
            return reject("Arathi Basin guide lifecycle changed; explicit rebuild required");
        const auto entry=desired[i].creatureEntry();
        if(!entry||(existing&&existing->entry==entry))continue;
        const auto* definition=content->npc(entry);
        if(!definition||!definition->health||!definition->displayId||!(npcBaseFlags(*definition)&0x8000u))
            return reject("Missing actual Arathi Basin spirit guide creature template/model/flags");
        if(npcs.size()+staged.size()+1>MaxNpcs||npcs.size()+staged.size()+1>npcs.capacity())
            return reject("No creature capacity for Arathi Basin spirit guides");
        LocalNpcSpawn spawn;spawn.entry=entry;spawn.mapId=world->mapId;
        const auto& pos=desired[i].position;spawn.x=pos.x;spawn.y=pos.y;spawn.z=pos.z;spawn.orientation=pos.orientation;
        bool allocated=false;
        for(size_t attempt=0;attempt<MaxNpcs+8;++attempt) {
            serial=(serial+1)&0x3fffffffu;if(!serial)serial=1;
            spawn.id=0x40000000u|serial;
            const auto guid=NpcPrefix|(uint64_t(world->id)<<32)|spawn.id;
            if(npc(guid)||std::any_of(staged.begin(),staged.end(),[&](const auto& n){return n.second.guid==guid;})||
                std::any_of(content->spawns.begin(),content->spawns.end(),[&](const auto& s){return s.id==spawn.id;}))continue;
            allocated=true;break;
        }
        if(!allocated)return reject("Arathi Basin spirit guide identity allocation exhausted");
        auto actor=makeNpcAtEpoch(spawn,world->id,allocateNpcEpoch());actor.bgSpiritChannel=true;
        staged.emplace_back(i,std::move(actor));
    }
    for(size_t i=0;i<desired.size();++i)if(identities[i]) {
        const auto* existing=npc(identities[i]);
        if(desired[i].creatureEntry()==existing->entry)continue;
        AbRetiringSpiritGuide retiring;retiring.match=match;retiring.guide=existing->guid;retiring.epoch=existing->combatEpoch;
        const auto wave=bgResurrectionWaves.find(match);
        if(wave!=bgResurrectionWaves.end()) {
            for(const auto& ticket:wave->second.waiting)if(ticket.second.guide==retiring.guide)retiring.tickets.push_back(ticket.second);
            for(const auto& ticket:wave->second.pending)if(ticket.guide==retiring.guide)retiring.tickets.push_back(ticket);
            std::erase_if(wave->second.waiting,[&](const auto& ticket){return ticket.second.guide==retiring.guide;});
            std::erase_if(wave->second.pending,[&](const auto& ticket){return ticket.guide==retiring.guide;});
        }
        abRetiringSpiritGuides.push_back(std::move(retiring));identities[i]=0;
    }
    for(auto& [slot,actor]:staged){identities[slot]=actor.guid;npcs.push_back(std::move(actor));}
    arathiBasinSpiritGuideGuids[match]=identities;nextNpcSummonSerial=serial;error.clear();return true;
}
bool tickArathiBasinSpiritGuides(float seconds,const std::vector<LocalRealmPlayer*>& players) {
    bool changed=false;
    for(const auto& [match,ids]:arathiBasinSpiritGuideGuids)if(activePvpMatches.count(match)) {
        std::string error;
        const auto before=ids;
        if(syncArathiBasinSpiritGuides(match,error))changed=changed||before!=ids;
    }
    for(auto& retiring:abRetiringSpiritGuides) {
        retiring.remaining-=seconds;if(retiring.remaining>0)continue;
        const auto state=arathiBasinObjectives.find(retiring.match);
        const auto eye=eyeObjectives.find(retiring.match); // 4.905 a lost Eye of the Storm tower's guide
        const auto* actor=npc(retiring.guide);
        const bool abLive=actor&&actor->mapId==kLocalArathiBasinMap&&state!=arathiBasinObjectives.end()&&
            state->second.active()&&!state->second.finished();
        const bool eyLive=actor&&actor->mapId==kLocalEyeOfTheStormMap&&eye!=eyeObjectives.end()&&!eye->second.rules.finished();
        const auto alterac=alteracObjectives.find(retiring.match); // 4.909 a lost Alterac Valley graveyard's guide
        const bool avLive=actor&&actor->mapId==kLocalAlteracValleyMap&&alterac!=alteracObjectives.end()&&alterac->second.rules.active();
        const auto strand=strandObjectives.find(retiring.match); // 4.942 a taken Strand of the Ancients graveyard's guide
        const bool saLive=actor&&actor->mapId==kLocalStrandOfTheAncientsMap&&strand!=strandObjectives.end()&&!strand->second.rules.finished();
        if(actor&&!actor->dead&&actor->health&&(abLive||eyLive||avLive||saLive)&&
            (npcEffectiveFlags(*actor)&0x8000u)&&actor->combatEpoch==retiring.epoch&&activePvpMatches.count(retiring.match)) {
            for(const auto& ticket:retiring.tickets) {
                if(ticket.guide!=retiring.guide||ticket.guideEpoch!=retiring.epoch)continue;
                auto* p=player(ticket.player,players);const auto* world=p?pvpWorldFor(*p):nullptr;
                if(!p||!world||world->match!=retiring.match||!p->dead||!p->ghost||p->health||!p->corpseValid||
                    actor->instanceId!=world->id||p->positionRevision!=ticket.positionRevision||
                    !std::isfinite(p->deadTimer)||p->deadTimer<ticket.deadTimer||
                    (pvpResurrectionReadyProvider&&!pvpResurrectionReadyProvider(p->guid))||
                    p->corpseMapId!=ticket.corpse.mapId||p->corpseInstanceId!=ticket.corpse.instanceId||
                    p->corpseX!=ticket.corpse.x||p->corpseY!=ticket.corpse.y||p->corpseZ!=ticket.corpse.z||
                    p->corpseOrientation!=ticket.corpse.orientation)continue;
                const auto member=std::find_if(world->members.begin(),world->members.end(),[&](const auto& m){return m.guid==p->guid&&!m.departed&&m.team<2;});
                if(member==world->members.end()||actor->entry!=13116u+member->team)continue;
                const auto graveId=saLive?
                    [&]()->std::optional<uint32_t>{const auto id=strandClosestGraveyard(strand->second.rules,member->team==0?LocalSaTeam::Alliance:LocalSaTeam::Horde,p->x,p->y);
                        return id?std::optional<uint32_t>(id):std::nullopt;}():
                    avLive?
                    localAvNearestControlledGraveyard(alterac->second.rules,member->team==0?LocalAvTeam::Alliance:LocalAvTeam::Horde,p->x,p->y,graveyards):
                    eyLive?
                    localEyNearestControlledGraveyard(eye->second.rules,static_cast<LocalEyTeam>(member->team),p->x,p->y,p->z,graveyards):
                    localAbNearestControlledGraveyard(state->second,static_cast<LocalAbTeam>(member->team),p->x,p->y,graveyards);
                if(!graveId)continue;
                const auto grave=std::find_if(graveyards.begin(),graveyards.end(),[&](const auto& s){return s.id==*graveId&&s.mapId==world->mapId;});
                if(grave==graveyards.end())continue;
                p->x=grave->x;p->y=grave->y;p->z=grave->z;p->zoneId=grave->zoneId;
                ++p->positionRevision;finishLocalTeleport(*p,*content);regionTimer=1;changed=true;
            }
        }
        // Never delete a new actor occupying a reused GUID/epoch.
        std::erase_if(npcs,[&](const auto& n){return n.guid==retiring.guide&&n.combatEpoch==retiring.epoch;});changed=true;
    }
    std::erase_if(abRetiringSpiritGuides,[](const auto& retiring){return retiring.remaining<=0;});
    return changed;
}
size_t arathiBasinReservedObjectViews() const {
    size_t count=0;
    for(const auto& entry:arathiBasinObjectives)
        if(!entry.second.finished())count+=LocalArathiBasin::NodeCount;
    return count;
}
uint64_t nextArathiBasinObjectGuid() {
    for(size_t attempt=0;attempt<kLocalMaxTransientObjects+2*MaxInstances+1;++attempt) {
        nextArathiBasinObjectSerial=(nextArathiBasinObjectSerial+1)&0x3fffffffu;
        if(!nextArathiBasinObjectSerial)nextArathiBasinObjectSerial=1;
        const auto guid=localTransientObjectGuid(0x80000000u|nextArathiBasinObjectSerial);
        bool used=std::any_of(transientObjects.begin(),transientObjects.end(),[&](const auto& o){return o.guid==guid;});
        for(const auto& entry:wsgObjectives) {
            for(const auto& flag:entry.second.flags)used|=flag.object.guid==guid;
            for(const auto& gate:entry.second.gates)used|=gate.object.guid==guid;
            for(const auto& buff:entry.second.buffs)used|=buff.object.guid==guid;
        }
        for(const auto& entry:arathiBasinNodeObjects)
            for(const auto& object:entry.second)used|=object.guid==guid;
        if(!used)return guid;
    }
    return 0;
}
std::vector<LocalTransientObjectView> arathiBasinObjectViews() const {
    std::vector<LocalTransientObjectView> result;
    result.reserve(arathiBasinNodeObjects.size()*LocalArathiBasin::NodeCount);
    for(const auto& entry:arathiBasinNodeObjects) {
        const auto match=entry.first;
        const auto state=arathiBasinObjectives.find(match);
        const auto world=std::find_if(pvpInstances.begin(),pvpInstances.end(),[&](const auto& w){return w.match==match;});
        if(state==arathiBasinObjectives.end()||state->second.finished()||
           !activePvpMatches.count(match)||world==pvpInstances.end()||world->arena||world->mapId!=kLocalArathiBasinMap)continue;
        const auto& nodes=state->second.nodes();
        for(size_t i=0;i<entry.second.size();++i) {
            auto object=entry.second[i];object.entry=localAbBannerEntry(i,nodes[i].phase);
            if(object.entry)result.push_back(object);
        }
    }
    return result;
}
void awardArathiBasinTeam(uint64_t match,const LocalAbRewardEvent& event,
    const std::vector<LocalRealmPlayer*>& supplied) {
    if(!event.honorAwards&&!event.reputation)return;
    auto owners=supplied;
    if(auraOwnerProvider)for(auto* owner:auraOwnerProvider())owners.push_back(owner);
    std::set<uint64_t> visited;
    for(auto* owner:owners) {
        if(!owner||!visited.insert(owner->guid).second||
            (pvpResurrectionReadyProvider&&!pvpResurrectionReadyProvider(owner->guid)))continue;
        auto* world=scoreWorld(*owner);
        if(!world||world->match!=match||world->arena||world->mapId!=event.map)continue;
        const auto member=std::find_if(world->members.begin(),world->members.end(),[&](const auto& m){
            return m.guid==owner->guid&&!m.departed&&m.team==event.team;});
        if(member==world->members.end())continue;
        auto* row=scoreRow(*world,owner->guid);if(!row)continue;
        for(uint8_t award=0;award<event.honorAwards;++award) {
            owner->honorPoints=owner->afkInactiveMs?owner->honorPoints:localAddHonorPoints(owner->honorPoints,event.honorPerAward);
            if(!owner->afkInactiveMs)localPushKillRecord(*owner,{0,event.honorPerAward,0,kLocalKillPvpCredit,0,0}); // P20 LAN268 RewardHonor(nullptr, 1, honor)
            localPvpScoreAdd(row->bonusHonor,event.honorPerAward);
            const auto xp=localWsgBonusExperience(event.honorPerAward,owner->level);
            if(xp) {
                const bool dead=owner->dead||owner->ghost||!owner->health;
                const auto mana=owner->mana;
                const auto rage=owner->rageTenths,runic=owner->runicPowerTenths;
                experience(*owner,*content,xp);
                if(dead){owner->health=0;owner->mana=std::min(mana,owner->maxMana);
                    owner->rageTenths=rage;owner->runicPowerTenths=runic;}
            }
        }
        if(event.reputation&&owner->race&&owner->race<=32) {
            const bool alliance=(uint32_t(1)<<(owner->race-1))&kLocalRaceMaskAlliance;
            // Alterac Valley: Stormpike Guard 730 / Frostwolf Clan 729 by the player's own side.
            const auto faction=event.map==kLocalAlteracValleyMap?(alliance?kLocalAvStormpikeFaction:kLocalAvFrostwolfFaction):
                localAbRewardReputationFaction(event.team,alliance?0:1);
            // Stock racial modifier. Temporary global/faction aura156/190
            // import is still open; do not claim full modifier fidelity.
            if(localReputationFaction(factionReputationBases,faction))
                (void)localSetReputation(*owner,factionReputationBases,faction,
                    float(event.reputation)*(1.0f+float(localRacialReputationGain(*owner))/100.0f),true,false);
        }
    }
}
// Battleground::CastSpellOnTeam of a QUEST_COMPLETE reward spell: every player of the team in the match's map
// (the departed excluded) gets AreaExploredOrEventHappens of the spell's quests (questEventCredit keeps it to a
// quest in the log). AB NodeOccupied: 24061 (8114/8121) at four bases, 24064 (8115/8122) at five; AV HandleKillUnit
// 23658 (7141/7142) on the general's death.
void battlegroundTeamQuestReward(uint64_t match,uint8_t team,std::initializer_list<uint32_t> quests,
    const std::vector<LocalRealmPlayer*>& supplied) {
    auto owners=supplied;
    if(auraOwnerProvider)for(auto* owner:auraOwnerProvider())owners.push_back(owner);
    std::set<uint64_t> visited;
    for(auto* owner:owners) {
        if(!owner||!visited.insert(owner->guid).second)continue;
        auto* world=scoreWorld(*owner);
        if(!world||world->match!=match||world->arena)continue;
        if(std::none_of(world->members.begin(),world->members.end(),[&](const auto& m){
            return m.guid==owner->guid&&!m.departed&&m.team==team;}))continue;
        for(const auto quest:quests)questEventCredit(*owner,*content,quest);
    }
}
// BattlegroundAB::NodeOccupied: each base the team occupies (its controlled count only grows there) with
// four or more held casts the four-base reward, five the five-base one.
void arathiBasinOccupiedQuestRewards(uint64_t match,const std::array<uint8_t,2>& before,const LocalArathiBasin& state,
    const std::vector<LocalRealmPlayer*>& players) {
    for(uint8_t team=0;team<2;++team) {
        const auto now=state.controlled(static_cast<LocalAbTeam>(team));
        if(now<=before[team])continue;
        if(now>=5)battlegroundTeamQuestReward(match,team,{8115u,8122u},players);
        if(now>=4)battlegroundTeamQuestReward(match,team,{8114u,8121u},players);
    }
}
bool tickArathiBasinObjectives(float seconds,const std::vector<LocalRealmPlayer*>& players) {
    if(!std::isfinite(seconds)||seconds<=0)return false;
    bool changed=false;
    for(auto& [match,state]:arathiBasinObjectives) {
        if(!activePvpMatches.count(match))continue;
        const auto oldNodes=state.nodes();
        const auto oldAlliance=state.score(LocalAbTeam::Alliance);
        const auto oldHorde=state.score(LocalAbTeam::Horde);
        const auto oldFinished=state.finished();
        const std::array<uint8_t,2> oldControlled{state.controlled(LocalAbTeam::Alliance),state.controlled(LocalAbTeam::Horde)}; // 4.1658
        if(!state.advance(double(seconds)*1000.0))continue;
        arathiBasinOccupiedQuestRewards(match,oldControlled,state,players); // 4.1658
        if(const auto reward=arathiBasinRewards.find(match);reward!=arathiBasinRewards.end()) {
            for(uint8_t team=0;team<2;++team)
                if(const auto event=reward->second.resourceTick(match,team,state.score(static_cast<LocalAbTeam>(team))))
                    awardArathiBasinTeam(match,*event,players);
            if(!oldFinished&&state.finished()) {
                if(const auto events=reward->second.finish(match,uint8_t(state.winner())))
                    for(const auto& event:*events)awardArathiBasinTeam(match,event,players);
                if(uint8_t(state.winner())<2)battlegroundWinAchievements(match,uint8_t(state.winner()),players); // 4.879
            }
        }
        const bool nodesChanged=oldNodes!=state.nodes();
        if(nodesChanged)++transientObjectsRevision;
        const bool finishedChanged=oldFinished!=state.finished();
        if(finishedChanged)++transientObjectsRevision;
        changed=changed||nodesChanged||oldAlliance!=state.score(LocalAbTeam::Alliance)||
            oldHorde!=state.score(LocalAbTeam::Horde)||finishedChanged;
    }
    return changed;
}
