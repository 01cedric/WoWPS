// the 5-man dungeons' remaining boss and event scripts, after wave 3's local_boss_ports_classic / _outland / _northrend.inc
// (included right after local_boss_ports_northrend.inc; makeCreatureAI dispatches them). Each port follows its pinned source
// (`// port <entry> <script> <source>`; tools/local_realm/creature_ports.json) at normal difficulty; the IsHeroic() branches and
// achievement bookkeeping are left out, and every other deviation is named at its port.

// ---------------------------------------------------------------- Magisters' Terrace

// port 24723 boss_selin_fireheart EasternKingdoms/MagistersTerrace/boss_selin_fireheart.cpp
/// 4.1448 boss_selin_fireheart: the five Fel Crystals (24722, TEMPSUMMON_CORPSE_DESPAWN) at their fixed spots at every reset,
/// her mana emptied. Engaged: Drain Life at a random target at 2.5 s (10 s), Fel Explosion every 2 s, and at 14 s (30 s) all her
/// timers held 10 s while she walks to the nearest crystal with her line; there the crystal becomes selectable, joins the zone
/// and channels Mana Rage at her (44320: 44321 every second, 9 % of her mana - carried by the port, as the generator refuses the
/// channel's shape), she casts the Fel Crystal cosmetic at it. At full mana her empowered line, the nearest crystal killed, the
/// timers held 10 s. A crystal's death ends its channel and she chases again. Not run: CanAIAttack's x > 216 limit (the realm's
/// target selection has no such hook), Mana Rage's stacking scale and Fel Explosion's stack removal (presentation here), the
/// heroic Drain Mana.
struct PortSelinFireheart : LocalBossAI {
    enum : uint32_t { kFelCrystal=24722, kFelCrystalCosmetic=44374, kDrainLife=44294, kFelExplosion=44314, kPointCrystal=2 };
    enum : uint8_t { kSayAggro=0, kSayEnergy=1, kSayEmpowered=2, kSayKill=3, kSayDeath=4, kEmoteCrystal=5 };
    static constexpr float kCrystals[5][4]={{248.053f,14.592f,3.74882f,3.94444f},{225.969f,-20.0775f,-2.9731f,0.942478f},
        {226.314f,20.2183f,-2.98127f,5.32325f},{247.888f,-14.6252f,3.80777f,2.33874f},{263.149f,0.309245f,1.32057f,3.15905f}};
    uint64_t ragingCrystal=0;uint32_t rageTicks=0,rageTickMs=0;bool empowered=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        ragingCrystal=0;rageTicks=0;rageTickMs=0;empowered=false;
        if(summons.empty())for(const auto& c:kCrystals)summon(kFelCrystal,c[0],c[1],c[2],c[3],kLocalSummonCorpse,0);
        me().npcManaReady=true;me().npcMana=0; // SetPower(POWER_MANA, 0)
    }
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {
        std::erase(summons,s.guid); // BossAI::SummonedCreatureDies
        if(s.guid==ragingCrystal){ragingCrystal=0;rageTicks=0;}
        moveChase(); // ResumeChasingVictim
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        talk(kSayAggro);
        scheduleTimedEvent(2500,2500,[this]{doCastRandomTarget(kDrainLife);},10000);
        scheduleTimedEvent(2000,2000,[this]{doCastAOE(kFelExplosion);},2000);
        scheduleTimedEvent(14000,14000,[this]{scheduler.delayAll(10000);selectNearestCrystal(true);},30000);
        if(isHeroic())scheduleTimedEvent(7500,7500,[this]{ // 4.1707 IsHeroic(): Drain Mana 46153 at a mana user within 40 yd at 7.5 s (10 s)
            std::vector<uint64_t> users; // PowerUsersSelector(POWER_MANA, 40 yd)
            for(const auto& e:self->threat)if(auto* p=playerUnit(e.guid);p&&!p->dead&&p->resourceType==LocalResourceType::Mana&&withinDist(p->guid,40.f))users.push_back(p->guid);
            if(!users.empty())doCast(users[urand(0,uint32_t(users.size()-1))],46153);},10000);
    }
    void killedUnit(uint64_t victim) override {if(playerUnit(victim))talk(kSayKill);}
    void justDied(uint64_t killer) override {LocalBossAI::justDied(killer);talk(kSayDeath);}
    LocalRealmNpc* selectNearestCrystal(bool performMovement) {
        LocalRealmNpc* chosen=nullptr;float closest=1000.f;
        for(const auto id:summons)if(auto* m=g.npc(id);m&&!m->npcUnsummoned) {
            const float d=std::hypot(m->x-me().x,m->y-me().y);
            if(d<closest){closest=d;chosen=m;}
        }
        if(chosen&&performMovement) {
            talk(kSayEnergy);
            float x,y,z;nearPoint(chosen->guid,ownReach(),angleTo(chosen->guid)+float(M_PI),x,y,z); // GetClosePoint(object size, contact)
            movePoint(kPointCrystal,x,y,z);
        }
        return chosen;
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||id!=kPointCrystal)return;
        if(auto* crystal=selectNearestCrystal(false)) {
            talk(kEmoteCrystal);
            g.npcSetUnitFlags(*crystal,kLocalUnitFlagNotSelectable,false);
            doZoneInCombat(crystal);
            ragingCrystal=crystal->guid;rageTicks=10;rageTickMs=1000; // 44320: ten ticks of 44321, a second apart
            castSpell(crystal->guid,kFelCrystalCosmetic,true);
        } else moveChase();
    }
    void updateAI(uint32_t diff) override {
        // Mana Rage (44321's ENERGIZE_PCT 9) while the crystal lives and channels.
        if(rageTicks&&ragingCrystal) {
            const auto* crystal=g.npc(ragingCrystal);
            if(!crystal||crystal->dead||crystal->npcUnsummoned){rageTicks=0;ragingCrystal=0;}
            else if(rageTickMs<=diff) {
                rageTickMs+=1000-diff;--rageTicks;
                me().npcManaReady=true;
                me().npcMana=std::min(me().npcMaxMana,me().npcMana+me().npcMaxMana*9/100);
            } else rageTickMs-=diff;
        }
        // OnPowerUpdate at full mana.
        if(me().npcMaxMana&&me().npcMana>=me().npcMaxMana) {
            if(!empowered) {
                empowered=true;
                talk(kSayEmpowered);
                if(auto* crystal=selectNearestCrystal(false))g.npcKillSelf(*crystal,players());
                scheduler.delayAll(10000);
                moveChase();
            }
        } else empowered=false;
        LocalBossAI::updateAI(diff);
    }
};

// ---------------------------------------------------------------- The Blood Furnace

// port 17380 boss_broggok Outland/HellfireCitadel/BloodFurnace/boss_broggok.cpp
/// 4.1448 boss_broggok: passive, not attackable and immune at every reset until the prison event frees him
/// (the Blood Furnace part of local_instance_ports.inc: the lever starts it, the fourth cell's last orc ends it). Prepared (the lever,
/// ACTION_PREPARE_BROGGOK): in combat with the zone, the encounter IN_PROGRESS (the first cell opens). Activated: aggressive and
/// attackable; Slime Spray at the tank at 10 s (7-12 s), Poison Bolt at a random target at 5 s (6-11 s), Poison Cloud at 7 s
/// (20 s). Poison Cloud (30916: a SUMMON of the Broggok Poison Cloud at the caster, 60 s - the generator refuses the summon shape)
/// is summoned by the port; JustSummoned makes the cloud FACTION_MONSTER_2, not attackable or selectable, and casting Poison
/// at itself as Broggok's: every second for its 60 s the cloud casts the triggered Poison (30915) around itself (the cloud has no
/// script of its own, so the port drives it). spell_broggok_poison_cloud's growing radius (SPELLVALUE_RADIUS_MOD from 10 % to
/// 100 % over the ticks) is not reproduced: the triggered spell keeps its own radius.
struct PortBroggok : LocalBossAI {
    enum : uint32_t { kSlimeSpray=30913, kPoisonBolt=30917, kPoisonCloudEntry=17662, kFactionMonster2=1965,
                      kActionActivate=30, kActionPrepare=31, kBossBroggok=1 };
    enum : uint8_t { kSayAggro=0 };
    enum : uint32_t { kPoisonTick=30915 };
    std::vector<std::pair<uint64_t,uint32_t>> clouds; // cloud, ticks left
    uint32_t cloudTickMs=1000;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        _reset();
        clouds.clear();
        setReactState(0); // REACT_PASSIVE
        setUnitFlag(kLocalUnitFlagNonAttackable,true);
        setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,true); // SetImmuneToAll
    }
    void justEngagedWith(uint64_t) override {talk(kSayAggro);_justEngagedWith();}
    void justSummoned(LocalRealmNpc& s) override {
        summons.push_back(s.guid);
        s.npcFactionOverride=kFactionMonster2;
        g.npcSetUnitFlags(s,kLocalUnitFlagNonAttackable|kLocalUnitFlagNotSelectable,true);
        if(s.entry==kPoisonCloudEntry)clouds.emplace_back(s.guid,60u); // CastSpell(summoned, SPELL_POISON, ..., me)
    }
    void updateAI(uint32_t diff) override {
        if(!clouds.empty()) {
            if(cloudTickMs>diff)cloudTickMs-=diff;
            else {
                cloudTickMs=1000;
                for(auto& [id,ticks]:clouds)if(ticks)if(auto* cloud=g.npc(id);cloud&&!cloud->dead&&!cloud->npcUnsummoned){--ticks;castSpellBy(*cloud,0,kPoisonTick,true);}
                std::erase_if(clouds,[this](const auto& c){const auto* m=g.npc(c.first);return !c.second||!m||m->npcUnsummoned;});
            }
        }
        LocalBossAI::updateAI(diff);
    }
    void doAction(int32_t action) override {
        switch(action) {
            case kActionPrepare:
                doZoneInCombat();
                setBossState(kBossBroggok,kLocalBossInProgress);
                break;
            case kActionActivate:
                scheduler.schedule(10000,[this](LocalTaskContext& c){doCastVictim(kSlimeSpray);c.repeat(7000,12000);})
                    .schedule(5000,[this](LocalTaskContext& c){doCastRandomTarget(kPoisonBolt);c.repeat(6000,11000);})
                    .schedule(7000,[this](LocalTaskContext& c){
                        summon(kPoisonCloudEntry,me().x,me().y,me().z,me().orientation,kLocalSummonTimed,60000); // DoCastSelf(SPELL_POISON_CLOUD)
                        c.repeat(20000);});
                setReactState(2); // REACT_AGGRESSIVE
                setUnitFlag(kLocalUnitFlagNonAttackable,false);
                setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);
                break;
            default:break;
        }
    }
};


// ---------------------------------------------------------------- Utgarde Keep

// port 24079 npc_dragonflayer_forge_master Northrend/UtgardeKeep/UtgardeKeep/utgarde_keep.cpp
/// 4.1448 npc_dragonflayer_forge_master: the forge it keeps follows from its home spot (DATA_FORGE_1..3); a reset puts the
/// forge back (NOT_STARTED), its death leaves it going (DONE), and an engagement before the previous forge was taken evades,
/// else sets it IN_PROGRESS and clears the working emote state. The forges' bellows, fires and anvils are the Utgarde Keep part
/// of local_instance_ports.inc (its ForgeEventMask is port-local, as the realm keeps no data for types 100..102).
struct PortDragonflayerForgeMaster : LocalCreatureAI {
    uint32_t dataId=0,prevDataId=0;
    PortDragonflayerForgeMaster(Impl& owner,const LocalRealmNpc& n):LocalCreatureAI(owner,n) {
        const float x=n.homeX,y=n.homeY;
        if(x>344.f&&x<357.f&&y<-35.f&&y>-44.f){dataId=UtgardeKeepInstance::kDataForge1;prevDataId=0;}
        else if(x>380.f&&x<389.f&&y<-12.f&&y>-21.f){dataId=UtgardeKeepInstance::kDataForge1+1;prevDataId=UtgardeKeepInstance::kDataForge1;}
        else{dataId=UtgardeKeepInstance::kDataForge1+2;prevDataId=UtgardeKeepInstance::kDataForge1+1;}
    }
    void reset() override {if(self->instanceId)g.utgardeKeepForge(self->instanceId,dataId,kLocalBossNotStarted);}
    void justDied(uint64_t) override {if(self->instanceId)g.utgardeKeepForge(self->instanceId,dataId,kLocalBossDone);}
    void justEngagedWith(uint64_t) override {
        if(self->instanceId) {
            if(prevDataId&&!g.utgardeKeepForgeData(self->instanceId,prevDataId)){enterEvadeModeOf(*self);return;}
            g.utgardeKeepForge(self->instanceId,dataId,kLocalBossInProgress);
        }
        self->npcEmoteState=0;self->npcEmoteStateSet=true; // EMOTE_ONESHOT_NONE
    }
};

// port 24083 npc_enslaved_proto_drake Northrend/UtgardeKeep/UtgardeKeep/utgarde_keep.cpp
/// 4.1448 npc_enslaved_proto_drake's fight: Rend at 2-3 s (15-20 s), Flame Breath at 5.5-7 s (11-12 s), Knock Away at 3.5-6 s
/// (7-8.5 s). Not run: the area trigger's take-off and landing flight (TYPE_PROTODRAKE_AT; the realm has no such trigger for it).
struct PortEnslavedProtoDrake : LocalCreatureAI {
    enum : uint32_t { kRend=43931, kFlameBreath=50653, kKnockAway=49722, evRend=1, evFlameBreath=2, evKnockAway=3 };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        events.reset();
        events.schedule(evRend,urand(2000,3000));
        events.schedule(evFlameBreath,urand(5500,7000));
        events.schedule(evKnockAway,urand(3500,6000));
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t ev=events.execute()) {
            switch(ev) {
                case evRend:doCastVictim(kRend);events.schedule(evRend,urand(15000,20000));break;
                case evFlameBreath:doCastVictim(kFlameBreath);events.schedule(evFlameBreath,urand(11000,12000));break;
                case evKnockAway:doCastVictim(kKnockAway);events.schedule(evKnockAway,urand(7000,8500));break;
                default:break;
            }
        }
        doMeleeAttackIfReady();
    }
};

// ---------------------------------------------------------------- 4.1455 Halls of Stone

// port 28070 brann_bronzebeard Northrend/Ulduar/HallsOfStone/brann_bronzebeard.cpp
/// 4.1900 brann_bronzebeard (ScriptedAI) of the Halls of Stone and the Tribunal of Ages. Its data sit in the pin's database update
/// 2026_08_01_00, which the world archives carry since build_updated_source_archives.py: the escort path 280701 and Sjonnir's
/// 280702 (waypoint_data: moveWaypoint), the creature_summon_groups 0 / 1 / 2 of 28070 (summonCreatureGroup) and gossip menu
/// 9670's option.
///  * Reset by the instance's state (boss states 4 the escort, 2 the Tribunal, 5 Sjonnir's door, 3 Sjonnir): before - gossip 9669;
///    the escort done - at its end point, gossip 9670; the Tribunal done - before Sjonnir's door, gossip 10012, immune; the door
///    open - inside, no gossip, immune; Sjonnir dead - at Sjonnir's console, gossip 9725, immune. While the escort runs he fights
///    (aggressive), else passive.
///  * 9669: his escort line, the path to the Tribunal (escort IN_PROGRESS), its end - escort DONE, his intro line, gossip 9670.
///  * 9670: the Tribunal - to the console (its console object active), Tribunal IN_PROGRESS, Brann Spankin' New's flag set, the
///    three heads (Kaddrak 30898, Marnak 30897, Abedneum 30899, 580 s), then three 100 s phases with their lines:
///    phase 1 - at 47 s Kaddrak's Glare of the Tribunal (50988: 237-265 arcane at the characters within 80 yd of him) every
///    1.5 s, at 52 s three Dark Rune Protectors (group 0; 23.5 s heroic, else 32.5 s); phase 2 - at 13 s Marnak's Dark Matter
///    every 30 s (5 s later its target heads for a random character within 100 yd and 3 / 3.5 / 4.5 s later bursts: 51012's
///    1886-2116 shadow within 5 yd; its slow and damage-taken aura are not carried), at 20 s two Dark Rune Stormcallers (group 1;
///    32 s heroic, else 41.5 s); phase 3 - at 16 s Abedneum's Searing Gaze every 15 s (at a random character's spot for 10 s:
///    51125's 500 fire within 5 yd every 0.5 s), at 27 s an Iron Golem Custodian (group 2; 32 s heroic, else 45 s). Earlier
///    phases' abilities go on. The wave summons enter zone combat.
///  * The end (phase 3 + 100 s): the abilities stop, his and Abedneum's lines, at 17 s Abedneum's "online", the summons gone, he
///    walks to the lore point (gossip 10206 there), Tribunal DONE, the Tribunal credit marker 59046 (the encounter's credit,
///    BE_SPELL_TARGET), the Tribunal Chest (190586, heroic 193996) for the instance, Halls of Stone 13207's event for a random
///    character's group; then the lore conversation of the heads and him (25 s - 256 s).
///  * 10206: his line, the event reset (console ready, heads and summons gone), to the hall's exit - and there (his despawn and
///    respawn at the door in the reference) at Sjonnir's door with gossip 10012.
///  * 10012: walking to the door; 3.2 s later Sjonnir's door open (door DONE), 5.6 s later inside, his line there.
///  * Sjonnir (PortSjonnir): his pull - Brann's path 280702 to the console (active at its end); his death - Brann's lines at 10 s
///    and 22.5 s, gossip 9725, to the console at 23.5 s; his reset after the Tribunal - Brann goes (5 s).
///  * A character's death during the Tribunal: his line (6 s apart). Damage taken during it clears Brann Spankin' New. His death:
///    his line, the event reset, a running Tribunal or escort back to NOT_STARTED, gone 5 s later.
/// Deviations: the heads' object animations, the sky floor's states, Kaddrak's alternating eye position, the Dark Matter and
/// Searing Gaze visual creatures, Stealth 58506 and the emote states' presentation are not carried.
struct PortBrannHallsOfStone : LocalCreatureAI {
    enum : uint32_t { kBossTribunal=2, kBossSjonnir=3, kBossBrann=4, kBossDoor=5,
                      kKaddrak=30898, kMarnak=30897, kAbedneum=30899, kProtector=27983, kStormcaller=27984, kGolem=27985,
                      kConsole=193907, kSjonnirConsole=193906, kSjonnirDoor=191296, kChest=190586, kChestHeroic=193996,
                      kGlare=50988, kDarkMatter=51012, kSearingGaze=51125, kCreditMarker=59046, kQuest=13207,
                      kMenuBefore=9669, kMenuStart=9670, kMenuEnd=10206, kMenuDoor=10012, kMenuSjonnirEnd=9725 };
    enum : uint8_t { kSayDeath=2, kSayPlayerDeath=3, kSayEscortStart=4, kSayFrontOfSjonnir=5, kSayIntro1=9, kSayIntro2=10,
                     kSayA1=11, kSayA3=12, kSayB1=13, kSayB3=14, kSayC1=15, kSayC3=16, kSayD1=17, kSayD3=18,
                     kSayVictory1=30, kSayVictory2=31, kSayEntranceMeet=32 };
    enum : uint8_t { kGroupPhase1=1, kGroupPhase2=2, kGroupPhase3=3, kGroupEnd=4, kGroupAbilities=8, kGroupTransition=9, kGroupMisc=10 };
    enum : uint32_t { kPointConsole=1, kPointLore=2, kPointLeave=3, kPointDoor=4, kPointSjonnirFight=5, kPointSjonnirDead=6,
                      kPathEscort=280701, kPathSjonnirFight=280702 };
    enum : uint32_t { kGroupProtectors=0, kGroupStormcallers=1, kGroupGolem=2 }; // creature_summon_groups of 28070
    static constexpr float kEscortDone[4]={939.6467f,375.48926f,207.41608f,0.f},kTribunalDone[4]={1199.685f,667.15497f,196.32364f,3.124139f},
                           kDoorDone[4]={1256.33f,667.028f,189.59921f,0.f},kSjonnirDone[4]={1308.33f,666.755f,189.5994f,0.10471976f};
    uint64_t kaddrak=0,marnak=0,abedneum=0;
    std::vector<uint64_t> waves;
    uint8_t phase=0;bool recentlySpoken=false;
    uint32_t menu=kMenuBefore;
    std::vector<uint64_t> deadSeen;
    struct Patch { float x,y,z; uint32_t leftMs,tickMs; };
    std::vector<Patch> gazes;
    using LocalCreatureAI::LocalCreatureAI;
    uint8_t state(uint32_t boss) const {return bossState(boss);}
    void setMenu(uint32_t m,bool flags){menu=m;self->npcGossipMenuOverridden=true;self->npcGossipMenuOverride=m;g.npcSetFlags(*self,flags?3u:0u);}
    void emote(uint32_t e){self->npcEmoteState=e;self->npcEmoteStateSet=true;}
    void teleport(const float* p){nearTeleportTo(p[0],p[1],p[2],p[3]);setHomeHere();}
    void reset() override {
        scheduler.cancelAll();recentlySpoken=false;setReactState(0);setMenu(kMenuBefore,true);
        if(state(kBossBrann)==kLocalBossInProgress)setReactState(2); // the escort: he defends himself
        const uint32_t immune=kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc;
        if(state(kBossSjonnir)==kLocalBossDone){teleport(kSjonnirDone);setMenu(kMenuSjonnirEnd,true);emote(69);setUnitFlag(immune,true);}
        else if(state(kBossDoor)==kLocalBossDone){teleport(kDoorDone);setMenu(0,false);emote(375);setUnitFlag(immune,true);}
        else if(state(kBossTribunal)==kLocalBossDone){teleport(kTribunalDone);setMenu(kMenuDoor,true);setUnitFlag(immune,true);}
        else if(state(kBossBrann)==kLocalBossDone){teleport(kEscortDone);setMenu(kMenuStart,true);}
    }
    LocalRealmNpc* head(uint64_t id){return id?creatureUnit(id):nullptr;}
    void headSay(uint64_t id,uint8_t group){if(auto* h=head(id);h&&!h->dead)talkBy(*h,group);}
    LocalRealmPlayer* randomPlayer(float range) {
        std::vector<LocalRealmPlayer*> c;
        for(auto* p:players())if(p&&!p->dead&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&
           distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=range*range)c.push_back(p);
        return c.empty()?nullptr:c[urand(0,uint32_t(c.size()-1))];
    }
    /// The page of the current menu (gossip_menu text ids; 9670's option is the pin's update's).
    bool gossipHello(uint64_t player) override {
        auto* p=playerUnit(player);if(!p||!menu)return false;
        const char* option=menu==kMenuBefore?"Brann, it would be our honor!":menu==kMenuStart?"Let's move Brann, enough of the history lesson!":
            menu==kMenuEnd?"There will be plenty of time for this later Brann, we need to get moving!":menu==kMenuDoor?"We're with you Brann! Open it!":nullptr;
        const uint32_t text=menu==kMenuBefore?13100u:menu==kMenuStart?13101u:menu==kMenuEnd?14176u:menu==kMenuDoor?13883u:13308u;
        sendGossipPageText(*p,menu,0,option,text);
        return true;
    }
    void gossipSelect(uint64_t player,uint32_t menu_,uint32_t) override {
        if(auto* p=playerUnit(player))gossipClose(*p);
        g.npcSetFlags(*self,0u);
        switch(menu_) {
            case kMenuBefore:startEscort();break;
            case kMenuStart:startTribunal();break;
            case kMenuEnd:goToSjonnir();break;
            case kMenuDoor:openDoor();break;
            default:break;
        }
    }
    void gossipClose(LocalRealmPlayer& p){p.gossip.npcGuid=0;p.gossip.options.clear();g.gossipTouch(p);}
    // ---- the escort (ACTION_START_ESCORT_EVENT: LoadPath + MoveWaypoint(PATH_ESCORT, false))
    void startEscort() {
        talk(kSayEscortStart);setReactState(2);setMenu(0,false);
        setBossState(kBossBrann,kLocalBossInProgress);
        moveWaypoint(kPathEscort,false);
    }
    // ---- the Tribunal (ACTION_START_TRIBUNAL, InitializeEvent)
    void startTribunal() {
        setReactState(0);setMenu(0,false);
        movePoint(kPointConsole,897.1759f,331.77386f,203.70638f);
        setBossState(kBossTribunal,kLocalBossInProgress);
        setInstanceCriteria(7590,0,true); // SetData(DATA_BRANN_ACHIEVEMENT, true)
        if(auto* c=summon(kKaddrak,928.0f,331.276f,219.73332f,1.8326f,kLocalSummonTimed,580000))kaddrak=c->guid;
        if(auto* c=summon(kMarnak,891.309f,359.38196f,217.42168f,4.6774f,kLocalSummonTimed,580000))marnak=c->guid;
        if(auto* c=summon(kAbedneum,892.25f,331.25f,223.86833f,0.68067f,kLocalSummonTimed,580000))abedneum=c->guid;
        phase=1;phaseTalks(1);phaseAbilities(1);nextTransition();
    }
    void say(uint32_t ms,uint8_t group,uint8_t line){scheduler.scheduleGroup(ms,group,[this,line](LocalTaskContext&){talk(line);});}
    void headLine(uint32_t ms,uint8_t group,uint64_t* id,uint8_t line){scheduler.scheduleGroup(ms,group,[this,id,line](LocalTaskContext&){headSay(*id,line);});}
    void phaseTalks(uint8_t p) {
        switch(p) {
            case 1:say(0,kGroupPhase1,kSayIntro2);headLine(12500,kGroupPhase1,&abedneum,0);say(23500,kGroupPhase1,kSayA1);
                   headLine(29500,kGroupPhase1,&kaddrak,0);say(41500,kGroupPhase1,kSayA3);break;
            case 2:say(0,kGroupPhase2,kSayB1);headLine(3000,kGroupPhase2,&marnak,0);say(11000,kGroupPhase2,kSayB3);break;
            case 3:say(0,kGroupPhase3,kSayC1);headLine(5000,kGroupPhase3,&abedneum,1);say(12000,kGroupPhase3,kSayC3);break;
            default:break;
        }
    }
    /// SummonCreatureGroup(group, &summons) and each summon's DoZoneInCombat.
    void wave(uint32_t group) {for(auto* s:summonCreatureGroup(group)){waves.push_back(s->guid);doZoneInCombat(s);}}
    void phaseAbilities(uint8_t p) {
        switch(p) {
            case 1:
                scheduler.scheduleGroup(47000,kGroupAbilities,[this](LocalTaskContext& c){ // Kaddrak's Glare of the Tribunal
                    if(auto* k=head(kaddrak);k&&!k->dead&&randomPlayer(100.f))
                        for(auto* pl:players())if(pl&&!pl->dead&&pl->mapId==k->mapId&&pl->instanceId==k->instanceId&&
                           distance2(pl->x,pl->y,pl->z,k->x,k->y,k->z)<=80.f*80.f)g.npcAuraDamage(*k,*pl,kGlare,64,urand(237,265),players(),false);
                    c.repeat(1500);});
                scheduler.scheduleGroup(52000,kGroupAbilities,[this](LocalTaskContext& c){
                    wave(kGroupProtectors);c.repeat(isHeroic()?23500:32500);});
                break;
            case 2:
                scheduler.scheduleGroup(13000,kGroupAbilities,[this](LocalTaskContext& c){darkMatter();c.repeat(30000);});
                scheduler.scheduleGroup(20000,kGroupAbilities,[this](LocalTaskContext& c){
                    wave(kGroupStormcallers);c.repeat(isHeroic()?32000:41500);});
                break;
            case 3:
                scheduler.scheduleGroup(16000,kGroupAbilities,[this](LocalTaskContext& c){searingGaze();c.repeat(15000);});
                scheduler.scheduleGroup(27000,kGroupAbilities,[this](LocalTaskContext& c){
                    wave(kGroupGolem);c.repeat(isHeroic()?32000:45000);});
                break;
            default:break;
        }
    }
    void nextTransition() {
        scheduler.cancelGroup(kGroupTransition);
        if(phase<3)scheduler.scheduleGroup(100000,kGroupTransition,[this](LocalTaskContext&){transition(uint8_t(phase+1));});
        else if(phase==3)scheduler.scheduleGroup(100000,kGroupTransition,[this](LocalTaskContext&){endTribunal();});
    }
    void transition(uint8_t p){scheduler.cancelGroup(uint8_t(phase));phase=p;phaseTalks(p);phaseAbilities(p);nextTransition();}
    /// DoMarnakDarkMatter: the target heads for a character 5 s later and bursts 3 / 3.5 / 4.5 s after (by its distance).
    void darkMatter() {
        if(!head(marnak))return;
        const float sx=899.843f,sy=355.271f,sz=214.301f;
        scheduler.scheduleGroup(5000,kGroupAbilities,[this,sx,sy,sz](LocalTaskContext& c){
            auto* p=randomPlayer(100.f);if(!p)return;
            const float x=p->x,y=p->y,z=p->z;
            const float d=std::sqrt(distance2(sx,sy,sz,x,y,z));
            c.schedule(d<5.f?3000:d<30.f?3500:4500,[this,x,y,z](LocalTaskContext&){
                auto* m=head(marnak);if(!m)return;
                for(auto* pl:players())if(pl&&!pl->dead&&pl->mapId==me().mapId&&pl->instanceId==me().instanceId&&distance2(pl->x,pl->y,pl->z,x,y,z)<=25.f)
                    g.npcAuraDamage(*m,*pl,kDarkMatter,32,urand(1886,2116),players(),false);
            });
        });
    }
    void searingGaze() {
        if(!head(abedneum))return;
        if(auto* p=randomPlayer(100.f))gazes.push_back({p->x,p->y,p->z,10000,500});
    }
    void gazeTick(uint32_t diff) {
        auto* a=head(abedneum);
        for(auto& z:gazes) {
            z.leftMs=z.leftMs>diff?z.leftMs-diff:0;
            if(z.tickMs>diff){z.tickMs-=diff;continue;}
            z.tickMs+=500-diff;
            if(a&&!a->dead)for(auto* pl:players())if(pl&&!pl->dead&&pl->mapId==me().mapId&&pl->instanceId==me().instanceId&&distance2(pl->x,pl->y,pl->z,z.x,z.y,z.z)<=25.f)
                g.npcAuraDamage(*a,*pl,kSearingGaze,4,500,players(),false);
        }
        std::erase_if(gazes,[](const Patch& z){return !z.leftMs;});
    }
    void despawnWaves(){for(const auto id:waves)if(auto* s=creatureUnit(id))despawnOrUnsummon(*s);waves.clear();}
    void despawnHeads(){for(uint64_t* id:{&kaddrak,&marnak,&abedneum}){if(auto* h=head(*id))despawnOrUnsummon(*h);*id=0;}}
    void endTribunal() {
        scheduler.cancelAll();recentlySpoken=false;gazes.clear();
        say(0,kGroupEnd,kSayD1);headLine(5000,kGroupEnd,&abedneum,2);say(11000,kGroupEnd,kSayD3);
        scheduler.scheduleGroup(17000,kGroupEnd,[this](LocalTaskContext&){
            headSay(abedneum,3);despawnWaves();
            movePoint(kPointLore,917.253f,351.925f,203.69878f);
            setBossState(kBossTribunal,kLocalBossDone);
            g.encounterSpellCredit(me(),kCreditMarker); // CastSpell(SPELL_TRIBUNAL_CREDIT_MARKER): the encounter's credit
            if(auto* p=randomPlayer(200.f)) {
                summonGameObject(isHeroic()?kChestHeroic:kChest,880.406f,345.164f,203.706f,0.f,0);
                groupEventHappens(p->guid,kQuest);
            }
            emote(0);
        });
        // the lore conversation (SchedulePostFightConversation)
        static constexpr std::pair<uint32_t,uint8_t> brann[]={{25000,19},{31000,20},{43000,21},{67000,22},{95000,23},{119000,24},{145000,25},
            {167000,26},{184000,27},{214000,28},{240000,29},{256000,kSayEntranceMeet}};
        for(const auto& [ms,line]:brann)say(ms,kGroupEnd,line);
        headLine(36000,kGroupEnd,&abedneum,4);headLine(55000,kGroupEnd,&abedneum,5);headLine(72000,kGroupEnd,&abedneum,6);
        headLine(102000,kGroupEnd,&kaddrak,1);headLine(126000,kGroupEnd,&kaddrak,2);headLine(148000,kGroupEnd,&kaddrak,3);
        headLine(178000,kGroupEnd,&marnak,1);headLine(190000,kGroupEnd,&marnak,2);headLine(238000,kGroupEnd,&marnak,3);
        headLine(249000,kGroupEnd,&abedneum,7);
    }
    void resetEvent() {
        setGoState(findNearestGameObject(kConsole,100.f),1); // GO_STATE_READY
        scheduler.cancelAll();recentlySpoken=false;gazes.clear();despawnWaves();despawnHeads();phase=0;
    }
    void goToSjonnir() {
        talk(kSayEntranceMeet);setReactState(0);resetEvent();setMenu(0,false);emote(375);
        movePoint(kPointLeave,935.955f,371.031f,207.41751f);
    }
    void openDoor() {setMenu(0,false);self->npcWalking=true;movePoint(kPointDoor,1202.91f,667.049f,196.23315f);}
    void doAction(int32_t action) override {
        switch(action) {
            case 1: // ACTION_START_SJONNIR_FIGHT (Sjonnir's pull): SetWalk, MovePath(PATH_SJONNIR_FIGHT)
                self->npcWalking=true;moveWaypoint(kPathSjonnirFight,false);break;
            case 2: // ACTION_SJONNIR_DEAD
                scheduler.cancelAll();recentlySpoken=false;emote(0);setMenu(kMenuSjonnirEnd,true);setFacing(3.1472356f);
                say(10000,kGroupMisc,kSayVictory1);say(22500,kGroupMisc,kSayVictory2);
                scheduler.scheduleGroup(23500,kGroupMisc,[this](LocalTaskContext&){movePoint(kPointSjonnirDead,kSjonnirDone[0],kSjonnirDone[1],kSjonnirDone[2]);});
                break;
            case 3: // ACTION_SJONNIR_WIPE_START: DespawnOrUnsummon(0s, 5s)
                self->npcDespawnPending=true;self->npcDespawnDelayMs=1;self->respawnTimer=5.f;break;
            default:break;
        }
    }
    void pathEndReached(uint32_t path) override {
        if(path==kPathEscort) {
            setBossState(kBossBrann,kLocalBossDone);talk(kSayIntro1);setReactState(0);setHomeHere();setMenu(kMenuStart,true);
        } else if(path==kPathSjonnirFight) {
            self->npcWalking=false;emote(69);setGoState(findNearestGameObject(kSjonnirConsole,60.f),0);
        }
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint)return;
        switch(id) {
            case kPointConsole:emote(69);setGoState(findNearestGameObject(kConsole,60.f),0);break; // GO_STATE_ACTIVE
            case kPointLore:setFacing(3.926990747f);setHomeHere();setMenu(kMenuEnd,true);break;
            case kPointLeave:teleport(kTribunalDone);setMenu(kMenuDoor,true); // despawned and respawned before the door
                setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,true);break;
            case kPointDoor:
                emote(69);self->npcWalking=false;
                scheduler.scheduleGroup(3200,kGroupMisc,[this](LocalTaskContext&){
                    emote(0);setBossState(kBossDoor,kLocalBossDone);setGoState(findNearestGameObject(kSjonnirDoor,100.f),0);}); // the door opens
                scheduler.scheduleGroup(5600,kGroupMisc,[this](LocalTaskContext&){movePoint(kPointSjonnirFight,kDoorDone[0],kDoorDone[1],kDoorDone[2]);});
                break;
            case kPointSjonnirFight:emote(375);setHomeHere();talk(kSayFrontOfSjonnir);break;
            case kPointSjonnirDead:setFacing(kSjonnirDone[3]);setHomeHere();emote(69);setMenu(kMenuSjonnirEnd,true);break;
            default:break;
        }
    }
    void justSummoned(LocalRealmNpc&) override {}
    void damageTaken(uint64_t,uint32_t& damage) override {
        if(damage&&state(kBossTribunal)==kLocalBossInProgress)setInstanceCriteria(7590,0,false); // DATA_BRANN_ACHIEVEMENT false
    }
    void justDied(uint64_t) override {
        talk(kSayDeath);resetEvent();
        if(state(kBossTribunal)==kLocalBossInProgress)setBossState(kBossTribunal,kLocalBossNotStarted);
        if(state(kBossBrann)==kLocalBossInProgress)setBossState(kBossBrann,kLocalBossNotStarted);
    }
    void enterEvadeMode() override {
        if(state(kBossBrann)==kLocalBossInProgress)return; // the escort: no reset (its flags stay), the waypoint path goes on
        reset();
    }
    void updateAI(uint32_t diff) override {
        scheduler.update(diff);
        gazeTick(diff);
        // instance_halls_of_stone OnUnitDeath of a character during the Tribunal: ACTION_PLAYER_DEATH_IN_TRIBUNAL
        if(state(kBossTribunal)==kLocalBossInProgress)
            for(auto* p:players())if(p&&p->mapId==me().mapId&&p->instanceId==me().instanceId) {
                const bool seen=std::find(deadSeen.begin(),deadSeen.end(),p->guid)!=deadSeen.end();
                if(p->dead&&!seen) {
                    deadSeen.push_back(p->guid);
                    if(!recentlySpoken){talk(kSayPlayerDeath);recentlySpoken=true;
                        scheduler.scheduleGroup(6000,kGroupMisc,[this](LocalTaskContext&){recentlySpoken=false;});}
                } else if(!p->dead&&seen)std::erase(deadSeen,p->guid);
            }
        if(state(kBossBrann)!=kLocalBossInProgress)return;
        if(!updateVictim())return;
        doMeleeAttackIfReady();
    }
};

// port 27978 boss_sjonnir Northrend/Ulduar/HallsOfStone/boss_sjonnir.cpp
/// 4.1455 boss_sjonnir (normal difficulty): his timers run while he casts (ClearValidator). Engaged: his line, Lightning Shield
/// at 14-19 s, Chain Lightning on the tank at 6-12 s, Static Charge at a random character within 50 yd at 24 s (20 s), Lightning
/// Ring at 30 s (40 s) and a Forged Iron Dwarf from a pipe at 5 s (30 s). At 75 % health Forged Iron Troggs every 5-7 s instead,
/// at 50 % a Malformed Ooze every 3 s walking passive to the room's centre, at 25 % three friendly Earthen dwarves (a character's
/// faction) attacking him every 10-20 s; at 20 % Frenzy and the 5 s Lightning Ring every 11 s for the 40 s one. A slay line at
/// half chance, a death line. The summons stay 20 s after death (TEMPSUMMON_CORPSE_TIMED_DESPAWN). 4.1900 Brann's part
/// (PortBrannHallsOfStone): his pull closes Sjonnir's door and, the Tribunal done, sends Brann to the console
/// (ACTION_START_SJONNIR_FIGHT); his death opens the door and tells Brann (ACTION_SJONNIR_DEAD); his reset after the Tribunal
/// readies the console and sends Brann off (ACTION_SJONNIR_WIPE_START), the door open again when Brann opened it. Not run: the
/// pipes' animation. 4.1899 Abuse the Ooze (7593,
/// DATA_SJONNIR_ACHIEVEMENT): cleared at his reset, set at the fifth Iron Sludge killed (ACTION_SLUG_KILLED).
struct PortSjonnir : LocalBossAI {
    enum : uint32_t { kFrenzy=28747, kChainLightning=50830, kLightningShield=50831, kStaticCharge=50834, kLightningRing=50840,
                      kLightningRing5s=51849, kEarthenDwarf=27980, kOoze=27981, kForgedIronDwarf=27982, kForgedIronTrogg=27979,
                      kGroupSummons=1, kGroupLightningRing=2 };
    enum : uint8_t { kSayAggro=0, kSaySlay=1, kSayDeath=2 };
    static constexpr float kRoom[3][3]={{1293.0f,610.0f,199.3f},{1294.2f,724.3f,199.3f},{1295.2f,667.1f,189.7f}};
    uint8_t slugCount=0; // 4.1899 SlugeCount
    using LocalBossAI::LocalBossAI;
    void doAction(int32_t param) override {if(param==1&&++slugCount>=5)setInstanceCriteria(7593,0,true);} // ACTION_SLUG_KILLED
    LocalRealmNpc* summonAtPipe(uint32_t entry_) {const auto& p=kRoom[urand(0,1)];return summon(entry_,p[0],p[1],p[2],0.f,kLocalSummonCorpseTimed,20000);}
    LocalRealmNpc* brann(){return findNearestCreature(28070,400.f,true);}
    void reset() override {
        _reset();
        slugCount=0;setInstanceCriteria(7593,0,false); // SetData(DATA_SJONNIR_ACHIEVEMENT, false)
        if(bossState(2)==kLocalBossDone) { // 4.1900 the Tribunal done: the console ready, Brann sent off
            setGoState(findNearestGameObject(193906,100.f),1);
            if(auto* b=brann())doActionOf(*b,3);
        }
        if(bossState(5)==kLocalBossDone)setGoState(findNearestGameObject(191296,200.f),0); // Brann opened the door
        scheduler.clearValidator();
        scheduleHealthCheck({75},[this]{
            scheduler.cancelGroup(kGroupSummons);
            scheduler.scheduleGroup(1000,kGroupSummons,[this](LocalTaskContext& c){summonAtPipe(kForgedIronTrogg);c.repeat(5000,7000);});
        });
        scheduleHealthCheck({50},[this]{
            scheduler.cancelGroup(kGroupSummons);
            scheduler.scheduleGroup(3000,kGroupSummons,[this](LocalTaskContext& c){
                if(auto* ooze=summonAtPipe(kOoze)) {
                    ooze->npcReactState=0;
                    if(auto* ai=g.ensureCreatureAI(*ooze,players()))ai->movePoint(0,kRoom[2][0],kRoom[2][1],kRoom[2][2]);
                }
                c.repeat();
            });
        });
        scheduleHealthCheck({25},[this]{
            scheduler.cancelGroup(kGroupSummons);
            scheduler.scheduleGroup(1000,kGroupSummons,[this](LocalTaskContext& c){
                for(int i=0;i<3;++i)if(auto* dwarf=summonAtPipe(kEarthenDwarf)) {
                    if(const uint64_t t=selectTarget(Select::Random,0,100.f,true))if(auto* p=playerUnit(t);p&&p->race<g.raceFactions.size())
                        dwarf->npcFactionOverride=g.playerFactionId(*p);
                    attackStart(*dwarf,guid);
                }
                c.repeat(10000,20000);
            });
        });
        scheduleHealthCheck({20},[this]{
            scheduler.cancelGroup(kGroupLightningRing);
            doCastSelf(kFrenzy,true);
            scheduleTimedEvent(1000,1000,[this]{doCastSelf(kLightningRing5s);},11000);
        });
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();talk(kSayAggro);
        setGoState(findNearestGameObject(191296,200.f),1); // 4.1900 the door closes
        if(bossState(2)==kLocalBossDone)if(auto* b=brann())doActionOf(*b,1); // ACTION_START_SJONNIR_FIGHT
        scheduleTimedEvent(14000,19000,[this]{doCastSelf(kLightningShield);},14000,19000);
        scheduleTimedEvent(6000,12000,[this]{doCastVictim(kChainLightning);},6000,12000);
        scheduleTimedEvent(24000,24000,[this]{doCastRandomTarget(kStaticCharge,0,50.f);},20000);
        scheduler.scheduleGroup(30000,kGroupLightningRing,[this](LocalTaskContext& c){doCastAOE(kLightningRing);c.repeat(40000);});
        scheduler.scheduleGroup(5000,kGroupSummons,[this](LocalTaskContext& c){summonAtPipe(kForgedIronDwarf);c.repeat(30000);});
    }
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);} // SummonCreature, not DoSummon: no zone pull
    void justDied(uint64_t) override {
        talk(kSayDeath);_justDied();
        setGoState(findNearestGameObject(191296,200.f),0); // 4.1900 the door opens
        if(auto* b=brann())doActionOf(*b,2); // ACTION_SJONNIR_DEAD
    }
    void killedUnit(uint64_t) override {if(urand(0,1))return;talk(kSaySlay);}
};

// port 27982 boss_sjonnir_dwarf Northrend/Ulduar/HallsOfStone/boss_sjonnir.cpp
/// 4.1455 boss_sjonnir_dwarf (the Forged Iron Dwarf and Trogg): DoSpellAttackIfReady - Lightning Tether (the dwarf) or Lightning
/// Shock (the trogg) at the victim at each swing instead of the melee.
// port 27979 boss_sjonnir_dwarf Northrend/Ulduar/HallsOfStone/boss_sjonnir.cpp
struct PortSjonnirDwarf : LocalCreatureAI {
    enum : uint32_t { kForgedIronDwarf=27982, kLightningTether=50895, kLightningShock=50900 };
    using LocalCreatureAI::LocalCreatureAI;
    void updateAI(uint32_t) override {
        if(!updateVictim()||casting()||!attackReady())return;
        if(castSpell(victim(),entry==kForgedIronDwarf?kLightningTether:kLightningShock))self->attackTimer=g.npcAttackSeconds(*self);
    }
};

// port 28165 boss_sjonnir_iron_sludge Northrend/Ulduar/HallsOfStone/boss_sjonnir.cpp
/// 4.1455 boss_sjonnir_iron_sludge: Toxic Volley at 5 s (5 s); its death counts for Sjonnir (4.1899 his DoAction(ACTION_SLUG_KILLED)).
struct PortSjonnirIronSludge : LocalCreatureAI {
    enum : uint32_t { kToxicVolley=50838, evToxicVolley=11 };
    using LocalCreatureAI::LocalCreatureAI;
    void justDied(uint64_t) override {if(auto* s=findNearestCreature(27978,200.f,true))if(auto* ai=g.creatureAI(*s))ai->doAction(1);}
    void reset() override {events.reset();}
    void justEngagedWith(uint64_t) override {events.schedule(evToxicVolley,5000);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        if(events.execute()==evToxicVolley){doCastSelf(kToxicVolley);events.repeat(5000);}
        doMeleeAttackIfReady();
    }
};

// port 27981 boss_sjonnir_malformed_ooze Northrend/Ulduar/HallsOfStone/boss_sjonnir.cpp
/// 4.1455 boss_sjonnir_malformed_ooze: from its arrival at the room's centre every second another living ooze within 5 yd makes
/// both die and an Iron Sludge (28165, 20 s out of combat) in combat with the zone.
struct PortSjonnirMalformedOoze : LocalCreatureAI {
    enum : uint32_t { kOoze=27981, kIronSludge=28165, evCheck=10 };
    using LocalCreatureAI::LocalCreatureAI;
    void movementInform(uint32_t type,uint32_t id) override {if(type==kLocalMotionPoint&&id==0)events.reschedule(evCheck,1000);}
    void updateAI(uint32_t diff) override {
        events.update(diff);
        if(events.execute()!=evCheck)return;
        for(auto* other:creaturesWithEntryInRange(kOoze,5.f)) {
            if(other==self||other->dead||self->dead)continue;
            if(auto* sludge=summon(kIronSludge,self->x,self->y,self->z,0.f,kLocalSummonTimedOutOfCombat,20000)) {
                g.npcKillSelf(*self,players());g.npcKillSelf(*other,players());
                g.smartSetInCombatWithZone(*sludge,0.f,players());
                return;
            }
        }
        events.repeat(1000);
    }
};

// ---------------------------------------------------------------- 4.1455 Utgarde Pinnacle

// port 26861 boss_ymiron Northrend/UtgardeKeep/UtgardePinnacle/boss_ymiron.cpp
/// 4.1455 boss_ymiron (normal difficulty): the four boats in a random order at every reset; not selectable until Skadi is done.
/// Engaged: his line, Bane at 18 s (20-25 s), Fetid Rot on the tank at 8 s (10-13 s), Dark Slash at 28 s (30-35 s). Each third of
/// his health: his timers held 12 s, Screams of the Dead, not attackable, walking to the next boat (the last boat's spot left
/// burning); there the king's line and his channel at the boat's visual, and 6 s later the spirit king (not attackable or
/// selectable) channels at him, he chases again and gains the king's ability from 3 s: Ranulf's Spirit Burst every 10 s,
/// Torgyn's four Avenging Spirits every 15 s, Bjorn's one Spirit Fount following the tank, Haldor's Spirit Strike every 5 s.
/// A slay line at half chance, a death line. Deviations: Dark Slash deals its spell damage (the realm has no CastCustomSpell
/// for half the tank's health), the Spirit Fount keeps its own speed, and his combat movement is held on the way to a boat
/// (UNIT_FLAG_DISABLE_MOVE would stop the walk here).
struct PortKingYmiron : LocalCreatureAI {
    enum : uint32_t { kBane=48294, kDarkSlash=48292, kFetidRot=48291, kScreamsOfTheDead=51750, kSpiritBurst=48529, kSpiritStrike=48423,
                      kChannelSpiritToYmiron=48316, kChannelYmironToSpirit=48307, kSpiritFountAura=48380, kFlames=39199,
                      kSpiritFount=27339, kAvengingSpirit=27386, kWorldTrigger=12999,
                      kDataYmiron=3, kDataSkadi=2,
                      evHealthCheck=1, evBane=2, evFetidRot=3, evDarkSlash=4, evActivateBoat=5, evBjorn=6, evRanulf=7, evHaldor=8, evTorgyn=9 };
    enum : uint8_t { kSayAggro=0, kSaySlay=1, kSayDeath=2 };
    // BoatStructure: the boat's king stands by it (trigger), its visual is summoned (npc).
    struct Boat { uint32_t trigger,npc;uint8_t say;float moveX,moveY,moveZ,spawnX,spawnY,spawnZ,spawnO; };
    static constexpr Boat kBoats[4]={{27308,27311,5,404.379f,-335.335f,104.756f,413.594f,-335.408f,107.995f,3.157f},
        {27309,27312,6,380.813f,-335.069f,104.756f,369.994f,-334.771f,107.995f,6.232f},
        {27303,27304,3,381.546f,-314.362f,104.756f,370.841f,-314.426f,107.995f,6.232f},
        {27307,27310,4,404.310f,-314.761f,104.756f,413.992f,-314.703f,107.995f,3.157f}};
    std::vector<uint64_t> kings,flames;uint8_t boatNum=0;std::array<uint8_t,4> order{};
    using LocalCreatureAI::LocalCreatureAI;
    const Boat& boat(uint8_t i) const {return kBoats[order[i]];}
    void despawnAll(std::vector<uint64_t>& list){for(const auto s:list)if(auto* m=creatureUnit(s))despawnOrUnsummon(*m);list.clear();}
    void reset() override {
        order={0,1,2,3};
        for(uint8_t i=3;i>0;--i)std::swap(order[i],order[urand(0,i)]);
        events.reset();despawnAll(kings);despawnAll(flames);boatNum=0;
        setUnitFlag(kLocalUnitFlagNonAttackable,false);setCombatMovement(true);
        setInstanceData(kDataYmiron,kLocalBossNotStarted);
        // SetData(DATA_YMIRON_ACHIEVEMENT, true) (King's Bane). His SpellHitTarget of the Bane trigger 59302 clears it, but
        // Bane 48294's proc aura names no trigger spell in Spell.dbc (and no spell_proc row adds one): 59302 is never cast there.
        setInstanceCriteria(7598,0,true);
        setUnitFlag(kLocalUnitFlagNotSelectable,instanceData(kDataSkadi)!=kLocalBossDone);
    }
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);
        setInstanceData(kDataYmiron,kLocalBossInProgress);
        if(instanceData(kDataSkadi)==kLocalBossDone)setUnitFlag(kLocalUnitFlagNotSelectable,false);
        events.reschedule(evBane,18000);events.reschedule(evFetidRot,8000);events.reschedule(evDarkSlash,28000);events.reschedule(evHealthCheck,1000);
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||id!=0||!boatNum)return;
        talk(boat(boatNum-1).say);
        if(auto* visual=findNearestCreature(boat(boatNum-1).trigger,50.f))castSpell(visual->guid,kChannelYmironToSpirit,true);
        events.schedule(evActivateBoat,6000);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evHealthCheck:
                if(boatNum<4&&float(self->health)<std::max(0.f,float(self->maxHealth)*(1.f-(isHeroic()?0.2f:0.334f)*float(boatNum+1)))) {
                    events.delayEvents(12000);
                    setUnitFlag(kLocalUnitFlagNonAttackable,true);
                    interruptNonMeleeSpells();
                    castSpell(guid,kScreamsOfTheDead,true);
                    setCombatMovement(false);
                    movePoint(0,boat(boatNum).moveX,boat(boatNum).moveY,boat(boatNum).moveZ);
                    despawnAll(kings);
                    if(boatNum)if(auto* t=summon(kWorldTrigger,boat(boatNum-1).spawnX,boat(boatNum-1).spawnY,boat(boatNum-1).spawnZ,0.f,kLocalSummonTimed,1800000)) {
                        addAura(kFlames,t->guid);flames.push_back(t->guid);
                    }
                    ++boatNum;
                }
                events.repeat(1000);
                break;
            case evBane:castSpell(guid,kBane);events.repeat(urand(20000,25000));break;
            case evFetidRot:doCastVictim(kFetidRot);events.repeat(urand(10000,13000));break;
            case evDarkSlash:doCastVictim(kDarkSlash);events.repeat(urand(30000,35000));break;
            case evActivateBoat: {
                const auto& b=boat(boatNum-1);
                if(auto* king=summon(b.npc,b.spawnX,b.spawnY,b.spawnZ,b.spawnO,kLocalSummonCorpse,0)) {
                    setUnitFlag(kLocalUnitFlagNonAttackable,false);
                    castSpellBy(*king,guid,kChannelSpiritToYmiron,true);
                    kings.push_back(king->guid);
                    g.npcSetUnitFlags(*king,kLocalUnitFlagNonAttackable|kLocalUnitFlagNotSelectable,true);
                    setCombatMovement(true);moveChase();
                    events.cancelGroup(1);
                    const uint32_t ability=order[boatNum-1]==0?evRanulf:order[boatNum-1]==1?evTorgyn:order[boatNum-1]==2?evBjorn:evHaldor;
                    events.schedule(ability,3000,1);
                }
                break;
            }
            case evBjorn:
                if(auto* fount=summon(kSpiritFount,385.f+float(urand(0,9)),-330.f+float(urand(0,9)),104.756f,0.f,kLocalSummonTimedOutOfCombat,180000)) {
                    kings.push_back(fount->guid);
                    addAura(kSpiritFountAura,fount->guid);
                    g.npcSetUnitFlags(*fount,kLocalUnitFlagNotSelectable,true);
                    if(victim())moveFollowBy(*fount,victim(),0.f,float(urand(0,628))/100.f);
                }
                break;
            case evHaldor:doCastVictim(kSpiritStrike);events.repeat(5000);break;
            case evRanulf:castSpell(guid,kSpiritBurst);events.repeat(10000);break;
            case evTorgyn:
                for(uint8_t i=0;i<4;++i)if(auto* spirit=summon(kAvengingSpirit,self->x+float(urand(0,9)),self->y+float(urand(0,9)),self->z,0.f,kLocalSummonTimedOutOfCombat,30000)) {
                    kings.push_back(spirit->guid);g.smartSetInCombatWithZone(*spirit,0.f,players());
                }
                events.repeat(15000);
                break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
    void justDied(uint64_t) override {talk(kSayDeath);despawnAll(kings);despawnAll(flames);setInstanceData(kDataYmiron,kLocalBossDone);}
    void killedUnit(uint64_t) override {if(urand(0,1))return;talk(kSaySlay);}
    void enterEvadeMode() override {setCombatMovement(true);reset();}
};

// ---------------------------------------------------------------- 4.1455 The Violet Hold
// The prison bosses wait in their cells (their templates not attackable) until instance_violet_hold's portal event releases
// them; an evade makes them not attackable again. MoveInLineOfSight is empty for each: no proximity aggro.
/// Creature::IsInCombat as the ports see it: a threat entry.
static bool localPortInCombat(const LocalRealmNpc& m){return std::any_of(m.threat.begin(),m.threat.end(),[](const auto& e){return e.guid!=0;});}

// port 29313 boss_ichoron Northrend/VioletHold/boss_ichoron.cpp
/// 4.1455 boss_ichoron (normal difficulty): engaged, his line, Protective Bubble on himself and Water Bolt Volley at 7-12 s
/// (10-15 s). The bubble gone: his line, the zone pulled, Water Blast at every character, Drained, not selectable, and ten Ichor
/// Globules (two at each of five spots, 60 s) following him slowly; 15 s later or once no globule lives, Drained ends and the
/// bubble returns (with its line) unless he is below 25 %. A globule reaching him heals him 1 % (and ends the drain), a killed
/// one costs him 3 % (never his last point). Below 25 % (not drained) Frenzy with its line. Slay and death lines. Not run: the
/// water-element display, the globules' slow run speed. 4.1899 DATA_ACHIEV (Dehydration): set at his engage, cleared by a
/// globule reaching him.
struct PortIchoron : LocalBossAI {
    enum : uint32_t { kDrained=59820, kFrenzy=54312, kProtectiveBubble=54306, kWaterBlast=54237, kWaterBoltVolley=54241,
                      kCreateGlobuleVisual=54260, kIchorGlobule=29321, kActionHit=1, kActionKilled=2, evVolley=1, evDrainedCheck=2 };
    enum : uint8_t { kSayAggro=0, kSaySlay=1, kSayDeath=2, kSayEnrage=4, kSayShatter=5, kSayBubble=6 };
    static constexpr float kSpawns[5][4]={{1840.64f,795.407f,44.079f,1.676f},{1886.24f,757.733f,47.750f,5.201f},
        {1877.91f,845.915f,43.417f,3.560f},{1918.97f,850.645f,47.225f,4.136f},{1935.50f,796.224f,52.492f,4.224f}};
    bool exploded=false,frenzy=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {_reset();exploded=false;frenzy=false;setUnitFlag(kLocalUnitFlagNotSelectable,false);}
    void doAction(int32_t action) override {
        if(self->dead)return;
        if(action==int32_t(kActionHit)) {
            setInstanceCriteria(7320,7587,false); // 4.1899 ACTION_WATER_ELEMENT_HIT: SetData(DATA_ACHIEV, 0)
            self->health=std::min(self->maxHealth,self->health+self->maxHealth/100);
            if(exploded)explodeCompleted();
        } else if(action==int32_t(kActionKilled)) {
            const uint32_t damage=std::min(self->maxHealth*3/100,self->health?self->health-1:0);
            self->health-=damage;
        }
    }
    void explodeCompleted() {
        exploded=false;
        removeAurasDueToSpell(kDrained);
        if(!healthBelowPct(25)){talk(kSayBubble);doCastSelf(kProtectiveBubble,true);}
        setUnitFlag(kLocalUnitFlagNotSelectable,false);
    }
    void justEngagedWith(uint64_t) override {
        exploded=false;frenzy=false;
        _justEngagedWith();talk(kSayAggro);
        setInstanceCriteria(7320,7587,true); // 4.1899 SetData(DATA_ACHIEV, 1)
        doCastSelf(kProtectiveBubble,true);
        events.reschedule(evVolley,urand(7000,12000));
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(!frenzy&&!exploded&&healthBelowPct(25)){talk(kSayEnrage);doCastSelf(kFrenzy,true);frenzy=true;}
        if(!frenzy) {
            if(!exploded) {
                if(!unitHasAura(guid,kProtectiveBubble)) {
                    interruptNonMeleeSpells();
                    talk(kSayShatter);
                    doZoneInCombat();
                    for(auto* p:players())if(p&&!p->dead&&p->mapId==self->mapId&&p->instanceId==self->instanceId)castSpell(p->guid,kWaterBlast,true);
                    doCastSelf(kDrained,true);
                    exploded=true;
                    events.cancel(evVolley);
                    events.reschedule(evDrainedCheck,15000);
                    setUnitFlag(kLocalUnitFlagNotSelectable,true);
                    for(const auto& s:kSpawns) {
                        const float angle=float(urand(0,6283))/1000.f,dx=2.5f*std::cos(angle),dy=2.5f*std::sin(angle);
                        summon(kIchorGlobule,s[0]+dx,s[1]+dy,s[2],s[3],kLocalSummonTimedOrDead,60000);
                        summon(kIchorGlobule,s[0]-dx,s[1]-dy,s[2],s[3],kLocalSummonTimedOrDead,60000);
                    }
                }
            } else if(events.execute()==evDrainedCheck)explodeCompleted();
            else {
                bool alive=false;
                for(const auto s:summons)if(auto* m=creatureUnit(s);m&&!m->dead){alive=true;break;}
                if(!alive)explodeCompleted();
            }
        }
        if(!exploded&&events.execute()==evVolley){doCastAOE(kWaterBoltVolley);events.repeat(urand(10000,15000));}
        doMeleeAttackIfReady();
    }
    void justSummoned(LocalRealmNpc& s) override {
        moveFollowBy(s,guid,0.f,0.f);
        castSpell(s.guid,kCreateGlobuleVisual,true);
        LocalBossAI::justSummoned(s);
    }
    void justDied(uint64_t) override {talk(kSayDeath);exploded=false;setUnitFlag(kLocalUnitFlagNotSelectable,false);_justDied();}
    void killedUnit(uint64_t victim) override {if(victim!=guid)talk(kSaySlay);}
    void enterEvadeMode() override {setUnitFlag(kLocalUnitFlagNonAttackable,true);_enterEvadeMode();}
};

// port 29321 npc_ichor_globule Northrend/VioletHold/boss_ichoron.cpp
/// 4.1455 npc_ichor_globule: the visual from Ichoron makes it cast Water Globule on itself; every second within 2 yd of Ichoron it
/// heals him and is gone; killed, Splash and 3 % of Ichoron's health. It attacks nothing.
struct PortIchorGlobule : LocalCreatureAI {
    enum : uint32_t { kIchoron=29313, kSplash=59516, kWaterGlobule=54268, kCreateGlobuleVisual=54260, evRangeCheck=1 };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reschedule(evRangeCheck,1000);}
    void spellHit(uint64_t,uint32_t spell) override {if(spell==kCreateGlobuleVisual)doCastSelf(kWaterGlobule,true);}
    void updateAI(uint32_t diff) override {
        events.update(diff);
        if(events.execute()!=evRangeCheck)return;
        if(auto* ichoron=findNearestCreature(kIchoron,250.f);ichoron&&withinDist(ichoron->guid,2.f)) {
            doActionOf(*ichoron,PortIchoron::kActionHit);
            despawnOrUnsummon(*self);
            return;
        }
        events.repeat(1000);
    }
    void justDied(uint64_t) override {
        doCastSelf(kSplash,true);
        if(auto* ichoron=findNearestCreature(kIchoron,250.f))doActionOf(*ichoron,PortIchoron::kActionKilled);
    }
};

// port 29312 boss_lavanthor Northrend/VioletHold/boss_lavanthor.cpp
/// 4.1455 boss_lavanthor (normal difficulty): Firebolt on the tank at 1 s (5-13 s), Flame Breath at 5 s (10-15 s). Not run: Lava
/// Burn (54249, its summoned object refused by the generator).
struct PortLavanthor : LocalBossAI {
    enum : uint32_t { kFirebolt=54235, kFlameBreath=54282, evFirebolt=1, evFlameBreath=2 };
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();events.reschedule(evFirebolt,1000);events.reschedule(evFlameBreath,5000);
        if(isHeroic())events.reschedule(3,3000); // 4.1707 IsHeroic(): Cauterizing Flames 59466 at 3 s (10-16 s)
    }
    void executeEvent(uint32_t id) override {
        if(id==evFirebolt){doCastVictim(kFirebolt);events.repeat(urand(5000,13000));}
        else if(id==evFlameBreath){doCastVictim(kFlameBreath);events.repeat(urand(10000,15000));}
        else if(id==3){doCastAOE(59466);events.repeat(urand(10000,16000));}
    }
    void enterEvadeMode() override {setUnitFlag(kLocalUnitFlagNonAttackable,true);_enterEvadeMode();}
};

// port 29315 boss_erekem Northrend/VioletHold/boss_erekem.cpp
/// 4.1455 boss_erekem (normal difficulty): engaged, his line, Earth Shield and his two guards (29395) attacking; Bloodlust at 15 s
/// (35-45 s), Break Bonds at 9-14 s (16-22 s), Chain Heal at once (8-11 s, 3-6 s once a guard is dead) on himself below 85 %, else a
/// guard below 75 %, else himself; Earth Shield every 20 s, Earth Shock on the tank at 2-8 s (8-13 s), Lightning Bolt at a random
/// character within 35 yd at 5-10 s (15-25 s). Slay and death lines. (Heroic's Stormstrike is left out.)
struct PortErekem : LocalBossAI {
    enum : uint32_t { kBloodlust=54516, kBreakBonds=59463, kChainHeal=54481, kEarthShield=54479, kEarthShock=54511, kLightningBolt=53044,
                      kGuard=29395, evBloodlust=1, evBreakBonds=2, evChainHeal=3, evEarthShield=4, evEarthShock=5, evLightningBolt=6 };
    enum : uint8_t { kSayAggro=0, kSaySlay=1, kSayDeath=2 };
    using LocalBossAI::LocalBossAI;
    std::vector<LocalRealmNpc*> guards(){auto list=creaturesWithEntry(kGuard);if(list.size()>2)list.resize(2);return list;}
    void justEngagedWith(uint64_t who) override {
        _justEngagedWith();talk(kSayAggro);
        doCastSelf(kEarthShield);
        events.reschedule(evBloodlust,15000);events.reschedule(evBreakBonds,urand(9000,14000));events.reschedule(evChainHeal,0);
        events.reschedule(evEarthShield,20000);events.reschedule(evEarthShock,urand(2000,8000));events.reschedule(evLightningBolt,urand(5000,10000));
        if(isHeroic())events.reschedule(7,3000); // 4.1707 IsHeroic(): Stormstrike 51876 at his victim every 3 s once both guards are dead
        for(auto* guard:guards())if(!guard->dead&&!localPortInCombat(*guard))attackStart(*guard,who);
    }
    uint64_t chainHealTarget() {
        if(healthBelowPct(85))return guid;
        for(auto* guard:guards())if(!guard->dead&&guard->health*100<=uint64_t(guard->maxHealth)*75)return guard->guid;
        return guid;
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evBloodlust:doCastAOE(kBloodlust);events.repeat(urand(35000,45000));break;
            case 7: { // 4.1707 EVENT_SPELL_STORMSTRIKE
                const auto list=guards();
                if(list.size()==2&&list[0]->dead&&list[1]->dead)doCastVictim(51876);
                events.repeat(3000);break;
            }
            case evBreakBonds:doCastAOE(kBreakBonds);events.repeat(urand(16000,22000));break;
            case evChainHeal: {
                castSpell(chainHealTarget(),kChainHeal);
                bool guardDead=false;for(auto* guard:guards())if(guard->dead)guardDead=true;
                events.repeat(guardDead?urand(3000,6000):urand(8000,11000));
                break;
            }
            case evEarthShield:doCastSelf(kEarthShield);events.repeat(20000);break;
            case evEarthShock:doCastVictim(kEarthShock);events.repeat(urand(8000,13000));break;
            case evLightningBolt:doCastRandomTarget(kLightningBolt,0,35.f);events.repeat(urand(15000,25000));break;
            default:break;
        }
    }
    void justDied(uint64_t) override {talk(kSayDeath);_justDied();}
    void killedUnit(uint64_t victim) override {if(victim!=guid)talk(kSaySlay);}
    void enterEvadeMode() override {setUnitFlag(kLocalUnitFlagNonAttackable,true);_enterEvadeMode();}
};

// npc_erekem_guard (29395) is ported in local_instance_npc_ports.inc (4.1453).

// port 31134 boss_cyanigosa Northrend/VioletHold/boss_cyanigosa.cpp
/// 4.1455 boss_cyanigosa (normal difficulty): engaged, her line; Arcane Vacuum at 30 s (30 s) with the threat reset and 3 s rooted,
/// Blizzard at a random character within 45 yd at 5-10 s (15 s), Tail Sweep on the tank at 15-20 s (15-20 s), Uncontrollable
/// Energy at 5-8 s (20-25 s). Slay and death lines. Not run: the vacuum's pull of its targets above her (NearTeleportTo of a
/// character), heroic Mana Destruction. Her lines are not in the installed creature texts, so her talk stays silent here.
struct PortCyanigosa : LocalBossAI {
    /// 4.1900 Tail Sweep 58690: SPELL_ATTR0_CU_CONE_BACK (spell_custom_attr since 2026_06_11_02) - the cone behind her
    /// (Unit::isInBack, 90 degrees) within 30 yd: 1576-1926 physical at each character there. Carried (the decoder has no rear
    /// cone); its EFFECT_1 INTERRUPT_CAST is not kept (deviation).
    void tailSweep() {
        const float back=me().orientation+float(M_PI);
        for(auto* p:players()) {
            if(!p||p->dead||!p->health||p->mapId!=me().mapId||p->instanceId!=me().instanceId)continue;
            const float dx=p->x-me().x,dy=p->y-me().y;
            if(dx*dx+dy*dy>30.f*30.f)continue;
            float rel=std::atan2(dy,dx)-back;
            while(rel>float(M_PI))rel-=2.f*float(M_PI);
            while(rel<-float(M_PI))rel+=2.f*float(M_PI);
            if(std::fabs(rel)>float(M_PI)/4.f)continue;
            g.npcAuraDamage(*self,*p,kTailSweep,1,urand(1576,1926),players(),false);
        }
    }
    enum : uint32_t { kArcaneVacuum=58694, kBlizzard=58693, kTailSweep=58690, kUncontrollableEnergy=58688,
                      evArcaneVacuum=1, evBlizzard=2, evManaDestruction=3, evTailSweep=4, evUncontrollableEnergy=5, evUnroot=6 };
    enum : uint8_t { kSayAggro=0, kSaySlay=1, kSayDeath=2 };
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();talk(kSayAggro);
        events.reschedule(evArcaneVacuum,30000);events.reschedule(evBlizzard,urand(5000,10000));
        events.reschedule(evTailSweep,urand(15000,20000));events.reschedule(evUncontrollableEnergy,urand(5000,8000));
        if(isHeroic())events.reschedule(evManaDestruction,20000); // 4.1707 IsHeroic(): Mana Destruction 59374 at a random character within 50 yd at 20 s (20 s)
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evArcaneVacuum:
                doCastAOE(kArcaneVacuum);resetAllThreat();
                setUnitFlag(kLocalUnitFlagDisableMove,true);self->attackTimer=3.f;
                events.repeat(30000);events.schedule(evUnroot,3000);
                break;
            case evUnroot:setUnitFlag(kLocalUnitFlagDisableMove,false);break;
            case evBlizzard:doCastRandomTarget(kBlizzard,0,45.f);events.repeat(15000);break;
            case evTailSweep:tailSweep();events.repeat(urand(15000,20000));break;
            case evUncontrollableEnergy:doCastVictim(kUncontrollableEnergy);events.repeat(urand(20000,25000));break;
            case evManaDestruction:doCastRandomTarget(59374,0,50.f);events.repeat(20000);break;
            default:break;
        }
    }
    void justDied(uint64_t) override {talk(kSayDeath);_justDied();}
    void killedUnit(uint64_t victim) override {if(victim!=guid)talk(kSaySlay);}
    void enterEvadeMode() override {setUnitFlag(kLocalUnitFlagDisableMove,false);setUnitFlag(kLocalUnitFlagNonAttackable,true);_enterEvadeMode();}
};

// ---------------------------------------------------------------- 4.1455 The Oculus

// port 27656 boss_eregos Northrend/Nexus/Oculus/boss_eregos.cpp
/// 4.1455 boss_eregos (normal difficulty): not attackable until Urom is done. Engaged: his line, the zone pulled, Arcane Barrage
/// on the tank at once (2.5 s), Arcane Volley at 5 s (8 s), Enraged Assault with its line at 35 s (35 s), and every 40 s from 40 s
/// five Ley-Guardian Whelps within 8 s, each within 25 yd of him (5 s out of combat) and pulled into the zone. His timers stand
/// while the drakes' Stop Time holds him; he swings before his event. Slay and death lines; at death the spotlight. Not run:
/// the drake-colour achievement data.
/// 4.1895 heroic (IsHeroic): DamageTaken at 60 % and 20 % (two shifts) starts Planar Shift - his shield line, Planar Shift 51162
/// on himself (his timers stand while he holds it) and three Planar Anomalies (30879, despawning after 17 s) at him, each with
/// its visual 57971 and Planar Aura damage 59379 on itself, chasing a random character within 300 yd. The aura's 15 s duration
/// override (Aura::SetDuration) is not carried.
struct PortEregos : LocalCreatureAI {
    enum : uint32_t { kArcaneBarrage=50804, kArcaneVolley=51153, kEnragedAssault=51170, kDrakeStopTime=49838, kLeyGuardianWhelp=28276,
                      kSpotlight=191351, kDataUrom=2, kDataEregos=3, kPlanarShift=51162, kPlanarAnomaly=30879, kPlanarAuraVisual=57971,
                      kPlanarAuraDamage=59379,
                      evArcaneBarrage=1, evArcaneVolley=2, evEnragedAssault=3, evPlanarShift=4, evSummonWhelps=5, evSummonSingleWhelp=6 };
    enum : uint8_t { kSayAggro=1, kSayEnrage=2, kSayKill=3, kSayDeath=4, kSayShield=5 };
    uint32_t shiftNumber=0;
    using LocalCreatureAI::LocalCreatureAI;
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalCreatureAI::damageTaken(attacker,damage);
        if(!isHeroic())return; // 4.1895 !me->GetMap()->IsHeroic(): no shift
        if(shiftNumber<=1&&uint64_t(me().health)*100u/std::max<uint32_t>(1,me().maxHealth)<=60u-shiftNumber*40u){++shiftNumber;events.reschedule(evPlanarShift,0);}
    }
    void reset() override {
        shiftNumber=0;
        setInstanceData(kDataEregos,kLocalBossNotStarted);
        setUnitFlag(kLocalUnitFlagNonAttackable,instanceData(kDataUrom)!=kLocalBossDone);
        events.reset();
    }
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);
        setInstanceData(kDataEregos,kLocalBossInProgress);
        // DATA_AMBER / EMERALD / RUBY_VOID: no living drake of the kind within 750 yd (Amber / Emerald / Ruby Void)
        setInstanceCriteria(7325,0,!findNearestCreature(27755,750.f,true)); // Amber Drake
        setInstanceCriteria(7324,0,!findNearestCreature(27692,750.f,true)); // Emerald Drake
        setInstanceCriteria(7323,0,!findNearestCreature(27756,750.f,true)); // Ruby Drake
        setInCombatWithZone();
        events.reschedule(evArcaneBarrage,0);events.reschedule(evArcaneVolley,5000);
        events.reschedule(evEnragedAssault,35000);events.reschedule(evSummonWhelps,40000);
    }
    void justDied(uint64_t) override {
        talk(kSayDeath);
        setInstanceData(kDataEregos,kLocalBossDone);
        summonGameObject(kSpotlight,1018.06f,1051.09f,605.619019f,0.f,0);
    }
    void killedUnit(uint64_t) override {talk(kSayKill);}
    void justSummoned(LocalRealmNpc& s) override {if(s.entry==kLeyGuardianWhelp)g.zoneInCombat(s,players());}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(unitHasAura(guid,kDrakeStopTime)||unitHasAura(guid,kPlanarShift))return; // HasAnyAuras(PLANAR_SHIFT, DRAKE_STOP_TIME)
        events.update(diff);
        if(casting())return;
        doMeleeAttackIfReady();
        switch(events.execute()) {
            case evPlanarShift:
                talk(kSayShield);castSpell(guid,kPlanarShift);
                for(uint8_t i=0;i<3;++i)if(const uint64_t t=selectTarget(Select::Random,0,300.f,false))
                    if(auto* pa=summon(kPlanarAnomaly,self->x,self->y,self->z,self->orientation,kLocalSummonTimed,17000)) {
                        castSpellBy(*pa,pa->guid,kPlanarAuraVisual,true);castSpellBy(*pa,pa->guid,kPlanarAuraDamage,true);
                        attackStart(*pa,t);
                    }
                break;
            case evArcaneBarrage:if(victim())castSpell(victim(),kArcaneBarrage);events.repeat(2500);break;
            case evArcaneVolley:castSpell(guid,kArcaneVolley);events.repeat(8000);break;
            case evEnragedAssault:talk(kSayEnrage);castSpell(guid,kEnragedAssault);events.repeat(35000);break;
            case evSummonWhelps:for(uint8_t i=0;i<5;++i)events.schedule(evSummonSingleWhelp,urand(0,8000));events.repeat(40000);break;
            case evSummonSingleWhelp: {
                const auto offset=[this]{return float(urand(0,5000))/100.f-25.f;};
                const float x=self->x+offset(),y=self->y+offset(),z=self->z+offset();
                summon(kLeyGuardianWhelp,x,y,z,0.f,kLocalSummonTimedOutOfCombat,5000);
                break;
            }
            default:break;
        }
    }
};

// ---------------------------------------------------------------- 4.1455 The Underbog

// port 17882 boss_the_black_stalker Outland/CoilfangReservoir/underbog/boss_the_black_stalker.cpp
/// 4.1455 boss_the_black_stalker (normal difficulty): Chain Lightning at a random character at 6 s (9 s), Static Charge at 10 s
/// (10 s); 5 s into the fight more than 60 yd from home she evades. A summon attacks a random target (else her victim) and is
/// dropped from her list at its death. Not run: Levitate (31704 and its chain of spell scripts - Levitation Pulse, Someone Grab
/// Me, Magnetic Pull, Suspension - refused by the generator). 4.1895 heroic (IsHeroic): Summon Spore Strider 38755 at 10-15 s
/// (10-15 s), each strider sent at a random target by JustSummoned.
struct PortBlackStalker : LocalBossAI {
    enum : uint32_t { kChainLightning=31717, kStaticCharge=31715 };
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t) override {
        scheduler.schedule(6000,[this](LocalTaskContext& c){doCastRandomTarget(kChainLightning);c.repeat(9000);})
            .schedule(10000,[this](LocalTaskContext& c){doCastRandomTarget(kStaticCharge);c.repeat(10000);})
            .schedule(5000,[this](LocalTaskContext&){
                if(std::sqrt(distance2(self->x,self->y,self->z,self->homeX,self->homeY,self->homeZ))>60.f)enterEvadeModeOf(*self);
            });
        if(isHeroic())scheduler.schedule(10000,15000,[this](LocalTaskContext& c){doCastSelf(38755);c.repeat(10000,15000);}); // 4.1895 SPELL_SUMMON_SPORE_STRIDER
        _justEngagedWith();
    }
    void justSummoned(LocalRealmNpc& s) override {
        if(const uint64_t t=selectTarget(Select::Random,0,0.f,false,false))attackStart(s,t);
        else if(victim())attackStart(s,victim());
        LocalBossAI::justSummoned(s);
    }
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {std::erase(summons,s.guid);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        scheduler.update(diff);
        doMeleeAttackIfReady();
    }
};

// ---------------------------------------------------------------- 4.1464 The Violet Hold portal event
// The portals, their trash and the saboteur of instance_violet_hold's event (the Violet Hold part of local_instance_ports.inc).

// port 31011 npc_vh_teleportation_portal Northrend/VioletHold/violet_hold.cpp
/// 4.1464 npc_vh_teleportation_portal: a wave not a sixth one brings at 10 s either a Portal Guardian or Keeper (its channel on
/// it, three azure trash every 20 s from 20 s, four from wave 12) or two elites (three from wave 12); the sixth waves bring the
/// saboteur at 3 s and the portal goes 3 s later. A keeper's portal dies once its channel ends with no keeper alive, an elites'
/// portal once its summons are all dead; its death (but a sixth wave's) brings the next portal in 3 s. Not run: the elites'
/// portal turning invisible.
struct PortVhTeleportationPortal : LocalCreatureAI {
    enum : uint32_t { kPortalChannel=58012, kGuardian=30660, kKeeper1=30695, kKeeper2=30893, kSaboteur=31079,
                      evKeeperOrGuardian=1, evKeeperTrash=2, evElites=3, evSaboteur=4 };
    static constexpr uint32_t kTrash[8]={30661,30961,30662,30962,30664,30963,30663,30918};
    static constexpr uint32_t kElites[4]={30666,30668,32191,30667};
    std::vector<uint64_t> mobs;uint8_t wave=0,addValue=0;bool keeperOrGuardian=false,spawned=false,started=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        if(started)return;
        started=true;
        wave=self->instanceId?g.violetHoldWave(self->instanceId):0;
        addValue=wave<12?0:1;
        events.reset();
        if(wave%6!=0)events.reschedule(urand(0,1)?evKeeperOrGuardian:evElites,10000);
        else events.reschedule(evSaboteur,3000);
    }
    LocalRealmNpc* doSummon(uint32_t entry_,uint8_t type) {
        float x=self->x,y=self->y,z=self->z;g.npcRandomPoint(self->x,self->y,self->z,2.f,x,y,z);
        return summon(entry_,x,y,z,self->orientation,type,0);
    }
    void updateAI(uint32_t diff) override {
        events.update(diff);
        switch(events.execute()) {
            case evKeeperOrGuardian: {
                keeperOrGuardian=true;spawned=true;
                static constexpr uint32_t kinds[3]={kGuardian,kKeeper1,kKeeper2};
                if(auto* c=doSummon(kinds[urand(0,2)],kLocalSummonDead))castSpell(c->guid,kPortalChannel);
                events.reschedule(evKeeperTrash,20000);
                break;
            }
            case evKeeperTrash:
                for(uint8_t i=0;i<3+addValue;++i)doSummon(kTrash[urand(0,7)],kLocalSummonDead);
                events.repeat(20000);
                break;
            case evElites:
                spawned=true;
                for(uint8_t i=0;i<2+addValue;++i)doSummon(kElites[urand(0,3)],kLocalSummonDead);
                break;
            case evSaboteur:
                doSummon(kSaboteur,kLocalSummonCorpse);
                self->npcDespawnPending=true;self->npcDespawnDelayMs=3000;
                break;
            default:break;
        }
        if(!spawned||self->dead)return;
        if(keeperOrGuardian) {
            if(casting())return;
            for(const auto s:mobs)if(auto* c=creatureUnit(s);c&&!c->dead&&(c->entry==kGuardian||c->entry==kKeeper1||c->entry==kKeeper2)) {
                castSpell(c->guid,kPortalChannel);return;
            }
            g.npcKillSelf(*self,players());
        } else if(mobs.empty())g.npcKillSelf(*self,players());
    }
    void justDied(uint64_t) override {
        events.reset();
        if(wave%6==0||!self->instanceId)return;
        g.instancePortDoAction(self->mapId,self->instanceId,VioletHoldInstance::kActionPortalDefeated);
    }
    void justSummoned(LocalRealmNpc& s) override {mobs.push_back(s.guid);}
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {std::erase(mobs,s.guid);}
};

// port 30661 npc_azure_invader Northrend/VioletHold/violet_hold.cpp
/// 4.1464 violet_hold_trashAI and the eight azure trash scripts (npc_azure_invader, _spellbreaker, _binder, _mage_slayer,
/// _captain, _sorceror, _raider, _stalker; each script's two entries share it and cast by entry as the reference). The trash
/// runs the waypoints of its portal's spot (each point a yard off at random; the second spot one of two paths) to the Prison
/// Seal, there turns immune to creatures and casts Destroy Door Seal at it (carried by the instance port: the seal's 1 % every
/// 3 s). Engaged by a selectable unit it stops casting and creatures may hit it again; an evade during the walk resumes it,
/// after it the trash goes back to a spot by the seal and attacks it again.
// port 30662 npc_azure_spellbreaker Northrend/VioletHold/violet_hold.cpp
// port 30663 npc_azure_binder Northrend/VioletHold/violet_hold.cpp
// port 30664 npc_azure_mage_slayer Northrend/VioletHold/violet_hold.cpp
// port 30666 npc_azure_captain Northrend/VioletHold/violet_hold.cpp
// port 30667 npc_azure_sorceror Northrend/VioletHold/violet_hold.cpp
// port 30668 npc_azure_raider Northrend/VioletHold/violet_hold.cpp
// port 30918 npc_azure_binder Northrend/VioletHold/violet_hold.cpp
// port 30961 npc_azure_invader Northrend/VioletHold/violet_hold.cpp
// port 30962 npc_azure_spellbreaker Northrend/VioletHold/violet_hold.cpp
// port 30963 npc_azure_mage_slayer Northrend/VioletHold/violet_hold.cpp
// port 32191 npc_azure_stalker Northrend/VioletHold/violet_hold.cpp
struct PortVhTrash : LocalCreatureAI {
    enum : uint32_t {
        kInvader1=30661, kInvader2=30961, kSpellbreaker1=30662, kSpellbreaker2=30962, kBinder1=30663, kBinder2=30918,
        kMageSlayer1=30664, kMageSlayer2=30963, kCaptain=30666, kSorceror=30667, kRaider=30668, kStalker=32191,
        kCleave=15496, kImpale=58459, kBrutalStrike=58460, kSunderArmor=58461, kArcaneBlast=58462, kSlow=25603, kChainsOfIce=58464,
        kConeOfCold=58463, kArcaneBarrage=58456, kArcaneExplosion=58455, kFrostNova=58458, kFrostbolt=58457, kArcaneEmpowerment=58469,
        kSpellLock=30849, kMortalStrike=32736, kWhirlwindOfSteel=41056, kArcaneStream=60181, kManaDetonation=60182,
        kConcussionBlow=52719, kMagicReflection=60158, kBackstab=58471 };
    static constexpr float kWp0[6][3]={{1877.670288f,842.280273f,43.333591f},{1877.338867f,834.615356f,38.762287f},{1872.161011f,823.854309f,38.645401f},
        {1864.860474f,815.787170f,38.784843f},{1858.953735f,810.048950f,44.008759f},{1843.707153f,805.807739f,44.135197f}};
    static constexpr float kWp1a[9][3]={{1902.561401f,853.334656f,47.106117f},{1895.486084f,855.376404f,44.334591f},{1882.805176f,854.993286f,43.333591f},
        {1877.670288f,842.280273f,43.333591f},{1877.338867f,834.615356f,38.762287f},{1872.161011f,823.854309f,38.645401f},
        {1864.860474f,815.787170f,38.784843f},{1858.953735f,810.048950f,44.008759f},{1843.707153f,805.807739f,44.135197f}};
    static constexpr float kWp1b[8][3]={{1929.392212f,837.614990f,47.136166f},{1928.290649f,824.750427f,45.474411f},{1915.544922f,826.919373f,38.642811f},
        {1900.933960f,818.855652f,38.801647f},{1886.810547f,813.536621f,38.490490f},{1869.079712f,808.701538f,38.689003f},
        {1860.843384f,806.645020f,44.008789f},{1843.707153f,805.807739f,44.135197f}};
    static constexpr float kWp2[8][3]={{1934.049438f,815.778503f,52.408699f},{1928.290649f,824.750427f,45.474411f},{1915.544922f,826.919373f,38.642811f},
        {1900.933960f,818.855652f,38.801647f},{1886.810547f,813.536621f,38.490490f},{1869.079712f,808.701538f,38.689003f},
        {1860.843384f,806.645020f,44.008789f},{1843.707153f,805.807739f,44.135197f}};
    static constexpr float kWp3[9][3]={{1921.658447f,761.657043f,50.866741f},{1910.559814f,755.780457f,47.701447f},{1896.664673f,752.920898f,47.667004f},
        {1887.398804f,763.633240f,47.666851f},{1879.020386f,775.396973f,38.705990f},{1872.439087f,782.568604f,38.808292f},
        {1863.573364f,791.173584f,38.743660f},{1857.811890f,796.765564f,43.950329f},{1845.577759f,800.681152f,44.104248f}};
    static constexpr float kWp4[6][3]={{1887.398804f,763.633240f,47.666851f},{1879.020386f,775.396973f,38.705990f},{1872.439087f,782.568604f,38.808292f},
        {1863.573364f,791.173584f,38.743660f},{1857.811890f,796.765564f,43.950329f},{1845.577759f,800.681152f,44.104248f}};
    static constexpr float kWp5[4][3]={{1888.861084f,805.074768f,38.375790f},{1869.793823f,804.135804f,38.647018f},{1861.541504f,804.149780f,43.968292f},
        {1843.567017f,804.288208f,44.139091f}};
    std::vector<std::array<float,3>> wps;size_t wp=0;bool escorting=false,initialized=false,streamCooldown=false;
    /// Unit::HasInArc(M_PI, me) of the target: the creature within the target's front half.
    bool inFrontOf(uint64_t target) {
        float x,y,z;if(!unitPosition(target,x,y,z))return true;
        float facing=0.f;if(const auto* p=playerUnit(target))facing=p->orientation;else if(const auto* m=creatureUnit(target))facing=m->orientation;
        float d=std::atan2(self->y-y,self->x-x)-facing;while(d>float(M_PI))d-=2.f*float(M_PI);while(d<-float(M_PI))d+=2.f*float(M_PI);
        return std::abs(d)<=float(M_PI)/2.f;
    }
    using LocalCreatureAI::LocalCreatureAI;
    template<size_t N> void addPath(const float (&path)[N][3],bool offsetZ) {
        for(const auto& p:path)wps.push_back({p[0]+float(int(urand(0,2))-1),p[1]+float(int(urand(0,2))-1),p[2]+(offsetZ?float(int(urand(0,2))-1):0.f)});
    }
    void initPath() {
        initialized=true;
        switch(self->instanceId?g.violetHoldPortalLocation(self->instanceId):0) {
            case 0:addPath(kWp0,true);break;
            case 1:if(urand(0,1))addPath(kWp1b,false);else addPath(kWp1a,false);break;
            case 2:addPath(kWp2,false);break;
            case 3:addPath(kWp3,false);break;
            case 4:addPath(kWp4,false);break;
            default:addPath(kWp5,false);break;
        }
        const auto& last=wps.back();self->homeX=last[0];self->homeY=last[1];self->homeZ=last[2];self->orientation=3.149439f;
        escorting=true;wp=0;movePoint(uint32_t(wp),wps[0][0],wps[0][1],wps[0][2]);
    }
    void startAttackDoor() {
        escorting=false;
        setUnitFlag(kLocalUnitFlagImmuneToNpc,true);
        if(self->instanceId)g.violetHoldDoorAttacker(self->instanceId,guid,true); // DoCastAOE(SPELL_DESTROY_DOOR_SEAL, true)
    }
    void scheduleCombat() {
        events.reset();
        switch(entry) {
            case kInvader1:case kInvader2:events.schedule(1,5000);events.schedule(2,4000);events.schedule(3,5000);events.schedule(4,4000);break;
            case kBinder1:case kBinder2:events.schedule(1,5000);events.schedule(2,4000);events.schedule(3,5000);events.schedule(4,4000);break;
            case kMageSlayer1:case kMageSlayer2:events.schedule(1,5000);events.schedule(2,5000);break;
            case kRaider:events.schedule(1,5000);events.schedule(2,8000);break;
            case kStalker:events.schedule(1,1300);break;
            case kSpellbreaker1:case kSpellbreaker2:events.schedule(1,5000);events.schedule(2,4000);events.schedule(3,5000);events.schedule(4,4000);break;
            case kCaptain:events.schedule(1,5000);events.schedule(2,8000);break;
            case kSorceror:events.schedule(1,4000);events.schedule(2,5000);streamCooldown=false;break;
            default:break;
        }
    }
    void reset() override {scheduleCombat();if(!initialized)initPath();}
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||!escorting||id!=wp)return;
        if(wp+1>=wps.size()){startAttackDoor();return;}
        ++wp;movePoint(uint32_t(wp),wps[wp][0],wps[wp][1],wps[wp][2]);
    }
    void justEngagedWith(uint64_t who) override {
        if(const auto* m=creatureUnit(who);m&&(g.npcUnitFlags(*m)&kLocalUnitFlagNotSelectable))return;
        interruptNonMeleeSpells();
        setUnitFlag(kLocalUnitFlagImmuneToNpc,false);
    }
    void enterEvadeMode() override {
        if(!escorting) {
            setUnitFlag(kLocalUnitFlagImmuneToNpc,false);
            self->homeX=1845.577759f+float(urand(0,500))/100.f-2.5f;self->homeY=800.681152f+float(urand(0,500))/100.f-2.5f;self->homeZ=44.104248f;
        } else {self->homeX=wps[wp][0];self->homeY=wps[wp][1];self->homeZ=wps[wp][2];} // ReturnToLastPoint
        reset();
    }
    void justReachedHome() override {
        if(escorting)movePoint(uint32_t(wp),wps[wp][0],wps[wp][1],wps[wp][2]);
        else startAttackDoor();
    }
    void justDied(uint64_t) override {if(self->instanceId)g.violetHoldDoorAttacker(self->instanceId,guid,false);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(entry==kStalker) {
            if(events.execute()==1) {
                if(const uint64_t t=selectTarget(Select::MaxDistance,0,5.f,true);t&&!inFrontOf(t))castSpell(t,kBackstab);
                events.repeat(4000);
            }
            doMeleeAttackIfReady();
            return;
        }
        switch(events.execute()) {
            case 1:
                switch(entry) {
                    case kInvader1:case kInvader2:if(entry==kInvader1)doCastVictim(kCleave);events.repeat(5000);break;
                    case kBinder1:case kBinder2:if(entry==kBinder1)doCastAOE(kArcaneExplosion);events.repeat(5000);break;
                    case kMageSlayer1:case kMageSlayer2:if(entry==kMageSlayer1)doCastSelf(kArcaneEmpowerment);events.repeat(14000);break;
                    case kRaider:doCastVictim(kConcussionBlow);events.repeat(5000);break;
                    case kSpellbreaker1:case kSpellbreaker2:if(entry==kSpellbreaker1)doCastRandomTarget(kArcaneBlast,0,30.f);events.repeat(6000);break;
                    case kCaptain:doCastVictim(kMortalStrike);events.repeat(5000);break;
                    case kSorceror:doCastRandomTarget(kArcaneStream,0,35.f);streamCooldown=true;events.repeat(urand(5000,10000));break;
                    default:break;
                }
                break;
            case 2:
                switch(entry) {
                    case kInvader1:case kInvader2:if(entry==kInvader1)doCastRandomTarget(kImpale,0,5.f);events.repeat(4000);break;
                    case kBinder1:case kBinder2:if(entry==kBinder1)doCastRandomTarget(kArcaneBarrage,0,30.f);events.repeat(6000);break;
                    case kMageSlayer1:case kMageSlayer2:if(entry==kMageSlayer2)doCastRandomTarget(kSpellLock,0,30.f);events.repeat(9000);break;
                    case kRaider:doCastAOE(kMagicReflection);events.repeat(urand(10000,15000));break;
                    case kSpellbreaker1:case kSpellbreaker2:if(entry==kSpellbreaker1)doCastRandomTarget(kSlow,0,30.f);events.repeat(5000);break;
                    case kCaptain:doCastAOE(kWhirlwindOfSteel);events.repeat(8000);break;
                    case kSorceror:if(streamCooldown){doCastAOE(kManaDetonation);streamCooldown=false;}events.repeat(urand(2000,6000));break;
                    default:break;
                }
                break;
            case 3:
                switch(entry) {
                    case kInvader1:case kInvader2:if(entry==kInvader2)doCastVictim(kBrutalStrike);events.repeat(5000);break;
                    case kBinder1:case kBinder2:if(entry==kBinder2)doCastAOE(kFrostNova);events.repeat(5000);break;
                    case kSpellbreaker1:case kSpellbreaker2:if(entry==kSpellbreaker2)doCastRandomTarget(kChainsOfIce,0,30.f);events.repeat(7000);break;
                    default:break;
                }
                break;
            case 4:
                switch(entry) {
                    case kInvader1:case kInvader2:if(entry==kInvader2)doCastVictim(kSunderArmor);events.repeat(urand(8000,10000));break;
                    case kBinder1:case kBinder2:if(entry==kBinder2)doCastRandomTarget(kFrostbolt,0,40.f);events.repeat(6000);break;
                    case kSpellbreaker1:case kSpellbreaker2:if(entry==kSpellbreaker2)doCastAOE(kConeOfCold);events.repeat(5000);break;
                    default:break;
                }
                break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// port 31079 npc_azure_saboteur Northrend/VioletHold/violet_hold.cpp
/// 4.1464 npc_azure_saboteur: runs to the cell of the prisoner the instance drew for its wave; at the cell Shield Disruption
/// three times a second apart, then the instance releases the prisoner, and 0.5 s later it is not selectable, casts its
/// teleport visual and is gone 1 s later. Not run: its display change.
struct PortVhAzureSaboteur : LocalCreatureAI {
    enum : uint32_t { kShieldDisruption=58291, kTeleportVisual=52096, evShieldDisruption=1, evDisappear=3 };
    std::vector<std::array<float,3>> wps;size_t wp=0,finish=0;bool opening=false,initialized=false;uint8_t count=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        if(initialized)return;
        initialized=true;
        static constexpr float p1[3][3]={{1892.502319f,777.410767f,38.630402f},{1891.165161f,762.969421f,47.666920f},{1893.168091f,740.919189f,47.666920f}};
        static constexpr float p2[3][3]={{1882.242676f,834.818726f,38.646786f},{1879.220825f,842.224854f,43.333641f},{1873.842896f,863.892456f,43.333641f}};
        static constexpr float p3[2][3]={{1904.298340f,792.400391f,38.646782f},{1935.716919f,758.437073f,30.627895f}};
        static constexpr float p4[1][3]={{1855.006104f,760.641724f,38.655266f}};
        static constexpr float p5[1][3]={{1906.667358f,841.705566f,38.637894f}};
        static constexpr float p6[5][3]={{1911.437012f,821.289246f,38.684128f},{1920.734009f,822.978027f,41.525414f},{1928.262939f,830.836609f,44.668266f},
            {1929.338989f,837.593933f,47.137596f},{1931.063354f,848.468445f,47.190434f}};
        const auto add=[&](const auto& path,size_t n){for(size_t i=0;i<n;++i)wps.push_back({path[i][0],path[i][1],path[i][2]});};
        switch(self->instanceId?g.violetHoldReleasedBoss(self->instanceId):0) {
            case VioletHoldInstance::kBossMoragg:add(p1,3);finish=2;break;
            case VioletHoldInstance::kBossMoragg+1:add(p2,3);finish=2;break;
            case VioletHoldInstance::kBossMoragg+2:add(p3,2);finish=1;break;
            case VioletHoldInstance::kBossMoragg+3:add(p4,1);finish=0;break;
            case VioletHoldInstance::kBossMoragg+4:add(p5,1);finish=0;break;
            case VioletHoldInstance::kBossZuramat:add(p6,5);finish=4;break;
            default:return;
        }
        const auto& last=wps.back();self->homeX=last[0];self->homeY=last[1];self->homeZ=last[2];
        wp=0;movePoint(0,wps[0][0],wps[0][1],wps[0][2]);
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||wps.empty()||id!=wp||opening)return;
        if(wp==finish){opening=true;count=1;doCastSelf(kShieldDisruption);events.reschedule(evShieldDisruption,1000);return;}
        if(wp+1<wps.size()){++wp;movePoint(uint32_t(wp),wps[wp][0],wps[wp][1],wps[wp][2]);}
    }
    void updateAI(uint32_t diff) override {
        if(!opening)return;
        events.update(diff);
        switch(events.execute()) {
            case evShieldDisruption:
                doCastSelf(kShieldDisruption);
                if(++count<3)events.reschedule(evShieldDisruption,1000);
                else {
                    if(self->instanceId)g.instancePortDoAction(self->mapId,self->instanceId,VioletHoldInstance::kActionReleaseBoss);
                    events.reschedule(evDisappear,500);
                }
                break;
            case evDisappear:
                opening=false;
                setUnitFlag(kLocalUnitFlagNotSelectable,true);
                doCastSelf(kTeleportVisual,true);
                self->npcDespawnPending=true;self->npcDespawnDelayMs=1000;
                break;
            default:break;
        }
    }
};

// port 29316 boss_moragg Northrend/VioletHold/boss_moragg.cpp
/// 4.1464 boss_moragg: Corrosive Saliva on the tank at 4-6 s (8-10 s); an evade makes him not attackable again. Not run: Ray of
/// Suffering and Ray of Pain (54442, 54438: their periodic shapes refused by the generator) and Optic Link (54396 and its
/// distance-scaled AuraScript).
struct PortMoragg : LocalBossAI {
    enum : uint32_t { kCorrosiveSaliva=54527, evCorrosiveSaliva=1 };
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t) override {_justEngagedWith();events.reschedule(evCorrosiveSaliva,urand(4000,6000));}
    void executeEvent(uint32_t id) override {if(id==evCorrosiveSaliva){doCastVictim(kCorrosiveSaliva);events.repeat(urand(8000,10000));}}
    void enterEvadeMode() override {setUnitFlag(kLocalUnitFlagNonAttackable,true);_enterEvadeMode();}
};

// ---------------------------------------------------------------- 4.1466 Utgarde Pinnacle: Gortok Palehoof

// port 26687 boss_palehoof Northrend/UtgardeKeep/UtgardePinnacle/boss_palehoof.cpp
/// 4.1466 boss_palehoof (normal difficulty): frozen, not attackable or selectable at every reset, the four beasts back home,
/// alive and frozen, the order they wake drawn anew. The sphere (go_palehoof_sphere) starts him: the orb (22515) floats to the
/// room's centre, he joins the zone stunned, and 10 s later the orb wakes the first beast (Awaken Subboss, the beast attackable;
/// 6 s later free and in combat with the zone). Each beast's death wakes the next 3 s later, after the second the orb wakes him:
/// 6 s later his line, free and attackable, Impale at a random target at 12 s (8-12 s), Arcing Smash on the tank at 15 s
/// (13-17 s), 4.1469 Withering Roar at 10 s (8-12 s). A slay line for a character; a reset makes the sphere usable again.
/// Not run: his death sound.
struct PortGortokPalehoof : LocalCreatureAI {
    enum : uint32_t { kOrbVisual=48044, kOrbTrigger=22515, kSphere=188593, kAwakenSubboss=47669, kWitheringRoar=48256, kArcingSmash=48260, kImpale=48261, kFreeze=16245,
                      kDataPalehoof=1, kActionStartEvent=1, kActionUnfreeze=2, kActionDespawnAdds=3, kActionMinibossDied=4, kActionUnfreeze2=5,
                      evUnfreezeMonster=1, evUnfreezeMonster2=3, evPalehoofStart=4, evPalehoofStart2=5, evWitheringRoar=6, evImpale=7, evArcingSmash=8 };
    enum : uint8_t { kSayAggro=0, kSaySlay=1 };
    static constexpr uint32_t kBeasts[4]={26683,26684,26685,26686}; // DATA_NPC_FRENZIED_WORGEN + i
    std::vector<uint64_t> summoned;uint64_t orb=0;uint8_t counter=0;std::array<uint8_t,4> order{};bool stunned=false;
    using LocalCreatureAI::LocalCreatureAI;
    LocalRealmNpc* beast(uint8_t i){auto list=creaturesWithEntry(kBeasts[i]);return list.empty()?nullptr:list.front();}
    void reset() override {
        order={0,1,2,3};
        for(uint8_t i=3;i>0;--i)std::swap(order[i],order[urand(0,i)]);
        events.reset();
        for(const auto s:summoned)if(auto* m=creatureUnit(s))despawnOrUnsummon(*m);
        summoned.clear();orb=0;counter=0;
        castSpell(guid,kFreeze,true);
        setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagNotSelectable,true);
        stunned=false;setCombatMovement(true);
        setInstanceData(kDataPalehoof,kLocalBossNotStarted);
        // the stasis generator (the sphere) selectable and ready again
        if(self->instanceId)for(const auto* o:g.content->instanceObjectsOnMap(self->mapId))if(o->entry==kSphere) {
            SmartUnit u;u.g=o;g.smartObjectFlags(self->instanceId,2,kLocalGoFlagNotSelectable,{u});g.smartSetGoState(1u,{u},self->instanceId);
        }
        for(uint8_t i=0;i<4;++i)if(auto* animal=beast(i)) {
            if(animal->dead){animal->respawnTimer=0.f;continue;} // Respawn(true): its reset freezes it again
            doActionOf(*animal,kActionDespawnAdds);
            g.npcStopMoving(*animal);animal->x=animal->homeX;animal->y=animal->homeY;animal->z=animal->homeZ;
            castSpellBy(*animal,animal->guid,kFreeze,true);
        }
    }
    void doAction(int32_t action) override {
        if(action==int32_t(kActionStartEvent)) {
            if(auto* o=summon(kOrbTrigger,238.608f,-460.71f,109.567f,0.f,kLocalSummonManual,0)) {
                orb=o->guid;addAura(kOrbVisual,o->guid);summoned.push_back(o->guid);
                g.npcMovePoint(*o,0,275.4f,-453.f,110.f); // ROOM CENTER
                events.reschedule(evUnfreezeMonster,10000);
                setUnitFlag(kLocalUnitFlagImmuneToPc,false);
                setInCombatWithZone();
                stunned=true;setCombatMovement(false);
            }
        } else if(action==int32_t(kActionMinibossDied))
            events.reschedule(counter>(isHeroic()?3:1)?evPalehoofStart:evUnfreezeMonster,3000); // 4.1637 Counter > (IsHeroic() ? 3 : 1)
    }
    void justEngagedWith(uint64_t) override {setInstanceData(kDataPalehoof,kLocalBossInProgress);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        auto* o=creatureUnit(orb);
        switch(events.execute()) {
            case evUnfreezeMonster:
                if(o) {
                    if(auto* mini=counter<4?beast(order[counter]):nullptr) {
                        ++counter;
                        doActionOf(*mini,kActionUnfreeze);
                        castSpellBy(*o,mini->guid,kAwakenSubboss,true);
                        events.schedule(evUnfreezeMonster2,6000);
                    } else enterEvadeModeOf(*self);
                }
                break;
            case evUnfreezeMonster2:
                if(o) {
                    if(auto* mini=counter?beast(order[counter-1]):nullptr) {
                        doActionOf(*mini,kActionUnfreeze2);
                        g.npcEraseBuffs(*o,[](const LocalNpcBuff& b){return b.spellId==kAwakenSubboss;});
                    } else enterEvadeModeOf(*self);
                }
                break;
            case evPalehoofStart:
                if(o){castSpellBy(*o,guid,kAwakenSubboss,true);events.schedule(evPalehoofStart2,6000);}
                break;
            case evPalehoofStart2:
                talk(kSayAggro);
                if(o)g.npcEraseBuffs(*o,[](const LocalNpcBuff& b){return b.spellId==kAwakenSubboss;});
                removeAurasDueToSpell(kFreeze);
                resetAllThreat();
                setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagNotSelectable,false);
                stunned=false;setCombatMovement(true);moveChase();
                events.schedule(evWitheringRoar,10000);events.schedule(evImpale,12000);events.schedule(evArcingSmash,15000);
                break;
            case evWitheringRoar:castSpell(guid,kWitheringRoar);events.repeat(urand(8000,12000));break; // 4.1469
            case evImpale:if(const uint64_t t=selectTarget(Select::Random,0))castSpell(t,kImpale);events.repeat(urand(8000,12000));break;
            case evArcingSmash:doCastVictim(kArcingSmash);events.repeat(urand(13000,17000));break;
            default:break;
        }
        if(!stunned)doMeleeAttackIfReady();
    }
    void justDied(uint64_t) override {setInstanceData(kDataPalehoof,kLocalBossDone);}
    void killedUnit(uint64_t victim) override {if(playerUnit(victim))talk(kSaySlay);}
};

// port 26683 npc_frenzied_worgen Northrend/UtgardeKeep/UtgardePinnacle/boss_palehoof.cpp
/// 4.1466 Palehoof's four beasts (npc_frenzied_worgen, npc_ravenous_furbolg, npc_massive_jormungar, npc_ferocious_rhino): not
/// attackable or selectable at reset; the orb's first touch makes them attackable, the second frees them (Freeze gone, in
/// combat with the zone) with their abilities from 3, 10 and 12 s; their death wakes Palehoof's next step. The worgen: Mortal
/// Wound on the tank (4-7 s), Enrage (15 s) and Enrage (10 s). The furbolg: Chain Lightning on the tank (4-7 s), Crazed (8-12 s),
/// Terrifying Roar (10-15 s). The jormungar: Acid Spit at a random target (2-4 s), six Jormungar Worms around it every 10-15 s
/// in combat with the zone (Acid Splatter itself, 48136, its summon refused by the generator, is left out), Poison Breath at a
/// random target (8-12 s). The rhino: Stomp on the tank (8-12 s), Gore on the tank (13-17 s), Grievous Wound at a random target
/// (18-22 s).
// port 26684 npc_ravenous_furbolg Northrend/UtgardeKeep/UtgardePinnacle/boss_palehoof.cpp
// port 26685 npc_massive_jormungar Northrend/UtgardeKeep/UtgardePinnacle/boss_palehoof.cpp
// port 26686 npc_ferocious_rhino Northrend/UtgardeKeep/UtgardePinnacle/boss_palehoof.cpp
struct PortPalehoofBeast : LocalCreatureAI {
    enum : uint32_t { kWorgen=26683, kFurbolg=26684, kJormungar=26685, kRhino=26686, kPalehoof=26687, kFreeze=16245, kWorm=27228,
                      kMortalWound=48137, kEnrage1=48138, kEnrage2=48142, kChainLightning=48140, kCrazed=48139, kTerrifyingRoar=48144,
                      kAcidSpit=48132, kPoisonBreath=48133, kStomp=48131, kGore=48130, kGrievousWound=48105,
                      kActionUnfreeze=2, kActionDespawnAdds=3, kActionMinibossDied=4, kActionUnfreeze2=5, evFirst=1, evSecond=2, evThird=3 };
    std::vector<uint64_t> worms;
    using LocalCreatureAI::LocalCreatureAI;
    void despawnWorms(){for(const auto s:worms)if(auto* m=creatureUnit(s))despawnOrUnsummon(*m);worms.clear();}
    void reset() override {despawnWorms();events.reset();setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagNotSelectable,true);}
    void doAction(int32_t action) override {
        if(action==int32_t(kActionUnfreeze))setUnitFlag(kLocalUnitFlagNonAttackable,false);
        else if(action==int32_t(kActionUnfreeze2)) {
            removeAurasDueToSpell(kFreeze);
            setUnitFlag(kLocalUnitFlagNotSelectable,false);
            setUnitFlag(kLocalUnitFlagImmuneToPc,false);
            setInCombatWithZone();
            events.schedule(evFirst,3000);events.schedule(evSecond,12000);events.schedule(evThird,10000);
        } else if(action==int32_t(kActionDespawnAdds))despawnWorms();
    }
    uint64_t randomTarget(){return selectTarget(Select::Random,0);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        const uint32_t ev=events.execute();
        switch(entry) {
            case kWorgen:
                if(ev==evFirst){doCastVictim(kMortalWound);events.repeat(urand(4000,7000));}
                else if(ev==evSecond){castSpell(guid,kEnrage1);events.repeat(15000);}
                else if(ev==evThird){castSpell(guid,kEnrage2);events.repeat(10000);}
                break;
            case kFurbolg:
                if(ev==evFirst){doCastVictim(kChainLightning);events.repeat(urand(4000,7000));}
                else if(ev==evSecond){castSpell(guid,kCrazed);events.repeat(urand(8000,12000));}
                else if(ev==evThird){castSpell(guid,kTerrifyingRoar);events.repeat(urand(10000,15000));}
                break;
            case kJormungar:
                if(ev==evFirst){if(const uint64_t t=randomTarget())castSpell(t,kAcidSpit);events.repeat(urand(2000,4000));}
                else if(ev==evSecond) {
                    for(uint8_t i=0;i<6;++i)if(auto* worm=summon(kWorm,self->x+float(urand(0,9)),self->y+float(urand(0,9)),self->z,0.f,kLocalSummonTimedOrCorpse,360000)) {
                        worms.push_back(worm->guid);g.smartSetInCombatWithZone(*worm,0.f,players());
                    }
                    events.repeat(urand(10000,15000));
                } else if(ev==evThird){if(const uint64_t t=randomTarget())castSpell(t,kPoisonBreath);events.repeat(urand(8000,12000));}
                break;
            case kRhino:
                if(ev==evFirst){doCastVictim(kStomp);events.repeat(urand(8000,12000));}
                else if(ev==evSecond){doCastVictim(kGore);events.repeat(urand(13000,17000));}
                else if(ev==evThird){if(const uint64_t t=randomTarget())castSpell(t,kGrievousWound);events.repeat(urand(18000,22000));}
                break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
    void justDied(uint64_t) override {if(auto* palehoof=findNearestCreature(kPalehoof,250.f))doActionOf(*palehoof,kActionMinibossDied);}
};

/// 4.1466 go_palehoof_sphere::OnGossipHello: with Palehoof alive, the sphere not selectable, active, and his event started.
void palehoofSphereUsed(uint32_t mapId,uint32_t instanceId,const LocalGameObject& o) {
    for(auto& m:npcs)if(m.entry==26687u&&m.mapId==mapId&&m.instanceId==instanceId&&!m.dead&&!m.npcDespawned&&!m.npcUnsummoned) {
        SmartUnit u;u.g=&o;
        smartObjectFlags(instanceId,1,kLocalGoFlagNotSelectable,{u}); // SetGameObjectFlag
        smartSetGoState(0u,{u},instanceId);
        if(auto* ai=ensureCreatureAI(m,instancePortPlayers()))ai->doAction(PortGortokPalehoof::kActionStartEvent);
        return;
    }
}

// ---------------------------------------------------------------- 4.1466 Halls of Stone: Krystallus

// port 27977 boss_krystallus Northrend/Ulduar/HallsOfStone/boss_krystallus.cpp
/// 4.1466 boss_krystallus (normal difficulty): engaged, his line; Boulder Toss at a random character within 50 yd at 8 s (5-7 s),
/// Stomp at 5 s (13-18 s); slay and death lines; the instance data (BOSS_KRYSTALLUS) set at reset, pull and death. Not run: the
/// Ground Slam and Shatter phase (50827 and 50810 with its spell script, both refused by the generator). 4.1637 heroic: Ground
/// Spike (59750) at a random character within 50 yd at 10 s (8-11 s).
struct PortKrystallus : LocalCreatureAI {
    enum : uint32_t { kBoulderToss=50843, kStomp=50868, kGroundSpike=59750, kDataKrystallus=0, evBoulder=1, evStomp=2, evGroundSpike=3 };
    enum : uint8_t { kSayAggro=0, kSayKill=1, kSayDeath=2 };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reset();setInstanceData(kDataKrystallus,kLocalBossNotStarted);}
    void justEngagedWith(uint64_t) override {
        events.reset();events.reschedule(evBoulder,8000);events.reschedule(evStomp,5000);
        if(isHeroic())events.reschedule(evGroundSpike,10000);
        setInstanceData(kDataKrystallus,kLocalBossInProgress);talk(kSayAggro);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evBoulder:doCastRandomTarget(kBoulderToss,0,50.f);events.repeat(urand(5000,7000));break;
            case evStomp:castSpell(guid,kStomp);events.repeat(urand(13000,18000));break;
            case evGroundSpike:doCastRandomTarget(kGroundSpike,0,50.f);events.repeat(urand(8000,11000));break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
    void justDied(uint64_t) override {talk(kSayDeath);setInstanceData(kDataKrystallus,kLocalBossDone);}
    void killedUnit(uint64_t) override {talk(kSayKill);}
};

// ---------------------------------------------------------------- 4.1469 The Culling of Stratholme
// the creature texts of these bosses (and of Lt. Drake below) are not among the installed ones, so their talk stays silent.

// port 26532 boss_epoch Kalimdor/CavernsOfTime/CullingOfStratholme/boss_epoch.cpp
/// 4.1469 boss_epoch (normal difficulty): engaged, his line; Curse of Exertion at a random character within 50 yd at 9 s (9 s),
/// Wounding Strike on the tank at 3 s (6 s), Time Warp with its line at 25 s (25 s) and Time Step at a random character, each Time
/// Step hit stepping on to its target twice more (SpellHitTarget). Slay line at half chance, death line. 4.1637 heroic: Time Stop
/// (58848) on himself at 20 s (20 s).
struct PortChronoLordEpoch : LocalCreatureAI {
    enum : uint32_t { kCurseOfExertion=52772, kWoundingStrike=52771, kTimeWarp=52766, kTimeStep=52737, kTimeStop=58848,
                      evCurse=1, evWoundingStrike=2, evTimeStop=3, evTimeWarp=4 };
    enum : uint8_t { kSayAggro=1, kSayTimeWarp=2, kSaySlay=3, kSayDeath=4 };
    uint8_t warps=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reset();warps=0;}
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);
        events.schedule(evCurse,9000);events.schedule(evWoundingStrike,3000);events.schedule(evTimeWarp,25000);
        if(isHeroic())events.schedule(evTimeStop,20000);
    }
    void spellHitTarget(uint64_t target,uint32_t spell) override {
        if(spell!=kTimeStep||target==guid)return;
        if(warps>=2){warps=0;return;}
        ++warps;
        castSpell(target,kTimeStep,true);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evCurse:if(const uint64_t t=selectTarget(Select::Random,0,50.f,true))castSpell(t,kCurseOfExertion);events.repeat(9000);break;
            case evWoundingStrike:doCastVictim(kWoundingStrike);events.repeat(6000);break;
            case evTimeStop:castSpell(guid,kTimeStop);events.repeat(20000);break;
            case evTimeWarp:
                talk(kSayTimeWarp);
                castSpell(guid,kTimeWarp);
                if(const uint64_t t=selectTarget(Select::Random,0,50.f,true))castSpell(t,kTimeStep,true);
                events.repeat(25000);
                break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
    void justDied(uint64_t) override {talk(kSayDeath);}
    void killedUnit(uint64_t) override {if(!urand(0,1))return;talk(kSaySlay);}
};

// port 26529 boss_meathook Kalimdor/CavernsOfTime/CullingOfStratholme/boss_meathook.cpp
/// 4.1469 boss_meathook: his spawn line (the constructor's, at his first reset here); engaged, his line, Disease Expulsion at 4 s
/// (6 s), Frenzy at 20 s (20 s), Constricting Chains at the lowest-threat character within 50 yd at 15 s (14 s). Slay line at half
/// chance, death line.
struct PortMeathook : LocalCreatureAI {
    enum : uint32_t { kConstrictingChains=52696, kDiseaseExpulsion=52666, kFrenzy=58841, evChains=1, evExpulsion=2, evFrenzy=3 };
    enum : uint8_t { kSayAggro=0, kSaySlay=1, kSaySpawn=2, kSayDeath=3 };
    bool spawned=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reset();if(!spawned){spawned=true;talk(kSaySpawn);}}
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);
        events.reschedule(evChains,15000);events.reschedule(evExpulsion,4000);events.reschedule(evFrenzy,20000);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evExpulsion:castSpell(guid,kDiseaseExpulsion);events.repeat(6000);break;
            case evFrenzy:castSpell(guid,kFrenzy);events.repeat(20000);break;
            case evChains:if(const uint64_t t=selectTarget(Select::MinThreat,0,50.f,true))castSpell(t,kConstrictingChains);events.repeat(14000);break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
    void justDied(uint64_t) override {talk(kSayDeath);}
    void killedUnit(uint64_t) override {if(!urand(0,1))return;talk(kSaySlay);}
};

// port 26533 boss_mal_ganis Kalimdor/CavernsOfTime/CullingOfStratholme/boss_mal_ganis.cpp
/// 4.1469 boss_mal_ganis (normal difficulty): engaged, his line; Carrion Swarm on the tank at 6 s (7 s), Mind Blast at a random
/// character within 50 yd at 11 s (6 s), Sleep with its line at 20 s (17 s), Vampiric Touch on himself at 15 s (30 s). The killing
/// blow is refused once: he turns immune, not attackable and passive, casts 58630, his chest (190663, 7 days) appears and the
/// striker's group gets the Royal Escort credit (31006, 74 yd), then he evades; his reset after that says his outro and he is gone
/// 20 s later. Slay line at half chance. 4.1483 the killing blow also sends Arthas (npc_arthas, local_boss_ports_cot.inc) his
/// ACTION_KILLED_MALGANIS. Not run: the knockback immunities.
struct PortMalGanis : LocalCreatureAI {
    enum : uint32_t { kCarrionSwarm=52720, kMindBlast=52722, kSleep=52721, kVampiricTouch=52723, kKillCredit=31006, kChest=190663, kChestHeroic=193597,
                      kFinishSpell=58630, evCarrionSwarm=1, evMindBlast=2, evSleep=3, evVampiricTouch=4 };
    enum : uint8_t { kSayAggro=2, kSaySlay=4, kSaySleep=5, kSayOutro=10 };
    bool finished=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        events.reset();
        if(finished){talk(kSayOutro);self->npcDespawnPending=true;self->npcDespawnDelayMs=20000;}
    }
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);
        events.schedule(evCarrionSwarm,6000);events.schedule(evMindBlast,11000);events.schedule(evSleep,20000);events.schedule(evVampiricTouch,15000);
    }
    void damageTaken(uint64_t who,uint32_t& damage) override {
        LocalCreatureAI::damageTaken(who,damage);
        if(finished||damage<self->health)return;
        damage=0;finished=true;
        setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc|kLocalUnitFlagNonAttackable,true);
        setReactState(0);
        if(self->instanceId) {
            if(auto* arthas=g.cullingArthas(self->instanceId))doActionOf(*arthas,9); // 4.1483 ACTION_KILLED_MALGANIS
            castSpell(guid,kFinishSpell,true);
            g.summonObject(*self,dungeonMode(uint32_t(kChest),uint32_t(kChestHeroic)),2288.35f,1498.73f,128.414f,-0.994837f,7u*86400u*1000u,false,0,0,players()); // 4.1637 DUNGEON_MODE(N, H)
        }
        if(auto* striker=playerUnit(who)) {
            const auto group=g.partyOf(striker->guid);
            for(auto* member:players())if(member&&(member==striker||(group&&g.partyOf(member->guid)==group&&!member->dead&&member->mapId==striker->mapId&&
                member->instanceId==striker->instanceId&&distance2(member->x,member->y,member->z,striker->x,striker->y,striker->z)<=74.f*74.f)))
                g.npcKillCredit(*member,kKillCredit);
        }
        enterEvadeModeOf(*self);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evCarrionSwarm:doCastVictim(kCarrionSwarm);events.repeat(7000);break;
            case evMindBlast:if(const uint64_t t=selectTarget(Select::Random,0,50.f,true))castSpell(t,kMindBlast);events.repeat(6000);break;
            case evSleep:talk(kSaySleep);if(const uint64_t t=selectTarget(Select::Random,0,50.f,true))castSpell(t,kSleep);events.repeat(17000);break;
            case evVampiricTouch:castSpell(guid,kVampiricTouch,true);events.repeat(30000);break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
    void killedUnit(uint64_t) override {if(!urand(0,1))return;talk(kSaySlay);}
};

// ---------------------------------------------------------------- 4.1469 Old Hillsbrad Foothills

// port 17848 boss_lieutenant_drake Kalimdor/CavernsOfTime/EscapeFromDurnholdeKeep/boss_lieutenant_drake.cpp
/// 4.1469 boss_lieutenant_drake: walks his first path (entry * 10) from the start, his entrance line at its point 8, at point 11
/// his second path (entry * 10 + 1, repeated). Engaged: his line, Whirlwind at 4 s (25 s), Frightening Shout on the tank at 14 s
/// (25 s, a line at 40 %), Mortal Strike at 9 s (10 s, a line at 40 %), Hamstring at 18 s (25 s), Exploding Shot at a random target
/// within 40 yd at 1 s (25 s). Slay line for a character, death line.
struct PortLieutenantDrake : LocalBossAI {
    enum : uint32_t { kWhirlwind=31909, kExplodingShot=33792, kHamstring=9080, kMortalStrike=31911, kFrighteningShout=33789 };
    enum : uint8_t { kSayEnter=0, kSayAggro=1, kSaySlay=2, kSayMortal=3, kSayShout=4, kSayDeath=5 };
    uint32_t pathId=0;bool runSecondPath=false,started=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        _reset();
        if(started)return;
        started=true;runSecondPath=false;pathId=entry*10;moveWaypoint(pathId,false);
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();talk(kSayAggro);
        scheduler.schedule(4000,[this](LocalTaskContext& c){doCastSelf(kWhirlwind);c.repeat(25000);})
            .schedule(14000,[this](LocalTaskContext& c){if(urand(0,99)<40)talk(kSayShout);doCastVictim(kFrighteningShout);c.repeat(25000);})
            .schedule(9000,[this](LocalTaskContext& c){if(urand(0,99)<40)talk(kSayMortal);doCastVictim(kMortalStrike);c.repeat(10000);})
            .schedule(18000,[this](LocalTaskContext& c){doCastVictim(kHamstring);c.repeat(25000);})
            .schedule(1000,[this](LocalTaskContext& c){if(const uint64_t t=selectTarget(Select::Random,0,40.f,false,false))castSpell(t,kExplodingShot);c.repeat(25000);});
    }
    void killedUnit(uint64_t victim) override {if(playerUnit(victim))talk(kSaySlay);}
    void justDied(uint64_t) override {_justDied();talk(kSayDeath);}
    void movementInform(uint32_t type,uint32_t point) override {
        if(type!=kLocalMotionWaypoint||pathId!=entry*10)return;
        if(point==8)talk(kSayEnter);
        else if(point==11){pathId=entry*10+1;runSecondPath=true;}
    }
    void updateAI(uint32_t diff) override {
        if(runSecondPath){runSecondPath=false;moveWaypoint(pathId,true);}
        if(!updateVictim())return;
        scheduler.update(diff);
        if(casting())return;
        doMeleeAttackIfReady();
    }
};

// ---------------------------------------------------------------- 4.1474 The Violet Hold: Xevozz

// port 29266 boss_xevozz Northrend/VioletHold/boss_xevozz.cpp
/// 4.1474 boss_xevozz (normal difficulty): engaged, his line; Arcane Barrage Volley at 16-20 s (20 s); at 10 s and every 45 s his
/// line, the old spheres gone and one Ethereal Sphere (29271) by one of the three summon spells at random - summoned by the port
/// at that spell's spell_target_position (the generator refuses the summon shape; 30 min, as its SpellDuration), following him;
/// Arcane Buffet on the tank 5 s later, and from 6 s a sphere within 3 yd casts Arcane Power at him and goes 8 s later (his line,
/// the next spheres at 10 s), else the check repeats every 2 s. Slay and death lines; an evade makes him not attackable again.
/// 4.1637 heroic: a second sphere at another of the three points.
struct PortXevozz : LocalBossAI {
    enum : uint32_t { kArcaneBarrageVolley=54202, kArcaneBuffet=54226, kArcanePower=54160, kEtherealSphere=29271,
                      evVolley=1, evBuffet=2, evSpheres=3, evCheckDistance=4 };
    enum : uint8_t { kSayAggro=0, kSaySlay=1, kSayDeath=2, kSayCharged=4, kSaySummonEnergy=6 };
    static constexpr float kSpherePos[3][4]={{1886.34f,810.2f,38.43f,1.59f},{1886.08f,828.56f,38.65f,0.1f},{1888.27f,783.9f,38.65f,1.2f}}; // 54102, 54137, 54138
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);_justEngagedWith();
        events.reschedule(evVolley,urand(16000,20000));events.reschedule(evSpheres,10000);
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evVolley:doCastAOE(kArcaneBarrageVolley);events.repeat(20000);break;
            case evBuffet:doCastVictim(kArcaneBuffet);break;
            case evSpheres: {
                talk(kSaySummonEnergy);
                despawnSummons();
                const uint32_t first=urand(0,2);const auto& p=kSpherePos[first];
                summon(kEtherealSphere,p[0],p[1],p[2],p[3],kLocalSummonTimedOrDead,1800000);
                if(isHeroic()){const auto& q=kSpherePos[(first+urand(1,2))%3];summon(kEtherealSphere,q[0],q[1],q[2],q[3],kLocalSummonTimedOrDead,1800000);}
                events.repeat(45000);
                events.reschedule(evBuffet,5000);events.reschedule(evCheckDistance,6000);
                break;
            }
            case evCheckDistance: {
                bool found=false;
                for(const auto s:summons)if(auto* sphere=creatureUnit(s);sphere&&!sphere->dead&&distanceTo(s)<3.f) {
                    castSpellBy(*sphere,guid,kArcanePower,false);
                    sphere->npcDespawnPending=true;sphere->npcDespawnDelayMs=8000;
                    found=true;
                }
                if(found){talk(kSayCharged);events.repeat(9000);events.reschedule(evSpheres,10000);}
                else events.repeat(2000);
                break;
            }
            default:break;
        }
    }
    void justSummoned(LocalRealmNpc& s) override {moveFollowBy(s,guid,0.f,0.f);LocalBossAI::justSummoned(s);}
    void justDied(uint64_t) override {talk(kSayDeath);_justDied();}
    void killedUnit(uint64_t victim) override {if(victim!=guid)talk(kSaySlay);}
    void enterEvadeMode() override {setUnitFlag(kLocalUnitFlagNonAttackable,true);_enterEvadeMode();}
};
