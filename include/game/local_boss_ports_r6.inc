// boss ports, round 6: Attumen the Huntsman and Midnight (Karazhan), the High King Maulgar council (Gruul's Lair).

// ---------------------------------------------------------------- 4.1506 Karazhan: Attumen the Huntsman and Midnight

// port 16151 boss_midnight EasternKingdoms/Karazhan/boss_midnight.cpp
/// 4.1506 boss_midnight (BossAI, DATA_ATTUMEN): at the reset visible and defensive. Midnight never dies (the killing blow leaves
/// 1 health). At 95 % her call (EMOTE_CALL_ATTUMEN) and Summon Attumen (29714); the summoned Attumen attacks her victim with his
/// appear line. At 25 % - from Attumen's own 25 % as well - Mount (29770) and the mount-up of both (PortAttumen::mountUp).
/// Knockdown at the victim at 15-25 s after the pull (15-25 s). While not mounted she evades when her victim stands above
/// z 53 and farther than 50 yd from her home (CanMeleeHit). Mounted, she follows Attumen passive until the mounted Attumen
/// takes her place, then she is hidden.
/// Deviations: Spell::SpellHit of Mount on Attumen is not reported for a creature's cast, so her Mount cast calls Attumen's
/// mount-up itself; DespawnOnEvade(10 s) is the plain evade (reset at home); her kill line (Talk(SAY_MIDNIGHT_KILL = 3)) names
/// a group she has no creature_text for, as in the reference - nothing is said.
struct PortMidnight : LocalBossAI {
    enum : uint32_t { kKnockdown=29711, kSummonAttumen=29714, kMount=29770, kAttumen=15550 };
    enum : uint8_t { kEmoteCallAttumen=0, kEmoteMountUp=1, kSayAppear=4 };
    enum : uint8_t { kPhaseNone=0, kPhaseAttumenEngages=1, kPhaseMounted=2 };
    enum : int32_t { kActionSetMidnightPhase=0, kActionMountUp=100, kActionAttumenLow=101 };
    uint8_t phase=kPhaseNone;
    using LocalBossAI::LocalBossAI;
    void reset() override {LocalBossAI::reset();setVisible(true);setReactState(1);phase=kPhaseNone;}
    bool canMeleeHit() {
        float x,y,z;if(!victim()||!unitPosition(victim(),x,y,z))return false;
        return z<53.f||distance2(x,y,z,me().homeX,me().homeY,me().homeZ)<50.f*50.f;
    }
    /// Mount (29770) with the mount-up of Attumen (his DoAction kActionMountUp stands for SpellHit(SPELL_MOUNT)).
    void mount() {
        doCastAOE(kMount,true);
        for(auto* a:creaturesWithEntry(kAttumen))if(!a->dead){doActionOf(*a,kActionMountUp);break;}
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        if(damage>=me().health)damage=me().health?me().health-1:0; // Midnight never dies
        LocalBossAI::damageTaken(attacker,damage);
        if(phase==kPhaseNone&&healthBelowPctDamaged(95,damage)) {
            phase=kPhaseAttumenEngages;talk(kEmoteCallAttumen);doCastAOE(kSummonAttumen);
        } else if(phase==kPhaseAttumenEngages&&healthBelowPctDamaged(25,damage)) {
            phase=kPhaseMounted;mount();
        }
    }
    void justSummoned(LocalRealmNpc& s) override {
        if(s.entry==kAttumen){attackStart(s,victim());talkBy(s,kSayAppear);}
        LocalBossAI::justSummoned(s);
    }
    void doAction(int32_t action) override {
        if(action==kActionSetMidnightPhase)phase=kPhaseMounted; // ACTION_SET_MIDNIGHT_PHASE
        if(action==kActionAttumenLow){phase=kPhaseMounted;mount();} // Attumen below 25 %: midnight->AI()->DoCastAOE(SPELL_MOUNT)
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        scheduler.schedule(15000,25000,[this](LocalTaskContext& c){doCastVictim(kKnockdown);c.repeat(15000,25000);});
    }
    void enterEvadeMode() override {phase=kPhaseNone;LocalBossAI::enterEvadeMode();}
    void updateAI(uint32_t diff) override {
        if(phase!=kPhaseMounted) {
            if(!updateVictim())return;
            if(!canMeleeHit()){enterEvadeModeOf(me());return;} // BossAI::EnterEvadeMode(EVADE_REASON_BOUNDARY)
        }
        scheduler.update(diff);
        if(casting())return;
        doMeleeAttackIfReady();
    }
};

// port 15550 boss_attumen EasternKingdoms/Karazhan/boss_midnight.cpp
// port 16152 boss_attumen EasternKingdoms/Karazhan/boss_midnight.cpp
/// 4.1506 boss_attumen (BossAI, DATA_ATTUMEN) for both Attumen the Huntsman (15550, summoned by Midnight) and the mounted Attumen
/// (16152, summoned by Attumen). Engaged: Shadow Cleave at the victim at 15-25 s (15-25 s), Intangible Presence at a random
/// target at 25-45 s (25-45 s), his random line at 30-60 s (30-60 s). Not mounted he never dies (1 health) and at 25 % has
/// Midnight cast Mount. The mount-up: both passive and following each other, Midnight's mount-up emote and his mount line, then
/// every second until they stand within 5 yd: Summon Attumen Mounted (29799), he despawns 1 s later and Midnight is hidden.
/// The summoned mounted Attumen takes the higher health of the two and fights the zone; on being summoned Spawn Smoke, Charge
/// (29847) at a random unit of his threat list between 8 and 25 yd at 10-25 s (10-25 s) and Knockdown at the victim at 25-35 s
/// (25-35 s). Disarmed, his line; slay line on characters; his death line, Midnight killed and the encounter done. His evade
/// makes Midnight evade and despawns him.
/// Deviations: Charge's Fixate (34719, spell_midnight_fixate - npc_spell_scripts drops the trigger from 29847) is set here after
/// the charge: the charged unit fixated for the aura's 2 s, without the aura's +50 % haste; the disarm line follows a disarm
/// control on him (a creature's SpellHit of a character's spell is reported, the mechanic read from the spell).
struct PortAttumen : LocalBossAI {
    enum : uint32_t { kShadowCleave=29832, kIntangiblePresence=29833, kSpawnSmoke=10389, kCharge=29847, kKnockdown=29711,
                      kSummonAttumenMounted=29799, kMidnight=16151, kAttumenMounted=16152, kFixateMs=2000 };
    enum : uint8_t { kSayKill=0, kSayRandom=1, kSayDisarmed=2, kSayDeath=3, kSayMount=5 };
    enum : uint8_t { kPhaseNone=0, kPhaseAttumenEngages=1, kPhaseMounted=2 };
    uint8_t phase=kPhaseNone;
    using LocalBossAI::LocalBossAI;
    LocalRealmNpc* midnight(){auto list=creaturesWithEntry(kMidnight);return list.empty()?nullptr:list.front();}
    void reset() override {LocalBossAI::reset();phase=kPhaseNone;}
    void enterEvadeMode() override {
        if(auto* m=midnight())enterEvadeModeOf(*m);
        despawnOrUnsummon(me());
    }
    void scheduleTasks() {
        scheduler.schedule(15000,25000,[this](LocalTaskContext& c){doCastVictim(kShadowCleave);c.repeat(15000,25000);})
            .schedule(25000,45000,[this](LocalTaskContext& c){
                if(const uint64_t t=selectTarget(Select::Random,0))doCast(t,kIntangiblePresence);
                c.repeat(25000,45000);
            }).schedule(30000,60000,[this](LocalTaskContext& c){talk(kSayRandom);c.repeat(30000,60000);});
    }
    void justEngagedWith(uint64_t who) override {LocalBossAI::justEngagedWith(who);scheduleTasks();} // BossAI::JustEngagedWith -> ScheduleTasks
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        if(damage>=me().health&&phase!=kPhaseMounted)damage=me().health?me().health-1:0;
        LocalBossAI::damageTaken(attacker,damage);
        if(phase==kPhaseAttumenEngages&&healthBelowPctDamaged(25,damage)) {
            phase=kPhaseNone;
            if(auto* m=midnight())doActionOf(*m,PortMidnight::kActionAttumenLow);
        }
    }
    void killedUnit(uint64_t v) override {if(playerUnit(v))talk(kSayKill);}
    void justSummoned(LocalRealmNpc& s) override {
        if(s.entry==kAttumenMounted)if(auto* m=midnight()) {
            s.health=std::min(s.maxHealth,std::max(m->health,me().health));
            doZoneInCombat(&s);
        }
        LocalBossAI::justSummoned(s);
    }
    void isSummonedBy(uint64_t summoner) override {
        const auto* by=creatureUnit(summoner);if(!by)return;
        if(by->entry==kMidnight)phase=kPhaseAttumenEngages;
        if(by->entry==15550) { // summoned by Attumen the Huntsman
            phase=kPhaseMounted;doCastSelf(kSpawnSmoke);
            scheduler.schedule(10000,25000,[this](LocalTaskContext& c){
                std::vector<uint64_t> list;
                for(const auto& e:me().threat)if(e.guid&&!withinDist(e.guid,8.f)&&withinDist(e.guid,25.f))list.push_back(e.guid);
                if(!list.empty()) {
                    const uint64_t t=list[urand(0,uint32_t(list.size()-1))];
                    if(doCast(t,kCharge)){me().fixateGuid=t;me().fixateMs=kFixateMs;} // spell_midnight_fixate
                }
                c.repeat(10000,25000);
            }).schedule(25000,35000,[this](LocalTaskContext& c){doCastVictim(kKnockdown);c.repeat(25000,35000);});
        }
    }
    void justDied(uint64_t) override {
        talk(kSayDeath);
        if(auto* m=midnight();m&&!m->dead)g.npcKillSelf(*m,players());
        _justDied();
    }
    void doAction(int32_t action) override {if(action==PortMidnight::kActionMountUp)if(auto* m=midnight())mountUp(*m);}
    void spellHit(uint64_t,uint32_t spell) override {
        if(const auto* d=g.content->spell(spell);d&&d->mechanic==11)talk(kSayDisarmed); // MECHANIC_DISARM
    }
    /// SpellHit(SPELL_MOUNT): the mount-up.
    void mountUp(LocalRealmNpc& m) {
        phase=kPhaseNone;scheduler.cancelAll();
        doActionOf(m,PortMidnight::kActionSetMidnightPhase);
        // AttackStop, RemoveAllAttackers, REACT_PASSIVE, MoveFollow - Midnight's mount-up emote, his mount line
        m.targetGuid=0;for(auto& e:m.threat)e=LocalNpcThreat{};m.npcReactState=0;moveFollowBy(m,guid,2.f,0.f);talkBy(m,1);
        me().targetGuid=0;for(auto& e:me().threat)e=LocalNpcThreat{};setReactState(0);moveFollow(m.guid,2.f,0.f);talk(kSayMount);
        scheduler.schedule(1000,[this](LocalTaskContext& c){
            auto* mid=midnight();if(!mid)return;
            if(distance2(me().x,me().y,0.f,mid->x,mid->y,0.f)<=25.f) {
                doCastAOE(kSummonAttumenMounted);
                const uint64_t id=guid;
                scheduler.schedule(1000,[this,id](LocalTaskContext&){if(auto* s=creatureUnit(id))despawnOrUnsummon(*s);});
                mid->npcHidden=true;
            } else {
                moveFollowBy(*mid,guid,2.f,0.f);moveFollow(mid->guid,2.f,0.f);
                c.repeat();
            }
        });
    }
    void updateAI(uint32_t diff) override {
        if(phase!=kPhaseNone&&!updateVictim())return;
        scheduler.update(diff);
        if(casting())return;
        doMeleeAttackIfReady();
    }
};

// ---------------------------------------------------------------- 4.1506 Gruul's Lair: the High King Maulgar council

/// 4.1506 instance_gruuls_lair's DATA_ADDS_KILLED (SetData from each council member's JustDied): the dead members among the
/// four; Maulgar's DoAction(count) - his ogre death line while alive, his loot mode once all four are dead.
static uint32_t localMaulgarAddsKilled(LocalCreatureAI& ai) {
    uint32_t dead=0;
    for(const uint32_t e:{18832u,18834u,18835u,18836u})for(auto* m:ai.creaturesWithEntry(e))if(m->dead){++dead;break;}
    return dead;
}
static void localMaulgarAddDied(LocalCreatureAI& ai) {
    const uint32_t count=localMaulgarAddsKilled(ai);
    for(auto* m:ai.creaturesWithEntry(18831))ai.doActionOf(*m,int32_t(count));
}

// port 18831 boss_high_king_maulgar Outland/GruulsLair/boss_high_king_maulgar.cpp
/// 4.1506 boss_high_king_maulgar (BossAI, DATA_MAULGAR): no loot until the four council members are dead (SetLootMode(0), then
/// AddLootMode at the fourth death - also when he died first). At 50 % his enrage line, Flurry on himself, then Berserker
/// Charge at a random target at once (35 s) and Intimidating Roar at the victim at once (20.6-29.1 s). Engaged, his line:
/// Arcing Smash at 9.5 s (9.5-12 s), Mighty Blow at 15.7 s (16.2-19 s), Whirlwind at 67 s (45-60 s, the other tasks delayed
/// 15 s). Slay line; his death line, the encounter done only once the four adds are dead; an ogre's death his line.
struct PortHighKingMaulgar : LocalBossAI {
    enum : uint32_t { kArcingSmash=39144, kMightyBlow=33230, kWhirlwind=33238, kBerserkerCharge=26561, kRoar=16508, kFlurry=33232 };
    enum : uint8_t { kSayAggro=0, kSayEnrage=1, kSayOgreDeath=2, kSaySlay=3, kSayDeath=4 };
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        scheduleHealthCheck({50},[this]{
            talk(kSayEnrage);doCastSelf(kFlurry);
            scheduler.schedule(0,[this](LocalTaskContext& c){doCastRandomTarget(kBerserkerCharge);c.repeat(35000);})
                .schedule(0,[this](LocalTaskContext& c){doCastVictim(kRoar);c.repeat(20600,29100);});
        });
    }
    bool lootAllowed() override {return localMaulgarAddsKilled(*this)>=4;}
    void killedUnit(uint64_t) override {talk(kSaySlay);}
    void justDied(uint64_t) override {talk(kSayDeath);if(localMaulgarAddsKilled(*this)>=4)_justDied();}
    void doAction(int32_t count) override {
        if(!me().dead)talk(kSayOgreDeath);
        else if(count>=4)_justDied(); // the loot follows lootAllowed
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();talk(kSayAggro);
        scheduler.schedule(9500,[this](LocalTaskContext& c){doCastVictim(kArcingSmash);c.repeat(9500,12000);})
            .schedule(15700,[this](LocalTaskContext& c){doCastVictim(kMightyBlow);c.repeat(16200,19000);})
            .schedule(67000,[this](LocalTaskContext& c){scheduler.delayAll(15000);doCastSelf(kWhirlwind);c.repeat(45000,60000);});
    }
};

/// 4.1506 the council members' common part (ScriptedAI with a TaskScheduler held while casting): Reset cancels the tasks and sets
/// Maulgar NOT_STARTED; engaged, the zone in combat and IN_PROGRESS; death counts for DATA_ADDS_KILLED.
struct PortMaulgarCouncilMember : LocalCreatureAI {
    explicit PortMaulgarCouncilMember(Impl& owner,const LocalRealmNpc& n):LocalCreatureAI(owner,n){scheduler.setValidator([this]{return !casting();});}
    void reset() override {scheduler.cancelAll();setBossState(0,kLocalBossNotStarted);}
    void engaged_(){setInCombatWithZone();setBossState(0,kLocalBossInProgress);}
    void justDied(uint64_t) override {localMaulgarAddDied(*this);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        scheduler.update(diff);
        if(casting())return;
        doMeleeAttackIfReady();
    }
};

// port 18834 boss_olm_the_summoner Outland/GruulsLair/boss_high_king_maulgar.cpp
/// 4.1506 boss_olm_the_summoner: his summons despawn at the reset. Summon Wild Fel Stalker at 1.2 s (48.5 s), Dark Decay at the
/// victim at 6.05 s (6.05 s), Death Coil at a random target below 90 % at 6.5 s (6-13.5 s).
struct PortOlmTheSummoner : PortMaulgarCouncilMember {
    enum : uint32_t { kDarkDecay=33129, kDeathCoil=33130, kSummonWfh=33131 };
    std::vector<uint64_t> summons;
    using PortMaulgarCouncilMember::PortMaulgarCouncilMember;
    void reset() override {
        PortMaulgarCouncilMember::reset();
        for(const auto id:summons)if(auto* m=creatureUnit(id))despawnOrUnsummon(*m);
        summons.clear();
    }
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);}
    void justEngagedWith(uint64_t) override {
        engaged_();
        scheduler.schedule(1200,[this](LocalTaskContext& c){doCastSelf(kSummonWfh);c.repeat(48500);})
            .schedule(6050,[this](LocalTaskContext& c){doCastVictim(kDarkDecay);c.repeat(6050);})
            .schedule(6500,[this](LocalTaskContext& c){if(healthBelowPct(90))doCastRandomTarget(kDeathCoil);c.repeat(6000,13500);});
    }
};

// port 18835 boss_kiggler_the_crazed Outland/GruulsLair/boss_high_king_maulgar.cpp
/// 4.1506 boss_kiggler_the_crazed: Lightning Bolt at the victim at 1.2 s (2.4 s), Arcane Shock at 29 s (7.2-20.6 s), Greater
/// Polymorph at the victim at 23 s (10.9 s), Arcane Explosion with a character within 30 yd at 30 s (30 s).
/// Deviation: AttackStart's MoveChase(who, 40 yd) - the realm's chase keeps melee range.
struct PortKigglerTheCrazed : PortMaulgarCouncilMember {
    enum : uint32_t { kGreaterPolymorph=33173, kLightningBolt=36152, kArcaneShock=33175, kArcaneExplosion=33237 };
    using PortMaulgarCouncilMember::PortMaulgarCouncilMember;
    void justEngagedWith(uint64_t) override {
        engaged_();
        scheduler.schedule(1200,[this](LocalTaskContext& c){doCastVictim(kLightningBolt);c.repeat(2400);})
            .schedule(29000,[this](LocalTaskContext& c){doCastVictim(kArcaneShock);c.repeat(7200,20600);})
            .schedule(23000,[this](LocalTaskContext& c){doCastVictim(kGreaterPolymorph);c.repeat(10900);})
            .schedule(30000,[this](LocalTaskContext& c){if(selectNearbyPlayer(30.f))doCastAOE(kArcaneExplosion);c.repeat(30000);});
    }
};

// port 18836 boss_blindeye_the_seer Outland/GruulsLair/boss_high_king_maulgar.cpp
/// 4.1506 boss_blindeye_the_seer: Heal at the friendly creature within 60 yd missing the most health (at least 50 000) at 7.2 s
/// (7.2 s); Greater Power Word: Shield on himself at 37.5 s (54.5-63 s), Prayer of Healing on himself 1.2 s after it.
struct PortBlindeyeTheSeer : PortMaulgarCouncilMember {
    enum : uint32_t { kGreaterPwShield=33147, kHeal=33144, kPrayerOfHealing=33152 };
    using PortMaulgarCouncilMember::PortMaulgarCouncilMember;
    void justEngagedWith(uint64_t) override {
        engaged_();
        scheduler.schedule(7200,[this](LocalTaskContext& c){
            if(auto* t=doSelectLowestHpFriendly(60.f,50000))doCast(t->guid,kHeal);
            c.repeat(7200);
        }).schedule(37500,[this](LocalTaskContext& c){
            doCastSelf(kGreaterPwShield);
            scheduler.schedule(1200,[this](LocalTaskContext&){doCastSelf(kPrayerOfHealing);});
            c.repeat(54500,63000);
        });
    }
};

// port 18832 boss_krosh_firehand Outland/GruulsLair/boss_high_king_maulgar.cpp
/// 4.1506 boss_krosh_firehand: Spell Shield on himself at 1.2 s (30.3 s), Greater Fireball at the victim at 3.6 s (3.6 s), Blast
/// Wave with a character within 15 yd at 7.2 s (7.2 s).
/// Deviation: AttackStart's MoveChase(who, 25 yd) - the realm's chase keeps melee range.
struct PortKroshFirehand : PortMaulgarCouncilMember {
    enum : uint32_t { kGreaterFireball=33051, kSpellShield=33054, kBlastWave=33061 };
    using PortMaulgarCouncilMember::PortMaulgarCouncilMember;
    void justEngagedWith(uint64_t) override {
        engaged_();
        scheduler.schedule(1200,[this](LocalTaskContext& c){doCastSelf(kSpellShield);c.repeat(30300);})
            .schedule(3600,[this](LocalTaskContext& c){doCastVictim(kGreaterFireball);c.repeat(3600);})
            .schedule(7200,[this](LocalTaskContext& c){if(selectNearbyPlayer(15.f))doCastAOE(kBlastWave);c.repeat(7200);});
    }
};

// ---------------------------------------------------------------- 4.1506 The Shattered Halls: Warchief Kargath Bladefist

// port 16808 boss_warchief_kargath_bladefist Outland/HellfireCitadel/ShatteredHalls/boss_warchief_kargath_bladefist.cpp
/// 4.1506 boss_warchief_kargath_bladefist (BossAI, DATA_KARGATH): the Warchief Portal reset at his reset and death. Engaged, his
/// line, the portal's fight started and the four Shattered Assassins summoned at their spots; Blade Dance at 30 s (32.85-41.35 s):
/// passive, then nine dances - each a Blade Dance Target (20709) 5-16 yd from him, picked as spell_blade_dance_targeting does
/// (one near a character within 15 yd at two in three, else any), Blade Dance (30739) around him and the charge to that target,
/// the next 100 ms after the charge ends; after the ninth aggressive again. A summon that dies (assassin, portal add) comes back
/// 20 s later. Outside 42 yd of his spawn point his evade line and evade. Slay line on characters, death line.
/// Deviations: Blade Dance Targeting (30738, its script) and the charge (30751: CHARGE_DEST with a weapon strike at the
/// destination) are refused - the targeting is done here and the charge is a point move to the dummy. 4.1514: the charge's
/// EFFECT_1 WEAPON_DAMAGE aims at TARGET_UNIT_TARGET_ENEMY, the explicit target spell_blade_dance_targeting casts it at - the
/// Blade Dance Target dummy itself - so the left-out strike hits no character (the move's speed is the run speed, not the
/// charge's 42 yd/s); the summon's Respawn(true) is a new summon of the entry at its spot (a summon has no respawn here); the Shattered
/// Executioner's NON_ATTACKABLE flag (instance data DATA_EXECUTIONER) is not set or cleared.
struct PortWarchiefKargath : LocalBossAI {
    enum : uint32_t { kBladeDanceDmg=30739, kAssassin=17695, kBladeDanceTarget=20709, kPortal=17611, kPointDance=1 };
    enum : uint8_t { kSayAggro=0, kSaySlay=1, kSayDeath=2, kSayEvade=5 };
    static constexpr float kAssassinPos[4][4]={{172.68164f,-80.65692f,2.0834563f,5.4279f},{167.8295f,-86.55783f,1.9949634f,0.8118f},
                                               {287.0375f,-88.17879f,2.0663502f,3.2490f},{292.1491f,-82.25267f,1.9973913f,5.8568f}};
    static constexpr float kRespawnPos[3]={231.25f,-83.6449f,5.02341f};
    uint8_t danceCount=0;
    using LocalBossAI::LocalBossAI;
    void portalData(uint32_t type){for(auto* p:creaturesWithEntry(kPortal))setDataOn(*p,type,0);}
    void reset() override {LocalBossAI::reset();portalData(2);danceCount=0;} // DATA_RESET_FIGHT
    void justDied(uint64_t) override {talk(kSayDeath);_justDied();portalData(2);}
    void justEngagedWith(uint64_t who) override {
        talk(kSayAggro);LocalBossAI::justEngagedWith(who);portalData(1); // DATA_START_FIGHT
        for(const auto& p:kAssassinPos)summon(kAssassin,p[0],p[1],p[2],p[3],kLocalSummonManual,0);
        scheduler.schedule(30000,[this](LocalTaskContext& c){setReactState(0);danceCount=0;bladeDance();c.repeat(32850,41350);});
    }
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {
        const uint32_t e=s.entry;const float x=s.homeX,y=s.homeY,z=s.homeZ,o=s.orientation;
        scheduler.schedule(20000,[this,e,x,y,z,o](LocalTaskContext&){summon(e,x,y,z,o,kLocalSummonManual,0);});
    }
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);} // summons.Summon alone (no zone combat)
    void killedUnit(uint64_t v) override {if(playerUnit(v))talk(kSaySlay);}
    /// spell_blade_dance_targeting: the dummies 5-16 yd away; at two in three one with a character within 15 yd, else any.
    void bladeDance() {
        std::vector<LocalRealmNpc*> all,nearPlayer;
        for(auto* t:creaturesWithEntry(kBladeDanceTarget)) {
            const float d=std::sqrt((t->x-me().x)*(t->x-me().x)+(t->y-me().y)*(t->y-me().y));
            if(d<5.f||d>16.f)continue;
            all.push_back(t);
            for(auto* p:players())if(p&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&
                                     distance2(p->x,p->y,p->z,t->x,t->y,t->z)<=15.f*15.f){nearPlayer.push_back(t);break;}
        }
        if(all.empty()){setReactState(2);return;}
        LocalRealmNpc* target=all[urand(0,uint32_t(all.size()-1))];
        if(urand(0,2)&&!nearPlayer.empty())target=nearPlayer[urand(0,uint32_t(nearPlayer.size()-1))];
        doCastAOE(kBladeDanceDmg,true);
        movePoint(kPointDance,target->x,target->y,target->z);
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||id!=kPointDance)return;
        if(danceCount<8){++danceCount;scheduler.schedule(100,[this](LocalTaskContext&){bladeDance();});}
        else setReactState(2);
    }
    void updateAI(uint32_t diff) override {
        if(std::sqrt((me().x-kRespawnPos[0])*(me().x-kRespawnPos[0])+(me().y-kRespawnPos[1])*(me().y-kRespawnPos[1]))>=42.f) {
            talk(kSayEvade);enterEvadeModeOf(me());return;
        }
        if(!updateVictim())return;
        scheduler.update(diff);
        if(casting())return;
        doMeleeAttackIfReady();
    }
};

// port 17611 npc_warchief_portal Outland/HellfireCitadel/ShatteredHalls/boss_warchief_kargath_bladefist.cpp
/// 4.1506 npc_warchief_portal: SetData(DATA_START_FIGHT) - every 20.6 s the next of Summon Shattered Hand Heathen / Reaver /
/// Sharpshooter (30737, 30785, 30786) in turn; DATA_RESET_FIGHT cancels it. Its summons are handed to Kargath (his summon list:
/// they come back 20 s after dying and despawn with him).
struct PortWarchiefPortal : LocalCreatureAI {
    static constexpr uint32_t kSummonSpells[3]={30737,30785,30786};
    uint32_t counter=0;
    using LocalCreatureAI::LocalCreatureAI;
    void setData(uint32_t type,uint32_t) override {
        if(type==1){counter=0;scheduler.schedule(20600,[this](LocalTaskContext& c){doCastSelf(kSummonSpells[counter++%3]);c.repeat();});}
        if(type==2)scheduler.cancelAll();
    }
    void justSummoned(LocalRealmNpc& s) override {
        for(auto* k:creaturesWithEntry(16808))if(auto* ai=g.creatureAI(*k))ai->justSummoned(s);
    }
    void updateAI(uint32_t diff) override {scheduler.update(diff);}
};
