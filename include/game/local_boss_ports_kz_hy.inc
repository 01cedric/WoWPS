// raid block: the rest of Karazhan, Hyjal's Archimonde, Zul'Aman and the Temple of Ahn'Qiraj.

// ---------------------------------------------------------------- 4.1526 Temple of Ahn'Qiraj: Princess Huhuran

// port 15509 boss_huhuran Kalimdor/TempleOfAhnQiraj/boss_huhuran.cpp
/// 4.1526 boss_huhuran (BossAI, DATA_HUHURAN). Engaged: Frenzy on herself at 12-21 s (repeat 12-21 s) with its emote; Wyvern
/// Sting around her at 25-43 s (repeat; SPELLVALUE_MAX_TARGETS 10 = its MaxAffectedTargets, the nearest ten:
/// spell_huhuran_poison_bolt - kLocalNpcNearestTargetSpells); Acid Spit at the victim at 1-20 s (repeat); Noxious Poison at
/// a random target within 100 yd at 10-22 s (repeat); the hard enrage at 5 minutes. Below 30 % health (DamageTaken, the
/// health before the hit): Berserk on herself, its emote, and no more Frenzy. The hard enrage casts Berserk once (Frenzy
/// cancelled), then Poison Bolt around her every 2 s. Frenzy and Berserk carry the periodic Poison Bolt (26052) at the
/// fifteen nearest enemies (spell_huhuran_poison_bolt). Wyvern Sting's dispel makes her cast Wyvern Sting 26233 for 3001
/// at the holder (spell_huhuran_wyvern_sting: mechanism kind 1, flags 4).
/// Deviations: the berserk emote is creature text group 1 ("goes into a berserker rage!") - the reference's
/// me->TextEmote(EMOTE_BERSERK) passes the enum value 1 as a broadcast text id. m_CombatDistance (90 yd) isn't carried.
struct PortHuhuran : LocalBossAI {
    enum : uint32_t { kFrenzy=26051, kBerserk=26068, kNoxiousPoison=26053, kWyvernSting=26180, kAcidSpit=26050,
                      kPoisonBolt=26052 };
    enum : uint8_t { kEmoteFrenzy=0, kEmoteBerserk=1 };
    bool berserk=false, hardEnrage=false;
    uint32_t frenzyTask=0;
    using LocalBossAI::LocalBossAI;
    void reset() override {LocalBossAI::reset();berserk=false;hardEnrage=false;}
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        scheduleFrenzy(12000+urand(0,9000));
        scheduler.schedule(25000,43000,[this](LocalTaskContext& c){doCastSelf(kWyvernSting,true);c.repeat(25000+urand(0,18000));})
                 .schedule(1000,20000,[this](LocalTaskContext& c){doCastVictim(kAcidSpit);c.repeat(1000+urand(0,19000));})
                 .schedule(10000,22000,[this](LocalTaskContext& c){doCastRandomTarget(kNoxiousPoison,0,100.f,true,true);c.repeat(10000+urand(0,12000));})
                 .schedule(300000,[this](LocalTaskContext& c){
                     if(!hardEnrage){doCastSelf(kBerserk,true);cancelFrenzy();hardEnrage=true;}
                     else doCastAOE(kPoisonBolt);
                     c.repeat(2000);});
    }
    void scheduleFrenzy(uint32_t first) {
        frenzyTask=++frenzyTaskSerial;const uint32_t mine=frenzyTask;
        scheduler.schedule(first,[this,mine](LocalTaskContext& c){
            if(mine!=frenzyTask)return; // events.CancelEvent(EVENT_FRENZY)
            doCastSelf(kFrenzy,true);talk(kEmoteFrenzy,me().guid);c.repeat(12000+urand(0,9000));});
    }
    void cancelFrenzy(){frenzyTask=0;}
    uint32_t frenzyTaskSerial=0;
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalBossAI::damageTaken(attacker,damage);
        if(!berserk&&healthBelowPct(30)) {
            doCastSelf(kBerserk,true);talk(kEmoteBerserk,me().guid);cancelFrenzy();berserk=true;
        }
    }
};

// ---------------------------------------------------------------- 4.1526 Temple of Ahn'Qiraj: Ouro

// port 15957 npc_ouro_spawner Kalimdor/TempleOfAhnQiraj/boss_ouro.cpp
/// 4.1526 npc_ouro_spawner. MoveInLineOfSight: a player within 40 yd, Ouro not in progress and not present - Summon Ouro
/// (26061) at itself, once. JustSummoned(Ouro): Ouro in combat with the zone, the spawner despawns.
/// Deviation: Dirt Mound Passive (26092) is a server-side spell the client data doesn't carry; not cast.
struct PortOuroSpawner : LocalCreatureAI {
    enum : uint32_t { kSummonOuro=26061, kOuro=15517 };
    static constexpr uint32_t kBossOuro=8;
    bool hasSummoned=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {hasSummoned=false;}
    void moveInLineOfSight(uint64_t who) override {
        if(hasSummoned||!playerUnit(who)||!withinDist(who,40.f))return;
        if(bossState(kBossOuro)!=kLocalBossInProgress&&creaturesWithEntry(kOuro).empty()){doCastSelf(kSummonOuro);hasSummoned=true;}
    }
    void justSummoned(LocalRealmNpc& s) override {
        if(s.entry!=kOuro)return;
        doZoneInCombat(&s);
        despawnOrUnsummon(me());
    }
};

// port 15517 boss_ouro Kalimdor/TempleOfAhnQiraj/boss_ouro.cpp
/// 4.1526 boss_ouro (BossAI, DATA_OURO). Rooted, no combat movement. Engaged (Emerge): Birth, the sandworm base, Ground
/// Rupture at every hostile unit within 10 yd; Sand Blast around him at 20 s (repeat; the hit units' threat wiped -
/// SpellHitTarget) with the target set to the top threat for 3 s; Sweep at the victim at 22 s (repeat); Submerge at 90 s;
/// from 3 s a 1 s check - ten checks in a row without the victim in melee range submerge him. Submerge: passive, not
/// selectable, Ouro Submerge Visual, the sandworm base used and gone 6 s later, Summon Ouro Mounds, Summon Ouro (the aura
/// 26642) on a random Dirt Mound within 200 yd with his health, despawn 1 s later. Below 20 % (DamageTaken): Berserk, the
/// phase transition cancelled, Boulder at a random target every 1 s while no player is in melee range, Summon Ouro Mounds
/// every 20 s. EnterEvadeMode with an empty threat list: the submerge visual, despawn 1 s later, FAIL, the base gone.
/// Deviations: Summon Sandworm Base (26133) is a server-side spell; the port places the base object (180795) at himself.
/// Ouro Submerge Visual's ACTIVATE_OBJECT (26063 EFFECT_1, misc 15) is dropped from the row - the port uses the base
/// itself, as Submerge does. CanAIAttack's melee-range limit is the rooted chase's own reach. Sand Blast's SetTarget on the
/// top threat for 3 s (a facing change the realm doesn't show) is not kept.
struct PortOuro : LocalBossAI {
    enum : uint32_t { kSweep=26103, kSandBlast=26102, kGroundRupture=26100, kBerserk=26615, kBoulder=26616,
                      kSubmergeVisual=26063, kBirth=26586, kSummonOuroMounds=26058, kSummonOuroAura=26642,
                      kDirtMound=15712, kSandwormBase=180795 };
    static constexpr uint8_t kGroupEmerged=0, kGroupTransition=1;
    static constexpr uint32_t kDataOuroHealth=0;
    bool enraged=false, submerged=false; uint8_t submergeMelee=0;
    using LocalBossAI::LocalBossAI;
    void initializeAI() override {setCombatMovement(false);holdChase(true);reset();}
    void reset() override {
        if(const auto* b=instanceBoss())setBossState(b->bossId,kLocalBossNotStarted);
        scheduler.cancelAll();submergeMelee=0;submerged=false;enraged=false;
    }
    bool playerInMelee(){return victim()&&withinMeleeRange(victim());}
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalBossAI::damageTaken(attacker,damage);
        if(healthBelowPctDamaged(20,damage)&&!enraged) {
            doCastSelf(kBerserk,true);enraged=true;
            scheduler.cancelGroup(kGroupTransition);
            scheduler.schedule(1000,[this](LocalTaskContext& c){
                if(!playerInMelee())if(const uint64_t t=selectTarget(Select::Random,0,0.f,true))castSpell(t,kBoulder);
                c.repeat(1000);})
                     .schedule(20000,[this](LocalTaskContext& c){doCastSelf(kSummonOuroMounds,true);c.repeat(20000);});
        }
    }
    void submerge() {
        if(enraged||submerged)return;
        setReactState(0);setUnitFlag(kLocalUnitFlagNotSelectable|kLocalUnitFlagNonAttackable,true);
        submergeMelee=0;submerged=true;
        doCastSelf(kSubmergeVisual);
        scheduler.cancelGroup(kGroupEmerged);scheduler.cancelGroup(kGroupTransition);
        if(const auto* base=findNearestGameObject(kSandwormBase,10.f))setGoState(base,0); // base->Use(me); despawn 6 s
        doCastSelf(kSummonOuroMounds,true);
        auto mounds=creaturesWithEntryInRange(kDirtMound,200.f);
        std::erase_if(mounds,[](const LocalRealmNpc* m){return !m||m->dead;});
        if(!mounds.empty()) {
            auto* mound=mounds[urand(0,uint32_t(mounds.size()-1))];
            addAura(kSummonOuroAura,mound->guid);
            setDataOn(*mound,kDataOuroHealth,uint32_t(std::min<uint64_t>(me().health,0xffffffffu)));
        }
        scheduler.schedule(1000,[this](LocalTaskContext&){despawnOrUnsummon(me());});
    }
    void castGroundRupture(){for(auto* p:players())if(p&&!p->dead&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&withinDist(p->guid,10.f))castSpell(p->guid,kGroundRupture,true);}
    void spellHitTarget(uint64_t target,uint32_t spell) override {if(spell==kSandBlast&&target)modifyThreatByPercent(target,-100);}
    void emerge() {
        doCastSelf(kBirth);
        summonGameObject(kSandwormBase,me().x,me().y,me().z,me().orientation,0);
        setReactState(2);
        castGroundRupture();
        scheduler.scheduleGroup(20000,kGroupEmerged,[this](LocalTaskContext& c){doCastAOE(kSandBlast);c.repeat(20000);})
                 .scheduleGroup(22000,kGroupEmerged,[this](LocalTaskContext& c){doCastVictim(kSweep);c.repeat(22000);})
                 .scheduleGroup(90000,kGroupTransition,[this](LocalTaskContext&){submerge();})
                 .scheduleGroup(3000,kGroupTransition,[this](LocalTaskContext& c){
                     if(enraged)return;
                     if(!playerInMelee()&&!submerged){if(submergeMelee<10)++submergeMelee;else{submerge();submergeMelee=0;}}
                     else submergeMelee=0;
                     if(!submerged)c.repeat(1000);});
    }
    void enterEvadeMode() override {
        if(engaged())return;
        doCastSelf(kSubmergeVisual);
        if(const auto* b=instanceBoss())setBossState(b->bossId,kLocalBossFail);
        if(const auto* base=findNearestGameObject(kSandwormBase,200.f))setGoState(base,0);
        scheduler.cancelAll();
        scheduler.schedule(1000,[this](LocalTaskContext&){despawnOrUnsummon(me());});
    }
    void justEngagedWith(uint64_t who) override {emerge();LocalBossAI::justEngagedWith(who);}
    void updateAI(uint32_t diff) override {
        updateVictim();
        scheduler.update(diff);
        doMeleeAttackIfReady();
    }
};

// port 15712 npc_dirt_mound Kalimdor/TempleOfAhnQiraj/boss_ouro.cpp
/// 4.1526 npc_dirt_mound. Reset: Dream Fog and Quake on itself. Engaged: the zone in combat; Summon Ouro Scarabs at 30 s and
/// despawn 1 s later; from 100 ms (repeat 5-10 s) the threat list reset and a random player within 200 yd chased with
/// 1000000 threat. SetData(OURO_HEALTH) keeps the submerged Ouro's health for the Ouro its Summon Ouro aura brings
/// (JustSummoned: zone in combat, that health). EnterEvadeMode: FAIL, the base gone, despawn.
/// Deviations: Dirt Mound Passive (26092) is server-side and not cast; LowerPlayerDamageReq isn't carried.
struct PortDirtMound : LocalCreatureAI {
    enum : uint32_t { kSummonScarabs=26060, kQuake=26093, kDreamFog=24780, kOuro=15517, kSandwormBase=180795 };
    static constexpr uint32_t kBossOuro=8;
    uint32_t ouroHealth=0;
    LocalTaskScheduler sched;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {sched.cancelAll();sched.setRandom([this](uint32_t a,uint32_t b){return urand(a,b);});doCastSelf(kDreamFog,true);doCastSelf(kQuake,true);}
    void justSummoned(LocalRealmNpc& s) override {
        if(s.entry!=kOuro)return;
        doZoneInCombat(&s);
        if(ouroHealth)s.health=std::min<uint64_t>(ouroHealth,s.maxHealth);
    }
    void setData(uint32_t type,uint32_t data) override {if(type==0)ouroHealth=data;}
    void justEngagedWith(uint64_t) override {
        doZoneInCombat();
        sched.schedule(30000,[this](LocalTaskContext&){doCastSelf(kSummonScarabs,true);sched.schedule(1000,[this](LocalTaskContext&){despawnOrUnsummon(me());});})
             .schedule(100,[this](LocalTaskContext& c){chaseNewTarget();c.repeat(5000+urand(0,5000));});
    }
    void chaseNewTarget() {
        resetAllThreat();
        if(const uint64_t t=selectTarget(Select::Random,0,200.f,true)){addThreat(t,1000000);attackStart(me(),t);}
    }
    void updateAI(uint32_t diff) override {if(!updateVictim())return;sched.update(diff);doMeleeAttackIfReady();}
    void enterEvadeMode() override {
        setBossState(kBossOuro,kLocalBossFail);
        if(const auto* base=findNearestGameObject(kSandwormBase,200.f))setGoState(base,0);
        despawnOrUnsummon(me());
    }
};
