// the arenas' own objects (BattlegroundBE/NA/RL/DS/RV): the start doors, the Shadow Sight traps, Dalaran
// Sewers' waterfall cycle and Ring of Valor's elevators, fire and pillars, all seen by every viewer as
// transient objects with their GO state (0 active/open, 1 ready/closed).
struct LocalArenaObjectRuntime { LocalTransientObjectView object; LocalArenaObjectRole role{}; bool visible=true; double remainingMs=0; };
struct LocalArenaRuntime {
    uint32_t mapId=0,world=0;
    std::vector<LocalArenaObjectRuntime> objects;
    bool activated=false;
    double eventMs=0;    // DS: until the next waterfall step; RV: until the next state
    uint8_t stage=0;     // DS: 0 off, 1 warning, 2 on; RV: 0 elevators rising, 1 fire open, 2 pillars
    double spoutMs=0,pipeMs=0; uint32_t pipeCount=0; // DS: the Water Spout repeat, the pipe flushes
};
std::map<uint64_t,LocalArenaRuntime> arenaObjectives;
static const LocalArenaObjectSpawn* localArenaSpawns(uint32_t mapId,size_t& count) {
    switch(mapId) {
    case 562: count=kLocalArenaBladesEdge.size();return kLocalArenaBladesEdge.data();
    case 559: count=kLocalArenaNagrand.size();return kLocalArenaNagrand.data();
    case 572: count=kLocalArenaRuinsOfLordaeron.size();return kLocalArenaRuinsOfLordaeron.data();
    case 617: count=kLocalArenaDalaranSewers.size();return kLocalArenaDalaranSewers.data();
    case 618: count=kLocalArenaRingOfValor.size();return kLocalArenaRingOfValor.data();
    default: count=0;return nullptr;
    }
}
size_t arenaReservedObjectViews() const {
    size_t count=0;for(const auto& entry:arenaObjectives)count+=entry.second.objects.size();return count;
}
std::vector<LocalTransientObjectView> arenaObjectViews() const {
    std::vector<LocalTransientObjectView> result;
    for(const auto& [match,state]:arenaObjectives) {
        if(std::none_of(pvpInstances.begin(),pvpInstances.end(),[&](const auto& w){return w.match==match&&w.arena;}))continue;
        for(const auto& o:state.objects)if(o.visible)result.push_back(o.object);
    }
    return result;
}
uint32_t arenaWaterfallDelayMs() {
    return kLocalDsWaterfallMinMs+uint32_t(objectRandom()%(kLocalDsWaterfallMaxMs-kLocalDsWaterfallMinMs+1));
}
// Unit::KnockbackFrom on a character: SMSG_MOVE_KNOCK_BACK away from (x, y) for its client to fly.
static void arenaKnockback(LocalRealmPlayer& p,float x,float y,float speedXY,float speedZ) {
    const float dx=p.x-x,dy=p.y-y,len=std::sqrt(dx*dx+dy*dy);
    p.knockbackCos=len>0.001f?dx/len:std::cos(p.orientation);p.knockbackSin=len>0.001f?dy/len:std::sin(p.orientation);
    p.knockbackSpeedXY=std::min(1000.f,speedXY);p.knockbackSpeedZ=std::min(1000.f,std::max(0.f,speedZ));
    ++p.knockbackSequence;if(!p.knockbackSequence)p.knockbackSequence=1;
}
void setArenaState(LocalArenaRuntime& state,LocalArenaObjectRole role,uint8_t goState,bool& changed) {
    for(auto& o:state.objects)if(o.role==role&&o.object.goState!=goState){o.object.goState=goState;changed=true;}
}
// StartingEventOpenDoors, then each arena's PostUpdateImpl.
bool tickArenaObjectives(float seconds,const std::vector<LocalRealmPlayer*>& players) {
    if(arenaObjectives.empty()||!std::isfinite(seconds)||seconds<=0)return false;
    const double elapsed=double(seconds)*1000;bool changed=false;
    for(auto& [match,state]:arenaObjectives) {
        if(!activePvpMatches.count(match))continue;
        const auto world=std::find_if(pvpInstances.begin(),pvpInstances.end(),[&](const auto& w){return w.match==match;});
        if(world==pvpInstances.end())continue;
        if(!state.activated) {
            state.activated=true;changed=true;
            for(auto& o:state.objects) {
                if(o.role==LocalArenaObjectRole::Door||o.role==LocalArenaObjectRole::RvElevator)o.object.goState=0;   // DoorOpen
                if(o.role==LocalArenaObjectRole::Buff){o.visible=false;o.remainingMs=kLocalArenaBuffDelayMs;}
                if(o.role==LocalArenaObjectRole::DsWaterCollision||o.role==LocalArenaObjectRole::DsWater)o.object.goState=0; // the water off
            }
            if(state.mapId==617){state.stage=0;state.eventMs=arenaWaterfallDelayMs();state.pipeCount=0;state.pipeMs=kLocalDsPipeFirstMs;}
            if(state.mapId==618){state.stage=0;state.eventMs=kLocalRvFirstMs;}
        }
        for(auto& o:state.objects)if(o.role==LocalArenaObjectRole::Buff&&!o.visible) {
            o.remainingMs=std::max(0.0,o.remainingMs-elapsed);
            if(o.remainingMs==0){o.visible=true;changed=true;}
        }
        // The Shadow Sight trap: the first living member inside it takes 34709, the trap goes for 90 s.
        if(const auto* aura=content?content->spell(kLocalArenaShadowSightSpell):nullptr;aura&&aura->unsupportedReason.empty()&&aura->durationMs&&aura->triggeredOnly)
            for(auto& o:state.objects) {
                if(o.role!=LocalArenaObjectRole::Buff||!o.visible)continue;
                const auto* object=objectTemplate(o.object.entry);
                if(!object)continue;
                const auto* bounds=localFindGameObjectDisplayBounds(gameObjectBounds,object->displayId);
                for(auto* p:players) {
                    if(!p||p->mapId!=world->mapId||p->instanceId!=world->id||p->dead||p->ghost||!p->health||p->vehicleGuid)continue;
                    if(std::none_of(world->members.begin(),world->members.end(),[&](const auto& m){return m.guid==p->guid&&!m.departed&&m.team<2;}))continue;
                    if(!localGameObjectAtInteractDistance(bounds,object->size,o.object.orientation,p->x-o.object.x,p->y-o.object.y,p->z-o.object.z))continue;
                    if(localApplyItemTriggeredAura(*p,*content,*aura,p->guid)) {
                        o.visible=false;o.remainingMs=kLocalArenaBuffDelayMs;changed=true;
                        LOG_INFO("[LOCAL_ARENA] Shadow Sight taken match=",match," by=",p->guid);
                    }
                    break;
                }
            }
        // HandleAreaTrigger: out of the arena (fallen through or over a wall) - back in; Ring of Valor not while the
        // elevators rise.
        if(content&&!(state.mapId==618&&state.stage==0))
            for(auto* p:players) {
                if(!p||p->mapId!=world->mapId||p->instanceId!=world->id||p->dead||p->flight.active||p->vehicleGuid)continue;
                if(std::none_of(world->members.begin(),world->members.end(),[&](const auto& m){return m.guid==p->guid&&!m.departed&&m.team<2;}))continue;
                for(const auto& t:kLocalArenaTeleportTriggers) {
                    if(t.mapId!=world->mapId)continue;
                    const LocalQuestDefinition::ExploreTrigger volume{t.mapId,t.x,t.y,t.z,t.radius,t.boxX,t.boxY,t.boxZ,t.boxO};
                    if(!localInExploreTrigger(volume,p->mapId,p->x,p->y,p->z))continue;
                    p->x=t.toX;p->y=t.toY;p->z=t.toZ;if(!t.keepFacing)p->orientation=t.toO;
                    p->transportEntry=0;++p->positionRevision;finishLocalTeleport(*p,*content);
                    LOG_INFO("[LOCAL_ARENA] out of the arena match=",match," player=",p->guid," trigger=",t.id);
                    break;
                }
            }
        if(state.mapId==617) { // BattlegroundDS: warning (the water), on (the collision too), off
            std::vector<LocalRealmPlayer*> inside;
            for(auto* p:players)
                if(p&&p->mapId==world->mapId&&p->instanceId==world->id&&!p->dead&&!p->ghost&&p->health&&!p->vehicleGuid&&
                   std::any_of(world->members.begin(),world->members.end(),[&](const auto& m){return m.guid==p->guid&&!m.departed&&m.team<2;}))
                    inside.push_back(p);
            const auto within=[](const LocalRealmPlayer& p,const LocalArenaPoint& at,float radius) {
                const float dx=p.x-at.x,dy=p.y-at.y,dz=p.z-at.z;return dx*dx+dy*dy+dz*dz<=radius*radius;
            };
            // HandleAreaTrigger 5347/5348: back in a pipe after both flushes - flush again.
            if(state.pipeCount>=kLocalDsPipeCount)
                for(const auto* p:inside)for(const auto& t:kLocalDsPipeTriggers)if(within(*p,t,kLocalDsPipeTriggerRadius))state.pipeCount=0;
            if(state.pipeCount<kLocalDsPipeCount) {
                state.pipeMs-=elapsed;
                if(state.pipeMs<0) {
                    for(const auto& spout:kLocalDsPipeSpouts)for(auto* p:inside) {
                        if(!within(*p,spout,kLocalDsFlushRadius+kLocalDefaultCombatReach))continue;
                        const float dx=p->x-spout.x,dy=p->y-spout.y,dz=p->z-spout.z;
                        const float distance=std::max(0.f,std::sqrt(dx*dx+dy*dy+dz*dz)-kLocalDefaultCombatReach-kLocalDsSpoutCombatReach);
                        arenaKnockback(*p,spout.x,p->y,20.f+(kLocalDsFlushRadius-distance),kLocalDsFlushZ);
                        LOG_INFO("[LOCAL_ARENA] Flush match=",match," player=",p->guid," xy=",p->knockbackSpeedXY);
                    }
                    ++state.pipeCount;state.pipeMs=kLocalDsPipeDelayMs;
                }
            }
            if(state.stage==2) { // BG_DS_EVENT_WATERFALL_KNOCKBACK: Water Spout every 1.5 s; rooted characters stay, casts break
                state.spoutMs-=elapsed;
                while(state.spoutMs<=0) {
                    state.spoutMs+=kLocalDsWaterSpoutMs;
                    for(auto* p:inside) {
                        if(!within(*p,kLocalDsWaterfallSpout,kLocalDsWaterSpoutRadius+kLocalDefaultCombatReach)||(localPlayerControl(*p)&2u))continue;
                        if(p->castingSpellId)clearCast(*p,LocalCastStatus::Interrupted);
                        arenaKnockback(*p,kLocalDsWaterfallSpout.x,kLocalDsWaterfallSpout.y,kLocalDsWaterSpoutXY,kLocalDsWaterSpoutZ);
                        LOG_INFO("[LOCAL_ARENA] Water Spout match=",match," player=",p->guid);
                    }
                }
            }
            state.eventMs-=elapsed;
            while(state.eventMs<=0) {
                if(state.stage==0){setArenaState(state,LocalArenaObjectRole::DsWater,1,changed);state.stage=1;state.eventMs+=kLocalDsWaterfallWarningMs;}
                else if(state.stage==1){setArenaState(state,LocalArenaObjectRole::DsWaterCollision,1,changed);state.stage=2;state.eventMs+=kLocalDsWaterfallMs;state.spoutMs=kLocalDsWaterSpoutMs;}
                else {
                    setArenaState(state,LocalArenaObjectRole::DsWaterCollision,0,changed);setArenaState(state,LocalArenaObjectRole::DsWater,0,changed);
                    state.stage=0;state.eventMs+=arenaWaterfallDelayMs();
                }
            }
        }
        if(state.mapId==618) { // BattlegroundRV: OPEN_FENCES, CLOSE_FIRE, SWITCH_PILLARS
            state.eventMs-=elapsed;
            while(state.eventMs<=0) {
                if(state.stage==0){setArenaState(state,LocalArenaObjectRole::RvFire,0,changed);state.stage=1;state.eventMs+=kLocalRvCloseFireMs;}
                else if(state.stage==1){setArenaState(state,LocalArenaObjectRole::RvFire,1,changed);state.stage=2;state.eventMs+=kLocalRvFireToPillarMs;}
                else {
                    // UpdatePillars: the axe pillar decides - while it stands ready the first group goes active.
                    const auto axe=std::find_if(state.objects.begin(),state.objects.end(),[](const auto& o){return o.object.entry==194583u;});
                    const bool raise=axe!=state.objects.end()&&axe->object.goState==1;
                    setArenaState(state,LocalArenaObjectRole::RvPillarA,raise?0:1,changed);
                    setArenaState(state,LocalArenaObjectRole::RvPillarB,raise?1:0,changed);
                    state.eventMs+=kLocalRvPillarSwitchMs;
                }
            }
        }
    }
    if(changed)++transientObjectsRevision;
    return changed;
}
