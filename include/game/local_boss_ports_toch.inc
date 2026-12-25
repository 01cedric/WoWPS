// boss ports: Trial of the Champion (map 650) - instance_trial_of_the_champion's flow and the announcer
// (npc_announcer_toc5), the Grand Champions (boss_grand_champion, npc_toc5_grand_champion_minion), the Argent Challenge
// (boss_eadric, boss_paletress, npc_memory, npc_argent_soldier) and the Black Knight (boss_black_knight,
// npc_black_knight_skeletal_gryphon, npc_black_knight_ghoul), from Northrend/CrusadersColiseum/TrialOfTheChampion at
// AC 4e80596. Skadi the Ruthless (Utgarde Pinnacle: Grauf's flight path and the harpoon launchers) is not part of this block.
//
// The instance script. instance_trial_of_the_champion keeps a progress value and plays each stage through its EventMap; the
// announcer's gossip (npc_announcer_toc5) calls SetData(DATA_ANNOUNCER_GOSSIP_SELECT) and the encounter's creatures report back
// with SetData(DATA_*). Locally that director is the announcer's port (PortToc5Announcer below, the same arrangement as
// Barrett Ramsey's in local_boss_ports_toc.inc): the instance's fields, its SetData, its Update events and InstanceCleanup are
// the port's; the creatures reach it with setDataOn(announcer, DATA_*, data) and read its progress through getData. The
// summoner of the stage creatures is the announcer (the reference has the map summon them). Deviations of the director:
//  * P16 InstanceScript save data (GetSaveData / Load): the three encounter states and InstanceProgress are kept with the
//    instance at each SaveToDB (a SetData of DONE, InstanceCleanup) under persistent keys 1000-1003 (patch_instance_scripts.py
//    PORTED_STATE) and read back when the announcer's port starts (Load: CHAMPIONS_UNMOUNTED back to INITIAL, an IN_PROGRESS
//    encounter NOT_STARTED), with OnCreatureCreate's beginning vehicles despawned once the progress has passed them. Heroic mode (IsHeroic, PermBindAllPlayers, the heroic chests and the
//    heroic-only abilities) is not run: the local dungeon is the normal mode.
//  * GetTeamIdInInstance: the team of the first living character of the instance (toc::alliance). OnCreatureCreate's
//    UpdateEntry of the Horde champions and minions to their Alliance counterparts for a Horde instance is the summon of the
//    counterpart's entry directly.
//  * The Black Knight's scene kills the announcer (Unit::Kill, after 68306's strangulation) and the knight later despawns its
//    corpse (DoAction 1). The announcer is the local director, so it is not killed: it is hidden (Unit::SetVisible false) in
//    place of the death and the despawn, and shown again by InstanceCleanup. 68306 (refused) is not cast.
//  * The announcer's and the bosses' facing changes (SetFacingTo / SetFacingToObject) are kept as orientation writes; the
//    gates are set through GameObject::SetGoState on the nearest object of each entry (HandleGameObject, toc::gate).
//  * The Argent Raid Spectators' cheers and the achievement criteria (I've Had Worse, the memories, Faceroller) are not kept.
//
// The mounted fight. The grand champions and their minions ride (a mount display) and fight the characters' mounts (Argent
// Warhorse / Argent Battleworg, the vehicle catalog's boardable 35644 / 36558 with their ported Defend, Shield-Breaker and
// Charge). Their Defend (62719 / 64100 / 64553, MOD_DAMAGE_PERCENT_TAKEN -30 a stack, three stacks) is kept as the Argent
// Tournament's Defend layer (spell 62719, the 4.1253 tournament layers the characters' Shield-Breaker and Charge break), renewed
// every 5 s, and taken off the damage the creature takes as the tournament duelist's port does. Their mounted spells are refused
// (spell scripts) and carried as their Spell.dbc damage at the mount (Impl::damageNpcByNpc; the mount's own Defend layers taken
// off as spell_gen_defend's) or at the character when it is not mounted: Charge 63010 (8500 physical, the charger set beside its
// target, one Defend layer broken), Shield-Breaker 68504 (2000 physical, one layer broken), Thrust 68505 (8000 physical).
// Trample 67865 (a periodic dummy on the mounts) is not cast; the unmounted champion's trample check (the reference's hackfix
// in EVENT_FIND_NEW_MOUNT) is kept.
//
// Spells the generator refuses are carried by the ports where the encounter needs them, each named where it is: the damage of
// a refused spell is dealt as that spell's damage (osony::carriedDamage: the school mask and the Spell.dbc base points and die
// sides), at the targets its implicit targets pick, with no aura, knockback or visual of its own.

struct toch { // a struct: these helpers are members of LocalGameplay::Impl
static constexpr uint32_t kJaeren=35004,kArelas=35005,kTirion=33628,kEadric=35119,kPaletress=34928,kLightwielder=35309,
    kMonk=35305,kPriestess=35307,kBlackKnight=35451,kGryphon=35491,kRisenJaeren=35545,kRisenArelas=35564,kRisenChampion=35590,
    kWarhorse=35644,kBattleworg=36558;
static constexpr uint32_t kGoMainGate=195647,kGoNorthPortcullis=195650,kGoSouthPortcullis=195649,kGoEastPortcullis=195648,
    kGoChampionsLoot=195709,kGoEadricLoot=195374,kGoPaletressLoot=195323;
// eData (trial_of_the_champion.h).
static constexpr uint32_t kBossGrandChampions=0,kBossArgentChallenge=1,kBossBlackKnight=2,kDataInstanceProgress=4,
    kDataGrandChampionReachedDest=7,kDataMountDied=8,kDataReachedNewMount=9,kDataGrandChampionDied=11,kDataArgentSoldierDefeated=12,
    kDataSkeletalGryphonLanded=13,kDataMemoryEntry=16,kDataAchievIveHadWorse=17;
// EncounterState.
static constexpr uint32_t kNotStarted=0,kInProgress=1,kDone=3;
static constexpr uint32_t kSaveKey=1000; // P16 the persistent keys of GetSaveData's four values
// eProgress.
static constexpr uint32_t kProgressInitial=0,kProgressReachedDest=1,kProgressGroupDied1=2,kProgressGroupDied2=3,kProgressGroupDied3=4,
    kProgressUnmounted=5,kProgressChampionsDead=6,kProgressSoldiersDied=7,kProgressArgentChallengeDied=8,kProgressFinished=9;
struct Pos { float x,y,z,o; };
static constexpr Pos kSpawnPosition{746.67f,684.08f,412.5f,4.65f};
static constexpr Pos kArenaMiddle{748.309f,619.448f,411.3f,float(M_PI)/2.f};
/// The grand champions by BossNumber (DoSummonGrandChampion): the Horde entry, its Alliance counterpart (OnCreatureCreate for a
/// Horde instance), their minions likewise, and the announcer's intro group.
struct Champion { uint32_t horde,alliance,minionHorde,minionAlliance; uint8_t intro; };
static constexpr Champion kChampions[5]={
    {35572,34705,35314,35328,5}, // Mokra the Skullcrusher / Marshal Jacob Alerius (SAY_GRAND_CHAMPIONS_INTRO_SKULLCRUSHER)
    {35569,34702,35326,35331,3}, // Eressea Dawnsinger / Ambrose Boltspark (_DAWNSINGER)
    {35571,34701,35325,35330,7}, // Runok Wildmane / Colosos (_WILDMANE)
    {35570,34657,35323,35332,4}, // Zul'tore / Jaelyne Evensong (_ZULTORE)
    {35617,34703,35327,35329,6}};// Deathstalker Visceri / Lana Stouthammer (_DEATHSTALKER)
/// The instance's director (the announcer, Jaeren Sunsworn or, in an Alliance instance, Arelas Brightstar).
static LocalRealmNpc* director(LocalCreatureAI& ai) {
    for(const uint32_t e:{kJaeren,kArelas})for(auto* m:ai.creaturesWithEntry(e))if(!m->dead&&!m->npcUnsummoned)return m;
    return nullptr;
}
static void setData(LocalCreatureAI& ai,uint32_t type,uint32_t data) {if(auto* d=director(ai))ai.setDataOn(*d,type,data);}
/// InstanceScript::GetData through the director's port.
static uint32_t getData(LocalCreatureAI& ai,uint32_t type) {
    if(auto* d=director(ai))if(auto* a=ai.g.creatureAI(*d))return a->getData(type);
    return 0;
}
static uint32_t progress(LocalCreatureAI& ai){return getData(ai,kDataInstanceProgress);}
/// The living characters within `lo`..`hi` yards of the creature, taken at random (the reference's player-list picks).
static LocalRealmPlayer* randomPlayerBetween(LocalCreatureAI& ai,float lo,float hi,bool mountedOnly=false) {
    std::vector<LocalRealmPlayer*> list;
    const auto& m=ai.me();
    for(auto* p:toc::players(ai)) {
        const float d=std::sqrt(distance2(p->x,p->y,p->z,m.x,m.y,m.z));
        if(d<lo||d>hi||(mountedOnly&&!p->vehicleGuid))continue;
        list.push_back(p);
    }
    return list.empty()?nullptr:list[ai.urand(0,uint32_t(list.size()-1))];
}
/// A mounted spell's carried damage: at the character's mount (its Defend layers taken off, spell_gen_defend's -30 % a
/// stack) when it rides, else at the character; `breaks` takes one of the mount's Defend layers (spell_gen_break_shield /
/// spell_gen_mounted_charge).
static void mountedHit(LocalCreatureAI& ai,LocalRealmPlayer& p,uint32_t spell,uint32_t raw,bool breaks) {
    if(p.vehicleGuid) {
        auto* mount=ai.creatureUnit(p.vehicleGuid);if(!mount||mount->dead)return;
        // P14 the Defend layers are taken off in damageNpcByNpc (every creature hit at the mount).
        ai.g.damageNpcByNpc(*mount,ai.me(),raw,LocalMeleeOutcome::Hit,ai.players(),spell,1);
        if(breaks)ai.g.tournamentLayerBreak(p.vehicleGuid);
        return;
    }
    osony::carriedDamage(ai,p,spell,1,raw,raw);
}
/// The character a unit guid names, or the rider of the mount it names (the mounted spells' target lists hold mounts).
static LocalRealmPlayer* riderOrPlayer(LocalCreatureAI& ai,uint64_t unit) {
    if(auto* p=ai.playerUnit(unit))return p;
    for(auto* p:toc::players(ai))if(p->vehicleGuid==unit)return p;
    return nullptr;
}
/// A Defend layer's -30 % a stack on damage the creature takes (MOD_DAMAGE_PERCENT_TAKEN, the 62719 tournament layer).
static void defendTaken(LocalCreatureAI& ai,uint32_t& damage) {
    damage=uint32_t(uint64_t(damage)*(10u-std::min<uint8_t>(3,ai.g.tournamentStacks(ai.guid,62719))*3u)/10u);
}
};

// ================================================================ the instance director

// port 35004 npc_announcer_toc5 Northrend/CrusadersColiseum/TrialOfTheChampion/trial_of_the_champion.cpp
// port 35005 npc_announcer_toc5 Northrend/CrusadersColiseum/TrialOfTheChampion/trial_of_the_champion.cpp
// the announcer (npc_announcer_toc5) and instance_trial_of_the_champion's director. OnGossipHello: at the start a
// character not on a vehicle gets the "not mounted" page (14757, a Horde instance 15043), a mounted one 14688 with "I am ready."
// and "I am ready. However, I'd like to skip the pageantry."; after the champions 14737 with "I am ready for the next
// challenge."; after the Argent Challenge 14738 with "I am ready."; OnGossipSelect: SetData(DATA_ANNOUNCER_GOSSIP_SELECT,
// skip ? 1 : 0) and the gossip flag removed. Reset: the Alliance announcer is Arelas Brightstar (UpdateEntry 35005), not
// attackable. The instance's SetData, its Update events (the grand champions' entrance, the three minion groups, the champions'
// mounted and unmounted fights, the Argent Challenge with its nine soldiers, the Black Knight's scene), the chests and
// InstanceCleanup (no living character left, EVENT_CHECK_PLAYERS every 5 s) are this port's. Deviations: see the file head (no
// saved progress, normal mode only, the announcer hidden instead of killed).
struct PortToc5Announcer : LocalCreatureAI {
    enum : uint32_t { kNpcFlagGossip=1,kTextNotMountedH=15043,kTextNotMountedA=14757,kTextChallenge1=14688,kTextChallenge2=14737,
                      kTextChallenge3=14738,kSpellChampionsCredit=68572 };
    // Announcers' texts (eTexts) and Tirion's.
    enum : uint8_t { kSayEadricIntroAnnouncer=0,kSayPaletressIntro=1,kSayKnightIntro=8,
                     kTirionWelcome=21,kTirionWelcome2=22,kTirionBegin=23,kTirionGratz=24,kTirionYouMayBegin=41,kTirionBkIntro=31,
                     kTirionBkMeaning=34,
                     kSayEadricIntro=0,kSayPaletressIntro1=0,kSayPaletressIntro2=1,kSayBkIntro1=0,kSayBkIntro2=1,kSayBkIntro3=2 };
    enum : uint32_t { evCheckPlayers=1,evCloseGate,evSummonChampion1,evSummonChampion2,evSummonChampion3,evYellWelcome2,
                      evGroup1Move,evGroup1Attack,evGroup2Move,evGroup2Attack,evGroup3Move,evGroup3Attack,evChampionsMoveMiddle,
                      evChampionsMountsAttack,evChampionsMoveSide,evChampionsAttack,evGratz,evRestoreGossip,evArgentIntro,
                      evSummonArgent,evArgentSay1,evArgentSay2,evSoldierAttack,evArgentMoveForward,evArgentAttack,evArgentRunMiddle,
                      evArgentLeaveChest,evArgentDisappear,evSummonBlackKnight,evBlackKnightScene,evBlackKnightCastAnnouncer,
                      evBlackKnightKillAnnouncer,evBlackKnightMoveForward,evBlackKnightSayTask,evBlackKnightAttack };
    uint32_t instanceProgress=toch::kProgressInitial,counter=0,encounter[3]={0,0,0};
    uint8_t temp1=0,temp2=0;
    bool shortVersion=false,cleaned=false,initialized=false,eadricPicked=false,hiddenByKnight=false;
    uint64_t champion[3]={0,0,0},minion[3][3]={{0,0,0},{0,0,0},{0,0,0}},soldier[3][3]={{0,0,0},{0,0,0},{0,0,0}},
             argentChampion=0,gryphon=0,blackKnight=0;
    using LocalCreatureAI::LocalCreatureAI;
    LocalRealmNpc* npcOf(uint64_t id){auto* m=id?g.npc(id):nullptr;return toc::alive(m)?m:nullptr;}
    LocalRealmNpc* tirion(){return toc::creature(*this,toch::kTirion);}
    void tirionSay(uint8_t group){if(auto* t=tirion())talkBy(*t,group);}
    void gossip(bool on){setNpcFlags(on?(g.npcEffectiveFlags(me())|kNpcFlagGossip):(g.npcEffectiveFlags(me())&~kNpcFlagGossip));}
    bool hasGossip(){return (g.npcEffectiveFlags(me())&kNpcFlagGossip)!=0;}
    void face(uint32_t entry_,float x,float y){(void)entry_;me().orientation=std::atan2(y-me().y,x-me().x);}
    void reset() override {
        // npc_announcer_toc5AI::Reset: the Alliance announcer is Arelas Brightstar; not attackable until the Black Knight's
        // scene. Initialize / OnGameObjectCreate: the main gate and the south and east portcullis closed, the north (the
        // entry) open; EVENT_CHECK_PLAYERS.
        if(toc::alliance(*this)&&me().entry==toch::kJaeren)updateEntry(toch::kArelas);
        setUnitFlag(kLocalUnitFlagNonAttackable,true);setReactState(0);
        if(initialized)return;
        initialized=true;
        events.reset();events.schedule(evCheckPlayers,5000);
        loadSaved(); // P16 Load
        toc::gate(*this,toch::kGoMainGate,false);toc::gate(*this,toch::kGoSouthPortcullis,false);
        toc::gate(*this,toch::kGoEastPortcullis,false);toc::gate(*this,toch::kGoNorthPortcullis,true);
        gossip(true);
    }
    void enterEvadeMode() override {}
    void justEngagedWith(uint64_t) override {}
    void damageTaken(uint64_t,uint32_t& damage) override {if(damage>=me().health)damage=me().health?me().health-1:0;}
    /// P16 GetSaveData: "T C" m_auiEncounter[0..2] InstanceProgress, kept under the persistent keys 1000-1003.
    void saveToDB() {
        for(uint32_t i=0;i<3;++i)g.instanceStorePersistentData(me().mapId,me().instanceId,toch::kSaveKey+i,encounter[i]);
        g.instanceStorePersistentData(me().mapId,me().instanceId,toch::kSaveKey+3,instanceProgress);
    }
    /// P16 Load: the saved values, CHAMPIONS_UNMOUNTED back to INITIAL, an IN_PROGRESS encounter NOT_STARTED; OnCreatureCreate of
    /// the beginning vehicles: despawned unless the progress is below CHAMPIONS_UNMOUNTED with the first encounter NOT_STARTED.
    void loadSaved() {
        for(uint32_t i=0;i<3;++i) {
            encounter[i]=g.instanceDataValue(me().instanceId,me().mapId,toch::kSaveKey+i);
            if(encounter[i]==toch::kInProgress)encounter[i]=toch::kNotStarted;
        }
        instanceProgress=g.instanceDataValue(me().instanceId,me().mapId,toch::kSaveKey+3);
        if(instanceProgress==toch::kProgressUnmounted)instanceProgress=toch::kProgressInitial;
        if(instanceProgress<toch::kProgressUnmounted&&encounter[0]==toch::kNotStarted)return;
        for(const uint32_t e:{toch::kWarhorse,toch::kBattleworg})for(auto* v:creaturesWithEntry(e))
            if(!v->dead&&!v->npcUnsummoned&&!v->npcSummonType&&!riddenByCharacter(v->guid))despawnOrUnsummon(*v);
    }
    uint32_t getData(uint32_t type) override {
        switch(type) {
            case toch::kDataInstanceProgress:return instanceProgress;
            default:return 0;
        }
    }
    bool gossipHello(uint64_t player) override {
        auto* p=playerUnit(player);if(!p)return true;
        if(!hasGossip())return true;
        p->gossip.npcGuid=guid;p->gossip.menuId=0;p->gossip.options.clear();p->gossip.offeredQuestId=0;p->gossip.questMenu=false;
        const auto add=[&](uint32_t id,const char* text){LocalGossipShownOption o;o.id=id;o.icon=0;o.type=1;o.text=text;p->gossip.options.push_back(std::move(o));};
        uint32_t text=0;
        switch(instanceProgress) {
            case toch::kProgressInitial:
                if(!p->vehicleGuid)text=toc::alliance(*this)?kTextNotMountedA:kTextNotMountedH;
                else {
                    text=kTextChallenge1;
                    add(1,"I am ready.");                                            // GOSSIP_START_EVENT_1A
                    add(2,"I am ready.  However, I'd like to skip the pageantry."); // GOSSIP_START_EVENT_1B
                }
                break;
            case toch::kProgressChampionsDead:text=kTextChallenge2;add(3,"I am ready for the next challenge.");break;
            case toch::kProgressArgentChallengeDied:text=kTextChallenge3;add(4,"I am ready.");break;
            default:return true;
        }
        p->gossip.textId=text;g.gossipTouch(*p);
        return true;
    }
    void gossipSelect(uint64_t player,uint32_t,uint32_t option) override {
        auto* p=playerUnit(player);if(!p)return;
        if(!hasGossip()){g.gossipClose(*p);return;}
        if(option>=1&&option<=4){announcerSelect(option==2?1u:0u);gossip(false);}
        g.gossipClose(*p);
    }
    /// SetData(DATA_ANNOUNCER_GOSSIP_SELECT).
    void announcerSelect(uint32_t data) {
        switch(instanceProgress) {
            case toch::kProgressInitial:
                if(data==0) {
                    shortVersion=false;
                    if(const auto* gate=findNearestGameObject(toch::kGoMainGate,400.f))me().orientation=std::atan2(gate->y-me().y,gate->x-me().x);
                    tirionSay(kTirionWelcome);
                    events.reschedule(evYellWelcome2,8000);
                } else {
                    shortVersion=true;
                    temp1=uint8_t(urand(0,4));summonGrandChampion(temp1,0);
                    do{temp2=uint8_t(urand(0,4));}while(temp1==temp2);
                    summonGrandChampion(temp2,1);
                    uint8_t number=0;
                    do{number=uint8_t(urand(0,4));}while(number==temp1||number==temp2);
                    summonGrandChampion(number,2);
                    instanceProgress=toch::kProgressReachedDest;
                    me().npcWalking=true;movePoint(1,735.81f,661.92f,412.39f);
                    events.schedule(evGroup1Move,10000);
                }
                break;
            case toch::kProgressChampionsDead:
                eadricPicked=urand(0,1)!=0;
                talk(eadricPicked?kSayEadricIntroAnnouncer:kSayPaletressIntro);
                toc::gate(*this,toch::kGoNorthPortcullis,false);
                events.reschedule(evArgentIntro,0);
                break;
            case toch::kProgressArgentChallengeDied:
                tirionSay(kTirionBkIntro);
                events.reschedule(evSummonBlackKnight,3000);
                break;
            default:break;
        }
    }
    void setData(uint32_t type,uint32_t data) override {
        switch(type) {
            case toch::kDataGrandChampionReachedDest:
                if(shortVersion)break;
                switch(data) {
                    case 0:events.schedule(evSummonChampion2,0);break;
                    case 1:events.schedule(evSummonChampion3,0);break;
                    case 2:
                        instanceProgress=toch::kProgressReachedDest;
                        me().npcWalking=true;movePoint(1,735.81f,661.92f,412.39f);
                        events.schedule(evGroup1Move,8500);
                        break;
                    default:break;
                }
                break;
            case toch::kDataMountDied:
                switch(instanceProgress) {
                    case toch::kProgressReachedDest:
                        if(++counter>=3){counter=0;instanceProgress=toch::kProgressGroupDied1;events.schedule(evGroup2Move,0);}
                        break;
                    case toch::kProgressGroupDied1:
                        if(++counter>=3){counter=0;instanceProgress=toch::kProgressGroupDied2;events.schedule(evGroup3Move,0);}
                        break;
                    case toch::kProgressGroupDied2:
                        if(++counter>=3){counter=0;instanceProgress=toch::kProgressGroupDied3;events.schedule(evChampionsMoveMiddle,0);}
                        break;
                    case toch::kProgressGroupDied3:
                        if(++counter>=3) {
                            counter=0;instanceProgress=toch::kProgressUnmounted;
                            // the beginning vehicles despawned (VehicleList: the placed Argent Warhorses and Battleworgs)
                            for(const uint32_t e:{toch::kWarhorse,toch::kBattleworg})for(auto* v:creaturesWithEntry(e))
                                if(!v->dead&&!v->npcUnsummoned&&!riddenByCharacter(v->guid))despawnOrUnsummon(*v);
                            events.schedule(evChampionsMoveSide,0);
                        }
                        break;
                    default:break;
                }
                break;
            case toch::kDataReachedNewMount:if(counter)--counter;break;
            case toch::kDataGrandChampionDied:
                if(++counter>=3) {
                    counter=0;instanceProgress=toch::kProgressChampionsDead;encounter[0]=toch::kDone;
                    bool creditCast=false;
                    for(const uint64_t id:champion)if(auto* c=npcOf(id)) {
                        g.npcMovePoint(*c,9,747.36f,670.07f,411.9f);
                        if(!creditCast){castSpellBy(*c,0,kSpellChampionsCredit,true);creditCast=true;}
                    }
                    movePoint(0,743.14f,628.77f,411.2f);
                    // [LOOT] the champions' chest (heroic: GO_CHAMPIONS_LOOT_H, not run)
                    g.summonObject(me(),toch::kGoChampionsLoot,746.59f,618.49f,411.09f,1.42f,90000000u,true,0,0,players());
                    events.schedule(evRestoreGossip,15000);events.schedule(evGratz,6000);
                }
                break;
            case toch::kDataArgentSoldierDefeated:
                if(++counter>=9){counter=0;instanceProgress=toch::kProgressSoldiersDied;events.schedule(evArgentMoveForward,0);}
                break;
            case toch::kBossArgentChallenge:
                encounter[1]=data;
                if(data==toch::kDone) {
                    toc::gate(*this,toch::kGoNorthPortcullis,true);
                    instanceProgress=toch::kProgressArgentChallengeDied;
                    events.schedule(evArgentRunMiddle,0);
                }
                break;
            case toch::kDataMemoryEntry:break; // the achievement criteria (CheckAchievementCriteriaMeet) are not kept
            case toch::kDataSkeletalGryphonLanded:events.schedule(evBlackKnightScene,3000);break;
            case toch::kBossBlackKnight:
                encounter[2]=data;
                if(data==toch::kNotStarted)toc::gate(*this,toch::kGoNorthPortcullis,false);
                else if(data==toch::kDone){toc::gate(*this,toch::kGoNorthPortcullis,true);instanceProgress=toch::kProgressFinished;}
                break;
            case toch::kDataAchievIveHadWorse:break;
            default:break;
        }
        if(data==toch::kDone)saveToDB(); // P16 `if (uiData == DONE) SaveToDB()`
    }
    bool riddenByCharacter(uint64_t vehicle){for(auto* p:toc::players(*this))if(p->vehicleGuid==vehicle)return true;return false;}
    void justSummoned(LocalRealmNpc& s) override {
        switch(s.entry) {
            case toch::kEadric:case toch::kPaletress:argentChampion=s.guid;break;
            case toch::kGryphon:gryphon=s.guid;break;
            case toch::kBlackKnight:blackKnight=s.guid;break;
            default:break;
        }
    }
    void despawn(uint64_t& id){if(auto* m=npcOf(id))despawnOrUnsummon(*m);id=0;}
    LocalRealmNpc* summonHeld(uint32_t e,const toch::Pos& p) {
        auto* s=summon(e,p.x,p.y,p.z,p.o,kLocalSummonManual,0);
        if(s)toc::hold(*this,*s);
        return s;
    }
    /// DoSummonGrandChampion(BossNumber, BossOrder): the champion (passive, not attackable, its home the arena's middle, its
    /// path started through SetData(order, shortver)) and its three minions following it, the announcer's intro line.
    void summonGrandChampion(uint8_t bossNumber,uint8_t bossOrder) {
        if(bossNumber>4||bossOrder>2)return;
        const auto& c=toch::kChampions[bossNumber];
        const bool horde=!toc::alliance(*this);
        toch::Pos spawn=toch::kSpawnPosition;
        if(shortVersion)switch(bossOrder) {
            case 0:spawn={780.43f,607.15f,411.82f,toch::kSpawnPosition.o};break;
            case 1:spawn={768.72f,581.01f,411.92f,toch::kSpawnPosition.o};break;
            default:spawn={784.02f,645.33f,412.39f,toch::kSpawnPosition.o};break;
        }
        if(auto* boss=summonHeld(horde?c.alliance:c.horde,spawn)) {
            champion[bossOrder]=boss->guid;
            boss->homeX=toch::kArenaMiddle.x;boss->homeY=toch::kArenaMiddle.y;boss->homeZ=toch::kArenaMiddle.z;
            setDataOn(*boss,bossOrder,shortVersion?1u:0u);
            for(uint8_t i=0;i<3;++i)if(auto* add=summonHeld(horde?c.minionAlliance:c.minionHorde,spawn)) {
                minion[bossOrder][i]=add->guid;
                add->homeX=toch::kArenaMiddle.x;add->homeY=toch::kArenaMiddle.y;add->homeZ=toch::kArenaMiddle.z;
                moveFollowBy(*add,boss->guid,2.f,float(i+1)*float(M_PI)/2.f);
            }
        }
        if(!shortVersion)talk(c.intro);
    }
    /// DoNeedCleanup: no living character in the instance.
    bool needCleanup() {
        const bool need=toc::players(*this).empty();
        if(!need&&cleaned)cleaned=false;
        return need;
    }
    /// InstanceCleanup: the progress set back to its stage's start, the stage's creatures gone, the announcer back with its
    /// gossip (the reference despawns it with a 3 s respawn at its home - here it walks home and is shown again).
    void instanceCleanup() {
        if(cleaned)return;
        switch(instanceProgress) {
            case toch::kProgressInitial:break;
            case toch::kProgressReachedDest:case toch::kProgressGroupDied1:case toch::kProgressGroupDied2:case toch::kProgressGroupDied3:
                for(int i=0;i<3;++i){for(int j=0;j<3;++j)despawn(minion[i][j]);despawn(champion[i]);}
                goHome(748.309f,619.488f,411.172f);gossip(true);
                instanceProgress=toch::kProgressInitial;
                break;
            case toch::kProgressUnmounted:
                // the champions summoned anew at their side positions, unmounted (SetData(order, 2) - Reset's unmounted branch)
                for(uint8_t i=0;i<3;++i)if(auto* c=npcOf(champion[i])) {
                    const uint32_t e=c->entry;despawnOrUnsummon(*c);champion[i]=0;
                    static constexpr toch::Pos side[3]={{736.695f,650.02f,412.4f,3.f*float(M_PI)/2.f},{756.32f,650.05f,412.4f,3.f*float(M_PI)/2.f},
                                                        {746.5f,650.65f,411.7f,3.f*float(M_PI)/2.f}};
                    if(auto* b=summon(e,side[i].x,side[i].y,side[i].z,side[i].o,kLocalSummonManual,0)){champion[i]=b->guid;setDataOn(*b,i,2);}
                }
                goHome(735.81f,661.92f,412.39f);gossip(false);
                break;
            case toch::kProgressChampionsDead:case toch::kProgressSoldiersDied:
                for(auto& row:soldier)for(auto& s:row)despawn(s);
                if(auto* c=npcOf(argentChampion))doActionOf(*c,-1); // Paletress's memory despawned
                despawn(argentChampion);
                goHome(743.14f,628.77f,411.2f);gossip(true);
                instanceProgress=toch::kProgressChampionsDead;
                break;
            case toch::kProgressArgentChallengeDied:
                despawn(gryphon);
                if(auto* b=npcOf(blackKnight))doActionOf(*b,-1);
                despawn(blackKnight);
                goHome(743.14f,628.77f,411.2f);gossip(true);
                instanceProgress=toch::kProgressArgentChallengeDied;
                break;
            case toch::kProgressFinished:setVisible(false);gossip(false);break;
            default:break;
        }
        toc::gate(*this,toch::kGoMainGate,false);toc::gate(*this,toch::kGoNorthPortcullis,true);
        counter=0;
        saveToDB(); // P16
        events.reset();events.schedule(evCheckPlayers,5000);
        cleaned=true;
    }
    /// The announcer back at its home position (Creature::SetHomePosition + the respawn there), shown and not attackable.
    void goHome(float x,float y,float z) {
        me().homeX=x;me().homeY=y;me().homeZ=z;nearTeleportTo(x,y,z,4.71239f);stopMoving();
        if(hiddenByKnight){hiddenByKnight=false;setVisible(true);}
        setUnitFlag(kLocalUnitFlagNonAttackable,true);
    }
    void updateAI(uint32_t diff) override {
        events.update(diff);
        scheduler.update(diff);
        while(const uint32_t id=events.execute())executeEvent(id);
    }
    void attack(uint64_t id){if(auto* m=npcOf(id))toc::unleash(*this,*m);}
    void groupMoveMiddle(uint8_t group) {
        for(const uint64_t id:minion[group])if(auto* c=npcOf(id)) {
            const float angle=float(urand(0,628))/100.f;
            g.npcMovePoint(*c,0,toch::kArenaMiddle.x+3.f*std::cos(angle),toch::kArenaMiddle.y+3.f*std::sin(angle),toch::kArenaMiddle.z);
        }
    }
    void groupAttack(uint8_t group){for(const uint64_t id:minion[group])attack(id);}
    void executeEvent(uint32_t id) {
        switch(id) {
            case evCheckPlayers:if(needCleanup())instanceCleanup();events.repeat(5000);break;
            case evSummonChampion1:
                temp1=uint8_t(urand(0,4));summonGrandChampion(temp1,0);
                toc::gate(*this,toch::kGoMainGate,true);events.schedule(evCloseGate,6000);
                break;
            case evSummonChampion2:
                do{temp2=uint8_t(urand(0,4));}while(temp1==temp2);
                summonGrandChampion(temp2,1);
                toc::gate(*this,toch::kGoMainGate,true);events.schedule(evCloseGate,6000);
                break;
            case evSummonChampion3: {
                uint8_t number=0;
                do{number=uint8_t(urand(0,4));}while(number==temp1||number==temp2);
                summonGrandChampion(number,2);
                toc::gate(*this,toch::kGoMainGate,true);events.schedule(evCloseGate,6000);
                break;
            }
            case evCloseGate:toc::gate(*this,toch::kGoMainGate,false);break;
            case evYellWelcome2:tirionSay(kTirionWelcome2);events.reschedule(evSummonChampion1,8000);break;
            case evGroup1Move:
                me().orientation=4.714f;tirionSay(kTirionBegin);toc::gate(*this,toch::kGoNorthPortcullis,false);
                groupMoveMiddle(1);events.schedule(evGroup1Attack,3000);
                break;
            case evGroup1Attack:groupAttack(1);counter=0;break;
            case evGroup2Move:groupMoveMiddle(0);events.schedule(evGroup2Attack,3000);break;
            case evGroup2Attack:groupAttack(0);break;
            case evGroup3Move:groupMoveMiddle(2);events.schedule(evGroup3Attack,3000);break;
            case evGroup3Attack:groupAttack(2);break;
            case evChampionsMoveMiddle:
                for(const uint64_t c:champion)if(auto* m=npcOf(c)) {
                    const float angle=float(urand(0,628))/100.f;
                    g.npcMovePoint(*m,4,toch::kArenaMiddle.x+3.f*std::cos(angle),toch::kArenaMiddle.y+3.f*std::sin(angle),toch::kArenaMiddle.z);
                }
                events.schedule(evChampionsMountsAttack,3000);
                break;
            case evChampionsMountsAttack:
                // SPELL_TRAMPLE_AURA 67865 (refused, a periodic dummy on the mounts) is not cast
                for(const uint64_t c:champion)attack(c);
                break;
            case evChampionsMoveSide: {
                static constexpr toch::Pos side[3]={{736.695f,650.02f,412.4f,0},{756.32f,650.05f,412.4f,0},{746.5f,650.65f,411.7f,0}};
                for(uint8_t i=0;i<3;++i)if(auto* c=npcOf(champion[i])){doActionOf(*c,1);g.npcMovePoint(*c,5,side[i].x,side[i].y,side[i].z);}
                events.schedule(evChampionsAttack,15000);
                break;
            }
            case evChampionsAttack:for(const uint64_t c:champion)if(auto* m=npcOf(c)){toc::unleash(*this,*m);doActionOf(*m,2);}break;
            case evGratz:tirionSay(kTirionGratz);toc::gate(*this,toch::kGoNorthPortcullis,true);break;
            case evRestoreGossip:gossip(true);break;
            case evArgentIntro: {
                if(const auto* gate=findNearestGameObject(toch::kGoMainGate,400.f))me().orientation=std::atan2(gate->y-me().y,gate->x-me().x);
                toc::gate(*this,toch::kGoMainGate,true);toc::gate(*this,toch::kGoNorthPortcullis,false);
                for(int8_t i=0;i<3;++i) {
                    const float x=toch::kSpawnPosition.x;
                    const struct { uint32_t e; float dx; } kinds[3]={{toch::kLightwielder,-2.f},{toch::kMonk,0.f},{toch::kPriestess,2.f}};
                    for(int k=0;k<3;++k) {
                        const toch::Pos p{x+kinds[k].dx+float(i-1)*10.f,toch::kSpawnPosition.y,toch::kSpawnPosition.z,toch::kSpawnPosition.o};
                        if(auto* t=summonHeld(kinds[k].e,p)){soldier[i][k]=t->guid;setDataOn(*t,uint32_t(i),0);}
                    }
                }
                events.schedule(evSummonArgent,4000);
                break;
            }
            case evSummonArgent:
                movePoint(0,735.81f,661.92f,412.39f);
                if(auto* boss=summonHeld(eadricPicked?toch::kEadric:toch::kPaletress,toch::kSpawnPosition)) {
                    argentChampion=boss->guid;g.npcMovePoint(*boss,0,746.881f,660.263f,411.7f);
                }
                events.schedule(evCloseGate,5000);events.schedule(evArgentSay1,4000);events.schedule(evSoldierAttack,12500);
                break;
            case evArgentSay1:
                if(auto* a=npcOf(argentChampion))talkBy(*a,eadricPicked?kSayEadricIntro:kSayPaletressIntro1);
                if(!eadricPicked)events.schedule(evArgentSay2,6000);
                break;
            case evArgentSay2:if(auto* a=npcOf(argentChampion))talkBy(*a,kSayPaletressIntro2);break;
            case evSoldierAttack:
                counter=0;
                // REACT_AGGRESSIVE and attackable; the reference leaves the engage to MoveInLineOfSight
                for(auto& row:soldier)for(const uint64_t s:row)if(auto* m=npcOf(s)){m->npcReactState=2;g.npcSetUnitFlags(*m,kLocalUnitFlagNonAttackable|kLocalUnitFlagImmuneToPc,false);}
                tirionSay(kTirionYouMayBegin);
                break;
            case evArgentMoveForward:
                if(auto* b=npcOf(argentChampion))g.npcMovePoint(*b,0,746.881f,635.263f,411.7f);
                events.schedule(evArgentAttack,3000);
                break;
            case evArgentAttack:attack(argentChampion);break;
            case evArgentRunMiddle:
                if(auto* b=npcOf(argentChampion)){g.npcMovePoint(*b,1,747.13f,628.037f,411.2f);events.schedule(evArgentLeaveChest,6000);}
                break;
            case evArgentLeaveChest:
                if(auto* b=npcOf(argentChampion)) {
                    movePoint(0,743.14f,628.77f,411.2f);
                    // [LOOT] (heroic: GO_EADRIC_LOOT_H / GO_PALETRESS_LOOT_H, not run)
                    const uint32_t chest=b->entry==toch::kEadric?toch::kGoEadricLoot:toch::kGoPaletressLoot;
                    g.summonObject(me(),chest,746.59f,618.49f,411.09f,1.42f,90000000u,true,0,0,players());
                }
                events.schedule(evArgentDisappear,4000);events.schedule(evRestoreGossip,15000);
                break;
            case evArgentDisappear:
                if(auto* b=npcOf(argentChampion)) {
                    g.npcMovePoint(*b,0,toch::kSpawnPosition.x,toch::kSpawnPosition.y,toch::kSpawnPosition.z);
                    b->npcDespawnPending=true;b->npcDespawnDelayMs=3000;
                }
                break;
            case evSummonBlackKnight:
                // the Skeletal Gryphon with the Black Knight in its seat: the seat is not kept - the knight is summoned hidden
                // and shown where he leaves it (EVENT_START_BLACK_KNIGHT_SCENE)
                if(auto* v=summon(toch::kGryphon,769.834f,651.915f,447.035f,0.f,kLocalSummonManual,0)) {
                    gryphon=v->guid;v->npcReactState=0;v->orientation=float(M_PI);
                    if(auto* bk=summon(toch::kBlackKnight,v->x,v->y,v->z,float(M_PI),kLocalSummonManual,0)) {
                        blackKnight=bk->guid;bk->npcReactState=0;bk->npcHidden=true;
                    }
                    me().orientation=std::atan2(v->y-me().y,v->x-me().x);
                    talk(kSayKnightIntro);
                }
                break;
            case evBlackKnightScene:
                if(auto* bk=npcOf(blackKnight)) {
                    // ExitVehicle and MoveJump(exitPos, 2, 2): the jump arc is not shown - he is set down at the exit position
                    bk->npcHidden=false;bk->x=751.003357f;bk->y=638.145508f;bk->z=411.570129f;bk->orientation=float(M_PI);g.npcStopMoving(*bk);
                    talkBy(*bk,kSayBkIntro1);
                }
                events.schedule(evBlackKnightCastAnnouncer,2000);
                break;
            case evBlackKnightCastAnnouncer:
                if(auto* bk=npcOf(blackKnight)) {
                    bk->x=745.016f;bk->y=631.506f;bk->z=411.575f;bk->orientation=std::atan2(me().y-bk->y,me().x-bk->x);
                    bk->homeX=bk->x;bk->homeY=bk->y;bk->homeZ=bk->z;g.npcStopMoving(*bk);
                    me().orientation=std::atan2(bk->y-me().y,bk->x-me().x);
                    setUnitFlag(kLocalUnitFlagNonAttackable,false);
                    // AddAura(68306, announcer) (refused: SPELL_ATTR player only) is not cast
                    tirionSay(kTirionBkMeaning);
                }
                events.schedule(evBlackKnightKillAnnouncer,1000);
                break;
            case evBlackKnightKillAnnouncer:
                if(auto* v=npcOf(gryphon))doActionOf(*v,1);
                events.schedule(evBlackKnightMoveForward,4000);
                break;
            case evBlackKnightMoveForward:
                if(auto* bk=npcOf(blackKnight)){bk->npcWalking=true;g.npcMovePoint(*bk,0,746.81f,623.15f,411.42f);talkBy(*bk,kSayBkIntro2);}
                // Unit::Kill(announcer, announcer): the announcer is the local director - hidden instead (see the file head)
                hiddenByKnight=true;setVisible(false);gossip(false);
                events.schedule(evBlackKnightSayTask,14000);
                break;
            case evBlackKnightSayTask:
                if(auto* bk=npcOf(blackKnight)){bk->npcWalking=false;talkBy(*bk,kSayBkIntro3);}
                events.schedule(evBlackKnightAttack,5000);
                break;
            case evBlackKnightAttack:
                if(auto* bk=npcOf(blackKnight)) {
                    bk->npcReactState=2;g.npcSetUnitFlags(*bk,kLocalUnitFlagNonAttackable|kLocalUnitFlagImmuneToPc,false);
                    if(auto* t=toc::nearestPlayer(*this,*bk,200.f)){attackStart(*bk,t->guid);doZoneInCombat(bk);}
                    doActionOf(*bk,1);
                }
                break;
            default:break;
        }
    }
};

// ================================================================ the Grand Champions

// port 34657 boss_grand_champion Northrend/CrusadersColiseum/TrialOfTheChampion/boss_grand_champions.cpp
// port 34701 boss_grand_champion Northrend/CrusadersColiseum/TrialOfTheChampion/boss_grand_champions.cpp
// port 34702 boss_grand_champion Northrend/CrusadersColiseum/TrialOfTheChampion/boss_grand_champions.cpp
// port 34703 boss_grand_champion Northrend/CrusadersColiseum/TrialOfTheChampion/boss_grand_champions.cpp
// port 34705 boss_grand_champion Northrend/CrusadersColiseum/TrialOfTheChampion/boss_grand_champions.cpp
// port 35569 boss_grand_champion Northrend/CrusadersColiseum/TrialOfTheChampion/boss_grand_champions.cpp
// port 35570 boss_grand_champion Northrend/CrusadersColiseum/TrialOfTheChampion/boss_grand_champions.cpp
// port 35571 boss_grand_champion Northrend/CrusadersColiseum/TrialOfTheChampion/boss_grand_champions.cpp
// port 35572 boss_grand_champion Northrend/CrusadersColiseum/TrialOfTheChampion/boss_grand_champions.cpp
// port 35617 boss_grand_champion Northrend/CrusadersColiseum/TrialOfTheChampion/boss_grand_champions.cpp
// a grand champion (boss_grand_champion, npc_escortAI). SetData(order, shortver): its entrance path (the long version
// through the gate and around, the short one from its side) - at its last point SetData(DATA_GRAND_CHAMPION_REACHED_DEST).
// Mounted: Defend renewed (64553's 62719 every 5 s), Charge at a character 8-25 yd away every 4.5-6 s (2.5-4 s first),
// Shield-Breaker at a mounted character 10-30 yd away every 6-8 s (5-8 s), Thrust in melee every 3-5 s; at 1 health it
// leaves its mount (SetData(DATA_MOUNT_DIED)) and walks to the nearest free mount of the other team's kind - a character
// riding over it within 5 yd stuns it (Trample 67867, its line), 15 s later it tries again; on the mount it rides again at
// 50000 health (SetData(DATA_REACHED_NEW_MOUNT)). DoAction 1: unmounted for good (full health, not attackable until
// EVENT_GRAND_CHAMPIONS_ATTACK), DoAction 2: its class abilities - Mage (Fireball 5 s, Blast Wave 12 s / 13 s, Haste 22 s,
// Polymorph 8 s), Shaman (Chain Lightning 16 s, Healing Wave 12 s / 22 s at itself or the lowest friend), Hunter (Shoot then
// Multi-Shot 12 s / 15-20 s), Rogue (Eviscerate 8 s, Fan of Knives 14 s), Warrior (Mortal Strike 8-12 s, Bladestorm 15-20 s,
// Intercept at a character 8-25 yd away 7 s). Unmounted at 1 health: not attackable, SetData(DATA_GRAND_CHAMPION_DIED).
// Deviations (see the file head for the mounted fight): the mechanic immunities of the mounted phase are applied as
// IMMUNITY_MECHANIC; Earth Shield 67530 (proc definition), Hex of Mending 67534 (spell script), Lightning Arrows 66083 (a refused
// periodic dummy) and Rolling Throw (not implemented upstream) are not cast; Poison Bottle 67701 (refused missile) is carried as
// its Poison Bottle area 67594 - 1000 nature every second within 5 yd of the target's spot for 20 s. The creature addon auras
// (62594, 63433) are kept by the runtime's addon auras and not re-added after RemoveAllAuras.
struct PortToc5GrandChampion : LocalCreatureAI {
    enum : uint32_t { kTrampleStun=67867,kMinionsCharge=63010,kNpcShieldBreaker=68504,kThrust=68505,kDefend=62719,
                      kFireball=66042,kBlastWave=66044,kHaste=66045,kPolymorph=66043,kChainLightning=67529,kHealingWave=67528,
                      kMultiShot=66081,kShoot=65868,kEviscerate=67709,kFanOfKnives=67706,kPoisonBottle=67701,kPoisonBottleArea=67594,
                      kMortalStrike=68783,kBladestorm=63784,kIntercept=67540 };
    enum : uint32_t { evMountCharge=1,evShieldBreaker,evThrust,evFindNewMount,
                      evMageFireball=101,evMageBlastWave,evMageHaste,evMagePolymorph,evShamanChainLightning,evShamanHealingWave,
                      evHunterMultiShot,evRogueEviscerate,evRogueFanOfKnives,evRoguePoisonBottle,evWarriorMortalStrike,
                      evWarriorBladestorm,evWarriorIntercept };
    struct Patch { float x,y,z; uint32_t endsMs,nextMs; };
    uint32_t bossOrder=0,defendMs=0,nowMs=0;
    bool mountPhase=true,started=false;
    uint64_t newMount=0,unitTarget=0;
    std::vector<toch::Pos> path;size_t pathIndex=0;
    std::vector<Patch> patches;
    using LocalCreatureAI::LocalCreatureAI;
    bool mounted() const {return !(self->npcMountSet&&self->npcMountOverride==0);}
    void scheduleMountEvents() {
        events.reset();
        events.schedule(evMountCharge,urand(2500,4000));events.schedule(evShieldBreaker,urand(5000,8000));events.schedule(evThrust,urand(3000,5000));
    }
    void initializeAI() override {
        // the constructor: passive, 64553 (its Defend), the mounted events, the mechanic immunities
        mountPhase=true;setReactState(0);scheduleMountEvents();defendMs=0;
        for(const uint32_t mech:{1u,4u,5u,6u,8u,10u,11u,12u,13u,14u,15u,17u,18u,19u,20u,24u,27u,30u})applyMechanicImmunity(mech,true);
        reset();
    }
    void reset() override {
        if(toch::progress(*this)==toch::kProgressUnmounted) {
            doAction(1);doAction(2);
            setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagImmuneToPc,false);
            self->npcMountOverride=0;self->npcMountSet=true;setReactState(2);
        }
    }
    void enterEvadeMode() override {}
    void justEngagedWith(uint64_t) override {if(toch::progress(*this)==toch::kProgressUnmounted)callForHelp();}
    void setData(uint32_t type,uint32_t data) override {
        bossOrder=type;
        if(data>1)return;
        path.clear();
        switch(bossOrder) {
            case 0:
                if(data==0){path.push_back({747.36f,634.07f,411.572f,0});path.push_back({780.43f,607.15f,411.82f,0});}
                path.push_back({785.99f,599.41f,411.92f,0});path.push_back({778.44f,601.64f,411.79f,0});
                break;
            case 1:
                if(data==0){path.push_back({747.35f,634.07f,411.57f,0});path.push_back({768.72f,581.01f,411.92f,0});}
                path.push_back({763.55f,590.52f,411.71f,0});
                break;
            case 2:
                if(data==0){path.push_back({747.35f,634.07f,411.57f,0});path.push_back({784.02f,645.33f,412.39f,0});}
                path.push_back({775.67f,641.91f,411.91f,0});
                break;
            default:return;
        }
        // AddWaypoint ids: the short version starts at waypoint 2
        pathBase=data==0?0u:2u;pathIndex=0;started=true;
        const auto& p=path[0];movePoint(100+pathBase,p.x,p.y,p.z);
    }
    uint32_t pathBase=0;
    void damageTaken(uint64_t,uint32_t& damage) override {
        if(mountPhase) {
            if(!mounted()){damage=0;return;}
            toch::defendTaken(*this,damage);
            if(damage<me().health)return;
            events.reset();
            damage=me().health?me().health-1:0;
            setReactState(0);removeAllAuras();resetAllThreat();stopMoving();
            self->npcMountOverride=0;self->npcMountSet=true;
            setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagImmuneToPc,true);self->npcWalking=true;
            toch::setData(*this,toch::kDataMountDied,bossOrder);
            if(auto* mount=findNearestCreature(mountEntry(),100.f)) {
                newMount=mount->guid;movePoint(7,mount->x,mount->y,mount->z);events.reschedule(evFindNewMount,1000);
            }
            return;
        }
        if(damage<me().health)return;
        mountPhase=true;events.reset();
        damage=me().health?me().health-1:0;
        setReactState(0);removeAllAuras();resetAllThreat();stopMoving();
        setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagImmuneToPc,true);
        toch::setData(*this,toch::kDataGrandChampionDied,bossOrder);
    }
    /// The free mounts the champions take: the other team's kind (a Horde instance's players ride the Battleworg).
    uint32_t mountEntry(){return toc::alliance(*this)?toch::kBattleworg:toch::kWarhorse;}
    uint32_t playerMountEntry(){return toc::alliance(*this)?toch::kWarhorse:toch::kBattleworg;}
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint)return;
        if(id>=100&&started) {
            const uint32_t i=id-100;
            if((i==2&&(bossOrder==1||bossOrder==2))||(i==3&&bossOrder==0))toch::setData(*this,toch::kDataGrandChampionReachedDest,bossOrder);
            if(++pathIndex<path.size()){const auto& p=path[pathIndex];movePoint(100+pathBase+uint32_t(pathIndex),p.x,p.y,p.z);}
            else started=false;
            return;
        }
        if(id==5)self->orientation=3.f*float(M_PI)/2.f;
        else if(id==7)reachedMount();
        else if(id==9)despawnOrUnsummon(me());
    }
    /// MovementInform(POINT, 7): the new mount reached - it is despawned and ridden.
    void reachedMount() {
        auto* mount=creatureUnit(newMount);if(!mount||mount->dead)return;
        self->npcMountOverride=mount->displayId;self->npcMountSet=true;
        despawnOrUnsummon(*mount);
        self->npcWalking=false;self->health=std::min<uint32_t>(50000,self->maxHealth);
        g.tournamentLayerAdd(guid,kDefend,60000,3);defendMs=5000;
        scheduleMountEvents();
        setReactState(2);setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagImmuneToPc,false);
        if(auto* t=toc::nearestPlayer(*this,me(),200.f))attackStart(me(),t->guid);
        doZoneInCombat();
        toch::setData(*this,toch::kDataReachedNewMount,0);
        newMount=0;
    }
    void doAction(int32_t param) override {
        if(param==1) {
            mountPhase=false;newMount=0;
            self->health=self->maxHealth;
            setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagImmuneToPc,true);self->npcWalking=false;
            removeAllAuras();events.reset();
        } else if(param==2)scheduleAbilities();
    }
    void scheduleAbilities() {
        for(const uint32_t mech:{1u,4u,5u,6u,8u,10u,11u,12u,13u,14u,15u,17u,18u,19u,20u,24u,27u,30u})applyMechanicImmunity(mech,false);
        events.reset();
        switch(entry) {
            case 34702:case 35569: // Ambrose Boltspark, Eressea Dawnsinger
                events.reschedule(evMageFireball,5000);events.reschedule(evMageBlastWave,12000);
                events.reschedule(evMageHaste,22000);events.reschedule(evMagePolymorph,8000);
                break;
            case 34701:case 35571: // Colosos, Runok Wildmane (Earth Shield and Hex of Mending refused, not cast)
                events.reschedule(evShamanChainLightning,16000);events.reschedule(evShamanHealingWave,12000);
                break;
            case 34657:case 35570: // Jaelyne Evensong, Zul'tore (Lightning Arrows refused, not cast)
                events.reschedule(evHunterMultiShot,12000);
                break;
            case 34703:case 35617: // Lana Stouthammer, Deathstalker Visceri
                events.reschedule(evRogueEviscerate,8000);events.reschedule(evRogueFanOfKnives,14000);events.reschedule(evRoguePoisonBottle,19000);
                break;
            case 34705:case 35572: // Marshal Jacob Alerius, Mokra the Skullcrusher
                events.reschedule(evWarriorMortalStrike,urand(8000,12000));events.reschedule(evWarriorBladestorm,urand(15000,20000));
                events.reschedule(evWarriorIntercept,7000);
                break;
            default:break;
        }
    }
    void updateAI(uint32_t diff) override {
        nowMs+=diff;
        // the Poison Bottle areas (67594: 1000 nature a second within 5 yd)
        for(auto it=patches.begin();it!=patches.end();) {
            if(nowMs>=it->endsMs){it=patches.erase(it);continue;}
            if(nowMs>=it->nextMs){it->nextMs+=1000;osony::carriedDamageAround(*this,it->x,it->y,it->z,5.f,kPoisonBottleArea,8,1000,1000);}
            ++it;
        }
        if(mountPhase&&mounted()) {
            if(defendMs<=diff){defendMs=5000;g.tournamentLayerAdd(guid,kDefend,60000,3);}else defendMs-=diff;
        }
        if(!updateVictim()&&!newMount)return;
        events.update(diff);
        if(casting()||(entry==34705||entry==35572)&&unitHasAura(guid,kBladestorm))return;
        if(const uint32_t id=events.execute())executeEvent(id);
        doMeleeAttackIfReady();
    }
    void executeEvent(uint32_t id) {
        switch(id) {
            case evFindNewMount: {
                if(unitHasAura(guid,kTrampleStun)){events.repeat(200);break;}
                // the trample hackfix: a character riding its kind of mount within 5 yd stuns the champion
                bool trample=false;
                for(auto* p:toc::players(*this)) {
                    if(distance2(p->x,p->y,p->z,me().x,me().y,me().z)>25.f||!p->vehicleGuid)continue;
                    if(auto* v=creatureUnit(p->vehicleGuid);v&&v->entry==playerMountEntry()) {
                        stopMoving();doCastSelf(kTrampleStun);talk(0); // SpellHit(SPELL_TRAMPLE_STUN): SAY_TRAMPLED
                        trample=true;break;
                    }
                }
                if(trample){events.repeat(15000);break;}
                if(auto* mount=creatureUnit(newMount);mount&&!mount->dead) {
                    if(!(self->npcMotion==1&&self->npcMotionId==7))movePoint(7,mount->x,mount->y,mount->z);
                    events.repeat(200);break;
                }
                if(auto* mount=findNearestCreature(mountEntry(),100.f)) {
                    self->npcWalking=true;newMount=mount->guid;
                    setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagImmuneToPc,true);
                    movePoint(7,mount->x,mount->y,mount->z);events.repeat(200);
                }
                break;
            }
            case evMountCharge:
                if(auto* p=toch::randomPlayerBetween(*this,8.f,25.f)) {
                    const uint64_t target=p->vehicleGuid?p->vehicleGuid:p->guid;
                    resetAllThreat();addThreat(target,10000);attackStart(me(),target);
                    // the charge: set beside its target (the movement of 63010 is not shown), then its carried damage
                    float x,y,z;nearPoint(target,2.f,angleTo(target)+float(M_PI),x,y,z);nearTeleportTo(x,y,z,angleTo(target));
                    toch::mountedHit(*this,*p,kMinionsCharge,8500,true);
                }
                events.repeat(urand(4500,6000));
                break;
            case evShieldBreaker:
                if(auto* p=toch::randomPlayerBetween(*this,10.f,30.f,true))toch::mountedHit(*this,*p,kNpcShieldBreaker,2000,true);
                events.repeat(urand(6000,8000));
                break;
            case evThrust:
                if(auto* p=toch::riderOrPlayer(*this,victim());p&&distanceTo(victim())<=6.f)toch::mountedHit(*this,*p,kThrust,8000,false);
                events.repeat(urand(3000,5000));
                break;
            case evMageFireball:doCastVictim(kFireball);events.repeat(5000);break;
            case evMageBlastWave:doCastAOE(kBlastWave);events.repeat(13000);break;
            case evMageHaste:doCastSelf(kHaste);events.repeat(22000);break;
            case evMagePolymorph:if(const uint64_t t=selectTarget(Select::Random,0,30.f,true))doCast(t,kPolymorph);events.repeat(8000);break;
            case evShamanChainLightning:if(const uint64_t t=selectTarget(Select::Random,0,30.f,true))doCast(t,kChainLightning);events.repeat(16000);break;
            case evShamanHealingWave: {
                uint64_t target=guid;
                if(urand(0,1))if(auto* f=doSelectLowestHpFriendly(40.f))target=f->guid;
                doCast(target,kHealingWave);events.repeat(22000);
                break;
            }
            case evHunterMultiShot:
                if(!unitTarget) {
                    if(const uint64_t t=selectTarget(Select::MinDistance,0,30.f,true)){doCast(t,kShoot);unitTarget=t;}
                    events.repeat(2000);break;
                }
                {
                    const float d=distanceTo(unitTarget);
                    if(playerUnit(unitTarget)&&d>=5.f&&d<=30.f)doCast(unitTarget,kMultiShot);
                    else for(auto* p:toc::players(*this)){const float dp=distanceTo(p->guid);if(dp>=5.f&&dp<=30.f){doCast(p->guid,kMultiShot);break;}}
                    unitTarget=0;
                }
                events.repeat(urand(15000,20000));
                break;
            case evRogueEviscerate:doCastVictim(kEviscerate);events.repeat(8000);break;
            case evRogueFanOfKnives:doCastAOE(kFanOfKnives);events.repeat(14000);break;
            case evRoguePoisonBottle:
                if(const uint64_t t=selectTarget(Select::Random,0,30.f,true)) {
                    float x,y,z;if(unitPosition(t,x,y,z))patches.push_back({x,y,z,nowMs+20000,nowMs+1000});
                }
                events.repeat(19000);
                break;
            case evWarriorMortalStrike:doCastVictim(kMortalStrike);events.repeat(urand(8000,12000));break;
            case evWarriorBladestorm:doCastVictim(kBladestorm);events.repeat(urand(15000,20000));break;
            case evWarriorIntercept:
                for(auto* p:toc::players(*this)) {
                    const float d=std::sqrt(distance2(p->x,p->y,p->z,me().x,me().y,me().z));
                    if(d>=8.f&&d<=25.f){resetAllThreat();addThreat(p->guid,5);doCast(p->guid,kIntercept);break;}
                }
                events.repeat(7000);
                break;
            default:break;
        }
    }
};

// port 35314 npc_toc5_grand_champion_minion Northrend/CrusadersColiseum/TrialOfTheChampion/boss_grand_champions.cpp
// port 35323 npc_toc5_grand_champion_minion Northrend/CrusadersColiseum/TrialOfTheChampion/boss_grand_champions.cpp
// port 35325 npc_toc5_grand_champion_minion Northrend/CrusadersColiseum/TrialOfTheChampion/boss_grand_champions.cpp
// port 35326 npc_toc5_grand_champion_minion Northrend/CrusadersColiseum/TrialOfTheChampion/boss_grand_champions.cpp
// port 35327 npc_toc5_grand_champion_minion Northrend/CrusadersColiseum/TrialOfTheChampion/boss_grand_champions.cpp
// port 35328 npc_toc5_grand_champion_minion Northrend/CrusadersColiseum/TrialOfTheChampion/boss_grand_champions.cpp
// port 35329 npc_toc5_grand_champion_minion Northrend/CrusadersColiseum/TrialOfTheChampion/boss_grand_champions.cpp
// port 35330 npc_toc5_grand_champion_minion Northrend/CrusadersColiseum/TrialOfTheChampion/boss_grand_champions.cpp
// port 35331 npc_toc5_grand_champion_minion Northrend/CrusadersColiseum/TrialOfTheChampion/boss_grand_champions.cpp
// port 35332 npc_toc5_grand_champion_minion Northrend/CrusadersColiseum/TrialOfTheChampion/boss_grand_champions.cpp
// a grand champion's minion (npc_toc5_grand_champion_minion): Defend every 5 s (64100, kept as the 62719 Defend layer),
// engaged - Charge (2.5-4 s, then 4.5-6 s), Shield-Breaker (5-8 s, then 6-8 s), Thrust (3-5 s), as the mounted champion's;
// JustDied: no mount display, despawned 10 s later, SetData(DATA_MOUNT_DIED). Trample 67865 is not cast.
struct PortToc5ChampionMinion : LocalCreatureAI {
    enum : uint32_t { kMinionsCharge=63010,kNpcShieldBreaker=68504,kThrust=68505,kDefend=62719 };
    enum : uint32_t { evMountCharge=1,evShieldBreaker,evThrust };
    int32_t shieldMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {shieldMs=0;events.reset();}
    void justEngagedWith(uint64_t) override {
        events.reset();
        events.schedule(evMountCharge,urand(2500,4000));events.schedule(evShieldBreaker,urand(5000,8000));events.schedule(evThrust,urand(3000,5000));
    }
    void damageTaken(uint64_t,uint32_t& damage) override {toch::defendTaken(*this,damage);}
    void updateAI(uint32_t diff) override {
        if(shieldMs<=int32_t(diff)){g.tournamentLayerAdd(guid,kDefend,60000,3);shieldMs=5000;}else shieldMs-=int32_t(diff);
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evMountCharge:
                if(auto* p=toch::randomPlayerBetween(*this,8.f,25.f)) {
                    const uint64_t target=p->vehicleGuid?p->vehicleGuid:p->guid;
                    resetAllThreat();addThreat(target,10000);attackStart(me(),target);
                    float x,y,z;nearPoint(target,2.f,angleTo(target)+float(M_PI),x,y,z);nearTeleportTo(x,y,z,angleTo(target));
                    toch::mountedHit(*this,*p,kMinionsCharge,8500,true);
                }
                events.repeat(urand(4500,6000));
                break;
            case evShieldBreaker:
                if(auto* p=toch::randomPlayerBetween(*this,10.f,30.f,true))toch::mountedHit(*this,*p,kNpcShieldBreaker,2000,true);
                events.repeat(urand(6000,8000));
                break;
            case evThrust:
                if(auto* p=toch::riderOrPlayer(*this,victim());p&&distanceTo(victim())<=5.5f)toch::mountedHit(*this,*p,kThrust,8000,false);
                events.repeat(urand(3000,5000));
                break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
    void justDied(uint64_t) override {
        self->npcMountOverride=0;self->npcMountSet=true;
        self->npcDespawnPending=true;self->npcDespawnDelayMs=10000;
        toch::setData(*this,toch::kDataMountDied,0);
    }
};

// ================================================================ the Argent Challenge

// port 35119 boss_eadric Northrend/CrusadersColiseum/TrialOfTheChampion/boss_argent_challenge.cpp
// Eadric the Pure: engaged - his aggro line, Radiance at 16 s (16 s), Hammer of the Righteous at 25 s (25 s, a random
// character within 55 yd: his emote and line, Hammer of Justice 66863, then the hammer), SetData(BOSS_ARGENT_CHALLENGE,
// IN_PROGRESS); at 1 health: 68575 (the achievement spell), friendly, his defeat line, out of combat and not attackable,
// SetData(BOSS_ARGENT_CHALLENGE, DONE). Reset: passive, SetData(NOT_STARTED). Deviations:
//  * Radiance 66935 (a refused 3 s cast) is the port's: his emote, 3 s later 66862's 4750-5250 holy at every character within
//    100 yd facing him (spell_eadric_radiance's HasInArc(M_PI, caster) filter), without its blind.
//  * Hammer of the Righteous 66867 (a refused missile) is its impact 66903 (14000 holy) cast 2.5 s later at the target; the
//    character does not get the throw-back (66904 / 66905) and Faceroller (68197) is not kept. Vengeance 66865 (a refused proc
//    aura) is not cast. ENCOUNTER_CREDIT_CAST_SPELL 68574 (the dungeon finder's credit) is not kept.
struct PortEadric : LocalCreatureAI {
    enum : uint32_t { kHammerJustice=66863,kHammerRighteousDamage=66903,kRadianceDamage=66862,kAchievement=68575 };
    enum : uint8_t { kSayAggro=1,kSayEmoteRadiance=2,kSayEmoteHammer=3,kSayHammer=4,kSayKill=5,kSayDefeated=6 };
    enum : uint32_t { evRadiance=1,evHammer };
    bool defeated=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reset();setReactState(0);toch::setData(*this,toch::kBossArgentChallenge,toch::kNotStarted);}
    void movementInform(uint32_t type,uint32_t id) override {if(type==kLocalMotionPoint&&id==1)self->orientation=3.f*float(M_PI)/2.f;}
    void killedUnit(uint64_t victim_) override {if(playerUnit(victim_))talk(kSayKill);}
    void justEngagedWith(uint64_t) override {
        events.reset();events.schedule(evRadiance,16000);events.schedule(evHammer,25000);
        talk(kSayAggro);
        toch::setData(*this,toch::kBossArgentChallenge,toch::kInProgress);
    }
    void enterEvadeMode() override {if(!defeated)LocalCreatureAI::enterEvadeMode();}
    void damageTaken(uint64_t,uint32_t& damage) override {
        if(damage<me().health)return;
        damage=me().health?me().health-1:0;
        if(defeated)return;
        defeated=true;
        doCastAOE(kAchievement,true);
        setFaction(35);events.reset();talk(kSayDefeated); // FACTION_FRIENDLY
        resetAllThreat();setReactState(0);
        setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagImmuneToPc,true);
        toch::setData(*this,toch::kBossArgentChallenge,toch::kDone);
    }
    /// 66862 at every character within 100 yd that faces Eadric (the target's front half towards the caster).
    void radiance() {
        for(auto* p:toc::players(*this)) {
            if(distance2(p->x,p->y,p->z,me().x,me().y,me().z)>100.f*100.f)continue;
            float rel=std::atan2(me().y-p->y,me().x-p->x)-p->orientation;
            while(rel>float(M_PI))rel-=2.f*float(M_PI);
            while(rel<-float(M_PI))rel+=2.f*float(M_PI);
            if(std::fabs(rel)<=float(M_PI)/2.f)osony::carriedDamage(*this,*p,kRadianceDamage,2,4750,5250);
        }
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);scheduler.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evRadiance:
                talk(kSayEmoteRadiance);
                scheduler.schedule(3000,[this](LocalTaskContext&){radiance();});
                events.repeat(16000);
                break;
            case evHammer:
                if(const uint64_t t=selectTarget(Select::Random,0,55.f,true)) {
                    talk(kSayEmoteHammer,t);talk(kSayHammer);
                    doCast(t,kHammerJustice,true);
                    scheduler.schedule(2500,[this,t](LocalTaskContext&){if(playerUnit(t))doCast(t,kHammerRighteousDamage,true);});
                }
                events.repeat(25000);
                break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// port 34928 boss_paletress Northrend/CrusadersColiseum/TrialOfTheChampion/boss_argent_challenge.cpp
// Argent Confessor Paletress: engaged - her aggro line, Holy Fire at 9-12 s (a random character within 30 yd, 9-12 s),
// Smite at 2-3 s (a random character within 50 yd, 3-4 s), SetData(BOSS_ARGENT_CHALLENGE, IN_PROGRESS); below 25 % once: her
// line, Holy Nova 66546, her shield, Summon Memory 66545 and a random memory of the 26 summon spells (JustSummoned:
// SetData(DATA_MEMORY_ENTRY)), Renew from 6-8 s (15-17 s, at herself or the memory); the memory's death (DoAction 1) takes the
// shield off with her line; at 1 health: 68574, friendly, her defeat line, out of combat and not attackable,
// SetData(BOSS_ARGENT_CHALLENGE, DONE). Reset: the memory despawned, passive, SetData(NOT_STARTED). Deviations:
//  * Reflective Shield 66515 (a refused absorb with spell_reflective_shield_aura) is her taking no damage while the memory
//    lives; its 25 % reflection (33619) is not kept. Confess 66680 (refused) is not cast.
//  * The memory summon spells (66543, 66691-66715: refused summons) summon their memory creature directly at her side.
struct PortPaletress : LocalCreatureAI {
    enum : uint32_t { kSmite=66536,kHolyFire=66538,kRenew=66537,kHolyNova=66546,kSummonMemory=66545,kAchievement=68574 };
    enum : uint8_t { kSayAggro=2,kSayMemorySummon=3,kSayMemoryDeath=4,kSayKill=5,kSayDefeated=6 };
    enum : uint32_t { evSmite=1,evHolyFire,evRenew };
    // SummonMemory's uiSpells[] by their summoned memory (66704-66715, 66708 twice, 66691-66703, 66543).
    static constexpr uint32_t kMemories[26]={35041,35042,35043,35044,35046,35047,35048,35049,35050,35051,35052,35045,35045,
                                             35028,35029,35030,35031,35032,35033,35034,35036,35037,35038,35039,35040,34942};
    bool summoned=false,shielded=false,defeated=false;
    uint64_t memory=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        events.reset();summoned=false;shielded=false;
        if(auto* m=creatureUnit(memory);m&&!m->dead)despawnOrUnsummon(*m);
        memory=0;setReactState(0);
        toch::setData(*this,toch::kBossArgentChallenge,toch::kNotStarted);
    }
    void movementInform(uint32_t type,uint32_t id) override {if(type==kLocalMotionPoint&&id==1)self->orientation=3.f*float(M_PI)/2.f;}
    void killedUnit(uint64_t victim_) override {if(playerUnit(victim_))talk(kSayKill);}
    void justEngagedWith(uint64_t) override {
        events.reset();events.schedule(evHolyFire,urand(9000,12000));events.schedule(evSmite,urand(2000,3000));
        self->npcWalking=false;talk(kSayAggro);
        toch::setData(*this,toch::kBossArgentChallenge,toch::kInProgress);
    }
    void enterEvadeMode() override {if(!defeated)LocalCreatureAI::enterEvadeMode();}
    void doAction(int32_t param) override {
        if(param==1){memory=0;shielded=false;talk(kSayMemoryDeath);}
        else if(param==-1){if(auto* m=creatureUnit(memory);m&&!m->dead)despawnOrUnsummon(*m);memory=0;}
    }
    void damageTaken(uint64_t,uint32_t& damage) override {
        if(shielded){damage=0;return;}
        if(damage<me().health)return;
        damage=me().health?me().health-1:0;
        if(defeated)return;
        defeated=true;
        doCastAOE(kAchievement,true);
        setFaction(35);events.reset();talk(kSayDefeated); // FACTION_FRIENDLY
        resetAllThreat();setReactState(0);
        setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagImmuneToPc,true);
        toch::setData(*this,toch::kBossArgentChallenge,toch::kDone);
    }
    void justSummoned(LocalRealmNpc& s) override {toch::setData(*this,toch::kDataMemoryEntry,s.entry);memory=s.guid;}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(!summoned&&healthBelowPct(25)) {
            interruptNonMeleeSpells();talk(kSayMemorySummon);
            doCastAOE(kHolyNova);shielded=true;doCastAOE(kSummonMemory);
            const float a=float(urand(0,628))/100.f;
            summon(kMemories[urand(0,25)],me().x+3.f*std::cos(a),me().y+3.f*std::sin(a),me().z,me().orientation,kLocalSummonTimed,600000);
            events.schedule(evRenew,urand(6000,8000));
            summoned=true;
            return;
        }
        if(casting())return;
        switch(events.execute()) {
            case evSmite:if(const uint64_t t=selectTarget(Select::Random,0,50.f,true))doCast(t,kSmite);events.repeat(urand(3000,4000));break;
            case evHolyFire:if(const uint64_t t=selectTarget(Select::Random,0,30.f,true))doCast(t,kHolyFire);events.repeat(urand(9000,12000));break;
            case evRenew:
                if(!memory)break;
                if(urand(0,1))doCastSelf(kRenew);
                else if(auto* m=creatureUnit(memory);m&&!m->dead)doCast(memory,kRenew);
                events.repeat(urand(15000,17000));
                break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// port 34942 npc_memory Northrend/CrusadersColiseum/TrialOfTheChampion/boss_argent_challenge.cpp
// port 35028 npc_memory Northrend/CrusadersColiseum/TrialOfTheChampion/boss_argent_challenge.cpp
// port 35029 npc_memory Northrend/CrusadersColiseum/TrialOfTheChampion/boss_argent_challenge.cpp
// port 35030 npc_memory Northrend/CrusadersColiseum/TrialOfTheChampion/boss_argent_challenge.cpp
// port 35031 npc_memory Northrend/CrusadersColiseum/TrialOfTheChampion/boss_argent_challenge.cpp
// port 35032 npc_memory Northrend/CrusadersColiseum/TrialOfTheChampion/boss_argent_challenge.cpp
// port 35033 npc_memory Northrend/CrusadersColiseum/TrialOfTheChampion/boss_argent_challenge.cpp
// port 35034 npc_memory Northrend/CrusadersColiseum/TrialOfTheChampion/boss_argent_challenge.cpp
// port 35036 npc_memory Northrend/CrusadersColiseum/TrialOfTheChampion/boss_argent_challenge.cpp
// port 35037 npc_memory Northrend/CrusadersColiseum/TrialOfTheChampion/boss_argent_challenge.cpp
// port 35038 npc_memory Northrend/CrusadersColiseum/TrialOfTheChampion/boss_argent_challenge.cpp
// port 35039 npc_memory Northrend/CrusadersColiseum/TrialOfTheChampion/boss_argent_challenge.cpp
// port 35040 npc_memory Northrend/CrusadersColiseum/TrialOfTheChampion/boss_argent_challenge.cpp
// port 35041 npc_memory Northrend/CrusadersColiseum/TrialOfTheChampion/boss_argent_challenge.cpp
// port 35042 npc_memory Northrend/CrusadersColiseum/TrialOfTheChampion/boss_argent_challenge.cpp
// port 35043 npc_memory Northrend/CrusadersColiseum/TrialOfTheChampion/boss_argent_challenge.cpp
// port 35044 npc_memory Northrend/CrusadersColiseum/TrialOfTheChampion/boss_argent_challenge.cpp
// port 35045 npc_memory Northrend/CrusadersColiseum/TrialOfTheChampion/boss_argent_challenge.cpp
// port 35046 npc_memory Northrend/CrusadersColiseum/TrialOfTheChampion/boss_argent_challenge.cpp
// port 35047 npc_memory Northrend/CrusadersColiseum/TrialOfTheChampion/boss_argent_challenge.cpp
// port 35048 npc_memory Northrend/CrusadersColiseum/TrialOfTheChampion/boss_argent_challenge.cpp
// port 35049 npc_memory Northrend/CrusadersColiseum/TrialOfTheChampion/boss_argent_challenge.cpp
// port 35050 npc_memory Northrend/CrusadersColiseum/TrialOfTheChampion/boss_argent_challenge.cpp
// port 35051 npc_memory Northrend/CrusadersColiseum/TrialOfTheChampion/boss_argent_challenge.cpp
// port 35052 npc_memory Northrend/CrusadersColiseum/TrialOfTheChampion/boss_argent_challenge.cpp
// a memory (npc_memory): passive and not attackable while it grows (SetObjectScale 0.01 -> 1 after 0.5 s, the scale
// not shown), 5 s later attackable and aggressive on the nearest character with the zone; Old Wounds at 8 s (a random character
// within 10 yd, 12 s), Shadows of the Past at 4 s (a random character within 40 yd, 15-20 s), Waking Nightmare at 20-30 s (35 s);
// JustDied: despawned 20 s later, Paletress's DoAction 1.
struct PortMemory : LocalCreatureAI {
    enum : uint32_t { kOldWounds=66620,kShadowsPast=66619,kWakingNightmare=66552 };
    enum : uint32_t { evScale=1,evStartAttack,evOldWounds,evShadowsPast,evWakingNightmare };
    bool initialized=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        if(initialized)return;
        initialized=true;
        events.reset();setReactState(0);setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagImmuneToPc,true);
        events.schedule(evScale,500);
    }
    void justDied(uint64_t) override {
        self->npcDespawnPending=true;self->npcDespawnDelayMs=20000;
        for(auto* p:creaturesWithEntry(toch::kPaletress))if(!p->dead)doActionOf(*p,1);
    }
    void updateAI(uint32_t diff) override {
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evScale:events.schedule(evStartAttack,5000);break;
            case evStartAttack:
                setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagImmuneToPc,false);
                if(auto* t=toc::nearestPlayer(*this,me(),200.f)){attackStart(me(),t->guid);doZoneInCombat();}
                setReactState(2);
                events.schedule(evOldWounds,8000);events.schedule(evShadowsPast,4000);events.schedule(evWakingNightmare,urand(20000,30000));
                break;
            case evOldWounds:if(const uint64_t t=selectTarget(Select::Random,0,10.f,true))doCast(t,kOldWounds,true);events.repeat(12000);break;
            case evShadowsPast:if(const uint64_t t=selectTarget(Select::Random,0,40.f,true))doCast(t,kShadowsPast);events.repeat(urand(15000,20000));break;
            case evWakingNightmare:doCastSelf(kWakingNightmare);events.repeat(35000);break;
            default:break;
        }
        if(updateVictim())doMeleeAttackIfReady();
    }
};

// port 35305 npc_argent_soldier Northrend/CrusadersColiseum/TrialOfTheChampion/boss_argent_challenge.cpp
// port 35307 npc_argent_soldier Northrend/CrusadersColiseum/TrialOfTheChampion/boss_argent_challenge.cpp
// port 35309 npc_argent_soldier Northrend/CrusadersColiseum/TrialOfTheChampion/boss_argent_challenge.cpp
// an Argent soldier (npc_argent_soldier, npc_escortAI): SetData(group): its path - forward to y 660, then its group's
// place (Lightwielder, Monk or Priestess, left, middle or right), facing its side; engaged - the Monk's Flurry of Blows (5 s,
// 12-18 s) and Pummel (7 s, 8-11 s), the Priestess's Holy Smite (5-8 s, 6-8 s) and Shadow Word: Pain (3-6 s, 12-15 s), the
// Lightwielder's Cleave (3-5 s, 6-8 s); JustDied: despawned 10 s later, SetData(DATA_ARGENT_SOLDIER_DEFEATED). 4.1899 the heroic
// parts: the Monk's first lethal blow leaves it at 1 health, delays its events 10 s and is followed by Divine Shield 67251
// (carried: no damage for its 9 s; Final Meditation's slow is not); the Lightwielder's Unbalancing Strike 67237 at 8-12 s
// (12-15 s) on its victim, carried as 120 % of its weapon damage (the defense debuff is not). 4.1900 the Priestess's heroic
// Mind Control 67229 (12 s, 22-30 s) on a random character within 30 yd: carried as the hold stand-in for its 8 s (the
// character loses control; fighting for her is not shown). Deviations: the Priestess's
// Fountain of Light 67194 (a refused summon, with spell_toc5_light_rain) and the Lightwielder's Blazing Light 67247 (a refused
// heal) are not cast.
struct PortArgentSoldier : LocalCreatureAI {
    enum : uint32_t { kFlurryOfBlows=67233,kPummel=67235,kHolySmite=36176,kShadowWordPain=34941,kCleave=15284 };
    enum : uint32_t { evMonkFlurry=1,evMonkPummel,evPriestessSmite,evPriestessSwp,evLightwielderCleave,evLightwielderUnbalancing,
                      evPriestessMindControl };
    static constexpr uint32_t kMindControl=67229;
    uint32_t group=0;size_t point=0;
    bool divineCheck=false;uint32_t divineShieldMs=0; // 4.1899 the Monk's bCheck and its carried Divine Shield
    std::vector<toch::Pos> path;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reset();}
    void setData(uint32_t type,uint32_t) override {
        group=type;path.clear();
        path.push_back({me().x,660.f,411.80f,0});
        static constexpr toch::Pos lightwielder[3]={{716.321f,647.047f,411.93f,0},{742.44f,650.29f,411.79f,0},{772.6314f,651.7f,411.93f,0}},
            monk[3]={{717.86f,649.0f,411.923f,0},{746.73f,650.24f,411.56f,0},{775.567f,648.26f,411.93f,0}},
            priestess[3]={{719.872f,650.94f,411.93f,0},{750.72f,650.20f,411.77f,0},{777.78f,645.70f,411.93f,0}};
        const toch::Pos* to=entry==toch::kLightwielder?lightwielder:entry==toch::kMonk?monk:priestess;
        if(type<3)path.push_back(to[type]);
        self->npcWalking=false;point=0;movePoint(200,path[0].x,path[0].y,path[0].z);
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||id<200)return;
        if(id==201){static constexpr float face[3]={5.4f,4.6f,4.0f};if(group<3)self->orientation=face[group];setHomeHere();return;}
        if(++point<path.size())movePoint(200+uint32_t(point),path[point].x,path[point].y,path[point].z);
    }
    void justEngagedWith(uint64_t) override {
        switch(entry) {
            case toch::kMonk:events.reschedule(evMonkFlurry,5000);events.reschedule(evMonkPummel,7000);if(isHeroic())divineCheck=true;break;
            case toch::kPriestess:events.reschedule(evPriestessSmite,urand(5000,8000));events.reschedule(evPriestessSwp,urand(3000,6000));
                if(isHeroic())events.reschedule(evPriestessMindControl,12000); // 4.1900 IsHeroic()
                break;
            case toch::kLightwielder:
                events.reschedule(evLightwielderCleave,urand(3000,5000));
                if(isHeroic())events.reschedule(evLightwielderUnbalancing,urand(8000,12000)); // 4.1899 IsHeroic()
                break;
            default:break;
        }
    }
    void damageTaken(uint64_t,uint32_t& damage) override {
        if(divineShieldMs){damage=0;return;} // Divine Shield 67251: immune to all schools
        if(divineCheck&&damage>=me().health) {
            divineCheck=false;
            damage=me().health>1?me().health-1:0;
            events.delayEvents(10000);
            divineShieldMs=9000;
        }
    }
    void updateAI(uint32_t diff) override {
        if(divineShieldMs)divineShieldMs=divineShieldMs>diff?divineShieldMs-diff:0;
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evLightwielderUnbalancing:
                if(auto* v=playerUnit(victim()))if(const auto* def=g.content->npc(me().entry)) {
                    const uint32_t raw=uint32_t(std::min<uint64_t>(uint64_t(g.npcMeleeDamage(me(),g.npcWeaponRoll(me(),*def)))*6u/5u,1000000u));
                    g.npcAuraDamage(me(),*v,67237,1,raw,players(),false);
                }
                events.repeat(urand(12000,15000));
                break;
            case evMonkFlurry:doCastSelf(kFlurryOfBlows);events.repeat(urand(12000,18000));break;
            case evMonkPummel:doCastVictim(kPummel);events.repeat(urand(8000,11000));break;
            case evPriestessSmite:doCastVictim(kHolySmite);events.repeat(urand(6000,8000));break;
            case evPriestessSwp:doCastVictim(kShadowWordPain);events.repeat(urand(12000,15000));break;
            case evPriestessMindControl: // SelectTarget(Random, 0, 30.0f, true), CastSpell(SPELL_MIND_CONTROL): 8 s
                if(auto* t=playerUnit(selectTarget(Select::Random,0,30.f,true)))holdPlayer(*t,kMindControl,8000);
                events.repeat(urand(22000,30000));
                break;
            case evLightwielderCleave:doCastVictim(kCleave);events.repeat(urand(6000,8000));break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
    void justDied(uint64_t) override {
        self->npcDespawnPending=true;self->npcDespawnDelayMs=10000;
        toch::setData(*this,toch::kDataArgentSoldierDefeated,0);
    }
};

// ================================================================ the Black Knight

// port 35451 boss_black_knight Northrend/CrusadersColiseum/TrialOfTheChampion/boss_black_knight.cpp
// the Black Knight: DoAction 1 (EVENT_BLACK_KNIGHT_ATTACK) - SetData(BOSS_BLACK_KNIGHT, IN_PROGRESS), his aggro line,
// the announcer raised, phase 1: Plague Strike (7-9 s, 10-12 s), Icy Touch (3.5-7 s, 5-6 s), Death's Respite (13-15 s, a random
// character within 50 yd), Obliterate (11-19 s, 15-17 s). At 1 health in phases 1 and 2 he falls (full health, not
// attackable, stunned, his ghouls exploding, feign death) and rises 5 s later (67691's 67693): phase 2 as a skeleton (his line,
// Army of the Dead, phase 1's abilities without Death's Respite plus Desecration 2-3 s, 14-17 s), phase 3 as a ghost (his line,
// Death's Bite every 2-4 s, Marked for Death every 9 s). JustDied: 68663 (the kill credit), his death line,
// SetData(BOSS_BLACK_KNIGHT, DONE). EnterEvadeMode: despawned. Reset: summons despawned, phase 1, native display, not
// attackable, passive, SetData(BOSS_BLACK_KNIGHT, NOT_STARTED). Deviations:
//  * Raise Dead 67715 / 67705 (refused summons) summon Risen Jaeren Sunsworn (Horde instance) or Risen Arelas Brightstar at the
//    announcer's place; Army of the Dead 67761 (a refused periodic summon, 67762 every 0.75 s for 6 s) summons its eight Risen
//    Champions within 15 yd.
//  * Ghoul Explode 67751 (refused) has each of his ghouls cast Explode 67729; Feign Death 67691 and its rise 67693 are the
//    port's 5 s; the dead look (UNIT_DYNFLAG_DEAD, FEIGN_DEATH) is not shown.
//  * Icy Touch 67718 is carried as its 2925-3075 frost (no Frost Fever); Death's Respite 67745 (a refused 2 s cast) is its
//    67731 damage (8288-8712 shadow) 2 s later at the target, without the knockback; Death's Bite 67808 is carried as its
//    1950-2050 shadow-frost at every character (its stacking damage-taken aura is not kept); Desecration 67778 (a refused
//    missile summoning 35614) is not cast.
//  * The ghoul's zombie yell ("[Zombie] .... . Brains ....", a hardcoded text) is not said.
struct PortBlackKnight : LocalCreatureAI {
    enum : uint32_t { kKillCredit=68663,kPlagueStrike=67724,kObliterate=67725,kMarkedDeath=67823,kGhoulExplode=67729,
                      kIcyTouch=67718,kDeathRespiteDamage=67731,kDeathBite=67808,kModelSkeleton=29846,kModelGhost=21300 };
    enum : uint8_t { kSayAggro=3,kSayPhase2=4,kSayPhase3=5,kSayKill=6,kSayDeath=7 };
    enum : uint32_t { evPlagueStrike=1,evIcyTouch,evDeathRespite,evObliterate,evDeathBite,evMarkedDeath };
    uint8_t phase=1;uint32_t riseMs=0,nativeDisplay=0;bool feigned=false;
    std::vector<uint64_t> summons;
    using LocalCreatureAI::LocalCreatureAI;
    void despawnAll(){for(const uint64_t s:summons)if(auto* m=creatureUnit(s);m&&!m->dead&&!m->npcUnsummoned)despawnOrUnsummon(*m);summons.clear();}
    void reset() override {
        events.reset();despawnAll();phase=1;feigned=false;riseMs=0;
        if(!nativeDisplay)nativeDisplay=self->displayId;else self->displayId=nativeDisplay;
        setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagImmuneToPc,true);setReactState(0);
        toch::setData(*this,toch::kBossBlackKnight,toch::kNotStarted);
    }
    void enterEvadeMode() override {despawnOrUnsummon(me());}
    void damageTaken(uint64_t,uint32_t& damage) override {
        if(g.npcUnitFlags(me())&kLocalUnitFlagNonAttackable){damage=0;return;}
        if(phase<3&&damage>=me().health) {
            damage=0;self->health=self->maxHealth;events.reset();
            setUnitFlag(kLocalUnitFlagNonAttackable,true);removeAllAuras();stopMoving();setCombatMovement(false);
            // SPELL_BK_GHOUL_EXPLODE: the ghouls explode
            for(const uint64_t s:summons)if(auto* m=creatureUnit(s);m&&!m->dead)castSpellBy(*m,0,kGhoulExplode);
            summons.clear();
            feigned=true;riseMs=5000; // SPELL_BK_FEIGN_DEATH 67691 -> 67693 after 5 s
        }
    }
    void doAction(int32_t param) override {
        if(param==-1){despawnAll();return;}
        if(param!=1)return;
        toch::setData(*this,toch::kBossBlackKnight,toch::kInProgress);
        talk(kSayAggro);
        // SPELL_RAISE_DEAD_JAEREN / _ARELAS: the announcer raised where it stood
        if(auto* a=toch::director(*this)) {
            const uint32_t risen=toc::alliance(*this)?toch::kRisenArelas:toch::kRisenJaeren;
            summon(risen,a->x,a->y,a->z,a->orientation,kLocalSummonCorpseTimed,60000);
        }
        events.reset();
        events.schedule(evPlagueStrike,urand(7000,9000));events.schedule(evIcyTouch,urand(3500,7000));
        events.schedule(evDeathRespite,urand(13000,15000));events.schedule(evObliterate,urand(11000,19000));
    }
    /// SpellHitTarget(SPELL_BLACK_KNIGHT_RES): he rises into his next phase.
    void rise() {
        feigned=false;self->health=self->maxHealth;
        setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagImmuneToPc,false);setCombatMovement(true);
        ++phase;
        switch(phase) {
            case 2:
                self->displayId=kModelSkeleton;talk(kSayPhase2);
                // SPELL_ARMY_DEAD: its eight Risen Champions (67762 every 0.75 s for 6 s, within 15 yd)
                for(int i=0;i<8;++i) {
                    const float a=float(urand(0,628))/100.f,d=float(urand(300,1500))/100.f;
                    summon(toch::kRisenChampion,me().x+d*std::cos(a),me().y+d*std::sin(a),me().z,a,kLocalSummonCorpseTimed,30000);
                }
                events.reset();
                events.schedule(evPlagueStrike,urand(7000,9000));events.schedule(evIcyTouch,urand(3500,7000));
                events.schedule(evObliterate,urand(11000,19000));
                break;
            case 3:
                self->displayId=kModelGhost;talk(kSayPhase3);
                events.reset();events.schedule(evDeathBite,2000);events.schedule(evMarkedDeath,1000);
                break;
            default:enterEvadeMode();break;
        }
    }
    void justSummoned(LocalRealmNpc& s) override {
        summons.push_back(s.guid);
        if(auto* t=toc::nearestPlayer(*this,s,200.f)){attackStart(s,t->guid);doZoneInCombat(&s);}
    }
    void summonedCreatureDespawn(LocalRealmNpc& s) override {std::erase(summons,s.guid);}
    void killedUnit(uint64_t victim_) override {if(playerUnit(victim_))talk(kSayKill);}
    void justDied(uint64_t) override {
        doCastAOE(kKillCredit,true);talk(kSayDeath);
        toch::setData(*this,toch::kBossBlackKnight,toch::kDone);
    }
    void updateAI(uint32_t diff) override {
        scheduler.update(diff);
        if(feigned){if(riseMs<=diff){riseMs=0;rise();}else riseMs-=diff;return;}
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evPlagueStrike:doCastVictim(kPlagueStrike);events.repeat(urand(10000,12000));break;
            case evIcyTouch:
                if(auto* p=playerUnit(victim()))osony::carriedDamage(*this,*p,kIcyTouch,16,2925,3075);
                events.repeat(urand(5000,6000));
                break;
            case evDeathRespite:
                if(const uint64_t t=selectTarget(Select::Random,0,50.f,true))
                    scheduler.schedule(2000,[this,t](LocalTaskContext&){if(auto* p=playerUnit(t))osony::carriedDamage(*this,*p,kDeathRespiteDamage,32,8288,8712);});
                events.repeat(urand(13000,15000));
                break;
            case evObliterate:doCastVictim(kObliterate);events.repeat(urand(15000,17000));break;
            case evDeathBite:for(auto* p:toc::players(*this))osony::carriedDamage(*this,*p,kDeathBite,48,1950,2050);events.repeat(urand(2000,4000));break;
            case evMarkedDeath:if(const uint64_t t=selectTarget(Select::Random,0,0.f,true))doCast(t,kMarkedDeath);events.repeat(9000);break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// port 35491 npc_black_knight_skeletal_gryphon Northrend/CrusadersColiseum/TrialOfTheChampion/boss_black_knight.cpp
// the Black Knight's Skeletal Gryphon (npc_escortAI): its script_waypoint path from the summon, despawned at its end, not
// attackable; at point 12 it pauses facing 3.62 and tells the instance it landed (DATA_SKELETAL_GRYPHON_LANDED); DoAction 1
// flies on. Deviations: a vehicle template (107) summoned as a plain creature - the Black Knight's seat is not kept (see the
// director's EVENT_SUMMON_BLACK_KNIGHT); the root, the rotation lock, the mount emote and the flight are not shown.
struct PortBlackKnightGryphon : LocalEscortAI {
    using LocalEscortAI::LocalEscortAI;
    bool started=false;
    void reset() override {
        setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagImmuneToPc,true);setReactState(0);
        despawnAtEnd=true;despawnAtFar=false;
        if(!started){started=true;start(false,0,0);}
    }
    void doAction(int32_t param) override {if(param==1)setEscortPaused(false);}
    void waypointReached(uint32_t pointId) override {
        if(pointId!=12)return;
        setEscortPaused(true);self->orientation=3.62f;
        toch::setData(*this,toch::kDataSkeletalGryphonLanded,0);
    }
};

// port 35545 npc_black_knight_ghoul Northrend/CrusadersColiseum/TrialOfTheChampion/boss_black_knight.cpp
// port 35564 npc_black_knight_ghoul Northrend/CrusadersColiseum/TrialOfTheChampion/boss_black_knight.cpp
// port 35590 npc_black_knight_ghoul Northrend/CrusadersColiseum/TrialOfTheChampion/boss_black_knight.cpp
// a Black Knight ghoul (npc_black_knight_ghoul): the risen announcer leaps at its victim 5-30 yd away (checked every
// 1 s from 1 s); every ghoul claws its victim every 6-8 s (from 3-4 s). Deviations: Leap 67749 (refused) is carried as its
// 1463-1537 physical with the ghoul set beside its victim (the jump arc not shown); Claw 67774 (a refused weapon-percent strike
// with spell_black_knight_ghoul_claw) is its threat reset onto a random character within 30 yd only, the strike being the
// ghoul's melee; Explode 67729 is cast by the Black Knight's port when he falls (SpellHit of 67751).
struct PortBlackKnightGhoul : LocalCreatureAI {
    enum : uint32_t { kLeap=67749 };
    enum : uint32_t { evLeap=1,evClaw };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reset();}
    void justEngagedWith(uint64_t) override {
        events.reset();
        if(entry==toch::kRisenJaeren||entry==toch::kRisenArelas)events.reschedule(evLeap,1000);
        events.reschedule(evClaw,urand(3000,4000));
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evLeap: {
                const uint64_t t=victim();const float d=distanceTo(t);
                if(auto* p=playerUnit(t);p&&d>5.f&&d<30.f) {
                    float x,y,z;nearPoint(t,1.f,angleTo(t)+float(M_PI),x,y,z);nearTeleportTo(x,y,z,angleTo(t));
                    osony::carriedDamage(*this,*p,kLeap,1,1463,1537);
                    break;
                }
                events.repeat(1000);
                break;
            }
            case evClaw:
                resetAllThreat();
                if(const uint64_t t=selectTarget(Select::Random,0,30.f,true)){addThreat(t,100);attackStart(me(),t);}
                events.repeat(urand(6000,8000));
                break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};
