// the Caverns of Time event scripts (included right after local_boss_ports_classic.inc; makeCreatureAI dispatches them):
// The Black Morass' Medivh, Time Rifts and rift bosses. Each port follows its pinned source (`// port <entry> <script> <source>`;
// tools/local_realm/creature_ports.json) at normal difficulty; the IsHeroic() branches (the Infinite Chrono-Lord and Timereaver,
// Attraction, Reflect) are left out, and every other deviation is named at its port.

// ---------------------------------------------------------------- The Black Morass

// port 15608 npc_medivh_bm Kalimdor/CavernsOfTime/TheBlackMorass/the_black_morass.cpp
/// 4.1475 npc_medivh_bm: Reset - Mana Shield, and his channel while Aeonus is not done. A character within 20 yd while no event
/// runs: his entry line, SetData(DATA_MEDIVH) (the instance opens the rifts), the channel, and three checks every 0.5 s of the
/// shield - at 75 / 50 / 25 % his line 4 / 3 / 2. He never attacks (AttackStart does nothing). Outro (ACTION_OUTRO at Aeonus'
/// death): the dark portal object (185103) beside him, 4 s later his win line, then four ranks of six Shadow Council Enforcers
/// (17023) marching out of the portal 2 s apart and back to it before they go, his orcs line 7 s after the last, and 7 s later
/// the nearest enforcer's answer. Not run: the Dark Portal Emitter / Black Crystal stalkers and their cyclic spline paths (the
/// crystals' visuals: EVENT_SUMMON_CRYSTAL, EVENT_SUMMON_FLYING_CRYSTAL), the facing changes of the outro.
struct PortMedivhBm : LocalCreatureAI {
    enum : uint32_t { kManaShield=31635, kMedivhChannel=31556, kDarkPortal=185103, kEnforcer=17023,
                      evHealth25=1, evHealth50=2, evHealth75=3, evOutro1=10, evOutro2, evOutro3, evOutro4, evOutro5, evOutro6, evOutro7, evOutro8 };
    enum : uint8_t { kSayEnter=0, kSayWin=6, kSayOrcsEnter=7, kSayOrcsAnswer=0 };
    struct Orc { uint64_t guid; uint32_t homeMs; };
    std::vector<Orc> orcs;bool started=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        events.reset();started=false;
        castSpell(guid,kManaShield,true);
        if(bossState(BlackMorassInstance::kBossAeonus)!=kLocalBossDone)castSpell(guid,kMedivhChannel,false);
        setUnitFlag(kLocalUnitFlagImmuneToNpc,false);
        sightAggro=false;setReactState(0); // AttackStart override: never attacks
    }
    void doAction(int32_t action) override {
        if(action!=BlackMorassInstance::kActionOutro)return;
        events.reset();started=true;
        events.schedule(evOutro1,4000);
        interruptNonMeleeSpells();
        summonGameObject(kDarkPortal,-2086.0f,7125.6215f,30.5f,6.148f,0);
    }
    void justDied(uint64_t) override {events.reset();}
    void summonOrcs(float x,float y,uint32_t durationMs,uint32_t homeMs,bool first) {
        for(uint8_t i=0;i<6;++i) {
            const float sy=7133.083f-3.0f*float(i);
            auto* orc=summon(kEnforcer,-2091.731f,sy,34.589f,0.f,kLocalSummonTimed,durationMs+urand(0,2000));
            if(!orc)continue;
            g.npcMovePoint(*orc,0,(first&&i==3)?x+2.0f:x,sy+y,34.589f); // GetMapHeight: the realm keeps the spawn height
            orc->homeX=-2091.731f;orc->homeY=sy;orc->homeZ=34.589f;
            orcs.push_back({orc->guid,homeMs+urand(0,2000)});
        }
    }
    void updateAI(uint32_t diff) override {
        // NpcRunToHome: each enforcer walks back to the portal after its time.
        for(auto& o:orcs) {
            if(!o.homeMs)continue;
            if(o.homeMs>diff){o.homeMs-=diff;continue;}
            o.homeMs=0;
            if(auto* orc=creatureUnit(o.guid);orc&&!orc->npcUnsummoned)g.npcMovePoint(*orc,0,orc->homeX,orc->homeY,orc->homeZ);
        }
        std::erase_if(orcs,[](const Orc& o){return !o.homeMs;});
        if(!started&&self->instanceId&&bossState(BlackMorassInstance::kBossAeonus)!=kLocalBossDone&&selectNearbyPlayer(20.f)) {
            started=true; // MoveInLineOfSight with an empty event map
            talk(kSayEnter);
            g.blackMorassSetData(self->instanceId,BlackMorassInstance::kDataMedivh,1);
            castSpell(guid,kMedivhChannel,false);
            events.schedule(evHealth75,500);events.schedule(evHealth50,500);events.schedule(evHealth25,500);
        }
        events.update(diff);
        while(const uint32_t ev=events.execute()) {
            switch(ev) {
                case evHealth25:case evHealth50:case evHealth75:
                    if(g.blackMorassShield(self->instanceId)<=int32_t(ev*25)){talk(uint8_t(ev+1));break;}
                    events.schedule(ev,500);
                    break;
                case evOutro1:talk(kSayWin);events.schedule(evOutro2,17000);break;
                case evOutro2:setFacing(3.07f);events.schedule(evOutro3,2000);break;
                case evOutro3:summonOrcs(-2046.158f,-3.0f,37000,30000,true);events.schedule(evOutro4,2000);break;
                case evOutro4:summonOrcs(-2055.97f,-2.0f,33000,28000,false);events.schedule(evOutro5,2000);break;
                case evOutro5:summonOrcs(-2064.0f,-1.5f,29000,26000,false);events.schedule(evOutro6,2000);break;
                case evOutro6:summonOrcs(-2074.35f,-0.1f,26000,24000,false);events.schedule(evOutro7,7000);break;
                case evOutro7:talk(kSayOrcsEnter);events.schedule(evOutro8,7000);break;
                case evOutro8:
                    if(auto* orc=findNearestCreature(kEnforcer,20.f)){orc->orientation=3.07f;talkBy(*orc,kSayOrcsAnswer);}
                    break;
                default:break;
            }
        }
    }
};

// port 17838 npc_time_rift Kalimdor/CavernsOfTime/TheBlackMorass/the_black_morass.cpp
/// 4.1475 npc_time_rift: its wave by the instance's rift number (below 6: Infinite Assassin, Whelp, Chronomancer; below 12:
/// Executioner, Chronomancer, Whelp, Assassin; else Executioner, Vanquisher, Chronomancer, Assassin - each of the first kind
/// replaced by its twin at random, the whelp three at a time). 6 s after it opens: rift 6 Chrono Lord Deja, rift 12 Temporus
/// (both again without loot once done), rift 18 Aeonus, else a Rift Keeper or Rift Lord at random - 10 yd from it, corpse
/// despawn after 3 min, the rift's channel at it (not at Aeonus) and its summon line. 16 s after it opens and every 15 s while
/// Aeonus is not out, the next wave creature (corpse despawn 2 min 30 s) walks to a point 14 yd from Medivh (his angle to it,
/// +-1) as its home, defensive. Its first summon that is not Aeonus is the keeper: the keeper's death ends the rift (the
/// instance's OnCreatureRemove: the next rift). Deviation: the ended rift hides rather than despawning (see SummonedCreatureDies).
struct PortTimeRift : LocalCreatureAI {
    enum : uint32_t { kRiftChannel=31387, kAssassin=17835, kAssassin2=21137, kWhelp=21818, kChronomancer=17892, kChronomancer2=21136,
                      kExecutioner=18994, kExecutioner2=21138, kVanquisher=18995, kVanquisher2=21139,
                      kRiftKeeperWarlock=21104, kRiftKeeperMage=21148, kRiftLord=17839, kRiftLord2=21140,
                      evSummonAtRift=1, evSummonBoss=3 };
    enum : uint8_t { kSayRiftMobSummoned=0 };
    std::vector<uint32_t> waveMobs;uint8_t waveMobIndex=0;uint64_t riftKeeper=0;bool started=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        if(started)return;
        started=true;
        const uint8_t rift=self->instanceId?g.blackMorassRift(self->instanceId):0;
        if(rift<6)waveMobs={kAssassin,kWhelp,kChronomancer};
        else if(rift<12)waveMobs={kExecutioner,kChronomancer,kWhelp,kAssassin};
        else waveMobs={kExecutioner,kVanquisher,kChronomancer,kAssassin};
        waveMobIndex=0;
        events.schedule(evSummonAtRift,16000);events.schedule(evSummonBoss,6000);
    }
    void justSummoned(LocalRealmNpc& s) override {if(s.entry!=BlackMorassInstance::kAeonus&&!riftKeeper)riftKeeper=s.guid;}
    void nearRift(float& x,float& y,float& z) {
        const float a=float(urand(0,62831))/10000.f; // GetNearPosition(10, 2 * M_PI * rand_norm())
        x=self->x+10.f*std::cos(a);y=self->y+10.f*std::sin(a);z=self->z;
    }
    void doSummonAtRift(uint32_t entry_) {
        float x,y,z;nearRift(x,y,z);
        auto* s=summon(entry_,x,y,z,self->orientation,kLocalSummonCorpseTimed,150000);
        if(!s)return;
        if(auto* medivh=g.instanceCreature(BlackMorassInstance::kMap,self->instanceId,BlackMorassInstance::kMedivh)) {
            const float o=std::atan2(s->y-medivh->y,s->x-medivh->x)+float(int32_t(urand(0,2000))-1000)/1000.f;
            s->homeX=medivh->x+14.f*std::cos(o);s->homeY=medivh->y+14.f*std::sin(o);s->homeZ=medivh->z;
            g.npcMovePoint(*s,0,s->homeX,s->homeY,s->homeZ); // MoveTargetedHome(true)
            s->npcReactState=1; // REACT_DEFENSIVE
        }
    }
    void doSelectSummon() {
        uint32_t e=waveMobs[waveMobIndex];
        if(e==kWhelp){doSummonAtRift(e);doSummonAtRift(e);doSummonAtRift(e);}
        else {
            if(urand(0,1))switch(e){case kAssassin:e=kAssassin2;break;case kChronomancer:e=kChronomancer2;break;
                case kExecutioner:e=kExecutioner2;break;case kVanquisher:e=kVanquisher2;break;default:break;}
            doSummonAtRift(e);
        }
        if(++waveMobIndex>=waveMobs.size())waveMobIndex=0;
    }
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {
        if(s.guid!=riftKeeper||!self->instanceId)return;
        g.blackMorassRiftRemoved(self->instanceId,self->homeX,self->homeY);
        // DespawnOrUnsummon(0ms): the realm takes a summoner's owned summons with it, where the reference's wave stays - the
        // rift ends its work and hides instead (the instance despawns it with the encounter's creatures).
        events.reset();riftKeeper=~0ull;setVisible(false);interruptNonMeleeSpells();
    }
    void updateAI(uint32_t diff) override {
        events.update(diff);
        switch(events.execute()) {
            case evSummonAtRift:
                if(!g.instanceCreature(BlackMorassInstance::kMap,self->instanceId,BlackMorassInstance::kAeonus)) {
                    doSelectSummon();
                    events.schedule(evSummonAtRift,15000);
                }
                break;
            case evSummonBoss: {
                uint32_t e=0;bool noLoot=false;
                switch(g.blackMorassRift(self->instanceId)) {
                    case 6:e=BlackMorassInstance::kDeja;noLoot=bossState(BlackMorassInstance::kBossDeja)==kLocalBossDone;
                        if(noLoot&&isHeroic()){e=21697u;noLoot=false;} // 4.1707 IsHeroic(): NPC_INFINITE_CHRONO_LORD instead of a lootless Deja
                        break;
                    case 12:e=BlackMorassInstance::kTemporus;noLoot=bossState(BlackMorassInstance::kBossTemporus)==kLocalBossDone;
                        if(noLoot&&isHeroic()){e=21698u;noLoot=false;} // 4.1707 IsHeroic(): NPC_INFINITE_TIMEREAVER instead of a lootless Temporus
                        break;
                    case 18:e=BlackMorassInstance::kAeonus;break;
                    default:{static constexpr uint32_t keepers[4]={kRiftKeeperWarlock,kRiftKeeperMage,kRiftLord,kRiftLord2};e=keepers[urand(0,3)];break;}
                }
                float x,y,z;nearRift(x,y,z);
                auto* s=summon(e,x,y,z,self->orientation,kLocalSummonCorpseTimed,180000);
                if(!s&&(e==21697u||e==21698u)){e=e==21697u?uint32_t(BlackMorassInstance::kDeja):uint32_t(BlackMorassInstance::kTemporus);noLoot=true;s=summon(e,x,y,z,self->orientation,kLocalSummonCorpseTimed,180000);} // 4.1707 an undefined heroic entry: the lootless boss
                if(!s)break;
                if(noLoot)if(auto* ai=g.ensureCreatureAI(*s,players()))ai->setData(1,1); // SetLootMode(0)
                if(s->entry!=BlackMorassInstance::kAeonus)castSpell(s->guid,kRiftChannel,false);
                talkBy(*s,kSayRiftMobSummoned);
                break;
            }
            default:break;
        }
    }
};

/// 4.1475 the rift bosses' common parts (boss_chrono_lord_deja, boss_temporus, boss_aeonus): a Time Keeper (17918) within 20 yd
/// banishes them (its line, Banish Dragon Helper), SetLootMode(0) through the rift (setData 1), the slay line for a character.
struct PortBlackMorassBoss : LocalBossAI {
    enum : uint32_t { kTimeKeeper=17918, kBanishDragonHelper=31550 };
    enum : uint8_t { kSayAggro=1, kSayBanish=2, kSaySlay=3, kSayDeath=4 };
    bool noLoot=false;uint32_t keeperCheckMs=0;
    using LocalBossAI::LocalBossAI;
    void setData(uint32_t type,uint32_t data) override {if(type==1)noLoot=data!=0;}
    bool lootAllowed() override {return !noLoot;}
    void killedUnit(uint64_t victim) override {if(playerUnit(victim))talk(kSaySlay);}
    void justDied(uint64_t killer) override {talk(kSayDeath);LocalBossAI::justDied(killer);}
    /// MoveInLineOfSight of a Time Keeper within 20 yd.
    void checkTimeKeeper(uint32_t diff,bool atSelf) {
        if(keeperCheckMs>diff){keeperCheckMs-=diff;return;}
        keeperCheckMs=1000;
        if(!findNearestCreature(kTimeKeeper,20.f))return;
        talk(kSayBanish);
        if(atSelf)castSpell(guid,kBanishDragonHelper,true);else doCastAOE(kBanishDragonHelper,true);
    }
};

// port 17879 boss_chrono_lord_deja Kalimdor/CavernsOfTime/TheBlackMorass/boss_chrono_lord_deja.cpp
/// 4.1475 boss_chrono_lord_deja: engaged - his line, Arcane Blast at the tank at 10 s (20 s), Time Lapse at 15 s (20 s), Arcane
/// Discharge at 20 s (25 s); the death line.
struct PortChronoLordDeja : PortBlackMorassBoss {
    enum : uint32_t { kArcaneBlast=31457, kArcaneDischarge=31472, kTimeLapse=31467 };
    using PortBlackMorassBoss::PortBlackMorassBoss;
    void justEngagedWith(uint64_t who) override {
        talk(kSayAggro);
        LocalBossAI::justEngagedWith(who);
        scheduleTimedEvent(10000,10000,[this]{doCastVictim(kArcaneBlast);},20000);
        scheduleTimedEvent(15000,15000,[this]{doCastAOE(kTimeLapse);},20000);
        scheduleTimedEvent(20000,20000,[this]{doCastAOE(kArcaneDischarge);},25000);
        if(isHeroic())scheduleTimedEvent(20000,20000,[this]{doCastAOE(38540);},30000); // 4.1707 IsHeroic(): Attraction 38540 at 20 s (30 s)
    }
    void updateAI(uint32_t diff) override {checkTimeKeeper(diff,false);LocalBossAI::updateAI(diff);}
};

// port 17880 boss_temporus Kalimdor/CavernsOfTime/TheBlackMorass/boss_temporus.cpp
/// 4.1475 boss_temporus: engaged - Hasten on himself at 12 s (20 s), Mortal Wound at the tank at 5 s (10 s), Wing Buffet at
/// 20 s (20 s), his line; the death line.
struct PortTemporus : PortBlackMorassBoss {
    enum : uint32_t { kHasten=31458, kMortalWound=31464, kWingBuffet=31475 };
    using PortBlackMorassBoss::PortBlackMorassBoss;
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        scheduleTimedEvent(12000,12000,[this]{doCastSelf(kHasten);},20000);
        scheduleTimedEvent(5000,5000,[this]{doCastVictim(kMortalWound);},10000);
        scheduleTimedEvent(20000,20000,[this]{doCastAOE(kWingBuffet);},20000);
        if(isHeroic())scheduleTimedEvent(28000,28000,[this]{doCastSelf(38592);},30000); // 4.1707 IsHeroic(): Reflect 38592 at 28 s (30 s)
        talk(kSayAggro);
    }
    void updateAI(uint32_t diff) override {checkTimeKeeper(diff,true);LocalBossAI::updateAI(diff);}
};

// port 17881 boss_aeonus Kalimdor/CavernsOfTime/TheBlackMorass/boss_aeonus.cpp
/// 4.1475 boss_aeonus: summoned - defensive, his home 14 yd from Medivh towards him, walking there. Engaged: his line, Cleave
/// at the tank at 5 s (10 s), Sand Breath at the tank at 20 s (20 s), Time Stop at 15 s (25 s), his frenzy emote and Enrage
/// at 30 s (30 s); the death line. Deviation: JustReachedHome's Corrupt Medivh (37853) is refused by the generator (its aura
/// script) - the instance counts its ticks while he stands at his home (instance_the_black_morass port). Not run:
/// BossAI::JustEngagedWith (the reference's Aeonus engages without _JustEngagedWith; his boss state changes at death only).
struct PortAeonus : PortBlackMorassBoss {
    enum : uint32_t { kCleave=40504, kTimeStop=31422, kEnrage=37605, kSandBreath=31473 };
    enum : uint8_t { kEmoteFrenzy=5 };
    bool homeSet=false;
    using PortBlackMorassBoss::PortBlackMorassBoss;
    void reset() override {
        LocalBossAI::reset();
        if(homeSet||!self->instanceId)return;
        homeSet=true; // IsSummonedBy
        setReactState(1);
        if(auto* medivh=g.instanceCreature(BlackMorassInstance::kMap,self->instanceId,BlackMorassInstance::kMedivh)) {
            const float a=std::atan2(self->y-medivh->y,self->x-medivh->x);
            self->homeX=medivh->x+14.f*std::cos(a);self->homeY=medivh->y+14.f*std::sin(a);self->homeZ=medivh->z;
            g.npcMovePoint(*self,0,self->homeX,self->homeY,self->homeZ);
        }
    }
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);
        scheduleTimedEvent(5000,5000,[this]{doCastVictim(kCleave);},10000);
        scheduleTimedEvent(20000,20000,[this]{doCastVictim(kSandBreath);},20000);
        scheduleTimedEvent(15000,15000,[this]{doCastAOE(kTimeStop);},25000);
        scheduleTimedEvent(30000,30000,[this]{talk(kEmoteFrenzy);doCastSelf(kEnrage);},30000);
    }
    void updateAI(uint32_t diff) override {checkTimeKeeper(diff,false);LocalBossAI::updateAI(diff);}
};

// ---------------------------------------------------------------- 4.1480 Old Hillsbrad Foothills: the escort

/// 4.1480 the escort ports' shared parts of old_hillsbrad.cpp: a creature's DoAction - its port's, else its SmartAI's ACTION_DONE
/// rows (the Tarren Mill and Durnholde summons are SmartAI creatures: SummonList::DoAction).
struct OldHillsbradEscortCommon {
    static void doActionOn(LocalCreatureAI& ai,LocalRealmNpc& m,int32_t action) {
        if(m.dead)return;
        if(auto* port=ai.g.bindAI(m,ai.players())){port->doAction(action);return;}
        ai.g.smartFireEvents(m,kLocalSmartEventActionDone,0,ai.players(),uint32_t(action),0,0);
    }
    static void setStand(LocalRealmNpc& m,uint8_t state) {
        if(!m.npcBytes1Set){const auto* addon=localCreatureAddon(m.spawnId,m.entry);m.npcBytes1=addon?addon->standState:0u;m.npcBytes1Set=true;}
        m.npcBytes1=(m.npcBytes1&~0xFFu)|state;
    }
};

// port 17876 npc_thrall_old_hillsbrad Kalimdor/CavernsOfTime/EscapeFromDurnholdeKeep/old_hillsbrad.cpp
/// 4.1480 npc_thrall_old_hillsbrad (npc_escortAI, the 104-point script_waypoint path). Gossip: the menu of the escort's progress
/// (Skarloc killed 7830 - its option opens 7829 -, Tarren Mill 7840, Taretha met 7853, else his own 7499); the option's choice
/// runs DoAction(progress) and clears his gossip and quest flags: at the barrels the prison door opens with seven Durnholde guards
/// and 3 s later the escort starts, at a later stop the escort goes on, at Taretha met the Epoch Hunter's scene. Along the path:
/// the armorer (8-10: the armorer's line, his fall - Knockout Armorer 32890 is refused, its effects -, the armor, axe and shield, ENCOUNTER_PROGRESS_THRALL_ARMORED, Salvation and
/// four guards), the guards at 18, ENCOUNTER_PROGRESS_AMBUSHES_1 at 27, Captain Skarloc summoned at 28 and awaited at 29, the
/// mount at 30 (his ride line at the start of 30), Tarren Mill at 59 (ENCOUNTER_PROGRESS_TARREN_MILL, dismounted, the mount led
/// away at 60 where he waits with his gossip), the barn (67) and church (82) guards, the inn's guards at 91, Taretha at 94
/// (ENCOUNTER_PROGRESS_TARETHA_MEET, her cheer and line, his line 4 s later and his gossip), the Epoch Hunter's guards at 101 (they
/// become the Infinite Slayer / Defiler / Saboteur, then two more waves when only the Epoch Hunter stands among his summons, then
/// the Epoch Hunter called down 8 s after the last wave) and the end at 103 (ENCOUNTER_PROGRESS_FINISHED, hidden). Taretha's
/// DoAction at her point 7: the Thrall Quest Trigger's credit (20156) for every character inside, his talk with her, Erozion
/// summoned with his lines and Memory Wipe, Thrall's leave and Erozion's gossip and quest flags. Fights: Strike at 2 s, Shield Block
/// at 8 s and the low-health line check at 0.5 s - once each per engagement (the reference schedules their repeats into the
/// out-of-combat event map, where nothing reads them); his aggro (50 %), kill and leave-combat (30 %) lines; the mount left at the
/// fight and taken again at the return. Reset: his gossip and quest flags, Reposition (DATA_THRALL_REPOSITION 1), and from
/// ENCOUNTER_PROGRESS_THRALL_ARMORED the path restarted paused at the stop of the progress (ReorderInstance: the dressed or bare
/// model, the mount for Skarloc killed, Taretha standing for Taretha met). Death: his summons gone, his death line, Thrall back 10 s
/// later (DATA_THRALL_REPOSITION 3), Summon Erozion Image below 20 attempts. Deviations: his menu 7499's option is shown from the
/// barrels' progress on (its gossip_menu_option conditions are not read here) and the menus' options are sent with their database
/// text by the port; the barn and church lines (JustReachedHome) are said only out of the escort, as the reference's home movement
/// alone reaches them; the facing changes play as SetFacingTo without the client's facing packet; the run speed of the mount is
/// the realm's run rate 1.6.
struct PortThrallOldHillsbrad : LocalEscortAI {
    enum : uint32_t { kStrike=14516, kShieldBlock=12169, kSummonErozionImage=33954, kShadowSpike=33125, kTeleport=34776,
                      kMemoryWipe=33336, kMemoryWipeResume=33337, kSalvation=33790, kDummyAura=22805,
                      kArmorer=18764, kWarden=17833, kVeteran=17860, kMage=18934, kSentry=17819, kSkarloc=17862, kSkarlocMount=18798,
                      kEpochHunter=18096, kErozion=18723, kTmGuardsman=18092, kTmProtector=18093, kTmLookout=18094, kEpochGuardsman=23175,
                      kEpochProtector=23179, kEpochLookout=23177, kInfiniteDefiler=18171, kInfiniteSaboteur=18172, kInfiniteSlayer=18170,
                      kThrallQuestTrigger=20156, kWeapon=927, kShield=2129, kModelUnequipped=17292, kModelEquipped=18165, kMountModel=18223,
                      kActionSetImmune=1, kActionRemoveImmune=2, kActionTransform=3, kActionMove=4, kActionStartCombat=5,
                      evCheckHealth=1, evStrike=2, evShieldBlock=3, evOpenDoors=6, evStartWp=7, evSetFacing=9, evArmorerSay=10,
                      evThrallEmote=11, evKillArmorer=12, evTalkKillArmorer=13, evDressingKneel=20, evDressingArmor, evDressingStand,
                      evDressingAxe, evDressingShield, evDressingTalk, evEnterMount=30, evTalkStartRide, evLook1=40, evMoveAround,
                      evLook2, evSummonGuards, evLook3, evSummonTalk1, evLook4, evSummonTalk2, evGuardsMoving, evLook5=50,
                      evSummonGuards2, evSummonTalk3, evThrallTalk=60, evSummonChrono, evThrallTalk2, evTarethaFall, evThrallTalk3,
                      evThrallMoveDown, evEpochIntro=70, evSummonInfinites, evTransform, evStartWave1, evCheckWave1, evCheckWave2,
                      evCheckWave3, evCallEpoch, evFaceTaretha=80, evThrallTalk4, evTarethaTalk1, evThrallTalk5, evSummonErozion,
                      evErozionTalk1, evErozionAction1, evErozionTalk2, evErozionAction2, evErozionTalk3, evThrallTalk6, evRunAway,
                      evTarethaTalk2, evErozionFlags };
    enum : uint8_t { kSayStartPart1=0, kSayArmory=1, kSaySkarlocMeet=2, kSayStartPart2=4, kSayMountsUp=5, kSayChurchEnd=6,
                     kSayMeetTaretha=7, kSayEpochWonder=8, kSayEpochKillTaretha=9, kSayEventComplete=10, kSayLowHp=11, kSayDie=12,
                     kSayAggro=13, kSayKill=14, kSayLeaveCombat=15, kSayKillArmorer=16, kSayGoArmored=17, kSayEnterChurch=18,
                     kSayGreetTaretha=19, kSayChatTaretha1=20, kSayEmoteHorse=21, kSayEmoteHorse2=22, kSayLead=23,
                     kTarethaSayEscaped=1, kTarethaSayTalk1=2, kTarethaSayTalk2=3, kArmorerSay=0,
                     kLookoutSaw=0, kLookoutGo=1, kLookoutChurch=2, kLookoutInn=3, kEpochEnter1=0, kEpochEnter2=1, kEpochEnter3=2,
                     kErozion1=0, kErozion2=1, kErozion3=2 };
    LocalBossEventMap combatEvents;std::vector<uint64_t> summons;bool mounted=false,barnWave=false,churchWave=false;
    using LocalEscortAI::LocalEscortAI;
    uint32_t progress(){return self->instanceId?g.oldHillsbradData(self->instanceId,OldHillsbradInstance::kDataEscortProgress):0u;}
    void setProgress(uint32_t p){if(self->instanceId)g.oldHillsbradSetData(self->instanceId,OldHillsbradInstance::kDataEscortProgress,p);}
    LocalRealmNpc* taretha(){return self->instanceId?g.instanceCreature(OldHillsbradInstance::kMap,self->instanceId,OldHillsbradInstance::kTaretha):nullptr;}
    LocalRealmNpc* summonOf(uint32_t e) {
        for(const auto s:summons)if(auto* m=creatureUnit(s);m&&m->entry==e&&!m->npcUnsummoned&&!m->npcDespawned)return m;
        return nullptr;
    }
    size_t summonCount(){std::erase_if(summons,[&](uint64_t s){auto* m=creatureUnit(s);return !m||m->dead||m->npcUnsummoned||m->npcDespawned;});return summons.size();}
    void summonsDoAction(int32_t action){for(const auto s:std::vector<uint64_t>(summons))if(auto* m=creatureUnit(s))OldHillsbradEscortCommon::doActionOn(*this,*m,action);}
    void despawnAll(){for(const auto s:std::vector<uint64_t>(summons))if(auto* m=creatureUnit(s))despawnOrUnsummon(*m);summons.clear();}
    void flags(uint32_t add,uint32_t remove){g.npcSetFlags(me(),(g.npcEffectiveFlags(me())|add)&~remove);}
    void mountSelf(){self->npcMountOverride=kMountModel;self->npcMountSet=true;self->npcRunSpeedRate=1.6f;}
    void unMountSelf(){self->npcMountOverride=0;self->npcMountSet=true;self->npcRunSpeedRate=1.0f;}
    void equip(bool on){self->npcEquipSet=true;self->npcEquipOverride={on?kWeapon:0u,on?kShield:0u,0u};}
    void emote(uint32_t e){g.npcHandleEmote(me(),e,players());}
    LocalRealmNpc* walkSummon(uint32_t e,float x,float y,float z,float o,float tx,float ty,float tz) {
        auto* s=summon(e,x,y,z,o,kLocalSummonCorpseTimed,30000);
        if(s){s->npcWalking=true;g.npcMovePoint(*s,0,tx,ty,tz);}
        return s;
    }
    /// npc_escortAI::SetNextWaypoint(pointId, false).
    void setNextWaypoint(uint32_t point) {
        const auto path=localScriptWaypoints(entry);waypointList.assign(path.first,path.second);
        for(size_t i=0;i<waypointList.size();++i)if(waypointList[i].point==point){currentWP=i;return;}
    }
    bool gossipHello(uint64_t player) override {
        auto* p=playerUnit(player);if(!p||!self->instanceId)return false;
        const uint32_t data=progress();
        uint32_t menu=7499,text=9090;const char* option="We are ready to get you out of here, Thrall. Let's go!";
        if(data==OldHillsbradInstance::kProgressSkarlocKilled){menu=7830;text=9578;option="Taretha cannot see you, Thrall.";}
        else if(data==OldHillsbradInstance::kProgressTarrenMill){menu=7840;text=9597;option="We're ready, Thrall.";}
        else if(data==OldHillsbradInstance::kProgressTarethaMeet){menu=7853;text=9614;option="We're ready, Thrall.";}
        page(*p,menu,text,menu!=7499||data>=OldHillsbradInstance::kProgressBarrels?option:nullptr);
        return true;
    }
    void page(LocalRealmPlayer& p,uint32_t menu,uint32_t text,const char* option) {
        p.gossip.npcGuid=guid;p.gossip.menuId=menu;p.gossip.options.clear();p.gossip.offeredQuestId=0;p.gossip.questMenu=self->questGiver;
        if(option){LocalGossipShownOption shown;shown.id=0;shown.icon=0;shown.type=1;shown.text=option;p.gossip.options.push_back(std::move(shown));}
        p.gossip.textId=text;g.gossipTouch(p);
    }
    void gossipSelect(uint64_t player,uint32_t menu,uint32_t) override {
        auto* p=playerUnit(player);if(!p||!self->instanceId)return;
        if(menu==7830) { // the option's action menu: the standard handling shows 7829
            page(*p,7829,9579,"The situation is rather complicated, Thrall. It would be best for you to head into the mountains now, before more of Blackmoore's men show up. We'll make sure Taretha is safe.");
            return;
        }
        g.gossipClose(*p);
        doAction(int32_t(progress()));
        flags(0,0x3u); // RemoveNpcFlag(UNIT_NPC_FLAG_GOSSIP | UNIT_NPC_FLAG_QUESTGIVER)
    }
    void doAction(int32_t param) override {
        switch(param) {
            case OldHillsbradInstance::kProgressBarrels:events.schedule(evOpenDoors,0);events.schedule(evStartWp,3000);break;
            case OldHillsbradInstance::kProgressThrallArmored:case OldHillsbradInstance::kProgressAmbushes1:case OldHillsbradInstance::kProgressSkarlocKilled:case OldHillsbradInstance::kProgressTarrenMill:
                setEscortPaused(false);break;
            case OldHillsbradInstance::kProgressTarethaMeet:
                events.schedule(evSummonChrono,0);events.schedule(evThrallTalk2,6000);events.schedule(evTarethaFall,11000);
                events.schedule(evThrallTalk3,15000);events.schedule(evThrallMoveDown,17000);break;
            case OldHillsbradInstance::kTaretha:
                events.schedule(evFaceTaretha,0);events.schedule(evThrallTalk4,4000);events.schedule(evTarethaTalk1,13000);
                events.schedule(evThrallTalk5,17000);events.schedule(evSummonErozion,17500);events.schedule(evErozionTalk1,18000);
                events.schedule(evErozionAction1,24000);events.schedule(evErozionTalk2,29000);events.schedule(evErozionTalk3,40000);
                events.schedule(evErozionAction2,46000);events.schedule(evThrallTalk6,48000);events.schedule(evRunAway,51000);
                events.schedule(evTarethaTalk2,53000);events.schedule(evErozionFlags,56000);break;
            default:break;
        }
    }
    void waypointStart(uint32_t point) override {if(point==30)talk(kSayStartPart2);}
    void waypointReached(uint32_t point) override {
        switch(point) {
            case 0:talk(kSayStartPart1);break;
            case 8:events.schedule(evSetFacing,500);events.schedule(evArmorerSay,700);events.schedule(evThrallEmote,1300);break;
            case 9:setWalk(true);events.schedule(evKillArmorer,500);events.schedule(evTalkKillArmorer,3000);break;
            case 10:
                setWalk(false);
                events.schedule(evDressingKneel,500);events.schedule(evDressingArmor,3000);events.schedule(evDressingStand,4000);
                events.schedule(evDressingAxe,7000);events.schedule(evDressingShield,9000);events.schedule(evDressingTalk,12000);break;
            case 18:
                walkSummon(kWarden,2149.4634f,104.97559f,73.632385f,1.9065f,2144.9893f,117.81233f,75.98518f);
                walkSummon(kVeteran,2147.3281f,106.72353f,74.34447f,1.6904f,2145.2092f,124.361f,76.13655f);
                walkSummon(kVeteran,2149.212f,107.20052f,74.15676f,1.9887f,2143.7898f,119.41281f,75.96626f);
                walkSummon(kMage,2147.624f,104.61046f,73.909294f,1.6186f,2146.975f,118.05078f,76.098465f);break;
            case 27:setProgress(OldHillsbradInstance::kProgressAmbushes1);break;
            case 28:summon(kSkarloc,1995.78f,277.46f,66.64f,0.74f,kLocalSummonCorpseTimed,120000);break;
            case 29:setEscortPaused(true);talk(kSaySkarlocMeet);break;
            case 30:events.schedule(evEnterMount,3000);events.schedule(evTalkStartRide,7000);break;
            case 59:
                setProgress(OldHillsbradInstance::kProgressTarrenMill);
                if(auto* mount=summon(kSkarlocMount,2488.64f,625.77f,58.26f,4.71f,kLocalSummonTimed,7000)) {
                    g.npcSetUnitFlags(*mount,kLocalUnitFlagImmuneToNpc|kLocalUnitFlagNotSelectable,true);
                }
                unMountSelf();mounted=false;setWalk(true);setFacing(6.0388f);break;
            case 60:
                emote(4); // EMOTE_ONESHOT_CHEER
                if(auto* horse=findNearestCreature(kSkarlocMount,10.f))g.npcMovePoint(*horse,0,2501.15f,572.14f,54.13f); // its 7 s despawn first
                talk(kSayEmoteHorse);setEscortPaused(true);setWalk(false);flags(0x1u,0);setFacing(4.1364f);break;
            case 64:setWalk(true);break;
            case 67:
                events.schedule(evLook1,1200);events.schedule(evMoveAround,3500);events.schedule(evLook2,5000);
                events.schedule(evSummonGuards,5100);events.schedule(evLook3,7000);events.schedule(evSummonTalk1,12000);
                events.schedule(evLook4,17000);events.schedule(evSummonTalk2,19000);events.schedule(evGuardsMoving,21000);break;
            case 82:events.schedule(evLook5,500);events.schedule(evSummonGuards2,1000);events.schedule(evSummonTalk3,1500);break;
            case 91:
                summon(kTmProtector,2652.71f,660.31f,61.93f,1.67f,kLocalSummonManual,0);
                summon(kTmLookout,2648.96f,662.59f,61.93f,0.79f,kLocalSummonManual,0);
                summon(kTmGuardsman,2657.36f,662.34f,61.93f,2.68f,kLocalSummonManual,0);
                summon(kTmGuardsman,2656.39f,659.77f,61.93f,2.61f,kLocalSummonManual,0);
                if(auto* s=summonOf(kTmLookout))talkBy(*s,kLookoutInn);
                break;
            case 92:setWalk(true);break;
            case 94:
                despawnAll();setEscortPaused(true);setWalk(false);setProgress(OldHillsbradInstance::kProgressTarethaMeet);
                if(auto* t=taretha()){g.npcHandleEmote(*t,4,players());talkBy(*t,kTarethaSayEscaped);}
                events.schedule(evThrallTalk,4000);break;
            case 101:
                setEscortPaused(true);
                events.schedule(evEpochIntro,500);events.schedule(evSummonInfinites,1500);events.schedule(evTransform,8000);
                events.schedule(evStartWave1,25000);break;
            case 103:setProgress(OldHillsbradInstance::kProgressFinished);setVisible(false);break;
            default:break;
        }
    }
    void movementInform(uint32_t type,uint32_t point) override {
        LocalEscortAI::movementInform(type,point);
        if(type==kLocalMotionPoint&&point==kPointLastPoint) {
            if(urand(0,99)<30)talk(kSayLeaveCombat);
            if(mounted)mountSelf();
        }
    }
    void justEngagedWith(uint64_t) override {
        combatEvents.reset();
        combatEvents.schedule(evCheckHealth,500);combatEvents.schedule(evShieldBlock,8000);combatEvents.schedule(evStrike,2000);
        if(urand(0,99)<50)talk(kSayAggro);
        if(self->npcMountSet&&self->npcMountOverride){mounted=true;unMountSelf();}
    }
    void reset() override {
        mounted=false;events.reset();combatEvents.reset();despawnAll();
        flags(0x3u,0); // SetNpcFlag(UNIT_NPC_FLAG_GOSSIP | UNIT_NPC_FLAG_QUESTGIVER)
        if(!self->instanceId)return;
        g.oldHillsbradSetData(self->instanceId,OldHillsbradInstance::kDataThrallReposition,1);
        const uint32_t data=progress();
        if(data>=OldHillsbradInstance::kProgressThrallArmored)reorderInstance(data);
    }
    void justReachedHome() override {
        if(hasEscortState(kStateEscorting))return; // the reference's home movement alone (MoveTargetedHome) reaches it
        if(barnWave){barnWave=false;talk(kSayLead);}
        else if(churchWave){churchWave=false;talk(kSayChurchEnd);}
    }
    void killedUnit(uint64_t) override {talk(kSayKill);}
    void justSummoned(LocalRealmNpc& s) override {
        if(s.entry==kInfiniteSlayer||s.entry==kInfiniteSaboteur||s.entry==kInfiniteDefiler)g.npcMovePoint(s,10,2634.25f,672.01f,54.445f);
        if(std::find(summons.begin(),summons.end(),s.guid)==summons.end())summons.push_back(s.guid);
    }
    void summonedCreatureDespawn(LocalRealmNpc& s) override {std::erase(summons,s.guid);}
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {std::erase(summons,s.guid);}
    void justDied(uint64_t killer) override {
        if(killer==guid)return;
        despawnAll();talk(kSayDie);removeEscortState(kStateEscorting);
        if(!self->instanceId)return;
        g.oldHillsbradSetData(self->instanceId,OldHillsbradInstance::kDataThrallReposition,3);
        if(g.oldHillsbradData(self->instanceId,OldHillsbradInstance::kDataAttemptsCount)<20)castSpell(guid,kSummonErozionImage,true);
        else self->respawnTimer=86400.f; // SetRespawnTime(DAY)
    }
    void updateAI(uint32_t diff) override {
        LocalEscortAI::updateAI(diff);
        events.update(diff);
        LocalRealmNpc* t=nullptr;
        switch(events.execute()) {
            case evOpenDoors:
                setGoState(findNearestGameObject(OldHillsbradInstance::kPrisonDoor,10.f),0);
                summon(kSentry,2142.372f,174.2907f,66.30494f,2.5656f,kLocalSummonCorpseTimed,30000);
                summon(kSentry,2138.178f,168.6046f,66.30494f,2.4783f,kLocalSummonCorpseTimed,30000);
                summon(kVeteran,2140.1458f,169.23643f,66.30494f,2.4958f,kLocalSummonCorpseTimed,30000);
                summon(kVeteran,2107.9377f,192.07530f,66.30494f,2.5481f,kLocalSummonCorpseTimed,30000);
                summon(kMage,2142.3633f,172.42600f,66.30494f,2.5481f,kLocalSummonCorpseTimed,30000);
                summon(kMage,2109.8518f,195.14030f,66.30493f,2.4260f,kLocalSummonCorpseTimed,30000);
                summon(kMage,2108.4856f,189.93457f,66.30494f,2.6878f,kLocalSummonCorpseTimed,30000);
                break;
            case evStartWp:setWalk(false);start(true,0,0);despawnAtEnd=false;despawnAtFar=false;break;
            case evSetFacing:
                if(auto* a=findNearestCreature(kArmorer,30.f)) {
                    g.npcMoveIdle(*a);a->orientation=std::atan2(self->y-a->y,self->x-a->x);setFacing(angleTo(a->guid));
                }
                break;
            case evArmorerSay:if(auto* a=findNearestCreature(kArmorer,30.f))talkBy(*a,kArmorerSay);break;
            case evThrallEmote:emote(5);break; // EMOTE_ONESHOT_EXCLAMATION
            case evKillArmorer:
                emote(35); // EMOTE_ONESHOT_ATTACK_UNARMED
                // Knockout Armorer (32890) is refused by the generator (its effects): the armorer falls without the cast.
                if(auto* a=findNearestCreature(kArmorer,30.f))OldHillsbradEscortCommon::setStand(*a,7);
                break;
            case evTalkKillArmorer:talk(kSayKillArmorer);break;
            case evDressingKneel:setFacing(2.61f);talk(kSayArmory);setStandState(8);break;
            case evDressingArmor:self->displayId=kModelEquipped;break;
            case evDressingStand:setStandState(0);break;
            case evDressingAxe:self->npcEquipSet=true;self->npcEquipOverride[0]=kWeapon;break;
            case evDressingShield:self->npcEquipSet=true;self->npcEquipOverride[1]=kShield;break;
            case evDressingTalk:
                setProgress(OldHillsbradInstance::kProgressThrallArmored);
                doCastSelf(kSalvation);setFacing(5.6897f);talk(kSayGoArmored);
                walkSummon(kSentry,2185.916f,140.38835f,88.299866f,5.9238f,2191.9712f,138.11394f,88.2125f);
                walkSummon(kWarden,2188.5586f,138.88553f,88.299866f,1.6031f,2188.5068f,140.48346f,88.21251f);
                walkSummon(kVeteran,2186.9856f,142.199f,88.299866f,5.9049f,2190.48f,140.81056f,88.21251f);
                walkSummon(kMage,2189.7336f,140.64551f,88.299866f,3.9532f,2187.8035f,138.61118f,88.21251f);
                break;
            case evEnterMount:
                mountSelf();
                if(auto* mount=findNearestCreature(kSkarlocMount,10.f)){setFacing(mount->orientation);despawnOrUnsummon(*mount);}
                break;
            case evTalkStartRide:talk(kSayMountsUp);break;
            case evLook1:setFacing(5.0090f);setUnitFlag(kLocalUnitFlagImmuneToNpc,true);break;
            case evMoveAround:g.npcMovePoint(me(),0,2477.146f,695.041f,55.801f);break;
            case evLook2:setFacing(2.0071f);break;
            case evSummonGuards:
                setWalk(false);
                summon(kTmProtector,2501.5708f,699.38086f,55.64138f,3.8571f,kLocalSummonCorpseTimed,30000);
                summon(kTmLookout,2500.7002f,698.26746f,55.618248f,3.7350f,kLocalSummonCorpseTimed,30000);
                if(auto* gm=summon(kTmGuardsman,2500.0908f,699.9389f,55.629555f,4.2935f,kLocalSummonCorpseTimed,30000))castSpellBy(*gm,gm->guid,kDummyAura,true);
                summon(kTmGuardsman,2499.0579f,698.99725f,55.611156f,4.5727f,kLocalSummonCorpseTimed,30000);
                summonsDoAction(kActionSetImmune);break;
            case evLook3:setFacing(0.3490f);break;
            case evSummonTalk1:if(auto* s=summonOf(kTmLookout))talkBy(*s,kLookoutSaw);setFacing(0.4363f);break;
            case evLook4:setFacing(4.7510f);emote(274);talk(kSayEmoteHorse2);break; // EMOTE_ONESHOT_NO
            case evSummonTalk2:setFacing(0.4363f);if(auto* s=summonOf(kTmLookout))talkBy(*s,kLookoutGo);setUnitFlag(kLocalUnitFlagImmuneToNpc,true);break;
            case evGuardsMoving:setUnitFlag(kLocalUnitFlagImmuneToNpc,false);summonsDoAction(kActionRemoveImmune);barnWave=true;break;
            case evLook5:setFacing(0.4886f);talk(kSayEnterChurch);break;
            case evSummonGuards2:
                summon(kTmProtector,2630.75f,664.80f,54.28f,4.37f,kLocalSummonCorpseTimed,30000);
                summon(kTmLookout,2632.20f,661.98f,54.30f,4.37f,kLocalSummonCorpseTimed,30000);
                summon(kTmGuardsman,2630.02f,662.75f,54.28f,4.37f,kLocalSummonCorpseTimed,30000);
                summon(kTmGuardsman,2632.86f,664.05f,54.31f,4.37f,kLocalSummonCorpseTimed,30000);
                churchWave=true;break;
            case evSummonTalk3:if(auto* s=summonOf(kTmLookout))talkBy(*s,kLookoutChurch);break;
            case evThrallTalk:talk(kSayMeetTaretha);flags(0x1u,0);break;
            case evSummonChrono:
                if(auto* epoch=summon(kEpochHunter,2640.49f,696.15f,64.31f,4.51f,kLocalSummonManual,0)) {
                    g.npcSetUnitFlags(*epoch,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,true);talkBy(*epoch,kEpochEnter1);
                }
                break;
            case evThrallTalk2:setFacing(2.60f);talk(kSayEpochWonder);break;
            case evTarethaFall:
                if(auto* epoch=summonOf(kEpochHunter))talkBy(*epoch,kEpochEnter2);
                if((t=taretha())){castSpellBy(*t,t->guid,kShadowSpike);OldHillsbradEscortCommon::setStand(*t,7);}
                break;
            case evThrallTalk3:if((t=taretha()))setFacing(angleTo(t->guid));talk(kSayEpochKillTaretha);break;
            case evThrallMoveDown:setEscortPaused(false);break;
            case evEpochIntro:
                if(auto* epoch=summonOf(kEpochHunter)) {
                    setFacing(angleTo(epoch->guid));epoch->orientation=std::atan2(self->y-epoch->y,self->x-epoch->x);talkBy(*epoch,kEpochEnter3);
                }
                break;
            case evSummonInfinites:
                summon(kEpochLookout,2647.57f,701.17f,56.215f,4.3f,kLocalSummonManual,0);
                summon(kEpochGuardsman,2629.46f,704.76f,56.286f,4.98f,kLocalSummonManual,0);
                summon(kEpochProtector,2640.14f,709.44f,56.135f,4.70f,kLocalSummonManual,0);
                summonsDoAction(kActionSetImmune);summonsDoAction(kActionMove);break;
            case evTransform:summonsDoAction(kActionTransform);summonsDoAction(kActionSetImmune);break;
            case evStartWave1:events.schedule(evCheckWave1,500);summonsDoAction(kActionRemoveImmune);summonsDoAction(kActionStartCombat);break;
            case evCheckWave1:
                if(summonCount()==1) {
                    summon(kInfiniteSaboteur,2599.57f,683.72f,55.975f,0.05f,kLocalSummonManual,0);
                    summon(kInfiniteSlayer,2599.57f,677.0f,55.975f,0.05f,kLocalSummonManual,0);
                    summon(kInfiniteDefiler,2592.57f,680.0f,55.975f,0.05f,kLocalSummonManual,0);
                    summonsDoAction(kActionStartCombat);events.schedule(evCheckWave2,500);break;
                }
                events.schedule(evCheckWave1,500);break;
            case evCheckWave2:
                if(summonCount()==1) {
                    summon(kInfiniteSlayer,2642.62f,701.43f,55.965f,4.46f,kLocalSummonManual,0);
                    summon(kInfiniteSlayer,2638.62f,701.43f,55.965f,4.46f,kLocalSummonManual,0);
                    summon(kInfiniteSaboteur,2638.62f,705.43f,55.965f,4.46f,kLocalSummonManual,0);
                    summon(kInfiniteDefiler,2642.62f,705.43f,55.965f,4.46f,kLocalSummonManual,0);
                    summonsDoAction(kActionStartCombat);events.schedule(evCheckWave3,500);break;
                }
                events.schedule(evCheckWave2,500);break;
            case evCheckWave3:
                if(summonCount()==1) {
                    self->homeX=2634.79f;self->homeY=672.964f;self->homeZ=54.8577f; // SetHomePosition + MoveTargetedHome
                    g.npcMovePoint(me(),0,self->homeX,self->homeY,self->homeZ);setFacing(1.33f);
                    events.schedule(evCallEpoch,8000);break;
                }
                events.schedule(evCheckWave3,500);break;
            case evCallEpoch:
                if(auto* epoch=summonOf(kEpochHunter)) {
                    g.npcSetUnitFlags(*epoch,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);
                    g.npcMovePoint(*epoch,0,self->x,self->y,self->z);
                }
                break;
            case evFaceTaretha:
                for(auto* p:players())if(p&&p->mapId==self->mapId&&p->instanceId==self->instanceId)g.npcKillCredit(*p,kThrallQuestTrigger);
                if((t=taretha()))setFacing(angleTo(t->guid));
                setUnitFlag(kLocalUnitFlagImmuneToNpc,true);break;
            case evThrallTalk4:self->npcEmoteState=396;self->npcEmoteStateSet=true;talk(kSayGreetTaretha);break; // EMOTE_STATE_TALK
            case evTarethaTalk1:
                self->npcEmoteState=0;self->npcEmoteStateSet=true;
                if((t=taretha())){g.npcHandleEmote(*t,1,players());talkBy(*t,kTarethaSayTalk1);} // EMOTE_ONESHOT_TALK
                break;
            case evThrallTalk5:talk(kSayChatTaretha1);break;
            case evSummonErozion:if(auto* e=summon(kErozion,2646.31f,680.01f,55.36f,3.76f,kLocalSummonManual,0))g.npcSetFlags(*e,0);break;
            case evErozionTalk1:if(auto* e=summonOf(kErozion)){castSpellBy(*e,e->guid,kTeleport,true);talkBy(*e,kErozion1);}break;
            case evErozionAction1:if(auto* e=summonOf(kErozion))castSpellBy(*e,e->guid,kMemoryWipe);break;
            case evErozionTalk2:if(auto* e=summonOf(kErozion))talkBy(*e,kErozion2);break;
            case evErozionTalk3:if(auto* e=summonOf(kErozion))talkBy(*e,kErozion3);break;
            case evErozionAction2:if(auto* e=summonOf(kErozion))castSpellBy(*e,e->guid,kMemoryWipeResume);break;
            case evThrallTalk6:talk(kSayEventComplete);break;
            case evRunAway:setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,true);setReactState(0);setEscortPaused(false);break;
            case evTarethaTalk2:if((t=taretha())){t->orientation=std::atan2(self->y-t->y,self->x-t->x);talkBy(*t,kTarethaSayTalk2);}break;
            case evErozionFlags:if(auto* e=summonOf(kErozion))g.npcSetFlags(*e,g.npcEffectiveFlags(*e)|0x3u);break;
            default:break;
        }
    }
    void updateEscortAI(uint32_t diff) override {
        if(!updateVictim())return;
        combatEvents.update(diff);
        switch(combatEvents.execute()) {
            case evCheckHealth:if(healthBelowPct(20)){talk(kSayLowHp);break;}events.schedule(evCheckHealth,500);break;
            case evStrike:castSpell(victim(),kStrike,false);events.schedule(evStrike,6000);break;
            case evShieldBlock:castSpell(guid,kShieldBlock,false);events.schedule(evShieldBlock,6000);break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
    void reorderInstance(uint32_t data) {
        setWalk(false);
        start(true,0,0);setEscortPaused(true);despawnAtEnd=false;despawnAtFar=false;
        flags(0x3u,0);
        if(data<OldHillsbradInstance::kProgressThrallArmored){equip(false);self->displayId=kModelUnequipped;}
        else{self->displayId=kModelEquipped;equip(true);}
        switch(data) {
            case OldHillsbradInstance::kProgressThrallArmored:setNextWaypoint(11);break;
            case OldHillsbradInstance::kProgressAmbushes1:setNextWaypoint(27);break;
            case OldHillsbradInstance::kProgressSkarlocKilled:
                if(auto* mount=summon(kSkarlocMount,2049.12f,252.31f,62.855f,self->orientation,kLocalSummonManual,0))
                    g.npcSetUnitFlags(*mount,kLocalUnitFlagImmuneToNpc|kLocalUnitFlagNotSelectable,true);
                setNextWaypoint(30);break;
            case OldHillsbradInstance::kProgressTarrenMill:setNextWaypoint(61);break;
            case OldHillsbradInstance::kProgressTarethaMeet:setNextWaypoint(95);if(auto* tt=taretha())OldHillsbradEscortCommon::setStand(*tt,0);break;
            default:break;
        }
    }
};

// port 18887 npc_taretha Kalimdor/CavernsOfTime/EscapeFromDurnholdeKeep/old_hillsbrad.cpp
/// 4.1480 npc_taretha (npc_escortAI): no gossip of her own (OnGossipHello does nothing), no npc flags and her Shadow Prison at
/// reset; she never attacks nor aggroes on sight. DoAction (the Epoch Hunter's death): standing, her auras gone, the 10-point path
/// at a run - at point 7 she walks, says her free line, cheers and calls Thrall's talk with her (DoAction(NPC_TARETHA)), at point
/// 9 she is hidden.
struct PortTaretha : LocalEscortAI {
    enum : uint32_t { kShadowPrison=33071 };
    enum : uint8_t { kSayFree=0 };
    using LocalEscortAI::LocalEscortAI;
    void initializeAI() override {sightAggro=false;setReactState(0);reset();}
    bool gossipHello(uint64_t) override {return true;}
    void reset() override {g.npcSetFlags(me(),0);castSpell(guid,kShadowPrison,true);}
    void doAction(int32_t) override {
        OldHillsbradEscortCommon::setStand(me(),0);removeAllAuras();setWalk(false);start(false,0,0);
    }
    void waypointReached(uint32_t point) override {
        if(point==7) {
            setWalk(true);talk(kSayFree);g.npcHandleEmote(me(),4,players()); // EMOTE_ONESHOT_CHEER
            if(self->instanceId)if(auto* thrall=g.instanceCreature(OldHillsbradInstance::kMap,self->instanceId,OldHillsbradInstance::kThrall))
                doActionOf(*thrall,int32_t(OldHillsbradInstance::kTaretha));
        } else if(point==9)setVisible(false);
    }
    void updateEscortAI(uint32_t) override {}
};

// port 17862 boss_captain_skarloc Kalimdor/CavernsOfTime/EscapeFromDurnholdeKeep/boss_captain_skarloc.cpp
/// 4.1480 boss_captain_skarloc: summoned by Thrall, mounted and immune, along his four points - at the first a Durnholde Warden and
/// Veteran (manual; each also Thrall's summon, immune, walking to the first / second point beside the road), at the second he
/// dismounts and walks (his adds too) and leaves his mount (immune to creatures, not selectable); at the end his entry line 0.5 s
/// later, and 8 s after it he and his adds turn attackable and fight the zone. Engaged: Devotion Aura, Holy Light at 15 s (20 s),
/// Cleanse at 6 s (10 s, his taunt at 33 %), Hammer of Justice at the tank at 20 s (30 s); his slay
/// line; death: his line, ENCOUNTER_PROGRESS_SKARLOC_KILLED and Thrall's gossip flag (DATA_THRALL_ADD_FLAG). His reset despawns
/// his own summons (the reference's own SummonList, not BossAI's: his death leaves the mount for Thrall). Deviations: the spline
/// path is walked as four point moves; Holy Shield (31904, refused: its proc definition) and the heroic Consecration are left out.
struct PortCaptainSkarloc : LocalBossAI {
    enum : uint32_t { kHolyLight=29427, kCleanse=29380, kHammerOfJustice=13005, kDevotionAura=8258,
                      kWarden=17833, kVeteran=17860, kMount=18798, kMountModel=18223 };
    enum : uint8_t { kSayEnter=0, kSayTaunt=1, kSaySlay=2, kSayDeath=3 };
    static constexpr float kPath[4][3]={{2008.38f,281.57f,65.70f},{2035.71f,271.38f,63.495f},{2049.12f,252.31f,62.855f},{2058.77f,236.04f,63.92f}};
    std::vector<uint64_t> adds;bool spawnedAdds=false;uint32_t enterMs=0,attackMs=0;
    using LocalBossAI::LocalBossAI;
    void reset() override {_reset();for(const auto s:std::vector<uint64_t>(adds))if(auto* m=creatureUnit(s))despawnOrUnsummon(*m);adds.clear();spawnedAdds=false;}
    void initializeAI() override {
        reset();
        g.npcMovePoint(me(),1,kPath[0][0],kPath[0][1],kPath[0][2]);
        setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,true);
        self->npcMountOverride=kMountModel;self->npcMountSet=true;
    }
    void justSummoned(LocalRealmNpc& s) override {
        adds.push_back(s.guid);
        if(self->instanceId)if(auto* thrall=g.instanceCreature(OldHillsbradInstance::kMap,self->instanceId,OldHillsbradInstance::kThrall))
            if(auto* ai=g.bindAI(*thrall,players()))ai->justSummoned(s);
        g.npcSetUnitFlags(s,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,true);
        if(s.entry==kMount)return;
        if(adds.size()==1)g.npcMovePoint(s,0,2060.788f,237.301f,63.999f);
        else g.npcMovePoint(s,0,2056.870f,234.853f,63.839f);
    }
    void summonedCreatureDespawn(LocalRealmNpc& s) override {std::erase(adds,s.guid);}
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||id<1||id>4)return;
        if(!spawnedAdds) {
            if(id==1){summon(kWarden,2038.549f,273.303f,63.420f,5.30f,kLocalSummonManual,0);summon(kVeteran,2032.810f,269.416f,63.561f,5.30f,kLocalSummonManual,0);}
            else if(id==2) {
                self->npcMountOverride=0;self->npcMountSet=true;self->npcWalking=true;
                for(const auto s:adds)if(auto* m=creatureUnit(s))m->npcWalking=true;
                if(auto* mount=summon(kMount,2049.12f,252.31f,62.855f,self->orientation,kLocalSummonManual,0))
                    g.npcSetUnitFlags(*mount,kLocalUnitFlagImmuneToNpc|kLocalUnitFlagNotSelectable,true);
                spawnedAdds=true;
            }
        }
        if(id<4){g.npcMovePoint(me(),id+1,kPath[id][0],kPath[id][1],kPath[id][2]);return;}
        enterMs=500;attackMs=8000; // movespline Finalized: Talk(SAY_ENTER, 500ms), the attack 8 s later
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        doCastSelf(kDevotionAura);
        scheduler.schedule(15000,[this](LocalTaskContext& c){doCastSelf(kHolyLight);c.repeat(20000);})
            .schedule(6000,[this](LocalTaskContext& c){if(urand(0,99)<33)talk(kSayTaunt);doCastSelf(kCleanse);c.repeat(10000);})
            .schedule(20000,[this](LocalTaskContext& c){doCastVictim(kHammerOfJustice);c.repeat(30000);});
        // Holy Shield at 10 s (30 s) is left out: the generator refuses 31904 (its proc definition).
        if(isHeroic())scheduler.schedule(1000,[this](LocalTaskContext& c){doCastSelf(38385);c.repeat(20000);}); // 4.1707 IsHeroic(): Consecration 38385 at 1 s (20 s)
    }
    void killedUnit(uint64_t) override {talk(kSaySlay);}
    void justDied(uint64_t) override {
        _justDied();talk(kSayDeath);
        if(!self->instanceId)return;
        g.oldHillsbradSetData(self->instanceId,OldHillsbradInstance::kDataEscortProgress,OldHillsbradInstance::kProgressSkarlocKilled);
        g.oldHillsbradSetData(self->instanceId,OldHillsbradInstance::kDataThrallAddFlag,0);
    }
    void updateAI(uint32_t diff) override {
        if(enterMs){if(enterMs<=diff){enterMs=0;talk(kSayEnter);}else enterMs-=diff;}
        if(attackMs) {
            if(attackMs<=diff) {
                attackMs=0;
                setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);setInCombatWithZone();
                for(const auto s:std::vector<uint64_t>(adds))if(auto* m=creatureUnit(s);m&&m->entry!=kMount&&!m->dead) {
                    g.npcSetUnitFlags(*m,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);g.smartSetInCombatWithZone(*m,0.f,players());
                }
            } else attackMs-=diff;
        }
        if(!updateVictim())return;
        scheduler.update(diff);
        if(casting())return;
        doMeleeAttackIfReady();
    }
};

// port 18096 boss_epoch_hunter Kalimdor/CavernsOfTime/EscapeFromDurnholdeKeep/boss_epoch_hunter.cpp
/// 4.1480 boss_epoch_hunter: engaged - his line, Sand Breath at the tank at 8 s (20 s; its line at 50 %), Impending Death at the
/// tank at 2 s (30 s), Magic Disruption Aura at 20 s (30 s), Wing Buffet at 14 s (30 s); a character's kill has his slay line.
/// Death (not by himself): his line, ENCOUNTER_PROGRESS_EPOCH_KILLED and Taretha's DoAction (her walk to Thrall).
struct PortEpochHunter : LocalBossAI {
    enum : uint32_t { kSandBreath=31914, kImpendingDeath=31916, kMagicDisruptionAura=33834, kWingBuffet=31475 };
    enum : uint8_t { kSayAggro=5, kSaySlay=6, kSayBreath=7, kSayDeath=8 };
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();talk(kSayAggro);
        scheduler.schedule(8000,[this](LocalTaskContext& c){if(urand(0,99)<50)talk(kSayBreath);doCastVictim(kSandBreath);c.repeat(20000);})
            .schedule(2000,[this](LocalTaskContext& c){doCastVictim(kImpendingDeath);c.repeat(30000);})
            .schedule(20000,[this](LocalTaskContext& c){doCastSelf(kMagicDisruptionAura);c.repeat(30000);})
            .schedule(14000,[this](LocalTaskContext& c){doCastSelf(kWingBuffet);c.repeat(30000);});
    }
    void killedUnit(uint64_t victim) override {if(playerUnit(victim))talk(kSaySlay);}
    void justDied(uint64_t killer) override {
        if(killer==guid)return;
        _justDied();talk(kSayDeath);
        if(!self->instanceId)return;
        g.oldHillsbradSetData(self->instanceId,OldHillsbradInstance::kDataEscortProgress,OldHillsbradInstance::kProgressEpochKilled);
        if(auto* t=g.instanceCreature(OldHillsbradInstance::kMap,self->instanceId,OldHillsbradInstance::kTaretha))doActionOf(*t,int32_t(entry));
    }
};

// ---------------------------------------------------------------- 4.1483 The Culling of Stratholme
// Normal difficulty (the IsHeroic() parts - the Infinite Corruptor, the Guardian of Time timer, Salramm's Curse of Twisted
// Faith - are left out); every other deviation is named at its port. The instance part is instance_culling_of_stratholme in
// local_instance_ports.inc.

/// 4.1483 the shared parts of culling_of_stratholme.cpp's ports: a creature's DoAction - its port's, else its SmartAI's
/// ACTION_DONE rows (Sergeant Morigan, Jena Anderson and Bartleby Battson are SmartAI creatures).
struct CullingCommon {
    static void doActionOn(LocalCreatureAI& ai,LocalRealmNpc& m,int32_t action) {
        if(m.dead)return;
        if(auto* port=ai.g.bindAI(m,ai.players())){port->doAction(action);return;}
        ai.g.smartFireEvents(m,kLocalSmartEventActionDone,0,ai.players(),uint32_t(action),0,0);
    }
    /// Unit::SetImmuneToAll.
    static void setImmuneToAll(LocalCreatureAI& ai,LocalRealmNpc& m,bool on){ai.g.npcSetUnitFlags(m,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,on);}
};

// port 26499 npc_arthas Kalimdor/CavernsOfTime/CullingOfStratholme/culling_of_stratholme.cpp
/// 4.1483 npc_arthas (npc_escortAI, the 57-point script_waypoint path). Gossip, while he has his gossip flag, by the instance's
/// state: COS_PROGRESS_FINISHED_INTRO menu 9653 (text 13076), REACHED_TOWN_HALL 9680 (13125, its option opens 9681 / 13126),
/// KILLED_EPOCH 9695 (13177), LAST_CITY 9696 (13179), BEFORE_MALGANIS 9676 (13287); each final option runs its DoAction and
/// clears the gossip flag. The event (ACTION_START_EVENT from the instance): Uther, Jaina and three Lordaeron Knights come, the
/// talk on the hill (points 0 and 1), the knights, Uther and Jaina leave, his line in front of the bridge (3, Uther, Jaina and
/// the knights gone) and the city reached (8: COS_PROGRESS_FINISHED_INTRO, his gossip). The city (ACTION_START_CITY): the two
/// citizens, their lines and his Crusader Strike at them (10, 11), Mal'Ganis appearing with Mal'Ganis Appear and infecting the
/// citizens within 20 yd, his lines and leave, COS_PROGRESS_FINISHED_CITY_INTRO and 20 s later the waves: eight groups of four
/// (WavesLocations, one table row back from the sixth wave on), Meathook after the fourth and Salramm after the ninth,
/// each group summoned once its four died (SummonedCreatureDies while the state is between FINISHED_INTRO and
/// REACHED_TOWN_HALL); Salramm's death (the instance's COS_PROGRESS_KILLED_SALRAMM) sends him on to the Town Hall (20:
/// REACHED_TOWN_HALL, his gossip). The Town Hall (ACTION_START_TOWN_HALL): the agitated citizens and the citizen at the door,
/// their lines, his Crusader Strike, the three turning into the Infinite Hunter, Agent and Adversary; the time rifts' infinite
/// dragonkin on the upper floor (26, 29, 31 - RiftAndSpawnsLocations, each fight awaited before he goes on), Chrono-Lord Epoch
/// out of his rift, his talk and fight; COS_PROGRESS_KILLED_EPOCH and his gossip. The secret passage (ACTION_START_SECRET_PASSAGE):
/// the bookshelf gate opened at 36, LAST_CITY at 45 (his gossip), the burning city's lines (47, 48, 53), BEFORE_MALGANIS at 54
/// (his gossip). Mal'Ganis (ACTION_START_MALGANIS): his summons gone, Mal'Ganis immune and not attackable at his final spot,
/// the walk to him (55: his line, 7 s later Mal'Ganis attackable and in combat with him). ACTION_KILLED_MALGANIS (Mal'Ganis's
/// killing blow, his port): the evade, the Royal Escort credit (31006) for the first character inside and its group, 22 s later
/// his line and the walk on, at 56 his last line, COS_PROGRESS_FINISHED, the city entrance gate opened, 10 s later out of
/// sight. Fights: Exorcism at a random target at 7-14 s (7-14 s), Holy Light below 40 % (checked each second from 2 s). Reset:
/// his summons gone, the gossip flag cleared, Reposition (DATA_ARTHAS_REPOSITION 1) and from COS_PROGRESS_FINISHED_INTRO the
/// path restarted paused at the stop of the state (ReorderInstance: the waves picked up again). Death: his summons gone,
/// DATA_ARTHAS_REPOSITION 2. Deviations: his aura at the engagement (Arthas Aura 52442, an area aura of the friends) is refused
/// by the generator and not cast; the menus' options are sent with their database text by the port; the facings (SetTarget,
/// SetFacingToObject of the Invisible Stalker he summons only to face it) play as SetFacingTo without the client's facing
/// packet, the stalker not summoned; the citizens' flight from Mal'Ganis (MoveFleeing) and the players' points of interest
/// (SendPointOfInterest of the wave) are not run; a creature's spell hit on another creature is not reported to its port, so
/// his Crusader Strike's hit is handed to the citizen's port after the cast. P16 ReorderInstance's DATA_SHOW_INFINITE_TIMER 1 (the
/// instance port's heroic Guardian of Time).
struct PortArthasCos : LocalEscortAI {
    enum : uint32_t { kArthasAura=52442, kExorcism=52445, kHolyLight=52444, kMalganisAppear=51908, kCrusaderStrike=50773,
                      kRisenZombie=27737, kDevouringGhoul=28249, kDarkNecromancer=28200, kTombStalker=28199, kCryptFiend=27734,
                      kBileGolem=28201, kEnragingGhoul=27729, kPatchworkConstruct=27736, kInfiniteAdversary=27742, kInfiniteHunter=27743,
                      kInfiniteAgent=27744, kHorseEscort=27746, kCityMan=28167, kCityMan2=28169, kCityMan3=31126, kCityMan4=31127,
                      kJaina=26497, kUther=26528, kMeathook=26529, kSalramm=26530, kEpoch=26532, kMalganis=26533, kTimeRift=28409,
                      kRoyalEscortCredit=31006,
                      kActionStartEvent=1, kActionStartCity=2, kActionKilledSalramm=3, kActionStartTownHall=4, kActionStartSecretPassage=5,
                      kActionStartLastCity=6, kActionStartMalganis=8, kActionKilledMalganis=9, kActionInfectCitizen=1, kActionForceChangeLock=2,
                      kPointChronos=1, evCombatExorcism=1, evCombatHealthCheck=2, evPhase1=100, evPhase2=200, evPhase3=300, evPhase5=500 };
    enum : uint8_t { kSay101=0, kSay103=1, kSay104=2, kSay106=3, kSay108=4, kSay110=5, kSay112=6, kSay114=7, kSay116=8, kSay118=9,
                     kSay201=10, kSay203=11, kSay205=12, kSay208=13, kSay209=14, kSay210=15, kSay301=16, kSay303=17, kSay304=18,
                     kSay306=19, kSay307=20, kSay308=21, kSay309=22, kSay311=24, kSay312=25, kSay313=26, kSay315=27,
                     kSay401=28, kSay402=29, kSay403=30, kSay404=31, kSay405=32, kSay406=33, kSay407=34, kSay501=35, kSay502=36,
                     kSay503=37, kSay504=38, kSay305_1=39,
                     kMalganisSay206=0, kMalganisSay207=1, kEpochSay314=0, kUtherSay102=0, kUtherSay105=1, kUtherSay107=2,
                     kUtherSay109=3, kUtherSay111=4, kUtherSay115=5, kJainaSay113=0, kJainaSay117=1, kCitymanSay202=0,
                     kCitymanSay204_1=0, kCrazymanSay204=1, kDrakonianSay302=0, kDrakonianSay305=1 };
    // EventPos (culling_of_stratholme.h), by EventPositions.
    static constexpr float kEventPos[25][4]={
        {1813.298f,1283.578f,142.326f,3.878161f},{1809.46f,1286.05f,142.62f,4.8f},{1795.76f,1271.54f,140.61f,0.21f},
        {1895.48f,1292.66f,143.706f,0.023475f},{1788.38f,1273.7f,140.15f,0.2f},{1788.76f,1271.54f,140.62f,0.21f},
        {1788.74f,1267.38f,140.18f,0.11f},{1897.6f,1285.5f,143.44f,0.32f},{1888.56f,1289.95f,143.8f,0.01f},
        {1888.94f,1285.41f,143.69f,0.08f},{1889.55f,1279.95f,143.62f,0.1f},{1751.9f,1262.45f,137.62f,3.35f},
        {2091.977f,1275.021f,140.757f,0.558f},{2093.514f,1275.842f,140.408f,3.801f},{2089.04f,1277.98f,140.85f,2.35f},
        {2117.349f,1288.624f,136.271f,1.37f},{2351.45f,1197.81f,130.45f,3.83f},{2351.45f,1197.81f,130.45f,3.83f},
        {2398.14f,1207.81f,134.04f,5.15f},{2403.22f,1205.54f,134.04f,3.31f},{2400.82f,1201.69f,134.01f,1.53f},
        {2463.131f,1115.391f,152.473f,3.41f},{2451.809f,1112.901f,149.220f,3.36f},{2329.07f,1276.98f,132.68f,4.0f},
        {2298.25f,1500.56f,128.37f,4.95f}};
    enum : uint32_t { kPosUther=2, kPosJaina=3, kPosHorse1=4, kDstUther=7, kDstHorse1=8, kPosRetreat=11, kPosTownCityman1=12,
                      kPosTownCityman2=13, kDstCityman=14, kPosMalganis=15, kPosMeathook=16, kPosSalramm=17, kPosHallCityman1=18,
                      kPosHallCityman2=19, kPosHallCityman3=20, kPosEpoch=21, kDstEpoch=22, kPosMalganisFinal=24 };
    struct WaveSpawn { uint32_t entry; float x,y,z,o; };
    static constexpr WaveSpawn kWaves[8][4]={
        {{kRisenZombie,2164.698975f,1255.392944f,135.040878f,0.490202f},{kRisenZombie,2183.501465f,1263.079102f,134.859055f,3.169981f},
         {kDevouringGhoul,2177.512939f,1247.313843f,135.846695f,1.696574f},{kDevouringGhoul,2171.991943f,1246.615845f,135.745026f,1.696574f}},
        {{kDevouringGhoul,2254.434326f,1163.427612f,138.055038f,2.077358f},{kDevouringGhoul,2254.703613f,1158.867798f,138.212234f,2.345532f},
         {kDevouringGhoul,2257.615723f,1162.310913f,138.091202f,2.077358f},{kDarkNecromancer,2258.258057f,1157.250732f,138.272873f,2.387766f}},
        {{kTombStalker,2348.120117f,1202.302490f,130.491104f,4.698538f},{kDevouringGhoul,2352.863525f,1207.819092f,130.424271f,4.949865f},
         {kDevouringGhoul,2343.593750f,1207.915039f,130.781311f,4.321547f},{kDarkNecromancer,2348.257324f,1212.202515f,130.670135f,4.450352f}},
        {{kTombStalker,2139.825195f,1356.277100f,132.199615f,5.820131f},{kDevouringGhoul,2137.073486f,1362.464844f,132.271637f,5.820131f},
         {kDevouringGhoul,2134.075684f,1354.148071f,131.885864f,5.820131f},{kDarkNecromancer,2133.302246f,1358.907837f,132.037689f,5.820131f}},
        {{kDarkNecromancer,2164.698975f,1255.392944f,135.040878f,0.490202f},{kDevouringGhoul,2183.501465f,1263.079102f,134.859055f,3.169981f},
         {kTombStalker,2177.512939f,1247.313843f,135.846695f,1.696574f},{kCryptFiend,2171.991943f,1246.615845f,135.745026f,1.696574f}},
        {{kBileGolem,2349.701660f,1188.436646f,130.428864f,3.908642f},{kDevouringGhoul,2349.909180f,1194.582642f,130.417816f,3.577001f},
         {kEnragingGhoul,2354.662598f,1185.692017f,130.552032f,3.577001f},{kEnragingGhoul,2354.716797f,1191.614380f,130.539810f,3.577001f}},
        {{kPatchworkConstruct,2145.212891f,1355.288086f,132.288773f,6.004838f},{kDarkNecromancer,2137.078613f,1357.612671f,132.173340f,6.004838f},
         {kEnragingGhoul,2139.402100f,1352.541626f,132.127518f,5.812850f},{kEnragingGhoul,2142.408447f,1360.760620f,132.321564f,5.812850f}},
        {{kDevouringGhoul,2172.686279f,1259.618164f,134.391754f,1.865499f},{kCryptFiend,2177.649170f,1256.061157f,135.096512f,1.849572f},
         {kPatchworkConstruct,2170.782959f,1253.594849f,134.973022f,1.849572f},{kDarkNecromancer,2175.595703f,1249.041992f,135.603531f,1.849572f}}};
    static constexpr WaveSpawn kRifts[5][5]={
        {{kTimeRift,2431.790039f,1190.670044f,148.076004f,0.187923f},{kInfiniteAdversary,2433.857910f,1185.612061f,148.075974f,4.566168f},
         {kInfiniteAdversary,2437.577881f,1188.241089f,148.075974f,0.196999f},{kInfiniteAgent,2437.165527f,1192.294922f,148.075974f,0.169247f},
         {kInfiniteHunter,2434.989990f,1197.679565f,148.075974f,0.715971f}},
        {{kTimeRift,2403.954834f,1178.815430f,148.075943f,4.966126f},{kInfiniteAgent,2403.676758f,1171.495850f,148.075607f,4.902797f},
         {kInfiniteHunter,2407.691162f,1172.162720f,148.075607f,4.963010f},{0,0,0,0,0},{0,0,0,0,0}},
        {{kTimeRift,2414.217041f,1133.446167f,148.076050f,1.706972f},{kInfiniteAdversary,2416.024658f,1139.456177f,148.076431f,1.752129f},
         {kInfiniteHunter,2410.866699f,1139.680542f,148.076431f,1.752129f},{0,0,0,0,0},{0,0,0,0,0}},
        {{kTimeRift,2433.081543f,1099.869751f,148.076157f,1.809509f},{kInfiniteAdversary,2426.947998f,1107.471680f,148.076019f,1.877580f},
         {kInfiniteHunter,2432.944580f,1108.896362f,148.208160f,2.199241f},{0,0,0,0,0},{0,0,0,0,0}},
        {{kTimeRift,2444.077637f,1114.366089f,148.076157f,3.049565f},{kInfiniteAdversary,2438.190674f,1118.368164f,148.076172f,3.139232f},
         {kInfiniteAgent,2435.861328f,1113.402954f,148.169327f,2.390271f},{0,0,0,0,0},{0,0,0,0,0}}};
    LocalBossEventMap combatEvents;std::vector<uint64_t> summons;bool eventInRun=false;uint8_t waveGroupId=0,waveKillCount=0,timeRiftId=0;
    using LocalEscortAI::LocalEscortAI;
    uint32_t progress(){return self->instanceId?g.cullingData(self->instanceId,CullingInstance::kDataArthasEvent):0u;}
    void setProgress(uint32_t p){if(self->instanceId)g.cullingSetData(self->instanceId,CullingInstance::kDataArthasEvent,p);}
    bool inCombat(){return self->targetGuid||engaged();}
    void flags(uint32_t add,uint32_t remove){g.npcSetFlags(me(),(g.npcEffectiveFlags(me())|add)&~remove);}
    void faceTo(float x,float y){setFacing(std::atan2(y-self->y,x-self->x));}
    /// GetEventNpc: the first of his summons of the entry still in the world.
    LocalRealmNpc* eventNpc(uint32_t e) {
        std::erase_if(summons,[&](uint64_t s){auto* m=creatureUnit(s);return !m||m->npcUnsummoned||m->npcDespawned;});
        for(const auto s:summons)if(auto* m=creatureUnit(s);m&&m->entry==e)return m;
        return nullptr;
    }
    void despawnAll(){for(const auto s:std::vector<uint64_t>(summons))if(auto* m=creatureUnit(s))despawnOrUnsummon(*m);summons.clear();}
    void despawnEntry(uint32_t e){for(const auto s:std::vector<uint64_t>(summons))if(auto* m=creatureUnit(s);m&&m->entry==e)despawnOrUnsummon(*m);}
    void next(uint32_t current,uint32_t ms){events.schedule(current+1,ms);} // ScheduleNextEvent
    LocalRealmNpc* summonAt(uint32_t e,uint32_t pos,uint8_t type=kLocalSummonManual,uint32_t ms=0) {
        const auto& p=kEventPos[pos];return summon(e,p[0],p[1],p[2],p[3],type,ms);
    }
    /// npc_escortAI::SetNextWaypoint(pointId, false).
    void setNextWaypoint(uint32_t point) {
        const auto path=localScriptWaypoints(entry);waypointList.assign(path.first,path.second);
        for(size_t i=0;i<waypointList.size();++i)if(waypointList[i].point==point){currentWP=i;return;}
    }
    /// His Crusader Strike at a citizen, its hit handed to the citizen's port (see the deviations).
    void crusaderStrike(LocalRealmNpc& cityman) {
        const uint64_t id=cityman.guid;
        castSpell(id,kCrusaderStrike,true);
        if(auto* m=creatureUnit(id);m&&!m->dead)g.creatureAISpellHit(*m,guid,kCrusaderStrike,players());
    }
    /// Unit::SetInCombatWithZone and AddThreat(me) on a summon: it turns on Arthas.
    void engageSummon(LocalRealmNpc& m){m.npcReactState=2;g.smartSetInCombatWithZone(m,0.f,players());attackStart(m,guid);}
    void page(LocalRealmPlayer& p,uint32_t menu,uint32_t text,const char* option) {
        p.gossip.npcGuid=guid;p.gossip.menuId=menu;p.gossip.options.clear();p.gossip.offeredQuestId=0;p.gossip.questMenu=false;
        if(option){LocalGossipShownOption shown;shown.id=0;shown.icon=0;shown.type=1;shown.text=option;p.gossip.options.push_back(std::move(shown));}
        p.gossip.textId=text;g.gossipTouch(p);
    }
    bool gossipHello(uint64_t player) override {
        auto* p=playerUnit(player);if(!p||!self->instanceId)return false;
        switch(progress()) {
            case CullingInstance::kProgressFinishedIntro:page(*p,9653,13076,"Yes, my Prince. We are ready.");break;
            case CullingInstance::kProgressReachedTownHall:page(*p,9680,13125,"We're only doing what is best for Lordaeron, your Highness.");break;
            case CullingInstance::kProgressKilledEpoch:page(*p,9695,13177,"I'm ready.");break;
            case CullingInstance::kProgressLastCity:page(*p,9696,13179,"For Lordaeron!");break;
            case CullingInstance::kProgressBeforeMalganis:page(*p,9676,13287,"I'm ready to battle the dreadlord, sire.");break;
            default:break;
        }
        return true;
    }
    void gossipSelect(uint64_t player,uint32_t menu,uint32_t) override {
        auto* p=playerUnit(player);if(!p||!(g.npcEffectiveFlags(me())&0x1u))return;
        int32_t action=0;
        switch(menu) {
            case 9653:action=kActionStartCity;break;
            case 9680:page(*p,9681,13126,"Lead the way, Prince Arthas.");return; // GOSSIP_ACTION_INFO_DEF + 2
            case 9681:action=kActionStartTownHall;break;
            case 9695:action=kActionStartSecretPassage;break;
            case 9696:action=kActionStartLastCity;break;
            case 9676:action=kActionStartMalganis;break;
            default:return;
        }
        doAction(action);
        flags(0,0x1u); // RemoveNpcFlag(UNIT_NPC_FLAG_GOSSIP)
        g.gossipClose(*p);
    }
    void justDied(uint64_t) override {
        despawnAll();removeEscortState(kStateEscorting);
        if(self->instanceId)g.cullingSetData(self->instanceId,CullingInstance::kDataArthasReposition,2);
    }
    void justSummoned(LocalRealmNpc& s) override {if(std::find(summons.begin(),summons.end(),s.guid)==summons.end())summons.push_back(s.guid);}
    void summonedCreatureDespawn(LocalRealmNpc& s) override {std::erase(summons,s.guid);}
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {
        const uint32_t data=progress();
        if(data>CullingInstance::kProgressFinishedIntro&&data<CullingInstance::kProgressReachedTownHall)sendNextWave(s.entry);
    }
    void doAction(int32_t param) override {
        switch(param) {
            case kActionStartEvent:eventInRun=true;events.schedule(evPhase1,0);break;
            case kActionStartCity:
                talk(kSay201);events.schedule(evPhase2,12000);setWalk(true);eventInRun=true;
                summonAt(kCityMan,kPosTownCityman1);summonAt(kCityMan2,kPosTownCityman2);
                break;
            case kActionKilledSalramm:waveGroupId=10;eventInRun=true;setWalk(false);events.schedule(evPhase2+9,10000);break;
            case kActionStartTownHall: {
                talk(kSay301);setEscortPaused(false);setWalk(true);
                static constexpr uint32_t kHall[3][2]={{kCityMan3,kPosHallCityman1},{kCityMan4,kPosHallCityman2},{kCityMan,kPosHallCityman3}};
                for(const auto& h:kHall)if(auto* cr=summonAt(h[0],h[1]))doActionOf(*cr,kActionForceChangeLock);
                break;
            }
            case kActionStartSecretPassage:talk(kSay401);setEscortPaused(false);setWalk(true);break;
            case kActionStartLastCity:talk(kSay404);setEscortPaused(false);setWalk(false);break;
            case kActionStartMalganis:
                despawnAll();
                if(auto* cr=summonAt(kMalganis,kPosMalganisFinal)) {
                    CullingCommon::setImmuneToAll(*this,*cr,true);g.npcSetUnitFlags(*cr,kLocalUnitFlagNonAttackable,true);
                }
                talk(kSay501);setEscortPaused(false);setWalk(false);
                break;
            case kActionKilledMalganis: {
                enterEvadeModeOf(me());eventInRun=true;events.schedule(evPhase5+1,22000);setFacing(1.84f); // EnterEvadeMode at the tick
                // RewardPlayerAndGroupAtEvent(31006) of the map's first character: its group in reach.
                LocalRealmPlayer* first=nullptr;
                for(auto* p:players())if(p&&p->mapId==self->mapId&&p->instanceId==self->instanceId){first=p;break;}
                if(first) {
                    const auto group=g.partyOf(first->guid);
                    for(auto* member:players())if(member&&(member==first||(group&&g.partyOf(member->guid)==group&&!member->dead&&member->mapId==first->mapId&&
                        member->instanceId==first->instanceId&&distance2(member->x,member->y,member->z,first->x,first->y,first->z)<=74.f*74.f)))
                        g.npcKillCredit(*member,kRoyalEscortCredit);
                }
                break;
            }
            default:break;
        }
    }
    void reset() override {
        events.reset();combatEvents.reset();despawnAll();
        eventInRun=false;waveGroupId=0;waveKillCount=0;timeRiftId=0;
        flags(0,0x1u);
        if(!self->instanceId)return;
        g.cullingSetData(self->instanceId,CullingInstance::kDataArthasReposition,1);
        const uint32_t data=progress();
        if(data>=CullingInstance::kProgressFinishedIntro)reorderInstance(data);
    }
    void waypointReached(uint32_t point) override {
        switch(point) {
            case 0:case 1:case 9:case 23:setEscortPaused(true);eventInRun=true;break;
            case 3:setWalk(false);talk(kSay118);despawnAll();break; // Uther, Jaina and the knights
            case 8:
                flags(0x1u,0);setEscortPaused(true);setProgress(CullingInstance::kProgressFinishedIntro);
                faceTo(2026.469f,1287.088f); // the Invisible Stalker's spot
                break;
            case 10:if(auto* cityman=eventNpc(kCityMan)){talkBy(*cityman,kCrazymanSay204);crusaderStrike(*cityman);}break;
            case 11:
                if(auto* cityman=eventNpc(kCityMan2)){talkBy(*cityman,kCitymanSay204_1);crusaderStrike(*cityman);}
                setReactState(1);setEscortPaused(true);eventInRun=true;break;
            case 20:setProgress(CullingInstance::kProgressReachedTownHall);flags(0x1u,0);setWalk(true);setEscortPaused(true);break;
            case 22:events.schedule(evPhase3,0);eventInRun=true;setEscortPaused(true);break;
            case 26:setEscortPaused(true);eventInRun=true;spawnTimeRift();talk(kSay307);break;
            case 29:spawnTimeRift();spawnTimeRift();talk(kSay309);setEscortPaused(true);eventInRun=true;break;
            case 31:setWalk(true);spawnTimeRift();spawnTimeRift();talk(kSay312);setEscortPaused(true);eventInRun=true;break;
            case 34:talk(kSay402);break;
            case 35:talk(kSay403);break;
            case 36:
                setWalk(false);
                if(self->instanceId)g.instanceHandleGameObject(CullingInstance::kMap,self->instanceId,CullingInstance::kShkafGate,true);
                break;
            case 45:setWalk(false);flags(0x1u,0);setEscortPaused(true);setProgress(CullingInstance::kProgressLastCity);break;
            case 47:setWalk(true);talk(kSay405);break;
            case 48:setWalk(false);talk(kSay406);break;
            case 53:talk(kSay407);break;
            case 54:setProgress(CullingInstance::kProgressBeforeMalganis);flags(0x1u,0);setEscortPaused(true);break;
            case 55:talk(kSay502);events.schedule(evPhase5,7000);setEscortPaused(true);eventInRun=true;break;
            case 56:setEscortPaused(true);eventInRun=true;break;
            default:break;
        }
    }
    void moveTo(LocalRealmNpc& m,uint32_t pos,bool walk){if(walk)m.npcWalking=true;const auto& d=kEventPos[pos];g.npcMovePoint(m,0,d[0],d[1],d[2]);}
    void updateAI(uint32_t diff) override {
        LocalEscortAI::updateAI(diff);
        if(!eventInRun)return;
        events.update(diff);
        const uint32_t current=events.execute();
        switch(current) {
            case evPhase1: {
                setWalk(true);
                summonAt(kJaina,kPosJaina,kLocalSummonDead,180000);
                if(auto* uther=summonAt(kUther,kPosUther,kLocalSummonDead,180000)){moveTo(*uther,kDstUther,false);faceTo(uther->x,uther->y);}
                for(uint32_t i=0;i<3;++i)if(auto* horse=summonAt(kHorseEscort,kPosHorse1+i,kLocalSummonDead,180000))moveTo(*horse,kDstHorse1+i,false);
                next(current,4000);break;
            }
            case evPhase1+1:setWalk(true);start(true,0,0);despawnAtEnd=false;despawnAtFar=false;next(current,9000);break;
            case evPhase1+2:talk(kSay101);next(current,2000);break;
            case evPhase1+3:if(auto* u=eventNpc(kUther))talkBy(*u,kUtherSay102);next(current,8000);break;
            case evPhase1+4:setEscortPaused(false);eventInRun=false;talk(kSay103);next(current,2000);break;
            case evPhase1+5:talk(kSay104);next(current,10000);break;
            case evPhase1+6:if(auto* u=eventNpc(kUther))talkBy(*u,kUtherSay105);next(current,1000);break;
            case evPhase1+7:talk(kSay106);next(current,4000);break;
            case evPhase1+8:if(auto* u=eventNpc(kUther))talkBy(*u,kUtherSay107);next(current,6000);break;
            case evPhase1+9:talk(kSay108);next(current,4000);break;
            case evPhase1+10:if(auto* u=eventNpc(kUther))talkBy(*u,kUtherSay109);next(current,8000);break;
            case evPhase1+11:talk(kSay110);next(current,4000);break;
            case evPhase1+12:if(auto* u=eventNpc(kUther))talkBy(*u,kUtherSay111);next(current,4000);break;
            case evPhase1+13:talk(kSay112);next(current,11000);break;
            case evPhase1+14:if(auto* j=eventNpc(kJaina))talkBy(*j,kJainaSay113);next(current,2500);break;
            case evPhase1+15:talk(kSay114);next(current,9000);break;
            case evPhase1+16:if(auto* u=eventNpc(kUther))talkBy(*u,kUtherSay115);next(current,4000);break;
            case evPhase1+17:
                for(const auto s:std::vector<uint64_t>(summons))if(auto* m=creatureUnit(s);m&&m->entry==kHorseEscort)moveTo(*m,kPosRetreat,false);
                next(current,1000);break;
            case evPhase1+18:if(auto* u=eventNpc(kUther))moveTo(*u,kPosRetreat,true);next(current,1000);break;
            case evPhase1+19:if(auto* j=eventNpc(kJaina))moveTo(*j,kPosRetreat,true);talk(kSay116);next(current,2000);break;
            case evPhase1+20:if(auto* j=eventNpc(kJaina)){g.npcMoveIdle(*j);talkBy(*j,kJainaSay117);}next(current,2000);break;
            case evPhase1+21:if(auto* j=eventNpc(kJaina))moveTo(*j,kPosRetreat,true);despawnEntry(kHorseEscort);next(current,4000);break;
            case evPhase1+22:setEscortPaused(false);eventInRun=false;break; // the next event comes from the gossip
            // After the first gossip (point 8).
            case evPhase2:setEscortPaused(false);eventInRun=false;next(current,1000);break;
            case evPhase2+1:if(auto* c=eventNpc(kCityMan)){talkBy(*c,kCitymanSay202);moveTo(*c,kDstCityman,true);}next(current,9000);break;
            case evPhase2+2:talk(kSay203);setEscortPaused(false);eventInRun=false;next(current,1500);break;
            case evPhase2+3:faceTo(2081.447f,1287.770f);talk(kSay205);next(current,4000);break; // the Invisible Stalker's spot
            case evPhase2+4:
                if(auto* malganis=summonAt(kMalganis,kPosMalganis,kLocalSummonTimed,60000)) {
                    const uint64_t id=malganis->guid;
                    castSpellBy(*malganis,id,kMalganisAppear,true);
                    if(auto* m=creatureUnit(id)) {
                        talkBy(*m,kMalganisSay206);m->npcReactState=0;faceTo(m->x,m->y);
                        std::vector<uint64_t> citizens;
                        for(auto& c:g.npcs)if((c.entry==kCityMan||c.entry==kCityMan2)&&!c.npcDespawned&&!c.npcUnsummoned&&c.mapId==m->mapId&&
                            c.instanceId==m->instanceId&&distance2(c.x,c.y,c.z,m->x,m->y,m->z)<=20.f*20.f)citizens.push_back(c.guid);
                        for(const auto c:citizens)if(auto* cr=creatureUnit(c))doActionOf(*cr,kActionInfectCitizen); // MoveFleeing not run
                    }
                }
                next(current,12000);break;
            case evPhase2+5:if(auto* m=eventNpc(kMalganis))talkBy(*m,kMalganisSay207);next(current,15000);break;
            case evPhase2+6:if(auto* m=eventNpc(kMalganis)){faceTo(m->x,m->y);m->npcHidden=true;}talk(kSay208);next(current,11000);break;
            case evPhase2+7:
                despawnEntry(kMalganis);despawnEntry(kCityMan);despawnEntry(kCityMan2);
                talk(kSay209);setReactState(1);next(current,20000);
                setProgress(CullingInstance::kProgressFinishedCityIntro);
                break;
            case evPhase2+8:
                if(self->instanceId)g.cullingSetData(self->instanceId,CullingInstance::kDataStartWaves,1);
                summonNextWave();break;
            case evPhase2+9:talk(kSay210);eventInRun=false;setEscortPaused(false);break;
            // After point 22.
            case evPhase3:setReactState(2);next(current,1000);break;
            case evPhase3+1:setReactState(2);if(auto* c=eventNpc(kCityMan3))talkBy(*c,kDrakonianSay302);next(current,7000);break;
            case evPhase3+2:talk(kSay303);setEscortPaused(false);eventInRun=false;next(current,0);break;
            // After point 23.
            case evPhase3+3:setWalk(false);if(auto* c=eventNpc(kCityMan3))crusaderStrike(*c);next(current,2000);break;
            case evPhase3+4:talk(kSay304);next(current,2000);break;
            case evPhase3+5:if(auto* c=eventNpc(kCityMan3))talkBy(*c,kDrakonianSay305);next(current,1000);break;
            // The citizen trio turning into infinites as they enter the Town Hall.
            case evPhase3+6:
                if(auto* c=eventNpc(kCityMan)){g.npcUpdateTemplate(*c,kInfiniteHunter,false);c->health=c->maxHealth;CullingCommon::setImmuneToAll(*this,*c,true);c->npcReactState=0;}
                next(current,2000);break;
            case evPhase3+7:
                if(auto* c=eventNpc(kCityMan4)){g.npcUpdateTemplate(*c,kInfiniteAgent,false);c->health=c->maxHealth;CullingCommon::setImmuneToAll(*this,*c,true);c->npcReactState=0;}
                next(current,2000);break;
            case evPhase3+8:
                if(auto* c=eventNpc(kCityMan3)){g.npcUpdateTemplate(*c,kInfiniteAdversary,false);c->health=c->maxHealth;engageSummon(*c);}
                for(const uint32_t e:{uint32_t(kInfiniteAgent),uint32_t(kInfiniteHunter)})
                    if(auto* c=eventNpc(e)){CullingCommon::setImmuneToAll(*this,*c,false);engageSummon(*c);}
                next(current,2000);break;
            case evPhase3+9:
                if(inCombat()){events.repeat(1000);return;} // Arthas is fighting the infinites in the Town Hall
                despawnAll();talk(kSay305_1);setFacing(0.0f);next(current,5000);break;
            case evPhase3+10:talk(kSay306);next(current,5000);break;
            case evPhase3+11:setEscortPaused(false);eventInRun=false;next(current,1000);break;
            case evPhase3+12:
                if(inCombat()){events.repeat(1000);return;} // the first rift
                eventInRun=false;setEscortPaused(false);talk(kSay308);setFacing(3.14159265f);next(current,0);break;
            case evPhase3+13:
                if(inCombat()){events.repeat(1000);return;} // the second rifts
                eventInRun=false;setEscortPaused(false);talk(kSay311);setFacing(3.14159265f*3.f/2.f);next(current,0);break;
            case evPhase3+14:
                if(inCombat()){events.repeat(1000);return;} // the third rifts
                setFacing(3.14159265f/2.f);next(current,8000);break;
            case evPhase3+15:
                talk(kSay313);
                summonAt(kTimeRift,kPosEpoch,kLocalSummonTimed,20000);
                if(auto* cr=summonAt(kEpoch,kPosEpoch)) {
                    CullingCommon::setImmuneToAll(*this,*cr,true);g.npcSetUnitFlags(*cr,kLocalUnitFlagNonAttackable,true);
                    faceTo(cr->x,cr->y);moveTo(*cr,kDstEpoch,false);
                }
                next(current,3000);break;
            case evPhase3+16:if(auto* cr=eventNpc(kEpoch))talkBy(*cr,kEpochSay314);next(current,14000);break;
            case evPhase3+17:talk(kSay315);next(current,7000);break;
            case evPhase3+18:
                if(auto* cr=eventNpc(kEpoch)){CullingCommon::setImmuneToAll(*this,*cr,false);g.npcSetUnitFlags(*cr,kLocalUnitFlagNonAttackable,false);engageSummon(*cr);}
                next(current,1000);break;
            case evPhase3+19:
                if(inCombat()){events.repeat(1000);return;} // Epoch
                setProgress(CullingInstance::kProgressKilledEpoch);flags(0x1u,0);eventInRun=false;break;
            case evPhase5:
                if(auto* cr=eventNpc(kMalganis)) {
                    CullingCommon::setImmuneToAll(*this,*cr,false);g.npcSetUnitFlags(*cr,kLocalUnitFlagNonAttackable,false);
                    const uint64_t id=cr->guid;engageSummon(*cr);
                    if(auto* m=creatureUnit(id))g.npcAttackCreature(me(),*m,players()); // AttackStart(cr)
                }
                eventInRun=false;setEscortPaused(true);break;
            case evPhase5+1:talk(kSay503);setEscortPaused(false);eventInRun=false;next(current,5000);break;
            case evPhase5+2:
                setFacing(5.28f);talk(kSay504);
                if(self->instanceId) {
                    setProgress(CullingInstance::kProgressFinished);
                    g.instanceHandleGameObject(CullingInstance::kMap,self->instanceId,CullingInstance::kExitGate,true);
                }
                next(current,10000);break;
            case evPhase5+3:eventInRun=false;setVisible(false);break;
            default:break;
        }
    }
    void justEngagedWith(uint64_t) override {
        // DoCast(me, SPELL_ARTHAS_AURA): Arthas Aura (52442) is refused by the generator.
        combatEvents.reschedule(evCombatExorcism,urand(7000,14000));combatEvents.reschedule(evCombatHealthCheck,2000);
    }
    void updateEscortAI(uint32_t diff) override {
        if(!updateVictim())return;
        combatEvents.update(diff);
        if(casting())return;
        switch(combatEvents.execute()) {
            case evCombatExorcism:
                if(const uint64_t t=selectTarget(Select::Random,0))castSpell(t,kExorcism);
                combatEvents.repeat(urand(7000,14000));break;
            case evCombatHealthCheck:if(healthBelowPct(40))castSpell(guid,kHolyLight);combatEvents.repeat(1000);break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
    /// SummonNextWave: the group of the wave (one table row back from the sixth wave on).
    void summonNextWave() {
        waveKillCount=0;
        uint32_t table=waveGroupId;if(table>4)--table;
        if(table>=8)return;
        for(const auto& w:kWaves[table])summon(w.entry,w.x,w.y,w.z,w.o,kLocalSummonManual,0);
        LOG_INFO("[LOCAL_CREATURE_AI] culling of stratholme wave npc=",guid," group=",unsigned(waveGroupId));
    }
    void sendNextWave(uint32_t e) {
        if(!self->instanceId)return;
        if(e==kMeathook){waveKillCount=4;setProgress(CullingInstance::kProgressKilledMeathook);}
        else if(e==kSalramm){setProgress(CullingInstance::kProgressKilledSalramm);return;}
        if(++waveKillCount>=4) {
            ++waveGroupId;
            if(waveGroupId==4)summonAt(kMeathook,kPosMeathook);
            else if(waveGroupId==9)summonAt(kSalramm,kPosSalramm);
            else summonNextWave();
        }
    }
    /// SpawnTimeRift: the rift (10 s) and its infinites at the rift, each walking to its own point, in combat with the zone and
    /// Arthas, the first one his target.
    void spawnTimeRift() {
        if(timeRiftId>=5)return;
        const uint8_t count=timeRiftId==0?5:3;
        const auto& at=kRifts[timeRiftId][0];
        for(uint8_t i=0;i<count;++i) {
            const auto& w=kRifts[timeRiftId][i];
            auto* cr=summon(w.entry,at.x,at.y,at.z,at.o,kLocalSummonManual,0);if(!cr)continue;
            if(cr->entry==kTimeRift){cr->npcDespawnPending=true;cr->npcDespawnDelayMs=10000;continue;}
            const uint64_t id=cr->guid;
            if(i==1)if(auto* m=creatureUnit(id))g.npcAttackCreature(me(),*m,players()); // AttackStart(cr)
            if(auto* m=creatureUnit(id)){engageSummon(*m);g.npcMovePoint(*m,kPointChronos,w.x,w.y,w.z);}
        }
        ++timeRiftId;
    }
    void reorderInstance(uint32_t data) {
        setWalk(false);start(true,0,0);setEscortPaused(true);despawnAtEnd=false;
        switch(data) {
            case CullingInstance::kProgressFinishedIntro:setNextWaypoint(9);flags(0x1u,0);break;
            case CullingInstance::kProgressFinishedCityIntro:case CullingInstance::kProgressKilledMeathook:case CullingInstance::kProgressKilledSalramm:
                setNextWaypoint(12);setReactState(1);
                if(data==CullingInstance::kProgressFinishedCityIntro){eventInRun=true;events.reschedule(evPhase2+8,10000);}
                else if(data==CullingInstance::kProgressKilledMeathook){waveGroupId=4;sendNextWave(kMeathook);}
                else doAction(kActionKilledSalramm);
                break;
            case CullingInstance::kProgressReachedTownHall:setNextWaypoint(21);flags(0x1u,0);break;
            case CullingInstance::kProgressKilledEpoch:setNextWaypoint(32);flags(0x1u,0);break;
            case CullingInstance::kProgressLastCity:setNextWaypoint(46);flags(0x1u,0);break;
            case CullingInstance::kProgressBeforeMalganis:setNextWaypoint(55);flags(0x1u,0);break;
            default:break;
        }
        if(data>=CullingInstance::kProgressKilledEpoch&&self->instanceId)
            g.instanceHandleGameObject(CullingInstance::kMap,self->instanceId,CullingInstance::kShkafGate,true);
        if(self->instanceId)g.cullingSetData(self->instanceId,CullingInstance::kDataShowInfiniteTimer,1); // P16 (heroic with a running timer)
    }
};

// port 27827 npc_create_helper_cot Kalimdor/CavernsOfTime/CullingOfStratholme/culling_of_stratholme.cpp
/// 4.1483 npc_crate_helper (NullCreatureAI): the first Arcane Disruption (49590, the Arcane Disruptor's use) hitting it -
/// DATA_CRATE_COUNT, the Plagued Grain Crate (190095, a day) summoned where the Suspicious Grain Crate (190094) within 5 yd
/// stands, and its crate's role-play by the helper's spot (CratePos within 10 yd): Sergeant Morigan's, Roger Owens's, Jena
/// Anderson's or Bartleby Battson's ACTION_CRATE_DISPELLED (the nearest of the entry within 40 yd; Morigan, Jena and Bartleby are
/// SmartAI creatures without ACTION_DONE rows in this pin, Roger has no script), Malcolm Moore (27891) and Scruffy (27892)
/// summoned at their spots. Deviation: the suspicious crate stays (crate->Delete(): the realm cannot take an instance's catalog
/// object out of the world); the plagued crate stands at its spot with the suspicious crate's facing (its rotation quaternion is
/// not carried).
struct PortCrateHelperCot : LocalCreatureAI {
    enum : uint32_t { kArcaneDisruption=49590, kSuspiciousCrate=190094, kPlaguedCrate=190095, kSergeantMorigan=27877, kJenaAnderson=27885,
                      kMalcolmMoore=27891, kScruffy=27892, kRogerOwens=27903, kBartlebyBattson=27907, kActionCrateDispelled=1 };
    static constexpr float kCratePos[5][3]={{1570.92f,669.933f,102.309f},{1579.42f,621.446f,99.7329f},{1629.68f,731.367f,112.847f},
                                            {1628.98f,812.142f,120.689f},{1674.39f,872.307f,120.394f}};
    bool marked=false;
    using LocalCreatureAI::LocalCreatureAI;
    void initializeAI() override {sightAggro=false;setReactState(0);reset();}
    void updateAI(uint32_t) override {}
    void spellHit(uint64_t,uint32_t spell) override {
        if(spell!=kArcaneDisruption||marked)return;
        marked=true;
        if(self->instanceId)g.cullingSetData(self->instanceId,CullingInstance::kDataCrateCount,0);
        if(const auto* crate=findNearestGameObject(kSuspiciousCrate,5.f))
            g.summonObject(*self,kPlaguedCrate,crate->x,crate->y,crate->z,crate->orientation,86400u*1000u,false,0,0,players());
        startCrateRP();
    }
    void startCitizenRP(uint32_t e){if(auto* citizen=findNearestCreature(e,40.f))CullingCommon::doActionOn(*this,*citizen,kActionCrateDispelled);}
    void startCrateRP() {
        uint8_t crate=5;
        for(uint8_t i=0;i<5;++i)if(distance2(self->x,self->y,self->z,kCratePos[i][0],kCratePos[i][1],kCratePos[i][2])<10.f*10.f){crate=i;break;}
        switch(crate) {
            case 0:startCitizenRP(kSergeantMorigan);break;
            case 1:startCitizenRP(kRogerOwens);break;
            case 2:startCitizenRP(kJenaAnderson);break;
            case 3:
                summon(kMalcolmMoore,1604.988f,805.8108f,123.02908f,5.284211f,kLocalSummonManual,0);
                summon(kScruffy,1600.7809f,805.67804f,123.83765f,5.471606f,kLocalSummonManual,0);
                break;
            case 4:startCitizenRP(kBartlebyBattson);break;
            default:break;
        }
    }
};

// port 26527 npc_cos_chromie_start Kalimdor/CavernsOfTime/CullingOfStratholme/culling_of_stratholme.cpp
/// 4.1483 npc_cos_chromie_start: Dispelling Illusions (13149) taken, or her start menu's option chosen while the event has not
/// begun - DATA_SHOW_CRATES (the crates' world state, not kept); her "interfere" menu (9595) - the Arcane Disruptor (37888) for a
/// character without one (Summon Arcane Disruptor 49591, a serverside item creation); the skip menu (11277) - while the event has
/// not begun COS_PROGRESS_FINISHED_INTRO and Arthas reset (he takes his place before the city), and the character teleported
/// there (LeaderIntroPos2). The standard handling of the menus goes on (OnGossipSelect returns false).
struct PortChromieStart : LocalCreatureAI {
    enum : uint32_t { kQuestDispellingIllusions=13149, kArcaneDisruptor=37888, kMenuStart=9586, kMenuInterfere=9595, kMenuSkip=11277 };
    using LocalCreatureAI::LocalCreatureAI;
    void questAccept(uint64_t,uint32_t quest) override {
        if(quest==kQuestDispellingIllusions&&self->instanceId)g.cullingSetData(self->instanceId,CullingInstance::kDataShowCrates,1);
    }
    void gossipSelect(uint64_t player,uint32_t menu,uint32_t) override {
        auto* p=playerUnit(player);if(!p)return;
        switch(menu) {
            case kMenuStart:
                if(self->instanceId&&g.cullingData(self->instanceId,CullingInstance::kDataArthasEvent)==CullingInstance::kProgressNotStarted)
                    g.cullingSetData(self->instanceId,CullingInstance::kDataShowCrates,1);
                break;
            case kMenuInterfere:
                if(!g.localPlayerItemCount(*p,kArcaneDisruptor,false))addItem(*p,*g.content,kArcaneDisruptor,1);
                break;
            case kMenuSkip:
                if(!self->instanceId)break;
                if(g.cullingData(self->instanceId,CullingInstance::kDataArthasEvent)==CullingInstance::kProgressNotStarted) {
                    g.cullingSetData(self->instanceId,CullingInstance::kDataArthasEvent,CullingInstance::kProgressFinishedIntro);
                    if(auto* arthas=g.cullingArthas(self->instanceId)) {
                        auto* ai=g.bindAI(*arthas,players());if(!ai)ai=g.ensureCreatureAI(*arthas,players());
                        if(ai)ai->reset();
                    }
                }
                if(!p->dead&&!p->flight.active) { // Player::NearTeleportTo
                    const auto& pos=CullingInstance::kLeaderPos2;
                    p->x=pos[0];p->y=pos[1];p->z=pos[2];p->orientation=pos[3];p->transportEntry=0;p->portalCooldown=2;++p->positionRevision;
                    finishLocalTeleport(*p,*g.content);
                }
                break;
            default:break;
        }
    }
};

// port 27915 npc_cos_chromie_middle Kalimdor/CavernsOfTime/CullingOfStratholme/culling_of_stratholme.cpp
/// 4.1483 npc_cos_chromie_middle: A Royal Escort (13151) taken while the crates are found - COS_PROGRESS_START_INTRO (Arthas's
/// event). Hello: while the crates are found her default menu with her quests, else the quest list alone. Select: only while the
/// crates are found; the option of menu 9612 - COS_PROGRESS_START_INTRO; the standard handling goes on. Deviation: out of that
/// state the page is closed where the reference returns without an answer.
struct PortChromieMiddle : LocalCreatureAI {
    enum : uint32_t { kQuestRoyalEscort=13151, kMenuRecruit=9612 };
    using LocalCreatureAI::LocalCreatureAI;
    bool cratesFound(){return self->instanceId&&g.cullingData(self->instanceId,CullingInstance::kDataArthasEvent)==CullingInstance::kProgressCratesFound;}
    void questAccept(uint64_t,uint32_t quest) override {
        if(quest==kQuestRoyalEscort&&cratesFound())g.cullingSetData(self->instanceId,CullingInstance::kDataArthasEvent,CullingInstance::kProgressStartIntro);
    }
    bool gossipHello(uint64_t player) override {
        if(cratesFound())return false; // the default menu with the quests
        auto* p=playerUnit(player);if(!p)return true;
        p->gossip.npcGuid=guid;p->gossip.menuId=0;p->gossip.options.clear();p->gossip.offeredQuestId=0;
        p->gossip.questMenu=self->questGiver;p->gossip.textId=kLocalGossipDefaultText;g.gossipTouch(*p);
        return true;
    }
    void gossipSelect(uint64_t player,uint32_t menu,uint32_t) override {
        if(!cratesFound()){if(auto* p=playerUnit(player))g.gossipClose(*p);return;}
        if(menu==kMenuRecruit)g.cullingSetData(self->instanceId,CullingInstance::kDataArthasEvent,CullingInstance::kProgressStartIntro);
    }
};

// port 28167 npc_cos_stratholme_citizien Kalimdor/CavernsOfTime/CullingOfStratholme/culling_of_stratholme.cpp
/// 4.1483 npc_cos_stratholme_citizien (the Stratholme Citizens and Residents, the agitated ones): before the city intro ended
/// (or out of an instance) they wait 8 s after it before a character can infect them. Reset: no emote state, unlocked; away from
/// the Town Hall (20 yd of 2400, 1200, 135) once the city intro ended - gone after Salramm, else infected 3 s later. A character
/// within 15 yd while allowed and unlocked infects them 2 s later; ACTION_INFECT_CITIZIEN (Mal'Ganis) at once,
/// ACTION_FORCE_CHANGE_LOCK locks them. Infection: at 2.5 s the green aura (25039) and the cower state, at 14.5 s a Risen Zombie
/// (27737, aggressive), at 23 s the aura gone. Arthas's Crusader Strike: an agitated citizen stops and laughs, any other dies by
/// his hand. The crowds: Stephanie Sindree's (an agitated citizen near her: its three lines and her two answers, 5-8 s apart,
/// again after 45-60 s), Brandon Eiredeck's (its line every 15-25 s) - neither is infected - and Patricia O'Reilly's agitated
/// crowd (a line every 8-15 s, an agitated emote every 1.5-2.5 s). Deviation: a pet in reach does not infect them (only a
/// character's sight reaches MoveInLineOfSight here).
// port 28169 npc_cos_stratholme_citizien Kalimdor/CavernsOfTime/CullingOfStratholme/culling_of_stratholme.cpp
// port 31126 npc_cos_stratholme_citizien Kalimdor/CavernsOfTime/CullingOfStratholme/culling_of_stratholme.cpp
// port 31127 npc_cos_stratholme_citizien Kalimdor/CavernsOfTime/CullingOfStratholme/culling_of_stratholme.cpp
struct PortStratholmeCitizen : LocalCreatureAI {
    enum : uint32_t { kGreenVisualAura=25039, kCrusaderStrike=50773, kRisenZombie=27737, kCityMan3=31126, kCityMan4=31127, kStephanie=31019,
                      kActionInfectCitizen=1, kActionForceChangeLock=2 };
    enum : uint8_t { kSayStephanieCrowd1=4, kSayStephanieCrowd2=5, kSayStephanieCrowd3=6, kSayStephanieResponse1=0, kSayStephanieResponse2=1,
                     kSayBrandonCrowd=3, kSayAgitatedCitizen=2, kSayAgitatedResident=0 };
    bool locked=false,stephanieCrowd=false,brandonCrowd=false,patriciaCrowd=false,constructed=false,laughed=false;
    uint32_t changeTimer=0,allowTimer=0,stephanieTimer=0,ambientTimer=0,talkTimer=0,emoteTimer=0;uint8_t stephaniePhase=0;
    using LocalCreatureAI::LocalCreatureAI;
    uint32_t progress(){return self->instanceId?g.cullingData(self->instanceId,CullingInstance::kDataArthasEvent):0u;}
    float distTo(float x,float y,float z){return std::sqrt(distance2(self->x,self->y,self->z,x,y,z));}
    void initializeAI() override {
        if(!constructed) { // the constructor
            constructed=true;
            if(!self->instanceId||progress()<CullingInstance::kProgressFinishedCityIntro)++allowTimer;
            stephanieCrowd=self->entry==kCityMan3&&distTo(2149.56f,1339.46f,132.531f)<10.f;
            stephanieTimer=stephanieCrowd?urand(5000,15000):0;
            brandonCrowd=distTo(2267.86f,1144.93f,138.403f)<10.f;
            ambientTimer=brandonCrowd?urand(5000,15000):0;
            patriciaCrowd=(self->entry==kCityMan3||self->entry==kCityMan4)&&distTo(2372.f,1199.f,135.f)<20.f;
            talkTimer=patriciaCrowd?urand(5000,10000):0;emoteTimer=patriciaCrowd?urand(1000,3000):0;
        }
        reset();
    }
    void reset() override {
        self->npcEmoteState=0;self->npcEmoteStateSet=true;
        locked=false;changeTimer=0;
        if(!self->instanceId)return;
        const uint32_t data=progress();
        if(distTo(2400.f,1200.f,135.f)>20.f&&data>=CullingInstance::kProgressFinishedCityIntro) {
            if(data>=CullingInstance::kProgressKilledSalramm){self->npcDespawnPending=true;self->npcDespawnDelayMs=500;}
            else infectMe(3000);
        }
    }
    void infectMe(uint32_t time){locked=true;changeTimer=time;}
    void moveInLineOfSight(uint64_t who) override {
        if(!allowTimer&&!locked)if(auto* p=playerUnit(who);p&&std::sqrt(distance2(self->x,self->y,self->z,p->x,p->y,p->z))<15.f)infectMe(2000);
    }
    void doAction(int32_t param) override {
        if(param==kActionInfectCitizen)infectMe(1);
        else if(param==kActionForceChangeLock)locked=true;
    }
    void spellHit(uint64_t caster,uint32_t spell) override {
        if(spell!=kCrusaderStrike)return;
        if(self->entry==kCityMan3) {
            if(laughed)return; // the hit handed on by Arthas's port once
            laughed=true;stopMoving();g.npcHandleEmote(me(),54,players()); // laugh
        } else if(auto* killer=creatureUnit(caster))g.killNpcByNpc(me(),*killer,players());
    }
    static bool tick(uint32_t& t,uint32_t diff){if(t<=diff)return true;t-=diff;return false;}
    void updateAI(uint32_t diff) override {
        if(updateVictim())doMeleeAttackIfReady();
        if(stephanieCrowd&&stephanieTimer) {
            if(tick(stephanieTimer,diff)) {
                auto* stephanie=findNearestCreature(kStephanie,10.f);
                switch(stephaniePhase) {
                    case 0:talk(kSayStephanieCrowd1);stephanieTimer=5000;stephaniePhase=1;break;
                    case 1:if(stephanie)talkBy(*stephanie,kSayStephanieResponse1);stephanieTimer=5000;stephaniePhase=2;break;
                    case 2:talk(kSayStephanieCrowd2);stephanieTimer=5000;stephaniePhase=3;break;
                    case 3:if(stephanie)talkBy(*stephanie,kSayStephanieResponse2);stephanieTimer=8000;stephaniePhase=4;break;
                    default:talk(kSayStephanieCrowd3);stephanieTimer=urand(45000,60000);stephaniePhase=0;break;
                }
            }
            return;
        }
        if(brandonCrowd&&ambientTimer) {
            if(tick(ambientTimer,diff)){talk(kSayBrandonCrowd);ambientTimer=urand(15000,25000);}
            return;
        }
        if(patriciaCrowd) { // active as soon as the instance is loaded
            if(tick(talkTimer,diff)){talk(self->entry==kCityMan3?kSayAgitatedCitizen:kSayAgitatedResident);talkTimer=urand(8000,15000);}
            if(tick(emoteTimer,diff)) {
                static constexpr uint32_t kAgitatedEmotes[]={1,5,6,14,15,25,273,274,396};
                g.npcHandleEmote(me(),kAgitatedEmotes[urand(0,8)],players());emoteTimer=urand(1500,2500);
            }
        }
        if(allowTimer) {
            allowTimer+=diff;
            if(allowTimer>=8000&&self->instanceId&&progress()>=CullingInstance::kProgressFinishedCityIntro)allowTimer=0;
        }
        if(changeTimer) {
            changeTimer+=diff;
            if(changeTimer>=2500&&changeTimer<10000) {
                castSpell(guid,kGreenVisualAura,true);
                self->npcEmoteState=431;self->npcEmoteStateSet=true; // EMOTE_STATE_COWER
                changeTimer=10000;
            } else if(changeTimer>=14500&&changeTimer<20000) {
                updateEntry(kRisenZombie);setReactState(2);changeTimer=20000;
            } else if(changeTimer>=23000) {
                removeAurasDueToSpell(kGreenVisualAura);changeTimer=0;
            }
        }
    }
};

// port 26530 boss_salramm Kalimdor/CavernsOfTime/CullingOfStratholme/boss_salramm.cpp
/// 4.1483 boss_salramm (normal difficulty): his spawn line (the constructor's, at his first reset here); engaged, his line,
/// Shadow Bolt on the tank at 7 s (10 s), Steal Flesh on the tank with a line at a third's chance at 11 s (12 s), Summon Ghouls
/// with a line at a third's chance at 16 s (10 s), Explode Ghoul at his first living summon with a line at a third's chance at
/// 22 s (15 s). Reset: his summons gone; death: his summons gone and his line; slay line at half chance. Deviation: Steal Flesh
/// (52708, spell_boss_salramm_steal_flesh_aura) is refused by the generator - its line is said, the cast does not happen.
/// 4.1637 heroic: Curse of Twisted Faith (58845) on the tank at 25 s (30 s).
struct PortSalramm : LocalCreatureAI {
    enum : uint32_t { kShadowBolt=57725, kStealFleshChannel=52708, kSummonGhouls=52451, kExplodeGhoul=52480, kCurseOfTwistedFaith=58845,
                      evShadowBolt=1, evStealFlesh=2, evSummonGhouls=3, evExplodeGhoul=4, evCurse=5 };
    enum : uint8_t { kSayAggro=0, kSaySpawn=1, kSaySlay=2, kSayDeath=3, kSayExplodeGhoul=4, kSayStealFlesh=5, kSaySummonGhouls=6 };
    std::vector<uint64_t> summons;bool spawned=false;
    using LocalCreatureAI::LocalCreatureAI;
    void despawnAll(){for(const auto s:std::vector<uint64_t>(summons))if(auto* m=creatureUnit(s))despawnOrUnsummon(*m);summons.clear();}
    void reset() override {events.reset();despawnAll();if(!spawned){spawned=true;talk(kSaySpawn);}}
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);}
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);
        events.schedule(evShadowBolt,7000);events.schedule(evStealFlesh,11000);events.schedule(evSummonGhouls,16000);events.schedule(evExplodeGhoul,22000);
        if(isHeroic())events.schedule(evCurse,25000);
    }
    void justDied(uint64_t) override {despawnAll();talk(kSayDeath);}
    void killedUnit(uint64_t) override {if(!urand(0,1))return;talk(kSaySlay);}
    void explodeGhoul() {
        for(const auto s:summons)if(auto* m=creatureUnit(s);m&&!m->dead&&!m->npcUnsummoned&&!m->npcDespawned){castSpell(s,kExplodeGhoul);return;}
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evShadowBolt:doCastVictim(kShadowBolt);events.repeat(10000);break;
            case evStealFlesh:if(!urand(0,2))talk(kSayStealFlesh);doCastVictim(kStealFleshChannel);events.repeat(12000);break;
            case evSummonGhouls:if(!urand(0,2))talk(kSaySummonGhouls);castSpell(guid,kSummonGhouls);events.repeat(10000);break;
            case evExplodeGhoul:if(!urand(0,2))talk(kSayExplodeGhoul);explodeGhoul();events.repeat(15000);break;
            case evCurse:doCastVictim(kCurseOfTwistedFaith);events.repeat(30000);break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};
