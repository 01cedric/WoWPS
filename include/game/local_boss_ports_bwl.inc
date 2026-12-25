// package 16: Blackwing Lair's last encounter (EasternKingdoms/BlackrockMountain/BlackwingLair/boss_nefarian.cpp,
// AzerothCore 4e80596) - Lord Victor Nefarius' event and Nefarian.

struct bwl { // a struct: these ports sit inside Impl
static constexpr uint32_t kBossNefarian=7;                   // DATA_NEFARIAN
static constexpr uint32_t kDataLeftTunnel=15,kDataRightTunnel=16; // DATA_NEFARIAN_LEFT_TUNNEL / _RIGHT_TUNNEL
static constexpr uint32_t kNefarian=11583,kBoneConstruct=14605,kChromaticDrakonid=14302;
static constexpr uint32_t kMaxDrakonidKilled=42;             // MAX_DRAKONID_KILLED
// npc_drakonid_spawner's NPC_*_SPAWNER -> the drakonid its SPELL_SPAWN_*_DRAKONID summons (spawnerSpells, Spell.dbc 22654-22658).
static uint32_t drakonidOf(uint32_t spawner) {
    switch(spawner){case 14307:return 14265;case 14312:return 14261;case 14311:return 14263;case 14310:return 14262;case 14309:return 14264;default:return 0;}
}
static constexpr float kSpawner[2][4]={{-7599.32f,-1191.72f,475.545f,3.05f},{-7526.27f,-1135.04f,473.445f,5.76f}}; // spawnerPositions
static constexpr float kNefarianSpawn[4]={-7348.849f,-1495.134f,552.5152f,1.798f};                              // NefarianSpawn
static constexpr uint32_t kNefarianPath=11583;                                                                 // NEFARIAN_PATH
};

// port 10162 boss_victor_nefarius EasternKingdoms/BlackrockMountain/BlackwingLair/boss_nefarian.cpp
// Lord Victor Nefarius in Blackwing Lair (map 469). The two tunnels' drakonid colours are rolled once (two of the five
// spawners, never the same) and kept in the instance (DATA_NEFARIAN_LEFT_TUNNEL / _RIGHT_TUNNEL). Reset: friendly, gossip,
// selectable, sitting, Nefarian's Barrier off. His gossip (menu 21332 option 0, not once Nefarian is DONE): SAY_GAMESBEGIN_1,
// black dragonflight faction, no gossip, standing, not selectable and immune to characters; 4 s later the event: engaged,
// SAY_GAMESBEGIN_2, Nefarian's Barrier, no combat movement, attacking a random character; Shadow Bolt at a random character at
// 3 s (2-4 s), Shadow Bolt Volley at 13-15 s (19-25 s), Fear at a random character within 40 yd at 10-20 s (10-20 s), Silence at
// 20-25 s (14-23 s), Shadow Command at 30-35 s (24-30 s), and the two drakonid spawners at 10 s. The 42nd drakonid killed:
// Nefarian is summoned at his spawn point and flies his path, the spawners stop, Nefarius roots himself and is no longer seen.
// Nefarian's death: the spawners' drakonids despawn, Nefarius dies and Nefarian is DONE.
// Deviations:
//  * The spawners (npc_drakonid_spawner 14307 / 14309-14312) are carried by Nefarius himself: every 5 s (Spawn Drakonid Gen
//    22653's period, spell_spawn_drakonid) a drakonid of each tunnel's colour at its spawner position, and one Chromatic
//    Drakonid at each at 10-60 s (SPELL_SPAWN_CHROMATIC_DRAKONID); the spawn spells 22653-22658 / 22680 are refused summons.
//    The drakonids are put in combat with the zone.
//  * A dead drakonid's corpse is not turned into Drakonid Bones (23363 is refused): its spot is kept for Nefarian's Raise Drakonid.
//  * Shadowblink 22664 (a spell script choosing one of nine blink spots near a random character) is not cast.
struct PortVictorNefariusBwl : LocalBossAI {
    enum : uint32_t { kShadowBolt=22677,kShadowBoltVolley=22665,kSilence=22666,kShadowCommand=22667,kFear=22678,kBarrier=22663,kRootSelf=17507,
                      kGossipMenu=21332,kFactionBlackDragonflight=103,
                      evStart=1,evShadowBolt=2,evVolley=3,evFear=4,evSilence=5,evMindControl=6,evSpawnAdds=7 };
    enum : uint8_t { kSayGamesBegin1=12,kSayGamesBegin2=13 };
    uint32_t killed=0,leftTunnel=0,rightTunnel=0,spawnMs=0,chromaticMs[2]={0,0};
    bool spawning=false,nefarianOut=false;
    std::vector<std::array<float,4>> corpses; // the dead drakonids' spots (Raise Drakonid's bones)
    using LocalBossAI::LocalBossAI;
    void rollTunnels() {
        leftTunnel=instanceData(bwl::kDataLeftTunnel);rightTunnel=instanceData(bwl::kDataRightTunnel);
        if(leftTunnel&&rightTunnel)return;
        std::vector<uint32_t> s={14307,14312,14311,14310,14309};
        std::shuffle(s.begin(),s.end(),std::mt19937(urand(0,1u<<30)));
        rightTunnel=s[0];leftTunnel=s[1];
        setInstanceData(bwl::kDataLeftTunnel,leftTunnel);setInstanceData(bwl::kDataRightTunnel,rightTunnel);
    }
    void reset() override {
        rollTunnels();
        killed=0;spawning=false;spawnMs=0;chromaticMs[0]=chromaticMs[1]=0;
        if(auto* nef=findNearestCreature(bwl::kNefarian,1000.f,true)) {
            if(nef->patrolPathId==bwl::kNefarianPath&&!nef->patrolDone)despawnOrUnsummon(*nef); // still on his intro path (WAYPOINT_MOTION_TYPE)
        } else {
            LocalBossAI::reset();corpses.clear();nefarianOut=false;
        }
        setVisible(true);setNpcFlags(1);setFaction(35);
        removeAurasDueToSpell(kBarrier);removeAurasDueToSpell(kRootSelf);
        setUnitFlag(kLocalUnitFlagNotSelectable,false);setUnitFlag(kLocalUnitFlagImmuneToPc,false);
    }
    void justReachedHome() override {reset();}
    void gossipSelect(uint64_t player,uint32_t menu,uint32_t option) override {
        auto* p=playerUnit(player);if(!p||menu!=kGossipMenu||option!=0)return;
        if(bossState(bwl::kBossNefarian)==3)return; // DONE
        g.gossipClose(*p);
        talk(kSayGamesBegin1);events.schedule(evStart,4000);
        setFaction(kFactionBlackDragonflight);setNpcFlags(0);
        setUnitFlag(kLocalUnitFlagNotSelectable,true);setUnitFlag(kLocalUnitFlagImmuneToPc,true);
    }
    void beginEvent() {
        _justEngagedWith();
        talk(kSayGamesBegin2);
        doCastSelf(kBarrier,true);setCombatMovement(false);setUnitFlag(kLocalUnitFlagImmuneToPc,false);
        doZoneInCombat();if(const uint64_t t=selectTarget(Select::Random,0,200.f,true))attackStart(me(),t);
        events.schedule(evShadowBolt,3000);events.schedule(evVolley,urand(13000,15000));events.schedule(evFear,urand(10000,20000));
        events.schedule(evSilence,urand(20000,25000));events.schedule(evMindControl,urand(30000,35000));events.schedule(evSpawnAdds,10000);
    }
    void spawnDrakonid(int side,uint32_t entry_) {
        const auto& s=bwl::kSpawner[side];
        if(auto* d=summon(entry_,s[0],s[1],s[2],s[3],kLocalSummonTimedOrCorpse,600000))doZoneInCombat(d);
    }
    void summonedCreatureDies(LocalRealmNpc& m,uint64_t killer) override {
        if(m.entry==bwl::kNefarian) {
            despawnSummons();
            setBossState(bwl::kBossNefarian,3);
            g.npcKillSelf(me(),players());
            return;
        }
        if(m.entry==bwl::kBoneConstruct)return;
        corpses.push_back({m.x,m.y,m.z,m.orientation});
        if(++killed!=bwl::kMaxDrakonidKilled)return;
        if(auto* nef=summon(bwl::kNefarian,bwl::kNefarianSpawn[0],bwl::kNefarianSpawn[1],bwl::kNefarianSpawn[2],bwl::kNefarianSpawn[3],kLocalSummonManual,0)) {
            nefarianOut=true;setDataOn(*nef,1,1); // his intro path (boss_nefarian below)
        }
        events.reset();spawning=false;
        doCastSelf(kRootSelf,true);setVisible(false);
    }
    /// boss_nefarian's Raise Drakonid (23362 on the Drakonid Bones): the kept corpse spots.
    std::vector<std::array<float,4>> takeCorpses(){return std::exchange(corpses,{});}
    void doAction(int32_t action) override {
        if(action==0){removeAurasDueToSpell(kRootSelf);despawnSummons();corpses.clear();nefarianOut=false;} // ACTION_RESET
    }
    void justDied(uint64_t killer) override {LocalBossAI::justDied(killer);setBossState(bwl::kBossNefarian,3);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim()) {
            events.update(diff);
            while(const uint32_t id=events.execute())if(id==evStart)beginEvent();
            return;
        }
        if(nefarianOut)return;
        if(spawning) {
            if(spawnMs<=diff){spawnMs+=5000;spawnDrakonid(0,bwl::drakonidOf(leftTunnel));spawnDrakonid(1,bwl::drakonidOf(rightTunnel));}
            spawnMs-=std::min(spawnMs,diff);
            for(int s=0;s<2;++s)if(chromaticMs[s]) {
                if(chromaticMs[s]<=diff){chromaticMs[s]=0;spawnDrakonid(s,bwl::kChromaticDrakonid);}
                else chromaticMs[s]-=diff;
            }
        }
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evShadowBolt:doCastRandomTarget(kShadowBolt,0,150.f);events.schedule(evShadowBolt,urand(2000,4000));break;
                case evVolley:doCastAOE(kShadowBoltVolley);events.schedule(evVolley,urand(19000,25000));break;
                case evFear:doCastRandomTarget(kFear,0,40.f);events.schedule(evFear,urand(10000,20000));break;
                case evSilence:doCastRandomTarget(kSilence,0,150.f);events.schedule(evSilence,urand(14000,23000));break;
                case evMindControl:doCastRandomTarget(kShadowCommand,0,40.f);events.schedule(evMindControl,urand(24000,30000));break;
                case evSpawnAdds:spawning=true;spawnMs=5000;chromaticMs[0]=urand(10000,60000);chromaticMs[1]=urand(10000,60000);break;
                default:break;
            }
            if(casting())return;
        }
    }
};

// port 11583 boss_nefarian EasternKingdoms/BlackrockMountain/BlackwingLair/boss_nefarian.cpp
// Nefarian. Summoned by Lord Victor Nefarius at the 42nd drakonid: passive, not selectable, flying his path 11583;
// at its node 4 SAY_INTRO, at node 6 SAY_SHADOWFLAME; at its end he lands, becomes selectable and aggressive, joins the zone's
// combat and fights: Shadow Flame at his victim at 12 s (12 s), Bellowing Roar at 25-35 s (25-35 s), Veil of Shadow at 25-35 s
// (25-35 s), Cleave at 7 s (7 s), Tail Lash at 10 s (10 s), a class call at 30-35 s (30-35 s: one class among the characters
// on his threat list, each class once until all are used). At 20 % Raise Drakonid with SAY_RAISE_SKELETONS, at 5 % SAY_XHEALTH.
// One kill in five SAY_SLAY; his death SAY_DEATH. A reset after his landing resets Nefarius (ACTION_RESET) and despawns him.
// Deviations:
//  * Shadow Flame's opening cast (22992, an area dummy) is refused, and SAY_SHADOWFLAME (creature_text type 6) is not
//    installable: node 6 does nothing visible.
//  * Raise Drakonid (23362, activating the Drakonid Bones 179804 that 23363 never placed) is carried as a Bone Construct
//    (14605) summoned at each drakonid's death spot Nefarius kept.
//  * The class calls' spells (23397-23436, 49576: their spell scripts and auras) are refused: only the class's line is said.
struct PortNefarian : LocalBossAI {
    enum : uint32_t { kShadowFlame=22539,kBellowingRoar=22686,kVeilOfShadow=22687,kCleave=20691,kTailLash=23364,
                      evShadowFlame=1,evFear=2,evVeil=3,evCleave=4,evTailLash=5,evClassCall=6 };
    enum : uint8_t { kSayIntro=0,kSayRaiseSkeletons=1,kSaySlay=2,kSayDeath=3,kSayXHealth=14,kSayShadowFlame=15 };
    bool introDone=false,onPath=false;std::set<uint8_t> classesPresent;
    using LocalBossAI::LocalBossAI;
    PortVictorNefariusBwl* victor() {
        auto* v=findNearestCreature(10162,200.f,true);if(!v)return nullptr;
        return dynamic_cast<PortVictorNefariusBwl*>(g.creatureAI(*v));
    }
    void reset() override {
        setReactState(0);setUnitFlag(kLocalUnitFlagNotSelectable,true);
        if(introDone) {
            LocalBossAI::reset();
            if(auto* v=findNearestCreature(10162,200.f,true))doActionOf(*v,0);
            despawnOrUnsummon(me());
            return;
        }
        classesPresent.clear();
        scheduleHealthCheck({20},[this]{raiseDrakonids();talk(kSayRaiseSkeletons);});
        scheduleHealthCheck({5},[this]{talk(kSayXHealth);});
    }
    void raiseDrakonids() {
        auto* v=victor();if(!v)return;
        for(const auto& c:v->takeCorpses())if(auto* b=summon(bwl::kBoneConstruct,c[0],c[1],c[2],c[3],kLocalSummonTimedOrCorpse,600000))doZoneInCombat(b);
    }
    void setData(uint32_t type,uint32_t data) override {if(type==1&&data==1&&!onPath){onPath=true;moveWaypoint(bwl::kNefarianPath,false);}}
    void justEngagedWith(uint64_t /*who*/) override {}
    void justDied(uint64_t killer) override {LocalBossAI::justDied(killer);talk(kSayDeath);}
    void killedUnit(uint64_t victim) override {if(urand(0,4)==0)talk(kSaySlay,victim);}
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionWaypoint)return;
        if(id==4)talk(kSayIntro);
        if(id==6)talk(kSayShadowFlame);
    }
    void pathEndReached(uint32_t /*pathId*/) override {
        setUnitFlag(kLocalUnitFlagNotSelectable,false);setHomeHere();
        setReactState(2);doZoneInCombat();
        events.schedule(evShadowFlame,12000);events.schedule(evFear,urand(25000,35000));events.schedule(evVeil,urand(25000,35000));
        events.schedule(evCleave,7000);events.schedule(evTailLash,10000);events.schedule(evClassCall,urand(30000,35000));
        introDone=true;
    }
    void classCall() {
        if(classesPresent.empty())for(const auto& e:self->threat)if(auto* p=playerUnit(e.guid))classesPresent.insert(p->classId);
        if(classesPresent.empty())return;
        auto it=classesPresent.begin();std::advance(it,urand(0,uint32_t(classesPresent.size()-1)));
        const uint8_t cls=*it;classesPresent.erase(it);
        bool present=false;for(const auto& e:self->threat)if(auto* p=playerUnit(e.guid);p&&p->classId==cls)present=true;
        if(!present)return;
        // SAY_WARRIOR 5, SAY_PALADIN 8, SAY_HUNTER 11, SAY_ROGUE 12, SAY_PRIEST 7, SAY_DEATH_KNIGHT 13, SAY_SHAMAN 9, SAY_MAGE 4,
        // SAY_WARLOCK 10, SAY_DRUID 6 (class ids 1-9, 11)
        static constexpr uint8_t kSay[12]={0,5,8,11,12,7,13,9,4,10,0,6};
        if(cls<12&&kSay[cls])talk(kSay[cls]);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evShadowFlame:doCastVictim(kShadowFlame);events.schedule(evShadowFlame,12000);break;
                case evFear:doCastVictim(kBellowingRoar);events.schedule(evFear,urand(25000,35000));break;
                case evVeil:doCastVictim(kVeilOfShadow);events.schedule(evVeil,urand(25000,35000));break;
                case evCleave:doCastVictim(kCleave);events.schedule(evCleave,7000);break;
                case evTailLash:doCastAOE(kTailLash);events.schedule(evTailLash,10000);break;
                case evClassCall:classCall();events.schedule(evClassCall,urand(30000,35000));break;
                default:break;
            }
            if(casting())return;
        }
        doMeleeAttackIfReady();
    }
};
