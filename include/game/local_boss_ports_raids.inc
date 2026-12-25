// the raids' boss scripts (included right after local_creature_ports_events.inc; makeCreatureAI dispatches them).

// port 15953 boss_faerlina Northrend/Naxxramas/boss_faerlina.cpp
// Grand Widow Faerlina: her four Naxxramas Worshippers at their spots at every reset (and in the 25-character raid
// the two Followers, 4.1707); a greeting at the first character in sight;
// at the pull her line, the summons join the fight 1.2 s later, Poison Bolt Volley on her victim at 7-15 s (7-15 s)
// unless Widow's Embrace holds her, Rain of Fire at a random character at 8-18 s (8-18 s), Frenzy with its line and
// emote at 60-80 s (every minute; 30 s later while Widow's Embrace holds her). Widow's Embrace on her (a Worshipper's
// death cast) emotes, removes her Frenzy and pushes the Frenzy group back a minute. A kill line one time in four. The
// immortal flag and the frenzy-removed achievement data (persistent instance data) are not kept.
struct PortFaerlina : LocalBossAI {
    enum : uint32_t { kPoisonBoltVolley=28796, kRainOfFire=28794, kFrenzy=28798, kWidowsEmbrace=28732, kWorshipper=16506 };
    enum : uint8_t { kSayGreet=0, kSayAggro=1, kSaySlay=2, kSayDeath=3, kEmoteWidowsEmbrace=4, kEmoteFrenzy=5, kSayFrenzy=6, kGroupFrenzy=1 };
    static constexpr float kWorshippers[4][4]={{3362.66f,-3620.97f,261.08f,4.57276f},{3344.3f,-3618.31f,261.08f,4.69494f},
                                               {3356.71f,-3620.05f,261.08f,4.57276f},{3350.26f,-3619.11f,261.08f,4.67748f}};
    bool introDone=false;
    using LocalBossAI::LocalBossAI;
    bool embraced() {return g.npcAuraCount(me(),kWidowsEmbrace)>0;}
    void reset() override {
        _reset();
        if(self->dead||engaged())return;
        setInstanceCriteria(7265,7549,true); // 4.1871 SetBossState(BOSS_FAERLINA, NOT_STARTED): _faerlinaAchievement = true
        despawnSummons();
        for(const auto& p:kWorshippers)summon(kWorshipper,p[0],p[1],p[2],p[3],kLocalSummonManual,0);
        if(is25ManRaid()){summon(16505u,3347.49f,-3617.59f,261.0f,4.49f,kLocalSummonManual,0);summon(16505u,3359.64f,-3619.16f,261.0f,4.56f,kLocalSummonManual,0);} // 4.1707 Is25ManRaid(): the two Naxxramas Followers
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        talk(kSayAggro);
        scheduler.schedule(1200,[this](LocalTaskContext&){for(const auto id:summons)if(auto* s=g.npc(id);s&&!s->dead)doZoneInCombat(s);});
        scheduleTimedEvent(7000,15000,[this]{if(!embraced())doCastVictim(kPoisonBoltVolley);},7000,15000);
        scheduleTimedEvent(8000,18000,[this]{doCastRandomTarget(kRainOfFire);},8000,18000);
        scheduler.scheduleGroup(60000,80000,kGroupFrenzy,[this](LocalTaskContext& c){
            if(!embraced()){talk(kSayFrenzy);talk(kEmoteFrenzy);doCastSelf(kFrenzy,true);c.repeat(60000);}
            else c.repeat(30000);});
    }
    void moveInLineOfSight(uint64_t who) override {if(!introDone&&playerUnit(who)){talk(kSayGreet);introDone=true;}}
    void killedUnit(uint64_t who) override {if(playerUnit(who)&&!urand(0,3))talk(kSaySlay);}
    void justDied(uint64_t) override {_justDied();talk(kSayDeath);}
    void spellHit(uint64_t caster,uint32_t spell) override {
        if(spell!=kWidowsEmbrace)return;
        talk(kEmoteWidowsEmbrace);
        scheduler.rescheduleGroup(kGroupFrenzy,60000);
        removeAurasDueToSpell(kFrenzy);
        setInstanceCriteria(7265,7549,false); // 4.1871 DATA_FRENZY_REMOVED: Momma Said Knock You Out fails
        if(is25ManRaid())if(auto* c=creatureUnit(caster);c&&!c->dead)g.npcKillSelf(*c,players()); // 4.1707 Is25ManRaid(): caster->KillSelf()
    }
};

// port 14507 boss_venoxis EasternKingdoms/ZulGurub/boss_venoxis.cpp
// High Priest Venoxis: passive until pulled (every aura goes at the reset); Thrash on himself at 8 s (10-20 s);
// in his troll form Holy Nova at 5-15 s (10-24 s), Dispel Magic at 35 s (15-20 s), Holy Fire at a random character at
// 10-20 s (10-24 s), Renew at 30 s (25-30 s) and Holy Wrath at the top of his threat list within 100 yd at 15-25 s
// (12-22 s). At 50 % the troll spells stop, he takes his snake form with his line and forgets his threat: Venom Spit at
// 5 s (5-15 s), Poison Cloud at 10 s (15-20 s), a Parasitic Serpent at 30 s (15 s), Frenzy at 20 %. His death line;
// the death removes his auras (the snake form). Summon Parasitic Serpent (23866, SUMMON at TARGET_DEST_CASTER_FRONT
// 2 yd, SummonProperties 64, 60 s) is carried as the summon itself at that spot.
struct PortVenoxis : LocalBossAI {
    enum : uint32_t { kThrash=3391, kDispelMagic=23859, kRenew=23895, kHolyNova=23858, kHolyFire=23860, kHolyWrath=23979,
                      kTransform=23849, kPoisonCloud=23861, kVenomSpit=23862, kFrenzy=8269, kParasiticSerpent=14884 };
    enum : uint8_t { kSayTransform=1, kSayDeath=2, kPhaseOne=1, kPhaseTwo=2 };
    using LocalBossAI::LocalBossAI;
    void reset() override {
        _reset();
        if(self->dead||engaged())return;
        removeAllAuras();
        setReactState(0);
    }
    void summonSerpent() {
        const float o=self->orientation;
        summon(kParasiticSerpent,self->x+2.f*std::cos(o),self->y+2.f*std::sin(o),self->z,o,kLocalSummonTimed,60000);
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        setReactState(2);
        scheduler.schedule(8000,[this](LocalTaskContext& c){doCastSelf(kThrash,true);c.repeat(10000,20000);});
        scheduler.scheduleGroup(5000,15000,kPhaseOne,[this](LocalTaskContext& c){doCastSelf(kHolyNova);c.repeat(10000,24000);})
            .scheduleGroup(35000,kPhaseOne,[this](LocalTaskContext& c){doCastSelf(kDispelMagic);c.repeat(15000,20000);})
            .scheduleGroup(10000,20000,kPhaseOne,[this](LocalTaskContext& c){doCastRandomTarget(kHolyFire);c.repeat(10000,24000);})
            .scheduleGroup(30000,kPhaseOne,[this](LocalTaskContext& c){doCastSelf(kRenew);c.repeat(25000,30000);})
            .scheduleGroup(15000,25000,kPhaseOne,[this](LocalTaskContext& c){doCastMaxThreat(kHolyWrath,0,100.f,true);c.repeat(12000,22000);});
        scheduleHealthCheck({50},[this]{
            scheduler.cancelGroup(kPhaseOne);
            doCastSelf(kTransform);
            talk(kSayTransform);
            resetAllThreat();
            scheduler.scheduleGroup(5000,kPhaseTwo,[this](LocalTaskContext& c){doCastSelf(kVenomSpit);c.repeat(5000,15000);})
                .scheduleGroup(10000,kPhaseTwo,[this](LocalTaskContext& c){doCastSelf(kPoisonCloud);c.repeat(15000,20000);})
                .scheduleGroup(30000,kPhaseTwo,[this](LocalTaskContext& c){summonSerpent();c.repeat(15000);});
            scheduleHealthCheck({20},[this]{doCastSelf(kFrenzy,true);});
        });
    }
    void justDied(uint64_t) override {_justDied();talk(kSayDeath);removeAllAuras();}
};
