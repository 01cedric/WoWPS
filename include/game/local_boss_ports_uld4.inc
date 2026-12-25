// boss ports, Ulduar part 4 (map 603): Algalon the Observer with Brann Bronzebeard's Planetarium intro, the
// Collapsing Stars and their Black Holes, the Living Constellations and the Worm Holes of his last phase, and the
// Celestial Planetarium Access console (go_celestial_planetarium_access) that starts it, with the instance's one-hour
// Algalon timer. The encounter state and the Algalon room's DoorData (SIGILDOOR_03, the universe floor and globe, the
// trapdoor) are the generated instance tables.
//
// Mimiron (4.1564, below): the Leviathan Mk II, VX-001 and the Aerial Command Unit as three creature ports without
// their seats, the Proximity Mines, and Mimiron as the controller of the four phases; his hard mode is not reachable.
//
// Not ported in this block: Yogg-Saron (33288 is a vehicle template; Sara, the brain room's three illusions, the
// tentacles and the keepers' help all hang on its phases). The Thorim lever 194264 stays unusable: its lock 1845 is a
// spell lock (Lock.dbc type 3, spell 68398) the instance catalog does not open by hand.

struct uld4 { // a struct: these helpers are members of LocalGameplay::Impl
static constexpr uint32_t kMap=603,kBossAlgalon=13;
static constexpr uint32_t kAlgalon=32871,kBrann=34064,kCollapsingStar=32955,kLivingConstellation=33052,kBlackHole=32953,
                          kWormHole=34099,kUnleashedDarkMatter=34097,kVoidZoneVisual=34100,kAsteroidTarget=33104;
static constexpr uint32_t kSigilDoor1=194767,kSigilDoor2=194911,kConsole10=194628;
static constexpr float kAlgalonSummonPos[4]={1632.531f,-304.8516f,450.1123f,1.530165f};
static constexpr float kAlgalonLandPos[4]={1632.668f,-302.7656f,417.3211f,1.530165f};
static constexpr float kBrannIntroSpawnPos[4]={1676.277f,-162.5308f,427.3326f,3.235537f};
/// Every living character of the creature's instance.
static std::vector<LocalRealmPlayer*> instancePlayers(LocalCreatureAI& ai) {
    std::vector<LocalRealmPlayer*> out;
    const auto& m=ai.me();
    for(auto* p:ai.players())if(p&&!p->dead&&p->health&&p->mapId==m.mapId&&p->instanceId==m.instanceId)out.push_back(p);
    return out;
}
/// A spell's damage the port carries (the generator refuses the spell or its script): AuraEffect/Spell damage at a
/// character, shown as that spell.
static void carriedDamage(LocalCreatureAI& ai,LocalRealmPlayer& p,uint32_t spell,uint32_t school,uint32_t lo,uint32_t hi) {
    ai.g.npcAuraDamage(ai.me(),p,spell,school,ai.urand(lo,hi),ai.players(),false);
}
};

/// 4.1564 instance_ulduar's Algalon data: PERSISTENT_DATA_ALGALON_TIMER (the minutes left after the first pull,
/// EVENT_UPDATE_ALGALON_TIMER every minute; 0 is DATA_ALGALON_DEFEATED and ACTION_DESPAWN_ALGALON),
/// PERSISTENT_DATA_ALGALON_FIRST_PULL, DATA_ALGALON_SUMMON_STATE (the console used: GO_FLAG_IN_USE) and the players in
/// the black holes' phase (see PortAlgalon's deviations).
/// Deviations: kept per instance in memory - not saved with the instance and not restored after a realm restart; the
/// two world states of the timer (WORLD_STATE_ULDUAR_ALGALON_TIMER_ENABLED / _DESPAWN_TIMER) are not sent.
struct UlduarAlgalonState { bool consoleUsed=false,firstPullDone=false,timerRunning=false,defeated=false; uint32_t minutesLeft=0,msToTick=0; };
std::unordered_map<uint32_t,UlduarAlgalonState> ulduarAlgalon;

/// 4.1564 go_celestial_planetarium_access::GossipHello (the 10-man console 194628; the catalog's lock 579 already asks
/// for the Celestial Planetarium Key): once per instance, Brann is summoned at his intro spawn point and starts his
/// intro, DATA_ALGALON_SUMMON_STATE, both sigil doors open. Returns false (the use goes on as the reference's does).
/// Deviations: the console is not deleted 5 s later (it stays, and a second use does nothing); PermBindAllPlayers is
/// the realm's own bind rule (the boss kill binds).
void ulduarPlanetariumUsed(LocalRealmPlayer& p,const LocalGameObject& console,const std::vector<LocalRealmPlayer*>& players) {
    if(p.mapId!=uld4::kMap||!p.instanceId||console.entry!=uld4::kConsole10)return;
    auto& st=ulduarAlgalon[p.instanceId];
    if(st.consoleUsed||st.timerRunning||st.defeated)return;
    st.consoleUsed=true;
    const auto& b=uld4::kBrannIntroSpawnPos;
    if(auto* brann=npcSummonAt(uld4::kMap,p.instanceId,0,uld4::kBrann,b[0],b[1],b[2],b[3],kLocalSummonManual,0,0,players))
        if(auto* ai=ensureCreatureAI(*brann,players))ai->doAction(3); // ACTION_START_INTRO
    for(const auto* o:content->instanceObjectsNear(uld4::kMap,1632.02f,-182.921f,40.f))
        if(o->entry==uld4::kSigilDoor1||o->entry==uld4::kSigilDoor2){SmartUnit u;u.g=o;smartSetGoState(0,{u},p.instanceId);} // GO_STATE_ACTIVE
    LOG_INFO("[LOCAL_INSTANCE_PORT] ulduar planetarium used instance=",p.instanceId," player=",p.guid);
}

// ---------------------------------------------------------------- 4.1564 Ulduar: Algalon the Observer

// port 32871 boss_algalon_the_observer Northrend/Ulduar/Ulduar/boss_algalon_the_observer.cpp
/// 4.1564 boss_algalon_the_observer (ScriptedAI). Reset: passive, attackable, faction 190, Dual Wield; after a FAIL his
/// first pull is spent and he comes back with the intro. Start intro (Brann's summon): immune to characters, Arrival and
/// Ride the Lightning, home at his landing point; 5 s the lightning ends and (first pull) intro line 1, 10 s he lands,
/// 15 s / 23 s intro lines 2 and 3 (first pull), 36 s attackable and Brann leaves. Engaged: unselectable and immune to
/// creatures, his timer line, IN_PROGRESS 14 s (1.5 s) later; on the first pull the one-hour timer starts, his aggro line
/// at 16 s and the fight 26 s (else 8.5 s) after the pull: selectable, faction 14, the eleven Living Constellations, then
/// Quantum Strike at 3.5 s (3-4.5 s), Phase Punch at 15.5 s (15.5 s), the Collapsing Stars at 16.5 s (60 s, topping them
/// up to four, with his line and emote), Cosmic Smash at 26 s (25.5 s), three idle constellations woken at 60 s (50 s),
/// Big Bang at 90 s (90.5 s, with his line and emote, the constellations pausing 9.5 s) and Ascend to the Heavens at
/// 6 min. Leaving the room (47 yd from home, below z 410) ascends. At 20 % his phase-two line: constellations, stars and
/// black holes go, four Worm Holes at the stars' points. At 2 % the fight is won: friendly, unselectable, DONE 1.5 s
/// later, 8.7 s later he walks to his outro point: the kill credit and the chest at 3.2 s, selectable at 4.4 s, Brann at
/// 10.5 s, his five outro lines (17.5 s to 113 s) and his teleport out at 119.5 s. When the timer runs out: his three
/// despawn lines (5/17/26 s), Ascend to the Heavens at 26 s if in combat, his teleport at 32 s, gone at 39 s. A character
/// slain: his kill line one time in three. GetData 1 "He Feeds on Your Tears" (no character died in the fight).
/// Deviations:
///  * Phase Punch 64412 (its periodic dummy spell_algalon_phase_punch_aura) is refused: the port deals its 8788-10212
///    shadow at the victim and counts the stacks itself (45 s); the fifth stack puts the character into the black holes'
///    phase for 10 s (Phase Punch 64417). The Phase Punch Alpha transparency auras are not shown.
///  * The black holes' phase (aura 261 phase 16 of Black Hole 62168, Worm Hole 65250, Phase Punch 64417) is not a real
///    phase here: a character within 6 yd of a Black Hole or Worm Hole (refreshed every 0.5 s, 10 s) or at five Phase
///    Punch stacks counts as in it, and the only thing it changes is that Big Bang does not hit it (the reference's
///    phased characters are not in Algalon's phase). The Dark Matter of that phase (33089, phase 16 spawns) is not met,
///    the Black Hole damage 62169 is not applied and Algalon keeps such a character as a target.
///  * Big Bang 64443 (spell_algalon_big_bang) is refused: the port stands 8 s (no cast bar), then deals 76313-88687
///    physical to every living character of the instance not in the black holes' phase; with no one hit he ascends.
///  * Ascend to the Heavens 64487 is refused: 2 s (no cast bar), then 655500-724500 shadow to every character within
///    150 yd.
///  * Cosmic Smash 62301 (force casts summoning the two asteroid stalkers) and its missile 62304/62311
///    (spell_algalon_cosmic_smash_damage) are refused: the port marks a random character's point with the Asteroid
///    Target 33104 (Cosmic Smash visual 62300) and 4 s later deals 41438-43562 nature to every character within 100 yd
///    of it, divided by the distance beyond 10 yd and doubled divided between 6 and 10 yd; no knockback, no falling
///    asteroid (33105).
///  * Summon Azeroth 64994 is refused: Azeroth 34246 and its Reorigination are not there; the channel emote state, the
///    hover and the kneel stand state are not shown; Supermassive Fail 65311 (an achievement criteria reset) is not cast.
///  * The Collapsing Stars' Black Holes (Summon Black Hole 62189 is refused) are summoned by the stars' ports; Algalon
///    finds them by entry (the instance's JustSummoned forwarding).
///  * "Herald of the Titans" (the item level check every 5 s) is not reproduced: GetData 2 is 0.
///  * A wipe does not despawn and resummon him: he takes his intro again from his summon point 2 s after the reset.
///  * The timer is kept in memory (UlduarAlgalonState); no world state shows it.
///  * The 25-man Cosmic Smash target count (3) and chest are the 10-man ones.
struct PortAlgalon : LocalBossAI {
    enum : uint32_t { kArrival=64997, kRideTheLightning=64986, kQuantumStrike=64395, kPhasePunch=64412, kBigBang=64443,
                      kAscend=64487, kCosmicSmashDmg=62311, kCosmicSmashVisual=62300, kKillCredit=65184, kDualWield=42459,
                      kChest=194821 };
    enum : uint32_t { kEventIntro1=7, kEventIntro2=8, kEventIntro3=9, kEventIntroFinish=10, kEventSayAggro=11, kEventIntroTimerDone=12,
                      kEventQuantumStrike=13, kEventPhasePunch=14, kEventCollapsingStar=15, kEventBigBang=16, kEventAscend=18,
                      kEventEvade=19, kEventCosmicSmash=20, kEventOutroStart=22, kEventOutro1=23, kEventOutro2=24, kEventOutro3=25,
                      kEventOutro4=26, kEventOutro5=27, kEventOutro6=28, kEventOutro7=29, kEventOutro8=30, kEventOutro9=31,
                      kEventOutro10=32, kEventOutro11=33, kEventActivateConstellation=34, kEventInProgress=36, kEventDespawn1=37,
                      kEventDespawn2=38, kEventDespawn3=39, kEventDespawn4=40, kEventDespawn5=41, kEventIntroDescend=44,
                      kEventDespawnSelf=100 };
    enum : int32_t { kActionInit=1, kActionDespawn=2, kActionStartIntro=3, kActionFinishIntro=4, kActionActivateStar=5,
                     kActionBigBang=6, kActionAscend=7, kActionOutro=8 };
    enum : uint8_t { kPhaseRolePlay=1, kPhaseBigBang=2 };
    enum : uint8_t { kSayIntro1=0, kSayIntro2=1, kSayIntro3=2, kSayStartTimer=3, kSayAggro=4, kSayCollapsingStar=5, kEmoteCollapsingStar=6,
                     kSayBigBang=7, kEmoteBigBang=8, kSayAscend=9, kEmoteCosmicSmash=10, kSayPhaseTwo=11, kSayOutro1=12,
                     kSayDespawn1=17, kSayKill=20 };
    static constexpr float kConstellationPos[11][4]={
        {1625.208f,-267.2771f,446.4296f,5.044002f},{1593.389f,-299.4325f,432.4636f,6.073746f},{1668.317f,-324.7676f,457.9394f,3.211406f},
        {1685.613f,-300.1219f,443.2366f,3.385939f},{1592.242f,-325.5323f,446.9508f,0.226893f},{1658.279f,-262.5490f,441.9073f,4.188790f},
        {1635.821f,-363.3442f,424.3459f,1.466077f},{1591.706f,-263.8201f,441.4153f,5.253441f},{1672.188f,-357.2484f,436.7337f,2.338741f},
        {1678.677f,-276.3280f,427.7531f,3.979351f},{1615.800f,-348.0065f,442.9586f,1.134464f}};
    static constexpr float kCollapsingStarPos[4][4]={
        {1649.438f,-319.8127f,418.3941f,1.082104f},{1647.005f,-288.6790f,417.3955f,3.490659f},
        {1622.451f,-321.1563f,417.6188f,4.677482f},{1615.060f,-291.6816f,417.7796f,3.490659f}};
    static constexpr float kOutroPos[4]={1633.64f,-317.78f,417.3211f,1.605703f};
    static constexpr float kBrannOutroPos[4]={1632.023f,-243.7434f,417.9118f,0.f};
    bool fightWon=false,phaseTwo=false,fedOnTears=true,firstPull=true,herald=true; // 4.1899 _heraldOfTheTitans
    uint32_t heraldCheckMs=0; // EVENT_CHECK_HERALD_ITEMS (5 s) until it fails
    /// IsValidHeraldItem: item level 226 at most, 232 for a shield, weapon, relic or held-in-off-hand item.
    static bool validHeraldItem(const LocalItemDefinition& d) {
        if(d.itemLevel<=226)return true;
        if(d.itemLevel>232)return false;
        switch(d.inventoryType){case 13:case 14:case 15:case 17:case 21:case 22:case 23:case 25:case 26:case 28:return true;default:return false;}
    }
    /// DoCheckHeraldOfTheTitans: any character in combat wearing a heavier item ends it; true once it failed.
    bool checkHerald() {
        if(!herald)return true;
        for(auto* p:uld4::instancePlayers(*this)) {
            if(!g.combatActive(*p))continue;
            for(const uint32_t id:p->equipment)if(id)if(const auto* d=g.content->item(id);d&&!validHeraldItem(*d)){herald=false;return true;}
        }
        return false;
    }
    uint32_t bigBangMs=0,ascendMs=0,resummonMs=0,checkMs=0;
    struct Smash { float x=0,y=0,z=0; uint32_t ms=0; };
    std::vector<Smash> smashes;
    std::unordered_map<uint64_t,std::pair<uint8_t,uint32_t>> punchStacks; // character -> stacks, ms left
    std::unordered_map<uint64_t,uint32_t> voidMs;                          // character -> ms left in the black holes' phase
    using LocalBossAI::LocalBossAI;
    UlduarAlgalonState& state(){return g.ulduarAlgalon[me().instanceId];}
    void initializeAI() override {firstPull=!state().firstPullDone;reset();}
    uint32_t getData(uint32_t id) override {return id==1?(fedOnTears?1u:0u):id==2?(herald?1u:0u):0u;} // DATA_HERALD_OF_THE_TITANS 2
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);} // summons.Summon (a ScriptedAI: no zone combat)
    void despawnEntries(std::initializer_list<uint32_t> entries) {
        for(const auto e:entries)for(auto* m:creaturesWithEntry(e))despawnOrUnsummon(*m);
        std::erase_if(summons,[&](uint64_t id){const auto* m=g.npc(id);return !m||m->npcUnsummoned||m->npcDespawnPending;});
    }
    void despawnAll() {despawnSummons();despawnEntries({uld4::kBlackHole,uld4::kVoidZoneVisual,uld4::kWormHole,uld4::kUnleashedDarkMatter,uld4::kAsteroidTarget});}
    void reset() override {
        if(fightWon)return;
        events.reset();despawnAll();smashes.clear();punchStacks.clear();voidMs.clear();bigBangMs=ascendMs=0;herald=true;heraldCheckMs=0;
        setReactState(0);setUnitFlag(kLocalUnitFlagImmuneToPc,false);setFaction(190);doCastSelf(kDualWield,true);
        phaseTwo=false;
        if(me().instanceId) {
            if(bossState(uld4::kBossAlgalon)==kLocalBossFail) {
                firstPull=false;state().firstPullDone=true;
                resummonMs=2000; // deviation: DATA_RESUMMON_ALGALON's despawn and resummon - the intro again, 2 s later
            }
            setBossState(uld4::kBossAlgalon,kLocalBossNotStarted);
        }
    }
    void enterEvadeMode() override {
        if(fightWon)return;
        if(uld3::randomPlayer(*this,120.f)){setInCombatWithZone();return;} // SelectTargetFromPlayerList(120)
        // events.GetPhaseMask() & PHASE_NORMAL is always 0 in the reference: no ascend here.
        if(me().instanceId)setBossState(uld4::kBossAlgalon,kLocalBossFail);
        reset();
    }
    void killedUnit(uint64_t victim_) override {if(playerUnit(victim_)&&!urand(0,2))talk(kSayKill);}
    void setHome(const float* p){me().homeX=p[0];me().homeY=p[1];me().homeZ=p[2];}
    void doAction(int32_t action) override {
        switch(action) {
            case kActionStartIntro:
                setUnitFlag(kLocalUnitFlagImmuneToPc,true);
                doCastSelf(kArrival,true);doCastSelf(kRideTheLightning,true);
                setHome(uld4::kAlgalonLandPos);
                events.reset();events.setPhase(kPhaseRolePlay);
                events.schedule(kEventIntro1,5000,0,kPhaseRolePlay);
                events.schedule(kEventIntroDescend,10000,0,kPhaseRolePlay);
                events.schedule(kEventIntro2,15000,0,kPhaseRolePlay);
                events.schedule(kEventIntro3,23000,0,kPhaseRolePlay);
                events.schedule(kEventIntroFinish,36000,0,kPhaseRolePlay);
                break;
            case kActionDespawn:
                fightWon=true;
                events.reset();despawnAll();
                events.setPhase(kPhaseRolePlay);
                events.schedule(kEventDespawn1,5000);
                events.schedule(kEventDespawn2,17000);
                events.schedule(kEventDespawn3,26000);
                if(engaged())events.schedule(kEventDespawn4,26000);
                events.schedule(kEventDespawn5,32000);
                events.schedule(kEventDespawnSelf,39000);
                setReactState(0);resetAllThreat();setFaction(35);setUnitFlag(kLocalUnitFlagNotSelectable,true);interruptNonMeleeSpells();
                if(me().instanceId)setBossState(uld4::kBossAlgalon,kLocalBossNotStarted);
                break;
            case kActionInit:
                firstPull=false;fedOnTears=false;setUnitFlag(kLocalUnitFlagImmuneToPc,false);state().firstPullDone=true;
                break;
            case kActionAscend:
                despawnAll();
                events.setPhase(kPhaseBigBang);
                events.schedule(kEventAscend,1500);
                break;
            default: break;
        }
    }
    void justEngagedWith(uint64_t) override {
        if(fightWon)return;
        if(!me().instanceId){enterEvadeModeOf(me());return;}
        setInCombatWithZone();
        setUnitFlag(kLocalUnitFlagNotSelectable,true);setUnitFlag(kLocalUnitFlagImmuneToNpc,true);
        events.reset();events.setPhase(kPhaseRolePlay);
        events.schedule(kEventInProgress,firstPull?14000:1500);
        talk(kSayStartTimer);
        uint32_t introDelay=8500;
        if(firstPull) {
            firstPull=false;
            auto& st=state();st.firstPullDone=true;
            if(!st.timerRunning&&!st.defeated){st.timerRunning=true;st.minutesLeft=60;st.msToTick=60000;} // DATA_DESPAWN_ALGALON
            events.schedule(kEventSayAggro,16000);
            introDelay=26000;
        }
        events.schedule(kEventIntroTimerDone,introDelay);
        events.schedule(kEventQuantumStrike,3500+introDelay);
        events.schedule(kEventPhasePunch,15500+introDelay);
        events.schedule(kEventCollapsingStar,16500+introDelay);
        events.schedule(kEventCosmicSmash,26000+introDelay);
        events.schedule(kEventActivateConstellation,60000+introDelay);
        events.schedule(kEventBigBang,90000+introDelay);
        events.schedule(kEventAscend,360000+introDelay);
        heraldCheckMs=checkHerald()?0:5000;
    }
    void movementInform(uint32_t type,uint32_t point) override {if(type==kLocalMotionPoint&&point==2)setFacing(kOutroPos[3]);}
    void damageTaken(uint64_t,uint32_t& damage) override {
        if(fightWon){damage=0;return;}
        if(!phaseTwo&&healthBelowPctDamaged(20,damage)) {
            phaseTwo=true;
            talk(kSayPhaseTwo);
            despawnEntries({uld4::kLivingConstellation,uld4::kCollapsingStar,uld4::kBlackHole,uld4::kVoidZoneVisual});
            events.cancel(kEventCollapsingStar);events.cancel(kEventActivateConstellation);
            for(const auto& p:kCollapsingStarPos)summon(uld4::kWormHole,p[0],p[1],p[2],p[3],kLocalSummonManual,0);
        } else if(healthBelowPctDamaged(2,damage)&&!fightWon) {
            fightWon=true;damage=0;
            setReactState(0);stopMoving();resetAllThreat();setFaction(35);setUnitFlag(kLocalUnitFlagNotSelectable,true);
            events.reset();despawnAll();interruptNonMeleeSpells();bigBangMs=ascendMs=0;smashes.clear();
            events.setPhase(kPhaseRolePlay);
            events.schedule(kEventOutroStart,1500);
            events.schedule(kEventOutro1,7200);
            events.schedule(kEventOutro2,8700);
        }
    }
    bool isInRoom() {
        if(distance2(me().x,me().y,0.f,me().homeX,me().homeY,0.f)>47.f*47.f||me().z<410.f){doAction(kActionAscend);return false;}
        return true;
    }
    bool inVoid(uint64_t id) const {return voidMs.count(id)!=0;}
    /// The Collapsing Stars' black holes swallowing Living Constellations (Constellation Phase Effect 65509 on a
    /// constellation within 6 yd: SpellHit, both despawn with the void zone) and the black holes' phase of characters.
    void blackHoleTick(uint32_t diff) {
        for(auto it=voidMs.begin();it!=voidMs.end();)if(it->second>diff){it->second-=diff;++it;}else it=voidMs.erase(it);
        for(auto it=punchStacks.begin();it!=punchStacks.end();)if(it->second.second>diff){it->second.second-=diff;++it;}else it=punchStacks.erase(it);
        if(checkMs>diff){checkMs-=diff;return;}
        checkMs=500;
        std::vector<LocalRealmNpc*> holes=creaturesWithEntry(uld4::kBlackHole);
        for(auto* w:creaturesWithEntry(uld4::kWormHole))holes.push_back(w);
        const auto chars=uld4::instancePlayers(*this);
        for(auto* h:holes) {
            if(!h||h->dead||h->npcUnsummoned||h->npcDespawnPending)continue;
            for(auto* p:chars)if(distance2(h->x,h->y,h->z,p->x,p->y,p->z)<=6.f*6.f)voidMs[p->guid]=10000;
            if(h->entry!=uld4::kBlackHole)continue;
            for(auto* c:creaturesWithEntryInRange(uld4::kLivingConstellation,200.f)) {
                if(!c||c->dead||distance2(h->x,h->y,h->z,c->x,c->y,c->z)>6.f*6.f)continue;
                const float hx=h->x,hy=h->y,hz=h->z;
                // SpellHit: DoStartTimedAchievement(EVENT, EVENT_ID_SUPERMASSIVE_START), then the hole's Black Hole
                // Credit 65312 - taken as reaching every character of the instance (BE_SPELL_TARGET 65312, Supermassive).
                startTimedAchievement(21697);doUpdateAchievementCriteria(28,65312);
                despawnOrUnsummon(*c);despawnOrUnsummon(*h);
                for(auto* v:creaturesWithEntry(uld4::kVoidZoneVisual))if(distance2(hx,hy,hz,v->x,v->y,v->z)<=10.f*10.f){despawnOrUnsummon(*v);break;}
                break;
            }
        }
    }
    void preUpdate(uint32_t diff) override {
        // EVENT_UPDATE_ALGALON_TIMER (instance_ulduar): a minute at a time, ACTION_DESPAWN_ALGALON at 0.
        if(me().instanceId) {
            auto& st=state();
            if(st.timerRunning&&!st.defeated) {
                if(st.msToTick>diff)st.msToTick-=diff;
                else {
                    st.msToTick=60000;
                    if(st.minutesLeft)--st.minutesLeft;
                    if(!st.minutesLeft){st.timerRunning=false;st.defeated=true;doAction(kActionDespawn);} // DATA_ALGALON_DEFEATED
                }
            }
        }
        if(resummonMs) {
            if(resummonMs>diff)resummonMs-=diff;
            else {resummonMs=0;const auto& p=uld4::kAlgalonSummonPos;nearTeleportTo(p[0],p[1],p[2],p[3]);doAction(kActionStartIntro);}
        }
        if(fightWon||!engaged())return;
        if(heraldCheckMs){if(heraldCheckMs>diff)heraldCheckMs-=diff;else heraldCheckMs=checkHerald()?0:5000;}
        blackHoleTick(diff);
        // "He Feeds on Your Tears": a character's death while IN_PROGRESS (OnUnitDeath -> ACTION_FEEDS_ON_TEARS_FAILED).
        if(fedOnTears&&me().instanceId&&bossState(uld4::kBossAlgalon)==kLocalBossInProgress)
            for(auto* p:players())if(p&&p->dead&&p->mapId==me().mapId&&p->instanceId==me().instanceId){fedOnTears=false;break;}
        for(auto it=smashes.begin();it!=smashes.end();) {
            if(it->ms>diff){it->ms-=diff;++it;continue;}
            for(auto* p:uld4::instancePlayers(*this)) {
                const float d=std::sqrt(distance2(p->x,p->y,0.f,it->x,it->y,0.f));
                if(d>100.f)continue;
                uint32_t dmg=urand(41438,43562);
                if(d>=10.f)dmg=uint32_t(float(dmg)/d);
                else if(d>6.f)dmg=uint32_t(float(dmg)/d)*2;
                g.npcAuraDamage(me(),*p,kCosmicSmashDmg,8,dmg,players(),false);
            }
            it=smashes.erase(it);
        }
    }
    void bigBangLands() {
        bool any=false;
        for(auto* p:uld4::instancePlayers(*this))if(!inVoid(p->guid)){any=true;uld4::carriedDamage(*this,*p,kBigBang,1,76313,88687);}
        if(!any)doAction(kActionAscend); // spell_algalon_big_bang::CheckTargets
    }
    void ascendLands() {
        for(auto* p:uld4::instancePlayers(*this))if(distance2(me().x,me().y,me().z,p->x,p->y,p->z)<=150.f*150.f)uld4::carriedDamage(*this,*p,kAscend,32,655500,724500);
    }
    void phasePunch() {
        auto* p=playerUnit(victim());if(!p)return;
        uld4::carriedDamage(*this,*p,kPhasePunch,32,8788,10212);
        auto& s=punchStacks[p->guid];s.first=uint8_t(s.first+1);s.second=45000;
        if(s.first>=5){punchStacks.erase(p->guid);voidMs[p->guid]=10000;} // Phase Punch 64417 at the fifth stack
    }
    uint32_t activeStars() {uint32_t n=0;for(const auto id:summons)if(const auto* m=g.npc(id);m&&m->entry==uld4::kCollapsingStar&&!m->dead&&!m->npcUnsummoned)++n;return n;}
    void constellationsAction(int32_t action,uint32_t max) {
        uint32_t n=0;
        for(const auto id:summons) {
            auto* m=g.npc(id);
            if(!m||m->entry!=uld4::kLivingConstellation||m->dead||m->npcUnsummoned)continue;
            if(action==kActionActivateStar) {
                auto* ai=g.bindAI(*m,players());
                if(!ai)ai=g.ensureCreatureAI(*m,players());
                if(!ai||ai->getData(0))continue;
                ai->doAction(action);
                if(++n>=max)break;
            } else doActionOf(*m,action);
        }
    }
    void updateAI(uint32_t diff) override {
        const uint8_t noUpdateMask=uint8_t((1u<<(kPhaseRolePlay-1))|(1u<<(kPhaseBigBang-1)));
        if(!(events.phaseMask()&noUpdateMask)&&(!updateVictim()||!isInRoom()))return;
        events.update(diff);
        // The port-carried casts hold the events as the reference's cast bars do (UNIT_STATE_CASTING).
        if(bigBangMs){if(bigBangMs>diff){bigBangMs-=diff;return;}bigBangMs=0;holdChase(false);bigBangLands();}
        if(ascendMs){if(ascendMs>diff){ascendMs-=diff;return;}ascendMs=0;ascendLands();}
        if(!(events.phaseMask()&(1u<<(kPhaseRolePlay-1)))&&casting())return;
        switch(events.execute()) {
            case kEventIntro1: removeAurasDueToSpell(kRideTheLightning);if(firstPull)talk(kSayIntro1);break;
            case kEventIntroDescend: {const auto& p=uld4::kAlgalonLandPos;movePoint(1,p[0],p[1],p[2]);break;}
            case kEventIntro2: if(firstPull)talk(kSayIntro2);break;
            case kEventIntro3: if(firstPull)talk(kSayIntro3);break;
            case kEventIntroFinish:
                events.reset();
                setUnitFlag(kLocalUnitFlagImmuneToPc,false);
                for(auto* b:creaturesWithEntry(uld4::kBrann))if(!b->dead)doActionOf(*b,kActionFinishIntro);
                break;
            case kEventSayAggro: talk(kSayAggro);break;
            case kEventInProgress: setBossState(uld4::kBossAlgalon,kLocalBossInProgress);break;
            case kEventIntroTimerDone: {
                setUnitFlag(kLocalUnitFlagNotSelectable,false);setUnitFlag(kLocalUnitFlagImmuneToNpc,false);
                events.setPhase(0);
                setReactState(2);setFaction(14); // FACTION_MONSTER
                if(auto* t=uld3::randomPlayer(*this,150.f))attackStart(me(),t->guid);
                setInCombatWithZone();
                for(const auto& p:kConstellationPos)summon(uld4::kLivingConstellation,p[0],p[1],p[2],p[3],kLocalSummonDead,0);
                break;
            }
            case kEventQuantumStrike: doCastVictim(kQuantumStrike);events.repeat(urand(3000,4500));break;
            case kEventPhasePunch: phasePunch();events.repeat(15500);break;
            case kEventCollapsingStar: {
                talk(kSayCollapsingStar);talk(kEmoteCollapsingStar);
                for(uint32_t i=activeStars();i<4;++i) {
                    const auto& p=kCollapsingStarPos[i];
                    summon(uld4::kCollapsingStar,p[0],p[1],p[2],p[3],kLocalSummonCorpseTimed,2000);
                }
                events.repeat(60000);
                break;
            }
            case kEventCosmicSmash: {
                talk(kEmoteCosmicSmash);
                { // 4.1900 SPELLVALUE_MAX_TARGETS RAID_MODE(1, 3): that many distinct characters
                    std::vector<uint64_t> picked;
                    for(uint32_t i=0,n=raidMode(1u,3u);i<n*3&&picked.size()<n;++i) {
                        const uint64_t t=selectTarget(Select::Random,0,0.f,true);
                        if(!t||std::find(picked.begin(),picked.end(),t)!=picked.end())continue;
                        picked.push_back(t);
                        float x,y,z;
                        if(unitPosition(t,x,y,z)) {
                            smashes.push_back({x,y,z,4000});
                            if(auto* a=summon(uld4::kAsteroidTarget,x,y,z,0.f,kLocalSummonTimed,6000))castSpellBy(*a,a->guid,kCosmicSmashVisual,true);
                        }
                    }
                }
                events.repeat(25500);
                break;
            }
            case kEventActivateConstellation:
                if(events.phaseMask()&noUpdateMask){events.repeat(4000);break;}
                constellationsAction(kActionActivateStar,3);
                events.repeat(50000);
                break;
            case kEventBigBang:
                talk(kSayBigBang);talk(kEmoteBigBang);
                constellationsAction(kActionBigBang,0);
                bigBangMs=8000;holdChase(true); // deviation: the 8 s cast of Big Bang 64443
                events.repeat(90500);
                break;
            case kEventAscend:
                talk(kSayAscend);
                ascendMs=2000; // deviation: the 2 s cast of Ascend to the Heavens 64487
                events.schedule(kEventEvade,2500);
                break;
            case kEventEvade: events.reset();enterEvadeModeOf(me());return;
            case kEventOutroStart:
                if(me().instanceId){setBossState(uld4::kBossAlgalon,kLocalBossDone);auto& st=state();st.timerRunning=false;st.defeated=true;}
                break;
            case kEventOutro1: removeAllAuras();break;
            case kEventOutro2:
                movePoint(2,kOutroPos[0],kOutroPos[1],kOutroPos[2]);
                events.schedule(kEventOutro3,3200);events.schedule(kEventOutro4,4400);events.schedule(kEventOutro5,10500);
                events.schedule(kEventOutro6,17500);events.schedule(kEventOutro7,57500);events.schedule(kEventOutro8,75500);
                events.schedule(kEventOutro9,87500);events.schedule(kEventOutro10,113000);events.schedule(kEventOutro11,119500);
                break;
            case kEventOutro3: doCastSelf(kKillCredit,true);summonGameObject(raidMode(uint32_t(kChest),194822u),1632.1f,-306.561f,417.321f,4.69494f,0);break; // 4.1707 RAID_MODE(GO_ALGALON_CHEST, GO_ALGALON_CHEST_HERO)
            case kEventOutro4: setUnitFlag(kLocalUnitFlagNotSelectable,false);break;
            case kEventOutro5:
                if(auto* b=summon(uld4::kBrann,kBrannOutroPos[0],kBrannOutroPos[1],kBrannOutroPos[2],kBrannOutroPos[3],kLocalSummonTimed,131500))
                    doActionOf(*b,kActionOutro);
                break;
            case kEventOutro6: talk(kSayOutro1);break;
            case kEventOutro7: talk(kSayOutro1+1);break;
            case kEventOutro8: talk(kSayOutro1+2);break;
            case kEventOutro9: talk(kSayOutro1+3);break;
            case kEventOutro10: talk(kSayOutro1+4);break;
            case kEventOutro11: doCastSelf(uld3::kTeleport);events.schedule(kEventDespawnSelf,3000);break;
            case kEventDespawn1: talk(kSayDespawn1);break;
            case kEventDespawn2: talk(kSayDespawn1+1);break;
            case kEventDespawn3: talk(kSayDespawn1+2);break;
            case kEventDespawn4: ascendLands();break;
            case kEventDespawn5: doCastSelf(uld3::kTeleport);events.schedule(kEventDespawnSelf,3000);break;
            case kEventDespawnSelf: despawnOrUnsummon(me());return;
            default: break;
        }
        if(!fightWon&&!bigBangMs)doMeleeAttackIfReady();
    }
};

// port 34064 npc_brann_bronzebeard_algalon Northrend/Ulduar/Ulduar/boss_algalon_the_observer.cpp
/// 4.1564 npc_brann_bronzebeard_algalon (CreatureAI). Start intro: he runs his eleven intro points (8 s pause and walking
/// after the third), the fifth and sixth as straight moves at 2.5 yd/s; at the sixth he faces the Planetarium, runs again,
/// says his first line and 7.5 s later summons Algalon (unless he is there) at his summon point with his intro. Finish
/// intro: his second line and the walk back, gone at the last point. Outro: to his outro point (facing 4.65), his outro
/// line at 87.5 s, to his end point at 116.5 s.
/// Deviations: the two straight spline moves are point moves (their travel time still waited for); Algalon is summoned
/// by the map with no summoner as the reference's (Map::SummonCreature).
struct PortBrannAlgalon : LocalCreatureAI {
    enum : uint32_t { kEventMoveIntro=2, kEventSummonAlgalon=3, kEventOutro1=4, kEventOutro2=5, kEventReachTalkPoint=6 };
    enum : uint8_t { kSayIntro1=0, kSayIntro2=1, kSayOutro=2 };
    static constexpr float kWaypoint[11][3]={
        {1642.482f,-164.0812f,427.2602f},{1635.000f,-169.5145f,427.2523f},{1632.814f,-173.9334f,427.2621f},
        {1632.676f,-190.5927f,427.2631f},{1631.497f,-214.2221f,418.1152f},{1636.455f,-263.6647f,417.3213f},
        {1624.1223f,-267.04172f,417.3216f},{1631.497f,-214.2221f,418.1152f},{1632.676f,-190.5927f,425.8831f},
        {1632.814f,-173.9334f,427.2621f},{1635.000f,-169.5145f,427.2523f}};
    static constexpr float kOutroPos[2][3]={{1631.986f,-297.7831f,417.3210f},{1633.832f,-216.2948f,417.0463f}};
    uint32_t currentPoint=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(0);}
    void doAction(int32_t action) override {
        switch(action) {
            case 3: me().npcWalking=false;currentPoint=0;events.reset();events.schedule(kEventMoveIntro,1);break; // ACTION_START_INTRO
            case 4: talk(kSayIntro2);events.schedule(kEventMoveIntro,1);break;                                    // ACTION_FINISH_INTRO
            case 8:                                                                                                // ACTION_OUTRO
                movePoint(11,kOutroPos[0][0],kOutroPos[0][1],kOutroPos[0][2]);
                events.schedule(kEventOutro1,87500);events.schedule(kEventOutro2,116500);
                break;
            default: break;
        }
    }
    void movementInform(uint32_t type,uint32_t point) override {
        if(type!=kLocalMotionPoint||point>=1000)return;
        uint32_t delay=1;
        currentPoint=point+1;
        switch(point) {
            case 2: delay=8000;me().npcWalking=true;break;
            case 10: despawnOrUnsummon(me());return;
            case 11: setFacing(4.6528215f);return;
            case 12: return;
            default: break;
        }
        events.schedule(kEventMoveIntro,delay);
    }
    void updateAI(uint32_t diff) override {
        events.update(diff);
        switch(events.execute()) {
            case kEventMoveIntro:
                if(currentPoint<11) {
                    const auto& d=kWaypoint[currentPoint];
                    if(currentPoint==5||currentPoint==6) {
                        const uint32_t travel=uint32_t(std::sqrt(distance2(me().x,me().y,0.f,d[0],d[1],0.f))/2.5f*1000.f)+500;
                        movePoint(1000+currentPoint,d[0],d[1],d[2]);
                        if(currentPoint==6)events.schedule(kEventReachTalkPoint,travel);
                        else{currentPoint=6;events.schedule(kEventMoveIntro,travel);}
                    } else movePoint(currentPoint,d[0],d[1],d[2]);
                }
                break;
            case kEventReachTalkPoint:
                currentPoint=7;setFacing(4.7760954f);me().npcWalking=false;
                talk(kSayIntro1);
                events.schedule(kEventSummonAlgalon,7500);
                break;
            case kEventSummonAlgalon:
                if(me().instanceId&&creaturesWithEntry(uld4::kAlgalon).empty()) {
                    const auto& p=uld4::kAlgalonSummonPos;
                    if(auto* a=g.npcSummonAt(me().mapId,me().instanceId,0,uld4::kAlgalon,p[0],p[1],p[2],p[3],kLocalSummonManual,0,0,players()))
                        if(auto* ai=g.ensureCreatureAI(*a,players()))ai->doAction(3); // ACTION_START_INTRO
                }
                break;
            case kEventOutro1: talk(kSayOutro);break;
            case kEventOutro2: movePoint(12,kOutroPos[1][0],kOutroPos[1][1],kOutroPos[1][2]);break;
            default: break;
        }
    }
};

// port 32955 npc_collapsing_star Northrend/Ulduar/Ulduar/boss_algalon_the_observer.cpp
/// 4.1564 npc_collapsing_star (NullCreatureAI): wanders within 25 yd and collapses (1 % of its health every second); the
/// killing damage casts Black Hole Spawn Visual and summons its Black Hole, which casts Black Hole Explosion at once
/// (16088-16912 shadow within 200 yd) and its void zone visual (Algalon Void Zone Visual Stalker 34100, Void Zone Visual
/// 64469).
/// Deviations: Collapse 62018 (spell_algalon_collapse_aura) and Summon Black Hole 62189 / Summon Void Zone Visual 64470
/// are refused: the port takes the 1 % each second itself and summons both creatures (no TempSummon summoner link to
/// Algalon; he finds them by entry). The Black Hole's own triggers (Black Hole Trigger 62185, Constellation Phase
/// Trigger 65508) are refused: Algalon's port carries their 6 yd checks.
struct PortCollapsingStar : LocalCreatureAI {
    enum : uint32_t { kSpawnVisual=62003, kBlackHoleExplosion=64122, kVoidZoneVisual=64469 };
    uint32_t collapseMs=1000;bool collapsed=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {sightAggro=false;setReactState(0);setCombatMovement(false);moveRandom(25.f);collapseMs=1000;}
    void moveInLineOfSight(uint64_t) override {}
    void blackHole() {
        if(collapsed)return;
        collapsed=true;
        doCastSelf(kSpawnVisual,true);
        const float x=me().x,y=me().y,z=me().z;
        if(auto* h=summon(uld4::kBlackHole,x,y,z,0.f,kLocalSummonManual,0))castSpellBy(*h,0,kBlackHoleExplosion,false);
        if(auto* v=summon(uld4::kVoidZoneVisual,x,y,z,0.f,kLocalSummonManual,0))castSpellBy(*v,v->guid,kVoidZoneVisual,true);
    }
    void damageTaken(uint64_t,uint32_t& damage) override {if(damage>=me().health)blackHole();}
    void updateAI(uint32_t diff) override {
        if(me().dead||collapsed)return;
        if(collapseMs>diff){collapseMs-=diff;return;}
        collapseMs+=1000-diff;if(collapseMs>1000)collapseMs=1000;
        const uint32_t dmg=std::max<uint32_t>(1,me().maxHealth/100);
        if(dmg>=me().health){blackHole();g.npcKillSelf(me(),players());return;}
        me().health-=dmg;
    }
};

// port 33052 npc_living_constellation Northrend/Ulduar/Ulduar/boss_algalon_the_observer.cpp
/// 4.1564 npc_living_constellation (ScriptedAI): passive until Algalon wakes it (aggressive, selectable, attackable, a
/// character within 250 yd attacked with 100 threat, in combat with the zone); Arcane Barrage every 5 s at one random
/// enemy; Algalon's Big Bang delays it 9.5 s. GetData 0: woken. A Black Hole swallowing it is Algalon's port's.
/// Deviations: Arcane Barrage 64599 with SPELLVALUE_MAX_TARGETS 1 is carried as its 4163-4837 arcane at one random
/// enemy of its threat list (the spell's own area would hit every enemy; no 2 s cast bar).
struct PortLivingConstellation : LocalCreatureAI {
    enum : uint32_t { kArcaneBarrage=64599, kEventArcaneBarrage=45, kEventResume=17 };
    bool active=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reset();events.schedule(kEventArcaneBarrage,5000);active=false;setReactState(0);}
    uint32_t getData(uint32_t) override {return active?1u:0u;}
    void doAction(int32_t action) override {
        if(action==5) { // ACTION_ACTIVATE_STAR
            setReactState(2);setUnitFlag(kLocalUnitFlagNotSelectable,false);
            setUnitFlag(kLocalUnitFlagImmuneToPc,false);setUnitFlag(kLocalUnitFlagImmuneToNpc,false);
            active=true;
            if(auto* t=uld3::randomPlayer(*this,250.f)){attackStart(me(),t->guid);addThreat(t->guid,100);}
            setInCombatWithZone();
        } else if(action==6) { // ACTION_BIG_BANG
            events.setPhase(2);events.delayEvents(9500);events.schedule(kEventResume,9500);
        }
    }
    void updateAI(uint32_t diff) override {
        if(!(events.phaseMask()&2u)&&!updateVictim())return;
        events.update(diff);
        switch(events.execute()) {
            case kEventArcaneBarrage:
                if(const uint64_t t=selectTarget(Select::Random,0,0.f,true))if(auto* p=playerUnit(t))uld4::carriedDamage(*this,*p,kArcaneBarrage,64,4163,4837);
                events.repeat(5000);
                break;
            case kEventResume: events.setPhase(0);break;
            default: break;
        }
        doMeleeAttackIfReady();
    }
};

// port 34099 npc_algalon_worm_hole Northrend/Ulduar/Ulduar/boss_algalon_the_observer.cpp
/// 4.1564 npc_algalon_worm_hole (NullCreatureAI): its void zone visual, and every 30 s (the first after 6-8 s) an
/// Unleashed Dark Matter that attacks a random character within 100 yd of Algalon.
/// Deviations: Worm Hole Trigger 65251 (the phase of characters within 6 yd) is Algalon's port's 6 yd check; Summon
/// Unleashed Dark Matter 64450 and Summon Void Zone Visual 64470 are refused: the port summons both itself (the dark
/// matter despawns when it dies; the attack target is chosen around the worm hole).
struct PortAlgalonWormHole : LocalCreatureAI {
    enum : uint32_t { kVoidZoneVisual=64469 };
    uint32_t summonTimer=0;bool visual=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {sightAggro=false;setReactState(0);setCombatMovement(false);summonTimer=urand(22000,24000);}
    void moveInLineOfSight(uint64_t) override {}
    void updateAI(uint32_t diff) override {
        if(!visual){visual=true;if(auto* v=summon(uld4::kVoidZoneVisual,me().x,me().y,me().z,0.f,kLocalSummonManual,0))castSpellBy(*v,v->guid,kVoidZoneVisual,true);}
        summonTimer+=diff;
        if(summonTimer<30000)return;
        summonTimer=0;
        if(auto* m=summon(uld4::kUnleashedDarkMatter,me().x,me().y,me().z,me().orientation,kLocalSummonDead,0))
            if(auto* t=uld3::randomPlayer(*this,100.f))attackStart(*m,t->guid);
    }
};

// ---------------------------------------------------------------- 4.1564 Ulduar: Mimiron

struct uld4m { // a struct: these helpers are members of LocalGameplay::Impl
static constexpr uint32_t kBossMimiron=9;
static constexpr uint32_t kMimiron=33350,kLeviathanMk2=33432,kVx001=33651,kAcu=33670,kProximityMine=34362,kBombBot=33836,
                          kAssaultBot=34057,kJunkBot=33855;
static constexpr uint32_t kSelfRepair=64383,kBerserk=64238;
static LocalRealmNpc* find(LocalCreatureAI& ai,uint32_t entry) {
    for(auto* m:ai.creaturesWithEntry(entry))if(m&&!m->dead)return m;
    return nullptr;
}
/// Mimiron's SetData(0, value) from a vehicle (the end of a phase).
static void tellMimiron(LocalCreatureAI& ai,uint32_t value) {if(auto* m=find(ai,kMimiron))ai.setDataOn(*m,0,value);}
/// Creature::AI()->Talk on Mimiron (the vehicles' slay lines).
static void mimironTalk(LocalCreatureAI& ai,uint8_t group) {if(auto* m=find(ai,kMimiron))ai.talkOf(*m,group);}
};

// port 33350 boss_mimiron Northrend/Ulduar/Ulduar/boss_mimiron.cpp
/// 4.1564 boss_mimiron (BossAI). Engaged (his own pull or the Leviathan Mk II's): unselectable, his Mk II line, 6 s
/// later he "sits" and 2 s later the Mk II starts phase 1; berserk at 15 min (his line, Berserk 64238 on each of the
/// three machines every 30 s); IN_PROGRESS. Mk II down (5 s): his Mk II death line, 12 s later VX-001 is summoned at
/// the room's centre, 18 s + 4 s later his VX-001 line, 8.75 s later VX-001 starts phase 2. VX-001 down (2.5 s + 2.5 s):
/// the Aerial Command Unit is summoned, 2 s later his VX-001 death line, 7 s + 6 s later his ACU line, 4 s later the ACU
/// starts phase 3. ACU down (5 s): his ACU death line, the Mk II charges near the centre (5 s), back to the centre
/// (8.8 s) with VX-001 and 3 s later the ACU on it: his V-07-TR-0N line, 10 s later all three start phase 4 at half
/// health (Self Repair). In phase 4 each machine at its end casts Self Repair (15 s); when all three are repairing at
/// once the fight is won: they stop, go passive and vanish 7 s later, he jumps out 10 yd ahead with his sleep visual,
/// 6 s later he stands up friendly, 4 s later his V-07-TR-0N death line, DONE and the chest (194789) at the centre, 9 s
/// later his teleport. Evade (80 yd from home or no character within 150 yd): the Mk II resets, VX-001 and the ACU go.
/// Deviations:
///  * No seats: he never enters the Mk II, VX-001 or the ACU (EnterVehicle and his out-of-combat Enter Vehicle casts
///    63112/63313/63314/63316 - refused - are not carried); he stands at his spawn and is unselectable during the fight.
///    VX-001 riding the Mk II and the ACU riding VX-001 in phase 4 are near teleports onto the Mk II's position; the
///    Mk II's cannon (34071, its passenger) is not summoned - its Napalm Shell and Plasma Blast are cast by the Mk II.
///  * The elevator (194749, its knockback 65096 world trigger) is not moved; VX-001 appears at the centre.
///  * 4.1567 hard mode (the "Do Not Push This Button" 194739, ulduarMimironButtonUsed: SetData(0, 7) before the pull):
///    the computer's countdown (34143, its lines at 3 s and every minute, 0 at 8 min), his hard-mode line at 7 s and the Mk
///    II 4 s later, berserk at 8 min (the Mimiron DB Target 33576 summoned), Emergency Mode on each machine as its phase
///    starts, three Flames (Initial, 34363) near random characters every 30 s (local_boss_ports_uld5.inc), the hard chest
///    (194957) and the computer's terminated line at the end; GetData 1. Deviation: Summon Flames Initial 64563 is refused -
///    the port summons them 5 yd from the characters at the floor, without the line-of-sight fallback. The achievement data
///    (mines, bomb bots, rocket strike, firefighter) are not kept.
///  * The emotes, emote states and the jump arc are not shown.
struct PortMimiron : LocalBossAI {
    enum : uint32_t { kSleepVisual1=64393, kSleepVisual2=64394, kChest=194789, kChestHard=194957, kEmergencyMode=64582, kButton=194739 };
    enum : uint32_t { kEventSitLmk2=1, kEventSitLmk2Interval=2, kEventLmk2Retreat=7, kEventElevator1=8, kEventElevator2=9,
                      kEventSittingOnVx=10, kEventEnterVx=11, kEventEmoteVx=12, kEventVxStart=13, kEventElevator0=14,
                      kEventGetOutVx=21, kEventSayVxDead=22, kEventEnterAcu=23, kEventSayAcuActivate=24, kEventAcuStart=25,
                      kEventVxEmoteDeath=26, kEventSayAcuDead=31, kEventLmk2Closer=32, kEventVxEmoteJump=33, kEventRideMiddle=34,
                      kEventJoinTogether=342, kEventStartPhase4=36, kEventFinish=50, kEventStandUp=51, kEventSayVoltronDead=52,
                      kEventDisappear=53, kEventBerserk=54, kEventBerserk2=55, kEventDespawnMachines=56, kEventComputerMinutes=61,
                      kEventSayHardmode=62, kEventSpawnFlamesInitial=63 };
    enum : uint8_t { kSayMk2Activate=2, kSayMk2Death=4, kSayVxActivate=5, kSayVxDeath=7, kSayAerialActivate=8, kSayAerialDeath=10,
                     kSayV07Activate=11, kSayV07Death=13, kSayBerserk=14, kSayHardmodeOn=1 };
    bool started=false,evading=false,friendly=false,berserk=false,hardMode=false;uint8_t minutesTalk=4;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        started=false;berserk=false;sightAggro=false;hardMode=false;
        uld3::goState(*this,kButton,1); // OpenDoorAndButton: the button ready again
        setUnitFlag(kLocalUnitFlagNotSelectable,false);
        if(!me().instanceId||bossState(uld4m::kBossMimiron)!=kLocalBossDone)_reset();
    }
    void moveInLineOfSight(uint64_t) override {}
    uint32_t getData(uint32_t id) override {return id==2?(berserk?1u:0u):id==1?(hardMode?1u:0u):0u;}
    /// The computer (34143, summoned for 1 s above the room) speaks one of its lines.
    void computerSay(uint8_t group) {if(auto* c=summon(uld5m::kComputer,2746.7f,2569.44f,410.39f,0.f,kLocalSummonTimed,1000))talkOf(*c,group);}
    void emergencyMode(uint32_t entry_) {if(hardMode)if(auto* v=uld4m::find(*this,entry_))castSpellBy(*v,v->guid,kEmergencyMode,true);}
    void removeHardModeAdds() {
        for(auto* c:creaturesWithEntry(uld5m::kFlamesInitial))doActionOf(*c,1);
        for(const uint32_t e:{uld5m::kFlamesSpread,uld5m::kFireBot,uld5m::kFrostBomb,uld5m::kDbTarget})for(auto* c:creaturesWithEntry(e))despawnOrUnsummon(*c);
    }
    void start() {
        if(started||friendly)return;
        started=true;
        doZoneInCombat();
        removeAllAuras();
        setUnitFlag(kLocalUnitFlagNotSelectable,true);
        events.reset();
        if(!uld4m::find(*this,uld4m::kLeviathanMk2)){enterEvadeModeOf(me());return;}
        uld3::goState(*this,kButton,0); // CloseDoorAndButton
        if(!hardMode) {
            talk(kSayMk2Activate);
            events.schedule(kEventSitLmk2,6000);
            events.schedule(kEventBerserk,15*60*1000);
        } else {
            events.schedule(kEventSayHardmode,7000);
            events.schedule(kEventBerserk,is25ManRaid()?10*60*1000:8*60*1000); // 4.1707 Is25ManRaid() ? 10min : 8min
            computerSay(0); // TALK_COMPUTER_INITIATED
            minutesTalk=is25ManRaid()?2:4;  // 4.1707 Is25ManRaid() ? TALK_COMPUTER_TEN : TALK_COMPUTER_EIGHT
            events.schedule(kEventComputerMinutes,3000);
            for(uint32_t i=0;i<12u-minutesTalk-1u;++i)events.schedule(kEventComputerMinutes,(i+1)*60000);
            events.schedule(kEventComputerMinutes,(12u-minutesTalk)*60000);
        }
        if(me().instanceId&&bossState(uld4m::kBossMimiron)!=kLocalBossDone)setBossState(uld4m::kBossMimiron,kLocalBossInProgress);
    }
    void justEngagedWith(uint64_t) override {start();}
    void doAction(int32_t action) override {if(action==100)start();} // the Mk II's pull (the passenger's combat)
    void vehicleAction(uint32_t entry,uint32_t id,uint32_t value) {if(auto* v=uld4m::find(*this,entry))setDataOn(*v,id,value);}
    void enterEvadeMode() override {
        if(friendly||evading)return;
        evading=true;
        if(auto* c=uld4m::find(*this,uld4m::kLeviathanMk2))enterEvadeModeOf(*c);
        for(const uint32_t e:{uld4m::kVx001,uld4m::kAcu})for(auto* c:creaturesWithEntry(e))despawnOrUnsummon(*c);
        for(const uint32_t e:{uld4m::kProximityMine,uld4m::kBombBot,uld4m::kAssaultBot,uld4m::kJunkBot})for(auto* c:creaturesWithEntry(e))despawnOrUnsummon(*c);
        removeHardModeAdds();
        removeAllAuras();
        _enterEvadeMode();
        evading=false;
    }
    bool repairing(uint32_t entry) {const auto* v=uld4m::find(*this,entry);return v&&v->npcCastingSpellId==uld4m::kSelfRepair;}
    void setData(uint32_t,uint32_t value) override {
        switch(value) {
            case 1: events.schedule(kEventLmk2Retreat,5000);break;
            case 2: events.schedule(kEventVxEmoteDeath,2500);break;
            case 3: events.schedule(kEventSayAcuDead,5000);break;
            case 7: hardMode=true;break;
            case 4: case 5: case 6:
                if(!uld4m::find(*this,uld4m::kLeviathanMk2)||!uld4m::find(*this,uld4m::kVx001)||!uld4m::find(*this,uld4m::kAcu)){enterEvadeModeOf(me());return;}
                if(repairing(uld4m::kLeviathanMk2)&&repairing(uld4m::kVx001)&&repairing(uld4m::kAcu))events.schedule(kEventFinish,1);
                break;
            default: break;
        }
    }
    LocalRealmNpc* need(uint32_t entry) {auto* v=uld4m::find(*this,entry);if(!v)enterEvadeModeOf(me());return v;}
    void updateAI(uint32_t diff) override {
        if(!engaged()||!started)return;
        if(!friendly&&(distanceFromHome()>80.f||!uld3::randomPlayer(*this,150.f))){enterEvadeModeOf(me());return;}
        events.update(diff);
        switch(events.execute()) {
            case kEventBerserk:
                berserk=true;talk(kSayBerserk);
                if(hardMode)summon(uld5m::kDbTarget,2744.78f,2569.47f,364.32f,0.f,kLocalSummonTimed,120000);
                events.schedule(kEventBerserk2,1);
                break;
            case kEventComputerMinutes: computerSay(minutesTalk++);break;
            case kEventSayHardmode:
                talk(kSayHardmodeOn);
                events.schedule(kEventSpawnFlamesInitial,1);
                events.schedule(kEventSitLmk2,4000);
                break;
            case kEventSpawnFlamesInitial: {
                std::vector<LocalRealmPlayer*> pg;
                for(auto* p:uld4::instancePlayers(*this))if(distance2(me().x,me().y,0.f,p->x,p->y,0.f)<150.f*150.f)pg.push_back(p);
                for(int i=0;i<3&&!pg.empty();++i) {
                    const uint32_t index=urand(0,uint32_t(pg.size()-1));
                    const float angle=float(urand(0,6283))/1000.f;
                    summon(uld5m::kFlamesInitial,pg[index]->x+std::cos(angle)*5.f,pg[index]->y+std::sin(angle)*5.f,364.35f,0.f,kLocalSummonManual,0);
                    pg.erase(pg.begin()+long(index));
                }
                events.repeat(30000);
                break;
            }
            case kEventBerserk2:
                for(const uint32_t e:{uld4m::kVx001,uld4m::kLeviathanMk2,uld4m::kAcu})if(auto* v=uld4m::find(*this,e))castSpellBy(*v,v->guid,uld4m::kBerserk,true);
                events.repeat(30000);
                break;
            case kEventSitLmk2: if(need(uld4m::kLeviathanMk2))events.schedule(kEventSitLmk2Interval,2000);break;
            case kEventSitLmk2Interval: vehicleAction(uld4m::kLeviathanMk2,1,1);emergencyMode(uld4m::kLeviathanMk2);break;
            case kEventLmk2Retreat:
                if(auto* v=need(uld4m::kLeviathanMk2)){talk(kSayMk2Death);v->orientation=3.58f;events.schedule(kEventElevator0,6000);}
                break;
            case kEventElevator0: events.schedule(kEventElevator1,6000);break; // deviation: the elevator is not lowered
            case kEventElevator1:
                if(summon(uld4m::kVx001,2744.65f,2569.46f,364.40f,3.14f,kLocalSummonManual,0))events.schedule(kEventElevator2,18000);
                else enterEvadeModeOf(me());
                break;
            case kEventElevator2: if(need(uld4m::kVx001))events.schedule(kEventSittingOnVx,4000);break;
            case kEventSittingOnVx: talk(kSayVxActivate);events.schedule(kEventEnterVx,5000);break;
            case kEventEnterVx: if(need(uld4m::kVx001))events.schedule(kEventEmoteVx,2000);break;
            case kEventEmoteVx: if(need(uld4m::kVx001))events.schedule(kEventVxStart,1750);break;
            case kEventVxStart: vehicleAction(uld4m::kVx001,1,2);emergencyMode(uld4m::kVx001);setInCombatWithZone();break;
            case kEventVxEmoteDeath: if(need(uld4m::kVx001))events.schedule(kEventGetOutVx,2500);break;
            case kEventGetOutVx:
                // deviation: ACUSummonPos at the floor (z 364.40, not 380) - the ACU does not hover
                if(uld4m::find(*this,uld4m::kVx001)&&summon(uld4m::kAcu,2744.650f,2569.460f,364.40f,3.141593f,kLocalSummonManual,0))events.schedule(kEventSayVxDead,2000);
                else enterEvadeModeOf(me());
                break;
            case kEventSayVxDead: talk(kSayVxDeath);events.schedule(kEventEnterAcu,7000);break;
            case kEventEnterAcu: if(need(uld4m::kAcu))events.schedule(kEventSayAcuActivate,6000);break;
            case kEventSayAcuActivate: talk(kSayAerialActivate);events.schedule(kEventAcuStart,4000);break;
            case kEventAcuStart: vehicleAction(uld4m::kAcu,1,3);emergencyMode(uld4m::kAcu);setInCombatWithZone();break;
            case kEventSayAcuDead: talk(kSayAerialDeath);events.schedule(kEventLmk2Closer,5000);break;
            case kEventLmk2Closer:
                if(auto* v=need(uld4m::kLeviathanMk2)){g.npcMovePoint(*v,0,2755.77f,2574.95f,364.31f);events.schedule(kEventVxEmoteJump,4000);}
                break;
            case kEventVxEmoteJump: if(need(uld4m::kVx001)&&need(uld4m::kLeviathanMk2))events.schedule(kEventRideMiddle,4800);break;
            case kEventRideMiddle: {
                auto* l=uld4m::find(*this,uld4m::kLeviathanMk2);auto* vx=uld4m::find(*this,uld4m::kVx001);
                if(!l||!vx){enterEvadeModeOf(me());return;}
                g.npcMovePoint(*l,0,2744.65f,2569.46f,364.31f);
                vx->x=2744.65f;vx->y=2569.46f;vx->z=364.31f; // deviation: VX001->EnterVehicle(LMK2, 3)
                events.schedule(kEventJoinTogether,3000);
                break;
            }
            case kEventJoinTogether: {
                auto* acu=uld4m::find(*this,uld4m::kAcu);auto* vx=uld4m::find(*this,uld4m::kVx001);
                if(!acu||!vx){enterEvadeModeOf(me());return;}
                acu->x=vx->x;acu->y=vx->y;acu->z=vx->z; // deviation: ACU->EnterVehicle(VX001, 3)
                talk(kSayV07Activate);
                events.schedule(kEventStartPhase4,10000);
                break;
            }
            case kEventStartPhase4: {
                auto* l=uld4m::find(*this,uld4m::kLeviathanMk2);auto* vx=uld4m::find(*this,uld4m::kVx001);auto* acu=uld4m::find(*this,uld4m::kAcu);
                if(!l||!vx||!acu){enterEvadeModeOf(me());return;}
                for(auto* v:{l,vx,acu}){setDataOn(*v,1,4);castSpellBy(*v,v->guid,uld4m::kSelfRepair,true);if(hardMode)castSpellBy(*v,v->guid,kEmergencyMode,true);}
                setInCombatWithZone();
                break;
            }
            case kEventFinish: {
                auto* l=uld4m::find(*this,uld4m::kLeviathanMk2);auto* vx=uld4m::find(*this,uld4m::kVx001);auto* acu=uld4m::find(*this,uld4m::kAcu);
                if(!l||!vx||!acu)return;
                for(auto* v:{l,vx,acu}) {
                    g.npcStopMoving(*v);
                    auto* saved=self;self=v;interruptNonMeleeSpells();resetAllThreat();setReactState(0);self=saved;
                    setDataOn(*v,1,0);
                }
                for(const uint32_t e:{uld4m::kProximityMine,uld4m::kBombBot,uld4m::kAssaultBot,uld4m::kJunkBot})for(auto* c:creaturesWithEntry(e))despawnOrUnsummon(*c);
                removeHardModeAdds();
                if(hardMode)computerSay(1); // TALK_COMPUTER_TERMINATED
                setUnitFlag(kLocalUnitFlagNotSelectable,false);
                const float a=vx->orientation;
                nearTeleportTo(me().x+std::cos(a)*10.f,me().y+std::sin(a)*10.f,364.32f,me().orientation); // deviation: MoveJump
                doCastSelf(kSleepVisual1,true);
                doUpdateAchievementCriteria(0,uld4m::kLeviathanMk2); // 4.1899 DoUpdateAchievementCriteria(KILL_CREATURE, NPC_LEVIATHAN_MKII)
                friendly=true;
                events.reset();
                events.schedule(kEventStandUp,6000);
                events.schedule(kEventDespawnMachines,7000); // DespawnOrUnsummon(7s) of the three
                break;
            }
            case kEventStandUp:
                removeAurasDueToSpell(kSleepVisual1);doCastSelf(kSleepVisual2,true);
                setFaction(35);setReactState(0);resetAllThreat();
                events.schedule(kEventSayVoltronDead,4000);
                break;
            case kEventSayVoltronDead:
                talk(kSayV07Death);
                setBossState(uld4m::kBossMimiron,kLocalBossDone);
                // Map::SummonGameObject - no owner: an owned chest left with his despawn 9 s later (the runtime's owner rule), so its loot
                // (Mimiron's Core 13611's item in the hard mode one) was never reachable
                g.summonObject(me(),hardMode?raidMode(uint32_t(kChestHard),194958u):raidMode(uint32_t(kChest),194956u),2744.65f,2569.46f,364.397f,0.f,0,false,0,0,players()); // 4.1707 RAID_MODE(10, 25) chests
                events.schedule(kEventDisappear,9000);
                break;
            case kEventDespawnMachines:
                for(const uint32_t e:{uld4m::kLeviathanMk2,uld4m::kVx001,uld4m::kAcu})for(auto* c:creaturesWithEntry(e))despawnOrUnsummon(*c);
                break;
            case kEventDisappear: doCastSelf(uld3::kTeleport);despawnSummons();despawnOrUnsummon(me());break; // SPELL_TELEPORT 62940
            default: break;
        }
    }
};

// port 33432 npc_ulduar_leviathan_mkii Northrend/Ulduar/Ulduar/boss_mimiron.cpp
/// 4.1564 npc_ulduar_leviathan_mkii (ScriptedAI): unselectable until phase 1. Phase 1: selectable, a character within
/// 75 yd attacked, in combat with the zone; Napalm Shell at 3 s (14 s) at a random character farther than 15 yd (else a
/// random target within 100 yd), Plasma Blast at 10 s (22 s) at its victim with its emote, Shock Blast at 20 s (30 s,
/// ten Proximity Mines 8 s after), ten Proximity Mines at 6 s. Below 15000 health it takes no more damage: in phase 1 it
/// becomes unselectable and passive, charges to its retreat point and tells Mimiron; in phase 4 it becomes
/// unattackable and casts Self Repair (15 s; half its health back, attackable again). Phase 4: Shock Blast at 20 s and
/// mines at 6 s. Its pull pulls Mimiron; its kills give his Mk II / V-07-TR-0N slay lines; its evade evades him.
/// 4.1567 hard mode: Flame Suppressant (50000 yd) at 60 s in phase 1 - deviation: 64570 is refused, every flame goes out.
/// Deviations: the cannon passenger (34071) is not summoned - its Napalm Shell 63666 and Plasma Blast 62997 are the
/// Mk II's own casts; Proximity Mines 65347 (a missile summoning 34362 within 15 yd) is refused: the port summons the
/// ten mines at random points within 15 yd; the phase-4 arms emote state is not shown.
struct PortLeviathanMk2 : LocalCreatureAI {
    enum : uint32_t { kNapalmShell=63666, kPlasmaBlast=62997, kShockBlast=63631 };
    enum : uint32_t { kEventNapalm=3, kEventPlasma=4, kEventShock=5, kEventMines=6, kEventFlameSuppression=65 };
    uint8_t phase=0;bool repairing=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        phase=0;repairing=false;sightAggro=false;
        for(auto* m:creaturesWithEntry(uld4m::kProximityMine))despawnOrUnsummon(*m);
        setUnitFlag(kLocalUnitFlagNotSelectable,true);setUnitFlag(kLocalUnitFlagNonAttackable,false);setReactState(2);
        events.reset();
    }
    void moveInLineOfSight(uint64_t) override {}
    void justEngagedWith(uint64_t) override {if(auto* m=uld4m::find(*this,uld4m::kMimiron))doActionOf(*m,100);}
    void killedUnit(uint64_t who) override {if(playerUnit(who))uld4m::mimironTalk(*this,phase==1?3:12);}
    void enterEvadeMode() override {
        reset();
        if(auto* m=uld4m::find(*this,uld4m::kMimiron))enterEvadeModeOf(*m);
    }
    void setData(uint32_t id,uint32_t value) override {
        if(id!=1)return;
        if(value==0){phase=0;events.reset();return;}
        if(value==1||value==4) {
            phase=uint8_t(value);
            if(value==4){setReactState(2);resetAllThreat();}
            setUnitFlag(kLocalUnitFlagNotSelectable,false);
            if(auto* t=uld3::randomPlayer(*this,75.f))attackStart(me(),t->guid);
            doZoneInCombat();
            events.reset();
            if(value==1) {
                events.schedule(kEventNapalm,3000);events.schedule(kEventPlasma,10000);
                events.schedule(kEventShock,20000);events.schedule(kEventMines,6000);
                if(uld5m::hardMode(*this))events.schedule(kEventFlameSuppression,60000);
            } else {events.schedule(kEventShock,20000);events.schedule(kEventMines,6000);}
        }
    }
    void damageTaken(uint64_t,uint32_t& damage) override {
        if(damage<me().health&&me().health>=15000)return;
        damage=0;
        if(me().npcReactState==0)return;
        setReactState(0);
        if(phase==1) {
            setUnitFlag(kLocalUnitFlagNotSelectable,true);
            stopMoving();resetAllThreat();
            setData(1,0);
            interruptNonMeleeSpells();removeAllAuras();
            movePoint(0,2795.076f,2598.616f,364.32f); // deviation: MoveCharge
            uld4m::tellMimiron(*this,1);
        } else if(phase==4) {
            setUnitFlag(kLocalUnitFlagNonAttackable,true);
            interruptNonMeleeSpells();removeAllAuras();
            doCastSelf(uld4m::kSelfRepair);repairing=true;
            if(auto* m=uld4m::find(*this,uld4m::kMimiron))if(auto* ai=g.bindAI(*m,players());ai&&ai->getData(2))doCastSelf(uld4m::kBerserk,true);
            uld4m::tellMimiron(*this,4);
        }
    }
    void updateAI(uint32_t diff) override {
        if(repairing&&!casting()&&me().npcCastingSpellId!=uld4m::kSelfRepair){repairing=false;setUnitFlag(kLocalUnitFlagNonAttackable,false);setReactState(2);}
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        doMeleeAttackIfReady();
        switch(events.execute()) {
            case kEventNapalm: {
                std::vector<LocalRealmPlayer*> far;
                for(auto* p:uld4::instancePlayers(*this))if(distance2(me().x,me().y,0.f,p->x,p->y,0.f)>15.f*15.f)far.push_back(p);
                uint64_t t=far.empty()?selectTarget(Select::Random,0,100.f,true):far[urand(0,uint32_t(far.size()-1))]->guid;
                if(t)castSpell(t,kNapalmShell);
                events.repeat(14000);
                break;
            }
            case kEventPlasma: if(victim()){talk(0);castSpell(victim(),kPlasmaBlast);}events.repeat(22000);break;
            case kEventFlameSuppression: uld5m::extinguishAll(*this);break;
            case kEventShock: doCastVictim(kShockBlast);events.repeat(30000);events.schedule(kEventMines,8000);break;
            case kEventMines:
                for(int i=0;i<10;++i) {
                    const float a=float(urand(0,628))/100.f,d=float(urand(3,15));
                    summon(uld4m::kProximityMine,me().x+std::cos(a)*d,me().y+std::sin(a)*d,me().z,0.f,kLocalSummonManual,0);
                }
                break;
            default: break;
        }
    }
};

// port 34362 npc_ulduar_proximity_mine Northrend/Ulduar/Ulduar/boss_mimiron.cpp
/// 4.1564 npc_ulduar_proximity_mine (ScriptedAI): never attacks; every 0.5 s (from 2.5 s) a character within 1.9 yd sets
/// it off, and it goes off by itself after 35 s: Explosion, gone 2 s later.
/// Deviations: Explosion 66351 (spell_ulduar_mimiron_mine_explosion: Mimiron's achievement data) is refused: the port
/// deals its 9000 nature to every character within 3 yd; no stealth aura.
struct PortProximityMine : LocalCreatureAI {
    enum : uint32_t { kExplosion=66351 };
    bool exploded=false;uint32_t timer=2500,timer2=35000,despawnMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {sightAggro=false;setReactState(0);setCombatMovement(false);}
    void moveInLineOfSight(uint64_t) override {}
    void explode() {
        exploded=true;despawnMs=2000;
        for(auto* p:uld4::instancePlayers(*this))if(distance2(me().x,me().y,me().z,p->x,p->y,p->z)<=3.f*3.f)uld4::carriedDamage(*this,*p,kExplosion,8,9000,9000);
    }
    void updateAI(uint32_t diff) override {
        if(exploded){if(despawnMs>diff)despawnMs-=diff;else despawnOrUnsummon(me());return;}
        if(timer2<=diff){explode();return;}
        timer2-=diff;
        if(timer>diff){timer-=diff;return;}
        timer=500;
        if(uld3::randomPlayer(*this,1.9f))explode();
    }
};

// port 33651 npc_ulduar_vx001 Northrend/Ulduar/Ulduar/boss_mimiron.cpp
/// 4.1564 npc_ulduar_vx001 (ScriptedAI): no melee, no chase. Phase 2: Heat Wave at 10 s (10 s), Rocket Strike at 16 s
/// (20 s), Rapid Burst at once (3.2 s) at a character within 80 yd it turns to, Spinning Up at 30 s (60 s: 4 s windup,
/// 10 s Laser Barrage; the next Rapid Burst 14.5 s later). Phase 4: Rocket Strike (both rockets) at 16 s, Hand Pulse at
/// once (1.75 s, right and left by turns) at a character within 80 yd, Spinning Up at 30 s. Below 15000 health: in phase
/// 2 unselectable and passive, Mimiron told; in phase 4 unattackable and Self Repair. Its kills give his VX-001 /
/// V-07-TR-0N slay lines.
/// Deviations:
///  * Rapid Burst 63382 (spell_mimiron_rapid_burst_aura) is refused: the port casts its two damage spells 63387/64019
///    by turns every 0.5 s for 3 s at the target.
///  * Rocket Strike 64402/65034 (the mounted rocket passengers 34050, Rocket Strike Target 63681, the strike trigger
///    34047 with its 5 s fuse aura 64064 and Rocket Strike 63041) is not run through the rockets: the port picks a
///    random character (preferring one farther than 15 yd), and 5 s later every character within 3 yd of that point
///    takes Rocket Strike's 5000000 nature; no rocket or marker is shown.
///  * Spinning Up 63414 and P3Wx2 Laser Barrage 63274 (spell_mimiron_p3wx2_laser_barrage_aura, the DB Target it tracks)
///    are refused: 4 s still, then for 10 s its facing sweeps 10.5 degrees a second from where it faced, and every 0.25 s
///    it casts the barrage's cone damage 63293 ahead.
///  * The rocket reinstall and the emote states are not shown.
///  * 4.1567 hard mode: Frost Bomb at 1 s (45 s) in phases 2 and 4, Flame Suppressant (10 yd, 65192) at 7 s (10 s) in phase 2.
///    Frost Bomb 64623 and the flames' Summon Frost Bomb 64627 are refused: 2 s after the event a Frost Bomb (34149, its own
///    SmartAI) appears on a random flame; 10 s later its Frost Bomb Explosion 64626 is cast and the flames within 30 yd go
///    out. The suppressant's flames within 10 yd go out (the flames' SpellHit).
struct PortVx001 : LocalCreatureAI {
    enum : uint32_t { kHeatWave=64533, kRapidBurst1=63387, kRapidBurst2=64019, kHandPulseR=64352, kHandPulseL=64348,
                      kLaserBarrage=63293, kRocketStrike=63041 };
    enum : uint32_t { kEventHeatWave=15, kEventRocketStrike=16, kEventRapidBurst=18, kEventSpinningUp=20, kEventHandPulse=37,
                      kEventFlameSuppression10=66, kEventFrostBomb=67 };
    enum : uint32_t { kFlameSuppressant10=65192, kFrostBombExplosion=64626 };
    struct Bomb { uint64_t guid; float x,y,z; uint32_t ms; bool placed; };
    std::vector<Bomb> bombs;
    uint8_t phase=0;bool fighting=false,leftArm=false,repairing=false;
    uint64_t burstTarget=0;uint32_t burstMs=0,burstTick=0;uint8_t burstN=0;
    uint32_t spinMs=0,barrageMs=0,barrageTick=0;
    struct Strike { float x,y,z; uint32_t ms; };
    std::vector<Strike> strikes;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {sightAggro=false;phase=0;fighting=false;leftArm=false;events.reset();strikes.clear();spinMs=barrageMs=burstMs=0;setCombatMovement(false);}
    void moveInLineOfSight(uint64_t) override {}
    void killedUnit(uint64_t who) override {if(playerUnit(who))uld4m::mimironTalk(*this,phase==2?6:12);}
    void enterEvadeMode() override {reset();if(auto* m=uld4m::find(*this,uld4m::kMimiron))enterEvadeModeOf(*m);}
    void setData(uint32_t id,uint32_t value) override {
        if(id!=1)return;
        if(value==0){phase=0;fighting=false;events.reset();spinMs=barrageMs=burstMs=0;return;}
        if(value!=2&&value!=4)return;
        phase=uint8_t(value);fighting=true;
        setUnitFlag(kLocalUnitFlagNotSelectable,false);
        events.reset();
        if(value==2) {
            events.schedule(kEventHeatWave,10000);events.schedule(kEventRocketStrike,16000);
            events.schedule(kEventRapidBurst,1);events.schedule(kEventSpinningUp,30000);
            if(uld5m::hardMode(*this)){events.schedule(kEventFlameSuppression10,7000);events.schedule(kEventFrostBomb,1000);}
        } else {
            events.schedule(kEventRocketStrike,16000);events.schedule(kEventHandPulse,1);events.schedule(kEventSpinningUp,30000);
            if(uld5m::hardMode(*this))events.schedule(kEventFrostBomb,1000);
        }
    }
    void damageTaken(uint64_t,uint32_t& damage) override {
        if(damage<me().health&&me().health>=15000)return;
        damage=0;
        if(me().npcReactState==0&&phase!=4)return;
        if(phase==2) {
            setReactState(0);setUnitFlag(kLocalUnitFlagNotSelectable,true);
            setData(1,0);interruptNonMeleeSpells();removeAllAuras();
            uld4m::tellMimiron(*this,2);
        } else if(phase==4&&!repairing) {
            setUnitFlag(kLocalUnitFlagNonAttackable,true);interruptNonMeleeSpells();removeAllAuras();
            spinMs=barrageMs=burstMs=0;
            doCastSelf(uld4m::kSelfRepair);repairing=true;
            uld4m::tellMimiron(*this,5);
        }
    }
    void rocketStrike(uint32_t count) {
        for(uint32_t i=0;i<count;++i) {
            std::vector<LocalRealmPlayer*> all=uld4::instancePlayers(*this),far;
            for(auto* p:all)if(distance2(me().x,me().y,me().z,p->x,p->y,p->z)>15.f*15.f)far.push_back(p);
            auto& pool=far.empty()?all:far;
            if(pool.empty())return;
            auto* p=pool[urand(0,uint32_t(pool.size()-1))];
            strikes.push_back({p->x,p->y,p->z,5000});
        }
    }
    uint64_t playerWithin80() {auto* p=uld3::randomPlayer(*this,80.f);return p?p->guid:0;}
    void updateAI(uint32_t diff) override {
        if(repairing&&me().npcCastingSpellId!=uld4m::kSelfRepair){repairing=false;setUnitFlag(kLocalUnitFlagNonAttackable,false);setReactState(2);}
        for(auto it=strikes.begin();it!=strikes.end();) {
            if(it->ms>diff){it->ms-=diff;++it;continue;}
            for(auto* p:uld4::instancePlayers(*this))if(distance2(it->x,it->y,it->z,p->x,p->y,p->z)<=3.f*3.f)uld4::carriedDamage(*this,*p,kRocketStrike,8,5000000,5000000);
            it=strikes.erase(it);
        }
        for(auto it=bombs.begin();it!=bombs.end();) {
            if(it->ms>diff){it->ms-=diff;++it;continue;}
            if(!it->placed) {
                it->placed=true;it->ms=10000;
                if(auto* b=summon(uld5m::kFrostBomb,it->x,it->y,it->z,0.f,kLocalSummonTimed,15000))it->guid=b->guid;
                ++it;continue;
            }
            if(auto* b=creatureUnit(it->guid))castSpellBy(*b,b->guid,kFrostBombExplosion,true);
            uld5m::extinguish(*this,it->x,it->y,30.f);
            it=bombs.erase(it);
        }
        if(!fighting)return;
        events.update(diff);
        if(burstMs) {
            burstMs=burstMs>diff?burstMs-diff:0;
            if(burstTick>diff)burstTick-=diff;
            else {burstTick=500;if(burstTarget){setFacing(angleTo(burstTarget));castSpell(burstTarget,(burstN++&1)?kRapidBurst2:kRapidBurst1,true);}}
        }
        if(spinMs){if(spinMs>diff){spinMs-=diff;return;}spinMs=0;barrageMs=10000;barrageTick=0;}
        if(barrageMs) {
            barrageMs=barrageMs>diff?barrageMs-diff:0;
            me().orientation+=0.18326f*float(diff)/1000.f; // 10.5 degrees a second
            if(barrageTick>diff)barrageTick-=diff;else{barrageTick=250;castSpell(0,kLaserBarrage,true);}
            if(barrageMs)return;
            holdChase(false);
        }
        if(casting())return;
        switch(events.execute()) {
            case kEventHeatWave: doCastSelf(kHeatWave,true);events.repeat(10000);break;
            case kEventFlameSuppression10: doCastSelf(kFlameSuppressant10,true);uld5m::extinguish(*this,me().x,me().y,10.f);events.repeat(10000);break;
            case kEventFrostBomb: {
                std::vector<LocalRealmNpc*> flames;
                for(auto* f:creaturesWithEntry(uld5m::kFlamesSpread))if(!f->dead)flames.push_back(f);
                if(!flames.empty()){auto* f=flames[urand(0,uint32_t(flames.size()-1))];bombs.push_back({0,f->x,f->y,f->z,2000,false});}
                events.repeat(45000);
                break;
            }
            case kEventRocketStrike: rocketStrike(phase==2?1:2);events.repeat(20000);break;
            case kEventRapidBurst:
                if(const uint64_t t=playerWithin80()){burstTarget=t;burstMs=3000;burstTick=0;burstN=0;setFacing(angleTo(t));}
                events.repeat(3200);
                break;
            case kEventHandPulse:
                if(const uint64_t t=playerWithin80()){setFacing(angleTo(t));castSpell(t,leftArm?kHandPulseL:kHandPulseR);leftArm=!leftArm;}
                events.repeat(1750);
                break;
            case kEventSpinningUp:
                events.repeat(60000);
                spinMs=4000;holdChase(true);burstMs=0;
                events.reschedule(phase==2?kEventRapidBurst:kEventHandPulse,14500);
                break;
            default: break;
        }
    }
};

// port 33670 npc_ulduar_aerial_command_unit Northrend/Ulduar/Ulduar/boss_mimiron.cpp
/// 4.1564 npc_ulduar_aerial_command_unit (ScriptedAI). Phase 3: selectable and attackable, in combat with the zone; a
/// Bomb Bot at 15 s (15 s), an Assault Bot at 1 s (30 s, on a yellow pad 8 s later) and a Junk Bot at 10 s (10 s, on a
/// green pad 8 s later); Plasma Ball (63689) at its victim whenever its swing is ready instead of melee. Phase 4: a
/// character within 75 yd attacked, Plasma Ball 65647. Below 15000 health: in phase 3 unselectable, passive, to the
/// centre, Mimiron told; in phase 4 unattackable and Self Repair. Its kills give his ACU / V-07-TR-0N slay lines.
/// Deviations:
///  * It does not fly or hover (the ACU summon point is at the floor), so melee reaches it at all times; Magnetic Core
///    (34068 from the Assault Bots, its aura 64436 grounding the ACU) is not needed and its use is not carried.
///  * Summon Bomb Bot 63811 is refused: the port summons the Bomb Bot (33836, its own SmartAI) where it stands. The bot
///    summon triggers (33856, npc_ulduar_bot_summon_trigger, with their beams) are not summoned: the port summons the
///    Assault Bot and the Junk Bot itself at the chosen pad 8 s later (corpse despawn 25 s, in combat with the zone).
///  * Plasma Ball is cast every 3 s (the swing timer is not read; AttackStartCaster's 30 yd distance is not kept).
///  * 4.1567 hard mode: in phase 3, at once and every 45 s, an Emergency Fire Bot (34147) at each of the three fire-bot pads
///    (194740 / 194743 / 194748), 8 s after the pad is chosen (the summon triggers are not summoned, as for the other bots).
struct PortAcu : LocalCreatureAI {
    enum : uint32_t { kPlasmaBall1=63689, kPlasmaBall2=65647 };
    enum : uint32_t { kEventBombBot=28, kEventAssaultBot=40, kEventJunkBot=41, kEventFireBots=68 };
    uint8_t phase=0;bool defeated=false,repairing=false;uint32_t ballMs=0;
    struct Pending { uint32_t entry; float x,y,z; uint32_t ms; };
    std::vector<Pending> pending;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {sightAggro=false;phase=0;defeated=false;events.reset();pending.clear();setCombatMovement(false);}
    void moveInLineOfSight(uint64_t) override {}
    void killedUnit(uint64_t who) override {if(playerUnit(who))uld4m::mimironTalk(*this,phase==3?9:12);}
    void enterEvadeMode() override {reset();if(auto* m=uld4m::find(*this,uld4m::kMimiron))enterEvadeModeOf(*m);}
    void setData(uint32_t id,uint32_t value) override {
        if(id!=1)return;
        if(value==0){phase=0;events.reset();return;}
        if(value==3) {
            phase=3;
            setUnitFlag(kLocalUnitFlagNotSelectable,false);setUnitFlag(kLocalUnitFlagImmuneToPc,false);
            doZoneInCombat();
            events.reset();
            events.schedule(kEventBombBot,15000);events.schedule(kEventAssaultBot,1000);events.schedule(kEventJunkBot,10000);
            if(uld5m::hardMode(*this))events.schedule(kEventFireBots,1);
        } else if(value==4) {
            setReactState(2);resetAllThreat();phase=4;
            setUnitFlag(kLocalUnitFlagNotSelectable,false);
            if(auto* t=uld3::randomPlayer(*this,75.f))attackStart(me(),t->guid);
            doZoneInCombat();
            events.reset();ballMs=0;
        }
    }
    void damageTaken(uint64_t,uint32_t& damage) override {
        if(damage<me().health&&me().health>=15000)return;
        damage=0;
        if(defeated)return;
        defeated=true;
        setReactState(0);
        if(phase==3) {
            setUnitFlag(kLocalUnitFlagNotSelectable,true);
            stopMoving();resetAllThreat();setData(1,0);interruptNonMeleeSpells();removeAllAuras();
            movePoint(0,2744.65f,2569.46f,364.40f);
            uld4m::tellMimiron(*this,3);
        } else if(phase==4) {
            setUnitFlag(kLocalUnitFlagNonAttackable,true);interruptNonMeleeSpells();removeAllAuras();
            doCastSelf(uld4m::kSelfRepair);repairing=true;
            uld4m::tellMimiron(*this,6);
        }
    }
    void pad(uint32_t entry,std::initializer_list<uint32_t> pads) {
        const uint32_t pick=*(pads.begin()+urand(0,uint32_t(pads.size()-1)));
        if(const auto* o=findNearestGameObject(pick,200.f))pending.push_back({entry,o->x,o->y,o->z,8000});
    }
    void updateAI(uint32_t diff) override {
        if(repairing&&me().npcCastingSpellId!=uld4m::kSelfRepair){repairing=false;defeated=false;setUnitFlag(kLocalUnitFlagNonAttackable,false);setReactState(2);}
        for(auto it=pending.begin();it!=pending.end();) {
            if(it->ms>diff){it->ms-=diff;++it;continue;}
            if(auto* b=summon(it->entry,it->x,it->y,it->z,0.f,kLocalSummonCorpseTimed,25000))doZoneInCombat(b);
            it=pending.erase(it);
        }
        if(g.npcUnitFlags(me())&kLocalUnitFlagNotSelectable)return;
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case kEventBombBot: summon(uld4m::kBombBot,me().x,me().y,364.34f,0.f,kLocalSummonCorpseTimed,25000);events.repeat(15000);break;
            case kEventAssaultBot: pad(uld4m::kAssaultBot,{194742,194746,194745});events.repeat(30000);break;
            case kEventJunkBot: pad(uld4m::kJunkBot,{194741,194744,194747});events.repeat(10000);break;
            case kEventFireBots:
                for(const uint32_t id:{194740u,194743u,194748u})if(const auto* o=findNearestGameObject(id,200.f))pending.push_back({uld5m::kFireBot,o->x,o->y,o->z,8000});
                events.repeat(45000);
                break;
            default: break;
        }
        if(ballMs>diff){ballMs-=diff;return;}
        ballMs=3000;
        if(victim())castSpell(victim(),phase==3?kPlasmaBall1:kPlasmaBall2);
    }
};
