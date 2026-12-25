// boss ports: Serpentshrine Cavern (map 548).

// ---------------------------------------------------------------- 4.1531 Serpentshrine Cavern: Hydross the Unstable

// port 21216 boss_hydross_the_unstable Outland/CoilfangReservoir/SerpentShrine/boss_hydross_the_unstable.cpp
/// 4.1531 boss_hydross_the_unstable (BossAI, DATA_HYDROSS_THE_UNSTABLE). Engaged: his line, the clean form (frost melee
/// school, frost immunity, Mark of Hydross 1-5 at 15/30/45/60/75 s, Mark 6 at 90 s and every 15 s, Water Tomb at a random
/// character at 12.15 s, then every 9.7-32.8 s) and a 1 s check: when the Blue Beam presence equals the Corruption presence
/// the form switches (no Blue Beam -> corrupt). The corrupt form: nature school and immunity, Corruption (37961, the
/// transform) on himself, Marks of Corruption 1-6 on the same timers and Vile Sludge instead of Water Tomb. A non-initial
/// switch says its line and summons four spawns (38188-38191 Tainted Spawn 22036 / 38198-38201 Pure Spawn 22035: server-side
/// SUMMON at TARGET_DEST_CASTER_FRONT_LEFT/FRONT_RIGHT/BACK_RIGHT/BACK_LEFT, radius 10 yd, SummonProperties 61). The Pure
/// Spawn is frost immune, the Tainted Spawn nature immune. Enrage 27680 at 10 minutes. Slay and death lines by form.
/// spell_hydross_mark_of_hydross (OnEffectApply of every mark): the target's MOD_DAMAGE_PERCENT_TAKEN auras of the same
/// caster go, so the newest mark replaces the older one - the port erases its own earlier marks on the characters before it
/// casts the next (npc_spell_scripts.RUNTIME_SCRIPTS admits the marks for that).
/// The Cleansing Field (the Hydross Cleansing Field Helper 21934 at its spawn carries 37935, an APPLY_AREA_AURA_FRIEND of
/// 20 yd; spell_hydross_cleansing_field_aura makes the helper cast 37934 (3 s) on Hydross at the aura's application and its
/// removal, and spell_hydross_cleansing_field_command makes Hydross cast Blue Beam 38015 at the end of those 3 s): Blue Beam
/// holds while Hydross stands within the field.
/// Deviations: the field chain is carried as its result - Hydross "has Blue Beam" 3 s (37934's duration) after he entered the
/// helper's 20 yd and loses it 3 s after he left them; 37935, 37934 and the beam visual are not cast. The melee damage school
/// is not switched (the creature runtime has none). The out-of-combat Tainted Water Elementals (36459 every 12 s, their path
/// 212530 to the centre, Purify Elemental 36461 and the update to 21260) are not run.
struct PortHydrossTheUnstable : LocalBossAI {
    enum : uint32_t { kCorruption=37961, kWaterTomb=38235, kVileSludge=38246, kEnrage=27680, kElementalSpawnIn=25035,
                      kPureSpawn=22035, kTaintedSpawn=22036, kFieldHelper=21934 };
    enum : uint8_t { kSayAggro=0, kSaySwitchToClean=1, kSayCleanSlay=2, kSayCleanDeath=3, kSaySwitchToCorrupt=4,
                     kSayCorruptSlay=5, kSayCorruptDeath=6, kGroupAbilities=1 };
    enum : uint8_t { kSchoolFrost=0x10, kSchoolNature=0x08 };
    static constexpr uint32_t kMarksClean[6]={38215,38216,38217,38218,38231,40584};
    static constexpr uint32_t kMarksCorrupt[6]={38219,38220,38221,38222,38230,40583};
    bool corrupt=false, blueBeam=true, inFieldWanted=true;
    uint32_t fieldDelay=0;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        _reset();corrupt=false;blueBeam=true;inFieldWanted=true;fieldDelay=0;
        removeAurasDueToSpell(kCorruption);applySchoolImmunity(kSchoolFrost,false);applySchoolImmunity(kSchoolNature,false);
    }
    bool insideField() {
        // the helper's APPLY_AREA_AURA_FRIEND 37935: radius index 9 (20 yd) around the helper
        const auto* helper=findNearestCreature(kFieldHelper,250.f);
        return helper&&distanceTo(helper->guid)<=20.f;
    }
    void eraseOwnMarks() {
        // spell_hydross_mark_of_hydross: RemoveAurasByType(SPELL_AURA_MOD_DAMAGE_PERCENT_TAKEN, GetCasterGUID(), GetAura())
        const auto isMark=[](uint32_t s){
            for(const uint32_t m:kMarksClean)if(m==s)return true;
            for(const uint32_t m:kMarksCorrupt)if(m==s)return true;
            return false;};
        for(auto* p:players())if(p&&p->mapId==self->mapId&&p->instanceId==self->instanceId)
            std::erase_if(g.npcPeriodic,[&](const auto& a){const bool gone=a.caster==self->guid&&a.target==p->guid&&isMark(a.spell);
                if(gone){g.npcControlEnded(a,p);g.npcAuraRemoved(a);}return gone;});
    }
    void castMark(uint32_t spell){eraseOwnMarks();doCastSelf(spell);}
    void setForm(bool toCorrupt,bool initial) {
        scheduler.cancelGroup(kGroupAbilities);
        resetAllThreat();
        corrupt=toCorrupt;
        const uint32_t* marks=toCorrupt?kMarksCorrupt:kMarksClean;
        if(toCorrupt){
            applySchoolImmunity(kSchoolFrost,false);applySchoolImmunity(kSchoolNature,true);
            doCastSelf(kCorruption,true);
        } else {
            applySchoolImmunity(kSchoolFrost,true);applySchoolImmunity(kSchoolNature,false);
            removeAurasDueToSpell(kCorruption);
        }
        for(uint32_t i=0;i<5;++i){const uint32_t m=marks[i];scheduler.scheduleGroup(15000*(i+1),kGroupAbilities,[this,m](LocalTaskContext&){castMark(m);});}
        const uint32_t last=marks[5];
        scheduler.scheduleGroup(90000,kGroupAbilities,[this,last](LocalTaskContext& c){castMark(last);c.repeat(15000);});
        const uint32_t debuff=toCorrupt?kVileSludge:kWaterTomb;
        scheduler.scheduleGroup(12150,kGroupAbilities,[this,debuff](LocalTaskContext& c){doCastRandomTarget(debuff,0,0.f,true,true);c.repeat(9700,32800);});
        if(initial)return;
        talk(toCorrupt?kSaySwitchToCorrupt:kSaySwitchToClean);
        // the four server-side summons: FRONT_LEFT (44), FRONT_RIGHT (41), BACK_RIGHT (42), BACK_LEFT (43) at 10 yd
        static constexpr float kAngles[4]={float(M_PI)/4.f,-float(M_PI)/4.f,-3.f*float(M_PI)/4.f,3.f*float(M_PI)/4.f};
        for(const float a:kAngles){
            const float o=me().orientation+a;
            summon(toCorrupt?kTaintedSpawn:kPureSpawn,me().x+std::cos(o)*10.f,me().y+std::sin(o)*10.f,me().z,me().orientation,kLocalSummonCorpse,0);
        }
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        talk(kSayAggro);
        setForm(false,true);
        scheduler.schedule(1000,[this](LocalTaskContext& c){
                     if(blueBeam==corrupt)setForm(!blueBeam,false);
                     c.repeat(1000);})
                 .schedule(600000,[this](LocalTaskContext&){doCastSelf(kEnrage,true);});
    }
    void justSummoned(LocalRealmNpc& s) override {
        LocalBossAI::justSummoned(s);
        castSpellBy(s,s.guid,kElementalSpawnIn,true);
        if(s.entry==kPureSpawn)Impl::npcApplyImmunity(s,2,kSchoolFrost,true);
        else if(s.entry==kTaintedSpawn)Impl::npcApplyImmunity(s,2,kSchoolNature,true);
    }
    void killedUnit(uint64_t) override {talk(corrupt?kSayCorruptSlay:kSayCleanSlay);}
    void justDied(uint64_t killer) override {talk(corrupt?kSayCorruptDeath:kSayCleanDeath);eraseOwnMarks();LocalBossAI::justDied(killer);}
    void updateAI(uint32_t diff) override {
        // the Cleansing Field chain: 37934's 3 s between the field change and Blue Beam's change
        const bool inside=insideField();
        if(inside!=inFieldWanted){inFieldWanted=inside;fieldDelay=3000;}
        if(fieldDelay){if(fieldDelay<=diff){fieldDelay=0;blueBeam=inFieldWanted;}else fieldDelay-=diff;}
        if(!updateVictim())return;
        scheduler.update(diff);
        if(casting())return;
        doMeleeAttackIfReady();
    }
};

// ---------------------------------------------------------------- 4.1531 Serpentshrine Cavern: Fathom-Lord Karathress

/// 4.1531 the Fathom-Lord's three Fathomguards (instance->DoForAllMinions(DATA_FATHOM_LORD_KARATHRESS)): carried by entry
/// within 150 yd of the creature asking.
static constexpr uint32_t kLocalFathomguards[3]={21966,21965,21964}; // Sharkkis, Tidalvess, Caribdis
static constexpr int32_t kLocalKarathressResetAdds=1; // ACTION_RESET_ADDS

// port 21214 boss_fathomlord_karathress Outland/CoilfangReservoir/SerpentShrine/boss_fathomlord_karathress.cpp
/// 4.1531 boss_fathomlord_karathress (BossAI, DATA_FATHOM_LORD_KARATHRESS). Reset: at 75 % every living Fathomguard casts
/// Blessing of the Tides (38449) at him, and his line when he has it. Engaged: his line, the Fathomguards into combat with the
/// zone; Cataclysmic Bolt at a random mana user within 50 yd at 10 s (6 s), Sear Nova at 25 s (20-40 s), Enrage at 10
/// minutes. His summons attack his victim. JustReachedHome respawns the dead Fathomguards; DoAction(ACTION_RESET_ADDS)
/// (a Fathomguard's evade) evades him and despawns the guards. Death: his line, the cage (185474) within 100 yd opens and
/// Seer Olum (22820) walks out with his gossip and quest-giver flags. A Fathomguard's death gives him its power: Power of
/// Sharkkis 38455 (The Beast Within 38373 every 48 s), of Tidalvess 38452 (Spitfire Totem 38236 every 27 s, at himself) and
/// of Caribdis 38451 (Tidal Surge 38358 every 22 s, at his victim), with the matching line.
/// Deviations: the three powers (PERIODIC_TRIGGER_SPELL at TARGET_UNIT_NEARBY_ENTRY, cast by the dying guard) are refused by
/// the generator; the port keeps each power's periodic cast on Karathress itself (doPower) with the power's amplitude - the
/// aura does not show in his aura list. The guards' boss boundary is not kept. creature_text has no groups 5 and 6 for
/// 21214 in the reference data, so SAY_SLAY and SAY_DEATH say nothing (as in AzerothCore).
struct PortFathomlordKarathress : LocalBossAI {
    enum : uint32_t { kCataclysmicBolt=38441, kSearNova=38445, kEnrage=24318, kBlessing=38449, kBeastWithin=38373,
                      kSpitfireTotem=38236, kTidalSurge=38358, kCage=185474, kOlum=22820 };
    enum : uint8_t { kSayAggro=0, kSayGainBlessing=1, kSayGainAbility1=2, kSayGainAbility2=3, kSayGainAbility3=4, kSaySlay=5,
                     kSayDeath=6, kGroupPowers=2 };
    static constexpr float kOlumWalk[3]={456.17194f,-544.31866f,-7.5470476f};
    using LocalBossAI::LocalBossAI;
    std::vector<LocalRealmNpc*> guards(bool alive) {
        std::vector<LocalRealmNpc*> out;
        for(const uint32_t e:kLocalFathomguards)for(auto* m:creaturesWithEntryInRange(e,150.f))if(m&&(!alive||!m->dead))out.push_back(m);
        return out;
    }
    void reset() override {
        _reset();
        scheduleHealthCheck({75},[this]{
            for(auto* m:guards(true))castSpellBy(*m,self->guid,kBlessing,true);
            if(unitHasAura(self->guid,kBlessing))talk(kSayGainBlessing);
        });
    }
    void justReachedHome() override {
        for(const uint32_t e:kLocalFathomguards)for(auto* m:creaturesWithEntry(e))if(m->dead){m->respawnTimer=0.f;g.respawnAt[m->guid]=g.now;}
    }
    void justSummoned(LocalRealmNpc& s) override {
        summons.push_back(s.guid);
        if(self->targetGuid)attackStart(s,self->targetGuid);
        doZoneInCombat(&s);
    }
    void killedUnit(uint64_t) override {talk(kSaySlay);}
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        talk(kSayAggro);
        for(auto* m:guards(true))doZoneInCombat(m);
        scheduler.schedule(10000,[this](LocalTaskContext& c){
                     // SelectTarget(Random, 0, PowerUsersSelector(me, POWER_MANA, 50.0f, true))
                     std::vector<uint64_t> users;
                     for(const auto& e:self->threat) {
                         auto* p=playerUnit(e.guid);
                         if(!p||p->dead||!p->health||p->resourceType!=LocalResourceType::Mana||!p->maxMana)continue;
                         if(!localWithinCombatRange(distance2(self->x,self->y,self->z,p->x,p->y,p->z),50.f,ownReach(),unitReach(p->guid)))continue;
                         users.push_back(p->guid);
                     }
                     if(!users.empty())castSpell(users[urand(0,uint32_t(users.size()-1))],kCataclysmicBolt);
                     c.repeat(6000);})
                 .schedule(25000,[this](LocalTaskContext& c){doCastSelf(kSearNova);c.repeat(20000,40000);})
                 .schedule(600000,[this](LocalTaskContext&){doCastSelf(kEnrage,true);});
    }
    /// A Fathomguard's death: its power on Karathress (the periodic cast) and its line.
    void doPower(uint32_t guard) {
        switch(guard){
            case 21966: // Power of Sharkkis 38455: amplitude 48 s, The Beast Within at himself
                talk(kSayGainAbility2);
                scheduler.scheduleGroup(48000,kGroupPowers,[this](LocalTaskContext& c){doCastSelf(kBeastWithin,true);c.repeat(48000);});
                break;
            case 21965: // Power of Tidalvess 38452: amplitude 27 s, Spitfire Totem at himself
                talk(kSayGainAbility1);
                scheduler.scheduleGroup(27000,kGroupPowers,[this](LocalTaskContext& c){doCastSelf(kSpitfireTotem,true);c.repeat(27000);});
                break;
            case 21964: // Power of Caribdis 38451: amplitude 22 s, Tidal Surge at his victim
                talk(kSayGainAbility3);
                scheduler.scheduleGroup(22000,kGroupPowers,[this](LocalTaskContext& c){if(self->targetGuid)castSpell(self->targetGuid,kTidalSurge,true);c.repeat(22000);});
                break;
            default:break;
        }
    }
    void doAction(int32_t action) override {
        if(action==kLocalKarathressResetAdds) {
            enterEvadeMode();
            for(auto* m:guards(false))despawnOrUnsummon(*m);
        } else if(action>=21964&&action<=21966) doPower(uint32_t(action));
    }
    void justDied(uint64_t killer) override {
        talk(kSayDeath);
        LocalBossAI::justDied(killer);
        if(const auto* cage=findNearestGameObject(kCage,100.f))setGoState(cage,0); // GO_STATE_ACTIVE
        if(auto* olum=findNearestCreature(kOlum,200.f)) {
            g.npcMovePoint(*olum,0,kOlumWalk[0],kOlumWalk[1],kOlumWalk[2]);
            g.npcSetFlags(*olum,g.npcEffectiveFlags(*olum)|1u|2u); // UNIT_NPC_FLAG_GOSSIP | UNIT_NPC_FLAG_QUESTGIVER
        }
    }
};

// port 21966 boss_fathomguard_sharkkis Outland/CoilfangReservoir/SerpentShrine/boss_fathomlord_karathress.cpp
// port 21965 boss_fathomguard_tidalvess Outland/CoilfangReservoir/SerpentShrine/boss_fathomlord_karathress.cpp
// port 21964 boss_fathomguard_caribdis Outland/CoilfangReservoir/SerpentShrine/boss_fathomlord_karathress.cpp
/// 4.1531 the three Fathomguards (ScriptedAI). Engaged: Karathress attacks their attacker.
/// Sharkkis: Hurl Trident at a random target at 2.5 s (5 s), Multi-Toss at 20.65 s (12.15-26.35 s), Leeching Throw at a random
/// mana user within 50 yd at 6.05 s (6.05-22.25 s), The Beast Within with Bestial Wrath on each of his summons at 41.25 s
/// (39.95-46.05 s), Fathom Lurker or Fathom Sporebat at 14.55 s (30.3 s); his summons join the zone's fight.
/// Tidalvess (no new cast while casting): Frost Shock at 10.9 s (10.9-14.7 s); a totem at 15.8 s (13.35-24.25 s) from the
/// list Spitfire / Greater Earthbind / Greater Poison Cleansing while one is left, each back on the list 59 / 44 / 29 s
/// after it went up; its summons attack its victim.
/// Caribdis (no new cast while casting): Water Bolt Volley at 27.9 s (6.05-19.75 s), Tidal Surge at 23.05 s (24.25-33.25 s),
/// Summon Cyclone at a random target at 15.75 s (47.25-51.55 s).
/// Death: the guard's power on Karathress with his line (PortFathomlordKarathress::doPower), then it despawns 1 s later.
/// Evade: Karathress's DoAction(ACTION_RESET_ADDS). Reset despawns the guard's summons.
/// Deviation: Caribdis's Healing Wave (38330, at the lowest-health ally within 60 yd missing 150000) is refused by the
/// generator and not cast.
struct PortFathomguard : LocalCreatureAI {
    enum : uint32_t { kHurlTrident=38374, kLeechingThrow=29436, kMultiToss=38366, kSummonSporebat=38431, kSummonLurker=38433,
                      kBeastWithin=38373, kBestialWrath=38371, kFrostShock=38234, kEarthbindTotem=38304,
                      kPoisonCleansingTotem=38306, kSpitfireTotem=38236, kSummonCyclone=38337, kWaterBoltVolley=38335,
                      kTidalSurge=38358, kKarathress=21214, kSharkkis=21966, kTidalvess=21965, kCaribdis=21964,
                      kTotemSpitfire=22091, kTotemEarthbind=22486, kTotemCleansing=22487 };
    LocalTaskScheduler totemScheduler;
    std::deque<uint32_t> totemList;
    PortFathomguard(Impl& owner,const LocalRealmNpc& n):LocalCreatureAI(owner,n){setBoundary(3);} // P16 SetBoundary(GetBossBoundary(DATA_FATHOM_LORD_KARATHRESS 3))
    LocalRealmNpc* karathress(){return findNearestCreature(kKarathress,150.f);}
    void doActionOnKarathress(int32_t action) {
        auto* k=karathress();if(!k)return;
        if(auto* port=g.bindAI(*k,players()))port->doAction(action);
    }
    std::vector<uint64_t> ownSummons() {
        std::vector<uint64_t> out;
        for(const auto& m:g.npcs)if(!m.dead&&m.npcSummoner==self->guid)out.push_back(m.guid);
        return out;
    }
    void reset() override {
        scheduler.cancelAll();totemScheduler.cancelAll();
        for(const uint64_t s:ownSummons())if(auto* m=creatureUnit(s))despawnOrUnsummon(*m); // _summons.DespawnAll()
        totemList={kTotemSpitfire,kTotemEarthbind,kTotemCleansing};
    }
    std::vector<uint64_t> manaUsers(float range) {
        std::vector<uint64_t> users;
        for(const auto& e:self->threat) {
            auto* p=playerUnit(e.guid);
            if(!p||p->dead||!p->health||p->resourceType!=LocalResourceType::Mana||!p->maxMana)continue;
            if(!localWithinCombatRange(distance2(self->x,self->y,self->z,p->x,p->y,p->z),range,ownReach(),unitReach(p->guid)))continue;
            users.push_back(p->guid);
        }
        return users;
    }
    void justSummoned(LocalRealmNpc& s) override {
        if(self->entry==kTidalvess&&self->targetGuid)attackStart(s,self->targetGuid);
        if(self->entry!=kCaribdis)doZoneInCombat(&s);
    }
    void justEngagedWith(uint64_t who) override {
        if(auto* k=karathress())attackStart(*k,who);
        if(self->entry==kSharkkis) {
            scheduler.schedule(2500,[this](LocalTaskContext& c){doCastRandomTarget(kHurlTrident);c.repeat(5000);})
                     .schedule(20650,[this](LocalTaskContext& c){doCastRandomTarget(kMultiToss);c.repeat(12150,26350);})
                     .schedule(6050,[this](LocalTaskContext& c){
                         const auto users=manaUsers(50.f);
                         if(!users.empty())castSpell(users[urand(0,uint32_t(users.size()-1))],kLeechingThrow);
                         c.repeat(6050,22250);})
                     .schedule(41250,[this](LocalTaskContext& c){
                         doCastSelf(kBeastWithin);
                         for(const uint64_t s:ownSummons())castSpell(s,kBestialWrath,true);
                         c.repeat(39950,46050);})
                     .schedule(14550,[this](LocalTaskContext& c){doCastSelf(urand(0,1)?kSummonLurker:kSummonSporebat);c.repeat(30300);});
        } else if(self->entry==kTidalvess) {
            // _scheduler.SetValidator(!casting): a task due while casting waits
            scheduler.schedule(10900,[this](LocalTaskContext& c){if(casting()){c.repeat(100);return;}doCastVictim(kFrostShock);c.repeat(10900,14700);})
                     .schedule(15800,[this](LocalTaskContext& c){
                         if(casting()){c.repeat(100);return;}
                         if(!totemList.empty()) { // don't summon when all totems are up
                             const uint32_t totem=totemList.front();totemList.pop_front();
                             doCastSelf(totem==kTotemSpitfire?kSpitfireTotem:totem==kTotemEarthbind?kEarthbindTotem:kPoisonCleansingTotem);
                             const uint32_t ms=totem==kTotemSpitfire?59000:totem==kTotemEarthbind?44000:29000; // ScheduleRemoval
                             totemScheduler.schedule(ms,[this,totem](LocalTaskContext&){totemList.push_back(totem);});
                         }
                         c.repeat(13350,24250);});
        } else if(self->entry==kCaribdis) {
            scheduler.schedule(27900,[this](LocalTaskContext& c){if(casting()){c.repeat(100);return;}doCastSelf(kWaterBoltVolley);c.repeat(6050,19750);})
                     .schedule(23050,[this](LocalTaskContext& c){if(casting()){c.repeat(100);return;}doCastSelf(kTidalSurge);c.repeat(24250,33250);})
                     .schedule(15750,[this](LocalTaskContext& c){if(casting()){c.repeat(100);return;}doCastRandomTarget(kSummonCyclone);c.repeat(47250,51550);});
        }
    }
    void justDied(uint64_t) override {
        if(karathress()) {
            doActionOnKarathress(int32_t(self->entry)); // the power on Karathress and his line
            if(!self->npcDespawned){self->npcDespawnPending=true;self->npcDespawnDelayMs=1000;} // DespawnOrUnsummon(1s)
        }
    }
    void enterEvadeMode() override {
        doActionOnKarathress(kLocalKarathressResetAdds);
        LocalCreatureAI::enterEvadeMode();
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        scheduler.update(diff);
        totemScheduler.update(diff);
        doMeleeAttackIfReady();
    }
};

// ---------------------------------------------------------------- 4.1539 Serpentshrine Cavern: The Lurker Below

/// 4.1539 Unit::KnockbackFrom on a character (SPELL_EFFECT_KNOCK_BACK: MiscValue / 10 away, BasePoints / 10 up) after the
/// effect's frost damage, for the Lurker's refused Geyser and Spout cone.
static void localSscFrostKnock(Impl& g,LocalRealmNpc& caster,LocalRealmPlayer& p,uint32_t spell,uint32_t damage,float fromX,float fromY,
                               float speedXY,float speedZ,const std::vector<LocalRealmPlayer*>& players) {
    g.npcAuraDamage(caster,p,spell,16,damage,players,false); // SPELL_SCHOOL_MASK_FROST
    if(!p.dead&&p.health)Impl::arenaKnockback(p,fromX,fromY,speedXY,speedZ);
}

// port 21217 boss_the_lurker_below Outland/CoilfangReservoir/SerpentShrine/boss_lurker_below.cpp
/// 4.1539 boss_the_lurker_below (BossAI, DATA_THE_LURKER_BELOW). Reset: passive and not selectable (submerged). DoAction
/// (ACTION_START_EVENT, the Strange Pool's summon - SerpentShrineInstance in local_instance_ports.inc): aggressive, the
/// first swing 6 s later, selectable, zone combat. Engaged: phase one with the spout at 38.8 s and the dive at 91 s -
/// Geyser at a random character at 10.9 s (10.2-54.9 s), Whirl at 18.15 s (34.15-68.55 s), the spout (every 60 s: his
/// breath emote, Spout Visual, passive, facing his victim, Geyser pushed to 25 s and Whirl to 20 s, 3 s later Spout 37429
/// or 37430 at random). The dive: everything cancelled, Submerge Visual and Clear All Debuffs on himself, not selectable,
/// six Coilfang Ambushers and three Coilfang Guardians at the script's points (TIMED_DESPAWN_OUT_OF_COMBAT 10 s); 60 s
/// later, or 1 s after the last of them died, he surfaces (first swing 6 s later, selectable) and phase one starts again
/// with the spout at 10 s and the dive at 90.75 s. His swing: at his victim in melee range, else at a character of his
/// threat list in melee range, else Water Bolt at a random target. Evade: the pool comes back 10 s later and he despawns
/// 2 s after the evade.
/// Deviations: Geyser 37478 (SCHOOL_DAMAGE 3238 frost and KNOCK_BACK 10 / 15 at the destination's 10 yd) is refused by the
/// generator - the port strikes the characters within 10 yd of the random target's position and throws them from it.
/// Spout 37429 / 37430 (spell_lurker_below_spout: 16 s, a 250 ms period turning him +0.1 rad for 37429 and -0.1 rad for
/// 37430 and casting 37433 at each period; at its end the swing timer resets, he turns aggressive and takes his victim
/// again) and its cone 37433 (spell_lurker_below_spout_cone: CONE_ENEMY_24 of 100 yd filtered to characters in line within
/// 5 yd and not swimming; KNOCK_BACK 50 / 10 and 3238 frost) are refused: the port turns him itself and strikes those
/// characters. The stand states (submerged / standing) are not sent; SetTarget() during the spout is not sent; a threat
/// target he swings at in melee becomes his victim.
struct PortTheLurkerBelow : LocalBossAI {
    enum : uint32_t { kSpoutVisual=37431, kSpoutCone=37433, kWhirl=37660, kGeyser=37478, kWaterBolt=37138, kSubmerge=28819,
                      kClearDebuffs=34098, kAmbusher=21865, kGuardian=21873 };
    enum : uint8_t { kEmoteTakeBreath=0, kGroupGeyser=1, kGroupWhirl=2 };
    static constexpr int32_t kActionStartEvent=1;
    static constexpr float kAdds[9][3]={{2.855381f,-459.823914f,-19.182686f},{12.4f,-466.042267f,-19.182686f},
        {51.366653f,-460.836060f,-19.182686f},{62.597980f,-457.433044f,-19.182686f},{77.607452f,-384.302765f,-19.182686f},
        {63.897900f,-378.984924f,-19.182686f},{34.447250f,-387.333618f,-19.182686f},{14.388216f,-423.468018f,-19.625271f},
        {42.471519f,-445.115295f,-19.769423f}};
    bool submerged=true;
    uint32_t spoutMs=0,spoutTickMs=0;
    float spoutTurn=0.f;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        _reset();
        setReactState(0);setUnitFlag(kLocalUnitFlagNotSelectable,true);
        submerged=true;spoutMs=spoutTickMs=0;
    }
    void doAction(int32_t action) override {
        if(action!=kActionStartEvent)return;
        setReactState(2);self->attackTimer=6.f;
        setUnitFlag(kLocalUnitFlagNotSelectable,false);submerged=false;
        setInCombatWithZone();
    }
    void enterEvadeMode() override {
        LocalBossAI::enterEvadeMode();
        g.serpentShrinePoolRespawn(self->instanceId); // pool->Respawn(); SetRespawnTime(10)
        if(!self->npcDespawned){self->npcDespawnPending=true;self->npcDespawnDelayMs=2000;} // DespawnOrUnsummon(2s)
    }
    void justEngagedWith(uint64_t who) override {LocalBossAI::justEngagedWith(who);phaseOne(38800,91000);}
    bool anySummonAlive() {
        for(const uint64_t s:summons)if(const auto* m=creatureUnit(s);m&&!m->dead&&!m->npcUnsummoned)return true;
        return false;
    }
    void summonedCreatureDies(LocalRealmNpc&,uint64_t) override {if(!anySummonAlive()&&submerged)phaseTwo(1000);}
    void spoutTick() {
        float o=std::fmod(self->orientation+spoutTurn,2.f*float(M_PI));if(o<0.f)o+=2.f*float(M_PI);
        setFacing(o);
        const float cs=std::cos(o),sn=std::sin(o);
        for(auto* p:players()) {
            if(!p||p->dead||!p->health||p->mapId!=self->mapId||p->instanceId!=self->instanceId)continue;
            if(p->movementState&kLocalMovementInLiquid)continue; // IsInWater
            const float dx=p->x-self->x,dy=p->y-self->y;
            const float along=dx*cs+dy*sn,across=std::fabs(dy*cs-dx*sn);
            if(along<=0.f||dx*dx+dy*dy>100.f*100.f)continue; // the cone's 100 yd, in front (HasInArc(M_PI))
            if(across>=5.f+kLocalDefaultCombatReach)continue; // HasInLine(target, 5): the width plus the target's size
            localSscFrostKnock(g,me(),*p,kSpoutCone,3238,self->x,self->y,50.f,10.f,players());
        }
    }
    void phaseOne(uint32_t spoutTimer,uint32_t p2Timer) {
        scheduler.scheduleGroup(10900,kGroupGeyser,[this](LocalTaskContext& c){
                     // Geyser 37478 at a random target: the characters within 10 yd of its position
                     float x,y,z;const uint64_t t=selectTarget(Select::Random,0,0.f,true);
                     if(t&&unitPosition(t,x,y,z))for(auto* p:players())
                         if(p&&!p->dead&&p->health&&p->mapId==self->mapId&&p->instanceId==self->instanceId&&distance2(p->x,p->y,p->z,x,y,z)<=10.f*10.f)
                             localSscFrostKnock(g,me(),*p,kGeyser,3238,x,y,10.f,15.f,players());
                     c.repeat(10200,54900);})
                 .scheduleGroup(18150,kGroupWhirl,[this](LocalTaskContext& c){doCastSelf(kWhirl);c.repeat(34150,68550);})
                 .schedule(spoutTimer,[this](LocalTaskContext& c){
                     talk(kEmoteTakeBreath);
                     castSpell(guid,kSpoutVisual,true);
                     setReactState(0);
                     if(victim())setFacing(angleTo(victim()));
                     scheduler.rescheduleGroup(kGroupGeyser,25000);
                     scheduler.rescheduleGroup(kGroupWhirl,20000);
                     scheduler.schedule(3000,[this](LocalTaskContext&){
                         interruptNonMeleeSpells();
                         spoutMs=16000;spoutTickMs=250;spoutTurn=urand(0,1)?0.1f:-0.1f; // RAND(37429, 37430)
                     });
                     c.repeat(60000);})
                 .schedule(p2Timer,[this](LocalTaskContext&){
                     scheduler.cancelAll();spoutMs=0;
                     doCastSelf(kSubmerge);doCastSelf(kClearDebuffs,true);
                     setUnitFlag(kLocalUnitFlagNotSelectable,true);submerged=true;
                     for(uint32_t i=0;i<9;++i) {
                         const float o=std::atan2(self->y-kAdds[i][1],self->x-kAdds[i][0]); // positions[i].GetAngle(me)
                         summon(i<6?kAmbusher:kGuardian,kAdds[i][0],kAdds[i][1],kAdds[i][2],o,kLocalSummonTimedOutOfCombat,10000);
                     }
                     phaseTwo(60000);});
    }
    void phaseTwo(uint32_t timer) {
        scheduler.schedule(timer,[this](LocalTaskContext&){
            self->attackTimer=6.f;
            removeAurasDueToSpell(kSubmerge);
            setUnitFlag(kLocalUnitFlagNotSelectable,false);submerged=false;
            scheduler.cancelAll();
            phaseOne(10000,90750);
        });
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(spoutMs) {
            uint32_t left=diff;
            while(spoutMs&&left>=spoutTickMs){left-=spoutTickMs;spoutMs=spoutMs>spoutTickMs?spoutMs-spoutTickMs:0;spoutTickMs=250;spoutTick();}
            if(spoutMs&&left)spoutTickMs-=left;
            if(!spoutMs){self->attackTimer=g.npcAttackSeconds(*self);setReactState(2);} // the aura's removal
        }
        scheduler.update(diff);
        if(submerged||self->npcReactState!=2||!attackReady()||casting())return;
        uint64_t target=withinMeleeRange(victim())?victim():0;
        if(!target)for(const auto& e:self->threat)if(e.guid&&withinMeleeRange(e.guid)){target=e.guid;break;}
        if(target){self->targetGuid=target;doMeleeAttackIfReady();return;}
        if(const uint64_t t=selectTarget(Select::Random,0))castSpell(t,kWaterBolt);
        self->attackTimer=g.npcAttackSeconds(*self);
    }
};

// ---------------------------------------------------------------- 4.1539 Serpentshrine Cavern: Leotheras the Blind

// port 21215 boss_leotheras_the_blind Outland/CoilfangReservoir/SerpentShrine/boss_leotheras_the_blind.cpp
/// 4.1539 boss_leotheras_the_blind (BossAI, DATA_LEOTHERAS_THE_BLIND). Reset: Clear Consuming Madness (37750: every
/// character with Consuming Madness dies), Dual Wield, passive. DoAction(ACTION_CHECK_SPELLBINDERS) - each Greyheart
/// Spellbinder's death (its SmartAI row, 205 instance storage target): once none of the three is alive his auras go, he
/// turns aggressive, joins the zone's fight, says his line, Berserk at 10 minutes, then the night elf form: threat reset,
/// Whirlwind at 25.05-32.55 s (30.25-34.9 s), at 60.35 s threat reset, his line and the demon form - threat reset,
/// Whirlwind off, Metamorphosis, the Whirlwind cancelled, every 1 s his victim chased to 40 yd, at 24.25 s his line and
/// Insidious Whisper at up to five characters other than his victim, at 60 s threat reset, Metamorphosis off and the night
/// elf form again. In the demon form his swing is Chaos Blast at his victim (the 2 s timer after it). At 15 %: Whirlwind
/// off, out of the demon form (the night elf group 10 s later), not selectable, passive, the demon group cancelled,
/// everything 10 s later, his line; at 4 s Summon Shadow of Leotheras, at 6 s threat reset, selectable, aggressive.
/// Slay: the line of his form; death: his line.
/// Deviations: Whirlwind 37640 (PERIODIC_TRIGGER_SPELL 37641 every 1 s for 12 s) and 37641 (spell_leotheras_whirlwind: 3000
/// physical within 10 yd, a 2500 / 3 s bleed, and the script effect - threat reset and a 33 % taunt 37548 by a random
/// character within 30 yd) are refused: the port strikes the 3000 each second, resets his threat and makes the taunting
/// character his victim (top threat + 1); the bleed is not applied. Insidious Whisper 37676
/// (spell_leotheras_insidious_whisper: SRC_AREA_ENEMY 99 yd without his victim, 30 s; its aura makes the character cast
/// Summon Inner Demon 37735 at itself, and an expiry makes him cast Consuming Madness 37749 at it) is refused: the port
/// picks the characters, summons each one's Inner Demon (21857, the character as its summoner) and keeps the 30 s itself;
/// the whisper ends with its demon's death. Consuming Madness (AOE_CHARM) is refused - the realm does not charm
/// characters: the character is only marked for 37750's death at his reset, which the port carries. Clear Consuming
/// Madness 37750 (spell_leotheras_clear_consuming_madness: Unit::Kill) is refused and carried that way. His chase at 40 yd
/// in the demon form is the runtime's chase held within 40 yd. The stand state (kneeling) and the equipment swap are not
/// sent; the Spellbinders' DoAction row is heard by a 1 s check of their deaths.
struct PortLeotherasTheBlind : LocalBossAI {
    enum : uint32_t { kDualWield=42459, kBerserk=26662, kWhirlwindTick=37641, kSummonShadow=37781, kChaosBlast=37674,
                      kMetamorphosis=37673, kSummonInnerDemon=37735, kInnerDemon=21857, kSpellbinder=21806 };
    enum : uint8_t { kSayAggro=0, kSaySwitchToDemon=1, kSayInnerDemons=2, kSayDemonSlay=3, kSayNightelfSlay=4, kSayFinalForm=5,
                     kSayDeath=6, kGroupCombat=1, kGroupDemon=2 };
    static constexpr int32_t kActionCheckSpellbinders=1;
    struct Whisper { uint64_t player=0, demon=0; uint32_t remainingMs=0; };
    std::vector<Whisper> whispers;
    std::vector<uint64_t> maddened; // Consuming Madness, for 37750
    bool demonForm=false, started=false;
    uint32_t whirlMs=0, whirlTickMs=0, spellbinderCheckMs=1000;
    int32_t spellbindersAlive=-1;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        _reset();
        // Clear Consuming Madness 37750 (Unit::Kill of each character with Consuming Madness)
        for(const uint64_t m:maddened)if(auto* p=playerUnit(m);p&&!p->dead&&p->health)g.npcAuraDamage(me(),*p,37750,32,1000000,players(),true,false); /* Solo-Balance: a kill or a share of health, never scaled */
        maddened.clear();
        for(const auto& w:whispers)if(auto* d=creatureUnit(w.demon);d&&!d->dead)despawnOrUnsummon(*d);
        whispers.clear();
        doCastSelf(kDualWield,true);
        setReactState(0);
        demonForm=false;whirlMs=0;started=false;
        removeAurasDueToSpell(kMetamorphosis);setCombatMovement(true);
        setUnitFlag(kLocalUnitFlagNotSelectable,false);
        scheduleHealthCheck({15},[this]{
            whirlMs=0; // RemoveAurasDueToSpell(SPELL_WHIRLWIND)
            if(demonForm){demonForm=false;removeAurasDueToSpell(kMetamorphosis);setCombatMovement(true);scheduler.rescheduleGroup(kGroupCombat,10000);}
            setUnitFlag(kLocalUnitFlagNotSelectable,true);
            scheduler.cancelGroup(kGroupDemon);
            scheduler.delayAll(10000);
            setReactState(0);stopMoving();
            talk(kSayFinalForm);
            scheduler.schedule(4000,[this](LocalTaskContext&){doCastSelf(kSummonShadow);})
                     .schedule(6000,[this](LocalTaskContext&){
                         resetAllThreat();
                         setUnitFlag(kLocalUnitFlagNotSelectable,false);
                         setReactState(2);
                     });
        });
    }
    std::vector<LocalRealmNpc*> spellbinders(){return creaturesWithEntryInRange(kSpellbinder,150.f);}
    void doAction(int32_t action) override {
        if(action!=kActionCheckSpellbinders||started)return;
        for(const auto* s:spellbinders())if(s&&!s->dead)return; // formation->IsAnyMemberAlive(true)
        started=true;
        removeAllAuras();
        setReactState(2);
        setInCombatWithZone();
        talk(kSayAggro);
        scheduler.schedule(600000,[this](LocalTaskContext&){doCastSelf(kBerserk);});
        elfTime();
    }
    void elfTime() {
        resetAllThreat();
        interruptNonMeleeSpells();
        scheduler.scheduleGroup(25050,32550,kGroupCombat,[this](LocalTaskContext& c){whirlMs=12000;whirlTickMs=1000;c.repeat(30250,34900);})
                 .scheduleGroup(60350,kGroupDemon,[this](LocalTaskContext&){resetAllThreat();talk(kSaySwitchToDemon);demonTime();});
    }
    void demonTime() {
        resetAllThreat();
        whirlMs=0;
        interruptNonMeleeSpells();
        doCastSelf(kMetamorphosis,true);demonForm=true;
        scheduler.cancelGroup(kGroupCombat);
        scheduler.scheduleGroup(1000,kGroupDemon,[this](LocalTaskContext& c){
                     // MoveToTargetIfOutOfRange: chase beyond 40 yd, stand within it
                     const bool far=victim()&&!withinDist(victim(),40.f);
                     setCombatMovement(far);if(!far)stopMoving();
                     c.repeat(1000);})
                 .scheduleGroup(24250,kGroupDemon,[this](LocalTaskContext&){talk(kSayInnerDemons);insidiousWhisper();})
                 .schedule(60000,[this](LocalTaskContext&){
                     resetAllThreat();
                     demonForm=false;removeAurasDueToSpell(kMetamorphosis);setCombatMovement(true);
                     scheduler.cancelGroup(kGroupDemon);
                     elfTime();
                 });
    }
    /// Insidious Whisper 37676 (CastCustomSpell MAX_TARGETS 5): characters within 99 yd but his victim; each one's demon.
    void insidiousWhisper() {
        std::vector<LocalRealmPlayer*> pool;
        for(auto* p:players())
            if(p&&!p->dead&&p->health&&p->mapId==self->mapId&&p->instanceId==self->instanceId&&p->guid!=victim()&&
               distance2(self->x,self->y,self->z,p->x,p->y,p->z)<=99.f*99.f&&g.npcCanAttack(*p,*self))pool.push_back(p);
        for(uint32_t n=0;n<5&&!pool.empty();++n) {
            const uint32_t k=urand(0,uint32_t(pool.size()-1));auto* p=pool[k];pool.erase(pool.begin()+k);
            // Summon Inner Demon 37735 cast by the character at itself (TARGET_DEST_CASTER)
            auto* d=g.npcSummonAt(self->mapId,self->instanceId,p->guid,kInnerDemon,p->x,p->y,p->z,p->orientation,kLocalSummonDead,0,kSummonInnerDemon,players(),p->guid);
            const uint64_t demon=d?d->guid:0;
            if(auto* placed=creatureUnit(demon))g.creatureAIPlayerSummoned(*placed,p->guid,players());
            whispers.push_back({p->guid,demon,30000});
        }
    }
    void tickWhispers(uint32_t diff) {
        for(auto it=whispers.begin();it!=whispers.end();) {
            auto* p=playerUnit(it->player);
            const auto* d=creatureUnit(it->demon);
            if(!p||p->dead||!p->health||!d||d->dead||d->npcUnsummoned){it=whispers.erase(it);continue;} // the demon's death: RemoveAurasDueToSpell
            if(it->remainingMs>diff){it->remainingMs-=diff;++it;continue;}
            // the whisper expires: Consuming Madness 37749 at the character (not a charm here)
            if(std::find(maddened.begin(),maddened.end(),p->guid)==maddened.end())maddened.push_back(p->guid);
            LOG_INFO("[LOCAL_BOSS] Leotheras consuming madness player=",p->guid);
            it=whispers.erase(it);
        }
    }
    void tickWhirlwind(uint32_t diff) {
        if(!whirlMs)return;
        uint32_t left=diff;
        while(whirlMs&&left>=whirlTickMs) {
            left-=whirlTickMs;whirlMs=whirlMs>whirlTickMs?whirlMs-whirlTickMs:0;whirlTickMs=1000;
            for(auto* p:players())
                if(p&&!p->dead&&p->health&&p->mapId==self->mapId&&p->instanceId==self->instanceId&&
                   distance2(self->x,self->y,self->z,p->x,p->y,p->z)<=10.f*10.f)g.npcAuraDamage(me(),*p,kWhirlwindTick,1,3000,players(),false);
            resetAllThreat(); // spell_leotheras_whirlwind
            if(urand(0,99)<33)if(const uint64_t t=selectTarget(Select::Random,0,30.f,true)) {
                uint64_t top=0;for(const auto& e:self->threat)top=std::max(top,e.amount);
                addThreat(t,top+1);self->targetGuid=t; // the character's Taunt 37548 at him
            }
        }
        if(whirlMs&&left)whirlTickMs-=left;
    }
    void killedUnit(uint64_t) override {talk(demonForm?kSayDemonSlay:kSayNightelfSlay);}
    void justDied(uint64_t killer) override {talk(kSayDeath);LocalBossAI::justDied(killer);}
    void updateAI(uint32_t diff) override {
        tickWhispers(diff);
        if(!started) { // the Spellbinders' On Just Died -> DoAction(ACTION_CHECK_SPELLBINDERS)
            if(spellbinderCheckMs>diff)spellbinderCheckMs-=diff;
            else {
                spellbinderCheckMs=1000;
                int32_t alive=0;bool any=false;
                for(const auto* s:spellbinders())if(s){any=true;if(!s->dead)++alive;}
                if(any&&spellbindersAlive>0&&alive<spellbindersAlive)doAction(kActionCheckSpellbinders);
                spellbindersAlive=alive;
            }
        }
        if(!updateVictim())return;
        scheduler.update(diff);
        tickWhirlwind(diff);
        if(casting())return;
        if(!demonForm){if(self->npcReactState!=0)doMeleeAttackIfReady();return;}
        if(attackReady()) {
            if(!doCastVictim(kChaosBlast))doMeleeAttackIfReady(); // a pet's taunt: no valid target for Chaos Blast
            else self->attackTimer=2.f;
        }
    }
};

// port 21857 npc_inner_demon Outland/CoilfangReservoir/SerpentShrine/boss_leotheras_the_blind.cpp
/// 4.1539 npc_inner_demon (ScriptedAI). Summoned by a whispered character: Shadow Bolt at its victim from 4 s, every 6 s;
/// it attacks its summoner only and takes damage from it only. Its death ends the summoner's whisper (Leotheras's port
/// hears it). Deviations: CanBeSeen (only its summoner sees it) is not kept - every character sees it. Demon Link 37716 (its
/// addon aura, spell_leotheras_demon_link: the periodic 38007 at its victim instead of itself) is refused; the port casts
/// 38007 at its victim every 1 s. Its 37713 addon aura is refused by the generator.
struct PortInnerDemon : LocalCreatureAI {
    enum : uint32_t { kShadowBolt=39309, kDemonLinkTrigger=38007 };
    uint64_t summoner=0;
    uint32_t linkMs=1000;
    using LocalCreatureAI::LocalCreatureAI;
    void isSummonedBy(uint64_t who) override {
        summoner=who;
        scheduler.cancelAll();
        scheduler.schedule(4000,[this](LocalTaskContext& c){doCastVictim(kShadowBolt);c.repeat(6000);});
        attackStart(me(),who);
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {if(attacker!=summoner)damage=0;} // CanReceiveDamage
    void updateAI(uint32_t diff) override {
        // CanAIAttack: its summoner only
        for(auto& e:self->threat)if(e.guid&&e.guid!=summoner)e={};
        if(self->targetGuid&&self->targetGuid!=summoner)self->targetGuid=summoner;
        if(!updateVictim())return;
        scheduler.update(diff);
        if(linkMs>diff)linkMs-=diff;else{linkMs=1000;if(victim())castSpell(victim(),kDemonLinkTrigger,true);}
        doMeleeAttackIfReady();
    }
};

// ---------------------------------------------------------------- 4.1539 Serpentshrine Cavern: Lady Vashj

// port 21212 boss_lady_vashj Outland/CoilfangReservoir/SerpentShrine/boss_lady_vashj.cpp
/// 4.1539 boss_lady_vashj (BossAI, DATA_LADY_VASHJ). The first character she sees: her intro line. Engaged: her line,
/// Remove Tainted Cores (every Tainted Core 31088 of the characters is destroyed), Shock Blast at her victim at 14.55 s
/// (10.85-25.1 s), Static Charge at a random target at 18.15 s (7.25-27.05 s), Entangle at 25.45 s (18.2-51.5 s). Not in
/// melee range her swing is Multi-Shot (33 %) or Shoot at her victim, with her bow line at 15 %. At 70 %: her line,
/// everything cancelled, passive, back to her home. Home reached: rooted, facing her spawn's way, the instance's
/// DATA_ACTIVATE_SHIELD (the four Shield Generators selectable, a World Trigger 12999 summoned by her at each; each
/// trigger's Magic Barrier 38112 on her), Forked Lightning at a random target turning her to it at 2.4 s (2.4-12.45 s),
/// Summon Enchanted Elemental every 2.5 s from 0, Coilfang Elite every 45 s, Coilfang Strider every 60 s, Tainted
/// Elemental every 50 s, and a 1 s check: once no Magic Barrier is left her line, unrooted, aggressive, the chase, her
/// spells again and Summon Toxic Sporebat at 5 s, then every 20 s less one per bat summoned (down to 4 s). Her summons:
/// an Enchanted Elemental follows her walking and passive, a Toxic Sporebat roams 30 yd, a Tainted Elemental stays, the
/// others walk to her position. She evades farther than 80 yd (2d) from home or with no character within 100 yd.
/// Deviations: Magic Barrier 38112 (SCHOOL_IMMUNITY 127 at TARGET_UNIT_NEARBY_ENTRY, spell_lady_vashj_magic_barrier: each
/// barrier's removal deals 5 % of her maximum health to her) is refused: the port holds her immune to every school while
/// one of her World Triggers lives (a Tainted Core's use on a generator despawns the trigger beside it - the generators'
/// SmartGameObjectAI) and takes 5 % for each trigger lost. The wave spells 38017 / 38248 / 38241 / 38140
/// (spell_lady_vashj_summons: a random Invisible Stalker 15384 at 60-100 yd, 25-60 yd for the elite and the strider,
/// casting Summon Wave A-D Mob 38019 / 38247 / 38242 / 38244 at its 5 yd) are refused: the port picks the stalker the same
/// way and summons the creature within 5 yd of it itself, as her own summon (instance summonData). Summon Toxic Sporebat
/// 38494 and Summon Wave E Mob 38489 / 38490 / 38492 / 38493 (spell_target_position) are refused: the bat is summoned at
/// one of the four points at random. Remove Tainted Cores 39495 is refused and carried (DestroyItemCount on the characters
/// of her instance). The Toxic Sporebat's Spore Drop (its addon aura 38571, PERIODIC_TRIGGER_SPELL 38573 every 15 s;
/// spell_lady_vashj_spore_drop_effect: each enemy cast Toxic Spores 38574 - the Spore Drop Trigger 22207 at its feet,
/// 30 s) is refused: every 15 s each bat drops the trigger at one random character of her instance (not at every
/// character: the realm's 48 live summons would not hold a pool for each). The Tainted Core's Paralyze (38132, on looting,
/// a root) is refused and not applied; its removal by death (the core destroyed) is kept - a dead character's core goes.
/// The core's handover (Throw Tainted Core 38134 at an ally) is carried in SerpentShrineInstance.
struct PortLadyVashj : LocalBossAI {
    enum : uint32_t { kShoot=37770, kMultiShot=38310, kShockBlast=38509, kStaticCharge=38280, kEntangle=38316,
                      kForkedLightning=38145, kToxicSpores=38574, kWorldTrigger=12999, kStalker=15384, kEnchanted=21958,
                      kElite=22055, kStrider=22056, kTainted=22009, kSporebat=22140, kSporeDropTrigger=22207 };
    enum : uint8_t { kSayIntro=0, kSayAggro=1, kSayPhase1=2, kSayPhase2=3, kSayPhase3=4, kSayBowshot=5, kSaySlay=6,
                     kSayDeath=7 };
    static constexpr uint32_t kPointHome=1;
    static constexpr float kSporebatPoints[4][4]={{29.41f,-924.12f,72.9852f,1.58f},{-7.64f,-939.99f,72.9852f,0.36f},
                                                   {19.94f,-878.03f,72.9852f,4.88f},{29.68f,-923.58f,72.9852f,6.f}};
    bool intro=false, barrier=false;
    uint32_t count=0;
    std::vector<uint64_t> shieldTriggers;
    size_t barriersHeld=0;
    std::vector<std::pair<uint64_t,uint32_t>> sporebats; // bat, ms to its next Spore Drop
    uint32_t coreCheckMs=1000;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        count=0;
        _reset();
        barrier=false;barriersHeld=0;shieldTriggers.clear();sporebats.clear();
        applySchoolImmunity(127,false);
        setReactState(2);setCombatMovement(true);self->npcRooted=false; // ClearUnitState(ROOT) at the evade
        scheduleHealthCheck({70},[this]{
            talk(kSayPhase2);
            scheduler.cancelAll();
            interruptNonMeleeSpells();
            setReactState(0);setCombatMovement(false); // the point move replaces her chase
            movePoint(kPointHome,self->homeX,self->homeY,self->homeZ);
        });
    }
    void killedUnit(uint64_t) override {talk(kSaySlay);}
    void justDied(uint64_t killer) override {talk(kSayDeath);LocalBossAI::justDied(killer);}
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        talk(kSayAggro);
        g.serpentShrineDestroyCores(self->instanceId,0); // Remove Tainted Cores 39495
        scheduleSpells();
    }
    void justSummoned(LocalRealmNpc& s) override {
        summons.push_back(s.guid); // summons.Summon - no DoZoneInCombat
        switch(s.entry) {
            case kWorldTrigger:shieldTriggers.push_back(s.guid);break; // its Magic Barrier at her
            case kEnchanted:moveFollowBy(s,guid,0.f,0.f);s.npcWalking=true;s.npcReactState=0;break;
            case kTainted:break;
            case kSporebat:moveRandomOf(s,30.f);sporebats.push_back({s.guid,15000});break;
            default:g.npcMovePoint(s,kPointHome,self->x,self->y,self->z);break;
        }
    }
    void scheduleSpells() {
        scheduler.schedule(14550,[this](LocalTaskContext& c){doCastVictim(kShockBlast);c.repeat(10850,25100);})
                 .schedule(18150,[this](LocalTaskContext& c){doCastRandomTarget(kStaticCharge);c.repeat(7250,27050);})
                 .schedule(25450,[this](LocalTaskContext& c){doCastSelf(kEntangle);c.repeat(18200,51500);});
    }
    void moveInLineOfSight(uint64_t who) override {
        if(!intro&&playerUnit(who)){intro=true;talk(kSayIntro);}
    }
    /// spell_lady_vashj_summons: a random Invisible Stalker at the spell's distance, the wave creature within its 5 yd.
    void waveSummon(uint32_t entry,bool top) {
        const float minDist=top?25.f:60.f,maxDist=top?60.f:100.f;
        std::vector<LocalRealmNpc*> stalkers;
        for(auto* t:creaturesWithEntryInRange(kStalker,maxDist+10.f)) {
            const float d=std::hypot(t->x-self->x,t->y-self->y);
            if(d>=minDist&&d<=maxDist)stalkers.push_back(t);
        }
        if(stalkers.empty())return;
        const auto* t=stalkers[urand(0,uint32_t(stalkers.size()-1))];
        const float a=float(urand(0,6283))/1000.f,r=float(urand(0,5000))/1000.f; // TARGET_DEST_CASTER_RANDOM, 5 yd
        summon(entry,t->x+std::cos(a)*r,t->y+std::sin(a)*r,t->z,t->orientation,kLocalSummonDead,0);
    }
    size_t triggersAlive() {
        size_t n=0;
        for(const uint64_t s:shieldTriggers)if(const auto* m=creatureUnit(s);m&&!m->dead&&!m->npcDespawned&&!m->npcUnsummoned)++n;
        return n;
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||id!=kPointHome)return;
        self->npcRooted=true;stopMoving(); // UNIT_STATE_ROOT
        setFacing(self->spawnOrientation);
        // instance->SetData(DATA_ACTIVATE_SHIELD): the generators selectable, her World Trigger at each
        for(const auto& at:g.serpentShrineActivateShield(self->instanceId))summon(kWorldTrigger,at[0],at[1],at[2],0.f,kLocalSummonDead,0);
        barriersHeld=triggersAlive();barrier=barriersHeld>0;
        applySchoolImmunity(127,barrier);
        scheduler.schedule(2400,[this](LocalTaskContext& c){
                     if(const uint64_t t=selectTarget(Select::Random,0)){setFacing(angleTo(t));castSpell(t,kForkedLightning);}
                     c.repeat(2400,12450);})
                 .schedule(0,[this](LocalTaskContext& c){waveSummon(kEnchanted,false);c.repeat(2500);})
                 .schedule(45000,[this](LocalTaskContext& c){waveSummon(kElite,true);c.repeat(45000);})
                 .schedule(60000,[this](LocalTaskContext& c){waveSummon(kStrider,true);c.repeat(60000);})
                 .schedule(50000,[this](LocalTaskContext& c){waveSummon(kTainted,false);c.repeat(50000);})
                 .schedule(1000,[this](LocalTaskContext& c){
                     // each Magic Barrier's removal: Unit::DealDamage of 5 % of her maximum health
                     const size_t alive=triggersAlive();
                     for(;barriersHeld>alive;--barriersHeld) {
                         const uint64_t cut=pctHealth(5);
                         self->health=self->health>cut?self->health-cut:1;
                     }
                     if(alive){c.repeat(1000);return;}
                     barrier=false;applySchoolImmunity(127,false);
                     talk(kSayPhase3);
                     self->npcRooted=false;setCombatMovement(true); // MoveChase(victim)
                     setReactState(2);
                     scheduler.cancelAll();
                     scheduleSpells();
                     scheduler.schedule(5000,[this](LocalTaskContext& c2){
                         const auto& at=kSporebatPoints[urand(0,3)]; // RAND(SPELL_SUMMON_SPOREBAT1..4)
                         summon(kSporebat,at[0],at[1],at[2],at[3],kLocalSummonDead,0);
                         c2.repeat(20000-std::min<uint32_t>(count++,16)*1000);
                     });
                 });
    }
    void tickSporebats(uint32_t diff) {
        for(auto it=sporebats.begin();it!=sporebats.end();) {
            auto* bat=creatureUnit(it->first);
            if(!bat||bat->dead||bat->npcUnsummoned){it=sporebats.erase(it);continue;}
            if(it->second>diff){it->second-=diff;++it;continue;}
            it->second=15000;
            std::vector<LocalRealmPlayer*> list;
            for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==self->mapId&&p->instanceId==self->instanceId)list.push_back(p);
            if(!list.empty()) {
                auto* p=list[urand(0,uint32_t(list.size()-1))];
                g.npcSummonAt(self->mapId,self->instanceId,bat->guid,kSporeDropTrigger,p->x,p->y,p->z,p->orientation,kLocalSummonTimed,30000,kToxicSpores,players());
            }
            ++it;
        }
    }
    void updateAI(uint32_t diff) override {
        // the Paralyze's removal by death: a dead character's Tainted Core is destroyed
        if(coreCheckMs>diff)coreCheckMs-=diff;else{coreCheckMs=1000;g.serpentShrineDestroyCores(self->instanceId,1);}
        if(!updateVictim())return;
        // CheckEvadeIfOutOfCombatArea
        const bool playerNear=std::any_of(players().begin(),players().end(),[&](const LocalRealmPlayer* p){ // SelectTargetFromPlayerList(100)
            return p&&!p->dead&&p->health&&p->mapId==self->mapId&&p->instanceId==self->instanceId&&distance2(self->x,self->y,self->z,p->x,p->y,p->z)<=100.f*100.f;});
        if(std::hypot(self->x-self->homeX,self->y-self->homeY)>80.f||!playerNear){self->smartEvadeRequested=true;return;}
        scheduler.update(diff);
        tickSporebats(diff);
        if(self->npcReactState!=2||!attackReady())return;
        if(!withinMeleeRange(victim())) {
            self->attackTimer=g.npcAttackSeconds(*self);
            doCastVictim(urand(0,99)<33?kMultiShot:kShoot);
            if(urand(0,99)<15)talk(kSayBowshot);
        } else doMeleeAttackIfReady();
    }
};
