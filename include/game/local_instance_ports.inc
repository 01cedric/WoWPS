// 3.05: ported parts of the C++ instance scripts (InstanceScript hooks),
// inside the gameplay authority. Each map's part follows its pinned source
// (`// port-instance <map> <script> <source>` lines, tools/local_realm/creature_ports.json
// "instances"); the data values themselves are kept by the 3.01 instance
// data table (local_instance_data_generated.inc).

/// InstanceScript::GetGuidData of a creature the script tracked at
/// OnCreatureCreate, then ObjectAccessor::GetCreature: the one of the entry
/// still in the instance's world (alive or a corpse).
LocalRealmNpc* instanceCreature(uint32_t mapId,uint32_t instanceId,uint32_t entry) {
    for(auto& m:npcs)if(m.entry==entry&&m.mapId==mapId&&m.instanceId==instanceId&&!m.npcDespawned&&!m.npcUnsummoned)return &m;
    return nullptr;
}
/// InstanceScript::HandleGameObject(guid, open): GameObject::SetGoState -
/// ACTIVE (0) opens, READY (1) closes; the instance keeps the door's state.
void instanceHandleGameObject(uint32_t mapId,uint32_t instanceId,uint32_t entry,bool open) {
    for(const auto* o:content->instanceObjectsOnMap(mapId))
        if(o->entry==entry){SmartUnit u;u.g=o;smartSetGoState(open?0u:1u,{u},instanceId);}
}
/// Creature::RemoveFromWorld of a spawned creature: it leaves the instance
/// (only a reset brings it back here; the reference's creature returns with
/// its grid).
void instanceRemoveFromWorld(LocalRealmNpc& m,const std::vector<LocalRealmPlayer*>& players) {
    if(m.npcSummonType){npcUnsummon(m,players);return;}
    m.npcDespawnRespawnSeconds=7u*86400u;npcForceDespawn(m,players);
}
/// The creature spawns of a map within `radius` of a point (the catalog's
/// spatial query, or the content's own list).
std::vector<LocalNpcSpawn> instanceSpawnsNear(uint32_t mapId,float x,float y,float z,float radius) {
    std::vector<LocalNpcSpawn> out;
    if(content->catalog){content->catalog->query3D(mapId,x,y,z,radius,LocalGameplay::MaxNpcs,out,content->catalogError);return out;}
    for(const auto& s:content->spawns)if(s.mapId==mapId&&distance2(x,y,z,s.x,s.y,s.z)<=radius*radius)out.push_back(s);
    return out;
}
const std::vector<LocalRealmPlayer*>& instancePortPlayers() const {
    static const std::vector<LocalRealmPlayer*> none;
    return tickPlayers?*tickPlayers:none;
}

// ---------------------------------------------------------------- Blackrock Depths
// port-instance 230 instance_blackrock_depths EasternKingdoms/BlackrockMountain/BlackrockDepths/instance_blackrock_depths.cpp
struct BrdInstance {
    enum : uint32_t { kMap=230, kTypeIronHall=6, kIronhandGuardian=8982, kMagmus=9938, kSenator=8904, kEmperor=9019,
                      kMoira=8929, kPriestess=10076, kThroneDoor=170575, kPrincessQuestHorde=4004, kPrincessQuestAlliance=4363,
                      kIronhands=6, kDistanceEmperorRoom=125, kGrimstone=10096, kArenaSpectator=8916, kShadowforgePeasant=8896,
                      kShadowforgeCitizen=8902, kFactionNeutral=674 };
    static constexpr float kRingCenterX=595.289f, kRingCenterY=-186.56f;
    static constexpr float kEmperorSpawnX=1380.52f, kEmperorSpawnY=-831.f;
};
/// 4.1438 the Tomb of the Seven (instance_blackrock_depths: TombBossGUIDs, TombOfSevenEvent / Reset, CheckTombReset):
/// after Doom'rel's gossip one dwarf every 30 s turns hostile (FACTION_DARK_IRON_DWARVES) and attacks the nearest character
/// within 130 yd; seven deaths complete it (the chest, both doors); 15 s with no released dwarf in combat starts it over.
struct BrdTombState { uint8_t counter=0; uint8_t kills=0; uint32_t timerMs=1000; uint32_t resetMs=15000; };
std::map<uint32_t,BrdTombState> brdTombs;
static constexpr uint32_t kBrdTypeTombOfSeven=4, kBrdTombEnter=170576, kBrdTombExit=170577, kBrdTombChest=169243,
    kBrdFactionDarkIron=754, kBrdTombOrder[7]={9035,9038,9040,9037,9036,9034,9039}; // Anger'rel .. Doom'rel
bool brdTombBoss(uint32_t entry){return std::find(std::begin(kBrdTombOrder),std::end(kBrdTombOrder),entry)!=std::end(kBrdTombOrder);}
void brdTombSetData(uint32_t instanceId,uint32_t data) {
    if(data==kLocalBossInProgress){instanceHandleGameObject(BrdInstance::kMap,instanceId,kBrdTombExit,false);instanceHandleGameObject(BrdInstance::kMap,instanceId,kBrdTombEnter,false);}
    else if(data==kLocalBossDone) {
        std::vector<SmartUnit> chest;
        for(const auto* o:content->instanceObjectsOnMap(BrdInstance::kMap))if(o->entry==kBrdTombChest){SmartUnit u;u.g=o;chest.push_back(u);}
        smartObjectRespawn(instanceId,chest); // DoRespawnGameObject(GoChestGUID, DAY)
        instanceHandleGameObject(BrdInstance::kMap,instanceId,kBrdTombExit,true);instanceHandleGameObject(BrdInstance::kMap,instanceId,kBrdTombEnter,true);
    }
}
void brdTombEvent(uint32_t instanceId,BrdTombState& t) {
    if(t.kills>=7||t.counter>=7)return;
    auto* boss=instanceCreature(BrdInstance::kMap,instanceId,kBrdTombOrder[t.counter]);
    if(!boss)return;
    ++t.counter;
    boss->npcFactionOverride=kBrdFactionDarkIron;npcSetUnitFlags(*boss,kLocalUnitFlagImmuneToPc,false);
    const auto& players=instancePortPlayers();
    LocalRealmPlayer* target=nullptr;float best=130.f*130.f;
    for(auto* p:players)if(p&&!p->dead&&!p->ghost&&p->mapId==boss->mapId&&p->instanceId==instanceId) {
        const float d=distance2(p->x,p->y,p->z,boss->x,boss->y,boss->z);if(d<=best){best=d;target=p;}
    }
    if(target&&!boss->dead&&npcCanAttack(*target,*boss)) {
        addThreat(*boss,target->guid,1);if(!boss->targetGuid)boss->targetGuid=target->guid;
        zoneInCombat(*boss,players);
        t.resetMs=15000;
    }
    LOG_INFO("[LOCAL_INSTANCE_PORT] brd tomb of seven instance=",instanceId," released=",boss->entry);
}
void brdTombReset(uint32_t instanceId,BrdTombState& t) {
    instanceHandleGameObject(BrdInstance::kMap,instanceId,kBrdTombExit,false);instanceHandleGameObject(BrdInstance::kMap,instanceId,kBrdTombEnter,true);
    const auto& players=instancePortPlayers();
    for(uint8_t i=0;i<7;++i)if(auto* boss=instanceCreature(BrdInstance::kMap,instanceId,kBrdTombOrder[i])) {
        if(boss->dead)boss->respawnTimer=0.f; // Creature::Respawn
        else{boss->threat={};boss->targetGuid=0;boss->smartEvadeRequested=true;}
        boss->npcFactionOverride=0; // SetFaction(FACTION_FRIENDLY): the template's 35
        npcSetUnitFlags(*boss,kLocalUnitFlagImmuneToPc,true);
        if(i==6)if(auto* ai=bindAI(*boss,players))ai->reset(); // doomrel needs explicit reset
    }
    t=BrdTombState{};
    smartSetInstanceData(BrdInstance::kMap,instanceId,kBrdTypeTombOfSeven,kLocalBossNotStarted);
}
void brdTombUpdate(uint32_t elapsedMs) {
    for(auto& [instanceId,t]:brdTombs) {
        if(instanceDataValue(instanceId,BrdInstance::kMap,kBrdTypeTombOfSeven)!=kLocalBossInProgress||t.kills>=7)continue;
        if(t.timerMs<=elapsedMs){t.timerMs=30000;brdTombEvent(instanceId,t);}else t.timerMs-=elapsedMs;
        // CheckTombReset: a released dwarf alive and in combat holds the reset; none alive keeps the timer up.
        bool anyAlive=false,inCombat=false;
        for(uint8_t i=0;i<t.counter;++i)if(const auto* boss=instanceCreature(BrdInstance::kMap,instanceId,kBrdTombOrder[i])) {
            anyAlive|=!boss->dead;
            if(!boss->dead&&std::any_of(boss->threat.begin(),boss->threat.end(),[](const auto& e){return e.guid!=0;})){inCombat=true;break;}
        }
        if(inCombat||!anyAlive){t.resetMs=15000;continue;}
        if(t.resetMs<=elapsedMs)brdTombReset(instanceId,t);else t.resetMs-=elapsedMs;
    }
}
/// instance_blackrock_depths::SetData's side effects (the value is stored).
void brdSetData(uint32_t instanceId,uint32_t type,uint32_t data) {
    if(type==kBrdTypeTombOfSeven){if(data==kLocalBossInProgress)brdTombs[instanceId]=BrdTombState{};brdTombSetData(instanceId,data);return;} // 4.1438
    if(type!=BrdInstance::kTypeIronHall)return;
    switch(data) {
        case kLocalBossNotStarted:
        case kLocalBossInProgress: {
            // IronhandGUID[0..5] in creation order: each guardian's AI SetData(0, data == IN_PROGRESS).
            uint32_t count=0;
            for(size_t k=0;k<npcs.size()&&count<BrdInstance::kIronhands;++k) {
                auto& m=npcs[k];
                if(m.entry!=BrdInstance::kIronhandGuardian||m.mapId!=BrdInstance::kMap||m.instanceId!=instanceId||m.npcDespawned||m.npcUnsummoned)continue;
                ++count;
                if(auto* ai=ensureCreatureAI(m,instancePortPlayers()))ai->setData(0,data==kLocalBossInProgress);
            }
            break;
        }
        case kLocalBossDone:
            instanceHandleGameObject(BrdInstance::kMap,instanceId,BrdInstance::kThroneDoor,true);
            break;
        default:break;
    }
}
/// 4.1090 TYPE_RING_OF_LAW (encounter[0], kept by the script, not the data table), the
/// last failure's time and the arena's beast kind and champion, rolled once per instance.
struct BrdRingState { uint32_t state=kLocalBossNotStarted; uint64_t failMs=0; uint8_t mobs=0,boss=0; uint64_t grimstone=0; };
std::map<uint32_t,BrdRingState> brdRings;
BrdRingState& brdRing(uint32_t instanceId) {
    auto [it,fresh]=brdRings.try_emplace(instanceId);
    if(fresh){it->second.mobs=uint8_t(smartRoll(0,5));it->second.boss=uint8_t(smartRoll(0,5));} // arenaMobsToSpawn / arenaBossToSpawn
    return it->second;
}
/// instance_blackrock_depths::SetData(TYPE_RING_OF_LAW): IN_PROGRESS summons Grimstone, FAIL
/// removes him (the failure's time) and starts over, DONE makes the arena's spectators neutral.
void brdRingSetData(uint32_t instanceId,uint32_t data) {
    auto& ring=brdRing(instanceId);
    ring.state=data;
    const auto& players=instancePortPlayers();
    if(data==kLocalBossInProgress) {
        if(auto* grimstone=npcSummonAt(BrdInstance::kMap,instanceId,0,BrdInstance::kGrimstone,625.559f,-205.618f,-52.735f,2.609f,kLocalSummonManual,0,0,players))
            ring.grimstone=grimstone->guid;
    } else if(data==kLocalBossFail) {
        if(auto* grimstone=ring.grimstone?npc(ring.grimstone):nullptr)instanceRemoveFromWorld(*grimstone,players);
        ring.grimstone=0;ring.failMs=authorityClockMs;
        ring.state=kLocalBossNotStarted;
    } else if(data==kLocalBossDone) {
        for(auto& m:npcs) {
            if(m.mapId!=BrdInstance::kMap||m.instanceId!=instanceId||m.npcDespawned||m.npcUnsummoned)continue;
            const float dx=m.spawnX-BrdInstance::kRingCenterX,dy=m.spawnY-BrdInstance::kRingCenterY;
            const bool spectator=m.entry==BrdInstance::kArenaSpectator||
                ((m.entry==BrdInstance::kShadowforgePeasant||m.entry==BrdInstance::kShadowforgeCitizen)&&dx*dx+dy*dy<80.f*80.f);
            if(!spectator)continue;
            m.npcFactionOverride=BrdInstance::kFactionNeutral;m.npcReactState=1; // SetFaction(FACTION_NEUTRAL), REACT_DEFENSIVE
        }
    }
    LOG_INFO("[LOCAL_INSTANCE_PORT] brd ring of law instance=",instanceId," data=",data);
}
/// instance_blackrock_depths::OnUnitDeath (before the dying unit counts as dead).
void brdUnitDeath(LocalRealmNpc& n) {
    if(brdTombBoss(n.entry)) { // 4.1438 GhostKillCount
        auto& t=brdTombs[n.instanceId];
        if(++t.kills>=7)smartSetInstanceData(BrdInstance::kMap,n.instanceId,kBrdTypeTombOfSeven,kLocalBossDone);
        return;
    }
    switch(n.entry) {
        case BrdInstance::kMagmus:
            smartSetInstanceData(n,BrdInstance::kTypeIronHall,kLocalBossDone);
            break;
        case BrdInstance::kSenator: {
            // EmperorSenatorsVector: the senators created (at their spawn) within
            // 125 yd of the emperor's spawn - the room's grids load together, so
            // every senator spawn of the room; the one dying counts as the first
            // dead, the others when they are in the world and dead.
            const auto inRoom=[](float x,float y){
                const float dx=x-BrdInstance::kEmperorSpawnX,dy=y-BrdInstance::kEmperorSpawnY;
                return dx*dx+dy*dy<float(BrdInstance::kDistanceEmperorRoom)*float(BrdInstance::kDistanceEmperorRoom);
            };
            if(!inRoom(n.spawnX,n.spawnY))break;
            uint32_t senators=0;
            for(const auto& s:instanceSpawnsNear(BrdInstance::kMap,BrdInstance::kEmperorSpawnX,BrdInstance::kEmperorSpawnY,-88.f,float(BrdInstance::kDistanceEmperorRoom)+60.f))
                if(s.entry==BrdInstance::kSenator&&inRoom(s.x,s.y))++senators;
            uint32_t deadSenators=1;
            for(const auto& m:npcs)
                if(&m!=&n&&m.entry==BrdInstance::kSenator&&m.mapId==n.mapId&&m.instanceId==n.instanceId&&!m.npcDespawned&&!m.npcUnsummoned&&m.dead&&inRoom(m.spawnX,m.spawnY))++deadSenators;
            if(auto* emperor=instanceCreature(n.mapId,n.instanceId,BrdInstance::kEmperor);emperor&&senators)
                if(auto* ai=bindAI(*emperor,instancePortPlayers()))ai->setData(0,100*deadSenators/senators); // send % of senators that died
            break;
        }
        default:break;
    }
}
/// instance_blackrock_depths::OnPlayerEnter -> ReplaceMoiraIfSaved: when
/// every character of the instance has rewarded the princess quest, the
/// High Priestess of Thaurissan stands in Moira's place (and the other way
/// round when one has not).
void brdPlayerEnter(uint32_t instanceId) {
    const auto& players=instancePortPlayers();
    bool moiraSaved=true;
    for(const auto* p:players) {
        if(!p||p->mapId!=BrdInstance::kMap||p->instanceId!=instanceId)continue;
        const auto rewarded=[&](uint32_t quest){return std::binary_search(p->completedQuestIds.begin(),p->completedQuestIds.end(),quest);};
        moiraSaved=moiraSaved&&(rewarded(BrdInstance::kPrincessQuestHorde)||rewarded(BrdInstance::kPrincessQuestAlliance));
    }
    const uint32_t replace=moiraSaved?BrdInstance::kMoira:BrdInstance::kPriestess,spawn=moiraSaved?BrdInstance::kPriestess:BrdInstance::kMoira;
    auto* old=instanceCreature(BrdInstance::kMap,instanceId,replace);
    if(!old)return;
    const float x=old->x,y=old->y,z=old->z,o=old->orientation;
    // Map::SummonCreature: no summoner (TEMPSUMMON_MANUAL_DESPAWN becomes DEAD_DESPAWN).
    if(!npcSummon(*old,spawn,x,y,z,o,kLocalSummonManual,0,0,false,players,false))return;
    if(auto* again=instanceCreature(BrdInstance::kMap,instanceId,replace))instanceRemoveFromWorld(*again,players);
    LOG_INFO("[LOCAL_INSTANCE_PORT] brd moira saved=",moiraSaved," instance=",instanceId," spawned=",spawn);
}

// ---------------------------------------------------------------- Scholomance
// port-instance 289 instance_scholomance EasternKingdoms/Scholomance/instance_scholomance.cpp
struct ScholomanceInstance {
    enum : uint32_t { kMap=289, kDataKirtonos=0, kDataMiniBosses=1, kDataGandling=3, kGandling=1853, kGateEntrance=177374, kMiniBosses=6,
                      kKirtonos=10506, kBrazierKirtonos=175564, kGateKirtonos=175570 };
    static constexpr float kKirtonosSpawn[4]={315.028f,70.5385f,102.15f,0.385971f};
};
std::map<uint32_t,uint32_t> scholomanceKirtonosState; // 4.1073 _kirtonosState by instance
/// 3.22 instance_scholomance::SetData's side effects (DATA_MINI_BOSSES'
/// count is kept by the data table's counter rule). 4.1073 DATA_KIRTONOS_THE_HERALD:
/// the brazier's IN_PROGRESS summons Kirtonos (DoAction IN_PROGRESS) and closes
/// his gate, FAIL opens it and readies the brazier again, DONE opens it.
void scholomanceSetData(uint32_t instanceId,uint32_t type,uint32_t data) {
    switch(type) {
        case ScholomanceInstance::kDataKirtonos: {
            auto& state=scholomanceKirtonosState[instanceId];
            if(data==kLocalBossInProgress) {
                if(state==kLocalBossNotStarted) {
                    const auto& at=ScholomanceInstance::kKirtonosSpawn;
                    // Map::SummonCreature: no summoner (TEMPSUMMON_MANUAL_DESPAWN).
                    if(auto* kirtonos=npcSummonAt(ScholomanceInstance::kMap,instanceId,0,ScholomanceInstance::kKirtonos,at[0],at[1],at[2],at[3],
                                                  kLocalSummonManual,0,0,instancePortPlayers()))
                        if(auto* ai=ensureCreatureAI(*kirtonos,instancePortPlayers()))ai->doAction(int32_t(kLocalBossInProgress));
                    instanceHandleGameObject(ScholomanceInstance::kMap,instanceId,ScholomanceInstance::kGateKirtonos,false);
                }
                state=data;
            } else if(data==kLocalBossFail) {
                instanceHandleGameObject(ScholomanceInstance::kMap,instanceId,ScholomanceInstance::kGateKirtonos,true);
                instanceHandleGameObject(ScholomanceInstance::kMap,instanceId,ScholomanceInstance::kBrazierKirtonos,false); // GO_STATE_READY, Respawn
                state=kLocalBossNotStarted;
            } else {
                if(data==kLocalBossDone)instanceHandleGameObject(ScholomanceInstance::kMap,instanceId,ScholomanceInstance::kGateKirtonos,true);
                state=data;
            }
            break;
        }
        case ScholomanceInstance::kDataMiniBosses:
            // The sixth: Gandling->AI()->Talk(0); Gandling->AI()->Reset().
            if(instanceDataValue(instanceId,ScholomanceInstance::kMap,type)!=ScholomanceInstance::kMiniBosses)break;
            if(auto* gandling=instanceCreature(ScholomanceInstance::kMap,instanceId,ScholomanceInstance::kGandling))
                if(auto* ai=ensureCreatureAI(*gandling,instancePortPlayers())){ai->talk(0);ai->reset();}
            break;
        case ScholomanceInstance::kDataGandling:
            // HandleGameObject(the entrance): DONE, NOT_STARTED and FAIL open it, IN_PROGRESS closes it.
            if(data==kLocalBossDone||data==kLocalBossNotStarted||data==kLocalBossFail)instanceHandleGameObject(ScholomanceInstance::kMap,instanceId,ScholomanceInstance::kGateEntrance,true);
            else if(data==kLocalBossInProgress)instanceHandleGameObject(ScholomanceInstance::kMap,instanceId,ScholomanceInstance::kGateEntrance,false);
            break;
        default:break;
    }
}

// ---------------------------------------------------------------- Shadow Labyrinth
// port-instance 555 instance_shadow_labyrinth Outland/Auchindoun/ShadowLabyrinth/instance_shadow_labyrinth.cpp
struct ShadowLabyrinthInstance {
    enum : uint32_t { kMap=555, kTypeRitualists=0, kCabalRitualist=18794, kHellmaw=18731, kActionRitualistsDead=1 };
};
/// 3.26 _ritualistsAliveCount: OnCreatureCreate counts every living Cabal
/// Ritualist the instance creates (its spawns, alive when first counted here),
/// OnUnitDeath one fewer each; the last makes TYPE_RITUALISTS DONE
/// (StorePersistentData) and Hellmaw's DoAction(1). A count that went past
/// zero stays wrapped (uint32), as the reference's.
std::map<uint32_t,uint32_t> shadowLabyrinthRitualists; // instance -> living ritualists
void shadowLabyrinthUnitDeath(LocalRealmNpc& n) {
    if(n.entry!=ShadowLabyrinthInstance::kCabalRitualist)return;
    auto it=shadowLabyrinthRitualists.find(n.instanceId);
    if(it==shadowLabyrinthRitualists.end()) {
        uint32_t alive=0;
        for(const auto& m:npcs)
            if(m.entry==n.entry&&m.mapId==n.mapId&&m.instanceId==n.instanceId&&!m.npcDespawned&&!m.npcUnsummoned&&(&m==&n||!m.dead))++alive;
        it=shadowLabyrinthRitualists.emplace(n.instanceId,alive).first;
    }
    if(--it->second)return;
    instanceStorePersistentData(ShadowLabyrinthInstance::kMap,n.instanceId,ShadowLabyrinthInstance::kTypeRitualists,kLocalBossDone);
    if(auto* hellmaw=instanceCreature(ShadowLabyrinthInstance::kMap,n.instanceId,ShadowLabyrinthInstance::kHellmaw))
        if(auto* ai=ensureCreatureAI(*hellmaw,instancePortPlayers()))ai->doAction(ShadowLabyrinthInstance::kActionRitualistsDead);
}

// ---------------------------------------------------------------- The Arcatraz
// port-instance 552 instance_arcatraz Outland/TempestKeep/arcatraz/instance_arcatraz.cpp
struct ArcatrazInstance {
    enum : uint32_t { kMap=552, kDataWarden=3, kDataWarden1=5, kDataWarden5=9, kMellichar=20904, kWardensShield=184802 };
    static constexpr uint32_t kStasisPods[5]={183961,183963,183964,183962,183965}; // alpha, beta, delta, gamma, omega
};
/// 4.1083 instance_arcatraz::SetData: DATA_WARDEN_1..5 below FAIL open (IN_PROGRESS)
/// or close the wave's stasis pod; every value goes to the Warden's AI.
void arcatrazSetData(uint32_t instanceId,uint32_t type,uint32_t data) {
    if(type<ArcatrazInstance::kDataWarden1||type>ArcatrazInstance::kDataWarden5)return;
    if(data<kLocalBossFail)instanceHandleGameObject(ArcatrazInstance::kMap,instanceId,ArcatrazInstance::kStasisPods[type-ArcatrazInstance::kDataWarden1],data==kLocalBossInProgress);
    if(auto* warden=instanceCreature(ArcatrazInstance::kMap,instanceId,ArcatrazInstance::kMellichar))
        if(auto* ai=ensureCreatureAI(*warden,instancePortPlayers()))ai->setData(type,data);
}
/// instance_arcatraz::SetBossState: the Warden's NOT_STARTED closes the five pods and opens his shield.
void arcatrazBossState(uint32_t instanceId,uint32_t bossId,uint8_t state) {
    if(bossId!=ArcatrazInstance::kDataWarden||state!=kLocalBossNotStarted)return;
    for(uint32_t type=ArcatrazInstance::kDataWarden1;type<=ArcatrazInstance::kDataWarden5;++type)
        smartSetInstanceData(ArcatrazInstance::kMap,instanceId,type,kLocalBossNotStarted);
    instanceHandleGameObject(ArcatrazInstance::kMap,instanceId,ArcatrazInstance::kWardensShield,true);
}

// ---------------------------------------------------------------- The Ruby Sanctum
// port-instance 724 instance_ruby_sanctum Northrend/ChamberOfAspects/RubySanctum/instance_ruby_sanctum.cpp
struct RubySanctumInstance {
    enum : uint32_t { kMap=724, kDataBaltharus=0, kDataZarithrian=1, kDataSaviana=2, kZarithrian=39746 };
};
/// 4.1662 the Halion Controller's ACTION_INTRO_HALION (local_boss_ports_p16k.inc) while DATA_HALION_INTRO_DONE is not DONE.
void rubySanctumHalionIntro(uint32_t instanceId) {
    if(bossState(instanceId,5)==kLocalBossDone)return; // DATA_HALION_INTRO_DONE
    if(auto* controller=instanceCreature(RubySanctumInstance::kMap,instanceId,40146u))
        if(auto* ai=ensureCreatureAI(*controller,instancePortPlayers()))ai->doAction(-4014601);
}
/// 4.1662 instance_ruby_sanctum::OnPlayerEnter: General Zarithrian DONE and the Halion intro not done - the intro.
void rubySanctumPlayerEnter(uint32_t instanceId) {
    if(bossState(instanceId,RubySanctumInstance::kDataZarithrian)==kLocalBossDone)rubySanctumHalionIntro(instanceId);
}
/// 4.1094 instance_ruby_sanctum::SetBossState: Saviana Ragefire or Baltharus the
/// Warborn DONE with the other DONE makes General Zarithrian selectable.
/// 4.1662 General Zarithrian DONE starts the Halion intro (ACTION_INTRO_HALION at the controller).
void rubySanctumBossState(uint32_t instanceId,uint32_t bossId,uint8_t state) {
    if(state==kLocalBossDone&&bossId==RubySanctumInstance::kDataZarithrian){rubySanctumHalionIntro(instanceId);return;}
    if(state!=kLocalBossDone||(bossId!=RubySanctumInstance::kDataSaviana&&bossId!=RubySanctumInstance::kDataBaltharus))return;
    if(bossState(instanceId,RubySanctumInstance::kDataSaviana)!=kLocalBossDone||bossState(instanceId,RubySanctumInstance::kDataBaltharus)!=kLocalBossDone)return;
    if(auto* zarithrian=instanceCreature(RubySanctumInstance::kMap,instanceId,RubySanctumInstance::kZarithrian)) {
        npcSetUnitFlags(*zarithrian,kLocalUnitFlagNotSelectable,false);
        npcSetUnitFlags(*zarithrian,kLocalUnitFlagImmuneToPc,false);
    }
}

// ---------------------------------------------------------------- 4.1662 The Eye of Eternity
// port-instance 616 instance_eye_of_eternity Northrend/Nexus/EyeOfEternity/instance_eye_of_eternity.cpp
/// 4.1662 instance_eye_of_eternity's parts the Malygos ports need: SetBossState(DATA_MALYGOS, DONE) has Malygos summon
/// Alexstrasza (32295) at her spot; OnPlayerEnter with Malygos DONE gives the living character its Wyrmrest Skytalon
/// (Summon Red Dragon Buddy 56070, eoe::summonSkytalon); ProcessEvent EVENT_IRIS_ACTIVATED is the Focusing Iris' use
/// (eyeOfEternityIrisUsed, local_boss_ports_p16k.inc). Not kept: the iris' and exit portal's phase changes and the
/// platform's destructible state (see the port file), the vortex triggers' list (the Vortex is carried), the achievements.
struct EyeOfEternityInstance {
    enum : uint32_t { kMap=616, kBossMalygos=0, kMalygos=28859, kAlexstrasza=32295 };
};
void eyeOfEternityBossState(uint32_t instanceId,uint32_t bossId,uint8_t state) {
    if(bossId!=EyeOfEternityInstance::kBossMalygos||state!=kLocalBossDone)return;
    if(auto* mal=instanceCreature(EyeOfEternityInstance::kMap,instanceId,EyeOfEternityInstance::kMalygos))
        npcSummon(*mal,EyeOfEternityInstance::kAlexstrasza,798.0f,1268.0f,299.0f,2.45f,kLocalSummonManual,0,0,false,instancePortPlayers());
}
void eyeOfEternityPlayerEnter(uint32_t instanceId,const LocalRealmPlayer& p) {
    if(bossState(instanceId,EyeOfEternityInstance::kBossMalygos)==kLocalBossDone)eoe::summonSkytalon(*this,p,instancePortPlayers());
}

// ---------------------------------------------------------------- Sunken Temple
// partial-instance 109 instance_sunken_temple EasternKingdoms/SunkenTemple/instance_sunken_temple.cpp
struct SunkenTempleInstance {
    enum : uint32_t {
        kMap=109, kDataStatues=10, kDataDefenderKilled=11, kDataEranikusFight=12,
        kMaxStatuePhase=6, kDefenderCount=6,
        kForcefield=149431, kJammalan=5710, kShadeOfEranikus=5709,
        kIdolOfHakkar=148838, kFirstStatue=148830, kStatueLight=148937
    };
    static constexpr float kIdolX=-476.269317626953125f, kIdolY=94.4119873046875f,
                           kIdolZ=-189.7296600341796875f, kIdolOrientation=1.5882487297058105469f;
};
struct SunkenTempleState {
    uint32_t statuePhase=0;
    std::vector<uint32_t> scheduledEvents; // EventMap::ScheduleEvent(DATA_STATUES, 0ms)
};
std::map<uint32_t,SunkenTempleState> sunkenTempleStates; // instance id -> instance script state
uint32_t sunkenTempleData(uint32_t instanceId,uint32_t type) const {
    if(type!=SunkenTempleInstance::kDataStatues)return 0;
    for(const auto& instance:instances)if(instance.id==instanceId && instance.mapId==SunkenTempleInstance::kMap)
        for(const auto& [key,value]:instance.data)if(key==type)return value;
    return 0;
}
void sunkenTempleSetData(uint32_t instanceId,uint32_t type,uint32_t data) {
    if(type==SunkenTempleInstance::kDataStatues) {
        if(!instanceId)return;
        auto it=sunkenTempleStates.find(instanceId);
        if(it==sunkenTempleStates.end()) {
            if(sunkenTempleStates.size()>=4096)return;
            it=sunkenTempleStates.emplace(instanceId,SunkenTempleState{}).first;
        }
        auto& events=it->second.scheduledEvents;
        if(events.size()<64)events.push_back(SunkenTempleInstance::kDataStatues);
    } else if(type==SunkenTempleInstance::kDataDefenderKilled&&data==SunkenTempleInstance::kDefenderCount) {
        // instance_sunken_temple::SetData(DATA_DEFENDER_KILLED) talks to
        // Jammal and activates the forcefield exactly when the sixth dies.
        if(auto* jammal=instanceCreature(SunkenTempleInstance::kMap,instanceId,SunkenTempleInstance::kJammalan))
            if(content->creatureText(jammal->entry,0))smartSpeak(jammal->guid,0,0,instancePortPlayers());
        instanceHandleGameObject(SunkenTempleInstance::kMap,instanceId,SunkenTempleInstance::kForcefield,true);
    } else if(type==SunkenTempleInstance::kDataEranikusFight) {
        // instance_sunken_temple::SetData(DATA_ERANIKUS_FIGHT) calls
        // SetInCombatWithZone on living, database-spawned dragonkin whose
        // grids are loaded. The authority roster is exactly that loaded set.
        const auto& players=instancePortPlayers();
        for(auto& creature:npcs)if(creature.mapId==SunkenTempleInstance::kMap&&
            creature.instanceId==instanceId&&creature.spawnId&&!creature.dead&&
            !creature.npcDespawned&&!creature.npcUnsummoned&&
            creature.entry!=SunkenTempleInstance::kShadeOfEranikus&&
            localNpcCreatureType(creature.entry)==2)
            smartSetInCombatWithZone(creature,0.f,players);
    }
    (void)data;
}
/// instance_sunken_temple::OnUnitDeath: Jammal'an's death makes the
/// instance-tracked Shade of Eranikus selectable. The dragonkin roster is
/// derived from currently living spawned creatures in DATA_ERANIKUS_FIGHT,
/// so a separate mutable GUID list is unnecessary here.
void sunkenTempleUnitDeath(LocalRealmNpc& n) {
    if(n.entry!=SunkenTempleInstance::kJammalan)return;
    if(auto* shade=instanceCreature(SunkenTempleInstance::kMap,n.instanceId,SunkenTempleInstance::kShadeOfEranikus))
        npcSetUnitFlags(*shade,0x02000000u,false); // UNIT_FLAG_NOT_SELECTABLE
}
void sunkenTempleProjectPhase(uint32_t instanceId,uint32_t phase) {
    SunkenTempleState state;state.statuePhase=phase;
    if(phase && phase<=SunkenTempleInstance::kMaxStatuePhase) {
        if(state.statuePhase<=SunkenTempleInstance::kMaxStatuePhase) {
            const uint32_t statueEntry=SunkenTempleInstance::kFirstStatue+state.statuePhase-1;
            for(const auto* statue:content->instanceObjectsOnMap(SunkenTempleInstance::kMap)) {
                if(!statue||statue->entry!=statueEntry)continue;
                // instance_sunken_temple::OnGameObjectCreate summons the
                // matching light for every statue below the saved phase.
                // Project the newly reached light immediately and make the
                // summon idempotent by its instance-local position.
                const bool alreadyPresent=std::any_of(transientObjects.begin(),transientObjects.end(),[&](const auto& o){
                    return o.entry==SunkenTempleInstance::kStatueLight&&o.mapId==SunkenTempleInstance::kMap&&
                        o.instanceId==instanceId&&std::abs(o.x-statue->x)<0.01f&&std::abs(o.y-statue->y)<0.01f&&
                        std::abs(o.z-statue->z)<0.01f;
                });
                if(!alreadyPresent)
                    placeObject({0,0,SunkenTempleInstance::kMap,instanceId,0},SunkenTempleInstance::kStatueLight,
                        statue->x,statue->y,statue->z,0.f,0,false,0,0,instancePortPlayers());
                break;
            }
        }
        if(state.statuePhase==SunkenTempleInstance::kMaxStatuePhase) {
            // instance_sunken_temple::Update summons the idol when the sixth
            // statue event completes. It is a map-owned (wild) GO, not owned
            // by a creature or player, and remains for the instance lifetime.
            const bool alreadyPresent=std::any_of(transientObjects.begin(),transientObjects.end(),[&](const auto& o){
                return o.entry==SunkenTempleInstance::kIdolOfHakkar&&o.mapId==SunkenTempleInstance::kMap&&o.instanceId==instanceId;
            });
            if(!alreadyPresent)
                placeObject({0,0,SunkenTempleInstance::kMap,instanceId,0},SunkenTempleInstance::kIdolOfHakkar,
                    SunkenTempleInstance::kIdolX,SunkenTempleInstance::kIdolY,SunkenTempleInstance::kIdolZ,
                    SunkenTempleInstance::kIdolOrientation,0,false,0,0,instancePortPlayers());
            LOG_INFO("[LOCAL_INSTANCE_PORT] sunken temple statue puzzle completed instance=",instanceId);
        }
    }
}

// ---------------------------------------------------------------- The Blood Furnace
// port-instance 542 instance_blood_furnace Outland/HellfireCitadel/BloodFurnace/instance_blood_furnace.cpp
/// 4.1448 instance_blood_furnace's Broggok prison event: the Nascent Fel Orcs (17398) belong to the four cells by their spawn
/// spot (StorePrisoner) and wait not attackable and immune (ResetPrisoner); Broggok IN_PROGRESS opens the first cell, the last
/// orc of a cell dead opens the next (PrisonerDied, ActivateCell), and after the fourth the rear door opens and Broggok is
/// activated. Broggok NOT_STARTED closes the cells and resets every prisoner (ResetPrisons). go_broggok_lever: a character's
/// use with Broggok NOT_STARTED prepares him (ACTION_PREPARE_BROGGOK).
struct BloodFurnaceInstance {
    enum : uint32_t { kMap=542, kBroggok=17380, kNascentFelOrc=17398, kBossBroggok=1, kRearDoor=181819, kLever=181982,
                      kActionActivate=30, kActionPrepare=31 };
    static constexpr uint32_t kCells[4]={181821,181818,181820,181817}; // front right, back right, front left, back left
};
struct BloodFurnaceState { std::array<bool,4> active{}; std::set<uint64_t> held; };
std::map<uint32_t,BloodFurnaceState> bloodFurnaceStates;
/// StorePrisoner's cell of a spawn spot, or -1.
static int bloodFurnaceCell(float x,float y) {
    if(x>=405.f&&x<=423.f){if(y>=106.f&&y<=123.f)return 0;if(y>=76.f&&y<=91.f)return 1;}
    else if(x>=490.f&&x<=506.f){if(y>=106.f&&y<=123.f)return 2;if(y>=76.f&&y<=91.f)return 3;}
    return -1;
}
void bloodFurnaceResetPrisoner(LocalRealmNpc& m) {
    if(m.dead)m.respawnTimer=0.f; // Respawn(true)
    npcSetUnitFlags(m,kLocalUnitFlagNonAttackable|kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,true);
}
void bloodFurnaceActivateCell(uint32_t instanceId,int cell) {
    auto& st=bloodFurnaceStates[instanceId];
    const auto& players=instancePortPlayers();
    if(cell<4) {
        st.active[size_t(cell)]=true;
        instanceHandleGameObject(BloodFurnaceInstance::kMap,instanceId,BloodFurnaceInstance::kCells[cell],true);
        for(auto& m:npcs)if(m.entry==BloodFurnaceInstance::kNascentFelOrc&&m.mapId==BloodFurnaceInstance::kMap&&m.instanceId==instanceId&&
                            !m.dead&&!m.npcDespawned&&bloodFurnaceCell(m.spawnX,m.spawnY)==cell) {
            npcSetUnitFlags(m,kLocalUnitFlagNonAttackable|kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);
            zoneInCombat(m,players); // SetInCombatWithZone
        }
        LOG_INFO("[LOCAL_INSTANCE_PORT] blood furnace cell instance=",instanceId," cell=",cell);
        return;
    }
    instanceHandleGameObject(BloodFurnaceInstance::kMap,instanceId,BloodFurnaceInstance::kRearDoor,true);
    if(auto* broggok=instanceCreature(BloodFurnaceInstance::kMap,instanceId,BloodFurnaceInstance::kBroggok))
        if(auto* ai=ensureCreatureAI(*broggok,players))ai->doAction(BloodFurnaceInstance::kActionActivate);
}
void bloodFurnaceBossState(uint32_t instanceId,uint32_t bossId,uint8_t state) {
    if(bossId!=BloodFurnaceInstance::kBossBroggok)return;
    if(state==kLocalBossInProgress)bloodFurnaceActivateCell(instanceId,0);
    else if(state==kLocalBossNotStarted) {
        auto& st=bloodFurnaceStates[instanceId];
        st.active={};
        for(const auto cell:BloodFurnaceInstance::kCells)instanceHandleGameObject(BloodFurnaceInstance::kMap,instanceId,cell,false);
        for(auto& m:npcs)if(m.entry==BloodFurnaceInstance::kNascentFelOrc&&m.mapId==BloodFurnaceInstance::kMap&&m.instanceId==instanceId&&
                            !m.npcDespawned&&bloodFurnaceCell(m.spawnX,m.spawnY)>=0)bloodFurnaceResetPrisoner(m);
    }
}
void bloodFurnaceUnitDeath(LocalRealmNpc& n) {
    if(n.entry!=BloodFurnaceInstance::kNascentFelOrc)return;
    const int cell=bloodFurnaceCell(n.spawnX,n.spawnY);
    if(cell<0||!bloodFurnaceStates[n.instanceId].active[size_t(cell)])return;
    for(const auto& m:npcs)if(&m!=&n&&m.entry==BloodFurnaceInstance::kNascentFelOrc&&m.mapId==n.mapId&&m.instanceId==n.instanceId&&
                              !m.dead&&!m.npcDespawned&&bloodFurnaceCell(m.spawnX,m.spawnY)==cell)return; // --_prisonerCounter[i] <= 0
    bloodFurnaceActivateCell(n.instanceId,cell+1);
}
/// OnCreatureCreate's StorePrisoner: a prisoner newly in the world waits in its closed cell.
void bloodFurnaceTick() {
    for(auto& m:npcs) {
        if(m.entry!=BloodFurnaceInstance::kNascentFelOrc||m.mapId!=BloodFurnaceInstance::kMap||!m.instanceId||m.npcDespawned)continue;
        const int cell=bloodFurnaceCell(m.spawnX,m.spawnY);
        if(cell<0)continue;
        auto& st=bloodFurnaceStates[m.instanceId];
        if(!st.held.insert(m.guid).second)continue;
        if(!st.active[size_t(cell)])bloodFurnaceResetPrisoner(m);
    }
}
/// go_broggok_lever::OnGossipHello.
void bloodFurnaceLeverUsed(uint32_t instanceId) {
    if(bossState(instanceId,BloodFurnaceInstance::kBossBroggok)!=kLocalBossNotStarted)return;
    if(auto* broggok=instanceCreature(BloodFurnaceInstance::kMap,instanceId,BloodFurnaceInstance::kBroggok))
        if(auto* ai=ensureCreatureAI(*broggok,instancePortPlayers()))ai->doAction(BloodFurnaceInstance::kActionPrepare);
}

// ---------------------------------------------------------------- Utgarde Keep
// port-instance 574 instance_utgarde_keep Northrend/UtgardeKeep/UtgardeKeep/instance_utgarde_keep.cpp
/// 4.1448 instance_utgarde_keep's forges: DATA_FORGE_1..3 (100..102) set by the forge masters - NOT_STARTED puts the forge's
/// bellows, fire and glowing anvil back (HandleGameObject false) and clears its bit of ForgeEventMask, any other value sets
/// them going and the bit. GetData returns the bit (the script keeps the mask, not the table).
struct UtgardeKeepInstance {
    enum : uint32_t { kMap=574, kDataForge1=100 };
    static constexpr uint32_t kBellows[3]={186688,186689,186690}, kFires[3]={186692,186693,186691}, kAnvils[3]={186609,186610,186611};
};
std::map<uint32_t,uint32_t> utgardeForgeMasks;
void utgardeKeepForge(uint32_t instanceId,uint32_t type,uint32_t data) {
    if(type<UtgardeKeepInstance::kDataForge1||type>UtgardeKeepInstance::kDataForge1+2)return;
    const uint32_t i=type-UtgardeKeepInstance::kDataForge1;const bool on=data!=kLocalBossNotStarted;
    for(const auto entry:{UtgardeKeepInstance::kBellows[i],UtgardeKeepInstance::kFires[i],UtgardeKeepInstance::kAnvils[i]})
        instanceHandleGameObject(UtgardeKeepInstance::kMap,instanceId,entry,on);
    auto& mask=utgardeForgeMasks[instanceId];
    if(on)mask|=1u<<i;else mask&=~(1u<<i);
}
uint32_t utgardeKeepForgeData(uint32_t instanceId,uint32_t type) {
    if(type<UtgardeKeepInstance::kDataForge1||type>UtgardeKeepInstance::kDataForge1+2)return 0;
    const auto it=utgardeForgeMasks.find(instanceId);
    return it==utgardeForgeMasks.end()?0u:it->second&(1u<<(type-UtgardeKeepInstance::kDataForge1));
}

// ---------------------------------------------------------------- The Violet Hold
// port-instance 608 instance_violet_hold Northrend/VioletHold/instance_violet_hold.cpp
/// 4.1464 instance_violet_hold's prison event: Lieutenant Sinclari's start (ACTION_START_INSTANCE through her SmartAI's
/// instance DoAction) sends the guards back and away, Sinclari outside, then shuts the Prison Seal and opens the portals: a
/// Teleportation Portal at one of six spots each wave (31011, its port summons the keeper or guardian with their trash, or the
/// elites); waves 6 and 12 bring the saboteur at the middle portal, who frees the first or the second of two prisoners drawn
/// at random (StartBossEncounter: the cell open, the boss walking out, attackable); wave 18 brings Cyanigosa. A portal beaten
/// brings the next in 3 s, a prisoner beaten in 35 s. Trash at the seal wears it down (the door seal aura's tick: 1 % every 3 s
/// per attacker, spell_destroy_door_seal_aura); at 0 % or with no living character inside the instance cleans up: the summons
/// gone, Sinclari, the guards and the prisoners back (3 s), the cells shut, the seal open, the wave back to 0, 6 or 12 as the
/// prisoners stand. Not run: the world-state counters (wave, seal), the activation crystals and the defense system (its arcane
/// lightning is refused by the generator); the prisoners' draw is saved with the instance (4.1472). 4.1899 the achievement
/// flags: Defenseless (6803, CRITERIA_DEFENSELESS: the seal at 100 % and no defense crystal used - the crystals are not
/// placed, so only the seal counts) follows the seal; A Void Dance / Dehydration (7587 / 7320, _achievementCompleted) are set
/// by Zuramat's and Ichoron's ports (DATA_ACHIEV).
struct VioletHoldInstance {
    enum : uint32_t { kMap=608, kSinclari=30658, kGuard=30659, kPortal=31011, kCyanigosa=31134, kErekemGuard=29395,
                      kMainDoor=191723, kErekemGuard1Door=191563, kErekemGuard2Door=191562,
                      kBoss1st=0, kBoss2nd=1, kBossCyanigosa=2, kBossMoragg=3, kBossZuramat=8,
                      kActionStart=1, kActionPortalDefeated=2, kActionReleaseBoss=3, kActionDecreaseDoorHealth=4,
                      kSpellCyanigosaTransform=58668, kSpellCyanigosaBlueAura=45870,
                      evCheckPlayers=1, evGuardsFallBack=2, evGuardsDisappear=3, evSinclariFallBack=4, evStartEncounter=5,
                      evSummonPortal=6, evCyanigosaTransform=7, evCyanigosaAttack=8, evDoorSeal=9,
                      kPersistentFirstBoss=1000, kPersistentSecondBoss=1001 }; // 4.1472 the persistent indices 0 / 1, kept under these keys
    enum : uint8_t { kSayLeaving=0, kSayDoorLock=1, kSayComplete=2, kCyanigosaSaySpawn=3 };
    static constexpr uint32_t kBossEntries[6]={29316,29315,29313,29312,29266,29314}; // Moragg .. Zuramat (BOSS_MORAGG + i)
    static constexpr uint32_t kCells[6]={191606,191564,191722,191566,191556,191565};
    static constexpr float kBossStart[6][3]={{1894.684448f,739.390503f,47.668003f},{1875.173950f,860.832703f,43.333565f},
        {1916.138062f,778.152222f,35.772308f},{1853.618286f,758.557617f,38.657505f},{1906.683960f,842.348022f,38.637459f},
        {1928.207031f,852.864441f,47.200813f}};
    static constexpr float kGuardStart[2][3]={{1858.854614f,855.071411f,43.333565f},{1891.926636f,863.388977f,43.333565f}};
    static constexpr float kPortals[6][4]={{1877.51f,850.104f,44.6599f,4.78220f},{1918.37f,853.437f,47.1624f,4.12294f},
        {1936.07f,803.198f,53.3749f,3.12414f},{1927.61f,758.436f,51.4533f,2.20891f},{1890.64f,753.471f,48.7224f,1.71042f},
        {1908.31f,809.657f,38.7037f,3.08701f}};
    static constexpr float kMiddlePortal[4]={1896.622925f,804.854126f,38.504772f,3.139621f};
    static constexpr float kCyanigosaSpawn[4]={1930.281250f,804.407715f,52.410946f,3.139621f};
    static constexpr float kMiddleRoom[3]={1892.291260f,805.696838f,38.438862f};
    static constexpr float kGuardMove[3]={1806.955566f,803.851807f,44.363323f};
    static constexpr float kSinclariOutside[3]={1817.315674f,804.060608f,44.363998f};
};
struct VioletHoldState {
    uint8_t status=kLocalBossNotStarted,gate=100,wave=0,portalLocation=0,firstBoss=0,secondBoss=0;
    bool cleaned=false,firstDone=false,secondDone=false;
    LocalBossEventMap events;
    std::set<uint64_t> doorAttackers; // the trash whose Destroy Door Seal aura stands on the seal
};
std::map<uint32_t,VioletHoldState> violetHoldStates;
VioletHoldState& violetHoldState(uint32_t instanceId) {
    auto [it,created]=violetHoldStates.try_emplace(instanceId);
    if(created) {
        it->second.events.schedule(VioletHoldInstance::evCheckPlayers,5000); // InstanceCleanup's EVENT_CHECK_PLAYERS
        setInstanceCriteria(instanceId,6803,true); // 4.1899 _gateHealth 100, !_defensesUsed (Defenseless)
        // GetPersistentData(PERSISTENT_DATA_FIRST_BOSS / SECOND_BOSS): the prisoners drawn, kept with the instance.
        it->second.firstBoss=uint8_t(instanceDataValue(instanceId,VioletHoldInstance::kMap,VioletHoldInstance::kPersistentFirstBoss));
        it->second.secondBoss=uint8_t(instanceDataValue(instanceId,VioletHoldInstance::kMap,VioletHoldInstance::kPersistentSecondBoss));
    }
    return it->second;
}
/// Creature::DespawnOrUnsummon(0, 3 s): a spawn comes back 3 s later, a summon is gone.
void violetHoldDespawn(LocalRealmNpc& m,uint32_t respawnSeconds) {
    const auto& players=instancePortPlayers();
    if(m.npcSummonType){if(!m.npcUnsummoned)npcUnsummon(m,players);return;}
    if(m.npcDespawned){m.respawnTimer=float(respawnSeconds);return;}
    m.npcDespawnRespawnSeconds=respawnSeconds;npcForceDespawn(m,players);
}
template<class Fn> void violetHoldForEach(uint32_t instanceId,uint32_t entry,Fn fn,bool despawned=false) {
    for(auto& m:npcs)if(m.entry==entry&&m.mapId==VioletHoldInstance::kMap&&m.instanceId==instanceId&&!m.npcUnsummoned&&(despawned||!m.npcDespawned))fn(m);
}
void violetHoldCleanup(uint32_t instanceId) {
    auto& st=violetHoldState(instanceId);
    if(st.cleaned)return;
    st.cleaned=true;
    const bool cyanigosaDone=bossState(instanceId,VioletHoldInstance::kBossCyanigosa)==kLocalBossDone;
    if(auto* sinclari=instanceCreature(VioletHoldInstance::kMap,instanceId,VioletHoldInstance::kSinclari)) {
        npcSetFlags(*sinclari,npcEffectiveFlags(*sinclari)|1u);violetHoldDespawn(*sinclari,3);
    }
    violetHoldForEach(instanceId,VioletHoldInstance::kGuard,[&](LocalRealmNpc& g){g.npcReactState=2;if(!cyanigosaDone)violetHoldDespawn(g,3);},true);
    // the portal, the trash, the saboteur, Cyanigosa and every other summon of the event
    for(auto& m:npcs)if(m.mapId==VioletHoldInstance::kMap&&m.instanceId==instanceId&&m.npcSummonType&&!m.npcUnsummoned)npcUnsummon(m,instancePortPlayers());
    st.doorAttackers.clear();
    instanceHandleGameObject(VioletHoldInstance::kMap,instanceId,VioletHoldInstance::kMainDoor,true);
    if(!cyanigosaDone) {
        for(const auto cell:VioletHoldInstance::kCells)instanceHandleGameObject(VioletHoldInstance::kMap,instanceId,cell,false);
        instanceHandleGameObject(VioletHoldInstance::kMap,instanceId,VioletHoldInstance::kErekemGuard1Door,false);
        instanceHandleGameObject(VioletHoldInstance::kMap,instanceId,VioletHoldInstance::kErekemGuard2Door,false);
        for(const auto entry:VioletHoldInstance::kBossEntries)violetHoldForEach(instanceId,entry,[&](LocalRealmNpc& b){
            npcSetUnitFlags(b,kLocalUnitFlagNonAttackable|kLocalUnitFlagImmuneToNpc,true);violetHoldDespawn(b,3);});
        violetHoldForEach(instanceId,VioletHoldInstance::kErekemGuard,[&](LocalRealmNpc& g){
            npcSetUnitFlags(g,kLocalUnitFlagNonAttackable|kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,true);violetHoldDespawn(g,3);});
    }
    st.status=cyanigosaDone?kLocalBossDone:kLocalBossNotStarted;
    st.gate=100;setInstanceCriteria(instanceId,6803,true);
    st.wave=st.secondDone?12:st.firstDone?6:0;
    st.events.reset();
    st.events.schedule(VioletHoldInstance::evCheckPlayers,5000);
    LOG_INFO("[LOCAL_INSTANCE_PORT] violet hold cleanup instance=",instanceId," wave=",unsigned(st.wave));
}
bool violetHoldNeedCleanup(uint32_t instanceId) {
    auto& st=violetHoldState(instanceId);
    bool alive=false;
    for(const auto* p:instancePortPlayers())if(p&&p->mapId==VioletHoldInstance::kMap&&p->instanceId==instanceId&&!p->dead&&p->health)alive=true;
    if(alive&&st.cleaned)st.cleaned=false;
    return !alive;
}
/// StartBossEncounter: the prisoner's cell (and Erekem's guards' cells) open, the prisoner walks out attackable.
void violetHoldStartBoss(uint32_t instanceId,uint32_t bossId) {
    if(bossId<VioletHoldInstance::kBossMoragg||bossId>VioletHoldInstance::kBossZuramat)return;
    const uint32_t i=bossId-VioletHoldInstance::kBossMoragg;
    auto& st=violetHoldState(instanceId);
    instanceHandleGameObject(VioletHoldInstance::kMap,instanceId,VioletHoldInstance::kCells[i],true);
    if(bossId==VioletHoldInstance::kBossMoragg+1) {
        instanceHandleGameObject(VioletHoldInstance::kMap,instanceId,VioletHoldInstance::kErekemGuard2Door,true);
        instanceHandleGameObject(VioletHoldInstance::kMap,instanceId,VioletHoldInstance::kErekemGuard1Door,true);
        uint32_t k=0;
        violetHoldForEach(instanceId,VioletHoldInstance::kErekemGuard,[&](LocalRealmNpc& g){
            if(k>1)return;
            npcSetUnitFlags(g,kLocalUnitFlagNonAttackable|kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);
            npcMovePoint(g,0,VioletHoldInstance::kGuardStart[k][0],VioletHoldInstance::kGuardStart[k][1],VioletHoldInstance::kGuardStart[k][2]);
            ++k;
        });
    }
    if(auto* boss=instanceCreature(VioletHoldInstance::kMap,instanceId,VioletHoldInstance::kBossEntries[i])) {
        npcMovePoint(*boss,0,VioletHoldInstance::kBossStart[i][0],VioletHoldInstance::kBossStart[i][1],VioletHoldInstance::kBossStart[i][2]);
        npcSetUnitFlags(*boss,kLocalUnitFlagNonAttackable|kLocalUnitFlagImmuneToNpc,false);
        boss->npcReactState=2;
    }
    LOG_INFO("[LOCAL_INSTANCE_PORT] violet hold release instance=",instanceId," boss=",bossId," wave=",unsigned(st.wave));
}
void violetHoldDoAction(uint32_t instanceId,int32_t action) {
    auto& st=violetHoldState(instanceId);
    switch(action) {
        case VioletHoldInstance::kActionStart:
            if(st.status!=kLocalBossNotStarted)break;
            st.status=kLocalBossInProgress;
            if(auto* sinclari=instanceCreature(VioletHoldInstance::kMap,instanceId,VioletHoldInstance::kSinclari)) {
                npcSetFlags(*sinclari,npcEffectiveFlags(*sinclari)&~1u);
                if(content->creatureText(sinclari->entry,VioletHoldInstance::kSayLeaving))smartSpeak(sinclari->guid,VioletHoldInstance::kSayLeaving,0,instancePortPlayers());
            }
            st.events.reschedule(VioletHoldInstance::evGuardsFallBack,4000);
            st.events.reschedule(VioletHoldInstance::evCheckPlayers,5000);
            break;
        case VioletHoldInstance::kActionPortalDefeated:st.events.reschedule(VioletHoldInstance::evSummonPortal,3000);break;
        case VioletHoldInstance::kActionDecreaseDoorHealth:
            if(st.gate>0)--st.gate;
            setInstanceCriteria(instanceId,6803,st.gate==100);
            if(!st.gate){st.cleaned=false;violetHoldCleanup(instanceId);}
            break;
        case VioletHoldInstance::kActionReleaseBoss:violetHoldStartBoss(instanceId,st.wave==6?st.firstBoss:st.secondBoss);break;
        default:break;
    }
}
void violetHoldBossState(uint32_t instanceId,uint32_t bossId,uint8_t state) {
    auto& st=violetHoldState(instanceId);
    if(bossId>=VioletHoldInstance::kBossMoragg&&bossId<=VioletHoldInstance::kBossZuramat) {
        if(state==kLocalBossDone) {
            if(st.wave==6){st.firstDone=true;setBossState(instanceId,VioletHoldInstance::kBoss1st,kLocalBossDone);}
            else if(st.wave==12){st.secondDone=true;setBossState(instanceId,VioletHoldInstance::kBoss2nd,kLocalBossDone);}
            st.events.reschedule(VioletHoldInstance::evSummonPortal,35000);
        } else if(state==kLocalBossNotStarted){st.cleaned=false;violetHoldCleanup(instanceId);}
    } else if(bossId==VioletHoldInstance::kBossCyanigosa) {
        if(state==kLocalBossDone) {
            st.events.reset();st.status=kLocalBossDone;
            instanceHandleGameObject(VioletHoldInstance::kMap,instanceId,VioletHoldInstance::kMainDoor,true);
            if(auto* sinclari=instanceCreature(VioletHoldInstance::kMap,instanceId,VioletHoldInstance::kSinclari)) {
                if(content->creatureText(sinclari->entry,VioletHoldInstance::kSayComplete))smartSpeak(sinclari->guid,VioletHoldInstance::kSayComplete,0,instancePortPlayers());
                violetHoldDespawn(*sinclari,3);
            }
        } else if(state==kLocalBossNotStarted){st.cleaned=false;violetHoldCleanup(instanceId);}
    }
}
/// The trash's CreatureStartAttackDoor (its Destroy Door Seal aura on the seal) and its end (death or despawn).
void violetHoldDoorAttacker(uint32_t instanceId,uint64_t guid,bool attacking) {
    auto& st=violetHoldState(instanceId);
    if(attacking){if(st.doorAttackers.insert(guid).second&&st.doorAttackers.size()==1)st.events.reschedule(VioletHoldInstance::evDoorSeal,3000);}
    else st.doorAttackers.erase(guid);
}
void violetHoldUpdate(uint32_t elapsedMs) {
    const auto& players=instancePortPlayers();
    for(auto& [instanceId,st]:violetHoldStates) {
        st.events.update(elapsedMs);
        while(const uint32_t ev=st.events.execute()) {
            auto* sinclari=instanceCreature(VioletHoldInstance::kMap,instanceId,VioletHoldInstance::kSinclari);
            switch(ev) {
                case VioletHoldInstance::evCheckPlayers:
                    if(violetHoldNeedCleanup(instanceId))violetHoldCleanup(instanceId);
                    st.events.schedule(VioletHoldInstance::evCheckPlayers,5000);
                    break;
                case VioletHoldInstance::evGuardsFallBack:
                    violetHoldForEach(instanceId,VioletHoldInstance::kGuard,[&](LocalRealmNpc& g){
                        g.npcReactState=0;g.threat={};g.targetGuid=0;
                        npcMovePoint(g,0,VioletHoldInstance::kGuardMove[0],VioletHoldInstance::kGuardMove[1],VioletHoldInstance::kGuardMove[2]);
                    });
                    st.events.schedule(VioletHoldInstance::evGuardsDisappear,5000);
                    break;
                case VioletHoldInstance::evGuardsDisappear:
                    violetHoldForEach(instanceId,VioletHoldInstance::kGuard,[&](LocalRealmNpc& g){violetHoldDespawn(g,7u*86400u);}); // SetVisible(false)
                    st.events.schedule(VioletHoldInstance::evSinclariFallBack,2000);
                    break;
                case VioletHoldInstance::evSinclariFallBack:
                    if(sinclari)npcMovePoint(*sinclari,0,VioletHoldInstance::kSinclariOutside[0],VioletHoldInstance::kSinclariOutside[1],VioletHoldInstance::kSinclariOutside[2]);
                    st.events.schedule(VioletHoldInstance::evStartEncounter,4000);
                    break;
                case VioletHoldInstance::evStartEncounter:
                    if(sinclari) {
                        if(content->creatureText(sinclari->entry,VioletHoldInstance::kSayDoorLock))smartSpeak(sinclari->guid,VioletHoldInstance::kSayDoorLock,0,players);
                        npcSetFlags(*sinclari,npcEffectiveFlags(*sinclari)|1u);
                    }
                    st.doorAttackers.clear(); // doorSeal->RemoveAllAuras
                    st.gate=100;setInstanceCriteria(instanceId,6803,true);
                    instanceHandleGameObject(VioletHoldInstance::kMap,instanceId,VioletHoldInstance::kMainDoor,false);
                    st.events.schedule(VioletHoldInstance::evSummonPortal,4000);
                    break;
                case VioletHoldInstance::evSummonPortal:
                    ++st.wave;
                    st.portalLocation=uint8_t((st.portalLocation+smartRoll(1,5))%6);
                    if(!sinclari)break;
                    if(st.wave%6!=0) {
                        const auto& p=VioletHoldInstance::kPortals[st.portalLocation];
                        npcSummon(*sinclari,VioletHoldInstance::kPortal,p[0],p[1],p[2],p[3],kLocalSummonCorpse,0,0,false,players);
                    } else if(st.wave==6||st.wave==12) {
                        if(!st.firstBoss||!st.secondBoss) {
                            st.firstBoss=uint8_t(smartRoll(VioletHoldInstance::kBossMoragg,VioletHoldInstance::kBossZuramat));
                            do st.secondBoss=uint8_t(smartRoll(VioletHoldInstance::kBossMoragg,VioletHoldInstance::kBossZuramat));while(st.secondBoss==st.firstBoss);
                            instanceStorePersistentData(VioletHoldInstance::kMap,instanceId,VioletHoldInstance::kPersistentFirstBoss,st.firstBoss); // 4.1472
                            instanceStorePersistentData(VioletHoldInstance::kMap,instanceId,VioletHoldInstance::kPersistentSecondBoss,st.secondBoss);
                        }
                        const auto& p=VioletHoldInstance::kMiddlePortal;
                        npcSummon(*sinclari,VioletHoldInstance::kPortal,p[0],p[1],p[2],p[3],kLocalSummonCorpse,0,0,false,players);
                    } else {
                        const auto& p=VioletHoldInstance::kCyanigosaSpawn;
                        if(auto* cyanigosa=npcSummon(*sinclari,VioletHoldInstance::kCyanigosa,p[0],p[1],p[2],p[3],kLocalSummonDead,0,0,false,players)) {
                            if(auto* ai=ensureCreatureAI(*cyanigosa,players)) {
                                ai->castSpell(cyanigosa->guid,VioletHoldInstance::kSpellCyanigosaBlueAura,false);
                                ai->talk(VioletHoldInstance::kCyanigosaSaySpawn);
                                ai->movePoint(0,VioletHoldInstance::kMiddleRoom[0],VioletHoldInstance::kMiddleRoom[1],VioletHoldInstance::kMiddleRoom[2]); // MoveJump
                            }
                        }
                        st.events.reschedule(VioletHoldInstance::evCyanigosaTransform,10000);
                    }
                    LOG_INFO("[LOCAL_INSTANCE_PORT] violet hold wave instance=",instanceId," wave=",unsigned(st.wave)," portal=",unsigned(st.portalLocation));
                    break;
                case VioletHoldInstance::evCyanigosaTransform:
                    if(auto* cyanigosa=instanceCreature(VioletHoldInstance::kMap,instanceId,VioletHoldInstance::kCyanigosa))
                        if(auto* ai=ensureCreatureAI(*cyanigosa,players)) {
                            ai->removeAurasDueToSpell(VioletHoldInstance::kSpellCyanigosaBlueAura);
                            ai->castSpell(cyanigosa->guid,VioletHoldInstance::kSpellCyanigosaTransform,false);
                            st.events.reschedule(VioletHoldInstance::evCyanigosaAttack,2500);
                        }
                    break;
                case VioletHoldInstance::evCyanigosaAttack:
                    if(auto* cyanigosa=instanceCreature(VioletHoldInstance::kMap,instanceId,VioletHoldInstance::kCyanigosa))
                        npcSetUnitFlags(*cyanigosa,kLocalUnitFlagNonAttackable|kLocalUnitFlagImmuneToNpc,false);
                    break;
                case VioletHoldInstance::evDoorSeal: {
                    // spell_destroy_door_seal_aura: each attacker's periodic tick (3 s) costs the seal 1 %.
                    std::erase_if(st.doorAttackers,[&](uint64_t g){
                        for(const auto& m:npcs)if(m.guid==g)return m.dead||m.npcUnsummoned||m.npcDespawned||m.instanceId!=instanceId;
                        return true;});
                    const size_t ticks=st.doorAttackers.size();
                    for(size_t k=0;k<ticks&&st.status==kLocalBossInProgress;++k)violetHoldDoAction(instanceId,VioletHoldInstance::kActionDecreaseDoorHealth);
                    if(!st.doorAttackers.empty())st.events.schedule(VioletHoldInstance::evDoorSeal,3000);
                    break;
                }
                default:break;
            }
        }
    }
}
uint8_t violetHoldWave(uint32_t instanceId){return violetHoldState(instanceId).wave;}
uint8_t violetHoldPortalLocation(uint32_t instanceId){return violetHoldState(instanceId).portalLocation;}
uint8_t violetHoldReleasedBoss(uint32_t instanceId){auto& st=violetHoldState(instanceId);return st.wave==6?st.firstBoss:st.secondBoss;}

// ---------------------------------------------------------------- Ruins of Ahn'Qiraj
// port-instance 509 instance_ruins_of_ahnqiraj Kalimdor/RuinsOfAhnQiraj/instance_ruins_of_ahnqiraj.cpp
/// 4.1465 instance_ruins_of_ahnqiraj's Rajaxx event: with Kurinnaxx DONE and Rajaxx not, a character entering (or Kurinnaxx's
/// death) brings Lieutenant General Andorov (15471, TEMPSUMMON_CORPSE_DESPAWN) at the ruins' entrance. A wave leader's aggro
/// (SetData DATA_ENGAGED_FORMATION) starts the 2 min timer that calls the next leader (CallNextRajaxxLeader, again every 2 min);
/// a wave wiped out calls the next one 1 s later, Rajaxx announcing waves 3-7 and his own (SAY_WAVE3 .. SAY_ENGAGE). A called
/// leader attacks Andorov once he stands at his post (his GetData(DATA_ANDOROV)), else it fights the zone. A wave that evades
/// out of combat, or Rajaxx evading, starts the waves over (ResetRajaxxWaves: every wave's members back). Rajaxx DONE gives
/// Andorov his gossip and vendor flags (boss_rajaxx's JustDied, kept here: the boss's port is not this one's). The waves are
/// creature_formations groups, which the runtime does not run: each wave's members are listed by spawn here and one member in
/// combat brings the others onto its victim (CreatureGroup::MemberEngagingTarget); the Cenarion reputation at Rajaxx's death
/// (26342, a server-side spell the creature runtime does not cast) is not given; the event's state is not saved.
struct Aq20Instance {
    enum : uint32_t { kMap=509, kBossKurinnaxx=0, kBossRajaxx=1, kDataEngagedFormation=1, kDataAndorov=15,
                      kAndorov=15471, kRajaxx=15341, kWaveCount=7 };
    static constexpr uint32_t kLeaders[8]={15391,15392,15389,15390,15386,15388,15385,15341}; // Quuez .. Zerran, Rajaxx
    static constexpr uint8_t kSays[8]={0,0,0,1,2,3,4,5}; // SAY_WAVE3 .. SAY_ENGAGE from the third
    static constexpr uint32_t kWaves[kWaveCount][7]={
        {144610,144611,144653,144654,144655,144656,144676},{144616,144617,144619,144658,144659,144660,144677},
        {144612,144613,144614,144615,144618,144657,144674},{144623,144625,144626,144661,144662,144665,144675},
        {144620,144621,144622,144624,144652,144663,144664},{144630,144631,144669,144670,144671,144672,144673},
        {144627,144628,144629,144651,144666,144667,144668}};
    static constexpr float kAndorovSpawn[4]={-8538.177f,1486.0956f,32.39054f,3.7638654f};
};
struct Aq20State { uint8_t counter=0; uint32_t waveTimerMs=0,deathCheckMs=0; int deathWave=-1; std::set<uint64_t> engaged; };
std::map<uint32_t,Aq20State> aq20States;
static int aq20Wave(uint32_t spawnId) {
    for(int w=0;w<int(Aq20Instance::kWaveCount);++w)for(const auto id:Aq20Instance::kWaves[w])if(id==spawnId)return w;
    return -1;
}
template<class Fn> void aq20ForWave(uint32_t instanceId,int wave,Fn fn) {
    for(auto& m:npcs)if(m.mapId==Aq20Instance::kMap&&m.instanceId==instanceId&&m.spawnId&&!m.npcUnsummoned&&aq20Wave(m.spawnId)==wave)fn(m);
}
bool aq20Engaged(const LocalRealmNpc& m) const {return std::any_of(m.threat.begin(),m.threat.end(),[](const auto& e){return e.guid!=0;});}
LocalRealmNpc* aq20Andorov(uint32_t instanceId){
    for(auto& m:npcs)if(m.entry==Aq20Instance::kAndorov&&m.mapId==Aq20Instance::kMap&&m.instanceId==instanceId&&!m.dead&&!m.npcUnsummoned&&!m.npcDespawned)return &m;
    return nullptr;
}
void aq20SummonAndorov(uint32_t instanceId,uint64_t by) {
    if(aq20Andorov(instanceId))return;
    const auto& p=Aq20Instance::kAndorovSpawn;
    if(npcSummonAt(Aq20Instance::kMap,instanceId,by,Aq20Instance::kAndorov,p[0],p[1],p[2],p[3],kLocalSummonCorpse,0,0,instancePortPlayers()))
        LOG_INFO("[LOCAL_INSTANCE_PORT] ruins of ahn'qiraj andorov instance=",instanceId);
}
void aq20CallNext(uint32_t instanceId,bool announce) {
    auto& st=aq20States[instanceId];
    for(int guard=0;guard<8;++guard) {
        if(st.counter>=7)return;
        ++st.counter;
        auto* leader=instanceCreature(Aq20Instance::kMap,instanceId,Aq20Instance::kLeaders[st.counter]);
        if(!leader)return;
        if(announce&&st.counter>=2)
            if(auto* rajaxx=instanceCreature(Aq20Instance::kMap,instanceId,Aq20Instance::kRajaxx);rajaxx&&content->creatureText(rajaxx->entry,Aq20Instance::kSays[st.counter]))
                smartSpeak(rajaxx->guid,Aq20Instance::kSays[st.counter],0,instancePortPlayers());
        if(!leader->dead) {
            auto* andorov=aq20Andorov(instanceId);
            auto* ai=andorov?ensureCreatureAI(*andorov,instancePortPlayers()):nullptr;
            if(andorov&&ai&&ai->getData(Aq20Instance::kDataAndorov))npcAttackCreature(*leader,*andorov,instancePortPlayers());
            else zoneInCombat(*leader,instancePortPlayers());
            LOG_INFO("[LOCAL_INSTANCE_PORT] ruins of ahn'qiraj wave instance=",instanceId," wave=",unsigned(st.counter));
            return;
        }
        announce=false;
    }
}
void aq20ResetWaves(uint32_t instanceId) {
    auto& st=aq20States[instanceId];
    st.counter=0;st.waveTimerMs=0;st.deathCheckMs=0;st.deathWave=-1;
    for(int w=0;w<int(Aq20Instance::kWaveCount);++w)aq20ForWave(instanceId,w,[&](LocalRealmNpc& m){
        if(m.dead||m.npcDespawned)m.respawnTimer=0.f; // CreatureGroup::RespawnFormation(true)
        else if(aq20Engaged(m))m.smartEvadeRequested=true;
    });
    LOG_INFO("[LOCAL_INSTANCE_PORT] ruins of ahn'qiraj waves reset instance=",instanceId);
}
void aq20SetData(uint32_t instanceId,uint32_t type) {
    if(type==Aq20Instance::kDataEngagedFormation)aq20States[instanceId].waveTimerMs=120000;
}
void aq20UnitDeath(LocalRealmNpc& n) {
    const int wave=n.spawnId?aq20Wave(n.spawnId):-1;
    if(wave<0)return;
    auto& st=aq20States[n.instanceId];
    st.waveTimerMs=0;st.deathCheckMs=1000;st.deathWave=wave; // scheduler.CancelAll, 1 s later IsAnyMemberAlive
}
void aq20BossState(uint32_t instanceId,uint32_t bossId,uint8_t state) {
    if(state!=kLocalBossDone)return;
    if(bossId==Aq20Instance::kBossKurinnaxx&&bossState(instanceId,Aq20Instance::kBossRajaxx)!=kLocalBossDone)aq20SummonAndorov(instanceId,0);
    if(bossId==Aq20Instance::kBossRajaxx)
        if(auto* andorov=aq20Andorov(instanceId))npcSetFlags(*andorov,npcEffectiveFlags(*andorov)|0x1u|0x80u); // GOSSIP | VENDOR
}
void aq20PlayerEnter(uint32_t instanceId,uint64_t player) {
    if(bossState(instanceId,Aq20Instance::kBossKurinnaxx)==kLocalBossDone&&bossState(instanceId,Aq20Instance::kBossRajaxx)!=kLocalBossDone&&
       !aq20States[instanceId].counter)aq20SummonAndorov(instanceId,player);
}
void aq20Update(uint32_t elapsedMs) {
    const auto& players=instancePortPlayers();
    for(auto& [instanceId,st]:aq20States) {
        if(st.waveTimerMs){if(st.waveTimerMs<=elapsedMs){st.waveTimerMs=120000;aq20CallNext(instanceId,false);}else st.waveTimerMs-=elapsedMs;}
        if(st.deathCheckMs) {
            if(st.deathCheckMs<=elapsedMs) {
                st.deathCheckMs=0;bool alive=false;
                aq20ForWave(instanceId,st.deathWave,[&](LocalRealmNpc& m){if(!m.dead&&!m.npcDespawned)alive=true;});
                if(!alive)aq20CallNext(instanceId,true);
            } else st.deathCheckMs-=elapsedMs;
        }
        // CreatureGroup::MemberEngagingTarget, and OnCreatureEvade of a wave out of combat or of Rajaxx.
        std::set<uint64_t> engagedNow;bool evaded=false;
        for(int w=0;w<int(Aq20Instance::kWaveCount);++w) {
            uint64_t victim=0;bool any=false;
            aq20ForWave(instanceId,w,[&](LocalRealmNpc& m){if(!m.dead&&aq20Engaged(m)){any=true;engagedNow.insert(m.guid);if(!victim)victim=m.targetGuid;}});
            if(any&&victim)aq20ForWave(instanceId,w,[&](LocalRealmNpc& m){
                if(m.dead||m.npcDespawned||aq20Engaged(m))return;
                if(auto* p=player(victim,players)){if(npcCanAttack(*p,m)){addThreat(m,p->guid,1);if(!m.targetGuid)m.targetGuid=p->guid;}}
                else if(auto* c=npc(victim))npcAttackCreature(m,*c,players);
            });
            if(!any)aq20ForWave(instanceId,w,[&](LocalRealmNpc& m){if(!m.dead&&st.engaged.count(m.guid))evaded=true;});
        }
        if(auto* rajaxx=instanceCreature(Aq20Instance::kMap,instanceId,Aq20Instance::kRajaxx)) {
            if(!rajaxx->dead&&aq20Engaged(*rajaxx))engagedNow.insert(rajaxx->guid);
            else if(!rajaxx->dead&&st.engaged.count(rajaxx->guid))evaded=true;
        }
        st.engaged=std::move(engagedNow);
        if(evaded&&st.counter)aq20ResetWaves(instanceId);
    }
}

// ---------------------------------------------------------------- Zul'Aman
// port-instance 568 instance_zulaman EasternKingdoms/ZulAman/instance_zulaman.cpp
/// 4.1465 instance_zulaman's state: the Akil'zon gauntlet (TYPE_AKILZON_GAUNTLET 14) - IN_PROGRESS removes the Eagle Trash
/// Aggro Triggers and starts the lookout and the gauntlet's Tempests (ACTION_START_AKILZON_GAUNTLET), NOT_STARTED brings the
/// gauntlet's dead back and resets the Tempests (a moving lookout respawns), DONE keeps it; a gauntlet Protector or Wind
/// Walker dying while it is NOT_STARTED goes 30 s later; a gauntlet Tempest, Protector or Wind Walker evading resets it. The
/// gauntlet is AkilzonTrash: the Lookouts, Protectors and aggro triggers, the Tempests 50 yd up and the Wind Walkers above
/// 26. The timed run (DATA_TIMED_RUN, minutes): ACTION_START_TIMED_RUN counts it down each minute (resumed when a character
/// enters), Nalorakk's death adds 15 and Akil'zon's 10, each of the four animal bosses brings its hostage while it runs, and
/// the four done ends it; DATA_CHEST_LOOTED counts the hostages' chests. The four bosses done open the Hexlord's gate, his
/// IN_PROGRESS closes it. Not run: the world-state timer, the random vendors, the Zul'jin gate's lock. 4.1478 Harrison Jones (local_instance_npc_ports.inc)
/// starts the run; the gate guards are immune until his scene (OnCreatureCreate); the
/// timed run and the chest count are saved with the instance (4.1472), the gauntlet state is not (the reference keeps it unsaved).
struct ZulAmanInstance {
    enum : uint32_t { kMap=568, kBossAkilzon=0, kBossNalorakk=1, kBossJanalai=2, kBossHalazzi=3, kBossHexlord=4,
                      kTypeAkilzonGauntlet=14, kDataChestLooted=17, kActionStartTimedRun=0, kActionStartGauntlet=1, kActionResetGauntlet=2,
                      kWindWalker=24179, kLookout=24175, kProtector=24180, kTempest=24549, kEagleTrigger=24223, kGateHexlord=186305 };
    static constexpr uint32_t kHostages[4]={23999,23790,24024,24001}; // Harkor (Akil'zon), Tanzar (Nalorakk), Kraz (Jan'alai), Ashli (Halazzi)
    static constexpr float kHostagePos[4][4]={{400.f,1414.f,74.36f,3.3f},{-57.f,1343.f,40.77f,3.2f},{-35.f,1134.f,18.71f,1.9f},{413.f,1117.f,6.32f,3.1f}};
};
struct ZulAmanState { uint8_t gauntlet=kLocalBossNotStarted; uint32_t timedRun=0,runMs=0,chests=0; bool running=false; std::set<uint64_t> engaged,created; };
std::map<uint32_t,ZulAmanState> zulAmanStates;
/// 4.1472 the persistent data (DATA_TIMED_RUN, DATA_CHEST_COUNT) kept with the instance: read when the state is made, written at
/// each change (StorePersistentData).
static constexpr uint32_t kZulAmanKeyTimedRun=1000, kZulAmanKeyChests=17;
ZulAmanState& zulAmanState(uint32_t instanceId) {
    auto [it,created]=zulAmanStates.try_emplace(instanceId);
    if(created){it->second.timedRun=instanceDataValue(instanceId,ZulAmanInstance::kMap,kZulAmanKeyTimedRun);it->second.chests=instanceDataValue(instanceId,ZulAmanInstance::kMap,kZulAmanKeyChests);}
    return it->second;
}
void zulAmanSave(uint32_t instanceId,const ZulAmanState& st) {
    instanceStorePersistentData(ZulAmanInstance::kMap,instanceId,kZulAmanKeyTimedRun,st.timedRun);
    instanceStorePersistentData(ZulAmanInstance::kMap,instanceId,kZulAmanKeyChests,st.chests);
}
bool zulAmanGauntletTrash(const LocalRealmNpc& m) const {
    if(!m.spawnId)return false;
    switch(m.entry) {
        case ZulAmanInstance::kTempest:return m.spawnZ>=50.f;
        case ZulAmanInstance::kLookout:case ZulAmanInstance::kProtector:case ZulAmanInstance::kEagleTrigger:return true;
        case ZulAmanInstance::kWindWalker:return m.spawnZ>=26.f;
        default:return false;
    }
}
template<class Fn> void zulAmanForTrash(uint32_t instanceId,Fn fn) {
    for(auto& m:npcs)if(m.mapId==ZulAmanInstance::kMap&&m.instanceId==instanceId&&!m.npcUnsummoned&&zulAmanGauntletTrash(m))fn(m);
}
uint32_t zulAmanData(uint32_t instanceId,uint32_t type) {
    auto& st=zulAmanState(instanceId);
    if(type==ZulAmanInstance::kTypeAkilzonGauntlet)return st.gauntlet;
    if(type==ZulAmanInstance::kDataChestLooted)return st.chests;
    return 0;
}
void zulAmanResetGauntlet(uint32_t instanceId) {
    auto& st=zulAmanState(instanceId);
    st.gauntlet=kLocalBossNotStarted;
    const auto& players=instancePortPlayers();
    zulAmanForTrash(instanceId,[&](LocalRealmNpc& m){
        if(m.dead||m.npcDespawned){m.respawnTimer=0.f;return;}
        if(m.entry==ZulAmanInstance::kTempest)if(auto* ai=ensureCreatureAI(m,players))ai->doAction(ZulAmanInstance::kActionResetGauntlet);
        if(m.entry==ZulAmanInstance::kLookout&&m.npcMotion){m.npcDespawnRespawnSeconds=1;npcForceDespawn(m,players);} // Respawn(true) of a moving lookout
    });
    LOG_INFO("[LOCAL_INSTANCE_PORT] zul'aman gauntlet reset instance=",instanceId);
}
void zulAmanSetData(uint32_t instanceId,uint32_t type,uint32_t data) {
    auto& st=zulAmanState(instanceId);
    const auto& players=instancePortPlayers();
    if(type==ZulAmanInstance::kTypeAkilzonGauntlet) {
        if(data==kLocalBossInProgress) {
            st.gauntlet=kLocalBossInProgress;
            zulAmanForTrash(instanceId,[&](LocalRealmNpc& m){
                if(m.dead||m.npcDespawned)return;
                if(m.entry==ZulAmanInstance::kEagleTrigger){npcKillSelf(m,players);m.npcDespawnPending=true;m.npcDespawnDelayMs=1;} // DisappearAndDie
                else if(m.entry==ZulAmanInstance::kLookout||m.entry==ZulAmanInstance::kTempest)
                    if(auto* ai=ensureCreatureAI(m,players))ai->doAction(ZulAmanInstance::kActionStartGauntlet);
            });
            LOG_INFO("[LOCAL_INSTANCE_PORT] zul'aman gauntlet start instance=",instanceId);
        } else if(data==kLocalBossNotStarted)zulAmanResetGauntlet(instanceId);
        else if(data==kLocalBossDone)st.gauntlet=kLocalBossDone;
    } else if(type==ZulAmanInstance::kDataChestLooted){++st.chests;zulAmanSave(instanceId,st);}
}
void zulAmanDoAction(uint32_t instanceId,int32_t action) {
    auto& st=zulAmanState(instanceId);
    if(action==int32_t(ZulAmanInstance::kActionStartTimedRun)&&st.timedRun&&!st.running){st.running=true;st.runMs=60000;}
}
void zulAmanUnitDeath(LocalRealmNpc& n) {
    if(n.entry!=ZulAmanInstance::kProtector&&n.entry!=ZulAmanInstance::kWindWalker)return;
    if(zulAmanState(n.instanceId).gauntlet!=kLocalBossNotStarted||!zulAmanGauntletTrash(n))return;
    n.npcDespawnRespawnSeconds=1;n.npcDespawnPending=true;n.npcDespawnDelayMs=30000; // DespawnOrUnsummon(30 s, 1 s)
}
bool zulAmanAnimalsDone(uint32_t instanceId) const {
    for(const auto b:{ZulAmanInstance::kBossNalorakk,ZulAmanInstance::kBossAkilzon,ZulAmanInstance::kBossJanalai,ZulAmanInstance::kBossHalazzi})
        if(bossState(instanceId,b)!=kLocalBossDone)return false;
    return true;
}
void zulAmanBossState(uint32_t instanceId,uint32_t bossId,uint8_t state) {
    auto& st=zulAmanState(instanceId);
    if(state==kLocalBossDone) {
        if(bossId<=ZulAmanInstance::kBossHalazzi) {
            if(bossId==ZulAmanInstance::kBossNalorakk&&st.timedRun)st.timedRun+=15;
            if(bossId==ZulAmanInstance::kBossAkilzon&&st.timedRun)st.timedRun+=10;
            if(st.timedRun) { // SummonHostage
                const uint32_t i=bossId==ZulAmanInstance::kBossAkilzon?0:bossId==ZulAmanInstance::kBossNalorakk?1:bossId;
                const auto& p=ZulAmanInstance::kHostagePos[i];
                npcSummonAt(ZulAmanInstance::kMap,instanceId,0,ZulAmanInstance::kHostages[i],p[0],p[1],p[2],p[3],kLocalSummonManual,0,0,instancePortPlayers());
            }
        }
        if(st.timedRun&&zulAmanAnimalsDone(instanceId)){st.timedRun=0;st.running=false;}
        zulAmanSave(instanceId,st);
        if(zulAmanAnimalsDone(instanceId))instanceHandleGameObject(ZulAmanInstance::kMap,instanceId,ZulAmanInstance::kGateHexlord,true);
    } else if(bossId==ZulAmanInstance::kBossHexlord) {
        if(state==kLocalBossInProgress)instanceHandleGameObject(ZulAmanInstance::kMap,instanceId,ZulAmanInstance::kGateHexlord,false);
        else if(state==kLocalBossNotStarted&&zulAmanAnimalsDone(instanceId))instanceHandleGameObject(ZulAmanInstance::kMap,instanceId,ZulAmanInstance::kGateHexlord,true);
    }
}
void zulAmanPlayerEnter(uint32_t instanceId){zulAmanCreatureCreate(instanceId);auto& st=zulAmanState(instanceId);if(!st.running&&st.timedRun)zulAmanDoAction(instanceId,ZulAmanInstance::kActionStartTimedRun);}
/// 4.1478 OnCreatureCreate's gate guard: an Amani'shi Guardian (23597) or Savage (23889) at the Massive Gate (y 1500 or more)
/// is immune to all until Harrison Jones' scene frees it - each spawned creature once, as it first appears.
void zulAmanCreatureCreate(uint32_t instanceId) {
    auto& st=zulAmanState(instanceId);
    for(auto& m:npcs)if(m.mapId==ZulAmanInstance::kMap&&m.instanceId==instanceId&&!m.npcSummonType&&!st.created.count(m.guid)) {
        st.created.insert(m.guid);
        if((m.entry==23597u||m.entry==23889u)&&m.y>=1500.f)npcSetUnitFlags(m,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,true);
    }
}
/// 4.1478 npc_harrison_jones' spear death: StorePersistentData(DATA_TIMED_RUN, 21), then DoAction(ACTION_START_TIMED_RUN).
void zulAmanStartTimedRun(uint32_t instanceId) {
    auto& st=zulAmanState(instanceId);
    st.timedRun=21;zulAmanSave(instanceId,st);
    zulAmanDoAction(instanceId,ZulAmanInstance::kActionStartTimedRun);
    LOG_INFO("[LOCAL_INSTANCE_PORT] zul'aman timed run started instance=",instanceId);
}
/// 4.1478 the Strange Gong (187359, GAMEOBJECT_TYPE_SUMMONING_RITUAL of one participant): its ritual spell Ritual of Power
/// (45217) sends its event, which spell_ritual_of_power turns into Harrison Jones' ACTION_COMPLETE_GONG_RITUAL (0).
void zulAmanGongUsed(uint32_t mapId,uint32_t instanceId) {
    if(mapId!=ZulAmanInstance::kMap||!instanceId)return;
    if(auto* h=instanceCreature(ZulAmanInstance::kMap,instanceId,24358u))if(auto* ai=ensureCreatureAI(*h,instancePortPlayers()))ai->doAction(0);
}
void zulAmanUpdate(uint32_t elapsedMs) {
    for(auto& [instanceId,st]:zulAmanStates) {
        if(st.running) {
            if(st.runMs<=elapsedMs){st.runMs=60000;if(st.timedRun)--st.timedRun;if(!st.timedRun)st.running=false;zulAmanSave(instanceId,st);}
            else st.runMs-=elapsedMs;
        }
        // OnCreatureEvade of a gauntlet Tempest, Protector or Wind Walker.
        std::set<uint64_t> engagedNow;bool evaded=false;
        zulAmanForTrash(instanceId,[&](LocalRealmNpc& m){
            if(m.entry!=ZulAmanInstance::kTempest&&m.entry!=ZulAmanInstance::kProtector&&m.entry!=ZulAmanInstance::kWindWalker)return;
            if(m.dead)return;
            if(aq20Engaged(m))engagedNow.insert(m.guid);else if(st.engaged.count(m.guid))evaded=true;
        });
        st.engaged=std::move(engagedNow);
        if(evaded)zulAmanResetGauntlet(instanceId);
    }
}

// ---------------------------------------------------------------- Pit of Saron
// port-instance 658 instance_pit_of_saron Northrend/FrozenHalls/PitOfSaron/instance_pit_of_saron.cpp
/// 4.1465 instance_pit_of_saron's state: the team in the instance (the first character's, GetTeamIdInInstance), the instance
/// progress (DATA_INSTANCE_PROGRESS 4, only raised), the necrolytes the intro frees (SetGuidData DATA_NECROLYTE_1/2_GUID),
/// the Tyrannus event speaker and the first leader. For an Alliance instance the first leader (Sylvanas 36990) is Jaina
/// (36993) and the guards Loralen / Kalira are Elandra / Koreln (OnCreatureCreate's UpdateEntry); a character entering starts
/// the leader's intro (SetData DATA_START_INTRO). Garfrost and Ick both DONE open the ice wall. Not run: the later scenes'
/// entry swaps and summons (the slaves, Gorkun / Martin, the second leader after Tyrannus), the Tyrannus speaker's placement
/// by progress, the achievements; the progress is saved with the instance (4.1472).
struct PitOfSaronInstance {
    enum : uint32_t { kMap=658, kDataGarfrost=0, kDataIck=1, kDataTyrannus=2, kDataProgress=4, kDataStartIntro=20,
                      kSylvanas1=36990, kJaina1=36993, kTyrannusEvent=36794, kLoralen=37779, kElandra=37774, kKalira=37583, kKoreln=37582,
                      kIceWall=201885,
                      kSylvanas2=38189, kJaina2=38188, kMartin1=37591, kGorkun1=37592, // 4.1602
                      kGarfrost=36494, kIck=36476, kTyrannus=36658 };
    static constexpr float kFbsSpawn[4]={695.685f,-118.825f,513.877f,4.712389f};   // FBSSpawnPos (3 * M_PI / 2)
    static constexpr float kTsLeaderSpawn[4]={1064.3761f,99.10f,631.0f,2.1f};       // TSLeaderSpawnPos
};
struct PitOfSaronState { uint8_t team=2; uint32_t progress=0; uint64_t necrolyte[2]={0,0}; };
std::map<uint32_t,PitOfSaronState> pitOfSaronStates;
/// 4.1472 the progress kept with the instance (the script's SaveToDB / Load of InstanceProgress); the team is the first
/// character's again after a load (GetTeamIdInInstance is not saved).
PitOfSaronState& pitOfSaronState(uint32_t instanceId) {
    auto [it,created]=pitOfSaronStates.try_emplace(instanceId);
    if(created)it->second.progress=instanceDataValue(instanceId,PitOfSaronInstance::kMap,PitOfSaronInstance::kDataProgress);
    return it->second;
}
uint32_t pitOfSaronProgress(uint32_t instanceId){return pitOfSaronState(instanceId).progress;}
uint8_t pitOfSaronTeam(uint32_t instanceId){const auto t=pitOfSaronState(instanceId).team;return t>1?1:t;} // TEAM_ALLIANCE 0, TEAM_HORDE 1
void pitOfSaronSetNecrolyte(uint32_t instanceId,int i,uint64_t guid){if(i==0||i==1)pitOfSaronState(instanceId).necrolyte[i]=guid;}
LocalRealmNpc* pitOfSaronNecrolyte(uint32_t instanceId,int i){const auto g=pitOfSaronState(instanceId).necrolyte[i&1];return g?npc(g):nullptr;}
LocalRealmNpc* pitOfSaronLeader(uint32_t instanceId) {
    if(auto* l=instanceCreature(PitOfSaronInstance::kMap,instanceId,PitOfSaronInstance::kSylvanas1))return l;
    return instanceCreature(PitOfSaronInstance::kMap,instanceId,PitOfSaronInstance::kJaina1);
}
/// OnCreatureCreate's Alliance UpdateEntry of the first leader and the two guards.
void pitOfSaronTeamEntries(uint32_t instanceId) {
    if(pitOfSaronTeam(instanceId)!=0)return;
    for(auto& m:npcs) {
        if(m.mapId!=PitOfSaronInstance::kMap||m.instanceId!=instanceId||m.npcUnsummoned)continue;
        if(m.entry==PitOfSaronInstance::kSylvanas1)npcUpdateTemplate(m,PitOfSaronInstance::kJaina1,false);
        else if(m.entry==PitOfSaronInstance::kLoralen)npcUpdateTemplate(m,PitOfSaronInstance::kElandra,false);
        else if(m.entry==PitOfSaronInstance::kKalira)npcUpdateTemplate(m,PitOfSaronInstance::kKoreln,false);
    }
}
void pitOfSaronStartIntro(uint32_t instanceId) {
    if(auto* leader=pitOfSaronLeader(instanceId))if(auto* ai=ensureCreatureAI(*leader,instancePortPlayers()))ai->setData(PitOfSaronInstance::kDataStartIntro,0);
}
void pitOfSaronSetData(uint32_t instanceId,uint32_t type,uint32_t data) {
    auto& st=pitOfSaronState(instanceId);
    if(type==PitOfSaronInstance::kDataProgress) {
        if(st.progress<data){st.progress=data;instanceStorePersistentData(PitOfSaronInstance::kMap,instanceId,PitOfSaronInstance::kDataProgress,data);}
        return;
    }
    // SetData(DATA_GARFROST, DONE): instance->SummonCreature(NPC_GORKUN_IRONSKULL_1, FBSSpawnPos); SetData(DATA_TYRANNUS,
    // DONE): instance->SummonCreature(NPC_SYLVANAS_PART2, TSLeaderSpawnPos) - each OnCreatureCreate's Alliance UpdateEntry
    // (Martin Victus 37591, Jaina 38188) summoned directly here. They are the quest givers of Deliverance from the Pit and
    // Frostmourne. DEVIATION: Gorkun's / Martin's own AI (npc_pos_martin_or_gorkun_part1: the freed slaves' fight at the
    // tunnel) and the second leader's outro walk are not ported; both stand at their spawn points as quest givers.
    if(type==PitOfSaronInstance::kDataGarfrost&&data==kLocalBossDone&&
       !instanceCreature(PitOfSaronInstance::kMap,instanceId,PitOfSaronInstance::kGorkun1)&&
       !instanceCreature(PitOfSaronInstance::kMap,instanceId,PitOfSaronInstance::kMartin1)) {
        const auto& p=PitOfSaronInstance::kFbsSpawn;
        npcSummonAt(PitOfSaronInstance::kMap,instanceId,0,pitOfSaronTeam(instanceId)==0?PitOfSaronInstance::kMartin1:PitOfSaronInstance::kGorkun1,
                    p[0],p[1],p[2],p[3],kLocalSummonManual,0,0,instancePortPlayers());
    }
    if(type==PitOfSaronInstance::kDataTyrannus&&data==kLocalBossDone&&
       !instanceCreature(PitOfSaronInstance::kMap,instanceId,PitOfSaronInstance::kSylvanas2)&&
       !instanceCreature(PitOfSaronInstance::kMap,instanceId,PitOfSaronInstance::kJaina2)) {
        const auto& p=PitOfSaronInstance::kTsLeaderSpawn;
        npcSummonAt(PitOfSaronInstance::kMap,instanceId,0,pitOfSaronTeam(instanceId)==0?PitOfSaronInstance::kJaina2:PitOfSaronInstance::kSylvanas2,
                    p[0],p[1],p[2],p[3],kLocalSummonManual,0,0,instancePortPlayers());
    }
    if((type==PitOfSaronInstance::kDataGarfrost||type==PitOfSaronInstance::kDataIck)&&data==kLocalBossDone&&
       instanceDataValue(instanceId,PitOfSaronInstance::kMap,PitOfSaronInstance::kDataGarfrost)==kLocalBossDone&&
       instanceDataValue(instanceId,PitOfSaronInstance::kMap,PitOfSaronInstance::kDataIck)==kLocalBossDone)
        instanceHandleGameObject(PitOfSaronInstance::kMap,instanceId,PitOfSaronInstance::kIceWall,true);
}
/// 4.1602 the bosses' JustDied (boss_forgemaster_garfrost, boss_ick, boss_scourgelord_tyrannus: pInstance->SetData(DATA_x,
/// DONE)): the three bosses are not hand ports here, so their death sets the instance data the scripts set (which opens the
/// ice wall and places Gorkun / Martin and the second leader, pitOfSaronSetData).
void pitOfSaronUnitDeath(LocalRealmNpc& n) {
    using I=PitOfSaronInstance;
    const uint32_t type=n.entry==I::kGarfrost?I::kDataGarfrost:n.entry==I::kIck?I::kDataIck:n.entry==I::kTyrannus?I::kDataTyrannus:~0u;
    if(type!=~0u)smartSetInstanceData(I::kMap,n.instanceId,type,kLocalBossDone);
}
void pitOfSaronPlayerEnter(uint32_t instanceId,const LocalRealmPlayer& p) {
    auto& st=pitOfSaronState(instanceId);
    if(st.team>1){st.team=localPlayerAlliance(p)?0:1;pitOfSaronTeamEntries(instanceId);}
    pitOfSaronStartIntro(instanceId);
}

// ---------------------------------------------------------------- 4.1602 The Forge of Souls
// port-instance 632 instance_forge_of_souls Northrend/FrozenHalls/ForgeOfSouls/instance_forge_of_souls.cpp
/// 4.1602 instance_forge_of_souls_InstanceScript's quest-giver parts: the team in the instance (the first character's,
/// GetTeamIdInInstance); OnCreatureCreate's Alliance UpdateEntry of the first leader (Sylvanas 37596 -> Jaina 37597) and the
/// guards (Loralen 37779 -> Elandra 37774, Kalira 37583 -> Koreln 37582); SetBossState(DONE) with all bosses done
/// (HandleOutro): the second leader (Sylvanas 38161, Jaina 38160 in an Alliance instance) summoned at outroSpawnPoint, walking
/// to 10 yd from the Devourer of Souls; OnPlayerEnter with all bosses done and no second leader: the leader at the
/// reload point. The leaders start and end Echoes of Tortured Souls / The Pit of Saron.
/// DEVIATIONS: the outro's champions and guards with their waypoint paths (outroPositions) are not summoned; the first
/// leader and guards are not hidden after a reload with all bosses done; the leaders' own scripts (the intro dialogue of
/// npc_sylvanas_fos / npc_jaina_fos) are not ported.
struct ForgeOfSoulsInstance {
    enum : uint32_t { kMap=632, kBossBronjahm=0, kBossDevourer=1, kDevourer=36502,
                      kSylvanas1=37596, kJaina1=37597, kSylvanas2=38161, kJaina2=38160,
                      kLoralen=37779, kElandra=37774, kKalira=37583, kKoreln=37582 };
    static constexpr float kOutroSpawn[4]={5618.139f,2451.873f,705.854f,0.f};   // outroSpawnPoint
    static constexpr float kReloadSpawn[4]={5658.15f,2502.564f,708.83f,0.885207f}; // OnPlayerEnter's pos
};
std::map<uint32_t,uint8_t> forgeOfSoulsTeams; // instance -> TEAM_ALLIANCE 0 / TEAM_HORDE 1
uint8_t forgeOfSoulsTeam(uint32_t instanceId){const auto it=forgeOfSoulsTeams.find(instanceId);return it==forgeOfSoulsTeams.end()?1:it->second;}
bool forgeOfSoulsAllBossesDone(uint32_t instanceId) {
    using I=ForgeOfSoulsInstance;
    return bossState(instanceId,I::kBossBronjahm)==kLocalBossDone&&bossState(instanceId,I::kBossDevourer)==kLocalBossDone;
}
LocalRealmNpc* forgeOfSoulsSecondLeader(uint32_t instanceId) {
    using I=ForgeOfSoulsInstance;
    if(auto* l=instanceCreature(I::kMap,instanceId,I::kSylvanas2))return l;
    return instanceCreature(I::kMap,instanceId,I::kJaina2);
}
LocalRealmNpc* forgeOfSoulsSummonSecondLeader(uint32_t instanceId,const float* p) {
    using I=ForgeOfSoulsInstance;
    return npcSummonAt(I::kMap,instanceId,0,forgeOfSoulsTeam(instanceId)==0?I::kJaina2:I::kSylvanas2,p[0],p[1],p[2],p[3],
                       kLocalSummonManual,0,0,instancePortPlayers());
}
void forgeOfSoulsPlayerEnter(uint32_t instanceId,const LocalRealmPlayer& p) {
    using I=ForgeOfSoulsInstance;
    if(!forgeOfSoulsTeams.count(instanceId)) {
        const uint8_t team=localPlayerAlliance(p)?0:1;
        forgeOfSoulsTeams[instanceId]=team;
        if(team==0)for(auto& m:npcs) {
            if(m.mapId!=I::kMap||m.instanceId!=instanceId||m.npcUnsummoned)continue;
            if(m.entry==I::kSylvanas1)npcUpdateTemplate(m,I::kJaina1,false);
            else if(m.entry==I::kLoralen)npcUpdateTemplate(m,I::kElandra,false);
            else if(m.entry==I::kKalira)npcUpdateTemplate(m,I::kKoreln,false);
        }
    }
    // "this will happen only after crash and loading the instance from db"
    if(forgeOfSoulsAllBossesDone(instanceId)&&!forgeOfSoulsSecondLeader(instanceId))
        forgeOfSoulsSummonSecondLeader(instanceId,I::kReloadSpawn);
}
void forgeOfSoulsBossState(uint32_t instanceId,uint32_t,uint8_t state) {
    using I=ForgeOfSoulsInstance;
    if(state!=kLocalBossDone||!forgeOfSoulsAllBossesDone(instanceId)||forgeOfSoulsSecondLeader(instanceId))return;
    if(auto* leader=forgeOfSoulsSummonSecondLeader(instanceId,I::kOutroSpawn))
        if(const auto* boss=instanceCreature(I::kMap,instanceId,I::kDevourer)) {
            const float angle=std::atan2(leader->y-boss->y,leader->x-boss->x); // boss->GetAngle(leader)
            npcMovePoint(*leader,1,boss->x+10.f*std::cos(angle),boss->y+10.f*std::sin(angle),boss->z);
        }
}

// ---------------------------------------------------------------- 4.1602 Icecrown Citadel
// port-instance 631 instance_icecrown_citadel Northrend/IcecrownCitadel/instance_icecrown_citadel.cpp
/// 4.1602 instance_icecrown_citadel_InstanceMapScript's quest-giver parts: the team in the instance (the first character's,
/// GetTeamIdInInstance); OnCreatureCreate's Alliance UpdateEntry of the Kor'kron General and Lieutenant (the Alliance
/// Commander 37190, the Skybreaker Lieutenant 38492 - Securing the Ramparts), the six armor vendors and Garrosh Hellscream
/// (King Varian Wrynn); SetBossState(DATA_THE_LICH_KING, DONE): Jaina, Muradin, Uther and Sylvanas (38606-38609, the
/// Shadow's Edge follow-ons Jaina's Locket, Muradin's Lament, The Lightbringer's Redemption, Sylvanas' Vengeance) summoned
/// at their spawn positions, and OnCreatureCreate of Garrosh with the Lich King DONE (the instance reloaded) the same.
/// DEVIATIONS: the Deathbringer Saurfang event's and the gunship's Alliance swaps (High Overlord Saurfang / Muradin,
/// the Kor'kron Reavers / Skybreaker Marines - the hand ports choose their side themselves), the other weekly quest creatures'
/// visibility and the Lich King's object respawn times are not run here.
/// 4.1636 the weekly quest (WeeklyQuestId10): SetBossState(DATA_LORD_MARROWGAR, DONE) rolls one of Blood Quickening, Residue
/// Rendezvous, Respite for a Tormented Soul, Deprogramming and Securing the Ramparts (24874, 24873, 24872, 24869, 24870);
/// Infiltrator Minchar (38471, Deprogramming) is visible only with Deprogramming rolled (OnCreatureCreate / SetData
/// DATA_WEEKLY_QUEST_ID). Deviations: the roll is kept in memory (an instance reloaded with Marrowgar DONE rolls again at
/// the first character's entry, not the saved one); the other weekly creatures stay visible.
struct IcecrownCitadelInstance {
    enum : uint32_t { kMap=631, kBossMarrowgar=0, kBossLichKing=12, kGarrosh=39372, kVarian=39371,
                      kJainaQuest=38606, kMuradinQuest=38607, kUtherQuest=38608, kSylvanasQuest=38609 };
    static constexpr uint32_t kTeamSwaps[8][2]={{37189,37190},{38491,38492},{37992,37999},{37993,37998},{38284,38283},
                                                {37991,37997},{38841,38840},{38181,38182}};
    static constexpr float kQuestSpawns[4][4]={{-48.65278f,2211.026f,27.98586f,3.124139f},{-47.34549f,2208.087f,27.98586f,3.106686f},
                                               {-26.58507f,2211.524f,30.19898f,3.124139f},{-41.45833f,2222.891f,27.98586f,3.647738f}};
};
std::map<uint32_t,uint8_t> icecrownCitadelTeams; // instance -> TEAM_ALLIANCE 0 / TEAM_HORDE 1
std::map<uint32_t,uint32_t> icecrownCitadelWeekly; // 4.1636 instance -> WeeklyQuestId10 (0: none rolled)
/// 4.1900 DATA_BLOOD_QUICKENING_STATE (0 NOT_STARTED, 1 IN_PROGRESS, 3 DONE) and the execution time's end (unix seconds): only
/// with Blood Quickening (24874) rolled; IN_PROGRESS from NOT_STARTED alone (at_icc_start_blood_quickening), 30 minutes
/// (BloodQuickeningMinutes; the world state timer is not shown); kept in memory, as the weekly roll.
struct IcecrownBloodQuickening { uint8_t state=0; int64_t endsAt=0; };
std::map<uint32_t,IcecrownBloodQuickening> icecrownBloodQuickening;
void icecrownBloodQuickeningSet(uint32_t instanceId,uint8_t state) {
    auto& b=icecrownBloodQuickening[instanceId];
    if(state==1&&b.state!=0)return;
    if(b.state==state||icecrownCitadelWeekly[instanceId]!=24874u)return;
    b.state=state;b.endsAt=state==1?int64_t(std::time(nullptr))+30*60:0;
}
void icecrownCitadelWeeklyVisibility(uint32_t instanceId) { // 4.1636 Infiltrator Minchar (Deprogramming)
    const bool shown=icecrownCitadelWeekly[instanceId]==24869u;
    for(auto& m:npcs)if(m.entry==38471u&&m.mapId==IcecrownCitadelInstance::kMap&&m.instanceId==instanceId)m.npcHidden=!shown;
}
void icecrownCitadelRollWeekly(uint32_t instanceId) { // 4.1636 RAND(...) at Marrowgar's DONE
    static constexpr uint32_t kWeekly[5]={24874,24873,24872,24869,24870};
    icecrownCitadelWeekly[instanceId]=kWeekly[smartRoll(0,4)];
    icecrownCitadelWeeklyVisibility(instanceId);
}
void icecrownCitadelSummonQuestGivers(uint32_t instanceId) {
    using I=IcecrownCitadelInstance;
    static constexpr uint32_t entries[4]={I::kJainaQuest,I::kMuradinQuest,I::kUtherQuest,I::kSylvanasQuest};
    for(int i=0;i<4;++i) {
        if(instanceCreature(I::kMap,instanceId,entries[i]))continue;
        const auto& p=I::kQuestSpawns[i];
        npcSummonAt(I::kMap,instanceId,0,entries[i],p[0],p[1],p[2],p[3],kLocalSummonManual,0,0,instancePortPlayers());
    }
}
void icecrownCitadelPlayerEnter(uint32_t instanceId,const LocalRealmPlayer& p) {
    using I=IcecrownCitadelInstance;
    if(!icecrownCitadelTeams.count(instanceId)) {
        const uint8_t team=localPlayerAlliance(p)?0:1;
        icecrownCitadelTeams[instanceId]=team;
        if(team==0)for(auto& m:npcs) {
            if(m.mapId!=I::kMap||m.instanceId!=instanceId||m.npcUnsummoned)continue;
            if(m.entry==I::kGarrosh){npcUpdateTemplate(m,I::kVarian,false);continue;}
            for(const auto& s:I::kTeamSwaps)if(m.entry==s[0]){npcUpdateTemplate(m,s[1],false);break;}
        }
    }
    // Garrosh's OnCreatureCreate: "summon in case of instance unload".
    if(bossState(instanceId,I::kBossLichKing)==kLocalBossDone)icecrownCitadelSummonQuestGivers(instanceId);
    // the weekly quest creatures (OnCreatureCreate): rolled again if the instance came back with Marrowgar DONE.
    if(!icecrownCitadelWeekly[instanceId]&&bossState(instanceId,I::kBossMarrowgar)==kLocalBossDone)icecrownCitadelRollWeekly(instanceId);
    else icecrownCitadelWeeklyVisibility(instanceId);
    // P16 OnPlayerEnter: the gunship again for an instance loaded with Deathwhisper DONE and the battle not DONE.
    if(bossState(instanceId,IcecrownGunship::kBossDeathwhisper)==kLocalBossDone&&bossState(instanceId,IcecrownGunship::kBossGunship)!=kLocalBossDone)
        icecrownSpawnGunship(instanceId);
}
void icecrownCitadelBossState(uint32_t instanceId,uint32_t bossId,uint8_t state) {
    if(bossId==IcecrownCitadelInstance::kBossMarrowgar&&state==kLocalBossDone)icecrownCitadelRollWeekly(instanceId); // 4.1636
    if(bossId==IcecrownCitadelInstance::kBossLichKing&&state==kLocalBossDone)icecrownCitadelSummonQuestGivers(instanceId);
    if(bossId==IcecrownGunship::kBossDeathwhisper&&state==kLocalBossDone)icecrownSpawnGunship(instanceId); // P16
    if(bossId==IcecrownGunship::kBossGunship&&state==kLocalBossFail)icecrownGunshipRespawnMs[instanceId]=30000; // EVENT_RESPAWN_GUNSHIP, 30s
}
// ---------------------------------------------------------------- P16 the Icecrown Gunship Battle's transports
/// instance_icecrown_citadel's gunship parts. SpawnGunship (Lady Deathwhisper DONE; OnPlayerEnter with Deathwhisper DONE and
/// the gunship battle not DONE; EVENT_RESPAWN_GUNSHIP 30 s after the battle's FAIL): with no players' gunship yet the battle
/// is set NOT_STARTED and the team's ship created - The Skybreaker (201580) for the Alliance, Orgrim's Hammer (201812) for the
/// Horde - by TransportMgr::CreateTransport; OnGameObjectRemove forgets it. ProcessEvent of the hulls' TaxiPathNode events:
/// EVENT_PLAYERS_GUNSHIP_SPAWN (22663), _COMBAT (22664) and EVENT_ENEMY_GUNSHIP_COMBAT (22860) stop the hull
/// (EnableMovement(false)), EVENT_PLAYERS_GUNSHIP_SAURFANG (22665) too, EVENT_ENEMY_GUNSHIP_DESPAWN (22861) removes the enemy
/// ship (and its non-static passengers) once the battle is DONE.
/// 22665 also runs RemoveBackPack (the Goblin Rocket Packs, below); 22860 and 22665 reach the players' captain's DoAction
/// (ACTION_ENEMY_GUNSHIP_TALK, ACTION_EXIT_SHIP: PortIgbCaptain). DEVIATION: setActive is a grid-loading flag the realm does not have.
struct IcecrownGunship {
    enum : uint32_t { kBossDeathwhisper=1, kBossGunship=2, kSkybreakerA=201580, kOrgrimsHammerA=201581, kSkybreakerH=201811,
                      kOrgrimsHammerH=201812, kEventPlayersSpawn=22663, kEventPlayersCombat=22664, kEventPlayersSaurfang=22665,
                      kEventEnemyCombat=22860, kEventEnemyDespawn=22861 };
};
std::map<uint32_t,uint32_t> icecrownGunshipRespawnMs; // instance -> EVENT_RESPAWN_GUNSHIP's remaining time
uint32_t icecrownPlayersGunshipEntry(uint32_t instanceId) {
    const auto team=icecrownCitadelTeams.find(instanceId);
    return team!=icecrownCitadelTeams.end()&&team->second==1?IcecrownGunship::kOrgrimsHammerH:IcecrownGunship::kSkybreakerA;
}
void icecrownSpawnGunship(uint32_t instanceId) {
    using G=IcecrownGunship;
    const uint32_t entry=icecrownPlayersGunshipEntry(instanceId);
    // `!GunshipGUID && instance->HavePlayers()`
    if(motionTransport(instanceId,entry)||std::count(motionTransportRemovals.begin(),motionTransportRemovals.end(),std::make_pair(instanceId,entry)))return;
    if(std::none_of(instancePortPlayers().begin(),instancePortPlayers().end(),[&](const auto* p){
        return p&&p->mapId==IcecrownCitadelInstance::kMap&&p->instanceId==instanceId;}))return;
    setBossState(instanceId,G::kBossGunship,kLocalBossNotStarted);
    createMotionTransport(entry,IcecrownCitadelInstance::kMap,instanceId);
}
/// P16 `source->FindNearestCreature(team == HORDE ? Saurfang : Muradin, 200)->AI()->DoAction(action)` - the players' captain,
/// within 200 yd of the hull that sent the event.
void icecrownCaptainAction(uint32_t instanceId,uint32_t transport,int32_t action) {
    const auto* t=motionTransport(instanceId,transport);if(!t)return;
    const uint32_t captain=icecrownPlayersGunshipEntry(instanceId)==IcecrownGunship::kOrgrimsHammerH?36939u:36948u;
    LocalRealmNpc* best=nullptr;float bestD=200.f*200.f;
    for(auto& m:npcs)if(m.entry==captain&&m.instanceId==instanceId&&!m.dead){const float d=distance2(m.x,m.y,m.z,t->x,t->y,t->z);if(d<=bestD){bestD=d;best=&m;}}
    if(best)if(auto* ai=bindAI(*best,instancePortPlayers()))ai->doAction(action);
}
void icecrownGunshipProcessEvent(uint32_t instanceId,uint32_t entry,uint32_t eventId) {
    using G=IcecrownGunship;
    switch(eventId) {
        case G::kEventEnemyDespawn:
            if(bossState(instanceId,G::kBossGunship)==kLocalBossDone)removeMotionTransport(instanceId,entry);
            break;
        case G::kEventEnemyCombat:
            icecrownCaptainAction(instanceId,entry,-369390); // the captain's ACTION_ENEMY_GUNSHIP_TALK
            [[fallthrough]];
        case G::kEventPlayersSpawn: case G::kEventPlayersCombat:
            enableMotionTransport(instanceId,entry,false);
            break;
        case G::kEventPlayersSaurfang:
            enableMotionTransport(instanceId,entry,false);
            icecrownRemoveBackPack(instanceId); // "After movement is stopped remove the backpack"
            icecrownCaptainAction(instanceId,entry,-369391); // ACTION_EXIT_SHIP
            break;
        default: break;
    }
}
/// P16 the battle's end (PortIgbGunship::onDeath, local_boss_ports_igb.inc): the cannons whose vehicle kit is gone, the
/// Check for Players auras running (an instance in the set), the 8 s ResetEncounterEvent of a wipe, and the Gunship Hulls'
/// Explosion auras - 72137 on victory (18 s) / 72134 on a wipe (8 s), PERIODIC_TRIGGER_SPELL every 250 ms of which
/// spell_igb_explosion_main_aura keeps one tick in four (a random phase per hull): spell_igb_explosion's one random target
/// on the hull's own transport - 70444 (2625-4375 fire within 12 yd, conditions: the enemy mages, riflemen, mortar soldiers,
/// battle-mages, axethrowers, rocketeers) / 70443 (7500-12500 fire, conditions: players).
/// DEVIATION: "on the hull's transport" for a character is within 50 yd of the hull (the realm keeps no passenger set).
std::set<uint64_t> igbCannonsRemoved;
std::map<uint32_t,uint32_t> icecrownGunshipCheckForPlayers; // instance -> the Check for Players aura's elapsed ms
std::map<uint32_t,uint32_t> icecrownGunshipResetMs;
struct IcecrownGunshipExplosion { uint32_t instanceId=0,transport=0,remainingMs=0,elapsedMs=0; bool victory=false; std::vector<std::pair<uint64_t,uint8_t>> hulls; };
std::vector<IcecrownGunshipExplosion> icecrownGunshipExplosions;
void icecrownGunshipExplode(uint32_t instanceId,uint32_t transport,bool victory) {
    IcecrownGunshipExplosion e;e.instanceId=instanceId;e.transport=transport;e.victory=victory;e.remainingMs=victory?18000:8000;
    for(const auto& m:npcs)if(m.entry==37547u&&m.instanceId==instanceId&&m.deckTransportEntry==transport&&!m.dead)
        e.hulls.emplace_back(m.guid,uint8_t(smartRoll(0,3)));
    if(!e.hulls.empty()&&icecrownGunshipExplosions.size()<8)icecrownGunshipExplosions.push_back(std::move(e));
}
/// P16 Transport::CalculatePassengerPosition / CalculatePassengerOffset of an instance hull (its AzerothCore orientation).
bool deckToWorld(uint32_t instanceId,uint32_t transport,float lx,float ly,float lz,float lo,float& x,float& y,float& z,float& o) {
    const auto* t=motionTransport(instanceId,transport);if(!t)return false;
    const float c=std::cos(t->orientation),s=std::sin(t->orientation);
    x=t->x+c*lx-s*ly;y=t->y+s*lx+c*ly;z=t->z+lz;o=std::remainder(lo+t->orientation,6.28318530718f);if(o<0)o+=6.28318530718f;
    return true;
}
/// P16 Transport::AddPassenger of a creature standing on the hull (a summon on the deck): its hull-local place and home.
void deckBoard(LocalRealmNpc& m,uint32_t transport) {
    const auto* t=motionTransport(m.instanceId,transport);if(!t)return;
    const float c=std::cos(t->orientation),s=std::sin(t->orientation),dx=m.x-t->x,dy=m.y-t->y;
    m.deckTransportEntry=transport;m.deckX=c*dx+s*dy;m.deckY=-s*dx+c*dy;m.deckZ=m.z-t->z;
    m.deckOrientation=std::remainder(m.orientation-t->orientation,6.28318530718f);
}
/// P16 Check for Players (70332, cast by the players' ship creature when the battle starts): every 5 s 70331 counts the
/// instance's characters - none runs the ship's JustDied (TriggerWipe) - and a character more than 10 yd below the ship
/// creature casts Gunship Fall Teleport (67335): onto the players' gunship, 21 yd (Alliance) / 36 yd (Horde) above it.
void icecrownGunshipCheckTick(uint32_t elapsedMs) {
    const auto& players=instancePortPlayers();
    std::vector<uint32_t> wiped;
    for(auto& [instanceId,ms]:icecrownGunshipCheckForPlayers) {
        const uint32_t before=ms/5000;ms+=elapsedMs;
        if(ms/5000==before)continue;
        const bool horde=icecrownPlayersGunshipEntry(instanceId)==IcecrownGunship::kOrgrimsHammerH;
        LocalRealmNpc* ship=nullptr;
        for(auto& m:npcs)if(m.entry==(horde?37215u:37540u)&&m.instanceId==instanceId&&!m.dead){ship=&m;break;}
        if(!ship)continue;
        size_t count=0;
        for(auto* p:players)if(p&&p->mapId==IcecrownCitadelInstance::kMap&&p->instanceId==instanceId) {
            ++count;
            if(p->z<ship->z-10.f) {
                float x,y,z,o;
                if(deckToWorld(instanceId,icecrownPlayersGunshipEntry(instanceId),0.f,0.f,horde?36.f:21.f,0.f,x,y,z,o))uld5TeleportPlayer(*p,x,y,z,p->orientation);
            }
        }
        if(!count)wiped.push_back(ship->guid);
    }
    for(const auto guid:wiped)if(auto* ship=npc(guid))if(auto* ai=bindAI(*ship,players))ai->justDied(0);
}
/// P16 the crews' hand-ported spells (PortIgbCrew, local_boss_ports_igb.inc). Burning Pitch's landing: 8000 fire on the
/// players' ship creature (70383 / 70374, its conditions) and the hull's 69660 zone (2500 fire a second within 5 yd, 3 s).
/// Below Zero's hit (spell_igb_below_zero): every cannon of the instance stunned 15 min, heat 0, riders ejected. Rocket
/// Artillery: 69679's 5 s cast and its missile (16.5 yd/s) at the chosen character's spot, then 69680 (6300-7700 fire within
/// 4 yd) and 5000 Burning Pitch on the players' ship.
struct IcecrownPitchZone { uint64_t source=0; uint32_t instanceId=0,mapId=0,remainingMs=0,tickMs=0; float x=0,y=0,z=0; };
std::vector<IcecrownPitchZone> icecrownPitchZones;
struct IcecrownArtillery { uint64_t caster=0; uint32_t instanceId=0,remainingMs=0; float x=0,y=0,z=0; };
std::vector<IcecrownArtillery> icecrownArtillery;
std::map<uint64_t,uint32_t> igbCannonsFrozen; // cannon -> Below Zero's remaining ms
void icecrownDamagePlayersShip(LocalRealmNpc& source,uint32_t spell,uint32_t amount) {
    const bool horde=icecrownPlayersGunshipEntry(source.instanceId)==IcecrownGunship::kOrgrimsHammerH;
    for(auto& m:npcs)if(m.entry==(horde?37215u:37540u)&&m.instanceId==source.instanceId&&!m.dead) {
        damageNpcByNpc(m,source,amount,LocalMeleeOutcome::Hit,instancePortPlayers(),spell,4,true);break;}
}
void icecrownBurningPitch(LocalRealmNpc& caster,uint64_t hullGuid) {
    const bool horde=icecrownPlayersGunshipEntry(caster.instanceId)==IcecrownGunship::kOrgrimsHammerH;
    icecrownDamagePlayersShip(caster,horde?70383u:70374u,8000);
    if(const auto* hull=npc(hullGuid);hull&&!hull->dead&&icecrownPitchZones.size()<32)
        icecrownPitchZones.push_back({hullGuid,hull->instanceId,hull->mapId,3000,0,hull->x,hull->y,hull->z});
}
void icecrownBelowZero(uint32_t instanceId) {
    for(auto& m:npcs)if((m.entry==36838u||m.entry==36839u)&&m.instanceId==instanceId&&!m.dead) {
        igbCannonsFrozen[m.guid]=900000;m.vehiclePower=0;
        if(std::any_of(instancePortPlayers().begin(),instancePortPlayers().end(),[&](const auto* p){return p&&p->vehicleGuid==m.guid;}))
            pendingVehicleEjects.push_back(m.guid); // SPELL_EJECT_ALL_PASSENGERS
    }
}
void icecrownRocketArtillery(LocalRealmNpc& caster) {
    std::vector<LocalRealmPlayer*> pool;
    for(auto* p:instancePortPlayers()) {
        if(!p||p->dead||p->mapId!=caster.mapId||p->instanceId!=caster.instanceId||p->z>478.f)continue;
        // IgbArtilleryCheck: on the players' gunship - the nearer ship creature within 70 yd
        const LocalRealmNpc* best=nullptr;float bestD=70.f*70.f;
        for(const auto& m:npcs)if((m.entry==37540u||m.entry==37215u)&&!m.dead&&m.instanceId==caster.instanceId)
            if(const float d=distance2(m.x,m.y,m.z,p->x,p->y,p->z);d<bestD){bestD=d;best=&m;}
        if(best&&best->deckTransportEntry==icecrownPlayersGunshipEntry(caster.instanceId))pool.push_back(p);
    }
    if(pool.empty()||icecrownArtillery.size()>=32)return;
    const auto* target=pool[smartRoll(0,uint32_t(pool.size()-1))];
    const float flight=std::sqrt(distance2(caster.x,caster.y,caster.z,target->x,target->y,target->z))/16.5f;
    icecrownArtillery.push_back({caster.guid,caster.instanceId,uint32_t(5000+flight*1000.f),target->x,target->y,target->z});
}
void icecrownGunshipEndTick(uint32_t elapsedMs) {
    const auto& players=instancePortPlayers();
    icecrownGunshipCheckTick(elapsedMs);
    for(auto it=igbCannonsFrozen.begin();it!=igbCannonsFrozen.end();){if(it->second>elapsedMs){it->second-=elapsedMs;++it;}else it=igbCannonsFrozen.erase(it);}
    for(auto& z:icecrownPitchZones) {
        const uint32_t run=std::min(elapsedMs,z.remainingMs);
        for(z.tickMs+=run;z.tickMs>=1000;z.tickMs-=1000)if(auto* src=npc(z.source)) // 69660's PERIODIC_DAMAGE each second
            for(auto* p:players)if(p&&!p->dead&&p->instanceId==z.instanceId&&p->mapId==z.mapId&&distance2(p->x,p->y,p->z,z.x,z.y,z.z)<=5.f*5.f)
                npcAuraDamage(*src,*p,69660,4,2500,players,false);
        z.remainingMs-=run;
    }
    std::erase_if(icecrownPitchZones,[](const auto& z){return !z.remainingMs;});
    std::vector<IcecrownArtillery> landed;
    for(auto& a:icecrownArtillery){if(a.remainingMs<=elapsedMs){landed.push_back(a);a.remainingMs=0;}else a.remainingMs-=elapsedMs;}
    std::erase_if(icecrownArtillery,[](const auto& a){return !a.remainingMs;});
    for(const auto& a:landed)if(auto* caster=npc(a.caster);caster&&!caster->dead) {
        for(auto* p:players)if(p&&!p->dead&&p->instanceId==a.instanceId&&p->mapId==caster->mapId&&distance2(p->x,p->y,p->z,a.x,a.y,a.z)<=4.f*4.f)
            npcAuraDamage(*caster,*p,69680,4,smartRoll(6300,7700),players,false);
        icecrownDamagePlayersShip(*caster,icecrownPlayersGunshipEntry(a.instanceId)==IcecrownGunship::kOrgrimsHammerH?70383u:70374u,5000);
    }
    for(auto& e:icecrownGunshipExplosions) {
        const uint32_t run=std::min(elapsedMs,e.remainingMs);
        const uint32_t from=e.elapsedMs/250;e.elapsedMs+=run;e.remainingMs-=run;
        for(uint32_t tick=from+1;tick<=e.elapsedMs/250;++tick)for(const auto& [hullGuid,phase]:e.hulls) {
            if(tick%4!=phase)continue;
            auto* hull=npc(hullGuid);if(!hull||hull->dead)continue;
            if(e.victory) {
                static constexpr uint32_t kTargets[6]={37116,36969,36978,37117,36968,36982};
                std::vector<LocalRealmNpc*> pool;
                for(auto& m:npcs)if(!m.dead&&m.health&&m.instanceId==e.instanceId&&m.deckTransportEntry==e.transport&&
                    std::find(std::begin(kTargets),std::end(kTargets),m.entry)!=std::end(kTargets)&&distance2(m.x,m.y,m.z,hull->x,hull->y,hull->z)<=12.f*12.f)pool.push_back(&m);
                if(!pool.empty()) {
                    auto* victim=pool[smartRoll(0,uint32_t(pool.size()-1))];
                    damageNpcByNpc(*victim,*hull,smartRoll(2625,4375),LocalMeleeOutcome::Hit,players,70444,4,true);
                }
            } else {
                std::vector<LocalRealmPlayer*> pool;
                for(auto* p:players)if(p&&!p->dead&&p->instanceId==e.instanceId&&p->mapId==hull->mapId&&distance2(p->x,p->y,p->z,hull->x,hull->y,hull->z)<=50.f*50.f)pool.push_back(p);
                if(!pool.empty())npcAuraDamage(*hull,*pool[smartRoll(0,uint32_t(pool.size()-1))],70443,4,smartRoll(7500,12500),players,false);
            }
        }
    }
    std::erase_if(icecrownGunshipExplosions,[](const auto& e){return !e.remainingMs;});
    for(auto it=icecrownGunshipResetMs.begin();it!=icecrownGunshipResetMs.end();) {
        if(it->second>elapsedMs){it->second-=elapsedMs;++it;continue;}
        const uint32_t instanceId=it->first;it=icecrownGunshipResetMs.erase(it);
        // ResetEncounterEvent: SPELL_TELEPORT_PLAYERS_ON_RESET_A / _H on the instance's characters, both ships removed.
        const bool horde=icecrownPlayersGunshipEntry(instanceId)==IcecrownGunship::kOrgrimsHammerH;
        static constexpr float kResetA[4]={-437.078f,2390.1f,191.233f,1.5708f},kResetH[4]={-437.447f,2032.51f,191.234f,4.73831f};
        const float* at=horde?kResetH:kResetA;
        for(auto* p:players)if(p&&p->mapId==IcecrownCitadelInstance::kMap&&p->instanceId==instanceId)uld5TeleportPlayer(*p,at[0],at[1],at[2],at[3]);
        removeMotionTransport(instanceId,icecrownPlayersGunshipEntry(instanceId));
        removeMotionTransport(instanceId,horde?IcecrownGunship::kSkybreakerH:IcecrownGunship::kOrgrimsHammerA);
        std::erase_if(igbCannonsRemoved,[&](uint64_t guid){return uint32_t((guid>>32)&0xffff)==instanceId;});
        std::erase_if(igbCannonsFrozen,[&](const auto& f){return uint32_t((f.first>>32)&0xffff)==instanceId;});
    }
}
void icecrownGunshipUpdate(uint32_t elapsedMs) {
    icecrownGunshipEndTick(elapsedMs);
    for(auto it=icecrownGunshipRespawnMs.begin();it!=icecrownGunshipRespawnMs.end();) {
        if(it->second>elapsedMs){it->second-=elapsedMs;++it;continue;}
        const uint32_t instanceId=it->first;it=icecrownGunshipRespawnMs.erase(it);
        icecrownSpawnGunship(instanceId);
    }
}
/// P16 the Goblin Rocket Pack (49278, Zafod Boombox's gift). Its use is Rocket Pack (68645), which conditions (17/68645:
/// CONDITION_AURA 70348) allow only under Rocket Pack Useable - Zafod's APPLY_AREA_AURA_FRIEND within 200 yd, on characters
/// while the gunship battle is not DONE (spell_igb_rocket_pack_useable_aura::CheckAreaTarget). Its PULL_TOWARDS_DEST at the
/// clicked point (MiscValue 135: speedXY 13.5, speedZ = distance / speedXY * 0.5 * gravity - MoveJump, the arc the
/// character's client flies here from SMSG_MOVE_KNOCK_BACK toward the point with the same speeds) and the linked Rocket Pack
/// aura (68721, spell_linked_spell): its 200 ms periodic removes it once the jump has landed, and the removal
/// (spell_igb_rocket_pack_aura) casts Rocket Pack 69193 for 2 * (1000 + ticks * 200) fire on the enemies within 8 yd and
/// Rocket Burst 69192. Recovery 1 s, range 40 yd (SpellRange 5). RemoveBackPack (EVENT_PLAYERS_GUNSHIP_SAURFANG) destroys
/// the packs of the instance's characters.
/// DEVIATIONS: the item's use takes the selected unit's position when the client sends no point (the local item bar has no
/// targeting circle); Rocket Burst's melee slow, the aura's SAFE_FALL and Zafod's "rocket pack active / disabled" addon lines
/// are not carried; the fire damage reads no resistance.
struct IgbRocketFlight { uint64_t player=0; uint32_t elapsedMs=0,flightMs=0,mapId=0,instanceId=0; };
std::vector<IgbRocketFlight> igbRocketFlights;
std::map<uint64_t,int64_t> igbRocketCooldowns; // player -> authority ms the pack is ready again
static constexpr uint32_t kIgbRocketPackItem=49278;
bool igbRocketPackUsable(const LocalRealmPlayer& p) {
    if(p.mapId!=IcecrownCitadelInstance::kMap||!p.instanceId||p.dead||bossState(p.instanceId,IcecrownGunship::kBossGunship)==kLocalBossDone)return false;
    return std::any_of(npcs.begin(),npcs.end(),[&](const auto& z){
        return z.entry==37184u&&!z.dead&&z.health&&!z.npcDespawned&&z.mapId==p.mapId&&z.instanceId==p.instanceId&&
               distance2(z.x,z.y,z.z,p.x,p.y,p.z)<=200.f*200.f;});
}
bool igbRocketPackUse(LocalRealmPlayer& p,float dx,float dy,float dz,std::string& why) {
    if(!totalItem(p,kIgbRocketPackItem)){why="Item is not in your inventory";return false;}
    if(p.dead||p.castingSpellId||p.flight.active||p.transportEntry||p.vehicleGuid){why="Cannot use that now";return false;}
    if(!igbRocketPackUsable(p)){why="Requires Rocket Pack Useable";return false;}
    const int64_t nowMs=int64_t(authorityClockMs);
    if(const auto cd=igbRocketCooldowns.find(p.guid);cd!=igbRocketCooldowns.end()&&cd->second>nowMs){why="Item is not ready yet";return false;}
    if(!std::isfinite(dx)||!std::isfinite(dy)||!std::isfinite(dz)||distance2(p.x,p.y,p.z,dx,dy,dz)>40.f*40.f){why="Out of range";return false;}
    if(std::any_of(igbRocketFlights.begin(),igbRocketFlights.end(),[&](const auto& f){return f.player==p.guid;})){why="Cannot use that now";return false;}
    constexpr float speedXY=135*0.1f,gravity=19.29110527038574f;
    const float dist=std::sqrt(distance2(p.x,p.y,p.z,dx,dy,dz)),dist2d=std::hypot(dx-p.x,dy-p.y);
    p.knockbackCos=dist2d>0.01f?(dx-p.x)/dist2d:std::cos(p.orientation);p.knockbackSin=dist2d>0.01f?(dy-p.y)/dist2d:std::sin(p.orientation);
    p.knockbackSpeedXY=speedXY;p.knockbackSpeedZ=std::min(1000.f,dist/speedXY*0.5f*gravity);
    ++p.knockbackSequence;if(!p.knockbackSequence)p.knockbackSequence=1;
    igbRocketCooldowns[p.guid]=nowMs+1000;
    if(igbRocketFlights.size()<64)igbRocketFlights.push_back({p.guid,0,uint32_t(dist2d/speedXY*1000.f),p.mapId,p.instanceId});
    LOG_INFO("[LOCAL_IGB] rocket pack player=",p.guid," dist=",dist," flightMs=",uint32_t(dist2d/speedXY*1000.f));
    return true;
}
bool igbRocketPackTick(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    if(igbRocketFlights.empty())return false;
    std::vector<IgbRocketFlight> landed;
    for(auto& f:igbRocketFlights) {
        // The periodic dummy every 200 ms: Finalized() once the jump's spline has run its course.
        const uint32_t before=f.elapsedMs/200;f.elapsedMs+=elapsedMs;
        if(f.elapsedMs/200>before&&f.elapsedMs>=f.flightMs)landed.push_back(f);
    }
    std::erase_if(igbRocketFlights,[&](const auto& f){return std::any_of(landed.begin(),landed.end(),[&](const auto& l){return l.player==f.player;});});
    for(const auto& f:landed) {
        auto* p=player(f.player,players);
        if(!p||p->dead||p->mapId!=f.mapId||p->instanceId!=f.instanceId)continue;
        const uint32_t ticks=f.elapsedMs/200,damage=2u*(1000u+ticks*200u);
        std::vector<uint64_t> enemies;
        for(const auto& m:npcs)if(!m.dead&&m.health&&!m.npcDespawned&&!m.npcUnsummoned&&m.mapId==p->mapId&&m.instanceId==p->instanceId&&
            !m.vehicleId&&!m.transportEntry&&npcCanAttack(*p,m)&&distance2(m.x,m.y,m.z,p->x,p->y,p->z)<=8.f*8.f)enemies.push_back(m.guid);
        std::sort(enemies.begin(),enemies.end());
        for(const auto guid:enemies)if(auto* m=npc(guid);m&&!m->dead)damageNpc(*m,*p,damage,players,false,69193);
        LOG_INFO("[LOCAL_IGB] rocket pack landed player=",p->guid," ticks=",ticks," damage=",damage," enemies=",enemies.size());
    }
    return true;
}
/// RemoveBackPack: DestroyItemCount of every Goblin Rocket Pack of the instance's characters.
void icecrownRemoveBackPack(uint32_t instanceId) {
    for(auto* p:instancePortPlayers())if(p&&p->mapId==IcecrownCitadelInstance::kMap&&p->instanceId==instanceId)
        if(const uint32_t n=totalItem(*p,kIgbRocketPackItem)){removeItem(*p,kIgbRocketPackItem,n);questStatus(*p,*content);}
}
/// P16 instance_icecrown_citadel's GetCreatureEntry for the gunships' crews (`row` a creature of the transport map, in
/// hull-local coordinates): the Horde cannons, Orgrim's Hammer crew and Sky-Reaver Korm Blackscar not for an Alliance
/// instance; the Alliance cannons, Skybreaker deckhands and High Captain Justin Bartlett not for a Horde one; Zafod Boombox
/// only on the team's own ship (The Skybreaker's transport map for the Alliance); Muradin Bronzebeard (IGB) only his
/// copy at posX > 10 for the Alliance, < 10 for the Horde.
uint32_t icecrownCitadelCreatureEntry(uint32_t instanceId,const LocalNpcSpawn& row) {
    const auto team=icecrownCitadelTeams.find(instanceId);
    const bool alliance=team==icecrownCitadelTeams.end()||team->second==0;
    switch(row.entry) {
        case 36839: case 36971: case 37833: return alliance?0u:row.entry; // NPC_HORDE_GUNSHIP_CANNON, ORGRIMS_HAMMER_CREW, SKY_REAVER_KORM_BLACKSCAR
        case 36838: case 36970: case 37182: return alliance?row.entry:0u; // NPC_ALLIANCE_GUNSHIP_CANNON, SKYBREAKER_DECKHAND, HIGH_CAPTAIN_JUSTIN_BARTLETT
        case 37184: { // NPC_ZAFOD_BOOMBOX: GO_THE_SKYBREAKER_A's moTransport.mapID (672)
            const auto* skybreaker=travel.motionTemplate(IcecrownGunship::kSkybreakerA);
            const bool onSkybreaker=skybreaker&&row.mapId==skybreaker->crewMapId;
            return (alliance&&onSkybreaker)||(!alliance&&!onSkybreaker)?row.entry:0u;
        }
        case 36948: return (alliance&&row.x>10.0f)||(!alliance&&row.x<10.0f)?row.entry:0u; // NPC_IGB_MURADIN_BRONZEBEARD
        default: return row.entry;
    }
}
/// P16 InstanceScript::GetCreatureEntry (Creature::LoadCreatureFromDB in an instance): 0 keeps the spawn away.
uint32_t instanceCreatureEntry(uint32_t mapId,uint32_t instanceId,const LocalNpcSpawn& row) {
    if(!instanceId||!localInstancePort(mapId))return row.entry;
    if(mapId==IcecrownCitadelInstance::kMap)return icecrownCitadelCreatureEntry(instanceId,row);
    return row.entry;
}
/// P16 GameObject::EventInform -> the instance's ZoneScript::ProcessEvent for a motion transport's TaxiPathNode event.
void motionTransportEvent(uint32_t instanceId,uint32_t entry,uint32_t eventId,const std::vector<LocalRealmPlayer*>&) {
    const auto* t=motionTransport(instanceId,entry);
    if(!t||!localInstancePort(t->mapId))return;
    if(t->mapId==IcecrownCitadelInstance::kMap)icecrownGunshipProcessEvent(instanceId,entry,eventId);
}

// ---------------------------------------------------------------- P15 Magisters' Terrace
// port-instance 585 instance_magisters_terrace EasternKingdoms/MagistersTerrace/instance_magisters_terrace.cpp
/// P15 instance_magisters_terrace's ProcessEvent (instance_magisters_terrace.cpp:80-93): EVENT_SPAWN_KALECGOS (16547, the
/// Scrying Orb 187578's GAMEOBJECT_TYPE_CAMERA eventID: GameObject::Use -> EventInform -> the zone script's ProcessEvent)
/// with no DATA_KALECGOS creature and none scheduled schedules, 1 min later, Kalecgos (24844) at KalecgosSpawnPos
/// (164.3747, -397.1197, 2.151798, 1.66219; instance->SummonCreature: TEMPSUMMON_MANUAL_DESPAWN) flying path 248440 once
/// (MoveWaypoint(PATH_KALECGOS_FLIGHT, false)) with his SAY_KALECGOS_SPAWN (0). His point-6 rows are PortKalecgosFelmyst's
/// (local_boss_ports_swp3.inc). GetCreature(DATA_KALECGOS) is the summoned creature while it is in the instance, also after
/// his UPDATE_TEMPLATE to 24848 (ObjectData is stored at OnCreatureCreate by the entry then, and kept).
/// Deviations: the camera's cinematic (164) is not played; the summon and its schedule are kept by the running session.
struct MagistersTerraceInstance {
    enum : uint32_t { kMap=585, kEventSpawnKalecgos=16547, kKalecgos=24844, kPathKalecgosFlight=248440, kSpawnDelayMs=60000 };
    static constexpr float kKalecgosSpawnPos[4]={164.3747f,-397.1197f,2.151798f,1.66219f};
};
struct MagistersTerraceState { uint64_t kalecgos=0; uint32_t spawnMs=0; };
std::unordered_map<uint32_t,MagistersTerraceState> magistersTerraceStates;
void magistersTerraceProcessEvent(uint32_t instanceId,uint32_t eventId) {
    if(eventId!=MagistersTerraceInstance::kEventSpawnKalecgos)return;
    auto& st=magistersTerraceStates[instanceId];
    const auto* k=st.kalecgos?npc(st.kalecgos):nullptr;
    if((k&&!k->npcDespawned&&!k->npcUnsummoned)||st.spawnMs)return; // GetCreature(DATA_KALECGOS) / IsGroupScheduled
    st.spawnMs=MagistersTerraceInstance::kSpawnDelayMs;
    LOG_INFO("[LOCAL_INSTANCE_PORT] magisters terrace kalecgos scheduled instance=",instanceId);
}
void magistersTerraceUpdate(uint32_t elapsedMs) {
    for(auto& [instanceId,st]:magistersTerraceStates) {
        if(!st.spawnMs)continue;
        if(st.spawnMs>elapsedMs){st.spawnMs-=elapsedMs;continue;}
        st.spawnMs=0;
        const auto& at=MagistersTerraceInstance::kKalecgosSpawnPos;
        auto* k=npcSummonAt(MagistersTerraceInstance::kMap,instanceId,0,MagistersTerraceInstance::kKalecgos,at[0],at[1],at[2],at[3],
                            kLocalSummonManual,0,0,instancePortPlayers());
        if(!k)continue;
        st.kalecgos=k->guid;
        npcPatrolStart(*k,MagistersTerraceInstance::kPathKalecgosFlight,false,0);
        if(auto* ai=ensureCreatureAI(*k,instancePortPlayers()))ai->talk(0);
        LOG_INFO("[LOCAL_INSTANCE_PORT] magisters terrace kalecgos summoned instance=",instanceId);
    }
}

// ---------------------------------------------------------------- Blackrock Spire
// port-instance 229 instance_blackrock_spire EasternKingdoms/BlackrockMountain/BlackrockSpire/instance_blackrock_spire.cpp
/// 4.1472 instance_blackrock_spire's Dragonspire Hall and Pyroguard Emberseer parts. at_dragonspire_hall (2046) - with
/// DATA_DRAGONSPIRE_ROOM not DONE - stores, 1 s later, the Blackhand Dreadweavers, Summoners and Veterans within 15 yd of each
/// of the seven hall runes, then every 3 s a lit rune whose creatures are all dead goes out (its DATA_HALL_RUNE_n DONE); the
/// seven out make the room DONE and open Emberseer's two entrance doors. The Blackrock Altar's ritual event (4884,
/// ProcessEvent) starts Emberseer (SetData(1, 1)) while he is NOT_STARTED. A character entering puts the objects as
/// OnGameObjectCreate does: the first entrance door open only with the room DONE (both then), the exit door open and Emberseer's runes out with
/// Emberseer DONE, a hall rune out with its state DONE. P16 Solakar's waves (below); Urok's challenge (4.1689, below). The
/// other parts of the script are not this port's.
struct BlackrockSpireInstance {
    enum : uint32_t { kMap=229, kBossEmberseer=9, kBossDragonspireRoom=15, kBossHallRune1=16, kEventEmberseer=4884,
                      kEmberseer=9816, kDoorIn=175244, kDoors=175705, kDoorOut=175153 };
    static constexpr uint32_t kHallRunes[7]={175197,175199,175195,175200,175198,175196,175194};
    static constexpr uint32_t kEmberseerRunes[7]={175266,175267,175268,175269,175270,175271,175272};
    static constexpr uint32_t kDragonspireMobs[3]={9817,9818,9819};
};
struct BlackrockSpireState { uint32_t storeMs=0,checkMs=0; std::array<std::vector<uint64_t>,7> runeMobs;
    bool urokRunning=false; uint32_t urokMs=0; size_t urokStep=0; std::vector<uint64_t> urokMobs; // 4.1689 Urok's challenge
    uint32_t solakarState=0,solakarWave=0,solakarMs=0; std::vector<uint64_t> solakarSummons; }; // P16 Solakar's waves
/// P16 Solakar Flamewreath's event (instance_blackrock_spire.cpp:342-361, 402-419, 519-526; go_father_flame :714-729).
/// Father Flame (175245, a chest) looted - GO_ACTIVATED, go_father_flame::OnStateChanged - with DATA_SOLAKAR_FLAMEWREATH
/// (23) neither IN_PROGRESS nor DONE: SetData(23, IN_PROGRESS). SetData(23, IN_PROGRESS) while the state is NOT_STARTED
/// schedules EVENT_SOLAKAR_WAVE at 0.5 s; each wave (TIMER_SOLAKAR_WAVE 30 s apart, waves 0-4 of MAX_WAVE_COUNT 5) summons a
/// Rookery Guardian (10258) at SolakarPosLeft and a Rookery Hatcher (10683) at SolakarPosRight - the first wave's hatcher says
/// SAY_SOLAKAR_FIRST_HATCHER (0) - and wave 5 Solakar (10264) at SolakarPosBoss (Map::SummonCreature: TEMPSUMMON_MANUAL_DESPAWN).
/// SetData(23, FAIL) (Solakar 10 s out of combat, PortSolakarFlamewreath) despawns the summons, resets the wave count and calls
/// SetData(23, NOT_STARTED); then the state is stored as given (FAIL - so, as in the reference, the event does not start again:
/// IN_PROGRESS schedules only from NOT_STARTED). DONE (Solakar's death) only stores the state. The state is the script's member
/// (SolakarState), not saved. Deviation: npc_rookery_hatcher (the eggs it hatches, the whelps it calls) is not ported - the
/// hatchers fight as plain creatures.
static constexpr uint32_t kBrsDataSolakar=23, kBrsGoFatherFlame=175245, kBrsRookeryGuardian=10258, kBrsRookeryHatcher=10683, kBrsSolakar=10264,
                          kBrsSolakarWaves=5, kBrsSolakarWaveMs=30000;
void blackrockSpireSolakarSummon(uint32_t instanceId,BlackrockSpireState& st,uint32_t number) {
    const auto map=BlackrockSpireInstance::kMap;const float o=3.f*float(M_PI)/2.f;
    if(number<kBrsSolakarWaves) {
        if(auto* m=npcSummonAt(map,instanceId,0,kBrsRookeryGuardian,78.f,-280.f,93.f,o,kLocalSummonManual,0,0,instancePortPlayers()))st.solakarSummons.push_back(m->guid);
        if(auto* m=npcSummonAt(map,instanceId,0,kBrsRookeryHatcher,84.f,-280.f,93.f,o,kLocalSummonManual,0,0,instancePortPlayers())) {
            st.solakarSummons.push_back(m->guid);
            if(number==0&&content->creatureText(kBrsRookeryHatcher,0))smartSpeak(m->guid,0,0,instancePortPlayers());
        }
    } else if(number==kBrsSolakarWaves) {
        if(auto* m=npcSummonAt(map,instanceId,0,kBrsSolakar,80.f,-280.f,93.f,o,kLocalSummonManual,0,0,instancePortPlayers()))st.solakarSummons.push_back(m->guid);
    }
    LOG_INFO("[LOCAL_INSTANCE_PORT] blackrock spire solakar wave=",number," instance=",instanceId);
}
void blackrockSpireSolakarSetData(uint32_t instanceId,uint32_t data) {
    auto& st=blackrockSpireStates[instanceId];
    if(data==kLocalBossInProgress){if(st.solakarState==kLocalBossNotStarted)st.solakarMs=500;}
    else if(data==kLocalBossFail) {
        for(const auto g:st.solakarSummons)if(auto* m=npc(g);m&&!m->npcUnsummoned)npcUnsummon(*m,instancePortPlayers());
        st.solakarSummons.clear();st.solakarWave=0;
        blackrockSpireSolakarSetData(instanceId,kLocalBossNotStarted);
    }
    st.solakarState=data;
}
void blackrockSpireFatherFlameActivated(uint32_t mapId,uint32_t instanceId,uint32_t entry) {
    if(mapId!=BlackrockSpireInstance::kMap||!instanceId||entry!=kBrsGoFatherFlame)return;
    const auto state=blackrockSpireStates[instanceId].solakarState;
    if(state==kLocalBossInProgress||state==kLocalBossDone)return;
    blackrockSpireSolakarSetData(instanceId,kLocalBossInProgress);
}
void blackrockSpireSolakarUpdate(uint32_t instanceId,BlackrockSpireState& st,uint32_t elapsedMs) {
    if(!st.solakarMs)return;
    if(st.solakarMs>elapsedMs){st.solakarMs-=elapsedMs;return;}
    st.solakarMs=0;
    blackrockSpireSolakarSummon(instanceId,st,st.solakarWave);
    if(st.solakarWave<kBrsSolakarWaves){st.solakarMs=kBrsSolakarWaveMs;++st.solakarWave;}
}
std::map<uint32_t,BlackrockSpireState> blackrockSpireStates;
/// 4.1689 Urok Doomhowl's challenge. Omokk's Head (12534) used at Urok's Tribute Pile (175621): its spell 16447 sends
/// EVENT_UROK_DOOMHOWL (4845, ProcessEvent: DATA_UROK_DOOMHOWL NOT_STARTED -> IN_PROGRESS, the pile's loot state
/// GO_JUST_DEACTIVATED) and hits the pile, whose SmartGameObjectAI SPELLHIT row summons the Challenge to Urok (175584) on it;
/// the challenge's script (timed list 17558400, the delays of its rows added up) places six Ogre Coup Summoning Circles
/// (175571, despawning after 120 s) and then the Urok Enforcers (10601) and Ogre Magi (10602) at the circles - 3 at 2.5 s,
/// 2 at 17.5 s, 1 at 27.5 s, 2 at 42.5 s, 1 at 52.5 s, 2 at 67.5 s - and Urok himself (10584, TEMPSUMMON_DEAD_DESPAWN) at
/// 82.5 s. SetData(DATA_UROK_DOOMHOWL, FAIL) (the ogres' own SmartAI after 30 s out of combat) sets the state back,
/// despawns the ogres and stops the challenge. Deviations: the pile is not hidden while the challenge runs; the challenge
/// object stays 300 s and the circles their 120 s (the FAIL's Delete of both is not kept); the challenge's GO_STATE_CHANGED
/// cast (16452) and the pile's counter rows are not carried.
struct UrokChallengeStep { uint32_t atMs, entry; uint8_t type; float x,y,z,o; };
static constexpr uint32_t kBrsBossUrok=4, kBrsEventUrok=4845, kBrsGoUrokPile=175621, kBrsGoUrokChallenge=175584, kBrsGoUrokCircle=175571;
static constexpr UrokChallengeStep kUrokChallenge[]={
    {500,175571,0,-14.36f,-389.37f,48.78f,0.f},{500,175571,0,-27.43f,-372.86f,49.36f,0.f},{500,175571,0,-19.78f,-372.75f,49.25f,0.f},
    {500,175571,0,-31.67f,-385.91f,48.65f,0.f},{500,175571,0,-37.13f,-369.65f,50.63f,0.f},{500,175571,0,-46.26f,-376.98f,50.51f,0.f},
    {2500,10601,4,-19.78f,-372.75f,49.25f,0.f},{2500,10601,4,-31.67f,-385.91f,48.65f,0.f},{2500,10602,4,-37.13f,-369.65f,50.63f,0.f},
    {17500,10601,4,-14.36f,-389.37f,48.78f,0.f},{17500,10602,4,-27.43f,-372.86f,49.36f,0.f},
    {27500,10602,4,-31.67f,-385.91f,48.65f,0.f},
    {42500,10601,4,-46.26f,-376.98f,50.51f,0.f},{42500,10602,4,-37.13f,-369.65f,50.63f,0.f},
    {52500,10601,4,-27.43f,-372.86f,49.36f,0.f},
    {67500,10602,4,-46.26f,-376.98f,50.51f,0.f},{67500,10601,4,-14.36f,-389.37f,48.78f,0.f},
    {82500,10584,7,-28.57f,-395.78f,48.78f,1.41f}};
void blackrockSpireUrokStart(uint32_t instanceId) {
    if(bossState(instanceId,kBrsBossUrok)!=kLocalBossNotStarted)return;
    setBossState(instanceId,kBrsBossUrok,kLocalBossInProgress);
    auto& st=blackrockSpireStates[instanceId];
    st.urokRunning=true;st.urokMs=0;st.urokStep=0;st.urokMobs.clear();
    for(const auto* o:content->instanceObjectsOnMap(BlackrockSpireInstance::kMap))
        if(o->entry==kBrsGoUrokPile) {
            const ObjectSummoner by{0,kBrsGoUrokPile,BlackrockSpireInstance::kMap,instanceId,0};
            placeObject(by,kBrsGoUrokChallenge,o->x,o->y,o->z,o->orientation,300000,false,0,0,instancePortPlayers());
            break;
        }
    LOG_INFO("[LOCAL_INSTANCE_PORT] blackrock spire urok challenge instance=",instanceId);
}
void blackrockSpireUrokFail(uint32_t instanceId) {
    if(bossState(instanceId,kBrsBossUrok)==kLocalBossNotStarted)return;
    setBossState(instanceId,kBrsBossUrok,kLocalBossNotStarted);
    auto& st=blackrockSpireStates[instanceId];
    st.urokRunning=false;
    for(const auto g:st.urokMobs)if(auto* m=npc(g);m&&!m->npcUnsummoned)npcUnsummon(*m,instancePortPlayers());
    st.urokMobs.clear();
    LOG_INFO("[LOCAL_INSTANCE_PORT] blackrock spire urok challenge failed instance=",instanceId);
}
void blackrockSpireUrokUpdate(uint32_t instanceId,BlackrockSpireState& st,uint32_t elapsedMs) {
    if(!st.urokRunning)return;
    st.urokMs+=elapsedMs;
    const ObjectSummoner by{0,kBrsGoUrokChallenge,BlackrockSpireInstance::kMap,instanceId,0};
    while(st.urokStep<std::size(kUrokChallenge)&&kUrokChallenge[st.urokStep].atMs<=st.urokMs) {
        const auto& s=kUrokChallenge[st.urokStep++];
        if(s.entry==kBrsGoUrokCircle)placeObject(by,s.entry,s.x,s.y,s.z,s.o,120000,false,0,0,instancePortPlayers());
        else if(auto* m=npcSummonAt(BlackrockSpireInstance::kMap,instanceId,0,s.entry,s.x,s.y,s.z,s.o,s.type,s.type==4?120000u:0u,0,instancePortPlayers()))
            if(s.entry!=10584)st.urokMobs.push_back(m->guid);
    }
    if(st.urokStep>=std::size(kUrokChallenge))st.urokRunning=false;
}
void blackrockSpireAreaTrigger(uint32_t instanceId) {
    if(bossState(instanceId,BlackrockSpireInstance::kBossDragonspireRoom)==kLocalBossDone)return;
    auto& st=blackrockSpireStates[instanceId];
    if(!st.storeMs&&!st.checkMs)st.storeMs=1000;
}
void blackrockSpireStoreRunes(uint32_t instanceId) {
    auto& st=blackrockSpireStates[instanceId];
    for(int i=0;i<7;++i) {
        st.runeMobs[size_t(i)].clear();
        for(const auto* o:content->instanceObjectsOnMap(BlackrockSpireInstance::kMap)) {
            if(o->entry!=BlackrockSpireInstance::kHallRunes[i])continue;
            for(auto& m:npcs)if(m.mapId==BlackrockSpireInstance::kMap&&m.instanceId==instanceId&&!m.npcUnsummoned&&
                std::find(std::begin(BlackrockSpireInstance::kDragonspireMobs),std::end(BlackrockSpireInstance::kDragonspireMobs),m.entry)!=std::end(BlackrockSpireInstance::kDragonspireMobs)&&
                distance2(m.x,m.y,m.z,o->x,o->y,o->z)<=15.f*15.f)st.runeMobs[size_t(i)].push_back(m.guid);
            break;
        }
    }
}
void blackrockSpireCheckRunes(uint32_t instanceId) {
    auto& st=blackrockSpireStates[instanceId];
    for(int i=0;i<7;++i) {
        if(bossState(instanceId,BlackrockSpireInstance::kBossHallRune1+uint32_t(i))==kLocalBossDone)continue; // the rune already out
        bool alive=false;
        for(const auto g:st.runeMobs[size_t(i)])if(const auto* m=npc(g);m&&!m->dead&&!m->npcDespawned&&!m->npcUnsummoned)alive=true;
        if(alive)continue;
        instanceHandleGameObject(BlackrockSpireInstance::kMap,instanceId,BlackrockSpireInstance::kHallRunes[i],false);
        setBossState(instanceId,BlackrockSpireInstance::kBossHallRune1+uint32_t(i),kLocalBossDone);
    }
    for(int i=0;i<7;++i)if(bossState(instanceId,BlackrockSpireInstance::kBossHallRune1+uint32_t(i))!=kLocalBossDone)return;
    setBossState(instanceId,BlackrockSpireInstance::kBossDragonspireRoom,kLocalBossDone);
    instanceHandleGameObject(BlackrockSpireInstance::kMap,instanceId,BlackrockSpireInstance::kDoorIn,true);
    instanceHandleGameObject(BlackrockSpireInstance::kMap,instanceId,BlackrockSpireInstance::kDoors,true);
    LOG_INFO("[LOCAL_INSTANCE_PORT] blackrock spire dragonspire hall done instance=",instanceId);
}
/// InstanceScript::ProcessEvent (a game object's or a spell's event in the instance).
void blackrockSpireProcessEvent(uint32_t instanceId,uint32_t eventId) {
    if(eventId==kBrsEventUrok){blackrockSpireUrokStart(instanceId);return;} // 4.1689
    if(eventId!=BlackrockSpireInstance::kEventEmberseer||bossState(instanceId,BlackrockSpireInstance::kBossEmberseer)!=kLocalBossNotStarted)return;
    if(auto* e=instanceCreature(BlackrockSpireInstance::kMap,instanceId,BlackrockSpireInstance::kEmberseer))
        if(auto* ai=ensureCreatureAI(*e,instancePortPlayers()))ai->setData(1,1);
}
/// go Blackrock Altar (175706, GAMEOBJECT_TYPE_SUMMONING_RITUAL of one participant): its ritual spell 16533 sends event 4884.
void blackrockSpireAltarUsed(uint32_t mapId,uint32_t instanceId) {
    if(mapId==BlackrockSpireInstance::kMap&&instanceId)blackrockSpireProcessEvent(instanceId,BlackrockSpireInstance::kEventEmberseer);
}
void blackrockSpirePlayerEnter(uint32_t instanceId) {
    const auto map=BlackrockSpireInstance::kMap;
    if(bossState(instanceId,BlackrockSpireInstance::kBossDragonspireRoom)==kLocalBossDone) {
        instanceHandleGameObject(map,instanceId,BlackrockSpireInstance::kDoorIn,true);
        instanceHandleGameObject(map,instanceId,BlackrockSpireInstance::kDoors,true);
    } else instanceHandleGameObject(map,instanceId,BlackrockSpireInstance::kDoorIn,false); // HandleGameObject(room DONE)
    if(bossState(instanceId,BlackrockSpireInstance::kBossEmberseer)==kLocalBossDone) {
        instanceHandleGameObject(map,instanceId,BlackrockSpireInstance::kDoorOut,true);
        for(const auto r:BlackrockSpireInstance::kEmberseerRunes)instanceHandleGameObject(map,instanceId,r,false);
    }
    for(int i=0;i<7;++i)if(bossState(instanceId,BlackrockSpireInstance::kBossHallRune1+uint32_t(i))==kLocalBossDone)
        instanceHandleGameObject(map,instanceId,BlackrockSpireInstance::kHallRunes[i],false);
}
void blackrockSpireUpdate(uint32_t elapsedMs) {
    for(auto& [instanceId,st]:blackrockSpireStates) {
        blackrockSpireUrokUpdate(instanceId,st,elapsedMs); // 4.1689
        blackrockSpireSolakarUpdate(instanceId,st,elapsedMs); // P16
        if(st.storeMs){if(st.storeMs<=elapsedMs){st.storeMs=0;blackrockSpireStoreRunes(instanceId);st.checkMs=3000;}else st.storeMs-=elapsedMs;}
        if(st.checkMs) {
            if(st.checkMs<=elapsedMs) {
                st.checkMs=0;blackrockSpireCheckRunes(instanceId);
                if(bossState(instanceId,BlackrockSpireInstance::kBossDragonspireRoom)!=kLocalBossDone)st.checkMs=3000;
            } else st.checkMs-=elapsedMs;
        }
    }
}

// ---------------------------------------------------------------- The Black Morass
// port-instance 269 instance_the_black_morass Kalimdor/CavernsOfTime/TheBlackMorass/instance_the_black_morass.cpp
/// 4.1475 instance_the_black_morass: Medivh's start (SetData DATA_MEDIVH from npc_medivh_bm's MoveInLineOfSight) opens the
/// rifts - a Time Rift (17838, npc_time_rift) at one of the four PortalLocations other than the last one, 3 s after the start,
/// then every 90 s (2 min from the 13th) while positions are free; a rift gone (its keeper killed) brings the next 1 s later,
/// or 90 s / 2 min with fewer than three positions free; after Chrono Lord Deja (rift 6) and Temporus (rift 12) die, 2 min 30 s
/// without rifts. Eighteen rifts at most. Medivh's shield (DATA_DAMAGE_SHIELD) loses 1 % per three Corrupt Medivh ticks of
/// each corrupting creature (31326, 3 s), 2 % per three of Aeonus' (37853, 1 s); at 0 % Medivh's death line, his auras gone
/// 4 s later, his death 0.5 s after (the rifts despawned), 2 s later every encounter creature gone, and 300 s later the
/// cleanup (Medivh respawned, the shield 100 %, the rift count 0) - also when the first character enters an instance whose
/// event is not running and Aeonus not done. Aeonus' death: Medivh's outro (ACTION_OUTRO), Opening of the Dark Portal (10297)
/// and The Master's Touch (9836) as AreaExploredOrEventHappens for every character inside, the rifts and their creatures
/// despawned. Not run: the world states (event, shield, rift counters); the dark portal stalkers (18553 / 18555 / 18582: the
/// crystals' visuals). Deviation: the generator refuses both Corrupt Medivh spells (spell_black_morass_corrupt_medivh), so
/// the creatures do not cast them - the instance counts the ticks of every living wave creature or Aeonus standing out of
/// combat at its home beside Medivh (where npc_time_rift's summons and Aeonus' JustReachedHome start the channel; a channel
/// a pull breaks ends the count) and spends the shield as the aura script does.
struct BlackMorassInstance {
    enum : uint32_t { kMap=269, kMedivh=15608, kTimeRift=17838, kAeonus=17881, kDeja=17879, kTemporus=17880,
                      kBossDeja=0, kBossTemporus=1, kBossAeonus=2, kDataMedivh=10, kDataDamageShield=12,
                      kQuestOpeningPortal=10297, kQuestMasterTouch=9836, kSpellTeleportVisual=7791, kActionOutro=1 };
    enum : uint8_t { kSayMedivhDeath=5 };
    static constexpr float kPortals[4][4]={{-2030.8318f,7024.9443f,23.071817f,3.14159f},{-1961.7335f,7029.5280f,21.811401f,2.12931f},
        {-1887.6950f,7106.5570f,22.049500f,4.95673f},{-1930.9106f,7183.5970f,23.007639f,3.59537f}};
    // the summoned encounter creatures OnCreatureCreate keeps (the rift lords and keepers, the rift waves, the bosses)
    static constexpr uint32_t kEncounter[18]={17838,17879,17880,17881,21104,21148,17839,21140,17835,21137,21818,17892,21136,
                                             18994,21138,18995,21139,21697};
    static constexpr uint32_t kCorrupting[9]={17835,21137,21818,17892,21136,18994,21138,18995,21139};
    static bool encounter(uint32_t entry){for(const auto e:kEncounter)if(e==entry)return true;return entry==21698;}
    static bool corrupting(uint32_t entry){for(const auto e:kCorrupting)if(e==entry)return true;return false;}
};
struct BlackMorassState {
    uint8_t rift=0;int32_t shield=100;bool noBossSpawnDelay=true,inProgress=false;
    std::array<bool,4> available{true,true,true,true};int lastPortal=-1;
    uint32_t riftTimerMs=0,bossBreakMs=0,failStepMs=0,cleanupMs=0;uint8_t failStep=0;
    std::map<uint64_t,uint32_t> corruptMs; // the channel time of each corrupting creature since its last shield tick
};
std::map<uint32_t,BlackMorassState> blackMorassStates;
BlackMorassState& blackMorassState(uint32_t instanceId){return blackMorassStates[instanceId];}
template<class Fn> void blackMorassForEach(uint32_t instanceId,Fn fn) {
    for(size_t k=0;k<npcs.size();++k){auto& m=npcs[k];
        if(m.mapId==BlackMorassInstance::kMap&&m.instanceId==instanceId&&!m.npcUnsummoned&&!m.npcDespawned)fn(m);}
}
/// CleanupInstance.
void blackMorassCleanup(uint32_t instanceId) {
    auto& st=blackMorassState(instanceId);
    st.rift=0;st.shield=100;st.available={true,true,true,true};st.lastPortal=-1;
    st.riftTimerMs=st.bossBreakMs=st.failStepMs=st.cleanupMs=0;st.failStep=0;st.corruptMs.clear();
    st.noBossSpawnDelay=true;
    if(auto* medivh=instanceCreature(BlackMorassInstance::kMap,instanceId,BlackMorassInstance::kMedivh);medivh&&medivh->dead) {
        medivh->respawnTimer=0.f;respawnAt[medivh->guid]=now; // Creature::Respawn
    }
    LOG_INFO("[LOCAL_INSTANCE_PORT] black morass cleanup instance=",instanceId);
}
/// ScheduleNextPortal (one rift scheduled at a time).
void blackMorassSchedulePortal(uint32_t instanceId,uint32_t delayMs){auto& st=blackMorassState(instanceId);st.riftTimerMs=std::max<uint32_t>(1,delayMs);}
void blackMorassSpawnRift(uint32_t instanceId) {
    auto& st=blackMorassState(instanceId);
    auto* medivh=instanceCreature(BlackMorassInstance::kMap,instanceId,BlackMorassInstance::kMedivh);
    if(!medivh||medivh->dead)return;
    if(!st.noBossSpawnDelay||!st.inProgress||st.rift>=18)return;
    std::vector<int> free;for(int i=0;i<4;++i)if(st.available[i])free.push_back(i);
    if(free.empty())return; // the next rift comes with the next one gone
    std::vector<int> pick=free;
    if(free.size()>1)std::erase(pick,st.lastPortal); // SelectRandomContainerElementIf(pos != lastPosition)
    if(pick.empty())pick=free;
    const int i=pick[smartRoll(0,uint32_t(pick.size()-1))];
    st.available[i]=false;++st.rift;
    const auto& p=BlackMorassInstance::kPortals[i];
    npcSummon(*medivh,BlackMorassInstance::kTimeRift,p[0],p[1],p[2],p[3],kLocalSummonManual,0,0,false,instancePortPlayers(),false);
    st.riftTimerMs=st.rift>=13?120000:90000; // context.Repeat
    LOG_INFO("[LOCAL_INSTANCE_PORT] black morass rift instance=",instanceId," rift=",unsigned(st.rift)," portal=",i);
}
/// OnCreatureRemove of a Time Rift (npc_time_rift's keeper killed): the next rift, the position free again.
void blackMorassRiftRemoved(uint32_t instanceId,float x,float y) {
    auto& st=blackMorassState(instanceId);
    int i=-1;for(int k=0;k<4;++k)if(std::fabs(BlackMorassInstance::kPortals[k][0]-x)<1.f&&std::fabs(BlackMorassInstance::kPortals[k][1]-y)<1.f)i=k;
    if(st.rift<18&&st.noBossSpawnDelay&&st.inProgress) {
        const int freeCount=int(std::count(st.available.begin(),st.available.end(),true));
        blackMorassSchedulePortal(instanceId,freeCount<3?(st.rift>=13?120000u:90000u):1000u);
        st.lastPortal=i;
    }
    if(i>=0)st.available[i]=true;
}
uint8_t blackMorassRift(uint32_t instanceId){return blackMorassState(instanceId).rift;}
int32_t blackMorassShield(uint32_t instanceId){return blackMorassState(instanceId).shield;}
void blackMorassSetData(uint32_t instanceId,uint32_t type,uint32_t data) {
    auto& st=blackMorassState(instanceId);
    if(type==BlackMorassInstance::kDataMedivh) {
        st.inProgress=true;
        blackMorassSchedulePortal(instanceId,3000);
    } else if(type==BlackMorassInstance::kDataDamageShield) {
        if(st.shield<=0)return;
        st.shield=std::max<int32_t>(0,st.shield-int32_t(data));
        if(st.shield)return;
        st.inProgress=false;
        auto* medivh=instanceCreature(BlackMorassInstance::kMap,instanceId,BlackMorassInstance::kMedivh);
        if(!medivh||medivh->dead)return;
        npcSetUnitFlags(*medivh,kLocalUnitFlagImmuneToNpc,true);
        if(content->creatureText(medivh->entry,BlackMorassInstance::kSayMedivhDeath))smartSpeak(medivh->guid,BlackMorassInstance::kSayMedivhDeath,0,instancePortPlayers());
        blackMorassForEach(instanceId,[&](LocalRealmNpc& m){if(BlackMorassInstance::encounter(m.entry)&&m.npcCastingSpellId)npcCancelChannelOrCast(m);});
        st.riftTimerMs=st.bossBreakMs=0;st.failStep=1;st.failStepMs=4000;
        LOG_INFO("[LOCAL_INSTANCE_PORT] black morass shield broken instance=",instanceId);
    }
}
void blackMorassBossState(uint32_t instanceId,uint32_t bossId,uint8_t state) {
    if(state!=kLocalBossDone)return;
    auto& st=blackMorassState(instanceId);
    if(bossId==BlackMorassInstance::kBossAeonus) {
        if(auto* medivh=instanceCreature(BlackMorassInstance::kMap,instanceId,BlackMorassInstance::kMedivh))
            if(auto* ai=ensureCreatureAI(*medivh,instancePortPlayers()))ai->doAction(BlackMorassInstance::kActionOutro);
        for(const auto* p:instancePortPlayers())if(p&&p->mapId==BlackMorassInstance::kMap&&p->instanceId==instanceId) {
            pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|BlackMorassInstance::kQuestOpeningPortal,0,1});
            pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|BlackMorassInstance::kQuestMasterTouch,0,1});
        }
        blackMorassForEach(instanceId,[&](LocalRealmNpc& m){
            if(BlackMorassInstance::encounter(m.entry)&&m.entry!=BlackMorassInstance::kAeonus&&m.entry!=BlackMorassInstance::kDeja&&
               m.entry!=BlackMorassInstance::kTemporus&&m.npcSummonType)npcUnsummon(m,instancePortPlayers());});
        st.riftTimerMs=0;
    } else if(bossId==BlackMorassInstance::kBossDeja||bossId==BlackMorassInstance::kBossTemporus) {
        st.noBossSpawnDelay=false;st.bossBreakMs=150000;
    }
}
void blackMorassPlayerEnter(uint32_t instanceId) {
    auto& st=blackMorassState(instanceId);
    uint32_t inside=0;
    for(const auto* p:instancePortPlayers())if(p&&p->mapId==BlackMorassInstance::kMap&&p->instanceId==instanceId)++inside;
    if(inside<=1&&bossState(instanceId,BlackMorassInstance::kBossAeonus)!=kLocalBossDone&&!st.inProgress)blackMorassCleanup(instanceId);
}
void blackMorassUpdate(uint32_t elapsedMs) {
    const auto& players=instancePortPlayers();
    auto tick=[&](uint32_t& t){if(!t)return false;if(t>elapsedMs){t-=elapsedMs;return false;}t=0;return true;};
    for(auto& [instanceId,st]:blackMorassStates) {
        if(tick(st.riftTimerMs))blackMorassSpawnRift(instanceId);
        if(tick(st.bossBreakMs)){st.noBossSpawnDelay=true;blackMorassSchedulePortal(instanceId,1);}
        if(tick(st.cleanupMs))blackMorassCleanup(instanceId);
        if(tick(st.failStepMs)) {
            auto* medivh=instanceCreature(BlackMorassInstance::kMap,instanceId,BlackMorassInstance::kMedivh);
            if(st.failStep==1) { // Step 1 - Medivh loses all auras.
                if(medivh)npcClearBuffs(*medivh);
                st.failStep=2;st.failStepMs=500;
            } else if(st.failStep==2) { // Step 2 - Medivh dies, the rifts despawn.
                if(medivh&&!medivh->dead){npcKillSelf(*medivh,players);medivh->respawnTimer=86400.f;} // JustDied: SetRespawnTime(DAY)
                blackMorassForEach(instanceId,[&](LocalRealmNpc& m){if(m.entry==BlackMorassInstance::kTimeRift)npcUnsummon(m,players);});
                st.failStep=3;st.failStepMs=2000;
            } else if(st.failStep==3) { // Step 3 - every summoned encounter creature teleports away.
                blackMorassForEach(instanceId,[&](LocalRealmNpc& m){
                    if(!BlackMorassInstance::encounter(m.entry)||!m.npcSummonType)return;
                    if(auto* ai=ensureCreatureAI(m,players))ai->castSpell(m.guid,BlackMorassInstance::kSpellTeleportVisual,true);
                    m.npcDespawnPending=true;m.npcDespawnDelayMs=1200;});
                st.riftTimerMs=st.bossBreakMs=0;st.failStep=0;st.corruptMs.clear();
                st.cleanupMs=300000; // Step 4
            }
        }
        // spell_black_morass_corrupt_medivh: every third periodic tick of a standing channel spends the shield.
        if(!st.inProgress||st.shield<=0)continue;
        auto* medivh=instanceCreature(BlackMorassInstance::kMap,instanceId,BlackMorassInstance::kMedivh);
        if(!medivh||medivh->dead)continue;
        std::set<uint64_t> standing;uint32_t damage=0;
        blackMorassForEach(instanceId,[&](LocalRealmNpc& m){
            const bool aeonus=m.entry==BlackMorassInstance::kAeonus;
            if(m.dead||(!aeonus&&!BlackMorassInstance::corrupting(m.entry))||std::any_of(m.threat.begin(),m.threat.end(),[](const auto& e){return e.guid!=0;}))return;
            if(distance2(m.x,m.y,m.z,m.homeX,m.homeY,m.homeZ)>1.f||distance2(m.homeX,m.homeY,0.f,medivh->x,medivh->y,0.f)>20.f*20.f)return;
            standing.insert(m.guid);
            auto& ms=st.corruptMs[m.guid];ms+=elapsedMs;
            const uint32_t period=aeonus?3000u:9000u; // three ticks of 1 s / 3 s
            while(ms>=period){ms-=period;damage+=aeonus?2u:1u;}
        });
        std::erase_if(st.corruptMs,[&](const auto& e){return !standing.count(e.first);});
        if(damage)blackMorassSetData(instanceId,BlackMorassInstance::kDataDamageShield,damage);
    }
}

// ---------------------------------------------------------------- Old Hillsbrad Foothills
// port-instance 560 instance_old_hillsbrad Kalimdor/CavernsOfTime/EscapeFromDurnholdeKeep/instance_old_hillsbrad.cpp
/// 4.1475 instance_old_hillsbrad's barrel stage: each Barrel's SmartGameObjectAI (its Planting Incendiary Bomb hit) sets
/// DATA_BOMBS_PLACED; at the fifth (while the escort has not begun) the initial flames 4 s later - the 21 Orc Prisoners
/// (18598) stand up and run to their gathering point (the nearer of the two within 80 yd, 1-3 + 15 * rand yd from it at a
/// random angle) - the final flames 12 s later (Hillsbrad Internment Lodge Quest Trigger's credit, 20155, for every character
/// inside while the escort progress is none; the progress becomes ENCOUNTER_PROGRESS_BARRELS) and Lieutenant Drake (17848)
/// summoned at his point 18 s later. The first character entering an instance at the barrels' progress brings both flames
/// and Drake back (CleanupInstance). Not run: the barrel counter world state; the Roaring Flame objects (182592, spawned at
/// SetRespawnTime(0): the realm's instance catalog does not carry these despawned traps); the prisoners' cheer emote; the
/// barrels' GO_FLAG_NOT_SELECTABLE once the progress passed the barrels (OnGameObjectCreate). Deviation: Drake is summoned
/// again only when no Drake of the instance stands (the reference summons another at every cleanup).
/// 4.1480 the escort (npc_thrall_old_hillsbrad, npc_taretha, boss_captain_skarloc, boss_epoch_hunter in
/// local_boss_ports_cot.inc): DATA_ESCORT_PROGRESS raised only and saved with DATA_ATTEMPTS_COUNT, DATA_THRALL_REPOSITION,
/// DATA_THRALL_ADD_FLAG, Thrall's Reposition by the progress, the cleanup bringing Thrall back, Thrall and Taretha hidden
/// once the escort finished and the prison door open from ENCOUNTER_PROGRESS_THRALL_ARMORED.
struct OldHillsbradInstance {
    enum : uint32_t { kMap=560, kOrcPrisoner=18598, kLieutenantDrake=17848, kLodgeQuestTrigger=20155, kThrall=17876, kTaretha=18887,
                      kPrisonDoor=184393, kDataEscortProgress=0, kDataBombsPlaced=10, kDataThrallReposition=11, kDataThrallAddFlag=12,
                      kDataAttemptsCount=15,
                      kProgressNone=0, kProgressBarrels=1, kProgressThrallArmored=3, kProgressAmbushes1=4, kProgressSkarlocKilled=5,
                      kProgressTarrenMill=6, kProgressTarethaMeet=7, kProgressEpochKilled=8, kProgressFinished=9 };
    static constexpr float kGather[2][3]={{2188.18f,228.90f,53.025f},{2103.23f,93.550f,53.096f}};
    static constexpr float kDrake[4]={2172.76f,149.54f,87.981f,4.19f};
    // thrallPositions: after wearing armor, after the fourth ambush, after Skarloc's death, at Tarren Mill, Taretha met.
    static constexpr float kThrallPositions[5][4]={{2181.37f,119.15f,89.45f,5.75f},{2096.09f,195.91f,65.22f,2.45f},
        {2062.9f,229.93f,64.454f,2.45f},{2486.91f,626.356f,58.0761f,0.0f},{2660.47f,659.223f,62.0f,5.78f}};
};
/// 4.1480 the escort's state: _encounterProgress and _attemptsCount (ReadSaveDataMore / WriteSaveDataMore - kept by the realm's
/// persistent instance data, tools/local_realm/patch_instance_scripts.py PORTED_STATE), the barrel stage's events and
/// EVENT_THRALL_REPOSITION.
struct OldHillsbradState { uint32_t progress=0,attempts=0,barrels=0,initialFlamesMs=0,finalFlamesMs=0,drakeMs=0,repositionMs=0; bool shown=false; };
std::map<uint32_t,OldHillsbradState> oldHillsbradStates;
OldHillsbradState& oldHillsbradState(uint32_t instanceId) {
    auto [it,created]=oldHillsbradStates.try_emplace(instanceId);
    if(created) {
        it->second.progress=instanceDataValue(instanceId,OldHillsbradInstance::kMap,OldHillsbradInstance::kDataEscortProgress);
        it->second.attempts=instanceDataValue(instanceId,OldHillsbradInstance::kMap,OldHillsbradInstance::kDataAttemptsCount);
    }
    return it->second;
}
/// 4.1480 instance_old_hillsbrad::GetData(DATA_ESCORT_PROGRESS / DATA_ATTEMPTS_COUNT), for the escort's ports.
uint32_t oldHillsbradData(uint32_t instanceId,uint32_t type) {
    auto& st=oldHillsbradState(instanceId);
    return type==OldHillsbradInstance::kDataEscortProgress?st.progress:type==OldHillsbradInstance::kDataAttemptsCount?st.attempts:0u;
}
/// 4.1480 instance_old_hillsbrad::Reposition: Thrall placed (UpdatePosition, home, facing) at the stop of the escort's progress
/// (ENCOUNTER_PROGRESS_THRALL_ARMORED .. TARETHA_MEET).
void oldHillsbradReposition(uint32_t instanceId,LocalRealmNpc& thrall) {
    const uint32_t data=oldHillsbradState(instanceId).progress;
    if(data<OldHillsbradInstance::kProgressThrallArmored||data>OldHillsbradInstance::kProgressTarethaMeet)return;
    const auto& pos=OldHillsbradInstance::kThrallPositions[data-OldHillsbradInstance::kProgressThrallArmored];
    thrall.x=thrall.homeX=pos[0];thrall.y=thrall.homeY=pos[1];thrall.z=thrall.homeZ=pos[2];thrall.orientation=pos[3];
    npcMoveIdle(thrall);
}
void oldHillsbradSetData(uint32_t instanceId,uint32_t type,uint32_t data) {
    auto& st=oldHillsbradState(instanceId);
    switch(type) {
        case OldHillsbradInstance::kDataThrallReposition:
            // data > 1: EVENT_THRALL_REPOSITION at once (2, the cleanup) or 10 s later (3, Thrall's death); else Reposition.
            if(data>1)st.repositionMs=data==2?1:10000;
            else if(auto* thrall=instanceCreature(OldHillsbradInstance::kMap,instanceId,OldHillsbradInstance::kThrall))oldHillsbradReposition(instanceId,*thrall);
            return;
        case OldHillsbradInstance::kDataEscortProgress: // 4.1480 raised only, SaveToDB
            if(st.progress<data){st.progress=data;instanceStorePersistentData(OldHillsbradInstance::kMap,instanceId,OldHillsbradInstance::kDataEscortProgress,data);}
            break;
        case OldHillsbradInstance::kDataBombsPlaced:
            if(st.barrels>=5||st.progress>OldHillsbradInstance::kProgressNone)return;
            if(++st.barrels==5){st.initialFlamesMs=4000;st.finalFlamesMs=12000;st.drakeMs=18000;}
            LOG_INFO("[LOCAL_INSTANCE_PORT] old hillsbrad barrels instance=",instanceId," placed=",st.barrels);
            break;
        case OldHillsbradInstance::kDataThrallAddFlag: // 4.1480 Skarloc's death: Thrall's gossip flag
            if(auto* thrall=instanceCreature(OldHillsbradInstance::kMap,instanceId,OldHillsbradInstance::kThrall))npcSetFlags(*thrall,npcEffectiveFlags(*thrall)|0x1u);
            break;
        default:break;
    }
}
/// OnPlayerEnter: CleanupInstance for the first character inside - the flames, and Drake at the barrels' progress, or (4.1480)
/// Thrall brought back (DATA_THRALL_REPOSITION 2) once the escort went further. 4.1480 OnCreatureCreate of Thrall and Taretha and
/// OnGameObjectCreate of the prison door, the first time the realm sees the instance: both hidden once the escort finished, the
/// door open from ENCOUNTER_PROGRESS_THRALL_ARMORED.
void oldHillsbradPlayerEnter(uint32_t instanceId) {
    auto& st=oldHillsbradState(instanceId);
    if(!st.shown) {
        st.shown=true;
        if(st.progress==OldHillsbradInstance::kProgressFinished)
            for(const uint32_t e:{uint32_t(OldHillsbradInstance::kThrall),uint32_t(OldHillsbradInstance::kTaretha)})
                if(auto* m=instanceCreature(OldHillsbradInstance::kMap,instanceId,e))m->npcHidden=true;
        if(st.progress>=OldHillsbradInstance::kProgressThrallArmored)instanceHandleGameObject(OldHillsbradInstance::kMap,instanceId,OldHillsbradInstance::kPrisonDoor,true);
    }
    uint32_t inside=0;
    for(const auto* p:instancePortPlayers())if(p&&p->mapId==OldHillsbradInstance::kMap&&p->instanceId==instanceId)++inside;
    if(inside>1||st.progress==OldHillsbradInstance::kProgressNone)return;
    st.initialFlamesMs=st.finalFlamesMs=1;
    if(st.progress==OldHillsbradInstance::kProgressBarrels)st.drakeMs=1;
    else oldHillsbradSetData(instanceId,OldHillsbradInstance::kDataThrallReposition,2);
}
void oldHillsbradUpdate(uint32_t elapsedMs) {
    const auto& players=instancePortPlayers();
    auto tick=[&](uint32_t& t){if(!t)return false;if(t>elapsedMs){t-=elapsedMs;return false;}t=0;return true;};
    for(auto& [instanceId,st]:oldHillsbradStates) {
        if(tick(st.initialFlamesMs)) {
            for(auto& m:npcs) {
                if(m.entry!=OldHillsbradInstance::kOrcPrisoner||m.mapId!=OldHillsbradInstance::kMap||m.instanceId!=instanceId||m.dead||m.npcDespawned)continue;
                const auto& c=OldHillsbradInstance::kGather[distance2(m.x,m.y,m.z,OldHillsbradInstance::kGather[0][0],OldHillsbradInstance::kGather[0][1],
                    OldHillsbradInstance::kGather[0][2])<80.f*80.f?0:1];
                const float d=1.f+float(smartRoll(0,2000))/1000.f+15.f*float(smartRoll(0,10000))/10000.f;
                const float a=float(smartRoll(0,62831))/10000.f;
                m.npcBytes1&=~0xffu;m.npcBytes1Set=true; // SetStandState(UNIT_STAND_STATE_STAND)
                npcMovePoint(m,1,c[0]+d*std::cos(a),c[1]+d*std::sin(a),c[2]);
            }
        }
        if(tick(st.finalFlamesMs)) {
            if(st.progress==OldHillsbradInstance::kProgressNone)
                for(auto* p:players)if(p&&p->mapId==OldHillsbradInstance::kMap&&p->instanceId==instanceId)npcKillCredit(*p,OldHillsbradInstance::kLodgeQuestTrigger);
            oldHillsbradSetData(instanceId,OldHillsbradInstance::kDataEscortProgress,OldHillsbradInstance::kProgressBarrels);
        }
        if(tick(st.drakeMs)&&!instanceCreature(OldHillsbradInstance::kMap,instanceId,OldHillsbradInstance::kLieutenantDrake)) {
            // InstanceMap::SummonCreature: the first creature of the instance stands in for the map as summoner (no owner).
            for(auto& m:npcs)if(m.mapId==OldHillsbradInstance::kMap&&m.instanceId==instanceId&&!m.dead&&!m.npcDespawned&&!m.npcUnsummoned) {
                const auto& d=OldHillsbradInstance::kDrake;
                npcSummon(m,OldHillsbradInstance::kLieutenantDrake,d[0],d[1],d[2],d[3],kLocalSummonManual,0,0,false,players,false);
                LOG_INFO("[LOCAL_INSTANCE_PORT] old hillsbrad lieutenant drake instance=",instanceId);
                break;
            }
        }
        // EVENT_THRALL_REPOSITION: a dead Thrall comes back (one more attempt, saved) - his Reset repositions him
        // (DATA_THRALL_REPOSITION 1); a living one resets.
        if(tick(st.repositionMs))if(auto* thrall=instanceCreature(OldHillsbradInstance::kMap,instanceId,OldHillsbradInstance::kThrall)) {
            if(thrall->dead) {
                ++st.attempts;
                instanceStorePersistentData(OldHillsbradInstance::kMap,instanceId,OldHillsbradInstance::kDataAttemptsCount,st.attempts);
                thrall->respawnTimer=0.f; // setDeathState(DEAD) + Respawn
                LOG_INFO("[LOCAL_INSTANCE_PORT] old hillsbrad thrall respawn instance=",instanceId," attempts=",st.attempts);
            } else if(auto* ai=bindAI(*thrall,players))ai->reset();
        }
    }
}

// ---------------------------------------------------------------- Halls of Reflection
// port-instance 668 instance_halls_of_reflection Northrend/FrozenHalls/HallsOfReflection/instance_halls_of_reflection.cpp
/// 4.1478 instance_halls_of_reflection's first part. OnCreatureCreate (each creature of the instance once, as it first
/// appears): the leader, Loralen, Uther, the event Lich King, Falric and Marwyn out of sight (the leader and Loralen becoming
/// Jaina / Koreln in an Alliance instance - the first character's team, GetTeamIdInInstance), the event Lich King and Uther
/// passive; the 34 wave creatures listed in order, out of sight (respawned while Marwyn is not DONE); the Frostsworn General
/// out of sight and passive until Marwyn is DONE; the Spiritual Reflections, the second Lich King and the second leader out
/// of sight. OnGameObjectCreate: Frostmourne shut, the front door open, the Arthas door open with Marwyn DONE.
/// SetData(DATA_INTRO) keeps PERSISTENT_DATA_INTRO and starts the first wave; ACTION_SHOW_TRASH draws the eight wave
/// compositions (RandomizeCompositionsAndShow: two of the first two, two of the next two, the last four in a random order;
/// after Falric the first four waves' creatures are killed and the wave count is 5) and shows the creatures not yet used.
/// StartNextWave: the wave count up (Falric's phase complete from wave 6), the front door shut, the idle creatures of the
/// earlier waves sent in; waves 5 and 10 send Falric / Marwyn in (DoAction(1); Falric already dead: the next wave at
/// once), the others 3 / 4 / 5 creatures of the wave's composition (a random end of the list first) made attackable and
/// sent in, the next wave 150 s later or 5 s after its creatures die (not after a boss wave). SetBossState: Falric or
/// Marwyn NOT_STARTED during the waves wipes them (HandleWaveWipe: the doors open, the used creatures back home, alive,
/// unattackable; Falric and Marwyn evade; 5 s later everything out of sight); Falric DONE: the next wave 60 s later; Marwyn
/// DONE: the front and Arthas doors open, the Frostsworn General shown and aggressive, the waves over. Update (5 s player
/// check, after the intro and before Marwyn): during the waves all characters dead or one farther than 70.5 yd from the
/// centre wipes them; otherwise all characters alive within 40 yd of the centre resume them (Falric and Marwyn shown and
/// walking in, Marwyn's EMOTE_MARWYN_INTRO_SPIRIT; 7.5 s later Falric's SAY_FALRIC_INTRO_2 or, Falric dead, Marwyn's
/// SAY_MARWYN_WIPE_AFTER_FALRIC, the trash shown, the first wave 7 s later). SetData(DATA_FROSTSWORN_GENERAL) keeps
/// PERSISTENT_DATA_FROSTSWORN_GENERAL. The persistent data are kept with the instance (patch_instance_scripts.py
/// PORTED_STATE 1000 / 1001). Not run: the world-state wave counter, the HoR quest-start casts at Marwyn's death
/// (71351 / 71542), the Well of Souls visual (72630) and Shadowmourne visual (72523) on the shown creatures. 4.1481 the
/// second part (the Lich King escape, the Spiritual Reflections, the outro) is the "Halls of Reflection, part two" section
/// below; the Battered Hilt / Quel'Delar event (DATA_BATTERED_HILT) is not ported.
struct HallsOfReflectionInstance {
    enum : uint32_t { kMap=668, kBossFalric=0, kBossMarwyn=1, kBossLichKing=2, kDataIntro=4, kDataFrostswornGeneral=5,
                      kDataLkIntro=7, kActionShowTrash=11, kActionReflectionsCopy=12, kActionReflectionsActivate=13,
                      kActionReflectionsHide=14, kActionStartLkFight=15, kActionStopLkFight=16, kActionDeleteIceWall=17,
                      kPersistentIntro=0, kPersistentGeneral=1, kPersistentLkIntro=2, kPersistentKey=1000,
                      kIceWallTarget=37014, kWrathCredit=38211, kGoCaveIn=201596, kGoChestNormal=201710, kGoChestHeroic=202336,
                      kMaxReflections=5,
                      kSylvanas1=37223, kJaina1=37221, kLoralen=37779, kKoreln=37582, kUther=37225, kLichKingEvent=37226,
                      kFalric=38112, kMarwyn=38113, kMercenary=38177, kFootman=38173, kRifleman=38176, kPriest=38175, kMage=38172,
                      kGeneral=36723, kReflection=37068, kLichKingBoss=36954, kSylvanas2=37554, kJaina2=36955,
                      kGoFrostmourne=202302, kGoFrontDoor=201976, kGoArthasDoor=197341, kNumTrash=34 };
    static constexpr uint32_t kCompositions[8][5]={
        {kMercenary,kPriest,kRifleman,0,0},{kMage,kRifleman,kFootman,0,0},{kMercenary,kPriest,kFootman,kFootman,0},
        {kMage,kPriest,kFootman,kFootman,0},{kMercenary,kMage,kRifleman,kFootman,kFootman},{kMercenary,kMage,kPriest,kRifleman,kRifleman},
        {kMercenary,kMage,kPriest,kRifleman,kFootman},{kMercenary,kMage,kPriest,kFootman,kFootman}};
    static constexpr float kCenter[2]={5309.459473f,2006.478516f}, kFalricMove[3]={5284.161133f,2030.691650f,709.319336f},
        kMarwynMove[3]={5335.330078f,1982.376221f,709.319580f};
};
struct HallsOfReflectionState {
    uint8_t team=2;std::set<uint64_t> created;std::vector<uint64_t> trash;std::array<bool,34> trashActive{};
    uint32_t composition[8][5]{};uint8_t waveNumber=0;uint32_t nextWaveTimer=0,playerCheckTimer=5000,waveResumeTimer=0;uint8_t waveResumeStep=0;
    bool falricPhaseComplete=false;uint32_t remainingTrashKills=0;
    // the second part (instance_halls_of_reflection's _spiritualReflectionGUID, _iceWallTargetGUID,
    // _isLichKingFightActive, _outroStep / _outroTimer).
    std::vector<uint64_t> reflections;std::array<uint64_t,4> iceWallTargets{};bool lkFightActive=false;
    uint8_t outroStep=0;uint32_t outroTimer=0;
    uint32_t batteredHiltStatus=0; // 4.1685 _batteredHiltStatus (BHSF_STARTED 1, BHSF_THROWN 2, BHSF_FINISHED 4)
};
std::map<uint32_t,HallsOfReflectionState> hallsOfReflectionStates;
/// 4.1685 GetData(DATA_BATTERED_HILT).
uint32_t horBatteredHilt(uint32_t instanceId) const {auto it=hallsOfReflectionStates.find(instanceId);return it==hallsOfReflectionStates.end()?0:it->second.batteredHiltStatus;}
const float* horFalricMovePos() const {return HallsOfReflectionInstance::kFalricMove;}
const float* horMarwynMovePos() const {return HallsOfReflectionInstance::kMarwynMove;}
HallsOfReflectionState& horState(uint32_t instanceId){return hallsOfReflectionStates[instanceId];}
uint32_t horPersistent(uint32_t instanceId,uint32_t index) const {
    return instanceDataValue(instanceId,HallsOfReflectionInstance::kMap,HallsOfReflectionInstance::kPersistentKey+index);
}
void horStorePersistent(uint32_t instanceId,uint32_t index) {
    instanceStorePersistentData(HallsOfReflectionInstance::kMap,instanceId,HallsOfReflectionInstance::kPersistentKey+index,1);
}
uint8_t horWaveNumber(uint32_t instanceId){auto it=hallsOfReflectionStates.find(instanceId);return it==hallsOfReflectionStates.end()?0:it->second.waveNumber;}
LocalRealmNpc* horCreature(uint32_t instanceId,uint32_t entry){return instanceCreature(HallsOfReflectionInstance::kMap,instanceId,entry);}
void horTalk(LocalRealmNpc* m,uint8_t group){if(m&&content->creatureText(m->entry,group))smartSpeak(m->guid,group,0,instancePortPlayers());}
static bool horTrashEntry(uint32_t e) {
    using I=HallsOfReflectionInstance;return e==I::kMercenary||e==I::kFootman||e==I::kRifleman||e==I::kPriest||e==I::kMage;
}
/// InstanceScript::OnCreatureCreate of each creature first seen in the instance.
void horCreatureCreate(uint32_t instanceId,LocalRealmNpc& c) {
    using I=HallsOfReflectionInstance;
    auto& st=horState(instanceId);
    const bool alliance=st.team==0,marwynDone=bossState(instanceId,I::kBossMarwyn)==kLocalBossDone;
    switch(c.entry) {
        case I::kSylvanas1:c.npcHidden=true;if(alliance)npcUpdateTemplate(c,I::kJaina1,false);
            c.npcFlagsOverridden=true;c.npcFlagsOverride=npcEffectiveFlags(c)&~3u;break; // RemoveNpcFlag(GOSSIP | QUESTGIVER)
        case I::kLoralen:c.npcHidden=true;if(alliance)npcUpdateTemplate(c,I::kKoreln,false);break;
        case I::kUther:case I::kLichKingEvent:c.npcHidden=true;c.npcReactState=0;break;
        case I::kFalric:case I::kMarwyn:c.npcHidden=true;break;
        case I::kGeneral:if(!marwynDone){c.npcHidden=true;c.npcReactState=0;}break;
        case I::kReflection:if(st.reflections.size()<I::kMaxReflections)st.reflections.push_back(c.guid);c.npcHidden=true;break; // 4.1481
        case I::kLichKingBoss:horLichKingCreate(instanceId,c);break;   // 4.1481
        case I::kSylvanas2:horLeaderSecondCreate(instanceId,c);break;  // 4.1481
        case I::kIceWallTarget: // 4.1481 the four targets by their x
            st.iceWallTargets[c.x>5525.f?0:c.x>5475.f?1:c.x>5400.f?2:3]=c.guid;break;
        default:
            if(horTrashEntry(c.entry)) {
                if(st.trash.size()<I::kNumTrash)st.trash.push_back(c.guid);
                if(!marwynDone&&c.dead)c.respawnTimer=0.f;
                c.npcHidden=true;
            }
            break;
    }
}
void horObjectsCreate(uint32_t instanceId) {
    using I=HallsOfReflectionInstance;
    instanceHandleGameObject(I::kMap,instanceId,I::kGoFrostmourne,false);
    instanceHandleGameObject(I::kMap,instanceId,I::kGoFrontDoor,true);
    instanceHandleGameObject(I::kMap,instanceId,I::kGoArthasDoor,bossState(instanceId,I::kBossMarwyn)==kLocalBossDone);
}
void horPlayerEnter(uint32_t instanceId,const LocalRealmPlayer& p) {
    auto& st=horState(instanceId);
    if(st.team>1) {
        st.team=localPlayerAlliance(p)?0:1;
        horObjectsCreate(instanceId);
    }
    horScanCreatures(instanceId);
}
void horScanCreatures(uint32_t instanceId) {
    auto& st=horState(instanceId);
    if(st.team>1)return; // OnCreatureCreate's team test waits for the first character
    for(auto& m:npcs)if(m.mapId==HallsOfReflectionInstance::kMap&&m.instanceId==instanceId&&!m.npcSummonType&&!st.created.count(m.guid)) {
        st.created.insert(m.guid);horCreatureCreate(instanceId,m);
    }
}
LocalRealmNpc* horTrash(uint32_t instanceId,size_t i){auto& st=horState(instanceId);return i<st.trash.size()?npc(st.trash[i]):nullptr;}
/// The first not yet used wave creature of the entry, from a random end of the list.
LocalRealmNpc* horPickTrash(uint32_t instanceId,uint32_t entry,size_t& index) {
    auto& st=horState(instanceId);
    const bool forward=meleeRoll(1)!=0;const size_t n=st.trash.size();
    for(size_t k=0;k<n;++k) {
        const size_t j=forward?k:n-1-k;
        if(st.trashActive[j])continue;
        if(auto* c=npc(st.trash[j]);c&&c->entry==entry){index=j;return c;}
    }
    return nullptr;
}
void horRandomizeCompositionsAndShow(uint32_t instanceId) {
    using I=HallsOfReflectionInstance;
    auto& st=horState(instanceId);
    const uint32_t r1=meleeRoll(1),r2=2+meleeRoll(1);
    for(int i=0;i<5;++i) {
        st.composition[0][i]=I::kCompositions[r1][i];st.composition[1][i]=I::kCompositions[r1==0?1:0][i];
        st.composition[2][i]=I::kCompositions[r2][i];st.composition[3][i]=I::kCompositions[r2==2?3:2][i];
    }
    bool left[4]={true,true,true,true};
    for(uint32_t k=4;k>0;--k) {
        const uint32_t r=meleeRoll(k-1);uint32_t ur=0;
        for(int j=0;j<4;++j)if(left[j]) {
            if(ur==r){left[j]=false;for(int i=0;i<5;++i)st.composition[8-k][i]=I::kCompositions[j+4][i];break;}
            ++ur;
        }
    }
    if(st.falricPhaseComplete) {
        for(;st.waveNumber<4;++st.waveNumber) {
            const uint8_t num=st.waveNumber<=1?3:4;
            for(uint8_t i=0;i<num;++i) {
                size_t j=0;
                if(auto* c=horPickTrash(instanceId,st.composition[st.waveNumber][i],j)){st.trashActive[j]=true;npcKillSelf(*c,instancePortPlayers());}
            }
        }
        st.waveNumber=5;
    }
    for(size_t i=0;i<st.trash.size();++i)if(!st.trashActive[i])if(auto* c=npc(st.trash[i]))c->npcHidden=false; // SPELL_WELL_OF_SOULS_VISUAL not cast
}
void horStartNextWave(uint32_t instanceId) {
    using I=HallsOfReflectionInstance;
    auto& st=horState(instanceId);
    const auto& players=instancePortPlayers();
    if(st.waveNumber>=10)return;
    ++st.waveNumber;
    if(st.waveNumber>=6)st.falricPhaseComplete=true;
    instanceHandleGameObject(I::kMap,instanceId,I::kGoFrontDoor,false);
    for(size_t i=0;i<st.trash.size();++i)if(st.trashActive[i])if(auto* c=npc(st.trash[i]);c&&!c->dead&&!npcEngaged(*c))
        if(auto* ai=ensureCreatureAI(*c,players))ai->doAction(1);
    if(st.waveNumber==5||st.waveNumber==10) {
        st.nextWaveTimer=0;
        if(st.waveNumber==5) {
            if(auto* f=horCreature(instanceId,I::kFalric)){if(!f->dead){if(auto* ai=ensureCreatureAI(*f,players))ai->doAction(1);}else st.nextWaveTimer=1;}
        } else if(auto* m=horCreature(instanceId,I::kMarwyn);m&&!m->dead)if(auto* ai=ensureCreatureAI(*m,players))ai->doAction(1);
        LOG_INFO("[LOCAL_INSTANCE_PORT] halls of reflection wave=",unsigned(st.waveNumber)," boss instance=",instanceId);
        return;
    }
    st.nextWaveTimer=150000;
    const uint8_t num=st.waveNumber<=2?3:st.waveNumber<=4?4:5;
    st.remainingTrashKills+=num;
    for(uint8_t i=0;i<num;++i) {
        size_t j=0;
        if(auto* c=horPickTrash(instanceId,st.composition[st.waveNumber-(st.waveNumber>5?2:1)][i],j)) {
            st.trashActive[j]=true;
            npcSetUnitFlags(*c,kLocalUnitFlagNotSelectable|kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);
            if(auto* ai=ensureCreatureAI(*c,players))ai->doAction(1);
        }
    }
    LOG_INFO("[LOCAL_INSTANCE_PORT] halls of reflection wave=",unsigned(st.waveNumber)," instance=",instanceId);
}
bool npcEngaged(const LocalRealmNpc& m) const {return std::any_of(m.threat.begin(),m.threat.end(),[](const auto& e){return e.guid!=0;});}
void horHandleWaveWipe(uint32_t instanceId) {
    using I=HallsOfReflectionInstance;
    auto& st=horState(instanceId);
    if(!st.waveNumber)return;
    instanceHandleGameObject(I::kMap,instanceId,I::kGoFrontDoor,true);
    st.waveNumber=0;st.nextWaveTimer=0;std::memset(st.composition,0,sizeof(st.composition));
    for(size_t i=0;i<st.trash.size();++i)if(st.trashActive[i])if(auto* c=npc(st.trash[i])) {
        // ClearAllThreat, CombatStop, InterruptNonMeleeSpells, unattackable, Respawn(true), UpdatePosition(home)
        for(auto& e:c->threat)e=LocalNpcThreat{};c->targetGuid=0;c->npcCastingSpellId=0;
        npcSetUnitFlags(*c,kLocalUnitFlagNotSelectable|kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,true);
        if(c->dead)c->respawnTimer=0.f;
        c->x=c->homeX;c->y=c->homeY;c->z=c->homeZ;npcMoveIdle(*c);
    }
    st.trashActive.fill(false);
    if(auto* f=horCreature(instanceId,I::kFalric))f->smartEvadeRequested=true;
    if(auto* m=horCreature(instanceId,I::kMarwyn))m->smartEvadeRequested=true;
    st.waveResumeTimer=5000;st.waveResumeStep=2;st.remainingTrashKills=0;
    LOG_INFO("[LOCAL_INSTANCE_PORT] halls of reflection wave wipe instance=",instanceId);
}
void horSetData(uint32_t instanceId,uint32_t type,uint32_t data) {
    using I=HallsOfReflectionInstance;
    switch(type) {
        case I::kDataIntro:horStorePersistent(instanceId,I::kPersistentIntro);horStartNextWave(instanceId);break;
        case I::kActionShowTrash:horRandomizeCompositionsAndShow(instanceId);break;
        case I::kDataFrostswornGeneral:
            horStorePersistent(instanceId,I::kPersistentGeneral);
            if(data==kLocalBossDone){ // 4.1481 the second Lich King and leader shown
                if(auto* lk=horCreature(instanceId,I::kLichKingBoss))lk->npcHidden=false;
                if(auto* l=horLeaderSecond(instanceId))l->npcHidden=false;
            }
            break;
        default:horSetDataPartTwo(instanceId,type,data);break; // 4.1481
    }
}
void horBossState(uint32_t instanceId,uint32_t bossId,uint8_t state) {
    using I=HallsOfReflectionInstance;
    auto& st=horState(instanceId);
    if(bossId==I::kBossFalric&&st.waveNumber) {
        if(state==kLocalBossNotStarted)horHandleWaveWipe(instanceId);
        else if(state==kLocalBossDone)st.nextWaveTimer=60000;
    } else if(bossId==I::kBossMarwyn&&st.waveNumber) {
        if(state==kLocalBossNotStarted)horHandleWaveWipe(instanceId);
        else if(state==kLocalBossDone) {
            instanceHandleGameObject(I::kMap,instanceId,I::kGoFrontDoor,true);
            instanceHandleGameObject(I::kMap,instanceId,I::kGoArthasDoor,true);
            if(auto* g=horCreature(instanceId,I::kGeneral)){g->npcHidden=false;g->npcReactState=2;}
            st.waveNumber=0;
        }
    } else if(bossId==I::kBossLichKing&&state==kLocalBossDone)horLichKingDone(instanceId); // 4.1481
}
void horUnitDeath(LocalRealmNpc& n) {
    auto& st=horState(n.instanceId);
    if(st.waveNumber&&st.remainingTrashKills&&horTrashEntry(n.entry))
        if(--st.remainingTrashKills==0&&st.waveNumber%5&&st.nextWaveTimer>5000)st.nextWaveTimer=5000;
    // OnUnitDeath: Quel'Delar dead - Uther stands, runs to the altar and starts his outro 7 s later.
    if(n.entry==37158u)if(auto* uther=horCreature(n.instanceId,HallsOfReflectionInstance::kUther)) {
        uther->npcWalking=false;npcMovePoint(*uther,0,5313.92f,1989.36f,707.70f);
        horUtherHilt(n.instanceId,9,7000);
    }
}
// The Battered Hilt / Quel'Delar event of The Halls of Reflection (24480 / 24561): instance_halls_of_reflection's
// SetData(DATA_BATTERED_HILT) and UtherBatteredHiltEvent. The area triggers at_hor_battered_hilt_start (5632: step 2) and
// at_hor_battered_hilt_throw (5660: Quel'Delar's Will, the Tempered Quel'Delar 49766 spent, step 3) start it for a character
// with Quel'Delar's Compulsion (70013 - the aura the carried Tempered Quel'Delar keeps, ITEM_SPELLTRIGGER_ON_NO_DELAY_USE /
// Player::ApplyItemObtainSpells: carried as the item itself); the leader's start (SetData 1) or the event's end (9) keeps
// PERSISTENT_DATA_BATTERED_HILT (1003), after which the event never runs again. Uther shows at the altar, halts the
// character, summons Quel'Delar (69966 at spell_target_position: 5296.53 1992.97 712.7), runs aside and kneels; Quel'Delar
// (PortHorQuelDelar) flies its path, lands, turns attackable and attacks; at its death Uther speaks his outro and is gone.
// Deviations: the altar bunny's Essence of the Captured (70720), Uther's Holy Light visual (73036), his kneeling stand state
// and Quel'Delar's Will's own effect (70698) are not carried; Quel'Delar's run speed of step 4 is not changed.
void horHilt(uint32_t instanceId,uint32_t data) {
    if(!instanceId||horPersistent(instanceId,3))return;
    auto& st=horState(instanceId);
    auto* quel=horCreature(instanceId,37158u);
    switch(data) {
        case 1:horStorePersistent(instanceId,3);break;
        case 2:
            if(st.batteredHiltStatus)break;
            st.batteredHiltStatus|=1u;
            horUtherHilt(instanceId,1,3000);
            break;
        case 3:
            if(!(st.batteredHiltStatus&1u)||(st.batteredHiltStatus&2u))break;
            st.batteredHiltStatus|=2u;
            horUtherHilt(instanceId,3,5500);
            break;
        case 5:horUtherHilt(instanceId,6,3000);break;
        case 6:if(quel&&!quel->dead){quel->npcWalking=false;npcMovePoint(*quel,100,quel->x,quel->y,707.70f);}break; // MoveLand
        case 7:
            if(quel&&!quel->dead) {
                quel->npcReactState=2;npcSetUnitFlags(*quel,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);
                npcEraseBuffs(*quel,[](const LocalNpcBuff& b){return b.spellId==70300u;});
            }
            break;
        case 8:if(quel&&!quel->dead)zoneInCombat(*quel,instancePortPlayers());break;
        case 9:horStorePersistent(instanceId,3);st.batteredHiltStatus|=4u;break;
        default:break;
    }
}
/// UtherBatteredHiltEvent(step) delayMs from now.
void horUtherHilt(uint32_t instanceId,uint8_t step,uint32_t delayMs) {
    auto* uther=horCreature(instanceId,HallsOfReflectionInstance::kUther);if(!uther)return;
    creatureTimedEvent(uther->guid,delayMs,[instanceId,step](Impl& gg,LocalRealmNpc& u,const std::vector<LocalRealmPlayer*>& players) {
        switch(step) {
            case 1:
                u.x=5300.53f;u.y=1987.80f;u.z=707.70f;u.orientation=3.89f;gg.npcMoveIdle(u);u.npcHidden=false;
                gg.horUtherHilt(instanceId,2,1000);break;
            case 2:gg.horTalk(&u,16);break; // SAY_BATTERED_HILT_HALT
            case 3:
                gg.npcSummonAt(u.mapId,u.instanceId,u.guid,37158u,5296.53f,1992.97f,712.7f,3.98f,kLocalSummonManual,0u,69966u,players);
                gg.horTalk(&u,17); // SAY_BATTERED_HILT_REALIZE
                gg.horHilt(instanceId,4);
                gg.horTalk(gg.horCreature(instanceId,37158u),0); // EMOTE_QUEL_SPAWN
                gg.horUtherHilt(instanceId,4,3500);break;
            case 4:u.npcWalking=false;gg.npcMovePoint(u,0,5337.53f,1981.21f,709.32f);gg.horUtherHilt(instanceId,5,6000);break;
            case 5:u.orientation=2.82f;break;
            case 6:gg.horHilt(instanceId,6);gg.horUtherHilt(instanceId,7,2000);break;
            case 7:gg.horHilt(instanceId,7);gg.horTalk(gg.horCreature(instanceId,37158u),1);gg.horUtherHilt(instanceId,8,4000);break; // EMOTE_QUEL_PREPARE
            case 8:u.npcReactState=2;gg.npcSetUnitFlags(u,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);gg.horHilt(instanceId,8);break;
            case 9:gg.horTalk(&u,18);gg.horUtherHilt(instanceId,10,11000);break;  // SAY_BATTERED_HILT_OUTRO1
            case 10:gg.horTalk(&u,19);gg.horUtherHilt(instanceId,11,7500);break; // OUTRO2
            case 11:gg.horTalk(&u,20);gg.horUtherHilt(instanceId,12,8000);break; // OUTRO3
            case 12:gg.horTalk(&u,21);gg.horUtherHilt(instanceId,13,5000);break; // OUTRO4
            case 13:gg.horUtherHilt(instanceId,14,3000);break; // (SPELL_UTHER_HOLY_LIGHT_VISUAL not carried)
            case 14:
                u.npcReactState=0;gg.npcSetUnitFlags(u,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,true);u.npcHidden=true;
                u.x=u.homeX;u.y=u.homeY;u.z=u.homeZ;gg.npcMoveIdle(u);
                gg.horHilt(instanceId,9);break;
            default:break;
        }
    });
}
void horShowBoss(uint32_t instanceId,uint32_t entry,float x,float y,float z,float o,const float* to) {
    auto* b=horCreature(instanceId,entry);if(!b)return;
    b->x=x;b->y=y;b->z=z;b->orientation=o;npcMoveIdle(*b);b->npcHidden=false;
    if(!b->dead){b->npcWalking=true;npcMovePoint(*b,0,to[0],to[1],to[2]);}
}
void horUpdate(uint32_t elapsedMs) {
    using I=HallsOfReflectionInstance;
    for(auto& [instanceId,st]:hallsOfReflectionStates) {
        horScanCreatures(instanceId);
        bool havePlayers=false;
        for(const auto* p:instancePortPlayers())if(p&&p->mapId==I::kMap&&p->instanceId==instanceId)havePlayers=true;
        if(!havePlayers)continue;
        if(st.playerCheckTimer<=elapsedMs) {
            st.playerCheckTimer=5000;
            if(horPersistent(instanceId,I::kPersistentIntro)&&bossState(instanceId,I::kBossMarwyn)!=kLocalBossDone) {
                if(st.waveNumber||st.nextWaveTimer) {
                    bool allDead=true,outOfRange=false;
                    for(const auto* p:instancePortPlayers()) {
                        if(!p||p->mapId!=I::kMap||p->instanceId!=instanceId)continue;
                        if(!p->dead&&p->health)allDead=false;
                        if(distance2(p->x,p->y,0.f,I::kCenter[0],I::kCenter[1],0.f)>70.5f*70.5f){outOfRange=true;break;}
                    }
                    if(allDead||outOfRange)horHandleWaveWipe(instanceId);
                } else if(!st.waveResumeTimer) {
                    bool allInRange=false,any=false;
                    for(const auto* p:instancePortPlayers()) {
                        if(!p||p->mapId!=I::kMap||p->instanceId!=instanceId)continue;
                        if(!any){any=true;allInRange=true;}
                        if(distance2(p->x,p->y,0.f,I::kCenter[0],I::kCenter[1],0.f)>40.f*40.f||p->dead||!p->health){allInRange=false;break;}
                    }
                    if(allInRange){st.waveResumeTimer=1;st.waveResumeStep=0;}
                }
            }
        } else st.playerCheckTimer-=elapsedMs;
        if(st.nextWaveTimer) {
            if(st.nextWaveTimer<=elapsedMs){st.nextWaveTimer=0;horStartNextWave(instanceId);}
            else st.nextWaveTimer-=elapsedMs;
        }
        if(st.waveResumeTimer) {
            if(st.waveResumeTimer<=elapsedMs) {
                switch(st.waveResumeStep) {
                    case 0:
                        horShowBoss(instanceId,I::kFalric,5274.9f,2039.2f,709.319f,5.4619f,I::kFalricMove);
                        horShowBoss(instanceId,I::kMarwyn,5343.77f,1973.86f,709.319f,2.35173f,I::kMarwynMove);
                        horTalk(horCreature(instanceId,I::kMarwyn),6); // EMOTE_MARWYN_INTRO_SPIRIT
                        ++st.waveResumeStep;st.waveResumeTimer=7500;
                        break;
                    case 1:
                        if(auto* f=horCreature(instanceId,I::kFalric)) {
                            if(!f->dead)horTalk(f,6); // SAY_FALRIC_INTRO_2
                            else horTalk(horCreature(instanceId,I::kMarwyn),7); // SAY_MARWYN_WIPE_AFTER_FALRIC
                        }
                        horSetData(instanceId,I::kActionShowTrash,1);
                        st.waveResumeStep=0;st.waveResumeTimer=0;st.nextWaveTimer=7000;
                        break;
                    default:
                        for(size_t i=0;i<st.trash.size();++i)if(auto* c=npc(st.trash[i]))c->npcHidden=true;
                        if(auto* f=horCreature(instanceId,I::kFalric))f->npcHidden=true;
                        if(auto* m=horCreature(instanceId,I::kMarwyn))m->npcHidden=true;
                        st.waveResumeStep=0;st.waveResumeTimer=0;
                        break;
                }
            } else st.waveResumeTimer-=elapsedMs;
        }
        if(st.outroStep) { // 4.1481 UpdateOutro
            if(st.outroTimer<=elapsedMs)horUpdateOutro(instanceId);
            else st.outroTimer-=elapsedMs;
        }
    }
}

// ---------------------------------------------------------------- Halls of Reflection, part two
/// 4.1481 instance_halls_of_reflection's second part: the Lich King escape and the Spiritual Reflections.
/// OnCreatureCreate (each creature once):
///   * The second Lich King (36954) is out of sight until PERSISTENT_DATA_FROSTSWORN_GENERAL, and out of sight with
///     DATA_LICH_KING DONE. He keeps 3/4 of his health.
///   * The second leader (37554, Jaina 36955 in an Alliance instance) is respawned at 1/20 of her health and out of sight
///     until the General.
///   * Leader before PERSISTENT_DATA_LK_INTRO: without gossip and quest flags.
///   * Leader after it, with the Lich King not DONE: gossip only, at LeaderEscapePos.
///   * Leader with DATA_LICH_KING DONE: at the path's end.
///   * The Spiritual Reflections (up to five) and the four Ice Wall Targets (by their x) are recorded.
/// SetData:
///   * DATA_FROSTSWORN_GENERAL DONE shows both.
///   * ACTION_SPIRITUAL_REFLECTIONS_COPY: a reflection for each living character, respawned and shown.
///   * ACTION_SPIRITUAL_REFLECTIONS_ACTIVATE: the shown ones join the zone's combat and go to the General.
///   * ACTION_SPIRITUAL_REFLECTIONS_HIDE: they evade.
///   * DATA_LK_INTRO (at_hor_shadow_throne, area trigger 5605) keeps PERSISTENT_DATA_LK_INTRO and starts the leader's intro.
///   * ACTION_START_LK_FIGHT: DATA_LICH_KING IN_PROGRESS.
///   * ACTION_STOP_LK_FIGHT (the Lich King's check finds no character left): both creatures back as they were, the leader
///     alive with her gossip, DATA_LICH_KING FAIL.
/// SetBossState(DATA_LICH_KING, DONE) starts the outro (UpdateOutro, the reference's steps and timers):
///   * the Lich King at the next-to-last point casts Harvest Soul at the leader at the last one;
///   * 15.5 s later the cave-in shuts and the Lich King leaves;
///   * the leader walks to WalkCaveInPos with her gossip, says her final line and the cave-in opens;
///   * 11 s later every character gets the Wrath of the Lich King credit (38211), Jaina says her second line, and the
///     leader becomes a quest giver.
/// Deviations:
///   * The gunship transports (The Skybreaker 201598 / Orgrim's Hammer 201599, MotionTransport) are not carried by the
///     realm, so their ship captains' lines are not said and the cannon fire (70017, a spell script the generator refuses)
///     is not cast.
///   * The Captain's Chest (201710, 202336 in heroic), spawned on the transport maps 712 / 713, is placed by the instance
///     at AllyChestPos / HordeChestPos when the stairs would be laid; the stairs (201709 / 202211, door objects) are
///     not placed.
///   * The heroic PermBindAllPlayers, the timed achievement and the achievement check (72830) are not run.
///   * The Ice Walls (201385, door objects summoned by 69767) are not placed; each wall's fight runs as in the reference.
///   * The emote states, sheath, walk flags and run speeds of both creatures are not kept.
///   * The leader's buffs and the Lich King's prison or binding (69787 / 70188 / 69708 / 70194, refused by the generator)
///     are not cast.
///   * The reflections do not copy the characters: the clone and name spells 69828 / 69837 copy a character's model,
///     name and weapons onto the creature, which the realm's creatures cannot show. They fight with their own model and
///     run to the General instead of jumping (no flying while shown).
LocalRealmNpc* horLeaderSecond(uint32_t instanceId) {
    if(auto* l=horCreature(instanceId,HallsOfReflectionInstance::kSylvanas2))return l;
    return horCreature(instanceId,HallsOfReflectionInstance::kJaina2);
}
uint64_t horIceWallTarget(uint32_t instanceId,uint8_t index){return index<4?horState(instanceId).iceWallTargets[index]:0;}
bool horLichKingFightActive(uint32_t instanceId){auto it=hallsOfReflectionStates.find(instanceId);return it!=hallsOfReflectionStates.end()&&it->second.lkFightActive;}
bool horHeroic(uint32_t instanceId) const {for(const auto& i:instances)if(i.id==instanceId)return i.difficulty==1;return false;}
/// Creature::UpdatePosition + StopMovingOnCurrentPos.
void horPlace(LocalRealmNpc& m,float x,float y,float z,float o){m.x=x;m.y=y;m.z=z;m.orientation=o;npcMoveIdle(m);}
void horClearCombat(LocalRealmNpc& m){for(auto& e:m.threat)e=LocalNpcThreat{};m.targetGuid=0;npcCancelChannelOrCast(m);}
void horRemoveAllAuras(LocalRealmNpc& m){npcEraseBuffs(m,[](const LocalNpcBuff&){return true;});}
void horSetFlags(LocalRealmNpc& m,uint32_t set,uint32_t clear){m.npcFlagsOverride=(npcEffectiveFlags(m)&~clear)|set;m.npcFlagsOverridden=true;}
void horLichKingCreate(uint32_t instanceId,LocalRealmNpc& c) {
    using I=HallsOfReflectionInstance;
    if(!horPersistent(instanceId,I::kPersistentGeneral))c.npcHidden=true;
    // !PERSISTENT_DATA_LK_INTRO: EMOTE_ONESHOT_ATTACK2HTIGHT and Soul Reaper on himself (the emote state is not kept; the
    // cast is cosmetic before the fight and not made). LK_INTRO without DONE: Ice Prison / Dark Binding on himself (refused).
    if(bossState(instanceId,I::kBossLichKing)==kLocalBossDone)c.npcHidden=true;
    c.health=c.maxHealth*3/4;c.npcReactState=0; // NullCreatureAI: never attacks on its own
}
void horLeaderSecondCreate(uint32_t instanceId,LocalRealmNpc& c) {
    using I=HallsOfReflectionInstance;using P=HallsOfReflectionPartTwo;
    auto& st=horState(instanceId);
    if(c.dead)c.respawnTimer=0.f; // Respawn()
    if(st.team==0)npcUpdateTemplate(c,I::kJaina2,false);
    c.health=std::max<uint32_t>(1,c.maxHealth/20);c.npcReactState=0;
    if(!horPersistent(instanceId,I::kPersistentGeneral))c.npcHidden=true;
    if(!horPersistent(instanceId,I::kPersistentLkIntro))horSetFlags(c,0,3u); // RemoveNpcFlag(GOSSIP | QUESTGIVER)
    else if(bossState(instanceId,I::kBossLichKing)!=kLocalBossDone) {
        horSetFlags(c,1u,2u); // RemoveNpcFlag(QUESTGIVER), SetNpcFlag(GOSSIP)
        horPlace(c,P::kLeaderEscape[0],P::kLeaderEscape[1],P::kLeaderEscape[2],P::kLeaderEscape[3]);
    } else {
        const auto& e=P::kPath[P::kPathWpCount-1];horPlace(c,e[0],e[1],e[2],e[3]);
    }
}
/// at_hor_shadow_throne (area trigger 5605): the General done and the Lich King's intro not yet run.
void horShadowThrone(uint32_t instanceId) {
    using I=HallsOfReflectionInstance;
    if(horPersistent(instanceId,I::kPersistentGeneral)&&!horPersistent(instanceId,I::kPersistentLkIntro))
        horSetData(instanceId,I::kDataLkIntro,kLocalBossDone);
}
void horSetDataPartTwo(uint32_t instanceId,uint32_t type,uint32_t data) {
    using I=HallsOfReflectionInstance;using P=HallsOfReflectionPartTwo;
    auto& st=horState(instanceId);
    const auto& players=instancePortPlayers();
    (void)data;
    switch(type) {
        case I::kActionReflectionsCopy: {
            size_t idx=0;
            for(const auto* p:players) {
                if(idx>=st.reflections.size()||!p||p->mapId!=I::kMap||p->instanceId!=instanceId||p->dead||!p->health)continue;
                auto* r=npc(st.reflections[idx++]);if(!r)continue;
                if(r->dead)r->respawnTimer=0.f; // Respawn()
                r->npcHidden=false;             // SetVisible(true); the character's model, name and weapons are not copied
            }
            break;}
        case I::kActionReflectionsActivate: {
            auto* general=horCreature(instanceId,I::kGeneral);if(!general)break;
            const float gx=general->x,gy=general->y,gz=general->z;
            for(const auto guid:st.reflections)if(auto* r=npc(guid);r&&!r->dead&&!r->npcHidden) {
                zoneInCombat(*r,players);
                npcMovePoint(*r,0,gx,gy,gz); // MoveJump to the General: a run here
            }
            break;}
        case I::kActionReflectionsHide:
            for(const auto guid:st.reflections)if(auto* r=npc(guid))r->smartEvadeRequested=true;
            break;
        case I::kDataLkIntro:
            horStorePersistent(instanceId,I::kPersistentLkIntro);
            if(auto* l=horLeaderSecond(instanceId))if(auto* ai=ensureCreatureAI(*l,players))ai->doAction(0); // ACTION_START_INTRO
            break;
        case I::kActionStartLkFight:
            setBossState(instanceId,I::kBossLichKing,kLocalBossInProgress);
            st.lkFightActive=true;
            break;
        case I::kActionStopLkFight: {
            if(!st.lkFightActive)break;
            if(auto* l=horLeaderSecond(instanceId)) {
                if(l->dead){l->respawnTimer=0.f;if(st.team==0)npcUpdateTemplate(*l,I::kJaina2,false);}
                horClearCombat(*l);
                horPlace(*l,P::kLeaderEscape[0],P::kLeaderEscape[1],P::kLeaderEscape[2],P::kLeaderEscape[3]);
                horSetFlags(*l,1u,2u);
                l->health=std::max<uint32_t>(1,l->maxHealth/20);
                if(auto* ai=ensureCreatureAI(*l,players))ai->reset();
            }
            if(auto* lk=horCreature(instanceId,I::kLichKingBoss)) {
                horClearCombat(*lk);
                horPlace(*lk,lk->homeX,lk->homeY,lk->homeZ,lk->orientation);
                horRemoveAllAuras(*lk); // the prison or binding it gets again is refused
                if(auto* ai=ensureCreatureAI(*lk,players))ai->reset();
            }
            st.lkFightActive=false;
            setBossState(instanceId,I::kBossLichKing,kLocalBossFail);
            st.outroTimer=0;st.outroStep=0;
            break;} // [[fallthrough]] to ACTION_DELETE_ICE_WALL: no wall object is placed (see above)
        case I::kActionDeleteIceWall:break;
        default:break;
    }
}
void horLichKingDone(uint32_t instanceId) {
    using I=HallsOfReflectionInstance;
    auto& st=horState(instanceId);
    if(auto* lk=horCreature(instanceId,I::kLichKingBoss)){for(auto& e:lk->threat)e=LocalNpcThreat{};lk->targetGuid=0;}
    st.lkFightActive=false;st.outroStep=1;st.outroTimer=0;
}
void horUpdateOutro(uint32_t instanceId) {
    using I=HallsOfReflectionInstance;using P=HallsOfReflectionPartTwo;
    auto& st=horState(instanceId);
    const auto& players=instancePortPlayers();
    const bool alliance=st.team==0;
    auto* lk=horCreature(instanceId,I::kLichKingBoss);
    auto* leader=horLeaderSecond(instanceId);
    switch(st.outroStep) {
        case 1:
            if(lk) {
                const auto& a=P::kPath[P::kPathWpCount-2];horPlace(*lk,a[0],a[1],a[2],a[3]);
                horRemoveAllAuras(*lk);lk->npcHidden=false;
                if(leader) {
                    const auto& b=P::kPath[P::kPathWpCount-1];horPlace(*leader,b[0],b[1],b[2],b[3]);
                    horRemoveAllAuras(*leader);leader->npcHidden=false;
                    if(auto* ai=ensureCreatureAI(*lk,players))ai->castSpell(leader->guid,70070); // SPELL_HARVEST_SOUL
                }
            }
            ++st.outroStep;st.outroTimer=500;break;
        case 2: // sTransportMgr->CreateTransport (the gunship): not carried
            ++st.outroStep;st.outroTimer=alliance?10000:10500;break;
        case 3: // the captain's SAY_FIRE_* and the leader's cannon fire 70017 are not run (see above)
            if(leader)horRemoveAllAuras(*leader);
            if(lk){npcCancelChannelOrCast(*lk);horRemoveAllAuras(*lk);}
            ++st.outroStep;st.outroTimer=5000;break;
        case 4:instanceHandleGameObject(I::kMap,instanceId,I::kGoCaveIn,false);++st.outroStep;st.outroTimer=3000;break;
        case 5:
            if(lk){horClearCombat(*lk);lk->npcHidden=true;}
            ++st.outroStep;st.outroTimer=1000;break;
        case 6:++st.outroStep;st.outroTimer=3500;break; // the transport's EnableMovement(true)
        case 7:
            if(leader) { // the stairs are not placed; the transport's chest is placed here (see above)
                const auto& c=alliance?P::kAllyChest:P::kHordeChest;
                summonObject(*leader,horHeroic(instanceId)?I::kGoChestHeroic:I::kGoChestNormal,c[0],c[1],c[2],c[3],0,false,0,0,players);
            }
            ++st.outroStep;st.outroTimer=1000;break;
        case 8: // the captain's SAY_ONBOARD_* is not said
            if(leader) {
                leader->npcWalking=true;npcMovePoint(*leader,0,P::kWalkCaveIn[0],P::kWalkCaveIn[1],P::kWalkCaveIn[2]);
                horSetFlags(*leader,1u,0);
            }
            ++st.outroStep;st.outroTimer=6000;break;
        case 9:
            horTalk(leader,alliance?7:8); // SAY_JAINA_FINAL_1 / SAY_SYLVANA_FINAL
            instanceHandleGameObject(I::kMap,instanceId,I::kGoCaveIn,true);
            ++st.outroStep;st.outroTimer=11000;break;
        case 10:
            ++st.outroStep;st.outroTimer=0;
            for(auto* p:players)if(p&&p->mapId==I::kMap&&p->instanceId==instanceId)npcKillCredit(*p,I::kWrathCredit);
            if(alliance&&leader){horTalk(leader,8);st.outroTimer=10000;} // SAY_JAINA_FINAL_2
            break;
        case 11:
            if(leader)horSetFlags(*leader,2u,0);
            ++st.outroStep;st.outroTimer=300000;break;
        case 12:st.outroStep=0;st.outroTimer=0;break;
        default:st.outroStep=0;break;
    }
}

// ---------------------------------------------------------------- Battle for Mount Hyjal
// port-instance 534 instance_hyjal Kalimdor/CavernsOfTime/BattleForMountHyjal/instance_hyjal.cpp
/// 4.1477 instance_mount_hyjal_InstanceMapScript's wave event. Jaina's (or Thrall's) gossip sends DATA_RESET_WAVES then
/// DATA_SPAWN_WAVES: the first boss not done picks the waves (Winterchill: creature_summon_groups 0-8 of the map, Anetheron
/// 9-17), the base's creatures come back when no wave stood, and Map::SummonCreatureGroup brings one group at once, then each
/// after its timer (hyjalWaveTimers: 130 s, the eighth 190 s, the ninth the boss). Each summoned wave creature takes the boss
/// wave as its DoAction (OnCreatureCreate: the charge into the base) and counts as trash; the last trash killed brings the
/// next group at once (SetData(DATA_SPAWN_WAVES)). A boss's death resets the waves and gives Jaina and Thrall their gossip
/// back; Jaina's death (DATA_RESET_ALLIANCE), Thrall's (DATA_RESET_HORDE), Tyrande's (DATA_RESET_NIGHT_ELF) or an instance
/// with no character in it while a boss is engaged (the 30 s check) despawn the bases not yet won (respawning 300 s later),
/// the waves and the bosses' summons, and set the wave's boss NOT_STARTED. With Winterchill and Anetheron done, Jaina's
/// gossip walks her retreat path; its end (DATA_ALLIANCE_RETREAT) gathers the Alliance base around her, despawns it 21 s
/// later and sends the overrun waves (groups 36-38, 10 s and 6 s apart; their creatures charge the Alliance base).
/// 4.1482 the Horde base's waves (groups 18-35, Kaz'rogal and Azgalor), Thrall's success (his creature group 0: Jaina's
/// IsSummonedBy sends DATA_HORDE_RETREAT), the Horde retreat's overrun (39-41) and the Infernals: DATA_SPAWN_INFERNALS
/// gives each Infernal Target (21075, SmartAI) SetData(21, 2) for the first two, SetData(21, 1) for the others; with
/// Kaz'rogal done and Azgalor not, the waves' scheduler sends it before the third, fourth and seventh wave's increment.
/// 4.1530 the Night Elf wave (group 42, one wave at once): Archimonde's pull sends DATA_SPAWN_WAVES (his port), his evade
/// DATA_RESET_NIGHT_ELF. A boss wave whose creature_summon_groups are not carried does not start. Not kept: the world-state counters (waves,
/// enemies), the first Winterchill wave's reputation-free creatures (SetReputationRewardDisabled), the Ancient Gems and
/// Roaring Flames shown at a retreat (the objects are hidden at their creation in the reference; not carried here), the
/// Nordrassil water's Eternal Silence (42201 is refused). The wave state is the running session's alone (the reference saves
/// only the boss states).
struct HyjalInstance {
    enum : uint32_t { kMap=534, kToBeDecided=5,
                      kDataWinterchill=0, kDataAnetheron=1, kDataKazrogal=2, kDataAzgalor=3, kDataArchimonde=4,
                      kDataAllianceRetreat=11, kDataHordeRetreat=12, kDataSpawnWaves=20, kDataSpawnInfernals=21,
                      kDataResetAlliance=22, kDataResetHorde=23, kDataResetNightElf=24, kDataResetWaves=25,
                      kJaina=17772, kThrall=17852, kTyrande=17948, kInfernalTarget=21075,
                      kStartWinterchill=0, kStartAnetheron=9, kStartKazrogal=18, kStartAzgalor=27, kStartAllianceRetreat=36,
                      kStartHordeRetreat=39, kStartNightElf=42, kMaxWavesStandard=9, kMaxWavesRetreat=3, kMaxWavesNightElf=1 };
    static constexpr uint32_t kAllianceBase[]={17931,17920,17919,17921,17928,17922,17772};
    static constexpr uint32_t kHordeBase[]={17934,17936,17932,18036,17933,17935,17937,17852};
    static constexpr uint32_t kNightElfBase[]={3794,3795,18487,18486,18485,17943,17945,17944,17948};
    static constexpr uint32_t kWaveCreatures[]={17767,17808,17888,17842,17899,17898,17895,17905,17897,17916,17906,17907,17908}; // OnCreatureCreate's DoAction
    static constexpr uint32_t kTrash[]={17899,17898,17895,17905,17897,17906,17907,17908,17916}; // OnUnitDeath's counted trash
    static constexpr uint32_t kBossSummons[]={17818,17864,17854,18001}; // _summonedNPCs: Towering Infernal, Lesser Doomguard, Dire Wolf, Water Elemental
    // hyjalWaveTimers / hyjalRetreatTimers / hyjalNightElfWaveTimers (ms).
    static constexpr uint32_t kWaveTimers[4][9]={{130000,130000,130000,130000,130000,130000,130000,190000,0},
        {130000,130000,130000,130000,130000,130000,130000,190000,0},{130000,155000,130000,155000,130000,130000,155000,225000,0},
        {130000,190000,190000,190000,130000,155000,190000,225000,0}};
    static constexpr uint32_t kRetreatTimers[2][3]={{10000,6000,0},{10000,40000,0}};
    static constexpr uint32_t kNightElfTimers[1]={0};
};
static constexpr uint32_t kDataSpawnInfernalsId=21; // hyjal.h DATA_SPAWN_INFERNALS, the Infernal Target's SMART_EVENT_DATA_SET id
struct HyjalState {
    uint32_t bossWave=HyjalInstance::kToBeDecided,retreat=0;
    int32_t trash=0;
    uint8_t currentWave=0;
    bool initialWaves=false;
    // ScheduleWaves: the CONTEXT_GROUP_WAVES task.
    bool wavesScheduled=false; uint32_t waveTimerMs=0,startWaves=0,maxWaves=0; const uint32_t* timers=nullptr;
    bool emptyCheck=false; uint32_t emptyCheckMs=0; // the 30 s IsEncounterInProgress check
    uint32_t retreatDespawnMs=0; uint32_t retreatSide=0; // the 21 s despawn of the retreating base
    std::set<uint64_t> encounterNPCs;
};
std::map<uint32_t,HyjalState> hyjalStates;
HyjalState& hyjalState(uint32_t instanceId){return hyjalStates[instanceId];}
uint8_t hyjalWaveStatus(uint32_t instanceId){auto it=hyjalStates.find(instanceId);return it==hyjalStates.end()?0:it->second.currentWave;}
template<class Fn> void hyjalForEach(uint32_t instanceId,const uint32_t* entries,size_t count,Fn fn,bool despawned=false) {
    for(auto& m:npcs)if(m.mapId==HyjalInstance::kMap&&m.instanceId==instanceId&&!m.npcUnsummoned&&(despawned||!m.npcDespawned)&&
                        std::find(entries,entries+count,m.entry)!=entries+count)fn(m);
}
/// Creature::DespawnOrUnsummon(0, respawn): a spawn leaves and returns after `respawnSeconds` (0: its own delay), a summon goes.
void hyjalDespawn(LocalRealmNpc& m,uint32_t respawnSeconds) {
    const auto& players=instancePortPlayers();
    if(m.npcSummonType){if(!m.npcUnsummoned)npcUnsummon(m,players);return;}
    if(m.npcDespawned||m.dead)return;
    m.npcDespawnRespawnSeconds=respawnSeconds;npcForceDespawn(m,players);
}
/// Creature::Respawn of a base's creature (dead or despawned; a summon stays as it is).
void hyjalRespawn(LocalRealmNpc& m){if(m.dead&&!m.npcSummonType)m.respawnTimer=0.f;}
bool hyjalIsEncounterInProgress(uint32_t instanceId) {
    for(uint32_t b=0;b<5;++b)if(bossState(instanceId,b)==kLocalBossInProgress)return true;
    return false;
}
/// Map::SummonCreatureGroup(group) and OnCreatureCreate for each creature of the group.
void hyjalSummonGroup(uint32_t instanceId,uint32_t group) {
    auto& st=hyjalState(instanceId);
    const auto& players=instancePortPlayers();
    const auto [begin,end]=localMapSummonGroup(HyjalInstance::kMap,group);
    for(const auto* m=begin;m!=end;++m) {
        auto* cr=npcSummonAt(HyjalInstance::kMap,instanceId,0,m->entry,m->x,m->y,m->z,m->o,uint8_t(m->type),m->timeMs,0,players);
        if(!cr)continue;
        const uint64_t guid=cr->guid;
        if(std::find(std::begin(HyjalInstance::kWaveCreatures),std::end(HyjalInstance::kWaveCreatures),m->entry)==std::end(HyjalInstance::kWaveCreatures))continue;
        const int32_t action=st.bossWave!=HyjalInstance::kToBeDecided?int32_t(st.bossWave):st.retreat?int32_t(st.retreat):-1;
        if(action>=0)if(auto* ai=ensureCreatureAI(*cr,players))ai->doAction(action);
        if(st.bossWave!=HyjalInstance::kToBeDecided){++st.trash;st.encounterNPCs.insert(guid);}
    }
    LOG_INFO("[LOCAL_INSTANCE_PORT] hyjal group instance=",instanceId," group=",group," trash=",st.trash);
}
void hyjalScheduleWaves(uint32_t instanceId,uint32_t startWaves,uint32_t maxWaves,const uint32_t* timers) {
    auto& st=hyjalState(instanceId);
    st.trash=0;
    st.wavesScheduled=true;st.waveTimerMs=1;st.startWaves=startWaves;st.maxWaves=maxWaves;st.timers=timers;
}
void hyjalSetData(uint32_t instanceId,uint32_t type,uint32_t data) {
    auto& st=hyjalState(instanceId);
    switch(type) {
        case HyjalInstance::kDataAllianceRetreat:
        case HyjalInstance::kDataHordeRetreat: {
            const bool alliance=type==HyjalInstance::kDataAllianceRetreat;
            st.bossWave=HyjalInstance::kToBeDecided;st.retreat=type;
            // Move all the base's creatures near Jaina (the Horde retreat too gathers around her).
            if(auto* jaina=instanceCreature(HyjalInstance::kMap,instanceId,HyjalInstance::kJaina)) {
                const float jx=jaina->x,jy=jaina->y,jz=jaina->z;
                const auto gather=[&](LocalRealmNpc& m){
                    if(m.dead)return;
                    const float a=std::atan2(m.y-jy,m.x-jx);
                    m.npcWalking=true;npcMovePoint(m,1,jx+10.f*std::cos(a),jy+10.f*std::sin(a),jz);
                };
                if(alliance)hyjalForEach(instanceId,HyjalInstance::kAllianceBase,std::size(HyjalInstance::kAllianceBase),gather);
                else hyjalForEach(instanceId,HyjalInstance::kHordeBase,std::size(HyjalInstance::kHordeBase),gather);
            }
            st.retreatDespawnMs=21000;st.retreatSide=type;
            hyjalScheduleWaves(instanceId,alliance?HyjalInstance::kStartAllianceRetreat:HyjalInstance::kStartHordeRetreat,
                               HyjalInstance::kMaxWavesRetreat,HyjalInstance::kRetreatTimers[alliance?0:1]);
            LOG_INFO("[LOCAL_INSTANCE_PORT] hyjal retreat instance=",instanceId," alliance=",alliance);
            break;
        }
        case HyjalInstance::kDataSpawnWaves: {
            st.retreat=0;
            struct Choice { uint32_t boss,start; const uint32_t* timers; uint32_t maxWaves; const uint32_t* base; size_t baseCount; };
            const Choice choices[]={
                {HyjalInstance::kDataWinterchill,HyjalInstance::kStartWinterchill,HyjalInstance::kWaveTimers[0],HyjalInstance::kMaxWavesStandard,HyjalInstance::kAllianceBase,std::size(HyjalInstance::kAllianceBase)},
                {HyjalInstance::kDataAnetheron,HyjalInstance::kStartAnetheron,HyjalInstance::kWaveTimers[1],HyjalInstance::kMaxWavesStandard,HyjalInstance::kAllianceBase,std::size(HyjalInstance::kAllianceBase)},
                {HyjalInstance::kDataKazrogal,HyjalInstance::kStartKazrogal,HyjalInstance::kWaveTimers[2],HyjalInstance::kMaxWavesStandard,HyjalInstance::kHordeBase,std::size(HyjalInstance::kHordeBase)},
                {HyjalInstance::kDataAzgalor,HyjalInstance::kStartAzgalor,HyjalInstance::kWaveTimers[3],HyjalInstance::kMaxWavesStandard,HyjalInstance::kHordeBase,std::size(HyjalInstance::kHordeBase)},
                {HyjalInstance::kDataArchimonde,HyjalInstance::kStartNightElf,HyjalInstance::kNightElfTimers,HyjalInstance::kMaxWavesNightElf,nullptr,0}};
            for(const auto& c:choices) {
                if(bossState(instanceId,c.boss)==kLocalBossDone)continue;
                // Not carried: the waves of a boss that is not ported (no creature_summon_groups rows of its first group).
                if(const auto [b,e]=localMapSummonGroup(HyjalInstance::kMap,c.start);b==e) {
                    LOG_INFO("[LOCAL_INSTANCE_PORT] hyjal waves not carried instance=",instanceId," boss=",c.boss);
                    break;
                }
                if(c.boss==HyjalInstance::kDataWinterchill)st.initialWaves=true;
                if(st.bossWave==HyjalInstance::kToBeDecided&&c.base)hyjalForEach(instanceId,c.base,c.baseCount,[&](LocalRealmNpc& m){hyjalRespawn(m);},true);
                st.bossWave=c.boss;
                hyjalScheduleWaves(instanceId,c.start,c.maxWaves,c.timers);
                break;
            }
            if(st.bossWave!=HyjalInstance::kToBeDecided){st.emptyCheck=true;st.emptyCheckMs=30000;}
            LOG_INFO("[LOCAL_INSTANCE_PORT] hyjal spawn waves instance=",instanceId," boss=",st.bossWave," wave=",unsigned(st.currentWave));
            break;
        }
        case HyjalInstance::kDataSpawnInfernals: {
            // the Infernal Targets in their creation order (_infernalTargets): the first two summon two Infernals.
            uint8_t doubleInfernalCount=2;
            const auto& players=instancePortPlayers();
            std::vector<uint64_t> targets;
            for(const auto& m:npcs)if(m.mapId==HyjalInstance::kMap&&m.instanceId==instanceId&&m.entry==HyjalInstance::kInfernalTarget&&
                                      !m.npcUnsummoned&&!m.npcDespawned&&!m.dead)targets.push_back(m.guid);
            for(const uint64_t guid:targets)if(auto* target=npc(guid)) {
                if(doubleInfernalCount>0){smartSetData(*target,kDataSpawnInfernalsId,2,0,players);--doubleInfernalCount;}
                else smartSetData(*target,kDataSpawnInfernalsId,1,0,players);
            }
            LOG_INFO("[LOCAL_INSTANCE_PORT] hyjal infernals instance=",instanceId," targets=",targets.size());
            break;
        }
        case HyjalInstance::kDataResetNightElf:
            if(auto* archimonde=instanceCreature(HyjalInstance::kMap,instanceId,17968))hyjalDespawn(*archimonde,300);
            [[fallthrough]];
        case HyjalInstance::kDataResetAlliance:
        case HyjalInstance::kDataResetHorde: {
            const auto despawn300=[&](LocalRealmNpc& m){hyjalDespawn(m,300);};
            if(bossState(instanceId,HyjalInstance::kDataAnetheron)!=kLocalBossDone)
                hyjalForEach(instanceId,HyjalInstance::kAllianceBase,std::size(HyjalInstance::kAllianceBase),despawn300);
            if(bossState(instanceId,HyjalInstance::kDataAzgalor)!=kLocalBossDone)
                hyjalForEach(instanceId,HyjalInstance::kHordeBase,std::size(HyjalInstance::kHordeBase),despawn300);
            hyjalForEach(instanceId,HyjalInstance::kNightElfBase,std::size(HyjalInstance::kNightElfBase),despawn300);
            for(auto& m:npcs)if(m.mapId==HyjalInstance::kMap&&m.instanceId==instanceId&&m.npcSummonType&&!m.npcUnsummoned&&
                                (st.encounterNPCs.count(m.guid)||std::find(std::begin(HyjalInstance::kBossSummons),std::end(HyjalInstance::kBossSummons),m.entry)!=std::end(HyjalInstance::kBossSummons)))
                npcUnsummon(m,instancePortPlayers());
            if(st.bossWave!=HyjalInstance::kToBeDecided&&bossState(instanceId,st.bossWave)!=kLocalBossDone)setBossState(instanceId,st.bossWave,kLocalBossNotStarted);
            hyjalSetData(instanceId,HyjalInstance::kDataResetWaves,0);
            break;
        }
        case HyjalInstance::kDataResetWaves:
            if(bossState(instanceId,HyjalInstance::kDataWinterchill)!=kLocalBossDone)st.initialWaves=true;
            st.wavesScheduled=false;
            st.encounterNPCs.clear();
            st.currentWave=0;st.trash=0;st.bossWave=HyjalInstance::kToBeDecided;st.retreat=0;
            LOG_INFO("[LOCAL_INSTANCE_PORT] hyjal reset waves instance=",instanceId);
            break;
        default:break;
    }
    (void)data;
}
/// ResetWaves: Jaina's and Thrall's gossip back, DATA_RESET_WAVES.
void hyjalResetWaves(uint32_t instanceId) {
    for(const uint32_t entry:{uint32_t(HyjalInstance::kJaina),uint32_t(HyjalInstance::kThrall)})
        if(auto* m=instanceCreature(HyjalInstance::kMap,instanceId,entry))npcSetFlags(*m,npcEffectiveFlags(*m)|1u);
    hyjalSetData(instanceId,HyjalInstance::kDataResetWaves,1);
}
void hyjalUnitDeath(LocalRealmNpc& n) {
    auto& st=hyjalState(n.instanceId);
    if(std::find(std::begin(HyjalInstance::kTrash),std::end(HyjalInstance::kTrash),n.entry)!=std::end(HyjalInstance::kTrash)) {
        if(n.npcSummonType&&st.bossWave!=HyjalInstance::kToBeDecided) {
            --st.trash;
            st.encounterNPCs.erase(n.guid);
            if(st.trash==0)hyjalSetData(n.instanceId,HyjalInstance::kDataSpawnWaves,1);
        }
        return;
    }
    switch(n.entry) {
        case 17767:st.initialWaves=false;[[fallthrough]]; // Winterchill
        case 17808:case 17888:case 17842:hyjalResetWaves(n.instanceId);break; // Anetheron, Kaz'rogal, Azgalor
        default:break;
    }
}
void hyjalUpdate(uint32_t elapsedMs) {
    for(auto& [instanceId,st]:hyjalStates) {
        if(st.retreatDespawnMs) {
            if(st.retreatDespawnMs>elapsedMs)st.retreatDespawnMs-=elapsedMs;
            else {
                st.retreatDespawnMs=0;
                const auto despawn=[&](LocalRealmNpc& m){hyjalDespawn(m,0);};
                if(st.retreatSide==HyjalInstance::kDataAllianceRetreat)hyjalForEach(instanceId,HyjalInstance::kAllianceBase,std::size(HyjalInstance::kAllianceBase),despawn);
                else hyjalForEach(instanceId,HyjalInstance::kHordeBase,std::size(HyjalInstance::kHordeBase),despawn);
            }
        }
        if(st.emptyCheck) {
            if(st.emptyCheckMs>elapsedMs)st.emptyCheckMs-=elapsedMs;
            else if(!hyjalIsEncounterInProgress(instanceId))st.emptyCheck=false;
            else {
                bool anyone=false;
                for(const auto* p:instancePortPlayers())if(p&&p->mapId==HyjalInstance::kMap&&p->instanceId==instanceId)anyone=true;
                if(!anyone){st.emptyCheck=false;hyjalSetData(instanceId,HyjalInstance::kDataResetAlliance,0);}
                else st.emptyCheckMs=30000;
            }
        }
        if(st.wavesScheduled) {
            if(st.waveTimerMs>elapsedMs){st.waveTimerMs-=elapsedMs;continue;}
            if(st.currentWave>=st.maxWaves){st.wavesScheduled=false;continue;}
            hyjalSummonGroup(instanceId,st.startWaves+st.currentWave);
            // the Infernals of the waves after Kaz'rogal (his death leaves Azgalor's waves): before waves 3, 4 and 7.
            if(bossState(instanceId,HyjalInstance::kDataKazrogal)==kLocalBossDone&&bossState(instanceId,HyjalInstance::kDataAzgalor)!=kLocalBossDone) {
                const uint32_t next=uint32_t(st.currentWave)+1;
                if(next==3||next==4||next==7)hyjalSetData(instanceId,HyjalInstance::kDataSpawnInfernals,1);
            }
            st.waveTimerMs=std::max<uint32_t>(1,st.timers[st.currentWave]);
            ++st.currentWave;
        }
    }
}

// ---------------------------------------------------------------- Karazhan
// port-instance 532 instance_karazhan EasternKingdoms/Karazhan/instance_karazhan.cpp
/// 4.1477 instance_karazhan_InstanceMapScript's opera part: the play drawn at the instance's creation (OperaEvent: Oz, Red
/// Riding Hood, Romulo and Julianne, GetData(DATA_OPERA_PERFORMANCE)), the Oz death count (SetData(DATA_OPERA_OZ_DEATHCOUNT):
/// SPECIAL one up, IN_PROGRESS back to 0), SetBossState(DATA_OPERA_PERFORMANCE): DONE opens both stage doors and credits the
/// opera's encounter (ENCOUNTER_CREDIT_KILL_CREATURE 16812), FAIL opens the left door, shuts the right one and the curtain
/// and brings Barnes back; a character entering finds the stage doors open once the opera is done (OnGameObjectCreate);
/// DoAction(ACTION_SCHEDULE_RAJ_CHECK) checks 10 s later whether Romulo and Julianne both lie (not selectable): both die.
/// 4.1530 Nightbane's summon (go_blackened_urn: nightbaneUrnUsed) and Aran's library door (his port) are carried.
/// P16 OnUnitDeath's optional boss (DATA_OPTIONAL_BOSS): while its state is TO_BE_DECIDED (BossInfo's initial state - this
/// realm's "not DONE"), the 50th death of the Servant Quarters' spiders, bats and beasts (OPTIONAL_BOSS_REQUIRED_DEATH_COUNT;
/// OptionalBossCount is not saved, as in the reference) summons one of Hyakiss the Lurker, Shadikith the Glider and Rokad the
/// Ravager (urand over the three entries) at its OptionalSpawn; its death sets the state DONE and PermBindAllPlayers.
/// Not run: the rest of instance_karazhan (the chess event, the side entrance's door, the Masters'
/// Terrace doors), the stage decorations (DATA_SPAWN_OPERA_DECORATIONS: objects not spawned by default, which
/// an instance object does not respawn here); the play drawn is the running session's (the reference's is drawn again at
/// each load of the instance too).
struct KarazhanInstance {
    enum : uint32_t { kMap=532, kBossOptional=3, kOptionalBossDeaths=50, kHyakiss=16179, kRokad=16181, kBossOpera=4, kDataOzDeathCount=13, kBarnes=16812, kJulianne=17534, kRomulo=17533,
                      kStageDoorLeft=184278, kStageDoorRight=184279, kCurtain=183932, kActionScheduleRajCheck=0 };
};
struct KarazhanState { uint32_t operaEvent=0,ozDeathCount=0,rajCheckMs=0,optionalBossCount=0; };
std::map<uint32_t,KarazhanState> karazhanStates;
KarazhanState& karazhanState(uint32_t instanceId) {
    auto [it,created]=karazhanStates.try_emplace(instanceId);
    if(created)it->second.operaEvent=smartRoll(1,3); // urand(EVENT_OZ, EVENT_RAJ)
    return it->second;
}
uint32_t karazhanOperaEvent(uint32_t instanceId){return instanceId?karazhanState(instanceId).operaEvent:0;}
uint32_t karazhanOzDeathCount(uint32_t instanceId){return instanceId?karazhanState(instanceId).ozDeathCount:0;}
void karazhanScheduleRajCheck(uint32_t instanceId){if(instanceId)karazhanState(instanceId).rajCheckMs=10000;}
void karazhanSetData(uint32_t instanceId,uint32_t type,uint32_t data) {
    if(type!=KarazhanInstance::kDataOzDeathCount)return;
    auto& st=karazhanState(instanceId);
    if(data==kLocalBossSpecial)++st.ozDeathCount;
    else if(data==kLocalBossInProgress)st.ozDeathCount=0;
}
void karazhanBossState(uint32_t instanceId,uint32_t bossId,uint8_t state) {
    if(bossId!=KarazhanInstance::kBossOpera)return;
    if(state==kLocalBossDone) {
        instanceHandleGameObject(KarazhanInstance::kMap,instanceId,KarazhanInstance::kStageDoorLeft,true);
        instanceHandleGameObject(KarazhanInstance::kMap,instanceId,KarazhanInstance::kStageDoorRight,true);
        updateEncounterState(instanceId,KarazhanInstance::kMap,0,KarazhanInstance::kBarnes);
    } else if(state==kLocalBossFail) {
        instanceHandleGameObject(KarazhanInstance::kMap,instanceId,KarazhanInstance::kStageDoorLeft,true);
        instanceHandleGameObject(KarazhanInstance::kMap,instanceId,KarazhanInstance::kStageDoorRight,false);
        instanceHandleGameObject(KarazhanInstance::kMap,instanceId,KarazhanInstance::kCurtain,false);
        // DoRespawnCreature(_barnesGUID, true): the despawned Barnes (his escort's end) comes back now.
        for(auto& m:npcs)if(m.entry==KarazhanInstance::kBarnes&&m.mapId==KarazhanInstance::kMap&&m.instanceId==instanceId&&m.dead&&!m.npcSummonType)m.respawnTimer=0.f;
    }
    LOG_INFO("[LOCAL_INSTANCE_PORT] karazhan opera instance=",instanceId," state=",unsigned(state)," play=",karazhanState(instanceId).operaEvent);
}
void karazhanPlayerEnter(uint32_t instanceId) {
    if(bossState(instanceId,KarazhanInstance::kBossOpera)!=kLocalBossDone)return;
    instanceHandleGameObject(KarazhanInstance::kMap,instanceId,KarazhanInstance::kStageDoorLeft,true);
    instanceHandleGameObject(KarazhanInstance::kMap,instanceId,KarazhanInstance::kStageDoorRight,true);
}
void karazhanUpdate(uint32_t elapsedMs) {
    for(auto& [instanceId,st]:karazhanStates) {
        if(!st.rajCheckMs)continue;
        if(st.rajCheckMs>elapsedMs){st.rajCheckMs-=elapsedMs;continue;}
        st.rajCheckMs=0;
        auto* julianne=instanceCreature(KarazhanInstance::kMap,instanceId,KarazhanInstance::kJulianne);
        auto* romulo=instanceCreature(KarazhanInstance::kMap,instanceId,KarazhanInstance::kRomulo);
        if(!julianne||!romulo||julianne->dead||romulo->dead)continue;
        if((npcUnitFlags(*julianne)&kLocalUnitFlagNotSelectable)&&(npcUnitFlags(*romulo)&kLocalUnitFlagNotSelectable)) {
            const uint64_t j=julianne->guid,r=romulo->guid;
            if(auto* m=npc(j)){npcKillSelf(*m,instancePortPlayers());npcSetUnitFlags(*m,kLocalUnitFlagNotSelectable,false);}
            if(auto* m=npc(r)){npcKillSelf(*m,instancePortPlayers());npcSetUnitFlags(*m,kLocalUnitFlagNotSelectable,false);}
        }
    }
}
void karazhanUnitDeath(LocalRealmNpc& n) {
    // OptionalSpawn[]: Hyakiss the Lurker, Shadikith the Glider, Rokad the Ravager.
    static constexpr float kOptionalSpawn[3][4]={{-10960.981445f,-1940.138428f,46.178097f,4.12f},
        {-10945.769531f,-2040.153320f,49.474438f,0.077f},{-10899.903320f,-2085.573730f,49.474449f,1.38f}};
    switch(n.entry) {
        case 16171:case 16170:case 16173:case 16175:case 16174:case 16178:case 16177:case 16176: { // the widows ... shadowbeasts
            if(bossState(n.instanceId,KarazhanInstance::kBossOptional)==kLocalBossDone)break;
            if(++karazhanState(n.instanceId).optionalBossCount!=KarazhanInstance::kOptionalBossDeaths)break;
            const uint32_t entry=smartRoll(KarazhanInstance::kHyakiss,KarazhanInstance::kRokad);
            const auto& at=kOptionalSpawn[entry-KarazhanInstance::kHyakiss];
            npcSummonAt(KarazhanInstance::kMap,n.instanceId,0,entry,at[0],at[1],at[2],at[3],kLocalSummonManual,0,0,instancePortPlayers());
            LOG_INFO("[LOCAL_INSTANCE_PORT] karazhan optional boss instance=",n.instanceId," entry=",entry);
            break;
        }
        case 16179:case 16180:case 16181:
            setBossState(n.instanceId,KarazhanInstance::kBossOptional,kLocalBossDone);
            permBindAllPlayers(n,instancePortPlayers(),true);
            break;
        default:break;
    }
}
void karazhanDoAction(uint32_t instanceId,int32_t action){if(action==int32_t(KarazhanInstance::kActionScheduleRajCheck))karazhanScheduleRajCheck(instanceId);}

// ---------------------------------------------------------------- Stratholme
// port-instance 329 instance_stratholme EasternKingdoms/Stratholme/instance_stratholme.cpp
/// 4.1689 instance_stratholme's slaughter event (OnCreatureCreate counts, OnUnitDeath, ProcessSlaughterEvent, the
/// EVENT_SPAWN_MINDLESS / EVENT_SPAWN_BLACK_GUARD events): every Venom Belcher and Bile Spewer of the instance dead -
/// Baron Rivendare's SAY_BRAON_SUMMON_RAMSTEIN and Ramstein the Gorger summoned at SlaughterPos (his own SmartAI walks
/// him in, works the gate 175405 and attacks); Ramstein dead - the side gate (175358) opened and 33 Mindless Undead summoned
/// at MindlessUndeadPos, 5 s and then 210 ms apart; all of them dead - 20 s later five Black Guards summoned at
/// SlaughterPos, walking to the square below the ziggurat (the first says SAY_BLACK_GUARD_INIT), and gate 175405 opened;
/// the guards dead - the Baron's SAY_BARON_GUARD_DEAD and his door (175796) opened.
/// Deviations: the progress is kept for the instance's lifetime, not saved (SaveToDB); the creature count is taken from
/// the instance's creatures at the death (OnCreatureCreate's running count is the same number for the spawned abominations);
/// EVENT_FORCE_SLAUGHTER_EVENT, the Baron run timer, the ziggurats and the gate traps are not part of this port.
struct StratholmeInstance {
    enum : uint32_t { kMap=329, kBaron=10440, kBileSpewer=10416, kVenomBelcher=10417, kRamstein=10439, kMindless=11030,
                      kBlackGuard=10394, kGoSideGate=175358, kGoDoorRamstein=175405, kGoDoorBaron=175796,
                      kMindlessCount=33 };
    enum : uint8_t { kSaySummonRamstein=5, kSayGuardDead=6, kSayBlackGuardInit=0 };
    static constexpr float kSlaughterPos[4]={4032.20f,-3378.06f,119.75f,4.67f};
    static constexpr float kMindlessPos[4]={3941.75f,-3393.06f,119.70f,0.f};
};
struct StratholmeState { uint8_t progress=0; uint32_t mindlessLeft=0,mindlessTimerMs=0,guardTimerMs=0; };
std::map<uint32_t,StratholmeState> stratholmeStates;
bool stratholmeStageEntry(uint8_t progress,uint32_t entry) const {
    switch(progress) {
        case 0:return entry==StratholmeInstance::kBileSpewer||entry==StratholmeInstance::kVenomBelcher;
        case 1:return entry==StratholmeInstance::kRamstein;
        case 2:return entry==StratholmeInstance::kMindless;
        case 3:return entry==StratholmeInstance::kBlackGuard;
        default:return false;
    }
}
void stratholmeBaronSays(uint32_t instanceId,uint8_t group) {
    if(auto* baron=instanceCreature(StratholmeInstance::kMap,instanceId,StratholmeInstance::kBaron);baron&&!baron->dead&&content->creatureText(baron->entry,group))
        smartSpeak(baron->guid,group,0,instancePortPlayers());
}
void stratholmeProcess(uint32_t instanceId) {
    auto& st=stratholmeStates[instanceId];
    const auto& players=instancePortPlayers();
    if(st.progress==1) {
        stratholmeBaronSays(instanceId,StratholmeInstance::kSaySummonRamstein);
        const auto& p=StratholmeInstance::kSlaughterPos;
        npcSummonAt(StratholmeInstance::kMap,instanceId,0,StratholmeInstance::kRamstein,p[0],p[1],p[2],p[3],kLocalSummonManual,0,0,players);
    } else if(st.progress==2) {
        st.mindlessLeft=StratholmeInstance::kMindlessCount;st.mindlessTimerMs=5000;
        instanceHandleGameObject(StratholmeInstance::kMap,instanceId,StratholmeInstance::kGoSideGate,true);
    } else if(st.progress==3) {
        st.guardTimerMs=20000;
    } else if(st.progress==4) {
        stratholmeBaronSays(instanceId,StratholmeInstance::kSayGuardDead);
        instanceHandleGameObject(StratholmeInstance::kMap,instanceId,StratholmeInstance::kGoDoorBaron,true);
    }
    LOG_INFO("[LOCAL_INSTANCE_PORT] stratholme slaughter instance=",instanceId," progress=",unsigned(st.progress));
}
void stratholmeUnitDeath(LocalRealmNpc& n) {
    auto& st=stratholmeStates[n.instanceId];
    if(!stratholmeStageEntry(st.progress,n.entry))return;
    if(st.progress==2&&st.mindlessLeft)return; // the waves still coming (the summons are counted at their creation)
    for(const auto& m:npcs)
        if(&m!=&n&&m.mapId==StratholmeInstance::kMap&&m.instanceId==n.instanceId&&!m.dead&&!m.npcDespawned&&!m.npcUnsummoned&&
           stratholmeStageEntry(st.progress,m.entry))return;
    ++st.progress;
    stratholmeProcess(n.instanceId);
}
void stratholmeUpdate(uint32_t elapsedMs) {
    const auto& players=instancePortPlayers();
    for(auto& [instanceId,st]:stratholmeStates) {
        while(st.mindlessLeft&&st.mindlessTimerMs<=elapsedMs) {
            const auto& p=StratholmeInstance::kMindlessPos;
            npcSummonAt(StratholmeInstance::kMap,instanceId,0,StratholmeInstance::kMindless,p[0],p[1],p[2],p[3],kLocalSummonManual,0,0,players);
            --st.mindlessLeft;elapsedMs-=st.mindlessTimerMs;st.mindlessTimerMs=210;
        }
        if(st.mindlessLeft)st.mindlessTimerMs-=elapsedMs;
        if(st.guardTimerMs) {
            if(st.guardTimerMs>elapsedMs){st.guardTimerMs-=elapsedMs;continue;}
            st.guardTimerMs=0;
            static constexpr float kOff[5][2]={{0.f,0.f},{2.f,2.f},{2.f,-2.f},{-2.f,2.f},{-2.f,-2.f}};
            for(int i=0;i<5;++i) {
                const float x=4032.73f+kOff[i][0],y0=-3378.26f+kOff[i][1],y1=-3407.38f+kOff[i][1];
                auto* g=npcSummonAt(StratholmeInstance::kMap,instanceId,0,StratholmeInstance::kBlackGuard,x,y0,119.76f,4.67f,kLocalSummonManual,0,0,players);
                if(!g)continue;
                g->homeX=x;g->homeY=y1;g->homeZ=115.56f; // SetHomePosition(BlackGuardPos[i + 5])
                g->npcWalking=true;npcMovePoint(*g,0,x,y1,115.56f);
                if(i==0&&content->creatureText(g->entry,StratholmeInstance::kSayBlackGuardInit))
                    smartSpeak(g->guid,StratholmeInstance::kSayBlackGuardInit,0,players);
            }
            instanceHandleGameObject(StratholmeInstance::kMap,instanceId,StratholmeInstance::kGoDoorRamstein,true);
        }
    }
}

// ---------------------------------------------------------------- The Culling of Stratholme
// port-instance 595 instance_culling_of_stratholme Kalimdor/CavernsOfTime/CullingOfStratholme/instance_culling_of_stratholme.cpp
/// 4.1483 instance_culling_of_stratholme (normal difficulty). DATA_ARTHAS_EVENT is the encounter state (_encounterState, saved:
/// tools/local_realm/patch_instance_scripts.py PORTED_STATE) - COS_PROGRESS_START_INTRO starts Arthas's event (DoAction
/// ACTION_START_EVENT), COS_PROGRESS_KILLED_SALRAMM sends him on (ACTION_KILLED_SALRAMM). DATA_CRATE_COUNT counts the Grain
/// Crate Helpers' Arcane Disruption hits: at the fifth the CoT Stratholme - Crates KC Bunny's credit (30996) for every character
/// inside, COS_PROGRESS_CRATES_FOUND and 20 s later UpdateEventState - Chromie (27915) and the Hourglass (28656) summoned in front
/// of Stratholme (the map as summoner), the state set back from COS_PROGRESS_START_INTRO to COS_PROGRESS_CRATES_FOUND. A saved
/// state above COS_PROGRESS_NOT_STARTED runs UpdateEventState 3 s after the instance's state is first read (Load's _loadTimer).
/// DATA_ARTHAS_REPOSITION: 2 (the first character inside, Arthas's death) respawns a dead Arthas and resets a living one at the
/// next update; else Reposition - Arthas placed (position, home, facing) at the stop of the state. OnCreatureCreate of Arthas
/// and OnGameObjectCreate of the gates, the first time the realm sees the instance: Arthas hidden once the event FINISHED, else
/// repositioned; the bookshelf gate (188686) open from COS_PROGRESS_KILLED_EPOCH, the city entrance gate (191788) open once
/// FINISHED. OnPlayerEnter: a character neither human, dwarf nor gnome gets the human illusion of its gender (35482 / 35483)
/// where the realm's player spell import carries that aura. P16 the heroic Guardian of Time (instance->IsHeroic()): DATA_START_WAVES
/// starts the 26-minute _guardianTimer and summons the Infinite Corruptor (32273) at EventPos[EVENT_SRC_CORRUPTOR] unless the
/// instance has created him (_infiniteGUID); DATA_SHOW_INFINITE_TIMER with a running timer - 0 stops it (his death), else (Arthas's
/// ReorderInstance) summons him the same way; Update counts the timer down and, at its last minute's end, sends him
/// ACTION_RUN_OUT_OF_TIME; GetData(DATA_GUARDIANTIME_EVENT) is the timer; GetSaveData keeps it (PORTED_STATE type 1, stored at each
/// minute and at the stop). Not run: the world states (crates shown / revealed, wave count, the Guardian of Time's minutes),
/// ChromieWhisper (an addon-channel message of an invisible Chromie, CHAT_MSG_ADDON / LANG_ADDON) at 5 and 1 minutes.
struct CullingInstance {
    enum : uint32_t { kMap=595, kDataArthasEvent=0, kDataGuardianTimeEvent=1, kDataShowCrates=2, kDataCrateCount=3, kDataStartWaves=4,
                      kDataShowInfiniteTimer=5, kDataArthasReposition=6, kDataIntroEventFinished=7,
                      kArthas=26499, kInfinite=32273, kActionRunOutOfTime=7, kGuardianTimerMs=26*60000, kChromieMiddle=27915, kHourglass=28656, kGrainCrateTrigger=30996, kShkafGate=188686, kExitGate=191788,
                      kSpellHumanFemale=35483, kSpellHumanMale=35482,
                      kProgressNotStarted=0, kProgressCratesFound=1, kProgressStartIntro=2, kProgressFinishedIntro=3, kProgressFinishedCityIntro=4,
                      kProgressKilledMeathook=5, kProgressKilledSalramm=6, kProgressReachedTownHall=7, kProgressKilledEpoch=8,
                      kProgressLastCity=9, kProgressBeforeMalganis=10, kProgressFinished=11,
                      kActionStartEvent=1, kActionKilledSalramm=3 };
    // EventPos[EVENT_POS_CHROMIE], EventPos[EVENT_POS_HOURGLASS]
    static constexpr float kChromiePos[4]={1813.298f,1283.578f,142.326f,3.878161f}, kHourglassPos[4]={1809.46f,1286.05f,142.62f,4.8f},
        kCorruptorPos[4]={2329.07f,1276.98f,132.68f,4.0f}; // EventPos[EVENT_SRC_CORRUPTOR]
    // LeaderIntroPos2 .. LeaderIntroPos6 (Reposition), LeaderIntroPos2special for the city's states.
    static constexpr float kLeaderPos2[4]={2050.66f,1287.33f,142.67f,3.14159265f}, kLeaderPos2Special[4]={2092.15f,1276.65f,140.52f,0.22f},
        kLeaderPos3[4]={2365.63f,1194.84f,131.97f,0.0f}, kLeaderPos4[4]={2423.12f,1119.43f,148.07f,0.0f},
        kLeaderPos5[4]={2540.48f,1129.06f,130.86f,0.0f}, kLeaderPos6[4]={2327.39f,1412.47f,127.69f,0.0f};
};
struct CullingState { uint32_t encounter=0,crateCount=0,showCrateTimer=0,loadTimer=0,guardianTimer=0; bool respawnAndReposition=false,shown=false; };
std::map<uint32_t,CullingState> cullingStates;
CullingState& cullingState(uint32_t instanceId) {
    auto [it,created]=cullingStates.try_emplace(instanceId);
    if(created) {
        // Load: the saved _encounterState; _loadTimer++ (UpdateEventState 3 s later) when one was saved.
        it->second.encounter=instanceDataValue(instanceId,CullingInstance::kMap,CullingInstance::kDataArthasEvent);
        it->second.guardianTimer=instanceDataValue(instanceId,CullingInstance::kMap,CullingInstance::kDataGuardianTimeEvent); // P16 Load's data1
        if(it->second.encounter>CullingInstance::kProgressNotStarted)it->second.loadTimer=1;
    }
    return it->second;
}
/// instance_culling_of_stratholme::GetData.
uint32_t cullingData(uint32_t instanceId,uint32_t type) {
    auto& st=cullingState(instanceId);
    switch(type) {
        case CullingInstance::kDataArthasEvent:return st.encounter;
        case CullingInstance::kDataGuardianTimeEvent:return st.guardianTimer; // P16 _guardianTimer (heroic only runs it)
        case CullingInstance::kDataIntroEventFinished:return st.encounter>=CullingInstance::kProgressFinishedIntro?1u:0u;
        default:return 0;
    }
}
LocalRealmNpc* cullingArthas(uint32_t instanceId){return instanceCreature(CullingInstance::kMap,instanceId,CullingInstance::kArthas);}
/// Arthas's AI()->DoAction (his port, made if not yet bound).
void cullingArthasAction(uint32_t instanceId,int32_t action) {
    auto* arthas=cullingArthas(instanceId);if(!arthas)return;
    const auto& players=instancePortPlayers();
    auto* ai=bindAI(*arthas,players);if(!ai)ai=ensureCreatureAI(*arthas,players);
    if(ai)ai->doAction(action);
}
/// instance_culling_of_stratholme::Reposition.
void cullingReposition(uint32_t instanceId,LocalRealmNpc& arthas) {
    const float* pos=nullptr;
    switch(cullingState(instanceId).encounter) {
        case CullingInstance::kProgressFinishedIntro:pos=CullingInstance::kLeaderPos2;break;
        case CullingInstance::kProgressFinishedCityIntro:case CullingInstance::kProgressKilledMeathook:case CullingInstance::kProgressKilledSalramm:
            pos=CullingInstance::kLeaderPos2Special;break;
        case CullingInstance::kProgressReachedTownHall:pos=CullingInstance::kLeaderPos3;break;
        case CullingInstance::kProgressKilledEpoch:pos=CullingInstance::kLeaderPos4;break;
        case CullingInstance::kProgressLastCity:pos=CullingInstance::kLeaderPos5;break;
        case CullingInstance::kProgressBeforeMalganis:pos=CullingInstance::kLeaderPos6;break;
        default:return;
    }
    arthas.x=arthas.homeX=pos[0];arthas.y=arthas.homeY=pos[1];arthas.z=arthas.homeZ=pos[2];arthas.orientation=pos[3];
    npcMoveIdle(arthas);
}
/// UpdateEventState: Chromie and the Hourglass in front of Stratholme once the crates are found (the state set back to
/// COS_PROGRESS_CRATES_FOUND before Arthas's event began); ChromieWhisper(0) is not run (an addon-channel message).
void cullingUpdateEventState(uint32_t instanceId) {
    auto& st=cullingState(instanceId);
    if(st.encounter<=CullingInstance::kProgressNotStarted)return;
    const auto& players=instancePortPlayers();
    const auto& c=CullingInstance::kChromiePos;const auto& h=CullingInstance::kHourglassPos;
    npcSummonAt(CullingInstance::kMap,instanceId,0,CullingInstance::kChromieMiddle,c[0],c[1],c[2],c[3],kLocalSummonManual,0,0,players);
    npcSummonAt(CullingInstance::kMap,instanceId,0,CullingInstance::kHourglass,h[0],h[1],h[2],h[3],kLocalSummonManual,0,0,players);
    if(st.encounter==CullingInstance::kProgressCratesFound||st.encounter==CullingInstance::kProgressStartIntro) {
        st.showCrateTimer=0;st.encounter=CullingInstance::kProgressCratesFound;
        instanceStorePersistentData(CullingInstance::kMap,instanceId,CullingInstance::kDataArthasEvent,st.encounter);
    }
    LOG_INFO("[LOCAL_INSTANCE_PORT] culling of stratholme event state instance=",instanceId," state=",st.encounter);
}
bool cullingHeroic(uint32_t instanceId) const {for(const auto& i:instances)if(i.id==instanceId)return i.difficulty>=1;return false;}
/// P16 `if (!_infiniteGUID) instance->SummonCreature(NPC_INFINITE, EventPos[EVENT_SRC_CORRUPTOR])`: OnCreatureCreate's guid stays set
/// once he was created in the instance (alive, dead or gone).
void cullingSummonInfinite(uint32_t instanceId) {
    if(std::any_of(npcs.begin(),npcs.end(),[&](const LocalRealmNpc& m){return m.entry==CullingInstance::kInfinite&&m.mapId==CullingInstance::kMap&&m.instanceId==instanceId;}))return;
    const auto& c=CullingInstance::kCorruptorPos;
    npcSummonAt(CullingInstance::kMap,instanceId,0,CullingInstance::kInfinite,c[0],c[1],c[2],c[3],kLocalSummonManual,0,0,instancePortPlayers());
    LOG_INFO("[LOCAL_INSTANCE_PORT] culling of stratholme infinite corruptor instance=",instanceId);
}
void cullingStoreGuardianTimer(uint32_t instanceId,uint32_t ms){instanceStorePersistentData(CullingInstance::kMap,instanceId,CullingInstance::kDataGuardianTimeEvent,ms);} // SaveToDB
void cullingSetData(uint32_t instanceId,uint32_t type,uint32_t data) {
    auto& st=cullingState(instanceId);
    switch(type) {
        case CullingInstance::kDataShowCrates:return;          // DoUpdateWorldState alone
        case CullingInstance::kDataShowInfiniteTimer:          // P16
            if(!cullingHeroic(instanceId)||!st.guardianTimer)return;
            if(!data){st.guardianTimer=0;cullingStoreGuardianTimer(instanceId,0);}
            else cullingSummonInfinite(instanceId);
            return;
        case CullingInstance::kDataStartWaves:                 // P16 (the wave world state is not sent)
            if(cullingHeroic(instanceId)) {
                st.guardianTimer=CullingInstance::kGuardianTimerMs;
                cullingSummonInfinite(instanceId);
            }
            return;
        case CullingInstance::kDataCrateCount:
            if(++st.crateCount==5) {
                for(auto* p:instancePortPlayers())if(p&&p->mapId==CullingInstance::kMap&&p->instanceId==instanceId)npcKillCredit(*p,CullingInstance::kGrainCrateTrigger);
                ++st.showCrateTimer;
                if(st.encounter<CullingInstance::kProgressCratesFound)cullingSetData(instanceId,CullingInstance::kDataArthasEvent,CullingInstance::kProgressCratesFound);
            }
            LOG_INFO("[LOCAL_INSTANCE_PORT] culling of stratholme crates instance=",instanceId," revealed=",st.crateCount);
            return;
        case CullingInstance::kDataArthasEvent:
            st.encounter=data;
            instanceStorePersistentData(CullingInstance::kMap,instanceId,CullingInstance::kDataArthasEvent,data); // SaveToDB
            LOG_INFO("[LOCAL_INSTANCE_PORT] culling of stratholme arthas event instance=",instanceId," state=",data);
            if(data==CullingInstance::kProgressStartIntro)cullingArthasAction(instanceId,CullingInstance::kActionStartEvent);
            else if(data==CullingInstance::kProgressKilledSalramm)cullingArthasAction(instanceId,CullingInstance::kActionKilledSalramm);
            return;
        case CullingInstance::kDataArthasReposition:
            if(data==2)st.respawnAndReposition=true;
            else if(auto* arthas=cullingArthas(instanceId))cullingReposition(instanceId,*arthas);
            return;
        default:return;
    }
}
/// OnPlayerEnter (and, the first time, OnCreatureCreate of Arthas and OnGameObjectCreate of the gates).
void cullingPlayerEnter(uint32_t instanceId,const LocalRealmPlayer& p) {
    auto& st=cullingState(instanceId);
    if(!st.shown) {
        st.shown=true;
        if(auto* arthas=cullingArthas(instanceId)) {
            if(st.encounter==CullingInstance::kProgressFinished)arthas->npcHidden=true;
            else cullingReposition(instanceId,*arthas);
        }
        if(st.encounter>=CullingInstance::kProgressKilledEpoch)instanceHandleGameObject(CullingInstance::kMap,instanceId,CullingInstance::kShkafGate,true);
        if(st.encounter==CullingInstance::kProgressFinished)instanceHandleGameObject(CullingInstance::kMap,instanceId,CullingInstance::kExitGate,true);
    }
    uint32_t inside=0;
    for(const auto* q:instancePortPlayers())if(q&&q->mapId==CullingInstance::kMap&&q->instanceId==instanceId)++inside;
    if(inside==1)cullingSetData(instanceId,CullingInstance::kDataArthasReposition,2);
    if(p.race!=1&&p.race!=3&&p.race!=7)if(auto* who=player(p.guid,instancePortPlayers()))
        outdoorCastAura(*who,who->gender==0?uint32_t(CullingInstance::kSpellHumanMale):uint32_t(CullingInstance::kSpellHumanFemale));
}
void cullingUpdate(uint32_t elapsedMs) {
    const auto& players=instancePortPlayers();
    for(auto& [instanceId,st]:cullingStates) {
        if(st.loadTimer){st.loadTimer+=elapsedMs;if(st.loadTimer>3000){st.loadTimer=0;cullingUpdateEventState(instanceId);}}
        // Used when Arthas dies: a dead Arthas respawns, a living one resets.
        if(st.respawnAndReposition)if(auto* arthas=cullingArthas(instanceId)) {
            if(arthas->dead)arthas->respawnTimer=0.f; // setDeathState(DEAD) + Respawn
            else {
                auto* ai=bindAI(*arthas,players);if(!ai)ai=ensureCreatureAI(*arthas,players);
                if(ai)ai->reset();
                st.respawnAndReposition=false;
            }
        }
        // Used after the fifth crate is revealed.
        if(st.showCrateTimer){st.showCrateTimer+=elapsedMs;if(st.showCrateTimer>=20000){st.showCrateTimer=0;cullingUpdateEventState(instanceId);}}
        // P16 the Guardian of Time's timer: its minutes counted down (saved at each), at the last one's end the Infinite Corruptor
        // is told ACTION_RUN_OUT_OF_TIME (heroic, while he is there).
        if(st.guardianTimer) {
            const uint32_t before=st.guardianTimer/60000;
            st.guardianTimer=st.guardianTimer>elapsedMs?st.guardianTimer-elapsedMs:0;
            const uint32_t after=st.guardianTimer/60000;
            if(!after) {
                st.guardianTimer=0;cullingStoreGuardianTimer(instanceId,0);
                if(cullingHeroic(instanceId))if(auto* infinite=instanceCreature(CullingInstance::kMap,instanceId,CullingInstance::kInfinite)) {
                    auto* ai=bindAI(*infinite,players);if(!ai)ai=ensureCreatureAI(*infinite,players);
                    if(ai)ai->doAction(int32_t(CullingInstance::kActionRunOutOfTime));
                }
            } else if(before>after)cullingStoreGuardianTimer(instanceId,st.guardianTimer);
        }
    }
}

// ---------------------------------------------------------------- 4.1693 Zul'Farrak
// port-instance 209 instance_zulfarrak Kalimdor/ZulFarrak/instance_zulfarrak.cpp
/// 4.1693 instance_zulfarrak's pyramid event (DATA_PYRAMID, ZFPyramidPhases) with go_troll_cage and
/// spell_zulfarrak_unlocking: a character opening a Troll Cage (its Executioner's Key, 10738 opening every cage within 15 yd)
/// starts it - Sergeant Bly and his crew (passive in their cages, OnCreatureCreate) turn aggressive, take the escort faction
/// (FACTION_ESCORT_N_NEUTRAL_ACTIVE 250) and walk to the top of the stairs; Weegli's arrival (his MovementInform) is
/// ARRIVED_AT_STAIR. Update: wave 1 at the pyramid's base (MoveRandom 10), every 10 s a growing group of its trolls runs up
/// the stairs (PATH_ADDS 81553); all dead, wave 2 10 s later; all dead, wave 3 (Shadowpriest Sezz'ziz and Nekrum
/// Gutchewer at their posts) and 5 s later the crew walks down (Bly's line); all dead, the crew to its final posts
/// (KILLED_ALL_TROLLS). Bly's death is PYRAMID_DONE. Bly's and Weegli's own steps are their ports' (local_instance_npc_ports.inc).
/// Deviations: the phase is not saved across resets (only the door's opened state stays with the instance); the End
/// Door opens when Weegli's barrel goes off (PYRAMID_GATES_DESTROYED) rather than through the barrel spell's object.
struct ZulFarrakInstance {
    enum : uint32_t { kMap=209, kBly=7604, kRaven=7605, kOro=7606, kWeegli=7607, kMurta=7608, kSezzziz=7275, kNekrum=7796,
                      kCretin=7789, kSlave=7787, kAcolyte=8876, kDrudge=7788, kZealot=8877, kGoEndDoor=146084,
                      kGoCageFirst=141070, kGoCageLast=141074, kPathAdds=81553, kFactionEscort=250 };
    enum : uint8_t { kNotStarted=0, kCagesOpen, kArrivedAtStair, kWave1, kPreWave2, kWave2, kPreWave3, kWave3, kKilledAllTrolls,
                     kMovedDownstairs, kDestroyGates, kGatesDestroyed, kDone };
    enum : uint8_t { kSayBlyForward=2 };
};
struct ZulFarrakSpawn { uint8_t wave; uint32_t entry; float x,y; };
static constexpr ZulFarrakSpawn kZulFarrakPyramid[]={
    {1,7789,1894.64f,1206.29f},{1,7787,1890.08f,1218.68f},{1,8876,1883.76f,1222.30f},{1,7789,1874.18f,1221.24f},{1,7787,1892.28f,1225.49f},
    {1,7788,1889.94f,1212.21f},{1,7787,1879.02f,1223.06f},{1,7789,1874.45f,1204.44f},{1,8876,1898.23f,1217.97f},{1,7787,1882.07f,1225.70f},
    {1,8877,1896.46f,1205.62f},{1,7787,1886.97f,1225.86f},{1,7787,1894.72f,1221.91f},{1,7787,1883.50f,1218.25f},{1,7787,1886.93f,1221.40f},
    {1,8876,1889.82f,1222.51f},{1,7788,1893.07f,1215.26f},{1,7788,1878.57f,1214.16f},{1,7788,1883.74f,1212.35f},{1,8877,1877.00f,1207.27f},
    {1,8877,1873.63f,1204.65f},{1,8876,1877.40f,1216.41f},{1,8877,1899.63f,1202.52f},
    {2,7789,1902.83f,1223.41f},{2,8876,1889.82f,1222.51f},{2,7787,1883.50f,1218.25f},{2,7788,1883.74f,1212.35f},{2,8877,1877.00f,1207.27f},
    {2,7787,1890.08f,1218.68f},{2,7789,1894.64f,1206.29f},{2,8876,1877.40f,1216.41f},{2,7787,1892.28f,1225.49f},{2,7788,1893.07f,1215.26f},
    {2,8877,1896.46f,1205.62f},{2,7789,1874.45f,1204.44f},{2,7789,1874.18f,1221.24f},{2,7787,1879.02f,1223.06f},{2,8876,1898.23f,1217.97f},
    {2,7787,1882.07f,1225.70f},{2,8877,1873.63f,1204.65f},{2,7787,1886.97f,1225.86f},{2,7788,1878.57f,1214.16f},{2,7787,1894.72f,1221.91f},
    {2,7787,1886.93f,1221.40f},{2,8876,1883.76f,1222.30f},{2,7788,1889.94f,1212.21f},{2,8877,1899.63f,1202.52f},
    {3,7788,1878.57f,1214.16f},{3,7787,1894.72f,1221.91f},{3,7787,1886.93f,1221.40f},{3,8876,1883.76f,1222.30f},{3,7788,1889.94f,1212.21f},
    {3,7275,1886.30f,1199.65f},{3,7796,1881.06f,1199.70f}};
struct ZulFarrakState { uint8_t phase=0; uint32_t majorMs=0,minorMs=0,groupSize=0; std::vector<uint64_t> atBase,moved; };
std::map<uint32_t,ZulFarrakState> zulFarrakStates;
uint8_t zulFarrakPhase(uint32_t instanceId) const {const auto it=zulFarrakStates.find(instanceId);return it==zulFarrakStates.end()?0:it->second.phase;}
void zulFarrakSetPhase(uint32_t instanceId,uint8_t phase) {
    zulFarrakStates[instanceId].phase=phase;
    if(phase==ZulFarrakInstance::kGatesDestroyed)instanceHandleGameObject(ZulFarrakInstance::kMap,instanceId,ZulFarrakInstance::kGoEndDoor,true);
    LOG_INFO("[LOCAL_INSTANCE_PORT] zul'farrak pyramid instance=",instanceId," phase=",unsigned(phase));
}
/// MoveNPCIfAlive: walk to the point, the home kept there.
void zulFarrakMoveIfAlive(uint32_t instanceId,uint32_t entry,float x,float y,float z,float o) {
    auto* m=instanceCreature(ZulFarrakInstance::kMap,instanceId,entry);
    if(!m||m->dead)return;
    m->npcWalking=true;npcMovePoint(*m,1,x,y,z);
    m->homeX=x;m->homeY=y;m->homeZ=z;(void)o;
}
/// OnCreatureCreate's REACT_PASSIVE of the caged crew (a fresh instance's first character).
void zulFarrakPlayerEnter(uint32_t instanceId) {
    if(zulFarrakPhase(instanceId)!=ZulFarrakInstance::kNotStarted)return;
    for(const uint32_t e:{uint32_t(ZulFarrakInstance::kBly),uint32_t(ZulFarrakInstance::kRaven),uint32_t(ZulFarrakInstance::kOro),
                          uint32_t(ZulFarrakInstance::kWeegli),uint32_t(ZulFarrakInstance::kMurta)})
        if(auto* m=instanceCreature(ZulFarrakInstance::kMap,instanceId,e))m->npcReactState=0;
}
/// go_troll_cage::GossipHello (reportUse false) after spell_zulfarrak_unlocking opened every cage of the display.
void zulFarrakCageUsed(const LocalGameObject& cage,const LocalRealmPlayer& p) {
    if(p.mapId!=ZulFarrakInstance::kMap||!p.instanceId||!localInstancePort(p.mapId))return;
    if(cage.entry<ZulFarrakInstance::kGoCageFirst||cage.entry>ZulFarrakInstance::kGoCageLast)return;
    for(const auto* o:content->instanceObjectsNear(ZulFarrakInstance::kMap,p.x,p.y,15.f+std::hypot(p.x-cage.x,p.y-cage.y)))
        if(o->entry>=ZulFarrakInstance::kGoCageFirst&&o->entry<=ZulFarrakInstance::kGoCageLast){SmartUnit u;u.g=o;smartSetGoState(0u,{u},p.instanceId);}
    if(zulFarrakPhase(p.instanceId)!=ZulFarrakInstance::kNotStarted)return;
    zulFarrakSetPhase(p.instanceId,ZulFarrakInstance::kCagesOpen);
    struct Crew { uint32_t entry; float x,y,z; };
    static constexpr Crew kCrew[]={{7604,1884.99f,1263.f,41.52f},{7605,1882.5f,1263.f,41.52f},{7606,1886.47f,1270.68f,41.68f},
                                   {7607,1890.f,1263.f,41.52f},{7608,1891.19f,1272.03f,41.60f}};
    for(const auto& c:kCrew)if(auto* m=instanceCreature(ZulFarrakInstance::kMap,p.instanceId,c.entry);m&&!m->dead) {
        if(c.entry==ZulFarrakInstance::kBly||c.entry==ZulFarrakInstance::kWeegli){m->npcFlagsOverridden=true;m->npcFlagsOverride=1;} // UNIT_NPC_FLAG_GOSSIP
        m->npcReactState=2;m->npcWalking=true;
        m->homeX=c.x;m->homeY=c.y;m->homeZ=c.z;
        npcMovePoint(*m,1,c.x,c.y,c.z);
        m->npcFactionOverride=ZulFarrakInstance::kFactionEscort;
    }
}
void zulFarrakSpawnWave(uint32_t instanceId,ZulFarrakState& st,uint8_t wave) {
    for(const auto& s:kZulFarrakPyramid) {
        if(s.wave!=wave)continue;
        const bool post=s.entry==ZulFarrakInstance::kSezzziz||s.entry==ZulFarrakInstance::kNekrum;
        auto* m=npcSummonAt(ZulFarrakInstance::kMap,instanceId,0,s.entry,s.x,s.y,8.87f,post?1.32f:4.78f,kLocalSummonManual,0,0,instancePortPlayers());
        if(!m)continue;
        st.atBase.push_back(m->guid);
        if(!post){m->npcMotion=3;m->npcRandomDistance=10;npcRandomInitialize(*m,10.f);m->npcRandomNextMoveMs=0;} // MoveRandom(10)
    }
}
bool zulFarrakWaveAllDead(const ZulFarrakState& st) {
    for(const auto* list:{&st.atBase,&st.moved})for(const auto g:*list)if(const auto* m=npc(g);m&&!m->dead&&!m->npcUnsummoned)return false;
    return true;
}
/// SendAddsUpStairs: the first `count` trolls at the base run PATH_ADDS.
void zulFarrakSendAddsUpStairs(ZulFarrakState& st,uint32_t count) {
    for(uint32_t i=0;i<count&&!st.atBase.empty();++i) {
        const uint64_t g=st.atBase.front();st.atBase.erase(st.atBase.begin());
        if(auto* m=npc(g);m&&!m->dead){npcPatrolStart(*m,ZulFarrakInstance::kPathAdds,false,0);st.moved.push_back(g);}
    }
}
void zulFarrakUpdate(uint32_t elapsedMs) {
    for(auto& [instanceId,st]:zulFarrakStates) {
        if(!localInstancePort(ZulFarrakInstance::kMap))break;
        using Z=ZulFarrakInstance;
        switch(st.phase) {
            case Z::kArrivedAtStair:
                zulFarrakSpawnWave(instanceId,st,1);zulFarrakSetPhase(instanceId,Z::kWave1);
                st.majorMs=120000;st.minorMs=0;st.groupSize=2;
                break;
            case Z::kWave1:case Z::kWave2:
                if(zulFarrakWaveAllDead(st)) {
                    if(st.phase==Z::kWave1){zulFarrakSetPhase(instanceId,Z::kPreWave2);st.majorMs=10000;}
                    else {zulFarrakSpawnWave(instanceId,st,3);zulFarrakSetPhase(instanceId,Z::kPreWave3);st.majorMs=5000;}
                } else if(st.minorMs<=elapsedMs){zulFarrakSendAddsUpStairs(st,st.groupSize++);st.minorMs=10000;}
                else st.minorMs-=elapsedMs;
                break;
            case Z::kPreWave2:
                if(st.majorMs<=elapsedMs){zulFarrakSpawnWave(instanceId,st,2);zulFarrakSetPhase(instanceId,Z::kWave2);st.minorMs=0;st.groupSize=2;}
                else st.majorMs-=elapsedMs;
                break;
            case Z::kPreWave3:
                if(st.majorMs<=elapsedMs) {
                    zulFarrakMoveIfAlive(instanceId,Z::kBly,1887.92f,1228.179f,9.98f,4.78f);
                    zulFarrakMoveIfAlive(instanceId,Z::kMurta,1891.57f,1228.68f,9.69f,4.78f);
                    zulFarrakMoveIfAlive(instanceId,Z::kOro,1897.23f,1228.34f,9.43f,4.78f);
                    zulFarrakMoveIfAlive(instanceId,Z::kRaven,1883.68f,1227.95f,9.543f,4.78f);
                    zulFarrakMoveIfAlive(instanceId,Z::kWeegli,1878.02f,1227.65f,9.485f,4.78f);
                    zulFarrakSetPhase(instanceId,Z::kWave3);
                    if(auto* bly=instanceCreature(Z::kMap,instanceId,Z::kBly);bly&&!bly->dead&&content->creatureText(bly->entry,Z::kSayBlyForward))
                        smartSpeak(bly->guid,Z::kSayBlyForward,0,instancePortPlayers());
                } else st.majorMs-=elapsedMs;
                break;
            case Z::kWave3:
                if(zulFarrakWaveAllDead(st)) {
                    zulFarrakSetPhase(instanceId,Z::kKilledAllTrolls);
                    zulFarrakMoveIfAlive(instanceId,Z::kBly,1883.82f,1200.83f,8.87f,1.32f);
                    zulFarrakMoveIfAlive(instanceId,Z::kMurta,1891.83f,1201.45f,8.87f,1.32f);
                    zulFarrakMoveIfAlive(instanceId,Z::kOro,1894.50f,1204.40f,8.87f,1.32f);
                    zulFarrakMoveIfAlive(instanceId,Z::kRaven,1874.11f,1206.17f,8.87f,1.32f);
                    zulFarrakMoveIfAlive(instanceId,Z::kWeegli,1877.52f,1199.63f,8.87f,1.32f);
                }
                break;
            default:break;
        }
    }
}
/// OnUnitDeath: Bly dead is PYRAMID_DONE.
void zulFarrakUnitDeath(LocalRealmNpc& n) {if(n.entry==ZulFarrakInstance::kBly)zulFarrakSetPhase(n.instanceId,ZulFarrakInstance::kDone);}

// ---------------------------------------------------------------- P16 the classic instance scripts' saved data
// partial-instance 48 instance_blackfathom_deeps Kalimdor/BlackfathomDeeps/instance_blackfathom_deeps.cpp
// partial-instance 33 instance_shadowfang_keep EasternKingdoms/ShadowfangKeep/instance_shadowfang_keep.cpp
// partial-instance 70 instance_uldaman EasternKingdoms/Uldaman/instance_uldaman.cpp
// partial-instance 129 instance_razorfen_downs Kalimdor/RazorfenDowns/instance_razorfen_downs.cpp
/// P16 the instance scripts of the classic dungeons whose WriteSaveDataMore keeps their _encounters: each SetData stores its value
/// (the data table, patch_instance_scripts.py PORTED_STATE: kept and saved with the instance; the creature and object SmartAI that
/// write them run as generated - Fenrus', Nandos', Deathstalker Adamant's / Sorcerer Ashcrombe's courtyard lists,
/// Gelihast's, Aku'mai's, the Fires of Aku'mai, the Keystone, the Stone Keepers, Archaedas, the Gong, Tomb Fiends / Reavers and
/// Tuten'kash), and OnGameObjectCreate reads them back for an object whose state the instance has not changed yet:
///  * Blackfathom Deeps: the Fires of Aku'mai (21118-21121) in use and active with TYPE_AKU_MAI_EVENT (5) DONE; the Shrine of
///    Gelihast (103015) selectable with TYPE_GELIHAST (0) DONE; Aku'mai's door (21117) open with the four fires and the event
///    DONE. OnCreatureCreate / OnUnitDeath count the fires' summons (Barbed Crustacean 4823, Aku'mai Servant 4978, Murkshallow
///    Softshell 4977, Aku'mai Snapjaw 4825 - summoned, CORPSE_TIMED_DESPAWN, so the count is the living ones): the last one dying
///    with the four fires DONE opens the door and sets TYPE_AKU_MAI_EVENT DONE (blackfathomUnitDeath). The Altar of the Deeps'
///    TYPE_AKU_MAI (6) is written by no script at the pin, so it stays unselectable as spawned (not saved either).
///  * Shadowfang Keep: the Courtyard door (18895), the Sorcerer's door (18972) and Arugal's door (18971) open with
///    TYPE_COURTYARD (0), TYPE_FENRUS_THE_DEVOURER (1) and TYPE_WOLF_MASTER_NANDOS (2) DONE.
///  * P16 Maraudon (instance_maraudon): TYPE_NOXXION (0, Noxxion's SmartAI SET_INST_DATA 0 3 at his death, beside his
///    SET_GO_STATE on the Corruption Spewer) kept and saved as written (ReadSaveDataMore); OnGameObjectCreate opens the Corruption
///    Spewer (178570, an inert GAMEOBJECT_TYPE_TRAP the catalog places as a stateful object: patch_instance_catalog inert_state_trap)
///    with TYPE_NOXXION DONE (HandleGameObject).
///  * Uldaman: the Seal of Khaz'Mul (124372) and the Keystone (124371) open and unselectable with DATA_IRONAYA_DOORS (0) DONE,
///    the Temple Door (124367) open with DATA_STONE_KEEPERS (1) DONE, the Ancient Vault door (124369) open with DATA_ARCHAEDAS (2)
///    DONE. SetData(DATA_ARCHAEDAS) opens the vault door with DONE and the Archaedas temple door (141869) unless IN_PROGRESS;
///    OnCreatureCreate respawns a dead Stone Keeper (4857) while DATA_STONE_KEEPERS is not DONE (classicCreatureCreate). The two
///    altars (one-participant GAMEOBJECT_TYPE_SUMMONING_RITUAL, ritualPersistent) cast their spell 5 s after the use (GameObject::
///    Update's GO_NOT_READY cooldown): spell_uldaman_sub_boss_agro_keepers (Altar of the Keepers 130511, 11568) - the nearest living
///    Stone Keeper within 100 yd of the caster gets SetData(1, 1); spell_uldaman_boss_agro_archaedas (Altar of Archaedas 133234,
///    10340) - unless DATA_ARCHAEDAS is IN_PROGRESS or DONE: SetData(DATA_ARCHAEDAS, IN_PROGRESS) and the nearest living Archaedas
///    (2748) within 100 yd SetData(1, 1). Not shown: the ritual's channel (animSpell 11206).
///  * Razorfen Downs: the Gong (148917) unselectable with _gongPhase DONE; GetData(GO_GONG) answers the Gong's conditions. Not
///    kept: _firesState (SetData(GO_BELNISTRASZS_BRAZIER)) - its only reader deletes the idol's fire objects at their creation,
///    which the realm cannot take out of the world (as Belnistrasz's port notes), so the value is not saved.
///  * P16 Deadmines (instance_deadmines): _encounters TYPE_RHAHK_ZOR (0, Rhahk'Zor's SmartAI SET_INST_DATA 0 3 at his death) and
///    TYPE_CANNON (1, written by no script) kept and saved, IN_PROGRESS loading as NOT_STARTED (its Load); OnGameObjectCreate sets
///    the Factory Door's (13965) loot state GO_ACTIVATED with TYPE_RHAHK_ZOR DONE, so the Door Lever's ACTIVATE_GOBJECT (UseDoorOrButton
///    of a non-ready door) no longer closes it. Its other objects' AllowSaveToDB (the saved GO states) is the realm's own saving of
///    every changed instance object (Save49); the Iron Clad Door's DespawnOrUnsummon at a saved active state is not shown - the saved
///    open door lets characters through as the absent one does.
///  * P16 Gnomeregan (instance_gnomeregan): _encounters TYPE_GRUBBIS (0, Grubbis' SmartAI SET_INST_DATA 0 3 at his death - Grubbis
///    comes with Blastmaster Emi Shortfuse's escort, her creature group 4) kept and saved as written (ReadSaveDataMore);
///    OnCreatureCreate despawns Blastmaster Emi Shortfuse (7998) with TYPE_GRUBBIS DONE (classicCreatureCreate; a respawned Emi
///    counts as created anew at the next character's entry). Its cave-ins' and doors' AllowSaveToDB is the realm's own saving.
struct ClassicInstances {
    enum : uint32_t { kBfd=48, kSfk=33, kUldaman=70, kRfd=129, kDeadmines=36, kGnomeregan=90, kMaraudon=349, kCorruptionSpewer=178570, kEmiShortfuse=7998, kGong=148917,
                      kStoneKeeper=4857, kArchaedas=2748, kAltarKeepers=130511, kAltarArchaedas=133234, kRitualMs=5000,
                      kFactoryDoor=13965 };
    static bool map(uint32_t m){return m==kBfd||m==kSfk||m==kUldaman||m==kRfd||m==kDeadmines||m==kGnomeregan||m==kMaraudon;}
};
/// P16 InstanceScript::IsEncounterInProgress (InstanceScript.cpp:147: a boss state IN_PROGRESS) with the instance scripts'
/// overrides - read by InstanceMap::CannotEnter (Map.cpp:2004: a raid or the Halls of Reflection, TRANSFER_ABORT_ZONE_IN_COMBAT)
/// and Spell::CheckCast's resurrection guard (Spell.cpp:5797). The overrides:
///  * instance_halls_of_stone: Encounter[i] or the boss state i IN_PROGRESS, BRANN_BRONZEBEARD (4) left out;
///  * instance_vault_of_archavon: m_auiEncounter[0..3] IN_PROGRESS. Not carried: its Wintergrasp clause (Wintergrasp.KickVoAPlayers,
///    the battlefield's war time and timer) - the realm runs no Wintergrasp battlefield;
///  * instance_culling_of_stratholme: never; instance_pit_of_saron (DATA_GARFROST .. DATA_TYRANNUS), instance_utgarde_pinnacle
///    (Encounters[0..3]): the data IN_PROGRESS; instance_utgarde_keep: a boss state or m_auiEncounter[0..2]; instance_trial_of_the_champion:
///    m_auiEncounter[0..2] (the port's persistent keys 1000-1002);
///  * instance_ulduar: a boss state, or Flame Leviathan (33113) in combat (his state stays SPECIAL);
///  * instance_violet_hold: _encounterStatus (the port's status); instance_halls_of_reflection: a character inside and _waveNumber,
///    or _isLichKingFightActive; instance_trial_of_the_crusader: EncounterStatus while a living character is inside (Barrett's
///    port's encounter; without one the reference sets it back to NOT_STARTED, which the port's own InstanceCleanup does).
bool instanceEncounterInProgress(uint32_t instanceId,const std::vector<LocalRealmPlayer*>& players) {
    const LocalInstanceState* inst=nullptr;
    for(const auto& i:instances)if(i.id==instanceId){inst=&i;break;}
    if(!inst)return false;
    const uint32_t m=inst->mapId;
    const auto data=[&](uint32_t t){return instanceDataValue(instanceId,m,t)==kLocalBossInProgress;};
    const auto anyData=[&](uint32_t from,uint32_t to){for(uint32_t t=from;t<=to;++t)if(data(t))return true;return false;};
    const auto boss=[&]{return std::find(inst->bossStates.begin(),inst->bossStates.end(),kLocalBossInProgress)!=inst->bossStates.end();};
    const auto inside=[&]{return std::any_of(players.begin(),players.end(),[&](const LocalRealmPlayer* p){return p&&p->mapId==m&&p->instanceId==instanceId;});};
    switch(m) {
        case 599u: for(uint32_t i=0;i<6;++i)if(i!=4u&&(data(i)||bossState(instanceId,i)==kLocalBossInProgress))return true; return false;
        case 624u: return anyData(0,3);
        case 595u: return false;
        case 658u: return anyData(0,2);
        case 575u: return anyData(0,3);
        case 574u: return boss()||anyData(0,2);
        case 650u: return anyData(1000,1002);
        case 603u:
            if(boss())return true;
            for(const auto& n:npcs)if(n.entry==33113u&&n.instanceId==instanceId&&n.mapId==m&&!n.dead&&
                std::any_of(n.threat.begin(),n.threat.end(),[](const auto& e){return e.guid!=0;}))return true;
            return false;
        case VioletHoldInstance::kMap: {const auto it=violetHoldStates.find(instanceId);return it!=violetHoldStates.end()&&it->second.status==kLocalBossInProgress;}
        case HallsOfReflectionInstance::kMap: {const auto it=hallsOfReflectionStates.find(instanceId);
            return it!=hallsOfReflectionStates.end()&&((inside()&&it->second.waveNumber)||it->second.lkFightActive);}
        case 649u:
            for(auto& n:npcs)if(n.entry==toc::kBarrett&&n.instanceId==instanceId&&n.mapId==m)
                if(const auto* b=dynamic_cast<const PortBarrettRamsey*>(creatureAI(n)))
                    return b->encounter==toc::kInProgress&&std::any_of(players.begin(),players.end(),[&](const LocalRealmPlayer* p){
                        return p&&p->mapId==m&&p->instanceId==instanceId&&!p->dead&&p->health;});
            return false;
        default: return boss();
    }
}
uint32_t classicData(uint32_t instanceId,uint32_t mapId,uint32_t type) const {return instanceDataValue(instanceId,mapId,type);}
void classicObjectCreate(uint32_t instanceId,const LocalGameObject& o,LocalInstanceObjectState& s) const {
    using C=ClassicInstances;
    const auto done=[&](uint32_t type){return classicData(instanceId,o.mapId,type)==kLocalBossDone;};
    switch(o.mapId) {
        case C::kBfd:
            if(o.entry>=21118u&&o.entry<=21121u&&done(5)){s.flags|=kLocalGoFlagInUse;s.open=true;}
            else if(o.entry==103015u&&done(0))s.flags&=~kLocalGoFlagNotSelectable;
            else if(o.entry==21117u&&done(1)&&done(2)&&done(3)&&done(4)&&done(5))s.open=true;
            break;
        case C::kSfk:
            if((o.entry==18895u&&done(0))||(o.entry==18972u&&done(1))||(o.entry==18971u&&done(2)))s.open=true;
            break;
        case C::kUldaman:
            if((o.entry==124372u||o.entry==124371u)&&done(0)){s.open=true;s.flags|=kLocalGoFlagNotSelectable;}
            else if((o.entry==124367u&&done(1))||(o.entry==124369u&&done(2)))s.open=true;
            break;
        case C::kRfd:if(o.entry==C::kGong&&done(C::kGong))s.flags|=kLocalGoFlagNotSelectable;break;
        // instance_deadmines: `SetLootState(GO_ACTIVATED)` (its GoState is the saved one).
        case C::kDeadmines:if(o.entry==C::kFactoryDoor&&done(0))s.activated=true;break;
        case C::kMaraudon:if(o.entry==C::kCorruptionSpewer&&done(0))s.open=true;break; // instance_maraudon: HandleGameObject(open)
        default:break;
    }
}
/// instance_uldaman SetData(DATA_ARCHAEDAS): HandleGameObject(ancientVaultDoor, DONE), HandleGameObject(archaedasTempleDoor, !IN_PROGRESS).
void classicSetData(uint32_t mapId,uint32_t instanceId,uint32_t type,uint32_t data) {
    if(mapId!=ClassicInstances::kUldaman||type!=2u)return;
    instanceHandleGameObject(mapId,instanceId,124369u,data==kLocalBossDone);
    instanceHandleGameObject(mapId,instanceId,141869u,data!=kLocalBossInProgress);
}
/// instance_blackfathom_deeps OnUnitDeath: the fires' summons counted at their creation; the last one dead opens the door.
void blackfathomUnitDeath(const LocalRealmNpc& n) {
    using C=ClassicInstances;
    const auto counted=[](const LocalRealmNpc& m){return m.npcSummonType&&(m.entry==4823u||m.entry==4978u||m.entry==4977u||m.entry==4825u);};
    if(!counted(n))return;
    for(const auto& m:npcs)if(&m!=&n&&m.mapId==C::kBfd&&m.instanceId==n.instanceId&&counted(m)&&!m.dead&&!m.npcDespawned&&!m.npcUnsummoned)return;
    const auto done=[&](uint32_t t){return instanceDataValue(n.instanceId,C::kBfd,t)==kLocalBossDone;};
    if(!(done(1)&&done(2)&&done(3)&&done(4)))return; // IsFireEventDone
    instanceHandleGameObject(C::kBfd,n.instanceId,21117u,true);
    // `_encounters[TYPE_AKU_MAI_EVENT] = DONE` (no SetData: the instance's later save keeps it)
    instanceStoreClassicData(C::kBfd,n.instanceId,5u,kLocalBossDone);
    LOG_INFO("[LOCAL_INSTANCE_PORT] blackfathom aku'mai door open instance=",n.instanceId);
}
void instanceStoreClassicData(uint32_t mapId,uint32_t instanceId,uint32_t type,uint32_t data) {
    for(auto& inst:instances)if(inst.id==instanceId&&inst.mapId==mapId) {
        auto it=std::lower_bound(inst.data.begin(),inst.data.end(),std::make_pair(type,0u),[](const auto& a,const auto& b){return a.first<b.first;});
        if(it!=inst.data.end()&&it->first==type)it->second=data;
        else if(inst.data.size()<kLocalMaxInstanceDataValues)inst.data.insert(it,{type,data});
        return;
    }
}
/// OnCreatureCreate of the classic scripts, each spawned creature once as it first appears (the first character inside).
std::map<uint32_t,std::set<uint64_t>> classicCreated;
void classicCreatureCreate(uint32_t mapId,uint32_t instanceId,const std::vector<LocalRealmPlayer*>& players) {
    auto& seen=classicCreated[instanceId];
    for(auto& m:npcs) {
        // instance_gnomeregan: a dead or despawned Emi is created anew when she respawns
        if(mapId==ClassicInstances::kGnomeregan&&m.mapId==mapId&&m.instanceId==instanceId&&m.entry==ClassicInstances::kEmiShortfuse&&!m.npcSummonType&&
           (m.dead||m.npcDespawned)){seen.erase(m.guid);continue;}
        if(m.mapId!=mapId||m.instanceId!=instanceId||m.npcSummonType||!seen.insert(m.guid).second)continue;
        // instance_uldaman: a Stone Keeper not alive while DATA_STONE_KEEPERS is not DONE is respawned (Creature::Respawn)
        if(mapId==ClassicInstances::kUldaman&&m.entry==ClassicInstances::kStoneKeeper&&m.dead&&
           instanceDataValue(instanceId,mapId,1u)!=kLocalBossDone)m.respawnTimer=0.f;
        // instance_gnomeregan: `if (_encounters[TYPE_GRUBBIS] == DONE) creature->DespawnOrUnsummon()`
        if(mapId==ClassicInstances::kGnomeregan&&m.entry==ClassicInstances::kEmiShortfuse&&!m.dead&&
           instanceDataValue(instanceId,mapId,0u)==kLocalBossDone)npcForceDespawn(m,players);
    }
}
/// The Uldaman altars' rituals: the use fills the one participant, 5 s later the user casts the ritual's spell.
struct ClassicRitual { uint32_t instanceId=0, entry=0, ms=0; uint64_t caster=0; };
std::vector<ClassicRitual> classicRituals;
void uldamanAltarUsed(const LocalRealmPlayer& p,const LocalGameObject& o) {
    if(p.mapId!=ClassicInstances::kUldaman||!p.instanceId)return;
    // GetUniqueUseCount() == reqParticipants: the ritual is complete and waits for its cooldown (GO_NOT_READY)
    if(std::any_of(classicRituals.begin(),classicRituals.end(),[&](const auto& r){return r.instanceId==p.instanceId&&r.entry==o.entry;}))return;
    if(classicRituals.size()<16)classicRituals.push_back({p.instanceId,o.entry,ClassicInstances::kRitualMs,p.guid});
}
LocalRealmNpc* classicNearestAlive(const LocalRealmPlayer& p,uint32_t entry,float range) {
    LocalRealmNpc* best=nullptr;float bd=range*range;
    for(auto& m:npcs)if(m.entry==entry&&m.mapId==p.mapId&&m.instanceId==p.instanceId&&!m.dead&&m.health&&!m.npcDespawned&&!m.npcUnsummoned) {
        const float d=distance2(p.x,p.y,p.z,m.x,m.y,m.z);if(d<=bd){bd=d;best=&m;}
    }
    return best;
}
void classicUpdate(uint32_t elapsedMs) {
    using C=ClassicInstances;
    for(auto it=classicRituals.begin();it!=classicRituals.end();) {
        if(it->ms>elapsedMs){it->ms-=elapsedMs;++it;continue;}
        const auto r=*it;it=classicRituals.erase(it);
        const auto& players=instancePortPlayers();
        const LocalRealmPlayer* caster=nullptr;
        for(const auto* p:players)if(p&&p->guid==r.caster&&p->mapId==C::kUldaman&&p->instanceId==r.instanceId)caster=p;
        if(!caster)continue; // no spellCaster: GO_JUST_DEACTIVATED
        if(r.entry==C::kAltarKeepers) { // 11568 spell_uldaman_sub_boss_agro_keepers
            if(auto* keeper=classicNearestAlive(*caster,C::kStoneKeeper,100.f))smartSetData(*keeper,1,1,caster->guid,players);
        } else { // 10340 spell_uldaman_boss_agro_archaedas
            const uint32_t state=instanceDataValue(r.instanceId,C::kUldaman,2u);
            if(state==kLocalBossInProgress||state==kLocalBossDone)continue;
            smartSetInstanceData(C::kUldaman,r.instanceId,2u,kLocalBossInProgress);
            if(auto* archaedas=classicNearestAlive(*caster,C::kArchaedas,100.f))smartSetData(*archaedas,1,1,caster->guid,players);
        }
        LOG_INFO("[LOCAL_INSTANCE_PORT] uldaman altar ritual entry=",r.entry," instance=",r.instanceId);
    }
}

// ---------------------------------------------------------------- dispatch
void sunkenTempleTick(uint32_t instanceId) {
    auto it=sunkenTempleStates.find(instanceId);
    if(it==sunkenTempleStates.end()||it->second.scheduledEvents.empty())return;
    auto& state=it->second;
    const uint32_t event=state.scheduledEvents.front();state.scheduledEvents.erase(state.scheduledEvents.begin());
    if(event!=SunkenTempleInstance::kDataStatues)return;
    state.statuePhase=sunkenTempleData(instanceId,SunkenTempleInstance::kDataStatues)+1;
    instanceStorePersistentData(SunkenTempleInstance::kMap,instanceId,
        SunkenTempleInstance::kDataStatues,state.statuePhase);
    sunkenTempleProjectPhase(instanceId,state.statuePhase);
}
/// InstanceScript::SetData after the value is kept (smartSetInstanceData).
void instancePortSetData(uint32_t mapId,uint32_t instanceId,uint32_t type,uint32_t data) {
    if(!instanceId)return;
    // Sunken Temple's statue phase is a custom GetData value driven by an
    // EventMap, not a pass-through/persisted InstanceData type. Keep it out
    // of the generated fully-admitted InstanceScript map list.
    if(mapId==SunkenTempleInstance::kMap) {
        if(type==SunkenTempleInstance::kDataStatues||type==SunkenTempleInstance::kDataDefenderKilled||
           type==SunkenTempleInstance::kDataEranikusFight)
            sunkenTempleSetData(instanceId,type,data);
        return;
    }
    if(mapId==576u&&type>=188526u&&type<=188528u){nexusSphereSetData(instanceId,type);return;} // P16 instance_nexus SetData
    if(ClassicInstances::map(mapId)){classicSetData(mapId,instanceId,type,data);return;} // P16
    if(!localInstancePort(mapId))return;
    switch(mapId) {
        case BrdInstance::kMap:brdSetData(instanceId,type,data);break;
        case ScholomanceInstance::kMap:scholomanceSetData(instanceId,type,data);break; // 3.22
        case ArcatrazInstance::kMap:arcatrazSetData(instanceId,type,data);break; // 4.1083
        case Aq20Instance::kMap:aq20SetData(instanceId,type);break; // 4.1465
        case ZulAmanInstance::kMap:zulAmanSetData(instanceId,type,data);break; // 4.1465
        case PitOfSaronInstance::kMap:pitOfSaronSetData(instanceId,type,data);break; // 4.1465
        case BlackMorassInstance::kMap:blackMorassSetData(instanceId,type,data);break; // 4.1475
        case OldHillsbradInstance::kMap:oldHillsbradSetData(instanceId,type,data);break; // 4.1475
        case HyjalInstance::kMap:hyjalSetData(instanceId,type,data);break; // 4.1477
        case KarazhanInstance::kMap:karazhanSetData(instanceId,type,data);break; // 4.1477
        case CullingInstance::kMap:cullingSetData(instanceId,type,data);break; // 4.1483
        case UlduarInstance::kMap:ulduarSetData(instanceId,type,data);break; // 4.1544
        case BlackrockSpireInstance::kMap:if(type==kBrsBossUrok&&data==kLocalBossFail)blackrockSpireUrokFail(instanceId); // 4.1689
            if(type==kBrsDataSolakar)blackrockSpireSolakarSetData(instanceId,data); // P16
            break;
        default:break;
    }
}
/// 4.1464 InstanceScript::DoAction (SMART_ACTION_DO_ACTION with instanceTarget, or a ported creature's instance->DoAction).
void instancePortDoAction(uint32_t mapId,uint32_t instanceId,int32_t action) {
    if(!instanceId||!localInstancePort(mapId))return;
    switch(mapId){case VioletHoldInstance::kMap:violetHoldDoAction(instanceId,action);break;
        case ZulAmanInstance::kMap:zulAmanDoAction(instanceId,action);break; // 4.1465
        case KarazhanInstance::kMap:karazhanDoAction(instanceId,action);break; // 4.1477
        default:break;}
}
/// 4.1083 an InstanceScript::SetBossState override, after the state changed.
void instancePortBossState(uint32_t mapId,uint32_t instanceId,uint32_t bossId,uint8_t state) {
    if(instanceId&&mapId==kShatteredHallsMap)shatteredHallsSave(instanceId); // P16 SaveToDB's WriteSaveDataMore
    if(!instanceId||!localInstancePort(mapId))return;
    switch(mapId){case ArcatrazInstance::kMap:arcatrazBossState(instanceId,bossId,state);break;
        case RubySanctumInstance::kMap:rubySanctumBossState(instanceId,bossId,state);break;
        case EyeOfEternityInstance::kMap:eyeOfEternityBossState(instanceId,bossId,state);break; // 4.1662
        case BloodFurnaceInstance::kMap:bloodFurnaceBossState(instanceId,bossId,state);break; // 4.1448
        case VioletHoldInstance::kMap:violetHoldBossState(instanceId,bossId,state);break; // 4.1464
        case Aq20Instance::kMap:aq20BossState(instanceId,bossId,state);break; // 4.1465
        case ZulAmanInstance::kMap:zulAmanBossState(instanceId,bossId,state);break; // 4.1465
        case BlackMorassInstance::kMap:blackMorassBossState(instanceId,bossId,state);break; // 4.1475
        case HallsOfReflectionInstance::kMap:horBossState(instanceId,bossId,state);break; // 4.1478
        case ForgeOfSoulsInstance::kMap:forgeOfSoulsBossState(instanceId,bossId,state);break; // 4.1602
        case IcecrownCitadelInstance::kMap:icecrownCitadelBossState(instanceId,bossId,state);break; // 4.1602
        case KarazhanInstance::kMap:karazhanBossState(instanceId,bossId,state);break; // 4.1477
        case SerpentShrineInstance::kMap:serpentShrineBossState(instanceId,bossId,state);break; // 4.1539
        case SunwellInstance::kMap:sunwellBossState(instanceId,bossId,state);sunwellKiljaedenBossState(instanceId,bossId,state);break; // 4.1542, 4.1546
        default:break;}
}
/// InstanceScript::OnUnitDeath (Unit::setDeathState(JUST_DIED)).
/// 4.1900 instance_ulduar OnUnitDeath: a creature dying in the Conservatory of Life (area 4656) starts Con-speed-atory's timed
/// event 21597 unless it ran in the last day (PERSISTENT_DATA_CONSPEEDATORY, kept per instance for the realm process). The
/// creature's area is the one the nearest character within 100 yd reports (the realm has no server-side area lookup).
std::unordered_map<uint32_t,int64_t> ulduarConspeedatory;
void ulduarConservatoryDeath(const LocalRealmNpc& n) {
    if(!auraOwnerProvider)return;
    const LocalRealmPlayer* nearest=nullptr;float best=100.f*100.f;
    for(const auto* p:auraOwnerProvider())if(p&&p->mapId==n.mapId&&p->instanceId==n.instanceId) {
        const float d=distance2(p->x,p->y,p->z,n.x,n.y,n.z);
        if(d<=best){best=d;nearest=p;}
    }
    if(!nearest)return;
    const auto at=playerAreas.find(nearest->guid);
    if(at==playerAreas.end()||at->second.second!=4656u)return; // AREA_THE_CONSERVATORY_OF_LIFE
    const int64_t nowSec=int64_t(std::time(nullptr));
    auto [it,fresh]=ulduarConspeedatory.try_emplace(n.instanceId,0);
    if(!fresh&&nowSec<=it->second+86400)return; // GameTime > conspeedatory + DAY
    startTimedAchievement(n.instanceId,n.mapId,1,21597);
    it->second=nowSec;
}
/// P16 npc_darkfallen_*::JustDied (icecrown_citadel.cpp: the four Crimson Hall spawns GUID_DARKFALLEN_ADVISOR 201479,
/// _ARCHMAGE 201482, _BLOOD_KNIGHT 201646, _NOBLE 201659) -> instance_icecrown_citadel SetData(DATA_BPC_TRASH_DIED): the fourth
/// makes DATA_BLOOD_PRINCE_TRASH (14) DONE, the passage boss of the Crimson Hall door 201376.
/// DEVIATION: the count (BloodPrinceTrashCount, SaveToDB) is kept per instance for the realm process; the boss state is saved.
std::unordered_map<uint32_t,uint8_t> iccBloodPrinceTrash;
void iccBloodPrinceTrashDeath(const LocalRealmNpc& n) {
    if(n.spawnId!=201479u&&n.spawnId!=201482u&&n.spawnId!=201646u&&n.spawnId!=201659u)return;
    auto& count=iccBloodPrinceTrash[n.instanceId];
    if(++count>=4u&&bossState(n.instanceId,14u)!=kLocalBossDone) {
        setBossState(n.instanceId,14u,kLocalBossNotStarted);setBossState(n.instanceId,14u,kLocalBossDone);
        LOG_INFO("[LOCAL_INSTANCE_PORT] icc blood prince trash done instance=",n.instanceId);
    }
}
// ---------------------------------------------------------------- Gundrak
// port-instance 604 instance_gundrak Northrend/Gundrak/instance_gundrak.cpp
/// P16 instance_gundrak OnUnitDeath (instance_gundrak.cpp:196-212): in heroic, a Ruins Dweller (29920) dying while Eck the
/// Ferocious (DATA_ECK_THE_FEROCIOUS 4) is not DONE cancels the instance's scheduler and, 1 s later, if no member of its
/// creature_formations group is alive, has it emote EMOTE_SUMMON_ECK (0) and summons Eck (29932) at 1624.70 891.43 95.08 1.2
/// (instance->SummonCreature: TEMPSUMMON_MANUAL_DESPAWN). Eck's own port sets his state (the underwater gate's passage door).
struct GundrakEckCheck { uint64_t dweller=0; uint32_t leader=0; uint32_t ms=0; };
std::unordered_map<uint32_t,GundrakEckCheck> gundrakEckChecks; // instance -> its one scheduled check (CancelAll)
void gundrakUnitDeath(const LocalRealmNpc& n) {
    if(n.entry!=29920u||n.spawnMode<1u||bossState(n.instanceId,4u)==kLocalBossDone)return;
    const auto* row=localCreatureFormation(n.spawnId);if(!row)return; // dweller->GetFormation()
    gundrakEckChecks[n.instanceId]={n.guid,row->leader,1000};
}
void gundrakUpdate(uint32_t elapsedMs) {
    for(auto it=gundrakEckChecks.begin();it!=gundrakEckChecks.end();) {
        if(it->second.ms>elapsedMs){it->second.ms-=elapsedMs;++it;continue;}
        const uint32_t instanceId=it->first;const auto check=it->second;it=gundrakEckChecks.erase(it);
        bool alive=false; // CreatureGroup::IsAnyMemberAlive
        for(const auto& m:npcs) {
            if(m.instanceId!=instanceId||m.mapId!=604u||m.dead||m.npcDespawned||m.npcUnsummoned)continue;
            if(const auto* r=localCreatureFormation(m.spawnId);r&&r->leader==check.leader){alive=true;break;}
        }
        if(alive)continue;
        if(auto* d=npc(check.dweller);d&&content->creatureText(d->entry,0))smartSpeak(d->guid,0,0,instancePortPlayers());
        npcSummonAt(604u,instanceId,0,29932u,1624.70f,891.43f,95.08f,1.2f,kLocalSummonManual,0,0,instancePortPlayers());
        LOG_INFO("[LOCAL_INSTANCE_PORT] gundrak eck summoned instance=",instanceId);
    }
}
void instancePortUnitDeath(LocalRealmNpc& n) {
    if(!n.instanceId)return;
    if(n.mapId==603)ulduarConservatoryDeath(n); // 4.1900
    if(n.mapId==631)iccBloodPrinceTrashDeath(n); // P16
    if(n.mapId==604u)gundrakUnitDeath(n); // P16
    if(n.mapId==ClassicInstances::kBfd)blackfathomUnitDeath(n); // P16
    if(n.mapId==SunkenTempleInstance::kMap){sunkenTempleUnitDeath(n);return;}
    if(!localInstancePort(n.mapId))return;
    switch(n.mapId) {
        case BrdInstance::kMap:brdUnitDeath(n);break;
        case ShadowLabyrinthInstance::kMap:shadowLabyrinthUnitDeath(n);break; // 3.26
        case BloodFurnaceInstance::kMap:bloodFurnaceUnitDeath(n);break; // 4.1448
        case Aq20Instance::kMap:aq20UnitDeath(n);break; // 4.1465
        case ZulAmanInstance::kMap:zulAmanUnitDeath(n);break; // 4.1465
        case HallsOfReflectionInstance::kMap:horUnitDeath(n);break; // 4.1478
        case HyjalInstance::kMap:hyjalUnitDeath(n);break; // 4.1477
        case PitOfSaronInstance::kMap:pitOfSaronUnitDeath(n);break; // 4.1602
        case StratholmeInstance::kMap:stratholmeUnitDeath(n);break; // 4.1689
        case KarazhanInstance::kMap:karazhanUnitDeath(n);break; // P16
        case ZulFarrakInstance::kMap:zulFarrakUnitDeath(n);break; // 4.1693
        default:break;
    }
}
/// InstanceScript::OnPlayerEnter: a living or dead character newly inside
/// an instance of a ported map (run after the region update).
std::set<std::pair<uint64_t,uint32_t>> instancePortPlayersInside; // player, instance
void instancePortsTick(const std::vector<LocalRealmPlayer*>& players) {
    std::set<std::pair<uint64_t,uint32_t>> inside;
    for(const auto* p:players) {
        if(!p||!p->instanceId||(!localInstancePort(p->mapId)&&p->mapId!=SunkenTempleInstance::kMap&&!ClassicInstances::map(p->mapId)))continue;
        inside.insert({p->guid,p->instanceId});
    }
    for(const auto& key:inside) {
        if(instancePortPlayersInside.count(key))continue;
        for(const auto* p:players)if(p&&p->guid==key.first) {
            if(p->mapId==SunkenTempleInstance::kMap) {
                const auto phase=sunkenTempleData(key.second,SunkenTempleInstance::kDataStatues);
                for(uint32_t completed=1;completed<=phase && completed<=SunkenTempleInstance::kMaxStatuePhase;++completed) {
                    sunkenTempleProjectPhase(key.second,completed);
                    // OnGameObjectCreate replaces all flags on statues below
                    // the saved phase, rather than replaying their SmartAI.
                    for(const auto* statue:content->instanceObjectsOnMap(SunkenTempleInstance::kMap)) {
                        if(!statue||statue->entry!=SunkenTempleInstance::kFirstStatue+completed-1)continue;
                        SmartUnit target;target.g=statue;
                        smartObjectFlags(key.second,0,kLocalGoFlagNotSelectable,{target});
                    }
                }
            }
            if(ClassicInstances::map(p->mapId))classicCreatureCreate(p->mapId,key.second,players); // P16
            switch(p->mapId){case BrdInstance::kMap:brdPlayerEnter(key.second);break;
                case Aq20Instance::kMap:aq20PlayerEnter(key.second,p->guid);break; // 4.1465
                case ZulAmanInstance::kMap:zulAmanPlayerEnter(key.second);break; // 4.1465
                case PitOfSaronInstance::kMap:pitOfSaronPlayerEnter(key.second,*p);break; // 4.1465
                case ForgeOfSoulsInstance::kMap:forgeOfSoulsPlayerEnter(key.second,*p);break; // 4.1602
                case IcecrownCitadelInstance::kMap:icecrownCitadelPlayerEnter(key.second,*p);break; // 4.1602
                case kShatteredHallsMap:shatteredHallsPlayerEnter(key.second,*p);break; // P15
                case BlackrockSpireInstance::kMap:blackrockSpirePlayerEnter(key.second);break; // 4.1472
                case BlackMorassInstance::kMap:blackMorassPlayerEnter(key.second);break; // 4.1475
                case OldHillsbradInstance::kMap:oldHillsbradPlayerEnter(key.second);break; // 4.1475
                case HallsOfReflectionInstance::kMap:horPlayerEnter(key.second,*p);break; // 4.1478
                case KarazhanInstance::kMap:karazhanPlayerEnter(key.second);break; // 4.1477
                case CullingInstance::kMap:cullingPlayerEnter(key.second,*p);break; // 4.1483
                case SunwellInstance::kMap:sunwellPlayerEnter(key.second);sunwellKiljaedenPlayerEnter(key.second);break; // 4.1542, 4.1546
                case UlduarInstance::kMap:ulduarPlayerEnter(key.second);break; // 4.1544
                case RubySanctumInstance::kMap:rubySanctumPlayerEnter(key.second);break; // 4.1662
                case EyeOfEternityInstance::kMap:eyeOfEternityPlayerEnter(key.second,*p);break; // 4.1662
                case ZulFarrakInstance::kMap:zulFarrakPlayerEnter(key.second);break; // 4.1693
                default:break;}
            break;
        }
    }
    instancePortPlayersInside=std::move(inside);
}
// ---------------------------------------------------------------- The Shattered Halls: the rescue timer
// port-instance 540 instance_shattered_halls Outland/HellfireCitadel/ShatteredHalls/instance_shattered_halls.cpp
/// P15 instance_shattered_halls (Outland/HellfireCitadel/ShatteredHalls/instance_shattered_halls.cpp): RescueTimer starts at
/// 100 min (Initialize, :57-62); the Shattered Hand Executioner (17301) created while it is above 25 min gets loot mode 2
/// (OnCreatureCreate, :69-71: the Unused Axe of the Executioner 31716, Trial of the Naaru: Mercy 10884). at_shattered_halls_
/// execution (area trigger 4524, :186-199) in a heroic instance sets DATA_ENTERED_ROOM, which at 100 min casts Kargath's
/// Executioner (39288) on the characters inside (DoCastSpellOnPlayers) and starts the count from 80 min (SetData, :96-108);
/// P16 Update (:137-167) counts it down: at 25 min 39288 comes off, 39289 goes on, the first prisoner (Rifleman Brownbeard
/// 17289 / Korag Proudmane 17295) is killed and the executioner loses loot mode 2 (RemoveLootMode); at 15 min 39289 off, 39290
/// on, the second (Captain Alina 17290 / Captain Boneshatter 17296) killed; at 0 39290 off and the third (Private Jacint 17292 /
/// Scout Orgarr 17297) killed (Unit::Kill(prisoner, prisoner)). P16 WriteSaveDataMore / ReadSaveDataMore: RescueTimer is kept
/// with the instance (patch_instance_scripts.py PORTED_STATE, persistent key 1000, initially 100 min) at each SaveToDB - every
/// SetBossState (shatteredHallsSave) - and read back when the instance returns, so the count goes on from the saved value
/// (a timer saved at 100 min or at 0 stands still, as Update's `RescueTimer && RescueTimer < 100 min`).
/// Not kept: Kargath's map-wide line at the start (CHAT_MSG_ADDON in LANG_ADDON: no chat line a client shows). The milestones
/// fire as the count passes the whole second (the reference compares RescueTimer / 1000 each update).
static constexpr uint32_t kShatteredHallsMap=540,kShatteredExecutioner=17301,kShatteredRescueFullMs=100u*60000u,
                          kShatteredRescueStartMs=80u*60000u,kShatteredRescueAxeMs=25u*60000u,kShatteredRescueKey=1000u;
std::map<uint32_t,uint32_t> shatteredHallsRescueMs; // instance -> RescueTimer (loaded from the instance's saved data)
uint32_t& shatteredHallsTimer(uint32_t instanceId) {
    const auto found=shatteredHallsRescueMs.find(instanceId);
    if(found!=shatteredHallsRescueMs.end())return found->second;
    return shatteredHallsRescueMs[instanceId]=std::min(instanceDataValue(instanceId,kShatteredHallsMap,kShatteredRescueKey),kShatteredRescueFullMs);
}
/// SaveToDB (InstanceScript::SetBossState): WriteSaveDataMore's RescueTimer.
void shatteredHallsSave(uint32_t instanceId) {
    instanceStorePersistentData(kShatteredHallsMap,instanceId,kShatteredRescueKey,shatteredHallsTimer(instanceId));
}
void shatteredHallsCast(uint32_t instanceId,uint32_t off,uint32_t on) {
    for(auto* p:instancePortPlayers())if(p&&p->mapId==kShatteredHallsMap&&p->instanceId==instanceId) {
        if(off)outdoorRemoveAura(*p,off);
        if(on)outdoorCastAura(*p,on);
    }
}
void shatteredHallsKillPrisoner(uint32_t instanceId,uint32_t alliance,uint32_t horde) {
    for(auto& m:npcs)if((m.entry==alliance||m.entry==horde)&&m.mapId==kShatteredHallsMap&&m.instanceId==instanceId&&!m.dead&&!m.npcDespawned&&!m.npcUnsummoned)
        {npcKillSelf(m,instancePortPlayers());break;}
}
/// P15 OnCreatureCreate's team swaps (instance_shattered_halls.cpp:65-95): in a Horde instance (GetTeamIdInInstance - Shattered
/// Halls is a two-faction instance: MapInstanced::CreateInstance sets the first character's team) the Alliance prisoners and
/// quest giver become their Horde counterparts by UpdateEntry - Rifleman Brownbeard 17289 -> Korag Proudmane 17295, Captain
/// Alina 17290 -> Captain Boneshatter 17296, Private Jacint 17292 -> Scout Orgarr 17297, Randy Whizzlesprocket 17288 -> Drisella
/// 17294 (Imprisoned in the Citadel: Alliance 9524, Horde 9525). The creatures already in the world swap at the first entry, the
/// ones a later region load creates at the next tick (as OnCreatureCreate for each creature added to the map). DEVIATION (as
/// Icecrown Citadel's swaps): the first entering character's team, a group leader's team is not preferred; kept in memory.
std::map<uint32_t,uint8_t> shatteredHallsTeams; // instance -> TEAM_ALLIANCE 0 / TEAM_HORDE 1
void shatteredHallsSwapTeam() {
    static constexpr uint32_t kSwaps[4][2]={{17289,17295},{17290,17296},{17292,17297},{17288,17294}};
    if(std::none_of(shatteredHallsTeams.begin(),shatteredHallsTeams.end(),[](const auto& t){return t.second==1;}))return;
    for(auto& m:npcs) {
        if(m.mapId!=kShatteredHallsMap||!m.instanceId||m.npcUnsummoned)continue;
        const auto team=shatteredHallsTeams.find(m.instanceId);
        if(team==shatteredHallsTeams.end()||team->second!=1)continue;
        for(const auto& s:kSwaps)if(m.entry==s[0]){npcUpdateTemplate(m,s[1],false);break;}
    }
}
void shatteredHallsPlayerEnter(uint32_t instanceId,const LocalRealmPlayer& p) {
    if(shatteredHallsTeams.count(instanceId))return;
    shatteredHallsTeams[instanceId]=localPlayerAlliance(p)?0:1;
    shatteredHallsSwapTeam();
}
void shatteredHallsEnteredRoom(const LocalRealmPlayer& p) {
    if(p.mapId!=kShatteredHallsMap||!p.instanceId)return;
    uint8_t difficulty=0;for(const auto& s:instances)if(s.id==p.instanceId){difficulty=s.difficulty;break;}
    if(!(difficulty&1u))return; // GetMap()->IsHeroic()
    auto& t=shatteredHallsTimer(p.instanceId);
    if(t!=kShatteredRescueFullMs)return; // only while RescueTimer is still 100 min
    shatteredHallsCast(p.instanceId,0,39288u); // DoCastSpellOnPlayers(SPELL_KARGATHS_EXECUTIONER_1)
    t=kShatteredRescueStartMs;
}
void shatteredHallsUpdate(uint32_t elapsedMs) {
    for(const auto& i:instances)if(i.mapId==kShatteredHallsMap)shatteredHallsTimer(i.id); // ReadSaveDataMore of a returned instance
    for(auto& [instanceId,t]:shatteredHallsRescueMs) {
        if(!t||t>=kShatteredRescueFullMs)continue;
        const uint32_t before=t/1000u;t-=std::min(t,elapsedMs);const uint32_t after=t/1000u;
        const auto passed=[&](uint32_t sec){return before>sec&&after<=sec;};
        if(passed(25u*60u)){shatteredHallsCast(instanceId,39288u,39289u);shatteredHallsKillPrisoner(instanceId,17289u,17295u);}
        else if(passed(15u*60u)){shatteredHallsCast(instanceId,39289u,39290u);shatteredHallsKillPrisoner(instanceId,17290u,17296u);}
        else if(after==0u&&before>0u){shatteredHallsCast(instanceId,39290u,0);shatteredHallsKillPrisoner(instanceId,17292u,17297u);}
    }
}
/// The loot mode instance_shattered_halls gives a creature beside its port's (LootTemplate::Process's mask).
uint32_t instanceScriptLootMode(const LocalRealmNpc& n) const {
    if(n.mapId!=kShatteredHallsMap||!n.instanceId||n.entry!=kShatteredExecutioner)return 0;
    const auto found=shatteredHallsRescueMs.find(n.instanceId);
    const uint32_t t=found!=shatteredHallsRescueMs.end()?found->second:std::min(instanceDataValue(n.instanceId,kShatteredHallsMap,kShatteredRescueKey),kShatteredRescueFullMs);
    return t>kShatteredRescueAxeMs?2u:0u;
}
/// InstanceScript::Update(diff), called once each authority tick even when no
/// player is online; events run on the next tick after a SetData action.
void instancePortsUpdate(uint32_t elapsedMs) {
    brdTombUpdate(elapsedMs); // 4.1438
    shatteredHallsUpdate(elapsedMs); // P15
    shatteredHallsSwapTeam(); // P15 OnCreatureCreate's Horde swaps of newly loaded creatures
    bloodFurnaceTick(); // 4.1448
    violetHoldUpdate(elapsedMs); // 4.1464
    aq20Update(elapsedMs); // 4.1465
    stratholmeUpdate(elapsedMs); // 4.1689
    zulFarrakUpdate(elapsedMs); // 4.1693
    zulAmanUpdate(elapsedMs); // 4.1465
    blackrockSpireUpdate(elapsedMs); // 4.1472
    blackMorassUpdate(elapsedMs); // 4.1475
    oldHillsbradUpdate(elapsedMs); // 4.1475
    horUpdate(elapsedMs); // 4.1478
    hyjalUpdate(elapsedMs); // 4.1477
    karazhanUpdate(elapsedMs); // 4.1477
    cullingUpdate(elapsedMs); // 4.1483
    serpentShrineUpdate(elapsedMs); // 4.1539
    icecrownGunshipUpdate(elapsedMs); // P16 EVENT_RESPAWN_GUNSHIP
    gundrakUpdate(elapsedMs); // P16 the heroic Eck summon
    magistersTerraceUpdate(elapsedMs); // P15 EVENT_SPAWN_KALECGOS
    classicUpdate(elapsedMs); // P16 the Uldaman altars' rituals
    std::vector<uint32_t> pending;
    for(const auto& [id,state]:sunkenTempleStates)if(!state.scheduledEvents.empty())pending.push_back(id);
    for(uint32_t id:pending)sunkenTempleTick(id);
}

// ---------------------------------------------------------------- 4.1539 Serpentshrine Cavern
// port-instance 548 instance_serpent_shrine Outland/CoilfangReservoir/SerpentShrine/instance_serpent_shrine.cpp
/// 4.1539 instance_serpentshrine_cavern_InstanceMapScript's script parts the ports need: SetBossState(DATA_LADY_VASHJ, any)
/// makes the four Shield Generators not selectable; SetData(DATA_ACTIVATE_SHIELD) makes them selectable and has Lady Vashj
/// summon a World Trigger at each (serpentShrineActivateShield returns the generators' positions to her port). With it the
/// Strange Pool (go_strange_pool, boss_lurker_below.cpp): a character's fishing bobber within the pool's 20 yd (Fishing's
/// GameObject::Use FISHINGNODE: the hole around makes the catch certain, the hole's Use runs its script first) rolls 25 %
/// while the Lurker is not done and no encounter is in progress - the Lurker (MANUAL_DESPAWN at the script's point) with
/// DoAction(ACTION_START_EVENT), the pool gone for 7 days; else the pool's LOOT_FISHINGHOLE 17519. The Lurker's evade
/// brings the pool back 10 s later. The bridge console (184568, its SmartGameObjectAI's GossipHello rows: SMART_ACTION_
/// ACTIVATE_GOBJECT at instance storage 26-29, the console and the three Coilfang Bridge parts, no repeat) and the Tainted
/// Core's Throw (38134 CREATE_ITEM at an ally within 40 yd; boss_lady_vashj.cpp's core handover) are carried here.
/// Deviations: the console's rows are refused by the generator (target 205): its use opens the three bridge parts once per
/// instance (the console itself toggles by its own door use). The pool's despawn and the console's use are kept by the
/// running session (the reference saves the pool's respawn time and the objects' states in the instance's save). The
/// Throw's item is moved from the thrower to the target (the reference's cast spends the thrower's core and creates one);
/// the target's Paralyze is not applied. The pool's player cast of 54587 (the achievement's spawn trigger) is not cast. The
/// creatures' boss boundaries, Seer Olum's flags at creation, the Coilfang Frenzy count and the platform keepers' count are
/// not run here (Karathress's port carries Olum's walk).
struct SerpentShrineInstance {
    enum : uint32_t { kMap=548, kBossLurker=1, kBossVashj=5, kBosses=6, kLurker=21217, kGenerator1=185051, kGenerator4=185054,
                      kBridge1=184203, kBridge2=184204, kBridge3=184205, kTaintedCore=31088, kPoolLoot=17519,
                      kPoolRespawnMs=10000, kPoolSpawn=16818, kPoolGoneSeconds=7*86400 };
    static constexpr int32_t kActionStartEvent=1;
    static constexpr float kPool[3]={40.4058f,-417.108f,-21.8351f};
    static constexpr float kPoolRadius=20.f; // data0 20 and LookupFishingHoleAround(20)
    static constexpr float kLurkerSpawn[4]={38.4567f,-417.324f,-18.916666f,2.94960f};
};
struct SerpentShrineState { bool poolGone=false, consoleUsed=false; uint32_t poolRespawnMs=0; };
std::map<uint32_t,SerpentShrineState> serpentShrineStates;
/// The fishing bobber at (x, y, z) lies in the Strange Pool, standing in its instance.
bool serpentShrineAtPool(uint32_t mapId,uint32_t instanceId,float x,float y,float z) {
    using S=SerpentShrineInstance;
    if(mapId!=S::kMap||!instanceId)return false;
    if(const auto it=serpentShrineStates.find(instanceId);it!=serpentShrineStates.end()&&it->second.poolGone)return false;
    return distance2(x,y,z,S::kPool[0],S::kPool[1],S::kPool[2])<=S::kPoolRadius*S::kPoolRadius;
}
/// go_strange_pool::OnGossipHello: true when the Lurker comes (the bobber's catch then ends there).
bool serpentShrinePoolFished(LocalRealmPlayer& p,const std::vector<LocalRealmPlayer*>& players) {
    using S=SerpentShrineInstance;
    const uint32_t instanceId=p.instanceId;
    bool inProgress=false;
    for(uint32_t b=0;b<S::kBosses;++b)if(bossState(instanceId,b)==kLocalBossInProgress)inProgress=true;
    const uint32_t chance=bossState(instanceId,S::kBossLurker)!=kLocalBossDone?25u:0u;
    if(smartRoll(0,99)>=chance||inProgress)return false; // roll_chance_i(...) && !IsEncounterInProgress()
    if(auto* lurker=npcSummonAt(S::kMap,instanceId,0,S::kLurker,S::kLurkerSpawn[0],S::kLurkerSpawn[1],S::kLurkerSpawn[2],S::kLurkerSpawn[3],
                                kLocalSummonManual,0,0,players))
        if(auto* ai=bindAI(*lurker,players))ai->doAction(S::kActionStartEvent);
    auto& st=serpentShrineStates[instanceId];st.poolGone=true;st.poolRespawnMs=0; // DespawnOrUnsummon, SetRespawnDelay(7 days)
    LOG_INFO("[LOCAL_INSTANCE_PORT] serpentshrine lurker summoned instance=",instanceId," player=",p.guid);
    return true;
}
/// P16 the Strange Pool's respawn time from now (Map::GetGORespawnTime for linked_respawn's linkType 1): its 10 s after the
/// Lurker's evade, 7 days after his summon (deviation: the session keeps the pool gone without counting those days down, so
/// the hold is always the full 7 days); 0 while it stands.
float serpentShrinePoolRemainingSeconds(uint32_t instanceId) const {
    const auto it=serpentShrineStates.find(instanceId);
    if(it==serpentShrineStates.end()||!it->second.poolGone)return 0.f;
    return it->second.poolRespawnMs?float(it->second.poolRespawnMs)/1000.f:float(SerpentShrineInstance::kPoolGoneSeconds);
}
/// boss_the_lurker_below::EnterEvadeMode: pool->Respawn(), SetRespawnTime(10).
void serpentShrinePoolRespawn(uint32_t instanceId) {
    if(!instanceId)return;
    auto& st=serpentShrineStates[instanceId];st.poolGone=true;st.poolRespawnMs=SerpentShrineInstance::kPoolRespawnMs;
}
std::vector<SmartUnit> serpentShrineGenerators(uint32_t instanceId) {
    std::vector<SmartUnit> out;
    for(const auto* o:content->instanceObjectsOnMap(SerpentShrineInstance::kMap))
        if(o&&o->entry>=SerpentShrineInstance::kGenerator1&&o->entry<=SerpentShrineInstance::kGenerator4&&instanceObjectInScope(*o,instanceId)){SmartUnit u;u.g=o;out.push_back(u);}
    return out;
}
/// SetBossState(DATA_LADY_VASHJ, any): the generators get GO_FLAG_NOT_SELECTABLE.
void serpentShrineBossState(uint32_t instanceId,uint32_t bossId,uint8_t) {
    if(bossId!=SerpentShrineInstance::kBossVashj)return;
    smartObjectFlags(instanceId,1,kLocalGoFlagNotSelectable,serpentShrineGenerators(instanceId));
}
/// SetData(DATA_ACTIVATE_SHIELD): the generators lose GO_FLAG_NOT_SELECTABLE; their positions for Vashj's triggers.
std::vector<std::array<float,3>> serpentShrineActivateShield(uint32_t instanceId) {
    std::vector<std::array<float,3>> at;
    const auto generators=serpentShrineGenerators(instanceId);
    smartObjectFlags(instanceId,2,kLocalGoFlagNotSelectable,generators);
    for(const auto& u:generators)at.push_back({u.g->x,u.g->y,u.g->z});
    LOG_INFO("[LOCAL_INSTANCE_PORT] serpentshrine shield instance=",instanceId," generators=",at.size());
    return at;
}
/// Remove Tainted Cores 39495 (onlyDead 0: every character of the instance) and the Paralyze's removal by death
/// (onlyDead 1): Player::DestroyItemCount(ITEM_TAINTED_CORE, -1).
void serpentShrineDestroyCores(uint32_t instanceId,uint8_t onlyDead) {
    if(!instanceId||!content)return;
    for(auto* p:instancePortPlayers()) {
        if(!p||p->mapId!=SerpentShrineInstance::kMap||p->instanceId!=instanceId)continue;
        if(onlyDead&&!(p->dead||p->ghost||!p->health))continue;
        if(const uint32_t n=totalItem(*p,SerpentShrineInstance::kTaintedCore)){removeItem(*p,SerpentShrineInstance::kTaintedCore,n);questStatus(*p,*content);}
    }
}
/// Throw Tainted Core 38134 (the item's use: CREATE_ITEM at TARGET_UNIT_TARGET_ALLY, 40 yd).
bool serpentShrineCoreThrown(LocalRealmPlayer& p,uint64_t target,const std::vector<LocalRealmPlayer*>& players,std::string& result) {
    using S=SerpentShrineInstance;
    if(!content||!totalItem(p,S::kTaintedCore)){result="Item is not in your inventory";return false;}
    if(p.dead||p.ghost||!p.health){result="You are dead";return false;}
    LocalRealmPlayer* to=nullptr;
    for(auto* q:players)if(q&&q->guid==target&&q!=&p)to=q;
    if(!to||to->dead||to->ghost||!to->health||to->mapId!=p.mapId||to->instanceId!=p.instanceId){result="Invalid target";return false;}
    if(distance2(p.x,p.y,p.z,to->x,to->y,to->z)>40.f*40.f){result="Out of range";return false;}
    if(!addItem(*to,*content,S::kTaintedCore,1)){result="The target's inventory is full";return false;}
    removeItem(p,S::kTaintedCore,1);questStatus(p,*content);questStatus(*to,*content);
    result="Throw Tainted Core";
    LOG_INFO("[LOCAL_INSTANCE_PORT] serpentshrine tainted core from=",p.guid," to=",to->guid);
    return true;
}
/// The bridge console's GossipHello rows: the three Coilfang Bridge parts activated (GameObject::UseDoorOrButton), once.
void serpentShrineConsoleUsed(uint32_t mapId,uint32_t instanceId) {
    using S=SerpentShrineInstance;
    if(mapId!=S::kMap||!instanceId)return;
    auto& st=serpentShrineStates[instanceId];
    if(st.consoleUsed)return;
    st.consoleUsed=true;
    for(const uint32_t e:{uint32_t(S::kBridge1),uint32_t(S::kBridge2),uint32_t(S::kBridge3)})instanceHandleGameObject(S::kMap,instanceId,e,true);
    LOG_INFO("[LOCAL_INSTANCE_PORT] serpentshrine bridge instance=",instanceId);
}
void serpentShrineUpdate(uint32_t elapsedMs) {
    for(auto& [instanceId,st]:serpentShrineStates) {
        if(!st.poolRespawnMs)continue;
        if(st.poolRespawnMs>elapsedMs){st.poolRespawnMs-=elapsedMs;continue;}
        st.poolRespawnMs=0;st.poolGone=false;
    }
}
// ---------------------------------------------------------------- Sunwell Plateau
// port-instance 580 instance_sunwell_plateau EasternKingdoms/SunwellPlateau/instance_sunwell_plateau.cpp
/// 4.1542 instance_sunwell_plateau's door data the generated door table leaves out: the fire barrier (188075), the
/// DOOR_TYPE_PASSAGE of DATA_FELMYST_DOORS - a boss no creature's death sets, only Felmyst's Kalecgos (24844, his Open
/// Brutallus Back Door's NOT_STARTED then DONE, local_boss_ports_swp3.inc). SetBossState(DATA_FELMYST_DOORS): DONE opens the
/// barrier, another state shuts it (InstanceScript::UpdateDoorState); a character entering finds it open once DONE
/// (OnGameObjectCreate's AddDoor). The other doors (Kalecgos's collisions and force field, M'uru's gates) are the generated
/// table's; Load (Felmyst summoned 3 s later when Brutallus is done and she is not) is Madrigosa's port; OnPlayerEnter's ice
/// barrier update is the object's own state.
struct SunwellInstance {
    enum : uint32_t { kMap=580, kBossFelmystDoors=3, kFireBarrier=188075 };
};
void sunwellBossState(uint32_t instanceId,uint32_t bossId,uint8_t state) {
    if(bossId!=SunwellInstance::kBossFelmystDoors)return;
    instanceHandleGameObject(SunwellInstance::kMap,instanceId,SunwellInstance::kFireBarrier,state==kLocalBossDone);
}
void sunwellPlayerEnter(uint32_t instanceId) {
    if(bossState(instanceId,SunwellInstance::kBossFelmystDoors)==kLocalBossDone)
        instanceHandleGameObject(SunwellInstance::kMap,instanceId,SunwellInstance::kFireBarrier,true);
}
/// 4.1546 Kil'jaeden's part of instance_sunwell_plateau (with boss_kiljaeden.cpp's controller and orb rules): the four Orbs of
/// the Blue Flight (DATA_ORB_OF_THE_BLUE_DRAGONFLIGHT_1..4: 187869, 188114, 188115, 188116). The controller's Reset
/// (DATA_KILJAEDEN NOT_STARTED, at its spawn and at every evade) gives them GO_FLAG_NOT_SELECTABLE (ResetOrbs) - here at that
/// boss state and for a character entering while the encounter is not started; Kil'jaeden's EmpowerOrb takes the flag off
/// the first locked orb (or every one). An orb's use: its SmartGameObjectAI rows (GO flags 16, the ring's trigger
/// despawned) and its goober spell Power of the Blue Flight (45833, spell_kiljaeden_power_of_the_blue_flight: Summon Blue
/// Drake 45836 - the Power of the Blue Flight 25653 for 2 minutes - and Vengeance of the Blue Flight 45839 on the user).
/// Deviations: 45833 is refused (a SpellScript) and carried here: the drake is summoned at the user for 2 minutes and the user
/// counts as holding Vengeance of the Blue Flight while it lives (Sinister Reflection and the Shield Orbs pass them over);
/// the possession itself is not carried (see the drake's port). The drake's Shield of the Blue (45848: an area of 12 yd for
/// 5 s, -96 % damage taken, Fire Bloom and the snares ended - spell_kiljaeden_shield_of_the_blue) is kept here as a zone
/// Kil'jaeden's port consults. Destroy All Drakes (46707, unsupported) kills the drakes. The orb's NOT_SELECTABLE is set
/// here too, so a spent orb stays spent where its GossipHello rows do not run.
struct SunwellKjInstance {
    enum : uint32_t { kBossKiljaeden=6, kOrb1=187869, kOrb2=188114, kOrb3=188115, kOrb4=188116, kBlueDrake=25653,
                      kDrakeMs=120000, kShieldMs=5000 };
    static constexpr float kShieldRadius=12.f;
};
struct SunwellBlueShield { float x,y,z; uint64_t endsMs; };
struct SunwellDrake { uint64_t rider,drake; };
std::map<uint32_t,std::vector<SunwellDrake>> sunwellDrakes;
std::map<uint32_t,std::vector<SunwellBlueShield>> sunwellBlueShields;
/// The orbs of an instance in DATA_ORB_OF_THE_BLUE_DRAGONFLIGHT_1..4 order.
std::vector<SmartUnit> sunwellOrbs(uint32_t instanceId) {
    using K=SunwellKjInstance;
    std::vector<SmartUnit> out;
    for(const uint32_t entry:{uint32_t(K::kOrb1),uint32_t(K::kOrb2),uint32_t(K::kOrb3),uint32_t(K::kOrb4)})
        for(const auto* o:content->instanceObjectsOnMap(SunwellInstance::kMap))
            if(o&&o->entry==entry&&instanceObjectInScope(*o,instanceId)){SmartUnit u;u.g=o;out.push_back(u);}
    return out;
}
/// npc_kiljaeden_controller::ResetOrbs.
void sunwellResetOrbs(uint32_t instanceId) {
    if(!instanceId)return;
    smartObjectFlags(instanceId,1,kLocalGoFlagNotSelectable,sunwellOrbs(instanceId));
}
/// boss_kiljaeden::EmpowerOrb(empowerAll).
void sunwellEmpowerOrb(uint32_t instanceId,bool all) {
    if(!instanceId)return;
    for(const auto& u:sunwellOrbs(instanceId)) {
        if(!(instanceObjectState(instanceId,*u.g).flags&kLocalGoFlagNotSelectable))continue;
        smartObjectFlags(instanceId,2,kLocalGoFlagNotSelectable,{u});
        LOG_INFO("[LOCAL_INSTANCE_PORT] sunwell orb empowered instance=",instanceId," orb=",u.g->entry);
        if(!all)break;
    }
}
void sunwellKiljaedenBossState(uint32_t instanceId,uint32_t bossId,uint8_t state) {
    if(bossId==SunwellKjInstance::kBossKiljaeden&&state==kLocalBossNotStarted)sunwellResetOrbs(instanceId);
}
void sunwellKiljaedenPlayerEnter(uint32_t instanceId) {
    if(bossState(instanceId,SunwellKjInstance::kBossKiljaeden)==kLocalBossNotStarted)sunwellResetOrbs(instanceId);
}
/// The living drakes of an instance (their holders); a dead or gone drake ends its rider's Vengeance.
std::vector<SunwellDrake>& sunwellLiveDrakes(uint32_t instanceId) {
    auto& v=sunwellDrakes[instanceId];
    std::erase_if(v,[&](const SunwellDrake& d){const auto* m=npc(d.drake);return !m||m->dead||m->npcUnsummoned||m->npcDespawned;});
    return v;
}
/// Vengeance of the Blue Flight on the character (the drake it summoned still lives).
bool sunwellVengeance(uint32_t instanceId,uint64_t player) {
    if(!instanceId)return false;
    const auto& v=sunwellLiveDrakes(instanceId);
    return std::any_of(v.begin(),v.end(),[&](const SunwellDrake& d){return d.rider==player;});
}
uint64_t sunwellDrakeRider(uint32_t instanceId,uint64_t drake) {
    for(const auto& d:sunwellLiveDrakes(instanceId))if(d.drake==drake)return d.rider;
    return 0;
}
/// An Orb of the Blue Flight used (GameObject::Use GOOBER): Power of the Blue Flight 45833 on the user.
void sunwellOrbUsed(LocalRealmPlayer& p,const LocalGameObject& orb,const std::vector<LocalRealmPlayer*>& players) {
    using K=SunwellKjInstance;
    if(p.mapId!=SunwellInstance::kMap||!p.instanceId||p.dead||!p.health)return;
    SmartUnit u;u.g=&orb;smartObjectFlags(p.instanceId,1,kLocalGoFlagNotSelectable,{u}); // the orb's row 0 (GO flags 16)
    if(sunwellVengeance(p.instanceId,p.guid))return;
    auto* drake=npcSummonAt(SunwellInstance::kMap,p.instanceId,0,K::kBlueDrake,p.x,p.y,p.z,p.orientation,kLocalSummonTimed,K::kDrakeMs,0,players); // 45836
    if(!drake)return;
    sunwellDrakes[p.instanceId].push_back({p.guid,drake->guid}); // 45839
    ensureCreatureAI(*drake,players);
    LOG_INFO("[LOCAL_INSTANCE_PORT] sunwell orb used instance=",p.instanceId," player=",p.guid," orb=",orb.entry);
}
/// Shield of the Blue (45848) of every living drake, at the drake.
void sunwellDrakesShield(uint32_t instanceId) {
    const uint64_t endsMs=uint64_t(now*1000.0)+SunwellKjInstance::kShieldMs;
    for(const auto& d:sunwellLiveDrakes(instanceId))if(const auto* m=npc(d.drake))sunwellBlueShields[instanceId].push_back({m->x,m->y,m->z,endsMs});
}
/// A point inside a standing Shield of the Blue.
bool sunwellShielded(uint32_t instanceId,float x,float y,float z) {
    const auto it=sunwellBlueShields.find(instanceId);
    if(it==sunwellBlueShields.end())return false;
    const uint64_t nowMs=uint64_t(now*1000.0);
    std::erase_if(it->second,[&](const SunwellBlueShield& s){return s.endsMs<=nowMs;});
    constexpr float r=SunwellKjInstance::kShieldRadius;
    return std::any_of(it->second.begin(),it->second.end(),[&](const SunwellBlueShield& s){return distance2(s.x,s.y,s.z,x,y,z)<=r*r;});
}
/// Destroy All Drakes (46707): the drakes die, their riders' Vengeance ends.
void sunwellDestroyDrakes(uint32_t instanceId,const std::vector<LocalRealmPlayer*>& players) {
    const auto list=sunwellLiveDrakes(instanceId);
    sunwellDrakes.erase(instanceId);
    for(const auto& d:list)if(auto* m=npc(d.drake);m&&!m->dead)npcKillSelf(*m,players);
}

// ---------------------------------------------------------------- 4.1544 Ulduar
// port-instance 603 instance_ulduar Northrend/Ulduar/Ulduar/instance_ulduar.cpp
/// 4.1544 instance_ulduar_InstanceMapScript's parts the part-1 ports need. The encounter states, the creature storage (the
/// Assembly's DATA_STEELBREAKER + i, DATA_XT002_HEART ...) and the DoorData rules (the Leviathan gate and lightning wall,
/// XT-002's door, the Assembly's entrance and the Archivum door) are the generated instance tables; this section adds:
///   * the Leviathan towers (_leviathanTowers, all intact at Initialize): ProcessEvent of a tower's destruction event
///     (21030 life, 21031 storm, 21032 frost, 21033 flames) sets it destroyed, and SetData(DATA_BRANN_EASY_MODE) - Brann's
///     choice - destroys all four (ulduarProcessEvent); GetData(event) is ulduarTowerIntact, read by Flame Leviathan's
///     port at the pull (hard mode: each intact tower one more tower event and loot mode bit);
///   * the salvaged vehicles (SpawnLeviathanEncounterVehicles): VEHICLE_POS_START at the Expedition Base Camp when a
///     character enters while Flame Leviathan is neither SPECIAL nor laid out yet (OnPlayerEnter), VEHICLE_POS_LEVIATHAN
///     at the Formation Grounds from the boss's reset while SPECIAL, VEHICLE_POS_NONE at his death: the old set despawns,
///     two Salvaged Siege Engines (33060), Choppers (33062) and Demolishers (33109) at the mode's positions;
///   * GameObject::SetGoState for the Leviathan gate (GO_STATE_ACTIVE_ALTERNATIVE) and walls (ulduarGoState).
/// Deviations: the towers' destruction events come from the destructible tower objects (GAMEOBJECT_TYPE_DESTRUCTIBLE_
/// BUILDING), which the local runtime damages only inside its battlegrounds - only Brann's easy mode clears them here; the
/// visual tower objects are not switched. The 25-man vehicle count (five each), the vehicles' spell-click lock until the
/// Kirin Tor lower the barrier (PERSISTENT_DATA_LEVIATHAN_VEHICLES_USABLE) and the 40 s replacement of a wrecked camp
/// vehicle are not carried; the tower and vehicle state is the running session's (not saved with the instance). The rest
/// of instance_ulduar (the other wings, Algalon's timer, the trams, the keepers, the Leviathan outro) is not ported here.
struct UlduarInstance {
    enum : uint32_t { kMap=603, kEventTowerOfLife=21030, kEventTowerOfStorm=21031, kEventTowerOfFrost=21032,
                      kEventTowerOfFlames=21033, kDataBrannEasyMode=802, kLeviathanDoors=194630, kLightningWall1=194905,
                      kLightningWall2=194416, kSiegeEngine=33060, kChopper=33062, kDemolisher=33109 };
    enum : uint8_t { kVehiclePosStart=0, kVehiclePosLeviathan=1, kVehiclePosNone=2 };
};
struct UlduarState { bool towers[4]={true,true,true,true}; uint8_t vehicleMode=UlduarInstance::kVehiclePosNone; std::vector<uint64_t> vehicles; };
std::map<uint32_t,UlduarState> ulduarStates;
static constexpr float kUlduarVehiclePositions[30][4]={
    {-814.592f,-64.5436f,429.927f,5.96903f},{-784.746f,-33.7638f,429.926f,5.09636f},{-813.698f,-86.8924f,430.158f,6.0912f},
    {-720.126f,-14.5091f,429.926f,4.85201f},{-756.948f,-27.9419f,429.927f,5.07891f},{-718.451f,-112.609f,430.231f,0.1745329f},
    {-717.833f,-106.567f,430.024f,0.122173f},{-718.451f,-118.248f,430.2697f,0.052359f},{-718.307f,-124.421f,430.1585f,0.174532f},
    {-718.000f,-130.715f,429.9037f,0.134259f},{-766.702f,-225.033f,430.503f,1.71042f},{-729.545f,-186.269f,430.128f,2.93406f},
    {-793.69f,-240.574f,430.981f,1.64061f},{-719.747f,-165.845f,430.135f,1.95477f},{-746.234f,-211.748f,431.754f,1.83259f},
    {119.8f,38.37f,409.803f,0.f},{119.8f,28.37f,410.803f,0.f},{119.8f,18.37f,409.803f,0.f},{119.8f,8.37f,409.803f,0.f},
    {119.8f,-2.37f,409.803f,0.f},{119.8f,-17.37f,409.803f,0.f},{119.8f,-27.37f,409.803f,0.f},{119.8f,-37.37f,409.803f,0.f},
    {119.8f,-47.37f,409.803f,0.f},{119.8f,-57.37f,409.803f,0.f},{119.8f,-72.37f,409.803f,0.f},{119.8f,-82.37f,409.803f,0.f},
    {119.8f,-92.37f,409.803f,0.f},{119.8f,-102.37f,409.803f,0.f},{119.8f,-112.37f,409.803f,0.f}};
bool ulduarTowerIntact(uint32_t instanceId,uint32_t eventId) {
    if(!instanceId||eventId<UlduarInstance::kEventTowerOfLife||eventId>UlduarInstance::kEventTowerOfFlames)return false;
    return ulduarStates[instanceId].towers[eventId-UlduarInstance::kEventTowerOfLife];
}
/// InstanceScript::ProcessEvent: a tower's destruction event, SetData(event, 0).
void ulduarProcessEvent(uint32_t instanceId,uint32_t eventId) {
    if(!instanceId||eventId<UlduarInstance::kEventTowerOfLife||eventId>UlduarInstance::kEventTowerOfFlames)return;
    ulduarStates[instanceId].towers[eventId-UlduarInstance::kEventTowerOfLife]=false;
    LOG_INFO("[LOCAL_INSTANCE_PORT] ulduar tower destroyed instance=",instanceId," event=",eventId);
}
void ulduarSetData(uint32_t instanceId,uint32_t type,uint32_t) {
    if(type!=UlduarInstance::kDataBrannEasyMode)return;
    for(const uint32_t e:{uint32_t(UlduarInstance::kEventTowerOfStorm),uint32_t(UlduarInstance::kEventTowerOfFrost),
                          uint32_t(UlduarInstance::kEventTowerOfFlames),uint32_t(UlduarInstance::kEventTowerOfLife)})ulduarProcessEvent(instanceId,e);
}
/// GameObject::SetGoState on an instance object of the map (GetGameObject(DATA_...)).
void ulduarGoState(uint32_t instanceId,uint32_t entry,uint32_t state) {
    if(!instanceId||!content)return;
    for(const auto* o:content->instanceObjectsOnMap(UlduarInstance::kMap))
        if(o->entry==entry){SmartUnit u;u.g=o;smartSetGoState(state,{u},instanceId);}
}
/// SpawnLeviathanEncounterVehicles(mode) / SummonLeviathanVehicle (10-man: two of each).
void ulduarSpawnVehicles(uint32_t instanceId,uint8_t mode) {
    if(!instanceId)return;
    auto& st=ulduarStates[instanceId];
    const auto retired=std::move(st.vehicles);st.vehicles.clear();
    st.vehicleMode=mode;
    const auto& players=instancePortPlayers();
    for(const uint64_t id:retired)if(auto* v=npc(id);v&&v->npcSummonType&&!v->npcUnsummoned)npcUnsummon(*v,players);
    if(mode>=UlduarInstance::kVehiclePosNone)return;
    const auto place=[&](uint32_t entry,uint32_t index) {
        const auto& p=kUlduarVehiclePositions[index];
        if(auto* v=npcSummonAt(UlduarInstance::kMap,instanceId,0,entry,p[0],p[1],p[2],p[3],kLocalSummonManual,0,0,players))st.vehicles.push_back(v->guid);
    };
    for(uint32_t i=0;i<2;++i) {
        place(UlduarInstance::kSiegeEngine,15*mode+i);
        place(UlduarInstance::kChopper,15*mode+i+5);
        place(UlduarInstance::kDemolisher,15*mode+i+10);
    }
    LOG_INFO("[LOCAL_INSTANCE_PORT] ulduar vehicles instance=",instanceId," mode=",unsigned(mode)," count=",st.vehicles.size());
}
/// OnPlayerEnter: the camp's vehicles while Flame Leviathan is neither SPECIAL nor laid out (his outro is not ported).
void ulduarPlayerEnter(uint32_t instanceId) {
    const auto state=bossState(instanceId,0);
    if(state==kLocalBossDone)return;
    if(state!=kLocalBossSpecial&&ulduarStates[instanceId].vehicleMode==UlduarInstance::kVehiclePosNone)
        ulduarSpawnVehicles(instanceId,UlduarInstance::kVehiclePosStart);
}
