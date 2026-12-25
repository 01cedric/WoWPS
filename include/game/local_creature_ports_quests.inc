// open-world quest scripts of the package 15 single cases (included after local_creature_ports_world2.inc;
// makeCreatureAI dispatches them). Each answers a quest item's hit (patch_quest_catalog.py SCRIPTED_ITEM_RECORDS).

// port 22252 npc_dragonmaw_peon Outland/zone_shadowmoon_valley.cpp
// A Slow Death (11020): Yarzill's Mutton (Serving Poisoned Mutton 40468: the Delicious Mutton 185893 at the
// caster's summon spot, the DUMMY at the nearby Dragonmaw Peon) - the first hit taps the peon: its line, the walk to
// the caster's close point, the eat there, 5 s later (20 %) its poisoned line, the KilledMonsterCredit(23209) of the
// player with the quest incomplete and Vomit (43327) at itself, 5 s on its death (Unit::DealDamage of its health). In
// combat Kick (5-10 s) and Sunder Armor (5-10 s). Not kept: Vomit (43327, its periodic trigger refused by the generator), the eat and cheer emotes, the mutton's removal
// (GameObject::RemoveFromWorld; it goes at its own 60 s), the facing at the mutton.
struct PortDragonmawPeon : LocalCreatureAI {
    enum : uint32_t { kPoison=40468, kKick=15610, kSunder=15572, kVomit=43327, kQuest=11020, kCredit=23209,
                      kWalkToMutton=4, kPoisoned=5, kKill=6, kSayTapped=0, kSayPoisoned=1 };
    struct Event { uint32_t id, ms; };
    std::vector<Event> events;
    uint64_t playerGuid=0;bool tapped=false;float tx=0,ty=0,tz=0;uint32_t kickMs=0,sunderMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.clear();playerGuid=0;tapped=false;kickMs=sunderMs=0;}
    void justEngagedWith(uint64_t) override {kickMs=urand(5000,10000);sunderMs=urand(5000,10000);}
    void spellHit(uint64_t caster,uint32_t spell) override {
        if(!caster)return;
        playerGuid=caster;
        auto* p=playerUnit(caster);
        if(p&&spell==kPoison&&!tapped) {
            tapped=true;
            // WorldObject::GetClosePoint: a point at the caster's side (the contact distance plus the peon's size).
            const float a=std::atan2(self->y-p->y,self->x-p->x);
            tx=p->x+std::cos(a)*1.5f;ty=p->y+std::sin(a)*1.5f;tz=p->z;
            talk(kSayTapped);
            events.push_back({kWalkToMutton,0});
        }
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type==kLocalMotionPoint&&id==1)events.push_back({kPoisoned,5000});
    }
    void creditPlayer() {
        if(auto* p=playerUnit(playerGuid);p&&localQuestIncomplete(*p,kQuest))g.npcKillCredit(*p,kCredit);
    }
    uint32_t due(uint32_t diff) {
        for(auto& e:events)e.ms=e.ms>diff?e.ms-diff:0;
        for(auto it=events.begin();it!=events.end();++it)if(!it->ms){const uint32_t id=it->id;events.erase(it);return id;} // EventMap::ExecuteEvent
        return 0;
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim()) {
            switch(due(diff)) {
                case kWalkToMutton:self->npcWalking=true;movePoint(1,tx,ty,tz);break;
                case kPoisoned:
                    if(urand(1,100)<=20)talk(kSayPoisoned);
                    creditPlayer();
                    events.push_back({kKill,5000});
                    break;
                case kKill:g.npcKillSelf(me(),players());break;
                default:break;
            }
            return;
        }
        due(diff);
        if(kickMs){if(kickMs<=diff){doCastVictim(kKick);kickMs=urand(5000,10000);}else kickMs-=diff;}
        if(sunderMs){if(sunderMs<=diff){doCastVictim(kSunder);sunderMs=urand(5000,10000);}else sunderMs-=diff;}
        doMeleeAttackIfReady();
    }
};

// port 27570 npc_venture_co_straggler Northrend/zone_grizzly_hills.cpp
// Smoke 'Em Out (12323 / 12324): the Smoke Bomb's (49075) DUMMY at the Venture Co. Straggler - it turns
// unattackable, immune to characters and passive, leaves combat, and 3.5 s later gives the thrower Venture Straggler
// Credit (49093: KILL_CREDIT 27568) and runs off in three 2.5 s legs (its line at the second), then disappears.
// Deviations: the bomb hits the nearest straggler within 40 yd of the thrower (the reference: every straggler within the
// dummy's radius at the aimed spot); the credit is given directly (KilledMonsterCredit) for 49093's cast;
// DisappearAndDie is the despawn (its respawn time follows). Chop (43410) every 10-12 s in combat - the reference
// schedules EVENT_CHOP nowhere, so it never runs: kept the same (not cast).
struct PortVentureCoStraggler : LocalCreatureAI {
    enum : uint32_t { kSmokeBomb=49075, kCredit=27568, kSay=0 };
    uint64_t playerGuid=0;uint32_t step=0,stepMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        playerGuid=0;step=0;stepMs=0;
        setUnitFlag(kLocalUnitFlagNonAttackable,false);setUnitFlag(kLocalUnitFlagImmuneToPc,false);setReactState(2);
    }
    void spellHit(uint64_t caster,uint32_t spell) override {
        if(spell!=kSmokeBomb||!playerUnit(caster)||step)return;
        setUnitFlag(kLocalUnitFlagNonAttackable,true);setUnitFlag(kLocalUnitFlagImmuneToPc,true);setReactState(0);
        self->targetGuid=0;self->threat={}; // CombatStop(false)
        playerGuid=caster;step=1;stepMs=3500;
    }
    void updateAI(uint32_t diff) override {
        if(step) {
            if(stepMs>diff){stepMs-=diff;return;}
            switch(step) {
                case 1:if(auto* p=playerUnit(playerGuid))g.npcKillCredit(*p,kCredit);
                       movePoint(0,self->x-7.f,self->y+7.f,self->z);step=2;stepMs=2500;break;
                case 2:talk(kSay);movePoint(0,self->x-7.f,self->y-5.f,self->z);step=3;stepMs=2500;break;
                case 3:movePoint(0,self->x-5.f,self->y-5.f,self->z);step=4;stepMs=2500;break;
                default:step=0;despawnOrUnsummon(me());break;
            }
            return;
        }
        if(!updateVictim())return;
        doMeleeAttackIfReady();
    }
};

// port 27209 npc_torturer_lecraft Northrend/zone_dragonblight.cpp
// Torture the Torturer (12252): each High Executor's Branding Iron (48603) hit by the character who branded him
// first gives his next line (1, 2, ... 12, then 6-12 again); the fifth gives KilledMonsterCredit(27394). In combat
// Hemorrhage (5-8 s, then 12-168 s) and Kidney Shot (12-15 s, then 20-26 s); his aggro line at a character.
struct PortTorturerLeCraft : LocalCreatureAI {
    enum : uint32_t { kHemorrhage=30478, kKidneyShot=30621, kBrandingIron=48603, kCredit=27394, kSayAggro=0 };
    uint8_t textCounter=1;uint64_t playerGuid=0;uint32_t hemorrhageMs=0,kidneyMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {textCounter=1;playerGuid=0;hemorrhageMs=kidneyMs=0;}
    void justEngagedWith(uint64_t who) override {
        hemorrhageMs=urand(5000,8000);kidneyMs=urand(12000,15000);
        if(playerUnit(who))talk(kSayAggro,who);
    }
    void spellHit(uint64_t caster,uint32_t spell) override {
        if(spell!=kBrandingIron)return;
        auto* p=playerUnit(caster);if(!p)return;
        if(textCounter==1)playerGuid=caster;
        if(playerGuid!=caster)return;
        talk(textCounter,caster);
        if(textCounter==5)g.npcKillCredit(*p,kCredit);
        if(++textCounter==13)textCounter=6;
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(hemorrhageMs){if(hemorrhageMs<=diff){doCastVictim(kHemorrhage);hemorrhageMs=urand(12000,168000);}else hemorrhageMs-=diff;}
        if(kidneyMs){if(kidneyMs<=diff){doCastVictim(kKidneyShot);kidneyMs=urand(20000,26000);}else kidneyMs-=diff;}
        doMeleeAttackIfReady();
    }
};

// port 4700 npc_aged_dying_ancient_kodo Kalimdor/zone_desolace.cpp
// Kodo Roundup (5561): the Kodo Kombobulator's hit (18153) turns an Aged, Dying or Ancient Kodo into a Tamed Kodo
// (11627) that leaves combat and follows the character. Within 10 yd of Smeed Scrabblescrew (11596) it stops there
// (its new home), Smeed says his line, it gets its gossip flag and goes 60 s later. Its gossip, while it is a tamed kodo
// (SPELL_KODO_KOMBO_DESPAWN_BUFF), gives TalkedToCreature(11627) to the tamer or the tamer's party members who tamed (the
// player buff 18172), then the menu (4449). Deviations: the auras 18172 / 18377 / 18362 are kept as the tamer's guid
// and the port's own state (the player buff's 5 min end is not kept; one tamer per kodo); the respawn's random entry
// (JustRespawned) is not kept - the spawn's own entry.
struct PortAgedDyingAncientKodo : LocalCreatureAI {
    enum : uint32_t { kKombobulator=18153, kTamedKodo=11627, kSmeed=11596, kMenuText=4449, kMenu=3650, kSaySmeedHome=0 };
    uint64_t tamerGuid=0;bool tamed=false,home=false;uint32_t despawnMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {}
    void spellHit(uint64_t caster,uint32_t spell) override {
        if(spell!=kKombobulator||tamed||!playerUnit(caster))return;
        updateEntry(kTamedKodo);
        self->targetGuid=0;self->threat={}; // EnterEvadeMode
        moveFollow(caster,2.f,3.14159265f/2);
        tamerGuid=caster;tamed=true;
    }
    bool gossipHello(uint64_t player) override {
        auto* p=playerUnit(player);if(!p)return false;
        if(tamed&&home) {
            const auto group=g.partyOf(p->guid);
            for(auto* m:players())if(m&&m->guid==tamerGuid&&(m->guid==p->guid||(group&&g.partyOf(m->guid)==group)))g.npcKillCredit(*m,kTamedKodo);
            if(p->guid==tamerGuid)tamerGuid=0; // RemoveAurasDueToSpell(SPELL_KODO_KOMBO_PLAYER_BUFF)
        }
        sendGossipPage(*p,kMenu,{},kMenuText,false);
        return true;
    }
    void updateAI(uint32_t diff) override {
        if(tamed&&!home) {
            // MoveInLineOfSight of Smeed within 10 yd: the stop, SPELL_KODO_KOMBO_GOSSIP's gossip flag and 60 s despawn.
            if(auto* smeed=findNearestCreature(kSmeed,10.f)) {
                home=true;
                if(self->followGuid)g.smartStopFollow(me(),false,players());
                stopMoving();setHomeHere();
                talkOf(*smeed,kSaySmeedHome);
                setNpcFlags(g.npcEffectiveFlags(me())|1u);
                despawnMs=60000;
            }
        }
        if(despawnMs){if(despawnMs<=diff){despawnMs=0;despawnOrUnsummon(me());return;}despawnMs-=diff;}
        if(!updateVictim())return;
        doMeleeAttackIfReady();
    }
};

// port 26588 npc_emily Northrend/zone_grizzly_hills.cpp
// Mr. Floppy's Perilous Adventure (12027): at the quest's accept her line, Mr. Floppy (26589) follows her and she
// walks her escort path (script_waypoint) - at 10 a Hungry Worg (26586, 120 s or dead) at her side goes for Mr. Floppy
// (her line), at 11 he follows her again, at 17 he steps to her and a Ravenous Worg (26590, passive, unattackable and
// pacified) comes, at 18 it walks to Mr. Floppy, at 21 it kills him and turns on the character (her line), at 22 she
// revives a dead Mr. Floppy (her line), at 24 the quest's GroupEventHappens (her line at the character, then run), at
// 25 her last line, at 27 both disappear. Her summons attack Mr. Floppy (else her victim); her aggro line.
// Deviations: Mr. Floppy is not put on the worg's seat (Mr. Floppy Becomes Lunch 47184 and EnterVehicle at 18 / 19; the
// worg's emote at 20 is dropped) - the worg kills him where he stands at 21; DisappearAndDie is the despawn; Mr.
// Floppy's own script (his evade back to her, his engage lines of her) is not ported; his revival at 22 is his respawn
// (Creature::Respawn at his spawn point, without the follow), not setDeathState(ALIVE) where he lies.
struct PortEmily : LocalEscortAI {
    enum : uint32_t { kQuest=12027, kMrFloppy=26589, kHungryWorg=26586, kRavenousWorg=26590,
                      kSayWorgAggro1=0, kSayWorgRaggro3=2, kSayRandomAggro=4, kSayVictory2=6, kSayVictory3=7, kSayVictory4=8,
                      kSayQuestAccept=11, kSayQuestComplete=12 };
    uint64_t floppyGuid=0,worgGuid=0;
    using LocalEscortAI::LocalEscortAI;
    void reset() override {floppyGuid=0;worgGuid=0;}
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest!=kQuest)return;
        talk(kSayQuestAccept);
        if(auto* floppy=findNearestCreature(kMrFloppy,180.f))moveFollowBy(*floppy,guid,2.f,3.14159265f/2);
        start(true,player,0);
    }
    void justSummoned(LocalRealmNpc& summoned) override {
        if(auto* floppy=findNearestCreature(kMrFloppy,50.f))attackStart(summoned,floppy->guid);
        else if(self->targetGuid)attackStart(summoned,self->targetGuid);
    }
    void justEngagedWith(uint64_t) override {talk(kSayRandomAggro);}
    void waypointReached(uint32_t waypointId) override {
        auto* p=playerForEscort();if(!p)return;
        auto* floppy=creatureUnit(floppyGuid);
        auto* worg=creatureUnit(worgGuid);
        switch(waypointId) {
            case 9:if(auto* f=findNearestCreature(kMrFloppy,100.f))floppyGuid=f->guid;break;
            case 10:
                if(floppy) {
                    talk(kSayWorgAggro1);
                    if(auto* w=summon(kHungryWorg,self->x+5.f,self->y+2.f,self->z+1.f,3.229f,kLocalSummonTimedOrDead,120000)) {
                        w->npcReactState=2;
                        if(auto* f=creatureUnit(floppyGuid))attackStart(*w,f->guid);
                    }
                }
                break;
            case 11:if(floppy)moveFollowBy(*floppy,guid,2.f,3.14159265f/2);break;
            case 17:
                if(floppy)g.npcMovePoint(*floppy,0,self->x,self->y,self->z);
                talk(kSayWorgRaggro3);
                if(auto* w=summon(kRavenousWorg,self->x+10.f,self->y+8.f,self->z+2.f,3.229f,kLocalSummonTimedOrDead,120000)) {
                    w->npcReactState=0;
                    g.npcSetUnitFlags(*w,kLocalUnitFlagNonAttackable|kLocalUnitFlagPacified,true);
                    worgGuid=w->guid;
                }
                break;
            case 18:if(floppy&&worg)g.npcMovePoint(*worg,0,floppy->x,floppy->y,floppy->z);break;
            case 21:
                if(floppy&&worg) {
                    if(!floppy->dead)g.npcKillSelf(*floppy,players()); // Unit::Kill(RWORG, Mrfloppy)
                    if(auto* w=creatureUnit(worgGuid)) {
                        g.npcSetUnitFlags(*w,kLocalUnitFlagNonAttackable|kLocalUnitFlagPacified,false);
                        w->npcReactState=2;
                        attackStart(*w,p->guid);
                    }
                    talk(kSayVictory2);
                }
                break;
            case 22:
                if(floppy&&floppy->dead) {
                    movePoint(0,floppy->x,floppy->y,floppy->z);
                    floppy->respawnTimer=0.f; // setDeathState(ALIVE): here his respawn (see the deviation)
                    talk(kSayVictory3);
                }
                break;
            case 24:groupEventHappens(p->guid,kQuest);talk(kSayQuestComplete,p->guid);setWalk(false);break;
            case 25:talk(kSayVictory4);break;
            case 27:
                if(auto* f=creatureUnit(floppyGuid))despawnOrUnsummon(*f);
                despawnOrUnsummon(me());
                break;
            default:break;
        }
    }
};

// port 26590 npc_ravenous_worg Northrend/zone_grizzly_hills.cpp
// the Ravenous Worg of Mr. Floppy's Perilous Adventure: it attacks only once it was pacified and the pacify was
// lifted again (Emily's waypoint 21); until then it stays out of the fight. CombatAI's template spells are not cast
// (the creature has none of its own that the realm carries).
struct PortRavenousWorg : LocalCreatureAI {
    bool pacified=false,attack=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {}
    void updateAI(uint32_t) override {
        const bool flag=(g.npcUnitFlags(me())&kLocalUnitFlagPacified)!=0;
        if(flag)pacified=true;
        if(pacified&&!flag)attack=true;
        if(!attack){holdChase(true);return;} // AttackStart refused while not released
        holdChase(false);
        if(!updateVictim())return;
        doMeleeAttackIfReady();
    }
};

// port 6626 npc_plucky Kalimdor/zone_thousand_needles.cpp
// Get the Scoop (1950): "Plucky" Johnson sits as a chicken (Plucky Chicken 9220 at its reset). A character with
// the quest incomplete beckoning it (TEXT_EMOTE_BECKON 7), or anyone's chicken emote (TEXT_EMOTE_CHICKEN 22) while it is
// not already human, turns it human (Plucky Human 9192), friendly (35) and gives it the gossip flag; its gossip then
// offers the phrase (menu 6626 option 0) to a character with the quest incomplete, whose choice is CompleteQuest(1950).
// 120 s after its reset it evades (back to the chicken) unless fighting, then it only loses the gossip flag.
// Deviations: the chicken emote's wave (EMOTE_ONESHOT_WAVE) is not played; the reset timer counts from the reset as in
// the reference (it is not restarted by the transformation).
struct PortPlucky : LocalCreatureAI {
    enum : uint32_t { kQuestScoop=1950, kSpellHuman=9192, kSpellChicken=9220, kMenu=6626, kOption=0, kMenuText=738,
                      kTextEmoteBeckon=7, kTextEmoteChicken=22, kFactionFriendly=35, kNpcFlagGossip=1 };
    uint32_t resetMs=120000;bool gossip=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        resetMs=120000;
        setFaction(0); // SetFaction(NormFaction)
        gossip=false;setNpcFlags(g.npcEffectiveFlags(me())&~kNpcFlagGossip);
        doCastSelf(kSpellChicken);
    }
    void turnHuman() {
        setFaction(kFactionFriendly);
        gossip=true;setNpcFlags(g.npcEffectiveFlags(me())|kNpcFlagGossip);
        doCastSelf(kSpellHuman);
    }
    void receiveEmote(uint64_t player,uint32_t emote) override {
        auto* p=playerUnit(player);if(!p)return;
        if(localQuestIncomplete(*p,kQuestScoop)&&emote==kTextEmoteBeckon)turnHuman();
        if(emote==kTextEmoteChicken&&!gossip)turnHuman();
    }
    bool gossipHello(uint64_t player) override {
        auto* p=playerUnit(player);if(!p)return false;
        if(localQuestIncomplete(*p,kQuestScoop))sendGossipPage(*p,kMenu,{uint16_t(kOption)},kMenuText,false);
        else sendGossipPage(*p,kMenu,{},kMenuText,false);
        return true;
    }
    void gossipSelect(uint64_t player,uint32_t menu,uint32_t option) override {
        auto* p=playerUnit(player);if(!p||menu!=kMenu||option!=kOption||!localQuestIncomplete(*p,kQuestScoop))return;
        p->gossip.npcGuid=0; // CloseGossipMenuFor
        g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|kQuestScoop,0,1}); // Player::CompleteQuest
    }
    void updateAI(uint32_t diff) override {
        if(gossip) {
            if(resetMs<=diff) {
                if(!victim()){enterEvadeMode();return;}
                gossip=false;setNpcFlags(g.npcEffectiveFlags(me())&~kNpcFlagGossip);
                return;
            }
            resetMs-=diff;
        }
        if(!updateVictim())return;
        doMeleeAttackIfReady();
    }
};

// port 10300 npc_ranshalla Kalimdor/zone_winterspring.cpp
// Guardians of the Altar (4901): at the quest's accept her start line, the escort faction (10) and her walk along her
// script_waypoint path (Start(false, ...)). At 3 her owl-thicket line; at 10 / 15 / 20 / 25 / 36 (the five caverns) the
// nearest Fire of Elune (177417, 10 yd) loses NOT_SELECTABLE, she says her torch line and her chant emote, pauses and
// channels Light Torch (18953) until the character uses the fire (go_elune_fire: her after-torch line, 2 s later she walks
// on). At 39 the altar dialogue (DialogueHelper introDialogue): her two altar lines, then the Altar of Elune (177404) made
// selectable, faced, and the channel; the altar's use resumes her (her altar line). At 41 she faces the altar; at 42 she
// pauses, summons the two Priestesses of Elune (12116, TEMPSUMMON_CORPSE_DESPAWN) walking to their altar spots, says her
// altar line and 2 s later (EVENT_RESUME) the priestesses' dialogue starts; at 44 she stops facing the altar. The dialogue
// runs on the reference's timers: the first priestess steps closer, the Guardian of Elune (12140, corpse despawn) and the
// Voice of Elune (12152, 30 s, at the altar) are summoned, the voice speaks, the second priestess says her line and steps
// closer, the guardian walks back and goes 4 s later, the priestesses walk back and go 4 s later, then her end lines at the
// character - with the second one (said by the dialogue step and again at the character, as the reference does) the
// altar reset (ResetDoorOrButton), her kneel, the quest's GroupEventHappens and her despawn 4 s later.
// Deviations: the Gem of Elune (177414) and the Lights of Elune (177415) are despawned spawns the catalog does not place, so
// their respawns (waypoint 41, SAY_PRIESTESS_ALTAR_8) are not shown; the reference's SummonedMovementInform is no
// CreatureAI hook (never called), so the dialogue starts from EVENT_RESUME alone; DespawnOrUnsummon(4s) is a 4 s timer here.
struct PortRanshalla : LocalEscortAI {
    enum : uint32_t { kQuest=4901, kSpellLightTorch=18953, kPriestess=12116, kGuardian=12140, kVoice=12152,
                      kGoAltar=177404, kGoFire=177417, kFactionEscortANeutralPassive=10, kStandKneel=8 };
    enum : uint8_t { kSayQuestStart=0, kSayEnterOwlThicket=1, kSayReachTorch=2, kSayAfterTorch=3,
                     kSayRanshallaAltar1=6, kSayRanshallaAltar2=7, kSayPriestess14=19, kSayEnd1=27, kEmoteChant=29 };
    // introDialogue's text entries (creature_text groups) and dummies.
    static constexpr int32_t kReachAltar1=4, kPriestess3=8, kRanshalla6=11, kPriestess9=14, kPriestess13=18, kVoice15=20,
                             kPriestess19=24, kPriestess20=25, kPriestess21=26, kEnd2=28,
                             kNpcRanshalla=10300, kNpcVoice=12152, kData1=-1, kData2=-2, kDataMovePriestess=-3, kDataEventEnd=-4,
                             kGoGem=177414, kNpcGuardian=12140;
    struct Step { int32_t text, sayer; uint32_t timerMs; };
    static constexpr Step kDialogue[] = {
        {kReachAltar1,kNpcRanshalla,2000},{5,kNpcRanshalla,3000},{kNpcRanshalla,0,0},
        {kPriestess3,kData2,1000},{9,kData1,4000},{10,kNpcRanshalla,4000},{kRanshalla6,kNpcRanshalla,4000},
        {12,kData2,4000},{13,kData2,5000},{kGoGem,0,5000},{kPriestess9,kData1,4000},{kData1,0,3000},
        {15,kData1,5000},{16,kData1,4000},{17,kData1,5000},{kPriestess13,kData1,8000},{kNpcVoice,0,12000},
        {kVoice15,kNpcVoice,5000},{kData2,0,3000},{21,kData2,4000},{22,kData2,6000},{23,kData1,5000},
        {kPriestess19,kData1,3000},{kNpcGuardian,0,2000},{kPriestess20,kData1,4000},{kPriestess21,kData2,10000},
        {kDataMovePriestess,0,6000},{kDataEventEnd,0,2000},{kEnd2,kNpcRanshalla,0}};
    // wingThicketLocations
    static constexpr float kLoc[8][4] = {{5515.98f,-4903.43f,846.30f,4.58f},{5501.94f,-4920.20f,848.69f,6.15f},
        {5497.35f,-4906.49f,850.83f,2.76f},{5518.38f,-4913.47f,845.57f,0.f},{5510.36f,-4921.17f,846.33f,0.f},
        {5511.31f,-4913.82f,847.17f,0.f},{5518.51f,-4917.56f,845.23f,0.f},{5514.40f,-4921.16f,845.49f,0.f}};
    uint32_t delayMs=0,resumeMs=0,dialogueMs=0;int dialogueAt=-1;
    uint64_t p1=0,p2=0,guard=0,voice=0;
    uint32_t altarId=0;float altarX=0,altarY=0,altarZ=0;
    std::vector<std::pair<uint64_t,uint32_t>> despawns; // DespawnOrUnsummon(4s)
    using LocalEscortAI::LocalEscortAI;
    void reset() override {delayMs=0;}
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest!=kQuest)return;
        talk(kSayQuestStart);
        setFaction(kFactionEscortANeutralPassive);
        setWalk(true);
        start(false,player,quest);
    }
    void faceAltar(){if(altarId)setFacing(std::atan2(altarY-self->y,altarX-self->x));} // SetFacingToObject(altar)
    /// Called when the character uses a fire or the altar.
    void doContinueEscort(bool altar) {
        interruptNonMeleeSpells();
        talk(altar?kSayRanshallaAltar1:kSayAfterTorch);
        delayMs=2000;
    }
    /// Called when she starts to channel on a fire or the altar: its NOT_SELECTABLE removed.
    void doChannelTorchSpell(bool altar) {
        if(const auto* go=findNearestGameObject(altar?kGoAltar:kGoFire,10.f)) {
            SmartUnit u;u.g=go;g.smartObjectFlags(self->instanceId,2,kLocalGoFlagNotSelectable,{u});
            if(altar){altarId=go->id;altarX=go->x;altarY=go->y;altarZ=go->z;faceAltar();}
        }
        talk(kSayReachTorch);talk(kEmoteChant);
        setEscortPaused(true);
        doCastSelf(kSpellLightTorch);
    }
    void doSummonPriestess() {
        if(auto* a=summon(kPriestess,kLoc[0][0],kLoc[0][1],kLoc[0][2],kLoc[0][3],kLocalSummonCorpse,0)){g.npcMovePoint(*a,0,kLoc[3][0],kLoc[3][1],kLoc[3][2]);p1=a->guid;}
        if(auto* b=summon(kPriestess,kLoc[1][0],kLoc[1][1],kLoc[1][2],kLoc[1][3],kLocalSummonCorpse,0)){g.npcMovePoint(*b,1,kLoc[4][0],kLoc[4][1],kLoc[4][2]);p2=b->guid;}
    }
    /// DialogueHelper::StartNextDialogueText.
    void startDialogue(int32_t text) {
        for(size_t i=0;i<std::size(kDialogue);++i)if(kDialogue[i].text==text){dialogueAt=int(i);nextStep();return;}
    }
    LocalRealmNpc* speaker(int32_t sayer) {
        switch(sayer){case kNpcRanshalla:return self;case kNpcVoice:return creatureUnit(voice);
            case kData1:return creatureUnit(p1);case kData2:return creatureUnit(p2);default:return nullptr;}
    }
    /// DialogueHelper::DoNextDialogueStep.
    void nextStep() {
        if(dialogueAt<0||dialogueAt>=int(std::size(kDialogue))){dialogueMs=0;dialogueAt=-1;return;}
        const Step s=kDialogue[dialogueAt++];
        dialogueMs=s.timerMs;
        if(s.sayer&&s.text>=0)if(auto* who=speaker(s.sayer))talkBy(*who,uint8_t(s.text));
        didStep(s.text);
    }
    void leaveAndDespawn(uint64_t who,int loc) {
        if(auto* m=creatureUnit(who)){g.npcMovePoint(*m,0,kLoc[loc][0],kLoc[loc][1],kLoc[loc][2]);despawns.push_back({who,4000});}
    }
    /// JustDidDialogueStep.
    void didStep(int32_t step) {
        switch(step) {
            case kNpcRanshalla:doChannelTorchSpell(true);break;
            case kRanshalla6:setEscortPaused(false);break;
            case kPriestess9:if(auto* a=creatureUnit(p1))g.npcMovePoint(*a,0,kLoc[6][0],kLoc[6][1],kLoc[6][2]);break;
            case kPriestess13:
                if(auto* gu=summon(kGuardian,kLoc[2][0],kLoc[2][1],kLoc[2][2],kLoc[2][3],kLocalSummonCorpse,0)){g.npcMovePoint(*gu,0,kLoc[5][0],kLoc[5][1],kLoc[5][2]);guard=gu->guid;}
                if(altarId)if(auto* v=summon(kVoice,altarX,altarY,altarZ,0.f,kLocalSummonTimed,30000))voice=v->guid;
                break;
            case kVoice15:
                if(auto* b=creatureUnit(p2)){talkBy(*b,kSayPriestess14);g.npcMovePoint(*b,0,kLoc[7][0],kLoc[7][1],kLoc[7][2]);}
                break;
            case kPriestess19:leaveAndDespawn(guard,2);break;
            case kPriestess20:leaveAndDespawn(p1,0);break;
            case kPriestess21:leaveAndDespawn(p2,1);break;
            case kDataEventEnd:
                if(auto* p=playerForEscort()){setFacing(std::atan2(p->y-self->y,p->x-self->x));talk(kSayEnd1,p->guid);}
                break;
            case kEnd2:
                if(altarId)if(const auto* go=findNearestGameObject(kGoAltar,30.f);go&&go->id==altarId) {
                    faceAltar();SmartUnit u;u.g=go;g.smartResetGameObjects(self->instanceId,{u}); // ResetDoorOrButton
                }
                setStandState(kStandKneel);
                if(auto* p=playerForEscort()){groupEventHappens(p->guid,kQuest);talk(uint8_t(kEnd2),p->guid);}
                despawns.push_back({guid,4000});
                break;
            default:break;
        }
    }
    void waypointReached(uint32_t point) override {
        switch(point) {
            case 3:talk(kSayEnterOwlThicket);break;
            case 10:case 15:case 20:case 25:case 36:doChannelTorchSpell(false);break; // the caverns
            case 39:startDialogue(kReachAltar1);setEscortPaused(true);break;
            case 41:faceAltar();break;
            case 42:setEscortPaused(true);doSummonPriestess();talk(kSayRanshallaAltar2);resumeMs=2000;break;
            case 44:setEscortPaused(true);faceAltar();break;
            default:break;
        }
    }
    void updateEscortAI(uint32_t diff) override {
        if(dialogueMs){if(dialogueMs<=diff)nextStep();else dialogueMs-=diff;} // DialogueUpdate
        if(delayMs){if(delayMs<=diff){setEscortPaused(false);delayMs=0;}else delayMs-=diff;}
        if(resumeMs){if(resumeMs<=diff){resumeMs=0;startDialogue(kPriestess3);}else resumeMs-=diff;} // EVENT_RESUME
        for(size_t i=0;i<despawns.size();) {
            if(despawns[i].second>diff){despawns[i].second-=diff;++i;continue;}
            const uint64_t who=despawns[i].first;despawns.erase(despawns.begin()+long(i));
            if(who==guid){despawnOrUnsummon(me());return;}
            if(auto* m=creatureUnit(who))despawnOrUnsummon(*m);
        }
        LocalEscortAI::updateEscortAI(diff);
    }
};
/// 4.1538 go_elune_fire::OnGossipHello (the Fires of Elune 177417 and the Altar of Elune 177404): the nearest Ranshalla
/// within 10 yd goes on (DoContinueEscort, the altar's line at the altar), and the object is NOT_SELECTABLE again.
void eluneFireUsed(const LocalGameObject& o,const std::vector<LocalRealmPlayer*>& players) {
    LocalRealmNpc* best=nullptr;float bestD=10.f*10.f;
    for(auto& m:npcs) {
        if(m.entry!=10300u||m.mapId!=o.mapId||m.instanceId||m.dead||m.npcDespawned||m.npcUnsummoned)continue;
        const float d=distance2(m.x,m.y,m.z,o.x,o.y,o.z);if(d<=bestD){best=&m;bestD=d;}
    }
    if(best)if(auto* ai=dynamic_cast<PortRanshalla*>(bindAI(*best,players)))ai->doContinueEscort(o.entry==177404u);
    SmartUnit u;u.g=&o;smartObjectFlags(0,1,kLocalGoFlagNotSelectable,{u}); // SetGameObjectFlag
}

// port 11625 npc_cork_gizelton Kalimdor/zone_desolace.cpp
// the Gizelton Caravan: Cork walks his script_waypoint path without a character (Start(true, ...) with no player, no
// despawn at the end, restarted 1 s after point 282), with Rigger Gizelton (11626) and two Caravan Kodos (11564) summoned at
// him (TEMPSUMMON_MANUAL_DESPAWN) following behind (1 / 4 / 13.5 yd at pi) and re-summoned whenever one is missing or more
// than 25 yd away (CheckCaravan). At 52 / 193 (the path's two ends) Vendor-Tron 1000 (12245) or the Super-Seller 680 (12246)
// stands 10 min 15 s and the caravan waits 10 min, then Cork (heading north) or Rigger says the leave line and the heading
// turns. At 77 Cork, at 208 Rigger, takes the quest-giver flag and calls for bodyguards for 4 min (or until hired): Bodyguard
// for Hire (5821) from Cork (OnQuestAccept: SetGUID with the character's faction) and Gizelton Caravan (5943) from Rigger
// (his SmartAI's quest accept: SetData(1, 1) - the nearest character within 50 yd). Once hired the caravan goes on with
// the character's faction; at 83 / 93 / 100 two Kolkar Waylayers (12976) and two Kolkar Ambushers (12977) 15 yd around, at
// 221 / 228 / 233 a Lesser Infernal (4676), a Doomwarder (4677) and a Nether Maiden (4684) 10 yd around (30 s out of
// combat), attack him (the caravan's IMMUNE_TO_NPC lifted) and he calls for help. At 103 / 235 the quest's
// GroupEventHappens for the hiring character's group - or FailQuest when the caravan is not whole - and the character
// forgotten (back to faction 35 unless still within 60 yd). His death unsummons the caravan.
// Deviations: setActive(true) has no counterpart (the realm ticks its loaded creatures); the ambushers stand at the ground
// height there (4.1652 Map::GetHeight from the host's loaded scene; Cork's height where it is not loaded); CallForHelp(50) at a creature victim (the runtime's call reaches character victims only) sends
// the caravan's own summons at the ambusher.
struct PortCorkGizelton : LocalEscortAI {
    enum : uint32_t { kQuestBodyguard=5821, kQuestCaravan=5943, kRigger=11626, kKodo=11564, kVendorTron=12245, kSuperSeller=12246,
                      kWaylayer=12976, kAmbusher=12977, kLesserInfernal=4676, kDoomwarder=4677, kNether=4684,
                      kShopStopMs=600000, kHireStopMs=240000, kNpcFlagQuestGiver=2, kFactionDefault=35 };
    enum : uint8_t { kSayLeave=0, kSayHire=1 };
    static constexpr int kSummons=3;
    static constexpr float kPi=3.14159265f;
    uint64_t summons[kSummons]{};
    bool headNorth=true;
    uint64_t playerGuid=0;uint32_t faction=kFactionDefault;
    uint32_t resumeMs=0,waitAssistMs=0,restartMs=0;bool restartArmed=false;
    using LocalEscortAI::LocalEscortAI;
    static uint32_t raceFaction(uint8_t race) {
        static constexpr uint32_t factions[]={0,1,2,3,4,5,6,115,116,0,1610,1629}; // ChrRaces.dbc FactionID (Player::GetFaction)
        return race<12?factions[race]:0u;
    }
    void initialize(){faction=kFactionDefault;headNorth=true;restartArmed=true;restartMs=0;} // EVENT_RESTART_ESCORT at 0 ms
    void initializeAI() override {LocalEscortAI::initializeAI();initialize();}
    void justDied(uint64_t killer) override {removeSummons();LocalEscortAI::justDied(killer);}
    void enterEvadeMode() override {summonsFollow();immuneFlagSet(false,kFactionDefault);LocalEscortAI::enterEvadeMode();}
    void checkPlayer() {
        if(playerGuid)if(auto* p=playerUnit(playerGuid);p&&p->mapId==self->mapId&&distance2(p->x,p->y,p->z,self->x,self->y,self->z)<=60.f*60.f)return;
        playerGuid=0;faction=kFactionDefault;
        immuneFlagSet(false,faction);
    }
    LocalRealmNpc* activeGiver(){return !headNorth?self:creatureUnit(summons[0]);}
    void removeQuestGiver(LocalRealmNpc* m){if(m)g.npcSetFlags(*m,g.npcEffectiveFlags(*m)&~uint32_t(kNpcFlagQuestGiver));}
    void addQuestGiver(LocalRealmNpc* m){if(m)g.npcSetFlags(*m,g.npcEffectiveFlags(*m)|kNpcFlagQuestGiver);}
    /// SetGUID: the hiring character and its faction.
    void hire(uint64_t player,uint32_t playerFaction) {
        playerGuid=player;faction=playerFaction;
        setEscortPaused(false);
        removeQuestGiver(activeGiver());
        waitAssistMs=0; // CancelEvent(EVENT_WAIT_FOR_ASSIST)
    }
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest!=kQuestBodyguard)return;
        if(auto* p=playerUnit(player))hire(player,raceFaction(p->race));
    }
    void setData(uint32_t field,uint32_t data) override {
        if(field!=1||data!=1)return;
        // Creature::SelectNearestPlayer(50)
        LocalRealmPlayer* best=nullptr;float bestD=50.f*50.f;
        for(auto* p:players())if(p&&!p->dead&&p->mapId==self->mapId&&p->instanceId==self->instanceId) {
            const float d=distance2(p->x,p->y,p->z,self->x,self->y,self->z);if(d<bestD){best=p;bestD=d;}
        }
        if(best)hire(best->guid,raceFaction(best->race));
    }
    bool checkCaravan() {
        for(int i=0;i<kSummons;++i) {
            auto* m=creatureUnit(summons[i]);
            if(!m||m->dead||m->npcUnsummoned||m->npcDespawned||distance2(m->x,m->y,0.f,self->x,self->y,0.f)>25.f*25.f){summonHelpers();return false;}
        }
        return true;
    }
    void removeSummons() {
        for(auto& s:summons){if(auto* m=creatureUnit(s))despawnOrUnsummon(*m);s=0;}
    }
    void summonHelpers() {
        removeSummons();
        removeQuestGiver(self);
        if(auto* r=summon(kRigger,self->x,self->y,self->z,self->orientation,kLocalSummonManual,0)){removeQuestGiver(r);summons[0]=r->guid;}
        if(auto* k=summon(kKodo,self->x,self->y,self->z,self->orientation,kLocalSummonManual,0))summons[1]=k->guid;
        if(auto* k=summon(kKodo,self->x,self->y,self->z,self->orientation,kLocalSummonManual,0))summons[2]=k->guid;
        summonsFollow();
    }
    void summonedCreatureDies(LocalRealmNpc& m,uint64_t) override {for(auto& s:summons)if(s==m.guid)s=0;}
    void summonedCreatureDespawn(LocalRealmNpc& m) override {for(auto& s:summons)if(s==m.guid)s=0;}
    void summonsFollow() {
        float dist=1.f;
        for(int i=0;i<kSummons;++i)if(auto* m=creatureUnit(summons[i])) {
            g.npcStopMoving(*m);
            moveFollowBy(*m,guid,dist,kPi);
            dist+=(i==1?9.5f:3.f);
        }
    }
    void relocateSummons(){for(auto s:summons)if(auto* m=creatureUnit(s)){m->homeX=self->x;m->homeY=self->y;m->homeZ=self->z;}}
    void immuneFlagSet(bool remove,uint32_t f) {
        for(auto s:summons)if(auto* m=creatureUnit(s)){m->npcFactionOverride=f;g.npcSetUnitFlags(*m,kLocalUnitFlagImmuneToNpc,!remove);}
        setUnitFlag(kLocalUnitFlagImmuneToNpc,!remove);
        setFaction(f);
    }
    void ambush(int count,float radius,const uint32_t* entries,float phase) {
        if(!playerGuid)return;
        immuneFlagSet(true,faction);
        uint64_t last=0;
        for(int i=0;i<count;++i) {
            const float o=float(i)*2.f*kPi/float(count)+phase;
            const float x=self->x+std::cos(o)*radius,y=self->y+std::sin(o)*radius;
            if(auto* cr=summon(entries[i],x,y,g.groundZ(self->mapId,x,y,self->z),0.f,kLocalSummonTimedOutOfCombat,30000)){attackStart(*cr,guid);last=cr->guid;}
        }
        if(last) {
            attackStart(*self,last);
            for(auto s:summons)if(auto* m=creatureUnit(s);m&&!m->dead&&!m->targetGuid)attackStart(*m,last); // CallForHelp(50)
        }
    }
    void waypointReached(uint32_t point) override {
        relocateSummons();
        switch(point) {
            case 52: // finished the north path
                summon(kVendorTron,-694.61f,1460.7f,90.794f,2.4f,kLocalSummonTimed,600000+15000);
                setEscortPaused(true);resumeMs=kShopStopMs;checkCaravan();break;
            case 193: // finished the south path
                summon(kSuperSeller,-1905.5f,2463.3f,61.52f,5.87f,kLocalSummonTimed,600000+15000);
                setEscortPaused(true);resumeMs=kShopStopMs;checkCaravan();break;
            case 77: // north -> south: hire
                setEscortPaused(true);addQuestGiver(self);talk(kSayHire);waitAssistMs=kHireStopMs;break;
            case 208: // south -> north: hire
                setEscortPaused(true);
                if(auto* r=creatureUnit(summons[0])){addQuestGiver(r);talkBy(*r,kSayHire);}
                waitAssistMs=kHireStopMs;break;
            case 103:case 235: { // complete
                const uint32_t quest=point==103?kQuestBodyguard:kQuestCaravan;
                if(auto* p=playerUnit(playerGuid)) {
                    if(checkCaravan())groupEventHappens(p->guid,quest);
                    else if(std::any_of(p->quests.begin(),p->quests.end(),[&](const LocalQuestProgress& q){return q.id==quest&&q.status==LocalQuestStatus::Active;}))
                        g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|kLocalPendingQuestFail|quest,0,1}); // Player::FailQuest
                }
                playerGuid=0;checkPlayer();break;
            }
            case 83:case 93:case 100: { // north -> south: the Kolkar
                static constexpr uint32_t kolkar[4]={kWaylayer,kAmbusher,kWaylayer,kAmbusher};
                ambush(4,15.f,kolkar,kPi/4);break;
            }
            case 221:case 228:case 233: { // south -> north: the demons
                static constexpr uint32_t demons[3]={kLesserInfernal,kDoomwarder,kNether};
                ambush(3,10.f,demons,0.f);break;
            }
            case 282:restartArmed=true;restartMs=1000;break;
            default:break;
        }
    }
    void updateEscortAI(uint32_t diff) override {
        if(resumeMs){if(resumeMs<=diff){resumeMs=0;
            setEscortPaused(false);
            if(auto* talker=headNorth?self:creatureUnit(summons[0]))talkBy(*talker,kSayLeave);
            headNorth=!headNorth;}else resumeMs-=diff;}
        if(waitAssistMs){if(waitAssistMs<=diff){waitAssistMs=0;setEscortPaused(false);removeQuestGiver(activeGiver());}else waitAssistMs-=diff;}
        if(restartArmed){if(restartMs<=diff){restartArmed=false;restartMs=0;
            if(!hasEscortState(kStateEscorting)){checkCaravan();despawnAtEnd=false;start(true,0,0,false,true);}}else restartMs-=diff;}
        if(!updateVictim())return;
        doMeleeAttackIfReady();
    }
};

// port 14494 npc_eris_hevenfire EasternKingdoms/zone_eastern_plaguelands.cpp
// The Balance of Light and Shadow (7622): seen only by a character wearing the Eye of Divinity (18646; CanBeSeen -
// localEyeOfDivinityHidden in local_gameplay.cpp, for her and the event's peasants and archers alike). At the quest's
// accept the character's faction and guid are kept, her gossip and quest flags cleared, and the event runs: the character
// checked every 2 s (gone or beyond 100 yd: evade), 4 s in the eleven Scourge Archers (14489) at their posts, 8 s in and every
// 60 s twelve peasants (an Injured Peasant 14484, one in twenty a Plagued Peasant 14485 with Seething Plague 23072) at
// the field (2 min, timed or corpse) in the character's faction, PLAYER_CONTROLLED, walking to the road north (the first
// one says the Scourge line). A peasant that arrives counts saved (the first saved of a wave: her heal line and Eris'
// Blessing 23108), one that dies counts lost; fifty saved: her saved line, AreaExploredOrEventHappens for the character
// and her evade; fifteen lost: her failed line, FailQuest and her evade. Her Reset despawns the event's summons and gives
// her flags back.
// Deviation: Eris' Blessing (23108) and Seething Plague (23072) have spell effects the creature spell runtime does not
// carry; their casts are refused (unregistered, so the port is admitted without them).
struct PortErisHavenfire : LocalCreatureAI {
    enum : uint32_t { kQuest=7622, kInjured=14484, kPlagued=14485, kArcher=14489, kSpellSeethingPlague=23072, kSpellErisBlessing=23108,
                      kNpcFlagGossip=1, kNpcFlagQuestGiver=2, kUnitFlagPlayerControlled=0x8 };
    enum : uint8_t { kSayHealed=0, kSaySaved=1, kSayFailed=2 };
    static constexpr float kArchers[11][4] = {{3330.18f,-3078.97f,171.814f,0.799463f},{3328.34f,-3017.88f,171.544f,6.26976f},
        {3333.71f,-3052.4f,174.171f,0.391055f},{3316.22f,-3035.49f,166.428f,0.163288f},{3371.54f,-3067.75f,174.942f,1.96578f},
        {3379.39f,-3060.11f,181.617f,2.82186f},{3352.44f,-3079.01f,179.07f,1.32175f},{3363.07f,-3077.43f,183.0f,1.78121f},
        {3348.11f,-2991.02f,172.304f,4.07064f},{3377.42f,-3039.77f,172.594f,3.20671f},{3363.87f,-3010.4f,185.387f,3.81932f}};
    std::vector<uint64_t> summoned; // SummonList
    uint64_t playerGuid=0;uint32_t counter=0,savedCount=0,deathCount=0,faction=0;bool spoken=false;
    uint32_t checkMs=0,archersMs=0,peasantsMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    static uint32_t raceFaction(uint8_t race) {
        static constexpr uint32_t factions[]={0,1,2,3,4,5,6,115,116,0,1610,1629}; // ChrRaces.dbc FactionID (Player::GetFaction)
        return race<12?factions[race]:0u;
    }
    float frand(float lo,float hi){return lo+(hi-lo)*float(urand(0,10000))/10000.f;}
    void despawnAll(){for(const auto s:summoned)if(auto* m=creatureUnit(s))despawnOrUnsummon(*m);summoned.clear();}
    void reset() override {
        faction=0;spoken=false;savedCount=0;deathCount=0;counter=0;playerGuid=0;
        checkMs=archersMs=peasantsMs=0;
        despawnAll();
        g.npcSetFlags(*self,kNpcFlagGossip|kNpcFlagQuestGiver);
    }
    void questAccept(uint64_t player,uint32_t quest) override {
        if(quest!=kQuest)return;
        auto* p=playerUnit(player);if(!p)return;
        faction=raceFaction(p->race); // SetData(player->GetFaction(), 0)
        // SetGUID
        playerGuid=player;
        g.npcSetFlags(*self,0);
        despawnAll();
        checkMs=1000;archersMs=4000;peasantsMs=8000;
    }
    void summonArchers(){for(const auto& a:kArchers)summon(kArcher,a[0],a[1],a[2],a[3],kLocalSummonManual,0);}
    void summonPeasants() {
        for(int i=0;i<12;++i)
            summon(urand(0,99)<5?kPlagued:kInjured,3358.f+frand(-6.f,6.f),-3049.f+frand(-6.f,6.f),165.25f,2.f,kLocalSummonTimedOrCorpse,2*60*1000);
    }
    void justSummoned(LocalRealmNpc& c) override {
        summoned.push_back(c.guid);
        if(c.entry!=kInjured&&c.entry!=kPlagued)return;
        c.npcFactionOverride=faction;
        if(!spoken){spoken=true;talkBy(c,0);}
        if(c.entry==kPlagued)castSpellBy(c,c.guid,kSpellSeethingPlague,true);
        c.npcWalking=true;
        g.npcMovePoint(c,0,3324.f+frand(-3.f,3.f),-2966.f+frand(-3.f,3.f),159.65f);
        g.npcSetUnitFlags(c,kUnitFlagPlayerControlled,true);
    }
    void doAction(int32_t action) override {
        if(action==1)++savedCount;else ++deathCount;
        if(savedCount>49) {
            talk(kSaySaved);
            if(auto* p=playerUnit(playerGuid))g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|kQuest,0,1}); // AreaExploredOrEventHappens
            enterEvadeModeOf(*self);reset();return; // EnterEvadeMode -> Reset
        }
        if(deathCount>14) {
            talk(kSayFailed);
            if(auto* p=playerUnit(playerGuid);p&&std::any_of(p->quests.begin(),p->quests.end(),[](const LocalQuestProgress& q){return q.id==kQuest&&q.status==LocalQuestStatus::Active;}))
                g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|kLocalPendingQuestFail|kQuest,0,1}); // Player::FailQuest
            enterEvadeModeOf(*self);reset();return;
        }
        if(action==1&&!spoken){spoken=true;talk(kSayHealed);doCastSelf(kSpellErisBlessing);}
    }
    void updateAI(uint32_t diff) override {
        if(checkMs){if(checkMs<=diff){
            auto* p=playerUnit(playerGuid);
            if(!p||p->mapId!=self->mapId||distance2(p->x,p->y,0.f,self->x,self->y,0.f)>100.f*100.f){checkMs=0;enterEvadeModeOf(*self);reset();return;}
            checkMs=2000;}else checkMs-=diff;}
        if(archersMs){if(archersMs<=diff){archersMs=0;summonArchers();}else archersMs-=diff;}
        if(peasantsMs){if(peasantsMs<=diff){spoken=false;summonPeasants();spoken=false;peasantsMs=60000;}else peasantsMs-=diff;}
    }
};
// port 14484 / 14485 / 14489 npc_balance_of_light_and_shadow EasternKingdoms/zone_eastern_plaguelands.cpp
// the event's peasants and archers (NullCreatureAI): a peasant hit by an archer's Shoot (23073) takes Death's Door
// (23127) one time in fourteen (roll_chance_i(7)); one that reaches its point tells Eris DoAction(1) and goes, one that
// dies tells her DoAction(2). An archer shoots every 4 s (then 0-3 s) at its kept target or the nearest Injured Peasant
// within 60 yd.
// Deviation: Death's Door (23127) has spell effects the creature spell runtime does not carry; the peasant's cast is refused
// (unregistered), so a peasant falls to the archers' Shoot damage alone.
struct PortBalanceOfLightAndShadow : LocalCreatureAI {
    enum : uint32_t { kInjured=14484, kArcher=14489, kSpellShoot=23073, kSpellDeathsDoor=23127 };
    uint32_t timer=0;uint64_t target=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {sightAggro=false;} // NullCreatureAI::MoveInLineOfSight: nothing
    void spellHit(uint64_t,uint32_t spell) override {if(spell==kSpellShoot&&urand(0,99)<7)doCastSelf(kSpellDeathsDoor,true);}
    void tellSummoner(int32_t action) {
        if(!self->npcSummonType||!self->npcSummoner)return; // ToTempSummon / GetSummonerUnit
        if(auto* s=creatureUnit(self->npcSummoner);s&&!s->dead)doActionOf(*s,action);
    }
    void movementInform(uint32_t type,uint32_t) override {
        if(type!=kLocalMotionPoint)return;
        tellSummoner(1);
        despawnOrUnsummon(me());
    }
    void justDied(uint64_t) override {tellSummoner(2);}
    void updateAI(uint32_t diff) override {
        if(entry!=kArcher)return;
        timer+=diff;
        if(timer>=4000) {
            auto* t=target?creatureUnit(target):nullptr;
            if(t&&(t->dead||t->npcUnsummoned||t->npcDespawned))t=nullptr; // ObjectAccessor::GetUnit finds a living unit in the map
            if(!t)t=findNearestCreature(kInjured,60.f);
            if(t){target=t->guid;doCast(t->guid,kSpellShoot,true);}
            timer=urand(0,3000);
        }
    }
};

// port 37205 npc_bh_thalorien_dawnseeker EasternKingdoms/zone_isle_of_queldanas.cpp
// Thalorien Dawnseeker (24535 / 24563): hidden until his remains' gossip (37552 SmartAI: SetData(1, 1)) - then he shows
// for the nearest character within 50 yd and the event runs (setActive standing for the running event): his ten Sunwell
// Defenders (37211, 33 / 38 s), his four intro lines, the salute, the defenders running off five at a time, his walk to the
// fight point, his spawn lines, Morlen Coldgrip (37542, corpse 5 s) and his lines, three waves (five Scourge Zombies 37538,
// three Ghoul Invaders 37539 and three Crypt Raiders 37541 with the emerge 66947; corpse 2 s) each told to attack 3 s
// later with Morlen's attack line, the next wave 3 s after the last of a wave is gone (his charge back to the point), Morlen
// last; Morlen gone: his charge back and the outro lines, the kneel with the character's KilledMonsterCredit(37601), and 6 s
// later he is hidden again. His Bladestorm (67541), Mortal Strike (67542) and Heroic Strike (57846) at a victim in melee
// range. The character gone or beyond 50 yd (checked every 5 s) or a killing blow at him ends it (evade, Reset: hidden, the
// summons despawned, the remains' gossip flag back).
// Deviations: SetRegeneratingHealth, the emote states and the salutes are not shown; MoveCharge is a run to the point;
// Bladestorm (67541) has spell effects the creature spell runtime does not carry - unregistered, its cast is refused.
struct PortThalorienDawnseeker : LocalCreatureAI {
    enum : uint32_t { kRemains=37552, kDefender=37211, kCredit=37601, kMorlen=37542, kZombie=37538, kGhoul=37539, kRaider=37541,
                      kSpellBladestorm=67541, kSpellMortalStrike=67542, kSpellHeroicStrike=57846, kSpellEmerge=66947,
                      kNpcFlagGossip=1, kEventCharge=1003, kStandStand=0, kStandKneel=8 };
    enum : uint32_t { evCheckPlayer=1, evSummonSoldiers, evTalkIntro0, evTalkIntro1, evTalkIntro2, evTalkIntro3, evSalute,
                      evSoldiersRunAway, evGoFightpoint, evTalkSpawn0, evTalkSpawn1, evSummonMorlen, evTalkMorlen0, evTalkMorlen1,
                      evSpawnWave1, evSpawnWave2, evSpawnWave3, evSummonsAttack, evOutro0, evOutro1, evOutro2, evOutro3,
                      evOutroKneel, evDisappear, evSetFacing, evBladestorm, evMortalStrike, evHeroicStrike };
    enum : uint8_t { kSayIntro0=0, kSaySpawn0=4, kSayOutro0=6, kSayMorlen0=0, kSayMorlen1=1, kSayMorlen4=4 };
    static constexpr float kDefenders[10][4] = {{11801.6f,-7070.91f,25.5347f,2.7428f},{11800.8f,-7073.11f,25.7903f,2.78207f},
        {11799.9f,-7075.29f,26.1329f,2.78207f},{11799.1f,-7077.46f,26.3211f,2.78207f},{11798.1f,-7080.09f,26.1556f,2.78207f},
        {11795.1f,-7078.93f,26.1822f,2.77814f},{11796.0f,-7076.32f,26.4659f,2.79778f},{11797.0f,-7073.71f,26.3534f,2.79778f},
        {11797.8f,-7071.5f,26.0573f,2.79778f},{11798.7f,-7068.83f,25.6424f,2.79778f}};
    LocalBossEventMap ev;std::vector<uint64_t> summons; // SummonList
    uint64_t playerGuid=0,morlenGuid=0;bool active=false;
    using LocalCreatureAI::LocalCreatureAI;
    void standState(uint8_t state) { // Unit::SetStandState
        if(!self->npcBytes1Set){const auto* addon=localCreatureAddon(self->spawnId,self->entry);self->npcBytes1=addon?addon->standState:0u;self->npcBytes1Set=true;}
        self->npcBytes1=(self->npcBytes1&~0xFFu)|state;
    }
    void despawnAll(){for(const auto s:summons)if(auto* m=creatureUnit(s))despawnOrUnsummon(*m);summons.clear();}
    void reset() override {
        setVisible(false);
        standState(kStandStand);
        playerGuid=0;morlenGuid=0;
        despawnAll();
        if(auto* c=findNearestCreature(kRemains,100.f))g.npcSetFlags(*c,g.npcEffectiveFlags(*c)|kNpcFlagGossip);
        ev.reset();
        ev.schedule(evCheckPlayer,5000);ev.schedule(evSummonSoldiers,0);
        ev.schedule(evTalkIntro0,3000);ev.schedule(evTalkIntro1,8000);ev.schedule(evTalkIntro2,15000);ev.schedule(evTalkIntro3,22000);
        ev.schedule(evSalute,24000);ev.schedule(evSoldiersRunAway,30000);ev.schedule(evGoFightpoint,31000);
        ev.schedule(evTalkSpawn0,38000);ev.schedule(evSummonMorlen,44000);ev.schedule(evTalkSpawn1,47000);
        ev.schedule(evTalkMorlen0,52000);ev.schedule(evTalkMorlen1,58000);ev.schedule(evSpawnWave1,61000);
        ev.schedule(evBladestorm,urand(6000,15000));ev.schedule(evMortalStrike,urand(3000,7000));ev.schedule(evHeroicStrike,urand(4000,10000));
    }
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);}
    void chargeBack(){removeAurasDueToSpell(kSpellBladestorm);self->npcWalking=false;movePoint(kEventCharge,11779.30f,-7065.43f,24.92f);}
    void summonedCreatureDespawn(LocalRealmNpc& s) override {
        std::erase(summons,s.guid);
        if(s.entry==kDefender||!active)return;
        if(s.entry==kMorlen) {
            chargeBack();
            ev.schedule(evOutro0,0);ev.schedule(evOutro1,5000);ev.schedule(evOutro2,12000);ev.schedule(evOutro3,19000);
        } else if(summons.size()==1) {
            chargeBack();
            switch(s.entry){case kZombie:ev.schedule(evSpawnWave2,3000);break;case kGhoul:ev.schedule(evSpawnWave3,3000);break;
                            case kRaider:ev.schedule(evSummonsAttack,3000);break;default:break;}
        }
    }
    void end(){active=false;enterEvadeModeOf(*self);reset();} // setActive(false) + EnterEvadeMode
    void damageTaken(uint64_t,uint32_t& damage) override {if(damage>=self->health){damage=0;end();}}
    void enterEvadeMode() override {if(active)return;LocalCreatureAI::enterEvadeMode();}
    void setData(uint32_t type,uint32_t id) override {
        if(type!=1||id!=1||active)return;
        LocalRealmPlayer* best=nullptr;float bestD=50.f*50.f; // SelectNearestPlayer(50)
        for(auto* p:players())if(p&&!p->dead&&p->mapId==self->mapId&&p->instanceId==self->instanceId) {
            const float d=distance2(p->x,p->y,p->z,self->x,self->y,self->z);if(d<bestD){best=p;bestD=d;}
        }
        if(best){setVisible(true);active=true;playerGuid=best->guid;}
    }
    void movementInform(uint32_t type,uint32_t id) override {if(type==kLocalMotionPoint&&id==kEventCharge)ev.schedule(evSetFacing,0);}
    void spawnWave(uint32_t entry_,int count,float off,float offAngle,bool emerge) {
        auto* c=creatureUnit(morlenGuid);if(!c)return;
        float x=c->x+off*std::cos(offAngle),y=c->y+off*std::sin(offAngle);const float z=c->z;
        const float step=emerge?4.f:2.5f;
        for(int i=0;i<count;++i)if(auto* s=summon(entry_,x,y,z,5.80f,kLocalSummonCorpseTimed,2000)) {
            if(emerge)castSpellBy(*s,s->guid,kSpellEmerge,false);
            x+=step*std::cos(4.5f);y+=step*std::sin(4.5f);
        }
    }
    void updateAI(uint32_t diff) override {
        if(!active)return;
        ev.update(diff);
        if(casting())return;
        const uint32_t id=ev.execute();
        switch(id) {
            case 0:break;
            case evCheckPlayer:
                if(auto* p=playerUnit(playerGuid);p&&p->mapId==self->mapId&&distance2(p->x,p->y,p->z,self->x,self->y,self->z)<=50.f*50.f){ev.repeat(5000);break;}
                end();return;
            case evSummonSoldiers:
                for(int i=0;i<10;++i)summon(kDefender,kDefenders[i][0],kDefenders[i][1],kDefenders[i][2],kDefenders[i][3],kLocalSummonTimed,33000+uint32_t(i/5)*5000);
                break;
            case evTalkIntro0:case evTalkIntro1:case evTalkIntro2:case evTalkIntro3:talk(uint8_t(kSayIntro0+(id-evTalkIntro0)));break;
            case evSalute:break; // HandleEmoteCommand(EMOTE_ONESHOT_SALUTE) on him and the defenders: not shown
            case evSoldiersRunAway: {
                int count=0;
                for(auto it=summons.begin();it!=summons.end();) {
                    ++count;
                    if(auto* c=creatureUnit(*it)){c->npcWalking=false;g.npcMovePoint(*c,0,11863.35f,-7073.44f,27.40f);}
                    it=summons.erase(it);
                    if(count>=5){if(!summons.empty())ev.repeat(5000);return;}
                }
                break;
            }
            case evGoFightpoint:self->npcWalking=true;movePoint(0,11779.30f,-7065.43f,24.92f);break; // EMOTE_STATE_READY2H: not shown
            case evTalkSpawn0:case evTalkSpawn1:talk(uint8_t(kSaySpawn0+(id-evTalkSpawn0)));break;
            case evSummonMorlen:
                if(auto* c=summon(kMorlen,11766.70f,-7050.57f,25.17f,5.56f,kLocalSummonCorpseTimed,5000))morlenGuid=c->guid;
                break;
            case evTalkMorlen0:case evTalkMorlen1:if(auto* c=creatureUnit(morlenGuid))talkBy(*c,uint8_t(kSayMorlen0+(id-evTalkMorlen0)));break;
            case evSpawnWave1:case evSpawnWave2:case evSpawnWave3:
                if(auto* c=creatureUnit(morlenGuid)) {
                    talkBy(*c,uint8_t(kSayMorlen1+(id-evSpawnWave1)));
                    if(id==evSpawnWave1)spawnWave(kZombie,5,5.f,4.5f,false);
                    else if(id==evSpawnWave2)spawnWave(kGhoul,3,7.f,4.0f,true);
                    else spawnWave(kRaider,3,8.f,4.0f,true);
                }
                ev.schedule(evSummonsAttack,3000);
                break;
            case evSummonsAttack: {
                const std::vector<uint64_t> list=summons;
                for(const auto s:list)if(auto* c=creatureUnit(s)) {
                    if(c->entry==kMorlen&&summons.size()!=1)continue;
                    talkBy(*c,kSayMorlen4);
                    g.npcSetUnitFlags(*c,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false); // SetImmuneToAll(false)
                    attackStart(*c,guid);
                }
                break;
            }
            case evOutro0:case evOutro1:case evOutro2:case evOutro3:
                talk(uint8_t(kSayOutro0+(id-evOutro0)));
                if(id==evOutro3)ev.schedule(evOutroKneel,6000);
                break;
            case evOutroKneel:
                if(auto* p=playerUnit(playerGuid))g.npcKillCredit(*p,kCredit); // KilledMonsterCredit
                standState(kStandKneel);
                ev.schedule(evDisappear,6000);
                break;
            case evDisappear:setVisible(false);end();break;
            case evSetFacing:setFacing(2.45f);break;
            case evBladestorm:
                if(victim()&&withinMeleeRange(victim()))doCast(victim(),kSpellBladestorm);
                ev.repeat(urand(25000,35000));break;
            case evMortalStrike:
                if(victim()&&withinMeleeRange(victim()))doCast(victim(),kSpellMortalStrike);
                ev.repeat(urand(7000,12000));break;
            case evHeroicStrike:
                if(victim()&&withinMeleeRange(victim()))doCast(victim(),kSpellHeroicStrike);
                ev.repeat(urand(5000,10000));break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// port 23340 / 23342 / 23344 / 23345 / 23346 / 23348 dragonmaw_race_npc Outland/zone_shadowmoon_valley.cpp
// the Netherwing Dragonmaw races (11064, 11067 - 11071): at the quest's accept the racer drops his quest-giver flag,
// says his start line at the character and flies his own waypoint path (2334x1, no repeat); at his path's nodes he takes
// off, starts the race (running; every 5 s the character checked: gone or beyond 100 yd - FailQuest and DespawnOnEvade),
// starts his attacks (his target creature 23356 - 23361 summoned for 10 s at a random point within 15 / 10 / 7 yd of the
// character at the character's height every 4 - 8 s for Muckjaw, 1 - 3 s for the others, 4 s after the start; the targets'
// SmartAI does the rest), finishes (his complete line, AreaExploredOrEventHappens for the character) and resets (the
// flag back, walking, idle). Skyshatter says his special line at the race's start.
// Deviations: SetDisableGravity / SetHover are not shown (the path's heights carry the flight).
struct PortDragonmawRacer : LocalCreatureAI {
    enum : uint32_t { kNpcFlagQuestGiver=2 };
    enum : uint8_t { kSayStart=0, kSayComplete=1, kSaySkyshatterSpecial=2 };
    struct Racer { uint32_t entry,quest,path,target; float radius; uint32_t repMin,repMax,takeOff,start,attacks,finish,reset; };
    static constexpr Racer kRacers[6] = {
        {23340,11064,233401,23356,15.f,4000,8000,4,7,9,35,37},
        {23342,11067,233421,23357,10.f,1000,3000,5,7,10,53,60},
        {23344,11068,233441,23358,10.f,1000,3000,6,9,12,79,89},
        {23345,11069,233451,23359,10.f,1000,3000,4,4,12,107,111},
        {23346,11070,233461,23360,10.f,1000,3000,5,9,12,166,172},
        {23348,11071,233481,23361,7.f,1000,3000,3,7,10,140,145}};
    const Racer* racer=nullptr;uint64_t playerGuid=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        for(const auto& r:kRacers)if(r.entry==entry)racer=&r;
        scheduler.cancelAll();
        g.npcSetFlags(*self,g.npcEffectiveFlags(*self)|kNpcFlagQuestGiver);
        self->npcWalking=true;
        g.npcMoveIdle(*self);
        playerGuid=0;
    }
    void questAccept(uint64_t player,uint32_t) override { // sQuestAccept
        g.npcSetFlags(*self,g.npcEffectiveFlags(*self)&~uint32_t(kNpcFlagQuestGiver));
        if(playerUnit(player)){playerGuid=player;talk(kSayStart,player);}
        if(racer)moveWaypoint(racer->path,false);
    }
    void failQuest(LocalRealmPlayer* p) {
        if(p&&racer&&std::any_of(p->quests.begin(),p->quests.end(),[&](const LocalQuestProgress& q){return q.id==racer->quest&&q.status==LocalQuestStatus::Active;}))
            g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|kLocalPendingQuestFail|racer->quest,0,1}); // Player::FailQuest
        scheduler.cancelAll();
        despawnOrUnsummon(me()); // DespawnOnEvade: gone until its respawn
        reset(); // the respawned racer's AI starts afresh (AIM_Initialize)
    }
    void startRace() {
        self->npcWalking=false;
        // ScheduleTimedEvent(5s, ..., 5s); the repeat is left out once the race failed (the reference's Repeat after
        // CancelAll re-adds it, but its despawned creature's AI is made anew at the respawn - the realm keeps this one).
        scheduler.schedule(5000,[this](LocalTaskContext& c){
            auto* p=playerUnit(playerGuid);
            if(!p||p->mapId!=self->mapId||distance2(p->x,p->y,p->z,self->x,self->y,self->z)>100.f*100.f){failQuest(p);return;}
            c.repeat(5000);
        });
    }
    void startRaceAttacks() {
        if(!playerGuid||!playerUnit(playerGuid)||!racer)return;
        scheduleTimedEvent(0,4000,[this]{
            auto* p=playerUnit(playerGuid);if(!p||!racer)return;
            // WorldObject::GetRandomPoint(the character's position, radius) at the character's height
            const float a=float(urand(0,62831))/10000.f,d=racer->radius*float(urand(0,10000))/10000.f;
            summon(racer->target,p->x+d*std::cos(a),p->y+d*std::sin(a),p->z,self->orientation,kLocalSummonTimed,10000);
        },racer->repMin,racer->repMax);
    }
    void finishRace() {
        scheduler.cancelAll();
        self->npcWalking=true;
        auto* p=playerUnit(playerGuid);if(!p||!racer)return;
        talk(kSayComplete,p->guid);
        g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|racer->quest,0,1}); // AreaExploredOrEventHappens
    }
    void movementInform(uint32_t,uint32_t id) override {
        if(!racer)return;
        if(id==racer->takeOff){} // TakeOff: SetDisableGravity(true), not shown
        if(id==racer->start) {
            startRace();
            if(entry==23348u)if(auto* p=playerUnit(playerGuid))talk(kSaySkyshatterSpecial,p->guid);
        }
        if(id==racer->attacks)startRaceAttacks();
        if(id==racer->finish)finishRace();
        if(id==racer->reset)reset();
    }
    void pathEndReached(uint32_t) override {reset();}
    void updateAI(uint32_t diff) override {scheduler.update(diff);}
};

// ---------------------------------------------------------------- 4.1549 Brewfest ram racing (Events/brewfest.cpp)
// Rental Racing Ram (43883: the MOUNTED aura of the Racing Ram 24462, 4 min; its FORCE_CAST 42146 casts Ram Level -
// Neutral 43310 and the apple trap reaction 43492), cast by the ram racing quests' SourceSpellID and by the ram masters'
// gossip (npc_brewfest_keg_reciver::sGossipSelect). The auras its scripts drive are one state per character here:
// - 43310 Ram Level - Neutral: EFFECT_0 MOD_DECREASE_SPEED -50 (set to 0 / back to -50 by the script's mode), EFFECT_1
//   the 2 s PERIODIC_DUMMY of spell_brewfest_main_ram_buff, EFFECT_2 USE_NORMAL_MOVEMENT_SPEED 3;
// - Giddyup! 42924 (the Ram Racing Reins' use, up to 11 stacks): the clicks the main tick counts and resets to 1;
// - Ram - Trot / Canter / Gallop 42992-42994 (MOD_INCREASE_MOUNTED_SPEED 25 / 100 / 185, USE_NORMAL_MOVEMENT_SPEED
//   9 / 14 / 20; each removes the other two, spell_linked_spell) with spell_brewfest_ram_fatigue's PERIODIC_DUMMY
//   (2 s / 1 s / 1 s: Ram Fatigue -2 / +1 / +5);
// - Ram Fatigue 43052 (up to 101 stacks; at 100 Exhausted Ram 43332: 15 s of MOD_DECREASE_SPEED -85, which removes the
//   three paces; its removal takes 15 fatigue off);
// - the Apple Trap 186331 (spell_brewfest_apple_trap 43450: its fatigued riders lose the fatigue).
// The speeds reach the clients as LocalRealmPlayer::brewfestRam (localBrewfestRamSpeed). Deviations: the auras show no
// buff icons (the state is not a spell aura here); the apple trap reaches a fatigued rider within its 5 yd trigger
// radius without the force reaction 43492 that makes the trap hostile to riders.
struct BrewfestRam {
    uint32_t remainingMs=240000;   // 43883's duration (SpellDuration 26)
    uint32_t mainMs=2000;          // 43310 EFFECT_1 amplitude
    uint32_t paceMs=0;             // the pace aura's EFFECT_1 amplitude left
    uint32_t exhaustedMs=0;        // 43332 (SpellDuration 8: 15 s)
    uint32_t pace=0;               // 0, 42992, 42993 or 42994
    double appliedAt=0;            // Aura::GetApplyTime of 43883 (a refresh keeps it)
    uint8_t privateLevel=0,questTick=0,giddyup=0,fatigue=0; // the AuraScript's members; the stacks (0: no aura)
    bool decrease=true;            // 43310 EFFECT_0 at -50
};
static constexpr uint32_t kBrewfestRentalRam=43883,kBrewfestTrot=42992,kBrewfestCanter=42993,kBrewfestGallop=42994,
    kBrewfestReins=33306,kBrewfestKeg=33797,kBrewfestAppleTrap=186331,kBrewfestCooldownChecker=44689,kBrewfestTokens=37829,
    kBrewfestCreditTrot=24263,kBrewfestCreditCanter=24264,kBrewfestCreditGallop=24265,kBrewfestKegCredit=24337;
std::unordered_map<uint64_t,BrewfestRam> brewfestRams;
std::unordered_map<uint64_t,double> brewfestCooldownChecks; // 44689 (18 h, AddSpellCooldown at the receiver's gossip): its start
std::vector<const LocalGameObject*> brewfestAppleTraps;bool brewfestAppleTrapsIndexed=false;
static uint8_t brewfestRamByte(const BrewfestRam& r) {
    const uint8_t pace=r.pace==kBrewfestTrot?1:r.pace==kBrewfestCanter?2:r.pace==kBrewfestGallop?3:0;
    return uint8_t(kLocalBrewfestRamActive|pace|(r.decrease?kLocalBrewfestRamDecrease:0)|(r.exhaustedMs?kLocalBrewfestRamExhausted:0));
}
/// The character rides the rental ram (Unit::GetMountID() == RACING_RAM_MODEL 22630 in the scripts).
bool brewfestRamMounted(const LocalRealmPlayer& p) const {
    return p.mountSpellId==kBrewfestRentalRam&&brewfestRams.count(p.guid)&&!p.dead;
}
/// CONDITION_AURA of the ram (43883) and of the relay race's hidden debuff (44689, 18 h) - the ram masters' gossip.
bool brewfestAuraHeld(const LocalRealmPlayer& p,uint32_t spell) const {
    if(spell==kBrewfestRentalRam)return brewfestRamMounted(p);
    if(spell==kBrewfestCooldownChecker){const auto it=brewfestCooldownChecks.find(p.guid);return it!=brewfestCooldownChecks.end()&&now-it->second<18.0*3600.0;}
    return false;
}
/// Rental Racing Ram's cast at the character (a refreshed aura keeps its script's state).
void brewfestRamStart(LocalRealmPlayer& p) {
    const auto* mount=content->spell(kBrewfestRentalRam);
    if(!mount||!mount->mountDisplayId||p.dead||p.ghost)return;
    const bool fresh=!brewfestRams.count(p.guid);
    auto& r=brewfestRams[p.guid];r.remainingMs=240000;
    if(fresh)r.appliedAt=now;
    p.mountSpellId=kBrewfestRentalRam;p.brewfestRam=brewfestRamByte(r);
    LOG_INFO("[LOCAL_BREWFEST] rental ram player=",p.guid);
}
/// spell_linked_spell's -43883 rows: the ram's removal takes the pace, the neutral level (its OnEffectRemove the
/// fatigue) and the exhaustion with it.
void brewfestRamEnd(LocalRealmPlayer& p) {
    brewfestRams.erase(p.guid);p.brewfestRam=0;
    if(p.mountSpellId==kBrewfestRentalRam)p.mountSpellId=0;
    LOG_INFO("[LOCAL_BREWFEST] rental ram ended player=",p.guid);
}
/// Spell::EffectCreateItem of the Ram Racing Crop (44262: the Ram Racing Reins 33306), up to the item's limit.
void brewfestGiveReins(LocalRealmPlayer& p) {
    const auto* item=content->item(kBrewfestReins);if(!item)return;
    if(totalItem(p,kBrewfestReins)>=std::max<uint32_t>(1,item->maxCount))return;
    if(addItem(p,*content,kBrewfestReins,1))questStatus(p,*content);
}
/// The Ram Racing Reins' use: Giddyup! (42924) adds a stack, up to 11 (only the ram's script reads it).
bool brewfestGiddyupUsed(LocalRealmPlayer& p,std::string& result) {
    if(!totalItem(p,kBrewfestReins)){result="Item is not in your inventory";return false;}
    if(p.dead){result="You are dead";return false;}
    if(auto it=brewfestRams.find(p.guid);it!=brewfestRams.end())it->second.giddyup=uint8_t(std::min(11,it->second.giddyup+1));
    result="Giddyup!";return true;
}
static void brewfestCastPace(BrewfestRam& r,uint32_t pace) {r.pace=pace;r.paceMs=pace==kBrewfestTrot?2000u:1000u;}
/// Aura::ModStackAmount of Ram Fatigue: at none left the aura goes, at most 101 stacks.
static void brewfestModFatigue(BrewfestRam& r,int32_t delta) {
    if(r.fatigue)r.fatigue=uint8_t(std::clamp<int32_t>(int32_t(r.fatigue)+delta,0,101));
}
/// spell_brewfest_ram_fatigue's HandleEffectPeriodic (the pace auras' EFFECT_1).
static void brewfestPaceTick(BrewfestRam& r) {
    const int32_t fatigue=r.pace==kBrewfestTrot?-2:r.pace==kBrewfestCanter?1:r.pace==kBrewfestGallop?5:0;
    if(r.fatigue) {
        brewfestModFatigue(r,fatigue);
        if(r.fatigue>=100){r.exhaustedMs=15000;r.pace=0;r.paceMs=0;} // Exhausted Ram; its linked rows remove the paces
    } else r.fatigue=1; // CastSpell(SPELL_RAM_FATIGUE)
}
/// spell_brewfest_main_ram_buff's HandleEffectPeriodic (43310 EFFECT_1, every 2 s).
void brewfestMainTick(LocalRealmPlayer& p,BrewfestRam& r) {
    if(!r.giddyup){r.giddyup=1;return;} // CastSpell(42924)
    if(r.exhaustedMs) {
        if(r.privateLevel&&(r.pace==kBrewfestCanter||r.pace==kBrewfestGallop)){r.pace=0;r.paceMs=0;}
        r.giddyup=1;return;
    }
    const uint32_t stack=r.giddyup;uint8_t mode=0;
    const auto credit=[&](uint32_t entry){pendingScriptCommits.push_back({p.guid,entry,0,1});}; // KilledMonsterCredit
    switch(r.privateLevel) {
        case 0:
            if(stack>1){r.questTick=0;brewfestCastPace(r,kBrewfestTrot);++r.privateLevel;mode=1;break;}
            brewfestModFatigue(r,-4); // just walking, fatigue handling
            break;
        case 1: // one click to maintain speed, more to increase
            if(stack<2){if(r.pace==kBrewfestTrot){r.pace=0;r.paceMs=0;}r.questTick=0;--r.privateLevel;mode=2;}
            else if(stack>2){r.questTick=0;brewfestCastPace(r,kBrewfestCanter);++r.privateLevel;}
            else if(r.questTick++>3)credit(kBrewfestCreditTrot);
            break;
        case 2: // two - three clicks to maintain speed, less to decrease, more to increase
            if(stack<3){brewfestCastPace(r,kBrewfestTrot);--r.privateLevel;r.questTick=0;}
            else if(stack>4){brewfestCastPace(r,kBrewfestGallop);++r.privateLevel;r.questTick=0;}
            else if(r.questTick++>3)credit(kBrewfestCreditCanter);
            break;
        case 3: // four or more clicks to maintain speed, less to decrease
            if(stack<5){brewfestCastPace(r,kBrewfestCanter);--r.privateLevel;r.questTick=0;}
            else if(r.questTick++>3)credit(kBrewfestCreditGallop);
            break;
    }
    r.giddyup=1;
    if(mode)r.decrease=mode==2; // EFFECT_0's amount 0 / -50, UpdateSpeed
}
/// The authority's tick of a rider: the ram's duration and dismount, the periodic effects, the exhaustion, the apple
/// traps. True when the state the clients see changed.
bool brewfestRamTick(LocalRealmPlayer& p,uint32_t elapsedMs) {
    const auto it=brewfestRams.find(p.guid);
    if(it==brewfestRams.end()) {
        if(p.mountSpellId==kBrewfestRentalRam||p.brewfestRam){p.mountSpellId=0;p.brewfestRam=0;return true;} // no state (a reload)
        return false;
    }
    auto& r=it->second;
    // Any dismount (RemoveAurasByType(SPELL_AURA_MOUNTED), AURA_INTERRUPT_FLAG_NOT_ABOVEWATER) or the duration's end.
    if(p.dead||p.mountSpellId!=kBrewfestRentalRam||r.remainingMs<=elapsedMs){brewfestRamEnd(p);return true;}
    r.remainingMs-=elapsedMs;
    for(uint32_t left=std::min<uint32_t>(elapsedMs,60000);left;) {
        uint32_t step=std::min(left,r.mainMs);
        if(r.pace&&r.paceMs)step=std::min(step,r.paceMs);
        if(r.exhaustedMs)step=std::min(step,r.exhaustedMs);
        left-=step;
        if(r.exhaustedMs){r.exhaustedMs-=step;if(!r.exhaustedMs)brewfestModFatigue(r,-15);} // 43332's OnEffectRemove
        if(r.pace&&r.paceMs){r.paceMs-=step;if(!r.paceMs){r.paceMs=r.pace==kBrewfestTrot?2000u:1000u;brewfestPaceTick(r);}}
        r.mainMs-=step;if(!r.mainMs){r.mainMs=2000;brewfestMainTick(p,r);}
    }
    // The Apple Trap (GAMEOBJECT_TYPE_TRAP, diameter 10): a fatigued rider in reach loses the fatigue.
    if(r.fatigue&&!p.instanceId) {
        if(!brewfestAppleTrapsIndexed){brewfestAppleTrapsIndexed=true;for(const auto& o:content->gameObjects)if(o.entry==kBrewfestAppleTrap)brewfestAppleTraps.push_back(&o);}
        // and the catalog's Apple Traps (patch_quest_catalog REALM_READ_EVENT_TRAPS: Brewfest's event spawns, which the
        // reviewed content never held - before, no trap reached a rider).
        auto traps=brewfestAppleTraps;
        for(const auto* o:content->questObjectsNear(p.mapId,p.x,p.y,5.f))if(o->entry==kBrewfestAppleTrap)traps.push_back(o);
        for(const auto* o:traps)
            if(o->mapId==p.mapId&&localEventObjectActive(*o)&&distance2(p.x,p.y,p.z,o->x,o->y,o->z)<=5.f*5.f){r.fatigue=0;break;}
    }
    const uint8_t shown=brewfestRamByte(r);
    if(shown==p.brewfestRam)return false;
    p.brewfestRam=shown;return true;
}

// ---------------------------------------------------------------- 4.1800 Midsummer ribbon pole (Events/midsummer.cpp)
// The dancers holding Ribbon Pole Periodic Visual (45406, cast by the pole's use; local_holiday.hpp): the time to its next
// 3 s tick. The aura has no duration: it ends at a tick without a Ribbon Pole Debug Target within 10 yd, or with death.
std::unordered_map<uint64_t,uint32_t> ribbonDancers;
/// P15 spell_midsummer_ribbon_pole_visual: the target of a dancer's ribbon channel - of the Ribbon Pole Debug Targets within
/// 30 yd the first that is no temporary summon (the pole-top one; the pole trap's summons stand at its foot), or none.
uint64_t ribbonPoleTopTarget(const LocalRealmPlayer& p) const {
    for(const auto& n:npcs)if(n.entry==kLocalRibbonPoleDebugTarget&&!n.dead&&n.health&&!n.npcDespawned&&!n.npcUnsummoned&&!n.npcSummonType&&
                              n.mapId==p.mapId&&n.instanceId==p.instanceId&&distance2(n.x,n.y,n.z,p.x,p.y,p.z)<=30.f*30.f)return n.guid;
    return 0;
}
/// GameObject::Use of the Ribbon Pole: CastSpell(user, 45406, true) - a new application, its periodic timer from 0.
/// P15 spell_midsummer_ribbon_pole::HandleEffectApply: the dancer casts one of the Test Ribbon Pole Channels (29705 blue /
/// 29726 red / 29727 pink, urand(0, 2)) - a triggered channel with no duration at its target
/// (spell_midsummer_ribbon_pole_visual: the pole-top Debug Target); without a target the channel finds none.
void ribbonPoleUse(LocalRealmPlayer& p) {
    ribbonDancers[p.guid]=kLocalRibbonPoleTickMs;
    static constexpr uint32_t kChannels[3]={29705u,29726u,29727u};
    const uint64_t target=ribbonPoleTopTarget(p);
    p.auraChannelSpell=target?kChannels[meleeRoll(2)]:0u;p.auraChannelTarget=target;
}
/// spell_midsummer_ribbon_pole::HandleEffectPeriodic, every 3 s. True when the character's auras changed.
bool ribbonPoleTick(LocalRealmPlayer& p,uint32_t elapsedMs) {
    // P15 the ribbon channel ends with a cast the character starts (Spell::prepare: InterruptNonMeleeSpells), its target's
    // loss, or the dance's end (HandleEffectPeriodic's RemoveAura of the three channels).
    const bool ribbon=p.auraChannelSpell==29705u||p.auraChannelSpell==29726u||p.auraChannelSpell==29727u;
    const auto endRibbon=[&]{if(ribbon){p.auraChannelSpell=0;p.auraChannelTarget=0;}};
    if(ribbon&&p.castingSpellId)endRibbon();
    if(ribbon)if(const auto* t=npc(p.auraChannelTarget);!t||t->dead||t->mapId!=p.mapId||t->instanceId!=p.instanceId)endRibbon();
    const auto it=ribbonDancers.find(p.guid);
    if(it==ribbonDancers.end()){endRibbon();return false;}
    if(p.dead||!p.health){ribbonDancers.erase(it);endRibbon();return false;} // Unit::setDeathState: RemoveAllAurasOnDeath
    bool changed=false;
    for(uint32_t left=std::min<uint32_t>(elapsedMs,60000);left;) {
        const uint32_t step=std::min(left,it->second);
        left-=step;it->second-=step;
        if(it->second)continue;
        it->second=kLocalRibbonPoleTickMs;
        // FindNearestCreature(NPC_RIBBON_POLE_DEBUG_TARGET, 10.0f): a living one, any distance up to 10 yd.
        const bool target=std::any_of(npcs.begin(),npcs.end(),[&](const LocalRealmNpc& n){
            return n.entry==kLocalRibbonPoleDebugTarget&&!n.dead&&n.health&&!n.npcDespawned&&!n.npcUnsummoned&&n.mapId==p.mapId&&
                n.instanceId==p.instanceId&&distance2(n.x,n.y,n.z,p.x,p.y,p.z)<=10.f*10.f;});
        if(!target){ribbonDancers.erase(it);endRibbon();return changed;} // SetDuration(1), RemoveAura of the channels
        const auto* dance=content->spell(kLocalRibbonDance);
        if(!dance||!dance->unsupportedReason.empty())continue;
        // target->GetAura(SPELL_RIBBON_POLE_XP): any caster's.
        const auto held=std::find_if(p.statAuras.begin(),p.statAuras.end(),[](const LocalStatAura& a){return a.spellId==kLocalRibbonDance&&a.remainingMs;});
        if(held!=p.statAuras.end()) {
            const uint32_t grown=std::min<uint32_t>(held->remainingMs+kLocalRibbonDanceStepMs,kLocalRibbonDanceCapMs);
            if(grown!=held->remainingMs){held->remainingMs=grown;changed=true;}
        } else if(localApplyItemTriggeredAura(p,*content,*dance))changed=true;
    }
    return changed;
}

// ---------------------------------------------------------------- 4.1819 the Blastenheimer 5000 Ultra Cannons (SQL chain)
// The loaded characters (local_holiday.hpp's kLocalBlastenheimerCannons): the cannon and the time left on Cannon Prep.
struct CannonLoad{const LocalBlastenheimerCannon* cannon=nullptr;uint32_t remainingMs=0;};
std::unordered_map<uint64_t,CannonLoad> cannonLoads;
/// GameObject::Use of a Blastenheimer cannon: the user casts Cannon Prep at itself - its aura (the invisible TRANSFORM, 5 s)
/// and, on hit, the linked stun (24754, 6 s) and teleport into the barrel (its spell_target_position row, the cannon's map).
/// True when the character's auras changed.
bool blastenheimerCannonUse(LocalRealmPlayer& p,const LocalGameObject& o) {
    const auto* cannon=localBlastenheimerCannon(o.entry);
    if(!cannon||!content||p.dead||!p.health||p.flight.active||p.mapId!=cannon->mapId||p.instanceId)return false;
    bool changed=false;
    if(const auto* prep=content->spell(cannon->prepSpell);prep&&prep->unsupportedReason.empty())changed|=localApplyItemTriggeredAura(p,*content,*prep);
    if(const auto* stun=content->spell(cannon->stunSpell);stun&&stun->unsupportedReason.empty())changed|=localApplyItemTriggeredAura(p,*content,*stun);
    if(p.castingSpellId)clearCast(p,LocalCastStatus::Interrupted);
    p.x=cannon->x;p.y=cannon->y;p.z=cannon->z;p.orientation=cannon->o;p.transportEntry=0;p.portalCooldown=2;++p.positionRevision;
    finishLocalTeleport(p,*content);
    cannonLoads[p.guid]={cannon,kLocalCannonPrepMs};
    LOG_INFO("[LOCAL_CANNON] loaded player=",p.guid," cannon=",o.entry);
    return true;
}
/// Cannon Prep's removal (spell_linked_spell -prep): Fire Cannon at the nearest Faire Cannon Trigger, whose SmartAI SPELLHIT
/// casts Magic Wings at the character - FEATHER_FALL and the KNOCK_BACK away from the trigger. True when the auras changed.
bool blastenheimerCannonTick(LocalRealmPlayer& p,uint32_t elapsedMs) {
    const auto it=cannonLoads.find(p.guid);
    if(it==cannonLoads.end())return false;
    if(elapsedMs<it->second.remainingMs){it->second.remainingMs-=elapsedMs;return false;}
    const auto load=it->second;cannonLoads.erase(it);
    if(p.dead||!p.health||p.instanceId||p.mapId!=load.cannon->mapId||!content)return false; // a dead caster casts nothing
    // SelectImplicitNearbyTargets (TARGET_UNIT_NEARBY_ENTRY, the conditions' entry): the faire's one Faire Cannon Trigger
    // (local_holiday.hpp: its spawn position stands in for the unplaced invisible trigger).
    bool changed=false;
    if(const auto* wings=content->spell(load.cannon->wingsSpell);wings&&wings->unsupportedReason.empty())
        changed|=localApplyItemTriggeredAura(p,*content,*wings);
    // Spell::EffectKnockBack: not while rooted; a cast in progress is interrupted; Unit::KnockbackFrom the caster's position.
    if(!(localPlayerControl(p,*content)&2u)) {
        if(p.castingSpellId)clearCast(p,LocalCastStatus::Interrupted);
        const int32_t damage=load.cannon->wingsBase+int32_t(load.cannon->wingsDie?1+meleeRoll(load.cannon->wingsDie-1):0);
        const float dx=p.x-load.cannon->triggerX,dy=p.y-load.cannon->triggerY,len=std::sqrt(dx*dx+dy*dy);
        p.knockbackCos=len>0.001f?dx/len:std::cos(p.orientation);p.knockbackSin=len>0.001f?dy/len:std::sin(p.orientation);
        p.knockbackSpeedXY=kLocalCannonWingsSpeedXY;p.knockbackSpeedZ=std::min(1000.f,float(damage)/10.f);
        ++p.knockbackSequence;if(!p.knockbackSequence)p.knockbackSequence=1;
        LOG_INFO("[LOCAL_CANNON] fired player=",p.guid," cannon=",load.cannon->object," xy=",p.knockbackSpeedXY," z=",p.knockbackSpeedZ);
    }
    return changed;
}

// ---------------------------------------------------------------- 4.1810 holiday music doodads (World/go_scripts.cpp)
// go_midsummer_music (188174) and go_pirate_day_music (190363): every 5 s while the holiday runs (the doodad stands only
// then: its game event is the holiday's), WorldObject::PlayDirectMusic - SMSG_PLAY_MUSIC to the players in the object's
// visibility range (kLocalDirectSoundRange); Midsummer's to each character by team (12319 Alliance, 12325 Horde).
// Deviation: the 5 s period runs per character, not per doodad, and only the nearest doodad plays (the client ignores a
// repeat of the track it plays: MusicManager::playMusic).
static constexpr uint32_t kLocalHolidayMusicPeriodMs=5000,kLocalMidsummerMusicAlliance=12319,kLocalMidsummerMusicHorde=12325,
    kLocalPirateDayMusic=12845;
std::unordered_map<uint64_t,uint32_t> holidayMusicTimers;
/// The object stands now: its game event (or one of its further events) runs.
bool localEventObjectActive(const LocalGameObject& o) const {
    const auto on=[&](uint32_t e){return std::find(activeWorldEvents.begin(),activeWorldEvents.end(),e)!=activeWorldEvents.end();};
    return !o.eventId||on(o.eventId)||std::any_of(o.extraEventIds.begin(),o.extraEventIds.end(),[&](uint16_t e){return on(e);});
}
void holidayMusicTick(const LocalRealmPlayer& p,uint32_t elapsedMs) {
    if(p.instanceId||!content){holidayMusicTimers.erase(p.guid);return;}
    auto& left=holidayMusicTimers.try_emplace(p.guid,0u).first->second;
    if(left>elapsedMs){left-=elapsedMs;return;}
    left=kLocalHolidayMusicPeriodMs;
    const LocalGameObject* best=nullptr;float bestD=kLocalDirectSoundRange*kLocalDirectSoundRange;
    for(const auto* o:content->questObjectsNear(p.mapId,p.x,p.y,kLocalDirectSoundRange)) {
        if(!o->musicScript||o->mapId!=p.mapId||!localEventObjectActive(*o))continue;
        const float d=distance2(p.x,p.y,p.z,o->x,o->y,o->z);if(d<=bestD){bestD=d;best=o;}
    }
    if(!best)return;
    uint32_t music=0;
    if(best->musicScript==1)music=localPlayerAlliance(p)?kLocalMidsummerMusicAlliance:kLocalMidsummerMusicHorde;
    else if(best->musicScript==2)music=kLocalPirateDayMusic;
    else if(best->musicScript==4)music=brewfestMusicTrack(*best);
    if(music)appendNpcDialogue(localGameObjectGuid(best->id),p,p.mapId,p.instanceId,std::string(),kLocalDialogueMusic,music);
}

// ---------------------------------------------------------------- 4.1863 go_brewfest_music (World/go_scripts.cpp)
// Every song's end (EVENT_BM_SELECT_MUSIC) a random track by the object's area - goblin tracks in Eversong Woods, Undercity,
// Rocktusk Farm, Durotar and Thunder Bluff, dwarf tracks at the Gates of Ironforge, in Dun Morogh, Elwynn Forest, the Exodar
// and Darnassus, either kind in Shattrath - and every 5 s PlayDirectMusic of it (holidayMusicTick above). Any other area
// selects nothing and the doodad stays silent, as in AzerothCore. The area comes from the client's map data
// (local_map_area.hpp); without it the area is unknown and the doodad stays silent as before.
struct LocalBrewfestMusicState{uint32_t track=0;double until=0;};
std::unordered_map<uint32_t,LocalBrewfestMusicState> brewfestMusicStates;
uint32_t brewfestMusicTrack(const LocalGameObject& o) {
    auto& st=brewfestMusicStates[o.id];
    if(st.track&&now<st.until)return st.track;
    static constexpr std::array<std::pair<uint32_t,uint32_t>,3> kGoblin{{{11811,68},{11814,93},{11815,28}}};
    static constexpr std::array<std::pair<uint32_t,uint32_t>,3> kDwarf{{{11810,95},{11812,155},{11813,23}}};
    st.track=0;st.until=now+1.0;
    const auto az=areaZoneAt(o.mapId,o.x,o.y,o.z);
    if(!az)return 0;
    const uint32_t area=az->area;
    const std::pair<uint32_t,uint32_t>* pick=nullptr;
    if(area==3430||area==1497||area==1296||area==14||area==1638)pick=&kGoblin[meleeRandom()%3];
    else if(area==809||area==1||area==12||area==3557||area==1657)pick=&kDwarf[meleeRandom()%3];
    else if(area==3703){const uint32_t r=meleeRandom()%6;pick=r<3?&kGoblin[r]:&kDwarf[r-3];}
    if(!pick)return 0;
    st.track=pick->first;st.until=now+double(pick->second);
    return st.track;
}

// ---------------------------------------------------------------- 4.1863 go_bells (World/go_scripts.cpp)
// When the hourly bells (game event 73) start, each bell rings the hour (1-12, the server's local time; the dwarf horn
// once) - one PlayDirectSound every 4 s from 1 s on - with a sound picked by the bell and its zone / area: the Horde bell
// tolls BELLTOLLHORDE in Tirisfal, Undercity, Hillsbrad and Duskwood, else BELLTOLLTRIBAL; the Alliance bell the dwarf horn
// in Ironforge and Dun Morogh, the night elf bell in Darnassus, Teldrassil, Ashenvale and Shattrath, the lighthouse foghorn
// at the Westfall Lighthouse and Alcaz Island, else BELLTOLLALLIANCE; Karazhan's bell its own. The zone and area come from
// the client's map data (local_map_area.hpp); unknown there, the bell stays silent as before.
// Deviations: the ring schedule starts when a character's tick first finds the bell standing with the event on (the bells
// are the event's own objects, created at its start); each character within kLocalDirectSoundRange hears the rings due
// since its last tick (only the latest one when several fell due at once).
struct LocalBellState{double start=-1;uint32_t rings=0,sound=0;bool resolved=false;};
std::unordered_map<uint32_t,LocalBellState> bellStates;
std::unordered_map<uint64_t,std::unordered_map<uint32_t,uint32_t>> bellRingsHeard; // character -> bell -> rings heard
uint32_t bellSound(const LocalGameObject& o) {
    if(o.entry==182064)return 9154; // BELLTOLLKHARAZHAN
    const auto az=areaZoneAt(o.mapId,o.x,o.y,o.z);
    if(!az)return 0;
    const uint32_t zone=az->zone,area=az->area;
    if(o.entry==175885)return (zone==85||zone==1497||zone==267||zone==10)?6595u:6675u; // HORDE / TRIBAL
    if(o.entry==176573) {
        if(zone==1537||zone==1)return 7234;                                // DWARFGNOME
        if(zone==1657||zone==141||zone==331||zone==3703)return 6674;       // NIGHTELF
        if(zone==40)return area==115?7197u:6594u;                          // the Westfall Lighthouse's foghorn
        if(zone==15)return area==2079?7197u:6594u;                         // Alcaz Island's
        return 6594;                                                       // ALLIANCE
    }
    return 0;
}
void holidayBellTick(const LocalRealmPlayer& p) {
    if(p.instanceId||!content){bellRingsHeard.erase(p.guid);return;}
    for(const auto* o:content->questObjectsNear(p.mapId,p.x,p.y,kLocalDirectSoundRange)) {
        if(o->musicScript!=3||o->mapId!=p.mapId)continue;
        auto& st=bellStates[o->id];
        if(!localEventObjectActive(*o)){st=LocalBellState{};bellRingsHeard[p.guid].erase(o->id);continue;}
        if(st.start<0||now-st.start>1800.0) {  // a new start of the hourly event
            st=LocalBellState{};st.start=now;
            const std::time_t wall=std::time(nullptr);std::tm local{};
#if defined(_WIN32)
            localtime_s(&local,&wall);
#else
            localtime_r(&wall,&local);
#endif
            st.rings=uint32_t(local.tm_hour%12);if(!st.rings)st.rings=12;
            bellRingsHeard[p.guid].erase(o->id);
        }
        if(!st.resolved){st.sound=bellSound(*o);st.resolved=st.sound!=0;if(st.sound==7234)st.rings=1;}
        if(!st.sound)continue;
        const double since=now-st.start;
        if(since<1.0)continue;
        const uint32_t due=std::min<uint32_t>(st.rings,uint32_t((since-1.0)/4.0)+1);
        auto& heard=bellRingsHeard[p.guid][o->id];
        if(heard>=due)continue;
        if(distance2(p.x,p.y,p.z,o->x,o->y,o->z)>kLocalDirectSoundRange*kLocalDirectSoundRange)continue;
        heard=due;
        appendNpcDialogue(localGameObjectGuid(o->id),p,p.mapId,p.instanceId,std::string(),kLocalDialogueSoundOnly,st.sound);
    }
}

// ---------------------------------------------------------------- 4.1814 PX-238 Winter Wondervolt TRAP (Events/winter_veil.cpp)
// GameObject::Update of an environmental trap (no owner): a living player within diameter / 2 = 4 yd -> CastSpell(player,
// 26275) and the trap's cooldown (trap.cooldown 0: 4 s); spell_winter_wondervolt_trap: a player without a transform aura
// casts 26157 / 26272 (Alliance male / female) or 26273 / 26274 (Horde) on itself - TRANSFORM, 30 min. The trap stands only
// while Winter Veil runs (its game event). Deviation: the trap's cooldown is checked as each character's tick reaches it.
static constexpr uint32_t kLocalWondervoltCooldownMs=4000;
static constexpr float kLocalWondervoltRadius=4.f;
std::unordered_map<uint32_t,double> wondervoltReadyAt; // trap object id -> the realm time its cooldown ends
bool wondervoltTick(LocalRealmPlayer& p) {
    if(p.instanceId||!content||p.dead||!p.health||p.ghost||p.vehicleGuid||p.flight.active)return false;
    for(const auto* o:content->questObjectsNear(p.mapId,p.x,p.y,kLocalWondervoltRadius)) {
        if(!o->wondervoltTrap||o->mapId!=p.mapId||!localEventObjectActive(*o)||
           distance2(p.x,p.y,p.z,o->x,o->y,o->z)>kLocalWondervoltRadius*kLocalWondervoltRadius)continue;
        auto& ready=wondervoltReadyAt.try_emplace(o->id,0.0).first->second;
        if(now<ready)continue;
        ready=now+kLocalWondervoltCooldownMs/1000.0;
        // target->HasTransformAura(): a held transform of any source.
        if(std::any_of(p.statAuras.begin(),p.statAuras.end(),[](const LocalStatAura& a){return a.remainingMs&&a.transformDisplayId;}))return false;
        const bool alliance=localPlayerAlliance(p);
        const uint32_t spell=p.gender?(alliance?26272u:26274u):(alliance?26157u:26273u);
        const auto* d=content->spell(spell);
        if(!d||!d->unsupportedReason.empty())return false;
        const bool applied=localApplyItemTriggeredAura(p,*content,*d,p.guid);
        LOG_INFO("[LOCAL_HOLIDAY] wondervolt trap=",o->id," player=",p.guid," spell=",spell," applied=",applied?1:0);
        if(applied)stats(p,*content,false);
        return applied;
    }
    return false;
}

// ---------------------------------------------------------------- 4.1814 go_flames (World/go_scripts.cpp) on a world event's fire
// go_flamesAI::UpdateAI: every 3 s, a player standing in the fire (IsInRange3d 0.3 yd; one at random) - a World Invisible
// Trigger (12999, faction 114, hostile to players) at his spot casts Flames (7897: ENVIRONMENTAL_DAMAGE 10-15 at the players
// within 2 yd, Player::EnvironmentalDamage(DAMAGE_FIRE) - no absorb or resist). Deviation: the first character the tick
// reaches stands for the random pick.
static constexpr uint32_t kLocalFlamesPeriodMs=3000;
static constexpr uint8_t kLocalEnvironmentFire=5; // DAMAGE_FIRE
std::unordered_map<uint32_t,double> flamesReadyAt; // fire object id -> the realm time of its next pick
bool flamesTick(LocalRealmPlayer& p,const std::vector<LocalRealmPlayer*>& players) {
    if(p.instanceId||!content||p.dead||!p.health||p.ghost)return false;
    for(const auto* o:content->questObjectsNear(p.mapId,p.x,p.y,1.f)) {
        if(!o->flamesScript||o->mapId!=p.mapId||!localEventObjectActive(*o)||distance2(p.x,p.y,p.z,o->x,o->y,o->z)>0.3f*0.3f)continue;
        auto& ready=flamesReadyAt.try_emplace(o->id,0.0).first->second;
        if(now<ready)continue;
        ready=now+kLocalFlamesPeriodMs/1000.0;
        const float x=p.x,y=p.y,z=p.z;const uint32_t map=p.mapId;
        // go_heat (World/go_scripts.cpp, the same AI): Heat 7902 instead of Flames - ENVIRONMENTAL_DAMAGE 20-25 as
        // DAMAGE_FIRE at the players within 3 yd (SpellRadius 15).
        const float radius=o->heatScript?3.f:2.f;const uint32_t base=o->heatScript?20u:10u;
        bool changed=false;
        for(auto* q:players)if(q&&!q->dead&&q->health&&!q->ghost&&!q->instanceId&&q->mapId==map&&distance2(x,y,z,q->x,q->y,q->z)<=radius*radius)
            if(environmentalDamage(*q,base+meleeRoll(5u),0u,players,kLocalEnvironmentFire))changed=true;
        LOG_INFO("[LOCAL_HOLIDAY] flames object=",o->id," player=",p.guid);
        return changed;
    }
    return false;
}

// port 24364 npc_brewfest_keg_thrower Events/brewfest.cpp
// port 24527 npc_brewfest_keg_thrower Events/brewfest.cpp
// a rental ram rider within 10 yd without a Portable Brewfest Keg gets one (Throw Keg 43660: CREATE_ITEM 33797 at
// the rider - Spell::EffectCreateItem here, not a creature cast). Deviation: CanBeSeen (only ram riders see the thrower)
// is not kept; everyone sees Flynn Firebrew and Bok Dropcertain.
struct PortBrewfestKegThrower : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void moveInLineOfSight(uint64_t who) override {
        auto* p=playerUnit(who);
        if(!p||!g.brewfestRamMounted(*p)||distance2(p->x,p->y,p->z,self->x,self->y,self->z)>=10.f*10.f)return;
        if(!totalItem(*p,kBrewfestKeg)&&addItem(*p,*g.content,kBrewfestKeg,1))questStatus(*p,*g.content);
    }
    void updateAI(uint32_t) override {}
};
// port 24657 SmartAI Glodrak Huntsniper <Ram Racing Apprentice> (smart_scripts 24657; the rows a hand port carries)
// P15 the Brewfest relay race's intro. Its SmartAI: OOC_LOS (0-25 yd, every 1 s) casts Brewfest - Throw Keg - DND (43714) at the
// character - spell_brewfest_relay_race_force_cast's CheckItem lets it through only when the character holds the reagent of the
// FORCE_CAST's trigger, the Portable Brewfest Keg (33797) - so the character throws the keg (43662: its reagent taken, a DUMMY
// at the nearby Glodrak); its SPELLHIT row has the character cast Assign Kill Credit (44601: KILL_CREDIT2 24337) and Increase
// Mount Duration (43755: a DUMMY nothing handles). NOT kept: the keg's flight.
struct PortRamRacingApprentice : LocalCreatureAI {
    uint32_t timerMs=1000;
    using LocalCreatureAI::LocalCreatureAI;
    void updateAI(uint32_t diff) override {
        if(timerMs>diff){timerMs-=diff;return;}
        timerMs=1000;
        auto& m=me();
        for(auto* p:players()) {
            if(!p||p->dead||!p->health||p->mapId!=m.mapId||p->instanceId!=m.instanceId||distance2(p->x,p->y,p->z,m.x,m.y,m.z)>25.f*25.f)continue;
            if(!totalItem(*p,kBrewfestKeg)||!withinLOS(p->guid))continue; // spell_brewfest_relay_race_force_cast::CheckItem
            removeItem(*p,kBrewfestKeg,1);questStatus(*p,*g.content);
            g.pendingScriptCommits.push_back({p->guid,kBrewfestKegCredit,0,1});
            LOG_INFO("[LOCAL_HOLIDAY] relay race intro keg player=",p->guid," apprentice=",m.guid);
        }
    }
};
// port 23558 npc_brewfest_keg_reciver Events/brewfest.cpp
// port 24497 npc_brewfest_keg_reciver Events/brewfest.cpp
// a rental ram rider within 10 yd with a keg: KilledMonsterCredit(24337), the keg thrown (DestroyItemCount 33797);
// in the relay race (the hidden debuff 44689 under 15 min old and the ram cast within 10 s of it) the ram's duration
// grows by 30 s and the rider gets the tokens (44501: CREATE_ITEM 37829, 2). The gossip: menus 8953 / 8973 start the
// debuff (18 h); every option but the fourth closes the menu and casts the ram and the Ram Racing Crop.
struct PortBrewfestKegReceiver : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void moveInLineOfSight(uint64_t who) override {
        auto* p=playerUnit(who);
        if(!p||!g.brewfestRamMounted(*p)||distance2(p->x,p->y,p->z,self->x,self->y,self->z)>=10.f*10.f)return;
        if(!totalItem(*p,kBrewfestKeg))return;
        g.pendingScriptCommits.push_back({p->guid,kBrewfestKegCredit,0,1});
        removeItem(*p,kBrewfestKeg,1);
        // Additional work: GetSpellCooldownDelay(44689) > 18 h - 900 s.
        const auto check=g.brewfestCooldownChecks.find(p->guid);
        if(check==g.brewfestCooldownChecks.end()||g.now-check->second>=900.0)return;
        auto ram=g.brewfestRams.find(p->guid);if(ram==g.brewfestRams.end())return;
        if(ram->second.appliedAt-check->second>10.0)return; // the ram applied later
        ram->second.remainingMs+=30000;
        addItem(*p,*g.content,kBrewfestTokens,2);questStatus(*p,*g.content);
    }
    void gossipSelect(uint64_t player,uint32_t menu,uint32_t option) override {
        auto* p=playerUnit(player);if(!p)return;
        if(menu==8953||menu==8973)g.brewfestCooldownChecks[p->guid]=g.now;
        if(option!=4) {
            g.gossipClose(*p);
            g.brewfestRamStart(*p);
            g.brewfestGiveReins(*p);
        }
    }
    void updateAI(uint32_t) override {}
};
// port 24202 npc_brewfest_bark_trigger Events/brewfest.cpp
// port 24203 npc_brewfest_bark_trigger Events/brewfest.cpp
// port 24204 npc_brewfest_bark_trigger Events/brewfest.cpp
// port 24205 npc_brewfest_bark_trigger Events/brewfest.cpp
// a rental ram rider within 10 yd with a Bark quest incomplete (Kalimdor: Drohn's Distillery 11407, else T'chali's
// Voodoo Brewery 11408; Eastern Kingdoms: the Barleybrews 11293, else the Thunderbrews 11294) whose objective for this
// bunny is still 0: KilledMonsterCredit of the bunny's entry. Deviation: the rider's Say of the bark line (Player::Say)
// is not sent - the realm has no character chat of its own.
struct PortBrewfestBarkTrigger : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void moveInLineOfSight(uint64_t who) override {
        auto* p=playerUnit(who);
        if(!p||!g.brewfestRamMounted(*p)||distance2(p->x,p->y,p->z,self->x,self->y,self->z)>=10.f*10.f)return;
        uint32_t quest=0;
        if(self->mapId==1)quest=localQuestIncomplete(*p,11407u)?11407u:localQuestIncomplete(*p,11408u)?11408u:0u;
        else if(self->mapId==0)quest=localQuestIncomplete(*p,11293u)?11293u:localQuestIncomplete(*p,11294u)?11294u:0u;
        if(!quest)return;
        const auto* q=localQuestProgress(*p,quest);
        const size_t index=entry-24202u;
        if(!q||(index<q->progress.size()&&q->progress[index]))return;
        g.pendingScriptCommits.push_back({p->guid,entry,0,1});
    }
    void updateAI(uint32_t) override {}
};

// port 29639 npc_brunnhildar_prisoner Northrend/zone_storm_peaks.cpp
// Cold Hearted (12856): a prisoner hit by the Freed Proto-Drake's Ice Lance (55046, the drake's scripted vehicle
// ability 6: local_vehicle_scenes.inc) while the drake has a free seat rides it (Free Prisoner 55048, Ride Drake 55074 at
// the caster, Shard Impact 55047); once freed, a prisoner off the drake despawns.
// Deviations: Ice Prison (54894, a DUMMY aura: the ice block), Free Prisoner's SCRIPT_EFFECT and Shard Impact (visuals) are
// not cast; Ride Drake is the creature boarding the drake's first free passenger seat directly (Impl::vehicleBoardCreature).
struct PortBrunnhildarPrisoner : LocalCreatureAI {
    enum : uint32_t { kIceLance=55046 };
    bool freed=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {freed=false;}
    void updateAI(uint32_t) override {
        if(!freed)return;
        if(!g.npcRidesVehicle(guid))despawnOrUnsummon(me());
    }
    void spellHit(uint64_t caster,uint32_t spell) override {
        if(spell!=kIceLance||freed)return;
        auto* drake=g.npc(caster);if(!drake||!drake->vehicleId||drake->dead)return;
        const int seat=g.vehicleFreePassengerSeat(*drake,players());
        if(seat<0)return; // caster->GetVehicleKit()->GetAvailableSeatCount() == 0
        g.vehicleBoardCreature(*drake,me(),uint8_t(seat));
        freed=true;
    }
};

// port 29709 npc_freed_protodrake Northrend/zone_storm_peaks.cpp
// Cold Hearted (12856): every 5 s the drake checks its area; in the Valley of Ancient Winters (4437) it says its emote
// to passenger 0 and flies its waypoint path 29709 home; 2 s after the path ends each prisoner aboard (seats 1-3) gives the
// rider KilledMonsterCredit 29734 (Kill Credit Prisoner 55144), summons a Liberated Brunnhildar (Summon Liberated 55073:
// 29734 at the prisoner) and leaves the drake; the drake's own credit (Kill Credit Drake 55143: KILL_CREDIT2 29709 at the
// master) reaches the rider, who leaves the drake.
// Deviations: the drake's area is its rider's (Unit::GetAreaId of the hull: the realm keeps the characters' areas);
// SetSpeed(MOVE_RUN, 2.0) is not kept; during the flight home the rider does not steer (the server moves a charmed
// drake on its path - here the rider's vehicle control is withheld until the path ends); the credits are given directly
// rather than through the 55144 / 55143 casts, and the Liberated Brunnhildar is summoned directly (no 55073 cast);
// a non-creature passenger in seats 1-3 stops the hand-in, as the script's early return does.
struct PortFreedProtoDrake : LocalCreatureAI {
    enum : uint32_t { kDrake=29709, kLiberated=29734, kAreaValley=4437, kTextEmote=0 };
    uint32_t checkMs=5000,homeMs=0;bool flying=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {checkMs=5000;homeMs=0;flying=false;}
    LocalRealmPlayer* passenger0() {
        for(auto* p:players())if(p&&p->vehicleGuid==guid&&p->vehicleSeat==0)return p;
        return nullptr;
    }
    void pathEndReached(uint32_t pathId) override {if(pathId==kDrake&&flying)homeMs=2000;}
    void updateAI(uint32_t diff) override {
        if(checkMs) {
            if(checkMs<=diff) {
                checkMs=0;
                auto* p=passenger0();
                const auto at=p?g.playerAreas.find(p->guid):g.playerAreas.end();
                if(p&&at!=g.playerAreas.end()&&(at->second.second==kAreaValley||at->second.first==kAreaValley)) {
                    talk(kTextEmote,p->guid);
                    p->vehicleControl=false; // the path flies the drake
                    flying=true;moveWaypoint(kDrake,false);
                } else checkMs=5000;
            } else checkMs-=diff;
        }
        if(homeMs) {
            if(homeMs<=diff) {
                homeMs=0;
                auto* p=passenger0();if(!p)return;
                for(uint8_t seat=1;seat<4;++seat) {
                    const uint64_t riderGuid=g.vehicleCreatureInSeat(guid,seat);if(!riderGuid)continue;
                    auto* prisoner=g.npc(riderGuid);if(!prisoner)continue;
                    g.npcKillCredit(*p,kLiberated);
                    const float x=prisoner->x,y=prisoner->y,z=prisoner->z,o=prisoner->orientation;
                    g.vehicleUnboardCreature(riderGuid);
                    (void)summon(kLiberated,x,y,z,o,kLocalSummonManual,0);
                }
                g.npcKillCredit(*p,kDrake);
                p->vehicleControl=true;
                g.pendingVehicleEjects.push_back(guid);
            } else homeMs-=diff;
        }
    }
};

// port 30275 npc_wild_wyrm Northrend/zone_storm_peaks.cpp
// Thrusting Hodir's Spear (13003). The Spear of Hodir boards the rider (patch_vehicle_catalog ITEM_LINKED_RIDES); the
// wyrm flies its waypoint path with the rider in seat 0 (AI_DRIVEN_VEHICLE_SCRIPTS: the rider sits, the path moves the hull).
// PassengerBoarded (SEAT_INITIAL): Grip (56689, PERIODIC_DUMMY every 2 s) at 50 stacks and Claw Swipe (60689: every 5 s the
// 1.5 s 56705); every 500 ms the 25 % health check. The bar's spells are the hull's own SpellHit (scripted vehicle ability 7):
//  - Grab On (60533, spell_grab_on): Grip +EffectValue (10) stacks;
//  - Dodge Claws (56704): a 2 s DUMMY aura on the rider;
//  - Thrust Spear / Mighty Spear Thrust (56690 / 60586): EFFECT_0 SCHOOL_DAMAGE 1000 / 9000 at the caster (the hull),
//    spell_loosen_grip -5 / -15 Grip stacks;
//  - Pry Jaws Open (56706): a 10 s DUMMY aura on the hull, 5 per stack (20 stacks);
//  - Fatal Strike (60587, spell_fatal_strike): roll_chance_i(Pry Jaws Open's amount) - Fatal Strike Damage (60881: 30000 at
//    the caster), else SAY_STRIKE_MISS.
// spell_grip: each tick takes 1 stack for the first 15 ticks, then sequence * 2 (+1 after the 7th tick of a sequence of
// 15); below 15 stacks SAY_GRIP_WARN once (again after it rose above 30); expiry (0 stacks) casts Eject Passenger 1
// (60603: the rider leaves) - then PassengerBoarded(!apply) in the active phase evades the wyrm.
// spell_claw_swipe_check: SAY_SWIPE at the aura's apply; at its removal SAY_DODGED when the rider holds Dodge Claws, else
// Claw Swipe (60776: SCHOOL_DAMAGE at the master, spell_jaws_of_death_claw_swipe_pct_damage - 8 % of its maximum health).
// Below 25 %: PHASE_MOUTH - the mouth bar (Pry Jaws Open, -, Fatal Strike, -), Low Health Trigger (60596 -> 60863: the
// rider to seat 1), Claw Swipe and Grip removed, SAY_PHASE_2, Jaws of Death (56692: every 1 s 60864 at the master, 3 % of
// its maximum health). A lethal hit: health kept at 1, PHASE_DEAD - Wyrm Kill Credit (56703: 30415 at the master), the
// auras removed, MoveFall then Eject All Passengers (50630) and KillSelf.
// Deviations: before a rider the hull does not fight (the realm's vehicle hulls keep no victim; the reference melees);
// the flight to the character and Player Mount Wyrm are not kept (the use boards at once); the boarded wyrm keeps flying
// the patrol it already flies (the reference restarts its path, MoveWaypoint(GetWaypointPath(), true)); the auras (Grip,
// Claw Swipe, Dodge Claws, Pry Jaws Open, Jaws of Death) are the port's counters, not shown on a bar; Full Heal (32432)
// at the boarding and Fly State Visual are not cast; the damage at the rider is dealt directly (npcAuraDamage, physical);
// the dead wyrm does not fall - its rider leaves and it dies at once; the mouth seat is set on the rider directly.
struct PortWildWyrm : LocalCreatureAI {
    enum : uint32_t { kGrabOn=60533, kDodgeClaws=56704, kThrustSpear=56690, kMightySpearThrust=60586, kPryJawsOpen=56706,
                      kFatalStrike=60587, kClawSwipeDamage=60776, kJawsOfDeath=60864, kKillCredit=30415, kMouthBar=0x01000000u|30275u };
    enum : uint8_t { kSaySwipe=0, kSayDodged=1, kSayPhase2=2, kSayGripWarn=3, kSayStrikeMiss=4, kSeatInitial=0, kSeatMouth=1 };
    enum Phase : uint8_t { Initial, Mouth, Dead };
    Phase phase=Initial;uint64_t rider=0;bool boarded=false,warning=false;
    int32_t grip=0;uint32_t gripTicks=0,gripMs=0,clawMs=0,clawAuraMs=0,healthMs=0,jawsMs=0,dodgeMs=0,pryMs=0,pryStacks=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        phase=Initial;rider=0;boarded=false;warning=false;grip=0;gripTicks=gripMs=clawMs=clawAuraMs=healthMs=jawsMs=dodgeMs=pryMs=pryStacks=0;
        if(self)me().vehicleBarEntry=0;
    }
    LocalRealmPlayer* riderUnit() {
        auto* p=playerUnit(rider);
        return p&&p->vehicleGuid==guid?p:nullptr;
    }
    /// EnterEvadeMode: Reset and the evade's full health.
    void evade() {
        LOG_INFO("[LOCAL_PORT] wild wyrm evade npc=",guid," rider=",rider);
        reset();me().health=me().maxHealth;
    }
    void ejectRider(){g.pendingVehicleEjects.push_back(guid);}
    void modGrip(int32_t stacks) {
        grip=std::clamp(grip+stacks,0,99);
        if(grip<15&&!warning){warning=true;talk(kSayGripWarn,rider);}
        else if(grip>30)warning=false;
        if(!grip&&phase==Initial){ejectRider();LOG_INFO("[LOCAL_PORT] wild wyrm grip lost npc=",guid);} // Eject Passenger 1
    }
    /// The hull's damage at itself (TARGET_UNIT_CASTER) through npc_wild_wyrm::DamageTaken.
    void damageSelf(uint32_t amount) {
        auto& m=me();
        if(phase==Dead||m.dead)return;
        if(amount<m.health){m.health-=amount;return;}
        m.health=1;phase=Dead;
        if(auto* p=riderUnit())g.npcKillCredit(*p,kKillCredit); // Wyrm Kill Credit 56703
        pryStacks=0;jawsMs=0;m.vehicleBarEntry=0;
        LOG_INFO("[LOCAL_PORT] wild wyrm defeated npc=",guid," rider=",rider);
        ejectRider();                                         // Eject All Passengers (50630)
        m.lootOwner=0;g.npcKillSelf(m,players());
    }
    void passengerBoarded(uint64_t who,bool apply) override {
        if(!apply||boarded)return;
        auto* p=playerUnit(who);if(!p||p->vehicleSeat!=kSeatInitial)return;
        rider=who;boarded=true;phase=Initial;
        grip=50;gripTicks=0;gripMs=2000;warning=false;      // CastCustomSpell(SPELL_GRIP, SPELLVALUE_AURA_STACK, 50)
        clawMs=5000;clawAuraMs=0;healthMs=500;              // Claw Swipe periodic, the health check
        me().vehicleBarEntry=0;
        LOG_INFO("[LOCAL_PORT] wild wyrm boarded npc=",guid," rider=",who);
    }
    void spellHit(uint64_t caster,uint32_t spell) override {
        if(!boarded||caster!=rider||phase==Dead)return;
        switch(spell) {
            case kGrabOn: if(phase==Initial)modGrip(10);break;
            case kDodgeClaws: dodgeMs=2000;break;
            case kThrustSpear: if(phase==Initial){modGrip(-5);damageSelf(1000);}break;
            case kMightySpearThrust: if(phase==Initial){modGrip(-15);damageSelf(9000);}break;
            case kPryJawsOpen: if(phase==Mouth){pryStacks=std::min<uint32_t>(pryStacks+1,20);pryMs=10000;}break;
            case kFatalStrike:
                if(phase!=Mouth)break;
                if(urand(1,100)<=std::min<uint32_t>(pryStacks*5u,100u)){LOG_INFO("[LOCAL_PORT] wild wyrm fatal strike npc=",guid);damageSelf(30000);}
                else talk(kSayStrikeMiss,rider);
                break;
            default: break;
        }
    }
    void damageTaken(uint64_t,uint32_t& damage) override {
        if(damage>=me().health)damage=me().health?me().health-1:0;
    }
    static bool tick(uint32_t& ms,uint32_t diff){if(!ms)return false;if(ms<=diff){ms=0;return true;}ms-=diff;return false;}
    void updateAI(uint32_t diff) override {
        if(!boarded)return;
        auto* p=riderUnit();
        if(!p||(phase==Initial&&p->vehicleSeat!=kSeatInitial)||(phase==Mouth&&p->vehicleSeat!=kSeatMouth)){if(phase!=Dead)evade();return;}
        if(dodgeMs)dodgeMs-=std::min(dodgeMs,diff);
        if(pryMs&&tick(pryMs,diff))pryStacks=0;
        if(phase==Initial) {
            if(tick(gripMs,diff)) {
                ++gripTicks;
                const uint32_t period=(gripTicks-1)%15+1,sequence=(gripTicks-1)/15;
                const int32_t lose=sequence==0?1:int32_t(sequence*2+(period>7?1:0));
                modGrip(-lose);
                if(!grip)return;
                gripMs=2000;
            }
            if(tick(clawMs,diff)){clawAuraMs=1500;talk(kSaySwipe,rider);clawMs=5000;}
            if(tick(clawAuraMs,diff)) {
                if(dodgeMs)talk(kSayDodged,rider);
                else if(auto* r=riderUnit())g.npcAuraDamage(me(),*r,kClawSwipeDamage,1,std::max(1u,uint32_t(uint64_t(r->maxHealth)*8u/100u)),players(),false,false); /* Solo-Balance: a kill or a share of health, never scaled */
            }
            if(tick(healthMs,diff)) {
                if(healthBelowPct(25)) {
                    phase=Mouth;clawMs=clawAuraMs=0;grip=0;
                    me().vehicleBarEntry=kMouthBar;                   // InitSpellsForPhase
                    talk(kSayPhase2,rider);
                    if(auto* r=riderUnit()){r->vehicleSeat=kSeatMouth;r->vehicleControl=false;++r->positionRevision;} // 60863: seat 1
                    jawsMs=1000;pryStacks=0;
                    LOG_INFO("[LOCAL_PORT] wild wyrm mouth phase npc=",guid);
                } else healthMs=500;
            }
        } else if(phase==Mouth&&tick(jawsMs,diff)) {
            if(auto* r=riderUnit())g.npcAuraDamage(me(),*r,kJawsOfDeath,1,std::max(1u,uint32_t(uint64_t(r->maxHealth)*3u/100u)),players(),false,false); /* Solo-Balance: a kill or a share of health, never scaled */
            jawsMs=1000;
        }
    }
};

// port 29173 npc_highlord_darion_mograine EasternKingdoms/zone_the_scarlet_enclave.cpp
// The Light of Dawn (12801), the Battle for Light's Hope: Highlord Darion Mograine's gossip (menu 9795, option 0 while
// the character's 12801 is incomplete and no battle runs) starts the five-minute countdown (his lines at 0 / 240 / 300 s, the
// npc flags gone at 300 s); at 308 - 324 s his scourge (creature_summon_groups 0 - 4: Volatile Ghouls 29219, Warriors of the
// Frozen Wastes 29206) and his line, at 335 s their ACTION_PLAY_EMOTE, at 337.5 s everybody to the two home points, at 345 s
// the defenders (group 5: 31 Defenders of the Light 29174 and Korfax ... Rimblat 29176 - 29182) and he can be fought. Every
// summon that dies in the fight comes back 3 s later at its place (DelayedSummonEvent, corpse 3 s), the scourge count from
// 10000 and the defender count from 300 go down; at 200 defenders left Tirion Fordring (29175) comes (his line 4 s later, his
// path 291750 14 s later), the defenders and the scourge despawn 10 / 20 s on, Orbaz Bloodbane (29204) flees, everybody stops
// fighting, ACTION_POSITION_NPCS, four passive defenders; Koltira, Thassarian and he walk to the chapel (point 2). There the
// outro: his kneel and lines, Tirion's lines, Highlord Alexandros Mograine's ghost (29227) and Darion's ghost (29228), the Lich
// King (29183) who takes Alexandros, Mograine's charge and the rebuke, the Lich King's lines, the defenders sent at him and
// slain at his Apocalypse, the Ashbringer to Tirion, the Lich King gone, Tirion's lines; 63 s after Tirion's last opening
// line every living character within 100 yd gets The Light of Dawn (53606: KILL_CREDIT2 29245) and his flags come back;
// 150 s on everybody despawns (he respawns). His combat in the fight: Anti-Magic Zone, Death Strike, Death Embrace, Unholy
// Blight, his damage buff with its line.
// Deviations: the world state counters (BATTLE_FOR_LIGHTS_HOPE_*) are not sent; the summons do not seek each other by sight
// (no creature-on-creature MoveInLineOfSight here) - every second each summon without a victim is set on the nearest enemy
// summon within 40 yd (scourge against the defenders), and he on the nearest defender; JustSummoned's charge of the summon's
// nearby creature is not kept; the camera shakes, The Might of Mograine, The Light of Dawn's flight aura, Alexandros' spawn
// visual, Icebound Visage, both Soul Feasts, Mograine's charge (the reference's near teleport is kept), Rebuke, Apocalypse
// (the defenders are killed at its time as the reference does), the Ashbringer spells, Tirion's charge, the exit visual, Lay
// on Hands, the emote states, the equipment swaps, the laugh's sound and the Holy Lightning / Light of Dawn objects are not
// shown; MoveCharge is a run to the point; his damage buff (53645) has spell effects the creature spell runtime does not carry
// - unregistered, its cast is refused (its line is said).
struct PortDarionMograineLightOfDawn : LocalCreatureAI {
    enum : uint32_t { kQuest=12801, kCredit=29245, kMenu=9795,
                      kDefender=29174, kRimblat=29182, kAbomination=29186, kGhoul=29219, kWarrior=29206, kBehemoth=29190,
                      kKoltira=29199, kOrbaz=29204, kThassarian=29200, kTirion=29175, kAlexandros=29227, kDarionGhost=29228, kLichKing=29183,
                      kTirionPath=291750, kSpellAntiMagicZone=52893, kSpellDeathStrike=53639, kSpellDeathEmbrace=53635,
                      kSpellUnholyBlight=53640, kSpellModDamage=53645, kNpcFlagGossip=1, kNpcFlagQuestGiver=2,
                      kActionPlayEmote=1, kActionPositionNpcs=2, kDefendersTotal=300, kScourgeTotal=10000 };
    enum : uint8_t { kStateNone=0, kStateFight=1, kStateOutro=2, kStandStand=0, kStandDead=7, kStandKneel=8 };
    enum : uint32_t { evCount1=1, evCount14=14, evAntiMagicZone, evDeathStrike, evDeathEmbrace, evUnholyBlight, evModDamage,
                      evFinish1, evFinish2, evFinish3, evFinish4, evFinish5, evOutro1, evOutro61=evOutro1+60 };
    enum : uint32_t { sideTirionTalk=1, sideTirionPath, sideEngage };
    static constexpr float kPos[16][4] = {{2304.2f,-5290.7f,82.01f,4.56f},{2253.5f,-5310.6f,82.17f,5.28f},{2169.1f,-5227.1f,82.59f,5.7f},
        {2289.259f,-5280.355f,86.112f,4.41f},{2273.289f,-5273.675f,86.701f,5.01f},{2280.81f,-5284.09f,86.608f,4.76f},
        {2165.711f,-5266.1235f,95.5025f,0.13962634f},{2281.198f,-5257.397f,80.224f,4.66f},{2281.156f,-5259.934f,80.647f,0.f},
        {2281.294f,-5281.895f,82.445f,1.35f},{2281.093f,-5263.013f,81.125f,0.f},{2283.896f,-5287.914f,83.066f,1.55f},
        {2280.304f,-5257.205f,80.09781f,4.6251f},{2280.687f,-5262.276f,81.082634f,0.f},{2264.27f,-5267.29f,80.16f,0.f},{2270.99f,-5278.00f,81.89f,0.f}};
    static constexpr float kFightPos[10][3] = {{2279.68f,-5256.75f,79.79f},{2280.40f,-5276.56f,82.11f},{2256.43f,-5281.3f,82.29f},
        {2251.87f,-5304.08f,82.17f},{2244.88f,-5256.03f,74.88f},{2294.29f,-5281.35f,81.91f},{2314.2f,-5268.1f,82.43f},
        {2289.72f,-5299.65f,83.49f},{2274.02f,-5303.58f,85.05f},{2258.42f,-5307.72f,81.98f}};
    struct Respawn { uint32_t entry; float x,y,z,o; uint64_t dueMs; };
    LocalBossEventMap side; std::vector<uint64_t> summons; std::vector<Respawn> respawns;
    uint64_t clockMs=0; uint32_t startTimeRemaining=0, defendersRemaining=0, scourgeRemaining=0; uint8_t battleStarted=kStateNone; bool resetExecuted=false;
    using LocalCreatureAI::LocalCreatureAI;
    static void standStateOf(LocalRealmNpc& m,uint8_t state) { // Unit::SetStandState
        if(!m.npcBytes1Set){const auto* addon=localCreatureAddon(m.spawnId,m.entry);m.npcBytes1=addon?addon->standState:0u;m.npcBytes1Set=true;}
        m.npcBytes1=(m.npcBytes1&~0xFFu)|state;
    }
    void immuneToAll(LocalRealmNpc& m,bool on){g.npcSetUnitFlags(m,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,on);}
    void combatStop(LocalRealmNpc& m){g.npcCancelChannelOrCast(m);m.targetGuid=0;m.threat={};m.smartCombatStopped=true;} // CombatStop(true) + ClearAllThreat
    LocalRealmNpc* fromSummons(uint32_t entry_){for(const auto s:summons)if(auto* c=creatureUnit(s);c&&c->entry==entry_&&!c->dead)return c;return nullptr;}
    void despawnEntry(uint32_t entry_){const auto list=summons;for(const auto s:list)if(auto* c=creatureUnit(s);c&&c->entry==entry_)despawnOrUnsummon(*c);}
    void despawnAll(){const auto list=summons;for(const auto s:list)if(auto* c=creatureUnit(s))despawnOrUnsummon(*c);summons.clear();respawns.clear();}
    void summonsAction(uint32_t action){const auto list=summons;for(const auto s:list)if(auto* c=creatureUnit(s);c&&!c->dead)
        g.smartFireEvents(*c,kLocalSmartEventActionDone,0,players(),action,0,0);} // SummonList::DoAction (their SmartAI's ACTION_DONE)
    static bool scourge(uint32_t entry_){return entry_>=kAbomination;}
    void talkOfEntry(uint32_t entry_,uint8_t group){if(auto* c=fromSummons(entry_))talkBy(*c,group);}
    void reset() override {
        if(resetExecuted)return;
        resetExecuted=true;
        justRespawned();
    }
    void justRespawned() {
        events.reset();side.reset();despawnAll();
        immuneToAll(*self,true);
        setNpcFlags(kNpcFlagGossip|kNpcFlagQuestGiver);
        standStateOf(*self,kStandStand);setVisible(true);self->npcWalking=false;
        battleStarted=kStateNone;startTimeRemaining=0;defendersRemaining=0;scourgeRemaining=0;
        summonCreatureGroup(30);
    }
    bool soldiersEnabled() const {return !self->dead&&(startTimeRemaining||battleStarted);} // WORLD_STATE_..._SOLDIERS_ENABLE
    bool gossipHello(uint64_t player) override {
        auto* p=playerUnit(player);if(!p)return true;
        uint32_t text=0;
        if(const auto* menu=g.gossipMenu(kMenu);menu&&!menu->texts.empty())text=menu->texts.front().textId;
        const bool incomplete=std::any_of(p->quests.begin(),p->quests.end(),[](const LocalQuestProgress& q){return q.id==kQuest&&q.status==LocalQuestStatus::Active;});
        if(incomplete&&!soldiersEnabled())sendGossipPage(*p,kMenu,{0},text,true);
        else sendGossipPage(*p,kMenu,{},text,true);
        return true;
    }
    void gossipSelect(uint64_t player,uint32_t,uint32_t) override {
        if(auto* p=playerUnit(player))g.gossipClose(*p);
        doAction(1); // ACTION_START_EVENT
    }
    void doAction(int32_t action) override {
        if(action!=1||startTimeRemaining||!events.empty())return;
        talk(0);
        startTimeRemaining=5;defendersRemaining=kDefendersTotal;scourgeRemaining=kScourgeTotal;
        events.reset();
        static constexpr uint32_t kAt[14]={60000,120000,180000,240000,300000,308000,312000,316000,320000,324000,332000,335000,337500,345000};
        for(uint32_t i=0;i<14;++i)events.schedule(evCount1+i,kAt[i]);
    }
    void justSummoned(LocalRealmNpc& cr) override {
        summons.push_back(cr.guid);
        if(engaged()&&cr.entry!=kTirion&&battleStarted==kStateFight) {
            const auto& p=kFightPos[urand(0,9)];
            cr.npcWalking=false;g.npcMovePoint(cr,0,p[0],p[1],p[2]); // MoveCharge
        }
        if(battleStarted==kStateOutro&&cr.entry==kDefender){cr.npcReactState=0;immuneToAll(cr,true);} // REACT_PASSIVE, SetImmuneToAll
    }
    void summonedCreatureDespawn(LocalRealmNpc& s) override {std::erase(summons,s.guid);}
    void summonedCreatureDies(LocalRealmNpc& c,uint64_t) override {
        if(battleStarted!=kStateFight)return;
        respawns.push_back({c.entry,c.x,c.y,c.z,c.orientation,clockMs+3000}); // DelayedSummonEvent (3 s)
        if(scourge(c.entry)){if(scourgeRemaining)--scourgeRemaining;}
        else {
            if(defendersRemaining)--defendersRemaining;
            if(defendersRemaining==200)finishFight();
        }
    }
    void justDied(uint64_t) override {despawnAll();}
    void finishFight() {
        if(!summon(kTirion,kPos[6][0],kPos[6][1],kPos[6][2],kPos[6][3],kLocalSummonTimedOrCorpse,600000))return;
        side.schedule(sideTirionTalk,4000);side.schedule(sideTirionPath,14000);
        events.reset();
        events.schedule(evFinish1,10000);events.schedule(evFinish2,20000);events.schedule(evFinish3,22000);
        events.schedule(evFinish4,23000);events.schedule(evFinish5,24000);
    }
    void justEngagedWith(uint64_t) override {
        if(battleStarted!=kStateFight)return;
        events.reschedule(evAntiMagicZone,15000);events.reschedule(evDeathStrike,8000);events.reschedule(evDeathEmbrace,5000);
        events.reschedule(evUnholyBlight,10000);events.reschedule(evModDamage,500);
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||id!=2)return;
        talk(72); // EMOTE_LIGHT_OF_DAWN05 (The Light of Dawn's aura: not shown)
        scheduleChain(evOutro1,{2000,19000,38000,50000,62000,68000,71000,72000,74000,77000,79000,82000,85000,92000,98000,105000,120000,131000,158000});
    }
    void walkChapel(LocalRealmNpc& m,const float* pos){m.npcWalking=true;m.homeX=m.x;m.homeY=m.y;m.homeZ=m.z;g.npcMovePoint(m,2,pos[0],pos[1],pos[2]);}
    void engageTick() { // the summons set on each other (creature-on-creature line of sight is not reproduced here)
        std::vector<LocalRealmNpc*> live;
        for(const auto s:summons)if(auto* c=creatureUnit(s);c&&!c->dead&&c->entry!=kTirion)live.push_back(c);
        const auto nearestEnemy=[&](const LocalRealmNpc& m,bool wantScourge)->LocalRealmNpc* {
            LocalRealmNpc* best=nullptr;float bestD=40.f*40.f;
            for(auto* o:live)if(o!=&m&&scourge(o->entry)==wantScourge){const float d=distance2(o->x,o->y,o->z,m.x,m.y,m.z);if(d<bestD){bestD=d;best=o;}}
            return best;};
        for(auto* c:live)if(!c->targetGuid)if(auto* e=nearestEnemy(*c,!scourge(c->entry)))g.npcAttackCreature(*c,*e,players());
        if(!self->targetGuid)if(auto* e=nearestEnemy(*self,false))g.npcAttackCreature(*self,*e,players());
    }
    void sideUpdate(uint32_t diff) {
        clockMs+=diff;
        for(size_t i=0;i<respawns.size();) {
            if(respawns[i].dueMs<=clockMs) {
                const auto r=respawns[i];respawns.erase(respawns.begin()+std::ptrdiff_t(i));
                if(battleStarted==kStateFight)summon(r.entry,r.x,r.y,r.z,r.o,kLocalSummonCorpseTimed,3000);
            } else ++i;
        }
        side.update(diff);
        while(const uint32_t id=side.execute()) {
            switch(id) {
                case sideTirionTalk:talkOfEntry(kTirion,24);break; // SAY_LIGHT_OF_DAWN25
                case sideTirionPath:if(auto* t=fromSummons(kTirion))g.npcPatrolStart(*t,kTirionPath,false,0);break;
                case sideEngage:if(battleStarted==kStateFight){engageTick();side.repeat(1000);}break;
                default:break;
            }
        }
    }
    void scheduleChain(uint32_t first,std::initializer_list<uint32_t> at){events.reset();uint32_t i=0;for(const auto t:at)events.schedule(first+i++,t);}
    void updateAI(uint32_t diff) override {
        sideUpdate(diff);
        events.update(diff);
        const uint32_t id=events.execute();
        switch(id) {
            case 0:break;
            case evCount1:case evCount1+1:case evCount1+2:startTimeRemaining=4-(id-evCount1);break; // the countdown's minutes
            case evCount1+3:talk(1);startTimeRemaining=1;break;
            case evCount1+4:
                battleStarted=kStateFight;setNpcFlags(0);talk(3);startTimeRemaining=0; // "Wrong order in DB!"
                side.schedule(sideEngage,1000);
                break;
            case evCount1+5:case evCount1+6:case evCount1+7:case evCount1+8:case evCount1+9:
                if(id==evCount1+5)talk(4); // the camera shakes: not shown
                summonCreatureGroup(id-(evCount1+5));
                break;
            case evCount1+10:talk(5);break;
            case evCount1+11:summonsAction(kActionPlayEmote);break;
            case evCount1+12: {
                uint8_t first=1;
                const auto list=summons;
                for(const auto s:list)if(auto* c=creatureUnit(s)) {
                    const auto& p=kPos[first];c->homeX=p[0];c->homeY=p[1];c->homeZ=p[2];g.npcMovePoint(*c,1,p[0],p[1],p[2]);
                    first=first==0?1:0;
                }
                const auto& p=kPos[first];self->homeX=p[0];self->homeY=p[1];self->homeZ=p[2];self->npcWalking=false;movePoint(1,p[0],p[1],p[2]);
                break; // The Might of Mograine: not shown
            }
            case evCount14:immuneToAll(*self,false);summonCreatureGroup(5);return;
            case evFinish1:despawnEntry(kDefender);battleStarted=kStateOutro;break;
            case evFinish2: {
                for(const uint32_t e:{uint32_t(kAbomination),uint32_t(kGhoul),uint32_t(kWarrior),uint32_t(kBehemoth),uint32_t(kDefender)})despawnEntry(e);
                if(auto* orbaz=fromSummons(kOrbaz)) {
                    orbaz->npcReactState=0;talkBy(*orbaz,71);g.npcMovePoint(*orbaz,2,kPos[2][0],kPos[2][1],kPos[2][2]);
                    orbaz->npcDespawnPending=true;orbaz->npcDespawnDelayMs=7000;
                }
                const auto list=summons;
                for(const auto s:list)if(auto* c=creatureUnit(s);c&&!c->dead) {
                    combatStop(*c);g.npcSetUnitFlags(*c,kLocalUnitFlagNonAttackable,true);immuneToAll(*c,true);c->npcReactState=0;
                    if(c->entry!=kOrbaz)g.npcStopMoving(*c);
                }
                combatStop(*self);immuneToAll(*self,true);setReactState(0);stopMoving();
                summonsAction(kActionPositionNpcs); // the main stars (their SmartAI's ACTION_DONE 2)
                summon(kDefender,2276.66f,-5273.60f,81.86f,5.14f,kLocalSummonCorpse,0);summon(kDefender,2272.11f,-5279.08f,82.01f,5.69f,kLocalSummonCorpse,0);
                summon(kDefender,2285.11f,-5276.73f,82.08f,4.23f,kLocalSummonCorpse,0);summon(kDefender,2290.06f,-5286.41f,82.51f,3.16f,kLocalSummonCorpse,0);
                break;
            }
            case evFinish3:if(auto* k=fromSummons(kKoltira))walkChapel(*k,kPos[3]);break; // The Light of Dawn's aura: not shown
            case evFinish4:if(auto* t=fromSummons(kThassarian))walkChapel(*t,kPos[4]);break;
            case evFinish5:walkChapel(*self,kPos[5]);removeAllAuras();talkOfEntry(kTirion,25);break;
            default:outro(id);break;
        }
        if(battleStarted!=kStateFight)return;
        if(!updateVictim())return;
        switch(id) {
            case evAntiMagicZone:doCastSelf(kSpellAntiMagicZone);events.reschedule(id,urand(30000,45000));break;
            case evDeathStrike:doCastVictim(kSpellDeathStrike);events.reschedule(id,urand(5000,35000));break;
            case evDeathEmbrace:doCastVictim(kSpellDeathEmbrace);events.reschedule(id,urand(45000,60000));break;
            case evUnholyBlight:doCastSelf(kSpellUnholyBlight);events.reschedule(id,60000);break;
            case evModDamage:doCastSelf(kSpellModDamage);talk(8);events.reschedule(id,urand(15000,25000));break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
    void outro(uint32_t id) {
        if(id<evOutro1||id>evOutro61)return;
        const uint32_t scene=id-evOutro1+1; // EVENT_OUTRO_SCENE_n
        auto* tirion=fromSummons(kTirion);auto* alex=fromSummons(kAlexandros);auto* darion=fromSummons(kDarionGhost);auto* lk=fromSummons(kLichKing);
        switch(scene) {
            case 1:standStateOf(*self,kStandKneel);setFacing(4.8f);talk(26);break;
            case 2:if(tirion)talkBy(*tirion,27);break;
            case 3:if(tirion)talkBy(*tirion,28);break;
            case 4:if(tirion)talkBy(*tirion,29);break;
            case 5:standStateOf(*self,kStandStand);talk(30);break;
            case 6:if(auto* a=summon(kAlexandros,kPos[7][0],kPos[7][1],kPos[7][2],kPos[7][3],kLocalSummonTimedOrCorpse,300000)) {
                       g.npcSetUnitFlags(*a,kLocalUnitFlagNotSelectable,true);g.npcMovePoint(*a,0,kPos[8][0],kPos[8][1],kPos[8][2]);
                   }
                   break;
            case 7:if(alex){g.npcSetUnitFlags(*alex,kLocalUnitFlagNotSelectable,false);talkBy(*alex,31);setFacing(angleTo(alex->guid));}break;
            case 8:talk(32);break;
            case 9:standStateOf(*self,kStandKneel);talk(33);break;
            case 10:if(auto* d=summon(kDarionGhost,kPos[9][0],kPos[9][1],kPos[9][2],kPos[9][3],kLocalSummonTimedOrCorpse,300000)){talkBy(*d,34);d->npcWalking=false;}break;
            case 11:if(darion)g.npcMovePoint(*darion,0,kPos[10][0],kPos[10][1],kPos[10][2]);break;
            case 12:if(darion)talkBy(*darion,75);break; // EMOTE_LIGHT_OF_DAWN08
            case 13:if(darion)talkBy(*darion,35);break;
            case 14:if(alex)talkBy(*alex,36);break;
            case 15:if(darion)talkBy(*darion,37);break;
            case 16:if(alex)talkBy(*alex,38);if(tirion)g.npcMovePoint(*tirion,0,kPos[11][0],kPos[11][1],kPos[11][2]);break;
            case 17:if(darion)talkBy(*darion,39);break;
            case 18:if(alex)talkBy(*alex,40);if(darion){darion->npcDespawnPending=true;darion->npcDespawnDelayMs=3000;}break;
            case 19:if(alex)talkBy(*alex,41);
                    scheduleChain(evOutro1+19,{4000,4500,7000,9000,14000,21200,22500,24000,28000,34000,36000,51000,68000,73000,76000,77000,81000});break;
            case 20:if(auto* l=summon(kLichKing,kPos[12][0],kPos[12][1],kPos[12][2],kPos[12][3],kLocalSummonTimedOrCorpse,300000))talkBy(*l,42);break;
            case 21:break; // Icebound Visage: not shown
            case 22:if(lk)talkBy(*lk,44);if(alex)g.npcClearBuffs(*alex);break; // Soul Feast at Alexandros: not shown
            case 23:if(alex){alex->npcHidden=true;alex->npcDespawnPending=true;alex->npcDespawnDelayMs=5000;}break;
            case 24:standStateOf(*self,kStandStand);talk(43);break;
            case 25:if(lk)g.npcMovePoint(*lk,0,kPos[13][0],kPos[13][1],kPos[13][2]);break;
            case 26:break; // Mograine's charge: the near teleport below stands for it
            case 27:if(lk){talkBy(*lk,45);nearTeleportTo(2279.7493f,-5258.1f,80.065f,4.3419204f);}break; // Rebuke: not shown
            case 28:standStateOf(*self,kStandKneel);if(tirion){talkBy(*tirion,46);if(lk)tirion->orientation=std::atan2(lk->y-tirion->y,lk->x-tirion->x);}break;
            case 29:break; // the laugh and its sound: not shown
            case 30:if(lk)talkBy(*lk,47);break;
            case 31:if(lk)talkBy(*lk,48);break;
            case 32:
                if(lk) {
                    if(tirion)talkBy(*tirion,79); // EMOTE_LIGHT_OF_DAWN12 (Soul Feast at Tirion: not shown)
                    const auto list=summons;
                    for(const auto s:list)if(auto* c=creatureUnit(s);c&&!c->dead&&c->entry<=kRimblat&&c->entry!=kTirion) {
                        const float o=std::atan2(c->y-lk->y,c->x-lk->x);
                        g.npcSetUnitFlags(*c,kLocalUnitFlagNonAttackable,false);
                        g.npcMovePoint(*c,3,lk->x+2.f*std::cos(o),lk->y+2.f*std::sin(o),lk->z);
                        c->npcSummonType=kLocalSummonManual; // SetTempSummonType(TEMPSUMMON_MANUAL_DESPAWN)
                    }
                }
                break;
            case 33:if(lk)talkBy(*lk,50);break; // Apocalypse: not shown
            case 34: {
                const auto list=summons;
                for(const auto s:list)if(auto* c=creatureUnit(s);c&&!c->dead&&c->entry<=kRimblat&&c->entry!=kTirion)g.npcKillSelf(*c,players());
                break;
            }
            case 35:talk(51);break;
            case 36:standStateOf(*self,kStandStand);talk(52);if(tirion)setFacing(angleTo(tirion->guid));
                    scheduleChain(evOutro1+36,{1000,5000,7000,9000,13000,16000,17000,19000,25000,32000,42000,52000,54000,58000,65000,70000,84000});break;
            case 37:break; // the Ashbringer thrown: not shown
            case 38:if(tirion)g.npcClearBuffs(*tirion);standStateOf(*self,kStandDead);break; // Rebirth of the Ashbringer, the Light of Dawn object: not shown
            case 39:if(tirion)g.npcClearBuffs(*tirion);break;
            case 40:if(tirion)talkBy(*tirion,53);break;
            case 41:if(lk)talkBy(*lk,54);break;
            case 42:if(tirion)talkBy(*tirion,55);break;
            case 43:if(tirion)immuneToAll(*tirion,true);break; // Tirion's charge, EMOTE_STATE_READY2H: not shown
            case 44:if(lk)talkBy(*lk,56);break;
            case 45:if(lk)talkBy(*lk,57);break;
            case 46:if(lk)talkBy(*lk,58);break;
            case 47:
                if(lk){lk->npcDespawnPending=true;lk->npcDespawnDelayMs=1500;} // the exit visual: not shown
                if(tirion) {
                    const float o=std::atan2(tirion->y-self->y,tirion->x-self->x);
                    g.npcMovePoint(*tirion,4,self->x+2.f*std::cos(o),self->y+2.f*std::sin(o),self->z);
                    tirion->npcFactionOverride=35; // FACTION_FRIENDLY
                }
                break;
            case 48:standStateOf(*self,kStandKneel);break; // Lay on Hands: not shown
            case 49:if(tirion){talkBy(*tirion,59);tirion->npcWalking=true;}break;
            case 50:if(tirion)g.npcMovePoint(*tirion,4,kPos[14][0],kPos[14][1],kPos[14][2]);break;
            case 51:if(tirion)g.npcMovePoint(*tirion,4,kPos[15][0],kPos[15][1],kPos[15][2]);break;
            case 52:if(tirion){tirion->orientation=std::atan2(self->y-tirion->y,self->x-tirion->x);talkBy(*tirion,60);}break;
            case 53:if(tirion)talkBy(*tirion,61);
                    scheduleChain(evOutro1+53,{6000,14000,27000,37000,44000,50000,63000,150000});break;
            case 54:if(tirion)talkBy(*tirion,62);break;
            case 55:if(tirion)talkBy(*tirion,63);break;
            case 56:if(tirion)talkBy(*tirion,64);break;
            case 57:if(tirion)talkBy(*tirion,65);break;
            case 58:if(tirion)talkBy(*tirion,66);break;
            case 59:talk(67);standStateOf(*self,kStandStand);break;
            case 60: // every living character within 100 yd: The Light of Dawn (53606, KILL_CREDIT2 29245 at the caster)
                for(auto* p:players())if(p&&!p->dead&&!p->ghost&&p->mapId==self->mapId&&p->instanceId==self->instanceId&&
                    distance2(p->x,p->y,p->z,self->x,self->y,self->z)<=100.f*100.f)g.npcKillCredit(*p,kCredit);
                setNpcFlags(kNpcFlagGossip|kNpcFlagQuestGiver);
                break;
            case 61:despawnAll();events.reset();resetExecuted=false;despawnOrUnsummon(*self);break;
            default:break;
        }
    }
};

// port 32239 npc_tirions_gambit_tirion Northrend/zone_icecrown.cpp
// Tirion's Gambit (13364 / 13403): Highlord Tirion Fordring's gossip option (menu 10200; its conditions: the cultist
// disguise 61131 worn and 13364 or 13403 taken) starts his escort along his script_waypoint path, walking, his line, the
// Disguised Crusaders (32241) within 15 yd following him. At point 6 Invoker Basaleph (32272) and his line; at 15 the
// crusaders to their places; at 17 the pause and 7 s later the scene: three Chosen Zealots (32175) walking in, kneeling, the
// Frozen Heart, the zealots back out, the Lich King (32184) walking in, the dialogue (his lines and the Lich King's), the
// escort on to 19, the pause and the rest of the dialogue, the heart smashed (Tirion "dead"), the Lich King kneeling, a
// crusader's line, the zealots spreading out, his summon group 1 (the Ebon Blade: Highlord Darion Mograine 32312, Koltira
// 32311, Thassarian 32310, three Ebon Knights 32309) 3 s later, 3.7 s on everybody fights (the zealots at Mograine).
// Mograine's SmartAI (out of combat 3.6 s) gives him SetData(1, 1): 10 s later the Ebon Blade back to their places, Mograine's
// line, the Lich King standing, Tirion's Gambit's credit (61487: KILL_CREDIT2 32648 at every unit within 100 yd - every living
// character within 100 yd here), Thassarian's and Mograine's last lines, everybody gone 4 / 10 s later.
// Deviations: the Frozen Heart (193794) and the escape portal (193941) objects, Tirion Smash Heart, Heart Explosion and its
// effect, Lich King's Fury, the equipment swaps and the emote states are not shown; Tirion's escort despawns at its end as
// npc_escortAI does, the reference's 10 s despawn kept too.
struct PortTirionsGambitTirion : LocalEscortAI {
    enum : uint32_t { kCrusader=32241, kBasaleph=32272, kZealot=32175, kLichKing=32184, kEbonKnight=32309, kThassarian=32310,
                      kKoltira=32311, kMograine=32312, kCredit=32648, kMenu=10200, kDisguise=61131, kQuestA=13364, kQuestB=13403,
                      evStartScene=1, evScene0=2 };
    enum : uint8_t { kStandStand=0, kStandDead=7, kStandKneel=8 };
    std::vector<uint64_t> summons; bool eventOver=false;
    using LocalEscortAI::LocalEscortAI;
    static void standStateOf(LocalRealmNpc& m,uint8_t state) {
        if(!m.npcBytes1Set){const auto* addon=localCreatureAddon(m.spawnId,m.entry);m.npcBytes1=addon?addon->standState:0u;m.npcBytes1Set=true;}
        m.npcBytes1=(m.npcBytes1&~0xFFu)|state;
    }
    void reset() override {standStateOf(*self,kStandStand);eventOver=false;}
    void setData(uint32_t type,uint32_t data) override {
        if(type==1&&data==1&&!eventOver){events.schedule(evScene0+30,10000);eventOver=true;}
    }
    bool gossipHello(uint64_t player) override {
        auto* p=playerUnit(player);if(!p)return true;
        uint32_t text=0;
        if(const auto* menu=g.gossipMenu(kMenu);menu&&!menu->texts.empty())text=menu->texts.front().textId;
        const bool taken=std::any_of(p->quests.begin(),p->quests.end(),[](const LocalQuestProgress& q){return (q.id==kQuestA||q.id==kQuestB)&&q.status==LocalQuestStatus::Active;});
        if(taken&&unitHasAura(p->guid,kDisguise))sendGossipPage(*p,kMenu,{0},text,true); // the option's conditions (aura 61131, quest 13364 / 13403 taken)
        else sendGossipPage(*p,kMenu,{},text,true);
        return true;
    }
    void gossipSelect(uint64_t player,uint32_t,uint32_t) override {
        if(auto* p=playerUnit(player))g.gossipClose(*p);
        doAction(1); // ACTION_START_EVENT
    }
    void despawnAll(){const auto list=summons;for(const auto s:list)if(auto* c=creatureUnit(s))despawnOrUnsummon(*c);summons.clear();}
    void doAction(int32_t action) override {
        if(action!=1)return;
        talk(0);
        events.reset();despawnAll();
        setWalk(true);
        start(false,0,0);
        int i=-1;
        for(auto* c:creaturesWithEntryInRange(kCrusader,15.f)) {
            c->npcWalking=true;
            moveFollowBy(*c,guid,1.f,float(3.14159265*i/2.0)); // Position::NormalizeOrientation(M_PI * i / 2)
            summons.push_back(c->guid);++i;
        }
    }
    void justSummoned(LocalRealmNpc& s) override {
        summons.push_back(s.guid);
        if(s.entry==kZealot||s.entry==kLichKing)s.npcWalking=true;
        else if(s.entry!=kBasaleph) {
            g.npcSetUnitFlags(s,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,true); // EMOTE_STATE_READY2H: not shown
            g.npcMovePoint(s,4,6135.97f,2753.84f,573.92f);
        }
    }
    void summonedCreatureDespawn(LocalRealmNpc& s) override {std::erase(summons,s.guid);}
    void waypointReached(uint32_t pointId) override {
        switch(pointId) {
            case 6:summon(kBasaleph,6130.26f,2764.83f,573.92f,5.19f,kLocalSummonCorpseTimed,60000);talk(1);break;
            case 15: {
                uint8_t i=1;
                for(const auto s:summons)if(auto* c=creatureUnit(s)) {
                    if(c->entry==kCrusader){g.smartStopFollow(*c,false,players());g.npcMovePoint(*c,1,6165.3f+3.f*i,2759.85f+1.5f*i,573.914f);}
                    ++i;
                }
                break;
            }
            case 17:setEscortPaused(true);events.schedule(evStartScene,7000);break;
            case 19:setEscortPaused(true);events.schedule(evScene0+8,5000);break;
            default:break;
        }
    }
    template<class Fn> void forSummons(uint32_t entry_,Fn fn){const auto list=summons;for(const auto s:list)if(auto* c=creatureUnit(s);c&&c->entry==entry_)fn(*c);}
    void moveStraight(uint32_t entry_,float param){forSummons(entry_,[&](LocalRealmNpc& c){g.npcMovePoint(c,1,c.x-param,c.y+param*2.f+3.f,c.z);});}
    void summonsTalk(uint32_t entry_,uint8_t group){forSummons(entry_,[&](LocalRealmNpc& c){talkBy(c,group);});}
    void summonsStand(uint32_t entry_,uint8_t state){forSummons(entry_,[&](LocalRealmNpc& c){standStateOf(c,state);});}
    void summonsFacing(uint32_t entry_,float o){forSummons(entry_,[&](LocalRealmNpc& c){c.orientation=o;});}
    void creditAround() { // 61487: KILL_CREDIT2 (32648), TARGET_UNIT_SRC_AREA_ENTRY 100 yd
        for(auto* p:players())if(p&&!p->dead&&!p->ghost&&p->mapId==self->mapId&&p->instanceId==self->instanceId&&
            distance2(p->x,p->y,p->z,self->x,self->y,self->z)<=100.f*100.f)g.npcKillCredit(*p,kCredit);
    }
    void updateEscortAI(uint32_t diff) override {
        events.update(diff);
        const uint32_t id=events.execute();
        switch(id) {
            case 0:break;
            case evStartScene:
                talk(2);summonsFacing(kCrusader,2.0f);
                summon(kZealot,6160.74f,2695.90f,573.92f,2.04f,kLocalSummonCorpseTimed,60000);
                summon(kZealot,6164.98f,2697.90f,573.92f,2.04f,kLocalSummonCorpseTimed,60000);
                summon(kZealot,6161.26f,2700.05f,573.92f,2.04f,kLocalSummonCorpseTimed,60000);
                moveStraight(kZealot,27.f);
                events.schedule(evScene0,30000);
                break;
            case evScene0:summonsStand(kZealot,kStandKneel);events.schedule(evScene0+1,10000);break; // the Frozen Heart: not shown
            case evScene0+1:summonsStand(kZealot,kStandStand);events.schedule(evScene0+2,2000);break;
            case evScene0+2:
                moveStraight(kZealot,-27.f);
                forSummons(kZealot,[&](LocalRealmNpc& c){c.npcDespawnPending=true;c.npcDespawnDelayMs=20000;});
                events.schedule(evScene0+3,2000);
                break;
            case evScene0+3:
                talk(3);
                if(auto* c=summon(kLichKing,6161.26f,2700.05f,573.92f,2.04f,kLocalSummonCorpseTimed,60000))g.npcMovePoint(*c,2,6131.93f,2756.84f,573.92f);
                events.schedule(evScene0+4,4000);
                break;
            case evScene0+4:talk(4);setFacing(4.42f);events.schedule(evScene0+5,25000);break;
            case evScene0+5:summonsFacing(kLichKing,0.11f);events.schedule(evScene0+6,4000);break;
            case evScene0+6:summonsTalk(kLichKing,0);setEscortPaused(false);events.schedule(evScene0+7,6000);break; // the equipment swap: not shown
            case evScene0+7:summonsTalk(kLichKing,1);break;
            case evScene0+8:talk(5);events.schedule(evScene0+9,5000);break;
            case evScene0+9:summonsTalk(kLichKing,2);events.schedule(evScene0+10,11000);break;
            case evScene0+10:talk(6);events.schedule(evScene0+11,6000);break;
            case evScene0+11:summonsTalk(kLichKing,3);events.schedule(evScene0+12,7000);break;
            case evScene0+12:summonsTalk(kLichKing,4);events.schedule(evScene0+13,5000);break;
            case evScene0+13:talk(7);events.schedule(evScene0+14,14000);break;
            case evScene0+14:talk(8);events.schedule(evScene0+15,3000);break;
            case evScene0+15: { // Tirion Smash Heart: not shown
                events.schedule(evScene0+16,1200);
                uint8_t i=0;
                for(const auto s:summons) {
                    if(auto* c=creatureUnit(s);c&&c->entry==kCrusader) {
                        c->npcWalking=false;
                        g.npcMovePoint(*c,2,6132.38f+4.f*std::cos(2.f*3.14159265f*(float(i)/3.f)),2760.76f+4.f*std::sin(2.f*3.14159265f*(float(i)/3.f)),self->z);
                    }
                    ++i;
                }
                break;
            }
            case evScene0+16:standStateOf(*self,kStandDead);summonsTalk(kLichKing,5);events.schedule(evScene0+17,2000);break; // Heart Explosion: not shown
            case evScene0+17:summonsStand(kLichKing,kStandKneel);events.schedule(evScene0+170,3000);break;
            case evScene0+170:
                summonsFacing(kCrusader,5.0f);
                if(auto* c=findNearestCreature(kCrusader,10.f))talkBy(*c,0);
                events.schedule(evScene0+18,1000);
                break;
            case evScene0+18: {
                summonsTalk(kLichKing,6);
                for(auto* c:creaturesWithEntryInRange(kZealot,100.f)) { // EMOTE_STATE_READY_UNARMED: not shown
                    const bool east=c->x>6150.f;
                    const float bx=east?6160.f:6115.f,by=east?2765.f:2742.f;
                    const float dist=1.f+float(urand(0,1300))/100.f,ang=c->orientation+(east?3.14f:0.f)+float(urand(0,100))/100.f; // MovePosition(pos, frand(1, 14), frand(...))
                    g.npcMovePoint(*c,3,bx+dist*std::cos(ang),by+dist*std::sin(ang),573.92f);
                }
                events.schedule(evScene0+19,3000);
                break;
            }
            case evScene0+19:summonCreatureGroup(1);events.schedule(evScene0+20,3700);break;
            case evScene0+20: {
                const auto list=summons;
                for(const auto s:list)if(auto* c=creatureUnit(s)) {
                    g.npcSetUnitFlags(*c,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);
                    if(c->entry>=kEbonKnight&&c->entry<=kMograine) {
                        if(c->entry==kMograine){c->homeX=6135.97f;c->homeY=2753.84f;c->homeZ=573.92f;}
                        else {c->homeX=6138.36f+(float(urand(0,400))/100.f-2.f);c->homeY=2749.25f+(float(urand(0,400))/100.f-2.f);c->homeZ=573.92f;}
                    }
                }
                summonsTalk(kThassarian,0);
                LocalRealmNpc* target=findNearestCreature(kMograine,100.f);
                for(auto* z:creaturesWithEntryInRange(kZealot,100.f))if(target)attackStart(*z,target->guid); // SelectNearestTarget(40) when Mograine is gone: not kept
                break;
            }
            case evScene0+30:
                forSummons(kMograine,[&](LocalRealmNpc& c){g.npcMovePoint(c,6,6135.97f,2753.84f,573.92f);});
                for(const uint32_t e:{uint32_t(kEbonKnight),uint32_t(kThassarian),uint32_t(kKoltira)})
                    forSummons(e,[&](LocalRealmNpc& c){g.npcMovePoint(c,6,6138.36f+(float(urand(0,400))/100.f-2.f),2749.25f+(float(urand(0,400))/100.f-2.f),573.92f);});
                events.schedule(evScene0+310,4000);
                break;
            case evScene0+310:
                summonsTalk(kMograine,0);summonsStand(kLichKing,kStandStand);
                creditAround(); // the escape portal: not shown
                events.schedule(evScene0+31,6000);
                break;
            case evScene0+31:summonsTalk(kThassarian,1);events.schedule(evScene0+32,7000);break;
            case evScene0+32:summonsTalk(kMograine,1);events.schedule(evScene0+33,7000);break;
            case evScene0+33: { // Lich King's Fury: not shown
                const auto list=summons;
                for(const auto s:list)if(auto* c=creatureUnit(s)){c->npcDespawnPending=true;c->npcDespawnDelayMs=c->entry==kLichKing?10000:4000;}
                self->npcDespawnPending=true;self->npcDespawnDelayMs=10000;
                break;
            }
            default:break;
        }
    }
};

// port 25284 npc_nerubar_victim Northrend/zone_borean_tundra.cpp
// Taken by the Scourge (11611): a NullCreatureAI (no melee, no movement); at its death the killing character rolls one
// of the four captive spells (urand 0..3): the Warsong Peon roll - with the quest incomplete - gives KilledMonsterCredit(25270).
// Deviations: the captive spells (Freed Warsong Peon 45532 and the soldiers 45514/45526/45527 with the hidden 45523 stack) are
// not cast, so no freed captive appears; a pet's or guardian's killing blow (GetCharmerOrOwnerPlayerOrPlayerItself) gives none.
struct PortNerubarVictim : LocalCreatureAI {
    enum : uint32_t { kQuest=11611, kCredit=25270 };
    using LocalCreatureAI::LocalCreatureAI;
    void updateAI(uint32_t) override {}
    void justDied(uint64_t killer) override {
        auto* p=playerUnit(killer);
        if(!p||urand(0,3)!=0)return; // nerubarCaptiveSpells[urand(0, 3)] == SPELL_FREED_WARSONG_PEON
        if(localQuestIncomplete(*p,kQuest))g.npcKillCredit(*p,kCredit);
    }
};
// port 27435 Wintergarde Mine Bomb (smart_scripts) + spell_q12277_wintergarde_mine_explosion (Spells/spell_quest.cpp)
// Leave Nothing to Chance (12277): the Wintergarde Mine Bomb the item 37465 summons (48741) casts Wintergarde Mine
// Explosion (48742) at itself after 14 s out of combat and despawns 3 s later (its two SmartAI rows). The explosion's DUMMY
// reaches the Upper / Lower Wintergarde Mine Shaft (27436 / 27437, its implicit-target conditions) within its 3 yd; the
// script makes the bomb cast 48744 / 48745 (KILL_CREDIT2 of the shaft's entry at TARGET_UNIT_MASTER) on its owner.
// Deviations: the credit is given directly (KilledMonsterCredit) for the 48744 / 48745 cast; the explosion's knockback of
// the characters within 3 yd and its ACTIVATE_OBJECT of the nearby objects are not carried.
struct PortWintergardeMineBomb : LocalCreatureAI {
    enum : uint32_t { kUpperShaft=27436, kLowerShaft=27437 };
    uint32_t explodeMs=14000,despawnMs=0;bool exploded=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {explodeMs=14000;despawnMs=0;exploded=false;}
    void explode() {
        auto* owner=playerUnit(self->npcSummoner);if(!owner)return;
        for(const uint32_t shaft:{uint32_t(kUpperShaft),uint32_t(kLowerShaft)}) {
            const bool hit=std::any_of(g.npcs.begin(),g.npcs.end(),[&](const LocalRealmNpc& m){return m.entry==shaft&&!m.npcDespawned&&!m.npcUnsummoned&&
                m.mapId==self->mapId&&m.instanceId==self->instanceId&&distance2(m.x,m.y,m.z,self->x,self->y,self->z)<=3.f*3.f;});
            if(hit)g.npcKillCredit(*owner,shaft); // caster->CastSpell(owner, 48744 / 48745, true)
        }
    }
    void updateAI(uint32_t diff) override {
        if(self->targetGuid)return; // SMART_EVENT_UPDATE_OOC: the timer runs out of combat only
        if(!exploded) {
            if(explodeMs>diff){explodeMs-=diff;return;}
            exploded=true;explode();despawnMs=3000; // the linked SMART_ACTION_FORCE_DESPAWN 3000
            return;
        }
        if(despawnMs){if(despawnMs>diff)despawnMs-=diff;else{despawnMs=0;g.npcForceDespawn(me(),players());}}
    }
};
// port 19823 Crazed Colossus (smart_scripts) + spell_q10769_dissension_amongst_the_ranks (Spells/spell_quest.cpp)
// Dissension Amongst the Ranks... (10769 / 10776): at 75, 50 and 25 % health (once each) the colossus casts its
// serverside Summon Crazed Shardling (37947 / 37948 / 37949: a Crazed Shardling 21936 at a caster destination 2 yd off); at
// its death it casts Quest Credit: Crazed Colossus (38223) at its invoker's party (SMART_TARGET_INVOKER_PARTY: the killer
// and the members of its group on the map). The spell's SCRIPT_EFFECT gives each hit character holding the Enchanted
// Illidari Tabard's aura (38224, the item 31279's on-equip spell) KilledMonsterCredit(22051).
// Deviations: the tabard's aura is read as the tabard being worn (its on-equip aura is not carried as an aura); the
// shardlings are summoned directly at the colossus' side (no summon spell cast) and set on its victim.
struct PortCrazedColossus : LocalCreatureAI {
    enum : uint32_t { kCredit=22051, kTabard=31279, kShardling=21936 };
    bool summoned75=false,summoned50=false,summoned25=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {summoned75=summoned50=summoned25=false;}
    void summonShardling(float angle) {
        const float a=self->orientation+angle;
        if(auto* s=summon(kShardling,self->x+2.f*std::cos(a),self->y+2.f*std::sin(a),self->z,self->orientation,kLocalSummonCorpseTimed,60000))
            if(self->targetGuid)attackStart(*s,self->targetGuid);
    }
    void justDied(uint64_t killer) override {
        auto* p=playerUnit(killer);if(!p)return;
        std::vector<LocalRealmPlayer*> hit{p};
        if(const auto group=g.partyOf(p->guid))for(auto* m:players())
            if(m&&m!=p&&g.partyOf(m->guid)==group&&m->mapId==p->mapId&&m->instanceId==p->instanceId)hit.push_back(m);
        for(auto* m:hit)
            if(std::find(m->equipment.begin(),m->equipment.end(),uint32_t(kTabard))!=m->equipment.end())g.npcKillCredit(*m,kCredit); // HasAura(38224)
    }
    void updateAI(uint32_t) override {
        if(!updateVictim())return;
        if(!summoned75&&!healthAbovePct(75)){summoned75=true;summonShardling(0.785f);}  // 37947 (front right)
        if(!summoned50&&!healthAbovePct(50)){summoned50=true;summonShardling(-0.785f);} // 37948 (front left)
        if(!summoned25&&!healthAbovePct(25)){summoned25=true;summonShardling(3.14159f);}// 37949 (back)
        doMeleeAttackIfReady();
    }
};

// port 9453 npc_aquementas Kalimdor/zone_tanaris.cpp
// Aquementas (Aquementas 4005: event script 3708 summons him for 5 minutes): friendly for 10 s
// after a reset, then elemental (91); in combat Frost Shock (15089) at his victim and Aqua Jet (13586) on himself every
// 15 s, and every 5 s a player victim carrying the Book of Aquor (11169), 11 Silvery Claws (11172) and the Irontree Heart
// (11173) but no Silver Totem of Aquementas (11522) gets the totem (StoreNewItem).
// Deviation: his aggro yell (creature_text group 0) is not said - the talk compiler installs no text for a creature only
// an event script summons.
struct PortAquementas : LocalCreatureAI {
    enum : uint32_t { kFactionFriendly=35, kFactionElemental=91, kAquaJet=13586, kFrostShock=15089,
                      kBook=11169, kClaw=11172, kHeart=11173, kTotem=11522 };
    uint32_t sendItemMs=0,switchFactionMs=10000,frostShockMs=1000,aquaJetMs=5000;bool friendly=true;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {sendItemMs=0;switchFactionMs=10000;setFaction(kFactionFriendly);friendly=true;aquaJetMs=5000;frostShockMs=1000;}
    void sendItem(uint64_t receiver) {
        auto* p=playerUnit(receiver);if(!p)return;
        if(g.localPlayerItemCount(*p,kBook,false)>=1&&g.localPlayerItemCount(*p,kClaw,false)>=11&&g.localPlayerItemCount(*p,kHeart,false)>=1&&
           !g.localPlayerItemCount(*p,kTotem,true))
            if(addItem(*p,*g.content,kTotem,1))questStatus(*p,*g.content);
    }
    void updateAI(uint32_t diff) override {
        if(friendly){if(switchFactionMs<=diff){setFaction(kFactionElemental);friendly=false;}else switchFactionMs-=diff;}
        if(!updateVictim())return;
        if(!friendly){if(sendItemMs<=diff){sendItem(victim());sendItemMs=5000;}else sendItemMs-=diff;}
        if(frostShockMs<=diff){doCastVictim(kFrostShock);frostShockMs=15000;}else frostShockMs-=diff;
        if(aquaJetMs<=diff){doCastSelf(kAquaJet);aquaJetMs=15000;}else aquaJetMs-=diff;
        doMeleeAttackIfReady();
    }
};

// port 27499 Caged Prisoner, 27411 Freed Alliance Scout, 27409 Ducal's Horse (smart_scripts) +
// spell_q12308_escape_from_silverbrook / spell_q12308_escape_from_silverbrook_summon_worgen (Spells/spell_quest.cpp)
// Escape from Silverbrook (12308). The prisoner's quest taken: the bunny (24042, 20 yd) cross-casts Summon Freed
// Alliance Scout (48710: the scout 27411 at the bunny for 20 minutes), the cage (188706, 10 yd) opens and the prisoner
// despawns 500 ms later. The scout's script: line 0 after 3 s, line 1 after 5 s more, line 2 after 4 s more, then its
// waypoint path 27411 at a run after 9 s more; at point 7 line 3, Summon Ducal's Horse (48651: 27409 5 yd before it for
// 10 minutes) and Ride Vehicle Hardcoded (46598: the horse's seat 0); Data Set 1 1 says line 4. The horse: on reset
// timed event 1 despawns it after 10 s; a passenger boarded (the scout, then the character the spell click 48678 seats)
// sets it passive, removes the timed event and runs script 2740900 again: after 3 s its path 27409 at a run, 1 s later
// Data Set 1 1 on the scout (10 yd) and Escape from Silverbrook Periodic (48683: every 5 s for 180 s the dummy 48682,
// whose script casts Summon Silverbrook Worgen 48681 - a worgen 27417 for 5 minutes 50 yd away at frand(0.75, 1.25) * pi
// from the horse's facing; its own SmartAI attacks the horse). Point 37 and point 75 jump to the next point; point 103
// cross-casts Escape from Silverbrook Credit (50473: KILL_CREDIT 28019) from the closest character within 10 yd,
// removes Mount Ducal's Horse (the character leaves) and despawns the horse after 5 s. A creature passenger removed
// despawns after 5 s (SMART_TARGET_ACTION_INVOKER).
// The scout keeps its own SmartAI (its talk, its path, line 4); its point 7 summon and ride, which the realm's SmartAI
// does not reproduce (48651 / 46598), are the prisoner's watch on the scout it summoned (PortCagedPrisoner::watchScout).
// Deviations: the bunny's cross-cast is the prisoner's own summon at the bunny's place (the prisoner is the scout's
// summoner); the horse comes when the scout's path ends (its point 7, the last one); the jumps are a near teleport to the jump's point (no arc); 48682's THREAT effect at the enemies within its
// radius is not carried; the worgen stands on the ground height of its point; the scout leaves the saddle with the
// character at point 103 (the reference keeps it riding until the horse despawns) and despawns 5 s later.
struct PortCagedPrisoner : LocalCreatureAI {
    enum : uint32_t { kQuest=12308, kScout=27411, kBunny=24042, kCage=188706, kScoutMs=1200000, kHorse=27409, kHorseMs=600000, kPath=27411 };
    using LocalCreatureAI::LocalCreatureAI;
    /// The scout's point 7 (the end of its path 27411; its own SmartAI says line 3 there): its Summon Ducal's Horse
    /// (48651) and Ride Vehicle Hardcoded (46598), which the realm's SmartAI does not reproduce.
    static void watchScout(Impl& gg,LocalRealmNpc& scout,const std::vector<LocalRealmPlayer*>& pl,bool started) {
        started=started||(scout.escortActive&&scout.escortPathId==kPath);
        if(!started||scout.escortActive) {
            gg.creatureTimedEvent(scout.guid,500,[started](Impl& g2,LocalRealmNpc& m,const std::vector<LocalRealmPlayer*>& p2){watchScout(g2,m,p2,started);});
            return;
        }
        const uint64_t scoutGuid=scout.guid;
        const float x=scout.x+5.f*std::cos(scout.orientation),y=scout.y+5.f*std::sin(scout.orientation); // TARGET_DEST_CASTER_FRONT 5 yd
        auto* horse=gg.npcSummon(scout,kHorse,x,y,gg.groundZ(scout.mapId,x,y,scout.z),scout.orientation,kLocalSummonTimed,kHorseMs,0,false,pl);
        auto* rider=gg.npc(scoutGuid); // the summon may have moved the creature list
        if(!horse||!horse->vehicleSeatCount||!rider)return;
        gg.vehicleBoardCreature(*horse,*rider,0); // 46598 (seat 0)
        gg.creatureAIPassengerBoarded(*horse,scoutGuid,true,pl);
    }
    void updateAI(uint32_t) override {}
    void questAccept(uint64_t,uint32_t quest) override {
        if(quest!=kQuest)return;
        const auto* bunny=findNearestCreature(kBunny,20.f);
        const float x=bunny?bunny->x:self->x,y=bunny?bunny->y:self->y,z=bunny?bunny->z:self->z;
        if(const auto* cage=findNearestGameObject(kCage,10.f))setGoState(cage,0); // SMART_ACTION_ACTIVATE_GOBJECT
        if(auto* scout=summon(kScout,x,y,z,self->orientation,kLocalSummonTimed,kScoutMs)) // 48710 (TARGET_DEST_CASTER of the bunny)
            g.creatureTimedEvent(scout->guid,500,[](Impl& gg,LocalRealmNpc& m,const std::vector<LocalRealmPlayer*>& pl){watchScout(gg,m,pl,false);});
        if(auto* m=g.npc(guid)){m->npcDespawnPending=true;m->npcDespawnDelayMs=500;} // SMART_ACTION_FORCE_DESPAWN 500
    }
};
struct PortDucalsHorse : LocalCreatureAI {
    enum : uint32_t { kPath=27409, kScout=27411, kWorgen=27417, kCredit=28019, kWorgenMs=300000, kRun=2 };
    uint32_t despawnMs=0,scriptMs=0,dataMs=0,periodicMs=0,periodicLeftMs=0;bool ended=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {despawnMs=10000;scriptMs=dataMs=periodicMs=periodicLeftMs=0;ended=false;} // timed event 1
    void passengerBoarded(uint64_t who,bool apply) override {
        if(!apply) { // SMART_EVENT_PASSENGER_REMOVED: FORCE_DESPAWN 5000 of the invoker
            if(auto* m=creatureUnit(who)){m->npcDespawnPending=true;m->npcDespawnDelayMs=5000;}
            return;
        }
        setReactState(0);despawnMs=0;
        scriptMs=3000;dataMs=0; // SMART_ACTION_CALL_TIMED_ACTIONLIST 2740900 (restarted)
    }
    void summonWorgen() { // 48682 -> 48681: GetNearPosition(50, frand(0.75, 1.25) * pi)
        const float a=self->orientation+float(M_PI)*(0.75f+0.5f*float(urand(0,1000))/1000.f);
        const float x=self->x+50.f*std::cos(a),y=self->y+50.f*std::sin(a);
        (void)summon(kWorgen,x,y,g.groundZ(self->mapId,x,y,self->z),a+float(M_PI),kLocalSummonTimed,kWorgenMs);
        self=g.npc(guid); // the summon may have moved the creature list
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionEscort)return;
        if(id==36)nearTeleportTo(4063.24f,-2261.99f,215.989f,self->orientation);      // point 37: SMART_ACTION_JUMP_TO_POS
        else if(id==74)nearTeleportTo(3900.4f,-2743.33f,219.152f,self->orientation);  // point 75
        else if(id==102&&!ended) {                                                     // point 103
            ended=true;periodicLeftMs=0;
            LocalRealmPlayer* closest=nullptr;float best=10.f*10.f;
            for(auto* p:players())if(p&&!p->dead&&p->mapId==self->mapId&&p->instanceId==self->instanceId) {
                const float d=distance2(p->x,p->y,p->z,self->x,self->y,self->z);if(d<=best){best=d;closest=p;}
            }
            if(closest)g.npcKillCredit(*closest,kCredit); // 50473 cast by the closest character (KILL_CREDIT at the caster)
            g.pendingVehicleEjects.push_back(guid);       // remove Mount Ducal's Horse
            if(const uint64_t scout=g.vehicleCreatureInSeat(guid,0);scout&&creatureUnit(scout)) {
                g.vehicleUnboardCreature(scout);
                if(auto* m=creatureUnit(scout)){m->npcDespawnPending=true;m->npcDespawnDelayMs=5000;}
            }
            me().npcDespawnPending=true;me().npcDespawnDelayMs=5000;
        }
    }
    void updateAI(uint32_t diff) override {
        if(despawnMs){if(despawnMs>diff)despawnMs-=diff;else{despawnMs=0;g.npcForceDespawn(me(),players());return;}}
        if(scriptMs) {
            if(scriptMs>diff)scriptMs-=diff;
            else{scriptMs=0;g.smartEscortStart(me(),kRun,kPath,false,0,players());dataMs=1000;}
        }
        if(dataMs) {
            if(dataMs>diff)dataMs-=diff;
            else {
                dataMs=0;
                for(auto* scout:creaturesWithEntryInRange(kScout,10.f))setDataOn(*scout,1,1);
                if(!ended){periodicMs=5000;periodicLeftMs=180000;} // 48683 (PERIODIC_TRIGGER_SPELL 5 s, 180 s)
            }
        }
        if(periodicLeftMs) {
            periodicLeftMs-=std::min(periodicLeftMs,diff);
            if(periodicMs>diff)periodicMs-=diff;else{periodicMs=5000;summonWorgen();}
        }
    }
};

// port 27593 Rocket Propelled Warhead (smart_scripts) + Northrend/zone_grizzly_hills.cpp spell_vehicle_warhead_fuse,
// spell_warhead_detonate, spell_warhead_fuse_aura
// Riding the Red Rocket (12432 / 12437). A character clicks the warhead (Ride Vehicle 49177) and drives it. On Passenger
// Boarded the hull casts Vehicle: Warhead Fuse (49107): its script has the hull cast Warhead Z Check (61678), Warhead
// Seeking Lumbership (49331: PERIODIC_TRIGGER_SPELL every 100 ms for 40 s of Warhead Seeking Mine 49332, a DUMMY at
// every unit within 20 yd) and puts Warhead Fuse (49181, 40 s) on the driver. A lumberboat within 20 yd hears the mine
// (its SmartAI SPELLHIT): the Alliance Lumberboat (27688) casts Alliance Boat to Torpedo (49257) and the Horde Lumberboat
// (27702) Horde Boat to Torpedo (49372) at the closest warhead within 100 yd, whose SPELLHIT casts Horde / Alliance Kill
// Credit Torpedo (49340: KILL_CREDIT 27688 / 49510: KILL_CREDIT 27702 for the master - the driver) and, linked, Detonate
// (49250: the driver leaves the vehicle, the warhead despawns). The fuse's end (40 s, spell_warhead_fuse_aura) detonates
// the warhead the driver still sits on, without a credit.
// NOT kept: the Z Check (61678: a change of the hull's height detonates it - the realm's hull follows the ground and
// water surface, which would end every run), the driver's knockback and the fuse aura's display, the Torpedo Explosion
// and flame patch visuals (27689), Detonate's summon (27663).
struct PortRocketWarhead : LocalCreatureAI {
    enum : uint32_t { kAllianceBoat=27688, kHordeBoat=27702, kFuseMs=40000, kSeekMs=100 };
    static constexpr float kMineYards=20.f;
    uint64_t driver=0;uint32_t fuseMs=0,seekMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {driver=0;fuseMs=seekMs=0;}
    void passengerBoarded(uint64_t who,bool apply) override {
        if(!apply||!playerUnit(who))return;
        driver=who;fuseMs=kFuseMs;seekMs=kSeekMs; // 49107 -> 49331 / 49181
    }
    bool driverSeated() {
        auto* p=playerUnit(driver);
        return p&&p->vehicleGuid==guid;
    }
    void detonate(uint32_t credit) { // 49250 Detonate
        if(credit)if(auto* p=playerUnit(driver);p&&driverSeated())g.npcKillCredit(*p,credit); // 49340 / 49510 for the master
        if(driverSeated())g.pendingVehicleEjects.push_back(guid);                                // ExitVehicle
        driver=0;fuseMs=seekMs=0;
        me().npcDespawnPending=true;me().npcDespawnDelayMs=0;                                    // DespawnOrUnsummon
    }
    void updateAI(uint32_t diff) override {
        if(!driver)return;
        if(!driverSeated()){driver=0;fuseMs=seekMs=0;return;} // the fuse aura left with the driver: nothing to detonate
        if(fuseMs>diff)fuseMs-=diff;else{detonate(0);return;}
        if(seekMs>diff){seekMs-=diff;return;}
        seekMs=kSeekMs;
        // 49332 Warhead Seeking Mine: the lumberboats within 20 yd hear it; the first answers with its torpedo spell.
        for(const uint32_t boat:{kAllianceBoat,kHordeBoat})
            for(auto* b:creaturesWithEntryInRange(boat,kMineYards))if(b&&!b->dead){detonate(boat);return;}
    }
};

// port 29028 Prophet of Akali (smart_scripts)
// Convocation at Zol'Heb (12730). The Prophet of Akali Convocation (39566: 52956 at the circle's spell focus 1560)
// summons the prophet at the ELM General Purpose Bunny there (TARGET_DEST_NEARBY_ENTRY, its implicit-target condition;
// patch_quest_catalog SCRIPTED_ITEM_RECORDS). Just summoned: IMMUNE_TO_PC, Ethereal Teleport (34427), the invoker stored,
// script 2902800 - after 2 s it faces the invoker and says line 0 to its summoner, after 6 s more line 1, after 3.6 s more
// IMMUNE_TO_PC goes, it attacks the stored invoker (phase 1). At 70 % health (once): Akali's Immunity (52982), auto attack
// off, phase 2, script 2902801 - after 2.4 s Akali's Stun (52989: the characters within 100 yd, 120 s), a point move to
// the circle (point 1), phase 3. Point 1 reached in phase 3: facing 0.802851, phase 0, script 2902802 - line 2 after
// 0.8 s, line 3 after 6 s, after 2.4 s Akali's Ritual of Annihilation (52993) and line 4, after 2 s Har'koa (29050,
// TIMED_OR_DEAD 300 s) at her spot, Data Set 0 1 on her after 4 s and 0 2 after 4.6 s more (her own SmartAI: her script
// 2905000 frees the prophet), facing her after 1.5 s, line 5 after 1.3 s, facing her after 7.1 s, line 6 after 0.1 s; the
// ritual interrupted after 9.5 s; after 0.3 s Convocation at Zol'Heb: Remove Akali's Stun (53010) and Akali's Immunity
// removed, line 7 after 0.1 s, IMMUNE_TO_NPC goes, phase 1, combat movement and auto attack on. In phase 1 Darting
// Flames (53496) at the victim every 12 - 14 s after 10 - 12 s and Incinerate (53493) every 12 - 15 s after 16 - 18 s.
// Deviations: Darting Flames and Incinerate are not cast (their FORCE_CAST of the 53504 burn is not reproduced): the
// prophet only melees; Remove Akali's Stun is the stun taken off the characters on the map directly (53010's
// SCRIPT_EFFECT is not reproduced); the immunity is also kept as the creature's school immunity.
// P14 script 2902800's first rows: Set Data 0 1 on the circle's objects - every Zul'Drak Skull Pile 02 (190594) and Shadow
// Council Torch (191365) within 20 yd (SMART_TARGET_GAMEOBJECT_RANGE) and the nearest TEMP Convocation Summoning Circle
// (191123) and 300221 within 20 yd (CLOSEST_GAMEOBJECT); an open-world script object hears it through its own
// SmartGameObjectAI (the piles and torches: phase 2 at once, phase 1 again 300 s later - their timed list 19136500).
struct PortProphetOfAkali : LocalCreatureAI {
    enum : uint32_t { kEtherealTeleport=34427, kImmunity=52982, kStun=52989, kRitual=52993, kHarkoa=29050,
                      kFlagImmunePc=0x100, kFlagImmuneNpc=0x200, kPointCircle=1 };
    uint8_t phase=0,script=0,step=0;uint32_t stepMs=0;uint64_t invoker=0,harkoa=0;bool immunityDone=false,autoAttack=true;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {}
    void isSummonedBy(uint64_t summoner) override {
        invoker=summoner;setUnitFlag(kFlagImmunePc,true);doCastSelf(kEtherealTeleport,true);
        circleData();
        script=1;step=0;stepMs=2000;
    }
    void face(uint64_t target){if(target)setFacing(angleTo(target));}
    /// P14 script 2902800 rows 0-3 (SetData 0 1 at the circle's objects; see the header).
    void circleData() {
        auto& m=me();std::vector<const LocalGameObject*> hit;const LocalGameObject* closest[2]={nullptr,nullptr};float best[2]={1e9f,1e9f};
        for(const auto* o:g.content->instanceObjectsNear(m.mapId,m.x,m.y,20.f)) {
            if(!o||!o->worldObject||m.instanceId)continue;
            const float d=distance2(o->x,o->y,o->z,m.x,m.y,m.z);
            if(d>20.f*20.f)continue;
            if(o->entry==190594u||o->entry==191365u)hit.push_back(o);
            for(int k=0;k<2;++k)if(o->entry==(k?300221u:191123u)&&d<best[k]){best[k]=d;closest[k]=o;}
        }
        for(const auto* o:closest)if(o)hit.push_back(o);
        for(const auto* o:hit)if(auto* sm=g.goSmartFor(0,*o,players(),true))g.goSmartSetData(*sm,*o,0,1,guid,players());
        LOG_INFO("[LOCAL_PORT] prophet of akali circle objects=",hit.size());
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||id!=kPointCircle||phase!=3)return;
        setFacing(0.802851f);phase=0;script=3;step=0;stepMs=800;
    }
    void runStep() {
        if(script==1)switch(step++) {
            case 0:face(invoker);talk(0,invoker);stepMs=6000;return;
            case 1:face(invoker);talk(1,invoker);stepMs=3600;return;
            case 2:setUnitFlag(kFlagImmunePc,false);if(auto* p=playerUnit(invoker))attackStart(me(),p->guid);phase=1;script=0;return;
        }
        if(script==2)switch(step++) {
            case 0:doCastSelf(kStun,true);movePoint(kPointCircle,6448.36f,-4475.49f,451.076f);phase=3;script=0;return;
        }
        if(script==3)switch(step++) {
            case 0:talk(2,invoker);stepMs=6000;return;
            case 1:talk(3,invoker);stepMs=2400;return;
            case 2:doCastSelf(kRitual,true);talk(4);stepMs=2000;return;
            case 3:if(auto* h=summon(kHarkoa,6355.08f,-4494.31f,458.179f,0.f,kLocalSummonTimedOrDead,300000))harkoa=h->guid;self=g.npc(guid);stepMs=4000;return;
            case 4:if(auto* h=creatureUnit(harkoa))setDataOn(*h,0,1);stepMs=4600;return;
            case 5:if(auto* h=creatureUnit(harkoa))setDataOn(*h,0,2);stepMs=1500;return;
            case 6:face(harkoa);stepMs=1300;return;
            case 7:talk(5);stepMs=7100;return;
            case 8:face(harkoa);stepMs=100;return;
            case 9:talk(6);stepMs=9500;return;
            case 10:removeAurasDueToSpell(kRitual);stepMs=300;return;
            case 11:
                for(auto* p:players())if(p&&p->mapId==self->mapId&&p->instanceId==self->instanceId)removeAuraFromPlayer(p->guid,kStun); // 53010
                removeAurasDueToSpell(kImmunity);applySchoolImmunity(127,false);stepMs=100;return;
            case 12:
                talk(7);setUnitFlag(kFlagImmuneNpc,false);phase=1;setCombatMovement(true);autoAttack=true;script=0;
                if(auto* h=creatureUnit(harkoa);h&&!h->dead)attackStart(me(),h->guid);
                return;
        }
    }
    void updateAI(uint32_t diff) override {
        if(script&&stepMs) {
            if(stepMs>diff)stepMs-=diff;
            else{stepMs=0;runStep();}
        }
        if(!updateVictim())return;
        if(!immunityDone&&!healthAbovePct(70)) { // SMART_EVENT_HEALTH_PCT 0 - 70 (no repeat)
            immunityDone=true;doCastSelf(kImmunity,true);applySchoolImmunity(127,true);
            autoAttack=false;setCombatMovement(false);phase=2;script=2;step=0;stepMs=2400;
        }
        if(autoAttack)doMeleeAttackIfReady();
    }
};

// port 37763 npc_grand_magister_rommath EasternKingdoms/zone_isle_of_queldanas.cpp
// The Purification of Quel'Delar (24553 / 24564 / 24594 / 24595 / 24596 / 24598): the Tainted Quel'Delar's Cleanse
// Quel'Delar (70477 / 70548, SEND_EVENT; spell_bh_cleanse_quel_delar - the nearest living Rommath within 50 yd hears it,
// patch_quest_catalog.py SCRIPTED_ITEM_RECORDS) is his DoAction(-1): once (not while his scene runs) he summons Quel'Delar
// (201794, NOT_SELECTABLE, 86400 s) and the Sunwell Visual Bunny (37000, manual despawn) at the Sunwell, then his scene: the
// Honor Guard's line at 1 s, Lor'themar's at 4 s, 17 s his own, 20 s / 28 s Lor'themar's (the second at the player), 37 s his
// at the player, 44 s / 52 s his, 60 s / 66 s Auric's, 76 s his farewell by the player's team (5 Alliance, 4 Horde), and at
// 80 s the bunny goes and Quel'Delar becomes selectable (its loot: Restored Quel'Delar 49871). MoveInLineOfSight: the first
// character below z 30 makes Chamberlain Galiros announce them (once). Not kept: the walks of Rommath, Lor'themar and Auric
// (MoveWaypoint entry * 100) and their walk home at 80 s.
struct PortGrandMagisterRommath : LocalCreatureAI {
    enum : uint32_t { kQuelDelar=201794, kBunny=37000, kHonorGuard=37781, kTheron=37764, kAuric=37765, kGaliros=38056,
                      kCleanseA=70477, kCleanseB=70548 };
    uint32_t elapsedMs=0; uint8_t step=0; bool active=false, announced=false; uint64_t playerGuid=0, quelDelar=0;
    using LocalCreatureAI::LocalCreatureAI;
    void moveInLineOfSight(uint64_t who) override {
        auto* p=playerUnit(who);
        if(announced||!p||p->z>=30.f)return;
        announced=true;playerGuid=who;
        if(auto* c=findNearestCreature(kGaliros,100.f))g.smartSpeak(c->guid,0,who,players());
    }
    void spellHit(uint64_t caster,uint32_t spell) override {
        if((spell==kCleanseA||spell==kCleanseB)&&playerUnit(caster)){if(!playerGuid)playerGuid=caster;doAction(-1);} // spell_bh_cleanse_quel_delar
    }
    void doAction(int32_t a) override {
        if(a!=-1||active)return;
        quelDelar=0;
        if(auto* o=g.summonObject(me(),kQuelDelar,1688.24f,621.769f,29.1745f,0.523177f,86400000u,true,0,0,players()))quelDelar=o->guid;
        summon(kBunny,1688.24f,621.769f,29.1745f,0.523177f,kLocalSummonManual,0);
        active=true;elapsedMs=0;step=0;
    }
    void say(uint32_t entry_,uint8_t group,bool atPlayer=false) {
        if(auto* c=findNearestCreature(entry_,60.f))g.smartSpeak(c->guid,group,atPlayer&&playerUnit(playerGuid)?playerGuid:0,players());
    }
    void updateAI(uint32_t diff) override {
        if(!active)return;
        static constexpr uint32_t kAt[13]={1000,4000,10000,17000,20000,28000,37000,44000,52000,60000,66000,76000,80000};
        elapsedMs+=diff;
        while(active&&step<13&&elapsedMs>=kAt[step]) {
            switch(++step) {
                case 1: say(kHonorGuard,0);break;
                case 2: say(kTheron,0);break;
                case 3: break; // the walks (not kept)
                case 4: talk(0);break;
                case 5: say(kTheron,1);break;
                case 6: say(kTheron,2,true);break;
                case 7: talk(1,playerGuid);break;
                case 8: talk(2);break;
                case 9: talk(3);break;
                case 10: say(kAuric,0);break;
                case 11: say(kAuric,1);break;
                case 12: if(auto* p=playerUnit(playerGuid))talk(localPlayerAlliance(*p)?5:4,playerGuid);break;
                case 13:
                    active=false;
                    if(auto* c=findNearestCreature(kBunny,60.f))despawnOrUnsummon(*c);
                    if(quelDelar){SmartUnit u;u.transientGuid=quelDelar;g.smartObjectFlags(self->instanceId,2,kLocalGoFlagNotSelectable,{u});}
                    break;
            }
        }
    }
};

// port 17651 npc_image_of_medivh EasternKingdoms/Karazhan/karazhan.cpp
// The Master's Terrace (9645): Medivh's Journal (23934) cast at the telescope focus sends event 10951, whose
// event_scripts row summons the Image of Medivh (17651) on the terrace. Once per instance it summons Arcanagos (17652,
// corpse-timed 20 s) above him, both face each other, and the scripted dialogue runs on AC's NextStep timing: Medivh /
// Arcanagos lines 0-2, the duel, Medivh's emote line 3, Arcanagos' line 3, Arcanagos flies off, Medivh's
// line 4; at step 14 the first character in the instance with 9645 incomplete gets GroupEventHappens(9645) and both
// despawn after 100 ms.
// Deviations: the duel spells (Fire Ball 30967 both ways, Mana Shield 31635, 30972, Conflagration Blast 30977) are not
// cast - the exchange is cosmetic, neither side is hurt in AC; Arcanagos' SetCanFly and his doubled run speed are not kept (he hovers at his summon
// height and moves straight to his exit point); DATA_IMAGE_OF_MEDIVH is the nearest living Image of Medivh check.
struct PortImageOfMedivh : LocalCreatureAI {
    enum : uint32_t { kArcanagos=17652, kSelf=17651, kQuest=9645 };
    uint32_t yellMs=5000; uint8_t step=1; bool started=false; uint64_t arcanagos=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        if(started)return;
        if(findNearestCreature(kSelf,5000.f)){despawnOrUnsummon(*self);return;}
        auto* a=summon(kArcanagos,-11169.75f,-1881.48f,107.39f,4.83f,kLocalSummonCorpseTimed,20000);
        if(!a){despawnOrUnsummon(*self);return;}
        arcanagos=a->guid;started=true;
        a->orientation=std::atan2(self->y-a->y,self->x-a->x);
        self->orientation=std::atan2(a->y-self->y,a->x-self->x);
    }
    void arcaTalk(uint8_t group){if(auto* a=creatureUnit(arcanagos))talkBy(*a,group);}
    uint32_t nextStep(uint8_t s) {
        switch(s) {
            case 1: talk(0);return 10000;
            case 2: arcaTalk(0);return 20000;
            case 3: talk(1);return 10000;
            case 4: arcaTalk(1);return 20000;
            case 5: talk(2);return 20000;
            case 6: arcaTalk(2);return 10000;
            case 7: return 1000;
            case 8: return 5500;
            case 9: talk(3);return 10000;
            case 10: return 1000;
            case 11: arcaTalk(3);return 5000;
            case 12: if(auto* a=creatureUnit(arcanagos))g.npcMovePoint(*a,0,-11010.82f,-1761.18f,156.47f);return 10000;
            case 13: talk(4);return 10000;
            case 14: {
                if(self->instanceId)for(auto* p:players())
                    if(p&&p->mapId==self->mapId&&p->instanceId==self->instanceId&&localQuestIncomplete(*p,kQuest)){groupEventHappens(p->guid,kQuest);break;}
                if(auto* a=creatureUnit(arcanagos))despawnOrUnsummon(*a);
                despawnOrUnsummon(*self);
                return 5000;
            }
            default: return 2000;
        }
    }
    void updateAI(uint32_t diff) override {
        if(!started)return;
        if(yellMs<=diff)yellMs=nextStep(step++);
        else yellMs-=diff;
    }
};

// port 20985 npc_captain_saeed Outland/zone_netherstorm.cpp
// Dimensius the All-Devouring (10439): with the quest taken, Captain Saeed's first gossip option (menu 8228, option 0)
// credits his own entry (KilledMonsterCredit 20985) and starts his escort (paused): the Protectorate Avengers (21805) and
// Defenders (20984) within 20 yd join him (escort faction 250), his line, 3 s later everybody walks (the guards follow him in
// a half circle). At point 16 his line, the gossip flag back and the pause; his second option (option 1) his line, the
// walk on. At 18 the pause, his line, 3 s later Dimensius (19554, 50 yd) loses Dimensius Transform (35939), his unit flags
// become DISABLE_MOVE alone (attackable) and Saeed attacks him; at 19 the guards are gone. Saeed engaged, the guards attack
// his foe; Saeed dead, the quest fails for the escorting character, the guards despawn.
// Deviations: MoveInLineOfSight's 10 yd assist of the escorting character is not kept (the escort's own reaction is); the
// guards' respawn positions are not reset; the roar emote is not shown.
struct PortCaptainSaeed : LocalEscortAI {
    enum : uint32_t { kAvenger=21805, kDefender=20984, kDimensius=19554, kQuest=10439, kTransform=35939, kMenu=8228,
                      kTextDefault=10229, kTextStartFight=10232, kFactionEscorteeNNeutralActive=250,
                      evStartWalk=1, evStartFight1=2, evStartFight2=3 };
    std::vector<uint64_t> guards; bool started=false, fight=false;
    using LocalEscortAI::LocalEscortAI;
    void despawnGuards(){const auto list=guards;for(const auto s:list)if(auto* c=creatureUnit(s))despawnOrUnsummon(*c);guards.clear();}
    void reset() override {events.reset();guards.clear();started=false;fight=false;setFaction(0);} // RestoreFaction
    void guardsAction(uint64_t who) {
        float i=0.f;const float n=float(std::max<size_t>(guards.size(),1));
        for(const auto s:guards)if(auto* c=creatureUnit(s)) {
            if(!who)moveFollowBy(*c,guid,2.f,float(3.14159265/2.0+(i/n*3.14159265)));
            else attackStart(*c,who);
            i+=1.f;
        }
    }
    bool gossipHello(uint64_t player) override {
        auto* p=playerUnit(player);if(!p)return true;
        if(localQuestIncomplete(*p,kQuest)) {
            if(!started)sendGossipPage(*p,kMenu,{0},kTextDefault,true);
            else sendGossipPage(*p,kMenu,{1},kTextStartFight,true);
        } else sendGossipPage(*p,kMenu,{},started?kTextStartFight:kTextDefault,true);
        return true;
    }
    void gossipSelect(uint64_t player,uint32_t,uint32_t option) override {
        auto* p=playerUnit(player);if(!p)return;
        g.gossipClose(*p);
        if(option==0&&!started) {
            g.npcKillCredit(*p,entry);
            start(true,player,kQuest);setEscortPaused(true);started=true;
            for(const uint32_t e:{uint32_t(kAvenger),uint32_t(kDefender)})for(auto* c:creaturesWithEntryInRange(e,20.f)) {
                guards.push_back(c->guid);c->npcFactionOverride=kFactionEscorteeNNeutralActive;
            }
            setFaction(kFactionEscorteeNNeutralActive);
            talk(0);
            events.schedule(evStartWalk,3000);
        } else if(option==1) {
            talk(2);setEscortPaused(false);setNpcFlags(0);
        }
    }
    void enterEvadeMode() override {
        if(fight)setEscortPaused(false);
        guardsAction(0);
        LocalEscortAI::enterEvadeMode();
    }
    void justEngagedWith(uint64_t who) override {guardsAction(who);}
    void justDied(uint64_t killer) override {LocalEscortAI::justDied(killer);despawnGuards();} // FailQuest, the guards gone
    void waypointReached(uint32_t pointId) override {
        if(!playerForEscort())return;
        switch(pointId) {
            case 16:talk(1);setNpcFlags(1);setEscortPaused(true);break; // UNIT_NPC_FLAG_GOSSIP
            case 18:events.schedule(evStartFight1,0);setEscortPaused(true);break;
            case 19:despawnGuards();break;
            default:break;
        }
    }
    void updateEscortAI(uint32_t diff) override {
        events.update(diff);
        switch(events.execute()) {
            case evStartWalk:guardsAction(0);setEscortPaused(false);break;
            case evStartFight1:talk(3);events.schedule(evStartFight2,3000);break;
            case evStartFight2:
                if(auto* d=findNearestCreature(kDimensius,50.f)) {
                    g.npcEraseBuffs(*d,[](const LocalNpcBuff& b){return b.spellId==kTransform;});
                    g.npcSetUnitFlags(*d,~uint32_t(kLocalUnitFlagDisableMove),false); // ReplaceAllUnitFlags(UNIT_FLAG_DISABLE_MOVE)
                    g.npcSetUnitFlags(*d,kLocalUnitFlagDisableMove,true);
                    attackStart(*self,d->guid);fight=true;
                }
                break;
            default:break;
        }
        if(!updateVictim())return;
        doMeleeAttackIfReady();
    }
};

// port 23002 Rizzle Sprysprocket (smart_scripts) + go_southfury_moonstone World/go_scripts.cpp
// Chasing the Moonstone (10994). The Southfury Moonstone's use (185566, go_southfury_moonstone::OnGossipHello, ported in
// local_gameplay.cpp) summons Rizzle beside the user (TEMPSUMMON_DEAD_DESPAWN). Just summoned: the gossip flag
// goes, the invoker is stored, her line 0; script 2300200 - her emote line 3 after 2 s, Rizzle's Escape (39871: TELEPORT_UNITS
// to its spell_target_position 3697.2 -3967.13 35.7453) after 0.5 s, phase 1 and her waypoint path 2300200 (58 points down the
// river) after 1 s more. In phase 1 her whisper line 1 every 25 - 30 s after 15 - 20 s; a character within 10 yd in phase 1
// stops the path, her surrender line 2, the gossip flag back, phase 0. Her gossip option ("Hand over the Southfury moonstone
// and I'll let you go.", menu 21893 option 0) gives the chooser the Southfury Moonstone (39886: CREATE_ITEM 32364) and she
// despawns 3 s later; the path's end despawns her.
// Deviations: Rizzle's Blackjack (39865, the stun at the invoker), Rizzle's Frost Grenade (40525, a root at the invoker) and the
// Periodic Depth Charge Release (39912 -> 39907: Rizzle's Depth Charges 23025, whose knockback 38576 hits a character within
// 5 yd) are not cast - the chase is the swim along her path alone; Blink Cooldown Reduction (23025) is not kept; the
// stone's AttackStart before her escape is not kept (she escapes 2.5 s later in any case).
struct PortRizzleSprysprocket : LocalCreatureAI {
    enum : uint32_t { kPath=2300200, kMoonstone=32364, kMenu=21893, kMove=2 };
    uint64_t invoker=0;uint8_t phase=0,step=0;uint32_t stepMs=0,chillMs=0,despawnMs=0;bool pathStarted=false,surrendered=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {}
    void isSummonedBy(uint64_t summoner) override {
        invoker=summoner;setNpcFlags(0);talk(0,invoker);
        step=1;stepMs=2000;
    }
    bool gossipHello(uint64_t player) override {
        auto* p=playerUnit(player);if(!p)return true;
        if(surrendered&&!despawnMs)sendGossipPageText(*p,kMenu,0,"Hand over the Southfury moonstone and I'll let you go.",0);
        return true;
    }
    void gossipSelect(uint64_t player,uint32_t,uint32_t option) override {
        auto* p=playerUnit(player);if(!p)return;
        g.gossipClose(*p);
        if(option!=0||!surrendered||despawnMs)return;
        if(addItem(*p,*g.content,kMoonstone,1))questStatus(*p,*g.content); // Give Southfury Moonstone (39886)
        setNpcFlags(0);despawnMs=3000;
    }
    void updateAI(uint32_t diff) override {
        if(despawnMs){if(despawnMs>diff)despawnMs-=diff;else{despawnMs=0;despawnOrUnsummon(*self);return;}}
        if(step) {
            if(stepMs>diff)stepMs-=diff;
            else switch(step) {
                case 1:talk(3,invoker);step=2;stepMs=500;break;
                case 2:nearTeleportTo(3697.2f,-3967.13f,35.7453f,self->orientation);step=3;stepMs=1000;break; // Rizzle's Escape (39871)
                default:
                    step=0;phase=1;chillMs=15000+urand(0,5000);
                    self->targetGuid=0;self->threat={};
                    g.smartEscortStart(me(),kMove,kPath,false,0,players());pathStarted=true;
                    break;
            }
            return;
        }
        if(phase==1) {
            if(chillMs>diff)chillMs-=diff;else{chillMs=25000+urand(0,5000);if(invoker)talk(1,invoker);}
            for(auto* p:players())if(p&&!p->dead&&p->mapId==self->mapId&&p->instanceId==self->instanceId&&
                                     distance2(p->x,p->y,p->z,self->x,self->y,self->z)<=10.f*10.f) {
                if(self->escortActive)g.smartEscortStop(me(),0,0,false,players());
                talk(2);setNpcFlags(1);phase=0;surrendered=true;break; // UNIT_NPC_FLAG_GOSSIP
            }
            if(phase==1&&pathStarted&&!self->escortActive){despawnOrUnsummon(*self);return;} // On Path 2300200 Finished
        }
    }
};

// port 30188 npc_llod_generic Northrend/zone_icecrown.cpp
// The Last Line Of Defense (13086): an Argent Champion out of combat goes for a target within 20 yd every 1.5 s;
// 8 s after its reset it summons three Forgotten Depths Slayers (30593) and, at 10 %, a Frostbrood Destroyer (30575), 5 yd
// around it (TEMPSUMMON_TIMED_DESPAWN_OUT_OF_COMBAT 15 s) - their kill credit (Scourge Proxy Chapter II 30670) and the
// destroyers are the quest's objectives; once per reset as in the reference.
// Deviations: SelectNearbyTarget's creature foes are its own summons and the scourge within 20 yd here (the character is
// never its foe); CombatAI's template spells are not cast (melee only).
struct PortLlodGeneric : LocalCreatureAI {
    enum : uint32_t { kSlayer=30593, kDestroyer=30575 };
    uint32_t attackMs=0, summonMs=1;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {summonMs=1;}
    void updateAI(uint32_t diff) override {
        attackMs+=diff;
        if(attackMs>=1500) {
            if(!self->targetGuid) {
                LocalRealmNpc* foe=findNearestCreature(kSlayer,20.f);
                if(!foe)foe=findNearestCreature(kDestroyer,20.f);
                if(foe)attackStart(*self,foe->guid);
            }
            attackMs=0;
        }
        if(summonMs) {
            summonMs+=diff;
            if(summonMs>=8000) {
                const auto around=[&](uint32_t e){summon(e,self->x+float(int(urand(0,10))-5),self->y+float(int(urand(0,10))-5),self->z,0.f,kLocalSummonTimedOutOfCombat,15000);};
                for(int i=0;i<3;++i)around(kSlayer);
                if(urand(0,99)<10)around(kDestroyer);
                summonMs=0;
            }
        }
        if(!updateVictim())return;
        doMeleeAttackIfReady();
    }
};

// port 30891 npc_blessed_banner Northrend/zone_icecrown.cpp
// The Battle For Crusaders' Pinnacle (13141): the Blessed Banner of the Crusade (summoned by the item's Plant Blessed
// Banner 58013 -> event 20082, 600 s) does not move (SetCombatMovement false); at its reset its line and, 3 s later, Crusader
// Lord Dalfors (31003), three Argent Battle-priests (30919) and three Argent Masons (30900) walk up from the road; 15 s later
// Dalfors' two intro lines 5 s apart, then everybody to his post (homes kept there), 5 s later the Lich King's (31013 within
// 100 yd) and Dalfors' battle lines and the waves: a Scourge Drudge (30984) and two Hideous Plaguebringers (30987) or two
// Reanimated Captains (30986) at the masons' spawn points every 10-20 s (the Lich King's lines at waves 3 and 6), each wave
// passive, attacking the banner and aggressive 2 s later; 15 s after the posts the masons' SetData 1 1 (their SmartAI's torch
// phase). After eight waves Halof the Deathbringer (30989) with two drudges; Halof dead, Crusader's Spire Victory (58084:
// QUEST_COMPLETE 13141 at everybody within 12 yd), the scourge gone, Dalfors' victory yell and 10 s later the banner and its
// summons despawn. The banner dead, the same.
// Deviations: Threat Pulse (58113) is not cast (the waves attack the banner by their own start); Crusader's Spire Victory
// credits the characters within 12 yd directly; the scene runs once per banner (its summons stay through an evade).
struct PortBlessedBanner : LocalCreatureAI {
    enum : uint32_t { kDalfors=31003, kPriest=30919, kMason=30900, kCaptain=30986, kDrudge=30984, kPlaguebringer=30987,
                      kHalof=30989, kLichKing=31013, kQuest=13141,
                      evSpawn=1, evIntro1, evIntro2, evIntro3, evMasonAction, evStartFight, evWaveSpawn, evHalof, evEnded };
    static constexpr float kDalforsPos[3][4]={{6458.703f,403.858f,490.498f,3.1205f},{6422.950f,423.335f,510.451f,0.f},{6426.343f,420.515f,508.650f,0.f}};
    static constexpr float kPriestPos[3][2][4]={{{6462.025f,403.681f,489.721f,3.1007f},{6421.480f,423.576f,510.781f,5.7421f}},
        {{6463.969f,407.198f,489.240f,2.2689f},{6419.778f,421.404f,510.972f,5.7421f}},{{6464.371f,400.944f,489.186f,6.1610f},{6423.516f,425.782f,510.774f,5.7421f}}};
    static constexpr float kMasonPos[3][3][4]={{{6462.929f,409.826f,489.392f,3.0968f},{6428.163f,421.960f,508.297f,0.f},{6414.335f,454.904f,511.395f,2.8972f}},
        {{6462.650f,405.670f,489.576f,2.9414f},{6426.250f,419.194f,508.219f,0.f},{6415.014f,446.849f,511.395f,3.1241f}},
        {{6462.646f,401.218f,489.601f,2.7864f},{6423.855f,416.598f,508.305f,0.f},{6417.070f,438.824f,511.395f,3.6651f}}};
    uint64_t dalfors=0,halof=0;std::array<uint64_t,3> priests{},masons{};uint32_t phaseCount=0;bool started=false,finished=false;
    std::vector<uint64_t> scourge;
    using LocalCreatureAI::LocalCreatureAI;
    void initializeAI() override {sightAggro=false;setCombatMovement(false);reset();}
    void reset() override {
        if(started)return;
        started=true;talk(0);
        events.schedule(evSpawn,3000);
    }
    void moveInLineOfSight(uint64_t) override {}
    void justEngagedWith(uint64_t) override {}
    LocalRealmNpc* doSummon(uint32_t e,const float* pos) {
        auto* s=summon(e,pos[0],pos[1],pos[2],pos[3],kLocalSummonCorpseTimed,30000);
        if(s&&(e==kDrudge||e==kCaptain||e==kPlaguebringer||e==kHalof)) {
            scourge.push_back(s->guid);
            s->homeX=kDalforsPos[2][0];s->homeY=kDalforsPos[2][1];s->homeZ=kDalforsPos[2][2];
            s->npcReactState=0;attackStart(*s,guid);
            g.creatureTimedEvent(s->guid,2000,[](Impl&,LocalRealmNpc& m,const std::vector<LocalRealmPlayer*>&){m.npcReactState=2;});
        }
        return s;
    }
    void walk(uint64_t who,const float* to,bool home) {
        auto* m=creatureUnit(who);if(!m||m->dead)return;
        g.npcMovePoint(*m,0,to[0],to[1],to[2]);
        if(home){m->homeX=to[0];m->homeY=to[1];m->homeZ=to[2];}
    }
    void face(uint64_t who,float o,const float* home) {
        auto* m=creatureUnit(who);if(!m||m->dead)return;
        m->orientation=o;m->homeX=home[0];m->homeY=home[1];m->homeZ=home[2];
    }
    void lichKingTalk(uint8_t group){if(auto* lk=findNearestCreature(kLichKing,100.f))talkOf(*lk,group);}
    void despawnAll() {
        for(const auto s:scourge)if(auto* c=creatureUnit(s))despawnOrUnsummon(*c);
        scourge.clear();
        for(const auto s:{dalfors,priests[0],priests[1],priests[2],masons[0],masons[1],masons[2]})if(auto* c=creatureUnit(s))despawnOrUnsummon(*c);
    }
    void justDied(uint64_t) override {despawnAll();despawnOrUnsummon(*self);}
    void updateAI(uint32_t diff) override {
        events.update(diff);
        switch(events.execute()) {
            case evSpawn:
                if(auto* d=doSummon(kDalfors,kDalforsPos[0])){dalfors=d->guid;walk(dalfors,kDalforsPos[1],false);}
                for(int i=0;i<3;++i) {
                    if(auto* pr=doSummon(kPriest,kPriestPos[i][0])){priests[i]=pr->guid;walk(priests[i],kPriestPos[i][1],false);}
                    if(auto* ma=doSummon(kMason,kMasonPos[i][0])){masons[i]=ma->guid;walk(masons[i],kMasonPos[i][1],false);}
                }
                events.schedule(evIntro1,15000);break;
            case evIntro1:if(auto* d=creatureUnit(dalfors))talkOf(*d,0);events.schedule(evIntro2,5000);break;
            case evIntro2:if(auto* d=creatureUnit(dalfors)){d->orientation=6.215f;talkOf(*d,1);}events.schedule(evIntro3,5000);break;
            case evIntro3:
                walk(dalfors,kDalforsPos[2],true);
                for(int i=0;i<3;++i){face(priests[i],5.7421f,kPriestPos[i][1]);walk(masons[i],kMasonPos[i][2],true);}
                events.schedule(evStartFight,5000);events.schedule(evMasonAction,15000);break;
            case evMasonAction:
                for(int i=0;i<3;++i)if(auto* m=creatureUnit(masons[i])){m->orientation=kMasonPos[i][2][3];setDataOn(*m,1,1);} // their SmartAI's torch phase
                break;
            case evStartFight:
                lichKingTalk(0);if(auto* d=creatureUnit(dalfors))talkOf(*d,2);
                events.schedule(evWaveSpawn,1000);break;
            case evWaveSpawn:
                if(phaseCount==3)lichKingTalk(1);else if(phaseCount==6)lichKingTalk(2);
                doSummon(kDrudge,kMasonPos[2][0]);
                if(urand(0,1)==0){doSummon(kPlaguebringer,kMasonPos[0][0]);doSummon(kPlaguebringer,kMasonPos[1][0]);}
                else {doSummon(kCaptain,kMasonPos[0][0]);doSummon(kCaptain,kMasonPos[1][0]);}
                ++phaseCount;
                events.schedule(phaseCount<8?evWaveSpawn:evHalof,10000+urand(0,10000));break;
            case evHalof:
                lichKingTalk(3);
                doSummon(kDrudge,kMasonPos[0][0]);doSummon(kDrudge,kMasonPos[1][0]);
                if(auto* h=doSummon(kHalof,kDalforsPos[0]))halof=h->guid;
                break;
            case evEnded:despawnAll();despawnOrUnsummon(*self);return;
            default:break;
        }
        if(phaseCount==8&&halof&&!finished) {
            auto* h=creatureUnit(halof);
            if(!h||h->dead) {
                finished=true;
                // Crusader's Spire Victory (58084): QUEST_COMPLETE 13141 at the units within 12 yd (TARGET_UNIT_SRC_AREA_ENTRY).
                for(const auto* p:players())if(p&&!p->dead&&p->mapId==self->mapId&&p->instanceId==self->instanceId&&
                    distance2(p->x,p->y,p->z,self->x,self->y,self->z)<=12.f*12.f)
                    g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|kQuest,0,1});
                for(const auto s:scourge)if(auto* c=creatureUnit(s))despawnOrUnsummon(*c);
                scourge.clear();
                if(auto* d=creatureUnit(dalfors))talkOf(*d,3);
                events.schedule(evEnded,10000);
            }
        }
    }
};

// port 24786 Reef Bull (smart_scripts 24786: SPELLHIT 44454 -> INVOKER_CAST 44456, despawn)
// The Way to His Heart... (11472): the Tasty Reef Fish (44454, patch_quest_catalog.py PORT_HIT_SPELLS) thrown at a Reef
// Bull - the thrower casts Summon Attracted Reef Bull 44456 (24804 at the bull's place, TARGET_DEST_TARGET_ANY; the character's
// summon, 5 min) and the bull goes away (SMART_ACTION_FORCE_DESPAWN).
struct PortReefBull : LocalCreatureAI {
    enum : uint32_t { kTastyReefFish=44454, kAttractedReefBull=24804 };
    using LocalCreatureAI::LocalCreatureAI;
    void spellHit(uint64_t caster,uint32_t spell) override {
        if(spell!=kTastyReefFish||!playerUnit(caster))return;
        summonByPlayer(caster,kAttractedReefBull,self->x,self->y,self->z,self->orientation,3,300000);
        despawnOrUnsummon(*self);
    }
};

// port 24914 npc_sorlof Northrend/zone_howling_fjord.cpp
/// 4.1900 npc_sorlof (ScriptedAI; his ScriptName since the pin's updates replaced his SmartAI rows): no health regeneration.
/// SetData(DATA_SORLOF_TAKE_PATH, path) walks him along that waypoint_data path node by node (walk or run as each node says),
/// milling about (MoveRandom 10) at its end, his regeneration back only on the return path 1032785. His death: Sorlof's
/// Booty (45070: the chest 187238 for 240 s) and SetData(DATA_SORLOF_SLAIN) on The Big Gun within 200 yd (its SmartAI says
/// the booty line). Deviations: the paths come from go_sister_mercy's EventInform (the Sister Mercy's departures), which the
/// realm's transports do not raise - he stays at his spawn, where the quest's kill and booty work alike; the booty chest is
/// placed at his corpse (45070's TARGET_DEST_CASTER_SUMMON spot is beside him).
struct PortSorlof : LocalCreatureAI {
    enum : uint32_t { kBigGun=24992, kBooty=187238, kPathReturn=1032785 };
    uint32_t path=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {path=0;self->npcRegenDisabled=true;}
    void setData(uint32_t id,uint32_t value) override {
        if(id!=1||!value)return;
        path=value;self->npcRegenDisabled=value!=kPathReturn;
        moveWaypoint(value,false);
    }
    void pathEndReached(uint32_t) override {moveRandomOf(me(),10.f);}
    void justDied(uint64_t) override {
        summonGameObject(kBooty,me().x,me().y,me().z,me().orientation,240000); // Sorlof's Booty 45070
        if(auto* gun=findNearestCreature(kBigGun,200.f))setDataOn(*gun,1,1);    // DATA_SORLOF_SLAIN
    }
    void updateAI(uint32_t) override {if(updateVictim())doMeleeAttackIfReady();}
};

// port 24210 riven_widow_cocoon Northrend/zone_howling_fjord.cpp
/// 4.1900 the Riven Widow Cocoon's SmartAI (smartPort) with spell_q11296_rivenwood_captives, both from the pin's updates: its death
/// casts Rivenwood Captives: Player On Quest (43287) when its killer has Rivenwood Captives 11296 incomplete or complete
/// (conditions 22 / 24210 / 1: CONDITION_QUESTSTATE mask 10), else Player Not On Quest (43288). The script: on quest, one
/// time in two Summon Freed Mist Whisper Scout (43289: 24211 for 60 s) and RewardPlayerAndGroupAtEvent(24211) for the killer
/// (its party within 74 yd); otherwise one of Summon Baby Riven Widows (43275: four 24219) ... Summon Winterskorn Oracle
/// (43285), 60 s each, at the cocoon.
struct PortRivenWidowCocoon : LocalCreatureAI {
    static constexpr uint32_t kQuest=11296,kScout=24211;
    static constexpr uint32_t kHostile[11][2]={{24219,4},{23959,1},{24026,1},{23990,1},{23989,1},{23991,1},{24073,1},{23666,1},{23662,1},{23661,1},{23669,1}};
    using LocalCreatureAI::LocalCreatureAI;
    static bool onQuest(const LocalRealmPlayer& p) {
        return std::any_of(p.quests.begin(),p.quests.end(),[](const LocalQuestProgress& q){
            return q.id==kQuest&&(q.status==LocalQuestStatus::Active||q.status==LocalQuestStatus::Complete);});
    }
    void summonAtMe(uint32_t entry_,uint32_t count) {
        for(uint32_t i=0;i<count;++i)summon(entry_,me().x,me().y,me().z,me().orientation,kLocalSummonTimed,60000);
    }
    void justDied(uint64_t killer) override {
        auto* p=playerUnit(killer);
        if(p&&onQuest(*p)&&urand(0,1)) {
            summonAtMe(kScout,1);
            const auto group=g.partyOf(p->guid);
            for(auto* m:players())if(m&&(m==p||(group&&g.partyOf(m->guid)==group&&!m->dead&&m->mapId==p->mapId&&m->instanceId==p->instanceId&&
               distance2(m->x,m->y,m->z,p->x,p->y,p->z)<=74.f*74.f)))g.npcKillCredit(*m,kScout);
            return;
        }
        const auto& h=kHostile[urand(0,10)];
        summonAtMe(h[0],h[1]);
    }
};

// port 24804 npc_attracted_reef_bull Northrend/zone_howling_fjord.cpp
// the Attracted Reef Bull (NullCreatureAI): summoned, it walks to its summoner; a Tasty Reef Fish at it sends it to the
// thrower. When a walk ends with a living Reef Cow (24797) within 5 yd, both cast the Love visual 44460 (not shown) and leave
// 10 s later, and the summoner casts Quest Credit 44463 (QUEST_COMPLETE 11472: AreaExploredOrEventHappens for that character).
// NOT kept: SetDisableGravity.
struct PortAttractedReefBull : LocalCreatureAI {
    enum : uint32_t { kTastyReefFish=44454, kReefCow=24797, kQuest=11472 };
    bool done=false;uint32_t leaveMs=0;uint64_t cowGuid=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {}
    void isSummonedBy(uint64_t summoner) override {
        float x,y,z;if(unitPosition(summoner,x,y,z))movePoint(0,x,y,z);
    }
    void spellHit(uint64_t caster,uint32_t spell) override {
        if(spell!=kTastyReefFish||done)return;
        float x,y,z;if(unitPosition(caster,x,y,z))movePoint(0,x,y,z);
    }
    void movementInform(uint32_t,uint32_t) override {
        if(done)return;
        auto* cow=findNearestCreature(kReefCow,5.f,true);if(!cow)return;
        done=true;leaveMs=10000;cowGuid=cow->guid;
        if(auto* p=playerUnit(self->npcSummoner))
            g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|(kQuest&~(kLocalPendingQuestEvent|kLocalPendingQuestFail)),0,1});
    }
    void updateAI(uint32_t diff) override {
        if(!done||!leaveMs)return;
        if(leaveMs>diff){leaveMs-=diff;return;}
        leaveMs=0;
        if(auto* cow=creatureUnit(cowGuid);cow&&!cow->dead)despawnOrUnsummon(*cow);
        despawnOrUnsummon(*self);
    }
};

// port 29560 npc_lord_arete Northrend/zone_icecrown.cpp
// Second Chances (12847, its ender) and 12852 (its starter): Arete's Gate's Lord-Commander Arete (patch_quest_catalog.py
// SCRIPTED_ITEM_RECORDS 26560 summons him 3 s after the gate). InitializeAI: no npc flags, walking, passive; START (1 s): line 0,
// then to 3 yd before the nearest dead Archbishop Landgren (29542) within 100 yd - none: he
// leaves at once. 5 s later line 1; 8 s later Landgren's Soul (29572, Summon Landgren's Soul 12600 at the
// corpse - here Arete's own summon at the corpse's spot), hidden; 3 s later shown and 5 yd above the corpse; then the scene's
// lines (Arete 2-6, the soul 0-4) at the C++'s intervals; the soul leaves 2 s after its last line; SCENE_10:
// UNIT_NPC_FLAG_QUESTGIVER, line 6, gone 60 s later. NOT KEPT: the visual casts (Teleport Effect 52096, Soul Coax 22966, Soul
// Wrack 27765 at the soul twice and its interrupt), the soul's flight and its Drown visual (64462), setActive.
struct PortLordArete : LocalCreatureAI {
    enum : uint32_t { kLandgren=29542, kLandgrenSoul=29572 };
    uint32_t step=0,timerMs=0,soulGoneMs=0,goneMs=0;uint64_t landgrenGuid=0,soulGuid=0;
    using LocalCreatureAI::LocalCreatureAI;
    void initializeAI() override {
        step=1;timerMs=1000;soulGoneMs=goneMs=0;landgrenGuid=soulGuid=0;
        setNpcFlags(0);self->npcWalking=true;setReactState(0);
    }
    void next(uint32_t s,uint32_t ms){step=s;timerMs=ms;}
    void updateAI(uint32_t diff) override {
        if(soulGoneMs) {
            if(soulGoneMs>diff)soulGoneMs-=diff;
            else {soulGoneMs=0;if(auto* soul=creatureUnit(soulGuid))despawnOrUnsummon(*soul);}
        }
        if(goneMs){if(goneMs>diff)goneMs-=diff;else{goneMs=0;despawnOrUnsummon(*self);}return;}
        if(!step)return;
        if(timerMs>diff){timerMs-=diff;return;}
        auto* soul=creatureUnit(soulGuid);
        switch(step) {
            case 1:
                talk(0);
                if(auto* landgren=findNearestCreature(kLandgren,100.f,false)) {
                    landgrenGuid=landgren->guid;
                    const float o=std::atan2(self->y-landgren->y,self->x-landgren->x);
                    movePoint(1,landgren->x+std::cos(o)*3,landgren->y+std::sin(o)*3,landgren->z);
                    next(2,5000);
                } else {step=0;despawnOrUnsummon(*self);}
                break;
            case 2:talk(1);next(3,8000);break;
            case 3:
                if(auto* landgren=creatureUnit(landgrenGuid))
                    if(auto* s=summon(kLandgrenSoul,landgren->x,landgren->y,landgren->z,landgren->orientation,kLocalSummonTimed,120000)) {
                        soulGuid=s->guid;s->npcHidden=true;
                    }
                next(4,3000);break;
            case 4:if(soul)soul->npcHidden=false;next(5,6000);break;
            case 5:if(soul){soul->z+=5.f;talkOf(*soul,0);}next(6,5000);break;
            case 6:talk(2);next(7,5000);break;
            case 7:if(soul)talkOf(*soul,1);next(8,3000);break;
            case 8:talk(3);next(9,6000);break;
            case 9:if(soul)talkOf(*soul,2);next(10,4000);break;
            case 10:talk(4);next(11,4000);break;
            case 11:if(soul)talkOf(*soul,3);next(12,8000);break;
            case 12:talk(5);next(13,6000);break;
            case 13:if(soul){talkOf(*soul,4);soulGoneMs=2000;}next(14,3000);break;
            case 14:
                step=0;setNpcFlags(2); // UNIT_NPC_FLAG_QUESTGIVER
                talk(6);goneMs=60000; // DespawnOrUnsummon(60s)
                break;
        }
    }
};

// port 21847 npc_fel_guard_hound Outland/zone_hellfire_peninsula.cpp
// Shizzle's Flyer (Shizz Work 10629): the Fel Guard Hound the quest's Fel Guard Hound whistle summons (37690) checks every
// 5 s for a dead Deranged Helboar (16863) within 10 yd it has not used yet and runs to it; arriving, the corpse is removed and it
// casts Summon Poo 37688 - the Felhound Poo (184980, GAMEOBJECT_TYPE_CHEST, loot 21311 with the Shredder Keys 30794) placed
// behind it (TARGET_DEST_CASTER_BACK, 60 s) - then follows its owner again. Its owner without 10629 makes it leave.
// NOT kept: the check that it is not already casting Summon Poo (the spell is instant here).
struct PortFelGuardHound : LocalCreatureAI {
    enum : uint32_t { kDerangedHelboar=16863, kFelhoundPoo=184980, kQuest=10629 };
    uint32_t checkMs=5000;uint64_t helboarGuid=0;bool running=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {checkMs=5000;helboarGuid=0;running=false;}
    void movementInform(uint32_t type,uint32_t id) override {
        (void)type;if(id!=1||!running)return;
        running=false;
        if(auto* boar=creatureUnit(helboarGuid);boar&&boar->dead) {
            if(boar->npcCorpseMs)boar->npcCorpseMs=1; // Creature::RemoveCorpse
            constexpr float back=3.14159265f,dist=1.5f;
            summonGameObject(kFelhoundPoo,self->x+dist*std::cos(self->orientation+back),self->y+dist*std::sin(self->orientation+back),
                             self->z,self->orientation,60000);
        }
        if(self->npcSummoner)moveFollow(self->npcSummoner,1.f,3.14159265f/2);
    }
    void updateAI(uint32_t diff) override {
        if(checkMs>diff){checkMs-=diff;return;}
        checkMs=5000;
        if(auto* boar=findNearestCreature(kDerangedHelboar,10.f,false);boar&&boar->guid!=helboarGuid&&!running) {
            helboarGuid=boar->guid;running=true;movePoint(1,boar->x,boar->y,boar->z);
        }
        if(auto* owner=playerUnit(self->npcSummoner)) {
            const bool has=std::any_of(owner->quests.begin(),owner->quests.end(),[](const LocalQuestProgress& q){return q.id==kQuest;});
            if(!has)despawnOrUnsummon(*self);
        }
    }
};

// port 22923 npc_simon_bunny Outland/zone_blades_edge_mountains.cpp
// the Apexis relic minigame (An Apexis Relic 11058, The Relic's Emanation 11080, Guardian of the Monument 11059): the bunny
// the relic's gossip summons (go_apexis_relic, LocalGameplay::Impl::apexisRelicSelect) gets SetGUID(character, large) and plays
// the colour game. ROUND_FINISHED gives the level's reward and sets up the next round after 1 s (level 10 ends the game);
// SETUP_PRE_GAME draws level+1 random colours and PLAY_SEQUENCE plays them 1.5 s apart, then listens: GAME_TICK every 3 s, and
// after more ticks than the level TOO_LONG counts as a wrong sequence. Each pressed cluster (go_simon_cluster ->
// simonClusterUse: SetData with the cluster, mapped by its display as StartGame maps the four nearest clusters) plays its
// colour; a wrong colour is a punishment and the round again, the full sequence the next level. Rewards at level 6 / 8 / 10:
// Apexis Vibrations / Emanations / Enlightenment (40310 / 40311 / 40312) - their QUEST_COMPLETE effects (11058; 11058 and
// 11080) the character's AreaExploredOrEventHappens; on a monument level 6 is the punishment. Punishment on a relic: one more
// fail and Bad Press (41241 -> 40065 with fails x 33 % of the character's maximum health, SpellHitTarget's CastCustomSpell),
// four fails end the game; on a monument the Apexis Guardian (22275, TIMED_DESPAWN_OUT_OF_COMBAT 20 s) attacks the character
// and the game ends. Every 2 s a dead character ends it, one 2 x searchDistance away (2D) is punished and ends it. The end
// (ResetNode) plays the disable sound and the bunny goes 1 s later. The colour sounds (11588-11591, 11758) are played; NOT
// kept: the colour visuals at the clusters (40244-40247 / 40176-40179: ACTIVATE_OBJECT animations and the glowing aura
// objects), the tick / level visuals (40391, 40436, 40387), the clusters' and relic's NOT_SELECTABLE flags (a running game is
// what lets a cluster be used, and what keeps the relic's option from starting another), the rewards' buff auras (40623 /
// 40625 / 40626, dummy auras with force casts) and the bunny's flight and teleports above the relic.
struct PortSimonBunny : LocalCreatureAI {
    enum : uint32_t { kGuardian=22275, kQuestRelic=11058, kQuestEmanation=11080, kBadPress=40065, kSoundDisable=11758 };
    enum : uint32_t { evSetupPreGame=1, evPlaySequence=2, evPlayerCheck=4, evTooLong=5, evGameTick=6, evRoundFinished=7 };
    enum : uint8_t { kBlue=0, kRed=1, kGreen=2, kYellow=3, kNone=4 };
    LocalBossEventMap events;bool large=false,listening=false,ended=false;uint8_t level=0,fails=0,ticks=0;uint64_t playerGuid=0;
    float searchDistance=5.f;std::vector<uint8_t> sequence,playable,pressed;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {}
    void justEngagedWith(uint64_t) override {}
    static uint8_t colourOf(uint32_t display) {
        switch(display) {
            case 7369:case 7364:return kBlue;
            case 7373:case 7366:return kRed;
            case 7371:case 7365:return kGreen;
            case 7375:case 7367:return kYellow;
            default:return kNone;
        }
    }
    void playColour(uint8_t colour) {
        static constexpr uint32_t kSounds[4]={11588,11590,11589,11591}; // SOUND_BLUE, _RED, _GREEN, _YELLOW
        if(colour<4)g.npcPlayDirectSound(self->guid,self->mapId,self->instanceId,self->x,self->y,self->z,kSounds[colour],nullptr,players());
    }
    void setGuid(uint64_t guid,int32_t id) override { // StartGame
        large=id!=0;playerGuid=guid;listening=false;ended=false;level=fails=ticks=0;
        searchDistance=large?13.f:5.f;sequence.clear();playable.clear();pressed.clear();
        events.reset();events.schedule(evRoundFinished,1000);events.schedule(evPlayerCheck,2000);
    }
    void resetNode() {
        if(ended)return;
        ended=true;listening=false;events.reset();
        g.npcPlayDirectSound(self->guid,self->mapId,self->instanceId,self->x,self->y,self->z,kSoundDisable,nullptr,players());
        self->npcDespawnPending=true;self->npcDespawnDelayMs=1000;
    }
    void questComplete(uint32_t quest) { // Spell::EffectQuestComplete: AreaExploredOrEventHappens of the character
        if(auto* p=playerUnit(playerGuid))
            g.pendingScriptCommits.push_back({p->guid,kLocalPendingQuestEvent|(quest&~(kLocalPendingQuestEvent|kLocalPendingQuestFail)),0,1});
    }
    void punish() {
        auto* p=playerUnit(playerGuid);
        if(large) {
            if(p)if(auto* guardian=summon(kGuardian,self->x,self->y,self->z,0.f,kLocalSummonTimedOutOfCombat,20000))attackStart(*guardian,p->guid);
            resetNode();return;
        }
        ++fails;
        if(p&&!p->dead) { // Bad Press 41241's hit: 40065 with fails x 0.33 x maximum health
            const uint32_t damage=uint32_t(float(fails)*0.33f*float(p->maxHealth));
            if(damage)g.npcAuraDamage(*self,*p,kBadPress,1,damage,players(),false);
        }
        if(fails>=4)resetNode();
    }
    void reward() { // GiveRewardForLevel
        if(level==6){if(large){punish();return;}questComplete(kQuestRelic);}
        else if(level==8||level==10){questComplete(kQuestRelic);questComplete(kQuestEmanation);}
    }
    void roundFinished() {
        listening=false;
        reward();
        if(ended)return;
        if(level==10)resetNode();
        else events.schedule(evSetupPreGame,1000);
    }
    void wrongSequence(){punish();if(!ended)roundFinished();}
    void setData(uint32_t display,uint32_t) override {
        if(!listening||ended)return;
        const uint8_t colour=colourOf(display);
        playColour(colour);
        pressed.push_back(colour);
        bool correct=pressed.size()<=sequence.size();
        for(size_t i=0;correct&&i<pressed.size();++i)if(pressed[i]!=sequence[i])correct=false;
        if(correct&&pressed.size()==sequence.size()){++level;roundFinished();}
        else if(!correct)wrongSequence();
    }
    bool checkPlayer() {
        auto* p=playerUnit(playerGuid);
        if(!p||p->dead||p->mapId!=self->mapId)return false;
        const float dx=p->x-self->x,dy=p->y-self->y;
        if(dx*dx+dy*dy>=4.f*searchDistance*searchDistance){punish();return false;}
        return true;
    }
    void updateAI(uint32_t diff) override {
        if(ended)return;
        events.update(diff);
        switch(events.execute()) { // one event per update, as EventMap::ExecuteEvent in the reference's switch
            case evPlayerCheck:if(!checkPlayer())resetNode();else events.schedule(evPlayerCheck,2000);break;
            case evSetupPreGame:
                sequence.clear();
                for(uint8_t i=0;i<=level;++i)sequence.push_back(uint8_t(urand(0,3)));
                for(const auto c:sequence)playable.push_back(c);
                events.cancel(evGameTick);events.schedule(evPlaySequence,1000);break;
            case evPlaySequence:
                if(!playable.empty()){playColour(playable.front());playable.erase(playable.begin());events.schedule(evPlaySequence,1500);}
                else{listening=true;pressed.clear();ticks=0;events.schedule(evGameTick,3000);}
                break;
            case evGameTick:
                if(ticks>level)events.schedule(evTooLong,500);
                else events.schedule(evGameTick,3000);
                ++ticks;break;
            case evTooLong:wrongSequence();break;
            case evRoundFinished:roundFinished();break;
            default:break;
        }
    }
};

// port 9528 npcs_riverbreeze_and_silversky Kalimdor/zone_felwood.cpp
// port 9529 npcs_riverbreeze_and_silversky Kalimdor/zone_felwood.cpp
// Arathandris Silversky (9528) and Maybess Riverbreeze (9529): their OnGossipHello shows the quest list and, to a
// character who has been rewarded Cleansing Felwood (4101 Alliance / 4102 Horde) and holds no Cenarion Beacon 11511 (bank
// included), the option "I need a Cenarion beacon." (menu 2208 / 21400 option 0) on text 2848 / 2849; otherwise the
// faction's text (Silversky: 2845 to the Horde, 2844 to the Alliance; Riverbreeze: 2843 to the Alliance, 2842 to the
// Horde). Choosing it closes the menu and the creature casts Cenarion Beacon 15120 at the character, whose only effect is
// SPELL_EFFECT_CREATE_ITEM 11511 x1 (Spell.dbc) - stored directly here.
struct PortRiverbreezeSilversky : LocalCreatureAI {
    enum : uint32_t { kSilversky=9528, kRiverbreeze=9529, kBeacon=11511, kQuestA=4101, kQuestH=4102,
                      kMenuSilversky=2208, kMenuRiverbreeze=21400, kOptionBeacon=0 };
    using LocalCreatureAI::LocalCreatureAI;
    static bool rewarded(const LocalRealmPlayer& p,uint32_t q){return std::binary_search(p.completedQuestIds.begin(),p.completedQuestIds.end(),q);}
    bool gossipHello(uint64_t player) override {
        auto* p=playerUnit(player);if(!p)return false;
        const bool silversky=entry==kSilversky;
        const uint32_t menu=silversky?kMenuSilversky:kMenuRiverbreeze;
        if(rewarded(*p,silversky?kQuestA:kQuestH)) {
            const uint32_t text=silversky?2848u:2849u;
            if(!localPlayerItemCount(*p,kBeacon,true))sendGossipPage(*p,menu,{uint16_t(kOptionBeacon)},text,true);
            else sendGossipPage(*p,menu,{},text,true);
        } else {
            const bool alliance=localPlayerAlliance(*p);
            const uint32_t text=silversky?(alliance?2844u:2845u):(alliance?2843u:2842u);
            sendGossipPage(*p,menu,{},text,true);
        }
        return true;
    }
    void gossipSelect(uint64_t player,uint32_t menu,uint32_t option) override {
        auto* p=playerUnit(player);if(!p)return;
        if((menu!=kMenuSilversky&&menu!=kMenuRiverbreeze)||option!=kOptionBeacon)return;
        g.gossipClose(*p); // CloseGossipMenuFor
        if(addItem(*p,*g.content,kBeacon,1))questStatus(*p,*g.content); // CastSpell(player, SPELL_CENARION_BEACON 15120)
    }
};

// port 20021 npc_nether_drake Outland/zone_blades_edge_mountains.cpp
// P15 What Came First, the Drake or the Egg? (10609): the Nether Drake Egg's (184867) SmartGameObjectAI GOSSIP_HELLO summons the
// Nether Whelp (20021); the Temporal Phase Modulator's 37573 hit (the item's useTarget) - SpellHit by a player (311-347): the
// creature becomes entry_list[rand() % 3] of Proto-Nether Drake 21821, Adolescent 21817, Mature 21820, Nihil the Banished 21823
// (the next one when that is its own entry; UpdateEntry with its level: Creature::SelectLevel's full health) and attacks the
// caster - or, as Nihil, evades and turns NON_ATTACKABLE; a Nihil hit says SAY_NIHIL_INTERRUPT and is attackable again.
// Nihil's UpdateAI (351-387): every 5 s SAY_NIHIL_1-4, then NOT_SELECTABLE and the point 50 yd east and up, whose
// MovementInform (point 0, 306-317) kills it and removes the corpse. In combat Intangible Presence 36513 (15-30 s), Mana Burn
// 38884 at a mana user (8-16 s), Arcane Blast 38881 (2.5-7.5 s), melee. The texts are not in the database (the script's own
// note): the talks say nothing. MoveInLineOfSight (291-297): no attack on sight while NON_ATTACKABLE.
struct PortNetherDrake : LocalCreatureAI {
    enum : uint32_t { kWhelp=20021, kProto=21821, kAdolescent=21817, kMature=21820, kNihil=21823, kPhaseModulator=37573,
                      kArcaneBlast=38881, kManaBurn=38884, kIntangiblePresence=36513, kSayInterrupt=4 };
    bool nihil=false;uint32_t speechMs=3000,speechPhase=0,arcaneMs=7500,manaBurnMs=10000,presenceMs=15000;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {nihil=false;speechMs=3000;speechPhase=0;arcaneMs=7500;manaBurnMs=10000;presenceMs=15000;}
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||id!=0)return;
        g.npcKillSelf(me(),players());
        despawnOrUnsummon(me());
    }
    void spellHit(uint64_t caster,uint32_t spell) override {
        if(spell!=kPhaseModulator||!playerUnit(caster))return;
        static constexpr uint32_t kList[4]{kProto,kAdolescent,kMature,kNihil};
        uint32_t cid=urand(0,2); // rand() % (4 - 1)
        if(kList[cid]==me().entry)++cid;
        if(me().entry==kNihil){talk(kSayInterrupt);setUnitFlag(kLocalUnitFlagNonAttackable,false);nihil=false;}
        if(!g.content->npc(kList[cid]))return; // UpdateEntry fails without the template
        g.npcUpdateTemplate(me(),kList[cid],true);me().health=me().maxHealth; // Creature::SelectLevel: SetHealth(health)
        sightAggro=true;
        if(kList[cid]==kNihil){enterEvadeModeOf(me());setUnitFlag(kLocalUnitFlagNonAttackable,true);nihil=true;sightAggro=false;}
        else attackStart(me(),caster);
    }
    void updateAI(uint32_t diff) override {
        if(nihil) {
            if(speechMs<=diff) {
                if(speechPhase<4)talk(uint8_t(speechPhase));
                else if(speechPhase==4) {
                    setUnitFlag(kLocalUnitFlagNotSelectable,true);
                    movePoint(0,me().x+50.f,me().y,me().z+50.f); // take off to location above
                }
                if(speechPhase<=4)++speechPhase;
                speechMs=5000;
            } else speechMs-=diff;
            return;
        }
        if(!updateVictim())return;
        if(presenceMs<=diff){doCastVictim(kIntangiblePresence);presenceMs=15000+urand(0,14999);}else presenceMs-=diff;
        if(manaBurnMs<=diff) {
            if(auto* p=playerUnit(victim());p&&p->resourceType==LocalResourceType::Mana)doCast(p->guid,kManaBurn);
            manaBurnMs=8000+urand(0,7999);
        } else manaBurnMs-=diff;
        if(arcaneMs<=diff){doCastVictim(kArcaneBlast);arcaneMs=2500+urand(0,4999);}else arcaneMs-=diff;
        doMeleeAttackIfReady();
    }
};

// port 3057 npc_cairne_bloodhoof Kalimdor/zone_thunder_bluff.cpp
// P15 Cairne Bloodhoof. sGossipSelect (49-55): action 0 - the first option of his page, the gossip_menu_option (5851, 0)
// "Chief Bloodhoof, this may sound like an odd request..." shown while Cairne's Hoofprint (925, Children's Week) is taken
// (conditions 15 5851 0: CONDITION_QUEST_TAKEN) - makes the character cast Cairne's Hoofprint 23123 at itself (CREATE_ITEM
// 18643, the quest item); the option's own action menu 5852 follows as the default gossip does. UpdateAI (61-126): Berserker
// Charge 16636 at a random target (30 s, then 25 s), Cleave 16044 (5 s, then 7 s), Mortal Strike 16856 (10 s, then 15 s),
// Thunderclap 23931 (15 s, then 15 s) and Uppercut 22916 (10 s, then 20 s) at the victim, melee. NOT KEPT: JustDied's
// DoRewardPlayersInArea (the honor of a faction leader's kill).
struct PortCairneBloodhoof : LocalCreatureAI {
    enum : uint32_t { kBerserkerCharge=16636, kCleave=16044, kMortalStrike=16856, kThunderclap=23931, kUppercut=22916, kHoofprint=18643 };
    uint32_t chargeMs=30000,cleaveMs=5000,mortalMs=10000,thunderMs=15000,uppercutMs=10000;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {chargeMs=30000;cleaveMs=5000;mortalMs=10000;thunderMs=15000;uppercutMs=10000;}
    void gossipSelect(uint64_t player,uint32_t,uint32_t option) override {
        if(option!=0)return;
        auto* p=playerUnit(player);if(!p)return;
        if(addItem(*p,*g.content,kHoofprint,1))questStatus(*p,*g.content); // player->CastSpell(player, SPELL_CAIRNES_HOOFPRINT)
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(chargeMs<=diff){doCastRandomTarget(kBerserkerCharge,0,0.f,false);chargeMs=25000;}else chargeMs-=diff;
        if(uppercutMs<=diff){doCastVictim(kUppercut);uppercutMs=20000;}else uppercutMs-=diff;
        if(thunderMs<=diff){doCastVictim(kThunderclap);thunderMs=15000;}else thunderMs-=diff;
        if(mortalMs<=diff){doCastVictim(kMortalStrike);mortalMs=15000;}else mortalMs-=diff;
        if(cleaveMs<=diff){doCastVictim(kCleave);cleaveMs=7000;}else cleaveMs-=diff;
        doMeleeAttackIfReady();
    }
};

// port 21469 npc_daranelle Outland/zone_blades_edge_mountains.cpp
// P15 Daranelle (Scratches 10556). MoveInLineOfSight (450-468): a character within 10 yd under Lashh'an Channel (36904, the
// Fistful of Feathers' aura) with a Kaliri Totem (21468) within 10 yd of it - Talk(SAY_SPELL_INFLUENCE) to the character, a
// triggered Dispelling Analysis (37028) at it - KILL_CREDIT2 21511 ([DND]Kaliri Aura Dispel) and spell_scripts' REMOVE_AURA
// 36904 - and the totem's DespawnOrUnsummon(2s). The aura is read as the character's own living totem of that cast (both come
// from the one 36904 cast and last its 10 min; patch_quest_catalog.py SCRIPTED_ITEM_RECORDS 36904), so the REMOVE_AURA ends the
// character's own totems with it. Reset / JustEngagedWith do nothing; ScriptedAI's MoveInLineOfSight attacks nobody (friendly).
struct PortDaranelle : LocalCreatureAI {
    enum : uint32_t { kLashhanChannel=36904, kKaliriTotem=21468, kAuraDispelCredit=21511 };
    using LocalCreatureAI::LocalCreatureAI;
    static bool liveTotem(const LocalRealmNpc& m){return m.entry==kKaliriTotem&&!m.dead&&!m.npcUnsummoned&&!m.npcDespawned;}
    void moveInLineOfSight(uint64_t who) override {
        auto* p=playerUnit(who);
        if(!p||distance2(p->x,p->y,p->z,self->x,self->y,self->z)>10.f*10.f)return; // me->IsWithinDistInMap(who, 10.0f)
        if(std::none_of(g.npcs.begin(),g.npcs.end(),[&](const LocalRealmNpc& m){ // who->HasAura(SPELL_LASHHAN_CHANNEL)
               return liveTotem(m)&&m.npcSummoner==p->guid&&m.npcSummonSpellId==kLashhanChannel;}))return;
        LocalRealmNpc* bird=nullptr;float best=10.f*10.f; // who->FindNearestCreature(NPC_KALIRI_TOTEM, 10.0f)
        for(auto& m:g.npcs) {
            if(!liveTotem(m)||m.mapId!=p->mapId||m.instanceId!=p->instanceId)continue;
            const float d=distance2(p->x,p->y,p->z,m.x,m.y,m.z);
            if(d<=best){best=d;bird=&m;}
        }
        if(!bird)return;
        talk(0,p->guid);                       // Talk(SAY_SPELL_INFLUENCE, who)
        g.npcKillCredit(*p,kAuraDispelCredit); // DoCast(who, SPELL_DISPELLING_ANALYSIS, true): KILL_CREDIT2 21511
        for(auto& m:g.npcs)                    // its REMOVE_AURA 36904 (the character's own totems), bird->DespawnOrUnsummon(2s)
            if(liveTotem(m)&&((m.npcSummoner==p->guid&&m.npcSummonSpellId==kLashhanChannel)||&m==bird))
                m.npcSummonTimerMs=std::min(m.npcSummonTimerMs,&m==bird?2000u:1u);
        LOG_INFO("[LOCAL_QUEST] daranelle analysis player=",p->guid," totem=",bird->guid);
    }
    void updateAI(uint32_t) override {}
};

// ---------------------------------------------------------------------------------------------------------------------
// P15 Battle of the Crimson Watch (10781): zone_shadowmoon_valley.cpp npc_lord_illidan_stormrage (22083), npc_illidari_spawn
// (22075 Soldier, 22074 Mind Breaker, 19797 Highlord) and npc_torloth_the_magnificent (22076). The Crystal Prison's quest accept
// (go_crystal_prison::OnQuestAccept, src/game/local_gameplay.cpp) hands the invisible Illidan the character and starts the event:
// four waves (9 Soldiers, 2 Mind Breakers, 4 Highlords, Torloth) at 10 s, the next only once none of the last is alive; the spawns
// walk to the character (the Soldiers' display is rolled between the Felguard 18654 and the Dreadlord 19991 as the script does);
// Torloth's cinematic - six steps (2, 7, 3, 2, 1, 3 s) - ends with him on the character, and his death is the quest's
// GroupEventHappens. The event fails (Player::FailQuest) for a character 65 yd away from Illidan or dead - and for the whole group
// when every member is gone or dead - and Illidan evades (resets to invisible and idle).
// NOT kept: Torloth's kneel stand state and the pointing emote (presentation); the scripts' rand() % n rolls are the realm's urand.
struct PortLordIllidan : LocalCreatureAI {
    enum : uint32_t { kQuest=10781, kRadius=65 };
    struct Wave{uint8_t count,used;uint32_t creature,spawnMs,yellMs;};
    struct Spot{float x,y,z,o;};
    static constexpr Wave kWaves[4]={{9,0,22075,10000,7000},{2,9,22074,10000,7000},{4,11,19797,10000,7000},{1,15,22076,10000,7000}};
    static constexpr Spot kSpots[16]={{-4615.8556f,1342.2532f,139.9f,1.612f},{-4598.9365f,1377.3182f,139.9f,3.917f},
        {-4598.4697f,1360.8999f,139.9f,2.427f},{-4589.3599f,1369.1061f,139.9f,3.165f},{-4608.3477f,1386.0076f,139.9f,4.108f},
        {-4633.1889f,1359.8033f,139.9f,0.949f},{-4623.5791f,1351.4574f,139.9f,0.971f},{-4607.2988f,1351.6099f,139.9f,2.416f},
        {-4633.7764f,1376.0417f,139.9f,5.608f},{-4600.2461f,1369.1240f,139.9f,3.056f},{-4631.7808f,1367.9459f,139.9f,0.020f},
        {-4600.2461f,1369.1240f,139.9f,3.056f},{-4631.7808f,1367.9459f,139.9f,0.020f},{-4615.5586f,1353.0031f,139.9f,1.540f},
        {-4616.4736f,1384.2170f,139.9f,4.971f},{-4627.1240f,1378.8752f,139.9f,2.544f}};
    uint64_t playerGuid=0;uint32_t waveMs=10000,announceMs=7000;int32_t liveCount=0;uint8_t waveCount=0;
    bool started=false,announced=false,failed=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        playerGuid=0;waveMs=10000;announceMs=7000;liveCount=0;waveCount=0;started=false;announced=false;failed=false;
        sightAggro=false;setReactState(0);setVisible(false); // SetVisible(false); MoveInLineOfSight / AttackStart do nothing
    }
    /// go_crystal_prison::OnQuestAccept: the event starts once.
    bool begin(uint64_t player) {
        if(started)return false;
        playerGuid=player;liveCount=0;started=true;return true;
    }
    void doAction(int32_t action) override {if(action==1){--liveCount;if(!liveCount)announced=false;}} // LiveCounter (a spawn's death)
    void failQuestOf(const LocalRealmPlayer& m) {
        g.pendingScriptCommits.push_back({m.guid,kLocalPendingQuestEvent|kLocalPendingQuestFail|kQuest,0,1}); // Player::FailQuest
    }
    static bool questOpen(const LocalRealmPlayer& m) {
        return std::any_of(m.quests.begin(),m.quests.end(),[](const LocalQuestProgress& q){return q.id==kQuest&&q.status==LocalQuestStatus::Active;});
    }
    bool inArea(const LocalRealmPlayer& m) const { // IsWithinDistInMap(me, EVENT_AREA_RADIUS)
        return m.mapId==self->mapId&&m.instanceId==self->instanceId&&distance2(m.x,m.y,m.z,self->x,self->y,self->z)<=float(kRadius)*float(kRadius);
    }
    void checkEventFail() {
        auto* player=playerUnit(playerGuid);
        if(!player){failed=true;return;}
        if(const auto group=g.partyOf(player->guid)) {
            uint32_t members=0,dead=0,failedMembers=0;
            for(auto* m:players()) {
                if(!m||g.partyOf(m->guid)!=group)continue;
                if(!inArea(*m)&&questOpen(*m)){failQuestOf(*m);++failedMembers;}
                ++members;
                if(m->dead||m->ghost)++dead;
            }
            if(members==failedMembers)failed=true;
            if(members==dead) {
                for(auto* m:players())if(m&&g.partyOf(m->guid)==group&&questOpen(*m))failQuestOf(*m);
                failed=true;
            }
        } else if(player->dead||player->ghost||!inArea(*player)){failQuestOf(*player);failed=true;}
    }
    /// SummonNextWave.
    void summonNextWave() {
        const Wave wave=kWaves[waveCount];
        uint8_t felguards=0,dreadlords=0;
        for(uint8_t i=0;i<wave.count;++i) {
            const Spot at=kSpots[wave.used+i];
            auto* spawn=summon(wave.creature,at.x,at.y,at.z,at.o,kLocalSummonTimedOrDead,60000);
            ++liveCount;
            if(!spawn)continue;
            if(waveCount==0) { // the first wave's display // GERATEN: Creature::SetDisplayId is written to the npc record directly (no model scale re-read)
                if(urand(0,2)==1&&felguards<2){spawn->displayId=18654;++felguards;}
                else if(dreadlords<3){spawn->displayId=19991;++dreadlords;}
                else if(felguards<2){spawn->displayId=18654;++felguards;}
            }
            auto* ai=g.bindAI(*spawn,players());
            if(waveCount<3) {
                if(auto* p=playerUnit(playerGuid))g.npcMovePoint(*spawn,0,p->x,p->y,p->z);
                if(ai)ai->setGuid(guid,0);
            }
            if(wave.creature==22076&&ai){ai->setGuid(guid,0);if(playerGuid)ai->setGuid(playerGuid,1);}
        }
        if(waveCount<3) {
            ++waveCount;
            waveMs=kWaves[waveCount].spawnMs;announceMs=kWaves[waveCount].yellMs;
        }
    }
    void updateAI(uint32_t diff) override {
        if(!playerGuid||!started)return;
        if(!liveCount&&waveCount<4) {
            if(!announced&&announceMs<=diff)announced=true;
            else announceMs=announceMs>diff?announceMs-diff:0;
            if(waveMs<=diff)summonNextWave();
            else waveMs-=diff;
        }
        checkEventFail();
        if(failed)enterEvadeMode();
    }
};

// port 22075 / 22074 / 19797 npc_illidari_spawn (zone_shadowmoon_valley.cpp): Reset clears Illidan's guid; its death removes the
// corpse and tells Illidan (LiveCounter); in combat the Soldier casts Spellbreaker 35871 (10 + rand 0-3 s, then 15 + rand 0-4 s), the
// Mind Breaker Focused Bursts 38985 at a random character (10 s + 0-9, then 10 + 0-4; a non-character pick tries again in 2 s),
// Psychic Scream 22884 (35 + 0-3, then 35 + rand 0-12) and Mind Blast 17194 (20 + 0-3, then 20 + 0-7), the Highlord Curse of
// Flames 38010 (8 + 0-3, then 15 + 0-9) and Flamestrike 16102 (12 + 0-3, then 20 + (rand 0-6) * 13).
struct PortIllidariSpawn : LocalCreatureAI {
    uint64_t illidan=0;uint32_t t1=0,t2=0,t3=0;bool timers=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {illidan=0;timers=false;}
    void setGuid(uint64_t value,int32_t index) override {if(index==0)illidan=value;}
    void justDied(uint64_t) override {
        if(self->npcCorpseMs)self->npcCorpseMs=1; // Creature::RemoveCorpse
        if(auto* lord=creatureUnit(illidan))doActionOf(*lord,1);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(!timers) {
            if(entry==22075)t1=10000+urand(0,3)*1000;
            if(entry==22074){t1=10000+urand(0,9)*1000;t2=35000+urand(0,3)*1000;t3=20000+urand(0,3)*1000;}
            if(entry==19797){t1=8000+urand(0,3)*1000;t2=12000+urand(0,3)*1000;}
            timers=true;
        }
        const auto due=[&](uint32_t& t){if(t<=diff)return true;t-=diff;return false;};
        if(entry==22075) {
            if(due(t1)){doCastVictim(35871);t1=15000+urand(0,4)*1000;}
        }
        if(entry==22074) {
            if(due(t1)) {
                const uint64_t target=selectTarget(Select::Random,0);
                if(target) {
                    if(playerUnit(target)){castSpell(target,38985);t1=10000+urand(0,4)*1000;} // Focused Bursts
                    else t1=2000;
                }
            }
            if(due(t2)){doCastVictim(22884);t2=35000+urand(0,12)*1000;} // Psychic Scream
            if(due(t3)){doCastVictim(17194);t3=20000+urand(0,7)*1000;}  // Mind Blast
        }
        if(entry==19797) {
            if(due(t1)){doCastVictim(38010);t1=15000+urand(0,9)*1000;}  // Curse of Flames
            if(due(t2)){doCastVictim(16102);t2=20000+urand(0,6)*13000;} // Flamestrike
        }
        doMeleeAttackIfReady();
    }
};

// port 22076 npc_torloth_the_magnificent (zone_shadowmoon_valley.cpp): rooted and unattackable while the cinematic runs - after 4 s
// each step waits its timer (2, 7, 3, 2, 1, 3, 0 s) and only goes on while Illidan stands; at step 5 he turns on the character
// (a point of threat), at step 6 he becomes attackable and walks to the character's spot; from then Cleave 15284 (10 s + 0-9, then
// 15 + 0-9), Shadowfury 39082 (18 s, then 20 + 0-4) and Spell Reflection 33961 on himself (25 s, then 28 + 0-6). His death is the
// quest's GroupEventHappens for the killer (a pet's owner) and Illidan's evade.
struct PortTorloth : LocalCreatureAI {
    static constexpr uint32_t kAnim[7]={2000,7000,3000,2000,1000,3000,0};
    static constexpr uint8_t kAnimLord[7]={0,1,0,0,0,0,0}; // TorlothAnim's creature: 1 = Illidan
    uint32_t animationMs=4000,t1=0,t2=0,t3=0;uint8_t animationCount=0;uint64_t illidan=0,aggro=0;bool timers=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        animationMs=4000;animationCount=0;illidan=0;aggro=0;timers=false;
        holdChase(true);setUnitFlag(kLocalUnitFlagNonAttackable,true);self->targetGuid=0; // UNIT_STATE_ROOT, UNIT_FLAG_NON_ATTACKABLE, SetTarget()
    }
    void setGuid(uint64_t value,int32_t index) override {if(index==0)illidan=value;else if(index==1)aggro=value;}
    void handleAnimation() {
        if(kAnimLord[animationCount]==1&&!creatureUnit(illidan))return; // the creature must exist
        animationMs=kAnim[animationCount];
        switch(animationCount) {
            case 5:
                if(auto* p=playerUnit(aggro)){self->targetGuid=p->guid;addThreat(p->guid,1);} // SetTarget, AddThreat(1), the pointing emote
                break;
            case 6:
                if(auto* p=playerUnit(aggro)) {
                    setUnitFlag(kLocalUnitFlagNonAttackable,false);holdChase(false);
                    movePoint(0,p->x,p->y,p->z);
                }
                break;
            default:break;
        }
        ++animationCount;
    }
    void updateAI(uint32_t diff) override {
        if(animationMs) {
            if(animationMs<=diff)handleAnimation();
            else animationMs-=diff;
        }
        if(animationCount<6) {
            self->targetGuid=0;self->threat={};self->talkEngaged=false;self->smartCombatStopped=true; // CombatStop
        } else if(!timers) {
            t1=10000;t2=18000;t3=25000;timers=true; // SpawnCast[6..8].Timer1
        }
        if(timers) {
            const auto due=[&](uint32_t& t){if(t<=diff)return true;t-=diff;return false;};
            if(due(t1)){doCastVictim(15284);t1=15000+urand(0,9)*1000;} // Cleave
            if(due(t2)){doCastVictim(39082);t2=20000+urand(0,4)*1000;} // Shadowfury
            if(due(t3)){doCastSelf(33961);t3=28000+urand(0,6)*1000;}   // Spell Reflection
        }
        if(updateVictim())doMeleeAttackIfReady();
    }
    void justDied(uint64_t killer) override {
        uint64_t credited=0;
        if(playerUnit(killer))credited=killer;
        else if(auto* m=creatureUnit(killer))if(playerUnit(m->npcSummoner))credited=m->npcSummoner; // killer->GetOwner() // GERATEN: a pet or summon of a character is read through npcSummoner (the realm has no separate owner link for every kind of pet)
        if(credited)groupEventHappens(credited,PortLordIllidan::kQuest);
        if(auto* lord=creatureUnit(illidan))enterEvadeModeOf(*lord);
    }
};

// port 620 npc_chicken_cluck World/npcs_special.cpp
// P15 CLUCK! (3861): the Chicken's Reset gives it FACTION_PREY and takes its quest-giver flag. A character's chicken emote at it
// (TEXT_EMOTE_CHICKEN 22) with the quest not in the log (QUEST_STATUS_NONE) wakes it with 1 chance in 30 - questgiver flag,
// FACTION_FRIENDLY, Talk(EMOTE_HELLO 0); the cheer emote (TEXT_EMOTE_CHEER 21) of a character whose quest is complete does the same
// with Talk(EMOTE_CLUCK_TEXT 2). 120 s later (the timer runs while the flag is set) it evades - Reset. Accepting or handing in
// CLUCK! resets it (OnQuestAccept / OnQuestComplete). The turn-in's RewardSpell 13563 is a SUMMON_OBJECT_WILD at the caster
// (TARGET_DEST_CASTER; the Chicken casts it: Player::RewardQuest) of the Farm Chicken Egg 161513 (120 s, SpellDuration 4; loot 10100:
// the Chicken Egg 11110) - summoned here at the questReward hook.
struct PortChickenCluck : LocalCreatureAI {
    enum : uint32_t { kQuest=3861, kEgg=161513, kEggMs=120000, kTextEmoteCheer=21, kTextEmoteChicken=22, kFactionPrey=31,
                      kFactionFriendly=35, kNpcFlagQuestGiver=2, kEmoteHello=0, kEmoteCluckText=2 };
    uint32_t resetMs=120000;
    using LocalCreatureAI::LocalCreatureAI;
    bool questGiverFlag() const {return (g.npcEffectiveFlags(*self)&kNpcFlagQuestGiver)!=0;}
    void reset() override {
        resetMs=120000;
        setFaction(kFactionPrey);
        g.npcSetFlags(*self,g.npcEffectiveFlags(*self)&~uint32_t(kNpcFlagQuestGiver));
    }
    void wake(LocalRealmPlayer& p,uint8_t text) {
        g.npcSetFlags(*self,g.npcEffectiveFlags(*self)|kNpcFlagQuestGiver);
        setFaction(kFactionFriendly);
        talk(text,p.guid);
    }
    void receiveEmote(uint64_t player,uint32_t emote) override {
        auto* p=playerUnit(player);if(!p)return;
        const auto status=[&](LocalQuestStatus want){return std::any_of(p->quests.begin(),p->quests.end(),[&](const LocalQuestProgress& q){return q.id==kQuest&&q.status==want;});};
        const bool none=std::none_of(p->quests.begin(),p->quests.end(),[](const LocalQuestProgress& q){return q.id==kQuest;});
        if(emote==kTextEmoteChicken){if(none&&urand(0,29)==1)wake(*p,kEmoteHello);}
        else if(emote==kTextEmoteCheer){if(status(LocalQuestStatus::Complete))wake(*p,kEmoteCluckText);}
    }
    void questAccept(uint64_t,uint32_t quest) override {if(quest==kQuest)reset();}
    // GERATEN: OnQuestComplete (the character's complete click before the reward) is read at the reward hook; the egg is summoned at
    // the Chicken (the reward spell's caster) at the same hook as RewardQuest's CastSpell, not through the spell runtime.
    void questReward(uint64_t,uint32_t quest) override {
        if(quest!=kQuest)return;
        summonGameObject(kEgg,self->x,self->y,self->z,self->orientation,kEggMs);
        reset();
    }
    void updateAI(uint32_t diff) override {
        if(questGiverFlag()) {
            if(resetMs<=diff){enterEvadeMode();return;}
            resetMs-=diff;
        }
        if(!updateVictim())return;
        doMeleeAttackIfReady();
    }
};

// ---------------------------------------------------------------------------------------------------------------------
// P15 Betrayal (12713): zone_zuldrak.cpp npc_overlord_drakuru_betrayal (28998). A character on the quest in Scourge Disguise 51966
// within 80 yd of the invisible Drakuru (no Drakuru's Bone 191458 near) starts the event: 6 s - his line 0, 4 s on the four Blightblood
// Trolls (summon group 1; the Scepter of Domination's Charm Channel 53102 takes one, local_possess.inc bar: Powerful Strike 54135,
// Concussion Blow 54132), 6.6 s - line 1 and Drop Disguise 54089, 9.6 s - lines 2 and 3, then he can be hurt. In combat Shadow Bolt
// 54113 (out of melee range) every 2 s, Throw Bright Crystal 54087 at a random character every 6-15 s, a line every 10-20 s. The
// blow that would kill him (DamageTaken) ends the fight: his health stays, he is non-attackable (faction 2082) and the epilogue runs -
// 4.2 s his line 5, 4.8 s line 6, 1.8 s Throw Portal Crystal 54209, 3.6 s the Lich King (28498, 77 s, walks to 6164.27, -2016.9), 8.4 s
// line 7, 9.6 s the Lich King's lines 7 and 8, 7.8 s Touch of Death 54236 on Drakuru (the skull missile 54250 - Summon Skull 54253 puts
// the Drakuru's Bone 191458 where the bunnies stand - and Drakuru's Death 54248), 4.2 s he vanishes and the Lich King speaks lines 9-12,
// at 37.2 s he evades (Reset: invisible again, the Drakuru's Last Wish 202357 stands).
// GERATEN: the Bone is summoned at Drakuru's own spot (the reference's Summon Skull 54253 is cast by the Skull Missile 54250's targets,
// TARGET_DEST_CASTER of a bunny); the Lich King's lines 7-12 are spoken only if the runtime carries his creature_text; Throw Portal
// Crystal 54209 / Arthas Portal 51807 (a visual), the spotlights 53104, the abomination feign death and bone/meat explosions are not
// shown; Shadow Bolt and Throw Bright Crystal are cast only when the spell runtime carries them.
struct PortOverlordDrakuru : LocalCreatureAI {
    enum : uint32_t { kQuest=12713, kTroll=28931, kLich=28498, kBunny=29100, kLastWish=202357, kBone=191458, kDisguise=51966,
                      kShadowBolt=54113, kBrightCrystal=54087, kDropDisguise=54089, kTouchOfDeath=54236, kFactionScourge=974, kFactionFriendly2=2082,
                      kGroupTroll=1, kBoneMs=90000,
                      kIntro1=1, kIntro2, kIntro3, kIntro4, kEvadeCheck, kEpi1, kEpi2, kEpi3, kEpi4, kEpi5, kEpi6, kEpi7, kEpi8, kEpi9, kEpi10,
                      kSayDrakuru0=0, kSayDrakuru1, kSayDrakuru2, kSayDrakuru3, kSayDrakuru4, kSayDrakuru5, kSayDrakuru6, kSayDrakuru7,
                      kStateNotStarted=0, kStateInProgress, kStateEpilogue, kStateEvade };
    std::vector<uint64_t> summons;uint64_t playerGuid=0,lichGuid=0;uint32_t state=kStateNotStarted;
    using LocalCreatureAI::LocalCreatureAI;
    bool onQuest(const LocalRealmPlayer& p) const {
        return std::any_of(p.quests.begin(),p.quests.end(),[](const LocalQuestProgress& q){return q.id==kQuest&&q.status==LocalQuestStatus::Active;});
    }
    bool objectNear(uint32_t entry_,float range) const {
        for(const auto& o:g.transientObjects)if(o.entry==entry_&&o.mapId==self->mapId&&o.instanceId==self->instanceId&&
            distance2(o.x,o.y,o.z,self->x,self->y,self->z)<=range*range)return true;
        return false;
    }
    void despawnSummons() {
        for(const auto id:summons)if(auto* m=creatureUnit(id);m&&!m->npcDespawned&&!m->npcUnsummoned)g.npcForceDespawn(*m,players());
        summons.clear();
    }
    void reset() override {
        events.reset();scheduler.cancelAll();despawnSummons();playerGuid=0;lichGuid=0;
        setFaction(kFactionScourge);setVisible(false);
        if(!objectNear(kLastWish,80.f))summonGameObject(kLastWish,6185.989f,-2029.6979f,590.87787f,0.f,0);
        setUnitFlag(kLocalUnitFlagNonAttackable,false);setUnitFlag(kLocalUnitFlagImmuneToPc,true);
        state=kStateNotStarted;
    }
    void moveInLineOfSight(uint64_t who) override {
        auto* p=playerUnit(who);if(!p)return;
        if(state==kStateNotStarted&&onQuest(*p)&&unitHasAura(who,kDisguise)&&withinDist(who,80.f)&&!objectNear(kBone,80.f)) {
            setVisible(true);state=kStateInProgress;
            if(const auto lastWish=std::find_if(g.transientObjects.begin(),g.transientObjects.end(),[&](const LocalTransientObject& o){
                return o.entry==kLastWish&&o.mapId==self->mapId&&distance2(o.x,o.y,o.z,self->x,self->y,self->z)<=80.f*80.f;});lastWish!=g.transientObjects.end()) {
                const uint64_t gone=lastWish->guid;g.despawnObjects([&](const LocalTransientObject& o){return o.guid==gone;},players());
            }
            playerGuid=who;events.schedule(kIntro1,6000);events.schedule(kEvadeCheck,10000);
        }
    }
    void justSummoned(LocalRealmNpc& summon_) override {
        summons.push_back(summon_.guid);
        if(summon_.entry==kLich){setFacing(angleTo(summon_.guid));lichGuid=summon_.guid;g.npcMovePoint(summon_,0,6164.2695f,-2016.8978f,590.8636f);}
    }
    void justEngagedWith(uint64_t) override {
        scheduler.schedule(0,[this](LocalTaskContext& c){if(self->targetGuid&&!withinMeleeRange(self->targetGuid)&&spellRuns(kShadowBolt))doCastVictim(kShadowBolt);c.repeat(2000);});
        scheduler.schedule(5000,[this](LocalTaskContext& c){
            if(const uint64_t t=selectTarget(Select::Random,0,0.f,true))if(spellRuns(kBrightCrystal))doCast(t,kBrightCrystal);
            c.repeat(6000,15000);});
        scheduler.schedule(20000,[this](LocalTaskContext& c){talk(kSayDrakuru4);c.repeat(10000,20000);});
    }
    void damageTaken(uint64_t,uint32_t& damage) override {
        if(damage>=self->health&&!(g.npcUnitFlags(*self)&kLocalUnitFlagNonAttackable)) {
            damage=0;removeAllAuras();
            for(auto& e:self->threat)e={};self->targetGuid=0; // CombatStop
            setUnitFlag(kLocalUnitFlagNonAttackable,true);setFaction(kFactionFriendly2);setUnitFlag(kLocalUnitFlagImmuneToPc,true);
            events.reset();scheduler.cancelAll();events.schedule(kEpi1,4200);state=kStateEpilogue;
        }
    }
    LocalRealmNpc* lich(){return lichGuid?creatureUnit(lichGuid):nullptr;}
    void say(LocalRealmNpc* who,uint8_t group){if(who)talkBy(*who,group);}
    void updateAI(uint32_t diff) override {
        events.update(diff);
        switch(events.execute()) {
            case kEvadeCheck:
                if(state==kStateInProgress) {
                    bool any=false;
                    for(auto* p:players())if(p&&!p->dead&&p->mapId==self->mapId&&p->instanceId==self->instanceId&&distance2(p->x,p->y,p->z,self->x,self->y,self->z)<=80.f*80.f&&onQuest(*p))any=true;
                    if(any)events.repeat(10000);
                    else{state=kStateEvade;enterEvadeMode();}
                }
                break;
            case kIntro1:talk(kSayDrakuru0);events.schedule(kIntro2,4000);events.schedule(kIntro3,6600);break;
            case kIntro2:{for(auto* s:summonCreatureGroup(kGroupTroll))(void)s;break;} // Blightblood Trolls (the Teleport Effect 52096 at their bunny is a visual)
            case kIntro3:talk(kSayDrakuru1);if(spellRuns(kDropDisguise))doCastAOE(kDropDisguise); // Scourge Disguise Expiring 52010 on the characters is the spell runtime's
                events.schedule(kIntro4,9600);break;
            case kIntro4:talk(kSayDrakuru2);talk(kSayDrakuru3);setUnitFlag(kLocalUnitFlagImmuneToPc,false);break;
            case kEpi1:talk(kSayDrakuru5);events.schedule(kEpi2,4800);break;
            case kEpi2:talk(kSayDrakuru6);events.schedule(kEpi3,1800);break;
            case kEpi3:events.schedule(kEpi4,3600);break; // Throw Portal Crystal 54209: the Arthas Portal 51807 is a visual
            case kEpi4:summon(kLich,6140.4233f,-2010.9938f,589.1911f,6.126106f,kLocalSummonTimed,77000);events.schedule(kEpi5,8400);break;
            case kEpi5:talk(kSayDrakuru7);events.schedule(kEpi6,9600);break;
            case kEpi6:say(lich(),7);say(lich(),8);events.schedule(kEpi7,7800);break; // GERATEN: the second line is not delayed by 5.4 s
            case kEpi7:
                // Touch of Death (SpellHit): the skull missile's Summon Skull, Drakuru's Death 54248, the Last Wish object, immune to characters
                summonGameObject(kBone,self->x,self->y,self->z,self->orientation,kBoneMs);
                if(!objectNear(kLastWish,80.f))summonGameObject(kLastWish,6185.989f,-2029.6979f,590.87787f,0.f,0);
                events.schedule(kEpi8,4200);break;
            case kEpi8:
                setVisible(false);
                for(const auto line:{9,10,11,12})say(lich(),uint8_t(line)); // GERATEN: the lines are spoken together (the reference delays them 3.6 / 8.4 / 22.8 / 27.6 s)
                events.schedule(kEpi9,32600);events.schedule(kEpi10,37200);break;
            case kEpi9:if(auto* l=lich())g.npcMovePoint(*l,0,6141.2393f,-2011.2728f,589.8653f);break;
            case kEpi10:state=kStateEvade;enterEvadeMode();break;
            default:break;
        }
        if(g.npcFaction(*self)==kFactionFriendly2||casting())return;
        if(!updateVictim())return;
        scheduler.update(diff);
        doMeleeAttackIfReady();
    }
    void enterEvadeMode() override {
        if(state!=kStateEvade)return;
        setFaction(kFactionScourge);setUnitFlag(kLocalUnitFlagNonAttackable,false);
        reset();
    }
};

// ---------------------------------------------------------------------------------------------------------------------
// P15 Teron Gorefiend, I am... (10639 / 10645): SmartAI of the Ancient Shadowmoon Spirit (21797, 2179700 / 2179701) as a port. On the
// quest taken (OnQuestAccept event 19) it faces the character (1.4 s), says line 0 (2 s), turns into Teron Gorefiend (21867, 4 s: immune
// to characters, no npc flags), the invoker casts Serverside - Teron Gorefiend 37769 (a 300 s MOD_POSSESS of the nearest 21867 within a
// few yards: Teron Gorefiend 37748, its bar Unholy Armor 37729, Touch of Darkness 37727, Death and Decay 39658, Haste 37728 -
// local_possess.inc) and Teron Freed 37789; 2 s on it summons Karsius the Ancient Watcher (21877, -4535.79 1029.28 8.83636, 300 s; his
// own SmartAI's respawn row takes the immunity flags 768 off him and the possessed Teron after 3 s, his Enforced Submission 37784 and
// death rows are installed generated rows). Its death evades Karsius (SET_DATA 2 2); Karsius' death (the quest's kill objective) lets the
// spirit leave: lines 0 and 1, its waypoint path 2 (21867) ends in the despawn at its 7th node.
// GERATEN: the possession is of the spirit itself after UpdateEntry (the reference's aura 37748 takes the nearest 21867, which it is);
// Teron Freed's Summon Teron Gorefiend 37747 / Tauren illusion 37811 and the Disembodied Spirit 37782 on the character are visuals; the
// departure walk (7 waypoints, Mount To Model 10720) is a despawn 11 s after Karsius dies.
struct PortAncientShadowmoonSpirit : LocalCreatureAI {
    enum : uint32_t { kQuestA=10639, kQuestB=10645, kTeron=21867, kKarsius=21877, kPossess=37769, kFace=1, kSay, kTurn, kBegin, kSummonKarsius, kFlags, kLeaveSay, kLeaveDespawn, kDespawn };
    uint64_t playerGuid=0,karsiusGuid=0;bool begun=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reset();playerGuid=0;karsiusGuid=0;begun=false;}
    void questAccept(uint64_t player,uint32_t quest) override {
        if((quest!=kQuestA&&quest!=kQuestB)||begun)return;
        begun=true;playerGuid=player;
        events.schedule(kFace,1400);events.schedule(kSay,2000);events.schedule(kTurn,4000);events.schedule(kBegin,5000);
    }
    void summonedCreatureDies(LocalRealmNpc& summon_,uint64_t) override {
        if(summon_.entry!=kKarsius)return;
        events.schedule(kLeaveSay,0);events.schedule(kLeaveDespawn,11000);
    }
    void justSummoned(LocalRealmNpc& summon_) override {if(summon_.entry==kKarsius)karsiusGuid=summon_.guid;}
    void justDied(uint64_t) override { // SMART_EVENT_DEATH: Set Data 2 2 on Karsius (evade), the auras go
        if(auto* k=karsiusGuid?creatureUnit(karsiusGuid):nullptr;k&&!k->dead)despawnOrUnsummon(*k);
    }
    void updateAI(uint32_t diff) override {
        events.update(diff);
        switch(events.execute()) {
            case kFace:setFacing(angleTo(playerGuid));break;
            case kSay:talk(0,playerGuid);break;
            case kTurn:updateEntry(kTeron);setUnitFlag(kLocalUnitFlagImmuneToPc,true);setNpcFlags(0);break;
            case kBegin:
                if(auto* p=playerUnit(playerGuid);p&&!p->dead)g.possessStart(*p,*self,kPossess,300000,false,0);
                events.schedule(kSummonKarsius,2000);events.schedule(kDespawn,300000);break;
            case kSummonKarsius:
                summon(kKarsius,-4535.79f,1029.28f,8.83636f,3.78736f,kLocalSummonTimedOrDead,300000);
                events.schedule(kFlags,3000);break;
            case kFlags: // Karsius' On Respawn script: unit flags 768 off him and the possessed Teron
                if(auto* k=karsiusGuid?creatureUnit(karsiusGuid):nullptr)g.npcSetUnitFlags(*k,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);
                setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);break;
            case kLeaveSay:talk(0);events.schedule(kLeaveSay+100,3000);break;
            case kLeaveSay+100:talk(1);break;
            case kLeaveDespawn:case kDespawn:despawnOrUnsummon(*self);break;
            default:break;
        }
    }
};

// port 31406 npc_infra_green_bomber_generic Northrend/zone_icecrown.cpp
// port 31838 npc_infra_green_bomber_generic Northrend/zone_icecrown.cpp
// port 32512 npc_infra_green_bomber_generic Northrend/zone_icecrown.cpp
// port 32513 npc_infra_green_bomber_generic Northrend/zone_icecrown.cpp
// R6 F8 the Infra-Green Bomber minigame (the pilots' gossip 31648 / 31839 invoker-cast Summon Infra-Green Bomber 59552 / 59780 /
// 61151 / 61152, SUMMON_CATEGORY_VEHICLE: the summoner rides). AC: IsSummonedBy a character - Waiting For A Bomber (59519) and Flight
// Orders (59534) on it, MovePath(entry) (SMART_WAYPOINT_MGR: no waypoints row names the bombers' entries, so the path never starts and
// the hull hovers at speed 0.1 -> 1.2 after 3 s), EVENT_CHECK_PATH_REGEN_HEALTH_BURN_DAMAGE after 1 min finds no ESCORT_MOTION_TYPE and
// DespawnOrUnsummon(1ms). Ported: the hull lives one minute and leaves with its riders.
// GERATEN: the fire spread, the burning banners, the shield synchronisation and the 3 s turret boarding (the summon boards its rider
// into the first usable seat at once) are not modelled - the minigame's enemy waves do not exist in AC's data either (no spawns).
struct PortInfraGreenBomber : LocalCreatureAI {
    uint32_t lifeMs=60000;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {lifeMs=60000;}
    void updateAI(uint32_t diff) override {
        if(lifeMs>diff){lifeMs-=diff;return;}
        lifeMs=0;
        g.pendingVehicleEjects.push_back(guid);
        despawnOrUnsummon(me());
    }
};

// port 30470 npc_preparations_for_war_vehicle Northrend/zone_crystalsong_forest.cpp
// port 30585 npc_preparations_for_war_vehicle Northrend/zone_crystalsong_forest.cpp
// R6 F8 the Icecrown airship flights (Officer Van Rossem 31081 / Sky-Reaver Klum 31085: Flight - To Icecrown Airship, Force Cast Summon
// Vehicle 58349 / 58352 at the invoker -> Summon Skybreaker Cloudbuster 56839 / Hammerhead 57418, which the invoker rides). AC:
// PassengerBoarded flies the waypoints path of the entry (SMART_WAYPOINT_MGR, 18 points from Dalaran towards the ship); at its end
// the hull finds the transport (192242 / 192241) and the dismount triggers teleport the rider onto the airship.
// GERATEN: the transports of the realm are not placed - at the last point the riders are ejected and the hull despawns (the
// Teleport To Airship 56917 / 57417 is not run); the flight is the 18 points in order with the hull's own speed, the flight aura
// 48602, the dismount and Dalaran-teleport auras are not cast.
struct PortPreparationsForWar : LocalCreatureAI {
    static constexpr float kA[18][3]={{5818.54f,483.97f,660.f},{5810.04f,486.907f,660.167f},{5827.64f,482.851f,669.25f},{5845.6f,505.766f,677.9f},
        {5865.83f,544.756f,689.667f},{5897.43f,586.118f,689.667f},{5936.38f,642.625f,682.418f},{5954.68f,688.565f,678.141f},
        {5987.02f,725.128f,673.53f},{6055.09f,766.575f,663.057f},{6077.21f,796.139f,663.057f},{6089.87f,824.184f,658.753f},
        {6119.88f,881.953f,657.474f},{6187.39f,959.597f,663.057f},{6346.12f,1060.05f,654.669f},{6466.61f,1107.18f,653.78f},
        {6626.67f,1136.81f,647.084f},{6733.84f,1153.34f,663.057f}};
    static constexpr float kH[18][3]={{5836.95f,475.408f,660.167f},{5835.36f,490.093f,669.25f},{5845.6f,505.766f,677.9f},{5865.83f,544.756f,689.667f},
        {5897.43f,586.118f,689.667f},{5936.38f,642.625f,682.418f},{5954.68f,688.565f,678.141f},{5987.02f,725.128f,673.53f},
        {6055.09f,766.575f,663.057f},{6077.21f,796.139f,663.057f},{6089.87f,824.184f,663.057f},{6133.36f,911.233f,642.309f},
        {6187.39f,959.597f,625.03f},{6346.12f,1060.05f,631.336f},{6466.61f,1107.18f,640.891f},{6626.67f,1136.81f,639.669f},
        {6733.84f,1153.34f,637.03f},{6835.57f,1203.64f,642.974f}};
    uint32_t point=0;bool flying=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {point=0;flying=false;}
    const float (*path() const)[3]{return entry==30470?kA:kH;}
    void passengerBoarded(uint64_t,bool apply) override {
        if(!apply||flying)return;
        flying=true;point=0;movePoint(point,path()[0][0],path()[0][1],path()[0][2]);
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||!flying||id!=point)return;
        if(++point<18){movePoint(point,path()[point][0],path()[point][1],path()[point][2]);return;}
        flying=false;g.pendingVehicleEjects.push_back(guid); // Eject All Passengers (50630), DespawnOrUnsummon
        despawnOrUnsummon(me());
    }
};
