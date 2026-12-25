// boss ports, AzerothCore 4e80596: Hellfire Ramparts (boss_vazruden_the_herald.cpp: Vazruden the Herald, Vazruden and
// Nazan). The encounter state (DATA_VAZRUDEN) and doors are the generated instance tables; timings are normal mode (4.1707:
// the heroic Bellowing Roar branch runs).
//
// Spells the generator refuses are carried by the ports, each named where it is (osony::carriedDamage: the spell's school and
// its Spell.dbc base points and die sides), with no aura, knockback or visual of its own.

// ================================================================ Hellfire Ramparts

struct p16h { // a struct: these helpers are members of LocalGameplay::Impl
static constexpr uint32_t kHerald=17307,kSentry=17517,kVazruden=17537,kNazan=17536;
static constexpr float kMiddle[3]={-1406.5f,1746.5f,85.0f};
static constexpr float kNazanPos[3][3]={{-1430.37f,1710.03f,111.0f},{-1428.40f,1772.09f,111.0f},{-1373.84f,1771.57f,111.0f}};
};

// port 17307 boss_vazruden_the_herald Outland/HellfireCitadel/HellfireRamparts/boss_vazruden_the_herald.cpp
// Vazruden the Herald (BossAI DATA_VAZRUDEN). Reset: visible, passive, the two Hellfire Sentries summoned at their spots.
// He never attacks (AttackStart does nothing). When both sentries are dead: his intro line, he moves to the middle and the
// encounter starts (_JustEngagedWith); at the middle he hides and summons Vazruden (z 81.2) and Nazan, both set in combat with
// the zone. When both of those are dead he kills himself (the encounter DONE); one of them despawning (their evade) makes him
// evade. SetData(0, 1) sets the sentries in combat with the zone.
struct PortVazrudenHerald : LocalBossAI {
    enum : uint8_t { kSayIntro=0 };
    enum : uint32_t { kPointMiddle=0 };
    bool moving=false,arrived=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();moving=false;arrived=false;
        setVisible(true);setReactState(0);setCombatMovement(false);
        summon(p16h::kSentry,-1372.56f,1724.31f,82.967f,5.3058f,kLocalSummonManual,0);
        summon(p16h::kSentry,-1383.39f,1711.82f,82.7961f,5.67232f,kLocalSummonManual,0);
    }
    void justEngagedWith(uint64_t) override {} // AttackStart(Unit*) {}: he is never attacked into combat
    void justSummoned(LocalRealmNpc& s) override {
        summons.push_back(s.guid);
        if(s.entry!=p16h::kSentry)doZoneInCombat(&s);
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||id!=kPointMiddle||arrived)return;
        arrived=true;setVisible(false);
        summon(p16h::kVazruden,me().x,me().y,81.2f,5.46f,kLocalSummonManual,0);
        summon(p16h::kNazan,me().x,me().y,me().z,5.46f,kLocalSummonManual,0);
    }
    bool anySummonOf(bool sentries) {
        return std::any_of(summons.begin(),summons.end(),[&](uint64_t id){const auto* m=creatureUnit(id);
            return osony::alive(m)&&((m->entry==p16h::kSentry)==sentries);});
    }
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {
        std::erase(summons,s.guid);
        if(s.entry==p16h::kSentry&&!anySummonOf(true)&&!moving) {
            moving=true;talk(kSayIntro);movePoint(kPointMiddle,p16h::kMiddle[0],p16h::kMiddle[1],p16h::kMiddle[2]);
            LocalBossAI::justEngagedWith(0); // _JustEngagedWith: the encounter IN_PROGRESS
        } else if(s.entry!=p16h::kSentry&&arrived&&!anySummonOf(false)) {
            g.npcKillSelf(me(),players()); // me->KillSelf(): the encounter DONE
        }
    }
    void summonedCreatureDespawn(LocalRealmNpc& s) override {
        const bool boss=s.entry!=p16h::kSentry&&!s.dead; // a living Vazruden / Nazan despawned: their evade
        std::erase(summons,s.guid);
        if(boss)enterEvadeModeOf(me()); // BossAI::EnterEvadeMode
    }
    void setData(uint32_t type,uint32_t data) override {
        if(type!=0||data!=1)return;
        for(const uint64_t id:summons)if(auto* m=creatureUnit(id);osony::alive(m)&&m->entry==p16h::kSentry)doZoneInCombat(m);
    }
    void updateAI(uint32_t) override {
        if(!me().npcHidden)return;
        if(arrived&&summons.empty())enterEvadeModeOf(me()); // !IsVisible && summons empty: BossAI::EnterEvadeMode
    }
};

// port 17536 boss_nazan Outland/HellfireCitadel/HellfireRamparts/boss_vazruden_the_herald.cpp
// Nazan. Flying: in combat she moves to one of three points over the ramparts every 30 s (the other timers held 7 s) and
// casts Fireball at a random target every 4-6 s (first at 5 s), without melee while airborne. Vazruden's Call Nazan
// (DoAction ACTION_FLY_DOWN): her emote, passive, she lands at the middle; there: aggressive, chasing, Cone of Fire at her victim
// every 12 s (first at 5 s) and Fireball every 4-6 s (first at 6 s), with melee. Evade: despawn.
// Deviations:
//  * Fireball 33793 (spell_vazruden_fireball: its script effect makes the hit unit summon Liquid Fire 31706) is carried:
//    128-172 fire at the target (its school damage); the Liquid Fire object is not summoned.
//  * Cone of Fire 30926 (a cone with a script effect) is carried: 1388-1612 fire at the characters within 20 yd in her front
//    (60 degrees); the script effect is not run.
//  * Flight is point moves at the flight points' height (no hover or gravity change).
struct PortNazan : LocalCreatureAI {
    enum : uint32_t { kFireballCarried=33793,kConeCarried=30926,kPointMiddle=0,kPointFlight=1 };
    enum : uint8_t { kEmoteNazan=0 };
    bool flying=true,landing=false;uint32_t moveMs=0,fireballMs=0,coneMs=0,roarMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {flying=true;landing=false;moveMs=fireballMs=coneMs=roarMs=0;setCombatMovement(false);}
    void enterEvadeMode() override {g.npcForceDespawn(me(),players());}
    void justEngagedWith(uint64_t) override {moveMs=5;fireballMs=5000;}
    void doAction(int32_t action) override {
        if(action!=0||landing||!flying)return; // ACTION_FLY_DOWN
        landing=true;moveMs=0;fireballMs=0;talk(kEmoteNazan);setReactState(0);interruptNonMeleeSpells();
        movePoint(kPointMiddle,p16h::kMiddle[0],p16h::kMiddle[1],81.2f);
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||id!=kPointMiddle||!landing)return;
        landing=false;flying=false;setReactState(2);setCombatMovement(true);moveChase();
        coneMs=5000;fireballMs=6000;
        if(isHeroic())roarMs=10000; // 4.1707 IsHeroic(): Bellowing Roar 39427 at 10 s (30 s)
    }
    void fireball() {
        if(const uint64_t t=selectTarget(Select::Random,0,0.f,true))if(auto* p=playerUnit(t))osony::carriedDamage(*this,*p,kFireballCarried,4,128,172);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(flying&&!landing&&moveMs) {
            if(moveMs<=diff) {
                const auto& pos=p16h::kNazanPos[urand(0,2)];movePoint(kPointFlight,pos[0],pos[1],pos[2]);
                moveMs=30000;fireballMs+=7000; // DelayAll(7s)
            } else moveMs-=diff;
        }
        if(fireballMs){if(fireballMs<=diff){fireball();fireballMs=urand(4000,6000);}else fireballMs-=diff;}
        if(coneMs) {
            if(coneMs<=diff) {
                for(auto* p:osony::instancePlayers(*this))
                    if(distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=20.f*20.f&&osony::inFront(me(),p->x,p->y,float(M_PI)/3.f))
                        osony::carriedDamage(*this,*p,kConeCarried,4,1388,1612);
                coneMs=12000;
            } else coneMs-=diff;
        }
        if(roarMs){if(roarMs<=diff){doCastSelf(39427);roarMs=30000;}else roarMs-=diff;}
        if(!flying&&!landing)doMeleeAttackIfReady();
    }
};

// port 17537 boss_vazruden Outland/HellfireCitadel/HellfireRamparts/boss_vazruden_the_herald.cpp
// Vazruden. JustEngagedWith: his aggro line at 5 s, Revenge at his victim every 6 s (first at 4 s). A kill: his slay line
// (once per 6 s). The first hit that leaves him below 35 %: Call Nazan - Nazan flies down. Evade: his wipe line, despawn. Death:
// his death line.
// Deviations:
//  * Call Nazan 30693 (a server-side spell whose script effect makes Nazan land, spell_vazruden_call_nazan) is carried as that
//    DoAction on every Nazan of his instance.
struct PortVazruden : LocalCreatureAI {
    enum : uint32_t { kRevenge=19130 };
    enum : uint8_t { kSayWipe=0,kSayAggro=1,kSayKill=2,kSayDie=3 };
    bool nazanCalled=false,spoken=false;uint32_t aggroMs=0,revengeMs=0,spokenMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {nazanCalled=false;spoken=false;aggroMs=revengeMs=spokenMs=0;}
    void enterEvadeMode() override {talk(kSayWipe);g.npcForceDespawn(me(),players());}
    void justEngagedWith(uint64_t) override {aggroMs=5000;revengeMs=4000;}
    void killedUnit(uint64_t) override {if(!spoken){spoken=true;talk(kSayKill);}spokenMs=6000;}
    void damageTaken(uint64_t,uint32_t& damage) override {
        if(nazanCalled||!healthBelowPctDamaged(35,damage))return;
        nazanCalled=true;
        for(auto* n:creaturesWithEntry(p16h::kNazan))if(osony::alive(n))doActionOf(*n,0); // ACTION_FLY_DOWN
    }
    void justDied(uint64_t) override {talk(kSayDie);}
    void updateAI(uint32_t diff) override {
        if(spokenMs){if(spokenMs<=diff){spokenMs=0;spoken=false;}else spokenMs-=diff;}
        if(!updateVictim())return;
        if(aggroMs){if(aggroMs<=diff){aggroMs=0;talk(kSayAggro);}else aggroMs-=diff;}
        if(revengeMs){if(revengeMs<=diff){doCastVictim(kRevenge);revengeMs=6000;}else revengeMs-=diff;}
        doMeleeAttackIfReady();
    }
};

// ================================================================ Magtheridon's Lair

// port 17257 boss_magtheridon Outland/HellfireCitadel/MagtheridonsLair/boss_magtheridon.cpp
// port 17257 boss_magtheridon Outland/HellfireCitadel/MagtheridonsLair/boss_magtheridon.cpp (+ instance_magtheridons_lair.cpp)
// Magtheridon. Reset: Shadow Cage (passive, not selectable, immune to characters); his taunt every 90 s while not
// engaged. The encounter starts when a Hellfire Channeler (17256) enters combat (its SmartAI's SetData(DATA_CHANNELER_COMBAT):
// SetBossState IN_PROGRESS, Magtheridon in combat with the zone): his begin emote, the nearly-free emote at 60 s, free at 120 s
// and his combat at 123 s - or, once every channeler is dead (OnUnitDeath, ACTION_RELEASE_MAGTHERIDON), his free emote and
// line and his combat 3 s later. Combat: the cage ends, aggressive; Cleave at his victim at 9 s (1.2-16.3 s), Quake at 28.3 s
// (56.3-64.3 s; 7 s passive, the other timers held), Blast Nova at 55.65 s (54.35-55.4 s; the others held 10 s), Berserk at
// 22 min. Below 30 %: his phase-three line, the others held 18 s; at 8 s the hall collapses, at 15 s the collapse's damage and
// the chase resumes, then debris every 20 s. A kill: his slay line. Death: his death line.
// Deviations:
//  * The Manticron Cubes (go_manticron_cube: five characters channeling Shadow Grasp banish him and interrupt Blast Nova) are
//    not ported; Blast Nova always runs its course.
//  * Blast Nova 30616 (a channeled periodic trigger of 30613) is carried: 10 s still, every 2 s 2188-2812 fire at the
//    characters in his room (30613's school damage).
//  * Quake 30657 (its stun and spell_magtheridon_quake's knockback) is carried as his 7 s pause only.
//  * Blaze 30541 (spell_magtheridon_blaze: the hit unit summons the Blaze object 30542) is not cast.
//  * Collapse 36449 is carried: 5250-6750 physical at the characters in his room; the hall's columns (DATA_COLLAPSE) don't fall.
//  * Debris 30629 (spell_magtheridon_debris_target_selector at a Target Trigger 17474) is carried at a random character's
//    spot: 5 s later 87500-112500 physical within 6 yd of that spot (30631's damage); the triggers and the visual aren't used.
//  * The hard reset (channelers respawned, abyssals despawned) is the creatures' own evade and respawn.
struct PortMagtheridon : LocalBossAI {
    enum : uint32_t { kCleave=30619,kBerserk=27680,kNovaCarried=30613,kCollapseCarried=36449,kDebrisCarried=30631,kChanneler=17256 };
    enum : uint8_t { kSayTaunt=0,kSayFree=1,kSaySlay=2,kSayPhase3=4,kSayDeath=5,kEmoteBegin=6,kEmoteNearly=7,kEmoteFree=8,kEmoteNova=9 };
    enum : uint32_t { evNearly=1,evFree=2,evCombat=3,evCleave=4,evQuake=5,evNova=6,evBerserk=7,evCollapse=8,evCollapseDamage=9,evDebris=10,evQuakeEnd=11 };
    bool started=false,released=false,phase3=false,quake=false;uint32_t tauntMs=90000,novaMs=0,novaTicks=0;
    std::vector<std::tuple<float,float,float,uint32_t>> debris;
    using LocalBossAI::LocalBossAI;
    void cage(bool on) {
        setUnitFlag(kLocalUnitFlagNotSelectable,on);setUnitFlag(kLocalUnitFlagImmuneToPc,on);
        setReactState(on?0:2);setCombatMovement(!on);if(on)stopMoving();
    }
    void reset() override {
        LocalBossAI::reset();started=released=phase3=quake=false;tauntMs=90000;novaMs=novaTicks=0;debris.clear();cage(true);
        scheduleHealthCheck({30},[this]{
            phase3=true;talk(kSayPhase3);stopMoving();setCombatMovement(false);
            events.delayEvents(18000);events.schedule(evCollapse,8000);events.schedule(evCollapseDamage,15000);
        });
    }
    void justEngagedWith(uint64_t) override {} // ImmuneToPC: the encounter starts with the channelers (DATA_CHANNELER_COMBAT)
    void start() {
        started=true;LocalBossAI::justEngagedWith(0);doZoneInCombat();talk(kEmoteBegin);
        events.schedule(evNearly,60000);events.schedule(evFree,120000);events.schedule(evCombat,123000);
    }
    void release() {
        if(released)return;
        released=true;talk(kEmoteFree);talk(kSayFree);
        events.cancel(evNearly);events.cancel(evFree);events.cancel(evCombat);events.schedule(evCombat,3000);
    }
    void combat() {
        resetAllThreat();cage(false);
        events.schedule(evCleave,9000);events.schedule(evQuake,28300);events.schedule(evNova,55650);events.schedule(evBerserk,22u*60u*1000u);
    }
    void killedUnit(uint64_t) override {talk(kSaySlay);}
    void justDied(uint64_t killer) override {talk(kSayDeath);LocalBossAI::justDied(killer);}
    uint32_t inRoom(uint32_t spell,uint32_t lo,uint32_t hi) {return osony::carriedDamageAround(*this,me().x,me().y,me().z,60.f,spell,spell==kNovaCarried?4:1,lo,hi);}
    void updateAI(uint32_t diff) override {
        if(!started) {
            if(tauntMs<=diff){tauntMs=90000;talk(kSayTaunt);}else tauntMs-=diff;
            for(auto* c:creaturesWithEntry(kChanneler))if(osony::alive(c)&&creatureEngaged(*c)){start();break;}
            return;
        }
        if(!released&&bossState(0)==kLocalBossInProgress) {
            const auto channelers=creaturesWithEntry(kChanneler);
            if(std::none_of(channelers.begin(),channelers.end(),[](const LocalRealmNpc* c){return osony::alive(c);}))release();
        }
        for(auto it=debris.begin();it!=debris.end();) {
            auto& [x,y,z,ms]=*it;
            if(ms>diff){ms-=diff;++it;continue;}
            osony::carriedDamageAround(*this,x,y,z,6.f,kDebrisCarried,1,87500,112500);it=debris.erase(it);
        }
        if(novaMs) {
            if(novaMs<=diff){novaMs=2000;inRoom(kNovaCarried,2188,2812);if(++novaTicks>=5){novaMs=0;setCombatMovement(!phase3);}}
            else novaMs-=diff;
        }
        events.update(diff);
        while(const uint32_t e=events.execute()) {
            switch(e) {
                case evNearly:talk(kEmoteNearly);break;
                case evFree:talk(kEmoteFree);talk(kSayFree);released=true;break;
                case evCombat:combat();break;
                case evCleave:doCastVictim(kCleave);events.schedule(evCleave,urand(1200,16300));break;
                case evQuake:quake=true;stopMoving();setCombatMovement(false);events.delayEvents(6999);events.schedule(evQuakeEnd,7000);events.schedule(evQuake,urand(56300,64300));break;
                case evQuakeEnd:quake=false;setCombatMovement(true);break;
                case evNova:talk(kEmoteNova);novaMs=2000;novaTicks=0;stopMoving();setCombatMovement(false);events.delayEvents(10000);events.schedule(evNova,urand(54350,55400));break;
                case evBerserk:doCastSelf(kBerserk,true);break;
                case evCollapse:break; // DATA_COLLAPSE: the columns are not ported
                case evCollapseDamage:inRoom(kCollapseCarried,5250,6750);phase3=false;setCombatMovement(true);events.schedule(evDebris,20000);break;
                case evDebris:
                    if(const uint64_t t=selectTarget(Select::Random,0,0.f,true))if(auto* p=playerUnit(t))debris.emplace_back(p->x,p->y,p->z,5000);
                    events.schedule(evDebris,20000);break;
                default:break;
            }
        }
        if(!updateVictim()||!released||phase3||quake||novaMs)return;
        doMeleeAttackIfReady();
    }
};
