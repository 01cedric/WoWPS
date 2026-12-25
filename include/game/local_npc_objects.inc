// 2.41: summoned game objects on the authority (WorldObject::SummonGameObject
// for SMART_ACTION_SUMMON_GO, Spell::EffectSummonObjectWild /
// EffectSummonObject, GameObject::Update's trap and lifetime states) and the
// SmartAI conditions (ConditionMgr::IsObjectMeetToConditions on the SmartAI
// rows). Included inside LocalGameplay::Impl after local_npc_gossip.inc.
// ------------------------------------------------------------- objects
std::vector<LocalTransientObject> transientObjects;
uint32_t nextTransientObjectSerial=1;
uint64_t transientObjectsRevision=0;
/// 4.1910 Spell::CheckCast's RequiresSpellFocus: a spell focus spawn of the id within its radius, in the user's phase;
/// 4.1980 or, for a place naming objectEntry, a summoned object of that entry within the radius of it, in the user's map,
/// instance and phase (GameObjectFocusCheck over the summoned objects: the Summoning Circle 92388 of The Binding).
bool itemFocusNear(const LocalRealmPlayer& p,const std::vector<LocalItemDefinition::UseCreateFocus>& focus) const {
    return std::any_of(focus.begin(),focus.end(),[&](const auto& f){
        if(f.objectEntry)return std::any_of(transientObjects.begin(),transientObjects.end(),[&](const LocalTransientObject& o){
            const float dx=p.x-o.x,dy=p.y-o.y,dz=p.z-o.z;
            return o.entry==f.objectEntry&&o.mapId==p.mapId&&o.instanceId==p.instanceId&&dx*dx+dy*dy+dz*dz<=f.radius*f.radius&&
                localPhaseVisible(p.phaseMask,o.phaseMask,0);});
        const float dx=p.x-f.x,dy=p.y-f.y,dz=p.z-f.z;
        return f.mapId==p.mapId&&dx*dx+dy*dy+dz*dz<=f.radius*f.radius&&localPhaseVisible(p.phaseMask,f.phaseMask,0);}); // 4.1462 InSamePhase
}
std::map<uint32_t,std::shared_ptr<const LocalObjectTemplate>> objectTemplateCache;
/// A gameobject_template row: the content's own table (tests), else the
/// catalog's objects.pack; an unknown entry caches as absent.
const LocalObjectTemplate* objectTemplate(uint32_t entry) {
    if(!entry||!content)return nullptr;
    const auto own=content->objectTemplates.find(entry);
    if(own!=content->objectTemplates.end())return &own->second;
    auto it=objectTemplateCache.find(entry);
    if(it!=objectTemplateCache.end())return it->second.get();
    if(objectTemplateCache.size()>=512)objectTemplateCache.clear();
    std::shared_ptr<const LocalObjectTemplate> stored;
    if(content->catalog){LocalObjectTemplate t;std::string error;if(content->catalog->object(entry,t,error))stored=std::make_shared<const LocalObjectTemplate>(std::move(t));else if(!error.empty())LOG_WARNING("[LOCAL_OBJECT] template ",entry,": ",error);}
    objectTemplateCache.emplace(entry,stored);
    return stored.get();
}
// ------------------------------------------------------------- 2.97 instance objects
/// The instance objects whose state left their spawn's, by (instance, id);
/// saved with the realm (Save49) and replicated to the instance's guests.
std::map<std::pair<uint32_t,uint32_t>,LocalInstanceObjectState> instanceObjectStates;
uint64_t instanceObjectsRevision=0;
LocalInstanceObjectState instanceObjectState(uint32_t instanceId,const LocalGameObject& o) const {
    if(const auto it=instanceObjectStates.find({instanceId,o.id});it!=instanceObjectStates.end())return it->second;
    // 2.98: a door the instance script's DoorData names stands as its
    // bosses' states say (InstanceScript::AddDoor -> UpdateDoorState).
    LocalInstanceObjectState s;s.instanceId=instanceId;s.id=o.id;s.open=instanceDoorRuleOpen(instanceId,o).value_or(o.initialOpen);s.flags=o.flags;
    // Sunken Temple's InstanceScript::OnGameObjectCreate restores the
    // forcefield from its saved DATA_DEFENDER_KILLED counter.
    if(o.mapId==109u&&o.entry==149431u&&instanceDataValue(instanceId,109u,11u)==6u)s.open=true;
    // P16 the classic instance scripts' OnGameObjectCreate from their saved _encounters (local_instance_ports.inc).
    if(o.instanceObject&&ClassicInstances::map(o.mapId))classicObjectCreate(instanceId,o,s);
    // P16 instance_nexus OnGameObjectCreate (instance_nexus.cpp:106-123): a Containment Sphere whose orb is not DONE and whose
    // boss (Telestra, Anomalus, Ormorok: 0-2) is DONE loses GO_FLAG_NOT_SELECTABLE.
    if(o.mapId==576u&&o.entry>=188526u&&o.entry<=188528u) {
        const uint32_t boss=o.entry-188526u;
        if(bossState(instanceId,5u+boss)!=kLocalBossDone&&bossState(instanceId,boss)==kLocalBossDone)s.flags&=~kLocalGoFlagNotSelectable;
    }
    // a spawn this instance's difficulty does not load (gameobject.spawnMask): absent - a door lets characters
    // through, any other object stands as used up (a chest looted, a goober spent) and cannot be used.
    if(o.initiallyDespawned&&(o.kind==LocalGameObjectKind::Chest||o.kind==LocalGameObjectKind::Resource))s.activated=true; // 4.1452
    if(!instanceObjectInMode(instanceId,o)) {
        if(o.kind==LocalGameObjectKind::Door)s.open=true;
        else s.activated=true;
    }
    return s;
}
/// 4.1793 an instance object's phase now: GameObject::SetPhaseMask of its script (0: its spawn's gameobject.phaseMask).
uint32_t objectPhaseMask(uint32_t instanceId,const LocalGameObject& o) const {
    if(!o.instanceObject)return 0;
    const auto it=instanceObjectStates.find({instanceId,o.id});
    return it!=instanceObjectStates.end()?it->second.phaseMask:0u;
}
/// 4.1803 GameObject::GetPhaseMask: the script-set mask, else the spawn's gameobject.phaseMask (1 when unset).
uint32_t objectEffectivePhaseMask(uint32_t instanceId,const LocalGameObject& o) const {
    const uint32_t set=objectPhaseMask(instanceId,o);
    return set?set:(o.requiredPhaseMask?o.requiredPhaseMask:1u);
}
// ------------------------------------------------------------- 2.98 boss states
/// InstanceScript::GetBossState (NOT_STARTED for a boss never set).
uint8_t bossState(uint32_t instanceId,uint32_t bossId) const {
    for(const auto& i:instances)if(i.id==instanceId)return bossId<i.bossStates.size()?i.bossStates[bossId]:kLocalBossNotStarted;
    return kLocalBossNotStarted;
}
/// InstanceScript::UpdateDoorState for a door the map's DoorData names.
std::optional<bool> instanceDoorRuleOpen(uint32_t instanceId,const LocalGameObject& o) const {
    if(!o.instanceObject||o.kind!=LocalGameObjectKind::Door)return std::nullopt;
    const auto rules=localInstanceDoorRules(o.mapId,o.entry);
    if(rules.first==rules.second)return std::nullopt;
    return localInstanceDoorOpen(rules,[&](uint32_t boss){return bossState(instanceId,boss);});
}
/// The map's doors with DoorData rules, read once per map.
mutable std::map<uint32_t,std::vector<const LocalGameObject*>> ruledDoorCache;
const std::vector<const LocalGameObject*>& ruledDoors(uint32_t mapId) const {
    if(const auto it=ruledDoorCache.find(mapId);it!=ruledDoorCache.end())return it->second;
    std::vector<const LocalGameObject*> doors;
    if(localInstanceBossCount(mapId)&&content)for(const auto* o:content->instanceObjectsOnMap(mapId)) {
        const auto rules=localInstanceDoorRules(mapId,o->entry);
        if(o->kind==LocalGameObjectKind::Door&&rules.first!=rules.second)doors.push_back(o);
    }
    return ruledDoorCache.emplace(mapId,std::move(doors)).first->second;
}
/// InstanceScript::SetBossState: the state changes (a DONE boss's minions are
/// not modelled), then UpdateDoorState on the doors that name the boss - a
/// door whose state moves is stored like any other change.
bool setBossState(uint32_t instanceId,uint32_t bossId,uint8_t state) {
    auto inst=std::find_if(instances.begin(),instances.end(),[&](const auto& i){return i.id==instanceId;});
    if(inst==instances.end()||state>kLocalBossSpecial||bossId>=localInstanceBossCount(inst->mapId))return false;
    const uint8_t before=bossId<inst->bossStates.size()?inst->bossStates[bossId]:kLocalBossNotStarted;
    if(before==state)return false;
    const uint32_t mapId=inst->mapId;
    // 3.04: DONE waits while a world-boss minion of the boss is alive.
    if(state==kLocalBossDone)for(const auto& m:npcs)
        if(m.instanceId==instanceId&&m.mapId==mapId&&!m.dead&&!m.npcDespawned&&localNpcRank(m.entry)==3)
            if(const auto* minion=localInstanceMinion(mapId,m.entry);minion&&minion->bossId==bossId)return false;
    std::vector<std::pair<const LocalGameObject*,LocalInstanceObjectState>> doors;
    for(const auto* door:ruledDoors(mapId)) {
        const auto rules=localInstanceDoorRules(mapId,door->entry);
        if(std::any_of(rules.first,rules.second,[&](const auto& r){return r.bossId==bossId;}))doors.emplace_back(door,instanceObjectState(instanceId,*door));
    }
    if(inst->bossStates.size()<=bossId)inst->bossStates.resize(bossId+1,kLocalBossNotStarted);
    inst->bossStates[bossId]=state;
    LOG_INFO("[LOCAL_INSTANCE_BOSS] map=",mapId," instance=",instanceId," boss=",bossId," state=",int(before),"->",int(state)," pending_save=1");
    for(auto& [door,prior]:doors) {
        const bool open=*instanceDoorRuleOpen(instanceId,*door);
        if(prior.open!=open){prior.open=open;storeInstanceObject(prior);}
    }
    ++instanceObjectsRevision;
    instancePortBossState(mapId,instanceId,bossId,state); // 4.1083 the script's SetBossState override
    instanceModesBossState(mapId,instanceId,bossId,state); // 4.1459 a chest its encounter unlocks
    // InstanceScript::UpdateMinionState for the boss's minions in the
    // world (living or corpses).
    for(size_t k=0;k<npcs.size();++k) {
        auto& m=npcs[k];
        if(m.instanceId!=instanceId||m.mapId!=mapId||m.npcUnsummoned||m.npcDespawned)continue;
        const auto* minion=localInstanceMinion(mapId,m.entry);
        if(!minion||minion->bossId!=bossId)continue;
        updateMinionState(m,state);
    }
    return true;
}
/// InstanceScript::UpdateMinionState: NOT_STARTED respawns a dead minion
/// and sends a fighting one home (EnterEvadeMode); IN_PROGRESS respawns a
/// dead one and draws an aggressive one into the fight
/// (DoZoneInCombat(nullptr, 100)).
void updateMinionState(LocalRealmNpc& m,uint8_t state) {
    if(state!=kLocalBossNotStarted&&state!=kLocalBossInProgress)return;
    if(m.dead){if(!m.npcSummonType){m.respawnTimer=0.f;respawnAt.erase(m.guid);}return;}
    if(state==kLocalBossNotStarted) {
        if(m.targetGuid||std::any_of(m.threat.begin(),m.threat.end(),[](const auto& e){return e.guid!=0;}))m.smartEvadeRequested=true;
        return;
    }
    if(npcReactState(m)==2&&tickPlayers)zoneInCombat(m,*tickPlayers,100.f);
}
/// BossAI's transitions for a creature the instance script names a boss:
/// _JustEngagedWith (IN_PROGRESS; 3.02 DoZoneInCombat and the combat pulse
/// every 5 s, SetCombatPulseDelay(5)), _JustDied (DONE), _EnterEvadeMode /
/// _Reset (NOT_STARTED unless DONE); 3.02 _JustDied and _Reset despawn the
/// boss's summons (summons.DespawnAll).
void bossEvent(LocalRealmNpc& n,uint32_t flag,const std::vector<LocalRealmPlayer*>& players) {
    if(!n.instanceId||creatureAI(n))return; // 3.03 a ported script calls its own BossAI helpers
    const auto* boss=localInstanceBoss(n.mapId,n.entry);
    if(!boss||!(boss->flags&flag))return;
    if(flag==kLocalBossFlagEngage) {
        setBossState(n.instanceId,boss->bossId,kLocalBossInProgress);
        zoneInCombat(n,players);n.bossPulseMs=5000;
        return;
    }
    n.bossPulseMs=0;
    if(flag==kLocalBossFlagDeath)setBossState(n.instanceId,boss->bossId,kLocalBossDone);
    else if(bossState(n.instanceId,boss->bossId)!=kLocalBossDone)setBossState(n.instanceId,boss->bossId,kLocalBossNotStarted);
    if(boss->flags&kLocalBossFlagSummonTrack)
        for(auto& m:npcs)if(m.npcSummoner==n.guid&&m.npcSummonType&&!m.npcUnsummoned)npcUnsummon(m,players);
}
/// CreatureAI::DoZoneInCombat (250 yd): every attackable living player of the
/// creature's dungeon instance, its pet and vehicle, joins the threat list.
void zoneInCombat(LocalRealmNpc& n,const std::vector<LocalRealmPlayer*>& players,float range=250.f) {
    if(!n.instanceId||n.dead||!canAttackFn)return;
    const auto engage=[&](uint64_t guid){if(std::none_of(n.threat.begin(),n.threat.end(),[&](const auto& e){return e.guid==guid;}))addThreat(n,guid,1);};
    for(const auto* p:players) {
        if(!p||p->mapId!=n.mapId||p->instanceId!=n.instanceId||p->dead||!p->health||p->ghost)continue;
        if(distance2(p->x,p->y,p->z,n.x,n.y,n.z)>range*range||!canAttackFn(*p,n))continue;
        engage(p->guid);
        for(const auto& pet:pets)if(pet.ownerGuid==p->guid&&pet.health)engage(pet.guid);
        if(p->vehicleGuid)engage(p->vehicleGuid);
    }
    if(!n.targetGuid)for(const auto& e:n.threat)if(e.guid){n.targetGuid=e.guid;break;}
}
/// Creature::Update's combat pulse: a BossAI boss in combat in a dungeon
/// repeats DoZoneInCombat every 5 s.
bool bossPulseTick(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    bool changed=false;
    for(auto& n:npcs) {
        if(!n.bossPulseMs)continue;
        const bool engaged=std::any_of(n.threat.begin(),n.threat.end(),[](const auto& e){return e.guid!=0;});
        if(n.dead||!engaged){n.bossPulseMs=0;continue;}
        if(n.bossPulseMs>elapsedMs){n.bossPulseMs-=elapsedMs;continue;}
        zoneInCombat(n,players);n.bossPulseMs=5000;changed=true;
    }
    return changed;
}
/// BossAI::JustSummoned: summons.Summon, and DoZoneInCombat(summon) while
/// the boss is engaged.
void bossJustSummoned(const LocalRealmNpc& summoner,LocalRealmNpc& summon,const std::vector<LocalRealmPlayer*>& players) {
    const auto* boss=summoner.instanceId&&!creatureAI(summoner)?localInstanceBoss(summoner.mapId,summoner.entry):nullptr;
    if(!boss||!(boss->flags&kLocalBossFlagSummonZone))return;
    if(std::any_of(summoner.threat.begin(),summoner.threat.end(),[](const auto& e){return e.guid!=0;}))zoneInCombat(summon,players);
}
/// 3.01 InstanceScript::GetData of a tracked type.
uint32_t instanceDataValue(uint32_t instanceId,uint32_t mapId,uint32_t type) const {
    if(mapId==109u&&type==10u)return sunkenTempleData(instanceId,type);
    // P14 f7 instance_serpentshrine_cavern GetData(DATA_ALIVE_KEEPERS): _aliveKeepersCount (0 until a keeper's SetData moves it).
    if(mapId==548u&&type==22u){const auto it=instanceData.find((uint64_t(mapId)<<32)|instanceId);if(it==instanceData.end())return 0;const auto f=it->second.find(22u);return f==it->second.end()?0u:f->second;}
    const auto* tracked=localInstanceDataType(mapId,type);if(!tracked)return 0;
    for(const auto& i:instances)if(i.id==instanceId&&i.mapId==mapId)
        for(const auto& [t,v]:i.data)if(t==type)return v;
    return tracked->initial;
}
/// BossAI::CanRespawn: a boss whose state is DONE stays dead.
bool bossKeptDead(const LocalRealmNpc& n) const {
    if(!n.instanceId)return false;
    const auto* boss=localInstanceBoss(n.mapId,n.entry);
    return boss&&bossState(n.instanceId,boss->bossId)==kLocalBossDone;
}
// ------------------------------------------------------------- 3.00 lockouts
/// InstanceSaveMgr::PlayerGetBoundInstance(...)->perm: the instance of `mapId`
/// the player is permanently bound to, or 0.
/// 4.1051 Player::GetRaidDifficulty in a party: its leader's (Group::GetRaidDifficulty), else the player's own.
uint8_t effectiveRaidDifficulty(const LocalRealmPlayer& p,const std::vector<LocalRealmPlayer*>& players) const {
    if(const auto party=partyOf(p.guid))if(const auto leader=partyLeaders.find(party);leader!=partyLeaders.end())
        for(const auto* other:players)if(other&&other->guid==leader->second)return other->raidDifficulty;
    return p.raidDifficulty;
}
/// 4.1047 Player::GetDungeonDifficulty in a party: its leader's (Group::GetDungeonDifficulty), else the player's own.
uint8_t effectiveDungeonDifficulty(const LocalRealmPlayer& p,const std::vector<LocalRealmPlayer*>& players) const {
    if(const auto party=partyOf(p.guid))if(const auto leader=partyLeaders.find(party);leader!=partyLeaders.end())
        for(const auto* other:players)if(other&&other->guid==leader->second)return other->dungeonDifficulty;
    return p.dungeonDifficulty;
}
uint32_t permanentInstance(uint64_t guid,uint32_t mapId,uint8_t difficulty=0) const {
    for(const auto& i:instances)if(i.mapId==mapId&&localDifficultySaveKey(i.mapId,i.difficulty)==localDifficultySaveKey(mapId,difficulty)&&std::find(i.permanentPlayers.begin(),i.permanentPlayers.end(),guid)!=i.permanentPlayers.end())return i.id;
    return 0;
}
/// Unit::Kill -> InstanceMap::PermBindAllPlayers: a CREATURE_FLAG_EXTRA_
/// INSTANCE_BIND kill in a raid (the local realm has no heroic dungeons)
/// binds every player inside who is not yet permanently bound to the map.
/// P16 `scripted`: an instance script's own InstanceMap::PermBindAllPlayers call (instance_karazhan's optional bosses), which
/// binds whatever the creature's flags_extra.
void permBindAllPlayers(const LocalRealmNpc& n,const std::vector<LocalRealmPlayer*>& players,bool scripted=false) {
    if(!n.instanceId)return;
    auto inst=std::find_if(instances.begin(),instances.end(),[&](const auto& i){return i.id==n.instanceId&&i.mapId==n.mapId;});
    if(inst==instances.end())return;
    // a raid or heroic dungeon (InstanceMap::IsRaidOrHeroicDungeon) binds by the template the creature spawned
    // as (4.1051 a raid's 25-player and heroic templates too).
    const auto* rule=localInstanceMapRule(n.mapId);
    if(!inst->difficulty&&(!rule||!rule->raid))return;
    if(scripted) {
    } else if(n.difficultyEntry) {
        const auto* heroic=localHeroicCreatureByHeroicEntry(n.difficultyEntry);
        if(!heroic||!heroic->instanceBind)return;
    } else if(!localInstanceBindCreature(n.entry))return;
    for(const auto* p:players) {
        if(!p||p->mapId!=n.mapId||p->instanceId!=n.instanceId||permanentInstance(p->guid,n.mapId,inst->difficulty))continue;
        inst->permanentPlayers.push_back(p->guid);
        // SMSG_INSTANCE_SAVE_CREATED: the client prints ERR_INSTANCE_SAVED.
        appendNpcDialogue(0,*p,n.mapId,n.instanceId,"You are now saved to this instance.",0);
        LOG_INFO("[LOCAL_INSTANCE_BIND] perm player=",p->guid," map=",n.mapId," instance=",n.instanceId," by=",n.entry," pending_save=1");
    }
}
/// Player::CheckInstanceCount: a player below AccountInstancesPerHour, or
/// one entering an instance already counted, may enter.
struct InstanceEntryTime { uint64_t guid; uint32_t instanceId; double expiresAt; };
std::vector<InstanceEntryTime> instanceEntryTimes;
bool checkInstanceCount(uint64_t guid,uint32_t instanceId) const {
    size_t count=0;
    for(const auto& e:instanceEntryTimes)if(e.guid==guid&&e.expiresAt>now){if(instanceId&&e.instanceId==instanceId)return true;++count;}
    return count<kLocalMaxInstancesPerHour;
}
/// Player::AddInstanceEnterTime: counted from the first entry, for an hour.
void addInstanceEnterTime(uint64_t guid,uint32_t instanceId) {
    std::erase_if(instanceEntryTimes,[&](const auto& e){return e.expiresAt<=now;});
    if(std::none_of(instanceEntryTimes.begin(),instanceEntryTimes.end(),[&](const auto& e){return e.guid==guid&&e.instanceId==instanceId;}))
        if(instanceEntryTimes.size()<LocalGameplay::MaxInstanceEntryTimes)instanceEntryTimes.push_back({guid,instanceId,now+kLocalInstanceHourSeconds});
}
/// The instance clock (LocalGameplay::setInstanceClock).
uint32_t instanceDay=0,instanceSecond=0;bool instanceClockKnown=false;
bool instanceIgnoreLevel=false; // 3.01 config Instance.IgnoreLevel (default off)
std::map<uint32_t,uint8_t> instanceResetWarnings; // instance id -> warnings sent
/// Player::RepopAtGraveyard for a dungeon: the way out is the instance's
/// entrance (the point the player entered from).
/// 4.1043 Player::BindToInstance: the pending instance's permanent bind (InstanceSaveMgr::PlayerBindToInstance, perm).
void bindPendingInstance(LocalRealmPlayer& p) {
    auto it=std::find_if(instances.begin(),instances.end(),[&](const auto& i){return i.id==p.pendingBindInstance;});
    if(it==instances.end()||std::find(it->permanentPlayers.begin(),it->permanentPlayers.end(),p.guid)!=it->permanentPlayers.end())return;
    for(auto& other:instances)if(other.id!=it->id&&other.mapId==it->mapId)std::erase(other.permanentPlayers,p.guid),std::erase(other.extendedPlayers,p.guid);
    if(it->permanentPlayers.size()<kLocalMaxInstancePermanentBinds)it->permanentPlayers.push_back(p.guid);
}
void evictFromInstance(LocalRealmPlayer& p) {
    if(p.hasInstanceReturn){p.mapId=p.returnMapId;p.instanceId=p.returnInstanceId;p.x=p.returnX;p.y=p.returnY;p.z=p.returnZ;p.orientation=p.returnOrientation;}
    else {p.instanceId=0;}
    p.hasInstanceReturn=false;p.attackTarget=0;p.portalCooldown=2;++p.positionRevision;
    finishLocalTeleport(p,*content);regionTimer=1;
}
/// InstanceSaveMgr::_ResetOrWarnAll: at a map's reset time every save of the
/// map goes (its binds, creatures, objects, boss states); the players inside
/// are sent out first (InstanceMap::Reset(INSTANCE_RESET_GLOBAL)). Before it
/// the players inside are warned (SendResetWarnings) 1 h, 15, 5 and 1 min ahead.
bool instanceResetsTick(const std::vector<LocalRealmPlayer*>& players) {
    if(!instanceClockKnown)return false;
    bool changed=false;
    for(auto it=instances.begin();it!=instances.end();) {
        const auto* rule=localInstanceMapRule(it->mapId);
        // a heroic instance resets on MapDifficulty.dbc's difficulty 1 period.
        const auto* heroic=it->difficulty?localDifficultyMap(it->mapId,it->difficulty):nullptr;
        const uint32_t resetDays=heroic?heroic->resetDays:rule?rule->resetDays:0;
        if(!resetDays){++it;continue;}
        if(!it->resetDay){it->resetDay=localInstanceNextResetDay(instanceDay,resetDays);changed=true;}
        const auto* map=definition(maps,it->mapId);
        const std::string name=map&&!map->name.empty()?map->name:"Instance "+std::to_string(it->mapId);
        if(instanceDay<it->resetDay) {
            const uint64_t left=uint64_t(it->resetDay-instanceDay)*86400-std::min<uint32_t>(instanceSecond,86399);
            auto& sent=instanceResetWarnings[it->id];
            while(sent<std::size(kLocalInstanceResetWarnings)&&left<=kLocalInstanceResetWarnings[sent]) {
                const uint32_t minutes=uint32_t((left+59)/60);
                const std::string text=left>=3600?name+" will reset in "+std::to_string(left/3600)+" hour(s).":
                    name+" will reset in "+std::to_string(minutes)+" minute(s)."+(left<=900?" Please exit the instance or you will be returned to your bind location!":"");
                for(const auto* p:players)if(p&&p->mapId==it->mapId&&p->instanceId==it->id)appendNpcDialogue(0,*p,it->mapId,it->id,text,0);
                ++sent;
            }
            ++it;continue;
        }
        for(auto* p:players)if(p&&p->mapId==it->mapId&&p->instanceId==it->id)evictFromInstance(*p);
        // InstanceSaveMgr::_ResetSave: a save with an extended bind stays (its progress and dead creatures);
        // the binds not extended go and the extended ones lose the flag, until the next reset.
        if(!it->extendedPlayers.empty()) {
            it->permanentPlayers=std::move(it->extendedPlayers);it->extendedPlayers.clear();
            it->resetDay=localInstanceNextResetDay(instanceDay,resetDays);instanceResetWarnings.erase(it->id);
            LOG_INFO("[LOCAL_INSTANCE] global reset map=",it->mapId," instance=",it->id," kept for ",it->permanentPlayers.size()," extended binds");
            ++it;changed=true;continue;
        }
        const uint64_t key=NpcPrefix|(uint64_t(it->id)<<32);
        for(auto r=respawnAt.begin();r!=respawnAt.end();)if((r->first&0xffffffff00000000ULL)==key)r=respawnAt.erase(r);else ++r;
        resetInstanceObjects(it->id);forgetInstanceRuntimeState(it->id);
        LOG_INFO("[LOCAL_INSTANCE] global reset map=",it->mapId," instance=",it->id," day=",instanceDay," binds=",it->permanentPlayers.size()," pending_save=1");
        it=instances.erase(it);changed=true;
    }
    return changed;
}
/// 4.1103 an instance object belongs to an instance (instanceId != 0) or, an open-world
/// script object, to the open world (instance 0).
static bool instanceObjectInScope(const LocalGameObject& o,uint32_t instanceId){return instanceId?!o.worldObject:o.worldObject;}
void storeInstanceObject(LocalInstanceObjectState s) {
    ++s.revision;instanceObjectStates[{s.instanceId,s.id}]=s;++instanceObjectsRevision;
    LOG_INFO("[LOCAL_INSTANCE_OBJECT] instance=",s.instanceId," object=",s.id," open=",s.open," activated=",s.activated,
        " flags=",s.flags," remaining=",s.remainingMs," revision=",s.revision);
}
/// GameObject::UseDoorOrButton: only a ready object (loot state GO_READY)
/// switches (SwitchDoorOrButton: closed -> open, open -> closed) and becomes
/// activated; with the template's auto-close time it switches back after
/// `restoreMs` (or that time), without one it stays activated.
/// 3.07 GameObject::SetLootState -> SmartGameObjectAI::OnStateChanged: the
/// changes queued here reach the object scripts at the tick's end
/// (goSmartsTick, where the characters are at hand).
struct PendingGoState { uint32_t instanceId=0; uint64_t objectId=0; uint32_t lootState=0; uint64_t unit=0; };
std::vector<PendingGoState> pendingGoStates;
static uint32_t goSpawnGuid(const LocalGameObject& o){
    if(o.instanceObject)return o.id&~kLocalInstanceObjectIdBit;
    return o.catalogObject&&(o.id&kLocalQuestObjectIdBit)?o.id&~kLocalQuestObjectIdBit:0u; // 3.08 a catalog quest object
}
void queueGoLootState(uint32_t instanceId,const LocalGameObject& o,uint32_t lootState,uint64_t unit=0,uint64_t sourceGuid=0) {
    if(lootState>3||pendingGoStates.size()>=256)return;
    if(sourceGuid) {
        const auto* placed=transientObject(sourceGuid);
        if(!placed||placed->entry!=o.entry||placed->mapId!=o.mapId||placed->instanceId!=instanceId)return;
        if(localGoSmartOwner(o.entry,0))pendingGoStates.push_back({instanceId,sourceGuid,lootState,unit});
    } else if(localGoSmartOwner(o.entry,goSpawnGuid(o)))
        pendingGoStates.push_back({instanceId,o.id,lootState,unit});
}
bool useInstanceDoorOrButton(uint32_t instanceId,const LocalGameObject& o,uint32_t restoreMs=0,uint64_t user=0) {
    if(o.kind!=LocalGameObjectKind::Door&&o.kind!=LocalGameObjectKind::Button)return false;
    auto s=instanceObjectState(instanceId,o);
    if(s.activated)return false;
    s.open=!s.open;s.activated=true;s.remainingMs=o.autoCloseMs?(restoreMs?restoreMs:o.autoCloseMs):0;
    storeInstanceObject(s);queueGoLootState(instanceId,o,2,user); // GO_ACTIVATED
    return true;
}
/// 3.07 GameObject::Use of a GAMEOBJECT_TYPE_GOOBER (after the AI's
/// GossipHello): nothing while GO_FLAG_IN_USE; with an auto-close time it is
/// marked in use, activated (SetLootState(GO_ACTIVATED, user)) and set
/// active until the time passes.
bool useInstanceGoober(uint32_t instanceId,const LocalGameObject& o,uint64_t user) {
    auto s=instanceObjectState(instanceId,o);
    if(s.flags&kLocalGoFlagInUse)return false;
    if(o.autoCloseMs) {
        s.flags|=kLocalGoFlagInUse;s.activated=true;s.open=true;s.remainingMs=o.autoCloseMs;
        storeInstanceObject(s);queueGoLootState(instanceId,o,2,user);
    }
    return true;
}
/// GameObject::Update, GO_ACTIVATED: a door or button with an auto-close time
/// switches back (ResetDoorOrButton) and is ready again; 3.07 a goober drops
/// GO_FLAG_IN_USE and goes back to GO_STATE_READY. Both pass through
/// GO_JUST_DEACTIVATED to GO_READY.
bool instanceObjectsTick(uint32_t ms) {
    bool changed=false;
    for(auto& [key,s]:instanceObjectStates) {
        if(!s.remainingMs)continue;
        if(s.remainingMs>ms){s.remainingMs-=ms;continue;}
        s.remainingMs=0;
        const auto* o=content?content->gameObject(s.id):nullptr;
        if(o&&o->kind==LocalGameObjectKind::Goober){s.flags&=~kLocalGoFlagInUse;s.open=false;s.activated=false;}
        else if(o&&(o->kind==LocalGameObjectKind::Chest||o->kind==LocalGameObjectKind::Resource))s.activated=false; // 3.09: the chest returns / refills; 4.1442 a node
        else if(s.activated){s.open=!s.open;s.activated=false;}
        if(o){queueGoLootState(s.instanceId,*o,3);queueGoLootState(s.instanceId,*o,1);}
        ++s.revision;++instanceObjectsRevision;changed=true;
    }
    return changed;
}
/// InstanceMap::Reset: the instance's objects return to their spawn state.
void resetInstanceObjects(uint32_t instanceId) {
    for(auto it=instanceObjectStates.begin();it!=instanceObjectStates.end();)
        if(it->first.first==instanceId)it=instanceObjectStates.erase(it);else ++it;
    ++instanceObjectsRevision;
    resetGoSmarts(instanceId); // 3.07 the objects' scripts start afresh
}
/// SMART_ACTION_ACTIVATE_GOBJECT: a non-door object is made ready first
/// (SetLootState(GO_READY)), then GameObject::UseDoorOrButton.
void smartActivateObjects(uint32_t instanceId,bool alternative,const std::vector<SmartUnit>& targets) {
    (void)alternative; // ACTIVE_ALTERNATIVE presents like ACTIVE here.
    for(const auto& t:targets) {
        // P15 a summoned door (Mograine's Strongbox): GO_STATE_ACTIVE on the placed object (UseDoorOrButton; its auto-close
        // timer is not kept - RESET_GOBJECT closes it, as Mograine's script does).
        if(t.g&&t.transientGuid){if(auto* placed=transientObject(t.transientGuid);placed&&placed->type==kLocalObjectTypeDoor&&placed->goState!=0)
            {placed->goState=0;++transientObjectsRevision;}continue;}
        // an open-world script object too (its instance-0 state, as the other object actions keep it).
        if(!t.g||!t.g->instanceObject||!instanceObjectInScope(*t.g,instanceId))continue;
        if(t.g->kind==LocalGameObjectKind::Button){auto s=instanceObjectState(instanceId,*t.g);if(s.activated){s.activated=false;s.remainingMs=0;storeInstanceObject(s);}}
        // UseDoorOrButton on a goober: GO_STATE_ACTIVE and GO_ACTIVATED until its auto-close time.
        if(t.g->kind==LocalGameObjectKind::Goober) {
            auto s=instanceObjectState(instanceId,*t.g);
            if(s.activated)continue; // m_lootState != GO_READY after SetLootState(GO_READY)? only while active
            s.open=true;s.activated=true;s.remainingMs=t.g->autoCloseMs;storeInstanceObject(s);queueGoLootState(instanceId,*t.g,2);
            continue;
        }
        useInstanceDoorOrButton(instanceId,*t.g);
    }
}
/// SMART_ACTION_RESET_GOBJECT / GameObject::ResetDoorOrButton for modeled
/// instance doors, buttons, and goobers. Unsupported object kinds are ignored.
void smartResetGameObjects(uint32_t instanceId,const std::vector<SmartUnit>& targets) {
    for(const auto& t:targets) {
        // P15 a summoned door (Mograine's Strongbox): back to GO_STATE_READY on the placed object.
        if(t.g&&t.transientGuid){if(auto* placed=transientObject(t.transientGuid);placed&&placed->type==kLocalObjectTypeDoor&&placed->goState!=1)
            {placed->goState=1;++transientObjectsRevision;}continue;}
        if(!t.g||!t.g->instanceObject||!instanceObjectInScope(*t.g,instanceId)||(t.g->kind!=LocalGameObjectKind::Door&&
           t.g->kind!=LocalGameObjectKind::Button&&t.g->kind!=LocalGameObjectKind::Goober))continue;
        auto s=instanceObjectState(instanceId,*t.g);
        if(!s.activated)continue; // GO_READY / GO_JUST_DEACTIVATED are no-ops upstream
        if(t.g->kind==LocalGameObjectKind::Goober){s.flags&=~kLocalGoFlagInUse;s.open=false;}
        else s.open=!s.open; // SwitchDoorOrButton(false)
        s.activated=false;s.remainingMs=0;storeInstanceObject(s);
        queueGoLootState(instanceId,*t.g,3);queueGoLootState(instanceId,*t.g,1);
    }
}
/// SMART_ACTION_SET_GO_FLAG / ADD_GO_FLAG / REMOVE_GO_FLAG (mode 0 / 1 / 2).
std::unordered_map<uint32_t,uint32_t> worldObjectFlags; // 4.1272 GameObject::SetGameObjectFlag of an open-world scripted object
void smartObjectFlags(uint32_t instanceId,uint8_t mode,uint32_t flags,const std::vector<SmartUnit>& targets) {
    for(const auto& t:targets) {
        // an open-world object with its own script: its flags kept beside the template's.
        if(!t.transientGuid&&t.g&&!t.g->instanceObject&&!instanceId&&worldScriptObject(*t.g)) {
            const auto it=worldObjectFlags.find(t.g->id);const uint32_t cur=it!=worldObjectFlags.end()?it->second:t.g->flags;
            const uint32_t next=mode==0?flags:mode==1?(cur|flags):(cur&~flags);
            if(next==t.g->flags)worldObjectFlags.erase(t.g->id);else worldObjectFlags[t.g->id]=next;
            continue;
        }
        if(t.transientGuid) {
            auto* placed=transientObject(t.transientGuid);
            if(!placed||!t.g||placed->entry!=t.g->entry||placed->instanceId!=instanceId||placed->mapId!=t.g->mapId)continue;
            const uint32_t next=mode==0?flags:mode==1?(placed->flags|flags):(placed->flags&~flags);
            if(next!=placed->flags){placed->flags=next;++transientObjectsRevision;}
            continue;
        }
        if(!t.g||!t.g->instanceObject||!instanceObjectInScope(*t.g,instanceId)||(t.g->kind!=LocalGameObjectKind::Door&&t.g->kind!=LocalGameObjectKind::Button&&t.g->kind!=LocalGameObjectKind::Goober&&t.g->kind!=LocalGameObjectKind::QuestGiver&&
                                                                                    t.g->kind!=LocalGameObjectKind::Chest))continue; // 4.1452 a chest its encounter unlocks
        auto s=instanceObjectState(instanceId,*t.g);
        const uint32_t next=mode==0?flags:mode==1?(s.flags|flags):(s.flags&~flags);
        if(next==s.flags)continue;
        s.flags=next;storeInstanceObject(s);
    }
}
void setTransientLootState(LocalTransientObject& object,uint8_t state,uint64_t unit=0) {
    object.lootState=state;object.lootStateUnit=unit;
    LocalGameObject adapter;adapter.entry=object.entry;adapter.mapId=object.mapId;
    queueGoLootState(object.instanceId,adapter,state,unit,object.guid);
}
/// SMART_ACTION_SET_GO_LOOT_STATE: GO_ACTIVATED (2) holds the object,
/// GO_READY (1) / GO_JUST_DEACTIVATED (3) / GO_NOT_READY (0) release it.
void smartObjectLootState(uint32_t instanceId,uint32_t lootState,const std::vector<SmartUnit>& targets) {
    if(lootState>3)return;
    for(const auto& t:targets) {
        if(t.transientGuid) {
            auto* placed=transientObject(t.transientGuid);
            if(!placed||!t.g||placed->entry!=t.g->entry||placed->mapId!=t.g->mapId||placed->instanceId!=instanceId)continue;
            // SetLootState fires OnStateChanged even when the value repeats.
            // Loot state is not the replicated presentation GO_STATE.
            setTransientLootState(*placed,uint8_t(lootState));
            continue;
        }
        if(t.g&&!instanceId&&worldScriptObject(*t.g)) {
            // an open-world quest-giver object: GO_JUST_DEACTIVATED hides
            // it at its next update until its respawn delay passed.
            queueGoLootState(0,*t.g,lootState);
            if(lootState==3)despawnWorldObject(*t.g,1,0);
            continue;
        }
        if(!t.g||!t.g->instanceObject||!instanceObjectInScope(*t.g,instanceId)||(t.g->kind!=LocalGameObjectKind::Door&&t.g->kind!=LocalGameObjectKind::Button&&t.g->kind!=LocalGameObjectKind::Goober))continue;
        auto s=instanceObjectState(instanceId,*t.g);const bool activated=lootState==2;
        if(s.activated!=activated) {
            s.activated=activated;if(!activated)s.remainingMs=0;storeInstanceObject(s);
        }
        queueGoLootState(instanceId,*t.g,lootState); // 3.07 SetLootState
    }
}
/// 3.29 SMART_ACTION_RESPAWN_TARGET on an instance chest: GameObject::Respawn
/// of a looted one (spawned by default: its respawn time becomes now) - at its
/// next update it is ready again for the instance, as when its delay ends.
void smartObjectRespawn(uint32_t instanceId,const std::vector<SmartUnit>& targets) {
    for(const auto& t:targets) {
        if(!t.g||!t.g->instanceObject||!instanceId||(t.g->kind!=LocalGameObjectKind::Chest&&t.g->kind!=LocalGameObjectKind::Resource))continue;
        auto s=instanceObjectState(instanceId,*t.g);
        if(!s.activated)continue;
        s.activated=false;s.remainingMs=0;storeInstanceObject(s);
        queueGoLootState(instanceId,*t.g,3);queueGoLootState(instanceId,*t.g,1);
    }
}
// ------------------------------------------------------------- 3.08 open-world objects
/// An open-world quest-giver object from the catalog (qobjects.pack), which
/// may run an object script of its own.
// and an open-world quest goober (GameObject::Use's AI()->GossipHello first: SmartGameObjectAI GOSSIP_HELLO).
static bool worldScriptObject(const LocalGameObject& o){return o.catalogObject&&!o.instanceObject&&(o.kind==LocalGameObjectKind::QuestGiver||o.kind==LocalGameObjectKind::Goober);}
/// P15 GameObject::ActivateToQuest of a GAMEOBJECT_TYPE_QUESTGIVER: GO_FLAG_INTERACT_COND is lifted for a character whose quest
/// dialog status with it is above DIALOG_STATUS_UNAVAILABLE (GetQuestDialogStatus: a quest it may take there, or one in its log
/// the object ends) - the client then shows GO_DYNFLAG_LO_ACTIVATE, and Player::GetGameObjectIfCanInteractWith checks no flags.
/// The Mysterious Deadmines / Wailing Caverns Chests and the Spectral Chalice (gameobject_template_addon flags 4).
bool questgiverActivated(uint32_t entry,const LocalRealmPlayer& p) const {
    for(const auto& q:content->questsForObject(entry)) {
        if(q.turnInObject==entry&&std::any_of(p.quests.begin(),p.quests.end(),[&](const auto& x){
            return x.id==q.id&&(x.status==LocalQuestStatus::Active||x.status==LocalQuestStatus::Complete);}))return true;
        if(q.giverObject==entry&&!localQuestAcceptanceError(p,q))return true;
    }
    return false;
}
bool questgiverAvailable(const LocalGameObject& o,const LocalRealmPlayer& p) const {
    // an open-world object's own script may have set its flags (SET/ADD/REMOVE_GO_FLAG on itself).
    const auto world=worldObjectFlags.find(o.id);
    const auto flags=o.instanceObject?instanceObjectState(p.instanceId,o).flags:world!=worldObjectFlags.end()?world->second:o.flags;
    if(flags&(kLocalGoFlagLocked|kLocalGoFlagNotSelectable))return false;
    return !(flags&kLocalGoFlagInteractCond)||questgiverActivated(o.entry,p); // P15 ActivateToQuest
}
/// GameObject::DespawnOrUnsummon(delay, forceRespawnTime) of such an object,
/// or its GO_JUST_DEACTIVATED: after the delay it leaves the world until its
/// respawn delay (the forced one, else the spawn's spawntimesecs) passed -
/// the reference saves that time (SaveRespawnTime) and loads the object again
/// with its grid; here it returns when the time is up. Not saved.
struct WorldObjectDespawn { uint32_t id=0, delayMs=0, respawnMs=0; };
std::vector<WorldObjectDespawn> pendingWorldDespawns;
std::map<uint32_t,uint32_t> worldObjectDespawns; // object id -> ms until it returns
uint64_t worldObjectsRevision=0;
bool worldObjectDespawned(uint32_t id) const { return worldObjectDespawns.count(id)!=0; }
void despawnWorldObject(const LocalGameObject& o,uint32_t delayMs,uint32_t forceRespawnSeconds) {
    const uint32_t respawnMs=forceRespawnSeconds?uint32_t(std::min<uint64_t>(uint64_t(forceRespawnSeconds)*1000u,86400000u)):o.respawnMs;
    delayMs=std::max<uint32_t>(1,delayMs);
    // an earlier, shorter delay stands (m_despawnDelay)
    for(auto& d:pendingWorldDespawns)if(d.id==o.id){if(delayMs<d.delayMs){d.delayMs=delayMs;d.respawnMs=respawnMs;}return;}
    if(pendingWorldDespawns.size()<256&&!worldObjectDespawned(o.id))pendingWorldDespawns.push_back({o.id,delayMs,respawnMs});
}
// P14 R5 F8 GameObject::DespawnOrUnsummon of an instance spawn (Brann Bronzebeard 33579's Ulduar Protective Bubble 194484 at guid 50363):
// after the delay the object leaves its instance until the (forced or spawn) respawn time is up. GERATEN: "leaves" is the object's
// script phase moved to a bit no character holds (the 4.1793 phase channel the clients already read); it is memory only (the saved
// instance states leave such a row out) and returns with a fresh script when the time is up.
static constexpr uint32_t kLocalInstanceObjectHiddenPhase=0x80000000u;
struct InstanceObjectDespawn { uint32_t instanceId=0, id=0, delayMs=0, respawnMs=0; };
std::vector<InstanceObjectDespawn> pendingInstanceDespawns;
std::map<std::pair<uint32_t,uint32_t>,uint32_t> instanceObjectDespawns; // (instance, object id) -> ms until it returns
void despawnInstanceObject(uint32_t instanceId,const LocalGameObject& o,uint32_t delayMs,uint32_t forceRespawnSeconds) {
    if(!instanceId||!o.instanceObject)return;
    const uint32_t respawnMs=forceRespawnSeconds?uint32_t(std::min<uint64_t>(uint64_t(forceRespawnSeconds)*1000u,86400000u)):o.respawnMs;
    delayMs=std::max<uint32_t>(1,delayMs);
    for(auto& d:pendingInstanceDespawns)if(d.instanceId==instanceId&&d.id==o.id){if(delayMs<d.delayMs){d.delayMs=delayMs;d.respawnMs=respawnMs;}return;}
    if(pendingInstanceDespawns.size()<256&&!instanceObjectDespawns.count({instanceId,o.id}))pendingInstanceDespawns.push_back({instanceId,o.id,delayMs,respawnMs});
}
bool instanceObjectsDespawnTick(uint32_t elapsedMs) {
    if(!elapsedMs||(pendingInstanceDespawns.empty()&&instanceObjectDespawns.empty())||!content)return false;
    bool changed=false;
    const auto setHidden=[&](uint32_t instanceId,uint32_t id,bool hidden){
        const auto* o=content->gameObject(id);if(!o)return;
        auto st=instanceObjectState(instanceId,*o);st.phaseMask=hidden?kLocalInstanceObjectHiddenPhase:0u;storeInstanceObject(st);
    };
    for(auto it=instanceObjectDespawns.begin();it!=instanceObjectDespawns.end();) {
        if(it->second>elapsedMs){it->second-=elapsedMs;++it;continue;}
        setHidden(it->first.first,it->first.second,false);goSmarts.erase({it->first.first,uint64_t(it->first.second)});
        LOG_INFO("[LOCAL_GO_SMART] respawn instance object=",it->first.second," instance=",it->first.first);
        it=instanceObjectDespawns.erase(it);changed=true;
    }
    for(auto it=pendingInstanceDespawns.begin();it!=pendingInstanceDespawns.end();) {
        if(it->delayMs>elapsedMs){it->delayMs-=elapsedMs;++it;continue;}
        setHidden(it->instanceId,it->id,true);goSmarts.erase({it->instanceId,uint64_t(it->id)});
        if(it->respawnMs)instanceObjectDespawns[{it->instanceId,it->id}]=it->respawnMs;
        LOG_INFO("[LOCAL_GO_SMART] despawn instance object=",it->id," instance=",it->instanceId," respawnMs=",it->respawnMs);
        it=pendingInstanceDespawns.erase(it);changed=true;
    }
    return changed;
}
static bool localObjectTypePlaced(uint32_t type) {
    return type==kLocalObjectTypeButton||type==kLocalObjectTypeQuestGiver||type==kLocalObjectTypeGeneric||type==kLocalObjectTypeTrap||type==kLocalObjectTypeSpellFocus||type==kLocalObjectTypeText||type==kLocalObjectTypeGoober||
        type==kLocalObjectTypeChest||type==kLocalObjectTypeDuelArbiter||type==kLocalObjectTypeSpellcaster||type==kLocalObjectTypeDoor||type==kLocalObjectTypeChair; // 4.1111, 4.1145, P15 (a carried SPELLCASTER: the generator admits only those)
}
LocalTransientObject* transientObject(uint64_t guid){for(auto& o:transientObjects)if(o.guid==guid)return &o;return nullptr;}
const LocalTransientObject* transientObject(uint64_t guid) const {for(const auto& o:transientObjects)if(o.guid==guid)return &o;return nullptr;}
/// WorldObject::SummonGameObject / GameObject::Create for a creature's summon:
/// the template must be one the catalog carries and the runtime places; a
/// linked trap (GetLinkedGameObjectEntry) arrives at the same place with the
/// same lifetime. `despawnMs` 0 keeps the object with its owner (a wild one
/// for as long as players are near). Returns null when nothing was placed.
/// 3.08: who places an object - a creature, or an object's script (no unit:
/// WorldObject::SummonGameObject on a GameObject, SetSpawnedByDefault(false)).
struct ObjectSummoner { uint64_t guid=0; uint32_t entry=0, mapId=0, instanceId=0; uint8_t level=0; uint32_t phaseMask=0; /* P14 */ };
LocalTransientObject* summonObject(LocalRealmNpc& summoner,uint32_t entry,float x,float y,float z,float o,uint32_t despawnMs,bool owned,uint8_t slot,uint32_t spellId,
                                   const std::vector<LocalRealmPlayer*>& players,uint64_t linkedTo=0,unsigned depth=0) {
    return placeObject({summoner.guid,summoner.entry,summoner.mapId,summoner.instanceId,summoner.level,summoner.requiredPhaseMask},entry,x,y,z,o,despawnMs,owned,slot,spellId,players,linkedTo,depth);
}
LocalTransientObject* placeObject(const ObjectSummoner& summoner,uint32_t entry,float x,float y,float z,float o,uint32_t despawnMs,bool owned,uint8_t slot,uint32_t spellId,
                                  const std::vector<LocalRealmPlayer*>& players,uint64_t linkedTo=0,unsigned depth=0) {
    owned=owned&&summoner.guid!=0;
    const auto* t=objectTemplate(entry);
    // P15 a model-less spell focus too (placed unseen: the presentation skips displayId 0, as for a trap).
    if(!t||!localObjectTypePlaced(t->type)||(t->type!=kLocalObjectTypeTrap&&t->type!=kLocalObjectTypeSpellFocus&&!t->displayId)){LOG_WARNING("[LOCAL_OBJECT] refused entry=",entry," by=",summoner.guid," reason=template");return nullptr;}
    if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(z)||!std::isfinite(o))return nullptr;
    if(transientObjects.size()+wsgReservedObjectViews()+arathiBasinReservedObjectViews()+eyeOfTheStormReservedObjectViews()+alteracValleyReservedObjectViews()+arenaReservedObjectViews()+strandReservedObjectViews()+conquestReservedObjectViews()>=kLocalMaxTransientObjects){LOG_WARNING("[LOCAL_OBJECT] refused entry=",entry," by=",summoner.guid," reason=capacity");return nullptr;}
    // Unit::AddGameObject for a slot object: the previous object of the slot leaves (RemoveGameObject).
    if(slot&&owned)despawnObjects([&](const LocalTransientObject& obj){return obj.owner==summoner.guid&&obj.slot==slot;},players);
    LocalTransientObject obj;
    obj.flags=t->flags;
    // instance_sunken_temple::OnGameObjectCreate removes only the idol's
    // NOT_SELECTABLE flag when the persisted Atal'alarion encounter is DONE.
    if(summoner.mapId==109u&&entry==148838u&&
       instanceDataValue(summoner.instanceId,109u,0u)==kLocalBossDone)
        obj.flags&=~kLocalGoFlagNotSelectable;
    nextTransientObjectSerial=(nextTransientObjectSerial+1)&0x3fffffffu;if(!nextTransientObjectSerial)nextTransientObjectSerial=1;
    obj.guid=localTransientObjectGuid(nextTransientObjectSerial);
    obj.entry=entry;obj.displayId=t->displayId;obj.mapId=summoner.mapId;obj.instanceId=summoner.instanceId;obj.type=t->type;
    obj.x=x;obj.y=y;obj.z=z;obj.orientation=o;obj.scale=t->size;
    obj.remainingMs=despawnMs;obj.timed=despawnMs!=0;obj.owner=owned?summoner.guid:0;obj.summoner=summoner.guid;obj.summonerEntry=summoner.entry;obj.summonerLevel=summoner.level;
    obj.slot=slot;obj.linkedTo=linkedTo;obj.spellId=spellId;obj.phaseMask=summoner.phaseMask; // P14
    // P15 a SPELLCASTER whose use casts a carried spell at its user (kLocalPortalObjects: the Pile of Candy's CREATE_ITEM), its
    // data1 charges and data2 party-only rule (GameObject::Use, SPELLCASTER).
    if(t->type==kLocalObjectTypeSpellcaster)if(const auto* caster=localPortalObject(entry);caster&&caster->type==kLocalObjectTypeSpellcaster) {
        obj.casterSpellId=caster->spell;obj.casterCharges=caster->charges;obj.casterPartyOnly=caster->partyOnly!=0;
    }
    if(t->type==kLocalObjectTypeTrap) {
        // GameObject::Update GO_NOT_READY / GO_READY for a trap: the arming
        // delay (a bomb 10 s, an owned trap its start delay), the activation
        // radius (half the diameter; a diameter of 0 with a cooldown of 3 is
        // a 3 yd battleground trigger, any other never activates by itself).
        const int32_t diameter=t->data[2],spell=t->data[3],trapType=t->data[4],cooldown=t->data[5],startDelay=t->data[7];
        obj.trapType=uint8_t(std::clamp(trapType,0,2));
        obj.trapSpellId=spell>0?uint32_t(spell):0u;
        obj.trapRadius=diameter>0?float(diameter)*0.5f:(cooldown==3&&!obj.timed?3.f:0.f);
        obj.trapCooldownMs=uint32_t(cooldown>0?cooldown:4)*1000u;
        obj.trapReadyInMs=obj.trapType==2?10000u:(owned&&startDelay>0?uint32_t(startDelay)*1000u:0u);
        if(!obj.trapSpellId||(obj.trapType!=2&&obj.trapRadius<=0))obj.trapSpent=true; // nothing to fire, or never activated
    }
    transientObjects.push_back(obj);++transientObjectsRevision;
    LOG_INFO("[LOCAL_OBJECT] summon entry=",entry," guid=",obj.guid," by=",summoner.guid," at=",x,",",y,",",z," despawnMs=",despawnMs," owned=",owned," slot=",unsigned(slot)," type=",t->type);
    const uint64_t guid=obj.guid;
    if(const uint32_t linked=localObjectLinkedTrap(*t);linked&&depth<1)placeObject(summoner,linked,x,y,z,o,despawnMs,owned,0,spellId,players,guid,depth+1);
    return transientObject(guid);
}
template<class Pred> void despawnObjects(Pred pred,const std::vector<LocalRealmPlayer*>& players) {
    (void)players;
    std::vector<uint64_t> gone;
    for(const auto& o:transientObjects)if(pred(o))gone.push_back(o.guid);
    if(gone.empty())return;
    // GO_JUST_DEACTIVATED: a linked trap leaves with its object.
    for(size_t i=0;i<gone.size();++i)for(const auto& o:transientObjects)if(o.linkedTo==gone[i]&&std::find(gone.begin(),gone.end(),o.guid)==gone.end())gone.push_back(o.guid);
    for(const auto guid:gone)LOG_INFO("[LOCAL_OBJECT] despawn guid=",guid);
    std::erase_if(transientObjects,[&](const LocalTransientObject& o){return std::find(gone.begin(),gone.end(),o.guid)!=gone.end();});
    ++transientObjectsRevision;
}
/// SMART_ACTION_SUMMON_GO's despawnTime is in seconds (SummonGameObject ->
/// GameObject::SetRespawnTime); 3.08 corrects 2.41, which read milliseconds.
static uint32_t smartObjectDespawnMs(uint32_t seconds){return uint32_t(std::min<uint64_t>(uint64_t(seconds)*1000u,UINT32_MAX));}
/// SMART_ACTION_SUMMON_GO: the object at each unit target's position plus the
/// row offset (targetSummon: the target summons at the creature's place), or
/// at the row position; the creature owns it (GO_SUMMON_TIMED_OR_CORPSE_DESPAWN).
void smartSummonObject(LocalRealmNpc& n,const LocalNpcSpellProfile& r,const std::vector<SmartUnit>& targets,const std::vector<LocalRealmPlayer*>& players) {
    const uint32_t despawnMs=smartObjectDespawnMs(r.a2);
    for(const auto& t:targets) {
        float x,y,z,o;
        if(t.p){x=t.p->x;y=t.p->y;z=t.p->z;o=t.p->orientation;}
        else if(t.m){x=t.m->x;y=t.m->y;z=t.m->z;o=t.m->orientation;}
        else if(t.g&&!r.a3){x=t.g->x;y=t.g->y;z=t.g->z;o=t.g->orientation;} // 4.1220 an object target: at its position
        else continue;
        if(!r.a3)summonObject(n,r.a1,x+r.x,y+r.y,z+r.z,o+r.o,despawnMs,true,0,0,players);
        else {
            // The target summons at the base object's position: a creature
            // target owns it; a player target's object is a wild one here.
            if(t.m)summonObject(*t.m,r.a1,n.x,n.y,n.z,n.orientation,despawnMs,true,0,0,players);
            else summonObject(n,r.a1,n.x,n.y,n.z,n.orientation,despawnMs,false,0,0,players);
        }
    }
    if(r.target==kLocalSmartTargetPosition)summonObject(n,r.a1,r.x,r.y,r.z,r.o,despawnMs,true,0,0,players);
}
/// 2.47: SMART_ACTION_GO_SET_GO_STATE on a SMART_TARGET_CLOSEST_GAMEOBJECT
/// hit (smartTargets). Raw GOState (GameObject::SetGoState: ACTIVE 0, READY
/// 1, ACTIVE_ALTERNATIVE 2) collapses onto the project's own Door
/// open/closed bit exactly as SetGoState's own
/// EnableCollision(state==GO_STATE_READY||IsTransport()) groups them - READY
/// is the only closed/collidable state, ACTIVE and ACTIVE_ALTERNATIVE both
/// mean open. Only a Door-kind object has that bit; the compile-time gate
/// already restricts the target entry to a real GAMEOBJECT_TYPE_DOOR, but
/// this project's own world data assigns LocalGameObjectKind separately per
/// placed spawn, so the kind is still checked here rather than assumed.
/// No auto-reclose timer: unlike the player Use path (UseGameObject's
/// respawnMs-based next.remainingMs), a SmartAI-driven change is permanent
/// until another row changes it again, matching real AzerothCore (SetGoState
/// carries no timer of its own) and the real data itself (paired aggro and
/// death/reset rows set it back explicitly instead of relying on a timeout).
void smartSetGoState(uint32_t rawState,const std::vector<SmartUnit>& targets,uint32_t instanceId=0) {
    for(const auto& t:targets) {
        if(t.transientGuid) {
            auto* placed=transientObject(t.transientGuid);
            if(rawState>2||!placed||!t.g||placed->entry!=t.g->entry||placed->instanceId!=instanceId||placed->mapId!=t.g->mapId)continue;
            if(placed->goState!=rawState){placed->goState=uint8_t(rawState);++transientObjectsRevision;}
            continue;
        }
        // GameObject::SetGoState on an instance door, button, or scripted
        // goober: READY (1) closes, ACTIVE / ACTIVE_ALTERNATIVE open; the
        // loot state stays.
        if(t.g&&t.g->instanceObject) {
            if(!instanceObjectInScope(*t.g,instanceId)||(t.g->kind!=LocalGameObjectKind::Door&&t.g->kind!=LocalGameObjectKind::Button&&t.g->kind!=LocalGameObjectKind::Goober))continue;
            auto s=instanceObjectState(instanceId,*t.g);const bool open=rawState!=1;
            if(s.open!=open){s.open=open;storeInstanceObject(s);}
            continue;
        }
        if(!t.g||t.g->kind!=LocalGameObjectKind::Door)continue;
        auto* state=objectState(t.g->id);
        if(!state||state->status==kLocalGameObjectDormant)continue;
        const uint8_t next=rawState==1?kLocalGameObjectReady:kLocalGameObjectOpen;
        if(state->status==next)continue;
        state->status=next;state->remainingMs=0;bumpObject(*state);
    }
}
/// Spell::EffectSummonObjectWild / EffectSummonObject at impact: the object
/// at the destination (else close to the caster) for the spell's duration; a
/// slot object belongs to the caster, a wild one to nobody.
void npcSpellSummonObject(LocalRealmNpc& n,const LocalSpellDefinition& d,uint64_t primaryGuid,const std::vector<LocalRealmPlayer*>& players) {
    if(!d.npcSummonObjectEntry)return;
    float x,y,z,o;
    // at TARGET_DEST_NEARBY_ENTRY the generator admits the object only beside a cast condition asking for the same
    // creatures as near (CONDITION_NEAR_CREATURE, Spell::CheckCast - a triggered cast too): a search that finds none is
    // that failed condition, and nothing is placed (They Must Burn Bomb Drop 36325).
    // P14 F7 or with no such condition (Summon Darkclaw Guano 43307): Spell::SelectImplicitNearbyTargets fails the cast the same way.
    if(d.npcSummonObjectDest==kLocalNpcDestNearbyEntry&&!npcNearbyEntryDest(n,d,x,y,z,o))return;
    npcDestPosition(n,d.npcSummonObjectDest,d.npcSummonObjectRadius,player(primaryGuid,players),npc(primaryGuid),x,y,z,o,&d);
    // Spell::EffectTransmitted adds a duel flag to the caster's objects (Unit::AddGameObject).
    const auto* t=objectTemplate(d.npcSummonObjectEntry);
    const bool owned=d.npcSummonObjectSlot!=0||(t&&t->type==kLocalObjectTypeDuelArbiter);
    summonObject(n,d.npcSummonObjectEntry,x,y,z,n.orientation,d.npcSummonObjectLifetimeMs?d.npcSummonObjectLifetimeMs:d.durationMs,owned,d.npcSummonObjectSlot,d.id,players); // 3.12: the object's own lifetime
    // F3 the further TRANS_DOOR effects of the spell: each its own object at the same destination (npcExtraObjectEntry).
    for(uint8_t e=0;e<d.npcExtraObjectCount;++e)
        summonObject(n,d.npcExtraObjectEntry[e],x,y,z,n.orientation,d.npcSummonObjectLifetimeMs?d.npcSummonObjectLifetimeMs:d.durationMs,false,0,d.id,players);
}
/// GameObject::Update for a trap that found its target: the trap's spell
/// fired by its owner from the object's place - at the unit for a single
/// target shape, at the enemies within the spell's radius of the object for an
/// area; the cooldown (template or 4 s), then GO_JUST_DEACTIVATED for a trap
/// of type 1 and a bomb.
void objectTrapFire(LocalTransientObject& obj,LocalRealmNpc& caster,LocalRealmPlayer* target,const std::vector<LocalRealmPlayer*>& players) {
    const auto* d=content->spell(obj.trapSpellId);
    if(!npcSpellUsable(d)) {
        obj.trapReadyInMs=obj.trapCooldownMs;obj.trapSpent=obj.trapType!=0;
        setTransientLootState(obj,obj.trapSpent?3:1);return;
    }
    // P15 a trap whose spell only summons (Razelikh's Tear): GameObject::CastSpell from the object - the creatures at the trap.
    if(d->npcSummonEntry&&!d->damage&&!d->periodicDamage&&!d->npcPlayerControl) {
        uint32_t total=std::max<uint8_t>(1,d->npcSummonCount);
        if(d->npcSummonCountMax>total)total+=meleeRoll(d->npcSummonCountMax-total);
        for(uint32_t k=0;k<total;++k)
            if(!npcSummonAt(obj.mapId,obj.instanceId,obj.guid,d->npcSummonEntry,obj.x,obj.y,obj.z,obj.orientation,kLocalSummonManual,d->durationMs,d->id,players))break;
        LOG_INFO("[LOCAL_OBJECT] trap summon guid=",obj.guid," entry=",obj.entry," spell=",d->id," creature=",d->npcSummonEntry);
        obj.trapReadyInMs=obj.trapCooldownMs;obj.trapSpent=obj.trapType!=0;
        setTransientLootState(obj,obj.trapSpent?3:1);return;
    }
    std::vector<LocalRealmPlayer*> recipients;
    // An owned trap hits the owner's enemies; an environmental one (no
    // owner: GameObject::CastSpell's hostile trigger) hits any player.
    const auto valid=[&](LocalRealmPlayer* p){return p&&!p->dead&&p->health&&p->mapId==obj.mapId&&p->instanceId==obj.instanceId&&!p->flight.active&&(d->npcUtility||!obj.owner||npcCanAttack(*p,caster));};
    if(d->npcTargetShape==0){if(valid(target))recipients.push_back(target);}
    else {
        const float radius=d->npcAreaRadius+kLocalDefaultCombatReach;
        for(auto* p:players)if(valid(p)&&distance2(p->x,p->y,p->z,obj.x,obj.y,obj.z)<=radius*radius&&
            (d->sourceIgnoreLineOfSight||collision.isInLineOfSight(obj.mapId,obj.x,obj.y,obj.z+1,p->x,p->y,p->z+1,false)))recipients.push_back(p);
    }
    LOG_INFO("[LOCAL_OBJECT] trap guid=",obj.guid," entry=",obj.entry," spell=",d->id," caster=",caster.guid," recipients=",recipients.size());
    for(auto* p:recipients) {
        const bool missed=d->sourceDamageClass==1&&npcSpellMisses(caster,*p,*d);
        emitCombatEvent(localNpcSpellPhase(caster,*d,LocalCombatEventKind::SpellCast,p->guid),players);
        npcSpellEffectsOn(caster,*d,*p,players,false,missed,0,1.f);
        emitCombatEvent(localNpcSpellPhase(caster,*d,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
    }
    obj.trapReadyInMs=obj.trapCooldownMs;
    // A trap of type 1 and a bomb leave after the cast (GO_JUST_DEACTIVATED).
    obj.trapSpent=obj.trapType!=0;
    setTransientLootState(obj,obj.trapSpent?3:1);
}
/// 4.25 Spell::EffectSummonObject for a hunter trap: the caster's object of the
/// slot leaves first (Unit::m_ObjectSlot, the recast case), then the trap stands
/// at TARGET_DEST_CASTER_FRONT - the effect radius ahead of the character, its
/// own place when that line is blocked (this realm has no
/// GetFirstCollisionPosition) - for the spell's duration, armed after the
/// template's start delay (GameObject::Update GO_NOT_READY with an owner).
/// 4.86 Freezing Arrow: at its destination - the explicit unit's place (else the
/// caster's), for the triggered summon's duration.
bool placeHunterTrap(LocalRealmPlayer& p,const LocalSpellDefinition& d,const std::vector<LocalRealmPlayer*>& players,const LocalRealmNpc* at=nullptr) {
    const auto* trap=localHunterTrapObject(d.trapObjectEntry);
    const uint32_t durationMs=d.trapDurationMs?d.trapDurationMs:d.durationMs;
    if(!trap||!d.trapSlot||!durationMs)return false;
    despawnObjects([&](const LocalTransientObject& o){return o.ownerPlayer==p.guid&&o.slot==d.trapSlot;},players);
    if(transientObjects.size()+wsgReservedObjectViews()>=kLocalMaxTransientObjects){LOG_WARNING("[LOCAL_TRAP] refused player=",p.guid," spell=",d.id," reason=capacity");return false;}
    float x=p.x+d.trapPlaceDistance*std::cos(p.orientation),y=p.y+d.trapPlaceDistance*std::sin(p.orientation);float z=p.z;
    if(!std::isfinite(x)||!std::isfinite(y)||!localLineOfSightReady(&collision,p.mapId,p.x,p.y,p.z,x,y,z,0.f)){x=p.x;y=p.y;}
    if(at&&at->mapId==p.mapId&&at->instanceId==p.instanceId){x=at->x;y=at->y;z=at->z;}
    LocalTransientObject obj;
    nextTransientObjectSerial=(nextTransientObjectSerial+1)&0x3fffffffu;if(!nextTransientObjectSerial)nextTransientObjectSerial=1;
    obj.guid=localTransientObjectGuid(nextTransientObjectSerial);
    const auto* t=objectTemplate(trap->entry);
    obj.entry=trap->entry;obj.displayId=t&&t->displayId?t->displayId:trap->displayId;obj.mapId=p.mapId;obj.instanceId=p.instanceId;obj.type=kLocalObjectTypeTrap;
    obj.x=x;obj.y=y;obj.z=z;obj.orientation=p.orientation;obj.scale=t?t->size:1.f;
    obj.remainingMs=durationMs;obj.timed=true;obj.ownerPlayer=p.guid;obj.summonerLevel=uint8_t(std::min<uint32_t>(p.level,255));
    obj.slot=d.trapSlot;obj.spellId=d.id;
    obj.trapType=1;obj.trapSpellId=trap->spell;obj.trapRadius=kLocalHunterTrapRadius;obj.trapCooldownMs=4000;obj.trapReadyInMs=kLocalHunterTrapStartDelayMs;
    transientObjects.push_back(obj);++transientObjectsRevision;
    LOG_INFO("[LOCAL_TRAP] place player=",p.guid," spell=",d.id," entry=",obj.entry," guid=",obj.guid," at=",x,",",y,",",z," slot=",unsigned(obj.slot)," durationMs=",durationMs);
    return true;
}
/// 4.45 Spell::EffectTransmitted of a mage's portal: the SPELLCASTER template at
/// the caster's front at the effect radius (the caster's own place when that
/// line is blocked), its owner the caster (SetOwnerGUID) but not one of the
/// caster's objects (no AddGameObject: it stays when she leaves), gone after
/// the spell's duration (SetRespawnTime) or its charges.
bool placePortal(LocalRealmPlayer& p,const LocalSpellDefinition& d,const std::vector<LocalRealmPlayer*>& players) {
    (void)players;
    const auto* portal=localPortalObject(d.portalObjectEntry);
    if(!portal||!d.durationMs)return false;
    if(transientObjects.size()+wsgReservedObjectViews()>=kLocalMaxTransientObjects){LOG_WARNING("[LOCAL_PORTAL] refused player=",p.guid," spell=",d.id," reason=capacity");return false;}
    float x=p.x+d.portalPlaceDistance*std::cos(p.orientation),y=p.y+d.portalPlaceDistance*std::sin(p.orientation);const float z=p.z;
    if(!std::isfinite(x)||!std::isfinite(y)||!localLineOfSightReady(&collision,p.mapId,p.x,p.y,p.z,x,y,z,0.f)){x=p.x;y=p.y;}
    LocalTransientObject obj;
    nextTransientObjectSerial=(nextTransientObjectSerial+1)&0x3fffffffu;if(!nextTransientObjectSerial)nextTransientObjectSerial=1;
    obj.guid=localTransientObjectGuid(nextTransientObjectSerial);
    const auto* t=objectTemplate(portal->entry);
    obj.entry=portal->entry;obj.displayId=t&&t->displayId?t->displayId:portal->displayId;obj.mapId=p.mapId;obj.instanceId=p.instanceId;
    obj.type=portal->type;obj.x=x;obj.y=y;obj.z=z;obj.orientation=p.orientation;obj.scale=t?t->size:portal->size>0.f?portal->size:1.f;
    obj.remainingMs=d.durationMs;obj.timed=true;obj.ownerPlayer=p.guid;obj.summonerLevel=uint8_t(std::min<uint32_t>(p.level,255));obj.spellId=d.id;
    obj.casterSpellId=portal->spell;obj.casterCharges=portal->charges;obj.casterPartyOnly=portal->partyOnly!=0;
    transientObjects.push_back(obj);++transientObjectsRevision;
    LOG_INFO("[LOCAL_PORTAL] place player=",p.guid," spell=",d.id," entry=",obj.entry," guid=",obj.guid," at=",x,",",y,",",z," durationMs=",d.durationMs);
    return true;
}
/// 4.869 Spell::EffectTransmitted of a fishing cast: the FISHINGNODE (35591) at the water point, the caster's channel
/// object; its lifetime the spell's duration less 3, 7 or 13 s plus FISHING_BOBBER_READY_TIME (never above the duration),
/// the last FISHING_BOBBER_READY_TIME of it GO_READY (the bite).
bool placeFishingBobber(LocalRealmPlayer& p,uint32_t spellId,uint32_t durationMs,float x,float y,float z) {
    if(transientObjects.size()+wsgReservedObjectViews()>=kLocalMaxTransientObjects)return false;
    despawnObjects([&](const LocalTransientObject& o){return o.ownerPlayer==p.guid&&o.type==kLocalObjectTypeFishingNode;},{});
    const uint32_t lastSec=std::array<uint32_t,3>{3,7,13}[meleeRoll(2)];
    LocalTransientObject obj;
    nextTransientObjectSerial=(nextTransientObjectSerial+1)&0x3fffffffu;if(!nextTransientObjectSerial)nextTransientObjectSerial=1;
    obj.guid=localTransientObjectGuid(nextTransientObjectSerial);
    const auto* t=objectTemplate(kLocalFishingBobberEntry);
    obj.entry=kLocalFishingBobberEntry;obj.displayId=t&&t->displayId?t->displayId:kLocalFishingBobberDisplay;obj.mapId=p.mapId;obj.instanceId=p.instanceId;
    obj.type=kLocalObjectTypeFishingNode;obj.x=x;obj.y=y;obj.z=z;obj.orientation=p.orientation;obj.scale=t?t->size:1.f;
    obj.remainingMs=std::min(durationMs,durationMs-lastSec*1000u+kLocalFishingBobberReadyMs);obj.timed=true;obj.ownerPlayer=p.guid;
    obj.summonerLevel=uint8_t(std::min<uint32_t>(p.level,255));obj.spellId=spellId;
    obj.ritualAnchorX=p.x;obj.ritualAnchorY=p.y;obj.ritualAnchorZ=p.z;
    transientObjects.push_back(obj);++transientObjectsRevision;
    LOG_INFO("[LOCAL_FISHING] cast player=",p.guid," spell=",spellId," guid=",obj.guid," at=",x,",",y,",",z," ms=",obj.remainingMs);
    return true;
}
/// 4.170 Spell::EffectTransmitted of a SUMMONING_RITUAL: the portal before the
/// caster, its owner the caster and her the first unique user (AddUniqueUse);
/// her channel holds it for the spell's duration.
bool placeRitual(LocalRealmPlayer& p,const LocalSpellDefinition& d) {
    const auto* ritual=localRitualObject(d.ritualObjectEntry);
    if(!ritual||!d.durationMs)return false;
    if(transientObjects.size()+wsgReservedObjectViews()>=kLocalMaxTransientObjects){LOG_WARNING("[LOCAL_RITUAL] refused player=",p.guid," spell=",d.id," reason=capacity");return false;}
    float x=p.x+d.ritualPlaceDistance*std::cos(p.orientation),y=p.y+d.ritualPlaceDistance*std::sin(p.orientation);const float z=p.z;
    if(!std::isfinite(x)||!std::isfinite(y)||!localLineOfSightReady(&collision,p.mapId,p.x,p.y,p.z,x,y,z,0.f)){x=p.x;y=p.y;}
    despawnObjects([&](const LocalTransientObject& o){return o.ownerPlayer==p.guid&&o.type==kLocalObjectTypeSummoningRitual;},{});
    LocalTransientObject obj;
    nextTransientObjectSerial=(nextTransientObjectSerial+1)&0x3fffffffu;if(!nextTransientObjectSerial)nextTransientObjectSerial=1;
    obj.guid=localTransientObjectGuid(nextTransientObjectSerial);
    obj.entry=ritual->entry;obj.displayId=ritual->displayId;obj.mapId=p.mapId;obj.instanceId=p.instanceId;
    obj.type=kLocalObjectTypeSummoningRitual;obj.x=x;obj.y=y;obj.z=z;obj.orientation=p.orientation;obj.scale=ritual->size>0.f?ritual->size:1.f;
    obj.remainingMs=d.durationMs;obj.timed=true;obj.ownerPlayer=p.guid;obj.summonerLevel=uint8_t(std::min<uint32_t>(p.level,255));obj.spellId=d.id;
    obj.ritualUsers[0]=p.guid;obj.ritualAnchorX=p.x;obj.ritualAnchorY=p.y;obj.ritualAnchorZ=p.z;
    transientObjects.push_back(obj);++transientObjectsRevision;
    LOG_INFO("[LOCAL_RITUAL] place player=",p.guid," spell=",d.id," entry=",obj.entry," guid=",obj.guid," durationMs=",d.durationMs);
    return true;
}
/// GameObject::Use of a SUMMONING_RITUAL owned by a player: not the owner
/// herself, one of her raid when castersGrouped, the owner still channeling;
/// a new unique user until data0 are in, then the ritual waits five seconds.
std::string useRitual(LocalRealmPlayer& p,LocalTransientObject& o,const std::vector<LocalRealmPlayer*>& players) {
    const auto* ritual=localRitualObject(o.entry);
    auto* owner=player(o.ownerPlayer,players);
    if(!ritual||!owner||owner->dead)return "Object is unavailable";
    if(p.guid==owner->guid)return "You are already part of the ritual";
    if(ritual->grouped){const auto party=partyOf(owner->guid);if(!party||partyOf(p.guid)!=party)return "You must be in the caster's party or raid";}
    size_t count=0;
    for(const auto guid:o.ritualUsers)if(guid){if(guid==p.guid)return "You are already part of the ritual";++count;}
    if(count>=ritual->participants||o.ritualReadyMs)return "The ritual is complete";
    for(auto& slot:o.ritualUsers)if(!slot){slot=p.guid;break;}
    ++count;++transientObjectsRevision;
    LOG_INFO("[LOCAL_RITUAL] join player=",p.guid," object=",o.guid," users=",count,"/",ritual->participants);
    if(count>=ritual->participants)o.ritualReadyMs=5000;
    return {};
}
/// GameObject::Update of a full ritual: five seconds after the last user the
/// owner's channel finishes and she casts data1 - the table's TRANS_DOOR at
/// TARGET_DEST_CASTER (her own place); the portal goes (not persistent).
void ritualsTick(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    std::vector<std::pair<uint64_t,const LocalRitualObject*>> ready;
    for(auto& o:transientObjects) {
        if(o.type!=kLocalObjectTypeSummoningRitual||!o.ritualReadyMs)continue;
        if(o.ritualReadyMs>elapsedMs){o.ritualReadyMs-=elapsedMs;continue;}
        o.ritualReadyMs=0;o.timed=true;o.remainingMs=0;
        if(const auto* r=localRitualObject(o.entry))ready.push_back({o.ownerPlayer,r});
    }
    for(const auto& [ownerGuid,ritual]:ready) {
        auto* owner=player(ownerGuid,players);
        const auto* table=content->spell(ritual->tableSpell);
        const auto* tableCast=content->spell(ritual->ritualSpell);
        const bool stone=!ritual->tableSpell; // 4.368 Ritual of Summoning: 61993's MEETINGSTONE Summoning Portal
        const auto* parent=[&]()->const LocalSpellDefinition*{
            if(owner)for(const auto id:owner->knownSpells)if(const auto* s=content->spell(id);s&&s->ritualObjectEntry==ritual->entry)return s;
            return nullptr;}();
        if(!owner||owner->dead||(!table&&!stone)||!parent||transientObjects.size()+wsgReservedObjectViews()>=kLocalMaxTransientObjects)continue;
        (void)tableCast;
        LocalTransientObject obj;
        nextTransientObjectSerial=(nextTransientObjectSerial+1)&0x3fffffffu;if(!nextTransientObjectSerial)nextTransientObjectSerial=1;
        obj.guid=localTransientObjectGuid(nextTransientObjectSerial);
        obj.entry=ritual->table;obj.displayId=ritual->tableDisplay;obj.mapId=owner->mapId;obj.instanceId=owner->instanceId;
        // TARGET_DEST_CASTER (the Refreshment Table), 4.171 TARGET_DEST_CASTER_FRONT at the radius (the Soulwell).
        float tx=owner->x+ritual->tableDistance*std::cos(owner->orientation),ty=owner->y+ritual->tableDistance*std::sin(owner->orientation);
        if(!std::isfinite(tx)||!std::isfinite(ty)||!localLineOfSightReady(&collision,owner->mapId,owner->x,owner->y,owner->z,tx,ty,owner->z,0.f)){tx=owner->x;ty=owner->y;}
        obj.type=stone?kLocalObjectTypeMeetingStone:kLocalObjectTypeSpellcaster;obj.x=tx;obj.y=ty;obj.z=owner->z;obj.orientation=owner->orientation;
        obj.scale=ritual->tableSize>0.f?ritual->tableSize:1.f;
        obj.remainingMs=parent->ritualTableDurationMs;obj.timed=true;obj.ownerPlayer=owner->guid;obj.summonerLevel=uint8_t(std::min<uint32_t>(owner->level,255));
        obj.spellId=ritual->ritualSpell;obj.casterSpellId=ritual->tableSpell;obj.casterCharges=ritual->charges;obj.casterPartyOnly=ritual->partyOnly!=0;
        transientObjects.push_back(obj);++transientObjectsRevision;
        LOG_INFO("[LOCAL_RITUAL] complete player=",owner->guid," table=",obj.guid," entry=",obj.entry," charges=",obj.casterCharges);
    }
}
/// 4.368 GameObject::Use of a MEETINGSTONE (the Summoning Portal of Ritual of
/// Summoning): the user's selected player of the same raid, both at least the
/// stone's minimum level, is offered Meeting Stone Summon (23598 -> 59782,
/// SPELL_EFFECT_SUMMON_PLAYER: Player::SetSummonPoint at the user, SMSG_SUMMON_REQUEST
/// that declines itself after MAX_PLAYER_SUMMON_DELAY, two minutes).
struct SummonOffer { uint64_t target=0,summoner=0; uint32_t mapId=0,instanceId=0,remainingMs=0; float x=0,y=0,z=0,o=0; };
std::vector<SummonOffer> summonOffers;
std::string useMeetingStone(LocalRealmPlayer& p,const LocalTransientObject& o,uint64_t selection,const std::vector<LocalRealmPlayer*>& players) {
    auto* target=selection?player(selection,players):nullptr;
    if(!target||target==&p)return "Select the party member to summon";
    const auto party=partyOf(p.guid);
    if(!party||partyOf(target->guid)!=party)return "Your target must be in your party or raid";
    if(target->dead||target->ghost)return "Your target is dead";
    std::erase_if(summonOffers,[&](const SummonOffer& s){return s.target==target->guid;});
    summonOffers.push_back({target->guid,p.guid,p.mapId,p.instanceId,120000,p.x,p.y,p.z,p.orientation});
    LOG_INFO("[LOCAL_SUMMON] offer stone=",o.guid," user=",p.guid," target=",target->guid," map=",p.mapId);
    return {};
}
void summonOffersTick(uint32_t elapsedMs) {
    for(auto& s:summonOffers)s.remainingMs-=std::min(s.remainingMs,elapsedMs);
    std::erase_if(summonOffers,[](const SummonOffer& s){return !s.remainingMs;});
}
/// 4.105 Demonic Circle: Summon's SUMMON_OBJECT_SLOT1 at TARGET_DEST_CASTER:
/// the warlock's previous circle goes (Unit::m_ObjectSlot), the new one lies
/// at her feet as long as the aura lasts.
bool placeDemonicCircle(LocalRealmPlayer& p,const LocalSpellDefinition& d,const std::vector<LocalRealmPlayer*>& players) {
    if(!d.demonicCircleObject||!d.durationMs)return false;
    despawnObjects([&](const LocalTransientObject& o){return o.ownerPlayer==p.guid&&o.spellId==d.id;},players);
    if(transientObjects.size()+wsgReservedObjectViews()>=kLocalMaxTransientObjects){LOG_WARNING("[LOCAL_CIRCLE] refused player=",p.guid," reason=capacity");return false;}
    LocalTransientObject obj;
    nextTransientObjectSerial=(nextTransientObjectSerial+1)&0x3fffffffu;if(!nextTransientObjectSerial)nextTransientObjectSerial=1;
    obj.guid=localTransientObjectGuid(nextTransientObjectSerial);
    const auto* t=objectTemplate(d.demonicCircleObject);
    obj.entry=d.demonicCircleObject;obj.displayId=t?t->displayId:0;obj.mapId=p.mapId;obj.instanceId=p.instanceId;
    obj.type=t?t->type:5u;obj.x=p.x;obj.y=p.y;obj.z=p.z;obj.orientation=p.orientation;obj.scale=t?t->size:1.f;
    obj.remainingMs=d.durationMs;obj.timed=true;obj.ownerPlayer=p.guid;obj.slot=1;
    obj.summonerLevel=uint8_t(std::min<uint32_t>(p.level,255));obj.spellId=d.id;
    transientObjects.push_back(obj);++transientObjectsRevision;
    LOG_INFO("[LOCAL_CIRCLE] place player=",p.guid," guid=",obj.guid," at=",p.x,",",p.y,",",p.z);
    return true;
}
/// 4.105 the warlock's circle of `summonSpell` while its summon aura lasts.
const LocalTransientObject* demonicCircleOf(const LocalRealmPlayer& p,uint32_t summonSpell) const {
    if(p.dead||std::none_of(p.statAuras.begin(),p.statAuras.end(),[&](const LocalStatAura& a){
        return a.spellId==summonSpell&&a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId;}))return nullptr;
    for(const auto& o:transientObjects)
        if(o.ownerPlayer==p.guid&&o.spellId==summonSpell&&o.mapId==p.mapId&&o.instanceId==p.instanceId)return &o;
    return nullptr;
}
/// 4.806 Entrapment (spell_proc -19184: Frost Trap Aura flags[0] 0x10 and Snake Trap Effect flags[1] 0x2000 at FINISH,
/// triggered casts may proc): 19185 / 64803 / 64804 - MOD_ROOT (mechanic 7) for 2/3/4 s on every enemy within 10 yd
/// of the trap (TARGET_SRC_CASTER, UNIT_SRC_AREA_ENEMY).
void entrapment(const LocalRealmPlayer& owner,const LocalTransientObject& o,const LocalGameplay& gameplay) {
    if(owner.classId!=3||!validLocalTalents(owner))return;
    const LocalSpellDefinition* s=nullptr;
    for(auto [tid,rank]:owner.talents)if(const auto* t=localTalentSpell(*content,tid,rank);t&&t->passive&&t->unsupportedReason.empty()&&
        t->passiveEntrapmentSpell&&localTalentPrerequisitesReady(owner,*content,*t)){s=t;break;}
    if(!s)return;
    for(auto& n:npcs) {
        if(n.dead||!n.health||n.transportEntry||n.mapId!=o.mapId||n.instanceId!=o.instanceId||!gameplay.canAttack(owner,n))continue;
        const auto* definition=content->npc(n.entry);
        const float reach=localCreatureCombatReach(definition);
        if(std::sqrt(distance2(o.x,o.y,o.z,n.x,n.y,n.z))-reach>10.f)continue;
        if(!localLineOfSightReady(&collision,o.mapId,o.x,o.y,o.z,n.x,n.y,n.z,reach))continue;
        if(definition&&((definition->immuneMechanicsMask>>7)&1u))continue;
        std::erase_if(n.controls,[&](const LocalNpcControl& c){return c.spellId==s->passiveEntrapmentSpell;});
        if(n.controls.size()<kLocalMaxNpcControls)
            n.controls.push_back({s->passiveEntrapmentSpell,s->passiveEntrapmentMs,owner.guid,owner.positionRevision,uint8_t(LocalNpcControlKind::Root)});
    }
}
/// 4.25 GameObject::Update's GO_READY search for a hunter trap (an owner, data6
/// not -1): NearestAttackableNoTotemUnitInObjectRangeCheck - the nearest living
/// creature the owner may attack, no non-combat pet, within the radius and the
/// creature's reach of the object (IsWithinDistInMap: an object has no reach of
/// its own) and in its line of sight. GO_ACTIVATED then casts the trap's
/// spell through a trigger with the owner as the original caster
/// (GameObject::CastSpell) at that creature, and the type 1 trap leaves
/// (GO_JUST_DEACTIVATED). Death does not remove an in-world original owner:
/// the living GO trigger casts with that owner's GUID/statistics.
void hunterTrapTick(LocalTransientObject& o,const std::vector<LocalRealmPlayer*>& players,const LocalGameplay& gameplay) {
    auto* owner=player(o.ownerPlayer,players);
    if(!owner)return;
    LocalRealmNpc* found=o.lootState==2?npc(o.lootStateUnit):nullptr;float best=0;
    if(o.lootState==1)for(auto& n:npcs) {
        if(n.dead||!n.health||n.transportEntry||n.mapId!=o.mapId||n.instanceId!=o.instanceId)continue;
        if(localNpcCreatureType(n.entry)==12||!gameplay.canAttack(*owner,n))continue; // CREATURE_TYPE_NON_COMBAT_PET
        const auto* definition=content->npc(n.entry);
        const float reach=localCreatureCombatReach(definition);
        const float d=std::sqrt(distance2(o.x,o.y,o.z,n.x,n.y,n.z))-reach;
        if(!std::isfinite(d)||d>o.trapRadius)continue;
        if(!localLineOfSightReady(&collision,o.mapId,o.x,o.y,o.z,n.x,n.y,n.z,reach))continue;
        if(!found||d<best){found=&n;best=d;}
    }
    if(!found||found->mapId!=o.mapId||found->instanceId!=o.instanceId)return;
    if(o.lootState==1){setTransientLootState(o,2,found->guid);return;}
    if(o.lootState!=2)return;
    o.trapSpent=true;setTransientLootState(o,3);
    const auto* spell=content->spell(o.trapSpellId);
    if(!spell||!spell->unsupportedReason.empty()||!spell->triggeredOnly)return;
    LOG_INFO("[LOCAL_TRAP] fire player=",owner->guid," trap=",o.guid," spell=",spell->id," npc=",found->guid);
    // Snake Trap: the snakes at the trap, the creature their first victim.
    if(spell->snakeTrapDurationMs){summonSnakeTrap(*owner,*spell,o.x,o.y,o.z,found);entrapment(*owner,o,gameplay);return;} // 4.806
    // Frost Trap: its snare at the creature, then Frost Trap Aura at the trap.
    if(spell->trapZoneSpell) {
        if(const auto* snare=content->spell(spell->trapSnareSpell);snare&&snare->unsupportedReason.empty()) {
            const auto* definition=content->npc(found->entry);
            if(!definition||!localNpcImmuneToSpell(*definition,*found,*snare,false)){applyCharacterSnare(*owner,*found,*snare,snare->durationMs);lockAndLoad(*owner,true);} // 4.807
        }
        if(const auto* zone=content->spell(spell->trapZoneSpell);zone&&zone->unsupportedReason.empty()){castPlayerGround(*owner,*zone,o.x,o.y,o.z,players,gameplay);entrapment(*owner,o,gameplay);} // 4.806
        return;
    }
    if(spell->periodicDamage&&!spell->damage)castTriggeredPeriodicDamage(*owner,*found,*spell,players,false,TriggeredCasterOrigin::GameObject);
    else if(spell->controlProfile==1&&!spell->damage) {
        castTriggeredControl(*owner,*found,*spell,players,false,false,TriggeredCasterOrigin::GameObject); // 4.26 Freezing Trap
        // Lock and Load: a frost trap's activation, unless the creature is immune to the frost trap slow (snare).
        if(const auto* definition=content->npc(found->entry);(spell->schoolMask&16u)&&(!definition||!((definition->immuneMechanicsMask>>11)&1u)))lockAndLoad(*owner,true);
    }
    else if(spell->damage&&spell->areaKind==1) {
        // Explosive Trap: the damage around the trigger at the trap, then
        // Spell::EffectPersistentAreaAura's object at the destination - the
        // unit target's place (Spell::InitExplicitTargets), owned by the
        // original caster (the trigger is a WORLD_TRIGGER).
        const float tx=found->x,ty=found->y,tz=found->z;
        castTriggeredAreaDamage(*owner,*spell,o.x,o.y,o.z,players,gameplay);
        if(spell->groundAura)castPlayerGround(*owner,*spell,tx,ty,tz,players,gameplay);
    }
}
/// GameObject::Update of a trap a character's item placed (Spell::EffectTransmitted: SetOwnerGUID(caster)) whose
/// autoCloseTime is -1 - the environmental branch (AnyPlayerInObjectRangeCheck: the nearest living player within the radius, the
/// owner too) sets GO_ACTIVATED; GO_ACTIVATED's GameObject::CastSpell summons a trigger of the owner's faction at the trap and casts
/// the spell, then the cooldown (data5, else 4 s) and GO_READY again (type 0). The spell: the Spirit Candle's 65459 at each living
/// character friendly to the owner within its radius (plus the character's size) in sight of the trap, each the owner's aura.
/// A trap of another kind, or with its owner gone (no trigger faction), stays idle.
void transmittedTrapTick(LocalTransientObject& o,const std::vector<LocalRealmPlayer*>& players,const LocalGameplay& gameplay) {
    (void)gameplay;
    const auto* t=objectTemplate(o.entry);
    if(!t||t->data[6]!=-1)return;
    auto* owner=player(o.transmitter,players);
    if(o.lootState==1) {
        LocalRealmPlayer* found=nullptr;float best=0;
        for(auto* p:players) {
            if(!p||p->dead||!p->health||p->mapId!=o.mapId||p->instanceId!=o.instanceId||p->flight.active)continue;
            const float d2=distance2(p->x,p->y,p->z,o.x,o.y,o.z);
            if(d2>o.trapRadius*o.trapRadius)continue;
            if(!found||d2<best){found=p;best=d2;}
        }
        if(found)setTransientLootState(o,2,found->guid);
        return;
    }
    if(o.lootState!=2)return;
    const auto* d=content->spell(o.trapSpellId);
    if(owner&&d&&d->unsupportedReason.empty()&&d->itemTrapAllyRadius>0.f&&owner->mapId==o.mapId&&owner->instanceId==o.instanceId) {
        const float reach=d->itemTrapAllyRadius+kLocalDefaultCombatReach;unsigned hits=0;
        for(auto* p:players) {
            if(!p||p->dead||!p->health||p->mapId!=o.mapId||p->instanceId!=o.instanceId||(p!=owner&&!friendlyPlayer(*owner,*p)))continue;
            if(distance2(p->x,p->y,p->z,o.x,o.y,o.z)>reach*reach)continue;
            if(!collision.isInLineOfSight(o.mapId,o.x,o.y,o.z+1,p->x,p->y,p->z+1,false))continue;
            if(localApplyItemTriggeredAura(*p,*content,*d,owner->guid)){stats(*p,*content,false);++hits;}
        }
        LOG_INFO("[LOCAL_OBJECT] transmitted trap guid=",o.guid," entry=",o.entry," spell=",d->id," owner=",owner->guid," hits=",hits);
    }
    o.trapReadyInMs=o.trapCooldownMs;o.trapSpent=o.trapType!=0;
    setTransientLootState(o,o.trapSpent?3:1);
}
/// The objects' lifetimes and traps every tick (GameObject::Update): a timer
/// running out, an owner gone from the roster (its corpse removed, the
/// creature unsummoned or streamed out), a wild object nobody is near any
/// more; an armed trap looks for a player inside its radius - an owned one
/// for an enemy of its owner (the hunter trap rule), an environmental one for
/// anyone - and fires.
bool objectsTick(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players,const LocalGameplay& gameplay) {
    if(!summonOffers.empty())summonOffersTick(elapsedMs); // 4.368
    const bool holes=fishingHolesTick(elapsedMs,players); // 4.875
    if(transientObjects.empty())return holes;
    transientLootDeactivation(players);
    ritualsTick(elapsedMs,players); // 4.170
    constexpr float kObjectRetainRadius=250.f;
    despawnObjects([&](const LocalTransientObject& o){
        if(o.timed&&o.remainingMs<=elapsedMs) {
            // P20 LAN268 GameObject::Update of a FISHINGNODE whose GO_READY ran out unanswered: SMSG_FISH_ESCAPED to its caster.
            if(o.type==kLocalObjectTypeFishingNode&&o.lootState==2)if(const auto* caster=player(o.ownerPlayer,players))unitNotice(kLocalNoticeFishEscaped,*caster);
            return true;
        }
        if(o.owner){const auto* owner=npc(o.owner);if(!owner||owner->npcUnsummoned||owner->npcDespawned)return true;}
        // Unit::RemoveAllGameObjects as the character leaves the map (RemoveFromWorld).
        if(o.ownerPlayer&&o.type!=kLocalObjectTypeSpellcaster){const auto* owner=player(o.ownerPlayer,players);if(!owner||owner->mapId!=o.mapId||owner->instanceId!=o.instanceId)return true;}
        // spell_warl_demonic_circle_summon::HandleRemove: the circle leaves with its aura.
        if(o.ownerPlayer&&o.spellId)if(const auto* s=content->spell(o.spellId);s&&s->demonicCircleObject) {
            const auto* owner=player(o.ownerPlayer,players);
            if(!owner||!demonicCircleOf(*owner,o.spellId))return true;
        }
        // the owner's channel ends when she dies or moves (Spell::update's
        // movement check of a channel) - the ritual goes with it.
        if((o.type==kLocalObjectTypeSummoningRitual&&!o.ritualReadyMs)||o.type==kLocalObjectTypeFishingNode) { // 4.869 the fishing channel too
            const auto* owner=player(o.ownerPlayer,players);
            if(!owner||owner->dead||distance2(owner->x,owner->y,owner->z,o.ritualAnchorX,o.ritualAnchorY,o.ritualAnchorZ)>0.25f)return true;
        }
        // GameObject::AddUse: a SPELLCASTER with charges leaves once they are used.
        if(o.type==kLocalObjectTypeSpellcaster&&o.casterCharges&&o.casterUses>=o.casterCharges)return true;
        if(!o.owner&&!o.timed&&!o.linkedTo)return std::none_of(players.begin(),players.end(),[&](const auto* p){
            return p&&p->mapId==o.mapId&&p->instanceId==o.instanceId&&distance2(p->x,p->y,p->z,o.x,o.y,o.z)<=kObjectRetainRadius*kObjectRetainRadius;});
        return false;},players);
    for(auto& o:transientObjects) {
        // GameObject::Update's generic GO_NOT_READY branch assigns READY
        // directly: this initialization must not emit OnStateChanged.
        const bool initialized=o.lootState==0;
        if(initialized) {
            o.lootState=1;o.lootStateUnit=0;
            if(o.type==kLocalObjectTypeTrap) {
                o.trapSpent=false;
                const auto* definition=objectTemplate(o.entry);
                // Player traps can use the pinned built-in template when the
                // optional object catalog has no entry. Keep its arming delay.
                const auto delay=definition?definition->data[7]:
                    (o.ownerPlayer&&localHunterTrapObject(o.entry)?int32_t(kLocalHunterTrapStartDelayMs/1000u):0);
                o.trapReadyInMs=o.trapType==2?10000u:
                    ((o.owner||o.ownerPlayer)&&delay>0?uint32_t(delay)*1000u:0u);
            }
        }
        if(o.timed)o.remainingMs-=std::min(o.remainingMs,elapsedMs);
        // GameObject::Update of a FISHINGNODE: GO_READY (the bite, its custom animation) FISHING_BOBBER_READY_TIME before it goes.
        if(o.type==kLocalObjectTypeFishingNode&&o.lootState!=2&&o.remainingMs<=kLocalFishingBobberReadyMs){o.lootState=2;o.goState=0;++transientObjectsRevision;continue;}
        if(o.type!=kLocalObjectTypeTrap||o.trapSpent)continue;
        if(o.lootState==1) {
            if(!initialized)o.trapReadyInMs-=std::min(o.trapReadyInMs,elapsedMs);
            if(o.trapReadyInMs)continue;
            if(o.trapType==2){setTransientLootState(o,2);continue;}
            if(o.trapRadius<=0)continue;
        } else if(o.lootState!=2)continue;
        if(o.ownerPlayer){hunterTrapTick(o,players,gameplay);continue;} // 4.25
        if(o.transmitter){transmittedTrapTick(o,players,gameplay);continue;} // 
        // The caster: the living owner, else the linked object's living owner
        // (a goober's trap), else the living summoner of a wild object.
        // GameObject::CastSpell casts through a trigger creature otherwise
        // (an environmental trap, a dead owner): here a trigger of the
        // summoner's entry and level at the object's place.
        LocalRealmNpc* caster=npc(o.owner);
        if(!caster&&o.linkedTo)if(const auto* main=transientObject(o.linkedTo))caster=npc(main->owner?main->owner:main->summoner);
        if(!caster)caster=npc(o.summoner);
        if(caster&&(caster->npcUnsummoned||caster->dead||!caster->health||caster->npcDespawned))caster=nullptr;
        std::optional<LocalRealmNpc> trigger;
        if(!caster) {
            if(!content->npc(o.summonerEntry))continue;
            LocalNpcSpawn spawn;spawn.id=0;spawn.entry=o.summonerEntry;spawn.mapId=o.mapId;spawn.x=o.x;spawn.y=o.y;spawn.z=o.z;spawn.orientation=o.orientation;
            trigger=makeNpcAtEpoch(spawn,o.instanceId,0);trigger->guid=o.guid;trigger->level=o.summonerLevel?o.summonerLevel:trigger->level;trigger->hostile=true;
            caster=&*trigger;
        }
        if(o.trapType==2){objectTrapFire(o,*caster,nullptr,players);continue;}
        if(o.lootState==2) {
            auto* selected=player(o.lootStateUnit,players);
            if(selected&&selected->mapId==o.mapId&&selected->instanceId==o.instanceId)
                objectTrapFire(o,*caster,selected,players);
            continue;
        }
        LocalRealmPlayer* found=nullptr;float best=0;
        for(auto* p:players) {
            if(!p||p->dead||!p->health||p->mapId!=o.mapId||p->instanceId!=o.instanceId||p->flight.active)continue;
            const float d2=distance2(p->x,p->y,p->z,o.x,o.y,o.z);
            if(d2>o.trapRadius*o.trapRadius)continue;
            if(o.owner&&!npcCanAttack(*p,*caster))continue; // the hunter trap: an enemy of the owner
            if(!found||d2<best){found=p;best=d2;}
        }
        if(found)setTransientLootState(o,2,found->guid);
    }
    // Expired objects and fired traps leave at the end of the tick.
    despawnObjects([&](const LocalTransientObject& o){return o.timed&&!o.remainingMs;},players);
    return true;
}
/// What a viewer sees of the summoned objects (the LAN deck, the client).
std::vector<LocalTransientObjectView> transientObjectViews() const {
    std::vector<LocalTransientObjectView> out;out.reserve(transientObjects.size());
    for(const auto& o:transientObjects){LocalTransientObjectView v;v.guid=o.guid;v.entry=o.entry;v.mapId=o.mapId;v.instanceId=o.instanceId;v.x=o.x;v.y=o.y;v.z=o.z;v.orientation=o.orientation;v.flags=o.flags;v.goState=o.goState;out.push_back(v);}
    return out;
}
/// Resolve a live summoned questgiver for authoritative quest transactions.
/// Scripted quest callbacks use the full-GUID transient SmartAI path.
std::optional<LocalGameObject> transientQuestgiver(const LocalRealmPlayer& p,uint64_t guid) {
    const auto* summoned=transientObject(guid);
    if(!summoned||p.dead||!p.health||p.flight.active||summoned->mapId!=p.mapId||summoned->instanceId!=p.instanceId||
       (summoned->flags&(kLocalGoFlagLocked|kLocalGoFlagNotSelectable)))return std::nullopt;
    if((summoned->flags&kLocalGoFlagInteractCond)&&!questgiverActivated(summoned->entry,p))return std::nullopt; // P15 ActivateToQuest
    const auto* t=objectTemplate(summoned->entry);
    if(!t||t->type!=kLocalObjectTypeQuestGiver)return std::nullopt;
    LocalGameObject object;object.id=uint32_t(guid);object.entry=t->entry;object.displayId=t->displayId;
    object.name=t->name;object.kind=LocalGameObjectKind::QuestGiver;object.playerUsable=true;
    object.mapId=summoned->mapId;object.x=summoned->x;object.y=summoned->y;object.z=summoned->z;
    object.instanceObject=summoned->instanceId!=0;
    object.orientation=summoned->orientation;object.scale=t->size;object.flags=summoned->flags;
    object.gossipMenuId=t->data[1]>0?uint32_t(t->data[1]):0u;
    if(!localGameObjectUsable(object,p,*content)||
       !collision.isInLineOfSight(object.mapId,p.x,p.y,p.z+1,object.x,object.y,object.z+1,false))return std::nullopt;
    return object;
}
// ------------------------------------------------------------- summon groups
/// SMART_ACTION_SUMMON_CREATURE_GROUP: Map::SummonCreatureGroup - every
/// member of the creature entry's group at its own position (no summoner:
/// no JUST_SUMMONED / SUMMONED_UNIT rows), attackInvoker sending them at the
/// invoker; attackScriptOwner is nothing here (no creature attacks a creature).
void smartSummonCreatureGroup(LocalRealmNpc& n,const LocalNpcSpellProfile& r,uint64_t lastInvoker,const std::vector<LocalRealmPlayer*>& players) {
    const auto group=localNpcSummonGroup(n.entry,r.a1);
    auto* invoker=r.a2?player(lastInvoker,players):nullptr;
    for(const auto* m=group.first;m!=group.second;++m) {
        auto* summon=npcSummon(n,m->entry,m->x,m->y,m->z,m->o,uint8_t(std::min<uint32_t>(m->type,255)),m->timeMs,0,false,players,false);
        if(summon&&invoker&&!invoker->dead&&npcCanAttack(*invoker,*summon)){addThreat(*summon,invoker->guid,1);summon->targetGuid=invoker->guid;}
    }
}
// ------------------------------------------------------------- SmartAI conditions
static bool smartCompare(uint32_t value,uint32_t reference,uint32_t comparison){return gossipCompare(value,reference,comparison);}
/// Object::isType for a creature (TYPEMASK_OBJECT | TYPEMASK_UNIT) and a player (| TYPEMASK_PLAYER).
static constexpr uint32_t kLocalTypeMaskCreature=0x9,kLocalTypeMaskPlayer=0x19;
/// Condition::Meets for one condition on one object: a player, a creature
/// (the local subset), or nothing (false, the missing object).
bool smartConditionHolds(LocalRealmNpc& n,const LocalNpcSmartCondition& c,LocalRealmPlayer* invokerPlayer,LocalRealmNpc* invokerNpc,const std::vector<LocalRealmPlayer*>& players) {
    LocalRealmPlayer* p=nullptr;LocalRealmNpc* m=nullptr;
    const auto resolve=[&](uint8_t target,LocalRealmPlayer*& rp,LocalRealmNpc*& rm){
        rp=nullptr;rm=nullptr;
        switch(target){case 0:rp=invokerPlayer;rm=invokerNpc;break;case 1:rm=&n;break;case 2:rp=player(n.targetGuid,players);break;default:break;}
    };
    resolve(c.target,p,m);
    if(!p&&!m)return false; // the object is not present (Condition::Meets returns false before the negation)
    bool result=false;
    const auto nearCreature=[&](float x,float y,float z,uint32_t map,uint32_t instance){
        const float range=float(std::min<uint32_t>(c.v2,1000));const bool alive=c.v3==0;
        return std::any_of(npcs.begin(),npcs.end(),[&](const auto& o){return o.entry==c.v1&&o.mapId==map&&o.instanceId==instance&&o.dead!=alive&&!o.npcUnsummoned&&distance2(o.x,o.y,o.z,x,y,z)<=range*range;});};
    const auto nearObject=[&](float x,float y,float z,uint32_t map,uint32_t instance){
        const float range=float(std::min<uint32_t>(c.v2,1000));
        for(const auto& o:content->gameObjects)if(o.entry==c.v1&&o.mapId==map&&!instance&&distance2(o.x,o.y,o.z,x,y,z)<=range*range) {
                if(!c.v3)return true;
            const auto* state=objectState(o.id);const bool ready=!state||state->status==kLocalGameObjectReady;
            return (ready&&c.v3==1)||(!ready&&c.v3==2);
        }
        for(const auto& o:transientObjects)if(o.entry==c.v1&&o.mapId==map&&o.instanceId==instance&&distance2(o.x,o.y,o.z,x,y,z)<=range*range)return c.v3!=2;
        return false;};
    const auto distanceTo=[&](float x,float y,float z){
        LocalRealmPlayer* op=nullptr;LocalRealmNpc* om=nullptr;resolve(uint8_t(c.v1),op,om);
        if(!op&&!om)return false;
        const float d=std::sqrt(op?distance2(op->x,op->y,op->z,x,y,z):distance2(om->x,om->y,om->z,x,y,z));
        return smartCompare(uint32_t(d),c.v2,c.v3);};
    if(p) {
        switch(c.type) {
            // a character whose client reports nothing here (a remote guest's own report missing): the map data at its spot.
            case 4:{uint32_t zone=p->zoneId;if(const auto at=playerAreas.find(p->guid);at!=playerAreas.end())zone=at->second.first;
                else if(!zone)if(const auto az=areaZoneAt(p->mapId,p->x,p->y,p->z))zone=az->zone;
                result=zone==c.v1;break;}
            case 23:{const auto at=playerAreas.find(p->guid);
                if(at!=playerAreas.end()){result=at->second.second==c.v1;break;} // 4.1310 CONDITION_AREAID
                const auto az=areaZoneAt(p->mapId,p->x,p->y,p->z);result=az&&az->area==c.v1;break;}
            case 29:result=nearCreature(p->x,p->y,p->z,p->mapId,p->instanceId);break;
            case 30:result=nearObject(p->x,p->y,p->z,p->mapId,p->instanceId);break;
            case 31:result=c.v1==4&&!c.v2&&c.v3<=1;break;
            case 32:result=(c.v1&kLocalTypeMaskPlayer)!=0;break;
            case 35:result=distanceTo(p->x,p->y,p->z);break;
            case 36:result=!p->dead&&p->health;break;
            case 37:result=smartCompare(p->health,c.v1,c.v2);break;
            case 38:result=smartCompare(p->maxHealth?uint32_t(uint64_t(p->health)*100/p->maxHealth):0u,c.v1,c.v2);break;
            case 48:{const auto* progress=localQuestProgress(*p,c.v1);
                result=progress&&progress->status!=LocalQuestStatus::Rewarded&&c.v2<progress->progress.size()&&progress->progress[c.v2]==c.v3;break;}
            case 106:result=p->attackTarget||combatActive(*p);break;
            // 2.45: HAS_AURA_TYPE, AuraType 78 (SPELL_AURA_MOUNTED) on the
            // invoker - the only value real data asks of a player. mountSpellId
            // is the local authority's own record of the player's active mount
            // (0 once dismounted), so no new state is needed to answer it.
            case 102:result=c.v1==78&&p->mountSpellId!=0;break;
            // P14 CONDITION_RELATION_TO of the invoker toward the owner (ConditionValue1 1), RELATION_IN_PARTY (1) /
            // IN_RAID_OR_PARTY (2): Unit::IsInPartyWith / IsInRaidWith on GetCharmerOrOwnerOrSelf - a companion's owner is the
            // character itself or of its group (Player::IsInSameGroupWith / IsInSameRaidWith); a free creature only with
            // CREATURE_TYPE_FLAG_TREAT_AS_RAID_UNIT (the generator's ConditionValue3 1, raid relation only). Mojo 24480.
            case 33:{const LocalRealmPlayer* owner=n.npcCompanion?player(n.npcSummoner,players):nullptr;
                if(c.v1!=1)result=false;
                else if(owner)result=owner==p||(c.v2==1?samePlayerParty(*p,*owner):samePlayerRaid(*p,*owner));
                else result=!n.npcCompanion&&c.v2==2&&c.v3==1;break;}
            // CONDITION_INSTANCE_INFO, INSTANCE_INFO_BOSS_STATE (value3 2) only.
            case 13:result=p->instanceId&&(c.v3==2?bossState(p->instanceId,c.v1)==c.v2:
                c.v3==0&&localInstanceDataType(p->mapId,c.v1)&&instanceDataValue(p->instanceId,p->mapId,c.v1)==c.v2);break;
            default:{LocalGossipCondition g;g.type=c.type;g.value1=c.v1;g.value2=c.v2;g.value3=c.v3;g.negative=false;result=gossipConditionHolds(*p,n,g);break;}
        }
    } else {
        switch(c.type) {
            case 1:result=npcBuffPresent(*m,c.v1);break;
            case 12:result=std::find(activeWorldEvents.begin(),activeWorldEvents.end(),c.v1)!=activeWorldEvents.end();break;
            // 2.45: UNIT_STATE, value 16384 (UNIT_STATE_ATTACK_PLAYER) only -
            // the only value real data asks for that this runtime can answer:
            // the owner's current target resolves to a player, the same
            // player() lookup resolve() already uses for target 2.
            // and value 16 (UNIT_STATE_ROAMING): set while a RandomMovementGenerator, WaypointMovementGenerator (a
            // waypoint_data patrol or a SmartAI escort) or PointMovementGenerator runs (their DoInitialize; DoFinalize clears it).
            // A chase sits in the active slot above the idle generator, which is not finalized - the state stays.
            case 21:result=(c.v1==16384&&player(m->targetGuid,players)!=nullptr)||
                (c.v1==16&&(m->npcMotion==1||m->npcMotion==2||m->npcMotion==3||m->escortActive||
                            (m->npcMotion==0&&(m->npcDefaultMotion==1||(m->npcDefaultMotion==2&&!m->patrolDone)))));break;
            // 2.44: CREATURE_TYPE - Condition::Meets, creature_template.type == ConditionValue1.
            case 24:result=localNpcCreatureType(m->entry)==c.v1;break;
            // CONDITION_AREAID of a creature: Unit::GetAreaId - the area the nearest character within 50 yd reports
            // (the realm keeps no area map of its own); none near: not met.
            case 23:case 4:{ // 4.1311 CONDITION_ZONEID alike (the zone of that report)
                // Unit::GetAreaId / GetZoneId at the creature's own spot when the client's map data knows it.
                if(const auto az=areaZoneAt(m->mapId,m->x,m->y,m->z)){result=(c.type==23?az->area:az->zone)==c.v1;break;}
                const LocalRealmPlayer* best=nullptr;float bestD=50.f*50.f;
                for(const auto* o:players)if(o&&o->mapId==m->mapId&&o->instanceId==m->instanceId&&playerAreas.count(o->guid)) {
                    const float d=distance2(o->x,o->y,o->z,m->x,m->y,m->z);if(d<=bestD){bestD=d;best=o;}
                }
                result=best&&(c.type==23?playerAreas.at(best->guid).second:playerAreas.at(best->guid).first)==c.v1;break;}
            // Unit::GetPhaseMask now: the creature's live mask (its spawn's, then a SET_INGAME_PHASE_MASK's - Skyguard
            // Khatie's mask 3 for two minutes is the cooldown her greeting rows test), 1 when unset.
            case 26:result=((m->requiredPhaseMask?m->requiredPhaseMask:1u)&c.v1)!=0;break;
            // CONDITION_REACTION_TO of the owner toward the invoker character (ConditionValue1 0): GetFactionReactionTo's
            // reputation rank with the creature's faction (CanHaveReputation - the generator admits only such factions), no
            // higher than neutral while at war; ConditionValue2 holds the rank bits.
            case 34:{
                const LocalRealmPlayer* to=c.v1==0?invokerPlayer:nullptr;
                const auto* tmpl=to?definition(factions,npcFaction(*m)):nullptr;
                if(!tmpl||!localReputationFaction(factionReputationBases,tmpl->faction)){result=false;break;}
                int rank=localPlayerReputationRank(*to,tmpl->faction);
                if(localReputationFlags(*to,factionReputationBases,tmpl->faction)&kLocalFactionFlagAtWar)rank=std::min(rank,3);
                result=rank>=0&&rank<8&&((1u<<rank)&c.v2)!=0;break;}
            case 29:result=nearCreature(m->x,m->y,m->z,m->mapId,m->instanceId);break;
            case 30:result=nearObject(m->x,m->y,m->z,m->mapId,m->instanceId);break;
            case 31:
                if(c.v3==1&&(npcUnitFlags(*m)&(kLocalUnitFlagNonAttackable|kLocalUnitFlagNotSelectable))){result=false;break;}
                result=c.v1==3&&(!c.v2||m->entry==c.v2)&&(c.v3<=1||m->spawnId==c.v3);break;
            case 32:result=(c.v1&kLocalTypeMaskCreature)!=0;break;
            case 35:result=distanceTo(m->x,m->y,m->z);break;
            case 36:result=!m->dead;break;
            case 37:result=smartCompare(m->health,c.v1,c.v2);break;
            case 38:result=smartCompare(m->maxHealth?uint32_t(uint64_t(m->health)*100/m->maxHealth):0u,c.v1,c.v2);break;
            case 106:result=m->targetGuid!=0;break;
            // P14 CONDITION_RELATION_TO (above) of a creature invoker: two creatures no character controls by their faction
            // (Unit::IsInRaidWith's "npcs with the same faction are in party"); a companion owner is no creature's group.
            case 33:result=c.v1==1&&(m==&n||(!m->npcCompanion&&!n.npcCompanion&&npcFaction(*m)==npcFaction(n)));break;
            // 2.45: HAS_AURA_TYPE, AuraType 26 (MOD_ROOT) and 33 (MOD_DECREASE_
            // SPEED) on the owner itself - the only values real data asks of a
            // creature target. The engine has no separate root flag; a snare of
            // 99% or more already stands in for a full root elsewhere
            // (npcCrowdControlled), so root reuses that same convention here
            // rather than inventing a second one. Any active snare at all
            // counts as a speed decrease, root included - a maximal snare
            // satisfies both, same as a real root leaves a unit at ~0 speed.
            case 13:result=m->instanceId&&(c.v3==2?bossState(m->instanceId,c.v1)==c.v2:  // 2.98 boss state
                c.v3==0&&localInstanceDataType(m->mapId,c.v1)&&instanceDataValue(m->instanceId,m->mapId,c.v1)==c.v2);break; // 3.01 data
            case 102:{bool has=false;for(const auto& a:m->snares)if(a.remainingMs&&((c.v1==26&&a.percent>=99)||(c.v1==33&&a.percent>0))){has=true;break;}result=has;break;}
            case kLocalSmartConditionNever:default:result=false;break;
        }
    }
    return c.negative?!result:result;
}
/// ConditionMgr::IsObjectMeetToConditions for a SmartAI row: the conditions
/// of one else group must all hold, any else group holding satisfies the row;
/// a row without conditions holds. LINK rows carry none (never read).
bool smartConditionsHold(LocalRealmNpc& n,const LocalNpcSpellProfile& r,uint64_t invoker,const std::vector<LocalRealmPlayer*>& players) {
    const bool list=&r>=std::begin(kLocalNpcSmartLists)&&&r<std::end(kLocalNpcSmartLists);
    const auto range=localNpcSmartConditions(list?9:0,r.owner,r.row);
    if(range.first==range.second)return true;
    auto* invokerPlayer=player(invoker,players);
    auto* invokerNpc=invokerPlayer?nullptr:npc(invoker);
    std::array<uint8_t,256> seen{},failed{};
    for(const auto* c=range.first;c!=range.second;++c){seen[c->elseGroup]=1;if(!smartConditionHolds(n,*c,invokerPlayer,invokerNpc,players))failed[c->elseGroup]=1;}
    for(size_t g=0;g<seen.size();++g)if(seen[g]&&!failed[g])return true;
    return false;
}
