// raid instance events: the creatures of the Battle for Mount Hyjal's wave event (hyjal.cpp). The instance part
// (instance_hyjal.cpp: the waves, the retreats, the resets) is in local_instance_ports.inc.

// ---------------------------------------------------------------- Battle for Mount Hyjal
// The paths of hyjal.h (HyjalPaths): the waves' charge into a base and its patrol after.
struct LocalHyjalPaths {
    enum : uint32_t { kAllianceCharge1=177721, kAllianceCharge3=177723, kAlliancePatrol1=177724, kAlliancePatrol3=177726,
                      kJainaRetreat=177727, kHordeCharge1=178521, kHordeCharge3=178523, kHordePatrol1=178524, kHordePatrol3=178526,
                      kNightElfCharge1=179481, kNightElfCharge3=179483, kGargoyleTrollCamp1=179061, kGargoyleTrollCamp3=179063,
                      kGargoyleFortress1=179064, kGargoyleFortress3=179066, kFrostWyrmTrollCamp=179071, kFrostWyrmFortress=179072,
                      kFrostWyrmFortressPatrol=179073 };
    // hyjal.h DataTypes: the DoAction values instance_hyjal's OnCreatureCreate passes (the boss wave or the retreat).
    enum : int32_t { kDataWinterchill=0, kDataAnetheron=1, kDataKazrogal=2, kDataAzgalor=3, kDataArchimonde=4,
                     kDataAllianceRetreat=11, kDataHordeRetreat=12 };
};
/// me->m_Events.AddEventAtOffset(..., 1s) of the PathEndReached hooks: the next movement 1 s after the path ended (the
/// event runs whatever the AI's scheduler does; an evade does not cancel it).
struct LocalHyjalDelayedMove {
    uint32_t ms=0, path=0; bool repeat=false; float random=0.f;
    void set(uint32_t path_,bool repeat_,float random_=0.f){ms=1000;path=path_;repeat=repeat_;random=random_;}
    template<class AI> void update(AI& ai,uint32_t diff) {
        if(!ms)return;
        if(ms>diff){ms-=diff;return;}
        ms=0;
        if(random>0.f)ai.moveRandom(random);
        else if(path)ai.moveWaypoint(path,repeat);
    }
};

// port 17895 npc_hyjal_ground_trash Kalimdor/CavernsOfTime/BattleForMountHyjal/hyjal.cpp
// port 17897 npc_hyjal_ground_trash (the Crypt Fiend), 17898 (the Abomination), 17899 (the Shadowy Necromancer), 17905 (the
// Banshee), 17916 (the Fel Stalker)
// npc_hyjal_ground_trash: by entry at the pull - the Ghoul's Frenzy at 3-7 s (15-30 s); the Crypt Fiend's Crypt
// Scarabs at its victim at 0-2.4 s (2.4-8 s); the Abomination's Knockdown at its victim at 13-17 s (16-25 s); the
// Necromancer's Shadow Bolt at its victim at 0-2.4 s (2.4-4.8 s); the Banshee's Banshee Curse at a random unit of its threat
// list at 10-15 s (18-24 s) and Banshee Wail at its victim at 0-1 s (1.8-2.2 s); the Fel Stalker's Mana Burn at a random
// character with mana within 30 yd at 3-6 s (6-9 s). DoAction (instance_hyjal's OnCreatureCreate): one of the three
// charges into the base of the boss wave or retreat (the Alliance base for Winterchill, Anetheron and the Alliance retreat,
// the Horde base for Kaz'rogal, Azgalor and the Horde retreat, the Night Elf village for Archimonde); a charge's end walks
// one of the base's three patrols (repeating) 1 s later, the village's a random move within 5 yd.
// Not kept: the Ghoul's Cannibalize below 7 % (31537: its proc definition is refused, and spell_cannibalize_heal on 31538),
// the Necromancer's Raise Dead (31617 / 31624 / 31625) and Unholy Frenzy (31626), the Banshee's Anti-Magic Shell (31662) -
// the generator refuses these effects; the Necromancer's and the Banshee's AttackStart chase at 30 yd (MoveChase(who, 30)):
// they chase into melee.
// port 17897 npc_hyjal_ground_trash Kalimdor/CavernsOfTime/BattleForMountHyjal/hyjal.cpp
// port 17898 npc_hyjal_ground_trash Kalimdor/CavernsOfTime/BattleForMountHyjal/hyjal.cpp
// port 17899 npc_hyjal_ground_trash Kalimdor/CavernsOfTime/BattleForMountHyjal/hyjal.cpp
// port 17905 npc_hyjal_ground_trash Kalimdor/CavernsOfTime/BattleForMountHyjal/hyjal.cpp
// port 17916 npc_hyjal_ground_trash Kalimdor/CavernsOfTime/BattleForMountHyjal/hyjal.cpp
struct PortHyjalGroundTrash : LocalCreatureAI {
    enum : uint32_t { kGhoul=17895, kCrypt=17897, kAbomination=17898, kNecromancer=17899, kBanshee=17905, kStalker=17916,
                      kFrenzy=31540, kCryptScarabs=31592, kKnockdown=31610, kShadowBolt=31627, kBansheeCurse=31651,
                      kBansheeWail=38183, kManaBurn=31729 };
    LocalHyjalDelayedMove delayed;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {scheduler.cancelAll();}
    void justEngagedWith(uint64_t) override {
        switch(entry) {
            case kGhoul:
                scheduler.schedule(3000,7000,[this](LocalTaskContext& c){doCastSelf(kFrenzy);c.repeat(15000,30000);});
                break;
            case kCrypt:
                scheduler.schedule(0,2400,[this](LocalTaskContext& c){doCastVictim(kCryptScarabs);c.repeat(2400,8000);});
                break;
            case kAbomination:
                scheduler.schedule(13000,17000,[this](LocalTaskContext& c){doCastVictim(kKnockdown);c.repeat(16000,25000);});
                break;
            case kNecromancer:
                scheduler.schedule(0,2400,[this](LocalTaskContext& c){doCastVictim(kShadowBolt);c.repeat(2400,4800);});
                break;
            case kBanshee:
                scheduler.schedule(10000,15000,[this](LocalTaskContext& c){
                        if(const uint64_t t=selectTarget(Select::Random,0))doCast(t,kBansheeCurse);
                        c.repeat(18000,24000);
                    })
                    .schedule(0,1000,[this](LocalTaskContext& c){doCastVictim(kBansheeWail);c.repeat(1800,2200);});
                break;
            case kStalker:
                scheduler.schedule(3000,6000,[this](LocalTaskContext& c){
                    // SelectTarget(Random, 0, PowerUsersSelector(me, POWER_MANA, 30 yd, playerOnly)).
                    std::vector<uint64_t> users;
                    for(const auto& e:self->threat) {
                        auto* p=playerUnit(e.guid);
                        if(!p||p->dead||!p->health||p->resourceType!=LocalResourceType::Mana||!p->maxMana)continue;
                        if(!localWithinCombatRange(distance2(self->x,self->y,self->z,p->x,p->y,p->z),30.f,ownReach(),unitReach(p->guid)))continue;
                        users.push_back(p->guid);
                    }
                    if(!users.empty())doCast(users[urand(0,uint32_t(users.size()-1))],kManaBurn);
                    c.repeat(6000,9000);
                });
                break;
            default:break;
        }
    }
    void doAction(int32_t action) override {
        switch(action) {
            case LocalHyjalPaths::kDataWinterchill:case LocalHyjalPaths::kDataAnetheron:case LocalHyjalPaths::kDataAllianceRetreat:
                moveWaypoint(urand(LocalHyjalPaths::kAllianceCharge1,LocalHyjalPaths::kAllianceCharge3),false);break;
            case LocalHyjalPaths::kDataKazrogal:case LocalHyjalPaths::kDataAzgalor:case LocalHyjalPaths::kDataHordeRetreat:
                moveWaypoint(urand(LocalHyjalPaths::kHordeCharge1,LocalHyjalPaths::kHordeCharge3),false);break;
            case LocalHyjalPaths::kDataArchimonde:
                moveWaypoint(urand(LocalHyjalPaths::kNightElfCharge1,LocalHyjalPaths::kNightElfCharge3),false);break;
            default:break;
        }
    }
    void pathEndReached(uint32_t path) override {
        if(path>=LocalHyjalPaths::kAllianceCharge1&&path<=LocalHyjalPaths::kAllianceCharge3)
            delayed.set(urand(LocalHyjalPaths::kAlliancePatrol1,LocalHyjalPaths::kAlliancePatrol3),true);
        else if(path>=LocalHyjalPaths::kHordeCharge1&&path<=LocalHyjalPaths::kHordeCharge3)
            delayed.set(urand(LocalHyjalPaths::kHordePatrol1,LocalHyjalPaths::kHordePatrol3),true);
        else if(path>=LocalHyjalPaths::kNightElfCharge1&&path<=LocalHyjalPaths::kNightElfCharge3)
            delayed.set(0,false,5.f);
    }
    void updateAI(uint32_t diff) override {
        delayed.update(*this,diff);
        if(!updateVictim())return;
        doMeleeAttackIfReady();
        scheduler.update(diff);
    }
};

// port 17906 npc_hyjal_gargoyle Kalimdor/CavernsOfTime/BattleForMountHyjal/hyjal.cpp
// npc_hyjal_gargoyle: Gargoyle Strike at its victim at 0-2 s (2-3 s). DoAction: the Horde waves and retreat fly one of
// the three fortress paths (west of x 5500) or of the three troll camp paths; the Alliance retreat does nothing (the
// reference's TODO). A path's end: a random move within 30 yd 1 s later. Not kept: the chase at 25 yd (MoveChase(who, 25)).
struct PortHyjalGargoyle : LocalCreatureAI {
    enum : uint32_t { kGargoyleStrike=31664 };
    LocalHyjalDelayedMove delayed;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {scheduler.cancelAll();}
    void justEngagedWith(uint64_t) override {
        scheduler.schedule(0,2000,[this](LocalTaskContext& c){doCastVictim(kGargoyleStrike);c.repeat(2000,3000);});
    }
    void doAction(int32_t action) override {
        switch(action) {
            case LocalHyjalPaths::kDataKazrogal:case LocalHyjalPaths::kDataAzgalor:case LocalHyjalPaths::kDataHordeRetreat:
                if(self->x<5500.f)moveWaypoint(urand(LocalHyjalPaths::kGargoyleFortress1,LocalHyjalPaths::kGargoyleFortress3),false);
                else moveWaypoint(urand(LocalHyjalPaths::kGargoyleTrollCamp1,LocalHyjalPaths::kGargoyleTrollCamp3),false);
                break;
            default:break; // DATA_ALLIANCE_RETREAT: "TODO: Set up to attack NPC_BUILD"
        }
    }
    void pathEndReached(uint32_t) override {delayed.set(0,false,30.f);}
    void updateAI(uint32_t diff) override {
        delayed.update(*this,diff);
        if(!updateVictim())return;
        doMeleeAttackIfReady();
        scheduler.update(diff);
    }
};

// port 17907 npc_hyjal_frost_wyrm Kalimdor/CavernsOfTime/BattleForMountHyjal/hyjal.cpp
// npc_hyjal_frost_wyrm: Frost Breath at its victim at once (3.5-4 s). DoAction: the Horde waves and retreat fly the
// fortress path (west of x 5500) or the troll camp path; the fortress path's end starts its patrol (repeating) 1 s later.
// Not kept: the chase at 25 yd.
struct PortHyjalFrostWyrm : LocalCreatureAI {
    enum : uint32_t { kFrostBreath=31688 };
    LocalHyjalDelayedMove delayed;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {scheduler.cancelAll();}
    void justEngagedWith(uint64_t) override {
        scheduler.schedule(0,[this](LocalTaskContext& c){doCastVictim(kFrostBreath);c.repeat(3500,4000);});
    }
    void doAction(int32_t action) override {
        switch(action) {
            case LocalHyjalPaths::kDataKazrogal:case LocalHyjalPaths::kDataAzgalor:case LocalHyjalPaths::kDataHordeRetreat:
                moveWaypoint(self->x<5500.f?LocalHyjalPaths::kFrostWyrmFortress:LocalHyjalPaths::kFrostWyrmTrollCamp,false);
                break;
            default:break;
        }
    }
    void pathEndReached(uint32_t path) override {
        if(path==LocalHyjalPaths::kFrostWyrmFortress)delayed.set(LocalHyjalPaths::kFrostWyrmFortressPatrol,true);
    }
    void updateAI(uint32_t diff) override {
        delayed.update(*this,diff);
        if(!updateVictim())return;
        doMeleeAttackIfReady();
        scheduler.update(diff);
    }
};

// port 17772 npc_hyjal_jaina Kalimdor/CavernsOfTime/BattleForMountHyjal/hyjal.cpp
// hyjalJainaAI: immune to Death and Decay (31258, by spell id); her reset gives back her gossip while no wave stands
// (GetData(DATA_WAVE_STATUS) 0). At the pull SAY_ATTACKED (0) and Summon Water Elementals at herself at 15-45 s (again at
// that interval). Summoned (Thrall's Horde-retreat group): no gossip, Simple Teleport, facing 1.08, Mass Teleport, SAY_TELEPORT
// (7) and the instance's DATA_HORDE_RETREAT. At her death SAY_DEATH (6) and DATA_RESET_ALLIANCE. Her path's end (the retreat
// walk): Mass Teleport, SAY_TELEPORT and DATA_ALLIANCE_RETREAT. OnGossipSelect: no gossip; with Winterchill or Anetheron not
// done the instance's DATA_RESET_WAVES then DATA_SPAWN_WAVES (the next waves), else SAY_SUCCESS (5) and the retreat walk.
// Not kept: Blizzard (31266) and Pyroblast (31263) - the generator refuses their effects; the 2.4 s wait before her
// summoned Mass Teleport (a comment in the reference, not code).
struct PortHyjalJaina : LocalCreatureAI {
    enum : uint32_t { kMassTeleport=16807, kSimpleTeleport=12980, kSummonElementals=31264, kDeathAndDecay=31258,
                      kDataHordeRetreat=12, kDataAllianceRetreat=11, kDataResetAlliance=22, kDataResetWaves=25, kDataSpawnWaves=20,
                      kBossWinterchill=0, kBossAnetheron=1 };
    enum : uint8_t { kSayAttacked=0, kSaySuccess=5, kSayDeath=6, kSayTeleport=7 };
    using LocalCreatureAI::LocalCreatureAI;
    void initializeAI() override {Impl::npcApplyImmunity(*self,6,kDeathAndDecay,true);reset();}
    void setGossip(bool on){g.npcSetFlags(*self,on?(g.npcEffectiveFlags(*self)|1u):(g.npcEffectiveFlags(*self)&~1u));}
    void reset() override {
        scheduler.cancelAll();
        if(!g.hyjalWaveStatus(self->instanceId))setGossip(true);
    }
    void justEngagedWith(uint64_t) override {
        talk(kSayAttacked);
        const uint32_t elementals=urand(15000,45000);
        scheduler.schedule(elementals,[this,elementals](LocalTaskContext& c){doCastSelf(kSummonElementals);c.repeat(elementals);});
    }
    void isSummonedBy(uint64_t) override {
        setGossip(false);
        doCastSelf(kSimpleTeleport,true);
        setFacing(1.082104f);
        doCastSelf(kMassTeleport);
        talk(kSayTeleport);
        setInstanceData(kDataHordeRetreat,0);
    }
    void justDied(uint64_t) override {talk(kSayDeath);setInstanceData(kDataResetAlliance,0);}
    void pathEndReached(uint32_t) override {
        doCastSelf(kMassTeleport);
        talk(kSayTeleport);
        setInstanceData(kDataAllianceRetreat,0);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        doMeleeAttackIfReady();
        scheduler.update(diff);
    }
    void gossipSelect(uint64_t,uint32_t,uint32_t) override {
        setGossip(false);
        if(!self->instanceId)return;
        if(bossState(kBossWinterchill)!=kLocalBossDone||bossState(kBossAnetheron)!=kLocalBossDone) {
            setInstanceData(kDataResetWaves,0);
            setInstanceData(kDataSpawnWaves,0);
        } else {
            talk(kSaySuccess);
            moveWaypoint(LocalHyjalPaths::kJainaRetreat,false);
        }
    }
};

// port 17852 npc_hyjal_thrall Kalimdor/CavernsOfTime/BattleForMountHyjal/hyjal.cpp
// hyjalThrallAI: his reset gives back his gossip while no wave stands. At the pull SAY_ATTACKED (0), Chain Lightning
// at a random unit of his threat list at 13-19 s and Feral Spirit at himself at 15-45 s (each again at its interval). At his
// death SAY_DEATH (6) and the instance's DATA_RESET_HORDE. OnGossipSelect: no gossip; with Kaz'rogal or Azgalor not done
// DATA_RESET_WAVES then DATA_SPAWN_WAVES, else SAY_SUCCESS (5) and his creature_summon_groups group 0 (the Alliance knights
// and Jaina at the Horde base; 4.1482 carried, "summonGroups": [0] - Jaina's IsSummonedBy starts the Horde retreat).
struct PortHyjalThrall : LocalCreatureAI {
    enum : uint32_t { kChainLightning=31330, kFeralSpirit=31331, kDataResetHorde=23, kDataResetWaves=25, kDataSpawnWaves=20,
                      kBossKazrogal=2, kBossAzgalor=3 };
    enum : uint8_t { kSayAttacked=0, kSaySuccess=5, kSayDeath=6 };
    using LocalCreatureAI::LocalCreatureAI;
    void setGossip(bool on){g.npcSetFlags(*self,on?(g.npcEffectiveFlags(*self)|1u):(g.npcEffectiveFlags(*self)&~1u));}
    void reset() override {
        scheduler.cancelAll();
        if(!g.hyjalWaveStatus(self->instanceId))setGossip(true);
    }
    void justEngagedWith(uint64_t) override {
        talk(kSayAttacked);
        const uint32_t lightning=urand(13000,19000),spirit=urand(15000,45000);
        scheduler.schedule(lightning,[this,lightning](LocalTaskContext& c){
                if(const uint64_t t=selectTarget(Select::Random,0))doCast(t,kChainLightning);
                c.repeat(lightning);
            })
            .schedule(spirit,[this,spirit](LocalTaskContext& c){doCastSelf(kFeralSpirit);c.repeat(spirit);});
    }
    void justDied(uint64_t) override {talk(kSayDeath);setInstanceData(kDataResetHorde,0);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        doMeleeAttackIfReady();
        scheduler.update(diff);
    }
    void gossipSelect(uint64_t,uint32_t,uint32_t) override {
        setGossip(false);
        if(!self->instanceId)return;
        if(bossState(kBossKazrogal)!=kLocalBossDone||bossState(kBossAzgalor)!=kLocalBossDone) {
            setInstanceData(kDataResetWaves,0);
            setInstanceData(kDataSpawnWaves,0);
        } else {
            talk(kSaySuccess);
            summonCreatureGroup(0); // 4.1482 Jaina and two Alliance Knights at the Horde base (Jaina's IsSummonedBy: the retreat)
        }
    }
};

// ---------------------------------------------------------------- Karazhan: the opera event
// karazhan.cpp's Barnes and bosses_opera.cpp's three plays; the instance part (instance_karazhan.cpp: the play drawn,
// the Oz death count, the stage doors and curtain, the Romulo and Julianne check) is in local_instance_ports.inc.
struct LocalKarazhanOpera {
    enum : uint32_t { kMap=532, kBossMoroes=1, kBossOpera=4, kDataOzDeathCount=13, kDataSpawnDecorations=31,
                      kEventOz=1, kEventHood=2, kEventRaj=3, kActionRelease=1, kActionScheduleRajCheck=0,
                      kDorothee=17535, kRoar=17546, kTinhead=17547, kStrawman=17543, kGrandmother=17603, kJulianne=17534,
                      kTito=17548, kCyclone=18412, kCrone=18168, kBigBadWolf=17521, kRomulo=17533, kSpotlight=19525,
                      kStageDoorLeft=184278, kStageDoorRight=184279, kCurtain=183932 };
    static constexpr uint32_t kTwoHoursMs=2u*3600u*1000u;
};
/// The Oz cast's shared helpers (bosses_opera.cpp: SummonCroneIfReady, DespawnAll) and a creature's stand state.
struct LocalOperaAI : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    LocalRealmNpc* operaCreature(uint32_t entry_){return self->instanceId?g.instanceCreature(self->mapId,self->instanceId,entry_):nullptr;}
    bool nonAttackable(){return (g.npcUnitFlags(*self)&kLocalUnitFlagNonAttackable)!=0;}
    void setImmuneToPc(bool on){setUnitFlag(kLocalUnitFlagImmuneToPc,on);}
    void setStandState(LocalRealmNpc& m,uint8_t state) {
        if(!m.npcBytes1Set){const auto* addon=localCreatureAddon(m.spawnId,m.entry);m.npcBytes1=addon?addon->standState:0u;m.npcBytes1Set=true;}
        m.npcBytes1=(m.npcBytes1&~0xFFu)|state;
    }
    /// ScriptedAI::EnterEvadeMode's reset, then the play failed unless the creature is still unattackable (not yet released);
    /// the Oz cast's DespawnAll with it.
    void evadeFailsPlay(bool despawnCast) {
        reset();
        if(nonAttackable())return;
        setBossState(LocalKarazhanOpera::kBossOpera,kLocalBossFail);
        if(despawnCast)
            for(const uint32_t e:{uint32_t(LocalKarazhanOpera::kDorothee),uint32_t(LocalKarazhanOpera::kRoar),uint32_t(LocalKarazhanOpera::kStrawman),
                                  uint32_t(LocalKarazhanOpera::kTinhead),uint32_t(LocalKarazhanOpera::kTito)})
                if(auto* m=operaCreature(e))despawnOrUnsummon(*m);
    }
    /// SummonCroneIfReady: the death count one up; the fourth Oz death brings the Crone at the stage's middle.
    void summonCroneIfReady() {
        setInstanceData(LocalKarazhanOpera::kDataOzDeathCount,kLocalBossSpecial);
        if(g.karazhanOzDeathCount(self->instanceId)!=4)return;
        if(auto* crone=summon(LocalKarazhanOpera::kCrone,-10891.96f,-1755.95f,self->z,4.64f,kLocalSummonTimedOrDead,LocalKarazhanOpera::kTwoHoursMs)) {
            if(self->targetGuid)attackStart(*crone,self->targetGuid);
            g.npcSetUnitFlags(*crone,kLocalUnitFlagNonAttackable|kLocalUnitFlagImmuneToPc,false);
        }
    }
    /// DoAction(ACTION_RELEASE): `ms` later attackable, no longer immune to characters, the zone in combat.
    void scheduleRelease(uint32_t ms) {
        scheduler.schedule(ms,[this](LocalTaskContext&){
            setUnitFlag(kLocalUnitFlagNonAttackable,false);setImmuneToPc(false);setInCombatWithZone();
        });
    }
};

// port 16812 npc_barnes EasternKingdoms/Karazhan/karazhan.cpp
// npc_barnesAI (npc_escortAI): his reset takes the instance's play (GetData(DATA_OPERA_PERFORMANCE): Oz, Red Riding
// Hood, Romulo and Julianne, drawn at the instance's creation). OnGossipHello: with Moroes done and the opera not, "I'm not
// an actor." (menu 7421) on text 8970 (8975 after a failed play), else text 8969; the option's page "Ok, I'll give it a try,
// then." (7422, text 8971) starts the event: the opera IN_PROGRESS, the Oz death count back to 0, his walk. Point 0: Tuxedo
// and the left stage door open; 4: paused, a Stage Spotlight (60 s) casting Spotlight, then the play's four lines (Oz 0-3 at
// 6 / 18 / 9 / 15 s, Hood 4-7 at 6 / 10 / 14 / 15 s, Romulo and Julianne 8-11 at 5 / 7 / 14 / 14 s) and the walk on; 8: the
// left door used again (not for Red Riding Hood); 9: the play's cast (Dorothee, Roar, Tinhead and Strawman, the
// Grandmother, or Julianne: 2 h, not attackable) and the curtain. Not kept: the GM options (another play), the stage
// decorations (DATA_SPAWN_OPERA_DECORATIONS: their objects are not spawned by default and an instance object does not respawn
// here); DoUseDoorOrButton's toggle is the door's open (point 0's door) or closed (point 8) state, the curtain's open.
struct PortBarnes : LocalEscortAI {
    enum : uint32_t { kTuxedo=32616, kSpotlightSpell=25824, kMenu1=7421, kMenu2=7422, kTextNotReady=8969, kTextIsReady=8970,
                      kTextIsReady2=8971, kTextWiped=8975 };
    struct Dialogue { uint8_t text; uint32_t timer; };
    static constexpr Dialogue kOz[4]={{0,6000},{1,18000},{2,9000},{3,15000}};
    static constexpr Dialogue kHood[4]={{4,6000},{5,10000},{6,14000},{7,15000}};
    static constexpr Dialogue kRaj[4]={{8,5000},{9,7000},{10,14000},{11,14000}};
    static constexpr float kSpawns[6][2]={{17535,-10896},{17546,-10891},{17547,-10884},{17543,-10902},{17603,-10892},{17534,-10900}};
    uint64_t spotlight=0; uint32_t talkCount=0,talkTimer=2000,eventId=0; bool performanceReady=false;
    using LocalEscortAI::LocalEscortAI;
    void reset() override {
        spotlight=0;talkCount=0;talkTimer=2000;performanceReady=false;
        eventId=g.karazhanOperaEvent(self->instanceId);
    }
    void startEvent() {
        setBossState(LocalKarazhanOpera::kBossOpera,kLocalBossInProgress);
        if(eventId==LocalKarazhanOpera::kEventOz)setInstanceData(LocalKarazhanOpera::kDataOzDeathCount,kLocalBossInProgress);
        setWalk(true);
        start(false,0,0);
    }
    void justEngagedWith(uint64_t) override {}
    void waypointReached(uint32_t point) override {
        const uint32_t inst=self->instanceId;
        switch(point) {
            case 0:
                doCastSelf(kTuxedo);
                g.instanceHandleGameObject(LocalKarazhanOpera::kMap,inst,LocalKarazhanOpera::kStageDoorLeft,true);
                break;
            case 4:
                talkCount=0;
                setEscortPaused(true);
                if(auto* s=summon(LocalKarazhanOpera::kSpotlight,self->x,self->y,self->z,0.f,kLocalSummonTimedOrDead,60000)) {
                    g.npcSetUnitFlags(*s,kLocalUnitFlagNotSelectable,true);
                    castSpellBy(*s,s->guid,kSpotlightSpell);
                    spotlight=s->guid;
                }
                break;
            case 8:
                if(eventId!=LocalKarazhanOpera::kEventHood)g.instanceHandleGameObject(LocalKarazhanOpera::kMap,inst,LocalKarazhanOpera::kStageDoorLeft,false);
                performanceReady=true;
                break;
            case 9:
                prepareEncounter();
                g.instanceHandleGameObject(LocalKarazhanOpera::kMap,inst,LocalKarazhanOpera::kCurtain,true);
                break;
            default:break;
        }
    }
    void talkLine(uint32_t count) {
        const Dialogue* d=eventId==LocalKarazhanOpera::kEventOz?kOz:eventId==LocalKarazhanOpera::kEventHood?kHood:eventId==LocalKarazhanOpera::kEventRaj?kRaj:nullptr;
        if(!d)return;
        talkTimer=d[count].timer;
        talk(d[count].text);
    }
    void prepareEncounter() {
        uint32_t index=0,count=0;
        switch(eventId){case LocalKarazhanOpera::kEventOz:index=0;count=4;break;case LocalKarazhanOpera::kEventHood:index=4;count=5;break;
            case LocalKarazhanOpera::kEventRaj:index=5;count=6;break;default:break;}
        for(;index<count;++index)
            if(auto* c=summon(uint32_t(kSpawns[index][0]),kSpawns[index][1],-1758.f,90.5f,4.738f,kLocalSummonTimedOrDead,LocalKarazhanOpera::kTwoHoursMs))
                g.npcSetUnitFlags(*c,kLocalUnitFlagNonAttackable,true);
        setInstanceData(LocalKarazhanOpera::kDataSpawnDecorations,eventId);
    }
    void updateAI(uint32_t diff) override {
        LocalEscortAI::updateAI(diff);
        if(!self||self->dead||!hasEscortState(kStatePaused))return;
        if(talkTimer<=diff) {
            if(talkCount>3) {
                if(auto* s=creatureUnit(spotlight))despawnOrUnsummon(*s);
                setEscortPaused(false);
                return;
            }
            talkLine(talkCount);
            ++talkCount;
        } else talkTimer-=diff;
    }
    bool gossipHello(uint64_t player) override {
        auto* p=playerUnit(player);if(!p)return false;
        if(self->instanceId&&bossState(LocalKarazhanOpera::kBossMoroes)==kLocalBossDone&&bossState(LocalKarazhanOpera::kBossOpera)!=kLocalBossDone) {
            sendGossipPage(*p,kMenu1,{0},bossState(LocalKarazhanOpera::kBossOpera)!=kLocalBossFail?kTextIsReady:kTextWiped,false);
            return true;
        }
        sendGossipPage(*p,kMenu1,{},kTextNotReady,false);
        return true;
    }
    void gossipSelect(uint64_t player,uint32_t menu,uint32_t) override {
        auto* p=playerUnit(player);if(!p)return;
        if(menu==kMenu1){sendGossipPage(*p,kMenu2,{0},kTextIsReady2,false);return;}
        if(menu==kMenu2){g.gossipClose(*p);startEvent();}
    }
};

// port 17535 boss_dorothee EasternKingdoms/Karazhan/bosses_opera.cpp
// boss_dorothee: no chase (SetCombatMovement(false)). Her first update says SAY_DOROTHEE_AGGRO (3) and releases the
// four (DoAction(ACTION_RELEASE): she 11.7 s later, Roar 16.67 s, Strawman 26.3 s, Tinhead 34.47 s - attackable, the zone in
// combat). At the pull Water Bolt at a random target at once (1.5 s), Scream at herself at 15 s (30 s), Tito at 41 s (Tito
// beside her, 30 s out of combat; SAY_DOROTHEE_SUMMON (1), attacking her victim, the zone in combat). Tito's death: SAY_
// DOROTHEE_TITO_DEATH (2). Her death: SAY_DOROTHEE_DEATH (0), SummonCroneIfReady, gone. Back home she goes; an evade once
// released fails the play and takes the Oz cast away. Her tasks wait while she casts (the scheduler's validator).
struct PortDorothee : LocalOperaAI {
    enum : uint32_t { kWaterbolt=31012, kScream=31013 };
    bool titoDied=false,startIntro=false;
    using LocalOperaAI::LocalOperaAI;
    void initializeAI() override {setCombatMovement(false);scheduler.setValidator([this]{return !casting();});reset();}
    void doAction(int32_t action) override {if(action==int32_t(LocalKarazhanOpera::kActionRelease))scheduleRelease(11700);}
    void reset() override {titoDied=false;startIntro=false;}
    void justEngagedWith(uint64_t) override {
        scheduler.schedule(1,[this](LocalTaskContext& c){doCastRandomTarget(kWaterbolt);c.repeat(1500);})
            .schedule(15000,[this](LocalTaskContext& c){doCastSelf(kScream);c.repeat(30000);})
            .schedule(41000,[this](LocalTaskContext&){summonTito();});
    }
    void justReachedHome() override {despawnOrUnsummon(me());}
    void summonTito() {
        if(auto* tito=summon(LocalKarazhanOpera::kTito,self->x+1.f,self->y,self->z,self->orientation,kLocalSummonTimedOutOfCombat,30000)) {
            talk(1);
            if(self->targetGuid)attackStart(*tito,self->targetGuid);
            g.smartSetInCombatWithZone(*tito,0.f,players());
            titoDied=false;
        }
    }
    void justDied(uint64_t) override {talk(0);summonCroneIfReady();despawnOrUnsummon(me());}
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {if(s.entry==LocalKarazhanOpera::kTito)talk(2);}
    void enterEvadeMode() override {evadeFailsPlay(true);}
    void updateAI(uint32_t diff) override {
        if(!startIntro) {
            talk(3);
            for(const uint32_t e:{uint32_t(LocalKarazhanOpera::kDorothee),uint32_t(LocalKarazhanOpera::kRoar),uint32_t(LocalKarazhanOpera::kStrawman),uint32_t(LocalKarazhanOpera::kTinhead)})
                if(auto* m=operaCreature(e))doActionOf(*m,int32_t(LocalKarazhanOpera::kActionRelease));
            startIntro=true;
        }
        doMeleeAttackIfReady();
        scheduler.update(diff);
    }
};

// port 17548 npc_tito EasternKingdoms/Karazhan/bosses_opera.cpp
// npc_tito: Yipping at its victim at 10 s (10 s).
struct PortTito : LocalOperaAI {
    enum : uint32_t { kYipping=31015 };
    using LocalOperaAI::LocalOperaAI;
    void justEngagedWith(uint64_t) override {scheduler.schedule(10000,[this](LocalTaskContext& c){doCastVictim(kYipping);c.repeat(10000);});}
    void updateAI(uint32_t diff) override {if(!updateVictim())return;scheduler.update(diff);doMeleeAttackIfReady();}
};

// port 17546 boss_roar EasternKingdoms/Karazhan/bosses_opera.cpp
// port 17543 boss_strawman, 17547 boss_tinhead (the same file)
// boss_roar / boss_strawman / boss_tinhead: released 16.67 / 26.3 / 34.47 s after Dorothee's first update. Roar: at the
// pull SAY_ROAR_AGGRO (0), Mangle at his victim at 5 s (5-8 s), Shred at 10 s (10-15 s), Frightened Scream at himself at 15 s
// (20-30 s). Strawman: SAY_STRAWMAN_AGGRO (0), Brain Bash at his victim at 5 s (15 s), Brain Wipe at a random target at 7 s
// (20 s). Tinhead: SAY_TINHEAD_AGGRO (0), Cleave at his victim at 5 s (5 s), from 15 s every 6 s EMOTE_RUST (3) and Rust on
// himself, eight times. Each: SAY_*_SLAY (2) at a kill, SAY_*_DEATH (1), SummonCroneIfReady and gone at his death, gone back
// home, the play failed and the Oz cast away at an evade once released; their tasks wait while they cast and run out of
// combat too (the release). Not kept: Strawman's Burning Straw at a fire spell's hit (10 %: 31075 is refused).
// port 17543 boss_strawman EasternKingdoms/Karazhan/bosses_opera.cpp
// port 17547 boss_tinhead EasternKingdoms/Karazhan/bosses_opera.cpp
struct PortOzCompanion : LocalOperaAI {
    enum : uint32_t { kMangle=31041, kShred=31042, kFrightenedScream=31013, kBrainBash=31046, kBrainWipe=31069, kCleave=31043, kRust=31086 };
    uint8_t rustCount=0;
    using LocalOperaAI::LocalOperaAI;
    void initializeAI() override {scheduler.setValidator([this]{return !casting();});reset();}
    void doAction(int32_t action) override {
        if(action!=int32_t(LocalKarazhanOpera::kActionRelease))return;
        scheduleRelease(entry==LocalKarazhanOpera::kRoar?16670u:entry==LocalKarazhanOpera::kStrawman?26300u:34470u);
    }
    void reset() override {rustCount=0;}
    void justEngagedWith(uint64_t) override {
        talk(0);
        switch(entry) {
            case LocalKarazhanOpera::kRoar:
                scheduler.schedule(5000,[this](LocalTaskContext& c){doCastVictim(kMangle);c.repeat(5000,8000);})
                    .schedule(10000,[this](LocalTaskContext& c){doCastVictim(kShred);c.repeat(10000,15000);})
                    .schedule(15000,[this](LocalTaskContext& c){doCastSelf(kFrightenedScream);c.repeat(20000,30000);});
                break;
            case LocalKarazhanOpera::kStrawman:
                scheduler.schedule(5000,[this](LocalTaskContext& c){doCastVictim(kBrainBash);c.repeat(15000);})
                    .schedule(7000,[this](LocalTaskContext& c){doCastRandomTarget(kBrainWipe);c.repeat(20000);});
                break;
            case LocalKarazhanOpera::kTinhead:
                scheduler.schedule(5000,[this](LocalTaskContext& c){doCastVictim(kCleave);c.repeat(5000);})
                    .schedule(15000,[this](LocalTaskContext& c){
                        if(rustCount<8){++rustCount;talk(3);doCastSelf(kRust);c.repeat(6000);}
                    });
                break;
            default:break;
        }
    }
    void justReachedHome() override {despawnOrUnsummon(me());}
    void enterEvadeMode() override {evadeFailsPlay(true);}
    void justDied(uint64_t) override {talk(1);summonCroneIfReady();despawnOrUnsummon(me());}
    void killedUnit(uint64_t) override {talk(2);}
    void updateAI(uint32_t diff) override {scheduler.update(diff);if(!updateVictim())return;doMeleeAttackIfReady();}
};

// port 18168 boss_crone EasternKingdoms/Karazhan/bosses_opera.cpp
// boss_crone: attackable at her reset. At the pull SAY_CRONE_AGGRO (0), the zone in combat, a Cyclone at a random
// spot within 9 yd at 22 s (22 s; 15 s, casting Cyclone Visual), Chain Lightning at her victim at 8 s (8 s). SAY_CRONE_SLAY
// (2) at a kill; back home she goes; an evade fails the play; her death says SAY_CRONE_DEATH (1) and the opera is done.
struct PortCrone : LocalOperaAI {
    enum : uint32_t { kChainLightning=32337, kCycloneVisual=32332 };
    using LocalOperaAI::LocalOperaAI;
    void reset() override {setUnitFlag(kLocalUnitFlagNonAttackable,false);}
    void justReachedHome() override {despawnOrUnsummon(me());}
    void killedUnit(uint64_t) override {talk(2);}
    void justEngagedWith(uint64_t) override {
        talk(0);
        doZoneInCombat();
        scheduler.schedule(22000,[this](LocalTaskContext& c){
                if(auto* cyclone=doSpawnCreature(LocalKarazhanOpera::kCyclone,float(urand(0,9)),float(urand(0,9)),0.f,0.f,kLocalSummonTimed,15000))
                    castSpellBy(*cyclone,cyclone->guid,kCycloneVisual,true);
                c.repeat(22000);
            })
            .schedule(8000,[this](LocalTaskContext& c){doCastVictim(kChainLightning);c.repeat(8000);});
    }
    void enterEvadeMode() override {reset();setBossState(LocalKarazhanOpera::kBossOpera,kLocalBossFail);}
    void justDied(uint64_t) override {talk(1);setBossState(LocalKarazhanOpera::kBossOpera,kLocalBossDone);}
    void updateAI(uint32_t diff) override {if(!updateVictim())return;scheduler.update(diff);doMeleeAttackIfReady();}
};

// port 18412 npc_cyclone EasternKingdoms/Karazhan/bosses_opera.cpp
// npc_cyclone: in combat, a point within 10 yd every 3-5 s (the first after 1 s). Not kept: its Knockback aura
// (32334: the generator refuses its effects).
struct PortCyclone : LocalOperaAI {
    using LocalOperaAI::LocalOperaAI;
    void reset() override {}
    void justEngagedWith(uint64_t) override {
        scheduler.schedule(1000,[this](LocalTaskContext& c){
            const float a=float(urand(0,6283))/1000.f,d=float(urand(0,1000))/100.f;
            movePoint(0,self->x+d*std::cos(a),self->y+d*std::sin(a),self->z);
            c.repeat(3000,5000);
        });
    }
    void updateAI(uint32_t diff) override {scheduler.update(diff);}
};

// port 17603 npc_grandmother EasternKingdoms/Karazhan/bosses_opera.cpp
// npc_grandmother (a CreatureScript): her gossip's three pages (menus 7441 / 7442 / 7443, texts 9009 / 9010 / 9011);
// the third's option brings the Big Bad Wolf beside her (2 h), attacking the character, and she goes.
struct PortGrandmother : LocalOperaAI {
    enum : uint32_t { kMenu1=7441, kMenu2=7442, kMenu3=7443, kText1=9009, kText2=9010, kText3=9011 };
    using LocalOperaAI::LocalOperaAI;
    bool gossipHello(uint64_t player) override {
        auto* p=playerUnit(player);if(!p)return false;
        sendGossipPage(*p,kMenu1,{0},kText1,false);
        return true;
    }
    void gossipSelect(uint64_t player,uint32_t menu,uint32_t) override {
        auto* p=playerUnit(player);if(!p)return;
        if(menu==kMenu1){sendGossipPage(*p,kMenu2,{0},kText2,false);return;}
        if(menu==kMenu2){sendGossipPage(*p,kMenu3,{0},kText3,false);return;}
        if(menu!=kMenu3)return;
        g.gossipClose(*p);
        if(auto* wolf=summon(LocalKarazhanOpera::kBigBadWolf,self->x+1.f,self->y,self->z,self->orientation,kLocalSummonTimedOrDead,LocalKarazhanOpera::kTwoHoursMs))
            attackStart(*wolf,player);
        despawnOrUnsummon(me());
    }
};

// port 17521 boss_bigbadwolf EasternKingdoms/Karazhan/bosses_opera.cpp
// boss_bigbadwolf: at the pull the left stage door used (shut), SAY_WOLF_AGGRO (0), the zone in combat; at 30 s (40 s)
// SAY_WOLF_HOOD (2) when a random character within 100 yd stands; Terrifying Howl at 25-35 s (25-35 s); Wide Swipe at his
// victim at 5 s (25-30 s). SAY_WOLF_SLAY (1) at a kill; back home he goes; an evade fails the play; his death completes the
// opera. Not kept: Little Red Riding Hood on that character (30768: the generator refuses its effects) and the character's
// Picnic Basket Smell at him (a character's cast), the death sound (9275); his tasks wait while he casts.
struct PortBigBadWolf : LocalOperaAI {
    enum : uint32_t { kTerrifyingHowl=30752, kWideSwipe=30761 };
    using LocalOperaAI::LocalOperaAI;
    void initializeAI() override {scheduler.setValidator([this]{return !casting();});reset();}
    void justEngagedWith(uint64_t) override {
        g.instanceHandleGameObject(LocalKarazhanOpera::kMap,self->instanceId,LocalKarazhanOpera::kStageDoorLeft,false);
        talk(0);
        doZoneInCombat();
        scheduler.schedule(30000,[this](LocalTaskContext& c){
                if(selectTarget(Select::Random,0,100.f,true))talk(2);
                c.repeat(40000);
            })
            .schedule(25000,35000,[this](LocalTaskContext& c){doCastAOE(kTerrifyingHowl);c.repeat(25000,35000);})
            .schedule(5000,[this](LocalTaskContext& c){doCastVictim(kWideSwipe);c.repeat(25000,30000);});
    }
    void killedUnit(uint64_t) override {talk(1);}
    void justReachedHome() override {despawnOrUnsummon(me());}
    void enterEvadeMode() override {reset();setBossState(LocalKarazhanOpera::kBossOpera,kLocalBossFail);}
    void justDied(uint64_t) override {setBossState(LocalKarazhanOpera::kBossOpera,kLocalBossDone);}
    void updateAI(uint32_t diff) override {if(!updateVictim())return;doMeleeAttackIfReady();scheduler.update(diff);}
};

// port 17534 boss_julianne EasternKingdoms/Karazhan/bosses_opera.cpp
// port 17533 boss_romulo (the same file)
// boss_julianne / boss_romulo. Julianne's reset: SAY_JULIANNE_ENTER (1) at 1 s, at 10 s SAY_JULIANNE_AGGRO (0),
// attackable, the zone in combat. Her combat: Blinding Passion at a random target at 30 s (30-45 s), Devotion at herself at
// 15 s (15-45 s), Powerful Attraction at a random target at 5 s (5-30 s), Eternal Affection at 25 s (45-60 s) on Romulo (half
// the time once he came and stands selectable) or herself. A killing blow leaves her at 1 health: the first drinks the poison
// (Drink Poison at herself); its hit: SAY_JULIANNE_DEATH01 (2), her combat cancelled, 2.5 s later she pretends to die
// (PretendToDie: no combat, no auras, not selectable, passive, lying) and 10 s later Romulo comes (2 h, the zone in combat).
// Romulo: SAY_ROMULO_AGGRO (0) and his combat - his target from Julianne's victim, Backward Lunge at 15 s (15-30 s) at a
// random character within 100 yd not his victim and behind him (once none stands, the task ends), Daring at himself at 20 s
// (20-40 s), Deadly Swathe at a random target at 25 s (15-25 s), Poison Thrust at his victim at 10 s (10-20 s). His first
// killing blow: SAY_ROMULO_DEATH (1), he pretends to die and 3 s later rises (Resurrect: selectable, aggressive, full
// health, standing, Resurrection visual, his combat again) and raises her (DoAction(ACTION_DO_RESURRECT)). Both standing,
// either one's killing blow makes it pretend to die (Romulo says SAY_ROMULO_DEATH2, 2) and the instance checks 10 s later:
// both lying, both die. Their deaths say SAY_JULIANNE_DEATH02 (3) / SAY_ROMULO_DEATH (1) and complete the opera; slays
// SAY_JULIANNE_SLAY (5) / SAY_ROMULO_SLAY (4); back home Romulo takes both away; an evade fails the play (Julianne's only
// once released, and she goes). Not kept: Undying Love (30951 is refused; the reference does not cast it either).
// port 17533 boss_romulo EasternKingdoms/Karazhan/bosses_opera.cpp
struct PortOperaLover : LocalOperaAI {
    enum : uint32_t { kBlindingPassion=30890, kDevotion=30887, kEternalAffection=30878, kPowerfulAttraction=30889, kDrinkPoison=30907,
                      kBackwardLunge=30815, kDaring=30841, kDeadlySwathe=30817, kPoisonThrust=30822, kResVisual=24171 };
    enum : int32_t { kActionFakingDeath=2, kActionCombatSchedule=3, kActionDoResurrect=4, kActionRessRomulo=5, kActionCancelCombat=6 };
    enum : uint8_t { kPhaseJulianne=0, kPhaseRomulo=1, kPhaseBoth=2, kGroupCombat=1, kGroupRp=2 };
    uint8_t phase=kPhaseJulianne; bool fakingDeath=false,summonedRomulo=false;
    uint32_t delayedMs=0; uint8_t delayedWhat=0; // me->m_Events: 1 Romulo's rise (3 s), 2 Julianne's ACTION_RESS_ROMULO (1 s)
    using LocalOperaAI::LocalOperaAI;
    bool julianne() const {return entry==LocalKarazhanOpera::kJulianne;}
    void reset() override {
        if(!julianne()){phase=kPhaseRomulo;fakingDeath=false;return;}
        phase=kPhaseJulianne;
        if(fakingDeath){resurrect(me());fakingDeath=false;}
        summonedRomulo=false;
        setImmuneToPc(true);
        scheduler.schedule(1000,[this](LocalTaskContext&){talk(1);})
            .schedule(10000,[this](LocalTaskContext&){
                talk(0);setUnitFlag(kLocalUnitFlagNonAttackable,false);setImmuneToPc(false);setInCombatWithZone();
            });
    }
    /// PretendToDie.
    void pretendToDie(LocalRealmNpc& m) {
        doActionOf(m,kActionCancelCombat);
        if(m.npcCastingSpellId)g.npcCancelChannelOrCast(m);
        g.npcClearBuffs(m);
        g.npcSetUnitFlags(m,kLocalUnitFlagNotSelectable,true);
        m.npcReactState=0;
        g.npcMoveIdle(m);
        setStandState(m,7); // UNIT_STAND_STATE_DEAD
    }
    /// Resurrect.
    void resurrect(LocalRealmNpc& m) {
        g.npcSetUnitFlags(m,kLocalUnitFlagNotSelectable,false);
        m.npcReactState=2;
        m.health=m.maxHealth;
        setStandState(m,0);
        castSpellBy(m,m.guid,kResVisual,true);
        doActionOf(m,kActionCombatSchedule);
    }
    LocalRealmNpc* partner(){return operaCreature(julianne()?LocalKarazhanOpera::kRomulo:LocalKarazhanOpera::kJulianne);}
    void doAction(int32_t action) override {
        switch(action) {
            case kActionFakingDeath:fakingDeath=false;break;
            case kActionCombatSchedule:scheduleCombat();break;
            case kActionRessRomulo:if(julianne()){delayedMs=1000;delayedWhat=2;}break;
            case kActionDoResurrect:if(julianne()){phase=kPhaseBoth;fakingDeath=false;resurrect(me());}break;
            case kActionCancelCombat:scheduler.cancelGroup(kGroupCombat);break;
            default:break;
        }
    }
    void scheduleCombat() {
        if(julianne()) {
            scheduler.scheduleGroup(30000,kGroupCombat,[this](LocalTaskContext& c){doCastRandomTarget(kBlindingPassion);c.repeat(30000,45000);})
                .scheduleGroup(15000,kGroupCombat,[this](LocalTaskContext& c){doCastSelf(kDevotion);c.repeat(15000,45000);})
                .scheduleGroup(5000,kGroupCombat,[this](LocalTaskContext& c){doCastRandomTarget(kPowerfulAttraction);c.repeat(5000,30000);})
                .scheduleGroup(25000,kGroupCombat,[this](LocalTaskContext& c){
                    if(urand(0,1)&&summonedRomulo) {
                        if(auto* romulo=partner();romulo&&!(g.npcUnitFlags(*romulo)&kLocalUnitFlagNotSelectable))doCast(romulo->guid,kEternalAffection);
                    } else doCast(guid,kEternalAffection);
                    c.repeat(45000,60000);
                });
            return;
        }
        if(auto* j=partner();j&&j->targetGuid){addThreat(j->targetGuid,1);attackStart(me(),j->targetGuid);}
        scheduler.scheduleGroup(15000,kGroupCombat,[this](LocalTaskContext& c){
                if(const uint64_t t=selectTarget(Select::Random,0,100.f,true,false)) {
                    float x,y,z;unitPosition(t,x,y,z);
                    float diff=std::atan2(y-self->y,x-self->x)-self->orientation;
                    while(diff>3.14159265f)diff-=6.2831853f;
                    while(diff<-3.14159265f)diff+=6.2831853f;
                    if(std::abs(diff)>3.14159265f/2){doCast(t,kBackwardLunge);c.repeat(15000,30000);} // !HasInArc(M_PI)
                }
            })
            .scheduleGroup(20000,kGroupCombat,[this](LocalTaskContext& c){doCastSelf(kDaring);c.repeat(20000,40000);})
            .scheduleGroup(25000,kGroupCombat,[this](LocalTaskContext& c){doCastRandomTarget(kDeadlySwathe);c.repeat(15000,25000);})
            .scheduleGroup(10000,kGroupCombat,[this](LocalTaskContext& c){doCastVictim(kPoisonThrust);c.repeat(10000,20000);});
    }
    void justEngagedWith(uint64_t) override {if(!julianne())talk(0);scheduleCombat();}
    void justReachedHome() override {
        despawnOrUnsummon(me());
        if(!julianne())if(auto* j=partner())despawnOrUnsummon(*j);
    }
    void spellHitTarget(uint64_t target,uint32_t spell) override {
        if(!julianne()||target!=guid||spell!=kDrinkPoison)return;
        talk(2);
        scheduler.cancelGroup(kGroupCombat);
        scheduler.scheduleGroup(2500,kGroupRp,[this](LocalTaskContext& c){
            pretendToDie(me());
            phase=kPhaseRomulo;
            c.scheduleGroup(10000,kGroupRp,[this](LocalTaskContext&){
                if(auto* romulo=summon(LocalKarazhanOpera::kRomulo,-10900.f,-1758.f,self->z,0.f,kLocalSummonTimedOrDead,LocalKarazhanOpera::kTwoHoursMs))
                    g.smartSetInCombatWithZone(*romulo,0.f,players());
                summonedRomulo=true;
            });
        });
    }
    void damageTaken(uint64_t,uint32_t& damage) override {
        if(damage<self->health)return;
        damage=self->health?self->health-1:0;
        if(julianne()) {
            if(phase==kPhaseJulianne) {
                self->targetGuid=0;
                if(fakingDeath)return;
                interruptNonMeleeSpells();
                doCastSelf(kDrinkPoison);
                g.npcMoveIdle(*self);
                fakingDeath=true;
                return;
            }
            if(phase==kPhaseBoth&&!fakingDeath){pretendToDie(me());fakingDeath=true;g.karazhanScheduleRajCheck(self->instanceId);}
            return;
        }
        if(phase==kPhaseRomulo) {
            talk(1);
            pretendToDie(me());
            fakingDeath=true;
            phase=kPhaseBoth;
            delayedMs=3000;delayedWhat=1;
        }
        if(phase==kPhaseBoth&&!fakingDeath){talk(2);pretendToDie(me());g.karazhanScheduleRajCheck(self->instanceId);fakingDeath=true;}
    }
    void enterEvadeMode() override {
        reset();
        if(julianne()) {
            if(nonAttackable())return;
            despawnOrUnsummon(me());
        }
        setBossState(LocalKarazhanOpera::kBossOpera,kLocalBossFail);
    }
    void justDied(uint64_t) override {talk(julianne()?3:1);setBossState(LocalKarazhanOpera::kBossOpera,kLocalBossDone);}
    void killedUnit(uint64_t victim) override {if(victim!=guid)talk(julianne()?5:4);}
    void updateAI(uint32_t diff) override {
        if(delayedMs) {
            if(delayedMs>diff)delayedMs-=diff;
            else {
                delayedMs=0;
                if(delayedWhat==1){resurrect(me());fakingDeath=false;if(auto* j=partner())doActionOf(*j,kActionDoResurrect);}
                else if(delayedWhat==2)if(auto* romulo=partner()){talk(4);resurrect(*romulo);doActionOf(*romulo,kActionFakingDeath);talkOf(*romulo,3);}
            }
        }
        scheduler.update(diff);
        if(!updateVictim())return;
        if(!fakingDeath)doMeleeAttackIfReady();
    }
};
