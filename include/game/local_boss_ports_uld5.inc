// boss ports, Ulduar part 5 (map 603): Yogg-Saron - Sara and her three phases, the Ominous Clouds and the Guardians of
// Yogg-Saron, Yogg-Saron himself, the Brain of Yogg-Saron with its three illusions (the Descend into Madness portals, the
// Laughing Skulls, the influence creatures, the three role-play scenes), the Death Orbs and their Death Rays, the Crusher,
// Constrictor and Corruptor Tentacles, the Immortal Guardians, and the four keepers' images; plus Mimiron's hard mode (the
// "Do Not Push This Button", the computer's countdown, the Flames, Frost Bomb, the flame suppressants and the Emergency Fire
// Bots) and go_thorim_lever. The encounter state and the doors are the generated instance tables; DATA_YOGG_SARON_DOORS
// (194773) is opened and closed by Sara, as the reference does.
//
// Sanity (spell_yogg_saron_sanity / _sanity_reduce / _sanity_well_aura / _insane_*): Sanity 63050 and the voice's Sanity Base
// 63786 are refused (a 100-stack aura the realm's auras cannot carry), so a character's sanity is a number kept per instance
// (UlduarYoggState): 100 when the fight starts (or when the character is first met in it), lowered by the amounts of
// spell_yogg_saron_sanity_reduce (Psychosis 9, Malady of the Mind 3, Brain Link 2, a Laughing Skull's Lunatic Gaze 2,
// Yogg-Saron's Lunatic Gaze 4, Induce Madness 100), raised by 20 every 2 s within 6 yd of a Sanity Well. Deviations: no stack
// count is shown (no aura on the character), the Sanity screen effect (63752) is not cast, and a character at 0 is not
// mind-controlled for 60 s (Insane 63120 / 64464 are refused): it dies at once, as the reference's Insane aura ends.

struct uld5 { // a struct: these helpers are members of LocalGameplay::Impl
static constexpr uint32_t kMap=603,kBossFreya=7,kBossHodir=8,kBossMimiron=9,kBossThorim=10,kBossYogg=12;
static constexpr uint32_t kSara=33134,kYogg=33288,kBrain=33890,kCloud=33292,kGuardianOfYs=33136,kCrusher=33966,kConstrictor=33983,
                          kCorruptor=33985,kDescendPortal=34072,kDeathOrb=33882,kDeathRay=33881,kSanityWell=33991,kImmortalGuardian=33988,
                          kMarkedImmortalGuardian=36064,kLaughingSkull=33990,kFreyaKeeper=33410,kHodirKeeper=33411,kMimironKeeper=33412,
                          kThorimKeeper=33413,kVision=33552,kLichKing=33441,kImmolatedChampion=33442,kGarona=33436,kLlane=33437,
                          kNeltharion=33523,kYsera=33495,kMalygos=33535,kAlexstrasza=33536;
static constexpr uint32_t kDoors=194773,kChamberIllusionDoors=194635; // + 0 dragons, 1 Icecrown, 2 Stormwind
static constexpr uint32_t kInsane=63120,kWeakened=64162;
static constexpr float kMiddle[4]={1980.28f,-25.5868f,329.397f,4.712389f};
// ACTION_* of the reference (Misc).
static constexpr int32_t kActionActivateKeeper=-19,kActionUnsummonClouds=-16,kActionDespawnAdds=-15,kActionStartSummoning=-14,
                         kActionYoggAppear=-13,kActionYoggDeath=-12,kActionYoggStartYell=-11,kActionYoggPortalYell=-10,
                         kActionBrainDamaged=-8,kActionRemoveStun=-7,kActionYoggStartP3=-6,kActionShadowBeacon=-4,
                         kActionThorimStartStorm=-3,kActionShatter=-20 /* local: Shattered Illusion's stun (64173 is refused) */,
                         kActionNovaHit=-21 /* local: Shadow Nova (Sara) 65719 hitting Sara */;
static LocalRealmNpc* find(LocalCreatureAI& ai,uint32_t entry) {
    for(auto* m:ai.creaturesWithEntry(entry))if(m&&!m->dead)return m;
    return nullptr;
}
/// Every living character of the creature's instance (the map's player list).
static std::vector<LocalRealmPlayer*> instancePlayers(LocalCreatureAI& ai) {
    std::vector<LocalRealmPlayer*> out;
    const auto& m=ai.me();
    for(auto* p:ai.players())if(p&&!p->dead&&p->health&&p->mapId==m.mapId&&p->instanceId==m.instanceId)out.push_back(p);
    return out;
}
/// A random living character in the main chamber (above z 300: the illusions lie ~100 yd below), optionally within a range
/// of the creature and passing a filter (the reference's player-list loops and their target filters).
static LocalRealmPlayer* randomChamberPlayer(LocalCreatureAI& ai,float range=0.f,const std::function<bool(const LocalRealmPlayer&)>& ok={}) {
    std::vector<LocalRealmPlayer*> list;
    const auto& m=ai.me();
    for(auto* p:instancePlayers(ai)) {
        if(p->z<=300.f)continue;
        if(range>0.f&&distance2(m.x,m.y,m.z,p->x,p->y,p->z)>range*range)continue;
        if(ok&&!ok(*p))continue;
        list.push_back(p);
    }
    return list.empty()?nullptr:list[ai.urand(0,uint32_t(list.size()-1))];
}
/// WorldObject::HasInArc(M_PI, caster) of a character: the point within 90 degrees of its facing.
static bool facing(const LocalRealmPlayer& p,float x,float y) {
    float a=std::atan2(y-p.y,x-p.x)-p.orientation;
    while(a>float(M_PI))a-=float(2*M_PI);
    while(a<-float(M_PI))a+=float(2*M_PI);
    return std::fabs(a)<=float(M_PI)/2.f;
}
/// A spell's damage a port carries (the generator refuses the spell or its script), shown as that spell.
static void carriedDamage(LocalCreatureAI& ai,LocalRealmPlayer& p,uint32_t spell,uint32_t school,uint32_t lo,uint32_t hi) {
    ai.g.npcAuraDamage(ai.me(),p,spell,school,ai.urand(lo,hi),ai.players(),false);
}
};

/// 4.1567 the sanity of the characters in a Yogg-Saron fight, per instance (see the file comment), and the characters a
/// Constrictor Tentacle holds (Squeeze).
struct UlduarYoggState { bool active=false,driveMeCrazy=true; std::unordered_map<uint64_t,int32_t> sanity; std::unordered_map<uint64_t,uint64_t> squeezed; };
std::unordered_map<uint32_t,UlduarYoggState> ulduarYogg;

/// 4.1567 Unit::NearTeleportTo of a character (the illusion teleports 63989 / 63997 / 63998 and Teleport Back 63992).
void uld5TeleportPlayer(LocalRealmPlayer& p,float x,float y,float z,float o) {
    if(p.dead||p.flight.active)return;
    p.x=x;p.y=y;p.z=z;p.orientation=o;p.transportEntry=0;p.portalCooldown=2;++p.positionRevision;finishLocalTeleport(p,*content);
    if(p.castingSpellId)clearCast(p,LocalCastStatus::Interrupted);
}
/// 4.1567 spell_yogg_saron_sanity_reduce / _sanity_well_aura: the character's sanity changed by `delta` (clamped to 0-100);
/// at 0 the character is driven insane - here it dies at once (see the file comment) and "Drive Me Crazy" fails.
void ulduarYoggSanity(LocalRealmNpc& source,LocalRealmPlayer& p,int32_t delta,const std::vector<LocalRealmPlayer*>& players) {
    auto it=ulduarYogg.find(p.instanceId);
    if(it==ulduarYogg.end()||!it->second.active||p.dead||!p.health)return;
    auto& st=it->second;
    auto [s,fresh]=st.sanity.try_emplace(p.guid,100);
    (void)fresh;
    s->second=std::clamp(s->second+delta,0,100);
    if(s->second>0||delta>=0)return;
    st.driveMeCrazy=false; // ACTION_FAILED_DRIVE_ME_CRAZY (the voice's Insane hit)
    LOG_INFO("[LOCAL_INSTANCE_PORT] yogg-saron insane instance=",p.instanceId," player=",p.guid);
    npcAuraDamage(source,p,uld5::kInsane,32,1000000,players,true,false); /* Solo-Balance: a kill or a share of health, never scaled */ // spell_yogg_saron_insane_aura::OnRemove: Unit::Kill
}
/// 4.1567 boss_yoggsaron_descend_portal::OnSpellClick: the portal's illusion (its armor in the reference: 1 the dragons'
/// chamber, 2 Icecrown, 3 Stormwind) takes the clicker there (Teleport to Chamber / Icecrown / Stormwind, spell_target_position);
/// the portal loses its spell click and is gone 1 s later. Returns whether the click was handled.
/// Deviation: the three teleport spells (63997 / 63998 / 63989) are refused: the character is moved by hand.
bool ulduarYoggPortalClicked(LocalRealmPlayer& p,LocalRealmNpc& portal,const std::vector<LocalRealmPlayer*>& players) {
    if(portal.entry!=uld5::kDescendPortal||portal.mapId!=uld5::kMap||!(npcEffectiveFlags(portal)&0x01000000u))return false;
    auto* ai=ensureCreatureAI(portal,players);
    if(!ai)return false;
    const uint32_t illusion=ai->getData(1);
    static constexpr float kTo[3][4]={{2048.63f,-25.5f,239.72f,0.f},{1950.11f,-79.284f,240.f,4.2f},{1954.06f,21.66f,239.71f,2.1f}};
    if(illusion<1||illusion>3)return false;
    const auto& d=kTo[illusion-1];
    uld5TeleportPlayer(p,d[0],d[1],d[2],d[3]);
    // the teleport's Illusion Room 63988 on the character: BE_SPELL_TARGET2 (In His House He Waits Dreaming, whose
    // SCRIPT check reads the brain's current illusion)
    achievementEvent(p,LocalAchievementType::BeSpellTarget2,63988u);
    ai->setData(2,0); // ReplaceAllNpcFlags(UNIT_NPC_FLAG_NONE), DespawnOrUnsummon(1s)
    LOG_INFO("[LOCAL_INSTANCE_PORT] yogg-saron portal instance=",p.instanceId," player=",p.guid," illusion=",illusion);
    return true;
}
/// 4.1567 Flee to the Surface (194625, its goober spell Cancel Illusion Aura 63993): the character is back in the main chamber
/// (Teleport Back 63992, spell_target_position).
void ulduarYoggFleePortalUsed(LocalRealmPlayer& p) {
    if(p.mapId!=uld5::kMap)return;
    uld5TeleportPlayer(p,1924.69f,-25.39f,328.5f,0.f);
}
// ---------------------------------------------------------------- 4.1567 Ulduar: Sara

// port 33134 boss_yoggsaron_sara Northrend/Ulduar/Ulduar/boss_yoggsaron.cpp
/// 4.1567 boss_yoggsaron_sara (ScriptedAI). Reset: friendly, full health, rooted; six Ominous Clouds around her; the keepers
/// whose help was won stand at their posts; the boss NOT_STARTED and the door open (not after a wipe). 5 s after a character
/// comes within 90 yd the fight starts: IN_PROGRESS, the keepers activated, sanity 100 on everyone, her aggro line; phase 1:
/// the door closes at 15 s, then every 4.9 s Sara's Anger (on a Guardian of Yogg-Saron), Sara's Blessing or Sara's Fervor (on
/// a character; two times in three with her line), a cloud farther than 20 yd starts a Guardian every 20 s (2 s sooner per
/// guardian, at least 10 s); berserk at 15 min (Yogg-Saron's emote, Extinguish All Life every 5 s). Only the guardians' Shadow
/// Nova hurts her: at 0 she keeps 1 health and phase 2 begins - faction 16, Yogg-Saron summoned unseen, her four transform
/// lines at 0 / 4 / 25 / 44.5 s (the clouds stop at 4 s and go at 25 s), his spawn yell at 64 s and 0.5 s later he appears,
/// the Brain of Yogg-Saron below and 0.5 s later the opening tentacles (a Crusher, a Constrictor, two Corruptors). Phase 2:
/// Psychosis at once (3.5 s, her line one time in ten), Malady of the Mind at 12 s (20 s), Death Ray at 20 s (22 s, her line
/// every other orb), Brain Link at 18 s (30 s), Crusher Tentacles at 50-60 s, Constrictors at 15-20 s and Corruptors at
/// 30-40 s (each repeat 10 % sooner after every portal wave), the Descend into Madness portals at 60 s (80 s, Yogg-Saron's
/// madness yell): four portals to the next illusion (in a random order, forwards or backwards). An illusion's last influence
/// creature dead: the brain's shattered emote, Shattered Illusion for the rest of the minute, everything delayed by it. The
/// brain at 30 %: phase 3 - Yogg-Saron's phase, the Thorim keeper's storm, the orbs and rays gone, Sara unseen. Yogg-Saron
/// dead: every add gone, she dies. No character within 90 yd (and none alive in an illusion): the wipe - home, unseen, the
/// door opens 20 s later, 30 s later NOT_STARTED and she comes back with her clouds.
/// Deviations:
///  * Sara's Blessing 63134 is refused: the port heals the character 27000-33000 and deals the blessing's 6000 shadow every
///    2 s for 20 s. Sara's Anger / Fervor are cast directly (their target selectors 63744 / 63747 are refused).
///  * The phase-2 spells are refused and carried at once (no cast bars): Psychosis 63795 (7500 shadow, sanity -9 on a random
///    character in the chamber); Malady of the Mind 63830 / 63881 (5000 shadow, sanity -3, and 4 s later the same on a
///    character within 10 yd, hopping on; no fear); Brain Link 63802 (two characters linked 30 s: every second farther than
///    20 yd apart both take Brain Link Damage's 3000 shadow and lose 2 sanity); Death Ray 63891 (the Death Orb is summoned 3
///    yd above her); Constrictor Tentacle 64132 / 64133 (the tentacle is summoned at a random character in the chamber).
///  * Extinguish All Life 64166 is refused: 999999 shadow to every character of the instance every 5 s (not absorbed).
///  * Shattered Illusion 64173 is refused: the tentacles and Yogg-Saron hold still (doAction) for the stun time.
///  * She is not seated on Yogg-Saron (Ride Vehicle 61791 is refused), her transform model 29182 is not shown and she does
///    not hover; the Voice of Yogg-Saron (33280, not spawned here) is not used: its sanity and insanity are kept by the port,
///    its whispers are not sent.
///  * The keepers come when their boss is done (the reference also needs the Observation Ring keeper's gossip,
///    PERSISTENT_DATA_WATCHERS_MASK, which is not ported); the loot mode by keeper count and the 25-man Deafening Roar
///    are not used (10-man).
///  * The timed achievement "Not Getting Older" and the encounter frames are not kept.
struct PortSara : LocalCreatureAI {
    enum : uint32_t { kSarasFervor=63138, kSarasAnger=63147, kSarasBlessing=63134, kPsychosis=63795, kMalady=63830, kMaladyHop=63881,
                      kBrainLinkDamage=63803, kExtinguishAllLife=64166, kTransformModel=29182 };
    enum : uint32_t { kEventDoorsClose=1, kEventP1Summon=2, kEventP1Spells=3, kEventBerserk=4, kEventP2Start=10, kEventSummonCrusher=11,
                      kEventSummonConstrictor=12, kEventSummonCorruptor=13, kEventBrainLink=14, kEventDeathRay=15, kEventMalady=16,
                      kEventPsychosis=17, kEventOpenPortals=18, kEventRemoveStun=19, kEventStartTentacles=20, kEventWipeOpenDoor=40,
                      kEventWipeRespawn=41 };
    enum : uint8_t { kPhaseOne=1, kPhaseTwo=2, kPhaseThree=3, kPhaseWipe=4 };
    enum : uint8_t { kSayAggro=2, kSayFervor=3, kSayAnger=4, kSayKill=5, kSayTransform1=6, kSayTransform2=7, kSayTransform3=8,
                     kSayTransform4=9, kSayDeathRay=10, kSayPsychosis=11 };
    static constexpr float kKeepersPos[4][4]={{1939.32f,42.165f,338.415f,5.17955f},{1939.13f,-90.8332f,338.415f,1.00123f},
                                              {2036.81f,25.6646f,338.415f,3.74227f},{2036.59f,-73.8499f,338.415f,2.34819f}};
    static constexpr float kPortalLoc[10][3]={{1964.60f,-42.71f,325.08f},{1986.94f,-46.21f,324.98f},{1989.50f,-6.70f,325.08f},
        {1965.52f,-8.09f,324.95f},{2000.84f,-25.40f,325.19f},{1960.22f,-26.14f,325.01f},{1976.30f,-47.83f,325.11f},
        {1997.69f,-37.46f,325.04f},{1998.07f,-13.36f,325.17f},{1976.99f,-3.96f,325.17f}};
    uint32_t initFight=1,summonedGuardians=0,p2TalkMs=0;
    bool secondPhase=false,wipeRecovering=false,deathRayAnnounce=true,thirdPhase=false;
    float summonSpeed=1.f;uint8_t currentIllusion=1;bool illusionReversed=false;
    struct Blessing { uint64_t player; uint32_t ms,tick; };
    std::vector<Blessing> blessings;
    struct Malady { uint64_t player; uint32_t ms; };
    std::vector<Malady> maladies;
    struct Link { uint64_t a,b; uint32_t ms,tick; };
    std::vector<Link> links;
    uint32_t wellTick=0;
    using LocalCreatureAI::LocalCreatureAI;
    static constexpr uint32_t kKeeperEntry[4]={uld5::kFreyaKeeper,uld5::kHodirKeeper,uld5::kMimironKeeper,uld5::kThorimKeeper};
    static constexpr uint32_t kKeeperBoss[4]={uld5::kBossFreya,uld5::kBossHodir,uld5::kBossMimiron,uld5::kBossThorim};
    void moveInLineOfSight(uint64_t) override {}
    void despawnEntries(std::initializer_list<uint32_t> entries) {for(const auto e:entries)for(auto* c:creaturesWithEntry(e))despawnOrUnsummon(*c);}
    void despawnAdds() {
        despawnEntries({uld5::kCloud,uld5::kGuardianOfYs,uld5::kCrusher,uld5::kConstrictor,uld5::kCorruptor,uld5::kDescendPortal,
                        uld5::kDeathOrb,uld5::kDeathRay,uld5::kImmortalGuardian,uld5::kMarkedImmortalGuardian,uld5::kSanityWell});
        if(auto* b=uld5::find(*this,uld5::kBrain))doActionOf(*b,uld5::kActionDespawnAdds);
        despawnEntries({uld5::kBrain,uld5::kYogg});
    }
    /// SetData on a creature just summoned (its port bound first, so the value reaches it).
    void dataTo(LocalRealmNpc& c,uint32_t id,uint32_t v) {const uint64_t cg=c.guid;if(!g.bindAI(c,players()))g.ensureCreatureAI(c,players());if(auto* cc=creatureUnit(cg))setDataOn(*cc,id,v);}
    void spawnClouds() {
        for(int i=0;i<6;++i) {
            const float zPlus=i>2?float(i-2)*1.6f:0.f;
            if(i%2)summon(uld5::kCloud,me().x+8.f+float(i)*7.f,me().y+8.f+float(i)*7.f,326.f+zPlus,0.f,kLocalSummonManual,0);
            else summon(uld5::kCloud,me().x-8.f-float(i)*7.f,me().y-8.f-float(i)*7.f,326.f+zPlus,0.f,kLocalSummonManual,0);
        }
    }
    /// UpdateKeeperSpawns (see the deviations: a keeper's boss done stands for its watcher bit).
    void updateKeeperSpawns() {
        if(!me().instanceId)return;
        for(int i=0;i<4;++i)
            if(bossState(kKeeperBoss[i])==kLocalBossDone&&!uld5::find(*this,kKeeperEntry[i]))
                summon(kKeeperEntry[i],kKeepersPos[i][0],kKeepersPos[i][1],kKeepersPos[i][2],kKeepersPos[i][3],kLocalSummonManual,0);
    }
    uint32_t keeperCount() {uint32_t n=0;for(int i=0;i<4;++i)if(me().instanceId&&bossState(kKeeperBoss[i])==kLocalBossDone)++n;return n;}
    void reset() override {
        sightAggro=false;
        despawnAdds();
        events.reset();
        const bool done=me().instanceId&&bossState(uld5::kBossYogg)==kLocalBossDone;
        if(!wipeRecovering&&!done){setVisible(true);spawnClouds();updateKeeperSpawns();}
        setFaction(35);
        me().health=me().maxHealth;
        setCombatMovement(false);stopMoving();
        initFight=1;summonedGuardians=0;p2TalkMs=0;secondPhase=false;thirdPhase=false;deathRayAnnounce=true;summonSpeed=1.f;
        currentIllusion=uint8_t(urand(1,3));illusionReversed=urand(0,1)!=0;
        blessings.clear();maladies.clear();links.clear();
        auto& st=g.ulduarYogg[me().instanceId];
        st.active=false;st.sanity.clear();st.squeezed.clear();st.driveMeCrazy=true;
        if(me().instanceId&&!wipeRecovering) {
            if(bossState(uld5::kBossYogg)!=kLocalBossDone)setBossState(uld5::kBossYogg,kLocalBossNotStarted);
            uld3::goState(*this,uld5::kDoors,0); // GO_STATE_ACTIVE
        }
    }
    void initFightWith(uint64_t) {
        if(!me().instanceId)return;
        startTimedAchievement(21001); // 4.1895 InitFight: DoStartTimedAchievement(EVENT, CRITERIA_NOT_GETTING_OLDER)
        setBossState(uld5::kBossYogg,kLocalBossInProgress);
        auto& st=g.ulduarYogg[me().instanceId];
        st.active=true;st.sanity.clear();st.driveMeCrazy=true;
        for(auto* p:uld5::instancePlayers(*this))st.sanity[p->guid]=100; // the voice's Sanity Base 63786
        for(auto* c:creaturesWithEntry(uld5::kGuardianOfYs))doZoneInCombat(c);
        for(const auto e:kKeeperEntry)if(auto* k=uld5::find(*this,e))doActionOf(*k,uld5::kActionActivateKeeper);
        events.setPhase(kPhaseOne);
        events.schedule(kEventDoorsClose,15000,0,kPhaseOne);
        events.schedule(kEventBerserk,15*60*1000);
        events.schedule(kEventP1Summon,1,0,kPhaseOne);
        talk(kSayAggro);
    }
    void informCloud() {
        LocalRealmNpc* pick=nullptr;
        for(auto* c:creaturesWithEntry(uld5::kCloud)) {
            if(c->dead||distance2(me().x,me().y,me().z,c->x,c->y,c->z)<20.f*20.f)continue;
            if(!pick||urand(0,1))pick=c;
        }
        if(pick)doActionOf(*pick,uld5::kActionStartSummoning);
    }
    void spawnTentacle(uint32_t entry_) {
        const float dist=float(urand(38,48)),o=float(urand(0,6283))/1000.f;
        // Map::GetHeight(x, y, 330) - 4.1659 from the host's loaded scene; where it is not loaded, the chamber floor's
        // slope (the Immortal Guardians' spawn height) stands in, as before.
        const float sx=me().x+dist*std::cos(o),sy=me().y+dist*std::sin(o);
        const float sz=g.groundZOr(me().mapId,sx,sy,330.f,327.2f+(dist-38.f)/6.5f);
        if(auto* t=summon(entry_,sx,sy,sz,0.f,kLocalSummonCorpseTimed,5000))
            doActionOf(*t,100); // the tentacle's own Tentacle Erupt / Void Zone casts and EMOTE_ONESHOT_EMERGE
    }
    void spawnConstrictor() {
        auto& st=g.ulduarYogg[me().instanceId];
        auto* p=uld5::randomChamberPlayer(*this,0.f,[&](const LocalRealmPlayer& q){return !st.squeezed.count(q.guid);});
        if(!p)return;
        const uint64_t target=p->guid;
        if(auto* t=summon(uld5::kConstrictor,p->x,p->y,p->z,0.f,kLocalSummonCorpseTimed,5000)) {
            const uint64_t id=t->guid;
            if(auto* tt=creatureUnit(id))dataTo(*tt,1,uint32_t(target&0xffffffffu));
            if(auto* t2=creatureUnit(id))dataTo(*t2,2,uint32_t(target>>32));
        }
    }
    void addPortals() {
        summonSpeed-=0.1f;
        for(int i=0;i<raidMode<int>(4,10);++i) // 4.1899 RAID_MODE(4, 10)
            if(auto* c=summon(uld5::kDescendPortal,kPortalLoc[i][0],kPortalLoc[i][1],kPortalLoc[i][2],0.f,kLocalSummonTimed,25000))
                dataTo(*c,1,currentIllusion); // SetArmor(_currentIllusion); its Teleport Portal Visual is the portal's own cast
        if(auto* b=uld5::find(*this,uld5::kBrain))doActionOf(*b,currentIllusion);
        if(illusionReversed)currentIllusion=currentIllusion==3?1:uint8_t(currentIllusion+1);
        else currentIllusion=currentIllusion==1?3:uint8_t(currentIllusion-1);
    }
    void killedUnit(uint64_t who) override {if(playerUnit(who))talk(kSayKill);}
    uint32_t getData(uint32_t id) override {return id==1?keeperCount():id==3?(secondPhase?1u:0u):4u;}
    void tentaclesAndYogg(int32_t action) {
        for(const auto e:{uld5::kCrusher,uld5::kConstrictor,uld5::kCorruptor,uld5::kYogg})for(auto* c:creaturesWithEntry(e))if(!c->dead)doActionOf(*c,action);
    }
    void doAction(int32_t param) override {
        if(param==4){updateKeeperSpawns();return;} // ACTION_SARA_UPDATE_SUMMON_KEEPERS
        if(param==uld5::kActionNovaHit){novaHit();return;}
        if(param==uld5::kActionBrainDamaged) {
            tentaclesAndYogg(uld5::kActionRemoveStun);
            if(auto* y=uld5::find(*this,uld5::kYogg))doActionOf(*y,uld5::kActionYoggStartP3);
            if(auto* t=uld5::find(*this,uld5::kThorimKeeper))doActionOf(*t,uld5::kActionThorimStartStorm);
            despawnEntries({uld5::kDeathOrb,uld5::kDeathRay});
            events.setPhase(kPhaseThree);thirdPhase=true;
            removeAllAuras();
            setVisible(false);
            return;
        }
        if(param==uld5::kActionYoggDeath) {
            despawnEntries({uld5::kCloud,uld5::kGuardianOfYs,uld5::kCrusher,uld5::kConstrictor,uld5::kCorruptor,uld5::kDescendPortal,
                            uld5::kDeathOrb,uld5::kDeathRay,uld5::kImmortalGuardian,uld5::kMarkedImmortalGuardian,uld5::kSanityWell,
                            uld5::kFreyaKeeper,uld5::kHodirKeeper,uld5::kMimironKeeper,uld5::kThorimKeeper});
            if(auto* b=uld5::find(*this,uld5::kBrain))doActionOf(*b,uld5::kActionDespawnAdds);
            despawnEntries({uld5::kBrain});
            g.ulduarYogg[me().instanceId].active=false;
            g.npcKillSelf(me(),players());
            return;
        }
        if(param<=0)return;
        // An illusion shattered: param is the stun time.
        if(auto* b=uld5::find(*this,uld5::kBrain))talkOf(*b,0); // EMOTE_YOGG_SARON_BRAIN_SHATTERED
        const uint32_t until=events.timeUntil(kEventOpenPortals);
        const uint32_t portalTime=until==LocalBossEventMap::kNever?0u:until;
        events.delayEvents(uint32_t(param)+100u);
        events.reschedule(kEventOpenPortals,portalTime,0,kPhaseTwo);
        events.schedule(kEventRemoveStun,uint32_t(param),0,kPhaseTwo);
        tentaclesAndYogg(uld5::kActionShatter); // deviation: Shattered Illusion 64173 (refused)
    }
    void novaHit() {
        if(!me().instanceId||bossState(uld5::kBossYogg)!=kLocalBossInProgress||secondPhase||me().dead)return;
        uint32_t damage=25000; // Shadow Nova 65719
        if(me().health>damage){me().health-=damage;return;}
        secondPhase=true;
        me().health=1; // left at 1 health through the transformation dialogue
        events.setPhase(kPhaseTwo);
        setFaction(16);
        if(auto* y=summon(uld5::kYogg,me().x,me().y,me().z,float(M_PI),kLocalSummonManual,0))y->npcHidden=true; // SetVisible(false)
        p2TalkMs=1;
        talk(kSayTransform1);
    }
    void damageTaken(uint64_t,uint32_t& damage) override {damage=0;} // only the guardians' Shadow Nova (novaHit)
    /// HasAlivePlayerInIllusion: a living character below z 300 within 200 yd (2D).
    bool playerInIllusion() {
        for(auto* p:uld5::instancePlayers(*this))if(p->z<300.f&&distance2(me().x,me().y,0.f,p->x,p->y,0.f)<=200.f*200.f)return true;
        return false;
    }
    void wipe() {
        LOG_INFO("[LOCAL_INSTANCE_PORT] yogg-saron wipe instance=",me().instanceId);
        nearTeleportTo(me().homeX,me().homeY,me().homeZ,me().orientation);
        wipeRecovering=true;
        reset();
        setVisible(false);
        events.setPhase(kPhaseWipe);
        events.schedule(kEventWipeOpenDoor,20000,0,kPhaseWipe);
        events.schedule(kEventWipeRespawn,30000,0,kPhaseWipe);
    }
    void updateCarried(uint32_t diff) {
        for(auto it=blessings.begin();it!=blessings.end();) {
            auto* p=playerUnit(it->player);
            if(!p||p->dead){it=blessings.erase(it);continue;}
            if(it->tick>diff)it->tick-=diff;else{it->tick+=2000;uld5::carriedDamage(*this,*p,kSarasBlessing,32,6000,6000);}
            if(it->ms>diff){it->ms-=diff;++it;}else it=blessings.erase(it);
        }
        for(size_t i=0;i<maladies.size();) {
            auto& m=maladies[i];
            if(m.ms>diff){m.ms-=diff;++i;continue;}
            const uint64_t from=m.player;
            maladies.erase(maladies.begin()+long(i));
            auto* src=playerUnit(from);
            if(!src)continue;
            std::vector<LocalRealmPlayer*> near;
            for(auto* p:uld5::instancePlayers(*this))if(p->guid!=from&&distance2(src->x,src->y,src->z,p->x,p->y,p->z)<=10.f*10.f)near.push_back(p);
            if(near.empty())continue;
            auto* q=near[urand(0,uint32_t(near.size()-1))];
            uld5::carriedDamage(*this,*q,kMaladyHop,32,5000,5000);
            g.ulduarYoggSanity(me(),*q,-3,players());
            maladies.push_back({q->guid,4000});
        }
        for(auto it=links.begin();it!=links.end();) {
            auto* a=playerUnit(it->a);auto* b=playerUnit(it->b);
            if(!a||!b||a->dead||b->dead||std::fabs(a->z-b->z)>10.f||it->ms<=diff){it=links.erase(it);continue;}
            it->ms-=diff;
            if(it->tick>diff){it->tick-=diff;++it;continue;}
            it->tick+=1000;
            if(distance2(a->x,a->y,a->z,b->x,b->y,b->z)>20.f*20.f) {
                uld5::carriedDamage(*this,*b,kBrainLinkDamage,32,3000,3000);g.ulduarYoggSanity(me(),*b,-2,players());
                uld5::carriedDamage(*this,*a,kBrainLinkDamage,32,3000,3000);g.ulduarYoggSanity(me(),*a,-2,players());
            }
            ++it;
        }
        // spell_yogg_saron_sanity_well_aura: +20 every 2 s within 6 yd of a Sanity Well.
        if(wellTick>diff){wellTick-=diff;return;}
        wellTick=2000;
        const auto wells=creaturesWithEntry(uld5::kSanityWell);
        if(wells.empty())return;
        for(auto* p:uld5::instancePlayers(*this))
            for(const auto* w:wells)if(!w->dead&&distance2(w->x,w->y,w->z,p->x,p->y,p->z)<=6.f*6.f){g.ulduarYoggSanity(me(),*p,20,players());break;}
    }
    void updateAI(uint32_t diff) override {
        if(wipeRecovering) {
            events.update(diff);
            while(const uint32_t id=events.execute()) {
                if(id==kEventWipeOpenDoor)uld3::goState(*this,uld5::kDoors,0);
                else if(id==kEventWipeRespawn) {
                    uld3::goState(*this,uld5::kDoors,0);
                    if(me().instanceId&&bossState(uld5::kBossYogg)!=kLocalBossDone)setBossState(uld5::kBossYogg,kLocalBossNotStarted);
                    setVisible(true);spawnClouds();updateKeeperSpawns();
                    events.reset();wipeRecovering=false;
                }
            }
            return;
        }
        if(me().dead)return;
        if(initFight) {
            if(me().instanceId&&bossState(uld5::kBossYogg)==kLocalBossDone)return;
            initFight+=diff;
            if(initFight>5000) {
                if(auto* p=uld5::randomChamberPlayer(*this,90.f)){initFight=0;initFightWith(p->guid);}
                else initFight=1;
            }
            return;
        }
        if(!uld5::randomChamberPlayer(*this,90.f)&&!playerInIllusion()){wipe();return;}
        updateCarried(diff);
        if(p2TalkMs) {
            p2TalkMs+=diff;
            if(p2TalkMs>=4000&&p2TalkMs<20000) {
                for(auto* c:creaturesWithEntry(uld5::kCloud))doActionOf(*c,uld5::kActionUnsummonClouds);
                talk(kSayTransform2);p2TalkMs=20000;
            } else if(p2TalkMs>=25000&&p2TalkMs<40000) {
                despawnEntries({uld5::kCloud});talk(kSayTransform3);p2TalkMs=40000;
            } else if(p2TalkMs>=44500&&p2TalkMs<60000) {
                talk(kSayTransform4);p2TalkMs=60000;
            } else if(p2TalkMs>=64000) {
                if(auto* y=uld5::find(*this,uld5::kYogg))doActionOf(*y,uld5::kActionYoggStartYell);
                p2TalkMs=0;
                events.schedule(kEventP2Start,500,0,kPhaseTwo);
            }
            return;
        }
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case kEventDoorsClose:
                uld3::goState(*this,uld5::kDoors,1); // GO_STATE_READY
                events.schedule(kEventP1Spells,1,1,kPhaseOne);
                break;
            case kEventP1Summon:
                events.repeat(20000-std::min<uint32_t>(summonedGuardians,5)*2000);
                ++summonedGuardians;
                informCloud();
                break;
            case kEventP1Spells: {
                const uint32_t pick=urand(0,2); // RAND(Anger, Blessing, Favor)
                if(urand(0,2)){if(pick==0)talk(kSayAnger);else if(pick==2)talk(kSayFervor);}
                if(pick==0) {
                    std::vector<LocalRealmNpc*> guards;
                    for(auto* c:creaturesWithEntry(uld5::kGuardianOfYs))if(!c->dead)guards.push_back(c);
                    if(!guards.empty()){auto* t=guards[urand(0,uint32_t(guards.size()-1))];setFacing(angleTo(t->guid));castSpell(t->guid,kSarasAnger);}
                } else if(auto* p=uld5::randomChamberPlayer(*this)) {
                    setFacing(angleTo(p->guid));
                    if(pick==2)castSpell(p->guid,kSarasFervor);
                    else {
                        // deviation: Sara's Blessing 63134 (refused) - its heal and its periodic shadow carried
                        p->health=std::min(p->maxHealth,p->health+urand(27000,33000));
                        blessings.push_back({p->guid,20000,2000});
                    }
                }
                events.repeat(4900);
                break;
            }
            case kEventP2Start:
                if(auto* y=uld5::find(*this,uld5::kYogg))doActionOf(*y,uld5::kActionYoggAppear);
                events.reschedule(kEventStartTentacles,500,0,kPhaseTwo);
                summon(uld5::kBrain,1981.3f,-25.43f,265.f,0.f,kLocalSummonManual,0);
                break;
            case kEventMalady:
                if(auto* p=uld5::randomChamberPlayer(*this)) {
                    uld5::carriedDamage(*this,*p,kMalady,32,5000,5000);
                    g.ulduarYoggSanity(me(),*p,-3,players());
                    maladies.push_back({p->guid,4000});
                }
                events.repeat(20000);
                break;
            case kEventPsychosis:
                if(urand(0,9)==0)talk(kSayPsychosis);
                if(auto* p=uld5::randomChamberPlayer(*this)) {
                    uld5::carriedDamage(*this,*p,kPsychosis,32,7500,7500);
                    g.ulduarYoggSanity(me(),*p,-9,players());
                }
                events.repeat(3500);
                break;
            case kEventDeathRay:
                if(deathRayAnnounce)talk(kSayDeathRay);
                deathRayAnnounce=!deathRayAnnounce;
                summon(uld5::kDeathOrb,me().x,me().y,me().z+3.f,0.f,kLocalSummonManual,0);
                events.repeat(22000);
                break;
            case kEventSummonCrusher: spawnTentacle(uld5::kCrusher);events.repeat(uint32_t(float(50000+urand(0,10000))*summonSpeed));break;
            case kEventSummonConstrictor: spawnConstrictor();events.repeat(uint32_t(float(15000+urand(0,5000))*summonSpeed));break;
            case kEventSummonCorruptor: spawnTentacle(uld5::kCorruptor);events.repeat(uint32_t(float(30000+urand(0,10000))*summonSpeed));break;
            case kEventBrainLink:
                if(auto* a=uld5::randomChamberPlayer(*this)) {
                    const uint64_t ag=a->guid;const float ax=a->x,ay=a->y,az=a->z;
                    std::vector<LocalRealmPlayer*> other;
                    for(auto* p:uld5::instancePlayers(*this))if(p->guid!=ag&&distance2(ax,ay,az,p->x,p->y,p->z)<=50.f*50.f)other.push_back(p);
                    if(!other.empty())links.push_back({ag,other[urand(0,uint32_t(other.size()-1))]->guid,30000,1000});
                }
                events.repeat(30000);
                break;
            case kEventOpenPortals:
                addPortals();
                if(auto* y=uld5::find(*this,uld5::kYogg))doActionOf(*y,uld5::kActionYoggPortalYell);
                events.repeat(80000);
                break;
            case kEventRemoveStun: tentaclesAndYogg(uld5::kActionRemoveStun);break;
            case kEventStartTentacles:
                me().health=me().maxHealth;me().orientation=float(M_PI);
                spawnTentacle(uld5::kCrusher);spawnConstrictor();spawnTentacle(uld5::kCorruptor);spawnTentacle(uld5::kCorruptor);
                events.schedule(kEventMalady,12000,0,kPhaseTwo);
                events.schedule(kEventPsychosis,1,0,kPhaseTwo);
                events.schedule(kEventDeathRay,20000,0,kPhaseTwo);
                events.schedule(kEventSummonCrusher,urand(50000,60000),0,kPhaseTwo);
                events.schedule(kEventSummonConstrictor,urand(15000,20000),0,kPhaseTwo);
                events.schedule(kEventSummonCorruptor,30000+urand(0,10000),0,kPhaseTwo);
                events.schedule(kEventBrainLink,18000,0,kPhaseTwo);
                events.schedule(kEventOpenPortals,60000,0,kPhaseTwo);
                break;
            case kEventBerserk:
                if(auto* y=uld5::find(*this,uld5::kYogg))talkOf(*y,8); // EMOTE_YOGG_SARON_BERSERK
                for(auto* p:uld5::instancePlayers(*this))g.npcAuraDamage(me(),*p,kExtinguishAllLife,32,999999,players(),true);
                events.repeat(5000);
                break;
            default: break;
        }
    }
};

// port 33292 boss_yoggsaron_cloud Northrend/Ulduar/Ulduar/boss_yoggsaron.cpp
/// 4.1567 boss_yoggsaron_cloud (npc_escortAI): Cloud Visual on itself; it circles Sara's spot at its own distance (waypoints a
/// yard of angle apart, clockwise or not by its side); every 0.5 s a character within 6 yd (while it is not summoning) makes it
/// speak to that character and summon a Guardian of Yogg-Saron; Sara's ACTION_START_SUMMONING does the same. Its summons are
/// corpse-despawn. ACTION_UNSUMMON_CLOUDS removes its auras.
/// Deviations: Summon Guardian of Yogg-Saron 63031 is refused: the port summons the guardian where it floats (no cast); Hodir's
/// Flash Freeze on the character is not checked.
struct PortYoggCloud : LocalCreatureAI {
    enum : uint32_t { kCloudVisual=63084 };
    float radius=0.f,angle=0.f;int32_t step=0,points=0;bool clockwise=false,started=false,summoning=false;uint32_t checkMs=0,summonMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {sightAggro=false;setReactState(0);doCastSelf(kCloudVisual,true);checkMs=0;summoning=false;}
    void moveInLineOfSight(uint64_t) override {}
    void next() {
        if(points<=0)return;
        step=(step+1)%(points+1);
        const float a=clockwise?float(2*M_PI)-float(2*M_PI)/float(points)*float(step):float(2*M_PI)/float(points)*float(step);
        movePoint(uint32_t(step+1),uld5::kMiddle[0]+radius*std::cos(a),uld5::kMiddle[1]+radius*std::sin(a),me().z);
    }
    void movementInform(uint32_t,uint32_t id) override {if(started&&id==uint32_t(step+1))next();}
    void summonGuardian(uint64_t who) {
        summoning=true;
        if(who)talk(0,who);
        if(auto* gd=summon(uld5::kGuardianOfYs,me().x,me().y,me().z,me().orientation,kLocalSummonCorpse,0))doZoneInCombat(gd);
        summonMs=1000;
    }
    void doAction(int32_t param) override {
        if(param==uld5::kActionUnsummonClouds)removeAllAuras();
        else if(param==uld5::kActionStartSummoning)summonGuardian(0);
    }
    void updateAI(uint32_t diff) override {
        if(!started) {
            started=true;
            radius=std::hypot(me().x-uld5::kMiddle[0],me().y-uld5::kMiddle[1]);
            points=std::max(1,int32_t(radius));
            clockwise=me().x<=uld5::kMiddle[0];
            angle=std::atan2(me().y-uld5::kMiddle[1],me().x-uld5::kMiddle[0]);
            step=-1;next();
        }
        if(summoning){if(summonMs>diff)summonMs-=diff;else summoning=false;} // JustSummoned: _isSummoning = false
        checkMs+=diff;
        if(checkMs<500||summoning)return;
        checkMs=0;
        for(auto* p:uld5::instancePlayers(*this))
            if(distance2(me().x,me().y,me().z,p->x,p->y,p->z)<=6.f*6.f){summonGuardian(p->guid);break;}
    }
};

// port 33136 boss_yoggsaron_guardian_of_ys Northrend/Ulduar/Ulduar/boss_yoggsaron.cpp
/// 4.1567 boss_yoggsaron_guardian_of_ys (ScriptedAI): in combat with the zone; Dark Volley every 8 s; melee. Its death: Shadow
/// Nova and Shadow Nova (Sara).
/// Deviation: both novas are refused (62714 / 65719): the port deals 20000-21994 shadow to every character within 15 yd and
/// Sara takes 25000 when she is within 15 yd (her phase change).
struct PortGuardianOfYs : LocalCreatureAI {
    enum : uint32_t { kShadowNova=62714, kDarkVolley=63038 };
    uint32_t spellMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {spellMs=0;setInCombatWithZone();}
    void justDied(uint64_t) override {
        for(auto* p:uld5::instancePlayers(*this))
            if(distance2(me().x,me().y,me().z,p->x,p->y,p->z)<=15.f*15.f)uld5::carriedDamage(*this,*p,kShadowNova,32,20000,21994);
        if(auto* s=uld5::find(*this,uld5::kSara);s&&distance2(me().x,me().y,me().z,s->x,s->y,s->z)<=15.f*15.f)doActionOf(*s,uld5::kActionNovaHit);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        spellMs+=diff;
        if(spellMs>8000&&!casting()){doCastSelf(kDarkVolley);spellMs=0;}
        doMeleeAttackIfReady();
    }
};

// ---------------------------------------------------------------- 4.1567 Ulduar: Yogg-Saron

// port 33288 boss_yoggsaron Northrend/Ulduar/Ulduar/boss_yoggsaron.cpp
/// 4.1567 boss_yoggsaron (ScriptedAI). Summoned unseen by Sara; ACTION_YOGG_SARON_APPEAR: seen, Shadow Barrier and Knock Away
/// on himself, in combat with the zone, unable to move and pacified. His spawn yell, his madness yell and emote at each
/// portal wave. Phase 3 (the brain at 30 %): 30 % health, the barrier gone, his phase-3 yell; Lunatic Gaze at 7 s (13-22 s),
/// Shadow Beacon at 45 s, an Immortal Guardian at once and every 10 s at 38-48 yd. He never dies from damage: below 1.5 % he
/// is defeated - Death Animation, killed 0.5 s later: his death line, DONE, Sara's ACTION_YOGG_SARON_DEATH, the door open.
/// Deviations:
///  * Lunatic Gaze 64163 (its trigger 64164 and spell_yogg_saron_lunatic_gaze) is refused: for 4 s, every second, each
///    character of the instance within 130 yd facing him takes 5700-6300 shadow and loses 4 sanity.
///  * Shadow Beacon 64465 (spell_yogg_saron_shadow_beacon_aura) is refused: a random Immortal Guardian becomes the Marked
///    Immortal Guardian for 10 s, then casts Empowering Shadows 64468 on itself and is unmarked; the next beacon 45 s later.
///  * In the Maws of the Old God (64184, the Unbound Fragments of Val'anyr's use while he casts Deafening Roar):
///    SpellHit's AddLootMode(32) is carried (mawLoot). The lunatic gaze sound is not played. Sara does not ride him.
///  * 4.1899 25-player: Shadow Beacon marks RAID_MODE(1, 3) guardians; with a keeper missing (Sara's DATA_GET_KEEPERS_COUNT
///    below 4 at phase three, ACTION_YOGG_SARON_HARD_MODE) Deafening Roar at 30 s, every minute: his line and emote, and
///    after its 2.3 s cast 64189's 7600 at every character within 99 yd (its silence is not carried).
struct PortYoggSaron : LocalCreatureAI {
    enum : uint32_t { kShadowBarrier=63894, kKnockAway=64022, kLunaticGaze=64163, kDeathAnimation=64165 };
    enum : uint32_t { kEventLunaticGaze=30, kEventDeafeningRoar=31, kEventSummonGuardian=32, kEventShadowBeacon=33 };
    static constexpr uint8_t kSayDeafeningRoar=4,kEmoteDeafeningRoar=5;
    uint32_t roarMs=0;
    bool mawLoot=false; // AddLootMode(32), for the creature's life
    enum : uint8_t { kSaySpawn=0, kSayMadness=1, kEmoteMadness=2, kSayPhase3=3, kSayDeath=6, kEmoteEmpoweringShadows=7 };
    bool thirdPhase=false,defeated=false,stunned=false,appeared=false;uint32_t killMs=0,gazeMs=0,gazeTick=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {sightAggro=false;setCombatMovement(false);}
    /// 4.1637 boss_yoggsaron's SetLootMode(31) less RemoveLootMode(1 << n) for each helping keeper (n from 4 down), the
    /// keeper count from Sara (her port's keeper boss done standing for the watcher bit). In the Maws of the Old God 64184
    /// (SpellHit) adds AddLootMode(32): mawLoot.
    uint32_t lootMode() override {
        uint32_t keepers=0;
        if(auto* s=uld5::find(*this,uld5::kSara))if(auto* ai=g.bindAI(*s,players()))keepers=std::min<uint32_t>(4,ai->getData(1));
        uint32_t m=31;for(uint32_t i=0,c=4;i<keepers;++i,--c)m&=~(1u<<c);
        return m|(mawLoot?32u:0u);
    }
    void spellHit(uint64_t,uint32_t spell) override {if(spell==kLocalInTheMawsOfTheOldGod)mawLoot=true;} // boss_yoggsaron::SpellHit

    void moveInLineOfSight(uint64_t) override {}
    void damageTaken(uint64_t,uint32_t& damage) override {
        if(defeated){damage=0;return;}
        if(damage>=me().health)damage=me().health-1;
        if(uint64_t(me().health-damage)*1000>=uint64_t(me().maxHealth)*15)return;
        defeated=true;
        interruptNonMeleeSpells();
        doCastSelf(kDeathAnimation,true);
        killMs=500;
    }
    void justDied(uint64_t) override {
        events.reset();
        talk(kSayDeath);
        if(me().instanceId)setBossState(uld5::kBossYogg,kLocalBossDone);
        for(auto* c:creaturesWithEntry(uld5::kImmortalGuardian))despawnOrUnsummon(*c);
        for(auto* c:creaturesWithEntry(uld5::kMarkedImmortalGuardian))despawnOrUnsummon(*c);
        if(auto* s=uld5::find(*this,uld5::kSara))doActionOf(*s,uld5::kActionYoggDeath);
        uld3::goState(*this,uld5::kDoors,0);
        g.ulduarYogg[me().instanceId].active=false;
        LOG_INFO("[LOCAL_INSTANCE_PORT] yogg-saron defeated instance=",me().instanceId);
    }
    void doAction(int32_t param) override {
        switch(param) {
            case uld5::kActionYoggAppear:
                appeared=true;setVisible(true);
                doCastSelf(kShadowBarrier,true);doCastSelf(kKnockAway,true);
                setInCombatWithZone();
                setUnitFlag(kLocalUnitFlagDisableMove,true);setUnitFlag(kLocalUnitFlagPacified,true);
                break;
            case uld5::kActionYoggStartYell: talk(kSaySpawn);break;
            case uld5::kActionYoggPortalYell: talk(kSayMadness);talk(kEmoteMadness);break;
            case uld5::kActionYoggStartP3:
                me().health=uint32_t(uint64_t(me().maxHealth)*3/10);
                removeAurasDueToSpell(kShadowBarrier);
                events.schedule(kEventLunaticGaze,7000);events.schedule(kEventShadowBeacon,45000);events.schedule(kEventSummonGuardian,1);
                // Sara: Is25ManRaid() && DATA_GET_KEEPERS_COUNT < 4 -> ACTION_YOGG_SARON_HARD_MODE (EVENT_YS_DEAFENING_ROAR 30 s)
                if(is25ManRaid())if(auto* sa=uld5::find(*this,uld5::kSara))if(auto* ai=g.ensureCreatureAI(*sa,players());ai&&ai->getData(1)<4)
                    events.schedule(kEventDeafeningRoar,30000);
                thirdPhase=true;
                talk(kSayPhase3);
                break;
            case uld5::kActionShadowBeacon: events.reschedule(kEventShadowBeacon,45000);break;
            case uld5::kActionShatter: stunned=true;break;
            case uld5::kActionRemoveStun: stunned=false;break;
            default: break;
        }
    }
    void setData(uint32_t id,uint32_t value) override {if(id==5)me().health=std::max<uint32_t>(1,uint32_t(uint64_t(me().maxHealth)*value/100));} // DATA_YOGG_SARON_HEALTH
    // kLocalYoggDeafeningRoarData - Deafening Roar is his current generic spell (its 2.3 s cast running).
    uint32_t getData(uint32_t id) override {return id==4?(g.ulduarYogg[me().instanceId].driveMeCrazy?1u:0u):id==kLocalYoggDeafeningRoarData?(roarMs?1u:0u):0u;}
    void summonImmortalGuardian() {
        const float dist=float(urand(38,48)),o=float(urand(0,6283))/1000.f;
        summon(uld5::kImmortalGuardian,me().x+dist*std::cos(o),me().y+dist*std::sin(o),327.2f+(dist-38.f)/6.5f,0.f,kLocalSummonCorpseTimed,5000);
    }
    void updateAI(uint32_t diff) override {
        if(killMs){if(killMs>diff)killMs-=diff;else{killMs=0;g.npcKillSelf(me(),players());}return;}
        if(gazeMs) {
            gazeMs=gazeMs>diff?gazeMs-diff:0;
            if(gazeTick>diff)gazeTick-=diff;
            else {
                gazeTick+=1000;
                for(auto* p:uld5::instancePlayers(*this))
                    if(distance2(me().x,me().y,me().z,p->x,p->y,p->z)<=130.f*130.f&&uld5::facing(*p,me().x,me().y)) {
                        uld5::carriedDamage(*this,*p,64164,32,5700,6300);
                        g.ulduarYoggSanity(me(),*p,-4,players());
                    }
            }
        }
        if(roarMs){if(roarMs>diff)roarMs-=diff;else{roarMs=0; // 4.1899 Deafening Roar after its cast
            for(auto* p:uld5::instancePlayers(*this))if(distance2(me().x,me().y,me().z,p->x,p->y,p->z)<=99.f*99.f)uld5::carriedDamage(*this,*p,64189,1,7600,7600);}}
        if(!thirdPhase||defeated||stunned)return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case kEventLunaticGaze: gazeMs=4000;gazeTick=0;events.repeat(urand(13000,22000));break; // deviation: 64163 refused
            case kEventShadowBeacon: {
                events.repeat(5000);
                talk(kEmoteEmpoweringShadows);
                std::vector<LocalRealmNpc*> guards;
                for(auto* c:creaturesWithEntry(uld5::kImmortalGuardian))if(!c->dead)guards.push_back(c);
                for(int n=raidMode<int>(1,3);n&&!guards.empty();--n) { // 4.1899 SPELLVALUE_MAX_TARGETS RAID_MODE(1, 3)
                    const size_t i=urand(0,uint32_t(guards.size()-1));
                    doActionOf(*guards[i],uld5::kActionShadowBeacon);guards.erase(guards.begin()+std::ptrdiff_t(i));
                }
                break;
            }
            case kEventDeafeningRoar:talk(kSayDeafeningRoar);talk(kEmoteDeafeningRoar);roarMs=2300;events.repeat(60000);break;
            case kEventSummonGuardian: summonImmortalGuardian();events.repeat(10000);break;
            default: break;
        }
    }
};

// port 33890 boss_yoggsaron_brain Northrend/Ulduar/Ulduar/boss_yoggsaron.cpp
/// 4.1567 boss_yoggsaron_brain (NullCreatureAI): no health regeneration. An illusion's action (1 the dragons' chamber, 2
/// Icecrown, 3 Stormwind): its last summons gone, the illusion's Laughing Skulls, figures, influence creatures and the
/// Yogg-Saron vision summoned, the three illusion doors closed, Induce Madness started (60 s). Each influence creature dead
/// counts; the last one: Sara's shattered illusion for the rest of the minute, the skulls gone, the illusion's door open. Hit
/// while influence creatures live: no damage, and the attacker dies. At 30 %: Brain Hurt Visual and Sara's
/// ACTION_BRAIN_DAMAGED. Induce Madness done: Yogg-Saron's health set to the brain's percentage.
/// Deviations:
///  * The influence creatures are the illusion's creature_summon_groups members of the influence entries (the consorts 33716-
///    33720, the Deathsworn Zealots 33567, the Suits of Armor 33433), counted as the reference counts Influence Tentacles
///    (33943): AzerothCore 4e80596 summons group 1 / 2 / 3 for the three illusions while the pinned rows hold groups 0-2,
///    and those entries never pass through NPC_INFLUENCE_TENTACLE, so its count stays 0 and the brain can never be hurt; the
///    port follows the script's intent (the illusion's own group, its influence entries counted). Their Grim Reprisal 63305
///    is refused and not carried.
///  * Induce Madness 64059 is refused: the port waits 60 s (no cast bar), then every character below z 300 loses 100 sanity
///    and is moved back up (Cancel Illusion Aura's Teleport Back). The Laughing Skulls' Lunatic Gaze 64167 / 64168 is refused:
///    every second each character within 30 yd facing a living skull takes 1750 shadow and loses 2 sanity.
///  * The Lich King's Deathgrasp 63037 is his own cast at his summon.
struct PortYoggBrain : LocalCreatureAI {
    enum : uint32_t { kBrainHurtVisual=64361, kLichKingDeathgrasp=63037 };
    bool brainDamaged=false;uint8_t tentacleCount=0,tentacleTotal=0,activeIllusion=0;uint32_t induceMs=0,castMs=0,gazeTick=1000;
    std::vector<uint64_t> spawned,influence;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {sightAggro=false;setReactState(0);setCombatMovement(false);}
    void moveInLineOfSight(uint64_t) override {}
    void despawnAll() {
        for(const auto id:spawned)if(auto* c=creatureUnit(id))despawnOrUnsummon(*c);
        spawned.clear();influence.clear();
    }
    void add(uint32_t e,float x,float y,float z,float o) {if(auto* c=summon(e,x,y,z,o,kLocalSummonManual,0))spawned.push_back(c->guid);}
    void influenceGroup(uint32_t group) {
        const auto members=localNpcSummonGroup(me().entry,group);
        std::vector<std::array<float,4>> at;std::vector<uint32_t> ids;
        // the influence entries: 33716, 33717, 33718, 33719, 33720 (the consorts), 33567, 33433; the group's other members
        // (the aspects, the skulls, the vision, the Lich King, the Immolated Champion, the Turned Champion 33962, Garona,
        // King Llane) are the illusion's hand-placed summons below (the Turned Champion is not placed by the reference)
        for(const auto* m=members.first;m!=members.second;++m)
            if((m->entry>=33716&&m->entry<=33720)||m->entry==33567||m->entry==33433){ids.push_back(m->entry);at.push_back({m->x,m->y,m->z,m->o});}
        for(size_t i=0;i<ids.size();++i)
            if(auto* c=summon(ids[i],at[i][0],at[i][1],at[i][2],at[i][3],kLocalSummonManual,0)){spawned.push_back(c->guid);influence.push_back(c->guid);++tentacleTotal;}
    }
    void prepareChamber() {
        influenceGroup(0);
        if(urand(0,1))add(uld5::kLaughingSkull,2139.13f,-59.0848f,239.728f,2.2974f);else add(uld5::kLaughingSkull,2083.f,-25.66f,244.f,0.f);
        if(urand(0,1))add(uld5::kLaughingSkull,2066.67f,-59.8984f,239.72f,0.718747f);else add(uld5::kLaughingSkull,2126.22f,-25.86f,244.f,0.f);
        add(uld5::kLaughingSkull,2133.09f,15.341f,239.72f,4.0724f);
        add(uld5::kLaughingSkull,2065.83f,12.3772f,239.792f,5.49789f);
        add(uld5::kAlexstrasza,2091.92f,-25.8f,242.647f,0.f);
        add(uld5::kYsera,2116.f,-25.8f,242.647f,3.14f);
        add(uld5::kNeltharion,2103.6f,-35.8f,242.64f,1.5f);
        add(uld5::kMalygos,2103.6f,-15.8f,242.64f,4.7f);
        add(uld5::kVision,2109.695f,-25.09549f,222.3250f,0.f);
    }
    void prepareIcecrown() {
        add(uld5::kLaughingSkull,1931.12f,-92.702f,239.991f,5.2819f);
        if(urand(0,1))add(uld5::kLaughingSkull,1969.88f,-147.729f,239.991f,2.37593f);else add(uld5::kLaughingSkull,1878.f,-93.3f,240.f,0.f);
        if(urand(0,1))add(uld5::kLaughingSkull,1950.78f,-167.902f,239.991f,2.34844f);else add(uld5::kLaughingSkull,1938.45f,-116.5f,240.f,0.f);
        if(urand(0,1))add(uld5::kLaughingSkull,1896.45f,-141.469f,239.991f,6.12227f);else add(uld5::kLaughingSkull,1921.f,-158.f,240.f,0.f);
        influenceGroup(1);
        add(uld5::kLichKing,1906.98f,-153.f,240.f,4.2f);
        if(!spawned.empty())if(auto* lk=creatureUnit(spawned.back()))castSpellBy(*lk,lk->guid,kLichKingDeathgrasp);
        add(uld5::kImmolatedChampion,1902.03f,-161.7f,240.f,1.07f);
        add(uld5::kVision,1906.226f,-155.8941f,223.4727f,0.f);
    }
    void prepareStormwind() {
        if(urand(0,1))add(uld5::kLaughingSkull,1916.36f,28.05f,239.666f,1.30238f);else add(uld5::kLaughingSkull,1966.7f,57.8f,239.66f,0.f);
        if(urand(0,1))add(uld5::kLaughingSkull,1902.f,75.1362f,239.666f,6.06189f);else add(uld5::kLaughingSkull,1933.f,91.f,240.f,0.f);
        add(uld5::kLaughingSkull,1914.42f,90.8465f,239.666f,5.25294f);
        add(uld5::kLaughingSkull,1963.68f,89.7549f,239.667f,3.70571f);
        influenceGroup(2);
        add(uld5::kGarona,1928.58f,65.64f,242.37f,2.1f);
        add(uld5::kLlane,1925.14f,71.74f,242.37f,5.17f);
        add(uld5::kVision,1929.160f,67.75694f,221.7322f,0.f);
    }
    void doAction(int32_t param) override {
        if(param==uld5::kActionDespawnAdds){despawnAll();return;}
        if(param<1||param>3)return;
        despawnAll();
        tentacleTotal=0;
        if(param==3)prepareStormwind();else if(param==1)prepareChamber();else prepareIcecrown();
        for(uint32_t i=0;i<3;++i)if(const auto* o=findNearestGameObject(uld5::kChamberIllusionDoors+i,150.f))setGoState(o,1); // GO_STATE_READY
        activeIllusion=uint8_t(param-1);
        tentacleCount=0;
        induceMs=1;castMs=60000; // Induce Madness (its 60 s cast; _induceTimer measures it until the illusion shatters)
    }
    uint32_t getData(uint32_t id) override {return id==2?uint32_t(activeIllusion+1):0u;}
    void damageTaken(uint64_t who,uint32_t& damage) override {
        if(!tentacleTotal||tentacleCount<tentacleTotal) {
            damage=0;
            if(auto* p=playerUnit(who))g.npcAuraDamage(me(),*p,64059,32,1000000,players(),true,false); /* Solo-Balance: a kill or a share of health, never scaled */ // Unit::Kill(who, who)
            return;
        }
        if(!brainDamaged&&healthBelowPctDamaged(30,damage)) {
            brainDamaged=true;
            doCastSelf(kBrainHurtVisual,true);
            if(auto* s=uld5::find(*this,uld5::kSara))doActionOf(*s,uld5::kActionBrainDamaged);
        }
    }
    void updateAI(uint32_t diff) override {
        // ACTION_INFLUENCE_TENTACLE_DIED (see the deviations: the illusion's influence creatures' deaths are counted here)
        for(auto it=influence.begin();it!=influence.end();) {
            auto* c=creatureUnit(*it);
            if(c&&!c->dead){++it;continue;}
            it=influence.erase(it);
            if(++tentacleCount<tentacleTotal)continue;
            if(auto* s=uld5::find(*this,uld5::kSara))doActionOf(*s,int32_t(60000-std::min<uint32_t>(60000,induceMs)));
            induceMs=0;
            for(auto* sk:creaturesWithEntry(uld5::kLaughingSkull))despawnOrUnsummon(*sk);
            if(const auto* o=findNearestGameObject(uld5::kChamberIllusionDoors+activeIllusion,150.f))setGoState(o,0); // GO_STATE_ACTIVE
        }
        if(induceMs)induceMs+=diff;
        if(castMs) {
            if(castMs>diff)castMs-=diff;
            else { // Induce Madness done (OnSpellCast: Yogg-Saron's health; the hits: spell_yogg_saron_sanity_reduce)
                castMs=0;induceMs=0;
                if(auto* y=uld5::find(*this,uld5::kYogg))setDataOn(*y,5,uint32_t(uint64_t(me().health)*100/std::max<uint32_t>(1,me().maxHealth)));
                for(auto* p:uld5::instancePlayers(*this))if(p->z<=300.f){g.ulduarYoggFleePortalUsed(*p);g.ulduarYoggSanity(me(),*p,-100,players());}
            }
        }
        if(gazeTick>diff){gazeTick-=diff;return;}
        gazeTick=1000;
        for(auto* sk:creaturesWithEntry(uld5::kLaughingSkull)) {
            if(sk->dead)continue;
            const float sx=sk->x,sy=sk->y,sz=sk->z;
            for(auto* p:uld5::instancePlayers(*this))
                if(distance2(sx,sy,sz,p->x,p->y,p->z)<=30.f*30.f&&uld5::facing(*p,sx,sy)) {
                    g.npcAuraDamage(*sk,*p,64168,32,1750,players(),false);
                    g.ulduarYoggSanity(me(),*p,-2,players());
                }
        }
    }
};

// port 33881 boss_yoggsaron_death_ray Northrend/Ulduar/Ulduar/boss_yoggsaron.cpp
/// 4.1900 boss_yoggsaron_death_ray (NullCreatureAI; its ScriptName since the pin's updates): the warning, the active ray, its
/// eight legs and its 19 s are run by the orb's port for its four rays (PortDeathOrb below: IsSummonedBy's MoveFall, the
/// events and DespawnOrUnsummon(19s)); the ray's own AI does nothing else.
struct PortDeathRay : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {sightAggro=false;setReactState(0);setCombatMovement(false);}
    void moveInLineOfSight(uint64_t) override {}
    void updateAI(uint32_t) override {}
};

// port 33882 boss_yoggsaron_death_orb Northrend/Ulduar/Ulduar/boss_yoggsaron.cpp
/// 4.1567 boss_yoggsaron_death_orb (NullCreatureAI) with the four Death Rays (33881, boss_yoggsaron_death_ray): Death Ray Origin
/// Visual on the orb, four rays summoned below it, the orb gone after 18.4 s. Each ray: Death Ray Warning at 1.2 s, 5 s later
/// active (Death Ray Damage Visual) and eight straight 9 yd legs along a random axis every 1.625 s; gone after 19 s.
/// Deviations: the four serverside summon spells (63887-63890) and Death Ray Damage 63883 with its trigger 63884 are refused:
/// the port summons the rays at random points 3-15 yd from the floor below the orb (z 325), drives them, and while active
/// (12 s) every 0.5 s each character within 3 yd of a ray takes 20000 nature. The fall is not shown.
struct PortDeathOrb : LocalCreatureAI {
    enum : uint32_t { kOriginVisual=63893, kWarning=63882, kDamageVisual=63886 };
    struct Ray { uint64_t guid; uint32_t age; uint8_t legs; uint32_t legMs,tick; bool warned,active; };
    std::vector<Ray> rays;uint32_t lifeMs=18400;bool started=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {sightAggro=false;setReactState(0);setCombatMovement(false);}
    void moveInLineOfSight(uint64_t) override {}
    void updateAI(uint32_t diff) override {
        if(!started) {
            started=true;
            doCastSelf(kOriginVisual,true);
            for(int i=0;i<4;++i) {
                const float a=float(urand(0,6283))/1000.f,d=float(urand(3,15));
                if(auto* r=summon(uld5::kDeathRay,me().x+d*std::cos(a),me().y+d*std::sin(a),325.f,0.f,kLocalSummonTimed,19000))
                    rays.push_back({r->guid,0,0,0,0,false,false});
            }
        }
        for(auto& r:rays) {
            auto* ray=creatureUnit(r.guid);
            if(!ray)continue;
            r.age+=diff;
            if(!r.warned&&r.age>=1200){r.warned=true;castSpellBy(*ray,ray->guid,kWarning);}
            if(!r.active&&r.age>=6200){r.active=true;castSpellBy(*ray,ray->guid,kDamageVisual,true);r.legMs=0;r.tick=0;}
            if(!r.active)continue;
            if(r.age<=18200) { // Death Ray Damage's 12 s
                if(r.tick>diff)r.tick-=diff;
                else {
                    r.tick+=500;
                    const float rx=ray->x,ry=ray->y,rz=ray->z;
                    for(auto* p:uld5::instancePlayers(*this))if(distance2(rx,ry,rz,p->x,p->y,p->z)<=3.f*3.f)g.npcAuraDamage(*ray,*p,63884,8,20000,players(),false);
                }
            }
            if(r.legs<8) {
                if(r.legMs>diff){r.legMs-=diff;continue;}
                r.legMs=1625;++r.legs;
                float x=ray->x,y=ray->y;
                switch(urand(0,3)){case 0:x+=9.f;break;case 1:x-=9.f;break;case 2:y+=9.f;break;default:y-=9.f;break;}
                g.npcMovePoint(*ray,0,x,y,g.groundZOr(ray->mapId,x,y,ray->z+5.f,ray->z)); // 4.1659 Map::GetHeight(x, y, z + 5), else the ray's height
            }
        }
        if(lifeMs>diff){lifeMs-=diff;return;}
        despawnOrUnsummon(me());
    }
};

// ---------------------------------------------------------------- 4.1567 Ulduar: the tentacles

// port 33966 boss_yoggsaron_crusher_tentacle Northrend/Ulduar/Ulduar/boss_yoggsaron.cpp
/// 4.1567 boss_yoggsaron_crusher_tentacle (ScriptedAI): no chase; Focused Anger on itself; Tentacle Erupt and the small Void
/// Zone at its emergence; in combat with the zone; a direct hit makes the attacker its only target (threat 100000); melee in
/// range. Shattered Illusion holds it until ACTION_REMOVE_STUN.
/// Deviations: Crush 64146 / Diminish Power Proc 64148 (proc auras) and Diminish Power 64145 (its aura requirement) are
/// refused and not cast; the emerge emote is not shown.
struct PortCrusherTentacle : LocalCreatureAI {
    enum : uint32_t { kFocusedAnger=57688, kTentacleErupt=64144, kVoidZoneSmall=64384 };
    bool stunned=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setCombatMovement(false);setInCombatWithZone();}
    void doAction(int32_t a) override {
        if(a==100){doCastSelf(kTentacleErupt,true);doCastSelf(kVoidZoneSmall,true);doCastSelf(kFocusedAnger,true);setInCombatWithZone();}
        else if(a==uld5::kActionShatter)stunned=true;
        else if(a==uld5::kActionRemoveStun)stunned=false;
    }
    void damageTaken(uint64_t who,uint32_t&) override {
        if(!playerUnit(who))return;
        resetAllThreat();addThreat(who,100000);attackStart(me(),who);
    }
    void updateAI(uint32_t) override {
        if(stunned||!updateVictim())return;
        if(withinMeleeRange(victim()))doMeleeAttackIfReady();
    }
};

// port 33985 boss_yoggsaron_corruptor_tentacle Northrend/Ulduar/Ulduar/boss_yoggsaron.cpp
/// 4.1567 boss_yoggsaron_corruptor_tentacle (ScriptedAI): no chase; whenever it is not casting, one of Apathy, Black Plague,
/// Draining Poison or Curse of Doom at a random living character in the chamber within 200 yd.
/// Deviation: Black Plague 64153 is refused: it picks among the other three.
struct PortCorruptorTentacle : LocalCreatureAI {
    enum : uint32_t { kApathy=64156, kCurseOfDoom=64157, kDrainingPoison=64152, kTentacleErupt=64144, kVoidZoneSmall=64384 };
    bool stunned=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setCombatMovement(false);setInCombatWithZone();}
    void doAction(int32_t a) override {
        if(a==100){doCastSelf(kTentacleErupt,true);doCastSelf(kVoidZoneSmall,true);setInCombatWithZone();}
        else if(a==uld5::kActionShatter)stunned=true;
        else if(a==uld5::kActionRemoveStun)stunned=false;
    }
    void updateAI(uint32_t) override {
        if(stunned||casting()||me().dead)return;
        if(auto* p=uld5::randomChamberPlayer(*this,200.f)) {
            static constexpr uint32_t kSpells[3]={kApathy,kDrainingPoison,kCurseOfDoom};
            castSpell(p->guid,kSpells[urand(0,2)]);
        }
    }
};

// port 33983 boss_yoggsaron_constrictor_tentacle Northrend/Ulduar/Ulduar/boss_yoggsaron.cpp
/// 4.1567 boss_yoggsaron_constrictor_tentacle (ScriptedAI): no chase; at its summon Tentacle Erupt, the small Void Zone and
/// combat with the zone; it grabs the marked character (else a random one within 10 yd not already squeezed): Lunge and
/// Squeeze. Its death frees the character (Squeeze removed); gone 5 s later.
/// Deviations: there is no seat (33983 is a vehicle template summoned as a plain creature) - Lunge 64123 and Squeeze 64125 are
/// refused: the character is pulled onto the tentacle and held there (put back whenever it is more than 2 yd away) and takes
/// Squeeze's 6000 physical every 2 s until the tentacle dies; Blink and Demonic Circle are not blocked.
struct PortConstrictorTentacle : LocalCreatureAI {
    enum : uint32_t { kTentacleErupt=64144, kVoidZoneSmall=64384, kSqueeze=64125 };
    uint32_t lo=0,hi=0;bool haveLo=false,haveHi=false,grabbed=false,stunned=false;uint64_t held=0;uint32_t tick=2000,startMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setCombatMovement(false);}
    void setData(uint32_t id,uint32_t v) override {if(id==1){lo=v;haveLo=true;}else if(id==2){hi=v;haveHi=true;}}
    void doAction(int32_t a) override {if(a==uld5::kActionShatter)stunned=true;else if(a==uld5::kActionRemoveStun)stunned=false;}
    void release() {
        if(!held)return;
        auto it=g.ulduarYogg.find(me().instanceId);
        if(it!=g.ulduarYogg.end())it->second.squeezed.erase(held);
        held=0;
    }
    void justDied(uint64_t) override {release();}
    void grab() {
        grabbed=true;
        doCastSelf(kTentacleErupt,true);doCastSelf(kVoidZoneSmall,true);setInCombatWithZone();
        auto& st=g.ulduarYogg[me().instanceId];
        LocalRealmPlayer* t=nullptr;
        if(haveLo&&haveHi)if(auto* p=playerUnit((uint64_t(hi)<<32)|lo);p&&!p->dead&&!st.squeezed.count(p->guid))t=p;
        if(!t)t=uld5::randomChamberPlayer(*this,10.f,[&](const LocalRealmPlayer& q){return !st.squeezed.count(q.guid);});
        if(!t)return;
        held=t->guid;st.squeezed[held]=me().guid;
        g.uld5TeleportPlayer(*t,me().x,me().y,me().z,t->orientation); // deviation: Lunge 64123
    }
    void updateAI(uint32_t diff) override {
        if(!grabbed){startMs+=diff;if(startMs>=50||(haveLo&&haveHi))grab();return;}
        if(!held||me().dead)return;
        auto* p=playerUnit(held);
        if(!p||p->dead){release();return;}
        if(distance2(me().x,me().y,me().z,p->x,p->y,p->z)>2.f*2.f)g.uld5TeleportPlayer(*p,me().x,me().y,me().z,p->orientation);
        if(tick>diff){tick-=diff;return;}
        tick=2000;
        uld5::carriedDamage(*this,*p,kSqueeze,1,6000,6000); // deviation: Squeeze 64125
    }
};

// ---------------------------------------------------------------- 4.1567 Ulduar: the keepers, the portals, the Immortal Guardians

// port 33410 boss_yoggsaron_keeper Northrend/Ulduar/Ulduar/boss_yoggsaron.cpp
// port 33411 boss_yoggsaron_keeper Northrend/Ulduar/Ulduar/boss_yoggsaron.cpp
// port 33412 boss_yoggsaron_keeper Northrend/Ulduar/Ulduar/boss_yoggsaron.cpp
// port 33413 boss_yoggsaron_keeper Northrend/Ulduar/Ulduar/boss_yoggsaron.cpp
/// 4.1567 boss_yoggsaron_keeper (NullCreatureAI) for Freya, Hodir, Mimiron and Thorim (33410-33413). ACTION_ACTIVATE_KEEPER:
/// Keeper Active; Freya conjures the five Sanity Wells; Thorim's ACTION_THORIM_START_STORM (phase 3) starts Titanic Storm.
/// Deviations:
///  * The four passives (62650 / 62670 / 62671 / 62702) are refused and not applied.
///  * Conjure Sanity Well 64170 (spell_keeper_freya_summon_sanity_well) is refused: the port summons the wells at the
///    reference's five points; their Sanity Well aura 64169 is refused - Sara's port gives the +20 sanity (see PortSara).
///  * Hodir's Protective Gaze 64174 (spell_yogg_saron_protective_gaze_aura) is refused and not carried.
///  * Mimiron's Destabilization Matrix 65206 / 65210 is refused and not carried.
///  * Titanic Storm 64171 (spell_yogg_saron_titanic_storm) is refused: every 2 s one Weakened Immortal Guardian dies.
struct PortYoggKeeper : LocalCreatureAI {
    enum : uint32_t { kKeeperActive=62647 };
    static constexpr float kWellPos[5][3]={{2042.56f,-40.3667f,329.274f},{1975.89f,40.0216f,331.1f},{1987.12f,-91.2702f,330.186f},
                                           {1900.48f,-51.2386f,332.13f},{1899.94f,0.330621f,332.296f}};
    bool storm=false;uint32_t stormMs=2000;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {sightAggro=false;setReactState(0);}
    void moveInLineOfSight(uint64_t) override {}
    void doAction(int32_t a) override {
        if(a==uld5::kActionActivateKeeper) {
            doCastSelf(kKeeperActive,true);
            if(me().entry==uld5::kFreyaKeeper&&creaturesWithEntry(uld5::kSanityWell).empty())
                for(const auto& w:kWellPos)summon(uld5::kSanityWell,w[0],w[1],w[2],0.f,kLocalSummonManual,0);
        } else if(a==uld5::kActionThorimStartStorm&&me().entry==uld5::kThorimKeeper)storm=true;
    }
    void updateAI(uint32_t diff) override {
        if(!storm)return;
        if(stormMs>diff){stormMs-=diff;return;}
        stormMs=2000;
        for(const uint32_t e:{uld5::kImmortalGuardian,uld5::kMarkedImmortalGuardian})
            for(auto* c:creaturesWithEntry(e))if(!c->dead&&g.npcBuffPresent(*c,uld5::kWeakened)){g.npcKillSelf(*c,players());return;}
    }
};

// port 34072 boss_yoggsaron_descend_portal Northrend/Ulduar/Ulduar/boss_yoggsaron.cpp
/// 4.1567 boss_yoggsaron_descend_portal (PassiveAI): its illusion (SetData 1, the reference's armor) and its Teleport Portal
/// Visual; a click (ulduarYoggPortalClicked) takes the character into the illusion, removes its spell click and despawns it
/// 1 s later.
struct PortDescendPortal : LocalCreatureAI {
    enum : uint32_t { kPortalVisual=64416 };
    uint32_t illusion=0,despawnMs=0;bool visual=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {sightAggro=false;setReactState(0);setCombatMovement(false);}
    void moveInLineOfSight(uint64_t) override {}
    void setData(uint32_t id,uint32_t v) override {
        if(id==1)illusion=v;
        else if(id==2&&!despawnMs){setNpcFlags(0);despawnMs=1000;}
    }
    uint32_t getData(uint32_t id) override {return id==1?illusion:0u;}
    void updateAI(uint32_t diff) override {
        if(!visual){visual=true;doCastSelf(kPortalVisual,true);}
        if(despawnMs){if(despawnMs>diff)despawnMs-=diff;else despawnOrUnsummon(me());}
    }
};

// port 33988 boss_yoggsaron_immortal_guardian Northrend/Ulduar/Ulduar/boss_yoggsaron.cpp
// port 36064 boss_yoggsaron_immortal_guardian Northrend/Ulduar/Ulduar/boss_yoggsaron.cpp
/// 4.1567 boss_yoggsaron_immortal_guardian (ScriptedAI) for 33988 and the marked 36064: Recently Spawned, rooted, in combat with
/// the zone; Simple Teleport at 0.1 s, free at 11 s; it never drops below 1 health; below 85 % Drain Life at a character within
/// 40 yd every 9.5 s; melee. Shadow Beacon (Yogg-Saron's ACTION_YOGG_SARON_SHADOW_BEACON) marks it.
/// Deviations:
///  * Empowered 64161 (spell_yogg_saron_empowered_aura) is refused: every 2 s the port gives it Empowered 65294 (one stack:
///    the stack amount by health is not shown) above 10 % health, else Weakened 64162.
///  * The beacon (see PortYoggSaron) is the port's entry change for 10 s and its Empowering Shadows 64468 cast at the end.
struct PortImmortalGuardian : LocalCreatureAI {
    enum : uint32_t { kSimpleTeleport=64195, kEmpowered=65294, kDrainLife=64159, kRecentlySpawned=64497, kEmpoweringShadows=64468 };
    uint32_t visualMs=1,spellMs=0,empowerMs=0,beaconMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {doCastSelf(kRecentlySpawned,true);doCastSelf(kEmpowered,true);spellMs=0;visualMs=1;setCombatMovement(false);setInCombatWithZone();}
    void damageTaken(uint64_t,uint32_t& damage) override {if(damage>=me().health)damage=me().health-1;}
    void doAction(int32_t a) override {
        if(a!=uld5::kActionShadowBeacon||beaconMs)return;
        updateEntry(uld5::kMarkedImmortalGuardian);beaconMs=10000;
        if(auto* y=uld5::find(*this,uld5::kYogg))doActionOf(*y,uld5::kActionShadowBeacon);
    }
    void updateAI(uint32_t diff) override {
        if(beaconMs){if(beaconMs>diff)beaconMs-=diff;else{beaconMs=0;doCastSelf(is25ManRaid()?64486u:uint32_t(kEmpoweringShadows),true);updateEntry(uld5::kImmortalGuardian);}} // 4.1899 Is25ManRaid() ? HEAL_25 : HEAL_10
        if(empowerMs>diff)empowerMs-=diff;
        else {
            empowerMs=2000;
            const uint32_t stack=std::min<uint32_t>(uint32_t(uint64_t(me().health)*100/std::max<uint32_t>(1,me().maxHealth)/10),9);
            if(!stack){removeAurasDueToSpell(kEmpowered);if(!g.npcBuffPresent(me(),uld5::kWeakened))doCastSelf(uld5::kWeakened,true);}
            else {removeAurasDueToSpell(uld5::kWeakened);if(!g.npcBuffPresent(me(),kEmpowered))doCastSelf(kEmpowered,true);}
        }
        if(!updateVictim())return;
        if(visualMs) {
            visualMs+=diff;
            if(visualMs>=100&&visualMs<10000){doCastSelf(kSimpleTeleport);visualMs=10000;}
            else if(visualMs>=11000){setCombatMovement(true);visualMs=0;}
        }
        if(casting())return;
        spellMs+=diff;
        if(spellMs>=9500) {
            if(healthBelowPct(85)) {if(auto* p=uld3::randomPlayer(*this,40.f)){castSpell(p->guid,kDrainLife);spellMs=0;}}
            else spellMs=7500;
        }
        doMeleeAttackIfReady();
    }
};

// ---------------------------------------------------------------- 4.1567 Ulduar: the three illusions' scenes

// port 33441 boss_yoggsaron_lich_king Northrend/Ulduar/Ulduar/boss_yoggsaron.cpp
// port 33437 boss_yoggsaron_llane Northrend/Ulduar/Ulduar/boss_yoggsaron.cpp
// port 33523 boss_yoggsaron_neltharion Northrend/Ulduar/Ulduar/boss_yoggsaron.cpp
/// 4.1567 the role-play of boss_yoggsaron_lich_king / _llane / _neltharion (NullCreatureAI): steps of {wait ms, speaker entry
/// (the nearest within 50 yd), text group}, from the creature's summon.
struct PortYoggIllusionScene : LocalCreatureAI {
    struct Step { uint32_t waitMs, speaker; uint8_t group; };
    std::vector<Step> steps;size_t at=0;uint32_t ms=0;
    PortYoggIllusionScene(Impl& o,const LocalRealmNpc& n) : LocalCreatureAI(o,n) {
        if(n.entry==uld5::kLichKing)steps={{5000,0,0},{7000,uld5::kLichKing,0},{6000,uld5::kImmolatedChampion,0},{6500,uld5::kImmolatedChampion,1},
                                          {7500,uld5::kLichKing,1},{5000,uld5::kVision,3},{0,uld5::kVision,4}};
        else if(n.entry==uld5::kLlane)steps={{5000,0,0},{2000,uld5::kGarona,0},{6500,uld5::kGarona,1},{11000,uld5::kGarona,2},{2500,uld5::kVision,0},
                                            {2500,uld5::kVision,1},{10000,uld5::kLlane,0},{5000,uld5::kGarona,3},{0,uld5::kVision,2}};
        else steps={{5000,0,0},{10000,uld5::kNeltharion,0},{4000,uld5::kYsera,0},{4000,uld5::kNeltharion,1},{8000,uld5::kMalygos,0},{0,uld5::kVision,5}};
    }
    void reset() override {sightAggro=false;setReactState(0);}
    void moveInLineOfSight(uint64_t) override {}
    void updateAI(uint32_t diff) override {
        while(at<steps.size()) {
            if(ms>diff){ms-=diff;return;}
            diff-=ms;
            const auto& s=steps[at++];
            if(s.speaker)if(auto* c=findNearestCreature(s.speaker,50.f))talkOf(*c,s.group);
            ms=s.waitMs;
            if(!ms)break;
        }
    }
};

// ---------------------------------------------------------------- 4.1567 Ulduar: Mimiron's hard mode

struct uld5m { // a struct: these helpers are members of LocalGameplay::Impl
static constexpr uint32_t kFlamesInitial=34363,kFlamesSpread=34121,kFrostBomb=34149,kFireBot=34147,kComputer=34143,kDbTarget=33576;
static constexpr uint32_t kFlamesAura=64561;
/// The spread flames within `r` yards (2D) of the point go out (the flames' SpellHit of a Frost Bomb, a flame suppressant or a
/// Water Spray: auras removed, DespawnOrUnsummon(2.5 s)). Deviation: they go at once.
static void extinguish(LocalCreatureAI& ai,float x,float y,float r) {
    for(auto* f:ai.creaturesWithEntry(kFlamesSpread))
        if(!f->dead&&distance2(f->x,f->y,0.f,x,y,0.f)<=r*r)ai.despawnOrUnsummon(*f);
}
static void extinguishAll(LocalCreatureAI& ai) {for(auto* f:ai.creaturesWithEntry(kFlamesSpread))ai.despawnOrUnsummon(*f);}
static bool hardMode(LocalCreatureAI& ai) {
    if(auto* m=uld4m::find(ai,uld4m::kMimiron))if(auto* mai=ai.g.bindAI(*m,ai.players()))return mai->getData(1)!=0;
    return false;
}
};

// port 34363 npc_ulduar_flames_initial Northrend/Ulduar/Ulduar/boss_mimiron.cpp
/// 4.1567 npc_ulduar_flames_initial (NullCreatureAI): a spread flame with the Flames aura where it stands; every 5.75 s the last
/// flame spreads 7 yd towards the nearest living character within 100 yd (angle jittered by up to 22.5 degrees) unless it
/// already stands within 4 yd of one (a new flame within 4 yd of the nearest one gets no aura). All of them go when Mimiron
/// is no longer IN_PROGRESS or Mimiron says so.
/// Deviations: Summon Flames Spread 64564 is refused (the port summons them); the "allowed spread time" after a flame
/// suppression is not checked; no line-of-sight test.
struct PortMimironFlamesInitial : LocalCreatureAI {
    std::vector<uint64_t> flames;uint32_t spreadMs=5750;bool started=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {sightAggro=false;setReactState(0);setCombatMovement(false);}
    void moveInLineOfSight(uint64_t) override {}
    void spread(float x,float y,bool aura) {
        if(auto* f=summon(uld5m::kFlamesSpread,x,y,364.32f,0.f,kLocalSummonManual,0)) {
            const uint64_t id=f->guid;flames.push_back(id);
            if(aura)if(auto* ff=creatureUnit(id))castSpellBy(*ff,ff->guid,uld5m::kFlamesAura,true);
        }
    }
    void removeAll() {for(const auto id:flames)if(auto* c=creatureUnit(id))despawnOrUnsummon(*c);flames.clear();despawnOrUnsummon(me());}
    void doAction(int32_t a) override {if(a==1)removeAll();}
    void updateAI(uint32_t diff) override {
        if(!started){started=true;spread(me().x,me().y,true);}
        if(me().instanceId&&bossState(uld4m::kBossMimiron)!=kLocalBossInProgress){removeAll();return;}
        std::erase_if(flames,[&](uint64_t id){auto* c=creatureUnit(id);return !c||c->dead;});
        if(spreadMs>diff){spreadMs-=diff;return;}
        spreadMs=5750;
        if(flames.empty()){despawnOrUnsummon(me());return;}
        auto* last=creatureUnit(flames.back());
        if(!last)return;
        const float lx=last->x,ly=last->y;
        LocalRealmPlayer* target=nullptr;float best=100.f;
        for(auto* p:uld5::instancePlayers(*this)){const float d=std::hypot(p->x-lx,p->y-ly);if(d<best){best=d;target=p;}}
        if(!target||best<4.f)return;
        const float a=std::atan2(target->y-ly,target->x-lx)-float(M_PI)/8.f+float(urand(0,1000))/1000.f*float(M_PI)/4.f;
        const float nx=lx+7.f*std::cos(a),ny=ly+7.f*std::sin(a);
        bool aura=true;
        for(auto* c:creaturesWithEntryInRange(uld5m::kFlamesSpread,10.f))if(!c->dead&&std::hypot(c->x-nx,c->y-ny)<=4.f){aura=false;break;}
        spread(nx,ny,aura);
    }
};

// port 34121 npc_ulduar_flames_spread Northrend/Ulduar/Ulduar/boss_mimiron.cpp
/// 4.1567 npc_ulduar_flames_spread (NullCreatureAI): a burning patch (its Flames aura is cast by the initial flame). The hits
/// that put it out are the removers' own ports (uld5m::extinguish); VX-001's Frost Bomb at a flame is VX-001's port.
struct PortMimironFlamesSpread : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {sightAggro=false;setReactState(0);setCombatMovement(false);}
    void moveInLineOfSight(uint64_t) override {}
    void updateAI(uint32_t) override {}
};

// port 34147 npc_ulduar_emergency_fire_bot Northrend/Ulduar/Ulduar/boss_mimiron.cpp
/// 4.1567 npc_ulduar_emergency_fire_bot (ScriptedAI): never attacks; from 1 s, every 15 s it faces the nearest flame within
/// 150 yd and walks to 5 yd of it (or sprays at once when there), Water Spray, the next check 5 s later.
/// 4.1900 Water Spray 64619 carries SPELL_ATTR0_CU_CONE_LINE since 2026_06_11_02, which the decoder does not run: the spell is
/// no longer one of the port's (castSpell does nothing; its visual is lost), the port's own flame-out below stands.
/// Deviation: Water Spray 64619 hits the flames through the flames' SpellHit in the reference: the port puts out the flames
/// within 15 yd ahead of it.
struct PortMimironFireBot : LocalCreatureAI {
    enum : uint32_t { kWaterSpray=64619 };
    uint32_t checkMs=1000;bool spraying=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {sightAggro=false;setReactState(0);}
    void moveInLineOfSight(uint64_t) override {}
    void spray() {
        castSpell(0,kWaterSpray);
        const float a=me().orientation;
        uld5m::extinguish(*this,me().x+std::cos(a)*7.5f,me().y+std::sin(a)*7.5f,7.5f);
        checkMs=5000;
    }
    void movementInform(uint32_t,uint32_t id) override {if(id==1)spray();}
    void updateAI(uint32_t diff) override {
        if(checkMs>diff){checkMs-=diff;return;}
        checkMs=15000;
        auto* f=findNearestCreature(uld5m::kFlamesSpread,150.f);
        if(!f)return;
        const float fx=f->x,fy=f->y;
        const float a=std::atan2(fy-me().y,fx-me().x);
        setFacing(a);
        const float d=std::hypot(fx-me().x,fy-me().y);
        if(d<=5.f)spray();
        else movePoint(1,me().x+(d-5.f)*std::cos(a),me().y+(d-5.f)*std::sin(a),364.32f);
    }
};

/// 4.1567 go_ulduar_do_not_push_this_button::OnGossipHello: before Mimiron is engaged, his hard mode (SetData(0, 7)) and his
/// AttackStart on the user; the button's own UseDoorOrButton follows (the script returns false).
void ulduarMimironButtonUsed(LocalRealmPlayer& p,const std::vector<LocalRealmPlayer*>& players) {
    if(p.mapId!=uld5::kMap||!p.instanceId)return;
    for(auto& m:npcs) {
        if(m.entry!=uld4m::kMimiron||m.mapId!=p.mapId||m.instanceId!=p.instanceId||m.dead||m.npcDespawned||m.npcUnsummoned)continue;
        auto* ai=ensureCreatureAI(m,players);
        if(!ai)return;
        if(ai->instanceBoss()&&ai->bossState(uld4m::kBossMimiron)!=kLocalBossNotStarted)return;
        ai->setData(0,7);
        ai->attackStart(m,p.guid);
        LOG_INFO("[LOCAL_INSTANCE_PORT] mimiron hard mode instance=",p.instanceId," player=",p.guid);
        return;
    }
}
/// 4.1567 go_thorim_lever::OnGossipHello: the arena's Dark Iron Portcullis (194560 within 50 yd) and the lever itself are
/// used. Returns false while the lever is locked (Thorim's mock fight not yet won: the reference's GameObjectFlags 48).
bool ulduarThorimLeverUsed(LocalRealmPlayer& p,const LocalGameObject& lever,const std::vector<LocalRealmPlayer*>& players) {
    if(p.mapId!=uld5::kMap||!p.instanceId)return false;
    bool unlocked=false;
    for(auto& m:npcs) {
        if(m.entry!=32865||m.mapId!=p.mapId||m.instanceId!=p.instanceId||m.npcDespawned||m.npcUnsummoned)continue;
        if(auto* ai=ensureCreatureAI(m,players))unlocked=ai->getData(3)!=0;
        break;
    }
    if(!unlocked)return false;
    for(const auto* o:content->instanceObjectsNear(uld5::kMap,lever.x,lever.y,50.f))
        if(o->entry==194560){SmartUnit u;u.g=o;smartSetGoState(0,{u},p.instanceId);} // GO_ARENA_LEVER_GATE: UseDoorOrButton (open)
    LOG_INFO("[LOCAL_INSTANCE_PORT] thorim lever used instance=",p.instanceId," player=",p.guid);
    return true;
}
