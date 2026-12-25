// Sunwell Plateau part 2 boss ports (AzerothCore 4e80596, EasternKingdoms/SunwellPlateau): Felmyst with the Demonic
// Vapor and its trail, Lady Sacrolash and Grand Warlock Alythess. Included by local_creature_ai.inc (Impl scope). The
// instance's doors and boss states come from the generated instance tables (instance_sunwell_plateau's door and boss data);
// the instance's Load (Felmyst summoned again when Brutallus is done and Felmyst is not) is carried by Madrigosa's port.

static constexpr uint32_t kLocalSwpFelmyst=25038,kLocalSwpDemonicVapor=25265,kLocalSwpVaporTrail=25267,kLocalSwpUnyieldingDead=25268,
    kLocalSwpKalecFelmyst=24844,kLocalSwpWorldTriggerRight=25358,kLocalSwpSacrolash=25165,kLocalSwpAlythess=25166,
    kLocalSwpShadowImage=25214,kLocalSwpBlazeObject=187366;
static constexpr uint32_t kLocalSwpDataFelmyst=2,kLocalSwpDataEredarTwins=4;

/// 4.1536 a creature of an entry in the same instance (InstanceScript::GetCreature).
LocalRealmNpc* swpInstanceCreature(const LocalRealmNpc& around,uint32_t entry,bool alive=false) {
    for(auto& m:npcs)if(m.entry==entry&&m.mapId==around.mapId&&m.instanceId==around.instanceId&&!m.npcUnsummoned&&(!alive||!m.dead))return &m;
    return nullptr;
}

/// 4.1536 the Eredar Twins' touches on a character (spell_eredar_twins_apply_touch / spell_eredar_twins_handle_touch): Dark
/// Touched 45347 (from Sacrolash's shadow spells) and Flame Touched 45348 (from Alythess's fire spells), 180 s each; a touch
/// of the other kind removes the first and gives Dark Flame 45345 (3 s), during which no touch lands.
struct SwpTouch { uint32_t dark=0,flame=0,flameTick=2000,darkFlame=0; uint32_t instanceId=0; };
std::unordered_map<uint64_t,SwpTouch> swpTouches;
/// spell_eredar_twins_handle_touch's CheckCast for touch `flame` (true: Flame Touched) on character `p`.
void swpApplyTouch(LocalRealmPlayer& p,bool flame) {
    auto& t=swpTouches[p.guid];t.instanceId=p.instanceId;
    if(t.darkFlame)return;                                          // HasAura(SPELL_DARK_FLAME): SPELL_FAILED_DONT_REPORT
    uint32_t& other=flame?t.dark:t.flame;
    if(other){other=0;t.darkFlame=3000;return;}                     // the other touch off, Dark Flame on
    if(flame){if(!t.flame)t.flameTick=2000;t.flame=180000;}else t.dark=180000;
}

// ---------------------------------------------------------------- 4.1536 Sunwell Plateau: Felmyst

// port 25038 boss_felmyst EasternKingdoms/SunwellPlateau/boss_felmyst.cpp
/// 4.1536 boss_felmyst (BossAI, DATA_FELMYST). Summoned by Madrigosa's Summon Felblaze (45069) 60 s after Brutallus's death.
/// InitializeAI: passive; a freshly summoned Felmyst sleeps, immune to players, and after 3 s stands, after 7 s more her birth
/// line and lift-off, 1.5 s later attackable and flying her path 250380; otherwise she flies the path at once. Engaged:
/// Berserk 45078 with her line after 10 minutes; 1 s later she lands at the attacker's spot. Landing (POINT_GROUND): Noxious
/// Fumes 47002 on herself (once), 5 s later aggressive and chasing, and the ground abilities: Cleave every 7.5 s; Corrosion
/// with her breath line every 30-39 s from 13-30 s and Gas Nova every 18-43 s (not within 2 s of the take-off); Encapsulate
/// at a random enemy within 50 yd every 26-53 s (not within 9 s of the take-off); the take-off after 1 minute: her line,
/// everything cancelled, passive, invincible, flying 20 yd up. Take-off point: Summon Demonic Vapor (45391, one target) at 5 s
/// and 17 s, at 27 s the flight to the nearer side. Side point: 5 s later the third lane ends the air phase with the landing
/// at that side's landing spot, otherwise a random lane's start (top, middle, bottom of her side). Lane start: her breath
/// emote; 5 s later sixteen Strafe casts every 250 ms (each hit's Fog of Corruption 45582 on the character) while she flies
/// to the far end of the lane with Felmyst Speed Burst 45495; the lane's end: the burst off, 2 s later back to her side.
/// Slay line; death: her line, Kalecgos (24844) summoned at the top of the ledge and flying to the terrace.
/// Deviations (commented below):
///  * Noxious Fumes 47002 (APPLY_AREA_AURA_ENEMY: 1000 nature every 3 s within 100 yd) is refused - the port deals the tick
///    itself to each character within 100 yd every 3 s from her first landing until her death or reset.
///  * Encapsulate 45661 (the channel: 45665 on the target - Encapsulate's periodic 45662 every 1 s, 3500 arcane to the
///    target's allies within 20 yd, plus its levitate and root) is refused - the port deals 45662's damage around the target
///    every 1 s for 6 s; the target is neither lifted nor rooted.
///  * Summon Demonic Vapor (45391, CastCustomSpell MaxAffectedTargets 1: a random character's forced Summon Demonic Vapor
///    45392) is the port's summon of 25265 at a random character, who is then followed by it.
///  * Fog of Corruption 45582 and its charm (45717 / 45726, spell_felmyst_fog_of_corruption*: the fogged character fights
///    for her until the charm ends, then dies) are refused and not carried: a character cannot be charmed here.
///  * The take-off and landing are point moves (no disable-gravity flight, no lift-off/land emotes); the sleeping stand state
///    is not carried; TO_BE_DECIDED has no counterpart (the realm's unset state is NOT_STARTED): every Felmyst here is a
///    summon of Summon Felblaze and plays the intro; after an evade she flies her path again, passive.
struct PortFelmyst : LocalBossAI {
    enum : uint32_t { kBerserk=45078, kCleave=19983, kCorrosion=45866, kGasNova=45855, kStrafeTop=45585, kStrafeMiddle=45633,
                      kStrafeBottom=45635, kSpeedBurst=45495, kFumesTick=47002, kEncapsulate=45662 };
    enum : uint8_t { kYellBirth=0, kYellKill=1, kYellBreath=2, kYellTakeoff=3, kYellBerserk=4, kYellDeath=5, kEmoteBreath=6 };
    enum : uint32_t { kPointGround=1, kPointTakeoff=2, kPointAirUp=4, kPointLane=5, kPointBreathEnd=7 };
    static constexpr uint32_t kPath=250380;
    static constexpr float kLeftLanes[3][3]={{1494.745f,704.0001f,50.084652f},{1469.923f,703.23914f,50.08592f},{1446.5154f,701.5184f,50.085438f}};
    static constexpr float kRightLanes[3][3]={{1492.82f,515.668f,50.0833f},{1466.7322f,515.5953f,50.571518f},{1441.64f,520.52f,50.0833f}};
    static constexpr float kRightSide[3]={1458.5555f,502.1995f,59.899513f},kLeftSide[3]={1469.0642f,729.5854f,59.823853f};
    static constexpr float kLandingLeft[3]={1476.77f,665.094f,20.6423f},kLandingRight[3]={1469.93f,557.009f,22.631699f};
    struct Timer { uint32_t left; std::function<void()> fn; };
    std::vector<Timer> timers;        // Unit::m_Events (not cancelled by the scheduler's CancelAll)
    uint8_t lane=0,strafeCount=0;
    bool flying=true,fumes=false;
    uint32_t fumesTick=3000;
    uint64_t takeoffAt=0;             // the scheduler time of the GROUP_TAKEOFF task (GetNextGroupOccurrence)
    uint64_t encapsulated=0;uint32_t encapsulateLeft=0,encapsulateTick=0;
    using LocalBossAI::LocalBossAI;
    void after(uint32_t ms,std::function<void()> fn){timers.push_back({ms,std::move(fn)});}
    void initializeAI() override {
        reset();
        setReactState(0); // REACT_PASSIVE
        // GetBossState(DATA_FELMYST) == TO_BE_DECIDED: every Felmyst here is a fresh summon of Summon Felblaze (see deviations).
        setUnitFlag(kLocalUnitFlagImmuneToPc,true);
        after(3000,[this]{ // StartIntro: GROUP_START_INTRO at 3 s
            after(7000,[this]{talk(kYellBirth);});
            after(8500,[this]{setUnitFlag(kLocalUnitFlagImmuneToPc,false);moveWaypoint(kPath,true);});
        });
    }
    void reset() override {
        LocalBossAI::reset();
        lane=0;strafeCount=0;fumes=false;encapsulated=0;encapsulateLeft=0;
        setCombatMovement(false);
    }
    bool rightSide(){return findNearestCreature(kLocalSwpWorldTriggerRight,30.f)!=nullptr;}
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        after(10u*60000u,[this]{doCastSelf(kBerserk,true);talk(kYellBerserk);}); // ScheduleEnrageTimer (m_Events: survives CancelAll)
        stopMoving();
        float x,y,z;
        if(unitPosition(who,x,y,z))after(1000,[this,x,y,z]{movePoint(kPointGround,x,y,z);}); // MoveLand(POINT_GROUND, landPos)
    }
    uint64_t untilTakeoff(){return takeoffAt>scheduler.now()?takeoffAt-scheduler.now():0;}
    void scheduleGroundAbilities() {
        scheduleTimedEvent(7500,7500,[this]{doCastVictim(kCleave);},7500);
        scheduleTimedEvent(13000,30000,[this]{if(untilTakeoff()>2000){talk(kYellBreath);doCastVictim(kCorrosion);}},30000,39000);
        scheduleTimedEvent(18000,43000,[this]{if(untilTakeoff()>2000)doCastSelf(kGasNova);},18000,43000);
        scheduleTimedEvent(26000,53000,[this]{
            if(untilTakeoff()<=9000)return;
            // DoCastRandomTarget(SPELL_ENCAPSULATE_CHANNEL, 0, 50 yd): carried, see the deviations.
            if(const uint64_t t=selectTarget(Select::Random,0,50.f,true)){encapsulated=t;encapsulateLeft=6000;encapsulateTick=1000;}
        },26000,53000);
        takeoffAt=scheduler.now()+60000;
        scheduler.scheduleGroup(60000,1,[this](LocalTaskContext&){ // GROUP_TAKEOFF
            talk(kYellTakeoff);
            scheduler.cancelAll();
            setReactState(0);holdChase(true);setCombatMovement(false);stopMoving();
            flying=true;invincible=true;
            movePoint(kPointTakeoff,me().x,me().y,me().z+20.f);
        });
    }
    void summonVapor() {
        // CastCustomSpell(SPELL_SUMMON_DEMONIC_VAPOR, SPELLVALUE_MAX_TARGETS, 1): a random character's 45392.
        const uint64_t t=selectTarget(Select::Random,0,0.f,true);
        float x,y,z;
        if(!t||!unitPosition(t,x,y,z))return;
        if(auto* v=summon(kLocalSwpDemonicVapor,x,y,z,0.f,kLocalSummonTimed,10000)) // 45392: 10 s
            setDataOn(*v,0,uint32_t(t)),setDataOn(*v,1,uint32_t(t>>32));               // the vapor's summoner (MoveFollow)
    }
    void movementInform(uint32_t,uint32_t point) override {
        switch(point) {
            case kPointGround:
                fumes=true; // DoCastSelf(SPELL_NOXIOUS_FUMES) once
                stopMoving();flying=false;invincible=false;
                after(5000,[this]{setReactState(2);holdChase(false);setCombatMovement(true);moveChase();});
                scheduleGroundAbilities();
                break;
            case kPointTakeoff:
                after(5000,[this]{summonVapor();});
                after(17000,[this]{summonVapor();});
                scheduler.scheduleGroup(27000,2,[this](LocalTaskContext&){ // GROUP_BREATH
                    const float dl=distance2(me().x,me().y,me().z,kLeftSide[0],kLeftSide[1],kLeftSide[2]);
                    const float dr=distance2(me().x,me().y,me().z,kRightSide[0],kRightSide[1],kRightSide[2]);
                    const float* s=dl<dr?kLeftSide:kRightSide;
                    movePoint(kPointAirUp,s[0],s[1],s[2]);
                });
                break;
            case kPointAirUp:
                after(5000,[this]{
                    const bool right=rightSide();
                    if(strafeCount>=3){strafeCount=0;const float* l=right?kLandingRight:kLandingLeft;movePoint(kPointGround,l[0],l[1],l[2]);return;}
                    ++strafeCount;lane=uint8_t(urand(0,2));
                    const float* p=right?kRightLanes[lane]:kLeftLanes[lane];
                    movePoint(kPointLane,p[0],p[1],p[2]);
                });
                break;
            case kPointLane:
                talk(kEmoteBreath);
                after(5000,[this]{
                    const uint32_t strafe=lane==0?kStrafeTop:lane==1?kStrafeMiddle:kStrafeBottom;
                    for(uint32_t i=0;i<16;++i)after(i*250,[this,strafe]{doCastSelf(strafe,true);}); // CorruptTriggers
                });
                after(5000,[this]{
                    doCastSelf(kSpeedBurst,true);
                    const float* p=rightSide()?kLeftLanes[lane]:kRightLanes[lane];
                    movePoint(kPointBreathEnd,p[0],p[1],p[2]);
                });
                break;
            case kPointBreathEnd:
                removeAurasDueToSpell(kSpeedBurst);
                after(2000,[this]{const float* s=rightSide()?kRightSide:kLeftSide;movePoint(kPointAirUp,s[0],s[1],s[2]);});
                break;
            default:break;
        }
    }
    void killedUnit(uint64_t victim) override {talk(kYellKill,victim);}
    void justDied(uint64_t killer) override {
        LocalBossAI::justDied(killer);
        timers.clear();fumes=false;encapsulated=0;
        talk(kYellDeath);
        // Summon Kalecgos (human form of kalecgos fight)
        if(auto* k=summon(kLocalSwpKalecFelmyst,1573.1461f,755.20245f,99.524956f,3.595378f,kLocalSummonManual,0))
            g.npcMovePoint(*k,1,1474.2347f,624.0703f,29.32589f);
    }
    void enterEvadeMode() override {
        timers.clear();fumes=false;encapsulated=0;flying=true;invincible=false;
        LocalBossAI::enterEvadeMode();
        setReactState(0);moveWaypoint(kPath,true);
    }
    void tickCarried(uint32_t diff) {
        if(fumes) { // Noxious Fumes 47002, every 3 s within 100 yd
            if(fumesTick<=diff) {
                fumesTick+=3000-diff;
                for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&
                                         distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=100.f*100.f)
                    g.npcAuraDamage(me(),*p,kFumesTick,8,1000,players(),false);
            } else fumesTick-=diff;
        }
        if(encapsulated&&encapsulateLeft) { // Encapsulate 45665's periodic 45662 (3500 arcane within 20 yd of the target)
            encapsulateLeft=encapsulateLeft>diff?encapsulateLeft-diff:0;
            if(encapsulateTick<=diff) {
                encapsulateTick+=1000-diff;
                float x,y,z;
                if(unitPosition(encapsulated,x,y,z))for(auto* p:players())
                    if(p&&!p->dead&&p->health&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&distance2(p->x,p->y,p->z,x,y,z)<=20.f*20.f)
                        g.npcAuraDamage(me(),*p,kEncapsulate,64,3500,players(),false);
            } else encapsulateTick-=diff;
            if(!encapsulateLeft)encapsulated=0;
        }
    }
    void updateAI(uint32_t diff) override {
        for(size_t i=0;i<timers.size();) {
            if(timers[i].left<=diff){auto fn=std::move(timers[i].fn);timers.erase(timers.begin()+long(i));fn();}
            else{timers[i].left-=diff;++i;}
        }
        tickCarried(diff);
        scheduler.update(diff);
        if(!updateVictim())return;
        if(!flying)doMeleeAttackIfReady(); // not while MOVEMENTFLAG_DISABLE_GRAVITY
    }
};

// port 25265 npc_demonic_vapor EasternKingdoms/SunwellPlateau/boss_felmyst.cpp
/// 4.1536 npc_demonic_vapor (NullCreatureAI): 2 s after its summon it follows its summoner (the character the vapor was
/// summoned at) and casts Demonic Vapor 45411 at itself - every 1 s its Summon Demonic Vapor Trail 45410 (25267) and Demonic
/// Vapor 46931 (4000 nature within 3 yd).
/// Deviation: its Demonic Vapor Spawn Trigger 45388 (the beam visual) is refused and not cast.
struct PortDemonicVapor : LocalCreatureAI {
    enum : uint32_t { kVaporPeriodic=45411 };
    uint64_t followTarget=0;
    uint32_t timer=1;
    using LocalCreatureAI::LocalCreatureAI;
    void setData(uint32_t type,uint32_t data) override {
        if(type==0)followTarget=(followTarget&0xFFFFFFFF00000000ull)|data;
        else if(type==1)followTarget=(followTarget&0xFFFFFFFFull)|(uint64_t(data)<<32);
    }
    void updateAI(uint32_t diff) override {
        if(!timer)return;
        timer+=diff;
        if(timer>=2000) {
            timer=0;
            if(followTarget)moveFollow(followTarget,0.f,0.f);
            doCastSelf(kVaporPeriodic,true);
        }
    }
};

// port 25267 npc_demonic_vapor_trail EasternKingdoms/SunwellPlateau/boss_felmyst.cpp
/// 4.1536 npc_demonic_vapor_trail (NullCreatureAI): Demonic Vapor Trail Periodic 45399 on itself (every 1 s Demonic Vapor
/// 45402 within 3 yd: 2000 nature and 2000 nature every 1 s for 10 s), gone after 20 s. The first hit of 45402 starts a 5 s
/// timer, then Summon Blazing Dead 45400 (Unyielding Dead 25268), which joins the fight and attacks a random character within
/// 100 yd.
/// Deviation: 45399 and 45402 (a spell link) are refused - the port deals 45402's hit and its periodic damage itself to each
/// character within 3 yd every 1 s (the periodic damage refreshing on each hit, kept per character).
struct PortDemonicVaporTrail : LocalCreatureAI {
    enum : uint32_t { kDemonicVapor=45402, kSummonBlazingDead=45400 };
    struct Dot { uint32_t left=0,tick=1000; };
    std::unordered_map<uint64_t,Dot> dots;
    uint32_t life=20000,pulse=1000,timer=0;
    bool hit=false;
    using LocalCreatureAI::LocalCreatureAI;
    void updateAI(uint32_t diff) override {
        if(life<=diff){despawnOrUnsummon(me());return;} // DespawnOrUnsummon(20s)
        life-=diff;
        if(pulse<=diff) {
            pulse+=1000-diff;
            for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&
                                     distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=3.f*3.f) {
                g.npcAuraDamage(me(),*p,kDemonicVapor,8,2000,players(),false);
                auto& d=dots[p->guid];if(!d.left)d.tick=1000;d.left=10000;
                if(!hit){hit=true;timer=1;} // SpellHitTarget(SPELL_DEMONIC_VAPOR) && !_timer
            }
        } else pulse-=diff;
        for(auto it=dots.begin();it!=dots.end();) {
            auto& d=it->second;
            LocalRealmPlayer* p=playerUnit(it->first);
            if(!p||p->dead||!d.left){it=dots.erase(it);continue;}
            d.left=d.left>diff?d.left-diff:0;
            if(d.tick<=diff){d.tick+=1000-diff;g.npcAuraDamage(me(),*p,kDemonicVapor,8,2000,players(),false);}else d.tick-=diff;
            ++it;
        }
        if(timer){timer+=diff;if(timer>=5000){timer=0;doCastSelf(kSummonBlazingDead,true);}}
    }
    void justSummoned(LocalRealmNpc& s) override {
        doZoneInCombat(&s);
        if(const uint64_t t=selectTarget(Select::Random,0,100.f))attackStart(s,t);
    }
};

// ---------------------------------------------------------------- 4.1536 Sunwell Plateau: the Eredar Twins

/// 4.1536 the carried damage of the twins' refused spells (each also applies its touch, see SwpTouch).
struct PortEredarTwin : LocalBossAI {
    enum : uint32_t { kEnrage=46587, kFireblast=45232, kEmpowerHeal=45366 };
    bool sisterDead=false;
    using LocalBossAI::LocalBossAI;
    virtual uint32_t sisterEntry() const =0;
    LocalRealmNpc* sister(){return g.swpInstanceCreature(me(),sisterEntry());}
    bool inInstance(const LocalRealmPlayer* p){return p&&!p->dead&&p->health&&p->mapId==me().mapId&&p->instanceId==me().instanceId;}
    /// The carried school damage of spell `spell` (base..base+die-1) at a character, with its touch.
    void hitWithTouch(LocalRealmPlayer& p,uint32_t spell,uint32_t school,uint32_t base,uint32_t die,bool flame) {
        g.npcAuraDamage(me(),p,spell,school,base+(die>1?urand(0,die-1):0),players(),false);
        if(!p.dead)g.swpApplyTouch(p,flame);
    }
    /// The characters within `radius` of a point.
    std::vector<LocalRealmPlayer*> playersNear(float x,float y,float z,float radius) {
        std::vector<LocalRealmPlayer*> out;
        for(auto* p:players())if(inInstance(p)&&distance2(p->x,p->y,p->z,x,y,z)<=radius*radius)out.push_back(p);
        return out;
    }
    /// SelectTargetList(6, MaxThreat, 0, 100 yd, playerOnly, withTank false) on the sister, a random one; else the victim.
    uint64_t sisterTopThreatTarget() {
        std::vector<uint64_t> list;
        if(auto* s=sister();s&&!s->dead)if(auto* ai=g.ensureCreatureAI(*s,players())) {
            for(uint32_t k=0;k<6;++k)if(const uint64_t t=ai->selectTarget(Select::MaxThreat,k,100.f,true,false))
                if(std::find(list.begin(),list.end(),t)==list.end())list.push_back(t);
        }
        if(!list.empty())return list[urand(0,uint32_t(list.size()-1))];
        return victim();
    }
    void reset() override {
        sisterDead=false;enrageLeft=0;
        LocalBossAI::reset();
        if(auto* s=sister();s&&s->dead&&!s->npcSummonType)s->respawnTimer=0.f; // Respawn(true)
    }
    /// SetLootMode(0) while the sister lives (the second twin to die carries the loot).
    bool lootAllowed() override {return sisterDead;}
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        if(auto* s=sister();s&&!s->dead&&!creatureEngaged(*s))attackStart(*s,who);
        enrageLeft=6u*60000u; // ScheduleEnrageTimer(SPELL_ENRAGE, 6 min, YELL_BERSERK): m_Events, not the scheduler
    }
    uint32_t enrageLeft=0;
    void tickEnrage(uint32_t diff) {
        if(!enrageLeft)return;
        if(enrageLeft>diff){enrageLeft-=diff;return;}
        enrageLeft=0;doCastSelf(kEnrage,true);talk(9);
    }
    /// SPELL_EMPOWER 45366 (refused: HEAL 6000000 and the +30 % size): the full heal is carried.
    void empower(){me().health=me().maxHealth;}
    void finishDeath(uint8_t deadYell,int32_t action) {
        despawnSummons();
        if(sisterDead){talk(deadYell);setBossState(kLocalSwpDataEredarTwins,kLocalBossDone);}
        else if(auto* s=sister();s&&!s->dead)doActionOf(*s,action);
    }
    /// The touches' periodic parts: Flame Touched 45348 (300 fire every 2 s), ticked by Alythess while she lives, else by
    /// Sacrolash; the timers of both touches and Dark Flame.
    void tickTouches(uint32_t diff,bool ticker) {
        if(!ticker)return;
        for(auto it=g.swpTouches.begin();it!=g.swpTouches.end();) {
            auto& t=it->second;
            if(t.instanceId!=me().instanceId){++it;continue;}
            LocalRealmPlayer* p=playerUnit(it->first);
            if(!p||p->dead){it=g.swpTouches.erase(it);continue;}
            t.darkFlame=t.darkFlame>diff?t.darkFlame-diff:0;
            t.dark=t.dark>diff?t.dark-diff:0;
            if(t.flame) {
                t.flame=t.flame>diff?t.flame-diff:0;
                if(t.flameTick<=diff){t.flameTick+=2000-diff;g.npcAuraDamage(me(),*p,45348,4,300,players(),false);}else t.flameTick-=diff;
            }
            if(!t.dark&&!t.flame&&!t.darkFlame){it=g.swpTouches.erase(it);continue;}
            ++it;
        }
    }
};

// port 25165 boss_sacrolash EasternKingdoms/SunwellPlateau/boss_eredar_twins.cpp
/// 4.1536 boss_sacrolash (BossAI, DATA_EREDAR_TWINS). Reset: Shadowform 45455; the sister respawned if dead. CheckInRoom:
/// beyond 50 yd of home both twins cast Fireblast 45232 and she evades. Engaged: Alythess pulled; Enrage 46587 with the
/// berserk line after 6 minutes; Shadow Blades every 10 s; Confounding Blow at the victim every 20-25 s from 25 s; a Shadow
/// Image (25214, 10 s) every 8-12 s from 8-16 s, attacking a random character within 50 yd; Shadow Nova every 30-35 s from
/// 36 s at a random one of Alythess's six top-threat characters, with its emote and line. Alythess dead: her line, Empower,
/// the special ability cancelled and Conflagration every 30-35 s from 20 s at a random character within 100 yd (Alythess's
/// emote). Slay line half the time; death: summons gone, the encounter done with her line if Alythess is dead, else
/// Alythess's ACTION_SISTER_DIED.
/// Deviations (the twins' spells are refused: spell_eredar_twins_apply_dark_touched / _flame_touched and the touch scripts):
///  * Shadow Blades 45248 (2550-3450 shadow within 20 yd), Confounding Blow 45256 (7353-9947 shadow; its -60 % speed and
///    confuse are not carried), Shadow Nova 45329 (3238-3762 shadow within 10 yd of the target) and Conflagration 45342 (1600
///    fire on the hit and every 1 s for 10 s within 8 yd of the target; its confuse and the 46768 trigger are not carried)
///    are the port's damage, each applying its touch (SwpTouch). Dark Touched's -5 % healing taken is not applied.
///  * Empower 45366 is the port's full heal (no size change).
struct PortSacrolash : PortEredarTwin {
    enum : uint32_t { kShadowform=45455, kShadowBlades=45248, kConfoundingBlow=45256, kShadowNova=45329, kConflagration=45342 };
    enum : uint8_t { kYellIntro=0, kYellDead=4, kEmoteShadowNova=5, kYellSisterDead=7, kYellKill=8, kYellShadowNova=9 };
    using PortEredarTwin::PortEredarTwin;
    uint32_t sisterEntry() const override {return kLocalSwpAlythess;}
    struct Conflag { uint64_t guid; uint32_t left=10000,tick=1000; };
    std::vector<Conflag> conflags;
    void reset() override {doCastSelf(kShadowform,true);conflags.clear();PortEredarTwin::reset();}
    void shadowNovaAt(uint64_t target) {
        float x,y,z;if(!unitPosition(target,x,y,z))return;
        for(auto* p:playersNear(x,y,z,10.f))hitWithTouch(*p,kShadowNova,32,3238,525,false);
    }
    void conflagrationAt(uint64_t target) {
        float x,y,z;if(!unitPosition(target,x,y,z))return;
        for(auto* p:playersNear(x,y,z,8.f)){hitWithTouch(*p,kConflagration,4,1600,1,true);conflags.push_back({p->guid});}
    }
    void justEngagedWith(uint64_t who) override {
        PortEredarTwin::justEngagedWith(who);
        scheduleTimedEvent(10000,10000,[this]{
            for(auto* p:playersNear(me().x,me().y,me().z,20.f))hitWithTouch(*p,kShadowBlades,32,2550,901,false);
        },10000);
        scheduleTimedEvent(25000,25000,[this]{
            if(auto* p=playerUnit(victim()))hitWithTouch(*p,kConfoundingBlow,32,7353,2595,false);
        },20000,25000);
        scheduleTimedEvent(8000,16000,[this]{
            if(auto* s=summon(kLocalSwpShadowImage,me().x,me().y,me().z,me().orientation,kLocalSummonTimed,10000))
                if(const uint64_t t=selectTarget(Select::Random,0,50.f,true))attackStart(*s,t); // AddThreat 10000000
        },8000,12000);
        scheduler.scheduleGroup(36000,1,[this](LocalTaskContext& c){ // GROUP_SPECIAL_ABILITY
            const uint64_t t=sisterTopThreatTarget();
            talk(kEmoteShadowNova,t);talk(kYellShadowNova);
            if(t)shadowNovaAt(t);
            c.repeat(30000,35000);
        });
    }
    void doAction(int32_t action) override {
        if(action!=1||sisterDead)return; // ACTION_SISTER_DIED
        sisterDead=true;
        talk(kYellSisterDead);
        empower();
        scheduler.cancelGroup(1);
        scheduleTimedEvent(20000,20000,[this]{
            uint64_t t=selectTarget(Select::Random,0,100.f,true,false);
            if(!t)t=victim();
            if(!t)return;
            conflagrationAt(t);
            if(auto* a=sister())talkBy(*a,4); // Alythess's EMOTE_CONFLAGRATION
        },30000,35000);
    }
    void killedUnit(uint64_t victim_) override {if(playerUnit(victim_)&&urand(0,1))talk(kYellKill);}
    void justDied(uint64_t) override {conflags.clear();finishDeath(kYellDead,1);}
    void updateAI(uint32_t diff) override {
        auto* a=sister();
        tickTouches(diff,!a||a->dead);
        if(engaged())tickEnrage(diff);
        for(auto it=conflags.begin();it!=conflags.end();) {
            LocalRealmPlayer* p=playerUnit(it->guid);
            if(!p||p->dead){it=conflags.erase(it);continue;}
            it->left=it->left>diff?it->left-diff:0;
            if(it->tick<=diff){it->tick+=1000-diff;g.npcAuraDamage(me(),*p,kConflagration,4,1600,players(),false);}else it->tick-=diff;
            if(!it->left){it=conflags.erase(it);continue;}
            ++it;
        }
        if(engaged()&&distance2(me().x,me().y,0.f,me().homeX,me().homeY,0.f)>=50.f*50.f) { // CheckInRoom
            doCastAOE(kFireblast,true);
            if(a&&!a->dead)castSpellBy(*a,a->targetGuid,kFireblast,true);
            enterEvadeModeOf(me());return;
        }
        LocalBossAI::updateAI(diff);
    }
};

// port 25166 boss_alythess EasternKingdoms/SunwellPlateau/boss_eredar_twins.cpp
/// 4.1536 boss_alythess (BossAI, DATA_EREDAR_TWINS). Reset: Fireform 45457; the sister respawned if dead. AttackStart without
/// melee (she stands and casts). Engaged: Sacrolash pulled; Enrage 46587 with the berserk line after 6 minutes; Blaze at the
/// victim every 3.8 s from 1 s; Pyrogenics 45230 on herself every 21-34 s from 21 s; Flame Sear every 10-15 s; Conflagration
/// every 30-35 s from 20 s at a random one of Sacrolash's six top-threat characters, with its emote and line. Sacrolash dead:
/// her line, Empower, everything cancelled; Blaze every 3.8 s from 1 s, Pyrogenics every 16-28 s from 16 s, Flame Sear every
/// 8-10 s, Shadow Nova every 20-26 s at a random character within 100 yd (Sacrolash's emote). Slay line (group 8) half the
/// time; death: summons gone, the encounter done with group 4 if Sacrolash is dead, else Sacrolash's ACTION_SISTER_DIED.
/// (The slay and death lines use Sacrolash's enum values on Alythess's own texts, as in AzerothCore.)
/// Deviations: Blaze 45235 (5525-7475 fire at the victim; spell_eredar_twins_blaze: the victim's Summon Blaze 45236, the
/// Blaze trap 187366 for 15 s) - the damage is the port's, the trap is the port's summon at the victim; Flame Sear 46771 (5
/// random enemies but not the victim: 650 fire and 650 every 0.5 s for 6 s) - the hit is the port's, its periodic part is
/// not carried; Shadow Nova and Conflagration as Sacrolash's; each applies its touch. Empower as Sacrolash's.
struct PortAlythess : PortEredarTwin {
    enum : uint32_t { kFireform=45457, kPyrogenics=45230, kBlaze=45235, kFlameSear=46771, kShadowNova=45329, kConflagration=45342 };
    enum : uint8_t { kYellIntro=0, kEmoteConflagration=4, kYellKill=8, kYellDead=4, kYellSisterDead=7, kYellConflagration=8 };
    using PortEredarTwin::PortEredarTwin;
    uint32_t sisterEntry() const override {return kLocalSwpSacrolash;}
    struct Conflag { uint64_t guid; uint32_t left=10000,tick=1000; };
    std::vector<Conflag> conflags;
    void reset() override {doCastSelf(kFireform,true);conflags.clear();PortEredarTwin::reset();setCombatMovement(false);}
    void blaze() {
        LocalRealmPlayer* p=playerUnit(victim());if(!p)return;
        hitWithTouch(*p,kBlaze,4,5525,1951,true);
        summonGameObject(kLocalSwpBlazeObject,p->x,p->y,p->z,0.f,15000); // the victim's 45236
    }
    void flameSear() {
        std::vector<LocalRealmPlayer*> list;
        for(auto* p:players())if(inInstance(p)&&p->guid!=victim())list.push_back(p);
        for(uint32_t n=0;n<5&&!list.empty();++n) { // RandomResize(targets, 5), the victim removed
            const size_t k=urand(0,uint32_t(list.size()-1));
            hitWithTouch(*list[k],kFlameSear,4,650,1,true);
            list.erase(list.begin()+long(k));
        }
    }
    void areaAt(uint64_t target,bool nova) {
        float x,y,z;if(!unitPosition(target,x,y,z))return;
        if(nova){for(auto* p:playersNear(x,y,z,10.f))hitWithTouch(*p,kShadowNova,32,3238,525,false);return;}
        for(auto* p:playersNear(x,y,z,8.f)){hitWithTouch(*p,kConflagration,4,1600,1,true);conflags.push_back({p->guid});}
    }
    void justEngagedWith(uint64_t who) override {
        PortEredarTwin::justEngagedWith(who);
        scheduleTimedEvent(1000,1000,[this]{blaze();},3800);
        scheduler.scheduleGroup(21000,2,[this](LocalTaskContext& c){doCastSelf(kPyrogenics);c.repeat(21000,34000);}); // GROUP_PYROGENICS
        scheduleTimedEvent(10000,15000,[this]{flameSear();},10000,15000);
        scheduler.scheduleGroup(20000,1,[this](LocalTaskContext& c){ // GROUP_SPECIAL_ABILITY
            const uint64_t t=sisterTopThreatTarget();
            talk(kEmoteConflagration,t);talk(kYellConflagration);
            if(t)areaAt(t,false);
            c.repeat(30000,35000);
        });
    }
    void doAction(int32_t action) override {
        if(action!=1||sisterDead)return; // ACTION_SISTER_DIED
        sisterDead=true;
        talk(kYellSisterDead);
        empower();
        scheduler.cancelAll();
        scheduleTimedEvent(1000,1000,[this]{blaze();},3800);
        scheduler.scheduleGroup(16000,2,[this](LocalTaskContext& c){doCastSelf(kPyrogenics);c.repeat(16000,28000);});
        scheduleTimedEvent(8000,10000,[this]{flameSear();},8000,10000);
        scheduleTimedEvent(20000,26000,[this]{
            uint64_t t=selectTarget(Select::Random,0,100.f,true,false);
            if(!t)t=victim();
            if(!t)return;
            areaAt(t,true);
            if(auto* s=sister())talkBy(*s,5); // Sacrolash's EMOTE_SHADOW_NOVA
        },20000,26000);
    }
    void killedUnit(uint64_t victim_) override {if(playerUnit(victim_)&&urand(0,1))talk(kYellKill);}
    void justDied(uint64_t) override {conflags.clear();finishDeath(kYellDead,1);}
    void updateAI(uint32_t diff) override {
        tickTouches(diff,true);
        if(engaged())tickEnrage(diff);
        for(auto it=conflags.begin();it!=conflags.end();) {
            LocalRealmPlayer* p=playerUnit(it->guid);
            if(!p||p->dead){it=conflags.erase(it);continue;}
            it->left=it->left>diff?it->left-diff:0;
            if(it->tick<=diff){it->tick+=1000-diff;g.npcAuraDamage(me(),*p,kConflagration,4,1600,players(),false);}else it->tick-=diff;
            if(!it->left){it=conflags.erase(it);continue;}
            ++it;
        }
        LocalBossAI::updateAI(diff);
    }
};
