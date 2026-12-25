// boss ports: Northrend five-man dungeon bosses not ported before, AzerothCore 4e80596 - Gundrak
// (boss_gal_darah), Drak'Tharon Keep (boss_trollgore, boss_tharon_ja), Ahn'kahet (boss_amanitar, boss_taldaram with
// npc_taldaram_flamesphere), the Nexus (boss_magus_telestra), Utgarde Keep (boss_ingvar_the_plunderer), the Violet Hold
// (boss_zuramat with npc_vh_void_sentry) and the Halls of Lightning (boss_bjarngrim with npc_stormforged_lieutenant). The
// encounter states and doors are the generated instance tables; timings are normal mode (the heroic-only branches are
// not run).
//
// Spells the generator refuses are carried by the ports, each named where it is (osony::carriedDamage: the spell's school
// and its Spell.dbc base points and die sides), with no aura, stun, knockback, pull or visual of its own.

// ================================================================ Gundrak

// port 29306 boss_gal_darah Northrend/Gundrak/boss_gal_darah.cpp
// Gal'darah. Reset and back home: his start visual. JustEngagedWith: his aggro line, the visual off, then the troll
// phase: Stampede at 10 s (15 s, his rhino line, at a random character), Puncture on his victim at 10-16 s (15-18 s),
// Whirling Slash at 11-19 s (17-19 s); 32 s later Transform to Rhino and his transform line, the rhino phase: Impaling Charge
// at a random character other than the tank at 8-11 s (16-17 s, his impale line), Enrage at 6-8 s (16-17 s), Stomp at
// 7-10 s (10-12 s); 32 s later the rhino aura ends and the troll phase starts again. Death: his line, Puncture off the
// characters; a slay line.
// Deviations:
//  * Transform to Troll 55299 (a spell script removing the rhino aura) is the port removing Transform to Rhino 55297.
//  * Stampede 55218 (it summons a rhino 29791 that charges, refused) is carried: Stampede Damage 55220, the rhino's spell,
//    cast by him at the character.
//  * Whirling Slash 55250 (a periodic trigger of 55249, refused) is carried: every second for 6 s, 55249's 2829-3174
//    physical at the characters within 5 yd of him; its bleed is not applied.
//  * Impaling Charge 54956 (a charge onto his vehicle seat, refused) is carried: 751 physical every second for 5 s at the
//    character, as its periodic effect; no charge, no seat. The impaled list is kept (the achievement's GetData).
//  * Stomp 55292 (a jump, refused) is carried: 4714-5289 physical at the characters within 10 yd; no knockback.
struct PortGalDarah : LocalBossAI {
    enum : uint32_t { kStartVisual=54988,kEnrage=55285,kPuncture=55276,kStampedeDamage=55220,kTransformRhino=55297,
                      kStampedeCarried=55218,kImpalingChargeCarried=54956,kStompCarried=55292,kWhirlingSlashCarried=55249 };
    enum : uint8_t { kSayAggro=0,kSaySlay=1,kSayDeath=2,kSaySummonRhino=3,kSayTransform=4,kSayImpale=5 };
    enum : uint32_t { evStampede=1,evPuncture,evWhirl,evToRhino,evImpale,evEnrage,evStomp,evToTroll };
    std::set<uint64_t> impaled;
    using LocalBossAI::LocalBossAI;
    void reset() override {impaled.clear();LocalBossAI::reset();doCastSelf(kStartVisual,true);}
    void justReachedHome() override {doCastSelf(kStartVisual,true);}
    uint32_t getData(uint32_t) override {return uint32_t(impaled.size());}
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);_justEngagedWith();
        removeAurasDueToSpell(kStartVisual);interruptNonMeleeSpells();
        trollPhase();
    }
    void trollPhase() {
        events.reset();
        events.schedule(evStampede,10000);events.schedule(evPuncture,urand(10000,16000));events.schedule(evWhirl,urand(11000,19000));
        events.schedule(evToRhino,32000);
    }
    void rhinoPhase() {
        events.reset();
        events.schedule(evImpale,urand(8000,11000));events.schedule(evEnrage,urand(6000,8000));events.schedule(evStomp,urand(7000,10000));
        events.schedule(evToTroll,32000);
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evStampede:
                talk(kSaySummonRhino);
                if(const uint64_t t=selectTarget(Select::Random,0,100.f))doCast(t,kStampedeDamage,true);
                events.repeat(15000);
                break;
            case evPuncture:doCastVictim(kPuncture);events.repeat(urand(15000,18000));break;
            case evWhirl:
                for(uint32_t i=1;i<=6;++i)scheduler.schedule(1000*i,[this](LocalTaskContext&){
                    osony::carriedDamageAround(*this,me().x,me().y,me().z,5.f,kWhirlingSlashCarried,1,2829,3174);
                });
                events.repeat(urand(17000,19000));
                break;
            case evToRhino:doCastSelf(kTransformRhino,true);talk(kSayTransform);rhinoPhase();break;
            case evImpale:
                if(const uint64_t t=selectTarget(Select::Random,1,100.f,true)) {
                    talk(kSayImpale,t);impaled.insert(t);
                    for(uint32_t i=1;i<=5;++i)scheduler.schedule(1000*i,[this,t](LocalTaskContext&){
                        if(auto* p=playerUnit(t))osony::carriedDamage(*this,*p,kImpalingChargeCarried,1,751,751);
                    });
                }
                events.repeat(urand(16000,17000));
                break;
            case evEnrage:doCastSelf(kEnrage);events.repeat(urand(16000,17000));break;
            case evStomp:osony::carriedDamageAround(*this,me().x,me().y,me().z,10.f,kStompCarried,1,4714,5289);events.repeat(urand(10000,12000));break;
            case evToTroll:removeAurasDueToSpell(kTransformRhino);trollPhase();break;
            default:break;
        }
    }
    void justDied(uint64_t k) override {
        talk(kSayDeath);LocalBossAI::justDied(k);
        for(auto* p:osony::instancePlayers(*this))removeAuraFromPlayer(p->guid,kPuncture);
    }
    void killedUnit(uint64_t) override {talk(kSaySlay);}
};

// ================================================================ Drak'Tharon Keep

// port 26630 boss_trollgore Northrend/DraktharonKeep/boss_trollgore.cpp
// Trollgore. From every reset, in or out of combat, three Drakkari Invaders (27709, 27753, 27754) every 30 s at their
// spell_target_position points. JustEngagedWith: Infected Wound on his victim at 6-10 s (25-35 s), Crush at 3-5 s
// (10-15 s), Consume at 15 s (15 s, his line), Corpse Explode at 35 s (15-19 s, his line); his aggro line for a character
// and the zone in combat. He evades outside y -700 .. -628 (CheckInRoom). A slay and a death line.
// Deviations:
//  * Summon Invader A/B/C 49456-49458 (refused) are carried: the invader summoned directly at each spell's point.
//  * Consume 49380 (refused) is carried: 1886-2116 shadow at the characters within 50 yd. Consume's stacking damage buff
//    on him (49381, unsupported) is not applied; 4.1899 its stacks are counted (one per character hit, the hit's
//    spell_trollgore_consume) for Consumption Junction (fewer than 10 at his death).
//  * Corpse Explode 49555 (refused) is carried at the nearest dead invader: 2 s later Corpse Explode Damage 49618's
//    3771-4231 nature at the characters within 5 yd of the corpse, 3 s later the corpse is removed.
struct PortTrollgore : LocalBossAI {
    enum : uint32_t { kInfectedWound=49637,kCrush=49639,kConsumeCarried=49380,kCorpseExplodeCarried=49618,
                      kInvaderA=27709,kInvaderB=27753,kInvaderC=27754 };
    enum : uint8_t { kSayAggro=0,kSayKill=1,kSayConsume=2,kSayExplode=3,kSayDeath=4 };
    enum : uint32_t { evInfectedWound=1,evCrush,evConsume,evCorpseExplode };
    uint32_t invaderMs=30000,consumeStacks=0;
    using LocalBossAI::LocalBossAI;
    void reset() override {LocalBossAI::reset();invaderMs=30000;consumeStacks=0;}
    uint32_t getData(uint32_t id) override {return id==49381u?consumeStacks:0u;} // GetAuraCount(SPELL_CONSUME_AURA)
    void justEngagedWith(uint64_t who) override {
        events.schedule(evInfectedWound,urand(6000,10000));events.schedule(evCrush,urand(3000,5000));
        events.schedule(evConsume,15000);events.schedule(evCorpseExplode,35000);
        _justEngagedWith();
        if(playerUnit(who)){talk(kSayAggro);setInCombatWithZone();}
    }
    void justDied(uint64_t k) override {talk(kSayDeath);LocalBossAI::justDied(k);}
    void killedUnit(uint64_t) override {talk(kSayKill);}
    void spawnInvaders() {
        summon(kInvaderA,-227.558f,-672.92f,43.f,3.14f,kLocalSummonManual,0);
        summon(kInvaderB,-227.558f,-665.92f,43.f,3.14f,kLocalSummonManual,0);
        summon(kInvaderC,-227.558f,-658.92f,43.f,3.14f,kLocalSummonManual,0);
    }
    LocalRealmNpc* nearestDeadInvader() {
        LocalRealmNpc* best=nullptr;float bestD=100.f*100.f;
        for(const auto id:summons) {
            auto* m=creatureUnit(id);
            if(!m||!m->dead||m->npcUnsummoned||(m->entry!=kInvaderA&&m->entry!=kInvaderB&&m->entry!=kInvaderC))continue;
            const float d=distance2(m->x,m->y,m->z,me().x,me().y,me().z);
            if(d<=bestD){best=m;bestD=d;}
        }
        return best;
    }
    void updateAI(uint32_t diff) override {
        if(invaderMs<=diff){spawnInvaders();invaderMs=30000;}else invaderMs-=diff;
        if(!updateVictim())return;
        if(me().y<-700.f||me().y>-628.f){enterEvadeModeOf(me());return;}
        LocalBossAI::updateAI(diff);
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evInfectedWound:doCastVictim(kInfectedWound);events.repeat(urand(25000,35000));break;
            case evCrush:doCastVictim(kCrush);events.repeat(urand(10000,15000));break;
            case evConsume:
                talk(kSayConsume);
                consumeStacks+=osony::carriedDamageAround(*this,me().x,me().y,me().z,50.f,kConsumeCarried,32,1886,2116);
                events.repeat(15000);
                break;
            case evCorpseExplode:
                talk(kSayExplode);
                if(auto* c=nearestDeadInvader()) {
                    const uint64_t corpse=c->guid;
                    scheduler.schedule(2000,[this,corpse](LocalTaskContext&){
                        if(auto* m=creatureUnit(corpse))osony::carriedDamageAround(*this,m->x,m->y,m->z,5.f,kCorpseExplodeCarried,8,3771,4231);
                    });
                    scheduler.schedule(3000,[this,corpse](LocalTaskContext&){if(auto* m=creatureUnit(corpse))despawnOrUnsummon(*m);});
                }
                events.repeat(urand(15000,19000));
                break;
            default:break;
        }
    }
};

// port 26632 boss_tharon_ja Northrend/DraktharonKeep/boss_tharon_ja.cpp
// The Prophet Tharon'ja. JustEngagedWith: his aggro line, Curse of Life at a random character within 30 yd at 13-24 s
// (11-28 s), Shadow Volley at 6-29 s (6-29 s). At 55 % (not while casting): his flesh line, his threat reset, Turn Flesh
// on the characters, the events cleared; 3 s later the flesh phase - the flesh visual, Lightning Breath on his victim at
// 3 s (8 s), Poison Cloud at a random character within 35 yd at 6 s (10 s), Eye Beam at one at 11 s (once). The phase lasts
// the 20 s of his dummy aura; then his threat reset, his skeleton line, 3 s later the flesh visual again and the skeleton
// events (Curse of Life at 1 s, Shadow Volley at 8-10 s). A slay and a death line.
// Deviations:
//  * His dummy aura 49551 and Turn Bones 53463, Clear Gift of Tharon'ja 53242 and the Achievement Check 61863 are refused:
//    the flesh phase is the port's 20 s timer, and the characters' Gift of Tharon'ja (the skeleton bar) is not given.
//  * His display id is not switched (the flesh visual 52582 is cast).
//  * Curse of Life 49527 (refused) is carried: 710-793 shadow every 3 s for 9 s at the character, ending when it is below
//    half health (spell_tharon_ja_curse_of_life_aura).
struct PortTharonJa : LocalBossAI {
    enum : uint32_t { kShadowVolley=49528,kEyeBeam=49544,kLightningBreath=49537,kPoisonCloud=49548,kTurnFlesh=49356,
                      kFleshVisual=52582,kCurseOfLifeCarried=49527 };
    enum : uint8_t { kSayAggro=0,kSayKill=1,kSayFlesh=2,kSaySkeleton=3,kSayDeath=4 };
    enum : uint32_t { evCurse=1,evVolley,evEyeBeam,evBreath,evCloud,evTurnFleshReal,evFleshEnds,evTurnBonesReal };
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        if(engaged())return;
        scheduleHealthCheck({55},[this]{
            talk(kSayFlesh);resetAllThreat();doCastAOE(kTurnFlesh);
            events.reset();events.schedule(evTurnFleshReal,3000);
        },false);
    }
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);_justEngagedWith();
        events.schedule(evCurse,urand(13000,24000));events.schedule(evVolley,urand(6000,29000));
    }
    void killedUnit(uint64_t) override {talk(kSayKill);}
    void justDied(uint64_t k) override {talk(kSayDeath);LocalBossAI::justDied(k);}
    void curseOfLife() {
        const uint64_t t=selectTarget(Select::Random,0,30.f,true);if(!t)return;
        for(uint32_t i=1;i<=3;++i)scheduler.schedule(3000*i,[this,t](LocalTaskContext&){
            auto* p=playerUnit(t);if(!p||p->dead)return;
            if(uint64_t(p->health)*2<uint64_t(p->maxHealth))return;
            osony::carriedDamage(*this,*p,kCurseOfLifeCarried,32,710,793);
        });
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evCurse:curseOfLife();events.repeat(urand(11000,28000));break;
            case evVolley:doCastAOE(kShadowVolley);events.repeat(urand(6000,29000));break;
            case evTurnFleshReal:
                doCastSelf(kFleshVisual,true);
                events.schedule(evEyeBeam,11000);events.schedule(evBreath,3000);events.schedule(evCloud,6000);
                events.schedule(evFleshEnds,20000);
                break;
            case evEyeBeam:if(const uint64_t t=selectTarget(Select::Random,0,35.f,true))doCast(t,kEyeBeam);break;
            case evBreath:doCastVictim(kLightningBreath);events.repeat(8000);break;
            case evCloud:if(const uint64_t t=selectTarget(Select::Random,0,35.f,true))doCast(t,kPoisonCloud);events.repeat(10000);break;
            case evFleshEnds:resetAllThreat();talk(kSaySkeleton);events.reset();events.schedule(evTurnBonesReal,3000);break;
            case evTurnBonesReal:
                doCastSelf(kFleshVisual,true);
                events.reset();events.schedule(evCurse,1000);events.schedule(evVolley,urand(8000,10000));
                break;
            default:break;
        }
    }
};

// ================================================================ Ahn'kahet

// port 30258 boss_amanitar Northrend/AzjolNerub/ahnkahet/boss_amanitar.cpp
// Amanitar. JustEngagedWith: Entangling Roots at a random character other than the tank at 5-9 s (10-15 s), Bash on
// his victim at 10-14 s (15-20 s), Venom Bolt Volley at 15-20 s (15-20 s); the 32 mushrooms at their points (a Healthy
// Mushroom 30391 at 40 %, else a Poisonous Mushroom 30435, corpse-timed 4 s), and every 40-60 s a new mushroom wherever one
// has despawned.
// Deviations: Mini 57055 and Remove Mushroom Power 57283 are refused and not cast, so the characters are never shrunk and
// the Healthy Mushroom's Potent Fungus has nothing to counter.
struct PortAmanitar : LocalBossAI {
    enum : uint32_t { kBash=57094,kEntanglingRoots=57095,kVenomBoltVolley=57088,kHealthyMushroom=30391,kPoisonousMushroom=30435 };
    static constexpr float kMushrooms[32][4]={
        {373.4807f,-856.5301f,-74.30518f,0.2094395f},{358.4792f,-879.3193f,-75.9463f,5.166174f},{356.5531f,-846.3022f,-72.1796f,3.193953f},
        {332.369f,-846.081f,-74.30516f,4.834562f},{360.2234f,-862.055f,-75.22755f,1.658063f},{351.7189f,-890.9619f,-76.54617f,1.064651f},
        {345.8126f,-869.1772f,-77.17728f,1.361357f},{367.5179f,-884.0129f,-77.32881f,4.276057f},{370.6044f,-868.4305f,-74.19881f,0.8901179f},
        {381.3156f,-873.2377f,-74.82656f,1.099557f},{371.5869f,-873.8141f,-74.72424f,1.082104f},{340.4079f,-891.6375f,-74.99128f,1.134464f},
        {368.21f,-851.5953f,-73.99741f,4.694936f},{328.7047f,-853.9812f,-75.51253f,0.5759587f},{366.4145f,-876.39f,-75.52739f,5.253441f},
        {380.1362f,-861.4344f,-73.45917f,3.787364f},{373.3007f,-888.8057f,-79.03593f,5.602507f},{348.3599f,-848.0839f,-73.54117f,1.745329f},
        {352.5586f,-882.6624f,-75.68202f,3.822271f},{357.8967f,-871.179f,-75.77553f,2.443461f},{360.1034f,-842.3351f,-71.08852f,4.34587f},
        {348.1334f,-861.5244f,-74.61307f,2.565634f},{401.4896f,-866.7059f,-73.22395f,0.8901179f},{360.1683f,-889.1515f,-76.74798f,3.612832f},
        {350.1828f,-907.7313f,-74.94678f,5.044002f},{340.6278f,-856.5973f,-74.23862f,4.415683f},{366.4849f,-859.7621f,-74.82679f,1.500983f},
        {359.1482f,-853.3346f,-74.47543f,5.654867f},{374.9992f,-879.0921f,-75.56115f,1.867502f},{339.5252f,-850.4612f,-74.45442f,4.764749f},
        {337.0534f,-864.002f,-75.72749f,4.642576f},{398.2797f,-851.8694f,-68.84419f,0.5759587f}};
    std::deque<std::array<float,4>> despawned;
    using LocalBossAI::LocalBossAI;
    void reset() override {LocalBossAI::reset();despawned.clear();}
    void summonMushroom(float x,float y,float z,float o) {
        summon(urand(1,100)<=40?kHealthyMushroom:kPoisonousMushroom,x,y,z,o,kLocalSummonCorpseTimed,4000);
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        scheduleTimedEvent(5000,9000,[this]{doCastRandomTarget(kEntanglingRoots,1,100.f);},10000,15000);
        scheduleTimedEvent(10000,14000,[this]{doCastVictim(kBash);},15000,20000);
        scheduleTimedEvent(15000,20000,[this]{doCastAOE(kVenomBoltVolley);},15000,20000);
        scheduleTimedEvent(40000,60000,[this]{
            while(!despawned.empty()){const auto p=despawned.front();despawned.pop_front();summonMushroom(p[0],p[1],p[2],p[3]);}
        },40000,60000);
        for(const auto& p:kMushrooms)summonMushroom(p[0],p[1],p[2],p[3]);
    }
    void summonedCreatureDespawn(LocalRealmNpc& s) override {
        despawned.push_back({s.x,s.y,s.z,s.orientation});
        LocalBossAI::summonedCreatureDespawn(s);
    }
};

// port 30106 npc_taldaram_flamesphere Northrend/AzjolNerub/ahnkahet/boss_prince_taldaram.cpp
// Flame Sphere (NullCreatureAI, passive). Summoned while Prince Taldaram is not in combat it despawns; else its Flame
// Sphere Visual. Its ACTION_SPHERE starts a 3 s timer, then Flame Sphere Periodic and a walk 25 yd past the point its
// victim stood on; arriving it casts Flame Sphere Death Effect and despawns 1 s later. Deviation: Flame Sphere Spawn Effect
// 55891 is not cast. Only the first sphere (30106) is summoned (normal mode), so no angle offset applies.
struct PortTaldaramFlameSphere : LocalCreatureAI {
    enum : uint32_t { kVisual=55928,kPeriodic=55926,kDeathEffect=55947,kTaldaram=29308,kPointOrb=2 };
    uint32_t moveMs=0;float vx=0,vy=0,vz=0,angleOffset=0;bool despawning=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(0);setCombatMovement(false);}
    void isSummonedBy(uint64_t summoner) override {
        auto* t=creatureUnit(summoner);
        if(!t||t->entry!=kTaldaram||t->dead||t->threat.empty()){despawnOrUnsummon(me());return;}
        doCastSelf(kVisual,true);
    }
    void setVictimPos(float x,float y,float z,float offset=0.f){vx=x;vy=y;vz=z;angleOffset=offset;}
    void doAction(int32_t a) override {if(a==2)moveMs=3000;}
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||id!=kPointOrb||despawning)return;
        despawning=true;doCastSelf(kDeathEffect,true);
        scheduler.schedule(1000,[this](LocalTaskContext&){despawnOrUnsummon(me());});
    }
    void updateAI(uint32_t diff) override {
        scheduler.update(diff);
        if(!moveMs)return;
        if(moveMs>diff){moveMs-=diff;return;}
        moveMs=0;doCastSelf(kPeriodic,true);
        const float angle=std::atan2(vy-me().y,vx-me().x)+angleOffset; // 4.1900 DATA_SPHERE_ANGLE_OFFSET for spheres 2 / 3
        movePoint(kPointOrb,me().x+25.f*std::cos(angle),me().y+25.f*std::sin(angle),me().z);
    }
};

// port 29308 boss_taldaram Northrend/AzjolNerub/ahnkahet/boss_prince_taldaram.cpp
// Prince Taldaram. JustEngagedWith: his aggro line, the combat events - Bloodthirst on his victim at 10 s (15 s) and
// Conjure Flame Sphere at his victim at 10 s (15 s, the victim's spot kept for the spheres). At 75, 50 and 25 % (1 s later):
// his vanish line, Vanish, passive and standing, the combat events cancelled; when Vanish ends (2.5 s) and 2.5 s later he
// Shadowsteps to a random character within 100 yd and casts Embrace of the Vampyr at it; 20 s later the combat events
// resume if not running. 20000 damage taken during the Embrace ends it and resumes the combat events. A slay line for a
// character, a death line.
// Deviations:
//  * His prison (the two Ahn'kahet spheres, the Jedoga controllers' beams, the hover and the landing) is not run: every
//    reset sets him on his platform (528.734, -845.998, 11.2026), attackable.
//  * Conjure Flame Sphere 55931 and Flame Sphere Summon 55895 (refused) are carried: one Flame Sphere at him 5.5 yd up,
//    its ACTION_SPHERE given at once (the reference gives it on the conjure's hit). 4.1900 heroic: two more (Flame Sphere
//    Summon 2 / 3 59511 / 59512, spheres 31686 / 31687 - here the 30106 sphere again) going a quarter turn left and right
//    of the victim's spot (DATA_SPHERE_ANGLE_OFFSET).
struct PortTaldaram : LocalBossAI {
    enum : uint32_t { kBloodthirst=55968,kVanish=55964,kShadowstep=55966,kEmbrace=55959,kFlameSphere=30106,
                      kConjureCarried=55931,kSphereSummonCarried=55895 };
    enum : uint8_t { kSayAggro=2,kSaySlay=3,kSayDeath=4,kSayVanish=6 };
    enum : uint32_t { evBloodthirst=1,evConjure,kGroupCombat=1 };
    uint32_t vanishDamage=0;float sx=0,sy=0,sz=0;uint8_t sphereIndex=0;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        if(engaged())return;
        vanishDamage=0;setReactState(2);setCombatMovement(true);
        me().homeX=528.734f;me().homeY=-845.998f;me().homeZ=11.2026f;
        nearTeleportTo(528.734f,-845.998f,11.2026f,me().orientation);
        scheduleHealthCheck({75,50,25},[this]{
            scheduler.schedule(1000,[this](LocalTaskContext&){
                talk(kSayVanish);doCastSelf(kVanish);
                setReactState(0);holdChase(true);
                events.cancelGroup(kGroupCombat);
                scheduler.schedule(2500+2500,[this](LocalTaskContext&){
                    if(const uint64_t t=selectTarget(Select::Random,0,100.f,true)){vanishDamage=0;doCast(t,kShadowstep,true);doCast(t,kEmbrace);}
                    scheduler.schedule(20000,[this](LocalTaskContext&){
                        if(!events.has(evBloodthirst)&&!events.has(evConjure)){combatEvents();setReactState(2);holdChase(false);}
                    });
                });
            });
        });
    }
    void combatEvents() {
        events.schedule(evBloodthirst,10000,kGroupCombat);events.schedule(evConjure,10000,kGroupCombat);vanishDamage=0;
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();talk(kSayAggro);combatEvents();removeAllAuras();interruptNonMeleeSpells();
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalBossAI::damageTaken(attacker,damage);
        if(me().npcCastingSpellId!=kEmbrace)return;
        vanishDamage+=damage;
        if(vanishDamage>=dungeonMode(20000u,40000u)){combatEvents(); // 4.1707 DUNGEON_MODE(MAX_EMBRACE_DMG, MAX_EMBRACE_DMG_H)
           interruptNonMeleeSpells();holdChase(false);setReactState(2);vanishDamage=0;}
    }
    void justDied(uint64_t k) override {LocalBossAI::justDied(k);talk(kSayDeath);}
    void killedUnit(uint64_t v) override {if(playerUnit(v))talk(kSaySlay);}
    void justSummoned(LocalRealmNpc& s) override {
        LocalBossAI::justSummoned(s);
        if(s.entry!=kFlameSphere)return;
        const float offsets[3]={0.f,float(M_PI)/2.f,-float(M_PI)/2.f};
        if(auto* ai=dynamic_cast<PortTaldaramFlameSphere*>(g.ensureCreatureAI(s,players()))){ai->setVictimPos(sx,sy,sz,offsets[sphereIndex%3]);ai->doAction(2);}
        ++sphereIndex;
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evBloodthirst:doCastVictim(kBloodthirst);events.repeat(15000);break;
            case evConjure:
                if(unitPosition(victim(),sx,sy,sz)) {
                    sphereIndex=0;
                    summon(kFlameSphere,me().x,me().y,me().z+5.5f,me().orientation,kLocalSummonTimed,25000);
                    if(isHeroic())for(int i=0;i<2;++i)summon(kFlameSphere,me().x,me().y,me().z+5.5f,me().orientation,kLocalSummonTimed,25000); // IsHeroic(): spheres 2 and 3
                }
                events.repeat(15000);
                break;
            default:break;
        }
    }
};

// ================================================================ the Nexus

// port 26731 boss_magus_telestra Northrend/Nexus/Nexus/boss_magus_telestra.cpp
// Grand Magus Telestra. JustEngagedWith: her aggro line, Ice Nova at 10 s (15 s), Firebomb at a random target at once
// (3 s), Gravity Well at 20 s (15 s), the health check every second. Between 51 % and 11 % she splits: her split line,
// not selectable and standing (the clones' transform aura), her three magi summoned (fire 26928, arcane 26929, frost
// 26930, each in combat with the zone), 3.5 s later a near teleport to (505.04, 88.915, -16.13). When all three magi are
// dead: Burning Winds, 5 s later Telestra Back, her auras removed, her merge line and her normal events again. A slay and
// a death line.
// Deviations:
//  * Summon Telestra Clones 47710 and the magus summons 47707-47709 (refused) are carried: the magi summoned directly
//    (corpse-timed 1 s, the reference's DespawnOrUnsummon(1s) on the magus' death spell). The magus death spells
//    47711-47713 the magi cast at her are watched as their deaths (SummonedCreatureDies).
//  * Gravity Well 47756 (a periodic pull, refused) is not cast. Her chase at 20 yd is a plain chase.
//  * The heroic second split at 11 % and the Split Personality achievement are not run.
struct PortTelestra : LocalBossAI {
    enum : uint32_t { kIceNova=47772,kFirebomb=47773,kTelestraBack=47714,kBurningWinds=46308,
                      kFireMagus=26928,kArcaneMagus=26929,kFrostMagus=26930 };
    enum : uint8_t { kSayAggro=0,kSayKill=1,kSayDeath=2,kSayMerge=3,kSaySplit=4 };
    enum : uint32_t { evIceNova=1,evFirebomb,evHealth,evRelocate,evMerged,evHealth2 };
    bool split=false;uint8_t magiDead=0;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();split=false;magiDead=0;invincible=false;
        // IsHeroic() during Winter Veil (game event 2): her Christmas hat (SPELL_WEAR_CHRISTMAS_HAT 61400)
        if(isHeroic()&&std::binary_search(g.activeWorldEvents.begin(),g.activeWorldEvents.end(),2u)&&!unitHasAura(guid,61400))addAura(61400,guid);
        setUnitFlag(kLocalUnitFlagNotSelectable,false);setReactState(2);setCombatMovement(true);
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);talk(kSayAggro);
        events.schedule(evIceNova,10000);events.schedule(evFirebomb,1);events.schedule(evHealth,1000);
        if(isHeroic())events.schedule(evHealth2,1000); // 4.1707 IsHeroic(): EVENT_MAGUS_HEALTH2 - the second split below 11 %, invincible until merged
    }
    void justDied(uint64_t k) override {LocalBossAI::justDied(k);talk(kSayDeath);}
    void killedUnit(uint64_t) override {talk(kSayKill);}
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);doZoneInCombat(&s);}
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {
        if(s.entry!=kFireMagus&&s.entry!=kArcaneMagus&&s.entry!=kFrostMagus)return;
        if(++magiDead==3){doCastSelf(kBurningWinds,true);events.schedule(evMerged,5000);}
    }
    void doSplit() {
        split=true;magiDead=0;talk(kSaySplit);
        setUnitFlag(kLocalUnitFlagNotSelectable,true);setReactState(0);setCombatMovement(false);stopMoving();
        for(const auto e:{kFireMagus,kFrostMagus,kArcaneMagus})summon(e,me().x,me().y,me().z,me().orientation,kLocalSummonCorpseTimed,1000);
        events.schedule(evRelocate,3500);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);scheduler.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            if(split&&id!=evRelocate&&id!=evMerged){events.repeat(1000);break;}
            switch(id) {
                case evHealth:
                    if(healthBelowPct(51)&&healthAbovePct(11)){doSplit();break;}
                    events.repeat(1000);
                    break;
                case evHealth2:
                    if(healthBelowPct(11)){invincible=true;doSplit();break;}
                    events.repeat(1000);
                    break;
                case evFirebomb:if(const uint64_t t=selectTarget(Select::Random,0))doCast(t,kFirebomb);events.repeat(3000);break;
                case evIceNova:doCastSelf(kIceNova);events.repeat(15000);break;
                case evRelocate:nearTeleportTo(505.04f,88.915f,-16.13f,2.98f);break;
                case evMerged:
                    doCastSelf(kTelestraBack,true);removeAllAuras();talk(kSayMerge);invincible=false;
                    split=false;setUnitFlag(kLocalUnitFlagNotSelectable,false);setReactState(2);setCombatMovement(true);
                    break;
                default:break;
            }
            if(casting())return;
        }
        if(!split)doMeleeAttackIfReady();
    }
};

// ================================================================ Utgarde Keep

// port 23954 boss_ingvar_the_plunderer Northrend/UtgardeKeep/UtgardeKeep/boss_ingvar_the_plunderer.cpp
// Ingvar the Plunderer. JustEngagedWith: Staggering Roar at 15 s (15-20 s, his roar emote), Cleave at 2 s (3-7 s),
// Smash at 5 s (9-11 s, rooted for 3.75 s), Enrage at 10 s (10 s), his first aggro line. His first lethal hit leaves him at
// 1 health in a feign death (not selectable, standing, the events cleared): his first death line; 1 s later Annhylde the
// Caller (24068) 35 yd above him, sinking 15 yd; 3 s later her line; 7 s later her Resurrection Beam at him, 4 s later
// Resurrection Ball, 4 s later Resurrection Heal (the feign death ends), 3 s later Ingvar Transform (undead), 1 s later
// Annhylde despawns, he is selectable again, his second aggro line and the undead events: Dreadful Roar instead of
// Staggering Roar, Woe Strike instead of Cleave, Dark Smash instead of Smash, Shadow Axe instead of Enrage (35 s; the axe
// thrown at a random character within 70 yd, back after 10 s and picked up 1.5 s later, Cleave/Smash waiting meanwhile).
// Slay lines by form, the second death line.
// Deviations:
//  * Summon Valkyr 42912 (refused) is carried: Annhylde summoned directly at the point; she stands and is moved by the port.
//  * Dreadful Roar 42729 (refused) is carried: 3064-3938 shadow at the characters within 60 yd; no interrupt.
//  * Woe Strike 42730 (refused by its proc definition) is not cast: he swings.
//  * Dark Smash 42723 (refused) is carried: 8751-11251 shadow at the characters within 10 yd in his front 60 degrees and
//    1751-2251 shadow at every character within 200 yd.
//  * Shadow Axe 42749 (refused) is carried: the Ingvar Throw Dummy (23997) summoned at the character; it deals nothing.
//  * The undead form's kill credit (23980) and LowerPlayerDamageReq are not kept.
struct PortIngvar : LocalBossAI {
    enum : uint32_t { kResurrectionBeam=42857,kResurrectionBall=42862,kResurrectionHeal=42704,kIngvarTransform=42796,
                      kStaggeringRoar=42708,kCleave=42724,kSmash=42669,kEnrage=42705,kAnnhylde=24068,kThrow=23997,
                      kSummonValkyrCarried=42912,kDreadfulRoarCarried=42729,kDarkSmashCarried=42723,kShadowAxeCarried=42749 };
    enum : uint8_t { kYellAggro1=0,kYellKill1=1,kYellDead1=2,kYellAggro2=3,kYellKill2=4,kYellDead2=5,kEmoteRoar=6,kAnnhyldeYell2=1 };
    enum : uint32_t { evStartResurrection=1,evYellDead1,evValkyrMove,evAnnhyldeYell,evValkyrBeam,evResurrectionBall,evResurrectionHeal,
                      evMorphToUndead,evStartPhase2,evUnroot,evRoar,evCleaveOrWoe,evSmash,evEnrageOrAxe,evAxeReturn,evAxePickup };
    bool undead=false,feign=false;uint64_t valkyr=0,axe=0;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        if(engaged())return;
        undead=false;feign=false;valkyr=0;axe=0;removeAllAuras();
        setUnitFlag(kLocalUnitFlagNotSelectable,false);setCombatMovement(true);
    }
    void normalEvents() {
        events.reset();
        events.schedule(evRoar,15000);events.schedule(evCleaveOrWoe,2000);events.schedule(evSmash,5000);events.schedule(evEnrageOrAxe,10000);
    }
    void justEngagedWith(uint64_t) override {normalEvents();talk(kYellAggro1);_justEngagedWith();}
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        if(feign){if(damage>=me().health)damage=me().health?me().health-1:0;return;}
        if(!undead&&damage>=me().health) {
            damage=me().health-1;
            interruptNonMeleeSpells();removeAllAuras();
            setUnitFlag(kLocalUnitFlagNotSelectable,true);setCombatMovement(false);stopMoving();
            feign=true;events.reset();
            events.schedule(evStartResurrection,1000);events.schedule(evYellDead1,1);
            return;
        }
        LocalBossAI::damageTaken(attacker,damage);
    }
    void justSummoned(LocalRealmNpc& s) override {
        summons.push_back(s.guid);
        if(s.entry==kAnnhylde)valkyr=s.guid;
        else if(s.entry==kThrow)axe=s.guid;
    }
    void killedUnit(uint64_t) override {talk(undead?kYellKill1:kYellKill2);}
    void justDied(uint64_t k) override {LocalBossAI::justDied(k);talk(kYellDead2);}
    void enterEvadeMode() override {setCombatMovement(true);LocalBossAI::enterEvadeMode();}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);scheduler.update(diff);
        if(casting())return;
        auto* v=creatureUnit(valkyr);
        switch(events.execute()) {
            case evYellDead1:talk(kYellDead1);break;
            case evStartResurrection:
                summon(kAnnhylde,me().x,me().y,me().z+35.f,me().orientation,kLocalSummonManual,0);
                events.schedule(evValkyrBeam,7000);events.schedule(evValkyrMove,1);events.schedule(evAnnhyldeYell,3000);
                break;
            case evValkyrMove:if(v)g.npcMovePoint(*v,1,v->x,v->y,v->z-15.f);break;
            case evAnnhyldeYell:if(v)talkOf(*v,kAnnhyldeYell2);break;
            case evValkyrBeam:if(v)castSpellBy(*v,guid,kResurrectionBeam);events.schedule(evResurrectionBall,4000);break;
            case evResurrectionBall:doCastSelf(kResurrectionBall,true);events.schedule(evResurrectionHeal,4000);break;
            case evResurrectionHeal:
                removeAurasDueToSpell(kResurrectionBall);doCastSelf(kResurrectionHeal,true);feign=false;
                events.schedule(evMorphToUndead,3000);
                break;
            case evMorphToUndead:doCastSelf(kIngvarTransform,true);undead=true;events.schedule(evStartPhase2,1000);break;
            case evStartPhase2:
                if(v){despawnOrUnsummon(*v);valkyr=0;}
                setUnitFlag(kLocalUnitFlagNotSelectable,false);setCombatMovement(true);
                dreadfulRoar();talk(kYellAggro2);
                normalEvents();
                break;
            case evUnroot:setCombatMovement(true);break;
            case evRoar:
                talk(kEmoteRoar);
                if(!undead)doCastAOE(kStaggeringRoar);else dreadfulRoar();
                events.repeat(urand(15000,20000));
                break;
            case evCleaveOrWoe:
                if(axe){events.repeat(3000);break;}
                if(!undead)doCastVictim(kCleave);
                events.repeat(urand(3000,7000));
                break;
            case evSmash:
                if(axe){events.repeat(3000);break;}
                setCombatMovement(false);stopMoving();
                if(!undead)doCastAOE(kSmash);else darkSmash();
                events.repeat(urand(9000,11000));events.reschedule(evUnroot,3750);
                break;
            case evEnrageOrAxe:
                if(!undead){doCastSelf(kEnrage);events.repeat(10000);}
                else {
                    if(auto* p=playerUnit(selectTarget(Select::Random,0,70.f,true)))summon(kThrow,p->x,p->y,p->z,0.f,kLocalSummonManual,0);
                    events.repeat(35000);events.reschedule(evAxeReturn,10000);
                }
                break;
            case evAxeReturn:if(auto* a=creatureUnit(axe))g.npcMovePoint(*a,0,me().x,me().y,me().z);events.reschedule(evAxePickup,1500);break;
            case evAxePickup:if(auto* a=creatureUnit(axe))despawnOrUnsummon(*a);axe=0;break;
            default:break;
        }
        if(!feign)doMeleeAttackIfReady();
    }
    void dreadfulRoar(){osony::carriedDamageAround(*this,me().x,me().y,me().z,60.f,kDreadfulRoarCarried,32,3064,3938);}
    void darkSmash() {
        for(auto* p:osony::instancePlayers(*this)) {
            const float d2=distance2(p->x,p->y,p->z,me().x,me().y,me().z);
            if(d2<=10.f*10.f&&osony::inFront(me(),p->x,p->y,float(M_PI)/3.f))osony::carriedDamage(*this,*p,kDarkSmashCarried,32,8751,11251);
            if(d2<=200.f*200.f)osony::carriedDamage(*this,*p,kDarkSmashCarried,32,1751,2251);
        }
    }
};

// ================================================================ the Violet Hold

// port 29364 npc_vh_void_sentry Northrend/VioletHold/boss_zuramat.cpp
// Void Sentry (NullCreatureAI): every 5 s it kills itself unless its summoner lives. Dead, it goes with its timed-or-dead
// summon (the reference's DespawnOrUnsummon(5s)).
// Deviations: it stands in the normal phase (the reference's phase 16, seen only under Void Shift), its Void Sentry ball
// (29365) is not summoned. 4.1899 its death clears the instance's DATA_ACHIEV (A Void Dance).
struct PortVoidSentry : LocalCreatureAI {
    uint32_t checkMs=5000;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(0);setCombatMovement(false);checkMs=5000;}
    void updateAI(uint32_t diff) override {
        if(checkMs>diff){checkMs-=diff;return;}
        checkMs=5000;
        const auto* s=creatureUnit(me().npcSummoner);
        if(!s||s->dead)g.npcKillSelf(me(),players());
    }
    void justDied(uint64_t) override {setInstanceCriteria(7320,7587,false);} // 4.1899 SetData(DATA_ACHIEV, 0)
};

// port 29314 boss_zuramat Northrend/VioletHold/boss_zuramat.cpp
// Zuramat the Obliterator. JustEngagedWith: his aggro line, Shroud of Darkness at 5-7 s (20 s, his shield line), Void
// Shift at a random character within 60 yd at 23-25 s (18-22 s), Summon Void Sentry at 10 s (12 s). No aggro by sight
// (the prison event releases him); an evade makes him not attackable. A slay and a death line.
// Deviations:
//  * Void Shift 54361 (refused) is carried: 751 shadow every second for 5 s at the character; no phase shift, no whisper.
//  * Summon Void Sentry 54369 (refused) is carried: a Void Sentry within 15 yd of him (timed 300 s).
//  * The instance's trash list is not kept. 4.1899 his engage sets DATA_ACHIEV (A Void Dance; a Void Sentry's death clears it).
struct PortZuramat : LocalBossAI {
    enum : uint32_t { kShroudOfDarkness=54524,kVoidSentry=29364,kVoidShiftCarried=54361,kSummonSentryCarried=54369 };
    enum : uint8_t { kSayAggro=0,kSaySlay=1,kSayDeath=2,kSayShield=4 };
    enum : uint32_t { evShroud=1,evVoidShift,evSentry };
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);_justEngagedWith();
        setInstanceCriteria(7320,7587,true); // 4.1899 SetData(DATA_ACHIEV, 1): _achievementCompleted, both criteria
        events.reschedule(evShroud,urand(5000,7000));events.reschedule(evVoidShift,urand(23000,25000));events.reschedule(evSentry,10000);
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evShroud:doCastSelf(kShroudOfDarkness);talk(kSayShield);events.repeat(20000);break;
            case evVoidShift:
                if(const uint64_t t=selectTarget(Select::Random,0,60.f,true))
                    for(uint32_t i=1;i<=5;++i)scheduler.schedule(1000*i,[this,t](LocalTaskContext&){
                        if(auto* p=playerUnit(t))osony::carriedDamage(*this,*p,kVoidShiftCarried,32,751,751);
                    });
                events.repeat(urand(18000,22000));
                break;
            case evSentry: {
                const float a=float(urand(0,628))/100.f,r=float(urand(3,15));
                summon(kVoidSentry,me().x+r*std::cos(a),me().y+r*std::sin(a),me().z,a,kLocalSummonTimedOrDead,300000);
                events.repeat(12000);
                break;
            }
            default:break;
        }
    }
    void justDied(uint64_t k) override {talk(kSayDeath);LocalBossAI::justDied(k);}
    void killedUnit(uint64_t v) override {if(v!=guid)talk(kSaySlay);}
    void moveInLineOfSight(uint64_t) override {}
    void enterEvadeMode() override {setUnitFlag(kLocalUnitFlagNonAttackable,true);_enterEvadeMode();}
};

// ================================================================ the Halls of Lightning

// port 29240 npc_stormforged_lieutenant Northrend/Ulduar/HallsOfLightning/boss_bjarngrim.cpp
// Stormforged Lieutenant. JustEngagedWith: Arc Weld at 2 s (20 s), Renew Steel at General Bjarngrim at 10-11 s
// (10-14 s, while he lives).
// Deviations: Arc Weld 59085 (a periodic trigger of a dummy, refused) is not cast; Renew Steel 52774 (refused) is carried as
// its effect: Bjarngrim healed 11 % of his maximum health every 2 s for 6 s.
struct PortStormforgedLieutenant : LocalCreatureAI {
    enum : uint32_t { kBjarngrim=28586,kRenewSteelCarried=52774,evRenewSteel=1 };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reset();}
    void justEngagedWith(uint64_t) override {events.schedule(evRenewSteel,urand(10000,11000));}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);scheduler.update(diff);
        if(casting())return;
        if(events.execute()==evRenewSteel) {
            const uint64_t b=me().npcSummoner;
            for(uint32_t i=1;i<=3;++i)scheduler.schedule(2000*i,[this,b](LocalTaskContext&){
                if(auto* m=creatureUnit(b);m&&!m->dead&&m->entry==kBjarngrim)m->health=std::min<uint64_t>(m->maxHealth,m->health+m->maxHealth*11/100);
            });
            events.repeat(urand(10000,14000));
        }
        doMeleeAttackIfReady();
    }
};

// port 28586 boss_bjarngrim Northrend/Ulduar/HallsOfLightning/boss_bjarngrim.cpp
// General Bjarngrim (npc_escortAI). Out of combat he walks his seven waypoints in a loop (10 s waits at points 1, 2,
// 4 and 5), Temporary Electrical Charge 2.5 s after points 1 and 4 and off at points 3 and 6. Reset: his two Stormforged
// Lieutenants summoned 4-12 yd from him and following (3 yd, angles 2.5 / 3.78), his auras removed, Battle Stance.
// JustEngagedWith: the zone in combat, his aggro line, a stance rolled from Battle, the stance change every 20 s, and the
// stance events (each stance's events wait 20 s while another stance holds): Defensive - Knock Away at 16 s (20-21 s),
// Ironform at 12 s (18-23 s); Berserker - Intercept at a random target within 40 yd at 23 s (30 s), Cleave at 25 s (25 s),
// Whirlwind at 26 s (25 s); Battle - Pummel at 5 s (10-11 s), Mortal Strike at 24 s (10 s), Slam at 30 s (10-12 s).
// A slay line for a character, a death line.
// Deviations:
//  * The stance auras 41105-41107, Spell Reflection 36096 and Charge Up 52098 are refused and not cast; the weapon swaps
//    are not shown.
//  * The waypoints are walked by the port (point moves) rather than an escort path.
struct PortBjarngrim : LocalBossAI {
    enum : uint32_t { kDefensiveStance=53790,kPummel=12555,kKnockAway=52029,kIronform=52022,kBerserkerStance=53791,kMortalStrike=16856,
                      kWhirlwind=52027,kBattleStance=53792,kIntercept=58769,kCleave=15284,kSlam=52026,kTemporaryCharge=52092,kLieutenant=29240 };
    enum : uint8_t { kSayAggro=0,kSayDefensive=1,kSayBattle=2,kSayBerserker=3,kSaySlay=4,kSayDeath=5 };
    enum : uint8_t { kDefensive=1,kBerserker=2,kBattle=3 };
    enum : uint32_t { evChangeStance=1,evKnock=13,evIronform=14,evMortalStrike=21,evWhirlwind=22,evIntercept=31,evCleave=32,evSlam=33,evPummel=12,evChargeUp=51 };
    static constexpr float kWaypoints[7][4]={{1262.0f,-26.9f,33.5f,10000},{1262.18f,99.3f,33.5f,10000},{1262.0f,-26.9f,33.5f,0},
        {1332.0f,-26.6f,40.18f,10000},{1395.092f,36.6425f,50.038f,10000},{1332.0f,-26.6f,40.18f,0},{1262.0f,-26.9f,33.5f,0}};
    uint8_t stance=kBattle,wp=0;uint32_t waitMs=0;bool moving=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        if(engaged())return;
        for(uint8_t i=0;i<2;++i)if(auto* d=summon(kLieutenant,me().x+float(urand(4,12)),me().y+float(urand(4,12)),me().z,me().orientation,kLocalSummonManual,0))
            g.smartSetFollow(*d,guid,3.f,i==0?2.5f:3.78f,0,0,0,false);
        removeAllAuras();doCastSelf(kBattleStance,true);stance=kBattle;
        moving=false;waitMs=1;
    }
    void walkNext() {wp=uint8_t(wp%7);movePoint(wp+1,kWaypoints[wp][0],kWaypoints[wp][1],kWaypoints[wp][2]);moving=true;}
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||!id||id>7||engaged())return;
        moving=false;
        if(id==1||id==4)events.reschedule(evChargeUp,2500);
        else if(id==2||id==5)events.cancel(evChargeUp);
        else if(id==3||id==6)removeAurasDueToSpell(kTemporaryCharge);
        waitMs=std::max<uint32_t>(1,uint32_t(kWaypoints[id-1][3]));wp=uint8_t(id%7);
    }
    void justEngagedWith(uint64_t) override {
        setInCombatWithZone();talk(kSayAggro);
        events.reset();rollStance(kBattle);
        events.schedule(evChangeStance,20000);
        events.schedule(evKnock,16000,kDefensive);events.schedule(evIronform,12000,kDefensive);
        events.schedule(evIntercept,23000,kBerserker);events.schedule(evCleave,25000,kBerserker);events.schedule(evWhirlwind,26000,kBerserker);
        events.schedule(evPummel,5000,kBattle);events.schedule(evMortalStrike,24000,kBattle);events.schedule(evSlam,30000,kBattle);
        _justEngagedWith();
        setInstanceCriteria(6835,0,unitHasAura(guid,kTemporaryCharge)); // 4.1895 DATA_BJARNGRIM_ACHIEVEMENT: Lightning Struck
    }
    void killedUnit(uint64_t v) override {if(playerUnit(v))talk(kSaySlay);}
    void justDied(uint64_t k) override {talk(kSayDeath);LocalBossAI::justDied(k);}
    void removeStance(uint8_t s){removeAurasDueToSpell(s==kDefensive?kDefensiveStance:s==kBerserker?kBerserkerStance:kBattleStance);}
    void rollStance(uint8_t s) {
        if(urand(0,1))s=uint8_t(s==3?1:s+1);else s=uint8_t(s==1?3:s-1);
        switch(s) {
            case kDefensive:talk(kSayDefensive);doCastSelf(kDefensiveStance,true);events.delayEvents(20000,kBerserker);events.delayEvents(20000,kBattle);break;
            case kBerserker:talk(kSayBerserker);doCastSelf(kBerserkerStance,true);events.delayEvents(20000,kDefensive);events.delayEvents(20000,kBattle);break;
            default:talk(kSayBattle);doCastSelf(kBattleStance,true);events.delayEvents(20000,kBerserker);events.delayEvents(20000,kDefensive);break;
        }
        stance=s;
    }
    void updateAI(uint32_t diff) override {
        events.update(diff);
        if(!engaged()) {
            if(events.execute()==evChargeUp)doCastSelf(kTemporaryCharge,true);
            if(!moving&&waitMs){if(waitMs>diff)waitMs-=diff;else{waitMs=0;walkNext();}}
            return;
        }
        if(!updateVictim())return;
        scheduler.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evChangeStance:removeStance(stance);rollStance(stance);events.repeat(20000);break;
                case evChargeUp:doCastSelf(kTemporaryCharge,true);break;
                case evPummel:doCastVictim(kPummel);events.repeat(urand(10000,11000));break;
                case evKnock:doCastAOE(kKnockAway);events.repeat(urand(20000,21000));break;
                case evIronform:doCastSelf(kIronform,true);events.repeat(urand(18000,23000));break;
                case evMortalStrike:doCastVictim(kMortalStrike);events.repeat(10000);break;
                case evWhirlwind:doCastSelf(kWhirlwind,true);events.repeat(25000);break;
                case evIntercept:doCastRandomTarget(kIntercept,0,40.f,false,true);events.repeat(30000);break;
                case evCleave:doCastVictim(kCleave);events.repeat(25000);break;
                case evSlam:doCastVictim(kSlam);events.repeat(urand(10000,12000));break;
                default:break;
            }
            if(casting())return;
        }
        doMeleeAttackIfReady();
    }
};
