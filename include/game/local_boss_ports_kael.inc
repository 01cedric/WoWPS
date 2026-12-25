// boss ports: Tempest Keep - The Eye, Kael'thas Sunstrider's encounter (Kael'thas, his four advisors, the Flame
// Strike Trigger). The instance part (boss state 3, the two room doors, the object data of the advisors) is the generic
// instance support (localInstanceStorage / the door rules of instance_the_eye); the bridge window and the two statues are
// found by entry (InstanceScript::GetGuidData of instance_the_eye).

struct KaelEye {
enum : uint32_t {
    kKaelthas=19622, kThaladred=20064, kSanguinar=20060, kCapernian=20062, kTelonicus=20063,
    kNetherVapor=21002, kFlameStrikeTrigger=21369, kWeaponFirst=21268, kWeaponLast=21274,
    kBridgeWindow=184069, kStatueRight=184596, kStatueLeft=184597
};
// InstanceScript object data indices (the_eye.h EyeData).
enum : uint32_t { kDataKaelthas=3, kDataThaladred=10, kDataSanguinar=11, kDataCapernian=12, kDataTelonicus=13 };
// The advisors' signal to Kael'thas (SPELL_KAEL_PHASE_TWO 36709 at him: SpellHit with the caster's entry) and his
// resurrection / respawn orders to them (SPELL_RESURRECTION's SpellHit, Creature::Respawn's JustRespawned).
enum : int32_t { kActionAdvisorDown=100, kActionResurrect=200, kActionPrepare=201 };
static int32_t advisorIndex(uint32_t entry) {
    switch(entry){case kThaladred:return 0;case kSanguinar:return 1;case kCapernian:return 2;case kTelonicus:return 3;default:return -1;}
}
};

// ---------------------------------------------------------------- 4.1532 The Eye: Kael'thas Sunstrider

// port 19622 boss_kaelthas Outland/TempestKeep/Eye/boss_kaelthas.cpp
/// 4.1532 boss_kaelthas (BossAI, DATA_KAELTHAS). Reset: 1 s later every advisor respawns (dead ones return, living ones
/// are passive and not attackable again), no phase, four advisors alive; he cannot be attacked or moved, the bridge window
/// and both statues close. A player in sight: phase 1, zone combat, unattackable and unselectable, his intro, and every
/// 21 s-introduction: 2 s later the line, then (7 / 14.5 / 9 / 10.4 s) the advisor turns aggressive and attackable,
/// attacks a random target and talks. Each advisor's feign death (SPELL_KAEL_PHASE_TWO) introduces the next one; the last
/// one's starts the weapons: 3 s later his line, Summon Weapons (the seven weapon summons) and phase 2, 95 s later phase 3;
/// 9 s after the summons the weapons turn aggressive and attack a random target. Phase 3: his line, 6 s later Resurrection
/// on the advisors (phase 4), 192 s later phase 5. Phase 4: every advisor's real death counts down; the fourth starts phase 5
/// at once. Phase 5: his line, fresh threat, attackable and moving, a random target: Fireball at his victim at 1 s (2.4-7.5 s),
/// Flame Strike at a random target within 100 yd at 15 s (30.25-50.65 s), his phoenix line and Phoenix at 50 s
/// (35.45-41.55 s), Mind Control at 20-23 s (23-26 s; his line at 50 %) with Arcane Disruption 3 s after it, his pyroblast
/// line, Shock Barrier and everything 10 s later at 60 s (50 s): Pyroblast at his victim every 4 s for 8.5 s. At 50 %:
/// everything stops, passive, he walks home; there the transition (unattackable, his line, the room opens at 17.5 s, at 36 s
/// back to his home) and the last phase: aggressive and attackable, Fireball at once (2.4-7.5 s), Flame Strike at 10 s,
/// Phoenix at 50 s (61.45-96.55 s), Gravity Lapse at 5 s (90 s: everything 30 s later, Gravity Lapse, five Nether Vapors,
/// Nether Beam every 4 s, Shock Barrier every 10 s until 20.5 s, at 32 s the vapors go and he chases again; his line).
/// His kills: his line; his death: the generic boss death (doors).
/// Deviations:
///  - Summon Weapons 36976 (spell_kaelthas_summon_weapons) is refused: the port casts its seven summons 36958-36964 itself,
///    as the script does.
///  - Resurrection 36450 (HEAL_MAX_HEALTH and a MOD_STAT aura at the advisors) is refused: the port gives each advisor the
///    order its SpellHit carries (full health, standing, 6 s later back in the fight).
///  - Kael Phase Two 36709 (a DUMMY at TARGET_UNIT_SRC_AREA_ENTRY) is refused: an advisor's feign death or death tells
///    Kael'thas directly, as his SpellHit hears it.
///  - Mind Control 36797 (spell_kaelthas_mind_control: MOD_POSSESS, MOD_SCALE and MOD_CONFUSE? at three players) is refused:
///    the realm has no creature control of a character. The script's own work is kept - three random players in his line of
///    sight other than his victim lose their threat on him - but they are not charmed, enlarged or turned on their group.
///  - Gravity Lapse 35941 (spell_kaelthas_gravity_lapse) is refused: the port does its work - up to 25 players are teleported
///    to Gravity Lapse's 25 points around him (35966-35990: TARGET_DEST_CASTER_* at 0 / 5 / 10 / 15 yd, his facing), thrown
///    up (Gravity Lapse knockback 34480: 25 yd/s upwards) and given the 30 s FLY of 39432 when the realm decodes that aura
///    on characters (localPlayerItemFlight). The knockback's periodic part is not kept.
///  - Summon Nether Vapor 35865 (script) is refused: the five vapors are summoned by the port at the script's points.
///  - Nether Beam 35869 (script) is refused: the port casts Nether Beam 35873 at up to five random players of his threat list,
///    as the script does.
///  - Remove Enchanted Weapons 39497 (at his intro and death) is refused: the legendary weapons a player looted are not taken
///    away (39498-39504 are the players' own item removals, which the realm does not run).
///  - The transition's scene is not reproduced: the gaining-power and explosion visuals, the six nether beams of the World
///    Triggers, Grow, the take-off to 75 yd and the floating, Kael Full Power and the pure nether beams (36091, 36184,
///    36550, 36092, 36089/36090, 36364-36371, 36196-36291 are refused or cosmetic). Its timeline is kept: he stays
///    unattackable at his home, the room opens at 17.5 s and the last phase starts at 36 s.
///  - CheckEvadeIfOutOfCombatArea (165 yd) is the runtime's leash.
struct PortKaelthas : LocalBossAI {
    enum : uint32_t { kSummonWeaponA=36958, kSummonWeaponG=36964, kFireball=36805, kArcaneDisruption=36834, kPhoenix=36723,
                      kShockBarrier=36815, kPyroblast=36819, kFlameStrike=36735, kNetherBeamDamage=35873, kGravityLapseFly=39432 };
    enum : uint8_t { kSayIntro=0, kSayIntroCapernian=1, kSayIntroTelonicus=2, kSayIntroThaladred=3, kSayIntroSanguinar=4,
                     kSayPhase2Weapon=5, kSayPhase3Advance=6, kSayPhase4Intro2=7, kSayPhase5Nuts=8, kSaySlay=9,
                     kSayMindControl=10, kSayGravityLapse=11, kSaySummonPhoenix=12, kSayDeath=13, kSayPyroblast=14 };
    enum : uint8_t { kPhaseNone=0, kPhaseSingleAdvisor=1, kPhaseWeapons=2, kPhaseTransition=3, kPhaseAllAdvisors=4, kPhaseFinal=5 };
    enum : uint32_t { kPointMiddle=1, kPointStartLastPhase=3 };
    enum : uint8_t { kGroupProgress=0, kGroupPyroblast=1, kGroupShockBarrier=2, kGroupNetherBeam=3 };
    enum : uint32_t { kEvPrefight1=1, kEvWeapons1=2, kEvWeapons2=3, kEvAdvisors=4, kEvScene7=56, kEvScene18=67 };
    uint8_t phase=kPhaseNone, advisorsAlive=4;
    bool transitionSceneReached=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        scheduler.schedule(1000,[this](LocalTaskContext&){prepareAdvisors();});
        phase=kPhaseNone;transitionSceneReached=false;advisorsAlive=4;
        sightAggro=false; // MoveInLineOfSight is the script's own (no attack on sight)
        setUnitFlag(kLocalUnitFlagNotSelectable,false);
        setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagDisableMove,true);
        holdChase(true);setReactState(2);
        setRoomState(false);
    }
    /// PrepareAdvisors: Respawn(true) and StopMovingOnCurrentPos of every advisor (JustRespawned: passive, not attackable).
    void prepareAdvisors() {
        for(uint32_t data=KaelEye::kDataThaladred;data<=KaelEye::kDataTelonicus;++data)
            if(auto* advisor=instanceCreature(data)) {
                if(advisor->dead){advisor->respawnTimer=0.f;continue;} // Respawn(true): back at its next update, its reset
                doActionOf(*advisor,KaelEye::kActionPrepare);
            }
    }
    /// SetRoomState: the bridge window and both statues (GO_STATE_READY closes, ACTIVE opens).
    void setRoomState(bool open) {
        for(const uint32_t e:{uint32_t(KaelEye::kBridgeWindow),uint32_t(KaelEye::kStatueRight),uint32_t(KaelEye::kStatueLeft)})
            if(const auto* o=findNearestGameObject(e,250.f))setGoState(o,open?0u:1u);
    }
    void moveInLineOfSight(uint64_t who) override {
        if(phase!=kPhaseNone)return;
        auto* p=playerUnit(who);if(!p||p->dead)return;
        phase=kPhaseSingleAdvisor;
        setInCombatWithZone();
        setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagNotSelectable|kLocalUnitFlagDisableMove,true);
        talk(kSayIntro);
        // DoCastAOE(SPELL_REMOVE_ENCHANTED_WEAPONS, true): refused (see above)
        scheduleTimedEvent(21000,0,[this]{introduceNewAdvisor(kSayIntroThaladred,0);},0,0,kEvPrefight1);
    }
    void killedUnit(uint64_t victim) override {if(playerUnit(victim))talk(kSaySlay);}
    void justSummoned(LocalRealmNpc& s) override {
        summons.push_back(s.guid);
        if(s.entry==KaelEye::kNetherVapor)moveRandomOf(s,20.f);
        if(s.entry>=KaelEye::kWeaponFirst&&s.entry<=KaelEye::kWeaponLast)s.npcReactState=0;
    }
    /// SpellHit of SPELL_KAEL_PHASE_TWO (the advisors' feign death and death; see the deviation above).
    void doAction(int32_t action) override {
        if(action<KaelEye::kActionAdvisorDown||action>KaelEye::kActionAdvisorDown+3)return;
        const int32_t idx=action-KaelEye::kActionAdvisorDown;
        if(phase==kPhaseSingleAdvisor) {
            switch(idx) {
                case 0:introduceNewAdvisor(kSayIntroSanguinar,1);break;
                case 1:introduceNewAdvisor(kSayIntroCapernian,2);break;
                case 2:introduceNewAdvisor(kSayIntroTelonicus,3);break;
                case 3:phaseEnchantedWeaponsExecute();break;
                default:break;
            }
        } else if(phase==kPhaseAllAdvisors) {
            if(advisorsAlive)--advisorsAlive;
            if(!advisorsAlive)phaseKaelExecute();
        }
    }
    /// IntroduceNewAdvisor: the line at 2 s, the advisor in the fight after its talk's length.
    void introduceNewAdvisor(uint8_t line,uint32_t advisor) {
        static constexpr uint32_t kAttackStart[4]={7000,14500,9000,10400};
        scheduler.schedule(2000,[this,line](LocalTaskContext&){talk(line);});
        const uint32_t data=KaelEye::kDataThaladred+advisor;
        scheduler.schedule(kAttackStart[advisor],[this,data](LocalTaskContext&){
            auto* adv=instanceCreature(data);if(!adv||adv->dead)return;
            adv->npcReactState=2;
            g.npcSetUnitFlags(*adv,kLocalUnitFlagNonAttackable,false);
            if(const uint64_t target=selectTarget(Select::Random,0))attackStart(*adv,target);
            g.smartSetInCombatWithZone(*adv,0.f,players());
            talkBy(*adv,0); // SAY_ADVISOR_AGGRO
        });
    }
    void phaseEnchantedWeaponsExecute() {
        scheduleTimedEvent(3000,0,[this]{
            talk(kSayPhase2Weapon);
            for(uint32_t s=kSummonWeaponA;s<=kSummonWeaponG;++s)castSpell(guid,s,true); // spell_kaelthas_summon_weapons
            phase=kPhaseWeapons;
            scheduler.scheduleGroup(95000,kGroupProgress,[this](LocalTaskContext&){phaseAllAdvisorsExecute();});
        },0,0,kEvWeapons1);
        scheduleTimedEvent(9000,0,[this]{
            for(const uint64_t id:summons)
                if(auto* w=creatureUnit(id);w&&!w->dead&&w->entry>=KaelEye::kWeaponFirst&&w->entry<=KaelEye::kWeaponLast) {
                    w->npcReactState=2;
                    g.smartSetInCombatWithZone(*w,0.f,players());
                    if(const uint64_t target=selectTarget(Select::Random,0))attackStart(*w,target);
                }
        },0,0,kEvWeapons2);
    }
    void phaseAllAdvisorsExecute() {
        phase=kPhaseTransition;
        scheduler.cancelGroup(kGroupProgress);
        talk(kSayPhase3Advance);
        scheduleTimedEvent(6000,0,[this]{
            // DoCastSelf(SPELL_RESURRECTION): refused - its SpellHit at every advisor (see above)
            for(uint32_t data=KaelEye::kDataThaladred;data<=KaelEye::kDataTelonicus;++data)
                if(auto* adv=instanceCreature(data);adv&&!adv->dead)doActionOf(*adv,KaelEye::kActionResurrect);
            phase=kPhaseAllAdvisors;
        },0,0,kEvAdvisors);
        scheduler.scheduleGroup(192000,kGroupProgress,[this](LocalTaskContext&){phaseKaelExecute();});
    }
    void phaseKaelExecute() {
        scheduler.cancelAll();
        talk(kSayPhase4Intro2);
        phase=kPhaseFinal;
        resetAllThreat();
        setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagNotSelectable|kLocalUnitFlagDisableMove,false);
        holdChase(false);
        if(const uint64_t target=selectTarget(Select::Random,0))attackStart(*self,target);
        scheduleHealthCheck({50},[this]{
            if(transitionSceneReached)return;
            transitionSceneReached=true;
            scheduler.cancelAll();
            interruptNonMeleeSpells();
            setReactState(0);holdChase(true);
            movePoint(kPointMiddle,self->homeX,self->homeY,self->homeZ);
        });
        scheduleTimedEvent(1000,0,[this]{doCastVictim(kFireball);},2400,7500);
        scheduleTimedEvent(15000,0,[this]{doCastRandomTarget(kFlameStrike,0,100.f);},30250,50650);
        scheduleTimedEvent(50000,0,[this]{talk(kSaySummonPhoenix);doCastSelf(kPhoenix);},35450,41550);
        scheduleTimedEvent(20000,23000,[this]{
            if(urand(0,99)<50)talk(kSayMindControl);
            mindControl();
            scheduler.schedule(3000,[this](LocalTaskContext&){doCastSelf(kArcaneDisruption);});
        },23000,26000);
        scheduleTimedEvent(60000,0,[this]{
            talk(kSayPyroblast);
            doCastSelf(kShockBarrier);
            scheduler.delayAll(10000);
            scheduler.scheduleGroup(0,kGroupPyroblast,[this](LocalTaskContext& c){doCastVictim(kPyroblast);c.repeat(4000);})
                     .scheduleGroup(8500,kGroupPyroblast,[this](LocalTaskContext&){scheduler.cancelGroup(kGroupPyroblast);});
        },50000);
    }
    /// spell_kaelthas_mind_control's own work (see the deviation above): three random players in line of sight, not his
    /// victim, lose their threat.
    void mindControl() {
        std::vector<uint64_t> pick;
        for(auto* p:players())
            if(p&&!p->dead&&p->mapId==self->mapId&&p->instanceId==self->instanceId&&p->guid!=victim()&&threatOf(p->guid)&&withinLOS(p->guid))
                pick.push_back(p->guid);
        while(pick.size()>3)pick.erase(pick.begin()+urand(0,uint32_t(pick.size()-1)));
        for(const uint64_t t:pick)modifyThreatByPercent(t,-100);
    }
    void movementInform(uint32_t,uint32_t id) override {
        if(id==kPointMiddle)executeMiddleEvent();
        else if(id==kPointStartLastPhase)startLastPhase();
    }
    void executeMiddleEvent() {
        setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagNotSelectable,true);
        scheduler.clearValidator();
        setFacing(float(M_PI));
        talk(kSayPhase5Nuts);
        // EVENT_SCENE_2 .. EVENT_SCENE_6, 8 .. 17: the scene's visuals (see the deviation above)
        scheduleTimedEvent(17500,0,[this]{setRoomState(true);},0,0,kEvScene7);
        scheduleTimedEvent(36000,0,[this]{movePoint(kPointStartLastPhase,self->homeX,self->homeY,self->homeZ);},0,0,kEvScene18);
    }
    void startLastPhase() {
        setReactState(2);
        setUnitFlag(kLocalUnitFlagNotSelectable|kLocalUnitFlagNonAttackable,false);
        holdChase(false);
        scheduler.setValidator([this]{return !casting();});
        scheduleTimedEvent(0,0,[this]{doCastVictim(kFireball);},2400,7500);
        scheduleTimedEvent(10000,0,[this]{doCastRandomTarget(kFlameStrike,0,100.f);},30250,50650);
        scheduleTimedEvent(50000,0,[this]{talk(kSaySummonPhoenix);doCastSelf(kPhoenix);},61450,96550);
        scheduleTimedEvent(5000,0,[this]{
            scheduler.delayAll(30000);
            gravityLapse();
            summonNetherVapors();
            scheduler.scheduleGroup(4000,kGroupNetherBeam,[this](LocalTaskContext& c){netherBeam();c.repeat(4000);})
                     .scheduleGroup(0,kGroupShockBarrier,[this](LocalTaskContext& c){doCastSelf(kShockBarrier);c.repeat(10000);})
                     .scheduleGroup(20500,kGroupShockBarrier,[this](LocalTaskContext&){scheduler.cancelGroup(kGroupShockBarrier);})
                     .schedule(32000,[this](LocalTaskContext&){
                         for(auto* v:creaturesWithEntry(KaelEye::kNetherVapor))if(v->npcSummonType)despawnOrUnsummon(*v);
                         scheduler.cancelGroup(kGroupNetherBeam);
                         holdChase(false);
                     });
            holdChase(true);stopMoving();
            talk(kSayGravityLapse);
        },90000);
    }
    /// spell_kaelthas_gravity_lapse's work (see the deviation above): Gravity Lapse's 25 teleports 35966-35990 - each at
    /// TARGET_DEST_CASTER_<direction> at its effect radius - then the knockback 34480 and the FLY 39432 at the player.
    void gravityLapse() {
        // (angle from his facing, radius) of 35966 .. 35990 (TARGET_DEST_CASTER_FRONT 47 / FRONT_LEFT 41 / RIGHT 49 /
        // BACK_LEFT 42 / BACK 48 / the caster 18 / BACK_RIGHT 43 / FRONT_RIGHT 44 / LEFT 50; radius indices 8, 13, 18).
        static constexpr float kPi=3.14159265f;
        static constexpr std::array<std::pair<float,float>,25> kPoints{{
            {0.f,5.f},{kPi/4,5.f},{-kPi/2,5.f},{3*kPi/4,5.f},{kPi,5.f},{0.f,0.f},{-3*kPi/4,5.f},{-kPi/4,15.f},{kPi/2,5.f},
            {kPi/2,15.f},{-kPi/4,5.f},{-3*kPi/4,15.f},{0.f,10.f},{kPi,15.f},{kPi/4,10.f},{-kPi/2,15.f},{kPi/4,15.f},
            {0.f,15.f},{-kPi/4,10.f},{kPi/2,10.f},{-3*kPi/4,10.f},{kPi,10.f},{3*kPi/4,10.f},{-kPi/2,10.f},{3*kPi/4,15.f}}};
        size_t next=0;
        const auto* fly=g.content->spell(kGravityLapseFly);
        const bool flyDecoded=fly&&fly->unsupportedReason.empty()&&fly->buffFly;
        for(auto* p:players()) {
            if(next>=kPoints.size())break;
            if(!p||p->dead||p->mapId!=self->mapId||p->instanceId!=self->instanceId||p->flight.active)continue;
            const auto [angle,radius]=kPoints[next++];
            p->x=self->x+std::cos(self->orientation+angle)*radius;
            p->y=self->y+std::sin(self->orientation+angle)*radius;
            p->z=self->z;p->orientation=self->orientation;
            p->transportEntry=0;++p->positionRevision;finishLocalTeleport(*p,*g.content);
            // lapseTeleport: the knockback (EFFECT_0 KNOCK_BACK, BasePoints 250: 25 yd/s up) and the FLY aura
            if(p->castingSpellId)clearCast(*p,LocalCastStatus::Interrupted);
            p->knockbackCos=1.f;p->knockbackSin=0.f;p->knockbackSpeedXY=0.f;p->knockbackSpeedZ=25.f;
            ++p->knockbackSequence;if(!p->knockbackSequence)p->knockbackSequence=1;
            if(flyDecoded&&p->statAuras.size()<kLocalMaxStatAuras)
                p->statAuras.push_back(LocalStatAura{kGravityLapseFly,fly->durationMs,p->mapId,p->instanceId,guid});
        }
    }
    /// spell_kaelthas_summon_nether_vapor: five Nether Vapors on a 6 yd ring, 7 + i yd up, for 30 s.
    void summonNetherVapors() {
        for(uint32_t i=0;i<5;++i) {
            const float a=float(i)/5.f*2.f*float(M_PI);
            summon(KaelEye::kNetherVapor,self->x+6.f*std::cos(a),self->y+6.f*std::sin(a),self->z+7.f+float(i),0.f,kLocalSummonTimed,30000);
        }
    }
    /// spell_kaelthas_nether_beam: Nether Beam 35873 at up to five random players of his threat list.
    void netherBeam() {
        std::vector<uint64_t> list;
        for(auto* p:players())if(p&&!p->dead&&p->mapId==self->mapId&&p->instanceId==self->instanceId&&threatOf(p->guid))list.push_back(p->guid);
        while(list.size()>5)list.erase(list.begin()+urand(0,uint32_t(list.size()-1)));
        for(const uint64_t t:list)castSpell(t,kNetherBeamDamage,true);
    }
    void updateAI(uint32_t diff) override {
        scheduler.update(diff);
        if(!updateVictim())return;
        if(phase==kPhaseFinal&&!transitionSceneReached)doMeleeAttackIfReady();
        else if(phase==kPhaseFinal&&self->npcReactState==2)doMeleeAttackIfReady();
    }
    void justDied(uint64_t killer) override {
        talk(kSayDeath);
        LocalBossAI::justDied(killer);
        // DoCastAOE(SPELL_REMOVE_ENCHANTED_WEAPONS, true): refused (see above)
    }
};

// ---------------------------------------------------------------- 4.1532 The Eye: Kael'thas's advisors

// port 20064 npc_thaladred Outland/TempestKeep/Eye/boss_kaelthas.cpp
// port 20060 npc_lord_sanguinar Outland/TempestKeep/Eye/boss_kaelthas.cpp
// port 20062 npc_capernian Outland/TempestKeep/Eye/boss_kaelthas.cpp
// port 20063 npc_telonicus Outland/TempestKeep/Eye/boss_kaelthas.cpp
/// 4.1532 advisor_baseAI and its four advisors. JustRespawned: not attackable and passive. A lethal hit while death is
/// prevented: health kept at 1 and, the first time, the events stop, it stops attacking, turns unselectable, tells
/// Kael'thas (SPELL_KAEL_PHASE_TWO) and plays dead (Permanent Feign Death 29266). Kael'thas's Resurrection: the feign death
/// off, standing, full health, 6 s later death is no longer prevented, selectable, fresh threat, zone combat, aggressive,
/// a random target and its events again. Its death: its line, the events stop, Kael'thas told. Engaged: its events -
///  - Thaladred: every 10 s (first at 0.1 s) a fresh threat list and a random player fixated (+10 000 000 threat, his emote
///    at it); Psychic Blow at his victim at 4-19.35 s (15.7-48.9 s); Rend at 3-6.05 s (15.7-48.9 s); Silence on himself
///    while his victim casts, at 3-6.05 s (3.6-15.2 s).
///  - Sanguinar: Bellowing Roar at 0-2 s (30-40 s).
///  - Capernian: Fireball at her victim every 2.5 s; Conflagration at a random target within 30 yd at 7-10 s (18.5-20.5 s);
///    Arcane Burst at a random target within 8 yd at 3 s (6 s).
///  - Telonicus: Bomb at his victim at once (3.6-7.1 s); Remote Toy at a random target within 100 yd at 13.25 s (15.75 s).
/// Deviations:
///  - Kael Phase Two 36709 is refused: Kael'thas is told directly (PortKaelthas::doAction).
///  - Capernian's AttackStart / MoveChase(victim, 30) range is not kept: she chases into melee range between her casts.
///  - Remote Toy 37027 (spell_kaelthas_remote_toy: a PERIODIC_TRIGGER_SPELL every 5 s for 60 s whose tick stuns its holder
///    with Remote Toy 37029 at 66 %) is refused: the port carries the aura's work - every 5 s for 60 s, at 66 %, Telonicus
///    casts 37029 at the holder (the holder's own cast, carried as his). The aura is not shown on the holder.
struct PortKaelAdvisor : LocalCreatureAI {
    enum : uint32_t { kPermanentFeignDeath=29266, kBellowingRoar=44863, kCapFireball=36971, kConflagration=37018, kArcaneBurst=36970,
                      kBomb=37036, kRemoteToyStun=37029, kPsychicBlow=36966, kRend=36965, kSilence=30225 };
    enum : uint8_t { kSayAggro=0, kSayDeath=1, kEmoteFixate=2 };
    bool preventDeath=true, feigning=false;
    struct Toy { uint64_t target=0; uint32_t timerMs=0; uint8_t ticks=0; };
    std::vector<Toy> toys;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        preventDeath=true;feigning=false;toys.clear();
        sightAggro=false;
        setUnitFlag(kLocalUnitFlagNotSelectable,false);
        scheduler.cancelAll();
    }
    void initializeAI() override {reset();justRespawned();}
    /// JustRespawned: not attackable, passive.
    void justRespawned(){setUnitFlag(kLocalUnitFlagNonAttackable,true);setReactState(0);}
    LocalRealmNpc* kaelthas(){return instanceCreature(KaelEye::kDataKaelthas);}
    void tellKael(){if(auto* k=kaelthas();k&&!k->dead)doActionOf(*k,KaelEye::kActionAdvisorDown+KaelEye::advisorIndex(entry));}
    void justEngagedWith(uint64_t) override {scheduleEvents();}
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalCreatureAI::damageTaken(attacker,damage);
        if(!preventDeath)return;
        if(damage>=me().health) {
            damage=me().health?me().health-1:0;
            if(feigning)return;
            scheduler.cancelAll();toys.clear();
            interruptNonMeleeSpells();setReactState(0);holdChase(true); // AttackStop
            setUnitFlag(kLocalUnitFlagNotSelectable,true);
            tellKael();
            doCastSelf(kPermanentFeignDeath,true);
            feigning=true;
        }
    }
    void doAction(int32_t action) override {
        if(action==KaelEye::kActionPrepare){reset();justRespawned();holdChase(false);stopMoving();return;}
        if(action!=KaelEye::kActionResurrect)return;
        removeAurasDueToSpell(kPermanentFeignDeath);
        me().health=me().maxHealth; // SetStandState(STAND), SetFullHealth
        scheduler.schedule(6000,[this](LocalTaskContext&){
            preventDeath=false;feigning=false;
            setUnitFlag(kLocalUnitFlagNotSelectable,false);
            resetAllThreat();
            setInCombatWithZone();
            setReactState(2);holdChase(false);
            if(const uint64_t t=selectTarget(Select::Random,0))attackStart(*self,t);
            scheduleEvents();
        });
    }
    void justDied(uint64_t) override {talk(kSayDeath);scheduler.cancelAll();toys.clear();tellKael();}
    void scheduleEvents() {
        switch(entry) {
            case KaelEye::kSanguinar:
                scheduleTimedEvent(0,2000,[this]{doCastSelf(kBellowingRoar);},30000,40000);
                break;
            case KaelEye::kCapernian:
                scheduleTimedEvent(0,0,[this]{doCastVictim(kCapFireball);},2500);
                scheduleTimedEvent(7000,10000,[this]{doCastRandomTarget(kConflagration,0,30.f);},18500,20500);
                scheduleTimedEvent(3000,0,[this]{doCastRandomTarget(kArcaneBurst,0,8.f);},6000);
                break;
            case KaelEye::kTelonicus:
                scheduleTimedEvent(0,0,[this]{doCastVictim(kBomb);},3600,7100);
                scheduleTimedEvent(13250,0,[this]{
                    if(const uint64_t t=selectTarget(Select::Random,0,100.f,true))toys.push_back({t,5000,12}); // Remote Toy 37027
                },15750);
                break;
            case KaelEye::kThaladred:
                scheduleTimedEvent(100,0,[this]{
                    resetAllThreat();
                    if(const uint64_t t=selectTarget(Select::Random,0,0.f,true)){addThreat(t,10000000);talk(kEmoteFixate,t);}
                },10000);
                scheduleTimedEvent(4000,19350,[this]{doCastVictim(kPsychicBlow);},15700,48900);
                scheduleTimedEvent(3000,6050,[this]{doCastVictim(kRend);},15700,48900);
                scheduleTimedEvent(3000,6050,[this]{
                    if(auto* v=playerUnit(victim());v&&v->castingSpellId)doCastSelf(kSilence);
                },3600,15200);
                break;
            default:break;
        }
    }
    void updateAI(uint32_t diff) override {
        scheduler.update(diff);
        for(auto& t:toys) { // spell_kaelthas_remote_toy (see the deviation above)
            if(!t.ticks)continue;
            if(t.timerMs>diff){t.timerMs-=diff;continue;}
            t.timerMs=5000;--t.ticks;
            if(auto* p=playerUnit(t.target);p&&!p->dead&&urand(0,99)<66)castSpell(t.target,kRemoteToyStun,true);
        }
        std::erase_if(toys,[](const Toy& t){return !t.ticks;});
        if(feigning)return;
        if(!updateVictim())return;
        if(casting())return;
        doMeleeAttackIfReady();
    }
};

// ---------------------------------------------------------------- 4.1532 The Eye: Flame Strike Trigger (Kael)

// port 21369 spell_kaelthas_flame_strike Outland/TempestKeep/Eye/boss_kaelthas.cpp
// port 21369 npc_flame_strike_trigger_kael Outland/TempestKeep/Eye/boss_kaelthas.cpp
/// 4.1532 the Flame Strike Trigger (Kael) summoned by Flame Strike 36735 (NullCreatureAI): its Flame Strike aura 36730
/// (the creature_template_addon visual, 5 s) goes and spell_kaelthas_flame_strike's OnRemove makes it drop every aura, cast
/// Flame Strike 36731 at itself and despawn 2 s later.
/// Deviations: the 36730 aura (a DUMMY with that script) is refused, so the port times its 5 s itself; 36731 is admitted
/// without its burning ground and with its damage capped (npc_spell_scripts.py PLAIN_ROW_EDITS[36731]).
struct PortKaelFlameStrikeTrigger : LocalCreatureAI {
    enum : uint32_t { kFlameStrikeDamage=36731 };
    uint32_t blastMs=5000, despawnMs=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {sightAggro=false;setReactState(0);holdChase(true);}
    void updateAI(uint32_t diff) override {
        if(blastMs) {
            if(blastMs>diff){blastMs-=diff;return;}
            blastMs=0;removeAllAuras();castSpell(guid,kFlameStrikeDamage,true);despawnMs=2000;return;
        }
        if(despawnMs) {
            if(despawnMs>diff){despawnMs-=diff;return;}
            despawnMs=0;despawnOrUnsummon(*self);
        }
    }
};
