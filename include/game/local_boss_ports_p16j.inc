// boss ports, AzerothCore 4e80596: the Kologarn Pit Kill Bunny (Ulduar), Ayamiss the Hunter with the Hive'Zara Larva
// and Swarmer (Ruins of Ahn'Qiraj) and Prince Tenris Mirkblood with the Sanguine Spirit (Karazhan). The encounter states and
// doors are the generated instance tables; timings are normal mode (the heroic-only branches are not run).
//
// Spells the generator refuses are carried by the ports, each named where it is (osony::carriedDamage: the spell's school and
// its Spell.dbc base points and die sides), with no aura, stun, knockback or visual of its own.

// ================================================================ Ulduar

// port 33742 boss_kologarn_pit_kill_bunny Northrend/Ulduar/Ulduar/boss_kologarn.cpp
// the Kologarn Pit Kill Bunny (NullCreatureAI): every second each living character of its instance inside the pit
// (pitKillBoundary: x 1782..1832, y -56..8, z 400..439) is killed (Player::KillSelf).
// Deviations: the kill is the pit's damage of the character's whole health shown as nothing (no spell id; KillSelf has none);
// the game-master exception has no counterpart.
struct PortKologarnPitKillBunny : LocalCreatureAI {
    uint32_t checkMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {checkMs=0;}
    void updateAI(uint32_t diff) override {
        if(checkMs>diff){checkMs-=diff;return;}
        checkMs=1000;
        for(auto* p:osony::instancePlayers(*this))
            if(p->x>=1782.f&&p->x<=1832.f&&p->y>=-56.f&&p->y<=8.f&&p->z>=400.f&&p->z<=439.f)
                g.soloUnscaledHit([&]{osony::carriedDamage(*this,*p,0,1,p->health+p->maxHealth,p->health+p->maxHealth);}); /* Solo-Balance: a share of health or an already scaled amount, never scaled again */
    }
};

// ================================================================ Ruins of Ahn'Qiraj

// port 15369 boss_ayamiss Kalimdor/RuinsOfAhnQiraj/boss_ayamiss.cpp
// Ayamiss the Hunter. Reset: no combat movement, aggressive. JustEngagedWith: she flies to her air spot (and roots
// there); Stinger Spray at 20-30 s (15-20 s), Poison Stinger at her victim at 5 s (2-3 s, the air group), a Hive'Zara Swarmer
// every 2.4 or 3.6 s from 5 s (once 28 are out, Swarmer Swarm: every swarmer attacks a random character), Paralyze at a random
// character at 15-28 s (the same interval again) with a Hive'Zara Larva that walks to the altar and feeds on the paralyzed
// character. At 70 %: passive, the threat list reset, the air group cancelled, she comes down; landed, combat movement and 1 s
// later aggressive again, Lash at her victim at 5-8 s (8-15 s), Thrash at 16 s (16 s). At 20 %: Frenzy with her emote.
// Deviations:
//  * The swarmer summon 25708 summons 15546 directly 10-25 yd around her; its teleport trigger 25830 and the loop paths
//    (spell_ayamiss_swarmer_teleport_trigger / _start_loop / spell_gen_ayamiss_swarmer_loop) are not run: the swarmers wait,
//    passive, where they appear.
//  * The larva summons 26538 / 26539 summon 15555 directly 20 yd from the altar.
//  * Poison Stinger 25748 (refused) is carried: 875-1125 nature at her victim (its poison periodic is not applied).
//  * Swarmer Swarm 25844 is carried as the swarm itself (its DUMMY only calls DoAction(ACTION_SWARMER_SWARM)).
struct PortAyamiss : LocalBossAI {
    enum : uint32_t { kStingerSpray=25749,kPoisonStingerCarried=25748,kParalyze=25725,kFrenzy=8269,kLash=25852,kThrash=3391,
                      kSwarmer=15546,kLarva=15555 };
    enum : uint8_t { kEmoteFrenzy=0,kGroupAir=1 };
    enum : uint32_t { kPointAir=0,kPathDescent=153690 };
    static constexpr float kAirX=-9689.292f,kAirY=1547.912f,kAirZ=48.02729f;
    static constexpr float kAltarX=-9717.18f,kAltarY=1517.72f,kAltarZ=27.4677f;
    bool descending=false;std::vector<uint64_t> swarmers;uint64_t paralyzed=0;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        setCombatMovement(false);setReactState(2);swarmers.clear();paralyzed=0;descending=false;
        scheduleHealthCheck({70},[this]{
            setReactState(0);resetAllThreat();scheduler.cancelGroup(kGroupAir);descending=true;
            moveWaypoint(kPathDescent,false); // MoveWaypoint(me->GetEntry() * 10)
        });
        scheduleHealthCheck({20},[this]{doCastSelf(kFrenzy);talk(kEmoteFrenzy);});
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        movePoint(kPointAir,kAirX,kAirY,kAirZ);
        scheduler.schedule(20000,30000,[this](LocalTaskContext& c){doCastSelf(kStingerSpray);c.repeat(15000,20000);});
        scheduler.scheduleGroup(5000,kGroupAir,[this](LocalTaskContext& c){if(auto* v=playerUnit(me().targetGuid))osony::carriedDamage(*this,*v,kPoisonStingerCarried,8,875,1125);c.repeat(2000,3000);});
        scheduler.schedule(5000,[this](LocalTaskContext& c){
            const float a=float(urand(0,628))/100.f,r=float(urand(10,25));
            if(auto* s=summon(kSwarmer,me().x+r*std::cos(a),me().y+r*std::sin(a),me().z,me().orientation,kLocalSummonCorpse,0)){s->npcReactState=0;swarmers.push_back(s->guid);}
            if(swarmers.size()>=28)swarm();
            c.repeat(urand(0,1)?2400:3600);
        });
        scheduler.schedule(15000,28000,[this](LocalTaskContext& c){
            if(const uint64_t t=selectTarget(Select::Random,0,0.f,true)) {
                doCast(t,kParalyze,true);paralyzed=t;
                const float a=float(urand(0,628))/100.f;
                if(auto* l=summon(kLarva,kAltarX+20.f*std::cos(a),kAltarY+20.f*std::sin(a),kAltarZ,0.f,kLocalSummonCorpse,0))g.npcMovePoint(*l,2,kAltarX,kAltarY,kAltarZ);
            }
            c.repeat();
        });
    }
    void swarm() {
        for(const uint64_t id:swarmers)if(auto* s=creatureUnit(id);osony::alive(s))if(const uint64_t t=selectTarget(Select::Random)){s->npcReactState=2;attackStart(*s,t);}
        swarmers.clear();
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type==kLocalMotionPoint&&id==kPointAir&&!descending)stopMoving(); // UNIT_STATE_ROOT at the air spot
    }
    /// The path's last point (POINT_GROUND): landed.
    void pathEndReached(uint32_t path) override {
        if(path!=kPathDescent||!descending)return;
        descending=false;setCombatMovement(true);
        scheduler.schedule(1000,[this](LocalTaskContext&){setReactState(2);if(const uint64_t t=selectTarget(Select::MaxThreat))attackStart(me(),t);});
        scheduler.schedule(5000,8000,[this](LocalTaskContext& c){doCastVictim(kLash);c.repeat(8000,15000);});
        scheduler.schedule(16000,[this](LocalTaskContext& c){doCastSelf(kThrash);c.repeat();});
    }
};

// port 15555 npc_hive_zara_larva Kalimdor/RuinsOfAhnQiraj/boss_ayamiss.cpp
// the Hive'Zara Larva: passive; reaching the altar (POINT_PARALYZE) it casts Feed at the character Ayamiss paralyzed.
// Deviations: Feed 25721 (an instakill plus a summon, refused) is carried as the paralyzed character killed and the larva's
// own death (its EFFECT_2 INSTAKILL at the caster), each with its SMSG_SPELLINSTAKILLLOG (P20); its summon is not made.
struct PortHiveZaraLarva : LocalCreatureAI {
    enum : uint32_t { kFeedCarried=25721,kAyamiss=15369 };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(0);}
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||id!=2)return;
        auto* boss=findNearestCreature(kAyamiss,200.f);
        if(!boss)return;
        // P20 Feed's EFFECT_0 INSTAKILL at the character and EFFECT_2 INSTAKILL at its caster (the larva): each its
        // SMSG_SPELLINSTAKILLLOG (larva, victim, 25721), the character's death, then the larva's own.
        if(auto* ai=dynamic_cast<PortAyamiss*>(g.creatureAI(*boss));ai&&ai->paralyzed)if(auto* p=playerUnit(ai->paralyzed);p&&!p->dead) {
            if(g.instakillLog(*p,me().guid,kFeedCarried,me()))g.soloUnscaledHit([&]{osony::carriedDamage(*this,*p,kFeedCarried,1,p->health+p->maxHealth,p->health+p->maxHealth);}); /* Solo-Balance: a share of health or an already scaled amount, never scaled again */
            if(!me().dead&&me().health){g.setNotice(kLocalNoticeInstakillLog,me().guid,me().guid,kFeedCarried,me());g.npcKillSelf(me(),players());}
        }
    }
};

// port 15546 npc_hive_zara_swarmer Kalimdor/RuinsOfAhnQiraj/boss_ayamiss.cpp
// the Hive'Zara Swarmer: waits passive until Ayamiss' Swarmer Swarm sets it on a character.
// Deviations: its flight loops (the path ends' Start Loop and the three loop paths) are not run; it stays where it appears.
struct PortHiveZaraSwarmer : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void updateAI(uint32_t) override {if(!updateVictim())return;doMeleeAttackIfReady();}
};

// ================================================================ Karazhan

// port 28194 boss_tenris_mirkblood EasternKingdoms/Karazhan/boss_tenris_mirkblood.cpp
// Prince Tenris Mirkblood. Reset: immune to characters. At 50 %: his summon line and the Sanguine Spirit burst; at 45 %
// Blood Tap at 10-15 s (15-40 s). JustEngagedWith: Blood Mirror at 1-5 s (20-50 s), Dash Gash at 30 s (15-40 s), the short
// spirit burst at 6-15 s (6-15 s). A killed unit gets a Sanguine Spirit; killing the mirrored character ends the mirror. While
// the mirror lasts every hit on him is dealt again to the mirrored character (Blood Mirror Damage 50846, the same amount).
// Evade: attackable again.
// Deviations:
//  * Becoming attackable (at_karazhan_mirkblood_entrance / go_blood_drenched_door) is the first character within 25 yd of him;
//    his approach line (at_karazhan_mirkblood_approach) is said then too.
//  * Blood Mirror (the target picker 50883, the transition visual and the two mirror auras) is carried: a random character
//    (his victim when alone) is the mirror target for 12 s; the damage copy is shown as 50846.
//  * The Sanguine Spirit bursts 51208 / 51280 / 51205 summon 28232 directly (four, two and one) within 15 yd.
//  * Dash Gash 50923 (and its return to the tank) is carried as a Blood Swoop 50922 hit (its 1075 shadow) at a random
//    character; his charge is not shown.
//  * Blood Tap 51135 is cast.
struct PortTenrisMirkblood : LocalBossAI {
    enum : uint32_t { kBloodTap=51135,kBloodSwoop=50922,kMirrorDamage=50846,kSpirit=28232 };
    enum : uint8_t { kSayApproach=0,kSayAggro=1,kSaySummon=2 };
    bool opened=false;uint64_t mirrorTarget=0;uint32_t mirrorMs=0;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        if(!opened)setUnitFlag(kLocalUnitFlagImmuneToPc,true);
        mirrorTarget=0;mirrorMs=0;
        scheduleHealthCheck({50},[this]{talk(kSaySummon);spirits(4);});
        scheduleHealthCheck({45},[this]{scheduleTimedEvent(10000,15000,[this]{doCastAOE(kBloodTap);},15000,40000);});
    }
    void spirits(uint32_t n) {
        for(uint32_t i=0;i<n;++i){const float a=float(urand(0,628))/100.f,r=float(urand(3,15));summon(kSpirit,me().x+r*std::cos(a),me().y+r*std::sin(a),me().z,me().orientation,kLocalSummonTimed,40000);}
    }
    void moveInLineOfSight(uint64_t who) override {
        if(opened||!playerUnit(who))return;
        const auto* p=playerUnit(who);
        if(distance2(p->x,p->y,p->z,me().x,me().y,me().z)>25.f*25.f)return;
        opened=true;talk(kSayApproach,who);setUnitFlag(kLocalUnitFlagImmuneToPc,false);
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        talk(kSayAggro);
        scheduleTimedEvent(1000,5000,[this]{
            uint64_t t=selectTarget(Select::Random,0,0.f,true,false);if(!t)t=me().targetGuid;
            if(t){mirrorTarget=t;mirrorMs=12000;}
        },20000,50000);
        scheduleTimedEvent(30000,30000,[this]{
            if(const uint64_t t=selectTarget(Select::Random,0,0.f,true))if(auto* p=playerUnit(t)){osony::carriedDamage(*this,*p,kBloodSwoop,32,1075,1075);}
        },15000,40000);
        scheduleTimedEvent(6000,15000,[this]{spirits(2);},6000,15000);
    }
    void killedUnit(uint64_t victim) override {
        if(auto* p=playerUnit(victim))summon(kSpirit,p->x,p->y,p->z,0.f,kLocalSummonTimed,40000);
        if(victim==mirrorTarget){mirrorTarget=0;mirrorMs=0;}
    }
    void damageTaken(uint64_t a,uint32_t& damage) override {
        LocalBossAI::damageTaken(a,damage);
        if(!mirrorTarget||!damage)return;
        if(auto* p=playerUnit(mirrorTarget);p&&!p->dead)osony::carriedDamage(*this,*p,kMirrorDamage,32,damage,damage);
    }
    void enterEvadeMode() override {LocalBossAI::enterEvadeMode();setUnitFlag(kLocalUnitFlagImmuneToPc,false);}
    void updateAI(uint32_t diff) override {
        if(mirrorMs){if(mirrorMs>diff)mirrorMs-=diff;else{mirrorMs=0;mirrorTarget=0;}}
        LocalBossAI::updateAI(diff);
    }
};

// port 28232 npc_sanguine_spirit EasternKingdoms/Karazhan/boss_tenris_mirkblood.cpp
// the Sanguine Spirit: immune to all schools, passive; after 3 s aggressive and in combat with the zone; despawns after
// 30 s.
// Deviations: its pre-auras 51282 / 51283 (visuals) and the Sanguine Spirit aura 50993 are not cast.
struct PortSanguineSpirit : LocalCreatureAI {
    uint32_t ageMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {ageMs=0;setReactState(0);applySchoolImmunity(127,true);}
    void updateAI(uint32_t diff) override {
        const uint32_t before=ageMs;ageMs+=diff;
        if(before<3000&&ageMs>=3000){setReactState(2);setInCombatWithZone();}
        if(before<30000&&ageMs>=30000){despawnOrUnsummon(me());return;}
        if(!updateVictim())return;
        doMeleeAttackIfReady();
    }
};

// ================================================================ Utgarde Pinnacle

// port 26693 boss_skadi Northrend/UtgardeKeep/UtgardePinnacle/boss_skadi.cpp
// Skadi the Ruthless (ScriptedAI, DATA_SKADI_THE_RUTHLESS). Reset: passive, selectable, attackable; Grauf summoned at
// his spot when he isn't there. JustEngagedWith (ACTION_START_ENCOUNTER): his aggro line, not selectable, the first wave (ten
// Ymirjar Warriors, a Witch Doctor and two Harpooners from the gate to their posts), IN_PROGRESS, the gauntlet mobs (two at a
// time from the summon rotation of spell_summon_gauntlet_mobs_periodic, down the corridor path 2669000), Grauf takes off at 2 s,
// the reset check every 6 s. ACTION_DRAKE_BREATH: his breath line. Grauf's death (ACTION_PHASE2): his drake-death line, he
// lands, the gauntlet stops, selectable, attackable, aggressive; Crush at his victim at 8 s (8 s), Poisoned Spear at a random
// character at 11 s (10 s), Whirlwind at 23 s (15-20 s, every other event delayed 10 s). Death: his line, DONE (the door is the
// generated instance tables). A slay line on characters.
// Deviations:
//  * He isn't seated on Grauf (EnterVehicleUnattackable): he is hidden while Grauf flies and put down at Grauf's spot at 104.8
//    when Grauf dies (Skadi Teleport 61790's own destination is not used).
//  * The gauntlet summoner (the world trigger's periodic dummy 59275 and the six summon spells 48631-48636) is carried: every
//    10 s (an estimate of 59275's period) the next two entries of the rotation appear at the gate and walk path 2669000.
//  * The reset check (the reset trigger's 49308 counting characters with Gauntlet Effect 47547) is: no living character of
//    the instance within 200 yd of him - he evades.
//  * Whirlwind 50228 (a periodic trigger, refused) is carried: five ticks 2 s apart of its 50229 damage (4713-5287) at the
//    characters within 8 yd (the period and radius are estimates).
//  * Poisoned Spear 50255 (its script makes the target cast the periodic 50258) is carried as its direct 4713-5287 hit.
//  * 4.1895 the heroic Lodi Dodi timer starts with the gauntlet (DoStartTimedAchievement).
struct PortSkadi : LocalBossAI {
    enum : uint32_t { kCrush=50234,kPoisonedSpearCarried=50255,kWhirlwindDamage=50229,kGrauf=26893,kWarrior=26690,kWitchDoctor=26691,
                      kHarpooner=26692,kPathGauntlet=2669000 };
    enum : uint8_t { kSayAggro=0,kSayKill=1,kSayDeath=3,kSayDrakeDeath=5,kSayDrakeBreath=6 };
    enum : int32_t { kActionStart=1,kActionDrakeBreath=2,kActionPhase2=3 };
    static constexpr float kGraufX=341.741f,kGraufY=-516.955f,kGraufZ=104.670f,kGraufO=3.12414f;
    static constexpr float kSpawnX=477.581f,kSpawnY=-484.559f,kSpawnZ=104.822f,kSpawnO=4.67748f;
    static constexpr float kFirstWave[13][3]={{458.532f,-516.254f,104.617f},{429.424f,-517.562f,104.894f},{394.496f,-514.614f,104.724f},
        {362.286f,-515.877f,104.754f},{333.537f,-514.794f,104.478f},{457.611f,-508.836f,104.401f},{427.403f,-510.772f,104.880f},
        {392.511f,-507.943f,104.743f},{362.951f,-508.412f,104.722f},{333.536f,-506.081f,104.426f},{478.310f,-511.049f,104.724f},
        {482.250f,-514.127f,104.723f},{481.388f,-507.109f,104.724f}};
    bool started=false,flying=false;uint32_t rotation=0,gauntletMs=0,resetMs=0,graufMs=0,whirlTicks=0,whirlMs=0;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        started=false;flying=false;rotation=0;gauntletMs=0;resetMs=0;graufMs=0;whirlTicks=0;whirlMs=0;
        setReactState(0);setVisible(true);setUnitFlag(kLocalUnitFlagNotSelectable,false);setUnitFlag(kLocalUnitFlagImmuneToPc,false);
        if(!findNearestCreature(kGrauf,300.f))summon(kGrauf,kGraufX,kGraufY,kGraufZ,kGraufO,kLocalSummonManual,0);
    }
    void wave(uint32_t entry,const float* to) {
        if(auto* m=summon(entry,kSpawnX,kSpawnY,kSpawnZ,kSpawnO,kLocalSummonCorpseTimed,5000))g.npcMovePoint(*m,0,to[0],to[1],to[2]);
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        doAction(kActionStart);
    }
    void doAction(int32_t action) override {
        if(action==kActionStart) {
            if(started)return;
            started=true;flying=true;talk(kSayAggro);setUnitFlag(kLocalUnitFlagNotSelectable,true);
            setInstanceCriteria(7595,0,false); // 4.1895 the encounter (re)starts: DATA_SKADI_ACHIEVEMENT false
            if(isHeroic())startTimedAchievement(17726); // 4.1895 IsHeroic(): DoStartTimedAchievement(EVENT, ACHIEV_TIMED_LODI_DODI)
            for(int i=0;i<10;++i)wave(kWarrior,kFirstWave[i]);
            wave(kWitchDoctor,kFirstWave[10]);wave(kHarpooner,kFirstWave[11]);wave(kHarpooner,kFirstWave[12]);
            gauntletMs=10000;graufMs=2000;resetMs=6000;
        } else if(action==kActionDrakeBreath) talk(kSayDrakeBreath);
        else if(action==kActionPhase2) {
            talk(kSayDrakeDeath);flying=false;gauntletMs=0;
            if(auto* gr=findNearestCreature(kGrauf,400.f,false))nearTeleportTo(gr->x,gr->y,104.8f,me().orientation);
            setVisible(true);setUnitFlag(kLocalUnitFlagNotSelectable,false);setUnitFlag(kLocalUnitFlagImmuneToPc,false);setReactState(2);
            events.schedule(1,8000);events.schedule(2,11000);events.schedule(3,23000);
            if(const uint64_t t=selectTarget(Select::MaxThreat))attackStart(me(),t);
        }
    }
    void gauntletSpawn() {
        // spell_summon_gauntlet_mobs_periodic's rotation (E warrior, W harpooner, W warrior, E harpooner, W warrior, E witch
        // doctor, E warrior, W witch doctor): two at a time, or the next two after skipping two.
        static constexpr uint32_t kRot[8]={kWarrior,kHarpooner,kWarrior,kHarpooner,kWarrior,kWitchDoctor,kWarrior,kWitchDoctor};
        if(urand(0,1))rotation=(rotation+2)%8;
        for(int i=0;i<2;++i){
            if(auto* m=summon(kRot[rotation],kSpawnX,kSpawnY,kSpawnZ,kSpawnO,kLocalSummonCorpseTimed,5000))g.npcPatrolStart(*m,kPathGauntlet,false,0);
            rotation=(rotation+1)%8;
        }
    }
    void killedUnit(uint64_t victim) override {if(playerUnit(victim))talk(kSayKill);}
    void justDied(uint64_t killer) override {LocalBossAI::justDied(killer);talk(kSayDeath);}
    void updateAI(uint32_t diff) override {
        if(flying) {
            if(graufMs){if(graufMs>diff)graufMs-=diff;else{graufMs=0;
                if(auto* gr=findNearestCreature(kGrauf,300.f)){setVisible(false);if(auto* ai=g.creatureAI(*gr))ai->doAction(kActionStart);}
                else{enterEvadeMode();return;}}}
            if(gauntletMs){if(gauntletMs>diff)gauntletMs-=diff;else{gauntletMs=10000;gauntletSpawn();}}
            if(resetMs>diff)resetMs-=diff;
            else {
                resetMs=6000;
                const auto list=osony::instancePlayers(*this);
                const bool any=std::any_of(list.begin(),list.end(),[&](auto* p){return distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=200.f*200.f;});
                if(!any){enterEvadeMode();return;}
            }
            return;
        }
        if(!updateVictim())return;
        if(whirlTicks){if(whirlMs>diff)whirlMs-=diff;else{whirlMs=2000;--whirlTicks;osony::carriedDamageAround(*this,me().x,me().y,me().z,8.f,kWhirlwindDamage,1,4713,5287);}}
        events.update(diff);
        if(casting())return;
        while(const uint32_t e=events.execute()) {
            switch(e) {
                case 1:doCastVictim(kCrush);events.schedule(1,8000);break;
                case 2:if(auto* p=playerUnit(selectTarget(Select::Random,0,0.f,true)))osony::carriedDamage(*this,*p,kPoisonedSpearCarried,1,4713,5287);events.schedule(2,10000);break;
                case 3:whirlTicks=5;whirlMs=0;events.schedule(3,urand(15000,20000));events.delayEvents(10000);break;
                default:break;
            }
        }
        doMeleeAttackIfReady();
    }
    void enterEvadeMode() override {despawnSummons();setVisible(true);LocalBossAI::enterEvadeMode();}
};

// port 26893 boss_skadi_grauf Northrend/UtgardeKeep/UtgardePinnacle/boss_skadi.cpp
// Grauf (VehicleAI). Reset: passive. ACTION_START_ENCOUNTER: the initial flight (path 2689300). At a path's end: after a
// side run - facing that side, his deep breath emote, 2 s later the breath run (path 2689302 left / 2689301 right) with Freezing
// Cloud for 10 s and Skadi's breath line; otherwise (the breach) - facing the breach, his in-range emote and 10 s later off to a
// random side (path 2689304 left / 2689303 right). Death: Skadi lands (ACTION_PHASE2); despawn after 6 s.
// Deviations:
//  * The Freezing Cloud periodics 47590 / 47592 and their area spells (47574 / 47594 with spell_freezing_cloud_area_*) are
//    carried: each second of the 10 s run, Freezing Cloud 47579's damage at the characters on that side of the hall (y above /
//    below -511) within 10 yd of his ground track.
//  * A harpoon (go_harpoon_launcher, Launch Harpoon 48642 with spell_skadi_launch_harpoon) hits him for 35 % of his maximum
//    health when he is within 100 yd of the launcher (the cone and its target filter are not kept).
struct PortGrauf : LocalCreatureAI {
    enum : uint32_t { kPathInitial=2689300,kPathRight=2689301,kPathLeft=2689302,kPathBreachRight=2689303,kPathBreachLeft=2689304,
                      kFreezingCloudCarried=47579,kSkadi=26693 };
    enum : uint8_t { kEmoteDeepBreath=0,kEmoteOnRange=1 };
    bool toSide=false,left=true,passFreshStart=false;uint32_t leaveMs=0,breathMs=0,cloudMs=0,cloudTicks=0,despawnMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(0);toSide=false;passFreshStart=false;leaveMs=0;breathMs=0;cloudMs=0;cloudTicks=0;despawnMs=0;}
    void doAction(int32_t action) override {if(action==1)moveWaypoint(kPathInitial,false);}
    void pathEndReached(uint32_t) override {
        if(toSide) {
            toSide=false;setFacing(left?3.228859f:3.124139f);talk(kEmoteDeepBreath);breathMs=2000;
        } else {setFacing(2.670354f);talk(kEmoteOnRange);leaveMs=10000;}
    }
    LocalCreatureAI* skadiAI() {auto* s=findNearestCreature(kSkadi,400.f);return s?g.creatureAI(*s):nullptr;}
    void updateAI(uint32_t diff) override {
        if(despawnMs){if(despawnMs>diff)despawnMs-=diff;else{despawnMs=0;despawnOrUnsummon(me());}return;}
        if(leaveMs){if(leaveMs>diff)leaveMs-=diff;else{leaveMs=0;left=urand(0,1)==0;toSide=true;moveWaypoint(left?kPathBreachLeft:kPathBreachRight,false);}}
        if(breathMs){if(breathMs>diff)breathMs-=diff;else{breathMs=0;passFreshStart=me().health>=me().maxHealth; // 4.1895 EVENT_GRAUF_BREATH_START: IsFullHealth
            moveWaypoint(left?kPathLeft:kPathRight,false);cloudTicks=10;cloudMs=1000;if(auto* s=skadiAI())s->doAction(2);}}
        if(cloudTicks) {
            if(cloudMs>diff)cloudMs-=diff;
            else {
                cloudMs=1000;--cloudTicks;
                for(auto* p:osony::instancePlayers(*this)) {
                    if(left?p->y<-511.f:p->y>-511.f)continue;
                    if((p->x-me().x)*(p->x-me().x)+(p->y-me().y)*(p->y-me().y)<=10.f*10.f)osony::carriedDamage(*this,*p,kFreezingCloudCarried,16,1000,1000);
                }
            }
        }
    }
    void justDied(uint64_t) override {
        if(auto* s=skadiAI())s->doAction(3);
        if(passFreshStart)setInstanceCriteria(7595,0,true); // 4.1895 DATA_SKADI_ACHIEVEMENT true (My Girl Loves to Skadi All the Time)
        despawnMs=6000;
    }
};

/// 4.1643 a Harpoon Launcher of Skadi's gauntlet (go_harpoon_launcher's Launch Harpoon 48642, spell_skadi_launch_harpoon):
/// Grauf within 100 yd of the launcher takes 35 % of his maximum health.
bool skadiHarpoonUsed(LocalRealmPlayer& p,LocalTransientObject& o,const std::vector<LocalRealmPlayer*>& players,std::string& result) {
    result="Harpoon Launcher";
    for(auto& m:npcs)if(m.entry==26893u&&m.mapId==o.mapId&&m.instanceId==o.instanceId&&!m.dead&&!m.npcUnsummoned&&
                        distance2(m.x,m.y,m.z,o.x,o.y,o.z)<=100.f*100.f) {
        damageNpc(m,p,uint32_t(uint64_t(m.maxHealth)*35/100),players,true,48642);
        break;
    }
    LOG_INFO("[LOCAL_BOSS] Skadi harpoon player=",p.guid," launcher=",o.guid);
    return true;
}

// ================================================================ Ulduar helpers

// port 32892 boss_thorim_pillar Northrend/Ulduar/Ulduar/boss_thorim.cpp
// port 33378 boss_thorim_pillar Northrend/Ulduar/Ulduar/boss_thorim.cpp
// port 32892 / 33378 boss_thorim_pillar Northrend/Ulduar/Ulduar/boss_thorim.cpp
// the Thorim Event Bunny / Thunder Orb (NullCreatureAI): stunned and floating, reset every 10 s.
// Deviations: its spell hits (Charge Orb 62016 -> Lightning Pillar 62976, Lightning Pillar 62279 -> the orb's visual) are not
// run: Thorim's port carries the pillar itself (4.1559), and the visuals have no counterpart.
struct PortThorimPillar : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(0);setUnitFlag(kLocalUnitFlagStunned,true);}
    void updateAI(uint32_t) override {}
};

// ================================================================ Shadowfang Keep

// port 36296 boss_apothecary_hummel EasternKingdoms/ShadowfangKeep/boss_apothecary_hummel.cpp
// Apothecary Hummel (BossAI, DATA_APOTHECARY_HUMMEL, Love is in the Air). Reset: friendly, summon group 1 (Baxter and
// Frye), gossip, selectable. Gossip menu 10847 option 0 (ACTION_START_EVENT): no gossip; his three intro lines at 0 / 4 / 8 s,
// immune to characters and hostile, Baxter and Frye walk to their tables; at 12 s attackable and in combat with the zone, then
// Baxter at 6 s (his call line), Frye at 14 s (her call line), Perfume Spray at his victim every 3.64 s, Summon Table and Chain
// Reaction at 15 s (25 s), his adds line at 15 s and the Crazed Apothecaries at 15 s (4-6 s); the Crown Apothecaries within
// 100 yd despawn. A lethal hit while Baxter or Frye lives leaves him at 1 health, feigning death and not selectable with his
// death line; when both are dead he dies (Quiet Suicide). Death: DONE.
// Deviations:
//  * The quest reward start (OnQuestReward of You've Been Served 14488) has no hook here; the gossip starts the event.
//  * The Crazed Apothecaries (instance SetData DATA_SPAWN_VALENTINE_ADDS: each generator 36212 casts Summon Valentine Add
//    68610) are summoned directly: a Crazed Apothecary 36568 at each generator within 100 yd.
//  * Permanent Feign Death 29266 is his own 1-health state (not selectable, passive); Quiet Suicide 3617 is his death.
//  * Perfume Spray 68607 (a dummy plus a periodic, refused) is carried as one 3150-3850 nature hit at his victim.
//  * The LFG dungeon completion (FinishDungeon 288) has no counterpart.
struct PortApothecaryHummel : LocalBossAI {
    enum : uint32_t { kPerfumeSprayCarried=68607,kSummonTable=69218,kChainReaction=68821,kFrye=36272,kBaxter=36565,kCrown=36885,
                      kGenerator=36212,kCrazed=36568,kMenu=10847,kNpcFlagGossip=1 };
    enum : uint8_t { kSayIntro0=0,kSayIntro1=1,kSayIntro2=2,kSayCallBaxter=3,kSayCallFrye=4,kSayDeath=5,kSaySummonAdds=6 };
    enum : int32_t { kActionStartEvent=1,kActionStartFight=2 };
    uint8_t phase=0,deadCount=0;bool feigned=false;
    using LocalBossAI::LocalBossAI;
    void gossip(bool on){setNpcFlags(on?(g.npcEffectiveFlags(me())|kNpcFlagGossip):(g.npcEffectiveFlags(me())&~kNpcFlagGossip));}
    void reset() override {
        LocalBossAI::reset();
        phase=0;deadCount=0;feigned=false;
        setFaction(35);summonCreatureGroup(1);gossip(true);setUnitFlag(kLocalUnitFlagNotSelectable,false);
    }
    void gossipSelect(uint64_t player,uint32_t menu,uint32_t option) override {
        if(menu!=kMenu||option!=0)return;
        gossip(false);if(auto* p=playerUnit(player))g.gossipClose(*p);doAction(kActionStartEvent);
    }
    void forSummons(uint32_t entry_,const std::function<void(LocalRealmNpc&,LocalCreatureAI*)>& fn) {
        for(const uint64_t id:summons)if(auto* m=creatureUnit(id);osony::alive(m)&&m->entry==entry_)fn(*m,g.creatureAI(*m));
    }
    void doAction(int32_t action) override {
        if(action!=kActionStartEvent||phase!=0)return;
        phase=1;
        scheduler.schedule(1,[this](LocalTaskContext&){talk(kSayIntro0);});
        scheduler.schedule(4000,[this](LocalTaskContext&){talk(kSayIntro1);});
        scheduler.schedule(8000,[this](LocalTaskContext&){talk(kSayIntro2);});
        scheduler.schedule(12000,[this](LocalTaskContext& c){
            setUnitFlag(kLocalUnitFlagImmuneToPc,false);setUnitFlag(kLocalUnitFlagImmuneToNpc,false);phase=2;doZoneInCombat();
            c.schedule(6000,[this](LocalTaskContext&){talk(kSayCallBaxter);forSummons(kBaxter,[this](LocalRealmNpc& m,LocalCreatureAI* ai){if(ai)ai->doAction(kActionStartFight);doZoneInCombat(&m);});});
            c.schedule(14000,[this](LocalTaskContext&){talk(kSayCallFrye);forSummons(kFrye,[](LocalRealmNpc&,LocalCreatureAI* ai){if(ai)ai->doAction(kActionStartFight);});});
            // P15 spell_love_in_air_perfume_immune: Perfume Immune (the Perfume Neutralizer) makes the victim immune to the spray.
            c.schedule(3640,[this](LocalTaskContext& t){if(auto* v=playerUnit(me().targetGuid);v&&!localPlayerHasAura(*v,kLocalPerfumeImmune))osony::carriedDamage(*this,*v,kPerfumeSprayCarried,8,3150,3850);t.repeat(3640);});
            c.schedule(15000,[this](LocalTaskContext& t){doCastVictim(kSummonTable,true);doCastAOE(kChainReaction);t.repeat(25000);});
            c.schedule(15000,[this](LocalTaskContext&){talk(kSaySummonAdds);});
            c.schedule(15000,[this](LocalTaskContext& t){
                for(auto& m:g.npcs)if(m.entry==kGenerator&&m.mapId==me().mapId&&m.instanceId==me().instanceId&&!m.dead&&
                                       distance2(m.x,m.y,m.z,me().x,me().y,me().z)<=100.f*100.f)
                    summon(kCrazed,m.x,m.y,m.z,m.orientation,kLocalSummonCorpseTimed,5000);
                t.repeat(4000,6000);
            });
            for(auto& m:g.npcs)if(m.entry==kCrown&&m.mapId==me().mapId&&m.instanceId==me().instanceId&&osony::alive(&m)&&
                                   distance2(m.x,m.y,m.z,me().x,me().y,me().z)<=100.f*100.f)despawnOrUnsummon(m);
        });
        setUnitFlag(kLocalUnitFlagImmuneToPc,true);setFaction(14);
        for(const uint64_t id:summons)if(auto* m=creatureUnit(id);osony::alive(m))if(auto* ai=g.creatureAI(*m))ai->doAction(kActionStartEvent);
    }
    void damageTaken(uint64_t a,uint32_t& damage) override {
        LocalBossAI::damageTaken(a,damage);
        if(damage<me().health||deadCount>=2)return;
        damage=me().health-1;
        if(!feigned){feigned=true;setUnitFlag(kLocalUnitFlagNotSelectable,true);setReactState(0);stopMoving();talk(kSayDeath);}
    }
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {
        if(s.entry==kFrye||s.entry==kBaxter)++deadCount;
        if(feigned&&deadCount==2){me().health=1;g.npcKillSelf(me(),players());}
    }
    void justDied(uint64_t killer) override {
        if(!feigned)talk(kSayDeath);
        LocalBossAI::justDied(killer);
        setUnitFlag(kLocalUnitFlagNotSelectable,false);
    }
    void updateAI(uint32_t diff) override {
        if(feigned)return;
        if(!updateVictim()&&phase!=1)return;
        scheduler.update(diff);
        if(phase==2)doMeleeAttackIfReady();
    }
};

// port 36272 npc_apothecary_frye EasternKingdoms/ShadowfangKeep/boss_apothecary_hummel.cpp
// port 36565 npc_apothecary_baxter EasternKingdoms/ShadowfangKeep/boss_apothecary_hummel.cpp
// port 36272 npc_apothecary_frye, 36565 npc_apothecary_baxter EasternKingdoms/ShadowfangKeep/boss_apothecary_hummel.cpp
// Apothecary Frye / Baxter (npc_apothecary_genericAI). ACTION_START_EVENT: immune to characters, hostile, the walk to
// the table (her / his spot); ACTION_START_FIGHT: attackable and in combat with the zone. Baxter: Cologne Spray at his victim at
// 7 s (4 s), Summon Table and Chain Reaction at 12 s (25 s). Death: the death line.
// Deviations: the use-standing emote state at the table is not kept; Cologne Spray 68948 (refused) is carried as one 3150-3850
// nature hit at his victim.
struct PortApothecaryHelper : LocalCreatureAI {
    enum : uint32_t { kColognSprayCarried=68948,kSummonTable=69218,kChainReaction=68821,kBaxter=36565 };
    bool baxter=false;float tx=0.f,ty=0.f,tz=0.f;
    PortApothecaryHelper(Impl& o,const LocalRealmNpc& n):LocalCreatureAI(o,n){
        baxter=n.entry==kBaxter;
        if(baxter){tx=-221.4115f;ty=2206.825f;tz=79.93151f;}else{tx=-196.2483f;ty=2197.224f;tz=79.9315f;}
    }
    void reset() override {
        scheduler.cancelAll();
        if(baxter) {
            // P15 spell_love_in_air_perfume_immune: Cologne Immune (the Cologne Neutralizer) makes the victim immune to the spray.
            scheduler.schedule(7000,[this](LocalTaskContext& c){if(auto* v=playerUnit(me().targetGuid);v&&!localPlayerHasAura(*v,kLocalCologneImmune))osony::carriedDamage(*this,*v,kColognSprayCarried,8,3150,3850);c.repeat(4000);});
            scheduler.schedule(12000,[this](LocalTaskContext& c){doCastVictim(kSummonTable);doCastVictim(kChainReaction);c.repeat(25000);});
        }
    }
    void doAction(int32_t action) override {
        if(action==1){setUnitFlag(kLocalUnitFlagImmuneToPc,true);setFaction(14);movePoint(1,tx,ty,tz);}
        else if(action==2){setUnitFlag(kLocalUnitFlagImmuneToPc,false);setUnitFlag(kLocalUnitFlagImmuneToNpc,false);doZoneInCombat();}
    }
    void justDied(uint64_t) override {talk(0);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(!casting())scheduler.update(diff);
        doMeleeAttackIfReady();
    }
};
