// The Battle For The Undercity (EasternKingdoms/zone_undercity.cpp), the Alliance half: King Varian Wrynn's
// escort (13377), Lady Jaina Proudmoore, the Engorged Blight Worm, and the Horde leaders his scene summons into the
// throne room (Thrall, Lady Sylvanas Windrunner - their scripts' Reset and combat). 4.1694 the Horde half: Thrall's escort
// (13267) - PortThrallBfu.
//
// Deviations kept for the whole file:
// - the battle's world states (WORLD_STATE_BATTLE_FOR_UNDERCITY_*: the client's progress frame) are not sent;
// - PlayDirectSound (Putress' and Thrall's voice lines) is not played - their creature_text lines are;
// - setActive (the grid kept loaded) has no counterpart: the realm updates every creature of the map;
// - ApplySpellImmune (the leaders' immunity to the other side's buffs) is not kept;
// - the despawned King and Jaina come back at their spawns' respawn time, not after SetRespawnTime(1).

struct bfu {
struct Pos { float x, y, z, o; };
// AllianceSpawn[] (zone_undercity.cpp)
static constexpr Pos kAllianceSpawn[] = {
    {1603.97f,718.02f,65.10f,0},{1604.78f,657.22f,40.80f,0},{1632.13f,649.19f,30.67f,0},{1683.66f,590.37f,-8.59f,0},
    {1665.51f,543.32f,-13.23f,0},{1684.25f,542.06f,-11.99f,0},{1680.86f,596.73f,-6.37f,0},{1676.41f,558.28f,-18.46f,0},
    {1685.16f,620.41f,5.74f,0},{0.f,0.f,0.f,0},{1500.03f,409.59f,-62.18f,0},{1444.25f,453.86f,-70.48f,0},
    {1432.43f,403.20f,-85.26f,0},{1456.51f,417.55f,-84.95f,0},{1415.38f,377.54f,-84.95f,0},{1422.69f,446.36f,-76.22f,0},
    {1386.19f,412.01f,-77.17f,0},{1300.75f,347.39f,-65.02f,0},{1296.79f,348.37f,-65.02f,0},{1293.46f,351.19f,-65.02f,0},
    {1293.79f,347.75f,-65.02f,0},{1296.24f,345.34f,-65.02f,0},{1300.41f,344.47f,-65.02f,0},{1303.96f,345.26f,-65.02f,0},
    {1305.43f,348.06f,-65.02f,0},{1306.92f,390.59f,-64.33f,4.472f},{1311.03f,390.10f,-64.19f,4.472f},{1315.31f,388.98f,-64.18f,4.472f},
    {1316.38f,392.82f,-63.32f,4.472f},{1311.93f,394.38f,-63.25f,4.472f},{1307.92f,395.53f,-63.24f,4.472f}};
// AllianceWP[] 6-9: Jaina's balcony, Putress, the throne room wait and the throne room.
static constexpr Pos kAllianceWP[] = {{1737.06f,734.176f,48.8f,0},{1682.92f,730.89f,76.84f,0},{1662.18f,540.67f,-11.64f,0.60f},
    {1676.45f,544.81f,-16.45f,2.23f},{1687.14f,555.37f,-16.62f,2.35f},{1666.22f,477.69f,-11.89f,2.14f},{1594.92f,422.44f,-46.38f,0},
    {1423.19f,412.73f,-84.60f,0},{1311.93f,394.38f,-63.25f,0},{1300.75f,347.39f,-65.02f,0}};
static constexpr Pos kKhanokSpawn = {1581.94f,383.22f,-62.22f,0}; // HordeSpawn[0]
static constexpr Pos kGenerators[5] = {{1433.142212f,402.493835f,-80.515945f,0},{1428.677979f,399.753418f,-79.141609f,0},
    {1425.163330f,402.268951f,-79.299744f,0},{1427.323242f,406.853088f,-78.195641f,0},{1432.465210f,407.460022f,-81.689384f,0}};
enum : uint32_t {
    kQuestBattleA=13377,
    kWrynn=32401, kJaina=32402, kThrall=32518, kSylvanas=32365, kBlightWorm=32483, kPutress=31530, kExperiment=32519,
    kGenerator=36212, kKhanok=32511, kDreadlord=32391, kGuardian=32390, kChemist=32395, kBetrayer=32394, kFelbeast=32392,
    kDoctor=32397, kCollaborator=32396, kSwSoldier=32387, kHordeSoldier=32510,
    // Spells
    kWhirlwind=41056, kWrynnBuff=60964, kHeroicLeap=57793, kThunder=59507, kFireball=20692, kBlizzard=20680,
    kJainaBuff=61011, kThrallBuff=64670, kChainLightning=59517, kLavaBurst=59519,
    kBlackArrow=59712, kMultiShot=59713, kShot=59710, kSylvanasBuff=59756, kBlightBreath=61125,
    kPutressCastingState=59447, kBlightOverload=61181,
    // Texts
    kThrallThroneA1=0, kThrallThroneA2=1, kJainaSewers1=0, kJainaApo1=1, kJainaThrone1=2, kJainaThrone2=3, kJainaThrone3=4,
    kFactionEscortNNeutralActive=250, kEmoteStateReady2h=375, kStandKneel=8,
    kModelWhiteWulf=14575, kModelSkeletonMount=10721 };
};

// port 32401 npc_varian_wrynn EasternKingdoms/zone_undercity.cpp
// The Battle For The Undercity (13377): with the quest incomplete the King's gossip offers "Reporting for duty, your
// majesty!"; chosen, he starts his escort along script_waypoint 32401 (89 points, despawn at end and far off) with the
// closest Lady Jaina within 50 yd, and every hold point runs the next part of his scene (JumpToNextStep timers as the
// reference's): the preparation lines and his buff, Jaina's walk (path 324020); the sewers' guardian and three trash
// waves, Jaina's line and buff, then she follows him; the two-wave sewer push and the Engorged Blight Worm (Khanok the
// Impassable summoned dead, Grand Apothecary Putress in his casting state with the five generators' Blight Empowerment);
// the worm dead, the Stormwind Elites along their paths (323870-323873, 90 s); the Apothecarium - kneeling at Khanok, the
// guardians, eleven Perfidious Dreadlords (path 323910), Putress' lines and three Failed Experiment waves, his Blight
// Overload and the fight; Putress dead, the throne room - Thrall, Sylvanas and six Warsong Battleguards passive, six
// Stormwind Elites, the final lines and the fight, Jaina's Deep Freeze; 5 s later every creature of the battle within
// 100 yd goes and every Alliance character within 50 yd loses the King's and Jaina's buffs, completes the quest
// (Player::CompleteQuest) and is near-teleported to Stormwind Keep. In combat: Whirlwind every 20 s, Heroic Leap every
// 15-30 s at the victim, Thunder and Jaina sent at the victim every 2 s, his buff every 10 s.
// Deviations: SetTarget (Khanok, Putress) is only a facing; the knock-back immunities of the dreadlords are not kept; the
// generators' Blight Empowerment (59449, an aura at TARGET_UNIT_NEARBY_ENTRY) and Jaina's Deep Freeze (61224) are refused
// by the spell checker and not cast.
struct PortVarianWrynnBfu : LocalEscortAI, bfu {
    enum : uint32_t { kOption=1, evWhirlwind=1, evHeroicLeap, evAggroJaina, evWrynnBuff };
    bool stepping=false; uint32_t step=0, phaseTimer=0;
    uint64_t jaina=0, putress=0, blightWorm=0, khanok=0, thrall=0, sylvanas=0;
    std::array<uint64_t,5> generators{}; std::array<uint64_t,6> allianceForces{}, hordeForces{};
    std::vector<uint64_t> allianceGuards;
    using LocalEscortAI::LocalEscortAI;
    static bool incomplete(const LocalRealmPlayer& p) {
        return std::any_of(p.quests.begin(),p.quests.end(),[](const auto& q){return q.id==bfu::kQuestBattleA&&q.status==LocalQuestStatus::Active;});
    }
    LocalRealmNpc* jainaUnit(){return creatureUnit(jaina);}
    void despawn(uint64_t& s){if(auto* c=creatureUnit(s))despawnOrUnsummon(*c);s=0;}
    void reset() override {
        if(hasEscortState(kStateEscorting))return;
        setNpcFlags(1); // UNIT_NPC_FLAG_GOSSIP
        stepping=false;step=0;phaseTimer=0;jaina=0;
        events.reset();
        events.schedule(evWhirlwind,5000);events.schedule(evHeroicLeap,10000);
        events.schedule(evAggroJaina,2000);events.schedule(evWrynnBuff,2000);
        despawn(putress);despawn(blightWorm);despawn(khanok);despawn(thrall);despawn(sylvanas);
        for(auto& s:generators)despawn(s);
        for(auto& s:allianceForces)despawn(s);
        for(auto& s:allianceGuards)despawn(s);
        allianceGuards.clear();
        for(auto& s:hordeForces)despawn(s);
    }
    bool gossipHello(uint64_t player) override {
        auto* p=playerUnit(player);if(!p||!incomplete(*p))return false;
        const uint32_t menu=g.npcGossipMenuId(*self);
        p->gossip.npcGuid=guid;p->gossip.menuId=menu;p->gossip.options.clear();p->gossip.offeredQuestId=0;
        p->gossip.questMenu=self->questGiver;
        LocalGossipShownOption shown;shown.id=kOption;shown.icon=0;shown.type=1;
        shown.text="Reporting for duty, your majesty! Let the assault begin!"; // GOSSIP_WRYNN
        p->gossip.options.push_back(std::move(shown));
        p->gossip.textId=g.gossipTextId(*p,*self,menu);g.gossipTouch(*p);
        return true;
    }
    void gossipSelect(uint64_t player,uint32_t,uint32_t option) override {
        auto* p=playerUnit(player);if(!p)return;
        g.gossipClose(*p);
        if(option!=kOption)return;
        start(true,player,0); // npc_escortAI::Start(true, player) - no quest failed at his death
        auto* j=findNearestCreature(bfu::kJaina,50.f);jaina=j?j->guid:0;
        despawnAtEnd=false;despawnAtFar=false;
    }
    void summonedCreatureDies(LocalRealmNpc& summon,uint64_t) override {
        if(summon.entry==bfu::kBlightWorm||summon.entry==bfu::kPutress)stepping=true;
    }
    void waypointReached(uint32_t pointId) override {
        switch(pointId) {
            case 0:case 2:case 46:case 50:case 63:case 65:case 66:case 87:case 88:setEscortPaused(true);stepping=true;break;
            case 38:
                if(auto* j=jainaUnit()){g.npcMoveIdle(*j);g.npcSetUnitFlags(*j,kLocalUnitFlagImmuneToNpc,false);j->npcReactState=2;}
                setEscortPaused(true);stepping=true;break;
            case 45:
                setEscortPaused(true);stepping=true;
                if(auto* j=jainaUnit()){g.npcMoveIdle(*j);g.npcMovePoint(*j,0,bfu::kAllianceWP[6].x,bfu::kAllianceWP[6].y,bfu::kAllianceWP[6].z);}
                break;
            case 48:if(auto* pu=creatureUnit(putress))talkOf(*pu,1);break; // PUTRESS_SAY_2
            default:break;
        }
    }
    void next(uint32_t ms){phaseTimer=ms;++step;}
    void hold(){stepping=false;next(0);}
    void resume(){setEscortPaused(false);stepping=false;next(0);}
    LocalRealmNpc* summonAt(uint32_t e,const bfu::Pos& at,float dx,float dy,uint8_t type,uint32_t ms=0) {
        return summon(e,at.x+dx,at.y+dy,at.z,at.o,type,ms);
    }
    void toMe(LocalRealmNpc* s){if(s)g.npcMovePoint(*s,0,self->x,self->y,self->z);}
    float r(uint32_t n){return float(urand(0,n-1));}
    void putressTalk(uint8_t group){if(auto* pu=creatureUnit(putress))talkOf(*pu,group);}
    void spawnWave(uint32_t wave) {
        const auto pick=[&](std::initializer_list<uint32_t> table){return *(table.begin()+urand(0,uint32_t(table.size())-1));};
        switch(wave) {
            case 0:summonAt(kGuardian,kAllianceSpawn[0],0,0,kLocalSummonDead);break;
            case 1:for(int i=0;i<12;++i)summonAt(pick({kDreadlord,kDoctor,kDoctor,kDoctor,kFelbeast,kFelbeast,kFelbeast,kBetrayer,kBetrayer,kBetrayer,
                kCollaborator,kCollaborator,kCollaborator}),kAllianceSpawn[1],r(5),r(5),kLocalSummonDead);break;
            case 2:for(int i=0;i<12;++i)summonAt(pick({kCollaborator,kDoctor,kFelbeast,kBetrayer}),kAllianceSpawn[2],-r(5),-r(5),kLocalSummonDead);break;
            case 3:for(int i=0;i<12;++i)summonAt(pick({kGuardian,kChemist,kChemist,kDoctor,kDoctor}),kAllianceSpawn[3],-r(5),-r(5),kLocalSummonDead);break;
            case 4:for(int i=0;i<12;++i) {
                const uint32_t k=urand(0,5);
                toMe(summonAt(k%3==0?kDoctor:k%3==1?kChemist:kBetrayer,kAllianceSpawn[k<3?4:5],-r(5),-r(5),kLocalSummonDead));
            } break;
            case 5:for(int i=0;i<12;++i)toMe(summonAt(kGuardian,kAllianceSpawn[6],-r(5),-r(5),kLocalSummonDead));break;
            case 6: {
                if(auto* w=summonAt(kBlightWorm,kAllianceSpawn[7],0,0,kLocalSummonManual)) {
                    blightWorm=w->guid;g.addThreat(*w,guid,100);addThreat(w->guid,100);
                    if(auto* j=jainaUnit()){g.addThreat(*w,j->guid,100);g.addThreat(*j,w->guid,100);}
                    attackStart(*w,guid);
                }
                if(auto* k=summonAt(kKhanok,kKhanokSpawn,0,0,kLocalSummonManual)){khanok=k->guid;g.npcKillSelf(*k,players());} // setDeathState(JustDied)
                if(auto* pu=summonAt(kPutress,kAllianceSpawn[12],0,0,kLocalSummonManual)){putress=pu->guid;castSpellBy(*pu,pu->guid,kPutressCastingState);}
                for(int i=0;i<5;++i)if(auto* gen=summonAt(kGenerator,kGenerators[i],0,0,kLocalSummonManual)) {
                    generators[i]=gen->guid;g.npcSetUnitFlags(*gen,kLocalUnitFlagNotSelectable,true); // JustSummoned
                }
                break;
            }
            case 7:for(uint32_t i=0;i<4;++i)if(auto* s=summonAt(kSwSoldier,kAllianceSpawn[8],0,0,kLocalSummonTimed,90000)) {
                allianceGuards.push_back(s->guid);g.npcPatrolStart(*s,kSwSoldier*10+i,false,0);
            } break;
            case 9:for(int i=0;i<12;++i)summonAt(kGuardian,kAllianceSpawn[10],r(13),r(13),kLocalSummonDead);break;
            case 10:if(auto* d=summonAt(kDreadlord,kAllianceSpawn[11],0,0,kLocalSummonDead))g.npcPatrolStart(*d,kDreadlord*10,false,0);break;
            case 11:for(int i=0;i<12;++i)toMe(summonAt(kExperiment,kAllianceSpawn[13+urand(0,3)],r(5),r(5),kLocalSummonDead));break;
            case 12: {
                const auto passive=[&](LocalRealmNpc& m){m.npcReactState=0;g.npcSetUnitFlags(m,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,true);
                    m.npcEmoteState=kEmoteStateReady2h;m.npcEmoteStateSet=true;};
                if(auto* t=summonAt(kThrall,kAllianceSpawn[17],0,0,kLocalSummonManual)){thrall=t->guid;passive(*t);castSpellBy(*t,t->guid,kThrallBuff);}
                if(auto* s=summonAt(kSylvanas,kAllianceSpawn[18],0,0,kLocalSummonManual)){sylvanas=s->guid;passive(*s);}
                for(int i=0;i<6;++i)if(auto* h=summonAt(kHordeSoldier,kAllianceSpawn[19+i],0,0,kLocalSummonManual)){hordeForces[i]=h->guid;passive(*h);}
                break;
            }
            case 13:for(int i=0;i<6;++i)if(auto* a=summonAt(kSwSoldier,kAllianceSpawn[25+i],0,0,kLocalSummonManual)) {
                allianceForces[i]=a->guid;g.npcSetUnitFlags(*a,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,true);
                a->npcEmoteState=kEmoteStateReady2h;a->npcEmoteStateSet=true;
            } break;
            default:break;
        }
    }
    void finish() {
        for(const uint32_t e:{uint32_t(kSwSoldier),uint32_t(kHordeSoldier),uint32_t(kJaina),uint32_t(kSylvanas),uint32_t(kThrall)})
            for(auto* c:creaturesWithEntryInRange(e,100.f))despawnOrUnsummon(*c);
        for(auto* p:players()) {
            if(!p||p->mapId!=self->mapId||p->instanceId!=self->instanceId||!localPlayerAlliance(*p)||
               distance2(p->x,p->y,p->z,self->x,self->y,self->z)>50.f*50.f)continue;
            removeAuraFromPlayer(p->guid,kWrynnBuff);removeAuraFromPlayer(p->guid,kJainaBuff);
            g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|kQuestBattleA,0,1}); // Player::CompleteQuest
            if(!p->dead&&!p->flight.active) { // NearTeleportTo Stormwind Keep
                p->x=-8445.213867f;p->y=337.384277f;p->z=121.746056f;p->orientation=5.401534f;
                p->transportEntry=0;p->portalCooldown=2;++p->positionRevision;finishLocalTeleport(*p,*g.content);
            }
        }
        despawnOrUnsummon(*self);
    }
    void runStep() {
        auto* j=jainaUnit();
        switch(step) {
            // Preparation
            case 0:talk(0);next(10000);break;
            case 1:talk(1);next(10000);break;
            case 2:talk(2);next(20000);break;
            case 3:talk(3);next(20000);break;
            case 4:talk(4);next(10000);break;
            case 5:doCastSelf(kWrynnBuff);next(3000);break;
            case 6:talk(5);next(1000);break;
            case 7:setEscortPaused(false);next(1500);break;
            case 8:if(j)g.npcPatrolStart(*j,kJaina*10,false,0);hold();break;
            // Sewers
            case 9:talk(6);spawnWave(0);spawnWave(1);spawnWave(2);spawnWave(3);next(9500);break;
            case 10:if(j)talkOf(*j,kJainaSewers1);next(2000);break;
            case 11:if(j)castSpellBy(*j,j->guid,kJainaBuff);next(1000);break;
            case 12:setEscortPaused(false);next(1000);break;
            case 13:if(j){moveFollowBy(*j,guid,5.f,3.14159265f/2.f);j->npcReactState=2;j->npcFactionOverride=kFactionEscortNNeutralActive;}hold();break;
            case 14:talk(7);next(3500);break;
            case 15:case 17:case 18:spawnWave(4);next(15000);break;
            case 16:case 19:spawnWave(5);next(15000);break;
            case 20:spawnWave(6);hold();break;
            case 21:talk(8);spawnWave(7);next(10000);break;
            case 22:talk(9);setWalk(true);if(j){g.npcMoveIdle(*j);moveFollowBy(*j,guid,1.f,0.f);}next(5000);break;
            case 23:resume();break;
            // Apothecarium
            case 24:if(j)talkOf(*j,kJainaApo1);next(10000);break;
            case 25:resume();break;
            case 26:setStandState(kStandKneel);if(khanok)setFacing(angleTo(khanok));next(1000);break;
            case 27:talk(10);next(12000);break;
            case 28:talk(11);next(10000);break;
            case 29:talk(12);next(1500);break;
            case 30:putressTalk(0);spawnWave(9);next(3000);break;
            case 31:setWalk(false);if(j)moveFollowBy(*j,guid,1.f,0.f);resume();break;
            case 32:talk(13);spawnWave(10);next(350);break;
            case 33:case 34:case 35:case 36:case 37:case 38:case 39:case 40:case 41:case 42:spawnWave(10);next(350);break;
            case 43:resume();break;
            case 44:talk(14);if(j){g.npcMoveIdle(*j);g.npcMovePoint(*j,0,kAllianceWP[7].x,kAllianceWP[7].y,kAllianceWP[7].z);}next(5000);break;
            case 45:resume();break;
            case 46:talk(15);next(4000);break;
            case 47:putressTalk(2);spawnWave(11);next(7500);break;
            case 48:putressTalk(3);next(7500);break;
            case 49:putressTalk(4);spawnWave(11);next(7500);break;
            case 50:putressTalk(5);next(10000);break;
            case 51:putressTalk(6);spawnWave(11);next(7500);break;
            case 52:if(auto* pu=creatureUnit(putress)){talkOf(*pu,7);castSpellBy(*pu,0,kBlightOverload);}next(500);break;
            case 53:
                if(auto* pu=creatureUnit(putress)) {
                    g.npcSetUnitFlags(*pu,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);
                    g.addThreat(*pu,guid,100);addThreat(pu->guid,100);attackStart(*pu,guid);
                    g.npcEraseBuffs(*pu,[](const LocalNpcBuff& b){return b.spellId==kPutressCastingState;});
                }
                hold();break;
            case 54:talk(16);setWalk(true);next(4000);break;
            case 55:if(putress)setFacing(angleTo(putress));talk(17);next(4000);break;
            case 56:talk(18);setStandState(0);resume();break;
            case 57:next(4000);break;
            case 58:talk(19);next(7500);break;
            case 59:talk(20);next(7500);break;
            case 60:talk(21);spawnWave(12);next(10000);break;
            case 61:if(auto* t=creatureUnit(thrall))talkOf(*t,kThrallThroneA1);next(3000);break;
            case 62:if(auto* t=creatureUnit(thrall))talkOf(*t,kThrallThroneA2);next(5000);break;
            case 63:talk(22);next(3000);break;
            case 64:talk(23);next(1500);break;
            case 65:setWalk(false);setEscortPaused(false);next(250);break;
            case 66:if(j)talkOf(*j,kJainaThrone1);setUnitFlag(kLocalUnitFlagImmuneToNpc,true);hold();break;
            case 67:talk(24);next(10000);break;
            case 68:
                talk(25);
                if(j){g.npcMovePoint(*j,0,kAllianceWP[8].x,kAllianceWP[8].y,kAllianceWP[8].z);g.npcSetUnitFlags(*j,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,true);}
                resume();break;
            case 69:talk(26);spawnWave(13);next(15000);break;
            case 70:talk(27);next(15000);break;
            case 71:talk(28);next(16500);break;
            case 72:talk(29);next(6000);break;
            case 73: {
                talk(30);setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);
                const auto leader=[&](uint64_t who) {
                    auto* m=creatureUnit(who);if(!m)return;
                    m->npcReactState=2;g.npcSetUnitFlags(*m,kLocalUnitFlagImmuneToNpc,false);g.npcSetUnitFlags(*m,kLocalUnitFlagImmuneToPc,true);
                    g.addThreat(*m,guid,100);addThreat(m->guid,100);attackStart(*m,guid);
                };
                leader(thrall);leader(sylvanas);
                for(const auto h:hordeForces)if(auto* m=creatureUnit(h)) {
                    m->npcReactState=2;g.npcSetUnitFlags(*m,kLocalUnitFlagImmuneToNpc,false);g.npcSetUnitFlags(*m,kLocalUnitFlagImmuneToPc,true);
                }
                for(size_t i=0;i<allianceForces.size();++i) {
                    auto* a=creatureUnit(allianceForces[i]);auto* h=creatureUnit(hordeForces[i]);if(!a||!h)continue;
                    a->npcReactState=2;h->npcReactState=2;
                    g.npcSetUnitFlags(*a,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);
                    g.npcSetUnitFlags(*h,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);
                    g.addThreat(*a,h->guid,100);attackStart(*a,h->guid);g.addThreat(*h,a->guid,100);
                }
                next(6000);break;
            }
            case 74:if(j){g.npcMovePoint(*j,0,kAllianceWP[9].x,kAllianceWP[9].y,kAllianceWP[9].z);talkOf(*j,kJainaThrone2);}next(8000);break;
            case 75:if(j)talkOf(*j,kJainaThrone3);next(5000);break; // DoCastAOE(SPELL_DEEPFREEZE): not carried (see above)
            case 76:stepping=false;finish();break;
            default:break;
        }
    }
    void updateEscortAI(uint32_t diff) override {
        if(stepping) {
            if(phaseTimer<=diff)runStep();
            else phaseTimer-=diff;
        }
        if(self->npcDespawnPending||self->npcUnsummoned||!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t ev=events.execute()) {
            switch(ev) {
                case evWhirlwind:doCastSelf(kWhirlwind);events.schedule(evWhirlwind,20000);break;
                case evHeroicLeap:doCastVictim(kHeroicLeap);events.schedule(evHeroicLeap,15000+urand(0,15000));break;
                case evAggroJaina:
                    if(victim())if(auto* j=jainaUnit())attackStart(*j,victim());
                    doCastSelf(kThunder);events.schedule(evAggroJaina,2000);break;
                case evWrynnBuff:doCastSelf(kWrynnBuff);events.schedule(evWrynnBuff,10000);break;
                default:break;
            }
        }
        doMeleeAttackIfReady();
    }
};

// port 32402 npc_jaina_proudmoore_bfu EasternKingdoms/zone_undercity.cpp
// Lady Jaina Proudmoore in the battle: with a victim, Fireball at a random threat target every 3 s, Blizzard every
// 15 s (first 1 s and 8 s after her reset); the King's scene moves her.
// Deviation: Summon Water Elementals (20681, every 90 s from 30 s) is refused by the spell checker and not cast.
struct PortJainaBfu : LocalCreatureAI, bfu {
    enum : uint32_t { evFireball=1, evBlizzard };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reset();events.schedule(evFireball,1000);events.schedule(evBlizzard,8000);}
    void updateAI(uint32_t diff) override {
        if(!victim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t ev=events.execute()) {
            switch(ev) {
                case evFireball:if(const auto t=selectTarget(Select::Random,0))doCast(t,bfu::kFireball);events.schedule(evFireball,3000);break;
                case evBlizzard:doCastAOE(bfu::kBlizzard);events.schedule(evBlizzard,15000);break;
                default:break;
            }
        }
        doMeleeAttackIfReady();
    }
};

// port 32483 boss_blight_worm EasternKingdoms/zone_undercity.cpp
// the Engorged Blight Worm the King summons in the sewers: it does not chase (SetCombatMovement false); Blight
// Breath every 15 s (first 750 ms after its reset).
// Deviation: Ingest (61123, spell_blight_worm_ingest: the victim made to ride the worm, 61124) is not cast - the worm's
// vehicle seat is not used (PORT_SUMMONED_VEHICLES).
struct PortBlightWorm : LocalCreatureAI, bfu {
    enum : uint32_t { evBlightBreath=1 };
    using LocalCreatureAI::LocalCreatureAI;
    void initializeAI() override {setCombatMovement(false);reset();}
    void reset() override {events.reset();events.schedule(evBlightBreath,750);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t ev=events.execute()) {
            if(ev==evBlightBreath){doCastAOE(bfu::kBlightBreath);events.schedule(evBlightBreath,15000);}
        }
        doMeleeAttackIfReady();
    }
};

// port 32518 npc_thrall_bfu EasternKingdoms/zone_undercity.cpp
// Thrall: the Horde half of The Battle For The Undercity (13267). With the quest incomplete his gossip adds "I am
// ready, Warchief." to his quest page; chosen with Lady Sylvanas within 50 yd, he starts his escort along script_waypoint
// 32518 (no despawn at end or far off) and every hold point runs the next part of his scene (JumpToNextStep timers as the
// reference's): the preparation lines, the Warsong Battleguard's two lines and his buff; the courtyard - he and Sylvanas
// dismount, Call of Air with the two Great Wind Vortices (paths 316880 / 3168800), the courtyard defenders summoned friendly
// and Varimathras' intro at his portal, the Tidal Wave summon, then the fight: Heroic Vanguard, the defenders turned
// FACTION_MONSTER, seventeen waves and the Blight Aberration; it dead, the banners and the Battleguards; the elevator (Call
// of Air, the nine Cave In Dummies with Cyclone Fall, the jump down); the top and bottom of the city's trash packs;
// Varimathras' Inner Sanctum lines at his portal and the sanctum waves around Khanok the Impassable; Khanok dead, the
// sanctum's leftovers go, the Battleguards' line along path 3173900; the blocked passages and Varimathras' throne room with
// his Aura and Opening Legion Portals, six portals and the portal waves (each portal in turn summoning a Legion Overlord);
// Varimathras dead, Sylvanas' leap to the platform, King Varian Wrynn, Lady Jaina and six Stormwind Elites in the throne
// room - their lines, the fight and their going; then High Overlord Saurfang's arrival: every Horde character within 50 yd
// loses Thrall's and Sylvanas' buffs and completes the quest (Player::CompleteQuest), and 120 s later Thrall, Sylvanas and
// Saurfang go. In combat: Chain Lightning every 5-8 s and Lava Burst every 3-5 s at the victim, Thunder every 15 s, his buff
// every 10 s and Sylvanas sent at his victim every 2 s. Out of the battle (his reset) he stands on his white wolf with the
// gossip flag; the King's throne-room scene summons him passive (4.1690).
// Deviations: SetTarget / SetFacingToObject is a facing; the knock-back immunities, ApplySpellImmune and CanAIAttack's Blight
// Slinger exception are not kept; MoveJump is a point move (no arc); the salute emote is not shown; UseDoorOrButton on the
// blocked passages is not shown (they go after their 120 s); the completion's Phasing Horde cast (59062) is left to the
// spell_area rows' own phase; OnQuestReward's buff removal and Teleport to Orgrimmar are the quest's reward spell 60699
// (patch_quest_catalog.py reward_teleport); the spell checker refuses Heroic Vanguard (59506), the Tidal Wave summon (59627)
// and Sylvanas' Leap to Platform (56347) - not cast (her walk to the platform is kept).
struct PortThrallBfu : LocalEscortAI, bfu {
    // ThrallSpawn[] (zone_undercity.cpp), 83 positions.
    static constexpr Pos kThrallSpawn[] = {
    {1880.0001f,237.8242f,59.472f,3.060f},{1808.29f,264.223f,65.3997f,5.41411f},{1792.05f,282.213f,70.3996f,5.46674f},{1798.03f,197.815f,70.3997f,0.550926f},
    {1806.59f,266.874f,65.3997f,5.528f},{1808.18f,211.038f,65.3996f,0.799897f},{1803.01f,213.037f,65.3996f,0.496734f},{1803.01f,213.037f,65.3996f,0.496734f},
    {1809.58f,197.105f,70.3999f,0.593338f},{1816.2f,196.655f,70.3999f,0.820318f},{1791.75f,197.267f,70.3999f,0.584698f},{1814.45f,279.218f,70.3998f,5.52878f},
    {1793.98f,280.346f,70.3996f,5.50522f},{1806.31f,213.05f,65.3998f,0.52893f},{1813.54f,197.01f,70.3999f,0.807745f},{1789.15f,197.6f,70.3999f,0.367921f},
    {1804.79f,263.79f,65.3998f,5.49265f},{1818.12f,280.6f,70.3997f,5.59475f},{1790.19f,279.868f,70.3997f,5.77539f},{1827.64f,196.716f,70.3996f,1.61907f},
    {1778.47f,195.17f,70.3996f,0.989177f},{1826.86f,280.42f,70.3997f,4.69234f},{1779.52f,280.479f,70.3996f,5.37171f},{1810.926f,236.826f,62.753f,0.148f},
    {1805.194f,235.725f,65.173f,0.334f},{1753.151f,238.632f,61.372f,0.049f},{1785.647f,212.416f,59.686f,1.663f},{1784.802f,265.842f,59.458f,4.722f},
    {1805.753f,285.499f,70.399f,4.691f},{1835.734f,261.468f,59.901f,3.720f},{1821.705f,256.014f,60.016f,3.512f},{1837.801f,216.490f,60.105f,2.381f},
    {1826.564f,227.173f,60.198f,2.381f},{1804.952f,199.451f,70.399f,1.478f},{1805.011f,211.147f,65.399f,1.607f},{1805.447f,277.378f,70.400f,4.627f},
    {1805.389f,265.287f,65.399f,4.718f},{1750.697f,232.644f,64.748f,6.151f},{1750.706f,245.729f,65.585f,0.009f},{1737.508f,239.323f,62.641f,0.054f},
    {1634.253f,226.927f,62.592f,0.983f},{1628.978f,231.074f,62.592f,0.411f},{1589.801f,236.328f,60.149f,0.157f},{1589.135f,243.569f,60.149f,5.887f},
    {1590.156f,243.612f,60.151f,5.159f},{1631.783f,249.797f,62.591f,5.523f},{1543.961548f,240.997314f,52.765247f,4.885232f},{1543.961548f,240.997314f,45.870247f,4.885232f},
    {1543.961548f,240.997314f,32.318245f,4.885232f},{1543.961548f,240.997314f,18.325245f,4.885232f},{1543.961548f,240.997314f,4.570244f,4.885232f},{1543.961548f,240.997314f,-7.679757f,4.885232f},
    {1543.961548f,240.997314f,-20.867758f,4.885232f},{1543.961548f,240.997314f,-33.817757f,4.885232f},{1543.961548f,240.997314f,-41.360523f,4.885232f},{1542.196f,241.254f,-41.360f,3.276f},
    {1543.511f,236.552f,-41.360f,3.050f},{1527.904f,206.368f,-43.058f,1.179f},{1534.110f,216.822f,-43.058f,4.569f},{1585.577f,240.465f,-52.150f,3.193f},
    {1528.291f,269.948f,-62.178f,0.672f},{1618.600f,302.468f,-62.177f,0.466f},{1805.845f,251.430f,60.587f,4.722f},{1596.689f,422.276f,-46.387f,4.720f},
    {1596.665f,425.150f,-43.357f,4.704f},{1544.917f,367.955f,-62.182f,0.243f},{1643.633f,368.598f,-62.156f,2.873f},{1591.325f,397.874f,-4.130f,6.191f},
    {1573.400f,398.450f,-65.862f,5.618f},{1590.502f,375.876f,-62.177f,3.237f},{1437.063f,403.759f,-57.818f,5.517f},{1442.303f,392.866f,-58.111f,5.450552f},
    {1447.207f,397.880f,-58.102f,5.403430f},{1290.323f,315.996f,-57.320f,1.322530f},{1326.634f,58.580f,-60.661907f,4.008590f},{1341.374f,310.516f,-60.661415f,2.838340f},
    {1304.504f,276.763f,-60.661442f,1.833025f},{1258.071f,289.268f,-60.661636f,0.741321f},{1245.688f,336.614f,-60.661243f,5.983858f},{1280.382f,371.556f,-60.661404f,4.931426f},
    {1325.059f,332.652f,-65.027f,2.186f},{1270.474f,350.982f,-65.027f,0.034f},{1805.753f,285.499f,70.399f,4.691f},
    };
    enum : uint32_t {
        kQuestBattleH=13267, kOption=1,
        kVortex=31782, kWhirlwind=31688, kCaveDummy=32200, kSlingerTrigger=31577, kSaurfang=32315, kPlagueTrigger=31576,
        kAberration=31844, kBattleguard=31739, kVarimathras=31565, kVarimathrasPortal=31811,
        kGuardianH=31532, kFelbeastH=31528, kBetrayerH=31529, kChemistH=31482, kDoctorH=31516, kDoomguard=32159, kSlinger=31526,
        kFelguard=32393, kLegionOverlord=32271, kLegionInvader=32269, kLegionDreadwhisper=32270,
        kGoBlockedPassage=194935, kGoHordeBanner=194004,
        kCallOfAir=59898, kCycloneFall=59892, kCallOfEarth=60207,
        kVarimathrasPortalSpell=68424, kAuraOfVarimathras=60289, kOpeningLegionPortals=60224,
        kFactionFriendly=35, kFactionMonster=14, kStandSit=1,
        evChainLightning=1, evLavaBurst, evThunder, evAggroSylvanas, evThrallBuff };
    bool stepping=false, enableAttack=false; uint32_t step=0, phaseTimer=0;
    uint64_t sylvanasFollow=0, varimathras=0, varimathrasPortal=0, wrynn=0, jainaG=0, saurfang=0;
    std::array<uint64_t,6> allianceForces{};
    std::vector<uint64_t> hordeGuards;
    std::vector<std::pair<uint64_t,uint32_t>> despawns; // DespawnOrUnsummon(Ns) of a summon
    using LocalEscortAI::LocalEscortAI;
    static bool incomplete(const LocalRealmPlayer& p) {
        return std::any_of(p.quests.begin(),p.quests.end(),[](const auto& q){return q.id==kQuestBattleH&&q.status==LocalQuestStatus::Active;});
    }
    LocalRealmNpc* sylvanasUnit(){return creatureUnit(sylvanasFollow);}
    void despawn(uint64_t& s){if(auto* c=creatureUnit(s))despawnOrUnsummon(*c);s=0;}
    void despawnIn(uint64_t s,uint32_t ms){if(s)despawns.push_back({s,ms});}
    void reset() override {
        if(hasEscortState(kStateEscorting))return;
        setStandState(0);
        self->npcMountOverride=kModelWhiteWulf;self->npcMountSet=true;
        setNpcFlags(g.npcEffectiveFlags(me())|1u); // SetNpcFlag(UNIT_NPC_FLAG_GOSSIP)
        stepping=false;enableAttack=false;step=0;phaseTimer=0;sylvanasFollow=0;
        events.reset();
        events.schedule(evChainLightning,3000);events.schedule(evLavaBurst,5000);events.schedule(evThunder,8000);
        events.schedule(evAggroSylvanas,2000);events.schedule(evThrallBuff,2000);
        despawn(varimathras);despawn(varimathrasPortal);despawn(wrynn);despawn(jainaG);despawn(saurfang);
        for(auto& s:hordeGuards)despawn(s);
        hordeGuards.clear();
    }
    void enterEvadeMode() override {
        // RemoveAura(SPELL_HEROIC_VANGUARD): never applied here (see step 28)
        LocalEscortAI::enterEvadeMode();
    }
    bool gossipHello(uint64_t player) override {
        auto* p=playerUnit(player);if(!p)return false;
        const uint32_t menu=g.npcGossipMenuId(*self);
        p->gossip.npcGuid=guid;p->gossip.menuId=menu;p->gossip.options.clear();p->gossip.offeredQuestId=0;
        p->gossip.questMenu=self->questGiver; // PrepareQuestMenu
        if(incomplete(*p)) {
            LocalGossipShownOption shown;shown.id=kOption;shown.icon=0;shown.type=1;
            shown.text="I am ready, Warchief."; // GOSSIP_THRALL
            p->gossip.options.push_back(std::move(shown));
        }
        p->gossip.textId=g.gossipTextId(*p,*self,menu);g.gossipTouch(*p);
        return true;
    }
    void gossipSelect(uint64_t player,uint32_t,uint32_t option) override {
        auto* p=playerUnit(player);if(!p)return;
        g.gossipClose(*p);
        if(option!=kOption)return;
        if(auto* s=findNearestCreature(kSylvanas,50.f)) {
            sylvanasFollow=s->guid;setWalk(false);
            start(true,player,0); // npc_escortAI::Start(true, player) - no quest failed at his death
            despawnAtEnd=false;despawnAtFar=false;
        } else sylvanasFollow=0;
    }
    void justSummoned(LocalRealmNpc& s) override {
        const auto fightMe=[&]{g.addThreat(s,guid,100);addThreat(s.guid,100);attackStart(s,guid);};
        switch(s.entry) {
            case kAberration:s.homeX=self->x;s.homeY=self->y;s.homeZ=self->z;g.addThreat(s,guid,100);break;
            case kBattleguard:s.npcEmoteState=kEmoteStateReady2h;s.npcEmoteStateSet=true;break;
            case kVarimathrasPortal:g.npcSetUnitFlags(s,kLocalUnitFlagNotSelectable,true);break;
            case kCaveDummy:g.npcSetUnitFlags(s,kLocalUnitFlagNotSelectable,true);castSpellBy(s,s.guid,kCycloneFall,true);break; // AddAura
            case kGuardianH:case kDoctorH:case kChemistH:
                if(!enableAttack)s.npcFactionOverride=kFactionFriendly;
                fightMe();break;
            case kLegionInvader:case kLegionDreadwhisper:case kFelguard:case kDreadlord:case kBetrayerH:case kFelbeastH:fightMe();break;
            case kKhanok:s.homeX=self->x;s.homeY=self->y;s.homeZ=self->z;g.addThreat(s,guid,100);attackStart(s,guid);break;
            default:break;
        }
    }
    void despawnAllOf(std::initializer_list<uint32_t> entries,float range) {
        for(const uint32_t e:entries)for(auto* c:creaturesWithEntryInRange(e,range))despawnOrUnsummon(*c);
    }
    void summonedCreatureDies(LocalRealmNpc& summon,uint64_t) override {
        switch(summon.entry) {
            case kAberration:stepping=true;break;
            case kKhanok:
                followThrall();setEscortPaused(false);
                despawnAllOf({kFelguard,kDreadlord,kGuardianH,kDoctorH,kChemistH,kBetrayerH,kFelbeastH,kDoomguard},1000.f);
                break;
            case kVarimathras:
                despawnAllOf({kLegionOverlord,kLegionInvader,kLegionDreadwhisper,kVarimathrasPortal},1000.f);
                setEscortPaused(false);setWalk(true);
                break;
            default:break;
        }
    }
    void waypointReached(uint32_t pointId) override {
        switch(pointId) {
            case 1:case 2:case 11:case 13:case 14:case 34:case 46:case 57:case 61:case 65:case 66:case 75:case 81:case 104:
            case 109:case 113:case 117:case 120:setEscortPaused(true);stepping=true;break;
            case 36:talk(18);break;  // THRALL_SAY_SANCTUM_1
            case 118:talk(32);break; // THRALL_SAY_THRONE_8
            default:break;
        }
    }
    void next(uint32_t ms){phaseTimer=ms;++step;}
    void resume(){setEscortPaused(false);stepping=false;next(0);}
    float r(uint32_t n){return float(urand(0,n-1));}
    static const Pos& at(size_t i){return kThrallSpawn[i];}
    LocalRealmNpc* summonAt(uint32_t e,const Pos& p,float dx,float dy,uint8_t type,uint32_t ms=0,float dz=0) {
        return summon(e,p.x+dx,p.y+dy,p.z+dz,p.o,type,ms);
    }
    /// FollowThrall: Sylvanas fights at his side and follows him.
    void followThrall() {
        auto* s=sylvanasUnit();if(!s)return;
        g.npcMoveIdle(*s);g.npcSetUnitFlags(*s,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);
        s->npcReactState=2;s->npcFactionOverride=kFactionEscortNNeutralActive;
        moveFollowBy(*s,guid,1.f,3.14159265f*0.1f);
    }
    void varimathrasTalk(uint8_t group){if(auto* v=creatureUnit(varimathras))talkOf(*v,group);}
    void sylvanasTalk(uint8_t group){if(auto* s=sylvanasUnit())talkOf(*s,group);}
    /// ActivateValimathrasPortal: the nearest portal within 500 yd summons a Legion Overlord and goes.
    void activatePortal() {
        auto* portal=findNearestCreature(kVarimathrasPortal,500.f);if(!portal)return;
        const uint64_t pg=portal->guid;
        auto* saved=self;self=portal;
        summon(kLegionOverlord,at(81).x+r(5),at(81).y+r(5),at(81).z,0.f,kLocalSummonDead,0);
        self=saved;
        if(auto* p=creatureUnit(pg))despawnOrUnsummon(*p);
    }
    void namedPortal(size_t i,uint32_t ms){if(auto* v=summonAt(kVarimathrasPortal,at(i),0,0,kLocalSummonTimedOrDead,ms))varimathrasPortal=v->guid;}
    void namedVarimathras(size_t i,uint32_t ms) {
        if(auto* v=summonAt(kVarimathras,at(i),0,0,kLocalSummonTimedOrDead,ms)){varimathras=v->guid;g.npcSetUnitFlags(*v,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,true);}
    }
    void spawnWave(uint32_t wave) {
        switch(wave) {
            case 0: // Vortex
                if(auto* w=summonAt(kVortex,at(0),0,0,kLocalSummonTimedOrDead,30000))g.npcPatrolStart(*w,kWhirlwind*10,false,0);
                if(auto* w=summonAt(kVortex,at(0),0,0,kLocalSummonTimedOrDead,30000))g.npcPatrolStart(*w,kWhirlwind*100,false,0);
                break;
            case 1: // BATTLING_COURTYARD initial spawn (the guardians' z and o from the next row, as written)
                for(size_t i=0;i<3;++i)summonAt(kDoctorH,at(i+1),0,0,kLocalSummonTimedOrDead,300000);
                for(size_t i=0;i<9;++i)summonAt(kChemistH,at(i+4),0,0,kLocalSummonTimedOrDead,300000);
                for(size_t i=0;i<6;++i)summon(kGuardianH,at(i+13).x,at(i+13).y,at(i+14).z,at(i+14).o,kLocalSummonTimedOrDead,300000);
                for(size_t i=0;i<4;++i)summonAt(kSlinger,at(i+19),0,0,kLocalSummonTimedOrDead,900000);
                break;
            case 2:namedVarimathras(23,900000);break;
            case 3:namedPortal(24,900000);break;
            case 4: // COURTYARD_FIGHT
                for(int i=0;i<9;++i) {
                    const uint32_t k=urand(0,2);
                    summonAt(k==0?kGuardianH:k==1?kDoctorH:kChemistH,at(25+k),r(5),r(5),kLocalSummonDead);
                }
                break;
            case 5:if(auto* a=summonAt(kAberration,at(28),0,0,kLocalSummonTimedOrDead,900000)){const uint64_t ag=a->guid;addThreat(ag,100);attackStart(*self,ag);}break;
            case 6: // COURTYARD_DONE
                for(size_t i=0;i<4;++i)if(auto* b=summonAt(kBattleguard,at(29+2*i),0,0,kLocalSummonTimedOrDead,300000)) {
                    hordeGuards.push_back(b->guid);g.npcMovePoint(*b,0,at(30+2*i).x,at(30+2*i).y,at(30+2*i).z);
                }
                for(size_t i=0;i<2;++i)if(auto* b=summonAt(kBattleguard,at(i+44),0,0,kLocalSummonTimedOrDead,300000))hordeGuards.push_back(b->guid);
                break;
            case 7:for(size_t i=0;i<9;++i)summonAt(kCaveDummy,at(i+46),0,0,kLocalSummonTimedOrDead,600000);break;
            case 8:for(size_t i=0;i<2;++i)if(auto* b=summonAt(kBattleguard,at(i+57),0,0,kLocalSummonTimedOrDead,300000))hordeGuards.push_back(b->guid);break;
            case 9:for(int i=0;i<3;++i){const uint32_t k=urand(0,2);summonAt(k==0?kGuardianH:k==1?kDoctorH:kChemistH,at(59),r(2),r(2),kLocalSummonDead);}break;
            case 10:for(int i=0;i<3;++i)summonAt(urand(0,1)?kFelguard:kGuardianH,at(60),r(5),r(5),kLocalSummonDead);break;
            case 11:for(int i=0;i<3;++i)summonAt(urand(0,1)?kDreadlord:kFelguard,at(61),r(5),r(5),kLocalSummonDead);break;
            case 12:namedVarimathras(63,300000);break;
            case 13:namedPortal(64,900000);break;
            case 14:case 15: { // Inner Sanctum, left and right
                static constexpr uint32_t kPick[]={kFelguard,kDreadlord,kGuardianH,kDoctorH,kChemistH,kBetrayerH,kFelbeastH};
                for(int i=0;i<4;++i)summonAt(kPick[urand(0,6)],at(wave==14?65:66),r(5),r(5),kLocalSummonDead);
                break;
            }
            case 16:summonAt(kDoomguard,at(67),r(15),r(15),kLocalSummonDead,0,r(5));break;
            case 17:if(auto* k=summonAt(kKhanok,at(68),0,0,kLocalSummonDead)){const uint64_t kg=k->guid;addThreat(kg,100);attackStart(*self,kg);}break;
            case 18:if(auto* b=summonAt(kBattleguard,at(69),0,0,kLocalSummonTimedOrDead,240000)) {
                hordeGuards.push_back(b->guid);talkOf(*b,2); // SAY_FOR_THE_HORDE
                g.npcPatrolStart(*b,kBattleguard*100,false,0);
            } break;
            case 19: { // Varimathras' room
                for(size_t i=0;i<3;++i)summonGameObject(kGoBlockedPassage,at(i+70).x,at(i+70).y,at(70).z,at(i+70).o,120000);
                if(auto* v=summonAt(kVarimathras,at(73),0,0,kLocalSummonTimedOrDead,1200000)) {
                    varimathras=v->guid;g.npcSetUnitFlags(*v,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,true);
                    castSpellBy(*v,guid,kAuraOfVarimathras);
                    if(auto* v2=creatureUnit(varimathras)){castSpellBy(*v2,guid,kOpeningLegionPortals);talkOf(*v2,5);} // SAY_CLOSE_DOOR
                }
                for(size_t i=0;i<6;++i)if(auto* p=summonAt(kVarimathrasPortal,at(i+74),0,0,kLocalSummonManual))castSpellBy(*p,guid,kVarimathrasPortalSpell);
                break;
            }
            case 20:case 21: // the throne room's Legion: wave 20 Invaders at [80] and Dreadwhisperers at [81], wave 21 the other way round
                for(int i=0;i<3;++i) {
                    const bool invader=urand(0,1)==0;
                    summonAt(invader?kLegionInvader:kLegionDreadwhisper,at((invader==(wave==20))?80:81),r(5),r(5),kLocalSummonDead);
                }
                break;
            default:break;
        }
    }
    void completeForHorde() {
        for(auto* p:players()) {
            if(!p||p->mapId!=self->mapId||p->instanceId!=self->instanceId||!p->race||localPlayerAlliance(*p)||
               distance2(p->x,p->y,p->z,self->x,self->y,self->z)>50.f*50.f)continue;
            removeAuraFromPlayer(p->guid,kSylvanasBuff);removeAuraFromPlayer(p->guid,kThrallBuff);
            g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|kQuestBattleH,0,1}); // Player::CompleteQuest
        }
    }
    void runStep() {
        switch(step) {
            // Preparation
            case 0:next(3000);break;
            case 1:talk(2);next(6000);break;
            case 2:talk(3);next(14000);break;
            case 3:if(auto* gd=findNearestCreature(kBattleguard,100.f))talkOf(*gd,0);next(19000);break; // SAY_BURN_UC
            case 4:if(auto* gd=findNearestCreature(kBattleguard,100.f))talkOf(*gd,1);next(25000);break; // SAY_PUTRESS_ANGER
            case 5:talk(4);next(14000);break;
            case 6:talk(5);next(14000);break;
            case 7:talk(6);next(10000);break;
            case 8:talk(7);next(15000);break;
            case 9:talk(8);next(6000);break;
            case 10:doCastSelf(kThrallBuff);next(10000);break;
            // Start Event
            case 11:talk(9);resume();setWalk(false);if(auto* s=sylvanasUnit())g.npcPatrolStart(*s,kSylvanas*100,false,0);break;
            case 12:self->npcMountOverride=0;self->npcMountSet=true;next(1000);break; // Dismount
            case 13:if(auto* s=sylvanasUnit()){s->npcMountOverride=0;s->npcMountSet=true;}next(3000);break;
            case 14:talk(10);next(4000);break;
            case 15:doCastSelf(kCallOfAir);spawnWave(0);next(5000);break;
            case 16:
                despawnAllOf({kPlagueTrigger},50.f);
                setEscortPaused(false);setWalk(true);
                if(auto* s=sylvanasUnit())g.npcPatrolStart(*s,kSylvanas*1000,false,0);
                next(3000);break;
            case 17:stepping=false;next(0);break;
            case 18:spawnWave(1);talk(11);next(6000);break;
            case 19:spawnWave(2);next(3000);break;
            case 20:varimathrasTalk(0);next(5000);break;
            case 21:varimathrasTalk(1);next(9000);break;
            case 22:varimathrasTalk(2);next(7000);break;
            case 23:spawnWave(3);next(1000);break;
            case 24:if(auto* p=creatureUnit(varimathrasPortal))castSpellBy(*p,p->guid,kVarimathrasPortalSpell);next(12000);break;
            case 25:
                if(auto* v=creatureUnit(varimathras)){g.npcMovePoint(*v,0,1804.559f,235.504f,62.753f);despawnIn(v->guid,3000);}
                despawnIn(varimathrasPortal,6000);
                next(1000);break;
            case 26:talk(12);/* Tidal Wave summon 59627: refused (unsupported summon), not cast */despawnAllOf({kSlingerTrigger},1000.f);next(5000);break;
            // Start COURTYARD_FIGHT
            case 27:followThrall();setWalk(false);talk(13);resume();break;
            case 28:
                enableAttack=true;/* Heroic Vanguard 59506: refused (unsupported effects), not cast */
                for(const uint32_t e:{uint32_t(kGuardianH),uint32_t(kDoctorH),uint32_t(kChemistH)})
                    for(auto* c:creaturesWithEntryInRange(e,1000.f))c->npcFactionOverride=kFactionMonster;
                spawnWave(4);next(10000);break;
            case 29:case 30:case 31:case 32:case 33:case 34:case 35:case 36:case 37:case 38:case 39:case 40:case 41:case 42:case 43:
                spawnWave(4);next(10000);break;
            case 44:spawnWave(4);next(2000);break;
            case 45:spawnWave(5);stepping=false;next(0);break;
            // End COURTYARD_FIGHT
            case 46:
                followThrall();
                despawnAllOf({kGuardianH,kDoctorH,kChemistH,kSlinger},1000.f);
                for(size_t i=0;i<7;++i)summonGameObject(kGoHordeBanner,at(i+37).x,at(i+37).y,at(i+37).z,at(i+37).o,120000);
                spawnWave(6);setWalk(true);resume();break;
            case 47:talk(14);next(5000);break;
            case 48:resume();break;
            // Elevator
            case 49:talk(15);next(10000);break;
            case 50:sylvanasTalk(1);next(3000);break;
            case 51:talk(16);doCastSelf(kCallOfAir);spawnWave(7);next(16000);break;
            case 52:talk(17);next(4000);break;
            case 53:
                spawnWave(8);
                movePoint(0,at(55).x,at(55).y,at(55).z); // MoveJump (40, 40)
                if(auto* s=sylvanasUnit()){g.npcMoveIdle(*s);g.npcMovePoint(*s,0,at(56).x,at(56).y,at(56).z);}
                next(4000);break;
            case 54:followThrall();setWalk(true);resume();break;
            // Top of Undercity
            case 55:sylvanasTalk(2);next(5000);break;
            case 56:sylvanasTalk(3);next(8000);break;
            case 57:talk(19);next(5000);break;
            case 58:sylvanasTalk(4);next(5000);break;
            case 59:case 60:spawnWave(9);next(5000);break;
            case 61:spawnWave(9);next(10000);break;
            case 62:followThrall();setWalk(true);resume();break;
            case 63:next(3000);break;
            case 64:spawnWave(10);next(5000);break;
            case 65:spawnWave(10);next(10000);break;
            case 66:followThrall();setWalk(true);resume();break;
            case 67:spawnWave(11);next(6000);break;
            case 68:spawnWave(11);next(10000);break;
            case 69:followThrall();setWalk(true);resume();break;
            // Khanok - Varimathras' intro
            case 70:next(10000);break;
            case 71:sylvanasTalk(5);spawnWave(12);next(5000);break;
            case 72:varimathrasTalk(3);next(5000);break;
            case 73:varimathrasTalk(4);spawnWave(13);next(2000);break;
            case 74:if(auto* p=creatureUnit(varimathrasPortal))castSpellBy(*p,p->guid,kVarimathrasPortalSpell);next(4000);break;
            case 75:
                if(auto* v=creatureUnit(varimathras)){g.npcMovePoint(*v,0,1596.642f,429.811f,-46.3429f);despawnIn(v->guid,3000);}
                despawnIn(varimathrasPortal,3000);
                next(2000);break;
            // Khanok - the sanctum waves (left, right, top in turn)
            case 76:case 77:case 78:case 79:case 80:case 81:case 82:case 83:case 84:case 85:case 86:case 87:case 88:case 89:case 90:
            case 91:case 92:case 93:spawnWave(14+(step-76)%3);next(8000);break;
            case 94:spawnWave(17);next(10000);break; // Khanok
            case 95:spawnWave(14);next(5000);break;
            case 96:spawnWave(15);next(5000);break;
            case 97:spawnWave(16);stepping=false;next(0);break;
            // Khanok won
            case 98:talk(20);next(7000);break;
            case 99:case 100:case 101:case 102:case 103:case 104:case 105:case 106:spawnWave(18);next(350);break;
            case 107:spawnWave(18);next(3000);break;
            case 108:talk(21);followThrall();setWalk(true);resume();break;
            case 109:sylvanasTalk(6);next(8000);break;
            case 110:spawnWave(19);next(5000);break;
            case 111:followThrall();setWalk(false);resume();break;
            case 112:next(3000);break;
            case 113:talk(22);next(12000);break;
            case 114:talk(23);doCastSelf(kCallOfEarth);next(6000);break;
            case 115:next(5000);break; // UseDoorOrButton on the blocked passages: not shown (see above)
            case 116:talk(24);followThrall();resume();break;
            // Varimathras' intro
            case 117:talk(25);next(5000);break;
            case 118:if(auto* v=creatureUnit(varimathras)){talkOf(*v,6);castSpellBy(*v,guid,kOpeningLegionPortals);}next(3000);break;
            case 119:case 122:case 125:case 128:case 131:case 134:spawnWave(20);next(10000);break;
            case 120:case 123:case 126:case 129:case 132:case 135:spawnWave(21);next(10000);break;
            case 121:case 124:case 127:case 130:case 133:
                activatePortal();varimathrasTalk(uint8_t(7+(step-121)/3)); // SAY_THRONE_2..6
                next(10000);break;
            case 136:activatePortal();next(5000);break;
            // Varimathras' fight
            case 137:
                if(auto* v=creatureUnit(varimathras)) {
                    g.npcSetUnitFlags(*v,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);
                    g.npcEraseBuffs(*v,[](const LocalNpcBuff& b){return b.spellId==kAuraOfVarimathras||b.spellId==kOpeningLegionPortals;});
                    talkOf(*v,12); // SAY_VALIMATHRAS_ATTACK
                    v->homeX=self->x;v->homeY=self->y;v->homeZ=self->z;
                    const uint64_t vg=v->guid;
                    g.addThreat(*v,guid,100);addThreat(vg,100);attackStart(*v,guid);attackStart(*self,vg);
                }
                stepping=false;next(0);break;
            // Varimathras won
            case 138:talk(26);next(5000);break;
            case 139:talk(27);next(2000);break;
            case 140:resume();break;
            case 141:next(8000);break;
            case 142:if(sylvanasFollow)setFacing(angleTo(sylvanasFollow));talk(28);next(3000);break;
            case 143:if(auto* s=sylvanasUnit()){g.npcMoveIdle(*s);g.npcMovePoint(*s,0,1289.48f,314.33f,-57.32f);/* Leap to Platform 56347: refused (jump effect), not cast */}next(10000);break;
            case 144: // SYLVANAS_SAY_THRONE_1, the facings; EMOTE_ONESHOT_SALUTE not shown
                if(auto* s=sylvanasUnit()){talkOf(*s,7);s->orientation=std::atan2(self->y-s->y,self->x-s->x);setFacing(angleTo(s->guid));}
                next(3000);break;
            case 145:talk(29);followThrall();resume();break;
            case 146:talk(30);next(3000);break;
            case 147: {
                for(size_t i=0;i<allianceForces.size();++i)
                    if(auto* a=summon(kSwSoldier,kAllianceSpawn[i+25].x,kAllianceSpawn[i+25].y,kAllianceSpawn[i+25].z,kAllianceSpawn[i+25].o,kLocalSummonManual,0)) {
                        allianceForces[i]=a->guid;g.npcSetUnitFlags(*a,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,true);
                        a->npcReactState=0;a->npcEmoteState=kEmoteStateReady2h;a->npcEmoteStateSet=true;
                    }
                if(auto* w=summon(kWrynn,1308.862f,381.809f,-66.044243f,0.f,kLocalSummonManual,0)) {
                    wrynn=w->guid;g.npcSetUnitFlags(*w,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,true);
                    w->npcEmoteState=kEmoteStateReady2h;w->npcEmoteStateSet=true;w->npcReactState=0;
                    g.npcMovePoint(*w,0,1302.543f,359.472f,-67.295f);
                }
                if(auto* j=summon(kJaina,1308.862f,381.809f,-66.044243f,0.f,kLocalSummonManual,0)) {
                    jainaG=j->guid;g.npcSetUnitFlags(*j,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,true);j->npcReactState=0;
                }
                next(6000);break;
            }
            // Wrynn's intro
            case 148:if(auto* w=creatureUnit(wrynn))talkOf(*w,26);next(15000);break; // WRYNN_SAY_THRONE_5
            case 149:if(auto* w=creatureUnit(wrynn))talkOf(*w,27);next(15000);break;
            case 150:if(auto* w=creatureUnit(wrynn))talkOf(*w,28);next(16500);break;
            case 151:if(auto* w=creatureUnit(wrynn))talkOf(*w,29);next(6000);break;
            // Wrynn's fight
            case 152:
                setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);
                if(auto* w=creatureUnit(wrynn)) {
                    g.npcSetUnitFlags(*w,kLocalUnitFlagImmuneToNpc,false);g.npcSetUnitFlags(*w,kLocalUnitFlagImmuneToPc,true);
                    w->npcReactState=2;g.addThreat(*w,guid,100);addThreat(w->guid,100);attackStart(*w,guid);
                }
                for(const auto a:allianceForces)if(auto* m=creatureUnit(a)) {
                    g.npcSetUnitFlags(*m,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);
                    m->npcReactState=2;g.addThreat(*m,guid,100);attackStart(*m,guid);
                }
                next(6000);break;
            case 153:if(auto* j=creatureUnit(jainaG)){g.npcMovePoint(*j,0,kAllianceWP[9].x,kAllianceWP[9].y,kAllianceWP[9].z);talkOf(*j,kJainaThrone2);}next(8000);break;
            case 154:if(auto* j=creatureUnit(jainaG))talkOf(*j,kJainaThrone3);next(5000);break; // DoCastAOE(SPELL_DEEPFREEZE): not carried (4.1690)
            case 155:despawnAllOf({kSwSoldier,kJaina,kWrynn},100.f);wrynn=0;jainaG=0;next(8000);break;
            case 156:talk(31);resume();break;
            case 157:talk(33);setStandState(kStandSit);next(3000);break;
            // Ending
            case 158:
                if(auto* sa=summon(kSaurfang,1297.574f,347.154f,-65.027f,0.f,kLocalSummonManual,0)){saurfang=sa->guid;sa->npcWalking=true;g.npcMovePoint(*sa,0,1300.862f,353.670f,-66.187f);}
                next(7000);break;
            case 159:
                if(auto* sa=creatureUnit(saurfang)){talkOf(*sa,0);if(!sa->npcBytes1Set){sa->npcBytes1=0;sa->npcBytes1Set=true;}sa->npcBytes1=(sa->npcBytes1&~0xFFu)|kStandSit;}
                next(6000);break;
            case 160:if(auto* sa=creatureUnit(saurfang))talkOf(*sa,1);next(6000);break;
            case 161:if(auto* sa=creatureUnit(saurfang))talkOf(*sa,2);completeForHorde();next(5000);break;
            case 162:talk(34);next(5000);break;
            case 163:
                setNpcFlags(g.npcEffectiveFlags(me())|1u|2u); // UNIT_NPC_FLAG_GOSSIP | UNIT_NPC_FLAG_QUESTGIVER
                talk(35);
                for(const uint32_t e:{uint32_t(kSylvanas),uint32_t(kSaurfang)})for(auto* c:creaturesWithEntryInRange(e,100.f)) {
                    if(c->npcSummonType)despawnIn(c->guid,120000);
                    else if(!c->npcDespawned){c->npcDespawnPending=true;c->npcDespawnDelayMs=120000;}
                }
                if(!self->npcDespawned){self->npcDespawnPending=true;self->npcDespawnDelayMs=120000;} // DespawnOrUnsummon(120s)
                stepping=false;next(0);break;
            default:break;
        }
    }
    void updateEscortAI(uint32_t diff) override {
        for(size_t i=0;i<despawns.size();) {
            if(despawns[i].second<=diff){if(auto* c=creatureUnit(despawns[i].first))despawnOrUnsummon(*c);despawns.erase(despawns.begin()+long(i));}
            else{despawns[i].second-=diff;++i;}
        }
        if(stepping) {
            if(phaseTimer<=diff)runStep();
            else phaseTimer-=diff;
        }
        if(self->npcDespawnPending||self->npcUnsummoned||!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t ev=events.execute()) {
            switch(ev) {
                case evChainLightning:doCastVictim(kChainLightning);events.schedule(evChainLightning,5000+urand(0,3000));break;
                case evLavaBurst:doCastVictim(kLavaBurst);events.schedule(evLavaBurst,3000+urand(0,2000));break;
                case evThunder:doCastSelf(kThunder);events.schedule(evThunder,15000);break;
                case evAggroSylvanas:if(victim())if(auto* s=sylvanasUnit())attackStart(*s,victim());events.schedule(evAggroSylvanas,2000);break;
                case evThrallBuff:doCastSelf(kThrallBuff);events.schedule(evThrallBuff,10000);break;
                default:break;
            }
        }
        doMeleeAttackIfReady();
    }
};

// port 32365 npc_lady_sylvanas_windrunner_bfu EasternKingdoms/zone_undercity.cpp
// Lady Sylvanas Windrunner on her skeletal horse (InitializeAI / JustRespawned); with a victim Black Arrow every
// 6-9 s (first 15 s), Shoot every 5-10 s (first 5 s), Multi-Shot every 10-13 s (first 6 s) and her buff once, 1 s after
// her reset.
// Deviations: CanAIAttack's Blight Slinger exception and her speed-increase immunity are not kept; Shriek of the
// Highborne (59514, every 3 s) is refused by the spell checker and not cast.
struct PortSylvanasBfu : LocalCreatureAI, bfu {
    enum : uint32_t { evBlackArrow=1, evShoot, evMultiShot, evSylvanasBuff };
    using LocalCreatureAI::LocalCreatureAI;
    void initializeAI() override {self->npcMountOverride=bfu::kModelSkeletonMount;self->npcMountSet=true;reset();}
    void reset() override {
        events.reset();
        events.schedule(evBlackArrow,15000);events.schedule(evShoot,5000);events.schedule(evMultiShot,6000);
        events.schedule(evSylvanasBuff,1000);
    }
    void updateAI(uint32_t diff) override {
        if(!victim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t ev=events.execute()) {
            switch(ev) {
                case evBlackArrow:doCastVictim(bfu::kBlackArrow);events.schedule(evBlackArrow,6000+urand(0,3000));break;
                case evShoot:doCastVictim(bfu::kShot);events.schedule(evShoot,5000+urand(0,5000));break;
                case evMultiShot:doCastVictim(bfu::kMultiShot);events.schedule(evMultiShot,10000+urand(0,3000));break;
                case evSylvanasBuff:doCastSelf(bfu::kSylvanasBuff,true);break;
                default:break;
            }
        }
        doMeleeAttackIfReady();
    }
};
