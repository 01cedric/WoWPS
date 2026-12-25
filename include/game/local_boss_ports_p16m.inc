// package 16: the last boss_* scripts of AzerothCore 4e80596 without a port - Anzu (Sethekk Halls) with his three
// bird spirits, Razorgore the Untamed (Blackwing Lair), and the Ulduar helper scripts named boss_*: the Flame Leviathan's
// seat, defense turret, overload device and pyrite safety container, Freya's Iron Roots and Eonar's Gift, Kologarn's
// Focused Eyebeams, Thorim's Lightning Orb and Sif's Blizzard (the Thorim Controller), Yogg-Saron's Influence Tentacle and
// the Voice of Yogg-Saron.
// Note: most Ulduar helpers here run spells the generator refuses (listed at each port), so their summoners' ports do not
// summon them (see local_boss_ports_uld*.inc); these ports carry the scripts' own behaviour for when they are created.

// port 23035 boss_anzu Outland/Auchindoun/SethekkHalls/boss_anzu.cpp
// Anzu (heroic Sethekk Halls). Created not attackable with Shadowform (40973); 1 s in he turns immune to all with
// SAY_ANZU_INTRO1, at 16 s his flags are cleared, Shadowform goes, SAY_ANZU_INTRO2 and he is in combat with the zone. Reset:
// the health checks at 66 % and 33 %: SAY_SUMMON, Banish Self (42354) and five Broods of Anzu (23132) 20 yd around him and
// 25 yd up (30 s out-of-combat despawn), the scheduler held 10 s; the last brood dead lifts the banish. Engaged: the Hawk,
// Falcon and Eagle Spirits at their spots; Paralyzing Screech at 14 s (23 s), Cyclone at a random character within 45 yd
// past the top nine of his threat list at 8 s (22-27 s) - each holding the scheduler 3 s.
// Deviation: Spell Bomb (40303, at 5 s every 16-24.5 s) is refused by the generator (its proc) and not cast.
struct PortAnzu : LocalBossAI {
    enum : uint32_t { kParalyzingScreech=40184,kCyclone=40321,kBanishSelf=42354,kShadowform=40973,kBrood=23132,kHawk=23134,
                      kFalcon=23135,kEagle=23136 };
    enum : uint8_t { kSayIntro1=0,kSayIntro2=1,kSaySummon=2 };
    uint32_t talkTimer=1;
    using LocalBossAI::LocalBossAI;
    void initializeAI() override {
        setUnitFlag(kLocalUnitFlagNonAttackable,true); // ReplaceAllUnitFlags(UNIT_FLAG_NON_ATTACKABLE)
        addAura(kShadowform,guid);
        LocalBossAI::initializeAI();
    }
    void reset() override {
        LocalBossAI::reset();
        healthChecks.clear();
        scheduleHealthCheck({66,33},[this]{summonBroods();scheduler.delayAll(10000);});
    }
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {
        if(s.entry!=kBrood)return;
        std::erase(summons,s.guid);
        const bool broodLeft=std::any_of(summons.begin(),summons.end(),[&](uint64_t id){
            const auto* m=creatureUnit(id);return m&&m->entry==kBrood&&m->health;});
        if(!broodLeft)removeAurasDueToSpell(kBanishSelf);
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        summon(kHawk,-96.4816f,304.236f,26.5135f,5.23599f,kLocalSummonManual,0);
        summon(kFalcon,-72.3434f,290.861f,26.4851f,3.29867f,kLocalSummonManual,0);
        summon(kEagle,-99.5906f,276.661f,26.8467f,0.750492f,kLocalSummonManual,0);
        scheduler.schedule(14000,[this](LocalTaskContext& c){doCastSelf(kParalyzingScreech);c.repeat(23000);scheduler.delayAll(3000);});
        scheduler.schedule(8000,[this](LocalTaskContext& c){
            if(const uint64_t t=selectTarget(Select::Random,9,45.f,true,false))doCast(t,kCyclone);
            c.repeat(22000,27000);scheduler.delayAll(3000);});
    }
    void summonBroods() {
        talk(kSaySummon);
        doCastSelf(kBanishSelf,true);
        for(uint8_t i=0;i<5;++i) {
            const float a=self->orientation+float(i);
            summon(kBrood,self->x+20.f*std::cos(a),self->y+20.f*std::sin(a),self->z+25.f,0.f,kLocalSummonTimedOutOfCombat,30000);
        }
    }
    void updateAI(uint32_t diff) override {
        if(talkTimer) {
            talkTimer+=diff;
            if(talkTimer>=1000&&talkTimer<10000) {
                setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,true); // SetImmuneToAll(true)
                talk(kSayIntro1);
                talkTimer=10000;
            } else if(talkTimer>=16000) {
                setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false); // UNIT_FLAG_NONE
                removeAurasDueToSpell(kShadowform);
                talk(kSayIntro2);
                talkTimer=0;
                setInCombatWithZone();
            }
        }
        LocalBossAI::updateAI(diff);
    }
};

// port 23134 npc_anzu_spirit Outland/Auchindoun/SethekkHalls/boss_anzu.cpp
// port 23135 npc_anzu_spirit Outland/Auchindoun/SethekkHalls/boss_anzu.cpp
// port 23136 npc_anzu_spirit Outland/Auchindoun/SethekkHalls/boss_anzu.cpp
// Anzu's bird spirits. Summoned: every 2.4 s, without Stoneform (40308) their SAY_STONED, Freeze Anim (16245) and
// Stoneform on themselves. Reset stops the check.
// Deviation: AzerothCore first checks for a druid's Regrowth on the spirit, which takes the stone form off and casts the
// spirit's boon (Hawk 40237, Falcon 40241, Eagle 40240); the three boons are refused by the generator, so the check is not
// run and the spirits stay stone.
struct PortAnzuSpirit : LocalCreatureAI {
    enum : uint32_t { kFreezeAnim=16245,kStoneform=40308 };
    enum : uint8_t { kSayStoned=0 };
    uint32_t checkTimer=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {checkTimer=0;}
    void isSummonedBy(uint64_t) override {checkTimer=1;}
    void updateAI(uint32_t diff) override {
        if(!checkTimer)return;
        if(checkTimer>diff){checkTimer-=diff;return;}
        checkTimer=2400;
        if(!unitHasAura(guid,kStoneform)){talk(kSayStoned);doCastSelf(kFreezeAnim,true);doCastSelf(kStoneform,true);}
    }
};

// port 12435 boss_razorgore EasternKingdoms/BlackrockMountain/BlackwingLair/boss_razorgore.cpp
// Razorgore the Untamed, his second phase (DoChangePhase): every aura off, Warming Flames (23040) on himself; Cleave
// at his victim at 15 s (7-10 s), War Stomp at 35 s (15-25 s), Fireball Volley at 7 s (12-15 s), Conflagration at 12 s
// (30 s); his death is the encounter's.
// Deviation: the first phase needs a character controlling Razorgore from the Orb of Domination (Mind Control 19832, a
// player charm the realm does not have) to destroy the eggs (spell_egg_event), and the instance's troop waves
// (DATA_EGG_EVENT) are not ported; so the port starts in the second phase on engage - there is no phase-one death (Explode
// Orb 20037 / Explosion 20038, refused anyway) and no egg lines.
struct PortRazorgore : LocalBossAI {
    enum : uint32_t { kCleave=19632,kWarStomp=24375,kFireballVolley=22425,kConflagration=23023,kWarmingFlames=23040,
                      evCleave=1,evStomp=2,evFireball=3,evConflagration=4 };
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        events.schedule(evCleave,15000);events.schedule(evStomp,35000);events.schedule(evFireball,7000);events.schedule(evConflagration,12000);
        removeAllAuras();
        doCastSelf(kWarmingFlames,true);
    }
    void executeEvent(uint32_t e) override {
        switch(e) {
            case evCleave:doCastVictim(kCleave);events.schedule(evCleave,urand(7000,10000));break;
            case evStomp:doCastVictim(kWarStomp);events.schedule(evStomp,urand(15000,25000));break;
            case evFireball:doCastVictim(kFireballVolley);events.schedule(evFireball,urand(12000,15000));break;
            case evConflagration:doCastVictim(kConflagration);events.schedule(evConflagration,30000);break;
            default:break;
        }
    }
};

/// 4.1697 the hull a creature rides (the realm's accessory seats, vehicleRiders), and the rider of a hull's seat.
#define P16M_HULL_OF(id) [&]()->LocalRealmNpc*{for(const auto& r:g.vehicleRiders)if(r.rider==(id))return creatureUnit(r.vehicle);return nullptr;}()
#define P16M_RIDER_OF(id,s) [&]()->LocalRealmNpc*{for(const auto& r:g.vehicleRiders)if(r.vehicle==(id)&&r.seat==(s))return creatureUnit(r.rider);return nullptr;}()
static constexpr uint32_t kP16mSpellClickFlag=0x01000000; // UNIT_NPC_FLAG_SPELLCLICK

// port 33114 boss_flame_leviathan_seat Northrend/Ulduar/Ulduar/boss_flame_leviathan.cpp
// a Flame Leviathan Seat (VehicleAI). Passive, attacks nothing. Reset: outside a 25-man raid the seat riding the
// Leviathan in his seat 0 or 1 despawns 2 s later. A character boarding its seat 0 (SEAT_PLAYER): the turret in its seat 1
// becomes selectable and attacks the character, the Leviathan says FLAME_LEVIATHAN_SAY_PLAYER_RIDING and is in combat
// with the zone, the overload device in its seat 2 becomes spell-clickable; leaving it: the turret not selectable, immune
// to all and evading, the device's spell click off.
// Deviations: the boarding character's immunities (Flame Vents trigger 63847, Missile Barrage, Battering Ram, Hodir's Fury
// stun) and the leaving character's Smoke Trail (63575, refused) are not carried, nor the seat's evade reinstalling its
// accessories. The Leviathan port carries no seats (the realm's vehicle catalog does not install his accessories).
// The Leviathan's line is spoken through his installed creature_text without a "talkers" entry (the generator refuses a
// vehicle creature as a talker).
struct PortFlameLeviathanSeat : LocalCreatureAI {
    enum : uint8_t { kSeatPlayer=0,kSeatTurret=1,kSeatDevice=2,kSayPlayerRiding=10 };
    bool pending10ManDespawn=false;uint32_t despawnCheckTimer=0;
    using LocalCreatureAI::LocalCreatureAI;
    void initializeAI() override {setReactState(0);reset();}
    void reset() override {pending10ManDespawn=!is25ManRaid();despawnCheckTimer=0;}
    void enterEvadeMode() override {}
    void updateAI(uint32_t diff) override {
        if(!pending10ManDespawn)return;
        despawnCheckTimer+=diff;
        if(despawnCheckTimer<2000)return;
        pending10ManDespawn=false;
        for(const auto& r:g.vehicleRiders)
            if(r.rider==guid&&(r.seat==0||r.seat==1)){self->npcDespawnPending=true;self->npcDespawnDelayMs=1;break;}
    }
    void passengerBoarded(uint64_t who,bool apply) override {
        auto* p=playerUnit(who);
        auto* leviathan=P16M_HULL_OF(guid);
        if(!p||!leviathan||p->vehicleSeat!=kSeatPlayer)return;
        if(auto* turret=P16M_RIDER_OF(guid,kSeatTurret)) {
            if(apply) {
                g.npcSetUnitFlags(*turret,0xffffffffu,false);
                attackStart(*turret,who);
                talkOf(*leviathan,kSayPlayerRiding);
                doZoneInCombat(leviathan);
            } else {
                g.npcSetUnitFlags(*turret,0xffffffffu,false);
                g.npcSetUnitFlags(*turret,kLocalUnitFlagNotSelectable|kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,true);
                enterEvadeModeOf(*turret);
            }
        }
        if(auto* device=P16M_RIDER_OF(guid,kSeatDevice)){device->npcFlagsOverridden=true;device->npcFlagsOverride=apply?kP16mSpellClickFlag:0;}
    }
};

// port 33142 boss_flame_leviathan_defense_turret Northrend/Ulduar/Ulduar/boss_flame_leviathan.cpp
// a Leviathan Defense Turret (TurretAI with its Flame Cannon 62402). It only fights a character riding a Flame
// Leviathan Seat (33114): damage from anyone else is nulled. Entering combat puts the Leviathan (its seat's hull) in combat
// with the zone. TurretAI: no movement, Flame Cannon at its victim whenever its swing is ready.
// Deviations: its death's Overload Circuit by the overload device (62399, refused), the killing-blow criteria and the
// killed rider's ejection are not carried.
struct PortLeviathanDefenseTurret : LocalCreatureAI {
    enum : uint32_t { kFlameCannon=62402,kSeat=33114 };
    bool setHealth=false,engagedOnce=false;uint32_t swingTimer=0;
    using LocalCreatureAI::LocalCreatureAI;
    void initializeAI() override {setCombatMovement(false);reset();}
    void reset() override {engagedOnce=false;swingTimer=0;}
    bool canAIAttack(uint64_t who) {
        auto* p=playerUnit(who);if(!p||!p->vehicleGuid)return false;
        const auto* hull=creatureUnit(p->vehicleGuid);return hull&&hull->entry==kSeat;
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {if(!canAIAttack(attacker)){setHealth=true;damage=0;}}
    void justEngagedWith(uint64_t) override {
        if(auto* seat=P16M_HULL_OF(guid))if(auto* leviathan=P16M_HULL_OF(seat->guid))doZoneInCombat(leviathan);
    }
    void updateAI(uint32_t diff) override {
        if(setHealth){self->health=std::min(self->health+1,self->maxHealth);setHealth=false;}
        if(!updateVictim()||!canAIAttack(victim()))return;
        if(swingTimer>diff){swingTimer-=diff;return;}
        if(doCastVictim(kFlameCannon))swingTimer=2000; // BaseAttackTime 2000
    }
};

// port 33143 boss_flame_leviathan_overload_device Northrend/Ulduar/Ulduar/boss_flame_leviathan.cpp
// an Overload Control Device (NullCreatureAI): no movement, no attack. Its spell click on the Leviathan takes its
// own click flag off, makes it not selectable and ejects the character in the seat's SEAT_PLAYER.
// the click reaches it (spellClick): its npc_spellclick spell Overload Circuit (62399, TARGET_UNIT_NEARBY_ENTRY: the
// Flame Leviathan) is carried as the Leviathan's SpellHit of it (doAction kActionOverloadCircuit, within 50 yd); the device is
// then not selectable and clicks no more until the Leviathan's shutdown ends (kActionReinstall). The seat ejection does not
// arise (the realm seats no character on the Leviathan).
struct PortFlameLeviathanOverloadDevice : LocalCreatureAI {
    static constexpr int32_t kActionOverloadCircuit=-3311301,kActionReinstall=-3311302;
    bool used=false;
    using LocalCreatureAI::LocalCreatureAI;
    void initializeAI() override {setReactState(0);setCombatMovement(false);}
    bool spellClick(uint64_t) override {
        if(used)return true;
        used=true;setUnitFlag(kLocalUnitFlagNotSelectable,true); // RemoveNpcFlag(SPELLCLICK), UNIT_FLAG_NOT_SELECTABLE
        if(auto* l=findNearestCreature(33113,50.f,true))doActionOf(*l,kActionOverloadCircuit);
        return true;
    }
    void doAction(int32_t a) override {if(a==kActionReinstall){used=false;setUnitFlag(kLocalUnitFlagNotSelectable,false);}}
    void updateAI(uint32_t) override {}
};

// port 33218 boss_flame_leviathan_safety_container Northrend/Ulduar/Ulduar/boss_flame_leviathan.cpp
// a Pyrite Safety Container (NullCreatureAI). 5 s after its creation, riding nothing and not falling yet, it drops
// to the ground under it (a point move with its entry as id); on arrival it summons Liquid Pyrite (33189), which casts
// Liquid Pyrite (62494) and Dust Cloud Impact (54740) on itself, and the container despawns.
struct PortPyriteSafetyContainer : LocalCreatureAI {
    enum : uint32_t { kLiquid=33189,kLiquidPyrite=62494,kDustCloudImpact=54740 };
    uint32_t allowTimer=0;bool falling=false;
    using LocalCreatureAI::LocalCreatureAI;
    void initializeAI() override {setReactState(0);}
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||id!=entry)return;
        if(auto* liquid=summon(kLiquid,self->x,self->y,self->z,self->orientation,kLocalSummonManual,0)) {
            castSpellBy(*liquid,liquid->guid,kLiquidPyrite,true);
            castSpellBy(*liquid,liquid->guid,kDustCloudImpact,true);
        }
        self->npcDespawnPending=true;self->npcDespawnDelayMs=1;
    }
    void updateAI(uint32_t diff) override {
        allowTimer+=diff;
        if(allowTimer<5000||falling||P16M_HULL_OF(guid))return;
        falling=true;
        movePoint(entry,self->x,self->y,g.groundZ(self->mapId,self->x,self->y,self->z));
    }
};

// port 33088 boss_freya_iron_root Northrend/Ulduar/Ulduar/boss_freya.cpp
// port 33168 boss_freya_iron_root Northrend/Ulduar/Ulduar/boss_freya.cpp
// Iron Roots / Strengthened Iron Roots (NullCreatureAI). Their death frees the summoner they hold: Iron Roots
// (Ironbranch's, 33088) takes Iron Roots 62283 off it, Strengthened Iron Roots (Freya's) 62861.
// summoned at the character by Ironbranch's and Freya's Iron Roots (uld2::ironRoots, local_boss_ports_uld2.inc) as the
// character's own summon. The root aura the force cast gives the character (62283 / 62861: rooted, 6013 / 5850 nature every
// 2 s) is put on it here when the realm runs that spell; when the spell is refused, its periodic damage is carried by the
// root while it lives (the rooting itself is then not kept).
// Deviation: the despawn-without-death release (OnDespawn) has no hook in the realm.
struct PortFreyaIronRoot : LocalCreatureAI {
    enum : uint32_t { kIronRootTrigger=33088,kIronRootsDamage=62283,kIronRootsFreyaDamage=62861 };
    uint64_t held=0;uint32_t tickMs=0;bool carried=false;
    using LocalCreatureAI::LocalCreatureAI;
    uint32_t rootSpell() const {return entry==kIronRootTrigger?kIronRootsDamage:kIronRootsFreyaDamage;}
    void initializeAI() override {setReactState(0);setCombatMovement(false);}
    void isSummonedBy(uint64_t summoner) override {
        if(!playerUnit(summoner))return;
        held=summoner;tickMs=2000;
        carried=!spellRuns(rootSpell());
        if(!carried)addAura(rootSpell(),summoner);
    }
    void updateAI(uint32_t diff) override {
        if(!carried||!held)return;
        auto* p=playerUnit(held);
        if(!p||p->dead||!p->health){held=0;return;}
        if(tickMs>diff){tickMs-=diff;return;}
        tickMs+=2000;
        const uint32_t amount=entry==kIronRootTrigger?6013:5850; // SPELL_AURA_PERIODIC_DAMAGE, nature
        osony::carriedDamage(*this,*p,rootSpell(),8,amount,amount);
    }
    void justDied(uint64_t) override {
        held=0;
        if(self->npcSummoner)removeAuraFromPlayer(self->npcSummoner,rootSpell());
    }
};

// port 33228 boss_freya_lifebinder Northrend/Ulduar/Ulduar/boss_freya.cpp
// Eonar's Gift (NullCreatureAI). Reset: Lifebinder's Gift visual (62579) and Auto Grow (62559) on itself; 12 s later
// Auto Grow goes and it despawns 2.5 s after.
// summoned by Freya's Lifebinder's Gift (local_boss_ports_uld2.inc). The heal at the 12 s mark (Lifebinder's Gift
// 62584, refused) is carried when the realm does not run it: 30 % of their health (60 % in a 25-man raid, 64185) to every
// living creature of the instance on Freya's side (TARGET_UNIT_DEST_AREA_ALLY, 50000 yd: the gift's faction).
// Deviation: Pheromones (62619, refused) is not cast.
struct PortEonarsGift : LocalCreatureAI {
    enum : uint32_t { kLifebinderVisual=62579,kAutoGrow=62559,kLifebinderHeal=62584,kLifebinderHeal25=64185 };
    uint32_t healTimer=0,despawnTimer=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        doCastSelf(kLifebinderVisual);doCastSelf(kAutoGrow);
        healTimer=12000;despawnTimer=0;
    }
    void updateAI(uint32_t diff) override {
        if(!healTimer)return;
        if(healTimer>diff){healTimer-=diff;return;}
        healTimer=0;
        removeAurasDueToSpell(kAutoGrow);
        const uint32_t heal=is25ManRaid()?kLifebinderHeal25:kLifebinderHeal;
        if(spellRuns(heal))doCastSelf(heal,true);
        else { // 4.1702 SPELL_EFFECT_HEAL_PCT at its allies
            const uint64_t pct=is25ManRaid()?60:30;const uint32_t faction=g.npcFaction(*self);
            for(auto& m:g.npcs)if(&m!=self&&!m.dead&&m.health&&m.mapId==self->mapId&&m.instanceId==self->instanceId&&g.npcFaction(m)==faction)
                m.health=uint32_t(std::min<uint64_t>(m.maxHealth,uint64_t(m.health)+uint64_t(m.maxHealth)*pct/100));
        }
        self->npcDespawnPending=true;self->npcDespawnDelayMs=2500;
    }
};

// port 33632 boss_kologarn_eyebeam Northrend/Ulduar/Ulduar/boss_kologarn.cpp
// port 33802 boss_kologarn_eyebeam Northrend/Ulduar/Ulduar/boss_kologarn.cpp
// a Focused Eyebeam. Summoned by a character: it attacks and chases the character, casts its beam visual at
// Kologarn (left 63676, right 63702) and Kologarn speaks EMOTE_EYES at the character; 2 s in it casts Focused Eyebeam on
// itself.
// summoned by Kologarn's Focused Eyebeam (local_boss_ports_uld.inc focusedEyebeam) as the character's summon.
// 2 s in: Focused Eyebeam (63347) on itself - when the realm does not run it, its periodic Focused Eyebeam (63346: 2313
// arcane at every character within 3 yd, each second) is carried while the eye lives.
// Its first damage calls Kologarn's DoAction(DATA_KOLOGARN_LOOKS_ACHIEV) (Looks Could Kill). Kologarn's line is spoken through his installed
// creature_text without a "talkers" entry (a vehicle creature).
struct PortKologarnEyebeam : LocalCreatureAI {
    enum : uint32_t { kKologarn=32930,kEyeLeft=33632,kBeamLeft=63676,kBeamRight=63702,kFocusedEyebeam=63347,kEyebeamDamage=63346 };
    enum : uint8_t { kEmoteEyes=9 };
    uint32_t timer=1,tickMs=0;bool beaming=false,damaged=false;
    using LocalCreatureAI::LocalCreatureAI;
    void isSummonedBy(uint64_t summoner) override {
        if(!playerUnit(summoner))return;
        addThreat(summoner,1);
        moveFollow(summoner,0.f,0.f);
        if(auto* kologarn=findNearestCreature(kKologarn,250.f,true)) {
            doCast(kologarn->guid,entry==kEyeLeft?kBeamLeft:kBeamRight,true);
            if(g.content->creatureText(kKologarn,kEmoteEyes))g.smartSpeak(kologarn->guid,kEmoteEyes,summoner,players());
        }
    }
    void updateAI(uint32_t diff) override {
        if(timer) { // _timer: 2 s, then Focused Eyebeam on itself once
            timer+=diff;
            if(timer<2000)return;
            timer=0;
            if(spellRuns(kFocusedEyebeam))doCastSelf(kFocusedEyebeam,true);else{beaming=true;tickMs=1000;}
            return;
        }
        if(!beaming)return;
        if(tickMs>diff){tickMs-=diff;return;}
        tickMs+=1000;
        if(osony::carriedDamageAround(*this,self->x,self->y,self->z,3.f,kEyebeamDamage,64,2313,2313)&&!damaged) { // TARGET_UNIT_DEST_AREA_ENEMY, arcane
            damaged=true;
            if(auto* k=findNearestCreature(kKologarn,250.f,true))if(auto* ai=g.creatureAI(*k))ai->doAction(55);
        }
    }
};

/// 4.1697 an npc_escortAI's AddWaypoint path walked point by point (Start(false): walking).
struct P16mPathWalker : LocalCreatureAI {
    const float (*path)[3]=nullptr;uint32_t points=0,next=0;bool despawnAtEnd=true;
    using LocalCreatureAI::LocalCreatureAI;
    void startPath(const float (*p)[3],uint32_t n,bool despawn) {path=p;points=n;next=0;despawnAtEnd=despawn;step();}
    void step() {if(next<points){movePoint(next+1,path[next][0],path[next][1],path[next][2]);++next;}
                 else if(despawnAtEnd){self->npcDespawnPending=true;self->npcDespawnDelayMs=1;}}
    void movementInform(uint32_t type,uint32_t id) override {if(type==kLocalMotionPoint&&id==next)step();}
    void enterEvadeMode() override {}
    void moveInLineOfSight(uint64_t) override {}
    void updateAI(uint32_t) override {}
};

// port 33138 boss_thorim_lightning_orb Northrend/Ulduar/Ulduar/boss_thorim.cpp
// Thorim's Lightning Orb (npc_escortAI): created, it walks its eight points through the arena and the gauntlet and
// despawns at the end; never evades, attacks or aggroes on sight.
// summoned by Thorim's empty-arena and 5 min wipe (local_boss_ports_uld3.inc). Reset: Lightning Destruction (62393)
// on itself - when the realm does not run it, its trigger (62392 every 200 ms: 100000 nature at every character within
// 35 yd) is carried while the orb lives.
struct PortThorimLightningOrb : P16mPathWalker {
    static constexpr float kPath[8][3]={{2135.f,-304.f,438.24f},{2132.f,-441.f,438.24f},{2167.f,-442.f,438.24f},{2227.f,-432.f,412.18f},
                                        {2227.f,-263.f,412.17f},{2179.f,-262.f,414.7f},{2169.f,-261.f,419.3f},{2110.f,-251.f,419.42f}};
    enum : uint32_t { kLightningDestruction=62393,kLightningDestructionTrigger=62392 };
    bool carried=false;uint32_t tickMs=200;
    using P16mPathWalker::P16mPathWalker;
    void initializeAI() override {
        setReactState(0);startPath(kPath,8,true);
        if(spellRuns(kLightningDestruction))doCastSelf(kLightningDestruction,true);else carried=true;
    }
    void updateAI(uint32_t diff) override {
        if(!carried)return;
        if(tickMs>diff){tickMs-=diff;return;}
        tickMs+=200;
        // P20 62392: EFFECT_0 100000 nature, then EFFECT_1 INSTAKILL at each character still alive (Spell::EffectInstaKill
        // returns for a dead one) - its SMSG_SPELLINSTAKILLLOG (orb, character) and the kill.
        for(auto* p:osony::instancePlayers(*this))if(distance2(p->x,p->y,p->z,self->x,self->y,self->z)<=35.f*35.f) {
            osony::carriedDamage(*this,*p,kLightningDestructionTrigger,8,100000,100000);
            if(!p->dead&&p->health&&g.instakillLog(*p,self->guid,kLightningDestructionTrigger,*self))
                g.npcAuraDamage(*self,*p,kLightningDestructionTrigger,1,p->health,players(),false,false); /* Solo-Balance: a kill, never scaled */
        }
    }
};

// port 32879 boss_thorim_sif_blizzard Northrend/Ulduar/Ulduar/boss_thorim.cpp
// Sif's Blizzard (the Thorim Controller, npc_escortAI): created, it walks its eight points around the arena's west
// side at its speed 1 and stays at the end (Sif summons it for 30 s).
// summoned by Sif (local_boss_ports_uld3.inc) for 30 s. Reset: Blizzard (62577) on itself - when the realm does not
// run it, it is carried: every 2 s its trigger (62576) leaves a blizzard where the controller stands for 10 s, and every
// second each character within 13 yd of a blizzard takes 2188 frost (one hit a second however many overlap: the same
// persistent area aura). Deviation: the blizzard's -65 % speed (its second effect) is not kept.
struct PortThorimSifBlizzard : P16mPathWalker {
    static constexpr float kPath[8][3]={{2104.6f,-268.5f,419.4f},{2104.3f,-256.3f,419.4f},{2109.3f,-246.4f,419.4f},{2117.9f,-238.6f,419.4f},
                                        {2128.8f,-232.1f,419.4f},{2151.9f,-237.5f,419.4f},{2164.9f,-256.3f,419.4f},{2161.5f,-280.0f,419.4f}};
    enum : uint32_t { kBlizzard=62577,kBlizzardArea=62576 };
    struct Patch { float x,y,z; uint32_t leftMs; };
    std::vector<Patch> patches;bool carried=false;uint32_t dropMs=0,tickMs=1000;
    using P16mPathWalker::P16mPathWalker;
    void initializeAI() override {
        setReactState(0);startPath(kPath,8,false);
        if(spellRuns(kBlizzard))doCastSelf(kBlizzard,true);else carried=true;
    }
    void updateAI(uint32_t diff) override {
        if(!carried)return;
        for(auto& p:patches)p.leftMs=p.leftMs>diff?p.leftMs-diff:0;
        std::erase_if(patches,[](const Patch& p){return !p.leftMs;});
        if(dropMs<=diff){dropMs=2000;patches.push_back({self->x,self->y,self->z,10000});}else dropMs-=diff;
        if(tickMs>diff){tickMs-=diff;return;}
        tickMs+=1000;
        for(auto* p:osony::instancePlayers(*this))
            for(const auto& b:patches)if(distance2(p->x,p->y,p->z,b.x,b.y,b.z)<=13.f*13.f){osony::carriedDamage(*this,*p,kBlizzardArea,16,2188,2188);break;}
    }
};

// port 33943 boss_yoggsaron_influence_tentacle Northrend/Ulduar/Ulduar/boss_yoggsaron.cpp
// an Influence Tentacle (NullCreatureAI). Damaged while still another entry, it becomes the Influence Tentacle
// (UpdateEntry 33943); its death tells its summoner ACTION_INFLUENCE_TENTACLE_DIED.
// Deviation: Grim Reprisal (63305, cast on itself at creation) is refused by the generator and not cast. Sara's brain
// illusions summon their influence creatures by their own entries (see PortYoggSaronBrain), never this one.
struct PortYoggInfluenceTentacle : LocalCreatureAI {
    enum : uint32_t { kInfluenceTentacle=33943 };
    enum : int32_t { kActionInfluenceTentacleDied=-9 };
    using LocalCreatureAI::LocalCreatureAI;
    void initializeAI() override {setReactState(0);setCombatMovement(false);}
    void updateAI(uint32_t) override {}
    void damageTaken(uint64_t,uint32_t&) override {if(self->entry!=kInfluenceTentacle)updateEntry(kInfluenceTentacle);}
    void justDied(uint64_t) override {if(auto* sara=creatureUnit(self->npcSummoner))doActionOf(*sara,kActionInfluenceTentacleDied);}
};

// port 33280 boss_yoggsaron_voice Northrend/Ulduar/Ulduar/boss_yoggsaron.cpp
// the Voice of Yogg-Saron (NullCreatureAI). Reset: its auras off. ACTION_VOICE_START: Insane Periodic (64554) and
// Sanity Base (63786) on itself; ACTION_VOICE_STOP: reset.
// Deviations: Insane Periodic and Sanity Base are refused by the generator (the Yogg-Saron port keeps sanity itself, see
// local_boss_ports_uld5.inc), and so is Insane (63120), whose hit makes the voice whisper WHISPER_VOICE_INSANE 2 s later and
// fail Drive Me Crazy - only the start and stop are carried.
struct PortYoggVoice : LocalCreatureAI {
    enum : int32_t { kActionVoiceStop=-18,kActionVoiceStart=-17 };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {removeAllAuras();}
    void updateAI(uint32_t) override {}
    void doAction(int32_t action) override {if(action==kActionVoiceStop)reset();}
};

// port 25740 boss_ahune Outland/CoilfangReservoir/SlavePens/boss_ahune.cpp
// Ahune, the Frost Lord (Midsummer, The Slave Pens). Rooted. Engaged: at once Birth (37745) and Stand (37752) on
// himself; his health synchronised to the Frozen Core (25865) every 3 s (without a core: Suicide 45254). ACTION_AHUNE_RETREAT
// (submerge): the core's ACTION_AHUNE_RETREAT, Submerged (37751), his Self Stun (46416) and Stay Submerged (46981), not
// selectable, his events reset; 35 s later he emerges: the core's ACTION_AHUNE_RESURFACE, stun and stay-submerged off,
// Birth, Stand and Resurface (46402), selectable, the health sync again at 3 s. Evade: his summons and he despawn. Death: the
// Frozen Core dies (Unit::Kill).
// Deviations: Ahune's Shield (45954), Spanky Hands (46146) and Synch Health (46430, spell_ahune_synch_health: the core's
// health set to his) are refused by the generator - the sync is carried as that health copy; the achievement cast at the
// instance's players (62043) and the LFG dungeon finish are not carried.
// summoned by npc_ahune_bunny (PortAhuneBunny below, started at the Ice Stone): his evade tells the bunny
// ACTION_STOP_EVENT, his death kills the bunny (Unit::Kill) as well as the Frozen Core.
struct PortAhune : LocalBossAI {
    enum : uint32_t { kFrozenCore=25865,kAhunesSelfStun=46416,kStaySubmerged=46981,kResurface=46402,kSubmerged=37751,kStand=37752,
                      kBirth=37745,kSuicide=45254,evEmerge=1,evInitialEmerge=2,evSynchHealth=3 };
    enum : int32_t { kActionRetreat=-2586500,kActionResurface=-2586501 };
    using LocalBossAI::LocalBossAI;
    void initializeAI() override {setCombatMovement(false);setUnitFlag(kLocalUnitFlagDisableMove,true);LocalBossAI::initializeAI();}
    LocalRealmNpc* frozenCore(){return findNearestCreature(kFrozenCore,200.f,true);}
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        events.schedule(evInitialEmerge,1);events.schedule(evSynchHealth,3000);
    }
    void enterEvadeMode() override {
        if(auto* bunny=findNearestCreature(25745,300.f,true))doActionOf(*bunny,-2574501); // 4.1702 ACTION_STOP_EVENT
        for(const uint64_t id:summons)if(auto* m=creatureUnit(id))despawnOrUnsummon(*m);
        summons.clear();
        self->npcDespawnPending=true;self->npcDespawnDelayMs=1;
    }
    void justDied(uint64_t killer) override {
        if(auto* bunny=findNearestCreature(25745,300.f,true))g.npcKillSelf(*bunny,players()); // 4.1702 Unit::Kill(me, ahuneBunny)
        if(auto* core=frozenCore())g.npcKillSelf(*core,players());
        LocalBossAI::justDied(killer);
    }
    void doAction(int32_t action) override {if(action==kActionRetreat){submerge();events.schedule(evEmerge,35000);}}
    void executeEvent(uint32_t e) override {
        switch(e) {
            case evInitialEmerge:doCastSelf(kBirth,true);doCastSelf(kStand,true);break;
            case evEmerge:emerge();break;
            case evSynchHealth:
                if(auto* core=frozenCore())core->health=std::min(self->health,core->maxHealth);
                else doCastSelf(kSuicide,true);
                events.schedule(evSynchHealth,3000);
                break;
            default:break;
        }
    }
    void emerge() {
        if(auto* core=frozenCore())doActionOf(*core,kActionResurface);
        removeAurasDueToSpell(kAhunesSelfStun);removeAurasDueToSpell(kStaySubmerged);
        doCastSelf(kBirth,true);doCastSelf(kStand,true);doCastSelf(kResurface,true);
        setUnitFlag(kLocalUnitFlagNotSelectable,false);
        events.schedule(evSynchHealth,3000);
    }
    void submerge() {
        if(auto* core=frozenCore())doActionOf(*core,kActionRetreat);
        doCastSelf(kSubmerged,true);doCastSelf(kAhunesSelfStun,true);doCastSelf(kStaySubmerged,true);
        setUnitFlag(kLocalUnitFlagNotSelectable,true);
        events.reset();
    }
};

// port 25865 npc_frozen_core Outland/CoilfangReservoir/SlavePens/boss_ahune.cpp
// the Frozen Core. Passive, no health regeneration, Frozen Core Gets Hit (46810) on itself. ACTION_AHUNE_RETREAT:
// selectable and attackable by characters, its health synchronised to Ahune's every 3 s (without Ahune: Suicide);
// ACTION_AHUNE_RESURFACE: the sync stops, not selectable and immune to characters. Death: Summon Loot Missile (45941) and
// Ahune dies (Unit::Kill).
// Deviations: Ice Spear Control Aura (46371) and Minion Despawner (46843) are refused by the generator and not cast; the
// sync is the health copy of spell_ahune_synch_health (46430, refused); Is Dead Check (61976) is NYI in AzerothCore too.
struct PortFrozenCore : LocalCreatureAI {
    enum : uint32_t { kAhune=25740,kFrozenCoreGetsHit=46810,kSummonLootMissile=45941,kSuicide=45254 };
    enum : int32_t { kActionRetreat=-2586500,kActionResurface=-2586501 };
    uint32_t synchTimer=0;
    using LocalCreatureAI::LocalCreatureAI;
    void initializeAI() override {
        setReactState(0);setCombatMovement(false);
        self->npcRegenDisabled=true; // SetRegeneratingHealth(false)
        doCastSelf(kFrozenCoreGetsHit);
    }
    void justDied(uint64_t) override {
        doCastSelf(kSummonLootMissile,true);
        if(auto* ahune=findNearestCreature(kAhune,200.f,true))g.npcKillSelf(*ahune,players());
    }
    void doAction(int32_t action) override {
        if(action==kActionRetreat) {
            setUnitFlag(kLocalUnitFlagNotSelectable|kLocalUnitFlagImmuneToPc,false);
            synchTimer=3000;
        } else if(action==kActionResurface) {
            synchTimer=0;
            setUnitFlag(kLocalUnitFlagNotSelectable|kLocalUnitFlagImmuneToPc,true);
        }
    }
    void updateAI(uint32_t diff) override {
        if(!synchTimer)return;
        if(synchTimer>diff){synchTimer-=diff;return;}
        synchTimer=3000;
        if(auto* ahune=findNearestCreature(kAhune,200.f,true))ahune->health=std::min(self->health,ahune->maxHealth);
        else doCastSelf(kSuicide);
    }
};
// port 25745 npc_ahune_bunny Outland/CoilfangReservoir/SlavePens/boss_ahune.cpp
// the [PH] Ahune Summon Loc Bunny (ScriptedAI, a Midsummer spawn of The Slave Pens). ACTION_START_EVENT (the Ice
// Stone's gossip, ahuneIceStoneSelected): the three Earthen Ring Flamecallers walk to their spots (DATA_FLAMECALLER_000-002:
// the instance's three, in spawn order); phase one: Ahune at 10 s (TEMPSUMMON_DEAD_DESPAWN at his spot; he summons the
// Frozen Core at its spot, TEMPSUMMON_CORPSE_DESPAWN; in combat with the zone), the Earthen Assault emote at 14 s, a
// Hailstone at 14 s, two Coldwaves at 22 s (every 8 s, a Frostwind 4 s after once Ahune has submerged) and phase two at
// 108 s: the first flamecaller's retreat emote (Found Opening's SpellHit) and Ahune's ACTION_AHUNE_RETREAT; 25 s later the
// first flamecaller's resurface emote, 35 s later phase one again (Coldwaves at 8 s, a Hailstone and the emote at 5 s, phase
// two at 100 s). Its summons other than Ahune go into the zone's combat and are despawned with ACTION_STOP_EVENT (Ahune's
// evade: also the flamecallers' evade and the Ice Stone back) and with its death (Ahune's death kills it).
// P15 ACTION_START_EVENT also summons the three Shaman Bonfire Bunnies (25971-25973, TEMPSUMMON_MANUAL_DESPAWN at their
// spots; gone with the other summons), and the Earthen Assault emote casts Shaman's Look for Opening (46422) at each
// flamecaller (PortEarthenRingFlamecaller below).
// Deviations: the minions' summon missiles (46176 / 46143 / 46382, TARGET_DEST_NEARBY_ENTRY then a random point 8 / 18 yd
// off) are refused - the minion (Ahunite Hailstone 25755 / Coldwave 25756 / Frostwind 25757, 5 min) appears at a random
// point that far from the bunny. Not carried: Summoning Visual 1 (45937), Close Opening Visual (46236), Ice Bombard (46397,
// its dest picker script) and the bunny's Resurface cast at Ahune (46402; Ahune's own Birth and Stand run).
struct PortAhuneBunny : LocalCreatureAI {
    enum : uint32_t { kAhune=25740,kFrozenCore=25865,kFlamecaller=25754,kHailstone=25755,kColdwave=25756,kFrostwind=25757 };
    enum : int32_t { kActionStartEvent=-2574500,kActionStopEvent=-2574501,kActionAhuneRetreat=-2586500 };
    enum : uint32_t { evSummonHailstone=7,evSummonColdwave=8,evSummonFrostwind=9,evSummonAhune=10,evCloseOpening=11,
                      evPhaseOne=12,evPhaseTwo=13,evStartLooking=14 };
    enum : uint8_t { kPhaseOne=1,kPhaseTwo=2,kEmoteEarthenAssault=0,kEmoteRetreat=0,kEmoteResurface=1 };
    static constexpr float kAhunePos[4]={-99.1021f,-233.7526f,-1.22307f,1.588250f};
    static constexpr float kCorePos[4]={-98.0151f,-230.4555f,-1.21089f,1.797689f};
    static constexpr float kSpots[3][4]={{-145.2233f,-137.5543f,-1.59056f,5.427049f},{-137.4383f,-136.4050f,-1.72384f,5.336747f},
                                         {-129.0413f,-132.1494f,-2.09285f,5.460842f}};
    /// SummonPositions[2-4]: the Shaman Bonfire Bunnies 000-002.
    static constexpr float kBonfireBunnyPos[3][4]={{-143.172f,-147.6801f,-3.16113f,4.852015f},{-134.304f,-145.7803f,-1.70332f,4.677482f},
                                                   {-125.036f,-144.2065f,-1.91660f,4.991642f}};
    static constexpr uint32_t kBonfireBunny=25971,kLookForOpening=46422;
    std::vector<uint64_t> minions;bool submerged=false;
    using LocalCreatureAI::LocalCreatureAI;
    void initializeAI() override {setReactState(0);setCombatMovement(false);}
    void moveInLineOfSight(uint64_t) override {}
    void enterEvadeMode() override {}
    /// DATA_FLAMECALLER_000-002: the instance's Earthen Ring Flamecallers in spawn order.
    std::vector<LocalRealmNpc*> flamecallers() {
        std::vector<LocalRealmNpc*> out;
        for(auto& m:g.npcs)if(m.entry==kFlamecaller&&!m.dead&&m.mapId==me().mapId&&m.instanceId==me().instanceId)out.push_back(&m);
        std::sort(out.begin(),out.end(),[](const LocalRealmNpc* a,const LocalRealmNpc* b){return a->guid<b->guid;});
        if(out.size()>3)out.resize(3);
        return out;
    }
    void despawnMinions(){for(const auto id:minions)if(auto* m=creatureUnit(id))despawnOrUnsummon(*m);minions.clear();}
    void resetFlamecallers(){for(auto* f:flamecallers())enterEvadeModeOf(*f);}
    void summonMinion(uint32_t e,float radius) {
        const float a=float(urand(0,628))/100.f,d=float(urand(0,uint32_t(radius*100.f)))/100.f;
        const float x=me().x+d*std::cos(a),y=me().y+d*std::sin(a);
        if(auto* m=summon(e,x,y,g.groundZ(me().mapId,x,y,me().z),a,kLocalSummonTimedOrDead,300000)) {
            minions.push_back(m->guid);
            g.smartSetInCombatWithZone(*m,0.f,players()); // JustSummoned: DoZoneInCombat
        }
    }
    void doAction(int32_t action) override {
        if(action==kActionStartEvent) {
            for(uint32_t i=0;i<3;++i)
                if(auto* b=summon(kBonfireBunny+i,kBonfireBunnyPos[i][0],kBonfireBunnyPos[i][1],kBonfireBunnyPos[i][2],kBonfireBunnyPos[i][3],kLocalSummonManual,0))
                    minions.push_back(b->guid);
            auto f=flamecallers();
            for(size_t i=0;i<f.size();++i)g.npcMovePoint(*f[i],uint32_t(i),kSpots[i][0],kSpots[i][1],kSpots[i][2]);
            submerged=false;
            events.reset();events.setPhase(kPhaseOne);
            events.schedule(evSummonAhune,10000);
            events.schedule(evStartLooking,14000,0,kPhaseOne);
            events.schedule(evSummonColdwave,22000,0,kPhaseOne);
            events.schedule(evSummonHailstone,14000,0,kPhaseOne);
            events.schedule(evPhaseTwo,108000,0,kPhaseOne);
        } else if(action==kActionStopEvent) {
            despawnMinions();events.reset();resetFlamecallers();
            g.ahuneIceStoneRestore(); // SummonGameObject(GO_ICE_STONE, ...): the stone stands again
        }
    }
    void justDied(uint64_t) override {despawnMinions();resetFlamecallers();}
    void updateAI(uint32_t diff) override {
        events.update(diff);
        while(const uint32_t e=events.execute()) {
            switch(e) {
                case evStartLooking:
                    talk(kEmoteEarthenAssault);
                    for(auto* f:flamecallers())doCast(f->guid,kLookForOpening,true);
                    break;
                case evSummonHailstone: summonMinion(kHailstone,8.f);break;
                case evSummonColdwave:
                    summonMinion(kColdwave,18.f);summonMinion(kColdwave,18.f);
                    events.repeat(8000);
                    if(submerged)events.schedule(evSummonFrostwind,4000,0,kPhaseOne);
                    break;
                case evSummonFrostwind: summonMinion(kFrostwind,18.f);break;
                case evSummonAhune:
                    if(auto* ahune=summon(kAhune,kAhunePos[0],kAhunePos[1],kAhunePos[2],kAhunePos[3],kLocalSummonDead,0)) {
                        const uint64_t id=ahune->guid;
                        g.npcSummon(*ahune,kFrozenCore,kCorePos[0],kCorePos[1],kCorePos[2],kCorePos[3],kLocalSummonCorpse,0,0,false,players());
                        if(auto* a=creatureUnit(id))g.smartSetInCombatWithZone(*a,0.f,players());
                    }
                    break;
                case evCloseOpening: {
                    auto f=flamecallers();if(!f.empty())talkOf(*f[0],kEmoteResurface);
                    break;
                }
                case evPhaseTwo: {
                    auto f=flamecallers();if(!f.empty())talkOf(*f[0],kEmoteRetreat); // SPELL_FOUND_OPENING's SpellHit
                    if(auto* ahune=findNearestCreature(kAhune,300.f,true))doActionOf(*ahune,kActionAhuneRetreat);
                    events.reset();events.setPhase(kPhaseTwo);
                    events.schedule(evCloseOpening,25000,0,kPhaseTwo);
                    events.schedule(evPhaseOne,35000,0,kPhaseTwo);
                    break;
                }
                case evPhaseOne:
                    submerged=true;
                    events.reset();events.setPhase(kPhaseOne);
                    events.schedule(evSummonColdwave,8000,0,kPhaseOne);
                    events.schedule(evSummonHailstone,5000,0,kPhaseOne);
                    events.schedule(evStartLooking,5000,0,kPhaseOne);
                    events.schedule(evPhaseTwo,100000,0,kPhaseOne);
                    break;
                default: break;
            }
        }
    }
};

// port 25754 npc_earthen_ring_flamecaller Outland/CoilfangReservoir/SlavePens/boss_ahune.cpp
// P15 the Earthen Ring Flamecaller (ScriptedAI): MovementInform of a point (the Ahune bunny's MovePoint 0-2) - its spot is
// that point, it faces the spot's orientation (FlameCallerSpots) and channels Find Opening (46345) at itself. Shaman's Look
// for Opening (46422, the bunny's at the Earthen Assault) starts its looks: 17 s later the flamecaller of spot 0, 26 s after
// that spot 1's, 25 s after that spot 2's casts Find Opening Trigger (46341) at its Shaman Bonfire Bunny (25971 + spot); 27 s
// later spot 2's channels Find Opening again (LookOpening(false, _mySpot) - the last spot's only, as in the script). Its
// emotes (Found Opening's SpellHit, ACTION_EMOTE_RESURFACE) run through the bunny (talkOf). Reset: its events off.
// Deviations: the bonfire bunny's Find Opening Visual beam at the Shaman Beam Bunny (45964 - the decoder refuses it) and its
// CastStop / the beam bunny's Beam End removal are not carried.
struct PortEarthenRingFlamecaller : LocalCreatureAI {
    enum : uint32_t { kFindOpeningChannel=46345,kFindOpeningTrigger=46341,kLookForOpening=46422,kBonfireBunny=25971,
                      evLook0=1,evLook1=2,evLook2=3,evStopLooking=4 };
    uint8_t spot=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reset();}
    void movementInform(uint32_t type,uint32_t point) override {
        if(type!=kLocalMotionPoint)return;
        if(point<3){spot=uint8_t(point);setFacing(PortAhuneBunny::kSpots[point][3]);}
        doCastSelf(kFindOpeningChannel);
    }
    void spellHit(uint64_t,uint32_t spell) override {if(spell==kLookForOpening)events.schedule(evLook0,17000);}
    void lookOpening(bool activate,uint8_t s) {
        if(spot!=s)return;
        auto* bonfire=findNearestCreature(kBonfireBunny+s,200.f,true);
        if(!bonfire)return;
        if(activate)doCast(bonfire->guid,kFindOpeningTrigger);
        else doCastSelf(kFindOpeningChannel);
    }
    void updateAI(uint32_t diff) override {
        events.update(diff);
        while(const uint32_t e=events.execute()) {
            switch(e) {
                case evLook0:lookOpening(true,0);events.schedule(evLook1,26000);break;
                case evLook1:lookOpening(true,1);events.schedule(evLook2,25000);break;
                case evLook2:lookOpening(true,2);events.schedule(evStopLooking,27000);break;
                case evStopLooking:lookOpening(false,spot);break;
                default:break;
            }
        }
    }
};

/// 4.1702 go_ahune_ice_stone::GossipSelect (the Ice Stone 187882 of The Slave Pens, menu 11389): the gossip closes, one Magma
/// Totem (34953) is taken, Summon Ahune (11691) gets its event (auto-rewarded quest), the Ahune bunny's ACTION_START_EVENT,
/// and the stone is deleted (it stands again with the bunny's ACTION_STOP_EVENT, ahuneIceStoneRestore).
/// Deviation: Luma Skymother's Summoning Rhyme at the character (45926, its three lines and wisp flights) is not carried.
uint32_t ahuneIceStoneId=0;
void ahuneIceStoneSelected(const LocalGameObject& o,LocalRealmPlayer& p,const std::vector<LocalRealmPlayer*>& players) {
    gossipClose(p);
    removeItem(p,34953u,1);
    questEventCredit(p,*content,11691u);
    for(auto& m:npcs)if(m.entry==25745u&&!m.dead&&m.mapId==p.mapId&&m.instanceId==p.instanceId) {
        if(auto* ai=ensureCreatureAI(m,players))ai->doAction(PortAhuneBunny::kActionStartEvent);
        break;
    }
    ahuneIceStoneId=o.id;
    despawnWorldObject(o,1,86400);
    LOG_INFO("[LOCAL_EVENT] ahune ice stone used instance=",p.instanceId," player=",p.guid);
}
void ahuneIceStoneRestore() {
    if(!ahuneIceStoneId)return;
    std::erase_if(pendingWorldDespawns,[&](const WorldObjectDespawn& d){return d.id==ahuneIceStoneId;});
    if(worldObjectDespawns.erase(ahuneIceStoneId))++worldObjectsRevision;
}

// port 11382 boss_mandokir EasternKingdoms/ZulGurub/boss_mandokir.cpp
// Bloodlord Mandokir (Zul'Gurub). Reset: no kill count; up on his ledge (z above 140) every 1 s he waits for his
// boss state SPECIAL (the Vilebranch Speaker's death, PortVilebranchSpeaker), then walks down (-12197.86, -1949.39, 130.27) and
// 6 s later is in combat with the zone; Frenzy off, not immune, Ohgan's boss state NOT_STARTED, mounted on Ohgan (model
// 15271). Engaged: his home where he stands, SAY_AGGRO, dismounted, Ohgan summoned 3 yd west (35 s out-of-combat despawn),
// the twenty Chained Spirits at their spots, in combat with the zone; Overpower at 1 s (6-8 s, 1 s when it fails), Mortal
// Strike at 14-28 s (14-28 s), Whirlwind at 24-30 s (22-26 s), the Ohgan check every 1 s (Ohgan's boss state DONE: Frenzy
// and SAY_OHGAN_DEAD), Cleave at his victim while five or more stand in his melee reach (10-20 s, else checked every 1 s),
// Execute at his victim 1 s after it drops under 20 % (7-14 s), cancelled when it rises again. Each third character he
// kills: SAY_DING_KILL and Jin'do's SAY_GRATS_JINDO. A killed character is handed to the nearest idle Chained Spirit. His
// death: the Chained Spirits despawn, DONE.
// Deviations: Charge (24408, with spell_mandokir_charge's Frightening Shout and the threat wipe of his top target),
// Threatening Gaze (24314 / 24315, with SAY_WATCH and the gaze charge) and Level Up (24312) are refused by the generator and
// not cast; the Execute trigger is checked on his update instead of DamageDealt; Summon Player (25104, his unreachable
// target) is refused; his return path (492861) ends at his ledge through the creature's own waypoints.
struct PortMandokir : LocalBossAI {
    enum : uint32_t { kOverpower=24407,kWhirlwind=13736,kMortalStrike=16856,kFrenzy=24318,kExecute=7160,kCleave=20691,
                      kOhgan=14988,kChainedSpirit=15117,kJindo=11380,kMountModel=15271,kDataMandokir=6,kDataOhgan=12,
                      evCheckStart=2,evStarted=3,evOverpower=4,evMortalStrike=5,evWhirlwind=6,evCheckOhgan=7,evExecute=10,evCleave=11 };
    enum : uint8_t { kSayAggro=0,kSayDingKill=1,kSayOhganDead=4,kSayGratsJindo=0 };
    static constexpr float kSpirits[20][4]={
        {-12167.17f,-1979.330f,133.0992f,2.268928f},{-12262.74f,-1953.394f,133.5496f,0.593412f},{-12176.89f,-1983.068f,133.7841f,2.129302f},
        {-12226.45f,-1977.933f,132.7982f,1.466077f},{-12204.74f,-1890.431f,135.7569f,4.415683f},{-12216.70f,-1891.806f,136.3496f,4.677482f},
        {-12236.19f,-1892.034f,134.1041f,5.044002f},{-12248.24f,-1893.424f,134.1182f,5.270895f},{-12257.36f,-1897.663f,133.1484f,5.462881f},
        {-12265.84f,-1903.077f,133.1649f,5.654867f},{-12158.69f,-1972.707f,133.8751f,2.408554f},{-12178.82f,-1891.974f,134.1786f,3.944444f},
        {-12193.36f,-1890.039f,135.1441f,4.188790f},{-12275.59f,-1932.845f,134.9017f,0.174533f},{-12273.51f,-1941.539f,136.1262f,0.314159f},
        {-12247.02f,-1963.497f,133.9476f,0.872665f},{-12238.68f,-1969.574f,133.6273f,1.134464f},{-12192.78f,-1982.116f,132.6966f,1.919862f},
        {-12210.81f,-1979.316f,133.8700f,1.797689f},{-12283.51f,-1924.839f,133.5170f,0.069813f}};
    uint8_t killCount=0;bool useExecute=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        killCount=0;useExecute=false;
        if(self->z>140.f)events.schedule(evCheckStart,1000);
        removeAurasDueToSpell(kFrenzy);
        setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);
        setBossState(kDataOhgan,kLocalBossNotStarted);
        self->npcMountOverride=kMountModel;self->npcMountSet=true;
    }
    void justDied(uint64_t) override {
        for(auto* s:creaturesWithEntryInRange(kChainedSpirit,200.f))despawnOrUnsummon(*s);
        setBossState(kDataMandokir,kLocalBossDone);
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        events.schedule(evOverpower,1000);events.schedule(evMortalStrike,urand(14000,28000));events.schedule(evWhirlwind,urand(24000,30000));
        events.schedule(evCheckOhgan,1000);events.schedule(evCleave,1000);
        setHomeHere();
        talk(kSayAggro);
        self->npcMountOverride=0;self->npcMountSet=true;
        summon(kOhgan,self->x-3.f,self->y,self->z,self->orientation,kLocalSummonTimedOutOfCombat,35000);
        for(const auto& p:kSpirits)summon(kChainedSpirit,p[0],p[1],p[2],p[3],kLocalSummonCorpse,0);
        doZoneInCombat();
    }
    void killedUnit(uint64_t victim) override {
        if(!playerUnit(victim))return;
        handToSpirit(victim);
        if(++killCount==3) {
            talk(kSayDingKill);
            if(auto* jindo=findNearestCreature(kJindo,500.f,true))talkOf(*jindo,kSayGratsJindo);
            killCount=0;
        }
    }
    /// RevivePlayer: the nearest Chained Spirit within 200 yd neither moving nor casting takes the killed character.
    void handToSpirit(uint64_t victim) {
        LocalRealmNpc* best=nullptr;float bestD=0.f;float vx,vy,vz;if(!unitPosition(victim,vx,vy,vz))return;
        for(auto* s:creaturesWithEntryInRange(kChainedSpirit,200.f)) {
            if(s->npcMotion==kLocalMotionPoint||s->npcCastingSpellId)continue;
            const float d=(s->x-vx)*(s->x-vx)+(s->y-vy)*(s->y-vy);
            if(!best||d<bestD){best=s;bestD=d;}
        }
        if(best){if(auto* ai=g.bindAI(*best,players()))ai->setGuid(victim,0);doActionOf(*best,1);} // ACTION_REVIVE
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type==kLocalMotionWaypoint&&id==25){self->homeX=-12167.8f;self->homeY=-1927.25f;self->homeZ=153.73f;setBossState(kDataMandokir,kLocalBossNotStarted);}
    }
    void updateAI(uint32_t diff) override {
        events.update(diff);
        if(!updateVictim()) {
            const uint8_t st=bossState(kDataMandokir);
            if(st!=kLocalBossNotStarted&&st!=kLocalBossSpecial)return;
            while(const uint32_t e=events.execute()) {
                if(e==evCheckStart) {
                    if(st==kLocalBossSpecial){movePoint(0,-12197.86f,-1949.392f,130.2745f);events.schedule(evStarted,6000);}
                    else events.schedule(evCheckStart,1000);
                } else if(e==evStarted) {
                    setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);
                    setInCombatWithZone();
                }
            }
            return;
        }
        if(const uint64_t v=victim()) { // DamageDealt's Execute trigger, checked here
            auto* p=playerUnit(v);
            const bool low=p&&p->maxHealth&&p->health*5<p->maxHealth;
            if(low&&!useExecute){useExecute=true;events.schedule(evExecute,1000);}
            else if(!low&&useExecute){useExecute=false;events.cancel(evExecute);}
        }
        if(casting())return;
        while(const uint32_t e=events.execute()) {
            switch(e) {
                case evOverpower:events.schedule(evOverpower,doCastVictim(kOverpower)?urand(6000,8000):1000);break;
                case evMortalStrike:doCastVictim(kMortalStrike);events.schedule(evMortalStrike,urand(14000,28000));break;
                case evWhirlwind:doCastSelf(kWhirlwind);events.schedule(evWhirlwind,urand(22000,26000));break;
                case evCheckOhgan:
                    if(bossState(kDataOhgan)==kLocalBossDone){doCastSelf(kFrenzy);talk(kSayOhganDead);}
                    else events.schedule(evCheckOhgan,1000);
                    break;
                case evExecute:doCastVictim(kExecute,true);events.schedule(evExecute,urand(7000,14000));break;
                case evCleave: {
                    uint32_t inReach=0;
                    for(const auto& t:self->threat)if(t.guid&&withinMeleeRange(t.guid))++inReach;
                    if(inReach>=5){doCastVictim(kCleave);events.schedule(evCleave,urand(10000,20000));}
                    else events.schedule(evCleave,1000);
                    break;
                }
                default:break;
            }
            if(casting())return;
        }
        doMeleeAttackIfReady();
    }
};

// port 14988 npc_ohgan EasternKingdoms/ZulGurub/boss_mandokir.cpp
// Ohgan, Mandokir's raptor. Engaged by a character: Sunder Armor at its victim at 6-12 s (6-12 s), Thrash on itself at
// 12-18 s (12-18 s), held while casting. A killed character goes to the nearest idle Chained Spirit; its death sets its boss
// state DONE (DATA_OHGAN), which frenzies Mandokir.
struct PortOhgan : LocalCreatureAI {
    enum : uint32_t { kSunderArmor=24317,kThrash=3391,kChainedSpirit=15117,kDataOhgan=12 };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {scheduler.cancelAll();scheduler.setValidator([this]{return !casting();});}
    void justEngagedWith(uint64_t who) override {
        if(!playerUnit(who))return;
        scheduler.schedule(6000,12000,[this](LocalTaskContext& c){doCastVictim(kSunderArmor);c.repeat(6000,12000);})
            .schedule(12000,18000,[this](LocalTaskContext& c){doCastSelf(kThrash);c.repeat(12000,18000);});
    }
    void killedUnit(uint64_t victim) override {
        if(!playerUnit(victim))return;
        float vx,vy,vz;if(!unitPosition(victim,vx,vy,vz))return;
        LocalRealmNpc* best=nullptr;float bestD=0.f;
        for(auto* s:creaturesWithEntryInRange(kChainedSpirit,200.f)) {
            if(s->npcMotion==kLocalMotionPoint||s->npcCastingSpellId)continue;
            const float d=(s->x-vx)*(s->x-vx)+(s->y-vy)*(s->y-vy);
            if(!best||d<bestD){best=s;bestD=d;}
        }
        if(best){if(auto* ai=g.bindAI(*best,players()))ai->setGuid(victim,0);doActionOf(*best,1);}
    }
    void justDied(uint64_t) override {setBossState(kDataOhgan,kLocalBossDone);}
    void updateAI(uint32_t diff) override {scheduler.update(diff);if(!updateVictim())return;doMeleeAttackIfReady();}
};

// port 15117 npc_chained_spirit EasternKingdoms/ZulGurub/boss_mandokir.cpp
// a Chained Spirit. Handed a killed character (SetGUID) and ACTION_REVIVE, it moves next to the character;
// there it casts Revive at the character and despawns 1 s later. Dead, it despawns.
// Deviation: Revive (24341, a resurrection) is refused by the generator and not cast - the spirit still walks to the
// character and despawns.
struct PortChainedSpirit : LocalCreatureAI {
    enum : uint32_t { kPointStartRevive=1 };
    uint64_t revivePlayer=0;
    using LocalCreatureAI::LocalCreatureAI;
    void initializeAI() override {setReactState(0);reset();} // MOVEMENTFLAG_HOVER is not sent
    void reset() override {revivePlayer=0;}
    void setGuid(uint64_t guid_,int32_t) override {revivePlayer=guid_;}
    void doAction(int32_t action) override {
        if(action!=1)return;
        float x,y,z;if(!playerUnit(revivePlayer)||!unitPosition(revivePlayer,x,y,z))return;
        const float a=std::atan2(self->y-y,self->x-x);
        movePoint(kPointStartRevive,x+std::cos(a),y+std::sin(a),z);
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||!revivePlayer||id!=kPointStartRevive)return;
        self->npcDespawnPending=true;self->npcDespawnDelayMs=1000;
    }
    void justDied(uint64_t) override {self->npcDespawnPending=true;self->npcDespawnDelayMs=1;}
    void updateAI(uint32_t) override {}
};
#undef P16M_HULL_OF
#undef P16M_RIDER_OF
