// the Classic 5-man dungeons' remaining boss and event scripts (included right after local_creature_ports.inc;
// makeCreatureAI dispatches them). Each port follows its pinned reference method by method; deviations are noted.

// port 9039 boss_doomrel EasternKingdoms/BlackrockMountain/BlackrockDepths/boss_tomb_of_seven.cpp
// The Tomb of the Seven's start (the gossip's SetData(TYPE_TOMB_OF_SEVEN, IN_PROGRESS)); the instance's event itself is
// brdTomb* in local_instance_ports.inc. Summon Voidwalkers (15092: a SUMMON of the Doomrel Voidwalker at the caster and the
// triggered 15093's at its front left) is summoned by the port: the generator refuses the spell's summon shape.
struct PortDoomrel : LocalCreatureAI {
    enum : uint32_t { kShadowBoltVolley=15245, kImmolate=12742, kCurseOfWeakness=12493, kDemonArmor=13787, kVoidwalker=8996,
        kGossipContinue=1950, kTypeTombOfSeven=4, kFactionFriendly=35,
        evVolley=1, evImmolate, evCurse, evDemonArmor, evVoidwalkers };
    bool voidwalkers=false;
    using LocalCreatureAI::LocalCreatureAI;
    void gossipSelect(uint64_t player,uint32_t menu,uint32_t option) override {
        if(menu!=kGossipContinue||option!=0)return;
        if(auto* p=playerUnit(player))g.gossipClose(*p);
        setNpcFlags(g.npcEffectiveFlags(me())&~1u); // RemoveNpcFlag(UNIT_NPC_FLAG_GOSSIP)
        setInstanceData(kTypeTombOfSeven,kLocalBossInProgress);
        talk(0);
    }
    void reset() override {
        voidwalkers=false;
        setFaction(kFactionFriendly);
        setUnitFlag(kLocalUnitFlagImmuneToPc,true);
        setNpcFlags(instanceData(kTypeTombOfSeven)==kLocalBossDone?0u:1u); // ReplaceAllNpcFlags(NONE / GOSSIP)
    }
    void justEngagedWith(uint64_t) override {
        events.schedule(evVolley,10000);events.schedule(evImmolate,18000);events.schedule(evCurse,5000);
        events.schedule(evDemonArmor,16000);events.schedule(evVoidwalkers,1000);
    }
    /// The reference's EnterEvadeMode: auras and threat cleared, home - no Reset (the faction stays).
    void enterEvadeMode() override {removeAllAuras();}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        switch(events.execute()) {
            case evVolley:doCastVictim(kShadowBoltVolley);events.schedule(evVolley,12000);break;
            case evImmolate:
                if(const uint64_t t=selectTarget(Select::Random,0,100.f,true)){castSpell(t,kImmolate);events.schedule(evImmolate,25000);}
                events.schedule(evImmolate,1000); // the reference schedules the retry too
                break;
            case evCurse:doCastVictim(kCurseOfWeakness);events.schedule(evCurse,45000);break;
            case evDemonArmor:doCastSelf(kDemonArmor);events.schedule(evDemonArmor,300000);break;
            case evVoidwalkers:
                if(!voidwalkers&&healthBelowPct(51)) {
                    const float o=me().orientation;
                    for(const float a:{0.f,float(M_PI)/4.f})
                        if(auto* v=summon(kVoidwalker,me().x+2.f*std::cos(o+a),me().y+2.f*std::sin(o+a),me().z,o,kLocalSummonTimedOutOfCombat,15000))
                            attackStart(*v,victim());
                    voidwalkers=true;
                }
                events.schedule(evVoidwalkers,1000);
                break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// port 10436 boss_baroness_anastari EasternKingdoms/Stratholme/boss_baroness_anastari.cpp
// Possess (17244 MOD_CHARM on a character) and Possessed (17246) are not carried: the realm does not charm characters, so the
// possession phase (and the invisibility 17250 that goes with it) does not happen.
struct PortBaronessAnastari : LocalCreatureAI {
    enum : uint32_t { kBansheeWail=16565, kBansheeCurse=16867, kSilence=18327, kTypeZiggurat1=1 };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {scheduler.cancelAll();scheduler.setValidator([this]{return !casting();});}
    void justEngagedWith(uint64_t) override {
        scheduler.schedule(1000,[this](LocalTaskContext& c){doCastVictim(kBansheeWail);c.repeat(4000);})
                 .schedule(11000,[this](LocalTaskContext& c){doCastVictim(kBansheeCurse);c.repeat(18000);})
                 .schedule(13000,[this](LocalTaskContext& c){doCastVictim(kSilence);c.repeat(13000);});
    }
    void justDied(uint64_t) override {setInstanceData(kTypeZiggurat1,kLocalBossInProgress);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        scheduler.update(diff);
        doMeleeAttackIfReady();
    }
};

// port 7850 npc_kernobee EasternKingdoms/Gnomeregan/instance_gnomeregan.cpp
// A Fine Mess: Kernobee follows the character who took the quest; within 5 yd of the exit the group's quest completes.
struct PortKernobee : LocalCreatureAI {
    enum : uint32_t { kQuestAFineMess=2904 };
    static constexpr float kPetFollowDist=2.f;
    uint32_t checkTimer=0;uint64_t playerGuid=0;
    using LocalCreatureAI::LocalCreatureAI;
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest!=kQuestAFineMess)return;
        playerGuid=player; // SetStandState(STAND) is presentation
        moveFollow(player,kPetFollowDist,float(M_PI));
    }
    void updateAI(uint32_t diff) override { // PassiveAI: no combat
        checkTimer+=diff;
        if(checkTimer<2000)return;
        checkTimer=0;
        if(distance2(me().x,me().y,me().z,-332.2f,-2.8f,-152.8f)<5.f*5.f) {
            if(playerUnit(playerGuid))groupEventHappens(playerGuid,kQuestAFineMess);
            me().npcDespawnPending=true;me().npcDespawnDelayMs=1000;
        }
    }
};

// port 10472 npc_scholomance_occultist EasternKingdoms/Scholomance/instance_scholomance.cpp
// Below 30 % the occultist becomes the Dark Shade (UpdateEntry 11284); it takes its caster entry back at home.
struct PortScholomanceOccultist : LocalCreatureAI {
    enum : uint32_t { kCasterEntry=10472, kDarkShadeEntry=11284, kBoneArmor=16431, kCounterspell=15122, kDrainMana=17243,
        kShadowBoltVolley=17228 };
    using LocalCreatureAI::LocalCreatureAI;
    /// SelectUnitCasting: the first unit of the threat list with a cast running.
    uint64_t unitCasting() {
        for(const auto& e:me().threat)if(e.guid)if(auto* p=playerUnit(e.guid);p&&p->castingSpellId)return p->guid;
        return 0;
    }
    void justReachedHome() override {
        events.reset();
        if(me().entry!=kCasterEntry){updateEntry(kCasterEntry);me().smartScriptEntry=0;}
    }
    void justEngagedWith(uint64_t) override {
        events.reset();
        events.reschedule(1,urand(1000,7000));events.reschedule(2,400);events.reschedule(3,urand(6000,15000));
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(healthBelowPct(30)&&me().entry!=kDarkShadeEntry) {
            events.reset();interruptNonMeleeSpells();
            updateEntry(kDarkShadeEntry);
            events.reschedule(4,urand(2000,10000));
        }
        if(casting())return;
        switch(events.execute()) {
            case 1:castSpell(guid,kBoneArmor);events.repeat(60000);break;
            case 2:
                if(const uint64_t t=unitCasting()){castSpell(t,kCounterspell);events.repeat(urand(10000,20000));}
                else events.repeat(400);
                break;
            case 3: {
                // SelectTarget(Random, 0, PowerUsersSelector(me, POWER_MANA, 20 yd, false)).
                std::vector<uint64_t> users;
                for(const auto& e:me().threat)if(e.guid)if(auto* p=playerUnit(e.guid);p&&p->resourceType==LocalResourceType::Mana&&p->maxMana&&withinDist(p->guid,20.f))users.push_back(p->guid);
                if(!users.empty())castSpell(users[g.meleeRoll(uint32_t(users.size()-1))],kDrainMana);
                events.repeat(urand(13000,20000));
                break;
            }
            case 4:castSpell(victim(),kShadowBoltVolley,true);events.repeat(urand(11000,17000));break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// port 8516 npc_belnistrasz Kalimdor/RazorfenDowns/razorfen_downs.cpp
// Extinguishing the Idol: the escort path to the idol, eight waves from the Idol Room Spawner's spots over four minutes,
// then the brazier and the quest for the characters within 50 yd. The spawner (npc_idol_room_spawner, a 4 s trigger) is
// carried by the port: its waves are summoned at the chosen spot directly. Deleting the idol's fire objects is not modelled.
struct PortBelnistrasz : LocalCreatureAI {
    enum : uint32_t { evChannel=1, evIdolRoomSpawner, evProgress, evComplete, evFireball, evFrostNova,
        kPathEscort=871710, kPointReachIdol=18, kQuestExtinguishingTheIdol=3525,
        kArcaneIntellect=13326, kFireball=9053, kFrostNova=11831, kIdolShutdownVisual=12774, kIdolRoomCameraShake=12816,
        kBattleBoar=7333, kGeomancer=7335, kQuilguard=7329, kPlaguemaw=7356, kBrazier=152097, kFactionEscorteeNNeutralActive=250 };
    bool eventInProgress=false,channeling=false;uint8_t eventProgress=0,spawnerCount=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        if(eventInProgress)return;
        if(!unitHasAura(guid,kArcaneIntellect))doCastSelf(kArcaneIntellect);
        channeling=false;eventProgress=0;spawnerCount=0;
        setNpcFlags(g.npcEffectiveFlags(me())|2u); // SetNpcFlag(UNIT_NPC_FLAG_QUESTGIVER)
        setReactState(2);
    }
    void justEngagedWith(uint64_t who) override {
        if(channeling)talk(7,who);
        else {
            events.schedule(evFireball,1000);events.schedule(evFrostNova,urand(8000,12000));
            if(urand(0,100)>40)talk(6,who);
        }
    }
    void justDied(uint64_t) override {me().npcDespawnPending=true;me().npcDespawnDelayMs=5000;}
    void questAccept(uint64_t,uint32_t quest) override {
        if(quest!=kQuestExtinguishingTheIdol)return;
        eventInProgress=true;
        talk(0);
        setNpcFlags(g.npcEffectiveFlags(me())&~2u);
        setFaction(kFactionEscorteeNNeutralActive);
        moveWaypoint(kPathEscort,false);
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type==kLocalMotionWaypoint&&id==kPointReachIdol){channeling=true;setHomeHere();events.schedule(evChannel,2000);}
    }
    /// npc_idol_room_spawner::SetData(0, count): the wave at one of the three spots.
    void spawnWave(uint8_t count) {
        static constexpr float kPos[3][4]={{2582.789f,954.3925f,52.48214f,3.787364f},{2569.42f,956.3801f,52.27323f,5.427974f},{2570.62f,942.3934f,53.7433f,0.715585f}};
        const auto& p=kPos[urand(0,2)];
        const float x=p[0],y=p[1],z=p[2],o=p[3];
        if(count<7) {
            summon(kBattleBoar,x,y,z,o,kLocalSummonTimedOrDead,0);
            if(count>0&&o<4.f)summon(kBattleBoar,x,y,z,o,kLocalSummonTimedOrDead,0);
            summon(kGeomancer,x+std::cos(o-float(M_PI)/2.f)*2.f,y+std::sin(o-float(M_PI)/2.f)*2.f,z,o,kLocalSummonTimedOrDead,0);
            summon(kQuilguard,x+std::cos(o+float(M_PI)/2.f)*2.f,y+std::sin(o+float(M_PI)/2.f)*2.f,z,o,kLocalSummonTimedOrDead,0);
        } else if(count==7)summon(kPlaguemaw,x,y,z,o,kLocalSummonTimedOrDead,0);
    }
    void updateAI(uint32_t diff) override {
        if(!eventInProgress)return;
        events.update(diff);
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evChannel:
                    talk(1);doCastSelf(kIdolShutdownVisual);
                    events.schedule(evIdolRoomSpawner,100);events.schedule(evProgress,120000);
                    setReactState(0);
                    break;
                case evIdolRoomSpawner:
                    spawnWave(spawnerCount);
                    if(++spawnerCount<8)events.schedule(evIdolRoomSpawner,35000);
                    break;
                case evProgress:
                    switch(eventProgress) {
                        case 0:talk(2);++eventProgress;events.schedule(evProgress,60000);break;
                        case 1:talk(3);++eventProgress;events.schedule(evProgress,60000);break;
                        case 2:talk(4);++eventProgress;events.schedule(evProgress,60000);break;
                        case 3:events.cancel(evIdolRoomSpawner);interruptNonMeleeSpells();talk(5);events.schedule(evComplete,3000);break;
                        default:break;
                    }
                    break;
                case evComplete:
                    doCastSelf(kIdolRoomCameraShake);
                    summonGameObject(kBrazier,2577.196f,947.0781f,53.16757f,2.356195f,3600000);
                    for(const auto* p:players())
                        if(p&&!p->ghost&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&withinDist(p->guid,50.f)&&
                           std::any_of(p->quests.begin(),p->quests.end(),[](const auto& q){return q.id==kQuestExtinguishingTheIdol;}))
                            g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|kQuestExtinguishingTheIdol,0,1}); // CompleteQuest
                    setInstanceData(kBrazier,kLocalBossDone);
                    me().npcDespawnPending=true;me().npcDespawnDelayMs=5000;
                    break;
                case evFireball:
                    if(casting()||!updateVictim())return;
                    doCastVictim(kFireball);events.schedule(evFireball,8000);
                    break;
                case evFrostNova:
                    if(casting()||!updateVictim())return;
                    doCastSelf(kFrostNova);events.schedule(evFrostNova,15000);
                    break;
                default:break;
            }
        }
        if(!channeling&&updateVictim())doMeleeAttackIfReady();
    }
};
