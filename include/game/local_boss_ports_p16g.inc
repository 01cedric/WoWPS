// boss ports, AzerothCore 4e80596: Molten Core (boss_baron_geddon), Ruins of Ahn'Qiraj (boss_moam, boss_buru with
// npc_buru_egg), Shadow Labyrinth (boss_murmur) and the two world bosses Doom Lord Kazzak (boss_doomlord_kazzak) and Azuregos
// (boss_azuregos). The encounter states and doors are the generated instance tables; timings are normal mode (the heroic-only
// branches are not run).
//
// Spells the generator refuses are carried by the ports, each named where it is (osony::carriedDamage: the spell's school and
// its Spell.dbc base points and die sides), with no aura, stun, knockback, pull or visual of its own.

// ================================================================ Molten Core

// port 12056 boss_baron_geddon EasternKingdoms/BlackrockMountain/MoltenCore/boss_baron_geddon.cpp
// Baron Geddon. JustEngagedWith: Inferno at 13-15 s (21-26 s), Ignite Mana at a random character without it at 7-19 s
// (27-32 s), Living Bomb at a random character at 11-16 s (11-16 s). A hit that leaves him below 2 % (and doesn't kill him):
// Inferno ends, he stops and casts Armageddon (once) with his service emote.
// Deviations:
//  * Inferno 19695 (a periodic trigger whose aura script makes him passive and replaces each tick with a custom-damage cast of
//    19698) is carried: 8 s passive and still, each second 500 fire at the characters within 20 yd, doubled at ticks 3-4,
//    quadrupled at 5-6, x6 at 7 and x10 at 8 (spell_geddon_inferno_aura's multipliers); 19698's radius is taken as 20 yd.
//  * Living Bomb 20475 (a periodic trigger that fires 20476 when it ends, refused) is carried: 8 s after it is chosen,
//    3200 fire at the characters within 18 yd of the bomb's holder (20476's damage; its knockback is not applied).
//  * Armageddon 20478 (a pacify aura with a periodic trigger) is carried: he stays passive and still for its 8 s; its own
//    effects are not applied.
struct PortBaronGeddon : LocalBossAI {
    enum : uint32_t { kInfernoCarried=19695,kIgniteMana=19659,kLivingBombCarried=20476,kArmageddonCarried=20478 };
    enum : uint8_t { kEmoteService=0 };
    bool armageddon=false;uint32_t passiveMs=0,infernoTick=0,infernoMs=0;std::vector<std::pair<uint64_t,uint32_t>> bombs;
    using LocalBossAI::LocalBossAI;
    void reset() override {LocalBossAI::reset();armageddon=false;passiveMs=0;infernoTick=0;infernoMs=0;bombs.clear();setCombatMovement(true);}
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        scheduleTimedEvent(13000,15000,[this]{infernoTick=1;infernoMs=1000;passiveMs=8000;setCombatMovement(false);stopMoving();},21000,26000);
        scheduleTimedEvent(7000,19000,[this]{if(const uint64_t t=selectTarget(Select::Random,0,0.f,true,true,-int32_t(kIgniteMana)))doCast(t,kIgniteMana);},27000,32000);
        scheduleTimedEvent(11000,16000,[this]{if(const uint64_t t=selectTarget(Select::Random,0,0.f,true))bombs.emplace_back(t,8000);},11000,16000);
    }
    void damageTaken(uint64_t a,uint32_t& damage) override {
        LocalBossAI::damageTaken(a,damage);
        if(armageddon||damage>=me().health)return;
        if(uint64_t(me().health-damage)*100<uint64_t(me().maxHealth)*2) {
            armageddon=true;infernoTick=0;passiveMs=8000;setCombatMovement(false);stopMoving();talk(kEmoteService);
        }
    }
    void updateAI(uint32_t diff) override {
        for(auto it=bombs.begin();it!=bombs.end();){if(it->second>diff){it->second-=diff;++it;continue;}if(auto* p=playerUnit(it->first);p&&!p->dead)osony::carriedDamageAround(*this,p->x,p->y,p->z,18.f,kLivingBombCarried,4,3200,3200);it=bombs.erase(it);}
        if(!updateVictim())return;
        if(infernoTick) {
            if(infernoMs<=diff) {
                static constexpr uint32_t kMult[9]={1,1,1,2,2,4,4,6,10};
                const uint32_t dmg=500*kMult[std::min<uint32_t>(infernoTick,8)];
                osony::carriedDamageAround(*this,me().x,me().y,me().z,20.f,kInfernoCarried,4,dmg,dmg);
                infernoMs=1000;if(++infernoTick>8)infernoTick=0;
            } else infernoMs-=diff;
        }
        if(passiveMs) {
            if(passiveMs<=diff){passiveMs=0;setCombatMovement(true);} else {passiveMs-=diff;scheduler.update(diff);return;}
        }
        scheduler.update(diff);
        doMeleeAttackIfReady();
    }
};

// ================================================================ Ruins of Ahn'Qiraj

// port 15340 boss_moam Kalimdor/RuinsOfAhnQiraj/boss_moam.cpp
// Moam. Reset: no mana, no regeneration. JustEngagedWith: his aggro emote, the stone phase at 90 s, Trample at 9 s
// (15 s), Drain Mana at 3 s (2-6 s). Stone phase: his emote, three Mana Fiends (front, left, right), Energize on himself, the
// drain stops; it ends after 90 s or when every fiend is dead (1 s later), then the drain resumes at 2-6 s and the next stone
// phase is at 90 s. At full mana: Energize ends (the stone phase ends 1 s later), his mana-full emote and Arcane Eruption.
// Death: Large Obsidian Chunk.
// Deviations:
//  * His mana is the port's count (creatures keep no mana here): Drain Mana 25676 (a server-side script effect whose target
//    filter picks up to six mana users and casts 25671 at each) is carried: up to six random mana-using characters within
//    40 yd lose 500 mana each and he gains it (25671's power drain base value; its script effect is not
//    run). Energize 25685 is carried as +500 mana every second while the stone phase lasts (its periodic energize); his
//    maximum mana is taken as 30000 (an estimate: the realm keeps no creature mana).
//  * Arcane Eruption 25672 is cast; it empties his count.
//  * The fiend summons 25681-25683 (dest caster front/left/right) summon 15527 directly 5 yd in that direction.
//  * Energize's stun/immunity part is carried as: unattackable and not moving while it lasts.
//  * Large Obsidian Chunk 27630 (a server-side loot spell) is not cast.
struct PortMoam : LocalBossAI {
    enum : uint32_t { kTrample=15550,kArcaneEruption=25672,kDrainCarried=25676,kEnergizeCarried=25685,kManaFiend=15527 };
    enum : uint8_t { kEmoteAggro=0,kEmoteManaFull=1,kEmoteStonePhase=2 };
    static constexpr uint32_t kMaxMana=30000;
    uint32_t mana=0,energizeMs=0;bool stone=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {LocalBossAI::reset();mana=0;energizeMs=0;stone=false;setCombatMovement(true);setUnitFlag(kLocalUnitFlagNonAttackable,false);}
    void scheduleDrain(){events.schedule(2,urand(2000,6000));}
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        talk(kEmoteAggro);
        events.schedule(3,90000);events.schedule(1,9000);events.schedule(2,3000);
    }
    void stoneStart() {
        talk(kEmoteStonePhase);
        for(const float a:{0.f,float(M_PI)/2.f,-float(M_PI)/2.f}) {
            const float o=me().orientation+a;
            if(auto* f=summon(kManaFiend,me().x+5.f*std::cos(o),me().y+5.f*std::sin(o),me().z,me().orientation,kLocalSummonCorpse,0))doZoneInCombat(f);
        }
        stone=true;energizeMs=1000;setCombatMovement(false);stopMoving();setUnitFlag(kLocalUnitFlagNonAttackable,true);
        events.cancel(2);events.schedule(4,90000);
    }
    void stoneEnd() {
        stone=false;setCombatMovement(true);setUnitFlag(kLocalUnitFlagNonAttackable,false);
        events.cancel(4);scheduleDrain();events.schedule(3,90000);
    }
    void summonedCreatureDies(LocalRealmNpc&,uint64_t) override {
        if(!stone)return;
        if(std::none_of(summons.begin(),summons.end(),[this](uint64_t id){return osony::alive(creatureUnit(id));})){events.cancel(4);events.schedule(4,1000);}
    }
    void drain() {
        std::vector<LocalRealmPlayer*> v;
        for(auto* p:osony::instancePlayers(*this))if(!p->dead&&p->resourceType==LocalResourceType::Mana&&p->maxMana&&distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=40.f*40.f)v.push_back(p);
        std::shuffle(v.begin(),v.end(),std::mt19937(urand(0,1u<<30)));
        for(size_t i=0;i<v.size()&&i<6;++i){const uint32_t d=std::min<uint32_t>(500,v[i]->mana);v[i]->mana-=d;mana=std::min(kMaxMana,mana+d);}
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        if(stone){if(energizeMs<=diff){energizeMs=1000;mana=std::min(kMaxMana,mana+500);}else energizeMs-=diff;}
        if(mana>=kMaxMana) {
            if(stone){stone=false;events.cancel(4);events.schedule(4,1000);}
            talk(kEmoteManaFull);doCastAOE(kArcaneEruption);mana=0;
        }
        while(const uint32_t e=events.execute()) {
            switch(e) {
                case 1:doCastAOE(kTrample);events.schedule(1,15000);break;
                case 2:drain();scheduleDrain();break;
                case 3:stoneStart();break;
                case 4:stoneEnd();break;
                default:break;
            }
        }
        if(!stone)doMeleeAttackIfReady();
    }
};

// port 15370 boss_buru Kalimdor/RuinsOfAhnQiraj/boss_buru.cpp
// Buru the Gorger. Evade: Full Speed, egg phase, the eggs within 150 yd respawned. JustEngagedWith: 1000000 threat on
// the attacker with his target emote, Thorns, egg phase, the eggs respawned, Full Speed removed; Dismember on his victim at
// 5 s (5 s), Gathering Speed at 2 s (9 s). In the egg phase a player's death or an egg killed by a character makes him chase
// a new random victim (threat reset, 1000000 threat, emote, Gathering Speed restarted). Below 20 %: Full Speed, the eggs
// killed, Thorns and Gathering Speed removed, the timers stop, transform phase: threat reset, his transform and Creeping
// Plague every 6 s (first at 2 s). Death: Creeping Plague removed from the characters.
// Deviations:
//  * The egg's Creature Special 7155 is the egg port telling him to chase a new victim directly.
//  * Full Speed 1557 and Gathering Speed 1834 (speed auras the generator refuses) are not cast; their timer is kept.
//  * Egg respawn (Creature::Respawn) is carried as the dead egg's respawn timer cut to 1 s.
struct PortBuru : LocalBossAI {
    enum : uint32_t { kCreepingPlague=20512,kDismember=96,kThorns=25640,kTransform=24721,kEgg=15514 };
    enum : uint8_t { kEmoteTarget=0 };
    bool eggPhase=true;
    using LocalBossAI::LocalBossAI;
    void manipulateEggs(bool respawn) {
        for(auto* e:creaturesWithEntryInRange(kEgg,150.f)) {
            if(respawn){if(e->dead)e->respawnTimer=std::min(e->respawnTimer,1.f);}
            else if(!e->dead)g.npcKillSelf(*e,players());
        }
    }
    void enterEvadeMode() override {LocalBossAI::enterEvadeMode();eggPhase=true;manipulateEggs(true);}
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        addThreat(who,1000000);talk(kEmoteTarget,who);
        doCastSelf(kThorns);eggPhase=true;manipulateEggs(true);
        events.schedule(1,5000);events.schedule(2,2000);
    }
    void chaseNewVictim() {
        if(!eggPhase)return;
        events.cancel(2);events.schedule(2,2000);
        if(const uint64_t v=selectTarget(Select::Random,0,0.f,true)){resetAllThreat();attackStart(me(),v);addThreat(v,1000000);talk(kEmoteTarget,v);}
    }
    void doAction(int32_t a) override {if(a==1)chaseNewVictim();}
    void killedUnit(uint64_t v) override {if(playerUnit(v))chaseNewVictim();}
    void damageTaken(uint64_t a,uint32_t& damage) override {
        LocalBossAI::damageTaken(a,damage);
        if(!eggPhase||damage>=me().health)return;
        if(uint64_t(me().health-damage)*100<uint64_t(me().maxHealth)*20) {
            manipulateEggs(false);
            removeAurasDueToSpell(kThorns);
            events.reset();eggPhase=false;resetAllThreat();
            events.schedule(3,2000);doCastSelf(kTransform);
        }
    }
    void justDied(uint64_t k) override {
        for(auto* p:osony::instancePlayers(*this))removeAuraFromPlayer(p->guid,kCreepingPlague);
        LocalBossAI::justDied(k);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        while(const uint32_t e=events.execute()) {
            switch(e) {
                case 1:doCastVictim(kDismember);events.schedule(1,5000);break;
                case 2:events.schedule(2,9000);break; // Gathering Speed 1834: not cast (refused)
                case 3:doCastAOE(kCreepingPlague);events.schedule(3,6000);break;
                default:break;
            }
        }
        doMeleeAttackIfReady();
    }
};

// port 15514 npc_buru_egg Kalimdor/RuinsOfAhnQiraj/boss_buru.cpp
// Buru Egg: never moves or attacks. Engaged: Buru attacks the attacker if he isn't fighting. Death: a Hive'Zara
// Hatchling summoned and set on a random target of Buru's; killed by anyone but Buru: Explode and Buru chases a new victim;
// despawns 5 s later.
// Deviations:
//  * Summon Hatchling 1881 summons 15521 directly at the egg.
//  * Explode 19593 (a dummy whose spell script casts a custom-damage 5255 per target) is carried: each character within 25 yd
//    takes 500 - 16 x distance physical damage (5255, at least 0); Buru within 25 yd with Thorns loses 7 % of his maximum health. The Buru Egg
//    Trigger 26646 is not cast.
struct PortBuruEgg : LocalCreatureAI {
    enum : uint32_t { kBuru=15370,kHatchling=15521,kExplodeCarried=19593 };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {LocalCreatureAI::reset();setCombatMovement(false);setReactState(0);}
    LocalRealmNpc* buru(){return findNearestCreature(kBuru,200.f);}
    void justEngagedWith(uint64_t who) override {if(auto* b=buru();osony::alive(b)&&!creatureEngaged(*b))attackStart(*b,who);}
    void justDied(uint64_t killer) override {
        auto* b=buru();
        if(auto* h=summon(kHatchling,me().x,me().y,me().z,me().orientation,kLocalSummonCorpse,0))
            if(osony::alive(b))if(auto* ai=g.ensureCreatureAI(*b,players()))if(const uint64_t t=ai->selectTarget(Select::Random))attackStart(*h,t);
        if(osony::alive(b)&&killer!=b->guid) {
            for(auto* p:osony::instancePlayers(*this)) {
                const float d=std::sqrt(distance2(p->x,p->y,p->z,me().x,me().y,me().z));
                if(d<=25.f&&!p->dead){const int32_t dmg=int32_t(500.f-16.f*d);if(dmg>0)osony::carriedDamage(*this,*p,kExplodeCarried,1,uint32_t(dmg),uint32_t(dmg));}
            }
            if(distance2(b->x,b->y,b->z,me().x,me().y,me().z)<=25.f*25.f&&unitHasAura(b->guid,25640)) {
                const uint32_t dmg=b->maxHealth*7/100;b->health=b->health>dmg?b->health-dmg:1;
            }
            if(auto* ai=g.ensureCreatureAI(*b,players()))ai->doAction(1);
        }
        scheduler.schedule(5000,[this](LocalTaskContext&){despawnOrUnsummon(me());});
    }
    void updateAI(uint32_t) override {}
};

// ================================================================ Shadow Labyrinth

// port 18708 boss_murmur Outland/Auchindoun/ShadowLabyrinth/boss_murmur.cpp
// Murmur. Never moves; reset at 40 % health. Out of combat, every 3.6-10.9 s while a Cabal Spellbinder is within
// 35 yd, Suppression (at most 5 targets). JustEngagedWith: Sonic Boom at 28 s (34-40 s) with his emote, its effect 1.5 s
// later; Murmur's Touch at a random character at 14.6-25.5 s (same repeat); Magnetic Pull at a random character within
// 80 yd at 15-30 s (15-30 s, or 0.5 s if the cast fails); from 3 s on, every second, a Resonance loop (5 s, then 6-18 s)
// while his victim is out of melee range or isn't attacking him. A character's hit with no victim makes him attack them.
// Deviations:
//  * Sonic Boom's effect 38795 (its spell script sets the damage to 80 % of the hit unit's current health) is carried: each
//    character within 34 yd loses 80 % of its current health as nature damage (its
//    slow and the attack-speed parts are not applied).
//  * ShouldCastResonance's "the victim isn't attacking him" half is not kept (a character's target isn't tracked): only
//    the out-of-melee-range half decides.
//  * Suppression 33332 (refused) is not cast out of combat.
//  * Murmur's Touch 33711 (refused: a C++ special case) is carried: 14 s after it is chosen, Shockwave 33686's 3563-3937
//    nature at the characters within 20 yd of the holder (its knockback and the spell_shockwave_knockback cast are not applied).
struct PortMurmur : LocalBossAI {
    enum : uint32_t { kResonance=33657,kMagneticPull=33689,kSonicBoomCast=33923,kSonicBoomCarried=38795,kShockwaveCarried=33686 };
    enum : uint8_t { kEmoteSonicBoom=0 };
    uint32_t oocMs=0,resonanceMs=0;bool resonanceArmed=false;std::vector<std::pair<uint64_t,uint32_t>> touches;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();setCombatMovement(false);
        me().health=me().maxHealth*40/100;oocMs=urand(3600,10900);resonanceMs=0;resonanceArmed=false;
    }
    bool shouldCastResonance() {
        const uint64_t v=self->targetGuid;if(!v)return true;
        if(!withinMeleeRange(v))return true;
        return false;
    }
    void damageTaken(uint64_t a,uint32_t& d) override {LocalBossAI::damageTaken(a,d);if(a&&!self->targetGuid&&playerUnit(a))attackStart(me(),a);}
    // SetGUID(GUID_MURMUR_NPCS 1): Murmur's Wrath 33331 at the creature that sent its guid (the Cabal Summoners' SmartAI
    // rows at their path's end) - the spell's one INSTAKILL at the target is carried as the creature's death.
    void setGuid(uint64_t sent,int32_t index) override {
        if(index!=1)return;
        if(auto* m=creatureUnit(sent);m&&!m->dead&&m->mapId==me().mapId&&m->instanceId==me().instanceId) {
            g.setNotice(kLocalNoticeInstakillLog,m->guid,me().guid,33331u,me()); // P20 its SMSG_SPELLINSTAKILLLOG (Murmur, the creature)
            g.npcKillSelf(*m,players());
        }
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        scheduler.schedule(28000,[this](LocalTaskContext& c){
            talk(kEmoteSonicBoom);doCastAOE(kSonicBoomCast);
            scheduler.schedule(1500,[this](LocalTaskContext&){
                for(auto* p:osony::instancePlayers(*this))
                    if(!p->dead&&distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=34.f*34.f){const uint32_t d=p->health*80/100;if(d)g.soloUnscaledHit([&]{osony::carriedDamage(*this,*p,kSonicBoomCarried,8,d,d);}); /* Solo-Balance: a share of health or an already scaled amount, never scaled again */}
            });
            c.repeat(urand(34000,40000));
        });
        scheduleTimedEvent(14600,25500,[this]{if(const uint64_t t=selectTarget(Select::Random,0,0.f,true))touches.emplace_back(t,14000);},14600,25500);
        scheduler.schedule(urand(15000,30000),[this](LocalTaskContext& c){c.repeat(doCastRandomTarget(kMagneticPull,0,80.f)?urand(15000,30000):500);});
        scheduler.schedule(3000,[this](LocalTaskContext& c){
            if(shouldCastResonance()&&!resonanceArmed){resonanceArmed=true;resonanceMs=5000;}
            c.repeat(1000);
        });
        if(isHeroic()) // 4.1707 IsHeroic(): Thundering Storm 39365 at 5 s (6.05-10 s), Sonic Shock 38797 at his victim at 3.65-9.15 s (same)
            scheduler.schedule(5000,[this](LocalTaskContext& c){doCastAOE(39365);c.repeat(6050,10000);})
                .schedule(3650,9150,[this](LocalTaskContext& c){doCastVictim(38797);c.repeat(3650,9150);});
    }
    void updateAI(uint32_t diff) override {
        if(!engaged()) {
            if(oocMs<=diff)oocMs=urand(3600,10900);else oocMs-=diff; // Suppression 33332: not cast (refused)
        }
        for(auto it=touches.begin();it!=touches.end();){if(it->second>diff){it->second-=diff;++it;continue;}if(auto* p=playerUnit(it->first);p&&!p->dead)osony::carriedDamageAround(*this,p->x,p->y,p->z,20.f,kShockwaveCarried,8,3563,3937);it=touches.erase(it);}
        if(!updateVictim())return;
        if(resonanceArmed){if(resonanceMs<=diff){if(shouldCastResonance()){doCastAOE(kResonance);resonanceMs=urand(6000,18000);}else resonanceArmed=false;}else resonanceMs-=diff;}
        scheduler.update(diff);
        doMeleeAttackIfReady();
    }
};

// ================================================================ World bosses

// port 18728 boss_doomlord_kazzak Outland/boss_doomlord_kazzak.cpp
// Doom Lord Kazzak. Respawn: his intro line. JustEngagedWith: his aggro line; Shadow Volley at his victim at 6-10 s
// (4-6 s), Cleave at 7 s (8-12 s), Thunderclap at 14-18 s (10-14 s), Void Bolt at 30 s (15-18 s), Mark of Kazzak at a random
// mana user at 25 s (20 s), Enrage with his emote at 60 s (30 s), Twisted Reflection at a random character at 33 s (15 s),
// Berserk once at 3 min. Slay: his line. Death line.
// Deviations:
//  * Mark of Kazzak 32960 (a mana leech whose aura script sizes it at 5 % of the target's mana and casts 32961 when the
//    target is dry) is carried: every second for 10 s the marked character loses 5 % of its mana; at 0 mana 32961 lands
//    (5000 shadow at the characters within 15 yd of the marked one; its mana burn effect is not applied) and the mark ends.
//  * Capture Soul 32966 (refused) is not cast on a slay.
//  * Twisted Reflection 21063 (a dummy proc that heals him from the holder's damage) is not cast.
//  * His intro line on respawn (JustRespawned) is not said: the realm has no respawn hook for an AI.
struct PortKazzak : LocalCreatureAI {
    enum : uint32_t { kShadowVolley=32963,kCleave=31779,kThunderclap=36706,kVoidBolt=39329,kMarkCarried=32960,kMarkDamageCarried=32961,
                      kEnrage=32964,kBerserk=32965 };
    enum : uint8_t { kSayIntro=0,kSayAggro=1,kSayKill=3,kSayDeath=4,kEmoteFrenzy=5 };
    bool berserk=false;uint64_t marked=0;uint32_t markMs=0,markTicks=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {LocalCreatureAI::reset();scheduler.cancelAll();berserk=false;marked=0;markTicks=0;}
    void justEngagedWith(uint64_t who) override {
        LocalCreatureAI::justEngagedWith(who);talk(kSayAggro);
        scheduleTimedEvent(6000,10000,[this]{doCastVictim(kShadowVolley);},4000,6000);
        scheduleTimedEvent(7000,7000,[this]{doCastVictim(kCleave);},8000,12000);
        scheduleTimedEvent(14000,18000,[this]{doCastVictim(kThunderclap);},10000,14000);
        scheduleTimedEvent(30000,30000,[this]{doCastVictim(kVoidBolt);},15000,18000);
        scheduleTimedEvent(25000,25000,[this]{
            std::vector<LocalRealmPlayer*> v;
            for(auto* p:osony::instancePlayers(*this))if(!p->dead&&p->resourceType==LocalResourceType::Mana&&p->maxMana&&distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=100.f*100.f)v.push_back(p);
            if(!v.empty()){marked=v[urand(0,uint32_t(v.size()-1))]->guid;markMs=1000;markTicks=10;}
        },20000,20000);
        scheduleTimedEvent(60000,60000,[this]{talk(kEmoteFrenzy);doCastSelf(kEnrage);},30000,30000);
        scheduler.schedule(180000,[this](LocalTaskContext&){if(!berserk){doCastSelf(kBerserk);berserk=true;}});
    }
    void killedUnit(uint64_t v) override {if(playerUnit(v))talk(kSayKill);}
    void justDied(uint64_t) override {talk(kSayDeath);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(markTicks) {
            if(markMs<=diff) {
                markMs=1000;--markTicks;
                auto* p=playerUnit(marked);
                if(!p||p->dead)markTicks=0;
                else if(!p->mana){osony::carriedDamageAround(*this,p->x,p->y,p->z,15.f,kMarkDamageCarried,32,5000,5000);markTicks=0;}
                else p->mana-=std::max<uint32_t>(1,p->mana*5/100);
            } else markMs-=diff;
        }
        scheduler.update(diff);
        if(casting())return;
        doMeleeAttackIfReady();
    }
};

// port 6109 boss_azuregos Kalimdor/boss_azuregos.cpp
// Azuregos. Reset: gossip flag, his own faction. Gossip select: the menu closes, he turns hostile and attacks the
// character. JustEngagedWith: Mark of Frost aura on himself and his aggro line; Cleave at 7 s (7 s), Mana Storm at a random
// character at 5-17 s (7-13 s), Chill on his victim at 10-30 s (13-25 s), Frost Breath on his victim at 2-8 s (10-15 s),
// Arcane Vacuum with his teleport line at 30 s (30 s), Reflect at 15-30 s (20-35 s). Slay: his line and Mark of Frost on
// the victim. Death: Mark of Frost removed from him.
// Deviations:
//  * Arcane Vacuum 21147 (its spell script wipes each hit unit's threat and casts the teleport 21150) is carried: every
//    character within 45 yd is pulled to his spot and loses all threat on him.
//  * Frost Breath 21099 (refused) is carried: 850-1150 frost at the characters within 30 yd in his front 90 degrees; its
//    stun and mana burn are not applied. Mark of Frost Aura 23184 (refused) is not put on him.
//  * Reset doesn't re-add the gossip flag and the gossip menu isn't closed on select (no hooks for either here).
//  * Mark of Frost's freeze on re-entry (spell_mark_of_frost_freeze, Aura of Frost 23186) and the 2-3 day respawn are not kept.
struct PortAzuregos : LocalCreatureAI {
    enum : uint32_t { kMarkOfFrost=23182,kManaStorm=21097,kChill=21098,kFrostBreathCarried=21099,kReflect=22067,kCleave=19983,kVacuumCarried=21147 };
    enum : uint8_t { kSayTeleport=0,kSayAggro=1,kSayKill=2 };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {LocalCreatureAI::reset();scheduler.cancelAll();setFaction(0);}
    void gossipSelect(uint64_t player,uint32_t,uint32_t) override {
        setFaction(14);attackStart(me(),player);
    }
    void justEngagedWith(uint64_t who) override {
        LocalCreatureAI::justEngagedWith(who);
        talk(kSayAggro);
        scheduleTimedEvent(7000,7000,[this]{doCastVictim(kCleave);},7000,7000);
        scheduleTimedEvent(5000,17000,[this]{doCastRandomTarget(kManaStorm);},7000,13000);
        scheduleTimedEvent(10000,30000,[this]{doCastVictim(kChill);},13000,25000);
        scheduleTimedEvent(2000,8000,[this]{for(auto* p:osony::instancePlayers(*this))if(!p->dead&&distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=30.f*30.f&&osony::inFront(me(),p->x,p->y,float(M_PI)/2.f))osony::carriedDamage(*this,*p,kFrostBreathCarried,16,850,1150);},10000,15000);
        scheduleTimedEvent(30000,30000,[this]{
            talk(kSayTeleport);
            for(auto* p:osony::instancePlayers(*this))
                if(!p->dead&&distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=45.f*45.f){modifyThreatByPercent(p->guid,-100);p->x=me().x;p->y=me().y;p->z=me().z;++p->positionRevision;}
        },30000,30000);
        scheduleTimedEvent(15000,30000,[this]{doCastSelf(kReflect);},20000,35000);
    }
    void killedUnit(uint64_t v) override {if(playerUnit(v)){talk(kSayKill);doCast(v,kMarkOfFrost,true);}}
    void justDied(uint64_t) override {}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        scheduler.update(diff);
        if(!casting())doMeleeAttackIfReady();
    }
};

// ================================================================ Blackwing Lair

// port 13020 boss_vaelastrasz EasternKingdoms/BlackrockMountain/BlackwingLair/boss_vaelastrasz.cpp
// Vaelastrasz the Corrupt. Reset: 30 % health; before the intro friendly and passive. Gossip (menu 21334, option 0)
// starts the intro: at 1 s Lord Victor Nefarius (26 s) appears and Vaelastrasz is unselectable; at 2 s Nefarius says
// his yell; at 20 s Red Lightning; at 22 s / 34 s / 46 s his three lines; at 46 s selectable again; at
// 63 s the Black Dragonflight faction, he attacks the character who spoke to him and turns aggressive. JustEngagedWith:
// Essence of the Red; Cleave at 10 s (15 s), Flame Breath at 15 s (8-14 s), Fire Nova at 5 s (3-5 s), Tail Sweep at 11 s
// (15 s), Burning Adrenaline at 15 s (15 s: twice at a random mana user, every third time at his victim). Below 15 % his
// half-life line (once). Slay: one time in five his slay line.
// Deviations:
//  * Essence of the Red 23513 (the raid's regeneration aura, refused) is not cast. Burning Adrenaline 18173 is refused
//    (its spell script), so its aura isn't applied; its remove script (spell_vael_burning_adrenaline: 23478 at the holder and the instakill 23644,
//    which isn't in Spell.dbc) is carried: when its 20 s run out on a living character, 2188-2812 fire at the characters
//    within 10 yd of them and the holder dies (carried 23644 damage of their whole health).
//  * Nefarius' Corruption 23642 (refused: its spell conditions) is not cast on him.
//  * Nefarius' yell (Yell(14), a broadcast text id in the reference) is said as his creature text group 14. Stand states,
//    the talk emotes and the gossip/quest flag changes are presentation and not kept.
struct PortVaelastrasz : LocalBossAI {
    enum : uint32_t { kEssenceOfTheRed=23513,kFlameBreath=23461,kFireNova=23462,kTailSweep=15847,kCleave=19983,kNefariusCorruption=23642,
                      kRedLightning=19484,kBurningAdrenaline=18173,kExplosionCarried=23478,kInstakillCarried=23644,kNefarius=10162 };
    enum : uint8_t { kSayLine1=0,kSayLine2=1,kSayLine3=2,kSayHalfLife=3,kSayKill=4,kNefariusVaelIntro=14 };
    static constexpr float kNefPos[4]={-7466.16f,-1040.80f,412.053f,2.14675f};
    uint64_t playerGuid=0,nefarius=0;bool introDone=false,yelled=false,introRunning=false;uint8_t adrenaline=0;
    std::vector<std::pair<uint64_t,uint32_t>> adrenalineHolders;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        me().health=me().maxHealth*30/100;yelled=false;adrenaline=0;adrenalineHolders.clear();
        if(!introDone){setFaction(35);setReactState(0);setUnitFlag(kLocalUnitFlagNotSelectable,false);playerGuid=0;introRunning=false;}
    }
    void gossipSelect(uint64_t player,uint32_t menu,uint32_t option) override {
        if(menu!=21334||option!=0||introDone||introRunning)return;
        playerGuid=player;introRunning=true;
        scheduler.schedule(1000,[this](LocalTaskContext&){
            if(auto* n=summon(kNefarius,kNefPos[0],kNefPos[1],kNefPos[2],kNefPos[3],kLocalSummonTimed,26000))nefarius=n->guid;
            setUnitFlag(kLocalUnitFlagNotSelectable,true);
        });
        scheduler.schedule(2000,[this](LocalTaskContext&){if(auto* n=creatureUnit(nefarius))talkBy(*n,kNefariusVaelIntro);});
        scheduler.schedule(20000,[this](LocalTaskContext&){if(auto* n=creatureUnit(nefarius))castSpellBy(*n,self->guid,kRedLightning,false);});
        scheduler.schedule(22000,[this](LocalTaskContext&){talk(kSayLine1);});
        scheduler.schedule(34000,[this](LocalTaskContext&){talk(kSayLine2);});
        scheduler.schedule(46000,[this](LocalTaskContext&){talk(kSayLine3);setUnitFlag(kLocalUnitFlagNotSelectable,false);});
        scheduler.schedule(63000,[this](LocalTaskContext&){
            setFaction(103);setReactState(2);introDone=true;introRunning=false;
            if(playerUnit(playerGuid))attackStart(me(),playerGuid);
        });
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        // Essence of the Red 23513 (refused): not cast.
        events.schedule(1,10000);events.schedule(2,15000);events.schedule(3,5000);events.schedule(4,11000);events.schedule(5,15000);
    }
    void adrenalineOn(uint64_t t){if(t)adrenalineHolders.emplace_back(t,20000);}
    void killedUnit(uint64_t v) override {if(urand(0,4)==0)talk(kSayKill,v);}
    void updateAI(uint32_t diff) override {
        if(introRunning||!introDone){scheduler.update(diff);return;}
        for(auto it=adrenalineHolders.begin();it!=adrenalineHolders.end();) {
            if(it->second>diff){it->second-=diff;++it;continue;}
            if(auto* p=playerUnit(it->first);p&&!p->dead) {
                osony::carriedDamageAround(*this,p->x,p->y,p->z,10.f,kExplosionCarried,4,2188,2812);
                // P20 23644 is an INSTAKILL at its caster (spell_dbc): the holder's own SMSG_SPELLINSTAKILLLOG, then the kill.
                if(!p->dead&&p->health&&g.instakillLog(*p,p->guid,kInstakillCarried,*p))g.soloUnscaledHit([&]{osony::carriedDamage(*this,*p,kInstakillCarried,1,p->health,p->health);}); /* Solo-Balance: a share of health or an already scaled amount, never scaled again */
            }
            it=adrenalineHolders.erase(it);
        }
        if(!updateVictim()||casting())return;
        events.update(diff);
        while(const uint32_t e=events.execute()) {
            switch(e) {
                case 1:events.schedule(1,15000);doCastVictim(kCleave);break;
                case 2:doCastVictim(kFlameBreath);events.schedule(2,urand(8000,14000));break;
                case 3:doCastVictim(kFireNova);events.schedule(3,urand(3000,5000));break;
                case 4:doCastAOE(kTailSweep);events.schedule(4,15000);break;
                case 5: {
                    if(adrenaline<2) {
                        std::vector<uint64_t> v;
                        for(auto* p:osony::instancePlayers(*this))if(!p->dead&&p->resourceType==LocalResourceType::Mana&&p->maxMana)v.push_back(p->guid);
                        if(!v.empty())adrenalineOn(v[urand(0,uint32_t(v.size()-1))]);
                        ++adrenaline;
                    } else {adrenalineOn(self->targetGuid);adrenaline=0;}
                    events.schedule(5,15000);break;
                }
                default:break;
            }
        }
        if(!yelled&&uint64_t(me().health)*100<uint64_t(me().maxHealth)*15){talk(kSayHalfLife);yelled=true;}
        doMeleeAttackIfReady();
    }
};

// port 14020 boss_chromaggus EasternKingdoms/BlackrockMountain/BlackwingLair/boss_chromaggus.cpp
// Chromaggus. Two of his five breaths are rolled at creation. JustEngagedWith: Elemental Shield with his shimmer emote
// at 1 s (17-25 s), the two breaths alternating at his victim at 30 s and 60 s (60 s each), a Brood Affliction (one of five,
// rolled each time) at up to 12 living characters at 10 s (10 s; Chromatic Mutation at a character holding all five),
// Frenzy at 15 s (10-15 s). Below 20 % Enrage (once). He doesn't attack characters under Time Lapse.
// Deviations:
//  * The lever (go_chromaggus_lever: his walk out of the alcove, the door, his immunity until then) isn't ported: he isn't
//    immune and fights where he stands.
//  * Elemental Shield 22276 (a dummy whose spell script picks one of the five elemental shields 22277-22281) is not cast:
//    all five shields are refused; only his shimmer emote shows.
//  * Brood Affliction: Bronze 23170 and Chromatic Mutation 23174 are refused and not cast; the other four afflictions are.
//  * Enrage 23537 (refused: its proc definition) is not cast below 20 %.
//  * Time Lapse: CanAIAttack is carried as switching to the next target on his threat list.
struct PortChromaggus : LocalBossAI {
    enum : uint32_t { kFrenzy=23128,kTimeLapse=23310 };
    enum : uint8_t { kEmoteShimmer=1 };
    static constexpr uint32_t kBreaths[5]={23308,23310,23313,23315,23187},kAfflictions[5]={23153,23154,23155,23170,23169};
    uint32_t breath[2]={0,0};bool enraged=false,rolled=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();enraged=false;
        if(!rolled){std::vector<uint32_t> b(std::begin(kBreaths),std::end(kBreaths));std::shuffle(b.begin(),b.end(),std::mt19937(urand(0,1u<<30)));breath[0]=b[0];breath[1]=b[1];rolled=true;}
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        events.schedule(1,1000);events.schedule(2,30000);events.schedule(2,60000);events.schedule(3,10000);events.schedule(4,15000);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(self->targetGuid&&unitHasAura(self->targetGuid,kTimeLapse))if(const uint64_t t=selectTarget(Select::MaxThreat,1))attackStart(me(),t);
        events.update(diff);
        if(casting())return;
        while(const uint32_t e=events.execute()) {
            switch(e) {
                case 1:talk(kEmoteShimmer);events.schedule(1,urand(17000,25000));break;
                case 2:doCastVictim(breath[0]);std::swap(breath[0],breath[1]);events.schedule(2,60000);break;
                case 3: {
                    const uint32_t a=kAfflictions[urand(0,4)];std::vector<LocalRealmPlayer*> v;
                    for(auto* p:osony::instancePlayers(*this))if(!p->dead)v.push_back(p);
                    std::shuffle(v.begin(),v.end(),std::mt19937(urand(0,1u<<30)));if(v.size()>12)v.resize(12);
                    for(auto* p:v) {
                        if(a!=23170)doCast(p->guid,a,true);
                    }
                    events.schedule(3,10000);break;
                }
                case 4:doCastSelf(kFrenzy);events.schedule(4,urand(10000,15000));break;
                default:break;
            }
            if(casting())return;
        }
        if(!enraged&&uint64_t(me().health)*100<uint64_t(me().maxHealth)*20)enraged=true; // Enrage 23537 (refused: proc definition): not cast
        doMeleeAttackIfReady();
    }
};
