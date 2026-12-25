// Sunwell Plateau boss ports (AzerothCore 4e80596, EasternKingdoms/SunwellPlateau). Included by local_creature_ai.inc.

// ---------------------------------------------------------------- 4.1529 Sunwell Plateau: Brutallus and Madrigosa

// port 24882 boss_brutallus EasternKingdoms/SunwellPlateau/boss_brutallus.cpp
/// 4.1529 boss_brutallus (BossAI, DATA_BRUTALLUS). Reset: Dual Wield (42459). Engaged (not by Madrigosa, whose AttackStart he
/// ignores): his aggro line; Berserk (26662) with its line after 6 minutes; Meteor Slash (45150: 20 000 split among the units
/// in the cone, SPELL_ATTR0_CU_SHARE_DAMAGE, and +75 % fire damage taken on each) at the victim at 11 s, then every 12 s;
/// Stomp (45185) at the victim with his love line at 30 s, then every 30 s - its spell_scripts row removes Burn (46394) from
/// the stomped unit; Burn (spell_brutallus_burn: a random character within 100 yd without 46394 casts it at itself) at
/// 20 s, then every 20 s. Burn's periodic trigger 45151 (spell_brutallus_burn at the holder's allies within 7 yd) puts the
/// burn on every character near a burning one that lacks it; spell_gen_burn_brutallus doubles the damage every 11th tick
/// (the runtime's kLocalNpcBrutallusBurn). Slay and death lines; at death Summon Brutallus Death Cloud (45884).
/// Deviations: the burn is the boss's cast at the character (46394's row aims it at the unit target: the realm does not run
/// a character's own triggered casts) and its spreading is this port's 1 s check of the burning characters, not 45151's
/// area; the stomp's burn removal runs on the port's SpellHitTarget instead of the spell_scripts row.
/// 4.1536: at death Madrigosa's ACTION_SPAWN_FELMYST (her Summon Felblaze 45069 60 s later, see local_boss_ports_swp2.inc).
struct PortBrutallus : LocalBossAI {
    enum : uint32_t { kMeteorSlash=45150, kBurnDamage=46394, kStomp=45185, kBerserk=26662, kDualWield=42459, kDeathCloud=45884,
                      kMadrigosa=24895 };
    enum : uint8_t { kYellAggro=5, kYellKill=6, kYellLove=7, kYellBerserk=8, kYellDeath=9 };
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        doCastSelf(kDualWield,true);
    }
    void justEngagedWith(uint64_t who) override {
        if(auto* m=creatureUnit(who);m&&m->entry==kMadrigosa)return;
        talk(kYellAggro);
        LocalBossAI::justEngagedWith(who);
        scheduler.schedule(6u*60000u,[this](LocalTaskContext&){doCastSelf(kBerserk,true);talk(kYellBerserk);}) // ScheduleEnrageTimer
                 .schedule(11000,[this](LocalTaskContext& c){doCastVictim(kMeteorSlash);c.repeat(12000);})
                 .schedule(30000,[this](LocalTaskContext& c){doCastVictim(kStomp);talk(kYellLove);c.repeat(30000);})
                 .schedule(20000,[this](LocalTaskContext& c){
                     // SelectTarget(Random, 0, 100 yd, playerOnly, withTank, -SPELL_BURN_DAMAGE): spell_brutallus_burn's cast.
                     if(const uint64_t t=selectTarget(Select::Random,0,100.f,true,true,-int32_t(kBurnDamage)))doCast(t,kBurnDamage,true);
                     c.repeat(20000);})
                 .schedule(1000,[this](LocalTaskContext& c){spreadBurn();c.repeat(1000);});
    }
    /// Burn's EFFECT_1 tick (45151 every 1 s, TARGET_UNIT_SRC_AREA_ALLY 7 yd around the holder): each character there without
    /// the burn gets it.
    void spreadBurn() {
        std::vector<uint64_t> burning,catching;
        for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&unitHasAura(p->guid,kBurnDamage))
            burning.push_back(p->guid);
        for(const auto holder:burning) {
            float hx,hy,hz;if(!unitPosition(holder,hx,hy,hz))continue;
            for(auto* p:players()) {
                if(!p||p->dead||!p->health||p->mapId!=me().mapId||p->instanceId!=me().instanceId||p->guid==holder)continue;
                if(distance2(p->x,p->y,p->z,hx,hy,hz)>7.f*7.f||unitHasAura(p->guid,kBurnDamage))continue;
                if(std::find(catching.begin(),catching.end(),p->guid)==catching.end())catching.push_back(p->guid);
            }
        }
        for(const auto id:catching)doCast(id,kBurnDamage,true);
    }
    void spellHitTarget(uint64_t target,uint32_t spell) override {
        if(spell==kStomp)removeAuraFromPlayer(target,kBurnDamage); // spell_scripts (45185): SCRIPT_COMMAND_REMOVE_AURA 46394
    }
    void killedUnit(uint64_t victim) override {talk(kYellKill,victim);}
    void justDied(uint64_t killer) override {
        LocalBossAI::justDied(killer);
        talk(kYellDeath);
        doCastAOE(kDeathCloud,true);
        if(auto* m=g.swpInstanceCreature(me(),kMadrigosa))doActionOf(*m,2); // ACTION_SPAWN_FELMYST
    }
};

// port 24895 npc_madrigosa EasternKingdoms/SunwellPlateau/boss_brutallus.cpp
/// 4.1529 npc_madrigosa (NullCreatureAI): dead-looking until at_sunwell_madrigosa (area trigger 4853, once, Brutallus not done)
/// starts her scene; hidden once Brutallus is done. The scene: she appears and flies in (1477.94, 643.22, 21.21), freezes and
/// breathes at Brutallus (her first line), her second line, his intro line, the fight emotes, lift-off, her third line and
/// the frostbolts while he answers with his flame ring, his ice-break line, her landing and fourth line (Encapsulate), Brutallus
/// lifted 30 yd away and 15 yd up for 10 s, his charge line and fall, her last line as she dies, his kill-Madrigosa and taunt
/// lines, then Brutallus aggressive again at full health and evading home.
/// 4.1536: Break Ice's ice barrier (188119, spell_madrigosa_deactivate_barrier: GO_STATE_ACTIVE) opens with her last
/// scene step (the spell itself is still not cast). ACTION_SPAWN_FELMYST (2, from Brutallus's death): 60 s later Summon
/// Felblaze (45069: Felmyst 25038 at her position - the port's summon, the spell's caster-position summon) and her despawn
/// (here: she stays hidden). instance_sunwell_plateau's Load (3 s after load, Brutallus done and Felmyst not: Madrigosa's
/// 45069) is her reset's check: Brutallus done, Felmyst not done and none alive - Felmyst summoned 3 s later.
/// Deviations: the scene's spells (Freeze 46609, Frost Breath 45065, Frost Blast 44872, Frostbolt 44843, Encapsulate 44883,
/// Brutallus's Flame Ring 44873, Fel Fireball 44844, Charge 44884 and Break Ice 46637 with spell_madrigosa_deactivate_barrier)
/// are refused or visual and not cast; the emote states, the take-off and landing
/// emotes, her dead stand state and dynamic flags and the NearTeleportTo before the scene are not carried; Brutallus is
/// moved by point moves (no disable-gravity flight or fall).
struct PortMadrigosa : LocalCreatureAI {
    enum : uint32_t { kBrutallus=24882 };
    enum : uint8_t { kSay1=0, kSay2=1, kSay3=2, kSay4=3, kSay5=4 };
    enum : uint8_t { kBrutIntro=0, kBrutBreakIce=1, kBrutCharge=2, kBrutKillMadrigosa=3, kBrutTaunt=4 };
    enum : int32_t { kActionStartEvent=1, kActionSpawnFelmyst=2 };
    static constexpr uint32_t kFelmyst=25038,kIceBarrier=188119;
    static constexpr uint32_t kDataBrutallus=1;
    bool started=false,felmystPending=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        if(bossState(kDataBrutallus)!=kLocalBossDone)return;
        setVisible(false);
        // instance_sunwell_plateau::Load: Felmyst again when Brutallus is done and she is not.
        if(bossState(2)!=kLocalBossDone&&!g.swpInstanceCreature(me(),kFelmyst,true))summonFelmyst(3000);
    }
    /// SPELL_SUMMON_FELBLAZE 45069 after `ms` (once at a time).
    void summonFelmyst(uint32_t ms) {
        if(felmystPending)return;
        felmystPending=true;
        scheduler.schedule(ms,[this](LocalTaskContext&){
            felmystPending=false;
            if(bossState(2)==kLocalBossDone||g.swpInstanceCreature(me(),kFelmyst,true))return;
            summon(kFelmyst,me().x,me().y,me().z,me().orientation,kLocalSummonManual,0);
        });
    }
    void justEngagedWith(uint64_t) override {}
    void updateAI(uint32_t diff) override {scheduler.update(diff);}
    LocalRealmNpc* brutallus(){return findNearestCreature(kBrutallus,300.f);}
    void doAction(int32_t action) override {
        if(action==kActionSpawnFelmyst){summonFelmyst(60000);return;}
        if(action!=kActionStartEvent||started)return;
        started=true;
        scheduler.schedule(2000,[this](LocalTaskContext&){ // EVENT_MAD_1
                setVisible(true);
                if(auto* b=brutallus())b->npcReactState=0; // REACT_PASSIVE
                movePoint(1,1477.94f,643.22f,21.21f);})
            .schedule(6000,[this](LocalTaskContext&){talk(kSay1);})                                            // EVENT_MAD_2
            .schedule(14000,[this](LocalTaskContext&){talk(kSay2);})                                           // EVENT_MAD_3
            .schedule(21000,[this](LocalTaskContext&){if(auto* b=brutallus())talkBy(*b,kBrutIntro);})          // EVENT_MAD_4
            .schedule(40000,[this](LocalTaskContext&){talk(kSay3);})                                           // EVENT_MAD_7
            .schedule(51000,[this](LocalTaskContext&){if(auto* b=brutallus())talkBy(*b,kBrutBreakIce);})       // EVENT_MAD_9
            .schedule(59500,[this](LocalTaskContext&){talk(kSay4);})                                           // EVENT_MAD_13
            .schedule(61500,[this](LocalTaskContext&){                                                          // EVENT_MAD_14
                if(auto* b=brutallus())g.npcMovePoint(*b,0,b->x,b->y-30.f,b->z+15.f);})
            .schedule(71500,[this](LocalTaskContext&){                                                          // EVENT_MAD_15
                if(auto* b=brutallus()){g.npcMovePoint(*b,0,b->homeX,b->homeY,b->homeZ);talkBy(*b,kBrutCharge);}})
            .schedule(74600,[this](LocalTaskContext&){talk(kSay5);})                                           // EVENT_MAD_18
            .schedule(80600,[this](LocalTaskContext&){if(auto* b=brutallus())talkBy(*b,kBrutKillMadrigosa);})  // EVENT_MAD_19
            .schedule(87600,[this](LocalTaskContext&){                                                          // EVENT_MAD_20
                setUnitFlag(kLocalUnitFlagNonAttackable,true);setFaction(35); // FACTION_FRIENDLY
                setGoState(findNearestGameObject(kIceBarrier,300.f),0); // Break Ice: the ice barrier GO_STATE_ACTIVE
                if(auto* b=brutallus())talkBy(*b,kBrutTaunt);})
            .schedule(91600,[this](LocalTaskContext&){                                                          // EVENT_MAD_21
                if(auto* b=brutallus()){b->npcReactState=2;b->health=b->maxHealth;enterEvadeModeOf(*b);}});
    }
};
