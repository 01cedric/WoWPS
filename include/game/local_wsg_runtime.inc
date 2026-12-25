// Included in LocalGameplay::Impl. Actual world/member/life, object and score
// producers only; no guest-supplied team, capture position or winner.
size_t wsgReservedObjectViews() const {return (2+kLocalWsgGateSpawns.size()+kLocalWsgBuffSpawns.size())*wsgObjectives.size();}
void wsgResetAssault(LocalWsgRuntime& state) {
    state.assaultElapsedMs=0;state.assaultSpell=0;state.assaultClockActive=false;
    state.cancelledAssault.clear();
}
void wsgStartAssaultFromBasePickup(LocalWsgRuntime& state) {
    const auto out=[](const auto& flag) {
        return flag.phase==LocalWsgFlagPhase::Carrier||flag.phase==LocalWsgFlagPhase::Ground;
    };
    if(out(state.flags[0])&&out(state.flags[1])) {
        state.assaultElapsedMs=0;state.assaultSpell=0;state.assaultClockActive=true;
    }
}
uint64_t nextWsgObjectGuid() {
    for(size_t attempt=0;attempt<kLocalMaxTransientObjects+2*MaxInstances+1;++attempt) {
        nextWsgObjectSerial=(nextWsgObjectSerial+1)&0x3fffffffu;
        if(!nextWsgObjectSerial)nextWsgObjectSerial=1;
        const auto guid=localTransientObjectGuid(0x40000000u|nextWsgObjectSerial);
        bool used=std::any_of(transientObjects.begin(),transientObjects.end(),[&](const auto& o){return o.guid==guid;});
        for(const auto& [id,state]:wsgObjectives) {
            for(const auto& flag:state.flags)used|=flag.object.guid==guid||flag.carrierApplication==guid;
            for(const auto& gate:state.gates)used|=gate.object.guid==guid;
            for(const auto& buff:state.buffs)used|=buff.object.guid==guid;
            for(const auto& [owner,application]:state.recentApplications)used|=application==guid;
        }
        if(!used)return guid;
    }
    return 0;
}
static LocalPvpLocation wsgBaseLocation(uint32_t world,size_t side) {
    return side?LocalPvpLocation{489,world,916.0226f,1434.405f,345.413f,.01745329f}:
        LocalPvpLocation{489,world,1540.423f,1481.325f,351.8284f,3.089233f};
}
bool wsgSpawnBase(LocalWsgRuntime& state,size_t side) {
    const auto guid=nextWsgObjectGuid();if(!guid)return false;
    const auto site=wsgBaseLocation(state.world,side);
    LocalWsgFlagRuntime flag;flag.phase=LocalWsgFlagPhase::Base;
    flag.object={guid,kLocalWsgBaseEntries[side],489,state.world,site.x,site.y,site.z,site.orientation};
    state.flags[side]=flag;wsgResetAssault(state);++transientObjectsRevision;return true;
}
std::vector<LocalTransientObjectView> wsgObjectViews() const {
    std::vector<LocalTransientObjectView> result;result.reserve(wsgReservedObjectViews());
    for(const auto& [id,state]:wsgObjectives)if(!state.finished) {
        for(const auto& flag:state.flags)
            if(flag.object.guid&&(flag.phase==LocalWsgFlagPhase::Base||flag.phase==LocalWsgFlagPhase::Ground))
                result.push_back(flag.object);
        for(const auto& gate:state.gates)if(gate.visible&&gate.object.guid)result.push_back(gate.object);
        for(const auto& buff:state.buffs)if(buff.visible&&buff.object.guid)result.push_back(buff.object);
    }
    return result;
}
const LocalPvpMember* wsgMember(const LocalWsgRuntime& state,const LocalRealmPlayer& p,bool alive) const {
    const auto* world=pvpWorldFor(p);
    if(!world||world->arena||world->mapId!=489||world->match!=state.match||world->id!=state.world||
       !activePvpMatches.count(state.match)||state.finished||
       (alive&&(p.dead||p.ghost||!p.health))||
       (pvpResurrectionReadyProvider&&!pvpResurrectionReadyProvider(p.guid)))return nullptr;
    const auto member=std::find_if(world->members.begin(),world->members.end(),
        [&](const auto& m){return m.guid==p.guid&&!m.departed&&m.team<2;});
    return member==world->members.end()?nullptr:&*member;
}
bool wsgInsideCapture(const LocalRealmPlayer& p,size_t side) const {
    const auto volume=std::find_if(volumes.begin(),volumes.end(),
        [&](const auto& v){return v.id==kLocalWsgCaptureTriggerIds[side]&&v.mapId==489;});
    return volume!=volumes.end()&&insideVolume(*volume,p);
}
const LocalWsgRuntime* wsgStateFor(const LocalRealmPlayer& p) const {
    const auto* world=pvpWorldFor(p);if(!world||world->arena||world->mapId!=489)return nullptr;
    const auto found=wsgObjectives.find(world->match);
    return found!=wsgObjectives.end()&&wsgMember(found->second,p,true)?&found->second:nullptr;
}
uint32_t wsgAssaultFor(const LocalWsgRuntime& state,uint64_t owner) const {
    const auto cancelled=state.cancelledAssault.find(owner);
    return cancelled!=state.cancelledAssault.end()&&cancelled->second==state.assaultSpell?0:state.assaultSpell;
}
std::array<uint32_t,2> wsgAuraSpellsFor(const LocalRealmPlayer& p) const {
    const auto* state=wsgStateFor(p);if(!state)return {};
    for(size_t side=0;side<2;++side) {
        const auto& flag=state->flags[side];
        if(flag.phase==LocalWsgFlagPhase::Carrier&&flag.carrier==p.guid&&
           flag.carrierPositionRevision==p.positionRevision)
            return {kLocalWsgCarrierSpellIds[side],wsgAssaultFor(*state,p.guid)};
    }
    const auto recent=state->recentlyDropped.find(p.guid);
    return recent!=state->recentlyDropped.end()&&recent->second>0?
        std::array<uint32_t,2>{kLocalWsgRecentlyDroppedSpell,0}:std::array<uint32_t,2>{};
}
int32_t wsgDamageTakenPct(const LocalRealmPlayer& p,uint32_t school) const {
    int32_t amount=0;
    for(const auto spell:wsgAuraSpellsFor(p))
        if(const auto* row=localReviewedWsgSpellMetadata(wsgMetadata,spell);
           row&&(row->damageTakenSchoolMask&school))amount+=row->damageTakenPct;
    return amount;
}
uint32_t wsgMechanicImmunity(const LocalRealmPlayer& p) const {
    uint32_t mask=0;
    for(const auto spell:wsgAuraSpellsFor(p))
        if(const auto* row=localReviewedWsgSpellMetadata(wsgMetadata,spell))
            for(const auto& effect:row->effects)
                if(effect.auraType==77&&effect.miscValue&&effect.miscValue<=31)
                    mask|=uint32_t(1)<<effect.miscValue;
    return mask;
}
void wsgDropFlag(LocalWsgRuntime& state,size_t side,const LocalRealmPlayer* owner) {
    auto& flag=state.flags[side];if(flag.phase!=LocalWsgFlagPhase::Carrier)return;
    const auto previousCarrier=flag.carrier;
    if(flag.carrier) {
        const auto* spell=content->spell(kLocalWsgRecentlyDroppedSpell);
        state.recentlyDropped[flag.carrier]=spell&&spell->durationMs?double(spell->durationMs):
            std::numeric_limits<double>::infinity(); // Missing metadata never grants immediate repick.
        state.recentApplications[flag.carrier]=flag.carrierApplication;
        state.cancelledAssault.erase(flag.carrier);
    }
    auto site=flag.lastCarrierPosition;
    const bool currentCarrierLife=owner&&owner->mapId==489&&owner->instanceId==state.world&&
        owner->positionRevision==flag.carrierPositionRevision;
    if(currentCarrierLife)
        site={owner->mapId,owner->instanceId,owner->x,owner->y,owner->z,owner->orientation};
    const auto guid=nextWsgObjectGuid();
    if(!guid||site.mapId!=489||site.instanceId!=state.world||
       !std::isfinite(site.x)||!std::isfinite(site.y)||!std::isfinite(site.z)||!std::isfinite(site.orientation)) {
        (void)wsgSpawnBase(state,side);return;
    }
    state.recentApplications[previousCarrier]=guid;
    flag.phase=LocalWsgFlagPhase::Ground;flag.carrier=0;flag.carrierApplication=0;flag.carrierPositionRevision=0;
    flag.object={guid,kLocalWsgDropEntries[side],489,state.world,site.x,site.y,site.z,site.orientation};
    flag.remainingMs=kLocalWsgDropReturnMs;++transientObjectsRevision;
    // Position and phase come from the SAME authority life. A newly moved
    // owner cannot inject its new phase into an old-life dropped position.
    flag.objectPhaseMask=currentCarrierLife?owner->phaseMask:flag.lastCarrierPhaseMask;
}
void dropWsgCarrier(const LocalRealmPlayer& p) {
    for(auto& [id,state]:wsgObjectives)if(!state.finished)
        for(size_t side=0;side<2;++side)if(state.flags[side].carrier==p.guid)wsgDropFlag(state,side,&p);
}
void interruptWsgCarrier(const LocalRealmPlayer& p,uint32_t flags) {
    const auto* current=wsgStateFor(p);if(!current)return;
    const auto found=wsgObjectives.find(current->match);if(found==wsgObjectives.end())return;
    auto& state=found->second;
    for(size_t side=0;side<2;++side) {
        const auto& flag=state.flags[side];
        if(flag.phase!=LocalWsgFlagPhase::Carrier||flag.carrier!=p.guid||
           flag.carrierPositionRevision!=p.positionRevision)continue;
        const auto* metadata=localReviewedWsgSpellMetadata(wsgMetadata,kLocalWsgCarrierSpellIds[side]);
        if(metadata&&(metadata->auraInterruptFlags&flags))wsgDropFlag(state,side,&p);
    }
}
void wsgAwardTeam(LocalWsgRuntime& state,uint8_t team,uint8_t kills,bool capture,
                  const std::vector<LocalRealmPlayer*>& supplied) {
    if(!state.rewardMaxLevel||state.finished||team>1)return;
    const auto honor=localWsgBonusHonor(state.rewardMaxLevel,kills);
    auto owners=supplied;
    if(auraOwnerProvider)for(auto* owner:auraOwnerProvider())owners.push_back(owner);
    std::set<uint64_t> visited;
    for(auto* owner:owners) {
        if(!owner||!visited.insert(owner->guid).second)continue;
        const auto* member=wsgMember(state,*owner,false);
        if(!member||member->team!=team)continue;
        auto* world=scoreWorld(*owner);if(!world||world->match!=state.match)continue;
        auto* row=scoreRow(*world,owner->guid);if(!row)continue;
        const auto xp=localWsgBonusExperience(honor,owner->level);
        owner->honorPoints=owner->afkInactiveMs?owner->honorPoints:localAddHonorPoints(owner->honorPoints,honor);
        if(!owner->afkInactiveMs)localPushKillRecord(*owner,{0,honor,0,kLocalKillPvpCredit,0,0}); // P20 LAN268 RewardHonor(nullptr, 1, honor)
        localPvpScoreAdd(row->bonusHonor,honor);
        if(capture) {
            const bool raceAlliance=owner->race&&owner->race<=32&&
                ((uint32_t(1)<<(owner->race-1))&kLocalRaceMaskAlliance);
            const bool awardedAlliance=(member->team==0)==raceAlliance;
            const uint32_t faction=awardedAlliance?890:889;
            if(localReputationFaction(factionReputationBases,faction)) {
                const float reputation=35.0f*(1.0f+float(localRacialReputationGain(*owner))/100.0f);
                (void)localSetReputation(*owner,factionReputationBases,faction,reputation,true,false);
            }
        }
        if(xp) {
            const bool dead=owner->dead||owner->ghost||!owner->health;
            const auto mana=owner->mana;const auto rage=owner->rageTenths;
            const auto runic=owner->runicPowerTenths;
            experience(*owner,*content,xp);
            if(dead){owner->health=0;owner->mana=std::min(mana,owner->maxMana);
                owner->rageTenths=rage;owner->runicPowerTenths=runic;}
        }
    }
}
void wsgFinish(LocalWsgRuntime& state,uint8_t winner,const std::vector<LocalRealmPlayer*>& players={}) {
    if(state.finished)return;
    if(winner<2)wsgAwardTeam(state,winner,1,false,players);
    if(winner<2)battlegroundWinAchievements(state.match,winner,players); // 4.879
    wsgAwardTeam(state,0,2,false,players);wsgAwardTeam(state,1,2,false,players);
    wsgResetAssault(state);
    state.finished=true;state.winner=winner;state.recentlyDropped.clear();state.recentApplications.clear();
    for(auto& flag:state.flags){flag={};flag.phase=LocalWsgFlagPhase::Waiting;}
    activePvpMatches.erase(state.match);++transientObjectsRevision;
}
bool wsgTryCapture(LocalWsgRuntime& state,LocalRealmPlayer& p,const std::vector<LocalRealmPlayer*>& players) {
    const auto* member=wsgMember(state,p,true);if(!member||p.vehicleGuid)return false;
    const auto side=member->team;auto& enemy=state.flags[1-side];
    if(state.flags[side].phase!=LocalWsgFlagPhase::Base||enemy.phase!=LocalWsgFlagPhase::Carrier||
       enemy.carrier!=p.guid||enemy.carrierPositionRevision!=p.positionRevision||!wsgInsideCapture(p,side))return false;
    auto world=std::find_if(pvpInstances.begin(),pvpInstances.end(),[&](const auto& w){return w.match==state.match;});
    if(world==pvpInstances.end())return false;
    const auto row=std::find_if(world->scores.begin(),world->scores.end(),[&](const auto& r){return r.guid==p.guid;});
    if(row==world->scores.end())return false;
    localPvpScoreAdd(row->flagCaptures,uint32_t(1));++state.captures[side];state.lastCapture=side;
    wsgAwardTeam(state,side,2,true,players);
    wsgResetAssault(state);
    for(auto& flag:state.flags) {
        flag={};flag.phase=LocalWsgFlagPhase::Waiting;flag.remainingMs=kLocalWsgCaptureRespawnMs;
    }
    if(state.captures[side]>=state.maxCaptures)wsgFinish(state,side,players);
    ++transientObjectsRevision;return true;
}
bool tickWsgObjectives(float seconds,const std::vector<LocalRealmPlayer*>& players) {
    if(!std::isfinite(seconds)||seconds<=0)return false;
    const double elapsed=double(seconds)*1000;bool changed=false;
    for(auto& [id,state]:wsgObjectives) {
        if(state.finished)continue;
        if(!activePvpMatches.count(id)) {
            // Active admission alone is not the lifecycle/result authority.
            // A temporary suspension keeps the committed clock and objectives;
            // the actual host director separately commits finish/cancellation.
            continue;
        }
        if(!state.activated) {
            state.activated=true;
            // StartingEventOpenDoors opens all source doors. The four Alliance
            // doors remain; the Horde pair retires after five seconds; the four
            // type-5 decorative gates vanish immediately (pinned AC WSG source).
            for(size_t i=0;i<state.gates.size();++i) {
                auto& gate=state.gates[i];
                if(i<4||i==6||i==7)gate.object.goState=0;
                else gate.visible=false;
                if(i==6||i==7)gate.despawnMs=5000;
            }
            for(auto& buff:state.buffs)buff.visible=true;
            changed=true;
        }
        state.elapsedMs+=elapsed;
        for(auto& gate:state.gates)if(gate.visible&&gate.despawnMs>0) {
            gate.despawnMs=std::max(0.0,gate.despawnMs-elapsed);
            if(gate.despawnMs==0){gate.visible=false;changed=true;}
        }
        for(auto& buff:state.buffs)if(!buff.visible&&buff.remainingMs>0) {
            buff.remainingMs=std::max(0.0,buff.remainingMs-elapsed);
            if(buff.remainingMs==0){buff.visible=true;changed=true;++transientObjectsRevision;}
        }
        // WSG buff objects are type-6 proximity traps, not clickable objects.
        // The host match/member/life and phase are authoritative; only a
        // decoded, supported timed aura may be granted. Missing DBC spell
        // semantics deliberately leave the trap visible and inert.
        for(auto& buff:state.buffs)if(buff.visible) {
            const auto* object=objectTemplate(buff.object.entry);
            const auto* aura=content?content->spell(buff.spell):nullptr;
            if(!object||!aura||!aura->unsupportedReason.empty()||!aura->durationMs||
               !aura->triggeredOnly||!localHasTimedAura(*aura))continue;
            const auto* bounds=localFindGameObjectDisplayBounds(gameObjectBounds,object->displayId);
            for(auto* p:players)if(p&&wsgMember(state,*p,true)&&!p->vehicleGuid&&
                (p->phaseMask&buff.phaseMask)&&
                localGameObjectAtInteractDistance(bounds,object->size,buff.object.orientation,
                    p->x-buff.object.x,p->y-buff.object.y,p->z-buff.object.z)) {
                if(localApplyItemTriggeredAura(*p,*content,*aura,p->guid)) {
                    buff.visible=false;buff.remainingMs=buff.respawnMs;
                    changed=true;++transientObjectsRevision;
                }
                break;
            }
        }
        if(state.assaultClockActive) {
            state.assaultElapsedMs+=elapsed;
            const auto spell=state.assaultElapsedMs>=kLocalWsgBrutalAssaultMs?kLocalWsgBrutalAssaultSpell:
                state.assaultElapsedMs>=kLocalWsgFocusedAssaultMs?kLocalWsgFocusedAssaultSpell:0u;
            if(state.assaultSpell!=spell){state.assaultSpell=spell;changed=true;}
        }
        for(auto& [owner,remaining]:state.recentlyDropped)remaining=std::max(0.0,remaining-elapsed);
        std::erase_if(state.recentlyDropped,[](const auto& entry){return entry.second==0;});
        std::erase_if(state.recentApplications,[&](const auto& entry){return !state.recentlyDropped.count(entry.first);});
        if(state.elapsedMs>=kLocalWsgActiveLimitMs) {
            const auto winner=state.captures[0]==state.captures[1]?state.lastCapture:
                uint8_t(state.captures[0]>state.captures[1]?0:1);
            wsgFinish(state,winner,players);changed=true;continue;
        }
        for(size_t side=0;side<2;++side) {
            auto& flag=state.flags[side];
            if(flag.phase==LocalWsgFlagPhase::Carrier) {
                const auto* carrier=player(flag.carrier,players);
                if(!carrier||!wsgMember(state,*carrier,true)||carrier->positionRevision!=flag.carrierPositionRevision) {
                    wsgDropFlag(state,side,carrier);changed=true;
                } else {
                    flag.lastCarrierPosition={489,state.world,carrier->x,carrier->y,carrier->z,carrier->orientation};
                    flag.lastCarrierPhaseMask=carrier->phaseMask;
                }
            } else if(flag.phase==LocalWsgFlagPhase::Ground||flag.phase==LocalWsgFlagPhase::Waiting) {
                flag.remainingMs=std::max(0.0,flag.remainingMs-elapsed);
                if(flag.remainingMs==0){changed=wsgSpawnBase(state,side)||changed;}
            }
        }
        for(auto* p:players)if(p)changed=wsgTryCapture(state,*p,players)||changed;
    }
    return changed;
}
