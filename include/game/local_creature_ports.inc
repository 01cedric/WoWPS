// 3.03: the hand-ported C++ creature scripts, one struct per reference
// script (the pinned AzerothCore src/server/scripts path in each header
// line). Included inside LocalGameplay::Impl by local_creature_ai.inc. Each
// method follows its reference method statement by statement; what the
// local realm cannot show (equipment, stand state, emote, sheath) is noted
// where the reference sets it. tools/tests/test_creature_ports.py checks
// every `// port` line against creature_ports.json and the factory below.

// port 28205 npc_finklestein Northrend/zone_zuldrak.cpp
// Troll Patrol: The Alchemist's Apprentice (12541): with the quest incomplete and no task running, Alchemist
// Finklestein's page adds "I'm ready to begin..." to his quest list and menu; the choice starts task 1: a random one of
// the 24 ingredients (SelectRandomCode), his two text emotes at the character and the ingredient's aura (35 / 40 / 45 s)
// cast at the character. go_finklestein_cauldron::OnGossipHello (the cauldron's use, src/game/local_gameplay.cpp) calls
// rightClickCauldron: with the aura and the item carried the item and the aura go and task n+1 starts, task 6 done the
// character's KilledMonsterCredit(28248); with the aura gone the quest fails. Accepting the quest clears the task.
// The aura is the task's own deadline here (its DUMMY is a visual; the SCRIPT_EFFECT has no script).
struct PortAlchemistFinklestein : LocalCreatureAI {
    enum : uint32_t { kQuest=12541, kCredit=28248, kOption=1 };
    static constexpr uint32_t kItems[24]={38336,39669,38342,38340,38344,38369,38396,38398,38338,38386,38341,38384,38397,38381,38337,38393,38339,39668,39670,38346,38379,38345,38343,38370};
    static constexpr uint32_t kAuras[24]={51095,53153,51100,51087,51091,51081,51072,51079,51018,51067,51055,51064,51077,51062,51057,51069,51059,53150,53158,51093,51097,51102,51083,51085};
    // SpellDuration.dbc of each aura (indices 125 / 64 / 22).
    static constexpr uint32_t kAuraMs[24]={35000,35000,35000,40000,40000,40000,45000,45000,45000,45000,45000,45000,45000,45000,45000,45000,45000,35000,35000,35000,35000,35000,40000,40000};
    static constexpr const char* kNames[24]={"Crystallized Hogsnot","Ghoul Drool","Trollbane","Amberseed","Shrunken Dragon's Claw",
        "Wasp's Wings","Hairy Herring Head","Icecrown Bottled Water","Knotroot","Muddy Mire Maggot","Pickled Eagle Egg",
        "Pulverized Gargoyle Teeth","Putrid Pirate Perspiration","Seasoned Slider Cider","Speckled Guano","Spiky Spider Egg",
        "Withered Batwing","Abomination Guts","Blight Crystal","Chilled Serpent Mucus","Crushed Basilisk Crystals",
        "Frozen Spider Ichor","Prismatic Mojo","Raptor Claw"};
    struct Task { uint32_t code=0; double auraUntil=0; };
    std::map<uint64_t,Task> questList;
    using LocalCreatureAI::LocalCreatureAI;
    static bool incomplete(const LocalRealmPlayer& p) {
        return std::any_of(p.quests.begin(),p.quests.end(),[](const auto& q){return q.id==kQuest&&q.status==LocalQuestStatus::Active;});
    }
    void questAccept(uint64_t player,uint32_t quest) override {if(quest==kQuest)questList.erase(player);}
    bool gossipHello(uint64_t player) override {
        auto* p=playerUnit(player);if(!p)return false;
        if(!incomplete(*p)||questList.count(player))return false; // PrepareQuestMenu + SendGossipMenuFor: the default page
        const uint32_t menu=g.npcGossipMenuId(*self);
        p->gossip.npcGuid=guid;p->gossip.menuId=menu;p->gossip.options.clear();p->gossip.offeredQuestId=0;
        p->gossip.questMenu=self->questGiver;
        LocalGossipShownOption shown;shown.id=kOption;shown.icon=0;shown.type=1;
        shown.text="I'm ready to begin. What is the first ingredient you require?";
        p->gossip.options.push_back(std::move(shown));
        p->gossip.textId=g.gossipTextId(*p,*self,menu);g.gossipTouch(*p);
        return true;
    }
    void gossipSelect(uint64_t player,uint32_t,uint32_t option) override {
        auto* p=playerUnit(player);if(!p)return;
        g.gossipClose(*p);
        if(option==kOption)startNextTask(player,1);
    }
    void textEmote(const char* text,LocalRealmPlayer& p) {
        LocalCreatureTalkRule rule;LocalCreatureTalkLine line;line.text=text;line.chatType=kLocalChatRaidBossEmote;
        rule.lines.push_back(std::move(line));g.speak(*self,rule,&p,players());
    }
    void startNextTask(uint64_t player,uint32_t counter,LocalRealmPlayer* staged=nullptr) {
        if(counter>6)return;
        auto* p=staged?staged:playerUnit(player);if(!p)return;
        const uint32_t code=counter*100+urand(0,23);
        const uint32_t k=code%100;
        questList[player]={code,g.now+double(kAuraMs[k])/1000.0};
        static constexpr const char* kLines[6]={"Quickly, get me some...","Find me some...","I think it needs...",
            "Alright, now fetch me some...","Before it thickens, we must add...","It's thickening! Quickly get me some..."};
        textEmote(kLines[counter-1],*p);textEmote(kNames[k],*p);
        g.outdoorCastAura(*p,kAuras[k]); // the aura's own display, when the realm carries the spell
    }
    /// go_finklestein_cauldron: the character's use of the cauldron within 30 yd.
    void rightClickCauldron(LocalRealmPlayer& p) {
        const auto it=questList.find(p.guid);if(it==questList.end())return;
        const uint32_t code=it->second.code,k=code%100,counter=code/100;
        if(g.now<it->second.auraUntil) {
            if(!totalItem(p,kItems[k]))return; // the aura, but no item: skip
            removeItem(p,kItems[k],1);g.outdoorRemoveAura(p,kAuras[k]);
            if(counter<6){startNextTask(p.guid,counter+1,&p);return;}
            objectiveCredit(p,*g.content,LocalQuestObjective::Type::Kill,kCredit);
        } else g.pendingScriptCommits.push_back({p.guid,kLocalPendingQuestEvent|kLocalPendingQuestFail|kQuest,0,1});
        questList.erase(p.guid);
    }
};

// port 16483 npc_draenei_survivor Kalimdor/zone_azuremyst_isle.cpp
// Rescue the Survivors! (9283): the survivor lies at 10 % health (UNIT_FLAG_IN_COMBAT, PvP); a friendly character within
// 25 yd hears its plea (SAY_HELP, again after 20 s); a Gift of the Naaru (SpellFamilyFlags[2] 0x80000000: 28880 and the
// class variants) stands it up, and 5 s later its thanks (SAY_HEAL) and the healer's TalkedToCreature, then it walks to the
// pod and goes 10 s later. The Irradiated and Stunned auras (35046, 28630) are visuals the realm does not show.
struct PortDraeneiSurvivor : LocalCreatureAI {
    enum : uint8_t { kSayHeal=0, kSayHelp=1 };
    uint64_t casterGuid=0;uint32_t sayThanksTimer=0,runAwayTimer=0,sayHelpTimer=10000;bool canSayHelp=true;
    using LocalCreatureAI::LocalCreatureAI;
    static bool giftOfTheNaaru(uint32_t spell) {
        switch(spell){case 28880:case 59542:case 59543:case 59544:case 59545:case 59547:case 59548:return true;default:return false;}
    }
    void reset() override {
        casterGuid=0;sayThanksTimer=0;runAwayTimer=0;sayHelpTimer=10000;canSayHelp=true;
        setUnitFlag(kLocalUnitFlagInCombat,true);
        me().health=std::max<uint32_t>(1,uint32_t(uint64_t(me().maxHealth)*10/100)); // SetHealth(CountPctFromMaxHealth(10))
    }
    void justEngagedWith(uint64_t) override {}
    void moveInLineOfSight(uint64_t who) override {
        auto* p=playerUnit(who);
        if(canSayHelp&&p&&!g.npcCanAttack(*p,*self)&&withinDist(who,25.f)){talk(kSayHelp,who);sayHelpTimer=20000;canSayHelp=false;}
    }
    void spellHit(uint64_t caster,uint32_t spell) override {
        if(!giftOfTheNaaru(spell))return;
        // RemoveUnitFlag(PLAYER_CONTROLLED), SetStandState(STAND): not shown
        casterGuid=caster;sayThanksTimer=5000;
    }
    void updateAI(uint32_t diff) override {
        if(sayThanksTimer) {
            if(sayThanksTimer<=diff) {
                if(auto* p=playerUnit(casterGuid)){talk(kSayHeal,casterGuid);g.npcKillCredit(*p,entry);} // TalkedToCreature
                movePoint(0,-4115.053711f,-13754.831055f,73.508949f);
                runAwayTimer=10000;sayThanksTimer=0;
            } else sayThanksTimer-=diff;
            return;
        }
        if(runAwayTimer) {
            if(runAwayTimer<=diff){runAwayTimer=0;despawnOrUnsummon(me());}
            else runAwayTimer-=diff;
            return;
        }
        if(sayHelpTimer<=diff){canSayHelp=true;sayHelpTimer=20000;}
        else sayHelpTimer-=diff;
    }
};

// port 27986 npc_jungle_punch_target Northrend/zone_sholazar_basin.cpp
// port 28047 npc_jungle_punch_target Northrend/zone_sholazar_basin.cpp
// port 28568 npc_jungle_punch_target Northrend/zone_sholazar_basin.cpp
// The Taste Test (12645): Offer Jungle Punch (51962, the Jungle Punch Sample at the creature) from a character with the
// quest incomplete and this creature's objective still empty credits it (KilledMonsterCredit) and starts the creature's
// three lines 6 s apart (SAY 0-2; the tankard, sheath and Hadrius' Knockdown 42963 are presentation the realm does not
// show; the character's own line 28558 is not kept).
// the Children's Week scene (The Mighty Hemet Nesingwary 13957): MoveInLineOfSight of a character within 10 yd (2D)
// with the quest incomplete and its Wolvar orphan out (Orphan Out 58818 of Kekek 33532 - here the character's own living
// summon of the orphan, as localOrphanOut) starts proceedCwEvent: every 5 s the orphan walks 5 yd in front of the creature
// and speaks (6), faces it and speaks (7), the creature speaks (5, Hemet's line - the other two entries have no group 5,
// so nothing is said there, as Talk of a missing group), the orphan speaks (8, 9); then the orphan follows the character
// again and the character's GroupEventHappens completes the quest. A missing orphan or character resets the scene.
struct PortJunglePunchTarget : LocalCreatureAI {
    enum : uint32_t { kOffer=51962, kQuest=12645, kCwQuest=13957, kWolvarOrphan=33532 };
    uint32_t sayTimer=3500;uint8_t sayStep=0;
    uint32_t cwTimer=0;uint8_t cwPhase=0;uint64_t cwPlayer=0,cwOrphan=0; // 4.1744
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {sayTimer=3500;sayStep=0;cwTimer=0;cwPhase=0;cwPlayer=cwOrphan=0;}
    void moveInLineOfSight(uint64_t who) override { // 4.1744
        if(cwPhase)return;
        auto* p=playerUnit(who);if(!p)return;
        const float dx=p->x-self->x,dy=p->y-self->y;if(dx*dx+dy*dy>=10.f*10.f)return;
        if(std::none_of(p->quests.begin(),p->quests.end(),[](const LocalQuestProgress& q){return q.id==kCwQuest&&q.status==LocalQuestStatus::Active;}))return;
        for(auto& m:g.npcs)if(m.entry==kWolvarOrphan&&m.npcSummoner==p->guid&&!m.dead&&!m.npcUnsummoned&&!m.npcDespawned) {
            cwPlayer=p->guid;cwOrphan=m.guid;cwPhase=1;cwTimer=0;return;
        }
    }
    void proceedCwEvent(uint32_t diff) { // 4.1744
        if(cwTimer>diff){cwTimer-=diff;return;}
        auto* p=playerUnit(cwPlayer);auto* o=creatureUnit(cwOrphan);
        if(!p||!o||o->dead||o->npcUnsummoned||o->npcDespawned){cwTimer=0;cwPhase=0;cwPlayer=cwOrphan=0;return;}
        switch(cwPhase) {
            case 1:g.npcMovePoint(*o,0,self->x+std::cos(self->orientation)*5.f,self->y+std::sin(self->orientation)*5.f,self->z);talkBy(*o,6);break;
            case 2:o->orientation=std::atan2(self->y-o->y,self->x-o->x);talkBy(*o,7);break;
            case 3:if(g.content->creatureText(entry,5))talk(5);break;
            case 4:talkBy(*o,8);break;
            case 5:talkBy(*o,9);break;
            default:
                moveFollowBy(*o,p->guid,1.f,1.5707964f); // PET_FOLLOW_DIST, PET_FOLLOW_ANGLE
                groupEventHappens(p->guid,kCwQuest);
                cwTimer=0;cwPhase=0;cwPlayer=cwOrphan=0;return;
        }
        cwTimer=5000;++cwPhase;
    }
    void updateAI(uint32_t diff) override {
        if(cwPhase)proceedCwEvent(diff);
        if(!sayStep)return;
        if(sayTimer<diff) {
            talk(uint8_t(sayStep-1));
            sayTimer=6000;
            if(++sayStep>3)sayStep=0;
        } else sayTimer-=diff;
    }
    void spellHit(uint64_t caster,uint32_t spell) override {
        if(spell!=kOffer)return;
        auto* p=playerUnit(caster);if(!p)return;
        const auto* def=g.content->quest(kQuest);if(!def)return;
        for(const auto& q:p->quests) {
            if(q.id!=kQuest||q.status!=LocalQuestStatus::Active)continue;
            for(size_t i=0;i<def->objectives.size()&&i<3;++i) {
                if(def->objectives[i].type!=LocalQuestObjective::Type::Kill||def->objectives[i].entry!=entry)continue;
                if(i<q.progress.size()&&q.progress[i]!=0)continue;
                g.npcKillCredit(*p,entry);sayStep=1;return;
            }
        }
    }
};

// port 25827 npc_hidden_cultist Northrend/zone_borean_tundra.cpp
// port 25828 npc_hidden_cultist Northrend/zone_borean_tundra.cpp
// port 25248 npc_hidden_cultist Northrend/zone_borean_tundra.cpp
// The Hunt is On (11794): the gossip's first option (the menu's Righteous Vision line) closes the page and unmasks the
// cultist: no npc flags, it faces the character and 3 s later speaks (Thorpe 0, Mitchells 1, Hegger 2 at the character);
// 5 s later Mitchells and Hegger turn FACTION_MONSTER and attack, Thorpe speaks (3) and attacks 3 s after. Reset restores
// faction and flags. The Shroud of the Death Cultist (46077) and the emote state are presentation not shown.
struct PortHiddenCultist : LocalCreatureAI {
    enum : uint32_t { kHegger=25827, kThorpe=25248, kMitchells=25828, kFactionMonster=14, evScript1=1, evScript2=2, evScript3=3 };
    LocalBossEventMap localEvents;uint64_t playerGuid=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        localEvents.reset();self->npcFlagsOverridden=false;playerGuid=0;
        setFaction(0); // RestoreFaction
    }
    void attackPlayer() {
        setFaction(kFactionMonster);
        if(playerUnit(playerGuid))attackStart(me(),playerGuid);
    }
    void updateAI(uint32_t diff) override {
        localEvents.update(diff);
        while(const uint32_t id=localEvents.execute()) {
            switch(id) {
                case evScript1:
                    if(entry==kThorpe)talk(0);
                    else if(entry==kMitchells)talk(1);
                    else if(entry==kHegger&&playerUnit(playerGuid))talk(2,playerGuid);
                    localEvents.schedule(evScript2,5000);break;
                case evScript2:
                    if(entry==kThorpe){talk(3);if(playerUnit(playerGuid))setFacing(angleTo(playerGuid));localEvents.schedule(evScript3,3000);}
                    else attackPlayer();
                    break;
                case evScript3:if(entry==kThorpe)attackPlayer();break;
                default:break;
            }
        }
        if(!updateVictim())return;
        doMeleeAttackIfReady();
    }
    void gossipSelect(uint64_t player,uint32_t,uint32_t option) override {
        if(option!=0)return;
        auto* p=playerUnit(player);if(!p)return;
        g.gossipClose(*p);playerGuid=player;
        stopMoving();setNpcFlags(0);setFacing(angleTo(player));
        localEvents.schedule(evScript1,3000);
    }
};

// port 18240 spell_q9874_liquid_fire Spells/spell_quest.cpp
// Stopping the Spread (9874): the Torch of Liquid Fire's DUMMY (32146, TARGET_UNIT_NEARBY_ENTRY: a Sunspring Villager
// within 5 yd) on a villager not yet burning credits the caster (KilledMonsterCredit 18240); the villager burns (Flames
// 39199, not shown) and goes 20 s later.
struct PortSunspringVillager : LocalCreatureAI {
    enum : uint32_t { kLiquidFire=32146 };
    bool burning=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {burning=false;}
    void spellHit(uint64_t caster,uint32_t spell) override {
        if(spell!=kLiquidFire||burning)return;
        auto* p=playerUnit(caster);if(!p)return;
        g.npcKillCredit(*p,entry);burning=true;
        if(!self->npcDespawnPending){self->npcDespawnPending=true;self->npcDespawnDelayMs=20000;}
    }
};

// port 17680 npc_webbed_creature Kalimdor/zone_bloodmyst_isle.cpp
// They're Alive! Maybe... (9670): the Webbed Creature passes on combat; at its death one roll in three frees an
// Expedition Researcher (31010: a 60 s wild summon at the cocoon) and gives the loot recipient's
// RewardPlayerAndGroupAtEvent(17681) (74 yd party); otherwise one of 30954-30963 frees a hostile creature (60 s).
struct PortWebbedCreature : LocalCreatureAI {
    static constexpr uint32_t kResearcher=17681;
    static constexpr uint32_t kHostile[10]={17346,17353,17527,17607,17608,17342,17340,17350,17330,17348}; // 30954-30963
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {}
    void justEngagedWith(uint64_t) override {}
    void justDied(uint64_t) override {
        const float x=self->x,y=self->y,z=self->z,o=self->orientation;
        if(urand(0,2)==0) {
            summon(kResearcher,x,y,z,o,kLocalSummonTimed,60000);
            if(auto* p=playerUnit(self->lootOwner)) {
                const auto group=g.partyOf(p->guid);
                for(auto* m:players())if(m&&(m==p||(group&&g.partyOf(m->guid)==group&&!m->dead&&m->mapId==p->mapId&&m->instanceId==p->instanceId&&
                    distance2(m->x,m->y,m->z,p->x,p->y,p->z)<=74.f*74.f)))g.npcKillCredit(*m,kResearcher);
            }
        } else summon(kHostile[urand(0,9)],x,y,z,o,kLocalSummonTimed,60000);
    }
};

// port 15381 npc_anachronos_the_ancient Kalimdor/zone_silithus.cpp
// A Pawn on the Eternal Board (8519): go_crystalline_tear's quest accept (src/game/local_gameplay.cpp) summons the
// cast at the Anachronos Quest Trigger and hands Anachronos the character: HandleAnimation's 66 steps on EventAnim's timers
// - the lines of Anachronos, Fandral and the three dragons, their charges to the gate, the dragons' departure (hidden),
// the Gate, Glyphs and Roots of Ahn'Qiraj (176146 / 176148 / 176147), the war's end (the war spawns removed) and at step
// 61 the character's GroupEventHappens when within 15 yd; then Anachronos flies off. The morph, liftoff, cosmetic and
// arcane casts and the scepter throw are presentation the realm does not show.
struct PortAnachronos : LocalCreatureAI {
    enum : uint32_t { kQuest=8519, kFandral=15382, kArygos=15380, kMerithra=15378, kCaelestrasz=15379,
                      kGate=176146, kGlyph=176148, kRoots=176147 };
    static constexpr uint32_t kTimers[66]={2000,4000,500,500,2000,8000,6000,2000,2500,3000,4000,4000,1250,250,3000,2000,3000,3000,
        4000,4000,1000,1000,5000,3000,3000,3000,4000,2500,2000,250,25,3000,10000,2000,8000,4000,2000,5000,7000,4000,2000,4000,3000,
        3000,3000,3000,8000,1000,3000,3000,3000,3000,3000,3000,3000,3000,2000,2000,4000,3000,2000,3000,15000,5000,3500,5000};
    uint32_t animationTimer=1500,animationCount=0;uint64_t playerGuid=0;bool eventEnd=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {animationTimer=1500;animationCount=0;playerGuid=0;eventEnd=false;}
    void charge(LocalRealmNpc& m,float x,float y,float z){g.npcMovePoint(m,0,x,y,z);} // MotionMaster::MoveCharge
    void handleAnimation() {
        auto* p=playerUnit(playerGuid);if(!p)return;
        auto* fandral=findNearestCreature(kFandral,100.f);auto* arygos=findNearestCreature(kArygos,100.f);
        auto* caelestrasz=findNearestCreature(kCaelestrasz,100.f);auto* merithra=findNearestCreature(kMerithra,100.f);
        if(!fandral||!arygos||!caelestrasz||!merithra)return;
        animationTimer=animationCount<66?kTimers[animationCount]:0;
        if(!eventEnd)switch(animationCount) {
            case 0:talk(0);break;
            case 1:talkOf(*fandral,0);break;
            case 2:talkOf(*merithra,3);break;
            case 3:talkOf(*merithra,0);break;
            case 4:talkOf(*arygos,2);break;
            case 5:talkOf(*caelestrasz,0);break;
            case 6:talkOf(*merithra,1);break;
            case 7:charge(*merithra,-8065,1530,2.61f);break;
            case 8:talkOf(*merithra,2);break;
            case 10:charge(*merithra,-8065,1530,6.61f);break;
            case 12:charge(*merithra,-8100,1530,50);break;
            case 14:talkOf(*arygos,0);merithra->npcHidden=true;break;
            case 15:charge(*arygos,-8065,1530,2.61f);charge(*merithra,-8034.535f,1535.14f,2.61f);break;
            case 16:talkOf(*arygos,1);break;
            case 18:charge(*arygos,-8065,1530,6.61f);break;
            case 20:charge(*arygos,-8095,1530,50);break;
            case 22:talkOf(*caelestrasz,1);break;
            case 23:charge(*caelestrasz,-8065,1530,2.61f);arygos->npcHidden=true;charge(*arygos,-8034.535f,1535.14f,2.61f);break;
            case 24:talkOf(*caelestrasz,2);break;
            case 26:charge(*caelestrasz,-8065,1530,7.61f);break;
            case 28:talk(1);break;
            case 29:charge(*caelestrasz,-8095,1530,50);talkOf(*fandral,1);break;
            case 31:talk(2);break;
            case 32:caelestrasz->npcHidden=true;charge(*caelestrasz,-8034.535f,1535.14f,2.61f);
                    charge(*fandral,-8108,1529,2.77f);movePoint(0,-8113,1525,2.77f);break;
            case 33:talk(3);charge(*caelestrasz,-8050,1473,65);break;
            case 37:summonGameObject(kGate,-8130,1525,17.5f,0,180000);break;
            case 38:summonGameObject(kGlyph,-8130,1525,17.5f,0,180000);break;
            case 39:talk(4);break;
            case 41:g.summonObject(*fandral,kRoots,-8130,1525,17.5f,0,180000,true,0,0,players());talkOf(*fandral,2);break;
            case 42:talkOf(*fandral,6);break;
            case 44:talk(5);break;
            case 45:talk(6);break;
            case 46:talk(7);movePoint(0,-8110,1527,2.77f);break;
            case 47:talk(10);break;
            case 48:talkOf(*fandral,3);break;
            case 49:talkOf(*fandral,4);break;
            case 50:talkOf(*fandral,7);break;
            case 51:
                for(auto& m:g.npcs)if((m.entry==15423||m.entry==15424||m.entry==15414||m.entry==15422)&&!m.npcUnsummoned&&!m.npcDespawned&&
                                      m.mapId==self->mapId&&m.instanceId==self->instanceId&&distance2(m.x,m.y,m.z,self->x,self->y,self->z)<=100.f*100.f)
                    despawnOrUnsummon(m);
                break;
            case 52:charge(*fandral,-8028.75f,1538.795f,2.61f);talk(8);break;
            case 53:talkOf(*fandral,5);break;
            case 54:talk(11);break;
            case 56:talk(12);movePoint(0,-8116,1522,3.65f);break;
            case 57:movePoint(0,-8116.7f,1527,3.7f);break;
            case 58:movePoint(0,-8112.67f,1529.9f,2.86f);break;
            case 59:movePoint(0,-8117.99f,1532.24f,3.94f);break;
            case 60:talk(9,playerGuid);movePoint(0,-8113.46f,1524.16f,2.89f);break;
            case 61:
                movePoint(0,-8057.1f,1470.32f,2.61f);
                if(withinDist(playerGuid,15.f))groupEventHappens(playerGuid,kQuest);
                break;
            case 64:movePoint(0,-8000,1400,150);break;
            case 65:setVisible(false);eventEnd=true;break;
            default:break;
        }
        ++animationCount;
    }
    void updateAI(uint32_t diff) override {
        if(animationTimer) {
            if(animationTimer<=diff)handleAnimation();
            else animationTimer-=diff;
        }
        if(animationCount==65||eventEnd)enterEvadeMode();
    }
};

// port 15454 npc_anachronos_quest_trigger Kalimdor/zone_silithus.cpp
// the war at the scarab wall: with the event started, one SummonNextWave a tick (WavesInfo's spawn timers are 0) -
// the Kaldorei Infantry, Anubisath Conquerors, Qiraji Wasps and Tanks at SpawnLocation (24 s each), the wave index moving
// on inside the loop as the reference's does - and CheckEventFail: a grouped character's members beyond 65 yd with the quest
// incomplete fail it, and the event ends when all did or the character left. Wave four ends it (EnterEvadeMode: Reset).
struct PortAnachronosQuestTrigger : LocalCreatureAI {
    struct Wave { uint8_t count, used; uint32_t creature; };
    static constexpr Wave kWaves[5]={{30,0,15423},{3,35,15424},{12,38,15414},{6,50,15422},{15,15,15423}};
    static constexpr float kSpawns[57][3]={
        {-8085,1528,2.61f},{-8080,1526,2.61f},{-8085,1524,2.61f},{-8080,1522,2.61f},{-8085,1520,2.61f},
        {-8085,1524,2.61f},{-8080,1522,2.61f},{-8085,1520,2.61f},{-8080,1518,2.61f},{-8085,1516,2.61f},
        {-8085,1518,2.61f},{-8080,1516,2.61f},{-8080,1520,2.61f},{-8080,1424,2.61f},{-8085,1422,2.61f},
        {-8082,1528,2.61f},{-8078,1525,2.61f},{-8082,1524,2.61f},{-8078,1526,2.61f},{-8082,1527,2.61f},
        {-8082,1524,2.61f},{-8078,1522,2.61f},{-8082,1520,2.61f},{-8078,1518,2.61f},{-8082,1516,2.61f},
        {-8082,1523,2.61f},{-8078,1521,2.61f},{-8082,1528,2.61f},{-8078,1519,2.61f},{-8082,1526,2.61f},
        {-8082,1524,2.61f},{-8078,1522,2.61f},{-8082,1520,2.61f},{-8078,1518,2.61f},{-8082,1516,2.61f},
        {-8088,1510,2.61f},{-8084,1520,2.61f},{-8088,1530,2.61f},
        {-8080,1513,2.61f},{-8082,1523,2.61f},{-8085,1518,2.61f},{-8082,1516,2.61f},{-8085,1520,2.61f},{-8080,1528,2.61f},
        {-8082,1513,2.61f},{-8079,1523,2.61f},{-8080,1531,2.61f},{-8079,1516,2.61f},{-8082,1520,2.61f},{-8080,1518,2.61f},
        {-8081,1514,2.61f},{-8081,1520,2.61f},{-8081,1526,2.61f},{-8081,1512,2.61f},{-8082,1520,2.61f},{-8081,1528,2.61f},
        {-8082,1513,2.61f}};
    static constexpr float kSpawnO[57]={3.141592f,3.141592f,3.141592f,3.141592f,3.141592f,3.141592f,3.141592f,3.141592f,3.141592f,3.141592f,
        3.141592f,3.141592f,3.141592f,3.141592f,3.141592f,3.141592f,3.141592f,3.141592f,3.141592f,3.141592f,3.141592f,3.141592f,3.141592f,
        3.141592f,3.141592f,3.141592f,3.141592f,3.141592f,3.141592f,3.141592f,3.141592f,3.141592f,3.141592f,3.141592f,3.141592f,
        0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,3.141592f};
    uint64_t playerGuid=0;uint32_t waveTimer=2000,announceTimer=1000;uint8_t waveCount=0;bool eventStarted=false,announced=false,failed=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {playerGuid=0;waveTimer=2000;announceTimer=1000;waveCount=0;eventStarted=false;announced=false;failed=false;setVisible(false);}
    void start(uint64_t player) {failed=false;playerGuid=player;eventStarted=true;announced=true;}
    void summonNextWave() {
        const uint32_t loc=kWaves[waveCount].used,count=loc+kWaves[waveCount].count;
        for(uint32_t i=loc;i<=count&&i<57;++i) {
            summon(kWaves[waveCount].creature,kSpawns[i][0],kSpawns[i][1],kSpawns[i][2],kSpawnO[i],kLocalSummonTimedOrDead,24000);
            if(i>=30)waveCount=1;
            if(i>=33)waveCount=2;
            if(i>=45)waveCount=3;
            if(i>=51)waveCount=4;
        }
        waveTimer=0;announceTimer=0;
    }
    void checkEventFail() {
        auto* p=playerUnit(playerGuid);if(!p)return;
        const auto group=g.partyOf(p->guid);if(!group)return;
        uint32_t members=0,failedMembers=0;
        for(auto* m:players()) {
            if(!m||g.partyOf(m->guid)!=group)continue;
            const bool incomplete=std::any_of(m->quests.begin(),m->quests.end(),[](const auto& q){return q.id==PortAnachronos::kQuest&&q.status==LocalQuestStatus::Active;});
            if(!withinDist(m->guid,65.f)&&incomplete){g.pendingScriptCommits.push_back({m->guid,kLocalPendingQuestEvent|kLocalPendingQuestFail|PortAnachronos::kQuest,0,1});++failedMembers;}
            ++members;
        }
        if(members==failedMembers||!withinDist(p->guid,65.f))failed=true;
    }
    void updateAI(uint32_t diff) override {
        if(!playerGuid||!eventStarted)return;
        if(waveCount<4) {
            if(!announced&&announceTimer<=diff){talk(0);announced=true;}
            else if(announceTimer>diff)announceTimer-=diff;
            if(waveTimer<=diff)summonNextWave();
            else waveTimer-=diff;
        }
        checkEventFail();
        if(waveCount==4||failed)reset();
    }
};

// port 15414 npc_qiraj_war_spawn Kalimdor/zone_silithus.cpp
// port 15422 npc_qiraj_war_spawn Kalimdor/zone_silithus.cpp
// port 15423 npc_qiraj_war_spawn Kalimdor/zone_silithus.cpp
// port 15424 npc_qiraj_war_spawn Kalimdor/zone_silithus.cpp
// the war's soldiers: a Qiraji (wasp, tank, conqueror) attacks the nearest Kaldorei Infantry within 20 yd, an
// infantryman one of the three Qiraji kinds at random; when the victim goes it looks again. The Poison Cloud, frost and fire
// casts, Stop Time and the infantry's random display are presentation the realm does not show; its corpse goes at death.
struct PortQirajWarSpawn : LocalCreatureAI {
    bool hasTarget=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {hasTarget=false;}
    void justEngagedWith(uint64_t) override {}
    void justDied(uint64_t) override {despawnOrUnsummon(me());}
    void updateAI(uint32_t) override {
        if(!hasTarget) {
            LocalRealmNpc* target=nullptr;
            if(entry==15424||entry==15422||entry==15414)target=findNearestCreature(15423,20.f);
            if(entry==15423){const uint32_t tar=urand(0,2);target=findNearestCreature(tar==0?15422u:tar==1?15424u:15414u,20.f);}
            hasTarget=true;
            if(target)attackStart(me(),target->guid);
        }
        if(!updateVictim()){hasTarget=false;return;}
        doMeleeAttackIfReady();
    }
};

// port 22916 npc_clintar_spirit Kalimdor/zone_moonglade.cpp
// No Mere Dream (10965): summoned by Clintar Dreamwalker's SmartAI at the accept, the spirit starts with a character
// within 5 yd who has the quest incomplete (none: it dies) and walks its 41 points (Clintar_spirit_WP, walking); at the points
// with an event it waits: the start line, the Aspect of the Raven (22915) summoned at point 20 to attack it, and at point 40
// CompleteQuest, 4.5 s later TalkedToCreature and its death. It helps its character in combat; its death fails the quest.
// The emote states are presentation the realm does not show.
struct PortClintarSpirit : LocalEscortAI {
    enum : uint32_t { kQuest=10965, kAspectRaven=22915 };
    static constexpr float kWp[41][4]={
        {7465.28f,-3115.46f,439.327f,4000},{7476.49f,-3101,443.457f,0},{7486.57f,-3085.59f,439.478f,0},{7472.19f,-3085.06f,443.142f,0},
        {7456.92f,-3085.91f,438.862f,0},{7446.68f,-3083.43f,438.245f,0},{7446.17f,-3080.21f,439.826f,6000},{7452.41f,-3085.8f,438.984f,0},
        {7469.11f,-3084.94f,443.048f,0},{7483.79f,-3085.44f,439.607f,0},{7491.14f,-3090.96f,439.983f,0},{7497.62f,-3098.22f,436.854f,0},
        {7498.72f,-3113.41f,434.596f,0},{7500.06f,-3122.51f,434.749f,0},{7504.96f,-3131.53f,434.475f,0},{7504.31f,-3133.53f,435.693f,6000},
        {7504.55f,-3133.27f,435.476f,15000},{7501.99f,-3126.01f,434.93f,0},{7490.76f,-3114.97f,434.431f,0},{7479.64f,-3105.51f,431.123f,0},
        {7474.63f,-3086.59f,428.994f,2000},{7472.96f,-3074.18f,427.566f,0},{7472.25f,-3063,428.268f,0},{7473.46f,-3054.22f,427.588f,0},
        {7475.08f,-3053.6f,428.653f,6000},{7474.66f,-3053.56f,428.433f,4000},{7471.81f,-3058.84f,427.073f,0},{7472.16f,-3064.91f,427.772f,0},
        {7471.56f,-3085.36f,428.924f,0},{7473.56f,-3093.48f,429.294f,0},{7478.94f,-3104.29f,430.638f,0},{7484.46f,-3109.61f,432.769f,0},
        {7490.23f,-3111.08f,434.431f,0},{7496.29f,-3108,434.783f,0},{7497.46f,-3100.66f,436.191f,0},{7495.64f,-3093.39f,438.349f,0},
        {7492.44f,-3086.01f,440.267f,0},{7498.26f,-3076.44f,440.808f,0},{7506.4f,-3067.35f,443.64f,0},{7518.37f,-3057.42f,445.584f,0},
        {7517.51f,-3056.3f,444.568f,4500}};
    uint8_t step=0;uint32_t currWP=0,eventTimer=0,checkPlayerTimer=1000;uint64_t playerGuid=0;bool eventOnWait=false;
    using LocalEscortAI::LocalEscortAI;
    bool questIncomplete(const LocalRealmPlayer& p) const {
        return std::any_of(p.quests.begin(),p.quests.end(),[](const auto& q){return q.id==kQuest&&q.status==LocalQuestStatus::Active;});
    }
    bool questTaken(const LocalRealmPlayer& p) const {
        return std::any_of(p.quests.begin(),p.quests.end(),[](const auto& q){return q.id==kQuest&&q.status!=LocalQuestStatus::Rewarded;});
    }
    void reset() override {if(!playerGuid){step=0;currWP=0;eventTimer=0;checkPlayerTimer=1000;eventOnWait=false;}}
    void isSummonedBy(uint64_t) override {
        for(auto* p:players())if(p&&!p->dead&&withinDist(p->guid,5.f)&&questIncomplete(*p)){startEvent(*p);break;}
    }
    void justDied(uint64_t) override {
        if(!playerGuid)return;
        if(auto* p=playerUnit(playerGuid);p&&questIncomplete(*p)) {
            g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|kLocalPendingQuestFail|kQuest,0,1});
            playerGuid=0;reset();
        }
    }
    void enterEvadeMode() override {
        if(auto* p=playerUnit(playerGuid))if(const uint64_t foe=g.playerAttackerForHelper(*p)){attackStart(me(),foe);return;}
        LocalEscortAI::enterEvadeMode();
    }
    void startEvent(LocalRealmPlayer& p) {
        if(!questIncomplete(p)||self->targetGuid||hasEscortState(kStateEscorting))return;
        waypointList.clear();
        for(uint32_t i=0;i<41;++i)waypointList.push_back({entry,i,kWp[i][0],kWp[i][1],kWp[i][2],uint32_t(kWp[i][3])});
        playerGuid=p.guid;setWalk(true);
        // npc_escortAI::Start(true, PlayerGUID): the path above, no quest of its own.
        activeAttacker=true;escortPlayer=p.guid;questForEscort=0;
        g.npcMoveIdle(*self);g.npcSetFlags(*self,0);currentWP=0;addEscortState(kStateEscorting);
    }
    void npcKill(){if(!self->dead)g.npcKillSelf(*self,players());}
    void updateAI(uint32_t diff) override {
        LocalEscortAI::updateAI(diff);
        if(!playerGuid){npcKill();return;}
        if(!self->targetGuid&&!eventOnWait) {
            if(checkPlayerTimer<=diff) {
                if(auto* p=playerUnit(playerGuid))if(const uint64_t foe=g.playerAttackerForHelper(*p))attackStart(me(),foe);
                checkPlayerTimer=1000;
            } else checkPlayerTimer-=diff;
        }
        if(eventOnWait&&eventTimer<=diff) {
            auto* p=playerUnit(playerGuid);
            if(!p||!questTaken(*p)){npcKill();return;}
            switch(currWP) {
                case 0:if(step==0){talk(0,playerGuid);eventTimer=8000;step=1;}else eventOnWait=false;break;
                case 6:case 15:case 24:if(step==0){eventTimer=5000;step=1;}else eventOnWait=false;break;
                case 16:if(step==0){eventTimer=15000;step=1;}else eventOnWait=false;break;
                case 20:
                    if(step==0) {
                        if(auto* mob=summon(kAspectRaven,7472.96f,-3074.18f,427.566f,0,kLocalSummonCorpseTimed,2000)){g.addThreat(*mob,guid,10000);attackStart(*mob,guid);}
                        eventTimer=2000;step=1;
                    } else eventOnWait=false;
                    break;
                case 25:if(step==0){eventTimer=4000;step=1;}else eventOnWait=false;break;
                case 40:
                    if(step==0){g.npcKillCredit(*p,entry);eventTimer=1500;step=1;} // Player::CompleteQuest: its one objective is this entry
                    else if(step==1){eventTimer=3000;step=2;}
                    else {playerGuid=0;reset();npcKill();} // TalkedToCreature: the objective is full already
                    break;
                default:eventOnWait=false;break;
            }
        } else if(eventOnWait)eventTimer-=diff;
    }
    void waypointReached(uint32_t id) override {currWP=id;eventTimer=0;step=0;eventOnWait=true;}
};

// port 21417 npc_invis_infernal_caster Outland/zone_shadowmoon_valley.cpp
// Besieged! (10562 / 10595): the invisible caster summons an Infernal Attacker (21419, DEAD_DESPAWN) at its spot on
// the ground at Reset and whenever its infernal dies (SetData 1 1); 1-3 s later, then every 12 s, an infernal still
// invisible is hit by Summon Infernal (37277, a DUMMY at it: the falling meteor, not shown) - its SpellHit reveals it.
struct PortInvisInfernalCaster : LocalCreatureAI {
    enum : uint32_t { kInfernal=21419, evCast=1 };
    LocalBossEventMap localEvents;uint64_t infernalGuid=0;
    using LocalCreatureAI::LocalCreatureAI;
    void summonInfernal() {
        if(auto* m=summon(kInfernal,self->x,self->y,self->z+0.05f,0,kLocalSummonDead,0))infernalGuid=m->guid;
    }
    void reset() override {localEvents.reset();summonInfernal();localEvents.schedule(evCast,1000+urand(0,2000));}
    void setData(uint32_t id,uint32_t data) override {if(id==1&&data==1)summonInfernal();}
    void updateAI(uint32_t diff) override {
        localEvents.update(diff);
        while(const uint32_t id=localEvents.execute()) {
            if(id!=evCast)continue;
            if(auto* m=creatureUnit(infernalGuid);m&&!m->dead&&m->npcHidden)
                if(auto* ai=g.bindAI(*m,players()))ai->spellHit(guid,37277);
            localEvents.schedule(evCast,12000);
        }
    }
};

// port 21419 npc_infernal_attacker Outland/zone_shadowmoon_valley.cpp
// the Infernal Attacker: invisible (MODEL_INVISIBLE: hidden here) and wandering 5 yd until its caster's Summon
// Infernal hits it - then PACIFIED, NOT_SELECTABLE and IMMUNE_TO_PC go and it shows; its death tells the caster (SetData).
struct PortInfernalAttacker : LocalCreatureAI {
    uint64_t casterGuid=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setVisible(false);moveRandom(5.f);}
    void isSummonedBy(uint64_t summoner) override {if(creatureUnit(summoner))casterGuid=summoner;}
    void justDied(uint64_t) override {if(auto* caster=creatureUnit(casterGuid))setDataOn(*caster,1,1);}
    void spellHit(uint64_t,uint32_t spell) override {
        if(spell!=37277)return;
        setUnitFlag(kLocalUnitFlagPacified|kLocalUnitFlagNotSelectable|kLocalUnitFlagImmuneToPc,false);
        setVisible(true);
    }
};

// port 17375 npc_stillpine_capitive Kalimdor/zone_azuremyst_isle.cpp
// The Prophecy of Akida (9544): the Bristlelimb Cage's go_bristlelimb_cage::OnGossipHello starts the nearest
// captive within 5 yd (startMoving): its line to the character, a walk 3 yd ahead, then at the point the character's
// RewardPlayerAndGroupAtEvent of the captive and the despawn 3.5 s later. (Reset's cage rearm is the object's own.)
struct PortStillpineCaptive : LocalCreatureAI {
    enum : uint32_t { kCaptiveSay=0, kPointInit=1, kEventDespawn=1 };
    uint64_t playerGuid=0;bool movementComplete=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reset();playerGuid=0;movementComplete=false;}
    void startMoving(uint64_t owner) {
        if(owner){talk(kCaptiveSay,owner);playerGuid=owner;}
        // GetNearPosition(3, 0): 3 yd ahead along the orientation.
        movePoint(kPointInit,self->x+3.f*std::cos(self->orientation),self->y+3.f*std::sin(self->orientation),self->z);
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||id!=kPointInit)return;
        if(auto* p=playerUnit(playerGuid)) {
            // Player::RewardPlayerAndGroupAtEvent: the living party members within 74 yd too.
            const auto group=g.partyOf(p->guid);
            for(auto* m:players())if(m&&(m==p||(group&&g.partyOf(m->guid)==group&&!m->dead&&m->mapId==p->mapId&&m->instanceId==p->instanceId&&
                distance2(m->x,m->y,m->z,p->x,p->y,p->z)<=74.f*74.f)))g.npcKillCredit(*m,self->entry);
        }
        movementComplete=true;events.schedule(kEventDespawn,3500);
    }
    void updateAI(uint32_t diff) override {
        if(!movementComplete)return;
        events.update(diff);
        if(events.execute()==kEventDespawn)despawnOrUnsummon(*self);
    }
};

// port 646 boss_mr_smite EasternKingdoms/Deadmines/boss_mr_smite.cpp
struct PortMrSmite : LocalCreatureAI {
    enum : uint32_t { kStomp=6432, kSlam=6435, kEquipSword=1, kEquipTwoSwords=2, kEquipMace=3,
        kCheckHealth1=1, kCheckHealth2=2, kSmiteSlam=3, kSwapWeapon1=4, kSwapWeapon2=5, kRestoreCombat=6, kKneel=7,
        kSaySwap1=2, kSaySwap2=3 };
    bool health67=false,health34=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        health67=false;health34=false;
        // LoadEquipment(EQUIP_SWORD) and SetStandState(STAND) are cosmetic here.
        me().npcDualWield=2; // SetCanDualWield(false)
        setUnitFlag(kLocalUnitFlagPacified,false);
        setReactState(2);
    }
    void justEngagedWith(uint64_t) override {
        events.schedule(kCheckHealth1,500);events.schedule(kCheckHealth2,500);events.schedule(kSmiteSlam,3000);
    }
    void swapStart(uint32_t point,uint8_t say) {
        castSpell(guid,kStomp);
        events.delayEvents(10000);
        movePoint(point,1.859f,-780.72f,9.831f);
        talk(say);
        setUnitFlag(kLocalUnitFlagPacified,true);
        setReactState(0);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        switch(events.execute()) {
            case kCheckHealth1:
                if(healthBelowPct(67)&&!health67){swapStart(kEquipTwoSwords,kSaySwap1);health67=true;break;}
                events.schedule(kCheckHealth1,500);break;
            case kCheckHealth2:
                if(healthBelowPct(34)&&!health34){swapStart(kEquipMace,kSaySwap2);health34=true;break;}
                events.schedule(kCheckHealth2,500);break;
            case kSmiteSlam:
                if(healthBelowPct(33)){castSpell(victim(),kSlam);events.schedule(kSmiteSlam,6000);break;}
                events.schedule(kSmiteSlam,500);break;
            case kSwapWeapon1:me().npcDualWield=1;break; // LoadEquipment(EQUIP_TWO_SWORDS), SetCanDualWield(true)
            case kSwapWeapon2:me().npcDualWield=2;break; // LoadEquipment(EQUIP_MACE), SetCanDualWield(false)
            case kRestoreCombat:
                setReactState(2);setUnitFlag(kLocalUnitFlagPacified,false);
                if(victim())moveChase();
                break;
            case kKneel:break; // SendMeleeAttackStop, SetStandState(KNEEL)
            default:break;
        }
        doMeleeAttackIfReady();
    }
    void movementInform(uint32_t type,uint32_t point) override {
        if(type!=kLocalMotionPoint)return;
        setFacing(5.558f);
        events.schedule(point==kEquipTwoSwords?kSwapWeapon1:kSwapWeapon2,1500);
        events.schedule(kRestoreCombat,3000);
        events.schedule(kKneel,0);
    }
};

// port 12423 npc_garments_of_quests World/npcs_special.cpp
// port 12427 npc_garments_of_quests World/npcs_special.cpp
// port 12428 npc_garments_of_quests World/npcs_special.cpp
// port 12429 npc_garments_of_quests World/npcs_special.cpp
// port 12430 npc_garments_of_quests World/npcs_special.cpp
// the wounded of the priests' Garments quests: Lesser Heal (Rank 2) stands them up, Power
// Word: Fortitude (Rank 1) then thanks and credits the priest on the quest (TalkedToCreature);
// five seconds later they say goodbye and walk their two script_waypoint points
// (npc_escortAI::Start, despawned at the end). SetPvP and the kneeling stand state are not shown.
struct PortGarmentsOfQuests : LocalCreatureAI {
    enum : uint32_t { kLesserHealR2=2052, kFortitudeR1=1243 };
    enum : uint8_t { kSayThanks=0, kSayGoodbye=1, kSayHealed=2 };
    struct Point { float x,y,z; };
    uint64_t casterGuid=0;bool isHealed=false,canRun=false,escorting=false;uint32_t runAwayTimer=5000;
    using LocalCreatureAI::LocalCreatureAI;
    static uint32_t questOf(uint32_t e) {
        switch(e){case 12429:return 5621;case 12423:return 5624;case 12427:return 5625;case 12430:return 5648;case 12428:return 5650;default:return 0;}
    }
    // script_waypoint (the pinned db_world dump): each creature's points 0 and 1.
    static std::array<Point,2> pathOf(uint32_t e) {
        switch(e) {
            case 12423:return {{{-9509.72f,-147.03f,58.74f},{-9517.07f,-172.82f,58.66f}}};
            case 12427:return {{{-5689.2f,-456.44f,391.08f},{-5700.37f,-450.77f,393.19f}}};
            case 12428:return {{{2454.09f,361.26f,31.51f},{2472.03f,378.08f,30.98f}}};
            case 12429:return {{{9654.19f,909.58f,1272.11f},{9642.53f,908.11f,1269.1f}}};
            default:return {{{161.65f,-4779.34f,14.64f},{140.71f,-4813.56f,17.04f}}}; // 12430
        }
    }
    void reset() override {
        casterGuid=0;isHealed=false;canRun=false;escorting=false;runAwayTimer=5000;
        me().health=uint32_t(uint64_t(me().maxHealth)*70/100); // SetHealth(CountPctFromMaxHealth(70))
    }
    void spellHit(uint64_t caster,uint32_t spell) override {
        if(spell!=kLesserHealR2&&spell!=kFortitudeR1)return;
        if(engaged())return;
        if(isHealed&&canRun)return;
        auto* p=playerUnit(caster);if(!p)return;
        const uint32_t quest=questOf(entry);
        if(std::any_of(p->quests.begin(),p->quests.end(),[&](const auto& q){return q.id==quest&&q.status==LocalQuestStatus::Active;})) {
            if(isHealed&&!canRun&&spell==kFortitudeR1){talk(kSayThanks,caster);canRun=true;}
            else if(!isHealed&&spell==kLesserHealR2){casterGuid=caster;talk(kSayHealed,caster);isHealed=true;} // SetStandState(STAND)
        }
        if(canRun)g.npcKillCredit(*p,entry); // Player::TalkedToCreature
    }
    void updateAI(uint32_t diff) override {
        if(canRun&&!engaged()&&!escorting) {
            if(runAwayTimer<=diff) {
                if(playerUnit(casterGuid)) {
                    talk(kSayGoodbye,casterGuid);
                    self->npcWalking=true;escorting=true;
                    const auto path=pathOf(entry);movePoint(1,path[0].x,path[0].y,path[0].z);
                } else enterEvadeMode();
                runAwayTimer=30000;
            } else runAwayTimer-=diff;
        }
        if(!updateVictim())return;
        doMeleeAttackIfReady();
    }
    void movementInform(uint32_t type,uint32_t point) override {
        if(type!=kLocalMotionPoint||!escorting)return;
        const auto path=pathOf(entry);
        if(point==1)movePoint(2,path[1].x,path[1].y,path[1].z);
        else if(point==2){escorting=false;self->npcDespawnPending=true;self->npcDespawnDelayMs=1;} // the escort's end: DespawnAtEnd
    }
};

// port 26248 npc_sinkhole_kill_credit Northrend/zone_borean_tundra.cpp
// port 26249 npc_sinkhole_kill_credit Northrend/zone_borean_tundra.cpp
// the sinkholes of Plug the Sinkholes (NullCreatureAI): Set Explosives Cart (the Incendiary
// Explosives' dummy at the nearest sinkhole) from a character on the quest starts the sequence - the cart
// and its blasts, a Scourged Burrower that emerges and dies - and its last step credits the character
// (Player::KilledMonster of the sinkhole). The cart (Summon Cart's GAMEOBJECT_TYPE_DOOR, which the realm
// does not place), its faction and door state and the worm's flags and emerge emote are presentation
// the realm does not keep.
struct PortSinkholeKillCredit : LocalCreatureAI {
    enum : uint32_t { kQuestPlugTheSinkholes=11897, kSetCart=46797, kExplodeCart=46799, kSummonWorm=46800,
        kScourgedBurrower=26250 };
    uint32_t phaseTimer=30000;uint8_t phase=0;uint64_t casterGuid=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {phaseTimer=30000;phase=0;casterGuid=0;}
    void spellHit(uint64_t caster,uint32_t spell) override {
        if(phase||spell!=kSetCart)return;
        auto* p=playerUnit(caster);
        if(p&&std::any_of(p->quests.begin(),p->quests.end(),[](const auto& q){return q.id==kQuestPlugTheSinkholes&&q.status==LocalQuestStatus::Active;})) {
            phase=1;phaseTimer=0;casterGuid=caster;
        }
    }
    void updateAI(uint32_t diff) override {
        if(!phase)return;
        if(phaseTimer>diff){phaseTimer-=diff;return;}
        switch(phase) {
            case 1:doCastSelf(kExplodeCart,true);phaseTimer=3000;phase=2;break; // and Summon Cart 46798
            case 2:doCastSelf(kExplodeCart,true);phaseTimer=3000;phase=3;break;
            case 3:doCastSelf(kExplodeCart,true);phaseTimer=2000;phase=5;break; // @fixme: phase 4 is missing...
            case 5:doCastSelf(kSummonWorm,true);phaseTimer=1000;phase=6;break;
            case 6:
                doCastSelf(kExplodeCart,true);
                if(auto* worm=findNearestCreature(kScourgedBurrower,3.f))g.npcKillSelf(*worm,players()); // Unit::Kill(me, worm), not lootable
                phaseTimer=2000;phase=7;break;
            case 7:
                doCastSelf(kExplodeCart,true);
                if(auto* p=playerUnit(casterGuid))g.npcKillCredit(*p,entry);
                phaseTimer=5000;phase=8;break;
            default:enterEvadeMode();break;
        }
    }
};

// port 29677 npc_frosthound Northrend/zone_storm_peaks.cpp
// port 29903 npc_frosthound Northrend/zone_storm_peaks.cpp
// Sniffing Out the Perpetrator (12855 / 12910): the boarded hound takes its rider's faction, starts Frosthound
// Periodic (54993: every 10 s for 120 s Summon Stormforged Pursuer 29696 within 16 yd, a pursuer of 20 s out of combat that
// follows or attacks it), walks its script_waypoint path with the rider (npc_escortAI::Start) and says its sniffing line;
// at point 0 the seen line, at the completion point (34, Frostbite 19) its lines and its summoner's KilledMonsterCredit
// of the Frosthound (29677) for both factions, the pursuers gone. It neither attacks nor evades nor dies to the script.
struct PortFrosthound : LocalEscortAI {
    enum : uint32_t { kFrosthound=29677, kFrostbite=29903, kPursuer=29696, kSniff=0, kSeen=1, kConfront=2, kTrackedComplete=3 };
    uint32_t completionWaypoint=34, pursuerTimer=0, pursuerLeft=0;
    std::vector<uint64_t> pursuers; // SummonList _summons
    using LocalEscortAI::LocalEscortAI;
    void despawnSummons() {
        const auto list=pursuers;pursuers.clear();
        for(const auto id:list)if(auto* m=g.npc(id);m&&m->npcSummonType&&!m->npcUnsummoned)g.npcUnsummon(*m,players());
    }
    void initializeAI() override {completionWaypoint=entry==kFrostbite?19:34;reset();}
    void reset() override {despawnSummons();pursuerTimer=0;pursuerLeft=0;}
    void attackStart(uint64_t) {}
    void justEngagedWith(uint64_t) override {}
    void enterEvadeMode() override {}
    void justDied(uint64_t) override {}
    static uint32_t raceFaction(uint8_t race) {
        static constexpr uint32_t factions[]={0,1,2,3,4,5,6,115,116,0,1610,1629}; // ChrRaces.dbc FactionID
        return race<12?factions[race]:0u;
    }
    void passengerBoarded(uint64_t who,bool apply) override {
        auto* p=playerUnit(who);if(!p||!apply)return;
        if(const uint32_t f=raceFaction(p->race))setFaction(f);
        pursuerTimer=10000;pursuerLeft=12; // Frosthound Periodic: a 10 s amplitude for 120 s
        start(false,who,0);
        talk(kSniff,guid);
    }
    void waypointReached(uint32_t waypointId) override {
        auto* p=playerForEscort();if(!p)return;
        if(waypointId==0)talk(kSeen,p->guid);
        else if(waypointId==completionWaypoint) {
            talk(kTrackedComplete,guid);talk(kConfront,p->guid);
            if(auto* summoner=playerUnit(self->npcSummoner))g.npcKillCredit(*summoner,kFrosthound); // same credit for Alliance and Horde
            despawnSummons();pursuerLeft=0;
        }
    }
    void updateAI(uint32_t diff) override {
        LocalEscortAI::updateAI(diff);
        if(pursuerLeft) {
            if(pursuerTimer<=diff) {
                pursuerTimer=10000;--pursuerLeft;
                // Summon Stormforged Pursuer (TARGET_DEST_CASTER_RANDOM, 16 yd): out of combat it leaves after 20 s.
                const float a=float(urand(0,6283))/1000.f,r=float(urand(0,1600))/100.f;
                if(auto* m=summon(kPursuer,self->x+r*std::cos(a),self->y+r*std::sin(a),self->z,self->orientation,kLocalSummonTimedOutOfCombat,20000)) {
                    pursuers.push_back(m->guid);
                    if(urand(0,1))moveFollowBy(*m,guid,0.f,0.f);else g.npcAttackCreature(*m,*self,players()); // MoveFollow(me) or AttackStart(me)
                }
            } else pursuerTimer-=diff;
        }
    }
    void updateEscortAI(uint32_t) override {} // UpdateVictim without a melee swing
};

// port 349 npc_corporal_keeshan EasternKingdoms/zone_redridge_mountains.cpp
// Missing In Action: Keeshan walks home with the character (npc_escortAI), sits down at point 39 to rest,
// runs from point 65 and credits the quest at 115 (GroupEventHappens); in combat Mocking Blow every 5 s (the
// script's Shield Bash timer casts Mocking Blow too).
struct PortCorporalKeeshan : LocalEscortAI {
    enum : uint32_t { kQuestMissingInAction=219, kMockingBlow=21008, kFactionEscorteeNNeutralActive=250 };
    uint32_t phase=0,timer=0,mockingBlowTimer=5000,shieldBashTimer=8000;
    using LocalEscortAI::LocalEscortAI;
    void reset() override {timer=0;phase=0;mockingBlowTimer=5000;shieldBashTimer=8000;setUnitFlag(kLocalUnitFlagImmuneToNpc,true);}
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest!=kQuestMissingInAction)return;
        talk(0,player);
        setWalk(true);
        start(true,player,quest);
        setUnitFlag(kLocalUnitFlagImmuneToNpc,false);
        setFaction(kFactionEscorteeNNeutralActive);
    }
    void waypointReached(uint32_t waypointId) override {
        auto* p=playerForEscort();if(!p)return;
        if(waypointId>=65)setWalk(false);
        switch(waypointId) {
            case 39:setEscortPaused(true);timer=2000;phase=1;break;
            case 65:setWalk(false);break;
            case 115:groupEventHappens(p->guid,kQuestMissingInAction);timer=2000;phase=4;break;
            default:break;
        }
    }
    void updateAI(uint32_t diff) override {
        LocalEscortAI::updateAI(diff);
        if(phase) {
            if(timer<=diff) {
                switch(phase) {
                    case 1:setStandState(1);timer=1000;phase=2;break; // UNIT_STAND_STATE_SIT
                    case 2:talk(1);timer=15000;phase=3;break;
                    case 3:talk(2);setStandState(0);setEscortPaused(false);timer=0;phase=0;break;
                    case 4:talk(3);timer=2500;phase=5;break;
                    case 5:talk(4);timer=0;phase=0;break;
                    default:break;
                }
            } else timer-=diff;
        }
        if(!updateVictim())return;
        if(mockingBlowTimer<=diff){doCastVictim(kMockingBlow);mockingBlowTimer=5000;}else mockingBlowTimer-=diff;
        if(shieldBashTimer<=diff){doCastVictim(kMockingBlow);shieldBashTimer=8000;}else shieldBashTimer-=diff;
        doMeleeAttackIfReady();
    }
    // The base's UpdateEscortAI is not reached: the script's UpdateAI swings itself.
    void updateEscortAI(uint32_t) override {}
};

// port 3465 npc_gilthares Kalimdor/zone_the_barrens.cpp
// Free From the Hold: Gilthares walks out of the Southsea camp with the character, says his lines at the
// points and credits the quest at 53; at a creature's attack on the Merchant Coast (the character's reported
// area stands for the creature's own) one time in four his aggro line.
struct PortGilthares : LocalEscortAI {
    enum : uint32_t { kQuestFreeFromHold=898, kFactionEscorteeHNeutralActive=232, kAreaMerchantCoast=391 };
    using LocalEscortAI::LocalEscortAI;
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest!=kQuestFreeFromHold)return;
        setFaction(kFactionEscorteeHNeutralActive);
        setStandState(0);
        talk(0,player);
        setWalk(true);
        start(false,player,quest);
    }
    void waypointReached(uint32_t waypointId) override {
        auto* p=playerForEscort();if(!p)return;
        switch(waypointId) {
            case 16:talk(1,p->guid);break;
            case 17:talk(2,p->guid);break;
            case 18:talk(3,p->guid);break;
            case 37:talk(5,p->guid);break;
            case 47:talk(6,p->guid);break;
            case 53:talk(7,p->guid);groupEventHappens(p->guid,kQuestFreeFromHold);break;
            default:break;
        }
    }
    void justEngagedWith(uint64_t who) override {
        if(urand(0,3))return; // rand() % 4
        const auto area=g.playerAreas.find(escortPlayer);
        if(!playerUnit(who)&&area!=g.playerAreas.end()&&area->second.second==kAreaMerchantCoast)talk(4,who);
    }
};

// port 3439 npc_wizzlecrank_shredder Kalimdor/zone_the_barrens.cpp
// Wizzlecrank's Shredder: the shredder walks off with the character (no quest given to the escort: its
// death fails nothing), two Southsea mercenaries ambush it at 17, from 24 the closing lines every 5 s, then the
// quest's GroupEventHappens and Pilot Wizzlecrank, beside which the shredder lies down and takes back its faction.
struct PortWizzlecrankShredder : LocalEscortAI {
    enum : uint32_t { kQuestEscape=863, kPilotWizz=3451, kMercenary=3282, kFactionRatchet=637 };
    bool isPostEvent=false;uint32_t postEventTimer=1000,postEventCount=0;
    using LocalEscortAI::LocalEscortAI;
    void reset() override {
        if(!hasEscortState(kStateEscorting)) {
            if((self->npcBytes1&0xFFu)==7)setStandState(0); // UNIT_STAND_STATE_DEAD
            isPostEvent=false;postEventTimer=1000;postEventCount=0;
        }
    }
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest!=kQuestEscape)return;
        setFaction(kFactionRatchet);
        talk(0);
        setWalk(true);
        start(true,player,0);
    }
    void waypointReached(uint32_t waypointId) override {
        switch(waypointId) {
            case 0:talk(1);break;
            case 9:setWalk(true);break;
            case 17:
                if(auto* temp=summon(kMercenary,1128.489f,-3037.611f,92.701f,1.472f,kLocalSummonTimedOutOfCombat,120000)) {
                    talkBy(*temp,0);
                    summon(kMercenary,1160.172f,-2980.168f,97.313f,3.690f,kLocalSummonTimedOutOfCombat,120000);
                }
                break;
            case 24:isPostEvent=true;break;
            default:break;
        }
    }
    void waypointStart(uint32_t pointId) override {
        auto* p=playerForEscort();if(!p)return;
        if(pointId==9)talk(2,p->guid);
        else if(pointId==18){talk(3,p->guid);setWalk(false);}
    }
    void justSummoned(LocalRealmNpc& summoned) override {
        if(summoned.entry==kPilotWizz){setStandState(7);setFaction(0);} // UNIT_STAND_STATE_DEAD, RestoreFaction
        if(summoned.entry==kMercenary)attackStart(summoned,guid);
    }
    void updateEscortAI(uint32_t diff) override {
        if(!updateVictim()) {
            if(isPostEvent) {
                if(postEventTimer<=diff) {
                    switch(postEventCount) {
                        case 0:talk(4);break;
                        case 1:talk(5);break;
                        case 2:talk(6);break;
                        case 3:
                            if(auto* p=playerForEscort()) {
                                groupEventHappens(p->guid,kQuestEscape);
                                float x,y,z;nearPoint(guid,localCreatureCombatReach(g.content->npc(entry)),0.f,x,y,z);
                                summon(kPilotWizz,x,y,z,0.f,kLocalSummonTimed,180000);
                            }
                            break;
                        default:break;
                    }
                    ++postEventCount;postEventTimer=5000;
                } else postEventTimer-=diff;
            }
            return;
        }
        doMeleeAttackIfReady();
    }
};

// port 11856 npc_kaya_flathoof Kalimdor/zone_stonetalon_mountains.cpp
// Protect Kaya: three Grimtotem attack at point 16, Kaya credits the quest at 18 (no quest given to the
// escort: its death fails nothing).
struct PortKayaFlathoof : LocalEscortAI {
    enum : uint32_t { kQuestProtectKaya=6523, kRuffian=11910, kBrute=11912, kSorcerer=11913, kFactionEscorteeNNeutralPassive=113 };
    using LocalEscortAI::LocalEscortAI;
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest!=kQuestProtectKaya)return;
        setWalk(true);start(true,player,0);
        talk(0);setFaction(kFactionEscorteeNNeutralPassive);setUnitFlag(0x100u,false); // SetImmuneToPC(false)
    }
    void waypointReached(uint32_t waypointId) override {
        auto* p=playerForEscort();if(!p)return;
        if(waypointId==16) {
            talk(1);
            summon(kBrute,-48.53f,-503.34f,-46.31f,0.f,kLocalSummonTimedOutOfCombat,30000);
            summon(kRuffian,-38.85f,-503.77f,-45.90f,0.f,kLocalSummonTimedOutOfCombat,30000);
            summon(kSorcerer,-36.37f,-496.23f,-45.71f,0.f,kLocalSummonTimedOutOfCombat,30000);
        } else if(waypointId==18){setFacing(angleTo(p->guid));talk(2);groupEventHappens(p->guid,kQuestProtectKaya);}
    }
    void justSummoned(LocalRealmNpc& summoned) override {attackStart(summoned,guid);}
};

// port 10646 npc_lakota_windsong Kalimdor/zone_thousand_needles.cpp
// Free at Last: two Grimtotem Bandits at each of three ambushes (points 8, 14, 21), the quest at 45.
struct PortLakotaWindsong : LocalEscortAI {
    enum : uint32_t { kQuestFreeAtLast=4904, kGrimBandit=10758, kFactionEscorteeHNeutralActive=232 };
    using LocalEscortAI::LocalEscortAI;
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest!=kQuestFreeAtLast)return;
        talk(0,player);setFaction(kFactionEscorteeHNeutralActive);
        setWalk(true);start(false,player,quest);
    }
    void spawnBandits(int ambush) {
        static constexpr float kLoc[6][3]={{-4905.479492f,-2062.732666f,84.352f},{-4915.201172f,-2073.528320f,84.733f},{-4878.883301f,-1986.947876f,91.966f},
                                           {-4877.503906f,-1966.113403f,91.859f},{-4767.985352f,-1873.169189f,90.192f},{-4788.861328f,-1888.007813f,89.888f}};
        for(int i=0;i<2;++i)summon(kGrimBandit,kLoc[i+ambush][0],kLoc[i+ambush][1],kLoc[i+ambush][2],0.f,kLocalSummonTimedOrDead,60000);
    }
    void waypointReached(uint32_t waypointId) override {
        switch(waypointId) {
            case 8:talk(1);spawnBandits(0);break;
            case 14:talk(2);spawnBandits(2);break;
            case 21:talk(3);spawnBandits(4);break;
            case 45:talk(4);if(auto* p=playerForEscort())groupEventHappens(p->guid,kQuestFreeAtLast);break;
            default:break;
        }
    }
};

// port 10427 npc_paoka_swiftmountain Kalimdor/zone_thousand_needles.cpp
// Homeward Bound: three Highperch Wyverns at point 15, the closing line at 26, the quest at 27.
struct PortPaokaSwiftmountain : LocalEscortAI {
    enum : uint32_t { kQuestHomeward=4770, kWyvern=4107, kFactionEscorteeHNeutralActive=232 };
    using LocalEscortAI::LocalEscortAI;
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest!=kQuestHomeward)return;
        talk(0,player);setFaction(kFactionEscorteeHNeutralActive);
        setWalk(true);start(false,player,quest);
    }
    void waypointReached(uint32_t waypointId) override {
        static constexpr float kLoc[3][3]={{-4990.606f,-906.057f,-5.343f},{-4970.241f,-927.378f,-4.951f},{-4985.364f,-952.528f,-5.199f}};
        switch(waypointId) {
            case 15:talk(1);for(const auto& l:kLoc)summon(kWyvern,l[0],l[1],l[2],0.f,kLocalSummonTimedOrDead,60000);break;
            case 26:talk(2);break;
            case 27:if(auto* p=playerForEscort())groupEventHappens(p->guid,kQuestHomeward);break;
            default:break;
        }
    }
};

// port 2768 npc_professor_phizzlethorpe EasternKingdoms/zone_arathi_highlands.cpp
// Sunken Treasure: Phizzlethorpe's lines along the shore, two Vengeful Surges at point 9 (they attack
// him), his aggro line at every fight, the quest at 20.
struct PortProfessorPhizzlethorpe : LocalEscortAI {
    enum : uint32_t { kQuestSunkenTreasure=665, kVengefulSurge=2776, kFactionEscorteeNNeutralPassive=113 };
    using LocalEscortAI::LocalEscortAI;
    void waypointReached(uint32_t waypointId) override {
        auto* p=playerForEscort();if(!p)return;
        switch(waypointId) {
            case 4:talk(1,p->guid);break;
            case 5:talk(2,p->guid);break;
            case 8:talk(3);break;
            case 9:for(int i=0;i<2;++i)summon(kVengefulSurge,-2052.96f,-2142.49f,20.15f,1.0f,kLocalSummonCorpse,0);break;
            case 10:talk(5,p->guid);break;
            case 11:talk(6,p->guid);setWalk(false);break;
            case 19:talk(7,p->guid);break;
            case 20:talk(8);talk(9,p->guid);groupEventHappens(p->guid,kQuestSunkenTreasure);break;
            default:break;
        }
    }
    void justSummoned(LocalRealmNpc& summoned) override {attackStart(summoned,guid);}
    void justEngagedWith(uint64_t) override {talk(4);}
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest!=kQuestSunkenTreasure)return;
        talk(0,player);setWalk(true);start(false,player,quest);setFaction(kFactionEscorteeNNeutralPassive);
    }
};

// port 17312 npc_magwin Kalimdor/zone_azuremyst_isle.cpp
// A Cry for Help: 2 s after the accept Magwin speaks and takes the escort faction, 1 s later she walks
// (no quest given to the escort), 2 s later she stands up; the quest at point 28, her closing line 2 s after,
// then Cowlen's; at 29 her hug and thanks beside Cowlen.
struct PortMagwin : LocalEscortAI {
    enum : uint32_t { kQuestCryForHelp=9528, kCowlen=17311, kFactionEscorteeNNeutralPassive=113,
                      evAcceptQuest=1, evStartEscort=2, evStand=3, evTalkEnd=4, evCowlenTalk=5 };
    LocalBossEventMap localEvents; uint64_t questPlayer=0;
    using LocalEscortAI::LocalEscortAI;
    void reset() override {localEvents.reset();}
    void justEngagedWith(uint64_t who) override {talk(1,who);}
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest!=kQuestCryForHelp)return;
        questPlayer=player;localEvents.schedule(evAcceptQuest,2000);
    }
    void waypointReached(uint32_t waypointId) override {
        auto* p=playerForEscort();if(!p)return;
        switch(waypointId) {
            case 17:talk(2,p->guid);break;
            case 28:groupEventHappens(p->guid,kQuestCryForHelp);localEvents.schedule(evTalkEnd,2000);setWalk(false);break;
            case 29:if(auto* cowlen=findNearestCreature(kCowlen,50.f,true)){talk(5,cowlen->guid);talk(4,p->guid);}break;
            default:break;
        }
    }
    void updateEscortAI(uint32_t diff) override {
        localEvents.update(diff);
        if(const uint32_t id=localEvents.execute()) {
            switch(id) {
                case evAcceptQuest:if(playerUnit(questPlayer))talk(0,questPlayer);setFaction(kFactionEscorteeNNeutralPassive);localEvents.schedule(evStartEscort,1000);break;
                case evStartEscort:if(playerUnit(questPlayer)){setWalk(true);start(true,questPlayer,0);}localEvents.schedule(evStand,2000);break;
                case evStand:setStandState(0);break;
                case evTalkEnd:if(playerUnit(questPlayer))talk(3,questPlayer);localEvents.schedule(evCowlenTalk,2000);break;
                case evCowlenTalk:if(auto* cowlen=findNearestCreature(kCowlen,50.f,true))talkBy(*cowlen,0);break;
                default:break;
            }
        }
        LocalEscortAI::updateEscortAI(diff);
    }
};

// port 18210 npc_maghar_captive Outland/zone_nagrand.cpp
// port 18209 npc_kurenai_captive Outland/zone_nagrand.cpp
// Totem of Kar'dash: the captive shaman walks off with the character; Murkblood ambush at the accept and at
// a point on the way (their brute's and putrifier's lines), the quest on arrival; in combat Earthbind Totem at
// the engage, Chain Lightning, Frost Shock and below 30 % Healing Wave; a death before the quest is complete
// fails it. The Mag'har captive is given the quest (and takes the escort faction); the Kurenai one only the
// character (SetGUID), and has its Lightning and Shock lines.
struct PortTotemOfKardashCaptive : LocalEscortAI {
    enum : uint32_t { kChainLightning=16006, kEarthbindTotem=15786, kFrostShock=12548, kHealingWave=12491,
                      kRaider=18203, kBrute=18211, kScavenger=18207, kPutrifier=18202, kFactionEscorteeHNeutralActive=232 };
    const bool kurenai;
    const uint32_t questId;
    uint32_t chainLightningTimer=1000,healTimer=0,frostShockTimer=6000;
    PortTotemOfKardashCaptive(Impl& owner,const LocalRealmNpc& n):LocalEscortAI(owner,n),kurenai(n.entry==18209),questId(n.entry==18209?9879u:9868u){}
    void reset() override {chainLightningTimer=1000;healTimer=0;frostShockTimer=6000;}
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest!=questId)return;
        setStandState(0);
        if(!kurenai)setFaction(kFactionEscorteeHNeutralActive);
        setWalk(true);
        start(true,player,kurenai?0:quest);
        talk(0);
        const float ax=kurenai?-1520.6f:-1568.805786f,ay=kurenai?8468.4f:8533.873047f,az=kurenai?-4.1f:1.958f;
        const uint32_t ms=kurenai?50000:25000;
        if(kurenai) {
            summon(kRaider,ax+2.5f,ay-2.5f,az,0.f,kLocalSummonTimedOutOfCombat,ms);
            summon(kBrute,ax-2.5f,ay+2.5f,az,0.f,kLocalSummonTimedOutOfCombat,ms);
            summon(kScavenger,ax,ay,az,0.f,kLocalSummonTimedOutOfCombat,ms);
        } else {
            summon(kRaider,ax+2.5f,ay-2.5f,az,0.f,kLocalSummonTimedOutOfCombat,ms);
            summon(kPutrifier,ax-2.5f,ay+2.5f,az,0.f,kLocalSummonTimedOutOfCombat,ms);
            summon(kBrute,ax,ay,az,0.f,kLocalSummonTimedOutOfCombat,ms);
        }
    }
    void justEngagedWith(uint64_t) override {castSpell(guid,kEarthbindTotem);}
    void justDied(uint64_t) override {
        if(!hasEscortState(kStateEscorting))return;
        if(auto* p=playerForEscort())
            if(std::none_of(p->quests.begin(),p->quests.end(),[&](const LocalQuestProgress& q){return q.id==questId&&q.status==LocalQuestStatus::Complete;}))
                g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|kLocalPendingQuestFail|questId,0,1});
    }
    void waypointReached(uint32_t waypointId) override {
        if(waypointId==(kurenai?3u:7u)) {
            talk(kurenai?2:1);
            constexpr float bx=-1491.554321f,by=8506.483398f,bz=1.248f;
            if(auto* temp=summon(kPutrifier,bx,by,bz,0.f,kLocalSummonTimedOutOfCombat,25000))talkBy(*temp,kurenai?3:0);
            summon(kPutrifier,bx-2.5f,by-2.5f,bz,0.f,kLocalSummonTimedOutOfCombat,25000);
            summon(kScavenger,bx+2.5f,by+2.5f,bz,0.f,kLocalSummonTimedOutOfCombat,25000);
            summon(kScavenger,bx+2.5f,by-2.5f,bz,0.f,kLocalSummonTimedOutOfCombat,25000);
        } else if(waypointId==(kurenai?7u:16u)) {
            talk(kurenai?6:4);
            if(auto* p=playerForEscort())groupEventHappens(p->guid,questId);
            setWalk(false);
        }
    }
    void justSummoned(LocalRealmNpc& summoned) override {
        if(summoned.entry==kBrute)talkBy(summoned,kurenai?1:0);
        if(summoned.entry!=kRaider&&summoned.entry!=kBrute&&summoned.entry!=kScavenger&&summoned.entry!=kPutrifier)return; // IsTotem
        attackStart(summoned,guid);
    }
    void spellHitTarget(uint64_t,uint32_t spell) override {
        if(spell==kChainLightning){if(urand(0,kurenai?29:9))return;talk(kurenai?4:2);}
        if(kurenai&&spell==kFrostShock){if(urand(0,29))return;talk(5);}
    }
    void updateEscortAI(uint32_t diff) override {
        if(!updateVictim()||casting())return;
        if(chainLightningTimer<=diff){doCastVictim(kChainLightning);chainLightningTimer=urand(7000,14000);}else chainLightningTimer-=diff;
        if(healthBelowPct(30)){if(healTimer<=diff){castSpell(guid,kHealingWave);healTimer=5000;}else healTimer-=diff;}
        if(frostShockTimer<=diff){doCastVictim(kFrostShock);frostShockTimer=urand(7500,15000);}else frostShockTimer-=diff;
        doMeleeAttackIfReady();
    }
};

// port 22872 npc_cw_area_trigger Events/childrens_week.cpp (and 22851, 22905, 22838, 22831, 22829, 22839, 22866)
// Children's Week's Outland triggers (invisible, DISPLAY_INVISIBLE 11686): a character within 20 yd (2D) with
// its orphan out (getOrphanGUID: Orphan Out 58818 of that orphan - here the character's own living summon of the
// orphan's entry) and the trigger's quest incomplete gets AreaExploredOrEventHappens. (The Silvermoon trigger's
// Samuro emote is left out.)
static bool localOrphanOut(const std::vector<LocalRealmNpc>& npcs,const LocalRealmPlayer& p,uint32_t orphan) {
    return std::any_of(npcs.begin(),npcs.end(),[&](const LocalRealmNpc& m){return m.entry==orphan&&m.npcSummoner==p.guid&&!m.dead&&!m.npcUnsummoned&&!m.npcDespawned;});
}
static bool localQuestIncomplete(const LocalRealmPlayer& p,uint32_t quest) {
    return std::any_of(p.quests.begin(),p.quests.end(),[&](const LocalQuestProgress& q){return q.id==quest&&q.status==LocalQuestStatus::Active;});
}
static bool localPlayerAlliance(const LocalRealmPlayer& p){return p.race&&(kLocalRaceMaskAlliance&(1u<<(p.race-1u)));}
static constexpr uint32_t kLocalOrphanHuman=14305,kLocalOrphanOrcish=14444,kLocalOrphanBloodElf=22817,kLocalOrphanDraenei=22818,kLocalOrphanWolvar=33532;
// port 22829 npc_cw_area_trigger Events/childrens_week.cpp
// port 22831 npc_cw_area_trigger Events/childrens_week.cpp
// port 22838 npc_cw_area_trigger Events/childrens_week.cpp
// port 22839 npc_cw_area_trigger Events/childrens_week.cpp
// port 22851 npc_cw_area_trigger Events/childrens_week.cpp
// port 22866 npc_cw_area_trigger Events/childrens_week.cpp
// port 22872 npc_cw_area_trigger Events/childrens_week.cpp
// port 22905 npc_cw_area_trigger Events/childrens_week.cpp
struct PortChildrensWeekTrigger : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {self->displayId=11686;}
    void justEngagedWith(uint64_t) override {}
    void updateAI(uint32_t) override {}
    void moveInLineOfSight(uint64_t who) override {
        auto* p=playerUnit(who);if(!p||p->dead)return;
        const float dx=p->x-self->x,dy=p->y-self->y;if(dx*dx+dy*dy>=20.f*20.f)return;
        const bool alliance=localPlayerAlliance(*p);
        uint32_t quest=0,orphan=0;
        switch(entry) {
            case 22872:quest=alliance?10962u:10963u;orphan=alliance?kLocalOrphanDraenei:kLocalOrphanBloodElf;break; // the Caverns of Time
            case 22851:quest=10956;orphan=kLocalOrphanDraenei;break; // The Seat of the Naaru
            case 22905:quest=10968;orphan=kLocalOrphanDraenei;break; // Call on the Farseer
            case 22838:quest=10954;orphan=kLocalOrphanDraenei;break; // Jheel is at Aeris Landing!
            case 22831:quest=10950;orphan=kLocalOrphanDraenei;break; // Auchindoun and the Ring of Observance
            case 22829:quest=10945;orphan=kLocalOrphanBloodElf;break; // Hch'uu and the Mushroom People
            case 22839:quest=10953;orphan=kLocalOrphanBloodElf;break; // Visit the Throne of the Elements
            case 22866:quest=11975;orphan=kLocalOrphanBloodElf;break; // Now, When I Grow Up...
            default:return;
        }
        if(localOrphanOut(g.npcs,*p,orphan)&&localQuestIncomplete(*p,quest))
            g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|(quest&~(kLocalPendingQuestEvent|kLocalPendingQuestFail)),0,1});
    }
};

// port 34489 npc_winterfin_playmate Events/childrens_week.cpp (and 34490 npc_snowfall_glade_playmate, 34381
// npc_the_biggest_tree, 34386 npc_high_oracle_soo_roo, 34387 npc_elder_kekek, 28092 npc_the_etymidian)
// Children's Week's Northrend scenes: a character within 10 yd (2D) whose quest is incomplete and whose orphan
// is out starts the scene; at each step's timer the orphan walks 5 yd in front of the creature, faces it, speaks or
// the creature speaks, and at the last step the character's GroupEventHappens and the orphan follows it again. A
// missing orphan or character resets the scene. (The playmates' dance emote and snowballs are left out.)
// port 28092 npc_the_etymidian Events/childrens_week.cpp
// port 34381 npc_the_biggest_tree Events/childrens_week.cpp
// port 34386 npc_high_oracle_soo_roo Events/childrens_week.cpp
// port 34387 npc_elder_kekek Events/childrens_week.cpp
// port 34489 npc_winterfin_playmate Events/childrens_week.cpp
// port 34490 npc_snowfall_glade_playmate Events/childrens_week.cpp
struct PortOrphanScene : LocalCreatureAI {
    struct Step { uint32_t delayMs; int8_t orphanTalk, selfTalk; bool move, face, done; };
    uint32_t timer=0;uint8_t phase=0;uint64_t playerGuid=0,orphanGuid=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {timer=entry==34381?1000u:0u;phase=0;playerGuid=orphanGuid=0;}
    void justEngagedWith(uint64_t) override {}
    void scene(uint32_t& quest,uint32_t& orphan,const Step*& steps,size_t& count) const {
        static constexpr Step kWinterfin[]={{3000,1,-1,true,false,false},{3000,-1,1,false,true,false},{3000,2,-1,false,false,false},{5000,-1,2,false,false,false},{0,3,-1,false,false,true}};
        static constexpr Step kSnowfall[]={{5000,1,-1,true,false,false},{5000,-1,1,false,true,false},{5000,-1,2,false,false,false},{5000,2,-1,false,false,false},{0,3,-1,false,false,true}};
        static constexpr Step kTree[]={{2000,-1,-1,true,false,false},{5000,4,-1,false,true,false},{0,-1,-1,false,false,true}};
        static constexpr Step kSooRoo[]={{3000,5,-1,true,false,false},{6000,-1,1,false,true,false},{0,6,-1,false,false,true}};
        static constexpr Step kKekek[]={{3000,4,-1,true,false,false},{6000,-1,1,false,false,false},{0,5,-1,false,false,true}};
        static constexpr Step kEtymidian[]={{5000,7,-1,true,false,false},{5000,8,-1,false,true,false},{5000,9,-1,false,false,false},{5000,10,-1,false,false,false},{0,-1,-1,false,false,true}};
        switch(entry) {
            case 34489:quest=13950;orphan=33533;steps=kWinterfin;count=std::size(kWinterfin);break;
            case 34490:quest=13951;orphan=kLocalOrphanWolvar;steps=kSnowfall;count=std::size(kSnowfall);break;
            case 34381:quest=13929;orphan=33533;steps=kTree;count=std::size(kTree);break;
            case 34386:quest=13933;orphan=33533;steps=kSooRoo;count=std::size(kSooRoo);break;
            case 34387:quest=13934;orphan=kLocalOrphanWolvar;steps=kKekek;count=std::size(kKekek);break;
            case 28092:quest=13956;orphan=33533;steps=kEtymidian;count=std::size(kEtymidian);break;
            default:quest=orphan=0;steps=nullptr;count=0;break;
        }
    }
    LocalRealmNpc* orphanOf(const LocalRealmPlayer& p,uint32_t orphan) {
        for(auto& m:g.npcs)if(m.entry==orphan&&m.npcSummoner==p.guid&&!m.dead&&!m.npcUnsummoned&&!m.npcDespawned)return &m;
        return nullptr;
    }
    void moveInLineOfSight(uint64_t who) override {
        if(phase)return;
        auto* p=playerUnit(who);if(!p)return;
        const float dx=p->x-self->x,dy=p->y-self->y;if(dx*dx+dy*dy>=10.f*10.f)return;
        uint32_t quest,orphan;const Step* steps;size_t count;scene(quest,orphan,steps,count);
        if(!quest||!localQuestIncomplete(*p,quest))return;
        if(auto* o=orphanOf(*p,orphan)){playerGuid=p->guid;orphanGuid=o->guid;phase=1;}
    }
    void updateAI(uint32_t diff) override {
        if(!phase)return;
        if(timer>diff){timer-=diff;return;}
        uint32_t quest,orphan;const Step* steps;size_t count;scene(quest,orphan,steps,count);
        auto* p=playerUnit(playerGuid);auto* o=creatureUnit(orphanGuid);
        if(!p||!o||o->dead||o->npcUnsummoned||o->npcDespawned||phase>count){reset();return;}
        const Step& st=steps[phase-1];
        if(st.move)g.npcMovePoint(*o,0,self->x+std::cos(self->orientation)*5.f,self->y+std::sin(self->orientation)*5.f,self->z);
        if(st.face)o->orientation=std::atan2(self->y-o->y,self->x-o->x);
        if(st.orphanTalk>=0)talkBy(*o,uint8_t(st.orphanTalk));
        if(st.selfTalk>=0)talk(uint8_t(st.selfTalk),p->guid);
        if(st.done) {
            groupEventHappens(p->guid,quest);
            moveFollowBy(*o,p->guid,1.f,1.5707964f); // PET_FOLLOW_DIST, PET_FOLLOW_ANGLE
            reset();return;
        }
        timer=st.delayMs;++phase;
    }
};

// port 23537 npc_hallows_end_train_fire Events/hallows_end.cpp
// Fire Brigade Practice / Fire Training (11360, 11361, 11439, 11440, 11449, 11450): a character's Water Splash
// (42348, the Water Bucket's landing) on the burning training fire gives it the fire's KilledMonsterCredit; the fire,
// relit by its own timer, burns again. (Its Fire aura 42074 is the visual alone and is not modelled.)
struct PortHallowsEndTrainFire : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {}
    void justEngagedWith(uint64_t) override {}
    void updateAI(uint32_t) override {}
    void spellHit(uint64_t caster,uint32_t spell) override {
        if(spell!=42348)return;
        if(auto* p=playerUnit(caster))g.npcKillCredit(*p,entry);
    }
};

// port 25969 npc_jenny Northrend/zone_borean_tundra.cpp
// Load'er Up! (11881): Jenny, Fezzix's Pack Mule, the summon of Jenny's Whistle (46338), is passive and starts to
// follow her summoner after 1 s (FollowerAI::StartFollow). Damaged while she carries crates (Crates Carried 46340: ten
// charges, each hit taken spends one - the realm counts them), she drops one (Drop Crate 46342: a Salvage Crate, a
// GENERIC object the realm does not place); with none left, a hit sends her away. Within 15 yd of Fezzix Geartwist she
// gives her summoner the credit (Give Jenny Credit 46358: KILL_CREDIT2 25969 at her master), walks to him and goes 7 s later.
struct PortJenny : LocalCreatureAI {
    enum : uint32_t { kFezzix=25849, kCredit=25969, kCrates=10 };
    uint64_t summoner=0;uint32_t followMs=0,despawnMs=0;uint8_t crates=kCrates;bool done=false,leave=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(0);}
    void justEngagedWith(uint64_t) override {}
    void isSummonedBy(uint64_t by) override {summoner=by;followMs=1000;crates=kCrates;}
    void damageTaken(uint64_t,uint32_t&) override {
        if(crates){--crates;LOG_INFO("[LOCAL_CREATURE_AI] jenny drops a crate npc=",guid," left=",unsigned(crates));}
        else leave=true;
    }
    void updateAI(uint32_t diff) override {
        if(leave){leave=false;despawnOrUnsummon(*self);return;}
        if(followMs){if(followMs>diff)followMs-=diff;else{followMs=0;if(playerUnit(summoner))moveFollow(summoner,0.f,0.f);}}
        if(despawnMs){if(despawnMs>diff)despawnMs-=diff;else{despawnMs=0;despawnOrUnsummon(*self);}return;}
        if(done)return;
        if(auto* fezzix=findNearestCreature(kFezzix,15.f)) {
            done=true;
            if(auto* p=playerUnit(summoner))g.npcKillCredit(*p,kCredit);
            movePoint(0,fezzix->x,fezzix->y,fezzix->z);despawnMs=7000; // (SetWalk(true): the pace is not kept)
        }
    }
};

// port 29625 npc_hyldsmeet_protodrake Northrend/zone_storm_peaks.cpp
// The Drakkensryd (12886): the Hyldsmeet Proto-Drake is friendly, so it never evades and Vehicle::Reset never
// reinstalls its Hyldsmeet Drakerider (vehicle_template_accessory seat 1, a minion). PassengerBoarded of a creature marks the
// accessory installed; its leaving (the drakerider killed) starts a 5 minute timer, after which UpdateAI calls
// InstallAllAccessories(true) - every update while no creature rides it. A character's boarding is ignored. The rider is
// read from the realm's accessory seats (vehicleRiders); InstallAllAccessories is the realm's installer, run again for it.
// UNIT_FLAG2_PREVENT_SPELL_CLICK: the catalog boards it by the item's ride alone (patch_vehicle_catalog.py, flags 2).
struct PortHyldsmeetProtodrake : LocalCreatureAI {
    bool accessoryInstalled=false;uint32_t accessoryRespawnMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {}
    void justEngagedWith(uint64_t) override {}
    void updateAI(uint32_t diff) override {
        const bool seated=std::any_of(g.vehicleRiders.begin(),g.vehicleRiders.end(),[&](const auto& r){
            if(r.vehicle!=guid)return false;const auto* m=g.npc(r.rider);return m&&!m->dead;});
        if(seated){accessoryInstalled=true;return;}                              // PassengerBoarded(apply)
        if(accessoryInstalled){accessoryInstalled=false;accessoryRespawnMs=300000;} // PassengerBoarded(!apply): 5 * MINUTE
        if(accessoryRespawnMs<=diff){accessoryRespawnMs=0;g.vehicleAccessoriesInstalled.erase(guid);}
        else accessoryRespawnMs-=diff;
    }
};

// port 31583 npc_frostbrood_skytalon Northrend/zone_icecrown.cpp
// Volatility / Borrowed Technology (13239, 13261, 13291, 13292): the Frostbrood Skytalon the Armored Decoy
// summons (Summon Frost Wyrm 59303, 20 yd above the decoy's back) flies to 3 yd above its summoner and grabs it: Grab
// 59318 (spell_q13291_q13292_q13239_q13261_frostbrood_skytalon_grab_decoy) has the decoy cast Ride Vehicle 56687 on
// the Skytalon, triggered - the decoy takes seat 1 (the aura's amount 2). Hit by Ride Vehicle, the Skytalon pings its
// Explosion Bunny (59375) and 100 ms later flies to a point 40 yd away (its own angle, 0) and 40 yd up; hit by
// Explode Frost Wyrm (59335) it casts Immolation (54690). VehicleAI's own work (no combat) is the realm's for a
// passive summon; a character's spell click on it (59319) is not kept.
struct PortFrostbroodSkytalon : LocalCreatureAI {
    enum : uint32_t { kGrab=59318, kPingBunny=59375, kImmolation=54690, kExplosion=59335, kRide=56687, kPointGrabDecoy=1, kPointFlyAway=2 };
    uint64_t summoner=0;uint32_t flyAwayMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {}
    void justEngagedWith(uint64_t) override {}
    void isSummonedBy(uint64_t by) override {
        summoner=by;
        float x,y,z;if(!unitPosition(by,x,y,z))return;
        movePoint(kPointGrabDecoy,x,y,z+3.f);
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||id!=kPointGrabDecoy)return;
        auto* decoy=creatureUnit(summoner);
        if(!decoy||decoy->dead)return;
        // Grab's dummy at the decoy: the decoy's Ride Vehicle on the Skytalon (CONTROL_VEHICLE, seat amount - 1).
        LOG_INFO("[LOCAL_CREATURE_AI] skytalon grab npc=",guid," decoy=",decoy->guid," spell=",kGrab);
        g.smartFireEvents(*decoy,kLocalSmartEventSpellHit,guid,players(),kGrab,1);
        std::erase_if(g.vehicleRiders,[&](const auto& r){return r.rider==summoner||(r.vehicle==guid&&r.seat==1);});
        g.vehicleRiders.push_back({guid,summoner,1,false,0.f,0.f,0.f}); // Vehicle 279's seat 1 (VehicleSeat 2504): no attachment offset
        g.smartFireEvents(*self,kLocalSmartEventSpellHit,summoner,players(),kRide,1);
        spellHit(summoner,kRide);
    }
    void updateAI(uint32_t diff) override {
        if(!flyAwayMs)return;
        if(flyAwayMs>diff){flyAwayMs-=diff;return;}
        flyAwayMs=0;
        // WorldObject::GetNearPoint2D(x, y, 40, GetAngle(me)): its angle to its own spot is 0; the object size on top.
        const float reach=40.f+localCreatureCombatReach(g.content->npc(entry));
        movePoint(kPointFlyAway,self->x+reach,self->y,self->z+40.f);
    }
    void spellHit(uint64_t,uint32_t spell) override {
        if(spell==kExplosion)castSpell(guid,kImmolation);
        else if(spell==kRide){castSpell(0,kPingBunny);flyAwayMs=100;}
    }
};

// port 7233 npc_taskmaster_fizzule Kalimdor/zone_the_barrens.cpp
// Deep Cover (2458) / Mission: Possible But Not Probable (2478): every hit of a Flare (10113, the Flare Gun 8051)
// or Folly (10137, Fizzule's Whistle 8066) counts; at two the 2 min reset timer runs (IsFriend). A /salute
// (TEXT_EMOTE_SALUTE) at him after two hits, while his faction is not 35, is DoFriend: auras, threat and combat dropped,
// he stops, faction FACTION_FRIENDLY (35), EMOTE_ONESHOT_SALUTE. When the timer ends he evades and Reset restores his
// own faction.
struct PortTaskmasterFizzule : LocalCreatureAI {
    enum : uint32_t { kFlare=10113, kFolly=10137, kFactionFriendly=35, kTextEmoteSalute=78, kEmoteSalute=66 };
    bool isFriend=false;uint32_t resetTimer=120000;uint8_t flareCount=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {isFriend=false;resetTimer=120000;flareCount=0;setFaction(0);}
    void doFriend() {
        removeAllAuras();
        auto& n=me();
        g.npcCancelChannelOrCast(n);n.targetGuid=0;n.threat={};n.talkEngaged=false;n.smartCombatStopped=true; // ClearAllThreat, CombatStop
        for(auto* other:players())if(other&&other->attackTarget==n.guid)other->attackTarget=0;
        stopMoving();g.npcMoveIdle(n);
        setFaction(kFactionFriendly);
        g.npcHandleEmote(n,kEmoteSalute,players());
    }
    void spellHit(uint64_t,uint32_t spell) override {
        if(spell==kFlare||spell==kFolly){++flareCount;if(flareCount>=2)isFriend=true;}
    }
    void justEngagedWith(uint64_t) override {}
    void updateAI(uint32_t diff) override {
        if(isFriend) {
            if(resetTimer<=diff){enterEvadeModeOf(me());return;}
            resetTimer-=diff;
        }
        if(!updateVictim())return;
        doMeleeAttackIfReady();
    }
    void receiveEmote(uint64_t,uint32_t emote) override {
        if(emote!=kTextEmoteSalute||flareCount<2)return;
        if(me().npcFactionOverride==kFactionFriendly)return;
        doFriend();
    }
};

// port 6248 npc_twiggy_flathead Kalimdor/zone_the_barrens.cpp
// The Affray (1719): a living character on the quest within 10 yd starts the event; entering the grate
// (x -1684..-1674, y -4334..-4324) is AreaExploredOrEventHappens, Twiggy's line 0 and six Affray Challengers (friendly,
// NOT_SELECTABLE, NON_ATTACKABLE; TEMPSUMMON_TIMED_OR_DEAD_DESPAWN 10 min) at their places; every 20 s one turns hostile
// (FACTION_MONSTER) and attacks (line 1), a fallen one is line 2 (checked each second); after the six Big Will
// (8 min) walks in and, 10 s later, every 2 s is made hostile until he falls (line 3, the event ends). The character
// dead with the quest open fails it (line 2); gone or 200 yd away ends the event (the summons unsummoned).
struct PortTwiggyFlathead : LocalCreatureAI {
    enum : uint32_t { kBigWill=6238, kChallenger=6240, kQuest=1719, kFactionFriendly=35, kFactionMonster=14 };
    static constexpr float kLoc[6][4]{{-1683.f,-4326.f,2.79f,0.f},{-1682.f,-4329.f,2.79f,0.f},{-1683.f,-4330.f,2.79f,0.f},
                                      {-1680.f,-4334.f,2.79f,1.49f},{-1674.f,-4326.f,2.79f,3.49f},{-1677.f,-4334.f,2.79f,1.66f}};
    bool eventInProgress=false,eventGrate=false,eventBigWill=false,down[6]{};
    uint8_t wave=0;uint32_t waveTimer=600000,checker=0;uint64_t warrior=0,challengers[6]{},bigWill=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {eventInProgress=eventGrate=eventBigWill=false;waveTimer=600000;checker=0;wave=0;warrior=0;
        for(int i=0;i<6;++i){challengers[i]=0;down[i]=false;}bigWill=0;}
    void justEngagedWith(uint64_t) override {}
    void cleanUp() {
        for(const auto c:challengers)if(auto* m=creatureUnit(c);m&&!m->npcDespawned&&!m->npcUnsummoned)despawnOrUnsummon(*m);
        if(auto* m=creatureUnit(bigWill);m&&!m->npcDespawned&&!m->npcUnsummoned)despawnOrUnsummon(*m);
    }
    void evade(){cleanUp();reset();}
    void enterEvadeMode() override {evade();}
    void moveInLineOfSight(uint64_t who) override {
        auto* p=playerUnit(who);if(!p||p->dead||eventInProgress)return;
        if(withinDist(who,10.f)&&localQuestIncomplete(*p,kQuest)){warrior=who;eventInProgress=true;}
    }
    void hostile(LocalRealmNpc& m) {
        setUnitFlagOf(m,kLocalUnitFlagNotSelectable|kLocalUnitFlagNonAttackable,false);
        m.npcFactionOverride=kFactionMonster;attackStart(m,warrior);
    }
    void setUnitFlagOf(LocalRealmNpc& m,uint32_t flag,bool set){g.npcSetUnitFlags(m,flag,set);}
    void updateAI(uint32_t diff) override {
        if(!eventInProgress)return;
        auto* p=playerUnit(warrior);
        if(!p||p->mapId!=self->mapId||std::hypot(p->x-self->x,p->y-self->y)>=200.f){evade();return;}
        if(p->dead&&localQuestIncomplete(*p,kQuest)) {
            talk(2);g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|kLocalPendingQuestFail|kQuest,0,1});evade();return;
        }
        if(!eventGrate) {
            if(p->x>=-1684&&p->x<=-1674&&p->y>=-4334&&p->y<=-4324) {
                g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|kQuest,0,1}); // AreaExploredOrEventHappens
                talk(0,p->guid);
                for(int i=0;i<6;++i)if(auto* c=summon(kChallenger,kLoc[i][0],kLoc[i][1],kLoc[i][2],kLoc[i][3],kLocalSummonTimedOrDead,600000)) {
                    c->npcFactionOverride=kFactionFriendly;setUnitFlagOf(*c,kLocalUnitFlagNotSelectable|kLocalUnitFlagNonAttackable,true);
                    challengers[i]=c->guid;
                }
                waveTimer=5000;checker=1000;eventGrate=true;
            }
            return;
        }
        if(checker<=diff) {
            for(int i=0;i<6;++i)if(challengers[i]&&!down[i]){auto* c=creatureUnit(challengers[i]);if(!c||c->dead||c->npcDespawned||c->npcUnsummoned){talk(2);down[i]=true;}}
            checker=1000;
        } else checker-=diff;
        if(waveTimer>diff){waveTimer-=diff;return;}
        if(wave<6&&!eventBigWill) {
            talk(1);
            if(auto* c=creatureUnit(challengers[wave]);c&&!c->dead)hostile(*c);
            ++wave;waveTimer=20000;
        } else if(wave>=6&&!eventBigWill) {
            if(auto* w=summon(kBigWill,-1722.f,-4341.f,6.12f,6.26f,kLocalSummonTimedOrDead,480000)) {
                bigWill=w->guid;g.npcMovePoint(*w,2,-1682.f,-4329.f,2.79f);eventBigWill=true;waveTimer=10000;
            }
        } else {
            auto* w=creatureUnit(bigWill);
            if(!w||w->dead||w->npcDespawned||w->npcUnsummoned){talk(3);evade();return;}
            hostile(*w);waveTimer=2000;
        }
    }
};

// port 11152 npc_the_scourge_cauldron EasternKingdoms/zone_western_plaguelands.cpp
// the Scholomance cauldrons of the Western Plaguelands: a character coming in sight with the area's quest
// incomplete makes the cauldron summon its Cauldron Lord (TEMPSUMMON_TIMED_OR_DEAD_DESPAWN, 10 min) at the closest point
// (SummonCreature at 0,0,0: GetClosePoint) and die (Unit::DealDamage on itself), its respawn delay raised to 600 s.
// The cauldron's area (GetAreaId) is its spawn's: Felstone Field (199), Dalson's Tears (200), Gahrron's Withering
// (201), The Writhing Haunt (202) - read from the four spawn points (guids 45419-45422).
struct PortScourgeCauldron : LocalCreatureAI {
    struct Site { float x,y; uint32_t lord,quest1,quest2; };
    static constexpr Site kSites[4]{{1726.79f,-1179.f,11075,5216,5229},{1867.25f,-1563.51f,11077,5219,5231},
                                     {1680.6f,-2282.77f,11078,5225,5235},{1474.86f,-1867.65f,11076,5222,5233}};
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {}
    void justEngagedWith(uint64_t) override {}
    void updateAI(uint32_t) override {}
    void moveInLineOfSight(uint64_t who) override {
        auto* p=playerUnit(who);if(!p||self->dead||self->mapId!=0)return;
        const Site* site=nullptr;
        for(const auto& s:kSites)if((self->homeX-s.x)*(self->homeX-s.x)+(self->homeY-s.y)*(self->homeY-s.y)<30.f*30.f)site=&s;
        if(!site||!(localQuestIncomplete(*p,site->quest1)||localQuestIncomplete(*p,site->quest2)))return;
        const float reach=ownReach();
        summon(site->lord,self->x+std::cos(self->orientation)*reach,self->y+std::sin(self->orientation)*reach,self->z,self->orientation,
               kLocalSummonTimedOrDead,600000);
        g.npcKillSelf(*self,players());
        if(self->dead&&self->respawnTimer<600.f){self->respawnTimer=600.f;g.respawnAt[guid]=g.now+600.0;}
    }
};

// port 36209 npc_grizzlemaw_cw_trigger Events/childrens_week.cpp
// Home Of The Bear-Men (13930): a character within 10 yd (2D) on the quest with its Wolvar orphan out gets
// AreaExploredOrEventHappens (the orphan's line 10 is left out).
struct PortGrizzlemawCwTrigger : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {self->displayId=11686;}
    void justEngagedWith(uint64_t) override {}
    void updateAI(uint32_t) override {}
    void moveInLineOfSight(uint64_t who) override {
        auto* p=playerUnit(who);if(!p||p->dead)return;
        const float dx=p->x-self->x,dy=p->y-self->y;if(dx*dx+dy*dy>=10.f*10.f)return;
        if(localQuestIncomplete(*p,13930)&&localOrphanOut(g.npcs,*p,kLocalOrphanWolvar))
            g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|13930u,0,1});
    }
};

// port 38065 npc_love_in_air_supply_sentry Events/love_in_air.cpp
// Pilfering Perfume (24656 / 24541): a character within 10 yd in the Crown Parcel Service Uniform (71450) without
// the Contraband crate (71459) hears the sentry's line, its team's quest completes (Player::CompleteQuest: the
// quests have no objectives, AreaExploredOrEventHappens), and the sentry gives it the crate; then a second's lock.
// The trigger SmartAI rows of the crate's pick-up (5703, 5705) and delivery (5704, 5706) are ported with it
// (areaTriggerPort: the conditions' aura, the casts' QUEST_COMPLETE and their spell_linked_spell removals).
struct PortLoveInAirSupplySentry : LocalCreatureAI {
    enum : uint32_t { kQuestHorde=24541, kQuestAlliance=24656 };
    uint32_t lock=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {}
    void justEngagedWith(uint64_t) override {}
    void updateAI(uint32_t diff) override {lock=lock>UINT32_MAX-diff?UINT32_MAX:lock+diff;}
    void moveInLineOfSight(uint64_t who) override {
        if(lock<=1000||!withinDist(who,10.f))return;
        auto* p=playerUnit(who);if(!p||!localPlayerHasAura(*p,kLocalServiceUniform)||localPlayerHasAura(*p,kLocalChemicalContraband))return;
        lock=0;
        talk(0,p->guid);
        groupEventHappensSelf(*p,p->race&&(kLocalRaceMaskAlliance&(1u<<(p->race-1u)))?kQuestAlliance:kQuestHorde);
        g.outdoorCastAura(*p,kLocalChemicalContraband);
    }
    /// Player::CompleteQuest of the character alone.
    void groupEventHappensSelf(const LocalRealmPlayer& p,uint32_t quest) {
        if(std::any_of(p.quests.begin(),p.quests.end(),[&](const auto& q){return q.id==quest&&q.status==LocalQuestStatus::Active;}))
            g.pendingScriptCommits.push_back({p.guid,kLocalPendingQuestEvent|(quest&~(kLocalPendingQuestEvent|kLocalPendingQuestFail)),0,1});
    }
};

// port 38340 npc_love_in_air_snivel Events/love_in_air.cpp (and 38341, 38342)
// Hot On The Trail (24849 / 24851): a character within 7 yd whose quest of its team has not yet counted this
// bunny (CreatureOrGOCount[entry - 38340]) casts the bunny's spell (spellTable[team * 3 + entry - 38340]), whose
// KILL_CREDIT2 credits the bunny; then the bunny waits 25 s. P15 the spell's trigger (71712 / 71744 / 71751 / 71762 / 71763 /
// 71765) also summons the bunny's Snivel Rustrocket (38334-38339) at its spell_target_position, summoned by the character
// (PortSnivelReal below). NOT kept: the spell's 10 s root of the character and its channel visuals.
// port 38340 npc_love_in_air_snivel Events/love_in_air.cpp
// port 38341 npc_love_in_air_snivel Events/love_in_air.cpp
// port 38342 npc_love_in_air_snivel Events/love_in_air.cpp
struct PortLoveInAirSnivel : LocalCreatureAI {
    enum : uint32_t { kQuestAlliance=24849, kQuestHorde=24851, kCounter=38340, kSnivel=38334 };
    /// spell_target_position of the summon effects (EFFECT_2, TARGET_DEST_DB) in spellTable order: Alliance (map 0) 0-2,
    /// Horde (map 1) 0-2.
    static constexpr float kSnivelPos[6][4]={{-8920.f,626.f,99.53f,0.26f},{-8814.f,662.f,95.43f,4.7f},{-8748.f,653.f,105.1f,0.8f},
                                             {1621.f,-4372.f,12.13f,3.9f},{1689.f,-4451.f,19.1f,5.6f},{1765.f,-4344.f,-7.8f,3.4f}};
    uint32_t delay=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {delay=0;}
    void justEngagedWith(uint64_t) override {}
    void updateAI(uint32_t diff) override {delay-=std::min(delay,diff);}
    void moveInLineOfSight(uint64_t who) override {
        if(delay||entry<kCounter||entry>kCounter+2u||!withinDist(who,7.f))return;
        auto* p=playerUnit(who);if(!p)return;
        const uint32_t quest=p->race&&(kLocalRaceMaskAlliance&(1u<<(p->race-1u)))?kQuestAlliance:kQuestHorde;
        const auto* def=g.content->quest(quest);if(!def)return;
        for(const auto& q:p->quests)if(q.id==quest&&q.status==LocalQuestStatus::Active)
            for(size_t i=0;i<def->objectives.size();++i)
                if(def->objectives[i].type==LocalQuestObjective::Type::Kill&&def->objectives[i].entry==entry&&i<q.progress.size()&&!q.progress[i]) {
                    delay=25000;g.npcKillCredit(*p,entry);
                    // P15 the spell's summon: index = team * 3 + bunny (spellTable order)
                    const uint32_t index=(quest==kQuestHorde?3u:0u)+(entry-kCounter);const auto& at=kSnivelPos[index];
                    if(p->mapId==(quest==kQuestHorde?1u:0u))summonByPlayer(p->guid,kSnivel+index,at[0],at[1],at[2],at[3],kLocalSummonManual,0);
                    return;
                }
    }
};

// port 38334 npc_love_in_air_snivel_real Events/love_in_air.cpp (and 38335-38339)
// P15 Snivel Rustrocket's image (summoned by Hot On The Trail's bunny spells, PortLoveInAirSnivel): from its first update
// and every 7 s one more of its lines (SAY_SNIVEL_REAL_0-3) - the first bunny's image (38334 / 38337) two, the second's
// three, the third's four; with its last line it casts the Snivel Gun (71715: 6 s stun) at its summoner and leaves 1 s later.
// port 38334 npc_love_in_air_snivel_real Events/love_in_air.cpp
// port 38335 npc_love_in_air_snivel_real Events/love_in_air.cpp
// port 38336 npc_love_in_air_snivel_real Events/love_in_air.cpp
// port 38337 npc_love_in_air_snivel_real Events/love_in_air.cpp
// port 38338 npc_love_in_air_snivel_real Events/love_in_air.cpp
// port 38339 npc_love_in_air_snivel_real Events/love_in_air.cpp
struct PortSnivelReal : LocalCreatureAI {
    enum : uint32_t { kSnivelAlly=38334, kSnivelHorde=38337, kSnivelGun=71715 };
    uint32_t actionTimer=7000,actionCounter=0,leaveMs=0;uint64_t summoner=0;
    using LocalCreatureAI::LocalCreatureAI;
    void isSummonedBy(uint64_t s) override {summoner=s;}
    void moveInLineOfSight(uint64_t) override {}
    void justEngagedWith(uint64_t) override {}
    /// Talk(time): the line, and whether it was the last one.
    bool line(uint32_t time) {
        const uint32_t lines=2u+(entry>=kSnivelHorde?entry-kSnivelHorde:entry-kSnivelAlly);
        if(time>=1&&time<=lines)talk(uint8_t(time-1));
        return time>=lines;
    }
    void updateAI(uint32_t diff) override {
        if(leaveMs){if(leaveMs>diff)leaveMs-=diff;else{leaveMs=0;despawnOrUnsummon(*self);}return;}
        actionTimer+=diff;
        if(actionTimer<7000)return;
        actionTimer=0;
        if(line(++actionCounter)) {
            if(summoner)doCast(summoner,kSnivelGun,true);
            leaveMs=1000;
        }
    }
};

// port 18840 npc_creditmarker_visit_with_ancestors Outland/zone_nagrand.cpp (and 18841-18843)
// Visit With the Ancestors: a character on the quest who comes in sight of a marker not yet counted gets
// its credit (KilledMonsterCredit).
// port 18840 npc_creditmarker_visit_with_ancestors Outland/zone_nagrand.cpp
// port 18841 npc_creditmarker_visit_with_ancestors Outland/zone_nagrand.cpp
// port 18842 npc_creditmarker_visit_with_ancestors Outland/zone_nagrand.cpp
// port 18843 npc_creditmarker_visit_with_ancestors Outland/zone_nagrand.cpp
struct PortVisitWithAncestorsMarker : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void moveInLineOfSight(uint64_t who) override {
        auto* p=playerUnit(who);if(!p||entry<18840||entry>18843)return;
        const auto* def=g.content->quest(10085);if(!def)return;
        for(const auto& q:p->quests)if(q.id==10085&&q.status==LocalQuestStatus::Active) {
            for(size_t i=0;i<def->objectives.size();++i)
                if(def->objectives[i].type==LocalQuestObjective::Type::Kill&&def->objectives[i].entry==entry&&i<q.progress.size()&&!q.progress[i])g.npcKillCredit(*p,entry);
        }
    }
    void justEngagedWith(uint64_t) override {}
};

// port 18760 npc_isla_starmane Outland/zone_terokkar_forest.cpp
// Escape from Firewing Point!: Isla opens her cage, walks out with the character, credits the quest of the
// character's team at 29, waves and takes cat form; in combat Wrath, Moonfire and Entangling Roots; her death
// fails the quest of the character's team. (Her JustRespawned immunity is not modelled: the realm runs no
// respawn hook.)
struct PortIslaStarmane : LocalEscortAI {
    enum : uint32_t { kQuestH=10052, kQuestA=10051, kGoCage=182794, kCat=32447, kWrath=9739, kMoonfire=15798, kRoots=33844,
                      evWrath=1, evMoonfire=2, evRoots=3, kFactionEscorteeNNeutralActive=250 };
    using LocalEscortAI::LocalEscortAI;
    static bool alliance(const LocalRealmPlayer& p){return p.race&&(kLocalRaceMaskAlliance&(1u<<(p.race-1u)));}
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest!=kQuestH&&quest!=kQuestA)return;
        setWalk(true);start(true,player,0);setFaction(kFactionEscorteeNNeutralActive);
    }
    void waypointReached(uint32_t waypointId) override {
        auto* p=playerForEscort();if(!p)return;
        switch(waypointId) {
            case 0:if(const auto* cage=findNearestGameObject(kGoCage,10.f))g.useInstanceDoorOrButton(self->instanceId,*cage,0,guid);break;
            case 2:talk(0,p->guid);break;
            case 5:talk(1,p->guid);break;
            case 6:talk(2,p->guid);break;
            case 29:talk(3,p->guid);groupEventHappens(p->guid,alliance(*p)?kQuestA:kQuestH);setFacing(angleTo(p->guid));break;
            case 30:g.npcHandleEmote(*self,3,players());break; // EMOTE_ONESHOT_WAVE
            case 31:castSpell(guid,kCat);setWalk(false);break;
            default:break;
        }
    }
    void justDied(uint64_t) override {
        if(auto* p=playerForEscort())g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|kLocalPendingQuestFail|(alliance(*p)?kQuestA:kQuestH),0,1});
    }
    void justEngagedWith(uint64_t) override {events.reset();events.schedule(evWrath,0);events.schedule(evMoonfire,4000);events.schedule(evRoots,10000);}
    void updateEscortAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evWrath:doCastVictim(kWrath);events.schedule(evWrath,3000);break;
            case evMoonfire:doCastVictim(kMoonfire);events.schedule(evMoonfire,12000);break;
            case evRoots:doCastVictim(kRoots);events.schedule(evRoots,20000);break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// port 16993 npc_wounded_blood_elf Outland/zone_hellfire_peninsula.cpp
// The Road to Falcon Watch (9375): the pilgrim stands passive by his Arakkoa cage; the quest taken from him
// makes him aggressive, an escortee (775) walking his script_waypoint path with the character (no quest given to
// the escort): the cage opens at point 0, two Haal'eshi Talonguard at 9 and two Windwalkers at 14 attack him (summoned
// beside him, 5 s out of combat), his rest line at 13, the quest's GroupEventHappens at 27.
struct PortWoundedBloodElf : LocalEscortAI {
    enum : uint32_t { kQuest=9375, kWindwalker=16966, kTalonguard=16967, kGoCage=181664, kFactionEscorteeHPassive=775 };
    using LocalEscortAI::LocalEscortAI;
    void reset() override {setReactState(0);if(const auto* cage=findNearestGameObject(kGoCage,10.f))setGoState(cage,1);}
    void justEngagedWith(uint64_t) override {if(hasEscortState(kStateEscorting))talk(5);}
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest!=kQuest)return;
        setReactState(2);setFaction(kFactionEscorteeHPassive);setWalk(true);start(true,player,0);
    }
    void ambush(uint32_t entry) {
        const uint64_t me=guid;const float x=self->x,y=self->y,z=self->z;
        uint64_t spawned[2]={};
        for(int i=0;i<2;++i){const float d=i?-17.f:-15.f;if(auto* s=summon(entry,x+d,y+d,z,0.f,kLocalSummonTimedOutOfCombat,5000))spawned[i]=s->guid;}
        for(const auto sg:spawned)if(auto* s=creatureUnit(sg))attackStart(*s,me);
    }
    void waypointReached(uint32_t waypointId) override {
        auto* p=playerForEscort();if(!p)return;
        const uint64_t pg=p->guid;
        switch(waypointId) {
            case 0:talk(0,pg);if(const auto* cage=findNearestGameObject(kGoCage,10.f))setGoState(cage,0);break;
            case 9:talk(1,pg);ambush(kTalonguard);break;
            case 13:talk(2,pg);break;
            case 14:talk(3,pg);ambush(kWindwalker);break;
            case 27:talk(4,pg);groupEventHappens(pg,kQuest);break;
            default:break;
        }
    }
};

// port 1754 npc_lord_gregor_lescovar EasternKingdoms/zone_stormwind_city.cpp
// The Attack! (434): the spybot's report sets Lord Gregor Lescovar walking his path with its character (200 yd):
// at point 14 he waits, a Royal Guard's line, the guards beside him go (DisappearAndDie), he walks on; at 16 he waits
// and Marzon the Silent Blade comes to him (a summon, corpse 1 s), his line; Marzon's arrival: Marzon's line, his
// line and the quest's GroupEventHappens, Tyrion's line and both turn hostile (FACTION_MONSTER). Engaged, he sends
// Marzon at the attacker; his evade takes both away.
struct PortLordGregorLescovar : LocalEscortAI {
    enum : uint32_t { kQuest=434, kRoyalGuard=1756, kMarzon=1755, kTyrion=7766, kFactionMonster=14 };
    uint32_t timer=0,phase=0;uint64_t marzon=0;
    using LocalEscortAI::LocalEscortAI;
    void reset() override {timer=0;phase=0;marzon=0;}
    LocalRealmNpc* marzonUnit(){auto* m=creatureUnit(marzon);return m&&!m->dead&&!m->npcUnsummoned?m:nullptr;}
    void enterEvadeMode() override {
        auto* m=marzonUnit();if(m)despawnOrUnsummon(*m);
        despawnOrUnsummon(me());
    }
    void justEngagedWith(uint64_t who) override {
        if(auto* m=marzonUnit();m&&!m->targetGuid)attackStart(*m,who);
    }
    void doAction(int32_t action) override {if(action==5){timer=2000;phase=5;}} // Marzon's MovementInform
    void waypointReached(uint32_t waypointId) override {
        switch(waypointId) {
            case 14:setEscortPaused(true);talk(0);timer=3000;phase=1;break;
            case 16:
                setEscortPaused(true);
                if(auto* m=summon(kMarzon,-8411.360352f,480.069733f,123.760895f,4.941504f,kLocalSummonCorpseTimed,1000)) {
                    marzon=m->guid;g.npcMovePoint(*m,0,-8408.000977f,468.611450f,123.759903f);
                }
                timer=2000;phase=4;break;
            default:break;
        }
    }
    void updateAI(uint32_t diff) override {
        if(phase) {
            if(timer<=diff) {
                switch(phase) {
                    case 1:if(auto* guard=findNearestCreature(kRoyalGuard,8.f))talkBy(*guard,0);timer=3000;phase=2;break;
                    case 2:for(auto* guard:creaturesWithEntryInRange(kRoyalGuard,8.f))if(!guard->dead)despawnOrUnsummon(*guard);timer=2000;phase=3;break;
                    case 3:setEscortPaused(false);timer=0;phase=0;break;
                    case 4:talk(1);timer=0;phase=0;break;
                    case 5:if(auto* m=marzonUnit())talkBy(*m,0);timer=3000;phase=6;break;
                    case 6:talk(2);if(auto* p=playerForEscort())groupEventHappens(p->guid,kQuest);timer=2000;phase=7;break;
                    case 7:
                        if(auto* tyrion=findNearestCreature(kTyrion,20.f))talkBy(*tyrion,1);
                        if(auto* m=marzonUnit())m->npcFactionOverride=kFactionMonster;
                        setFaction(kFactionMonster);timer=0;phase=0;break;
                    default:break;
                }
            } else timer-=diff;
        }
        LocalEscortAI::updateAI(diff);
    }
};

// port 1755 npc_marzon_silent_blade EasternKingdoms/zone_stormwind_city.cpp
// Marzon the Silent Blade: walks; engaged, his line and his summoner (Lescovar, out of combat) at the attacker;
// his evade takes both away; his point arrival is Lescovar's next step.
struct PortMarzonSilentBlade : LocalCreatureAI {
    enum : uint32_t { kLescovar=1754 };
    using LocalCreatureAI::LocalCreatureAI;
    void initializeAI() override {self->npcWalking=true;reset();}
    void reset() override {setFaction(0);} // RestoreFaction
    LocalRealmNpc* summoner(){auto* m=self->npcSummonType?creatureUnit(self->npcSummoner):nullptr;return m&&!m->dead?m:nullptr;}
    void justEngagedWith(uint64_t who) override {
        talk(1);
        if(auto* s=summoner();s&&!s->targetGuid)attackStart(*s,who);
    }
    void enterEvadeMode() override {
        auto* s=summoner();if(s)despawnOrUnsummon(*s);
        despawnOrUnsummon(me());
    }
    void movementInform(uint32_t type,uint32_t) override {
        if(type!=8)return; // POINT_MOTION_TYPE
        if(auto* s=summoner();s&&s->entry==kLescovar)doActionOf(*s,5);
    }
};

// port 8856 npc_tyrion_spybot EasternKingdoms/zone_stormwind_city.cpp
// Tyrion's Spybot: Tyrion's quest sets it walking with the character (200 yd); at point 1 its line, Tyrion's
// and it becomes Priestess Tyriona (UpdateEntry 7779); at 5 a Royal Guard's line and its answer; at 17 its line,
// Lescovar's, its last, then Lescovar starts walking with the character and it goes (DisappearAndDie).
struct PortTyrionSpybot : LocalEscortAI {
    enum : uint32_t { kTyrion=7766, kRoyalGuard=1756, kLescovar=1754, kPriestessTyriona=7779 };
    uint32_t timer=0,phase=0;
    using LocalEscortAI::LocalEscortAI;
    void reset() override {timer=0;phase=0;}
    void waypointReached(uint32_t waypointId) override {
        switch(waypointId) {
            case 1:setEscortPaused(true);timer=2000;phase=1;break;
            case 5:setEscortPaused(true);talk(1);timer=2000;phase=5;break;
            case 17:setEscortPaused(true);talk(3);timer=3000;phase=8;break;
            default:break;
        }
    }
    void updateAI(uint32_t diff) override {
        if(phase) {
            if(timer<=diff) {
                switch(phase) {
                    case 1:talk(0);timer=3000;phase=2;break;
                    case 2:
                        if(auto* tyrion=findNearestCreature(kTyrion,10.f,false))if(auto* p=playerForEscort())
                            if(g.content->creatureText(tyrion->entry,0))g.smartSpeak(tyrion->guid,0,p->guid,players());
                        timer=3000;phase=3;break;
                    case 3:updateEntry(kPriestessTyriona);timer=2000;phase=4;break;
                    case 4:setEscortPaused(false);phase=0;timer=0;break;
                    case 5:if(auto* guard=findNearestCreature(kRoyalGuard,10.f))talkBy(*guard,1);timer=3000;phase=6;break;
                    case 6:talk(2);timer=3000;phase=7;break;
                    case 7:setEscortPaused(false);timer=0;phase=0;break;
                    case 8:if(auto* l=findNearestCreature(kLescovar,10.f,false))talkBy(*l,3);timer=3000;phase=9;break;
                    case 9:talk(4);timer=3000;phase=10;break;
                    case 10:
                        if(auto* l=findNearestCreature(kLescovar,10.f,false))if(auto* p=playerForEscort()) {
                            const uint64_t pg=p->guid;
                            auto* ai=g.ensureCreatureAI(*l,players());
                            if(ai&&ai->entry==kLescovar){auto* lescovar=static_cast<PortLordGregorLescovar*>(ai);lescovar->setWalk(true);lescovar->start(false,pg,0);lescovar->maxPlayerDistance=200.f;}
                        }
                        despawnOrUnsummon(me());timer=0;phase=0;break;
                    default:break;
                }
            } else timer-=diff;
        }
        LocalEscortAI::updateAI(diff);
    }
};

// port 7766 npc_tyrion EasternKingdoms/zone_stormwind_city.cpp
// Tyrion: The Attack! taken from him sets his spybot (5 yd) walking with the character (200 yd).
struct PortTyrion : LocalCreatureAI {
    enum : uint32_t { kQuest=434, kSpybot=8856 };
    using LocalCreatureAI::LocalCreatureAI;
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest!=kQuest)return;
        auto* bot=findNearestCreature(kSpybot,5.f);if(!bot)return;
        auto* ai=g.ensureCreatureAI(*bot,players());
        if(ai&&ai->entry==kSpybot){auto* spybot=static_cast<PortTyrionSpybot*>(ai);spybot->setWalk(true);spybot->start(false,player,0);spybot->maxPlayerDistance=200.f;}
    }
};

// port 28787 npc_engineer_helice Northrend/zone_sholazar_basin.cpp
// Engineering a Disaster (12688): the quest taken from Engineer Helice makes her an escortee (113) walking her
// script_waypoint path with the character (no quest given to the escort): her lines at the points, at 1 and 8 the
// Consuming Flames (a spell focus, manual despawn) at the explosive carts and her laugh, the quest's GroupEventHappens
// at 13; her death while escorting fails the quest. Her jump at the start (MoveJumpTo) and the grenades' Throw Grenade
// at the carts (TARGET_UNIT_DEST_AREA_ENEMY around a point) are not kept.
struct PortEngineerHelice : LocalEscortAI {
    enum : uint32_t { kQuest=12688, kConsumingFlames=184743, kFactionEscorteeNNeutralPassive=113, kEmoteLaugh=11 };
    using LocalEscortAI::LocalEscortAI;
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest!=kQuest)return;
        setFaction(kFactionEscorteeNNeutralPassive);setWalk(true);start(false,player,0);talk(0);
    }
    void justDied(uint64_t) override {
        if(!hasEscortState(kStateEscorting))return;
        if(auto* p=playerForEscort())g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|kLocalPendingQuestFail|kQuest,0,1});
    }
    void waypointReached(uint32_t waypointId) override {
        auto* p=playerForEscort();
        switch(waypointId) {
            case 0:talk(1);break;
            case 1:talk(2);summonGameObject(kConsumingFlames,5918.33f,5372.91f,-98.770f,0.f,0);g.npcHandleEmote(*self,kEmoteLaugh,players());break;
            case 2:talk(3);break;
            case 7:talk(4);break;
            case 8:summonGameObject(kConsumingFlames,5887.37f,5379.39f,-91.289f,0.f,0);g.npcHandleEmote(*self,kEmoteLaugh,players());break;
            case 9:talk(5);break;
            case 13:if(p){groupEventHappens(p->guid,kQuest);talk(6);}break;
            default:break;
        }
    }
};

// port 16295 npc_ranger_lilatha EasternKingdoms/zone_ghostlands.cpp
// Escape from the Catacombs: Lilatha stands up and opens her cage, walks out with the character (no quest
// given to the escort), a Mummified Headhunter (at her) and a Shadowpine Oracle (at the character) at point 18,
// the quest at 30, her closing lines and Captain Helios' answer at the end.
struct PortRangerLilatha : LocalEscortAI {
    enum : uint32_t { kQuest=9212, kGoCage=181152, kCaptainHelios=16220, kHeadhunter=16342, kOracle=16343, kFactionEscorteeNNeutralPassive=113 };
    using LocalEscortAI::LocalEscortAI;
    void setCage(uint32_t state){if(const auto* cage=findNearestGameObject(kGoCage,20.f))setGoState(cage,state);}
    void reset() override {setCage(1);} // GO_STATE_READY
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest!=kQuest)return;
        setFaction(kFactionEscorteeNNeutralPassive);setWalk(true);start(true,player,0);
    }
    void waypointReached(uint32_t waypointId) override {
        auto* p=playerForEscort();if(!p)return;
        switch(waypointId) {
            case 0:setStandState(0);setCage(0);talk(0,p->guid);break; // GO_STATE_ACTIVE
            case 5:talk(1,p->guid);break;
            case 11:talk(2,p->guid);setFacing(4.762841f);break;
            case 18: {
                talk(3,p->guid);
                auto* s1=summon(kHeadhunter,7627.083984f,-7532.538086f,152.128616f,1.082733f,kLocalSummonDead,0);
                const uint64_t s1Guid=s1?s1->guid:0;
                auto* s2=summon(kOracle,7620.432129f,-7532.550293f,152.454865f,0.827478f,kLocalSummonDead,0);
                s1=creatureUnit(s1Guid);
                if(s1&&s2){attackStart(*s1,guid);attackStart(*s2,p->guid);}
                if(s1)g.npcAttackCreature(*self,*s1,players());
                break;
            }
            case 19:setWalk(false);break;
            case 25:setWalk(true);break;
            case 30:groupEventHappens(p->guid,kQuest);break;
            case 32:setFacing(2.978281f);talk(4,p->guid);break;
            case 33:setFacing(5.858011f);talk(5,p->guid);if(auto* helios=findNearestCreature(kCaptainHelios,50.f))talkBy(*helios,0);break;
            default:break;
        }
    }
};

// port 20415 npc_bessy Outland/zone_netherstorm.cpp
// When Nature Goes Too Far / Bessy (Almabtrieb 10337): Bessy walks home with the character (no quest given
// to the escort), two ambushes (points 3 and 7), the quest at 12 and Thadell's lines; her death fails the quest.
struct PortBessy : LocalEscortAI {
    enum : uint32_t { kQuest=10337, kThadell=20464, kSpawnFirst=20512, kSpawnSecond=19881, kFactionEscorteeNNeutralPassive=113 };
    using LocalEscortAI::LocalEscortAI;
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest!=kQuest)return;
        setFaction(kFactionEscorteeNNeutralPassive);setUnitFlag(0x2u,false); // UNIT_FLAG_NON_ATTACKABLE
        talk(0);setWalk(true);start(true,player,0);
    }
    void justDied(uint64_t) override {if(auto* p=playerForEscort())g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|kLocalPendingQuestFail|kQuest,0,1});}
    void waypointReached(uint32_t waypointId) override {
        auto* p=playerForEscort();if(!p)return;
        switch(waypointId) {
            case 3:
                talk(1);
                summon(kSpawnFirst,2449.67f,2183.11f,96.85f,6.20f,kLocalSummonTimedOutOfCombat,25000);
                summon(kSpawnFirst,2449.53f,2184.43f,96.36f,6.27f,kLocalSummonTimedOutOfCombat,25000);
                summon(kSpawnFirst,2449.85f,2186.34f,97.57f,6.08f,kLocalSummonTimedOutOfCombat,25000);
                break;
            case 7:
                talk(1);
                summon(kSpawnSecond,2309.64f,2186.24f,92.25f,6.06f,kLocalSummonTimedOutOfCombat,25000);
                summon(kSpawnSecond,2309.25f,2183.46f,91.75f,6.22f,kLocalSummonTimedOutOfCombat,25000);
                break;
            case 12:groupEventHappens(p->guid,kQuest);if(auto* t=findNearestCreature(kThadell,30.f))talkBy(*t,2);break;
            case 13:if(auto* t=findNearestCreature(kThadell,30.f))talkBy(*t,3);break;
            default:break;
        }
    }
    void justSummoned(LocalRealmNpc& summoned) override {attackStart(summoned,guid);}
    void reset() override {setFaction(0);setReactState(0);} // RestoreFaction, REACT_PASSIVE
};

// port 19589 npc_maxx_a_million_escort Outland/zone_netherstorm.cpp
// Mark V is Alive!: Maxx A Million walks with the character (no quest given to the escort), at three
// points takes the Draenei machine beside it (3 s, the machine goes), the quest at 36; its death fails it.
struct PortMaxxAMillion : LocalEscortAI {
    enum : uint32_t { kQuest=10191, kGoDraeneiMachine=183771, kFactionEscorteeNNeutralPassive=113 };
    bool take=false;uint32_t takeTimer=3000;
    using LocalEscortAI::LocalEscortAI;
    void reset() override {take=false;takeTimer=3000;}
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest!=kQuest)return;
        setFaction(kFactionEscorteeNNeutralPassive);setWalk(true);start(false,player,0);
    }
    void waypointReached(uint32_t waypointId) override {
        auto* p=playerForEscort();if(!p)return;
        if(waypointId==7||waypointId==17||waypointId==29) {
            if(findNearestGameObject(kGoDraeneiMachine,5.f)){g.npcHandleEmote(*self,188,players());setEscortPaused(true);take=true;} // EMOTE_STATE_LOOT, INTERACTION_DISTANCE
        } else if(waypointId==36)groupEventHappens(p->guid,kQuest);
    }
    void justDied(uint64_t) override {if(auto* p=playerForEscort())g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|kLocalPendingQuestFail|kQuest,0,1});}
    void updateAI(uint32_t diff) override {
        LocalEscortAI::updateAI(diff);
        if(take) {
            if(takeTimer<diff) {
                g.npcHandleEmote(*self,0,players()); // EMOTE_STATE_NONE
                if(const auto* go=findNearestGameObject(kGoDraeneiMachine,5.f)){setEscortPaused(false);take=false;takeTimer=3000;
                    if(!self->instanceId&&g.worldScriptObject(*go))g.despawnWorldObject(*go,0,0);} // GameObject::Delete
            } else takeTimer-=diff;
        }
        doMeleeAttackIfReady();
    }
    void updateEscortAI(uint32_t) override {}
};

// port 5955 npc_tooga Kalimdor/zone_tanaris.cpp
// Tooga's Quest: Tooga follows the character (FollowerAI) worrying now and then; within interaction
// distance of Torta (the creature MoveInLineOfSight: checked each update) the quest's GroupEventHappens, their
// exchange every 5 s and Tooga walks into the water; his death fails the quest.
struct PortTooga : LocalFollowerAI {
    enum : uint32_t { kQuest=1560, kTorta=6015, kPointToWater=1, kFactionToogEscortee=113 };
    uint32_t checkSpeechTimer=2500,postEventTimer=1000,phasePostEvent=0;uint64_t tortaGuid=0;
    using LocalFollowerAI::LocalFollowerAI;
    void reset() override {checkSpeechTimer=2500;postEventTimer=1000;phasePostEvent=0;tortaGuid=0;}
    void questAccept(uint64_t player,uint32_t quest) override {if(quest==kQuest)startFollow(player,kFactionToogEscortee,quest);}
    void movementInform(uint32_t type,uint32_t id) override {
        LocalFollowerAI::movementInform(type,id);
        if(type==kLocalMotionPoint&&id==kPointToWater)setFollowComplete();
    }
    void updateFollowerAI(uint32_t diff) override {
        if(!self->targetGuid&&!hasFollowState(kFollowComplete|kFollowPostEvent))
            if(auto* torta=findNearestCreature(kTorta,5.f,true)) { // INTERACTION_DISTANCE
                auto* p=leaderForFollower();
                if(p&&std::any_of(p->quests.begin(),p->quests.end(),[](const LocalQuestProgress& q){return q.id==kQuest&&q.status==LocalQuestStatus::Active;}))
                    groupEventHappens(p->guid,kQuest);
                tortaGuid=torta->guid;setFollowComplete(true);
            }
        if(!updateVictim()) {
            if(hasFollowState(kFollowPostEvent)) {
                if(postEventTimer<=diff) {
                    postEventTimer=5000;
                    auto* torta=creatureUnit(tortaGuid);
                    if(!torta||torta->dead){setFollowComplete();return;}
                    switch(phasePostEvent) {
                        case 1:talk(1);break;
                        case 2:talkBy(*torta,0);break;
                        case 3:talk(2);break;
                        case 4:talkBy(*torta,1);break;
                        case 5:talk(3);break;
                        case 6:talkBy(*torta,2);movePoint(kPointToWater,-7032.664551f,-4906.199219f,-1.606446f);break;
                        default:break;
                    }
                    ++phasePostEvent;
                } else postEventTimer-=diff;
            } else if(hasFollowState(kFollowInProgress)) {
                if(checkSpeechTimer<=diff){checkSpeechTimer=5000;if(urand(0,9)>8)talk(0);}else checkSpeechTimer-=diff;
            }
            return;
        }
        doMeleeAttackIfReady();
    }
};

// port 9623 npc_ame Kalimdor/zone_ungoro_crater.cpp
// Chasing A-Me 01: A-Me walks with the character (no quest given to the escort), a Stomper and two
// Tar Lords at points 19, 38 and 49, the quest at 55; Demoralizing Shout every 70 s in combat; her death fails it.
struct PortAme : LocalEscortAI {
    enum : uint32_t { kQuest=4245, kTarlord=6519, kStomper=6513, kDemoralizingShout=13730, kFactionEscorteeNNeutralPassive=113 };
    uint32_t demoralizingShoutTimer=5000;
    using LocalEscortAI::LocalEscortAI;
    void reset() override {demoralizingShoutTimer=5000;}
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest!=kQuest)return;
        setWalk(true);start(false,player,0);talk(0,player);
        self->npcBytes1=0;self->npcBytes1Set=true; // SetUInt32Value(UNIT_FIELD_BYTES_1, 0)
        setFaction(kFactionEscorteeNNeutralPassive);
    }
    void waypointReached(uint32_t waypointId) override {
        auto* p=playerForEscort();if(!p)return;
        switch(waypointId) {
            case 19:if(summon(kStomper,-6391.69f,-1730.49f,-272.83f,4.96f,kLocalSummonTimedOutOfCombat,25000))talk(1);break;
            case 28:talk(2,p->guid);break;
            case 38:if(summon(kTarlord,-6370.75f,-1382.84f,-270.51f,6.06f,kLocalSummonTimedOutOfCombat,25000))talk(3);break;
            case 49:if(summon(kTarlord,-6324.44f,-1181.05f,-270.17f,4.34f,kLocalSummonTimedOutOfCombat,25000))talk(4);break;
            case 55:talk(5,p->guid);groupEventHappens(p->guid,kQuest);break;
            default:break;
        }
    }
    void justSummoned(LocalRealmNpc& summoned) override {attackStart(summoned,guid);}
    void justDied(uint64_t) override {if(auto* p=playerForEscort())g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|kLocalPendingQuestFail|kQuest,0,1});}
    void updateAI(uint32_t diff) override {
        LocalEscortAI::updateAI(diff);
        if(!updateVictim())return;
        if(demoralizingShoutTimer<=diff){doCastVictim(kDemoralizingShout);demoralizingShoutTimer=70000;}else demoralizingShoutTimer-=diff;
    }
};

// port 9999 npc_ringo Kalimdor/zone_ungoro_crater.cpp
// A Little Help From My Friends: Ringo follows the character, faints now and then (Spraggle's Canteen,
// Revive Ringo, wakes him); within interaction distance of Spraggle the quest's GroupEventHappens and their
// closing scene; his death fails the quest.
struct PortRingo : LocalFollowerAI {
    enum : uint32_t { kQuest=4491, kSpraggle=9997, kReviveRingo=15591, kFactionEscorteeNNeutralPassive=113 };
    uint32_t faintTimer=0,endEventProgress=0,endEventTimer=1000;uint64_t spraggleGuid=0;
    using LocalFollowerAI::LocalFollowerAI;
    void reset() override {faintTimer=urand(30000,60000);endEventProgress=0;endEventTimer=1000;spraggleGuid=0;}
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest!=kQuest)return;
        setStandState(0);startFollow(player,kFactionEscorteeNNeutralPassive,quest);
    }
    void spellHit(uint64_t,uint32_t spell) override {if(hasFollowState(kFollowInProgress|kFollowPaused)&&spell==kReviveRingo)clearFaint();}
    void setFaint(){if(!hasFollowState(kFollowPostEvent)){setFollowPaused(true);talk(1);}setStandState(3);} // UNIT_STAND_STATE_SLEEP
    void clearFaint(){setStandState(0);if(hasFollowState(kFollowPostEvent))return;talk(2);setFollowPaused(false);}
    void updateFollowerAI(uint32_t diff) override {
        if(!self->targetGuid&&!hasFollowState(kFollowComplete))
            if(auto* spraggle=findNearestCreature(kSpraggle,5.f,true)) { // MoveInLineOfSight within INTERACTION_DISTANCE
                auto* p=leaderForFollower();
                if(p&&std::any_of(p->quests.begin(),p->quests.end(),[](const LocalQuestProgress& q){return q.id==kQuest&&q.status==LocalQuestStatus::Active;}))
                    groupEventHappens(p->guid,kQuest);
                spraggleGuid=spraggle->guid;setFollowComplete(true);
            }
        if(!updateVictim()) {
            if(hasFollowState(kFollowPostEvent)) {
                if(endEventTimer<=diff) {
                    auto* spraggle=creatureUnit(spraggleGuid);
                    if(!spraggle||spraggle->dead){setFollowComplete();return;}
                    switch(endEventProgress) {
                        case 1:talk(3);endEventTimer=3000;break;
                        case 2:talkBy(*spraggle,0);endEventTimer=5000;break;
                        case 3:talk(4);endEventTimer=1000;break;
                        case 4:talk(5);setFaint();endEventTimer=9000;break;
                        case 5:talk(6);clearFaint();endEventTimer=1000;break;
                        case 6:talk(7);endEventTimer=3000;break;
                        case 7:talkBy(*spraggle,1);endEventTimer=10000;break;
                        case 8:talk(8);endEventTimer=5000;break;
                        case 9:setFollowComplete();break;
                        default:break;
                    }
                    ++endEventProgress;
                } else endEventTimer-=diff;
            } else if(hasFollowState(kFollowInProgress)&&!hasFollowState(kFollowPaused)) {
                if(faintTimer<=diff){setFaint();faintTimer=urand(60000,120000);}else faintTimer-=diff;
            }
            return;
        }
        doMeleeAttackIfReady();
    }
};

// port 11218 npc_kerlonian Kalimdor/zone_darkshore.cpp
// The Sleeper Has Awakened: Kerlonian (in bear form) follows the character, falls asleep now and then
// (Horn of Awakening, Awaken, wakes him); within 25 yd of Liladris the quest's GroupEventHappens and his thanks;
// his death fails the quest.
struct PortKerlonian : LocalFollowerAI {
    enum : uint32_t { kQuest=5321, kLiladris=11219, kSleepVisual=25148, kAwaken=17536, kBearForm=18309, kFactionEscorteeNNeutralPassive=113 };
    uint32_t fallAsleepTimer=0;
    using LocalFollowerAI::LocalFollowerAI;
    void reset() override {fallAsleepTimer=urand(10000,45000);castSpell(guid,kBearForm);}
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest!=kQuest)return;
        setStandState(0);talk(0,player);startFollow(player,kFactionEscorteeNNeutralPassive,quest);
    }
    void spellHit(uint64_t,uint32_t spell) override {if(hasFollowState(kFollowInProgress|kFollowPaused)&&spell==kAwaken)clearSleeping();}
    void setSleeping(){setFollowPaused(true);talk(1);talk(2);setStandState(3);castSpell(guid,kSleepVisual);}
    void clearSleeping(){removeAurasDueToSpell(kSleepVisual);setStandState(0);talk(5);setFollowPaused(false);}
    void updateFollowerAI(uint32_t diff) override {
        if(!self->targetGuid&&!hasFollowState(kFollowComplete))
            if(findNearestCreature(kLiladris,25.f,true)) { // MoveInLineOfSight within INTERACTION_DISTANCE * 5
                if(auto* p=leaderForFollower()) {
                    if(std::any_of(p->quests.begin(),p->quests.end(),[](const LocalQuestProgress& q){return q.id==kQuest&&q.status==LocalQuestStatus::Active;}))
                        groupEventHappens(p->guid,kQuest);
                    talk(4);
                }
                setFollowComplete();
            }
        if(!updateVictim()) {
            if(!hasFollowState(kFollowInProgress))return;
            if(!hasFollowState(kFollowPaused)){if(fallAsleepTimer<=diff){setSleeping();fallAsleepTimer=urand(25000,90000);}else fallAsleepTimer-=diff;}
            return;
        }
        doMeleeAttackIfReady();
    }
};

// port 2917 npc_prospector_remtravel Kalimdor/zone_darkshore.cpp
// Absent Minded Prospector: Remtravel walks the dig with the character (no quest given to the escort),
// Gravelflint ambushes beside him at points 6, 16 and 29 (they do not attack him), the quest at 42; his
// aggro line one time in two.
struct PortProspectorRemtravel : LocalEscortAI {
    enum : uint32_t { kQuest=731, kGravelScout=2158, kGravelBone=2159, kGravelGeo=2160, kFactionEscorteeANeutralPassive=10 };
    using LocalEscortAI::LocalEscortAI;
    void justEngagedWith(uint64_t who) override {if(urand(0,1))talk(1,who);}
    void spawnAt(uint32_t e,float ox,float oy){summon(e,self->x+ox,self->y+oy,self->z,0.f,kLocalSummonTimedOutOfCombat,30000);} // DoSpawnCreature
    void waypointReached(uint32_t waypointId) override {
        auto* p=playerForEscort();if(!p)return;
        switch(waypointId) {
            case 0:talk(0,p->guid);break;
            case 5:talk(2,p->guid);break;
            case 6:case 16:spawnAt(kGravelScout,-10.f,5.f);spawnAt(kGravelBone,-10.f,7.f);break;
            case 9:talk(3,p->guid);break;
            case 14:talk(4,p->guid);break;
            case 15:talk(5,p->guid);break;
            case 17:talk(6,p->guid);break;
            case 26:talk(7,p->guid);break;
            case 27:talk(8,p->guid);break;
            case 28:talk(9,p->guid);break;
            case 29:spawnAt(kGravelScout,-15.f,3.f);spawnAt(kGravelBone,-15.f,5.f);spawnAt(kGravelGeo,-15.f,7.f);break;
            case 31:talk(10,p->guid);break;
            case 41:talk(11,p->guid);break;
            case 42:talk(12,p->guid);groupEventHappens(p->guid,kQuest);break;
            default:break;
        }
    }
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest!=kQuest)return;
        setWalk(true);start(false,player,0);setFaction(kFactionEscorteeANeutralPassive);
    }
};

// port 25208 npc_lurgglbr Northrend/zone_borean_tundra.cpp
// Escape from the Winterfin Caverns: Lurgglbr's cage opens, he walks out with the character (no quest
// given to the escort) speaking twice and turning aggressive, at point 41 his closing lines, the quest's
// GroupEventHappens 7.5 s later and he goes.
struct PortLurgglbr : LocalEscortAI {
    enum : uint32_t { kQuest=11570, kGoCage=187369, kFactionEscorteeAPassive=774, kFactionEscorteeHPassive=775 };
    uint32_t introTimer=0,introPhase=0;
    using LocalEscortAI::LocalEscortAI;
    void reset() override {if(!hasEscortState(kStateEscorting)){introTimer=0;introPhase=0;}}
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest!=kQuest)return;
        if(const auto* cage=findNearestGameObject(kGoCage,5.f))g.useInstanceDoorOrButton(self->instanceId,*cage,0,guid);
        setWalk(true);start(true,player,0);
        if(auto* p=playerUnit(player))setFaction(p->race&&(kLocalRaceMaskAlliance&(1u<<(p->race-1u)))?kFactionEscorteeAPassive:kFactionEscorteeHPassive);
    }
    void waypointReached(uint32_t waypointId) override {
        if(waypointId==0){introPhase=1;introTimer=2000;}
        else if(waypointId==41){introPhase=4;introTimer=2000;}
    }
    void updateAI(uint32_t diff) override {
        if(introPhase) {
            if(introTimer<=diff) {
                switch(introPhase) {
                    case 1:if(auto* p=playerForEscort())talk(0,p->guid);introPhase=2;introTimer=7500;break;
                    case 2:talk(1);introPhase=3;introTimer=7500;break;
                    case 3:setReactState(2);introPhase=0;introTimer=0;break; // REACT_AGGRESSIVE
                    case 4:talk(2);introPhase=5;introTimer=8000;break;
                    case 5:if(auto* p=playerForEscort())talk(3,p->guid);introPhase=6;introTimer=2500;break;
                    case 6:if(auto* p=playerForEscort())groupEventHappens(p->guid,kQuest);introPhase=7;introTimer=2500;break;
                    case 7:despawnOrUnsummon(me());introPhase=0;introTimer=0;return;
                    default:break;
                }
            } else introTimer-=diff;
        }
        LocalEscortAI::updateAI(diff);
    }
};

// port 25504 npc_mootoo_the_younger Northrend/zone_borean_tundra.cpp
// Escaping the Mist: Mootoo walks out of the mist with the character (he stays when the character goes
// far), his lines and emotes at the points, at 20 back in the normal phase with the quest's GroupEventHappens;
// his death fails the quest.
struct PortMootooTheYounger : LocalEscortAI {
    enum : uint32_t { kQuest=11664, kFactionEscorteeAPassive=774, kFactionEscorteeHPassive=775, kEmoteExclamation=5, kEmoteLoot=50 };
    using LocalEscortAI::LocalEscortAI;
    void reset() override {despawnAtFar=false;}
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest!=kQuest)return;
        if(auto* p=playerUnit(player))setFaction(p->race&&(kLocalRaceMaskAlliance&(1u<<(p->race-1u)))?kFactionEscorteeAPassive:kFactionEscorteeHPassive);
        setStandState(0);talk(0,player);setWalk(true);start(true,player,0);
    }
    void justDied(uint64_t) override {if(auto* p=playerForEscort())g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|kLocalPendingQuestFail|kQuest,0,1});}
    void waypointReached(uint32_t waypointId) override {
        auto* p=playerForEscort();if(!p)return;
        switch(waypointId) {
            case 10:g.npcHandleEmote(*self,kEmoteExclamation,players());talk(1);break;
            case 12:talk(2);g.npcHandleEmote(*self,kEmoteLoot,players());break;
            case 16:talk(3);g.npcHandleEmote(*self,kEmoteExclamation,players());break;
            case 20:self->requiredPhaseMask=1;self->excludedPhaseMask=0;talk(4);g.npcHandleEmote(*self,kEmoteExclamation,players());
                groupEventHappens(p->guid,kQuest);setWalk(false);break;
            default:break;
        }
    }
};

// port 7780 npc_rinji EasternKingdoms/zone_hinterlands.cpp
// Rinji Trapped: Rinji (immune to all until the accept) leaves her cage with the character, two Witherbark
// ambushes (a ranger and two outrunners each) run to their points at 7 and 13, an outrunner's line at the first
// fight and one time in four her call for help, the quest at 17 and two closing lines 3 s apart; her death
// fails the quest.
struct PortRinji : LocalEscortAI {
    enum : uint32_t { kQuest=2742, kRanger=2694, kOutrunner=2691, kGoCage=142036 };
    static constexpr float kAmbushSpawn[2][3]={{191.296204f,-2839.329346f,107.388f},{70.972466f,-2848.674805f,109.459f}};
    static constexpr float kAmbushMoveTo[2][3]={{166.630386f,-2824.780273f,108.153f},{70.886589f,-2874.335449f,116.675f}};
    bool isByOutrunner=false;int spawnIdx=0;uint32_t postEventCount=0,postEventTimer=3000;
    using LocalEscortAI::LocalEscortAI;
    void initializeAI() override {setUnitFlag(0x300u,true);reset();} // SetImmuneToAll(true) in the constructor
    void reset() override {postEventCount=0;postEventTimer=3000;}
    void justEngagedWith(uint64_t who) override {
        if(!hasEscortState(kStateEscorting))return;
        if(auto* m=creatureUnit(who);m&&m->entry==kOutrunner&&!isByOutrunner){talkBy(*m,0);isByOutrunner=true;}
        if(urand(0,3))return;
        talk(1);
    }
    void doSpawnAmbush(bool first) {
        if(!first)spawnIdx=1;
        const auto& at=kAmbushSpawn[spawnIdx];
        summon(kRanger,at[0],at[1],at[2],0.f,kLocalSummonTimedOrCorpse,60000);
        for(int i=0;i<2;++i)summon(kOutrunner,at[0],at[1],at[2],0.f,kLocalSummonTimedOrCorpse,60000);
    }
    void justSummoned(LocalRealmNpc& summoned) override {
        summoned.npcWalking=false;
        const auto& to=kAmbushMoveTo[spawnIdx];g.npcMovePoint(summoned,0,to[0],to[1],to[2]);
    }
    void questAccept(uint64_t player,uint32_t quest) override {
        setUnitFlag(0x300u,false);
        if(quest!=kQuest)return;
        if(const auto* cage=findNearestGameObject(kGoCage,5.f))g.useInstanceDoorOrButton(self->instanceId,*cage,0,guid);
        setWalk(true);start(false,player,quest);
    }
    void waypointReached(uint32_t waypointId) override {
        auto* p=playerForEscort();if(!p)return;
        switch(waypointId) {
            case 1:talk(0,p->guid);break;
            case 7:doSpawnAmbush(true);break;
            case 13:doSpawnAmbush(false);break;
            case 17:talk(2,p->guid);groupEventHappens(p->guid,kQuest);setWalk(false);postEventCount=1;break;
            default:break;
        }
    }
    void updateEscortAI(uint32_t diff) override {
        if(!updateVictim()) {
            if(hasEscortState(kStateEscorting)&&postEventCount) {
                if(postEventTimer<=diff) {
                    postEventTimer=3000;
                    if(auto* p=playerForEscort()) {
                        if(postEventCount==1){talk(3,p->guid);++postEventCount;}
                        else if(postEventCount==2){talk(4,p->guid);postEventCount=0;}
                    } else {despawnOrUnsummon(me());return;}
                } else postEventTimer-=diff;
            }
            return;
        }
        doMeleeAttackIfReady();
    }
};

// port 1978 npc_deathstalker_erland EasternKingdoms/zone_silverpine_forest.cpp
// Escorting Erland: Erland walks to Rane and Quinn with the character (no quest given to the escort), the
// quest at point 13, then his exchanges with Rane and Quinn; his aggro line at every fight.
struct PortDeathstalkerErland : LocalEscortAI {
    enum : uint32_t { kQuest=435, kRane=1950, kQuinn=1951 };
    using LocalEscortAI::LocalEscortAI;
    void waypointReached(uint32_t waypointId) override {
        auto* p=playerForEscort();if(!p)return;
        switch(waypointId) {
            case 1:talk(1,p->guid);break;
            case 10:talk(3);break;
            case 13:talk(4,p->guid);groupEventHappens(p->guid,kQuest);break;
            case 15:if(auto* rane=findNearestCreature(kRane,20.f))talkBy(*rane,0);break;
            case 16:talk(5);break;
            case 17:talk(6);break;
            case 24:talk(7);break;
            case 25:if(auto* quinn=findNearestCreature(kQuinn,20.f))talkBy(*quinn,0);break;
            case 26:talk(8);break;
            default:break;
        }
    }
    void justEngagedWith(uint64_t who) override {talk(2,who);}
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest!=kQuest)return;
        talk(0,player);setWalk(true);start(true,player,0);
    }
};

// port 6182 npc_daphne_stilwell EasternKingdoms/zone_westfall.cpp
// The Defias Brotherhood (Tome of Valor): Daphne runs to her house with the character, three waves of Defias
// raiders come at her (they take her home as theirs and attack her), her line as each wave falls; at point 17 the quest
// for the party, the quest giver flag back and her despawn. Her AttackStart attacks without the chase (no combat
// movement); the rifle and sheath states are display only. The script's Update(diff) overrides nothing (the
// escort base's UpdateAI runs), so its shoot swing is never reached.
struct PortDaphneStilwell : LocalEscortAI {
    enum : uint32_t { kQuestTomeValor=1651, kDefiasRaider=6180 };
    std::vector<uint64_t> summons;
    uint8_t textCounter=1;
    using LocalEscortAI::LocalEscortAI;
    void reset() override {
        for(const auto s:summons)if(auto* m=creatureUnit(s))despawnOrUnsummon(*m);
        summons.clear();textCounter=1;setCombatMovement(false);
    }
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest!=kQuestTomeValor)return;
        talk(0);
        start(true,player,quest);
    }
    void raiders(uint32_t count) {
        static constexpr float kAt[5][4]={{-11435.52f,1601.26f,68.06f,4.1f},{-11440.96f,1599.69f,66.35f,4.09f},
            {-11433.44f,1594.24f,66.99f,4.05f},{-11428.29f,1598.37f,70.90f,3.9f},{-11438.14f,1607.6f,70.94f,4.38f}};
        for(uint32_t i=0;i<count;++i)summon(kDefiasRaider,kAt[i][0],kAt[i][1],kAt[i][2],kAt[i][3],kLocalSummonTimedOutOfCombat,60000);
    }
    void waypointReached(uint32_t waypointId) override {
        auto* p=playerForEscort();if(!p)return;
        switch(waypointId) {
            case 7:raiders(3);break;
            case 8:raiders(4);break;
            case 9:raiders(5);break;
            case 10:setWalk(true);break;
            case 11:talk(4);break;
            case 17:
                setEscortPaused(true);
                groupEventHappens(p->guid,kQuestTomeValor);
                g.npcSetFlags(*self,2); // UNIT_NPC_FLAG_QUESTGIVER
                despawnOrUnsummon(me());
                break;
            default:break;
        }
    }
    void justSummoned(LocalRealmNpc& s) override {
        s.homeX=self->homeX;s.homeY=self->homeY;s.homeZ=self->homeZ;
        attackStart(s,guid);
        summons.push_back(s.guid);
    }
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {
        summons.erase(std::remove(summons.begin(),summons.end(),s.guid),summons.end());
        if(summons.empty())talk(textCounter++,escortPlayer);
    }
};

// port 17077 npc_ancestral_wolf Outland/zone_hellfire_peninsula.cpp
// A Spirit Guide: the wolf the totem calls guides its owner (a character summoner) walking along its path
// with Guided by the Spirits on itself, passive; its emotes at points 0 and 2; at 50-53 Earthcaller Ryga within
// 70 yd (alive, out of combat) walks to the overlook, faces, kneels with her welcome, stands and walks back. The
// walk speed 1.5 of the reference's SetSpeed has no counterpart here (the base walk speed stands).
struct PortAncestralWolf : LocalEscortAI {
    enum : uint32_t { kGuidedBySpirits=29938, kRyga=17123 };
    using LocalEscortAI::LocalEscortAI;
    void initializeAI() override {
        if(playerUnit(self->npcSummoner)){setWalk(true);start(false,self->npcSummoner,0);}
        doCastSelf(kGuidedBySpirits);
        reset();
    }
    void reset() override {setReactState(0);} // REACT_PASSIVE
    LocalRealmNpc* ryga() {
        auto* r=findNearestCreature(kRyga,70.f);
        return r&&!r->dead&&!creatureEngaged(*r)?r:nullptr;
    }
    static void standOf(LocalRealmNpc& m,uint8_t state) {
        if(!m.npcBytes1Set){const auto* addon=localCreatureAddon(m.spawnId,m.entry);m.npcBytes1=addon?addon->standState:0u;m.npcBytes1Set=true;}
        m.npcBytes1=(m.npcBytes1&~0xFFu)|state;
    }
    void waypointReached(uint32_t waypointId) override {
        switch(waypointId) {
            case 0:talk(0);break;
            case 2:talk(1);break;
            case 50:if(auto* r=ryga()){r->npcWalking=true;g.npcMovePoint(*r,0,515.877991f,3885.67627f,190.470535f);reset();}break;
            case 51:if(auto* r=ryga()){r->orientation=0.2602f;standOf(*r,8);talkBy(*r,0);reset();}break; // UNIT_STAND_STATE_KNEEL
            case 52:if(auto* r=ryga()){standOf(*r,0);r->npcWalking=true;g.npcMovePoint(*r,0,504.59201f,3882.12988f,192.156006f);reset();}break;
            case 53:if(auto* r=ryga()){r->orientation=5.79449f;reset();}break;
            default:break;
        }
    }
};

// port 19685 npc_kservant Outland/zone_shattrath_city.cpp
// City of Light: the servant the quest's source spell calls walks its owner through Shattrath while the quest
// is incomplete, its say and whispers at the points, the quest for the party at 56.
struct PortKhadgarsServant : LocalEscortAI {
    enum : uint32_t { kQuestCityOfLight=10211 };
    using LocalEscortAI::LocalEscortAI;
    void isSummonedBy(uint64_t summoner) override {
        auto* p=playerUnit(summoner);if(!p)return;
        const bool incomplete=std::any_of(p->quests.begin(),p->quests.end(),[](const LocalQuestProgress& q){return q.id==kQuestCityOfLight&&q.status==LocalQuestStatus::Active;});
        if(incomplete){setWalk(true);start(false,summoner,0);}
    }
    void waypointReached(uint32_t waypointId) override {
        auto* p=playerForEscort();if(!p)return;
        static constexpr std::pair<uint32_t,uint8_t> kLines[]={{0,0},{4,1},{6,2},{7,3},{8,4},{17,5},{18,6},{19,7},{33,8},{34,9},{35,10},
            {36,11},{43,12},{44,13},{49,14},{50,15},{51,16},{52,17},{53,18},{54,19},{55,20},{56,21}};
        for(const auto& [point,group]:kLines)if(point==waypointId)talk(group,p->guid);
        if(waypointId==56)groupEventHappens(p->guid,kQuestCityOfLight);
    }
};

// port 20129 npc_custodian_of_time Kalimdor/zone_tanaris.cpp
// To The Master's Lair (10277): the Custodian the quest's source spell (34877) calls walks its owner through
// the Caverns of Time once the owner (who carries the spell's marker aura) is within 10 yd with the quest incomplete,
// his whispers at the points; at 24 his last whisper and QID 10277 (34883: QUEST_COMPLETE) at each party member in
// reward distance (or the character alone).
struct PortCustodianOfTime : LocalEscortAI {
    enum : uint32_t { kQuest=10277 };
    using LocalEscortAI::LocalEscortAI;
    void justEngagedWith(uint64_t) override {}
    void reset() override {}
    void moveInLineOfSight(uint64_t who) override {
        if(hasEscortState(kStateEscorting)||who!=self->npcSummoner)return;
        auto* p=playerUnit(who);if(!p)return;
        const bool incomplete=std::any_of(p->quests.begin(),p->quests.end(),[](const LocalQuestProgress& q){return q.id==kQuest&&q.status==LocalQuestStatus::Active;});
        if(incomplete&&withinDist(who,10.f)){setWalk(true);start(false,who,0);}
    }
    void waypointReached(uint32_t waypointId) override {
        auto* p=playerForEscort();if(!p)return;
        static constexpr std::pair<uint32_t,uint8_t> kLines[]={{0,0},{1,1},{2,2},{3,3},{5,4},{6,5},{7,6},{8,7},{9,8},{10,3},{13,9},{14,3},
            {16,10},{17,11},{18,3},{22,12},{23,3},{24,13}};
        for(const auto& [point,group]:kLines)if(point==waypointId)talk(group,p->guid);
        if(waypointId==24)groupEventHappens(p->guid,kQuest); // DoCast(member, 34883)
    }
};

// port 24156 npc_plaguehound_tracker Northrend/zone_howling_fjord.cpp
// the leash's hound: at its Reset a character summoner's escort starts walking (the summoner the escort
// player), at point 26 it goes.
struct PortPlaguehoundTracker : LocalEscortAI {
    using LocalEscortAI::LocalEscortAI;
    void reset() override {
        if(!self->npcSummonType||!playerUnit(self->npcSummoner))return;
        setWalk(true);
        start(false,self->npcSummoner,0);
    }
    void waypointReached(uint32_t waypointId) override {if(waypointId==26)despawnOrUnsummon(me());}
};

// port 21998 / 22059 npc_korkron_or_wildhammer Outland/zone_shadowmoon_valley.cpp
// the Kor'kron wind rider or Wildhammer gryphon the calling item brings down: passive, unselectable and not
// attackable; it faces its caller and flies to its spot, says its line there and becomes selectable; dead, it
// goes after 3 s. Its gravity and hover are display only.
// port 21998 npc_korkron_or_wildhammer Outland/zone_shadowmoon_valley.cpp
// port 22059 npc_korkron_or_wildhammer Outland/zone_shadowmoon_valley.cpp
struct PortKorkronOrWildhammer : LocalCreatureAI {
    enum : uint32_t { kPointLand=1 };
    uint64_t caller=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(0);setUnitFlag(kLocalUnitFlagNotSelectable|kLocalUnitFlagNonAttackable,true);}
    void justDied(uint64_t) override {self->npcDespawnPending=true;self->npcDespawnDelayMs=3000;}
    void isSummonedBy(uint64_t summoner) override {
        caller=summoner;
        float x,y,z;if(!unitPosition(summoner,x,y,z))return;
        setFacing(angleTo(summoner));
        movePoint(kPointLand,x,y,z);
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||id!=kPointLand)return;
        if(playerUnit(caller))talk(0,caller);
        setUnitFlag(kLocalUnitFlagNotSelectable,false);
    }
};

// port 21347 npc_shadowmoon_tuber_node Outland/zone_shadowmoon_valley.cpp
// the Shadowmoon Valley Tuber Node: Oronok's Boar Whistle (36652) sends the nearest Domesticated Felboar
// (30 yd) running to it; the boar's SmartAI (On Reached Point 1 - Set Data 1 1) makes the node cast Shadowmoon Tuber
// (36462: the Shadowmoon Tuber chest 184691, 60 s). The node is tapped for 60 s. The tuber mound's phase-out is not kept.
struct PortShadowmoonTuberNode : LocalCreatureAI {
    enum : uint32_t { kWhistle=36652, kBoar=21195, kTuberChest=184691, kPointTuber=1 };
    bool tapped=false;uint32_t resetTimer=60000;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {tapped=false;resetTimer=60000;}
    void setData(uint32_t id,uint32_t data) override {
        if(id==1&&data==1)summonGameObject(kTuberChest,self->x,self->y,self->z,self->orientation,60000);
    }
    void spellHit(uint64_t,uint32_t spell) override {
        if(tapped||spell!=kWhistle)return;
        if(auto* boar=findNearestCreature(kBoar,30.f)){tapped=true;g.npcMovePoint(*boar,kPointTuber,self->x,self->y,self->z);}
    }
    void updateAI(uint32_t diff) override {
        if(!tapped)return;
        if(resetTimer<=diff)reset();else resetTimer-=diff;
    }
};

// port 21050 21059 21060 21061 npc_enraged_spirit Outland/zone_shadowmoon_valley.cpp
// the Enraged Spirits: in combat the water spirit's Stormbolt (0-1 s, then 17-23 s), the fire spirit's Fel Fire
// Aura and Fel Fireball (2-10 s, then 6-12 s), the earth spirit's Fel Fire Aura and Fiery Boulder (3-4 s, then 6-9 s),
// the air spirit's Chain Lightning (10 s, then 12-15 s) with a Hurricane 3-5 s after it; the fire and air spirits
// Enrage below 35 %. On death the soul rises (5 s); a Totem of Spirits within 15 yd gives its owner the element's
// credit (KilledMonsterCredit) and the dead spirit casts Soul Captured at the totem. The soul's walk to the totem
// and its friendly faction are not kept.
// port 21050 npc_enraged_spirit Outland/zone_shadowmoon_valley.cpp
// port 21059 npc_enraged_spirit Outland/zone_shadowmoon_valley.cpp
// port 21060 npc_enraged_spirit Outland/zone_shadowmoon_valley.cpp
// port 21061 npc_enraged_spirit Outland/zone_shadowmoon_valley.cpp
struct PortEnragedSpirit : LocalCreatureAI {
    enum : uint32_t { kTotem=21071, kStormbolt=38032, kChainLightning=12058, kHurricane=32717, kEnrage=8599,
                      kFelFireball=36247, kFelFireAura=36006, kFieryBoulder=38498, kEarthShard=38365, kSoulCaptured=36115 };
    uint32_t mainTimer=0,hurricaneTimer=0;bool enraged=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {mainTimer=0;hurricaneTimer=0;enraged=false;}
    void justEngagedWith(uint64_t) override {
        switch(entry){
            case 21059:mainTimer=urand(0,1000);break;
            case 21061:castSpell(0,kFelFireAura,true);mainTimer=urand(2000,10000);break;
            case 21050:castSpell(0,kFelFireAura,true);mainTimer=urand(3000,4000);break;
            case 21060:mainTimer=10000;break;
        }
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(hurricaneTimer){if(hurricaneTimer<=diff){hurricaneTimer=0;castSpell(victim(),kHurricane);}else hurricaneTimer-=diff;}
        if(mainTimer<=diff) {
            switch(entry){
                case 21059:castSpell(victim(),kStormbolt);mainTimer=urand(17000,23000);break;
                case 21061:castSpell(victim(),kFelFireball);mainTimer=urand(6000,12000);break;
                case 21050:castSpell(victim(),kFieryBoulder);mainTimer=urand(6000,9000);break;
                case 21060:castSpell(victim(),kChainLightning);hurricaneTimer=urand(3000,5000);mainTimer=urand(12000,15000);break;
            }
        } else mainTimer-=diff;
        if(casting())return;
        if((entry==21061||entry==21060)&&healthBelowPct(35)&&!enraged){enraged=true;castSpell(0,kEnrage,true);}
        doMeleeAttackIfReady();
    }
    void justDied(uint64_t) override {
        uint32_t soul=0,credit=0;
        switch(entry){case 21061:soul=21097;credit=21094;break;case 21050:soul=21073;credit=21092;castSpell(0,kEarthShard,true);break;
            case 21060:soul=21116;credit=21096;break;case 21059:soul=21109;credit=21095;break;}
        if(!soul)return;
        auto* risen=summon(soul,self->x,self->y,self->z+1.f,self->orientation,kLocalSummonTimedOrDead,5000);
        if(!risen)return;
        if(auto* totem=findNearestCreature(kTotem,15.f))if(auto* owner=playerUnit(totem->npcSummoner)) {
            g.npcKillCredit(*owner,credit);castSpell(totem->guid,kSoulCaptured,true);
        }
    }
};

// port 22112 npc_karynaku Outland/zone_shadowmoon_valley.cpp
// Karynaku: Ally of the Netherwing flies the character (Player::ActivateTaxiPathTo 649); Zuluhed
// the Whacked summons Zuluhed (TEMPSUMMON_TIMED_OR_DEAD_DESPAWN, 300 s) at the chains.
struct PortKarynaku : LocalCreatureAI {
    enum : uint32_t { kQuestAllyOfNether=10870, kQuestZuluhedTheWacked=10866, kZuluhedTheWacked=11980, kTaxiPath=649 };
    using LocalCreatureAI::LocalCreatureAI;
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest==kQuestAllyOfNether)if(auto* p=playerUnit(player))g.spellSendTaxi(*p,kTaxiPath,0);
        if(quest==kQuestZuluhedTheWacked)summon(kZuluhedTheWacked,-4204.94f,316.397f,122.508f,1.309f,kLocalSummonTimedOrDead,300000);
    }
};

// port 21722 npc_enslaved_netherwing_drake Outland/zone_shadowmoon_valley.cpp
// the Enslaved Netherwing Drake: the Force of Neltharaku (38762, the Sparking Nether Crystal's dummy)
// from a character on the quest frees it - after 2 s it turns on its captors (FACTION_FLAYER_HUNTER and the
// attack on the nearest Dragonmaw are not kept), 2 s later it flies off to the escape dummy (or 25 yd up)
// and casts Force of Neltharaku (38775: the kill credit) at the character, gone 3 s later.
struct PortEnslavedNetherwingDrake : LocalCreatureAI {
    enum : uint32_t { kQuest=10854, kHitForce=38762, kForce=38775, kEscapeDummy=22317, kCredit=22316, kPointDespawn=1 };
    bool tapped=false;uint64_t playerGuid=0;uint8_t step=0;uint32_t timer=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {step=0;timer=0;}
    void justDied(uint64_t) override {tapped=false;}
    void spellHit(uint64_t caster,uint32_t spell) override {
        auto* p=playerUnit(caster);
        if(!p||spell!=kHitForce||tapped||std::none_of(p->quests.begin(),p->quests.end(),[](const auto& q){return q.id==kQuest&&q.status==LocalQuestStatus::Active;}))return;
        tapped=true;playerGuid=caster;step=1;timer=2000;
    }
    void updateAI(uint32_t diff) override {
        if(step) {
            if(timer>diff)timer-=diff;
            else if(step==1){step=2;timer=2000;}
            else if(step==2) {
                tapped=false;
                float x,y,z;
                if(auto* dummy=findNearestCreature(kEscapeDummy,30.f)){x=dummy->x;y=dummy->y;z=dummy->z;}
                else{x=me().x;y=me().y;z=me().z+25.f;}
                movePoint(kPointDespawn,x,y,z); // SetDisableGravity(true): the realm keeps no gravity state
                step=3;timer=100;
            } else if(step==3) {
                if(auto* p=playerUnit(playerGuid))g.npcKillCredit(*p,kCredit); // DoCast(player, SPELL_FORCE_OF_NELTHARAKU): its KILL_CREDIT2
                self->npcDespawnPending=true;self->npcDespawnDelayMs=3000;step=0;
            }
        }
        if(!updateVictim())return;
        doMeleeAttackIfReady();
    }
    void movementInform(uint32_t type,uint32_t point) override {
        if(type==kLocalMotionPoint&&point==kPointDespawn){self->npcDespawnPending=true;self->npcDespawnDelayMs=1;}
    }
};

// port 21648 npc_mature_netherwing_drake Outland/zone_shadowmoon_valley.cpp
// the Mature Netherwing Drake of Kindness: Place Carcass (38439, the Rocknail Flayer Carcass) from a
// character while it has not Just Eaten - 5 s later it walks to the carcass near the character, eats 7 s,
// takes Just Eaten, says its line, credits the character's Netherwing Event Pinger, the carcass goes and it
// returns home; in a fight Nether Breath every 5 s.
struct PortMatureNetherwingDrake : LocalCreatureAI {
    enum : uint32_t { kSayJustEaten=0, kPlaceCarcass=38439, kJustEaten=38502, kNetherBreath=38467, kPointId=1, kCarcass=185155,
        kEventPinger=22131 };
    uint64_t playerGuid=0;bool canEat=false,isEating=false;uint32_t eatTimer=5000,castTimer=5000;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {playerGuid=0;canEat=false;isEating=false;eatTimer=5000;castTimer=5000;}
    void spellHit(uint64_t caster,uint32_t spell) override {
        if(canEat||isEating)return;
        if(playerUnit(caster)&&spell==kPlaceCarcass&&!unitHasAura(guid,kJustEaten)){playerGuid=caster;canEat=true;}
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint)return;
        if(id==kPointId){isEating=true;eatTimer=7000;} // EMOTE_ONESHOT_ATTACK_UNARMED
    }
    const LocalTransientObject* carcassNear(const LocalRealmPlayer& p) {
        const LocalTransientObject* best=nullptr;float bestD=10.f*10.f;
        for(const auto& o:g.transientObjects)if(o.entry==kCarcass&&o.mapId==p.mapId&&o.instanceId==p.instanceId) {
            const float d=distance2(o.x,o.y,o.z,p.x,p.y,p.z);if(d<=bestD){bestD=d;best=&o;}
        }
        return best;
    }
    void updateAI(uint32_t diff) override {
        if(canEat||isEating) {
            if(eatTimer>diff){eatTimer-=diff;return;}
            if(canEat&&!isEating) {
                if(auto* p=playerUnit(playerGuid))if(const auto* go=carcassNear(*p))movePoint(kPointId,go->x,go->y,go->z);
                canEat=false;
            } else if(isEating) {
                doCastSelf(kJustEaten);talk(kSayJustEaten);
                if(auto* p=playerUnit(playerGuid)) {
                    g.npcKillCredit(*p,kEventPinger); // Player::KilledMonsterCredit
                    if(const auto* go=carcassNear(*p)){const uint64_t carcass=go->guid;g.despawnObjects([&](const LocalTransientObject& o){return o.guid==carcass;},players());}
                }
                reset();self->smartEvadeRequested=true; // MoveTargetedHome
            }
            return;
        }
        if(!updateVictim())return;
        if(castTimer<=diff){doCastVictim(kNetherBreath);castTimer=5000;}else castTimer-=diff;
        doMeleeAttackIfReady();
    }
};

// port 33211 npc_lake_frog Northrend/zone_grizzly_hills.cpp
// the Lake Frogs of A Blade Fit For A Champion: a /kiss (TEXT_EMOTE_KISS) from a character within 30 yd who
// carries Warts-B-Gone Lip Balm and its aura (62574) spends the aura (Frog Kiss); a Lake Frog follows the
// character for Frog Love's minute and goes, the quest frog (33224) turns into the Maiden of Ashwood Lake (her
// transform, her two lines, her gossip for 25 s) and her gossip's choice gives the Ashwood Brand (Summon Ashwood
// Brand 62554: CREATE_ITEM 44981). Without the aura the kiss gives the character Warts! (62581), a DUMMY aura -
// not kept; the maiden's name and her template stay the frog's (Creature::SetEntry changes only the entry field).
// port 33224 npc_lake_frog Northrend/zone_grizzly_hills.cpp
struct PortLakeFrog : LocalCreatureAI {
    enum : uint32_t { kLakeFrog=33211, kQuestFrog=33224, kMaiden=33220, kLipBalm=44986, kTransform=62550, kAshwoodBrand=44981,
                      kTextEmoteKiss=58, kFrogLoveMs=60000 };
    uint64_t follow=0;uint32_t followMs=0,stepMs=0;uint8_t step=0;bool running=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {follow=0;followMs=0;step=0;stepMs=0;running=false;if(entry==kQuestFrog)setNpcFlags(0);}
    void receiveEmote(uint64_t player,uint32_t emote) override {
        if(follow||running||emote!=kTextEmoteKiss)return;
        auto* p=playerUnit(player);if(!p||!withinDist(player,30.f)||!g.localPlayerItemCount(*p,kLipBalm,false))return;
        auto& balm=g.lipBalmPlayers;const auto it=std::find(balm.begin(),balm.end(),player);
        if(it==balm.end())return; // Warts! (62581): a DUMMY aura, not kept
        balm.erase(it); // Frog Kiss (62536) removes the lip balm's aura
        if(entry==kLakeFrog){follow=player;followMs=kFrogLoveMs;moveFollow(player,0.3f,float(urand(1571,4712))/1000.f);}
        else if(entry==kQuestFrog){stopMoving();setFacing(angleTo(player));running=true;step=1;stepMs=2000;}
    }
    void updateAI(uint32_t diff) override {
        if(follow){if(followMs<=diff){follow=0;despawnOrUnsummon(*self);return;}followMs-=diff;}
        if(!step)return;
        if(stepMs>diff){stepMs-=diff;return;}
        switch(step){
            case 1:doCastSelf(kTransform,true);step=2;stepMs=2000;break;
            case 2:talkAs(kMaiden,0);step=3;stepMs=3000;break;
            case 3:setNpcFlags(1);step=4;stepMs=25000;break;
            case 4:setNpcFlags(0);step=5;stepMs=2000;break;
            case 5:talkAs(kMaiden,1);step=6;stepMs=4000;break;
            default:step=0;despawnOrUnsummon(*self);break;
        }
    }
    void gossipSelect(uint64_t player,uint32_t,uint32_t) override {
        auto* p=playerUnit(player);if(!p||step<4)return;
        if(addItem(*p,*g.content,kAshwoodBrand,1))questStatus(*p,*g.content); // Summon Ashwood Brand (62554)
    }
};

// port 33229 npc_tournament_training_dummy Northrend/zone_icecrown.cpp
// the Argent Tournament's training dummies: stunned, no damage taken; the Melee Target's Thrust hit gives its
// striker the melee credit (62672: 33341), the Ranged Target's Shield-Breaker and the Charge Target's Charge give
// theirs (62673: 33339, 62658: 33340) once their Defend is broken (Ranged Defend 62719, three stacks; Charge Defend
// 64100) - each Shield-Breaker breaks one stack, the dummy recasts Defend every 5 s and stands guarded again. The
// counterattack on the striker's mount (62709) is not kept.
// port 33243 npc_tournament_training_dummy Northrend/zone_icecrown.cpp
// port 33272 npc_tournament_training_dummy Northrend/zone_icecrown.cpp
struct PortTournamentDummy : LocalCreatureAI {
    enum : uint32_t { kCharge=33272, kMelee=33229, kRanged=33243, kThrust=62544, kBreakShield=62626, kShieldBreaker=62575,
                      kChargeHit=62874, kChargeAbility=62960, kMeleeCredit=33341, kRangedCredit=33339, kChargeCredit=33340 };
    uint32_t recastMs=5000;uint8_t defend=0;bool vulnerable=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {vulnerable=false;recastMs=5000;defend=entry==kRanged?3:entry==kCharge?1:0;}
    void damageTaken(uint64_t,uint32_t& damage) override {damage=0;}
    void spellHit(uint64_t caster,uint32_t spell) override {
        auto* p=playerUnit(caster);
        const bool breaker=spell==kBreakShield||spell==kShieldBreaker,charge=spell==kChargeHit||spell==kChargeAbility;
        if(p) {
            if(entry==kMelee&&spell==kThrust)g.npcKillCredit(*p,kMeleeCredit);
            else if(entry==kRanged&&breaker&&vulnerable)g.npcKillCredit(*p,kRangedCredit);
            else if(entry==kCharge&&charge&&vulnerable)g.npcKillCredit(*p,kChargeCredit);
        }
        if(breaker) {
            if(defend)--defend; // spell_gen_break_shield: one Defend stack goes
            if(!defend)vulnerable=true;
        }
    }
    void updateAI(uint32_t diff) override {
        if(recastMs>diff){recastMs-=diff;return;}
        recastMs=5000;
        if(entry==kCharge&&!defend)defend=1;
        else if(entry==kRanged&&defend<3)++defend;
        vulnerable=false;
    }
};

// port 33285 the Argent Tournament's Valiants and Champions (SmartAI rows of All champions, Script 1 - their
// Thrust, Shield-Breaker and Charge carry conditions on the character's tournament mount the generator does not read).
// the gossip choice ("I am ready to fight!") stores the character and its mount, raises three Defend layers
// (62719: MOD_DAMAGE_PERCENT_TAKEN -30 each; 64223 adds one every 10 s), turns hostile after 3.5 s (faction 14), says
// its line and charges the mount; in the fight Thrust (62544, 3250) in melee every 1.5-4 s, Shield-Breaker (62575 ->
// 62626, 2000) beyond 5 yd every 4-7 s (a Champion 9-10 s) and Charge (63010, 8500) at 10-12 yd every 3 s, each
// Shield-Breaker and Charge breaking one of the mount's Defend layers (and the rider's on it). It cannot fall below
// 1 hp (SET_INVINCIBILITY_HP); at 1-3 % (a Champion 1-6 %) it yields: faction 35, its line, Mounted Melee Victory
// (62724: Mark of the Valiant 45127; 63596: Mark of the Champion 45500) and its Bested aura on the character (300 s),
// then it evades. The mount slain, it says its line and leaves (despawns, respawning as placed). The move forward
// 12 yards every 9-11 s is not kept.
// port 33285  smart_scripts (All champions, Script 1)
// port 33306  smart_scripts (All champions, Script 1)
// port 33382  smart_scripts (All champions, Script 1)
// port 33383  smart_scripts (All champions, Script 1)
// port 33384  smart_scripts (All champions, Script 1)
// port 33448  smart_scripts (All champions, Script 1)
// port 33558  smart_scripts (All champions, Script 1)
// port 33559  smart_scripts (All champions, Script 1)
// port 33561  smart_scripts (All champions, Script 1)
// port 33562  smart_scripts (All champions, Script 1)
// port 33564  smart_scripts (All champions, Script 1)
// port 33707  smart_scripts (All champions, Script 1)
// port 33738  smart_scripts (All champions, Script 1)
// port 33739  smart_scripts (All champions, Script 1)
// port 33740  smart_scripts (All champions, Script 1)
// port 33743  smart_scripts (All champions, Script 1)
// port 33744  smart_scripts (All champions, Script 1)
// port 33745  smart_scripts (All champions, Script 1)
// port 33746  smart_scripts (All champions, Script 1)
// port 33747  smart_scripts (All champions, Script 1)
// port 33748  smart_scripts (All champions, Script 1)
// port 33749  smart_scripts (All champions, Script 1)
struct PortTournamentDuelist : LocalCreatureAI {
    enum : uint32_t { kThrust=62544, kShieldBreaker=62575, kCharge=63010, kDefend=62719, kPlayerBreaker=62575, kPlayerCharge=62960 };
    uint64_t foe=0,mount=0;uint32_t startMs=0,thrustMs=0,breakerMs=0,chargeMs=0,defendMs=0;bool fighting=false;
    using LocalCreatureAI::LocalCreatureAI;
    // the summoned duelists (the Argent Champion 33707 of The Valiant's Challenge, the Argent Valiant 33448 of
    // The Aspirant's Challenge): IS_SUMMONED stores the invoker and its mount, the fight starts at once, the yield
    // casts the kill credit (63516: 33708; 63049: 38595) and despawns it in 3 s, a slain mount in 2 s, an evade in 4 s.
    bool summoned() const {return entry==33707||entry==33448;}
    bool champion() const {return (entry>=33738&&entry<=33749)||summoned();}
    void isSummonedBy(uint64_t summoner) override {
        auto* p=playerUnit(summoner);if(!p||!p->vehicleGuid){despawnLater(4000);return;}
        foe=summoner;mount=p->vehicleGuid;startMs=3500;defendMs=10000;
        for(int i=0;i<3;++i)g.tournamentLayerAdd(guid,kDefend,60000,3);
    }
    void despawnLater(uint32_t ms){self->npcDespawnPending=true;self->npcDespawnDelayMs=std::max<uint32_t>(1,ms);}
    uint32_t bested() const {
        switch(entry){case 33559:case 33738:return 64805;case 33562:case 33739:return 64808;case 33558:case 33740:return 64809;
            case 33564:case 33743:return 64810;case 33306:case 33744:return 64811;case 33285:case 33745:return 64812;
            case 33382:case 33746:return 64813;case 33561:case 33747:return 64814;case 33383:case 33748:return 64815;
            case 33384:case 33749:return 64816;}
        return 0;
    }
    void reset() override {foe=0;mount=0;startMs=0;fighting=false;setFaction(35);}
    void gossipSelect(uint64_t player,uint32_t,uint32_t) override {
        auto* p=playerUnit(player);if(!p||foe)return;
        g.gossipClose(*p);
        if(!p->vehicleGuid||g.tournamentAura(player,bested()))return;
        foe=player;mount=p->vehicleGuid;startMs=3500;
        for(int i=0;i<3;++i)g.tournamentLayerAdd(guid,kDefend,60000,3);
        defendMs=10000;
    }
    void hitMount(uint32_t spell,uint32_t raw,bool breaks) {
        auto* m=creatureUnit(mount);if(!m||m->dead)return;
        // P14 the mount's Defend layers (-30 % a stack) are taken off in damageNpcByNpc for every creature hit now.
        g.damageNpcByNpc(*m,*self,raw,LocalMeleeOutcome::Hit,players(),spell,1);
        if(breaks)g.tournamentLayerBreak(mount);
    }
    void charge() {
        auto* m=creatureUnit(mount);if(!m)return;
        float x,y,z;nearPoint(mount,2.f,angleTo(mount)+3.14159265f,x,y,z);nearTeleportTo(x,y,z,angleTo(mount));
        hitMount(kCharge,8500,true);
    }
    void damageTaken(uint64_t,uint32_t& damage) override {
        if(!foe)return;
        damage=uint32_t(uint64_t(damage)*(10u-std::min<uint8_t>(3,g.tournamentStacks(guid,kDefend))*3u)/10u);
        const uint32_t floor=std::max<uint32_t>(1,uint32_t(uint64_t(self->maxHealth)*(champion()?6u:3u)/100u));
        if(self->health>damage&&self->health-damage>floor)return;
        damage=self->health>1?self->health-1:0;
        // yield: SMART_EVENT_HEALTH_PCT 1-3 % (1-6 %)
        if(auto* p=playerUnit(foe)) {
            talk(2,foe);
            if(summoned())g.npcKillCredit(*p,entry==33707?33708u:38595u);
            else {
                if(addItem(*p,*g.content,champion()?45500u:45127u,1))questStatus(*p,*g.content);
                g.tournamentLayerAdd(foe,bested(),300000,1);
            }
        }
        foe=0;mount=0;fighting=false;setFaction(35);resetAllThreat();
        if(summoned())despawnLater(3000);
    }
    void spellHit(uint64_t,uint32_t spell) override {
        if(spell==kPlayerBreaker||spell==kPlayerCharge)g.tournamentLayerBreak(guid,kDefend);
    }
    void updateAI(uint32_t diff) override {
        if(!foe)return;
        auto* p=playerUnit(foe);auto* m=creatureUnit(mount);
        if(m&&m->dead){talk(1);foe=0;if(summoned())despawnLater(2000);else despawnOrUnsummon(*self);return;}
        if(!p||!m||p->vehicleGuid!=mount||distanceTo(mount)>80.f){reset();resetAllThreat();if(summoned())despawnLater(4000);return;}
        if(startMs){
            if(startMs>diff){startMs-=diff;return;}
            startMs=0;setFaction(14);talk(0,foe);addThreat(mount,1);charge();fighting=true;
            thrustMs=urand(1500,4000);breakerMs=urand(4000,7000);chargeMs=3000;return;
        }
        if(defendMs<=diff){defendMs=10000;g.tournamentLayerAdd(guid,kDefend,60000,3);}else defendMs-=diff;
        const float d=distanceTo(mount);
        if(thrustMs<=diff){if(d<=6.f+unitReach(mount)){hitMount(kThrust,3250,false);}thrustMs=urand(1500,4000);}else thrustMs-=diff;
        if(breakerMs<=diff){if(d>5.f){hitMount(kShieldBreaker,2000,true);}breakerMs=champion()?urand(9000,10000):urand(4000,7000);}else breakerMs-=diff;
        if(chargeMs<=diff){if(d>=10.f&&d<=12.f){charge();hitMount(kShieldBreaker,2000,true);}chargeMs=3000;}else chargeMs-=diff;
        moveChase();
    }
};

// port 33518 Squire Danny / 33447 Squire David (SmartAI: the gossip's Force Cast 63171 / 63028 of the character)
// the gossip choice has the character cast Summon Valiant Test (63137: the Argent Champion 33707) or Summon
// Aspirant Test NPC (63026: the Argent Valiant 33448) at its spot for 600 s, its summoner the character; the Challenger
// marker (63005) and the herald's music (64787) are not kept.
// port 33447  smart_scripts (Force Cast 63028)
// port 33518  smart_scripts (Force Cast 63171)
struct PortTournamentSquire : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void gossipSelect(uint64_t player,uint32_t,uint32_t option) override {
        auto* p=playerUnit(player);if(!p||option!=0)return;
        g.gossipClose(*p);
        const uint32_t duelist=entry==33518?33707u:33448u;
        for(const auto& m:g.npcs)if(m.entry==duelist&&m.npcSummoner==player&&!m.dead&&!m.npcDespawned&&!m.npcUnsummoned)return;
        if(auto* s=g.npcSummonAt(p->mapId,p->instanceId,player,duelist,p->x,p->y,p->z,p->orientation,kLocalSummonTimed,600000,entry==33518?63137u:63026u,players(),player)) {
            const uint64_t summonGuid=s->guid;
            g.smartFireEvents(*s,kLocalSmartEventJustSummoned,player,players());
            if(auto* placed=g.npc(summonGuid))g.creatureAIPlayerSummoned(*placed,player,players()); // TempSummon::InitSummon -> IsSummonedBy
        }
    }
};

// port 4949 npc_thrall_warchief Kalimdor/zone_orgrimmar.cpp
// Thrall: Chain Lightning (16033) every 9 s and Shock (16034) every 15 s at his victim; the gossip menu 3670's
// choice is Player::AreaExploredOrEventHappens of What the Wind Carries (6566) for the chooser. For The Horde!'s reward
// scene (the Herald of Thrall, the spike, Warchief's Blessing over Orgrimmar and the Crossroads) and DoRewardPlayersInArea
// at his death are not kept.
struct PortThrallWarchief : LocalCreatureAI {
    enum : uint32_t { kChainLightning=16033, kShock=16034, kWhatTheWindCarries=6566, kMenu=3670 };
    uint32_t lightningMs=2000,shockMs=8000;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {lightningMs=2000;shockMs=8000;}
    void gossipSelect(uint64_t player,uint32_t menu,uint32_t) override {
        if(menu==kMenu&&playerUnit(player))g.pendingScriptCommits.push_back({player,kLocalPendingQuestEvent|kWhatTheWindCarries,0,1});
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(lightningMs<=diff){doCastVictim(kChainLightning);lightningMs=9000;}else lightningMs-=diff;
        if(shockMs<=diff){doCastVictim(kShock);shockMs=15000;}else shockMs-=diff;
        doMeleeAttackIfReady();
    }
};

// port 18262 npc_unkor_the_ruthless Outland/zone_terokkar_forest.cpp
// Unkor the Ruthless: hostile (faction 45), Pulverize (2676) at himself every 9 s. A character with Don't Kill
// the Fat One (9889) in the log cannot bring him below 1 hp; damage that takes him under 30 % is the quest's
// GroupEventHappens, and he submits: his line, friendly (35), auras gone, threat cleared, combat stopped, for 120 s,
// then he evades. A pet's damage counts for its owner here only when the owner deals it; his sitting is not kept.
struct PortUnkorTheRuthless : LocalCreatureAI {
    enum : uint32_t { kPulverize=2676, kQuest=9889, kHostile=45, kFriendly=35, kSubmitMs=120000 };
    bool submitted=false;uint32_t unfriendlyMs=0,pulverizeMs=3000;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {submitted=false;unfriendlyMs=0;pulverizeMs=3000;setFaction(kHostile);}
    bool questActive(const LocalRealmPlayer& p) const {
        return std::any_of(p.quests.begin(),p.quests.end(),[](const auto& q){return q.id==kQuest&&q.status!=LocalQuestStatus::Rewarded&&q.status!=LocalQuestStatus::Failed;});
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        auto* p=playerUnit(attacker);if(!p||!questActive(*p))return;
        if(damage>=self->health)damage=self->health?self->health-1:0;
        if(!healthBelowPctDamaged(30,damage))return;
        groupEventHappens(attacker,kQuest);
        if(!submitted) {
            talk(0);setFaction(kFriendly);removeAllAuras();resetAllThreat();self->targetGuid=0;
            submitted=true;unfriendlyMs=kSubmitMs;
        }
    }
    void updateAI(uint32_t diff) override {
        if(submitted){if(unfriendlyMs<=diff){submitted=false;enterEvadeMode();return;}unfriendlyMs-=diff;return;}
        if(!updateVictim())return;
        if(pulverizeMs<=diff){doCastSelf(kPulverize);pulverizeMs=9000;}else pulverizeMs-=diff;
        doMeleeAttackIfReady();
    }
};

// port 3401 npc_shenthul Kalimdor/zone_orgrimmar.cpp
// Shenthul: The Shattered Salute (2460) taken from him starts his wait; 6 s later he salutes
// (EMOTE_ONESHOT_SALUTE) and for 60 s a /salute (TEXT_EMOTE_SALUTE) at him from a character with the quest
// incomplete is its AreaExploredOrEventHappens; when the minute ends the quest of the character who took it fails.
struct PortShenthul : LocalCreatureAI {
    enum : uint32_t { kQuest=2460, kTextEmoteSalute=78, kEmoteSalute=66 };
    bool canTalk=false,canEmote=false;uint32_t saluteMs=6000,resetMs=0;uint64_t playerGuid=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {canTalk=false;canEmote=false;saluteMs=6000;resetMs=0;playerGuid=0;}
    static bool incomplete(const LocalRealmPlayer& p) {
        return std::any_of(p.quests.begin(),p.quests.end(),[](const auto& q){return q.id==kQuest&&q.status==LocalQuestStatus::Active;});
    }
    void questAccept(uint64_t player,uint32_t quest) override {if(quest==kQuest){canTalk=true;playerGuid=player;}}
    void justEngagedWith(uint64_t) override {}
    void updateAI(uint32_t diff) override {
        if(canEmote) {
            if(resetMs<=diff) {
                if(auto* p=playerUnit(playerGuid);p&&incomplete(*p))
                    g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|kLocalPendingQuestFail|kQuest,0,1});
                reset();
            } else resetMs-=diff;
        }
        if(canTalk&&!canEmote) {
            if(saluteMs<=diff){g.npcHandleEmote(*self,kEmoteSalute,players());canEmote=true;resetMs=60000;}
            else saluteMs-=diff;
        }
        if(!updateVictim())return;
        doMeleeAttackIfReady();
    }
    void receiveEmote(uint64_t player,uint32_t emote) override {
        auto* p=playerUnit(player);
        if(emote!=kTextEmoteSalute||!p||!incomplete(*p)||!canEmote)return;
        g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|kQuest,0,1});
        reset();
    }
};

// port 2058 npc_deathstalker_fearleia EasternKingdoms/zone_silverpine_forest.cpp
// Pyrewood Ambush (452): the quest taken from Deathstalker Faerleia starts the council's return (her questgiver
// flag off while it runs): every 6 s, once none of her summons lives, the next wave comes through the door (Stormwind
// faction, 32 threat at the character or, by chance or with the character dead, at her; corpse 15 s) - Smithers;
// Thatcher and Hendricks; Wilhelm, Hartin and Cooper; Higarth, Brunswick and Lord Mayor Morrison - then her last line
// and the quest's GroupEventHappens. Her death fails the character's incomplete quest.
struct PortDeathstalkerFaerleia : LocalCreatureAI {
    enum : uint32_t { kQuest=452, kFactionStormwind=11, kQuestGiverFlag=2 };
    static constexpr float kDoor[4]={-397.018219f,1510.208740f,18.868748f,4.731330f};
    uint64_t playerGuid=0;bool questInProgress=false;std::vector<uint64_t> summoned;
    using LocalCreatureAI::LocalCreatureAI;
    void despawnSummons(){const auto list=summoned;summoned.clear();for(const auto id:list)if(auto* m=creatureUnit(id);m&&!m->npcUnsummoned)despawnOrUnsummon(*m);}
    bool anySummonAlive(){return std::any_of(summoned.begin(),summoned.end(),[&](uint64_t id){const auto* m=g.npc(id);return m&&!m->dead&&!m->npcUnsummoned&&!m->npcDespawned;});}
    void reset() override {if(!questInProgress){playerGuid=0;despawnSummons();setNpcFlags(kQuestGiverFlag);}}
    void justEngagedWith(uint64_t) override {}
    void justSummoned(LocalRealmNpc& s) override {summoned.push_back(s.guid);}
    void summonedCreatureDespawn(LocalRealmNpc& s) override {std::erase(summoned,s.guid);}
    void summonWithRandomTarget(uint32_t entry_) {
        const uint64_t me=guid;
        auto* s=summon(entry_,kDoor[0],kDoor[1],kDoor[2],kDoor[3],kLocalSummonCorpseTimed,15000);if(!s)return;
        const uint64_t sg=s->guid;
        uint64_t target=0;
        if(auto* p=playerUnit(playerGuid);p&&!p->dead&&urand(0,1))target=p->guid;
        if(auto* m=creatureUnit(sg)) {
            m->npcFactionOverride=kFactionStormwind;
            if(target){g.addThreat(*m,target,32);attackStart(*m,target);}
            else attackStart(*m,me);
        }
    }
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest==kQuest&&!questInProgress){questInProgress=true;playerGuid=player;setNpcFlags(0);}
        talk(0,player);
        scheduler.schedule(6000,[this](LocalTaskContext& c){
            switch(c.repeatCounter()) {
                case 0:summonWithRandomTarget(2060);break;
                case 2:summonWithRandomTarget(2061);summonWithRandomTarget(2062);break;
                case 3:summonWithRandomTarget(2063);summonWithRandomTarget(2064);summonWithRandomTarget(2065);break;
                case 4:summonWithRandomTarget(2066);summonWithRandomTarget(2067);summonWithRandomTarget(2068);break;
                case 5:
                    if(auto* p=playerUnit(playerGuid)){talk(1,p->guid);groupEventHappens(p->guid,kQuest);}
                    questInProgress=false;reset();break;
                default:break;
            }
            if(c.repeatCounter()<5)c.repeat();
        });
    }
    void justDied(uint64_t) override {
        auto* p=playerUnit(playerGuid);if(!p)return;
        if(std::any_of(p->quests.begin(),p->quests.end(),[](const auto& q){return q.id==kQuest&&q.status==LocalQuestStatus::Active;}))
            g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|kLocalPendingQuestFail|kQuest,0,1});
    }
    void updateAI(uint32_t diff) override {
        if(questInProgress&&!anySummonAlive())scheduler.update(diff);
        if(!updateVictim())return;
        doMeleeAttackIfReady();
    }
};

// port 12939 / 12920 npc_doctor World/npcs_special.cpp
// Triage (6624 / 6622): the quest taken from Doctor Gustaf VanHowzen (Theramore) or Gregory Victor (Hammerfall) begins
// the event (not selectable): six beds filled at once, then every 10 s a random injured, badly or critically injured soldier
// on a free bed (5 s out of combat); a saved patient frees its bed (the 15th: the others die and the quest's
// AreaExploredOrEventHappens), a dead one too (the sixth: the quest fails); after 24 patients the event ends.
// port 12920 npc_doctor World/npcs_special.cpp
// port 12939 npc_doctor World/npcs_special.cpp
struct PortTriageDoctor : LocalCreatureAI {
    struct Bed { float x,y,z,o; };
    static constexpr Bed kAlliance[7]={{-3757.38f,-4533.05f,14.16f,3.62f},{-3754.36f,-4539.13f,14.16f,5.13f},{-3749.54f,-4540.25f,14.28f,3.34f},
        {-3742.10f,-4536.85f,14.28f,3.64f},{-3755.89f,-4529.07f,14.05f,0.57f},{-3749.51f,-4527.08f,14.07f,5.26f},{-3746.37f,-4525.35f,14.16f,5.22f}};
    static constexpr Bed kHorde[6]={{-1013.75f,-3492.59f,62.62f,4.34f},{-1017.72f,-3490.92f,62.62f,4.34f},{-1015.77f,-3497.15f,62.82f,4.34f},
        {-1019.51f,-3495.49f,62.82f,4.34f},{-1017.25f,-3500.85f,62.98f,4.34f},{-1020.95f,-3499.21f,62.98f,4.34f}};
    uint64_t playerGuid=0;uint32_t summonTimer=10000,summonCount=0,died=0,saved=0;bool event=false;
    std::vector<int> freeBeds;std::vector<std::pair<uint64_t,int>> patients;
    using LocalCreatureAI::LocalCreatureAI;
    bool alliance() const {return self->entry==12939;}
    void reset() override {
        playerGuid=0;summonTimer=10000;summonCount=0;died=0;saved=0;patients.clear();freeBeds.clear();event=false;
        self->npcUnitFlags&=~0x02000000u;
    }
    void justEngagedWith(uint64_t) override {}
    bool questOpen(const LocalRealmPlayer& p) const {
        return std::any_of(p.quests.begin(),p.quests.end(),[](const auto& q){return (q.id==6624||q.id==6622)&&q.status==LocalQuestStatus::Active;});
    }
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest!=6624&&quest!=6622)return;
        playerGuid=player;summonTimer=10000;summonCount=0;died=0;saved=0;freeBeds.clear();
        for(int i=0;i<(alliance()?7:6);++i)freeBeds.push_back(i);
        event=true;self->npcUnitFlags|=0x02000000u;
    }
    int bedOf(uint64_t patient){for(const auto& [g_,b]:patients)if(g_==patient)return b;return -1;}
    void patientDied(uint64_t patient) {
        const int bed=bedOf(patient);std::erase_if(patients,[&](const auto& e){return e.first==patient;});
        auto* p=playerUnit(playerGuid);
        if(!p||!questOpen(*p)){reset();return;}
        if(++died>5&&event) {
            const uint32_t quest=std::any_of(p->quests.begin(),p->quests.end(),[](const auto& q){return q.id==6624&&q.status==LocalQuestStatus::Active;})?6624u:6622u;
            g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|kLocalPendingQuestFail|quest,0,1});
            reset();return;
        }
        if(bed>=0)freeBeds.push_back(bed);
    }
    void patientSaved(uint64_t patient,uint64_t player) {
        const int bed=bedOf(patient);
        auto* p=playerUnit(player);if(!p||player!=playerGuid||!questOpen(*p))return;
        if(++saved==15) {
            for(const auto& [other,b]:patients)if(other!=patient)if(auto* m=creatureUnit(other);m&&!m->dead)g.npcKillSelf(*m,players());
            const uint32_t quest=std::any_of(p->quests.begin(),p->quests.end(),[](const auto& q){return q.id==6624&&q.status==LocalQuestStatus::Active;})?6624u:6622u;
            g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|quest,0,1});
            reset();return;
        }
        std::erase_if(patients,[&](const auto& e){return e.first==patient;});
        if(bed>=0)freeBeds.push_back(bed);
    }
    void updateAI(uint32_t diff) override {
        if(event&&summonCount>=24){reset();return;}
        if(!event)return;
        if(summonTimer<=diff||summonCount<6) {
            if(freeBeds.empty())return;
            const size_t pick=urand(0,uint32_t(freeBeds.size()-1));const int bed=freeBeds[pick];
            const Bed& b=alliance()?kAlliance[bed]:kHorde[bed];
            static constexpr uint32_t kA[3]={12938,12936,12937},kH[3]={12923,12924,12925};
            const uint32_t entry_=alliance()?kA[urand(0,2)]:kH[urand(0,2)];
            // UNIT_FLAG_IN_COMBAT holds the out-of-combat timer: the patient leaves 5 s after its death
            if(auto* m=summon(entry_,b.x,b.y,b.z,b.o,kLocalSummonCorpseTimed,5000)) {
                const uint64_t mg=m->guid;patients.push_back({mg,bed});freeBeds.erase(freeBeds.begin()+long(pick));
            }
            summonTimer=10000;++summonCount;
    } else summonTimer-=diff;
    }
};

// port 12936-12938 / 12923-12925 npc_injured_patient World/npcs_special.cpp
// an injured soldier on a bed: lying, no health regeneration, its health at 65 / 35 / 25 % and 1 % less every second;
// below 1 % it dies (the doctor's PatientDied). A character's Triage (20804) with the quest open saves it (the doctor's
// PatientSaved): standing, not selectable, its line, it runs to the door.
// port 12923 npc_injured_patient World/npcs_special.cpp
// port 12924 npc_injured_patient World/npcs_special.cpp
// port 12925 npc_injured_patient World/npcs_special.cpp
// port 12936 npc_injured_patient World/npcs_special.cpp
// port 12937 npc_injured_patient World/npcs_special.cpp
// port 12938 npc_injured_patient World/npcs_special.cpp
struct PortInjuredPatient : LocalCreatureAI {
    uint32_t tickMs=1000;bool done=false;
    using LocalCreatureAI::LocalCreatureAI;
    void stand(uint8_t state){if(!self->npcBytes1Set){const auto* addon=localCreatureAddon(self->spawnId,self->entry);self->npcBytes1=addon?addon->standState:0u;self->npcBytes1Set=true;}
        self->npcBytes1=(self->npcBytes1&~0xFFu)|state;}
    void reset() override {
        tickMs=1000;done=false;self->npcUnitFlags&=~0x02000000u;self->npcRegenDisabled=true;stand(7); // UNIT_STAND_STATE_DEAD
        const uint32_t pct=(self->entry==12923||self->entry==12938)?65u:(self->entry==12924||self->entry==12936)?35u:25u;
        self->health=std::max<uint32_t>(1,uint32_t(uint64_t(self->maxHealth)*pct/100));
    }
    void justEngagedWith(uint64_t) override {}
    void isSummonedBy(uint64_t) override {}
    PortTriageDoctor* doctor() {
        auto* d=creatureUnit(self->npcSummoner);if(!d||d->dead)return nullptr; // the doctor summoned it
        return dynamic_cast<PortTriageDoctor*>(g.bindAI(*d,players()));
    }
    void spellHit(uint64_t caster,uint32_t spell) override {
        auto* p=playerUnit(caster);if(!p||done||self->dead||spell!=20804)return;
        if(auto* d=doctor())d->patientSaved(guid,caster);
        done=true;self->npcUnitFlags|=0x02000000u;self->npcRegenDisabled=false;stand(0);talk(0);self->npcWalking=false;
        const bool horde=self->entry>=12923&&self->entry<=12925;
        if(horde)movePoint(0,-1016.44f,-3508.48f,62.96f);else movePoint(0,-3742.96f,-4531.52f,11.91f);
    }
    void updateAI(uint32_t diff) override {
        if(done||self->dead)return;
        if(tickMs<=diff) {
            tickMs+=1000-diff;
            const uint32_t step=std::max<uint32_t>(1,self->maxHealth/100);
            self->health=self->health>step?self->health-step:0;
        } else tickMs-=diff;
        if(self->health<std::max<uint32_t>(1,self->maxHealth/100)) {
            done=true;const uint64_t me=guid;auto* d=doctor();
            g.npcKillSelf(*self,players());
            if(d)d->patientDied(me);
        }
    }
};

// port 27840 / 32327 npc_hourglass_of_eternity Northrend/zone_dragonblight.cpp
// Mystery of the Infinite (12470) / Redux (13343): the Hourglass of Eternity a character's item placed calls its
// Future (Past) You beside the character (210 s, the character's faction); 4 s and 7 s later its two start whispers,
// then three waves 35 s apart (2, 2, 3 of the Infinite Assailant / Destroyer / Chrono-Magus, 10 yd around, at the
// hourglass), then the Infinite Timerender (20 yd); from 20 s on, every 5 s: with no Timerender within 50 yd the quest's
// GroupEventHappens, the copy's end lines 6 s apart and both despawn. (Nozdormu's visibility is not kept.)
// port 27840 npc_hourglass_of_eternity Northrend/zone_dragonblight.cpp
// port 32327 npc_hourglass_of_eternity Northrend/zone_dragonblight.cpp
struct PortHourglassOfEternity : LocalCreatureAI {
    enum : uint32_t { eStart=1, eFight1=2, eFight2=3, eCheck=4, eFinish=5, kTimerender=27900, kQuestFuture=12470, kQuestPast=13343 };
    uint64_t playerGuid=0,copyGuid=0;uint8_t phase=0,lastRandom=0;bool started=false;
    using LocalCreatureAI::LocalCreatureAI;
    bool future() const {return self->entry==27840;}
    void reset() override {setReactState(0);}
    void justEngagedWith(uint64_t) override {}
    void copyTalk(uint8_t group){if(auto* c=creatureUnit(copyGuid);c&&!c->dead)g.smartSpeak(c->guid,group,playerGuid,players());}
    void isSummonedBy(uint64_t summoner) override {
        if(started)return;started=true;playerGuid=summoner;
        if(auto* p=playerUnit(summoner)) {
            const float a=float(urand(0,6283))/1000.f,d=1.5f;
            if(auto* c=g.npcSummonAt(p->mapId,p->instanceId,p->guid,future()?27899u:32331u,p->x+d*std::cos(a),p->y+d*std::sin(a),p->z,0.f,
                                     kLocalSummonTimed,210000,0,players(),p->guid,true,g.playerFactionId(*p)))copyGuid=c->guid;
        }
        phase=0;events.reset();events.schedule(eStart,4000);
    }
    void placeWave(uint32_t entry_,float dist) {
        const float a=float(urand(0,6283))/1000.f;
        if(auto* m=summon(entry_,self->x+dist*std::cos(a),self->y+dist*std::sin(a),self->z+2.f,0.f,kLocalSummonTimedOutOfCombat,30000)) {
            const uint64_t sg=m->guid;if(auto* s=creatureUnit(sg)){g.addThreat(*s,guid,100);attackStart(*s,guid);}
        }
    }
    void randomWhisper(){uint8_t t;do t=uint8_t(urand(3,10));while(t==lastRandom);copyTalk(t);lastRandom=t;}
    void updateAI(uint32_t diff) override {
        events.update(diff);
        while(const uint32_t e=events.execute()) {
            switch(e) {
                case eStart:copyTalk(1);events.schedule(eFight1,7000);break;
                case eFight1:copyTalk(2);events.schedule(eFight2,6000);break;
                case eFight2:{
                    if(phase)randomWhisper();
                    static constexpr uint8_t counts[3]={2,2,3};
                    if(phase<3){for(uint8_t i=0;i<counts[phase];++i)placeWave(27896+urand(0,2),10.f);}
                    else{placeWave(kTimerender,20.f);events.schedule(eCheck,20000);break;}
                    ++phase;events.schedule(eFight2,35000);break;}
                case eCheck:{
                    const bool render=std::any_of(g.npcs.begin(),g.npcs.end(),[&](const LocalRealmNpc& m){return m.entry==kTimerender&&!m.dead&&!m.npcDespawned&&
                        m.mapId==self->mapId&&m.instanceId==self->instanceId&&distance2(m.x,m.y,m.z,self->x,self->y,self->z)<=50.f*50.f;});
                    if(render){events.schedule(eCheck,5000);break;}
                    if(playerUnit(playerGuid))groupEventHappens(playerGuid,future()?kQuestFuture:kQuestPast);
                    copyTalk(11);events.schedule(eFinish,6000);break;}
                case eFinish:{
                    copyTalk(12);
                    if(auto* c=creatureUnit(copyGuid)){c->npcDespawnPending=true;c->npcDespawnDelayMs=500;}
                    self->npcDespawnPending=true;self->npcDespawnDelayMs=500;break;}
                default:break;
            }
        }
    }
};

// port 27899 / 32331 npc_future_you Northrend/zone_dragonblight.cpp
// Future (Past) You: aggressive; its evade leaves it where it fights (EnterEvadeMode only drops the combat state).
// port 27899 npc_future_you Northrend/zone_dragonblight.cpp
// port 32331 npc_future_you Northrend/zone_dragonblight.cpp
struct PortFutureYou : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(2);}
    void enterEvadeMode() override {}
};

// port 12717 npc_muglash Kalimdor/zone_ashenvale.cpp
// Vorsha the Lasher (6641): the quest taken from Muglash starts his escort (his line, escortee faction, walking);
// at point 0 his second line; at 24 his brazier line, the Naga Brazier within 10 yd made selectable and the escort
// paused. The brazier's use (its SmartGameObjectAI DO_ACTION 0) brings his wait line; then out of combat every 10 s the
// next wave (three naga, three more, Vorsha; each attacks him, 60 s out of combat) and his done line, the escort going on;
// at 25 his gratitude and the quest's GroupEventHappens, 26 and 27 his patrol and return lines. Engaged while paused,
// by chance his guard line; his death during the escort fails the quest.
struct PortMuglash : LocalEscortAI {
    enum : uint32_t { kQuest=6641, kGoBrazier=178247, kFactionEscorteeNeutralPassive=113, kGoFlagNotSelectable=16 };
    uint32_t eventTimer=10000,waveId=0;bool brazierOut=false;
    using LocalEscortAI::LocalEscortAI;
    void reset() override {eventTimer=10000;waveId=0;brazierOut=false;}
    void doAction(int32_t action) override {if(action==0){talk(3);brazierOut=true;}}
    void justEngagedWith(uint64_t) override {
        if(auto* p=playerForEscort())if(hasEscortState(kStatePaused)&&urand(0,1))talk(4,p->guid);
    }
    void justDied(uint64_t) override {
        if(!hasEscortState(kStateEscorting))return;
        if(auto* p=playerForEscort())g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|kLocalPendingQuestFail|kQuest,0,1});
    }
    void justSummoned(LocalRealmNpc& s) override {if(auto* m=creatureUnit(s.guid))attackStart(*m,guid);}
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest!=kQuest)return;
        talk(0);setFaction(kFactionEscorteeNeutralPassive);setWalk(true);start(true,player,0);
    }
    void waypointReached(uint32_t waypointId) override {
        auto* p=playerForEscort();if(!p)return;const uint64_t pg=p->guid;
        switch(waypointId) {
            case 0:talk(1,pg);break;
            case 24:
                talk(2,pg);
                if(const auto* go=findNearestGameObject(kGoBrazier,10.f)){SmartUnit u;u.g=go;g.smartObjectFlags(self->instanceId,2,kGoFlagNotSelectable,{u});setEscortPaused(true);}
                break;
            case 25:talk(7);groupEventHappens(pg,kQuest);break;
            case 26:talk(8);break;
            case 27:talk(9);break;
            default:break;
        }
    }
    void waveSummon() {
        static constexpr float first[3][3]={{3603.504150f,1122.631104f,1.635f},{3589.293945f,1148.664063f,5.565f},{3609.925537f,1168.759521f,-1.168f}};
        static constexpr float second[3][3]={{3609.925537f,1168.759521f,-1.168f},{3645.652100f,1139.425415f,1.322f},{3583.602051f,1128.405762f,2.347f}};
        switch(waveId) {
            case 1:{const uint32_t e[3]={3713,3717,3712};for(int i=0;i<3;++i)summon(e[i],first[i][0],first[i][1],first[i][2],0.f,kLocalSummonTimedOutOfCombat,60000);break;}
            case 2:{const uint32_t e[3]={3944,3711,3715};for(int i=0;i<3;++i)summon(e[i],second[i][0],second[i][1],second[i][2],0.f,kLocalSummonTimedOutOfCombat,60000);break;}
            case 3:summon(12940,3633.056885f,1172.924072f,-5.388f,0.f,kLocalSummonTimedOutOfCombat,60000);break;
            case 4:setEscortPaused(false);talk(6);break;
            default:break;
        }
    }
    void updateAI(uint32_t diff) override {
        LocalEscortAI::updateAI(diff);
        if(!self->targetGuid) {
            if(hasEscortState(kStatePaused)&&brazierOut) {
                if(eventTimer<diff){++waveId;waveSummon();eventTimer=10000;}
                else eventTimer-=diff;
            }
            return;
        }
    }
};

// port 31135 npc_battle_at_valhalas Northrend/zone_icecrown.cpp
// the Battle at Valhalas (13214-13219): a quest taken from Geirrvif starts its fight (his flags off, his line,
// 6 s later he rises 20 yd with the challengers' line; 8 s later the arrival and the challengers attack the character);
// from 30 s on, every 5 s: without the character within 100 yd, or with the quest dropped while a challenger lives, the
// fight ends; once none lives, his victory line and the quest's GroupEventHappens (the final challenge: two more lines
// 7 s apart), then he returns home with his flags back.
struct PortBattleAtValhalas : LocalCreatureAI {
    enum : uint32_t { kFallen=13214, kDark=13215, kSigrid=13216, kCarnage=13217, kThane=13218, kFinal=13219, kFlags=3 };
    enum : uint32_t { eFirst=1, eSecond=2, eThird=3, eCheck=4, eThird2=5 };
    uint64_t playerGuid=0;uint32_t currentQuest=0;std::vector<uint64_t> summoned;
    float homeX=0,homeY=0,homeZ=0;bool homeKnown=false,away=false;
    using LocalCreatureAI::LocalCreatureAI;
    void despawnSummons(){const auto list=summoned;summoned.clear();for(const auto id:list)if(auto* m=creatureUnit(id);m&&!m->npcUnsummoned)despawnOrUnsummon(*m);}
    bool anySummonAlive(){return std::any_of(summoned.begin(),summoned.end(),[&](uint64_t id){const auto* m=g.npc(id);return m&&!m->dead&&!m->npcUnsummoned&&!m->npcDespawned;});}
    void resetData(){events.reset();despawnSummons();playerGuid=0;currentQuest=0;setNpcFlags(kFlags);}
    void reset() override {resetData();}
    void justEngagedWith(uint64_t) override {}
    void justSummoned(LocalRealmNpc& s) override {
        summoned.push_back(s.guid);
        if(s.entry!=14688)if(auto* p=playerUnit(playerGuid))if(auto* m=creatureUnit(s.guid))attackStart(*m,p->guid);
    }
    void summonedCreatureDespawn(LocalRealmNpc& s) override {std::erase(summoned,s.guid);}
    void put(uint32_t e,float x,float y,float z,float o){summon(e,x,y,z,o,kLocalSummonManual,30000);}
    void prepareSummons() {
        switch(currentQuest) {
            case kFallen:
                put(31195,8245.5f,3522.7f,627.67f,3.11f);put(31193,8217.45f,3546.0f,628.20f,4.41f);put(31191,8179.99f,3523.72f,628.1f,5.95f);
                put(31192,8184.97f,3491.2f,625.33f,0.6f);put(31196,8213.5f,3478.5f,626.79f,1.56f);put(31194,8238.30f,3485.5f,628.5f,2.157f);break;
            case kDark:put(31222,8184.97f,3491.2f,625.33f,0.6f);break;
            case kSigrid:put(31242,8238.30f,3485.5f,628.5f,2.157f);break;
            case kCarnage:put(31271,8179.99f,3523.72f,628.1f,5.95f);break;
            case kThane:put(31277,8217.45f,3546.0f,628.20f,4.41f);break;
            case kFinal:put(14688,8245.5f,3522.7f,627.67f,3.11f);break;
            default:break;
        }
    }
    void endBattle() {
        resetData();setNpcFlags(0);
        if(homeKnown){movePoint(0,homeX,homeY,homeZ);away=false;}
        setNpcFlags(kFlags); // JustReachedHome: the flags back
    }
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest<kFallen||quest>kFinal)return;
        resetData();setNpcFlags(0);
        if(!homeKnown){homeX=self->x;homeY=self->y;homeZ=self->z;homeKnown=true;}
        events.schedule(eFirst,6000);events.schedule(eCheck,30000);
        currentQuest=quest;playerGuid=player;
        static constexpr uint8_t kAccept[]={0,5,9,12,16,20};
        const bool atPlayer=quest!=kCarnage&&quest!=kThane;
        talk(kAccept[quest-kFallen],atPlayer?player:0);
    }
    void updateAI(uint32_t diff) override {
        events.update(diff);
        while(const uint32_t e=events.execute()) {
            switch(e) {
                case eFirst:{
                    switch(currentQuest) {
                        case kFallen:events.schedule(eSecond,8000);talk(1,playerGuid);break;
                        case kDark:events.schedule(eSecond,8000);talk(6,playerGuid);break;
                        case kSigrid:prepareSummons();talk(10);break;
                        case kCarnage:events.schedule(eSecond,8000);talk(13,playerGuid);break;
                        case kThane:events.schedule(eSecond,8000);talk(17,playerGuid);break;
                        case kFinal:events.schedule(eSecond,8000);talk(21,playerGuid);break;
                        default:break;
                    }
                    movePoint(0,self->x,self->y,self->z+20.f);away=true;
                    break;}
                case eSecond:
                    switch(currentQuest) {
                        case kFallen:talk(2,playerGuid);talk(3);break;
                        case kDark:talk(7);break;
                        case kCarnage:talk(14);break;
                        case kThane:talk(18);break;
                        case kFinal:talk(22);talk(23);break;
                        default:break;
                    }
                    prepareSummons();break;
                case eThird:if(playerUnit(playerGuid))talk(25,playerGuid);events.schedule(eThird2,7000);break;
                case eThird2:if(playerUnit(playerGuid))talk(26,playerGuid);endBattle();break;
                case eCheck:{
                    auto* p=playerUnit(playerGuid);
                    if(!p||p->mapId!=self->mapId||std::sqrt(distance2(self->x,self->y,self->z,p->x,p->y,p->z))>=100.f){endBattle();break;}
                    if(anySummonAlive()) {
                        const bool has=std::any_of(p->quests.begin(),p->quests.end(),[&](const auto& q){return q.id==currentQuest&&q.status!=LocalQuestStatus::Rewarded;});
                        if(!has)endBattle();else events.schedule(eCheck,5000);
                    } else {
                        static constexpr uint8_t kVictory[]={4,8,11,15,19,24};
                        talk(kVictory[currentQuest-kFallen],p->guid);
                        groupEventHappens(p->guid,currentQuest);
                        if(currentQuest==kFinal)events.schedule(eThird,7000);else endBattle();
                    }
                    break;}
                default:break;
            }
        }
        if(!updateVictim())return;
        doMeleeAttackIfReady();
    }
};

// port 28315 npc_vekjik Northrend/zone_sholazar_basin.cpp
// Making Peace (12573): with the quest incomplete, Shaman Vekjik's page is his quest list and the peace offer
// (menu 9678, text 13137); its choice shows the second page (9686, text 13138), whose choice closes the page, his line at
// the character, the quest's AreaExploredOrEventHappens and the character's knockback (30, 18). Otherwise his own menu.
struct PortShamanVekjik : LocalCreatureAI {
    enum : uint32_t { kQuest=12573, kMenu1=9678, kMenu2=9686, kText1=13137, kText2=13138 };
    using LocalCreatureAI::LocalCreatureAI;
    static bool incomplete(const LocalRealmPlayer& p) {
        return std::any_of(p.quests.begin(),p.quests.end(),[](const auto& q){return q.id==kQuest&&q.status==LocalQuestStatus::Active;});
    }
    bool gossipHello(uint64_t player) override {
        auto* p=playerUnit(player);if(!p||!incomplete(*p))return false; // SendGossipMenuFor(GetGossipTextId): the default page
        sendGossipPage(*p,kMenu1,{0},kText1,true);return true;
    }
    void gossipSelect(uint64_t player,uint32_t menu,uint32_t option) override {
        auto* p=playerUnit(player);if(!p||option!=0)return;
        if(menu==kMenu1){sendGossipPage(*p,kMenu2,{0},kText2,false);return;}
        if(menu!=kMenu2)return;
        g.gossipClose(*p);talk(0,player);
        g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|kQuest,0,1});
        // Unit::KnockbackFrom(creature, 30, 18): away from Vekjik.
        const float dx=p->x-self->x,dy=p->y-self->y,len=std::sqrt(dx*dx+dy*dy);
        p->knockbackCos=len>0.001f?dx/len:std::cos(p->orientation);p->knockbackSin=len>0.001f?dy/len:std::sin(p->orientation);
        p->knockbackSpeedXY=30.f;p->knockbackSpeedZ=18.f;++p->knockbackSequence;if(!p->knockbackSequence)p->knockbackSequence=1;
    }
};

// port 21760 npc_oscillating_frequency_scanner_master_bunny Outland/zone_blades_edge_mountains.cpp
// Gauging the Resonant Frequency (10594): the Oscillating Frequency Scanner's master bunny goes at once when a scanner
// top bunny (21759) stands within 25 yd; otherwise it places its top bunny (50 s) and the scanner object (184926, 50 s) and
// goes after 50 s. Every 3 s it casts Oscillation Field (37408: a 3 s dummy aura in 40 yd) at its summoner;
// spell_oscillating_field: a character in five fields (five scanners within 40 yd) with the quest incomplete completes it.
// The field's aura itself (a DUMMY) is not kept - the five scanners around the character are counted.
struct PortOscillatingScannerBunny : LocalCreatureAI {
    enum : uint32_t { kTopBunny=21759, kMasterBunny=21760, kScannerObject=184926, kQuest=10594 };
    uint64_t playerGuid=0;uint32_t timer=500,despawnMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        if(findNearestCreature(kTopBunny,25.f)){despawnOrUnsummon(me());timer=500;return;}
        const float x=self->x,y=self->y,z=self->z,o=self->orientation;
        summon(kTopBunny,x,y,z,o,kLocalSummonTimedOrDead,50000);
        summonGameObject(kScannerObject,x,y,z,o,50000);
        despawnMs=50000;timer=500;
    }
    void isSummonedBy(uint64_t summoner) override {if(playerUnit(summoner))playerGuid=summoner;}
    void updateAI(uint32_t diff) override {
        if(despawnMs){if(despawnMs<=diff){despawnMs=0;despawnOrUnsummon(me());return;}despawnMs-=diff;}
        if(timer>diff){timer-=diff;return;}
        timer=3000;
        auto* p=playerUnit(playerGuid);if(!p||p->dead||!withinDist(playerGuid,40.f))return;
        size_t fields=0;
        for(const auto& m:g.npcs)if(m.entry==kMasterBunny&&!m.dead&&!m.npcUnsummoned&&!m.npcDespawned&&m.mapId==p->mapId&&m.instanceId==p->instanceId&&
                                   distance2(m.x,m.y,m.z,p->x,p->y,p->z)<=40.f*40.f)++fields;
        const bool incomplete=std::any_of(p->quests.begin(),p->quests.end(),[](const auto& q){return q.id==kQuest&&q.status==LocalQuestStatus::Active;});
        if(fields==5&&incomplete)g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|kQuest,0,1}); // Player::CompleteQuest
    }
};

// port 19831 npc_commander_dawnforge Outland/zone_netherstorm.cpp
// Information Gathering (10198): at_commander_dawnforge (4497) - a living character in Sunfury Disguise (34603) with
// the quest incomplete within 30 yd starts the talk when none runs and Arcanist Ardonis stands within 10 yd: Dawnforge's,
// Ardonis' and Dawnforge's lines 16 s apart; Pathaleon the Calculator's Image (90 s) comes, speaks, both turn to it and
// kneel, Dawnforge speaks, the image's three lines, Dawnforge's and Ardonis' answers, the image is hidden, they turn back
// and stand, Dawnforge's last line and the quest's AreaExploredOrEventHappens for the character.
struct PortCommanderDawnforge : LocalCreatureAI {
    enum : uint32_t { kArdonis=19830, kPathaleon=21504, kQuest=10198 };
    uint64_t playerGuid=0,ardonisGuid=0,pathaleonGuid=0;uint32_t phase=1,subphase=0,phaseMs=4000;bool isEvent=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {playerGuid=ardonisGuid=pathaleonGuid=0;phase=1;subphase=0;phaseMs=4000;isEvent=false;}
    void justEngagedWith(uint64_t) override {}
    void justSummoned(LocalRealmNpc& s) override {pathaleonGuid=s.guid;}
    LocalRealmNpc* live(uint64_t g_){auto* m=creatureUnit(g_);return m&&!m->dead&&!m->npcUnsummoned&&!m->npcDespawned?m:nullptr;}
    static void standState(LocalRealmNpc& m,uint8_t state) {
        if(!m.npcBytes1Set){const auto* addon=localCreatureAddon(m.spawnId,m.entry);m.npcBytes1=addon?addon->standState:0u;m.npcBytes1Set=true;}
        m.npcBytes1=(m.npcBytes1&~0xFFu)|state;
    }
    void turnToPathaleon() {
        auto* a=live(ardonisGuid);auto* p=live(pathaleonGuid);if(!a||!p)return;
        self->orientation=std::atan2(p->y-self->y,p->x-self->x);a->orientation=std::atan2(p->y-a->y,p->x-a->x);
        standState(*self,8);standState(*a,8); // UNIT_STAND_STATE_KNEEL
    }
    void turnToEachOther() {
        auto* a=live(ardonisGuid);if(!a)return;
        self->orientation=std::atan2(a->y-self->y,a->x-self->x);a->orientation=std::atan2(self->y-a->y,self->x-a->x);
        standState(*self,0);standState(*a,0);
    }
    bool canStartEvent(const LocalRealmPlayer& p) {
        if(isEvent)return false;
        auto* a=findNearestCreature(kArdonis,10.f);if(!a)return false;
        ardonisGuid=a->guid;playerGuid=p.guid;isEvent=true;turnToEachOther();return true;
    }
    void updateAI(uint32_t diff) override {
        if(!isEvent)return;
        if(phaseMs>=diff){phaseMs-=diff;return;}
        auto* a=live(ardonisGuid);auto* path=live(pathaleonGuid);auto* p=playerUnit(playerGuid);
        if(!a||!p){reset();return;}
        if(phase>4&&!path){reset();return;}
        switch(phase) {
            case 1:talk(0);++phase;phaseMs=16000;break;
            case 2:talkBy(*a,0);++phase;phaseMs=16000;break;
            case 3:talk(1);++phase;phaseMs=16000;break;
            case 4:summon(kPathaleon,2325.851563f,2799.534668f,133.084229f,6.038996f,kLocalSummonTimed,90000);++phase;phaseMs=500;break;
            case 5:talkBy(*path,0);++phase;phaseMs=6000;break;
            case 6:
                if(subphase==0){turnToPathaleon();++subphase;phaseMs=8000;}
                else{talk(2);subphase=0;++phase;phaseMs=8000;}
                break;
            case 7:
                if(subphase==0){talkBy(*path,1);++subphase;phaseMs=12000;}
                else if(subphase==1){talkBy(*path,2);++subphase;phaseMs=16000;}
                else{talkBy(*path,3);subphase=0;++phase;phaseMs=10000;}
                break;
            case 8:talk(3);talkBy(*a,1);++phase;phaseMs=4000;break;
            case 9:turnToEachOther();path->npcHidden=true;subphase=0;++phase;phaseMs=3000;break; // SetVisible(false)
            case 10:talk(4);g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|kQuest,0,1});reset();break;
            default:break;
        }
    }
};

// port 9037 boss_gloomrel EasternKingdoms/BlackrockMountain/BlackrockDepths/boss_tomb_of_seven.cpp
// Gloom'rel: the smelting menu's choice teaches Smelt Dark Iron (the character's Learn Smelt Dark
// Iron 14894: Spell::EffectLearnSpell of 14891); P15 the chalice menu's InstanceScript::DoRespawnGameObject(
// GetGuidData(DATA_GO_CHALICE), MINUTE * 5) shows the hidden Spectral Chalice 164869 (spawn guid 67871, the starter and
// ender of The Spectral Chalice 4083) at its spawn for 300 s (smartWorldObjectRespawn: once while it stands).
struct PortGloomrel : LocalCreatureAI {
    enum : uint32_t { kGossipContinueSmelt=1952, kGossipContinueChalice=1953, kSmeltDarkIron=14891, kChaliceSpawn=67871 };
    using LocalCreatureAI::LocalCreatureAI;
    void gossipSelect(uint64_t player,uint32_t menu,uint32_t option) override {
        if(option!=0)return;
        auto* p=playerUnit(player);if(!p)return;
        if(menu==kGossipContinueSmelt) {
            g.gossipClose(*p);
            if(g.content->recipe(kSmeltDarkIron)&&!std::binary_search(p->knownRecipes.begin(),p->knownRecipes.end(),kSmeltDarkIron)&&
               p->knownRecipes.size()<LocalGameplay::MaxRecipes)
                p->knownRecipes.insert(std::lower_bound(p->knownRecipes.begin(),p->knownRecipes.end(),kSmeltDarkIron),kSmeltDarkIron);
        } else if(menu==kGossipContinueChalice) {
            g.gossipClose(*p);
            if(self->instanceId)g.smartWorldObjectRespawn(self->mapId,self->instanceId,kChaliceSpawn,300,players());
        }
    }
};

// port 10902 npc_andorhal_tower EasternKingdoms/zone_western_plaguelands.cpp
// port 10903 npc_andorhal_tower EasternKingdoms/zone_western_plaguelands.cpp
// port 10904 npc_andorhal_tower EasternKingdoms/zone_western_plaguelands.cpp
// port 10905 npc_andorhal_tower EasternKingdoms/zone_western_plaguelands.cpp
// the Andorhal towers of All Along the Watchtowers: a character in sight while a Beacon Torch stands within
// 10 yd of the tower gains its credit (Player::KilledMonsterCredit); no combat movement.
struct PortAndorhalTower : LocalCreatureAI {
    enum : uint32_t { kBeaconTorch=176093 };
    using LocalCreatureAI::LocalCreatureAI;
    bool torchNear() {
        for(const auto& o:g.transientObjects)if(o.entry==kBeaconTorch&&o.mapId==me().mapId&&o.instanceId==me().instanceId&&
            distance2(o.x,o.y,o.z,me().x,me().y,me().z)<=10.f*10.f)return true;
        return false;
    }
    void moveInLineOfSight(uint64_t who) override {
        if(auto* p=playerUnit(who);p&&torchNear())g.npcKillCredit(*p,entry);
    }
    void updateAI(uint32_t) override {}
};

// port 9237 boss_warmaster_voone EasternKingdoms/BlackrockMountain/BlackrockSpire/boss_warmaster_voone.cpp
struct PortWarmasterVoone : LocalBossAI {
    enum : uint32_t { kThrash=3391, kSnapKick=15618, kCleave=15284, kUppercut=10966, kMortalStrike=16856, kPummel=15615, kThrowAxe=16075,
        evSnapKick=1, evCleave, evUppercut, evMortalStrike, evPummel, evThrowAxe, evThrash };
    enum : uint8_t { phaseThrasher=1, phaseBrawler, phaseWarmaster };
    enum : uint8_t { groupThrasher=1, groupBrawler, groupWarmaster };
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        events.setPhase(phaseBrawler);
        events.schedule(evThrash,3000,groupBrawler,phaseBrawler);
        events.schedule(evThrowAxe,1000,groupBrawler,phaseBrawler);
    }
    void damageTaken(uint64_t,uint32_t& damage) override { // overrides BossAI::DamageTaken
        if(healthBelowPctDamaged(65,damage)&&events.isInPhase(phaseBrawler)) {
            events.setPhase(phaseThrasher);events.cancelGroup(groupBrawler);
            events.schedule(evCleave,14000,groupThrasher,phaseThrasher);
            events.schedule(evMortalStrike,12000,groupThrasher,phaseThrasher);
        } else if(healthBelowPctDamaged(40,damage)&&events.isInPhase(phaseThrasher)) {
            events.setPhase(phaseWarmaster);events.cancelGroup(groupThrasher);
            events.schedule(evSnapKick,8000,groupWarmaster,phaseWarmaster);
            events.schedule(evUppercut,20000,groupWarmaster,phaseWarmaster);
            events.schedule(evPummel,32000,groupWarmaster,phaseWarmaster);
        }
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evSnapKick:doCastVictim(kSnapKick);events.repeat(6000);break;
            case evCleave:doCastVictim(kCleave);events.repeat(12000);break;
            case evUppercut:doCastVictim(kUppercut);events.repeat(14000);break;
            case evMortalStrike:doCastVictim(kMortalStrike);events.repeat(10000);break;
            case evPummel:doCastVictim(kPummel);events.repeat(16000);break;
            case evThrowAxe:doCastRandomTarget(kThrowAxe);events.repeat(8000);break;
            case evThrash:doCastSelf(kThrash);events.repeat(10000);break;
            default:break;
        }
    }
};

// port 9568 boss_overlord_wyrmthalak EasternKingdoms/BlackrockMountain/BlackrockSpire/boss_overlord_wyrmthalak.cpp
struct PortOverlordWyrmthalak : LocalBossAI {
    enum : uint32_t { kBlastWave=11130, kShout=23511, kCleave=20691, kKnockAway=20686,
        evBlastWave=1, evShout=2, evCleave=3, evKnockAway=4, kSpirestoneWarlord=9216, kSmolderthornBerserker=9268, kCallHelp=0 };
    bool summoned=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {_reset();summoned=false;}
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        events.schedule(evBlastWave,20000);events.schedule(evShout,2000);events.schedule(evCleave,6000);events.schedule(evKnockAway,12000);
    }
    void justDied(uint64_t) override {if(const auto* b=instanceBoss())setBossState(b->bossId,kLocalBossDone);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(!summoned&&healthBelowPct(51)) {
            talk(kCallHelp);
            if(const uint64_t target=selectTarget(Select::Random,0,100.f,true)) {
                if(auto* warlord=summon(kSpirestoneWarlord,-49.43f,-455.82f,77.82f,4.61f,kLocalSummonTimed,300000))attackStart(*warlord,target);
                if(auto* berserker=summon(kSmolderthornBerserker,-58.48f,-456.29f,77.82f,4.613f,kLocalSummonTimed,300000))attackStart(*berserker,target);
                summoned=true;
            }
        }
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evBlastWave:doCastVictim(kBlastWave);events.schedule(evBlastWave,20000);break;
                case evShout:doCastVictim(kShout);events.schedule(evShout,10000);break;
                case evCleave:doCastVictim(kCleave);events.schedule(evCleave,7000);break;
                case evKnockAway:doCastVictim(kKnockAway);events.schedule(evKnockAway,14000);break;
                default:break;
            }
        }
        doMeleeAttackIfReady();
    }
};

// port 9736 boss_quartermaster_zigris EasternKingdoms/BlackrockMountain/BlackrockSpire/boss_quartermaster_zigris.cpp
struct PortQuartermasterZigris : LocalBossAI {
    enum : uint32_t { kShoot=16496, kStunBomb=16497, kHealingPotion=15504, kHookedNet=15609, evStunBomb=1, evHookedNet, evShoot };
    bool hasDrunkPotion=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {_reset();setCombatMovement(false);hasDrunkPotion=false;}
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        events.schedule(evStunBomb,16000);events.schedule(evHookedNet,14000);events.schedule(evShoot,1000);
    }
    void damageTaken(uint64_t,uint32_t& damage) override { // overrides BossAI::DamageTaken
        if(!hasDrunkPotion&&healthBelowPctDamaged(50,damage)){hasDrunkPotion=true;castSpell(guid,kHealingPotion,true);}
    }
    void justDied(uint64_t) override {_justDied();}
    void spellHitTarget(uint64_t,uint32_t spell) override {
        if((spell==kStunBomb||spell==kHookedNet)&&withinMeleeRange(victim())) {
            // GetNearPoint(victim, x, y, z, victim bounding radius, 10, GetAngle(victim))
            float r=kLocalDefaultCombatReach;if(auto* m=creatureUnit(victim()))r=localCreatureBoundingRadius(g.content->npc(m->entry));
            const float a=angleTo(victim());
            movePoint(0,me().x+(r+10.f)*std::cos(a),me().y+(r+10.f)*std::sin(a),me().z);
        }
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evStunBomb:doCastVictim(kStunBomb);events.schedule(evStunBomb,14000);break;
                case evHookedNet:
                    if(withinMeleeRange(victim())){doCastVictim(kHookedNet);events.repeat(16000);}
                    else events.repeat(3000);
                    break;
                case evShoot:
                    if(!withinMeleeRange(victim())&&withinLOS(victim())){doCastVictim(kShoot);g.npcMoveIdle(me());setCombatMovement(false);}
                    else if(!withinLOS(victim())){setCombatMovement(true);moveChase();}
                    events.repeat(2000);
                    break;
                default:break;
            }
            if(casting())return;
        }
        doMeleeAttackIfReady();
    }
};

// port 10220 boss_halycon EasternKingdoms/BlackrockMountain/BlackrockSpire/boss_halycon.cpp
struct PortHalycon : LocalBossAI {
    enum : uint32_t { kRend=13738, kThrash=3391, kEmoteDeath=0, evRend=1, evThrash=2, kGizrul=10268 };
    using LocalBossAI::LocalBossAI;
    void reset() override {_reset();}
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        events.schedule(evRend,urand(17000,20000));events.schedule(evThrash,urand(10000,12000));
    }
    void justDied(uint64_t) override {
        _justDied();
        summon(kGizrul,-167.9561f,-411.7844f,76.23057f,1.53589f,kLocalSummonTimedOutOfCombat,300000);
        talk(kEmoteDeath);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evRend:doCastVictim(kRend);events.schedule(evRend,urand(8000,10000));break;
                case evThrash:doCast(guid,kThrash);break;
                default:break;
            }
        }
        doMeleeAttackIfReady();
    }
};

// port 9033 boss_general_angerforge EasternKingdoms/BlackrockMountain/BlackrockDepths/boss_general_angerforge.cpp
struct PortGeneralAngerforge : LocalCreatureAI {
    enum : uint32_t { kMightyBlow=14099, kHamstring=9080, kCleave=20691, kAnvilrageReservist=8901, kAnvilrageMedic=8894 };
    uint32_t mightyBlowTimer=0,hamStringTimer=0,cleaveTimer=0,addsTimer=0;bool medics=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {mightyBlowTimer=8000;hamStringTimer=12000;cleaveTimer=16000;addsTimer=0;medics=false;}
    int32_t irand(int32_t lo,int32_t hi){return lo+int32_t(g.meleeRoll(uint32_t(hi-lo)));}
    void summonAdd(uint32_t entry_,int32_t spread,uint64_t target) {
        if(auto* add=doSpawnCreature(entry_,float(irand(-spread,spread)),float(irand(-spread,spread)),0,0,kLocalSummonTimedOrCorpse,120000))attackStart(*add,target);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(mightyBlowTimer<=diff){doCastVictim(kMightyBlow);mightyBlowTimer=18000;}else mightyBlowTimer-=diff;
        if(hamStringTimer<=diff){doCastVictim(kHamstring);hamStringTimer=15000;}else hamStringTimer-=diff;
        if(cleaveTimer<=diff){doCastVictim(kCleave);cleaveTimer=9000;}else cleaveTimer-=diff;
        if(healthBelowPct(21)) {
            if(addsTimer<=diff) {
                // summon 3 Adds every 25s
                summonAdd(kAnvilrageReservist,14,victim());summonAdd(kAnvilrageReservist,14,victim());summonAdd(kAnvilrageReservist,14,victim());
                addsTimer=25000;
            } else addsTimer-=diff;
        }
        if(!medics&&healthBelowPct(21)){summonAdd(kAnvilrageMedic,9,victim());summonAdd(kAnvilrageMedic,9,victim());medics=true;}
        doMeleeAttackIfReady();
    }
};

// port 9502 npc_phalanx EasternKingdoms/BlackrockMountain/BlackrockDepths/blackrock_depths.cpp
struct PortPhalanx : LocalCreatureAI {
    enum : uint32_t { kThunderclap=8732, kFireballVolley=22425, kMightyBlow=14099 };
    uint32_t thunderClapTimer=0,fireballVolleyTimer=0,mightyBlowTimer=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {thunderClapTimer=12000;fireballVolleyTimer=0;mightyBlowTimer=15000;}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(thunderClapTimer<=diff){doCastVictim(kThunderclap);thunderClapTimer=10000;}else thunderClapTimer-=diff;
        if(healthBelowPct(51)) {
            if(fireballVolleyTimer<=diff){doCastVictim(kFireballVolley);fireballVolleyTimer=15000;}else fireballVolleyTimer-=diff;
        }
        if(mightyBlowTimer<=diff){doCastVictim(kMightyBlow);mightyBlowTimer=10000;}else mightyBlowTimer-=diff;
        doMeleeAttackIfReady();
    }
};

// port 12259 boss_gehennas EasternKingdoms/BlackrockMountain/MoltenCore/boss_gehennas.cpp
struct PortGehennas : LocalBossAI {
    enum : uint32_t { kCurse=19716, kRainOfFire=19717, kShadowBoltRandom=19728, kShadowBoltVictim=19729, evCurse=1, evRainOfFire, evShadowBolt };
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        events.schedule(evCurse,urand(6000,9000));events.schedule(evRainOfFire,10000);events.schedule(evShadowBolt,urand(3000,5000));
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evCurse:doCastVictim(kCurse);events.repeat(urand(25000,30000));break;
            case evRainOfFire:
                if(const uint64_t t=selectTarget(Select::Random,0,0.f,true))doCast(t,kRainOfFire,true);
                events.repeat(6000);break;
            case evShadowBolt:
                if(urand(0,1)) {
                    if(const uint64_t t=selectTarget(Select::Random,0,0.f,true,false))doCast(t,kShadowBoltRandom);
                    else doCastVictim(kShadowBoltVictim);
                } else doCastVictim(kShadowBoltVictim);
                events.repeat(5000);break;
            default:break;
        }
    }
};

// port 12098 boss_sulfuron EasternKingdoms/BlackrockMountain/MoltenCore/boss_sulfuron_harbinger.cpp
struct PortSulfuron : LocalBossAI {
    enum : uint32_t { kDemoralizingShout=19778, kInspire=19779, kKnockdown=19780, kFlamespear=19781,
        evDemoralizingShout=1, evInspire, evKnockdown, evFlamespear };
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        events.schedule(evDemoralizingShout,urand(6000,20000));events.schedule(evInspire,urand(7000,10000));
        events.schedule(evKnockdown,6000);events.schedule(evFlamespear,2000);
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evDemoralizingShout:doCastVictim(kDemoralizingShout);events.repeat(urand(12000,18000));break;
            case evInspire:{
                const auto healers=doFindFriendlyMissingBuff(45.f,kInspire);
                if(!healers.empty())doCast(healers[g.meleeRoll(uint32_t(healers.size()-1))]->guid,kInspire);
                doCastSelf(kInspire);
                events.repeat(urand(13000,20000));break;}
            case evKnockdown:doCastVictim(kKnockdown);events.repeat(urand(10000,20000));break;
            case evFlamespear:doCastRandomTarget(kFlamespear);events.repeat(urand(12000,16000));break;
            default:break;
        }
    }
};

// port 11662 npc_flamewaker_priest EasternKingdoms/BlackrockMountain/MoltenCore/boss_sulfuron_harbinger.cpp
struct PortFlamewakerPriest : LocalCreatureAI {
    enum : uint32_t { kDarkMending=19775, kShadowWordPain=19776, kDarkStrike=19777, kImmolate=20294,
        evDarkMending=5, evShadowWordPain, evDarkStrike, evImmolate };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reset();}
    void justDied(uint64_t) override {events.reset();}
    void justEngagedWith(uint64_t) override {
        events.schedule(evDarkStrike,urand(4000,7000));events.schedule(evDarkMending,urand(15000,30000));
        events.schedule(evShadowWordPain,urand(2000,4000));events.schedule(evImmolate,urand(3500,6000));
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evDarkStrike:doCastVictim(kDarkStrike);events.repeat(urand(4000,7000));break;
                case evDarkMending:
                    if(auto* t=doSelectLowestHpFriendly(60.f,1);t&&t->guid!=guid)doCast(t->guid,kDarkMending);
                    events.repeat(urand(15000,20000));break;
                case evShadowWordPain:
                    if(const uint64_t t=selectTarget(Select::Random,0,0.f,true,true,-int32_t(kShadowWordPain)))doCast(t,kShadowWordPain);
                    events.repeat(urand(2500,5000));break;
                case evImmolate:
                    if(const uint64_t t=selectTarget(Select::Random,0,0.f,true,true,-int32_t(kImmolate)))doCast(t,kImmolate);
                    events.repeat(urand(5000,7000));break;
                default:break;
            }
            if(casting())return;
        }
        doMeleeAttackIfReady();
    }
};

// port 18441 npc_stolen_soul Outland/Auchindoun/AuchenaiCrypts/boss_exarch_maladaar.cpp
// the soul of a character Exarch Maladaar's Stolen Soul hit (SetGUID, DoAction(class)): 1 s after its reset its
// class's spell at the victim on repeat (warrior Mortal Strike 6 s, paladin Hammer of Justice 6 s, rogue Hemorrhage 10 s,
// priest Mind Flay 5 s, shaman Frost Shock 8 s, mage Fireball 5 s, warlock Curse of Agony 20 s, druid Moonfire 10 s,
// death knight Plague Strike 6 s); its death takes Stolen Soul off its character. The hunter's Freezing Trap (37368,
// an object the realm does not place) is left out: a hunter's soul fights in melee.
struct PortStolenSoul : LocalCreatureAI {
    enum : uint32_t { kStolenSoul=32346 };
    uint8_t myClass=1;uint64_t target=0;
    using LocalCreatureAI::LocalCreatureAI;
    static uint32_t classSpell(uint8_t cls,uint32_t& repeatMs) {
        switch(cls){case 1:repeatMs=6000;return 37335;case 2:repeatMs=6000;return 37369;case 4:repeatMs=10000;return 37331;case 5:repeatMs=5000;return 37330;
            case 7:repeatMs=8000;return 37332;case 8:repeatMs=5000;return 37329;case 9:repeatMs=20000;return 37334;case 11:repeatMs=10000;return 37328;
            case 6:repeatMs=6000;return 58839;default:repeatMs=0;return 0;}
    }
    void reset() override {
        myClass=1;scheduler.cancelAll();
        scheduler.schedule(1000,[this](LocalTaskContext&){
            uint32_t repeatMs=0;const uint32_t spell=classSpell(myClass,repeatMs);if(!spell)return;
            scheduler.schedule(0,[this,spell,repeatMs](LocalTaskContext& c){doCastVictim(spell);c.repeat(repeatMs);});
        });
    }
    void setTarget(uint64_t t,uint8_t cls){target=t;myClass=cls;}
    void updateAI(uint32_t diff) override {if(!updateVictim())return;scheduler.update(diff);doMeleeAttackIfReady();}
    void justDied(uint64_t) override {
        std::erase_if(g.npcPeriodic,[&](const auto& a){const bool gone=a.target==target&&a.spell==kStolenSoul;
            if(gone){g.npcControlEnded(a,playerUnit(target));g.npcAuraRemoved(a);}return gone;});
    }
};

// port 18373 boss_exarch_maladaar Outland/Auchindoun/AuchenaiCrypts/boss_exarch_maladaar.cpp
// the intro within 150 yd, Summon Avatar at 25 % health (line 1), Soul Scream (15 s, then 15-25 s), Ribbon of
// Souls at a random target (5 s, then 10-20 s), Stolen Soul (25 s, then 25-30 s: line 3, the cast at a random target and
// a Stolen Soul at the boss, TEMPSUMMON_TIMED_DESPAWN_OUT_OF_COMBAT 10 s, attacking it), the death's
// D'ore (TEMPSUMMON_TIMED_DESPAWN 10 min, the quest giver of the crypts' chain). JustSummoned registers nothing (the
// Avatar and D'ore stay). The soul keeps its own model (a character's display is the client's race/gender model, which a
// creature cannot take here).
struct PortExarchMaladaar : LocalBossAI {
    enum : uint32_t { kSayIntro=0, kSaySummon=1, kSayAggro=2, kSayRoar=3, kSaySlay=4, kSayDeath=5,
        kRibbonOfSouls=32422, kSoulScream=32421, kStolenSoul=32346, kStolenSoulVisual=32395, kSummonAvatar=32424,
        kStolenSoulEntry=18441, kDore=19412 };
    bool talked=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        _reset();
        scheduleHealthCheck({25},[this]{talk(kSaySummon);scheduler.schedule(100,[this](LocalTaskContext&){doCastSelf(kSummonAvatar);});});
    }
    void moveInLineOfSight(uint64_t who) override {
        if(!talked&&playerUnit(who)&&withinDist(who,150.f)){talked=true;talk(kSayIntro);}
        LocalBossAI::moveInLineOfSight(who);
    }
    void justSummoned(LocalRealmNpc&) override {}
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        talk(kSayAggro);
        scheduler.schedule(15000,[this](LocalTaskContext& c){doCastSelf(kSoulScream);c.repeat(15000,25000);})
            .schedule(5000,[this](LocalTaskContext& c){doCastRandomTarget(kRibbonOfSouls);c.repeat(10000,20000);})
            .schedule(25000,[this](LocalTaskContext& c){
                if(const uint64_t target=selectTarget(Select::Random,0,100.f,true)) {
                    talk(kSayRoar);doCast(target,kStolenSoul);
                    const float reach=ownReach();
                    if(auto* soul=summon(kStolenSoulEntry,self->x+std::cos(self->orientation)*reach,self->y+std::sin(self->orientation)*reach,self->z,
                                         self->orientation,kLocalSummonTimedOutOfCombat,10000)) {
                        castSpellBy(*soul,soul->guid,kStolenSoulVisual);
                        if(auto* ai=g.ensureCreatureAI(*soul,players());ai&&ai->entry==kStolenSoulEntry)
                            if(auto* p=playerUnit(target))static_cast<PortStolenSoul*>(ai)->setTarget(target,p->classId);
                        attackStart(*soul,target);
                    }
                }
                c.repeat(25000,30000);
            });
    }
    void killedUnit(uint64_t victim_) override {if(playerUnit(victim_)&&urand(0,1))talk(kSaySlay);}
    void justDied(uint64_t) override {
        talk(kSayDeath);
        const float reach=ownReach();
        summon(kDore,self->x+std::cos(self->orientation)*reach,self->y+std::sin(self->orientation)*reach,self->z,self->orientation,kLocalSummonTimed,600000);
        _justDied();
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        scheduler.update(diff);
        if(casting())return;
        doMeleeAttackIfReady();
    }
};

// port 17941 boss_mennu_the_betrayer Outland/CoilfangReservoir/SlavePens/boss_mennu_the_betrayer.cpp
struct PortMennuTheBetrayer : LocalBossAI {
    enum : uint32_t { kLightningBolt=35010, kHealingWard=34980, kEarthgrabTotem=31981, kStoneskinTotem=31985, kNovaTotem=31991,
        kSayAggro=1, kSayKill=2, kSayJustDied=3 };
    using LocalBossAI::LocalBossAI;
    void reset() override {
        _reset();
        scheduleHealthCheck({60},[this]{doCastSelf(kHealingWard);});
    }
    void justSummoned(LocalRealmNpc& s) override {g.npcMoveIdle(s);} // summon->GetMotionMaster()->Clear()
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        talk(kSayAggro);
        scheduler.schedule(5000,8000,[this](LocalTaskContext& c){doCastVictim(kLightningBolt);c.repeat(7000,10000);})
            .schedule(20000,[this](LocalTaskContext& c){doCastSelf(kNovaTotem);c.repeat(26000);})
            .schedule(19200,[this](LocalTaskContext& c){doCastSelf(kEarthgrabTotem);c.repeat(26000);})
            .schedule(18000,[this](LocalTaskContext& c){doCastSelf(kStoneskinTotem);c.repeat(26000);});
    }
    void justDied(uint64_t) override {_justDied();talk(kSayJustDied);}
    void killedUnit(uint64_t) override {talk(kSayKill);}
};

// port 17978 boss_thorngrin_the_tender Outland/TempestKeep/botanica/boss_thorngrin_the_tender.cpp
struct PortThorngrinTheTender : LocalBossAI {
    enum : uint32_t { kSayAggro=0, kSay20Percent=1, kSayKill=2, kSayCastSacrifice=3, kSay50Percent=4, kSayCastHellfire=5, kSayDeath=6,
        kEmoteEnrage=7, kSayIntro=8, kSacrifice=34661, kHellfire=34659, kEnrage=34670 };
    bool intro=false;
    PortThorngrinTheTender(Impl& owner,LocalRealmNpc& n):LocalBossAI(owner,n){n.npcSightDistance=100;} // m_SightDistance = 100
    void reset() override {
        _reset();
        scheduleHealthCheck({20},[this]{talk(kSay20Percent);});
        scheduleHealthCheck({50},[this]{talk(kSay50Percent);});
    }
    void moveInLineOfSight(uint64_t who) override {
        if(!intro&&playerUnit(who)){intro=true;talk(kSayIntro);}
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        talk(kSayAggro);
        scheduler.schedule(6000,[this](LocalTaskContext& c){
            if(doCastRandomTarget(kSacrifice,0,0.f,true,false,false))talk(kSayCastSacrifice);
            c.repeat(30000);
        }).schedule(18000,[this](LocalTaskContext& c){
            if(urand(0,99)<50)talk(kSayCastHellfire);
            doCastAOE(kHellfire);
            c.repeat(22000);
        }).schedule(15000,[this](LocalTaskContext& c){
            talk(kEmoteEnrage);doCastSelf(kEnrage);
            c.repeat(30000);
        });
    }
    void killedUnit(uint64_t victim_) override {if(playerUnit(victim_))talk(kSayKill);}
    void justDied(uint64_t) override {_justDied();talk(kSayDeath);}
};

// port 17377 boss_kelidan_the_breaker Outland/HellfireCitadel/BloodFurnace/boss_kelidan_the_breaker.cpp
struct PortKelidanTheBreaker : LocalBossAI {
    enum : uint32_t { kSayWake=0, kSayAddAggro=1, kSayKill=2, kSayNova=3, kSayDie=4,
        kCorruption=30938, kEvocation=30935, kFireNova=33132, kShadowBoltVolley=28599, kBurningNova=30940,
        kShadowmoonChanneler=17653, kActionChannelerDied=1, kActionChannelerAggro=2 };
    using LocalBossAI::LocalBossAI;
    void reset() override {
        _reset();
        applyImmunities(true);
        setReactState(0);
        setUnitFlag(0x02000000u,true); // UNIT_FLAG_NOT_SELECTABLE
        doCastSelf(kEvocation);
    }
    void justEngagedWith(uint64_t) override {
        talk(kSayWake);
        _justEngagedWith();
        interruptNonMeleeSpells();
        scheduler.schedule(1000,[this](LocalTaskContext& c){doCastAOE(kShadowBoltVolley);c.repeat(8000,13000);})
            .schedule(5000,[this](LocalTaskContext& c){doCastAOE(kCorruption);c.repeat(30000,50000);})
            .schedule(15000,[this](LocalTaskContext& c){
                talk(kSayNova);
                applyImmunities(false);
                addAura(kBurningNova,guid);
                applyImmunities(true);
                if(isHeroic())doCastAOE(37370); // 4.1707 IsHeroic(): Vortex 37370
                scheduler.delayGroup(0,6000);
                scheduler.schedule(5000,[this](LocalTaskContext&){doCastSelf(kFireNova,true);});
                c.repeat(25000,32000);
            });
    }
    void killedUnit(uint64_t) override {if(urand(0,1))talk(kSayKill);}
    void doAction(int32_t param) override {
        if(param==kActionChannelerDied) {
            if(!findNearestCreature(kShadowmoonChanneler,100.f)) {
                setUnitFlag(0x02000000u,false);
                setReactState(2);
                setInCombatWithZone();
            }
        } else if(param==kActionChannelerAggro)talk(kSayAddAggro);
    }
    void justDied(uint64_t) override {talk(kSayDie);_justDied();}
    void applyImmunities(bool apply) {
        // CHARM, DISORIENTED, DISTRACT, FEAR, ROOT, SILENCE, SLEEP, SNARE, STUN,
        // FREEZE, KNOCKOUT, POLYMORPH, BANISH, SHACKLE, TURN, HORROR, DAZE, SAPPED
        for(const uint32_t mechanic:{1u,2u,4u,5u,7u,9u,10u,11u,12u,13u,14u,17u,18u,20u,23u,24u,27u,30u})applyMechanicImmunity(mechanic,apply);
    }
};

// port 17797 boss_hydromancer_thespia Outland/CoilfangReservoir/SteamVault/boss_hydromancer_thespia.cpp
struct PortHydromancerThespia : LocalBossAI {
    enum : uint32_t { kSayAggro=1, kSaySlay=2, kSayDead=3, kSaySpell=4, kLightningCloud=25033, kLungBurst=31481, kEnvelopingWinds=31718 };
    using LocalBossAI::LocalBossAI;
    void justDied(uint64_t) override {
        _justDied();
        talk(kSayDead);
        if(const auto* b=instanceBoss())doForAllMinions(b->bossId,[this](LocalRealmNpc& m){despawnOrUnsummon(m);});
    }
    void killedUnit(uint64_t victim_) override {if(playerUnit(victim_))talk(kSaySlay);}
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);
        _justEngagedWith();
        scheduler.schedule(9800,[this](LocalTaskContext& c){talk(kSaySpell);doCastRandomTarget(kLightningCloud);c.repeat(12100,14500);})
            .schedule(13300,[this](LocalTaskContext& c){doCastRandomTarget(kLungBurst);c.repeat(21800,25400);})
            .schedule(14500,[this](LocalTaskContext& c){doCastRandomTarget(kEnvelopingWinds);c.repeat(30000,40000);});
    }
};

// port 17975 boss_high_botanist_freywinn Outland/TempestKeep/botanica/boss_high_botanist_freywinn.cpp
struct PortHighBotanistFreywinn : LocalBossAI {
    enum : uint32_t { kSayAggro=0, kSayKill=1, kSayTree=2, kSaySummon=3, kSayDeath=4, kSayOocRandom=5,
        kTranquility=34550, kTreeForm=34551, kSummonFrayer=34557, kPlantWhite=34759, kPlantGreen=34761, kPlantBlue=34762, kPlantRed=34763,
        kFrayer=19953 };
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t) override {
        scheduler.clearValidator();
        _justEngagedWith();
        talk(kSayAggro);
        scheduler.schedule(6000,[this](LocalTaskContext& c){
            if(urand(0,99)<20)talk(kSayOocRandom);
            static constexpr uint32_t plants[4]={kPlantWhite,kPlantGreen,kPlantBlue,kPlantRed};
            doCastAOE(plants[urand(0,3)]);
            c.repeat();
        }).schedule(30000,[this](LocalTaskContext& c){
            scheduler.cancelAll();
            talk(kSayTree);
            removeAllAuras();
            holdChase(true); // MoveIdle, Clear(false)
            doCastSelf(kSummonFrayer,true);
            doCastSelf(kTranquility,true);
            doCastSelf(kTreeForm,true);
            scheduler.schedule(45000,[this](LocalTaskContext&){resumeEncounter();});
            c.repeat(75000);
        });
    }
    void resumeEncounter() {
        holdChase(false); // MoveChase(victim)
        removeAurasDueToSpell(kTreeForm);
        interruptNonMeleeSpells();
    }
    void killedUnit(uint64_t victim_) override {if(playerUnit(victim_))talk(kSayKill);}
    void justDied(uint64_t) override {talk(kSayDeath);_justDied();}
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {
        std::erase(summons,s.guid); // summons.Despawn(summon)
        if(!summonsHaveEntry(kFrayer))resumeEncounter();
    }
};

// port 29304 boss_slad_ran Northrend/Gundrak/boss_slad_ran.cpp
struct PortSladRan : LocalBossAI {
    enum : uint32_t { kPoisonNova=55081, kPowerfullBite=48287, kVenomBolt=54970,
        kSayAggro=0, kSaySlay=1, kSayDeath=2, kSaySummonSnakes=3, kSaySummonConstrictors=4, kEmoteNova=5, kEmoteAltar=6,
        kViper=29680, kConstrictor=29713, kMaxViper=2, kMaxConstrictor=3, kMaxSummons=5 };
    static constexpr float kSpawnLoc[5][4]={
        {1783.81f,646.637f,133.948f,3.71755f},{1775.03f,606.586f,134.165f,1.43117f},{1765.66f,646.542f,134.02f,5.11381f},
        {1717.39f,630.041f,129.282f,5.96903f},{1716.76f,635.159f,129.282f,0.191986f}};
    bool achievement=true;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        _reset(); // BossAI::Reset
        achievement=true;
        scheduleHealthCheck({90},[this]{
            talk(kSaySummonSnakes);
            scheduleTimedEvent(0,1000,[this]{
                for(uint32_t i=kMaxConstrictor;i<kMaxSummons;++i)summon(kViper,kSpawnLoc[i][0],kSpawnLoc[i][1],kSpawnLoc[i][2],kSpawnLoc[i][3],kLocalSummonCorpseTimed,20000);
            },8000);
        });
        // DUNGEON_MODE(50, 75) (4.1637 the heroic 75 %).
        scheduleHealthCheck({dungeonMode(50u,75u)},[this]{
            talk(kSaySummonConstrictors);
            scheduleTimedEvent(0,1000,[this]{
                for(uint32_t i=0;i<kMaxConstrictor;++i)summon(kConstrictor,kSpawnLoc[i][0],kSpawnLoc[i][1],kSpawnLoc[i][2],kSpawnLoc[i][3],kLocalSummonCorpseTimed,20000);
            },3000,5000);
        });
    }
    uint32_t getData(uint32_t data) override {return data==entry?uint32_t(achievement):0u;}
    void setData(uint32_t data,uint32_t) override {if(data==entry)achievement=false;}
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);
        _justEngagedWith(); // BossAI::JustEngagedWith
        scheduleTimedEvent(16000,53000,[this]{talk(kEmoteNova);doCastAOE(kPoisonNova);},16000,53000);
        scheduleTimedEvent(0,3000,[this]{doCastVictim(kPowerfullBite);},10000);
        scheduleTimedEvent(0,15000,[this]{doCastRandomTarget(kVenomBolt,0,45.f,false);},10000);
    }
    void justDied(uint64_t) override {talk(kSayDeath);talk(kEmoteAltar);_justDied();}
    void killedUnit(uint64_t) override {talk(kSaySlay);}
};

// port 9156 boss_ambassador_flamelash EasternKingdoms/BlackrockMountain/BlackrockDepths/boss_ambassador_flamelash.cpp
struct PortAmbassadorFlamelash : LocalBossAI {
    enum : uint32_t { kFireblast=13342, kAggroText=0, evSpellFireblast=1, evSummonSpirits=2, evKillSpirit=3, kFireSpirit=9178 };
    static constexpr float kSummonPositions[7][4]={
        {1028.786987f,-224.787186f,-61.840500f,3.617599f},{1045.144775f,-241.108292f,-61.967422f,3.617599f},
        {1028.852905f,-257.484222f,-61.981380f,3.617599f},{1012.461060f,-273.803406f,-61.994171f,3.617599f},
        {995.503052f,-257.563751f,-62.013153f,3.617599f},{979.358704f,-240.535309f,-61.983044f,3.617599f},
        {1012.252747f,-206.696487f,-61.980618f,3.617599f}};
    static constexpr uint32_t kDwarfRunes[7]={170578,170579,170580,170581,170582,170583,170584};
    std::vector<int> validPosition;
    bool foundValidPosition=false;
    using LocalBossAI::LocalBossAI;
    void doAction(int32_t param) override {if(param==int32_t(evSummonSpirits))events.schedule(evSummonSpirits,urand(12000,14000));}
    void reset() override {_reset();turnRunes(false);foundValidPosition=false;validPosition.clear();}
    /// Active makes the runes burn, ready turns them off (GO_STATE_ACTIVE 0 / READY 1).
    void turnRunes(bool mode) {for(const auto rune:kDwarfRunes)setGoState(findNearestGameObject(rune,200.f),mode?0u:1u);}
    void justEngagedWith(uint64_t) override {
        events.schedule(evSpellFireblast,2000);
        // Spawn 7 Embers initially
        for(int i=0;i<4;++i)events.schedule(evSummonSpirits,4000);
        turnRunes(true);
        talk(kAggroText);
    }
    void justDied(uint64_t) override {_justDied();turnRunes(false);}
    int getValidRandomPosition() {
        foundValidPosition=false;
        int randomPosition=0;
        while(!foundValidPosition) {
            if(validPosition.size()==4)validPosition.clear();
            randomPosition=int(urand(0,6));
            if(validPosition.empty())foundValidPosition=true;
            if(!foundValidPosition) {
                for(const int pos:validPosition) {
                    if(pos!=randomPosition)foundValidPosition=true;
                    else{foundValidPosition=false;break;}
                }
            }
        }
        validPosition.push_back(randomPosition);
        return randomPosition;
    }
    void summonSpirits() {
        const auto& p=kSummonPositions[getValidRandomPosition()];
        summon(kFireSpirit,p[0],p[1],p[2],p[3],kLocalSummonCorpseTimed,60000);
        events.schedule(evSummonSpirits,urand(12000,14000));
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        switch(events.execute()) {
            case evSpellFireblast:doCastVictim(kFireblast);events.schedule(evSpellFireblast,7000);break;
            case evSummonSpirits:summonSpirits();break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// port 9178 npc_burning_spirit EasternKingdoms/BlackrockMountain/BlackrockDepths/boss_ambassador_flamelash.cpp
struct PortBurningSpirit : LocalCreatureAI {
    enum : uint32_t { kBurningSpirit=14744 };
    uint64_t flamelasherGuid=0;
    using LocalCreatureAI::LocalCreatureAI;
    void isSummonedBy(uint64_t summoner) override {
        if(!creatureUnit(summoner))return;
        flamelasherGuid=summoner;
        moveFollow(summoner,0.f,0.f);
    }
    void enterEvadeMode() override {if(creatureUnit(flamelasherGuid))moveFollow(flamelasherGuid,5.f,0.f);}
    void movementInform(uint32_t type,uint32_t) override {
        if(type!=kLocalMotionFollow)return;
        if(auto* flamelasher=creatureUnit(flamelasherGuid)) {
            castSpellBy(*flamelasher,flamelasher->guid,kBurningSpirit);
            g.npcKillSelf(me(),players()); // Unit::Kill(flamelasher, me)
        }
    }
};

// port 18105 boss_ghazan Outland/CoilfangReservoir/underbog/boss_ghazan.cpp
struct PortGhazan : LocalBossAI {
    enum : uint32_t { kAcidBreath=34268, kAcidSpit=34290, kTailSweep=34267, kEnrage=15716, kActionMoveToPlatform=1 };
    bool movedToPlatform=false,reachedPlatform=false; // InitializeAI
    uint32_t pendingRandomMs=0; // m_Events.AddEventAtOffset(.., 1ms)
    using LocalBossAI::LocalBossAI;
    void reset() override {
        _reset();
        if(!reachedPlatform)movedToPlatform=false;
        scheduleHealthCheck({20},[this]{doCastSelf(kEnrage);});
    }
    void justEngagedWith(uint64_t) override {
        scheduler.schedule(3000,[this](LocalTaskContext& c){doCastVictim(kAcidBreath);c.repeat(7000,9000);})
            .schedule(1000,[this](LocalTaskContext& c){doCastRandomTarget(kAcidSpit);c.repeat(7000,9000);})
            // DUNGEON_MODE(5900ms, 10s) (4.1637 the heroic 10 s).
            .schedule(dungeonMode(5900u,10000u),[this](LocalTaskContext& c){doCastVictim(kTailSweep);c.repeat(7000,9000);});
        _justEngagedWith();
    }
    void doAction(int32_t type) override {
        if(type==int32_t(kActionMoveToPlatform)&&!movedToPlatform) {
            movedToPlatform=true;
            moveWaypoint(me().spawnId*10+1,false);
        }
    }
    void movementInform(uint32_t type,uint32_t pointId) override {
        if(!movedToPlatform||type!=kLocalMotionWaypoint||pointId!=20)return;
        reachedPlatform=true;
        setHomeHere();
        pendingRandomMs=1;
    }
    void justReachedHome() override {if(reachedPlatform)moveRandom(12.f);}
    void preUpdate(uint32_t diff) override {
        LocalBossAI::preUpdate(diff);
        if(pendingRandomMs){if(pendingRandomMs>diff){pendingRandomMs-=diff;}else{pendingRandomMs=0;stopMoving();moveRandom(12.f);}}
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        scheduler.update(diff);
        doMeleeAttackIfReady();
    }
};

/// The factory (CreatureScript::GetAI by ScriptName) for the ports above.
// port 9938 boss_magmus EasternKingdoms/BlackrockMountain/BlackrockDepths/boss_magmus.cpp
struct PortMagmus : LocalBossAI {
    // TYPE_IRON_HALL (blackrock_depths.h): the BossAI id and the instance data type.
    enum : uint32_t { kFieryBurst=15668, kWarStomp=15593, kTypeIronHall=6 };
    using LocalBossAI::LocalBossAI;
    void reset() override {
        _reset();
        setInstanceData(kTypeIronHall,kLocalBossNotStarted);
    }
    void justEngagedWith(uint64_t) override {
        setInstanceData(kTypeIronHall,kLocalBossInProgress);
        _justEngagedWith();
        events.schedule(kWarStomp,urand(8000,12000));
        events.schedule(kFieryBurst,urand(4000,8000));
    }
    void updateAI(uint32_t diff) override {
        //Return since we have no target
        if(!updateVictim())return;
        events.update(diff);
        while(const uint32_t eventId=events.execute()) {
            switch(eventId) {
                case kWarStomp:doCastVictim(kWarStomp);events.schedule(kWarStomp,urand(8000,12000));break;
                case kFieryBurst:doCastVictim(kFieryBurst);events.schedule(kFieryBurst,urand(4000,8000));break;
                default:break;
            }
        }
        doMeleeAttackIfReady();
    }
};

// port 8982 brd_ironhand_guardian EasternKingdoms/BlackrockMountain/BlackrockDepths/blackrock_depths.cpp
struct PortIronhandGuardian : LocalCreatureAI {
    enum : uint32_t { kGoutOfFlames=15529, kGroups=3, kFlamesTimer=16000, kFlamesTimerRand=3000 };
    bool flamesEnabled=false;
    using LocalCreatureAI::LocalCreatureAI;
    void setData(uint32_t id,uint32_t value) override {
        if(id==0&&(value==0||value==1)) {
            flamesEnabled=value!=0;
            events.schedule(kGoutOfFlames,urand(1,kGroups)*kFlamesTimer/kGroups);
        }
    }
    void updateAI(uint32_t diff) override {
        events.update(diff);
        if(!flamesEnabled)return;
        if(casting())return;
        while(const uint32_t eventId=events.execute()) {
            if(eventId!=kGoutOfFlames)continue;
            // UnitAI::DoCast(spell): AISpellInfo gives a caster-target aura the caster.
            doCastSelf(kGoutOfFlames);
            events.reschedule(kGoutOfFlames,urand(kFlamesTimer-kFlamesTimerRand,kFlamesTimer+kFlamesTimerRand));
        }
    }
};

// port 9019 boss_emperor_dagran_thaurissan EasternKingdoms/BlackrockMountain/BlackrockDepths/boss_emperor_dagran_thaurissan.cpp
struct PortEmperorDagranThaurissan : LocalBossAI {
    enum : uint32_t { kYellSenatorsAlive=0, kYellSenatorsDead=1, kSayTaunt=2, kHandOfThaurissan=17492, kAvatarOfFlame=15636,
                      kDataPercentDeadSenators=0, kMoira=8929 };
    static constexpr uint8_t kSenatorYells[5]={3,4,5,6,7}; // IDs in creature_text database
    static constexpr float kVisibleRange=166.f;            // VISIBLE_RANGE
    uint32_t hasYelled=0;
    using LocalBossAI::LocalBossAI;
    // Reset stays BossAI's; JustEngagedWith and JustDied replace it without
    // calling _JustEngagedWith / _JustDied (no combat pulse, no boss state).
    void justEngagedWith(uint64_t) override {
        if(hasYelled!=5)talk(kYellSenatorsAlive);
        else talk(kYellSenatorsDead);
        me().smartCallForHelpRange=kVisibleRange; // Creature::CallForHelp(VISIBLE_RANGE)
        events.schedule(kHandOfThaurissan,urand(4000,7000));
        events.schedule(kAvatarOfFlame,urand(10000,12000));
    }
    void killedUnit(uint64_t) override {talk(kSayTaunt);}
    void setData(uint32_t type,uint32_t data) override {
        if(type==kDataPercentDeadSenators) {
            if(data>=20*(hasYelled+1)) { // map the 5 yells to %. Yell after 20,40,60,80,100%
                if(hasYelled<5)
                    if(!me().dead)talk(kSenatorYells[hasYelled]);
                ++hasYelled;
            }
        }
    }
    void justDied(uint64_t) override {
        // instance->GetGuidData(DATA_MOIRA): the Moira the instance tracks.
        if(auto* moira=g.instanceCreature(me().mapId,me().instanceId,kMoira)) {
            moira->smartEvadeRequested=true;                  // Moira->AI()->EnterEvadeMode()
            if(auto* ai=g.bindAI(*moira,players())){ai->talk(0);ai->setFaction(35);} // FACTION_FRIENDLY
            else moira->npcFactionOverride=35;
        }
    }
    void updateAI(uint32_t diff) override {
        //Return since we have no target
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t eventId=events.execute()) {
            switch(eventId) {
                case kHandOfThaurissan:
                    // UnitAI::DoCast(nullptr, ...) casts nothing.
                    if(const uint64_t target=selectTarget(Select::Random))doCast(target,kHandOfThaurissan);
                    events.schedule(kHandOfThaurissan,urand(4000,7000));
                    break;
                case kAvatarOfFlame:
                    doCastSelf(kAvatarOfFlame);
                    events.schedule(kAvatarOfFlame,urand(23000,27000));
                    break;
                default:break;
            }
        }
        doMeleeAttackIfReady();
    }
};

// port 8929 boss_moira_bronzebeard EasternKingdoms/BlackrockMountain/BlackrockDepths/boss_moira_bronzebeard.cpp
struct PortMoiraBronzebeard : LocalBossAI {
    enum : uint32_t { kHeal=15586, kRenew=8362, kMindBlast=15587, kShadowBolt=15537, kWordPain=15654,
                      kTimerHeal=12000, kTimerMindBlast=16000, kTimerRenew=12000, kTimerShadowBolt=16000, kTimerWordPain=12000, kEmperor=9019 };
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        events.schedule(kMindBlast,kTimerMindBlast/2);
        events.schedule(kHeal,kTimerHeal/2);
        events.schedule(kRenew,kTimerRenew/2);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t eventId=events.execute()) {
            switch(eventId) {
                case kMindBlast:doCastVictim(kMindBlast);events.schedule(kMindBlast,urand(kTimerMindBlast-2000,kTimerMindBlast+2000));break;
                case kHeal:castOnEmperorIfPossible(kHeal,kTimerHeal);break;
                case kRenew:castOnEmperorIfPossible(kRenew,kTimerRenew);break;
                default:break;
            }
        }
        doMeleeAttackIfReady();
    }
    void castOnEmperorIfPossible(uint32_t spell,uint32_t timer) {
        // instance->GetGuidData(DATA_EMPEROR)
        auto* emperor=g.instanceCreature(me().mapId,me().instanceId,kEmperor);
        if(emperor&&!emperor->dead&&emperor->health<uint64_t(emperor->maxHealth)*90/100)doCast(emperor->guid,spell);
        else if(healthBelowPct(90))doCastSelf(spell);
        events.schedule(spell,urand(timer-2000,timer+2000));
    }
};

// port 10076 boss_high_priestess_thaurissan EasternKingdoms/BlackrockMountain/BlackrockDepths/boss_moira_bronzebeard.cpp
struct PortHighPriestessThaurissan : PortMoiraBronzebeard {
    using PortMoiraBronzebeard::PortMoiraBronzebeard;
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        talk(0);
        events.schedule(kWordPain,kTimerWordPain/2);
        events.schedule(kHeal,kTimerHeal/2);
        events.schedule(kRenew,kTimerRenew/2);
        events.schedule(kShadowBolt,kTimerShadowBolt/2);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t eventId=events.execute()) {
            switch(eventId) {
                case kWordPain:doCastVictim(kWordPain);events.schedule(kWordPain,urand(kTimerWordPain-2000,kTimerWordPain+2000));break;
                case kHeal:castOnEmperorIfPossible(kHeal,kTimerHeal);break;
                case kRenew:castOnEmperorIfPossible(kRenew,kTimerRenew);break;
                case kShadowBolt:doCastVictim(kShadowBolt);events.schedule(kShadowBolt,urand(kTimerShadowBolt-2000,kTimerShadowBolt+2000));break;
                default:break;
            }
        }
        doMeleeAttackIfReady();
    }
};

// port 16028 boss_patchwerk Northrend/Naxxramas/boss_patchwerk.cpp
struct PortPatchwerk : LocalBossAI {
    enum : uint32_t { kSayAggro=0, kSaySlay=1, kSayDeath=2, kEmoteBerserk=3, kEmoteEnrage=4,
                      kHatefulStrike=41926, kFrenzy=28131, kBerserk=26662, kSlimeBolt=32309,
                      evHealthCheck=1, evHatefulStrike=2, evSlimeBolt=3, evBerserk=4 };
    using LocalBossAI::LocalBossAI;
    void reset() override {_reset();events.reset();}
    void killedUnit(uint64_t who) override {
        if(!playerUnit(who))return;
        if(!urand(0,3))talk(kSaySlay);
        naxxImmortalKill(who); // 4.1877 instance->StorePersistentData(PERSISTENT_DATA_IMMORTAL_FAIL, 1)
    }
    void justDied(uint64_t) override {_justDied();talk(kSayDeath);}
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        talk(kSayAggro);
        setInCombatWithZone();
        startTimedAchievement(10286); // 4.1895 DoStartTimedAchievement(EVENT, ACHIEV_TIMED_START_EVENT): Make Quick Werk of Him
        events.schedule(evHatefulStrike,1500);
        events.schedule(evBerserk,6*60*1000);
        events.schedule(evHealthCheck,1000);
    }
    /// SelectTargetList(RAID_MODE(1, 2), MaxThreat, 0, player != victim within
    /// 5 yd combat range), then Acore::HealthOrderPred(false): the most
    /// healthy of the top-threat melee players (one in 10-player mode).
    uint64_t hatefulStrikeTarget(uint64_t victim) {
        std::vector<std::pair<uint64_t,uint64_t>> list;
        for(const auto& e:me().threat) {
            if(!e.guid||e.guid==victim)continue;
            auto* p=playerUnit(e.guid);
            if(!p||p->dead||!p->health||p->mapId!=me().mapId||p->instanceId!=me().instanceId||!g.npcCanAttack(*p,me()))continue;
            if(!localWithinCombatRange(distance2(me().x,me().y,me().z,p->x,p->y,p->z),5.f,ownReach(),unitReach(p->guid)))continue;
            list.emplace_back(e.guid,e.amount);
        }
        std::stable_sort(list.begin(),list.end(),[](const auto& a,const auto& b){return a.second>b.second;});
        if(list.size()>raidMode<size_t>(1,2))list.resize(raidMode<size_t>(1,2)); // RAID_MODE(1, 2) (4.1637 two in the 25-player raid)
        if(list.empty())return victim;
        std::stable_sort(list.begin(),list.end(),[&](const auto& a,const auto& b){return playerUnit(a.first)->health>playerUnit(b.first)->health;});
        return list.front().first;
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evHatefulStrike: {
                const uint64_t victim=me().targetGuid;
                if(!victim){events.reschedule(evHatefulStrike,1000);break;}
                const uint64_t target=hatefulStrikeTarget(victim);
                castSpell(target,kHatefulStrike);
                if(auto* p=playerUnit(target))g.addThreat(me(),p->guid,500);
                events.repeat(1000);
                break;
            }
            case evBerserk:
                talk(kEmoteBerserk);
                castSpell(guid,kBerserk,true);
                events.schedule(evSlimeBolt,3000);
                break;
            case evSlimeBolt:
                castSpell(guid,kSlimeBolt);
                events.repeat(3000);
                break;
            case evHealthCheck:
                if(me().health*100<=uint64_t(me().maxHealth)*5) {
                    talk(kEmoteEnrage);
                    castSpell(guid,kFrenzy,true);
                    break;
                }
                events.repeat(1000);
                break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// port 16457 boss_maiden_of_virtue EasternKingdoms/Karazhan/boss_maiden_of_virtue.cpp
struct PortMaidenOfVirtue : LocalBossAI {
    enum : uint32_t { kSayAggro=0, kSaySlay=1, kSayRepentance=2, kSayDeath=3,
        kRepentance=29511, kHolyFire=29522, kHolyWrath=32445, kHolyGround=29523, kBerserk=26662 };
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        talk(kSayAggro);
        doCastAOE(kHolyGround,true);
        scheduler.schedule(25000,[this](LocalTaskContext& c){doCastAOE(kRepentance);talk(kSayRepentance);c.repeat(25000,35000);})
            .schedule(8000,[this](LocalTaskContext& c){doCastRandomTarget(kHolyFire,0,50.f);c.repeat(8000,18000);})
            .schedule(15000,[this](LocalTaskContext& c){doCastRandomTarget(kHolyWrath,0,80.f);c.repeat(20000,25000);})
            .schedule(600000,[this](LocalTaskContext&){doCastSelf(kBerserk,true);});
    }
    void killedUnit(uint64_t victim_) override {if(playerUnit(victim_))talk(kSaySlay);}
    void justDied(uint64_t) override {_justDied();talk(kSayDeath);}
};

// port 15510 boss_fankriss Kalimdor/TempleOfAhnQiraj/boss_fankriss.cpp
struct PortFankriss : LocalBossAI {
    enum : uint32_t { kMortalWound=25646, kEntangleRight=720, kEntangleCenter=731, kEntangleLeft=1121,
        kSummonWorm1=518, kSummonWorm2=25831, kSummonWorm3=25832, kVeknissHatchling=15962, kMaxHatchlingSpawn=4 };
    using LocalBossAI::LocalBossAI;
    // me->m_CombatDistance = 80.f: the reference's chase distance; the local
    // dungeon fight has no leash (3.02), so nothing to set.
    void reset() override {_reset();}
    void summonWorms() {
        // RandomResize of the three summon spells to urand(1, 3), each cast triggered.
        uint32_t spells[3]={kSummonWorm1,kSummonWorm2,kSummonWorm3};
        uint32_t amount=urand(1,3);
        for(uint32_t i=0;i<amount;++i){const uint32_t j=i+urand(0,2-i);std::swap(spells[i],spells[j]);doCastAOE(spells[i],true);}
    }
    void summonHatchlingWaves() {
        static constexpr float points[3][3]={{-8043.6f,1254.1f,-84.3f},{-8003.0f,1222.9f,-82.1f},{-8022.3f,1149.0f,-89.1f}}; // right, center, left
        for(const auto& pos:points)for(uint32_t i=0;i<kMaxHatchlingSpawn;++i) {
            // GetRandomPoint(pos, 10): a random angle and distance within 10 yd.
            const float angle=float(urand(0,6283))/1000.f,dist=float(urand(0,10000))/1000.f;
            summon(kVeknissHatchling,pos[0]+dist*std::cos(angle),pos[1]+dist*std::sin(angle),pos[2],0.f,kLocalSummonCorpse,0);
        }
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        scheduler.schedule(7000,14000,[this](LocalTaskContext& c){doCastVictim(kMortalWound);c.repeat();})
            .schedule(30000,50000,[this](LocalTaskContext& c){summonWorms();c.repeat(22000,70000);})
            .schedule(15000,20000,[this](LocalTaskContext& c){
                if(const uint64_t target=selectTarget(Select::Random,0,0.f,true,false)) {
                    const uint32_t entangle[3]={kEntangleRight,kEntangleCenter,kEntangleLeft};
                    doCast(target,entangle[urand(0,2)]);
                }
                summonHatchlingWaves();
                c.repeat(25000,55000);});
    }
};


// port 19516 boss_void_reaver Outland/TempestKeep/Eye/boss_void_reaver.cpp
// boss_void_reaver (Outland/TempestKeep/Eye/boss_void_reaver.cpp):
// Pounding on himself at 8.3 s (12.1-15.8 s) with its line, delaying the
// Arcane Orb group by 3 s; an Arcane Orb at a random character farther than
// 20 yd, else at one within 18 yd, from 3.45 s every 2.4-6.3 s; Knock Away on
// his victim at 14.35 s (20.55-22.55 s); Berserk at 10 min. The constructor's
// callForHelpRange and dispel / effect immunities are the creature's own data
// here (creature_template's immunities).
struct PortVoidReaver : LocalBossAI {
    enum : uint32_t { kPounding=34162, kArcaneOrb=34172, kKnockAway=25778, kBerserk=26662 };
    enum : uint8_t { kSayAggro=0, kSaySlay=1, kSayDeath=2, kSayPounding=3, kGroupArcaneOrb=1 };
    using LocalBossAI::LocalBossAI;
    void killedUnit(uint64_t) override {talk(kSaySlay);}
    void justDied(uint64_t) override {talk(kSayDeath);_justDied();}
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();talk(kSayAggro);
        scheduler.schedule(600000,[this](LocalTaskContext&){doCastSelf(kBerserk);})
            .schedule(8300,[this](LocalTaskContext& c){talk(kSayPounding);doCastSelf(kPounding);scheduler.delayGroup(kGroupArcaneOrb,3000);c.repeat(12100,15800);})
            .scheduleGroup(3450,kGroupArcaneOrb,[this](LocalTaskContext& c){if(!doCastRandomTarget(kArcaneOrb,0,-20.f))doCastRandomTarget(kArcaneOrb,0,18.f);c.repeat(2400,6300);})
            .schedule(14350,[this](LocalTaskContext& c){doCastVictim(kKnockAway);c.repeat(20550,22550);});
    }
};

// port 12017 boss_broodlord EasternKingdoms/BlackrockMountain/BlackwingLair/boss_broodlord_lashlayer.cpp
// boss_broodlord (EasternKingdoms/BlackrockMountain/BlackwingLair/
// boss_broodlord_lashlayer.cpp): Cleave at 8 s (7 s), Blast Wave at 12 s
// (20-35 s), Mortal Strike at 20 s (25-35 s), Knock Away at 30 s (15-30 s)
// with his victim's threat halved; a check each second leashes him with his
// line 150 yd from home. His events run while he casts (the script's own
// UpdateAI). His death deactivates the Suppression Devices
// (go_suppression_device, a GameObjectAI): not ported - the devices stand
// inert here.
struct PortBroodlord : LocalBossAI {
    enum : uint32_t { kCleave=26350, kBlastWave=23331, kMortalStrike=24573, kKnockback=25778 };
    enum : uint8_t { kSayAggro=0, kSayLeash=1 };
    enum : uint32_t { evCleave=1, evBlastWave, evMortalStrike, evKnockback, evCheck };
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();talk(kSayAggro);
        events.schedule(evCleave,8000);events.schedule(evBlastWave,12000);events.schedule(evMortalStrike,20000);events.schedule(evKnockback,30000);events.schedule(evCheck,1000);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evCleave:doCastVictim(kCleave);events.schedule(evCleave,7000);break;
                case evBlastWave:doCastVictim(kBlastWave);events.schedule(evBlastWave,urand(20000,35000));break;
                case evMortalStrike:doCastVictim(kMortalStrike);events.schedule(evMortalStrike,urand(25000,35000));break;
                case evKnockback:doCastVictim(kKnockback);if(threatOf(victim()))modifyThreatByPercent(victim(),-50);events.schedule(evKnockback,urand(15000,30000));break;
                case evCheck:if(distanceFromHome()>150.f){talk(kSayLeash);enterEvadeMode();return;}events.schedule(evCheck,1000);break;
            }
        }
        doMeleeAttackIfReady();
    }
};

// port 11983 boss_firemaw EasternKingdoms/BlackrockMountain/BlackwingLair/boss_firemaw.cpp
// boss_firemaw (.../BlackwingLair/boss_firemaw.cpp): Shadow Flame on his
// victim at 18 s (15-25 s), Wing Buffet at 30 s (30 s) with the victim's threat
// cut by 75 %, Flame Buffet at 5 s (5 s); the events wait while he casts.
struct PortFiremaw : LocalBossAI {
    enum : uint32_t { kShadowFlame=22539, kWingBuffet=23339, kFlameBuffet=23341 };
    enum : uint32_t { evShadowFlame=1, evWingBuffet, evFlameBuffet };
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t) override {_justEngagedWith();events.schedule(evShadowFlame,18000);events.schedule(evWingBuffet,30000);events.schedule(evFlameBuffet,5000);}
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evShadowFlame:doCastVictim(kShadowFlame);events.schedule(evShadowFlame,urand(15000,25000));break;
            case evWingBuffet:doCastVictim(kWingBuffet);if(threatOf(victim()))modifyThreatByPercent(victim(),-75);events.schedule(evWingBuffet,30000);break;
            case evFlameBuffet:doCastVictim(kFlameBuffet);events.schedule(evFlameBuffet,5000);break;
        }
    }
};

// port 11981 boss_flamegor EasternKingdoms/BlackrockMountain/BlackwingLair/boss_flamegor.cpp
// boss_flamegor (.../BlackwingLair/boss_flamegor.cpp): Shadow Flame on his
// victim at 18 s (15-25 s), Wing Buffet at 30 s (30 s) with the victim's threat
// cut by 75 %, Frenzy on himself at 10 s (8-10 s) with its emote.
struct PortFlamegor : LocalBossAI {
    enum : uint32_t { kShadowFlame=22539, kWingBuffet=23339, kFrenzy=23342 };
    enum : uint8_t { kEmoteFrenzy=0 };
    enum : uint32_t { evShadowFlame=1, evWingBuffet, evFrenzy };
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t) override {_justEngagedWith();events.schedule(evShadowFlame,18000);events.schedule(evWingBuffet,30000);events.schedule(evFrenzy,10000);}
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evShadowFlame:doCastVictim(kShadowFlame);events.schedule(evShadowFlame,urand(15000,25000));break;
            case evWingBuffet:doCastVictim(kWingBuffet);if(threatOf(victim()))modifyThreatByPercent(victim(),-75);events.schedule(evWingBuffet,30000);break;
            case evFrenzy:talk(kEmoteFrenzy);doCast(guid,kFrenzy);events.schedule(evFrenzy,urand(8000,10000));break;
        }
    }
};

// port 11982 boss_magmadar EasternKingdoms/BlackrockMountain/MoltenCore/boss_magmadar.cpp
// boss_magmadar (EasternKingdoms/BlackrockMountain/MoltenCore/
// boss_magmadar.cpp): Frenzy on himself at 8.5 s (15-20 s) with its emote,
// Panic on his victim at 9.5 s (31-38 s), a Lava Bomb at a random character
// within 10 yd at 12 s (12-15 s) and a ranged one at a random character
// (not the first on threat) 10-100 yd away at 15 s (12-15 s). The bombs'
// dummy (spell_magmadar_lava_bomb) is the decoder's lava_bomb rule: the trap
// 177704 at the character for 30 / 60 s, which fires Conflagration at whoever
// stands within 2.5 yd of it.
struct PortMagmadar : LocalBossAI {
    enum : uint32_t { kFrenzy=19451, kPanic=19408, kLavaBomb=19411, kLavaBombRanged=20474 };
    enum : uint8_t { kEmoteFrenzy=0 };
    enum : uint32_t { evFrenzy=1, evPanic, evLavaBomb, evLavaBombRanged };
    static constexpr float kMeleeTargetLookupDist=10.f;
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t) override {_justEngagedWith();events.schedule(evFrenzy,8500);events.schedule(evPanic,9500);events.schedule(evLavaBomb,12000);events.schedule(evLavaBombRanged,15000);}
    /// SelectTargetList(1, Random, position 1, a player farther than 10 yd and within 100).
    uint64_t rangedBombTarget() {
        std::vector<uint64_t> list;
        for(const auto& e:self->threat){auto* p=e.guid?playerUnit(e.guid):nullptr;if(!p||p->dead||!p->health||p->mapId!=self->mapId||p->instanceId!=self->instanceId)continue;list.push_back(e.guid);}
        if(list.size()<2)return 0;
        std::stable_sort(list.begin(),list.end(),[&](uint64_t a,uint64_t b){return threatOf(a)>threatOf(b);});
        list.erase(list.begin());
        std::erase_if(list,[&](uint64_t id){float x,y,z;unitPosition(id,x,y,z);const float d=std::sqrt(distance2(self->x,self->y,self->z,x,y,z));return !(d>kMeleeTargetLookupDist&&d<100.f);});
        return list.empty()?0:list[urand(0,uint32_t(list.size()-1))];
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evFrenzy:talk(kEmoteFrenzy);doCastSelf(kFrenzy);events.schedule(evFrenzy,urand(15000,20000));break;
            case evPanic:doCastVictim(kPanic);events.schedule(evPanic,urand(31000,38000));break;
            case evLavaBomb:if(const uint64_t target=selectTarget(Select::Random,0,kMeleeTargetLookupDist,true))doCast(target,kLavaBomb);events.schedule(evLavaBomb,urand(12000,15000));break;
            case evLavaBombRanged:if(const uint64_t target=rangedBombTarget())doCast(target,kLavaBombRanged);events.schedule(evLavaBombRanged,urand(12000,15000));break;
        }
    }
};


// port 15956 boss_anubrekhan Northrend/Naxxramas/boss_anubrekhan.cpp
// boss_anubrekhan (Northrend/Naxxramas/boss_anubrekhan.cpp): a greeting
// at the first character in sight; at the pull his line, a call for help, and
// in the ten-character raid a Crypt Guard at the third spot 17.5 s later; in the
// 25-character raid two guards at the first two spots at the reset (4.1707). Impale at a random
// character at 15 s (20 s), Locust Swarm on himself at 70-120 s (90 s) with
// its emote and a Crypt Guard 3 s later, Berserk at 10 min. A killed character
// leaves five Corpse Scarabs around it (the reference makes the victim cast
// 29105 with him as original caster), a dead Crypt Guard ten (28864) with its
// emote; a summoned guard emotes. The achievement timers and the immortal
// flag (persistent instance data) are not modelled.
struct PortAnubRekhan : LocalBossAI {
    enum : uint32_t { kImpale=28783, kLocustSwarm=28785, kSummonCorpseScarabs5=29105, kSummonCorpseScarabs10=28864, kBerserk=26662, kCryptGuard=16573, kCorpseScarab=16698 };
    enum : uint8_t { kSayAggro=0, kSayGreet=1, kSaySlay=2, kEmoteLocust=3, kGuardEmoteSpawn=1, kGuardEmoteScarab=2 };
    static constexpr float kGuardPositions[3][4]={{3299.732f,-3502.489f,287.077f,2.378f},{3299.086f,-3450.929f,287.077f,3.999f},{3331.217f,-3476.607f,287.074f,3.269f}};
    bool sayGreet=false;
    using LocalBossAI::LocalBossAI;
    void summonGuard(unsigned at){const auto& p=kGuardPositions[at];summon(kCryptGuard,p[0],p[1],p[2],p[3],kLocalSummonCorpseTimed,60000);}
    /// Spell::EffectSummonType of 29105 / 28864: the scarabs at random points within 12 yd of the caster.
    void summonScarabs(float x,float y,float z,unsigned count){for(unsigned i=0;i<count;++i){const float angle=float(urand(0,6283))/1000.f,dist=float(urand(0,12000))/1000.f;summon(kCorpseScarab,x+dist*std::cos(angle),y+dist*std::sin(angle),z,0.f,kLocalSummonCorpse,0);}}
    /// 4.1707 SummonCryptGuards: Is25ManRaid() - the two guards at the first two spots.
    void summonCryptGuards(){if(is25ManRaid()){summonGuard(0);summonGuard(1);}}
    void reset() override {_reset();summonCryptGuards();}
    void justSummoned(LocalRealmNpc& s) override {LocalBossAI::justSummoned(s);if(engaged()&&s.entry==kCryptGuard)talkBy(s,kGuardEmoteSpawn);}
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {if(s.entry==kCryptGuard){summonScarabs(s.x,s.y,s.z,10);talkBy(s,kGuardEmoteScarab);}}
    void killedUnit(uint64_t victim_) override {
        auto* p=playerUnit(victim_);if(!p)return;
        talk(kSaySlay);summonScarabs(p->x,p->y,p->z,5);
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();callForHelp();talk(kSayAggro);
        if(creaturesWithEntry(kCryptGuard).empty())summonCryptGuards(); // !summons.HasEntry(NPC_CRYPT_GUARD)
        if(!is25ManRaid())scheduler.schedule(17500,[this](LocalTaskContext&){summonGuard(2);}); // 4.1707 !Is25ManRaid()
        scheduleTimedEvent(15000,15000,[this]{doCastRandomTarget(kImpale);},20000);
        scheduleTimedEvent(70000,120000,[this]{talk(kEmoteLocust);doCastSelf(kLocustSwarm);scheduler.schedule(3000,[this](LocalTaskContext&){summonGuard(2);});},90000);
        scheduler.schedule(600000,[this](LocalTaskContext&){doCastSelf(kBerserk);});
    }
    void moveInLineOfSight(uint64_t who) override {if(!sayGreet&&playerUnit(who)){talk(kSayGreet);sayGreet=true;}}
    void justDied(uint64_t) override {_justDied();startTimedAchievement(9891);} // 4.1895 JustDied: DoStartTimedAchievement(EVENT, 9891), Arachnophobia
};

// port 10363 boss_drakkisath EasternKingdoms/BlackrockMountain/BlackrockSpire/boss_drakkisath.cpp
// boss_drakkisath (.../BlackrockSpire/boss_drakkisath.cpp): Rage on
// himself at 1 s (35 s), Pierce Armor on his victim at 5 s (40 s), Flamestrike
// around him at 6 s (10 s), Cleave at 8 s (8 s), Conflagration on his victim at
// 15 s (18-25 s) - the victim's threat goes to nothing and comes back 10 s
// later - and Thunderclap at 17 s (20 s). The events wait while he casts.
// Conflagration's periodic trigger is the character's own cast at the
// characters around it (3.14's rule).
struct PortDrakkisath : LocalBossAI {
    enum : uint32_t { kFlamestrike=16419, kCleave=15284, kConflagration=16805, kThunderclap=15548, kRage=16789, kPierceArmor=12097 };
    enum : uint32_t { evFlamestrike=1, evCleave, evConflagration, evThunderclap, evPierceArmor, evRage, evCheckConflagrationTarget };
    uint64_t conflagrateTarget=0;uint64_t conflagrateThreat=0;
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        events.schedule(evFlamestrike,6000);events.schedule(evCleave,8000);events.schedule(evConflagration,15000);
        events.schedule(evThunderclap,17000);events.schedule(evPierceArmor,5000);events.schedule(evRage,1000);
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evFlamestrike:doCastAOE(kFlamestrike);events.schedule(evFlamestrike,10000);break;
            case evCleave:doCastVictim(kCleave);events.schedule(evCleave,8000);break;
            case evConflagration:
                doCastVictim(kConflagration);
                if(const uint64_t target=victim()){conflagrateTarget=target;conflagrateThreat=threatOf(target);modifyThreatByPercent(target,-100);}
                events.schedule(evConflagration,urand(18000,25000));events.schedule(evCheckConflagrationTarget,10000);break;
            case evThunderclap:doCastVictim(kThunderclap);events.schedule(evThunderclap,20000);break;
            case evPierceArmor:doCastVictim(kPierceArmor);events.schedule(evPierceArmor,40000);break;
            case evRage:doCastSelf(kRage);events.schedule(evRage,35000);break;
            case evCheckConflagrationTarget:if(conflagrateTarget&&(playerUnit(conflagrateTarget)||creatureUnit(conflagrateTarget)))addThreat(conflagrateTarget,conflagrateThreat);break;
        }
    }
};

// port 17308 boss_omor_the_unscarred Outland/HellfireCitadel/HellfireRamparts/boss_omor_the_unscarred.cpp
// boss_omor_the_unscarred (.../HellfireRamparts/boss_omor_the_unscarred.cpp):
// no combat movement; a line at every reset; Treacherous Aura at a random
// character at 6 s (12-18 s, a line one time in three), a Fiendish Hound at
// 10 s and from 25 s every 15 s (a line at each summon, which joins the fight),
// Demonic Shield below 21 % and every 15 s after; a kill line at most every
// 6 s; Shadow Bolt at a victim out of melee reach instead of the swing.
struct PortOmor : LocalBossAI {
    enum : uint32_t { kShadowBolt=30686, kSummonFiendishHound=30707, kTreacherousAura=30695, kDemonicShield=31901, kFiendishHound=17540 }; // the hound 30707 summons
    enum : uint8_t { kSayAggro=0, kSaySummon=1, kSayCurse=2, kSayKill=3, kSayDie=4, kSayWipe=5 };
    bool hasSpoken=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        talk(kSayWipe);_reset();setCombatMovement(false);
        scheduleHealthCheck({21},[this]{doCastSelf(kDemonicShield);scheduler.schedule(15000,[this](LocalTaskContext& c){doCastSelf(kDemonicShield);c.repeat(15000);});});
    }
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);_justEngagedWith();
        scheduler.schedule(6000,[this](LocalTaskContext& c){if(urand(0,99)<33)talk(kSayCurse);doCastRandomTarget(kTreacherousAura);c.repeat(12000,18000);})
            .schedule(10000,[this](LocalTaskContext&){doCastSelf(kSummonFiendishHound);})
            .schedule(25000,[this](LocalTaskContext& c){doCastSelf(kSummonFiendishHound);c.repeat(15000);});
    }
    void killedUnit(uint64_t) override {
        if(!hasSpoken){hasSpoken=true;talk(kSayKill);}
        scheduler.schedule(6000,[this](LocalTaskContext&){hasSpoken=false;});
    }
    void justSummoned(LocalRealmNpc& s) override {talk(kSaySummon);summons.push_back(s.guid);doZoneInCombat(&s);}
    void justDied(uint64_t) override {talk(kSayDie);_justDied();}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        scheduler.update(diff);
        if(casting())return;
        if(!victim()||!attackReady())return;
        if(withinMeleeRange(victim())){moveChase();doMeleeAttackIfReady();}
        else{stopMoving();doCastVictim(kShadowBolt);}
    }
};

// port 17796 boss_mekgineer_steamrigger Outland/CoilfangReservoir/SteamVault/boss_mekgineer_steamrigger.cpp
// boss_mekgineer_steamrigger (.../SteamVault/boss_mekgineer_steamrigger.cpp):
// his line at the pull; Super Shrink Ray on the tank at 26.55 s (35.1-54.1 s),
// Saw Blade at a random character but the tank at 6.05-17.65 s (the tank
// without one), Electrified Net at a random character at 14.4 s (21.8-34.2 s)
// - a 6 s channel whose root holds the netted character, which casts the
// net's ticks at itself (3.15's self-by-target trigger) - Berserk at 5 min.
// At 75, 50 and 25 % his line and the three Summon Mechanics spells: a
// Steamrigger Mechanic each, which follows him at 5 yd and repairs him by its
// SmartAI. A kill line. The heroic mode's timed summons are not run.
struct PortSteamrigger : LocalBossAI {
    enum : uint32_t { kSuperShrinkRay=31485, kSawBlade=31486, kElectrifiedNet=35107, kBerserk=26662, kSummonMechanics1=31528, kSummonMechanics2=31529, kSummonMechanics3=31530, kMechanic=17951 };
    enum : uint8_t { kSayMechanics=0, kSayAggro=1, kSaySlay=2, kSayDeath=3 };
    using LocalBossAI::LocalBossAI;
    void justDied(uint64_t) override {talk(kSayDeath);_justDied();}
    void killedUnit(uint64_t victim_) override {if(playerUnit(victim_))talk(kSaySlay);}
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);_justEngagedWith();
        scheduler.schedule(26550,[this](LocalTaskContext& c){doCastVictim(kSuperShrinkRay);c.repeat(35100,54100);})
            .schedule(6050,17650,[this](LocalTaskContext& c){if(!doCastRandomTarget(kSawBlade,0,0.f,true,false,false))doCastVictim(kSawBlade);c.repeat(6050,17650);})
            .schedule(14400,[this](LocalTaskContext& c){doCastRandomTarget(kElectrifiedNet);c.repeat(21800,34200);})
            .schedule(300000,[this](LocalTaskContext&){doCastSelf(kBerserk,true);});
        if(!isHeroic())scheduleHealthCheck({75,50,25},[this]{talk(kSayMechanics);for(const uint32_t spell:{uint32_t(kSummonMechanics1),uint32_t(kSummonMechanics2),uint32_t(kSummonMechanics3)})doCastAOE(spell,true);});
        else scheduler.schedule(15600,[this](LocalTaskContext& c){ // 4.1707 heroic: one of the three Summon Mechanics at 15.6 s (15.6-25.4 s), the line 15 %
            if(urand(0,99)<15)talk(kSayMechanics);
            static constexpr uint32_t spells[3]={kSummonMechanics1,kSummonMechanics2,kSummonMechanics3};
            doCastAOE(spells[urand(0,2)],true);c.repeat(15600,25400);});
    }
    void justSummoned(LocalRealmNpc& s) override {LocalBossAI::justSummoned(s);if(s.entry==kMechanic)moveFollowBy(s,guid,5.f,0.f);}
};

// port 15516 boss_sartura Kalimdor/TempleOfAhnQiraj/boss_sartura.cpp
// boss_sartura (Kalimdor/TempleOfAhnQiraj/boss_sartura.cpp): her line at
// the pull; Whirlwind on herself at 12-22 s (her melee haste -9900: the swing
// waits out the 15 s, 3.15) with the threat reset and 1000 threat on a random
// character but the tank, another random character every 2-7 s, the end at
// 15 s resetting the threat again, the next whirlwind 5-11 s later; Sundering
// Cleave on the tank every 2.4-3 s; Enrage at the hit below 20 %; Berserk at
// 10 min. A slay and a death line. The reference's 60 yd combat and sight
// distances are not modelled.
struct PortSartura : LocalBossAI {
    enum : uint32_t { kWhirlwind=26083, kEnrage=8269, kBerserk=27680, kSunderingCleave=25174 };
    enum : uint8_t { kSayAggro=0, kSaySlay=1, kSayDeath=2 };
    enum : uint32_t { evWhirlwind=1, evWhirlwindRandom, evWhirlwindEnd, evBerserk, evSunderingCleave };
    bool enraged=false,berserked=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {_reset();enraged=false;berserked=false;setReactState(2);}
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);talk(kSayAggro);
        events.schedule(evWhirlwind,urand(12000,22000));events.schedule(evBerserk,600000);events.schedule(evSunderingCleave,urand(2400,3000));
    }
    void justDied(uint64_t) override {_justDied();talk(kSayDeath);}
    void killedUnit(uint64_t) override {talk(kSaySlay);}
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalBossAI::damageTaken(attacker,damage);
        if(!enraged&&healthBelowPct(20)){doCastSelf(kEnrage);enraged=true;}
    }
    /// ThreatMgr::ResetAllThreat, then 1000 on a random character (SelectTarget(Random, 0, 100, true, withTank)).
    void whirlwindTarget(bool withTank){if(const uint64_t t=selectTarget(Select::Random,0,100.f,true,withTank)){resetAllThreat();addThreat(t,1000);}}
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evWhirlwind:whirlwindTarget(false);doCastSelf(kWhirlwind);events.schedule(evWhirlwindRandom,urand(2000,7000));events.schedule(evWhirlwindEnd,15000);break;
            case evWhirlwindRandom:whirlwindTarget(true);events.repeat(urand(2000,7000));break;
            case evWhirlwindEnd:resetAllThreat();setReactState(2);events.cancel(evWhirlwindRandom);events.schedule(evWhirlwind,urand(5000,11000));break;
            case evBerserk:if(!berserked){doCastSelf(kBerserk,true);berserked=true;}break;
            case evSunderingCleave:doCastVictim(kSunderingCleave);events.reschedule(evSunderingCleave,urand(2400,3000));break;
            default:break;
        }
    }
};

// port 15984 npc_sartura_royal_guard Kalimdor/TempleOfAhnQiraj/boss_sartura.cpp
// npc_sartura_royal_guard (the same file): Whirlwind on itself at 6-10 s
// with the same threat game (a random character but the tank, another every
// 2-7 s, the end at 8 s, the next 0.5-9 s later); Knockback on the tank at
// 12-16 s (21-37 s).
struct PortSarturaRoyalGuard : LocalCreatureAI {
    enum : uint32_t { kGuardWhirlwind=26038, kGuardKnockback=26027 };
    enum : uint32_t { evWhirlwind=1, evWhirlwindRandom, evWhirlwindEnd, evKnockback };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reset();setReactState(2);}
    void justEngagedWith(uint64_t) override {events.schedule(evWhirlwind,urand(6000,10000));events.schedule(evKnockback,urand(12000,16000));}
    void whirlwindTarget(bool withTank){if(const uint64_t t=selectTarget(Select::Random,0,100.f,true,withTank)){resetAllThreat();addThreat(t,1000);}}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evWhirlwind:whirlwindTarget(false);doCastSelf(kGuardWhirlwind);events.schedule(evWhirlwindRandom,urand(2000,7000));events.schedule(evWhirlwindEnd,8000);break;
                case evWhirlwindRandom:whirlwindTarget(true);events.repeat(urand(2000,7000));break;
                case evWhirlwindEnd:resetAllThreat();setReactState(2);events.cancel(evWhirlwindRandom);events.schedule(evWhirlwind,urand(500,9000));break;
                case evKnockback:doCastVictim(kGuardKnockback);events.repeat(urand(21000,37000));break;
                default:break;
            }
        }
        doMeleeAttackIfReady();
    }
};

// port 18344 boss_nexusprince_shaffar Outland/Auchindoun/ManaTombs/boss_nexusprince_shaffar.cpp
// boss_nexusprince_shaffar (.../ManaTombs/boss_nexusprince_shaffar.cpp):
// his intro line at the first character within 100 yd; at the pull his line
// and his summons in combat; an Ethereal Beacon on himself every 10 s (its
// line one time in four) - a beacon summoned in combat casts its visual on
// itself and attacks a random character within 50 yd, and its SmartAI summons
// an Ethereal Apprentice; Frostbolt or Fireball at the tank at 4 s (3-4 s);
// Frost Nova on himself at 15 s (16-23 s), every other task delayed 1.5 s and
// Blink then. The summons leave at the reset and his death; a kill line.
// Yor (npc_yor, the heroic mode's void hound) is not ported.
struct PortShaffar : LocalBossAI {
    enum : uint32_t { kBlink=34605, kFrostbolt=32364, kFireball=32363, kFrostNova=32365, kEtherealBeacon=32371, kEtherealBeaconVisual=32368, kBeacon=18431 };
    enum : uint8_t { kSayIntro=0, kSayAggro=1, kSaySlay=2, kSaySummon=3, kSayDead=4 };
    bool hasTaunted=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {_reset();despawnSummons();}
    void moveInLineOfSight(uint64_t who) override {if(!hasTaunted&&playerUnit(who)&&withinDist(who,100.f)){hasTaunted=true;talk(kSayIntro);}}
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();talk(kSayAggro);
        for(const auto id:summons)if(auto* m=creatureUnit(id))doZoneInCombat(m);
        scheduler.schedule(10000,[this](LocalTaskContext& c){if(!urand(0,3))talk(kSaySummon);doCastSelf(kEtherealBeacon,true);c.repeat(10000);})
            .schedule(4000,[this](LocalTaskContext& c){doCastVictim(urand(0,1)?kFrostbolt:kFireball);c.repeat(3000,4000);})
            .schedule(15000,[this](LocalTaskContext& c){doCastVictim(kFrostNova);c.repeat(16000,23000);scheduler.delayAll(1500);scheduler.schedule(1500,[this](LocalTaskContext&){doCastSelf(kBlink);});}); // DoCastSelf of the area around him: the port base casts a hostile area at the victim; the Blink 1.5 s from now (scheduler.Schedule)
    }
    void justSummoned(LocalRealmNpc& s) override {
        if(engaged()&&s.entry==kBeacon){castSpellBy(s,s.guid,kEtherealBeaconVisual);if(const uint64_t t=selectTarget(Select::Random,0,50.f,true))attackStart(s,t);}
        summons.push_back(s.guid);
    }
    void killedUnit(uint64_t victim_) override {if(playerUnit(victim_))talk(kSaySlay);}
    void justDied(uint64_t) override {_justDied();talk(kSayDead);despawnSummons();}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        scheduler.update(diff);
        if(casting())return;
        doMeleeAttackIfReady();
    }
};

// port 17306 boss_watchkeeper_gargolmar Outland/HellfireCitadel/HellfireRamparts/boss_watchkeeper_gargolmar.cpp
// boss_watchkeeper_gargolmar (.../HellfireRamparts/boss_watchkeeper_gargolmar.cpp):
// his taunt at the first character in sight, his line at the pull; Mortal
// Wound on the tank at 5 s (8 s); Surge with his line at the nearest character
// at 3 s (11 s) - the charge to it, then the knockback and the damage around
// it (3.15); below 50 % his call for healing sets the Hellfire Watchers within
// 100 yd to their healing phase (SetData 17309 0: their SmartAI heals him);
// below 20 % Retaliation, and every 30 s after. A kill line at most every 6 s.
struct PortGargolmar : LocalBossAI {
    enum : uint32_t { kMortalWound=30641, kSurge=34645, kRetaliation=22857, kHellfireWatcher=17309 };
    enum : uint8_t { kSayTaunt=0, kSayHeal=1, kSaySurge=2, kSayAggro=3, kSayKill=4, kSayDie=5 };
    bool taunted=false,hasSpoken=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        _reset();
        scheduleHealthCheck({50},[this]{talk(kSayHeal);for(auto* m:creaturesWithEntryInRange(kHellfireWatcher,100.f))setDataOn(*m,kHellfireWatcher,0);});
        scheduleHealthCheck({20},[this]{doCastSelf(kRetaliation);scheduler.schedule(30000,[this](LocalTaskContext& c){doCastSelf(kRetaliation);c.repeat(30000);});});
    }
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);_justEngagedWith();
        scheduler.schedule(5000,[this](LocalTaskContext& c){doCastVictim(kMortalWound);c.repeat(8000);})
            .schedule(3000,[this](LocalTaskContext& c){talk(kSaySurge);if(const uint64_t t=selectTarget(Select::MinDistance,0))doCast(t,kSurge);c.repeat(11000);});
    }
    void moveInLineOfSight(uint64_t who) override {if(!taunted&&playerUnit(who)){taunted=true;talk(kSayTaunt);}}
    void killedUnit(uint64_t) override {if(!hasSpoken){hasSpoken=true;talk(kSayKill);}scheduler.schedule(6000,[this](LocalTaskContext&){hasSpoken=false;});}
    void justDied(uint64_t) override {talk(kSayDie);_justDied();}
    void updateAI(uint32_t diff) override {if(!updateVictim())return;scheduler.update(diff);if(casting())return;doMeleeAttackIfReady();}
};

// port 14601 boss_ebonroc EasternKingdoms/BlackrockMountain/BlackwingLair/boss_ebonroc.cpp
// boss_ebonroc (.../BlackwingLair/boss_ebonroc.cpp): Shadow Flame on the
// tank at 18 s (15-25 s), Wing Buffet at 30 s (30 s), Shadow of Ebonroc on the
// tank at 8-10 s (8-10 s) - the melee hits the tank takes while it lasts heal
// him 25000 each (3.15's character proc, Shadow of Ebonroc's entry heal). The
// events wait while he casts. His random flight at his waypoint's point 13 is
// not modelled (the realm keeps him at his spawn).
struct PortEbonroc : LocalBossAI {
    enum : uint32_t { kShadowFlame=22539, kWingBuffet=23339, kShadowOfEbonroc=23340 };
    enum : uint32_t { evShadowFlame=1, evWingBuffet, evShadowOfEbonroc };
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        events.schedule(evShadowFlame,18000);events.schedule(evWingBuffet,30000);events.schedule(evShadowOfEbonroc,urand(8000,10000));
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evShadowFlame:doCastVictim(kShadowFlame);events.schedule(evShadowFlame,urand(15000,25000));break;
            case evWingBuffet:doCastVictim(kWingBuffet);events.schedule(evWingBuffet,30000);break;
            case evShadowOfEbonroc:doCastVictim(kShadowOfEbonroc);events.schedule(evShadowOfEbonroc,urand(8000,10000));break;
            default:break;
        }
    }
};

// port 17977 boss_warp_splinter Outland/TempestKeep/botanica/boss_warp_splinter.cpp
// boss_warp_splinter (.../botanica/boss_warp_splinter.cpp): his line at
// the pull; Arcane Volley at 8 s (20 s), War Stomp at 15 s (30 s); at 20 s
// (40 s) his summoning line, Summon Saplings' periodic aura on himself - its
// tick 25 s later is Ancestral Life: 30 health of each Sapling within 10 yd
// (3.15's entry leech), which heals him 200 times that, and the Sapling's
// SmartAI dies of the hit - and the six Summon Saplings casts, a Sapling each
// at its point. A slay and a death line.
struct PortWarpSplinter : LocalBossAI {
    enum : uint32_t { kWarStomp=34716, kArcaneVolley=36705, kSummonSaplingsPeriodic=34741, kSummonSaplings1=34730, kSummonSaplings2=34731, kSummonSaplings3=34732,
                      kSummonSaplings4=34733, kSummonSaplings5=34734, kSummonSaplings6=34735, kSapling=19949 };
    enum : uint8_t { kSayAggro=0, kSaySlay=1, kSaySummon=2, kSayDeath=3 };
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();talk(kSayAggro);
        scheduler.schedule(8000,[this](LocalTaskContext& c){doCastVictim(kArcaneVolley);c.repeat(20000);}) // DoCastAOE of the areas around him: the port base casts a hostile area at the victim
            .schedule(15000,[this](LocalTaskContext& c){doCastVictim(kWarStomp);c.repeat(30000);})
            .schedule(20000,[this](LocalTaskContext& c){
                talk(kSaySummon);doCastSelf(kSummonSaplingsPeriodic,true);
                for(const uint32_t spell:{uint32_t(kSummonSaplings1),uint32_t(kSummonSaplings2),uint32_t(kSummonSaplings3),uint32_t(kSummonSaplings4),uint32_t(kSummonSaplings5),uint32_t(kSummonSaplings6)})doCastAOE(spell,true);
                c.repeat(40000);});
    }
    void killedUnit(uint64_t victim_) override {if(playerUnit(victim_))talk(kSaySlay);}
    void justDied(uint64_t) override {_justDied();talk(kSayDeath);}
};

// port 11988 boss_golemagg EasternKingdoms/BlackrockMountain/MoltenCore/boss_golemagg.cpp
// boss_golemagg (Molten Core): at the reset Magma Splash, Golemagg's
// Trust (its tick every second buffs the Core Ragers within 10 yd: +500 %
// physical damage, +50 % melee haste - the 3.16 auras on entry-selected
// creatures) and Double Attack on himself; Pyroblast at a random character
// 3-7 s after the pull, then every 7 s, never while casting; the hit that
// takes him below 10 % brings Attract Rager (the ragers' 2 s immunity to
// everything, their taunt immunity and 4000 threat toward him, an ally's
// offline reference) and Earthquake, the latter again every 5 s from then
// on, cast or no cast. The port of his Core Ragers is npc_core_rager.
struct PortGolemagg : LocalBossAI {
    enum : uint32_t { kPyroblast=20228, kEarthquake=19798, kAttractRager=20544, kMagmaSplash=13879, kTrustAura=20556, kDoubleAttack=18943 };
    uint32_t earthquakeTimer=0,pyroblastTimer=0;bool enraged=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        _reset();earthquakeTimer=0;pyroblastTimer=urand(3000,7000);enraged=false;
        doCastSelf(kMagmaSplash);doCastSelf(kTrustAura);doCastSelf(kDoubleAttack);
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalBossAI::damageTaken(attacker,damage);
        if(!enraged&&healthBelowPctDamaged(10,damage)){doCastSelf(kAttractRager,true);doCastVictim(kEarthquake,true);earthquakeTimer=5000;enraged=true;}
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        // The reference casts Earthquake whatever the cast state.
        if(earthquakeTimer){if(earthquakeTimer<=diff){doCastVictim(kEarthquake,true);earthquakeTimer=5000;}else earthquakeTimer-=diff;}
        if(casting())return;
        if(pyroblastTimer<=diff){doCastRandomTarget(kPyroblast);pyroblastTimer=7000;}else pyroblastTimer-=diff;
        doMeleeAttackIfReady();
    }
};

// port 11672 npc_core_rager EasternKingdoms/BlackrockMountain/MoltenCore/boss_golemagg.cpp
// npc_core_rager (the same file): at the reset the quiet suicide once
// Golemagg is done; a hit that would take it below 50 % is taken as nothing
// and Full Heal follows with the emote (not once Golemagg is done); every
// second, further than 100 yd from Golemagg (instance_molten_core's stored
// guid: the Golemagg of the instance), the encounter resets
// (ACTION_RESET_GOLEMAGG_ENCOUNTER: Golemagg and every Core Rager the
// instance created evade); Mangle on the tank at 7 s, then every 10 s, never
// while casting.
struct PortCoreRager : LocalCreatureAI {
    enum : uint32_t { kMangle=19820, kFullHeal=17683, kQuietSuicide=3617, kGolemagg=11988, kCoreRager=11672, kDataGolemagg=7 };
    enum : uint8_t { kEmoteLowHp=0 };
    uint32_t mangleTimer=7000,rangeCheckTimer=1000;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {mangleTimer=7000;rangeCheckTimer=1000;if(bossState(kDataGolemagg)==kLocalBossDone)doCastSelf(kQuietSuicide,true);}
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalCreatureAI::damageTaken(attacker,damage);
        if(bossState(kDataGolemagg)==kLocalBossDone)return; // let the characters kill it once he is done
        if(healthBelowPctDamaged(50,damage)){damage=0;doCastSelf(kFullHeal,true);talk(kEmoteLowHp);}
    }
    /// instance_molten_core's ACTION_RESET_GOLEMAGG_ENCOUNTER.
    void resetGolemaggEncounter(){for(auto* m:creaturesWithEntry(kGolemagg))enterEvadeModeOf(*m);for(auto* m:creaturesWithEntry(kCoreRager))enterEvadeModeOf(*m);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(rangeCheckTimer<=diff) {
            LocalRealmNpc* golemagg=nullptr;for(auto* m:creaturesWithEntry(kGolemagg)){golemagg=m;break;}
            if(golemagg&&distanceTo(golemagg->guid)>100.f){resetGolemaggEncounter();return;}
            rangeCheckTimer=1000;
        } else rangeCheckTimer-=diff;
        if(casting())return;
        if(mangleTimer<=diff){doCastVictim(kMangle);mangleTimer=10000;}else mangleTimer-=diff;
        doMeleeAttackIfReady();
    }
};

// port 15341 boss_rajaxx Kalimdor/RuinsOfAhnQiraj/boss_rajaxx.cpp
// boss_rajaxx (Ruins of Ahn'Qiraj): Disarm on the tank at 10 s, then
// every 22 s; Thundercrash around him at 12 s, then every 21 s - its damage
// half the hit unit's health, at least 100 (spell_rajaxx_thundercrash, the
// port damage hook of 3.16), every threat dropped after the cast; neither
// while casting. His death line. General Andorov's escort with the Kaldorei
// Elite, the waves he starts and the reputation their survival grants at
// Rajaxx's death (npc_general_andorov, the C++ instance script) are not
// ported: the realm places none of them.
struct PortRajaxx : LocalBossAI {
    enum : uint32_t { kDisarm=6713, kThundercrash=25599 };
    enum : uint8_t { kSayDeath=9 };
    enum : uint32_t { evDisarm=1, evThundercrash };
    using LocalBossAI::LocalBossAI;
    void justDied(uint64_t) override {talk(kSayDeath);_justDied();}
    void justEngagedWith(uint64_t) override {_justEngagedWith();events.schedule(evDisarm,10000);events.schedule(evThundercrash,12000);}
    /// spell_rajaxx_thundercrash: SetHitDamage(max(health / 2, 100)).
    void spellHitDamage(uint64_t target,uint32_t spell,uint32_t& damage) override {
        if(spell!=kThundercrash)return;
        uint32_t health=0;if(const auto* p=playerUnit(target))health=p->health;else if(const auto* m=creatureUnit(target))health=m->health;
        damage=std::max<uint32_t>(health/2,100);
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evDisarm:doCastVictim(kDisarm);events.schedule(evDisarm,22000);break;
            case evThundercrash:doCastVictim(kThundercrash);resetAllThreat();events.schedule(evThundercrash,21000);break;
            default:break;
        }
    }
};

// port 12264 boss_shazzrah EasternKingdoms/BlackrockMountain/MoltenCore/boss_shazzrah.cpp
// boss_shazzrah (Molten Core): Arcane Explosion around him at 2-4 s,
// then every 4-5 s; Shazzrah's Curse at a random character without it at
// 7-11 s, then every 23-26 s; Magic Grounding on himself at 14-19 s, then
// every 7-9 s; Counterspell around him at 9-10 s, then every 15-18 s; the
// Gate of Shazzrah at 30 s, then every 45 s: spell_shazzrah_gate_dummy takes
// a random character within 100 yd but the tank and those within his melee
// reach, he appears at that character (Gate of Shazzrah 23139: the
// character's position), casts Arcane Explosion, drops every threat and
// attacks that character with 1 threat; the next Arcane Explosion follows
// 3-6 s later. The gate's dummy 23138 and the teleport 23139 run as port
// code (the two spells stay outside the decoder: the script).
struct PortShazzrah : LocalBossAI {
    enum : uint32_t { kArcaneExplosion=19712, kCurse=19713, kMagicGrounding=19714, kCounterspell=19715 };
    enum : uint32_t { evArcaneExplosion=1, evCurse, evMagicGrounding, evCounterspell, evGate };
    static constexpr float kGateYards=100.f; // 23138's TARGET_UNIT_SRC_AREA_ENEMY radius
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        events.schedule(evArcaneExplosion,urand(2000,4000));events.schedule(evCurse,urand(7000,11000));events.schedule(evMagicGrounding,urand(14000,19000));
        events.schedule(evCounterspell,urand(9000,10000));events.schedule(evGate,30000);
    }
    /// spell_shazzrah_gate_dummy: FilterTargets, then HandleScript on the one left.
    void gate() {
        std::vector<uint64_t> candidates;
        for(auto* p:players()) {
            if(!p||p->dead||!p->health||p->mapId!=self->mapId||p->instanceId!=self->instanceId||!g.npcCanAttack(*p,*self))continue;
            if(distance2(self->x,self->y,self->z,p->x,p->y,p->z)>kGateYards*kGateYards||!withinLOS(p->guid))continue;
            if(p->guid==self->targetGuid||withinMeleeRange(p->guid))continue;
            candidates.push_back(p->guid);
        }
        if(candidates.empty())return;
        const uint64_t target=candidates[urand(0,uint32_t(candidates.size()-1))];
        const auto* p=playerUnit(target);if(!p)return;
        nearTeleportTo(p->x,p->y,p->z,p->orientation);
        doCastVictim(kArcaneExplosion);
        resetAllThreat();addThreat(target,1);attackStart(*self,target);
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evArcaneExplosion:doCastVictim(kArcaneExplosion);events.repeat(urand(4000,5000));break;
            case evCurse:doCastRandomTarget(kCurse,0,0.f,true,false,true,-int32_t(kCurse));events.repeat(urand(23000,26000));break;
            case evMagicGrounding:doCastSelf(kMagicGrounding);events.repeat(urand(7000,9000));break;
            case evCounterspell:doCastVictim(kCounterspell);events.repeat(urand(15000,18000));break;
            case evGate:gate();events.reschedule(evArcaneExplosion,urand(3000,6000));events.repeat(45000);break;
            default:break;
        }
    }
};

// port 15691 boss_curator EasternKingdoms/Karazhan/boss_curator.cpp
// boss_curator (Karazhan): at the reset immune to arcane, full mana,
// the enrage check at 15 % (the cast interrupted, Arcane Infusion, his line);
// at the pull his line and the zone in combat; Hateful Bolt at the second
// character on the threat list within 45 yd (the tank when nobody else)
// after 10 s, then every 7-15 s; an Astral Flare (one of four spells at
// random) after 6 s, then every 10 s, costing him 10 % of his mana - below
// 10 % mana his Evocation (3.17 obs-mod-power on himself: 5 % a second for
// 20 s, +200 % damage taken, stunned) with every task delayed 20 s and the
// next flare 20 s later; his half-chance summoning line; Astral Deconstruction
// at 10 min (the whole map, 3.17). A summoned flare attacks a random
// character within 40 yd with 1000 threat and the zone in combat; its
// SmartAI's passive (Arcing Sear at the nearest character every second, the
// nearest-enemy trigger) runs from its rows. The reference's immunities
// to mana leech and power burn are not carried (no character casts them on
// him here).
struct PortCurator : LocalBossAI {
    enum : uint32_t { kHatefulBolt=30383, kEvocation=30254, kArcaneInfusion=30403, kAstralDeconstruction=30407, kFlare1=30236, kFlare2=30239, kFlare3=30240, kFlare4=30241 };
    enum : uint8_t { kSayAggro=0, kSaySummon=1, kSayEvocate=2, kSayEnrage=3, kSayKill=4, kSayDeath=5 };
    // The four flare spells' summons (30236 19781, 30239 17096, 30240 19782, 30241 19783).
    enum : uint32_t { kAstralFlare=17096, kAstralFlareA=19781, kAstralFlareB=19782, kAstralFlareC=19783 };
    static bool astralFlare(uint32_t e){return e==kAstralFlare||e==kAstralFlareA||e==kAstralFlareB||e==kAstralFlareC;}
    using LocalBossAI::LocalBossAI;
    void reset() override {
        _reset();
        applySchoolImmunity(64,true);
        scheduleHealthCheck({15},[this]{interruptNonMeleeSpells();doCastSelf(kArcaneInfusion,true);talk(kSayEnrage);});
        if(self->npcManaReady)self->npcMana=self->npcMaxMana;
    }
    void killedUnit(uint64_t victim_) override {if(playerUnit(victim_))talk(kSayKill);}
    void justDied(uint64_t killer) override {LocalBossAI::justDied(killer);talk(kSayDeath);}
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);talk(kSayAggro);doZoneInCombat();
        scheduler.schedule(600000,[this](LocalTaskContext&){talk(kSayEnrage);interruptNonMeleeSpells();doCastVictim(kAstralDeconstruction,true);})
            .schedule(10000,[this](LocalTaskContext& c){
                if(const uint64_t target=selectTarget(Select::MaxThreat,1,45.f,true,false))doCast(target,kHatefulBolt);else doCastVictim(kHatefulBolt);
                c.repeat(7000,15000);})
            .schedule(6000,[this](LocalTaskContext& c){
                if(healthAbovePct(15)) {
                    if(urand(0,99)<50)talk(kSaySummon);
                    const uint32_t flares[]={kFlare1,kFlare2,kFlare3,kFlare4};
                    doCastAOE(flares[urand(0,3)]); // a summon at a random spot around him
                    if(self->npcManaReady&&self->npcMaxMana) {
                        const uint32_t mana=self->npcMaxMana/10;self->npcMana=self->npcMana>mana?self->npcMana-mana:0;
                        if(float(self->npcMana)*100.f/float(self->npcMaxMana)<10.f){talk(kSayEvocate);doCastSelf(kEvocation);scheduler.delayAll(20000);c.repeat(20000);return;}
                    }
                    c.repeat(10000);
                }});
    }
    void justSummoned(LocalRealmNpc& s) override {
        LocalBossAI::justSummoned(s);
        // BossAI::JustSummoned of the reference is replaced: the flare (his only
        // summon) attacks a random character within 40 yd with 1000 threat, then the zone.
        if(!astralFlare(s.entry))return;
        if(const uint64_t target=selectNearbyPlayer(40.f)){attackStart(s,target);g.addThreat(s,target,1000);}
        g.smartSetInCombatWithZone(s,0.f,players());
    }
};

// port 20885 boss_dalliah_the_doomsayer Outland/TempestKeep/arcatraz/boss_dalliah_the_doomsayer.cpp
// boss_dalliah_the_doomsayer (the Arcatraz): at the reset the 25 % check
// (Soccothrates' taunt of her); at the pull her line and, when Soccothrates
// lives out of combat, his line 6 s later; Gift of the Doomsayer on the tank
// at 8-12 s, then every 17-35 s (the heals the tank takes heal her: the 3.17
// heal-taken proc, Curse of the Doomsayer 36174 on her as an entry heal);
// Whirlwind around her at 20-30 s with her line, again after the same wait,
// and Heal on herself 7 s after each with her line; her slay line; at her
// death her line and, when Soccothrates lives out of combat, his 6 s later.
// The heroic mode's Shadow Wave is not cast (normal difficulty).
struct PortDalliah : LocalBossAI {
    enum : uint32_t { kGift=36173, kWhirlwind=36142, kHeal=36144, kSoccothrates=20886, kDataSoccothrates=2 };
    enum : uint8_t { kSayAggro=1, kSaySlay=2, kSayWhirlwind=3, kSayHeal=4, kSayDeath=5, kSayRivalDied=6, kSayAggroDalliahFirst=0, kSayDalliah25=5 };
    using LocalBossAI::LocalBossAI;
    LocalRealmNpc* soccothrates(){return instanceCreature(kDataSoccothrates);}
    void reset() override {
        _reset();
        scheduleHealthCheck({25},[this]{if(auto* s=soccothrates())talkOf(*s,kSayDalliah25);});
    }
    void justDied(uint64_t) override {
        _justDied();talk(kSayDeath);
        if(auto* s=soccothrates();s&&!s->dead&&!creatureEngaged(*s)){const uint64_t sg=s->guid;scheduler.schedule(6000,[this,sg](LocalTaskContext&){if(auto* m=creatureUnit(sg);m&&!m->dead)talkOf(*m,kSayRivalDied);});}
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();talk(kSayAggro);
        if(auto* s=soccothrates();s&&!s->dead&&!creatureEngaged(*s)){const uint64_t sg=s->guid;scheduler.schedule(6000,[this,sg](LocalTaskContext&){if(auto* m=creatureUnit(sg);m&&!m->dead)talkOf(*m,kSayAggroDalliahFirst);});}
        scheduler.schedule(8000,12000,[this](LocalTaskContext& c){doCastVictim(kGift);c.repeat(17000,35000);})
            .schedule(20000,30000,[this](LocalTaskContext& c){
                talk(kSayWhirlwind);doCastSelf(kWhirlwind);c.repeat(); // her own aura; its ticks are the area
                scheduler.schedule(7000,[this](LocalTaskContext&){talk(kSayHeal);doCastSelf(kHeal);});});
        if(isHeroic()) // 4.1707 IsHeroic(): Shadow Wave 39016 at her victim at 11-30 s (again)
            scheduler.schedule(11000,30000,[this](LocalTaskContext& c){doCastVictim(39016);c.repeat(11000,30000);});
    }
};

// port 27654 boss_drakos Northrend/Nexus/Oculus/boss_drakos.cpp
// boss_drakos (the Oculus): no attack on sight (MoveInLineOfSight is
// empty); at the reset DATA_DRAKOS NOT_STARTED; at the pull his line,
// IN_PROGRESS and the zone in combat, Magic Pull at 10-15 s (his line; every
// character within 99 yd near-teleported 7 yd around him, facing him: the
// spell_scripts cast and TELEPORT_UNITS_FACE_CASTER), again every
// 15-25 s with four Unstable Spheres 1.5 s later; Thundering Stomp at 3-6 s
// (his line), every 10-20 s; two spheres 5 yd around him every 2 s (18 s
// timed despawn). One event per update, none while casting, the swing
// first. At his death his line, DONE and the dragon cage doors open (the
// instance's door state keeps them open; the centrifuge world states and the
// heroic timed achievement are not shown here). His slay line on any kill.
struct PortDrakos : LocalCreatureAI {
    enum : uint32_t { kMagicPull=51336, kThunderingStomp=50774, kUnstableSphere=28166, kDragonCageDoor=193995, kDataDrakos=0,
        kEventMagicPull=1, kEventThunderingStomp=2, kEventSummon=3, kEventSummonX4=4 };
    enum : uint8_t { kSayAggro=0, kSayKill=1, kSayDeath=2, kSayPull=3, kSayStomp=4 };
    PortDrakos(Impl& owner,LocalRealmNpc& n):LocalCreatureAI(owner,n){sightAggro=false;}
    void reset() override {setInstanceData(kDataDrakos,kLocalBossNotStarted);events.reset();}
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);
        setInstanceData(kDataDrakos,kLocalBossInProgress);
        setInCombatWithZone();
        events.reschedule(kEventMagicPull,urand(10000,15000));
        events.reschedule(kEventThunderingStomp,urand(3000,6000));
        events.reschedule(kEventSummon,2000);
    }
    void justDied(uint64_t) override {
        talk(kSayDeath);
        setInstanceData(kDataDrakos,kLocalBossDone);
        if(isHeroic())startTimedAchievement(18153); // 4.1895 instance_oculus DATA_DRAKOS DONE (heroic): Make It Count timer
        // pInstance->GetGuidData(DATA_DCD_1 + i): the first three cage doors
        // the instance stored (OnGameObjectCreate), opened.
        unsigned doors=0;
        for(const auto* o:g.content->instanceObjectsOnMap(self->mapId))if(o->entry==kDragonCageDoor&&doors<3){setGoState(o,0);++doors;}
    }
    void killedUnit(uint64_t) override {talk(kSayKill);}
    void summonSpheres(unsigned count) {
        for(unsigned i=0;i<count;++i) {
            const float angle=float(urand(0,1000))/1000.f*2.f*3.14159265f;
            summon(kUnstableSphere,self->x+5.f*std::cos(angle),self->y+5.f*std::sin(angle),self->z,0.f,kLocalSummonTimed,18000);
        }
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        doMeleeAttackIfReady();
        switch(events.execute()) {
            case kEventMagicPull:
                talk(kSayPull);
                castSpell(guid,kMagicPull);
                events.repeat(urand(15000,25000));
                events.schedule(kEventSummonX4,1500);
                break;
            case kEventThunderingStomp:
                talk(kSayStomp);
                castSpell(guid,kThunderingStomp);
                events.repeat(urand(10000,20000));
                break;
            case kEventSummon:summonSpheres(2);events.repeat(2000);break;
            case kEventSummonX4:summonSpheres(4);break;
            default:break;
        }
    }
};

// port 28166 npc_oculus_unstable_sphere Northrend/Nexus/Oculus/boss_drakos.cpp
// npc_oculus_unstable_sphere: passive, run speed 1.4, its passive
// visual and the timer aura (Unstable Sphere Timer: its 17 s tick casts the
// 50759 blast around it), then a point 0-40 yd around the room's centre -
// the next one on each arrival until 10 s have passed; from then it holds
// (MoveIdle) and pulses every 2 s. The teleport visual at the first update.
// It attacks nobody (AttackStart and MoveInLineOfSight are empty).
struct PortUnstableSphere : LocalCreatureAI {
    enum : uint32_t { kPassive=50756, kPulse=50757, kTimer=50758, kTeleportVisual=52096 };
    uint32_t timer=0;bool located=false,gonext=false;
    PortUnstableSphere(Impl& owner,LocalRealmNpc& n):LocalCreatureAI(owner,n){sightAggro=false;}
    void pickNewLocation() {
        const float dist=float(urand(0,1000))/1000.f*40.f,angle=float(urand(0,1000))/1000.f*2.f*3.14159265f;
        movePoint(1,961.29f+dist*std::cos(angle),1049.0f+dist*std::sin(angle),360.0f);
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||id!=1)return;
        if(!located)gonext=true;
    }
    void reset() override {
        setReactState(0);
        me().npcRunSpeedRate=1.4f; // SetSpeed(MOVE_RUN, 1.4f, true)
        doCastSelf(kPassive,true);
        doCastSelf(kTimer,true);
        timer=0;located=false;gonext=false;
        pickNewLocation();
    }
    void updateAI(uint32_t diff) override {
        if(timer==0)doCastSelf(kTeleportVisual,true);
        timer+=diff;
        if(timer>10000) {
            if(!located)stopMoving();
            located=true;
            doCastSelf(kPulse,true);
            timer-=2000;
        }
        if(!located&&gonext){pickNewLocation();gonext=false;}
    }
};

// port 10430 boss_the_beast EasternKingdoms/BlackrockMountain/BlackrockSpire/boss_the_beast.cpp
// boss_the_beast (Upper Blackrock Spire): the room's area trigger 2067
// (at_the_beast_room) makes the living Blackhand Elites within 50 yd of him
// run - the first one's line, each passive 3 s later on its way to a point
// within 10 yd of the runaway spot, and its Suicide 6 s after that (their
// own timed events); the trigger 2066 (at_trigger_the_beast_movement) starts
// his patrol along path 1379690 (again at every reset once reached) and does
// the room's part too. In combat: Flame Break at 12 s then every 10 s,
// Immolate on a random character within 100 yd every 8 s, Terrifying Roar at
// 23 s then every 20 s, Berserker Charge on a random character within 38 yd
// at 2 s then every 15-23 s, Fireball and Fire Blast at 8-21 s / 5-8 s, each
// pushing the other to at least 3 s; past the fire wall (y above -505) he
// evades. Several events per update, none after a cast starts; the swing last.
struct PortTheBeast : LocalBossAI {
    enum : uint32_t { kFlamebreak=16785, kImmolate=15570, kTerrifyingRoar=14100, kBerserkerCharge=16636, kFireball=16788, kFireblast=16144, kSuicide=8329,
        kEventFlameBreak=1, kEventImmolate=2, kEventTerrifyingRoar=3, kEventBerserkerCharge=4, kEventFireball=5, kEventFireblast=6,
        kDataBeastReached=1, kDataBeastRoom=2, kBeastMovementId=1379690, kBlackhandElite=10317 };
    enum : uint8_t { kSayBlackhandDoomed=0 };
    static constexpr float kRunawayX=34.163567f, kRunawayY=-536.852356f, kRunawayZ=110.935196f, kFirewallY=-505.f;
    bool beastReached=false,orcYelled=false;
    std::vector<uint64_t> nearbyOrcs;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        _reset();
        if(beastReached)moveWaypoint(kBeastMovementId,true);
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        events.schedule(kEventFlameBreak,12000);
        events.schedule(kEventImmolate,3000);
        events.schedule(kEventTerrifyingRoar,23000);
        events.schedule(kEventBerserkerCharge,2000);
        events.schedule(kEventFireball,urand(8000,21000));
        events.schedule(kEventFireblast,urand(5000,8000));
    }
    void findNearbyOrcs() {
        for(auto* m:creaturesWithEntryInRange(kBlackhandElite,50.f))if(!m->dead)nearbyOrcs.push_back(m->guid);
    }
    void setData(uint32_t type,uint32_t) override {
        switch(type) {
            case kDataBeastRoom: {
                if(orcYelled)break;
                if(nearbyOrcs.empty())findNearbyOrcs();
                if(nearbyOrcs.empty())return; // the creatures are missing
                orcYelled=true;
                bool yelled=false;
                for(const uint64_t orcGuid:nearbyOrcs) {
                    auto* orc=creatureUnit(orcGuid);if(!orc)continue;
                    if(!yelled){yelled=true;talkOf(*orc,kSayBlackhandDoomed);}
                    // OrcMoveEvent at 3 s, OrcDeathEvent at 9 s (Creature::m_Events).
                    g.creatureTimedEvent(orcGuid,3000,[](Impl& impl,LocalRealmNpc& m,const std::vector<LocalRealmPlayer*>&){
                        m.npcReactState=0; // SetReactState(REACT_PASSIVE)
                        float x,y,z;impl.npcRandomPoint(kRunawayX,kRunawayY,kRunawayZ,10.f,x,y,z);
                        impl.npcMovePoint(m,1,x,y,z);});
                    g.creatureTimedEvent(orcGuid,9000,[](Impl& impl,LocalRealmNpc& m,const std::vector<LocalRealmPlayer*>& ps){
                        impl.creatureCastSelf(m,kSuicide,true,ps);});
                }
                break;
            }
            case kDataBeastReached:
                if(!beastReached) {
                    beastReached=true;
                    moveWaypoint(kBeastMovementId,true);
                    // a character may have logged in between the two triggers
                    setData(kDataBeastRoom,kDataBeastRoom);
                }
                break;
            default:break;
        }
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(self->y>kFirewallY){enterEvadeModeOf(me());return;}
        events.update(diff);
        if(casting())return;
        while(const uint32_t eventId=events.execute()) {
            switch(eventId) {
                case kEventFlameBreak:doCastVictim(kFlamebreak);events.schedule(kEventFlameBreak,10000);break;
                case kEventImmolate:doCastRandomTarget(kImmolate,0,100.f);events.schedule(kEventImmolate,8000);break;
                case kEventTerrifyingRoar:doCastVictim(kTerrifyingRoar);events.schedule(kEventTerrifyingRoar,20000);break;
                case kEventBerserkerCharge:
                    if(const uint64_t target=selectTarget(Select::Random,0,38.f,true))doCast(target,kBerserkerCharge);
                    events.schedule(kEventBerserkerCharge,urand(15000,23000));break;
                case kEventFireball:
                    doCastVictim(kFireball);events.schedule(kEventFireball,urand(8000,21000));
                    if(events.timeUntil(kEventFireblast)<3000)events.reschedule(kEventFireblast,3000);
                    break;
                case kEventFireblast:
                    doCastVictim(kFireblast);events.schedule(kEventFireblast,urand(5000,8000));
                    if(events.timeUntil(kEventFireball)<3000)events.reschedule(kEventFireball,3000);
                    break;
                default:break;
            }
            if(casting())return;
        }
        doMeleeAttackIfReady();
    }
};

// port 16809 boss_warbringer_omrogg Outland/HellfireCitadel/ShatteredHalls/boss_warbringer_omrogg.cpp
// boss_warbringer_omrogg (the Shattered Halls): his two heads talk -
// the instance's stored Left and Right Head (DATA_OMROGG_LEFT_HEAD 15 /
// RIGHT_HEAD 16), the right one 3.6 s after the left (at the pull a random
// one of three lines, at a Beatdown two pairs, at a kill one of two, at his
// death), on their own scheduler, running out of combat too. Non-burning
// phase: Thunderclap at 12.1-17.3 s, then every 17.2-24.2 s; Beatdown at
// 20-30 s (he stops attacking, passive; 0.2 s later every threat reset, 2250
// on a random unit, the heads' Beatdown lines; 1.2 s later aggressive again),
// repeated. Burning phase at 45-60 s: passive, the non-burning tasks
// cancelled; 1.2 s later Fear around him and Burning Maul on himself, his
// emote 0.2 s later, 2.2 s after that the threat reset with 2250 on a random
// unit, aggressive, and Blast Wave every 4.85-8.5 s. When his Burning Maul
// aura goes (spell_burning_maul's OnEffectRemove -> SetData
// DATA_BURNING_MAUL_END) the burning tasks end and both phases start over.
// The maul's equipment swap is a visual the realm does not show.
struct PortOmrogg : LocalBossAI {
    enum : uint32_t { kBlastWave=30600, kFear=30584, kThunderclap=30633, kBeatdown=30618, kBurningMaul=30598,
        kDataLeftHead=15, kDataRightHead=16, kDataBurningMaulEnd=1 };
    enum : uint8_t { kSayOnAggro=0, kSayOnAggro2, kSayOnAggro3, kSayOnBeatdown, kSayOnBeatdown2, kSayOnBeatdown3, kSayOnKill, kSayOnKill2, kSayOnDeath };
    enum : uint8_t { kEmoteBurningMaul=0, kGroupNonBurning=0, kGroupBurning=1 };
    LocalTaskScheduler headTalk;
    bool maulOn=false;
    PortOmrogg(Impl& owner,LocalRealmNpc& n):LocalBossAI(owner,n){headTalk.setRandom([this](uint32_t lo,uint32_t hi){return g.smartRoll(lo,hi);});}
    void headSay(uint32_t index,uint8_t group){if(auto* head=instanceCreature(index))talkOf(*head,group);}
    void handleHeadTalk(uint8_t yell) {
        switch(yell) {
            case kSayOnAggro: {
                const uint8_t group=uint8_t(urand(kSayOnAggro,kSayOnAggro3));
                if(instanceCreature(kDataLeftHead)){headSay(kDataLeftHead,group);headTalk.schedule(3600,[this,group](LocalTaskContext&){headSay(kDataRightHead,group);});}
                break;
            }
            case kSayOnBeatdown:
                if(instanceCreature(kDataLeftHead)) {
                    headSay(kDataLeftHead,kSayOnBeatdown);
                    headTalk.schedule(3600,[this](LocalTaskContext& c){
                        headSay(kDataRightHead,kSayOnBeatdown);
                        c.schedule(3600,[this](LocalTaskContext& c2){
                            const uint8_t group=uint8_t(urand(kSayOnBeatdown2,kSayOnBeatdown3));
                            headSay(kDataLeftHead,group);
                            c2.schedule(3600,[this,group](LocalTaskContext&){headSay(kDataRightHead,group);});
                        });
                    });
                }
                break;
            case kSayOnKill: {
                const uint8_t group=uint8_t(urand(kSayOnKill,kSayOnKill2));
                headSay(kDataLeftHead,group);
                headTalk.schedule(3600,[this,group](LocalTaskContext&){headSay(kDataRightHead,group);});
                break;
            }
            case kSayOnDeath:
                headSay(kDataLeftHead,kSayOnDeath);
                headTalk.schedule(3600,[this](LocalTaskContext&){headSay(kDataRightHead,kSayOnDeath);});
                break;
            default:break;
        }
    }
    /// A random unit of the threat list, the tank included (SelectTarget(Random, 0, 0, false, false)).
    void threatResetOnRandom() {
        resetAllThreat();
        if(const uint64_t target=selectTarget(Select::Random,0,0.f,false,false))addThreat(target,2250);
    }
    void setData(uint32_t data,uint32_t) override {
        if(data!=kDataBurningMaulEnd)return;
        scheduler.cancelGroup(kGroupBurning);
        scheduleNonBurningPhase();
        scheduleBurningPhase();
    }
    void scheduleNonBurningPhase() {
        scheduler.scheduleGroup(12100,17300,kGroupNonBurning,[this](LocalTaskContext& c){doCastAOE(kThunderclap);c.repeat(17200,24200);})
            .scheduleGroup(20000,30000,kGroupNonBurning,[this](LocalTaskContext& c){
                doCastSelf(kBeatdown);
                setReactState(0); // AttackStop, REACT_PASSIVE
                c.scheduleGroup(200,kGroupNonBurning,[this](LocalTaskContext& c2){
                    threatResetOnRandom();
                    handleHeadTalk(kSayOnBeatdown);
                    c2.scheduleGroup(1200,kGroupNonBurning,[this](LocalTaskContext&){setReactState(2);});
                });
                c.repeat();
            });
    }
    void scheduleBurningPhase() {
        scheduler.scheduleGroup(45000,60000,kGroupBurning,[this](LocalTaskContext& c){
            setReactState(0);
            c.cancelGroup(kGroupNonBurning);
            c.schedule(1200,[this](LocalTaskContext& c2){
                doCastAOE(kFear);
                doCastSelf(kBurningMaul);
                c2.schedule(200,[this](LocalTaskContext& c3){
                    talk(kEmoteBurningMaul);
                    c3.schedule(2200,[this](LocalTaskContext& c4){
                        threatResetOnRandom();
                        setReactState(2);
                        c4.scheduleGroup(urand(4850,8500),kGroupBurning,[this](LocalTaskContext& c5){doCastAOE(kBlastWave);c5.repeat();});
                    });
                });
            });
        });
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        headTalk.cancelAll();
        handleHeadTalk(kSayOnAggro);
        scheduleNonBurningPhase();
        scheduleBurningPhase();
    }
    void killedUnit(uint64_t victim_) override {if(playerUnit(victim_))handleHeadTalk(kSayOnKill);}
    void justDied(uint64_t) override {handleHeadTalk(kSayOnDeath);_justDied();}
    void preUpdate(uint32_t diff) override {
        LocalBossAI::preUpdate(diff);
        // spell_burning_maul: the aura's removal ends the burning phase.
        const bool on=g.npcBuffPresent(*self,kBurningMaul);
        if(maulOn&&!on){maulOn=false;setData(kDataBurningMaulEnd,0);}
        else if(on)maulOn=true;
    }
    void updateAI(uint32_t diff) override {
        headTalk.update(diff);
        if(!updateVictim())return;
        // scheduler.Update(diff, DoMeleeAttackIfReady): the swing only when the
        // validator (not casting) holds after the tasks.
        scheduler.update(diff);
        if(!casting())doMeleeAttackIfReady();
    }
};

// port 27975 boss_maiden_of_grief Northrend/Ulduar/HallsOfStone/boss_maiden_of_grief.cpp
/// 3.20 boss_maiden_of_grief (a ScriptedAI): Storm of Grief at her victim
/// (triggered, every 16-20 s), Shock of Sorrow at her victim with her stun
/// line (19-33 s), Pillar of Woe at a random character within 50 yd other
/// than her victim (8-31 s); the instance's Maiden of Grief data at reset,
/// pull and death. 4.1637 heroic: Parting Sorrow (59723) at a random mana user
/// of her threat list within 50 yd at 27-45 s (27-45 s). The timed
/// achievement is not run.
struct PortMaidenOfGrief : LocalCreatureAI {
    enum : uint32_t { kStormOfGrief=50752, kShockOfSorrow=50760, kPillarOfWoe=50761, kPartingSorrow=59723, kDataMaidenOfGrief=1,
        kEventStorm=1, kEventShock=2, kEventPillar=3, kEventParting=4 };
    enum : uint8_t { kSayAggro=0, kSaySlay=1, kSayDeath=2, kSayStun=3 };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reset();setInstanceData(kDataMaidenOfGrief,kLocalBossNotStarted);}
    void justEngagedWith(uint64_t) override {
        events.schedule(kEventStorm,urand(6000,10000));
        events.schedule(kEventShock,urand(14000,29000));
        events.schedule(kEventPillar,urand(7000,15000));
        if(isHeroic())events.schedule(kEventParting,urand(27000,45000));
        talk(kSayAggro);
        startTimedAchievement(20383); // 4.1895 DoStartTimedAchievement(EVENT, ACHIEVEMENT_GOOD_GRIEF)
        setInstanceData(kDataMaidenOfGrief,kLocalBossInProgress);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case kEventStorm:castSpell(self->targetGuid,kStormOfGrief,true);events.repeat(urand(16000,20000));break;
            case kEventShock:castSpell(self->targetGuid,kShockOfSorrow);talk(kSayStun);events.repeat(urand(19000,33000));break;
            case kEventPillar:
                // SelectTarget(Random, 0, 50 yd, playerOnly, withTank false)
                if(const uint64_t target=selectTarget(Select::Random,0,50.f,true,false))castSpell(target,kPillarOfWoe);
                events.repeat(urand(8000,31000));
                break;
            case kEventParting: { // SelectTargetList(10, Random, 0, 50 yd, playerOnly): the first mana user
                std::vector<uint64_t> list;
                for(const auto& e:self->threat)if(auto* p=e.guid?playerUnit(e.guid):nullptr)
                    if(!p->dead&&p->health&&p->resourceType==LocalResourceType::Mana&&distanceTo(p->guid)<=50.f)list.push_back(p->guid);
                if(!list.empty())castSpell(list[urand(0,uint32_t(list.size()-1))],kPartingSorrow);
                events.repeat(urand(27000,45000));
                break;
            }
            default:break;
        }
        doMeleeAttackIfReady();
    }
    void justDied(uint64_t) override {talk(kSayDeath);setInstanceData(kDataMaidenOfGrief,kLocalBossDone);}
    void killedUnit(uint64_t) override {if(urand(0,1))return;talk(kSaySlay);}
};

// port 16011 boss_loatheb Northrend/Naxxramas/boss_loatheb.cpp
/// 3.20 boss_loatheb: Necrotic Aura every 20 s with its emote and the fading
/// and removal emotes 14 s and 17 s later, Deathbloom every 30 s (its removal
/// link: each character it hit takes its own Deathbloom 55594 when the aura
/// ends), Inevitable Doom from 2 min on (every 30 s, every 15 s after the
/// sixth), a Spore every 35 s put in combat with the zone, Berserk at 12 min;
/// more than 50 yd from his home he evades (IsInRoom).
struct PortLoatheb : LocalBossAI {
    enum : uint32_t { kNecroticAura=55593, kSummonSpore=29234, kDeathbloom=29865, kInevitableDoom=29204, kBerserk=26662,
        kSpore=16286, // the creature Summon Spore brings (its SmartAI casts Fungal Creep at its death)
        evNecroticAura=1, evDeathbloom=2, evInevitableDoom=3, evBerserk=4, evSummonSpore=5, evNecroticAuraFading=6, evNecroticAuraRemoved=7 };
    enum : uint8_t { kSayNecroticAuraApplied=0, kSayNecroticAuraRemoved=1, kSayNecroticAuraFading=2 };
    uint8_t doomCounter=0;
    /// The constructor's SetHomePosition at the creature's own position.
    PortLoatheb(Impl& owner,LocalRealmNpc& n):LocalBossAI(owner,n){n.homeX=n.x;n.homeY=n.y;n.homeZ=n.z;} // (self is bound per hook)
    void reset() override {_reset();doomCounter=0;if(!engaged()&&!self->dead)setInstanceCriteria(7612,7613,true);} // 4.1871 NOT_STARTED: _loathebAchievement = true
    /// 4.1871 SummonedCreatureDies (a spore): DATA_SPORE_KILLED, Spore Loser fails.
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t killer) override {LocalBossAI::summonedCreatureDies(s,killer);if(s.entry==kSpore)setInstanceCriteria(7612,7613,false);}
    /// cr->SetInCombatWithZone(); summons.Summon(cr).
    void justSummoned(LocalRealmNpc& s) override {g.smartSetInCombatWithZone(s,0.f,players());summons.push_back(s.guid);}
    // SummonedCreatureDies and KilledUnit only feed the instance's achievement
    // data (DATA_SPORE_KILLED, PERSISTENT_DATA_IMMORTAL_FAIL): not kept.
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        setInCombatWithZone();
        events.schedule(evNecroticAura,10000);
        events.schedule(evDeathbloom,5000);
        events.schedule(evInevitableDoom,120000);
        events.schedule(evSummonSpore,15000);
        events.schedule(evBerserk,12*60*1000);
    }
    void justDied(uint64_t) override {_justDied();despawnSummons();}
    /// IsInRoom: farther than 50 yd from his home he evades (EnterEvadeMode).
    bool isInRoom() {
        if(distanceFromHome()>50.f){self->smartEvadeRequested=true;return false;}
        return true;
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim()||!isInRoom())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evSummonSpore:castSpell(guid,kSummonSpore,true);events.repeat(35000);break;
            case evNecroticAura:
                castSpell(guid,kNecroticAura,true);
                talk(kSayNecroticAuraApplied);
                events.schedule(evNecroticAuraFading,14000);
                events.schedule(evNecroticAuraRemoved,17000);
                events.repeat(20000);
                break;
            case evDeathbloom:castSpell(guid,kDeathbloom);events.repeat(30000);break;
            case evInevitableDoom:
                castSpell(guid,kInevitableDoom);
                ++doomCounter;
                events.repeat(doomCounter<6?30000:15000);
                break;
            case evBerserk:castSpell(guid,kBerserk,true);break;
            case evNecroticAuraFading:talk(kSayNecroticAuraFading);break;
            case evNecroticAuraRemoved:talk(kSayNecroticAuraRemoved);break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// port 1853 boss_darkmaster_gandling EasternKingdoms/Scholomance/boss_darkmaster_gandling.cpp
/// 3.22 boss_darkmaster_gandling (a BossAI on DATA_DARKMASTER_GANDLING, a
/// data type of the instance, no boss state): invisible and friendly
/// (faction 35) until the instance counted six mini bosses, then visible
/// (faction 21). Engaged he closes the entrance (the instance's
/// DATA_DARKMASTER_GANDLING) and casts Arcane Missiles at his victim every
/// 8-14 s; Curse of the Darkmaster (20 s) and Shadow Shield (30 s) schedule
/// Arcane Missiles, not themselves, so each comes once, as in the reference.
/// Every 25 s a Shadow Portal at a random character within 15 yd, a free
/// room chosen first; its hit closes that room's gate, brings three Risen
/// Guardians there (120 s, or at their corpse) wandering 8 yd, and ports the
/// character in with the room's portal spell - the victim so taken drops to
/// zero threat and the next character in threat takes the lead. A room whose
/// guardians are all gone opens again; a guardian's kill opens its room and
/// puts its guardians in combat with the zone. His death opens the entrance
/// and every room.
struct PortDarkmasterGandling : LocalBossAI {
    enum : uint32_t { kArcaneMissiles=15790, kCurseDarkmaster=18702, kShadowShield=12040, kShadowPortal=17950,
        kRisenGuardian=11598, kDataGandling=3, kDataMiniBosses=1,
        kDataPlayerKilled=0, kRoomToUse=1, // the boss's own SetData / GetData types
        kPortalUpNorth=17863, kPortalUpEast=17939, kPortalUpSouth=17943, kPortalDownNorth=17944, kPortalDownEast=17946, kPortalDownSouth=17948,
        kGateDownNorth=177371, kGateDownEast=177373, kGateDownSouth=177372, kGateUpNorth=177376, kGateUpEast=177377, kGateUpSouth=177375 };
    // Don't change the order: the rooms' gates, their portal spells and their
    // summon positions match (down north, east, south; up north, east, south).
    static constexpr uint32_t kGates[6]={kGateDownNorth,kGateDownEast,kGateDownSouth,kGateUpNorth,kGateUpEast,kGateUpSouth};
    static constexpr uint32_t kPortalSpells[6]={kPortalDownNorth,kPortalDownEast,kPortalDownSouth,kPortalUpNorth,kPortalUpEast,kPortalUpSouth};
    static constexpr float kSummonPos[18][4]={
        {245.3716f,0.628038f,72.73877f,0.01745329f},{240.9920f,3.405653f,72.73877f,6.143559f},{240.9543f,-3.182943f,72.73877f,0.2268928f}, // The Shadow Vault
        {181.8245f,-42.58117f,75.4812f,4.660029f},{177.7456f,-42.74745f,75.4812f,4.886922f},{185.6157f,-42.91200f,75.4812f,4.45059f}, // Barov Family Vault
        {136.362f,6.221f,75.40f,3.14f},{130.79f,-0.91f,75.40f,3.14f},{136.362f,-8.221f,75.40f,3.14f}, // Vault of the Ravenian
        {230.80f,0.138f,85.23f,0.0f},{241.23f,-6.979f,85.23f,0.0f},{246.65f,4.227f,84.85f,0.0f}, // Hall of Secrets
        {177.9624f,-68.23893f,84.95197f,3.228859f},{183.7705f,-61.43489f,84.92424f,5.148721f},{184.7035f,-77.74805f,84.92424f,4.660029f}, // The Hall of the Damned
        {111.7203f,-1.105035f,85.45985f,3.961897f},{118.0079f,6.430664f,85.31169f,2.408554f},{120.0276f,-7.496636f,85.31169f,2.984513f}}; // The Coven
    uint64_t guardians[6][3]{};
    uint32_t currentRoom=0;
    using LocalBossAI::LocalBossAI;
    /// Only the six gates Gandling plays with (not the entrance).
    void setGate(uint32_t gate,bool open){if(gate<6)g.instanceHandleGameObject(self->mapId,self->instanceId,kGates[gate],open);}
    void openAllGates(){for(uint32_t i=0;i<6;++i)setGate(i,true);}
    void summonedCreatureDespawn(LocalRealmNpc& cr) override {
        int room=-1;
        for(int i=0;i<6;++i)for(int j=0;j<3;++j)if(guardians[i][j]&&guardians[i][j]==cr.guid){room=i;guardians[i][j]=0;}
        if(room<0)return;
        for(int i=0;i<3;++i)if(guardians[room][i])return;
        setGate(uint32_t(room),true); // everybody is dead in there
    }
    /// The summon joins the room of the last portal (the script's own summon
    /// list; BossAI's zone pull of summons is not called).
    void justSummoned(LocalRealmNpc& cr) override {
        summons.push_back(cr.guid);
        const uint32_t room=getData(kRoomToUse);
        if(room<6)for(int i=0;i<3;++i)if(!guardians[room][i]){guardians[room][i]=cr.guid;break;}
    }
    void justEngagedWith(uint64_t) override {
        doZoneInCombat();
        setInstanceData(kDataGandling,kLocalBossInProgress);
        events.reset();
        events.schedule(kArcaneMissiles,8000);
        events.schedule(kCurseDarkmaster,20000);
        events.schedule(kShadowShield,30000);
        events.schedule(kShadowPortal,25000);
    }
    void justDied(uint64_t) override {setInstanceData(kDataGandling,kLocalBossDone);openAllGates();}
    void setData(uint32_t type,uint32_t data) override {
        switch(type) {
            case kDataPlayerKilled:
                if(data<6) {
                    setGate(data,true);
                    for(int i=0;i<3;++i)if(auto* m=creatureUnit(guardians[data][i]);m&&!m->npcUnsummoned)g.smartSetInCombatWithZone(*m,0.f,players());
                }
                break;
            case kRoomToUse:if(data<6)currentRoom=data;break;
            default:break;
        }
    }
    uint32_t getData(uint32_t type) override {return type==kRoomToUse?currentRoom:0u;}
    void reset() override {
        _reset();
        setInstanceData(kDataGandling,kLocalBossNotStarted);
        const bool shown=instanceData(kDataMiniBosses)==6;
        setVisible(shown);setFaction(shown?21u:35u);
        openAllGates();
        despawnSummons();
        for(auto& room:guardians)for(auto& id:room)id=0;
    }
    /// A random room not in use (7 when every room is).
    uint32_t findRoom() {
        uint32_t attempts=0,room=urand(0,5);
        do{room=(room+1)%6;++attempts;}while((guardians[room][0]||guardians[room][1]||guardians[room][2])&&attempts<7);
        return attempts==7?7u:room;
    }
    void spawnMobsInRoom(uint32_t room) {
        for(uint32_t i=0;i<3;++i) {
            const auto& p=kSummonPos[room*3+i];
            if(auto* s=summon(kRisenGuardian,p[0],p[1],p[2],p[3],kLocalSummonTimedOrCorpse,120000))moveRandomOf(*s,8.f);
        }
    }
    /// The Shadow Portal's hit: the room closes, its guardians come, the
    /// character goes in (the portal spell triggered).
    void spellHitTarget(uint64_t target,uint32_t spell) override {
        if(spell!=kShadowPortal||!target)return;
        const uint32_t room=getData(kRoomToUse);
        setGate(room,false);
        spawnMobsInRoom(room);
        castSpell(target,kPortalSpells[room],true);
        if(const uint64_t current=victim();current&&current==target) {
            // Drop the current character, a ton to the second: both never end in a cage.
            reduceThreat(current,1000000);
            if(const uint64_t next=selectTarget(Select::MaxThreat,0,200.f,false,false))addThreat(next,1000000);
        }
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case kArcaneMissiles:
                    doCastVictim(kArcaneMissiles);
                    events.schedule(kArcaneMissiles,urand(8000,14000));
                    break;
                case kCurseDarkmaster:
                    if(const uint64_t target=selectTarget(Select::Random,0,0.f,true))doCast(target,kCurseDarkmaster);
                    events.schedule(kArcaneMissiles,urand(8000,14000));
                    break;
                case kShadowShield:
                    doCastSelf(kShadowShield);
                    events.schedule(kArcaneMissiles,urand(8000,14000));
                    break;
                case kShadowPortal:
                    if(const uint64_t target=selectTarget(Select::Random,0,15.f,true)) {
                        const uint32_t room=findRoom();
                        if(room<6){setData(kRoomToUse,room);doCast(target,kShadowPortal);} // not triggered
                    }
                    events.schedule(kShadowPortal,25000);
                    break;
                default:break;
            }
        }
        doMeleeAttackIfReady();
    }
};

// port 11598 npc_risen_guardian EasternKingdoms/Scholomance/boss_darkmaster_gandling.cpp
/// 3.22 npc_risen_guardian (a ScriptedAI): the room Gandling named just
/// before its summon; a unit it kills opens that room (Gandling's
/// DATA_PLAYER_KILLED).
struct PortRisenGuardian : LocalCreatureAI {
    int32_t room=-1;
    uint64_t gandling=0;
    using LocalCreatureAI::LocalCreatureAI;
    void isSummonedBy(uint64_t summoner) override {
        auto* m=creatureUnit(summoner);if(!m)return;
        gandling=summoner;
        if(auto* ai=g.bindAI(*m,players()))room=int32_t(ai->getData(PortDarkmasterGandling::kRoomToUse)); // it's set just before my spawn
    }
    void killedUnit(uint64_t) override {
        if(!gandling)return;
        if(auto* m=creatureUnit(gandling))if(auto* ai=g.bindAI(*m,players()))ai->setData(PortDarkmasterGandling::kDataPlayerKilled,uint32_t(room));
    }
};

// port 18341 boss_pandemonius Outland/Auchindoun/ManaTombs/boss_pandemonius.cpp
/// 3.24 boss_pandemonius (Mana-Tombs): his aggro line; Dark Shell every 20 s
/// (a scheduler group: a running cast broken first, its emote, the damage
/// shield and SPELL_AURA_DEFLECT_SPELLS on himself); Void Blast in bursts -
/// the task's first run and every sixth wait 15-25 s, the five between cast
/// Void Blast at a random character 0.5 s apart and put the Dark Shell group
/// 0.5 s later; at the pull the room's Scavengers, Crypt Raiders and
/// Sorcerers within 70 yd (y between -145 and -50) join the fight; his kill
/// line for a character, his death line.
struct PortPandemonius : LocalBossAI {
    enum : uint32_t { kVoidBlast=32325, kDarkShell=32358, kScavenger=18309, kCryptRaider=18311, kSorcerer=18313 };
    enum : uint8_t { kSayAggro=0, kSayKill=1, kSayDeath=2, kEmoteDarkShell=3, kGroupVoidBlast=1, kMaxVoidBlast=5 };
    static constexpr float kRoomPullRange=70.f, kRoomEntrance=-50.f, kRoomExit=-145.f;
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);
        scheduler.scheduleGroup(20000,kGroupVoidBlast,[this](LocalTaskContext& c){
            if(casting())interruptNonMeleeSpells(); // IsNonMeleeSpellCast(false) -> InterruptNonMeleeSpells(true)
            talk(kEmoteDarkShell);
            doCastSelf(kDarkShell);
            c.repeat();
        });
        scheduler.schedule(8000,23000,[this](LocalTaskContext& c){
            if(!(c.repeatCounter()%(kMaxVoidBlast+1)))c.repeat(15000,25000);
            else {
                doCastRandomTarget(kVoidBlast);
                c.repeat(500);
                c.delayGroup(kGroupVoidBlast,500);
            }
        });
        scheduler.schedule(0,[this](LocalTaskContext&){pullRoom();});
        _justEngagedWith(); // BossAI::JustEngagedWith
    }
    void killedUnit(uint64_t victim) override {if(playerUnit(victim))talk(kSayKill);}
    void justDied(uint64_t) override {talk(kSayDeath);_justDied();}
    /// GetCreatureListWithEntryInGrid for the three room entries within 70 yd;
    /// the ones inside the room's y band SetInCombatWithZone.
    void pullRoom() {
        for(const uint32_t roomEntry:{uint32_t(kScavenger),uint32_t(kCryptRaider),uint32_t(kSorcerer)})
            for(auto* m:creaturesWithEntryInRange(roomEntry,kRoomPullRange))
                if(m->y<kRoomEntrance&&m->y>kRoomExit)g.smartSetInCombatWithZone(*m,0.f,players());
    }
};

// port 29305 boss_moorabi Northrend/Gundrak/boss_moorabi.cpp
/// 3.25 boss_moorabi (Gundrak, a BossAI): out of combat a Phantom Mammoth
/// 21 s after a reset, then every 20-25 s; engaged, his aggro line and Mojo
/// Frenzy on himself - its full heal and its script (spell_moorabi_mojo_
/// frenzy_aura: every 3 s UNIT_MOD_CAST_SPEED = health % / 100, the normal
/// difficulty's); Ground Tremor (Quake once transformed; his line half the
/// time), Numbing Shout (Numbing Roar), Determined Stab (Determined Gore)
/// every 8 s; from 12 s Transformation every 10 s with its emote and line (a
/// cast the characters can break) and a Phantom Mammoth - its hit ends Mojo
/// Frenzy (the cast speed it set stays), his dual wield and the attempts, with
/// its emote. His slay line; his death line and the altar emote.
struct PortMoorabi : LocalBossAI {
    enum : uint32_t { kSummonPhantom=55205, kSummonPhantomTransform=55097, kDeterminedStab=55104, kDeterminedGore=55102,
        kGroundTremor=55142, kQuake=55101, kNumbingShout=55106, kNumbingRoar=55100, kTransformation=55098,
        kMojoFrenzy=55163, // reproduced by the port (its heal and aura script), not cast
        evGroundTremor=1, evNumblingShout=2, evDeterminedStab=3, evTransformation=4, evPhantom=10 };
    enum : uint8_t { kSayAggro=0, kSaySlay=1, kSayDeath=2, kSayTransform=3, kSayQuake=4, kEmoteTransform=5, kEmoteTransformed=6, kEmoteAltar=7 };
    LocalBossEventMap events2;
    bool transformed=false; // GetDisplayId() != GetNativeDisplayId(): Transformation's SPELL_AURA_TRANSFORM
    uint32_t getData(uint32_t id) override {return id==1&&!transformed?1u:0u;} // 4.1899 achievement_less_rabi: his native display
    bool mojoFrenzy=false;
    uint32_t mojoTickMs=0;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        _reset();
        events2.reset();events2.schedule(evPhantom,21000);
        self->npcDualWield=1; // SetCanDualWield(true)
        transformed=false;mojoFrenzy=false;mojoTickMs=0; // the evade took the auras
    }
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);
        _justEngagedWith();
        // CastSpell(me, SPELL_MOJO_FRENZY, true): the 5 000 000 heal on himself and
        // the aura whose periodic dummy the script turns into the cast speed.
        self->health=self->maxHealth;mojoFrenzy=true;mojoTickMs=3000;
        events.schedule(evGroundTremor,urand(13000,30000));
        events.schedule(evNumblingShout,urand(8000,38000));
        events.schedule(evDeterminedStab,20000);
        events.schedule(evTransformation,12000);
    }
    void enterEvadeMode() override {despawnSummons();_enterEvadeMode();}
    /// Transformation's hit on himself.
    void spellHitTarget(uint64_t,uint32_t spell) override {
        if(spell!=kTransformation)return;
        mojoFrenzy=false; // RemoveAurasDueToSpell(SPELL_MOJO_FRENZY): the cast speed it set stays
        events.cancel(evTransformation);
        talk(kEmoteTransformed);
        self->npcDualWield=2; // SetCanDualWield(false)
        transformed=true;
    }
    void justDied(uint64_t) override {talk(kSayDeath);talk(kEmoteAltar);_justDied();}
    void killedUnit(uint64_t) override {talk(kSaySlay);}
    void updateAI(uint32_t diff) override {
        // spell_moorabi_mojo_frenzy_aura: the periodic dummy every 3 s.
        if(mojoFrenzy) {
            if(mojoTickMs>diff)mojoTickMs-=diff;
            else {
                mojoTickMs=3000;const float pct=float(self->health)/float(std::max<uint32_t>(1,self->maxHealth));
                self->npcCastSpeedScript=isHeroic()?pct*pct:pct; // 4.1899 spell_moorabi_mojo_frenzy_aura: IsHeroic() squares it
            }
        }
        if(!engaged()) {
            events2.update(diff);
            if(events2.execute()==evPhantom){castSpell(guid,kSummonPhantom,true);events2.schedule(evPhantom,urand(20000,25000));}
        }
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evGroundTremor:
                    if(urand(0,99)<50)talk(kSayQuake); // roll_chance_i(50)
                    if(transformed){castSpell(guid,kQuake);events.schedule(evGroundTremor,urand(16000,63000));}
                    else{castSpell(guid,kGroundTremor);events.schedule(evGroundTremor,urand(13000,27000));}
                    return;
                case evNumblingShout:
                    if(transformed){castSpell(guid,kNumbingRoar);events.schedule(evNumblingShout,urand(8000,54000));}
                    else{castSpell(guid,kNumbingShout);events.schedule(evNumblingShout,urand(6000,27000));}
                    return;
                case evDeterminedStab:
                    castSpell(victim(),transformed?kDeterminedGore:kDeterminedStab);
                    events.schedule(evDeterminedStab,8000);
                    return;
                case evTransformation:
                    talk(kEmoteTransform);
                    talk(kSayTransform);
                    // The triggered Phantom Mammoth lands first: the runtime keeps
                    // one spell slot, and the reference's triggered cast never took
                    // Transformation's (TRIGGERED_IGNORE_CAST_IN_PROGRESS).
                    castSpell(guid,kSummonPhantomTransform,true);
                    castSpell(guid,kTransformation);
                    events.schedule(evTransformation,10000);
                    return;
                default:break;
            }
        }
        doMeleeAttackIfReady();
    }
};

// port 18731 boss_ambassador_hellmaw Outland/Auchindoun/ShadowLabyrinth/boss_ambassador_hellmaw.cpp
/// 3.26 boss_ambassador_hellmaw (Shadow Labyrinth, a BossAI on TYPE_HELLMAW):
/// banished until the instance's TYPE_RITUALISTS is DONE (the Cabal
/// Ritualists dead: instance_shadow_labyrinth's DoAction(1)), then his path.
struct PortAmbassadorHellmaw : LocalBossAI {
    enum : uint32_t { kBanish=30231, kCorrosiveAcid=33551, kFear=33547, kPathStart=1873100, kPathPathing=1873101,
        kTypeRitualists=0 };
    enum : uint8_t { kSayIntro=0, kSayAggro=1, kSayHelp=2, kSaySlay=3, kSayDeath=4 };
    bool isBanished=false;
    using LocalBossAI::LocalBossAI;
    /// Unit::SetImmuneToAll: UNIT_FLAG_IMMUNE_TO_PC | UNIT_FLAG_IMMUNE_TO_NPC.
    void setImmuneToAll(bool on){setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,on);}
    void initializeAI() override {
        reset();
        if(instanceData(kTypeRitualists)!=kLocalBossDone) {
            isBanished=true;sightAggro=false; // MoveInLineOfSight / AttackStart return while banished
            setImmuneToAll(true);
            // m_Events.AddEventAtOffset(500ms): DoCastSelf(SPELL_BANISH, true).
            g.creatureTimedEvent(guid,500,[](Impl& impl,LocalRealmNpc& m,const std::vector<LocalRealmPlayer*>& players){impl.creatureCastSelf(m,kBanish,true,players);});
        }
        else moveWaypoint(kPathStart,false);
    }
    void reset() override {
        _reset();
        isBanished=false;sightAggro=true;
        setImmuneToAll(false);
    }
    void doAction(int32_t param) override {
        if(param!=1)return;
        removeAurasDueToSpell(kBanish);
        talk(kSayIntro); // with DoPlaySoundToSet(SOUND_INTRO 9349), a sound the client plays
        isBanished=false;sightAggro=true;
        setImmuneToAll(false);
        moveWaypoint(kPathStart,false);
    }
    void justEngagedWith(uint64_t) override {
        if(isBanished)return;
        talk(kSayAggro);
        scheduler.schedule(23050,30350,[this](LocalTaskContext& c){doCastVictim(kCorrosiveAcid);c.repeat(23050,30350);})
            .schedule(23000,33000,[this](LocalTaskContext& c){doCastAOE(kFear);c.repeat(23000,33000);});
        if(isHeroic())scheduler.schedule(180000,[this](LocalTaskContext&){doCastSelf(34970,true);}); // 4.1707 IsHeroic(): Enrage 34970 after 3 min
        _justEngagedWith();
    }
    /// The start path's end: 20 s later the repeating patrol (m_Events).
    void pathEndReached(uint32_t pathId) override {
        if(pathId!=kPathStart)return;
        g.creatureTimedEvent(guid,20000,[](Impl& impl,LocalRealmNpc& m,const std::vector<LocalRealmPlayer*>&){impl.npcPatrolStart(m,kPathPathing,true,0);});
    }
    void killedUnit(uint64_t victim) override {if(playerUnit(victim)&&urand(0,1))talk(kSaySlay);}
    void justDied(uint64_t) override {talk(kSayDeath);_justDied();}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        scheduler.update(diff);
        // The swing goes on under Corrosive Acid's cast bar (FindCurrentSpellBySpellId).
        doMeleeAttackIfReady(self->npcCastingSpellId==kCorrosiveAcid&&!self->npcSpellLaunched);
    }
};

// port 20870 boss_zereketh_the_unbound Outland/TempestKeep/arcatraz/boss_zereketh_the_unbound.cpp
/// 3.27 boss_zereketh_the_unbound (The Arcatraz, a BossAI on DATA_ZEREKETH):
/// Void Zone at a random character within 60 yd, Shadow Nova with a line one
/// time in two, Seed of Corruption at a random character within 30 yd (the
/// generic seed: its buffer, then his detonation at the character).
struct PortZereketh : LocalBossAI {
    enum : uint32_t { kVoidZone=36119, kShadowNova=36127, kSeedOfCorruption=36123 };
    enum : uint8_t { kSayAggro=0, kSaySlay=1, kSayShadowNova=2, kSayDeath=3 };
    using LocalBossAI::LocalBossAI;
    void justDied(uint64_t) override {_justDied();talk(kSayDeath);}
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        talk(kSayAggro);
        // Repeat() keeps each task's first duration (TaskContext::Repeat()).
        scheduler.schedule(11000,29000,[this](LocalTaskContext& c){doCastRandomTarget(kVoidZone,0,60.f);c.repeat();})
            .schedule(12000,22000,[this](LocalTaskContext& c){doCastAOE(kShadowNova);if(urand(0,99)<50)talk(kSayShadowNova);c.repeat();})
            .schedule(6000,12000,[this](LocalTaskContext& c){doCastRandomTarget(kSeedOfCorruption,0,30.f);c.repeat(13000,27000);});
    }
    void killedUnit(uint64_t victim) override {if(playerUnit(victim))talk(kSaySlay);}
};

// port 24200 boss_skarvald_the_constructor Northrend/UtgardeKeep/UtgardeKeep/boss_skarvald_dalronn.cpp
/// 3.30 boss_skarvald_the_constructor / boss_dalronn_the_controller (Utgarde
/// Keep, ScriptedAI; the same scripts run the ghosts NPC_SKARVALD_GHOST /
/// NPC_DALRONN_GHOST) and instance_utgarde_keep's DATA_DALRONN_AND_SKARVALD.
/// 4.1707: the heroic Enrage and Summon Skeletons (IsHeroic()) run.
struct UtgardeKeepPair {
    enum : uint32_t { kSkarvald=24200, kDalronn=24201, kDalronnGhost=27389, kSkarvaldGhost=27390,
        kDataPair=1, kDataDalronn=5, kDataSkarvald=6, kDataDalronnGhost=7, kDataSkarvaldGhost=8 };
    /// instance_utgarde_keep::SetData(DATA_DALRONN_AND_SKARVALD): NOT_STARTED
    /// respawns a dead Dalronn (his summons gone first) and a dead Skarvald and
    /// removes both ghosts; DONE removes the ghosts; the state is kept.
    static void setState(LocalCreatureAI& ai,uint32_t state) {
        if(state==kLocalBossNotStarted) {
            if(auto* c=ai.instanceCreature(kDataDalronn);c&&c->dead){ai.doActionOf(*c,-1);c->respawnTimer=0.f;}
            if(auto* c=ai.instanceCreature(kDataSkarvald);c&&c->dead)c->respawnTimer=0.f;
        }
        if(state==kLocalBossNotStarted||state==kLocalBossDone) {
            if(auto* c=ai.instanceCreature(kDataDalronnGhost)){ai.doActionOf(*c,-1);ai.despawnOrUnsummon(*c);}
            if(auto* c=ai.instanceCreature(kDataSkarvaldGhost))ai.despawnOrUnsummon(*c);
        }
        ai.setInstanceData(kDataPair,state);
    }
    /// Unit::SelectNearestTarget(50) (NearestHostileUnitCheck): the nearest
    /// living character within 50 yd the creature's faction is hostile to - a
    /// ghost is NOT_SELECTABLE itself, which does not keep it from attacking.
    static uint64_t nearestTarget(LocalCreatureAI& ai,float range) {
        uint64_t best=0;float bestD=range*range;auto& me=ai.me();
        for(auto* p:ai.players()) {
            if(!p||p->dead||!p->health||p->mapId!=me.mapId||p->instanceId!=me.instanceId)continue;
            if(!(ai.g.factionHostileFn&&ai.g.factionHostileFn(*p,me)))continue;
            const float d=distance2(me.x,me.y,me.z,p->x,p->y,p->z);
            if(d<=bestD){best=p->guid;bestD=d;}
        }
        return best;
    }
    /// The ghost's Reset: AddThreat(0) and AttackStart on the nearest target
    /// (the runtime's threat list keeps a unit with one point).
    static void ghostAttack(LocalCreatureAI& ai) {
        auto& me=ai.me();
        if(const uint64_t t=nearestTarget(ai,50.f)){ai.g.addThreat(me,t,1);if(!me.targetGuid)me.targetGuid=t;}
    }
    /// JustEngagedWith: the other of the pair joins the fight on `who`.
    static void pullMate(LocalCreatureAI& ai,uint32_t mateData,uint64_t who) {
        if(auto* mate=ai.instanceCreature(mateData);mate&&!mate->dead&&!ai.creatureEngaged(*mate)&&who)ai.attackStart(*mate,who);
    }
};
struct PortSkarvald : LocalCreatureAI {
    enum : uint32_t { kCharge=43651, kStoneStrike=48583, kSummonGhost=48613, kGhost=27390, kEnrage=48193, evCharge=1, evStoneStrike=2, evEnrage=3, evMateDied=8 };
    enum : uint8_t { kYellAggro=0, kYellDalDied=1, kYellSkaDiedFirst=2, kYellKill=3, kYellDalDiedFirst=4 };
    using LocalCreatureAI::LocalCreatureAI;
    bool main() const {return entry==UtgardeKeepPair::kSkarvald;}
    void reset() override {
        // SetLootMode(0): lootAllowed below.
        events.reset();
        if(main())UtgardeKeepPair::setState(*this,kLocalBossNotStarted);
        else UtgardeKeepPair::ghostAttack(*this);
    }
    /// Only the last of the pair to die is looted (DATA_UNLOCK_SKARVALD_LOOT).
    bool lootAllowed() override {
        if(!main())return true;
        auto* dalronn=instanceCreature(UtgardeKeepPair::kDataDalronn);
        return dalronn&&dalronn->dead;
    }
    void doAction(int32_t action) override {if(action==1)events.reschedule(evMateDied,3500);}
    void justEngagedWith(uint64_t who) override {
        events.reset();
        events.reschedule(evCharge,5000);
        events.reschedule(evStoneStrike,10000);
        if(isHeroic())events.reschedule(evEnrage,1000); // 4.1707 IsHeroic(): Enrage 48193 once at or below 60 %
        if(main())talk(kYellAggro);
        setInstanceData(UtgardeKeepPair::kDataPair,kLocalBossInProgress);
        UtgardeKeepPair::pullMate(*this,UtgardeKeepPair::kDataDalronn,who);
    }
    void killedUnit(uint64_t) override {if(main())talk(kYellKill);}
    void justDied(uint64_t) override {
        if(!main())return;
        if(auto* dalronn=instanceCreature(UtgardeKeepPair::kDataDalronn)) {
            if(dalronn->dead){talk(kYellSkaDiedFirst);UtgardeKeepPair::setState(*this,kLocalBossDone);return;}
            talk(kYellDalDied);doActionOf(*dalronn,1);
        }
        castSpell(0,kSummonGhost,true);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evMateDied:talk(kYellDalDiedFirst);break;
            case evEnrage:
                if(healthBelowPct(61)){castSpell(guid,kEnrage,true);break;} // GetHealthPct() <= 60
                events.repeat(1000);
                break;
            case evCharge:
                if(const uint64_t target=selectTarget(Select::Random,0,isHeroic()?100.f:30.f,true)) { // 4.1707 IsHeroic() ? 100 : 30 yd
                    resetAllThreat();addThreat(target,10000ull*1000ull); // DoResetThreatList, AddThreat(10000)
                    castSpell(target,kCharge);
                }
                events.repeat(urand(5000,10000));
                break;
            case evStoneStrike:
                if(victim()&&withinMeleeRange(victim())){castSpell(victim(),kStoneStrike);events.repeat(urand(5000,10000));}
                else events.repeat(3000);
                break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};
// port 27390 boss_skarvald_the_constructor Northrend/UtgardeKeep/UtgardeKeep/boss_skarvald_dalronn.cpp
/// NPC_SKARVALD_GHOST (the summon of his death) runs the same script.
struct PortSkarvaldGhost : PortSkarvald { using PortSkarvald::PortSkarvald; };
// port 24201 boss_dalronn_the_controller Northrend/UtgardeKeep/UtgardeKeep/boss_skarvald_dalronn.cpp
struct PortDalronn : LocalCreatureAI {
    enum : uint32_t { kShadowBolt=43649, kDebilitate=43650, kSummonGhost=48612, kGhost=27389, kSummonSkeletons=52611, evShadowBolt=4, evDebilitate=5, evSkeletons=6, evYellAggro=7, evMateDied=8 };
    enum : uint8_t { kYellAggro=0, kYellSkaDied=1, kYellDalDiedFirst=2, kYellKill=3, kYellSkaDiedFirst=4 };
    std::vector<uint64_t> summoned; // SummonList summons
    using LocalCreatureAI::LocalCreatureAI;
    bool main() const {return entry==UtgardeKeepPair::kDalronn;}
    void despawnSummons(){const auto list=summoned;summoned.clear();for(const auto id:list)if(auto* m=g.npc(id))despawnOrUnsummon(*m);}
    void reset() override {
        events.reset();
        despawnSummons(); // summons.DespawnAll
        if(main())UtgardeKeepPair::setState(*this,kLocalBossNotStarted);
        else UtgardeKeepPair::ghostAttack(*this);
    }
    bool lootAllowed() override {
        if(!main())return true;
        auto* skarvald=instanceCreature(UtgardeKeepPair::kDataSkarvald);
        return skarvald&&skarvald->dead;
    }
    void doAction(int32_t action) override {
        if(action==-1)despawnSummons();
        else if(action==1)events.reschedule(evMateDied,3500);
    }
    void justEngagedWith(uint64_t who) override {
        events.reset();
        events.reschedule(evShadowBolt,1000);
        events.reschedule(evDebilitate,5000);
        if(isHeroic())events.reschedule(evSkeletons,10000); // 4.1707 IsHeroic(): Summon Skeletons 52611 at 10 s (20-30 s)
        if(main())events.reschedule(evYellAggro,5000);
        setInstanceData(UtgardeKeepPair::kDataPair,kLocalBossInProgress);
        UtgardeKeepPair::pullMate(*this,UtgardeKeepPair::kDataSkarvald,who);
    }
    void killedUnit(uint64_t) override {if(main())talk(kYellKill);}
    /// summons.Summon and SetInCombatWithZone (his ghost, the heroic skeletons).
    void justSummoned(LocalRealmNpc& summon) override {summoned.push_back(summon.guid);doZoneInCombat(&summon);}
    void justDied(uint64_t) override {
        if(!main())return;
        if(auto* skarvald=instanceCreature(UtgardeKeepPair::kDataSkarvald)) {
            if(skarvald->dead){talk(kYellDalDiedFirst);UtgardeKeepPair::setState(*this,kLocalBossDone);despawnSummons();return;}
            talk(kYellSkaDied);doActionOf(*skarvald,1);
        }
        castSpell(0,kSummonGhost,true);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evYellAggro:talk(kYellAggro);break;
            case evMateDied:talk(kYellSkaDiedFirst);break;
            case evSkeletons:castSpell(0,kSummonSkeletons);events.repeat(urand(20000,30000));break;
            case evShadowBolt:
                if(const uint64_t target=selectTarget(Select::Random,0,40.f,true))castSpell(target,kShadowBolt);
                events.repeat(2000);
                break;
            case evDebilitate:
                if(const uint64_t target=selectTarget(Select::Random,0,45.f,true)){castSpell(target,kDebilitate);events.repeat(urand(5000,10000));}
                else events.repeat(3000);
                break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};
// port 27389 boss_dalronn_the_controller Northrend/UtgardeKeep/UtgardeKeep/boss_skarvald_dalronn.cpp
/// NPC_DALRONN_GHOST (the summon of his death) runs the same script.
struct PortDalronnGhost : PortDalronn { using PortDalronn::PortDalronn; };

// port 17381 boss_the_maker Outland/HellfireCitadel/BloodFurnace/boss_the_maker.cpp
struct PortTheMaker : LocalBossAI {
    enum : uint32_t { kExplodingBeaker=30925, kDomination=30923, kSayAggro=0, kSayKill=1, kSayDie=2 };
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);
        _justEngagedWith();
        scheduler.schedule(6000,[this](LocalTaskContext& c){doCastRandomTarget(kExplodingBeaker);c.repeat(7000,11000);})
            .schedule(120000,[this](LocalTaskContext& c){doCastRandomTarget(kDomination);c.repeat(120000);});
    }
    void killedUnit(uint64_t victim_) override {if(playerUnit(victim_)&&urand(0,1))talk(kSayKill);}
    void justDied(uint64_t) override {talk(kSayDie);_justDied();}
};

// port 18667 boss_blackheart_the_inciter Outland/Auchindoun/ShadowLabyrinth/boss_blackheart_the_inciter.cpp
struct PortBlackheartTheInciter : LocalBossAI {
    enum : uint32_t { kInciteChaos=33676, kInciteChaosB=33684, kCharge=33709, kWarStomp=33707, kLaughter=33722, kInciteTrigger=19300,
        kSayAggro=1, kSaySlay=2, kSayDeath=4 };
    bool inciteChaos=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        _reset();
        setUnitFlag(kLocalUnitFlagImmuneToPc,false); // SetImmuneToPC(false)
        inciteChaos=false;
    }
    void killedUnit(uint64_t victim_) override {if(playerUnit(victim_)&&urand(0,1))talk(kSaySlay);}
    void justDied(uint64_t) override {talk(kSayDeath);_justDied();}
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);
        _justEngagedWith();
        callForHelp(); // CallForHelp(100.0f)
        scheduler.schedule(24000,[this](LocalTaskContext& c){
            doCastAOE(kInciteChaos);
            doCastSelf(kLaughter,true);
            // Every player on the threat list gets a trigger at its feet that charms it.
            uint32_t inciteTriggerId=kInciteTrigger;
            const auto threat=self->threat;
            for(const auto& e:threat)if(auto* p=playerUnit(e.guid))
                if(auto* trigger=summon(inciteTriggerId++,p->x,p->y,p->z,p->orientation,kLocalSummonTimed,15000))castSpellBy(*trigger,p->guid,kInciteChaosB,true);
            resetAllThreat(); // DoResetThreatList
            setUnitFlag(kLocalUnitFlagImmuneToPc,true);
            inciteChaos=true;
            c.delayAll(15000);
            c.repeat(50000,70000);
            c.schedule(15000,[this](LocalTaskContext&){setUnitFlag(kLocalUnitFlagImmuneToPc,false);inciteChaos=false;});
        }).schedule(15000,[this](LocalTaskContext&){setUnitFlag(kLocalUnitFlagImmuneToPc,false);inciteChaos=false;})
          .schedule(30000,50000,[this](LocalTaskContext& c){doCastRandomTarget(kCharge);c.repeat(30000,50000);})
          .schedule(16950,26350,[this](LocalTaskContext& c){doCastAOE(kWarStomp);c.repeat(16950,26350);});
    }
    // SelectTargetFromPlayerList(100.0f): a living player of the map within 100 yd.
    bool playerWithin100() {
        for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==self->mapId&&p->instanceId==self->instanceId&&
            distance2(self->x,self->y,self->z,p->x,p->y,p->z)<=100.f*100.f)return true;
        return false;
    }
    void enterEvadeMode() override {
        if(inciteChaos&&playerWithin100())return;
        LocalCreatureAI::enterEvadeMode(); // CreatureAI::EnterEvadeMode
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim()&&!inciteChaos)return;
        scheduler.update(diff);
        if(inciteChaos)return;
        doMeleeAttackIfReady();
    }
};

// port 10506 boss_kirtonos_the_herald EasternKingdoms/Scholomance/boss_kirtonos_the_herald.cpp
/// The brazier's summon (instance_scholomance SetData IN_PROGRESS -> DoAction): the
/// flight along his path, the landing and the fight in his two shapes. The staff
/// (UNIT_VIRTUAL_ITEM_SLOT_ID) and the flying flags are presentation only here.
struct PortKirtonosTheHerald : LocalCreatureAI {
    enum : uint32_t { kSwoop=18144, kWingFlap=12882, kPierceArmor=6016, kDisarm=8379, kTransform=16467, kShadowBoltVolley=17228,
        kCurseOfTongues=12889, kDominateMind=14515, kTransformVisual=24085,
        intro1=1, intro2, intro3, intro4, intro5, intro6, evSwoop=7, evWingFlap, evPierceArmor, evDisarm, evShadowBoltVolley,
        evCurseOfTongues, evDominateMind, evTransform, kPointLand=14, kPath=105061, kEmoteSummoned=0, kDataKirtonos=0 };
    int transformsCount=0;
    LocalBossEventMap events2;
    using LocalCreatureAI::LocalCreatureAI;
    void justEngagedWith(uint64_t) override {
        transformsCount=0;
        events.reset();
        events.schedule(evShadowBoltVolley,2000);events.schedule(evCurseOfTongues,6000);events.schedule(evTransform,20000);
    }
    void justDied(uint64_t) override {setInstanceData(kDataKirtonos,kLocalBossDone);}
    void enterEvadeMode() override {setInstanceData(kDataKirtonos,kLocalBossFail);despawnOrUnsummon(me());}
    void movementInform(uint32_t type,uint32_t id) override {
        if(type==kLocalMotionWaypoint&&id==kPointLand){
            events2.schedule(intro2,1500);events2.schedule(intro3,2500);events2.schedule(intro4,5500);
            events2.schedule(intro5,6500);events2.schedule(intro6,11500);
        }
    }
    void doAction(int32_t action) override {
        if(action!=int32_t(kLocalBossInProgress))return;
        events2.reset();events2.schedule(intro1,1000);
        setReactState(0);
        setUnitFlag(kLocalUnitFlagNonAttackable,true);
        setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,true); // SetImmuneToAll(true)
    }
    void updateAI(uint32_t diff) override {
        events2.update(diff);
        switch(events2.execute()) {
            case intro1:moveWaypoint(kPath,false);talk(kEmoteSummoned);break;
            case intro2:movePoint(0,299.4884f,92.76137f,105.6335f);break;
            case intro3:setFacing(0.01745329f);break;
            case intro4:castSpell(guid,kTransform,true);break; // SetWalk, SetCanFly(false), SetDisableGravity(false)
            case intro5: // HandleEmoteCommand(EMOTE_ONESHOT_ROAR), the staff
                setUnitFlag(kLocalUnitFlagNonAttackable,false);
                setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);
                setReactState(2);break;
            case intro6:if(!engaged())movePoint(0,314.8673f,90.30210f,101.6459f);break;
            default:break;
        }
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evSwoop:castSpell(victim(),kSwoop);events.schedule(evSwoop,15000);break;
            case evWingFlap:castSpell(guid,kWingFlap);events.schedule(evWingFlap,13000);break;
            case evPierceArmor:castSpell(victim(),kPierceArmor);events.schedule(evPierceArmor,12000);break;
            case evDisarm:castSpell(victim(),kDisarm);events.schedule(evDisarm,11000);break;
            case evShadowBoltVolley:castSpell(guid,kShadowBoltVolley);events.schedule(evShadowBoltVolley,10000);break;
            case evCurseOfTongues:castSpell(guid,kCurseOfTongues);events.schedule(evCurseOfTongues,20000);break;
            case evDominateMind:
                if(const uint64_t t=selectTarget(Select::Random,0,20.f,true,false))castSpell(t,kDominateMind);
                break;
            case evTransform:
                ++transformsCount;
                if(unitHasAura(guid,kTransform)) {
                    events.reset();
                    events.schedule(evSwoop,4000);events.schedule(evWingFlap,7000);events.schedule(evPierceArmor,11000);events.schedule(evDisarm,15000);
                    castSpell(guid,kTransformVisual,true); // the shape-shift animation before the aura goes
                    removeAurasDueToSpell(kTransform);
                } else {
                    events.reset();
                    events.schedule(evShadowBoltVolley,2000);events.schedule(evCurseOfTongues,6000);events.schedule(evWingFlap,13000);
                    castSpell(guid,kTransform,true);
                    if((transformsCount-2)%4==0)events.schedule(evDominateMind,urand(4000,8000)); // every 2nd caster form
                }
                events.schedule(evTransform,20000);
                break;
            default:break;
        }
        doZoneInCombat();
        doMeleeAttackIfReady();
    }
};

// port 20886 boss_wrath_scryer_soccothrates Outland/TempestKeep/arcatraz/boss_wrath_scryer_soccothrates.cpp
// Wrath-Scryer Soccothrates: Fel Immolation at the reset, the prefight
// conversation with Dalliah when a character comes within 70 yd (unless she is
// already dead), Knock Away with the charge and seven Felfire bursts, Felfire
// Shock at the victim; the rival's lines at her 25 %, his pull and his death.
struct PortWrathScryerSoccothrates : LocalBossAI {
    enum : uint32_t { kFelImmolation=36051, kFelfireShock=35759, kKnockAway=36512, kFelfire=35769, kCharge=35754,
        kDataDalliah=1, kEventPrefight1=3, kEventPrefight2, kEventPrefight3, kEventPrefight4, kEventPrefight5, kEventPrefight6,
        kEventPrefight7, kEventPrefight8, kEventPrefight9 };
    enum : uint8_t { kSayAggro=1, kSaySlay=2, kSayKnockAway=3, kSayDeath=4, kSayConvo1=7, kSayConvo2=8, kSayConvo3=9, kSayConvo4=10,
        kDalliahAggroSoccothratesFirst=0, kDalliah25=6, kDalliahRivalDied=7, kDalliahConvo1=8, kDalliahConvo2=9, kDalliahConvo3=10 };
    bool preFight=false;
    LocalBossEventMap events2;
    PortWrathScryerSoccothrates(Impl& owner,LocalRealmNpc& n):LocalBossAI(owner,n) {
        preFight=n.instanceId&&owner.bossState(n.instanceId,kDataDalliah)==kLocalBossDone;
        n.npcSightDistance=70; // IsWithinDistInMap(who, 70.0f)
    }
    LocalRealmNpc* dalliah(){return instanceCreature(kDataDalliah);}
    void reset() override {
        _reset();
        events2.reset();
        doCastSelf(kFelImmolation,true);
        scheduleHealthCheck({25},[this]{if(auto* d=dalliah();d&&!d->dead)talkOf(*d,kDalliah25);});
    }
    /// CreatureAI::Talk(group, delay): the line after the delay, if the speaker still lives.
    void talkLater(LocalRealmNpc& m,uint8_t group,uint32_t delayMs) {
        g.creatureTimedEvent(m.guid,delayMs,[group](Impl& impl,LocalRealmNpc& who,const std::vector<LocalRealmPlayer*>& players){
            if(impl.content->creatureText(who.entry,group))impl.smartSpeak(who.guid,group,0,players);});
    }
    void justDied(uint64_t) override {
        _justDied();
        talk(kSayDeath);
        if(auto* d=dalliah();d&&!d->dead&&!creatureEngaged(*d))talkLater(*d,kDalliahRivalDied,6000);
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        events2.reset();
        talk(kSayAggro);
        if(auto* d=dalliah();d&&!d->dead&&!creatureEngaged(*d))talkLater(*d,kDalliahAggroSoccothratesFirst,6000);
        scheduler.schedule(30000,35000,[this](LocalTaskContext& c){
            scheduler.delayAll(5000);
            castSpell(0,kKnockAway);
            talk(kSayKnockAway); // with EMOTE_ONESHOT_POINT
            scheduler.schedule(4600,[this](LocalTaskContext&){
                doCastAOE(kCharge);
                doCastSelf(kFelfire,true);
                scheduler.schedule(300,[this](LocalTaskContext& c2){
                    doCastAOE(kFelfire,true);
                    if(c2.repeatCounter()<=6)c2.repeat();
                });
            });
            c.repeat(20000,35000);
        }).schedule(8500,22000,[this](LocalTaskContext& c){doCastVictim(kFelfireShock);c.repeat();});
    }
    void killedUnit(uint64_t victim_) override {if(playerUnit(victim_))talk(kSaySlay);}
    void moveInLineOfSight(uint64_t who) override {
        if(!preFight&&playerUnit(who)&&withinDist(who,70.f)) {
            talk(kSayConvo1);
            events2.schedule(kEventPrefight1,2000);
            preFight=true;
        }
    }
    void updateAI(uint32_t diff) override {
        events2.update(diff);
        switch(events2.execute()) {
            case kEventPrefight1:if(auto* d=dalliah())talkOf(*d,kDalliahConvo1);events2.schedule(kEventPrefight2,3000);break;
            case kEventPrefight2:talk(kSayConvo2);events2.schedule(kEventPrefight3,3000);break;
            case kEventPrefight3:if(auto* d=dalliah())talkOf(*d,kDalliahConvo2);events2.schedule(kEventPrefight4,6000);break;
            case kEventPrefight4:talk(kSayConvo3);events2.schedule(kEventPrefight5,2000);break;
            case kEventPrefight5:if(auto* d=dalliah())talkOf(*d,kDalliahConvo3);events2.schedule(kEventPrefight6,3000);break;
            case kEventPrefight6:talk(kSayConvo4);events2.schedule(kEventPrefight7,2000);break;
            case kEventPrefight7:if(auto* d=dalliah())g.npcMovePoint(*d,0,118.6048f,96.84852f,22.44115f);events2.schedule(kEventPrefight8,4000);break;
            case kEventPrefight8:movePoint(0,122.1035f,192.7203f,22.44115f);events2.schedule(kEventPrefight9,4000);break;
            case kEventPrefight9:
                if(auto* d=dalliah()) {
                    d->orientation=std::atan2(self->y-d->y,self->x-d->x);
                    g.npcSetUnitFlags(*d,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);
                    self->orientation=std::atan2(d->y-self->y,d->x-self->x);
                    setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);
                    d->homeX=d->x;d->homeY=d->y;d->homeZ=d->z;d->orientation=1.51737f;
                    setHomeHere();self->orientation=4.725722f;
                }
                break;
            default:break;
        }
        if(!updateVictim())return;
        scheduler.update(diff);
        doMeleeAttackIfReady();
    }
};

// port 20977 npc_millhouse_manastorm Outland/TempestKeep/arcatraz/arcatraz.cpp
// Millhouse Manastorm: released by the Warden's second pod; his intro
// (water, Ice Armor, Arcane Intellect), then he walks to his place and fights
// every hostile creature within 30 yd from 20 yd away: Fireball, Arcane
// Missiles or Frostbolt, Pyroblast every 30 s, Ice Block once at half health.
struct PortMillhouseManastorm : LocalCreatureAI {
    enum : uint32_t { kConjureWater=36879, kArcaneIntellect=36880, kIceArmor=36881, kArcaneMissiles=33832, kFireball=14034,
        kFrostbolt=15497, kPyroblast=33975, kIceblock=36911, kTeleportVisual=35517,
        kEventIntro1=1, kEventIntro2, kEventIntro3, kEventIntro4, kEventIntro5, kEventIntro6, kEventIntro7, kEventIntro8, kEventIntro9,
        kEventSearchFight=10, kEventTeleportVisual=11, kEventCheckHealth=20, kEventPyroblast=21, kEventBaseSpell=22 };
    enum : uint8_t { kSayIntro1=0, kSayIntro2=1, kSayWater=2, kSayBuffs=3, kSayDrink=4, kSayReady=5, kSayKill=6, kSayPyro=7,
        kSayIceblock=8, kSayLowHp=9, kSayDeath=10, kSayIntro3=12, kSayIntro4=13 };
    LocalBossEventMap events2;
    bool usedIceblock=false;
    using LocalCreatureAI::LocalCreatureAI;
    void setImmuneToAll(bool on){setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,on);}
    void initializeAI() override {
        reset();
        setReactState(0); // REACT_PASSIVE
        setImmuneToAll(true);
        events2.reset();
        events2.schedule(kEventTeleportVisual,0);
        events2.schedule(kEventIntro1,3000);
    }
    void reset() override {events.reset();usedIceblock=false;}
    void killedUnit(uint64_t) override {talk(kSayKill);}
    void justDied(uint64_t) override {talk(kSayDeath);}
    void justEngagedWith(uint64_t) override {
        events.schedule(kEventCheckHealth,1000);
        events.schedule(kEventPyroblast,30000);
        events.schedule(kEventBaseSpell,2000);
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalCreatureAI::damageTaken(attacker,damage);
        if(healthBelowPctDamaged(50,damage)&&!usedIceblock){usedIceblock=true;talk(kSayIceblock);doCastSelf(kIceblock,true);}
    }
    /// SelectNearbyTarget(nullptr, 30): a hostile creature within 30 yd the creature may fight.
    LocalRealmNpc* nearbyEnemy(float range) {
        std::vector<LocalRealmNpc*> list;
        for(auto& m:g.npcs)if(&m!=self&&g.npcsCanFight(*self,m)&&distance2(self->x,self->y,self->z,m.x,m.y,m.z)<=range*range)list.push_back(&m);
        if(list.empty())return nullptr;
        return list[urand(0,uint32_t(list.size()-1))];
    }
    void updateAI(uint32_t diff) override {
        events2.update(diff);
        switch(events2.execute()) {
            case kEventTeleportVisual:doCastSelf(kTeleportVisual,true);break;
            case kEventIntro1:talk(kSayIntro1);events2.schedule(kEventIntro2,18000);break;
            case kEventIntro2:talk(kSayIntro2);events2.schedule(kEventIntro3,8000);break;
            case kEventIntro3:talk(kSayIntro3);events2.schedule(kEventIntro4,6000);break;
            case kEventIntro4:talk(kSayIntro4);events2.schedule(kEventIntro5,8000);break;
            case kEventIntro5:talk(kSayWater);doCastSelf(kConjureWater);events2.schedule(kEventIntro6,7000);break;
            case kEventIntro6:talk(kSayBuffs);doCastSelf(kIceArmor);events2.schedule(kEventIntro7,7000);break;
            case kEventIntro7:talk(kSayDrink);doCastSelf(kArcaneIntellect);events2.schedule(kEventIntro8,7000);break;
            case kEventIntro8:talk(kSayReady);movePoint(1,445.82f,-158.38f,43.067f);events2.schedule(kEventIntro9,5000);break;
            case kEventIntro9:
                setFacing(3.14159265f*1.5f);
                setHomeHere();
                setImmuneToAll(false);
                setReactState(2); // REACT_AGGRESSIVE
                events2.schedule(kEventSearchFight,1000);
                break;
            case kEventSearchFight:
                if(!engaged()&&!self->smartEvadeRequested)
                    if(auto* target=nearbyEnemy(30.f)){attackStart(*self,target->guid);g.smartSetRangeMode(*self,true,20.f);} // AttackStart: MoveChase(who, 20.0f)
                events2.schedule(kEventSearchFight,1000);
                break;
            default:break;
        }
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case kEventCheckHealth:
                if(healthBelowPct(20)){talk(kSayLowHp);break;}
                events.schedule(kEventCheckHealth,1000);
                break;
            case kEventPyroblast:talk(kSayPyro);doCastVictim(kPyroblast);events.schedule(kEventPyroblast,30000);break;
            case kEventBaseSpell:
                switch(urand(0,2)) {
                    case 0:doCastVictim(kFireball);events.schedule(kEventBaseSpell,4000);break;
                    case 1:doCastVictim(kArcaneMissiles);events.schedule(kEventBaseSpell,9000);break;
                    default:doCastVictim(kFrostbolt);events.schedule(kEventBaseSpell,4000);break;
                }
                break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// port 20904 npc_warden_mellichar Outland/TempestKeep/arcatraz/arcatraz.cpp
// Warden Mellichar (BossAI DATA_WARDEN_MELLICHAR): the first hit of a
// character (no damage: he takes none) starts the release of the five stasis
// pods - a wave from each of the first four (Blazing Trickster or Phase-Hunter,
// Millhouse Manastorm, Akkiris or Sulfuron, Twilight or Blackwing Drakonaar),
// the next pod opening when the wave's creature dies (instance SetData DONE) -
// then Harbinger Skyriss from the fifth. Without a character within 100 yd he
// evades and the event starts over. He never attacks; at Skyriss's death he dies.
struct PortWardenMellichar : LocalBossAI {
    enum : uint32_t { kTrickster=20905, kPhaseHunter=20906, kMillhouse=20977, kAkkiris=20908, kSulfuron=20909, kTwDrak=20910, kBlDrak=20911,
        kSkyriss=20912, kTargetAlpha=36858, kTargetBeta=36854, kTargetDelta=36856, kTargetGamma=36857, kTargetOmega=36852,
        kBubbleVisual=36849, kMindRend=36859, kTeleportVisual=35517, kQuestTenacity=10886, kDataWarden=3,
        kDataWarden1=5, kDataWarden2=6, kDataWarden3=7, kDataWarden4=8, kDataWarden5=9, kWardensShield=184802, kDynFlagDead=0x20,
        kEventCheckPlayers=1, kEventIntro1=2, kEventIntro2, kEventIntro3, kEventIntro4, kEventIntro5, kEventIntro6, kEventIntro7,
        kEventIntro8, kEventIntro9, kEventIntro10, kEventIntro11, kEventIntro12, kEventIntro13, kEventIntro14, kEventIntro15,
        kEventIntro16, kEventIntro17, kEventIntro18, kEventIntro19, kEventIntro20, kEventIntro21, kEventIntro22, kEventIntro23,
        kEventIntro24, kEventIntro25, kEventIntro26, kEventIntro27, kEventIntro28, kEventIntro29 };
    enum : uint8_t { kYellIntro1=0, kYellIntro2=1, kYellRelease1=2, kYellRelease2A=3, kYellRelease2B=4, kYellRelease3=5, kYellRelease4=6,
        kYellWelcome=7, kSayHarbingerIntro=0, kSayMillhouseComplete=11 };
    PortWardenMellichar(Impl& owner,LocalRealmNpc& n):LocalBossAI(owner,n){sightAggro=false;} // MoveInLineOfSight: nothing
    void setImmuneToAll(bool on){setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,on);}
    void shield(bool open){g.instanceHandleGameObject(self->mapId,self->instanceId,kWardensShield,open);}
    LocalRealmNpc* summoned(uint32_t entry_) {
        for(const auto id:summons)if(auto* m=g.npc(id);m&&m->entry==entry_&&!m->npcUnsummoned)return m;
        return nullptr;
    }
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);} // summons.Summon(summon)
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {
        if(s.entry!=kSkyriss)return;
        g.npcKillSelf(me(),players());
        setBossState(kDataWarden,kLocalBossDone);
        if(auto* millhouse=summoned(kMillhouse)) {
            // InstanceScript::DoCastSpellOnPlayers(SPELL_QID10886): SPELL_EFFECT_QUEST_COMPLETE of Trial of the Naaru: Tenacity.
            if(isHeroic())for(auto* p:players())if(p&&p->mapId==self->mapId&&p->instanceId==self->instanceId) // 4.1707 IsHeroic() (the helper)
                g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|(kQuestTenacity&~kLocalPendingQuestEvent),0,1});
            talkBy(*millhouse,kSayMillhouseComplete);
            g.npcSetFlags(*millhouse,1u); // ReplaceAllNpcFlags(UNIT_NPC_FLAG_GOSSIP)
        }
    }
    void justEngagedWith(uint64_t) override {}
    void justDied(uint64_t) override {}
    void reset() override {
        _reset();
        setImmuneToAll(false);
        self->npcDynamicFlags&=~kDynFlagDead; // RemoveDynamicFlag(UNIT_DYNFLAG_DEAD)
        castSpell(0,kTargetOmega);
        shield(true);
        setBossState(kDataWarden,kLocalBossNotStarted);
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        uint64_t owner=attacker;
        if(auto* v=g.pet(attacker))owner=v->ownerGuid;
        if(playerUnit(owner)&&damage>0&&bossState(kDataWarden)!=kLocalBossInProgress) {
            interruptNonMeleeSpells();
            setImmuneToAll(true);
            events.schedule(kEventIntro1,1500);
            events.schedule(kEventCheckPlayers,1000);
            setBossState(kDataWarden,kLocalBossInProgress);
        }
        damage=0;
    }
    void setData(uint32_t type,uint32_t data) override {
        if(data==kLocalBossFail){LocalCreatureAI::enterEvadeMode();return;}
        if(data!=kLocalBossDone)return;
        switch(type) {
            case kDataWarden1:events.schedule(kEventIntro8,2000);break;
            case kDataWarden3:events.schedule(kEventIntro19,2000);break;
            case kDataWarden4:events.schedule(kEventIntro24,2000);break;
            default:break;
        }
    }
    bool playerWithin(float range) {
        for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==self->mapId&&p->instanceId==self->instanceId&&
            distance2(self->x,self->y,self->z,p->x,p->y,p->z)<=range*range)return true;
        return false;
    }
    void setInstance(uint32_t type,uint32_t data){setInstanceData(type,data);}
    void updateAI(uint32_t diff) override {
        events.update(diff);
        switch(events.execute()) {
            case kEventCheckPlayers:
                if(!playerWithin(100.f)){LocalCreatureAI::enterEvadeMode();return;}
                events.schedule(kEventCheckPlayers,1000);
                break;
            case kEventIntro1:talk(kYellIntro1);setFacing(3.14159265f/2.f);castSpell(guid,kBubbleVisual);events.schedule(kEventIntro2,1400);break;
            case kEventIntro2:shield(false);events.schedule(kEventIntro3,20000);break;
            case kEventIntro3:talk(kYellIntro2);events.schedule(kEventIntro4,5000);break;
            case kEventIntro4:setFacing(0.5f);castSpell(0,kTargetAlpha);events.schedule(kEventIntro5,2000);break;
            case kEventIntro5:setInstance(kDataWarden1,kLocalBossInProgress);events.schedule(kEventIntro6,3000);break;
            case kEventIntro6:setFacing(3.14159265f*1.5f);castSpell(0,kTargetOmega);events.schedule(kEventIntro7,5000);break;
            case kEventIntro7:summon(urand(0,1)?kPhaseHunter:kTrickster,478.326f,-148.505f,42.56f,3.19f,kLocalSummonManual,0);break; // wait for the kill
            case kEventIntro8:talk(kYellRelease1);interruptNonMeleeSpells();setFacing(2.6f);events.schedule(kEventIntro10,4000);break;
            case kEventIntro10:castSpell(0,kTargetBeta);events.schedule(kEventIntro11,2000);break;
            case kEventIntro11:talk(kYellRelease2A);setInstance(kDataWarden2,kLocalBossInProgress);events.schedule(kEventIntro12,2000);break;
            case kEventIntro12:setFacing(3.14159265f*1.5f);castSpell(0,kTargetOmega);events.schedule(kEventIntro13,6000);break;
            case kEventIntro13:summon(kMillhouse,413.292f,-148.378f,42.56f,6.27f,kLocalSummonManual,0);events.schedule(kEventIntro14,14000);break;
            case kEventIntro14:talk(kYellRelease2B);interruptNonMeleeSpells();setFacing(3.3f);events.schedule(kEventIntro15,5000);break;
            case kEventIntro15:castSpell(0,kTargetDelta);events.schedule(kEventIntro16,2000);break;
            case kEventIntro16:setInstance(kDataWarden3,kLocalBossInProgress);events.schedule(kEventIntro17,2000);break;
            case kEventIntro17:setFacing(3.14159265f*1.5f);castSpell(0,kTargetOmega);events.schedule(kEventIntro18,6000);break;
            case kEventIntro18:summon(urand(0,1)?kSulfuron:kAkkiris,420.179f,-174.396f,42.58f,0.02f,kLocalSummonManual,0);break; // wait for the kill
            case kEventIntro19:talk(kYellRelease3);interruptNonMeleeSpells();setFacing(6.05f);events.schedule(kEventIntro20,4000);break;
            case kEventIntro20:castSpell(0,kTargetGamma);events.schedule(kEventIntro21,2000);break;
            case kEventIntro21:setInstance(kDataWarden4,kLocalBossInProgress);events.schedule(kEventIntro22,2000);break;
            case kEventIntro22:setFacing(3.14159265f*1.5f);castSpell(0,kTargetOmega);events.schedule(kEventIntro23,6000);break;
            case kEventIntro23:summon(urand(0,1)?kBlDrak:kTwDrak,471.795f,-174.58f,42.58f,3.06f,kLocalSummonManual,0);break; // wait for the kill
            case kEventIntro24:setInstance(kDataWarden5,kLocalBossInProgress);talk(kYellRelease4);interruptNonMeleeSpells();events.schedule(kEventIntro25,8000);break;
            case kEventIntro25:
                if(auto* skyriss=summon(kSkyriss,445.763f,-191.639f,44.64f,1.60f,kLocalSummonManual,0)) {
                    g.npcSetUnitFlags(*skyriss,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,true);
                    castSpellBy(*skyriss,skyriss->guid,kTeleportVisual,true);
                }
                events.schedule(kEventIntro26,1000);
                break;
            case kEventIntro26:if(auto* s=summoned(kSkyriss))talkBy(*s,kSayHarbingerIntro);events.schedule(kEventIntro27,23000);break;
            case kEventIntro27:talk(kYellWelcome);events.schedule(kEventIntro28,5000);break;
            case kEventIntro28:
                shield(true);
                if(auto* s=summoned(kSkyriss))castSpellBy(*s,0,kMindRend);
                events.schedule(kEventIntro29,4000);
                break;
            case kEventIntro29:
                events.reset();
                self->npcDynamicFlags|=kDynFlagDead; // SetDynamicFlag(UNIT_DYNFLAG_DEAD); UNIT_FLAG2_FEIGN_DEATH is presentation only here
                if(auto* s=summoned(kSkyriss))g.npcSetUnitFlags(*s,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);
                // AttackStart(player) is the Warden's own, which does nothing.
                break;
            default:break;
        }
    }
};

// port 20912 boss_harbinger_skyriss Outland/TempestKeep/arcatraz/boss_harbinger_skyriss.cpp
// Harbinger Skyriss (BossAI DATA_WARDEN_MELLICHAR): his illusions at
// 66 % and 33 % (they keep that share of their health, and he stands where the
// image appeared), Mind Rend, Fear (his line), Domination of a non-tank (his
// line), heroic Mana Burn at a mana user within 40 yd. On evade the Warden
// starts over and he leaves.
struct PortHarbingerSkyriss : LocalBossAI {
    enum : uint32_t { kFear=39415, kMindRend=36924, kDomination=37162, kManaBurn=39020, kIllusion66=36931, kIllusion33=36932,
        kSkyriss66=21466, kDataWarden=3 };
    enum : uint8_t { kSayIntro=0, kSayAggro=1, kSayKill=2, kSayMind=3, kSayFear=4, kSayImage=5, kSayDeath=6 };
    using LocalBossAI::LocalBossAI;
    void reset() override {
        _reset();
        scheduleHealthCheck({66},[this]{talk(kSayImage);doCastSelf(kIllusion66,true);});
        scheduleHealthCheck({33},[this]{talk(kSayImage);doCastSelf(kIllusion33,true);});
    }
    void enterEvadeMode() override {
        _enterEvadeMode();
        // instance->DoRespawnCreature(DATA_WARDEN_MELLICHAR, true): the Warden returns to his reset.
        if(auto* warden=instanceCreature(kDataWarden))if(auto* ai=g.ensureCreatureAI(*warden,players()))ai->enterEvadeMode();
        despawnOrUnsummon(me());
    }
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);
        setInCombatWithZone();
        scheduler.schedule(10000,[this](LocalTaskContext& c){doCastRandomTarget(kMindRend,0,50.f);c.repeat(10000);})
            .schedule(15000,[this](LocalTaskContext& c){if(doCastRandomTarget(kFear,1,20.f))talk(kSayFear);c.repeat(25000);})
            .schedule(30000,[this](LocalTaskContext& c){if(doCastRandomTarget(kDomination,0,30.f,true,false,false))talk(kSayMind);c.repeat();});
        if(isHeroic()) // 4.1707 IsHeroic() (the helper)
            scheduler.schedule(25000,[this](LocalTaskContext& c){
                // SelectTarget(Random, 0, PowerUsersSelector(me, POWER_MANA, 40.0f, false)).
                std::vector<uint64_t> list;
                for(const auto& e:self->threat)if(auto* p=playerUnit(e.guid);p&&!p->dead&&p->resourceType==LocalResourceType::Mana&&withinDist(p->guid,40.f))list.push_back(p->guid);
                if(!list.empty())castSpell(list[urand(0,uint32_t(list.size()-1))],kManaBurn);
                c.repeat(30000);
            });
    }
    void justDied(uint64_t) override {_justDied();talk(kSayDeath);}
    void justSummoned(LocalRealmNpc& s) override {
        s.health=uint32_t(uint64_t(s.maxHealth)*(s.entry==kSkyriss66?66u:33u)/100u);
        self->x=s.x;self->y=s.y;self->z=s.z;self->orientation=s.orientation; // me->UpdatePosition(*summon, true)
        LocalBossAI::justSummoned(s);
    }
    void killedUnit(uint64_t victim_) override {if(playerUnit(victim_))talk(kSayKill);}
};

// the Ring of Law's champions (BossAI, events only; their EventMap timers are
// a fifth of the repeat at the pull, the repeat ±2 s).
struct PortRingChampion : LocalBossAI {
    using LocalBossAI::LocalBossAI;
    float victimDistance2d() {float x,y,z;if(!unitPosition(victim(),x,y,z))return 1e9f;return std::sqrt((x-self->x)*(x-self->x)+(y-self->y)*(y-self->y));}
    uint32_t around(uint32_t ms){return urand(ms-2000,ms+2000);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()){executeEvent(id);if(casting())return;}
        doMeleeAttackIfReady();
    }
};
// port 9027 boss_gorosh_the_dervish EasternKingdoms/BlackrockMountain/BlackrockDepths/boss_gorosh_the_dervish.cpp
struct PortGorosh : PortRingChampion {
    enum : uint32_t { kWhirlwind=15589, kMortalStrike=15708, kBloodlust=21049, kTimerWhirlwind=12000, kTimerMortal=22000, kTimerBloodlust=30000 };
    using PortRingChampion::PortRingChampion;
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        events.schedule(kWhirlwind,kTimerWhirlwind/5);events.schedule(kMortalStrike,kTimerMortal/5);events.schedule(kBloodlust,kTimerBloodlust/5);
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
            case kWhirlwind:
                if(victimDistance2d()<10.f){doCastVictim(kWhirlwind);events.schedule(kWhirlwind,around(kTimerWhirlwind));}
                else events.schedule(kWhirlwind,around(kTimerWhirlwind)/3); // reschedule sooner
                break;
            case kMortalStrike:doCastVictim(kMortalStrike);events.schedule(kMortalStrike,around(kTimerMortal));break;
            case kBloodlust:doCastSelf(kBloodlust);events.schedule(kBloodlust,around(kTimerBloodlust));break;
            default:break;
        }
    }
};
// port 9028 boss_grizzle EasternKingdoms/BlackrockMountain/BlackrockDepths/boss_grizzle.cpp
struct PortGrizzle : PortRingChampion {
    enum : uint32_t { kGroundTremor=6524, kFrenzy=8269, kTimerTremor=10000, kTimerFrenzy=15000 };
    enum : uint8_t { kEmoteFrenzyKill=0 };
    using PortRingChampion::PortRingChampion;
    void justEngagedWith(uint64_t) override {_justEngagedWith();events.schedule(kGroundTremor,kTimerTremor/5);events.schedule(kFrenzy,kTimerFrenzy/5);}
    void executeEvent(uint32_t id) override {
        switch(id) {
            case kGroundTremor:
                if(victimDistance2d()<10.f){doCastVictim(kGroundTremor);events.schedule(kGroundTremor,around(kTimerTremor));}
                else events.schedule(kGroundTremor,around(kTimerTremor)/3);
                break;
            case kFrenzy:doCastSelf(kFrenzy);events.schedule(kFrenzy,around(kTimerFrenzy));talk(kEmoteFrenzyKill);break;
            default:break;
        }
    }
};
// port 9029 boss_eviscerator EasternKingdoms/BlackrockMountain/BlackrockDepths/boss_eviscerator.cpp
// DamageTaken's SPELL_SCHOOL_MASK_MAGIC test has no school here: the ready Spell Shield answers the next damage.
struct PortEviscerator : PortRingChampion {
    enum : uint32_t { kShadowboltVolley=15245, kRend=14331, kShield=7121, kTimerVolley=7000, kTimerRend=20000, kTimerShield=12000 };
    bool spellShieldReady=false;
    using PortRingChampion::PortRingChampion;
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        events.schedule(kShadowboltVolley,kTimerVolley/5);events.schedule(kRend,kTimerRend/5);events.schedule(kShield,kTimerShield/5);
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        PortRingChampion::damageTaken(attacker,damage);
        if(spellShieldReady&&damage){doCastSelf(kShield);spellShieldReady=false;events.schedule(kShield,kTimerShield);}
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
            case kShadowboltVolley:doCastVictim(kShadowboltVolley);events.schedule(kShadowboltVolley,around(kTimerVolley));break;
            case kRend:doCastVictim(kRend);events.schedule(kRend,around(kTimerRend));break;
            case kShield:spellShieldReady=true;break;
            default:break;
        }
    }
};
// port 9030 boss_okthor EasternKingdoms/BlackrockMountain/BlackrockDepths/boss_okthor.cpp
struct PortOkthor : PortRingChampion {
    enum : uint32_t { kArcaneBolt=13748, kArcaneExplosion=1467, kPolymorph=15534, kSlow=19137, kTimerBolt=7000, kTimerExplosion=24000,
        kTimerPolymorph=12000, kTimerSlow=15000 };
    using PortRingChampion::PortRingChampion;
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        events.schedule(kArcaneBolt,kTimerBolt/5);events.schedule(kArcaneExplosion,kTimerExplosion/5);
        events.schedule(kPolymorph,kTimerPolymorph/5);events.schedule(kSlow,500);
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
            case kArcaneBolt:doCastRandomTarget(kArcaneBolt,0,100.f);events.schedule(kArcaneBolt,around(kTimerBolt));break;
            case kArcaneExplosion:
                // DoCast(SPELL_ARCANE_EXPLOSION 1467): that id is the player's LEARN_SPELL rank (EffectLearnSpell
                // teaches 1449), and the cast has no unit target - it does nothing, so it is not made here.
                if(victimDistance2d()<50.f)events.schedule(kArcaneExplosion,around(kTimerExplosion));
                else events.schedule(kArcaneExplosion,around(kTimerExplosion)/3);
                break;
            case kPolymorph:doCastRandomTarget(kPolymorph,0,100.f);events.schedule(kPolymorph,around(kTimerPolymorph));break;
            case kSlow:if(victimDistance2d()<50.f)doCastAOE(kSlow);events.schedule(kSlow,kTimerSlow);break;
            default:break;
        }
    }
};
// port 9031 boss_anubshiah EasternKingdoms/BlackrockMountain/BlackrockDepths/boss_anubshiah.cpp
struct PortAnubshiah : PortRingChampion {
    enum : uint32_t { kShadowbolt=15472, kCurseTongues=15470, kCurseWeakness=12493, kDemonArmor=13787, kEnvelopingWeb=15471,
        kTimerShadowbolt=7000, kTimerTongues=24000, kTimerWeakness=12000, kTimerArmor=3000, kTimerWeb=16000 };
    using PortRingChampion::PortRingChampion;
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        events.schedule(kShadowbolt,kTimerShadowbolt/5);events.schedule(kCurseTongues,kTimerTongues/5);events.schedule(kCurseWeakness,kTimerWeakness/5);
        events.schedule(kDemonArmor,kTimerArmor/5);events.schedule(kEnvelopingWeb,kTimerWeb/5);
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
            case kShadowbolt:doCastVictim(kShadowbolt);events.schedule(kShadowbolt,around(kTimerShadowbolt));break;
            case kCurseTongues:doCastRandomTarget(kCurseTongues,0,100.f);events.schedule(kCurseTongues,around(kTimerTongues));break;
            case kCurseWeakness:doCastRandomTarget(kCurseWeakness,0,100.f);events.schedule(kCurseWeakness,around(kTimerWeakness));break;
            case kDemonArmor:doCastSelf(kDemonArmor);events.schedule(kDemonArmor,kTimerArmor);break;
            case kEnvelopingWeb:doCastRandomTarget(kEnvelopingWeb,0,100.f);events.schedule(kEnvelopingWeb,around(kTimerWeb));break;
            default:break;
        }
    }
};
// port 9032 boss_hedrum EasternKingdoms/BlackrockMountain/BlackrockDepths/boss_hedrum.cpp
struct PortHedrum : PortRingChampion {
    enum : uint32_t { kParalyzing=3609, kBaneful=15475, kWebExplosion=15474, kTimerParalyzing=20000, kTimerBaneful=24000, kTimerWeb=20000 };
    using PortRingChampion::PortRingChampion;
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        events.schedule(kParalyzing,kTimerParalyzing/5);events.schedule(kBaneful,kTimerBaneful/5);events.schedule(kWebExplosion,kTimerWeb/5);
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
            case kParalyzing:doCastVictim(kParalyzing);events.schedule(kParalyzing,around(kTimerParalyzing));break;
            case kBaneful:doCastVictim(kBaneful);events.schedule(kBaneful,around(kTimerBaneful));break;
            case kWebExplosion:if(victimDistance2d()<100.f)doCastAOE(kWebExplosion);events.schedule(kWebExplosion,around(kTimerWeb));break;
            default:break;
        }
    }
};

// port 10096 npc_grimstone EasternKingdoms/BlackrockMountain/BlackrockDepths/blackrock_depths.cpp
// High Justice Grimstone (npc_escortAI), the Ring of Law: summoned by the
// instance when a character enters the ring (at_ring_of_law), he walks his
// script_waypoint path, opens the beast gate for two waves of the instance's
// beast kind, then the boss gate for its champion (Theldren's team when the
// Banner of Provocation stands within 100 yd: the spoils and the Theldren
// credit), and at his last point the instance's TYPE_RING_OF_LAW is DONE. When
// none of his summons has a victim for 30 s the event fails.
struct PortGrimstone : LocalCreatureAI {
    enum : uint32_t { kGoArena1=161525, kGoArena2=161522, kGoArena3=161524, kGoArena4=161523, kBanner=181058, kSpoils=181074,
        kTheldren=16059, kTheldrenCredit=16166 };
    enum : uint8_t { kSayText1=0, kSayText2=1, kSayText3=2, kSayText4=3, kSayText5=4, kSayText6=5 };
    static constexpr float kPath[6][3]={{604.803f,-191.082f,-54.0586f},{604.073f,-222.107f,-52.7438f},{621.4f,-214.499f,-52.8145f},
        {601.301f,-198.557f,-53.9503f},{631.818f,-180.548f,-52.6548f},{627.39f,-201.076f,-52.6929f}};
    static constexpr std::pair<uint32_t,uint32_t> kRingMobs[6]={{8925,3},{8926,3},{8927,3},{8928,2},{8933,3},{8932,6}};
    static constexpr uint32_t kRingBoss[6]={9027,9028,9029,9030,9031,9032};
    static constexpr uint32_t kTheldrenTeam[8]={16053,16055,16050,16051,16049,16052,16054,16058};
    uint8_t eventPhase=0;uint32_t eventTimer=1000,resetTimer=0;bool theldrenEvent=false;
    // npc_escortAI's path state: the point walked to, paused after a reached point, started.
    int32_t pathPoint=-1;bool escortPaused=false,escortStarted=false;
    uint8_t mobSpawnId=0,bossSpawnId=0;
    PortGrimstone(Impl& owner,LocalRealmNpc& n):LocalCreatureAI(owner,n) {
        sightAggro=false;
        const auto& ring=owner.brdRing(n.instanceId);mobSpawnId=ring.mobs;bossSpawnId=ring.boss;
    }
    void reset() override {setUnitFlag(kLocalUnitFlagNonAttackable,true);}
    void justSummoned(LocalRealmNpc& s) override {
        summons.push_back(s.guid);
        // SelectTargetFromPlayerList(100.0f): AttackStart on it.
        for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==self->mapId&&p->instanceId==self->instanceId&&
            distance2(self->x,self->y,self->z,p->x,p->y,p->z)<=100.f*100.f){attackStart(s,p->guid);break;}
    }
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {
        std::erase(summons,s.guid);
        if(summons.empty()){resetTimer=0;eventTimer=5000;} // all summons killed: the next phase
    }
    std::vector<uint64_t> summons;
    void gate(uint32_t entry_,bool open){g.instanceHandleGameObject(self->mapId,self->instanceId,entry_,open);}
    /// npc_escortAI: walk to the next point unless paused; the path's end despawns him (DespawnAtEnd).
    void walkNext(){
        if(pathPoint+1>=int32_t(std::size(kPath))){despawnOrUnsummon(me());return;}
        ++pathPoint;movePoint(uint32_t(pathPoint),kPath[pathPoint][0],kPath[pathPoint][1],kPath[pathPoint][2]);
    }
    void setEscortPaused(bool paused){
        const bool resume=escortPaused&&!paused;escortPaused=paused;
        if(resume)walkNext();
    }
    void movementInform(uint32_t,uint32_t id) override {
        if(!escortStarted||int32_t(id)!=pathPoint)return;
        waypointReached(id);
        if(!escortPaused)walkNext();
    }
    void waypointReached(uint32_t id) {
        switch(id) {
            case 0:talk(kSayText1);escortPaused=true;eventTimer=5000;break;
            case 1:talk(kSayText2);escortPaused=true;eventTimer=5000;break;
            case 2:escortPaused=true;break;
            case 3:talk(kSayText3);break;
            case 4:talk(kSayText4);escortPaused=true;eventTimer=5000;break;
            case 5:g.brdRingSetData(self->instanceId,kLocalBossDone);break; // UpdateEncounterState's dungeon credit is not modelled
            default:break;
        }
    }
    bool bannerNear() {
        for(const auto* o:g.content->instanceObjectsNear(self->mapId,self->x,self->y,100.f))if(o->entry==kBanner)return true;
        for(const auto& o:g.transientObjects)if(o.entry==kBanner&&o.mapId==self->mapId&&o.instanceId==self->instanceId&&
            distance2(self->x,self->y,self->z,o.x,o.y,o.z)<=100.f*100.f)return true;
        return false;
    }
    void summonBoss() {
        constexpr float x=644.300f,y=-175.989f,z=-53.739f,o=3.418f;
        if(bannerNear()) {
            theldrenEvent=true;
            summon(kTheldren,x,y,z,o,kLocalSummonDead,0);
            const uint32_t first=urand(0,4);
            for(uint32_t i=first;i<first+4;++i)summon(kTheldrenTeam[i],x,y,z,o,kLocalSummonDead,0);
        } else summon(kRingBoss[bossSpawnId],x,y,z,o,kLocalSummonDead,0);
        resetTimer=30000;
    }
    void spawnWave(uint32_t mob) {
        for(uint32_t i=0;i<kRingMobs[mob].second;++i)summon(kRingMobs[mob].first,608.960f+0.4f*float(i),-235.322f,-53.907f,1.857f,kLocalSummonDead,0);
        resetTimer=30000;
    }
    /// The 30 s grace while none of the summons has a victim.
    bool updateReset(uint32_t diff) {
        if(!resetTimer)return false;
        for(const auto id:summons)if(auto* m=g.npc(id);m&&!m->dead&&m->targetGuid){resetTimer=30000;break;}
        resetTimer-=std::min(resetTimer,diff);
        return resetTimer<=diff;
    }
    void updateAI(uint32_t diff) override {
        if(updateReset(diff)) {
            for(const auto id:summons)if(auto* m=g.npc(id);m&&m->npcSummonType&&!m->npcUnsummoned)g.npcUnsummon(*m,players());
            summons.clear();
            gate(kGoArena4,true);gate(kGoArena3,false);gate(kGoArena2,false);gate(kGoArena1,false);
            g.brdRingSetData(self->instanceId,kLocalBossFail);
            return;
        }
        if(!eventTimer)return;
        if(eventTimer>diff){eventTimer-=diff;return;}
        switch(eventPhase) {
            case 0:talk(kSayText5);gate(kGoArena4,false);escortStarted=true;walkNext();eventTimer=0;break; // SetWalk(true), Start(false)
            case 1:setEscortPaused(false);eventTimer=0;break;
            case 2:eventTimer=2000;break;
            case 3:gate(kGoArena1,true);eventTimer=3000;break;
            case 4:setEscortPaused(false);setVisible(false);spawnWave(mobSpawnId);eventTimer=15000;break; // wave 1
            case 5:spawnWave(mobSpawnId);eventTimer=0;break; // wave 2; the next from SummonedCreatureDies
            case 6:setVisible(true);gate(kGoArena1,false);talk(kSayText6);setEscortPaused(false);eventTimer=0;break;
            case 7:gate(kGoArena2,true);eventTimer=5000;break;
            case 8:setVisible(false);summonBoss();eventTimer=0;break;
            case 9:
                if(theldrenEvent) {
                    // A character summons the spoils (300 s, no owner); every character of the map gets the credit.
                    g.placeObject({0,0,self->mapId,self->instanceId,0},kSpoils,596.48f,-187.91f,-54.14f,4.9f,300000,false,0,0,players());
                    for(auto* p:players())if(p&&p->mapId==self->mapId&&p->instanceId==self->instanceId)g.npcKillCredit(*p,kTheldrenCredit);
                }
                gate(kGoArena2,false);gate(kGoArena3,true);gate(kGoArena4,true);
                setEscortPaused(false);
                eventTimer=0;
                break;
            default:eventTimer=0;break;
        }
        ++eventPhase;
    }
};

// port 39746 boss_general_zarithrian Northrend/ChamberOfAspects/RubySanctum/boss_general_zarithrian.cpp
// General Zarithrian: selectable once Saviana Ragefire and Baltharus the
// Warborn are DONE (Reset and the instance's SetBossState); Cleave Armor,
// Intimidating Roar, and the two spawn stalkers' Onyx Flamecallers every 40 s
// (twice as many in a 25-player instance). He evades beyond x 3060.
struct PortGeneralZarithrian : LocalBossAI {
    enum : uint32_t { kIntimidatingRoar=74384, kCleaveArmor=74367, kSummonFlamecaller=74398, kSpawnStalker=39794,
        kDataBaltharus=0, kDataSaviana=2, evCleave=1, evRoar=2, evAdds1=3, evAdds2=4 };
    enum : uint8_t { kSayAggro=0, kSayKill=1, kSayAdds=2, kSayDeath=3 };
    using LocalBossAI::LocalBossAI;
    void reset() override {
        _reset();
        if(bossState(kDataSaviana)==kLocalBossDone&&bossState(kDataBaltharus)==kLocalBossDone) {
            setUnitFlag(kLocalUnitFlagNotSelectable,false);
            setUnitFlag(kLocalUnitFlagImmuneToPc,false);
        }
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        talk(kSayAggro);
        events.schedule(evCleave,9000);events.schedule(evRoar,14000);events.schedule(evAdds1,18000);
        if(is25ManRaid())events.schedule(evAdds2,20000); // Is25ManRaid (4.1707 the helper)
    }
    /// JustSummoned: summons.Summon alone (the flamecallers walk in before they fight).
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);}
    void justDied(uint64_t) override {_justDied();talk(kSayDeath);}
    void killedUnit(uint64_t) override {talk(kSayKill);}
    void summonAdds() {
        // instance->GetGuidData(DATA_ZARITHRIAN_SPAWN_STALKER_1 / _2): the map's two stalkers.
        auto stalkers=creaturesWithEntry(kSpawnStalker);
        for(size_t i=0;i<stalkers.size()&&i<2;++i)castSpellBy(*stalkers[i],stalkers[i]->guid,kSummonFlamecaller);
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evAdds1:talk(kSayAdds);summonAdds();events.schedule(evAdds1,40000);break;
            case evAdds2:summonAdds();events.schedule(evAdds2,40000);break;
            case evRoar:castSpell(guid,kIntimidatingRoar);events.schedule(evRoar,30000);break;
            case evCleave:castSpell(victim(),kCleaveArmor);events.schedule(evCleave,15000);break;
            default:break;
        }
    }
    void updateAI(uint32_t diff) override {
        // CheckEvadeIfOutOfCombatArea.
        if(engaged()&&self->x>3060.f){enterEvadeMode();return;}
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        if(const uint32_t id=events.execute())executeEvent(id);
        doMeleeAttackIfReady();
    }
};

// port 39814 npc_onyx_flamecaller Northrend/ChamberOfAspects/RubySanctum/boss_general_zarithrian.cpp
// the Onyx Flamecaller (npc_escortAI): runs the east or the west path of
// twelve points, then joins the fight of the whole zone; it never evades. Blast
// Nova every 20-30 s, Lava Gout three times 1.5 s apart, then an 8 s rest.
struct PortOnyxFlamecaller : LocalCreatureAI {
    enum : uint32_t { kBlastNova=74392, kLavaGout=74394, kZarithrian=39746, evBlastNova=6, evLavaGout=7, kPoints=12 };
    static constexpr float kPathE[kPoints][3]={{3042.971f,419.8809f,86.94320f},{3043.971f,419.8809f,86.94320f},{3044.885f,428.8281f,86.19320f},
        {3045.494f,434.7930f,85.56398f},{3045.900f,438.7695f,84.81398f},{3045.657f,456.8290f,85.95601f},{3043.657f,459.0790f,87.20601f},
        {3042.157f,460.5790f,87.70601f},{3040.907f,462.0790f,88.45601f},{3038.907f,464.0790f,89.20601f},{3025.907f,478.0790f,89.70601f},
        {3003.832f,501.2510f,89.47303f}};
    static constexpr float kPathW[kPoints][3]={{3062.596f,636.9980f,82.50338f},{3062.514f,624.9980f,83.70634f},{3062.486f,620.9980f,84.33134f},
        {3062.445f,613.9930f,84.45634f},{3062.445f,613.9930f,84.45634f},{3059.208f,610.6501f,85.39581f},{3055.958f,606.9001f,86.14581f},
        {3046.458f,596.4001f,86.89581f},{3043.958f,593.4001f,87.64581f},{3040.458f,589.9001f,88.39581f},{3034.458f,583.1501f,88.89581f},
        {3014.970f,561.8073f,88.83527f}};
    LocalBossEventMap moves;uint8_t lavaGoutCount=0;int32_t pathPoint=-1;bool west=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        lavaGoutCount=0;
        // AddWaypoints: the east path below y 500, else the west; Start(true) runs it.
        west=self->y>=500.f;pathPoint=-1;walkNext();
    }
    void walkNext() {
        if(pathPoint+1>=int32_t(kPoints))return;
        ++pathPoint;const auto& p=west?kPathW[pathPoint]:kPathE[pathPoint];movePoint(uint32_t(pathPoint),p[0],p[1],p[2]);
    }
    void movementInform(uint32_t,uint32_t id) override {
        if(int32_t(id)!=pathPoint)return;
        if(id+1==kPoints){setInCombatWithZone();return;} // WaypointReached(MAX_PATH_FLAMECALLER_WAYPOINTS)
        if(!engaged())walkNext();
    }
    /// IsSummonedBy: General Zarithrian counts as the summoner.
    void isSummonedBy(uint64_t) override {
        for(auto* z:creaturesWithEntry(kZarithrian))if(auto* ai=g.creatureAI(*z))ai->justSummoned(*self);
    }
    void justEngagedWith(uint64_t) override {
        events.reset();events.schedule(evBlastNova,urand(20000,30000));events.schedule(evLavaGout,5000);
    }
    void enterEvadeMode() override {} // Prevent EvadeMode
    void updateAI(uint32_t diff) override {
        if(!updateVictim()) {
            // npc_escortAI: out of combat the path resumes.
            if(pathPoint>=0&&pathPoint+1<int32_t(kPoints)&&self->npcMotion!=1)walkNext();
            return;
        }
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evBlastNova:doCastAOE(kBlastNova);events.schedule(evBlastNova,urand(20000,30000));break;
            case evLavaGout:
                if(lavaGoutCount>=3){lavaGoutCount=0;events.schedule(evLavaGout,8000);break;}
                doCastVictim(kLavaGout);++lavaGoutCount;events.schedule(evLavaGout,1500);break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// port 26796 boss_commander_stoutbeard Northrend/Nexus/Nexus/boss_commander_stoutbeard_kolurg.cpp
// Commander Stoutbeard (heroic The Nexus): Battle Shout every 2 min,
// Frightening Shout, Whirlwind every 16 s, and a Charge at the nearest unit
// within 25 yd every 20 s.
struct PortCommanderStoutbeard : LocalBossAI {
    enum : uint32_t { kBattleShout=31403, kCharge=60067, kFrighteningShout=19134, kWhirlwind=38618 };
    enum : uint8_t { kSayAggro=0, kSayDeath=1, kSayKill=2 };
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        talk(kSayAggro);
        removeAllAuras();
        scheduleTimedEvent(1000,0,[this]{doCastSelf(kBattleShout,true);},120000);
        scheduleTimedEvent(10000,0,[this]{doCastVictim(kFrighteningShout);},15000,20000);
        scheduleTimedEvent(15000,0,[this]{doCastAOE(kWhirlwind);},16000);
        scheduleTimedEvent(1000,0,[this]{if(const uint64_t t=selectTarget(Select::MinDistance,0,25.f))doCast(t,kCharge);},20000);
    }
    void killedUnit(uint64_t) override {talk(kSayKill);}
    void justDied(uint64_t) override {_justDied();talk(kSayDeath);}
};

// port 10429 boss_rend_blackhand EasternKingdoms/BlackrockMountain/BlackrockSpire/boss_rend_blackhand.cpp
// Warchief Rend Blackhand: at_blackrock_stadium (2026) starts the Gyth
// event - Lord Victor Nefarius' taunts, five waves of the creature_summon_groups
// rows (group 0-4: whelps, dragonspawn, handlers) through the portcullis, then
// Rend walks his path to the stadium, teleports and summons Gyth (and despawns
// himself); Gyth's Summon Rend returns him at a quarter of Gyth's health.
struct PortRendBlackhand : LocalBossAI {
    enum : uint32_t { kWhirlwind=13736, kCleave=15284, kMortalStrike=16856, kVictor=10162, kGyth=10339,
        kGoGythEntryDoor=164726, kGoPortcullis=175185, kDataRend=10, kDataGyth=11, kAreaTriggerStadium=2026, kDataAreaTrigger=1,
        kNefariusPath1=1379670, kRendPath1=1379680, kUnitFlagPreparation=0x20,
        evStart1=1, evStart2=2, evStart3=3, evStart4=4, evTurnToRend=5, evTurnToPlayer=6, evTurnToFacing1=7, evTurnToFacing2=8,
        evTurnToFacing3=9, evSpawnWave=10, evWavesText1=16, evWavesText2=17, evWavesText3=18, evWavesText4=19, evWavesText5=20,
        evWavesCompleteText1=21, evWavesCompleteText2=22, evWavesCompleteText3=23, evWavesEmote1=24, evWavesEmote2=25,
        evPathRend=26, evPathNefarius=27, evTeleport1=28, evTeleport2=29, evWhirlwind=30, evCleave=31, evMortalStrike=32 };
    enum : uint8_t { kSayBlackhand1=0, kSayBlackhand2=1, kEmoteDismount=2,
        kSayNefarius0=0, kSayNefarius1=1, kSayNefarius2=2, kSayNefarius3=3, kSayNefarius4=4, kSayNefarius5=5,
        kSayNefarius6=6, kSayNefarius7=7, kSayNefarius8=8 };
    // creature_summon_groups (summonerId 10429, type 0): {group, entry, x, y, z}, TEMPSUMMON_TIMED_DESPAWN_OUT_OF_COMBAT 30 s.
    struct WaveMember { uint8_t group; uint32_t entry; float x,y,z; };
    static constexpr WaveMember kWaves[]={
        {0,10447,202.511f,-421.307f,110.988f},{0,10442,204.015f,-418.443f,110.989f},{0,10442,203.142f,-423.999f,110.986f},{0,10442,201.008f,-416.648f,110.974f},
        {1,10447,209.864f,-428.273f,110.988f},{1,10442,209.312f,-430.872f,110.981f},{1,10442,211.331f,-425.911f,111.001f},
        {2,10742,208.649f,-424.579f,110.987f},{2,10447,203.948f,-428.945f,110.982f},{2,10442,203.344f,-426.867f,110.977f},{2,10442,206.308f,-424.751f,110.994f},
        {3,10742,212.354f,-412.683f,111.035f},{3,10447,212.575f,-410.284f,111.03f},{3,10442,212.345f,-414.866f,111.035f},{3,10442,210.657f,-412.155f,111.012f},
        {4,10742,210.219f,-410.669f,111.021f},{4,10447,209.408f,-414.13f,111.026f},{4,10442,208.086f,-409.315f,111.012f},{4,10442,207.981f,-413.073f,111.01f},{4,10442,208.085f,-412.151f,111.006f},
        {5,10742,213.914f,-426.512f,111.001f},{5,10447,213.712f,-429.81f,110.989f},{5,10447,213.716f,-424.427f,111.009f},{5,10442,210.893f,-423.913f,111.012f},{5,10442,212.264f,-430.765f,110.981f}};
    bool gythEvent=false;uint8_t currentWave=0;uint64_t victorGuid=0;
    using LocalBossAI::LocalBossAI;
    LocalRealmNpc* victor(){auto* v=creatureUnit(victorGuid);return v&&!v->dead?v:nullptr;}
    void exitDoor(bool open){g.instanceHandleGameObject(self->mapId,self->instanceId,kGoGythEntryDoor,open);}
    void reset() override {
        _reset();
        if(bossState(kDataGyth)==kLocalBossInProgress) {
            setUnitFlag(kLocalUnitFlagNonAttackable|kUnitFlagPreparation,false);
            setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false); // SetImmuneToAll(false)
            return;
        }
        setUnitFlag(kLocalUnitFlagNonAttackable|kUnitFlagPreparation,true);
        setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,true);
        gythEvent=false;victorGuid=0;currentWave=0;
        despawnSummons();
        exitDoor(true); // GO_GYTH_ENTRY_DOOR SetGoState(GO_STATE_ACTIVE)
        setBossState(kDataRend,kLocalBossNotStarted);
    }
    void summonedCreatureDies(LocalRealmNpc&,uint64_t) override {
        // !summons.IsAnyCreatureAlive(): the next wave's text 10 s on.
        const bool alive=std::any_of(summons.begin(),summons.end(),[&](uint64_t id){const auto* m=g.npc(id);return m&&!m->dead&&!m->npcUnsummoned&&!m->npcDespawned;});
        if(!alive)events.schedule(evWavesText1+currentWave,10000);
    }
    void justSummoned(LocalRealmNpc& s) override {
        summons.push_back(s.guid);
        if(s.entry==kGyth){despawnOrUnsummon(me());return;}
        doZoneInCombat(&s); // summon->AI()->DoZoneInCombat(nullptr, 100.0f)
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        events.schedule(evWhirlwind,urand(13000,15000));events.schedule(evCleave,urand(15000,17000));events.schedule(evMortalStrike,urand(17000,19000));
    }
    void enterEvadeMode() override {
        setBossState(kDataRend,kLocalBossFail);setBossState(kDataGyth,kLocalBossFail);
        _enterEvadeMode();
        despawnOrUnsummon(me());
    }
    void isSummonedBy(uint64_t) override {talk(kEmoteDismount);}
    void justDied(uint64_t) override {
        _justDied();
        if(auto* v=findNearestCreature(kVictor,75.f))setDataOn(*v,1,2);
        exitDoor(true);
        setBossState(kDataRend,kLocalBossDone);
    }
    void summonedCreatureDespawn(LocalRealmNpc& s) override {
        const bool inCombat=std::any_of(summons.begin(),summons.end(),[&](uint64_t id){const auto* m=g.npc(id);return m&&!m->dead&&creatureEngaged(*m);});
        if(!s.dead&&!inCombat)setBossState(kDataRend,kLocalBossFail);
        LocalBossAI::summonedCreatureDespawn(s);
    }
    void setData(uint32_t type,uint32_t data) override {
        if(type!=kDataAreaTrigger||data!=kAreaTriggerStadium||gythEvent)return;
        gythEvent=true;
        if(auto* v=findNearestCreature(kVictor,5.f))victorGuid=v->guid;
        events.schedule(evTurnToPlayer,0);events.schedule(evStart1,1000);
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type==kLocalMotionWaypoint&&id==6)events.schedule(evTeleport1,2000);
    }
    void victorTalk(uint8_t group){if(auto* v=victor())talkOf(*v,group);}
    void summonWave() {
        // SummonCreatureGroup(_currentWave), then the portcullis' UseDoorOrButton.
        for(const auto& w:kWaves)if(w.group==currentWave)summon(w.entry,w.x,w.y,w.z,0.f,4,30000);
        if(const auto* door=findNearestGameObject(kGoPortcullis,50.f))g.useInstanceDoorOrButton(self->instanceId,*door,0,guid);
        ++currentWave;
    }
    void eventStep(uint32_t id) {
        switch(id) {
            case evStart1:
                setBossState(kDataRend,kLocalBossInProgress);
                victorTalk(kSayNefarius0);
                exitDoor(false); // GO_GYTH_ENTRY_DOOR SetGoState(GO_STATE_READY)
                events.schedule(evStart2,4000);break;
            case evStart2:
                events.schedule(evTurnToPlayer,0);
                if(auto* v=victor())g.npcHandleEmote(*v,25,players()); // EMOTE_ONESHOT_POINT
                events.schedule(evStart3,4000);break;
            case evStart3:victorTalk(kSayNefarius1);events.schedule(evSpawnWave,2000);events.schedule(evTurnToRend,4000);break;
            case evTurnToRend:
                if(auto* v=victor()){v->orientation=std::atan2(self->y-v->y,self->x-v->x);g.npcHandleEmote(*v,1,players());} // EMOTE_ONESHOT_TALK
                break;
            case evTurnToPlayer:
                if(auto* v=victor())for(auto* p:players())if(p&&!p->dead&&p->mapId==v->mapId&&p->instanceId==v->instanceId&&
                    distance2(v->x,v->y,v->z,p->x,p->y,p->z)<=60.f*60.f){v->orientation=std::atan2(p->y-v->y,p->x-v->x);break;}
                break;
            case evTurnToFacing1:if(auto* v=victor())v->orientation=1.518436f;break;
            case evTurnToFacing2:setFacing(1.658063f);break;
            case evTurnToFacing3:setFacing(1.500983f);break;
            case evWavesEmote1:if(auto* v=victor())g.npcHandleEmote(*v,6,players());break; // EMOTE_ONESHOT_QUESTION
            case evWavesEmote2:g.npcHandleEmote(*self,15,players());break; // EMOTE_ONESHOT_ROAR
            case evWavesText1:
                events.schedule(evTurnToPlayer,0);victorTalk(kSayNefarius2);g.npcHandleEmote(*self,1,players());
                events.schedule(evTurnToFacing1,4000);events.schedule(evWavesEmote1,5000);events.schedule(evSpawnWave,3000);break;
            case evWavesText2:events.schedule(evTurnToPlayer,0);victorTalk(kSayNefarius3);events.schedule(evTurnToFacing1,4000);events.schedule(evSpawnWave,3000);break;
            case evWavesText3:events.schedule(evTurnToPlayer,0);victorTalk(kSayNefarius4);events.schedule(evTurnToFacing1,4000);events.schedule(evSpawnWave,3000);break;
            case evWavesText4:talk(kSayBlackhand1);events.schedule(evWavesEmote2,4000);events.schedule(evTurnToFacing3,8000);events.schedule(evSpawnWave,3000);break;
            case evWavesText5:events.schedule(evTurnToPlayer,0);victorTalk(kSayNefarius5);events.schedule(evTurnToFacing1,4000);events.schedule(evSpawnWave,3000);break;
            case evWavesCompleteText1:
                events.schedule(evTurnToPlayer,0);victorTalk(kSayNefarius6);events.schedule(evTurnToFacing1,4000);events.schedule(evWavesCompleteText2,13000);break;
            case evWavesCompleteText2:victorTalk(kSayNefarius7);talk(kSayBlackhand2);events.schedule(evPathRend,1000);events.schedule(evWavesCompleteText3,4000);break;
            case evWavesCompleteText3:victorTalk(kSayNefarius8);events.schedule(evPathNefarius,1000);events.schedule(evPathRend,1000);break;
            case evPathNefarius:if(auto* v=victor())g.npcPatrolStart(*v,kNefariusPath1,false,0);break;
            case evPathRend:moveWaypoint(kRendPath1,false);break;
            case evTeleport1:nearTeleportTo(194.2993f,-474.0814f,121.4505f,-0.01225555f);events.schedule(evTeleport2,13000);break;
            case evTeleport2:
                nearTeleportTo(216.485f,-434.93f,110.888f,-0.01225555f);
                summon(kGyth,211.762f,-397.5885f,111.1817f,4.747295f,8,0); // SummonCreature (TEMPSUMMON_MANUAL_DESPAWN)
                break;
            case evSpawnWave:summonWave();break;
            default:break;
        }
    }
    void updateAI(uint32_t diff) override {
        if(gythEvent) {
            events.update(diff);
            while(const uint32_t id=events.execute())eventStep(id); // its switch ignores the combat events, as the reference's does
        }
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evWhirlwind:castSpell(guid,kWhirlwind);events.schedule(evWhirlwind,urand(13000,18000));break;
                case evCleave:doCastVictim(kCleave);events.schedule(evCleave,urand(10000,14000));break;
                case evMortalStrike:doCastVictim(kMortalStrike);events.schedule(evMortalStrike,urand(14000,18000));break;
                default:break;
            }
        }
        doMeleeAttackIfReady();
    }
};

// port 10339 boss_gyth EasternKingdoms/BlackrockMountain/BlackrockSpire/boss_gyth.cpp
// Gyth, summoned by Rend: Rend's mount aura, the portcullis, his path into
// the stadium; Corrosive Acid, Freeze, Flame Breath (self), Knock Away; at a
// quarter of his health he summons Rend (Summon Rend) and becomes mortal.
struct PortGyth : LocalBossAI {
    enum : uint32_t { kRendMounts=16167, kCorrosiveAcid=16359, kFlameBreath=16390, kFreeze=16350, kKnockAway=10101, kSummonRend=16328,
        kGoPortcullis=175185, kGythPath1=1379681, kDataRend=10, kDataGyth=11,
        evCorrosiveAcid=1, evFreeze=2, evFlameBreath=3, evKnockAway=4, evSummoned1=5, evSummoned2=6 };
    using LocalBossAI::LocalBossAI;
    void reset() override {
        if(bossState(kDataGyth)==kLocalBossInProgress) {
            setBossState(kDataGyth,kLocalBossNotStarted);
            despawnSummons();
            despawnOrUnsummon(me());
        }
        self->npcInvincibleHp=1; // SetInvincibility(true): not before Rend is summoned
        healthChecks.clear();
        scheduleHealthCheck({25},[this]{
            doCastAOE(kSummonRend,true);
            removeAurasDueToSpell(kRendMounts);
            self->npcInvincibleHp=0;
        });
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        events.schedule(evCorrosiveAcid,urand(8000,16000));events.schedule(evFreeze,urand(8000,16000));
        events.schedule(evFlameBreath,urand(8000,16000));events.schedule(evKnockAway,urand(12000,18000));
    }
    void enterEvadeMode() override {setBossState(kDataRend,kLocalBossFail);_enterEvadeMode();}
    void isSummonedBy(uint64_t) override {events.schedule(evSummoned1,1000);}
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);if(const uint64_t v=victim())attackStart(s,v);}
    // The summon list is kept: Rend stays when the drake dies first.
    void justDied(uint64_t) override {setBossState(kDataGyth,kLocalBossDone);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim()) {
            events.update(diff);
            while(const uint32_t id=events.execute()) {
                if(id==evSummoned1) {
                    addAura(kRendMounts,guid);
                    if(const auto* door=findNearestGameObject(kGoPortcullis,40.f))g.useInstanceDoorOrButton(self->instanceId,*door,0,guid);
                    events.schedule(evSummoned2,2000);
                } else if(id==evSummoned2)moveWaypoint(kGythPath1,false);
            }
            return;
        }
        events.update(diff);
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evCorrosiveAcid:castSpell(guid,kCorrosiveAcid);events.schedule(evCorrosiveAcid,urand(10000,16000));break;
                case evFreeze:castSpell(guid,kFreeze);events.schedule(evFreeze,urand(10000,16000));break;
                case evFlameBreath:castSpell(guid,kFlameBreath);events.schedule(evFlameBreath,urand(10000,16000));break;
                case evKnockAway:doCastVictim(kKnockAway);events.schedule(evKnockAway,urand(14000,20000));break;
                default:break;
            }
        }
        doMeleeAttackIfReady();
    }
};

// port 10162 boss_victor_nefarius EasternKingdoms/BlackrockMountain/BlackwingLair/boss_nefarian.cpp
// Lord Victor Nefarius in Upper Blackrock Spire (map 229): Rend's death
// (SetData(1, 2)) - he faces the nearest character, tells his success, opens the
// two portcullises, casts Vaelastrasz's spawn and is gone a second later. His
// Blackwing Lair part is not ported (that spawn keeps its own rows).
struct PortVictorNefariusUbrs : LocalCreatureAI {
    enum : uint32_t { kVaelastraszSpawn=16354, kGoPortcullisActive=164726, kGoPortcullisToBossRooms=175186, evSuccess1=1, evSuccess2=2 };
    enum : uint8_t { kSaySuccess=10 };
    using LocalCreatureAI::LocalCreatureAI;
    void setData(uint32_t type,uint32_t data) override {if(type==1&&data==2)events.schedule(evSuccess1,5000);}
    void updateAI(uint32_t diff) override {
        if(updateVictim())return;
        events.update(diff);
        while(const uint32_t id=events.execute()) {
            if(id==evSuccess1) {
                for(auto* p:players())if(p&&!p->dead&&p->mapId==self->mapId&&p->instanceId==self->instanceId&&distance2(self->x,self->y,self->z,p->x,p->y,p->z)<=60.f*60.f) {
                    setFacing(std::atan2(p->y-self->y,p->x-self->x));talk(kSaySuccess);
                    if(const auto* a=findNearestGameObject(kGoPortcullisActive,65.f))setGoState(a,0);
                    if(const auto* b=findNearestGameObject(kGoPortcullisToBossRooms,80.f))setGoState(b,0);
                    break;
                }
                events.schedule(evSuccess2,4000);
            } else if(id==evSuccess2) {
                castSpell(guid,kVaelastraszSpawn);
                self->npcDespawnPending=true;self->npcDespawnDelayMs=1000;
            }
        }
    }
};

// port 21461  smart_scripts (Rally Zapnabber, gossip)
// Rally Zapnabber's SmartAI (21461, the Zephyrium Capacitorium): each Test Flight option (menu 8304 options 0 / 2 / 3,
// 8454 option 0, 8455 options 0-3) casts Cannon Charging (Self) 36860 at the invoker and summons the Gnome Shooter at one of
// four marks. spell_quest_test_flight_charging's PerformKick, at the aura's sixth 2 s tick, has the shooter cast the mark's
// Soaring spell at the character - its QUEST_COMPLETE of Test Flight: The Zephyrium Capacitorium (10557), The Singing Ridge
// (10710), Razaan's Landing (10711) or Ruuan Weald (10712). Carried as the gossip close and that quest event 12 s after the
// choice; the charging teleport, the cannon channel, the shooter and the flight's knockback are not kept.
struct PortRallyZapnabber : LocalCreatureAI {
    enum : uint32_t { kKickMs=12000 };
    static constexpr uint32_t kQuests[4]={10557,10710,10711,10712}; // ShooterPos 0-3 -> SPELL_SOARING_*
    std::map<uint64_t,std::pair<uint32_t,uint32_t>> kicks;           // character -> remaining ms, quest
    using LocalCreatureAI::LocalCreatureAI;
    static int mark(uint32_t menu,uint32_t option) {
        if(menu==8455&&option<4)return int(option);
        if(menu==8304&&(option==0||option==2||option==3))return int(option);
        if(menu==8454&&option==0)return 1;
        return -1;
    }
    void gossipSelect(uint64_t player,uint32_t menu,uint32_t option) override {
        auto* p=playerUnit(player);if(!p)return;
        g.gossipClose(*p);
        const int task=mark(menu,option);if(task<0)return;
        kicks[player]={kKickMs,kQuests[task]};
    }
    void updateAI(uint32_t diff) override {
        for(auto it=kicks.begin();it!=kicks.end();) {
            if(it->second.first>diff){it->second.first-=diff;++it;continue;}
            if(playerUnit(it->first))g.pendingScriptCommits.push_back({it->first,kLocalPendingQuestEvent|it->second.second,0,1});
            it=kicks.erase(it);
        }
    }
};

// port 15625 boss_twilight_corrupter EasternKingdoms/zone_duskwood.cpp
// port 15625 boss_twilight_corrupter EasternKingdoms/zone_duskwood.cpp (4.1790): summoned by at_twilight_grove (areaTriggerPort
// 4017). InitializeAI: another living Twilight Corrupter within 50 yd (GetCreatureListWithEntryInGrid) despawns this copy at
// once. The first character in sight hears line 0 (it turns FACTION_MONSTER, its template faction already); engaged: line 1,
// Creature of Nightmare 25806 at a random character (12-18 s, then 35-45 s), Soul Corruption 25805 at the victim (9-16 s,
// then 5-9 s); a character killed: line 2 and Swell of Souls 21307 at itself; Reset ends the schedule and the Swell.
struct PortTwilightCorrupter : LocalCreatureAI {
    enum : uint32_t { kSayRespawn=0, kSayAggro=1, kSayKill=2, kSoulCorruption=25805, kCreatureOfNightmare=25806, kSwellOfSouls=21307,
        kTwilightCorrupter=15625, kFactionMonster=14 };
    bool introSpoken=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {scheduler.cancelAll();removeAurasDueToSpell(kSwellOfSouls);}
    void initializeAI() override {
        for(auto* m:creaturesWithEntryInRange(kTwilightCorrupter,50.f))
            if(!m->dead&&m->guid!=guid){despawnOrUnsummon(*self);break;}
        introSpoken=false;
        reset();
    }
    void moveInLineOfSight(uint64_t who) override {
        if(!introSpoken&&playerUnit(who)){introSpoken=true;talk(kSayRespawn,who);setFaction(kFactionMonster);}
    }
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);
        scheduler.schedule(12000,18000,[this](LocalTaskContext& c){
            doCastRandomTarget(kCreatureOfNightmare,0,100.f,true,false,false);
            c.repeat(35000,45000);
        }).schedule(9000,16000,[this](LocalTaskContext& c){
            doCastVictim(kSoulCorruption);
            c.repeat(5000,9000);
        });
    }
    void killedUnit(uint64_t victim_) override {if(playerUnit(victim_)){talk(kSayKill,victim_);doCastSelf(kSwellOfSouls);}}
    void updateAI(uint32_t diff) override {if(!updateVictim())return;scheduler.update(diff);doMeleeAttackIfReady();}
};

// Construct directly into the common owner. Instantiating a unique_ptr,
// deleter and converting move constructor per script exhausted the PS4
// cross-compiler's memory. The base has a virtual destructor.
template<class Script>
std::unique_ptr<LocalCreatureAI> makeCreaturePort(LocalRealmNpc& n) {
    return std::unique_ptr<LocalCreatureAI>(new Script(*this,n));
}

std::unique_ptr<LocalCreatureAI> makeCreatureAI(LocalRealmNpc& n) {
    switch(n.entry) {
        // the Burning Crusade dungeon bosses (local_boss_ports_outland.inc)
        case 19218:return makeCreaturePort<PortGyroKill>(n);
        case 19710:return makeCreaturePort<PortIronHand>(n);
        case 19219:return makeCreaturePort<PortCapacitus>(n);
        case 19221:return makeCreaturePort<PortSepethrea>(n);
        case 20481:return makeCreaturePort<PortRagingFlames>(n);
        case 18473:return makeCreaturePort<PortTalonKingIkiss>(n);
        case 17798:return makeCreaturePort<PortWarlordKalithresh>(n);
        case 17976:return makeCreaturePort<PortCommanderSarannis>(n);
        case 17980:return makeCreaturePort<PortLaj>(n);
        case 18371:return makeCreaturePort<PortShirrak>(n);
        case 17770:return makeCreaturePort<PortHungarfen>(n);
        case 17990:return makeCreaturePort<PortUnderbogMushroom>(n); // 4.1900 (local_boss_ports_outland.inc)
        case 18732:return makeCreaturePort<PortGrandmasterVorpil>(n);
        case 19226:return makeCreaturePort<PortVoidTraveler>(n);
        case 17826:return makeCreaturePort<PortSwamplordMuselek>(n);
        case 24744:return makeCreaturePort<PortVexallus>(n);
        case 29677:case 29903:return makeCreaturePort<PortFrosthound>(n); // 4.1333
        case 27788:return makeCreaturePort<PortInjured7thLegionSoldier>(n); // 4.1430 (local_creature_ports_vehicles.inc)
        case 23686:return makeCreaturePort<PortSohFireTrigger>(n); // 4.1434 (local_creature_ports_events.inc)
        case 15953:return makeCreaturePort<PortFaerlina>(n); // 4.1441 (local_boss_ports_raids.inc)
        case 14507:return makeCreaturePort<PortVenoxis>(n); // 4.1441
        case 24519:case 23973:return makeCreaturePort<PortCostumedOrphanMatron>(n); // 4.1434
        case 23543:return makeCreaturePort<PortHallowsEndSoh>(n); // 4.1434
        case 23682:return makeCreaturePort<PortHeadlessHorseman>(n); // 4.1562 (local_creature_ports_events.inc)
        case 23872:return makeCreaturePort<PortCorenDirebrew>(n); // 4.1821 (local_creature_ports_events.inc)
        case 32838:return makeCreaturePort<PortMinigobManabonk>(n); // P15 (local_creature_ports_events.inc)
        case 23795:return makeCreaturePort<PortDirebrewAntagonist>(n); // 4.1821
        case 26776:return makeCreaturePort<PortDirebrewMinion>(n); // 4.1821
        case 26764:case 26822:return makeCreaturePort<PortCorenDirebrewSister>(n); // 4.1821
        case 23703:return makeCreaturePort<PortDarkIronAttackGenerator>(n); // 4.1823 (local_creature_ports_events.inc)
        case 23808:return makeCreaturePort<PortSuperBrewTrigger>(n); // P15 (local_creature_ports_events.inc)
        case 27882:return makeCreaturePort<PortBrewBubble>(n); // P15 (local_creature_ports_events.inc)
        case 17066:return makeCreaturePort<PortRibbonPoleTarget>(n); // P15 (local_creature_ports_events.inc)
        case 23894:return makeCreaturePort<PortDarkIronMoleMachine>(n); // 4.1823
        case 23709:return makeCreaturePort<PortDarkIronGuzzler>(n); // 4.1823
        case 23775:return makeCreaturePort<PortHorsemanHead>(n); // 4.1562
        case 23694:return makeCreaturePort<PortHorsemanPumpkin>(n); // 4.1562
        case 26917:return makeCreaturePort<PortAlexstraszaLifebinder>(n); // 4.1434
        case 38340:case 38341:case 38342:return makeCreaturePort<PortLoveInAirSnivel>(n); // 4.1334
        case 38334:case 38335:case 38336:case 38337:case 38338:case 38339:return makeCreaturePort<PortSnivelReal>(n); // P15
        case 38065:return makeCreaturePort<PortLoveInAirSupplySentry>(n); // 4.1334
        case 22872:case 22851:case 22905:case 22838:case 22831:case 22829:case 22839:case 22866:return makeCreaturePort<PortChildrensWeekTrigger>(n); // 4.1345
        case 36209:return makeCreaturePort<PortGrizzlemawCwTrigger>(n); // 4.1345
        case 11152:return makeCreaturePort<PortScourgeCauldron>(n); // 4.1391
        case 6248:return makeCreaturePort<PortTwiggyFlathead>(n); // 4.1399
        case 7233:return makeCreaturePort<PortTaskmasterFizzule>(n); // 4.1855
        case 18373:return makeCreaturePort<PortExarchMaladaar>(n); // 4.1401
        case 18441:return makeCreaturePort<PortStolenSoul>(n); // 4.1401
        case 23537:return makeCreaturePort<PortHallowsEndTrainFire>(n); // 4.1347
        case 29625:return makeCreaturePort<PortHyldsmeetProtodrake>(n); // 4.1781
        case 31583:return makeCreaturePort<PortFrostbroodSkytalon>(n); // 4.1378
        case 25969:return makeCreaturePort<PortJenny>(n); // 4.1386
        case 34489:case 34490:case 34381:case 34386:case 34387:case 28092:return makeCreaturePort<PortOrphanScene>(n); // 4.1346
        case 349:return makeCreaturePort<PortCorporalKeeshan>(n); // 4.1197
        case 3465:return makeCreaturePort<PortGilthares>(n);
        case 3439:return makeCreaturePort<PortWizzlecrankShredder>(n);
        case 11856:return makeCreaturePort<PortKayaFlathoof>(n);
        case 2768:return makeCreaturePort<PortProfessorPhizzlethorpe>(n);
        case 17312:return makeCreaturePort<PortMagwin>(n);
        case 18210:case 18209:return makeCreaturePort<PortTotemOfKardashCaptive>(n); // 4.1198
        case 18840:case 18841:case 18842:case 18843:return makeCreaturePort<PortVisitWithAncestorsMarker>(n);
        case 18760:return makeCreaturePort<PortIslaStarmane>(n);
        case 16295:return makeCreaturePort<PortRangerLilatha>(n);
        case 20415:return makeCreaturePort<PortBessy>(n); // 4.1199
        case 19589:return makeCreaturePort<PortMaxxAMillion>(n);
        case 5955:return makeCreaturePort<PortTooga>(n); // 4.1200
        case 9623:return makeCreaturePort<PortAme>(n);
        case 9999:return makeCreaturePort<PortRingo>(n);
        case 11218:return makeCreaturePort<PortKerlonian>(n); // 4.1201
        case 2917:return makeCreaturePort<PortProspectorRemtravel>(n);
        case 25208:return makeCreaturePort<PortLurgglbr>(n);
        case 25504:return makeCreaturePort<PortMootooTheYounger>(n);
        case 7780:return makeCreaturePort<PortRinji>(n); // 4.1202
        case 1978:return makeCreaturePort<PortDeathstalkerErland>(n);
        case 6182:return makeCreaturePort<PortDaphneStilwell>(n); // 4.1205
        case 17077:return makeCreaturePort<PortAncestralWolf>(n); // 4.1206
        case 19685:return makeCreaturePort<PortKhadgarsServant>(n); // 4.1206
        case 24156:return makeCreaturePort<PortPlaguehoundTracker>(n); // 4.1207
        case 21998:case 22059:return makeCreaturePort<PortKorkronOrWildhammer>(n); // 4.1218
        case 21347:return makeCreaturePort<PortShadowmoonTuberNode>(n); // 4.1237
        case 33211:case 33224:return makeCreaturePort<PortLakeFrog>(n); // 4.1249
        case 33229:case 33243:case 33272:return makeCreaturePort<PortTournamentDummy>(n); // 4.1251
        case 33285:case 33306:case 33382:case 33383:case 33384:case 33558:case 33559:case 33561:case 33562:case 33564:
        case 33738:case 33739:case 33740:case 33743:case 33744:case 33745:case 33746:case 33747:case 33748:case 33749:
        case 33707:case 33448:
            return makeCreaturePort<PortTournamentDuelist>(n); // 4.1253, 4.1254
        case 33518:case 33447:return makeCreaturePort<PortTournamentSquire>(n); // 4.1254
        case 4949:return makeCreaturePort<PortThrallWarchief>(n); // 4.1261
        case 18262:return makeCreaturePort<PortUnkorTheRuthless>(n); // 4.1261
        case 3401:return makeCreaturePort<PortShenthul>(n); // 4.1262
        case 16993:return makeCreaturePort<PortWoundedBloodElf>(n); // 4.1262
        case 20129:return makeCreaturePort<PortCustodianOfTime>(n); // 4.1262
        case 1754:return makeCreaturePort<PortLordGregorLescovar>(n); // 4.1263
        case 1755:return makeCreaturePort<PortMarzonSilentBlade>(n); // 4.1263
        case 8856:return makeCreaturePort<PortTyrionSpybot>(n); // 4.1263
        case 7766:return makeCreaturePort<PortTyrion>(n); // 4.1263
        case 2058:return makeCreaturePort<PortDeathstalkerFaerleia>(n); // 4.1267
        case 31135:return makeCreaturePort<PortBattleAtValhalas>(n); // 4.1297
        case 12717:return makeCreaturePort<PortMuglash>(n); // 4.1298
        case 27840:case 32327:return makeCreaturePort<PortHourglassOfEternity>(n); // 4.1301
        case 12939:case 12920:return makeCreaturePort<PortTriageDoctor>(n); // 4.1302
        case 12936:case 12937:case 12938:case 12923:case 12924:case 12925:return makeCreaturePort<PortInjuredPatient>(n); // 4.1302
        case 27899:case 32331:return makeCreaturePort<PortFutureYou>(n); // 4.1301
        case 28787:return makeCreaturePort<PortEngineerHelice>(n); // 4.1267
        case 28315:return makeCreaturePort<PortShamanVekjik>(n); // 4.1267
        case 21760:return makeCreaturePort<PortOscillatingScannerBunny>(n); // 4.1268
        case 19831:return makeCreaturePort<PortCommanderDawnforge>(n); // 4.1269
        case 21050:case 21059:case 21060:case 21061:return makeCreaturePort<PortEnragedSpirit>(n); // 4.1237
        case 10646:return makeCreaturePort<PortLakotaWindsong>(n);
        case 10427:return makeCreaturePort<PortPaokaSwiftmountain>(n);
        case 10429:return makeCreaturePort<PortRendBlackhand>(n);
        case 10339:return makeCreaturePort<PortGyth>(n);
        case 10162:if(n.mapId==229)return makeCreaturePort<PortVictorNefariusUbrs>(n);if(n.mapId==469)return makeCreaturePort<PortVictorNefariusBwl>(n);return nullptr; // 4.1692 469 (local_boss_ports_bwl.inc)
        case 11583:return makeCreaturePort<PortNefarian>(n); // 4.1692 (local_boss_ports_bwl.inc)
        case 20923:return makeCreaturePort<PortPorung>(n); // 4.1692 (local_boss_ports_p16l.inc)
        case 17693:return makeCreaturePort<PortShatteredHandScout>(n); // 4.1900 (local_boss_ports_p16l.inc)
        case 29932:return makeCreaturePort<PortEck>(n); // 4.1692 (local_boss_ports_p16l.inc)
        case 10264:return makeCreaturePort<PortSolakarFlamewreath>(n); // 4.1692 (local_boss_ports_p16l.inc)
        case 32273:return makeCreaturePort<PortInfiniteCorruptor>(n); // 4.1692 (local_boss_ports_p16l.inc)
        case 16101:case 16102:return makeCreaturePort<PortJarienSothos>(n); // 4.1692 (local_boss_ports_p16l.inc)
        case 23035:return makeCreaturePort<PortAnzu>(n); // 4.1697 (local_boss_ports_p16m.inc)
        case 23134:case 23135:case 23136:return makeCreaturePort<PortAnzuSpirit>(n); // 4.1697 (local_boss_ports_p16m.inc)
        case 12435:return makeCreaturePort<PortRazorgore>(n); // 4.1697 (local_boss_ports_p16m.inc)
        case 33114:return makeCreaturePort<PortFlameLeviathanSeat>(n); // 4.1697 (local_boss_ports_p16m.inc)
        case 33142:return makeCreaturePort<PortLeviathanDefenseTurret>(n); // 4.1697 (local_boss_ports_p16m.inc)
        case 33143:return makeCreaturePort<PortFlameLeviathanOverloadDevice>(n); // 4.1697 (local_boss_ports_p16m.inc)
        case 33218:return makeCreaturePort<PortPyriteSafetyContainer>(n); // 4.1697 (local_boss_ports_p16m.inc)
        case 33088:case 33168:return makeCreaturePort<PortFreyaIronRoot>(n); // 4.1697 (local_boss_ports_p16m.inc)
        case 33228:return makeCreaturePort<PortEonarsGift>(n); // 4.1697 (local_boss_ports_p16m.inc)
        case 33632:case 33802:return makeCreaturePort<PortKologarnEyebeam>(n); // 4.1697 (local_boss_ports_p16m.inc)
        case 33138:return makeCreaturePort<PortThorimLightningOrb>(n); // 4.1697 (local_boss_ports_p16m.inc)
        case 32879:return makeCreaturePort<PortThorimSifBlizzard>(n); // 4.1697 (local_boss_ports_p16m.inc)
        case 33943:return makeCreaturePort<PortYoggInfluenceTentacle>(n); // 4.1697 (local_boss_ports_p16m.inc)
        case 33280:return makeCreaturePort<PortYoggVoice>(n); // 4.1697 (local_boss_ports_p16m.inc)
        case 25740:return makeCreaturePort<PortAhune>(n); // 4.1697 (local_boss_ports_p16m.inc)
        case 25865:return makeCreaturePort<PortFrozenCore>(n); // 4.1697 (local_boss_ports_p16m.inc)
        case 25745:return makeCreaturePort<PortAhuneBunny>(n); // 4.1702 (local_boss_ports_p16m.inc)
        case 25754:return makeCreaturePort<PortEarthenRingFlamecaller>(n); // P15 (local_boss_ports_p16m.inc)
        case 11382:return makeCreaturePort<PortMandokir>(n); // 4.1697 (local_boss_ports_p16m.inc)
        case 14988:return makeCreaturePort<PortOhgan>(n); // 4.1697 (local_boss_ports_p16m.inc)
        case 15117:return makeCreaturePort<PortChainedSpirit>(n); // 4.1697 (local_boss_ports_p16m.inc)
        case 26796:return makeCreaturePort<PortCommanderStoutbeard>(n);
        case 39746:return makeCreaturePort<PortGeneralZarithrian>(n);
        case 39814:return makeCreaturePort<PortOnyxFlamecaller>(n);
        case 10096:return makeCreaturePort<PortGrimstone>(n);
        case 9027:return makeCreaturePort<PortGorosh>(n);
        case 9028:return makeCreaturePort<PortGrizzle>(n);
        case 9029:return makeCreaturePort<PortEviscerator>(n);
        case 9030:return makeCreaturePort<PortOkthor>(n);
        case 9031:return makeCreaturePort<PortAnubshiah>(n);
        case 9032:return makeCreaturePort<PortHedrum>(n);
        case 20886:return makeCreaturePort<PortWrathScryerSoccothrates>(n);
        case 20977:return makeCreaturePort<PortMillhouseManastorm>(n);
        case 20904:return makeCreaturePort<PortWardenMellichar>(n);
        case 20912:return makeCreaturePort<PortHarbingerSkyriss>(n);
        case 10506:return makeCreaturePort<PortKirtonosTheHerald>(n);
        case 18667:return makeCreaturePort<PortBlackheartTheInciter>(n);
        case 17381:return makeCreaturePort<PortTheMaker>(n);
        case 17375:return makeCreaturePort<PortStillpineCaptive>(n); // 4.1331
        case 28205:return makeCreaturePort<PortAlchemistFinklestein>(n); // 4.1405
        case 21461:return makeCreaturePort<PortRallyZapnabber>(n); // 4.1674
        case 36856:return makeCreaturePort<PortShandyGlossgleam>(n); // 4.1460 (local_creature_ports_world2.inc)
        case 28054:return makeCreaturePort<PortLuckyWilhelm>(n); // 4.1460
        case 16483:return makeCreaturePort<PortDraeneiSurvivor>(n); // 4.1406
        case 27986:case 28047:case 28568:return makeCreaturePort<PortJunglePunchTarget>(n); // 4.1406
        case 25827:case 25828:case 25248:return makeCreaturePort<PortHiddenCultist>(n); // 4.1406
        case 18240:return makeCreaturePort<PortSunspringVillager>(n); // 4.1406
        case 17680:return makeCreaturePort<PortWebbedCreature>(n); // 4.1407
        case 15381:return makeCreaturePort<PortAnachronos>(n); // 4.1410
        case 22916:return makeCreaturePort<PortClintarSpirit>(n); // 4.1411
        case 21417:return makeCreaturePort<PortInvisInfernalCaster>(n); // 4.1414
        case 21419:return makeCreaturePort<PortInfernalAttacker>(n); // 4.1414
        case 15454:return makeCreaturePort<PortAnachronosQuestTrigger>(n); // 4.1410
        case 15414:case 15422:case 15423:case 15424:return makeCreaturePort<PortQirajWarSpawn>(n); // 4.1410
        case 646:return makeCreaturePort<PortMrSmite>(n);
        case 9039:return makeCreaturePort<PortDoomrel>(n); // 4.1438
        case 10436:return makeCreaturePort<PortBaronessAnastari>(n); // 4.1438
        case 7850:return makeCreaturePort<PortKernobee>(n); // 4.1438
        case 10472:return makeCreaturePort<PortScholomanceOccultist>(n); // 4.1438
        case 8516:return makeCreaturePort<PortBelnistrasz>(n); // 4.1438
        case 9237:return makeCreaturePort<PortWarmasterVoone>(n);
        case 9568:return makeCreaturePort<PortOverlordWyrmthalak>(n);
        case 9736:return makeCreaturePort<PortQuartermasterZigris>(n);
        case 10220:return makeCreaturePort<PortHalycon>(n);
        case 9033:return makeCreaturePort<PortGeneralAngerforge>(n);
        case 9502:return makeCreaturePort<PortPhalanx>(n);
        case 12259:return makeCreaturePort<PortGehennas>(n);
        case 12098:return makeCreaturePort<PortSulfuron>(n);
        case 11662:return makeCreaturePort<PortFlamewakerPriest>(n);
        case 17941:return makeCreaturePort<PortMennuTheBetrayer>(n);
        case 15625:return makeCreaturePort<PortTwilightCorrupter>(n); // 4.1790
        case 17978:return makeCreaturePort<PortThorngrinTheTender>(n);
        case 17377:return makeCreaturePort<PortKelidanTheBreaker>(n);
        case 17797:return makeCreaturePort<PortHydromancerThespia>(n);
        case 16457:return makeCreaturePort<PortMaidenOfVirtue>(n);
        case 15510:return makeCreaturePort<PortFankriss>(n);
        case 19516:return makeCreaturePort<PortVoidReaver>(n);
        case 12017:return makeCreaturePort<PortBroodlord>(n);
        case 11983:return makeCreaturePort<PortFiremaw>(n);
        case 11981:return makeCreaturePort<PortFlamegor>(n);
        case 11982:return makeCreaturePort<PortMagmadar>(n);
        case 15956:return makeCreaturePort<PortAnubRekhan>(n);
        case 10363:return makeCreaturePort<PortDrakkisath>(n);
        case 17308:return makeCreaturePort<PortOmor>(n);
        case 17796:return makeCreaturePort<PortSteamrigger>(n);
        case 15516:return makeCreaturePort<PortSartura>(n);
        case 15984:return makeCreaturePort<PortSarturaRoyalGuard>(n);
        case 18344:return makeCreaturePort<PortShaffar>(n);
        case 17306:return makeCreaturePort<PortGargolmar>(n);
        case 14601:return makeCreaturePort<PortEbonroc>(n);
        case 17977:return makeCreaturePort<PortWarpSplinter>(n);
        case 11988:return makeCreaturePort<PortGolemagg>(n);
        case 11672:return makeCreaturePort<PortCoreRager>(n);
        case 15341:return makeCreaturePort<PortRajaxx>(n);
        case 12264:return makeCreaturePort<PortShazzrah>(n);
        case 15691:return makeCreaturePort<PortCurator>(n);
        case 20885:return makeCreaturePort<PortDalliah>(n);
        case 27654:return makeCreaturePort<PortDrakos>(n);
        case 10430:return makeCreaturePort<PortTheBeast>(n);
        case 16809:return makeCreaturePort<PortOmrogg>(n);
        case 28166:return makeCreaturePort<PortUnstableSphere>(n);
        case 17975:return makeCreaturePort<PortHighBotanistFreywinn>(n);
        case 29304:return makeCreaturePort<PortSladRan>(n);
        case 9156:return makeCreaturePort<PortAmbassadorFlamelash>(n);
        case 9178:return makeCreaturePort<PortBurningSpirit>(n);
        case 18105:return makeCreaturePort<PortGhazan>(n);
        case 9938:return makeCreaturePort<PortMagmus>(n);
        case 8982:return makeCreaturePort<PortIronhandGuardian>(n);
        case 9019:return makeCreaturePort<PortEmperorDagranThaurissan>(n);
        case 8929:return makeCreaturePort<PortMoiraBronzebeard>(n);
        case 10076:return makeCreaturePort<PortHighPriestessThaurissan>(n);
        case 16028:return makeCreaturePort<PortPatchwerk>(n);
        case 16011:return makeCreaturePort<PortLoatheb>(n);
        case 27975:return makeCreaturePort<PortMaidenOfGrief>(n);
        case 1853:return makeCreaturePort<PortDarkmasterGandling>(n);
        case 11598:return makeCreaturePort<PortRisenGuardian>(n);
        case 18341:return makeCreaturePort<PortPandemonius>(n);
        case 29305:return makeCreaturePort<PortMoorabi>(n);
        case 18731:return makeCreaturePort<PortAmbassadorHellmaw>(n);
        case 20870:return makeCreaturePort<PortZereketh>(n);
        case 24200:return makeCreaturePort<PortSkarvald>(n);
        case 27390:return makeCreaturePort<PortSkarvaldGhost>(n);
        case 24201:return makeCreaturePort<PortDalronn>(n);
        case 27389:return makeCreaturePort<PortDalronnGhost>(n);
        case 12423:case 12427:case 12428:case 12429:case 12430:return makeCreaturePort<PortGarmentsOfQuests>(n); // 4.1155
        case 26248:case 26249:return makeCreaturePort<PortSinkholeKillCredit>(n); // 4.1172
        case 22112:return makeCreaturePort<PortKarynaku>(n); // 4.1178
        case 21722:return makeCreaturePort<PortEnslavedNetherwingDrake>(n); // 4.1178
        case 21648:return makeCreaturePort<PortMatureNetherwingDrake>(n); // 4.1178
        case 9037:return makeCreaturePort<PortGloomrel>(n); // 4.1181
        case 10902:case 10903:case 10904:case 10905:return makeCreaturePort<PortAndorhalTower>(n); // 4.1184
        case 26794:return makeCreaturePort<PortOrmorok>(n); // 4.1440 (local_boss_ports_northrend.inc)
        case 27099:return makeCreaturePort<PortCrystalSpike>(n); // 4.1440
        case 26723:return makeCreaturePort<PortKeristrasza>(n); // 4.1440
        case 26763:return makeCreaturePort<PortAnomalus>(n); // 4.1440
        case 28923:return makeCreaturePort<PortLoken>(n); // 4.1440
        case 28587:return makeCreaturePort<PortVolkhan>(n); // 4.1440
        case 28695:case 28681:return makeCreaturePort<PortMoltenGolem>(n); // 4.1440
        case 28684:return makeCreaturePort<PortKrikThir>(n); // 4.1440
        case 23953:return makeCreaturePort<PortKeleseth>(n); // 4.1440
        case 23965:return makeCreaturePort<PortFrostTomb>(n); // 4.1440
        case 23970:return makeCreaturePort<PortVrykulSkeleton>(n); // 4.1440
        case 27483:return makeCreaturePort<PortDred>(n); // 4.1440
        case 29309:return makeCreaturePort<PortElderNadox>(n); // 4.1440
        case 30176:case 30178:return makeCreaturePort<PortAhnkaharNerubian>(n); // 4.1440
        case 28546:return makeCreaturePort<PortIonar>(n); // 4.1440
        case 28926:return makeCreaturePort<PortSparkOfIonar>(n); // 4.1440
        case 39747:return makeCreaturePort<PortSavianaRagefire>(n); // 4.1447 (local_boss_ports_raids_wrath.inc)
        case 39751:return makeCreaturePort<PortBaltharus>(n); // 4.1447
        case 39899:return makeCreaturePort<PortBaltharusClone>(n); // 4.1447
        case 33993:return makeCreaturePort<PortEmalon>(n); // 4.1447
        case 35013:return makeCreaturePort<PortKoralon>(n); // 4.1447
        case 38433:return makeCreaturePort<PortToravon>(n); // 4.1447
        case 24723:return makeCreaturePort<PortSelinFireheart>(n); // 4.1448 (local_boss_ports_dungeons2.inc)
        case 17380:return makeCreaturePort<PortBroggok>(n); // 4.1448
        case 24079:return makeCreaturePort<PortDragonflayerForgeMaster>(n); // 4.1448
        case 24083:return makeCreaturePort<PortEnslavedProtoDrake>(n); // 4.1448
        case 15082:return makeCreaturePort<PortGrilek>(n); // 4.1446 (local_boss_ports_raids_old.inc)
        case 15083:return makeCreaturePort<PortHazzarah>(n); // 4.1446
        case 15084:return makeCreaturePort<PortRenataki>(n); // 4.1446
        case 15085:return makeCreaturePort<PortWushoolay>(n); // 4.1446
        case 15235:return makeCreaturePort<PortVeknissStinger>(n); // 4.1453 (local_instance_npc_ports.inc)
        case 15327:return makeCreaturePort<PortHiveZaraStinger>(n); // 4.1453 (local_instance_npc_ports.inc)
        case 15311:return makeCreaturePort<PortAnubisathWarder>(n); // 4.1453 (local_instance_npc_ports.inc)
        case 15316:case 15317:return makeCreaturePort<PortAhnQirajiCritter>(n); // 4.1453 (local_instance_npc_ports.inc)
        case 17724:return makeCreaturePort<PortUnderbat>(n); // 4.1453 (local_instance_npc_ports.inc)
        case 27641:return makeCreaturePort<PortCentrifugeConstruct>(n); // 4.1453 (local_instance_npc_ports.inc)
        case 29830:return makeCreaturePort<PortLivingMojo>(n); // 4.1453 (local_instance_npc_ports.inc)
        case 34146:case 34150:case 34151:return makeCreaturePort<PortUlduarSnowMound>(n); // 4.1453 (local_instance_npc_ports.inc)
        case 29395:return makeCreaturePort<PortErekemGuard>(n); // 4.1453 (local_instance_npc_ports.inc)
        case 11391:return makeCreaturePort<PortVilebranchSpeaker>(n); // 4.1453 (local_instance_npc_ports.inc)
        case 25367:return makeCreaturePort<PortSunbladeArchMage>(n); // 4.1453 (local_instance_npc_ports.inc)
        case 37027:case 37030:return makeCreaturePort<PortIccSkybreakerHierophant>(n); // 4.1453 (local_instance_npc_ports.inc)
        case 37021:return makeCreaturePort<PortIccSkybreakerVicar>(n); // 4.1453 (local_instance_npc_ports.inc)
        case 37144:return makeCreaturePort<PortIccSkybreakerMarksman>(n); // 4.1453 (local_instance_npc_ports.inc)
        case 37038:return makeCreaturePort<PortIccVengefulFleshreaper>(n); // 4.1453 (local_instance_npc_ports.inc)
        case 16998:return makeCreaturePort<PortMrBigglesworth>(n); // 4.1453 (local_instance_npc_ports.inc)
        case 14509:return makeCreaturePort<PortThekal>(n); // 4.1457 (local_boss_ports_raids_old.inc)
        case 11347:return makeCreaturePort<PortZealotLorkhan>(n); // 4.1457
        case 11348:return makeCreaturePort<PortZealotZath>(n); // 4.1457
        case 15348:return makeCreaturePort<PortKurinnaxx>(n); // 4.1457
        case 17767:return makeCreaturePort<PortRageWinterchill>(n); // 4.1467 (local_boss_ports_raids_old.inc)
        case 17808:return makeCreaturePort<PortAnetheron>(n); // 4.1467
        case 15936:return makeCreaturePort<PortHeigan>(n); // 4.1467
        case 16063:case 16064:case 16065:case 30549:return makeCreaturePort<PortFourHorsemen>(n); // 4.1470 (local_boss_ports_raids_old.inc)
        case 15339:return makeCreaturePort<PortOssirian>(n); // 4.1470
        case 12018:return makeCreaturePort<PortMajordomo>(n); // 4.1470
        case 11502:return makeCreaturePort<PortRagnaros>(n); // 4.1470
        case 15954:return makeCreaturePort<PortNoth>(n); // 4.1456 (local_boss_ports_raids_wrath.inc)
        case 16061:return makeCreaturePort<PortRazuvious>(n); // 4.1456
        case 16803:return makeCreaturePort<PortRazuviousMinion>(n); // 4.1456
        case 27978:return makeCreaturePort<PortSjonnir>(n); // 4.1455 (local_boss_ports_dungeons2.inc)
        case 27979:case 27982:return makeCreaturePort<PortSjonnirDwarf>(n); // 4.1455
        case 28165:return makeCreaturePort<PortSjonnirIronSludge>(n); // 4.1455
        case 27981:return makeCreaturePort<PortSjonnirMalformedOoze>(n); // 4.1455
        case 26861:return makeCreaturePort<PortKingYmiron>(n); // 4.1455
        case 29313:return makeCreaturePort<PortIchoron>(n); // 4.1455
        case 29321:return makeCreaturePort<PortIchorGlobule>(n); // 4.1455
        case 29312:return makeCreaturePort<PortLavanthor>(n); // 4.1455
        case 29315:return makeCreaturePort<PortErekem>(n); // 4.1455
        case 31134:return makeCreaturePort<PortCyanigosa>(n); // 4.1455
        case 27656:return makeCreaturePort<PortEregos>(n); // 4.1455
        case 17882:return makeCreaturePort<PortBlackStalker>(n); // 4.1455
        case 38410:return makeCreaturePort<PortIccSeveredEssence>(n); // 4.1458 (local_instance_npc_ports.inc)
        case 37132:return makeCreaturePort<PortFrostwingVrykul>(n); // 4.1899
        case 38125:return makeCreaturePort<PortFrostwingVrykul>(n); // 4.1899
        case 37127:return makeCreaturePort<PortFrostwingVrykul>(n); // 4.1899
        case 37134:return makeCreaturePort<PortFrostwingVrykul>(n); // 4.1899
        case 37133:return makeCreaturePort<PortFrostwingVrykul>(n); // 4.1899
        case 37098:return makeCreaturePort<PortIccValkyrHerald>(n); // 4.1458 (local_instance_npc_ports.inc)
        case 38177:return makeCreaturePort<PortShadowyMercenary>(n); // 4.1458 (local_instance_npc_ports.inc)
        case 38173:return makeCreaturePort<PortSpectralFootman>(n); // 4.1458 (local_instance_npc_ports.inc)
        case 37068:return makeCreaturePort<PortHorSpiritualReflection>(n); // 4.1458 (local_instance_npc_ports.inc)
        case 36788:return makeCreaturePort<PortPosDeathwhisperNecrolyte>(n); // 4.1458 (local_instance_npc_ports.inc)
        case 17948:return makeCreaturePort<PortHyjalTyrande>(n); // 4.1458 (local_instance_npc_ports.inc)
        case 16082:return makeCreaturePort<PortNaxxramasTrigger>(n); // 4.1458 (local_instance_npc_ports.inc)
        case 39190:return makeCreaturePort<PortLkWickedSpirit>(n); // 4.1458 (local_instance_npc_ports.inc)
        case 17260:return makeCreaturePort<PortNightbaneHelperTarget>(n); // 4.1458 (local_instance_npc_ports.inc)
        case 17578:return makeCreaturePort<PortTrainingDummy>(n); // 4.1458 (local_instance_npc_ports.inc)
        case 33571:return makeCreaturePort<PortStormBeaconSpawn>(n); // 4.1458 (local_instance_npc_ports.inc)
        case 16027:return makeCreaturePort<PortLivingPoison>(n); // 4.1458 (local_instance_npc_ports.inc)
        case 27657:case 27658:case 27659:return makeCreaturePort<PortOculusDrakegiver>(n); // 4.1463 (local_instance_npc_ports.inc)
        case 40429:return makeCreaturePort<PortXerestrasza>(n); // 4.1463 (local_instance_npc_ports.inc)
        case 37122:return makeCreaturePort<PortCaptainArnath>(n); // 4.1463 (local_instance_npc_ports.inc)
        case 37123:return makeCreaturePort<PortCaptainBrandon>(n); // 4.1463 (local_instance_npc_ports.inc)
        case 37124:return makeCreaturePort<PortCaptainGrondel>(n); // 4.1463 (local_instance_npc_ports.inc)
        case 37125:case 37495:return makeCreaturePort<PortCaptainRupert>(n); // 4.1900 (local_instance_npc_ports.inc)
        case 37672:case 38285:return makeCreaturePort<PortMutatedAbomination>(n); // 4.1900 (local_boss_ports_icc2.inc)
        case 28070:return makeCreaturePort<PortBrannHallsOfStone>(n); // 4.1900 (local_boss_ports_dungeons2.inc)
        case 33816:return makeCreaturePort<PortExpeditionDefender>(n); // 4.1900 (local_boss_ports_uld.inc)
        case 33259:return makeCreaturePort<PortExpeditionTrapper>(n); // 4.1900
        case 33245:return makeCreaturePort<PortRazorscaleSpawner>(n); // 4.1900
        case 34001:return makeCreaturePort<PortXtVoidZone>(n); // 4.1900
        case 33881:return makeCreaturePort<PortDeathRay>(n); // 4.1900 (local_boss_ports_uld5.inc)
        case 37491:return makeCreaturePort<PortCaptainArnath>(n); // 4.1900 the undead captains (UpdateEntry)
        case 37493:return makeCreaturePort<PortCaptainBrandon>(n); // 4.1900
        case 37494:return makeCreaturePort<PortCaptainGrondel>(n); // 4.1900
        case 37129:return makeCreaturePort<PortCrokScourgebane>(n); // 4.1900 (local_boss_ports_icc3.inc)
        case 37503:return makeCreaturePort<PortIccGauntletController>(n); // P16 (local_boss_ports_icc3.inc)
        case 31011:return makeCreaturePort<PortVhTeleportationPortal>(n); // 4.1464 (local_boss_ports_dungeons2.inc)
        case 30661:case 30961:case 30662:case 30962:case 30663:case 30918:case 30664:case 30963:
        case 30666:case 30667:case 30668:case 32191:return makeCreaturePort<PortVhTrash>(n); // 4.1464
        case 31079:return makeCreaturePort<PortVhAzureSaboteur>(n); // 4.1464
        case 29316:return makeCreaturePort<PortMoragg>(n); // 4.1464
        case 11946:return makeCreaturePort<PortDrekthar>(n); // 4.1468 (local_boss_ports_raids_wrath.inc)
        case 11948:return makeCreaturePort<PortVanndar>(n); // 4.1468
        case 11947:return makeCreaturePort<PortGalvangar>(n); // 4.1468
        case 11949:return makeCreaturePort<PortBalinda>(n); // 4.1468
        case 16118:return makeCreaturePort<PortKormok>(n); // 4.1468
        case 16807:return makeCreaturePort<PortNethekurse>(n); // 4.1468
        case 16097:return makeCreaturePort<PortIsalien>(n); // 4.1468
        case 26687:return makeCreaturePort<PortGortokPalehoof>(n); // 4.1466 (local_boss_ports_dungeons2.inc)
        case 26683:case 26684:case 26685:case 26686:return makeCreaturePort<PortPalehoofBeast>(n); // 4.1466
        case 27977:return makeCreaturePort<PortKrystallus>(n); // 4.1466
        case 15471:return makeCreaturePort<PortGeneralAndorov>(n); // 4.1465 (local_instance_npc_ports.inc)
        case 24175:return makeCreaturePort<PortAmanishiLookout>(n); // 4.1465 (local_instance_npc_ports.inc)
        case 24223:return makeCreaturePort<PortEagleTrashAggroTrigger>(n); // 4.1465 (local_instance_npc_ports.inc)
        case 24549:return makeCreaturePort<PortAmanishiTempest>(n); // 4.1465 (local_instance_npc_ports.inc)
        case 23999:case 23790:case 24024:case 24001:return makeCreaturePort<PortZulAmanHostage>(n); // 4.1465 (local_instance_npc_ports.inc)
        case 36990:case 36993:return makeCreaturePort<PortPosLeader>(n); // 4.1465 (local_instance_npc_ports.inc)
        case 10584:return makeCreaturePort<PortUrokDoomhowl>(n); // 4.1471 (local_boss_ports_raids_wrath.inc)
        case 16042:return makeCreaturePort<PortValthalak>(n); // 4.1471
        case 16080:return makeCreaturePort<PortMorGrayhoof>(n); // 4.1471
        case 17229:return makeCreaturePort<PortKilrek>(n); // 4.1471
        case 17248:return makeCreaturePort<PortDemonChain>(n); // 4.1471
        case 15688:return makeCreaturePort<PortTerestianIllhoof>(n); // 4.1471
        case 19220:return makeCreaturePort<PortPathaleon>(n); // 4.1471
        case 26532:return makeCreaturePort<PortChronoLordEpoch>(n); // 4.1469 (local_boss_ports_dungeons2.inc)
        case 26529:return makeCreaturePort<PortMeathook>(n); // 4.1469
        case 26533:return makeCreaturePort<PortMalGanis>(n); // 4.1469
        case 17848:return makeCreaturePort<PortLieutenantDrake>(n); // 4.1469
        case 29266:return makeCreaturePort<PortXevozz>(n); // 4.1474 (local_boss_ports_dungeons2.inc)
        case 9816:return makeCreaturePort<PortPyroguardEmberseer>(n); // 4.1472 (local_instance_npc_ports.inc)
        case 10316:return makeCreaturePort<PortBlackhandIncarcerator>(n); // 4.1472 (local_instance_npc_ports.inc)
        case 15932:return makeCreaturePort<PortGluth>(n); // 4.1473 (local_boss_ports_raids_wrath.inc)
        case 29310:return makeCreaturePort<PortJedogaShadowseeker>(n); // 4.1476 (local_boss_ports_wrath5.inc)
        case 30385:return makeCreaturePort<PortTwilightVolunteer>(n); // 4.1476
        case 27655:return makeCreaturePort<PortMageLordUrom>(n); // 4.1476
        case 15608:return makeCreaturePort<PortMedivhBm>(n); // 4.1475 (local_boss_ports_cot.inc)
        case 17838:return makeCreaturePort<PortTimeRift>(n); // 4.1475
        case 17879:return makeCreaturePort<PortChronoLordDeja>(n); // 4.1475
        case 17880:return makeCreaturePort<PortTemporus>(n); // 4.1475
        case 17881:return makeCreaturePort<PortAeonus>(n); // 4.1475
        case 37223:case 37221:return makeCreaturePort<PortHorLeader>(n); // 4.1478 (local_boss_ports_hor.inc)
        case 38175:case 38172:case 38567:case 38176:return makeCreaturePort<PortHorWaveTrash>(n); // 4.1478
        case 38112:case 38113:return makeCreaturePort<PortHorFalricMarwyn>(n); // 4.1478
        case 36723:return makeCreaturePort<PortHorFrostswornGeneral>(n); // 4.1478
        case 24358:return makeCreaturePort<PortHarrisonJones>(n); // 4.1478 (local_instance_npc_ports.inc)
        case 17895:case 17897:case 17898:case 17899:case 17905:case 17916:
            return makeCreaturePort<PortHyjalGroundTrash>(n); // 4.1477 (local_boss_ports_events.inc)
        case 17906:return makeCreaturePort<PortHyjalGargoyle>(n); // 4.1477
        case 17907:return makeCreaturePort<PortHyjalFrostWyrm>(n); // 4.1477
        case 17772:return makeCreaturePort<PortHyjalJaina>(n); // 4.1477
        case 17852:return makeCreaturePort<PortHyjalThrall>(n); // 4.1477
        case 16812:return makeCreaturePort<PortBarnes>(n); // 4.1477 (local_boss_ports_events.inc)
        case 17535:return makeCreaturePort<PortDorothee>(n); // 4.1477
        case 17548:return makeCreaturePort<PortTito>(n); // 4.1477
        case 17546:case 17543:case 17547:return makeCreaturePort<PortOzCompanion>(n); // 4.1477
        case 18168:return makeCreaturePort<PortCrone>(n); // 4.1477
        case 18412:return makeCreaturePort<PortCyclone>(n); // 4.1477
        case 17603:return makeCreaturePort<PortGrandmother>(n); // 4.1477
        case 17521:return makeCreaturePort<PortBigBadWolf>(n); // 4.1477
        case 17534:case 17533:return makeCreaturePort<PortOperaLover>(n); // 4.1477
        case 17876:return makeCreaturePort<PortThrallOldHillsbrad>(n); // 4.1480 (local_boss_ports_cot.inc)
        case 18887:return makeCreaturePort<PortTaretha>(n); // 4.1480
        case 17862:return makeCreaturePort<PortCaptainSkarloc>(n); // 4.1480
        case 18096:return makeCreaturePort<PortEpochHunter>(n); // 4.1480
        case 15952:return makeCreaturePort<PortMaexxna>(n); // 4.1479 (local_boss_ports_mechanisms.inc)
        case 16486:return makeCreaturePort<PortMaexxnaWebWrap>(n); // 4.1479
        case 15689:return makeCreaturePort<PortNetherspite>(n); // 4.1479 (local_boss_ports_mechanisms.inc)
        case 15114:return makeCreaturePort<PortGahzranka>(n); // 4.1479 (local_boss_ports_mechanisms.inc)
        case 27447:return makeCreaturePort<PortVarosCloudstrider>(n); // 4.1484 (local_boss_ports_r4.inc)
        case 17711:return makeCreaturePort<PortDoomwalker>(n); // 4.1494 (local_boss_ports_r5.inc)
        case 15687:return makeCreaturePort<PortMoroes>(n); // 4.1494
        case 23576:return makeCreaturePort<PortNalorakk>(n); // 4.1494
        case 21213:return makeCreaturePort<PortMorogrimTidewalker>(n); // 4.1479 (local_boss_ports_mechanisms.inc)
        case 36954:return makeCreaturePort<PortHorLichKing>(n); // 4.1481 (local_boss_ports_hor.inc)
        case 37158:return makeCreaturePort<PortHorQuelDelar>(n); // 4.1685 (local_boss_ports_hor.inc)
        case 37554:case 36955:return makeCreaturePort<PortHorLeaderSecond>(n); // 4.1481
        case 36940:case 36941:case 37069:return makeCreaturePort<PortHorEscapeAdd>(n); // 4.1481
        case 17888:return makeCreaturePort<PortKazrogal>(n); // 4.1482
        case 17842:return makeCreaturePort<PortAzgalor>(n); // 4.1482
        case 26499:return makeCreaturePort<PortArthasCos>(n); // 4.1483 (local_boss_ports_cot.inc)
        case 27827:return makeCreaturePort<PortCrateHelperCot>(n); // 4.1483
        case 26527:return makeCreaturePort<PortChromieStart>(n); // 4.1483
        case 27915:return makeCreaturePort<PortChromieMiddle>(n); // 4.1483
        case 28167:case 28169:case 31126:case 31127:return makeCreaturePort<PortStratholmeCitizen>(n); // 4.1483
        case 26530:return makeCreaturePort<PortSalramm>(n); // 4.1483
        case 16151:return makeCreaturePort<PortMidnight>(n); // 4.1506 (local_boss_ports_r6.inc)
        case 15550:case 16152:return makeCreaturePort<PortAttumen>(n); // 4.1506
        case 18831:return makeCreaturePort<PortHighKingMaulgar>(n); // 4.1506
        case 18834:return makeCreaturePort<PortOlmTheSummoner>(n); // 4.1506
        case 18835:return makeCreaturePort<PortKigglerTheCrazed>(n); // 4.1506
        case 18836:return makeCreaturePort<PortBlindeyeTheSeer>(n); // 4.1506
        case 18832:return makeCreaturePort<PortKroshFirehand>(n); // 4.1506
        case 16808:return makeCreaturePort<PortWarchiefKargath>(n); // 4.1506
        case 17611:return makeCreaturePort<PortWarchiefPortal>(n); // 4.1506
        case 16179:case 16180:case 16181:return makeCreaturePort<PortServantQuarters>(n); // 4.1514 (local_boss_ports_r7.inc)
        case 22252:return makeCreaturePort<PortDragonmawPeon>(n); // 4.1522 (local_creature_ports_quests.inc)
        case 20021:case 21817:case 21820:case 21821:case 21823:return makeCreaturePort<PortNetherDrake>(n); // P15 npc_nether_drake (local_creature_ports_quests.inc)
        case 37763:return makeCreaturePort<PortGrandMagisterRommath>(n); // 4.1673 (local_creature_ports_quests.inc)
        case 22083:return makeCreaturePort<PortLordIllidan>(n); // P15 Battle of the Crimson Watch (local_creature_ports_quests.inc)
        case 21797:return makeCreaturePort<PortAncientShadowmoonSpirit>(n); // P15 Teron Gorefiend, I am... (local_creature_ports_quests.inc)
        case 28998:return makeCreaturePort<PortOverlordDrakuru>(n); // P15 Betrayal (local_creature_ports_quests.inc)
        case 22075:case 22074:case 19797:return makeCreaturePort<PortIllidariSpawn>(n); // P15 npc_illidari_spawn
        case 22076:return makeCreaturePort<PortTorloth>(n); // P15 npc_torloth_the_magnificent
        case 620:return makeCreaturePort<PortChickenCluck>(n); // P15 npc_chicken_cluck (CLUCK! 3861)
        case 17651:return makeCreaturePort<PortImageOfMedivh>(n); // 4.1758 (local_creature_ports_quests.inc)
        case 25284:return makeCreaturePort<PortNerubarVictim>(n); // 4.1625 (local_creature_ports_quests.inc)
        case 24914:return makeCreaturePort<PortSorlof>(n); // 4.1900 (local_creature_ports_quests.inc)
        case 24210:return makeCreaturePort<PortRivenWidowCocoon>(n); // 4.1900
        case 37184:return makeCreaturePort<PortZafodBoombox>(n); // P16 (local_boss_ports_icc4.inc)
        case 37540:case 37215:return makeCreaturePort<PortIgbGunship>(n); // P16 npc_gunship (local_boss_ports_igb.inc)
        case 36948:case 36939:return makeCreaturePort<PortIgbCaptain>(n); // P16 the gunship captains (local_boss_ports_igb.inc)
        case 37116:case 37117:case 36969:case 36968:case 36978:case 36982:case 36950:case 36957:case 36961:case 36960:
            return makeCreaturePort<PortIgbCrew>(n); // P16 the gunship adds (local_boss_ports_igb.inc)
        case 27570:return makeCreaturePort<PortVentureCoStraggler>(n); // 4.1522
        case 27435:return makeCreaturePort<PortWintergardeMineBomb>(n); // 4.1629
        case 19823:return makeCreaturePort<PortCrazedColossus>(n); // 4.1636 (local_creature_ports_quests.inc)
        case 9453:return makeCreaturePort<PortAquementas>(n); // 4.1642 (local_creature_ports_quests.inc)
        case 27499:return makeCreaturePort<PortCagedPrisoner>(n); // 4.1666 (local_creature_ports_quests.inc)
        case 27409:return makeCreaturePort<PortDucalsHorse>(n); // 4.1666
        case 27593:return makeCreaturePort<PortRocketWarhead>(n); // 4.1754 (local_creature_ports_quests.inc)
        case 29028:return makeCreaturePort<PortProphetOfAkali>(n); // 4.1666
        case 20985:return makeCreaturePort<PortCaptainSaeed>(n); // 4.1676 (local_creature_ports_quests.inc)
        case 23002:return makeCreaturePort<PortRizzleSprysprocket>(n); // 4.1739 (local_creature_ports_quests.inc)
        case 24786:return makeCreaturePort<PortReefBull>(n); // 4.1742 (local_creature_ports_quests.inc)
        case 22923:return makeCreaturePort<PortSimonBunny>(n); // 4.1744 (local_creature_ports_quests.inc)
        case 24804:return makeCreaturePort<PortAttractedReefBull>(n); // 4.1742
        case 21847:return makeCreaturePort<PortFelGuardHound>(n); // 4.1766
        case 29560:return makeCreaturePort<PortLordArete>(n); // 4.1766
        case 30188:return makeCreaturePort<PortLlodGeneric>(n); // 4.1676 (local_creature_ports_quests.inc)
        case 30891:return makeCreaturePort<PortBlessedBanner>(n); // 4.1685 (local_creature_ports_quests.inc)
        case 32401:return makeCreaturePort<PortVarianWrynnBfu>(n); // 4.1690 (local_creature_ports_bfu.inc)
        case 32402:return makeCreaturePort<PortJainaBfu>(n); // 4.1690
        case 32483:return makeCreaturePort<PortBlightWorm>(n); // 4.1690
        case 32518:return makeCreaturePort<PortThrallBfu>(n); // 4.1690
        case 32365:return makeCreaturePort<PortSylvanasBfu>(n); // 4.1690
        case 7604:return makeCreaturePort<PortSergeantBly>(n); // 4.1693 (local_instance_npc_ports.inc)
        case 7607:return makeCreaturePort<PortWeegliBlastfuse>(n); // 4.1693 (local_instance_npc_ports.inc)
        case 7275:return makeCreaturePort<PortShadowpriestSezzziz>(n); // 4.1693 (local_instance_npc_ports.inc)
        case 27209:return makeCreaturePort<PortTorturerLeCraft>(n); // 4.1522
        case 4700:case 4701:case 4702:return makeCreaturePort<PortAgedDyingAncientKodo>(n); // 4.1522
        case 26588:return makeCreaturePort<PortEmily>(n); // 4.1522
        case 26590:return makeCreaturePort<PortRavenousWorg>(n); // 4.1522
        case 6626:return makeCreaturePort<PortPlucky>(n); // 4.1534 (local_creature_ports_quests.inc)
        case 9528:case 9529:return makeCreaturePort<PortRiverbreezeSilversky>(n); // 4.1861 (local_creature_ports_quests.inc)
        case 10300:return makeCreaturePort<PortRanshalla>(n); // 4.1538 (local_creature_ports_quests.inc)
        case 29639:return makeCreaturePort<PortBrunnhildarPrisoner>(n); // 4.1586 (local_creature_ports_quests.inc)
        case 29709:return makeCreaturePort<PortFreedProtoDrake>(n); // 4.1586
        case 30275:return makeCreaturePort<PortWildWyrm>(n); // 4.1591 (local_creature_ports_quests.inc)
        case 31406:case 31838:case 32512:case 32513:return makeCreaturePort<PortInfraGreenBomber>(n); // R6 F8 (local_creature_ports_quests.inc)
        case 30470:case 30585:return makeCreaturePort<PortPreparationsForWar>(n); // R6 F8
        case 29173:return makeCreaturePort<PortDarionMograineLightOfDawn>(n); // 4.1595 (local_creature_ports_quests.inc)
        case 32239:return makeCreaturePort<PortTirionsGambitTirion>(n); // 4.1595
        case 24364:case 24527:return makeCreaturePort<PortBrewfestKegThrower>(n); // 4.1549 (local_creature_ports_quests.inc)
        case 23558:case 24497:return makeCreaturePort<PortBrewfestKegReceiver>(n); // 4.1549
        case 24202:case 24203:case 24204:case 24205:return makeCreaturePort<PortBrewfestBarkTrigger>(n); // 4.1549
        case 11625:return makeCreaturePort<PortCorkGizelton>(n); // 4.1538
        case 14494:return makeCreaturePort<PortErisHavenfire>(n); // 4.1538
        case 14484:case 14485:case 14489:return makeCreaturePort<PortBalanceOfLightAndShadow>(n); // 4.1538
        case 37205:return makeCreaturePort<PortThalorienDawnseeker>(n); // 4.1538
        case 23340:case 23342:case 23344:case 23345:case 23346:case 23348:return makeCreaturePort<PortDragonmawRacer>(n); // 4.1538
        case 15690:return makeCreaturePort<PortMalchezaar>(n); // 4.1514
        case 17646:return makeCreaturePort<PortNetherspiteInfernal>(n); // 4.1514
        case 17650:return makeCreaturePort<PortMalchezaarAxe>(n); // 4.1514
        case 22898:return makeCreaturePort<PortSupremus>(n); // 4.1514
        case 23095:return makeCreaturePort<PortSupremusPunchStalker>(n); // 4.1514
        case 15263:return makeCreaturePort<PortSkeram>(n); // 4.1514
        case 19044:return makeCreaturePort<PortGruul>(n); // 4.1521
        case 22947:return makeCreaturePort<PortMotherShahraz>(n); // 4.1525
        case 15509:return makeCreaturePort<PortHuhuran>(n); // 4.1526
        case 16524:return makeCreaturePort<PortShadeOfAran>(n); // 4.1530 (local_boss_ports_kz2.inc)
        case 17161:return makeCreaturePort<PortAranBlizzard>(n); // 4.1530
        case 17225:return makeCreaturePort<PortNightbane>(n); // 4.1530
        case 17968:return makeCreaturePort<PortArchimonde>(n); // 4.1530
        case 18095:return makeCreaturePort<PortDoomfire>(n); // 4.1530
        case 18104:return makeCreaturePort<PortDoomfireSpirit>(n); // 4.1530
        case 17946:return makeCreaturePort<PortAncientWisp>(n); // 4.1530
        case 15957:return makeCreaturePort<PortOuroSpawner>(n); // 4.1526
        case 15517:return makeCreaturePort<PortOuro>(n); // 4.1526
        case 15712:return makeCreaturePort<PortDirtMound>(n); // 4.1526
        case 22887:return makeCreaturePort<PortNajentus>(n); // 4.1528
        case 22948:return makeCreaturePort<PortGurtoggBloodboil>(n); // 4.1528
        case 22871:return makeCreaturePort<PortTeronGorefiend>(n); // 4.1528
        case 22841:return makeCreaturePort<PortShadeOfAkama>(n); // 4.1528
        case 23191:return makeCreaturePort<PortAkamaShade>(n); // 4.1528
        case 23210:return makeCreaturePort<PortCreatureGeneratorAkama>(n); // 4.1528
        case 23215:return makeCreaturePort<PortAshtongueSorcerer>(n); // 4.1528
        case 23421:return makeCreaturePort<PortAshtongueChanneler>(n); // 4.1528
        case 22856:return makeCreaturePort<PortReliquaryOfSouls>(n); // 4.1535
        case 23418:return makeCreaturePort<PortEssenceOfSuffering>(n); // 4.1535
        case 23419:return makeCreaturePort<PortEssenceOfDesire>(n); // 4.1535
        case 23420:return makeCreaturePort<PortEssenceOfAnger>(n); // 4.1535
        case 23426:return makeCreaturePort<PortIllidariCouncil>(n); // 4.1535
        case 22949:return makeCreaturePort<PortGathiosTheShatterer>(n); // 4.1535
        case 22950:return makeCreaturePort<PortHighNethermancerZerevor>(n); // 4.1535
        case 22951:return makeCreaturePort<PortLadyMalande>(n); // 4.1535
        case 22952:return makeCreaturePort<PortVerasDarkshadow>(n); // 4.1535
        case 22917:return makeCreaturePort<PortIllidanStormrage>(n); // 4.1541
        case 23089:return makeCreaturePort<PortAkamaIllidan>(n); // 4.1541
        case 23197:return makeCreaturePort<PortMaievIllidan>(n); // 4.1541
        case 23304:return makeCreaturePort<PortCageTrapTrigger>(n); // 4.1541
        case 23498:return makeCreaturePort<PortParasiticShadowfiend>(n); // 4.1541
        case 22996:return makeCreaturePort<PortBladeOfAzzinoth>(n); // 4.1541
        case 22997:return makeCreaturePort<PortFlameOfAzzinoth>(n); // 4.1541
        case 23375:return makeCreaturePort<PortShadowDemonIllidan>(n); // 4.1541
        case 24882:return makeCreaturePort<PortBrutallus>(n); // 4.1529
        case 24895:return makeCreaturePort<PortMadrigosa>(n); // 4.1529
        case 25038:return makeCreaturePort<PortFelmyst>(n); // 4.1536
        case 25265:return makeCreaturePort<PortDemonicVapor>(n); // 4.1536
        case 25267:return makeCreaturePort<PortDemonicVaporTrail>(n); // 4.1536
        case 25165:return makeCreaturePort<PortSacrolash>(n); // 4.1536
        case 25166:return makeCreaturePort<PortAlythess>(n); // 4.1536
        case 24844:return makeCreaturePort<PortKalecgosFelmyst>(n); // 4.1542
        case 24850:return makeCreaturePort<PortKalecgos>(n); // 4.1542
        case 24892:return makeCreaturePort<PortSathrovarr>(n); // 4.1542
        case 24891:return makeCreaturePort<PortKalec>(n); // 4.1542
        case 25741:return makeCreaturePort<PortMuru>(n); // 4.1546
        case 25840:return makeCreaturePort<PortEntropius>(n); // 4.1546
        case 25744:return makeCreaturePort<PortDarkFiend>(n); // 4.1546
        case 25855:return makeCreaturePort<PortSingularity>(n); // 4.1546
        case 25879:return makeCreaturePort<PortEntropiusDarkness>(n); // 4.1546
        case 25799:return makeCreaturePort<PortFuryMage>(n); // 4.1546
        case 25608:return makeCreaturePort<PortKjController>(n); // 4.1546
        case 25315:return makeCreaturePort<PortKiljaeden>(n); // 4.1546
        case 25603:return makeCreaturePort<PortFelfirePortal>(n); // 4.1546
        case 25502:return makeCreaturePort<PortShieldOrb>(n); // 4.1546
        case 25653:return makeCreaturePort<PortBlueDrake>(n); // 4.1546
        case 25319:return makeCreaturePort<PortKalecgosKj>(n); // 4.1546
        case 12057:return makeCreaturePort<PortGarr>(n); // 4.1521
        case 12099:return makeCreaturePort<PortGarrFiresworn>(n); // 4.1521
        case 18805:return makeCreaturePort<PortSolarian>(n); // 4.1524
        case 19514:return makeCreaturePort<PortAlar>(n); // 4.1524
        case 19622:return makeCreaturePort<PortKaelthas>(n); // 4.1532
        case 20064:case 20060:case 20062:case 20063:return makeCreaturePort<PortKaelAdvisor>(n); // 4.1532
        case 21369:return makeCreaturePort<PortKaelFlameStrikeTrigger>(n); // 4.1532
        case 21216:return makeCreaturePort<PortHydrossTheUnstable>(n); // 4.1531 (local_boss_ports_ssc.inc)
        case 21214:return makeCreaturePort<PortFathomlordKarathress>(n); // 4.1531
        case 21964:case 21965:case 21966:return makeCreaturePort<PortFathomguard>(n); // 4.1531
        case 21217:return makeCreaturePort<PortTheLurkerBelow>(n); // 4.1539
        case 21215:return makeCreaturePort<PortLeotherasTheBlind>(n); // 4.1539
        case 21857:return makeCreaturePort<PortInnerDemon>(n); // 4.1539
        case 21212:return makeCreaturePort<PortLadyVashj>(n); // 4.1539
        case 24239:return makeCreaturePort<PortHexLordMalacrass>(n); // 4.1545
        case 24240:return makeCreaturePort<PortAlysonAntille>(n); // 4.1545
        case 23578:return makeCreaturePort<PortJanalai>(n); // 4.1545
        case 23818:return makeCreaturePort<PortJanalaiHatcher>(n); // 4.1545
        case 23577:return makeCreaturePort<PortHalazzi>(n); // 4.1545
        case 23574:return makeCreaturePort<PortAkilzon>(n); // 4.1545
        case 24858:return makeCreaturePort<PortSoaringEagle>(n); // 4.1545
        case 23863:return makeCreaturePort<PortZuljin>(n); // 4.1545
        case 24136:return makeCreaturePort<PortFeatherVortex>(n); // 4.1545
        case 15511:return makeCreaturePort<PortKri>(n); // 4.1545
        case 15544:return makeCreaturePort<PortVem>(n); // 4.1545
        case 15543:return makeCreaturePort<PortYauj>(n); // 4.1545
        case 15299:return makeCreaturePort<PortViscidus>(n); // 4.1545
        case 15667:return makeCreaturePort<PortGlobOfViscidus>(n); // 4.1545
        case 15925:return makeCreaturePort<PortToxicSlime>(n); // 4.1545
        case 15276:return makeCreaturePort<PortVeklor>(n); // 4.1545
        case 15275:return makeCreaturePort<PortVeknilash>(n); // 4.1545
        case 15589:return makeCreaturePort<PortEyeOfCthun>(n); // 4.1545
        case 15727:return makeCreaturePort<PortCthun>(n); // 4.1545
        case 15726:return makeCreaturePort<PortEyeTentacle>(n); // 4.1545
        case 15725:return makeCreaturePort<PortClawTentacle>(n); // 4.1545
        case 15728:return makeCreaturePort<PortGiantClawTentacle>(n); // 4.1545
        case 15334:return makeCreaturePort<PortGiantEyeTentacle>(n); // 4.1545
        case 33118:return makeCreaturePort<PortIgnis>(n); // 4.1544
        case 33121:return makeCreaturePort<PortIronConstruct>(n); // 4.1544
        case 33515:return makeCreaturePort<PortAuriaya>(n); // 4.1550
        case 34014:return makeCreaturePort<PortSanctumSentry>(n); // 4.1550
        case 34035:return makeCreaturePort<PortFeralDefender>(n); // 4.1550
        case 32906:return makeCreaturePort<PortFreya>(n); // 4.1550
        case 32914:return makeCreaturePort<PortElderStonebark>(n); // 4.1550
        case 32915:return makeCreaturePort<PortElderBrightleaf>(n); // 4.1550
        case 32913:return makeCreaturePort<PortElderIronbranch>(n); // 4.1550
        case 33203:return makeCreaturePort<PortFreyaSummons>(n); // 4.1550
        case 33202:return makeCreaturePort<PortFreyaSummons>(n); // 4.1550
        case 32919:return makeCreaturePort<PortFreyaSummons>(n); // 4.1550
        case 32916:return makeCreaturePort<PortFreyaSummons>(n); // 4.1550
        case 32918:return makeCreaturePort<PortFreyaSummons>(n); // 4.1550
        case 33215:return makeCreaturePort<PortHealthySpore>(n); // 4.1550
        case 34129:return makeCreaturePort<PortNatureBomb>(n); // 4.1550
        case 32845:return makeCreaturePort<PortHodir>(n); // 4.1550
        case 32926:return makeCreaturePort<PortHodirFlashFreeze>(n); // 4.1899
        case 32938:return makeCreaturePort<PortHodirFlashFreeze>(n); // 4.1899
        case 33342:return makeCreaturePort<PortHodirToastyFire>(n); // 4.1899
        case 32897:return makeCreaturePort<PortHodirHelper>(n); // 4.1899
        case 33326:return makeCreaturePort<PortHodirHelper>(n); // 4.1899
        case 32948:return makeCreaturePort<PortHodirHelper>(n); // 4.1899
        case 33330:return makeCreaturePort<PortHodirHelper>(n); // 4.1899
        case 32901:return makeCreaturePort<PortHodirHelper>(n); // 4.1899
        case 33325:return makeCreaturePort<PortHodirHelper>(n); // 4.1899
        case 32941:return makeCreaturePort<PortHodirHelper>(n); // 4.1899
        case 33333:return makeCreaturePort<PortHodirHelper>(n); // 4.1899
        case 32900:return makeCreaturePort<PortHodirHelper>(n); // 4.1899
        case 33328:return makeCreaturePort<PortHodirHelper>(n); // 4.1899
        case 32950:return makeCreaturePort<PortHodirHelper>(n); // 4.1899
        case 33332:return makeCreaturePort<PortHodirHelper>(n); // 4.1899
        case 32893:return makeCreaturePort<PortHodirHelper>(n); // 4.1899
        case 33327:return makeCreaturePort<PortHodirHelper>(n); // 4.1899
        case 32946:return makeCreaturePort<PortHodirHelper>(n); // 4.1899
        case 33331:return makeCreaturePort<PortHodirHelper>(n); // 4.1899
        case 33271:return makeCreaturePort<PortVezax>(n); // 4.1559
        case 33488:return makeCreaturePort<PortSaroniteVapors>(n); // 4.1559
        case 33524:return makeCreaturePort<PortSaroniteAnimus>(n); // 4.1559
        case 32865:return makeCreaturePort<PortThorim>(n); // 4.1559
        case 33196:return makeCreaturePort<PortSif>(n); // 4.1559
        case 32882:case 32883:case 32885:case 32886:case 32907:case 32908:return makeCreaturePort<PortThorimStartNpc>(n); // 4.1559
        case 32874:case 32875:case 33110:return makeCreaturePort<PortThorimGauntletNpc>(n); // 4.1559
        case 32872:return makeCreaturePort<PortRunicColossus>(n); // 4.1559
        case 32873:return makeCreaturePort<PortAncientRuneGiant>(n); // 4.1559
        case 32876:case 32877:case 32878:case 32904:return makeCreaturePort<PortThorimArenaNpc>(n); // 4.1559
        case 33054:case 33725:return makeCreaturePort<PortThorimTrap>(n); // 4.1559
        case 32871:return makeCreaturePort<PortAlgalon>(n); // 4.1564
        case 34064:return makeCreaturePort<PortBrannAlgalon>(n); // 4.1564
        case 32955:return makeCreaturePort<PortCollapsingStar>(n); // 4.1564
        case 33052:return makeCreaturePort<PortLivingConstellation>(n); // 4.1564
        case 34099:return makeCreaturePort<PortAlgalonWormHole>(n); // 4.1564
        case 33350:return makeCreaturePort<PortMimiron>(n); // 4.1564
        case 33432:return makeCreaturePort<PortLeviathanMk2>(n); // 4.1564
        case 34362:return makeCreaturePort<PortProximityMine>(n); // 4.1564
        case 33651:return makeCreaturePort<PortVx001>(n); // 4.1564
        case 33670:return makeCreaturePort<PortAcu>(n); // 4.1564
        case 33134:return makeCreaturePort<PortSara>(n); // 4.1567
        case 33292:return makeCreaturePort<PortYoggCloud>(n); // 4.1567
        case 33136:return makeCreaturePort<PortGuardianOfYs>(n); // 4.1567
        case 33288:return makeCreaturePort<PortYoggSaron>(n); // 4.1567
        case 33890:return makeCreaturePort<PortYoggBrain>(n); // 4.1567
        case 33882:return makeCreaturePort<PortDeathOrb>(n); // 4.1567
        case 33966:return makeCreaturePort<PortCrusherTentacle>(n); // 4.1567
        case 33985:return makeCreaturePort<PortCorruptorTentacle>(n); // 4.1567
        case 33983:return makeCreaturePort<PortConstrictorTentacle>(n); // 4.1567
        case 33410:case 33411:case 33412:case 33413:return makeCreaturePort<PortYoggKeeper>(n); // 4.1567
        case 34072:return makeCreaturePort<PortDescendPortal>(n); // 4.1567
        case 33988:case 36064:return makeCreaturePort<PortImmortalGuardian>(n); // 4.1567
        case 10184:return makeCreaturePort<PortOnyxia>(n); // 4.1574
        case 36561:return makeCreaturePort<PortOnyxianLairGuard>(n); // 4.1574
        case 31125:return makeCreaturePort<PortArchavon>(n); // 4.1574
        case 28860:return makeCreaturePort<PortSartharion>(n); // 4.1574
        case 30449:case 30451:case 30452:return makeCreaturePort<PortSartharionDrake>(n); // 4.1574
        case 30882:case 30890:return makeCreaturePort<PortTwilightSummon>(n); // 4.1574
        case 36612:return makeCreaturePort<PortLordMarrowgar>(n); // 4.1579
        case 36672:return makeCreaturePort<PortColdflame>(n); // 4.1579
        case 36619:return makeCreaturePort<PortBoneSpike>(n); // 4.1579
        case 36855:return makeCreaturePort<PortLadyDeathwhisper>(n); // 4.1579
        case 38472:return makeCreaturePort<PortDarnavan>(n); // 4.1636
        case 38485:return makeCreaturePort<PortDarnavan>(n); // 4.1899 the 25-player Darnavan
        case 37890:case 38009:case 38135:return makeCreaturePort<PortCultFanatic>(n); // 4.1579
        case 37949:case 38010:case 38136:return makeCreaturePort<PortCultAdherent>(n); // 4.1579
        case 38222:return makeCreaturePort<PortVengefulShade>(n); // 4.1579
        case 37813:return makeCreaturePort<PortDeathbringerSaurfang>(n); // 4.1579
        case 38508:return makeCreaturePort<PortBloodBeast>(n); // 4.1579
        case 37187:return makeCreaturePort<PortHighOverlordSaurfangIcc>(n); // 4.1579
        case 37920:return makeCreaturePort<PortSaurfangEvent>(n); // 4.1579
        case 36626:return makeCreaturePort<PortFestergut>(n); // 4.1584
        case 37025:return makeCreaturePort<PortStinkyIcc>(n); // 4.1584
        case 36627:return makeCreaturePort<PortRotface>(n); // 4.1584
        case 38501:return makeCreaturePort<PortAlchemistAdrianna>(n); // 4.1673 (local_boss_ports_icc2.inc)
        case 36897:return makeCreaturePort<PortLittleOoze>(n); // 4.1584
        case 36899:return makeCreaturePort<PortBigOoze>(n); // 4.1584
        case 37217:return makeCreaturePort<PortPreciousIcc>(n); // 4.1584
        case 36678:return makeCreaturePort<PortProfessorPutricide>(n); // 4.1584
        case 37697:return makeCreaturePort<PortVolatileOoze>(n); // 4.1584
        case 37562:return makeCreaturePort<PortGasCloud>(n); // 4.1584
        case 37972:return makeCreaturePort<PortPrinceKeleseth>(n); // 4.1584
        case 37973:return makeCreaturePort<PortPrinceTaldaram>(n); // 4.1584
        case 37970:return makeCreaturePort<PortPrinceValanar>(n); // 4.1584
        case 38004:return makeCreaturePort<PortLanaThelIntro>(n); // 4.1584
        case 38369:return makeCreaturePort<PortDarkNucleus>(n); // 4.1584
        case 38332:case 38451:return makeCreaturePort<PortBallOfFlame>(n); // 4.1584
        case 38454:return makeCreaturePort<PortKineticBomb>(n); // 4.1584
        case 37955:return makeCreaturePort<PortBloodQueenLanaThel>(n); // 4.1584
        case 37126:return makeCreaturePort<PortSisterSvalna>(n); // 4.1589
        case 38248:return makeCreaturePort<PortImpalingSpear>(n); // 4.1589
        case 36980:return makeCreaturePort<PortIceTomb>(n); // 4.1589
        case 36853:return makeCreaturePort<PortSindragosa>(n); // 4.1589
        case 37534:return makeCreaturePort<PortSpinestalker>(n); // 4.1589
        case 37533:return makeCreaturePort<PortRimefang>(n); // 4.1589
        case 38995:return makeCreaturePort<PortTirionFordringTft>(n); // 4.1589
        case 36597:return makeCreaturePort<PortTheLichKing>(n); // 4.1589
        case 36789:return makeCreaturePort<PortValithria>(n); // 4.1898
        case 38752:return makeCreaturePort<PortGreenDragonTrigger>(n); // 4.1898
        case 38153:return makeCreaturePort<PortLichKingValithria>(n); // 4.1898
        case 37868:return makeCreaturePort<PortRisenArchmage>(n); // 4.1898
        case 36791:return makeCreaturePort<PortBlazingSkeleton>(n); // 4.1898
        case 37863:return makeCreaturePort<PortSuppresser>(n); // 4.1898
        case 37934:return makeCreaturePort<PortBlisteringZombie>(n); // 4.1898
        case 37886:return makeCreaturePort<PortGluttonousAbomination>(n); // 4.1898
        case 37907:return makeCreaturePort<PortRotWorm>(n); // 4.1899
        case 37985:return makeCreaturePort<PortValithriaCloud>(n); // 4.1899
        case 38421:return makeCreaturePort<PortValithriaCloud>(n); // 4.1899
        case 37945:return makeCreaturePort<PortValithriaPortal>(n); // 4.1899
        case 38430:return makeCreaturePort<PortValithriaPortal>(n); // 4.1899
        case 39217:return makeCreaturePort<PortTerenasFrostmourne>(n); // 4.1899
        case 36823:return makeCreaturePort<PortTerenasFrostmourneNormal>(n); // 4.1899
        case 36824:return makeCreaturePort<PortSpiritWarden>(n); // 4.1899
        case 37698:return makeCreaturePort<PortShamblingHorrorIcc>(n); // 4.1589
        case 36633:return makeCreaturePort<PortIccIceSphere>(n); // 4.1589
        case 36701:return makeCreaturePort<PortRagingSpirit>(n); // 4.1589
        case 36609:return makeCreaturePort<PortValkyrShadowguard>(n); // 4.1589
        case 37799:return makeCreaturePort<PortVileSpirit>(n); // 4.1589
        case 37695:return makeCreaturePort<PortDrudgeGhoulIcc>(n); // 4.1589
        case 34816:return makeCreaturePort<PortBarrettRamsey>(n); // 4.1593
        case 34796:return makeCreaturePort<PortGormok>(n); // 4.1593
        case 34800:return makeCreaturePort<PortSnoboldVassal>(n); // 4.1593
        case 35144:case 34799:return makeCreaturePort<PortJormungar>(n); // 4.1593
        case 34797:return makeCreaturePort<PortIcehowl>(n); // 4.1593
        case 34780:return makeCreaturePort<PortJaraxxus>(n); // 4.1593
        case 34815:return makeCreaturePort<PortFelInfernal>(n); // 4.1593
        case 34826:return makeCreaturePort<PortMistressOfPain>(n); // 4.1593
        case 34441:case 34444:case 34445:case 34447:case 34448:case 34449:case 34450:case 34451:case 34453:case 34454:case 34455:
        case 34456:case 34458:case 34459:case 34460:case 34461:case 34463:case 34465:case 34466:case 34467:case 34468:case 34469:
        case 34470:case 34471:case 34472:case 34473:case 34474:case 34475:case 35465:case 35610:
            return makeCreaturePort<PortTocChampion>(n); // 4.1593
        case 34497:case 34496:return makeCreaturePort<PortTwinValkyr>(n); // 4.1593
        case 34567:case 34568:return makeCreaturePort<PortEssenceOfTwin>(n); // 4.1593
        case 34628:case 34630:return makeCreaturePort<PortConcentratedBall>(n); // 4.1593
        case 34564:return makeCreaturePort<PortAnubarakTrial>(n); // 4.1593
        case 34605:return makeCreaturePort<PortSwarmScarab>(n); // 4.1593
        case 34606:return makeCreaturePort<PortFrostSphere>(n); // 4.1593
        case 34607:return makeCreaturePort<PortNerubianBurrower>(n); // 4.1593
        case 34660:return makeCreaturePort<PortAnubarakSpike>(n); // 4.1593
        case 14517:return makeCreaturePort<PortJeklik>(n); // 4.1599
        case 14750:return makeCreaturePort<PortBatrider>(n); // 4.1599
        case 14510:return makeCreaturePort<PortMarli>(n); // 4.1599
        case 15041:return makeCreaturePort<PortSpawnOfMarli>(n); // 4.1599
        case 11380:return makeCreaturePort<PortJindo>(n); // 4.1599
        case 14987:return makeCreaturePort<PortHealingWard>(n); // 4.1599
        case 14986:return makeCreaturePort<PortShadeOfJindo>(n); // 4.1599
        case 15112:return makeCreaturePort<PortBrainWashTotem>(n); // 4.1599
        case 14515:return makeCreaturePort<PortArlokk>(n); // 4.1599
        case 15101:return makeCreaturePort<PortZulianProwler>(n); // 4.1599
        case 14834:return makeCreaturePort<PortHakkar>(n); // 4.1599
        case 24560:return makeCreaturePort<PortDelrissa>(n); // 4.1599
        case 24557:case 24558:case 24554:case 24561:case 24559:case 24555:case 24553:case 24556:return makeCreaturePort<PortDelrissaLackey>(n); // 4.1599
        case 24664:return makeCreaturePort<PortFelbloodKaelthas>(n); // 4.1599
        case 15931:return makeCreaturePort<PortGrobbulus>(n); // 4.1604
        case 16363:return makeCreaturePort<PortGrobbulusCloud>(n); // 4.1604
        case 16060:return makeCreaturePort<PortGothik>(n); // 4.1604
        case 16124:case 16125:case 16126:case 16127:case 16148:case 16149:case 16150:return makeCreaturePort<PortGothikMinion>(n); // 4.1604
        case 15990:return makeCreaturePort<PortKelThuzad>(n); // 4.1604
        case 16427:case 16428:case 16429:case 16441:return makeCreaturePort<PortKelThuzadMinion>(n); // 4.1604
        case 15989:return makeCreaturePort<PortSapphiron>(n); // 4.1604
        case 15928:return makeCreaturePort<PortThaddius>(n); // 4.1604
        case 15929:case 15930:return makeCreaturePort<PortThaddiusSummon>(n); // 4.1604
        case 16218:return makeCreaturePort<PortTeslaCoil>(n); // 4.1604
        case 36497:return makeCreaturePort<PortBronjahm>(n); // 4.1604
        case 36535:return makeCreaturePort<PortCorruptedSoulFragment>(n); // 4.1604
        case 36502:return makeCreaturePort<PortDevourerOfSouls>(n); // 4.1604
        case 36494:return makeCreaturePort<PortGarfrost>(n); // 4.1604
        case 36476:return makeCreaturePort<PortIck>(n); // 4.1604
        case 37581:return makeCreaturePort<PortPosGeneralSecond>(n); // 4.1899
        case 37580:return makeCreaturePort<PortPosGeneralSecond>(n); // 4.1899
        case 36477:return makeCreaturePort<PortKrick>(n); // 4.1604
        case 36794:return makeCreaturePort<PortTyrannusEvents>(n); // 4.1899
        case 29306:return makeCreaturePort<PortGalDarah>(n); // 4.1609
        case 26630:return makeCreaturePort<PortTrollgore>(n); // 4.1609
        case 26632:return makeCreaturePort<PortTharonJa>(n); // 4.1609
        case 30258:return makeCreaturePort<PortAmanitar>(n); // 4.1609
        case 30106:return makeCreaturePort<PortTaldaramFlameSphere>(n); // 4.1609
        case 29308:return makeCreaturePort<PortTaldaram>(n); // 4.1609
        case 26731:return makeCreaturePort<PortTelestra>(n); // 4.1609
        case 23954:return makeCreaturePort<PortIngvar>(n); // 4.1609
        case 29364:return makeCreaturePort<PortVoidSentry>(n); // 4.1609
        case 29314:return makeCreaturePort<PortZuramat>(n); // 4.1609
        case 29240:return makeCreaturePort<PortStormforgedLieutenant>(n); // 4.1609
        case 28586:return makeCreaturePort<PortBjarngrim>(n); // 4.1609
        case 26631:return makeCreaturePort<PortNovos>(n); // 4.1613
        case 29311:return makeCreaturePort<PortVolazj>(n); // 4.1613
        case 29281:return makeCreaturePort<PortSvala>(n); // 4.1613
        case 27281:return makeCreaturePort<PortRitualChanneler>(n); // 4.1613
        case 28921:return makeCreaturePort<PortHadronox>(n); // 4.1613
        case 28922:return makeCreaturePort<PortHadronoxPack>(n); // 4.1613
        case 29117:return makeCreaturePort<PortHadronoxPack>(n); // 4.1613
        case 29118:return makeCreaturePort<PortHadronoxPack>(n); // 4.1613
        case 29119:return makeCreaturePort<PortHadronoxPack>(n); // 4.1613
        case 29120:return makeCreaturePort<PortAnubArak>(n); // 4.1613
        case 29307:return makeCreaturePort<PortDrakkariColossus>(n); // 4.1613
        case 29573:return makeCreaturePort<PortDrakkariElemental>(n); // 4.1613
        case 36658:return makeCreaturePort<PortTyrannus>(n); // 4.1613
        case 35004:return makeCreaturePort<PortToc5Announcer>(n); // 4.1623
        case 35005:return makeCreaturePort<PortToc5Announcer>(n); // 4.1623
        case 34657:return makeCreaturePort<PortToc5GrandChampion>(n); // 4.1623
        case 34701:return makeCreaturePort<PortToc5GrandChampion>(n); // 4.1623
        case 34702:return makeCreaturePort<PortToc5GrandChampion>(n); // 4.1623
        case 34703:return makeCreaturePort<PortToc5GrandChampion>(n); // 4.1623
        case 34705:return makeCreaturePort<PortToc5GrandChampion>(n); // 4.1623
        case 35569:return makeCreaturePort<PortToc5GrandChampion>(n); // 4.1623
        case 35570:return makeCreaturePort<PortToc5GrandChampion>(n); // 4.1623
        case 35571:return makeCreaturePort<PortToc5GrandChampion>(n); // 4.1623
        case 35572:return makeCreaturePort<PortToc5GrandChampion>(n); // 4.1623
        case 35617:return makeCreaturePort<PortToc5GrandChampion>(n); // 4.1623
        case 35314:return makeCreaturePort<PortToc5ChampionMinion>(n); // 4.1623
        case 35323:return makeCreaturePort<PortToc5ChampionMinion>(n); // 4.1623
        case 35325:return makeCreaturePort<PortToc5ChampionMinion>(n); // 4.1623
        case 35326:return makeCreaturePort<PortToc5ChampionMinion>(n); // 4.1623
        case 35327:return makeCreaturePort<PortToc5ChampionMinion>(n); // 4.1623
        case 35328:return makeCreaturePort<PortToc5ChampionMinion>(n); // 4.1623
        case 35329:return makeCreaturePort<PortToc5ChampionMinion>(n); // 4.1623
        case 35330:return makeCreaturePort<PortToc5ChampionMinion>(n); // 4.1623
        case 35331:return makeCreaturePort<PortToc5ChampionMinion>(n); // 4.1623
        case 35332:return makeCreaturePort<PortToc5ChampionMinion>(n); // 4.1623
        case 35119:return makeCreaturePort<PortEadric>(n); // 4.1623
        case 34928:return makeCreaturePort<PortPaletress>(n); // 4.1623
        case 34942:return makeCreaturePort<PortMemory>(n); // 4.1623
        case 35028:return makeCreaturePort<PortMemory>(n); // 4.1623
        case 35029:return makeCreaturePort<PortMemory>(n); // 4.1623
        case 35030:return makeCreaturePort<PortMemory>(n); // 4.1623
        case 35031:return makeCreaturePort<PortMemory>(n); // 4.1623
        case 35032:return makeCreaturePort<PortMemory>(n); // 4.1623
        case 35033:return makeCreaturePort<PortMemory>(n); // 4.1623
        case 35034:return makeCreaturePort<PortMemory>(n); // 4.1623
        case 35036:return makeCreaturePort<PortMemory>(n); // 4.1623
        case 35037:return makeCreaturePort<PortMemory>(n); // 4.1623
        case 35038:return makeCreaturePort<PortMemory>(n); // 4.1623
        case 35039:return makeCreaturePort<PortMemory>(n); // 4.1623
        case 35040:return makeCreaturePort<PortMemory>(n); // 4.1623
        case 35041:return makeCreaturePort<PortMemory>(n); // 4.1623
        case 35042:return makeCreaturePort<PortMemory>(n); // 4.1623
        case 35043:return makeCreaturePort<PortMemory>(n); // 4.1623
        case 35044:return makeCreaturePort<PortMemory>(n); // 4.1623
        case 35045:return makeCreaturePort<PortMemory>(n); // 4.1623
        case 35046:return makeCreaturePort<PortMemory>(n); // 4.1623
        case 35047:return makeCreaturePort<PortMemory>(n); // 4.1623
        case 35048:return makeCreaturePort<PortMemory>(n); // 4.1623
        case 35049:return makeCreaturePort<PortMemory>(n); // 4.1623
        case 35050:return makeCreaturePort<PortMemory>(n); // 4.1623
        case 35051:return makeCreaturePort<PortMemory>(n); // 4.1623
        case 35052:return makeCreaturePort<PortMemory>(n); // 4.1623
        case 35305:return makeCreaturePort<PortArgentSoldier>(n); // 4.1623
        case 35307:return makeCreaturePort<PortArgentSoldier>(n); // 4.1623
        case 35309:return makeCreaturePort<PortArgentSoldier>(n); // 4.1623
        case 35451:return makeCreaturePort<PortBlackKnight>(n); // 4.1623
        case 35491:return makeCreaturePort<PortBlackKnightGryphon>(n); // 4.1623
        case 35545:return makeCreaturePort<PortBlackKnightGhoul>(n); // 4.1623
        case 35564:return makeCreaturePort<PortBlackKnightGhoul>(n); // 4.1623
        case 35590:return makeCreaturePort<PortBlackKnightGhoul>(n); // 4.1623
        case 12056:return makeCreaturePort<PortBaronGeddon>(n); // 4.1628
        case 15340:return makeCreaturePort<PortMoam>(n); // 4.1628
        case 15370:return makeCreaturePort<PortBuru>(n); // 4.1628
        case 15514:return makeCreaturePort<PortBuruEgg>(n); // 4.1628
        case 18708:return makeCreaturePort<PortMurmur>(n); // 4.1628
        case 18728:return makeCreaturePort<PortKazzak>(n); // 4.1628
        case 6109:return makeCreaturePort<PortAzuregos>(n); // 4.1628
        case 17307:return makeCreaturePort<PortVazrudenHerald>(n); // 4.1633
        case 17536:return makeCreaturePort<PortNazan>(n); // 4.1633
        case 17537:return makeCreaturePort<PortVazruden>(n); // 4.1633
        case 17257:return makeCreaturePort<PortMagtheridon>(n); // 4.1633
        case 33742:return makeCreaturePort<PortKologarnPitKillBunny>(n); // 4.1643
        case 15369:return makeCreaturePort<PortAyamiss>(n); // 4.1643
        case 15555:return makeCreaturePort<PortHiveZaraLarva>(n); // 4.1643
        case 15546:return makeCreaturePort<PortHiveZaraSwarmer>(n); // 4.1643
        case 28194:return makeCreaturePort<PortTenrisMirkblood>(n); // 4.1643
        case 28232:return makeCreaturePort<PortSanguineSpirit>(n); // 4.1643
        case 26693:return makeCreaturePort<PortSkadi>(n); // 4.1643
        case 26893:return makeCreaturePort<PortGrauf>(n); // 4.1643
        case 32892:return makeCreaturePort<PortThorimPillar>(n); // 4.1643
        case 33378:return makeCreaturePort<PortThorimPillar>(n); // 4.1643
        case 39863:return makeCreaturePort<PortHalion>(n); // 4.1662
        case 40142:return makeCreaturePort<PortTwilightHalion>(n); // 4.1662
        case 40146:return makeCreaturePort<PortHalionController>(n); // 4.1662
        case 40081:return makeCreaturePort<PortOrbCarrier>(n); // 4.1662
        case 28859:return makeCreaturePort<PortMalygos>(n); // 4.1662
        case 30084:return makeCreaturePort<PortPowerSpark>(n); // 4.1662
        case 30245:return makeCreaturePort<PortNexusLord>(n); // 4.1662
        case 30249:return makeCreaturePort<PortScionOfEternity>(n); // 4.1662
        case 30248:return makeCreaturePort<PortHoverDisk>(n); // 4.1662
        case 32295:return makeCreaturePort<PortAlexstraszaEoe>(n); // 4.1662
        case 30161:return makeCreaturePort<PortEoeWyrmrestSkytalon>(n); // 4.1662
        case 27692:case 27755:case 27756:return makeCreaturePort<PortOculusDrake>(n); // 4.1716 (local_creature_ports_oculus.inc)
        case 36296:return makeCreaturePort<PortApothecaryHummel>(n); // 4.1643
        case 15872:case 15873:case 15874:case 15876:case 15877:case 15911:case 15912:case 15914:case 15918:
            return makeCreaturePort<PortFirework>(n); // P15 (local_creature_ports_events.inc)
        case 15467:return makeCreaturePort<PortOmen>(n); // P15
        case 15077:return makeCreaturePort<PortRiggleBassbait>(n); // P15
        case 14822:return makeCreaturePort<PortSayge>(n); // P15
        case 3057:return makeCreaturePort<PortCairneBloodhoof>(n); // P15 npc_cairne_bloodhoof (local_creature_ports_quests.inc)
        case 21469:return makeCreaturePort<PortDaranelle>(n); // P15 npc_daranelle (local_creature_ports_quests.inc)
        case 24657:return makeCreaturePort<PortRamRacingApprentice>(n); // P15 (local_creature_ports_quests.inc)
        case 38294:return makeCreaturePort<PortElderClearwater>(n); // P15
        case 15902:return makeCreaturePort<PortGiantSpotlight>(n); // P15
        case 36272:return makeCreaturePort<PortApothecaryHelper>(n); // 4.1643
        case 36565:return makeCreaturePort<PortApothecaryHelper>(n); // 4.1643
        case 13020:return makeCreaturePort<PortVaelastrasz>(n); // 4.1628
        case 14020:return makeCreaturePort<PortChromaggus>(n); // 4.1628
        case 33441:case 33437:case 33523:return makeCreaturePort<PortYoggIllusionScene>(n); // 4.1567
        case 34363:return makeCreaturePort<PortMimironFlamesInitial>(n); // 4.1567
        case 34121:return makeCreaturePort<PortMimironFlamesSpread>(n); // 4.1567
        case 34147:return makeCreaturePort<PortMimironFireBot>(n); // 4.1567
        case 32930:return makeCreaturePort<PortKologarn>(n); // 4.1544
        case 32933:case 32934:return makeCreaturePort<PortKologarnArm>(n); // 4.1544
        case 32867:return makeCreaturePort<PortSteelbreaker>(n); // 4.1544
        case 32927:return makeCreaturePort<PortMolgeim>(n); // 4.1544
        case 32857:return makeCreaturePort<PortBrundir>(n); // 4.1544
        case 33293:return makeCreaturePort<PortXt002>(n); // 4.1544
        case 33329:return makeCreaturePort<PortXt002Heart>(n); // 4.1544
        case 33343:return makeCreaturePort<PortXt002Scrapbot>(n); // 4.1544
        case 33344:return makeCreaturePort<PortXt002Pummeller>(n); // 4.1544
        case 33346:return makeCreaturePort<PortXt002Boombot>(n); // 4.1544
        case 34004:return makeCreaturePort<PortXt002LifeSpark>(n); // 4.1544
        case 33186:return makeCreaturePort<PortRazorscale>(n); // 4.1544
        case 33210:return makeCreaturePort<PortExpeditionCommander>(n); // 4.1544
        case 33287:return makeCreaturePort<PortExpeditionEngineer>(n); // 4.1544
        case 33282:return makeCreaturePort<PortHarpoonFireState>(n); // 4.1544
        case 33453:return makeCreaturePort<PortDarkRuneWatcher>(n); // 4.1544
        case 33388:return makeCreaturePort<PortDarkRuneGuardian>(n); // 4.1544
        case 33846:return makeCreaturePort<PortDarkRuneSentinel>(n); // 4.1544
        case 33113:return makeCreaturePort<PortFlameLeviathan>(n); // 4.1544
        default:return nullptr;
    }
}

/// The ported AreaTriggerScripts (OnlyOnceAreaTriggerScript::_OnTrigger).
void areaTriggerPort(uint32_t id,LocalRealmPlayer& p,const std::vector<LocalRealmPlayer*>& players) {
    switch(id) {
        // P15 at_shattered_halls_execution (instance_shattered_halls.cpp:186-199): DATA_ENTERED_ROOM in a heroic instance.
        case 4524:shatteredHallsEnteredRoom(p);break;
        // at_tyrannus_event_starter (pit_of_saron.cpp): from AFTER_TUNNEL_WARN, Garfrost and Ick done, Tyrannus not, no
        // general - Gorkun Ironskull 37581 (Martin Victus 37580 in an Alliance instance) at TSSpawnPos walking to TSMidPos, and the
        // progress TYRANNUS_INTRO.
        case 5633: {
            if(!p.instanceId||pitOfSaronProgress(p.instanceId)<5)break;
            if(bossState(p.instanceId,PitOfSaronInstance::kDataGarfrost)!=kLocalBossDone||bossState(p.instanceId,PitOfSaronInstance::kDataIck)!=kLocalBossDone||
               bossState(p.instanceId,PitOfSaronInstance::kDataTyrannus)==kLocalBossDone)break;
            if(instanceCreature(p.mapId,p.instanceId,37581)||instanceCreature(p.mapId,p.instanceId,37580))break;
            const uint32_t general=pitOfSaronTeam(p.instanceId)==0?37580u:37581u;
            if(auto* c=npcSummonAt(p.mapId,p.instanceId,0,general,1069.49f,88.99f,631.5f,2.0f,kLocalSummonManual,0,0,players))
                npcMovePoint(*c,0,1051.475f,126.56f,628.157f);
            pitOfSaronSetData(p.instanceId,PitOfSaronInstance::kDataProgress,6);
            break;}
        // AreaTrigger_at_celestial_planetarium_enterance (Northrend/Ulduar/Ulduar/ulduar.cpp): a living character with
        // the raid size's Celestial Planetarium quest incomplete (Is25ManRaid() ? 13816 : 13607) gets AreaExploredOrEventHappens.
        // at_icc_start_frostwing_gauntlet (icecrown_citadel.cpp): Sister Svalna not DONE - a dead Crok Scourgebane brings
        // the gauntlet back (FrostwingGauntletRespawner within 333 yd: the dead Ymirjar, Crok and the captains respawn), a living
        // one gets ACTION_START_GAUNTLET.
        case 5616:case 5617:case 5618: {
            if(!p.instanceId||p.mapId!=IcecrownCitadelInstance::kMap||bossState(p.instanceId,9)==kLocalBossDone)break;
            LocalRealmNpc* crok=nullptr;
            for(auto& m:npcs)if(m.entry==37129u&&m.mapId==p.mapId&&m.instanceId==p.instanceId&&!m.npcUnsummoned){crok=&m;break;}
            if(!crok)break;
            if(crok->dead) {
                static constexpr uint32_t kGauntlet[10]={37132,38125,37127,37134,37133,37129,37122,37123,37124,37125};
                for(auto& m:npcs)if(m.dead&&m.mapId==p.mapId&&m.instanceId==p.instanceId&&
                   std::find(std::begin(kGauntlet),std::end(kGauntlet),m.entry)!=std::end(kGauntlet)&&
                   distance2(m.x,m.y,m.z,crok->x,crok->y,crok->z)<=333.f*333.f)m.respawnTimer=0.f;
                break;
            }
            if(auto* ai=ensureCreatureAI(*crok,players))ai->doAction(2); // ACTION_START_GAUNTLET
            break;}
        // P16 at_icc_gauntlet_event (icecrown_citadel.cpp:4343-4356): DATA_SINDRAGOSA_GAUNTLET NOT_STARTED - Sindragosa's Ward
        // (37503) gets ACTION_START_GAUNTLET.
        case 5623: {
            if(!p.instanceId||p.mapId!=IcecrownCitadelInstance::kMap||bossState(p.instanceId,13)!=kLocalBossNotStarted)break;
            for(auto& m:npcs)if(m.entry==37503u&&m.mapId==p.mapId&&m.instanceId==p.instanceId&&!m.dead&&!m.npcUnsummoned) {
                if(auto* ai=ensureCreatureAI(m,players))ai->doAction(2);
                break;
            }
            break;}
        // at_icc_start_blood_quickening (icecrown_citadel.cpp): SetData(DATA_BLOOD_QUICKENING_STATE, IN_PROGRESS).
        case 5729:if(p.instanceId&&p.mapId==IcecrownCitadelInstance::kMap)icecrownBloodQuickeningSet(p.instanceId,1);break;
        case 5401: {
            if(p.dead||!p.instanceId)break;
            uint8_t difficulty=0;
            for(const auto& s:instances)if(s.id==p.instanceId){difficulty=s.difficulty;break;}
            const uint32_t quest=(difficulty&1u)?13816u:13607u;
            if(localQuestIncomplete(p,quest))pendingScriptCommits.push_back({p.guid,kLocalPendingQuestEvent|quest,0,1});
            break;}
        // at_commander_dawnforge (Outland/zone_netherstorm.cpp): in Sunfury Disguise, alive, Information Gathering
        // incomplete - the nearest Commander Dawnforge within 30 yd starts his talk (CanStartEvent).
        // at_sunwell_madrigosa (OnlyOnceAreaTriggerScript, boss_brutallus.cpp): Brutallus not done - Madrigosa's
        // ACTION_START_EVENT (her port runs it once).
        case 4853: {
            if(bossState(p.instanceId,1)==kLocalBossDone)break;
            if(auto* m=instanceCreature(p.mapId,p.instanceId,24895))if(auto* ai=ensureCreatureAI(*m,players);ai&&ai->entry==24895)ai->doAction(1);
            break;}
        // at_twin_emperors (OnlyOnceAreaTriggerScript, boss_twinemperors.cpp): the Twin Emperors not done - the
        // Master's Eye's line at the character (gone 11 s later), both twins' ACTION_START_INTRO.
        case 4047: {
            if(bossState(p.instanceId,7)==kLocalBossDone)break;
            if(auto* eye=instanceCreature(p.mapId,p.instanceId,15963)) {
                if(content->creatureText(15963,0))smartSpeak(eye->guid,0,p.guid,players);
                eye->npcDespawnRespawnSeconds=0;creatureTimedEvent(eye->guid,11000,[](Impl& gg,LocalRealmNpc& m,const std::vector<LocalRealmPlayer*>& pl){if(!m.npcDespawned)gg.npcForceDespawn(m,pl);});
            }
            for(const uint32_t twin:{15276u,15275u})if(auto* m=instanceCreature(p.mapId,p.instanceId,twin))if(auto* ai=ensureCreatureAI(*m,players);ai&&ai->entry==twin)ai->doAction(0);
            break;}
        // at_cthun_stomach_exit (boss_cthun.cpp, at every entering): with C'Thun there, the character leaves the
        // stomach - 4 s later (the reference's 3 s, then its 1 s jump) it is near-teleported 10 yd above C'Thun and its
        // Digestive Acid ends. Deviations: the exit triggers' Exit Stomach and Rocky Ground Impact and the 80 yd jump are
        // not cast; the exit trigger's presence near the character at 3 s is not checked.
        case 4033: {
            auto* cthun=instanceCreature(p.mapId,p.instanceId,15727);if(!cthun)break;
            const uint64_t who=p.guid;
            creatureTimedEvent(cthun->guid,4000,[who](Impl& gg,LocalRealmNpc& c,const std::vector<LocalRealmPlayer*>& pl){
                for(auto* q:pl)if(q&&q->guid==who&&!q->dead){gg.zaAqTeleportPlayer(*q,c.x,c.y,c.z+10.f,float(gg.smartRoll(0,5)));gg.cthunStomach.erase(who);}
            });
            break;}
        // at_cthun_center (boss_cthun.cpp, at every entering): a living C'Thun casts Spit Out at the character.
        case 4036: {
            auto* cthun=instanceCreature(p.mapId,p.instanceId,15727);
            if(cthun&&!cthun->dead)if(auto* ai=ensureCreatureAI(*cthun,players);ai&&ai->entry==15727)ai->castSpell(p.guid,25383,true);
            break;}
        // at_lady_deathwhisper_entrance (boss_lady_deathwhisper.cpp): Lady Deathwhisper not done - her
        // ACTION_START_INTRO (her port runs it once, out of combat).
        case 5709: {
            if(bossState(p.instanceId,1)==kLocalBossDone)break;
            for(auto& m:npcs)if(m.entry==36855&&!m.dead&&!m.npcDespawned&&!m.npcUnsummoned&&m.mapId==p.mapId&&m.instanceId==p.instanceId)
                if(auto* ai=ensureCreatureAI(m,players);ai&&ai->entry==36855){ai->doAction(0);break;}
            break;}
        // at_sunwell_eredar_twins (OnlyOnceAreaTriggerScript, boss_eredar_twins.cpp): Sacrolash's and Alythess's
        // intro lines (group 0 each).
        case 4937: {
            for(const uint32_t twin:{25165u,25166u})if(auto* m=instanceCreature(p.mapId,p.instanceId,twin))
                if(content->creatureText(twin,0))smartSpeak(m->guid,0,0,players);
            break;}
        case 4497: {
            if(!localPlayerHasAura(p,34603u)||p.dead)break;
            if(!std::any_of(p.quests.begin(),p.quests.end(),[](const auto& q){return q.id==10198u&&q.status==LocalQuestStatus::Active;}))break;
            LocalRealmNpc* best=nullptr;float bestD=30.f*30.f;
            for(auto& m:npcs)if(m.entry==19831&&!m.dead&&!m.npcDespawned&&!m.npcUnsummoned&&m.mapId==p.mapId&&m.instanceId==p.instanceId) {
                const float d=distance2(m.x,m.y,m.z,p.x,p.y,p.z);if(d<=bestD){bestD=d;best=&m;}
            }
            if(best)if(auto* ai=ensureCreatureAI(*best,players);ai&&ai->entry==19831)static_cast<PortCommanderDawnforge*>(ai)->canStartEvent(p);
            break;}
        // at_underbog_ghazan (Outland/CoilfangReservoir/underbog/boss_ghazan.cpp):
        // instance->GetCreature(DATA_GHAZAN)->AI()->DoAction(ACTION_MOVE_TO_PLATFORM).
        // at_stormwright_shelf (World/areatrigger_scripts.cpp): alive with Strength of the Tempest (12741)
        // incomplete - the character casts Create True Power of the Tempest (53067: CREATE_ITEM 39614, instant).
        // Deviation: the item is stored directly instead of through the cast (the spell's only effect).
        case 5108:
            if(!p.dead&&localQuestIncomplete(p,12741u)&&addItem(p,*content,39614u,1))questStatus(p,*content);
            break;
        // at_hor_battered_hilt_start (5632) / at_hor_battered_hilt_throw (5660) (halls_of_reflection.cpp, at every
        // entering): with Quel'Delar's Compulsion (70013, the carried Tempered Quel'Delar 49766's obtain aura - the item
        // itself here) the instance's DATA_BATTERED_HILT 2; the throw, with the event started and nothing thrown yet
        // (GetData == BHSF_STARTED), spends the Tempered Quel'Delar (Quel'Delar's Will 70698's own effect not carried) and
        // sets 3 (local_instance_ports.inc horHilt).
        case 5632:
            if(p.instanceId&&totalItem(p,49766u))horHilt(p.instanceId,2);
            break;
        case 5660:
            if(!p.instanceId||!totalItem(p,49766u)||horBatteredHilt(p.instanceId)!=1u)break;
            removeItem(p,49766u,1);questStatus(p,*content);
            horHilt(p.instanceId,3);
            break;
        // at_nats_landing (World/areatrigger_scripts.cpp, at every entering): alive with Pagle's Fish Paste (42644, the
        // item 33166's marker) and Nat's Bargain (11209) incomplete - no Lurking Shark (23928) within 20 yd summons one at its
        // fixed spot (TEMPSUMMON_TIMED_DESPAWN_OUT_OF_COMBAT 100 s), which attacks the character (AttackStart).
        case 4752: {
            if(p.dead||!p.health||!localPlayerHasAura(p,42644u)||!localQuestIncomplete(p,11209u))break;
            if(std::any_of(npcs.begin(),npcs.end(),[&](const LocalRealmNpc& m){return m.entry==23928u&&!m.dead&&!m.npcDespawned&&!m.npcUnsummoned&&
                m.mapId==p.mapId&&m.instanceId==p.instanceId&&distance2(m.x,m.y,m.z,p.x,p.y,p.z)<=20.f*20.f;}))break;
            if(auto* shark=npcSummonAt(p.mapId,p.instanceId,p.guid,23928u,-4246.243f,-3922.356f,-7.488f,5.0f,kLocalSummonTimedOutOfCombat,100000u,0u,players))
                if(npcCanAttack(p,*shark)){addThreat(*shark,p.guid,1);shark->targetGuid=p.guid;}
            break;}
        // at_malfurion_stormrage (EasternKingdoms/SunkenTemple/instance_sunken_temple.cpp, trigger 4016, a plain
        // AreaTriggerScript: at every entering): in an instance, with The Charge of the Dragonflights (8555) rewarded and Eranikus,
        // Tyrant of the Dream (8733) not, and no living Malfurion Stormrage (15362) within 15 yd (FindNearestCreature), the
        // character summons him at its own spot facing -1.52 (TEMPSUMMON_TIMED_OR_DEAD_DESPAWN 100 s). He starts 8733; his
        // SmartAI's Just Summoned rows talk and take, then give back, the quest giver flag.
        case 4016: {
            const auto rewarded=[&](uint32_t id){return std::any_of(p.quests.begin(),p.quests.end(),[&](const auto& q){
                return q.id==id&&q.status==LocalQuestStatus::Rewarded;});};
            if(!p.instanceId||p.dead||!p.health||!rewarded(8555u)||rewarded(8733u))break;
            if(std::any_of(npcs.begin(),npcs.end(),[&](const LocalRealmNpc& m){return m.entry==15362u&&!m.dead&&!m.npcDespawned&&!m.npcUnsummoned&&
                m.mapId==p.mapId&&m.instanceId==p.instanceId&&distance2(m.x,m.y,m.z,p.x,p.y,p.z)<=15.f*15.f;}))break;
            if(auto* malfurion=npcSummonAt(p.mapId,p.instanceId,p.guid,15362u,p.x,p.y,p.z,-1.52f,kLocalSummonTimedOrDead,100000u,0u,players))
                smartFireEvents(*malfurion,kLocalSmartEventJustSummoned,p.guid,players);
            break;}
        // at_scent_larkorwi (World/areatrigger_scripts.cpp, the Un'Goro triggers 1726-1740, at every entering): alive with
        // The Scent of Lar'korwi (4291) incomplete - no living Lar'korwi Mate (9683) within 15 yd (FindNearestCreature) summons one
        // 5 yd along +x from the character, facing 3.3 (TEMPSUMMON_TIMED_DESPAWN_OUT_OF_COMBAT 100 s); the script starts no attack.
        case 1726:case 1727:case 1728:case 1729:case 1730:case 1731:case 1732:case 1733:case 1734:case 1735:case 1736:case 1737:
        case 1738:case 1739:case 1740: {
            if(p.dead||!p.health||!localQuestIncomplete(p,4291u))break;
            if(std::any_of(npcs.begin(),npcs.end(),[&](const LocalRealmNpc& m){return m.entry==9683u&&!m.dead&&!m.npcDespawned&&!m.npcUnsummoned&&
                m.mapId==p.mapId&&m.instanceId==p.instanceId&&distance2(m.x,m.y,m.z,p.x,p.y,p.z)<=15.f*15.f;}))break;
            npcSummonAt(p.mapId,p.instanceId,p.guid,9683u,p.x+5.f,p.y,p.z,3.3f,kLocalSummonTimedOutOfCombat,100000u,0u,players);
            break;}
        // at_twilight_grove (EasternKingdoms/zone_duskwood.cpp, trigger 4017, at every entering): a character whose quest
        // still wants the Fragment of the Nightmare's Corruption (21149, HasQuestForItem) and holds none summons the Twilight
        // Corrupter (15625) at its fixed point (TEMPSUMMON_TIMED_DESPAWN_OUT_OF_COMBAT 240 s).
        case 4017:
            if(content&&localPlayerNeedsQuestItem(p,*content,21149u)&&!totalItem(p,21149u))
                npcSummonAt(p.mapId,p.instanceId,p.guid,15625u,-10328.16f,-489.57f,49.95f,0.f,kLocalSummonTimedOutOfCombat,240000u,0u,players);
            break;
        // at_frozen_throne_teleport, at_icc_saurfang_portal, at_icc_shutdown_traps (local_instance_teleporters.inc).
        case 5718:case 5698:case 5649:iccTeleportAreaTrigger(p,id);break;
        case 4302:
            for(auto& m:npcs)if(m.entry==18105&&m.mapId==p.mapId&&m.instanceId==p.instanceId&&!m.npcDespawned&&!m.npcUnsummoned)
                if(auto* ai=bindAI(m,players)){ai->doAction(PortGhazan::kActionMoveToPlatform);break;}
            break;
        // at_trigger_the_beast_movement (2066) and at_the_beast_room (2067)
        // (boss_the_beast.cpp): instance->GetGuidData(DATA_THE_BEAST)->AI()->
        // SetData(DATA_BEAST_REACHED / DATA_BEAST_ROOM).
        case 2066:case 2067:
            for(auto& m:npcs)if(m.entry==10430&&m.mapId==p.mapId&&m.instanceId==p.instanceId&&!m.npcDespawned&&!m.npcUnsummoned)
                // (the AI of a creature the entry's own tick has not reached yet
                // is made now: the Beast is there when the character enters)
                if(auto* ai=ensureCreatureAI(m,players)){ai->setData(id==2066?PortTheBeast::kDataBeastReached:PortTheBeast::kDataBeastRoom,0);break;}
            break;
        // at_ring_of_law (blackrock_depths.cpp): TYPE_RING_OF_LAW IN_PROGRESS unless it runs or is
        // done, or failed less than two minutes ago (time to resurrect).
        // at_blackrock_stadium (instance_blackrock_spire.cpp): Rend Blackhand within 100 yd
        // hears SetData(AREATRIGGER, AREATRIGGER_BLACKROCK_STADIUM) (his own guard keeps it once).
        // at_dragonspire_hall (instance_blackrock_spire.cpp): a living character - SetData(AREATRIGGER,
        // AREATRIGGER_DRAGONSPIRE_HALL), the hall's runes stored 1 s later.
        case 2046:if(!p.dead&&p.instanceId)blackrockSpireAreaTrigger(p.instanceId);break;
        // at_scarshield_infiltrator (instance_blackrock_spire.cpp, at every entering): level 57+ with the Unadorned Seal
        // of Ascension 12219 - the nearest living Scarshield Infiltrator 10299 within 100 yd gets SetData(0, 1), its SmartAI
        // transform into Vaelan 10296. NOT KEPT: near_scarshield_infiltrator's whisper (trigger 1986).
        case 1946: {
            if(p.dead||p.level<57||!localPlayerItemCount(p,12219u,false))break;
            LocalRealmNpc* best=nullptr;float bestD=100.f*100.f;
            for(auto& m:npcs)if(m.entry==10299&&!m.dead&&!m.npcDespawned&&!m.npcUnsummoned&&m.mapId==p.mapId&&m.instanceId==p.instanceId) {
                const float d=distance2(m.x,m.y,m.z,p.x,p.y,p.z);if(d<=bestD){bestD=d;best=&m;}
            }
            if(best&&!best->scriptActorId)smartSetData(*best,0,1,p.guid,players);
            break;}
        // at_hor_shadow_throne (halls_of_reflection.cpp): PERSISTENT_DATA_FROSTSWORN_GENERAL without
        // PERSISTENT_DATA_LK_INTRO - SetData(DATA_LK_INTRO, DONE), the second leader's intro.
        case 5605:if(p.instanceId&&p.mapId==668u)horShadowThrone(p.instanceId);break;
        case 2026:
            for(auto& m:npcs)if(m.entry==10429&&!m.dead&&m.mapId==p.mapId&&m.instanceId==p.instanceId&&!m.npcDespawned&&!m.npcUnsummoned&&
                distance2(m.x,m.y,m.z,p.x,p.y,p.z)<=100.f*100.f)
                if(auto* ai=ensureCreatureAI(m,players)){ai->setData(PortRendBlackhand::kDataAreaTrigger,PortRendBlackhand::kAreaTriggerStadium);break;}
            break;
        case 1526:{
            const auto& ring=brdRing(p.instanceId);
            if(ring.state==kLocalBossInProgress||ring.state==kLocalBossDone)break;
            if(ring.failMs&&authorityClockMs-ring.failMs<2u*60u*1000u)break;
            brdRingSetData(p.instanceId,kLocalBossInProgress);
            break;}
        // the Crown Chemical Co. triggers' SmartAI (smart_scripts source_type 2, ported with
        // npc_love_in_air_supply_sentry): 5703 / 5705 with the uniform (conditions 22 CONDITION_AURA 71450) - Invoker
        // Cast Crown Chemical Co. Contraband (71459); 5704 / 5706 with the crate (CONDITION_AURA 71459) - Invoker Cast
        // Crown Chemical Co. Supplies (71522 / 71539: QUEST_COMPLETE 24656 / 24541; spell_linked_spell 71522 / 71539 ->
        // -71450 takes the uniform, and -71450 -> -71459 the crate with it).
        case 5703:case 5705:
            if(!p.dead&&localPlayerHasAura(p,kLocalServiceUniform))outdoorCastAura(p,kLocalChemicalContraband);
            break;
        case 5704:case 5706:{
            if(p.dead||!localPlayerHasAura(p,kLocalChemicalContraband))break;
            const uint32_t quest=id==5704?24656u:24541u;
            if(std::any_of(p.quests.begin(),p.quests.end(),[&](const auto& q){return q.id==quest&&q.status==LocalQuestStatus::Active;}))
                pendingScriptCommits.push_back({p.guid,kLocalPendingQuestEvent|(quest&~(kLocalPendingQuestEvent|kLocalPendingQuestFail)),0,1});
            outdoorRemoveAura(p,kLocalServiceUniform);outdoorRemoveAura(p,kLocalChemicalContraband);
            break;}
        // at_bring_your_orphan_to (Events/childrens_week.cpp): alive, Orphan Out of the trigger's orphan (the
        // character's own summon of it here) and its quest incomplete - AreaExploredOrEventHappens.
        case 3546:case 3547:case 3548:case 3549:case 3551:case 3552:case 4356:{
            if(p.dead)break;
            const bool alliance=localPlayerAlliance(p);
            uint32_t quest=0,orphan=0;
            switch(id) {
                case 3551:quest=910;orphan=kLocalOrphanOrcish;break;   // Down at the Docks
                case 3549:quest=911;orphan=kLocalOrphanOrcish;break;   // Gateway to the Frontier
                case 3547:quest=1800;orphan=kLocalOrphanOrcish;break;  // Lordaeron Throne Room
                case 3546:quest=1479;orphan=kLocalOrphanHuman;break;   // The Bough of the Eternals
                case 3552:quest=1687;orphan=kLocalOrphanHuman;break;   // Spooky Lighthouse
                case 3548:quest=1558;orphan=kLocalOrphanHuman;break;   // The Stonewrought Dam
                case 4356:quest=alliance?10952u:10951u;orphan=alliance?kLocalOrphanDraenei:kLocalOrphanBloodElf;break; // A Trip to the Dark Portal
            }
            if(quest&&localOrphanOut(npcs,p,orphan)&&localQuestIncomplete(p,quest))
                pendingScriptCommits.push_back({p.guid,kLocalPendingQuestEvent|quest,0,1});
            break;}
        default:break;
    }
}
