// the dungeons' and raids' non-boss C++ creature scripts (included right after local_boss_ports_northrend.inc;
// makeCreatureAI dispatches them). Each port follows its pinned source (`// port <entry> <script> <source>`;
// tools/local_realm/creature_ports.json); the realm runs normal difficulty, so the IsHeroic() / Is25ManRaid() branches take
// their normal side.

/// 4.1453 Unit::IsInCombat of a character: it is on a creature's threat list or attacking one.
static bool localInstanceNpcPlayerInCombat(Impl& g,const LocalRealmPlayer& p) {
    if(p.attackTarget)return true;
    for(const auto& n:g.npcs)if(!n.dead)for(const auto& e:n.threat)if(e.guid==p.guid)return true;
    return false;
}

// port 15235 npc_vekniss_stinger Kalimdor/TempleOfAhnQiraj/temple_of_ahnqiraj.cpp
// npc_vekniss_stinger: at the pull its Stinger Charge at the puller (the buffed charge 26082 when the puller carries
// Vekniss Catalyst 26078, else 26081); every 6 s a charge at a random character within 20 yd, one carrying the catalyst
// first.
struct PortVeknissStinger : LocalCreatureAI {
    enum : uint32_t { kVeknissCatalyst=26078, kChargeNormal=26081, kChargeBuffed=26082 };
    using LocalCreatureAI::LocalCreatureAI;
    void charge(uint64_t target){doCast(target,unitHasAura(target,kVeknissCatalyst)?kChargeBuffed:kChargeNormal,true);}
    void reset() override {scheduler.cancelAll();}
    void justEngagedWith(uint64_t who) override {
        charge(who);
        scheduler.schedule(6000,[this](LocalTaskContext& c){
            uint64_t target=selectTarget(Select::Random,0,20.f,true,true,int32_t(kVeknissCatalyst));
            if(!target)target=selectTarget(Select::Random,0,20.f,true);
            if(target)charge(target);
            c.repeat(6000);});
    }
    void updateAI(uint32_t diff) override {if(!updateVictim())return;scheduler.update(diff);doMeleeAttackIfReady();}
};

// port 15327 npc_hivezara_stinger Kalimdor/RuinsOfAhnQiraj/ruins_of_ahnqiraj.cpp
// npc_hivezara_stinger: at the pull its Stinger Charge at the puller (25191 with Hive'Zara Catalyst 25187, else
// 25190); at 5 s (4.5-6.5 s) a charge at a random character within 20 yd other than its victim, one with the catalyst
// first.
struct PortHiveZaraStinger : LocalCreatureAI {
    enum : uint32_t { kHiveZaraCatalyst=25187, kChargeNormal=25190, kChargeBuffed=25191 };
    using LocalCreatureAI::LocalCreatureAI;
    void charge(uint64_t target){doCast(target,unitHasAura(target,kHiveZaraCatalyst)?kChargeBuffed:kChargeNormal,true);}
    void reset() override {scheduler.cancelAll();}
    void justEngagedWith(uint64_t who) override {
        charge(who);
        scheduler.schedule(5000,[this](LocalTaskContext& c){
            uint64_t target=selectTarget(Select::Random,0,20.f,true,false,int32_t(kHiveZaraCatalyst));
            if(!target)target=selectTarget(Select::Random,0,20.f,true,false);
            if(target)charge(target);
            c.repeat(4500,6500);});
    }
    void updateAI(uint32_t diff) override {if(!updateVictim())return;scheduler.update(diff);doMeleeAttackIfReady();}
};

// port 15311 npc_anubisath_warder Kalimdor/TempleOfAhnQiraj/temple_of_ahnqiraj.cpp
// npc_anubisath_warder: at the pull one of Fear / Entangling Roots (5 s, every 20 s), one of Silence / Dust Cloud
// (4 s, every 15 s), and Fire Nova at 2 s (8-15 s) - each an area cast around itself.
struct PortAnubisathWarder : LocalCreatureAI {
    enum : uint32_t { kFear=26070, kEntanglingRoots=26071, kSilence=26069, kDustCloud=26072, kFireNova=26073 };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {scheduler.cancelAll();}
    void justEngagedWith(uint64_t) override {
        const uint32_t control=urand(0,1)?kFear:kEntanglingRoots;
        const uint32_t mute=urand(0,1)?kSilence:kDustCloud;
        scheduler.schedule(5000,[this,control](LocalTaskContext& c){doCastAOE(control,true);c.repeat(20000);})
            .schedule(4000,[this,mute](LocalTaskContext& c){doCastAOE(mute,true);c.repeat(15000);})
            .schedule(2000,[this](LocalTaskContext& c){doCastAOE(kFireNova,true);c.repeat(8000,15000);});
    }
    void updateAI(uint32_t diff) override {if(!updateVictim())return;scheduler.update(diff);doMeleeAttackIfReady();}
};

// port 15316 npc_ahnqiraji_critter Kalimdor/TempleOfAhnQiraj/temple_of_ahnqiraj.cpp
// port 15317 npc_ahnqiraji_critter Kalimdor/TempleOfAhnQiraj/temple_of_ahnqiraj.cpp
// npc_ahnqiraji_critter (Qiraji Scarab, Qiraji Scorpion): its faction restored at reset; unless it is one of the
// Twin Emperors' pet bugs (its linked respawn master Vek'lor 15276), every 3.5-4 s (first at 0.1 s) it attacks the nearest
// character within 10 yd that is in combat. Engaged, the scorpion's Pierce Armor at 2-5 s (5-9 s) and Acid Spit at 5-9 s
// (6-12 s) on its victim; a dead scorpion's corpse goes after 5 s.
struct PortAhnQirajiCritter : LocalCreatureAI {
    enum : uint32_t { kPierceArmor=6016, kAcidSpit=26050, kQirajiScorpion=15317, kVeklor=15276 };
    using LocalCreatureAI::LocalCreatureAI;
    bool twinsPet() {
        const uint32_t master=localLinkedRespawnMaster(me().spawnId);
        if(!master)return false;
        for(const auto& s:g.content->spawns)if(s.id==master)return s.entry==kVeklor;
        return false;
    }
    void reset() override {
        me().npcFactionOverride=0; // Creature::RestoreFaction
        scheduler.cancelAll();
        if(twinsPet())return;
        scheduler.schedule(100,[this](LocalTaskContext& c){
            LocalRealmPlayer* nearest=nullptr;float best=10.f*10.f;
            for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==me().mapId&&p->instanceId==me().instanceId) {
                const float d=distance2(me().x,me().y,me().z,p->x,p->y,p->z);if(d<=best){best=d;nearest=p;}
            }
            if(nearest&&localInstanceNpcPlayerInCombat(g,*nearest))attackStart(me(),nearest->guid);
            c.repeat(3500,4000);});
    }
    void justEngagedWith(uint64_t) override {
        scheduler.cancelAll();
        if(entry!=kQirajiScorpion)return;
        scheduler.schedule(2000,5000,[this](LocalTaskContext& c){doCastVictim(kPierceArmor,true);c.repeat(5000,9000);})
            .schedule(5000,9000,[this](LocalTaskContext& c){doCastVictim(kAcidSpit,true);c.repeat(6000,12000);});
    }
    void justDied(uint64_t) override {
        if(entry==kQirajiScorpion){me().npcDespawnPending=true;me().npcDespawnDelayMs=5000;}
    }
    void updateAI(uint32_t diff) override {scheduler.update(diff);if(!updateVictim())return;doMeleeAttackIfReady();}
};

// port 17724 npc_underbat Outland/CoilfangReservoir/underbog/underbog.cpp
// npc_underbat: engaged, every 1.2-12.5 s Tentacle Lash at a random living character of its threat list within 5 yd
// behind it (outside its frontal half circle).
struct PortUnderbat : LocalCreatureAI {
    enum : uint32_t { kTentacleLash=34171 };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {scheduler.cancelAll();}
    bool behind(uint64_t target) {
        float x,y,z;if(!unitPosition(target,x,y,z))return false;
        const float d=std::remainder(std::atan2(y-me().y,x-me().x)-me().orientation,2.f*float(M_PI));
        return std::abs(d)>float(M_PI)/2.f; // !HasInArc(M_PI): outside the 90-degree half-angle in front
    }
    void justEngagedWith(uint64_t) override {
        scheduler.schedule(1200,12500,[this](LocalTaskContext& c){
            std::vector<uint64_t> pool;
            for(const auto& e:me().threat)if(e.guid)if(auto* p=playerUnit(e.guid);p&&!p->dead&&p->health&&
                localWithinCombatRange(distance2(me().x,me().y,me().z,p->x,p->y,p->z),5.f,ownReach(),unitReach(p->guid))&&behind(p->guid))pool.push_back(p->guid);
            if(!pool.empty())doCast(pool[urand(0,uint32_t(pool.size()-1))],kTentacleLash);
            c.repeat(1200,12500);});
    }
    void updateAI(uint32_t diff) override {if(!updateVictim())return;scheduler.update(diff);doMeleeAttackIfReady();}
};

// port 27641 npc_centrifuge_construct Northrend/Nexus/Oculus/oculus.cpp
// npc_centrifuge_constructAI: Empowering Blows at the pull. (Its DamageTaken puts a drake's charmer in combat with it -
// the drakes' riders here are the characters themselves, already in combat by their own hits.)
struct PortCentrifugeConstruct : LocalCreatureAI {
    enum : uint32_t { kEmpoweringBlows=50044 };
    using LocalCreatureAI::LocalCreatureAI;
    void justEngagedWith(uint64_t) override {doCastAOE(kEmpoweringBlows);}
    // instance_oculus::OnUnitDeath: SetData(DATA_CC_COUNT) - the saved counter Varos Cloudstrider reads (the instance has
    // no ported script; the construct's death raises it).
    void justDied(uint64_t) override {setInstanceData(5,1);}
};

// port 29830 npc_living_mojo Northrend/Gundrak/boss_drakkari_colossus.cpp
// npc_living_mojoAI (the placed mojos; a summoned one is the colossus' own and does not fight): Mojo Puddle on
// itself every 13 s and Mojo Wave at its victim every 15 s (first at 13 s and 15 s from its reset), while not casting.
struct PortLivingMojo : LocalCreatureAI {
    enum : uint32_t { kMojoPuddle=55627, kMojoWave=55626 };
    enum : uint32_t { kEventPuddle=1, kEventWave=2 };
    using LocalCreatureAI::LocalCreatureAI;
    bool summoned() const {return self->npcSummonType!=0;}
    void reset() override {events.reset();events.schedule(kEventPuddle,13000);events.schedule(kEventWave,15000);}
    void moveInLineOfSight(uint64_t) override {}
    void updateAI(uint32_t diff) override {
        if(summoned()||!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case kEventPuddle:doCastSelf(kMojoPuddle);events.schedule(kEventPuddle,13000);break;
            case kEventWave:doCastVictim(kMojoWave);events.schedule(kEventWave,15000);break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// port 34146 npc_ulduar_snow_mound Northrend/Ulduar/Ulduar/ulduar.cpp
// port 34150 npc_ulduar_snow_mound Northrend/Ulduar/Ulduar/ulduar.cpp
// port 34151 npc_ulduar_snow_mound Northrend/Ulduar/Ulduar/ulduar.cpp
// npc_ulduar_snow_mound: the first character within 10 yd in its line of sight wakes it - its Snow Mound Particles
// go and 4 / 6 / 8 Winter Jormungars (34137) burst out, one every 2 s, within 4 yd at a random angle, each in combat with
// the zone (TEMPSUMMON_CORPSE_TIMED_DESPAWN, 300 s). The Snow Mound object beside it (194907) is not removed.
struct PortUlduarSnowMound : LocalCreatureAI {
    enum : uint32_t { kSnowMoundParticles=64615, kWinterJormungar=34137 };
    using LocalCreatureAI::LocalCreatureAI;
    bool activated=false;uint32_t count=0,counter=0;
    void moveInLineOfSight(uint64_t who) override {
        if(activated)return;
        auto* p=playerUnit(who);if(!p)return;
        if(std::hypot(p->x-me().x,p->y-me().y)>10.f)return;
        if(!g.collision.isInLineOfSight(me().mapId,me().x,me().y,me().z+5.f,p->x,p->y,p->z+5.f,false))return;
        switch(entry){case 34146:count=4;break;case 34150:count=6;break;case 34151:count=8;break;default:return;}
        activated=true;
        removeAurasDueToSpell(kSnowMoundParticles);
        scheduler.schedule(0,[this](LocalTaskContext& c){
            ++counter;
            const float a=float(urand(0,10000))/10000.f*2.f*float(M_PI),d=float(urand(0,10000))/10000.f*4.f;
            if(auto* j=summon(kWinterJormungar,me().x+std::cos(a)*d,me().y+std::sin(a)*d,me().z+1.f,0.f,kLocalSummonCorpseTimed,300000))
                g.smartSetInCombatWithZone(*j,0.f,players());
            if(counter<count)c.repeat(2000);});
    }
    void updateAI(uint32_t diff) override {scheduler.update(diff);}
};

// port 29395 npc_erekem_guard Northrend/VioletHold/boss_erekem.cpp
// npc_erekem_guard: at the pull in combat with the zone, Gushing Wound at 1-3 s (7-12 s), Howling Screech at 8-13 s
// (8-13 s) and Strike at 4-8 s (4-8 s) on its victim; Erekem (29315), when not yet in combat, attacks the puller. No attack
// on sight (its MoveInLineOfSight is empty).
struct PortErekemGuard : LocalCreatureAI {
    enum : uint32_t { kGushingWound=39215, kHowlingScreech=54462, kStrike=14516, kErekem=29315 };
    enum : uint32_t { kEventGushingWound=1, kEventHowlingScreech, kEventStrike };
    using LocalCreatureAI::LocalCreatureAI;
    void initializeAI() override {sightAggro=false;reset();}
    void reset() override {events.reset();}
    void justEngagedWith(uint64_t who) override {
        doZoneInCombat();
        events.reset();
        events.schedule(kEventGushingWound,urand(1000,3000));
        events.schedule(kEventHowlingScreech,urand(8000,13000));
        events.schedule(kEventStrike,urand(4000,8000));
        for(auto* e:creaturesWithEntry(kErekem))if(!e->dead&&!creatureEngaged(*e)){attackStart(*e,who);break;}
    }
    void moveInLineOfSight(uint64_t) override {}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case kEventGushingWound:doCastVictim(kGushingWound);events.repeat(urand(7000,12000));break;
            case kEventHowlingScreech:doCastVictim(kHowlingScreech);events.repeat(urand(8000,13000));break;
            case kEventStrike:doCastVictim(kStrike);events.repeat(urand(4000,8000));break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// npc_enslaved_proto_drake (24083) is ported in local_boss_ports_dungeons2.inc (4.1448).

// port 11391 npc_vilebranch_speaker EasternKingdoms/ZulGurub/boss_mandokir.cpp
// npc_vilebranch_speaker: Demoralizing Shout around it at 2-4 s (22-30 s) and Cleave on its victim at 5-8 s (6-9 s);
// its death sets Bloodlord Mandokir's boss state to SPECIAL (DATA_MANDOKIR 6).
struct PortVilebranchSpeaker : LocalCreatureAI {
    enum : uint32_t { kDemoralizingShout=13730, kCleave=15284, kDataMandokir=6 };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {scheduler.cancelAll();}
    void justEngagedWith(uint64_t) override {
        scheduler.schedule(2000,4000,[this](LocalTaskContext& c){doCastAOE(kDemoralizingShout);c.repeat(22000,30000);})
            .schedule(5000,8000,[this](LocalTaskContext& c){doCastVictim(kCleave,true);c.repeat(6000,9000);});
    }
    void justDied(uint64_t) override {setBossState(kDataMandokir,kLocalBossSpecial);}
    void updateAI(uint32_t diff) override {if(!updateVictim())return;scheduler.update(diff);doMeleeAttackIfReady();}
};

// port 25367 npc_sunblade_arch_mage EasternKingdoms/SunwellPlateau/instance_sunwell_plateau.cpp
// npc_sunblade_arch_mage: Arcane Explosion around it at 6-12 s (12-18 s); at 8-15 s (20-25 s), with a random
// character within 30 yd, Frost Nova around it. Its Blink to that character (28401, a teleport the creature spell runtime
// does not move) is not reproduced: the nova lands where it stands.
struct PortSunbladeArchMage : LocalCreatureAI {
    enum : uint32_t { kArcaneExplosion=46553, kFrostNova=46555 };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {scheduler.cancelAll();}
    void justEngagedWith(uint64_t) override {
        scheduler.schedule(6000,12000,[this](LocalTaskContext& c){doCastAOE(kArcaneExplosion);c.repeat(12000,18000);})
            .schedule(8000,15000,[this](LocalTaskContext& c){if(selectTarget(Select::Random,0,30.f,true))doCastAOE(kFrostNova,true);c.repeat(20000,25000);});
    }
    void updateAI(uint32_t diff) override {if(!updateVictim())return;scheduler.update(diff);doMeleeAttackIfReady();}
};

// port 37027 npc_icc_skybreaker_hierophant Northrend/IcecrownCitadel/icecrown_citadel.cpp
// port 37030 npc_icc_skybreaker_hierophant Northrend/IcecrownCitadel/icecrown_citadel.cpp
// npc_icc_skybreaker_hierophantAI (Skybreaker Hierophant, Kor'kron Primalist): at 5-15 s each (10-20 s) Renew
// 69899, Heal 69882 and 69898 at the most injured friend within 35 yd (5000 missing), Holy Smite 69968 at its victim at
// 1-3 s (2-3 s), while not casting. (AttackStartCaster's 20 yd chase distance is not run.)
struct PortIccSkybreakerHierophant : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reset();}
    void justEngagedWith(uint64_t) override {
        events.reset();events.schedule(1,urand(5000,15000));events.schedule(2,urand(5000,15000));events.schedule(3,urand(5000,15000));
        events.schedule(4,urand(1000,3000));
    }
    void healFriend(uint32_t spell){if(auto* t=doSelectLowestHpFriendly(35.f,5000))doCast(t->guid,spell);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case 1:healFriend(69899);events.repeat(urand(10000,20000));break;
            case 2:healFriend(69882);events.repeat(urand(10000,20000));break;
            case 3:healFriend(69898);events.repeat(urand(10000,20000));break;
            case 4:doCastVictim(69968);events.repeat(urand(2000,3000));break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// port 37021 npc_icc_skybreaker_vicar Northrend/IcecrownCitadel/icecrown_citadel.cpp
// npc_icc_skybreaker_vicarAI: at 5-15 s each (10-20 s) 69963 and 69910 at the most injured friend within 35 yd
// (5000 missing), 69967 at its victim at 1-3 s (2-3 s), while not casting.
struct PortIccSkybreakerVicar : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reset();}
    void justEngagedWith(uint64_t) override {events.reset();events.schedule(1,urand(5000,15000));events.schedule(2,urand(5000,15000));events.schedule(3,urand(1000,3000));}
    void healFriend(uint32_t spell){if(auto* t=doSelectLowestHpFriendly(35.f,5000))doCast(t->guid,spell);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case 1:healFriend(69963);events.repeat(urand(10000,20000));break;
            case 2:healFriend(69910);events.repeat(urand(10000,20000));break;
            case 3:doCastVictim(69967);events.repeat(urand(2000,3000));break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// port 37144 npc_icc_skybreaker_marksman Northrend/IcecrownCitadel/icecrown_citadel.cpp
// npc_icc_skybreaker_marksmanAI: 69989 at its victim at 5-10 s (5-10 s) and 69975 at 5-15 s (10-15 s), while not
// casting. Its DoSpellAttackIfReady(69974) - Shoot as its swing - is carried as the melee swing; the 20 yd caster chase
// is not run.
struct PortIccSkybreakerMarksman : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reset();}
    void justEngagedWith(uint64_t) override {events.reset();events.schedule(1,urand(5000,10000));events.schedule(2,urand(5000,15000));}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case 1:doCastVictim(69989);events.repeat(urand(5000,10000));break;
            case 2:doCastVictim(69975);events.repeat(urand(10000,15000));break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// port 37038 npc_icc_vengeful_fleshreaper Northrend/IcecrownCitadel/icecrown_citadel.cpp
// npc_icc_vengeful_fleshreaperAI: its Leaping Face Maul (71164) at its victim when that is 5-30 yd away and not
// carrying 71163 (15-20 s, else a retry in 3 s; first at 3-6 s from its reset). The pipe walkers' patrol along the
// VengefulWP points and their jump at the puller are not reproduced: they fight from where they stand.
struct PortIccVengefulFleshreaper : LocalCreatureAI {
    enum : uint32_t { kLeapingFaceMaul=71164, kLeapingFaceMaulAura=71163 };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reset();events.schedule(1,urand(3000,6000));}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        if(events.execute()==1) {
            const uint64_t v=victim();float x,y,z;
            if(v&&!unitHasAura(v,kLeapingFaceMaulAura)&&unitPosition(v,x,y,z)) {
                const float d=std::sqrt(distance2(me().x,me().y,me().z,x,y,z));
                if(d>5.f&&d<30.f){doCast(v,kLeapingFaceMaul);events.repeat(urand(15000,20000));}
                else events.repeat(3000);
            } else events.repeat(3000);
        }
        doMeleeAttackIfReady();
    }
};

// port 16998 npc_mr_bigglesworth Northrend/Naxxramas/instance_naxxramas.cpp
// npc_mr_bigglesworth (CritterAI): at its death Kel'Thuzad (15990) says SAY_CAT_DIED (group 5).
struct PortMrBigglesworth : LocalCreatureAI {
    enum : uint32_t { kKelThuzad=15990 };
    enum : uint8_t { kSayCatDied=5 };
    using LocalCreatureAI::LocalCreatureAI;
    void justDied(uint64_t) override {for(auto* k:creaturesWithEntry(kKelThuzad)){talkBy(*k,kSayCatDied);break;}}
};

// port 38410 npc_icc_severed_essence Northrend/IcecrownCitadel/icecrown_citadel.cpp
// npc_icc_severed_essenceAI: the Val'kyr Herald's DoAction hands it its victim's class; it then runs that class's
// rows of sesi_spells (each first at a quarter of its cooldown, then every cooldown, while not casting): at its victim, or
// at the most injured friend within the row's range less 3 yd (any missing health). The rows whose spells the creature
// spell runtime does not cast (Paladin 57767 and its own 71953 on itself, Death Knight 49576 and 71951, Druid 71925,
// Warlock 71965, Mage 71929) are left out, as are the druid's display and the CanAIAttack area limit; the hunter's Shoot
// as its swing (71927) is carried as the melee swing.
struct PortIccSeveredEssence : LocalCreatureAI {
    struct Row { uint8_t cls; uint32_t spell; uint32_t cooldownMs; uint8_t targetType; float range; };
    static constexpr Row kRows[] = {
        {7,71938,5000,1,0.f},{9,71937,10000,1,0.f},{4,71933,8000,1,0.f},{8,71928,4000,1,40.f},{2,71930,5000,2,40.f},
        {4,71955,40000,1,30.f},{5,71931,5000,2,40.f},{7,71934,7000,1,0.f},{6,71924,8000,1,0.f},{5,71932,8000,2,40.f},
        {11,71926,10000,1,0.f},{9,71936,9000,1,0.f},{4,57640,3000,1,0.f},{1,71961,5000,1,0.f},{1,53395,5000,1,0.f},
        {1,71552,5000,1,0.f},{3,36984,7000,1,0.f},{3,29576,5000,1,0.f}};
    using LocalCreatureAI::LocalCreatureAI;
    uint8_t cls=0;
    void doAction(int32_t a) override {
        cls=uint8_t(a);
        for(uint32_t i=0;i<std::size(kRows);++i)if(kRows[i].cls==cls)events.schedule(i+1,kRows[i].cooldownMs/4);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        if(const uint32_t e=events.execute()) {
            const Row& r=kRows[e-1];
            uint64_t target=0;
            if(r.targetType==1)target=victim();
            else if(auto* f=doSelectLowestHpFriendly(r.range-3.f))target=f->guid;
            if(target)doCast(target,r.spell);
            events.repeat(r.cooldownMs);
        }
        doMeleeAttackIfReady();
    }
};

// port 37132 npc_frostwing_vrykul Northrend/IcecrownCitadel/icecrown_citadel.cpp
// port 38125 npc_frostwing_vrykul Northrend/IcecrownCitadel/icecrown_citadel.cpp
// port 37127 npc_frostwing_vrykul Northrend/IcecrownCitadel/icecrown_citadel.cpp
// port 37134 npc_frostwing_vrykul Northrend/IcecrownCitadel/icecrown_citadel.cpp
// port 37133 npc_frostwing_vrykul Northrend/IcecrownCitadel/icecrown_citadel.cpp
// npc_frostwing_vrykulAI, the Frostwing Halls' Ymirjar. Out of combat the Deathbringer and the Frostbinder cast Spirit
// Stream (69929) at the nearest Invisible Stalker 38310 within 50 yd every 33 s. Engaged: their casts stop, they call for help
// (8.5 yd; here the assistance call), the Frostbinder fights where it stands. Huntress: Ice Trap 71249 at 10-15 s (35-40 s),
// Rapid Shot 71251 at 8-12 s (25-30 s), Volley 71252 at 6-10 s (25-35 s; at a random character within 35 yd more than 10 yd
// away, else retried 2.5 s later), in the 25-player modes Summon Warhawk 71705 at 5 s (its Frostwarden Warhawk 38154, here
// summoned by the port), and Shoot 71253 at a victim more than 5 yd away (every 2 s, its swing). Warlord: Whirlwind 41056
// every 6 s. Battle-Maiden: Barbaric Strike 71257 every 3 s, Adrenaline Rush 71258 at 8-12 s (15-25 s). Frostbinder:
// Arctic Chill 71270 at once, Frozen Orb 71274 at 15-25 s (40-50 s, the nearest character within 30 yd), Twisted Winds
// 71306 at 15-30 s (35-50 s). Deathbringer: Empowered Shadow Bolt 69528 every 2.5 s, Summon Undead 69516 every 45 s.
// Twisted Winds' swap is carried (see twistedWinds). The generator refuses Spirit Stream 69929, Ice Trap 71249, Rapid Shot 71251, Volley 71252, Arctic Chill 71270, Frozen Orb
// 71274 and Summon Undead 69516 (summoned objects, spell scripts or effects it does not decode): their events keep their
// timing and cast nothing. Deviations: the casters' 16 yd stand-off
// (AttackStartCaster) and the Frostbinder's hover are not kept; CanAIAttack's Frostwing Halls split (y 2660) is not kept.
struct PortFrostwingVrykul : LocalCreatureAI {
    enum : uint32_t { kBattleMaiden=37132,kDeathbringer=38125,kFrostbinder=37127,kHuntress=37134,kWarlord=37133,kWarhawk=38154,
                      kStalker=38310,kSpiritStream=69929 };
    uint32_t streamMs=0,shootMs=2000;
    using LocalCreatureAI::LocalCreatureAI;
    bool streamer() const {return entry==kDeathbringer||entry==kFrostbinder;}
    void reset() override {
        events.reset();streamMs=streamer()?1:0;
        switch(entry) {
            case kHuntress:events.schedule(1,urand(10000,15000));events.schedule(2,urand(8000,12000));events.schedule(3,urand(6000,10000));
                if(is25ManRaid())events.schedule(4,5000);break; // 4.1899 Is25ManRaid(): Summon Warhawk
            case kWarlord:events.schedule(11,6000);break;
            case kBattleMaiden:events.schedule(21,3000);events.schedule(22,urand(8000,12000));break;
            case kFrostbinder:events.schedule(31,0);events.schedule(32,urand(15000,25000));events.schedule(33,urand(15000,30000));break;
            case kDeathbringer:events.schedule(41,2500);events.schedule(42,5000);break;
            default:break;
        }
    }
    void justEngagedWith(uint64_t) override {
        interruptNonMeleeSpells();callForHelp();
        if(entry==kFrostbinder)setCombatMovement(false);
    }
    void updateAI(uint32_t diff) override {
        if(!engaged()&&streamMs) {
            if(streamMs>diff)streamMs-=diff;
            else{streamMs=33000;if(auto* s=findNearestCreature(kStalker,50.f))castSpell(s->guid,kSpiritStream);}
        }
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case 1:doCastSelf(71249);events.repeat(urand(35000,40000));break;
            case 2:doCastVictim(71251);events.repeat(urand(25000,30000));break;
            case 3: {
                const uint64_t t=selectTarget(Select::Random,0,35.f,true);
                float x,y,z;
                if(t&&unitPosition(t,x,y,z)&&distance2(x,y,z,me().x,me().y,me().z)>100.f){doCast(t,71252);events.repeat(urand(25000,35000));}
                else events.repeat(2500);
                break;
            }
            case 4:summon(kWarhawk,me().x,me().y,me().z,me().orientation,kLocalSummonCorpseTimed,60000);break;
            case 11:doCastVictim(41056);events.repeat(6000);break;
            case 21:doCastVictim(71257);events.repeat(3000);break;
            case 22:doCastSelf(71258);events.repeat(urand(15000,25000));break;
            case 31:doCastSelf(71270,true);break;
            case 32:if(auto* p=nearestPlayerWithin(30.f))doCast(p->guid,71274);events.repeat(urand(40000,50000));break;
            case 33:twistedWinds();events.repeat(urand(35000,50000));break;
            case 41:doCastVictim(69528);events.repeat(2500);break;
            case 42:doCastVictim(69516);events.repeat(45000);break;
            default:break;
        }
        if(casting())return;
        if(entry==kHuntress)if(const uint64_t v=victim()) {
            float x,y,z;
            if(unitPosition(v,x,y,z)&&distance2(x,y,z,me().x,me().y,me().z)>25.f) { // DoSpellAttackIfReady(Shoot)
                if(shootMs>diff)shootMs-=diff;else{shootMs=2000;doCastVictim(71253);}
                return;
            }
        }
        doMeleeAttackIfReady();
    }
    /// 4.1899 Twisted Winds 71306 (a dummy at TARGET_UNIT_NEARBY_ENTRY: conditions - a Huntress, Warlord, Battle-Maiden or
    /// Deathbringer below 99 % health; SpellHitTarget): it and that creature swap places (NearTeleportTo) and threat lists.
    void twistedWinds() {
        LocalRealmNpc* best=nullptr;float bd=40.f*40.f; // the spell's range (index 6: 40 yd)
        for(const uint32_t e:{kHuntress,kWarlord,kBattleMaiden,kDeathbringer})for(auto* c:creaturesWithEntryInRange(e,40.f)) {
            if(c->dead||c->guid==me().guid||uint64_t(c->health)*100u>=uint64_t(c->maxHealth)*99u)continue;
            const float d=distance2(c->x,c->y,c->z,me().x,me().y,me().z);if(d<bd){bd=d;best=c;}
        }
        if(!best)return;
        auto& m=me();
        const float x=m.x,y=m.y,z=m.z,o=m.orientation;
        nearTeleportTo(best->x,best->y,best->z,best->orientation);
        best->x=x;best->y=y;best->z=z;best->orientation=o;
        std::swap(m.threat,best->threat); // DoResetThreatList + AddThreat of the other's list, both ways
        m.targetGuid=0;best->targetGuid=0;
    }
    LocalRealmPlayer* nearestPlayerWithin(float r) {
        LocalRealmPlayer* best=nullptr;float bd=r*r;
        for(auto* p:players())if(p&&!p->dead&&p->mapId==me().mapId&&p->instanceId==me().instanceId) {
            const float d=distance2(p->x,p->y,p->z,me().x,me().y,me().z);if(d<=bd){bd=d;best=p;}
        }
        return best;
    }
};

// port 37098 npc_icc_valkyr_herald Northrend/IcecrownCitadel/icecrown_citadel.cpp
// npc_icc_valkyr_heraldAI: a character within 35 yd it is not yet fighting pulls it; at the pull its summons go and
// it fights the zone; every 25 s (5 s when no one was in reach; first at 10 s) Severed Essence (71906, triggered) at two
// random characters within 37.5 yd (4.1899 four in the 25-player modes: Is25ManRaid() ? 4 : 2). Each character the essence hits gets a Severed Essence (38410) at its spot that
// attacks it with the zone (TEMPSUMMON_TIMED_DESPAWN_OUT_OF_COMBAT, 30 s) and takes its class (DoAction); the summons go
// with its reset. The copied weapons and the Mirror Image look (60352) are not reproduced; its CanAIAttack area limit is
// not kept.
struct PortIccValkyrHerald : LocalCreatureAI {
    enum : uint32_t { kSeveredEssence=71906, kSeveredEssence25=71942, kSeveredEssenceNpc=38410 };
    using LocalCreatureAI::LocalCreatureAI;
    std::vector<uint64_t> summons;
    void despawnSummons(){const auto list=summons;summons.clear();for(const auto s:list)if(auto* m=creatureUnit(s))despawnOrUnsummon(*m);}
    void reset() override {events.reset();despawnSummons();}
    void justEngagedWith(uint64_t) override {events.reset();despawnSummons();events.schedule(1,10000);setInCombatWithZone();}
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);}
    void summonedCreatureDespawn(LocalRealmNpc& s) override {std::erase(summons,s.guid);}
    void moveInLineOfSight(uint64_t who) override {
        if(me().dead||engaged())return;
        if(auto* p=playerUnit(who);p&&std::hypot(p->x-me().x,p->y-me().y)<35.f)attackStart(me(),who);
    }
    void spellHitTarget(uint64_t target,uint32_t spell) override {
        if(spell!=kSeveredEssence&&spell!=kSeveredEssence25)return;
        float x,y,z;if(!unitPosition(target,x,y,z))return;
        if(auto* c=summon(kSeveredEssenceNpc,x,y,z,me().orientation,kLocalSummonTimedOutOfCombat,30000)) {
            attackStart(*c,target);doZoneInCombat(c);
            if(auto* p=playerUnit(target))doActionOf(*c,int32_t(p->classId));
        }
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        if(events.execute()==1) {
            bool casted=false;
            for(int i=0,n=is25ManRaid()?4:2;i<n;++i)if(const uint64_t t=selectTarget(Select::Random,0,37.5f,true)){casted=true;doCast(t,kSeveredEssence,true);}
            events.repeat(casted?25000:5000);
        }
        doMeleeAttackIfReady();
    }
};

/// 4.1458 Unit::GetHealthPct.
static float localInstanceNpcHealthPct(const LocalRealmNpc& m){return m.maxHealth?100.f*float(m.health)/float(m.maxHealth):0.f;}

// npc_zealot_lorkhan (11347) is ported with High Priest Thekal in local_boss_ports_raids_old.inc (4.1457).

// npc_zealot_zath (11348) is ported with High Priest Thekal in local_boss_ports_raids_old.inc (4.1457).

/// 4.1458 the Halls of Reflection wave mobs' shared frame: the wave start (DoAction 1) puts them in combat with the zone
/// at their farthest foe; one death in ten says SAY_WAVE_DEATH; no cast while casting, feared, stunned or confused.
struct LocalHorWaveMob : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void doAction(int32_t action) override {
        if(action!=1)return;
        setInCombatWithZone();
        if(const uint64_t t=selectTarget(Select::MaxDistance,0,0.f,true))attackStart(me(),t);
    }
    void reset() override {events.reset();}
    void justDied(uint64_t) override {if(!urand(0,9))talk(0);}
    bool held() {return casting()||localNpcStunned(me())||(g.npcUnitFlags(me())&kLocalUnitFlagStunned);}
    /// 4.1478 EnterEvadeMode with the instance's waves running (DATA_WAVE_NUMBER): selectable and attackable again.
    void enterEvadeMode() override {
        LocalCreatureAI::enterEvadeMode();
        if(me().instanceId&&g.horWaveNumber(me().instanceId))setUnitFlag(kLocalUnitFlagNotSelectable|kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);
    }
};

// port 38177 npc_shadowy_mercenary Northrend/FrozenHalls/HallsOfReflection/halls_of_reflection.cpp
// npc_shadowy_mercenary: engaged, Shadow Step at 4 s (every 20 s) - a random character within 100 yd in its line of
// sight takes its whole threat (5000 over a wiped list) and the step -, Deadly Poison on its victim at 6 s (every 4 s),
// Envenomed Dagger Throw at a character within 40 yd at 10 s (every 10 s) and Kidney Shot on its victim at 5 s (every
// 10 s).
struct PortShadowyMercenary : LocalHorWaveMob {
    enum : uint32_t { kShadowStep=72326, kDeadlyPoison=72329, kEnvenomedDaggerThrow=72333, kKidneyShot=72335 };
    using LocalHorWaveMob::LocalHorWaveMob;
    void justEngagedWith(uint64_t) override {events.schedule(1,4000);events.schedule(2,6000);events.schedule(3,10000);events.schedule(4,5000);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(held())return;
        switch(events.execute()) {
            case 1:if(const uint64_t t=selectNearbyPlayer(100.f)){resetAllThreat();addThreat(t,5000*1000);attackStart(me(),t);doCast(t,kShadowStep);}
                events.schedule(1,20000);break;
            case 2:doCastVictim(kDeadlyPoison);events.schedule(2,4000);break;
            case 3:if(const uint64_t t=selectNearbyPlayer(40.f))doCast(t,kEnvenomedDaggerThrow);events.schedule(3,10000);break;
            case 4:doCastVictim(kKidneyShot);events.schedule(4,10000);break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// port 38173 npc_spectral_footman Northrend/FrozenHalls/HallsOfReflection/halls_of_reflection.cpp
// npc_spectral_footman: engaged, Spectral Strike (every 5 s, first 5 s) and Shield Bash (every 6 s, first 6 s) on its
// victim, Tortured Enrage on itself (every 15 s, first 15 s).
struct PortSpectralFootman : LocalHorWaveMob {
    enum : uint32_t { kSpectralStrike=72198, kShieldBash=72194, kTorturedEnrage=72203 };
    using LocalHorWaveMob::LocalHorWaveMob;
    void justEngagedWith(uint64_t) override {events.schedule(1,5000);events.schedule(2,6000);events.schedule(3,15000);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(held())return;
        switch(events.execute()) {
            case 1:doCastVictim(kSpectralStrike);events.schedule(1,5000);break;
            case 2:doCastVictim(kShieldBash);events.schedule(2,6000);break;
            case 3:doCastSelf(kTorturedEnrage);events.schedule(3,15000);break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// port 37068 npc_hor_spiritual_reflection Northrend/FrozenHalls/HallsOfReflection/halls_of_reflection.cpp
// npc_hor_spiritual_reflection (the Frostsworn General's reflections): Baleful Strike on its victim every 4-7 s
// (first 4-7 s), Spirit Burst around it at its death; at its evade it goes home and out of sight.
struct PortHorSpiritualReflection : LocalCreatureAI {
    enum : uint32_t { kBalefulStrike=69933, kSpiritBurst=69900 };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reset();}
    void justEngagedWith(uint64_t) override {events.schedule(1,urand(4000,7000));}
    void justDied(uint64_t) override {doCastAOE(kSpiritBurst);}
    void enterEvadeMode() override {nearTeleportTo(me().homeX,me().homeY,me().homeZ,me().orientation);reset();setVisible(false);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        if(events.execute()==1){doCastVictim(kBalefulStrike);events.schedule(1,urand(4000,7000));}
        doMeleeAttackIfReady();
    }
};

// port 36788 npc_pos_deathwhisper_necrolyte Northrend/FrozenHalls/PitOfSaron/pit_of_saron.cpp
// npc_pos_deathwhisper_necrolyteAI: while the instance's progress is NONE the two at the entrance (x 490-504, y
// 192-206 / 240-254) channel (30540), cannot die (stopping at 1 health until the leader's intro frees them, DoAction 1337)
// and are the instance's DATA_NECROLYTE_1/2_GUID (4.1465); engaged, Shadow Bolt on its victim at once (every 4 s) and
// Conversion Beam at a random character within 30 yd at 5-9 s (20-25 s), while not casting, and the first leader's intro
// starts (SetData DATA_START_INTRO); no attack on sight. Its turn to face west at the intro's walk end is not kept.
struct PortPosDeathwhisperNecrolyte : LocalCreatureAI {
    enum : uint32_t { kNecrolyteChanneling=30540, kShadowBolt=69577, kConversionBeam=69578, kActionFree=1337 };
    using LocalCreatureAI::LocalCreatureAI;
    void initializeAI() override {
        sightAggro=false;
        const float x=me().x,y=me().y;
        if(me().instanceId&&g.pitOfSaronProgress(me().instanceId)==0&&x>490.f&&x<504.f&&((y>192.f&&y<206.f)||(y>240.f&&y<254.f))) {
            invincible=true;
            doCastSelf(kNecrolyteChanneling);
            g.pitOfSaronSetNecrolyte(me().instanceId,y<206.f?0:1,guid);
        }
        reset();
    }
    void reset() override {events.reset();}
    void doAction(int32_t a) override {if(a==int32_t(kActionFree))invincible=false;}
    void justEngagedWith(uint64_t) override {
        removeAurasDueToSpell(kNecrolyteChanneling);interruptNonMeleeSpells();
        events.reset();events.schedule(1,0);events.schedule(2,urand(5000,9000));
        if(me().instanceId)g.pitOfSaronStartIntro(me().instanceId);
    }
    void moveInLineOfSight(uint64_t) override {}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case 1:doCastVictim(kShadowBolt);events.repeat(4000);break;
            case 2:if(const uint64_t t=selectTarget(Select::Random,0,30.f,true))doCast(t,kConversionBeam);events.repeat(urand(20000,25000));break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// npc_spinestalker (4.1458 here) moved to local_boss_ports_icc3.inc with its fly-in and the instance's frostwyrm count.

// port 17948 npc_hyjal_tyrande Kalimdor/CavernsOfTime/BattleForMountHyjal/hyjal.cpp
// hyjalTyrandeAI: at the pull SAY_ATTACKED (group 0), Starfall on her victim at 60-70 s (again at that interval)
// and Trueshot Aura on herself every 4 s; at her death SAY_DEATH (group 6) and the instance's DATA_RESET_NIGHT_ELF (24).
// Her gossip's Tears of the Goddess summon is not ported; neither text group is installed for her, so both lines stay silent.
struct PortHyjalTyrande : LocalCreatureAI {
    enum : uint32_t { kStarfall=20687, kTrueshotAura=31519, kDataResetNightElf=24 };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {scheduler.cancelAll();}
    void justEngagedWith(uint64_t) override {
        talk(0);
        const uint32_t starfall=urand(60000,70000);
        scheduler.schedule(starfall,[this,starfall](LocalTaskContext& c){doCastVictim(kStarfall);c.repeat(starfall);})
            .schedule(4000,[this](LocalTaskContext& c){doCastSelf(kTrueshotAura);c.repeat(4000);});
    }
    void justDied(uint64_t) override {talk(6);setInstanceData(kDataResetNightElf,0);}
    void updateAI(uint32_t diff) override {if(!updateVictim())return;doMeleeAttackIfReady();scheduler.update(diff);}
};

// port 16082 npc_naxxramas_trigger Northrend/Naxxramas/instance_naxxramas.cpp
// npc_naxxramas_trigger (NullCreatureAI): every 5 s (first 5 s after its reset) three Living Poisons (16027) at
// Patchwerk's slime channel, each walking to its end point and gone after 15.2 / 14.8 / 14.8 s (TEMPSUMMON_TIMED_DESPAWN).
struct PortNaxxramasTrigger : LocalCreatureAI {
    enum : uint32_t { kLivingPoison=16027 };
    struct Lane { float sx,sy,sz,so,ex,ey,ez; uint32_t despawnMs; };
    static constexpr Lane kLanes[] = {
        {3128.59f,-3118.81f,293.346f,4.76754f,3130.322f,-3156.51f,293.324f,15200},
        {3154.25f,-3125.7f,293.43f,4.47694f,3144.779f,-3158.416f,293.324f,14800},
        {3175.42f,-3134.86f,293.34f,4.284f,3158.778f,-3164.201f,293.312f,14800}};
    using LocalCreatureAI::LocalCreatureAI;
    void initializeAI() override {sightAggro=false;reset();}
    void reset() override {events.reset();events.schedule(1,5000);}
    void moveInLineOfSight(uint64_t) override {}
    void updateAI(uint32_t diff) override {
        events.update(diff);
        if(events.execute()!=1)return;
        for(const auto& l:kLanes)if(auto* cr=summon(kLivingPoison,l.sx,l.sy,l.sz,l.so,kLocalSummonTimed,l.despawnMs)) {
            cr->npcWalking=true;g.npcMovePoint(*cr,0,l.ex,l.ey,l.ez);
        }
        events.repeat(5000);
    }
};

// port 39190 npc_lk_wicked_spirit Northrend/IcecrownCitadel/boss_the_lich_king.cpp
// npc_lk_wicked_spiritAI: passive at its reset, death and respawn (the Lich King's Frostmourne room turns it
// aggressive); no corpse delay. Its CanAIAttack area limit is not kept.
struct PortLkWickedSpirit : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(0);}
    void justDied(uint64_t) override {setReactState(0);me().npcDespawnPending=true;me().npcDespawnDelayMs=1;}
};

// port 17260 npc_nightbane_helper_target EasternKingdoms/Karazhan/boss_nightbane.cpp
// npc_nightbane_helper_target (NullCreatureAI, hovering): it neither attacks nor moves.
struct PortNightbaneHelperTarget : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void initializeAI() override {sightAggro=false;setReactState(0);setCombatMovement(false);reset();}
    void moveInLineOfSight(uint64_t) override {}
    void updateAI(uint32_t) override {}
};

// port 17578 npc_training_dummy World/npcs_special.cpp
// npc_training_dummy (NullCreatureAI): it takes no damage and never strikes back; combat ends 5 s after the last
// hit. (The reference times each attacker apart and keeps a DoT's tick from refreshing it; here any hit refreshes the
// one timer and the dummy evades when it runs out.)
struct PortTrainingDummy : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    uint32_t idleMs=0;
    void initializeAI() override {sightAggro=false;setCombatMovement(false);reset();}
    void reset() override {idleMs=0;}
    void moveInLineOfSight(uint64_t) override {}
    void justEngagedWith(uint64_t) override {idleMs=5000;}
    void damageTaken(uint64_t,uint32_t& damage) override {damage=0;idleMs=5000;}
    void updateAI(uint32_t diff) override {
        if(!engaged()||!idleMs)return;
        if(idleMs>diff){idleMs-=diff;return;}
        idleMs=0;enterEvadeModeOf(me());
    }
};

// port 33571 npc_storm_beacon_spawn Northrend/Ulduar/Ulduar/boss_flame_leviathan.cpp
// npc_storm_beacon_spawn (NullCreatureAI): every 4 s, while a foe is within 80 yd, a Defender (33572) 4 yd above it
// attacks the nearest one (TEMPSUMMON_TIMED_OR_DEAD_DESPAWN, 900 s) - 40 at most.
struct PortStormBeaconSpawn : LocalCreatureAI {
    enum : uint32_t { kDefenderGenerated=33572 };
    using LocalCreatureAI::LocalCreatureAI;
    uint8_t amount=0;uint32_t checkMs=0;
    void initializeAI() override {sightAggro=false;reset();}
    void moveInLineOfSight(uint64_t) override {}
    void updateAI(uint32_t diff) override {
        if(amount>=40)return;
        checkMs+=diff;if(checkMs<4000)return;
        checkMs=0;
        LocalRealmPlayer* nearest=nullptr;float best=80.f*80.f;
        for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&g.npcCanAttack(*p,me())) {
            const float d=distance2(me().x,me().y,me().z,p->x,p->y,p->z);if(d<=best){best=d;nearest=p;}
        }
        if(!nearest)return;
        ++amount;
        if(auto* cr=summon(kDefenderGenerated,me().x,me().y,me().z+4.f,me().orientation,kLocalSummonTimedOrDead,900000))attackStart(*cr,nearest->guid);
    }
};

// port 16027 npc_living_poison Northrend/Naxxramas/instance_naxxramas.cpp
// npc_living_poison (NullCreatureAI; the Naxxramas trigger's walking slimes): a character within 1.5 yd sets off its
// Explode (28433, triggered) on itself.
struct PortLivingPoison : LocalCreatureAI {
    enum : uint32_t { kExplode=28433 };
    using LocalCreatureAI::LocalCreatureAI;
    void initializeAI() override {sightAggro=false;reset();}
    void moveInLineOfSight(uint64_t) override {}
    void updateAI(uint32_t) override {
        if(casting())return;
        for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&g.npcCanAttack(*p,me())&&
            distance2(me().x,me().y,me().z,p->x,p->y,p->z)<=1.5f*1.5f){doCastSelf(kExplode,true);return;}
    }
};

// port 27657 npc_oculus_drakegiver Northrend/Nexus/Oculus/oculus.cpp
// port 27658 npc_oculus_drakegiver Northrend/Nexus/Oculus/oculus.cpp
// port 27659 npc_oculus_drakegiver Northrend/Nexus/Oculus/oculus.cpp
// npc_oculus_drakegiver (Verdisa, Belgaristrasz, Eternos): once Drakos is DONE (the instance's DATA_DRAKOS 0) each
// walks to its spot 3 s later and becomes a gossip and quest giver there (Belgaristrasz says SAY_BELGARISTRASZ); a giver
// meeting the instance already past Drakos stands there at once. Its gossip (only after Drakos) hands out its drake's
// essence - Emerald 37815 (Verdisa), Ruby 37860 (Belgaristrasz), Amber 37859 (Eternos) - taking an essence of another
// colour back, with the menus' explanation pages.
struct PortOculusDrakegiver : LocalCreatureAI {
    enum : uint32_t { kVerdisa=27657, kBelgaristrasz=27658, kEternos=27659, kDataDrakos=0,
                      kEmerald=37815, kAmber=37859, kRuby=37860, kPointMoveDrakes=0,
                      kTextDrakes=13267, kTextBelgaristrasz1=12916, kTextBelgaristrasz2=13254, kTextVerdisa1=12915,
                      kTextVerdisa2=13466, kTextVerdisa3=13258, kTextEternos1=12917, kTextEternos2=13466, kTextEternos3=13256,
                      kMenuVerdisa=9573, kMenuBelgaristrasz=9708, kMenuBelgaristraszDrakes=9575, kMenuEternos=9574 };
    using LocalCreatureAI::LocalCreatureAI;
    bool resetPosition=false,moved=false,walking=false;uint32_t timer=0;
    bool drakosDone() const {return instanceData(kDataDrakos)==kLocalBossDone;}
    void spot(float& x,float& y,float& z,float& o) const {
        switch(entry) {
            case kVerdisa:x=949.056f;y=1032.97f;z=359.967f;o=1.035795f;break;
            case kBelgaristrasz:x=941.355f;y=1044.26f;z=359.967f;o=0.222459f;break;
            default:x=943.202f;y=1059.35f;z=359.967f;o=5.757278f;break;
        }
    }
    void giverFlags(){g.npcSetFlags(me(),g.npcEffectiveFlags(me())|0x1u|0x2u);} // UNIT_NPC_FLAG_GOSSIP | UNIT_NPC_FLAG_QUESTGIVER
    void initializeAI() override {
        sightAggro=false;
        if(drakosDone()){resetPosition=true;moved=true;}
        timer=0;reset();
    }
    void updateAI(uint32_t diff) override {
        if(!drakosDone())return;
        if(!moved) {
            timer+=diff;
            if(timer>3000) {
                moved=true;walking=true;me().npcWalking=true;
                float x,y,z,o;spot(x,y,z,o);movePoint(kPointMoveDrakes,x,y,z);
            }
        }
        if(resetPosition) {
            giverFlags();
            float x,y,z,o;spot(x,y,z,o);nearTeleportTo(x,y,z,o);setHomeHere();
            resetPosition=false;
        }
    }
    void movementInform(uint32_t,uint32_t id) override {
        if(!walking||id!=kPointMoveDrakes)return;
        walking=false;setHomeHere();
        if(entry==kBelgaristrasz)talk(0);
        giverFlags();
    }
    bool has(LocalRealmPlayer& p,uint32_t item){return g.localPlayerItemCount(p,item,false)>0;}
    bool gossipHello(uint64_t player) override {
        auto* p=playerUnit(player);if(!p)return false;
        if(!drakosDone())return false;
        switch(entry) {
            case kVerdisa:case kEternos: {
                const bool v=entry==kVerdisa;
                const uint32_t own=v?kEmerald:kAmber,first=v?kAmber:kEmerald;
                std::vector<uint16_t> opts{0};
                if(has(*p,first))opts.push_back(2);else if(has(*p,kRuby))opts.push_back(3);else if(!has(*p,own))opts.push_back(1);
                opts.push_back(4);
                page(*p,v?kMenuVerdisa:kMenuEternos,opts,v?kTextVerdisa1:kTextEternos1,true);
                break;
            }
            case kBelgaristrasz:page(*p,kMenuBelgaristrasz,{0},kTextDrakes,true);break;
            default:break;
        }
        return true;
    }
    void page(LocalRealmPlayer& p,uint32_t menu,const std::vector<uint16_t>& opts,uint32_t text,bool quests) {
        switch(opts.size()) {
            case 1:sendGossipPage(p,menu,{opts[0]},text,quests);break;
            case 2:sendGossipPage(p,menu,{opts[0],opts[1]},text,quests);break;
            case 3:sendGossipPage(p,menu,{opts[0],opts[1],opts[2]},text,quests);break;
            default:sendGossipPage(p,menu,{},text,quests);break;
        }
    }
    void store(LocalRealmPlayer& p,uint32_t item){addItem(p,*g.content,item,1);}
    void gossipSelect(uint64_t player,uint32_t menu,uint32_t option) override {
        auto* p=playerUnit(player);if(!p)return;
        if(menu==kMenuVerdisa||menu==kMenuEternos) {
            const bool v=menu==kMenuVerdisa;
            if(option==0){page(*p,menu,{},v?kTextVerdisa2:kTextEternos2,false);return;}
            if(option==4){page(*p,menu,{},v?kTextVerdisa3:kTextEternos3,false);return;}
            if(option==2)removeItem(*p,v?kAmber:kEmerald,1);
            else if(option==3)removeItem(*p,kRuby,1);
            store(*p,v?kEmerald:kAmber);g.gossipClose(*p);
            return;
        }
        if(menu==kMenuBelgaristrasz&&option==0) {
            std::vector<uint16_t> opts;
            if(has(*p,kAmber))opts.push_back(1);else if(has(*p,kEmerald))opts.push_back(2);else if(!has(*p,kRuby))opts.push_back(0);
            opts.push_back(3);
            page(*p,kMenuBelgaristraszDrakes,opts,kTextBelgaristrasz1,false);
            return;
        }
        if(menu==kMenuBelgaristraszDrakes) {
            if(option==3){page(*p,menu,{},kTextBelgaristrasz2,false);return;}
            if(option==1)removeItem(*p,kAmber,1);
            else if(option==2)removeItem(*p,kEmerald,1);
            store(*p,kRuby);g.gossipClose(*p);
        }
    }
};

// port 40429 npc_xerestrasza Northrend/ChamberOfAspects/RubySanctum/boss_baltharus_the_warborn.cpp
// npc_xerestraszaAI: no quest giver at her reset (and gone at a reset after Baltharus is DONE); Baltharus's death
// (ACTION_BALTHARUS_DEATH) starts her speech - at 6 s SAY_XERESTRASZA_EVENT and a walk to the ledge, then groups 1-6 at 22,
// 31, 38, 48, 57 and 67 s, and at 75 s group 7 and her quest giver flag back. Baltharus's port does not send the action:
// she starts it herself when the instance's DATA_BALTHARUS_THE_WARBORN (0) turns DONE while she stands there. Her intro
// line on Baltharus's own intro (ACTION_INTRO_BALTHARUS) is not sent.
struct PortXerestrasza : LocalCreatureAI {
    enum : uint32_t { kDataBaltharus=0, kActionBaltharusDeath=1 };
    using LocalCreatureAI::LocalCreatureAI;
    bool isIntro=true;
    void initializeAI() override {sightAggro=false;reset();}
    void reset() override {
        events.reset();
        g.npcSetFlags(me(),g.npcEffectiveFlags(me())&~0x2u); // RemoveNpcFlag(UNIT_NPC_FLAG_QUESTGIVER)
        if(bossState(kDataBaltharus)==kLocalBossDone)despawnOrUnsummon(me());
    }
    void doAction(int32_t action) override {
        if(action!=int32_t(kActionBaltharusDeath)||!isIntro)return;
        isIntro=false;
        const uint32_t at[8]={6000,22000,31000,38000,48000,57000,67000,75000};
        for(uint32_t i=0;i<8;++i)events.schedule(i+1,at[i]);
    }
    void moveInLineOfSight(uint64_t) override {}
    void updateAI(uint32_t diff) override {
        if(isIntro){if(!me().npcDespawnPending&&bossState(kDataBaltharus)==kLocalBossDone)doAction(kActionBaltharusDeath);return;}
        events.update(diff);
        switch(const uint32_t e=events.execute()) {
            case 0:break;
            case 1:talk(0);me().npcWalking=true;movePoint(0,3151.236f,379.8733f,86.31996f);break;
            case 8:g.npcSetFlags(me(),g.npcEffectiveFlags(me())|0x2u);talk(7);break;
            default:talk(uint8_t(e-1));break;
        }
    }
};

/// 4.1463 npc_argent_captainAI (the Argent Crusade captains at Crok Scourgebane's gauntlet): the gauntlet start
/// (ACTION_START_GAUNTLET) has it follow Crok (37129) at the angle and distance it stands from him; its evade goes back
/// to that follow (home without Crok); SAY_CAPTAIN_KILL when it kills a character; at its death SAY_CAPTAIN_SECOND_DEATH,
/// or SAY_CAPTAIN_DEATH when undead. 4.1900 IsUndead: the captain revived by Sister Svalna's Revive Champion under its undead
/// entry (37491 / 37493 / 37494 / 37495, npcReviveAs: the creature's original id differs from its entry) - at its revival
/// SAY_CAPTAIN_RESURRECTED, the attack on the nearest character within 150 yd and zone combat (SetInCombatWithZone; its
/// engage too), its spells' undead versions. ACTION_RESET_EVENT (the gauntlet's respawner): it evades. Not kept: the
/// CanAIAttack Frostwing Halls split, Undeath 70089 (a visual), the day-long corpse.
struct LocalArgentCaptain : LocalCreatureAI {
    enum : uint32_t { kCrok=37129, kActionStartGauntlet=2, kActionResetEvent=5 };
    using LocalCreatureAI::LocalCreatureAI;
    float followAngle=float(M_PI)/2.f,followDist=2.f;bool following=false; // PET_FOLLOW_ANGLE, PET_FOLLOW_DIST
    bool revivedSeen=false;
    LocalRealmNpc* crok(){return findNearestCreature(kCrok,500.f);}
    bool undead() const {return entry==37491u||entry==37493u||entry==37494u||entry==37495u;}
    void initializeAI() override {
        reset();
        if(!undead()||revivedSeen||me().dead)return;
        revivedSeen=true; // SpellHit(SPELL_REVIVE_CHAMPION): the revived captain
        talk(1);
        uint64_t best=0;float bestD=150.f*150.f;
        for(auto* p:players())if(p&&!p->dead&&p->mapId==me().mapId&&p->instanceId==me().instanceId) {
            const float d=distance2(p->x,p->y,p->z,me().x,me().y,me().z);if(d<=bestD){bestD=d;best=p->guid;}
        }
        if(best)attackStart(me(),best);
        setInCombatWithZone();
    }
    void justEngagedWith(uint64_t) override {if(undead())doZoneInCombat();}
    void justDied(uint64_t) override {talk(undead()?0:3);}
    void killedUnit(uint64_t victim_) override {if(playerUnit(victim_))talk(2);}
    void doAction(int32_t action) override {
        if(action==int32_t(kActionResetEvent)){following=false;if(!me().dead)enterEvadeModeOf(me());return;}
        if(action!=int32_t(kActionStartGauntlet))return;
        if(auto* c=crok()) {
            followAngle=std::atan2(c->y-me().y,c->x-me().x)+me().orientation;
            followDist=std::hypot(c->x-me().x,c->y-me().y);
            following=true;moveFollow(c->guid,followDist,followAngle);
        }
    }
    void enterEvadeMode() override {if(following)if(auto* c=crok())moveFollow(c->guid,followDist,followAngle);reset();}
};

// port 37122 npc_captain_arnath Northrend/IcecrownCitadel/icecrown_citadel.cpp
// port 37491 npc_captain_arnath Northrend/IcecrownCitadel/icecrown_citadel.cpp
// npc_captain_arnathAI: Flash Heal (71595) at the most injured creature within 60 yd at 4-7 s (6-9 s), Power Word:
// Shield (71548) at a random friend within 40 yd without it at 8-14 s (15-20 s), Smite (71546) at its victim at 3-6 s
// (4-7 s), one per update while not casting. 4.1900 undead (37491): the undead versions 71782 / 71780 / 71778, and in 25
// player Dominate Mind 14515 at 22-27 s (28-37 s) on a random character without it, carried as the hold stand-in for its 15 s.
struct PortCaptainArnath : LocalArgentCaptain {
    enum : uint32_t { kFlashHeal=71595, kPowerWordShield=71548, kSmite=71546, kFlashHealUndead=71782, kPowerWordShieldUndead=71780,
                      kSmiteUndead=71778, kDominateMind=14515 };
    using LocalArgentCaptain::LocalArgentCaptain;
    uint32_t spellOf(uint32_t normal,uint32_t dead) const {return undead()?dead:normal;}
    void reset() override {
        events.reset();events.schedule(1,urand(4000,7000));events.schedule(2,urand(8000,14000));events.schedule(3,urand(3000,6000));
        if(is25ManRaid()&&undead())events.schedule(4,urand(22000,27000)); // Is25ManRaid() && IsUndead
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case 1:if(auto* t=doSelectLowestHpFriendly(60.f,0))doCast(t->guid,spellOf(kFlashHeal,kFlashHealUndead));events.schedule(1,urand(6000,9000));break;
            case 2:{const uint32_t shield=spellOf(kPowerWordShield,kPowerWordShieldUndead);const auto list=doFindFriendlyMissingBuff(40.f,shield);
                if(!list.empty())doCast(list[urand(0,uint32_t(list.size()-1))]->guid,shield);
                events.schedule(2,urand(15000,20000));break;}
            case 3:doCastVictim(spellOf(kSmite,kSmiteUndead));events.schedule(3,urand(4000,7000));break;
            case 4: { // SelectTarget(Random, 0, 0, true, false, -SPELL_DOMINATE_MIND)
                std::vector<LocalRealmPlayer*> c;
                for(auto* p:players())if(p&&!p->dead&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&!playerHeld(p->guid,kDominateMind)&&
                   std::any_of(me().threat.begin(),me().threat.end(),[&](const auto& t){return t.guid==p->guid;}))c.push_back(p);
                if(!c.empty())holdPlayer(*c[urand(0,uint32_t(c.size()-1))],kDominateMind,15000);
                events.schedule(4,urand(28000,37000));break;}
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// port 37123 npc_captain_brandon Northrend/IcecrownCitadel/icecrown_citadel.cpp
// port 37493 npc_captain_brandon Northrend/IcecrownCitadel/icecrown_citadel.cpp
// npc_captain_brandonAI: Crusader Strike on its victim at 6-10 s (6-12 s), Divine Shield on itself below 20 %
// (checked every 0.5 s), Judgement of Command on its victim at 8-13 s (8-13 s), while not casting. 4.1900 undead (37493):
// Hammer of Betrayal 71784 at 25-30 s (45-60 s) on a random character (its 6 s stun carried as the hold stand-in).
struct PortCaptainBrandon : LocalArgentCaptain {
    enum : uint32_t { kCrusaderStrike=71549, kDivineShield=71550, kJudgementOfCommand=71551, kHammerOfBetrayal=71784 };
    using LocalArgentCaptain::LocalArgentCaptain;
    void reset() override {
        events.reset();events.schedule(1,urand(6000,10000));events.schedule(2,500);events.schedule(3,urand(8000,13000));
        if(undead())events.schedule(4,urand(25000,30000));
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t e=events.execute()) {
            switch(e) {
                case 1:doCastVictim(kCrusaderStrike);events.schedule(1,urand(6000,12000));break;
                case 2:if(healthBelowPct(20))doCastSelf(kDivineShield);events.schedule(2,500);break;
                case 3:doCastVictim(kJudgementOfCommand);events.schedule(3,urand(8000,13000));break;
                case 4: // SelectTarget(Random, 0, 0, true, false): the stun (MOD_STUN 6 s)
                    if(auto* t=playerUnit(selectTarget(Select::Random,0,0.f,true,false)))holdPlayer(*t,kHammerOfBetrayal,6000);
                    events.schedule(4,urand(45000,60000));break;
                default:break;
            }
        }
        doMeleeAttackIfReady();
    }
};

// port 37124 npc_captain_grondel Northrend/IcecrownCitadel/icecrown_citadel.cpp
// port 37494 npc_captain_grondel Northrend/IcecrownCitadel/icecrown_citadel.cpp
// npc_captain_grondelAI: Charge at its victim every 0.5 s, Mortal Strike at 8-14 s (10-15 s) and Sunder Armor at
// 3-12 s (5-17 s) on its victim, while not casting. 4.1900 undead (37494): Conflagration 71785 at 12-17 s (10-15 s) on a
// random character, carried as its 300 fire every second for 10 s (the confuse and its spread are not).
struct PortCaptainGrondel : LocalArgentCaptain {
    enum : uint32_t { kCharge=71553, kMortalStrike=71552, kSunderArmor=71554, kConflagration=71785 };
    using LocalArgentCaptain::LocalArgentCaptain;
    struct Burn { uint64_t player; uint32_t leftMs, tickMs; };
    std::vector<Burn> burns;
    void reset() override {
        events.reset();events.schedule(1,500);events.schedule(2,urand(8000,14000));events.schedule(3,urand(3000,12000));
        if(undead())events.schedule(4,urand(12000,17000));
    }
    void burnTick(uint32_t diff) {
        for(auto& b:burns) {
            b.leftMs=b.leftMs>diff?b.leftMs-diff:0;
            if(b.tickMs>diff){b.tickMs-=diff;continue;}
            b.tickMs+=1000-diff;
            if(auto* p=playerUnit(b.player);p&&!p->dead)g.npcAuraDamage(me(),*p,kConflagration,4,300,players(),false);
        }
        std::erase_if(burns,[](const Burn& b){return !b.leftMs;});
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t e=events.execute()) {
            switch(e) {
                case 1:doCastVictim(kCharge);events.schedule(1,500);break;
                case 2:doCastVictim(kMortalStrike);events.schedule(2,urand(10000,15000));break;
                case 3:doCastVictim(kSunderArmor);events.schedule(3,urand(5000,17000));break;
                case 4: // SelectTarget(Random, 0, 0, true)
                    if(auto* t=playerUnit(selectTarget(Select::Random,0,0.f,true)))burns.push_back({t->guid,10000,1000});
                    events.schedule(4,urand(10000,15000));break;
                default:break;
            }
        }
        doMeleeAttackIfReady();
    }
};

// port 37125 npc_captain_rupert Northrend/IcecrownCitadel/icecrown_citadel.cpp
// port 37495 npc_captain_rupert Northrend/IcecrownCitadel/icecrown_citadel.cpp
// npc_captain_rupertAI: Fel Iron Bomb (71592; undead 71787) at a random target at 15-20 s (15-20 s), Machine Gun (71594
// / 71788) at a random character-or-creature at 25-30 s (25-30 s), Rocket Launch (71590 / 71786) at 10-15 s (10-15 s), as
// many per update as are due while not casting. The bomb and the rocket are carried as their fire damage (Spell.dbc base
// points and dice, no stun); Machine Gun's periodic trigger (SPELL_AURA_PERIODIC_TRIGGER_SPELL_WITH_VALUE) is not carried.
struct PortCaptainRupert : LocalArgentCaptain {
    using LocalArgentCaptain::LocalArgentCaptain;
    void reset() override {events.reset();events.schedule(1,urand(15000,20000));events.schedule(2,urand(25000,30000));events.schedule(3,urand(10000,15000));}
    void hit(uint64_t target,uint32_t spell,uint32_t school,uint32_t lo,uint32_t hi) {
        if(auto* p=playerUnit(target);p&&!p->dead)g.npcAuraDamage(me(),*p,spell,school,urand(lo,hi),players(),false);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        const bool u=undead();
        while(const uint32_t e=events.execute()) {
            switch(e) {
                case 1:hit(selectTarget(Select::Random,0),u?71787u:71592u,4,u?3300:330,u?7700:770);events.schedule(1,urand(15000,20000));break;
                case 2:events.schedule(2,urand(25000,30000));break; // Machine Gun: not carried (see above)
                case 3:hit(selectTarget(Select::Random,0,0.f,false,false),u?71786u:71590u,4,u?9600:960,u?14400:1440);events.schedule(3,urand(10000,15000));break;
                default:break;
            }
        }
        doMeleeAttackIfReady();
    }
};

// port 15471 npc_general_andorov Kalimdor/RuinsOfAhnQiraj/boss_rajaxx.cpp
// npc_general_andorov (npc_escortAI; the Ruins of Ahn'Qiraj instance brings him after Kurinnaxx): passive, faction 250,
// not attackable nor fighting creatures, four Kaldorei Elites (15473) around him following at 2.5 yd, he walks his path at
// once. At point 10 he cheers and waits with his gossip until a character picks an option of it; at point 14 he says
// SAY_ANDOROV_INTRO, he and his elites turn attackable and aggressive, and he stands at his post (GetData(DATA_ANDOROV)) -
// 5 s later Captain Qeez (15391) attacks him. Engaged, Bash on his victim at 8-11 s (25-38 s), Aura of Command on himself
// at 1-3 s (10-20 s) and Strike at 2-5 s (4-6 s), while not casting; Rajaxx within 50 yd draws his attack; his kill of
// Rajaxx says SAY_ANDOROV_ATTACK, his death by Rajaxx has Rajaxx say SAY_KILLS_ANDOROV, and his elites go with him. The
// cheer emote and the facings at his stops are not played.
struct PortGeneralAndorov : LocalEscortAI {
    enum : uint32_t { kElite=15473, kRajaxx=15341, kQuuez=15391, kFactionEscort=250, kAuraOfCommand=25516, kBash=25515, kStrike=22591,
                      kDataAndorov=15, evBash=1, evCommandAura, evStrike };
    enum : uint8_t { kSayIntro=0, kSayAttack=1, kRajaxxSayKillsAndorov=11 };
    using LocalEscortAI::LocalEscortAI;
    std::vector<uint64_t> elites;bool endWaypoint=false;uint32_t initialAttackMs=0;
    void initializeAI() override {
        setReactState(0);
        despawnAtEnd=false;despawnAtFar=false;
        const auto& players_=players();
        for(int i=0;i<4;++i)if(auto* e=summon(kElite,me().x,me().y,me().z,me().orientation,kLocalSummonManual,0)) {
            g.npcSetUnitFlags(*e,kLocalUnitFlagImmuneToNpc|kLocalUnitFlagNonAttackable,true);e->npcReactState=0;
            g.smartSetFollow(*e,guid,2.5f,float(i)*float(M_PI)/2.f,0,0,0,false);
            (void)players_;
        }
        setFaction(kFactionEscort);
        endWaypoint=false;initialAttackMs=5000;
        start(false,0,0);
        setUnitFlag(kLocalUnitFlagImmuneToNpc|kLocalUnitFlagNonAttackable,true);
    }
    void justSummoned(LocalRealmNpc& s) override {if(s.entry==kElite)elites.push_back(s.guid);}
    void summonedCreatureDespawn(LocalRealmNpc& s) override {std::erase(elites,s.guid);}
    void justEngagedWith(uint64_t) override {events.schedule(evBash,urand(8000,11000));events.schedule(evCommandAura,urand(1000,3000));events.schedule(evStrike,urand(2000,5000));}
    void waypointReached(uint32_t point) override {
        if(point==10){setEscortPaused(true);g.npcSetFlags(me(),g.npcEffectiveFlags(me())|0x1u);}
        else if(point==14) {
            setEscortPaused(true);
            if(endWaypoint)return;
            endWaypoint=true;talk(kSayIntro);
            setUnitFlag(kLocalUnitFlagImmuneToNpc|kLocalUnitFlagNonAttackable,false);setReactState(2);
            for(const auto e:elites)if(auto* m=creatureUnit(e)){g.npcSetUnitFlags(*m,kLocalUnitFlagImmuneToNpc|kLocalUnitFlagNonAttackable,false);m->npcReactState=2;}
        }
    }
    void gossipSelect(uint64_t player,uint32_t,uint32_t option) override {
        if(!option)return;
        if(auto* p=playerUnit(player))g.gossipClose(*p);
        g.npcSetFlags(me(),g.npcEffectiveFlags(me())&~0x1u);
        setEscortPaused(false);
    }
    void justDied(uint64_t killer) override {
        for(const auto e:std::vector<uint64_t>(elites))if(auto* m=creatureUnit(e))despawnOrUnsummon(*m);
        elites.clear();
        if(auto* k=creatureUnit(killer);k&&k->entry==kRajaxx)talkBy(*k,kRajaxxSayKillsAndorov);
    }
    void killedUnit(uint64_t victim_) override {if(auto* v=creatureUnit(victim_);v&&v->entry==kRajaxx)talk(kSayAttack);}
    uint32_t getData(uint32_t type) override {return type==kDataAndorov?uint32_t(endWaypoint):0u;}
    void updateEscortAI(uint32_t diff) override {
        if(endWaypoint&&initialAttackMs) {
            if(initialAttackMs<=diff) {
                initialAttackMs=0;
                if(auto* q=findNearestCreature(kQuuez,500.f))attackStart(*q,guid);
            } else initialAttackMs-=diff;
        }
        // MoveInLineOfSight: Rajaxx in reach is attacked.
        if(!victim())if(auto* r=findNearestCreature(kRajaxx,50.f))attackStart(me(),r->guid);
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t e=events.execute()) {
            switch(e) {
                case evBash:doCastVictim(kBash);events.schedule(evBash,urand(25000,38000));break;
                case evCommandAura:doCastSelf(kAuraOfCommand,true);events.schedule(evCommandAura,urand(10000,20000));break;
                case evStrike:doCastVictim(kStrike);events.schedule(evStrike,urand(4000,6000));break;
                default:break;
            }
        }
        doMeleeAttackIfReady();
    }
};

// port 24175 npc_amanishi_lookout EasternKingdoms/ZulAman/zulaman.cpp
// npc_amanishi_lookout (NullCreatureAI): not immune at its reset; a character within its aggro reach and line of
// sight starts the Akil'zon gauntlet (TYPE_AKILZON_GAUNTLET IN_PROGRESS, while NOT_STARTED). The gauntlet's start has it say
// SAY_INVADERS, turn immune to characters and run its path (2417500), gone at its point 9.
struct PortAmanishiLookout : LocalCreatureAI {
    enum : uint32_t { kPath=2417500, kTypeGauntlet=14, kActionStart=1 };
    using LocalCreatureAI::LocalCreatureAI;
    bool running=false;
    void initializeAI() override {sightAggro=false;setReactState(0);reset();}
    void reset() override {setUnitFlag(kLocalUnitFlagImmuneToPc,false);}
    void moveInLineOfSight(uint64_t who) override {
        auto* p=playerUnit(who);if(!p||p->dead||!me().instanceId)return;
        if(std::sqrt(distance2(me().x,me().y,me().z,p->x,p->y,p->z))>20.f||!withinLOS(who))return; // GetAggroRange
        if(g.zulAmanData(me().instanceId,kTypeGauntlet)==kLocalBossNotStarted)g.smartSetInstanceData(me(),kTypeGauntlet,kLocalBossInProgress);
    }
    void doAction(int32_t action) override {
        if(action!=int32_t(kActionStart))return;
        talk(0);setUnitFlag(kLocalUnitFlagImmuneToPc,true);
        running=true;moveWaypoint(kPath,false);
    }
    void movementInform(uint32_t type,uint32_t id) override {if(running&&type==kLocalMotionWaypoint&&id==9)despawnOrUnsummon(me());}
    void updateAI(uint32_t) override {}
};

// port 24223 npc_eagle_trash_aggro_trigger EasternKingdoms/ZulAman/zulaman.cpp
// npc_eagle_trash_aggro_trigger: a character of level 70 or lower within its aggro reach starts the Akil'zon gauntlet
// (TYPE_AKILZON_GAUNTLET IN_PROGRESS, while NOT_STARTED).
struct PortEagleTrashAggroTrigger : LocalCreatureAI {
    enum : uint32_t { kTypeGauntlet=14 };
    using LocalCreatureAI::LocalCreatureAI;
    void initializeAI() override {sightAggro=false;reset();}
    void moveInLineOfSight(uint64_t who) override {
        auto* p=playerUnit(who);if(!p||p->dead||p->level>70||!me().instanceId)return;
        if(std::sqrt(distance2(me().x,me().y,me().z,p->x,p->y,p->z))>20.f)return; // GetAggroRange
        if(g.zulAmanData(me().instanceId,kTypeGauntlet)==kLocalBossNotStarted)g.smartSetInstanceData(me(),kTypeGauntlet,kLocalBossInProgress);
    }
    void updateAI(uint32_t) override {}
};

// port 24549 npc_amanishi_tempest EasternKingdoms/ZulAman/zulaman.cpp
// npc_amanishi_tempest: engaged, Thunderclap on its victim every 9-11 s; its summons go at its reset, a summon's
// evade makes it evade; its death sets the Akil'zon gauntlet DONE. 4.1478 the gauntlet start (ACTION_START_AKILZON_GAUNTLET 1):
// five Summon Amani Eagle (43487) every 29-53 s and two Summon Amani'shi Warriors (43486) every 40 s (group 1, cancelled when
// it engages). Each summon is the spell's SPELL_EFFECT_SUMMON as Spell carries it: TARGET_DEST_NEARBY_ENTRY - the nearest
// living creature of its CONDITION_SOURCE_TYPE_SPELL_IMPLICIT_TARGET entry (Akil'zon 23574 for the eagle, an Eagle Troll
// Spawn Target 24325 for the warriors) within the spell's range (index 13) -, then TARGET_DEST_DEST_RANDOM within its
// radius (6 / 3 yd: a random distance and angle); SummonProperties 64 is a wild summon, so TEMPSUMMON_TIMED_DESPAWN for the
// spell's 600 s duration (Amani Eagle 24159, Amani'shi Warrior 24225). JustSummoned: tracked, SetNoCallAssistance and
// SetInCombatWithZone. The cast itself is not run through the creature spell runtime (the port performs the summon
// effect); SetNoCallAssistance is not kept (the runtime has no call-for-help on these SmartAI summons to switch off).
struct PortAmanishiTempest : LocalCreatureAI {
    enum : uint32_t { kThunderclap=44033, kTypeGauntlet=14, kActionStart=1, kActionReset=2, kEagle=24159, kWarrior=24225,
                      kAkilzon=23574, kTrollSpawnTarget=24325 };
    static constexpr uint8_t kGroupGauntlet=1;
    using LocalCreatureAI::LocalCreatureAI;
    std::vector<uint64_t> summons;
    void despawnSummons(){const auto list=summons;summons.clear();for(const auto s:list)if(auto* m=creatureUnit(s))despawnOrUnsummon(*m);}
    void reset() override {despawnSummons();scheduler.cancelAll();}
    void justEngagedWith(uint64_t) override {
        scheduler.cancelGroup(kGroupGauntlet);
        scheduler.schedule(9000,11000,[this](LocalTaskContext& c){doCastVictim(kThunderclap);c.repeat();});
    }
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);g.smartSetInCombatWithZone(s,0.f,players());}
    void summonedCreatureDespawn(LocalRealmNpc& s) override {std::erase(summons,s.guid);}
    void justDied(uint64_t) override {g.smartSetInstanceData(me(),kTypeGauntlet,kLocalBossDone);}
    void doAction(int32_t action) override {
        if(action==int32_t(kActionStart))scheduleEvents();
        else if(action==int32_t(kActionReset))reset();
    }
    /// The summon effect of 43487 / 43486 (see above): around the nearest living creature of the target entry.
    void summonAround(uint32_t targetEntry,uint32_t summonEntry,float radius) {
        auto* dest=findNearestCreature(targetEntry,50000.f);if(!dest)return;
        const float dist=float(urand(0,1000))/1000.f*radius,angle=float(urand(0,1000))/1000.f*2.f*float(M_PI);
        summon(summonEntry,dest->x+dist*std::cos(angle),dest->y+dist*std::sin(angle),dest->z,me().orientation,kLocalSummonTimed,600000);
    }
    void scheduleEvents() {
        scheduler.scheduleGroup(29000,53000,kGroupGauntlet,[this](LocalTaskContext& c){
            for(int i=0;i<5;++i)summonAround(kAkilzon,kEagle,6.f);
            c.repeat();
        }).scheduleGroup(40000,kGroupGauntlet,[this](LocalTaskContext& c){
            for(int i=0;i<2;++i)summonAround(kTrollSpawnTarget,kWarrior,3.f);
            c.repeat();
        });
    }
    void enterEvadeMode() override {reset();}
    void updateAI(uint32_t diff) override {
        // SummonedCreatureEvade: a summon that was fighting and now is not.
        for(const auto s:summons)if(auto* m=creatureUnit(s);m&&m->smartEvadeRequested){enterEvadeModeOf(me());break;}
        scheduler.update(diff);
        if(!updateVictim())return;
        doMeleeAttackIfReady();
    }
};

// port 23999 npc_zulaman_hostage EasternKingdoms/ZulAman/zulaman.cpp
// port 23790 npc_zulaman_hostage EasternKingdoms/ZulAman/zulaman.cpp
// port 24024 npc_zulaman_hostage EasternKingdoms/ZulAman/zulaman.cpp
// port 24001 npc_zulaman_hostage EasternKingdoms/ZulAman/zulaman.cpp
// npc_zulaman_hostage (Harkor, Tanzar, Kraz, Ashli - brought by the timed run): no fight; its gossip ("I am glad to
// help you.") - once, while it still has its gossip flag - takes the flag away, counts a looted chest for the instance
// (DATA_CHEST_LOOTED) and puts its chest (Harkor's Satchel 187021, Tanzar's Trunk 186648, Kraz's Package 186667, Ashli's
// Bag 186672) 2 yd west of it, unlocked. Its corpse loot for the gossip's character is not kept.
struct PortZulAmanHostage : LocalCreatureAI {
    enum : uint32_t { kDataChestLooted=17 };
    static constexpr uint32_t kHostages[4]={23999,23790,24024,24001}, kChests[4]={187021,186648,186667,186672};
    using LocalCreatureAI::LocalCreatureAI;
    void initializeAI() override {sightAggro=false;reset();}
    void justEngagedWith(uint64_t) override {}
    bool gossipHello(uint64_t player) override {
        auto* p=playerUnit(player);if(!p)return false;
        p->gossip.npcGuid=guid;p->gossip.menuId=g.npcGossipMenuId(me());p->gossip.options.clear();p->gossip.offeredQuestId=0;p->gossip.questMenu=false;
        LocalGossipShownOption shown;shown.id=1;shown.icon=0;shown.type=1;shown.text="I am glad to help you.";
        p->gossip.options.push_back(std::move(shown));
        p->gossip.textId=g.gossipTextId(*p,me(),p->gossip.menuId);g.gossipTouch(*p);
        return true;
    }
    void gossipSelect(uint64_t player,uint32_t,uint32_t option) override {
        auto* p=playerUnit(player);if(!p)return;
        if(option==1)g.gossipClose(*p);
        if(!(g.npcEffectiveFlags(me())&0x1u))return;
        g.npcSetFlags(me(),g.npcEffectiveFlags(me())&~0x1u);
        g.smartSetInstanceData(me(),kDataChestLooted,0);
        for(int i=0;i<4;++i)if(kHostages[i]==entry){summonGameObject(kChests[i],me().x-2.f,me().y,me().z,0.f,0);break;}
    }
    void updateAI(uint32_t) override {}
};

// port 36990 npc_pos_leader Northrend/FrozenHalls/PitOfSaron/pit_of_saron.cpp
// port 36993 npc_pos_leader Northrend/FrozenHalls/PitOfSaron/pit_of_saron.cpp
// npc_pos_leaderAI (Lady Sylvanas Windrunner / Lady Jaina Proudmoore at the Pit's entrance; NullCreatureAI, no attack):
// out of sight at its reset while the instance's progress is NONE (a later progress puts it at its intro spot or, after
// Krick, at the Krick scene's end). The intro (SetData DATA_START_INTRO, once): it shows and walks in while its team's
// eighteen champions and guards come through the portal one each 150 ms to their spots; 23.5 s later the necrolytes walk
// out of their channel to the ledge, the champions east of x 440 charging them; it speaks (Jaina 2 / Sylvanas 3); 6 s later
// the necrolytes are freed
// (DoAction 1337) and the champions east of x 450 are seized (69413); 7.4 s later they fall dead, it speaks (6 / 7), and
// 3 s later each comes back where it fell as a Corrupted Champion (36796, passive, facing west), 3 s later fighting the zone
// around it; 2 s later Jaina says 9; 2 s later the speaker leaves for the Krick scene; 3 s later it speaks (10 / 11), the
// living champions but the guards die, all of them going 10 s later, and the progress is FINISHED_INTRO; 5 s later its last
// line (12 / 13). 4.1899 the Tyrannus speaker (PortTyrannusEvents) says SAY_TYRANNUS_INTRO_1 / _2 / _3 (its groups 4 / 5 / 6) at
// the intro's events 2 / 3 / 6. Krick's outro (DoAction 2 from Krick's port, boss_krick events 20 / 1 / 2 / 4 / 11): back at
// SBSLeaderStartPos and reset; 3 s later it walks to 7 yd from Krick; its lines at 10 s (Jaina / Sylvanas 0), 33.5 s (1) and
// 68 s (Jaina 45 / Sylvanas 2), then it walks to the scene's end point (the waypoint paths PATH_BEGIN_VALUE + 10 / + 11 are
// straight walks to their last point). Not reproduced: the seized champions' lift into the air and fall, Tyrannus' 69753 and the leaders' and
// guards' spells of the scene (refused by the generator), the run speed and emote states; the Corrupted Champions are new
// creatures in place of the champions' respawn as that entry.
struct PortPosLeader : LocalCreatureAI {
    enum : uint32_t { kJaina=36993, kTyrannusEvent=36794, kCorruptedChampion=36796, kStrangulate=69413, kDataStartIntro=20,
                      kDataProgress=4, kProgressNone=0, kProgressFinishedIntro=1, kProgressFinishedKrick=2, kActionFree=1337,
                      kLoralen=37779, kKalira=37583, kElandra=37774, kKoreln=37582 };
    struct Champion { uint32_t entry[2]; float x,y,z; };
    static constexpr Champion kIntro[18]={
        {{37496,37584},452.884f,209.141f,528.84f},{{37496,37584},450.541f,212.28f,528.84f},{{37496,37584},449.835f,206.68f,528.84f},
        {{37497,37587},446.542f,209.986f,528.84f},{{37497,37587},447.29f,213.916f,528.84f},{{37497,37587},445.794f,206.057f,528.84f},
        {{37496,37584},446.74f,228.577f,528.84f},{{37496,37584},449.19f,226.21f,528.84f},{{37496,37584},447.352f,222.754f,528.84f},
        {{37496,37584},443.346f,192.343f,528.84f},{{37496,37584},446.293f,195.047f,528.84f},{{37496,37584},444.035f,197.67f,528.84f},
        {{37497,37588},442.69f,223.525f,528.84f},{{37497,37588},442.967f,219.535f,528.84f},{{37497,37588},442.526f,199.361f,528.84f},
        {{37497,37588},442.843f,203.193f,528.84f},{{37779,37583},438.505f,211.54f,528.71f},{{37583,37779},438.946f,215.427f,528.71f}};
    static constexpr float kPortal[3]={424.46f,212.16f,528.8f}, kLeaderIntro[3]={440.788f,213.76f,528.711f}, kLeaderEnd[4]={823.2f,-4.4497f,509.49f,0.86f},
        kNecrolyte1[3]={506.304f,211.78f,528.71f}, kNecrolyte2[3]={506.127f,231.46f,528.71f}, kTyrannusStart[3]={781.127f,265.825f,552.31f};
    using LocalCreatureAI::LocalCreatureAI;
    uint8_t counter=0;std::vector<uint64_t> summons;
    bool jaina() const {return self->entry==kJaina;}
    uint32_t progress(){return me().instanceId?g.pitOfSaronProgress(me().instanceId):0;}
    LocalRealmNpc* tyrannus(){return findNearestCreature(kTyrannusEvent,2000.f);}
    void initializeAI() override {
        sightAggro=false;setReactState(0);
        const uint32_t pr=progress();
        if(pr==kProgressFinishedIntro){nearTeleportTo(kLeaderIntro[0],kLeaderIntro[1],kLeaderIntro[2],me().orientation);setHomeHere();}
        else if(pr>=kProgressFinishedKrick){nearTeleportTo(kLeaderEnd[0],kLeaderEnd[1],kLeaderEnd[2],kLeaderEnd[3]);setHomeHere();}
        reset();
    }
    void reset() override {
        counter=0;events.reset();
        for(const auto s:std::vector<uint64_t>(summons))if(auto* m=creatureUnit(s))despawnOrUnsummon(*m);
        summons.clear();
        setVisible(progress()!=kProgressNone);
    }
    void setData(uint32_t type,uint32_t) override {
        if(type==kDataStartIntro&&progress()==kProgressNone&&counter==0&&me().npcHidden)events.schedule(1,0);
    }
    /// 4.1899 Krick's outro (DoAction 2): SBSLeaderStartPos {772.716, 111.517, 510.81}, the walk, the three lines.
    void doAction(int32_t a) override {
        if(a!=2)return;
        nearTeleportTo(772.716f,111.517f,510.81f,0.f);setHomeHere();reset();setVisible(true);
        scheduler.schedule(3000,[this](LocalTaskContext&){
            if(auto* k=findNearestCreature(36477,200.f)) {
                const float ang=std::atan2(me().y-k->y,me().x-k->x);
                setFacing(ang+float(M_PI));movePoint(0,k->x+std::cos(ang)*7.f,k->y+std::sin(ang)*7.f,k->z);
            }
        });
        scheduler.schedule(10000,[this](LocalTaskContext&){talk(0);}); // SAY_JAINA_KRICK_1 / SAY_SYLVANAS_KRICK_1
        scheduler.schedule(33500,[this](LocalTaskContext&){talk(1);}); // _2
        scheduler.schedule(68000,[this](LocalTaskContext&){talk(jaina()?45:2);movePoint(0,kLeaderEnd[0],kLeaderEnd[1],kLeaderEnd[2]);setHomeHere();}); // _3
    }
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);}
    void summonedCreatureDespawn(LocalRealmNpc& s) override {std::erase(summons,s.guid);}
    void moveInLineOfSight(uint64_t) override {}
    template<class Fn> void eachEast(float x0,Fn fn){for(const auto s:std::vector<uint64_t>(summons))if(auto* c=creatureUnit(s);c&&c->x>=x0)fn(*c);}
    void updateAI(uint32_t diff) override {
        scheduler.update(diff);
        events.update(diff);
        const auto& ps=players();
        switch(events.execute()) {
            case 0:break;
            case 1: {
                if(counter==0){setVisible(true);movePoint(1,kLeaderIntro[0],kLeaderIntro[1],kLeaderIntro[2]);}
                const uint8_t idx=me().instanceId?g.pitOfSaronTeam(me().instanceId):1;
                if(counter<18) {
                    const auto& c=kIntro[counter];
                    if(auto* s=summon(c.entry[idx],kPortal[0],kPortal[1],kPortal[2],0.f,kLocalSummonManual,0)) {
                        // OnCreatureCreate: an Alliance instance's guards are Elandra and Koreln.
                        if(idx==0&&s->entry==kLoralen)g.npcUpdateTemplate(*s,kElandra,false);
                        else if(idx==0&&s->entry==kKalira)g.npcUpdateTemplate(*s,kKoreln,false);
                        g.npcMovePoint(*s,1,c.x,c.y,c.z);
                    }
                    ++counter;events.schedule(1,150);
                } else events.schedule(2,2500);
                break;
            }
            case 2:if(auto* t=tyrannus())talkOf(*t,4);events.schedule(3,7000);break; // SAY_TYRANNUS_INTRO_1
            case 3:if(auto* t=tyrannus())talkOf(*t,5);events.schedule(4,14000);break; // SAY_TYRANNUS_INTRO_2
            case 4: {
                auto* n1=me().instanceId?g.pitOfSaronNecrolyte(me().instanceId,0):nullptr;
                auto* n2=me().instanceId?g.pitOfSaronNecrolyte(me().instanceId,1):nullptr;
                if(n1&&n2) {
                    if(!creatureEngaged(*n1)&&!n1->dead){n1->npcWalking=true;g.npcMovePoint(*n1,1,kNecrolyte1[0],kNecrolyte1[1],kNecrolyte1[2]);}
                    if(!creatureEngaged(*n2)&&!n2->dead){n2->npcWalking=true;g.npcMovePoint(*n2,1,kNecrolyte2[0],kNecrolyte2[1],kNecrolyte2[2]);}
                    for(auto* n:{n1,n2})if(auto* ai=g.ensureCreatureAI(*n,ps))ai->removeAurasDueToSpell(30540);
                    eachEast(440.f,[&](LocalRealmNpc& c){g.npcAttackCreature(c,c.y>215.f?*n2:*n1,ps);});
                }
                events.schedule(5,1);
                break;
            }
            case 5:talk(jaina()?2:3);events.schedule(6,1000);break;
            case 6:if(auto* t=tyrannus())talkOf(*t,6);events.schedule(7,5000);break; // SAY_TYRANNUS_INTRO_3
            case 7:
                for(int i=0;i<2;++i)if(auto* n=me().instanceId?g.pitOfSaronNecrolyte(me().instanceId,i):nullptr)doActionOf(*n,int32_t(kActionFree));
                eachEast(450.f,[&](LocalRealmNpc& c){g.npcMoveIdle(c);castSpellBy(c,c.guid,kStrangulate,true);});
                events.schedule(9,7400); // 8 (Tyrannus' 69753) is not cast
                break;
            case 9:eachEast(450.f,[&](LocalRealmNpc& c){g.npcKillSelf(c,ps);});events.schedule(10,1000);break;
            case 10:talk(jaina()?6:7);events.schedule(12,3000);break; // 11 (69350 on the fallen) is not cast
            case 12:
                eachEast(450.f,[&](LocalRealmNpc& c){
                    if(!c.dead)return;
                    if(auto* r=summon(kCorruptedChampion,c.x,c.y,c.z,float(M_PI),kLocalSummonManual,0)){r->npcReactState=0;r->homeX=r->x;r->homeY=r->y;r->homeZ=r->z;}
                    despawnOrUnsummon(c);
                });
                events.schedule(13,3000);
                break;
            case 13:
                for(const auto s:std::vector<uint64_t>(summons))if(auto* c=creatureUnit(s);c&&c->entry==kCorruptedChampion&&!c->dead) {
                    c->npcReactState=2;g.smartSetInCombatWithZone(*c,0.f,ps);
                }
                events.schedule(14,2000);
                break;
            case 14:if(jaina())talk(9);events.schedule(15,2000);break;
            case 15:if(auto* t=tyrannus())g.npcMovePoint(*t,0,kTyrannusStart[0],kTyrannusStart[1],kTyrannusStart[2]);events.schedule(16,3000);break;
            case 16:
                talk(jaina()?10:11);
                for(const auto s:std::vector<uint64_t>(summons))if(auto* c=creatureUnit(s)) {
                    if(!c->dead) {
                        if(c->entry==kKalira||c->entry==kElandra||c->entry==kLoralen||c->entry==kKoreln)continue;
                        g.npcKillSelf(*c,ps);
                    }
                    if(!c->npcDespawnPending){c->npcDespawnPending=true;c->npcDespawnDelayMs=10000;}
                }
                if(me().instanceId)g.smartSetInstanceData(me(),kDataProgress,kProgressFinishedIntro);
                events.schedule(17,5000);
                break;
            case 17:talk(jaina()?12:13);break;
            default:break;
        }
    }
};

// port 9816 boss_pyroguard_emberseer EasternKingdoms/BlackrockMountain/BlackrockSpire/boss_pyroguard_emberseer.cpp
// boss_pyroguard_emberseer: gone when the instance already has him DONE. At his reset not selectable and immune to
// characters, his growth auras off; 5 s later the Blackhand Incarcerators within 35 yd come back (the dead respawn) and
// encage him (their SetData(1, 2)), he wears Encaged Emberseer and his boss state is NOT_STARTED; every 3 s Fire Shield. The
// altar's event (SetData(1, 1)) sets IN_PROGRESS and 2 s later frees the Incarcerators to fight (SetData(1, 1)); 2 s later he
// freezes, starts Emberseer Growing (16048) and says EMOTE_ONE_STACK. The Incarcerators' aggro shuts his two entrance doors
// (SetData(1, 2)); their reset resets him (SetData(1, 3)). Encage Emberseer on him (15281) puts Encaged Emberseer (15282) on;
// at 10 stacks of the growth's trigger (16049) EMOTE_TEN_STACK, at 20 the shield stops and he breaks free: the cage and the
// freeze off, Emberseer Full Strength, EMOTE_FREE_OF_BONDS, 2 s later YELL_FREE_OF_BONDS, 3 s later selectable, attackable
// and fighting the zone, the shield again. Engaged, Fire Nova every 6 s (first 6 s), Flame Buffet every 14 s (first 3 s) and
// Pyroblast at a random character within 100 yd every 15 s (first 14 s). His reset with the event IN_PROGRESS opens his
// entrance doors; his death puts his runes out, opens all three doors and sets DONE. (The SpellHit of the cage and of the
// growth's ticks is read off his auras each update: the creature runtime reports only characters' spells to SpellHit.)
struct PortPyroguardEmberseer : LocalBossAI {
    enum : uint32_t { kEncaged=15282, kFireShield=13376, kFreezeAnim=16245, kGrowing=16048, kGrowingTrigger=16049, kFullStrength=16047,
                      kFireNova=23462, kFlameBuffet=23341, kPyroblast=17274, kEncageEmberseer=15281, kIncarcerator=10316, kBoss=9,
                      kDoorIn=175244, kDoors=175705, kDoorOut=175153,
                      evRespawn=1, evPreFight1, evPreFight2, evFireNova, evFlameBuffet, evPyroblast, evFireShield, evPreEnter1, evPreEnter2, evEnterCombat };
    static constexpr uint32_t kRunes[7]={175266,175267,175268,175269,175270,175271,175272};
    using LocalBossAI::LocalBossAI;
    uint32_t lastStacks=0;
    void initializeAI() override {
        if(me().instanceId&&bossState(kBoss)==kLocalBossDone){g.npcKillSelf(me(),players());me().npcDespawnPending=true;me().npcDespawnDelayMs=1;return;} // DisappearAndDie
        reset();
    }
    void doors(bool open,bool out) {
        if(!me().instanceId)return;
        g.instanceHandleGameObject(me().mapId,me().instanceId,kDoorIn,open);
        g.instanceHandleGameObject(me().mapId,me().instanceId,kDoors,open);
        if(out)g.instanceHandleGameObject(me().mapId,me().instanceId,kDoorOut,true);
    }
    void reset() override {
        setUnitFlag(kLocalUnitFlagNotSelectable|kLocalUnitFlagImmuneToPc,true);
        events.reset();
        removeAurasDueToSpell(kFullStrength);removeAurasDueToSpell(kGrowing);removeAurasDueToSpell(kGrowingTrigger);
        lastStacks=0;
        events.schedule(evRespawn,5000);events.schedule(evFireShield,3000);
        if(me().instanceId&&bossState(kBoss)==kLocalBossInProgress)doors(true,false);
    }
    void setData(uint32_t,uint32_t data) override {
        switch(data) {
            case 1:events.schedule(evPreFight1,2000);setBossState(kBoss,kLocalBossInProgress);break;
            case 2:doors(false,false);break;
            case 3:reset();break;
            default:break;
        }
    }
    void justEngagedWith(uint64_t) override {events.schedule(evFireNova,6000);events.schedule(evFlameBuffet,3000);events.schedule(evPyroblast,14000);}
    void justDied(uint64_t) override {
        if(me().instanceId)for(const auto r:kRunes)g.instanceHandleGameObject(me().mapId,me().instanceId,r,false);
        doors(true,true);
        setBossState(kBoss,kLocalBossDone);
    }
    void enterEvadeMode() override {reset();}
    /// SpellHit of Encage Emberseer and of the growth's trigger, read off the auras.
    void auraHits() {
        if(g.npcAuraCount(me(),kEncageEmberseer)&&!g.npcAuraCount(me(),kEncaged))doCastSelf(kEncaged);
        const uint32_t stacks=g.npcAuraCount(me(),kGrowingTrigger);
        if(stacks!=lastStacks) {
            if(stacks>=10&&lastStacks<10)talk(1);
            if(stacks>=20&&lastStacks<20) {
                events.cancel(evFireShield);
                events.schedule(evPreEnter1,0);events.schedule(evPreEnter2,2000);events.schedule(evEnterCombat,5000);
            }
            lastStacks=stacks;
        }
    }
    void incarcerators(uint32_t value,bool respawn) {
        for(auto* m:creaturesWithEntryInRange(kIncarcerator,35.f)) {
            if(respawn&&m->dead){m->respawnTimer=0.f;continue;}
            if(!m->dead)setDataOn(*m,1,value);
        }
    }
    void updateAI(uint32_t diff) override {
        auraHits();
        events.update(diff);
        if(!updateVictim()) {
            while(const uint32_t e=events.execute()) {
                switch(e) {
                    case evRespawn:incarcerators(2,true);addAura(kEncaged,guid);setBossState(kBoss,kLocalBossNotStarted);break;
                    case evPreFight1:incarcerators(1,false);events.schedule(evPreFight2,2000);break;
                    case evPreFight2:doCastSelf(kFreezeAnim);doCastSelf(kGrowing);talk(0);break;
                    case evFireShield:doCastSelf(kFireShield);events.schedule(evFireShield,3000);break;
                    case evPreEnter1:removeAurasDueToSpell(kEncaged);removeAurasDueToSpell(kFreezeAnim);doCastSelf(kFullStrength);talk(2);break;
                    case evPreEnter2:talk(3);break;
                    case evEnterCombat:
                        setUnitFlag(kLocalUnitFlagNotSelectable|kLocalUnitFlagImmuneToPc,false);
                        doZoneInCombat();
                        events.schedule(evFireShield,0);
                        break;
                    default:break;
                }
            }
            return;
        }
        while(const uint32_t e=events.execute()) {
            switch(e) {
                case evFireShield:doCastSelf(kFireShield);events.schedule(evFireShield,3000);break;
                case evFireNova:doCastSelf(kFireNova);events.schedule(evFireNova,6000);break;
                case evFlameBuffet:doCastSelf(kFlameBuffet);events.schedule(evFlameBuffet,14000);break;
                case evPyroblast:doCastRandomTarget(kPyroblast,0,100.f);events.schedule(evPyroblast,15000);break;
                default:break;
            }
        }
        doMeleeAttackIfReady();
    }
};

// port 10316 npc_blackhand_incarcerator EasternKingdoms/BlackrockMountain/BlackrockSpire/boss_pyroguard_emberseer.cpp
// npc_blackhand_incarcerator: immune to all at its reset, which resets Pyroguard Emberseer within 30 yd (SetData(1, 3)).
// Emberseer's encage (SetData(1, 2)) has it channel Encage Emberseer (15281) at him 1 s later, standing at its home spot and
// he not yet caged; his freeing them (SetData(1, 1)) ends the channel and the immunity and puts it in combat with the zone.
// Its aggro shuts Emberseer's entrance doors (SetData(1, 2) on him) and puts every Incarcerator within 60 yd in combat with
// the zone; Strike on its victim (triggered) at 8-16 s, again every 14-23 s. Below 30 % once, EMOTE_FLEE (its flight for
// help, DoFleeToGetAssistance, is not reproduced).
struct PortBlackhandIncarcerator : LocalCreatureAI {
    enum : uint32_t { kEmberseer=9816, kIncarcerator=10316, kEncageEmberseer=15281, kStrike=15580, evEncaged=1, evStrike=2 };
    using LocalCreatureAI::LocalCreatureAI;
    bool fled=false;
    void reset() override {
        setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,true);
        if(auto* e=findNearestCreature(kEmberseer,30.f))setDataOn(*e,1,3);
        fled=false;
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalCreatureAI::damageTaken(attacker,damage);
        if(!fled&&healthBelowPctDamaged(30,damage)){fled=true;talk(0);}
    }
    void setData(uint32_t type,uint32_t value) override {
        if(type!=1)return;
        if(value==1) {
            setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);
            interruptNonMeleeSpells();
            doZoneInCombat();
            events.cancel(evEncaged);
        } else if(value==2)events.schedule(evEncaged,1000);
    }
    void justEngagedWith(uint64_t) override {
        if(auto* e=findNearestCreature(kEmberseer,30.f))setDataOn(*e,1,2);
        for(auto* m:creaturesWithEntryInRange(kIncarcerator,60.f))if(!m->dead)g.smartSetInCombatWithZone(*m,0.f,players());
        events.schedule(evStrike,urand(8000,16000));
    }
    void updateAI(uint32_t diff) override {
        events.update(diff);
        if(!updateVictim()) {
            while(const uint32_t e=events.execute())
                if(e==evEncaged&&me().x==me().homeX)
                    if(auto* em=findNearestCreature(kEmberseer,30.f);em&&!g.npcAuraCount(*em,kEncageEmberseer))doCast(em->guid,kEncageEmberseer);
            return;
        }
        while(const uint32_t e=events.execute())
            if(e==evStrike){doCastVictim(kStrike,true);events.schedule(evStrike,urand(14000,23000));}
        doMeleeAttackIfReady();
    }
};

// port 24358 npc_harrison_jones EasternKingdoms/ZulAman/zulaman.cpp
// npc_harrison_jones (Zul'Aman's entrance). At his reset the gong phase, selectable. His gossip option 0 (his
// template's menu 8932): the page closes, he faces the character, loses his gossip flag, says 0 and 2 s later walks path
// 2435800. At its node 3 in the gong phase: he faces the Strange Gong, 2 s later says 1, 7 s later faces 5.9696 and the gong
// becomes selectable. The gong's ritual (zulAmanGongUsed, ACTION_COMPLETE_GONG_RITUAL 0): the gate-closed phase, the gong not
// selectable again, 0.5 s later path 2435801; at its node 2 he speaks as 24375 (0), at node 3 as 24375 (1) and 8 s later
// opens the Massive Gate (186728) and calls the Amani'shi Guardians within 26 yd: immune to characters, passive, and
// SetData(0, 1) for those east of x 120 (the spear thrower), SetData(0, 2) for the others (their SmartAI runs the rest);
// 10 s later he walks path 2435802. The spear (Cosmetic - Spear Throw 43647, the phase-1 guardian's cast at him 5 s into its
// phase): his auras go, he is not selectable, stops, 2 s later the Amani'shi Savages within 100 yd lose their immunity and
// fight the zone; the instance's timed run is 21 minutes and starts (StorePersistentData DATA_TIMED_RUN, DoAction
// ACTION_START_TIMED_RUN); he goes 3 min 30 s later. Not reproduced: PermBindAllPlayers at the ritual, Banging the Gong
// (45225) and Stealth (34189) - refused by the generator -, the mace and spear display items, the emote and stand states, the
// death sound, SetEntry to 24375 / 24365 (his lines are spoken with 24375's texts, his entry stays). The spear's SpellHit is
// not reported for a creature's cast here, so his port runs it 5 s after calling a spear-throwing guardian (the time of the
// guardian's SmartAI cast), whether or not that cast lands.
struct PortHarrisonJones : LocalCreatureAI {
    enum : uint32_t { kMenu=8932, kGong=187359, kMassiveGate=186728, kGuardian=23597, kSavage=23889, kJones1=24375,
                      kPath1=2435800, kPath2=2435801, kPath3=2435802, kPhaseGong=0, kPhaseGateClosed=1, kPhaseGateOpened=2 };
    using LocalCreatureAI::LocalCreatureAI;
    uint32_t phase=kPhaseGong;bool speared=false;
    void initializeAI() override {sightAggro=false;reset();}
    void reset() override {phase=kPhaseGong;setUnitFlag(kLocalUnitFlagNotSelectable,false);}
    void moveInLineOfSight(uint64_t) override {}
    void gongFlags(bool selectable) {
        if(!me().instanceId)return;
        if(const auto* o=findNearestGameObject(kGong,200.f)){SmartUnit u;u.g=o;g.smartObjectFlags(me().instanceId,selectable?2:1,kLocalGoFlagNotSelectable,{u});}
    }
    void gossipSelect(uint64_t player,uint32_t menu,uint32_t option) override {
        auto* p=playerUnit(player);if(!p||menu!=kMenu||option!=0)return;
        g.gossipClose(*p);
        setFacing(angleTo(player));
        setNpcFlags(g.npcEffectiveFlags(*self)&~1u);
        talk(0);
        scheduler.schedule(2000,[this](LocalTaskContext&){moveWaypoint(kPath1,false);});
    }
    void doAction(int32_t action) override {
        if(action!=0||phase!=kPhaseGong)return; // ACTION_COMPLETE_GONG_RITUAL
        phase=kPhaseGateClosed;
        gongFlags(false);
        scheduler.schedule(500,[this](LocalTaskContext&){moveWaypoint(kPath2,false);});
    }
    void openMassiveGateAndCallGuards() {
        if(me().instanceId)g.instanceHandleGameObject(me().mapId,me().instanceId,kMassiveGate,true);
        bool thrower=false;
        for(auto* c:creaturesWithEntryInRange(kGuardian,26.f)) {
            g.npcSetUnitFlags(*c,kLocalUnitFlagImmuneToPc,true);c->npcReactState=0;
            if(c->x>120.f){thrower=true;setDataOn(*c,0,1);}else setDataOn(*c,0,2);
        }
        if(thrower)scheduler.schedule(5000,[this](LocalTaskContext&){spearHit();});
    }
    void spearHit() {
        if(speared)return;
        speared=true;
        removeAllAuras();
        setUnitFlag(kLocalUnitFlagNotSelectable,true);
        stopMoving();
        scheduler.schedule(2000,[this](LocalTaskContext&){
            for(auto* c:creaturesWithEntryInRange(kSavage,100.f)) {
                g.npcSetUnitFlags(*c,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);
                g.smartSetInCombatWithZone(*c,0.f,players());
            }
        });
        if(me().instanceId)g.zulAmanStartTimedRun(me().instanceId);
        me().npcDespawnPending=true;me().npcDespawnDelayMs=210000;
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionWaypoint)return;
        if(id==3&&phase==kPhaseGong) {
            if(const auto* o=findNearestGameObject(kGong,200.f))setFacing(std::atan2(o->y-me().y,o->x-me().x));
            scheduler.schedule(2000,[this](LocalTaskContext&){talk(1);})
                     .schedule(7000,[this](LocalTaskContext&){setFacing(5.9696f);gongFlags(true);});
        } else if(id==2&&phase==kPhaseGateClosed) {
            talkAs(kJones1,0);
        } else if(id==3&&phase==kPhaseGateClosed) {
            talkAs(kJones1,1);
            scheduler.schedule(8000,[this](LocalTaskContext&){openMassiveGateAndCallGuards();phase=kPhaseGateOpened;})
                     .schedule(10000,[this](LocalTaskContext&){moveWaypoint(kPath3,false);});
        }
    }
    void updateAI(uint32_t diff) override {scheduler.update(diff);}
};

// port 7604 npc_sergeant_bly Kalimdor/ZulFarrak/zulfarrak.cpp
// Sergeant Bly (instance_zulfarrak's pyramid event, ZulFarrakInstance in local_instance_ports.inc): friendly with his
// gossip at InitializeAI; his gossip page by the pyramid phase (1515 not started, 1516 in progress, 1517 with GOSSIP_BLY once
// the crew moved down and before the fight); the option starts the fight: his two lines 5 s apart, then FACTION_MONSTER for
// him and his living crew, all attacking the character. At WAVE_3 his arrival (MovementInform POINT) attacks Shadowpriest
// Sezz'ziz. His evade after KILLED_ALL_TROLLS arms the escape (156 s: Bly's Band's Escape 11365 and despawn 10 s for the crew
// and himself); his EnterEvadeMode override does not reset him. Shield Bash every 15 s, Revenge every 10 s.
// Deviations: the shadowpriest's CallAssistance is his own attack on Bly; the escape timer counts down while unarmed as the
// reference's unsigned timer does (it wraps), kept as is.
struct PortSergeantBly : LocalCreatureAI {
    enum : uint32_t { kShieldBash=11972, kRevenge=12170, kBandEscape=11365, kMenu=941, kTextNotStarted=1515, kTextInProgress=1516,
                      kTextFight=1517, kFactionFriendly=35, kFactionMonster=14, kOptionFight=1 };
    bool startedFight=false, ableToPortHome=false; uint32_t postGossipStep=0, textMs=0, bashMs=5000, revengeMs=8000, portHomeMs=156000;
    uint64_t playerGuid=0;
    using LocalCreatureAI::LocalCreatureAI;
    uint8_t phase() const {return g.zulFarrakPhase(self->instanceId);}
    void initializeAI() override {ableToPortHome=false;startedFight=false;setFaction(kFactionFriendly);postGossipStep=0;textMs=0;setNpcFlags(1);reset();}
    void reset() override {bashMs=5000;revengeMs=8000;portHomeMs=156000;ableToPortHome=false;startedFight=false;}
    void enterEvadeMode() override {
        if(ableToPortHome)return;
        if(phase()==ZulFarrakInstance::kKilledAllTrolls){ableToPortHome=true;portHomeMs=156000;}
    }
    void movementInform(uint32_t type,uint32_t) override {
        if(type!=kLocalMotionPoint||phase()!=ZulFarrakInstance::kWave3)return;
        if(auto* s=g.instanceCreature(ZulFarrakInstance::kMap,self->instanceId,ZulFarrakInstance::kSezzziz);s&&!s->dead) {
            attackStart(*self,s->guid);attackStart(*s,guid);
        }
    }
    void switchFactionIfAlive(uint32_t entry_) {
        auto* c=g.instanceCreature(ZulFarrakInstance::kMap,self->instanceId,entry_);
        if(!c||c->dead)return;
        c->npcFactionOverride=kFactionMonster;
        if(playerUnit(playerGuid))attackStart(*c,playerGuid);
    }
    void escape(uint32_t entry_) {
        auto* c=entry_==entry?self:g.instanceCreature(ZulFarrakInstance::kMap,self->instanceId,entry_);
        if(!c||c->dead)return;
        castSpellBy(*c,c->guid,kBandEscape);
        c->npcDespawnPending=true;c->npcDespawnDelayMs=10000;
    }
    void updateAI(uint32_t diff) override {
        if(postGossipStep>0&&postGossipStep<4) {
            if(textMs<=diff) {
                switch(postGossipStep) {
                    case 1:startedFight=true;talk(0);textMs=5000;break; // Weegli's DoAction(0) has no override (nothing happens)
                    case 2:talk(1);textMs=5000;break;
                    case 3:
                        setFaction(kFactionMonster);
                        for(const uint32_t e:{uint32_t(ZulFarrakInstance::kWeegli),uint32_t(ZulFarrakInstance::kRaven),
                                              uint32_t(ZulFarrakInstance::kOro),uint32_t(ZulFarrakInstance::kMurta)})switchFactionIfAlive(e);
                        if(playerUnit(playerGuid))attackStart(*self,playerGuid);
                        break;
                }
                ++postGossipStep;
            } else textMs-=diff;
        }
        if(portHomeMs<=diff&&ableToPortHome) {
            for(const uint32_t e:{uint32_t(ZulFarrakInstance::kWeegli),uint32_t(ZulFarrakInstance::kRaven),
                                  uint32_t(ZulFarrakInstance::kOro),uint32_t(ZulFarrakInstance::kMurta)})escape(e);
            escape(entry);
            portHomeMs=156000;
        } else portHomeMs-=diff;
        if(!updateVictim())return;
        if(bashMs<=diff){doCastVictim(kShieldBash);bashMs=15000;}else bashMs-=diff;
        if(revengeMs<=diff){doCastVictim(kRevenge);revengeMs=10000;}else revengeMs-=diff;
        doMeleeAttackIfReady();
    }
    void doAction(int32_t) override {ableToPortHome=false;postGossipStep=1;textMs=0;}
    void gossipSelect(uint64_t player,uint32_t,uint32_t option) override {
        auto* p=playerUnit(player);if(!p)return;
        if(option==kOptionFight){g.gossipClose(*p);playerGuid=player;doAction(0);}
    }
    bool gossipHello(uint64_t player) override {
        auto* p=playerUnit(player);if(!p)return true;
        if(phase()>=ZulFarrakInstance::kMovedDownstairs&&!startedFight)
            sendGossipPageText(*p,kMenu,kOptionFight,"That's it!  I'm tired of helping you out.  It's time we settled things on the battlefield!",kTextFight);
        else sendGossipPageText(*p,kMenu,0,nullptr,phase()==ZulFarrakInstance::kNotStarted?kTextNotStarted:kTextInProgress);
        return true;
    }
};

// port 7607 npc_weegli_blastfuse Kalimdor/ZulFarrak/zulfarrak.cpp
// Weegli Blastfuse: his arrival at the top of the stairs (MovementInform POINT / JustReachedHome) with the cages open is
// ARRIVED_AT_STAIR (his line, his gossip flag); his arrival after the trolls are dead is MOVED_DOWNSTAIRS; his gossip page by
// the phase (1511 not started, 1514 with GOSSIP_WEEGLI after the trolls, else 1513); the option: friendly, he runs to the End
// Door (his line, DESTROY_GATES); there, out of combat, Weegli's Barrel (10772) 2 s later, 2 s after it he runs off (his
// line, despawn 8 s) and the gates are destroyed (GATES_DESTROYED). In combat a bomb every 10 s, a land mine every 30 s, his
// shot when out of melee range.
// Deviations: AttackStartCaster's 10 yd hold-back is not kept (he closes in; the shot covers the approach); the Goblin Land
// Mine (21688) and Weegli's Barrel (10772) are not cast (the realm refuses their effects / summoned object); the End Door
// opens with GATES_DESTROYED (ZulFarrakInstance).
struct PortWeegliBlastfuse : LocalCreatureAI {
    enum : uint32_t { kBomb=8858, kShoot=6660, kMenu=940, kTextNotStarted=1511, kTextInProgress=1513,
                      kTextProceed=1514, kFactionFriendly=35, kOptionDoor=1 };
    uint32_t bombMs=10000, outroMs=2000; uint8_t outroStage=0; bool destroyingDoor=false;
    using LocalCreatureAI::LocalCreatureAI;
    uint8_t phase() const {return g.zulFarrakPhase(self->instanceId);}
    void initializeAI() override {setNpcFlags(1);reset();}
    void reset() override {bombMs=10000;}
    void updateAI(uint32_t diff) override {
        if(!updateVictim()) {
            if(destroyingDoor) {
                if(outroMs<=diff) {
                    switch(outroStage) {
                        case 0:outroMs=2000;++outroStage;break; // Weegli's Barrel (10772) not cast: the realm refuses its summoned object
                        case 1:
                            movePoint(2,1871.18f,1100.f,8.88f);talk(2);
                            self->npcDespawnPending=true;self->npcDespawnDelayMs=8000;
                            g.zulFarrakSetPhase(self->instanceId,ZulFarrakInstance::kGatesDestroyed);
                            destroyingDoor=false;break;
                    }
                } else outroMs-=diff;
            }
            return;
        }
        if(bombMs<=diff){doCastVictim(kBomb);bombMs=10000;}else bombMs-=diff;
        if(attackReady()&&!withinMeleeRange(self->targetGuid))doCastVictim(kShoot);
        else doMeleeAttackIfReady();
    }
    void arrived() {
        const uint8_t ph=phase();
        if(ph==ZulFarrakInstance::kCagesOpen){setNpcFlags(1);g.zulFarrakSetPhase(self->instanceId,ZulFarrakInstance::kArrivedAtStair);talk(0);}
        else if(ph>=ZulFarrakInstance::kKilledAllTrolls&&ph<ZulFarrakInstance::kDestroyGates)g.zulFarrakSetPhase(self->instanceId,ZulFarrakInstance::kMovedDownstairs);
        else if(ph==ZulFarrakInstance::kDestroyGates)destroyingDoor=true;
    }
    void justReachedHome() override {arrived();}
    void movementInform(uint32_t type,uint32_t) override {if(type==kLocalMotionPoint)arrived();}
    void destroyDoor() {
        if(self->dead)return;
        setFaction(kFactionFriendly);self->npcWalking=false;
        movePoint(0,1858.57f,1146.35f,14.745f);
        self->homeX=1858.57f;self->homeY=1146.35f;self->homeZ=14.745f;
        talk(1);
        g.zulFarrakSetPhase(self->instanceId,ZulFarrakInstance::kDestroyGates);
    }
    void gossipSelect(uint64_t player,uint32_t,uint32_t option) override {
        auto* p=playerUnit(player);if(!p)return;
        if(option==kOptionDoor){g.gossipClose(*p);destroyDoor();}
    }
    bool gossipHello(uint64_t player) override {
        auto* p=playerUnit(player);if(!p)return true;
        const uint8_t ph=phase();
        if(ph==ZulFarrakInstance::kMovedDownstairs||ph==ZulFarrakInstance::kKilledAllTrolls)
            sendGossipPageText(*p,kMenu,kOptionDoor,"Will you blow up that door now?",kTextProceed);
        else sendGossipPageText(*p,kMenu,0,nullptr,ph==ZulFarrakInstance::kNotStarted?kTextNotStarted:kTextInProgress);
        return true;
    }
};

// port 7275 npc_shadowpriest_sezziz Kalimdor/ZulFarrak/zulfarrak.cpp
// Shadowpriest Sezz'ziz (the pyramid's third wave): a caster (no melee) - every 10-14 s (first at 12 s) the next of four
// groups of Sandfury Zealots and Acolytes beside him (TEMPSUMMON_DEAD_DESPAWN), each attacking his victim; Heal on the friend
// missing most health (1500, 40 yd) every 7-10 s, Renew (700) every 10-15 s, Psychic Scream every 22-30 s, Shadow Bolt every
// 3-4 s; nothing while casting.
// Deviations: AttackStartCaster's 40 yd hold-back is not kept (the runtime's chase brings him in).
struct PortShadowpriestSezzziz : LocalCreatureAI {
    enum : uint32_t { kShadowBolt=15537, kScream=13704, kRenew=8362, kHeal=12039, kZealot=8877, kAcolyte=8876 };
    struct Add { uint32_t entry; float x,y,z; };
    uint32_t boltMs=0, screamMs=0, renewMs=0, healMs=0, summonMs=12000; uint8_t addsCount=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {boltMs=urand(0,1000);screamMs=urand(1000,16000);renewMs=urand(10000,15000);healMs=urand(7000,10000);summonMs=12000;addsCount=0;}
    void summonGroup(uint8_t group) {
        static constexpr Add kG0[]={{kZealot,1874.12f,1198.90f,8.87f},{kAcolyte,1874.12f,1198.90f,8.87f}};
        static constexpr Add kG1[]={{kAcolyte,1895.26f,1199.09f,8.87f},{kAcolyte,1895.26f,1199.088f,8.87f}};
        static constexpr Add kG2[]={{kZealot,1874.12f,1198.90f,8.87f},{kAcolyte,1895.26f,1199.09f,8.87f},{kAcolyte,1895.26f,1199.09f,8.87f}};
        static constexpr Add kG3[]={{kZealot,1895.26f,1199.09f,8.87f},{kZealot,1874.12f,1198.90f,8.87f},{kAcolyte,1874.12f,1198.90f,0.f},{kAcolyte,1895.26f,1199.09f,8.87f}};
        const std::pair<const Add*,size_t> groups[4]={{kG0,2},{kG1,2},{kG2,3},{kG3,4}};
        const uint64_t victim=self->targetGuid;
        std::vector<uint64_t> ids;
        for(size_t i=0;i<groups[group].second;++i){const auto& a=groups[group].first[i];if(auto* s=summon(a.entry,a.x,a.y,a.z,0.f,7,10000))ids.push_back(s->guid);}
        for(const auto id:ids)if(auto* s=creatureUnit(id))attackStart(*s,victim);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(casting())return;
        if(summonMs<=diff){summonGroup(addsCount);if(++addsCount>=4)addsCount=0;summonMs=urand(10000,14000);}else summonMs-=diff;
        if(healMs<=diff){if(auto* u=doSelectLowestHpFriendly(40.f,1500))doCast(u->guid,kHeal);healMs=urand(7000,10000);}else healMs-=diff;
        if(renewMs<=diff){if(auto* u=doSelectLowestHpFriendly(40.f,700))doCast(u->guid,kRenew);renewMs=urand(10000,15000);}else renewMs-=diff;
        if(screamMs<=diff){doCastVictim(kScream);screamMs=urand(22000,30000);}else screamMs-=diff;
        if(boltMs<=diff){doCastVictim(kShadowBolt);boltMs=urand(3000,4000);}else boltMs-=diff;
    }
};
