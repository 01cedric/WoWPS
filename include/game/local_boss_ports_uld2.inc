// boss ports, Ulduar part 2 (map 603): Auriaya with the Sanctum Sentries and the Feral Defender, Freya with her three
// elders, the Allies of Nature, the Healthy Spores and the Nature Bombs, and Hodir. The encounter states and doors are the
// generated instance tables; the boss state of each keeper is set by its port as boss_freya / boss_hodir do.
//
// Not ported in this block: Thorim (his arena, the gauntlet and Sif), Mimiron (the three vehicles), Hodir's eight helpers
// (each is trapped in a Flash Freeze ice block that the generator refuses: 61990) and Freya's Eonar's Gift (its heal 62584
// and pheromones 62619 are refused). The keepers' EVENT_KEEPER_TELEPORTED instance data (the Yogg-Saron keeper images)
// is not set: no Yogg-Saron part is ported.

struct uld2 { // a struct: these helpers are members of LocalGameplay::Impl
static constexpr uint32_t kBossAuriaya=6,kBossFreya=7,kBossHodir=8;
static constexpr uint32_t kDataElderIronbranch=750,kDataElderStonebark=751,kDataElderBrightleaf=752;
static constexpr uint32_t kTeleport=62940; // SPELL_TELEPORT (the keepers' leave)
/// ScriptedAI::SelectTargetFromPlayerList(maxdist): a random living character of the instance within the range (and
/// past minD, in line of sight with los - CatsTargetSelector).
static LocalRealmPlayer* randomPlayer(LocalCreatureAI& ai,float minD,float maxD,bool los=false,uint64_t skip=0) {
    std::vector<LocalRealmPlayer*> list;
    const auto& m=ai.me();
    for(auto* p:ai.players()) {
        if(!p||p->dead||!p->health||p->mapId!=m.mapId||p->instanceId!=m.instanceId||p->guid==skip)continue;
        const float d2=distance2(m.x,m.y,m.z,p->x,p->y,p->z);
        if(d2<minD*minD||d2>=maxD*maxD)continue;
        if(los&&!ai.withinLOS(p->guid))continue;
        list.push_back(p);
    }
    return list.empty()?nullptr:list[ai.urand(0,uint32_t(list.size()-1))];
}
/// 4.1702 Iron Roots (Ironbranch's 62275, Freya's 62862 with SPELLVALUE_MAX_TARGETS 1 in a 10-man raid, 3 in a 25-man):
/// `targets` random characters of the instance (TARGET_UNIT_SRC_AREA_ENEMY, 50000 yd) are force-cast the root aura (62283 /
/// 62861) and its summon trigger, whose tick places Iron Roots (33088) / Strengthened Iron Roots (33168) at the character
/// as the character's own summon (65160 / 65158, TARGET_DEST_TARGET_ANY). The refused force casts are carried this way: the
/// root creature's port puts the aura on its summoner (local_boss_ports_p16m.inc PortFreyaIronRoot).
static void ironRoots(LocalCreatureAI& ai,uint32_t rootEntry,uint32_t targets) {
    std::vector<uint64_t> list;
    const auto& m=ai.me();
    for(auto* p:ai.players())if(p&&!p->dead&&p->health&&!p->ghost&&p->mapId==m.mapId&&p->instanceId==m.instanceId)list.push_back(p->guid);
    while(targets--&&!list.empty()) {
        const size_t i=ai.urand(0,uint32_t(list.size()-1));
        const uint64_t id=list[i];list.erase(list.begin()+std::ptrdiff_t(i));
        if(auto* p=ai.playerUnit(id))ai.summonByPlayer(id,rootEntry,p->x,p->y,p->z,p->orientation,kLocalSummonDead,0);
    }
}
/// Aura::SetStackAmount on a creature's own aura.
static void setStacks(LocalRealmNpc& m,uint32_t spell,uint32_t stacks) {for(auto& b:m.npcBuffs)if(b.spellId==spell)b.stacks=stacks;}
/// Aura::ModStackAmount(-n) on a creature: the aura gone with its last stack. Returns the stacks left.
static uint32_t dropStacks(Impl& g,LocalRealmNpc& m,uint32_t spell,uint32_t n) {
    for(auto& b:m.npcBuffs)if(b.spellId==spell&&(b.remainingMs||b.indefinite)) {
        if(b.stacks>n){b.stacks-=n;return b.stacks;}
        g.npcEraseBuffs(m,[&](const LocalNpcBuff& x){return x.spellId==spell;});
        return 0;
    }
    return 0;
}
};

// ---------------------------------------------------------------- 4.1550 Ulduar: Auriaya

// port 33515 boss_auriaya Northrend/Ulduar/Ulduar/boss_auriaya.cpp
/// 4.1550 boss_auriaya (BossAI, BOSS_AURIAYA). Engaged: her aggro line, Terrifying Screech (64386, with its emote) at 35 s
/// (35 s), Guardian Swarm (64396) at her victim at 70 s (40 s), the Feral Defender at 60 s (its emote, Activate Feral
/// Defender 64449 on herself) and Enrage (47008, with her berserk line) at 10 min. Slay line one time in three. A sentry's
/// death clears Crazy Cat Lady, the defender's death sets Nine Lives. Reset and death: the Feral Defenders despawn; death: her
/// formation (the Sanctum Sentries) despawns and her death emote. Evade: the sentries despawn on evade (they respawn).
/// Deviations: Sonic Screech (64422, a split-damage special case) and Sentinel Blast (64389, with its 5 s DelayEvents) are
/// refused by the generator and not run. The 3 s interrupt immunity at the defender's summon (ApplySpellImmune IMMUNITY_EFFECT
/// SPELL_EFFECT_INTERRUPT_CAST) has no counterpart. The formation is the Sanctum Sentries within 100 yd; the defenders she
/// despawns are those within 200 yd (64449 summons them through its trigger, not through her summon list).
struct PortAuriaya : LocalBossAI {
    enum : uint32_t { kTerrifyingScreech=64386, kGuardianSwarm=64396, kEnrage=47008, kActivateFeralDefender=64449,
                      kFeralDefender=34035, kSanctumSentry=34014 };
    enum : uint32_t { kEventSummonDefender=1, kEventTerrifyingScreech=2, kEventGuardianSwarm=4, kEventEnrage=7 };
    enum : int32_t { kActionFeralDeath=2, kActionSentryDeath=5 };
    enum : uint8_t { kSayAggro=0, kSaySlay=1, kSayBerserk=2, kEmoteDeath=3, kEmoteFear=4, kEmoteDefender=5 };
    bool feralDied=false,nineLives=false;
    using LocalBossAI::LocalBossAI;
    void despawnDefenders(){for(auto* c:creaturesWithEntryInRange(kFeralDefender,200.f))if(c)despawnOrUnsummon(*c);}
    void despawnFormation(){for(auto* c:creaturesWithEntryInRange(kSanctumSentry,100.f))if(c&&!c->dead)despawnOrUnsummon(*c);}
    void reset() override {feralDied=false;nineLives=false;despawnDefenders();LocalBossAI::reset();}
    void enterEvadeMode() override {despawnFormation();LocalBossAI::enterEvadeMode();}
    uint32_t getData(uint32_t id) override {return id==10?(!feralDied?1u:0u):id==11?(nineLives?1u:0u):0u;} // DATA_CRAZY_CAT, DATA_NINE_LIVES
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        talk(kSayAggro);
        events.schedule(kEventTerrifyingScreech,35000);
        events.schedule(kEventGuardianSwarm,70000);
        events.schedule(kEventSummonDefender,60000);
        events.schedule(kEventEnrage,10*60*1000); // ScheduleEnrageTimer
    }
    void killedUnit(uint64_t victim) override {if(playerUnit(victim)&&!urand(0,2))talk(kSaySlay);}
    void justDied(uint64_t killer) override {despawnDefenders();despawnFormation();LocalBossAI::justDied(killer);talk(kEmoteDeath);}
    void doAction(int32_t action) override {if(action==kActionFeralDeath)nineLives=true;else if(action==kActionSentryDeath)feralDied=true;}
    void executeEvent(uint32_t id) override {
        switch(id) {
            case kEventSummonDefender: talk(kEmoteDefender);doCastSelf(kActivateFeralDefender,true);break;
            case kEventTerrifyingScreech: talk(kEmoteFear);doCastSelf(kTerrifyingScreech);events.repeat(35000);break;
            case kEventGuardianSwarm: doCastVictim(kGuardianSwarm);events.repeat(40000);break;
            case kEventEnrage: talk(kSayBerserk);doCastSelf(kEnrage,true);break;
            default: break;
        }
    }
};

// port 34014 npc_auriaya_sanctum_sentry Northrend/Ulduar/Ulduar/boss_auriaya.cpp
/// 4.1550 npc_auriaya_sanctum_sentry (ScriptedAI). Engaged: Auriaya in combat with the zone, Savage Pounce (64666) at 5 s -
/// only at a victim 8-25 yd away in sight, else retried every 200 ms, 5 s after a pounce - and Rip Flesh (64375) at its victim
/// at 10 s (10 s). Death: Auriaya's ACTION_SENTRY_DEATH.
/// Deviations: Strength of the Pack (64369, its Reset cast on itself) is refused by the generator for this port and not cast.
struct PortSanctumSentry : LocalCreatureAI {
    enum : uint32_t { kSavagePounce=64666, kRipFlesh=64375 };
    enum : uint32_t { kEventSavagePounce=8, kEventRipFlesh=9 };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {events.reset();}
    void justDied(uint64_t) override {if(auto* a=instanceCreature(uld2::kBossAuriaya))doActionOf(*a,PortAuriaya::kActionSentryDeath);}
    void justEngagedWith(uint64_t) override {
        if(auto* a=instanceCreature(uld2::kBossAuriaya);a&&!a->dead)g.smartSetInCombatWithZone(*a,0.f,players());
        events.schedule(kEventSavagePounce,5000);
        events.schedule(kEventRipFlesh,10000);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case kEventSavagePounce: {
                const uint64_t v=me().targetGuid;
                float x,y,z;
                if(v&&unitPosition(v,x,y,z)) {
                    const float d=std::sqrt(distance2(me().x,me().y,me().z,x,y,z));
                    if(d>=8.f&&d<25.f&&withinLOS(v)){castSpell(v,kSavagePounce);events.repeat(5000);break;}
                }
                events.repeat(200);
                break;
            }
            case kEventRipFlesh: doCastVictim(kRipFlesh);events.repeat(10000);break;
            default: break;
        }
        doMeleeAttackIfReady();
    }
};

// port 34035 npc_auriaya_feral_defender Northrend/Ulduar/Ulduar/boss_auriaya.cpp
/// 4.1550 npc_auriaya_feral_defender (ScriptedAI). Reset: Shadow Paws (64479) and eight stacks of Feral Essence (64455).
/// Engaged: Feral Rush (64496, then Feral Rush 64489 on itself - spell_auriaya_feral_rush) at a random character 10-11 yd away
/// in sight at 3 s (5 s, else 1 s) and Feral Pounce (64478) at its victim 5-45 yd away at 6 s (5 s, else 1 s). A lethal hit
/// with Feral Essence left: no damage, and once: passive, not selectable, Permanent Feign Death (58951), Feral Essence Removal
/// (64456: one essence stack off - spell_auriaya_feral_essence_removal), Summon Essence (64457), Clear All Debuffs (34098),
/// the threat reset, the rush cancelled; 30 s later Drowned State (64462) for 3 s, 2 s after that it stands up: Full Heal
/// (64460), selectable, aggressive, attacks a random character, the rush 1 s later. Death: Summon Essence and Auriaya's
/// ACTION_FERAL_DEATH. ACTION_DESPAWN_ADDS: its summons despawn.
/// Deviations: Reduce Crit Chance (64481) and Random Aggro (61906, its threat hops) are refused by the generator and not
/// cast. The hover while drowned is not shown. The feign death runs on its own timers: the runtime's UpdateVictim would
/// evade a passive creature with no target, so the respawn steps are counted before the victim check.
struct PortFeralDefender : LocalCreatureAI {
    enum : uint32_t { kFeralEssence=64455, kFeralEssenceRemoval=64456, kSummonEssence=64457, kFeralPounce=64478,
                      kFeralRush=64496, kFeralRush2=64489, kShadowPaws=64479, kFeignDeath=58951, kClearAllDebuffs=34098,
                      kDrownedState=64462, kFullHeal=64460 };
    enum : uint32_t { kEventFeralRush=10, kEventFeralPounce=11 };
    enum : int32_t { kActionDespawnAdds=3 };
    uint32_t feignMs=0; // time since the feign death, 0 when standing
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        events.reset();feignMs=0;
        doCastSelf(kShadowPaws,true);
        addAura(kFeralEssence,guid);uld2::setStacks(me(),kFeralEssence,8); // SetAuraStack(SPELL_FERAL_ESSENCE, me, 8)
    }
    void justEngagedWith(uint64_t) override {events.schedule(kEventFeralRush,3000);events.schedule(kEventFeralPounce,6000);}
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalCreatureAI::damageTaken(attacker,damage);
        if(damage<me().health||!g.npcBuffPresent(me(),kFeralEssence))return;
        damage=0;
        if(g.npcBuffPresent(me(),kFeignDeath))return;
        setReactState(0); // REACT_PASSIVE, AttackStop
        setUnitFlag(kLocalUnitFlagNotSelectable,true);
        doCastSelf(kFeignDeath,true);
        doCastSelf(kFeralEssenceRemoval,true);
        uld2::dropStacks(g,me(),kFeralEssence,1); // spell_auriaya_feral_essence_removal: ModStackAmount(-1)
        doCastSelf(kSummonEssence,true);
        doCastSelf(kClearAllDebuffs,true);
        resetAllThreat();
        events.cancel(kEventFeralRush);
        feignMs=1;
    }
    void justDied(uint64_t) override {
        doCastSelf(kSummonEssence,true);
        if(auto* a=instanceCreature(uld2::kBossAuriaya))doActionOf(*a,PortAuriaya::kActionFeralDeath);
    }
    void doAction(int32_t) override {}
    /// EVENT_RESPAWN_DEFENDER (30 s), _2 (3 s later), _3 (5 s after the first).
    bool updateFeign(uint32_t diff) {
        if(!feignMs)return false;
        const uint32_t before=feignMs;feignMs+=diff;
        if(before<30000&&feignMs>=30000)doCastSelf(kDrownedState,true);
        if(before<33000&&feignMs>=33000)removeAurasDueToSpell(kDrownedState);
        if(feignMs>=35000) {
            feignMs=0;
            removeAurasDueToSpell(kFeignDeath);
            doCastSelf(kFullHeal,true);
            setUnitFlag(kLocalUnitFlagNotSelectable,false);
            setReactState(2); // REACT_AGGRESSIVE
            if(auto* t=uld2::randomPlayer(*this,0.f,200.f))attackStart(me(),t->guid);
            events.schedule(kEventFeralRush,1000);
            return false;
        }
        return true;
    }
    void updateAI(uint32_t diff) override {
        if(updateFeign(diff))return;
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case kEventFeralRush:
                if(auto* t=uld2::randomPlayer(*this,10.f,11.f,true,me().targetGuid)) { // SelectTarget(Random, 1, CatsTargetSelector(10, 11))
                    if(castSpell(t->guid,kFeralRush,true))doCastSelf(kFeralRush2,true);
                    events.repeat(5000);break;
                }
                events.repeat(1000);
                break;
            case kEventFeralPounce: {
                const uint64_t v=me().targetGuid;float x,y,z;
                if(v&&unitPosition(v,x,y,z)) {
                    const float dx=me().x-x,dy=me().y-y,d=std::sqrt(dx*dx+dy*dy);
                    if(d>5.f&&d<=45.f){doCastVictim(kFeralPounce);events.repeat(5000);break;}
                }
                events.repeat(1000);
                break;
            }
            default: break;
        }
        doMeleeAttackIfReady();
    }
};

// ---------------------------------------------------------------- 4.1550 Ulduar: Freya

// port 32906 boss_freya Northrend/Ulduar/Ulduar/boss_freya.cpp
/// 4.1550 boss_freya (BossAI, BOSS_FREYA). Engaged: in combat with the zone, Touch of Eonar (62528), 150 stacks of Attuned to
/// Nature (62519); the Allies of Nature at 10 s (every minute, six waves in a random order of the trio, the Ancient
/// Conservator and ten Detonating Lashers, each with its line and emote; a wave all dead brings the next 5 s later), Sunbeam
/// (62623) at a random target at 17 s (15-20 s) and Berserk (47008, with its line) at 10 min. Each elder alive at the pull:
/// full health, not selectable, passive, in combat, its banish state (62720 / 62718 / 61014) and its ability on Freya -
/// Stonebark: Ground Tremor (62437, with its emote) at 35 s (25-35 s); Brightleaf: Unstable Sun Beam (62450) at 60 s
/// (38-48 s); with elders her line with elders, she stands 5 s, then the elders cast Drained of Power (62467). After the six
/// waves (or Attuned to Nature gone) Nature Bombs every 18 s: Nature Bomb flight (64648) at three or four characters within
/// 70 yd, a Nature Bomb (34129) at each. The add deaths take Attuned to Nature stacks (25 / 10 / 2); the last stack gone moves
/// her to the bombs. A lethal hit: no damage, once: her death line, passive, not attackable, friendly, auras and events gone,
/// summons and elders despawned, the chest for the elders that were alive (62950 / 62953 / 62955 / 62957), the credit (65074),
/// DONE; 14 s later Teleport (62940) and she despawns. Out of her area (x < 2135) she evades. Slay line one time in three.
/// 4.1702 Lifebinder's Gift at 30 s (45 s, with its emote: Eonar's Gift 33228 at a random point within 35 yd, the refused
/// missile 62572 carried as the summon) and, with Ironbranch alive, Iron Roots at 20 s (45-55 s, with its emote: one character,
/// three in a 25-man raid, the refused 62862 carried by uld2::ironRoots).
/// Deviations: the elders' essence channels (62483-62485), Stonebark's Essence (62386) and Full
/// Heal (43978) are refused - the elders' health is set to full directly. The waves are summoned by the port around her
/// (12-20 yd): Summon Wave 3 (62686) is refused, and the ported summons need her setId at birth; Summon Wave 1 / 10 are not
/// cast. The add deaths reduce Attuned to Nature here (spell_freya_attuned_to_nature_dose_reduction's work) instead of the
/// dose spells. The trio does not revive (Creature::setDeathState JustRespawned has no counterpart): each trio death counts,
/// the wave ends 11 s after the third. The chest is the 10-man one. The waypoint dummies (63292-63295) at the channel
/// stalker are not cast (no waypoint motion for her). Lumberjacked and the achievements' criteria are counted, not sent.
struct PortFreya : LocalBossAI {
    enum : uint32_t { kTouchOfEonar=62528, kAttunedToNature=62519, kSunbeam=62623, kNatureBombFlight=64648, kBerserk=47008,
                      kGroundTremorFreya=62437, kUnstableSunBeamFreya=62450, kDrainedOfPower=62467,
                      kGreenBanishLarge=62720, kWhiteBanishLarge=62718, kPurpleBanish=61014, kCredit=65074,
                      kNatureBomb=34129, kStormLasher=32919, kWaterSpirit=33202, kSnaplasher=32916, kConservator=33203,
                      kDetonatingLasher=32918 };
    static constexpr uint32_t kChest[2][4]={{62957,62955,62953,62950},{62958,62956,62954,62952}}; // 10-man / 25-man (4.1707), by the number of elders alive
    enum : uint32_t { kEventAdds=1, kEventLifebinder=2, kEventNatureBomb=3, kEventSunbeam=4, kEventBerserk=5, kEventGroundTremor=6,
                      kEventIronRoot=7, kEventUnstableSunBeam=8, kEventTrioWaveEnd=9 };
    enum : uint32_t { kEonarsGift=33228, kStrengthenedIronRoots=33168 }; // 4.1702
    enum : uint8_t { kPhaseAdds=1, kPhaseFinal=2 };
    enum : int32_t { kActionRemove10=10, kActionRemove25=25, kActionRemove2=2, kActionTrioDown=1, kActionAttunedRemoved=3,
                     kActionTrioDownCurrent=5, kActionLumberjacked=-1, kActionAddDied=-2 };
    enum : uint8_t { kSayAggro=0, kSayAggroWithElder=1, kSaySlay=2, kSayDeath=3, kSayBerserk=4, kSaySummonConservator=5,
                     kSaySummonTrio=6, kSaySummonLashers=7, kEmoteLifebindersGift=8, kEmoteAllies=9, kEmoteGroundTremor=10,
                     kEmoteIronRoots=11 };
    uint8_t trioDown=0,spawnedAmount=0,setPermutation=0,lumberjacked=0,deforestation=0,aliveAdds=0,currentSetId=0,
            currentTrioDown=0,trioWaveEndSetId=0;
    bool backToNature=true,defeated=false;
    uint64_t elders[3]{};
    using LocalBossAI::LocalBossAI;
    void reset() override {
        if(defeated)return;
        LocalBossAI::reset();
        setCombatMovement(true);
        for(auto& e:elders){if(auto* m=creatureUnit(e);m&&!m->dead)enterEvadeModeOf(*m);e=0;}
        lumberjacked=spawnedAmount=trioDown=setPermutation=deforestation=aliveAdds=currentSetId=currentTrioDown=trioWaveEndSetId=0;
        backToNature=true;
    }
    void enterEvadeMode() override {if(!defeated)LocalBossAI::enterEvadeMode();}
    void killedUnit(uint64_t victim) override {if(playerUnit(victim)&&!urand(0,2))talk(kSaySlay);}
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalBossAI::damageTaken(attacker,damage);
        if(damage<me().health)return;
        damage=0;
        if(defeated)return;
        defeated=true;
        talk(kSayDeath);
        setReactState(0);setUnitFlag(kLocalUnitFlagNonAttackable,true);setFaction(35); // FACTION_FRIENDLY
        removeAllAuras();resetAllThreat();
        events.reset();despawnSummons();
        uint8_t count=0;
        for(auto& e:elders){if(!e)continue;if(auto* m=creatureUnit(e))despawnOrUnsummon(*m);++count;}
        doCastSelf(kChest[is25ManRaid()?1:0][count],true); // 4.1707 summonChestSpell[Is25ManRaid() ? 1 : 0]
        doCastSelf(kCredit,true);
        setBossState(uld2::kBossFreya,kLocalBossDone);
        scheduler.schedule(14000,[this](LocalTaskContext&){doCastSelf(uld2::kTeleport);despawnOrUnsummon(me());});
    }
    void spawnWave() {
        ++currentSetId;currentTrioDown=0;
        talk(kEmoteAllies);
        if(spawnedAmount%3==0)setPermutation=uint8_t(urand(0,5));
        static constexpr uint8_t perm[6][3]={{0,1,2},{0,2,1},{1,0,2},{1,2,0},{2,0,1},{2,1,0}}; // GROUP_TRIO, _CONSERVATOR, _LASHERS
        const auto at=[this](uint32_t e) {
            const float a=float(urand(0,628))/100.f,d=12.f+float(urand(0,800))/100.f;
            summon(e,me().x+d*std::cos(a),me().y+d*std::sin(a),me().z,a,kLocalSummonCorpseTimed,10000);
        };
        switch(perm[setPermutation][spawnedAmount%3]) {
            case 0: talk(kSaySummonTrio);for(const uint32_t e:{kWaterSpirit,kStormLasher,kSnaplasher})at(e);aliveAdds=0;trioDown=0;break;
            case 1: talk(kSaySummonConservator);at(kConservator);aliveAdds=1;break;
            default: talk(kSaySummonLashers);for(uint8_t i=0;i<10;++i)at(kDetonatingLasher);aliveAdds=10;break;
        }
    }
    void toFinalPhase(){events.schedule(kEventNatureBomb,5000);events.setPhase(kPhaseFinal);}
    void doAction(int32_t action) override {
        switch(action) {
            case kActionAddDied: if(aliveAdds&&--aliveAdds==0)events.reschedule(kEventAdds,5000,0,kPhaseAdds);return;
            case kActionLumberjacked: // 4.1895 the first elder starts Lumberjacked, the third credits it instance-wide
                ++lumberjacked;
                if(lumberjacked==1)startTimedAchievement(21686);
                else if(lumberjacked==3)doUpdateAchievementCriteria(28,65296); // DoUpdateAchievementCriteria(BE_SPELL_TARGET, 65296)
                return;
            case kActionTrioDown: if(++trioDown>=3)events.reschedule(kEventTrioWaveEnd,11000);return;
            case kActionTrioDownCurrent: if(++currentTrioDown>=3)trioWaveEndSetId=currentSetId;return;
            case kActionAttunedRemoved: toFinalPhase();return;
            case kActionRemove10: ++deforestation;break;
            default: break;
        }
        if(g.npcAuraCount(me(),kAttunedToNature)<25)backToNature=false;
    }
    uint32_t getData(uint32_t id) override {
        if(id==1){uint32_t c=0;for(const auto e:elders)if(e)++c;return c;} // DATA_GET_ELDER_COUNT
        if(id==2)return backToNature?1:0;                                      // DATA_BACK_TO_NATURE
        if(id==3)return trioDown;                                               // DATA_TRIO_DOWN
        if(id==7)return currentSetId;                                           // DATA_CURRENT_SET_ID
        return 0;
    }
    void justEngagedWith(uint64_t) override {
        setInCombatWithZone();
        doCastSelf(kTouchOfEonar,true);
        addAura(kAttunedToNature,guid);uld2::setStacks(me(),kAttunedToNature,150);
        events.setPhase(kPhaseAdds);
        events.schedule(kEventAdds,10000,0,kPhaseAdds);
        events.schedule(kEventLifebinder,30000); // 4.1702
        events.schedule(kEventSunbeam,17000);
        events.schedule(kEventBerserk,10*60*1000);
        if(bossState(uld2::kBossFreya)!=kLocalBossDone)setBossState(uld2::kBossFreya,kLocalBossInProgress);
        const uint32_t data[3]={uld2::kDataElderStonebark,uld2::kDataElderIronbranch,uld2::kDataElderBrightleaf};
        for(uint8_t i=0;i<3;++i)if(auto* e=instanceCreature(data[i]);e&&!e->dead)elders[i]=e->guid;
        if(elders[0])events.schedule(kEventGroundTremor,35000);
        if(elders[1])events.schedule(kEventIronRoot,20000); // 4.1702
        if(elders[2])events.schedule(kEventUnstableSunBeam,60000);
        if(!elders[0]&&!elders[1]&&!elders[2]){talk(kSayAggro);return;}
        talk(kSayAggroWithElder);
        const uint32_t banish[3]={kGreenBanishLarge,kWhiteBanishLarge,kPurpleBanish};
        for(uint8_t i=0;i<3;++i) {
            auto* e=creatureUnit(elders[i]);if(!e)continue;
            e->health=e->maxHealth; // SPELL_FULL_HEAL (43978, refused)
            g.npcSetUnitFlags(*e,kLocalUnitFlagNotSelectable,true);
            e->npcReactState=0; // REACT_PASSIVE
            g.smartSetInCombatWithZone(*e,0.f,players());
            castSpellBy(*e,e->guid,banish[i],true);
        }
        setCombatMovement(false);stopMoving();
        scheduler.schedule(5000,[this](LocalTaskContext&){
            setCombatMovement(true);
            for(const auto id:elders)if(auto* e=creatureUnit(id);e&&!e->dead)castSpellBy(*e,e->guid,kDrainedOfPower);
        });
    }
    void updateAI(uint32_t diff) override {
        scheduler.update(diff);
        if(defeated)return;
        if(!updateVictim())return;
        if(me().x<2135.f){enterEvadeModeOf(me());return;} // CheckEvadeIfOutOfCombatArea
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case kEventAdds:
                if(spawnedAmount<6)spawnWave();
                else if(g.npcBuffPresent(me(),kAttunedToNature)){removeAurasDueToSpell(kAttunedToNature);toFinalPhase();break;}
                ++spawnedAmount;
                events.repeat(60000);
                break;
            case kEventSunbeam:
                if(const uint64_t t=selectTarget(Select::Random))castSpell(t,kSunbeam);
                events.repeat(urand(15000,20000));
                break;
            case kEventTrioWaveEnd:
                deforestation=0;
                if(trioWaveEndSetId==currentSetId)events.reschedule(kEventAdds,5000,0,kPhaseAdds);
                break;
            case kEventNatureBomb: {
                uint32_t left=is25ManRaid()?urand(7,10):urand(3,4); // 4.1707 Is25ManRaid() ? urand(7, 10) : urand(3, 4)
                for(auto* p:players()) {
                    if(!p||p->dead||!p->health||p->mapId!=me().mapId||p->instanceId!=me().instanceId)continue;
                    if(distance2(me().x,me().y,me().z,p->x,p->y,p->z)>70.f*70.f)continue;
                    castSpell(p->guid,kNatureBombFlight,true);
                    summon(kNatureBomb,p->x,p->y,p->z,0.f,kLocalSummonManual,0); // SpellHitTarget(SPELL_NATURE_BOMB_FLIGHT)
                    if(!--left)break;
                }
                events.repeat(18000);
                break;
            }
            case kEventBerserk: talk(kSayBerserk);doCastSelf(kBerserk,true);break;
            case kEventGroundTremor: talk(kEmoteGroundTremor);doCastSelf(kGroundTremorFreya);events.repeat(urand(25000,35000));break;
            case kEventUnstableSunBeam: doCastAOE(kUnstableSunBeamFreya,true);events.repeat(urand(38000,48000));break;
            case kEventIronRoot: // 4.1702 Iron Roots 62862 (carried: uld2::ironRoots)
                talk(kEmoteIronRoots);
                uld2::ironRoots(*this,kStrengthenedIronRoots,is25ManRaid()?3:1);
                events.repeat(urand(45000,55000));
                break;
            case kEventLifebinder: { // 4.1702 Lifebinder's Gift Trigger Missile 62572 -> Lifebinder's Gift Summon 62568
                // (TARGET_DEST_CASTER_RANDOM 35 yd): Eonar's Gift at a random point within 35 yd of her, on the ground.
                talk(kEmoteLifebindersGift);
                const float a=float(urand(0,628))/100.f,d=float(urand(0,3500))/100.f;
                const float x=me().x+d*std::cos(a),y=me().y+d*std::sin(a);
                summon(kEonarsGift,x,y,g.groundZ(me().mapId,x,y,me().z),a,kLocalSummonManual,0);
                events.repeat(45000);
                break;
            }
            default: break;
        }
        doMeleeAttackIfReady();
    }
};

/// The three elders' shared parts (boss_freya_elder_*): Reset - selectable and aggressive; slay line one time in two; death
/// (not by its own entry) - its death line and Freya's ACTION_LUMBERJACKED. A non-selectable elder (Freya's pull) starts no
/// events.
struct PortFreyaElder : LocalCreatureAI {
    enum : uint8_t { kSayAggro=0, kSaySlay=1, kSayDeath=2 };
    using LocalCreatureAI::LocalCreatureAI;
    void resetElder() {
        events.reset();
        setUnitFlag(kLocalUnitFlagNotSelectable,false);
        setReactState(2); // REACT_AGGRESSIVE
    }
    void killedUnit(uint64_t) override {if(!urand(0,1))talk(kSaySlay);}
    void justDied(uint64_t killer) override {
        if(auto* k=creatureUnit(killer);k&&k->entry==entry)return;
        talk(kSayDeath);
        if(auto* f=instanceCreature(uld2::kBossFreya))doActionOf(*f,PortFreya::kActionLumberjacked);
    }
    bool pulledByFreya(){return g.npcUnitFlags(me())&kLocalUnitFlagNotSelectable;}
};

// port 32914 boss_freya_elder_stonebark Northrend/Ulduar/Ulduar/boss_freya.cpp
/// 4.1550 boss_freya_elder_stonebark. Engaged on his own: his aggro line, Ground Tremor (62325) at 5 s (20 s, not while
/// Fists of Stone is on).
/// Deviations: Fists of Stone (62344) and Petrified Bark (62337, with its 60 / 120 melee-absorbing charges) are refused by the
/// generator and not run.
struct PortElderStonebark : PortFreyaElder {
    enum : uint32_t { kGroundTremor=62325, kEventGroundTremor=11 };
    using PortFreyaElder::PortFreyaElder;
    void reset() override {resetElder();}
    void justEngagedWith(uint64_t) override {if(pulledByFreya())return;events.schedule(kEventGroundTremor,5000);talk(kSayAggro);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        if(events.execute()==kEventGroundTremor){doCastSelf(kGroundTremor);events.repeat(20000);}
        doMeleeAttackIfReady();
    }
};

// port 32915 boss_freya_elder_brightleaf Northrend/Ulduar/Ulduar/boss_freya.cpp
/// 4.1550 boss_freya_elder_brightleaf. Engaged on her own: her aggro line; Brightleaf Flux (62239, 1-10 stacks) at 10 s
/// (10 s); Solar Flare (62240) with the flux on her at 5 s (15 s), the flux then removed; Unstable Sun Beam at 8 s (20 s): two
/// Unstable Sun Beams (33050) at her and 8 yd off with Unstable Sun Beam (62211) and Photosynthesis (62209), each casting
/// Unstable Energy (62217) 15 s later and despawning. Reset: her beams despawn.
/// Deviations: Solar Flare's target count (SPELLVALUE_MAX_TARGETS = the flux stacks) is not passed - the spell's own count.
struct PortElderBrightleaf : PortFreyaElder {
    enum : uint32_t { kBrightleafFlux=62239, kSolarFlare=62240, kUnstableSunBeamAura=62211, kPhotosynthesis=62209,
                      kUnstableSunDamage=62217, kUnstableSun=33050 };
    enum : uint32_t { kEventFlux=20, kEventSolarFlare=21, kEventUnstableSunBeam=22, kEventDespawnSunBeam=23 };
    std::vector<uint64_t> beams;
    using PortFreyaElder::PortFreyaElder;
    void despawnBeams(){for(const auto b:beams)if(auto* m=creatureUnit(b))despawnOrUnsummon(*m);beams.clear();}
    void reset() override {resetElder();despawnBeams();}
    void justEngagedWith(uint64_t) override {
        if(pulledByFreya())return;
        events.schedule(kEventFlux,10000);events.schedule(kEventSolarFlare,5000);events.schedule(kEventUnstableSunBeam,8000);
        talk(kSayAggro);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case kEventFlux:
                addAura(kBrightleafFlux,guid);uld2::setStacks(me(),kBrightleafFlux,urand(1,10));
                events.repeat(10000);
                break;
            case kEventSolarFlare:
                if(g.npcBuffPresent(me(),kBrightleafFlux)){doCastSelf(kSolarFlare);removeAurasDueToSpell(kBrightleafFlux);}
                events.repeat(15000);
                break;
            case kEventUnstableSunBeam:
                events.schedule(kEventDespawnSunBeam,15000);
                for(const float off:{0.f,8.f})
                    if(auto* b=summon(kUnstableSun,me().x+off,me().y+off,me().z,0.f,kLocalSummonManual,0)) {
                        castSpellBy(*b,b->guid,kUnstableSunBeamAura,true);
                        castSpellBy(*b,b->guid,kPhotosynthesis,true);
                        beams.push_back(b->guid);
                    }
                events.repeat(20000);
                break;
            case kEventDespawnSunBeam:
                for(const auto id:beams)if(auto* b=creatureUnit(id))castSpellBy(*b,b->guid,kUnstableSunDamage);
                despawnBeams();
                break;
            default: break;
        }
        doMeleeAttackIfReady();
    }
};

// port 32913 boss_freya_elder_ironbranch Northrend/Ulduar/Ulduar/boss_freya.cpp
/// 4.1550 boss_freya_elder_ironbranch. Engaged on his own: his aggro line; Impale (62310) at his victim at 10 s (17 s) and
/// Thorn Swarm (62285) at a random target at 3 s (14 s).
/// 4.1702 Iron Roots at 15 s (20 s) at one random character (the refused 62275 carried by uld2::ironRoots).
/// Deviation: Thorn Swarm is cast at the target, not at its position.
struct PortElderIronbranch : PortFreyaElder {
    enum : uint32_t { kImpale=62310, kThornSwarm=62285, kEventImpale=30, kEventIronRoot=31, kEventThornSwarm=32, kIronRoots=33088 };
    using PortFreyaElder::PortFreyaElder;
    void reset() override {resetElder();}
    void justEngagedWith(uint64_t) override {
        if(pulledByFreya())return;
        events.schedule(kEventImpale,10000);events.schedule(kEventIronRoot,15000);events.schedule(kEventThornSwarm,3000);
        talk(kSayAggro);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case kEventImpale: doCastVictim(kImpale);events.repeat(17000);break;
            case kEventIronRoot: uld2::ironRoots(*this,kIronRoots,1);events.repeat(20000);break; // 4.1702 Iron Roots 62275 (carried)
            case kEventThornSwarm: if(const uint64_t t=selectTarget(Select::Random))castSpell(t,kThornSwarm);events.repeat(14000);break;
            default: break;
        }
        doMeleeAttackIfReady();
    }
};

// port 33203 boss_freya_summons Northrend/Ulduar/Ulduar/boss_freya.cpp
// port 33202 boss_freya_summons Northrend/Ulduar/Ulduar/boss_freya.cpp
// port 32919 boss_freya_summons Northrend/Ulduar/Ulduar/boss_freya.cpp
// port 32916 boss_freya_summons Northrend/Ulduar/Ulduar/boss_freya.cpp
// port 32918 boss_freya_summons Northrend/Ulduar/Ulduar/boss_freya.cpp
/// 4.1550 boss_freya_summons (the Allies of Nature). Born: Freya's current set id. Reset: a Detonating Lasher stays passive,
/// its submerge visual (28819) gone after 4 s, aggressive and on a random character within 70 yd after 5 s; the others attack
/// a random character within 70 yd. Engaged: the Ancient Conservator summons Healthy Spores (62566); the Ancient Water Spirit
/// Tidal Wave at 12 s (12 s: its aura 62655, the damage 62654 3 s later); the Storm Lasher Lightning Lash (62648) at a random
/// target at 10 s (10 s) and Stormbolt (62649) at its victim at 6 s (6 s); the Detonating Lasher Flame Lash (62608) at its
/// victim at 10 s (10 s), then a new random character within 80 yd, else it reports itself dead to Freya and despawns; the
/// Snaplasher Hardened Bark (62664). Death: Attuned to Nature off Freya by 25 (the conservator), 10 (the trio) or 2 (a
/// lasher) stacks; a trio member counts towards the trio's end, the others to the current wave's end; a Detonating Lasher
/// casts Detonate (62598).
/// Deviations: Conservator's Grip (62532), Nature's Fury (62589) and Tidal Wave's charge (62653) are refused by the generator
/// and not cast. A trio member does not revive after 11 s (no respawn in place for a summon here) and says no emote (no
/// creature_text rows for the trio). The dose spells (62521 / 62524 / 62525) are not cast: the death takes the stacks off
/// Freya directly. The submerge visual is put on at its birth (the summon spell's part).
struct PortFreyaSummons : LocalCreatureAI {
    enum : uint32_t { kConservator=33203, kWaterSpirit=33202, kStormLasher=32919, kSnaplasher=32916, kDetonatingLasher=32918,
                      kHealthySporeSummon=62566, kTidalWaveAura=62655, kTidalWaveDamage=62654, kLightningLash=62648,
                      kStormbolt=62649, kFlameLash=62608, kDetonate=62598, kHardenedBark=62664, kSubmergeVisual=28819,
                      kAttunedToNature=62519 };
    enum : uint32_t { kEventWaterSpiritCharge=45, kEventWaterSpiritDamage=46, kEventLightningLash=50, kEventStormbolt=51,
                      kEventFlameLash=55 };
    bool hasDied=false,born=false;
    uint8_t setId=0;
    uint32_t lasherMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    bool isTrio() const {return entry==kWaterSpirit||entry==kStormLasher||entry==kSnaplasher;}
    LocalCreatureAI* freyaAI(){auto* f=instanceCreature(uld2::kBossFreya);return f?g.bindAI(*f,players()):nullptr;}
    void reset() override {
        events.reset();
        if(!born){born=true;if(auto* f=freyaAI())setId=uint8_t(f->getData(7));} // IsSummonedBy: DATA_CURRENT_SET_ID
        if(entry==kDetonatingLasher) {
            setReactState(0);lasherMs=1;
            doCastSelf(kSubmergeVisual,true);
            return;
        }
        if(auto* t=uld2::randomPlayer(*this,0.f,70.f))attackStart(me(),t->guid);
    }
    void justDied(uint64_t) override {
        if(auto* f=instanceCreature(uld2::kBossFreya)) {
            auto* ai=g.bindAI(*f,players());
            const bool current=ai&&setId==ai->getData(7);
            if(!hasDied) {
                const uint32_t dose=entry==kConservator?25:isTrio()?10:2;
                const int32_t action=entry==kConservator?PortFreya::kActionRemove25:isTrio()?PortFreya::kActionRemove10:PortFreya::kActionRemove2;
                if(g.npcBuffPresent(*f,kAttunedToNature)&&!uld2::dropStacks(g,*f,kAttunedToNature,dose)) // the dose reduction
                    doActionOf(*f,PortFreya::kActionAttunedRemoved);
                doActionOf(*f,action);
            }
            if(isTrio()) {
                doActionOf(*f,PortFreya::kActionTrioDown);
                if(current)doActionOf(*f,PortFreya::kActionTrioDownCurrent);
                hasDied=true;
            } else if(current)doActionOf(*f,PortFreya::kActionAddDied);
        }
        if(entry==kDetonatingLasher)doCastSelf(kDetonate,true);
    }
    void justEngagedWith(uint64_t) override {
        switch(entry) {
            case kConservator: doCastSelf(kHealthySporeSummon,true);break;
            case kWaterSpirit: events.schedule(kEventWaterSpiritCharge,12000);break;
            case kStormLasher: events.schedule(kEventLightningLash,10000);events.schedule(kEventStormbolt,6000);break;
            case kDetonatingLasher: events.schedule(kEventFlameLash,10000);break;
            case kSnaplasher: doCastSelf(kHardenedBark,true);break;
            default: break;
        }
    }
    void updateLasher(uint32_t diff) {
        if(!lasherMs)return;
        const uint32_t before=lasherMs;lasherMs+=diff;
        if(before<4000&&lasherMs>=4000)removeAurasDueToSpell(kSubmergeVisual);
        if(lasherMs>=5000) {
            lasherMs=0;setReactState(2);
            if(auto* t=uld2::randomPlayer(*this,0.f,70.f))attackStart(me(),t->guid);
        }
    }
    void updateAI(uint32_t diff) override {
        updateLasher(diff);
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case kEventWaterSpiritCharge:
                doCastSelf(kTidalWaveAura,true);
                events.repeat(12000);
                events.schedule(kEventWaterSpiritDamage,3000);
                break;
            case kEventWaterSpiritDamage: doCastSelf(kTidalWaveDamage);break;
            case kEventLightningLash: if(const uint64_t t=selectTarget(Select::Random))castSpell(t,kLightningLash);events.repeat(10000);break;
            case kEventStormbolt: doCastVictim(kStormbolt);events.repeat(6000);break;
            case kEventFlameLash:
                doCastVictim(kFlameLash);
                resetAllThreat();
                if(auto* t=uld2::randomPlayer(*this,0.f,80.f))attackStart(me(),t->guid);
                else {
                    if(auto* ai=freyaAI();ai&&setId==ai->getData(7))ai->doAction(PortFreya::kActionAddDied);
                    despawnOrUnsummon(me());return;
                }
                events.repeat(10000);
                break;
            default: break;
        }
        doMeleeAttackIfReady();
    }
};

// port 33215 boss_freya_healthy_spore Northrend/Ulduar/Ulduar/boss_freya.cpp
/// 4.1550 boss_freya_healthy_spore (NullCreatureAI). Reset: Potent Pheromones (62541), the spore visual (62538) and Auto Grow
/// (62559). After 22 s: Auto Grow off and the spore despawns 2.2 s later.
struct PortHealthySpore : LocalCreatureAI {
    enum : uint32_t { kPotentPheromones=62541, kHealthySporeVisual=62538, kAutoGrow=62559 };
    uint32_t ms=0;
    bool leaving=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {doCastSelf(kPotentPheromones,true);doCastSelf(kHealthySporeVisual,true);doCastSelf(kAutoGrow,true);ms=0;leaving=false;}
    void moveInLineOfSight(uint64_t) override {}
    void updateAI(uint32_t diff) override {
        ms+=diff;
        if(!leaving&&ms>=22000){leaving=true;ms=0;removeAurasDueToSpell(kAutoGrow);}
        else if(leaving&&ms>=2200)despawnOrUnsummon(me());
    }
};

// port 34129 boss_freya_nature_bomb Northrend/Ulduar/Ulduar/boss_freya.cpp
/// 4.1550 boss_freya_nature_bomb (NullCreatureAI). Reset: Green Banish State (32567) and the Nature Bomb object (194902) at
/// it. At 5 s the object is set active; at 11 s Nature Bomb (64587) and it despawns 1 s later.
/// Deviations: the 0.5 object scale is not shown.
struct PortNatureBomb : LocalCreatureAI {
    enum : uint32_t { kGreenBanishState=32567, kNatureBombDamage=64587, kNatureBombObject=194902 };
    uint32_t ms=0;
    bool opened=false,exploded=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        doCastSelf(kGreenBanishState,true);ms=0;opened=exploded=false;
        summonGameObject(kNatureBombObject,me().x,me().y,me().z,0.f,0);
    }
    void moveInLineOfSight(uint64_t) override {}
    void updateAI(uint32_t diff) override {
        ms+=diff;
        if(!opened&&ms>=5000){opened=true;setGoState(findNearestGameObject(kNatureBombObject,2.f),0);} // GO_STATE_ACTIVE
        if(!exploded&&ms>=11000){exploded=true;doCastSelf(kNatureBombDamage);}
        if(exploded&&ms>=12000)despawnOrUnsummon(me());
    }
};

// ---------------------------------------------------------------- 4.1550 Ulduar: Hodir

// port 32897 npc_ulduar_hodir_priest Northrend/Ulduar/Ulduar/boss_hodir.cpp
// port 33326 npc_ulduar_hodir_priest Northrend/Ulduar/Ulduar/boss_hodir.cpp
// port 32948 npc_ulduar_hodir_priest Northrend/Ulduar/Ulduar/boss_hodir.cpp
// port 33330 npc_ulduar_hodir_priest Northrend/Ulduar/Ulduar/boss_hodir.cpp
// port 32901 npc_ulduar_hodir_druid Northrend/Ulduar/Ulduar/boss_hodir.cpp
// port 33325 npc_ulduar_hodir_druid Northrend/Ulduar/Ulduar/boss_hodir.cpp
// port 32941 npc_ulduar_hodir_druid Northrend/Ulduar/Ulduar/boss_hodir.cpp
// port 33333 npc_ulduar_hodir_druid Northrend/Ulduar/Ulduar/boss_hodir.cpp
// port 32900 npc_ulduar_hodir_shaman Northrend/Ulduar/Ulduar/boss_hodir.cpp
// port 33328 npc_ulduar_hodir_shaman Northrend/Ulduar/Ulduar/boss_hodir.cpp
// port 32950 npc_ulduar_hodir_shaman Northrend/Ulduar/Ulduar/boss_hodir.cpp
// port 33332 npc_ulduar_hodir_shaman Northrend/Ulduar/Ulduar/boss_hodir.cpp
// port 32893 npc_ulduar_hodir_mage Northrend/Ulduar/Ulduar/boss_hodir.cpp
// port 33327 npc_ulduar_hodir_mage Northrend/Ulduar/Ulduar/boss_hodir.cpp
// port 32946 npc_ulduar_hodir_mage Northrend/Ulduar/Ulduar/boss_hodir.cpp
// port 33331 npc_ulduar_hodir_mage Northrend/Ulduar/Ulduar/boss_hodir.cpp
/// 4.1899 Hodir's helpers (npc_ulduar_hodir_priest / _druid / _shaman / _mage; Hodir's SpawnHelpers puts them in ice blocks).
/// Passive, no evade, no sight aggro; they fight Hodir alone (CanAIAttack). While in an ice block (32938 within 2 yd - Flash
/// Freeze trapped NPC 61990, refused, carried as the block) they do nothing; every second freed (EVENT_TRY_FREE_HELPER) they
/// start: priest - Smite 61923 every 2.1 s (3401-4601 holy), Great Heal 62809 at 6-7 s (6-7 s: 19001-21001 to every character
/// within 40 yd), Dispel Magic 63499 every 7 s (one character's Freeze root within 40 yd lifted); druid - Wrath 62793 every
/// 1.6 s (1914-2588 nature); shaman - Lava Burst 61924 every 2.6 s (4251-5751 fire); mage - Fireball 61909 every 3.1 s
/// (3571-4831 fire), Conjure Toasty Fire 62823 at 6 s (10 s: a Toasty Fire 33342 at it for 60 s), Melt Ice 64528 at 1 s (an
/// ice block within 150 yd not melting: 10 % of its health every second for 10 s; 2 s, else 5 s). Their death clears I Have
/// the Coolest Friends (Hodir's SetData(4)). ACTION_VICTORY_EMOTE (Hodir's defeat): combat stops, gone 25-75 s later.
/// Deviations: the casts are carried (their damage and heals at the times above, no cast bars, no line of sight); Starlight
/// 62807 (the druid's haste area) and Storm Cloud 65123 / 65133 (the shaman's Storm Power) are not carried; they stand where
/// they are (AttackStartCaster's range is not kept); the victory cheers and dance are not shown.
/// 4.1900 the helpers' buffs on the characters as their auras (Staying Buffed All Winter reads them with HasAllAuras): a
/// character's aura of the spell is refreshed to at least `ms`, or added (statAuras, the caster the helper or the fire).
static void hodirHelperBuff(LocalCreatureAI& ai,LocalRealmPlayer& p,uint32_t spell,uint32_t ms) {
    bool held=false;
    for(auto& a:p.statAuras)if(a.spellId==spell&&a.mapId==p.mapId&&a.instanceId==p.instanceId){a.remainingMs=std::max(a.remainingMs,ms);held=true;break;}
    if(!held) {
        if(p.statAuras.size()>=kLocalMaxStatAuras)return;
        p.statAuras.push_back(LocalStatAura{spell,ms,p.mapId,p.instanceId,ai.me().guid});
        stats(p,*ai.g.content,false);
    }
    // the area aura's application: BE_SPELL_TARGET2 of Toasty Fire (Staying Buffed All Winter's criteria)
    if(spell==62821u)ai.g.achievementEvent(p,LocalAchievementType::BeSpellTarget2,spell);
}
static bool hodirHasBuff(const LocalRealmPlayer& p,uint32_t spell) {
    for(const auto& a:p.statAuras)if(a.spellId==spell&&a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)return true;
    return false;
}
struct PortHodirHelper : LocalCreatureAI {
    enum : uint8_t { kPriest=0,kDruid=1,kShaman=2,kMage=3 };
    // the druid's Starlight (62807: a 60 s persistent area of 8 yd at the druid, every 15 s from 10 s while on the
    // ground) and the shaman's Storm Cloud (65123 / 65133 at a random character within 35 yd without one, every 30 s from
    // 1 s; 30 s, its 1 s ticks give Storm Power 63711 / 65134 for 30 s to the characters within 3 yd of the holder without
    // it, one of the cloud's 4 / 6 stacks each).
    struct Area { float x,y,z; uint32_t ms; };
    std::vector<Area> starlight;
    uint64_t cloudHolder=0;uint32_t cloudMs=0,cloudTickMs=0,cloudCharges=0,starlightMs=0,stormMs=0,auraTickMs=500;
    static constexpr uint32_t kHodir=32845,kIceBlockNpc=32938,kToastyFire=33342;
    uint8_t role=0; bool freed=false,victory=false;
    uint32_t tryMs=1000,castMs=0,healMs=0,dispelMs=0,toastyMs=0,meltMs=0,goneMs=0;
    struct Melt { uint64_t block; uint32_t ticks,tickMs; };
    std::vector<Melt> melts;
    PortHodirHelper(Impl& owner,const LocalRealmNpc& n):LocalCreatureAI(owner,n) {
        switch(n.entry){case 32897:case 33326:case 32948:case 33330:role=kPriest;break;case 32901:case 33325:case 32941:case 33333:role=kDruid;break;
                        case 32900:case 33328:case 32950:case 33332:role=kShaman;break;default:role=kMage;break;}
    }
    void reset() override {setReactState(0);sightAggro=false;setCombatMovement(false);}
    void enterEvadeMode() override {}
    void moveInLineOfSight(uint64_t) override {}
    bool frozen() {for(auto* b:creaturesWithEntryInRange(kIceBlockNpc,2.f))if(!b->dead)return true;return false;}
    LocalRealmNpc* hodir(){for(auto* h:creaturesWithEntryInRange(kHodir,200.f))if(!h->dead)return h;return nullptr;}
    void justDied(uint64_t) override {if(auto* h=hodir())setDataOn(*h,4,1);}
    void doAction(int32_t a) override {if(a==1&&!victory){victory=true;freed=false;goneMs=urand(25000,75000);}} // ACTION_VICTORY_EMOTE
    /// ScheduleAbilities
    void start() {
        freed=true;melts.clear();
        switch(role) {
            case kPriest:castMs=2100;healMs=urand(6000,7000);dispelMs=7000;break;
            case kDruid:castMs=1600;starlightMs=10000;break; // EVENT_DRUID_STARLIGHT 10 s
            case kShaman:castMs=2600;stormMs=1000;break; // EVENT_SHAMAN_STORM_CLOUD 1 s
            default:castMs=3100;toastyMs=6000;meltMs=1000;break;
        }
    }
    void strike(LocalRealmNpc& h) {
        switch(role) {
            case kPriest:g.damageNpcByNpc(h,me(),urand(3401,4601),LocalMeleeOutcome::Hit,players(),61923,2);castMs=2100;break;
            case kDruid:g.damageNpcByNpc(h,me(),urand(1914,2588),LocalMeleeOutcome::Hit,players(),62793,8);castMs=1600;break;
            case kShaman:g.damageNpcByNpc(h,me(),urand(4251,5751),LocalMeleeOutcome::Hit,players(),61924,4);castMs=2600;break;
            default:g.damageNpcByNpc(h,me(),urand(3571,4831),LocalMeleeOutcome::Hit,players(),61909,4);castMs=3100;break;
        }
    }
    std::vector<LocalRealmPlayer*> near(float r) {
        std::vector<LocalRealmPlayer*> out;
        for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=r*r)out.push_back(p);
        return out;
    }
    void buffTick(uint32_t diff) {
        auto tick=[&](uint32_t& t){if(!t)return false;if(t>diff){t-=diff;return false;}t=0;return true;};
        if(role==kDruid&&tick(starlightMs)) {
            if(me().z<433.f){starlight.push_back({me().x,me().y,me().z,60000});starlightMs=15000;} // on the ground
            else starlightMs=3000;
        }
        for(auto& a:starlight)a.ms=a.ms>diff?a.ms-diff:0;
        std::erase_if(starlight,[](const Area& a){return !a.ms;});
        if(role==kShaman&&tick(stormMs)) {
            std::vector<LocalRealmPlayer*> c;
            for(auto* p:near(35.f))if(p->guid!=cloudHolder||!cloudMs)c.push_back(p);
            if(!c.empty()){cloudHolder=c[urand(0,uint32_t(c.size()-1))]->guid;cloudMs=30000;cloudTickMs=1000;cloudCharges=is25ManRaid()?6:4;}
            stormMs=30000;
        }
        if(cloudMs) {
            cloudMs=cloudMs>diff?cloudMs-diff:0;
            auto* holder=playerUnit(cloudHolder);
            if(!holder||holder->dead||!cloudMs||!cloudCharges)cloudMs=0;
            else if(tick(cloudTickMs)) {
                cloudTickMs=1000;
                const uint32_t power=is25ManRaid()?65134u:63711u;
                for(auto* p:near(200.f))
                    if(cloudCharges&&distance2(p->x,p->y,p->z,holder->x,holder->y,holder->z)<=9.f&&!hodirHasBuff(*p,power)){hodirHelperBuff(*this,*p,power,30000);--cloudCharges;}
            }
        }
        if(tick(auraTickMs)) {
            auraTickMs=500;
            for(const auto& a:starlight)for(auto* p:near(200.f))
                if(distance2(p->x,p->y,p->z,a.x,a.y,a.z)<=64.f)hodirHelperBuff(*this,*p,62807,1500);
        }
    }
    void updateAI(uint32_t diff) override {
        auto tick=[&](uint32_t& t){if(!t)return false;if(t>diff){t-=diff;return false;}t=0;return true;};
        if(victory){if(tick(goneMs))despawnOrUnsummon(me());return;}
        if(frozen()){freed=false;tryMs=1000;return;} // SpellHit(61990): events reset, EVENT_TRY_FREE_HELPER
        auto* h=hodir();
        if(!freed){if(tick(tryMs)){tryMs=1000;if(h&&creatureEngaged(*h))start();}return;}
        if(!h||!creatureEngaged(*h))return;
        if(tick(castMs))strike(*h);
        buffTick(diff);
        if(role==kPriest) {
            if(tick(healMs)){for(auto* p:near(40.f))p->health=std::min<uint32_t>(p->maxHealth,p->health+urand(19001,21001));healMs=urand(6000,7000);}
            if(tick(dispelMs)) {
                for(auto* p:near(40.f))if(playerHeld(p->guid,62469)){releasePlayer(p->guid,62469);break;} // Freeze 62469
                dispelMs=7000;
            }
        }
        if(role==kMage) {
            if(tick(toastyMs)){summon(kToastyFire,me().x,me().y,me().z,0.f,kLocalSummonTimed,60000);toastyMs=10000;}
            if(tick(meltMs)) {
                bool found=false;
                for(auto* b:creaturesWithEntryInRange(kIceBlockNpc,150.f))
                    if(!b->dead&&std::none_of(melts.begin(),melts.end(),[&](const Melt& m){return m.block==b->guid;})){melts.push_back({b->guid,10,1000});found=true;break;}
                for(auto* b:creaturesWithEntryInRange(32926,150.f)) // the characters' blocks too (NPC_FLASH_FREEZE_NPC is the helpers'; see the header)
                    if(!found&&!b->dead&&std::none_of(melts.begin(),melts.end(),[&](const Melt& m){return m.block==b->guid;})){melts.push_back({b->guid,10,1000});found=true;break;}
                meltMs=found?2000:5000;
            }
            for(auto& m:melts) {
                auto* b=g.npc(m.block);
                if(!b||b->dead||!m.ticks){m.ticks=0;continue;}
                if(m.tickMs>diff){m.tickMs-=diff;continue;}
                m.tickMs=1000;--m.ticks;
                g.damageNpcByNpc(*b,me(),std::max<uint32_t>(1,b->maxHealth/10),LocalMeleeOutcome::Hit,players(),64528,4,true,true); // PERIODIC_DAMAGE_PERCENT 10
            }
            std::erase_if(melts,[](const Melt& m){return !m.ticks;});
        }
    }
};

// port 33342 npc_ulduar_toasty_fire Northrend/Ulduar/Ulduar/boss_hodir.cpp
/// 4.1899 npc_ulduar_toasty_fire (NullCreatureAI): the mage helper's fire. Its Toasty Fire aura 62821 (11 yd) is carried by
/// Hodir's port (no Biting Cold stacks for a character within 11 yd); Flash Freeze's visual removes it (DoAction 1).
struct PortHodirToastyFire : LocalCreatureAI {
    uint32_t auraTickMs=500;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(0);sightAggro=false;setCombatMovement(false);}
    void doAction(int32_t a) override {if(a==1)despawnOrUnsummon(me());}
    /// 4.1900 its Toasty Fire aura (62821, 11 yd) on the characters around it, refreshed while they stand there.
    void updateAI(uint32_t diff) override {
        if(auraTickMs>diff){auraTickMs-=diff;return;}
        auraTickMs=500;
        for(auto* p:players())
            if(p&&!p->dead&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=121.f)
                hodirHelperBuff(*this,*p,62821,1500);
    }
};

// port 32926 npc_ulduar_flash_freeze Northrend/Ulduar/Ulduar/boss_hodir.cpp
// port 32938 npc_ulduar_flash_freeze Northrend/Ulduar/Ulduar/boss_hodir.cpp
/// 4.1899 npc_ulduar_flash_freeze (NullCreatureAI): the ice block of a trapped character (its summoner, here the character
/// Hodir's port names with SetData 1 / 2), or of a helper (32938, Flash Freeze trapped NPC 61990: gone 2 s after its helper). Damage taken while Hodir is NOT_STARTED starts his fight at the attacker. Every
/// 2.5 s: its character no longer trapped - gone 2 s later; still trapped while Hodir is NOT_STARTED (a wipe) - the
/// character dies (Flash Freeze 62226) and the block goes 2 s later. Its death frees the character (Hodir's port releases
/// the hold when the block is gone).
struct PortHodirFlashFreeze : LocalCreatureAI {
    uint64_t trappedGuid=0; uint32_t checkMs=2500,goneMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(0);setCombatMovement(false);sightAggro=false;}
    void setData(uint32_t type,uint32_t value) override {
        if(type==1)trappedGuid=(trappedGuid&0xffffffff00000000ull)|value;
        else if(type==2)trappedGuid=(trappedGuid&0xffffffffull)|(uint64_t(value)<<32);
    }
    void damageTaken(uint64_t attacker,uint32_t&) override {
        if(bossState(uld2::kBossHodir)!=kLocalBossNotStarted||!attacker)return;
        for(auto* h:creaturesWithEntryInRange(32845,200.f))if(!h->dead)attackStart(*h,attacker);
    }
    void updateAI(uint32_t diff) override {
        if(goneMs){if(goneMs>diff)goneMs-=diff;else{goneMs=0;despawnOrUnsummon(me());}return;}
        if(checkMs>diff){checkMs-=diff;return;}
        checkMs=2500;
        if(auto* n=g.npc(trappedGuid)) { // 4.1899 an NPC's block (32938): gone 2 s after its helper
            if(n->dead||n->npcUnsummoned||n->npcDespawned)goneMs=2000;
            return;
        }
        auto* p=playerUnit(trappedGuid);
        if(!p||!playerHeld(trappedGuid,61969)){goneMs=2000;return;}
        if(bossState(uld2::kBossHodir)==kLocalBossNotStarted) {
            releasePlayer(trappedGuid,61969);
            // P20 62226 INSTAKILL cast by the character at itself (boss_hodir.cpp:660): its SMSG_SPELLINSTAKILLLOG, the kill.
            if(g.instakillLog(*p,p->guid,62226u,*p))g.npcAuraDamage(me(),*p,62226,16,p->health,players(),false,false); /* Solo-Balance: a kill or a share of health, never scaled */
            goneMs=2000;
        }
    }
};

// port 32845 boss_hodir Northrend/Ulduar/Ulduar/boss_hodir.cpp
/// 4.1550 boss_hodir (BossAI, BOSS_HODIR). He does not aggro on sight. Engaged: his aggro line, IN_PROGRESS; the Flash Freeze
/// cycle at 48-49 s (48-49 s), each bringing Frozen Blows (62478, with its emote and line) 15 s later; Berserk (26662, with his line) at 8 min. Out of
/// the room (y at or past the entrance / exit doors) he evades. A lethal hit or health under 150000: no damage, once: DONE,
/// the credit (64899), not attackable, friendly, no combat, auras and events gone, his death line; 14 s later Teleport
/// (62940) and he despawns. Slay line at a character.
/// 4.1899 the refused spells of his fight are carried (the generator refuses Biting Cold 62038 / 62039, Flash Freeze 61968 /
/// 61969 / 62226, the icicles 62227 / 62476 / 62477 / 62234 / 62462 / 62236 / 62460, Ice Shards 62457 / 65370, Snowdrift
/// 62463 and Freeze 62469 for this port):
///  * Biting Cold (spell_hodir_biting_cold_main_aura / _player_aura): every 4 s a character standing still without it gets it;
///    each second it holds (not while trapped) - standing still four ticks adds a stack (at most 8; the third clears Getting
///    Cold in Here, SetData(2)), moving takes one away every second tick and two off the count - and deals 62188's 200 x 2 to
///    the power of its stacks frost. "Moving" is a change of the character's position since the last tick.
///  * Small icicles (Icicle 62227 every 2 s while enabled, spell_hodir_periodic_icicle): an icicle at a random character not
///    trapped falls 3.7 s later (its 2 s fall cast and 62236's 1.7 s tick) - Ice Shards 62457's 14000 frost within 4 yd.
///  * Flash Freeze (EVENT_FLASH_FREEZE at 48-49 s, then 48-49 s): his line and emote, the small icicles stopped (back after
///    Is25ManRaid() ? 12 : 24 s), Frozen Blows 15 s later, Freeze rescheduled to 17-20 s; RAID_MODE(62476, 62477)'s packed
///    icicles at Is25ManRaid() ? 3 : 2 random characters not trapped (spell_hodir_icicle_force_cast) fall 3.7 s later: Ice
///    Shards 65370's 14000 frost within 7 yd (no knockback) and a Snowdrift there for 12 s, its Safe Area within 9 yd
///    (62464). After the 9 s cast every character within 200 yd outside a snowdrift (FlashFreezeCheck) is stunned 2 s
///    (61968) and at its tick: a character already trapped dies (62226, its ice block despawns), else it is trapped - an
///    ice block (32926, npc_ulduar_flash_freeze) at it and the hold of Flash Freeze 61969 until the block dies (300 s), and
///    Cheese the Freeze is cleared (SetData(1)). He stands through the cast.
///  * Freeze (EVENT_FREEZE at 17-20 s, then 17-20 s): a character within 50 yd not trapped, else anyone within 50 yd - 5551-6451
///    frost within 10 yd of it and a 10 s root (the port's hold).
/// Deviations: the visuals (falling icicles, the ice blocks' model on the character, the snowdrift object 194173 and its
/// creature 33174) are not shown - the icicles and snowdrifts are spots of the port's. Shatter Chest (62501 / 65272, the
/// hard mode timer with its line) is refused: the hard mode chest is never shattered (see 4.1673 below). His helpers are not
/// summoned (their ice blocks 61990 are refused), so their victory emotes are not run and Toasty Fire does not shield.
/// 4.1899 the helpers are: SpawnHelpers at his reset when he has none (the instance's team by its first character - Alliance
/// k 0, and k 1 in the 25-player mode; Horde k 2 / 3), each with faction 1665 and an ice block 32938 at it (Flash Freeze
/// trapped NPC 61990, carried as the block - see PortHodirHelper). Flash Freeze's tick takes the helpers outside a snowdrift
/// too: a helper already in a block dies (I Have the Coolest Friends cleared), else it gets a new block; the Toasty Fires
/// go (SpellHitTarget SPELL_FLASH_FREEZE_VISUAL). A character within 11 yd of a Toasty Fire gets no Biting Cold and its
/// stacks fall as when moving. His defeat: DoHelperVictoryEmotes (the dead ones go, the frozen ones thaw).
/// 4.1673 the loot chests (2026_08_08_09: Cache of Winter 194307 / 25-man 194308, Rare Cache of Winter 194200 / 194201, database
/// spawns locked by GO_FLAG_NOT_SELECTABLE): the hard mode timer (Shatter Chest Timer 65272, a 180 s periodic dummy cast at the
/// pull; its tick's EVENT_HARD_MODE_MISSED) says his miss line, clears the Cache Rare data and shatters the rare chest (62501:
/// the instance's EVENT_HODIR_SHATTER_CHEST - GO_STATE_ACTIVE); the defeat is instance_ulduar's setChestsLootable: the
/// chest's NOT_SELECTABLE gone, the rare one's only when not shattered. 4.1900 the archives carry the update since
/// build_updated_source_archives.py (before, the port summoned them). Deviation: the shattered chest is not despawned (its
/// 7-day DespawnOrUnsummon): it stays locked.
struct PortHodir : LocalBossAI {
    enum : uint32_t { kBerserk=26662, kFrozenBlows=62478, kCredit=64899, kChestNormal=194307, kChestHard=194200,
                      kChestNormalHero=194308, kChestHardHero=194201 }; // 4.1673 chests
    const LocalGameObject* chest(bool hard) {
        return findNearestGameObject(hard?(is25ManRaid()?kChestHardHero:kChestHard):(is25ManRaid()?kChestNormalHero:kChestNormal),250.f);
    }
    /// GameObject::RemoveGameObjectFlag(GO_FLAG_NOT_SELECTABLE) of an instance chest.
    void unlock(const LocalGameObject* o) {
        if(!o||!o->instanceObject)return;
        auto s=g.instanceObjectState(me().instanceId,*o);
        if(s.flags&kLocalGoFlagNotSelectable){s.flags&=~kLocalGoFlagNotSelectable;g.storeInstanceObject(s);}
    }
    enum : uint32_t { kEventFrozenBlows=4, kEventFlashFreeze=5, kEventFreeze=6, kEventSmallIciclesEnable=7, kEventBerserk=8 };
    enum : uint8_t { kSayAggro=0, kSaySlay=1, kSayFlashFreeze=2, kSayStalactite=3, kSayDeath=4, kSayBerserk=5, kSayHardModeMissed=6,
                     kEmoteFreeze=7, kEmoteBlow=8 };
    // the carried Flash Freeze system
    static constexpr uint32_t kFlashFreezeCast=61968,kFlashFreezeTrapped=61969,kFlashFreezeInstakill=62226,kIceShardsSmall=62457,
                              kIceShardsBig=65370,kFreeze=62469,kBitingColdDamage=62188,kBitingColdPlayer=62039,kIceBlock=32926;
    struct Icicle { float x,y,z; uint32_t ms; bool packed; };
    struct Spot { float x,y,z; uint32_t ms; };
    struct Cold { uint64_t player; uint8_t stacks,counter; bool prev; float x,y; };
    struct Trap { uint64_t player,block; };
    std::vector<Icicle> icicles; std::vector<Spot> snowdrifts; std::vector<Cold> cold; std::vector<Trap> traps;
    std::vector<uint64_t> freezing; // stunned by the cast, trapped at its tick
    bool smallIcicles=false; uint32_t smallIcicleMs=2000,flashCastMs=0,flashTickMs=0,coldTickMs=1000,coldTicks=0;
    std::vector<uint64_t> helpers,freezingHelpers; // 4.1899 Helpers[8]
    static constexpr uint32_t kIceBlockNpc=32938,kToastyFire=33342;
    struct HelperSpot { uint32_t id; float x,y,z,o; };
    static constexpr HelperSpot kHelpers[4][4]={
        {{32897,1983.75f,-243.36f,432.767f,1.5708f},{32901,1999.90f,-230.50f,432.758f,1.5359f},{32900,2010.06f,-243.46f,432.767f,1.3614f},{32893,2021.12f,-236.65f,432.767f,1.9373f}},
        {{33326,2013.20f,-232.35f,432.752f,1.9897f},{33325,1976.41f,-235.07f,432.752f,0.9250f},{33328,1988.79f,-234.15f,432.752f,1.2043f},{33327,1997.36f,-241.95f,432.752f,1.4835f}},
        {{32948,1983.75f,-243.36f,432.767f,1.5708f},{32941,1999.90f,-230.50f,432.758f,1.5359f},{32950,2010.06f,-243.46f,432.767f,1.3614f},{32946,2021.12f,-236.65f,432.767f,1.9373f}},
        {{33330,2013.20f,-232.35f,432.752f,1.9897f},{33333,1976.41f,-235.07f,432.752f,0.9250f},{33332,1988.79f,-234.15f,432.752f,1.2043f},{33331,1997.36f,-241.95f,432.752f,1.4835f}}};
    LocalRealmNpc* helperBlock(const LocalRealmNpc& h) {
        for(auto* b:creaturesWithEntryInRange(kIceBlockNpc,200.f))if(!b->dead&&distance2(b->x,b->y,b->z,h.x,h.y,h.z)<=4.f)return b;
        return nullptr;
    }
    void freezeHelper(LocalRealmNpc& h) {
        if(auto* b=summon(kIceBlockNpc,h.x,h.y,h.z,0.f,kLocalSummonCorpseTimed,2000))
            if(auto* ai=g.ensureCreatureAI(*b,players()))ai->setData(1,uint32_t(h.guid)),ai->setData(2,uint32_t(h.guid>>32));
    }
    void spawnHelpers() {
        std::erase_if(helpers,[&](uint64_t id){auto* n=g.npc(id);return !n||n->dead||n->npcUnsummoned||n->npcDespawned;});
        if(!helpers.empty())return;
        bool alliance=true;
        for(auto* p:players())if(p&&p->mapId==me().mapId&&p->instanceId==me().instanceId){alliance=p->race&&p->race<=32&&((1u<<(p->race-1))&kLocalRaceMaskAlliance);break;}
        for(int k=0;k<4;++k) {
            if(alliance?(k>1||(k==1&&!is25ManRaid())):(k<2||(k==3&&!is25ManRaid())))continue; // RAID_MODE(1, 0)
            for(const auto& s:kHelpers[k])if(auto* h=summon(s.id,s.x,s.y,s.z,s.o,kLocalSummonManual,0)){h->npcFactionOverride=1665;helpers.push_back(h->guid);freezeHelper(*h);}
        }
    }
    bool nearToastyFire(const LocalRealmPlayer& p) {
        for(auto* f:creaturesWithEntryInRange(kToastyFire,200.f))if(!f->dead&&distance2(p.x,p.y,p.z,f->x,f->y,f->z)<=121.f)return true;
        return false;
    }
    uint32_t hardModeMs=0; // 4.1673 Shatter Chest Timer 65272's 180 s period
    static constexpr float kEntranceY=-297.792999f,kExitY=-166.259003f;
    bool defeated=false,berserked=false,achievCheese=true,achievGettingCold=true,achievCacheRare=true,achievCoolestFriends=true;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        if(defeated)return;
        LocalBossAI::reset();
        berserked=false;achievCheese=achievGettingCold=achievCacheRare=achievCoolestFriends=true;hardModeMs=0;
        removeAllAuras();
        clearFrost();
        spawnHelpers(); // 4.1899 if (!summons.size()) SpawnHelpers()
    }
    /// 4.1899 the carried system gone: Biting Cold off the characters (DoRemoveAurasDueToSpellOnPlayers), icicles and drifts.
    /// The ice blocks stay: npc_ulduar_flash_freeze kills a character still trapped while he is NOT_STARTED.
    void clearFrost(){icicles.clear();snowdrifts.clear();cold.clear();freezing.clear();smallIcicles=false;flashCastMs=flashTickMs=0;}
    std::vector<LocalRealmPlayer*> raid() {
        std::vector<LocalRealmPlayer*> out;const auto& m=me();
        for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==m.mapId&&p->instanceId==m.instanceId)out.push_back(p);
        return out;
    }
    bool trapped(uint64_t guid) const {return playerHeld(guid,kFlashFreezeTrapped);}
    void hit(LocalRealmPlayer& p,uint32_t spell,uint32_t school,uint32_t amount){g.npcAuraDamage(me(),p,spell,school,amount,players(),false);}
    void shards(float x,float y,float z,float r,uint32_t spell) {
        for(auto* p:raid())if(distance2(p->x,p->y,p->z,x,y,z)<=r*r)hit(*p,spell,16,14000);
    }
    bool inSnowdrift(const LocalRealmPlayer& p) const {
        for(const auto& s:snowdrifts)if(distance2(p.x,p.y,p.z,s.x,s.y,s.z)<=81.f)return true; // Safe Area 62464: 9 yd
        return false;
    }
    /// spell_hodir_flash_freeze_aura's last tick on a character: trapped already - dead; else an ice block and the hold.
    void freezeTick(LocalRealmPlayer& p) {
        if(trapped(p.guid)) {
            for(auto& t:traps)if(t.player==p.guid){if(auto* b=g.npc(t.block);b&&!b->dead)despawnOrUnsummon(*b);t.player=0;}
            releasePlayer(p.guid,kFlashFreezeTrapped);
            if(g.instakillLog(p,p.guid,kFlashFreezeInstakill,p))hit(p,kFlashFreezeInstakill,16,p.health); // 62226 INSTAKILL at the character itself (spell_hodir_flash_freeze_aura): P20 its log
            return;
        }
        achievCheese=false; // SetData(1, 1)
        if(auto* b=summon(kIceBlock,p.x,p.y,p.z,0.f,kLocalSummonTimedOrCorpse,300000)) {
            traps.push_back({p.guid,b->guid});
            if(auto* ai=g.ensureCreatureAI(*b,players()))ai->setData(1,uint32_t(p.guid)),ai->setData(2,uint32_t(p.guid>>32));
            holdPlayer(p,kFlashFreezeTrapped,300000);
        }
    }
    void frost(uint32_t diff) {
        // the ice blocks: a dead or gone block frees its character (the trapped aura's caster gone)
        for(auto& t:traps) {
            if(!t.player)continue;
            auto* b=g.npc(t.block);
            if(!b||b->dead||b->npcUnsummoned||b->npcDespawned){releasePlayer(t.player,kFlashFreezeTrapped);t.player=0;}
        }
        std::erase_if(traps,[](const Trap& t){return !t.player;});
        for(auto& s:snowdrifts)s.ms=s.ms>diff?s.ms-diff:0;
        std::erase_if(snowdrifts,[](const Spot& s){return !s.ms;});
        for(auto& i:icicles) {
            if(i.ms>diff){i.ms-=diff;continue;}
            i.ms=0;
            if(i.packed){shards(i.x,i.y,i.z,7.f,kIceShardsBig);snowdrifts.push_back({i.x,i.y,i.z,12000});}
            else shards(i.x,i.y,i.z,4.f,kIceShardsSmall);
        }
        std::erase_if(icicles,[](const Icicle& i){return !i.ms;});
        if(smallIcicles) {
            if(smallIcicleMs>diff)smallIcicleMs-=diff;
            else {
                smallIcicleMs=2000;
                std::vector<LocalRealmPlayer*> free;for(auto* p:raid())if(!trapped(p->guid))free.push_back(p);
                if(!free.empty()){auto* p=free[urand(0,uint32_t(free.size()-1))];icicles.push_back({p->x,p->y,p->z,3700,false});}
            }
        }
        if(flashCastMs) {
            if(flashCastMs>diff)flashCastMs-=diff;
            else {
                flashCastMs=0;freezing.clear();freezingHelpers.clear();
                for(const auto id:helpers)if(auto* h=g.npc(id);h&&!h->dead&&distance2(h->x,h->y,h->z,me().x,me().y,me().z)<=200.f*200.f) {
                    bool safe=false;for(const auto& s:snowdrifts)if(distance2(h->x,h->y,h->z,s.x,s.y,s.z)<=81.f)safe=true;
                    if(!safe)freezingHelpers.push_back(id);
                }
                for(auto* f:creaturesWithEntryInRange(kToastyFire,200.f))doActionOf(*f,1); // SPELL_FLASH_FREEZE_VISUAL
                for(auto* p:raid()) // 61968 within 200 yd, FlashFreezeCheck: not in a Safe Area
                    if(distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=200.f*200.f&&!inSnowdrift(*p)) {
                        freezing.push_back(p->guid);
                        if(!trapped(p->guid))holdPlayer(*p,kFlashFreezeCast,2000);
                    }
                flashTickMs=1000;
            }
        }
        if(flashTickMs) {
            if(flashTickMs>diff)flashTickMs-=diff;
            else {
                flashTickMs=0;
                for(const auto id:freezing)if(auto* p=playerUnit(id);p&&!p->dead)freezeTick(*p);
                freezing.clear();
                for(const auto id:freezingHelpers)if(auto* h=g.npc(id);h&&!h->dead) { // the NPC side of the aura's last tick
                    if(auto* b=helperBlock(*h)){despawnOrUnsummon(*b);achievCoolestFriends=false;g.npcKillSelf(*h,players());}
                    else freezeHelper(*h);
                }
                freezingHelpers.clear();
            }
        }
        // Biting Cold
        if(coldTickMs>diff){coldTickMs-=diff;return;}
        coldTickMs=1000;++coldTicks;
        for(auto* p:raid()) {
            auto it=std::find_if(cold.begin(),cold.end(),[&](const Cold& c){return c.player==p->guid;});
            if(it==cold.end()) {
                if(coldTicks%4==0&&!trapped(p->guid)&&!nearToastyFire(*p))cold.push_back({p->guid,1,0,false,p->x,p->y}); // the main aura's fourth tick
                continue;
            }
            auto& c=*it;
            const bool moved=std::fabs(p->x-c.x)>0.1f||std::fabs(p->y-c.y)>0.1f||nearToastyFire(*p); // isMoving() || HasAura(Toasty Fire)
            c.x=p->x;c.y=p->y;
            if(trapped(p->guid))continue;
            if(moved) {
                if(c.prev){if(c.stacks)--c.stacks;c.prev=false;}else c.prev=true;
                c.counter=c.counter>=2?uint8_t(c.counter-2):c.counter?uint8_t(c.counter-1):0;
            } else {
                c.prev=false;
                if(++c.counter>=4){if(c.stacks==2)achievGettingCold=false;c.stacks=uint8_t(std::min(c.stacks+1,8));c.counter=0;}
            }
            if(!c.stacks){c.player=0;continue;} // ModStackAmount(-1) at one stack removes the aura
            hit(*p,kBitingColdDamage,16,uint32_t(200u<<c.stacks));
        }
        std::erase_if(cold,[](const Cold& c){return !c.player;});
    }
    void enterEvadeMode() override {if(!defeated)LocalBossAI::enterEvadeMode();}
    void moveInLineOfSight(uint64_t) override {}
    void justEngagedWith(uint64_t) override {
        events.reset();
        events.schedule(kEventFlashFreeze,urand(48000,49000));
        events.schedule(kEventFreeze,urand(17000,20000)); // 4.1899
        events.schedule(kEventBerserk,8*60*1000);
        clearFrost();smallIcicles=true;smallIcicleMs=2000;coldTickMs=1000;coldTicks=0; // Biting Cold, SmallIcicles(true)
        hardModeMs=180000; // 4.1673 SPELL_SHATTER_CHEST_TIMER
        talk(kSayAggro);
        if(bossState(uld2::kBossHodir)!=kLocalBossDone)setBossState(uld2::kBossHodir,kLocalBossInProgress);
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalBossAI::damageTaken(attacker,damage);
        if(damage<me().health&&me().health>=150000)return;
        damage=0;
        setReactState(0);
        if(defeated)return;
        defeated=true;
        setBossState(uld2::kBossHodir,kLocalBossDone);
        doCastSelf(kCredit,true);
        setUnitFlag(kLocalUnitFlagNonAttackable,true);setFaction(35); // FACTION_FRIENDLY
        stopMoving();resetAllThreat();interruptNonMeleeSpells();removeAllAuras();
        // DoHelperVictoryEmotes: the dead go, the frozen thaw, the rest cheer and go later
        for(const auto id:helpers)if(auto* h=g.npc(id)) {
            if(h->dead){despawnOrUnsummon(*h);continue;}
            if(auto* b=helperBlock(*h))despawnOrUnsummon(*b);
            doActionOf(*h,1);
        }
        std::erase_if(summons,[&](uint64_t id){return std::find(helpers.begin(),helpers.end(),id)!=helpers.end();}); // they leave on their own
        events.reset();despawnSummons();clearFrost();
        for(const auto& t:traps)releasePlayer(t.player,kFlashFreezeTrapped);
        traps.clear();
        talk(kSayDeath);
        // setChestsLootable(BOSS_HODIR): the chest, and the rare one while it is not shattered (_hmHodir)
        unlock(chest(false));
        if(const auto* rare=chest(true);rare&&rare->instanceObject&&!g.instanceObjectState(me().instanceId,*rare).open)unlock(rare);
        hardModeMs=0;
        scheduler.schedule(14000,[this](LocalTaskContext&){doCastSelf(uld2::kTeleport);despawnOrUnsummon(me());});
    }
    void killedUnit(uint64_t who) override {if(playerUnit(who))talk(kSaySlay);}
    void setData(uint32_t id,uint32_t value) override {
        if(!value)return;
        if(id==1)achievCheese=false;else if(id==2)achievGettingCold=false;else if(id==4)achievCoolestFriends=false;
    }
    uint32_t getData(uint32_t id) override {
        switch(id){case 1:return achievCheese;case 2:return achievGettingCold;case 3:return achievCacheRare;case 4:return achievCoolestFriends;default:return 0;}
    }
    void updateAI(uint32_t diff) override {
        scheduler.update(diff);
        if(defeated)return;
        if(me().y<=kEntranceY||me().y>=kExitY){enterEvadeModeOf(me());return;}
        if(!updateVictim())return;
        // the Shatter Chest Timer's tick: DoAction(EVENT_HARD_MODE_MISSED) - the miss line, no Cache Rare
        if(hardModeMs){if(hardModeMs<=diff){hardModeMs=0;talk(kSayHardModeMissed);achievCacheRare=false;setGoState(chest(true),0);}else hardModeMs-=diff;}
        events.update(diff);
        frost(diff);
        if(casting()||flashCastMs)return; // 4.1899 he stands through the Flash Freeze cast
        switch(events.execute()) {
            case kEventBerserk: berserked=true;doCastSelf(kBerserk,true);talk(kSayBerserk);break;
            case kEventFlashFreeze: { // 4.1899 carried (see the header)
                std::vector<LocalRealmPlayer*> free;for(auto* p:raid())if(!trapped(p->guid))free.push_back(p);
                for(uint32_t n=is25ManRaid()?3u:2u;n&&!free.empty();--n) { // RAID_MODE(SPELL_ICICLE_FORCE_CAST, _H)
                    const size_t i=urand(0,uint32_t(free.size()-1));
                    icicles.push_back({free[i]->x,free[i]->y,free[i]->z,3700,true});free.erase(free.begin()+std::ptrdiff_t(i));
                }
                flashCastMs=9000;stopMoving();
                talk(kSayFlashFreeze);talk(kEmoteFreeze);
                smallIcicles=false;
                events.schedule(kEventFlashFreeze,urand(48000,49000));
                events.schedule(kEventSmallIciclesEnable,is25ManRaid()?12000:24000);
                events.schedule(kEventFrozenBlows,15000);
                events.reschedule(kEventFreeze,urand(17000,20000));
                break;
            }
            case kEventSmallIciclesEnable: smallIcicles=true;smallIcicleMs=2000;break;
            case kEventFreeze: { // SelectTargetFromPlayerList(50, trapped excluded), else a random target within 50 yd
                std::vector<LocalRealmPlayer*> near,free;
                for(auto* p:raid())if(distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=2500.f){near.push_back(p);if(!trapped(p->guid))free.push_back(p);}
                auto& pick=free.empty()?near:free;
                if(!pick.empty()) {
                    auto* t=pick[urand(0,uint32_t(pick.size()-1))];
                    const float tx=t->x,ty=t->y,tz=t->z;
                    for(auto* p:raid())if(distance2(p->x,p->y,p->z,tx,ty,tz)<=100.f){hit(*p,kFreeze,16,urand(5551,6451));if(!p->dead)holdPlayer(*p,kFreeze,10000,2);}
                }
                events.reschedule(kEventFreeze,urand(17000,20000));
                break;
            }
            case kEventFrozenBlows: talk(kEmoteBlow);talk(kSayStalactite);doCastSelf(kFrozenBlows,true);break;
            default: break;
        }
        doMeleeAttackIfReady();
    }
};
