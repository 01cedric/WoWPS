// SmartGameObjectAI (SmartAI.cpp; SmartScript with `go` as the base
// object and `me` null) for the instance objects the catalog carries, and
// (3.08) the open world's quest-giver objects, inside the gameplay authority. The generator installs an object's script whole or
// not at all (local_go_smart_profiles_generated.inc, go_row_blocker); the
// rows share the creature rows' format.

static constexpr uint32_t kLocalSmartEventAreaTriggerOnTrigger=46, kLocalSmartEventGoStateChanged=70, kLocalSmartEventGoEventInform=71, kLocalSmartActionSendGoCustomAnim=93;
struct GoSmart {
    uint32_t instanceId=0, mapId=0;
    uint64_t objectId=0;
    int64_t owner=0;
    bool transient=false;
    uint8_t phase=0;
    LocalSmartRowMask doneMask{}; // 4.1726 128 bits; NOT_REPEATABLE rows that ran (SmartScriptHolder::runOnce)
    std::array<uint32_t,kLocalMaxNpcSpellProfilesPerEntry> timers{}; // per row: UPDATE timer / event cooldown
    struct Timed { uint32_t id=0,timerMs=0,repeatMinMs=0,repeatMaxMs=0; uint8_t chance=100; bool once=false; };
    std::vector<Timed> timed; // CREATE_TIMED_EVENT (mStoredEvents)
    uint32_t listId=0,listIndex=0,listTimer=0;
    std::vector<std::pair<uint32_t,uint32_t>> data; // SmartGameObjectAI::aiDataSet
    std::vector<std::pair<uint32_t,uint32_t>> counters; // SmartScript::mCounterList
    std::vector<std::pair<uint32_t,std::vector<uint64_t>>> storedTargets; // unit GUIDs kept by STORE_TARGET_LIST
    uint64_t invoker=0; // mLastInvoker
};
std::map<std::pair<uint32_t,uint64_t>,GoSmart> goSmarts; // (instance, static object id or transient GUID)
struct GoDialogueCheckpoint {
    std::map<std::pair<uint32_t,uint64_t>,GoSmart> scripts;
    std::vector<LocalTransientObject> objects;
    uint32_t nextSerial=0;
    uint64_t revision=0;
    std::vector<PendingGoState> pendingStates;
    std::vector<WorldObjectDespawn> pendingDespawns;
    std::map<uint32_t,uint32_t> despawns;
    std::vector<LocalGameObjectAnimation> animations;
    uint64_t worldRevision=0;
};

std::optional<LocalGameObject> goSmartObject(const GoSmart& s) const {
    if(s.transient) {
        const auto* placed=transientObject(s.objectId);if(!placed)return std::nullopt;
        LocalGameObject o;o.id=uint32_t(s.objectId);o.entry=placed->entry;o.displayId=placed->displayId;
        o.mapId=placed->mapId;o.x=placed->x;o.y=placed->y;o.z=placed->z;o.orientation=placed->orientation;o.scale=placed->scale;
        o.instanceObject=s.instanceId!=0;o.catalogObject=s.instanceId==0;
        return o;
    }
    if(const auto* o=content?content->gameObject(uint32_t(s.objectId)):nullptr)return *o;
    return std::nullopt;
}
bool goSmartInPhase(const GoSmart& s,uint32_t mask) const { return !mask||(s.phase&&((1u<<(s.phase-1))&mask)); }
/// 4.1672 SmartScript::FillScript for an object: a row with difficulty flags loads only in its instance's spawn mode
/// ((1 << (mode + 1)) & flags), as smartInDifficulty does for a creature (the Archivum Console's 10- and 25-man
/// quest rewards).
bool goSmartInDifficulty(const GoSmart& s,const LocalNpcSpellProfile& r) const {
    if(!(r.flags&0x1eu))return true;
    uint8_t mode=0;
    if(s.instanceId)for(const auto& i:instances)if(i.id==s.instanceId){mode=i.difficulty;break;}
    return (r.flags&(1u<<(mode+1u)))!=0;
}

/// SmartGameObjectAI::InitializeAI when the object enters the world (its
/// instance's region is loaded; 3.08: an open-world quest-giver object's
/// first quest event): the timers (InitTimer), JUST_CREATED, the data store
/// cleared, then RESPAWN.
GoSmart* goSmartFor(uint32_t instanceId,const LocalGameObject& o,const std::vector<LocalRealmPlayer*>& players,bool create) {
    const auto key=std::make_pair(instanceId,uint64_t(o.id));
    if(auto it=goSmarts.find(key);it!=goSmarts.end())return &it->second;
    // in the open world a catalog script object, or an open-world one of iobjects.pack (a world button).
    if(!create||(instanceId?!o.instanceObject:!(worldScriptObject(o)||(o.instanceObject&&o.worldObject))))return nullptr;
    const int64_t owner=localGoSmartOwner(o.entry,goSpawnGuid(o));
    if(!owner||goSmarts.size()>=4096)return nullptr;
    GoSmart s;s.instanceId=instanceId;s.objectId=o.id;s.mapId=o.mapId;s.owner=owner;
    const auto rows=localGoSmartRows(owner);size_t i=0;
    for(const auto* r=rows.first;r!=rows.second&&i<s.timers.size();++r,++i)
        if(r->event==kLocalSmartEventUpdate)s.timers[i]=smartRoll(r->p1,r->p2);
    auto& placed=goSmarts.emplace(key,std::move(s)).first->second;
    LOG_INFO("[LOCAL_GO_SMART] init object=",o.id," entry=",o.entry," owner=",owner," instance=",instanceId);
    goSmartFire(placed,o,kLocalSmartEventJustCreated,0,players);
    placed.data.clear();
    goSmartFire(placed,o,kLocalSmartEventRespawn,0,players);
    return &placed;
}
GoSmart* goSmartForTransient(const LocalTransientObject& placed,const std::vector<LocalRealmPlayer*>& players) {
    const auto key=std::make_pair(placed.instanceId,placed.guid);
    if(auto it=goSmarts.find(key);it!=goSmarts.end())return &it->second;
    if(goSmarts.size()>=4096)return nullptr;
    const int64_t owner=localGoSmartOwner(placed.entry,0);if(!owner)return nullptr;
    LocalGameObject o;o.id=uint32_t(placed.guid);o.entry=placed.entry;o.displayId=placed.displayId;
    o.mapId=placed.mapId;o.x=placed.x;o.y=placed.y;o.z=placed.z;o.orientation=placed.orientation;o.scale=placed.scale;
    o.instanceObject=placed.instanceId!=0;o.catalogObject=placed.instanceId==0;
    GoSmart s;s.instanceId=placed.instanceId;s.objectId=placed.guid;s.mapId=placed.mapId;s.owner=owner;s.transient=true;
    const auto rows=localGoSmartRows(owner);size_t i=0;
    for(const auto* r=rows.first;r!=rows.second&&i<s.timers.size();++r,++i)
        if(r->event==kLocalSmartEventUpdate)s.timers[i]=smartRoll(r->p1,r->p2);
    auto& state=goSmarts.emplace(key,std::move(s)).first->second;
    LOG_INFO("[LOCAL_GO_SMART] init transient object=",placed.guid," entry=",placed.entry," owner=",owner," instance=",placed.instanceId);
    goSmartFire(state,o,kLocalSmartEventJustCreated,0,players);
    state.data.clear();goSmartFire(state,o,kLocalSmartEventRespawn,0,players);
    return &state;
}
void goSmartLoad(const std::vector<LocalRealmPlayer*>& players) {
    if(!content)return;
    for(const auto* p:players) {
        if(!p||!p->instanceId||p->dead)continue;
        for(const auto* o:content->instanceObjectsNear(p->mapId,p->x,p->y,ActiveRadius))
            if(o&&localGoSmartOwner(o->entry,goSpawnGuid(*o)))goSmartFor(p->instanceId,*o,players,true);
    }
}
/// ConditionMgr for an object row: target 1 the object (its instance data,
/// the creatures near it), target 0 the invoking character.
bool goConditionsHold(const GoSmart& s,const LocalGameObject& o,const LocalNpcSpellProfile& r,uint64_t invoker,const std::vector<LocalRealmPlayer*>& players,bool list) {
    const auto range=localNpcSmartConditions(list?9:1,r.owner,r.row);
    if(range.first==range.second)return true;
    const auto* p=player(invoker,players);
    std::array<uint8_t,256> seen{},failed{};
    for(const auto* c=range.first;c!=range.second;++c) {
        seen[c->elseGroup]=1;
        bool present=true,result=false;
        const auto nearCreature=[&](float x,float y,float z){
            const float range2=float(std::min<uint32_t>(c->v2,1000));const bool alive=c->v3==0;
            return std::any_of(npcs.begin(),npcs.end(),[&](const auto& m){return m.entry==c->v1&&m.mapId==s.mapId&&m.instanceId==s.instanceId&&m.dead!=alive&&!m.npcUnsummoned&&distance2(m.x,m.y,m.z,x,y,z)<=range2*range2;});};
        if(c->target==1) {
            switch(c->type) {
                case 13:result=c->v3==2?bossState(s.instanceId,c->v1)==c->v2:
                    c->v3==0&&(localInstancePortDataType(s.mapId,c->v1)||(s.mapId==109u&&c->v1==10u))&&instanceDataValue(s.instanceId,s.mapId,c->v1)==c->v2;break;
                case 29:result=nearCreature(o.x,o.y,o.z);break;
                // CONDITION_PHASEMASK at the object: GetPhaseMask() & value1 - its script-set mask, else its spawn's.
                case 26:result=(objectEffectivePhaseMask(s.instanceId,o)&c->v1)!=0;break;
                // CONDITION_NEAR_GAMEOBJECT at the object: a placed object of the entry within the distance (the
                // entries it names are the scripts' own summons, Map::SummonGameObject's transient objects).
                case 30:{const float range2=float(std::min<uint32_t>(c->v2,1000));
                    result=std::any_of(transientObjects.begin(),transientObjects.end(),[&](const LocalTransientObject& t){
                        return t.entry==c->v1&&t.mapId==s.mapId&&t.instanceId==s.instanceId&&distance2(t.x,t.y,t.z,o.x,o.y,o.z)<=range2*range2;});break;}
                default:result=false;break;
            }
        } else if(!p)present=false;
        else switch(c->type) {
            case 13:result=c->v3==2?bossState(s.instanceId,c->v1)==c->v2:
                c->v3==0&&(localInstancePortDataType(s.mapId,c->v1)||(s.mapId==109u&&c->v1==10u))&&instanceDataValue(s.instanceId,s.mapId,c->v1)==c->v2;break;
            default:{LocalGossipCondition g;g.type=c->type;g.value1=c->v1;g.value2=c->v2;g.value3=c->v3;g.negative=false;result=gossipConditionHolds(*p,g);break;}
        }
        if(!present||(c->negative?result:!result))failed[c->elseGroup]=1;
    }
    for(size_t g=0;g<seen.size();++g)if(seen[g]&&!failed[g])return true;
    return false;
}
/// SmartScript::GetTargets with the object as base object.
std::vector<SmartUnit> goSmartTargets(const GoSmart& s,const LocalGameObject& o,const LocalNpcSpellProfile& r,uint64_t invoker,const std::vector<LocalRealmPlayer*>& players) {
    std::vector<SmartUnit> out;
    switch(r.target) {
        case kLocalSmartTargetSelf:out.push_back({nullptr,nullptr,&o,s.transient?s.objectId:0});break;
        case kLocalSmartTargetPlayerDistance: // 4.1396 the living characters within t1 yards of the object
            for(auto* p:players)if(p&&!p->dead&&p->health&&p->mapId==s.mapId&&p->instanceId==s.instanceId&&
                distance2(p->x,p->y,p->z,o.x,o.y,o.z)<=float(r.t1)*float(r.t1))out.push_back({p,nullptr});
            break;
        case kLocalSmartTargetInvoker:
            if(auto* p=player(invoker,players);p&&p->mapId==s.mapId&&p->instanceId==s.instanceId)out.push_back({p,nullptr});
            else if(auto* m=npc(invoker))out.push_back({nullptr,m});
            break;
        case kLocalSmartTargetInvokerParty:{
            // SMART_TARGET_INVOKER_PARTY: every online party member on
            // the invoking player's map/instance, or the player alone when
            // ungrouped. Pets are irrelevant to player-only quest credit.
            auto* invokerPlayer=player(invoker,players);if(!invokerPlayer)break;
            const auto group=partyOf(invokerPlayer->guid);
            if(!group){out.push_back({invokerPlayer,nullptr});break;}
            for(auto* member:players)if(member&&partyOf(member->guid)==group&&
                member->mapId==invokerPlayer->mapId&&member->instanceId==invokerPlayer->instanceId)out.push_back({member,nullptr});
            break;}
        case kLocalSmartTargetCreatureRange:case kLocalSmartTargetCreatureDistance:case kLocalSmartTargetClosestCreature:case kLocalSmartTargetCreatureGuid:{
            LocalRealmNpc* closest=nullptr;float closestD=0;
            const auto [minDist,maxDist,living]=smartTargetParams(r);
            for(auto& m:npcs) {
                if(m.mapId!=s.mapId||m.instanceId!=s.instanceId||m.npcDespawned)continue;
                if(r.target==kLocalSmartTargetCreatureGuid){if(m.spawnId!=r.t1||(r.t2&&m.entry!=r.t2))continue;out.push_back({nullptr,&m});break;}
                if(r.t1&&m.entry!=r.t1)continue;
                const float d=distance2(o.x,o.y,o.z,m.x,m.y,m.z);
                if(living==1&&m.dead)continue;if(living==2&&!m.dead)continue;
                if(r.target==kLocalSmartTargetClosestCreature){if(d<=maxDist*maxDist&&(!closest||d<closestD)){closest=&m;closestD=d;}continue;}
                if(d<minDist*minDist||d>maxDist*maxDist)continue;
                out.push_back({nullptr,&m});
            }
            if(closest)out.push_back({nullptr,closest});
            break;}
        case kLocalSmartTargetClosestGameObject:case kLocalSmartTargetGameObjectDistance:{
            const float maxDist=r.t2?float(r.t2):100.f;
            const LocalGameObject* closest=nullptr;float closestD=0;
            for(const auto* g:content->instanceObjectsNear(s.mapId,o.x,o.y,maxDist)) {
                if(r.t1&&g->entry!=r.t1)continue;
                const float d=distance2(o.x,o.y,o.z,g->x,g->y,g->z);
                if(d>maxDist*maxDist)continue;
                if(r.target==kLocalSmartTargetGameObjectDistance){out.push_back({nullptr,nullptr,g});continue;}
                // GetClosestGameObjectWithEntry: the object itself counts too.
                if(!closest||d<closestD){closest=g;closestD=d;}
            }
            if(closest)out.push_back({nullptr,nullptr,closest});
            break;}
        case kLocalSmartTargetStored:{
            // GetStoredTargetVector: the unit GUIDs STORE_TARGET_LIST kept under the id, resolved now.
            const auto it=std::find_if(s.storedTargets.begin(),s.storedTargets.end(),[&](const auto& stored){return stored.first==r.t1;});
            if(it!=s.storedTargets.end())for(const auto guid:it->second) {
                if(auto* p=player(guid,players))out.push_back({p,nullptr});
                else if(auto* m=npc(guid);m&&!m->npcDespawned)out.push_back({nullptr,m});
            }
            break;}
        case kLocalSmartTargetGameObjectGuid:
            if(const auto* g=content->gameObject(kLocalInstanceObjectIdBit|r.t1);g&&g->instanceObject&&g->mapId==s.mapId&&(!r.t2||g->entry==r.t2))out.push_back({nullptr,nullptr,g});
            break;
        default:break;
    }
    return out;
}
/// SmartGameObjectAI::SetData: the value kept (aiDataSet), then DATA_SET.
void goSmartSetData(GoSmart& s,const LocalGameObject& o,uint32_t id,uint32_t value,uint64_t invoker,const std::vector<LocalRealmPlayer*>& players) {
    auto it=std::find_if(s.data.begin(),s.data.end(),[&](const auto& d){return d.first==id;});
    if(it!=s.data.end())it->second=value;else if(s.data.size()<32)s.data.push_back({id,value});
    goSmartFire(s,o,kLocalSmartEventDataSet,invoker,players,id,value);
}
uint32_t goSmartCounter(const GoSmart& s,uint32_t id) {
    for(const auto& c:s.counters)if(c.first==id)return c.second;return 0;
}
void goSmartStoreCounter(GoSmart& s,const LocalGameObject& o,uint32_t id,uint32_t value,bool reset,bool subtract,
                         const std::vector<LocalRealmPlayer*>& players) {
    auto it=std::find_if(s.counters.begin(),s.counters.end(),[&](const auto& c){return c.first==id;});
    if(it!=s.counters.end()){if(!reset&&!subtract)it->second+=value;else if(subtract)it->second-=value;else it->second=value;}
    else if(s.counters.size()<32)s.counters.push_back({id,value});
    goSmartFire(s,o,kLocalSmartEventCounterSet,0,players,id);
}
/// SmartScript::ProcessAction with the object as base object.
void goSmartAction(GoSmart& s,const LocalGameObject& o,size_t index,const LocalNpcSpellProfile& r,uint64_t invoker,const std::vector<LocalRealmPlayer*>& players,
                   bool fromList,unsigned depth) {
    if(!fromList)s.doneMask.set(index);
    if(r.chance<100&&meleeRoll(99)>=r.chance)return;
    if(invoker)s.invoker=invoker;
    const uint64_t lastInvoker=s.invoker;
    const auto targets=goSmartTargets(s,o,r,lastInvoker,players);
    switch(r.action) {
        case kLocalSmartActionCreateTimedEvent:{
            if(s.timed.size()>=16)break;
            GoSmart::Timed ev;ev.id=r.a1;ev.timerMs=smartRoll(r.a2,r.a3);ev.repeatMinMs=r.a4;ev.repeatMaxMs=r.a5;
            ev.chance=uint8_t(r.a6?std::min<uint32_t>(r.a6,100):100);ev.once=!r.a4&&!r.a5;
            s.timed.push_back(ev);
            break;}
        case kLocalSmartActionSetGoFlag:smartObjectFlags(s.instanceId,0,r.a1,targets);break;
        case kLocalSmartActionAddGoFlag:smartObjectFlags(s.instanceId,1,r.a1,targets);break;
        case kLocalSmartActionRemoveGoFlag:smartObjectFlags(s.instanceId,2,r.a1,targets);break;
        case kLocalSmartActionGoSetGoState:smartSetGoState(r.a1,targets,s.instanceId);break;
        case kLocalSmartActionActivateGameObject:smartActivateObjects(s.instanceId,r.a1!=0,targets);break;
        case kLocalSmartActionResetGameObject:smartResetGameObjects(s.instanceId,targets);break;
        case kLocalSmartActionRespawnTarget: // 4.1389 a world spawn the script respawns (an inert guid finds nothing)
            // P15 SmartScriptMgr.h's RespawnTarget holds goRespawnTime alone: the seconds are action_param1 (a1) - the Wooden
            // Outhouse's Goodsteel Ledger 60 s, Area Trigger 3746's Mysterious Deadmines Chest 7200 s.
            if(r.target==kLocalSmartTargetGameObjectGuid&&r.t1)smartWorldObjectRespawn(s.mapId,s.instanceId,r.t1,r.a1,players);
            break;
        case kLocalSmartActionCallScriptReset:{
            // SmartScript::OnReset: every row but a DONT_RESET one re-armed (its timer, runOnce), then the RESET
            // rows; the last invoker and the counters are cleared.
            const auto rows=localGoSmartRows(s.owner);size_t i=0;
            for(const auto* row=rows.first;row!=rows.second&&i<s.timers.size();++row,++i) {
                if(row->dontReset())continue;
                s.timers[i]=row->event==kLocalSmartEventUpdate?smartRoll(row->p1,row->p2):0;
                s.doneMask.reset(i);
            }
            goSmartFire(s,o,kLocalSmartEventReset,0,players,0);
            s.invoker=0;s.counters.clear();
            break;}
        case kLocalSmartActionSetGoLootState:smartObjectLootState(s.instanceId,r.a1,targets);break;
        case kLocalSmartActionSetInstData:
            // InstanceScript of the object's map: SetBossState (type 1) or SetData.
            if(r.a3==1){setBossState(s.instanceId,r.a1,uint8_t(std::min<uint32_t>(r.a2,255)));break;}
            smartSetInstanceData(s.mapId,s.instanceId,r.a1,r.a2);
            break;
        case kLocalSmartActionSummonCreature:{
            // GetBaseObject()->SummonCreature at each target plus the row
            // offset, or at the row position; attackInvoker 2 (the invoker)
            // and 1 (the target) pick the summon's victim.
            const auto summon=[&](float x,float y,float z,float ori,LocalRealmPlayer* victim){
                auto* made=npcSummonAt(s.mapId,s.instanceId,0,r.a1,x,y,z,ori,uint8_t(r.a2),r.a3,0,players);
                if(!made)return;
                const uint64_t guid=made->guid;
                // TempSummon::InitSummon: IsSummonedBy(the object) - no unit invoker.
                smartFireEvents(*made,kLocalSmartEventJustSummoned,0,players);
                auto* placed=npc(guid);
                if(placed&&victim&&!victim->dead&&npcCanAttack(*victim,*placed)){addThreat(*placed,victim->guid,1);placed->targetGuid=victim->guid;}
            };
            auto* invokerPlayer=player(lastInvoker,players);
            for(const auto& t:targets) {
                if(t.g)summon(t.g->x+r.x,t.g->y+r.y,t.g->z+r.z,t.g->orientation+r.o,r.a4==2?invokerPlayer:nullptr);
                else if(t.p)summon(t.p->x+r.x,t.p->y+r.y,t.p->z+r.z,t.p->orientation+r.o,r.a4==2?invokerPlayer:r.a4?t.p:nullptr);
                else if(t.m)summon(t.m->x+r.x,t.m->y+r.y,t.m->z+r.z,t.m->orientation+r.o,r.a4==2?invokerPlayer:nullptr);
            }
            if(r.target==kLocalSmartTargetPosition)summon(r.x,r.y,r.z,r.o,r.a4==2?invokerPlayer:nullptr);
            break;}
        case kLocalSmartActionSetCounter:
            if(targets.empty()){goSmartStoreCounter(s,o,r.a1,r.a2,r.a3!=0,r.a4!=0,players);break;}
            for(const auto& t:targets) {
                if(s.transient&&t.g==&o) {
                    goSmartStoreCounter(s,o,r.a1,r.a2,r.a3!=0,r.a4!=0,players);
                } else if(t.g&&t.g->instanceObject&&s.instanceId) {
                    if(auto* receiver=goSmartFor(s.instanceId,*t.g,players,true))
                        goSmartStoreCounter(*receiver,*t.g,r.a1,r.a2,r.a3!=0,r.a4!=0,players);
                } else if(t.m&&!t.m->scriptActorId&&smartRows(*t.m).first!=smartRows(*t.m).second) {
                    smartStoreCounter(*t.m,r.a1,r.a2,r.a3!=0,r.a4!=0,players);
                }
            }
            break;
        case kLocalSmartActionSummonCreatureGroup:{
            // Map::SummonCreatureGroup: SQL group coordinates are in the
            // map frame; these are wild summons (no GO owner callbacks).
            auto group=localNpcSummonGroup(o.entry,r.a1);
            if(group.first==group.second)group=localGoSmartSummonGroup(o.entry,r.a1);
            auto* attackTarget=r.a2?player(invoker,players):nullptr;
            for(const auto* member=group.first;member!=group.second;++member) {
                auto* made=npcSummonAt(s.mapId,s.instanceId,0,member->entry,member->x,member->y,member->z,member->o,
                                       uint8_t(std::min<uint32_t>(member->type,255)),member->timeMs,0,players);
                if(made&&attackTarget&&!attackTarget->dead&&npcCanAttack(*attackTarget,*made)) {
                    addThreat(*made,attackTarget->guid,1);made->targetGuid=attackTarget->guid;
                }
            }
            break;}
        case kLocalSmartActionSetData:
            for(const auto& t:targets) {
                if(t.m&&!t.m->scriptActorId)smartSetData(*t.m,r.a1,r.a2,0,players);
                else if(s.transient&&t.g==&o)goSmartSetData(s,o,r.a1,r.a2,lastInvoker,players);
                else if(t.g&&t.g->instanceObject&&s.instanceId) {
                    if(t.g==&o)goSmartSetData(s,o,r.a1,r.a2,lastInvoker,players);
                    else if(auto* receiver=goSmartFor(s.instanceId,*t.g,players,true))
                        goSmartSetData(*receiver,*t.g,r.a1,r.a2,lastInvoker,players);
                }
            }
            break;
        case kLocalSmartActionStoreTargetList:{
            std::vector<uint64_t> guids;
            for(const auto& t:targets)if(const auto guid=t.guid())guids.push_back(guid);
            auto it=std::find_if(s.storedTargets.begin(),s.storedTargets.end(),[&](const auto& stored){return stored.first==r.a1;});
            if(it!=s.storedTargets.end())it->second=std::move(guids);
            else if(s.storedTargets.size()<16)s.storedTargets.push_back({r.a1,std::move(guids)});
            break;}
        case kLocalSmartActionSendTargetToTarget:{
            const auto stored=std::find_if(s.storedTargets.begin(),s.storedTargets.end(),[&](const auto& item){return item.first==r.a1;});
            if(stored==s.storedTargets.end())break;
            const auto guids=stored->second;
            for(const auto& t:targets)if(t.m&&!t.m->scriptActorId&&smartRows(*t.m).first!=smartRows(*t.m).second) {
                auto it=std::find_if(t.m->smartStoredTargets.begin(),t.m->smartStoredTargets.end(),[&](const auto& item){return item.first==r.a1;});
                if(it!=t.m->smartStoredTargets.end())it->second=guids;
                else if(t.m->smartStoredTargets.size()<16)t.m->smartStoredTargets.push_back({r.a1,guids});
            }
            break;}
        case kLocalSmartActionKillUnit:
            // SmartGameObjectAI has no unit owner to credit: mirror the
            // targeted Unit::Kill operation for explicitly selected creatures.
            for(const auto& t:targets)if(t.m)npcKillSelf(*t.m,players);
            break;
        case kLocalSmartActionSound:
            // SMART_ACTION_SOUND of an object script: WorldObject::PlayDirectSound (PlayDistanceSound for distance 1, the
            // same packet here) at each unit target - the target player alone when onlySelf.
            for(const auto& t:targets) {
                if(t.p)npcPlayDirectSound(t.p->guid,t.p->mapId,t.p->instanceId,t.p->x,t.p->y,t.p->z,r.a1,r.a2?t.p:nullptr,players);
                else if(t.m)npcPlayDirectSound(t.m->guid,t.m->mapId,t.m->instanceId,t.m->x,t.m->y,t.m->z,r.a1,nullptr,players);
            }
            break;
        case kLocalSmartActionTalk:{
            // The first creature target talks (me is null for an object), to
            // the last invoker.
            for(const auto& t:targets)if(t.m) {
                const uint8_t group=uint8_t(r.a1);
                if(content->creatureText(t.m->entry,group))smartSpeak(t.m->guid,group,player(lastInvoker,players)?lastInvoker:0,players);
                break;
            }
            break;}
        case kLocalSmartActionSetUnitFlag:case kLocalSmartActionRemoveUnitFlag:
            for(const auto& t:targets)if(t.m&&!r.a2)npcSetUnitFlags(*t.m,r.a1,r.action==kLocalSmartActionSetUnitFlag);
            break;
        case kLocalSmartActionSetFaction:
            // SetFaction(id) of the creature targets, or the template's faction back for 0.
            for(const auto& t:targets)if(t.m)t.m->npcFactionOverride=r.a1;
            break;
        case kLocalSmartActionTeleport:
            // Player::TeleportTo the row position (the generator keeps the script's map).
            for(const auto& t:targets)if(t.p&&!t.p->dead&&t.p->mapId==r.a1&&!t.p->flight.active) {
                t.p->x=r.x;t.p->y=r.y;t.p->z=r.z;t.p->orientation=r.o;t.p->transportEntry=0;t.p->portalCooldown=2;++t.p->positionRevision;finishLocalTeleport(*t.p,*content);
                LOG_INFO("[LOCAL_GO_SMART] teleport owner=",s.owner," target=",t.p->guid," map=",r.a1);
            }
            break;
        case kLocalSmartActionSetRun:
            // SetWalk(!run) of the creature targets.
            for(const auto& t:targets)if(t.m)t.m->npcWalking=r.a1==0;
            break;
        case kLocalSmartActionSetNpcFlag:case kLocalSmartActionAddNpcFlag:case kLocalSmartActionRemoveNpcFlag:
            // Unit::ReplaceAllNpcFlags / SetNpcFlag / RemoveNpcFlag of the creature targets (the Uldum Pedestal's
            // Stone Watcher of Norgannon becomes a quest giver).
            for(const auto& t:targets)if(t.m) {
                const uint32_t current=npcEffectiveFlags(*t.m);
                npcSetFlags(*t.m,r.action==kLocalSmartActionSetNpcFlag?r.a1:r.action==kLocalSmartActionAddNpcFlag?(current|r.a1):(current&~r.a1));
            }
            break;
        case kLocalSmartActionTimedList:{
            // SetScript9 on the object itself; a running list is kept unless
            // the call allows an override.
            if(fromList)break;
            const auto list=localGoSmartList(r.a1);
            if(list.first==list.second||(s.listId&&!r.a3))break;
            s.listId=r.a1;s.listIndex=0;s.listTimer=smartRoll(list.first->p1,list.first->p2);
            break;}
        case kLocalSmartActionCallRandomTimedList:case kLocalSmartActionCallRandomRangeTimedList:{
            // SetScript9 on this GO. Resolve every possible list at generation
            // time; runtime still checks the selected list before starting it.
            if(fromList||s.listId)break;
            uint32_t listId=0;
            if(r.action==kLocalSmartActionCallRandomTimedList) {
                const uint32_t ids[6]={r.a1,r.a2,r.a3,r.a4,r.a5,r.a6};
                std::vector<uint32_t> valid;for(const auto id:ids)if(id)valid.push_back(id);
                if(valid.empty())break;
                listId=valid[smartRoll(0,uint32_t(valid.size()-1))];
            } else {
                if(r.a2<r.a1||r.a2-r.a1>24)break;
                listId=smartRoll(r.a1,r.a2);
            }
            const auto list=localGoSmartList(listId);
            if(list.first==list.second)break;
            s.listId=listId;s.listIndex=0;s.listTimer=smartRoll(list.first->p1,list.first->p2);
            break;}
        case kLocalSmartActionForceDespawn:
            for(const auto& t:targets) {
                if(t.m){t.m->npcDespawnPending=true;t.m->npcDespawnDelayMs=std::max<uint32_t>(1,r.a1);t.m->npcDespawnRespawnSeconds=r.a2;}
                else if(t.transientGuid) {
                    if(auto* placed=transientObject(t.transientGuid);placed&&placed->mapId==s.mapId&&placed->instanceId==s.instanceId) {
                        placed->timed=true;placed->remainingMs=std::max<uint32_t>(1,r.a1);
                    }
                }
                else if(t.g==&o&&!s.instanceId&&worldScriptObject(o))despawnWorldObject(o,r.a1,r.a2); // 3.08 GameObject::DespawnOrUnsummon
                else if(t.g&&s.instanceId&&t.g->instanceObject&&!t.transientGuid)despawnInstanceObject(s.instanceId,*t.g,r.a1,r.a2); // P14 R5 F8
            }
            break;
        case kLocalSmartActionAddAura: // 4.1396 Unit::AddAura of a character's own buff (GO_PLAYER_ADD_AURAS)
            for(const auto& t:targets)if(t.p&&!t.p->dead&&t.p->health)outdoorCastAura(*t.p,r.spellId());
            break;
        case kLocalSmartActionCast:{
            // Summon Ice Stone Lieutenant, Trigger (46595) at the stone itself: its one tick after 1 s casts 46592,
            // whose spell_midsummer_summon_ahune_lieutenant summons the zone's lieutenant at the caster's position
            // (TEMPSUMMON_TIMED_OR_DEAD_DESPAWN, 1 min); the zone is the stone's (generator GO_ZONE_SUMMON_CASTS).
            if(r.spellId()==kLocalAhuneLieutenantTrigger) {
                if(r.target!=kLocalSmartTargetSelf)break;
                for(const auto& [stone,lieutenant]:kLocalAhuneLieutenantStones)if(stone==o.entry) {
                    pendingZoneSummons.push_back({s.mapId,s.instanceId,lieutenant,o.x,o.y,o.z,o.orientation,1000u});
                    LOG_INFO("[LOCAL_GO_SMART] lieutenant trigger object=",o.id," entry=",lieutenant);
                }
                break;
            }
            // GameObject::CastSpell at each unit target: an object-only spell places its object at this one
            // (TARGET_DEST_CASTER, for the spell's duration), a utility spell lands on the character targets.
            const auto* d=npcResolveSpell(r.spellId());
            if(!npcSpellUsable(d))break;
            std::vector<SmartUnit> units;
            for(const auto& t:targets)if(t.p||t.m)units.push_back(t);
            if(units.empty())break; // no unit, no cast
            if(d->npcSummonObjectEntry&&!d->npcUtility) {
                const ObjectSummoner by{0,0,s.mapId,s.instanceId,0};
                for(size_t i=0;i<units.size()&&i<8;++i)placeObject(by,d->npcSummonObjectEntry,o.x,o.y,o.z,o.orientation,
                    d->npcSummonObjectLifetimeMs?d->npcSummonObjectLifetimeMs:d->durationMs,false,0,d->id,players);
                break;
            }
            auto caster=goGossipTalker(o);caster.mapId=s.mapId;caster.instanceId=s.instanceId;
            for(const auto& t:units) {
                if(!t.p||t.p->dead||!t.p->health||t.p->mapId!=s.mapId||t.p->instanceId!=s.instanceId)continue;
                if((r.castFlags()&kLocalSmartCastAuraNotPresent)&&npcDebuffPresent(t.p->guid,d->id))continue;
                LOG_INFO("[LOCAL_GO_SMART] cast object=",o.id," spell=",d->id," target=",t.p->guid);
                npcSpellExtras(caster,*d,*t.p,players); // a credit at TARGET_UNIT_CASTER lands on the object's trigger: nothing
            }
            break;}
        case kLocalSmartActionInvokerCast:{
            // SMART_ACTION_INVOKER_CAST of an object script: the last invoker - a character - casts the spell
            // at the unit targets (an object is none), as a creature row's player invoker does: a summon beside it,
            // its teleport, its own and area credits once per cast, the utility effects on each character target.
            auto* inv=player(lastInvoker,players);
            // npc_midsummer_bonfire::SpellHit of Stamp Out Bonfire (45437, the bonfires' gossip):
            // the desecrating character's SetPvP(true), as the Desecrate this Fire! reward (4.1095).
            // P15 and its StampOut: the object's team's bonfire of the zone is stamped out (BonfireStateStore) and that team's
            // characters there lose Bonfire's Blessing. Not kept: the art kit and the spell focus's despawn.
            if(r.spellId()==kLocalStampOutBonfire){if(inv&&!inv->dead&&inv->health){updateWorldPvp(*inv,true,true);
                midsummerBonfireState(*inv,localMidsummerBonfireTeam(o.entry),true,o.x,o.y,o.z,players);}break;}
            // a timed character buff the invoker casts at itself (kLocalGoInvokerCharacterAuras: the Wickerman Ember's
            // Invocation of the Wickerman 24705), its character definition applied as the invoker's own triggered aura;
            // SMARTCAST_AURA_NOT_PRESENT keeps a held one.
            if(localGoInvokerCharacterAura(r.spellId())) {
                const auto* buff=content?content->spell(r.spellId()):nullptr;
                if(!inv||inv->dead||!inv->health||!buff||!buff->unsupportedReason.empty())break;
                if((r.castFlags()&kLocalSmartCastAuraNotPresent)&&std::any_of(inv->statAuras.begin(),inv->statAuras.end(),
                    [&](const LocalStatAura& a){return a.spellId==buff->id&&a.remainingMs;}))break;
                localApplyItemTriggeredAura(*inv,*content,*buff);
                break;
            }
            // a character teleport the invoker casts at itself (kLocalGoInvokerCharacterTeleports: the Greater Moonlight Spell
            // Focus's Lunar Festival teleports): its character definition's cast teleport (teleportBySpell; another map too).
            // a reagent cast that sends an event (kLocalGoInvokerEventCasts): Spell::CheckItems refuses it without the
            // reagents (SPELL_FAILED_REAGENTS), TakeReagents spends them, the triggered SEND_EVENT runs the event (the user its
            // source) - an event script's summon of one of the Four Dragons.
            if(const auto* cast=localGoInvokerEventCast(r.spellId())) {
                if(!inv||inv->dead||!inv->health||totalItem(*inv,cast->reagent)<cast->count)break;
                removeItem(*inv,cast->reagent,cast->count);
                LOG_INFO("[LOCAL_GO_SMART] invoker event cast object=",o.id," invoker=",inv->guid," spell=",cast->spell," event=",cast->event);
                if(cast->event)startEventScript(cast->event,inv->guid,0,inv->mapId,inv->instanceId,players,nullptr);
                break;
            }
            if(localGoInvokerInertCast(r.spellId()))break; // 4.1959 a free forced copy of a reagent payment: nothing
            if(localGoInvokerCharacterTeleport(r.spellId())) {
                const auto* jump=content?content->spell(r.spellId()):nullptr;
                if(!inv||inv->dead||!inv->health||inv->flight.active||!jump||!jump->unsupportedReason.empty()||!jump->casterTeleport)break;
                LOG_INFO("[LOCAL_GO_SMART] invoker teleport object=",o.id," invoker=",inv->guid," spell=",jump->id," map=",jump->casterTeleportMap);
                teleportCharacterBySpell(*inv,*jump,players);
                break;
            }
            const auto* d=npcResolveSpell(r.spellId());
            if(!npcSpellUsable(d)||!inv||inv->dead||!inv->health)break;
            std::vector<SmartUnit> units;
            for(const auto& t:targets)if(t.p||t.m)units.push_back(t);
            if(units.empty())break;
            if(r.a4&&units.size()>r.a4){std::shuffle(units.begin(),units.end(),meleeRandom);units.resize(r.a4);}
            if(d->npcSummonEntry) {
                const auto& t=units.front();float at[3]={t.p?t.p->x:t.m->x,t.p?t.p->y:t.m->y,t.p?t.p->z:t.m->z};
                playerSpellSummon(*inv,*d,players,at);break;
            }
            if(!(d->npcUtility||d->npcAreaKillCredit||d->npcSelfKillCredit||d->npcClearQuestCount||d->npcMovement==kLocalNpcMoveTeleport))break;
            auto caster=goGossipTalker(o);caster.mapId=s.mapId;caster.instanceId=s.instanceId;
            if(d->npcMovement==kLocalNpcMoveTeleport)npcTeleportPlayerTo(caster,*d,*inv);
            if(d->npcSelfKillCredit)npcKillCredit(*inv,d->npcSelfKillCredit);
                    npcClearQuests(*inv,*d); // 4.1414
            if(d->npcAreaKillCredit)npcAreaKillCreditAt(inv->x,inv->y,inv->z,inv->mapId,inv->instanceId,*d,players);
            if(!d->npcUtility)break;
            for(const auto& t:units) {
                if(!t.p||t.p->dead||!t.p->health||t.p->mapId!=inv->mapId||t.p->instanceId!=inv->instanceId)continue;
                if((r.castFlags()&kLocalSmartCastAuraNotPresent)&&npcDebuffPresent(t.p->guid,d->id))continue;
                LOG_INFO("[LOCAL_GO_SMART] invokercast object=",o.id," invoker=",inv->guid," spell=",d->id," target=",t.p->guid);
                npcSpellExtras(caster,*d,*t.p,players);
            }
            break;}
        case kLocalSmartActionSummonGameObjectGroup:{
            // WorldObject::SummonGameObjectGroup: each row of the object's entry and group a wild object at its
            // position for its respawnTime (s); the target is not read.
            const ObjectSummoner by{0,0,s.mapId,s.instanceId,0};
            for(const auto& m:kLocalGoSummonGroups)if(m.summoner==o.entry&&m.group==r.a1)
                placeObject(by,m.entry,m.x,m.y,m.z,m.o,smartObjectDespawnMs(m.respawnSec),false,0,0,players);
            break;}
        case kLocalSmartActionSummonGo:{
            // GetBaseObject()->SummonGameObject: a wild object (an object
            // keeps no object list) at each target plus the row offset
            // (Position::RelocateOffset), or at the row position, for
            // despawnTime seconds.
            const ObjectSummoner by{0,0,s.mapId,s.instanceId,0};
            const uint32_t despawnMs=smartObjectDespawnMs(r.a2);
            const auto at=[&](float x,float y,float z,float ori){
                const float c=std::cos(ori),sn=std::sin(ori);
                placeObject(by,r.a1,x+r.x*c-r.y*sn,y+r.y*c+r.x*sn,z+r.z,ori+r.o,despawnMs,false,0,0,players);};
            for(const auto& t:targets) {
                if(t.g)at(t.g->x,t.g->y,t.g->z,t.g->orientation);
                else if(t.p)at(t.p->x,t.p->y,t.p->z,t.p->orientation);
                else if(t.m)at(t.m->x,t.m->y,t.m->z,t.m->orientation);
            }
            if(r.target==kLocalSmartTargetPosition)placeObject(by,r.a1,r.x,r.y,r.z,r.o,despawnMs,false,0,0,players);
            break;}
        case kLocalSmartActionAddItem:
            // Player::AddItem for the invoker (a full bag keeps it).
            for(const auto& t:targets)if(t.p&&!t.p->dead&&content)
                if(addItem(*t.p,*content,r.a1,std::max<uint32_t>(1,r.a2))){questStatus(*t.p,*content);LOG_INFO("[LOCAL_GO_SMART] add item player=",t.p->guid," item=",r.a1);}
            break;
        case kLocalSmartActionCallAreaExploredOrEventHappens:
            // Player::AreaExploredOrEventHappens for the invoker.
            for(const auto& t:targets)if(t.p&&r.a1)pendingScriptCommits.push_back({t.p->guid,kLocalPendingQuestEvent|(r.a1&~kLocalPendingQuestEvent),0,1});
            break;
        case kLocalSmartActionCallGroupEventHappens:{
            // Player::GroupEventHappens(quest, GetBaseObject()): the
            // invoker alone when ungrouped; otherwise eligible party members
            // on this map/instance, not having released a corpse, and either
            // in the same dungeon/raid or within the 74 yd world reward range.
            if(!r.a1)break;
            std::vector<const LocalRealmPlayer*> credited;
            const auto add=[&](const LocalRealmPlayer* p){if(p&&std::find(credited.begin(),credited.end(),p)==credited.end())credited.push_back(p);};
            const bool clientDungeon=std::any_of(maps.begin(),maps.end(),[&](const auto& map){return map.id==s.mapId&&map.instance();});
            const bool catalogDungeon=content&&content->catalog&&std::any_of(content->catalog->maps().begin(),content->catalog->maps().end(),
                [&](const auto& map){return map.id==s.mapId&&map.instanceMap;});
            const bool dungeon=clientDungeon||catalogDungeon;
            for(const auto& t:targets) {
                if(!t.p)continue;
                const auto group=partyOf(t.p->guid);
                if(!group){add(t.p);continue;}
                for(const auto* member:players)if(member&&partyOf(member->guid)==group&&!member->ghost&&
                    member->mapId==s.mapId&&member->instanceId==s.instanceId&&
                    (dungeon||distance2(member->x,member->y,member->z,o.x,o.y,o.z)<=74.f*74.f))add(member);
            }
            for(const auto* p:credited)
                pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|(r.a1&~kLocalPendingQuestEvent),0,1});
            break;}
        case kLocalSmartActionMoveToPosTarget:
            for(const auto& t:targets)if(t.m)npcMovePoint(*t.m,r.a1,r.x,r.y,r.z);
            break;
        case kLocalSmartActionSetPhase:s.phase=uint8_t(std::min<uint32_t>(r.a1,12));break;
        case kLocalSmartActionIncPhase:{uint32_t phase=std::min<uint32_t>(12u,uint32_t(s.phase)+r.a1);phase=r.a2>=phase?0u:phase-r.a2;s.phase=uint8_t(phase);break;}
        case kLocalSmartActionDoAction:{
            // DO_ACTION of an object script: the creature targets' AI DoAction (a port's own, else ACTION_DONE rows).
            const uint32_t actionId=r.a2?uint32_t(-int32_t(r.a1)):r.a1; // 4.1464 isNegative is the second parameter
            std::vector<uint64_t> guids;for(const auto& t:targets)if(t.m&&!t.m->dead)guids.push_back(t.m->guid);
            for(const auto id:guids)if(auto* m=npc(id)) {
                if(auto* ai=bindAI(*m,players))ai->doAction(int32_t(actionId));
                else smartFireEvents(*m,kLocalSmartEventActionDone,0,players,actionId,0);
            }
            break;}
        case kLocalSmartActionCallKilledMonster:
            // Player::KilledMonsterCredit for the invoking character (the generator carries TARGET_ACTION_INVOKER only).
            // a SmartTrigger's: Player::RewardPlayerAndGroupAtEvent for the invoking character, whatever the
            // target - its credit and its living party's on the map within 74 yd.
            if(s.owner>=kLocalSmartTriggerOwnerBase) {
                auto* p=player(invoker,players);if(!p)break;
                const auto group=partyOf(p->guid);
                for(auto* member:players)if(member&&(member==p||(group&&partyOf(member->guid)==group&&!member->dead&&member->mapId==p->mapId&&
                    member->instanceId==p->instanceId&&distance2(member->x,member->y,member->z,p->x,p->y,p->z)<=74*74)))npcKillCredit(*member,r.a1);
                break;
            }
            for(const auto& t:targets)if(t.p)npcKillCredit(*t.p,r.a1);
            break;
        case kLocalSmartActionSendGoCustomAnim:
            // GameObject::SendCustomAnim: transient client presentation only.
            // Keep the owner/instance with the cue so another local realm or a
            // later object with the same authored id cannot inherit it.
            for(const auto& t:targets)if(t.g&&pendingGameObjectAnimations.size()<256)
                pendingGameObjectAnimations.push_back({s.mapId,s.instanceId,t.transientGuid?t.transientGuid:uint64_t(t.g->id),r.a1});
            break;
        case kLocalSmartActionSetIngamePhaseMask:
            // P15 a summoned object's own SetPhaseMask: the placed object's mask (P14 LocalTransientObject::phaseMask).
            if(s.transient&&r.a1) {
                if(auto* placed=transientObject(s.objectId);placed&&placed->phaseMask!=r.a1) {
                    placed->phaseMask=r.a1;++transientObjectsRevision;
                    LOG_INFO("[LOCAL_GO_SMART] phase transient object=",s.objectId," mask=",r.a1);
                }
                break;
            }
            // GameObject::SetPhaseMask(mask, true) of the object targets (the generator: the script's own placed
            // object): the characters sharing a bit with the mask see it (WorldObject::InSamePhase), the rest no longer
            // do - kept in the object's shared state (phaseMask; its spawn's mask stored as 0), in memory only.
            for(const auto& t:targets)if(t.g&&!t.transientGuid&&t.g->instanceObject&&r.a1) {
                auto st=instanceObjectState(s.instanceId,*t.g);
                const uint32_t spawn=t.g->requiredPhaseMask?t.g->requiredPhaseMask:1u,next=r.a1==spawn?0u:r.a1;
                if(st.phaseMask==next)continue;
                st.phaseMask=next;storeInstanceObject(st);
                LOG_INFO("[LOCAL_GO_SMART] phase object=",t.g->id," instance=",s.instanceId," mask=",r.a1);
            }
            break;
        case kLocalSmartActionCloseGossip:
            // HandleGossipSelectOptionOpcode's SmartGameObjectAI callback
            // runs before the ordinary gossip action; its close wins.
            for(const auto& t:targets)if(t.p)gossipClose(*t.p);
            break;
        default:break;
    }
    if(r.link&&r.link!=r.row&&!fromList&&depth<8) {
        const auto rows=localGoSmartRows(s.owner);size_t j=0;
        for(const auto* l=rows.first;l!=rows.second;++l,++j)if(l->row==r.link) {
            if(l->event==kLocalSmartEventLink&&goSmartInPhase(s,l->phaseMask)&&goSmartInDifficulty(s,*l)&&!(l->once()&&s.doneMask.test(j)))
                goSmartAction(s,o,j,*l,invoker,players,false,depth+1);
            break;
        }
    }
}
/// SmartScript::ProcessEventsFor on the object's rows.
void goSmartFire(GoSmart& s,const LocalGameObject& o,uint32_t event,uint64_t invoker,const std::vector<LocalRealmPlayer*>& players,
                 uint32_t var0=0,uint32_t var1=0,unsigned depth=0) {
    if(depth>8)return;
    const auto rows=localGoSmartRows(s.owner);size_t i=0;
    for(const auto* r=rows.first;r!=rows.second&&i<s.timers.size();++r,++i) {
        if(r->event!=event)continue;
        if(!goConditionsHold(s,o,*r,invoker,players,false))continue;
        switch(event) {
            case kLocalSmartEventGossipHello:
                // filter 1: GameObject::Use only (reportUse 0); 2: report-use only.
                if((r->p1==1&&var0)||(r->p1==2&&!var0))continue;
                break;
            case kLocalSmartEventGossipSelect:
                // SmartScript::sGossipSelect matches the exact menu/option
                // pair carried by PlayerTalkClass and HandleGossipSelect.
                if(r->p1!=var0||r->p2!=var1)continue;
                break;
            case kLocalSmartEventTimedEventTriggered:if(r->p1!=var0)continue;break;
            case kLocalSmartEventDataSet:
                if(s.timers[i]||r->p1!=var0||r->p2!=var1)continue;
                s.timers[i]=smartRoll(r->p3,r->p4);
                break;
            case kLocalSmartEventGoStateChanged:if(r->p1!=var0)continue;break;
            case kLocalSmartEventSpellHit:if(var0!=kLocalGoKeySpellHit&&r->p1!=var0)continue;break; // 4.1292
            case kLocalSmartEventGoEventInform:if(r->p1!=var0)continue;break; // 4.1293
            case kLocalSmartEventAreaTriggerOnTrigger:if(r->p1&&r->p1!=var0)continue;break; // 4.1304
            case kLocalSmartEventCounterSet:
                if(s.timers[i]||r->p1!=var0||goSmartCounter(s,r->p1)!=r->p2)continue;
                s.timers[i]=smartRoll(r->p3,r->p4);
                break;
            case kLocalSmartEventAcceptedQuest:case kLocalSmartEventRewardQuest:
                // questId (0: any), cooldownMin, cooldownMax
                if(s.timers[i]||(r->p1&&r->p1!=var0))continue;
                s.timers[i]=smartRoll(r->p2,r->p3);
                break;
            case kLocalSmartEventRespawn:if(r->p1==1&&r->p2!=s.mapId)continue;break;
            default:break;
        }
        if(!goSmartInPhase(s,r->phaseMask)||!goSmartInDifficulty(s,*r))continue; // 4.1672 the spawn mode
        if(r->once()&&s.doneMask.test(i))continue;
        goSmartAction(s,o,i,*r,invoker,players,false,depth);
    }
}
/// 4.1304 SmartTrigger::OnTrigger: a living character entering a trigger volume runs a fresh SmartScript of the
/// trigger (AREATRIGGER_ONTRIGGER with the id, the character the invoker); it has no base object - the targets are
/// found from the character (a stand-in object at its position) - and keeps nothing after the call.
std::set<std::pair<uint64_t,uint32_t>> smartTriggerInside; // player, trigger
void smartTriggersTick(const std::vector<LocalRealmPlayer*>& players) {
    if(std::size(kLocalSmartTriggers)<=1)return;
    for(const auto id:kLocalSmartTriggers) {
        if(id==0xffffffffu)break;
        const auto volume=std::find_if(volumes.begin(),volumes.end(),[&](const auto& v){return v.id==id;});
        if(volume==volumes.end())continue;
        for(auto* p:players) {
            if(!p)continue;
            const auto key=std::make_pair(p->guid,id);
            if(p->dead||p->ghost||!insideVolume(*volume,*p)){smartTriggerInside.erase(key);continue;}
            if(!regionLoadedAround(*p))continue;
            if(!smartTriggerInside.insert(key).second)continue;
            GoSmart s;s.instanceId=p->instanceId;s.mapId=p->mapId;s.owner=kLocalSmartTriggerOwnerBase+int64_t(id);
            LocalGameObject o;o.mapId=p->mapId;o.x=p->x;o.y=p->y;o.z=p->z;o.orientation=p->orientation;
            o.instanceObject=p->instanceId!=0;o.catalogObject=p->instanceId==0;
            LOG_INFO("[LOCAL_SMART_TRIGGER] trigger=",id," player=",p->guid," instance=",p->instanceId);
            goSmartFire(s,o,kLocalSmartEventAreaTriggerOnTrigger,p->guid,players,id);
        }
    }
}
/// GameObject::Use by a character: SmartGameObjectAI::GossipHello(player,
/// reportUse false).
GoSmart* goSmartDialogueState(uint32_t instanceId,const LocalGameObject& o,const std::vector<LocalRealmPlayer*>& players,uint64_t sourceGuid) {
    if((sourceGuid>>32)==(localTransientObjectGuid(0)>>32)) {
        const auto* placed=transientObject(sourceGuid);
        if(!placed||placed->entry!=o.entry||placed->instanceId!=instanceId||placed->mapId!=o.mapId)return nullptr;
        // Initialization can summon more objects and invalidate vector pointers.
        const auto snapshot=*placed;
        return goSmartForTransient(snapshot,players);
    }
    if(sourceGuid&&sourceGuid!=localGameObjectGuid(o.id))return nullptr;
    return goSmartFor(instanceId,o,players,true);
}
void goSmartUsed(uint32_t instanceId,const LocalGameObject& o,LocalRealmPlayer& p,const std::vector<LocalRealmPlayer*>& players,uint64_t sourceGuid=0) {
    if(auto* s=goSmartDialogueState(instanceId,o,players,sourceGuid))goSmartFire(*s,o,kLocalSmartEventGossipHello,p.guid,players,0);
}
/// 4.1292 SmartGameObjectAI::SpellHit of the key's OPEN_LOCK spell when a character opens the object's key lock
/// (the generator admits only the rows of that spell: GO_KEY_SPELLS).
static constexpr uint32_t kLocalGoKeySpellHit=0xffffffffu;
/// 4.1293 GameObject::EventInform of a goober's use event (after its ScriptsStart): its SmartGameObjectAI hears it.
void goSmartEventInform(uint32_t instanceId,const LocalGameObject& o,uint32_t eventId,uint64_t user,const std::vector<LocalRealmPlayer*>& players) {
    if(!eventId||!localGoSmartOwner(o.entry,goSpawnGuid(o)))return;
    if(auto* s=goSmartFor(instanceId,o,players,true))goSmartFire(*s,o,kLocalSmartEventGoEventInform,user,players,eventId);
}
void goSmartKeyOpened(uint32_t instanceId,const LocalGameObject& o,LocalRealmPlayer& p,const std::vector<LocalRealmPlayer*>& players) {
    if(!o.keyItemId)return;
    if(auto* s=goSmartFor(instanceId,o,players,true))goSmartFire(*s,o,kLocalSmartEventSpellHit,p.guid,players,kLocalGoKeySpellHit);
}
/// 4.1700 Spell::SelectImplicitNearbyTargets (TARGET_GAMEOBJECT_NEARBY_ENTRY: the nearest) or SelectImplicitAreaTargets
/// (TARGET_GAMEOBJECT_SRC_AREA: every one around the caster) of an item's ACTIVATE_OBJECT, the implicit-target conditions'
/// object entries: the script objects of the caster's world or instance (the ones goSmartFor keeps a script for).
std::vector<const LocalGameObject*> goItemHitTargets(const LocalRealmPlayer& p,const std::vector<uint32_t>& entries,float range,bool area) const {
    std::vector<const LocalGameObject*> out;if(!content||entries.empty()||range<=0)return out;
    const LocalGameObject* best=nullptr;float bestD=range*range;
    for(const auto* o:content->instanceObjectsNear(p.mapId,p.x,p.y,range)) {
        if(!o||std::find(entries.begin(),entries.end(),o->entry)==entries.end())continue;
        if(p.instanceId?!o->instanceObject:!(o->instanceObject&&o->worldObject))continue;
        if(p.instanceId&&!instanceObjectInMode(p.instanceId,*o))continue;
        if(!p.instanceId&&o->eventId&&!goGossipObjectPresent(*o))continue; // 4.1819 an event's spawn while its event is off: not spawned
        const float d2=distance2(p.x,p.y,p.z,o->x,o->y,o->z);if(d2>range*range)continue;
        if(area)out.push_back(o);else if(d2<=bestD){bestD=d2;best=o;}
    }
    if(best)out.push_back(best);
    return out;
}
/// 4.1700 Spell::DoAllEffectOnTarget(GOTargetInfo): EffectActivateObject's Disturb / Open (GameObject::Use by the caster: the
/// object's SmartGameObjectAI GossipHello, reportUse false), then SmartGameObjectAI::SpellHit of the item spell.
void goItemSpellHit(uint32_t instanceId,const LocalGameObject& o,LocalRealmPlayer& p,uint32_t spellId,const std::vector<LocalRealmPlayer*>& players) {
    if(!localGoSmartOwner(o.entry,goSpawnGuid(o)))return;
    if(auto* s=goSmartFor(instanceId,o,players,true)) {
        goSmartFire(*s,o,kLocalSmartEventGossipHello,p.guid,players,0);
        if(auto* again=goSmartFor(instanceId,o,players,false))goSmartFire(*again,o,kLocalSmartEventSpellHit,p.guid,players,spellId);
    }
    LOG_INFO("[LOCAL_GO_SMART] item spell hit object=",o.id," entry=",o.entry," spell=",spellId," player=",p.guid);
}
LocalRealmNpc goGossipTalker(const LocalGameObject& o,uint64_t sourceGuid=0) const {
    LocalRealmNpc n;n.guid=sourceGuid?sourceGuid:localGameObjectGuid(o.id);n.entry=o.entry;n.name=o.name;n.mapId=o.mapId;
    n.x=o.x;n.y=o.y;n.z=o.z;n.orientation=o.orientation;n.health=n.maxHealth=1;
    n.questGiver=true;n.npcFlagsOverridden=true;n.npcFlagsOverride=1;
    n.npcGossipMenuOverridden=true;n.npcGossipMenuOverride=o.gossipMenuId;
    return n;
}
bool goGossipObjectPresent(const LocalGameObject& o) const {
    return (!o.eventId||std::binary_search(activeWorldEvents.begin(),activeWorldEvents.end(),o.eventId))&&
           !worldObjectDespawned(o.id)&&!remoteDespawnedObjects.count(o.id);
}
void goGossipHello(uint32_t instanceId,const LocalGameObject& o,LocalRealmPlayer& p,const std::vector<LocalRealmPlayer*>& players) {
    const auto n=goGossipTalker(o);
    gossipPrepare(p,n,o.gossipMenuId,true);gossipSend(p,n);
    LOG_INFO("[LOCAL_GOSSIP] hello player=",p.guid," gameobject=",o.id," entry=",o.entry,
             " menu=",p.gossip.menuId," text=",p.gossip.textId," options=",p.gossip.options.size());
    goSmartUsed(instanceId,o,p,players);
}
/// GameObject::OnGossipSelect: the script sees the authenticated player and
/// the exact page/option pair before the local gossip action is applied.
void goSmartGossipSelect(uint32_t instanceId,const LocalGameObject& o,LocalRealmPlayer& p,uint32_t menuId,uint32_t optionId,
                         const std::vector<LocalRealmPlayer*>& players,uint64_t sourceGuid=0) {
    if(auto* s=goSmartDialogueState(instanceId,o,players,sourceGuid))
        goSmartFire(*s,o,kLocalSmartEventGossipSelect,p.guid,players,menuId,optionId);
}
/// 3.08 SmartGameObjectAI::QuestAccept (Player::AddQuestAndCheckCompletion)
/// and QuestReward (WorldSession::HandleQuestgiverChooseRewardOpcode) of an
/// open-world quest-giver object: ACCEPTED_QUEST / REWARD_QUEST with the quest.
void goSmartQuest(uint32_t instanceId,const LocalGameObject& o,const LocalRealmPlayer& p,uint32_t event,uint32_t questId,const std::vector<LocalRealmPlayer*>& players,uint64_t sourceGuid=0) {
    // 3.09: an instance quest giver's script runs in the character's instance.
    const bool transient=(sourceGuid>>32)==(localTransientObjectGuid(0)>>32);
    if((!transient&&!(instanceId?o.instanceObject:worldScriptObject(o)))||!localGoSmartOwner(o.entry,transient?0:goSpawnGuid(o)))return;
    if(auto* s=goSmartDialogueState(instanceId,o,players,sourceGuid))goSmartFire(*s,o,event,p.guid,players,questId);
}
/// 3.08: the pending despawns run out, the despawned objects return (a fresh
/// object: its script starts anew when it is next used).
bool worldObjectsTick(uint32_t elapsedMs) {
    const bool instanceChanged=instanceObjectsDespawnTick(elapsedMs); // P14 R5 F8
    if(!elapsedMs||(pendingWorldDespawns.empty()&&worldObjectDespawns.empty()))return instanceChanged;
    bool changed=instanceChanged;
    for(auto it=worldObjectDespawns.begin();it!=worldObjectDespawns.end();) {
        if(it->second>elapsedMs){it->second-=elapsedMs;++it;continue;}
        LOG_INFO("[LOCAL_GO_SMART] respawn object=",it->first);
        it=worldObjectDespawns.erase(it);changed=true;
    }
    for(auto it=pendingWorldDespawns.begin();it!=pendingWorldDespawns.end();) {
        if(it->delayMs>elapsedMs){it->delayMs-=elapsedMs;++it;continue;}
        if(it->respawnMs)worldObjectDespawns[it->id]=it->respawnMs;
        goSmarts.erase({0u,it->id});
        LOG_INFO("[LOCAL_GO_SMART] despawn object=",it->id," respawnMs=",it->respawnMs);
        it=pendingWorldDespawns.erase(it);changed=true;
    }
    if(changed)++worldObjectsRevision;
    return changed;
}
/// GameObject::SetLootState -> SmartGameObjectAI::OnStateChanged.
void goSmartLootState(uint32_t instanceId,const LocalGameObject& o,uint32_t lootState,uint64_t unit,const std::vector<LocalRealmPlayer*>& players) {
    // A live target can receive SetLootState before its first periodic AI
    // update. Initialize it here instead of dropping that first callback.
    if(auto* s=goSmartFor(instanceId,o,players,true))goSmartFire(*s,o,kLocalSmartEventGoStateChanged,unit,players,lootState);
}
/// Complete GO_JUST_DEACTIVATED for summoned objects only. Their spawn is
/// not a default DB spawn: returning READY does not resurrect a retired GUID.
void transientLootDeactivation(const std::vector<LocalRealmPlayer*>& players) {
    goSmartsTick(0,players); // OnStateChanged must run before object retirement.
    std::vector<uint64_t> candidates;
    for(const auto& o:transientObjects)if(o.lootState==3)candidates.push_back(o.guid);
    std::set<uint64_t> visited;
    std::function<void(uint64_t)> finish=[&](uint64_t guid) {
        auto* placed=transientObject(guid);
        if(!placed||placed->lootState!=3||!visited.insert(guid).second)return;
        const auto snapshot=*placed;
        std::vector<uint64_t> linked;
        for(const auto& o:transientObjects)if(o.linkedTo==guid)linked.push_back(o.guid);
        for(const auto child:linked) {
            auto* trap=transientObject(child);if(!trap)continue;
            setTransientLootState(*trap,3);
            goSmartsTick(0,players);finish(child);
        }
        placed=transientObject(guid);if(!placed)return;
        const auto* t=objectTemplate(snapshot.entry);
        if(snapshot.type==kLocalObjectTypeGoober&&placed->goState!=1) {
            placed->goState=1;++transientObjectsRevision;
        }
        const bool ownedOrSpell=snapshot.owner||snapshot.ownerPlayer||snapshot.spellId;
        const bool keep=snapshot.type==kLocalObjectTypeGoober&&t&&!t->data[5]&&
                        !(ownedOrSpell&&!snapshot.remainingMs);
        // Delete() reports NOT_READY; a non-owned GO reports READY before
        // becoming invisible. A non-consumable unexpired goober stays READY.
        const uint8_t next=keep||!ownedOrSpell?1:0;
        setTransientLootState(*placed,next);
        goSmartsTick(0,players);
        if(!keep)despawnObjects([&](const LocalTransientObject& o){return o.guid==guid;},players);
    };
    for(const auto guid:candidates)finish(guid);
}
/// SmartScript::OnUpdate of the loaded objects (a character of the instance
/// within the active radius): UPDATE rows, stored timed events, the list.
bool goSmartsTick(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    bool changed=false;
    if(!pendingGoStates.empty()) {
        auto pending=std::move(pendingGoStates);pendingGoStates.clear();
        for(const auto& e:pending) {
            if((e.objectId>>32)==(localTransientObjectGuid(0)>>32)) {
                const auto* placed=transientObject(e.objectId);
                if(!placed||placed->instanceId!=e.instanceId)continue;
                const auto snapshot=*placed;
                if(auto* s=goSmartForTransient(snapshot,players))
                    if(const auto o=goSmartObject(*s)) {
                        goSmartFire(*s,*o,kLocalSmartEventGoStateChanged,e.unit,players,e.lootState);
                        changed=true;
                    }
            } else if(e.objectId<=UINT32_MAX) {
                if(const auto* o=content?content->gameObject(uint32_t(e.objectId)):nullptr) {
                    goSmartLootState(e.instanceId,*o,e.lootState,e.unit,players);changed=true;
                }
            }
        }
    }
    if(!elapsedMs)return changed;
    std::erase_if(goSmarts,[&](const auto& entry){return entry.second.transient&&!transientObject(entry.second.objectId);});
    for(auto& [key,s]:goSmarts) {
        const auto object=goSmartObject(s);if(!object)continue;const auto& o=*object;
        const bool loaded=std::any_of(players.begin(),players.end(),[&](const auto* p){
            return p&&p->instanceId==s.instanceId&&p->mapId==s.mapId&&distance2(p->x,p->y,p->z,o.x,o.y,o.z)<=ActiveRadius*ActiveRadius;});
        if(!loaded)continue;
        const auto rows=localGoSmartRows(s.owner);size_t i=0;
        for(const auto* r=rows.first;r!=rows.second&&i<s.timers.size();++r,++i) {
            auto& timer=s.timers[i];
            if(r->event==kLocalSmartEventUpdate) {
                if(r->once()&&s.doneMask.test(i))continue;
                timer-=std::min(timer,elapsedMs);
                if(timer)continue;
                timer=std::max<uint32_t>(1,smartRoll(r->p3,r->p4));
                if(goSmartInPhase(s,r->phaseMask)&&goSmartInDifficulty(s,*r)&&goConditionsHold(s,o,*r,0,players,false)){goSmartAction(s,o,i,*r,0,players,false,0);changed=true;} // 4.1672
            } else if(timer)timer-=std::min(timer,elapsedMs); // event cooldowns (DATA_SET)
        }
        if(!s.timed.empty()) {
            std::vector<uint32_t> fired;
            for(auto& ev:s.timed) {
                ev.timerMs-=std::min(ev.timerMs,elapsedMs);
                if(ev.timerMs)continue;
                if(ev.chance>=100||meleeRoll(99)<ev.chance)fired.push_back(ev.id);
                ev.timerMs=ev.once?0:std::max<uint32_t>(1,smartRoll(ev.repeatMinMs,ev.repeatMaxMs));
            }
            std::erase_if(s.timed,[](const auto& ev){return ev.once&&!ev.timerMs;});
            for(const auto id:fired){goSmartFire(s,o,kLocalSmartEventTimedEventTriggered,0,players,id);changed=true;}
        }
        if(s.listId) {
            const auto list=localGoSmartList(s.listId);
            const size_t count=size_t(list.second-list.first);
            if(s.listIndex>=count){s.listId=0;continue;}
            s.listTimer-=std::min(s.listTimer,elapsedMs);
            if(s.listTimer)continue;
            const auto& r=list.first[s.listIndex];
            if(!goConditionsHold(s,o,r,s.invoker,players,true)){s.listTimer=5000;continue;}
            goSmartAction(s,o,0,r,0,players,true,0);changed=true;
            ++s.listIndex;
            if(s.listIndex>=count)s.listId=0;
            else s.listTimer=smartRoll(list.first[s.listIndex].p1,list.first[s.listIndex].p2);
        }
    }
    // Transient summoned objects also receive SmartGameObjectAI::InitializeAI.
    // Initialize them after ticking existing states so their JUST_CREATED
    // timers begin on the next world tick, not retroactively this one.
    const auto transientSnapshot=transientObjects;
    for(const auto& object:transientSnapshot) {
        if(!localGoSmartOwner(object.entry,0))continue;
        const bool loaded=std::any_of(players.begin(),players.end(),[&](const auto* p){
            return p&&p->instanceId==object.instanceId&&p->mapId==object.mapId&&
                distance2(p->x,p->y,p->z,object.x,object.y,object.z)<=ActiveRadius*ActiveRadius;});
        if(loaded&&goSmartForTransient(object,players))changed=true;
    }
    return changed;
}
/// InstanceMap::Reset: the instance's objects start their scripts afresh.
void resetGoSmarts(uint32_t instanceId){std::erase_if(goSmarts,[&](const auto& e){return e.first.first==instanceId;});}
