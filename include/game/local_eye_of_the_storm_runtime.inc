// Eye of the Storm host runtime (BattlegroundEY): the rules of LocalEyeOfTheStorm fed with the
// capturers at each tower, the Netherstorm flag carried by one player, the objects every viewer sees,
// the honor ticks and the match end. Spirit guides stand at the two main graveyards and (4.905) at each held tower.
struct LocalEyRuntime {
    LocalEyeOfTheStorm rules;
    uint64_t world=0,carrier=0;
    float dropX=0,dropY=0,dropZ=0,dropO=0; // where the dropped flag lies (BG_EY_OBJECT dropped 184142)
    uint8_t rewardMaxLevel=0;
    // Slot 0 the flag stand, 1..4 the tower banners (centre), 5..8 the captured-flag visuals, 9 the dropped flag,
    // 10..13 the towers' power-ups (4.906).
    std::array<LocalTransientObjectView,14> objects{};
    std::array<uint8_t,kLocalEyTowerCount> buffType{};
    std::array<bool,kLocalEyTowerCount> buffVisible{};
    std::array<double,kLocalEyTowerCount> buffRemainingMs{};
};
static constexpr size_t kLocalEyObjectViews=14;
std::map<uint64_t,LocalEyRuntime> eyeObjectives;
uint32_t nextEyObjectSerial=1; // its own low-bit30 namespace (0xC0000000), never reset by content rebuild
uint64_t nextEyeOfTheStormObjectGuid() {
    for(size_t attempt=0;attempt<kLocalMaxTransientObjects+2*MaxInstances+1;++attempt) {
        nextEyObjectSerial=(nextEyObjectSerial+1)&0x3fffffffu;if(!nextEyObjectSerial)nextEyObjectSerial=1;
        const auto guid=localTransientObjectGuid(0xC0000000u|nextEyObjectSerial);
        bool used=false;
        for(const auto& entry:eyeObjectives)for(const auto& object:entry.second.objects)used|=object.guid==guid;
        for(const auto& entry:alteracObjectives)for(const auto& object:entry.second.banners)used|=object.guid==guid; // 4.909 shared
        for(const auto& entry:strandObjectives) { // 4.942 shared; 4.945 the bombs, charges and dropped piles
            for(const auto& object:entry.second.objects)used|=object.guid==guid;
            for(const auto& object:entry.second.bombs)used|=object.guid==guid;
            for(const auto& charge:entry.second.charges)used|=charge.view.guid==guid;
            for(const auto& pile:entry.second.dropped)used|=pile.view.guid==guid;
        }
        for(const auto& entry:conquestObjectives) { // 4.949 shared; 4.950 the Seaforium piles and charges
            for(const auto& object:entry.second.objects)used|=object.guid==guid;
            for(const auto& object:entry.second.workshopPiles)used|=object.guid==guid;
            for(const auto& object:entry.second.hugePiles)used|=object.guid==guid;
            for(const auto& charge:entry.second.charges)used|=charge.view.guid==guid;
        }
        for(const auto& entry:arenaObjectives)for(const auto& o:entry.second.objects)used|=o.object.guid==guid; // 4.924 shared
        if(!used)return guid;
    }
    return 0;
}
size_t eyeOfTheStormReservedObjectViews() const {
    size_t count=0;for(const auto& entry:eyeObjectives)if(!entry.second.rules.finished())count+=kLocalEyObjectViews;return count;
}
// BG_OBJECT_N/A/H_BANNER_EY_ENTRY by the tower's owner.
static uint32_t localEyBannerEntry(LocalEyTeam owner) {
    return owner==LocalEyTeam::Alliance?184381u:owner==LocalEyTeam::Horde?184380u:184382u;
}
std::vector<LocalTransientObjectView> eyeOfTheStormObjectViews() const {
    std::vector<LocalTransientObjectView> result;
    for(const auto& [match,state]:eyeObjectives) {
        const auto world=std::find_if(pvpInstances.begin(),pvpInstances.end(),[&](const auto& w){return w.match==match;});
        if(state.rules.finished()||!activePvpMatches.count(match)||world==pvpInstances.end()||world->arena||
           world->mapId!=kLocalEyeOfTheStormMap)continue;
        if(state.rules.flagAtBase())result.push_back(state.objects[0]);
        for(size_t t=0;t<kLocalEyTowerCount;++t) {
            auto banner=state.objects[1+t];banner.entry=localEyBannerEntry(state.rules.towers()[t].owner);result.push_back(banner);
            if(state.rules.capturedFlagTower()==int8_t(t))result.push_back(state.objects[5+t]);
        }
        for(size_t t=0;t<kLocalEyTowerCount;++t)if(state.buffVisible[t]) {
            auto buff=state.objects[10+t];buff.entry=kLocalEyBuffEntries[state.buffType[t]%3];result.push_back(buff);
        }
        if(state.rules.flagState()==LocalEyFlagState::OnGround) {
            auto dropped=state.objects[9];dropped.x=state.dropX;dropped.y=state.dropY;dropped.z=state.dropZ;dropped.orientation=state.dropO;
            result.push_back(dropped);
        }
    }
    return result;
}
// the tower spirit guides: EventTeamCapturedPoint adds one for the capturing team at the tower's
// graveyard (BG_EY_GRAVEYARD_FEL_REAVER..MAGE_TOWER), EventTeamLostPoint removes it after moving the
// ghosts waiting at it to their nearest graveyard (RelocateDeadPlayers, the shared retiring path).
std::map<uint64_t,std::array<uint64_t,kLocalEyTowerCount>> eyTowerSpiritGuideGuids;
bool syncEyeOfTheStormSpiritGuides(uint64_t match,std::string& error) {
    const auto reject=[&](const char* why){error=why;return false;};
    const auto state=eyeObjectives.find(match);
    const auto world=std::find_if(pvpInstances.begin(),pvpInstances.end(),[&](const auto& w){return w.match==match;});
    if(state==eyeObjectives.end()||world==pvpInstances.end()||world->arena||world->mapId!=kLocalEyeOfTheStormMap)
        return reject("No Eye of the Storm objective authority for spirit guides");
    auto identities=eyTowerSpiritGuideGuids[match];
    std::vector<std::pair<size_t,LocalRealmNpc>> staged;
    uint32_t serial=nextNpcSummonSerial;
    for(size_t t=0;t<kLocalEyTowerCount;++t) {
        const auto* existing=identities[t]?npc(identities[t]):nullptr;
        if(identities[t]&&(!existing||existing->mapId!=world->mapId||existing->instanceId!=world->id||
            existing->dead||!existing->health||!existing->combatEpoch||!(npcEffectiveFlags(*existing)&0x8000u)))
            return reject("Eye of the Storm guide lifecycle changed; explicit rebuild required");
        const auto entry=localEyTowerSpiritGuideEntry(state->second.rules,t);
        if(!entry||(existing&&existing->entry==entry))continue;
        const auto* definition=content->npc(entry);
        if(!definition||!definition->health||!definition->displayId||!(npcBaseFlags(*definition)&0x8000u))
            return reject("Missing actual Eye of the Storm spirit guide creature template/model/flags");
        const auto grave=std::find_if(graveyards.begin(),graveyards.end(),[&](const auto& g){
            return g.id==kLocalEyTowerGraveyards[t]&&g.mapId==world->mapId;});
        if(grave==graveyards.end()||!std::isfinite(grave->x)||!std::isfinite(grave->y)||!std::isfinite(grave->z))
            return reject("Missing actual Eye of the Storm tower graveyard");
        if(npcs.size()+staged.size()+1>MaxNpcs||npcs.size()+staged.size()+1>npcs.capacity())
            return reject("No creature capacity for Eye of the Storm spirit guides");
        LocalNpcSpawn spawn;spawn.entry=entry;spawn.mapId=world->mapId;
        spawn.x=grave->x;spawn.y=grave->y;spawn.z=grave->z;spawn.orientation=kLocalEyTowerSpiritGuideOrientation;
        bool allocated=false;
        for(size_t attempt=0;attempt<MaxNpcs+8;++attempt) {
            serial=(serial+1)&0x3fffffffu;if(!serial)serial=1;
            spawn.id=0x40000000u|serial;
            const auto guid=NpcPrefix|(uint64_t(world->id)<<32)|spawn.id;
            if(npc(guid)||std::any_of(staged.begin(),staged.end(),[&](const auto& n){return n.second.guid==guid;})||
                std::any_of(content->spawns.begin(),content->spawns.end(),[&](const auto& s){return s.id==spawn.id;}))continue;
            allocated=true;break;
        }
        if(!allocated)return reject("Eye of the Storm spirit guide identity allocation exhausted");
        auto actor=makeNpcAtEpoch(spawn,world->id,allocateNpcEpoch());actor.bgSpiritChannel=true;
        staged.emplace_back(t,std::move(actor));
    }
    for(size_t t=0;t<kLocalEyTowerCount;++t)if(identities[t]) {
        const auto* existing=npc(identities[t]);
        if(localEyTowerSpiritGuideEntry(state->second.rules,t)==existing->entry)continue;
        AbRetiringSpiritGuide retiring;retiring.match=match;retiring.guide=existing->guid;retiring.epoch=existing->combatEpoch;
        if(const auto wave=bgResurrectionWaves.find(match);wave!=bgResurrectionWaves.end()) {
            for(const auto& ticket:wave->second.waiting)if(ticket.second.guide==retiring.guide)retiring.tickets.push_back(ticket.second);
            for(const auto& ticket:wave->second.pending)if(ticket.guide==retiring.guide)retiring.tickets.push_back(ticket);
            std::erase_if(wave->second.waiting,[&](const auto& ticket){return ticket.second.guide==retiring.guide;});
            std::erase_if(wave->second.pending,[&](const auto& ticket){return ticket.guide==retiring.guide;});
        }
        abRetiringSpiritGuides.push_back(std::move(retiring));identities[t]=0;
    }
    for(auto& [slot,actor]:staged){identities[slot]=actor.guid;npcs.push_back(std::move(actor));}
    eyTowerSpiritGuideGuids[match]=identities;nextNpcSummonSerial=serial;error.clear();return true;
}
// The carrier leaves the flag where it falls (EventPlayerDroppedFlag): death, release, departure.
void dropEyCarrier(const LocalRealmPlayer& p) {
    for(auto& [match,state]:eyeObjectives)if(state.carrier&&state.carrier==p.guid) {
        state.carrier=0;state.dropX=p.x;state.dropY=p.y;state.dropZ=p.z;state.dropO=p.orientation;
        if(state.rules.dropFlag())++transientObjectsRevision;
        LOG_INFO("[LOCAL_EY] flag dropped match=",match," by=",p.guid);
    }
}
// Battleground::HandleTriggerBuff: the power-up's trap grants its aura to the first living member
// inside it, then a random one of the three returns after the new type's respawn time (m_BuffChange).
bool tickEyeOfTheStormBuffs(LocalEyRuntime& state,const LocalPvpInstance& world,double elapsedMs,
                            const std::vector<LocalRealmPlayer*>& players) {
    bool changed=false;
    for(size_t t=0;t<kLocalEyTowerCount;++t) {
        if(!state.buffVisible[t]) {
            state.buffRemainingMs[t]=std::max(0.0,state.buffRemainingMs[t]-elapsedMs);
            if(state.buffRemainingMs[t]==0){state.buffVisible[t]=true;changed=true;}
            continue;
        }
        const auto type=state.buffType[t]%3;
        const auto* object=objectTemplate(kLocalEyBuffEntries[type]);
        const auto* aura=content?content->spell(kLocalEyBuffSpells[type]):nullptr;
        if(!object||!aura||!aura->unsupportedReason.empty()||!aura->durationMs||!aura->triggeredOnly||!localHasTimedAura(*aura))continue;
        const auto* bounds=localFindGameObjectDisplayBounds(gameObjectBounds,object->displayId);
        const auto& at=state.objects[10+t];
        for(auto* p:players) {
            if(!p||p->mapId!=world.mapId||p->instanceId!=world.id||p->dead||p->ghost||!p->health||p->vehicleGuid)continue;
            if(std::none_of(world.members.begin(),world.members.end(),[&](const auto& m){return m.guid==p->guid&&!m.departed&&m.team<2;}))continue;
            if(!localGameObjectAtInteractDistance(bounds,object->size,at.orientation,p->x-at.x,p->y-at.y,p->z-at.z))continue;
            if(localApplyItemTriggeredAura(*p,*content,*aura,p->guid)) {
                state.buffType[t]=uint8_t(objectRandom()%3);
                state.buffVisible[t]=false;state.buffRemainingMs[t]=kLocalEyBuffRespawnMs[state.buffType[t]];changed=true;
                LOG_INFO("[LOCAL_EY] power-up taken tower=",t," by=",p->guid," spell=",kLocalEyBuffSpells[type]);
            }
            break;
        }
    }
    if(changed)++transientObjectsRevision;
    return changed;
}
// RewardHonorToTeam(GetBonusHonorFromKill(1)) through the AB award path (no reputation in EY).
void awardEyeOfTheStormTeam(uint64_t match,LocalEyTeam team,uint8_t awards,uint8_t maxLevel,const std::vector<LocalRealmPlayer*>& players) {
    if(!awards||!maxLevel)return;
    LocalAbRewardEvent event;event.team=uint8_t(team);event.honorAwards=awards;event.honorPerAward=localWsgBonusHonor(maxLevel,1);
    event.map=kLocalEyeOfTheStormMap; // 4.908 before this the shared award path admitted Arathi Basin members only
    awardArathiBasinTeam(match,event,players);
}
bool tickEyeOfTheStormObjectives(float seconds,const std::vector<LocalRealmPlayer*>& players) {
    if(!std::isfinite(seconds)||seconds<=0)return false;
    bool changed=false;
    for(auto& [match,state]:eyeObjectives) {
        if(!activePvpMatches.count(match)||state.rules.finished())continue;
        LocalPvpInstance* world=nullptr;for(auto& w:pvpInstances)if(w.match==match){world=&w;break;}
        if(!world||world->arena||world->mapId!=kLocalEyeOfTheStormMap)continue;
        // CanCaptureTowerPoint: alive, not stealthed; IsWithinDistInMap(capObj, 50).
        LocalEyeOfTheStorm::Counts counts{};
        LocalRealmPlayer* carrier=nullptr;
        for(auto* p:players) {
            if(!p||p->mapId!=world->mapId||p->instanceId!=world->id)continue;
            const auto member=std::find_if(world->members.begin(),world->members.end(),[&](const auto& m){return m.guid==p->guid&&!m.departed&&m.team<2;});
            if(member==world->members.end())continue;
            if(p->guid==state.carrier)carrier=p;
            if(p->dead||p->ghost||!p->health||stealthValue(*p))continue;
            for(size_t t=0;t<kLocalEyTowerCount;++t)
                if(localEyWithinTowerRadius(p->x,p->y,p->z,t)&&counts[t][member->team]<255)++counts[t][member->team];
        }
        if(state.carrier&&(!carrier||carrier->dead||carrier->ghost||!carrier->health)) {
            if(carrier)dropEyCarrier(*carrier);else{state.carrier=0;if(state.rules.dropFlag())changed=true;}
        }
        changed=tickEyeOfTheStormBuffs(state,*world,double(seconds)*1000.0,players)||changed;
        const auto oldTowers=state.rules.towers();
        const auto oldScores=std::array<uint32_t,2>{state.rules.score(LocalEyTeam::Alliance),state.rules.score(LocalEyTeam::Horde)};
        const auto oldFlag=std::make_pair(state.rules.flagState(),state.rules.flagAtBase());
        if(!state.rules.advance(double(seconds)*1000.0,counts))continue;
        // HandleAreaTrigger: the carrier inside a capture trigger of a tower its team holds scores the flag.
        if(carrier&&state.carrier==carrier->guid&&!carrier->dead)
            for(size_t t=0;t<kLocalEyTowerCount;++t)if(localEyWithinCaptureTrigger(carrier->x,carrier->y,carrier->z,t)) {
                const auto team=state.rules.flagTeam();
                if(const auto points=state.rules.captureFlag(t,team)) {
                    state.carrier=0;
                    if(auto* row=scoreRow(*world,carrier->guid))localPvpScoreAdd(row->flagCaptures,uint32_t(1));
                    LOG_INFO("[LOCAL_EY] flag captured match=",match," by=",carrier->guid," tower=",t," points=",points);
                }
                break;
            }
        for(const auto& event:state.rules.drainEvents())
            LOG_INFO("[LOCAL_EY] event match=",match," kind=",unsigned(event.kind)," tower=",unsigned(event.tower)," team=",unsigned(event.team));
        for(const auto team:{LocalEyTeam::Alliance,LocalEyTeam::Horde})
            awardEyeOfTheStormTeam(match,team,uint8_t(std::min<uint32_t>(255,state.rules.drainHonorTicks(team))),state.rewardMaxLevel,players);
        if(state.rules.finished()) {
            // BattlegroundEY::EndBattleground: one bonus to the winner, one to each team.
            const auto winner=state.rules.winner();
            for(const auto team:{LocalEyTeam::Alliance,LocalEyTeam::Horde})
                awardEyeOfTheStormTeam(match,team,uint8_t(team==winner?2:1),state.rewardMaxLevel,players);
            if(uint8_t(winner)<2)battlegroundWinAchievements(match,uint8_t(winner),players);
            state.carrier=0;
        }
        if(oldTowers!=state.rules.towers()||oldFlag!=std::make_pair(state.rules.flagState(),state.rules.flagAtBase())||state.rules.finished())
            ++transientObjectsRevision;
        if(oldTowers!=state.rules.towers()) {
            std::string error;
            if(!syncEyeOfTheStormSpiritGuides(match,error))LOG_WARNING("[LOCAL_EY] spirit guides match=",match,": ",error);
        }
        changed=changed||oldTowers!=state.rules.towers()||oldScores[0]!=state.rules.score(LocalEyTeam::Alliance)||
            oldScores[1]!=state.rules.score(LocalEyTeam::Horde)||state.rules.finished();
    }
    return changed;
}
