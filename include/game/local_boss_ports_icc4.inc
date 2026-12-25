// Icecrown Citadel: Valithria Dreamwalker (boss_valithria_dreamwalker.cpp) - Valithria, the green dragon combat
// trigger, the Lich King's summoning controller and the five adds. The win is the players healing her to full: a character's
// heal on a friendly creature reaches her AI's HealReceived (LocalCreatureAI::healReceived, direct heals and periodic heals,
// in the runtime).
// Spells the generator refuses are carried by the ports, as in parts 1-3: the damage is the spell's Spell.dbc base points
// (10-player normal values; SpellDifficulty's larger modes are not looked up) at the targets its implicit targets would pick.
// Deviations kept for the whole encounter:
//  * 4.1899 the dream realm: Valithria's Dream Portals (heroic Nightmare Portals) and the Dream / Nightmare Clouds are carried
//    by the ports. Using a portal (its spell click: Dream State 70766) is standing within 3 yd of it; the dream is phase 0x10
//    for 20 s, in which Valithria stays visible (her phase 0x11). A cloud is touched within 5 yd on the ground plane (Dream
//    State's flight is not carried, the clouds float some 20 yd up). Emerald Vigor / Twisted Nightmares' +10 % healing done
//    and 200 mana every 3 s per stack (40 s) are carried by Valithria's HealReceived and her mana tick.
//  * Suppression 70588 (spell_valithria_suppression_aura: -10 % healing taken per suppresser's aura) is carried by Valithria's
//    HealReceived: 10 % less per living Suppresser within 8 yd of her that has cast it once; it goes with that suppresser.
//  * The summon timers (70912-70916, their world-trigger force casts) are the controller's own timers at the same periods,
//    each summon at a random world trigger (22515) within 250 yd of the controller; Recently Spawned is not kept.
//  * 4.1899 the Risen Archmages' Mana Void and Column of Frost and the Gluttonous Abomination's Rot Worms are carried (see
//    those ports); Corruption (a visual channel) is not.
//  * 4.1899 the summon timers shorten after each summon (spell_dreamwalker_decay_periodic_timer_aura: 1 s, the Blazing
//    Skeleton's 5 s, down to 5 s; the Blistering Zombie's timer has no such script).
//  * Sindragosa's and the Lich King's requirements still leave Valithria out (part 3's header).

struct icc4 { // a struct: these helpers are members of LocalGameplay::Impl
static constexpr uint32_t kValithria=36789,kTrigger=38752,kLichKing=38153,kArchmage=37868,kSkeleton=36791,kSuppresser=37863,
                          kZombie=37934,kAbomination=37886,kWorldTrigger=22515,kRotWorm=37907,kManaVoid=38068,kColumnOfFrost=37918,
                          kDreamPortalPre=38186,kNightmarePortalPre=38429,kDreamPortal=37945,kNightmarePortal=38430,
                          kDreamCloud=37985,kNightmareCloud=38421;
static constexpr uint32_t kDreamPhase=0x10;
static bool dreaming(const LocalRealmPlayer& p){return (p.phaseMask&kDreamPhase)!=0;}
static constexpr uint32_t kBossValithria=10;
static LocalRealmNpc* find(LocalCreatureAI& ai,uint32_t entry){return ai.findNearestCreature(entry,250.f);}
/// The encounter's adds a reset removes (ValithriaDespawner).
static bool encounterAdd(uint32_t entry){return entry==kSkeleton||entry==kSuppresser||entry==kZombie||entry==kAbomination||entry==kRotWorm||
    entry==kManaVoid||entry==kColumnOfFrost||entry==kDreamPortalPre||entry==kNightmarePortalPre||entry==kDreamPortal||entry==kNightmarePortal;}
};

// port 36789 boss_valithria_dreamwalker Northrend/IcecrownCitadel/boss_valithria_dreamwalker.cpp
/// 4.1898 Valithria Dreamwalker (ScriptedAI, passive, never attacks). Reset: half health. ACTION_ENTER_COMBAT (from the
/// trigger): her intro line at 15 s, the berserk line at 7 min (heroic). HealReceived: the first heal while the encounter is
/// not started puts the nearest Risen Archmage in combat (the chain that starts it); above 75 % her line once; a heal that
/// fills her is the win - her success line, Achievement Check 72706 (the encounter's spell credit and its BE_SPELL_TARGET),
/// Dreamwalker's Rage cast, the Lich King controller reset, and Dream Slip 3.5 s later: the trigger dies, the encounter is
/// DONE, the Lich King spawns the Cache of the Dreamwalker of the mode (Spawn Chest 71207's SpellDifficulty rows) and she
/// leaves 4 s later. DamageTaken: below 25 % her line once; a lethal blow is turned away, her death line and the trigger's
/// ACTION_DEATH (the encounter resets).
/// 4.1899 the Dream Portals every 45-48 s (RAID_MODE 3 / 8, her line in normal), the dream and the vigor (see the head);
/// an unused portal counts as missed (GetData(MISSED_PORTALS): Portal Jockey).
/// Deviations: see the section's head (Suppression, the dream realm); Dreamwalker's Rage 71189 and Dream Slip 71196 are not
/// cast (their effects are this script's), the reputation award 73843 is not given.
struct PortValithria : LocalCreatureAI {
    enum : uint32_t { evIntroTalk=1, evBerserk=2, evDreamPortal=3, evDreamSlip=4, evLeave=5, kAchievementCheck=72706, kMissedPortals=2 };
    enum : uint8_t { kSayEnterCombat=0, kSayDreamPortal=1, kSay75=2, kSay25=3, kSayDeath=4, kSayBerserk=6, kSaySuccess=7 };
    bool under25=false,over75=false,justDied=false,done=false;
    std::vector<uint64_t> suppressing; // the suppressers whose Suppression holds her
    // the dream realm: portals about to open, open portals, the dreamers and the Emerald Vigor stacks.
    struct PendingPortal { float x,y,z; uint32_t ms; };
    struct OpenPortal { uint64_t guid; uint32_t ms; };
    struct Vigor { uint32_t stacks,ms,manaMs; };
    std::vector<PendingPortal> pending; std::vector<OpenPortal> portals;
    std::map<uint64_t,uint32_t> dreamers; std::map<uint64_t,Vigor> vigor;
    uint32_t missedPortals=0,portalCheckMs=250;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        events.reset();sightAggro=false;setReactState(0);setCombatMovement(false);
        me().health=std::max<uint32_t>(1,me().maxHealth/2); // starts at 50 % health
        me().requiredPhaseMask=1u|icc4::kDreamPhase; // 4.1899 seen from the dream too
        under25=over75=justDied=done=false;suppressing.clear();
        pending.clear();portals.clear();vigor.clear();missedPortals=0;
        for(const auto& d:dreamers)wake(d.first);
        dreamers.clear();
    }
    uint32_t getData(uint32_t type) override {return type==kMissedPortals?missedPortals:0;} // GetData(MISSED_PORTALS)
    void doAction(int32_t action) override {
        if(action!=1)return; // ACTION_ENTER_COMBAT
        events.reset();events.schedule(evIntroTalk,15000);events.schedule(evDreamPortal,urand(45000,48000));
        if(isHeroic())events.schedule(evBerserk,420000);
    }
    /// Dream State 70766 (the portal's spell click): phase 0x10 for 20 s.
    void dream(LocalRealmPlayer& p) {
        g.smartPhaseOverrides[p.guid]=icc4::kDreamPhase;p.phaseMask=icc4::kDreamPhase;dreamers[p.guid]=20000;
    }
    void wake(uint64_t id) {
        g.smartPhaseOverrides.erase(id);
        if(auto* p=playerUnit(id);p&&p->phaseMask==icc4::kDreamPhase)p->phaseMask=1;
    }
    /// Emerald Vigor 70873 / Twisted Nightmares 71941 on a dreamer: one stack more, 40 s.
    void addVigor(uint64_t player){auto& v=vigor[player];v.stacks=std::min<uint32_t>(v.stacks+1,99);v.ms=40000;if(!v.manaMs)v.manaMs=3000;}
    /// spell_dreamwalker_summon_portal: a pre-effect 20-30 yd from her, at 3/2 pi plus up to pi (10 player) or 2 pi (25).
    void openPortals() {
        if(!isHeroic())talk(kSayDreamPortal);
        const uint32_t count=raidMode<uint32_t>(3,8,3,8);
        const uint32_t pre=isHeroic()?icc4::kNightmarePortalPre:icc4::kDreamPortalPre;
        for(uint32_t i=0;i<count;++i) {
            const float dist=20.f+float(urand(0,10000))/1000.f;
            const float angle=3.f*float(M_PI)/2.f+float(urand(0,10000))/10000.f*((spawnMode()%2)==0?float(M_PI):2.f*float(M_PI));
            const float x=me().x+std::cos(angle)*dist,y=me().y+std::sin(angle)*dist,z=me().z;
            summon(pre,x,y,z,0.f,kLocalSummonTimed,21000);
            pending.push_back({x,y,z,15000}); // 15 s later the portal (DelayedCastEvent SUMMON_DREAM_PORTAL)
        }
    }
    void dreamTick(uint32_t diff) {
        for(auto& pp:pending) {
            if(pp.ms>diff){pp.ms-=diff;continue;}
            pp.ms=0;
            if(auto* portal=summon(isHeroic()?icc4::kNightmarePortal:icc4::kDreamPortal,pp.x,pp.y,pp.z,0.f,kLocalSummonTimed,15000))
                portals.push_back({portal->guid,15000});
        }
        std::erase_if(pending,[](const PendingPortal& pp){return !pp.ms;});
        for(auto& op:portals) {
            if(!op.guid)continue;
            if(op.ms>diff){op.ms-=diff;continue;}
            op.ms=0;op.guid=0;++missedPortals; // SummonedCreatureDespawn of an unused portal: GetData(MISSED_PORTALS) 1
        }
        if(portalCheckMs>diff)portalCheckMs-=diff;
        else {
            portalCheckMs=250;
            for(auto& op:portals) {
                if(!op.guid)continue;
                auto* portal=creatureUnit(op.guid);
                if(!icc::alive(portal)){op.guid=0;continue;}
                for(auto* p:icc::instancePlayers(*this))
                    if(!icc4::dreaming(*p)&&distance2(p->x,p->y,p->z,portal->x,portal->y,portal->z)<=3.f*3.f){dream(*p);despawnOrUnsummon(*portal);op.guid=0;break;}
            }
        }
        std::erase_if(portals,[](const OpenPortal& op){return !op.guid;});
        for(auto it=dreamers.begin();it!=dreamers.end();) {
            if(it->second>diff){it->second-=diff;++it;continue;}
            wake(it->first);it=dreamers.erase(it);
        }
        for(auto it=vigor.begin();it!=vigor.end();) {
            auto& v=it->second;
            if(v.manaMs>diff)v.manaMs-=diff;
            else {
                v.manaMs=3000;
                if(auto* p=playerUnit(it->first);p&&!p->dead&&p->maxMana)p->mana=std::min(p->maxMana,p->mana+200u*v.stacks);
            }
            if(v.ms>diff){v.ms-=diff;++it;}else it=vigor.erase(it);
        }
    }
    /// A Suppresser in melee reach casts Suppression on her once; the stack stays while it lives.
    void suppressedBy(uint64_t suppresser){if(std::find(suppressing.begin(),suppressing.end(),suppresser)==suppressing.end())suppressing.push_back(suppresser);}
    void healReceived(uint64_t healer,uint32_t& heal) override {
        // Emerald Vigor / Twisted Nightmares: +10 % healing done per stack of the healer's.
        if(const auto v=vigor.find(healer);v!=vigor.end())heal=uint32_t(std::min<uint64_t>(UINT32_MAX,uint64_t(heal)*(10u+v->second.stacks)/10u));
        std::erase_if(suppressing,[&](uint64_t id){const auto* s=creatureUnit(id);return !icc::alive(s);});
        const uint32_t pct=uint32_t(std::min<size_t>(10,suppressing.size()))*10u;
        heal=uint32_t(uint64_t(heal)*(100u-pct)/100u);
        auto& m=me();
        const uint64_t after=uint64_t(m.health)+heal;
        if(after>=m.maxHealth&&!done) {
            done=true;talk(kSaySuccess);
            g.encounterSpellCredit(m,kAchievementCheck); // SPELL_ACHIEVEMENT_CHECK: the encounter's credit spell
            if(auto* lk=icc4::find(*this,icc4::kLichKing))enterEvadeModeOf(*lk);
            events.schedule(evDreamSlip,3500);
        } else if(!over75&&after*100u>=uint64_t(m.maxHealth)*75u) {
            over75=true;talk(kSay75);
        } else if(bossState(icc4::kBossValithria)==kLocalBossNotStarted) {
            if(auto* a=findNearestCreature(icc4::kArchmage,30.f))doZoneInCombat(a); // the archmage chain starts the encounter
        }
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        (void)attacker;
        auto& m=me();
        if(m.health>damage&&uint64_t(m.health-damage)*4u>=m.maxHealth)return;
        if(!under25){under25=true;talk(kSay25);}
        if(damage>=m.health) {
            damage=0;
            if(!justDied) {
                justDied=true;talk(kSayDeath);
                if(auto* t=icc4::find(*this,icc4::kTrigger))doActionOf(*t,3); // ACTION_DEATH
            }
        }
    }
    void updateAI(uint32_t diff) override {
        if(bossState(icc4::kBossValithria)!=kLocalBossInProgress&&!done)return;
        dreamTick(diff);
        events.update(diff);
        switch(events.execute()) {
            case evIntroTalk:talk(kSayEnterCombat);break;
            case evDreamPortal:openPortals();events.schedule(evDreamPortal,urand(45000,48000));break;
            case evBerserk:talk(kSayBerserk);break;
            case evDreamSlip: {
                // SpellHit(Dream Slip): the trigger killed (the encounter DONE), the Lich King's chest, her leaving.
                setUnitFlag(kLocalUnitFlagNotSelectable,true);
                if(auto* t=icc4::find(*this,icc4::kTrigger);t&&!t->dead)g.npcKillSelf(*t,players());
                setBossState(icc4::kBossValithria,kLocalBossDone);
                if(auto* lk=icc4::find(*this,icc4::kLichKing)) {
                    static constexpr uint32_t kCache[4]={201959,202339,202338,202340}; // GO_CACHE_OF_THE_DREAMWALKER 10N/25N/10H/25H
                    summonGameObject(kCache[std::min<uint32_t>(3,spawnMode())],lk->x,lk->y,lk->z,lk->orientation,0);
                }
                events.schedule(evLeave,4000);
                break;
            }
            case evLeave:despawnOrUnsummon(me());break;
            default:break;
        }
    }
};

// port 38752 npc_green_dragon_combat_trigger Northrend/IcecrownCitadel/boss_valithria_dreamwalker.cpp
/// 4.1898 the green dragon combat trigger (BossAI DATA_VALITHRIA_DREAMWALKER, passive). The first engaged Risen Archmage
/// starts it (JustEnteredCombat): the encounter needs the Lower Spire (CheckRequiredBosses / CheckFrostwingHalls, else it
/// evades), then IN_PROGRESS, Valithria's and the Lich King's ACTION_ENTER_COMBAT and every archmage in the zone's combat.
/// No living character left in the room (JustExitedCombat) or ACTION_DEATH: NOT_STARTED, the Lich King reset, and 5 s later
/// the despawner - the adds gone, Valithria reset, the archmages back. 4.1900 Reset: SummonCreatureGroup(SUMMON_GROUP_ALL) and
/// (SUMMON_GROUP_25 / _10), the archmages told ACTION_SETUP_ARCHMAGES (2026_07_19_00 made the room's archmages its summon
/// groups; the archives carry the update since build_updated_source_archives.py); the despawner unsummons every archmage and
/// summons the room's again.
/// Deviation: its own combat is not kept (the realm's creatures need a victim); the room check every second stands for it.
struct PortGreenDragonTrigger : LocalCreatureAI {
    enum : uint32_t { evDespawner=1 };
    bool engaged_=false;uint32_t roomCheckMs=1000;
    using LocalCreatureAI::LocalCreatureAI;
    std::vector<uint64_t> room; // the summon groups' archmages
    void reset() override {sightAggro=false;setReactState(0);setCombatMovement(false);engaged_=false;roomCheckMs=1000;summonRoom();}
    /// summons.DespawnAll(); SummonCreatureGroup(SUMMON_GROUP_ALL), (SUMMON_GROUP_25 / _10); summons.DoAction(ACTION_SETUP_ARCHMAGES).
    void summonRoom() {
        if(me().dead)return;
        for(const auto id:room)if(auto* m=creatureUnit(id);m&&!m->npcUnsummoned)despawnOrUnsummon(*m);
        room.clear();
        std::vector<LocalRealmNpc*> all=summonCreatureGroup(1);
        for(auto* m:summonCreatureGroup(is25ManRaid()?3:2))all.push_back(m);
        for(auto* m:all)room.push_back(m->guid);
        for(const auto id:room)if(auto* m=creatureUnit(id))if(m->entry==icc4::kArchmage)doActionOf(*m,4);
    }
    void start() {
        if(engaged_||bossState(icc4::kBossValithria)==kLocalBossDone)return;
        if(!icc2::lowerSpireDone(*this)){encounterOver();return;} // CheckRequiredBosses
        engaged_=true;
        setBossState(icc4::kBossValithria,kLocalBossInProgress);
        if(auto* v=icc4::find(*this,icc4::kValithria))doActionOf(*v,1);
        if(auto* lk=icc4::find(*this,icc4::kLichKing))doActionOf(*lk,1);
        for(auto* a:creaturesWithEntryInRange(icc4::kArchmage,250.f))if(a&&!a->dead)doZoneInCombat(a);
    }
    void encounterOver() {
        engaged_=false;
        if(bossState(icc4::kBossValithria)!=kLocalBossDone)setBossState(icc4::kBossValithria,kLocalBossNotStarted);
        if(auto* lk=icc4::find(*this,icc4::kLichKing))enterEvadeModeOf(*lk);
        events.schedule(evDespawner,5000);
    }
    void doAction(int32_t action) override {
        if(action==1)start();          // the archmage chain (ACTION_ENTER_COMBAT here: JustEnteredCombat)
        else if(action==3&&engaged_)encounterOver(); // ACTION_DEATH
    }
    /// ValithriaDespawner: the adds despawned, Valithria reset, the archmages respawned or sent home.
    void despawner() {
        for(auto& m:g.npcs) {
            if(m.mapId!=me().mapId||m.instanceId!=me().instanceId||m.npcUnsummoned||m.npcDespawned)continue;
            if(distance2(m.x,m.y,m.z,me().x,me().y,me().z)>333.f*333.f)continue;
            if(icc4::encounterAdd(m.entry)||(m.entry==icc4::kArchmage&&m.npcSummoner))despawnOrUnsummon(m);
            else if(m.entry==icc4::kArchmage){if(m.dead)m.respawnTimer=0.f;else enterEvadeModeOf(m);}
            else if(m.entry==icc4::kValithria&&!m.dead)if(auto* ai=g.ensureCreatureAI(m,players()))ai->reset();
        }
        room.clear();summonRoom();
    }
    void updateAI(uint32_t diff) override {
        events.update(diff);
        if(events.execute()==evDespawner)despawner();
        if(!engaged_)return;
        if(roomCheckMs>diff){roomCheckMs-=diff;return;}
        roomCheckMs=1000;
        bool anyone=false;
        for(auto* p:icc::instancePlayers(*this))if(distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=120.f*120.f){anyone=true;break;}
        if(!anyone)encounterOver(); // JustExitedCombat
    }
};

// port 38153 npc_the_lich_king_controller Northrend/IcecrownCitadel/boss_valithria_dreamwalker.cpp
/// 4.1898 the Lich King's summoning controller (passive). ACTION_ENTER_COMBAT: his intro line; the summon timers start - a
/// Gluttonous Abomination at 5 s then every 60 s, six Suppressers (three at each of two world triggers) at 70 s then every
/// 60 s, a Blistering Zombie at 15 s then every 30 s, a Risen Archmage at 20 s then every 30 s, a Blazing Skeleton at 30 s
/// then every 60 s (the timers' force cast summons once at their start; the Suppresser timer has none). A summon other than a
/// Suppresser attacks a random character within 200 yd (JustSummoned), a Suppresser goes for Valithria. Reset: timers gone.
struct PortLichKingValithria : LocalCreatureAI {
    enum : uint32_t { evAbomination=5, evSuppresser=6, evZombie=7, evArchmage=8, evSkeleton=9 };
    // the timers' current periods (spell_dreamwalker_decay_periodic_timer_aura shortens them, down to 5 s)
    uint32_t abominationMs=60000,suppresserMs=60000,archmageMs=30000,skeletonMs=60000;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reset();sightAggro=false;setReactState(0);setCombatMovement(false);}
    static uint32_t decay(uint32_t& period,uint32_t by){const uint32_t now=period;if(period>5000)period=std::max<uint32_t>(5000,period-by);return now;}
    void doAction(int32_t action) override {
        if(action!=1)return;
        abominationMs=60000;suppresserMs=60000;archmageMs=30000;skeletonMs=60000;
        talk(0);events.reset();
        events.schedule(evAbomination,5000);events.schedule(evSuppresser,70000);events.schedule(evZombie,15000);
        events.schedule(evArchmage,20000);events.schedule(evSkeleton,30000);
    }
    LocalRealmNpc* spot() {
        auto spots=creaturesWithEntryInRange(icc4::kWorldTrigger,250.f);
        std::erase_if(spots,[](const LocalRealmNpc* s){return !s||s->dead;});
        return spots.empty()?nullptr:spots[urand(0,uint32_t(spots.size()-1))];
    }
    void summonAt(uint32_t entry,LocalRealmNpc* at,unsigned count=1) {
        if(!at)return;
        for(unsigned i=0;i<count;++i)summon(entry,at->x,at->y,at->z,at->orientation,kLocalSummonCorpseTimed,10000);
    }
    void justSummoned(LocalRealmNpc& s) override {
        if(s.entry==icc4::kSuppresser){if(auto* v=icc4::find(*this,icc4::kValithria);v&&!v->dead)attackStart(s,v->guid);return;}
        if(const uint64_t t=selectNearbyPlayer(200.f))attackStart(s,t); // SelectTargetFromPlayerList(200.0f)
    }
    void updateAI(uint32_t diff) override {
        if(bossState(icc4::kBossValithria)!=kLocalBossInProgress)return;
        events.update(diff);
        switch(events.execute()) {
            case evAbomination:summonAt(icc4::kAbomination,spot());events.repeat(decay(abominationMs,1000));break;
            case evSuppresser:{auto* a=spot();auto* b=spot();summonAt(icc4::kSuppresser,a,3);summonAt(icc4::kSuppresser,b?b:a,3);events.repeat(decay(suppresserMs,1000));break;}
            case evZombie:summonAt(icc4::kZombie,spot());events.repeat(30000);break;
            case evArchmage:summonAt(icc4::kArchmage,spot());events.repeat(decay(archmageMs,1000));break;
            case evSkeleton:summonAt(icc4::kSkeleton,spot());events.repeat(decay(skeletonMs,5000));break;
            default:break;
        }
    }
};

// port 37868 npc_risen_archmage Northrend/IcecrownCitadel/boss_valithria_dreamwalker.cpp
/// 4.1898 a Risen Archmage: never attacks Valithria (CanAIAttack). Frostbolt Volley at 5-15 s (8-15 s). An archmage of the
/// room (4.1900 _isInitialArchmage: ACTION_SETUP_ARCHMAGES from the trigger's summon groups) engaged starts the encounter (the
/// trigger's JustEnteredCombat).
/// Deviations: Frostbolt Volley 70759 is carried as its 2828 frost at every character within 40 yd after its 2 s cast (its
/// -50 % speed aura is not kept); 4.1899 Mana Void at 20-25 s (20-25 s) and Column of Frost at 10-20 s (15-25 s) are carried
/// by the port (see the struct); Corruption is not.
struct PortRisenArchmage : LocalCreatureAI {
    enum : uint32_t { evVolley=10, evManaVoid=11, evColumn=12, evVolleyHit=13, kVolley=70759, kManaVoidBurn=71086, kColumnDamage=70702 };
    /// 4.1899 a Mana Void (38068, 36 s: spell_dreamwalker_mana_void_aura - a tick at 1, 2 and 3 s, then every 0.5 s) burning
    /// 71086's 800 mana from every character within 6 yd; a Column of Frost (37918) striking 2 s after it appears: 70702's
    /// 11310 frost within 3 yd (its knockback is not applied), gone 8 s later.
    struct Void { uint64_t guid; uint32_t ageMs,tickMs; };
    struct Column { uint64_t guid; uint32_t ms; bool struck; };
    std::vector<Void> voids; std::vector<Column> columns;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        events.reset();events.schedule(evVolley,urand(5000,15000));events.schedule(evManaVoid,urand(20000,25000));events.schedule(evColumn,urand(10000,20000));
    }
    void summonsTick(uint32_t diff) {
        for(auto& v:voids) {
            auto* m=creatureUnit(v.guid);
            if(!icc::alive(m)){v.guid=0;continue;}
            v.ageMs+=diff;
            if(v.tickMs>diff){v.tickMs-=diff;continue;}
            v.tickMs=v.ageMs<3000?1000:500;
            for(auto* p:icc::instancePlayers(*this))
                if(p->maxMana&&distance2(p->x,p->y,p->z,m->x,m->y,m->z)<=6.f*6.f){p->mana=p->mana>800u?p->mana-800u:0u;}
        }
        std::erase_if(voids,[](const Void& v){return !v.guid;});
        for(auto& c:columns) {
            auto* m=creatureUnit(c.guid);
            if(!icc::alive(m)){c.guid=0;continue;}
            if(c.ms>diff){c.ms-=diff;continue;}
            if(!c.struck) {
                c.struck=true;c.ms=8000;
                for(auto* p:icc::instancePlayers(*this))if(distance2(p->x,p->y,p->z,m->x,m->y,m->z)<=3.f*3.f)icc::carriedDamage(*this,*p,kColumnDamage,16,11310);
            } else {despawnOrUnsummon(*m);c.guid=0;}
        }
        std::erase_if(columns,[](const Column& c){return !c.guid;});
    }
    bool initial=false; // _isInitialArchmage
    void doAction(int32_t action) override {if(action==4)initial=true;} // ACTION_SETUP_ARCHMAGES
    void justEngagedWith(uint64_t) override {
        if(initial)if(auto* t=icc4::find(*this,icc4::kTrigger))doActionOf(*t,1);
    }
    void updateAI(uint32_t diff) override {
        summonsTick(diff);
        if(!updateVictim())return;
        if(const auto* v=creatureUnit(victim());v&&v->entry==icc4::kValithria){me().targetGuid=0;return;}
        events.update(diff);
        switch(events.execute()) {
            case evVolley:holdChase(true);events.schedule(evVolleyHit,2000);events.repeat(urand(8000,15000));break;
            case evManaVoid: { // ManaVoidSelector: a mana user more than 15 yd away
                auto picks=icc2::randomPlayers(*this,1,[&](const LocalRealmPlayer& p){return p.maxMana&&p.resourceType==LocalResourceType::Mana&&
                    distance2(p.x,p.y,p.z,me().x,me().y,me().z)>15.f*15.f;});
                if(!picks.empty())if(auto* v=summon(icc4::kManaVoid,picks[0]->x,picks[0]->y,picks[0]->z,0.f,kLocalSummonTimed,36000))voids.push_back({v->guid,0,1000});
                events.schedule(evManaVoid,urand(20000,25000));
                break;
            }
            case evColumn: { // SelectTarget(Random, 0, -10.0f, true): a character more than 10 yd away
                auto picks=icc2::randomPlayers(*this,1,[&](const LocalRealmPlayer& p){return distance2(p.x,p.y,p.z,me().x,me().y,me().z)>10.f*10.f;});
                if(!picks.empty())if(auto* c=summon(icc4::kColumnOfFrost,picks[0]->x,picks[0]->y,picks[0]->z,0.f,kLocalSummonTimed,11000))columns.push_back({c->guid,2000,false});
                events.schedule(evColumn,urand(15000,25000));
                break;
            }
            case evVolleyHit:
                holdChase(false);
                for(auto* p:icc::instancePlayers(*this))if(distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=40.f*40.f)icc::carriedDamage(*this,*p,kVolley,16,2828);
                break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// port 36791 npc_blazing_skeleton Northrend/IcecrownCitadel/boss_valithria_dreamwalker.cpp
/// 4.1898 a Blazing Skeleton: Fireball at its victim when out of melee at 2-4 s (2-4 s), Lay Waste at 15-20 s (15-20 s).
/// Deviations: Fireball 70754 is carried as its 3299 fire at the victim; Lay Waste 69325 (a periodic trigger) as its 69326's
/// 3770 fire at every character of the instance every 2 s for 12 s.
struct PortBlazingSkeleton : LocalCreatureAI {
    enum : uint32_t { evFireball=13, evLayWaste=14, kFireball=70754, kLayWasteTick=69326 };
    uint32_t wasteTicks=0,wasteMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reset();events.schedule(evFireball,urand(2000,4000));events.schedule(evLayWaste,urand(15000,20000));wasteTicks=0;}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(wasteTicks) {
            if(wasteMs>diff)wasteMs-=diff;
            else{wasteMs=2000;--wasteTicks;for(auto* p:icc::instancePlayers(*this))icc::carriedDamage(*this,*p,kLayWasteTick,4,3770);}
        }
        events.update(diff);
        switch(events.execute()) {
            case evFireball:
                if(auto* p=playerUnit(victim());p&&distance2(p->x,p->y,p->z,me().x,me().y,me().z)>5.f*5.f)icc::carriedDamage(*this,*p,kFireball,4,3299);
                events.repeat(urand(2000,4000));break;
            case evLayWaste:wasteTicks=6;wasteMs=2000;events.repeat(urand(15000,20000));break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// port 37863 npc_suppresser Northrend/IcecrownCitadel/boss_valithria_dreamwalker.cpp
/// 4.1898 a Suppresser (passive): it only ever attacks Valithria (AttackStart / IsSummonedBy); in her melee reach it casts
/// Suppression - carried by her HealReceived (PortValithria::suppressedBy, see the head).
struct PortSuppresser : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(0);}
    void updateAI(uint32_t) override {
        auto* v=icc4::find(*this,icc4::kValithria);
        if(!icc::alive(v))return;
        if(me().targetGuid!=v->guid)attackStart(me(),v->guid);
        if(distance2(v->x,v->y,v->z,me().x,me().y,me().z)<=8.f*8.f)
            if(auto* ai=dynamic_cast<PortValithria*>(g.ensureCreatureAI(*v,players())))ai->suppressedBy(guid);
    }
};

// port 37934 npc_blistering_zombie Northrend/IcecrownCitadel/boss_valithria_dreamwalker.cpp
/// 4.1898 a Blistering Zombie: a lethal blow leaves it at 1 health, rooted, casting Acid Burst; 750 ms later it dies.
/// Deviation: Acid Burst 70744 is carried as its 9425 nature at every character within 15 yd (its 750 periodic is not kept).
struct PortBlisteringZombie : LocalCreatureAI {
    enum : uint32_t { kAcidBurst=70744 };
    bool casted=false;uint32_t timer=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {casted=false;timer=0;}
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalCreatureAI::damageTaken(attacker,damage);
        if(damage<me().health)return;
        damage=me().health?me().health-1:0;
        if(!casted){casted=true;stopMoving();holdChase(true);timer=750;}
    }
    void updateAI(uint32_t diff) override {
        if(casted) {
            if(timer>diff){timer-=diff;return;}
            if(timer){
                timer=0;
                for(auto* p:icc::instancePlayers(*this))if(distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=15.f*15.f)icc::carriedDamage(*this,*p,kAcidBurst,8,9425);
                g.npcKillSelf(me(),players());
            }
            return;
        }
        if(!updateVictim())return;
        doMeleeAttackIfReady();
    }
};

// port 37886 npc_gluttonous_abomination Northrend/IcecrownCitadel/boss_valithria_dreamwalker.cpp
/// 4.1898 a Gluttonous Abomination: Gut Spray at 10-13 s (repeating). Deviation: Gut Spray 70633 is carried as its 9425
/// nature at every character in its 90° front cone within 10 yd (its periodic and armor auras are not kept); the Rot Worm
/// Spawner at death is not carried.
struct PortGluttonousAbomination : LocalCreatureAI {
    enum : uint32_t { evGutSpray=16, kGutSpray=70633 };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reset();events.schedule(evGutSpray,urand(10000,13000));}
    /// 4.1899 JustDied: Rot Worm Spawner 70675 (a tick every 0.5 s for 4 s) - eight Rot Worms at its corpse, each attacking a
    /// random character within 100 yd (summoned at once here).
    void justDied(uint64_t) override {
        for(int i=0;i<8;++i) {
            const float a=float(i)*float(M_PI)/4.f;
            if(auto* w=summon(icc4::kRotWorm,me().x+std::cos(a)*2.f,me().y+std::sin(a)*2.f,me().z,a,kLocalSummonCorpseTimed,10000))
                if(const uint64_t t=selectNearbyPlayer(100.f))attackStart(*w,t);
        }
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(events.execute()==evGutSpray) {
            for(auto* p:icc::instancePlayers(*this))if(icc3::inCone(me(),p->x,p->y,10.f,float(M_PI)/4.f))icc::carriedDamage(*this,*p,kGutSpray,8,9425);
            events.repeat(urand(10000,13000));
        }
        doMeleeAttackIfReady();
    }
};

// port 37907  Northrend/IcecrownCitadel/boss_valithria_dreamwalker.cpp
// port 37907 npc_rot_worm Northrend/IcecrownCitadel/boss_valithria_dreamwalker.cpp
/// 4.1899 a Rot Worm (no script of its own; Rot Worm 72962's proc on its hits): melee, and each swing puts Flesh Rot on its
/// victim (taken as landing every 2 s while it is in reach). Deviation: Flesh Rot 72963 is carried as its 125 nature every second for 8 s (refreshed by the next swing).
struct PortRotWorm : LocalCreatureAI {
    enum : uint32_t { kFleshRot=72963 };
    uint64_t rotOn=0;uint32_t rotTicks=0,rotMs=1000,swingMs=2000;
    using LocalCreatureAI::LocalCreatureAI;
    void updateAI(uint32_t diff) override {
        if(rotTicks) {
            if(rotMs>diff)rotMs-=diff;
            else{rotMs=1000;--rotTicks;if(auto* p=playerUnit(rotOn);p&&!p->dead)icc::carriedDamage(*this,*p,kFleshRot,8,125);}
        }
        if(!updateVictim())return;
        doMeleeAttackIfReady();
        // its swing (2 s) at a character in reach refreshes Flesh Rot on it (the proc is taken as every swing landing)
        auto* p=playerUnit(victim());
        if(!p||distance2(p->x,p->y,p->z,me().x,me().y,me().z)>5.f*5.f){swingMs=2000;return;}
        if(swingMs>diff){swingMs-=diff;return;}
        swingMs=2000;rotOn=p->guid;rotTicks=8;rotMs=1000;
    }
};

// port 37985 npc_valithria_cloud Northrend/IcecrownCitadel/boss_valithria_dreamwalker.cpp
// port 38421 npc_valithria_cloud Northrend/IcecrownCitadel/boss_valithria_dreamwalker.cpp
/// 4.1899 a Dream Cloud (heroic: a Nightmare Cloud) of the dream (phase 0x10), while the encounter is in progress: every
/// 750 ms a dreamer within 5 yd (on the ground plane, see the head) - 500 ms later it bursts: Emerald Vigor 70873 (heroic:
/// Twisted Nightmares 71941) on every dreamer within 10 yd, one Emerald Vigor stack more on Valithria's books, and it goes
/// (its spawn's 10 s respawn). Heroic: Twisted Nightmares' force cast Nightmares 71946 - 3000 shadow to Valithria; the
/// Nightmare Cloud's periodic 71970 every 3 s puts Twisted Nightmares 71940 (200 nature a second) on the dreamers within
/// 10 yd - carried as 600 nature every 3 s.
struct PortValithriaCloud : LocalCreatureAI {
    enum : uint32_t { evCheck=17, evExplode=18, kNightmares=71946, kTwistedTick=71940 };
    uint32_t nightmareMs=3000;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        events.reset();events.schedule(evCheck,750);sightAggro=false;setReactState(0);setCombatMovement(false);
        me().requiredPhaseMask=icc4::kDreamPhase;
    }
    bool nightmare() const {return self->entry==icc4::kNightmareCloud;}
    std::vector<LocalRealmPlayer*> dreamersNear(float range) {
        std::vector<LocalRealmPlayer*> out;
        for(auto* p:icc::instancePlayers(*this))if(icc4::dreaming(*p)&&icc::dist2d(p->x,p->y,me().x,me().y)<=range)out.push_back(p);
        return out;
    }
    void updateAI(uint32_t diff) override {
        if(bossState(icc4::kBossValithria)!=kLocalBossInProgress)return;
        if(nightmare()) {
            if(nightmareMs>diff)nightmareMs-=diff;
            else{nightmareMs=3000;for(auto* p:dreamersNear(10.f))icc::carriedDamage(*this,*p,kTwistedTick,8,600);}
        }
        events.update(diff);
        switch(events.execute()) {
            case evCheck:
                if(!dreamersNear(5.f).empty()){stopMoving();events.schedule(evExplode,500);}
                else events.schedule(evCheck,750);
                break;
            case evExplode: {
                auto* v=icc4::find(*this,icc4::kValithria);
                auto* ai=v?dynamic_cast<PortValithria*>(g.ensureCreatureAI(*v,players())):nullptr;
                for(auto* p:dreamersNear(10.f))if(ai)ai->addVigor(p->guid);
                if(nightmare()&&icc::alive(v))g.damageNpcByNpc(*v,me(),3000,LocalMeleeOutcome::Hit,players(),kNightmares,32,true);
                g.npcKillSelf(me(),players());
                break;
            }
            default:break;
        }
    }
};

// port 37945 npc_valithria_portal Northrend/IcecrownCitadel/boss_valithria_dreamwalker.cpp
// port 38430 npc_valithria_portal Northrend/IcecrownCitadel/boss_valithria_dreamwalker.cpp
/// 4.1899 npc_valithria_portal (Dream Portal 37945 / Nightmare Portal 38430): a still, unattackable gateway. The step into the
/// dream (its spellclick, Dream Portal 71304) is carried by PortValithria (a character within 3 yd of a portal enters it).
struct PortValithriaPortal : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {sightAggro=false;setReactState(0);setCombatMovement(false);}
    void updateAI(uint32_t) override {}
};

// port 37184 npc_zafod_boombox Northrend/IcecrownCitadel/boss_icecrown_gunship_battle.cpp
/// P16 npc_zafod_boombox (a NullCreatureAI, REACT_PASSIVE): any gossip option casts Create Rocket Pack (70055, a spell_dbc
/// CREATE_ITEM of the Goblin Rocket Pack 49278 at the character - kept as the item given) and closes the menu. Its Rocket
/// Pack Useable aura (70348, creature_template_addon) is LocalGameplay's igbRocketPackUsable.
struct PortZafodBoombox : LocalCreatureAI {
    enum : uint32_t { kGoblinRocketPack=49278 };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {sightAggro=false;setReactState(0);}
    void gossipSelect(uint64_t player,uint32_t,uint32_t) override {
        auto* p=playerUnit(player);if(!p)return;
        if(addItem(*p,*g.content,kGoblinRocketPack,1))questStatus(*p,*g.content); // Spell::EffectCreateItem
        g.gossipClose(*p); // PlayerTalkClass->SendCloseGossip
    }
    void updateAI(uint32_t) override {}
};
