// raid block: Karazhan's Nightbane and Shade of Aran, Hyjal's Archimonde.
// Each boss with its refused spells carried by the port itself (the generator keeps them refused: their spell scripts,
// persistent area auras and procs have no general runtime support); the admitted spells are cast as in the reference.

// ---------------------------------------------------------------- 4.1530 Karazhan: the Shade of Aran

// port 16524 boss_shade_of_aran EasternKingdoms/Karazhan/boss_shade_of_aran.cpp
/// 4.1530 boss_shade_of_aran (BossAI, DATA_ARAN). Reset: full mana, the library door (184517) open, the 40 % check (his
/// elementals line and the four Summon Water Elemental casts 29962 / 37051-37053). Engaged: his line; the library door shut
/// 15 s later; every 2 s from 1 s, not drinking and not casting, one of Arcane Missiles / Fireball / Frostbolt he can pay at a
/// random target within 100 yd, else Mana Potion when the last one costs more than his mana; every 5-20 s from 5 s Counterspell
/// (29961) or Chains of Ice at a random target; every 35-40 s from 6 s a super spell other than the last one after Blink
/// Center: Arcane Explosion (his two lines, Magnetic Pull 32265 and Mass Slow 30035 first), Flame Wreath or Blizzard (their
/// lines); at 12 minutes and every minute after five Shadows of Aran (18254) and his time-over line. Below 13.5 % mana, once:
/// passive, his drink line, Conjure Water 3 s later, Drink 6 s later, 12 s later aggressive with 32000 mana less than full
/// and Pyroblast; damage while he drinks ends it early (Pyroblast 1 s later). He evades 45 yd or more from the room's centre;
/// slay and death lines, the door open at his death.
/// The refused spells are the port's: Blink Center (29967) a near teleport to the room's centre; Flame Wreath (30004, its
/// spell script) at most three random characters within 100 yd after the 5 s cast, a 3 yd ring (29946) at each for 20 s -
/// a character inside a ring that leaves it before its end runs through the flames: 1 s later Flame Wreath's explosion
/// (29949: 3238-3762 fire damage to every character within 45 yd of it); Summon Blizzard (29969) after its 2 s cast
/// starts the room's Blizzard creature (17161, PortAranBlizzard). Not kept (deviations): Mass Polymorph (29963, refused) before
/// the drink - his drink line and the rest of the drink run; the explosion's knockback and its safe fall (29950); the curse of
/// tongues / mind-numbing immunities; Atiesh's reaction; chasing at 45 yd (he chases into melee); the stand states; damage
/// over time ends the drink too (the reference: direct damage only).
struct PortShadeOfAran : LocalBossAI {
    enum : uint32_t { kFrostbolt=29954, kFireball=29953, kArcaneMissile=29955, kChainsOfIce=29991, kMassSlow=30035,
                      kFlameWreath=30004, kCounterspell=29961, kPlayerPull=32265, kArcaneExplosion=29973, kConjure=29975,
                      kDrink=30024, kPotion=32453, kPyroblast=29978, kElemental1=29962, kElemental2=37051, kElemental3=37052,
                      kElemental4=37053, kSummonBlizzard=29969, kFlameWreathExplosion=29949, kShadowOfAran=18254,
                      kBlizzard=17161, kLibraryDoor=184517, kDataAran=6, kSchoolFire=4 };
    enum : uint8_t { kSayAggro=0, kSayFlameWreath=1, kSayBlizzard=2, kSayExplosion=3, kSayDrink=4, kSayElementals=5,
                     kSayKill=6, kSayTimeOver=7, kSayDeath=8, kEmoteArcaneExplosion=10 };
    enum : uint8_t { kGroupDrinking=1 };
    static constexpr float kCenterX=-11158.f, kCenterY=-1920.f;
    struct Ring { float x,y,z; uint32_t life; std::vector<uint64_t> inside; };
    struct Pending { uint64_t guid; uint32_t ms; };
    std::vector<Ring> rings; std::vector<Pending> explosions;
    uint32_t lastSuperSpell=0,currentNormalSpell=0;
    bool drinking=false,hasDrunk=false;
    LocalTaskScheduler drinkScheduler;
    using LocalBossAI::LocalBossAI;
    void openDoor(bool open){g.instanceHandleGameObject(me().mapId,me().instanceId,kLibraryDoor,open);}
    void reset() override {
        LocalBossAI::reset();
        if(me().npcManaReady)me().npcMana=me().npcMaxMana;
        drinkScheduler.cancelAll();rings.clear();explosions.clear();
        lastSuperSpell=0;currentNormalSpell=0;drinking=false;hasDrunk=false;
        openDoor(true);
        scheduleHealthCheck({40},[this]{
            talk(kSayElementals);
            for(const uint32_t s:{uint32_t(kElemental1),uint32_t(kElemental2),uint32_t(kElemental3),uint32_t(kElemental4)})doCastAOE(s,true);
        });
    }
    bool aranInRoom() const {const float dx=self->x-kCenterX,dy=self->y-kCenterY;return dx*dx+dy*dy<45.f*45.f;}
    void killedUnit(uint64_t) override {talk(kSayKill);}
    void justDied(uint64_t killer) override {talk(kSayDeath);LocalBossAI::justDied(killer);openDoor(true);}
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalBossAI::damageTaken(attacker,damage);
        if(damage&&drinking&&me().npcReactState==0) {
            removeAurasDueToSpell(kDrink);setReactState(2);
            if(me().npcManaReady)me().npcMana=me().npcMaxMana>32000?me().npcMaxMana-32000:0;
            drinkScheduler.cancelGroup(kGroupDrinking);
            drinkScheduler.schedule(1000,[this](LocalTaskContext&){doCastSelf(kPyroblast,false);drinking=false;});
        }
    }
    void checkDrink() {
        if(hasDrunk||!me().npcManaReady||!me().npcMaxMana||float(me().npcMana)*100.f/float(me().npcMaxMana)>=13.5f)return;
        hasDrunk=true;setReactState(0);
        drinkScheduler.scheduleGroup(0,kGroupDrinking,[this](LocalTaskContext&){
            interruptNonMeleeSpells();removeAurasDueToSpell(kArcaneMissile);talk(kSayDrink);
            drinking=true; // Mass Polymorph (29963) is refused and not cast
        }).scheduleGroup(3000,kGroupDrinking,[this](LocalTaskContext&){doCastSelf(kConjure);
        }).scheduleGroup(6000,kGroupDrinking,[this](LocalTaskContext&){doCastSelf(kDrink);
        }).scheduleGroup(12000,kGroupDrinking,[this](LocalTaskContext&){
            setReactState(2);
            if(me().npcManaReady)me().npcMana=me().npcMaxMana>32000?me().npcMaxMana-32000:0;
            doCastSelf(kPyroblast);drinkScheduler.cancelGroup(kGroupDrinking);drinking=false;
        });
    }
    void blinkCenter(){nearTeleportTo(kCenterX,kCenterY,me().z,me().orientation);} // 29967 (refused): TARGET_DEST_DB
    void flameWreath() {
        std::vector<uint64_t> targets;
        for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&
                                 distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=100.f*100.f)targets.push_back(p->guid);
        while(targets.size()>3)targets.erase(targets.begin()+urand(0,uint32_t(targets.size())-1)); // RandomResize(3)
        for(const uint64_t t:targets)if(auto* p=playerUnit(t))rings.push_back({p->x,p->y,p->z,20000,{}});
    }
    void startBlizzard(){if(auto* b=findNearestCreature(kBlizzard,150.f))doActionOf(*b,1);}
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        talk(kSayAggro);
        scheduler.schedule(15000,[this](LocalTaskContext&){openDoor(false);});
        scheduler.schedule(1000,[this](LocalTaskContext& c){
            if(!drinking) {
                std::vector<uint32_t> normal{kArcaneMissile,kFireball,kFrostbolt};
                bool cast=false;
                while(!normal.empty()&&!cast) {
                    const size_t i=urand(0,uint32_t(normal.size())-1);
                    currentNormalSpell=normal[i];
                    cast=doCastRandomTarget(currentNormalSpell,0,100.f);
                    normal.erase(normal.begin()+i);
                }
                if(!cast&&me().npcManaReady&&me().npcMana<20000)doCastSelf(kPotion); // the spells' cost unpaid: Mana Potion
            }
            c.repeat(2000);
        });
        scheduler.schedule(5000,[this](LocalTaskContext& c){
            if(!drinking){if(urand(0,1))doCastSelf(kCounterspell);else doCastRandomTarget(kChainsOfIce);}
            c.repeat(5000,20000);
        });
        scheduler.schedule(6000,[this](LocalTaskContext& c){
            if(!drinking) {
                blinkCenter();
                std::vector<uint32_t> allowed;
                for(const uint32_t s:{uint32_t(kSummonBlizzard),uint32_t(kArcaneExplosion),uint32_t(kFlameWreath)})if(s!=lastSuperSpell)allowed.push_back(s);
                lastSuperSpell=allowed[urand(0,uint32_t(allowed.size())-1)];
                interruptNonMeleeSpells();
                switch(lastSuperSpell) {
                    case kArcaneExplosion:
                        talk(kSayExplosion);talk(kEmoteArcaneExplosion);
                        doCastSelf(kPlayerPull,true);doCastSelf(kMassSlow,true);doCastAOE(kArcaneExplosion);
                        break;
                    case kFlameWreath:
                        talk(kSayFlameWreath);
                        scheduler.schedule(5000,[this](LocalTaskContext&){flameWreath();}); // 30004's 5 s cast, then its AfterCast
                        break;
                    case kSummonBlizzard:
                        talk(kSayBlizzard);
                        scheduler.schedule(2000,[this](LocalTaskContext&){startBlizzard();}); // 29969's 2 s cast, then the SPELLHIT
                        break;
                }
            }
            c.repeat(35000,40000);
        });
        scheduler.schedule(12u*60000u,[this](LocalTaskContext& c){
            // TEMPSUMMON_TIMED_DESPAWN_OUT_OF_COMBAT 5 s; SetFaction(his faction) is not carried (the shade's own hostile
            // template faction stays).
            for(int i=0;i<5;++i)if(auto* s=summon(kShadowOfAran,me().x,me().y,me().z,me().orientation,kLocalSummonTimedOutOfCombat,5000))
                if(victim())attackStart(*s,victim());
            talk(kSayTimeOver);
            c.repeat(60000);
        });
    }
    void tickRings(uint32_t diff) {
        for(auto& r:rings) {
            r.life=r.life>diff?r.life-diff:0;
            for(auto* p:players()) {
                if(!p||p->dead||!p->health||p->mapId!=me().mapId||p->instanceId!=me().instanceId)continue;
                const bool in=(p->x-r.x)*(p->x-r.x)+(p->y-r.y)*(p->y-r.y)<=9.f&&std::fabs(p->z-r.z)<=5.f;
                const auto it=std::find(r.inside.begin(),r.inside.end(),p->guid);
                if(in&&it==r.inside.end())r.inside.push_back(p->guid);
                else if(!in&&it!=r.inside.end()&&r.life) {
                    r.inside.erase(it);explosions.push_back({p->guid,1000}); // spell_flamewreath_aura: 29947, then 29949 1 s later
                }
            }
        }
        std::erase_if(rings,[](const Ring& r){return r.life==0;});
        for(auto& e:explosions)e.ms=e.ms>diff?e.ms-diff:0;
        for(const auto& e:explosions)if(!e.ms)if(auto* origin=playerUnit(e.guid)) {
            for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&
                                   distance2(p->x,p->y,p->z,origin->x,origin->y,origin->z)<=45.f*45.f)
                g.npcAuraDamage(me(),*p,kFlameWreathExplosion,kSchoolFire,3238+urand(0,524),players(),false);
        }
        std::erase_if(explosions,[](const Pending& e){return e.ms==0;});
    }
    void updateAI(uint32_t diff) override {
        drinkScheduler.update(diff);
        tickRings(diff);
        if(!updateVictim())return;
        if(!aranInRoom()){enterEvadeModeOf(me());return;}
        checkDrink();
        scheduler.update(diff);
        if(!drinking)doMeleeAttackIfReady();
    }
};

// port 17161  smart_scripts (Blizzard (Shade of Aran))
/// (AzerothCore at the pin has no npc_shade_of_aran_blizzard: the creature is SmartAI; this port carries its three rows.)
/// 4.1530 the Shade of Aran's Blizzard creature (its own SmartAI rows: SPELLHIT 29969 sets phase 1, phase 1 casts Blizzard
/// 29951 at itself every 2 s, 20 s later phase 0), patrolling its creature_addon path. Summon Blizzard is refused, so Aran's
/// port starts it with DoAction(1). Blizzard (29951, a persistent area aura) is refused too: each cast leaves a 13 yd patch
/// for 10 s that deals 1313-1687 frost damage every 2 s to each character in it. Not kept: Blizzard's 65 % slow.
struct PortAranBlizzard : LocalCreatureAI {
    enum : uint32_t { kBlizzard=29951, kSchoolFrost=16 };
    struct Patch { float x,y,z; uint32_t life,tick; };
    std::vector<Patch> patches;
    uint32_t activeMs=0,castMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(0);setUnitFlag(kLocalUnitFlagNotSelectable,true);}
    void doAction(int32_t action) override {if(action==1){activeMs=20000;castMs=1000;}}
    void updateAI(uint32_t diff) override {
        if(activeMs) {
            activeMs=activeMs>diff?activeMs-diff:0;
            if(castMs>diff)castMs-=diff;else{castMs=2000;patches.push_back({me().x,me().y,me().z,10000,2000});}
        }
        for(auto& pt:patches) {
            pt.life=pt.life>diff?pt.life-diff:0;
            if(pt.tick>diff){pt.tick-=diff;continue;}
            pt.tick=2000;
            for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&
                                     (p->x-pt.x)*(p->x-pt.x)+(p->y-pt.y)*(p->y-pt.y)<=13.f*13.f&&std::fabs(p->z-pt.z)<=10.f)
                g.npcAuraDamage(me(),*p,kBlizzard,kSchoolFrost,1313+urand(0,374),players(),false);
        }
        std::erase_if(patches,[](const Patch& pt){return pt.life==0;});
    }
};

// ---------------------------------------------------------------- 4.1530 Karazhan: Nightbane

// port 17225 boss_nightbane EasternKingdoms/Karazhan/boss_nightbane.cpp
/// 4.1530 boss_nightbane (BossAI, DATA_NIGHTBANE). Reset: not attackable and passive, the 75 / 50 / 25 % take-offs. The
/// Blackened Urn's use (go_blackened_urn, Nightbane not started and alive) starts his intro: his summon emote, 2 s later the
/// take-off 10 yd up, 4 s later his intro path (172250); its end flies to the landing spot, 3 s later attackable, aggressive
/// and in combat with the zone, 8 s later an evade with no character within 45 yd. Engaged: his line and the ground phase -
/// Charred Earth at a random character every 20 s from 18-25 s, Smoldering Breath on the tank every 20 s from 25-35 s,
/// Bellowing Roar every 32-40 s from 45 s, Tail Sweep at a random character behind him every 15 s from 12 s, Cleave every 6-12
/// s from 5 s, Fireball Barrage every 3 s from 25 s while a character stands farther than 40 yd. A take-off on the ground: his
/// air line, the ground events cancelled, a flight to the nearest of the four pre-fly points, on to the fly point (each next
/// leg as in the reference), there his breath emote, the air phase and its landing 35 s later. Air phase: 2 s in a threat
/// reset and Rain of Bones at a random character's spot with five Restless Skeletons there 2 s apart (each attacking his
/// victim), Smoking Blast at a random target every 6 s from 15 s, Smoking Blast at the tank every 1.5 s from 15.5 s,
/// Distracting Ash at a random character at 20 s, Fireball Barrage every 3 s from 14 s. Landing: his land line, the air
/// events cancelled, back over the pre-fly point and the west point, then the landing path (172251) - or, with a take-off
/// owed while flying, round again; the path's end: a threat reset, the land spot and the ground phase. He takes no lethal
/// damage before three air phases; an evade sends him home and he despawns there.
/// The refused spells are the port's: Fireball Barrage (30282, its target filter: characters out of 40 yd combat range)
/// 2550-3450 fire damage to each such character within 150 yd; Rain of Bones (37098, a periodic trigger of 37091 every 0.4 s
/// for 11 s at a destination) 352-408 physical damage every 0.4 s to each character within 6 yd of the spot; Summon Skeleton
/// (30170) a summon of 17261 at the spot (dead-despawn). Not kept: flying/gravity flags and the lift-off and land emotes,
/// the instance visibility range, the Masters' Terrace doors.
struct PortNightbane : LocalBossAI {
    enum : uint32_t { kCleave=30131, kTailSweep=25653, kSmolderingBreath=30210, kCharredEarth=30129, kBellowingRoar=36922,
                      kSmokingBlast=30128, kSmokingBlastT=37057, kRainOfBones=37098, kRainOfBonesDamage=37091,
                      kDistractingAsh=30130, kFireballBarrage=30282, kSkeleton=17261, kPathIntro=172250, kPathLanding=172251,
                      kSchoolFire=4, kSchoolPhysical=1 };
    enum : uint8_t { kEmoteSummon=0, kYellAggro=1, kYellAirPhase=2, kYellLandPhase=3, kEmoteBreath=4 };
    enum : uint8_t { kPhaseIntro=0, kPhaseGround=1, kPhaseFly=2, kPhaseTransition=3 };
    enum : uint8_t { kGroupGround=1, kGroupAir=2, kGroupLand=3 };
    enum : uint32_t { kPointIntroTakeOff=11, kPointIntroLand=12, kPointPreFlyEast=21, kPointPreFlySouth=22, kPointPreFlyWest=23,
                      kPointPreFly=24, kPointFly=31, kPointLandingPre=41, kPointLandingWest=42, kPointLand=51 };
    struct Pos { float x,y,z; };
    static constexpr Pos kHome{-11003.7f,-1760.19f,140.253f}, kIntroLand{-11142.712f,-1891.193f,92.25038f},
        kPreFlySouth{-11193.77f,-1921.983f,107.9845f}, kPreFlyEast{-11167.065f,-1976.3473f,109.91183f},
        kPreFlyWest{-11095.48f,-1866.5396f,107.868996f}, kPreFly{-11154.900391f,-1850.670044f,103.264999f},
        kFly{-11160.125f,-1870.683f,97.73876f}, kLand{-11162.231f,-1900.3287f,91.47627f};
    uint8_t phase=kPhaseIntro,airPhasesCompleted=0,takeOffWhileFlying=0,skeletonSpawnCounter=0;
    float bonesX=0,bonesY=0,bonesZ=0; uint32_t bonesMs=0,bonesTickMs=0;
    LocalTaskScheduler skeletonScheduler;
    using LocalBossAI::LocalBossAI;
    void moveTo(uint32_t point,const Pos& p){movePoint(point,p.x,p.y,p.z);}
    void reset() override {
        LocalBossAI::reset();
        skeletonScheduler.cancelAll();takeOffWhileFlying=0;airPhasesCompleted=0;bonesMs=0;
        setUnitFlag(kLocalUnitFlagNonAttackable,true);setReactState(0);
        scheduleHealthCheck({75,50,25},[this]{triggerHealthTakeOff();});
    }
    void enterEvadeMode() override {
        me().homeX=kHome.x;me().homeY=kHome.y;me().homeZ=kHome.z;
        LocalBossAI::enterEvadeMode();
    }
    void justReachedHome() override {despawnOrUnsummon(me());} // DespawnOnEvade
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        if(airPhasesCompleted<3&&damage>=me().health)damage=me().health?me().health-1:0;
        LocalBossAI::damageTaken(attacker,damage);
    }
    void justEngagedWith(uint64_t who) override {LocalBossAI::justEngagedWith(who);talk(kYellAggro);scheduleGround();}
    void doAction(int32_t action) override {
        if(action!=0)return; // ACTION_START_INTRO
        phase=kPhaseIntro;talk(kEmoteSummon);
        scheduler.schedule(2000,[this](LocalTaskContext&){movePoint(kPointIntroTakeOff,me().x,me().y,me().z+10.f);});
        scheduler.schedule(4000,[this](LocalTaskContext&){moveWaypoint(kPathIntro,false);});
    }
    void fireballBarrage() {
        // spell_nightbane_fireball_barrage: the area's characters out of 40 yd combat range.
        bool any=false;
        for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&distanceTo(p->guid)>40.f) {
            if(distance2(p->x,p->y,p->z,me().x,me().y,me().z)>150.f*150.f)continue;
            g.npcAuraDamage(me(),*p,kFireballBarrage,kSchoolFire,2550+urand(0,900),players(),false);any=true;
        }
        (void)any;
    }
    bool anyoneFar() {
        for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&distanceTo(p->guid)>40.f)return true;
        return false;
    }
    bool behind(uint64_t t){float d=angleTo(t)-me().orientation;while(d>3.14159265f)d-=6.2831853f;while(d<-3.14159265f)d+=6.2831853f;return std::fabs(d)>1.5707963f;}
    void scheduleGround() {
        scheduler.scheduleGroup(18000,25000,kGroupGround,[this](LocalTaskContext& c){doCastRandomTarget(kCharredEarth,0,100.f,true);c.repeat(20000);});
        scheduler.scheduleGroup(25000,35000,kGroupGround,[this](LocalTaskContext& c){doCastVictim(kSmolderingBreath);c.repeat(20000);});
        scheduler.scheduleGroup(45000,kGroupGround,[this](LocalTaskContext& c){doCastAOE(kBellowingRoar);c.repeat(32000,40000);});
        scheduler.scheduleGroup(12000,kGroupGround,[this](LocalTaskContext& c){
            if(const uint64_t t=selectTarget(Select::Random,0,100.f,true);t&&behind(t))doCast(t,kTailSweep);
            c.repeat(15000);
        });
        scheduler.scheduleGroup(5000,kGroupGround,[this](LocalTaskContext& c){doCastVictim(kCleave);c.repeat(6000,12000);});
        scheduler.scheduleGroup(25000,kGroupGround,[this](LocalTaskContext& c){if(anyoneFar())fireballBarrage();c.repeat(3000);});
    }
    void scheduleFly() {
        skeletonSpawnCounter=0;
        scheduler.scheduleGroup(2000,kGroupAir,[this](LocalTaskContext&){
            resetAllThreat();
            if(const uint64_t t=selectTarget(Select::Random,0,100.f)) {
                float x,y,z;if(!unitPosition(t,x,y,z))return;
                bonesX=x;bonesY=y;bonesZ=z;bonesMs=11000;bonesTickMs=400; // 37098 at the spot
                skeletonScheduler.schedule(50,[this](LocalTaskContext& c){
                    if(skeletonSpawnCounter<5) {
                        if(auto* s=summon(kSkeleton,bonesX,bonesY,bonesZ,me().orientation,kLocalSummonDead,0); s&&victim())attackStart(*s,victim());
                        ++skeletonSpawnCounter;c.repeat(2000);
                    }
                });
            }
        });
        scheduler.scheduleGroup(15000,kGroupAir,[this](LocalTaskContext& c){if(const uint64_t t=selectTarget(Select::Random))doCast(t,kSmokingBlastT);c.repeat(6000);});
        scheduler.scheduleGroup(15500,kGroupAir,[this](LocalTaskContext& c){if(victim())setFacing(angleTo(victim()));doCastVictim(kSmokingBlast);c.repeat(1500);});
        scheduler.scheduleGroup(20000,kGroupAir,[this](LocalTaskContext&){if(const uint64_t t=selectTarget(Select::Random,0,100.f,true))doCast(t,kDistractingAsh);});
        scheduler.scheduleGroup(14000,kGroupAir,[this](LocalTaskContext& c){if(anyoneFar())fireballBarrage();c.repeat(3000);});
    }
    void scheduleLand() {
        scheduler.scheduleGroup(35000,kGroupLand,[this](LocalTaskContext&){
            talk(kYellLandPhase);scheduler.cancelGroup(kGroupAir);phase=kPhaseTransition;moveTo(kPointLandingPre,kPreFly);
        });
    }
    void triggerHealthTakeOff() {
        if(phase!=kPhaseGround){++takeOffWhileFlying;return;}
        phase=kPhaseTransition;talk(kYellAirPhase);scheduler.cancelGroup(kGroupGround);interruptNonMeleeSpells();
        holdChase(true);
        const Pos* best=&kPreFly;uint32_t point=kPointPreFly;
        const auto d=[&](const Pos& p){return distance2(me().x,me().y,me().z,p.x,p.y,p.z);};
        if(d(kPreFlyEast)<d(*best)){best=&kPreFlyEast;point=kPointPreFlyEast;}
        if(d(kPreFlySouth)<d(*best)){best=&kPreFlySouth;point=kPointPreFlySouth;}
        if(d(kPreFlyWest)<d(*best)){best=&kPreFlyWest;point=kPointPreFlyWest;}
        moveTo(point,*best);
    }
    void pathEndReached(uint32_t pathId) override {
        if(pathId==kPathIntro) {
            scheduler.schedule(0,[this](LocalTaskContext&){moveTo(kPointIntroLand,kIntroLand);});
            scheduler.schedule(3000,[this](LocalTaskContext&){
                setUnitFlag(kLocalUnitFlagNonAttackable,false);setUnitFlag(kLocalUnitFlagNotSelectable,false);setUnitFlag(kLocalUnitFlagImmuneToPc,false);
                phase=kPhaseGround;setReactState(2);setInCombatWithZone();
            });
            scheduler.schedule(8000,[this](LocalTaskContext&){if(!selectNearbyPlayer(45.f))enterEvadeModeOf(me());});
        } else if(pathId==kPathLanding) {
            ++airPhasesCompleted;
            if(takeOffWhileFlying>0){--takeOffWhileFlying;scheduler.schedule(0,[this](LocalTaskContext&){moveTo(kPointPreFlySouth,kPreFlySouth);});}
            else scheduler.schedule(0,[this](LocalTaskContext&){
                resetAllThreat();moveTo(kPointLand,kLand);phase=kPhaseGround;scheduleGround();
            });
        }
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint)return;
        switch(id) {
            case kPointIntroLand:case kPointLand:holdChase(false);break; // DoStartMovement(victim)
            case kPointPreFlyEast:scheduler.schedule(0,[this](LocalTaskContext&){moveTo(kPointPreFlySouth,kPreFlySouth);});break;
            case kPointPreFlySouth:case kPointPreFlyWest:scheduler.schedule(0,[this](LocalTaskContext&){moveTo(kPointPreFly,kPreFly);});break;
            case kPointPreFly:scheduler.schedule(0,[this](LocalTaskContext&){moveTo(kPointFly,kFly);});break;
            case kPointFly:phase=kPhaseFly;talk(kEmoteBreath);scheduleFly();scheduleLand();break;
            case kPointLandingPre:scheduler.schedule(0,[this](LocalTaskContext&){moveTo(kPointLandingWest,kPreFlyWest);});break;
            case kPointLandingWest:
                if(takeOffWhileFlying>0){++airPhasesCompleted;--takeOffWhileFlying;scheduler.schedule(0,[this](LocalTaskContext&){moveTo(kPointPreFly,kPreFly);});}
                else scheduler.schedule(0,[this](LocalTaskContext&){moveWaypoint(kPathLanding,false);});
                break;
            default:break;
        }
    }
    void justSummoned(LocalRealmNpc& s) override {if(victim())attackStart(s,victim());summons.push_back(s.guid);}
    void tickBones(uint32_t diff) {
        if(!bonesMs)return;
        bonesMs=bonesMs>diff?bonesMs-diff:0;
        if(bonesTickMs>diff){bonesTickMs-=diff;return;}
        bonesTickMs=400;
        for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&
                                 (p->x-bonesX)*(p->x-bonesX)+(p->y-bonesY)*(p->y-bonesY)<=36.f&&std::fabs(p->z-bonesZ)<=6.f)
            g.npcAuraDamage(me(),*p,kRainOfBonesDamage,kSchoolPhysical,352+urand(0,56),players(),false);
    }
    void updateAI(uint32_t diff) override {
        scheduler.update(diff);skeletonScheduler.update(diff);tickBones(diff);
        if(!updateVictim())return;
        if(phase==kPhaseGround)doMeleeAttackIfReady();
    }
};

/// 4.1530 go_blackened_urn::OnGossipHello (194092): with Nightbane not started and alive, his intro (ACTION_START_INTRO).
void nightbaneUrnUsed(uint32_t mapId,uint32_t instanceId) {
    if(mapId!=532u||!instanceId||bossState(instanceId,11)!=kLocalBossNotStarted)return; // DATA_NIGHTBANE
    for(auto& m:npcs)if(m.entry==17225u&&m.mapId==mapId&&m.instanceId==instanceId&&!m.dead&&!m.npcDespawned&&!m.npcUnsummoned) {
        if(auto* ai=ensureCreatureAI(m,instancePortPlayers()))ai->doAction(0);
        return;
    }
}

// ---------------------------------------------------------------- 4.1530 Battle for Mount Hyjal: Archimonde

// port 17968 boss_archimonde Kalimdor/CavernsOfTime/BattleForMountHyjal/boss_archimonde.cpp
/// 4.1530 boss_archimonde (BossAI, DATA_ARCHIMONDE). Reset: hidden and passive until Azgalor is done, then (and when Azgalor's
/// death comes while he waits) visible, aggressive and channeling Drain World Tree (39140) at the Nordrassil channel target
/// (22418, summoned for 20 minutes); the 10 % check - the events cancelled, passive, Protection of Elune, his death line,
/// idle, an Ancient Wisp every 1.5 s at a random spot within 40 yd casting Ancient Spark at him (he dies at the 30th), Hand of
/// Death at the tank every 3 s. Engaged: his line and DATA_SPAWN_WAVES (the Night Elf wave, group 42); Air Burst at a random
/// target but the tank every 25-40 s from 25-35 s (the fear delayed 5 s, his line); Doomfire every 8 s - his line, a Doomfire
/// Spirit (18104) 15 yd away at a random angle facing him and a Doomfire (18095) following it, both for 27 s; Grip of the Legion
/// at a random character every 5-25 s from 25-35 s; within 75 yd of Nordrassil his enrage line and Hand of Death every 3 s;
/// Finger of Death at a random character every 3.5 s while no character is in melee range; Hand of Death every 3 s from 10
/// minutes; Fear every 42 s from 40 s. A character's death in the instance while he is engaged gives him a soul charge by its
/// class (red: mage, priest, warlock; yellow: death knight, paladin, rogue, warrior; green: druid, hunter, shaman) and 2-10 s
/// later Unleash Soul at the tank (one charge used: the first held of red, yellow, green, or with 50 % the last one). An evade
/// sends DATA_RESET_NIGHT_ELF. Slay line.
/// The refused spells are the port's: Doomfire (31945 -> 31943 -> 31944, spell_doomfire) - each second every character within
/// 6 yd of a Doomfire takes 2400 fire damage and Doomfire's burn: every 3 s for 45 s 2250 fire damage less 1/15 for each tick
/// gone (31969's custom damage), a new hit starting it over; the soul charges (32045 / 32051 / 32052, proc auras) as counts.
/// Not kept: Red Sky (32111: its spell script prevents its damage - a visual), Drain World Tree's answer (39141), the wisp's
/// Denouement (32124) and the Doomfire Spirit's collision (its 8 yd steps are straight).
struct PortArchimonde : LocalBossAI {
    enum : uint32_t { kProtectionOfElune=38528, kDrainWorldTree=39140, kFingerOfDeath=31984, kHandOfDeath=35354, kAirBurst=32014,
                      kGripOfTheLegion=31972, kDoomfireSpawn=32074, kDoomfireBurn=31944, kDoomfireDot=31969, kUnleashYellow=32054,
                      kUnleashGreen=32057, kUnleashRed=32053, kFear=31970, kAncientSpark=39349, kDoomfire=18095,
                      kDoomfireSpirit=18104, kAncientWisp=17946, kChannelTarget=22418, kDataAzgalor=3, kDataSpawnWaves=20,
                      kDataResetNightElf=24, kSchoolFire=4 };
    enum : uint8_t { kSayAggro=1, kSayDoomfire=2, kSayAirBurst=3, kSaySlay=4, kSayEnrage=5, kSayDeath=6 };
    enum : uint8_t { kGroupFear=1 };
    static constexpr float kNordX=5503.713f, kNordY=-3523.436f, kNordZ=1608.781f;
    struct Burn { uint64_t guid; uint32_t tick,next; };
    std::vector<Burn> burns;
    std::set<uint64_t> deadSeen;
    uint32_t charges[3]{}; // red, yellow, green
    uint8_t wispCount=0; bool isChanneling=false,enraged=false,active=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        wispCount=0;isChanneling=false;enraged=false;std::fill(std::begin(charges),std::end(charges),0u);burns.clear();deadSeen.clear();
        if(bossState(kDataAzgalor)!=kLocalBossDone){setVisible(false);setReactState(0);active=false;}
        else becomeActive();
        scheduleHealthCheck({10},[this]{
            scheduler.cancelAll();setReactState(0);doCastAOE(kProtectionOfElune,true);talk(kSayDeath);enraged=true;
            stopMoving();holdChase(true);
            scheduler.schedule(1000,[this](LocalTaskContext& c){
                if(wispCount>=30){g.npcKillSelf(me(),players());return;}
                const float wx=me().x+float(urand(0,39)),wy=me().y+float(urand(0,39));
                if(auto* w=summon(kAncientWisp,wx,wy,me().z,0.f,kLocalSummonManual,0)){castSpellBy(*w,me().guid,kAncientSpark);++wispCount;}
                c.repeat(1500);
            });
            scheduler.schedule(1500,[this](LocalTaskContext& c){doCastVictim(kHandOfDeath);c.repeat(3000);}); // Red Sky: a visual
        });
    }
    void becomeActive() {
        active=true;setReactState(2);setVisible(true);
        if(!isChanneling)if(auto* n=summon(kChannelTarget,kNordX,kNordY,kNordZ,0.f,kLocalSummonTimed,1200000)){doCast(n->guid,kDrainWorldTree);isChanneling=true;}
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        interruptNonMeleeSpells();talk(kSayAggro);
        scheduler.schedule(25000,35000,[this](LocalTaskContext& c){
            if(doCastRandomTarget(kAirBurst,1)){scheduler.delayGroup(kGroupFear,5000);talk(kSayAirBurst);}
            c.repeat(25000,40000);
        });
        scheduler.schedule(8000,[this](LocalTaskContext& c){doomfire();c.repeat(8000);});
        scheduler.schedule(25000,35000,[this](LocalTaskContext& c){doCastRandomTarget(kGripOfTheLegion);c.repeat(5000,25000);});
        scheduler.schedule(5000,[this](LocalTaskContext& c){
            const float dx=me().x-kNordX,dy=me().y-kNordY;
            if(dx*dx+dy*dy<75.f*75.f&&!enraged) {
                enraged=true;talk(kSayEnrage);
                scheduler.schedule(1000,[this](LocalTaskContext& c2){doCastVictim(kHandOfDeath);c2.repeat(3000);});
            }
            c.repeat(5000);
        });
        scheduler.schedule(5000,[this](LocalTaskContext& c){
            bool inRange=false;
            for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&withinMeleeRange(p->guid))inRange=true;
            if(!inRange)doCastRandomTarget(kFingerOfDeath);
            c.repeat(3500);
        });
        scheduler.schedule(10u*60000u,[this](LocalTaskContext& c){doCastVictim(kHandOfDeath);c.repeat(3000);});
        scheduler.scheduleGroup(40000,kGroupFear,[this](LocalTaskContext& c){doCastAOE(kFear);c.repeat(42000);});
        setInstanceData(kDataSpawnWaves,1);
        deadSeen.clear();
        for(auto* p:players())if(p&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&p->dead)deadSeen.insert(p->guid);
    }
    void killedUnit(uint64_t) override {talk(kSaySlay);}
    void enterEvadeMode() override {setInstanceData(kDataResetNightElf,1);LocalBossAI::enterEvadeMode();}
    void justSummoned(LocalRealmNpc& s) override {
        LocalBossAI::justSummoned(s);
        if(s.entry==kDoomfire)castSpellBy(s,s.guid,kDoomfireSpawn); // Doomfire (31945) is the port's: PortDoomfire
        else if(s.entry!=kAncientWisp)g.npcSetUnitFlags(s,kLocalUnitFlagNonAttackable|kLocalUnitFlagNotSelectable,true); // SetFaction(his) not carried
    }
    void doomfire() {
        talk(kSayDoomfire);
        const float angle=float(urand(0,62831))/10000.f;
        const float x=me().x+15.f*std::cos(angle),y=me().y+15.f*std::sin(angle);
        float o=angle+3.14159265f;if(o>6.2831853f)o-=6.2831853f;
        auto* spirit=summon(kDoomfireSpirit,x,y,me().z,o,kLocalSummonTimed,27000);
        if(!spirit)return;
        const uint64_t spiritGuid=spirit->guid;
        if(auto* fire=summon(kDoomfire,x,y,me().z,0.f,kLocalSummonTimed,27000)) {
            fire->npcReactState=0;
            if(auto* sp=creatureUnit(spiritGuid))sp->npcReactState=0;
            moveFollowBy(*fire,spiritGuid,0.f,0.f);
        }
    }
    /// spell_doomfire: 31944 at the character (2400 fire) and its burn started over.
    void doomfireHit(LocalRealmPlayer& p) {
        g.npcAuraDamage(me(),p,kDoomfireBurn,kSchoolFire,2400,players(),false);
        const auto it=std::find_if(burns.begin(),burns.end(),[&](const Burn& b){return b.guid==p.guid;});
        if(it!=burns.end()){it->tick=0;it->next=3000;}else burns.push_back({p.guid,0,3000});
    }
    void tickBurns(uint32_t diff) {
        for(auto& b:burns) {
            if(b.next>diff){b.next-=diff;continue;}
            b.next=3000;++b.tick;
            if(auto* p=playerUnit(b.guid);p&&!p->dead&&p->health) {
                const int32_t bp=2250;const int32_t damage=bp-int32_t(float(bp)*float(b.tick-1)/15.f);
                if(damage>0)g.npcAuraDamage(me(),*p,kDoomfireDot,kSchoolFire,uint32_t(damage),players(),false);
            }
        }
        std::erase_if(burns,[&](const Burn& b){auto* p=playerUnit(b.guid);return b.tick>=15||!p||p->dead;});
    }
    void unleashSoulCharge() {
        interruptNonMeleeSpells();
        static constexpr uint32_t kSpells[3]={kUnleashRed,kUnleashYellow,kUnleashGreen};
        std::vector<uint32_t> held;
        for(uint32_t n=0;n<3;++n)if(charges[n])held.push_back(n);
        if(held.empty())return;
        if(urand(0,1)){held.insert(held.begin(),held.back());held.pop_back();}
        --charges[held.front()];
        doCastVictim(kSpells[held.front()]);
    }
    void tickSoulCharges() {
        if(!engaged()||bossState(4)!=kLocalBossInProgress)return;
        for(auto* p:players()) {
            if(!p||p->mapId!=me().mapId||p->instanceId!=me().instanceId)continue;
            if(!p->dead){deadSeen.erase(p->guid);continue;}
            if(!deadSeen.insert(p->guid).second)continue;
            int color=-1;
            switch(p->classId) {
                case 8:case 5:case 9:color=0;break;          // mage, priest, warlock: red
                case 6:case 2:case 4:case 1:color=1;break;   // death knight, paladin, rogue, warrior: yellow
                case 11:case 3:case 7:color=2;break;         // druid, hunter, shaman: green
                default:break;
            }
            if(color<0)continue;
            ++charges[color];
            scheduler.schedule(2000,10000,[this](LocalTaskContext&){unleashSoulCharge();});
        }
    }
    void updateAI(uint32_t diff) override {
        if(!active&&!me().dead&&bossState(kDataAzgalor)==kLocalBossDone)becomeActive(); // Azgalor's death while he waits
        tickBurns(diff);
        tickSoulCharges();
        LocalBossAI::updateAI(diff);
    }
};

// port 18095 npc_doomfire Kalimdor/CavernsOfTime/BattleForMountHyjal/boss_archimonde.cpp
/// 4.1530 the Doomfire: passive, following its spirit; Doomfire's periodic trigger (31945 every 1 s, 31943's 6 yd area) hits
/// each character within 6 yd through Archimonde's port (31944 and its burn).
struct PortDoomfire : LocalCreatureAI {
    uint32_t tickMs=1000;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(0);}
    void updateAI(uint32_t diff) override {
        if(tickMs>diff){tickMs-=diff;return;}
        tickMs=1000;
        auto* archimonde=findNearestCreature(17968u,500.f);
        auto* ai=archimonde?dynamic_cast<PortArchimonde*>(g.creatureAI(*archimonde)):nullptr;
        if(!ai)return;
        for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&
                                 (p->x-me().x)*(p->x-me().x)+(p->y-me().y)*(p->y-me().y)<=36.f&&std::fabs(p->z-me().z)<=6.f)
            ai->doomfireHit(*p);
    }
};

// port 18104 npc_doomfire_spirit Kalimdor/CavernsOfTime/BattleForMountHyjal/boss_archimonde.cpp
/// 4.1530 npc_doomfire_spirit: 10 ms after its spawn it turns around and steps 1 yd, then every 1.6 s it turns by -45, 0 or
/// 45 degrees and steps 8 yd. Not kept: GetFirstCollisionPosition (no collision data: the step is straight).
struct PortDoomfireSpirit : LocalCreatureAI {
    uint32_t stepMs=10; bool first=true;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(0);}
    void step(float dist,float angle) {
        float o=me().orientation+angle;
        while(o<0.f)o+=6.2831853f;while(o>6.2831853f)o-=6.2831853f;
        nearTeleportTo(me().x+dist*std::cos(o),me().y+dist*std::sin(o),me().z,o);
    }
    void updateAI(uint32_t diff) override {
        if(stepMs>diff){stepMs-=diff;return;}
        if(first){first=false;step(1.f,3.14159265f);stepMs=10;return;}
        step(8.f,float(int32_t(urand(0,2))-1)*0.785402f);
        stepMs=1600;
    }
};

// port 17946 npc_ancient_wisp Kalimdor/CavernsOfTime/BattleForMountHyjal/boss_archimonde.cpp
/// 4.1530 npc_ancient_wisp: not attackable, takes no damage; every 1 s Ancient Spark at Archimonde (his Denouement 32124 below
/// 2 % or dead is refused and not cast).
struct PortAncientWisp : LocalCreatureAI {
    uint32_t sparkMs=1000;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setUnitFlag(kLocalUnitFlagNonAttackable,true);}
    void damageTaken(uint64_t,uint32_t& damage) override {damage=0;}
    void updateAI(uint32_t diff) override {
        if(sparkMs>diff){sparkMs-=diff;return;}
        sparkMs=1000;
        if(auto* a=findNearestCreature(17968u,500.f);a&&a->health*100u>=a->maxHealth*2u)doCast(a->guid,PortArchimonde::kAncientSpark);
    }
};
