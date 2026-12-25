// Sunwell Plateau part 4 boss ports (AzerothCore 4e80596, EasternKingdoms/SunwellPlateau): M'uru and Entropius
// (boss_muru.cpp: the Void Sentinel portals, the Shadowsword waves, Darkness and its Dark Fiends, Negative Energy, the
// Entropius phase with its Darkness and Black Holes) and Kil'jaeden (boss_kiljaeden.cpp: the controller with the Hands of
// the Deceiver, Kil'jaeden, the Felfire Portals and Shield Orbs, Kalecgos's story and the outro). Included by
// local_creature_ai.inc (Impl scope). The instance's part (the Orbs of the Blue Flight, Kil'jaeden's encounter state, the
// Power of the Blue Flight's drakes and their Shield of the Blue) is local_instance_ports.inc's Sunwell section.

static constexpr uint32_t kLocalSwpMuru=25741,kLocalSwpEntropius=25840,kLocalSwpDarkFiend=25744,kLocalSwpSingularity=25855,
    kLocalSwpDarknessNpc=25879,kLocalSwpVoidSentinel=25772,kLocalSwpVoidSpawn=25824,kLocalSwpPortalTarget=25770,
    kLocalSwpBerserker=25798,kLocalSwpFuryMage=25799,kLocalSwpKjController=25608,kLocalSwpKiljaeden=25315,
    kLocalSwpAnveena=26046,kLocalSwpKalecgosKj=25319,kLocalSwpHand=25588,kLocalSwpFelfirePortal=25603,
    kLocalSwpFelfireFiend=25598,kLocalSwpShieldOrb=25502,kLocalSwpReflection=25708,kLocalSwpArmageddonTarget=25735,
    kLocalSwpBlueDrake=25653;
static constexpr uint32_t kLocalSwpDataMuru=5,kLocalSwpDataKiljaeden=6;
/// 4.1546 the humanoids' and the Void Sentinel Summoner's floor: spell_gen_summon_target_floor (45978) drops the summon from the
/// portal target (78.5) to the ground; the room's ground is the humanoids' spell_target_position height (71.19 / 71.3).
static constexpr float kLocalSwpMuruFloorZ=71.25f;
static constexpr int32_t kLocalSwpActionControllerReset=100; // the controller's Reset (CreatureAI::EnterEvadeMode of a NullCreatureAI)
/// 4.1546 Black Hole Effect (46230, 4 s) on a character: the time its marker ends (the Singularities' shared HasAura check).
std::unordered_map<uint64_t,uint64_t> swpBlackHoleMarks;

/// 4.1546 a periodic timer that reached its tick (ms <= diff): the next period less the overshoot.
static uint32_t swpRearm(uint32_t ms,uint32_t period,uint32_t diff){const uint32_t over=diff-ms;return period>over?period-over:1;}
/// 4.1546 the living characters of a creature's instance within `range` of a point.
std::vector<LocalRealmPlayer*> swpPlayersNear(const LocalRealmNpc& n,float x,float y,float z,float range,const std::vector<LocalRealmPlayer*>& players) {
    std::vector<LocalRealmPlayer*> out;
    for(auto* p:players)if(p&&!p->dead&&!p->ghost&&p->health&&p->mapId==n.mapId&&p->instanceId==n.instanceId&&
                           distance2(p->x,p->y,p->z,x,y,z)<=range*range)out.push_back(p);
    return out;
}
/// 4.1546 InstanceScript::OnCreatureCreate's summon data (instance_sunwell_plateau's summonData): a creature of a listed entry
/// that appears in the instance goes to its owner's JustSummoned - the port's own summons pass there already, the others
/// (the Void Spawns of a Void Sentinel's death, the Felfire Portals of the Hands) are found here once.
void swpAdoptSummons(LocalCreatureAI& owner,std::vector<uint64_t>& known,std::initializer_list<uint32_t> entries) {
    std::vector<LocalRealmNpc*> found;
    for(auto& m:npcs) {
        if(m.mapId!=owner.me().mapId||m.instanceId!=owner.me().instanceId||m.dead||m.npcUnsummoned||m.npcDespawned)continue;
        if(std::find(entries.begin(),entries.end(),m.entry)==entries.end())continue;
        if(std::find(known.begin(),known.end(),m.guid)!=known.end())continue;
        found.push_back(&m);
    }
    for(auto* m:found)owner.justSummoned(*m);
}

// ---------------------------------------------------------------- 4.1546 M'uru and Entropius

// port 25741 boss_muru EasternKingdoms/SunwellPlateau/boss_muru.cpp
/// 4.1546 boss_muru (BossAI, DATA_MURU; passive). Reset: selectable and visible again, his events cleared. A character above
/// 69 yd height within 25 yd puts him in combat with the zone (MoveInLineOfSight). Engaged: Negative Energy (46009) on
/// himself; Summon Blood Elves Periodic (46041: its first tick after 10 s, then every 60 s - Shadowsword Fury Mages 46038 and
/// 46039, Shadowsword Berserkers 46037, 46040, 46037, 46040); Open Portal Periodic (45994: every 30 s Open Portal 45976 at one
/// Muru Portal Target 25770); Darkness Periodic (45998: every 45 s Darkness Pre-effect 45999, 3 s later Darkness 45996 at his
/// feet - 20 s, 15 yd - whose second tick summons the eight Dark Fiends 46000-46007); Enrage (26662) after 10 minutes. The
/// killing blow leaves him at 1 health once: not selectable, his auras gone, Open All Portals (46177); 7 s later Summon
/// Entropius (46217), 8 s later invisible. Entropius goes into combat with the zone and is not one of his summons; his
/// summon data (Darkness 25879, Void Sentinel 25772, Void Spawn 25824) is.
/// Deviations: the periodic auras 46041, 45994 and 45998 (and 45999, 45996) are refused (SpellScripts, unsupported effects):
/// their ticks are the port's timers, running while his auras stand (until the killing blow). The waves' summons (46037-46040,
/// unsupported effects) are the port's summons at their spell_target_position with the 5 yd random offset. 45976
/// (spell_gen_select_target_count_7_1) is the port's pick of one portal target; that target's SmartAI (25770: its action
/// list 2577000 - Open Portal 45977, 4.5 s later the Void Sentinel Summoner 25782 on the floor 5 yd before it, whose
/// Summon Void Sentinel Summoner Visual 45989 cross-casts Summon Void Sentinel 45988) is refused by the generator and carried
/// here: 45977 at 0.5 s, the Void Sentinel itself at 5.5 s where the summoner would stand (the summoner, a trigger, is not
/// summoned). Open All Portals' list 2577001 (45977, then five pairs of Transform Visual Missiles 46178 / 46208) is carried
/// the same way. Darkness 45996 is the port's zone: 3000 shadow every second to the characters within 15 yd (its -100 %
/// healing taken is not carried); the Dark Fiends stand 13 yd away in the eight directions (TARGET_DEST_CASTER_FRONT ..
/// FRONT_LEFT). Entropius not being a summon, the enrage's `summons.GetCreatureWithEntry(NPC_ENTROPIUS)` finds no one, as
/// in the reference.
struct PortMuru : LocalBossAI {
    enum : uint32_t { kEnrage=26662, kNegativeEnergy=46009, kOpenAllPortals=46177, kOpenPortal=45977, kTransformMissile1=46178,
                      kTransformMissile2=46208, kSummonBerserker1=46037, kSummonFuryMage1=46038, kSummonFuryMage2=46039,
                      kSummonBerserker2=46040, kDarkness=45996 };
    static constexpr float kWaveA[4]={1780.16f,666.83f,71.19f,5.21f},kWaveB[4]={1847.93f,600.3f,71.3f,2.57f};
    struct DarknessZone { float x,y,z; uint32_t remainingMs,tickMs; uint8_t ticks; };
    LocalTaskScheduler timed; // me->m_Events
    std::vector<DarknessZone> zones;
    bool auras=false,dying=false;
    uint32_t bloodElvesMs=0,portalMs=0,darknessMs=0,adoptMs=0;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        sightAggro=false;
        setReactState(0);
        setUnitFlag(kLocalUnitFlagNotSelectable,false);
        setVisible(true);
        timed.cancelAll();
        zones.clear();auras=false;dying=false;
    }
    void moveInLineOfSight(uint64_t who) override {
        if(engaged())return;
        if(const auto* p=playerUnit(who);p&&p->z>69.f&&withinDist(who,25.f))setInCombatWithZone();
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        doCastSelf(kNegativeEnergy,true);
        auras=true;bloodElvesMs=10000;portalMs=30000;darknessMs=45000; // 46041 (first tick 10 s), 45994, 45998
        timed.schedule(600000,[this](LocalTaskContext&){
            doCastSelf(kEnrage,true);
            for(const uint64_t id:summons)if(auto* e=creatureUnit(id);e&&e->entry==kLocalSwpEntropius)castSpellBy(*e,0,kEnrage,true);
        });
    }
    void justSummoned(LocalRealmNpc& s) override {
        if(s.entry==kLocalSwpEntropius)doZoneInCombat(&s);
        else LocalBossAI::justSummoned(s);
    }
    void damageTaken(uint64_t,uint32_t& damage) override {
        if(damage<me().health)return;
        damage=me().health-1;
        if(dying)return;
        dying=true;
        setUnitFlag(kLocalUnitFlagNotSelectable,true);
        removeAllAuras();auras=false;zones.clear();
        doCastSelf(kOpenAllPortals,true);
        for(auto* portal:creaturesWithEntry(kLocalSwpPortalTarget))openAllPortals(portal->guid); // 46177 -> 2577001
        timed.schedule(7000,[this](LocalTaskContext&){summon(kLocalSwpEntropius,me().x,me().y,me().z,me().orientation,kLocalSummonDead,0);}); // 46217
        timed.schedule(8000,[this](LocalTaskContext&){setVisible(false);});
    }
    /// The portal target's action list 2577001 (SpellHit 46177).
    void openAllPortals(uint64_t portal) {
        timed.schedule(200,[this,portal](LocalTaskContext&){if(auto* p=creatureUnit(portal))castSpellBy(*p,0,kOpenPortal,true);});
        for(uint32_t k=0;k<5;++k)timed.schedule(2700+1500*k,[this,portal](LocalTaskContext&){
            if(auto* p=creatureUnit(portal)){castSpellBy(*p,guid,kTransformMissile1,true);castSpellBy(*p,guid,kTransformMissile2,true);}
        });
    }
    /// spell_muru_summon_blood_elves_periodic_aura::OnPeriodic: 46038, 46039, 46037, 46040, 46037, 46040.
    void summonBloodElves() {
        for(const uint32_t spell:{uint32_t(kSummonFuryMage1),uint32_t(kSummonFuryMage2),uint32_t(kSummonBerserker1),uint32_t(kSummonBerserker2),
                                  uint32_t(kSummonBerserker1),uint32_t(kSummonBerserker2)}) {
            const float* at=(spell==kSummonBerserker1||spell==kSummonFuryMage1)?kWaveA:kWaveB;
            const uint32_t entry=(spell==kSummonFuryMage1||spell==kSummonFuryMage2)?kLocalSwpFuryMage:kLocalSwpBerserker;
            const float a=float(urand(0,628))/100.f,d=float(urand(0,500))/100.f; // TARGET_DEST_DEST_RANDOM, 5 yd
            summon(entry,at[0]+d*std::cos(a),at[1]+d*std::sin(a),at[2],at[3],kLocalSummonDead,0);
        }
    }
    /// Open Portal 45976 (one random Muru Portal Target) and the target's action list 2577000.
    void openPortal() {
        const auto portals=creaturesWithEntry(kLocalSwpPortalTarget);
        if(portals.empty())return;
        const uint64_t portal=portals[urand(0,uint32_t(portals.size()-1))]->guid;
        timed.schedule(500,[this,portal](LocalTaskContext&){if(auto* p=creatureUnit(portal))castSpellBy(*p,0,kOpenPortal,true);});
        timed.schedule(5500,[this,portal](LocalTaskContext&){
            auto* p=creatureUnit(portal);if(!p||!auras)return;
            const float x=p->x+5.f*std::cos(p->orientation),y=p->y+5.f*std::sin(p->orientation); // TARGET_DEST_CASTER_FRONT, 5 yd
            summon(kLocalSwpVoidSentinel,x,y,kLocalSwpMuruFloorZ,p->orientation,kLocalSummonDead,0); // 45988 at the summoner
        });
    }
    void tickDarkness(uint32_t diff) {
        for(auto it=zones.begin();it!=zones.end();) {
            auto& z=*it;
            if(z.tickMs>diff)z.tickMs-=diff;
            else {
                z.tickMs=swpRearm(z.tickMs,1000,diff);++z.ticks;
                for(auto* p:g.swpPlayersNear(me(),z.x,z.y,z.z,15.f,players()))g.npcAuraDamage(me(),*p,kDarkness,32,3000,players(),false);
                if(z.ticks==2) // spell_muru_darkness_aura: the eight Dark Fiends 46000-46007
                    for(uint8_t i=0;i<8;++i){const float a=me().orientation-float(i)*float(M_PI)/4.f;
                        summon(kLocalSwpDarkFiend,z.x+13.f*std::cos(a),z.y+13.f*std::sin(a),z.z,a,kLocalSummonDead,0);}
            }
            if(z.remainingMs<=diff){it=zones.erase(it);continue;}
            z.remainingMs-=diff;++it;
        }
    }
    static bool due(uint32_t& ms,uint32_t diff,uint32_t period){if(ms>diff){ms-=diff;return false;}ms=period;return true;}
    void updateAI(uint32_t diff) override {
        timed.update(diff);
        if(due(adoptMs,diff,1000))g.swpAdoptSummons(*this,summons,{kLocalSwpDarknessNpc,kLocalSwpVoidSentinel,kLocalSwpVoidSpawn});
        if(engaged()&&auras) {
            if(due(bloodElvesMs,diff,60000))summonBloodElves();
            if(due(portalMs,diff,30000))openPortal();
            if(due(darknessMs,diff,45000)) // 45999's 3 s, then 45996 at his feet
                timed.schedule(3000,[this](LocalTaskContext&){if(auras)zones.push_back({me().x,me().y,me().z,20000,1000,0});});
        }
        tickDarkness(diff);
        if(!updateVictim())return;
        scheduler.update(diff);
    }
};

// port 25840 boss_entropius EasternKingdoms/SunwellPlateau/boss_muru.cpp
/// 4.1546 boss_entropius (ScriptedAI). Reset: Entropius Cosmetic Spawn (46223), Negative Energy Periodic (46284), passive; 3 s
/// later aggressive, in combat with the zone and attacking a character within 50 yd. Engaged: Darkness (46269) at a random
/// character within 50 yd every 8-29 s from 8-29 s; Black Hole (46282) at a random enemy within 50 yd every 14-29 s from
/// 14-29 s. Evade: M'uru evades too, Entropius despawns. Death: M'uru dies (his BossAI death: DONE, the gates).
/// Deviations: Negative Energy Periodic (spell_entropius_negative_energy_periodic: tick n casts 46289 with
/// SPELLVALUE_MAX_TARGETS (n + 11) / 12) is refused; the port casts that many Negative Energy (46285, the beam's damage) at
/// random characters within 100 yd every second. Darkness 46269 and its summon 46268 (spell_gen_summon_target_floor) and Black
/// Hole 46282 are refused: the port summons the Darkness (25879) and the Singularity (25855) at the chosen character. The
/// Darkness belongs to M'uru's summon data (his port adopts it).
struct PortEntropius : LocalCreatureAI {
    enum : uint32_t { kCosmeticSpawn=46223, kNegativeEnergy=46285 };
    LocalTaskScheduler timed;
    uint32_t energyMs=1000,energyTicks=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        scheduler.cancelAll();
        doCastSelf(kCosmeticSpawn);
        energyMs=1000;energyTicks=0; // 46284
        setReactState(0);
        timed.schedule(3000,[this](LocalTaskContext&){
            setReactState(2);
            setInCombatWithZone();
            std::vector<uint64_t> list;
            for(auto* p:g.swpPlayersNear(me(),me().x,me().y,me().z,50.f,players()))list.push_back(p->guid);
            if(!list.empty())attackStart(me(),list[urand(0,uint32_t(list.size()-1))]); // SelectTargetFromPlayerList(50)
        });
    }
    void enterEvadeMode() override {
        if(auto* muru=g.swpInstanceCreature(me(),kLocalSwpMuru,true);muru&&!muru->smartEvadeRequested)enterEvadeModeOf(*muru);
        despawnOrUnsummon(me());
    }
    void justEngagedWith(uint64_t) override {
        scheduleTimedEvent(8000,29000,[this]{ // DoCastRandomTarget(SPELL_DARKNESS, 0, 50, true, true)
            const uint64_t t=selectTarget(Select::Random,0,50.f,true);float x,y,z;
            if(t&&unitPosition(t,x,y,z))summon(kLocalSwpDarknessNpc,x,y,z,0.f,kLocalSummonDead,0);
        },8000,29000);
        scheduleTimedEvent(14000,29000,[this]{ // DoCastRandomTarget(SPELL_BLACK_HOLE, 0, 50, false, true)
            const uint64_t t=selectTarget(Select::Random,0,50.f,false);float x,y,z;
            if(t&&unitPosition(t,x,y,z))summon(kLocalSwpSingularity,x,y,z,0.f,kLocalSummonDead,0);
        },14000,29000);
    }
    void justDied(uint64_t) override {
        if(auto* muru=g.swpInstanceCreature(me(),kLocalSwpMuru,true))g.npcKillSelf(*muru,players());
    }
    void tickNegativeEnergy(uint32_t diff) {
        if(energyMs>diff){energyMs-=diff;return;}
        energyMs=swpRearm(energyMs,1000,diff);++energyTicks;
        auto list=g.swpPlayersNear(me(),me().x,me().y,me().z,100.f,players());
        for(uint32_t n=(energyTicks+11)/12;n&&!list.empty();--n) {
            const uint32_t k=urand(0,uint32_t(list.size()-1));
            castSpell(list[k]->guid,kNegativeEnergy,true);
            list.erase(list.begin()+k);
        }
    }
    void updateAI(uint32_t diff) override {
        timed.update(diff);
        tickNegativeEnergy(diff);
        if(!updateVictim())return;
        doMeleeAttackIfReady();
        scheduler.update(diff);
    }
};

// port 25744 npc_dark_fiend EasternKingdoms/SunwellPlateau/boss_muru.cpp
/// 4.1546 npc_dark_fiend (ScriptedAI). Reset: passive, Dark Fiend (45934, its appearance) and 45936; 1-2 s later aggressive,
/// attacking a random character of M'uru's threat list within 50 yd of it with 100 000 threat. It never falls below 1 % health.
/// It despawns when its appearance is gone or when its victim is lost; within melee range of its victim it casts Dark Fiend
/// (45944) once and despawns 1 s later. It does not swing.
/// Deviations: the appearance's presence is the port's flag (nothing here dispels it); M'uru's SelectTarget with
/// RangeSelector(me, 50, true, true) is the port's pick among M'uru's threat-list characters within 50 yd of the fiend.
struct PortDarkFiend : LocalCreatureAI {
    enum : uint32_t { kAppearance=45934, kSecondary=45936, kTrigger=45944 };
    LocalTaskScheduler timed;
    uint64_t lastVictim=0;
    bool spellCast=false,appearance=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        lastVictim=0;spellCast=false;
        setReactState(0);
        doCastSelf(kAppearance);doCastSelf(kSecondary);appearance=true;
        timed.schedule(1000,2000,[this](LocalTaskContext&){
            setReactState(2);
            std::vector<uint64_t> list;
            if(auto* muru=g.swpInstanceCreature(me(),kLocalSwpMuru,true))
                for(const auto& e:muru->threat)if(auto* p=playerUnit(e.guid);p&&!p->dead&&p->health&&withinDist(p->guid,50.f))list.push_back(p->guid);
            if(list.empty())return;
            const uint64_t t=list[urand(0,uint32_t(list.size()-1))];
            attackStart(me(),t);addThreat(t,100000);
        });
    }
    void damageTaken(uint64_t,uint32_t& damage) override {
        const uint32_t floor=me().maxHealth/100;
        if(damage>=me().health)damage=me().health>floor?me().health-floor:0;
    }
    void updateAI(uint32_t diff) override {
        timed.update(diff);
        if(!appearance){despawnOrUnsummon(me());return;}
        const uint64_t current=victim();
        if(lastVictim!=current) {
            if(lastVictim&&!current){despawnOrUnsummon(me());return;}
            lastVictim=current;
        }
        if(!updateVictim())return;
        if(!spellCast&&current&&withinMeleeRange(current)) {
            doCastSelf(kTrigger);spellCast=true;
            timed.schedule(1000,[this](LocalTaskContext&){despawnOrUnsummon(me());});
        }
    }
};

// port 25855 npc_singularity EasternKingdoms/SunwellPlateau/boss_muru.cpp
/// 4.1546 npc_singularity (NullCreatureAI): despawns after 18 s; Black Hole Summon Visual (46242) at 2 s and 6 s, its second
/// visual (46247) at 4 s; at 8 s Black Hole Visual 2 (46235) and Black Hole Passive (46228), and it starts following a
/// character: every 6 s the first character of the map in its line of sight, alive and without Black Hole Effect (46230;
/// none: again 1 s later); it dies at 17 s.
/// Deviations: 46242 and 46247 (spell links) are refused and not cast (visuals). Black Hole Passive is refused: every 300 ms
/// the port casts Singularity (46238, its second trigger) and carries Black Hole Effect (46230, spell_entropius_black_hole_effect:
/// a character within 7 yd without it gets its 4 s marker and is pulled - within 5 yd thrown to a random point 8 yd away,
/// else to the Singularity). The pull is a near teleport to that point (no jump arc, no obstacle raycast: 8 yd, the
/// reference's distance without a wall); the effect's -100 % movement (its third effect's dummy) is not carried.
struct PortSingularity : LocalCreatureAI {
    enum : uint32_t { kVisual2=46235, kSingularity=46238, kEffect=46230, kEffectMs=4000 };
    LocalTaskScheduler timed;
    bool passive=false;uint32_t passiveMs=300;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        setReactState(0);
        passive=false;
        timed.cancelAll();scheduler.cancelAll();
        timed.schedule(18000,[this](LocalTaskContext&){despawnOrUnsummon(me());});
        timed.schedule(8000,[this](LocalTaskContext&){doCastSelf(kVisual2,true);passive=true;passiveMs=300;findAndFollowTarget();});
        timed.schedule(17000,[this](LocalTaskContext&){g.npcKillSelf(me(),players());});
    }
    bool marked(uint64_t player){const auto it=g.swpBlackHoleMarks.find(player);return it!=g.swpBlackHoleMarks.end()&&it->second>uint64_t(g.now*1000.0);}
    void findAndFollowTarget() {
        scheduler.schedule(1000,[this](LocalTaskContext& c){
            uint64_t target=0;
            for(auto* p:players())if(p&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&!p->dead&&p->health&&withinLOS(p->guid)&&!marked(p->guid)){target=p->guid;break;}
            if(!target){c.repeat();return;}
            moveFollow(target,0.f,0.f);
            scheduler.schedule(6000,[this](LocalTaskContext&){findAndFollowTarget();});
        });
    }
    void tickPassive(uint32_t diff) {
        if(!passive)return;
        if(passiveMs>diff){passiveMs-=diff;return;}
        passiveMs=swpRearm(passiveMs,300,diff);
        doCastSelf(kSingularity,true);
        const uint64_t nowMs=uint64_t(g.now*1000.0);
        for(auto* p:g.swpPlayersNear(me(),me().x,me().y,me().z,7.f,players())) {
            if(marked(p->guid))continue;
            g.swpBlackHoleMarks[p->guid]=nowMs+kEffectMs;
            float x=me().x,y=me().y;
            if(distance2(p->x,p->y,p->z,me().x,me().y,me().z)<5.f*5.f){const float o=float(urand(0,628))/100.f;x+=8.f*std::cos(o);y+=8.f*std::sin(o);}
            g.swpTeleportPlayer(*p,x,y,me().z);
        }
    }
    void updateAI(uint32_t diff) override {timed.update(diff);scheduler.update(diff);tickPassive(diff);}
};

// port 25879  EasternKingdoms/SunwellPlateau/boss_muru.cpp
/// 4.1546 Darkness (25879, no script; its creature_template_addon auras Void Zone Periodic 46262 and Void Zone Pre-effect
/// Visual 46265): every second Void Zone Effect (46264: 3000 shadow within 3 yd); spell_entropius_void_zone_visual_aura cuts
/// the visual to 3 s and at its end summons a Dark Fiend (46263) at the Darkness.
/// Deviations: 46262 (a spell link) and 46265 (a SpellScript) are refused: their tick and the Dark Fiend's summon are the
/// port's.
struct PortEntropiusDarkness : LocalCreatureAI {
    enum : uint32_t { kVoidZoneEffect=46264 };
    LocalTaskScheduler timed;
    uint32_t zoneMs=1000;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        setReactState(0);
        zoneMs=1000;timed.cancelAll();
        timed.schedule(3000,[this](LocalTaskContext&){summon(kLocalSwpDarkFiend,me().x,me().y,me().z,me().orientation,kLocalSummonDead,0);});
    }
    void updateAI(uint32_t diff) override {
        timed.update(diff);
        if(zoneMs>diff){zoneMs-=diff;return;}
        zoneMs=swpRearm(zoneMs,1000,diff);
        doCastSelf(kVoidZoneEffect,true);
    }
};

// port 25799  smart_scripts (Shadowsword Fury Mage 25799)
/// 4.1546 the Shadowsword Fury Mage's SmartAI rows (M'uru's waves): on reset it attacks the closest character within 50 yd;
/// Fel Fireball (46101) at its victim at 1 s, then every 5 s (SMARTCAST_COMBAT_MOVE).
/// Deviation: row 2, Spell Fury (46102: SPELL_AURA_MOD_CASTING_SPEED and +50 % spell damage, a spell condition) is refused
/// and not cast; the generator refuses the owner for it, so its other rows are carried here.
struct PortFuryMage : LocalCreatureAI {
    enum : uint32_t { kFelFireball=46101 };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        scheduler.cancelAll();
        uint64_t best=0;float bestD=50.f*50.f;
        for(auto* p:g.swpPlayersNear(me(),me().x,me().y,me().z,50.f,players())){const float d=distance2(p->x,p->y,p->z,me().x,me().y,me().z);if(d<=bestD){best=p->guid;bestD=d;}}
        if(best)attackStart(me(),best);
    }
    void justEngagedWith(uint64_t) override {scheduleTimedEvent(1000,1000,[this]{doCastVictim(kFelFireball);},5000);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        scheduler.update(diff);
        doMeleeAttackIfReady();
    }
};

// ---------------------------------------------------------------- 4.1546 Kil'jaeden

// port 25608 npc_kiljaeden_controller EasternKingdoms/SunwellPlateau/boss_kiljaeden.cpp
/// 4.1546 npc_kiljaeden_controller (NullCreatureAI). Reset: DATA_KILJAEDEN NOT_STARTED, its summons despawned, the four Orbs
/// of the Blue Flight not selectable again; three Hands of the Deceiver (25588, corpse 30 s) at their places and Anveena
/// (26046) 40 yd above it; Destroy All Drakes (46707) and Anveena Energy Drain (46410); every 90 s - 3 min from 1 minute its
/// taunt while the encounter is not started. JustSummoned: a Sinister Reflection goes into combat with the zone 5 s later if
/// it is not yet; Kalecgos (25319) takes to the air with his Arcane Bolt (ACTION_START_AERIAL_SUPPORT). A Hand's death sets
/// the encounter IN_PROGRESS and checks every second that a living character stands within 60 yd (none: the controller
/// evades - Reset); the last Hand's death ends the drain and summons Kil'jaeden (at it, 1.5 yd up) and Kalecgos
/// (1734.47, 592.57, 142.40). Death (Kil'jaeden's): Kil'jaeden despawned, Kalecgos's outro started (he stays), the drakes
/// destroyed, the rest despawned.
/// Deviations: Destroy All Drakes (46707, an unsupported effect) is the instance section's kill of the Power of the Blue
/// Flight's drakes (sunwellDestroyDrakes). The summon data that names the controller (Felfire Portal 25603, Volatile Felfire
/// Fiend 25598, Shield Orb 25502, Sinister Reflection 25708) is adopted by the port (swpAdoptSummons). Kalecgos's
/// waypoint path 253190 has no waypoint_data rows in the pinned world database: he holds his place in the air. The GM
/// exception of the 60 yd check is not carried (no game masters here).
struct PortKjController : LocalCreatureAI {
    enum : uint32_t { kEnergyDrain=46410 };
    enum : uint8_t { kSayOffCombat=0 };
    static constexpr int32_t kActionPostEvent=1,kActionAerialSupport=3;
    std::vector<uint64_t> list; // SummonList
    uint32_t adoptMs=500;
    using LocalCreatureAI::LocalCreatureAI;
    void despawnList() {
        const auto copy=list;list.clear();
        for(const uint64_t id:copy)if(auto* m=creatureUnit(id);m&&!m->npcUnsummoned)despawnOrUnsummon(*m);
    }
    void reset() override {
        scheduler.cancelAll();
        setReactState(0);
        setBossState(kLocalSwpDataKiljaeden,kLocalBossNotStarted);
        despawnList();
        g.sunwellResetOrbs(me().instanceId);
        summon(kLocalSwpHand,1702.62f,611.19f,27.66f,1.81f,kLocalSummonCorpseTimed,30000);
        summon(kLocalSwpHand,1684.099f,618.848f,27.67f,0.589f,kLocalSummonCorpseTimed,30000);
        summon(kLocalSwpHand,1688.38f,641.10f,27.50f,5.43f,kLocalSummonCorpseTimed,30000);
        summon(kLocalSwpAnveena,me().x,me().y,me().z+40.f,0.f,kLocalSummonManual,0);
        g.sunwellDestroyDrakes(me().instanceId,players()); // 46707
        doCastSelf(kEnergyDrain,true);
        scheduler.schedule(60000,[this](LocalTaskContext& c){
            if(bossState(kLocalSwpDataKiljaeden)==kLocalBossNotStarted)talk(kSayOffCombat);
            c.repeat(90000,180000);
        });
    }
    void doAction(int32_t action) override {if(action==kLocalSwpActionControllerReset)reset();}
    void justDied(uint64_t) override {
        std::vector<uint64_t> kalecs;
        for(const uint64_t id:list)if(auto* m=creatureUnit(id)) {
            if(m->entry==kLocalSwpKiljaeden&&!m->npcUnsummoned)despawnOrUnsummon(*m);
            else if(m->entry==kLocalSwpKalecgosKj)kalecs.push_back(id);
        }
        for(const uint64_t id:kalecs)if(auto* k=creatureUnit(id))doActionOf(*k,kActionPostEvent);
        std::erase_if(list,[&](uint64_t id){const auto* m=creatureUnit(id);return !m||m->entry==kLocalSwpKiljaeden||m->entry==kLocalSwpKalecgosKj;});
        g.sunwellDestroyDrakes(me().instanceId,players()); // 46707
        despawnList();
    }
    void justSummoned(LocalRealmNpc& s) override {
        list.push_back(s.guid);
        if(s.entry==kLocalSwpReflection) {
            const uint64_t id=s.guid;
            scheduler.schedule(5000,[this,id](LocalTaskContext&){if(auto* r=creatureUnit(id);r&&!r->dead&&!creatureEngaged(*r))doZoneInCombat(r);});
        } else if(s.entry==kLocalSwpKalecgosKj)doActionOf(s,kActionAerialSupport);
    }
    bool handsLeft() {
        return std::any_of(list.begin(),list.end(),[&](uint64_t id){const auto* m=creatureUnit(id);return m&&m->entry==kLocalSwpHand&&!m->dead&&!m->npcUnsummoned;});
    }
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {
        std::erase(list,s.guid);
        if(s.entry!=kLocalSwpHand)return;
        setBossState(kLocalSwpDataKiljaeden,kLocalBossInProgress);
        scheduler.schedule(1000,[this](LocalTaskContext& c){
            for(auto* p:g.swpPlayersNear(me(),me().x,me().y,me().z,1000.f,players()))
                if(distance2(p->x,p->y,0.f,me().x,me().y,0.f)<60.f*60.f){c.repeat();return;}
            reset(); // CreatureAI::EnterEvadeMode
        });
        if(!handsLeft()) {
            removeAurasDueToSpell(kEnergyDrain);
            summon(kLocalSwpKiljaeden,me().x,me().y,me().z+1.5f,4.3f,kLocalSummonManual,0);
            summon(kLocalSwpKalecgosKj,1734.465f,592.5678f,142.3971f,4.533074f,kLocalSummonManual,0);
        }
    }
    void updateAI(uint32_t diff) override {
        scheduler.update(diff);
        if(adoptMs>diff)adoptMs-=diff;
        else{adoptMs=500;g.swpAdoptSummons(*this,list,{kLocalSwpFelfirePortal,kLocalSwpFelfireFiend,kLocalSwpShieldOrb,kLocalSwpReflection});}
    }
};

// port 25315 boss_kiljaeden EasternKingdoms/SunwellPlateau/boss_kiljaeden.cpp
/// 4.1546 boss_kiljaeden (BossAI, DATA_KILJAEDEN; passive until he rises). InitializeAI: not selectable and invisible; 1 s
/// visible with Rebirth (44200); 11 s aggressive, selectable, in combat with the zone. Engaged: his emerge line, Kalecgos's
/// join line 26 s later, the basic abilities: Soul Flay (45442) at his victim every 4-5 s from 1 s; Legion Lightning (45664)
/// at a random enemy within 40 yd every 30 s (15 s in the last phase) from 7 s; Fire Bloom (45641, five targets) every 40 s
/// (20 s) from 9 s; outside the last phase the Shield Orbs (25502: one per phase past the first, 18 yd from him at
/// (2i-1)π/3, 40 yd high, circling him) every 40 s from 10 s. 85 %: the Darkness phase - Kalecgos's and Anveena's lines
/// (21 s, 26 s) and his (32 s), the abilities anew, at 1 s his reflection line with Sinister Reflection (45892, one
/// character), at 1.2 s Shadow Spike (46680), Flame Dart (45737) every 20 s from 31 s, Darkness of a Thousand Souls
/// (46605) with its emote every 45 s from 55 s, at 38 s Kalecgos's first ready line and one orb empowered. 55 %: the
/// Armageddon phase - the lines (18 s, 25 s, 32 s), the reflection at 1 s, Shadow Spike and the abilities at 1.2 s, Flame
/// Dart every 20 s from 28 s, the Darkness every 45 s from 64 s (Armageddon 45921 off, back 9 s later), Armageddon every
/// 40 s from 10 s, at 38 s the second ready line and the next orb. 25 %: the sacrifice - 1 s later the reflection (+1 s),
/// Shadow Spike (+2 s), Kalecgos's lines (+9 s, +22.2 s), Anveena's (+20 s, +29 s); at +36 s Anveena's Sacrifice of Anveena
/// (46474), her despawn 1.5 s later, his Custom 08 State (45800) and pacify, his phase-five line; 7 s later the state ends
/// with the abilities, Flame Dart every 20 s from 16 s, the Darkness every 25 s from 15 s, Armageddon every 20 s from
/// 1.5 s; at +48 s Kalecgos's last ready line and every orb left empowered. Evade (not while passive): the controller's
/// Reset. The killing blow: passive, auras and threat gone, not attackable, dead 1 s later. Death: his line,
/// DATA_KILJAEDEN DONE, the controller killed. Slay line; ACTION_NO_KILL_TALK: his Darkness line.
/// Deviations (the refused spells are carried as follows):
///  * Soul Flay 45442 (SPELL_EFFECT_140): three ticks of 3000 shadow at the victim, one per second, with its snare 47106; no
///    channel holds him.
///  * Fire Bloom 45641 (its trigger 45642, unsupported): five random characters bloom for 20 s; every 2 s each and its allies
///    within 10 yd take 1618 fire. Shield of the Blue ends a bloom.
///  * Shadow Spike 46680 (spell_kiljaeden_shadow_spike_aura, its missile 45885 unsupported): every 3 s for 28 s 5100 shadow to
///    the characters within 8 yd of a random character within 60 yd, at once (no missile flight; its -50 % healing not
///    carried).
///  * Flame Dart 45737 (spell_kiljaeden_flame_dart): 1662 fire to every character and Flame Dart Explosion's (45746) 474
///    fire to the characters within 5 yd of each one hit; its slow is not carried.
///  * Darkness of a Thousand Souls 46605 (spell_kiljaeden_darkness_aura): an 8 s marker on him; at its end his line and
///    Darkness of a Thousand Souls (45657). The killing blow's RemoveAllAuras ends the marker.
///  * Sinister Reflection 45892: one random character without Vengeance of the Blue Flight gets four Sinister Reflections
///    (25708) within 5 yd (45891); their clone and class spells (45785, 45893) are refused, and their own SmartAI rows are
///    not installed by the generator - they fight with their melee.
///  * Armageddon 45921 (spell_kiljaeden_armageddon_periodic_aura): while the 20 s aura stands, every 2 s (fewer than three
///    Armageddon Targets within 100 yd) an Armageddon Target (25735, 8-10 s) at a random character within 60 yd; 6 s later
///    the target's Armageddon (45909's 45915: 10 000 fire within 9 yd of the spot). The target stays on the ground (no 20 yd
///    lift, no missile flight); its visual 45911 is refused.
///  * Sacrifice of Anveena 46474 (unsupported aura on him): +25 % damage taken, in the port's DamageTaken.
///  * EmpowerOrb: the orb's GO_FLAG_NOT_SELECTABLE goes (the instance section's sunwellEmpowerOrb); the World Trigger with
///    Ring of Blue Flames 45825 (unsupported) is not summoned.
///  * Shield of the Blue (the drakes', see the instance section): -96 % damage taken by the characters in it - the port
///    scales its own direct spells (SpellHitDamage) and the damage it carries.
///  * The shield orbs' cyclic spline is their own port's point chain; SetTarget, emotes and SetRegeneratingHealth are not
///    carried; delayed lines of the other creatures run on his timers.
struct PortKiljaeden : LocalBossAI {
    enum : uint32_t { kRebirth=44200, kSoulFlay=45442, kSoulFlaySnare=47106, kLegionLightning=45664, kFireBloom=45641,
                      kFireBloomTick=45642, kShadowSpike=45885, kFlameDart=45737, kFlameDartExplosion=45746,
                      kDarknessDamage=45657, kArmageddonDamage=45915, kCustom08State=45800 };
    enum : uint8_t { kSayDeath=0, kSaySlay=1, kSayReflection=2, kSayEmerge=3, kSayDarkness=4, kSayPhase3=5, kSayPhase4=6,
                     kSayPhase5=7, kEmoteDarkness=8,
                     kKalecReady1=1, kKalecReady2=2, kKalecReadyAll=3, kKalecAwaken=5, kKalecLetGo=6, kKalecFocus=7,
                     kKalecFate=8, kKalecJoin=10, kAnveenaImprisoned=0, kAnveenaLost=1, kAnveenaKalec=2, kAnveenaGoodbye=3 };
    enum : uint8_t { kPhaseNormal=2, kPhaseDarkness=3, kPhaseArmageddon=4, kPhaseSacrifice=5 };
    static constexpr int32_t kActionNoKillTalk=2;
    struct Bloom { uint64_t player; uint32_t remainingMs,tickMs; };
    LocalTaskScheduler timed; // me->m_Events
    std::vector<Bloom> blooms;
    uint8_t phase=kPhaseNormal;
    uint64_t flayTarget=0;uint32_t flayTicks=0,flayMs=0;
    uint32_t spikeRemainingMs=0,spikeMs=0,darknessMs=0,armageddonRemainingMs=0,armageddonMs=0;
    bool sacrificed=false,dying=false;
    using LocalBossAI::LocalBossAI;
    void initializeAI() override {
        reset();
        setReactState(0);
        setUnitFlag(kLocalUnitFlagNotSelectable,true);
        setVisible(false);
        timed.schedule(1000,[this](LocalTaskContext&){setVisible(true);doCastSelf(kRebirth);});
        timed.schedule(11000,[this](LocalTaskContext&){setReactState(2);setUnitFlag(kLocalUnitFlagNotSelectable,false);setInCombatWithZone();});
    }
    LocalRealmNpc* kalec(){return g.swpInstanceCreature(me(),kLocalSwpKalecgosKj,true);}
    LocalRealmNpc* anveena(){return g.swpInstanceCreature(me(),kLocalSwpAnveena,true);}
    /// CreatureAI::Talk(group, delay) of another creature.
    void talkLater(uint32_t ms,uint32_t entry_,uint8_t group) {
        timed.schedule(ms,[this,entry_,group](LocalTaskContext&){if(auto* c=g.swpInstanceCreature(me(),entry_,true))talkOf(*c,group);});
    }
    void sayLater(uint32_t ms,uint8_t group){timed.schedule(ms,[this,group](LocalTaskContext&){talk(group);});}
    /// Damage the port carries for a refused spell, under Shield of the Blue's -96 %.
    void kjDamage(LocalRealmPlayer& p,uint32_t spell,uint32_t school,uint32_t raw) {
        if(g.sunwellShielded(me().instanceId,p.x,p.y,p.z))raw=raw*4/100;
        g.npcAuraDamage(me(),p,spell,school,raw,players(),false);
    }
    void spellHitDamage(uint64_t target,uint32_t,uint32_t& damage) override {
        if(const auto* p=playerUnit(target);p&&g.sunwellShielded(me().instanceId,p->x,p->y,p->z))damage=damage*4/100;
    }
    void reflection() {
        talk(kSayReflection);
        std::vector<LocalRealmPlayer*> list;
        for(auto* p:g.swpPlayersNear(me(),me().x,me().y,me().z,1000.f,players()))if(!g.sunwellVengeance(me().instanceId,p->guid))list.push_back(p);
        if(list.empty())return;
        const auto* t=list[urand(0,uint32_t(list.size()-1))];
        for(uint8_t i=0;i<4;++i){const float a=float(urand(0,628))/100.f,d=float(urand(0,500))/100.f; // 45891
            summon(kLocalSwpReflection,t->x+d*std::cos(a),t->y+d*std::sin(a),t->z,t->orientation,kLocalSummonTimed,600000);}
    }
    void shadowSpike(){spikeRemainingMs=28000;spikeMs=3000;} // 46680
    void flameDart() {
        const auto all=g.swpPlayersNear(me(),me().x,me().y,me().z,1000.f,players());
        std::vector<uint64_t> hit;for(auto* p:all)hit.push_back(p->guid);
        for(const uint64_t id:hit)if(auto* p=playerUnit(id))kjDamage(*p,kFlameDart,4,1662);
        for(const uint64_t id:hit)if(auto* p=playerUnit(id)) // 45746 at the target's allies within 5 yd
            for(auto* q:g.swpPlayersNear(me(),p->x,p->y,p->z,5.f,players()))kjDamage(*q,kFlameDartExplosion,4,474);
    }
    void darknessOfAThousandSouls() {
        talk(kEmoteDarkness);
        darknessMs=8000; // 46605's 8 s
        timed.schedule(3000,[this](LocalTaskContext&){g.sunwellDrakesShield(me().instanceId);}); // the drakes' Shield of the Blue
    }
    void armageddonOn(){armageddonRemainingMs=20000;armageddonMs=2000;} // 45921
    void scheduleDarkness(uint32_t first,uint32_t every,bool armageddon) {
        scheduleTimedEvent(first,first,[this,armageddon]{
            if(armageddon)armageddonRemainingMs=0;
            darknessOfAThousandSouls();
            if(armageddon)timed.schedule(9000,[this](LocalTaskContext&){if(!me().dead&&engaged())armageddonOn();});
        },every);
    }
    void reset() override {
        phase=kPhaseNormal;
        healthChecks.clear();
        scheduleHealthCheck({85},[this]{
            phase=kPhaseDarkness;
            talkLater(21000,kLocalSwpKalecgosKj,kKalecAwaken);
            talkLater(26000,kLocalSwpAnveena,kAnveenaImprisoned);
            sayLater(32000,kSayPhase3);
            scheduler.cancelAll();
            scheduleBasicAbilities();
            timed.schedule(38000,[this](LocalTaskContext&){if(auto* k=kalec())talkOf(*k,kKalecReady1);g.sunwellEmpowerOrb(me().instanceId,false);});
            timed.schedule(1000,[this](LocalTaskContext&){reflection();});
            scheduler.schedule(1200,[this](LocalTaskContext&){shadowSpike();});
            scheduleTimedEvent(31000,31000,[this]{flameDart();},20000);
            scheduleDarkness(55000,45000,false);
        });
        scheduleHealthCheck({55},[this]{
            phase=kPhaseArmageddon;
            talkLater(18000,kLocalSwpKalecgosKj,kKalecLetGo);
            talkLater(25000,kLocalSwpAnveena,kAnveenaLost);
            sayLater(32000,kSayPhase4);
            scheduler.cancelAll();
            timed.schedule(38000,[this](LocalTaskContext&){if(auto* k=kalec())talkOf(*k,kKalecReady2);g.sunwellEmpowerOrb(me().instanceId,false);});
            scheduler.schedule(1000,[this](LocalTaskContext&){reflection();});
            scheduler.schedule(1200,[this](LocalTaskContext&){shadowSpike();scheduleBasicAbilities();});
            scheduleTimedEvent(28000,28000,[this]{flameDart();},20000);
            scheduleDarkness(64000,45000,true);
            scheduleTimedEvent(10000,10000,[this]{armageddonOn();},40000);
        });
        scheduleHealthCheck({25},[this]{
            phase=kPhaseSacrifice;
            scheduler.cancelAll();
            scheduler.schedule(1000,[this](LocalTaskContext&){
                scheduler.schedule(1000,[this](LocalTaskContext&){reflection();});
                scheduler.schedule(2000,[this](LocalTaskContext&){shadowSpike();});
                talkLater(9000,kLocalSwpKalecgosKj,kKalecFocus);
                talkLater(22200,kLocalSwpKalecgosKj,kKalecFate);
                talkLater(20000,kLocalSwpAnveena,kAnveenaKalec);
                talkLater(29000,kLocalSwpAnveena,kAnveenaGoodbye);
                timed.schedule(36000,[this](LocalTaskContext&){
                    if(auto* a=anveena()) {
                        // Anveena's RemoveAllAuras and Sacrifice of Anveena (46474, refused: +25 % damage taken on him, below)
                        sacrificed=true;
                        const uint64_t id=a->guid;
                        timed.schedule(1500,[this,id](LocalTaskContext&){if(auto* m=creatureUnit(id))despawnOrUnsummon(*m);});
                        doCastSelf(kCustom08State,true);
                        setUnitFlag(kLocalUnitFlagPacified,true);
                        scheduler.cancelAll();
                        timed.schedule(7000,[this](LocalTaskContext&){
                            removeAurasDueToSpell(kCustom08State);
                            setUnitFlag(kLocalUnitFlagPacified,false);
                            scheduleBasicAbilities();
                            scheduleTimedEvent(16000,16000,[this]{flameDart();},20000);
                            scheduleDarkness(15000,25000,true);
                            scheduleTimedEvent(1500,1500,[this]{armageddonOn();},20000);
                        });
                    }
                    talk(kSayPhase5);
                });
                timed.schedule(48000,[this](LocalTaskContext&){if(auto* k=kalec())talkOf(*k,kKalecReadyAll);g.sunwellEmpowerOrb(me().instanceId,true);});
            });
        });
    }
    void scheduleBasicAbilities() {
        scheduleTimedEvent(1000,1000,[this]{if(const uint64_t v=victim()){flayTarget=v;flayTicks=3;flayMs=1000;addAura(kSoulFlaySnare,v);}},4000,5000);
        scheduleTimedEvent(7000,7000,[this]{doCastRandomTarget(kLegionLightning,0,40.f);},phase==kPhaseSacrifice?15000:30000);
        scheduleTimedEvent(9000,9000,[this]{fireBloom();},phase==kPhaseSacrifice?20000:40000);
        if(phase!=kPhaseSacrifice)scheduleTimedEvent(10000,10000,[this]{shieldOrbs();},40000);
    }
    void fireBloom() {
        auto list=g.swpPlayersNear(me(),me().x,me().y,me().z,1000.f,players());
        for(uint8_t n=0;n<5&&!list.empty();++n) {
            const uint32_t k=urand(0,uint32_t(list.size()-1));
            const uint64_t id=list[k]->guid;list.erase(list.begin()+k);
            std::erase_if(blooms,[&](const Bloom& b){return b.player==id;});
            blooms.push_back({id,20000,2000});
        }
    }
    void shieldOrbs() {
        for(uint8_t i=1;i<phase;++i) {
            const float a=(float(i)*2.f-1.f)*float(M_PI)/3.f;
            summon(kLocalSwpShieldOrb,me().x+18.f*std::cos(a),me().y+18.f*std::sin(a),40.f,0.f,kLocalSummonCorpse,0);
        }
    }
    void enterEvadeMode() override {
        if(me().npcReactState==0)return;
        LocalCreatureAI::enterEvadeMode();
        if(auto* controller=g.swpInstanceCreature(me(),kLocalSwpKjController,true))doActionOf(*controller,kLocalSwpActionControllerReset);
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        if(sacrificed)damage=damage+damage/4; // Sacrifice of Anveena
        LocalBossAI::damageTaken(attacker,damage);
        if(damage<me().health)return;
        damage=0;
        if(dying)return;
        dying=true;
        me().targetGuid=0;
        setReactState(0);
        removeAllAuras();darknessMs=0;spikeRemainingMs=0;armageddonRemainingMs=0;flayTicks=0;blooms.clear();
        for(auto& e:me().threat)e=LocalNpcThreat{}; // ClearAllThreat
        setUnitFlag(kLocalUnitFlagNonAttackable,true);
        events.reset();
        timed.schedule(1000,[this](LocalTaskContext&){g.npcKillSelf(me(),players());});
    }
    void justDied(uint64_t) override {
        talk(kSayDeath);
        setBossState(kLocalSwpDataKiljaeden,kLocalBossDone);
        if(auto* controller=g.swpInstanceCreature(me(),kLocalSwpKjController,true))g.npcKillSelf(*controller,players());
    }
    void doAction(int32_t action) override {if(action==kActionNoKillTalk)talk(kSayDarkness);}
    void killedUnit(uint64_t victim_) override {if(playerUnit(victim_))talk(kSaySlay);}
    void justEngagedWith(uint64_t) override {
        talkLater(26000,kLocalSwpKalecgosKj,kKalecJoin);
        talk(kSayEmerge);
        scheduleBasicAbilities();
    }
    void justSummoned(LocalRealmNpc& s) override {
        if(s.entry==kLocalSwpReflection)return; // a character's summon in the reference: the controller's summon data takes it
        LocalBossAI::justSummoned(s);
        if(s.entry==kLocalSwpArmageddonTarget) {
            const uint64_t id=s.guid;
            timed.schedule(6000,[this,id](LocalTaskContext&){if(auto* t=creatureUnit(id))castSpellBy(*t,0,kArmageddonDamage,true);}); // CastArmageddon
        }
    }
    void tickAbilities(uint32_t diff) {
        if(flayTicks) { // Soul Flay
            if(flayMs>diff)flayMs-=diff;
            else{flayMs=swpRearm(flayMs,1000,diff);--flayTicks;if(auto* p=playerUnit(flayTarget))kjDamage(*p,kSoulFlay,32,3000);}
        }
        for(auto it=blooms.begin();it!=blooms.end();) { // Fire Bloom
            auto* p=playerUnit(it->player);
            if(!p||p->dead||p->instanceId!=me().instanceId||g.sunwellShielded(me().instanceId,p->x,p->y,p->z)||it->remainingMs<=diff){it=blooms.erase(it);continue;}
            it->remainingMs-=diff;
            if(it->tickMs>diff)it->tickMs-=diff;
            else{it->tickMs=swpRearm(it->tickMs,2000,diff);for(auto* q:g.swpPlayersNear(me(),p->x,p->y,p->z,10.f,players()))kjDamage(*q,kFireBloomTick,4,1618);}
            ++it;
        }
        if(spikeRemainingMs) { // Shadow Spike
            spikeRemainingMs=spikeRemainingMs>diff?spikeRemainingMs-diff:0;
            if(spikeMs>diff)spikeMs-=diff;
            else {
                spikeMs=swpRearm(spikeMs,3000,diff);
                if(const auto* t=playerUnit(selectTarget(Select::Random,0,60.f,true))) {
                    const float x=t->x,y=t->y,z=t->z;
                    for(auto* q:g.swpPlayersNear(me(),x,y,z,8.f,players()))kjDamage(*q,kShadowSpike,32,5100);
                }
            }
        }
        if(darknessMs) { // Darkness of a Thousand Souls
            if(darknessMs>diff)darknessMs-=diff;
            else{darknessMs=0;doAction(kActionNoKillTalk);doCastAOE(kDarknessDamage,true);}
        }
        if(armageddonRemainingMs) { // Armageddon
            armageddonRemainingMs=armageddonRemainingMs>diff?armageddonRemainingMs-diff:0;
            if(armageddonMs>diff)armageddonMs-=diff;
            else {
                armageddonMs=swpRearm(armageddonMs,2000,diff);
                if(creaturesWithEntryInRange(kLocalSwpArmageddonTarget,100.f).size()<3)
                    if(const auto* t=playerUnit(selectTarget(Select::Random,0,60.f,true)))
                        summon(kLocalSwpArmageddonTarget,t->x,t->y,t->z,0.f,kLocalSummonTimed,urand(8000,10000));
            }
        }
    }
    void updateAI(uint32_t diff) override {
        timed.update(diff);
        if(me().dead||dying)return;
        tickAbilities(diff);
        if(me().npcReactState!=2)return;
        if(!updateVictim())return;
        scheduler.update(diff);
        if(casting())return;
        doMeleeAttackIfReady();
    }
};

// port 25603  EasternKingdoms/SunwellPlateau/boss_kiljaeden.cpp
/// 4.1546 the Felfire Portal (25603, no script; summoned by a Hand of the Deceiver's Felfire Portal 46875; the controller's
/// summon data): its creature_template_addon aura Summon Felfire Fiend (46464) summons a Volatile Felfire Fiend (45781: 25598,
/// 300 s) at it every 3 s.
/// Deviation: 46464 (its trigger 45781 an unsupported summon) is refused: the summon is the port's.
struct PortFelfirePortal : LocalCreatureAI {
    uint32_t fiendMs=3000;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(0);fiendMs=3000;}
    void updateAI(uint32_t diff) override {
        if(fiendMs>diff){fiendMs-=diff;return;}
        fiendMs=swpRearm(fiendMs,3000,diff);
        summon(kLocalSwpFelfireFiend,me().x,me().y,me().z,me().orientation,kLocalSummonTimed,300000);
    }
};

// port 25502  EasternKingdoms/SunwellPlateau/boss_kiljaeden.cpp
/// 4.1546 the Shield Orb (25502, no script; Kil'jaeden's summon, the controller's summon data): circling Kil'jaeden 18 yd away
/// at 40 yd height (the cyclic MovebyPath of its twenty points), its creature_template_addon aura Shadow Bolt (45679) casts
/// Shadow Bolt (45680: 1000 shadow at a character within 45 yd without Vengeance of the Blue Flight) every 500 ms.
/// Deviations: 45679 (its trigger unsupported) and 45680 (spell conditions) are refused - the port picks one such character
/// every 500 ms and deals the bolt's damage; the spline is a point chain through the same twenty points.
struct PortShieldOrb : LocalCreatureAI {
    enum : uint32_t { kShadowBolt=45680 };
    float cx=0.f,cy=0.f,start=0.f;uint32_t point=0,boltMs=500;bool circling=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        setReactState(0);boltMs=500;
        if(auto* kj=g.swpInstanceCreature(me(),kLocalSwpKiljaeden,true)) {
            cx=kj->x;cy=kj->y;start=std::atan2(me().y-cy,me().x-cx);point=0;circling=true;next();
        }
    }
    /// The next of the twenty points (point 20 is the first, where it was summoned).
    void next() {
        point=point%20+1;
        const float a=start+float(point%20)/20.f*2.f*float(M_PI);
        movePoint(point,cx+18.f*std::cos(a),cy+18.f*std::sin(a),40.f);
    }
    void movementInform(uint32_t,uint32_t id) override {if(circling&&id==point)next();}
    void updateAI(uint32_t diff) override {
        if(boltMs>diff){boltMs-=diff;return;}
        boltMs=swpRearm(boltMs,500,diff);
        std::vector<LocalRealmPlayer*> list;
        for(auto* p:g.swpPlayersNear(me(),me().x,me().y,me().z,45.f,players()))if(!g.sunwellVengeance(me().instanceId,p->guid))list.push_back(p);
        if(list.empty())return;
        auto* t=list[urand(0,uint32_t(list.size()-1))];
        g.npcAuraDamage(me(),*t,kShadowBolt,32,g.sunwellShielded(me().instanceId,t->x,t->y,t->z)?40u:1000u,players(),false);
    }
};

// port 25653  EasternKingdoms/SunwellPlateau/boss_kiljaeden.cpp
/// 4.1546 the Power of the Blue Flight (25653): the drake an Orb of the Blue Flight's user summons (Summon Blue Drake 45836,
/// 2 minutes) and rides (Vengeance of the Blue Flight 45839). Here it follows its rider; its Shield of the Blue is cast by
/// Kil'jaeden's port 3 s into each Darkness of a Thousand Souls (the instance section's sunwellDrakesShield).
/// Deviation: the possession (45839, refused) is not carried - the rider keeps their own body and the drake is driven by the
/// port; its breaths (45856, 45860) and Blink (45862) are not cast.
struct PortBlueDrake : LocalCreatureAI {
    uint64_t rider=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(0);}
    void updateAI(uint32_t) override {
        const uint64_t r=g.sunwellDrakeRider(me().instanceId,guid);
        if(r&&r!=rider){rider=r;moveFollow(r,2.f,float(M_PI));}
    }
};

// port 25319 npc_kalecgos_kj EasternKingdoms/SunwellPlateau/boss_kiljaeden.cpp
/// 4.1546 npc_kalecgos_kj (NullCreatureAI). ACTION_START_AERIAL_SUPPORT: Arcane Bolt (45670). ACTION_START_POST_EVENT: his
/// motion stopped, the bolt off, on the ground, Teleport and Transform (46473: Kalec, at 1666.88, 631.915, 28.06); 35 s later
/// the outro: his goodbye; two Shattered Sun Riftwakers (26289) teleporting in and walking to their places; two Shattrath
/// Portal Dummies (26251, 10 s) rising 30 yd with the riftwakers' Open Portal from Shattrath (46801); the Inert Portal
/// (26254) with Boss Arcane Portal State (42047); two files of ten Shattered Sun Soldiers (26259: the first walks to its
/// place 5 s later, the others follow 3 yd behind and face its way after 12 s / 14.5 s); Lady Liadrin (26247) and Prophet
/// Velen (26246, walking to 1710.15, 639.23); Velen's lines; the Core of Entropius (26262) sinking to 30 yd height under
/// Velen's Call Entropius (46818); Liadrin's walk and lines; the core's Blaze to Light (46821), its descent to 28 yd and
/// Sunwell Ignition! (46822); the last lines with Liadrin kneeling; Velen's and the soldiers' departure through the portal;
/// the portal and the riftwakers despawned.
/// Deviations: 46473's TELEPORT_UNITS (a creature's teleport) is the port's near teleport after the cast (its transform
/// aura is the cast's own); SetCanFly / disable-gravity and the hover are not carried; the core's 0.75 scale and
/// Liadrin's kneel (UNIT_STAND_STATE_KNEEL) are not carried; MoveDelayed's spline facing is the point move alone.
struct PortKalecgosKj : LocalCreatureAI {
    enum : uint32_t { kArcaneBolt=45670, kTeleportAndTransform=46473, kTeleportVisual=35517, kOpenPortalFromShattrath=46801,
                      kBossArcanePortalState=42047, kCallEntropius=46818, kBlazeToLight=46821, kSunwellIgnition=46822,
                      kRiftwaker=26289, kPortalDummy=26251, kInertPortal=26254, kSoldier=26259, kLiadrin=26247, kVelen=26246,
                      kCore=26262 };
    enum : uint8_t { kSayGoodbye=9, kVelen1=0, kVelen2=1, kVelen3=2, kVelen4=3, kVelen5=4, kVelen6=5, kVelen7=6, kVelen8=7, kVelen9=8,
                     kLiadrin1=0, kLiadrin2=1, kLiadrin3=2 };
    static constexpr int32_t kActionPostEvent=1,kActionAerialSupport=3;
    std::vector<uint64_t> list;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        scheduler.cancelAll();setReactState(0);
        const auto copy=list;list.clear();
        for(const uint64_t id:copy)if(auto* m=creatureUnit(id);m&&!m->npcUnsummoned)despawnOrUnsummon(*m);
    }
    void doAction(int32_t action) override {
        if(action==kActionAerialSupport)doCastSelf(kArcaneBolt,true);
        else if(action==kActionPostEvent) {
            stopMoving();
            removeAurasDueToSpell(kArcaneBolt);
            doCastSelf(kTeleportAndTransform,true);
            nearTeleportTo(1666.88f,631.915f,28.06f,6.14f); // 46473 EFFECT_1, spell_target_position
            scheduler.schedule(35000,[this](LocalTaskContext&){scene(1);});
        }
    }
    LocalRealmNpc* first(uint32_t entry_){for(const uint64_t id:list)if(auto* m=creatureUnit(id);m&&m->entry==entry_&&!m->npcUnsummoned)return m;return nullptr;}
    void justSummoned(LocalRealmNpc& s) override {
        list.push_back(s.guid);
        switch(s.entry) {
            case kRiftwaker:
                castSpellBy(s,0,kTeleportVisual,true);
                if(list.size()==1){g.npcMovePoint(s,0,1727.08f,656.82f,28.37f);s.orientation=5.14f;}
                else{g.npcMovePoint(s,0,1738.84f,627.32f,28.26f);s.orientation=2.0f;}
                break;
            case kPortalDummy: {
                LocalRealmNpc* rift=nullptr;float best=10.f*10.f;
                for(const uint64_t id:list)if(auto* m=creatureUnit(id);m&&m->entry==kRiftwaker){const float d=distance2(m->x,m->y,m->z,s.x,s.y,s.z);if(d<=best){best=d;rift=m;}}
                if(rift)castSpellBy(*rift,s.guid,kOpenPortalFromShattrath,false);
                g.npcMovePoint(s,0,s.x,s.y,s.z+30.f);
                break;
            }
            case kInertPortal:castSpellBy(s,0,kBossArcanePortalState,true);break;
            case kSoldier:case kLiadrin:castSpellBy(s,0,kTeleportVisual,true);break;
            case kVelen:castSpellBy(s,0,kTeleportVisual,true);g.npcMovePoint(s,0,1710.15f,639.23f,27.311f);break;
            case kCore:g.npcMovePoint(s,0,s.x,s.y,30.f);break;
            default:break;
        }
    }
    /// EVENT_SCENE_05 / 06: the first soldier and its nine followers.
    void soldiers(float x,float y,float z,float o,uint32_t fixMs) {
        auto* lead=summon(kSoldier,1729.48f,640.49f,28.06f,3.49f,kLocalSummonManual,0);
        if(!lead)return;
        const uint64_t leadId=lead->guid;
        std::vector<uint64_t> followers;
        for(uint8_t i=0;i<9;++i)
            if(auto* f=summon(kSoldier,1729.48f+5.f*std::cos(i*2.f*float(M_PI)/9.f),640.49f+5.f*std::sin(i*2.f*float(M_PI)/9.f),28.06f,3.49f,kLocalSummonManual,0))
                followers.push_back(f->guid);
        for(const uint64_t id:followers)if(auto* f=creatureUnit(id);f)if(auto* l=creatureUnit(leadId))moveFollowBy(*f,leadId,3.f,std::atan2(l->y-f->y,l->x-f->x));
        scheduler.schedule(5000,[this,leadId,x,y,z,o](LocalTaskContext&){if(auto* l=creatureUnit(leadId)){g.npcMovePoint(*l,0,x,y,z);l->orientation=o;}}); // MoveDelayed
        scheduler.schedule(fixMs,[this,leadId,followers](LocalTaskContext&){ // FixOrientation
            if(auto* l=creatureUnit(leadId))for(const uint64_t id:followers)if(auto* f=creatureUnit(id))f->orientation=l->orientation;
        });
    }
    void next(uint8_t n,uint32_t ms){scheduler.schedule(ms,[this,n](LocalTaskContext&){scene(n);});}
    void talkOfEntry(uint32_t entry_,uint8_t group){if(auto* m=first(entry_))talkOf(*m,group);}
    void scene(uint8_t n) {
        switch(n) {
            case 1:talk(kSayGoodbye);next(2,15000);break;
            case 2:summon(kRiftwaker,1688.42f,641.82f,27.60f,0.67f,kLocalSummonManual,0);summon(kRiftwaker,1712.58f,616.29f,27.78f,0.76f,kLocalSummonManual,0);next(3,6000);break;
            case 3:
                summon(kPortalDummy,1727.08f+std::cos(5.14f),656.82f+std::sin(5.14f),28.37f+2.f,0.f,kLocalSummonTimed,10000);
                summon(kPortalDummy,1738.84f+std::cos(2.0f),627.32f+std::sin(2.0f),28.26f+2.f,0.f,kLocalSummonTimed,10000);
                next(4,11000);break;
            case 4:summon(kInertPortal,1734.96f,642.43f,28.06f,3.49f,kLocalSummonManual,0);next(5,4000);break;
            case 5:soldiers(1718.70f,607.78f,28.06f,2.323f,12000);next(6,10000);break;
            case 6:soldiers(1678.69f,649.27f,28.06f,5.46f,14500);next(7,12000);break;
            case 7:summon(kLiadrin,1719.87f,644.265f,28.06f,3.83f,kLocalSummonManual,0);summon(kVelen,1717.97f,646.44f,28.06f,3.94f,kLocalSummonManual,0);next(8,7000);break;
            case 8:talkOfEntry(kVelen,kVelen1);next(9,25000);break;
            case 9:talkOfEntry(kVelen,kVelen2);next(10,14500);break;
            case 10:talkOfEntry(kVelen,kVelen3);next(11,12500);break;
            case 11:summon(kCore,1698.86f,628.73f,92.83f,0.f,kLocalSummonManual,0);if(auto* v=first(kVelen))castSpellBy(*v,0,kCallEntropius,false);next(12,8000);break;
            case 12:if(auto* v=first(kVelen)){auto* saved=self;self=v;interruptNonMeleeSpells();self=saved;talkOf(*v,kVelen4);}next(13,20000);break;
            case 13:if(auto* l=first(kLiadrin))g.npcMovePoint(*l,0,1711.28f,637.29f,27.29f);next(14,6000);break;
            case 14:talkOfEntry(kLiadrin,kLiadrin1);next(15,10000);break;
            case 15:talkOfEntry(kVelen,kVelen5);next(16,14000);break;
            case 16:talkOfEntry(kLiadrin,kLiadrin2);next(17,2000);break;
            case 17:talkOfEntry(kVelen,kVelen6);next(18,3000);break;
            case 18:if(auto* c=first(kCore)){auto* saved=self;self=c;removeAllAuras();self=saved;castSpellBy(*c,0,kBlazeToLight,true);}next(19,8000);break;
            case 19:if(auto* c=first(kCore))g.npcMovePoint(*c,0,c->x,c->y,28.f);next(20,2000);break;
            case 20:if(auto* c=first(kCore))castSpellBy(*c,0,kSunwellIgnition,true);next(21,3000);break;
            case 21:talkOfEntry(kVelen,kVelen7);next(22,15000);break;
            case 22:talkOfEntry(kLiadrin,kLiadrin3);next(23,20000);break;
            case 23:talkOfEntry(kVelen,kVelen8);next(24,8000);break;
            case 24:talkOfEntry(kVelen,kVelen9);next(25,5000);break;
            case 25:
                if(auto* v=first(kVelen)) {
                    g.npcMovePoint(*v,0,1739.38f,643.79f,28.06f);
                    const uint64_t id=v->guid;
                    scheduler.schedule(5000,[this,id](LocalTaskContext&){if(auto* m=creatureUnit(id))despawnOrUnsummon(*m);});
                }
                next(26,3000);break;
            case 26:
                for(const uint64_t id:list)if(auto* s=creatureUnit(id);s&&s->entry==kSoldier&&!s->npcUnsummoned) {
                    g.npcMovePoint(*s,0,1739.38f,643.79f,28.06f);
                    const uint32_t ms=uint32_t(std::sqrt(distance2(s->x,s->y,0.f,1734.96f,642.43f,0.f))*100.f);
                    scheduler.schedule(std::max(ms,1u),[this,id](LocalTaskContext&){if(auto* m=creatureUnit(id))despawnOrUnsummon(*m);});
                }
                next(27,7000);break;
            case 27:
                for(const uint64_t id:list)if(auto* s=creatureUnit(id);s&&(s->entry==kInertPortal||s->entry==kRiftwaker)&&!s->npcUnsummoned)despawnOrUnsummon(*s);
                break;
            default:break;
        }
    }
    void updateAI(uint32_t diff) override {scheduler.update(diff);}
};
