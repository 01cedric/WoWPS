// the Wrath 5-man dungeons' boss scripts (included right after local_creature_ports.inc; makeCreatureAI
// dispatches them). Each port follows its pinned source method by method, at normal difficulty: the heroic-only
// events and the achievement bookkeeping are not run. A spell the creature spell runtime does not reproduce is
// carried by the port itself where its work is small, else left out - every such case is named at the port.

// ---------------------------------------------------------------- The Nexus

// port 26794 boss_ormorok Northrend/Nexus/Nexus/boss_ormorok.cpp
/// 4.1440 boss_ormorok: Trample every 10 s, Frenzy below 26 % (its emote), and every 20 s the Crystal Spikes - nine
/// rings of four Crystal Spikes (27099, 7 s) walking outward 5 yd a ring, one ring every 200 ms. Not run: the
/// Crystal Spikes cast itself (47958, a visual), Spell Reflection every 30 s and its line (47981: its proc definition
/// is not reproduced), the heroic Crystalline Tangler. The spikes stand at Ormorok's height (no map height query).
struct PortOrmorok : LocalBossAI {
    enum : uint32_t { kTrample=48016, kFrenzy=48017, kCrystalSpike=27099,
        evCrystalSpikes=1, evTrample=2, evTangler=4, evHealth=5, evSummonSpikes=6 };
    enum : uint8_t { kSayAggro=1, kSayDeath=2, kSayCrystalSpikes=4, kSayKill=5, kEmoteFrenzy=6 };
    uint8_t spikesCount=0;
    using LocalBossAI::LocalBossAI;
    void reset() override {spikesCount=0;_reset();}
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);
        _justEngagedWith();
        events.schedule(evCrystalSpikes,12000);
        events.schedule(evTrample,10000);
        events.schedule(evHealth,1000);
        if(isHeroic())events.schedule(evTangler,17000); // 4.1707 IsHeroic(): Summon Crystalline Tangler 61564 at the nearest character within 50 yd at 17 s (17 s)
    }
    void justDied(uint64_t) override {talk(kSayDeath);_justDied();}
    void killedUnit(uint64_t) override {talk(kSayKill);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evHealth:
                if(healthBelowPct(26)){castSpell(guid,kFrenzy,true);talk(kEmoteFrenzy);break;}
                events.schedule(evHealth,1000);
                break;
            case evTrample:castSpell(guid,kTrample);events.schedule(evTrample,10000);break;
            case evTangler:if(const uint64_t t=selectTarget(Select::MinDistance,0,50.f,true))castSpell(t,61564,true);events.schedule(evTangler,17000);break;
            case evCrystalSpikes:
                talk(kSayCrystalSpikes);
                spikesCount=0;
                events.schedule(evSummonSpikes,300);
                events.schedule(evCrystalSpikes,20000);
                break;
            case evSummonSpikes:
                if(++spikesCount>9)break;
                for(int i=0;i<4;++i) {
                    const float o=float(urand(0,10000))/10000.f*2.f*3.14159265f;
                    summon(kCrystalSpike,self->x+5.f*spikesCount*std::cos(o),self->y+5.f*spikesCount*std::sin(o),self->z,0.f,kLocalSummonTimed,7000);
                }
                events.schedule(evSummonSpikes,200);
                break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// port 27099 npc_crystal_spike Northrend/Nexus/Nexus/boss_ormorok.cpp
/// 4.1440 npc_crystal_spike (a NullCreatureAI): the Crystal Spike object (188537, 3.5 s) at its spot, and 2 s later
/// Crystal Spike's damage (47944) around itself. The object's ACTIVE state (its burst animation) is not shown.
struct PortCrystalSpike : LocalCreatureAI {
    enum : uint32_t { kCrystalSpikeDamage=47944, kGoCrystalSpike=188537 };
    uint32_t damageTimer=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {summonGameObject(kGoCrystalSpike,self->x,self->y,self->z,0.f,3500);damageTimer=1;}
    void updateAI(uint32_t diff) override {
        if(!damageTimer)return;
        damageTimer+=diff;
        if(damageTimer>=2000){castSpell(guid,kCrystalSpikeDamage);damageTimer=0;}
    }
};

// port 26723 boss_keristrasza Northrend/Nexus/Nexus/boss_keristrasza.cpp
/// 4.1440 boss_keristrasza: held in her Frozen Prison (its stun, UNIT_FLAG_NON_ATTACKABLE) until the instance's three
/// orbs are DONE; then Crystalfire Breath at her victim every 14 s, Tail Sweep every 5 s, every 20 s her nova line and
/// Crystal Chains at a random character within 40 yd, and below 26 % her enrage line, its emote and Enrage.
/// P16 the orbs (DATA_TELESTRA_ORB .. DATA_ORMOROK_ORB, 5-7) are the Containment Spheres' (nexusSphereSetData); she reads
/// them at her reset and at the sphere's SetData(her entry). 4.1899 Intense Cold (48094, refused: its area aura's periodic trigger) is carried:
/// engaged, every 2 s each character within 50 yd gains a stack of Intense Cold 48095 (100 frost a second per stack); a
/// character that moves loses them (48095's AURA_INTERRUPT_FLAG_MOVE). Its -10 % haste per stack is not applied.
/// EVENT_ACHIEVEMENT_CHECK every 0.5 s puts a character above 2 stacks in her aGuids (the character marks, cleared at her
/// reset) for Intense Cold.
struct PortKeristrasza : LocalBossAI {
    enum : uint32_t { kFrozenPrison=47854, kTailSweep=50155, kCrystalChains=50997, kEnrage=8599, kCrystalfireBreath=48096,
        kTelestraOrb=5, kOrmorokOrb=7,
        evCrystalfireBreath=1, evCrystalChains=2, evTailSweep=3, evHealthCheck=4 };
    enum : uint8_t { kSayAggro=0, kSaySlay=1, kSayEnrage=2, kSayDeath=3, kSayCrystalNova=4, kEmoteFrenzy=5 };
    bool prisoned=false;
    struct Chill { uint8_t stacks=0; float x=0,y=0,z=0; };
    std::unordered_map<uint64_t,Chill> chill;
    uint32_t coldTickMs=2000,coldDamageMs=1000,achievementCheckMs=1000;
    void intenseCold(uint32_t diff) {
        for(auto* p:players()) {
            if(!p||p->mapId!=me().mapId||p->instanceId!=me().instanceId)continue;
            auto& c=chill[p->guid];
            if(distance2(p->x,p->y,p->z,c.x,c.y,c.z)>0.01f){c.stacks=0;c.x=p->x;c.y=p->y;c.z=p->z;} // moved: the aura interrupted
            if(p->dead)c.stacks=0;
        }
        if(coldTickMs>diff)coldTickMs-=diff;
        else {
            coldTickMs+=2000;
            for(auto* p:players())
                if(p&&!p->dead&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=2500.f) {
                    auto& c=chill[p->guid];if(c.stacks<50)++c.stacks;
                }
        }
        if(coldDamageMs>diff)coldDamageMs-=diff;
        else {
            coldDamageMs+=1000;
            for(auto* p:players())if(p&&!p->dead&&p->mapId==me().mapId&&p->instanceId==me().instanceId)
                if(const auto it=chill.find(p->guid);it!=chill.end()&&it->second.stacks)
                    g.npcAuraDamage(me(),*p,48095,16,100u*it->second.stacks,players(),false);
        }
        if(achievementCheckMs>diff)achievementCheckMs-=diff;
        else {
            achievementCheckMs+=500;
            for(const auto& [guid,c]:chill)if(c.stacks>2)markCharacterCriteria(7315,guid); // aGuids.insert
        }
    }
    using LocalBossAI::LocalBossAI;
    bool canRemovePrison() const {
        for(uint32_t i=kTelestraOrb;i<=kOrmorokOrb;++i)if(bossState(i)!=kLocalBossDone)return false;
        return true;
    }
    void setData(uint32_t type,uint32_t) override {if(type==entry&&canRemovePrison())removePrison(true);}
    void removePrison(bool remove) {
        if(remove){setUnitFlag(kLocalUnitFlagNonAttackable,false);removeAurasDueToSpell(kFrozenPrison);prisoned=false;}
        else{setUnitFlag(kLocalUnitFlagNonAttackable,true);castSpell(guid,kFrozenPrison,true);prisoned=true;}
    }
    void reset() override {_reset();removePrison(canRemovePrison());chill.clear();clearCharacterCriteria(7315);} // aGuids.clear()
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);
        _justEngagedWith();
        events.schedule(evCrystalfireBreath,14000);
        events.schedule(evCrystalChains,dungeonMode(20000u,11000u)); // 4.1707 DUNGEON_MODE(20s, 11s)
        events.schedule(evTailSweep,5000);
        events.schedule(evHealthCheck,1000);
        chill.clear();coldTickMs=2000;coldDamageMs=1000;achievementCheckMs=1000; // CastSpell(me, SPELL_INTENSE_COLD), EVENT_ACHIEVEMENT_CHECK 1 s
    }
    void justDied(uint64_t) override {talk(kSayDeath);_justDied();chill.clear();}
    void killedUnit(uint64_t) override {talk(kSaySlay);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        intenseCold(diff);
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evHealthCheck:
                if(healthBelowPct(26)){talk(kSayEnrage);talk(kEmoteFrenzy);castSpell(guid,kEnrage,true);break;}
                events.schedule(evHealthCheck,1000);
                break;
            case evCrystalfireBreath:castSpell(victim(),kCrystalfireBreath);events.schedule(evCrystalfireBreath,14000);break;
            case evTailSweep:castSpell(guid,kTailSweep);events.schedule(evTailSweep,5000);break;
            case evCrystalChains:
                talk(kSayCrystalNova);
                if(isHeroic())castSpell(guid,48179); // 4.1707 IsHeroic(): Crystalize 48179 instead of Crystal Chains
                else if(const uint64_t target=selectTarget(Select::Random,0,40.f,true))castSpell(target,kCrystalChains);
                events.schedule(evCrystalChains,dungeonMode(20000u,11000u)); // 4.1707 DUNGEON_MODE(20s, 11s)
                break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// port 26763 boss_anomalus Northrend/Nexus/Nexus/boss_anomalus.cpp
/// 4.1440 boss_anomalus: Spark at his victim every 5 s; every 25 s his rift line and emote and a Chaotic Rift (26918,
/// its own SmartAI) beside him; below 51 % every other rift also his Rift Shield, and a second later his shield emote
/// and Charge Rifts. His events stand still while the shield holds; it ends (and his cast with it) when the last rift
/// dies (the rift's SetData on its summoner). Close Rifts at his reset and death. More than 60 yd from home he evades.
/// Carried by the port: Create Rift's SUMMON (47743) as the rift at a random point within 10 yd; Charge Rifts (47747)
/// as its hit on each rift of his (the rifts' SPELLHIT rows; the aura's scale is not kept); Close Rifts (47745) as his
/// rifts' removal. The shield's remaining time does not delay his events when it ends early.
struct PortAnomalus : LocalBossAI {
    enum : uint32_t { kSpark=47751, kRiftShield=47748, kChargeRifts=47747, kChaoticRift=26918,
        evSpark=1, evArcaneAttraction=2, evSpawnRift=3, evChargeRifts=10 };
    enum : uint8_t { kSayAggro=0, kSayDeath=1, kSayRift=2, kEmoteRift=3, kEmoteShield=4 };
    bool empowered=true,achievement=true;uint16_t activeRifts=0; // 4.1899 achievement: Chaos Theory
    LocalBossEventMap events2;
    using LocalBossAI::LocalBossAI;
    void closeRifts(){despawnSummons();activeRifts=0;}
    void reset() override {_reset();empowered=true;achievement=true;events2.reset();closeRifts();}
    void setData(uint32_t type,uint32_t) override {
        if(type!=entry)return;
        if(activeRifts>0&&--activeRifts==0&&unitHasAura(guid,kRiftShield)){removeAurasDueToSpell(kRiftShield);interruptNonMeleeSpells();}
        achievement=false; // 4.1899 a Chaotic Rift destroyed
    }
    uint32_t getData(uint32_t data) override {return data==entry&&achievement?1u:0u;} // achievement_chaos_theory
    void justSummoned(LocalRealmNpc& s) override {LocalBossAI::justSummoned(s);++activeRifts;}
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);
        _justEngagedWith();
        activeRifts=0;
        events.schedule(evSpark,5000);
        events.schedule(evSpawnRift,isHeroic()?15000:25000); // 4.1707 IsHeroic() ? 15s : 25s
        if(isHeroic())events.schedule(evArcaneAttraction,8000); // 4.1707 IsHeroic(): Arcane Attraction 57063 at a random character within 50 yd at 8 s (15 s)
    }
    void justDied(uint64_t) override {talk(kSayDeath);_justDied();closeRifts();}
    void chargeRifts() {
        talk(kEmoteShield);
        for(const auto id:summons)if(auto* rift=creatureUnit(id);rift&&!rift->dead&&rift->entry==kChaoticRift) {
            g.smartFireEvents(*rift,kLocalSmartEventSpellHit,guid,players(),kChargeRifts,64);
        }
    }
    void updateAI(uint32_t diff) override {
        events2.update(diff);
        if(events2.execute()==evChargeRifts)chargeRifts();
        if(!updateVictim())return;
        // CheckEvadeIfOutOfCombatArea: farther than 60 yd (2d) from home.
        if(std::hypot(self->x-self->homeX,self->y-self->homeY)>60.f){self->smartEvadeRequested=true;return;}
        if(!unitHasAura(guid,kRiftShield))events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evSpark:castSpell(victim(),kSpark);events.schedule(evSpark,5000);break;
            case evSpawnRift:{
                talk(kSayRift);
                talk(kEmoteRift);
                float x=self->x,y=self->y,z=self->z;
                g.npcRandomPoint(self->x,self->y,self->z,10.f,x,y,z);
                summon(kChaoticRift,x,y,z,self->orientation,kLocalSummonManual,0);
                if(healthBelowPct(51)) {
                    if(empowered){castSpell(guid,kRiftShield,true);events2.schedule(evChargeRifts,1000);}
                    empowered=!empowered;
                }
                events.schedule(evSpawnRift,isHeroic()?15000:25000); // 4.1707 IsHeroic() ? 15s : 25s
                break;}
            case evArcaneAttraction:if(const uint64_t t=selectTarget(Select::Random,0,50.f,true))castSpell(t,57063);events.schedule(evArcaneAttraction,15000);break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// ---------------------------------------------------------------- Halls of Lightning

// port 28923 boss_loken Northrend/Ulduar/HallsOfLightning/boss_loken.cpp
/// 4.1440 boss_loken: his two intro lines (10 s apart) when a character first comes within 40 yd; his 75 / 50 / 25 %
/// lines; every 15 s his nova line and emote, Lightning Nova's visual and thunders on himself and Lightning Nova
/// around him, standing still until the cast ends (the visual's removal: the thunders go, he chases again).
/// Not run: Pulsing Shockwave (52961 / 59414, the distance-scaled damage of spell_loken_pulsing_shockwave), the
/// heroic Arc Lightning.
struct PortLoken : LocalBossAI {
    enum : uint32_t { kLightningNova=52960, kLightningNovaVisual=56502, kLightningNovaThunders=52663,
        evIntro2=1 };
    enum : uint8_t { kSayIntro1=0, kSayIntro2=1, kSayAggro=2, kSayNova=3, kSaySlay=4, kSay75=5, kSay50=6, kSay25=7, kSayDeath=8, kEmoteNova=9 };
    bool introDone=false,novaActive=false;
    LocalBossEventMap events2;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        _reset();
        removeAllAuras();
        novaActive=false;
        scheduleHealthCheck({75},[this]{talk(kSay75);});
        scheduleHealthCheck({50},[this]{talk(kSay50);});
        scheduleHealthCheck({25},[this]{talk(kSay25);});
    }
    void moveInLineOfSight(uint64_t who) override {
        if(introDone||!playerUnit(who)||!withinDist(who,40.f))return;
        talk(kSayIntro1);
        events2.schedule(evIntro2,10000);
        introDone=true;
    }
    void justEngagedWith(uint64_t) override {
        events2.reset();
        _justEngagedWith();
        talk(kSayAggro);
        scheduleTimedEvent(15000,0,[this]{
            talk(kSayNova);
            talk(kEmoteNova);
            castSpell(guid,kLightningNovaVisual,true);
            castSpell(guid,kLightningNovaThunders,true);
            castSpell(guid,kLightningNova);
            holdChase(true);
            novaActive=true;
        },15000);
        if(isHeroic())scheduleTimedEvent(10000,10000,[this]{doCastRandomTarget(52921,0,100.f,false);},12000); // 4.1707 IsHeroic(): Arc Lightning 52921 within 100 yd at 10 s (12 s)
        if(isHeroic())startTimedAchievement(20384); // 4.1895 IsHeroic(): DoStartTimedAchievement(EVENT, ACHIEVEMENT_TIMELY_DEATH)
    }
    void justDied(uint64_t) override {_justDied();talk(kSayDeath);}
    void killedUnit(uint64_t victim) override {if(playerUnit(victim))talk(kSaySlay);}
    void updateAI(uint32_t diff) override {
        events2.update(diff);
        if(events2.execute()==evIntro2)talk(kSayIntro2);
        // OnAuraRemove(Lightning Nova's visual): the thunders go, he chases his victim again.
        if(novaActive&&!casting()){removeAurasDueToSpell(kLightningNovaThunders);removeAurasDueToSpell(kLightningNovaVisual);holdChase(false);novaActive=false;}
        LocalBossAI::updateAI(diff);
    }
};

// port 28587 boss_volkhan Northrend/Ulduar/HallsOfLightning/boss_volkhan.cpp
/// 4.1440 boss_volkhan: engaged he calls the zone in; every 30-36 s (first after 9-14 s) his forge line and his run
/// to the anvil along his three waypoints, passive, where he roots and casts Temper - its hit brings two Molten
/// Golems (28695, his faction, each attacking a random character) and frees him; below 25 % his stomp line,
/// Shattering Stomp and the shatter order to his golems; more than 95 yd from the anvil he evades; his death removes
/// the Slag. Carried by the port: Temper (52238, its 1 s cast and its DUMMY at the Volkhan's Anvil trigger 28823, which
/// the catalog does not place) as a 1 s hold, then its hit; Summon Molten Golem (52405) as the golem beside him. Not
/// run: Heat (52387, the golems' heating aura), his run speed changes, Temper's visual.
struct PortVolkhan : LocalBossAI {
    enum : uint32_t { kShatteringStomp=52237, kTemper=52238, kMoltenGolem=28695, kSlag=28585,
        kPointAnvil=1, kActionShatter=1, evCheckHealth=2, evPosition=4, evMoveToAnvil=5, evTemperHit=20 };
    enum : uint8_t { kSayAggro=0, kSayForge=1, kSayStomp=2, kSaySlay=3, kSayDeath=4 };
    float nx=0,ny=0,nz=0;uint32_t pointId=0,shatteredCount=0;bool shatteredStompCast=false,rooted=false;
    LocalBossEventMap events2;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        _reset();events2.reset();nx=ny=nz=0;pointId=0;shatteredCount=0;shatteredStompCast=false;rooted=false;setReactState(2);holdChase(false);
        setInstanceCriteria(7321,0,true); // 4.1895 DATA_VOLKHAN_ACHIEVEMENT true (Shatter Resistant)
    }
    /// 4.1895 ACTION_DESTROYED from a shattered golem: more than four and Shatter Resistant fails.
    void doAction(int32_t action) override {if(action==2&&++shatteredCount>4)setInstanceCriteria(7321,0,false);}
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        setInCombatWithZone();
        talk(kSayAggro);
        events.schedule(evMoveToAnvil,urand(9000,14000));
        events.schedule(evCheckHealth,1000);
        events.schedule(evPosition,4000);
    }
    void justDied(uint64_t) override {
        _justDied();
        talk(kSayDeath);
        for(auto* slag:creaturesWithEntryInRange(kSlag,100.f))despawnOrUnsummon(*slag);
    }
    void getNextPos() {
        if(self->y<-180){nx=self->x>1330?1355.f:1308.f;ny=-178;nz=52.5f;}
        else if(self->y<-145){nx=self->x>1330?1355.f:1308.f;ny=-137;nz=52.5f;}
        else if(self->y<-130){nx=self->x>1330?1343.f:1320.f;ny=-123;nz=56.7f;}
        else{pointId=kPointAnvil;nx=1327;ny=-96;nz=56.7f;}
    }
    void killedUnit(uint64_t victim) override {if(playerUnit(victim))talk(kSaySlay);}
    void justSummoned(LocalRealmNpc& s) override {
        summons.push_back(s.guid);
        if(s.entry!=kMoltenGolem)return;
        s.npcFactionOverride=self->npcFactionOverride?self->npcFactionOverride:s.npcFactionOverride;
        if(const uint64_t target=selectTarget(Select::Random))attackStart(s,target);
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint)return;
        if(id==kPointAnvil) {
            events2.schedule(evTemperHit,1000); // DoCastSelf(SPELL_TEMPER): its 1 s cast, then SpellHitTarget
            pointId=0;
            setFacing(2.19f);
            rooted=true; // SetControlled(true, UNIT_STATE_ROOT)
        } else {getNextPos();movePoint(pointId,nx,ny,nz);}
    }
    void spellHitTarget(uint64_t,uint32_t spell) override {
        if(spell!=kTemper)return;
        for(int i=0;i<2;++i) {
            float x=self->x,y=self->y,z=self->z;
            g.npcRandomPoint(self->x,self->y,self->z,5.f,x,y,z);
            summon(kMoltenGolem,x,y,z,self->orientation,kLocalSummonCorpse,0);
        }
        rooted=false;
        setReactState(2);
        holdChase(false);
    }
    void goToAnvil() {
        setReactState(0);
        talk(kSayForge);
        holdChase(true);
        getNextPos();
        movePoint(pointId,nx,ny,nz);
    }
    void updateAI(uint32_t diff) override {
        events2.update(diff);
        if(events2.execute()==evTemperHit)spellHitTarget(guid,kTemper);
        if(!updateVictim())return;
        events.update(diff);
        if(casting()||rooted)return;
        switch(events.execute()) {
            case evCheckHealth:
                if(!shatteredStompCast&&healthBelowPct(25)) {
                    shatteredStompCast=true;
                    castSpell(guid,kShatteringStomp);
                    talk(kSayStomp);
                    for(const auto id:summons)if(auto* golem=creatureUnit(id))doActionOf(*golem,kActionShatter);
                }
                events.repeat(1000);
                return;
            case evMoveToAnvil:goToAnvil();events.repeat(urand(30000,36000));return;
            case evPosition:
                if(std::sqrt(distance2(self->x,self->y,self->z,1331.9f,-106.f,56.f))>95.f)self->smartEvadeRequested=true;
                else events.repeat(4000);
                return;
            default:break;
        }
        if(pointId==0)doMeleeAttackIfReady();
    }
};

// port 28695 npc_molten_golem Northrend/Ulduar/HallsOfLightning/boss_volkhan.cpp
/// 4.1440 npc_molten_golem: Cool Down on itself; Immolation Strike at its victim every 5 s (unless the victim holds
/// it), and at 5 s all its threat on a random character. A lethal blow makes it the Brittle Golem (28681): full
/// health, non-attackable, unselectable, its auras and fight gone, stunned in place; Volkhan's shatter order then
/// casts Shatter and removes it half a second later. The heroic Blast Wave is not run.
struct PortMoltenGolem : LocalCreatureAI {
    enum : uint32_t { kCoolDown=52443, kImmolationStrike=52433, kShatter=52429, kBrittleGolem=28681,
        kActionShatter=1, evImmolationStrike=12, evChangeTarget=13, evDespawn=14 };
    using LocalCreatureAI::LocalCreatureAI;
    bool brittle() const {return self->entry==kBrittleGolem;}
    void reset() override {
        events.reset();
        events.schedule(evImmolationStrike,3000);
        events.schedule(evChangeTarget,5000);
        castSpell(guid,kCoolDown,true);
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalCreatureAI::damageTaken(attacker,damage);
        if(brittle()){damage=0;return;}
        if(damage>=self->health) {
            if(isHeroic())castSpell(guid,23113,true); // 4.1707 IsHeroic(): Blast Wave 23113 as it turns brittle
            updateEntry(kBrittleGolem);
            setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagNotSelectable|kLocalUnitFlagDisableMove,true);
            self->health=self->maxHealth;
            removeAllAuras();
            interruptNonMeleeSpells();
            self->targetGuid=0;self->threat={};
            stopMoving();
            damage=0;
        }
    }
    void doAction(int32_t action) override {
        if(!brittle()||action!=kActionShatter)return;
        if(auto* v=findNearestCreature(28587,200.f))doActionOf(*v,2); // 4.1895 volkhan->AI()->DoAction(ACTION_DESTROYED)
        castSpell(guid,kShatter,true);
        events.schedule(evDespawn,500);
    }
    void updateAI(uint32_t diff) override {
        if(brittle()) {
            events.update(diff);
            if(events.execute()==evDespawn)despawnOrUnsummon(*self);
            return;
        }
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evImmolationStrike:
                if(selectTarget(Select::MaxThreat,0,0.f,true,true,-int32_t(kImmolationStrike)))castSpell(victim(),kImmolationStrike);
                events.repeat(5000);
                break;
            case evChangeTarget:
                if(const uint64_t target=selectTarget(Select::Random,0,0.f,true)){resetAllThreat();addThreat(target,30000000);attackStart(*self,target);}
                break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// ---------------------------------------------------------------- Azjol-Nerub

// port 28684 boss_krik_thir Northrend/AzjolNerub/AzjolNerub/boss_krikthir_the_gatewatcher.cpp
/// 4.1440 boss_krik_thir: his prefight line when a character first comes into sight; engaged, his aggro line, the
/// three watchers (Narjil, Gashra, Silthik) put in combat with the zone, Mind Flay at his victim every 8-14 s (5-9 s
/// in his frenzy), Curse of Fatigue at a random character every 27-35 s; Frenzy below 25 %. His slay and death lines.
/// Not run: Swarm (52440, its periodic swarm summons) and its line, the formation respawn at his reset.
/// 4.1900 the watchers' timed sending is run: a watcher's aggro (its SmartAI's DoAction 1 at the instance's Krik'thir,
/// ACTION_MINION_ENGAGED) counts; the first one 10 s later brings his send-group line, at 60 s and 120 s a call (his line,
/// 5 s later the Sub-Boss Aggro Trigger 52343 at one watcher - here a random living watcher not yet in combat - put in
/// combat with the zone, skipped while the second engaged watcher waits on the first call), and at 180 s (heroic 200 s)
/// he takes the zone in combat himself. A watcher's death (ACTION_MINION_DIED: instance_azjol_nerub's formation check,
/// here the watcher alone) cancels the calls; while a watcher lives one is sent 5 s later and the next call 70 s on. His
/// pull ends the timers (m_Events.KillAllEvents).
struct PortKrikThir : LocalBossAI {
    enum : uint32_t { kMindFlay=52586, kCurseOfFatigue=52592, kFrenzy=28747, kNarjil=28729, kGashra=28730, kSilthik=28731 };
    enum : uint8_t { kSayAggro=0, kSaySlay=1, kSayDeath=2, kSayPrefight=4 };
    bool initTalk=false;
    static constexpr uint8_t kSaySendGroup=5;
    enum : uint8_t { tmSay=0,tmCall=1,tmSummon=2,tmPull=3 };
    struct Tm { uint32_t ms; uint8_t kind; };
    std::vector<Tm> timers; // me->m_Events (GROUP_WATCHERS for the calls and summons)
    bool minionInCombat=false,firstCall=true; uint8_t minionsEngaged=0;
    std::array<bool,3> watcherDead{};uint32_t watcherCheckMs=1000;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        scheduleHealthCheck({25},[this]{castSpell(guid,kFrenzy,true);});
        minionInCombat=false;firstCall=true;minionsEngaged=0;timers.clear();watcherDead={};
    }
    void doAction(int32_t action) override {
        if(action!=1||engaged())return; // ACTION_MINION_ENGAGED
        ++minionsEngaged;
        if(minionInCombat)return;
        minionInCombat=true;
        timers.push_back({10000,tmSay});
        timers.push_back({60000,tmCall});timers.push_back({120000,tmCall});
        timers.push_back({isHeroic()?200000u:180000u,tmPull});
    }
    void sendWatcher() { // SPELL_SUBBOSS_AGGRO_TRIGGER (one target) and its SpellHitTarget
        if(minionsEngaged==2&&firstCall)return;
        std::vector<LocalRealmNpc*> idle;
        for(const uint32_t w:{kNarjil,kGashra,kSilthik})if(auto* m=findNearestCreature(w,300.f,true);m&&!creatureEngaged(*m))idle.push_back(m);
        if(!idle.empty())g.smartSetInCombatWithZone(*idle[urand(0,uint32_t(idle.size()-1))],0.f,players());
    }
    void minionDied() { // ACTION_MINION_DIED
        std::erase_if(timers,[](const Tm& t){return t.kind==tmCall||t.kind==tmSummon;}); // CancelEventGroup(GROUP_WATCHERS)
        bool any=false;
        for(const uint32_t w:{kNarjil,kGashra,kSilthik})if(auto* m=findNearestCreature(w,100.f,true);m&&!m->dead)any=true;
        if(!any)return;
        timers.push_back({5000,tmSummon});
        timers.push_back({70000,tmCall});
    }
    void watcherTick(uint32_t diff) {
        if(engaged())return;
        if(watcherCheckMs>diff)watcherCheckMs-=diff;
        else {
            watcherCheckMs=1000;
            const uint32_t ws[3]={kNarjil,kGashra,kSilthik};
            for(int i=0;i<3;++i) {
                auto* m=findNearestCreature(ws[i],300.f,false);
                const bool dead=!m||m->dead;
                if(dead&&!watcherDead[size_t(i)]&&minionInCombat)minionDied();
                watcherDead[size_t(i)]=dead;
            }
        }
        std::vector<uint8_t> due;
        for(auto& t:timers){if(t.ms>diff)t.ms-=diff;else{t.ms=0;due.push_back(t.kind);}}
        std::erase_if(timers,[](const Tm& t){return !t.ms;});
        for(const uint8_t k:due) {
            switch(k) {
                case tmSay:talk(kSaySendGroup);break;
                case tmCall:firstCall=false;talk(kSaySendGroup);timers.push_back({5000,tmSummon});break;
                case tmSummon:sendWatcher();firstCall=false;break;
                case tmPull:setInCombatWithZone();break;
                default:break;
            }
        }
    }
    void updateAI(uint32_t diff) override {
        watcherTick(diff);
        LocalBossAI::updateAI(diff);
    }
    void moveInLineOfSight(uint64_t who) override {
        if(!playerUnit(who))return;
        if(!initTalk){initTalk=true;talk(kSayPrefight);}
    }
    /// 4.1899 GetData(his entry): Watch Him Die - Narjil, Gashra and Silthik all alive (achievement_watch_him_die).
    uint32_t getData(uint32_t data) override {
        if(data!=entry)return 0;
        for(const uint32_t w:{kNarjil,kGashra,kSilthik}){auto* m=findNearestCreature(w,300.f,false);if(!m||m->dead)return 0;}
        return 1;
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        talk(kSayAggro);
        timers.clear(); // me->m_Events.KillAllEvents
        scheduler.schedule(8000,14000,[this](LocalTaskContext& c){
            castSpell(victim(),kMindFlay);
            if(!unitHasAura(guid,kFrenzy))c.repeat(8000,14000);else c.repeat(5000,9000);
        });
        scheduleTimedEvent(27000,35000,[this]{doCastRandomTarget(kCurseOfFatigue);},27000,35000);
        for(const uint32_t watcher:{kNarjil,kGashra,kSilthik})
            if(auto* m=findNearestCreature(watcher,200.f))g.smartSetInCombatWithZone(*m,0.f,players());
    }
    void justDied(uint64_t killer) override {LocalBossAI::justDied(killer);talk(kSayDeath);}
    void killedUnit(uint64_t) override {talk(kSaySlay);}
};

// ---------------------------------------------------------------- Utgarde Keep

// port 23953 boss_keleseth Northrend/UtgardeKeep/UtgardeKeep/boss_keleseth.cpp
/// 4.1440 boss_keleseth: Shadow Bolt at his victim every 4-5 s (first after 1 s); every 15 s (first after 28 s) Frost
/// Tomb on a random character not already entombed, with his emote at it and his line; 4 s after the pull his
/// skeleton line and five Vrykul Skeletons (23970, corpse 20 s) around (156.2, 259.1, 42.9). His slay and death lines.
/// Carried by the port: Frost Tomb (42672: spell_frost_tomb_aura's first tick makes the target summon the Frost Tomb,
/// 42714) as the Frost Tomb (23965) at the character's spot, which entombs it. Not run: AttackStartCaster's 12 yd
/// caster distance (he chases into melee).
struct PortKeleseth : LocalBossAI {
    enum : uint32_t { kShadowbolt=43667, kFrostTombAura=48400, kFrostTomb=23965, kSkeleton=23970, evSkeletons=1 };
    enum : uint8_t { kSayStartCombat=1, kSaySummonSkeletons=2, kSayFrostTomb=3, kSayFrostTombEmote=4, kSayDeath=5, kSayKill=6 };
    LocalBossEventMap events2;
    using LocalBossAI::LocalBossAI;
    void reset() override {LocalBossAI::reset();events2.reset();setInstanceCriteria(7231,0,true);} // 4.1899 NOT_STARTED: bRocksAchiev = true
    void killedUnit(uint64_t victim) override {if(playerUnit(victim))talk(kSayKill);}
    void justDied(uint64_t) override {_justDied();talk(kSayDeath);}
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        talk(kSayStartCombat);
        scheduleTimedEvent(1000,0,[this]{doCastVictim(kShadowbolt);},4000,5000);
        scheduleTimedEvent(28000,0,[this]{
            if(const uint64_t target=selectTarget(Select::Random,0,0.f,true,true,-int32_t(kFrostTombAura))) {
                talk(kSayFrostTombEmote,target);
                talk(kSayFrostTomb);
                float x,y,z;if(unitPosition(target,x,y,z))summon(kFrostTomb,x,y,z,0.f,kLocalSummonManual,0);
            }
        },15000);
        events2.schedule(evSkeletons,4000);
    }
    void updateAI(uint32_t diff) override {
        events2.update(diff);
        if(events2.execute()==evSkeletons) {
            talk(kSaySummonSkeletons);
            for(int i=0;i<5;++i) {
                const float dist=float(urand(0,10000))/10000.f*4.f+3.f,angle=float(urand(0,10000))/10000.f*2.f*3.14159265f;
                summon(kSkeleton,156.2f+std::cos(angle)*dist,259.1f+std::sin(angle)*dist,42.9f,0.f,kLocalSummonCorpseTimed,20000);
            }
        }
        LocalBossAI::updateAI(diff);
    }
};

// port 23965 npc_frost_tomb Northrend/UtgardeKeep/UtgardeKeep/boss_keleseth.cpp
/// 4.1440 npc_frost_tomb (a NullCreatureAI): Frost Tomb's aura on its prisoner - the character at its spot (the
/// reference's summoner); it dies once the prisoner no longer holds the aura, its death frees the prisoner, and it
/// is removed 5 s later. 4.1899 killed by anyone but itself it ends On The Rocks (DATA_ON_THE_ROCKS_ACHIEV).
/// 4.1900 heroic: the aura's frost tick is 2000 a second (CastCustomSpell's EFFECT_1 value).
struct PortFrostTomb : LocalCreatureAI {
    enum : uint32_t { kFrostTombAura=48400, evDespawn=1 };
    uint64_t prisoner=0;bool done=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        if(prisoner)return;
        LocalRealmPlayer* best=nullptr;float bestD=2.f*2.f;
        for(auto* p:players())if(p&&!p->dead&&p->mapId==self->mapId&&p->instanceId==self->instanceId) {
            const float d=distance2(p->x,p->y,p->z,self->x,self->y,self->z);if(d<=bestD){bestD=d;best=p;}
        }
        if(best) {
            prisoner=best->guid;castSpell(prisoner,kFrostTombAura,true);
            // heroic: CastCustomSpell with EFFECT_1 2000 - the aura's frost tick is 2000 a second
            if(isHeroic())for(auto& a:g.npcPeriodic)if(a.target==prisoner&&a.spell==kFrostTombAura&&a.remaining)a.amount=2000;
        }
    }
    void justDied(uint64_t) override {
        if(!done)setInstanceCriteria(7231,0,false); // not its own KillSelf (the prisoner freed): JustDied's killer != me
        if(auto* p=playerUnit(prisoner))std::erase_if(g.npcPeriodic,[&](const auto& a){const bool gone=a.target==p->guid&&a.spell==kFrostTombAura;
            if(gone){g.npcControlEnded(a,p);g.npcAuraRemoved(a);}return gone;});
    }
    void updateAI(uint32_t diff) override {
        if(done){events.update(diff);if(events.execute()==evDespawn)despawnOrUnsummon(*self);return;}
        if(!prisoner||!unitHasAura(prisoner,kFrostTombAura)){done=true;events.schedule(evDespawn,5000);g.npcKillSelf(*self,players());}
    }
};

// port 23970 npc_vrykul_skeleton Northrend/UtgardeKeep/UtgardeKeep/boss_keleseth.cpp
/// 4.1440 npc_vrykul_skeleton: Decrepify at its victim every 15-25 s (first after 10-20 s); a lethal blow lays it down
/// instead (non-attackable, rooted, its auras and casts gone) and 12 s later Scourge Resurrection raises it - 3 s on it
/// fights again; it dies once Prince Keleseth is no longer IN_PROGRESS. 4.1707: the heroic Bone Armor runs. Its
/// feign-death display (stand state, dynamic flags) is not shown.
struct PortVrykulSkeleton : LocalCreatureAI {
    enum : uint32_t { kDecrepify=42702, kScourgeResurrection=42704, kBoneArmor=59386, kBossKeleseth=0,
        evDecrepify=1, evBoneArmor=2, evResurrect=3, evResurrect2=4 };
    bool laid=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        events.reset();events.reschedule(evDecrepify,urand(10000,20000));
        if(isHeroic())events.reschedule(evBoneArmor,urand(25000,120000)); // 4.1707 IsHeroic(): Bone Armor 59386 at 25-120 s (40-120 s), not while laid
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalCreatureAI::damageTaken(attacker,damage);
        if(damage<self->health)return;
        damage=0;
        interruptNonMeleeSpells();
        removeAllAuras();
        setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagDisableMove,true);
        stopMoving();
        laid=true;
        events.reschedule(evResurrect,12000);
    }
    void updateAI(uint32_t diff) override {
        if(self->instanceId&&bossState(kBossKeleseth)!=kLocalBossInProgress){if(!self->dead)g.npcKillSelf(*self,players());return;}
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evDecrepify:if(!laid)castSpell(victim(),kDecrepify);events.repeat(urand(15000,25000));break;
            case evBoneArmor:if(!laid)castSpell(guid,kBoneArmor);events.repeat(urand(40000,120000));break;
            case evResurrect:events.delayEvents(3500);castSpell(guid,kScourgeResurrection,true);events.reschedule(evResurrect2,3000);break;
            case evResurrect2:setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagDisableMove,false);laid=false;break;
            default:break;
        }
        if(!laid)doMeleeAttackIfReady();
    }
};

// ---------------------------------------------------------------- Drak'Tharon Keep

// port 27483 boss_dred Northrend/DraktharonKeep/boss_dred.cpp
/// 4.1440 boss_dred: Bellowing Roar at 67 % and 34 % (not while casting); Fearsome Roar every 17 s (first after
/// 10-20 s); every 18-35 s (first after 13-18 s) his claw emote and a swing at his victim, 1.5 s later Piercing Slash
/// at it. Not run: the claw combo's three immediate swings (one here: the attack timer is reset), Mangling Slash and
/// Grievous Bite (48873 / 48920: their effects and aura script are not reproduced). 4.1899 the heroic Raptor Call (59416,
/// refused: spell_dred_raptor_call) is carried: at 16 s (30 s) a random living Drakkari Scytheclaw / Gutripper within 100 yd
/// not in combat attacks his victim.
struct PortDred : LocalBossAI {
    enum : uint32_t { kBellowingRoar=22686, kFearsomeRoar=48849, kPiercingSlash=48878 };
    enum : uint8_t { kSayClawEmote=0 };
    uint32_t raptorCount=0; // 4.1899 _raptorCount: SetData(his entry) from the raptors' SmartAI death rows (Better Off Dred)
    using LocalBossAI::LocalBossAI;
    void setData(uint32_t type,uint32_t) override {if(type==entry)++raptorCount;}
    uint32_t getData(uint32_t data) override {return data==entry?raptorCount:0u;}
    void reset() override {
        LocalBossAI::reset();
        scheduleHealthCheck({67,34},[this]{doCastAOE(kBellowingRoar);},false);
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        raptorCount=0;
        scheduleTimedEvent(10000,20000,[this]{doCastAOE(kFearsomeRoar);},17000);
        if(isHeroic())scheduleTimedEvent(16000,16000,[this]{ // IsHeroic(): SPELL_RAPTOR_CALL every 30 s
            std::vector<LocalRealmNpc*> raptors;
            for(const uint32_t e:{26628u,26641u})for(auto* r:creaturesWithEntry(e))
                if(!r->dead&&!creatureEngaged(*r)&&distanceTo(r->guid)<=100.f)raptors.push_back(r);
            if(!raptors.empty()&&victim())attackStart(*raptors[urand(0,uint32_t(raptors.size()-1))],victim());
        },30000);
        scheduler.schedule(13000,18000,[this](LocalTaskContext& c){
            talk(kSayClawEmote);
            if(victim())self->attackTimer=0.f; // setAttackTimer + AttackerStateUpdate: the swing lands now
            scheduler.schedule(1500,[this](LocalTaskContext&){doCastVictim(kPiercingSlash);});
            c.repeat(18000,35000);
        });
    }
};

// ---------------------------------------------------------------- Ahn'kahet

// port 29309 boss_elder_nadox Northrend/AzjolNerub/ahnkahet/boss_elder_nadox.cpp
/// 4.1440 boss_elder_nadox: Brood Plague at his victim every 12-17 s (first after 5-8 s); every 10 s a random Swarm Egg
/// (not the last one) hatches two Ahn'kahar Swarmers (a third of the time his egg line); at 50 % a Guardian Egg
/// hatches the Ahn'kahar Guardian with his emote; below z 24 or 110 yd from home Enrage. The hatchlings join the fight
/// (his JustSummoned). Carried by the port: Summon Swarmers / Summon Swarm Guard (56119 / 56120, the egg's cast for
/// him) as the creatures at the egg. 4.1637 heroic: Brood Rage (59465, triggered) at the nearest living Ahn'kahar Swarmer within
/// 40 yd from 5 s (10 s).
struct PortElderNadox : LocalBossAI {
    enum : uint32_t { kBroodPlague=56130, kBroodRage=59465, kEnrage=26662, kSwarmer=30178, kGuardian=30176, kSwarmEgg=30172, kGuardianEgg=30173,
        evCheckHome=1, evPlague=2, evBroodRage=3, evSwarmer=4 };
    enum : uint8_t { kSayAggro=0, kSaySlay=1, kSayDeath=2, kSayEggSac=3, kEmoteHatches=4 };
    std::vector<uint64_t> swarmEggs,guardianEggs;uint64_t previousSwarmEgg=0;bool guardianSummoned=false,respectYourElders=true;
    using LocalBossAI::LocalBossAI;
    void reset() override {_reset();swarmEggs.clear();guardianEggs.clear();previousSwarmEgg=0;guardianSummoned=false;respectYourElders=true;}
    /// 4.1899 DATA_RESPECT_YOUR_ELDERS (1): no Ahn'kahar Guardian of his died (SummonedCreatureDies).
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {if(s.entry==kGuardian)respectYourElders=false;}
    uint32_t getData(uint32_t type) override {return type==1&&respectYourElders?1u:0u;}
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        talk(kSayAggro);
        events.schedule(evSwarmer,10000);
        events.schedule(evCheckHome,2000);
        events.schedule(evPlague,urand(5000,8000));
        if(isHeroic())events.schedule(evBroodRage,5000);
        for(auto* egg:creaturesWithEntryInRange(kSwarmEgg,250.f))swarmEggs.push_back(egg->guid);
        for(auto* egg:creaturesWithEntryInRange(kGuardianEgg,250.f))guardianEggs.push_back(egg->guid);
    }
    void killedUnit(uint64_t victim) override {if(playerUnit(victim))talk(kSaySlay);}
    void justDied(uint64_t) override {_justDied();talk(kSayDeath);}
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalBossAI::damageTaken(attacker,damage);
        if(!guardianSummoned&&healthBelowPctDamaged(50,damage)){summonHelpers(false);guardianSummoned=true;}
    }
    void hatch(uint64_t eggGuid,uint32_t creature,int count) {
        auto* egg=creatureUnit(eggGuid);if(!egg)return;
        for(int i=0;i<count;++i)summon(creature,egg->x,egg->y,egg->z,egg->orientation,kLocalSummonCorpseTimed,10000);
    }
    void summonHelpers(bool swarm) {
        if(swarm) {
            std::vector<uint64_t> eggs=swarmEggs;std::erase(eggs,previousSwarmEgg);
            if(eggs.empty())return;
            previousSwarmEgg=eggs[urand(0,uint32_t(eggs.size()-1))];
            hatch(previousSwarmEgg,kSwarmer,2);
            if(urand(0,99)<33)talk(kSayEggSac);
        } else {
            if(guardianEggs.empty())return;
            hatch(guardianEggs[urand(0,uint32_t(guardianEggs.size()-1))],kGuardian,1);
            talk(kEmoteHatches,guid);
            if(urand(0,99)<33)talk(kSayEggSac);
        }
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evPlague:castSpell(victim(),kBroodPlague);events.repeat(urand(12000,17000));break;
                case evBroodRage:if(auto* s=findNearestCreature(kSwarmer,40.f))castSpell(s->guid,kBroodRage,true);events.repeat(10000);break;
                case evSwarmer:summonHelpers(true);events.repeat(10000);break;
                case evCheckHome:
                    if(!unitHasAura(guid,kEnrage)&&(self->z<24.f||distanceFromHome()>110.f))castSpell(guid,kEnrage,true);
                    events.repeat(1000);
                    break;
                default:break;
            }
            if(casting())return;
        }
        doMeleeAttackIfReady();
    }
};

// port 30176 npc_ahnkahar_nerubian Northrend/AzjolNerub/ahnkahet/boss_elder_nadox.cpp
/// 4.1440 npc_ahnkahar_nerubian (the Guardian 30176 and the Swarmer 30178): its aura on itself, Sprint every 15 s
/// (first after 10 s). The Swarmer's own aura (56158) is not run.
// port 30178 npc_ahnkahar_nerubian Northrend/AzjolNerub/ahnkahet/boss_elder_nadox.cpp
struct PortAhnkaharNerubian : LocalCreatureAI {
    enum : uint32_t { kGuardian=30176, kGuardianAura=56151, kSprint=56354 };
    uint32_t sprintTimer=10000;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {if(self->entry==kGuardian)castSpell(guid,kGuardianAura,true);sprintTimer=10000;}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(sprintTimer<=diff){castSpell(guid,kSprint);sprintTimer=15000;}else sprintTimer-=diff;
        doMeleeAttackIfReady();
    }
};

// port 28546 boss_ionar Northrend/Ulduar/HallsOfLightning/boss_ionar.cpp
/// 4.1440 boss_ionar: Ball Lightning at a random character other than the top of his threat every 8-18 s (first after
/// 7-11 s); at 50 % Disperse - its hit splits him: his split line, five Sparks of Ionar (28926, 20 s) at his spot, each
/// following a random character within 100 yd; he is hidden and held for 20 s, then calls the sparks home, and 5 s
/// later they vanish and he returns, his events starting over. While split he is also non-attackable and unselectable (his
/// hidden state). 4.1900 Static Overload (52658 / 59795, refused) is carried: at 6-12 s (9-14 s) at a random character, 10 s,
/// every 2 s its trigger's nature damage within 8 yd of the character (52659 1250-1452, heroic 59796 2499-2903); at its expiry,
/// in the normal mode only (spell_ionar_static_overload's !IsHeroic()), Static Overload's 53337 2314-2688 within 8 yd (its
/// knock-back not carried).
struct PortIonar : LocalBossAI {
    enum : uint32_t { kBallLightning=52780, kDisperse=52770, kSpark=28926, kActionCallback=1, kActionSparkDespawn=2,
        evBallLightning=1, evStaticOverload=2, evCallSparks=4, evRestore=5 };
    uint64_t overloadTarget=0;uint32_t overloadMs=0,overloadTickMs=0;
    void overloadDamage(uint32_t spell,uint32_t lo,uint32_t hi) {
        auto* t=playerUnit(overloadTarget);if(!t)return;
        for(auto* p:players())if(p&&!p->dead&&p->mapId==self->mapId&&p->instanceId==self->instanceId&&distance2(p->x,p->y,p->z,t->x,t->y,t->z)<=64.f)
            g.npcAuraDamage(*self,*p,spell,8,urand(lo,hi),players(),false);
    }
    void overloadTick(uint32_t diff) {
        if(!overloadMs)return;
        auto* t=playerUnit(overloadTarget);
        if(!t||t->dead){overloadMs=0;overloadTarget=0;return;}
        if(overloadTickMs<=diff){overloadTickMs+=2000;if(isHeroic())overloadDamage(59796,2499,2903);else overloadDamage(52659,1250,1452);}
        else overloadTickMs-=diff;
        if(overloadMs>diff){overloadMs-=diff;return;}
        overloadMs=0;
        if(!isHeroic())overloadDamage(53337,2314,2688); // AURA_REMOVE_BY_EXPIRE: SPELL_STATIC_OVERLOAD_KNOCK
        overloadTarget=0;
    }
    enum : uint8_t { kSayAggro=0, kSaySplit=1, kSaySlay=2, kSayDeath=3 };
    bool split=false;
    using LocalBossAI::LocalBossAI;
    void setHidden(bool hidden) {
        setVisible(!hidden);
        setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagNotSelectable|kLocalUnitFlagDisableMove,hidden);
        if(hidden)stopMoving();
    }
    void reset() override {
        _reset();
        split=false;overloadMs=0;overloadTarget=0;
        setHidden(false);
        scheduleHealthCheck({50},[this]{castSpell(guid,kDisperse);});
    }
    void scheduleEvents() {
        events.setPhase(1);
        events.reschedule(evBallLightning,urand(7000,11000),0,1);
        events.reschedule(evStaticOverload,urand(6000,12000),0,1); // 4.1900 EVENT_STATIC_OVERLOAD
    }
    void justEngagedWith(uint64_t) override {_justEngagedWith();talk(kSayAggro);scheduleEvents();}
    void justDied(uint64_t) override {_justDied();talk(kSayDeath);}
    void killedUnit(uint64_t victim) override {if(playerUnit(victim))talk(kSaySlay);}
    uint64_t randomPlayer(float range) {
        std::vector<uint64_t> list;
        for(auto* p:players())if(p&&!p->dead&&p->mapId==self->mapId&&p->instanceId==self->instanceId&&withinDist(p->guid,range))list.push_back(p->guid);
        return list.empty()?0:list[urand(0,uint32_t(list.size()-1))];
    }
    void doSplit() {
        if(split)return;
        split=true;
        talk(kSaySplit);
        for(int i=0;i<5;++i)if(auto* spark=summon(kSpark,self->x,self->y,self->z,self->orientation,kLocalSummonTimed,20000)) {
            spark->homeX=self->x;spark->homeY=self->y;spark->homeZ=self->z;
            if(const uint64_t target=randomPlayer(100.f))moveFollowBy(*spark,target,0.f,0.f);
        }
        setHidden(true);
        events.setPhase(2);
        events.schedule(evCallSparks,20000,0,2);
    }
    void spellHit(uint64_t,uint32_t spell) override {if(spell==kDisperse)doSplit();}
    void spellHitTarget(uint64_t,uint32_t spell) override {if(spell==kDisperse)doSplit();}
    void sparksAction(int32_t action){for(const auto id:summons)if(auto* s=creatureUnit(id);s&&s->entry==kSpark)doActionOf(*s,action);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        overloadTick(diff);
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evBallLightning:
                if(const uint64_t target=selectTarget(Select::Random,1,0.f,false))castSpell(target,kBallLightning);
                events.repeat(urand(8000,18000));
                break;
            case evStaticOverload:
                if(const uint64_t target=selectTarget(Select::Random,0,0.f,true)){overloadTarget=target;overloadMs=10000;overloadTickMs=2000;}
                events.repeat(urand(9000,14000));
                break;
            case evCallSparks:sparksAction(kActionCallback);events.schedule(evRestore,5000,0,2);return;
            case evRestore:sparksAction(kActionSparkDespawn);setHidden(false);split=false;scheduleEvents();return;
            default:break;
        }
        if(!split)doMeleeAttackIfReady();
    }
};

// port 28926 npc_spark_of_ionar Northrend/Ulduar/HallsOfLightning/boss_ionar.cpp
/// 4.1440 npc_spark_of_ionar: its lightning visual and Random Lightning on itself, pacified, unselectable and
/// non-attackable, taking no damage; every 3 s it follows a random character within 100 yd; Ionar's call sends it
/// home (its fight and threat gone), his despawn order casts Spark Despawn and removes it a second later. Its run
/// speed change on the way home is not kept.
struct PortSparkOfIonar : LocalCreatureAI {
    enum : uint32_t { kSparkVisualTrigger=52667, kRandomLightning=52663, kSparkDespawn=52776, kActionCallback=1, kActionSparkDespawn=2,
        evChangeTarget=6, evDespawn=7 };
    bool returning=false,despawning=false;
    PortSparkOfIonar(Impl& owner,LocalRealmNpc& n):LocalCreatureAI(owner,n){sightAggro=false;}
    void reset() override {
        returning=false;despawning=false;
        castSpell(guid,kSparkVisualTrigger,true);
        castSpell(guid,kRandomLightning,true);
        setUnitFlag(kLocalUnitFlagPacified|kLocalUnitFlagNotSelectable|kLocalUnitFlagNonAttackable,true);
        events.reset();
        events.schedule(evChangeTarget,3000);
    }
    void damageTaken(uint64_t,uint32_t& damage) override {damage=0;}
    void doAction(int32_t action) override {
        if(action==kActionCallback) {
            events.reset();
            self->threat={};self->targetGuid=0;
            movePoint(0,self->homeX,self->homeY,self->homeZ);
            returning=true;
        } else if(action==kActionSparkDespawn) {
            stopMoving();
            removeAllAuras();
            castSpell(guid,kSparkDespawn,true);
            despawning=true;
            events.reset();
            events.schedule(evDespawn,1000);
        }
    }
    void updateAI(uint32_t diff) override {
        if(returning&&!despawning)return;
        events.update(diff);
        while(const uint32_t id=events.execute()) {
            if(id==evDespawn){despawnOrUnsummon(*self);return;}
            if(id==evChangeTarget) {
                std::vector<uint64_t> list;
                for(auto* p:players())if(p&&!p->dead&&p->mapId==self->mapId&&p->instanceId==self->instanceId&&withinDist(p->guid,100.f))list.push_back(p->guid);
                if(!list.empty())moveFollow(list[urand(0,uint32_t(list.size()-1))],0.f,0.f);
                events.repeat(3000);
            }
        }
    }
};
