// boss ports: Zul'Gurub's High Priestess Jeklik, High
// Priestess Mar'li, Jin'do the Hexxer, High Priestess Arlokk and Hakkar with their adds (map 309, plus go_gong_of_bethekk), and
// Magisters' Terrace's Priestess Delrissa with her eight possible companions and Kael'thas Sunstrider (map 585). Each port follows
// its pinned source (`// port <entry> <script> <source>`; tools/local_realm/creature_ports.json) at normal difficulty: the
// IsHeroic() branches (Delrissa's Medallion of Immunity, Kael'thas' Shock Barrier and Pyroblast) and achievement bookkeeping are
// left out. The encounter states, doors and stored creatures are the generated instance tables. The Slave Pens' Quagmirran
// and Rokmar the Crackler are not ported: they already run as translated SmartAI (boss_script_translations.json).
//
// Spells the generator refuses are carried by the ports, each named where it is: the damage of a refused spell is dealt as that
// spell's damage (osony::carriedDamage: the spell's school and its Spell.dbc base points and die sides), at the targets its
// implicit targets would pick, with no aura, knockback or visual of its own; a refused summon spell becomes a direct summon of
// the creature it would summon, at the place it would summon it.

struct p16b { // a struct: these helpers are members of LocalGameplay::Impl
/// The nearest `count` placed objects of `entry` around a point that are not in `used` (object area target selection sorted by
/// distance and cut to MaxAffectedTargets, spell_hatch_eggs).
static std::vector<const LocalGameObject*> nearestObjects(LocalCreatureAI& ai,uint32_t entry,float range,size_t count,const std::vector<uint64_t>& used) {
    std::vector<std::pair<float,const LocalGameObject*>> found;
    const auto& m=ai.me();
    for(const auto* o:ai.g.content->instanceObjectsNear(m.mapId,m.x,m.y,range)) {
        if(o->entry!=entry||std::find(used.begin(),used.end(),uint64_t(o->id))!=used.end())continue;
        found.push_back({distance2(m.x,m.y,m.z,o->x,o->y,o->z),o});
    }
    std::sort(found.begin(),found.end(),[](const auto& a,const auto& b){return a.first<b.first;});
    std::vector<const LocalGameObject*> out;
    for(const auto& f:found){if(out.size()>=count)break;out.push_back(f.second);}
    return out;
}
/// Heal a creature by `amount`, capped at its maximum health (a refused SPELL_EFFECT_HEAL carried by the port).
static void healCreature(LocalRealmNpc& m,uint32_t amount){if(!m.dead)m.health=std::min<uint32_t>(m.maxHealth,m.health+amount);}
};

// ================================================================ Zul'Gurub

struct zgdata {
static constexpr uint32_t kMap=309;
static constexpr uint32_t kBossJeklik=0,kBossVenoxis=1,kBossMarli=2,kBossArlokk=3,kBossThekal=4,kBossHakkar=5;
static constexpr uint32_t kJeklik=14517,kBatrider=14750,kBloodseekerBat=11368,kMarli=14510,kSpawnOfMarli=15041,kSpiderEggs=179985,
                          kJindo=11380,kBrainWashTotem=15112,kHealingWard=14987,kShadeOfJindo=14986,kArlokk=14515,
                          kPantherTrigger=15091,kZulianProwler=15101,kGong=180526,kHakkar=14834;
};

// port 14517 boss_jeklik EasternKingdoms/ZulGurub/boss_jeklik.cpp
/// 4.1599 boss_jeklik (BossAI). Reset: home at her cave spot, passive and without combat movement, Green Channeling. Engaged: her
/// aggro line, the zone in combat, the channel gone, Bat Form and her intro flight (path 145170); at its end she fights: Charge at
/// the nearest target 8 yd or more away at 10-20 s (15-30 s), Pierce Armor, Blood Leech and Sonic Burst at her victim at 5-15 s
/// (20-30, 10-20, 20-30 s), Swoop at her victim at 20 s (20-30 s), six Bloodseeker Bats at a random target at 30 s (30 s, with her
/// emote). At 50 %: Bat Form ends, the threat is reset and phase two runs: Curse of Blood at 5-15 s (25-30 s), Psychic Scream at
/// her victim at 25-35 s (35-45 s), Shadow Word: Pain at a random character at 10-15 s (12-18 s), Mind Flay at her victim at 10-30 s
/// (20-40 s), Greater Heal on herself at 25 s (25 s, her emote, her casts interrupted), and her bat riders (two at most, the second
/// 10-15 s after the first, with her line). Evading despawns her (5 s, DespawnOnEvade). Her death line.
/// Deviations: Mind Flay 23953 is refused (its channel): the port deals its 325 shadow every second for 3 s at her victim, no
/// slow. The flight has no hover (SetDisableGravity): the path heights carry it. If the intro path never reports its end (it is
/// a two-point path) her fight still starts 15 s after the pull. The DespawnOnEvade respawn is the creature's own respawn.
struct PortJeklik : LocalBossAI {
    enum : uint32_t { kGreenChanneling=13540, kBatForm=23966, kPierceArmor=12097, kBloodLeech=22644, kCharge=22911, kSonicBurst=23918,
                      kSwoop=23919, kCurseOfBlood=16098, kPsychicScream=22884, kShadowWordPain=23952, kMindFlay=23953, kGreaterHeal=23954 };
    enum : uint32_t { kPathIntro=145170 };
    enum : uint8_t { kSayAggro=0, kSayCallRiders=1, kSayDeath=2, kEmoteSummonBats=3, kEmoteGreatHeal=4, kPhaseOne=1, kPhaseTwo=2 };
    static constexpr float kSpawnBat[6][4]={{-12291.6220f,-1380.2640f,144.8304f,5.483f},{-12289.6220f,-1380.2640f,144.8304f,5.483f},
        {-12293.6220f,-1380.2640f,144.8304f,5.483f},{-12291.6220f,-1380.2640f,144.8304f,5.483f},{-12289.6220f,-1380.2640f,144.8304f,5.483f},
        {-12293.6220f,-1380.2640f,144.8304f,5.483f}};
    static constexpr float kSpawnBatRider[3]={-12301.689f,-1371.2921f,145.09244f};
    static constexpr float kCaveHome[4]={-12291.9f,-1380.08f,144.902f,2.28638f};
    uint8_t batRiders=0;bool fighting=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        auto& m=me();m.homeX=kCaveHome[0];m.homeY=kCaveHome[1];m.homeZ=kCaveHome[2];
        setReactState(0);setCombatMovement(false);
        batRiders=0;fighting=false;
        doCastSelf(kGreenChanneling,true);
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        talk(kSayAggro);
        doZoneInCombat();
        removeAurasDueToSpell(kGreenChanneling);
        doCastSelf(kBatForm,true);
        moveWaypoint(kPathIntro,false);
        scheduler.schedule(15000,[this](LocalTaskContext&){startFight();}); // the fallback named above
    }
    void pathEndReached(uint32_t path) override {if(path==kPathIntro)startFight();}
    void mindFlay() {
        const uint64_t t=me().targetGuid;
        for(uint32_t i=1;i<=3;++i)scheduler.schedule(1000*i,[this,t](LocalTaskContext&){
            if(auto* p=playerUnit(t))osony::carriedDamage(*this,*p,kMindFlay,32,325,325);
        });
    }
    void startFight() {
        if(fighting)return;
        fighting=true;
        setCombatMovement(true);setReactState(2);moveChase();
        scheduler.scheduleGroup(10000,20000,kPhaseOne,[this](LocalTaskContext& c){
            if(const uint64_t t=selectTarget(Select::MinDistance,0,-8.f,false,false)){doCast(t,kCharge);attackStart(me(),t);}
            c.repeat(15000,30000);
        });
        scheduler.scheduleGroup(5000,15000,kPhaseOne,[this](LocalTaskContext& c){doCastVictim(kPierceArmor);c.repeat(20000,30000);});
        scheduler.scheduleGroup(5000,15000,kPhaseOne,[this](LocalTaskContext& c){doCastVictim(kBloodLeech);c.repeat(10000,20000);});
        scheduler.scheduleGroup(5000,15000,kPhaseOne,[this](LocalTaskContext& c){doCastVictim(kSonicBurst);c.repeat(20000,30000);});
        scheduler.scheduleGroup(20000,kPhaseOne,[this](LocalTaskContext& c){doCastVictim(kSwoop);c.repeat(20000,30000);});
        scheduler.scheduleGroup(30000,kPhaseOne,[this](LocalTaskContext& c){
            talk(kEmoteSummonBats);
            if(const uint64_t t=selectTarget(Select::Random,0))
                for(const auto& s:kSpawnBat)if(auto* bat=summon(zgdata::kBloodseekerBat,s[0],s[1],s[2],s[3],kLocalSummonTimedOutOfCombat,15000))attackStart(*bat,t);
            c.repeat(30000);
        });
        scheduleHealthCheck({50},[this]{phaseTwo();});
    }
    void phaseTwo() {
        removeAurasDueToSpell(kBatForm);
        resetAllThreat();
        scheduler.cancelGroup(kPhaseOne);
        scheduler.scheduleGroup(5000,15000,kPhaseTwo,[this](LocalTaskContext& c){doCastSelf(kCurseOfBlood);c.repeat(25000,30000);});
        scheduler.scheduleGroup(25000,35000,kPhaseTwo,[this](LocalTaskContext& c){doCastVictim(kPsychicScream);c.repeat(35000,45000);});
        scheduler.scheduleGroup(10000,15000,kPhaseTwo,[this](LocalTaskContext& c){doCastRandomTarget(kShadowWordPain,0,0.f,true);c.repeat(12000,18000);});
        scheduler.scheduleGroup(10000,30000,kPhaseTwo,[this](LocalTaskContext& c){mindFlay();c.repeat(20000,40000);});
        scheduler.scheduleGroup(25000,kPhaseTwo,[this](LocalTaskContext& c){talk(kEmoteGreatHeal);interruptNonMeleeSpells();doCastSelf(kGreaterHeal);c.repeat(25000);});
        scheduler.scheduleGroup(10000,kPhaseTwo,[this](LocalTaskContext& c){
            if(!engaged()||batRiders>=2)return;
            talk(kSayCallRiders);
            if(summon(zgdata::kBatrider,kSpawnBatRider[0],kSpawnBatRider[1],kSpawnBatRider[2],0.f,kLocalSummonTimedOutOfCombat,0))++batRiders;
            if(batRiders==1)c.repeat(10000,15000);
        });
    }
    void enterEvadeMode() override {
        LocalBossAI::enterEvadeMode();
        auto& m=me();m.npcDespawnPending=true;m.npcDespawnDelayMs=5000; // DespawnOnEvade(5s)
    }
    void justDied(uint64_t killer) override {LocalBossAI::justDied(killer);talk(kSayDeath);}
};

// port 14750 npc_batrider EasternKingdoms/ZulGurub/boss_jeklik.cpp
/// 4.1599 npc_batrider (CreatureAI). Summoned by Jeklik (boss mode): unselectable, not attackable, immune to creatures, passive,
/// flying its loop (path 147500, restarted whenever it stops); engaged it throws Liquid Fire at a random target every 8 s (first
/// at 2 s). Otherwise (trash mode): defensive, Thrash passive at reset; engaged Demoralizing Shout at 1 s, Battle Command at 8 s
/// (25 s), Infected Bite at its victim at 6.5 s (8 s); below 30 % its timers end and it drinks Unstable Concoction.
/// Deviations: Throw Liquid Fire 23970 is refused (spell_batrider_bomb: its script effect makes the target cast Summon Liquid Fire
/// 23971, whose object the realm does not place): the port deals its 875-1125 fire at the target, no fire patch. A boss-mode
/// rider is engaged by Jeklik's zone combat (its own CreatureAI has no attack of its own while passive).
struct PortBatrider : LocalCreatureAI {
    enum : uint32_t { kThrowLiquidFire=23970, kDemoShout=23511, kBattleCommand=5115, kInfectedBite=16128, kPassiveThrash=8876,
                      kUnstableConcoction=24024, kPathLoop=147500 };
    bool bossMode=false,concocted=false;
    using LocalCreatureAI::LocalCreatureAI;
    void isSummonedBy(uint64_t summoner) override {
        const auto* s=creatureUnit(summoner);
        if(!s||s->entry!=zgdata::kJeklik)return;
        bossMode=true;
        setUnitFlag(kLocalUnitFlagNotSelectable|kLocalUnitFlagNonAttackable|kLocalUnitFlagImmuneToNpc,true);
        setReactState(0);
        moveWaypoint(kPathLoop,true);
    }
    void reset() override {
        scheduler.cancelAll();concocted=false;
        if(!bossMode)doCastSelf(kPassiveThrash);
    }
    void justEngagedWith(uint64_t) override {
        if(bossMode) {
            scheduler.schedule(2000,[this](LocalTaskContext& c){
                if(const uint64_t t=selectTarget(Select::Random,0,0.f,true))if(auto* p=playerUnit(t))osony::carriedDamage(*this,*p,kThrowLiquidFire,4,875,1125);
                c.repeat(8000);
            });
            return;
        }
        scheduler.schedule(1000,[this](LocalTaskContext&){doCastSelf(kDemoShout);});
        scheduler.schedule(8000,[this](LocalTaskContext& c){doCastSelf(kBattleCommand);c.repeat(25000);});
        scheduler.schedule(6500,[this](LocalTaskContext& c){doCastVictim(kInfectedBite);c.repeat(8000);});
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalCreatureAI::damageTaken(attacker,damage);
        if(!bossMode&&!concocted&&healthBelowPctDamaged(30,damage)){concocted=true;scheduler.cancelAll();doCastSelf(kUnstableConcoction);}
    }
    void updateAI(uint32_t diff) override {
        if(bossMode) {
            if(me().npcMotion!=2)moveWaypoint(kPathLoop,true);
            scheduler.update(diff);
            return;
        }
        if(!updateVictim())return;
        scheduler.update(diff);
        if(casting())return;
        doMeleeAttackIfReady();
    }
};

// port 14510 boss_marli EasternKingdoms/ZulGurub/boss_marli.cpp
/// 4.1599 boss_marli (BossAI). Reset: back to troll form, her spider eggs back. Engaged: her aggro line; 1 s later the four nearest
/// eggs hatch (Hatch Eggs, with her line 0.5 s later), Thrash at her victim at 4-6 s (10-20 s), and the troll phase: Poison Volley
/// at her victim at 15 s (10-20 s), Drain Life at a random target at 30 s (20-50 s), one more egg at 30 s (20 s), Enlarge on every
/// friend within 100 yd missing it at 10-20 s (20-40 s); after 1 min the spider phase: her line, Spider Form, +35 % weapon damage,
/// Enveloping Webs at 5 s (15-20 s; the webbed characters' threat wiped) and 0.5 s later a charge at a random mana user not in
/// melee range, Corrosive Poison at her victim at 1 s (25-35 s), Poison Shock at a random target at 5-10 s (10 s); after 1 min back
/// to troll form (Transform Back, her line). Her death line.
/// Deviations: Hatch Eggs 24083, Hatch Spider Egg 24082 (refused summon/object effects) - the port summons a Spawn of Mar'li at
/// each chosen egg (the four nearest, then the nearest one each time), and a used egg is not used again until she resets (no
/// egg despawn or respawn shown). Spider Form 24084 (spell_marli_transform) is refused: no model or equipment change, the
/// +35 % weapon damage is kept as a 1.35 factor on her melee swings (damage taken by her victims is not changed - the
/// realm's creature melee has no per-encounter modifier, so this part is not carried). Enveloping Webs 24110 is refused: its
/// root is not applied, the threat of every character within 10 yd is wiped. Drain Life 24300 is refused: 500 shadow every
/// second for 7 s at the target, no heal. "Mana user" is read from the character's mana pool.
struct PortMarli : LocalBossAI {
    enum : uint32_t { kCharge=22911, kCorrosivePoison=24111, kPoisonShock=24112, kPoisonVolley=24099, kDrainLife=24300,
                      kEnlarge=24109, kTransformBack=24085, kThrash=3391 };
    enum : uint8_t { kSayAggro=0, kSayTransform=1, kSaySpiderSpawn=2, kSayDeath=3, kSayTransformBack=4, kPhaseTroll=1, kPhaseSpider=2 };
    uint8_t phase=kPhaseTroll;std::vector<uint64_t> usedEggs;
    using LocalBossAI::LocalBossAI;
    void reset() override {phase=kPhaseTroll;usedEggs.clear();LocalBossAI::reset();}
    void hatch(size_t count) {
        for(const auto* egg:p16b::nearestObjects(*this,zgdata::kSpiderEggs,100.f,count,usedEggs)) {
            usedEggs.push_back(egg->id);
            if(auto* s=summon(zgdata::kSpawnOfMarli,egg->x,egg->y,egg->z,me().orientation,kLocalSummonCorpseTimed,10000))
                if(const uint64_t t=selectTarget(Select::Random,0))attackStart(*s,t);
        }
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        talk(kSayAggro);
        scheduler.schedule(1000,[this](LocalTaskContext&){
            hatch(4); // Hatch Eggs: MaxAffectedTargets nearest eggs (four)
            scheduler.schedule(500,[this](LocalTaskContext&){talk(kSaySpiderSpawn);});
            scheduler.schedule(4000,6000,[this](LocalTaskContext& c){doCastVictim(kThrash);c.repeat(10000,20000);});
            schedulePhaseTroll();
        });
    }
    void justDied(uint64_t killer) override {LocalBossAI::justDied(killer);talk(kSayDeath);}
    void drainLife(uint64_t t) {
        for(uint32_t i=1;i<=7;++i)scheduler.schedule(1000*i,[this,t](LocalTaskContext&){
            if(auto* p=playerUnit(t))osony::carriedDamage(*this,*p,kDrainLife,32,500,500);
        });
    }
    void schedulePhaseTroll() {
        if(phase==kPhaseSpider) {
            doCastSelf(kTransformBack,true);
            talk(kSayTransformBack);
            scheduler.cancelGroup(kPhaseSpider);
        }
        phase=kPhaseTroll;
        scheduler.scheduleGroup(15000,kPhaseTroll,[this](LocalTaskContext& c){doCastVictim(kPoisonVolley,true);c.repeat(10000,20000);});
        scheduler.scheduleGroup(30000,kPhaseTroll,[this](LocalTaskContext& c){if(const uint64_t t=selectTarget(Select::Random,0,0.f,true))drainLife(t);c.repeat(20000,50000);});
        scheduler.scheduleGroup(30000,kPhaseTroll,[this](LocalTaskContext& c){hatch(1);c.repeat(20000);});
        scheduler.scheduleGroup(10000,20000,kPhaseTroll,[this](LocalTaskContext& c){
            for(auto* m:doFindFriendlyMissingBuff(100.f,kEnlarge))doCast(m->guid,kEnlarge);
            c.repeat(20000,40000);
        });
        scheduler.scheduleGroup(60000,kPhaseTroll,[this](LocalTaskContext&){schedulePhaseSpider();});
    }
    void schedulePhaseSpider() {
        scheduler.cancelGroup(kPhaseTroll);
        phase=kPhaseSpider;
        talk(kSayTransform);
        scheduler.scheduleGroup(5000,kPhaseSpider,[this](LocalTaskContext& c){
            for(auto* p:osony::instancePlayers(*this))if(distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=100.f)modifyThreatByPercent(p->guid,-100);
            scheduler.scheduleGroup(500,kPhaseSpider,[this](LocalTaskContext&){chargePlayer();});
            c.repeat(15000,20000);
        });
        scheduler.scheduleGroup(1000,kPhaseSpider,[this](LocalTaskContext& c){doCastVictim(kCorrosivePoison);c.repeat(25000,35000);});
        scheduler.scheduleGroup(5000,10000,kPhaseSpider,[this](LocalTaskContext& c){doCastRandomTarget(kPoisonShock);c.repeat(10000);});
        scheduler.scheduleGroup(60000,kPhaseSpider,[this](LocalTaskContext&){schedulePhaseTroll();});
    }
    void chargePlayer() {
        std::vector<uint64_t> list;
        for(const auto& e:me().threat) {
            auto* p=playerUnit(e.guid);
            if(!p||p->dead||!p->maxMana||e.guid==me().targetGuid||withinMeleeRange(e.guid))continue;
            list.push_back(e.guid);
        }
        if(list.empty())return;
        const uint64_t t=list[urand(0,uint32_t(list.size()-1))];
        doCast(t,kCharge);attackStart(me(),t);
    }
};

// port 15041 npc_spawn_of_marli EasternKingdoms/ZulGurub/boss_marli.cpp
/// 4.1599 npc_spawn_of_marli (ScriptedAI): engaged, Growth every 4 s five times, then its full-grown emote and Full Grown.
/// Deviation: Growth 24086 is refused (its scale and damage steps): the five steps are timing only; Full Grown is cast.
struct PortSpawnOfMarli : LocalCreatureAI {
    enum : uint32_t { kFullGrown=24088 };
    uint32_t grown=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {scheduler.cancelAll();grown=0;}
    void justEngagedWith(uint64_t) override {
        scheduler.schedule(4000,[this](LocalTaskContext& c){
            if(grown<5){++grown;c.repeat(4000);return;}
            talk(0);doCastSelf(kFullGrown);
        });
    }
    void updateAI(uint32_t diff) override {if(!updateVictim())return;scheduler.update(diff);doMeleeAttackIfReady();}
};

// port 11380 boss_jindo EasternKingdoms/ZulGurub/boss_jindo.cpp
/// 4.1599 boss_jindo (BossAI). Engaged: Brain Wash Totem at 20 s (18-26 s), Powerful Healing Ward at 16 s (14-20 s), Hex at his
/// victim at 8 s (12-20 s, only with more than one on his threat list), Delusions of Jin'do at a random target at 10 s (4-12 s),
/// Banish at a random target at 5 s (15-23 s), his aggro line, his dance emote state cleared. A summoned Brain Wash Totem is
/// passive and casts its spell at a random target (the second on the threat list when there are two or more). Evading: he
/// dances 4 s, then goes home.
/// Deviations: Brain Wash Totem 24262, Powerful Healing Ward 24309 and Summon Shade of Jin'do 24308 are refused summons: the
/// port summons the totem and the ward beside him and the shade beside the Delusions target. Delusions of Jin'do 24306 (its
/// aura and spell_delusions_of_jindo) is refused: its target is not marked, the shade appears. The totem's mind control (its
/// m_spells[0]) is not cast - the totem only stands there to be killed. Banish 24466 (the teleport into the pit) is refused and
/// not carried. The dance emote state is not shown.
struct PortJindo : LocalBossAI {
    enum : uint32_t { kHex=17172 };
    enum : uint32_t { evTotem=1, evWard=2, evHex=3, evDelusions=4, evTeleport=5 };
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        events.schedule(evTotem,20000);events.schedule(evWard,16000);events.schedule(evHex,8000);
        events.schedule(evDelusions,10000);events.schedule(evTeleport,5000);
        talk(1); // SAY_AGGRO
    }
    uint32_t threatCount() const {return uint32_t(std::count_if(self->threat.begin(),self->threat.end(),[](const auto& e){return e.guid!=0;}));}
    void beside(uint32_t entry_,float dist) {
        const float a=float(urand(0,628))/100.f;
        summon(entry_,me().x+dist*std::cos(a),me().y+dist*std::sin(a),me().z,me().orientation,kLocalSummonCorpse,0);
    }
    void justSummoned(LocalRealmNpc& s) override {
        LocalBossAI::justSummoned(s);
        if(s.entry==zgdata::kBrainWashTotem)s.npcReactState=0;
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evTotem:beside(zgdata::kBrainWashTotem,3.f);events.schedule(evTotem,urand(18000,26000));break;
            case evWard:beside(zgdata::kHealingWard,3.f);events.schedule(evWard,urand(14000,20000));break;
            case evHex:if(threatCount()>1)doCastVictim(kHex,true);events.schedule(evHex,urand(12000,20000));break;
            case evDelusions:
                if(const uint64_t t=selectTarget(Select::Random,0)) {
                    float x,y,z;
                    if(unitPosition(t,x,y,z))if(auto* shade=summon(zgdata::kShadeOfJindo,x+2.f,y,z,me().orientation,kLocalSummonTimedOrDead,0))attackStart(*shade,t);
                }
                events.schedule(evDelusions,urand(4000,12000));
                break;
            case evTeleport:events.schedule(evTeleport,urand(15000,23000));break; // Banish: not carried (named above)
            default:break;
        }
    }
};

// port 14987 npc_healing_ward EasternKingdoms/ZulGurub/boss_jindo.cpp
/// 4.1599 npc_healing_ward (ScriptedAI): engaged, Heal at Jin'do every 3 s (first at 2 s).
/// Deviation: Heal 24311 (SPELL_EFFECT_HEAL) is refused: the port heals Jin'do by its 10000.
struct PortHealingWard : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {scheduler.cancelAll();}
    void justEngagedWith(uint64_t) override {
        scheduler.schedule(2000,[this](LocalTaskContext& c){
            if(auto* jindo=findNearestCreature(zgdata::kJindo,100.f))p16b::healCreature(*jindo,10000);
            c.repeat(3000);
        });
    }
    void updateAI(uint32_t diff) override {
        if(!engaged()&&creatureUnit(me().npcSummoner))doZoneInCombat();
        scheduler.update(diff);
        if(updateVictim())doMeleeAttackIfReady();
    }
};

// port 14986 npc_shade_of_jindo EasternKingdoms/ZulGurub/boss_jindo.cpp
/// 4.1599 npc_shade_of_jindo (ScriptedAI): summoned, the zone in combat, its passive (24307) and visual (24313); Random Aggro
/// every second; engaged, Shadow Shock at its victim every 2 s (first at 1 s).
/// Deviation: Random Aggro 23878 (spell_random_aggro) is refused: every second the port turns the shade on a random character
/// of its threat list.
struct PortShadeOfJindo : LocalCreatureAI {
    enum : uint32_t { kPassive=24307, kVisual=24313, kShadowShock=19460 };
    using LocalCreatureAI::LocalCreatureAI;
    void isSummonedBy(uint64_t) override {doZoneInCombat();doCastSelf(kPassive,true);doCastSelf(kVisual,true);}
    void reset() override {
        scheduler.cancelAll();
        scheduler.schedule(1000,[this](LocalTaskContext& c){
            if(const uint64_t t=selectTarget(Select::Random,0,0.f,true)){me().targetGuid=t;}
            c.repeat();
        });
    }
    void justEngagedWith(uint64_t) override {scheduler.schedule(1000,[this](LocalTaskContext& c){doCastVictim(kShadowShock);c.repeat(2000);});}
    void updateAI(uint32_t diff) override {scheduler.update(diff);if(updateVictim()&&!casting())doMeleeAttackIfReady();}
};

// port 15112 npc_brain_wash_totem EasternKingdoms/ZulGurub/boss_jindo.cpp
/// 4.1599 npc_brain_wash_totem (ScriptedAI): it never evades (EnterEvadeMode does nothing) and does not attack.
struct PortBrainWashTotem : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void enterEvadeMode() override {}
    void updateAI(uint32_t) override {}
};

// port 14515 boss_arlokk EasternKingdoms/ZulGurub/boss_arlokk.cpp
/// 4.1599 boss_arlokk (BossAI; summoned by the Gong of Bethekk). Reset: her daggers, running home to her spot. Engaged: Shadow
/// Word: Pain at her victim at 7-9 s (5-7 s), Gouge at her victim at 12-15 s, two prowlers (one per side, at a random panther
/// trigger of each side, 15 per side at most) every 6 s, Mark of Arlokk at the 2nd-4th on the threat list without it (else her
/// victim) at 9-11 s (120-130 s, with her line at the target), her transform at 30 s: panther form, unattackable and
/// unselectable, passive, the threat reset, vanished; 1 s later she runs to a random point of the room, 9 s later vanishes again;
/// 41-47 s later she comes back at a random target: phase two, +35 % weapon damage, Ravage at her victim at 10-14 s (10-14 s), and
/// back to troll form at 30-40 s (the phase one timers again). Reaching home despawns her (the gong usable again); evading
/// despawns her prowlers. A prowler's death lowers its side's count. Her death line.
/// Deviations: Mark of Arlokk 24210 (its periodic trigger 24211 making the prowlers attack the marked character) is refused: the
/// port keeps the marked character and sets every idle prowler on it. Summon Zulian Prowler 24246 (cast by a trigger) is
/// refused: the port summons the prowler at the trigger. Super Invisibility 24235 is refused: she is hidden (setVisible) while
/// vanished. The panther and dagger display changes and the +35 % weapon damage are not shown or applied.
struct PortArlokk : LocalBossAI {
    enum : uint32_t { kShadowWordPain=24212, kGouge=12540, kRavage=24213, kPantherTransform=24190, kVanishVisual=24222, kVanish=24223 };
    enum : uint32_t { evSwp=1, evGouge=2, evMark=3, evRavage=4, evTransform=5, evVanish=6, evVanish2=7, evTransformBack=8, evVisible=9, evProwlers=10 };
    enum : uint8_t { kSayAggro=0, kSayFeastProwler=1, kSayDeath=2, kPhaseOne=1, kPhaseTwo=2, kMaxProwlersPerSide=15 };
    static constexpr float kHomeSpot[3]={-11561.9f,-1627.868f,41.29941f};
    uint8_t countA=0,countB=0;std::vector<uint64_t> sideA,sideB;uint64_t marked=0;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        countA=countB=0;sideA.clear();sideB.clear();marked=0;
        auto& m=me();m.homeX=kHomeSpot[0];m.homeY=kHomeSpot[1];m.homeZ=kHomeSpot[2];
        setVisible(true);
    }
    void justDied(uint64_t killer) override {LocalBossAI::justDied(killer);talk(kSayDeath);}
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        events.setPhase(kPhaseOne);
        events.schedule(evSwp,urand(7000,9000),0,kPhaseOne);
        events.schedule(evGouge,urand(12000,15000),0,kPhaseOne);
        events.schedule(evProwlers,6000);
        events.schedule(evMark,urand(9000,11000));
        events.schedule(evTransform,30000,0,kPhaseOne);
        talk(kSayAggro);
        for(auto* t:creaturesWithEntryInRange(zgdata::kPantherTrigger,100.f))(t->y< -1625.f?sideA:sideB).push_back(t->guid);
    }
    void justReachedHome() override {despawnOrUnsummon(me());} // the gong's NOT_SELECTABLE flag is the realm's own (re-usable)
    void enterEvadeMode() override {
        LocalBossAI::enterEvadeMode();
        for(auto* p:creaturesWithEntryInRange(zgdata::kZulianProwler,200.f))despawnOrUnsummon(*p);
    }
    void setData(uint32_t id,uint32_t) override {if(id==1&&countA)--countA;else if(id==2&&countB)--countB;}
    void prowlerAt(const std::vector<uint64_t>& side,uint8_t& count) {
        if(count>=kMaxProwlersPerSide||side.empty())return;
        if(auto* t=creatureUnit(side[urand(0,uint32_t(side.size()-1))]))
            if(summon(zgdata::kZulianProwler,t->x,t->y,t->z,t->orientation,kLocalSummonCorpseTimed,4000))++count;
    }
    void updateAI(uint32_t diff) override {
        // the prowlers that stand idle go for the marked character (the carried Mark of Arlokk)
        if(marked)for(const auto id:summons)if(auto* p=g.npc(id);p&&p->entry==zgdata::kZulianProwler&&!p->dead&&!creatureEngaged(*p))attackStart(*p,marked);
        LocalBossAI::updateAI(diff);
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evSwp:doCastVictim(kShadowWordPain,true);events.schedule(evSwp,urand(5000,7000),0,kPhaseOne);break;
            case evGouge:doCastVictim(kGouge,true);break;
            case evProwlers:prowlerAt(sideA,countA);prowlerAt(sideB,countB);events.schedule(evProwlers,6000);break;
            case evMark: {
                uint64_t t=0;
                for(uint32_t pos=urand(1,3);!t&&pos>0;--pos)t=selectTarget(Select::MaxThreat,pos,0.f,false,true);
                if(!t)t=me().targetGuid;
                if(t){marked=t;talk(kSayFeastProwler,t);}
                events.schedule(evMark,urand(120000,130000));
                break;
            }
            case evTransform:
                doCastSelf(kPantherTransform);
                resetAllThreat();setReactState(0);
                setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagNotSelectable,true);
                doCastSelf(kVanishVisual);doCastSelf(kVanish);
                events.schedule(evVanish,1000,0,kPhaseOne);
                break;
            case evVanish: {
                setVisible(false);
                const float x=-11551.f+float(urand(0,4300))/100.f,y=-1638.f+float(urand(0,2100))/100.f;
                movePoint(0,x,y,me().z);
                events.schedule(evVanish2,9000,0,kPhaseOne);
                break;
            }
            case evVanish2:doCastSelf(kVanish);events.schedule(evVisible,urand(41000,47000),0,kPhaseOne);break;
            case evVisible:
                setReactState(2);
                setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagNotSelectable,false);
                setVisible(true);
                if(const uint64_t t=selectTarget(Select::Random,0))attackStart(me(),t);
                removeAurasDueToSpell(kVanish);
                events.schedule(evRavage,urand(10000,14000),0,kPhaseTwo);
                events.schedule(evTransformBack,urand(30000,40000),0,kPhaseTwo);
                events.setPhase(kPhaseTwo);
                break;
            case evRavage:doCastVictim(kRavage,true);events.schedule(evRavage,urand(10000,14000),0,kPhaseTwo);break;
            case evTransformBack:
                removeAurasDueToSpell(kPantherTransform);
                doCastSelf(kVanishVisual);
                events.schedule(evSwp,urand(4000,7000),0,kPhaseOne);
                events.schedule(evGouge,urand(12000,15000),0,kPhaseOne);
                events.schedule(evTransform,30000,0,kPhaseOne);
                events.setPhase(kPhaseOne);
                break;
            default:break;
        }
    }
};

// port 15101 npc_zulian_prowler EasternKingdoms/ZulGurub/boss_arlokk.cpp
/// 4.1599 npc_zulian_prowler (ScriptedAI). Reset: its side by its y, Sneak (both ranks), a run to Arlokk, and 6 s later an attack
/// on a random target of hers within 100 yd. Engaged: the run ends, Sneak is removed. Dying it lowers its side's count (SetData
/// on Arlokk) and despawns 4 s later.
/// Deviation: the 6 s attack picks a random character within 100 yd in the instance (the prowler has no threat list of its own
/// yet; the reference's SelectTarget(Random, 0, 100) on a fresh prowler is the same set).
struct PortZulianProwler : LocalCreatureAI {
    enum : uint32_t { kSneak1=22766, kSneak2=7939 };
    uint32_t side=1;uint32_t attackMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        side=me().y< -1625.f?1:2;
        doCastSelf(kSneak1);doCastSelf(kSneak2);
        if(auto* a=findNearestCreature(zgdata::kArlokk,200.f))movePoint(0,a->x,a->y,a->z);
        attackMs=6000;
    }
    void justEngagedWith(uint64_t) override {stopMoving();removeAurasDueToSpell(kSneak1);removeAurasDueToSpell(kSneak2);attackMs=0;}
    void justDied(uint64_t) override {
        if(auto* a=findNearestCreature(zgdata::kArlokk,300.f))setDataOn(*a,side,0);
    }
    void updateAI(uint32_t diff) override {
        if(updateVictim()){doMeleeAttackIfReady();return;}
        if(!attackMs)return;
        if(attackMs>diff){attackMs-=diff;return;}
        attackMs=0;
        std::vector<LocalRealmPlayer*> near;
        for(auto* p:osony::instancePlayers(*this))if(distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=100.f*100.f)near.push_back(p);
        if(!near.empty())attackStart(me(),near[urand(0,uint32_t(near.size()-1))]->guid);
    }
};

/// 4.1599 go_gong_of_bethekk::OnGossipHello (Zul'Gurub's Gong of Bethekk 180526): with no Arlokk within 25 yd, she is summoned at
/// her spot (TEMPSUMMON_TIMED_DESPAWN_OUT_OF_COMBAT, 10 min). The reference also sets the gong NOT_SELECTABLE until she reaches
/// home again; here the 25 yd check alone stops a second summon while she is near (a deviation: a use while she fights farther
/// than 25 yd away would summon another).
void zulGurubGongUsed(LocalRealmPlayer& p,const LocalGameObject& gong,const std::vector<LocalRealmPlayer*>& players) {
    if(p.mapId!=zgdata::kMap||!p.instanceId||gong.entry!=zgdata::kGong)return;
    for(const auto& m:npcs)if(m.entry==zgdata::kArlokk&&!m.dead&&!m.npcDespawned&&!m.npcUnsummoned&&m.instanceId==p.instanceId&&
                              distance2(m.x,m.y,m.z,gong.x,gong.y,gong.z)<=25.f*25.f)return;
    if(auto* a=npcSummonAt(zgdata::kMap,p.instanceId,0,zgdata::kArlokk,-11507.22f,-1628.062f,41.38264f,3.159046f,kLocalSummonTimedOutOfCombat,600000,0,players))
        ensureCreatureAI(*a,players);
    LOG_INFO("[LOCAL_INSTANCE_PORT] zul'gurub gong used instance=",p.instanceId," player=",p.guid);
}

// port 14834 boss_hakkar EasternKingdoms/ZulGurub/boss_hakkar.cpp
/// 4.1599 boss_hakkar (BossAI). Reset: one stack of Hakkar's Power per high priest not yet DONE. Engaged: Blood Siphon at 90 s
/// (90 s), Corrupted Blood at his victim at 25 s (30-40 s), Cause Insanity at the top of the threat list within 30 yd at 17 s
/// (35-40 s, only with more than one on his list), Enrage at 1 min (90 s, unless enraged), and the aspect of every priest not yet
/// DONE: Jeklik at his victim at 21 s (24 s), Venoxis at his victim at 14 s (16-18 s), Mar'li at the top of the list within 5 yd at
/// 15 s (45 s, its threat wiped), Thekal at his victim at 10 s (15 s), Arlokk at the top within 5 yd at 18 s (10-15 s, its threat
/// wiped). His aggro line; evading, his evade line. Out of his room (below z 52 or above z 57.28) he evades.
/// Deviations: Hakkar's Power 24692 is refused (its stacking damage and health auras): the stacks are not applied. Blood Siphon
/// 24324 (spell_hakkar_blood_siphon: each character's Poisonous Blood decides between draining and healing him) is refused and
/// not carried - only its cast time passes. Aspect of Arlokk 24690 is refused: the threat wipe of its target is kept, no stun.
struct PortHakkar : LocalBossAI {
    enum : uint32_t { kCorruptedBlood=24328, kCauseInsanity=24327, kEnrage=24318, kAspectJeklik=24687, kAspectVenoxis=24688,
                      kAspectMarli=24686, kAspectThekal=24689 };
    enum : uint32_t { evSiphon=1, evCorruptedBlood=2, evInsanity=3, evEnrage=4, evJeklik=5, evVenoxis=6, evMarli=7, evThekal=8, evArlokk=9 };
    enum : uint8_t { kSayAggro=0, kSayEvade=7 };
    using LocalBossAI::LocalBossAI;
    bool priestAlive(uint32_t boss) const {return bossState(boss)!=kLocalBossDone;}
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        events.schedule(evSiphon,90000);events.schedule(evCorruptedBlood,25000);events.schedule(evInsanity,17000);events.schedule(evEnrage,60000);
        if(priestAlive(zgdata::kBossJeklik))events.schedule(evJeklik,21000);
        if(priestAlive(zgdata::kBossVenoxis))events.schedule(evVenoxis,14000);
        if(priestAlive(zgdata::kBossMarli))events.schedule(evMarli,15000);
        if(priestAlive(zgdata::kBossThekal))events.schedule(evThekal,10000);
        if(priestAlive(zgdata::kBossArlokk))events.schedule(evArlokk,18000);
        talk(kSayAggro);
    }
    void enterEvadeMode() override {LocalBossAI::enterEvadeMode();talk(kSayEvade);}
    uint32_t threatCount() const {return uint32_t(std::count_if(self->threat.begin(),self->threat.end(),[](const auto& e){return e.guid!=0;}));}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(me().z<52.f||me().z>57.28f){enterEvadeMode();return;} // CheckInRoom
        LocalBossAI::updateAI(diff);
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evSiphon:events.schedule(evSiphon,90000);break; // Blood Siphon: not carried (named above)
            case evCorruptedBlood:doCastVictim(kCorruptedBlood,true);events.schedule(evCorruptedBlood,urand(30000,40000));break;
            case evInsanity:
                if(threatCount()>1)if(const uint64_t t=selectTarget(Select::MaxThreat,0,30.f,true))doCast(t,kCauseInsanity);
                events.schedule(evInsanity,urand(35000,40000));
                break;
            case evEnrage:if(!unitHasAura(guid,kEnrage))doCastSelf(kEnrage);events.schedule(evEnrage,90000);break;
            case evJeklik:doCastVictim(kAspectJeklik,true);events.schedule(evJeklik,24000);break;
            case evVenoxis:doCastVictim(kAspectVenoxis,true);events.schedule(evVenoxis,urand(16000,18000));break;
            case evMarli:
                if(const uint64_t t=selectTarget(Select::MaxThreat,0,5.f,true)){doCast(t,kAspectMarli,true);modifyThreatByPercent(t,-100);}
                events.schedule(evMarli,45000);
                break;
            case evThekal:doCastVictim(kAspectThekal,true);events.schedule(evThekal,15000);break;
            case evArlokk:
                if(const uint64_t t=selectTarget(Select::MaxThreat,0,5.f,true))modifyThreatByPercent(t,-100);
                events.schedule(evArlokk,urand(10000,15000));
                break;
            default:break;
        }
    }
};

// ================================================================ Magisters' Terrace

struct mgtdata {
static constexpr uint32_t kMap=585,kBossDelrissa=2,kBossKaelthas=3;
static constexpr uint32_t kDelrissa=24560,kKaelthas=24664,kPhoenix=24674,kFlameStrike=24666,kArcaneSphere=24708,kSliver=24552;
static constexpr uint32_t kHelpers[8]={24557,24558,24554,24561,24559,24555,24553,24556};
static constexpr float kHelperSpots[4][4]={{123.77f,17.6007f,-19.921f,4.98f},{131.731f,15.0827f,-19.921f,4.98f},
                                           {121.563f,15.6213f,-19.921f,4.98f},{129.988f,17.2355f,-19.921f,4.98f}};
};

// port 24560 boss_priestess_delrissa EasternKingdoms/MagistersTerrace/boss_priestess_delrissa.cpp
/// 4.1599 boss_priestess_delrissa (BossAI). Initialized (not DONE): four of her eight companions picked at random and summoned at
/// their spots (TEMPSUMMON_MANUAL_DESPAWN). Reset: NOT_STARTED, her timers end, the companions back, the line counters reset.
/// Engaged: her aggro line, the zone and her companions in combat; Flash Heal at the lowest friend within 40 yd missing 1000 at
/// 15 s (15 s), Renew likewise at 10 s (7 s), Power Word: Shield at a random friend within 40 yd missing it at 2 s (10 s), Shadow
/// Word: Pain at a random target within 30 yd at 5 s (10 s), Dispel Magic at a random character within 30 yd, herself or a random
/// companion at 7.5 s (12 s). Each companion that dies: her next helper line (lines 1-4) while she lives. A slain character: her
/// next kill line (5-9). Her death line; DONE once she and all four companions are dead.
/// Deviations: the loot mode (her loot only after the last of the five dies) is not kept: her corpse is lootable at once.
struct PortDelrissa : LocalBossAI {
    enum : uint32_t { kDispelMagic=27609, kFlashHeal=17843, kShadowWordPain=14032, kPowerWordShield=44291, kRenew=44174 };
    enum : uint8_t { kSayAggro=0, kSayHelperDied=1, kSayPlayerKilled=5, kSayDeath=10, kMaxActiveHelpers=4 };
    uint8_t playersKilled=kSayPlayerKilled,helpersKilled=kSayHelperDied;std::vector<uint32_t> picked;
    using LocalBossAI::LocalBossAI;
    void summonHelpers() {
        for(uint8_t j=0;j<picked.size();++j)
            summon(picked[j],mgtdata::kHelperSpots[j][0],mgtdata::kHelperSpots[j][1],mgtdata::kHelperSpots[j][2],mgtdata::kHelperSpots[j][3],kLocalSummonManual,0);
    }
    void initializeAI() override {
        reset();
        if(bossState(mgtdata::kBossDelrissa)==kLocalBossDone||!picked.empty())return;
        std::vector<uint32_t> list(std::begin(mgtdata::kHelpers),std::end(mgtdata::kHelpers));
        for(size_t i=list.size();i>1;--i)std::swap(list[i-1],list[urand(0,uint32_t(i-1))]); // RandomResize
        picked.assign(list.begin(),list.begin()+kMaxActiveHelpers);
        summonHelpers();
    }
    void reset() override {
        if(me().dead||engaged())return;
        scheduler.cancelAll();events.reset();
        if(const auto* b=instanceBoss();b&&bossState(b->bossId)!=kLocalBossDone)setBossState(b->bossId,kLocalBossNotStarted);
        playersKilled=kSayPlayerKilled;helpersKilled=kSayHelperDied;
        // summons.Respawn(): the dead companions come back at their spots
        if(!picked.empty()) {
            std::vector<uint32_t> missing;
            for(const auto e:picked)if(!summonsHaveEntry(e))missing.push_back(e);
            for(size_t j=0;j<picked.size();++j)
                if(std::find(missing.begin(),missing.end(),picked[j])!=missing.end())
                    summon(picked[j],mgtdata::kHelperSpots[j][0],mgtdata::kHelperSpots[j][1],mgtdata::kHelperSpots[j][2],mgtdata::kHelperSpots[j][3],kLocalSummonManual,0);
        }
    }
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);}
    void summonedCreatureDespawn(LocalRealmNpc& s) override {std::erase(summons,s.guid);}
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {
        std::erase(summons,s.guid);
        if(!me().dead&&helpersKilled<kSayPlayerKilled)talk(helpersKilled);
        else if(helpersKilled==kMaxActiveHelpers)setBossState(mgtdata::kBossDelrissa,kLocalBossDone);
        ++helpersKilled;
    }
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);
        _justEngagedWith();
        for(const auto id:summons)if(auto* m=g.npc(id))doZoneInCombat(m);
        scheduleTimedEvent(15000,15000,[this]{if(auto* t=doSelectLowestHpFriendly(40.f,1000))doCast(t->guid,kFlashHeal);},15000);
        scheduleTimedEvent(10000,10000,[this]{if(auto* t=doSelectLowestHpFriendly(40.f,1000))doCast(t->guid,kRenew);},7000);
        scheduleTimedEvent(2000,2000,[this]{
            auto list=doFindFriendlyMissingBuff(40.f,kPowerWordShield);
            if(!list.empty())doCast(list[urand(0,uint32_t(list.size()-1))]->guid,kPowerWordShield);
        },10000);
        scheduleTimedEvent(5000,5000,[this]{doCastRandomTarget(kShadowWordPain,0,30.f);},10000);
        scheduleTimedEvent(7500,7500,[this]{
            uint64_t t=0;
            switch(urand(0,2)) {
                case 0:t=selectTarget(Select::Random,0,30.f,true);break;
                case 1:t=guid;break;
                default:if(!summons.empty())t=summons[urand(0,uint32_t(summons.size()-1))];break;
            }
            if(t)doCast(t,kDispelMagic);
        },12000);
        if(isHeroic()) // 4.1900 IsHeroic(): Medallion of Immunity 46227 out of a lost control, checked every second from 4 s (1 min)
            scheduler.schedule(4000,[this](LocalTaskContext& c){if(lostControl()){trinketEscape(46227);c.repeat(60000);}else c.repeat(1000);});
    }
    void killedUnit(uint64_t victim) override {if(playerUnit(victim)&&playersKilled<kSayDeath)talk(playersKilled++);}
    void justDied(uint64_t) override {
        talk(kSayDeath);
        events.reset();scheduler.cancelAll();
        if(helpersKilled==kMaxActiveHelpers+1)setBossState(mgtdata::kBossDelrissa,kLocalBossDone);
    }
    void enterEvadeMode() override {_enterEvadeMode();}
};

// port 24557 boss_kagani_nightstrike EasternKingdoms/MagistersTerrace/boss_priestess_delrissa.cpp
// port 24558 boss_ellris_duskhallow EasternKingdoms/MagistersTerrace/boss_priestess_delrissa.cpp
// port 24554 boss_eramas_brightblaze EasternKingdoms/MagistersTerrace/boss_priestess_delrissa.cpp
// port 24561 boss_yazzai EasternKingdoms/MagistersTerrace/boss_priestess_delrissa.cpp
// port 24559 boss_warlord_salaris EasternKingdoms/MagistersTerrace/boss_priestess_delrissa.cpp
// port 24555 boss_garaxxas EasternKingdoms/MagistersTerrace/boss_priestess_delrissa.cpp
// port 24553 boss_apoko EasternKingdoms/MagistersTerrace/boss_priestess_delrissa.cpp
// port 24556 boss_zelfan EasternKingdoms/MagistersTerrace/boss_priestess_delrissa.cpp
/// 4.1599 Delrissa's companions (boss_priestess_lackey_commonAI and its eight classes, one port with each class's timers):
/// engaged, Delrissa attacks the same target if she is not engaged yet; a Healing Potion once below 25 % (checked every second
/// from 5 s); a slain character goes to her kill lines; dying despawns its own
/// summons; ranged companions keep 20 yd from their victim.
///  * Kagani Nightstrike (rogue): Gouge 5.5 s (15 s), Eviscerate 6 s (10 s), Vanish with the threat reset and 1000 threat on a
///    random target at 1 s (30 s), Kick at a casting victim from 9 s (15 s, else checked every second), Backstab from behind
///    from 9 s (5 s, else every second), Kidney Shot when it reaches its victim while vanished.
///  * Ellrys Duskhallow (warlock): Summon Imp at the pull, Immolate at a random target within 20 yd 3 s (12 s), Shadow Bolt 1 s
///    (5 s), Seed of Corruption within 30 yd 10 s (18 s), Curse of Agony within 30 yd 6 s (13 s), Fear within 20 yd 15 s (15 s).
///  * Eramas Brightblaze (monk): Knockdown 6 s (10 s), Snap Kick 3 s (10 s), Fists of Arcane Fury 3 s (10 s).
///  * Yazzai (mage): Polymorph at a random target 1 s (20 s), Blizzard at a random target 8 s (20 s), Ice Lance 12 s (12 s), Cone
///    of Cold 10 s (10 s), Frostbolt 3 s (8 s), Blink with a character near 5 s (15 s), Ice Block once below 35 %.
///  * Warlord Salaris (warrior): Battle Shout at the pull, Intercept 6 s (10 s), Disarm 10 s (16 s), Hamstring 18 s (15 s), Mortal
///    Strike 4 s (10 s), Piercing Howl 8 s (15 s), Frightening Shout 1 s (18 s).
///  * Garaxxas (hunter): Sliver at every reset; Freezing Trap at the pull, Aimed Shot 8 s (15 s), Concussive Shot 6 s (15 s), Multi-
///    Shot 10 s (10 s), Shoot 1 s (2.5 s), Wing Clip 4 s (4 s).
///  * Apoko (shaman): Windfury Totem 2 s (20 s), Fire Nova Totem 4 s (20 s), Earthbind Totem 6 s (20 s), War Stomp 10 s (2 min), Purge
///    at a random target within 30 yd 14 s (15 s), Lesser Healing Wave at the lowest friend within 40 yd missing 1000 12 s (15 s),
///    Frost Shock 8 s (12 s).
///  * Zelfan (engineer): Goblin Dragon Gun 20 s (20 s), Rocket Launch 7 s (20 s), Recombobulate at a polymorphed friend 14 s (10 s),
///    High Explosive Sheep 10 s (1 min), Fel Iron Bomb at a random target within 15 yd 5 s (20 s).
/// Deviations: evading with Delrissa dead does not respawn her (her own respawn timer brings her back). RecalculateThreat (the threat list rebuilt every 8-10 s from distance, health and armor) is not kept - the
/// companions keep the realm's ordinary threat. Refused and not cast: Vanish 44290 (its threat reset is kept), Summon Imp 44163,
/// Wing Clip 44286, Freezing Trap 44136, the three totems (27621, 44257, 15786), Recombobulate 44274, High Explosive Sheep 44276.
/// Rocket Launch 44137 (two trigger spells) is refused: not carried. The Kidney Shot after a vanish runs when the rogue is in
/// melee range of its victim again (MovementInform of the chase). "Polymorphed" (Zelfan) is read as having Polymorph 13323.
struct PortDelrissaLackey : LocalCreatureAI {
    enum : uint32_t { kHealingPotion=15503,
        kKidneyShot=27615, kGouge=12540, kKick=27613, kBackstab=15657, kEviscerate=27611,
        kImmolate=44267, kShadowBolt=12471, kCurseOfAgony=14875, kSeedOfCorruption=44141, kFear=38595,
        kKnockdown=11428, kSnapKick=46182, kFistsOfArcane=44120,
        kPolymorph=13323, kIceBlock=27619, kBlizzard=44178, kIceLance=44176, kConeOfCold=12611, kFrostbolt=15043, kBlink=14514,
        kIntercept=27577, kDisarm=27581, kPiercingHowl=23600, kFrighteningShout=19134, kHamstring=27584, kBattleShout=27578, kMortalStrike=44268,
        kAimedShot=44271, kShoot=15620, kConcussiveShot=27634, kMultiShot=31942,
        kWarStomp=46026, kPurge=27626, kLesserHealingWave=44256, kFrostShock=21401,
        kGoblinDragonGun=44272, kFelIronBomb=46024 };
    enum : uint32_t { kKagani=24557, kEllris=24558, kEramas=24554, kYazzai=24561, kSalaris=24559, kGaraxxas=24555, kApoko=24553, kZelfan=24556 };
    bool ranged=false,vanished=false,iceBlocked=false;
    explicit PortDelrissaLackey(Impl& owner,const LocalRealmNpc& n):LocalCreatureAI(owner,n) {
        ranged=n.entry==kEllris||n.entry==kYazzai||n.entry==kGaraxxas||n.entry==kZelfan;
        scheduler.setValidator([this]{return !casting();});
    }
    void reset() override {
        scheduler.cancelAll();vanished=false;iceBlocked=false;
        if(entry==kGaraxxas&&!findNearestCreature(mgtdata::kSliver,30.f))summon(mgtdata::kSliver,me().x,me().y,me().z,me().orientation,kLocalSummonCorpse,0);
    }
    void enterEvadeMode() override {reset();} // a dead Delrissa is not respawned by her companions' evade (named above)
    void killedUnit(uint64_t victim) override {if(auto* d=findNearestCreature(mgtdata::kDelrissa,200.f))if(auto* ai=g.ensureCreatureAI(*d,players()))ai->killedUnit(victim);}
    bool victimCasting() {const auto* m=creatureUnit(me().targetGuid);if(m)return m->npcCastingSpellId!=0;const auto* p=playerUnit(me().targetGuid);return p&&p->castingSpellId;}
    bool behindVictim() {float x,y,z;if(!unitPosition(me().targetGuid,x,y,z))return false;
        const float face=playerUnit(me().targetGuid)?playerUnit(me().targetGuid)->orientation:(creatureUnit(me().targetGuid)?creatureUnit(me().targetGuid)->orientation:0.f);
        float a=std::atan2(me().y-y,me().x-x)-face;while(a>float(M_PI))a-=float(2*M_PI);while(a<-float(M_PI))a+=float(2*M_PI);return std::fabs(a)>float(M_PI)/2.f;}
    void every(uint32_t first,uint32_t repeat,std::function<void()> fn){scheduleTimedEvent(first,first,std::move(fn),repeat);}
    void justEngagedWith(uint64_t who) override {
        if(auto* d=findNearestCreature(mgtdata::kDelrissa,200.f);d&&!creatureEngaged(*d))attackStart(*d,who);
        scheduler.schedule(5000,[this](LocalTaskContext& c){if(healthBelowPct(25))doCastSelf(kHealingPotion,true);else c.repeat(1000);});
        if(isHeroic()) // 4.1900 IsHeroic(): Medallion of Immunity out of a lost control, checked every second from 2 s (1 min)
            scheduler.schedule(2000,[this](LocalTaskContext& c){if(lostControl()){trinketEscape(46227);c.repeat(60000);}else c.repeat(1000);});
        switch(entry) {
            case kKagani:
                every(5500,15000,[this]{doCastVictim(kGouge);});
                every(6000,10000,[this]{doCastVictim(kEviscerate);});
                every(1000,30000,[this]{vanished=true;resetAllThreat();if(const uint64_t t=selectTarget(Select::Random,0))addThreat(t,1000);});
                scheduler.schedule(9000,[this](LocalTaskContext& c){if(victimCasting()){doCastVictim(kKick);c.repeat(15000);}else c.repeat(1000);});
                scheduler.schedule(9000,[this](LocalTaskContext& c){if(behindVictim()){doCastVictim(kBackstab);c.repeat(5000);}else c.repeat(1000);});
                break;
            case kEllris:
                every(3000,12000,[this]{doCastRandomTarget(kImmolate,0,20.f);});
                every(1000,5000,[this]{doCastVictim(kShadowBolt);});
                every(10000,18000,[this]{doCastRandomTarget(kSeedOfCorruption,0,30.f);});
                every(6000,13000,[this]{doCastRandomTarget(kCurseOfAgony,0,30.f);});
                every(15000,15000,[this]{doCastRandomTarget(kFear,0,20.f);});
                break;
            case kEramas:
                every(6000,10000,[this]{doCastVictim(kKnockdown);});
                every(3000,10000,[this]{doCastVictim(kSnapKick);});
                every(3000,10000,[this]{doCastVictim(kFistsOfArcane);});
                break;
            case kYazzai:
                every(1000,20000,[this]{doCastRandomTarget(kPolymorph);});
                every(8000,20000,[this]{doCastRandomTarget(kBlizzard);});
                every(12000,12000,[this]{doCastVictim(kIceLance);});
                every(10000,10000,[this]{doCastVictim(kConeOfCold);});
                every(3000,8000,[this]{doCastVictim(kFrostbolt);});
                every(5000,15000,[this]{if(selectTarget(Select::MinDistance,0,8.f,true))doCastAOE(kBlink);});
                scheduler.schedule(1000,[this](LocalTaskContext& c){if(healthBelowPct(35)&&!iceBlocked){iceBlocked=true;doCastSelf(kIceBlock,true);}else c.repeat();});
                break;
            case kSalaris:
                doCastAOE(kBattleShout);
                every(6000,10000,[this]{doCastVictim(kIntercept);});
                every(10000,16000,[this]{doCastVictim(kDisarm);});
                every(18000,15000,[this]{doCastVictim(kHamstring);});
                every(4000,10000,[this]{doCastVictim(kMortalStrike);});
                every(8000,15000,[this]{doCastAOE(kPiercingHowl);});
                every(1000,18000,[this]{doCastAOE(kFrighteningShout);});
                break;
            case kGaraxxas:
                every(8000,15000,[this]{doCastVictim(kAimedShot);});
                every(6000,15000,[this]{doCastVictim(kConcussiveShot);});
                every(10000,10000,[this]{doCastVictim(kMultiShot);});
                every(1000,2500,[this]{doCastVictim(kShoot);});
                break;
            case kApoko:
                every(10000,120000,[this]{doCastAOE(kWarStomp);});
                every(14000,15000,[this]{doCastRandomTarget(kPurge,0,30.f);});
                every(12000,15000,[this]{if(auto* t=doSelectLowestHpFriendly(40.f,1000))doCast(t->guid,kLesserHealingWave);});
                every(8000,12000,[this]{doCastVictim(kFrostShock);});
                break;
            case kZelfan:
                every(20000,20000,[this]{doCastVictim(kGoblinDragonGun);});
                every(5000,20000,[this]{doCastRandomTarget(kFelIronBomb,0,15.f);});
                break;
            default:break;
        }
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(vanished&&entry==kKagani&&withinMeleeRange(me().targetGuid)){vanished=false;doCastVictim(kKidneyShot);}
        if(casting())return;
        scheduler.update(diff);
        if(ranged&&withinDist(me().targetGuid,20.f))holdChase(true);else if(ranged)holdChase(false);
        doMeleeAttackIfReady();
    }
};

// port 24664 boss_felblood_kaelthas EasternKingdoms/MagistersTerrace/boss_felblood_kaelthas.cpp
/// 4.1599 boss_felblood_kaelthas (BossAI). Engaged: Fireball at his victim at once (3-4.5 s), Phoenix with his line at 15 s (60 s),
/// Flame Strike at a random target within 100 yd with his line at 22 s (25 s). At 50 %: his casts stopped, interrupt immunity,
/// Teleport Center, his timers end and he stands still; every 10-15 s (first at 5 s) his summons chase a random character; the
/// Gravity Lapse sequence: his line (first or recast), Gravity Lapse; 4 s later three Arcane Spheres and his channel; 30 s later
/// the channel ends with his tired line and Power Feedback; 10 s later the sequence again. A lethal hit leaves him at 1 health:
/// his summons gone, his death line, passive and immune, the emote spells at 0 / 3 / 7 / 9 s and his death 11 s later.
/// Deviations: Flame Strike 44192, Phoenix 44194 and Summon Arcane Sphere 44265 are refused summons: the port summons the Flame
/// Strike trigger at the target, the Phoenix beside him and the spheres around him. The per-character Gravity Lapse teleports
/// (44219-44223), the knock-up with its damage (44226) and the flight (44227) are refused and not carried; Power Feedback 44233
/// is refused (its self-stun) - he only stands for its 10 s. The intro (DoAction DATA_KAEL_INTRO after six counted kills: his two
/// intro lines and 35 s immune) is not run: nothing in the pinned data sends that action, so he is attackable from the start.
/// The escape orb is not unlocked at his death (the realm has no flag on it).
struct PortFelbloodKaelthas : LocalBossAI {
    enum : uint32_t { kFireball=44189, kTeleportCenter=44218, kGravityLapseInitial=44224, kGravityLapseChannel=44251,
                      kEmoteExclamation=48348, kEmotePoint=48349, kEmoteRoar=48350 };
    enum : uint8_t { kSayPhoenix=1, kSayFlamestrike=2, kSayGravityLapse=3, kSayTired=4, kSayRecastGravity=5, kSayDeath=6 };
    bool dying=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        dying=false;invincible=false;
        scheduleHealthCheck({50},[this]{
            interruptNonMeleeSpells(); // the interrupt-effect immunity is not kept (no such immunity kind here)
            doCastSelf(kTeleportCenter,true);
            scheduler.cancelAll();
            stopMoving();holdChase(true);
            scheduleTimedEvent(5000,5000,[this]{
                for(const auto id:summons)if(auto* s=g.npc(id))if(const uint64_t t=selectTarget(Select::Random,0,0.f,true))attackStart(*s,t);
            },10000,15000);
            gravityLapse(true);
        });
    }
    void gravityLapse(bool first) {
        talk(first?kSayGravityLapse:kSayRecastGravity);
        doCastSelf(kGravityLapseInitial);
        scheduler.schedule(4000,[this](LocalTaskContext&){
            for(uint8_t i=0;i<3;++i) {
                const float a=float(i)*2.094f;
                summon(mgtdata::kArcaneSphere,me().x+8.f*std::cos(a),me().y+8.f*std::sin(a),me().z+4.f,0.f,kLocalSummonTimed,30000);
            }
            doCastSelf(kGravityLapseChannel);
            scheduler.schedule(30000,[this](LocalTaskContext&){
                interruptNonMeleeSpells();
                talk(kSayTired);
                scheduler.schedule(10000,[this](LocalTaskContext&){gravityLapse(false);});
            });
        });
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        scheduleTimedEvent(0,0,[this]{doCastVictim(kFireball);},3000,4500);
        scheduleTimedEvent(15000,15000,[this]{
            talk(kSayPhoenix);
            const float a=me().orientation+float(M_PI)/2.f;
            summon(mgtdata::kPhoenix,me().x+5.f*std::cos(a),me().y+5.f*std::sin(a),me().z,me().orientation,kLocalSummonCorpseTimed,5000);
        },60000);
        scheduleTimedEvent(22000,22000,[this]{
            if(const uint64_t t=selectTarget(Select::Random,0,100.f)) {
                float x,y,z;if(unitPosition(t,x,y,z))summon(mgtdata::kFlameStrike,x,y,z,0.f,kLocalSummonTimed,15000);
            }
            talk(kSayFlamestrike);
        },25000);
        if(isHeroic())scheduleTimedEvent(50000,50000,[this]{doCastSelf(46165,true);doCastVictim(36819);},50000); // 4.1707 IsHeroic(): Shock Barrier 46165, Pyroblast 36819 (one target) at 50 s (50 s)
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        if(damage>=me().health) {
            damage=me().health?me().health-1:0;
            if(!dying) {
                dying=true;
                interruptNonMeleeSpells();
                setUnitFlag(kLocalUnitFlagDisableMove,true);
                setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,true);
                setReactState(0);
                scheduler.cancelAll();
                despawnSummons();
                talk(kSayDeath);
                doCastSelf(kEmoteExclamation);
                scheduler.schedule(3000,[this](LocalTaskContext&){doCastSelf(kEmotePoint);});
                scheduler.schedule(7000,[this](LocalTaskContext&){doCastSelf(kEmoteRoar);});
                scheduler.schedule(9000,[this](LocalTaskContext&){doCastSelf(kEmoteRoar);});
                scheduler.schedule(11000,[this](LocalTaskContext&){g.npcKillSelf(me(),players());});
            }
        }
        LocalBossAI::damageTaken(attacker,damage);
    }
    void updateAI(uint32_t diff) override {
        if(dying){scheduler.update(diff);return;}
        LocalBossAI::updateAI(diff);
    }
};
