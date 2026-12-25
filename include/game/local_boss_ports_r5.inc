// boss ports, round 5: Doomwalker (Shadowmoon Valley), Moroes (Karazhan), Nalorakk (Zul'Aman).

// ---------------------------------------------------------------- 4.1494 Shadowmoon Valley: Doomwalker

// port 17711 boss_doomwalker Outland/boss_doomwalker.cpp
/// 4.1494 boss_doomwalker (ScriptedAI): engaged, his line; the scheduler at the pull - Enrage (33653) on himself when he is
/// not above 20 % at 1 ms (then every 6 s; above 20 % the task ends at once and is never repeated, as the reference's lambda
/// only repeats inside the health check), Sunder Armor on the tank at 5-13 s (10-25 s), Chain Lightning at a random target at
/// 10-30 s (7-27 s), Earthquake at 25-35 s - skipped at half chance without a repeat (the reference's early return ends the
/// task), else his line, the Enrage removed while enraged and Earthquake around him (30-55 s) - and Overrun at the tank with
/// its line at 30-45 s (25-40 s). Slay line at a quarter chance on a character, death line.
/// Overrun's trigger (32637: the area damage, knockback and script around him) is cast here right after Overrun, triggered
/// (npc_spell_scripts.PLAIN_ROW_EDITS drops it from 32636). P20 KilledUnit: the slain character casts Mark of Death (37128, a
/// 15 min death-persistent DUMMY aura, castable while dead) at itself; MoveInLineOfSight: a marked character he may attack,
/// without Spirit of Redemption (27827), casts the Aura of Death (37131: INSTAKILL at the caster) at itself - its
/// SMSG_SPELLINSTAKILLLOG and its death. Deviation: the marks are kept by this AI (the realm imports no aura for the DUMMY),
/// so a respawned Doomwalker forgets them.
struct PortDoomwalker : LocalCreatureAI {
    enum : uint32_t { kEarthquake=32686, kSunderArmor=33661, kChainLightning=33665, kOverrun=32636, kOverrunTrigger=32637,
                      kEnrage=33653, kMarkOfDeath=37128, kAuraOfDeath=37131, kMarkOfDeathMs=900000 };
    enum : uint8_t { kSayAggro=0, kSayEarthquake=1, kSayOverrun=2, kSaySlay=3, kSayDeath=4 };
    bool inEnrage=false;
    std::map<uint64_t,double> marked; // the character -> the realm time its Mark of Death runs out
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {inEnrage=false;scheduler.cancelAll();}
    void killedUnit(uint64_t victim) override {
        if(playerUnit(victim)&&marked.size()<256)marked[victim]=g.now+kMarkOfDeathMs/1000.0; // victim->CastSpell(victim, SPELL_MARK_DEATH)
        if(urand(0,99)<25&&playerUnit(victim))talk(kSaySlay);
    }
    void moveInLineOfSight(uint64_t who) override {
        const auto it=marked.find(who);
        if(it==marked.end())return;
        if(it->second<=g.now){marked.erase(it);return;}
        auto* p=playerUnit(who);
        if(!p||p->dead||!p->health||!g.npcCanAttack(*p,me()))return; // me->IsValidAttackTarget(who)
        if(g.instakillLog(*p,p->guid,kAuraOfDeath,*p))g.killPlayerByScript(*p,players(),p->guid,p->health); // who->CastSpell(who, SPELL_AURA_DEATH)
    }
    void justDied(uint64_t) override {talk(kSayDeath);}
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);
        scheduler.schedule(1,[this](LocalTaskContext& c){
            if(!healthAbovePct(20)){doCastSelf(kEnrage);c.repeat(6000);inEnrage=true;}
        }).schedule(5000,13000,[this](LocalTaskContext& c){
            doCastVictim(kSunderArmor);c.repeat(10000,25000);
        }).schedule(10000,30000,[this](LocalTaskContext& c){
            doCastRandomTarget(kChainLightning,0,0.f,true,false,false);c.repeat(7000,27000);
        }).schedule(25000,35000,[this](LocalTaskContext& c){
            if(urand(0,1))return;
            talk(kSayEarthquake);
            if(inEnrage)removeAurasDueToSpell(kEnrage); // avoid enrage + earthquake
            doCastAOE(kEarthquake);
            c.repeat(30000,55000);
        }).schedule(30000,45000,[this](LocalTaskContext& c){
            talk(kSayOverrun);
            if(doCastVictim(kOverrun))doCastSelf(kOverrunTrigger,true); // EFFECT_1's TRIGGER_SPELL at the caster
            c.repeat(25000,40000);
        });
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        scheduler.update(diff);
        if(casting())return;
        doMeleeAttackIfReady();
    }
};

// ---------------------------------------------------------------- 4.1494 Karazhan: Moroes

// port 15687 boss_moroes EasternKingdoms/Karazhan/boss_moroes.cpp
/// 4.1494 boss_moroes (BossAI): at each reset Dual Wield on himself, Moroes NOT_STARTED, his four dinner guests summoned at the
/// table (two of the six left out, drawn once per creature: one of the first three, one of the last three; TEMPSUMMON_MANUAL_
/// DESPAWN), Frenzy below 30 %, and before the pull a random guest's line every 5 s from 10 s and his own idle line every 1-2
/// minutes. Engaged, his line, the call for help and the zone in combat; Vanish every 30 s (the other tasks delayed by 9 s): his
/// line, unattackable and passive, then 5-7 s later the vanish teleport - behind a random character within the spell's area,
/// 5 yd at its back, Garrote (29433: the periodic trigger of 37066 on that character) - attackable and aggressive again. Blind at
/// the second on the threat list within 10 yd at 20 s (25-40 s), Gouge on the tank at 13 s (25-40 s), Berserk at 10 minutes.
/// He evades while a living guest is outside the dining room (x < -11028 or y < -1955). Slay and death lines; his death removes
/// Garrote from the characters inside.
/// Deviations: Vanish (29448: MOD_STEALTH with its aura proc, refused) is the creature's visibility off and back on - characters
/// cannot see him at all while vanished, as a stealthed unit they do not detect; the vanish teleport (29431, spell_moroes_vanish
/// with spell_gen_select_target_count_15_1) is done here: its one random target among the characters in the instance, the
/// point behind it without the collision check.
struct PortMoroes : LocalBossAI {
    enum : uint32_t { kGarroteDummy=29433, kGarrote=37066, kBlind=34694, kGouge=29425, kFrenzy=37023, kDualWield=29651,
                      kBerserk=26662 };
    enum : uint8_t { kSayAggro=0, kSaySpecial=1, kSayKill=2, kSayDeath=3, kSayOutOfCombat=4, kSayGuest=0, kGroupPrecombatTalk=1 };
    static constexpr uint32_t kGuestEntries[6]={17007,19872,19873,19874,19875,19876};
    static constexpr float kGuestPositions[4][4]={{-10987.38f,-1883.38f,81.73f,1.50f},{-10989.60f,-1881.27f,81.73f,0.73f},
                                                  {-10978.81f,-1884.08f,81.73f,1.50f},{-10976.38f,-1882.59f,81.73f,2.31f}};
    uint8_t activeGuests=0;bool vanished=false;
    LocalTaskScheduler precombat; // the precombat talk runs before the pull, outside BossAI::UpdateAI
    using LocalBossAI::LocalBossAI;
    void initializeGuests() {
        if(me().dead)return;
        if(activeGuests==0) {
            activeGuests=0x3F;
            const uint8_t rand1=uint8_t(1u<<urand(0,2)),rand2=uint8_t(8u<<urand(0,2));
            activeGuests&=uint8_t(~(rand1|rand2));
        }
        uint8_t positionIndex=0;
        for(uint8_t i=0;i<6&&positionIndex<4;++i)
            if((1u<<i)&activeGuests) {
                const auto& p=kGuestPositions[positionIndex++];
                summon(kGuestEntries[i],p[0],p[1],p[2],p[3],kLocalSummonManual,0);
            }
        precombat.cancelAll();
        precombat.setRandom([this](uint32_t lo,uint32_t hi){return urand(lo,hi);});
        precombat.schedule(10000,[this](LocalTaskContext& c){
            if(LocalRealmNpc* guest=randomGuest())talkBy(*guest,kSayGuest);
            c.repeat(5000);
        }).schedule(60000,120000,[this](LocalTaskContext& c){talk(kSayOutOfCombat);c.repeat(60000,120000);});
    }
    LocalRealmNpc* randomGuest() {
        std::vector<LocalRealmNpc*> list;
        for(const uint64_t id:summons)if(auto* m=creatureUnit(id);m&&!m->npcUnsummoned)list.push_back(m);
        return list.empty()?nullptr:list[urand(0,uint32_t(list.size()-1))];
    }
    bool guestsInRoom() {
        for(const uint64_t id:summons)
            if(auto* m=creatureUnit(id);m&&!m->dead&&!m->npcUnsummoned&&(m->x< -11028.f||m->y< -1955.f))return false; // the two doors
        return true;
    }
    void reset() override {
        _reset();
        doCastSelf(kDualWield,true);
        vanished=false;
        setVisible(true);
        setUnitFlag(kLocalUnitFlagImmuneToPc,false);setUnitFlag(kLocalUnitFlagImmuneToNpc,false);
        setReactState(2);
        initializeGuests();
        scheduleHealthCheck({30},[this]{doCastSelf(kFrenzy,true);});
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        talk(kSayAggro);
        callForHelp();
        doZoneInCombat();
        precombat.cancelAll();
        scheduler.schedule(30000,[this](LocalTaskContext& c){
            scheduler.delayAll(9000);
            vanished=true;
            talk(kSaySpecial);
            setVisible(false); // SPELL_VANISH (refused): the stealth as the creature's visibility
            setUnitFlag(kLocalUnitFlagImmuneToPc,true);setUnitFlag(kLocalUnitFlagImmuneToNpc,true);
            setReactState(0);
            scheduler.schedule(5000,7000,[this](LocalTaskContext&){
                setUnitFlag(kLocalUnitFlagImmuneToPc,false);setUnitFlag(kLocalUnitFlagImmuneToNpc,false);
                setReactState(2);
                vanishTeleport();
                vanished=false;
            });
            c.repeat(30000);
        }).schedule(20000,[this](LocalTaskContext& c){
            doCastMaxThreat(kBlind,1,10.f,true);c.repeat(25000,40000);
        }).schedule(13000,[this](LocalTaskContext& c){
            doCastVictim(kGouge);c.repeat(25000,40000);
        }).schedule(600000,[this](LocalTaskContext&){doCastSelf(kBerserk,true);});
    }
    /// SPELL_VANISH_TELEPORT (29431): spell_gen_select_target_count_15_1's one random target, then spell_moroes_vanish - Garrote at
    /// it, Vanish removed, the teleport to 5 yd behind it facing as it does.
    void vanishTeleport() {
        setVisible(true); // RemoveAurasDueToSpell(SPELL_VANISH)
        const uint64_t target=selectTarget(Select::Random,0,0.f,true);
        auto* p=playerUnit(target);
        if(!p)return;
        castSpell(target,kGarroteDummy,true);
        nearTeleportTo(p->x-5.f*std::cos(p->orientation),p->y-5.f*std::sin(p->orientation),p->z,p->orientation);
    }
    void killedUnit(uint64_t victim) override {talk(kSayKill,victim);}
    void justDied(uint64_t killer) override {
        _justDied();
        talk(kSayDeath);
        // InstanceScript::DoRemoveAurasDueToSpellOnPlayers(SPELL_GARROTE): here the Garrote dummy's aura, whose ticks are Garrote.
        for(auto* p:players())if(p&&p->mapId==self->mapId&&p->instanceId==self->instanceId)
            std::erase_if(g.npcPeriodic,[&](const auto& a){const bool gone=a.target==p->guid&&(a.spell==kGarrote||a.spell==kGarroteDummy);
                if(gone){g.npcControlEnded(a,p);g.npcAuraRemoved(a);}return gone;});
    }
    void updateAI(uint32_t diff) override {
        precombat.update(diff);
        scheduler.update(diff);
        if(!guestsInRoom()){enterEvadeMode();return;}
        if(!updateVictim())return;
        if(!vanished)doMeleeAttackIfReady();
    }
};

// ---------------------------------------------------------------- 4.1494 Zul'Aman: Nalorakk

// port 23576 boss_nalorakk EasternKingdoms/ZulAman/boss_nalorakk.cpp
/// 4.1494 boss_nalorakk (BossAI): passive and immune to all until his gauntlet is done. The first character in his sight starts a
/// stage (once at a time): the Amani'shi he stands among (axe throwers and tribesmen within 10 yd; then with the medicine men;
/// then the warbringers; at the last stop warbringers and medicine men within 25 yd) are set in combat with the zone and he says
/// the wave's line. Every 5 s, once that wave is all dead, he says his run-away line and walks his next path (entry*100+1..3),
/// facing the next stop after 5-6 s, and the next character in sight starts the next wave; at the fourth stage he becomes
/// attackable and aggressive at once, with his home there. Every 10 s, a wave member alive and out of combat (the wave evaded)
/// lets the stage start again. In combat (his aggro line): the troll form - Surge with its line at a random target within 45 yd
/// (15-20 s), Brutal Swipe on the tank (15-25 s, its damage shared among the two it hits), Mangle on the tank while it lacks Mangle (6-34 s; then 1 s, else the same
/// delay), Berserk at 10 minutes with its line, and at 45-50 s the bear form: his two lines, Bear Form on himself, Lacerating
/// Slash (4-26 s), Rend Flesh (6-21 s), Deafening Roar (11-24 s), back to the troll form after 30 s (its line, the troll
/// tasks again - Mangle then without the aura check, as the reference). Death line (no slay lines: the reference has no KilledUnit); Nalorakk's boss states by BossAI.
/// Deviations: the wave's evade check waits 5 s instead of until its members stop moving; SetCanDualWield is not reproduced (the
/// local melee keeps his template's attack); Mangle's +100 % bleed damage taken is not kept (npc_spell_scripts.PLAIN_ROW_EDITS).
struct PortNalorakk : LocalBossAI {
    enum : uint32_t { kBerserk=45078, kBrutalSwipe=42384, kMangle=42389, kSurge=42402, kBearForm=42377, kLaceratingSlash=42395,
                      kRendFlesh=42397, kDeafeningRoar=42398,
                      kAxeThrower=23542, kTribesman=23582, kMedicineMan=23581, kWarbringer=23580 };
    enum : uint8_t { kSayWave1=0, kSayWave2, kSayWave3, kSayWave4, kSayAggro, kSaySurge, kSayShiftedToBear, kSayShiftedToTroll,
                     kSayBerserk, kSayKillOne, kSayKillTwo, kSayDeath, kSayEvent1, kSayEvent2, kSayRunAway, kEmoteBear };
    enum : uint8_t { kPhaseStartCombat=5, kGroupCheckDead=1, kGroupCheckEvade=2, kGroupBerserk=4, kGroupHuman=5, kGroupBear=6 };
    uint8_t phase=0;bool ranIntro=false,active=true,bearForm=false,constructed=false;
    std::vector<uint64_t> waveList;
    LocalTaskScheduler intro;
    using LocalBossAI::LocalBossAI;
    void initializeAI() override {
        if(!constructed) { // the constructor: passive, immune to all
            constructed=true;
            setReactState(0);
            setUnitFlag(kLocalUnitFlagImmuneToPc,true);setUnitFlag(kLocalUnitFlagImmuneToNpc,true);
            intro.setRandom([this](uint32_t lo,uint32_t hi){return urand(lo,hi);});
        }
        reset();
    }
    void reset() override {
        _reset();
        waveList.clear();
        intro.cancelAll();
        if(bearForm){removeAurasDueToSpell(kBearForm);bearForm=false;}
        if(ranIntro){phase=kPhaseStartCombat;setReactState(2);active=false;}
    }
    void addWave(uint32_t entry_,float range){for(auto* m:creaturesWithEntryInRange(entry_,range))waveList.push_back(m->guid);}
    void groupedAttack(){for(const uint64_t id:waveList)if(auto* m=creatureUnit(id);m&&!m->dead)setInCombatWithZoneOf(*m);}
    void setInCombatWithZoneOf(LocalRealmNpc& m){g.smartSetInCombatWithZone(m,0.f,players());}
    bool fullyDead(){for(const uint64_t id:waveList)if(auto* m=creatureUnit(id);m&&!m->dead)return false;return true;}
    bool anyEvaded(){for(const uint64_t id:waveList)if(auto* m=creatureUnit(id);m&&!m->dead&&!creatureEngaged(*m))return true;return false;}
    void scheduleRunAway(uint8_t fromPhase,uint32_t path,uint32_t faceDelay,float facing) {
        intro.scheduleGroup(5000,kGroupCheckDead,[this,fromPhase,path,faceDelay,facing](LocalTaskContext& c){
            if(fullyDead()&&phase==fromPhase) {
                intro.cancelGroup(kGroupCheckDead);
                waveList.clear();
                talk(kSayRunAway);
                moveWaypoint(path,false);
                intro.schedule(faceDelay,[this,facing](LocalTaskContext&){setFacing(facing);active=true;});
                phase=uint8_t(fromPhase+1);
                return;
            }
            c.repeat(5000);
        });
    }
    void moveInLineOfSight(uint64_t who) override {
        auto* p=playerUnit(who);
        if(!p||phase>=kPhaseStartCombat||!active)return;
        active=false;
        switch(phase) {
            case 0:addWave(kAxeThrower,10.f);addWave(kTribesman,10.f);groupedAttack();talk(kSayWave1);scheduleRunAway(0,entry*100+1,5000,6.25f);break;
            case 1:addWave(kAxeThrower,10.f);addWave(kTribesman,10.f);addWave(kMedicineMan,10.f);groupedAttack();talk(kSayWave2);
                scheduleRunAway(1,entry*100+2,6000,1.54f);break;
            case 2:addWave(kWarbringer,10.f);groupedAttack();talk(kSayWave3);scheduleRunAway(2,entry*100+3,6000,1.54f);break;
            case 3:
                addWave(kWarbringer,25.f);addWave(kMedicineMan,25.f);groupedAttack();talk(kSayWave4);
                waveList.clear();
                phase=kPhaseStartCombat;ranIntro=true;
                setUnitFlag(kLocalUnitFlagImmuneToPc,false);setUnitFlag(kLocalUnitFlagImmuneToNpc,false);
                setReactState(2);
                setHomeHere();
                break;
            default:break;
        }
        intro.scheduleGroup(10000,kGroupCheckEvade,[this](LocalTaskContext& c){
            if(anyEvaded()) {
                intro.cancelGroup(kGroupCheckDead);
                // the reference waits until no member moves (1 s checks); here the 5 s alone
                intro.scheduleGroup(5000,kGroupCheckEvade,[this](LocalTaskContext&){active=true;});
            } else c.repeat(10000);
        });
    }
    void scheduleTroll(bool mangleCheck) {
        scheduler.scheduleGroup(15000,20000,kGroupHuman,[this](LocalTaskContext& c){
            talk(kSaySurge);doCastRandomTarget(kSurge,0,45.f,false,false,false);c.repeat();
        }).scheduleGroup(15000,25000,kGroupHuman,[this](LocalTaskContext& c){
            doCastVictim(kBrutalSwipe);c.repeat();
        }).scheduleGroup(6000,34000,kGroupHuman,[this,mangleCheck](LocalTaskContext& c){
            if(!mangleCheck){doCastVictim(kMangle);c.repeat();return;}
            if(victim()&&!unitHasAura(victim(),kMangle)){doCastVictim(kMangle);c.repeat(1000);}
            else c.repeat();
        }).scheduleGroup(600000,kGroupBerserk,[this](LocalTaskContext&){
            talk(kSayBerserk);doCastSelf(kBerserk,true);
        }).scheduleGroup(45000,50000,kGroupHuman,[this](LocalTaskContext&){shapeShift(bearForm);});
    }
    void shapeShift(bool currentlyInBearForm) {
        if(currentlyInBearForm) {
            talk(kSayShiftedToTroll);
            scheduler.cancelGroup(kGroupBear);
            bearForm=false;
            scheduleTroll(false);
        } else {
            talk(kSayShiftedToBear);
            talk(kEmoteBear);
            doCastSelf(kBearForm,true);
            scheduler.cancelGroup(kGroupHuman);
            bearForm=true;
            scheduler.scheduleGroup(4000,26000,kGroupBear,[this](LocalTaskContext& c){doCastVictim(kLaceratingSlash);c.repeat(4000,26000);})
                .scheduleGroup(6000,21000,kGroupBear,[this](LocalTaskContext& c){doCastVictim(kRendFlesh);c.repeat(6000,21000);})
                .scheduleGroup(11000,24000,kGroupBear,[this](LocalTaskContext& c){doCastSelf(kDeafeningRoar);c.repeat(11000,24000);})
                .scheduleGroup(30000,kGroupBear,[this](LocalTaskContext&){shapeShift(bearForm);});
        }
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        talk(kSayAggro);
        scheduleTroll(true);
    }
    // no KilledUnit override in the reference: SAY_KILL_ONE / SAY_KILL_TWO are unused
    void justDied(uint64_t) override {_justDied();talk(kSayDeath);}
    void updateAI(uint32_t diff) override {
        intro.update(diff);
        LocalBossAI::updateAI(diff);
    }
};
