// the Burning Crusade 5-man dungeons' boss ports (included right after local_creature_ports.inc; makeCreatureAI
// dispatches them). Each port follows its pinned source (`// port <entry> <script> <source>`; tools/local_realm/creature_ports.json);
// the realm runs normal difficulty, so the IsHeroic() branches are left out.

// port 19218 boss_gatewatcher_gyrokill Outland/TempestKeep/Mechanar/boss_gatewatcher_gyrokill.cpp
// boss_gatewatcher_gyrokill: his line at the pull; Stream of Machine Fluid on the tank at 10 s (12-14 s), Saw Blade
// with its line at a random character within 50 yd at 20 s (25 s), Shadow Power on himself at 30 s (25 s); a slay line for
// a character, a death line.
struct PortGyroKill : LocalBossAI {
    enum : uint32_t { kStreamOfMachineFluid=35311, kSawBlade=35318, kShadowPower=35322 };
    enum : uint8_t { kSayAggro=0, kSaySlay=1, kSaySawBlade=2, kSayDeath=3 };
    using LocalBossAI::LocalBossAI;
    void justDied(uint64_t) override {_justDied();talk(kSayDeath);}
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        scheduler.schedule(10000,[this](LocalTaskContext& c){doCastVictim(kStreamOfMachineFluid);c.repeat(12000,14000);})
            .schedule(20000,[this](LocalTaskContext& c){doCastRandomTarget(kSawBlade,0,50.f);talk(kSaySawBlade);c.repeat(25000);})
            .schedule(30000,[this](LocalTaskContext& c){doCastSelf(kShadowPower);c.repeat(25000);});
        talk(kSayAggro);
    }
    void killedUnit(uint64_t victim) override {if(playerUnit(victim))talk(kSaySlay);}
};

// port 19710 boss_gatewatcher_iron_hand Outland/TempestKeep/Mechanar/boss_gatewatcher_ironhand.cpp
// boss_gatewatcher_iron_hand: his line at the pull; Stream of Machine Fluid on the tank at 15 s (20 s), Jackhammer with
// its emote and line at 35 s (40 s), Shadow Power on himself at 25 s (25 s); a slay line for a character, a death line.
struct PortIronHand : LocalBossAI {
    enum : uint32_t { kShadowPower=35322, kJackhammer=35327, kStreamOfMachineFluid=35311 };
    enum : uint8_t { kSayAggro=0, kSayHammer=1, kSaySlay=2, kSayDeath=3, kEmoteHammer=4 };
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        scheduler.schedule(15000,[this](LocalTaskContext& c){doCastVictim(kStreamOfMachineFluid);c.repeat(20000);})
            .schedule(35000,[this](LocalTaskContext& c){talk(kEmoteHammer);talk(kSayHammer);doCastSelf(kJackhammer);c.repeat(40000);})
            .schedule(25000,[this](LocalTaskContext& c){doCastSelf(kShadowPower);c.repeat(25000);});
        talk(kSayAggro);
    }
    void killedUnit(uint64_t victim) override {if(playerUnit(victim))talk(kSaySlay);}
    void justDied(uint64_t) override {_justDied();talk(kSayDeath);}
};

// port 19219 boss_mechano_lord_capacitus Outland/TempestKeep/Mechanar/boss_mechano_lord_capacitus.cpp
// boss_mechano_lord_capacitus (normal difficulty): his line at the pull; Head Crack on the tank at 6 s (20 s); a Nether
// Charge by one of the four summon spells (at random) at 10 s (2.4-3.6 s), the charge wandering within 30 yd; at 15 s (20 s)
// Reflective Damage Shield and Reflective Magic Shield in turn, each with its line; Berserk at 3 min. A slay line for a
// character, a death line. 4.1895 heroic (IsHeroic): Polarity Shift 39096 on himself at 15 s (30 s) - the charge auras it hands
// out and their damage (spell_capacitus_polarity_shift) follow the spell as the runtime carries it.
struct PortCapacitus : LocalBossAI {
    enum : uint32_t { kHeadcrack=35161, kReflectiveMagicShield=35158, kReflectiveDamageShield=35159, kBerserk=26662,
                      kSummonNe=35153, kSummonNw=35904, kSummonSe=35905, kSummonSw=35906 };
    enum : uint8_t { kSayAggro=0, kSayMagicShield=1, kSayDamageShield=2, kSayKill=3, kSayDeath=4 };
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();talk(kSayAggro);
        scheduler.schedule(6000,[this](LocalTaskContext& c){doCastVictim(kHeadcrack);c.repeat(20000);})
            .schedule(10000,[this](LocalTaskContext& c){
                static constexpr uint32_t charges[4]={kSummonNe,kSummonNw,kSummonSe,kSummonSw};
                doCastAOE(charges[urand(0,3)]);c.repeat(2400,3600);})
            .schedule(180000,[this](LocalTaskContext&){doCastSelf(kBerserk,true);})
            .schedule(15000,[this](LocalTaskContext& c){
                if(c.repeatCounter()%2==0){talk(kSayDamageShield);doCastSelf(kReflectiveDamageShield);}
                else{talk(kSayMagicShield);doCastSelf(kReflectiveMagicShield);}
                c.repeat(20000);});
        if(isHeroic())scheduler.schedule(15000,[this](LocalTaskContext& c){doCastSelf(39096,true);c.repeat(30000);}); // 4.1895 SPELL_POLARITY_SHIFT
    }
    void killedUnit(uint64_t victim) override {if(playerUnit(victim))talk(kSayKill);}
    void justDied(uint64_t) override {_justDied();talk(kSayDeath);}
    void justSummoned(LocalRealmNpc& s) override {moveRandomOf(s,30.f);} // the override alone: no summons.Summon, no zone
};

// port 19221 boss_nethermancer_sepethrea Outland/TempestKeep/Mechanar/boss_nethermancer_sepethrea.cpp
// boss_nethermancer_sepethrea: her line and Summon Raging Flames at the pull; Frost Attack on the tank at 6 s (8 s),
// Arcane Blast on the tank at 15-25 s (repeating that interval) with half the tank's threat off. The summoned flames attack
// her victim (1000 threat) with the zone. A slay line for a character, a death line; the flames go with her death or evade.
// Dragon's Breath (35250, its proc row) is not reproduced: left out with its 50 % line; Quell Raging Flames is the
// summons' despawn (BossAI's _Reset / _JustDied).
struct PortSepethrea : LocalBossAI {
    enum : uint32_t { kFrostAttack=45196, kSummonRagingFlames=35275, kArcaneBlast=35314 };
    enum : uint8_t { kSayAggro=0, kSaySummon=1, kSayDragonsBreath=2, kSaySlay=3, kSayDeath=4 };
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        scheduler.schedule(6000,[this](LocalTaskContext& c){doCastVictim(kFrostAttack);c.repeat(8000);})
            .schedule(15000,25000,[this](LocalTaskContext& c){doCastVictim(kArcaneBlast);if(victim())modifyThreatByPercent(victim(),-50);c.repeat(15000,25000);});
        talk(kSayAggro);
        doCastSelf(kSummonRagingFlames,true);
    }
    void justSummoned(LocalRealmNpc& s) override {
        summons.push_back(s.guid);
        if(const uint64_t v=victim()){attackStart(s,v);g.addThreat(s,v,1000);doZoneInCombat(&s);}
    }
    void killedUnit(uint64_t victim_) override {if(playerUnit(victim_))talk(kSaySlay);}
    void justDied(uint64_t) override {_justDied();talk(kSayDeath);}
};

// port 20481 npc_raging_flames Outland/TempestKeep/Mechanar/boss_nethermancer_sepethrea.cpp
// npc_raging_flames: at its summoning the zone, its Raging Flames area aura and stealth detection on itself, and a
// fixate - its threat cleared, a random character of its threat list within 100 yd at 1 000 000 (none: it dies). Every
// 20-30 s (first 15-25 s) a new fixate. Its Inferno (35268, a scripted periodic) is not reproduced and left out.
struct PortRagingFlames : LocalCreatureAI {
    enum : uint32_t { kRagingFlamesAreaAura=35281, kInvisStealthDetection=18950 };
    using LocalCreatureAI::LocalCreatureAI;
    void fixateRandomTarget() {
        const uint64_t pick=selectTarget(Select::Random,0,100.f,true);
        resetAllThreat();
        if(pick)addThreat(pick,1000000);else g.npcKillSelf(me(),players());
    }
    void isSummonedBy(uint64_t) override {
        doZoneInCombat();doCastSelf(kRagingFlamesAreaAura);doCastSelf(kInvisStealthDetection);fixateRandomTarget();
        scheduler.schedule(15000,25000,[this](LocalTaskContext& c){fixateRandomTarget();c.repeat(20000,30000);});
    }
    void reset() override {scheduler.cancelAll();}
    void enterEvadeMode() override {fixateRandomTarget();}
    void updateAI(uint32_t diff) override {if(!updateVictim())return;scheduler.update(diff);doMeleeAttackIfReady();}
};

// port 18473 boss_talon_king_ikiss Outland/Auchindoun/SethekkHalls/boss_talon_king_ikiss.cpp
// boss_talon_king_ikiss (normal difficulty): his intro line at the first character in sight, his line at the pull;
// Arcane Volley at 5 s (7-12 s), Polymorph at a random character other than his victim at 8 s (15-17.5 s). At 80, 50 and 25 %
// his cast stops, he turns passive, Arcane Bubble on himself with the explosion emote, Arcane Explosion 1 s later and,
// 7 s after, aggressive again with all threat reset; below 20 % Mana Shield. A slay line (50 %) for a character, a death
// line. The Blink at a random character (38194, spell_talon_king_ikiss_blink, its teleport 38203) is not reproduced: he
// explodes where he stands. The Talon King's Coffer's flags are the instance's (not kept).
struct PortTalonKingIkiss : LocalBossAI {
    enum : uint32_t { kManaShield=38151, kArcaneBubble=9438, kPolymorph=38245, kArcaneVolley=35059, kArcaneExplosion=38197 };
    enum : uint8_t { kSayIntro=0, kSayAggro=1, kSaySlay=2, kSayDeath=3, kEmoteArcaneExp=4 };
    bool spoken=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        _reset();setReactState(2);
        scheduleHealthCheck({80,50,25},[this]{
            interruptNonMeleeSpells();setReactState(0);
            doCastSelf(kArcaneBubble,true);talk(kEmoteArcaneExp);
            scheduler.schedule(1000,[this](LocalTaskContext&){doCastAOE(kArcaneExplosion);})
                .schedule(7000,[this](LocalTaskContext&){setReactState(2);resetAllThreat();});
        });
        scheduleHealthCheck({20},[this]{doCastSelf(kManaShield);});
    }
    void moveInLineOfSight(uint64_t who) override {if(!spoken&&playerUnit(who)){talk(kSayIntro);spoken=true;}}
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();talk(kSayAggro);
        scheduler.schedule(5000,[this](LocalTaskContext& c){doCastAOE(kArcaneVolley);c.repeat(7000,12000);})
            .schedule(8000,[this](LocalTaskContext& c){if(const uint64_t t=selectTarget(Select::Random,0,0.f,false,false))doCast(t,kPolymorph);c.repeat(15000,17500);});
        if(isHeroic()) // 4.1707 IsHeroic(): Slow 35032 at 15-25 s (15-30 s)
            scheduler.schedule(15000,25000,[this](LocalTaskContext& c){doCastAOE(35032);c.repeat(15000,30000);});
    }
    void justDied(uint64_t) override {_justDied();talk(kSayDeath);}
    void killedUnit(uint64_t victim) override {if(playerUnit(victim)&&urand(0,1))talk(kSaySlay);}
};

// port 17798 boss_warlord_kalithresh Outland/CoilfangReservoir/SteamVault/boss_warlord_kalithresh.cpp
// boss_warlord_kalithresh: his intro line at the first character within 35 yd, his line at the pull; Spell Reflection
// on himself at 20-36 s (that interval again), Impale at a random character within 10 yd at 7-14 s (7.5-12.5 s), Head Crack
// on the tank at 15 s (45-55 s). At 20 s (45 s) his regeneration line and emote: a Naga Distiller within 8 yd turns
// attackable and channels Warlord's Rage on him - else he follows the nearest one within 100 yd to 8 yd and the distiller
// starts once he is there. The channel's aura (31543, spell_warlords_rage) is not reproduced: at its expiry, 12 s after the
// start, its Warlord's Rage proc (36453) lands on him unless the distiller died first. A slay line for a character; at his
// death his line, and the distillers (his minions) die.
struct PortWarlordKalithresh : LocalBossAI {
    enum : uint32_t { kSpellReflection=31534, kImpale=39061, kHeadCrack=16172, kWarlordsRageProc=36453, kNagaDistiller=17954,
                      kWarlordsRageMs=12000, kUnitFlagNonAttackable=0x2, kUnitFlagNotSelectable=0x2000000 };
    enum : uint8_t { kSayIntro=0, kSayRegen=1, kSayAggro=2, kSaySlay=3, kSayDeath=4, kEmoteDistiller=5 };
    bool introDone=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        _reset();
        for(auto* d:creaturesWithEntryInRange(kNagaDistiller,200.f)){d->npcReactState=0;g.npcSetUnitFlags(*d,kUnitFlagNotSelectable,true);}
    }
    void moveInLineOfSight(uint64_t who) override {if(!introDone&&playerUnit(who)&&withinDist(who,35.f)){talk(kSayIntro);introDone=true;}}
    void startDistiller(LocalRealmNpc& d) {
        g.npcSetUnitFlags(d,kUnitFlagNonAttackable|kUnitFlagNotSelectable,false);
        const uint64_t distiller=d.guid;
        scheduler.schedule(kWarlordsRageMs,[this,distiller](LocalTaskContext&){
            if(auto* dd=creatureUnit(distiller);dd&&!dd->dead)addAura(kWarlordsRageProc,guid);});
    }
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);_justEngagedWith();
        scheduler.schedule(20000,36000,[this](LocalTaskContext& c){doCastSelf(kSpellReflection);c.repeat(20000,36000);})
            .schedule(7000,14000,[this](LocalTaskContext& c){doCastRandomTarget(kImpale,0,10.f);c.repeat(7500,12500);})
            .schedule(15000,[this](LocalTaskContext& c){doCastVictim(kHeadCrack);c.repeat(45000,55000);})
            .schedule(20000,[this](LocalTaskContext& c){
                talk(kSayRegen);talk(kEmoteDistiller);
                if(auto* d=findNearestCreature(kNagaDistiller,8.f))startDistiller(*d);
                else if(auto* far=findNearestCreature(kNagaDistiller,100.f)) {
                    moveFollow(far->guid,8.f,0.f);
                    scheduler.schedule(1000,[this](LocalTaskContext& chase){
                        if(auto* dd=findNearestCreature(kNagaDistiller,8.f)){startDistiller(*dd);moveChase();}
                        else chase.repeat();});
                }
                c.repeat(45000);});
    }
    void killedUnit(uint64_t victim) override {if(playerUnit(victim))talk(kSaySlay);}
    void justDied(uint64_t) override {
        talk(kSayDeath);_justDied();
        for(auto* d:creaturesWithEntryInRange(kNagaDistiller,200.f))if(!d->dead)g.npcKillSelf(*d,players());
    }
};

// port 17976 boss_commander_sarannis Outland/TempestKeep/botanica/boss_commander_sarannis.cpp
// boss_commander_sarannis (normal difficulty): her line at the pull; below 55 % her summoning emote and line, 1 s later
// Summon Reinforcements - spell_commander_sarannis_summon_reinforcements' four casts: a Bloodwarder Mender and three
// Reservists; Arcane Resonance on the tank at 20 s (27 s) with its line (50 %). Arcane Devastation (34799, its aura script
// takes Arcane Resonance away) is not reproduced and left out with its line. A slay line for a character, a death line.
struct PortCommanderSarannis : LocalBossAI {
    enum : uint32_t { kArcaneResonance=34794, kSummonMender1=34810, kSummonReservist1=34817, kSummonReservist2=34818, kSummonReservist3=34819 };
    enum : uint8_t { kSayAggro=0, kSayKill=1, kSayArcaneResonance=2, kSayArcaneDevastation=3, kEmoteSummon=4, kSaySummon=5, kSayDeath=6 };
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();talk(kSayAggro);
        // 4.1707 !IsHeroic(): the reinforcements below 55 %; heroic: ScheduleReinforcements at the pull - every minute (IsHeroic() ? 1min : 1s,
        // repeated only in heroic).
        if(!isHeroic())scheduleHealthCheck({55},[this]{scheduleReinforcements();});
        else scheduleReinforcements();
        scheduleTimedEvent(20000,20000,[this]{if(urand(0,1))talk(kSayArcaneResonance);doCastVictim(kArcaneResonance);},27000);
    }
    void scheduleReinforcements() {
        scheduler.schedule(isHeroic()?60000:1000,[this](LocalTaskContext& c){
            talk(kEmoteSummon);talk(kSaySummon);
            for(const uint32_t spell:{uint32_t(kSummonMender1),uint32_t(kSummonReservist1),uint32_t(kSummonReservist2),uint32_t(kSummonReservist3)})doCastAOE(spell,true);
            if(isHeroic())c.repeat();});
    }
    void killedUnit(uint64_t victim) override {if(playerUnit(victim))talk(kSayKill);}
    void justDied(uint64_t) override {_justDied();talk(kSayDeath);}
};

// port 17980 boss_laj Outland/TempestKeep/botanica/boss_laj.cpp
// boss_laj: Damage Immune: Shadow and his default model at the reset; every 35 s (first 30 s) another of the five
// immunities with its model (the previous one removed); every 30 s (first 20 s) Teleport Self, passive, and 2.5 s later his
// summoning emote, a Thorn Lasher and a Thorn Flayer, aggressive again. Allergic Reaction (34697, its proc row) is not
// reproduced and left out.
struct PortLaj : LocalBossAI {
    enum : uint32_t { kTeleportSelf=34673, kSummonLasher1=34681, kSummonFlayer1=34682,
                      kImmuneArcane=34304, kImmuneFire=34305, kImmuneFrost=34306, kImmuneNature=34308, kImmuneShadow=34309 };
    enum : uint8_t { kEmoteSummon=0 };
    struct Transform { uint32_t spell, model; };
    static constexpr Transform kTransforms[5]={{kImmuneShadow,13109},{kImmuneArcane,14213},{kImmuneFire,13110},{kImmuneFrost,14112},{kImmuneNature,14214}};
    Transform last=kTransforms[0];
    using LocalBossAI::LocalBossAI;
    void reset() override {_reset();self->displayId=13109;last=kTransforms[0];doCastSelf(kImmuneShadow,true);}
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        scheduleTimedEvent(30000,30000,[this]{
            removeAurasDueToSpell(last.spell);
            std::vector<Transform> options;for(const auto& t:kTransforms)if(t.spell!=last.spell)options.push_back(t);
            if(options.empty())return;
            last=options[urand(0,uint32_t(options.size()-1))];self->displayId=last.model;doCastSelf(last.spell,true);},35000);
        scheduleTimedEvent(20000,20000,[this]{
            doCastSelf(kTeleportSelf);setReactState(0);stopMoving();
            scheduler.schedule(2500,[this](LocalTaskContext&){talk(kEmoteSummon);doCastAOE(kSummonLasher1,true);doCastAOE(kSummonFlayer1,true);setReactState(2);moveChase();});},30000);
    }
};

// port 18371 boss_shirrak_the_dead_watcher Outland/Auchindoun/AuchenaiCrypts/boss_shirrak_the_dead_watcher.cpp
// boss_shirrak_the_dead_watcher: every 3 s Inhibit Magic on each living character within 45 yd (refreshed; off for
// the others); Attract Magic at 28 s (30 s), the Carnivorous Bite group pushed 1.5 s; Carnivorous Bite at 10 s (10 s); at
// 17 s (15-20 s) a Focus Fire at a random character within 60 yd (7 s) with his emote, three Focus Fire casts at it 3, 3.5
// and 4 s later - each hit makes the flare cast Fiery Blast at itself - and he is rooted for 5 s. Inhibit Magic's stack
// count by distance (4 / 3 / 2 / 1 within 15 / 25 / 35 / 45 yd) is not kept: one application; the flare's visual (32286) is
// not shown.
struct PortShirrak : LocalBossAI {
    enum : uint32_t { kInhibitMagic=32264, kAttractMagic=32265, kCarnivorousBite=36383, kFieryBlast=32302, kFocusCast=32300, kFocusFire=18374 };
    enum : uint8_t { kGroupBite=1, kEmoteFocused=0 };
    uint64_t focus=0;
    using LocalBossAI::LocalBossAI;
    void enterEvadeMode() override {holdChase(false);LocalBossAI::enterEvadeMode();}
    void reset() override {_reset();focus=0;holdChase(false);}
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        scheduler.schedule(1,[this](LocalTaskContext& c){
            for(auto* p:players())if(p&&p->mapId==self->mapId&&p->instanceId==self->instanceId) {
                const bool within=!p->dead&&p->health&&distance2(p->x,p->y,p->z,self->x,self->y,self->z)<45.f*45.f;
                if(within)addAura(kInhibitMagic,p->guid);
                else std::erase_if(g.npcPeriodic,[&](const auto& a){const bool gone=a.target==p->guid&&a.spell==kInhibitMagic;if(gone){g.npcControlEnded(a,p);g.npcAuraRemoved(a);}return gone;});
            }
            c.repeat(3000);})
            .schedule(28000,[this](LocalTaskContext& c){doCastSelf(kAttractMagic);c.rescheduleGroup(kGroupBite,1500);c.repeat(30000);})
            .scheduleGroup(10000,kGroupBite,[this](LocalTaskContext& c){doCastSelf(kCarnivorousBite);c.repeat(10000);})
            .schedule(17000,[this](LocalTaskContext& c){
                if(const uint64_t t=selectTarget(Select::Random,0,60.f,true)) {
                    float x,y,z;
                    if(unitPosition(t,x,y,z))if(auto* flare=summon(kFocusFire,x,y,z,0.f,kLocalSummonTimed,7000))focus=flare->guid;
                    talk(kEmoteFocused,t);
                }
                c.repeat(15000,20000);
                for(const uint32_t at:{3000u,3500u,4000u})scheduler.schedule(at,[this](LocalTaskContext&){if(creatureUnit(focus))doCast(focus,kFocusCast,true);});
                scheduler.schedule(5000,[this](LocalTaskContext&){holdChase(false);});
                holdChase(true);});
    }
    void spellHitTarget(uint64_t target,uint32_t spell) override {if(spell==kFocusCast)if(auto* flare=creatureUnit(target))castSpellBy(*flare,flare->guid,kFieryBlast);}
    void updateAI(uint32_t diff) override {scheduler.update(diff);if(!updateVictim())return;doMeleeAttackIfReady();}
};

// port 17990 npc_underbog_mushroom Outland/CoilfangReservoir/underbog/boss_hungarfen.cpp
// an Underbog Mushroom (Hungarfen's Spawn Mushrooms summon): passive, it neither moves nor attacks. Its growth, its
// Spore Cloud and its going are timed by Hungarfen's port (mushroomTick), which summoned it; Shrink 31691 / Grow 31698 (the
// scale) are not shown.
struct PortUnderbogMushroom : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(0);setCombatMovement(false);sightAggro=false;}
    void updateAI(uint32_t) override {}
};

// port 17770 boss_hungarfen Outland/CoilfangReservoir/underbog/boss_hungarfen.cpp
// boss_hungarfen (normal difficulty): below 20 % he roots himself, roars (emote) and casts Foul Spores, his other
// tasks delayed 11 s, and frees himself 11 s later. 4.1900 the Underbog Mushrooms are carried: every 10 s (heroic 2.4-3.6 s)
// a random character's Spawn Mushrooms (31692, a spell_dbc row: SUMMON 17990 at a random point within 5 yd of the
// character) brings one (npc_underbog_mushroom: shrunk, growing every 2 s); at its tenth growth (20 s) Spore Cloud 34168 -
// 1081-1321 nature within 8 yd, and every 3 s while it stands its trigger Spore Cloud 31689 (361-541 nature every 2 s for
// 20 s on the characters within 8 yd, as Hungarfen's: spell_spore_cloud) - and 6 s later it is gone. His reset despawns them
// (Despawn Underbog Mushrooms 34874). The shrink / grow scale is not shown.
struct PortHungarfen : LocalBossAI {
    enum : uint32_t { kFoulSpores=31673, kMushroomNpc=17990 };
    enum : uint8_t { kEmoteRoars=0 };
    struct Mushroom { uint64_t npc; float x,y,z; uint32_t ageMs,cloudTickMs; };
    struct Spore { uint64_t player; uint32_t ms,tickMs; };
    std::vector<Mushroom> mushrooms;std::vector<Spore> spores;
    using LocalBossAI::LocalBossAI;
    void despawnMushrooms(){for(const auto& m:mushrooms)if(auto* n=g.npc(m.npc);n&&!n->dead)despawnOrUnsummon(*n);mushrooms.clear();spores.clear();}
    void spawnMushroom(const LocalRealmPlayer& p) { // SPELL_SPAWN_MUSHROOMS at a random spot within 5 yd
        const float a=float(urand(0,628))/100.f,d=float(urand(0,500))/100.f;
        const float x=p.x+d*std::cos(a),y=p.y+d*std::sin(a),z=p.z;
        auto* n=summon(kMushroomNpc,x,y,z,0.f,kLocalSummonTimed,30000);
        if(n){n->npcReactState=0;}
        mushrooms.push_back({n?n->guid:0,x,y,z,0,0});
    }
    void mushroomTick(uint32_t diff) {
        for(auto& m:mushrooms) {
            const uint32_t before=m.ageMs;m.ageMs+=diff;
            if(before<20000&&m.ageMs>=20000) { // the tenth growth: SPELL_SPORE_CLOUD
                for(auto* p:players())if(p&&!p->dead&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&distance2(p->x,p->y,p->z,m.x,m.y,m.z)<=64.f)
                    g.npcAuraDamage(me(),*p,34168,8,urand(1081,1321),players(),false);
                m.cloudTickMs=3000;
            }
            if(m.ageMs>=20000&&m.ageMs<26000) {
                if(m.cloudTickMs>diff)m.cloudTickMs-=diff;
                else {
                    m.cloudTickMs+=3000;
                    for(auto* p:players())if(p&&!p->dead&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&distance2(p->x,p->y,p->z,m.x,m.y,m.z)<=64.f) {
                        std::erase_if(spores,[&](const Spore& s){return s.player==p->guid;});spores.push_back({p->guid,20000,2000});
                    }
                }
            }
            if(m.ageMs>=26000)if(auto* n=g.npc(m.npc);n&&!n->dead)despawnOrUnsummon(*n);
        }
        std::erase_if(mushrooms,[](const Mushroom& m){return m.ageMs>=26000;});
        for(auto& s:spores) {
            s.ms=s.ms>diff?s.ms-diff:0;
            if(s.tickMs>diff){s.tickMs-=diff;continue;}
            s.tickMs+=2000;
            if(auto* p=playerUnit(s.player);p&&!p->dead)g.npcAuraDamage(me(),*p,31689,8,urand(361,541),players(),false);
        }
        std::erase_if(spores,[](const Spore& s){return !s.ms;});
    }
    void updateAI(uint32_t diff) override {mushroomTick(diff);LocalBossAI::updateAI(diff);}
    void reset() override {
        _reset();
        despawnMushrooms(); // DoCastAOE(SPELL_DESPAWN_MUSHROOMS)
        scheduleHealthCheck({20},[this]{
            holdChase(true);talk(kEmoteRoars);doCastSelf(kFoulSpores);scheduler.delayAll(11000);
            scheduler.schedule(11000,[this](LocalTaskContext&){holdChase(false);});});
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        // IsHeroic() ? 2.4-3.6 s : 10 s: a random character's Spawn Mushrooms
        scheduler.schedule(isHeroic()?urand(2400,3600):10000u,[this](LocalTaskContext& c){
            if(auto* p=playerUnit(selectTarget(Select::Random,0,0.f,true)))spawnMushroom(*p);
            c.repeat(isHeroic()?urand(2400,3600):10000u);
        });
        if(isHeroic()) // 4.1707 IsHeroic(): Acid Geyser 38739 at 6 s (8.5-11 s)
            scheduler.schedule(6000,[this](LocalTaskContext& c){doCastAOE(38739);c.repeat(8500,11000);});
    }
};

// port 18732 boss_grandmaster_vorpil Outland/Auchindoun/ShadowLabyrinth/boss_grandmaster_vorpil.cpp
// boss_grandmaster_vorpil (normal difficulty): his intro line at the first character in sight; at the pull his line and
// the five Void Portals (each casts its visual at itself); Shadow Bolt Volley at 9.7-20 s (that interval again); at 36.4 s
// (36.4-44.95 s) he moves to his platform spot and 1 s later Rain of Fire on himself; a Void Traveler at a random portal at
// 10.9 s, then ever faster (13.3 s twice, 12.1, 10.9, 9.7 twice, 7.2 twice, 6 s, then 4.8 s), with his help line the first
// time. A slay line for a character, a death line. Draw Shadows (33563: the characters pulled to him) is not reproduced and
// left out - the rain falls where he stands.
struct PortGrandmasterVorpil : LocalBossAI {
    enum : uint32_t { kRainOfFire=33617, kShadowboltVolley=33841, kVoidPortalVisual=33569, kVoidTraveler=19226, kVoidPortal=19224 };
    enum : uint8_t { kSayIntro=0, kSayAggro=1, kSayHelp=2, kSaySlay=3, kSayDeath=4 };
    static constexpr float kVorpilPosition[3]={-253.548f,-263.646f,17.0864f};
    static constexpr float kPortals[5][4]={{-208.411f,-263.652f,17.086313f,3.12187f},{-261.676f,-297.69f,17.087011f,1.36025f},
        {-282.272f,-240.432f,12.683899f,5.58017f},{-291.833f,-268.595f,12.682545f,0.047734f},{-303.966f,-255.759f,12.683404f,6.01283f}};
    bool sayIntro=false,sayHelp=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {_reset();sayHelp=false;}
    static uint32_t voidSpawnDelay(uint32_t count) {
        switch(count){case 1:case 2:return 13300;case 3:return 12100;case 4:return 10900;case 5:case 6:return 9700;case 7:case 8:return 7200;case 9:return 6000;default:return 4800;}
    }
    void spawnVoidTraveler() {
        const auto& at=kPortals[urand(0,4)];
        summon(kVoidTraveler,at[0],at[1],at[2],at[3],kLocalSummonCorpseTimed,5000);
        if(!sayHelp){talk(kSayHelp);sayHelp=true;}
    }
    void justSummoned(LocalRealmNpc& s) override {
        summons.push_back(s.guid); // summons.Summon alone (no zone)
        if(s.entry==kVoidPortal)castSpellBy(s,s.guid,kVoidPortalVisual);
    }
    void killedUnit(uint64_t victim) override {if(playerUnit(victim))talk(kSaySlay);}
    void justDied(uint64_t) override {talk(kSayDeath);_justDied();}
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);_justEngagedWith();
        for(const auto& at:kPortals)summon(kVoidPortal,at[0],at[1],at[2],at[3],kLocalSummonCorpse,3000000);
        scheduler.schedule(9700,20000,[this](LocalTaskContext& c){doCastAOE(kShadowboltVolley);c.repeat(9700,20000);})
            .schedule(36400,[this](LocalTaskContext& c){
                nearTeleportTo(kVorpilPosition[0],kVorpilPosition[1],kVorpilPosition[2],0.f);stopMoving();
                scheduler.schedule(1000,[this](LocalTaskContext&){doCastSelf(kRainOfFire);moveChase();});
                c.repeat(36400,44950);})
            .schedule(10900,[this](LocalTaskContext& c){spawnVoidTraveler();c.repeat(voidSpawnDelay(c.repeatCounter()));});
        if(isHeroic()) // 4.1707 IsHeroic(): Banish 38791 at a random character within 30 yd at 17-28 s (again)
            scheduler.schedule(17000,28000,[this](LocalTaskContext& c){doCastRandomTarget(38791,0,30.f,true);c.repeat(17000,28000);});
    }
    void moveInLineOfSight(uint64_t who) override {if(!sayIntro&&playerUnit(who)){talk(kSayIntro);sayIntro=true;}}
};

// port 19226 npc_voidtraveler Outland/Auchindoun/ShadowLabyrinth/boss_grandmaster_vorpil.cpp
// npc_voidtraveler: passive, it follows its summoner (Vorpil); every second, once within his melee range, Sacrifice on
// itself and 1.2 s later Shadow Nova around it and 4 % of Vorpil's maximum health to him, then it dies 0.1 s later.
// Empowering Shadows (33783, Vorpil's stacking damage buff) is not reproduced and left out.
struct PortVoidTraveler : LocalCreatureAI {
    enum : uint32_t { kSacrifice=33587, kShadowNova=33846 };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        setReactState(0);scheduler.cancelAll();
        if(self->npcSummoner&&creatureUnit(self->npcSummoner))moveFollow(self->npcSummoner,0.f,0.f);
        scheduler.schedule(1000,[this](LocalTaskContext& c){
            auto* vorpil=creatureUnit(self->npcSummoner);
            if(!vorpil||vorpil->dead)return;
            if(!withinMeleeRange(vorpil->guid)){c.repeat();return;}
            doCastSelf(kSacrifice);
            scheduler.schedule(1200,[this](LocalTaskContext&){
                if(auto* v=creatureUnit(self->npcSummoner);v&&!v->dead){
                    doCastAOE(kShadowNova,true);
                    v->health=std::min(v->maxHealth,v->health+uint32_t(uint64_t(v->maxHealth)*4/100));
                }
                scheduler.schedule(100,[this](LocalTaskContext&){g.npcKillSelf(me(),players());});
            });
        });
    }
    void updateAI(uint32_t diff) override {scheduler.update(diff);}
};

// port 17826 boss_swamplord_muselek Outland/CoilfangReservoir/underbog/boss_swamplord_muselek.cpp
// boss_swamplord_muselek: his line at the pull; every 3 s Shoot at his victim when it stands 10-30 yd off in sight
// (he stops to shoot), else he chases it; Knock Away on the tank in melee range at 15-30 s (repeating that interval),
// Multi-Shot on the tank at 10-15 s (20-30 s); at 30-40 s (12-16 s) a random character within 40 yd is marked and 8 s later
// Aimed Shot at it, his other tasks delayed 5 s. A kill line, a death line. Throw Freezing Trap (31946, an object the realm
// does not place) and Hunter's Mark (31615, its spell group) are not reproduced and left out; his step back from the tank
// (MoveForwards) is not kept.
struct PortSwamplordMuselek : LocalBossAI {
    enum : uint32_t { kShoot=22907, kKnockaway=18813, kMultishot=34974, kAimedShot=31623 };
    enum : uint8_t { kSayAggro=1, kSayKill=2, kSayJustDied=3 };
    bool canChase=true;uint64_t markTarget=0;
    using LocalBossAI::LocalBossAI;
    void reset() override {_reset();canChase=true;markTarget=0;holdChase(false);}
    void justDied(uint64_t) override {_justDied();talk(kSayJustDied);}
    void killedUnit(uint64_t) override {talk(kSayKill);}
    bool canShootVictim() {
        const uint64_t v=victim();
        if(!v||!withinLOS(v)||!withinDist(v,30.f)||withinDist(v,10.f)){canChase=true;return false;}
        return true;
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();talk(kSayAggro);
        scheduler.schedule(3000,[this](LocalTaskContext& c){
            if(canShootVictim()){doCastVictim(kShoot);holdChase(true);canChase=false;}
            else if(canChase)holdChase(false);
            c.repeat();})
            .schedule(15000,30000,[this](LocalTaskContext& c){if(victim()&&withinMeleeRange(victim()))doCastVictim(kKnockaway);c.repeat(15000,30000);})
            .schedule(10000,15000,[this](LocalTaskContext& c){doCastVictim(kMultishot);c.repeat(20000,30000);})
            .schedule(30000,40000,[this](LocalTaskContext& c){
                if(const uint64_t t=selectTarget(Select::Random,0,40.f,false,true)) {
                    markTarget=t;canChase=false;
                    scheduler.schedule(8000,[this](LocalTaskContext&){
                        if(markTarget&&(playerUnit(markTarget)||creatureUnit(markTarget))){scheduler.delayAll(5000);doCast(markTarget,kAimedShot);canChase=true;}});
                }
                c.repeat(12000,16000);});
    }
};

// port 24744 boss_vexallus EasternKingdoms/MagistersTerrace/boss_vexallus.cpp
// boss_vexallus (normal difficulty): his line at the pull; Chain Lightning at a random character at 5 s (8 s), Arcane
// Shock at a random character at 5 s (5 s). At 85, 70, 55, 40 and 25 % (checked each second, 5 s apart) his energy line and
// emote and Summon Pure Energy; each Pure Energy, passive, follows a random character of his threat list. Below 20 %, once
// the fifth has come and 5 s passed, all his tasks end and Overload with its line and emote. A kill line for a character.
// The energy's Energy Feedback channel at its character (44328) and the Energy Feedback its killer gains (44335) are not
// reproduced and left out.
struct PortVexallus : LocalBossAI {
    enum : uint32_t { kChainLightning=44318, kOverload=44352, kArcaneShock=44319, kSummonPureEnergy=44322 };
    enum : uint8_t { kSayAggro=0, kSayEnergy=1, kSayOverload=2, kSayKill=3, kEmoteDischargeEnergy=4, kEmoteOverload=5 };
    bool energyCooldown=false;uint8_t energyCount=0;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        _reset();energyCooldown=false;energyCount=0;
        scheduleHealthCheck({85,70,55,40,25},[this]{
            scheduler.schedule(1000,[this](LocalTaskContext& c){
                if(energyCooldown){c.repeat(5000);return;}
                talk(kSayEnergy);talk(kEmoteDischargeEnergy);
                if(isHeroic()){doCastSelf(46154);doCastSelf(46159);}else doCastSelf(kSummonPureEnergy); // 4.1707 IsHeroic(): the two heroic summons 46154 / 46159
                energyCooldown=true;++energyCount;
                scheduler.schedule(5000,[this](LocalTaskContext&){energyCooldown=false;});});
        });
        scheduleHealthCheck({20},[this]{
            scheduler.schedule(1000,[this](LocalTaskContext& c){
                if(energyCount==5&&!energyCooldown){scheduler.cancelAll();talk(kSayOverload);talk(kEmoteOverload);doCastSelf(kOverload,true);}
                else c.repeat(5000);});
        });
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();talk(kSayAggro);
        scheduleTimedEvent(5000,5000,[this]{doCastRandomTarget(kChainLightning);},8000);
        scheduleTimedEvent(5000,5000,[this]{doCastRandomTarget(kArcaneShock);},5000);
    }
    void killedUnit(uint64_t victim_) override {if(playerUnit(victim_))talk(kSayKill);}
    void justSummoned(LocalRealmNpc& s) override {
        if(const uint64_t t=selectTarget(Select::Random,0)){s.npcReactState=0;moveFollowBy(s,t,0.f,0.f);}
        summons.push_back(s.guid);
    }
};
