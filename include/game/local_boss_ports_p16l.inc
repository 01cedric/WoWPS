// package 16: small boss scripts of AzerothCore 4e80596 (Blood Guard Porung, Eck the Ferocious, Solakar
// Flamewreath, the Infinite Corruptor, Jarien and Sothos).
// Note: Eck (heroic-only spawn), the Infinite Corruptor (heroic instance summon) and Solakar (no creature_text rows) have
// no installable creature_text groups; their Talk calls say nothing (LocalCreatureAI::talk without the group).

// port 20923 boss_porung Outland/HellfireCitadel/ShatteredHalls/boss_porung.cpp
// Blood Guard Porung (heroic Shattered Halls). JustEngagedWith: SAY_PORUNG_AGGRO, Cleave at his victim at 2-4 s
// (8-10 s). His death: the nearest Shattered Hand Scout (17693, 250 yd) gets SetData(SET_DATA_ENCOUNTER_DONE) - it stops its
// archer volleys.
struct PortPorung : LocalBossAI {
    enum : uint32_t { kCleave=15496,kScout=17693,kSetDataEncounterDone=2,evCleave=1 };
    enum : uint8_t { kSayAggro=4 };
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t who) override {LocalBossAI::justEngagedWith(who);talk(kSayAggro);events.schedule(evCleave,urand(2000,4000));}
    void justDied(uint64_t killer) override {
        LocalBossAI::justDied(killer);
        if(auto* s=findNearestCreature(kScout,250.f,true))setDataOn(*s,kSetDataEncounterDone,0);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t e=events.execute())if(e==evCleave){doCastVictim(kCleave);events.schedule(evCleave,urand(8000,10000));}
        doMeleeAttackIfReady();
    }
};

// port 17693 npc_shattered_hand_scout Outland/HellfireCitadel/ShatteredHalls/boss_porung.cpp
// the Shattered Hand Scout's gauntlet. Reset: selectable. A character within 50 yd (2D) above z -3: passive, ClearAll,
// not selectable, SAY_INVADERS_BREACHED, the walk along waypoint path 176930 (AzerothCore waypoint_data: four points), the
// Shattered Hand Zealots within 15 yd noted. It never dies (DamageTaken keeps 1 health). At the path's end it hides; the
// gauntlet's leader - Blood Guard Porung (heroic) or the Shattered Hand Blood Guard (17461) within 100 yd - casts Summon
// Gauntlet Guards (30976, a server-side spell_dbc row: SUMMON 17462 x 2 at its spell_target_position (540, 520.062,
// 255.486, 2.03333); carried by hand here) with SAY_PORUNG_ARCHERS, again every 45 s; 1 s later the noted zealots join the
// zone's combat, the leader's ready / aim lines at 3.6 / 4.8 s; 5.8 s later the Shattered Hand Archers within 100 yd shoot
// (SAY_PORUNG_FIRE 0.2 s later), then every 2-9.75 s while an archer stands. Shoot Flame Arrow (30952, refused: its target
// filter) is carried: one Flame Arrow trigger (17687) that has a character within 15 yd, no Blaze within 6 yd and is not
// the last one hit; there Explosion 30953 (658-844 fire within 10 yd) and its Blaze (go 181915, carried: for 60 s every
// 2 s Flames 30979, 876-1126 fire within 3 yd; the object is not placed). No character within 250 yd: it shows itself and
// goes 5 s later with the summoned zealots (the noted ones respawn). SetData(SET_DATA_ENCOUNTER_DONE 2) from the leader's
// death (Porung's port, the Blood Guard's SmartAI) stops everything.
struct PortShatteredHandScout : LocalCreatureAI {
    static constexpr uint32_t kPorung=20923,kBloodGuard=17461,kZealot=17462,kArcher=17427,kFlameArrow=17687;
    static constexpr float kPath[4][3]={{389.981f,315.41f,1.9339f},{419.41f,315.153f,1.94082f},{460.315f,316.022f,1.93689f},{488.624f,315.73f,1.94989f}};
    struct Blaze { float x,y,z; uint32_t ms,tickMs; };
    bool started=false,ended=false,done=false;uint8_t nextPoint=0;
    std::vector<uint64_t> firstZealots,zealots;std::vector<Blaze> blazes;
    uint64_t lastArrow=0;
    uint32_t zealotMs=0,fireMs=0,goneMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setUnitFlag(kLocalUnitFlagNotSelectable,false);}
    LocalRealmNpc* leader(){return findNearestCreature(isHeroic()?kPorung:kBloodGuard,100.f,true);} // GetPorung
    void setData(uint32_t type,uint32_t) override {if(type==2){done=true;scheduler.cancelAll();zealotMs=fireMs=0;}} // SET_DATA_ENCOUNTER_DONE
    void damageTaken(uint64_t,uint32_t& damage) override {if(damage>=me().health)damage=me().health>1?me().health-1:0;}
    void moveInLineOfSight(uint64_t who) override {
        if(started)return;
        auto* p=playerUnit(who);
        if(!p||distance2(p->x,p->y,0.f,me().x,me().y,0.f)>2500.f||p->z<=-3.f)return;
        started=true;
        setReactState(0);setUnitFlag(kLocalUnitFlagNotSelectable,true);
        talk(0); // SAY_INVADERS_BREACHED
        for(auto* z:creaturesWithEntryInRange(kZealot,15.f))firstZealots.push_back(z->guid);
        nextPoint=0;movePoint(1,kPath[0][0],kPath[0][1],kPath[0][2]);
    }
    void summonGuards() { // Summon Gauntlet Guards 30976 (spell_dbc): two zealots at its target position
        if(done)return;
        for(int i=0;i<2;++i)if(auto* z=summon(kZealot,520.062f,255.486f,2.03333f,0.f,kLocalSummonManual,0))zealots.push_back(z->guid);
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||!started||ended)return;
        if(id<4){nextPoint=uint8_t(id);movePoint(id+1,kPath[id][0],kPath[id][1],kPath[id][2]);return;}
        ended=true; // POINT_SCOUT_WP_END
        setVisible(false);
        if(auto* l=leader()){talkOf(*l,0);summonGuards();zealotMs=45000;} // SAY_PORUNG_ARCHERS
        scheduler.schedule(1000,[this](LocalTaskContext&){
            for(const uint64_t id:firstZealots)if(auto* z=g.npc(id);z&&!z->dead)g.smartSetInCombatWithZone(*z,0.f,players());
            scheduler.schedule(3600,[this](LocalTaskContext&){if(auto* l=leader())talkOf(*l,1);}); // SAY_PORUNG_READY
            scheduler.schedule(4800,[this](LocalTaskContext&){if(auto* l=leader())talkOf(*l,2);}); // SAY_PORUNG_AIM
            scheduler.schedule(5800,[this](LocalTaskContext&){
                fireArrows();
                scheduler.schedule(200,[this](LocalTaskContext&){if(auto* l=leader())talkOf(*l,3);}); // SAY_PORUNG_FIRE
                fireMs=urand(2000,9750);
            });
        });
    }
    /// The archers' Shoot Flame Arrow (spell_tsh_shoot_flame_arrow): false without an archer.
    bool fireArrows() {
        bool any=false;
        for(auto* a:creaturesWithEntryInRange(kArcher,100.f)) {
            if(a->dead)continue;
            any=true;
            std::vector<LocalRealmNpc*> picks;
            for(auto* t:creaturesWithEntryInRange(kFlameArrow,500.f)) {
                if(t->guid==lastArrow)continue;
                bool near=false;for(auto* p:players())if(p&&!p->dead&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&distance2(p->x,p->y,p->z,t->x,t->y,t->z)<=225.f){near=true;break;}
                if(!near)continue;
                bool blazed=false;for(const auto& b:blazes)if(distance2(b.x,b.y,b.z,t->x,t->y,t->z)<=36.f)blazed=true;
                if(!blazed)picks.push_back(t);
            }
            if(picks.empty())continue;
            auto* t=picks[urand(0,uint32_t(picks.size()-1))];
            lastArrow=t->guid;
            for(auto* p:players())if(p&&!p->dead&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&distance2(p->x,p->y,p->z,t->x,t->y,t->z)<=100.f)
                g.npcAuraDamage(*a,*p,30953,4,urand(658,844),players(),false); // Explosion
            blazes.push_back({t->x,t->y,t->z,60000,2000});
        }
        return any;
    }
    void updateAI(uint32_t diff) override {
        scheduler.update(diff);
        for(auto& b:blazes) {
            b.ms=b.ms>diff?b.ms-diff:0;
            if(b.tickMs>diff){b.tickMs-=diff;continue;}
            b.tickMs+=2000;
            for(auto* p:players())if(p&&!p->dead&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&distance2(p->x,p->y,p->z,b.x,b.y,b.z)<=9.f)
                g.npcAuraDamage(me(),*p,30979,4,urand(876,1126),players(),false); // the Blaze's Flames
        }
        std::erase_if(blazes,[](const Blaze& b){return !b.ms;});
        if(goneMs){if(goneMs>diff)goneMs-=diff;else{goneMs=0;despawnOrUnsummon(me());}return;}
        if(!ended||done)return;
        if(zealotMs){if(zealotMs>diff)zealotMs-=diff;else{zealotMs=45000;if(auto* l=leader()){(void)l;summonGuards();}}}
        if(fireMs){if(fireMs>diff)fireMs-=diff;else fireMs=fireArrows()?urand(2000,9750):0;}
        bool player=false;
        for(auto* p:players())if(p&&!p->dead&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&distanceTo(p->guid)<=250.f)player=true;
        if(!player) { // no character within 250 yd: reset the gauntlet
            setVisible(true);goneMs=urand(5000,5000);
            for(const uint64_t id:zealots)if(auto* z=g.npc(id);z&&!z->dead)despawnOrUnsummon(*z);
            for(const uint64_t id:firstZealots)if(auto* z=g.npc(id);z&&z->dead)z->respawnTimer=0.f; // Respawn
            zealots.clear();zealotMs=fireMs=0;scheduler.cancelAll();done=true;
        }
    }
};

// port 29932 boss_eck Northrend/Gundrak/boss_eck.cpp
// Eck the Ferocious (heroic Gundrak). InitializeAI: passive, his home at EckHomePosition, a walk to his combat start
// point, where he turns aggressive. JustEngagedWith: EMOTE_CRAZED once at 77 s, Eck Bite at his victim at 5 s (8-12 s), Eck
// Spit at his victim at 10-37 s (8-12 s), Berserk at 90 s.
// Deviations: Eck Spring (55815: a jump at a random character within 30 yd that resets his threat to it) and its initial
// cast at the start point (55837) are refused spell effects and not cast.
struct PortEck : LocalBossAI {
    enum : uint32_t { kBerserk=55816,kBite=55813,kSpit=55814,kPointStart=0,evBite=1,evSpit=2,evCrazed=3,evBerserk=4 };
    enum : uint8_t { kEmoteCrazed=1 };
    using LocalBossAI::LocalBossAI;
    void initializeAI() override {
        LocalBossAI::initializeAI();
        movePoint(kPointStart,1638.55f,919.76f,104.95f);
        self->homeX=1642.712f;self->homeY=934.646f;self->homeZ=107.205f;
        setReactState(0);
    }
    void movementInform(uint32_t type,uint32_t id) override {if(type==kLocalMotionPoint&&id==kPointStart)setReactState(2);}
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        events.schedule(evCrazed,77000);events.schedule(evBite,5000);events.schedule(evSpit,urand(10000,37000));events.schedule(evBerserk,90000);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t e=events.execute()) {
            switch(e) {
                case evCrazed:talk(kEmoteCrazed);break;
                case evBite:doCastVictim(kBite);events.schedule(evBite,urand(8000,12000));break;
                case evSpit:doCastVictim(kSpit);events.schedule(evSpit,urand(8000,12000));break;
                case evBerserk:doCastSelf(kBerserk,true);break;
                default:break;
            }
            if(casting())return;
        }
        doMeleeAttackIfReady();
    }
};

// port 10264 boss_solakar_flamewreath EasternKingdoms/BlackrockMountain/BlackrockSpire/boss_solakar_flamewreath.cpp
// Solakar Flamewreath (Upper Blackrock Spire, summoned by the rookery's last wave). InitializeAI: SAY_SUMMON and in
// combat with the zone (100 yd). War Stomp at his victim at 17-20 s (17-20 s). Out of combat for 10 s: DATA_SOLAKAR_FLAMEWREATH
// FAIL; his death: DATA_SOLAKAR_FLAMEWREATH DONE.
// The instance's waves that summon him: BlackrockSpireInstance (local_instance_ports.inc, P16). P16 FAIL is EncounterState
// FAIL 2 (it was sent as 4, SPECIAL). Deviation: the rookery hatchers (npc_rookery_hatcher) are not part of this port.
struct PortSolakarFlamewreath : LocalBossAI {
    enum : uint32_t { kWarStomp=16727,kDataSolakar=23,evWarStomp=1 };
    enum : uint8_t { kSaySummon=0 };
    uint32_t resetTimer=10000;
    using LocalBossAI::LocalBossAI;
    void reset() override {LocalBossAI::reset();resetTimer=10000;}
    void initializeAI() override {LocalBossAI::initializeAI();talk(kSaySummon);doZoneInCombat();}
    void justEngagedWith(uint64_t who) override {LocalBossAI::justEngagedWith(who);events.schedule(evWarStomp,urand(17000,20000));resetTimer=0;}
    void justDied(uint64_t killer) override {LocalBossAI::justDied(killer);setInstanceData(kDataSolakar,3);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim()) {
            if(resetTimer<=diff){setInstanceData(kDataSolakar,2);return;} // FAIL
            resetTimer-=diff;return;
        }
        resetTimer=10000;
        events.update(diff);
        if(casting())return;
        while(const uint32_t e=events.execute())if(e==evWarStomp){doCastVictim(kWarStomp);events.schedule(evWarStomp,urand(17000,20000));}
        doMeleeAttackIfReady();
    }
};

// port 32273 boss_infinite_corruptor Kalimdor/CavernsOfTime/CullingOfStratholme/boss_infinite.cpp
// the Infinite Corruptor (heroic Culling of Stratholme). Reset: his summons despawn; without the Guardian of Time event
// (DATA_GUARDIANTIME_EVENT 0) he despawns after 500 ms; the Time Rift (28409) and the Guardian of Time (32281) are summoned and,
// 2 s later, he channels Corruption of Time. JustEngagedWith: SAY_AGGRO, Void Strike at his victim at 8 s (8 s), Corrupting
// Blight at a random character within 50 yd at 12 s (12 s). His death: SAY_DEATH, the rift despawns after 1 s, the Guardian
// loses its auras, says its thanks and despawns after 5 s, DATA_SHOW_INFINITE_TIMER 0 and Corrupting Blight off every
// character. ACTION_RUN_OUT_OF_TIME: SAY_FAIL, his summons despawn and he after 500 ms.
// P16 the culling's instance port summons him on heroic (DATA_START_WAVES / DATA_SHOW_INFINITE_TIMER) and runs the Guardian of
// Time timer his reset reads (DATA_GUARDIANTIME_EVENT); without a running timer he is gone half a second after his reset.
struct PortInfiniteCorruptor : LocalBossAI {
    enum : uint32_t { kCorruptingBlight=60588,kVoidStrike=60590,kCorruptionOfTimeChannel=60422,kTimeRift=28409,kGuardianOfTime=32281,
                      kDataGuardianTimeEvent=1,kDataShowInfiniteTimer=5,kActionRunOutOfTime=7,evVoidStrike=1,evBlight=2 };
    enum : uint8_t { kSayAggro=0,kSayDeath=1,kSayFail=2,kSayThanks=0 };
    uint32_t beamTimer=0;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        if(!instanceData(kDataGuardianTimeEvent)){self->npcDespawnPending=true;self->npcDespawnDelayMs=500;}
        summon(kTimeRift,2337.6f,1270.0f,132.95f,2.79f,kLocalSummonManual,0);
        summon(kGuardianOfTime,2319.3f,1267.7f,132.8f,1.0f,kLocalSummonManual,0);
        beamTimer=1;
    }
    void justEngagedWith(uint64_t /*who*/) override {
        interruptNonMeleeSpells();
        events.schedule(evVoidStrike,8000);events.schedule(evBlight,12000);
        talk(kSayAggro);
    }
    void justDied(uint64_t /*killer*/) override {
        talk(kSayDeath);
        for(const uint64_t id:summons)if(auto* c=creatureUnit(id)) {
            if(c->entry==kTimeRift){c->npcDespawnPending=true;c->npcDespawnDelayMs=1000;}
            else {c->npcDespawnPending=true;c->npcDespawnDelayMs=5000;talkBy(*c,kSayThanks);}
        }
        setInstanceData(kDataShowInfiniteTimer,0);
        for(auto* p:osony::instancePlayers(*this))removeAuraFromPlayer(p->guid,kCorruptingBlight);
    }
    void doAction(int32_t param) override {
        if(self->dead||param!=int32_t(kActionRunOutOfTime))return;
        talk(kSayFail);despawnSummons();
        self->npcDespawnPending=true;self->npcDespawnDelayMs=500;
    }
    void updateAI(uint32_t diff) override {
        if(beamTimer){beamTimer+=diff;if(beamTimer>=2000){castSpell(guid,kCorruptionOfTimeChannel,true);beamTimer=0;}}
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evVoidStrike:doCastVictim(kVoidStrike);events.schedule(evVoidStrike,8000);break;
            case evBlight:if(const uint64_t t=selectTarget(Select::Random,0,50.f,true))doCast(t,kCorruptingBlight);events.schedule(evBlight,12000);break;
            default:break;
        }
        doMeleeAttackIfReady();
    }
};

// port 16101 boss_jarien EasternKingdoms/Stratholme/boss_jarien_and_sothos.cpp
// port 16102 boss_sothos EasternKingdoms/Stratholme/boss_jarien_and_sothos.cpp
// port 16101 boss_jarien, 16102 boss_sothos EasternKingdoms/Stratholme/boss_jarien_and_sothos.cpp
// Jarien and Sothos (summoned at the Brazier of Beckoning). Both start passive, not attackable and immune to creatures;
// summoned: Jarien says his three lines at 0 / 6 / 12 s, Sothos his two at 3 / 9 s, and at 12 s both turn aggressive and
// attackable. Jarien: Shadow Shock at 5 s (10-12 s), Cleave at 3 s (10 s), Cripple at a random character at 11 s (30 s), Mortal
// Strike at 10 s (15 s). Sothos: Fear at 10 s (18-20 s), Shadow Bolt at 9 s (10-11 s), Shield Charge at a random character at
// 15 s (15 s), Shield Block at 3 s (10-12 s), Shield Slam at 4 s (14 s). One's death: the other back to full health with
// Vengeance and its emote at the dead one; the dead one's spirit (16103 / 16104) is summoned at its spot. The second death:
// the first one's spirit stops, turns passive and says its line, and the Jarien and Sothos Heirlooms (181083) are placed.
// Deviation: a reset after one of them died doesn't respawn the dead partner (it is a summon, gone with its corpse).
struct PortJarienSothos : LocalBossAI {
    enum : uint32_t { kJarien=16101,kSothos=16102,kSpiritJarien=16103,kSpiritSothos=16104,kHeirlooms=181083,kVengeance=27650,
                      kMortalStrike=16856,kShadowShock=22575,kCripple=20812,kCleave=15284,
                      kShieldCharge=15749,kShieldSlam=15655,kShieldBlock=12169,kShadowBolt=27646,kFear=27641 };
    bool talked=false,partnerDied=false;
    bool jarien() const {return entry==kJarien;}
    using LocalBossAI::LocalBossAI;
    void initializeAI() override {
        LocalBossAI::initializeAI();
        setReactState(0);setUnitFlag(kLocalUnitFlagNonAttackable,true);setUnitFlag(kLocalUnitFlagImmuneToNpc,true);
    }
    void reset() override {scheduler.cancelAll();partnerDied=false;LocalBossAI::reset();}
    void fightReady() {talked=true;setReactState(2);setUnitFlag(kLocalUnitFlagNonAttackable,false);setUnitFlag(kLocalUnitFlagImmuneToNpc,false);}
    void isSummonedBy(uint64_t /*summoner*/) override {
        if(jarien()) {
            talk(0);
            scheduler.schedule(6000,[this](LocalTaskContext&){talk(1);});
            scheduler.schedule(12000,[this](LocalTaskContext&){talk(2);fightReady();});
        } else {
            scheduler.schedule(12000,[this](LocalTaskContext&){fightReady();});
            scheduler.schedule(3000,[this](LocalTaskContext&){talk(0);});
            scheduler.schedule(9000,[this](LocalTaskContext&){talk(1);});
        }
    }
    void justDied(uint64_t killer) override {
        LocalBossAI::justDied(killer);
        if(auto* other=findNearestCreature(jarien()?kSothos:kJarien,200.f,true))doActionOf(*other,0);
        summon(jarien()?kSpiritJarien:kSpiritSothos,me().x,me().y,me().z,me().orientation,kLocalSummonTimedOrDead,0);
        if(partnerDied&&killer) {
            // HandleBothDead: the spirit of the one dying now
            if(auto* s=findNearestCreature(jarien()?kSpiritJarien:kSpiritSothos,100.f,true)){setReactState(0);talkBy(*s,0);}
            summonGameObject(kHeirlooms,3423.389893f,-3055.571045f,136.49837f,5.707379f,0);
        }
    }
    void doAction(int32_t action) override {
        if(action!=0)return; // ACTION_PARTNER_DEAD
        me().health=me().maxHealth;doCastSelf(kVengeance);
        if(auto* other=findNearestCreature(jarien()?kSothos:kJarien,200.f,false))talk(jarien()?3:2,other->guid);
        partnerDied=true;
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        if(jarien()) {
            scheduler.schedule(5000,[this](LocalTaskContext& c){doCastVictim(kShadowShock);c.repeat(10000,12000);});
            scheduler.schedule(3000,[this](LocalTaskContext& c){doCastVictim(kCleave);c.repeat(10000,10000);});
            scheduler.schedule(11000,[this](LocalTaskContext& c){doCastRandomTarget(kCripple);c.repeat(30000,30000);});
            scheduler.schedule(10000,[this](LocalTaskContext& c){doCastVictim(kMortalStrike);c.repeat(15000,15000);});
        } else {
            scheduler.schedule(10000,[this](LocalTaskContext& c){doCastAOE(kFear);c.repeat(18000,20000);});
            scheduler.schedule(9000,[this](LocalTaskContext& c){doCastAOE(kShadowBolt);c.repeat(10000,11000);});
            scheduler.schedule(15000,[this](LocalTaskContext& c){doCastRandomTarget(kShieldCharge);c.repeat(15000,15000);});
            scheduler.schedule(3000,[this](LocalTaskContext& c){doCastSelf(kShieldBlock);c.repeat(10000,12000);});
            scheduler.schedule(4000,[this](LocalTaskContext& c){doCastVictim(kShieldSlam);c.repeat(14000,14000);});
        }
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim()&&talked)return;
        if(!casting())scheduler.update(diff);
        if(updateVictim())doMeleeAttackIfReady();
    }
};
