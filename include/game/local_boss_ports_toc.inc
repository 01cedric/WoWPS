// boss ports: Trial of the Crusader (map 649) - instance_trial_of_the_crusader's flow, the Northrend Beasts (boss_gormok,
// npc_snobold_vassal, boss_acidmaw, boss_dreadscale, boss_icehowl), Lord Jaraxxus (boss_jaraxxus, npc_fel_infernal,
// npc_mistress_of_pain), the Faction Champions (the sixteen npc_toc_* class AIs), the Twin Val'kyr (boss_fjola, boss_eydis,
// npc_essence_of_twin, npc_concentrated_ball) and Anub'arak (boss_anubarak_trial, npc_swarm_scarab, npc_frost_sphere,
// npc_nerubian_burrower, npc_anubarak_spike), from Northrend/CrusadersColiseum/TrialOfTheCrusader at AC 4e80596.
//
// The instance script. instance_trial_of_the_crusader keeps no BossAI encounter states (no SetBossNumber, no DoorData): it is
// an event director - Barrett Ramsey's gossip (npc_announcer_toc10) calls SetData(TYPE_ANNOUNCER_GOSSIP_SELECT), and the
// instance's EventMap plays each stage's scene (Tirion, Varian, Garrosh, Wilfred Fizzlebang and the Lich King speaking),
// summons the stage's bosses, opens and closes the gates, and takes the bosses' SetData(TYPE_*) back. Locally that director
// is Barrett's port (PortBarrettRamsey below): the instance's fields, its SetData, its Update events and its InstanceCleanup
// are the port's, the bosses reach it with setDataOn(Barrett, TYPE_*, data). Deviations of the director:
//  * P16 InstanceScript save data (WriteSaveDataMore): InstanceProgress is kept with the instance at each SaveToDB (TYPE_FAILED,
//    the Northrend Beasts, Jaraxxus, the Faction Champions, the Twin Val'kyr and Anub'arak done) under persistent key 1000
//    (patch_instance_scripts.py PORTED_STATE) and read back when Barrett's port starts (ReadSaveDataMore), which then plays the
//    stage the progress names - its gossip page, and at INSTANCE_PROGRESS_ANUB_ARAK SpawnAnubArak (OnPlayerEnter). The
//    heroic fields WriteSaveDataMore adds (AttemptsLeft, bDedicatedInsanity, bNooneDied) belong to the heroic mode the realm does
//    not run. The heroic attempt counter, the Tribute Chests and the realm-first and
//    Dedicated Insanity achievement bookkeeping are not kept (the local raid is the 10-man normal mode throughout, RAID_MODE
//    and IsHeroic taken as 10-man normal), so A Tribute to Skill / Mad Skill / Insanity / Immortality / Dedicated Insanity
//    (heroic only) are not followed. 4.1899 its Upper Back Pain and Three Sixty Pain Spike checks are kept by Icehowl's and
//    Jaraxxus' ports (setInstanceCriteria).
//  * GetTeamIdInInstance: the team of the first living character of the instance (the reference's first player's team).
//  * The scenes' emotes (EMOTE_STATE_SPELL_PRECAST, the Lich King's laugh, kneel and talk state), the display changes (the
//    invisible world triggers' 11686, the Lich King's), SetObjectScale and the gates' animation timing are not shown; the gates
//    are set through GameObject::SetGoState on the nearest object of each entry (HandleGameObject).
//  * The Argent Coliseum Floor (195527) is a destructible building the local realm does not break: when the Lich King's
//    68193 shatters it (EVENT_SCENE_409) every character of the instance is set down in Anub'arak's chamber next to
//    Anub'arak's position (zaAqTeleportPlayer), in place of the fall.
//  * The corpses moved aside (UpdatePosition / DestroyForVisiblePlayers so the loot stays reachable) are moved with
//    nearTeleport-style position writes.
//
// Spells the generator refuses are carried by the ports where the encounter needs them, each named where it is: the damage of
// a refused spell is dealt as that spell's damage (Impl::npcAuraDamage, its school mask and its Spell.dbc base points and die
// sides, osony::carriedDamage), at the targets its implicit targets pick, with no aura, knockback or visual of its own.

struct toc { // a struct: these helpers are members of LocalGameplay::Impl
static constexpr uint32_t kBarrett=34816,kTirion=34996,kGarrosh=34995,kVarian=34990,kFizzlebang=35458,kLichKing=35877,
    kArgentMage=36097,kGormok=34796,kDreadscale=34799,kAcidmaw=35144,kIcehowl=34797,kJaraxxus=34780,kPurpleGround=35651,
    kWorldTrigger=18721,kLightbane=34497,kDarkbane=34496,kAnubarak=34564,kSnobold=34800,kFelInfernal=34815,
    kMistress=34826,kNetherPortal=34825,kInfernalVolcano=34813,kLegionFlame=34784,kSlimePool=35176,kDarkEssence=34567,
    kLightEssence=34568,kConcentratedDark=34628,kConcentratedLight=34630,kScarab=34605,kFrostSphere=34606,kBurrower=34607,
    kSpike=34660,kBurrow=34862,kPetWarlock=35465,kPetHunter=35610;
static constexpr uint32_t kGoMainGate=195647,kGoWebDoor=195485,kGoEastPortcullis=195648,kGoChampionsCache=195631,
    kGoPortalToDalaran=195682;
// DataTypes (trial_of_the_crusader.h).
static constexpr uint32_t kTypeFailed=3,kTypeGormok=4,kTypeJormungar=5,kTypeDreadscale=6,kTypeAcidmaw=7,kTypeIcehowl=8,
    kTypeJaraxxus=9,kTypeFactionChampions=10,kTypeFactionChampionsPlayerDied=11,kTypeValkyr=12,kTypeAnubarak=13,
    kTypeFactionChampionsStart=14,kTypeNorthrendBeastsAll=15;
// EncounterState.
static constexpr uint32_t kNotStarted=0,kInProgress=1,kDone=3;
// Progress.
static constexpr uint32_t kSaveKey=1000; // P16 WriteSaveDataMore's InstanceProgress, a persistent key
static constexpr uint32_t kProgressInitial=0,kProgressIntroDone=1,kProgressBeastsDead=2,kProgressJaraxxusIntroDone=3,
    kProgressJaraxxusDead=4,kProgressChampionsDead=6,kProgressValkyrDead=8,kProgressAnubArak=9,kProgressDone=10;
struct Pos { float x,y,z,o; };
// Locs[] (trial_of_the_crusader.h).
static constexpr Pos kLocBehindGate{563.8f,216.1f,395.1f,3.f*float(M_PI)/2.f},kLocGateFront{563.93f,178.37f,394.49f,3.f*float(M_PI)/2.f},
    kLocDreadscale{575.74f,171.5f,394.75f,3.f*float(M_PI)/2.f},kLocAcidmaw{549.93f,171.5f,394.75f,3.f*float(M_PI)/2.f},
    kLocCenter{563.672974f,139.571f,393.837006f,3.f*float(M_PI)/2.f},kLocValkyrRight{577.347839f,210.0f,395.14f,3.f*float(M_PI)/2.f},
    kLocValkyrLeft{550.955933f,210.0f,395.14f,3.f*float(M_PI)/2.f},kLocValkyrDestRight{573.5f,180.5f,395.14f,0.f},
    kLocValkyrDestLeft{553.5f,180.5f,395.14f,0.f},kLocValkyrDest2Right{585.5f,170.0f,395.14f,0.f},
    kLocValkyrDest2Left{545.5f,170.0f,395.14f,0.f},kLocArthasPortal{563.833008f,179.244995f,394.5f,3.f*float(M_PI)/2.f},
    kLocArthas{563.547f,141.613f,393.908f,0.f},kLocDarkEss1{586.060242f,117.514809f,394.314026f,0.f},
    kLocDarkEss2{541.602112f,161.879837f,394.587952f,0.f},kLocLightEss1{541.021118f,117.262932f,395.314819f,0.f},
    kLocLightEss2{586.200562f,162.145523f,394.626129f,0.f},kLocAnub{785.90f,133.42f,142.612f,float(M_PI)},
    kLocTirionFinal{665.04f,139.25f,142.2f,0.f},kLocMage{664.75f,135.0f,142.2f,0.f};
// FactionChampionLoc[] (trial_of_the_crusader.h).
static constexpr Pos kChampionLoc[20]={
    {514.231f,105.569f,418.234f,0},{508.334f,115.377f,418.234f,0},{506.454f,126.291f,418.234f,0},{506.243f,106.596f,421.592f,0},
    {499.885f,117.717f,421.557f,0},{613.127f,100.443f,419.74f,0},{621.126f,128.042f,418.231f,0},{618.829f,113.606f,418.232f,0},
    {625.845f,112.914f,421.575f,0},{615.566f,109.653f,418.234f,0},{535.469f,113.012f,394.55f,0},{526.417f,137.465f,394.55f,0},
    {528.108f,111.057f,394.55f,0},{519.92f,134.285f,394.55f,0},{533.648f,119.148f,394.55f,0},{531.399f,125.63f,394.55f,0},
    {528.958f,131.47f,394.55f,0},{526.309f,116.667f,394.55f,0},{524.238f,122.411f,394.55f,0},{521.901f,128.488f,394.55f,0}};
/// The instance's director (Barrett Ramsey): InstanceScript::SetData through his port.
static LocalRealmNpc* director(LocalCreatureAI& ai) {
    for(auto* m:ai.creaturesWithEntry(kBarrett))if(!m->dead)return m;
    return nullptr;
}
static void setData(LocalCreatureAI& ai,uint32_t type,uint32_t data) {
    if(auto* d=director(ai))ai.setDataOn(*d,type,data);
}
/// InstanceScript::GetCreature(guid of the entry): the living creature of the entry in the instance.
static LocalRealmNpc* creature(LocalCreatureAI& ai,uint32_t entry) {
    for(auto* m:ai.creaturesWithEntry(entry))if(!m->dead)return m;
    return nullptr;
}
static bool alive(const LocalRealmNpc* m){return m&&!m->dead&&!m->npcUnsummoned&&!m->npcDespawned;}
/// Map::GetPlayers: the living characters of the instance.
static std::vector<LocalRealmPlayer*> players(LocalCreatureAI& ai) {return osony::instancePlayers(ai);}
/// GetTeamIdInInstance: true when the instance's team is the Alliance.
static bool alliance(LocalCreatureAI& ai) {
    for(auto* p:ai.players())if(p&&p->mapId==ai.me().mapId&&p->instanceId==ai.me().instanceId)return localPlayerAlliance(*p);
    return true;
}
/// InstanceScript::HandleGameObject(guid, open) on the nearest object of the entry.
static void gate(LocalCreatureAI& ai,uint32_t entry,bool open) {uld3::goState(ai,entry,open?0u:1u);}
/// The point at `dist` from a position at `angle`.
static void around(const Pos& c,float angle,float dist,float& x,float& y){x=c.x+std::cos(angle)*dist;y=c.y+std::sin(angle)*dist;}
/// Creature::SelectNearestTarget(range): the nearest living character.
static LocalRealmPlayer* nearestPlayer(LocalCreatureAI& ai,const LocalRealmNpc& from,float range) {
    LocalRealmPlayer* best=nullptr;float bestD=range*range;
    for(auto* p:players(ai)){const float d=distance2(p->x,p->y,p->z,from.x,from.y,from.z);if(d<=bestD){best=p;bestD=d;}}
    return best;
}
/// The engage the instance's *_ATTACK events give: aggressive, attackable, the nearest target within 200 yd and the zone.
static void unleash(LocalCreatureAI& ai,LocalRealmNpc& m) {
    m.npcReactState=2;ai.g.npcSetUnitFlags(m,kLocalUnitFlagNonAttackable|kLocalUnitFlagImmuneToPc,false);m.npcWalking=false;
    if(auto* t=nearestPlayer(ai,m,200.f)){ai.attackStart(m,t->guid);ai.doZoneInCombat(&m);}
}
/// A summoned boss waits passive and not attackable until its *_ATTACK event (REACT_PASSIVE, UNIT_FLAG_NON_ATTACKABLE).
static void hold(LocalCreatureAI& ai,LocalRealmNpc& m) {m.npcReactState=0;ai.g.npcSetUnitFlags(m,kLocalUnitFlagNonAttackable,true);m.npcWalking=true;}
};

// ================================================================ the instance director

// port 34816 npc_announcer_toc10 Northrend/CrusadersColiseum/TrialOfTheCrusader/trial_of_the_crusader.cpp
// Barrett Ramsey (npc_announcer_toc10) and instance_trial_of_the_crusader's director. OnGossipHello: the page by
// progress (724001 "tested", 724002 next stage, 724003 the crusaders; none at DONE) with "We are ready!"; OnGossipSelect:
// SetData(TYPE_ANNOUNCER_GOSSIP_SELECT) and the gossip flag removed. The instance's SetData (the beasts' mask and the
// Jormungar counter, Jaraxxus, the champions' counter with Tirion's kill credit 68184 and the Champions' Cache, the Val'kyr
// counter, Anub'arak), its Update scenes 001-502 with their timings, and InstanceCleanup (on TYPE_FAILED and when no living
// character is left, EVENT_CHECK_PLAYERS every 5 s) are this port's. The bosses' summoner is Barrett (the reference has
// Tirion, Fizzlebang or the map summon them), so SummonedCreatureDies reaches the director as well as SetData.
// Deviations (see the file head): no saved progress, 10-man normal, emotes and display changes not shown, the floor not broken
// (the characters are set down in Anub'arak's chamber). SPELL_WILFRED_PORTAL 68424 is cast by the portal trigger, 51807 by
// the Lich King's portal trigger. The Lich King's floor spell 68193 is cast; it only shows.
struct PortBarrettRamsey : LocalBossAI {
    enum : uint32_t { kMenuTested=724001,kMenuNextStage=724002,kMenuCrusaders=724003,kNpcFlagGossip=1,
                      kSpellChampionsCredit=68184,kSpellWilfredPortal=68424,kSpellFelLightningKill=67888,kSpellLkPortal=51807,
                      kSpellLkFloor=68193,kSpellChains=67924,kSpellEnrage=26662,kSpellSubmerge=53421,kSpellEmerge=66947 };
    // Tirion's, Varian's, Garrosh's, Fizzlebang's, Jaraxxus's and the Lich King's text groups (eTexts).
    enum : uint8_t { kSay0_01=0,kSay0_02=1,kSay0_04=2,kSay0_05=3,kSay0_06=4,kSay1_01=6,kSay1_07=7,kSay1_08=8,kSay1_11=9,
                     kSay2_01=10,kSay2_03=11,kSay2_06=12,kSay3_01=13,kSay3_02=14,kSay4_01=15,kSay4_03=16,kSay4_06=17,
                     kVarian0_03=0,kVarian1_10=1,kVarian2_02=2,kVarian2_04=3,kVarian2_05=4,kVarian3_03=5,kVarianKillHorde=6,
                     kGarrosh0_03=0,kGarrosh1_09=1,kGarrosh2_02=2,kGarrosh2_04=3,kGarrosh2_05=4,kGarrosh3_03=5,kGarroshKillAlly=6,
                     kFizzle1_02=0,kFizzle1_03=1,kFizzle1_04=2,kFizzle1_06=3,kJaraxxus1_05=0,kJaraxxus1_06_1=9,
                     kLk4_02=0,kLk4_05=1,kLk4_04=2 };
    enum : uint32_t { evCheckPlayers=1,evOpenGate,evCloseGate,evScene001,evScene002,evScene003,evScene004,evSummonGormok,
                      evGormokAttack,evScene005,evScene005_2,evSummonJormungar,evJormungarAttack,evScene006,evSummonIcehowl,
                      evIcehowlAttack,evSceneBeastsDone,evBeastsEnrage,evScene101,evScene102,evScene103,evScene104,
                      evSummonJaraxxus,evScene105,evScene106,evScene107,evScene108,evScene109,evJaraxxusAttack,evScene110,
                      evScene111,evScene112,evScene113,evScene201,evScene202,evScene203,evScene204,evScene205,evSummonChampions,
                      evChampionsAttack,evSceneChampionsDead,evScene301,evScene302,evScene303,evScene304,evValkyriesAttack,
                      evSceneValkyrDead,evScene401,evScene402,evScene403,evScene404,evScene405,evScene406,evScene407,evScene408,
                      evScene409,evScene410,evScene501 };
    uint32_t progress=toc::kProgressInitial,encounter=toc::kNotStarted,counter=0;
    uint8_t beastsMask=0;
    bool cleaned=false,initialized=false;
    std::vector<uint64_t> championGuids;
    uint64_t gormok=0,dreadscale=0,acidmaw=0,icehowl=0,jaraxxus=0,fizzlebang=0,purpleGround=0,portal=0,lightbane=0,darkbane=0,
             lichKing=0,anubarak=0,lkPortalTrigger=0;
    using LocalBossAI::LocalBossAI;
    LocalRealmNpc* npcOf(uint64_t id){auto* m=id?g.npc(id):nullptr;return toc::alive(m)?m:nullptr;}
    LocalRealmNpc* tirion(){return toc::creature(*this,toc::kTirion);}
    void say(uint32_t entry_,uint8_t group){if(auto* m=toc::creature(*this,entry_))talkBy(*m,group);}
    void gossip(bool on){setNpcFlags(on?(g.npcEffectiveFlags(me())|kNpcFlagGossip):(g.npcEffectiveFlags(me())&~kNpcFlagGossip));}
    void reset() override {
        if(initialized)return;
        initialized=true;
        // Initialize / OnGameObjectCreate: the main gate and the north and south portcullis closed, the web door and the
        // east portcullis (the entry gate) open; the first gossip page; EVENT_CHECK_PLAYERS.
        events.reset();events.schedule(evCheckPlayers,5000);
        toc::gate(*this,toc::kGoMainGate,false);toc::gate(*this,toc::kGoWebDoor,true);toc::gate(*this,toc::kGoEastPortcullis,true);
        gossip(true);
        // P16 ReadSaveDataMore: the saved InstanceProgress; Barrett hidden and Anub'arak back at ANUB_ARAK (SpawnAnubArak, OnPlayerEnter),
        // no page left at DONE (the gossip's DONE case).
        progress=g.instanceDataValue(me().instanceId,me().mapId,toc::kSaveKey);
        if(progress==toc::kProgressDone){setVisible(false);gossip(false);}
        spawnAnubArak();
    }
    /// P16 SaveToDB -> WriteSaveDataMore: InstanceProgress (the normal mode's one value).
    void saveToDB(){g.instanceStorePersistentData(me().mapId,me().instanceId,toc::kSaveKey,progress);}
    bool gossipHello(uint64_t player) override {
        auto* p=playerUnit(player);if(!p)return true;
        if(!(g.npcEffectiveFlags(me())&kNpcFlagGossip))return true;
        uint32_t text=0;
        switch(progress) {
            case toc::kProgressInitial:text=kMenuTested;break;
            case toc::kProgressIntroDone:case toc::kProgressBeastsDead:case toc::kProgressChampionsDead:case toc::kProgressValkyrDead:
                text=kMenuNextStage;break;
            case toc::kProgressJaraxxusDead:text=kMenuCrusaders;break;
            case toc::kProgressDone:gossip(false);return true;
            default:return true;
        }
        p->gossip.npcGuid=guid;p->gossip.menuId=0;p->gossip.options.clear();p->gossip.offeredQuestId=0;p->gossip.questMenu=false;
        LocalGossipShownOption shown;shown.id=1337;shown.icon=0;shown.type=1;shown.text="We are ready!";p->gossip.options.push_back(std::move(shown));
        p->gossip.textId=text;g.gossipTouch(*p);
        return true;
    }
    void gossipSelect(uint64_t player,uint32_t,uint32_t option) override {
        auto* p=playerUnit(player);if(!p)return;
        if(!(g.npcEffectiveFlags(me())&kNpcFlagGossip)){g.gossipClose(*p);return;}
        if(option==1337){announcerSelect();gossip(false);}
        g.gossipClose(*p);
    }
    /// SetData(TYPE_ANNOUNCER_GOSSIP_SELECT).
    void announcerSelect() {
        switch(progress) {
            case toc::kProgressInitial:events.reschedule(evScene001,0);break;
            case toc::kProgressIntroDone:events.reschedule(evScene004,0);break;
            case toc::kProgressBeastsDead:events.reschedule(evScene101,0);break;
            case toc::kProgressJaraxxusDead:events.reschedule(evScene201,0);break;
            case toc::kProgressChampionsDead:events.reschedule(evScene301,0);break;
            case toc::kProgressValkyrDead:events.reschedule(evScene401,0);break;
            default:break;
        }
    }
    /// The 25 s world trigger made hostile and put in combat with the zone (keeps the encounter in combat between beasts).
    void beastsTrigger() {
        if(auto* t=summon(toc::kWorldTrigger,toc::kLocCenter.x,toc::kLocCenter.y,toc::kLocCenter.z,toc::kLocCenter.o,kLocalSummonTimed,25000)) {
            setUnitFlagOf(*t,kLocalUnitFlagNotSelectable,true);t->npcFactionOverride=14;t->npcHidden=true;
        }
    }
    void setUnitFlagOf(LocalRealmNpc& m,uint32_t flag,bool on){g.npcSetUnitFlags(m,flag,on);}
    void setData(uint32_t type,uint32_t data) override {
        switch(type) {
            case toc::kTypeFailed:instanceCleanup(true);saveToDB();break;
            case toc::kTypeGormok:
                if(data!=toc::kDone)break;
                beastsTrigger();encounter=toc::kInProgress;beastsMask|=1;
                if((beastsMask&7)==7)setData(toc::kTypeNorthrendBeastsAll,toc::kDone);
                else if(!(beastsMask&16))events.reschedule(evScene005,2500);
                break;
            case toc::kTypeJormungar:
                if(data!=toc::kDone)break;
                if(++counter==2) {
                    beastsTrigger();
                    for(const uint64_t id:{acidmaw,dreadscale})if(auto* c=npcOf(id)){c->npcDespawnPending=true;c->npcDespawnDelayMs=10000;}
                    encounter=toc::kInProgress;beastsMask|=2;
                    if((beastsMask&7)==7)setData(toc::kTypeNorthrendBeastsAll,toc::kDone);
                    else if(!(beastsMask&32)){counter=0;events.reschedule(evScene006,2500);}
                }
                break;
            case toc::kTypeIcehowl:
                if(data!=toc::kDone)break;
                beastsMask|=4;
                if((beastsMask&7)==7)setData(toc::kTypeNorthrendBeastsAll,toc::kDone);
                break;
            case toc::kTypeNorthrendBeastsAll:
                if(data!=toc::kDone)break;
                beastsMask=0;encounter=toc::kNotStarted;progress=toc::kProgressBeastsDead;saveToDB();
                toc::gate(*this,toc::kGoEastPortcullis,true);events.cancel(evBeastsEnrage);events.reschedule(evSceneBeastsDone,2500);
                break;
            case toc::kTypeJaraxxus:
                encounter=data==toc::kInProgress?toc::kInProgress:toc::kNotStarted;
                if(data==toc::kInProgress)toc::gate(*this,toc::kGoEastPortcullis,false);
                else if(data==toc::kDone) {
                    toc::gate(*this,toc::kGoEastPortcullis,true);progress=toc::kProgressJaraxxusDead;saveToDB();events.reschedule(evScene110,2500);
                }
                break;
            case toc::kTypeFactionChampions:
                if(data!=toc::kDone)break;
                if(++counter>=championGuids.size()) {
                    if(auto* t=tirion())castSpellBy(*t,t->guid,kSpellChampionsCredit,true);
                    counter=0;encounter=toc::kNotStarted;progress=toc::kProgressChampionsDead;saveToDB();events.reschedule(evSceneChampionsDead,2500);
                    for(const uint64_t id:championGuids)if(auto* c=g.npc(id);c&&!c->npcUnsummoned){c->npcDespawnPending=true;c->npcDespawnDelayMs=15000;}
                    championGuids.clear();
                    // The Champions' Cache (10-man normal, GO_CRUSADERS_CACHE_10) at the centre, summoned by Tirion.
                    if(auto* t=tirion())g.summonObject(*t,toc::kGoChampionsCache,toc::kLocCenter.x,toc::kLocCenter.y,toc::kLocCenter.z,toc::kLocCenter.o,630000000u,true,0,0,players());
                    toc::gate(*this,toc::kGoEastPortcullis,true);
                }
                break;
            case toc::kTypeFactionChampionsStart:
                encounter=toc::kInProgress;
                for(const uint64_t id:championGuids)if(auto* c=npcOf(id);c&&!creatureEngaged(*c))
                    if(auto* t=toc::nearestPlayer(*this,*c,200.f))attackStart(*c,t->guid);
                break;
            case toc::kTypeFactionChampionsPlayerDied:
                if(!urand(0,2)){if(toc::alliance(*this))say(toc::kGarrosh,kGarroshKillAlly);else say(toc::kVarian,kVarianKillHorde);}
                break;
            case toc::kTypeValkyr:
                if(data==toc::kDone&&++counter>=2) {
                    counter=0;encounter=toc::kNotStarted;progress=toc::kProgressValkyrDead;saveToDB();
                    events.reschedule(evSceneValkyrDead,2500);toc::gate(*this,toc::kGoEastPortcullis,true);
                }
                break;
            case toc::kTypeAnubarak:
                if(data==toc::kInProgress){encounter=toc::kInProgress;toc::gate(*this,toc::kGoWebDoor,false);}
                else if(data==toc::kDone) {
                    counter=0;encounter=toc::kNotStarted;progress=toc::kProgressDone;saveToDB();
                    toc::gate(*this,toc::kGoEastPortcullis,true);toc::gate(*this,toc::kGoWebDoor,true);
                    if(auto* t=tirion()){t->x=toc::kLocTirionFinal.x;t->y=toc::kLocTirionFinal.y;t->z=toc::kLocTirionFinal.z;t->orientation=toc::kLocTirionFinal.o;g.npcStopMoving(*t);events.reschedule(evScene501,20000);}
                }
                break;
            default:break;
        }
    }
    void justSummoned(LocalRealmNpc& s) override {
        summons.push_back(s.guid);
        switch(s.entry) {
            case toc::kGormok:gormok=s.guid;break;
            case toc::kDreadscale:dreadscale=s.guid;break;
            case toc::kAcidmaw:acidmaw=s.guid;break;
            case toc::kIcehowl:icehowl=s.guid;break;
            case toc::kJaraxxus:jaraxxus=s.guid;break;
            case toc::kFizzlebang:fizzlebang=s.guid;break;
            case toc::kLightbane:lightbane=s.guid;break;
            case toc::kDarkbane:darkbane=s.guid;break;
            case toc::kLichKing:lichKing=s.guid;break;
            case toc::kAnubarak:anubarak=s.guid;break;
            default:break;
        }
    }
    void summonedCreatureDespawn(LocalRealmNpc& s) override {std::erase(summons,s.guid);}
    void summonedCreatureDies(LocalRealmNpc&,uint64_t) override {}
    LocalRealmNpc* summonBoss(uint32_t e,const toc::Pos& p,uint8_t type,uint32_t ms) {
        auto* s=summon(e,p.x,p.y,p.z,p.o,type,ms);
        if(s)toc::hold(*this,*s);
        return s;
    }
    void despawn(uint64_t& id){if(auto* m=npcOf(id))despawnOrUnsummon(*m);id=0;}
    /// SpawnAnubArak (progress ANUB_ARAK): Barrett hidden, Anub'arak summoned once, the corpses moved down.
    void spawnAnubArak() {
        if(progress!=toc::kProgressAnubArak)return;
        setVisible(false);
        if(!npcOf(anubarak))summon(toc::kAnubarak,toc::kLocAnub.x,toc::kLocAnub.y,toc::kLocAnub.z,toc::kLocAnub.o,kLocalSummonCorpseTimed,630000000u);
        const struct { uint64_t id; toc::Pos p; } moves[]={{icehowl,{626.57f,162.8f,140.25f,4.44f}},{jaraxxus,{603.92f,102.61f,141.85f,1.4f}},
            {lightbane,{634.58f,147.16f,140.5f,3.02f}},{darkbane,{630.88f,131.39f,140.8f,3.02f}}};
        for(const auto& mv:moves)if(auto* c=g.npc(mv.id)){c->x=mv.p.x;c->y=mv.p.y;c->z=mv.p.z;c->orientation=mv.p.o;g.npcStopMoving(*c);}
    }
    /// DoNeedCleanup: no living character in the instance.
    bool needCleanup() {
        const bool need=toc::players(*this).empty();
        if(!need&&cleaned)cleaned=false;
        return need;
    }
    /// InstanceCleanup(fromFailed).
    void instanceCleanup(bool) {
        if(cleaned)return;
        cleaned=true;
        switch(progress) {
            case toc::kProgressInitial:gossip(true);break;
            case toc::kProgressIntroDone:
                gossip(true);
                if(auto* c=npcOf(gormok))doActionOf(*c,-1);
                despawn(gormok);despawn(acidmaw);despawn(dreadscale);despawn(icehowl);beastsMask=0;
                break;
            case toc::kProgressBeastsDead:
                gossip(true);despawn(fizzlebang);despawn(jaraxxus);despawn(purpleGround);despawn(portal);
                break;
            case toc::kProgressJaraxxusIntroDone:
                despawn(jaraxxus);gossip(false);
                if(auto* j=summon(toc::kJaraxxus,toc::kLocCenter.x,toc::kLocCenter.y,toc::kLocCenter.z,toc::kLocCenter.o,kLocalSummonCorpseTimed,630000000u)) {
                    castSpellBy(*j,j->guid,kSpellChains,true);j->npcReactState=2;g.npcSetUnitFlags(*j,kLocalUnitFlagNonAttackable,false);j->npcWalking=false;
                }
                break;
            case toc::kProgressJaraxxusDead:
                gossip(true);
                for(const uint64_t id:championGuids)if(auto* c=npcOf(id))despawnOrUnsummon(*c);
                championGuids.clear();
                break;
            case toc::kProgressChampionsDead:
                gossip(true);
                for(uint64_t* id:{&darkbane,&lightbane}){if(auto* c=npcOf(*id))doActionOf(*c,-1);despawn(*id);}
                break;
            case toc::kProgressValkyrDead:case toc::kProgressAnubArak:
                if(progress==toc::kProgressAnubArak){setVisible(false);gossip(false);}
                else{gossip(true);setVisible(true);}
                despawn(lkPortalTrigger);despawn(lichKing);
                if(auto* c=npcOf(anubarak))doActionOf(*c,-1);
                despawn(anubarak);
                break;
            case toc::kProgressDone:setVisible(false);gossip(false);break;
            default:break;
        }
        toc::gate(*this,toc::kGoMainGate,false);toc::gate(*this,toc::kGoEastPortcullis,true);toc::gate(*this,toc::kGoWebDoor,true);
        counter=0;encounter=toc::kNotStarted;
        events.reset();events.schedule(evCheckPlayers,5000);
        spawnAnubArak(); // OnPlayerEnter: "if missing spawn anub'arak"
    }
    void enterEvadeMode() override {}
    void justEngagedWith(uint64_t) override {}
    void updateAI(uint32_t diff) override {
        events.update(diff);
        scheduler.update(diff);
        while(const uint32_t id=events.execute())executeEvent(id);
    }
    void attack(uint64_t id){if(auto* m=npcOf(id))toc::unleash(*this,*m);}
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evCheckPlayers:if(needCleanup())instanceCleanup(false);events.repeat(5000);break;
            case evOpenGate:toc::gate(*this,toc::kGoMainGate,true);break;
            case evCloseGate:toc::gate(*this,toc::kGoMainGate,false);break;
            case evScene001:say(toc::kTirion,kSay0_01);events.reschedule(evScene002,22000);break;
            case evScene002:say(toc::kVarian,kVarian0_03);events.reschedule(evScene003,5000);break;
            case evScene003:say(toc::kGarrosh,kGarrosh0_03);events.reschedule(evScene004,8000);break;
            case evScene004:
                progress=toc::kProgressIntroDone;encounter=toc::kInProgress;
                say(toc::kTirion,kSay0_02);toc::gate(*this,toc::kGoMainGate,true);toc::gate(*this,toc::kGoEastPortcullis,false);
                events.reschedule(evSummonGormok,1000);
                break;
            case evBeastsEnrage:
                for(const uint64_t b:{gormok,acidmaw,dreadscale,icehowl})if(auto* c=npcOf(b))castSpellBy(*c,c->guid,kSpellEnrage,true);
                break;
            case evSummonGormok:
                if(auto* s=summonBoss(toc::kGormok,toc::kLocBehindGate,kLocalSummonCorpseTimed,30000))g.npcMovePoint(*s,0,toc::kLocGateFront.x,toc::kLocGateFront.y,toc::kLocGateFront.z);
                events.reschedule(evGormokAttack,10000);events.reschedule(evCloseGate,6000);
                break;
            case evGormokAttack:beastsMask=0;attack(gormok);break;
            case evScene005:
                beastsMask|=16;say(toc::kTirion,kSay0_04);
                events.reschedule(evOpenGate,3000);events.reschedule(evSummonJormungar,4000);
                break;
            case evSummonJormungar:
                if(auto* s=summonBoss(toc::kDreadscale,toc::kLocBehindGate,kLocalSummonManual,0))
                    g.npcMovePoint(*s,0,toc::kLocBehindGate.x,toc::kLocBehindGate.y-25.f,toc::kLocBehindGate.z);
                if(auto* s=summonBoss(toc::kAcidmaw,toc::kLocAcidmaw,kLocalSummonManual,0))castSpellBy(*s,s->guid,kSpellSubmerge,true);
                events.reschedule(evScene005_2,4000);
                break;
            case evScene005_2:
                if(auto* d=npcOf(dreadscale))g.npcMovePoint(*d,0,toc::kLocDreadscale.x,toc::kLocDreadscale.y,toc::kLocDreadscale.z);
                events.reschedule(evJormungarAttack,7000);
                break;
            case evJormungarAttack:
                toc::gate(*this,toc::kGoMainGate,false);attack(dreadscale);
                if(auto* a=npcOf(acidmaw)) {
                    toc::unleash(*this,*a);g.npcEraseBuffs(*a,[](const LocalNpcBuff& b){return b.spellId==kSpellSubmerge;});
                    castSpellBy(*a,a->guid,kSpellEmerge);
                }
                break;
            case evScene006:
                beastsMask|=32;say(toc::kTirion,kSay0_05);
                events.reschedule(evOpenGate,2000);events.reschedule(evSummonIcehowl,3000);
                break;
            case evSummonIcehowl:
                if(auto* s=summonBoss(toc::kIcehowl,toc::kLocBehindGate,kLocalSummonCorpseTimed,630000000u))
                    g.npcMovePoint(*s,0,toc::kLocGateFront.x,toc::kLocGateFront.y,toc::kLocGateFront.z);
                events.reschedule(evIcehowlAttack,10000);events.reschedule(evCloseGate,6000);
                break;
            case evIcehowlAttack:attack(icehowl);break;
            case evSceneBeastsDone:say(toc::kTirion,kSay0_06);gossip(true);break;
            case evScene101:
                toc::gate(*this,toc::kGoMainGate,true);say(toc::kTirion,kSay1_01);
                if(auto* s=summon(toc::kFizzlebang,toc::kLocBehindGate.x,toc::kLocBehindGate.y,toc::kLocBehindGate.z,toc::kLocBehindGate.o,kLocalSummonCorpseTimed,300000)) {
                    s->npcWalking=true;g.npcMovePoint(*s,0,toc::kLocBehindGate.x,toc::kLocBehindGate.y-65.f,toc::kLocBehindGate.z-1.f);
                }
                events.reschedule(evScene102,20000);
                if(auto* i=g.npc(icehowl)){i->x=513.19f;i->y=139.48f;i->z=395.22f;i->orientation=3.f*float(M_PI)/2.f;g.npcStopMoving(*i);}
                break;
            case evScene102:toc::gate(*this,toc::kGoMainGate,false);say(toc::kFizzlebang,kFizzle1_02);events.reschedule(evScene103,11000);break;
            case evScene103:
                say(toc::kFizzlebang,kFizzle1_03);
                if(auto* t=summon(toc::kPurpleGround,toc::kLocCenter.x,toc::kLocCenter.y,toc::kLocCenter.z,toc::kLocCenter.o,kLocalSummonManual,0))purpleGround=t->guid;
                events.reschedule(evScene104,5000);
                break;
            case evScene104:
                if(auto* t=summon(toc::kWorldTrigger,toc::kLocCenter.x,toc::kLocCenter.y,toc::kLocCenter.z,toc::kLocCenter.o,kLocalSummonManual,0)) {
                    portal=t->guid;t->npcReactState=0;castSpellBy(*t,t->guid,kSpellWilfredPortal,true);
                }
                events.reschedule(evSummonJaraxxus,5000);
                break;
            case evSummonJaraxxus:
                if(auto* s=summonBoss(toc::kJaraxxus,toc::kLocCenter,kLocalSummonCorpseTimed,630000000u))
                    g.npcMovePoint(*s,0,toc::kLocCenter.x,toc::kLocCenter.y-10.f,toc::kLocCenter.z);
                say(toc::kFizzlebang,kFizzle1_04);
                events.reschedule(evScene105,3000);
                break;
            case evScene105:
                if(auto* j=npcOf(jaraxxus))j->orientation=float(M_PI)/2.f;
                despawn(purpleGround);despawn(portal);
                events.reschedule(evScene106,10000);
                break;
            case evScene106:say(toc::kJaraxxus,kJaraxxus1_05);events.reschedule(evScene107,5000);break;
            case evScene107:say(toc::kFizzlebang,kFizzle1_06);events.reschedule(evScene108,800);break;
            case evScene108:
                // Jaraxxus's 67888 on Fizzlebang (a refused instakill) - the kill itself, Unit::Kill(f, f).
                // P20 67888 Fel Lightning (INSTAKILL, its condition names Fizzlebang 35458) hits him first: SMSG_SPELLINSTAKILLLOG.
                if(auto* j=npcOf(jaraxxus)){say(toc::kJaraxxus,kJaraxxus1_06_1);if(auto* f=npcOf(fizzlebang)){if(!f->dead&&f->health)g.setNotice(kLocalNoticeInstakillLog,f->guid,j->guid,67888u,*j);g.npcKillSelf(*f,players());}}
                events.reschedule(evScene109,5000);
                break;
            case evScene109:
                if(auto* j=npcOf(jaraxxus))j->orientation=3.f*float(M_PI)/2.f;
                say(toc::kTirion,kSay1_07);events.reschedule(evJaraxxusAttack,6000);
                break;
            case evJaraxxusAttack:progress=toc::kProgressJaraxxusIntroDone;attack(jaraxxus);break;
            case evScene110:say(toc::kTirion,kSay1_08);events.reschedule(evScene111,18000);break;
            case evScene111:say(toc::kGarrosh,kGarrosh1_09);events.reschedule(evScene112,9000);break;
            case evScene112:say(toc::kVarian,kVarian1_10);events.reschedule(evScene113,5000);break;
            case evScene113:say(toc::kTirion,kSay1_11);gossip(true);break;
            case evScene201:
                if(auto* j=g.npc(jaraxxus)){j->x=613.83f;j->y=139.5f;j->z=395.22f;j->orientation=3.f*float(M_PI)/2.f;g.npcStopMoving(*j);}
                say(toc::kTirion,kSay2_01);events.reschedule(evScene202,9000);
                break;
            case evScene202:
                if(toc::alliance(*this)){say(toc::kGarrosh,kGarrosh2_02);events.reschedule(evScene203,15000);}
                else{say(toc::kVarian,kVarian2_02);events.reschedule(evScene203,18000);}
                break;
            case evScene203:say(toc::kTirion,kSay2_03);events.reschedule(evScene204,5000);break;
            case evScene204:
                if(toc::alliance(*this)){say(toc::kGarrosh,kGarrosh2_04);events.reschedule(evScene205,6000);}
                else{say(toc::kVarian,kVarian2_04);events.reschedule(evScene205,5000);}
                events.reschedule(evSummonChampions,2500);
                break;
            case evScene205:if(toc::alliance(*this))say(toc::kVarian,kVarian2_05);else say(toc::kGarrosh,kGarrosh2_05);break;
            case evSummonChampions:summonChampions();break;
            case evChampionsAttack:
                for(const uint64_t c:championGuids)if(auto* m=npcOf(c)){m->npcReactState=2;g.npcSetUnitFlags(*m,kLocalUnitFlagNonAttackable,false);m->npcWalking=false;}
                encounter=toc::kInProgress;
                break;
            case evSceneChampionsDead:say(toc::kTirion,kSay2_06);gossip(true);break;
            case evScene301:say(toc::kTirion,kSay3_01);events.reschedule(evScene302,13000);break;
            case evScene302:say(toc::kTirion,kSay3_02);events.reschedule(evScene303,3000);break;
            case evScene303:
                toc::gate(*this,toc::kGoEastPortcullis,false);toc::gate(*this,toc::kGoMainGate,true);
                if(auto* s=summonBoss(toc::kLightbane,toc::kLocValkyrRight,kLocalSummonCorpseTimed,630000000u))
                    g.npcMovePoint(*s,0,toc::kLocValkyrDestRight.x,toc::kLocValkyrDestRight.y,toc::kLocValkyrDestRight.z);
                if(auto* s=summonBoss(toc::kDarkbane,toc::kLocValkyrLeft,kLocalSummonCorpseTimed,630000000u))
                    g.npcMovePoint(*s,0,toc::kLocValkyrDestLeft.x,toc::kLocValkyrDestLeft.y,toc::kLocValkyrDestLeft.z);
                events.reschedule(evScene304,6250);
                break;
            case evScene304:
                toc::gate(*this,toc::kGoMainGate,false);encounter=toc::kInProgress;
                if(auto* l=npcOf(lightbane))g.npcMovePoint(*l,0,toc::kLocValkyrDest2Right.x,toc::kLocValkyrDest2Right.y,toc::kLocValkyrDest2Right.z);
                if(auto* d=npcOf(darkbane))g.npcMovePoint(*d,0,toc::kLocValkyrDest2Left.x,toc::kLocValkyrDest2Left.y,toc::kLocValkyrDest2Left.z);
                events.reschedule(evValkyriesAttack,3250);
                break;
            case evValkyriesAttack:
                // REACT_AGGRESSIVE and attackable; the reference leaves the engage to MoveInLineOfSight (its AttackStart lines
                // are commented out).
                for(const uint64_t v:{lightbane,darkbane})if(auto* m=npcOf(v)){m->npcReactState=2;g.npcSetUnitFlags(*m,kLocalUnitFlagNonAttackable,false);m->npcWalking=false;}
                break;
            case evSceneValkyrDead:
                if(toc::alliance(*this))say(toc::kVarian,kVarian3_03);else say(toc::kGarrosh,kGarrosh3_03);
                events.reschedule(evScene401,60000);
                break;
            case evScene401:say(toc::kTirion,kSay4_01);events.reschedule(evScene402,20000);break;
            case evScene402:
                toc::gate(*this,toc::kGoEastPortcullis,false);encounter=toc::kInProgress;
                if(auto* t=summon(toc::kLichKing,toc::kLocArthasPortal.x,toc::kLocArthasPortal.y,toc::kLocArthasPortal.z,toc::kLocArthasPortal.o,kLocalSummonManual,0)) {
                    t->npcReactState=0;t->npcWalking=true;talkBy(*t,kLk4_02);t->npcHidden=true;
                }
                events.reschedule(evScene403,2000);
                break;
            case evScene403:
                if(auto* t=summon(toc::kWorldTrigger,toc::kLocArthasPortal.x,toc::kLocArthasPortal.y,toc::kLocArthasPortal.z,toc::kLocArthasPortal.o,kLocalSummonTimed,60000)) {
                    lkPortalTrigger=t->guid;t->npcReactState=0;castSpellBy(*t,t->guid,kSpellLkPortal,true);
                }
                events.reschedule(evScene404,2000);
                break;
            case evScene404:
                if(auto* l=npcOf(lichKing)){l->npcHidden=false;g.npcMovePoint(*l,0,toc::kLocArthas.x,toc::kLocArthas.y,toc::kLocArthas.z);}
                events.reschedule(evScene405,3000);
                break;
            case evScene405:say(toc::kTirion,kSay4_03);events.reschedule(evScene406,7000);break;
            case evScene406:
                if(auto* l=npcOf(lichKing))talkBy(*l,kLk4_04);
                events.reschedule(evScene407,12000);
                break;
            case evScene407:events.reschedule(evScene408,4000);break;
            case evScene408:events.reschedule(evScene409,1500);break;
            case evScene409:
                if(auto* l=npcOf(lichKing)) {
                    castSpellBy(*l,0,kSpellLkFloor,true);l->npcHidden=true;despawn(lkPortalTrigger);
                    progress=toc::kProgressAnubArak;spawnAnubArak();
                    // Deviation: the floor does not break locally - the characters are set down in Anub'arak's chamber.
                    for(auto* p:toc::players(*this)) {
                        const float a=float(urand(0,359))*float(M_PI)/180.f;
                        g.zaAqTeleportPlayer(*p,toc::kLocTirionFinal.x+20.f+std::cos(a)*6.f,toc::kLocTirionFinal.y+std::sin(a)*6.f,toc::kLocTirionFinal.z,0.f);
                    }
                }
                events.reschedule(evScene410,2000);
                break;
            case evScene410:
                if(auto* l=npcOf(lichKing)){l->npcHidden=false;talkBy(*l,kLk4_05);despawnOrUnsummon(*l);}
                lichKing=0;
                break;
            case evScene501:
                if(auto* t=tirion()) {
                    talkBy(*t,kSay4_06);
                    summon(toc::kArgentMage,toc::kLocMage.x,toc::kLocMage.y,toc::kLocMage.z,toc::kLocMage.o,kLocalSummonManual,0);
                    g.summonObject(*t,toc::kGoPortalToDalaran,668.15f,134.57f,142.12f,0.f,630000000u,true,0,0,players());
                }
                break;
            default:break;
        }
    }
    /// EVENT_SUMMON_CHAMPIONS (10-man): four healers, two of them swapped for their damage spec, four of the remaining
    /// damage dealers dropped; each summoned at a random team start position, home and jump at the final positions (mirrored
    /// for a Horde instance).
    void summonChampions() {
        const bool ally=toc::alliance(*this);
        std::vector<uint32_t> healers={ally?34459u:34469u,ally?34445u:34465u,ally?34447u:34466u,ally?34444u:34470u};
        std::vector<uint32_t> others={ally?34458u:34461u,ally?34448u:34467u,ally?34449u:34468u,ally?34454u:34472u,ally?34450u:34474u,ally?34453u:34475u};
        for(int i=0;i<2;++i) {
            const uint32_t pos=urand(0,uint32_t(healers.size()-1));
            switch(healers[pos]) {
                case 34469:others.push_back(34460);break; case 34459:others.push_back(34451);break; // druid -> balance
                case 34465:others.push_back(34471);break; case 34445:others.push_back(34456);break; // paladin -> retribution
                case 34466:others.push_back(34473);break; case 34447:others.push_back(34441);break; // priest -> shadow
                case 34470:others.push_back(34463);break; case 34444:others.push_back(34455);break; // shaman -> enhancement
                default:break;
            }
            healers.erase(healers.begin()+std::ptrdiff_t(pos));
        }
        for(int i=0;i<4;++i)others.erase(others.begin()+std::ptrdiff_t(urand(0,uint32_t(others.size()-1))));
        others.insert(others.end(),healers.begin(),healers.end());
        uint32_t pos2=10;
        for(const uint32_t e:others) {
            const auto& start=toc::kChampionLoc[urand(0,4)+(ally?0:5)];
            if(auto* s=summon(e,start.x,start.y,start.z,start.o,kLocalSummonManual,0)) {
                championGuids.push_back(s->guid);
                const auto& fin=toc::kChampionLoc[pos2];
                const float x=ally?fin.x:toc::kLocCenter.x*2.f-fin.x;
                s->homeX=x;s->homeY=fin.y;s->homeZ=fin.z;
                toc::hold(*this,*s);s->npcWalking=false;
                // MoveJump(20, 20): the jump arc is not shown - a point move to the final position.
                g.npcMovePoint(*s,0,x,fin.y,fin.z);
            }
            ++pos2;
        }
        toc::gate(*this,toc::kGoEastPortcullis,false);
        events.reschedule(evChampionsAttack,4000);
    }
};

// ================================================================ the Northrend Beasts

// port 34796 boss_gormok Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_northrend_beasts.cpp
// Gormok the Impaler: Impale at 9-10 s (9-10 s), Staggering Stomp at 15 s (20-25 s), the snobold pick at 16-24 s
// (16-24 s): a riding snobold moves to his hand, 2.5 s later the snobold is released onto a random character not mounted
// (else the pick is retried 5 s later). JustDied: the snobolds told to go (DoAction 1), SetData(TYPE_GORMOK, DONE);
// EnterEvadeMode: summons despawned, not attackable, SetData(TYPE_FAILED).
// Deviations:
//  * Gormok is a vehicle template (442) whose four seats carry Snobold Vassals (vehicle accessories): the seats are not kept.
//    The port counts the four riding snobolds; a released snobold is summoned at its character (attacking only that one),
//    and a snobold whose character died goes back to the count (EnterVehicleUnattackable into a free seat) and despawns.
//  * A riding snobold's Fire Bomb (EVENT_SPELL_FIRE_BOMB, 10-30 s then 20-30 s each, at a random character not in Gormok's
//    melee range) is thrown by Gormok's port for each riding snobold: the missile 66313's impact 66317 (4813-6187 fire within
//    8 yd) at the character's position, then the Fire Bomb trigger's 66318 periodic 66320 (4388-4612 fire within 2 yd every
//    1 s for 60 s) carried at that point; the trigger creature 34854 is not summoned.
//  * Rising Anger 66636 (a refused stacking damage buff) is not cast; the Impale's disarm check is not kept.
struct PortGormok : LocalBossAI {
    enum : uint32_t { kImpale=66331,kStaggeringStomp=67648,kFireBombImpact=66317,kFireBombTick=66320 };
    enum : uint32_t { evImpale=1,evStomp,evPickSnobold,evReleaseSnobold };
    struct Patch { float x,y,z; uint32_t endsMs,nextMs; };
    uint32_t riding=4,nowMs=0;
    std::vector<uint32_t> bombTimers;
    std::vector<Patch> patches;
    uint64_t pickedPlayer=0;
    using LocalBossAI::LocalBossAI;
    void reset() override {events.reset();despawnSummons();pickedPlayer=0;patches.clear();bombTimers.clear();}
    void justEngagedWith(uint64_t) override {
        events.reset();
        events.schedule(evImpale,urand(9000,10000));events.schedule(evStomp,15000);events.schedule(evPickSnobold,urand(16000,24000));
        bombTimers.assign(riding,0);for(auto& t:bombTimers)t=urand(10000,30000);
    }
    void doAction(int32_t a) override {if(a==-1)despawnSummons();}
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);}
    void justDied(uint64_t) override {
        for(const uint64_t id:summons)if(auto* m=g.npc(id);toc::alive(m))doActionOf(*m,1);
        patches.clear();
        toc::setData(*this,toc::kTypeGormok,toc::kDone);
    }
    void enterEvadeMode() override {
        events.reset();despawnSummons();patches.clear();setUnitFlag(kLocalUnitFlagNonAttackable,true);
        toc::setData(*this,toc::kTypeFailed,1);
    }
    /// A snobold back from a dead character (npc_snobold_vassal's EnterVehicleUnattackable into a free seat).
    void snoboldReturned(){if(riding<4){++riding;bombTimers.push_back(urand(10000,30000));}}
    void fireBomb() {
        std::vector<LocalRealmPlayer*> valid;
        for(auto* p:toc::players(*this))if(!withinMeleeRange(p->guid))valid.push_back(p);
        if(valid.empty())return;
        auto* p=valid[urand(0,uint32_t(valid.size()-1))];
        osony::carriedDamageAround(*this,p->x,p->y,p->z,8.f,kFireBombImpact,4,4813,6187);
        patches.push_back({p->x,p->y,p->z,nowMs+60000,nowMs+1000});
    }
    /// EVENT_RELEASE_SNOBOLD: the snobold onto the picked character, else the pick again 5 s later.
    void releaseSnobold() {
        auto* p=playerUnit(pickedPlayer);
        if(p&&!p->dead&&p->health&&riding) {
            if(auto* s=summon(toc::kSnobold,p->x,p->y,p->z,0.f,kLocalSummonManual,0)) {
                --riding;
                if(auto* ai=dynamic_cast<PortSnoboldVassal*>(g.ensureCreatureAI(*s,players())))ai->setTarget(p->guid);
            }
        } else events.reschedule(evPickSnobold,5000);
        pickedPlayer=0;
    }
    void updateAI(uint32_t diff) override {
        nowMs+=diff;
        for(auto& pt:patches)while(pt.nextMs<=nowMs&&pt.nextMs<pt.endsMs){osony::carriedDamageAround(*this,pt.x,pt.y,pt.z,2.f,kFireBombTick,4,4388,4612);pt.nextMs+=1000;}
        std::erase_if(patches,[&](const Patch& pt){return pt.endsMs<=nowMs;});
        if(!updateVictim())return;
        if(bombTimers.size()>riding)bombTimers.resize(riding);
        for(auto& t:bombTimers){if(t>diff)t-=diff;else{fireBomb();t=urand(20000,30000);}}
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evImpale:doCastVictim(kImpale);events.repeat(urand(9000,10000));break;
                case evStomp:doCastAOE(kStaggeringStomp);events.repeat(urand(20000,25000));break;
                case evPickSnobold:
                    if(riding)if(auto* p=uld3::randomPlayer(*this,1000.f)){self->attackTimer=3.f;pickedPlayer=p->guid;events.reschedule(evReleaseSnobold,2500);}
                    events.repeat(urand(16000,24000));
                    break;
                case evReleaseSnobold:releaseSnobold();break;
                default:break;
            }
            if(casting())return;
        }
        doMeleeAttackIfReady();
    }
};

// port 34800 npc_snobold_vassal Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_northrend_beasts.cpp
// Snobold Vassal on its character (released by Gormok): attacks only that character (AttackStart ignores others),
// Batter at 5 s (6-8 s), Head Crack at 25 s (30-35 s). When its character dies it goes back to Gormok; DoAction(1) without a
// character despawns it.
// Deviations: Snobolled 66406 (the character's vehicle aura - a refused periodic dummy and two mechanic immunities) is not
// cast; the snobold does not ride its character (no seat), it fights next to it, and goes back to Gormok as his port's count.
struct PortSnoboldVassal : LocalCreatureAI {
    enum : uint32_t { kBatter=66408,kHeadCrack=66407 };
    enum : uint32_t { evBatter=1,evHeadCrack };
    uint64_t target=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(0);}
    void setTarget(uint64_t t) {
        target=t;events.reset();events.schedule(evBatter,5000);events.schedule(evHeadCrack,25000);
        attackStart(me(),t);
    }
    void doAction(int32_t a) override {if(a==1&&!target)despawnOrUnsummon(me());}
    void updateAI(uint32_t diff) override {
        if(!target)return;
        auto* t=playerUnit(target);
        if(!t||t->dead||!t->health) {
            if(auto* gormok=toc::creature(*this,toc::kGormok))if(auto* ai=dynamic_cast<PortGormok*>(g.bindAI(*gormok,players())))ai->snoboldReturned();
            target=0;despawnOrUnsummon(me());return;
        }
        if(self->targetGuid!=target){for(auto& e:self->threat)e=LocalNpcThreat{};addThreat(target,1);self->targetGuid=target;}
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evBatter:castSpell(target,kBatter);events.repeat(urand(6000,8000));break;
                case evHeadCrack:castSpell(target,kHeadCrack);events.repeat(urand(30000,35000));break;
                default:break;
            }
            if(casting())return;
        }
        doMeleeAttackIfReady();
    }
};

// port 35144 boss_acidmaw Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_northrend_beasts.cpp
// port 34799 boss_dreadscale Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_northrend_beasts.cpp
// Acidmaw and Dreadscale (boss_jormungarAI). Stationary (Acidmaw at the start): no combat movement, Acid/Fire Spit as
// its attack (DoSpellAttackIfReady, 1.5 s), Paralytic/Burning Spray at a random character at 20 s / 15 s (20 s), Sweep at
// 15-30 s (15-30 s). Mobile (Dreadscale at the start): melee, Paralytic/Burning Bite at its victim at 20 s / 15 s (20 s),
// Acid/Molten Spew at 15-30 s (15-30 s), a Slime Pool at 15 s (30 s). Submerge at 45-50 s (not while enraged): not attackable,
// submerge, its emote, the other one told to submerge 1.5 s later; 2.5 s later moved under the ground to a random point 10-35
// yd around the centre (a churning-ground trigger running there), threat reset; 6 s later it emerges in the other mode.
// DoAction(-2) (the other one died): Enrage with its emote. JustDied: the other one enraged, SetData(TYPE_JORMUNGAR, DONE).
// Deviations:
//  * The stationary/mobile models (29815/29816, 26935/24564) are not switched; the mode is the port's.
//  * Paralytic Spray 66901 and Burning Spray 66902 (refused: a spell link) are carried as their damage (6938-8062 nature /
//    fire within 10 yd of the target); the Paralytic Toxin / Burning Bile they link are not applied.
//  * Paralytic Bite 66824 and Burning Bite 66879 (refused: their trigger spell) are carried as their damage (7863-9137 at the
//    victim); Burning Bile 66869 is cast at the victim after Burning Bite (66879's trigger), Paralytic Toxin 66823 (refused)
//    is not.
//  * Summon Slime Pool 66883 (a refused summon) is summoned by the port: the Slime Pool 35176 for 30 s with its 66882.
//  * The submerged move is a position write (UpdatePosition).
struct PortJormungar : LocalBossAI {
    enum : uint32_t { kSweep=66794,kEmerge=66947,kSubmerge=53421,kEnrage=68335,kChurningGround=66969,kSlimePoolAura=66882,
                      kBurningBile=66869 };
    enum : uint8_t { kEmoteEnrage=0,kEmoteSubmerge=1,kEmoteEmerge=2 };
    enum : uint32_t { evSubmerge=1,evEmerge,evMoveUnderground,evSpray,evSweep,evBite,evSpew,evSlimePool };
    bool stationary=false,wasStationary=false,submerged=false,enraged=false;
    uint32_t spit=0,spew=0,sprayCarried=0,biteCarried=0,school=0,otherEntry=0;
    PortJormungar(Impl& o,const LocalRealmNpc& n):LocalBossAI(o,n) {
        const bool acid=n.entry==toc::kAcidmaw;
        stationary=acid;spit=acid?66880u:66796u;spew=acid?66818u:66821u;sprayCarried=acid?66901u:66902u;
        biteCarried=acid?66824u:66879u;school=acid?8u:4u;otherEntry=acid?toc::kDreadscale:toc::kAcidmaw;
    }
    void reset() override {events.reset();setReactState(0);setCombatMovement(!stationary);}
    void scheduleEvents() {
        events.reset();
        const bool acid=entry==toc::kAcidmaw;
        if(stationary){events.reschedule(evSpray,acid?20000:15000);events.reschedule(evSweep,urand(15000,30000));}
        else{events.reschedule(evBite,acid?20000:15000);events.reschedule(evSpew,urand(15000,30000));events.reschedule(evSlimePool,15000);}
        if(!enraged)events.reschedule(evSubmerge,urand(45000,50000));
    }
    void justEngagedWith(uint64_t) override {setCombatMovement(!stationary);scheduleEvents();}
    void doAction(int32_t a) override {
        if(a==-1){if(!submerged)events.reschedule(evSubmerge,1500);}
        else if(a==-2) {
            if(submerged)wasStationary=true; // it will come out mobile
            else if(stationary)events.reschedule(evSubmerge,1000);
            else events.cancel(evSubmerge);
            doCastSelf(kEnrage,true);enraged=true;talk(kEmoteEnrage);
        }
    }
    void justDied(uint64_t) override {
        if(auto* o=toc::creature(*this,otherEntry))doActionOf(*o,-2);
        toc::setData(*this,toc::kTypeJormungar,toc::kDone);
    }
    void enterEvadeMode() override {events.reset();setUnitFlag(kLocalUnitFlagNonAttackable,true);toc::setData(*this,toc::kTypeFailed,1);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evSubmerge:
                    wasStationary=stationary;submerged=true;
                    setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagNotSelectable,true);
                    doCastSelf(kSubmerge);talk(kEmoteSubmerge);
                    if(auto* o=toc::creature(*this,otherEntry))doActionOf(*o,-1);
                    events.reset();events.reschedule(evMoveUnderground,2500);
                    break;
                case evMoveUnderground: {
                    const float tx=toc::kLocCenter.x+float(urand(0,20))-10.f,ty=toc::kLocCenter.y+float(urand(0,20))-10.f;
                    const float angle=std::atan2(ty-me().y,tx-me().x),dist=float(urand(10,35));
                    float x,y;toc::around(toc::kLocCenter,angle,dist,x,y);
                    if(auto* c=summon(toc::kWorldTrigger,me().x,me().y,me().z,me().orientation,kLocalSummonTimed,6000)) {
                        castSpellBy(*c,c->guid,kChurningGround,true);
                        g.npcSetUnitFlags(*c,kLocalUnitFlagNonAttackable|kLocalUnitFlagNotSelectable|kLocalUnitFlagPacified,true);
                        c->npcRunSpeedRate=2.5f;g.npcMovePoint(*c,0,x,y,me().z);
                    }
                    nearTeleportTo(x,y,me().z,me().orientation);stopMoving();resetAllThreat();
                    events.reschedule(evEmerge,6000);
                    break;
                }
                case evEmerge:
                    stopMoving();
                    stationary=!wasStationary;setCombatMovement(!stationary);
                    removeAurasDueToSpell(kSubmerge);doCastSelf(kEmerge);talk(kEmoteEmerge);
                    setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagNotSelectable,false);submerged=false;
                    scheduleEvents();
                    break;
                case evSpray:
                    if(const uint64_t t=selectTarget(Select::Random,0,100.f,true)) {
                        float x,y,z;if(unitPosition(t,x,y,z))osony::carriedDamageAround(*this,x,y,z,10.f,sprayCarried,school,6938,8062);
                    }
                    events.repeat(20000);
                    break;
                case evSweep:doCastAOE(kSweep);events.repeat(urand(15000,30000));break;
                case evBite:
                    if(auto* p=playerUnit(victim())) {
                        osony::carriedDamage(*this,*p,biteCarried,school,7863,9137);
                        if(entry==toc::kDreadscale)castSpell(p->guid,kBurningBile,true);
                    }
                    events.repeat(20000);
                    break;
                case evSpew:doCastVictim(spew);events.repeat(urand(15000,30000));break;
                case evSlimePool:
                    if(auto* c=summon(toc::kSlimePool,me().x,me().y,me().z,0.f,kLocalSummonTimed,30000))castSpellBy(*c,c->guid,kSlimePoolAura,true);
                    events.repeat(30000);
                    break;
                default:break;
            }
            if(casting())return;
        }
        if(submerged)return;
        if(stationary){if(attackReady()&&victim()&&doCastVictim(spit))self->attackTimer=1.5f;}
        else doMeleeAttackIfReady();
    }
};

// port 34797 boss_icehowl Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_northrend_beasts.cpp
// Icehowl: Ferocious Butt at 15-30 s (15-30 s), Whirl at 10-12 s (15-20 s), Arctic Breath at a random character within
// 90 yd at 14 s (20-30 s), the trample at 30 s: passive, a jump to the centre, Massive Crash 2 s later, 2 s later the gaze at a
// random character (its emote at it), 2 s later a jump back 35 yd away from it with every character's Massive Crash removed
// and Surge of Adrenaline cast on them (10-man normal), 1.5 s later the charge at the point 50 yd (46 yd near the main gate)
// beyond the centre towards the character; every 0.1 s a character within 12 yd ends it in Trample (Frothing Rage, the fail
// emote). At the end of the charge without a character: Staggered Daze, Trample at itself, the crash emote, events 15 s later;
// with one: the fail emote and Frothing Rage. Melee unless passive.
// Deviations:
//  * Jump Back 66733 (a refused jump) and both MoveJump arcs are a set position; MoveCharge (65 yd/s) is a point move at a raised
//    run speed.
//  * The slow-aura immunities are not applied. 4.1900 the heroic dispel immunity is (npcDispelEffectImmune: a character's
//    hostile dispel draws nothing), and Massive Crash's Surge of Adrenaline is cast only in the normal modes.
struct PortIcehowl : LocalBossAI {
    enum : uint32_t { kFerociousButt=66770,kWhirl=67345,kArcticBreath=66689,kMassiveCrash=66683,kTrample=66734,
                      kFrothingRage=66759,kStaggeredDaze=66758,kSurgeOfAdrenaline=68667,kPointCharge=1003 };
    enum : uint8_t { kEmoteStare=0,kEmoteCrash=1,kEmoteFail=2 };
    enum : uint32_t { evJumpMiddle=1,evGaze,evJumpBack,evTrample,evCheckTrample,evButt,evMassiveCrash,evWhirl,evArcticBreath };
    uint64_t gazeTarget=0;float destX=0,destY=0,destZ=0;bool charging=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        events.reset();setReactState(0);charging=false;self->npcRunSpeedRate=1.f;
        self->npcDispelEffectImmune=isHeroic(); // 4.1900 IsHeroic(): ApplySpellImmune(IMMUNITY_EFFECT, SPELL_EFFECT_DISPEL)
    }
    void justEngagedWith(uint64_t) override {
        events.reset();
        events.schedule(evButt,urand(15000,30000));events.reschedule(evWhirl,urand(10000,12000));
        events.reschedule(evArcticBreath,14000);events.reschedule(evJumpMiddle,30000);
    }
    bool trampleIfValid() {
        for(auto* p:toc::players(*this))if(distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=12.f*12.f){doCastAOE(kTrample,true);return true;}
        return false;
    }
    void normalEvents() {
        events.reset();
        events.reschedule(evButt,urand(5000,15000));events.reschedule(evWhirl,urand(2000,5000));
        events.reschedule(evArcticBreath,urand(5000,8000));events.reschedule(evJumpMiddle,urand(30000,50000));
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||id!=kPointCharge||!charging)return;
        charging=false;self->npcRunSpeedRate=1.f;
        normalEvents();
        float angle=std::atan2(toc::kLocCenter.y-me().y,toc::kLocCenter.x-me().x);if(angle<0)angle+=float(2*M_PI);
        angle=angle>=float(M_PI)?angle-float(M_PI):angle+float(M_PI);
        nearTeleportTo(destX,destY,destZ,angle);stopMoving();
        if(!trampleIfValid()){doCastSelf(kStaggeredDaze,true);doCastAOE(kTrample,true);talk(kEmoteCrash);events.delayEvents(15000);}
        else{talk(kEmoteFail);doCastSelf(kFrothingRage,true);}
        setReactState(2);
    }
    void enterEvadeMode() override {events.reset();setUnitFlag(kLocalUnitFlagNonAttackable,true);toc::setData(*this,toc::kTypeFailed,1);}
    /// 4.1899 CheckAchievementCriteriaMeet's Upper Back Pain: RAID_MODE(2, 4) snobolds still on their characters (a snobold
    /// with its character - the port's stand-in for GetVehicle), kept current for his kill credit.
    void upperBackPain() {
        uint32_t n=0;
        for(auto* s:creaturesWithEntry(toc::kSnobold))
            if(!s->dead)if(auto* ai=dynamic_cast<PortSnoboldVassal*>(g.bindAI(*s,players()));ai&&ai->target)++n;
        setInstanceCriteria(11779,11802,n>=2); // 10 player normal / heroic
        setInstanceCriteria(11780,11801,n>=4); // 25 player
    }
    void justDied(uint64_t) override {upperBackPain();toc::setData(*this,toc::kTypeIcehowl,toc::kDone);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        upperBackPain();
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evButt:doCastVictim(kFerociousButt);events.repeat(urand(15000,30000));break;
                case evWhirl:doCastAOE(kWhirl);events.repeat(urand(15000,20000));break;
                case evArcticBreath:if(const uint64_t t=selectTarget(Select::Random,0,90.f,true))castSpell(t,kArcticBreath);events.repeat(urand(20000,30000));break;
                case evJumpMiddle:
                    stopMoving();setReactState(0);
                    nearTeleportTo(toc::kLocCenter.x,toc::kLocCenter.y,toc::kLocCenter.z,me().orientation);
                    events.reset();events.reschedule(evMassiveCrash,2000);
                    break;
                case evMassiveCrash:doCastAOE(kMassiveCrash);events.reschedule(evGaze,2000);break;
                case evGaze:
                    if(const uint64_t t=selectTarget(Select::Random,0,500.f,true)){gazeTarget=t;setFacing(angleTo(t));talk(kEmoteStare,t);events.reschedule(evJumpBack,2000);}
                    else{normalEvents();setReactState(2);}
                    break;
                case evJumpBack: {
                    float angle=playerUnit(gazeTarget)?angleTo(gazeTarget):float(urand(0,359))*float(M_PI)/180.f;
                    if(angle<0)angle+=float(2*M_PI);
                    const float jumpAngle=angle>=float(M_PI)?angle-float(M_PI):angle+float(M_PI);
                    const float dist=(angle>1.f&&angle<2.f)?46.f:50.f;
                    toc::around(toc::kLocCenter,angle,dist,destX,destY);destZ=toc::kLocCenter.z+1.f;
                    float jx,jy;toc::around(toc::kLocCenter,jumpAngle,35.f,jx,jy);
                    stopMoving();nearTeleportTo(jx,jy,toc::kLocCenter.z+1.f,angle);
                    events.reschedule(evTrample,1500);
                    // GetDifficulty(): Massive Crash off the characters; Surge of Adrenaline only in the normal modes
                    for(auto* p:toc::players(*this)){removeAuraFromPlayer(p->guid,kMassiveCrash);if(!isHeroic())castSpell(p->guid,kSurgeOfAdrenaline,true);}
                    break;
                }
                case evTrample:
                    charging=true;self->npcRunSpeedRate=9.f;g.npcMovePoint(me(),kPointCharge,destX,destY,destZ+1.f);
                    events.reschedule(evCheckTrample,100);
                    break;
                case evCheckTrample:
                    if(charging&&trampleIfValid()){charging=false;self->npcRunSpeedRate=1.f;stopMoving();normalEvents();talk(kEmoteFail);doCastSelf(kFrothingRage,true);setReactState(2);}
                    else if(charging)events.reschedule(evCheckTrample,100);
                    break;
                default:break;
            }
            if(casting())return;
        }
        if(self->npcReactState!=0)doMeleeAttackIfReady();
    }
};

// ================================================================ Lord Jaraxxus

// port 34780 boss_jaraxxus Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_lord_jaraxxus.cpp
// Lord Jaraxxus: passive until the instance's EVENT_JARAXXUS_ATTACK. Engage: Chains removed, his aggro line, the zone,
// SetData(TYPE_JARAXXUS, IN_PROGRESS); Fel Fireball at his victim at 5 s (10-15 s), Fel Lightning at a random character at
// 10-15 s (10-15 s), Incinerate Flesh at a random character at 24-26 s (20-25 s) with its emote and line, Nether Power at
// 25-45 s (25-45 s, the other events 5 s later), Legion Flame at a random character at 30 s (30 s) with its emote, the
// Nether Portal at 20 s and the Infernal Volcano 1 min after it, alternating every minute, each with its emote and line.
// Reset: SetData(TYPE_JARAXXUS, NOT_STARTED), the volcanoes and portals within 500 yd despawned. SpellHit: a Nether Power
// stack spellstolen (30449) moves to the caster. JustDied: summons despawned, his death line, SetData(DONE).
// Deviations:
//  * Fel Lightning 66528 (refused: its trigger spell 66326) is carried as its damage (7863-9137 fire/nature at the target).
//  * Incinerate Flesh 66237 (a refused heal-absorb aura and its Burning Inferno trigger) is not cast: only the emote and line.
//  * Legion Flame 66197 (refused: a periodic trigger summoning the Legion Flame at its target) is carried: the Legion Flame
//    34784 is summoned at the character's position every second for 6 s (66199's 66200), each casting its 66201 (the
//    flame's own fire aura); the 66199 periodic damage on the character (2925-3075 fire every 1 s) is carried as well.
//  * Summon Nether Portal 66269 and Summon Infernal Volcano 66258 (refused summons at a random point within 15 yd) are summoned
//    by the port at that point. The portal's Nether Portal aura 66263 (8 s) is carried as its 66264: the Mistress of Pain at
//    the portal and 6825-7175 shadow within 10 yd. The volcano's Infernal Eruption aura 66252 (every 5 s for 15 s) is carried
//    as its 66253 -> 66255: a Felflame Infernal at a random point within 15 yd and 9263-9737 fire within 10 yd of it.
//  * 4.1900 Nether Power stands as its StackAmount of stacks (5, 25 player 10: SpellHit's SetStackAmount), 20 % magic damage
//    each; a Spellsteal (30449, npcBuffDispelled) takes one and gives the mage Nether Power (CastSpell(caster,
//    SPELL_NETHER_POWER)). Touch of Jaraxxus (25-man heroic, commented out upstream) is not.
struct PortJaraxxus : LocalBossAI {
    enum : uint32_t { kNetherPower=66228,kFelFireball=66532,kFelLightningCarried=66528,kLegionFlameCarried=66197,
                      kLegionFlameDot=66199,kLegionFlameNpcAura=66201,kChains=67924,kNetherPortalCarried=66264,kEruptionCarried=66255 };
    enum : uint8_t { kSayIntro=0,kSayAggro=1,kEmoteLegionFlame=2,kEmoteNetherPortal=3,kSayMistress=4,kEmoteIncinerate=5,
                     kSayIncinerate=6,kEmoteEruption=7,kSayEruption=8,kSayKill=9,kSayDeath=10 };
    enum : uint32_t { evFireball=1,evFelLightning,evIncinerate,evNetherPower,evLegionFlame,evVolcano,evPortal };
    static bool netherId(uint32_t s){return s==66228u||s==67106u||s==67107u||s==67108u;}
    /// 4.1900 SpellHit of Nether Power: SetStackAmount(StackAmount) - 5, 25 player 10 (66228 / 67106 / 67107 / 67108).
    void netherStacks() {
        for(auto& b:me().npcBuffs)if(netherId(b.spellId)){b.stacks=raidMode<uint8_t>(5,10,5,10);b.damagePct=20*b.stacks;}
    }
    void npcBuffDispelled(uint64_t caster,uint32_t spell,uint32_t,bool stolen) override {
        if(!netherId(spell))return;
        for(auto& b:me().npcBuffs)if(netherId(b.spellId))b.damagePct=20*b.stacks; // the stacks left
        if(!stolen)return;
        if(auto* p=playerUnit(caster)) { // caster->CastSpell(caster, SPELL_NETHER_POWER, true)
            bool held=false;
            for(auto& a:p->statAuras)if(a.spellId==kNetherPower&&a.mapId==p->mapId&&a.instanceId==p->instanceId){a.remainingMs=30000;held=true;}
            if(!held&&p->statAuras.size()<kLocalMaxStatAuras){p->statAuras.push_back(LocalStatAura{kNetherPower,30000,p->mapId,p->instanceId,p->guid});stats(*p,*g.content,false);}
        }
    }
    using LocalBossAI::LocalBossAI;
    void reset() override {
        events.reset();scheduler.cancelAll();
        toc::setData(*this,toc::kTypeJaraxxus,toc::kNotStarted);
        for(const uint32_t e:{toc::kInfernalVolcano,toc::kNetherPortal})for(auto* c:creaturesWithEntryInRange(e,500.f))despawnOrUnsummon(*c);
    }
    void justEngagedWith(uint64_t) override {
        events.reset();
        events.reschedule(evFireball,5000);events.reschedule(evFelLightning,urand(10000,15000));
        events.reschedule(evIncinerate,urand(24000,26000));events.reschedule(evNetherPower,urand(25000,45000));
        events.reschedule(evLegionFlame,30000);events.reschedule(evPortal,20000);
        removeAurasDueToSpell(kChains);talk(kSayAggro);doZoneInCombat();
        toc::setData(*this,toc::kTypeJaraxxus,toc::kInProgress);
    }
    void killedUnit(uint64_t v) override {if(playerUnit(v))talk(kSayKill);}
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);}
    /// 4.1899 CheckAchievementCriteriaMeet's Three Sixty Pain Spike: two living Mistresses of Pain, kept current for his kill.
    void painSpike() {
        uint32_t n=0;
        for(auto* m:creaturesWithEntry(toc::kMistress))if(!m->dead)++n;
        setInstanceCriteria(11838,11861,n>=2);setInstanceCriteria(11839,11862,n>=2);
    }
    void justDied(uint64_t) override {
        painSpike();
        despawnSummons();scheduler.cancelAll();talk(kSayDeath);
        toc::setData(*this,toc::kTypeJaraxxus,toc::kDone);
    }
    void enterEvadeMode() override {
        events.reset();scheduler.cancelAll();despawnSummons();setUnitFlag(kLocalUnitFlagNonAttackable,true);
        toc::setData(*this,toc::kTypeFailed,1);
    }
    /// A random point within 15 yd of him (TARGET_DEST_CASTER_RANDOM / the summon's DEST_RANDOM).
    void randomPoint(float r,float& x,float& y) {
        const float a=float(urand(0,359))*float(M_PI)/180.f,d=float(urand(0,uint32_t(r)));
        x=me().x+std::cos(a)*d;y=me().y+std::sin(a)*d;
    }
    void legionFlame(uint64_t target) {
        for(uint32_t i=1;i<=6;++i)scheduler.schedule(1000*i,[this,target](LocalTaskContext&){
            auto* p=playerUnit(target);if(!p||p->dead||!p->health)return;
            osony::carriedDamage(*this,*p,kLegionFlameDot,4,2925,3075);
            if(auto* f=summon(toc::kLegionFlame,p->x,p->y,p->z,0.f,kLocalSummonTimed,60000))castSpellBy(*f,f->guid,kLegionFlameNpcAura,true);
        });
    }
    void netherPortal() {
        float x,y;randomPoint(15.f,x,y);
        if(auto* portal=summon(toc::kNetherPortal,x,y,me().z,0.f,kLocalSummonTimed,15000)) {
            const uint64_t id=portal->guid;
            scheduler.schedule(8000,[this,id](LocalTaskContext&){
                auto* p=g.npc(id);if(!toc::alive(p))return;
                summon(toc::kMistress,p->x,p->y,p->z,p->orientation,kLocalSummonCorpseTimed,10000);
                osony::carriedDamageAround(*this,p->x,p->y,p->z,10.f,kNetherPortalCarried,32,6825,7175);
            });
        }
    }
    void infernalVolcano() {
        float x,y;randomPoint(15.f,x,y);
        if(auto* volcano=summon(toc::kInfernalVolcano,x,y,me().z,0.f,kLocalSummonTimed,18000)) {
            const uint64_t id=volcano->guid;
            for(uint32_t i=1;i<=3;++i)scheduler.schedule(5000*i,[this,id](LocalTaskContext&){
                auto* v=g.npc(id);if(!toc::alive(v))return;
                const float a=float(urand(0,359))*float(M_PI)/180.f;
                const float ix=v->x+std::cos(a)*15.f,iy=v->y+std::sin(a)*15.f;
                summon(toc::kFelInfernal,ix,iy,v->z,a,kLocalSummonCorpseTimed,10000);
                osony::carriedDamageAround(*this,ix,iy,v->z,10.f,kEruptionCarried,4,9263,9737);
            });
        }
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        painSpike();
        scheduler.update(diff);
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evFireball:doCastVictim(kFelFireball);events.repeat(urand(10000,15000));break;
                case evFelLightning:
                    if(auto* p=playerUnit(selectTarget(Select::Random,0,0.f,true,true)))osony::carriedDamage(*this,*p,kFelLightningCarried,12,7863,9137);
                    events.repeat(urand(10000,15000));
                    break;
                case evIncinerate:
                    if(const uint64_t t=selectTarget(Select::Random,0,0.f,true,true)){talk(kEmoteIncinerate,t);talk(kSayIncinerate);}
                    events.repeat(urand(20000,25000));
                    break;
                case evNetherPower:
                    doCastSelf(kNetherPower);netherStacks();events.delayEvents(5000);events.repeat(urand(25000,45000));
                    break;
                case evLegionFlame:
                    if(const uint64_t t=selectTarget(Select::Random,0,0.f,true,true)){talk(kEmoteLegionFlame,t);legionFlame(t);}
                    events.repeat(30000);
                    break;
                case evPortal:talk(kEmoteNetherPortal);talk(kSayMistress);netherPortal();events.reschedule(evVolcano,60000);break;
                case evVolcano:talk(kEmoteEruption);talk(kSayEruption);infernalVolcano();events.reschedule(evPortal,60000);break;
                default:break;
            }
            if(casting())return;
        }
        doMeleeAttackIfReady();
    }
};

// port 34815 npc_fel_infernal Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_lord_jaraxxus.cpp
// Felflame Infernal: attacks the nearest character within 200 yd (and the zone); Fel Streak at a random character within
// 44 yd at 7-20 s (30 s; 5 s without one): threat reset, 50000 threat on it, the morph 66493 and the streak. JustDied: despawn
// 10 s later; EnterEvadeMode: despawn.
// Deviation: Fel Streak 66494 (a refused charge with two triggered missiles) is carried: the infernal is set next to the
// character and 66519's damage (4388-4612 fire within 15 yd) is dealt there; the fire trail 66517 is not.
struct PortFelInfernal : LocalCreatureAI {
    enum : uint32_t { kFelStreakMorph=66493,kFelStreakImpact=66519 };
    enum : uint32_t { evFelStreak=1 };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        if(auto* t=toc::nearestPlayer(*this,me(),200.f)){attackStart(me(),t->guid);doZoneInCombat();}
        events.reset();events.schedule(evFelStreak,urand(7000,20000));
    }
    void justDied(uint64_t) override {self->npcDespawnPending=true;self->npcDespawnDelayMs=10000;}
    void enterEvadeMode() override {despawnOrUnsummon(me());}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            if(id==evFelStreak) {
                if(const uint64_t t=selectTarget(Select::Random,0,44.f,true)) {
                    resetAllThreat();addThreat(t,50000);castSpell(t,kFelStreakMorph,true);
                    float x,y,z;
                    if(unitPosition(t,x,y,z)){nearTeleportTo(x,y,z,me().orientation);osony::carriedDamageAround(*this,x,y,z,15.f,kFelStreakImpact,4,4388,4612);}
                    events.repeat(30000);
                } else events.repeat(5000);
            }
            if(casting())return;
        }
        doMeleeAttackIfReady();
    }
};

// port 34826 npc_mistress_of_pain Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_lord_jaraxxus.cpp
// Mistress of Pain: attacks the nearest character within 200 yd (and the zone); Shivan Slash at its victim at 10-20 s
// (15-25 s), Spinning Pain Spike at a random character within 140 yd at 22-30 s (25-30 s). 4.1900 Mistress' Kiss (heroic,
// refused: its area and aura scripts) is carried: at 10-15 s (25-35 s) on a random character using mana
// (spell_mistress_kiss_area), 15 s; each 0.5 s tick finding the character casting interrupts the cast and deals 66359's
// 8289-8713 shadow, ending the kiss (spell_toc25_mistress_kiss_aura). The school lockout is not applied.
// JustDied: despawn 10 s later; EnterEvadeMode: despawn.
// Deviations: the Mistress is a vehicle template (446) summoned as a plain creature (PORT_SUMMONED_VEHICLES), its seat never
// used; Spinning Pain Spike 66283 (a refused jump with a force cast, a periodic knockback ring and its missile) is not cast.
struct PortMistressOfPain : LocalCreatureAI {
    enum : uint32_t { kShivanSlash=66378 };
    enum : uint32_t { evShivanSlash=1, evMistressKiss=3 };
    uint64_t kissed=0;uint32_t kissMs=0,kissTickMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        if(auto* t=toc::nearestPlayer(*this,me(),200.f)){attackStart(me(),t->guid);doZoneInCombat();}
        events.reset();events.schedule(evShivanSlash,urand(10000,20000));
        kissed=0;kissMs=0;
        if(isHeroic())events.schedule(evMistressKiss,urand(10000,15000)); // 4.1900 IsHeroic(): EVENT_SPELL_MISTRESS_KISS
    }
    void kissTick(uint32_t diff) {
        if(!kissMs)return;
        auto* p=playerUnit(kissed);
        if(!p||p->dead){kissMs=0;return;}
        kissMs=kissMs>diff?kissMs-diff:0;
        if(kissTickMs>diff){kissTickMs-=diff;return;}
        kissTickMs+=500;
        if(p->castingSpellId) { // HasUnitState(UNIT_STATE_CASTING): 66359 and the aura's end
            clearCast(*p,LocalCastStatus::Interrupted);
            g.npcAuraDamage(me(),*p,66359,32,urand(8289,8713),players(),false);
            kissMs=0;
        }
    }
    void justDied(uint64_t) override {self->npcDespawnPending=true;self->npcDespawnDelayMs=10000;}
    void enterEvadeMode() override {despawnOrUnsummon(me());}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        kissTick(diff);
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            if(id==evShivanSlash){doCastVictim(kShivanSlash);events.repeat(urand(15000,25000));}
            if(id==evMistressKiss) {
                std::vector<LocalRealmPlayer*> mana;
                for(auto* p:toc::players(*this))if(!p->dead&&p->classId!=1&&p->classId!=4&&p->classId!=6)mana.push_back(p); // POWER_MANA users
                if(!mana.empty()){kissed=mana[urand(0,uint32_t(mana.size()-1))]->guid;kissMs=15000;kissTickMs=500;}
                events.repeat(urand(25000,35000));
            }
            if(casting())return;
        }
        doMeleeAttackIfReady();
    }
};

// ================================================================ the Faction Champions

// port 34441 npc_toc_shadow_priest Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_faction_champions.cpp
// port 34444 npc_toc_shaman Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_faction_champions.cpp
// port 34445 npc_toc_paladin Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_faction_champions.cpp
// port 34447 npc_toc_priest Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_faction_champions.cpp
// port 34448 npc_toc_hunter Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_faction_champions.cpp
// port 34449 npc_toc_mage Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_faction_champions.cpp
// port 34450 npc_toc_warlock Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_faction_champions.cpp
// port 34451 npc_toc_boomkin Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_faction_champions.cpp
// port 34453 npc_toc_warrior Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_faction_champions.cpp
// port 34454 npc_toc_rogue Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_faction_champions.cpp
// port 34455 npc_toc_enh_shaman Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_faction_champions.cpp
// port 34456 npc_toc_retro_paladin Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_faction_champions.cpp
// port 34458 npc_toc_dk Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_faction_champions.cpp
// port 34459 npc_toc_druid Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_faction_champions.cpp
// port 34460 npc_toc_boomkin Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_faction_champions.cpp
// port 34461 npc_toc_dk Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_faction_champions.cpp
// port 34463 npc_toc_enh_shaman Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_faction_champions.cpp
// port 34465 npc_toc_paladin Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_faction_champions.cpp
// port 34466 npc_toc_priest Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_faction_champions.cpp
// port 34467 npc_toc_hunter Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_faction_champions.cpp
// port 34468 npc_toc_mage Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_faction_champions.cpp
// port 34469 npc_toc_druid Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_faction_champions.cpp
// port 34470 npc_toc_shaman Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_faction_champions.cpp
// port 34471 npc_toc_retro_paladin Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_faction_champions.cpp
// port 34472 npc_toc_rogue Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_faction_champions.cpp
// port 34473 npc_toc_shadow_priest Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_faction_champions.cpp
// port 34474 npc_toc_warlock Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_faction_champions.cpp
// port 34475 npc_toc_warrior Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_faction_champions.cpp
// port 35465 npc_toc_pet_warlock Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_faction_champions.cpp
// port 35610 npc_toc_pet_hunter Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_faction_champions.cpp
// the Faction Champions (boss_faction_championsAI and its sixteen class AIs). Engage: SetInCombatWithZone,
// SetData(TYPE_FACTION_CHAMPIONS_START); JustDied (not a pet): SetData(TYPE_FACTION_CHAMPIONS, DONE); KilledUnit:
// SetData(TYPE_FACTION_CHAMPIONS_PLAYER_DIED); EnterEvadeMode: SetData(TYPE_FAILED). Mana and energy topped up by a third
// every 4 s / 1 s. Each class AI's EventMap is a table here (kRows): the spell, the target its event picks (the victim, the
// friendly creature within range missing the buff that lost the most health, a random target within range, the farthest
// target, the highest or lowest threat target, a mana-using enemy within range, itself, none), the first timer, the repeat
// after a cast, the repeat when its condition fails (health below a percentage, at least N enemies within a range, the victim
// within a distance band, a mana user in range) and the 1.5 s global cooldown after every cast (EventMapGCD). The
// warlock's Felhunter and the hunter's Cat (DoSummon at the start) are summoned by their ports. Shadowform (16592) and Seal
// of Command (66004) are cast at the reset.
// Deviations:
//  * RecalculateThreat (the threat list rebuilt every 9 s from distance, health and armor) is not kept: the champions use the
//    ordinary threat list. AttackStartCaster (the casters' 18.5 yd stand-off) is not kept: casters chase like melee.
//  * The anti-AoE aura (68595) is not cast. 4.1900 IsCCed's heroic PvP Trinket (65547) is: a champion a control holds breaks
//    it (the controls end) and the trinket waits its 2 min cooldown.
//  * Spells the generator refuses are not cast (their events still run their timers): Lifebloom 66093 (spell script),
//    Barkskin 65860 (proc), Divine Shield / Bubble 66010 (spell link), Psychic Horror 65545, Hellfire 65816, Unstable
//    Affliction 65812 (spell script), Arcane Blast 65791, Blink 65793, Deterrence 65871, Disengage 65870, Frost Trap 65880
//    (a summoned object), Wyvern Sting 65877, Faerie Fire 65863, Force of Nature 65861, Intimidating Shout 65930, Disarm
//    65935, Shattering Throw 65940, Retaliation 65932 (spell script), Chains of Ice 66020, Icy Touch 66021, Cloak of Shadows
//    65961, Blade Flurry 65956 (spell script), the three totems 65989/65990/65992 (summons), Avenging Wrath 66011, Summon
//    Felhunter 67514 and Call Pet 67777 (summons: the pets are summoned directly). Death Grip's pull (49575) is not kept.
struct PortTocChampion : LocalCreatureAI {
    enum : uint8_t { tVictim=0,tFriendly,tRandom,tMaxDist,tMaxThreat,tMinThreat,tCaster,tSelf,tAoe };
    enum : uint8_t { cNone=0,cHpBelow,cEnemies,cHpBelowEnemies,cVictimMax,cVictimBand,cVictimMin,cCasterIn };
    enum : uint8_t { aiMelee=0,aiRanged,aiHealer,aiPet };
    struct Row { uint32_t spell; uint8_t target; float range; uint32_t initMin,initMax,repMin,repMax,failRep; uint8_t cond; float a,b; bool gcd; };
    struct Timer { const Row* row; uint32_t ms; };
    std::vector<Timer> timers;
    uint8_t aiType=aiMelee;
    uint32_t powerMs=1000,petMs=0,petEntry=0,trinketMs=0;
    bool started=false;
    using LocalCreatureAI::LocalCreatureAI;
    static uint8_t classOf(uint32_t e) {
        switch(e) {
            case 34469:case 34459:return 0;  // druid (restoration)
            case 34470:case 34444:return 1;  // shaman (restoration)
            case 34465:case 34445:return 2;  // paladin (holy)
            case 34466:case 34447:return 3;  // priest (discipline)
            case 34473:case 34441:return 4;  // shadow priest
            case 34474:case 34450:return 5;  // warlock
            case 34468:case 34449:return 6;  // mage
            case 34467:case 34448:return 7;  // hunter
            case 34460:case 34451:return 8;  // boomkin
            case 34475:case 34453:return 9;  // warrior
            case 34461:case 34458:return 10; // death knight
            case 34472:case 34454:return 11; // rogue
            case 34463:case 34455:return 12; // enhancement shaman
            case 34471:case 34456:return 13; // retribution paladin
            case 35465:return 14;            // warlock pet
            default:return 15;               // hunter pet
        }
    }
    static std::pair<const Row*,size_t> rows(uint8_t cls) {
        static constexpr Row kDruid[]={
            {66066,tFriendly,40,5000,15000,10000,15000,0,cNone,0,0,true},{66067,tFriendly,40,5000,15000,10000,15000,0,cNone,0,0,true},
            {66065,tFriendly,40,5000,15000,10000,15000,0,cNone,0,0,true},{66068,tFriendly,30,5000,15000,10000,15000,0,cNone,0,0,true},
            {66086,tSelf,0,25000,40000,120000,180000,0,cNone,0,0,true},{66071,tSelf,0,5000,15000,60000,60000,0,cNone,0,0,true}};
        static constexpr Row kShaman[]={
            {66055,tFriendly,40,3000,10000,10000,15000,0,cNone,0,0,true},{66053,tFriendly,40,3000,10000,10000,15000,0,cNone,0,0,true},
            {66056,tFriendly,40,10000,15000,10000,15000,0,cNone,0,0,true},{0,tAoe,0,25000,40000,600000,600000,0,cNone,0,0,true},
            {66054,tRandom,20,3000,10000,45000,45000,0,cNone,0,0,true},{66063,tFriendly,40,15000,25000,10000,15000,0,cNone,0,0,true},
            {65973,tVictim,0,3000,10000,5000,10000,0,cNone,0,0,true}};
        static constexpr Row kPaladin[]={
            {68757,tFriendly,30,10000,15000,25000,25000,0,cNone,0,0,true},{66116,tFriendly,40,10000,15000,10000,15000,0,cNone,0,0,true},
            {66113,tFriendly,40,3000,10000,10000,15000,0,cNone,0,0,true},{66112,tFriendly,40,5000,15000,10000,15000,0,cNone,0,0,true},
            {66114,tFriendly,40,3000,10000,10000,15000,0,cNone,0,0,true},{66009,tFriendly,40,20000,35000,300000,300000,10000,cNone,0,0,true},
            {66613,tMaxDist,15,10000,20000,40000,40000,10000,cNone,0,0,true}};
        static constexpr Row kPriest[]={
            {66177,tFriendly,40,3000,10000,10000,15000,0,cNone,0,0,true},{66099,tFriendly,40,3000,10000,10000,15000,0,cNone,0,0,true},
            {66104,tFriendly,40,3000,10000,10000,15000,0,cNone,0,0,true},{65546,tFriendly,40,3000,10000,10000,15000,0,cNone,0,0,true},
            {66100,tCaster,30,3000,10000,10000,15000,6000,cCasterIn,30,0,true},{65543,tAoe,0,10000,10000,30000,30000,6000,cHpBelowEnemies,50,8,true}};
        static constexpr Row kShadowPriest[]={
            {65542,tCaster,30,3000,10000,45000,45000,6000,cCasterIn,30,0,true},{65490,tVictim,0,3000,10000,10000,15000,0,cNone,0,0,true},
            {65541,tVictim,0,3000,10000,10000,15000,0,cNone,0,0,true},{65488,tVictim,0,3000,10000,10000,15000,0,cNone,0,0,true},
            {65492,tVictim,0,3000,10000,10000,15000,0,cNone,0,0,true},{65544,tSelf,0,10000,10000,180000,180000,6000,cHpBelow,25,0,true},
            {65546,tFriendly,40,5000,10000,10000,15000,0,cNone,0,0,true},{65543,tAoe,0,10000,10000,30000,30000,6000,cEnemies,8,3,true}};
        static constexpr Row kWarlock[]={
            {65810,tVictim,0,3000,10000,10000,20000,0,cNone,0,0,true},{65814,tVictim,0,3000,10000,10000,20000,0,cNone,0,0,true},
            {65815,tVictim,0,3000,10000,10000,20000,0,cNone,0,0,true},{65809,tRandom,20,3000,10000,10000,15000,0,cNone,0,0,true},
            {65819,tVictim,0,3000,10000,5000,15000,0,cNone,0,0,true},{65821,tVictim,0,3000,10000,5000,15000,0,cNone,0,0,true}};
        static constexpr Row kMage[]={
            {65799,tVictim,0,3000,10000,5000,15000,0,cNone,0,0,true},{65800,tAoe,0,3000,10000,6000,6000,6000,cEnemies,9,3,true},
            {65790,tCaster,30,10000,20000,24000,24000,6000,cCasterIn,30,0,true},{65807,tVictim,0,3000,10000,5000,15000,0,cNone,0,0,true},
            {65792,tAoe,0,10000,10000,15000,15000,6000,cHpBelowEnemies,50,10,true},
            {65802,tSelf,0,10000,10000,300000,300000,6000,cHpBelow,25,0,true},{65801,tRandom,30,5000,10000,15000,15000,0,cNone,0,0,true}};
        static constexpr Row kHunter[]={
            {65883,tVictim,0,3000,10000,5000,15000,0,cNone,0,0,true},{65866,tVictim,0,3000,10000,5000,15000,0,cNone,0,0,true},
            {65867,tVictim,0,3000,10000,5000,15000,0,cNone,0,0,true},{66207,tVictim,0,10000,10000,8000,8000,0,cVictimMax,5,0,true}};
        static constexpr Row kBoomkin[]={
            {65862,tVictim,0,3000,10000,5000,15000,0,cNone,0,0,true},{65856,tVictim,0,3000,10000,5000,15000,0,cNone,0,0,true},
            {65854,tVictim,0,3000,10000,5000,15000,0,cNone,0,0,true},{65855,tVictim,0,3000,10000,5000,15000,0,cNone,0,0,true},
            {65857,tRandom,30,3000,10000,10000,15000,0,cNone,0,0,true},{65859,tMaxDist,30,10000,15000,25000,40000,0,cNone,0,0,true}};
        static constexpr Row kWarrior[]={
            {65947,tSelf,0,20000,20000,90000,90000,5000,cEnemies,8,3,false},{65926,tVictim,0,5000,10000,6000,8000,0,cNone,0,0,false},
            {68764,tVictim,0,3000,3000,10000,10000,5000,cVictimBand,8,25,false},{65924,tVictim,0,5000,10000,10000,15000,5000,cVictimMax,5,0,false},
            {65936,tVictim,0,5000,10000,10000,15000,5000,cVictimMax,5,0,false}};
        static constexpr Row kDeathKnight[]={
            {66019,tVictim,0,3000,10000,5000,8000,5000,cVictimMax,30,0,false},{66017,tVictim,0,0,0,35000,35000,5000,cVictimBand,12,30,false},
            {66047,tVictim,0,3000,10000,6000,10000,5000,cVictimMax,5,0,false},{66023,tSelf,0,10000,10000,60000,60000,6000,cHpBelow,50,0,false},
            {66018,tVictim,0,20000,30000,120000,120000,5000,cCasterIn,30,0,false}};
        static constexpr Row kRogue[]={
            {65955,tVictim,0,10000,10000,6000,10000,5000,cEnemies,10,3,false},{65960,tMinThreat,20,10000,15000,120000,120000,5000,cNone,0,0,false},
            {66178,tVictim,0,15000,25000,30000,30000,5000,cVictimBand,10,40,false},{65954,tVictim,0,3000,5000,5000,5000,5000,cVictimMax,5,0,false},
            {65957,tVictim,0,20000,25000,15000,25000,5000,cVictimMax,5,0,false}};
        static constexpr Row kEnhShaman[]={
            {65973,tMaxThreat,25,3000,10000,6000,8000,5000,cNone,0,0,false},{65974,tMaxThreat,5,3000,10000,6000,8000,5000,cNone,0,0,false},
            {65970,tMaxThreat,5,3000,10000,8000,9000,5000,cNone,0,0,false},{0,tAoe,0,25000,40000,600000,600000,0,cNone,0,0,false}};
        static constexpr Row kRetPaladin[]={
            {66003,tMaxThreat,5,3000,10000,6000,8000,5000,cNone,0,0,false},{66006,tAoe,0,3000,10000,10000,15000,5000,cEnemies,5,3,false},
            {66007,tMaxThreat,15,15000,25000,40000,40000,5000,cNone,0,0,false},{66009,tFriendly,30,25000,40000,300000,300000,5000,cNone,0,0,false},
            {66005,tMaxThreat,20,3000,10000,10000,15000,5000,cNone,0,0,false},{66008,tMinThreat,20,10000,15000,60000,60000,5000,cNone,0,0,false}};
        static constexpr Row kPetWarlock[]={
            {67518,tVictim,0,5000,15000,8000,15000,0,cNone,0,0,false},{67519,tVictim,0,5000,15000,24000,24000,0,cNone,0,0,false}};
        static constexpr Row kPetHunter[]={{67793,tVictim,0,5000,15000,8000,15000,0,cNone,0,0,false}};
        switch(cls) {
            case 0:return {kDruid,std::size(kDruid)}; case 1:return {kShaman,std::size(kShaman)};
            case 2:return {kPaladin,std::size(kPaladin)}; case 3:return {kPriest,std::size(kPriest)};
            case 4:return {kShadowPriest,std::size(kShadowPriest)}; case 5:return {kWarlock,std::size(kWarlock)};
            case 6:return {kMage,std::size(kMage)}; case 7:return {kHunter,std::size(kHunter)};
            case 8:return {kBoomkin,std::size(kBoomkin)}; case 9:return {kWarrior,std::size(kWarrior)};
            case 10:return {kDeathKnight,std::size(kDeathKnight)}; case 11:return {kRogue,std::size(kRogue)};
            case 12:return {kEnhShaman,std::size(kEnhShaman)}; case 13:return {kRetPaladin,std::size(kRetPaladin)};
            case 14:return {kPetWarlock,std::size(kPetWarlock)}; default:return {kPetHunter,std::size(kPetHunter)};
        }
    }
    void reset() override {
        const uint8_t cls=classOf(entry);
        aiType=cls<=3?aiHealer:(cls<=8?aiRanged:(cls<=13?aiMelee:aiPet));
        setReactState(0);
        timers.clear();
        const auto [r,n]=rows(cls);
        for(size_t i=0;i<n;++i)timers.push_back({&r[i],urand(r[i].initMin,r[i].initMax)});
        petEntry=cls==5?toc::kPetWarlock:(cls==7?toc::kPetHunter:0u);petMs=petEntry?1u:0u;
        if(cls==4)doCastSelf(16592,true);  // Shadowform
        if(cls==13)doCastSelf(66004,true); // Seal of Command
        started=false;
    }
    void justEngagedWith(uint64_t) override {
        setInCombatWithZone();
        if(aiType!=aiPet)toc::setData(*this,toc::kTypeFactionChampionsStart,0);
    }
    void justDied(uint64_t) override {if(aiType!=aiPet)toc::setData(*this,toc::kTypeFactionChampions,toc::kDone);}
    void killedUnit(uint64_t v) override {if(playerUnit(v))toc::setData(*this,toc::kTypeFactionChampionsPlayerDied,1);}
    void enterEvadeMode() override {toc::setData(*this,toc::kTypeFailed,0);}
    uint32_t enemiesInRange(float d) {
        uint32_t n=0;
        for(const auto& e:self->threat)if(e.guid){float x,y,z;if(unitPosition(e.guid,x,y,z)&&distance2(self->x,self->y,0.f,x,y,0.f)<d*d)++n;}
        return n;
    }
    /// SelectEnemyCaster(false, range): a mana-using enemy on the threat list within the range.
    uint64_t enemyCaster(float range) {
        // getPowerType() == POWER_MANA: paladin, hunter, priest, shaman, mage, warlock, druid (classes 2, 3, 5, 7, 8, 9, 11).
        const auto manaUser=[](uint8_t c){return c==2||c==3||c==5||c==7||c==8||c==9||c==11;};
        for(const auto& e:self->threat)if(auto* p=playerUnit(e.guid);p&&!p->dead&&manaUser(p->classId)&&withinDist(p->guid,range))return p->guid;
        return 0;
    }
    float victimDist2d() {float x,y,z;if(!unitPosition(victim(),x,y,z))return 1e9f;return std::sqrt(distance2(self->x,self->y,0.f,x,y,0.f));}
    bool condition(const Row& r) {
        switch(r.cond) {
            case cHpBelow:return healthBelowPct(uint32_t(r.a));
            case cEnemies:return enemiesInRange(r.a)>=uint32_t(r.b);
            case cHpBelowEnemies:return healthBelowPct(uint32_t(r.a))&&enemiesInRange(r.b)>=3;
            case cVictimMax:return victim()&&victimDist2d()<=r.a;
            case cVictimBand:return victim()&&victimDist2d()>r.a&&victimDist2d()<r.b;
            case cVictimMin:return victim()&&victimDist2d()>=r.a;
            case cCasterIn:return enemyCaster(r.a)!=0;
            default:return true;
        }
    }
    uint64_t pick(const Row& r) {
        switch(r.target) {
            case tVictim:return victim();
            case tFriendly: {
                const auto list=doFindFriendlyMissingBuff(r.range,r.spell);
                LocalRealmNpc* best=nullptr;uint32_t lost=0;
                for(auto* m:list){const uint32_t l=m->maxHealth-m->health;if(!best||l>lost){best=m;lost=l;}}
                return best?best->guid:0;
            }
            case tRandom:return selectTarget(Select::Random,0,r.range,true);
            case tMaxDist:return selectTarget(Select::MaxDistance,0,r.range,true);
            case tMaxThreat:return selectTarget(Select::MaxThreat,0,r.range,true);
            case tMinThreat:return selectTarget(Select::MinThreat,0,r.range,true);
            case tCaster:return r.spell==66018?victim():enemyCaster(r.range);
            case tSelf:return guid;
            default:return 0;
        }
    }
    /// Heroism (Alliance restoration shaman) or Bloodlust: the EVENT_SPELL_HEROISM_OR_BLOODLUST rows (spell 0).
    uint32_t spellOf(const Row& r){return r.spell?r.spell:(entry==34470?65983u:65980u);}
    void updateAI(uint32_t diff) override {
        if(petMs){if(petMs<=diff){petMs=0;doSpawnCreature(petEntry,0,0,0,me().orientation,kLocalSummonCorpseTimed,10000);}else petMs-=diff;}
        if(!updateVictim())return;
        if(trinketMs)trinketMs=trinketMs>diff?trinketMs-diff:0;
        if(isHeroic()&&!trinketMs&&lostControl()){trinketEscape(65547);trinketMs=120000;} // 4.1900 IsCCed: SPELL_PVP_TRINKET off cooldown
        // boss_faction_championsAI::UpdateAI: a third of the mana every 4 s, of the energy every 1 s.
        if(powerMs<=diff){if(self->npcMaxMana)self->npcMana=std::min(self->npcMaxMana,self->npcMana+self->npcMaxMana/3);powerMs=4000;}else powerMs-=diff;
        for(auto& t:timers)t.ms=t.ms>diff?t.ms-diff:0;
        if(casting())return;
        for(auto& t:timers) {
            if(t.ms)continue;
            const Row& r=*t.row;
            bool cast=false;
            if(condition(r)) {
                const uint64_t target=pick(r);
                if(r.target==tAoe)cast=castSpell(0,spellOf(r),r.spell==0);
                else if(target)cast=castSpell(target,spellOf(r));
                t.ms=urand(r.repMin,r.repMax);
                if(!target&&r.target!=tAoe&&r.failRep)t.ms=r.failRep;
            } else t.ms=r.failRep?r.failRep:urand(r.repMin,r.repMax);
            if(cast&&r.gcd)for(auto& o:timers)if(o.ms<1500)o.ms=1500; // EventMapGCD(events, 1500ms)
            if(casting())return;
        }
        doMeleeAttackIfReady();
    }
};

// ================================================================ the Twin Val'kyr

// port 34497 boss_fjola Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_twin_valkyr.cpp
// port 34496 boss_eydis Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_twin_valkyr.cpp
// Fjola Lightbane and Eydis Darkbane (boss_twin_valkyrAI; "Fjola controls the whole fight"). Each summons its two
// essences (Light at LOC_LIGHTESS_1/2, Dark at LOC_DARKESS_1/2). Engage: the zone, the sister engaged, the aggro line, Light /
// Dark Surge. Fjola: Berserk at 10 min (6 min heroic, 4.1871; both, with their lines), the Concentrated balls at 10-15 s (4, 8 s later 4, 8 s later
// 24, 15 s later again, alternating dark and light, on the 47 yd circle round the centre), the special at 45 s (45 s): a
// random one of the four not yet used - Light Vortex (hers), Dark Vortex (Eydis's), Light Pact (her shield and Twin Pact, Twin
// Power on Eydis) or Dark Pact (Eydis's shield and Twin Pact, Twin Power on her) - with their emotes and lines. Both: Twin Spike
// at their victim at 5-8 s (7-10 s). Shared health: Fjola takes the health Eydis lost since the last update and both are set
// to it (UpdateSharedHealth). JustDied: the essences' auras cleared, the death line, SetData(TYPE_VALKYR, DONE), the sister
// killed. KilledUnit: both say their kill line. DoAction(-1): summons despawned.
// The essences. npc_essence_of_twin's OnGossipHello gives the character Light or Dark Essence (65686 / 65684), whose absorb
// (spell_valkyr_essence_aura) takes the damage of its own colour and stacks Powering Up. The essence auras are refused by
// the generator (their aura script), so the essence each character chose is kept here (essence by character): the surges,
// vortexes and Unleashed balls below skip a character of their own colour.
// Deviations:
//  * Light Surge 65766 / Dark Surge 65768 (refused periodic triggers) are carried as their 65767 / 65769: 1500 fire / shadow
//    every 2 s on every character not of the twin's colour.
//  * Light Vortex 66046 / Dark Vortex 66058: cast for their 8 s cast bar is not possible without their damage, so they are
//    carried: after 8 s, five ticks 1 s apart of 66048 / 66059 (5850-6150 fire / shadow) on every character not of that colour.
//  * Light Shield 65858 / Dark Shield 65874 (refused 175000 absorbs) are carried as an absorb in the twin's damage taken for
//    16 s; their mechanic immunity is not. Twin Pact 65876 / 65875 (the 15 s heal cast) is cast.
//  * Twin Spike 66075 / 66069 (refused: a proc definition) is not cast.
//  * 4.1899 heroic Touch of Light / Darkness (IsHeroic: EVENT_SPELL_TOUCH at 10-25 s; then 45-50 s, else retried 10 s later)
//    at a random character of the other essence that neither twin tanks; the touch (spell_valkyr_touch_aura) is carried: for
//    its 20 s, every 2 s each living character not of the twin's own essence takes urand(2925, 3075) x (GetDifficulty() - 1)
//    fire (Light) / shadow (Dark).
//  * Powering Up (67590), Empowered Light / Darkness and Surge of Speed from the essences' absorb are not kept; the essences'
//    damage bonus against the other twin is not reproduced. Flying is not shown.
struct PortTwinValkyr : LocalBossAI {
    enum : uint32_t { kBerserk=64238,kTwinPower=65916,kLightPact=65876,kDarkPact=65875,kLightSurgeTick=65767,kDarkSurgeTick=65769,
                      kLightVortexTick=66048,kDarkVortexTick=66059 };
    enum : uint8_t { kSayAggro=0,kSayLight=1,kSayNight=2,kEmoteVortex=3,kEmoteTwinPact=4,kSayTwinPact=5,kSayKill=6,kSayBerserk=7,kSayDeath=8 };
    enum : uint32_t { evBerserk=1,evBalls1,evBalls2,evBalls3,evSpike,evSpecial,evTouch };
    struct Touch { uint32_t ticks,tickMs; };
    std::vector<Touch> touches; // 4.1899 the running touches of this twin
    static constexpr uint8_t kLight=1,kDark=2;
    int32_t lastSynchroHp=-1;
    uint8_t specialMask=0;
    uint32_t surgeMs=2000,shieldAbsorb=0,shieldMs=0;
    bool essencesSummoned=false;
    std::map<uint64_t,uint8_t> essence; // Fjola's: the essence each character took
    using LocalBossAI::LocalBossAI;
    bool fjola() const {return entry==toc::kLightbane;}
    uint8_t colour() const {return fjola()?kLight:kDark;}
    LocalRealmNpc* sister(){return toc::creature(*this,fjola()?toc::kDarkbane:toc::kLightbane);}
    PortTwinValkyr* sisterAI(){auto* s=sister();return s?dynamic_cast<PortTwinValkyr*>(g.bindAI(*s,players())):nullptr;}
    PortTwinValkyr* controller(){if(fjola())return this;return sisterAI();}
    /// The essence a character took (kept by Fjola's port).
    uint8_t essenceOf(uint64_t p){auto* c=controller();if(!c)return 0;const auto it=c->essence.find(p);return it==c->essence.end()?0:it->second;}
    void reset() override {
        if(!essencesSummoned) {
            essencesSummoned=true;
            const auto& a=fjola()?toc::kLocLightEss1:toc::kLocDarkEss1;const auto& b=fjola()?toc::kLocLightEss2:toc::kLocDarkEss2;
            const uint32_t e=fjola()?toc::kLightEssence:toc::kDarkEssence;
            summon(e,a.x,a.y,a.z,a.o,kLocalSummonManual,0);summon(e,b.x,b.y,b.z,b.o,kLocalSummonManual,0);
        }
        setReactState(0);lastSynchroHp=int32_t(me().maxHealth);specialMask=0;
        events.reset();scheduler.cancelAll();
        if(fjola()){events.reschedule(evBerserk,isHeroic()?360000:600000);events.reschedule(evBalls1,urand(10000,15000));events.reschedule(evSpecial,45000);} // 4.1871 Berserk IsHeroic() ? 6min : 10min
        events.reschedule(evSpike,urand(5000,8000));
        touches.clear();
        if(isHeroic())events.reschedule(evTouch,urand(10000,25000)); // 4.1899 IsHeroic(): EVENT_SPELL_TOUCH
    }
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);}
    void doAction(int32_t a) override {
        if(a==-1){despawnSummons();if(fjola())essence.clear();}
        else if(a==-3)doCastSelf(kTwinPower,true);
    }
    void justEngagedWith(uint64_t) override {
        doZoneInCombat();
        if(auto* s=sister();s&&!creatureEngaged(*s))if(auto* t=toc::nearestPlayer(*this,*s,200.f))attackStart(*s,t->guid);
        talk(kSayAggro);surgeMs=2000;
    }
    void killedUnit(uint64_t v) override {if(playerUnit(v)){talk(kSayKill);if(auto* s=sister())talkBy(*s,kSayKill);}}
    void justDied(uint64_t) override {
        doAction(-1);talk(kSayDeath);
        toc::setData(*this,toc::kTypeValkyr,toc::kDone);
        if(auto* s=sister();s&&!s->dead){s->health=1;g.npcKillSelf(*s,players());}
    }
    void enterEvadeMode() override {toc::setData(*this,toc::kTypeFailed,0);}
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        if(shieldMs&&shieldAbsorb){const uint32_t a=std::min(shieldAbsorb,damage);shieldAbsorb-=a;damage-=a;}
        LocalBossAI::damageTaken(attacker,damage);
    }
    /// UpdateSharedHealth (Fjola): the health Eydis lost since the last update taken from Fjola, both set to it.
    void updateSharedHealth() {
        if(!fjola())return;
        auto* s=sister();auto* sa=sisterAI();
        if(!s||!sa||s->dead||me().dead)return;
        if(sa->lastSynchroHp<0)sa->lastSynchroHp=int32_t(s->maxHealth);
        const int32_t d=sa->lastSynchroHp-int32_t(s->health);
        int32_t nh=int32_t(me().health)-d;if(nh<=0)nh=1;
        me().health=uint32_t(nh);s->health=me().health;sa->lastSynchroHp=int32_t(s->health);
    }
    /// The characters not of a colour.
    std::vector<LocalRealmPlayer*> notOf(uint8_t c){std::vector<LocalRealmPlayer*> out;for(auto* p:toc::players(*this))if(essenceOf(p->guid)!=c)out.push_back(p);return out;}
    void vortex(bool light) {
        auto* caster=light?&me():sister();if(!caster)return;
        for(uint32_t i=0;i<5;++i)scheduler.schedule(8000+1000*i,[this,light](LocalTaskContext&){
            for(auto* p:notOf(light?kLight:kDark))osony::carriedDamage(*this,*p,light?kLightVortexTick:kDarkVortexTick,light?4:32,5850,6150);
        });
    }
    void pact(PortTwinValkyr& who,LocalRealmNpc& whoNpc) {
        who.shieldAbsorb=175000;who.shieldMs=16000;
        castSpellBy(whoNpc,whoNpc.guid,who.fjola()?kLightPact:kDarkPact);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        updateSharedHealth();
        if(shieldMs){shieldMs=shieldMs>diff?shieldMs-diff:0;if(!shieldMs)shieldAbsorb=0;}
        if(surgeMs<=diff) {
            surgeMs=2000;
            for(auto* p:notOf(colour()))osony::carriedDamage(*this,*p,fjola()?kLightSurgeTick:kDarkSurgeTick,fjola()?4:32,1500,1500);
        } else surgeMs-=diff;
        for(auto& t:touches) { // 4.1899 spell_valkyr_touch_aura
            if(t.tickMs>diff){t.tickMs-=diff;continue;}
            t.tickMs=2000;--t.ticks;
            const uint32_t factor=spawnMode()>=1?uint32_t(spawnMode())-1u:0u; // GetDifficulty() - 1: 10H 1, 25H 2
            if(factor)for(auto* p:toc::players(*this))if(essenceOf(p->guid)!=colour())osony::carriedDamage(*this,*p,fjola()?65950:66001,fjola()?4:32,2925*factor,3075*factor);
        }
        std::erase_if(touches,[](const Touch& t){return !t.ticks;});
        scheduler.update(diff);
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evTouch: {
                    // a character of the other essence that neither twin tanks (plr->HasAura(essenceId))
                    std::vector<LocalRealmPlayer*> picks;
                    auto* sis=sister();
                    for(auto* p:toc::players(*this)) {
                        const uint8_t e=essenceOf(p->guid);
                        if(e&&e!=colour()&&p->guid!=victim()&&(!sis||sis->targetGuid!=p->guid))picks.push_back(p);
                    }
                    if(!picks.empty()){touches.push_back({10,2000});events.repeat(urand(45000,50000));}
                    else events.repeat(10000);
                    break;
                }
                case evBerserk:
                    doCastSelf(kBerserk,true);talk(kSayBerserk);
                    if(auto* s=sister()){castSpellBy(*s,s->guid,kBerserk,true);talkBy(*s,kSayBerserk);}
                    break;
                case evBalls1:case evBalls2:case evBalls3: {
                    const uint32_t count=isHeroic()?(id==evBalls3?36u:6u):(id==evBalls3?24u:4u); // 4.1895 IsHeroic() ? 36 / 6 : 24 / 4
                    for(uint32_t i=0;i<count;++i) {
                        float x,y;toc::around(toc::kLocCenter,float(urand(0,359))*float(M_PI)/180.f,47.f,x,y);
                        summon((i%2)?toc::kConcentratedDark:toc::kConcentratedLight,x,y,toc::kLocCenter.z+1.5f,0.f,kLocalSummonCorpseTimed,1500);
                    }
                    events.reschedule(id==evBalls1?evBalls2:(id==evBalls2?evBalls3:evBalls1),id==evBalls3?15000:8000);
                    break;
                }
                case evSpike:events.repeat(urand(7000,10000));break; // Twin Spike: refused, not cast
                case evSpecial: {
                    uint8_t s;
                    do s=uint8_t(urand(0,3)); while((specialMask&(1u<<s))&&(specialMask&0xF)!=0xF);
                    specialMask|=uint8_t(1u<<s);
                    auto* sis=sister();auto* sa=sisterAI();
                    switch(s) {
                        case 0:talk(kEmoteVortex);talk(kSayLight);if(sis)talkBy(*sis,kSayLight);vortex(true);break;
                        case 1:if(sis){talkBy(*sis,kEmoteVortex);talkBy(*sis,kSayNight);talk(kSayNight);vortex(false);}break;
                        case 2:talk(kEmoteTwinPact);talk(kSayTwinPact);if(sis){talkBy(*sis,kSayTwinPact);doActionOf(*sis,-3);}pact(*this,me());break;
                        case 3:if(sis&&sa){talkBy(*sis,kEmoteTwinPact);talkBy(*sis,kSayTwinPact);talk(kSayTwinPact);pact(*sa,*sis);doAction(-3);}break;
                        default:break;
                    }
                    if((specialMask&0xF)==0xF)specialMask=0;
                    events.repeat(45000);
                    break;
                }
                default:break;
            }
            if(casting())return;
        }
        doMeleeAttackIfReady();
    }
};

// port 34567 npc_essence_of_twin Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_twin_valkyr.cpp
// port 34568 npc_essence_of_twin Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_twin_valkyr.cpp
// Dark / Light Essence: OnGossipHello takes the other essence (and its touch) off the character and gives it this one,
// then closes the gossip. Deviation: Light Essence 65686 / Dark Essence 65684 are refused (their absorb's aura script): the
// choice is kept by Fjola's port (PortTwinValkyr::essence) and read by the twins' carried damage; no aura is shown.
struct PortEssenceOfTwin : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    bool gossipHello(uint64_t player) override {
        auto* p=playerUnit(player);if(!p)return true;
        if(auto* f=toc::creature(*this,toc::kLightbane))if(auto* ai=dynamic_cast<PortTwinValkyr*>(g.bindAI(*f,players())))
            ai->essence[player]=entry==toc::kLightEssence?PortTwinValkyr::kLight:PortTwinValkyr::kDark;
        g.gossipClose(*p);
        return true;
    }
};

// port 34628 npc_concentrated_ball Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_twin_valkyr.cpp
// port 34630 npc_concentrated_ball Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_twin_valkyr.cpp
// Concentrated Darkness / Light: passive, moving from point to point on the 47 yd circle round the centre (despawning
// at a point two times in three); its periodic dummy (100101, spell_valkyr_ball_periodic_dummy_aura) bursts it when a character
// comes within 2.75 yd: Unleashed Light / Dark, then gone 1.5 s later.
// Deviations: the custom periodic dummy 100101 is a 0.5 s check in the port; Unleashed Light 65795 / Dark 65808 (refused: a
// power-burn force cast) are carried as their damage (7800-8200 fire / shadow within 6 yd) on the characters not of the ball's
// colour; a character of its colour (who would collect it into Powering Up) takes none. Flying is not shown.
struct PortConcentratedBall : LocalCreatureAI {
    enum : uint32_t { kUnleashedLight=65795,kUnleashedDark=65808,kPointNext=0 };
    bool despawning=false;uint32_t checkMs=500;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(0);moveNext();}
    void doAction(int32_t a) override {if(a==1)despawning=true;}
    void moveNext() {
        float x,y;toc::around(toc::kLocCenter,float(urand(0,359))*float(M_PI)/180.f,47.f,x,y);
        g.npcMovePoint(me(),kPointNext,x,y,me().z);
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||id!=kPointNext||despawning)return;
        if(urand(0,2))despawnOrUnsummon(me());else moveNext();
    }
    void updateAI(uint32_t diff) override {
        if(despawning)return;
        if(checkMs>diff){checkMs-=diff;return;}
        checkMs=500;
        const bool light=entry==toc::kConcentratedLight;
        for(auto* p:toc::players(*this)) {
            if(distance2(p->x,p->y,0.f,me().x,me().y,0.f)>2.75f*2.75f)continue;
            despawning=true;stopMoving();
            PortTwinValkyr* c=nullptr;
            if(auto* f=toc::creature(*this,toc::kLightbane))c=dynamic_cast<PortTwinValkyr*>(g.bindAI(*f,players()));
            for(auto* q:toc::players(*this)) {
                if(distance2(q->x,q->y,q->z,me().x,me().y,me().z)>6.f*6.f)continue;
                const uint8_t e=c?c->essenceOf(q->guid):0;
                if(e==(light?PortTwinValkyr::kLight:PortTwinValkyr::kDark))continue;
                osony::carriedDamage(*this,*q,light?kUnleashedLight:kUnleashedDark,light?4:32,7800,8200);
            }
            self->npcHidden=true;self->npcDespawnPending=true;self->npcDespawnDelayMs=1500;
            break;
        }
    }
};

// ================================================================ Anub'arak

// port 34564 boss_anubarak_trial Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_anubarak_trial.cpp
// Anub'arak. Reset: submerged and not attackable, ten passive Swarm Scarabs wandering within 40 yd. A character within
// 80 yd stands him up (attackable, his intro line once). Engage: Berserk at 10 min, Freezing Slash at 7-15 s (15-20 s),
// Penetrating Cold at 15-20 s (18 s), the Nerubian Burrower at 5-8 s (45 s), the submerge at 80 s, the Frost Spheres
// respawned every 4 s (normal); the scarabs submerge and go, four burrows and six Frost Spheres are summoned, his aggro line,
// the zone, SetData(TYPE_ANUBARAK, IN_PROGRESS). Submerge: not selectable, debuffs cleared (Berserk kept), his emotes, the
// burrower and attack events cancelled; the spike 2.5 s later, a scarab at a random burrow every 4 s, the emerge 1 min later
// (to the spike, spikes despawned), 2 s after that his emerge line and the attack events again. Below 30 % (not submerged):
// Leeching Swarm with its emote and line, the submerge cancelled (and the burrowers, normal). JustDied: summons despawned, his
// death line, SetData(DONE). EnterEvadeMode: summons despawned, not attackable, SetData(TYPE_FAILED).
// Deviations:
//  * Submerge 65981 (a refused stun and transform) is a not-selectable, not-attackable state; Spike Teleport 66170 is a
//    set position at the spike.
//  * Penetrating Cold 66013 (an area aura on every character within 100 yd; the reference limits it to 2 targets in 10-man by
//    SPELLVALUE_MAX_TARGETS, which the local cast does not take) is carried on two random characters: 3500 frost every 3 s
//    for 18 s.
//  * Summon Nerubian Burrower 66332 and Summon Scarab 66339 (refused summons) are summoned by the port at a random burrow;
//    RAID_MODE(1, 2, 2, 4) burrowers each time (SPELLVALUE_MAX_TARGETS), Penetrating Cold at RAID_MODE(2, 5, 2, 5)
//    characters, its 3500 every 3 s (6000 in heroic: 68509 / 68510).
//  * Leeching Swarm 66118 (spell_gen_leeching_swarm_aura) is carried: every second each character loses 10 % of its current
//    health (at least 250) as 66240's nature damage, and Anub'arak is healed by what they lose.
//  * Summon Spike 66169 (a refused summon) is summoned by the port at his position.
struct PortAnubarakTrial : LocalBossAI {
    enum : uint32_t { kEmerge=65982,kBerserk=26662,kClearDebuffs=34098,kFreezingSlash=66012,kPenetratingColdCarried=66013,
                      kLeechingSwarmCarried=66240 };
    enum : uint8_t { kSayIntro=0,kSayAggro=1,kEmoteSubmerge=2,kEmoteBurrower=3,kSayEmerge=4,kSayLeechingSwarm=5,kEmoteLeechingSwarm=6,
                     kSayKill=7,kSayDeath=8 };
    enum : uint32_t { evRespawnSphere=1,evEnrage,evFreezingSlash,evPenetratingCold,evSummonNerubian,evSubmerge,evEmerge,evEmerge2,
                      evSummonSpike,evSummonScarab };
    static constexpr toc::Pos kAnubLocs[11]={{722.65f,135.41f,142.16f,float(M_PI)},{694.886353f,102.484665f,142.119614f,0},
        {731.987244f,83.3824690f,142.119614f,0},{694.500671f,185.363968f,142.117905f,0},{740.184509f,193.443390f,142.117584f,0},
        {786.6439f,108.2498f,155.6701f,0},{806.8429f,150.5902f,155.6701f,0},{759.1386f,163.9654f,155.6701f,0},
        {744.3701f,119.5211f,155.6701f,0},{710.0211f,120.8152f,155.6701f,0},{706.6383f,161.5266f,155.6701f,0}};
    bool intro=false,phase3=false,submerged=false;
    uint32_t leechMs=1000;
    uint64_t sphere[6]={},burrow[4]={};
    using LocalBossAI::LocalBossAI;
    void reset() override {
        setUnitFlag(kLocalUnitFlagNonAttackable,true);despawnSummons();events.reset();scheduler.cancelAll();
        phase3=false;submerged=false;
        for(int i=0;i<10;++i) {
            const float a=float(urand(0,359))*float(M_PI)/180.f,d=float(urand(0,40));
            if(auto* c=summon(toc::kScarab,kAnubLocs[0].x+std::cos(a)*d,kAnubLocs[0].y+std::sin(a)*d,kAnubLocs[0].z,0.f,kLocalSummonCorpseTimed,5000)) {
                c->npcFactionOverride=35;g.npcSetUnitFlags(*c,kLocalUnitFlagNonAttackable,true);moveRandomOf(*c,15.f);
            }
        }
    }
    void doAction(int32_t a) override {if(a==-1)despawnSummons();}
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);}
    void moveInLineOfSight(uint64_t who) override {
        auto* p=playerUnit(who);if(!p||distance2(p->x,p->y,p->z,me().x,me().y,me().z)>6400.f)return;
        if(!intro){setUnitFlag(kLocalUnitFlagNonAttackable,false);if(!engaged())talk(kSayIntro);intro=true;}
    }
    void justEngagedWith(uint64_t) override {
        events.reset();
        events.reschedule(evEnrage,600000);events.reschedule(evFreezingSlash,urand(7000,15000));
        events.reschedule(evPenetratingCold,urand(15000,20000));events.reschedule(evSummonNerubian,urand(5000,8000));
        events.reschedule(evSubmerge,80000);
        if(!isHeroic())events.reschedule(evRespawnSphere,4000); // 4.1895 !IsHeroic(): the Frost Spheres respawn only in normal
        for(const uint64_t id:summons)if(auto* c=g.npc(id);toc::alive(c)){g.npcMoveIdle(*c);doActionOf(*c,1);}
        summons.clear();
        for(int i=0;i<4;++i)if(auto* c=summon(toc::kBurrow,kAnubLocs[i+1].x,kAnubLocs[i+1].y,kAnubLocs[i+1].z,kAnubLocs[i+1].o,kLocalSummonManual,0))burrow[i]=c->guid;
        for(int i=0;i<6;++i)if(auto* c=summon(toc::kFrostSphere,kAnubLocs[i+5].x,kAnubLocs[i+5].y,kAnubLocs[i+5].z,0.f,kLocalSummonManual,0))sphere[i]=c->guid;
        talk(kSayAggro);doZoneInCombat();
        toc::setData(*this,toc::kTypeAnubarak,toc::kInProgress);
    }
    void killedUnit(uint64_t v) override {if(playerUnit(v))talk(kSayKill);}
    void justDied(uint64_t) override {
        events.reset();scheduler.cancelAll();despawnSummons();talk(kSayDeath);
        toc::setData(*this,toc::kTypeAnubarak,toc::kDone);
    }
    void enterEvadeMode() override {
        events.reset();scheduler.cancelAll();despawnSummons();setUnitFlag(kLocalUnitFlagNonAttackable,true);
        toc::setData(*this,toc::kTypeFailed,1);
    }
    LocalRealmNpc* randomBurrow(){auto* b=g.npc(burrow[urand(0,3)]);return toc::alive(b)?b:nullptr;}
    void penetratingCold() {
        auto list=toc::players(*this);
        const uint32_t count=raidMode<uint32_t>(2,5,2,5); // 4.1899 SPELLVALUE_MAX_TARGETS RAID_MODE(2, 5, 2, 5)
        const uint32_t amount=isHeroic()?6000u:3500u,spell=raidMode<uint32_t>(66013,67700,68509,68510);
        for(uint32_t n=0;n<count&&!list.empty();++n) {
            const size_t i=urand(0,uint32_t(list.size()-1));const uint64_t id=list[i]->guid;list.erase(list.begin()+std::ptrdiff_t(i));
            for(uint32_t t=1;t<=6;++t)scheduler.schedule(3000*t,[this,id,amount,spell](LocalTaskContext&){
                if(auto* p=playerUnit(id);p&&!p->dead)osony::carriedDamage(*this,*p,spell,16,amount,amount);
            });
        }
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        scheduler.update(diff);
        if(phase3) {
            if(leechMs<=diff) {
                leechMs=1000;
                for(auto* p:toc::players(*this)) {
                    const uint32_t leeched=std::max<uint32_t>(250,p->health/10),before=p->health;
                    osony::carriedDamage(*this,*p,kLeechingSwarmCarried,8,leeched,leeched);
                    const uint32_t lost=before>p->health?before-p->health:0;
                    me().health=uint32_t(std::min<uint64_t>(me().maxHealth,uint64_t(me().health)+lost));
                }
            } else leechMs-=diff;
        }
        events.update(diff);
        if(casting())return;
        if(!phase3&&healthBelowPct(30)&&!submerged) {
            phase3=true;
            events.cancel(evSubmerge);events.cancel(evEmerge);events.cancel(evEmerge2);
            if(!isHeroic())events.cancel(evSummonNerubian); // 4.1895 !IsHeroic(): the burrowers keep coming in heroic
            talk(kEmoteLeechingSwarm);talk(kSayLeechingSwarm);
            return;
        }
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evEnrage:doCastSelf(kBerserk,true);break;
                case evRespawnSphere: {
                    const uint32_t start=urand(0,5);uint32_t i=start;
                    do {
                        auto* c=g.npc(sphere[i]);
                        if(!c||c->dead||c->npcUnsummoned||c->npcDespawned||g.npcUnitFlags(*c)&kLocalUnitFlagNotSelectable) {
                            if(auto* n=summon(toc::kFrostSphere,kAnubLocs[i+5].x,kAnubLocs[i+5].y,kAnubLocs[i+5].z,0.f,kLocalSummonManual,0))sphere[i]=n->guid;
                            break;
                        }
                        i=(i+1)%6;
                    } while(i!=start);
                    events.repeat(4000);
                    break;
                }
                case evFreezingSlash:doCastVictim(kFreezingSlash);events.repeat(urand(15000,20000));break;
                case evPenetratingCold:penetratingCold();events.repeat(18000);break;
                case evSummonNerubian:
                    for(uint32_t n=raidMode<uint32_t>(1,2,2,4);n;--n) // 4.1899 SPELLVALUE_MAX_TARGETS RAID_MODE(1, 2, 2, 4)
                        if(auto* b=randomBurrow())summon(toc::kBurrower,b->x,b->y,b->z,b->orientation,kLocalSummonCorpseTimed,600000);
                    events.repeat(45000);
                    break;
                case evSubmerge: {
                    submerged=true;setUnitFlag(kLocalUnitFlagNotSelectable|kLocalUnitFlagNonAttackable,true);
                    doCastSelf(kClearDebuffs,true);talk(kEmoteSubmerge);talk(kEmoteBurrower);stopMoving();
                    events.cancel(evSummonNerubian);events.cancel(evFreezingSlash);events.cancel(evPenetratingCold);
                    events.reschedule(evEmerge,60000);events.reschedule(evSummonSpike,2500);events.reschedule(evSummonScarab,3000);
                    break;
                }
                case evSummonScarab:
                    if(auto* b=randomBurrow())summon(toc::kScarab,b->x,b->y,b->z,b->orientation,kLocalSummonCorpseTimed,600000);
                    events.repeat(4000);
                    break;
                case evEmerge:
                    for(const uint64_t s:summons)if(auto* c=g.npc(s);toc::alive(c)&&c->entry==toc::kSpike){nearTeleportTo(c->x,c->y,c->z,me().orientation);despawnOrUnsummon(*c);}
                    events.cancel(evSummonScarab);events.reschedule(evEmerge2,2000);
                    break;
                case evEmerge2:
                    talk(kSayEmerge);submerged=false;setUnitFlag(kLocalUnitFlagNotSelectable|kLocalUnitFlagNonAttackable,false);
                    self->attackTimer=3.f;doCastSelf(kEmerge);
                    events.reschedule(evSummonNerubian,urand(5000,8000));events.reschedule(evFreezingSlash,urand(7000,15000));
                    events.reschedule(evPenetratingCold,urand(15000,20000));events.reschedule(evSubmerge,80000);
                    break;
                case evSummonSpike:summon(toc::kSpike,me().x,me().y,me().z,me().orientation,kLocalSummonManual,0);break;
                default:break;
            }
            if(casting())return;
        }
        if(!submerged)doMeleeAttackIfReady();
    }
};

// port 34605 npc_swarm_scarab Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_anubarak_trial.cpp
// Swarm Scarab: Acid-Drenched Mandibles on itself; a hostile scarab (phase 2) attacks the nearest character within
// 250 yd, then a random one with 20000 threat. DoAction(1): gone 2 s later. JustDied: Traitor King's credit (68186).
// Deviation: Determination 66092 (a refused aura) is not cast.
struct PortSwarmScarab : LocalCreatureAI {
    enum : uint32_t { kAcidMandible=65774,kTraitorKing=68186 };
    uint32_t despawnMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        doCastSelf(kAcidMandible,true);despawnMs=0;
        if(self->npcFactionOverride!=35)if(auto* t=toc::nearestPlayer(*this,me(),250.f)) {
            attackStart(me(),t->guid);doZoneInCombat();
            if(const uint64_t r=selectTarget(Select::Random,0,250.f,true)){addThreat(r,20000);attackStart(me(),r);}
        }
    }
    void doAction(int32_t a) override {if(a==1)despawnMs=2000;}
    void justDied(uint64_t) override {doCastSelf(kTraitorKing,true);}
    void updateAI(uint32_t diff) override {
        if(despawnMs){if(despawnMs<=diff){despawnMs=0;despawnOrUnsummon(me());}else despawnMs-=diff;return;}
        if(!updateVictim())return;
        doMeleeAttackIfReady();
    }
};

// port 34606 npc_frost_sphere Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_anubarak_trial.cpp
// Frost Sphere: Frost Sphere aura on itself, wandering within 20 yd. A killing blow is taken as 0: not selectable, it
// drops to the floor and 1.5 s later becomes the Permafrost (its visual 65882). Hit by the spike's 66181: gone 1.5 s later.
// Deviations: Permafrost 66193 (a refused slow aura) is not cast - the fallen sphere is the visual alone, which the spike's
// fail check (PortAnubarakSpike) looks for; the fall is a set position at 142.7.
struct PortFrostSphere : LocalCreatureAI {
    enum : uint32_t { kFrostSphereAura=67539,kPermafrostVisual=65882 };
    uint32_t permafrostMs=0;bool permafrost=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {doCastSelf(kFrostSphereAura,true);moveRandom(20.f);}
    void damageTaken(uint64_t,uint32_t& damage) override {
        if(me().health>damage)return;
        damage=0;
        if(!(g.npcUnitFlags(me())&kLocalUnitFlagNotSelectable)){setUnitFlag(kLocalUnitFlagNotSelectable,true);g.npcMoveIdle(me());permafrostMs=1500;}
    }
    void updateAI(uint32_t diff) override {
        if(!permafrostMs)return;
        if(permafrostMs>diff){permafrostMs-=diff;return;}
        permafrostMs=0;permafrost=true;
        removeAurasDueToSpell(kFrostSphereAura);me().z=142.7f;doCastSelf(kPermafrostVisual,true);
    }
};

// port 34607 npc_nerubian_burrower Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_anubarak_trial.cpp
// Nerubian Burrower: Expose Weakness on itself, attacks the nearest character within 250 yd; the submerge at 30 s:
// below 80 % health and not on a Permafrost - not selectable, debuffs cleared, submerged for 10 s, then full health and up
// again (30 s); else retried 3 s later. 4.1899 heroic: Shadow Strike 66134 at 30-45 s (30-45 s) at a random character within
// 250 yd - carried: after its 8 s cast (standing, no swings) the burrower is beside the character (its teleport effect) and
// deals 40000 shadow. Deviations: Spider Frenzy 66128 (refused) and the
// submerge spell 65981 (refused) are not cast - the submerged burrower is a not-selectable state; "on a Permafrost" is a
// fallen Frost Sphere within 6 yd.
struct PortNerubianBurrower : LocalCreatureAI {
    enum : uint32_t { kExposeWeakness=67720,kClearDebuffs=34098,kEmerge=65982 };
    enum : uint32_t { evSubmerge=1,evEmerge,evShadowStrike,evShadowStrikeHit };
    uint64_t strikeTarget=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        doCastSelf(kExposeWeakness,true);events.reset();events.schedule(evSubmerge,30000);strikeTarget=0;
        if(isHeroic())events.schedule(evShadowStrike,urand(30000,45000)); // 4.1899 IsHeroic(): EVENT_SPELL_SHADOW_STRIKE
        if(auto* t=toc::nearestPlayer(*this,me(),250.f)){attackStart(me(),t->guid);doZoneInCombat();}
    }
    bool onPermafrost() {
        for(auto* c:creaturesWithEntryInRange(toc::kFrostSphere,6.f))if(auto* ai=dynamic_cast<PortFrostSphere*>(g.bindAI(*c,players()));ai&&ai->permafrost)return true;
        return false;
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evSubmerge:
                    if(healthBelowPct(80)&&!onPermafrost()) {
                        g.npcMoveIdle(me());setUnitFlag(kLocalUnitFlagNotSelectable,true);doCastSelf(kClearDebuffs,true);doCastSelf(kExposeWeakness,true);
                        events.delayEvents(15000);events.reschedule(evEmerge,10000);
                    } else events.repeat(3000);
                    break;
                case evEmerge:
                    me().health=me().maxHealth;setUnitFlag(kLocalUnitFlagNotSelectable,false);doCastSelf(kEmerge);
                    events.reschedule(evSubmerge,30000);
                    break;
                case evShadowStrike: {
                    std::vector<LocalRealmPlayer*> near;
                    for(auto* p:toc::players(*this))if(distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=250.f*250.f)near.push_back(p);
                    if(!near.empty()&&!(g.npcUnitFlags(me())&kLocalUnitFlagNotSelectable)) {
                        strikeTarget=near[urand(0,uint32_t(near.size()-1))]->guid;
                        setCombatMovement(false);g.npcMoveIdle(me());events.schedule(evShadowStrikeHit,8000); // its 8 s cast
                    }
                    events.repeat(urand(30000,45000));
                    break;
                }
                case evShadowStrikeHit:
                    if(auto* p=playerUnit(strikeTarget);p&&!p->dead&&!(g.npcUnitFlags(me())&kLocalUnitFlagNotSelectable)) {
                        nearTeleportTo(p->x-std::cos(p->orientation),p->y-std::sin(p->orientation),p->z,p->orientation);
                        osony::carriedDamage(*this,*p,66134,32,40000,40000);
                    }
                    strikeTarget=0;setCombatMovement(true);
                    break;
                default:break;
            }
            if(casting())return;
        }
        if(!(g.npcUnitFlags(me())&kLocalUnitFlagNotSelectable)&&!events.has(evShadowStrikeHit))doMeleeAttackIfReady();
    }
};

// port 34660 npc_anubarak_spike Northrend/CrusadersColiseum/TrialOfTheCrusader/boss_anubarak_trial.cpp
// Anub'arak (the Pursuing Spike): passive and taking no damage; picks a random character (Mark 67574 on it, its emote at
// it) and chases it, its speed rising 7 s and 14 s later; a new character when the marked one is gone. A Frost Sphere within
// 8 yd (a fallen one, spell_pursuing_spikes_aura) stops it: Spike Fail 66181 there, everything reset, a new chase 4 s later.
// Deviations: the Pursuing Spikes auras 65920 / 65922 / 65923 (refused: their aura script) are carried - Impale 65919 (refused:
// a spell link; 14138-15862 physical in the 6 yd front cone) every 1.5 s / 0.8 s / 0.4 s, the run speed at 1x / 1.75x / 3.25x.
struct PortAnubarakSpike : LocalCreatureAI {
    enum : uint32_t { kMark=67574,kSpikeTrail=65921,kSpikeFail=66181,kImpaleCarried=65919 };
    enum : uint8_t { kEmoteSpike=0 };
    uint64_t target=0;uint8_t speedStep=0;uint32_t stepMs=0,impaleMs=1500,restartMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(0);selectNewTarget(false);}
    void damageTaken(uint64_t,uint32_t& damage) override {damage=0;}
    void selectNewTarget(bool next) {
        if(target)removeAuraFromPlayer(target,kMark);
        target=0;
        if(!next){removeAllAuras();speedStep=0;stepMs=7000;impaleMs=1500;self->npcRunSpeedRate=1.f;}
        doZoneInCombat();resetAllThreat();
        if(auto* p=uld3::randomPlayer(*this,250.f)) {
            if(!next)doCastSelf(kSpikeTrail,true);
            target=p->guid;castSpell(target,kMark,true);talk(kEmoteSpike,target);
            for(auto& e:self->threat)e=LocalNpcThreat{};setReactState(2);attackStart(me(),target);self->targetGuid=target; // AttackStart + MoveChase (no melee)
        }
    }
    void updateAI(uint32_t diff) override {
        if(restartMs){if(restartMs<=diff){restartMs=0;selectNewTarget(false);}else restartMs-=diff;return;}
        auto* p=playerUnit(target);
        if(target&&(!p||p->dead||!p->health)){selectNewTarget(true);return;}
        if(!target)return;
        if(speedStep<2){if(stepMs<=diff){++speedStep;stepMs=7000;self->npcRunSpeedRate=speedStep==1?1.75f:3.25f;}else stepMs-=diff;}
        // spell_pursuing_spikes_aura: a fallen Frost Sphere within 8 yd stops the spike.
        for(auto* c:creaturesWithEntryInRange(toc::kFrostSphere,8.f))
            if(auto* ai=dynamic_cast<PortFrostSphere*>(g.bindAI(*c,players()));ai&&ai->permafrost) {
                nearTeleportTo(c->x,c->y,me().z,me().orientation);castSpell(0,kSpikeFail,true);
                c->npcDespawnPending=true;c->npcDespawnDelayMs=1500;
                removeAuraFromPlayer(target,kMark);target=0;removeAllAuras();g.npcMoveIdle(me());restartMs=4000;
                return;
            }
        if(impaleMs<=diff) {
            impaleMs=speedStep==0?1500:(speedStep==1?800:400);
            for(auto* q:toc::players(*this))
                if(distance2(q->x,q->y,q->z,me().x,me().y,me().z)<=36.f&&osony::inFront(me(),q->x,q->y,float(M_PI)/2.f))
                    osony::carriedDamage(*this,*q,kImpaleCarried,1,14138,15862);
        } else impaleMs-=diff;
    }
};
