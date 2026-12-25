// the Wrath raids' boss scripts (included right after local_boss_ports_raids.inc; makeCreatureAI dispatches them).

// port 39747 boss_saviana_ragefire Northrend/ChamberOfAspects/RubySanctum/boss_saviana_ragefire.cpp
// Saviana Ragefire: her pull line; Enrage at 15 s (15-20 s) with its emote, Flame Breath at her victim at 10 s
// (20-30 s). At 30 s (every 50 s) she takes off - passive, 6 yd up, the other events held 15 s - and flies to her
// conflagration spot; there she faces south, says her line, and 1 s later Conflagration picks three characters
// (RAID_MODE 3 / 6: the ten-character raid): spell_saviana_conflagration_init's Flame Beacon and the Conflagration
// missile on each. 7 s after reaching the spot she lands and fights again. A kill line; the death sound.
// Flame Beacon (74453, periodic 74455 after 5 s: spell_saviana_conflagration_throwback - the beacon's holder makes
// Saviana cast its value, Conflagration 74456, at it) is carried as that cast at the holder 5 s after the missile; the
// beacon aura itself (its visual) is not kept. The hover flags and her flight animation are presentation.
struct PortSavianaRagefire : LocalBossAI {
    enum : uint32_t { kConflagrationMissile=74454, kConflagration=74456, kEnrage=78722, kFlameBreath=74403 };
    enum : uint8_t { kSayAggro=0, kSayConflagration=1, kEmoteEnraged=2, kSayKill=3, kGroupGround=1 };
    enum : uint32_t { kPointFlight=1, kPointLand=2, kPointTakeoff=3 };
    bool airborne=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {_reset();airborne=false;setReactState(2);}
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        talk(kSayAggro);
        scheduler.scheduleGroup(15000,kGroupGround,[this](LocalTaskContext& c){doCastSelf(kEnrage);talk(kEmoteEnraged);c.repeat(15000,20000);})
            .scheduleGroup(10000,kGroupGround,[this](LocalTaskContext& c){doCastVictim(kFlameBreath);c.repeat(20000,30000);});
        scheduler.schedule(30000,[this](LocalTaskContext& c){takeOff();c.repeat(65000);}); // its 50 s, then DelayEvents(15 s)
    }
    void takeOff() {
        airborne=true;
        setReactState(0);
        holdChase(true);
        movePoint(kPointTakeoff,self->x,self->y,self->z+6.f);
        scheduler.delayGroup(kGroupGround,15000);
        scheduler.schedule(2000,[this](LocalTaskContext&){movePoint(kPointFlight,3155.51f,683.844f,95.0f);});
    }
    void conflagration() {
        std::vector<uint64_t> picked;
        const int count=int(raidMode<uint32_t>(3,6,3,6)); // 4.1900 SPELLVALUE_MAX_TARGETS RAID_MODE(3, 6, 3, 6)
        for(int i=0;i<count;++i) {
            const uint64_t t=selectTarget(Select::Random,0,0.f,true);
            if(!t||std::find(picked.begin(),picked.end(),t)!=picked.end())continue;
            picked.push_back(t);
            doCast(t,kConflagrationMissile,true);
            scheduler.schedule(5000,[this,t](LocalTaskContext&){if(auto* p=playerUnit(t);p&&!p->dead&&p->health)doCast(t,kConflagration,true);});
        }
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint)return;
        if(id==kPointFlight) {
            setFacing(4.69f);
            talk(kSayConflagration);
            scheduler.schedule(1000,[this](LocalTaskContext&){conflagration();});
            scheduler.schedule(7000,[this](LocalTaskContext&){movePoint(kPointLand,3151.07f,636.443f,80.0f);});
        } else if(id==kPointLand) {
            scheduler.schedule(500,[this](LocalTaskContext&){airborne=false;setReactState(2);holdChase(false);moveChase();});
        }
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        scheduler.update(diff);
        if(casting()||airborne)return;
        doMeleeAttackIfReady();
    }
    void killedUnit(uint64_t who) override {if(playerUnit(who))talk(kSayKill);}
    void justDied(uint64_t) override {_justDied();}
};

// port 39751 boss_baltharus_the_warborn Northrend/ChamberOfAspects/RubySanctum/boss_baltharus_the_warborn.cpp
// Baltharus the Warborn: his pull line; Cleave at his victim at 11 s (24 s), Enervating Brand at two random
// characters within 45 yd not yet branded at 13 s (26 s), Blade Tempest at 15 s (24 s). Below 50 % (the ten-character
// raid's one split; 4.1895 the 25-character raid splits at 66 % and 33 %, and brands four) Repelling Wave and Clear Debuffs, 1 s later his clone (39899) at his spot with his health, passive
// for 2 s, then in the fight; his clone line. A kill line, his death line. Enervating Brand (74502, 10 s, periodic 74505
// every 2 s: spell_baltharus_enervating_brand_trigger - the branded character's allies within 12 yd lose 3 % damage and
// healing done, and Baltharus gains Siphoned Might 74507 per hit) is carried as those ticks from the port: Siphoned Might
// on Baltharus for each character within 12 yd of the branded one, refreshed rather than stacked (the realm's creature
// buffs keep one application per caster). The brand's own aura and its -3 % on the characters (74502, 74505: the
// generator refuses their effects and script) are not kept; the port tracks who is branded for the target choice. The Xerestrasza intro, the barrier channel and the spawn
// visual are not kept.
struct PortBaltharus : LocalBossAI {
    enum : uint32_t { kSiphonedMight=74507, kCleave=40504, kBladeTempest=75125,
                      kRepellingWave=74509, kClearDebuffs=34098, kClone=39899 };
    enum : uint8_t { kSayAggro=1, kSayKill=2, kSayClone=3, kSayDeath=4 };
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        talk(kSayAggro);
        interruptNonMeleeSpells();
        scheduler.schedule(11000,[this](LocalTaskContext& c){doCastVictim(kCleave);c.repeat(24000);})
            .schedule(13000,[this](LocalTaskContext& c){brandTwo();c.repeat(26000);})
            .schedule(15000,[this](LocalTaskContext& c){doCastSelf(kBladeTempest);c.repeat(24000);});
        // 4.1895 !Is25ManRaid(): EVENT_CHECK_HEALTH1 (50 %); the 25-player raid EVENT_CHECK_HEALTH2 / 3 (66 % and 33 %).
        const auto split=[this]{
            doCastSelf(kRepellingWave);
            doCastSelf(kClearDebuffs,true);
            scheduler.schedule(1000,[this](LocalTaskContext&){
                talk(kSayClone);
                if(auto* clone=summon(kClone,self->x,self->y,self->z,self->orientation,kLocalSummonCorpse,0))clone->health=std::min(clone->maxHealth,self->health);
            });
        };
        if(!is25ManRaid())scheduleHealthCheck({50},split);else scheduleHealthCheck({66,33},split);
    }
    std::vector<uint64_t> branded; // the characters whose brand (10 s) runs
    void brandTwo(){brandTargets(*this,branded,raidMode<uint8_t>(2,4,2,4));} // 4.1895 RAID_MODE<uint8>(2, 4, 2, 4)
    // `count` random characters within 45 yd not branded, each with the brand's five ticks (every 2 s for 10 s)
    // around it from `owner` (Baltharus or a clone): Siphoned Might on the owner for each character within 12 yd.
    static void brandTargets(LocalBossAI& owner,std::vector<uint64_t>& branded,uint8_t count) {
        for(int i=0;i<count;++i) {
            uint64_t t=0;
            for(int tries=0;tries<8&&!t;++tries) {
                const uint64_t c=owner.selectTarget(Select::Random,0,45.f,true,true);
                if(c&&std::find(branded.begin(),branded.end(),c)==branded.end())t=c;
            }
            if(!t)break;
            branded.push_back(t);
            for(uint32_t tick=1;tick<=5;++tick)
                owner.scheduler.schedule(2000*tick,[&owner,&branded,target=t,tick](LocalTaskContext&){
                    float x,y,z;
                    if(tick==5)std::erase(branded,target);
                    if(!owner.unitPosition(target,x,y,z))return;
                    for(auto* p:owner.players())if(p&&!p->dead&&p->health&&p->mapId==owner.me().mapId&&p->instanceId==owner.me().instanceId&&
                                                   distance2(p->x,p->y,p->z,x,y,z)<=12.f*12.f)
                        owner.addAura(kSiphonedMight,owner.guid);
                });
        }
    }
    void justSummoned(LocalRealmNpc& s) override {
        summons.push_back(s.guid);
        s.npcReactState=0;
        const uint64_t id=s.guid;
        scheduler.schedule(2000,[this,id](LocalTaskContext&){if(auto* c=g.npc(id);c&&!c->dead){c->npcReactState=255;doZoneInCombat(c);}});
    }
    void killedUnit(uint64_t who) override {if(playerUnit(who))talk(kSayKill);}
    void justDied(uint64_t) override {talk(kSayDeath);_justDied();}
};

// port 39899 npc_baltharus_the_warborn_clone Northrend/ChamberOfAspects/RubySanctum/boss_baltharus_the_warborn.cpp
// Baltharus' clone: Cleave at its victim at 5-10 s (24 s), Blade Tempest at 18-25 s (24 s), Enervating Brand at
// two random characters within 45 yd not yet branded at 10-15 s (26 s) - the brand's ticks as Baltharus' own
// (PortBaltharus::brandTargets).
struct PortBaltharusClone : LocalBossAI {
    std::vector<uint64_t> branded;
    using LocalBossAI::LocalBossAI;
    void reset() override {scheduler.cancelAll();events.reset();branded.clear();}
    void justEngagedWith(uint64_t) override {
        scheduler.cancelAll();
        scheduler.schedule(5000,10000,[this](LocalTaskContext& c){doCastVictim(PortBaltharus::kCleave);c.repeat(24000);})
            .schedule(18000,25000,[this](LocalTaskContext& c){doCastSelf(PortBaltharus::kBladeTempest);c.repeat(24000);})
            .schedule(10000,15000,[this](LocalTaskContext& c){PortBaltharus::brandTargets(*this,branded,raidMode<uint8_t>(4,10,4,10));c.repeat(26000);}); // 4.1895 RAID_MODE<uint8>(4, 10, 4, 10)
    }
    void justDied(uint64_t) override {scheduler.cancelAll();}
};

// port 33993 boss_emalon Northrend/VaultOfArchavon/boss_emalon.cpp
// Emalon the Storm Watcher: four Tempest Minions (33998) at their spots at every reset (despawned with their
// corpses); at the pull a missing set is summoned anew and all join the fight; Chain Lightning at a random target at
// 5 s (25 s), Lightning Nova at 40 s (40 s), Overcharge with its emote at 47 s (40 s), Berserk with its emote at 6 min.
// A minion's death brings a new one at a random spot 4 s later. Overcharge (64218, MaxAffectedTargets 1: one minion,
// healed to full; its periodic 64217 every 2 s stacks Overcharged, whose spell_voa_overcharge_aura at 10 stacks makes the
// minion cast Overcharged Blast 64219 and die) is carried from the port: the minion healed, a stack counted every 2 s,
// at 10 the blast and the death. The stacks' growing size and damage (+20 % per stack) are not kept, nor the Stoned aura
// a lost Wintergrasp puts on him (the realm runs no Wintergrasp control of the vault).
struct PortEmalon : LocalBossAI {
    enum : uint32_t { kOverchargedBlast=64219, kBerserk=26662, kChainLightning=64213, kLightningNova=64216, kMinion=33998 };
    enum : uint8_t { kEmoteOvercharge=0, kEmoteBerserk=2 };
    static constexpr float kMinions[4][4]={{-203.980103f,-281.287720f,91.650223f,1.598807f},{-233.489410f,-281.139282f,91.652412f,1.598807f},
                                           {-233.267578f,-297.104645f,91.681915f,1.598807f},{-203.842529f,-297.097015f,91.745163f,1.598807f}};
    std::vector<std::pair<uint64_t,uint32_t>> overcharged; // minion, stacks
    using LocalBossAI::LocalBossAI;
    void resetSummons() {
        despawnSummons();
        for(const auto& p:kMinions)summon(kMinion,p[0],p[1],p[2],p[3],kLocalSummonCorpse,0);
    }
    void reset() override {
        _reset();
        if(self->dead||engaged())return;
        setInstanceData(1,kLocalBossNotStarted); // P16 SetData(EVENT_EMALON, ...) at Reset, JustEngagedWith and JustDied
        overcharged.clear();
        resetSummons();
    }
    size_t livingMinions() {size_t n=0;for(const auto id:summons)if(auto* m=g.npc(id);m&&!m->dead&&!m->npcUnsummoned)++n;return n;}
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();setInstanceData(1,kLocalBossInProgress);
        if(livingMinions()<4)resetSummons();
        for(const auto id:summons)if(auto* m=g.npc(id);m&&!m->dead)doZoneInCombat(m);
        scheduler.schedule(5000,[this](LocalTaskContext& c){doCastRandomTarget(kChainLightning,0,0.f,false);c.repeat(25000);})
            .schedule(40000,[this](LocalTaskContext& c){doCastSelf(kLightningNova);c.repeat(40000);})
            .schedule(47000,[this](LocalTaskContext& c){overcharge();talk(kEmoteOvercharge);c.repeat(40000);})
            .schedule(360000,[this](LocalTaskContext&){doCastSelf(kBerserk,true);talk(kEmoteBerserk);})
            .schedule(2000,[this](LocalTaskContext& c){tickOvercharge();c.repeat(2000);});
    }
    void overcharge() {
        std::vector<uint64_t> living;
        for(const auto id:summons)if(auto* m=g.npc(id);m&&!m->dead&&!m->npcUnsummoned&&
            std::none_of(overcharged.begin(),overcharged.end(),[&](const auto& o){return o.first==id;}))living.push_back(id);
        if(living.empty())return;
        const uint64_t id=living[g.meleeRoll(uint32_t(living.size()-1))];
        if(auto* m=g.npc(id)){m->health=m->maxHealth;overcharged.push_back({id,0});}
    }
    void tickOvercharge() {
        for(auto it=overcharged.begin();it!=overcharged.end();) {
            auto* m=g.npc(it->first);
            if(!m||m->dead||m->npcUnsummoned){it=overcharged.erase(it);continue;}
            if(++it->second<10){++it;continue;}
            const uint64_t id=it->first;it=overcharged.erase(it);
            if(auto* minion=g.npc(id)){castSpellBy(*minion,0,kOverchargedBlast,true);}
            if(auto* minion=g.npc(id);minion&&!minion->dead)g.npcKillSelf(*minion,players());
        }
    }
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {
        if(s.entry!=kMinion||!engaged())return;
        std::erase_if(overcharged,[&](const auto& o){return o.first==s.guid;});
        scheduler.schedule(4000,[this](LocalTaskContext&){
            const auto& p=kMinions[urand(0,3)];
            summon(kMinion,p[0],p[1],p[2],p[3],kLocalSummonCorpse,0);
        });
    }
    /// 4.1871 SetBossState(DONE): instance_vault_of_archavon's death time; Earth, Wind & Fire while Archavon, Emalon and Koralon died
    /// pairwise less than a minute apart.
    void voaCriteria(){recordInstanceDeath();setInstanceCriteria(12018,12019,instanceDeathsWithin({31125,33993,35013},60));}
    void justDied(uint64_t) override {_justDied();overcharged.clear();voaCriteria();setInstanceData(1,kLocalBossDone);}
};

// port 35013 boss_koralon Northrend/VaultOfArchavon/boss_koralon.cpp
// Koralon the Flame Watcher: Burning Fury on himself at the pull; Burning Breath at 10 s (45 s), Meteor Fists at
// 30 s (45 s), Flaming Cinder at 20 s (30 s). Burning Breath (66665, a 3 s channel whose periodic trigger casts 66670 each
// second) is carried as those three 66670 casts a second apart, his turning during the breath is presentation. Meteor
// Fists (66725: spell_koralon_meteor_fists_aura - his melee hits for 15 s add Meteor Fists 66765 at the victim) is carried
// as 66765 at his victim every 1.5 s while it lasts. Flaming Cinder (66681: its 3 s periodic 66690 picks a character,
// spell_voa_flaming_cinder throws 66682 at its spot, whose trigger places 66684) is carried as 66684 at a random character
// each second for 3 s. The Stoned aura of a lost Wintergrasp is not kept.
struct PortKoralon : LocalBossAI {
    enum : uint32_t { kBurningFury=68168, kBreathTick=66670, kMeteorFistsHit=66765, kCinderFire=66684 };
    using LocalBossAI::LocalBossAI;
    /// 4.1871 SetBossState(DONE): instance_vault_of_archavon's death time; Earth, Wind & Fire while Archavon, Emalon and Koralon died
    /// pairwise less than a minute apart.
    void voaCriteria(){recordInstanceDeath();setInstanceCriteria(12018,12019,instanceDeathsWithin({31125,33993,35013},60));}
    // P16 SetData(EVENT_KORALON, NOT_STARTED / IN_PROGRESS / DONE) at Reset, JustEngagedWith and JustDied.
    void reset() override {_reset();if(!self->dead&&!engaged())setInstanceData(2,kLocalBossNotStarted);}
    void justDied(uint64_t) override {_justDied();voaCriteria();setInstanceData(2,kLocalBossDone);}
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();setInstanceData(2,kLocalBossInProgress);
        doCastSelf(kBurningFury,true);
        scheduler.schedule(10000,[this](LocalTaskContext& c){
                for(uint32_t i=0;i<3;++i)scheduler.schedule(1000*i,[this](LocalTaskContext&){doCastSelf(kBreathTick,true);});
                c.repeat(45000);})
            .schedule(30000,[this](LocalTaskContext& c){
                for(uint32_t i=1;i<=10;++i)scheduler.schedule(1500*i,[this](LocalTaskContext&){if(victim())doCastVictim(kMeteorFistsHit,true);});
                c.repeat(45000);})
            .schedule(20000,[this](LocalTaskContext& c){
                for(uint32_t i=1;i<=3;++i)scheduler.schedule(1000*i,[this](LocalTaskContext&){doCastRandomTarget(kCinderFire,0,0.f,true,true);});
                c.repeat(30000);});
    }
};

// port 38433 boss_toravon Northrend/VaultOfArchavon/boss_toravon.cpp
// Toravon the Ice Watcher: Freezing Ground at a random target at 7 s (20 s), Whiteout at 25 s (40 s); at his death
// Whiteout leaves the characters. Frozen Mallet (71993, a melee proc of Frostbite 72004) is carried as Frostbite at his
// victim every 2 s from the pull (its stacking is the realm's one application per caster). Frozen Orb (72091 force-casts
// 72092 at the Toravon Frozen Orb Stalkers, none of which the reference's creature table places) summons nothing there
// either; the Whiteout ground visual creature is presentation. The Stoned aura of a lost Wintergrasp is not kept.
struct PortToravon : LocalBossAI {
    enum : uint32_t { kFreezingGround=72090, kWhiteout=72034, kFrostbite=72004 };
    using LocalBossAI::LocalBossAI;
    // P16 SetData(EVENT_TORAVON, NOT_STARTED / IN_PROGRESS / DONE) at Reset, JustEngagedWith and JustDied.
    void reset() override {_reset();if(!self->dead&&!engaged())setInstanceData(3,kLocalBossNotStarted);}
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();setInstanceData(3,kLocalBossInProgress);
        scheduler.schedule(7000,[this](LocalTaskContext& c){doCastRandomTarget(kFreezingGround,0,0.f,false);c.repeat(20000);})
            .schedule(25000,[this](LocalTaskContext& c){doCastSelf(kWhiteout);c.repeat(40000);})
            .schedule(2000,[this](LocalTaskContext& c){if(victim()&&withinMeleeRange(victim()))doCastVictim(kFrostbite,true);c.repeat(2000);});
    }
    void justDied(uint64_t) override {
        _justDied();setInstanceData(3,kLocalBossDone);
        // InstanceScript::DoRemoveAurasDueToSpellOnPlayers(SPELL_WHITEOUT).
        for(auto* p:players())if(p&&p->mapId==self->mapId&&p->instanceId==self->instanceId)
            std::erase_if(g.npcPeriodic,[&](const auto& a){const bool gone=a.target==p->guid&&a.spell==kWhiteout;
                if(gone){g.npcControlEnded(a,p);g.npcAuraRemoved(a);}return gone;});
    }
};

// port 15954 boss_noth Northrend/Naxxramas/boss_noth.cpp
// Noth the Plaguebringer: his pull line. Ground phase: the balcony at 110 s, the warrior summons announced at
// 10 s (every 30 s) with his line and emote, 4 s later the Summon Plagued Warriors visual and two Plagued Warriors at
// random spots of the five (RAID_MODE 2 / 3; 4.1707: the 25-character counts, Blink and Cripple run). Balcony phase: his emote, Teleport (29216), passive, unselectable and rooted; a wave announced at 4 s (every
// 30 s), 4 s later the visual and the wave by his balcony count (two Plagued Champions; a Champion and a Guardian; two
// Guardians), back after 70 s with his emote and Teleport Back (29231), Berserk at the third return, the ground phase
// again. Farther than 80 yd from the room's middle he evades (IsInRoom); Reset casts Teleport Back. A kill line on a
// character, his death line - a death on the balcony puts him back on the floor first. The summons join the fight.
// Curse of the Plaguebringer (29213 / 54835, refused: the harm-on-allies trigger) is carried: in the ground phase at
// 15 s (25 s) on RAID_MODE(3, 10) random characters (SPELLVALUE_MAX_TARGETS), a curse their dispels draw (addPortAura); at
// its end (10 s, not dispelled) Wrath of the Plaguebringer (29214 / 54836) at the characters within 15 / 30 yd of the cursed:
// 3701-4301 / 5551-6451 shadow and 1314-1688 / 3151-3851 every 2 s for 10 s; Berserk 68378 (TARGET_UNIT_NEARBY_ENTRY at himself, refused) is
// carried as Berserk 64238 (the same auras at the caster). The immortal flag (persistent instance data) is not kept.
struct PortNoth : LocalBossAI {
    enum : uint32_t { kSummonVisual=29237, kTeleport=29216, kTeleportBack=29231, kBerserk=64238,
                      kPlaguedWarrior=16984, kPlaguedChampion=16983, kPlaguedGuardian=16981 };
    enum : uint32_t { kEvSummonAnnounce=3, kEvMoveToBalcony=4, kEvBlink=5, kEvMoveToGround=6, kEvSummonReal=7, kEvBalconyAnnounce=8, kEvBalconyReal=9 };
    enum : uint8_t { kSayAggro=0, kSaySummon=1, kSaySlay=2, kSayDeath=3, kEmoteSummon=4, kEmoteSummonWave=5, kEmoteBalcony=6, kEmoteBack=7, kEmoteBlink=8 };
    static constexpr float kSummonPos[5][4]={{2728.06f,-3535.38f,263.21f,2.75f},{2725.71f,-3514.80f,263.23f,2.86f},
                                             {2728.24f,-3465.08f,264.20f,3.56f},{2704.79f,-3459.17f,263.74f,4.25f},{2652.02f,-3459.13f,262.50f,5.39f}};
    static constexpr float kNothPos[4]={2684.94f,-3502.53f,261.31f,4.7f};
    uint8_t timesInBalcony=0;
    bool balcony=false;
    static constexpr uint32_t kEvCurse=10;
    struct Curse { uint64_t player; uint32_t ms; };
    struct Wrath { uint64_t player; uint32_t ticks,tickMs; };
    std::vector<Curse> curses;std::vector<Wrath> wraths;
    using LocalBossAI::LocalBossAI;
    void curseTick(uint32_t diff) {
        const bool big=is25ManRaid();
        const uint32_t curseSpell=big?54835u:29213u,wrathSpell=big?54836u:29214u;
        for(auto& c:curses) {
            if(c.ms>diff){c.ms-=diff;continue;}
            c.ms=0;removePortAura(c.player,curseSpell);
            auto* t=playerUnit(c.player);if(!t||t->dead)continue;
            const float r2=big?900.f:225.f;
            for(auto* p:players())if(p&&!p->dead&&p->mapId==self->mapId&&p->instanceId==self->instanceId&&distance2(p->x,p->y,p->z,t->x,t->y,t->z)<=r2) {
                g.npcAuraDamage(*self,*p,wrathSpell,32,big?urand(5551,6451):urand(3701,4301),players(),false);
                wraths.push_back({p->guid,5,2000});
            }
        }
        std::erase_if(curses,[](const Curse& c){return !c.ms;});
        for(auto& w:wraths) {
            if(w.tickMs>diff){w.tickMs-=diff;continue;}
            w.tickMs+=2000;--w.ticks;
            if(auto* p=playerUnit(w.player);p&&!p->dead)g.npcAuraDamage(*self,*p,wrathSpell,32,big?urand(3151,3851):urand(1314,1688),players(),false);
        }
        std::erase_if(wraths,[](const Wrath& w){return !w.ticks;});
    }
    void portAuraDispelled(uint64_t target,uint32_t,uint32_t,uint64_t) override {
        std::erase_if(curses,[&](const Curse& c){return c.player==target;}); // dispelled: no Wrath
    }
    void preUpdate(uint32_t diff) override {LocalBossAI::preUpdate(diff);curseTick(diff);}
    void setBalconyFlags(bool on){setUnitFlag(kLocalUnitFlagNotSelectable|kLocalUnitFlagDisableMove,on);}
    void startGroundPhase() {
        balcony=false;
        setReactState(2);
        setBalconyFlags(false);
        holdChase(false);moveChase();
        events.reset();
        events.schedule(kEvMoveToBalcony,110000);
        events.schedule(kEvCurse,15000); // 4.1900 EVENT_CURSE
        events.schedule(kEvSummonAnnounce,10000);
        if(is25ManRaid())events.schedule(kEvBlink,26000); // 4.1707 Is25ManRaid(): Cripple 29212 and Blink 29208 at 26 s (30 s), threat reset
    }
    void startBalconyPhase() {
        balcony=true;
        setReactState(0);
        holdChase(true);stopMoving();
        setBalconyFlags(true);
        events.reset();
        events.schedule(kEvBalconyAnnounce,4000);
        events.schedule(kEvMoveToGround,70000);
    }
    void summonHelper(uint32_t entry_,uint32_t count) {
        for(uint32_t i=0;i<count;++i){const auto& p=kSummonPos[urand(0,4)];summon(entry_,p[0],p[1],p[2],p[3],kLocalSummonManual,0);}
    }
    void reset() override {
        _reset();
        if(self->dead||engaged())return;
        doCastSelf(kTeleportBack,true);
        setBalconyFlags(false);
        setReactState(2);
        holdChase(false);
        balcony=false;timesInBalcony=0;
        curses.clear();wraths.clear();removePortAura();
    }
    void justEngagedWith(uint64_t) override {_justEngagedWith();talk(kSayAggro);startGroundPhase();}
    void justDied(uint64_t) override {
        if(self->z>270.27f){setBalconyFlags(false);nearTeleportTo(kNothPos[0],kNothPos[1],kNothPos[2],kNothPos[3]);}
        _justDied();
        talk(kSayDeath);
    }
    void killedUnit(uint64_t who) override {if(playerUnit(who)){talk(kSaySlay);naxxImmortalKill(who);}} // 4.1877 IMMORTAL_FAIL
    void executeEvent(uint32_t id) override {
        switch(id) {
        case kEvSummonAnnounce:talk(kSaySummon);talk(kEmoteSummon);events.repeat(30000);events.schedule(kEvSummonReal,4000);break;
        case kEvCurse: { // RAID_MODE(3, 10) characters
            const uint32_t spell=is25ManRaid()?54835u:29213u;
            std::vector<LocalRealmPlayer*> c;
            for(auto* p:players())if(p&&!p->dead&&p->mapId==self->mapId&&p->instanceId==self->instanceId&&distanceTo(p->guid)<=200.f)c.push_back(p);
            for(size_t i=c.size();i>1;--i)std::swap(c[i-1],c[urand(0,uint32_t(i-1))]);
            for(uint32_t i=0,n=raidMode(3u,10u);i<n&&i<c.size();++i) {
                std::erase_if(curses,[&](const Curse& k){return k.player==c[i]->guid;});
                curses.push_back({c[i]->guid,10000});addPortAura(c[i]->guid,spell,2); // DISPEL_CURSE
            }
            events.repeat(25000);
            break;
        }
        case kEvSummonReal:doCastSelf(kSummonVisual,true);summonHelper(kPlaguedWarrior,raidMode(2u,3u));break; // 4.1707 RAID_MODE(2, 3)
        case kEvBlink:resetAllThreat();doCastSelf(29212);doCastSelf(29208,true);talk(kEmoteBlink);events.repeat(30000);break;
        case kEvMoveToBalcony:talk(kEmoteBalcony);doCastSelf(kTeleport,true);startBalconyPhase();break;
        case kEvBalconyAnnounce:talk(kEmoteSummonWave);events.repeat(30000);events.schedule(kEvBalconyReal,4000);break;
        case kEvBalconyReal:
            doCastSelf(kSummonVisual,true); // visual
            // RAID_MODE(2, 4) / RAID_MODE(1, 2) + RAID_MODE(1, 2) / RAID_MODE(2, 4)
            if(timesInBalcony==0)summonHelper(kPlaguedChampion,raidMode(2u,4u));
            else if(timesInBalcony==1){summonHelper(kPlaguedChampion,raidMode(1u,2u));summonHelper(kPlaguedGuardian,raidMode(1u,2u));}
            else summonHelper(kPlaguedGuardian,raidMode(2u,4u));
            break;
        case kEvMoveToGround:
            talk(kEmoteBack);
            doCastSelf(kTeleportBack,true);
            if(++timesInBalcony==3)doCastSelf(kBerserk);
            startGroundPhase();
            break;
        default:break;
        }
    }
    void updateAI(uint32_t diff) override {
        // IsInRoom
        if(engaged()&&distance2(self->x,self->y,self->z,2684.8f,-3502.5f,261.3f)>80.f*80.f){self->smartEvadeRequested=true;return;}
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()){executeEvent(id);if(casting())return;}
        if(!balcony)doMeleeAttackIfReady();
    }
};

// port 16061 boss_razuvious Northrend/Naxxramas/boss_razuvious.cpp
// Instructor Razuvious: two Death Knight Understudies at their spots at every reset (the other two in the
// 25-character raid, 4.1707); at the pull his line, the understudies join the fight, Unbalancing Strike at his victim at 20 s
// (20 s), Disrupting Shout at 15 s (15 s), Jagged Knife at a random character within 45 yd at 10 s (10 s). A kill line,
// his taunted line when an understudy's Taunt (29060) reaches him, his death line; the understudies stay (his own
// summon list, not BossAI's), and 4.1473 Hopeless (29125: +5000 % damage taken) puts its aura on those within 12 yd
// (TARGET_UNIT_SRC_AREA_ENTRY, the living Understudies). The understudies' training talk and emotes with him out of
// combat (presentation), the Obedience Crystal's
// control of an understudy and the damage-requirement credit for a controlled one are not reproduced.
struct PortRazuvious : LocalBossAI {
    enum : uint32_t { kUnbalancingStrike=55470, kDisruptingShout=55543, kJaggedKnife=55550, kTaunt=29060, kUnderstudy=16803, kHopeless=29125 };
    enum : uint32_t { kEvUnbalancingStrike=1, kEvDisruptingShout=2, kEvJaggedKnife=3 };
    enum : uint8_t { kSayAggro=0, kSaySlay=1, kSayTaunted=2, kSayDeath=3 };
    static constexpr float kUnderstudies[2][4]={{2762.23f,-3085.07f,267.685f,1.95f},{2758.24f,-3110.97f,267.685f,3.94f}};
    using LocalBossAI::LocalBossAI;
    void reset() override {
        _reset();
        if(self->dead||engaged())return;
        despawnSummons();
        for(const auto& p:kUnderstudies)summon(kUnderstudy,p[0],p[1],p[2],p[3],kLocalSummonManual,0);
        if(is25ManRaid()){summon(kUnderstudy,2782.45f,-3088.03f,267.685f,0.75f,kLocalSummonManual,0);summon(kUnderstudy,2778.56f,-3113.74f,267.685f,5.28f,kLocalSummonManual,0);} // 4.1707 Is25ManRaid(): the other two
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        talk(kSayAggro);
        events.schedule(kEvUnbalancingStrike,20000);
        events.schedule(kEvDisruptingShout,15000);
        events.schedule(kEvJaggedKnife,10000);
        for(const auto id:summons)if(auto* s=g.npc(id);s&&!s->dead)doZoneInCombat(s);
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
        case kEvUnbalancingStrike:doCastVictim(kUnbalancingStrike);events.repeat(20000);break;
        case kEvDisruptingShout:doCastSelf(kDisruptingShout);events.repeat(15000);break;
        case kEvJaggedKnife:if(const uint64_t t=selectTarget(Select::Random,0,45.f))doCast(t,kJaggedKnife);events.repeat(10000);break;
        default:break;
        }
    }
    void killedUnit(uint64_t) override {talk(kSaySlay);}
    void spellHit(uint64_t,uint32_t spell) override {if(spell==kTaunt)talk(kSayTaunted);}
    void justDied(uint64_t) override {summons.clear();_justDied();talk(kSayDeath);doCastSelf(kHopeless,true);}
};

// port 16803 boss_razuvious_minion Northrend/Naxxramas/boss_razuvious.cpp
// Death Knight Understudy: its pull brings Instructor Razuvious into the fight (SetInCombatWithZone). The
// training emotes and the instructor's talk actions are presentation and not reproduced.
struct PortRazuviousMinion : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void justEngagedWith(uint64_t) override {if(auto* b=findNearestCreature(16061,100.f))doZoneInCombat(b);}
};

// further boss scripts the 4.1454 spell mechanisms admit: the Alterac Valley generals and captains, then five-man
// dungeon bosses (this file is the R2 block's; they are kept here rather than in another block's file).

// The Alterac Valley commanders' marshals (BattlegroundAV.h BG_AV_CreatureInfo, the AV_CPLACE_*_MARSHAL_* slots):
// Vanndar's four Dun Baldar / Icewing / Stonehearth Marshals, Drek'Thar's four Frostwolf / Iceblood / Tower Point
// Warmasters - the creatures of those entries alive within 300 yd (the battleground's slot creature; a destroyed tower's
// marshal is gone).
static constexpr uint32_t kLocalAvAllianceMarshals[4]={14763,14762,14764,14765};
static constexpr uint32_t kLocalAvHordeMarshals[4]={14773,14776,14772,14777};

/// boss_drekthar / boss_vanndar's AttackStart on the marshals (shared by both ports). Their EnterEvadeMode sends the
/// marshals home only `if (Attacked)` after ScriptedAI::EnterEvadeMode, whose Reset has cleared it: that never runs.
struct LocalAvCommanderAI : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    bool attacked=false;
    virtual const uint32_t* marshals() const=0;
    /// AttackStart: the first attack sends every marshal without a victim at the same unit.
    void marshalsAttack(uint64_t victim_) {
        if(attacked)return;
        attacked=true;
        for(int i=0;i<4;++i)if(auto* m=findNearestCreature(marshals()[i],300.f);m&&!m->targetGuid)attackStart(*m,victim_);
    }
    /// The 5 s home check: farther than 50 yd (2D) from home ScriptedAI::EnterEvadeMode and the evade line.
    bool homeCheck(uint32_t diff,uint32_t& timer,uint8_t evadeLine) {
        if(timer>diff){timer-=diff;return false;}
        timer=5000;
        if(std::hypot(self->x-self->homeX,self->y-self->homeY)>50.f){self->smartEvadeRequested=true;talk(evadeLine);return true;}
        return false;
    }
    bool due(uint32_t diff,uint32_t& timer){if(timer<=diff)return true;timer-=diff;return false;}
};

// port 11946 boss_drekthar EasternKingdoms/AlteracValley/boss_drekthar.cpp
// Drek'Thar: his pull line; Whirlwind (15589) at his victim at 1-20 s (8-18 s), Whirlwind (13736) at 1-20 s
// (7-25 s), Knockdown at 12 s (10-15 s), Frenzy at 6 s (20-30 s), a random line every 20-30 s; the first attack sends
// his four warmasters at the attacker; farther than 50 yd from home (checked every 5 s) he
// evades with his evade line. The respawn line (JustRespawned) is not said: the realm has no respawn hook for a port.
struct PortDrekthar : LocalAvCommanderAI {
    enum : uint32_t { kWhirlwind=15589, kWhirlwind2=13736, kKnockdown=19128, kFrenzy=8269 };
    enum : uint8_t { kYellAggro=0, kYellEvade=1, kYellRandom=3 };
    uint32_t whirlwindTimer=0,whirlwind2Timer=0,knockdownTimer=0,frenzyTimer=0,yellTimer=0,resetTimer=0;
    using LocalAvCommanderAI::LocalAvCommanderAI;
    const uint32_t* marshals() const override {return kLocalAvHordeMarshals;}
    void reset() override {
        whirlwindTimer=urand(1000,20000);whirlwind2Timer=urand(1000,20000);knockdownTimer=12000;frenzyTimer=6000;resetTimer=5000;
        yellTimer=urand(20000,30000);attacked=false;
    }
    void justEngagedWith(uint64_t who) override {talk(kYellAggro);marshalsAttack(who);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(due(diff,whirlwindTimer)){doCastVictim(kWhirlwind);whirlwindTimer=urand(8000,18000);}
        if(due(diff,whirlwind2Timer)){doCastVictim(kWhirlwind2);whirlwind2Timer=urand(7000,25000);}
        if(due(diff,knockdownTimer)){doCastVictim(kKnockdown);knockdownTimer=urand(10000,15000);}
        if(due(diff,frenzyTimer)){doCastVictim(kFrenzy);frenzyTimer=urand(20000,30000);}
        if(due(diff,yellTimer)){talk(kYellRandom);yellTimer=urand(20000,30000);}
        homeCheck(diff,resetTimer,kYellEvade);
        doMeleeAttackIfReady();
    }
};

// port 11948 boss_vanndar EasternKingdoms/AlteracValley/boss_vanndar.cpp
// Vanndar Stormpike: his pull line; Avatar at his victim at 3 s (15-20 s), Thunderclap at 4 s (5-15 s), Storm
// Bolt at 6 s (10-25 s), a random line every 20-30 s; his four marshals follow his first attack; farther
// than 50 yd from home (checked every 5 s) he evades with his evade line.
struct PortVanndar : LocalAvCommanderAI {
    enum : uint32_t { kAvatar=19135, kThunderclap=15588, kStormbolt=20685 };
    enum : uint8_t { kYellAggro=0, kYellEvade=1, kYellRandom=2 };
    uint32_t avatarTimer=0,thunderclapTimer=0,stormboltTimer=0,resetTimer=0,yellTimer=0;
    using LocalAvCommanderAI::LocalAvCommanderAI;
    const uint32_t* marshals() const override {return kLocalAvAllianceMarshals;}
    void reset() override {avatarTimer=3000;thunderclapTimer=4000;stormboltTimer=6000;resetTimer=5000;yellTimer=urand(20000,30000);attacked=false;}
    void justEngagedWith(uint64_t who) override {talk(kYellAggro);marshalsAttack(who);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(due(diff,avatarTimer)){doCastVictim(kAvatar);avatarTimer=urand(15000,20000);}
        if(due(diff,thunderclapTimer)){doCastVictim(kThunderclap);thunderclapTimer=urand(5000,15000);}
        if(due(diff,stormboltTimer)){doCastVictim(kStormbolt);stormboltTimer=urand(10000,25000);}
        if(due(diff,yellTimer)){talk(kYellRandom);yellTimer=urand(20000,30000);}
        homeCheck(diff,resetTimer,kYellEvade);
        doMeleeAttackIfReady();
    }
};

// port 11947 boss_galvangar EasternKingdoms/AlteracValley/boss_galvangar.cpp
// Captain Galvangar: his pull line; Cleave at his victim at 1-9 s (10-16 s), Frightening Shout at 2-19 s
// (10-15 s), Whirlwind (15589) at 1-13 s (6-10 s), Whirlwind (13736) at 5-20 s (10-25 s), Mortal Strike at 5-20 s
// (10-30 s); farther than 50 yd from home (checked every 5 s) he evades with his evade line.
struct PortGalvangar : LocalCreatureAI {
    enum : uint32_t { kCleave=15284, kFrighteningShout=19134, kWhirlwind1=15589, kWhirlwind2=13736, kMortalStrike=16856 };
    enum : uint8_t { kYellAggro=0, kYellEvade=1 };
    uint32_t cleaveTimer=0,shoutTimer=0,whirlwind1Timer=0,whirlwind2Timer=0,mortalStrikeTimer=0,resetTimer=0;
    using LocalCreatureAI::LocalCreatureAI;
    static bool due(uint32_t diff,uint32_t& timer){if(timer<=diff)return true;timer-=diff;return false;}
    void reset() override {
        cleaveTimer=urand(1000,9000);shoutTimer=urand(2000,19000);whirlwind1Timer=urand(1000,13000);whirlwind2Timer=urand(5000,20000);
        mortalStrikeTimer=urand(5000,20000);resetTimer=5000;
    }
    void justEngagedWith(uint64_t) override {talk(kYellAggro);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(due(diff,cleaveTimer)){doCastVictim(kCleave);cleaveTimer=urand(10000,16000);}
        if(due(diff,shoutTimer)){doCastVictim(kFrighteningShout);shoutTimer=urand(10000,15000);}
        if(due(diff,whirlwind1Timer)){doCastVictim(kWhirlwind1);whirlwind1Timer=urand(6000,10000);}
        if(due(diff,whirlwind2Timer)){doCastVictim(kWhirlwind2);whirlwind2Timer=urand(10000,25000);}
        if(due(diff,mortalStrikeTimer)){doCastVictim(kMortalStrike);mortalStrikeTimer=urand(10000,30000);}
        if(due(diff,resetTimer)) {
            resetTimer=5000;
            if(std::hypot(self->x-self->homeX,self->y-self->homeY)>50.f){self->smartEvadeRequested=true;talk(kYellEvade);}
        }
        doMeleeAttackIfReady();
    }
};

// port 11949 boss_balinda EasternKingdoms/AlteracValley/boss_balinda.cpp
// Captain Balinda Stonehearth: her pull line; Summon Water Elemental at 3 s (every 50 s) while she has none,
// Arcane Explosion at 5-15 s (5-15 s), Cone of Cold at her victim at 8 s (10-20 s), Fireball at 1 s (5-9 s), Frostbolt at
// 4 s (4-12 s); every 5 s: farther than 50 yd from home she evades with her evade line, her elemental farther than that
// from her home evades. The elemental takes her faction and attacks a random character within 50 yd. Below 40 % once
// Ice Block. Her summons go at the reset and her death.
struct PortBalinda : LocalBossAI {
    enum : uint32_t { kArcaneExplosion=46608, kConeOfCold=38384, kFireball=46988, kFrostbolt=46987, kSummonWaterElemental=45067,
                      kIceBlock=46604, kWaterElemental=25040 };
    enum : uint8_t { kSayAggro=0, kSayEvade=1 };
    bool hasCastIceBlock=false;
    PortBalinda(Impl& owner,const LocalRealmNpc& n):LocalBossAI(owner,n){scheduler.clearValidator();} // ScriptedAI
    void reset() override {scheduler.cancelAll();despawnSummons();}
    void justEngagedWith(uint64_t) override {
        hasCastIceBlock=false;
        talk(kSayAggro);
        scheduleTimedEvent(0,3000,[this]{if(summons.empty())doCastSelf(kSummonWaterElemental);},50000,50000);
        scheduleTimedEvent(5000,15000,[this]{doCastAOE(kArcaneExplosion);},5000,15000);
        scheduleTimedEvent(0,8000,[this]{doCastVictim(kConeOfCold);},10000,20000);
        scheduleTimedEvent(0,1000,[this]{doCastVictim(kFireball);},5000,9000);
        scheduleTimedEvent(0,4000,[this]{doCastVictim(kFrostbolt);},4000,12000);
        scheduleTimedEvent(0,5000,[this]{
            if(std::hypot(self->x-self->homeX,self->y-self->homeY)>50.f){self->smartEvadeRequested=true;talk(kSayEvade);}
            for(const auto id:summons)
                if(auto* e=g.npc(id);e&&!e->dead&&e->entry==kWaterElemental&&std::hypot(e->x-self->homeX,e->y-self->homeY)>50.f){enterEvadeModeOf(*e);break;}
        },5000,5000);
    }
    void justSummoned(LocalRealmNpc& s) override {
        attackStart(s,selectTarget(Select::Random,0,50.f,true));
        s.npcFactionOverride=g.npcFaction(*self);
        summons.push_back(s.guid);
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalCreatureAI::damageTaken(attacker,damage);
        if(healthBelowPctDamaged(40,damage)&&!hasCastIceBlock){doCastSelf(kIceBlock);hasCastIceBlock=true;}
    }
    void justDied(uint64_t) override {despawnSummons();}
    void enterEvadeMode() override {reset();}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        scheduler.update(diff);
        doMeleeAttackIfReady();
    }
};

// port 16118 boss_kormok EasternKingdoms/Scholomance/boss_kormok.cpp
// Kormok: summoned, his summon line and Bone Shield at 2 s (every 45 s, also out of combat); at the pull his line,
// Shadow Bolt Volley at his victim at 10 s (15 s), Summon Bone Minions at 15 s (12 s: spell_kormok_summon_bone_minions'
// four Summon Bone Minion at himself, the 4.1454 self-cast list); below 25 % once his enrage line and Summon Bone Mages
// (two of the four corners at random). His summons join the fight; they go at the reset. His death line. His scheduler
// holds while he casts.
struct PortKormok : LocalBossAI {
    enum : uint32_t { kShadowboltVolley=20741, kBoneShield=27688, kSummonBoneMages=27695, kSummonBoneMinions=27687 };
    enum : uint8_t { kTalkSummon=0, kTalkAggro=1, kTalkEnrage=2, kTalkDeath=3 };
    bool mages=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {mages=false;scheduler.cancelAll();despawnSummons();}
    void isSummonedBy(uint64_t) override {
        talk(kTalkSummon);
        scheduler.schedule(2000,[this](LocalTaskContext& c){doCastSelf(kBoneShield);c.repeat(45000);});
    }
    void justEngagedWith(uint64_t) override {
        talk(kTalkAggro);
        scheduler.schedule(10000,[this](LocalTaskContext& c){doCastVictim(kShadowboltVolley);c.repeat(15000);})
            .schedule(15000,[this](LocalTaskContext& c){doCastSelf(kSummonBoneMinions);c.repeat(12000);});
    }
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);doZoneInCombat(&s);}
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalCreatureAI::damageTaken(attacker,damage);
        if(!mages&&healthBelowPctDamaged(25,damage)){mages=true;talk(kTalkEnrage);doCastSelf(kSummonBoneMages);}
    }
    void justDied(uint64_t) override {talk(kTalkDeath);}
    void enterEvadeMode() override {reset();}
    void updateAI(uint32_t diff) override {
        scheduler.update(diff);
        if(!updateVictim())return;
        doMeleeAttackIfReady();
    }
};

// port 16807 boss_grand_warlock_nethekurse Outland/HellfireCitadel/ShatteredHalls/boss_nethekurse.cpp
// Grand Warlock Nethekurse: immune until his intro starts - his chamber door (182539) open; then he and the Fel Orc
// Converts within 60 yd become attackable and every 16.4-28.5 s he stops, faces the converts and 2.5 s later says one
// of his three torment lines. A convert's aggro (SET_DATA 1 1) brings his line; a convert's death (SET_DATA 1 2) - he
// stops, faces them, 0.5 s later his applause line; at the fourth his second intro line, the intro ends (in combat
// with the zone) and he attacks the nearest character within 80 yd. At the pull (not a convert's) the intro ends and,
// before four deaths, his skip line; Death Coil at a random character within 30 yd at 12.15-19.85 s (the same again)
// once below 90 %, Shadow Fissure at a random character within 60 yd at 8.1-17.3 s (8.45-9.45 s), Shadow Cleave at his
// victim at 10.95-21.85 s (1.2-23.9 s); at 25 % Dark Spin, and no melee below 25 %. A kill line, his death line.
// The torment lines' casts at himself (Death Coil 30741, Shadow Fissure 30745, Shadow Sear 30735: refused by the
// generator) are not cast - the line alone; the applause emote and the area trigger start (at_rp_nethekurse: the door
// check starts the same intro) are not reproduced.
struct PortNethekurse : LocalBossAI {
    enum : uint32_t { kDeathCoil=30500, kDarkSpin=30502, kShadowFissure=30496, kShadowCleave=30495, kPeon=17083, kChamberDoor=182539 };
    enum : uint8_t { kSaySkipIntro=0, kSayIntro2=1, kSayPeonAttacked=2, kSayPeonDies=3, kSayShadowSear=4, kSayShadowFissure=5,
                     kSayDeathCoil=6, kSaySlay=7, kSayDie=8, kGroupRp=1 };
    static constexpr float kFacing=4.572762489318847656f;
    uint8_t peonEngagedCount=0,peonKilledCount=0;
    bool canAggro=false,introStarted=false;
    using LocalBossAI::LocalBossAI;
    void setImmuneToAll(LocalRealmNpc& m,bool on){g.npcSetUnitFlags(m,kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,on);}
    void reset() override {
        healthChecks.clear();
        scheduleHealthCheck({25},[this]{doCastSelf(kDarkSpin);});
        if(const auto* b=instanceBoss())setBossState(b->bossId,kLocalBossNotStarted);
        if(!canAggro)setImmuneToAll(*self,true);
    }
    void justDied(uint64_t) override {talk(kSayDie);_justDied();}
    void setData(uint32_t data,uint32_t value) override {
        if(data!=1||engaged())return;
        if(value==1&&peonEngagedCount<=4)talk(kSayPeonAttacked);
        else if(value==2&&peonKilledCount<=4) {
            stopMoving();setFacing(kFacing);
            scheduler.scheduleGroup(500,kGroupRp,[this](LocalTaskContext&){
                talk(kSayPeonDies);
                if(++peonKilledCount==4) {
                    talk(kSayIntro2);
                    doAction(1);
                    if(const uint64_t t=nearestPlayer(80.f))attackStart(*self,t);
                }
            });
        }
    }
    uint64_t nearestPlayer(float range) {
        uint64_t best=0;float bestD=range*range;
        for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==self->mapId&&p->instanceId==self->instanceId) {
            const float d=distance2(self->x,self->y,self->z,p->x,p->y,p->z);
            if(d<=bestD){best=p->guid;bestD=d;}
        }
        return best;
    }
    void introRp() {
        scheduler.scheduleGroup(500,kGroupRp,[this](LocalTaskContext& c){
            stopMoving();setFacing(kFacing);
            c.scheduleGroup(2500,kGroupRp,[this](LocalTaskContext&){
                static constexpr uint8_t kLines[3]={kSayDeathCoil,kSayShadowFissure,kSayShadowSear};
                talk(kLines[urand(0,2)]);
            });
            c.repeat(16400,28500);
        });
    }
    void justEngagedWith(uint64_t who) override {
        if(auto* m=creatureUnit(who);m&&m->entry==kPeon)return;
        _justEngagedWith();
        doAction(1);
        scheduler.cancelAll();
        scheduler.schedule(12150,19850,[this](LocalTaskContext& c){if(healthBelowPct(90))doCastRandomTarget(kDeathCoil,0,30.f,true);c.repeat();})
            .schedule(8100,17300,[this](LocalTaskContext& c){doCastRandomTarget(kShadowFissure,0,60.f,true);c.repeat(8450,9450);})
            .schedule(10950,21850,[this](LocalTaskContext& c){doCastVictim(kShadowCleave);c.repeat(1200,23900);});
        if(peonKilledCount<4)talk(kSaySkipIntro);
    }
    void killedUnit(uint64_t) override {talk(kSaySlay);}
    void doAction(int32_t action) override {
        if(action==1){scheduler.cancelGroup(kGroupRp);setInCombatWithZone();return;} // ACTION_CANCEL_INTRO
        if(action==0&&!introStarted) { // ACTION_START_INTRO
            setImmuneToAll(*self,false);
            canAggro=true;introStarted=true;
            for(auto& m:g.npcs)
                if(m.entry==kPeon&&!m.dead&&m.mapId==self->mapId&&m.instanceId==self->instanceId&&distance2(self->x,self->y,self->z,m.x,m.y,m.z)<=60.f*60.f)
                    setImmuneToAll(m,false);
            introRp();
        }
    }
    void updateAI(uint32_t diff) override {
        scheduler.update(diff);
        if(!introStarted)
            if(const auto* door=findNearestGameObject(kChamberDoor,100.f);door&&door->instanceObject&&g.instanceObjectState(self->instanceId,*door).open)doAction(0);
        if(!updateVictim())return;
        if(casting())return;
        if(!healthBelowPct(25))doMeleeAttackIfReady();
    }
};






// port 16097 boss_isalien Kalimdor/DireMaul/boss_isalien.cpp
// Isalien: Net at a random character at 4-5 s (12-15 s), Multi-Shot the same at 7-12 s (7-12 s), Starshards at
// 20-30 s (20-30 s), Call Empyrean once at 8-10 s; below 80 % every 25-30 s she runs to a random point within 15 yd and
// 3 s later chases her victim again and casts Regrowth on herself. Her death line; her summons go at the reset. Her
// scheduler holds while she casts.
struct PortIsalien : LocalBossAI {
    enum : uint32_t { kCallEmpyrean=27639, kMultiShot=14443, kNet=12024, kStarshards=27636, kRegrowth=27637, kPointRandom=1 };
    enum : uint8_t { kSayDeath=0 };
    bool regrowthPhase=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {_reset();scheduler.cancelAll();despawnSummons();regrowthPhase=false;}
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalBossAI::damageTaken(attacker,damage);
        if(!regrowthPhase&&healthBelowPct(80)) {
            regrowthPhase=true;
            scheduler.schedule(25000,30000,[this](LocalTaskContext& c){
                const float a=float(urand(0,6283))/1000.f,r=float(urand(0,15000))/1000.f;
                holdChase(true);
                movePoint(kPointRandom,self->x+r*std::cos(a),self->y+r*std::sin(a),self->z);
                c.schedule(3000,[this](LocalTaskContext&){stopMoving();holdChase(false);moveChase();doCastSelf(kRegrowth);});
                c.repeat(25000,30000);
            });
        }
    }
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);}
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        scheduler.schedule(4000,5000,[this](LocalTaskContext& c){doCastRandomTarget(kNet);c.repeat(12000,15000);})
            .schedule(7000,12000,[this](LocalTaskContext& c){doCastRandomTarget(kMultiShot);c.repeat(7000,12000);})
            .schedule(20000,30000,[this](LocalTaskContext& c){doCastAOE(kStarshards);c.repeat(20000,30000);})
            .schedule(8000,10000,[this](LocalTaskContext&){doCastAOE(kCallEmpyrean);});
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        scheduler.update(diff);
        doMeleeAttackIfReady();
    }
    void justDied(uint64_t) override {_justDied();talk(kSayDeath);}
};


// the larger event bosses: Urok Doomhowl, Lord Valthalak, Mor Grayhoof (Blackrock Spire summon events), Terestian
// Illhoof with Kil'rek and the demon chains (Karazhan), Pathaleon the Calculator with the bridge-mob count (Mechanar).

// port 10584 boss_urok_doomhowl EasternKingdoms/BlackrockMountain/BlackrockSpire/boss_urok_doomhowl.cpp
// Urok Doomhowl: at his creation (InitializeAI) Urok Spawn on himself, his reset, his summon line and the zone
// in combat; his challenge (175584) and the pile (175621) go - the realm removes the summoned objects of those entries
// in his instance (a world spawn of the pile stays: GameObject::DespawnOrUnsummon of a spawn is not reproduced). At the
// pull Rend at his victim at 17-20 s (8-10 s), Strike at 10-12 s (8-10 s), Intimidating Roar at 25-30 s (40-45 s).
struct PortUrokDoomhowl : LocalBossAI {
    enum : uint32_t { kRend=16509, kStrike=15580, kIntimidatingRoar=16508, kUrokSpawn=16473, kGoChallenge=175584, kGoPile=175621 };
    enum : uint8_t { kSaySummon=0 };
    using LocalBossAI::LocalBossAI;
    void initializeAI() override {
        doCastSelf(kUrokSpawn,true);
        reset();
        talk(kSaySummon);
        doZoneInCombat();
        const uint32_t instance=self->instanceId,map=self->mapId;
        g.despawnObjects([&](const LocalTransientObject& o){return (o.entry==kGoChallenge||o.entry==kGoPile)&&o.instanceId==instance&&o.mapId==map;},players());
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        // The reference's event ids are the spell ids.
        events.schedule(kRend,urand(17000,20000));
        events.schedule(kStrike,urand(10000,12000));
        events.schedule(kIntimidatingRoar,urand(25000,30000));
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
        case kRend:doCastVictim(kRend);events.schedule(kRend,urand(8000,10000));break;
        case kStrike:doCastVictim(kStrike);events.schedule(kStrike,urand(8000,10000));break;
        case kIntimidatingRoar:doCastVictim(kIntimidatingRoar);events.schedule(kIntimidatingRoar,urand(40000,45000));break;
        default:break;
        }
    }
};

// port 16042 boss_lord_valthalak EasternKingdoms/BlackrockMountain/BlackrockSpire/boss_lord_valthalak.cpp
// Lord Valthalak: summoned, his line and 8 s of talking - passive, not attackable or selectable, no attack -
// then he fights (aggressive, attackable, the zone in combat). At the pull his line, Summon Spectral Assassin at 6-8 s
// (30-35 s), Shadow Wrath at his victim at 9-18 s (19-24 s). Below 40 % once Frenzy, no more assassins and 5 s of
// talking with his line; below 15 % once Shadow Bolt Volley at 12-19 s (4-6 s) and 5 s of talking with his line. The
// fight's events wait while he talks (their phase). His death sets the instance's DATA_LORD_VALTHALAK DONE (the boss
// state, as _JustDied).
struct PortValthalak : LocalBossAI {
    enum : uint32_t { kFrenzy=8269, kSummonSpectralAssassin=27249, kShadowBoltVolley=27382, kShadowWrath=27286,
                      kEvSummonAssassin=1, kEvShadowBoltVolley=2, kEvShadowWrath=3, kEvFight=4 };
    enum : uint8_t { kTalkSummon=0, kTalkAggro=1, kTalk40=2, kTalk15=3, kPhaseTalk=1, kPhaseFight=2 };
    bool frenzy40=false,frenzy15=false;
    using LocalBossAI::LocalBossAI;
    void setTalkingFlags(bool on){setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagNotSelectable,on);}
    void reset() override {_reset();setReactState(2);holdChase(false);setTalkingFlags(false);frenzy40=false;frenzy15=false;}
    void isSummonedBy(uint64_t) override {startTalking(kTalkSummon,8000);}
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        talk(kTalkAggro);
        events.setPhase(kPhaseFight);
        events.schedule(kEvSummonAssassin,urand(6000,8000),0,kPhaseFight);
        events.schedule(kEvShadowWrath,urand(9000,18000),0,kPhaseFight);
    }
    void startTalking(uint8_t group,uint32_t ms) {
        setReactState(0);
        setTalkingFlags(true);
        holdChase(true);stopMoving(); // AttackStop
        talk(group);
        events.setPhase(kPhaseTalk);
        events.schedule(kEvFight,ms,0,kPhaseTalk);
    }
    void startFighting() {
        events.setPhase(kPhaseFight);
        setReactState(2);
        setTalkingFlags(false);
        holdChase(false);moveChase();
        doZoneInCombat();
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalBossAI::damageTaken(attacker,damage);
        if(!frenzy40&&healthBelowPctDamaged(40,damage)){frenzy40=true;doCastSelf(kFrenzy);events.cancel(kEvSummonAssassin);startTalking(kTalk40,5000);}
        if(!frenzy15&&healthBelowPctDamaged(15,damage)){frenzy15=true;events.schedule(kEvShadowBoltVolley,urand(12000,19000),0,kPhaseFight);startTalking(kTalk15,5000);}
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
        case kEvFight:startFighting();break;
        case kEvSummonAssassin:doCastSelf(kSummonSpectralAssassin);events.schedule(kEvSummonAssassin,urand(30000,35000),0,kPhaseFight);break;
        case kEvShadowBoltVolley:doCastVictim(kShadowBoltVolley);events.schedule(kEvShadowBoltVolley,urand(4000,6000),0,kPhaseFight);break;
        case kEvShadowWrath:doCastVictim(kShadowWrath);events.schedule(kEvShadowWrath,urand(19000,24000),0,kPhaseFight);break;
        default:break;
        }
    }
    void updateAI(uint32_t diff) override {
        const bool talking=events.isInPhase(kPhaseTalk);
        if(!updateVictim()&&!talking)return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()){executeEvent(id);if(casting())return;}
        if(!events.isInPhase(kPhaseTalk))doMeleeAttackIfReady();
    }
};

// port 16080 boss_mor_grayhoof EasternKingdoms/BlackrockMountain/BlackrockSpire/boss_mor_grayhoof.cpp
// Mor Grayhoof: his pull line; every 5-10 s a random druid spell (Hurricane, Moonfire, Shock at large, Healing
// Touch or Rejuvenation on himself). Below 75 % his cast stops, Bear Form, the druid spells 10 s later, from 3 s on
// four random bear spells at his victim (Demoralizing Roar, Maul, Swipe) every 3 s; below 50 % Cat Form the same way
// (Shred, Rake, Ferocious Bite); below 25 % the druid spells end and the Faerie Dragon Form casts a random spell every
// 5-10 s (Arcane Explosion, Reflection, Chain Lightning at his victim, or Sleep at a random character within 50 yd,
// whose threat goes and comes back 10 s later). His death line. His scheduler holds while he casts.
struct PortMorGrayhoof : LocalBossAI {
    enum : uint32_t { kHurricane=27530, kMoonfire=27737, kShock=15605, kHealingTouch=27527, kRejuvenation=27532, kBearForm=27543,
                      kDemoralizingRoar=27551, kMaul=27553, kSwipe=27554, kCatForm=27545, kShred=27555, kRake=27556, kFerociousBite=27557,
                      kFaerieDragonForm=27546, kArcaneExplosion=22271, kReflection=27564, kChainLightning=27567, kSleep=20663 };
    enum : uint8_t { kSayAggro=0, kSayDeath=1, kPhaseHuman=0, kPhaseCat=1, kPhaseBear=2, kPhaseFaerie=3 };
    uint8_t phase=kPhaseHuman;
    uint64_t sleepTarget=0,sleepThreat=0;
    using LocalBossAI::LocalBossAI;
    void reset() override {scheduler.cancelAll();phase=kPhaseHuman;}
    void castRandomSpell(uint8_t p) {
        static constexpr uint32_t kHuman[5]={kHurricane,kMoonfire,kShock,kHealingTouch,kRejuvenation};
        static constexpr uint32_t kBear[3]={kDemoralizingRoar,kMaul,kSwipe};
        static constexpr uint32_t kCat[3]={kShred,kRake,kFerociousBite};
        static constexpr uint32_t kFaerie[4]={kArcaneExplosion,kReflection,kChainLightning,kSleep};
        switch(p) {
        case kPhaseHuman:{const uint32_t s=kHuman[urand(0,4)];if(s==kRejuvenation||s==kHealingTouch)doCastSelf(s);else doCastAOE(s);break;}
        case kPhaseBear:doCastVictim(kBear[urand(0,2)]);break;
        case kPhaseCat:doCastVictim(kCat[urand(0,2)]);break;
        case kPhaseFaerie:{
            const uint32_t s=kFaerie[urand(0,3)];
            if(s!=kSleep){doCastVictim(s);break;}
            if(const uint64_t t=selectTarget(Select::Random,0,50.f,true)) {
                doCast(t,kSleep);
                sleepTarget=t;sleepThreat=threatOf(t);
                modifyThreatByPercent(t,-100);
                scheduler.schedule(10000,[this](LocalTaskContext&){if(sleepTarget)addThreat(sleepTarget,sleepThreat);});
            }
            break;}
        default:break;
        }
    }
    void formPhase(uint8_t next,uint32_t form) {
        phase=next;
        interruptNonMeleeSpells();
        scheduler.delayGroup(kPhaseHuman,10000);
        doCastSelf(form);
        scheduler.scheduleGroup(3000,next,[this,next](LocalTaskContext& c){castRandomSpell(next);if(c.repeatCounter()<=3)c.repeat();});
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalBossAI::damageTaken(attacker,damage);
        if(phase==kPhaseHuman&&healthBelowPct(75))formPhase(kPhaseBear,kBearForm);
        else if(phase==kPhaseBear&&healthBelowPct(50))formPhase(kPhaseCat,kCatForm);
        else if(phase==kPhaseCat&&healthBelowPct(25)) {
            phase=kPhaseFaerie;
            scheduler.cancelGroup(kPhaseHuman);
            interruptNonMeleeSpells();
            doCastSelf(kFaerieDragonForm);
            scheduler.scheduleGroup(5000,10000,kPhaseFaerie,[this](LocalTaskContext& c){castRandomSpell(kPhaseFaerie);c.repeat(5000,10000);});
        }
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        talk(kSayAggro);
        scheduler.scheduleGroup(5000,10000,kPhaseHuman,[this](LocalTaskContext& c){castRandomSpell(kPhaseHuman);c.repeat();});
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        scheduler.update(diff);
        doMeleeAttackIfReady();
    }
    void justDied(uint64_t) override {_justDied();talk(kSayDeath);}
};

// port 17229 npc_kilrek EasternKingdoms/Karazhan/boss_terestian_illhoof.cpp
// Kil'rek: at the pull Amplify Flames at his victim at 2 s (10-20 s), his cast interrupted first. 4.1473 his death
// casts Broken Pact (30065, triggered) at a living Terestian - TARGET_UNIT_NEARBY_ENTRY: +25 % damage taken on him until
// Kil'rek is back (SummonKilrek removes it); Terestian's port re-summons Kil'rek 45 s after his death (SummonedCreatureDies: the realm's entry auras reach
// no SpellHit of the port).
struct PortKilrek : LocalCreatureAI {
    enum : uint32_t { kAmplifyFlames=30053, kBrokenPact=30065, kTerestian=15688 };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {scheduler.cancelAll();}
    void justDied(uint64_t) override {if(auto* t=findNearestCreature(kTerestian,200.f))doCast(t->guid,kBrokenPact,true);}
    void justEngagedWith(uint64_t) override {
        scheduler.schedule(2000,[this](LocalTaskContext& c){interruptNonMeleeSpells();doCastVictim(kAmplifyFlames);c.repeat(10000,20000);});
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        scheduler.update(diff);
        if(casting())return;
        doMeleeAttackIfReady();
    }
};

// port 17248 npc_demon_chain EasternKingdoms/Karazhan/boss_terestian_illhoof.cpp
// Demon Chains: Demon Chains (30206) on itself at its summoning; it never attacks; its death frees its sacrifice
// (Sacrifice 30115 removed from the character). The sacrifice is the character Terestian's port names (the summon is
// the port's own at the character, see PortTerestianIllhoof).
struct PortDemonChain : LocalCreatureAI {
    enum : uint32_t { kDemonChains=30206, kSacrifice=30115 };
    uint64_t sacrifice=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {sacrifice=0;sightAggro=false;setReactState(0);}
    void isSummonedBy(uint64_t) override {doCastSelf(kDemonChains,true);}
    void updateAI(uint32_t) override {}
    void justDied(uint64_t) override {
        if(!sacrifice)return;
        if(auto* p=playerUnit(sacrifice))
            std::erase_if(g.npcPeriodic,[&](const auto& a){const bool gone=a.target==p->guid&&a.spell==kSacrifice;
                if(gone){g.npcControlEnded(a,p);g.npcAuraRemoved(a);}return gone;});
    }
};

// port 15688 boss_terestian_illhoof EasternKingdoms/Karazhan/boss_terestian_illhoof.cpp
// Terestian Illhoof: Kil'rek (Summon Imp) at every reset; at the pull his line, the zone in combat, Sacrifice
// at a random character within 100 yd (not his victim) at 30 s (30 s) with his line and 1 s later the Demon Chains at
// that character, Shadow Bolt at his victim at 5 s (10 s), the two Fiendish Portals at 10 s and 11 s (his summon line
// with the second), Berserk at 10 minutes. The portals are passive. Kil'rek's death brings him back 45 s later. A
// kill line on a character, his death line. Summon Demon Chains (30120, the character's own cast at itself: a
// character-cast summon the realm does not run) is carried as Terestian's summon of the chains (17248) at the
// character, the chains' sacrifice set from the port.
struct PortTerestianIllhoof : LocalBossAI {
    enum : uint32_t { kSummonDemonChains=30120, kShadowBolt=30055, kSacrifice=30115, kBerserk=32965, kSummonImp=30066,
                      kFiendishPortal=30171, kFiendishPortal1=30179, kBrokenPact=30065, kKilrek=17229, kDemonChainNpc=17248, kPortal=17265 };
    enum : uint8_t { kSaySlay=0, kSayDeath=1, kSayAggro=2, kSaySacrifice=3, kSaySummon=4 };
    using LocalBossAI::LocalBossAI;
    void reset() override {_reset();summonKilrek();}
    void summonKilrek() {removeAurasDueToSpell(kBrokenPact);doCastSelf(kSummonImp);}
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {
        if(s.entry==kKilrek)scheduler.schedule(45000,[this](LocalTaskContext&){summonKilrek();});
    }
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);
        doZoneInCombat();
        scheduler.schedule(30000,[this](LocalTaskContext& c){
            if(const uint64_t t=selectTarget(Select::Random,0,100.f,true,false)) {
                doCast(t,kSacrifice,true);
                scheduler.schedule(1000,[this,t](LocalTaskContext&){
                    float x,y,z;
                    auto* p=playerUnit(t);
                    if(!p||p->dead||!unitPosition(t,x,y,z))return;
                    if(auto* chain=summon(kDemonChainNpc,x,y,z,p->orientation,kLocalSummonCorpse,0))
                        if(auto* ai=dynamic_cast<PortDemonChain*>(g.ensureCreatureAI(*chain,players())))ai->sacrifice=t;
                });
                talk(kSaySacrifice);
                c.repeat(30000);
            }
        }).schedule(5000,[this](LocalTaskContext& c){doCastVictim(kShadowBolt);c.repeat(10000);})
          .schedule(10000,[this](LocalTaskContext&){doCastAOE(kFiendishPortal);})
          .schedule(11000,[this](LocalTaskContext&){doCastAOE(kFiendishPortal1);talk(kSaySummon);})
          .schedule(600000,[this](LocalTaskContext&){doCastSelf(kBerserk);});
    }
    void justSummoned(LocalRealmNpc& s) override {
        if(s.entry==kPortal)s.npcReactState=0;
        summons.push_back(s.guid);
    }
    void killedUnit(uint64_t who) override {if(playerUnit(who))talk(kSaySlay);}
    void justDied(uint64_t) override {_justDied();talk(kSayDeath);}
};

// port 19220 boss_pathaleon_the_calculator Outland/TempestKeep/Mechanar/boss_pathaleon_the_calculator.cpp
// Pathaleon the Calculator: the bridge-mob count is the instance's persistent DATA_BRIDGE_MOB_DEATH_COUNT (Mechanar
// type 0, local_instance_content.hpp); below four, Greater Invisibility at his reset and he cannot be attacked (CanAIAttack:
// carried as immune to characters without the attack on sight). A bridge mob's death (its SmartAI DoAction 1) counts one;
// at the fourth Ethereal Teleport, his appear line, attackable again, the zone in combat 25 s later. At the pull his
// line, at 20 % Frenzy, his enrage line and no more wraiths; the Nether Wraiths (three: DUNGEON_MODE 3, the normal mode) at
// 10-16 s (45-50 s) with his summon line, Mana Tap at a random mana user within 40 yd at 12 s (18 s), Arcane Torrent at
// 16 s (15 s; the Mana Tap aura goes, 5000 mana first), Domination at a random character within 50 yd (not his victim)
// with its line at 10-16 s (27-40 s), 4.1473 Disgruntled Anger at 25 s (40-90 s: the nearest 22963 - its damage, haste and
// size). A kill line on a character, his death line. 4.1473 Suicide (35301: INSTAKILL of the Nether Wraiths within 30 yd,
// TARGET_UNIT_SRC_AREA_ENTRY). The heroic Arcane Explosion is not run; the equipment change is presentation. Greater
// Invisibility is removed at the appearance (the reference leaves it to the teleport).
struct PortPathaleon : LocalBossAI {
    enum : uint32_t { kArcaneTorrent=36022, kManaTap=36021, kDomination=35280, kFrenzy=36992, kEtherealTeleport=34427,
                      kGreaterInvisibility=34426, kSummonNetherWraith1=35285, kNetherWraith=21062, kSuicide=35301, kDisgruntledAnger=35289,
                      kTypeBridgeMobDeathCount=0 };
    enum : uint8_t { kSayAggro=0, kSayDomination=1, kSaySummon=2, kSayEnrage=3, kSaySlay=4, kSayDeath=5, kSayAppear=6 };
    bool enraged=false;
    using LocalBossAI::LocalBossAI;
    uint32_t bridgeCount() const {return instanceData(kTypeBridgeMobDeathCount);}
    void setAttackable(bool on){setUnitFlag(kLocalUnitFlagImmuneToPc,!on);sightAggro=on;}
    void reset() override {
        _reset();
        enraged=false;
        if(bridgeCount()<4){doCastSelf(kGreaterInvisibility);setAttackable(false);}
        else setAttackable(true);
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        scheduleHealthCheck({20},[this]{
            doCastSelf(kSuicide,true);
            doCastSelf(kFrenzy,true);
            talk(kSayEnrage);
            enraged=true;
        });
        scheduler.schedule(10000,16000,[this](LocalTaskContext& c){
            if(!enraged){for(uint32_t i=0;i<dungeonMode(3u,4u);++i)doCastSelf(kSummonNetherWraith1+i,true);talk(kSaySummon);} // 4.1707 DUNGEON_MODE(3, 4): 35285-35288
            c.repeat(45000,50000);
        }).schedule(12000,[this](LocalTaskContext& c){
            std::vector<uint64_t> users; // PowerUsersSelector(POWER_MANA, 40 yd)
            for(auto* p:players())if(p&&!p->dead&&p->health&&p->resourceType==LocalResourceType::Mana&&p->maxMana&&p->mapId==self->mapId&&
                p->instanceId==self->instanceId&&distance2(self->x,self->y,self->z,p->x,p->y,p->z)<=40.f*40.f&&threatOf(p->guid))users.push_back(p->guid);
            if(!users.empty())doCast(users[urand(0,uint32_t(users.size()-1))],kManaTap);
            c.repeat(18000);
        }).schedule(16000,[this](LocalTaskContext& c){
            removeAurasDueToSpell(kManaTap);
            self->npcMana=std::min(self->npcMaxMana,self->npcMana+5000u);
            doCastSelf(kArcaneTorrent);
            c.repeat(15000);
        }).schedule(10000,16000,[this](LocalTaskContext& c){
            if(doCastRandomTarget(kDomination,0,50.f,true,false,false))talk(kSayDomination);
            c.repeat(27000,40000);
        }).schedule(25000,[this](LocalTaskContext& c){doCastAOE(kDisgruntledAnger);c.repeat(40000,90000);});
        if(isHeroic())scheduler.schedule(8000,[this](LocalTaskContext& c){doCastAOE(15453);c.repeat(12000);}); // 4.1707 IsHeroic(): Arcane Explosion 15453 at 8 s (12 s)
        talk(kSayAggro);
    }
    void doAction(int32_t action) override {
        if(action!=1)return; // ACTION_BRIDGE_MOB_DEATH
        const uint32_t count=bridgeCount()+1;
        g.instanceStorePersistentData(self->mapId,self->instanceId,kTypeBridgeMobDeathCount,count);
        if(count>=4) {
            doCastSelf(kEtherealTeleport);
            talk(kSayAppear);
            removeAurasDueToSpell(kGreaterInvisibility);
            setAttackable(true);
            scheduler.schedule(25000,[this](LocalTaskContext&){doZoneInCombat();});
        }
    }
    void killedUnit(uint64_t who) override {if(playerUnit(who))talk(kSaySlay);}
    void justDied(uint64_t) override {_justDied();talk(kSayDeath);}
    void updateAI(uint32_t diff) override {
        scheduler.update(diff); // the appearance's 25 s, also out of combat
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        doMeleeAttackIfReady();
    }
};

// port 15932 boss_gluth Northrend/Naxxramas/boss_gluth.cpp
// Gluth: a Zombie Chow within 6.5 yd draws his gaze with his emote (SetGazeOn) unless he is already on one; at
// the pull the zone in combat, Mortal Wound at his victim at 10 s (10 s), Enrage with its emote at 22 s (22 s),
// Decimate with its emote at 110 s (110 s: RAID_MODE, the ten-character raid), Berserk at 6 minutes, a Zombie Chow
// from the middle gate every 10 s (the ten-character raid's one, attacking him), every second: on a Zombie Chow in
// melee range Chow Searcher (28404: the chows around him die) and his devour emote - no melee that update. A chow he
// kills gives him 5 % of his maximum health. Without a living character within 50 yd below 300 yd height he evades.
// Decimate (28374, the 4.1473 row edit of spell_gluth_decimate): the characters around him take Decimate 28375 (left
// at 5 %); the Zombie Chows within 22 yd are left at 5 % by Unit::DealDamage, walk to him and turn passive - the port's
// decimateChows; EFFECT_1's 3 s stun on Gluth is the port's UNIT_FLAG_STUNNED for 3 s. NOT reproduced: the Infected
// Wound immunity (ApplySpellImmune by id), Chow Searcher's 200 % radius (SPELLVALUE_RADIUS_MOD 20000 - the row's own
// radius), the immortal flag.
struct PortGluth : LocalBossAI {
    enum : uint32_t { kMortalWound=25646, kEnrage=28371, kDecimate=28374, kBerserk=26662, kChowSearcher=28404, kZombieChow=16360,
                      kEvMortalWound=1, kEvEnrage=2, kEvDecimate=3, kEvBerserk=4, kEvSummonZombie=5, kEvCanEatZombie=6 };
    enum : uint8_t { kEmoteSpotsOne=0, kEmoteDecimate=1, kEmoteEnrage=2, kEmoteDevoursAll=3 };
    static constexpr float kZombiePos[4]={3267.9f,-3172.1f,297.42f,0.94f};
    static constexpr float kZombieGates[3][4]={{3267.9f,-3172.1f,297.42f,0.94f},{3253.2f,-3132.3f,297.42f,0.f},{3308.3f,-3185.8f,297.42f,1.58f}}; // zombiePos
    uint64_t gaze=0;
    using LocalBossAI::LocalBossAI;
    void reset() override {_reset();setReactState(2);gaze=0;}
    bool victimIsChow() {auto* m=creatureUnit(victim());return m&&m->entry==kZombieChow;}
    void moveInLineOfSight(uint64_t who) override {
        if(victimIsChow())return;
        auto* m=creatureUnit(who);
        if(m&&m->entry==kZombieChow&&!m->dead&&withinDist(who,6.5f)){gaze=who;g.npcAttackCreature(*self,*m,players());talk(kEmoteSpotsOne);}
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        setInCombatWithZone();
        events.schedule(kEvMortalWound,10000);
        events.schedule(kEvEnrage,22000);
        events.schedule(kEvDecimate,raidMode(110000u,90000u)); // 4.1637 RAID_MODE(110s, 90s)
        events.schedule(kEvBerserk,360000);
        events.schedule(kEvSummonZombie,10000);
        events.schedule(kEvCanEatZombie,1000);
    }
    void justSummoned(LocalRealmNpc& s) override {
        if(s.entry==kZombieChow)attackStart(s,guid);
        summons.push_back(s.guid);
    }
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {std::erase(summons,s.guid);}
    void killedUnit(uint64_t who) override {
        if(auto* m=creatureUnit(who);m&&m->entry==kZombieChow&&!self->dead)self->health=std::min(self->maxHealth,self->health+self->maxHealth/20);
        naxxImmortalKill(who); // 4.1877 IMMORTAL_FAIL
    }
    /// spell_gluth_decimate's creature branch: the chows within the radius at 5 %, walking to Gluth, passive.
    void decimateChows() {
        for(auto& m:g.npcs) {
            if(m.entry!=kZombieChow||m.dead||m.mapId!=self->mapId||m.instanceId!=self->instanceId||
               distance2(self->x,self->y,self->z,m.x,m.y,m.z)>22.f*22.f)continue;
            const uint32_t floor=m.maxHealth/20;
            if(m.health>floor)m.health=floor;
            m.npcReactState=0;
            moveFollowBy(m,guid,0.f,0.f);
        }
    }
    bool playerInRoom() {
        for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==self->mapId&&p->instanceId==self->instanceId&&p->z<=300.f&&
            distance2(self->x,self->y,self->z,p->x,p->y,p->z)<=50.f*50.f)return true;
        return false;
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
        case kEvBerserk:doCastSelf(kBerserk,true);break;
        case kEvEnrage:talk(kEmoteEnrage);doCastSelf(kEnrage,true);events.repeat(22000);break;
        case kEvMortalWound:doCastVictim(kMortalWound);events.repeat(10000);break;
        case kEvDecimate:
            talk(kEmoteDecimate);
            if(doCastSelf(kDecimate)) {
                decimateChows();
                setUnitFlag(kLocalUnitFlagStunned,true);
                scheduler.schedule(3000,[this](LocalTaskContext&){setUnitFlag(kLocalUnitFlagStunned,false);});
            }
            events.repeat(raidMode(110000u,90000u));
            break;
        case kEvSummonZombie: // 4.1637 RAID_MODE(1, 2) chows; the 10-player normal raid's from the middle gate, else a random gate
            for(int i=0;i<raidMode(1,2);++i) {
                const float* p=spawnMode()==0?kZombiePos:kZombieGates[urand(0,2)];
                summon(kZombieChow,p[0],p[1],p[2],p[3],kLocalSummonManual,0);
            }
            events.repeat(10000);break;
        default:break;
        }
    }
    void updateAI(uint32_t diff) override {
        if(!playerInRoom()){if(engaged())self->smartEvadeRequested=true;return;}
        if(gaze){auto* m=creatureUnit(gaze);if(!m||m->dead)gaze=0;}
        if(!updateVictim())return;
        events.update(diff);
        scheduler.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            if(id==kEvCanEatZombie) {
                events.repeat(1000);
                if(victimIsChow()&&withinMeleeRange(victim())){doCastSelf(kChowSearcher,true);talk(kEmoteDevoursAll);return;}
                continue;
            }
            executeEvent(id);
            if(casting())return;
        }
        doMeleeAttackIfReady();
    }
};
