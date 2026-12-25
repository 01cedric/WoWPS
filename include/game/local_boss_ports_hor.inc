// Halls of Reflection (map 668), part one: the leader's intro, the spirit waves, Falric, Marwyn and the Frostsworn
// General (`// port <entry> <script> <source>`; tools/local_realm/creature_ports.json) at normal difficulty. The instance side
// (OnCreatureCreate, the waves, the wipe, SetBossState) is local_instance_ports.inc's Halls of Reflection section. 4.1481
// part two (below): the Lich King escape (npc_hor_lich_king, npc_hor_leader_second, the escape's summons) and the
// Spiritual Reflections' activation; the instance's "part two" section runs the outro. Not ported: the Battered Hilt /
// Quel'Delar quest event (Uther's and Quel'Delar's SmartAI with the instance's DATA_BATTERED_HILT steps, the area triggers
// 5632 / 5660 and the quest item 49766; DATA_BATTERED_HILT stays 0 here, so the leader's gossip is never held back by it).

/// SelectTargetFromPlayerList(maxdist, 0, true): a random living character of the instance within the distance.
static uint64_t localHorPlayerListTarget(const LocalRealmNpc& self,const std::vector<LocalRealmPlayer*>& players,float dist,uint32_t roll) {
    std::vector<uint64_t> out;
    for(const auto* p:players)if(p&&!p->dead&&p->health&&p->mapId==self.mapId&&p->instanceId==self.instanceId&&
        distance2(self.x,self.y,self.z,p->x,p->y,p->z)<=dist*dist)out.push_back(p->guid);
    return out.empty()?0:out[roll%out.size()];
}

// port 37223 npc_hor_leader Northrend/FrozenHalls/HallsOfReflection/halls_of_reflection.cpp
// port 37221 npc_hor_leader Northrend/FrozenHalls/HallsOfReflection/halls_of_reflection.cpp
// npc_hor_leaderAI (Lady Sylvanas Windrunner, Lady Jaina Proudmoore in an Alliance instance: OnCreatureCreate's
// UpdateEntry; NullCreatureAI). At its reset with the intro not done (PERSISTENT_DATA_INTRO): 10 s later it shows, 11 s
// later walks to SpawnPos (Jaina saying 0 first), 16 s later its first line (Jaina 1 / Sylvanas 0), 19 s later its gossip
// and quest flags. Its gossip (OnGossipHello / OnGossipSelect): option 0 with Deliverance from the Pit (24710 / 24712)
// complete or rewarded starts the intro, option 1 with Wrath of the Lich King (24500 / 24802) complete or rewarded the short
// one; either removes the flags. The intro: the walk to the throne, Loralen (Koreln) shown walking along; the Alliance
// dialogue with Uther (Jaina 2..10, Uther 0..8) or the Horde one (Sylvanas 1..7, Uther 9..15) on the reference's timers,
// Frostmourne's case opening; then the Lich King's entrance (his lines 0..2), Uther's despawn, Falric and Marwyn shown
// walking in (5 and 5 / 6), the instance's ACTION_SHOW_TRASH, its last line (Jaina 11 / Sylvanas 8), Loralen's walk out,
// both out of sight, the doors shut and 3 s later Loralen killed at LoralenDeadPos and the instance's DATA_INTRO (the first
// wave). The short version skips the dialogue and Uther. Not reproduced: the emotes, sheath and emote states, run speeds,
// LoadEquipment, Frostmourne's phase change and the cosmetic casts (70667 Frostmourne spawn sound, 72711 Summon Souls,
// 70693 Uther despawn (its SendPlaySpellVisual kit is sent, P20 LAN272), 72729 Frostmourne equip and 72523 Shadowmourne visual are not carried by this port).
struct PortHorLeader : LocalCreatureAI {
    enum : uint32_t { kMap=668, kJaina=37221, kUther=37225, kLichKingEvent=37226, kFalric=38112, kMarwyn=38113,
                      kLoralen=37779, kKoreln=37582, kGoFrostmourne=202302, kGoArthasDoor=197341, kGoFrontDoor=201976,
                      kMenuSylvanas=10950, kMenuJaina=11031, kQuestPitA=24710, kQuestPitH=24712, kQuestWrathA=24500, kQuestWrathH=24802,
                      kDataIntro=4, kActionShowTrash=11 };
    enum : uint32_t { evPreIntro1=1, evPreIntro2, evPreIntro3, evTalkLeader1, evEmoteLeader1, evStartIntro, evSkipIntro,
                      evLoralenMove1, evLoralenMove2,
                      evA1, evA2, evA3, evA4, evA5, evA6, evA7, evA8, evA9, evA10, evA11, evA12, evA13, evA14, evA15, evA16, evA17,
                      evA18, evA19,
                      evH2, evH2_1, evH3, evH3_1, evH3_2, evH4, evH5, evH6, evH7, evH8, evH9, evH10, evH11, evH12, evH13, evH14, evH15,
                      evLk1, evLk1_1, evLk1_2, evLk1_3, evLk2, evLk2_1, evLk3, evLk4, evLk4_2, evLk4_3, evLk5, evLk5_1, evLk5_2,
                      evLk5_3, evLk6, evLk7, evLk8, evLk9, evLk10, evLk11, evLk12, evLk13, evEnd, evEndSet };
    static constexpr float kSpawnPos[3]={5263.22412f,1950.95544f,707.695862f}, kMoveThrone[3]={5306.98535f,1998.10302f,709.341187f},
        kLoralenMiddle[3]={5274.25634f,1976.04760f,707.694763f}, kLoralenFollow[3]={5283.29296f,1992.43078f,707.694763f},
        kLoralenLk1[3]={5292.94921f,2008.25451f,707.695801f}, kLoralenLk2[3]={5298.94335f,2016.37097f,707.695801f},
        kLoralenLk3[3]={5336.94044f,2040.21814f,707.695801f}, kLoralenLkFinal[3]={5361.96777f,2065.68310f,707.693848f},
        kLoralenDead[4]={5369.71289f,2083.6330f,707.695129f,0.188739f},
        kLkMiddle[3]={5333.48437f,2032.02648f,707.695679f}, kLkThrone[3]={5312.79638f,2010.07141f,709.3942183f},
        kLkAway[3]={5400.069824f,2102.7131689f,707.69525f};
    using LocalCreatureAI::LocalCreatureAI;
    bool shortver=false;
    bool jaina() const {return self->entry==kJaina;}
    LocalRealmNpc* creature(uint32_t e){return me().instanceId?g.instanceCreature(kMap,me().instanceId,e):nullptr;}
    LocalRealmNpc* loralen(){if(auto* l=creature(kLoralen))return l;return creature(kKoreln);}
    void say(LocalRealmNpc* m,uint8_t group){if(m)talkOf(*m,group);}
    void initializeAI() override {sightAggro=false;setReactState(0);reset();}
    void reset() override {
        shortver=false;events.reset();
        if(me().instanceId&&!g.horPersistent(me().instanceId,0)) {
            events.schedule(evPreIntro1,10000);events.schedule(evPreIntro2,11000);
            events.schedule(evEmoteLeader1,16000);events.schedule(evTalkLeader1,16000);events.schedule(evPreIntro3,19000);
        }
    }
    void moveInLineOfSight(uint64_t) override {}
    static bool questDone(const LocalRealmPlayer& p,uint32_t quest) {
        return std::any_of(p.quests.begin(),p.quests.end(),[&](const auto& q){return q.id==quest&&(q.status==LocalQuestStatus::Complete||q.status==LocalQuestStatus::Rewarded);});
    }
    bool hasGossip() const {return (g.npcEffectiveFlags(*self)&1u)!=0;}
    bool gossipHello(uint64_t player) override {
        auto* p=playerUnit(player);if(!p)return false;
        if(!hasGossip())return true;
        const uint32_t menu=jaina()?kMenuJaina:kMenuSylvanas;
        // a Battered Hilt event running (DATA_BATTERED_HILT without BHSF_FINISHED) holds the options back.
        const uint32_t bhd=g.horBatteredHilt(me().instanceId);const bool canStart=!bhd||(bhd&4u);
        const bool start=canStart&&questDone(*p,jaina()?kQuestPitA:kQuestPitH),skip=canStart&&questDone(*p,jaina()?kQuestWrathA:kQuestWrathH);
        const uint32_t text=g.gossipTextId(*p,*self,menu);
        if(start&&skip)sendGossipPage(*p,menu,{0,1},text,true);
        else if(start)sendGossipPage(*p,menu,{0},text,true);
        else if(skip)sendGossipPage(*p,menu,{1},text,true);
        else sendGossipPage(*p,menu,{},text,true);
        return true;
    }
    void gossipSelect(uint64_t player,uint32_t,uint32_t option) override {
        auto* p=playerUnit(player);if(!p||!hasGossip()||!me().instanceId)return;
        if(const uint32_t bhd=g.horBatteredHilt(me().instanceId);bhd&&!(bhd&4u))return; // 4.1685
        g.horHilt(me().instanceId,1); // 4.1685 SetData(DATA_BATTERED_HILT, 1): the event never runs after the intro
        g.gossipClose(*p);
        if(option==0)doAction(0);else if(option==1)doAction(1);else return;
        setNpcFlags(g.npcEffectiveFlags(*self)&~3u); // RemoveNpcFlag(GOSSIP | QUESTGIVER)
    }
    void doAction(int32_t action) override {
        if(action==0)events.schedule(evStartIntro,0);      // ACTION_START_INTRO
        else if(action==1)events.schedule(evSkipIntro,0);  // ACTION_SKIP_INTRO
    }
    void showBoss(uint32_t e,float x,float y,float z,float o,const float* to) {
        auto* b=creature(e);if(!b)return;
        b->x=x;b->y=y;b->z=z;b->orientation=o;g.npcMoveIdle(*b); // UpdatePosition + StopMovingOnCurrentPos
        b->npcHidden=false;
        if(!b->dead){b->npcWalking=true;g.npcMovePoint(*b,0,to[0],to[1],to[2]);}
    }
    void updateAI(uint32_t diff) override {
        events.update(diff);
        const uint32_t inst=me().instanceId;
        if(!inst)return;
        switch(events.execute()) {
            case 0:break;
            case evPreIntro1:setVisible(true);break;
            case evPreIntro2:if(jaina())talk(0);movePoint(0,kSpawnPos[0],kSpawnPos[1],kSpawnPos[2]);break;
            case evTalkLeader1:talk(jaina()?1:0);break;
            case evEmoteLeader1:break; // EMOTE_ONESHOT_EXCLAMATION
            case evPreIntro3:setNpcFlags(g.npcEffectiveFlags(*self)|3u);break;
            case evStartIntro:
                shortver=false;movePoint(0,kMoveThrone[0],kMoveThrone[1],kMoveThrone[2]);
                if(auto* l=loralen()){l->npcHidden=false;l->npcWalking=true;g.npcMovePoint(*l,0,kLoralenMiddle[0],kLoralenMiddle[1],kLoralenMiddle[2]);}
                if(jaina())events.schedule(evA1,10000);
                else{events.schedule(evH2,9000);events.schedule(evLoralenMove1,24000);events.schedule(evLoralenMove2,32000);}
                break;
            case evSkipIntro:
                shortver=true;movePoint(0,kMoveThrone[0],kMoveThrone[1],kMoveThrone[2]);
                if(auto* l=loralen())g.npcMovePoint(*l,0,kLoralenFollow[0],kLoralenFollow[1],kLoralenFollow[2]);
                events.schedule(evLk1,0);
                break;
            // A2 intro
            case evA1:talk(2);events.schedule(evA2,5000);break;
            case evA2:talk(3);events.schedule(evA3,10000);break;
            case evA3:g.instanceHandleGameObject(kMap,inst,kGoFrostmourne,true);events.schedule(evA4,10000);break;
            case evA4:if(auto* u=creature(kUther))u->npcHidden=false;events.schedule(evA5,2000);break;
            case evA5:if(auto* u=creature(kUther)){say(u,0);events.schedule(evA6,3000);}break;
            case evA6:talk(4);events.schedule(evA7,6000);break;
            case evA7:say(creature(kUther),1);events.schedule(evA8,6500);break;
            case evA8:talk(5);events.schedule(evA9,2000);break;
            case evA9:say(creature(kUther),2);events.schedule(evA10,9000);break;
            case evA10:talk(6);events.schedule(evA11,5000);break;
            case evA11:say(creature(kUther),3);events.schedule(evA12,11000);break;
            case evA12:talk(7);events.schedule(evA13,4000);break;
            case evA13:say(creature(kUther),4);events.schedule(evA14,12500);break;
            case evA14:talk(8);events.schedule(evA15,10000);break;
            case evA15:say(creature(kUther),5);events.schedule(evA16,24000);break;
            case evA16:say(creature(kUther),6);events.schedule(evA17,4000);break;
            case evA17:talk(9);events.schedule(evA18,2000);break;
            case evA18:say(creature(kUther),7);events.schedule(evA19,11000);break;
            case evA19:talk(10);events.schedule(evLk1,2000);break;
            // H2 intro
            case evLoralenMove1:if(auto* l=loralen())g.npcMovePoint(*l,0,kLoralenFollow[0],kLoralenFollow[1],kLoralenFollow[2]);break;
            case evLoralenMove2:break; // EMOTE_ONESHOT_KNEEL
            case evH2:talk(1);events.schedule(evH2_1,7500);break;
            case evH2_1:talk(2);events.schedule(evH3,2000);break;
            case evH3:events.schedule(evH3_1,5000);break; // SPELL_SUMMON_SOULS (72711, cosmetic)
            case evH3_1:g.instanceHandleGameObject(kMap,inst,kGoFrostmourne,true);events.schedule(evH3_2,3000);break;
            case evH3_2:events.schedule(evH4,2000);break;
            case evH4:if(auto* u=creature(kUther))u->npcHidden=false;events.schedule(evH5,7000);break;
            case evH5:say(creature(kUther),9);events.schedule(evH6,11000);break;
            case evH6:talk(3);events.schedule(evH7,2500);break;
            case evH7:say(creature(kUther),10);events.schedule(evH8,9000);break;
            case evH8:talk(4);events.schedule(evH9,5000);break;
            case evH9:say(creature(kUther),11);events.schedule(evH10,20000);break;
            case evH10:talk(5);events.schedule(evH11,3000);break;
            case evH11:say(creature(kUther),12);events.schedule(evH12,21500);break;
            case evH12:talk(6);events.schedule(evH13,3500);break;
            case evH13:say(creature(kUther),13);events.schedule(evH14,12500);break;
            case evH14:say(creature(kUther),14);events.schedule(evH15,8000);break;
            case evH15:talk(7);events.schedule(evLk1,2000);break;
            // the Lich King's entrance, common to both
            case evLk1:
                if(auto* lk=creature(kLichKingEvent)) {
                    g.instanceHandleGameObject(kMap,inst,kGoArthasDoor,true);
                    lk->npcHidden=false;g.npcMovePoint(*lk,0,kLkMiddle[0],kLkMiddle[1],kLkMiddle[2]);
                }
                if(!shortver)say(creature(kUther),jaina()?8:15);
                events.schedule(evLk1_1,9000);events.schedule(evLk1_2,3000);events.schedule(evLk1_3,6000);events.schedule(evLk2,12000);
                break;
            case evLk1_1:say(creature(kLichKingEvent),0);break;
            case evLk1_2:if(!shortver)if(auto* u=creature(kUther))u->orientation=0.89f;break; // EMOTE_STATE_COWER
            case evLk1_3:g.instanceHandleGameObject(kMap,inst,kGoArthasDoor,false);break;
            case evLk2:
                if(!shortver)if(auto* lk=creature(kLichKingEvent)){lk->npcHidden=false;g.npcMovePoint(*lk,0,kLkThrone[0],kLkThrone[1],kLkThrone[2]);}
                events.schedule(evLk2_1,1000);
                break;
            case evLk2_1: // SPELL_UTHER_DESPAWN (70693, cosmetic); P20 LAN272 its SendPlaySpellVisual(70693) to Uther's set first
                if(!shortver)if(auto* u=creature(kUther))g.setNotice(kLocalNoticeSpellVisual,u->guid,0,70693u,*u);
                events.schedule(evLk3,2000);break;
            case evLk3:if(!shortver)if(auto* u=creature(kUther))u->npcHidden=true;events.schedule(evLk4,6000);break;
            case evLk4:say(creature(kLichKingEvent),1);events.schedule(evLk4_2,10000);break;
            case evLk4_2:
                if(creature(kLichKingEvent)){g.instanceHandleGameObject(kMap,inst,kGoFrostmourne,false);events.schedule(evLk4_3,1750);}
                events.schedule(evLk5,6000);
                break;
            case evLk4_3:break; // Frostmourne's SetPhaseMask(2)
            case evLk5:
                showBoss(kFalric,5274.9f,2039.2f,709.319f,5.4619f,g.horFalricMovePos());
                showBoss(kMarwyn,5343.77f,1973.86f,709.319f,2.35173f,g.horMarwynMovePos());
                events.schedule(evLk5_1,0);events.schedule(evLk5_2,7000);events.schedule(evLk5_3,0);events.schedule(evLk6,11000);
                break;
            case evLk5_1:say(creature(kLichKingEvent),2);break;
            case evLk5_2:if(auto* lk=creature(kLichKingEvent))g.npcMovePoint(*lk,0,kLkAway[0],kLkAway[1],kLkAway[2]);break;
            case evLk5_3:if(auto* l=loralen())l->npcWalking=false;break;
            case evLk6:say(creature(kFalric),5);events.schedule(evLk7,2000);break;
            case evLk7:say(creature(kMarwyn),5);events.schedule(evLk8,3000);break;
            case evLk8:
                if(auto* f=creature(kFalric)) {
                    say(f,6);
                    g.horSetData(inst,kActionShowTrash,1);
                    g.instanceHandleGameObject(kMap,inst,kGoArthasDoor,true);
                }
                events.schedule(evLk9,6000);
                break;
            case evLk9:
                if(jaina())talk(11);
                else{talk(8);movePoint(0,kLkAway[0],kLkAway[1],kLkAway[2]);}
                if(auto* l=loralen())g.npcMovePoint(*l,0,kLoralenLk1[0],kLoralenLk1[1],kLoralenLk1[2]);
                events.schedule(evLk10,1500);
                break;
            case evLk10:if(auto* l=loralen())g.npcMovePoint(*l,0,kLoralenLk2[0],kLoralenLk2[1],kLoralenLk2[2]);events.schedule(evLk11,2000);break;
            case evLk11:if(auto* l=loralen())g.npcMovePoint(*l,0,kLoralenLk3[0],kLoralenLk3[1],kLoralenLk3[2]);events.schedule(evLk12,5500);break;
            case evLk12:
                if(auto* lk=creature(kLichKingEvent))lk->npcHidden=true;
                if(auto* l=loralen())g.npcMovePoint(*l,0,kLoralenLkFinal[0],kLoralenLkFinal[1],kLoralenLkFinal[2]);
                events.schedule(evLk13,2000);
                break;
            case evLk13:setVisible(false);events.schedule(evEnd,2500);break;
            case evEnd:
                g.instanceHandleGameObject(kMap,inst,kGoArthasDoor,false);
                g.instanceHandleGameObject(kMap,inst,kGoFrontDoor,false);
                events.schedule(evEndSet,3000);
                break;
            case evEndSet:
                if(auto* l=loralen()) {
                    l->x=kLoralenDead[0];l->y=kLoralenDead[1];l->z=kLoralenDead[2];l->orientation=kLoralenDead[3];g.npcMoveIdle(*l);
                    l->npcHidden=false;
                    if(!l->dead)g.npcKillSelf(*l,players());
                }
                g.horSetData(inst,kDataIntro,kLocalBossDone);
                break;
            default:break;
        }
    }
};

// port 38175 npc_ghostly_priest Northrend/FrozenHalls/HallsOfReflection/halls_of_reflection.cpp
// port 38172 npc_phantom_mage Northrend/FrozenHalls/HallsOfReflection/halls_of_reflection.cpp
// port 38567 npc_phantom_hallucination Northrend/FrozenHalls/HallsOfReflection/halls_of_reflection.cpp
// port 38176 npc_tortured_rifleman Northrend/FrozenHalls/HallsOfReflection/halls_of_reflection.cpp
// the spirit wave creatures not yet ported (the Shadowy Mercenary and the Spectral Footman are 4.1458's, in
// local_instance_npc_ports.inc, whose shared frame now also keeps the wave evade below). DoAction(1) (the instance's StartNextWave): SetInCombatWithZone, then AttackStart on the
// farthest of its threat list. AttackStart is refused while out of sight or not selectable. Their death: one in ten says
// SAY_WAVE_DEATH (0). Their evade with a wave running leaves them selectable and attackable. Their rotations (the
// reference's timers, casts held while casting, feared, stunned or confused):
//   Ghostly Priest  Shadow Word: Pain at a character within 40 yd every 5 s (first 5 s), Circle of Destruction within 10 yd
//                   every 12 s (8 s), Cower in Fear within 20 yd every 10 s, Dark Mending at the lowest friend missing 20000
//                   health within 35 yd every 6 s, else retried 3 s later (first 8 s).
//   Phantom Mage    Fireball at its victim every 6 s (3 s), Flamestrike at its victim every 15 s (6 s), Frostbolt within 40 yd
//                   every 9 s, Chains of Ice within 100 yd every 12 s, at 40 s once a Phantom Hallucination (30 s timed
//                   despawn) and Hallucination 72343 on itself.
//   Hallucination   the mage's rotation; two updates after its summon SetInCombatWithZone; its death casts 72344; its evade
//                   unsummons it.
//   Rifleman        Cursed Arrow every 10 s, Frost Trap every 30 s (15 s), Ice Shot within 40 yd every 8 s (15 s); its
//                   swing is Shoot (72208, DoSpellAttackIfReady).
// Refused by the generator, so their casts do nothing here (the timers run as the reference's): Circle of Destruction
// (72320, a school damage plus SPELL_EFFECT 98 at a destination), Hallucination 72343 (the clone visual's aura effects)
// and Frost Trap (72215, a summoned trap object of a kind the generator does not carry).
struct PortHorWaveTrash : LocalCreatureAI {
    enum : uint32_t { kPriest=38175, kMage=38172, kHallucination=38567, kRifleman=38176,
                      kSwPain=72318, kCircle=72320, kCower=72321, kDarkMending=72322, kFireball=72163, kFlamestrike=72169,
                      kFrostbolt=72166, kChains=72120, kHallucinationClone=72343, kHallucination2=72344,
                      kShoot=72208, kCursedArrow=72222, kFrostTrap=72215, kIceShot=72268 };
    enum : uint32_t { evSwPain=1, evCircle, evCower, evDarkMending, evFireball, evFlamestrike, evFrostbolt, evChains, evHallucination,
                      evCursedArrow, evFrostTrap, evIceShot };
    using LocalCreatureAI::LocalCreatureAI;
    uint8_t numOfUpd=2; // npc_phantom_hallucination
    bool mageKind() const {return entry==kMage||entry==kHallucination;}
    uint64_t listTarget(float dist){return localHorPlayerListTarget(*self,players(),dist,urand(0,0xffff));}
    void reset() override {events.reset();}
    void doAction(int32_t action) override {
        if(action!=1)return;
        setInCombatWithZone();
        if(const uint64_t t=selectTarget(Select::MaxDistance,0,0.f,true))attackTo(t);
    }
    bool selectable() const {return !self->npcHidden&&!(g.npcUnitFlags(*self)&kLocalUnitFlagNotSelectable);}
    void attackTo(uint64_t t){if(selectable())attackStart(me(),t);}
    void justEngagedWith(uint64_t) override {
        switch(entry) {
            case kPriest:events.schedule(evSwPain,5000);events.schedule(evCircle,8000);events.schedule(evCower,10000);events.schedule(evDarkMending,8000);break;
            case kMage:case kHallucination:
                events.schedule(evFireball,3000);events.schedule(evFlamestrike,6000);events.schedule(evFrostbolt,9000);
                events.schedule(evChains,12000);events.schedule(evHallucination,40000);break;
            case kRifleman:events.schedule(evCursedArrow,10000);events.schedule(evFrostTrap,15000);events.schedule(evIceShot,15000);break;
            default:break;
        }
    }
    void justDied(uint64_t) override {
        if(entry==kHallucination){doCastAOE(kHallucination2);return;}
        if(!urand(0,9))talk(0);
    }
    void enterEvadeMode() override {
        if(entry==kHallucination) {
            if(numOfUpd)return;
            LocalCreatureAI::enterEvadeMode();
            despawnOrUnsummon(me());
            return;
        }
        LocalCreatureAI::enterEvadeMode();
        if(me().instanceId&&g.horWaveNumber(me().instanceId))
            setUnitFlag(kLocalUnitFlagNotSelectable|kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);
    }
    void updateAI(uint32_t diff) override {
        if(entry==kHallucination&&numOfUpd){if(--numOfUpd==0)setInCombatWithZone();return;}
        if(!updateVictim())return;
        events.update(diff);
        if(casting()||localNpcStunned(*self))return; // HasUnitState(CASTING) / fear, charm, frozen, stunned, confused
        switch(events.execute()) {
            case evSwPain:if(const auto t=listTarget(40.f))doCast(t,kSwPain);events.schedule(evSwPain,5000);break;
            case evCircle:if(const auto t=listTarget(10.f))doCast(t,kCircle);events.schedule(evCircle,12000);break;
            case evCower:if(const auto t=listTarget(20.f))doCast(t,kCower);events.schedule(evCower,10000);break;
            case evDarkMending:
                if(auto* t=doSelectLowestHpFriendly(35.f,dungeonMode(20000u,35000u))){ // 4.1707 DUNGEON_MODE(20000, 35000)
                   doCast(t->guid,kDarkMending);events.schedule(evDarkMending,6000);}
                else events.schedule(evDarkMending,3000);
                break;
            case evFireball:doCastVictim(kFireball);events.schedule(evFireball,6000);break;
            case evFlamestrike:doCastVictim(kFlamestrike);events.schedule(evFlamestrike,15000);break;
            case evFrostbolt:if(const auto t=listTarget(40.f))doCast(t,kFrostbolt);events.schedule(evFrostbolt,9000);break;
            case evChains:if(const auto t=listTarget(100.f))doCast(t,kChains);events.schedule(evChains,12000);break;
            case evHallucination:
                summon(kHallucination,me().x,me().y,me().z,me().orientation,kLocalSummonTimed,30000);
                doCastSelf(kHallucinationClone,true);
                break;
            case evCursedArrow:doCastVictim(kCursedArrow);events.schedule(evCursedArrow,10000);break;
            case evFrostTrap:doCastAOE(kFrostTrap);events.schedule(evFrostTrap,30000);break;
            case evIceShot:if(const auto t=listTarget(40.f))doCast(t,kIceShot);events.schedule(evIceShot,8000);break;
            default:break;
        }
        // DoSpellAttackIfReady(SPELL_SHOOT): the rifleman's swing is its Shoot, in range and ready.
        if(entry==kRifleman){if(attackReady()&&victim()&&doCastVictim(kShoot))self->attackTimer=2.f;return;}
        doMeleeAttackIfReady();
    }
};

// port 38112 boss_falric Northrend/FrozenHalls/HallsOfReflection/boss_falric.cpp
// port 38113 boss_marwyn Northrend/FrozenHalls/HallsOfReflection/boss_marwyn.cpp
// boss_falric / boss_marwyn (BossAI DATA_FALRIC 0 / DATA_MARWYN 1; RegisterHallsOfReflectionCreatureAI, which
// patch_instance_scripts.py does not read as a boss registration, so the port sets its boss state itself). At their reset
// immune to all (Falric unrooted, his Hopelessness count 0); the instance's DoAction(1) (wave 5 / 10): SAY_AGGRO, 8 s later
// attackable by characters and SetInCombatWithZone; an evade before then resets them. Engaged (IN_PROGRESS, attackable):
//   Falric  Quivering Strike at his victim every 5 s (first 5 s); Impending Despair at a character within 45 yd with his
//           line every 12 s (11 s); Defiling Horror with his line every 20 s (20 s), rooted 4 s and the other events
//           delayed to at least 5 s; Hopelessness 72395 / 72396 / 72397 below 67 / 34 / 11 % (no melee while rooted).
//   Marwyn  Obliterate at her victim in melee range every 15 s, else retried 3 s later (first 15 s); Well of Corruption at a
//           character within 40 yd with her line every 13 s; Corrupted Flesh with her line every 20 s; Shared Suffering
//           at a character within 200 yd every 15 s (first 5 s, triggered).
// Their death says SAY_DEATH and sets DONE; a slain character SAY_SLAY. Refused by the generator, so these casts do nothing
// here (the events, their lines and timers run): Hopelessness 72395 / 72396 / 72397 (SPELL_EFFECT_APPLY_AREA_AURA_ENEMY),
// Well of Corruption 72362 (a persistent area at a destination) and Shared Suffering 72368 (spell_hor_shared_suffering_aura's
// dispel damage 72373 is a script the generator does not carry); with Hopelessness refused, its RemoveOwnedAura has
// nothing to remove.
struct PortHorFalricMarwyn : LocalCreatureAI {
    enum : uint32_t { kFalric=38112, kQuiveringStrike=72422, kImpendingDespair=72426, kDefilingHorror=72435,
                      kObliterate=72360, kWellOfCorruption=72362, kCorruptedFlesh=72363, kSharedSuffering=72368,
                      evQuivering=1, evDespair, evHorror, evUnroot, evObliterate, evWell, evFlesh, evSuffering, evStart };
    static constexpr uint32_t kHopelessness[3]={72395,72396,72397};
    using LocalCreatureAI::LocalCreatureAI;
    uint8_t hopelessnessCount=0;bool startingFight=false;uint32_t startMs=0;
    bool falric() const {return entry==kFalric;}
    uint32_t bossId() const {return falric()?0u:1u;}
    uint64_t listTarget(float dist){return localHorPlayerListTarget(*self,players(),dist,urand(0,0xffff));}
    void initializeAI() override {reset();}
    void reset() override {
        if(self->dead||engaged())return;
        events.reset();
        if(me().instanceId&&bossState(bossId())!=kLocalBossDone)setBossState(bossId(),kLocalBossNotStarted);
        hopelessnessCount=0;startingFight=false;startMs=0;
        setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,true);
        self->npcRooted=false;
    }
    void justEngagedWith(uint64_t) override {
        doZoneInCombat();
        if(me().instanceId)setBossState(bossId(),kLocalBossInProgress);
        setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);
        if(falric()){events.schedule(evQuivering,5000);events.schedule(evDespair,11000);events.schedule(evHorror,20000);}
        else{events.schedule(evObliterate,15000);events.schedule(evWell,13000);events.schedule(evFlesh,20000);events.schedule(evSuffering,5000);}
    }
    void doAction(int32_t action) override {
        if(action!=1)return;
        talk(0);startingFight=true;startMs=8000;
    }
    void justDied(uint64_t) override {
        events.reset();
        if(me().instanceId)setBossState(bossId(),kLocalBossDone);
        talk(2);
    }
    void killedUnit(uint64_t victim) override {if(playerUnit(victim))talk(1);}
    void enterEvadeMode() override {
        self->npcRooted=false;
        LocalCreatureAI::enterEvadeMode();
        if(me().instanceId&&bossState(bossId())!=kLocalBossDone)setBossState(bossId(),kLocalBossNotStarted);
        if(startingFight){startingFight=false;startMs=0;}
        reset();
    }
    void preUpdate(uint32_t diff) override {
        if(!startMs)return; // the m_Events offset of DoAction(1)
        if(startMs>diff){startMs-=diff;return;}
        startMs=0;startingFight=false;
        setUnitFlag(kLocalUnitFlagImmuneToPc,false);
        setInCombatWithZone();
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evQuivering:doCastVictim(kQuiveringStrike);events.repeat(5000);break;
            case evDespair:if(const auto t=listTarget(45.f)){talk(3);doCast(t,kImpendingDespair);}events.repeat(12000);break;
            case evHorror:
                talk(4);doCastAOE(kDefilingHorror);self->npcRooted=true;
                events.delayEventsToMax(5000,0);events.schedule(evUnroot,4000);events.repeat(20000);
                break;
            case evUnroot:self->npcRooted=false;break;
            case evObliterate:
                if(withinMeleeRange(victim())){doCastVictim(kObliterate);events.repeat(15000);}else events.repeat(3000);
                break;
            case evWell:talk(4);if(const auto t=listTarget(40.f))doCast(t,kWellOfCorruption);events.repeat(13000);break;
            case evFlesh:talk(3);doCastAOE(kCorruptedFlesh);events.repeat(20000);break;
            case evSuffering:if(const auto t=listTarget(200.f))doCast(t,kSharedSuffering,true);events.repeat(15000);break;
            default:break;
        }
        if(falric()&&((hopelessnessCount==0&&healthBelowPct(67))||(hopelessnessCount==1&&healthBelowPct(34))||(hopelessnessCount==2&&healthBelowPct(11)))) {
            doCastAOE(kHopelessness[hopelessnessCount],true);
            ++hopelessnessCount;
        }
        if(!self->npcRooted)doMeleeAttackIfReady();
    }
};

// port 36723 boss_frostsworn_general Northrend/FrozenHalls/HallsOfReflection/halls_of_reflection.cpp
// boss_frostsworn_general: out of sight and passive until Marwyn is DONE (the instance's OnCreatureCreate and
// SetBossState). Engaged: SAY_FROSTSWORN_GENERAL_AGGRO (0), Throw Shield at a character within 40 yd every 10 s (first
// 6 s); farther than 30 yd from home it evades. Its death: SAY_FROSTSWORN_GENERAL_DEATH (1) and the instance's
// DATA_FROSTSWORN_GENERAL DONE. 4.1481 the Spiritual Reflections: its engage sends ACTION_SPIRITUAL_REFLECTIONS_COPY,
// 8 s later Summon Reflections (69223) and ACTION_SPIRITUAL_REFLECTIONS_ACTIVATE, its evade ACTION_SPIRITUAL_REFLECTIONS_HIDE
// (the instance's part two; the reflections do not take the characters' looks, see there).
struct PortHorFrostswornGeneral : LocalCreatureAI {
    enum : uint32_t { kThrowShield=69222, kSummonReflectionsDummy=69223, kDataFrostswornGeneral=5, kActionReflectionsCopy=12,
                      kActionReflectionsActivate=13, kActionReflectionsHide=14, evThrowShield=1, evActivateReflections };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reset();}
    void justEngagedWith(uint64_t) override {
        talk(0);events.schedule(evActivateReflections,8000);events.schedule(evThrowShield,6000);
        if(me().instanceId)g.horSetData(me().instanceId,kActionReflectionsCopy,1);
    }
    void enterEvadeMode() override {
        if(me().instanceId)g.horSetData(me().instanceId,kActionReflectionsHide,1);
        LocalCreatureAI::enterEvadeMode();
    }
    void justDied(uint64_t) override {talk(1);if(me().instanceId)g.horSetData(me().instanceId,kDataFrostswornGeneral,kLocalBossDone);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(distanceFromHome()>30.f){enterEvadeModeOf(me());return;}
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evThrowShield:
                if(const auto t=localHorPlayerListTarget(*self,players(),40.f,urand(0,0xffff)))doCast(t,kThrowShield);
                events.schedule(evThrowShield,10000);
                break;
            case evActivateReflections:
                doCastAOE(kSummonReflectionsDummy);
                if(me().instanceId)g.horSetData(me().instanceId,kActionReflectionsActivate,1);
                break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// ---------------------------------------------------------------- part two (4.1481)
/// 4.1481 halls_of_reflection.h positions of the escape (used by the instance's part two as well).
struct HallsOfReflectionPartTwo {
    static constexpr float kLeaderEscape[4]={5576.80566f,2235.55004f,733.012268f,2.782125f};
    static constexpr float kWalkCaveIn[3]={5267.594238f,1678.750000f,784.302856f};
    static constexpr float kAllyChest[4]={5194.341797f,1611.271484f,806.408569f,0.907936f};
    static constexpr float kHordeChest[4]={5215.394531f,1569.726074f,819.149048f,1.151754f};
    static constexpr uint8_t kPathWpCount=19;
    static constexpr uint8_t kWpStop[6]={0,5,8,10,14,18};
    static constexpr float kPath[19][4]={
        {5588.055664f,2229.327393f,733.011353f,5.440755f},{5605.567383f,2203.448486f,731.304626f,5.059827f},
        {5607.415039f,2189.225098f,731.022217f,4.203760f},{5598.958984f,2169.660156f,730.919800f,4.093812f},
        {5586.018066f,2149.685303f,731.090759f,4.093815f},{5558.182617f,2103.950928f,731.263000f,4.239113f},
        {5534.202637f,2054.254150f,731.131165f,4.360846f},{5526.244629f,2023.878540f,732.408264f,4.419744f},
        {5513.573242f,1996.611206f,735.115723f,4.239110f},{5478.590820f,1938.773315f,741.926697f,4.168423f},
        {5456.632324f,1902.801025f,747.220886f,4.058471f},{5423.630371f,1858.672363f,754.901367f,4.078105f},
        {5402.314453f,1829.705811f,758.029907f,3.932807f},{5374.380371f,1802.807007f,760.831238f,3.897464f},
        {5340.560059f,1772.791016f,766.478149f,3.760019f},{5318.707031f,1750.379395f,771.635132f,3.944588f},
        {5297.951660f,1725.419067f,778.211548f,4.121302f},{5279.251953f,1697.474365f,785.700256f,4.152715f},
        {5262.773926f,1669.980103f,784.301697f,1.015049f}};
};
/// 4.1481 Movement::MoveSplinePath through a list of points (the escape path): one point move after the other (ids 100+),
/// the path's end reported once (ESCORT_MOTION_TYPE with the spline finalized).
struct LocalHorPathMover {
    std::vector<std::array<float,3>> points;size_t next=0;bool running=false;
    void start(LocalRealmNpc& m,LocalCreatureAI& ai,std::vector<std::array<float,3>> pts) {
        points=std::move(pts);next=0;running=!points.empty();
        if(running){m.npcWalking=false;ai.movePoint(100,points[0][0],points[0][1],points[0][2]);}
    }
    void stop(){points.clear();next=0;running=false;}
    /// true when the last point is reached.
    bool inform(LocalCreatureAI& ai,uint32_t type,uint32_t id) {
        if(!running||type!=kLocalMotionPoint||id!=100+next)return false;
        if(++next>=points.size()){running=false;return true;}
        ai.movePoint(uint32_t(100+next),points[next][0],points[next][1],points[next][2]);
        return false;
    }
};

// port 36954 npc_hor_lich_king Northrend/FrozenHalls/HallsOfReflection/halls_of_reflection.cpp
// npc_hor_lich_king (NullCreatureAI). It keeps 3/4 of its health whenever it drops below 70 %. Its reset clears its
// wall count and events and starts its 1 s combat check.
// DoAction(ACTION_START_LK_FIGHT_REAL) (the second leader's run): 1.5 s later it runs along the path's first three points.
// At that path's end (no wall yet) it says SAY_LK_IW_1 and faces the first Ice Wall Target (Summon Ice Wall 69768 is
// refused: no wall object); 4 s later:
//   * Remorseless Winter on itself with SAY_LK_WINTER;
//   * the path's points 3..17;
//   * 1 s later the first wall's summons.
// Each wall's summons, on the reference's schedules (four walls):
//   * Raging Ghouls: six over 3 s, one every 0.5 s (69818 / 69817, refused);
//   * Risen Witch Doctor: after its 1 s cast (69836, refused);
//   * Lumbering Abomination (69835): summoned by the port the same way as the other two.
//   All are placed as the summon effects place them: in front within 30 / 15 yd, or 30 yd behind.
// Each summon goes home to and moves to the leader's next stop, joins the zone's combat and attacks the nearest character
// within 350 yd with 1000 threat.
// The last summon's death (WallCompleted): ACTION_DELETE_ICE_WALL and the leader's ACTION_INFORM_WALL_DESTROYED. Then:
//   * walls 1..3: 1 s later SAY_LK_IW_1+n at the next target, the next summons 7.5 s later (the third 11 s);
//   * after the fourth: Remorseless Winter removed.
// At the path's end after the fourth wall: SAY_LK_NOWHERE_TO_RUN and DATA_LICH_KING DONE (the instance's outro).
// The combat check every 1 s during the fight: a living leader west of x 5575 within 12.5 yd, not harvested, while the
// winter holds, is caught:
//   * the Lich King stops and casts Harvest Soul at her;
//   * 3 s later she dies and Fury of Frostmourne kills every character inside.
// Otherwise:
//   * every second check, with the winter, Lich King Zap Player plus 10000 damage at each living character more than 20
//     (x+y) ahead of it;
//   * with no character left in the instance, its summons despawn and ACTION_STOP_LK_FIGHT.
// Deviations:
//   * It is kept out of combat (SetInCombatWithZone is not called): the realm would make it chase, while NullCreatureAI
//     never moves on its own.
//   * Its run speed (9/7 for the first path) is not kept.
//   * Fury of Frostmourne (70063, refused) is its 1000000 damage dealt directly to each character inside.
//   * The leader's Suicide (69908) is Unit::Kill alone.
struct PortHorLichKing : LocalCreatureAI {
    enum : uint32_t { kSoulReaper=69410, kRemorselessWinter=69780, kZap=70653, kHarvestSoul=70070, kFuryOfFrostmourne=70063,
                      kRagingGhoul=36940, kWitchDoctor=36941, kAbomination=37069, kActionStartLkFightReal=2, kActionInformWallDestroyed=3,
                      kActionStopLkFight=16, kActionDeleteIceWall=17, kBossLichKing=2 };
    enum : uint32_t { evCheckCombat=1, evKillLeader, evStartFollowing, evWinter, evSummon, evGhouls, evGhoulTick, evWitchDoctor,
                      evWitchDoctorDone, evAbomination, evNextIceWall };
    using LocalCreatureAI::LocalCreatureAI;
    using P=HallsOfReflectionPartTwo;
    uint8_t currentWall=0,summonsCount=0,div2=0;
    LocalHorPathMover path;std::vector<uint64_t> summons;
    void initializeAI() override {sightAggro=false;setReactState(0);reset();}
    void reset() override {
        currentWall=0;summonsCount=0;div2=0;path.stop();
        events.reset();events.reschedule(evCheckCombat,1000);
    }
    void moveInLineOfSight(uint64_t) override {}
    void doAction(int32_t action) override {if(action==int32_t(kActionStartLkFightReal))events.schedule(evStartFollowing,1500);}
    LocalRealmNpc* leader(){return me().instanceId?g.horLeaderSecond(me().instanceId):nullptr;}
    bool winter(){return unitHasAura(self->guid,kRemorselessWinter);}
    void wallCompleted() {
        ++currentWall;
        g.horSetData(me().instanceId,kActionDeleteIceWall,1);
        if(currentWall<=3){events.schedule(evNextIceWall,1000);events.schedule(evSummon,currentWall==3?11000:7500);}
        else removeAurasDueToSpell(kRemorselessWinter);
        if(auto* l=leader())doActionOf(*l,int32_t(kActionInformWallDestroyed));
    }
    void faceIceWall(uint8_t index) {
        if(const uint64_t t=g.horIceWallTarget(me().instanceId,index))setFacing(angleTo(t));
        // Summon Ice Wall 69768 at the target: refused (its 69767 summons a door object the realm does not place).
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(!path.inform(*this,type,id))return;
        if(currentWall==0){talk(2);faceIceWall(0);events.schedule(evWinter,4000);} // SAY_LK_IW_1
        else if(currentWall==4){talk(9);setBossState(kBossLichKing,kLocalBossDone);} // SAY_LK_NOWHERE_TO_RUN
    }
    void justSummoned(LocalRealmNpc& s) override {
        ++summonsCount;summons.push_back(s.guid);
        const auto& home=P::kPath[P::kWpStop[std::min<int>(currentWall+1,5)]];
        s.homeX=home[0];s.homeY=home[1];s.homeZ=home[2];
        s.npcWalking=false;g.npcMovePoint(s,0,home[0],home[1],home[2]);
        doZoneInCombat(&s);
        uint64_t best=0;float bestD=350.f*350.f; // SelectNearestPlayer(350)
        for(const auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==s.mapId&&p->instanceId==s.instanceId) {
            const float d=distance2(s.x,s.y,s.z,p->x,p->y,p->z);if(d<=bestD){bestD=d;best=p->guid;}
        }
        if(best){g.addThreat(s,best,1000);attackStart(s,best);}
    }
    void summonedCreatureDies(LocalRealmNpc&,uint64_t) override {
        if(!summonsCount)return;
        if(--summonsCount==0)wallCompleted();
    }
    void summonedCreatureDespawn(LocalRealmNpc& s) override {std::erase(summons,s.guid);}
    void spellHitTarget(uint64_t target,uint32_t spell) override {
        if(spell!=kZap)return;
        if(auto* p=playerUnit(target);p&&!p->dead&&p->health)g.npcAuraDamage(*self,*p,kZap,1,10000,players(),true); // Unit::DealDamage
    }
    /// The summon spells' destinations: TARGET_DEST_CASTER_FRONT (or _BACK) at the radius, then TARGET_DEST_DEST_RANDOM
    /// within it (the front ones).
    void summonAt(uint32_t entry_,float radius,bool front,bool random) {
        const float a=self->orientation+(front?0.f:3.14159265f);
        float x=self->x+radius*std::cos(a),y=self->y+radius*std::sin(a);
        if(random){const float ra=float(urand(0,62831))/10000.f,rd=radius*float(urand(0,1000))/1000.f;x+=rd*std::cos(ra);y+=rd*std::sin(ra);}
        summon(entry_,x,y,self->z,self->orientation,kLocalSummonDead,0); // the spells' infinite duration: TEMPSUMMON_DEAD_DESPAWN
    }
    std::vector<std::array<float,3>> pathPoints(uint8_t from,uint8_t to) {
        std::vector<std::array<float,3>> pts;
        for(uint8_t i=from;i<=to;++i)pts.push_back({P::kPath[i][0],P::kPath[i][1],P::kPath[i][2]});
        return pts;
    }
    bool here(const LocalRealmPlayer* p) const {return p&&p->mapId==self->mapId&&p->instanceId==self->instanceId;}
    void updateAI(uint32_t diff) override {
        if(healthBelowPct(70))self->health=self->maxHealth*3/4;
        events.update(diff);
        if(casting())return;
        const uint32_t inst=me().instanceId;
        if(!inst)return;
        switch(events.execute()) {
            case evCheckCombat:
                if(g.horLichKingFightActive(inst)) {
                    if(auto* l=leader();l&&!l->dead&&l->x<5575.f&&distance2(self->x,self->y,0.f,l->x,l->y,0.f)<=12.5f*12.5f&&
                       !unitHasAura(l->guid,kHarvestSoul)&&winter()) {
                        path.stop();stopMoving();
                        summonsCount=255;
                        g.npcCancelChannelOrCast(*l);
                        castSpell(l->guid,kHarvestSoul);
                        events.schedule(evKillLeader,3000);events.schedule(evCheckCombat,1000);
                        break;
                    }
                    bool any=false;
                    for(const auto* p:players())if(here(p))any=true;
                    if(any) {
                        if(++div2>1) {
                            div2=0;
                            if(winter()) // prevent going behind him during the fight
                                for(const auto* p:players())if(here(p)&&!p->dead&&p->health&&(p->x-self->x+p->y-self->y)>20.f)
                                    castSpell(p->guid,kZap,true);
                        }
                    } else {
                        for(const auto guid:std::vector<uint64_t>(summons))if(auto* s=creatureUnit(guid))despawnOrUnsummon(*s);
                        summons.clear();
                        g.horSetData(inst,kActionStopLkFight,1);
                    }
                }
                events.schedule(evCheckCombat,1000);
                break;
            case evKillLeader:
                if(auto* l=leader();l&&!l->dead) {
                    // her Suicide 69908 (INSTAKILL at herself: P20 its SMSG_SPELLINSTAKILLLOG) and Unit::Kill(me, leader)
                    g.setNotice(kLocalNoticeInstakillLog,l->guid,l->guid,69908u,*l);
                    g.npcKillSelf(*l,players());
                    interruptNonMeleeSpells();
                    for(auto* p:players())if(here(p)&&!p->dead&&p->health)
                        g.npcAuraDamage(*self,*p,kFuryOfFrostmourne,16,1000000,players(),true,false); /* Solo-Balance: a kill or a share of health, never scaled */ // DoCastAOE(SPELL_FURY_OF_FROSTMOURNE)
                }
                break;
            case evStartFollowing:path.start(*self,*this,pathPoints(0,2));break;
            case evWinter:
                talk(8); // SAY_LK_WINTER
                doCastSelf(kRemorselessWinter,true);
                path.start(*self,*this,pathPoints(3,P::kPathWpCount-2));
                events.schedule(evSummon,1000);
                break;
            case evSummon:
                switch(currentWall) {
                    case 0:events.schedule(evGhouls,0);events.schedule(evWitchDoctor,4000);break;
                    case 1:events.schedule(evAbomination,0);events.schedule(evGhouls,100);events.schedule(evWitchDoctor,4000);events.schedule(evWitchDoctor,5100);break;
                    case 2:events.schedule(evAbomination,0);events.schedule(evGhouls,100);events.schedule(evAbomination,4000);
                        events.schedule(evWitchDoctor,4100);events.schedule(evWitchDoctor,5200);break;
                    case 3:events.schedule(evAbomination,0);events.schedule(evWitchDoctor,100);events.schedule(evGhouls,1200);
                        events.schedule(evWitchDoctor,5300);events.schedule(evWitchDoctor,6400);events.schedule(evGhouls,12500);
                        events.schedule(evAbomination,16500);events.schedule(evWitchDoctor,16600);events.schedule(evAbomination,17700);break;
                    default:break;
                }
                break;
            case evGhouls: // 69818: its periodic aura triggers 69817 every 0.5 s for 3 s
                for(uint32_t t=500;t<=3000;t+=500)events.schedule(evGhoulTick,t);
                break;
            case evGhoulTick:summonAt(kRagingGhoul,30.f,true,true);break;
            case evWitchDoctor:events.schedule(evWitchDoctorDone,1000);break; // 69836's 1 s cast
            case evWitchDoctorDone:summonAt(kWitchDoctor,15.f,true,true);break;
            case evAbomination:summonAt(kAbomination,30.f,false,false);break; // 69835: TARGET_DEST_CASTER_BACK
            case evNextIceWall:talk(uint8_t(2+currentWall));faceIceWall(currentWall);break; // SAY_LK_IW_1 + currentWall
            default:break;
        }
    }
};

// port 37554 npc_hor_leader_second Northrend/FrozenHalls/HallsOfReflection/halls_of_reflection.cpp
// port 36955 npc_hor_leader_second Northrend/FrozenHalls/HallsOfReflection/halls_of_reflection.cpp
// npc_hor_leader_secondAI (Lady Sylvanas Windrunner; Lady Jaina Proudmoore in an Alliance instance through the
// instance's UpdateEntry; NullCreatureAI, never dies of damage).
// ACTION_START_INTRO (DATA_LK_INTRO):
//   * the Lich King's SAY_LK_AGGRO_ALLY / _HORDE;
//   * 2.5 s later his Soul Reaper on himself, and both face each other;
//   * 9 s later Jaina's Ice Prison (refused), 5 s later the leave; or Sylvanas thrown back by the Lich King's Blinding
//     Retreat (refused, no knockback), 2.5 s later her Dark Binding (refused), 2 s later the leave.
// The leave:
//   * every character gets her entry's kill credit;
//   * she says SAY_*_AGGRO and runs to LeaderEscapePos;
//   * 7 s later she faces its orientation and gets her gossip.
// Her gossip (OnGossipSelect, with the Lich King not DONE) removes the gossip and quest flags and starts the run:
//   * ACTION_START_LK_FIGHT;
//   * she runs to the first stop;
//   * the Lich King's prison or binding ends and he gets ACTION_START_LK_FIGHT_REAL.
// ACTION_INFORM_WALL_DESTROYED: the run to the next stop (the fifth: 3 s later SAY_*_ESCAPE_01).
// At each stop, 1 s later:
//   * stops 1..4: SAY_SYLVANAS_IW_n / SAY_JAINA_IW_n and her Destroy Ice Wall channel (69784 / 70224);
//   * stop 5: the trap line and the last point's facing.
// Not kept:
//   * the melee exchange with the Lich King during the intro (me->Attack): combat would make the realm's chase move her;
//   * the emote states, sheath and run speeds.
struct PortHorLeaderSecond : LocalCreatureAI {
    enum : uint32_t { kJaina2=36955, kLichKingBoss=36954, kBossLichKing=2, kActionStartIntro=0, kActionStartLkFightReal=2,
                      kActionInformWallDestroyed=3, kActionStartLkFight=15, kSoulReaper=69410,
                      kDestroyWallJaina=69784, kDestroyWallSylvanas=70224 };
    enum : uint32_t { evLkSayAggro=1, evLkBattle1, evLkBattle2, evJainaImmobilize, evSylvanasJump, evSylvanasBinding, evSayLeave,
                      evAddGossip, evStartRun, evStopText, evSayOpening };
    using P=HallsOfReflectionPartTwo;
    using LocalCreatureAI::LocalCreatureAI;
    uint8_t currentStopPoint=0;LocalHorPathMover path;
    bool jaina() const {return self->entry==kJaina2;}
    LocalRealmNpc* lichKing(){return me().instanceId?g.instanceCreature(668,me().instanceId,kLichKingBoss):nullptr;}
    void initializeAI() override {sightAggro=false;invincible=true;setReactState(0);reset();}
    void reset() override {currentStopPoint=0;path.stop();events.reset();}
    void moveInLineOfSight(uint64_t) override {}
    bool hasGossip() const {return (g.npcEffectiveFlags(*self)&1u)!=0;}
    void gossipSelect(uint64_t player,uint32_t,uint32_t) override {
        auto* p=playerUnit(player);if(!p||!hasGossip()||!me().instanceId)return;
        g.gossipClose(*p);
        if(bossState(kBossLichKing)!=kLocalBossDone) {
            setNpcFlags(g.npcEffectiveFlags(*self)&~3u); // RemoveNpcFlag(GOSSIP | QUESTGIVER)
            doAction(int32_t(kActionStartLkFightReal));
        }
    }
    void doAction(int32_t action) override {
        switch(action) {
            case int32_t(kActionStartIntro):
                events.schedule(evLkSayAggro,0);events.schedule(evLkBattle1,2500);events.schedule(evLkBattle2,3000);
                events.schedule(jaina()?evJainaImmobilize:evSylvanasJump,9000);
                break;
            case int32_t(kActionStartLkFightReal):events.schedule(evStartRun,0);break;
            case int32_t(kActionInformWallDestroyed):
                moveToNextStopPoint();
                if(currentStopPoint==5)events.schedule(evSayOpening,3000);
                break;
            default:break;
        }
    }
    void moveToNextStopPoint() {
        interruptNonMeleeSpells();
        ++currentStopPoint;
        if(currentStopPoint>5)return;
        std::vector<std::array<float,3>> pts;
        for(int i=P::kWpStop[currentStopPoint-1]+(currentStopPoint==1?0:1);i<=P::kWpStop[currentStopPoint];++i)
            pts.push_back({P::kPath[i][0],P::kPath[i][1],P::kPath[i][2]});
        path.start(*self,*this,std::move(pts)); // FORCED_MOVEMENT_RUN
    }
    void movementInform(uint32_t type,uint32_t id) override {if(path.inform(*this,type,id))events.schedule(evStopText,1000);}
    void updateAI(uint32_t diff) override {
        events.update(diff);
        const uint32_t inst=me().instanceId;
        if(!inst)return;
        auto* lk=lichKing();
        switch(events.execute()) {
            case evLkSayAggro:if(lk)talkOf(*lk,jaina()?0:1);break; // SAY_LK_AGGRO_ALLY / _HORDE
            case evLkBattle1:if(lk)castSpellBy(*lk,lk->guid,kSoulReaper);break;
            case evLkBattle2: // Sylvanas' Evasion 70190 (refused); the two face each other
                if(lk){lk->orientation=std::atan2(self->y-lk->y,self->x-lk->x);setFacing(angleTo(lk->guid));}
                break;
            case evJainaImmobilize:events.schedule(evSayLeave,5000);break;   // her Ice Prison 69708: refused
            case evSylvanasJump:events.schedule(evSylvanasBinding,2500);break; // Blinding Retreat 70199 / knockback: not kept
            case evSylvanasBinding:events.schedule(evSayLeave,2000);break;     // her Dark Binding 70194: refused
            case evSayLeave:
                for(auto* p:players())if(p&&p->mapId==me().mapId&&p->instanceId==inst)g.npcKillCredit(*p,self->entry); // for quest
                talk(0); // SAY_JAINA_AGGRO / SAY_SYLVANA_AGGRO
                self->npcWalking=false;movePoint(0,P::kLeaderEscape[0],P::kLeaderEscape[1],P::kLeaderEscape[2]);
                events.schedule(evAddGossip,7000);
                break;
            case evAddGossip:setFacing(P::kLeaderEscape[3]);setNpcFlags(g.npcEffectiveFlags(*self)|1u);break;
            case evStartRun:
                g.horSetData(inst,kActionStartLkFight,1);
                stopTimedAchievement(22615);startTimedAchievement(22615); // 4.1895 ACTION_START_LK_FIGHT: Retreating timer
                moveToNextStopPoint();
                if(lk)if(auto* ai=g.ensureCreatureAI(*lk,players()))ai->doAction(int32_t(kActionStartLkFightReal));
                break;
            case evStopText:
                if(currentStopPoint>=1&&currentStopPoint<=4) {
                    talk(currentStopPoint); // SAY_*_IW_1..4
                    doCastAOE(jaina()?kDestroyWallJaina:kDestroyWallSylvanas);
                } else if(currentStopPoint==5) {
                    talk(jaina()?6:7); // SAY_JAINA_TRAP / SAY_SYLVANA_TRAP
                    setFacing(P::kPath[P::kPathWpCount-1][3]);
                }
                break;
            case evSayOpening:talk(5);break; // SAY_JAINA_ESCAPE_01 / SAY_SYLVANA_ESCAPE_01
            default:break;
        }
    }
};

// port 36940 npc_hor_raging_ghoul Northrend/FrozenHalls/HallsOfReflection/halls_of_reflection.cpp
// port 36941 npc_hor_risen_witch_doctor Northrend/FrozenHalls/HallsOfReflection/halls_of_reflection.cpp
// port 37069 npc_hor_lumbering_abomination Northrend/FrozenHalls/HallsOfReflection/halls_of_reflection.cpp
// the escape's summons (casts held while casting, feared, charmed, frozen, stunned or confused):
//   * Raging Ghoul: once, at the nearest character within 30 yd, AttackStart and Leap (70150: a jump effect the generator
//     refuses, so no leap).
//   * Risen Witch Doctor: Curse of Doom at a character within 30 yd every 12 s (first 10 s); Shadow Bolt at its victim
//     every 4.5 s; Shadow Bolt Volley with a character within 30 yd every 9 s.
//   * Lumbering Abomination: Vomit Spray at its victim in melee range every 18 s, else retried 3 s later (first 5 s);
//     Cleave at its victim with each ready swing in melee range.
// Their corpses leaving after 10 s (SetCorpseDelay) is not kept: they leave with their summon type.
struct PortHorEscapeAdd : LocalCreatureAI {
    enum : uint32_t { kGhoul=36940, kWitchDoctor=36941, kAbomination=37069, kLeap=70150, kCurseOfDoom=70144, kShadowBolt=70080,
                      kShadowBoltVolley=70145, kVomitSpray=70176, kCleave=40505, evCurse=1, evBolt, evVolley, evVomit };
    using LocalCreatureAI::LocalCreatureAI;
    bool leaped=false;
    uint64_t listTarget(float dist){return localHorPlayerListTarget(*self,players(),dist,urand(0,0xffff));}
    void reset() override {leaped=false;events.reset();}
    void justEngagedWith(uint64_t) override {
        if(entry==kWitchDoctor){events.schedule(evCurse,10000);events.schedule(evBolt,4500);events.schedule(evVolley,9000);}
        else if(entry==kAbomination)events.schedule(evVomit,5000);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting()||localNpcStunned(*self))return;
        if(entry==kGhoul) {
            if(!leaped) {
                uint64_t best=0;float bestD=30.f*30.f; // SelectNearestPlayer(30)
                for(const auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==me().mapId&&p->instanceId==me().instanceId) {
                    const float d=distance2(self->x,self->y,self->z,p->x,p->y,p->z);if(d<=bestD){bestD=d;best=p->guid;}
                }
                if(best){attackStart(me(),best);doCast(best,kLeap);leaped=true;}
            }
            doMeleeAttackIfReady();
            return;
        }
        switch(events.execute()) {
            case evCurse:if(const auto t=listTarget(30.f))doCast(t,kCurseOfDoom);events.schedule(evCurse,12000);break;
            case evBolt:doCastVictim(kShadowBolt);events.schedule(evBolt,4500);break;
            case evVolley:if(listTarget(30.f))doCastVictim(kShadowBoltVolley);events.schedule(evVolley,9000);break;
            case evVomit:
                if(withinMeleeRange(victim())){doCastVictim(kVomitSpray);events.schedule(evVomit,18000);}
                else events.schedule(evVomit,3000);
                break;
            default:break;
        }
        if(entry==kAbomination&&victim()&&attackReady()&&withinMeleeRange(victim())&&!casting())doCastVictim(kCleave);
        doMeleeAttackIfReady();
    }
};

// port 37158  smart_scripts (Quel'Delar 37158) + Northrend/FrozenHalls/HallsOfReflection/instance_halls_of_reflection.cpp (the Battered Hilt event)
// The Halls of Reflection (24480 / 24561): Quel'Delar, summoned by Uther's Summon Evil Quel'Delar (69966) in the
// Battered Hilt event (local_instance_ports.inc horHilt), passive (OnCreatureCreate) and immune to all (its template's
// unit flags); 2 s after its AI starts it flies its path 3715800 (18 points), whose end is the instance's
// SetData(DATA_BATTERED_HILT, 5) (SMART_EVENT_WAYPOINT_ENDED -> SET_INST_DATA 6 5). The instance's steps 6 (MoveLand to
// z 707.70), 7 (aggressive, attackable, Whirlwind Visual gone) and 8 (SetInCombatWithZone) drive it through horHilt; its
// death (OnUnitDeath) sends Uther to his outro. Its loot (creature_loot_template 37158: Subdued Quel'Delar 50254) and its
// kill are the quests' objectives.
// Deviations: its SmartAI casts (Heroic Strike 29426, Mortal Strike 16856, Bladestorm 67541) and the Whirlwind Visual aura
// (70300) are not carried (melee only); the run speed 2.5 of step 4 is not kept.
struct PortHorQuelDelar : LocalCreatureAI {
    static constexpr float kPath[18][3]={{5288.35f,2001.96f,715.839f},{5287.78f,2012.3f,718.648f},{5293.66f,2022.44f,721.733f},
        {5304.64f,2024.97f,724.804f},{5322.97f,2022.09f,728.212f},{5330.45f,2013.93f,729.987f},{5329.63f,2000.81f,731.98f},
        {5318.02f,1988.14f,733.196f},{5296.81f,1986.27f,732.414f},{5288.66f,1999.81f,733.286f},{5291.78f,2015.84f,732.737f},
        {5306.19f,2029.22f,732.899f},{5327.48f,2022.f,730.3f},{5331.94f,2004.94f,726.963f},{5325.13f,1990.92f,722.842f},
        {5313.1f,1984.14f,719.322f},{5303.81f,1984.66f,717.071f},{5296.86f,1993.15f,716.888f}};
    uint32_t pathMs=0;bool pathStarted=false;
    using LocalCreatureAI::LocalCreatureAI;
    void initializeAI() override {sightAggro=false;setReactState(0);reset();}
    void reset() override {if(!pathStarted)pathMs=2000;}
    void moveInLineOfSight(uint64_t) override {}
    void movementInform(uint32_t,uint32_t id) override {
        if(id<1||id>18)return;
        if(id<18)movePoint(id+1,kPath[id][0],kPath[id][1],kPath[id][2]);
        else g.horHilt(self->instanceId,5); // the path's end: SET_INST_DATA DATA_BATTERED_HILT 5
    }
    void updateAI(uint32_t diff) override {
        if(pathMs) {
            if(pathMs>diff)pathMs-=diff;
            else {pathMs=0;pathStarted=true;movePoint(1,kPath[0][0],kPath[0][1],kPath[0][2]);}
        }
        if(!updateVictim())return;
        doMeleeAttackIfReady();
    }
};
