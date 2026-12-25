// boss ports, Ulduar part 1 (map 603): Ignis the Furnace Master with his Iron Constructs, Kologarn with his arms, the
// Assembly of Iron (Steelbreaker, Runemaster Molgeim, Stormcaller Brundir), XT-002 Deconstructor with his heart and adds,
// Razorscale with the Expedition Commander, the harpoon guns and the Dark Rune dwarves, and Flame Leviathan. The instance
// part (encounter states, the doors, the Leviathan towers / hard mode flags) is the Ulduar section of
// local_instance_ports.inc.
//
// The local creature_template rows predate a few AzerothCore renames: the ports carry the 4e80596 behaviour under the names
// the local rows hold (npc_xt002_scrapbot for npc_scrapbot, npc_ulduar_dark_rune_guardian for
// npc_razorscale_dark_rune_guardian ...); each such port says so.

struct uld { // ulduar.h (a struct: these ports are members of LocalGameplay::Impl)
static constexpr uint32_t kBossLeviathan=0,kBossIgnis=1,kBossRazorscale=2,kBossXt002=3,kBossAssembly=4,kBossKologarn=5;
static constexpr uint32_t kDataSteelbreaker=20,kDataXt002Heart=401;
static constexpr uint32_t kNpcLeviathan=33113,kNpcIgnis=33118,kNpcRazorscale=33186,kNpcXt002=33293,kNpcKologarn=32930;
// Unit::RemoveAuraFromStack on a creature: one stack less, the aura gone with its last stack.
static void removeAuraStack(Impl& g,LocalRealmNpc& m,uint32_t spell) {
    for(auto& b:m.npcBuffs)if(b.spellId==spell&&(b.remainingMs||b.indefinite)) {
        if(b.stacks>1){--b.stacks;return;}
        g.npcEraseBuffs(m,[&](const LocalNpcBuff& x){return x.spellId==spell;});
        return;
    }
}
};

// ---------------------------------------------------------------- 4.1544 Ulduar: Ignis the Furnace Master

// port 33121 npc_ulduar_iron_construct Northrend/Ulduar/Ulduar/boss_ignis.cpp
/// 4.1544 npc_ulduar_iron_construct (ScriptedAI). Created and home again: Freeze Anim (38757) on itself. Reset: passive and
/// not selectable. Activate Construct (62488) from Ignis: the freeze gone, selectable and aggressive, Ignis casts Strength of
/// the Creator (64473) on himself, the construct attacks his victim and joins the zone's combat. Heat (65667) at 10 stacks:
/// one stack back to 10, Molten (62373) and its threat reset. Every 1 s while Molten: within 18 yd of a water trigger
/// (22515) Molten is replaced by Brittle (62382). Brittle (spell_ignis_brittle_aura): a hit of 5000 or more shatters it -
/// it dies and Ignis counts the shatter (the Shattered achievement's 5 s window). Death: one stack of 64473 off Ignis.
/// Deviations: 62488's target (one inactive construct, SPELLVALUE_MAX_TARGETS 1) is chosen by Ignis' port, which hands
/// the activation to this port (doAction) - the local SpellHit only reports a character's spell. Heat Area (62343) is
/// refused, so Heat never stacks and Molten (62373, refused) never comes: the water check and the Brittle shatter are carried
/// but not reached. Shatter (62383) is refused - the shattering hit kills the construct without the spell's blast.
struct PortIronConstruct : LocalCreatureAI {
    enum : uint32_t { kFreezeAnim=38757, kActivateConstruct=62488, kStrength=64473, kHeat=65667, kMolten=62373,
                      kBrittle=62382, kWaterTrigger=22515 };
    enum : int32_t { kActionActivate=1 };
    uint32_t timer=1000;
    bool frozenOnce=false;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        if(!frozenOnce){frozenOnce=true;doCastSelf(kFreezeAnim,true);} // the constructor's cast
        timer=1000;
        setReactState(0); // REACT_PASSIVE
        setUnitFlag(kLocalUnitFlagNotSelectable,true);
    }
    void justReachedHome() override {doCastSelf(kFreezeAnim,true);}
    void moveInLineOfSight(uint64_t) override {}
    void doAction(int32_t action) override {
        if(action!=kActionActivate)return; // SpellHit(SPELL_ACTIVATE_CONSTRUCT)
        removeAurasDueToSpell(kFreezeAnim);
        setUnitFlag(kLocalUnitFlagNotSelectable,false);
        setReactState(2); // REACT_AGGRESSIVE
        if(auto* ignis=instanceCreature(uld::kBossIgnis)) {
            castSpellBy(*ignis,ignis->guid,kStrength,true);
            if(ignis->targetGuid)attackStart(me(),ignis->targetGuid);
            doZoneInCombat();
        }
    }
    void spellHit(uint64_t,uint32_t spell) override {
        if(spell!=kHeat)return;
        if(g.npcAuraCount(me(),kHeat)>=10) {
            for(auto& b:me().npcBuffs)if(b.spellId==kHeat&&b.stacks>10)--b.stacks; // heat->ModStackAmount(-1)
            doCastSelf(kMolten,true);
            resetAllThreat();
        }
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalCreatureAI::damageTaken(attacker,damage);
        // spell_ignis_brittle_aura: CheckProc (5000 damage on Brittle 62382) and HandleProc
        if(damage<5000||!unitHasAura(me().guid,kBrittle)||me().dead)return;
        damage=me().health; // Unit::Kill(attacker, construct)
        if(auto* ignis=instanceCreature(uld::kBossIgnis))doActionOf(*ignis,0); // ACTION_CONSTRUCT_SHATTERED
    }
    void justDied(uint64_t) override {
        if(auto* ignis=instanceCreature(uld::kBossIgnis))uld::removeAuraStack(g,*ignis,kStrength);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(timer<=diff) {
            timer=1000;
            if(unitHasAura(me().guid,kMolten)&&findNearestCreature(kWaterTrigger,18.f)){removeAurasDueToSpell(kMolten);doCastSelf(kBrittle,true);}
        } else timer-=diff;
        doMeleeAttackIfReady();
    }
};

// port 33118 boss_ignis Northrend/Ulduar/Ulduar/boss_ignis.cpp
/// 4.1544 boss_ignis (BossAI, BOSS_IGNIS). Engaged: every Iron Construct within 300 yd respawned at home if dead, reset and
/// frozen again; Activate Construct at 40 s (40 s) with his summon line - the 20th activation brings his berserk line and
/// Berserk (64238) instead of the repeat; his aggro line, the zone in combat, IN_PROGRESS. A shattered construct within 5 s
/// of the last sets the Shattered data. Out of the furnace room (x 490-690, y 130-410) he evades. Death: his line and every
/// engaged living construct within 300 yd killed. Slay line at a character.
/// Deviations: Scorch (62546, with Scorched Ground 62548 through spell_ignis_scorch_aura), Flame Jets (62680), Grab
/// (62707 / 62708, spell_ignis_grab_initial) and Slag Pot (62717, spell_ignis_slag_pot_aura) are refused by the generator:
/// the scorch at 10 s (20 s) with its root and line, the jets at 32 s (25 s) with their emote and the grab at 25 s (24 s, with
/// its 6 s DelayEvents) are not run. Activate Construct's single target is chosen here (a random frozen construct within
/// 300 yd) and the activation handed to that construct's port. The timed Stokin' the Furnace achievement is not tracked.
struct PortIgnis : LocalBossAI {
    enum : uint32_t { kActivateConstruct=62488, kBerserk=64238, kIronConstruct=33121, kFreezeAnim=38757 };
    enum : uint32_t { kEventActivateConstruct=1 };
    enum : uint8_t { kSayAggro=0, kSaySummon=1, kSaySlay=4, kSayBerserk=5, kSayDeath=6 };
    uint8_t counter=0;
    bool shattered=false;
    uint64_t lastShatterMs=0,nowMs=0;
    using LocalBossAI::LocalBossAI;
    void reset() override {LocalBossAI::reset();counter=0;shattered=false;lastShatterMs=0;}
    void moveInLineOfSight(uint64_t) override {}
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        stopTimedAchievement(20951);startTimedAchievement(20951); // 4.1895 Stokin' the Furnace
        for(auto* c:creaturesWithEntryInRange(kIronConstruct,300.f)) {
            if(!c)continue;
            if(c->dead){c->respawnTimer=0.f;continue;} // Respawn: its reset freezes it again
            enterEvadeModeOf(*c); // AI()->Reset() at home
            if(!g.npcBuffPresent(*c,kFreezeAnim))castSpellBy(*c,c->guid,kFreezeAnim,true);
        }
        shattered=false;lastShatterMs=0;
        events.reset();
        events.schedule(kEventActivateConstruct,raidMode(40000u,30000u)); // 4.1707 RAID_MODE(40s, 30s)
        talk(kSayAggro);
        doZoneInCombat();
    }
    void doAction(int32_t action) override {
        if(action!=0)return; // ACTION_CONSTRUCT_SHATTERED
        if(lastShatterMs&&nowMs-lastShatterMs<=5000)shattered=true;
        lastShatterMs=nowMs?nowMs:1;
    }
    uint32_t getData(uint32_t id) override {return id==0&&shattered?1:0;}
    void killedUnit(uint64_t victim) override {if(playerUnit(victim))talk(kSaySlay);}
    void justDied(uint64_t killer) override {
        talk(kSayDeath);
        LocalBossAI::justDied(killer);
        for(auto* c:creaturesWithEntryInRange(kIronConstruct,300.f))
            if(c&&!c->dead&&creatureEngaged(*c))g.npcKillSelf(*c,players());
    }
    void updateAI(uint32_t diff) override {
        nowMs+=diff;
        if(!updateVictim())return;
        if(me().x<490.f||me().x>690.f||me().y<130.f||me().y>410.f){enterEvadeModeOf(me());return;}
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case kEventActivateConstruct: {
                talk(kSaySummon);
                std::vector<LocalRealmNpc*> frozen;
                for(auto* c:creaturesWithEntryInRange(kIronConstruct,300.f))
                    if(c&&!c->dead&&g.npcBuffPresent(*c,kFreezeAnim))frozen.push_back(c);
                if(!frozen.empty()) {
                    auto* c=frozen[urand(0,uint32_t(frozen.size()-1))];
                    castSpell(c->guid,kActivateConstruct);
                    doActionOf(*c,PortIronConstruct::kActionActivate);
                }
                if(++counter>=20){talk(kSayBerserk);doCastSelf(kBerserk,true);break;}
                events.repeat(raidMode(40000u,30000u)); // 4.1707 RAID_MODE(40s, 30s)
                break;
            }
            default: break;
        }
        doMeleeAttackIfReady();
    }
};

// ---------------------------------------------------------------- 4.1544 Ulduar: Kologarn

// port 32930 boss_kologarn Northrend/Ulduar/Ulduar/boss_kologarn.cpp
/// 4.1544 boss_kologarn (BossAI, BOSS_KOLOGARN). He never moves (AttackStart is Unit::Attack alone). A character within
/// 45 yd stands him up and both arms show Arm Respawn Visual (64753); he aggroes within 30 yd. Engaged: IN_PROGRESS, his
/// line; the sweep at 17 s (17 s, while the left arm is on: Arm Sweep 63766 from the Armsweep Stalker, the shockwave line
/// half the time, 1 s DelayEvents). An arm gone while engaged: its line, the arm back after 50 s (with 64753), Arm Dead
/// (63629) on himself (his own damage stops at 1 health); both gone: Stone Shout every 2 s. Slay line two times in three.
/// Death: his line, the bridge (194232) ready, the arms despawn after 3 s, not selectable.
/// 4.1899 Stone Grip (62166 / 63981, refused; spell_ulduar_stone_grip_cast_target) is carried at 15 s (25 s) while the right arm
/// is on: his line and emote, and RAID_MODE 1 / 3 random characters other than his victim are put in the right arm's hand
/// (Ride Right Arm 62056 / 63985: the port's hold - stunned - with the character at the arm), taking 64290 / 64292's
/// 2925-3075 / 3413-3587 every second; the arm's next RAID_MODE(80000, 380000) damage (or its death) frees them
/// (boss_kologarn_arms DamageTaken: RemoveAurasByType(SPELL_AURA_CONTROL_VEHICLE)).
/// Deviations: Overhead Smash (63356) / One-Armed Overhead Smash (63573) at 8 s (14 s), Petrifying Breath (62030, his swing out of reach) and Stone Shout (63716) are refused by the
/// generator and not run (4.1702 Focused Eyebeam 63342 is carried: see focusedEyebeam and the eyes' port) - out of reach
/// he waits (the swing at another character in reach, SelectNearbyTarget, is not carried). The arms are not installed in
/// his vehicle seats (no vehicle_template_accessory row and no seat runtime for a ported boss): the port summons them beside
/// him (TEMPSUMMON_MANUAL_DESPAWN) and an arm's death reports to him in place of the seat's PassengerBoarded(apply=false).
/// With no Armsweep Stalker in the world he casts Arm Sweep himself. The chest of the kill (195046) is the instance's.
struct PortKologarn : LocalBossAI {
    enum : uint32_t { kArmDead=63629, kArmRespawnVisual=64753, kArmSweep=63766, kLeftArm=32933, kRightArm=32934,
                      kSweepTrigger=33661, kBridge=194232, kEyeLeft=33632, kEyeRight=33802 };
    enum : uint32_t { kEventSweep=3, kEventRestoreLeft=4, kEventRestoreRight=5, kEventFocusedEyebeam=6, kEventGrip=2 };
    static constexpr int32_t kActionReleaseGrip=102;
    static constexpr uint8_t kSayGrabPlayer=5,kEmoteStoneGrip=8;
    std::vector<uint64_t> gripped; uint32_t gripTickMs=1000; // 4.1899 Stone Grip
    enum : int32_t { kActionLeftArmGone=100, kActionRightArmGone=101, kActionRubble=56 };
    enum : uint8_t { kSayAggro=0, kSaySlay=1, kSayLeftArmGone=2, kSayRightArmGone=3, kSayShockwave=4, kSayDeath=6 };
    uint64_t left=0,right=0;
    bool standing=false;
    uint8_t rubbleAchievement=0;bool looksAchievement=true; // 4.1899 _looksAchievement
    using LocalBossAI::LocalBossAI;
    LocalRealmNpc* arm(uint64_t id){auto* m=creatureUnit(id);return m&&!m->dead&&!m->npcUnsummoned&&!m->npcDespawned?m:nullptr;}
    /// AttachLeftArm / AttachRightArm (Vehicle::InstallAccessory seat 0 / 1): summoned beside him.
    void attachArm(bool isLeft) {
        uint64_t& id=isLeft?left:right;
        if(arm(id))return;
        const float side=isLeft?-1.f:1.f;
        if(auto* a=summon(isLeft?kLeftArm:kRightArm,me().x+side*std::cos(me().orientation+float(M_PI)/2.f)*12.f,
                          me().y+side*std::sin(me().orientation+float(M_PI)/2.f)*12.f,me().z,me().orientation,kLocalSummonManual,0)) {
            id=a->guid;
            castSpellBy(*a,a->guid,kArmRespawnVisual,true); // PassengerBoarded(apply)
        }
    }
    void releaseGrip(){for(const auto id:gripped)releasePlayer(id,62056);gripped.clear();}
    void reset() override {
        rubbleAchievement=0;looksAchievement=true;releaseGrip();
        setCombatMovement(false);
        LocalBossAI::reset();
        attachArm(true);attachArm(false);
    }
    void justSummoned(LocalRealmNpc& s) override {if(s.entry!=kLeftArm&&s.entry!=kRightArm)LocalBossAI::justSummoned(s);}
    void moveInLineOfSight(uint64_t who) override {
        if(!standing&&playerUnit(who)&&distanceTo(who)<45.f) {
            standing=true; // UNIT_STAND_STATE_STAND
            if(auto* a=arm(left))castSpellBy(*a,a->guid,kArmRespawnVisual,true);
            if(auto* a=arm(right))castSpellBy(*a,a->guid,kArmRespawnVisual,true);
        }
    }
    void doAction(int32_t param) override {
        if(param==kActionRubble){startTimedAchievement(21687);++rubbleAchievement;return;} // 4.1895 an arm died: Disarmed timer
        if(param==55){looksAchievement=false;return;} // 4.1899 DATA_KOLOGARN_LOOKS_ACHIEV: an eyebeam damaged someone
        if(param==kActionReleaseGrip){releaseGrip();return;} // 4.1899 the right arm's freeing damage
        if(param!=kActionLeftArmGone&&param!=kActionRightArmGone)return;
        if(me().dead||!engaged())return; // GetBossState(BOSS_KOLOGARN) != IN_PROGRESS
        if(param==kActionLeftArmGone){left=0;talk(kSayLeftArmGone);events.schedule(kEventRestoreLeft,50000);}
        else {right=0;talk(kSayRightArmGone);events.schedule(kEventRestoreRight,50000);releaseGrip();}
        doCastSelf(kArmDead,true);
    }
    uint32_t getData(uint32_t param) override {
        if(param==56)return rubbleAchievement>=5;
        if(param==57)return !rubbleAchievement;
        if(param==55)return looksAchievement;
        return 0;
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        if(attacker==me().guid&&me().health)damage=std::min<uint32_t>(damage,uint32_t(me().health-1)); // Arm Dead
        LocalBossAI::damageTaken(attacker,damage);
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        events.schedule(kEventSweep,17000);
        events.schedule(kEventFocusedEyebeam,10000); // 4.1702
        events.schedule(kEventGrip,15000); // 4.1899
        talk(kSayAggro);
    }
    void killedUnit(uint64_t) override {if(!urand(0,2))return;talk(kSaySlay);}
    /// 4.1702 Focused Eyebeam Summon (63342, its target filter spell_kologarn_focused_eyebeam): a random one of the three
    /// characters farthest from him that are not his victim (NonTankTargetSelector), else any one; it force-casts Focused
    /// Eyebeam Summon (63343: the left eye 33632 at its left, TARGET_DEST_CASTER_LEFT) and Summon 2 (63701: the right eye
    /// 33802 at its right) - 4 yd, the summons' 10 s. The eyes are the character's summons (boss_kologarn_eyebeam
    /// IsSummonedBy). The refused summon spells are carried this way (the summon itself; no cast bar).
    void focusedEyebeam() {
        std::vector<std::pair<float,uint64_t>> far;uint64_t fallback=0;
        for(auto* p:players()) {
            if(!p||p->dead||!p->health||p->ghost||p->mapId!=me().mapId||p->instanceId!=me().instanceId)continue;
            const float d=distance2(me().x,me().y,me().z,p->x,p->y,p->z);
            if(d>200.f*200.f)continue;
            if(!fallback||!urand(0,2))fallback=p->guid;
            if(p->guid!=victim())far.push_back({d,p->guid});
        }
        std::sort(far.begin(),far.end(),[](const auto& a,const auto& b){return a.first>b.first;});
        if(far.size()>3)far.resize(3);
        const uint64_t target=far.empty()?fallback:far[urand(0,uint32_t(far.size()-1))].second;
        auto* p=playerUnit(target);if(!p)return;
        const float o=p->orientation,px=p->x,py=p->y,pz=p->z;
        summonByPlayer(target,kEyeLeft,px+4.f*std::cos(o+float(M_PI)/2.f),py+4.f*std::sin(o+float(M_PI)/2.f),pz,o,kLocalSummonTimed,10000);
        summonByPlayer(target,kEyeRight,px+4.f*std::cos(o-float(M_PI)/2.f),py+4.f*std::sin(o-float(M_PI)/2.f),pz,o,kLocalSummonTimed,10000);
    }
    void justDied(uint64_t killer) override {
        LocalBossAI::justDied(killer);
        stopMoving();
        talk(kSayDeath);
        if(const auto* bridge=findNearestGameObject(kBridge,100.f))setGoState(bridge,1); // GO_STATE_READY
        releaseGrip();
        for(const uint64_t id:{left,right})if(auto* a=arm(id)){a->npcDespawnPending=true;a->npcDespawnDelayMs=3000;a->npcDespawnRespawnSeconds=0;}
        setUnitFlag(kLocalUnitFlagNotSelectable,true);
    }
    void gripTick(uint32_t diff) {
        std::erase_if(gripped,[&](uint64_t id){return !playerHeld(id,62056);});
        if(gripped.empty())return;
        auto* a=arm(right);
        if(!a){releaseGrip();return;}
        if(gripTickMs>diff){gripTickMs-=diff;return;}
        gripTickMs=1000;
        const bool h25=is25ManRaid();
        for(const auto id:gripped)if(auto* p=playerUnit(id);p&&!p->dead)
            g.npcAuraDamage(*a,*p,h25?64292u:64290u,1,h25?urand(3413,3587):urand(2925,3075),players(),false);
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        gripTick(diff);
        if(casting())return;
        switch(events.execute()) {
            case kEventGrip: { // 4.1899 carried Stone Grip
                events.schedule(kEventGrip,25000);
                auto* a=arm(right);
                if(!a)break;
                std::vector<LocalRealmPlayer*> picks;
                for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&p->guid!=victim()&&
                    !playerHeld(p->guid,62056))picks.push_back(p);
                for(uint32_t n=raidMode<uint32_t>(1,3);n&&!picks.empty();--n) {
                    const size_t i=urand(0,uint32_t(picks.size()-1));auto* p=picks[i];picks.erase(picks.begin()+std::ptrdiff_t(i));
                    g.uld5TeleportPlayer(*p,a->x,a->y,a->z,p->orientation); // into the arm's hand (the seat)
                    holdPlayer(*p,62056,600000);gripped.push_back(p->guid);
                }
                if(!gripped.empty()){gripTickMs=1000;if(auto* ai=g.ensureCreatureAI(*a,players()))ai->setData(1,raidMode<uint32_t>(80000,380000));} // PassengerBoarded
                talk(kSayGrabPlayer);talk(kEmoteStoneGrip);
                return;
            }
            case kEventSweep:
                if(arm(left)) {
                    if(auto* cr=findNearestCreature(kSweepTrigger,300.f))castSpellBy(*cr,cr->guid,kArmSweep);
                    else doCastSelf(kArmSweep);
                    if(urand(0,1))talk(kSayShockwave);
                }
                events.delayEvents(1000);
                events.schedule(kEventSweep,17000);
                return;
            case kEventFocusedEyebeam: focusedEyebeam();events.schedule(kEventFocusedEyebeam,20000);return; // 4.1702
            case kEventRestoreLeft: attachArm(true); return;
            case kEventRestoreRight: attachArm(false); return;
            default: break;
        }
        if(withinMeleeRange(victim()))doMeleeAttackIfReady();
    }
};

// port 32933 boss_kologarn_arms Northrend/Ulduar/Ulduar/boss_kologarn.cpp
// port 32934 boss_kologarn_arms Northrend/Ulduar/Ulduar/boss_kologarn.cpp
/// 4.1544 boss_kologarn_arms (ScriptedAI): no evade, no sight aggro, no attack, no UpdateAI. The first hit starts Kologarn's
/// combat. Death: Rubble Fall (63821) at its side's rubble point and five Rubble (33768) summoned by Kologarn around it,
/// each in the zone's combat at a random character within 100 yd; Kologarn counts the rubble (achievement data) and the arm
/// leaves his seat - the port reports the arm gone to Kologarn (see PortKologarn).
/// Deviations: Rubble Fall is cast by the arm at the rubble point's position instead of by a summoned trigger
/// (SummonTrigger), the rubble summoned at that point. 4.1899 the right arm counts the damage that frees the Stone Grip
/// victims (SetData 1 from Kologarn: RAID_MODE(80000, 380000) when it takes them while not counting): at zero, or a blow as
/// large as its health, it frees them (Kologarn's port releases its holds).
struct PortKologarnArm : LocalCreatureAI {
    enum : uint32_t { kRubbleFall=63821, kRubble=33768, kLeftArm=32933 };
    bool combatStarted=false;
    int64_t damageDone=0; // 4.1899 _damageDone
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {combatStarted=false;setCombatMovement(false);setReactState(0);}
    void enterEvadeMode() override {}
    void moveInLineOfSight(uint64_t) override {}
    void updateAI(uint32_t) override {}
    void setData(uint32_t type,uint32_t value) override {if(type==1&&damageDone<=0)damageDone=value;}
    void damageTaken(uint64_t who,uint32_t& damage) override {
        LocalCreatureAI::damageTaken(who,damage);
        if(damageDone>0) { // the vehicle control removed: the grip ends
            damageDone-=damage;
            if(damageDone<=0||damage>=me().health){damageDone=0;if(auto* k=instanceCreature(uld::kBossKologarn))doActionOf(*k,102);}
        }
        if(combatStarted)return;
        if(auto* k=instanceCreature(uld::kBossKologarn)){combatStarted=true;if(!creatureEngaged(*k)&&who)attackStart(*k,who);}
    }
    void justDied(uint64_t) override {
        const bool isLeft=entry==kLeftArm;
        const float x=isLeft?1776.97f:1777.82f,y=isLeft?-44.8396f:-3.50803f,z=448.888f;
        auto* k=instanceCreature(uld::kBossKologarn);
        nearTeleportTo(x,y,z,me().orientation);
        doCastSelf(kRubbleFall,true);
        if(k)for(uint8_t i=0;i<5;++i) {
            const float rx=x+float(int(urand(0,10))-5),ry=y+float(int(urand(0,10))-5);
            if(auto* r=g.npcSummon(*k,kRubble,rx,ry,z,0.f,kLocalSummonTimedOutOfCombat,5000,0,false,players())) {
                doZoneInCombat(r);
                if(const uint64_t t=selectNearbyPlayer(100.f))attackStart(*r,t);
            }
        }
        if(k) {
            doActionOf(*k,PortKologarn::kActionRubble);
            doActionOf(*k,isLeft?PortKologarn::kActionLeftArmGone:PortKologarn::kActionRightArmGone); // me->ExitVehicle()
        }
    }
};

// ---------------------------------------------------------------- 4.1544 Ulduar: the Assembly of Iron

/// The three council members (ScriptedAI each, DATA_STEELBREAKER + i): shared by the three ports below.
/// Reset: no loot; with no other living member engaged every dead member respawns and the encounter is NOT_STARTED.
/// Home: inactive, every aura gone. Engaged: in the zone's combat, Berserk (47008) with the member's berserk line after
/// 15 minutes, the first phase, every member not yet in combat attacks. Death: the last of the three sets DONE, casts the
/// kill credit (65195) and speaks the encounter line; otherwise the two others are healed to full, Supercharge (61920) is
/// cast and the death line spoken. Supercharge's hit on a survivor advances its phase (its loot comes back in phase 3).
/// Deviation: the local SpellHit only reports a character's spell, so the dying member hands Supercharge's phase step to
/// each living member directly (doAction) besides casting the spell.
/// 4.1899 the achievement checks: achievement_assembly_of_iron (the killed member with two Supercharges - its phase 3 here)
/// answers through getData(kDataSupercharged); achievement_cant_do_that_while_stunned (the same and Brundir's
/// _stunnedAchievement) is kept in the instance's flags by each member (stunnedCriteria), Brundir's failure remembered per
/// instance past his death.
struct PortAssemblyMember : LocalCreatureAI {
    enum : uint32_t { kSupercharge=61920, kBerserk=47008, kCredit=65195 };
    enum : int32_t { kActionAddCharge=1, kActionSupercharge=2 };
    static constexpr uint32_t kEventEnrage=30;
    uint8_t phase=0;
    static constexpr uint32_t kDataSupercharged=1000;
    using LocalCreatureAI::LocalCreatureAI;
    uint32_t getData(uint32_t id) override {return id==kDataSupercharged&&phase>=3?1u:0u;}
    /// Brundir's Chain Lightning / Lightning Whirl landing (his SpellHitTarget), per instance.
    static std::map<uint32_t,bool>& stunnedFailed(){static std::map<uint32_t,bool> m;return m;}
    void stunnedCriteria() {
        if(!me().instanceId)return;
        const bool ok=phase>=3&&!stunnedFailed()[me().instanceId];
        switch(entry) {
            case 32857:setInstanceCriteria(10090,10091,ok);break; // Stormcaller Brundir (10 / 25 player)
            case 32867:setInstanceCriteria(10422,10424,ok);break; // Steelbreaker
            case 32927:setInstanceCriteria(10423,10425,ok);break; // Runemaster Molgeim
            default:break;
        }
        // achievement_but_im_on_your_side (the assembly check with no entry): the killed member's two Supercharges; the Iron
        // Boot Flask (58501) on the character is the row's S_AURA.
        switch(entry) {
            case 32857:setInstanceCriteria(10089,10418,phase>=3);break;
            case 32867:setInstanceCriteria(10419,10420,phase>=3);break;
            case 32927:setInstanceCriteria(10088,10421,phase>=3);break;
            default:break;
        }
    }
    void preUpdate(uint32_t) override {stunnedCriteria();}
    LocalRealmNpc* member(uint8_t i){return instanceCreature(uld::kDataSteelbreaker+i);}
    uint8_t countAlive(){uint8_t n=0;for(uint8_t i=0;i<3;++i)if(auto* m=member(i);m&&!m->dead)++n;return n;}
    bool anyOtherEngaged(){for(uint8_t i=0;i<3;++i)if(auto* m=member(i);m&&m!=&me()&&!m->dead&&creatureEngaged(*m))return true;return false;}
    bool encounterComplete(){for(uint8_t i=0;i<3;++i)if(!member(i))return false;return countAlive()==0;}
    bool lootAllowed() override {return phase>=3;}
    virtual void updatePhase()=0;
    virtual uint8_t sayDeath() const=0;
    virtual uint8_t sayDefeated() const=0;
    virtual uint8_t sayBerserk() const=0;
    void resetMember() {
        phase=0;events.reset();
        if(!anyOtherEngaged()) {
            for(uint8_t i=0;i<3;++i)if(auto* m=member(i);m&&m->dead)m->respawnTimer=0.f; // RespawnAssemblyOfIron
            setBossState(uld::kBossAssembly,kLocalBossNotStarted);
        }
    }
    void justReachedHome() override {removeAllAuras();}
    void engageMember(uint64_t who) {
        interruptNonMeleeSpells();
        setInCombatWithZone();
        events.schedule(kEventEnrage,15*60*1000);
        updatePhase();
        for(uint8_t i=0;i<3;++i)if(auto* m=member(i);m&&m!=&me()&&!m->dead&&!creatureEngaged(*m))attackStart(*m,who);
    }
    void justDied(uint64_t) override {
        stunnedCriteria();
        if(encounterComplete()) {
            setBossState(uld::kBossAssembly,kLocalBossDone);
            doCastSelf(kCredit,true);
            talk(sayDefeated());
            return;
        }
        for(uint8_t i=0;i<3;++i)if(auto* m=member(i);m&&m!=&me()&&!m->dead)m->health=m->maxHealth; // RestoreAssemblyHealth
        doCastSelf(kSupercharge,true);
        for(uint8_t i=0;i<3;++i)if(auto* m=member(i);m&&m!=&me()&&!m->dead)doActionOf(*m,kActionSupercharge);
        talk(sayDeath());
    }
    void berserk(){talk(sayBerserk());doCastSelf(kBerserk,true);}
};

// port 32867 boss_steelbreaker Northrend/Ulduar/Ulduar/boss_assembly_of_iron.cpp
/// 4.1544 boss_steelbreaker. Engaged: IN_PROGRESS, High Voltage (61890) on himself, a random member's aggro line; phase 1
/// Fusion Punch at his victim at 15 s (15-20 s). A character's death in phase 3: Electrical Charge (61902) on himself; slay
/// line. ACTION_ADD_CHARGE (spell_assembly_meltdown): Electrical Charge.
/// Deviations: Static Disruption (61911, phase 2 at 20 s) is refused by the generator - phase 2 runs no event of his.
/// 4.1900 Overwhelming Power (64637 / 61888, refused) is carried in phase 3: at 8 s (RAID_MODE 61 s / 36 s) his power line and
/// the aura on his victim for its duration (60 s, 25 player 35 s); at its end Meltdown (61889): 29250-30750 nature at the
/// characters within 15 yd of the holder and the holder's instakill, and his Electrical Charge (spell_assembly_meltdown).
/// The aura's +200 % damage done is not applied to the character.
struct PortSteelbreaker : PortAssemblyMember {
    enum : uint32_t { kHighVoltage=61890, kFusionPunch=61903, kElectricalCharge=61902 };
    enum : uint32_t { kEventFusionPunch=1, kEventOverwhelmingPower=2 };
    enum : uint8_t { kSayAggro=0, kSaySlay=1, kSayPower=2, kSayDeath=3, kSayDefeated=4, kSayBerserk=5 };
    uint64_t powerTarget=0;uint32_t powerMs=0;
    using PortAssemblyMember::PortAssemblyMember;
    void meltdownTick(uint32_t diff) {
        if(!powerMs)return;
        auto* t=playerUnit(powerTarget);
        if(!t||t->dead){powerMs=0;powerTarget=0;return;}
        if(powerMs>diff){powerMs-=diff;return;}
        powerMs=0;powerTarget=0;
        const float x=t->x,y=t->y,z=t->z;
        for(auto* p:players())if(p&&p!=t&&!p->dead&&p->mapId==self->mapId&&p->instanceId==self->instanceId&&distance2(p->x,p->y,p->z,x,y,z)<=225.f)
            g.npcAuraDamage(*self,*p,61889,8,urand(29250,30750),players(),false);
        // P20 Meltdown's EFFECT_1 INSTAKILL at its caster - the holder, whom Overwhelming Power's trigger makes cast it: its
        // SMSG_SPELLINSTAKILLLOG (holder, holder, 61889), then the kill.
        if(!t->dead&&t->health&&g.instakillLog(*t,t->guid,61889u,*t))
            g.npcAuraDamage(*self,*t,61889,8,uint32_t(std::min<uint64_t>(uint64_t(t->health)+t->maxHealth+1u,4000000000ull)),players(),false,false); /* Solo-Balance: a kill or a share of health, never scaled */ // its instakill
        doCastSelf(kElectricalCharge,true); // spell_assembly_meltdown: ACTION_ADD_CHARGE
    }
    uint8_t sayDeath() const override {return kSayDeath;}
    uint8_t sayDefeated() const override {return kSayDefeated;}
    uint8_t sayBerserk() const override {return kSayBerserk;}
    void reset() override {resetMember();powerMs=0;powerTarget=0;}
    void updatePhase() override {
        if(phase>=3)return;
        if(++phase==1)events.reschedule(kEventFusionPunch,15000);
        else if(phase==3)events.reschedule(kEventOverwhelmingPower,8000); // 4.1900 EVENT_OVERWHELMING_POWER
    }
    void justEngagedWith(uint64_t who) override {
        setBossState(uld::kBossAssembly,kLocalBossInProgress);
        setInCombatWithZone();
        doCastSelf(kHighVoltage,true);
        events.schedule(kEventEnrage,15*60*1000);
        updatePhase();
        if(auto* m=member(uint8_t(urand(0,2))))talkBy(*m,0); // SAY_*_AGGRO is group 0 of all three
        for(uint8_t i=0;i<3;++i)if(auto* m=member(i);m&&m!=&me()&&!m->dead&&!creatureEngaged(*m))attackStart(*m,who);
    }
    void killedUnit(uint64_t who) override {
        if(!playerUnit(who))return;
        if(phase==3)doCastSelf(kElectricalCharge,true);
        talk(kSaySlay);
    }
    void doAction(int32_t param) override {
        if(param==kActionAddCharge)doCastSelf(kElectricalCharge,true);
        else if(param==kActionSupercharge)updatePhase();
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        meltdownTick(diff);
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case kEventFusionPunch: doCastVictim(kFusionPunch); events.repeat(urand(15000,20000)); break;
            case kEventOverwhelmingPower:
                talk(kSayPower);
                if(victim()){powerTarget=victim();powerMs=raidMode<uint32_t>(60000,35000,60000,35000);} // 64637 / 61888's duration
                events.repeat(raidMode<uint32_t>(61000,36000,61000,36000)); // RAID_MODE(61s, 36s)
                break;
            case kEventEnrage: berserk(); break;
            default: break;
        }
        doMeleeAttackIfReady();
    }
};

// port 32927 boss_runemaster_molgeim Northrend/Ulduar/Ulduar/boss_assembly_of_iron.cpp
/// 4.1544 boss_runemaster_molgeim. Reset: his summons despawn; 8 s later, out of combat, the Rune of Power channel on himself
/// (CastRunesEvent: 61975, refused - see below). Phase 2: Rune of Death (62269) at a random character at 35 s (30-40 s) with its line. Slay line.
/// Deviations: Shield of Runes (62274, phase 1 at 20 s; its absorb's removal casting 62277), Rune of Power (61973, phase 1 at
/// 30 s) and Rune of Summoning (62273, phase 3 at 20-30 s, with its line: its rune 33051 summons the Lightning Elementals
/// 32958 through spell_assembly_rune_of_summoning_aura) are refused by the generator and not run - npc_assembly_lightning
/// has nothing to summon it and is not ported. The out-of-combat Rune of Power channel (61975) is refused too: the timer
/// runs without its cast.
struct PortMolgeim : PortAssemblyMember {
    enum : uint32_t { kRuneOfDeath=62269 };
    enum : uint32_t { kEventRuneOfDeath=13 };
    enum : uint8_t { kSaySlay=1, kSayRuneDeath=2, kSayDeath=4, kSayDefeated=5, kSayBerserk=6 };
    std::vector<uint64_t> summons;
    uint32_t runesTimer=0;
    using PortAssemblyMember::PortAssemblyMember;
    uint8_t sayDeath() const override {return kSayDeath;}
    uint8_t sayDefeated() const override {return kSayDefeated;}
    uint8_t sayBerserk() const override {return kSayBerserk;}
    void reset() override {
        for(const auto id:summons)if(auto* m=g.npc(id);m&&m->npcSummonType&&!m->npcUnsummoned)g.npcUnsummon(*m,players());
        summons.clear();
        resetMember();
        runesTimer=8000;
    }
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);}
    void updatePhase() override {
        if(phase>=3)return;
        if(++phase==2)events.reschedule(kEventRuneOfDeath,35000);
    }
    void justEngagedWith(uint64_t who) override {runesTimer=0;engageMember(who);}
    void killedUnit(uint64_t who) override {if(playerUnit(who))talk(kSaySlay);}
    void doAction(int32_t param) override {if(param==kActionSupercharge)updatePhase();}
    void updateAI(uint32_t diff) override {
        if(runesTimer) { // CastRunesEvent
            if(runesTimer<=diff)runesTimer=0; // !IsInCombat(): CastSpell(SPELL_RUNE_OF_POWER_OOC_CHANNEL 61975) refused
            else runesTimer-=diff;
        }
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case kEventRuneOfDeath:
                doCastRandomTarget(kRuneOfDeath,0,0.f,true,true);
                talk(kSayRuneDeath);
                events.repeat(urand(30000,40000));
                break;
            case kEventEnrage: berserk(); break;
            default: break;
        }
        doMeleeAttackIfReady();
    }
};

// port 32857 boss_stormcaller_brundir Northrend/Ulduar/Ulduar/boss_assembly_of_iron.cpp
/// 4.1544 boss_stormcaller_brundir. Out of combat (aggressive): every 10 s he walks to a point 10 yd from Steelbreaker's spot
/// (1587.18, 121.02) and channels Lightning Channel (61942) there. Phase 1: Chain Lightning (61879) at a random character at
/// 9-17 s (9-17 s); phase 2: Lightning Whirl (61915) with his line at 20-40 s (10-25 s); phase 3: Stormshield (64187) and
/// Lightning Tendrils at 15-16 s (35 s, every other event 18 s later): his flight line, no regeneration, passive and out of
/// attack, Lightning Tendrils (61887, 61883) on himself; every 6 s he flies at a random character; after 16 s he lands
/// (1 s), aggressive again, the tendrils gone, the threat reset, attacking his old victim. Death: down to the floor (z
/// 427.5). Slay line one time in three. A Chain Lightning or Lightning Whirl hit clears the "Can't Do That While Stunned"
/// data.
/// Deviations: Overload (61869, phase 1 at 25-40 s, its emote and the invincibility while channelling) is refused by the
/// generator and not run. The flight's hover / gravity flags are not sent (he moves on the ground positions).
struct PortBrundir : PortAssemblyMember {
    enum : uint32_t { kChainLightning=61879, kLightningWhirl=61915, kLightningWhirlTrigg=61916, kLightningTendrils=61887,
                      kLightningTendrils2=61883, kStormshield=64187, kChannelPre=61942 };
    enum : uint32_t { kEventChainLightning=21, kEventLightningWhirl=23, kEventLightningTendrils=24, kEventLightningLand=25,
                      kEventLandLand=26, kEventLightningFlight=27 };
    enum : uint8_t { kSaySlay=1, kSaySpecial=2, kSayFlight=3, kSayDeath=4, kSayDefeated=5, kSayBerserk=6 };
    static constexpr uint32_t kPointChannelSteelbreaker=1;
    uint64_t flyTarget=0;
    uint32_t channelTimer=0;
    bool stunnedAchievement=true;
    using PortAssemblyMember::PortAssemblyMember;
    uint8_t sayDeath() const override {return kSayDeath;}
    uint8_t sayDefeated() const override {return kSayDefeated;}
    uint8_t sayBerserk() const override {return kSayBerserk;}
    void reset() override {
        invincible=false;channelTimer=0;flyTarget=0;stunnedAchievement=true;if(me().instanceId)stunnedFailed()[me().instanceId]=false;
        setReactState(2);
        resetMember();
    }
    void updatePhase() override {
        if(phase>=3)return;
        switch(++phase) {
            case 1: events.reschedule(kEventChainLightning,urand(9000,17000)); break;
            case 2: events.reschedule(kEventLightningWhirl,urand(20000,40000)); break;
            case 3: doCastSelf(kStormshield,true); events.reschedule(kEventLightningTendrils,urand(15000,16000)); break;
        }
    }
    void justEngagedWith(uint64_t who) override {engageMember(who);}
    void justDied(uint64_t killer) override {nearTeleportTo(me().x,me().y,427.5f,me().orientation);PortAssemblyMember::justDied(killer);}
    void killedUnit(uint64_t who) override {if(!playerUnit(who)||urand(0,2))return;talk(kSaySlay);}
    void doAction(int32_t param) override {if(param==kActionSupercharge)updatePhase();}
    void spellHitTarget(uint64_t,uint32_t spell) override {
        if(spell==kChainLightning||spell==kLightningWhirlTrigg){stunnedAchievement=false;if(me().instanceId)stunnedFailed()[me().instanceId]=true;}
    }
    uint32_t getData(uint32_t param) override {return param==22?uint32_t(stunnedAchievement):PortAssemblyMember::getData(param);}
    void movementInform(uint32_t type,uint32_t point) override {if(type==kLocalMotionPoint&&point==kPointChannelSteelbreaker)doCastSelf(kChannelPre,true);}
    void updateAI(uint32_t diff) override {
        if(!engaged()&&me().npcReactState==2) {
            channelTimer+=diff;
            if(channelTimer>=10000) {
                channelTimer=0;
                const float o=float(urand(0,5))*float(M_PI)/3.f;
                interruptNonMeleeSpells();
                movePoint(kPointChannelSteelbreaker,1587.18f+10.f*std::cos(o),121.02f+10.f*std::sin(o),427.3f);
            }
        }
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case kEventChainLightning:
                if(const uint64_t t=selectTarget(Select::Random,0))castSpell(t,kChainLightning);
                events.repeat(urand(9000,17000));
                break;
            case kEventLightningWhirl:
                talk(kSaySpecial);
                doCastSelf(kLightningWhirl,true);
                events.repeat(urand(10000,25000));
                break;
            case kEventLightningTendrils:
                events.repeat(35000);
                events.delayEvents(18000);
                talk(kSayFlight);
                flyTarget=victim();
                stopMoving();
                setReactState(0); // REACT_PASSIVE (AttackStop, still in combat)
                doCastSelf(kLightningTendrils,true);
                doCastSelf(kLightningTendrils2,true);
                events.schedule(kEventLightningLand,16000);
                events.schedule(kEventLightningFlight,1000);
                break;
            case kEventLightningLand:
                movePoint(0,me().x,me().y,me().z);
                events.schedule(kEventLandLand,1000);
                break;
            case kEventLandLand:
                setReactState(2);
                removeAurasDueToSpell(kLightningTendrils);
                removeAurasDueToSpell(kLightningTendrils2);
                resetAllThreat();
                if(flyTarget&&(playerUnit(flyTarget)||creatureUnit(flyTarget)))attackStart(me(),flyTarget);
                flyTarget=0;
                events.cancel(kEventLightningFlight);
                break;
            case kEventEnrage: berserk(); break;
            case kEventLightningFlight: {
                float x,y,z;
                if(const uint64_t t=selectTarget(Select::Random,0,0.f,true);t&&unitPosition(t,x,y,z))movePoint(0,x,y,z);
                events.schedule(kEventLightningFlight,6000);
                break;
            }
            default: break;
        }
        if(me().npcReactState==2)doMeleeAttackIfReady();
    }
};

// ---------------------------------------------------------------- 4.1544 Ulduar: XT-002 Deconstructor

// port 33293 boss_xt002 Northrend/Ulduar/Ulduar/boss_xt002.cpp
/// 4.1544 boss_xt002 (BossAI, BOSS_XT002). Reset: Stand (37752), selectable, phase 1, aggressive. Evade: his summons
/// despawn. Engaged: his line; Enrage (26662) with the berserk line after 10 minutes; the phase check every 1 s - below 75 %
/// (then 50 %, 25 %) the heart is exposed: phase 2, passive, his line, 6 s later Submerge (37751), not selectable, the heart
/// emote and the heart's start, its disposal 30 s later (his line, the closed emote, 1 s later aggressive and phase 1 again
/// with the phase check; Stand and Cooldown Creature Special 2 (64404), selectable, the heart back in its seat or despawned
/// when dead). The heart summoned at the pull (TEMPSUMMON_MANUAL_DESPAWN) unless the instance holds one. The heart killed:
/// full health, Heartbreak (65737) on himself and hard mode - the heart disposed without the closed emote, at once
/// aggressive, no phase checks any more. Health the exposed heart takes moves to him (never below 1, not in hard mode).
/// A Scrapbot that reaches him: its emote and the Nerf Engineering data. Slay line at a character; death line.
/// 4.1899 Searing Light, Gravity Bomb and Tympanic Tantrum (refused by the generator) are carried. Searing Light at
/// Is25ManRaid() ? 9 : 11 s (rescheduled 25 s), then every Is25ManRaid() ? 16 : 20 s, at a random character other than his
/// victim (spell_xt002_searing_light_gravity_bomb): for 9 s, every second, 63023 / 65120's 2250 / 3000 fire at the characters
/// within 8 yd of it. Gravity Bomb at Is25ManRaid() ? 18 : 21 s (rescheduled Is25ManRaid() ? 33 : 15 s), then every
/// Is25ManRaid() ? 16 : 20 s, the same way: after 9 s its carrier takes 63024 / 64234's 12000 / 15000 shadow and the others
/// within 12 yd 63025 / 64233's 11700 / 14625 (a blow that kills sets DATA_GRAVITY_BOMB_CASUALTY); no pull. In hard mode
/// (Heartbreak) the end of a Searing Light summons a Life Spark 34004 and of a Gravity Bomb a Void Zone 34001 at its
/// carrier (spell_xt002_*_aura OnRemove); the Void Zone's Consumption 64208 (900 shadow within 5 yd) comes 2.5 s later
/// (npc_xt_void_zone). Tympanic Tantrum at 60 s (rescheduled 25 s, cancelled when the heart is exposed), then every minute:
/// his line and emote, Searing Light and Gravity Bomb delayed 10 s, and for 8 s he stands while every character takes 10 %
/// of its maximum health every second (spell_xt002_tympanic_tantrum, 62775); its slow is not carried.
/// Deviations: the heart is not boarded in his vehicle seats (no seat runtime for a ported boss; Ride Vehicle
/// 63313 / 63852 are refused): it is summoned at him and follows his position. The waypoint emotes of his idle walk and the
/// timed Must Deconstruct Faster achievement are not carried. The hard mode loot mode is not modelled.
struct PortXt002 : LocalBossAI {
    enum : uint32_t { kHeartbreak=65737, kStand=37752, kSubmerge=37751, kEnrage=26662, kCooldownSpecial2=64404, kHeart=33329 };
    enum : uint32_t { kEventEnrage=7, kEventPhaseCheck=2, kEventSubmerge=5, kEventDisposeHeart=6, kEventEnterHardMode=8,
                      kEventResumeAttack=9, kEventSearingLight=3, kEventGravityBomb=4, kEventTympanicTantrum=1 };
    static constexpr uint8_t kGroupSearingGravity=1;
    static constexpr uint32_t kLifeSpark=34004,kVoidZone=34001;
    struct Mark { uint64_t player; uint32_t leftMs,tickMs; bool bomb; };
    struct Zone { uint64_t guid; uint32_t ms; };
    std::vector<Mark> marks; std::vector<Zone> zones; uint32_t tantrumMs=0,tantrumTickMs=0;
    enum : uint8_t { kPhase1=1, kPhaseHeart=2 };
    enum : int32_t { kActionEnterHardMode=0, kActionStartPhaseHeart=1, kActionDisposeHeart=2, kActionScrapbotBoarded=10,
                     kActionSummonLine=11 };
    enum : uint32_t { kDataTransferedHealth=0, kDataHardMode=1, kDataHealthRecovered=2, kDataGravityBombCasualty=3 };
    enum : uint8_t { kSayAggro=0, kSayHeartOpened=1, kSayHeartClosed=2, kSaySlay=4, kSayBerserk=5, kSayDeath=6, kSaySummon=7,
                     kEmoteHeartOpened=8, kEmoteHeartClosed=9, kSayTympanicTantrum=3, kEmoteTympanicTantrum=10, kEmoteScrapbot=11 };
    bool healthRecovered=false,gravityBombCasualty=false,hardMode=false;
    uint8_t exposeHeartPercent=75;
    using LocalBossAI::LocalBossAI;
    /// 4.1637 AddLootMode(LOOT_MODE_HARD_MODE_1) at Heartbreak.
    uint32_t lootMode() override {return hardMode?3u:1u;}
    void initialize(){healthRecovered=false;gravityBombCasualty=false;hardMode=false;exposeHeartPercent=75;marks.clear();zones.clear();tantrumMs=0;}
    void changeNextExpose(){exposeHeartPercent=exposeHeartPercent==75?50:exposeHeartPercent==50?25:0;}
    void reset() override {
        LocalBossAI::reset();
        doCastSelf(kStand);
        setUnitFlag(kLocalUnitFlagNotSelectable,false);
        events.setPhase(kPhase1);
        setReactState(2);
        initialize();
    }
    void enterEvadeMode() override {despawnSummons();LocalBossAI::enterEvadeMode();}
    void justEngagedWith(uint64_t who) override {
        talk(kSayAggro);
        LocalBossAI::justEngagedWith(who);
        startTimedAchievement(21027); // 4.1895 DoStartTimedAchievement(EVENT, ACHIEV_MUST_DECONSTRUCT_FASTER)
        events.schedule(kEventSearingLight,is25ManRaid()?9000:11000,kGroupSearingGravity,kPhase1); // 4.1899
        events.schedule(kEventGravityBomb,is25ManRaid()?18000:21000,kGroupSearingGravity,kPhase1);
        events.schedule(kEventEnrage,10*60*1000);
        events.schedule(kEventTympanicTantrum,60000,0,kPhase1);
        events.schedule(kEventPhaseCheck,1000,0,kPhase1);
        if(!instanceCreature(uld::kDataXt002Heart))summon(kHeart,me().x,me().y,me().z,me().orientation,kLocalSummonManual,0); // HandleSpellClick: seat 0
    }
    void doAction(int32_t action) override {
        if(action==kActionEnterHardMode)events.schedule(kEventEnterHardMode,1);
        else if(action==kActionScrapbotBoarded){talk(kEmoteScrapbot);healthRecovered=true;} // PassengerBoarded(XS-013 Scrapbot)
        else if(action==kActionSummonLine)talk(kSaySummon); // npc_xt_toy_pile: xt002->AI()->Talk(SAY_SUMMON)
    }
    void killedUnit(uint64_t who) override {if(playerUnit(who))talk(kSaySlay);}
    void justDied(uint64_t killer) override {talk(kSayDeath);LocalBossAI::justDied(killer);setUnitFlag(kLocalUnitFlagNotSelectable,false);}
    void exposeHeart() {
        events.setPhase(kPhaseHeart);
        setReactState(0);
        talk(kSayHeartOpened);
        events.cancel(kEventTympanicTantrum);tantrumMs=0;
        events.schedule(kEventSubmerge,6000,0,kPhaseHeart);
        changeNextExpose();
    }
    void rescheduleEvents() {
        events.setPhase(kPhase1);
        events.schedule(kEventSearingLight,25000,kGroupSearingGravity,kPhase1); // 4.1899
        events.schedule(kEventGravityBomb,is25ManRaid()?33000:15000,kGroupSearingGravity,kPhase1);
        events.schedule(kEventTympanicTantrum,25000,0,kPhase1);
        if(!hardMode)events.schedule(kEventPhaseCheck,1000,0,kPhase1);
    }
    void disposeHeart(bool isHardMode=false) {
        talk(kSayHeartClosed);
        if(isHardMode){setReactState(2);rescheduleEvents();}
        else {talk(kEmoteHeartClosed);events.schedule(kEventResumeAttack,1000,0,kPhaseHeart);}
        doCastSelf(kStand);
        doCastSelf(kCooldownSpecial2);
        setUnitFlag(kLocalUnitFlagNotSelectable,false);
        if(auto* heart=instanceCreature(uld::kDataXt002Heart)) {
            if(!heart->dead)doActionOf(*heart,kActionDisposeHeart);
            else despawnOrUnsummon(*heart);
        }
    }
    uint32_t getData(uint32_t type) override {
        switch(type) {
            case kDataHardMode: return hardMode?1:0;
            case kDataHealthRecovered: return healthRecovered?1:0;
            case kDataGravityBombCasualty: return gravityBombCasualty?1:0;
            default: return 0;
        }
    }
    void setData(uint32_t type,uint32_t data) override {
        if(type==kDataTransferedHealth&&!hardMode&&me().health) {
            const uint32_t transfer=std::min<uint32_t>(data,uint32_t(me().health-1));
            me().health-=transfer;
        } else if(type==kDataGravityBombCasualty)gravityBombCasualty=data>0;
    }
    std::vector<LocalRealmPlayer*> raid() {
        std::vector<LocalRealmPlayer*> out;
        const auto& m=me();
        for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==m.mapId&&p->instanceId==m.instanceId)out.push_back(p);
        return out;
    }
    void hit(LocalRealmPlayer& p,uint32_t spell,uint32_t school,uint32_t amount,bool bomb=false) {
        if(bomb&&amount>=p.health)gravityBombCasualty=true; // DATA_GRAVITY_BOMB_CASUALTY
        g.npcAuraDamage(me(),p,spell,school,amount,players(),false);
    }
    /// spell_xt002_searing_light_gravity_bomb: a random character, not his victim.
    void markRandom(bool bomb) {
        std::vector<LocalRealmPlayer*> pick;
        for(auto* p:raid())if(p->guid!=victim())pick.push_back(p);
        if(!pick.empty())marks.push_back({pick[urand(0,uint32_t(pick.size()-1))]->guid,9000,1000,bomb});
    }
    void carried(uint32_t diff) {
        const bool h25=is25ManRaid();
        for(auto& mk:marks) {
            auto* p=playerUnit(mk.player);
            if(!p){mk.leftMs=0;continue;}
            if(!mk.bomb&&!p->dead) {
                if(mk.tickMs>diff)mk.tickMs-=diff;
                else{mk.tickMs=1000;for(auto* o:raid())if(distance2(o->x,o->y,o->z,p->x,p->y,p->z)<=64.f)hit(*o,h25?65120:63023,4,h25?3000:2250);}
            }
            if(mk.leftMs>diff&&!p->dead){mk.leftMs-=diff;continue;}
            mk.leftMs=0;
            if(mk.bomb&&!p->dead) {
                for(auto* o:raid())if(o!=p&&distance2(o->x,o->y,o->z,p->x,p->y,p->z)<=144.f)hit(*o,h25?64233:63025,32,h25?14625:11700,true);
                hit(*p,h25?64234:63024,32,h25?15000:12000,true);
            }
            if(hardMode) { // OnRemove: xt002->HasAura(Heartbreak)
                if(auto* s=summon(mk.bomb?kVoidZone:kLifeSpark,p->x,p->y,p->z,0.f,mk.bomb?kLocalSummonTimed:kLocalSummonManual,mk.bomb?180000:0))
                    if(mk.bomb)zones.push_back({s->guid,2500});
            }
        }
        std::erase_if(marks,[](const Mark& mk){return !mk.leftMs;});
        for(auto& z:zones) {
            if(z.ms>diff){z.ms-=diff;continue;}
            z.ms=0;
            if(auto* v=g.npc(z.guid))for(auto* o:raid())if(distance2(o->x,o->y,o->z,v->x,v->y,v->z)<=25.f)hit(*o,64208,32,900);
        }
        std::erase_if(zones,[](const Zone& z){return !z.ms;});
        if(tantrumMs) {
            tantrumMs=tantrumMs>diff?tantrumMs-diff:0;
            if(tantrumTickMs>diff)tantrumTickMs-=diff;
            else{tantrumTickMs=1000;for(auto* o:raid())hit(*o,62775,1,uint32_t(uint64_t(o->maxHealth)/10u));}
            if(!tantrumMs)holdChase(false);
        }
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        carried(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case kEventSearingLight:markRandom(false);events.repeat(is25ManRaid()?16000:20000);break;
                case kEventGravityBomb:markRandom(true);events.repeat(is25ManRaid()?16000:20000);break;
                case kEventTympanicTantrum:
                    talk(kSayTympanicTantrum);talk(kEmoteTympanicTantrum);
                    events.delayEvents(10000,kGroupSearingGravity);
                    tantrumMs=8000;tantrumTickMs=1000;holdChase(true);stopMoving();
                    events.repeat(60000);
                    break;
                case kEventPhaseCheck: if(healthBelowPct(exposeHeartPercent))exposeHeart(); events.repeat(1000); break;
                case kEventSubmerge:
                    doCastSelf(kSubmerge);
                    setUnitFlag(kLocalUnitFlagNotSelectable,true);
                    talk(kEmoteHeartOpened);
                    if(auto* heart=instanceCreature(uld::kDataXt002Heart))doActionOf(*heart,kActionStartPhaseHeart);
                    events.schedule(kEventDisposeHeart,30000,0,kPhaseHeart);
                    break;
                case kEventDisposeHeart: disposeHeart(); break;
                case kEventEnrage: talk(kSayBerserk); doCastSelf(kEnrage); break;
                case kEventEnterHardMode:
                    me().health=me().maxHealth;
                    doCastSelf(kHeartbreak,true);
                    hardMode=true;
                    disposeHeart(hardMode);
                    break;
                case kEventResumeAttack: setReactState(2); rescheduleEvents(); break;
                default: break;
            }
            if(casting())return;
        }
        if(events.isInPhase(kPhase1)&&!tantrumMs)doMeleeAttackIfReady();
    }
};

// port 33329 npc_xt002_heart Northrend/Ulduar/Ulduar/boss_xt002.cpp
/// 4.1544 npc_xt002_heart (NullCreatureAI): no health regeneration. ACTION_START_PHASE_HEART: Full Heal (17683), Heart
/// Overload (62789) on itself, selectable. ACTION_DISPOSE_HEART: back in XT-002's hidden seat, not selectable. Death: XT-002
/// enters hard mode. spell_xt002_exposed_heart (the exposed seat's Exposed Heart 63849 proc): the damage it takes moves to
/// XT-002, and at most every 1.5 s Heart Overload Trigger (62791) - spell_xt002_heart_overload_periodic: Lightning Tether
/// (64799) and an Energy Orb at a random XT-Toy Pile within 250 yd. npc_xt_toy_pile's SpellHit of the orb: when XT-002 is
/// farther than 90 yd from the pile and the pile summoned no adds in 12 s - Recharge Boombot (62835), Recharge Pummeller
/// (62831) three times in ten, Recharge Scrapbot (62828) five to seven times, all from the pile; XT-002's summon line.
/// Deviations: the exposed seat (63313), Exposed Heart (63849) and Energy Orb (62790 / 62826) are refused by the generator, so
/// the port runs their effects itself: the damage transfer and the 1.5 s overload on the heart's own damage, and the toy
/// pile's summons cast from the pile at once (the pile, 33337, has no script of its own in the local rows - its cooldown is
/// kept here, per pile). Not boarded: the heart follows XT-002's position (see PortXt002).
struct PortXt002Heart : LocalCreatureAI {
    enum : uint32_t { kFullHeal=17683, kHeartOverload=62789, kHeartOverloadTrigger=62791, kLightningTether=64799,
                      kRechargeBoombot=62835, kRechargePummeller=62831, kRechargeScrapbot=62828, kToyPile=33337 };
    uint64_t nowMs=0,lastOrbMs=0;
    bool exposed=false;
    std::unordered_map<uint64_t,uint64_t> pileSummonMs;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(0);setCombatMovement(false);setUnitFlag(kLocalUnitFlagNotSelectable,true);exposed=false;}
    void moveInLineOfSight(uint64_t) override {}
    void enterEvadeMode() override {}
    void doAction(int32_t action) override {
        if(!instanceCreature(uld::kBossXt002))return;
        if(action==PortXt002::kActionStartPhaseHeart) {
            doCastSelf(kFullHeal);
            doCastSelf(kHeartOverload,true);
            setUnitFlag(kLocalUnitFlagNotSelectable,false);
            exposed=true;
        } else if(action==PortXt002::kActionDisposeHeart) {
            setUnitFlag(kLocalUnitFlagNotSelectable,true);
            exposed=false;
        }
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalCreatureAI::damageTaken(attacker,damage);
        if(!exposed||!damage)return;
        auto* xt=instanceCreature(uld::kBossXt002);
        if(!xt)return;
        setDataOn(*xt,PortXt002::kDataTransferedHealth,damage);
        if(lastOrbMs&&nowMs-lastOrbMs<1500)return;
        lastOrbMs=nowMs?nowMs:1;
        doCastSelf(kHeartOverloadTrigger,true);
        doCastSelf(kLightningTether,true);
        const auto piles=creaturesWithEntryInRange(kToyPile,250.f);
        if(piles.empty())return;
        auto* pile=piles[urand(0,uint32_t(piles.size()-1))];
        if(!pile||distance2(xt->x,xt->y,xt->z,pile->x,pile->y,pile->z)<=90.f*90.f)return;
        auto& last=pileSummonMs[pile->guid];
        if(last&&nowMs-last<12000)return;
        last=nowMs?nowMs:1;
        castSpellBy(*pile,pile->guid,kRechargeBoombot,true);
        if(urand(0,99)<30)castSpellBy(*pile,pile->guid,kRechargePummeller,true);
        for(uint32_t i=0,n=urand(5,7);i<n;++i)castSpellBy(*pile,pile->guid,kRechargeScrapbot,true);
        doActionOf(*xt,PortXt002::kActionSummonLine); // his own summon line (a vehicle talker is not carried)
    }
    void justDied(uint64_t) override {if(auto* xt=instanceCreature(uld::kBossXt002))doActionOf(*xt,PortXt002::kActionEnterHardMode);}
    void updateAI(uint32_t diff) override {
        nowMs+=diff;
        if(auto* xt=instanceCreature(uld::kBossXt002);xt&&!xt->dead)nearTeleportTo(xt->x,xt->y,xt->z,xt->orientation);
    }
};

/// The XT-002 adds' common Reset: passive, despawned unless XT-002 is IN_PROGRESS, otherwise in his summon list.
struct PortXt002Add : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    LocalRealmNpc* xt(){return instanceCreature(uld::kBossXt002);}
    bool joinXt() {
        setReactState(0);
        scheduler.cancelAll();
        if(bossState(uld::kBossXt002)!=kLocalBossInProgress){despawnOrUnsummon(me());return false;}
        if(auto* x=xt())if(auto* ai=g.bindAI(*x,players()))ai->justSummoned(me());
        return true;
    }
};

// port 33343 npc_scrapbot Northrend/Ulduar/Ulduar/boss_xt002.cpp
/// 4.1544 npc_scrapbot (the local row's npc_xt002_scrapbot). Reset: see PortXt002Add; 2 s later it follows XT-002; every 1 s
/// once within his melee reach it boards him and 1 s later he casts Scrap Repair (62832) at it, the scrapbot despawning 1 s
/// later. Deviation: its Ride Vehicle (47020) is refused - XT-002's port takes the boarding's emote and data directly.
struct PortXt002Scrapbot : PortXt002Add {
    enum : uint32_t { kScrapRepair=62832 };
    using PortXt002Add::PortXt002Add;
    void reset() override {
        if(!joinXt())return;
        scheduler.schedule(2000,[this](LocalTaskContext&){if(auto* x=xt())moveFollow(x->guid,0.f,0.f);})
                 .schedule(1000,[this](LocalTaskContext& c){
                     auto* x=xt();
                     if(!x){despawnOrUnsummon(me());return;}
                     if(!withinMeleeRange(x->guid)){c.repeat();return;}
                     doActionOf(*x,PortXt002::kActionScrapbotBoarded);
                     scheduler.schedule(1000,[this](LocalTaskContext&){
                         if(auto* x2=xt())castSpellBy(*x2,me().guid,kScrapRepair,true);
                         me().npcDespawnPending=true;me().npcDespawnDelayMs=1000;me().npcDespawnRespawnSeconds=0;});
                 });
    }
    void updateAI(uint32_t diff) override {scheduler.update(diff);}
};

// port 33344 npc_pummeller Northrend/Ulduar/Ulduar/boss_xt002.cpp
/// 4.1544 npc_pummeller (the local row's npc_xt002_pummeller). Reset: see PortXt002Add; 1 s later aggressive and in the
/// zone's combat; Trample (5568) at 17 s (11 s), Arcing Smash (8374) at 19 s (8 s), Uppercut (10966) at its victim at 19 s
/// (14 s).
struct PortXt002Pummeller : PortXt002Add {
    enum : uint32_t { kTrample=5568, kArcingSmash=8374, kUppercut=10966 };
    using PortXt002Add::PortXt002Add;
    void reset() override {
        if(!joinXt())return;
        scheduler.schedule(1000,[this](LocalTaskContext&){setReactState(2);doZoneInCombat();})
                 .schedule(17000,[this](LocalTaskContext& c){doCastSelf(kTrample);c.repeat(11000);})
                 .schedule(19000,[this](LocalTaskContext& c){doCastSelf(kArcingSmash);c.repeat(8000);})
                 .schedule(19000,[this](LocalTaskContext& c){doCastVictim(kUppercut);c.repeat(14000);});
    }
    void updateAI(uint32_t diff) override {
        scheduler.update(diff);
        if(!updateVictim())return;
        doMeleeAttackIfReady();
    }
};

// port 33346 npc_boombot Northrend/Ulduar/Ulduar/boss_xt002.cpp
/// 4.1544 npc_boombot (the local row's npc_xt002_boombot). Reset: see PortXt002Add; 4 s later it follows XT-002 and every
/// 1 s checks his melee reach. Deviations: 321-Boombot (65032, the aura of the Nerf Scrapbots credit) and Boom (62834, its
/// blast at XT-002 and at half health) are refused by the generator - the boombot follows him and does nothing more; its
/// 15000-18000 damage fields are not set.
struct PortXt002Boombot : PortXt002Add {
    using PortXt002Add::PortXt002Add;
    void reset() override {
        if(!joinXt())return;
        scheduler.schedule(4000,[this](LocalTaskContext&){if(auto* x=xt())moveFollow(x->guid,0.f,0.f);})
                 .schedule(1000,[this](LocalTaskContext& c){
                     auto* x=xt();
                     if(!x){despawnOrUnsummon(me());return;}
                     if(!withinMeleeRange(x->guid))c.repeat(); // in reach: DoCastAOE(SPELL_BOOM), refused
                 });
    }
    void updateAI(uint32_t diff) override {scheduler.update(diff);}
};

// port 34004 npc_life_spark Northrend/Ulduar/Ulduar/boss_xt002.cpp
/// 4.1544 npc_life_spark (the local row's npc_xt002_life_spark). Reset: Arcane Power State (49411). Engaged: Shock (64230)
/// at its victim at 12 s (12 s). Deviation: Static Charged (64227) is refused. 4.1899 the end of a hard-mode Searing Light
/// (carried by PortXt002) summons it, besides its own spawns.
struct PortXt002LifeSpark : LocalCreatureAI {
    enum : uint32_t { kArcanePowerState=49411, kShock=64230 };
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {doCastSelf(kArcanePowerState);scheduler.cancelAll();}
    void justEngagedWith(uint64_t) override {scheduler.schedule(12000,[this](LocalTaskContext& c){doCastVictim(kShock);c.repeat();});}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        if(casting())return;
        scheduler.update(diff);
        doMeleeAttackIfReady();
    }
};

// ---------------------------------------------------------------- 4.1544 Ulduar: Razorscale

/// boss_razorscale.cpp's actions, phases and positions.
struct RazorscaleData {
    enum : int32_t { kActionStartFight=1, kActionGroundPhase=2, kActionStartPermaGround=3, kActionBuildHarpoon1=4,
                     kActionDestroyHarpoons=8, kActionStopControllers=9, kActionEngineerDead=10, kActionFireStateReset=11,
                     kActionFireStateRepair=12,
                     // the port's own: a harpoon's hit (SpellHit SPELL_HARPOON_TRIGGER), Firebolt's hit on a fire
                     // state (its SpellHit), an engineer's death (SummonedCreatureDies)
                     kActionHarpoonHit=100, kActionFireboltHit=101, kActionEngineerDied=102 };
    static constexpr uint32_t kCommander=33210, kEngineer=33287, kDefender=33816, kTrapper=33259, kFireState=33282,
                              kSpawner=33245, kController=33233, kGuardian=33388, kWatcher=33453, kSentinel=33846;
    static constexpr uint32_t kBrokenHarpoon=194565, kHarpoon[4]={194519,194541,194542,194543};
    static constexpr float kBrokenHarpoonPos[4][4]={{571.9465f,-136.0118f,391.5171f,2.286379f},{589.9233f,-133.6223f,391.8968f,3.298687f},
                                                    {559.1199f,-140.5058f,391.1803f,4.049168f},{606.2297f,-136.7212f,391.1803f,5.131269f}};
    static constexpr float kHarpoonPos[4][4]={{571.9012f,-136.5541f,391.5171f,4.921829f},{589.9233f,-133.6223f,391.8968f,4.81711f},
                                              {559.1199f,-140.5058f,391.1803f,5.061456f},{606.2297f,-136.7212f,391.1803f,4.537859f}};
    static constexpr uint32_t kFireStateRepair=2, kFireStateMaxProgress=25;
};

// port 33186 boss_razorscale Northrend/Ulduar/Ulduar/boss_razorscale.cpp
/// 4.1544 boss_razorscale (BossAI, BOSS_RAZORSCALE). Reset: immune to characters, no combat movement. ACTION_START_FIGHT
/// (the Expedition Commander's gossip): attackable, she flies to (585.36, -173.56, 456.84) and puts the zone in combat
/// there. Engaged: the expedition starts, Berserk (47008) with its emote after 10 minutes; air phase: Fireball (63815) at a
/// random character within 200 yd at 3 s (3-4 s) and the minions at 1 s (48 s: two spawners at 5 s and 2-5 s apart, each a
/// Razorscale Spawner at a random point of the field for 15 s - npc_razorscale_spawner: Summon Mole Machine (62899) after
/// 1 s, after 6 s Trigger Summon Iron Vrykul (63798) one time in four, else one of the three Trigger Summon Iron Dwarves).
/// Two harpoon hits (62505): ground phase - the minions cancelled, she lands at (585.40, -173.54, 391.64), Stun Self (62794)
/// unless perma-grounded, the trappers and the commander told, 30 s later the stun gone and Wing Buffet 2 s after: Wing Buffet
/// (62666), the controllers stopped, Firebolt (62669) 2 s and back in the air 4 s later (passive, to (619.15, -238.08,
/// 475.18), the engineers start again; there aggressive with the air events, the flight counted for Quick Shave). Below 50 %
/// in the ground phase she stays down: aggressive, Stun Self gone, her emote, Wing Buffet, the chase 1 s later and the ground
/// events (Firebolt at 3 s). The third engineer's death tells the commander. Evade (not for the boundary while airborne): the
/// Dark Rune dwarves within 200 yd and her summons despawn. Melee only perma-grounded.
/// The expedition: Reset's SummonCreatureGroup(GROUP_EXPEDITION), (GROUP_FIRE_STATE_10) and on 25 players
/// (GROUP_FIRE_STATE_25) - the commander, engineers, defenders, trappers and fire states, her summons (2026_07_21_01 took their
/// creature rows; the archives carry the update since build_updated_source_archives.py); the port finds them within 200 yd.
/// Deviations: Devouring Flame (63236) and Fuse Armor (64821) are refused by the generator: the 9 s (6-12 s) flame
/// and the armor at 15 s (12 s) are not run. 4.1899 Flame Breath (63317 / 64021, refused) is carried at the ground phase's
/// breath event and every 21 s grounded: its emote, 2.5 s later its fire damage (13126-16876, 25 player 17501-22501) at the
/// characters and the Dark Rune Guardians in her 90-degree front cone within 50 yd (TARGET_UNIT_CONE_ENTRY and its
/// conditions); a guardian it kills is marked as spell_razorscale_flame_breath does (SetData(DATA_IRON_DWARF_ID, 1): Iron
/// Dwarf, Medium Rare). The harpoon shots (63658 / 63657 / 63659 /
/// 63524) are refused, so a used Harpoon Gun (razorscaleHarpoonUsed) has her cast Harpoon Trigger (62505) at herself and
/// counts the hit directly; the Razorscale Controllers (33233) are not spawned by the local rows. Firebolt's hit on the
/// Harpoon Fire States is handed to them (their SpellHit). 4.1900 npc_razorscale_spawner (33245) has its script since
/// 2026_07_21_01: its two casts are PortRazorscaleSpawner's. The music world state is not sent. P20 LAN272 the encounter frame:
/// ENGAGE at JustEngagedWith, DISENGAGE at EnterEvadeMode and JustDied (InstanceScript::SendEncounterUnit).
struct PortRazorscale : LocalBossAI, RazorscaleData {
    enum : uint32_t { kBerserk=47008, kFireball=63815, kStunSelf=62794, kWingBuffet=62666, kFirebolt=62669,
                      kSummonMoleMachine=62899, kSummonIronVrykul=63798, kHarpoonTrigger=62505 };
    static constexpr uint32_t kDwarfSummonSpells[3]={63968,63970,63969};
    enum : uint32_t { kEventBerserk=1, kEventFireballAir, kEventDevouringFlame, kEventSummonMinions, kEventSummonMinionsDelayed,
                      kEventFlameBreathGrounded, kEventWingBuffet, kEventResumeAir, kEventFlameBreath, kEventFirebolt,
                      kEventFuseArmor, kEventResumeChase };
    enum : uint8_t { kPhaseNone=0, kPhaseAir, kPhaseGround, kPhasePermaGround };
    enum : uint32_t { kPointFlight=1, kPointLand=2, kPointGround=3, kPointTakeoff=4, kPointFlight2=5 };
    enum : uint8_t { kEmotePermaGround=0, kEmoteBerserk=2 };
    uint8_t engineersAlive=3,harpoonHits=0;
    uint32_t flyCount=0;
    bool permaGround=false;
    using LocalBossAI::LocalBossAI;
    void initialize(){engineersAlive=3;harpoonHits=0;flyCount=0;permaGround=false;}
    static bool inCone(const LocalRealmNpc& m,float x,float y) {
        float a=std::atan2(y-m.y,x-m.x)-m.orientation;
        while(a>float(M_PI))a-=float(2*M_PI);
        while(a<-float(M_PI))a+=float(2*M_PI);
        return std::fabs(a)<=float(M_PI)/4.f;
    }
    void flameBreath() {
        if(g.content->creatureText(entry,1))talk(1); // EMOTE_BREATH
        scheduler.schedule(2500,[this](LocalTaskContext&){
            auto& m=me();if(m.dead)return;
            const uint32_t spell=raidMode<uint32_t>(63317u,64021u,63317u,64021u);
            const bool big=spell==64021u;
            for(auto* p:players())
                if(p&&!p->dead&&p->mapId==m.mapId&&p->instanceId==m.instanceId&&distance2(p->x,p->y,p->z,m.x,m.y,m.z)<=2500.f&&inCone(m,p->x,p->y))
                    g.npcAuraDamage(m,*p,spell,4,big?urand(17501,22501):urand(13126,16876),players(),false);
            for(auto* n:creaturesWithEntry(33388)) { // NPC_DARK_RUNE_GUARDIAN
                if(n->dead||distance2(n->x,n->y,n->z,m.x,m.y,m.z)>2500.f||!inCone(m,n->x,n->y))continue;
                const uint32_t amount=big?urand(17501,22501):urand(13126,16876);
                if(amount>=n->health)if(auto* ai=g.creatureAI(*n))ai->setData(29232924u,1); // DATA_IRON_DWARF_ID
                g.damageNpcByNpc(*n,m,amount,LocalMeleeOutcome::Hit,players(),spell,4,true,false);
            }
        });
    }
    /// summons.DoAction(action, EntryCheckPredicate(entry)) on the expedition (local spawns, see above).
    void expedition(uint32_t entry_,int32_t action){for(auto* m:creaturesWithEntryInRange(entry_,200.f))if(m&&!m->dead)doActionOf(*m,action);}
    void reset() override {
        LocalBossAI::reset();
        initialize();
        // SummonCreatureGroup(GROUP_EXPEDITION), (GROUP_FIRE_STATE_10), Is25ManRaid(): (GROUP_FIRE_STATE_25) - _Reset despawned
        // the previous ones (an engaged or dead Razorscale keeps hers)
        if(!me().dead&&!engaged()) {
            defenderCnt=trapperCnt=0;
            summonCreatureGroup(1);summonCreatureGroup(2);
            if(is25ManRaid())summonCreatureGroup(3);
        }
        events.setPhase(kPhaseNone);
        setUnitFlag(kLocalUnitFlagImmuneToPc,true);
        setCombatMovement(false);
    }
    void scheduleAirEvents() {
        events.setPhase(kPhaseAir);
        events.schedule(kEventFireballAir,3000,0,kPhaseAir);
        events.schedule(kEventSummonMinions,1000,0,kPhaseAir);
    }
    void scheduleGroundEvents() {
        events.setPhase(kPhasePermaGround);
        events.schedule(kEventFirebolt,3000,0,kPhasePermaGround);
        events.schedule(kEventFlameBreathGrounded,21000,0,kPhasePermaGround); // 4.1899 EVENT_FLAME_BREATH_GROUNDED
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        setUnitFlag(kLocalUnitFlagImmuneToPc,false);
        sendEncounterUnit(kEncounterFrameEngage,me()); // P20 LAN272
        scheduleAirEvents();
        for(const uint32_t e:{kCommander,kEngineer,kDefender,kTrapper})expedition(e,kActionStartFight);
        events.schedule(kEventBerserk,10*60*1000);
    }
    void doAction(int32_t action) override {
        switch(action) {
            case kActionStartFight:
                setUnitFlag(kLocalUnitFlagImmuneToPc,false);
                stopMoving();
                movePoint(kPointFlight,585.3610f,-173.5592f,456.8430f);
                break;
            case kActionGroundPhase:
                interruptNonMeleeSpells();
                events.setPhase(kPhaseGround);
                events.cancel(kEventSummonMinions);
                events.cancel(kEventSummonMinionsDelayed);
                harpoonHits=0;
                movePoint(kPointLand,585.4010f,-173.5430f,408.5080f);
                break;
            case kActionStartPermaGround:
                removeAurasDueToSpell(kStunSelf);
                talk(kEmotePermaGround);
                doCastSelf(kWingBuffet);
                events.schedule(kEventResumeChase,1000);
                scheduleGroundEvents();
                break;
            case kActionHarpoonHit: // SpellHit(SPELL_HARPOON_TRIGGER)
                if(++harpoonHits>=raidMode<uint32_t>(2,4))doAction(kActionGroundPhase); // 4.1707 RAID_MODE<uint32>(2, 4)
                break;
            case kActionEngineerDied: // SummonedCreatureDies(NPC_EXPEDITION_ENGINEER)
                if(engineersAlive&&--engineersAlive==0)expedition(kCommander,kActionEngineerDead);
                break;
            default: break;
        }
    }
    void movementInform(uint32_t type,uint32_t point) override {
        if(type!=kLocalMotionPoint)return;
        switch(point) {
            case kPointFlight: setFacing(1.526665f); doZoneInCombat(); break;
            case kPointLand: setFacing(1.570796f); movePoint(kPointGround,585.4010f,-173.5430f,391.6421f); break; // MoveLand
            case kPointGround:
                if(!permaGround) {
                    doCastSelf(kStunSelf,true);
                    expedition(kTrapper,kActionGroundPhase);
                    expedition(kCommander,kActionGroundPhase);
                    events.schedule(kEventFlameBreath,30000,0,kPhaseGround);
                }
                break;
            case kPointTakeoff: movePoint(kPointFlight2,619.1450f,-238.0780f,475.1800f); break;
            case kPointFlight2: setFacing(1.423917f); setReactState(2); scheduleAirEvents(); ++flyCount; break;
            default: break;
        }
    }
    /// SummonMinions and npc_razorscale_spawner's Reset (see the deviations).
    void summonMinions() {
        const float x=540.f+float(urand(0,1000))*0.1f,y=-230.f+float(urand(0,350))*0.1f;
        summon(kSpawner,x,y,391.517f,0.f,kLocalSummonTimed,15000); // 4.1900 its casts are PortRazorscaleSpawner's
    }
    /// JustSummoned: the defenders and trappers numbered (SetData(0, _defenderCnt++ / _trapperCnt++)).
    uint32_t defenderCnt=0,trapperCnt=0;
    void justSummoned(LocalRealmNpc& s) override {
        LocalBossAI::justSummoned(s);
        if(s.entry==kDefender)setDataOn(s,0,defenderCnt++);
        else if(s.entry==kTrapper)setDataOn(s,0,trapperCnt++);
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalBossAI::damageTaken(attacker,damage);
        if(!permaGround&&healthBelowPctDamaged(50,damage)&&events.isInPhase(kPhaseGround)) {
            permaGround=true;
            setReactState(2);
            doAction(kActionStartPermaGround);
        }
    }
    uint32_t getData(uint32_t id) override {return id==29192921u&&flyCount<=1?1:0;}
    // P20 LAN272 (the port has no boundary evade: EVADE_REASON_BOUNDARY's early return outside PHASE_PERMA_GROUND never applies)
    void justDied(uint64_t killer) override {LocalBossAI::justDied(killer);sendEncounterUnit(kEncounterFrameDisengage,me());}
    void enterEvadeMode() override {
        sendEncounterUnit(kEncounterFrameDisengage,me()); // P20 LAN272
        for(const uint32_t e:{kGuardian,kWatcher,kSentinel})for(auto* m:creaturesWithEntryInRange(e,200.f))if(m)despawnOrUnsummon(*m);
        despawnSummons();
        LocalBossAI::enterEvadeMode();
    }
    void updateAI(uint32_t diff) override {
        scheduler.update(diff); // the spawners' casts (BossAI holds the scheduler while casting)
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case kEventBerserk: talk(kEmoteBerserk); doCastSelf(kBerserk,true); break;
                case kEventFireballAir:
                    if(const uint64_t t=selectTarget(Select::Random,0,200.f,true))castSpell(t,kFireball);
                    events.repeat(urand(3000,4000));
                    break;
                case kEventSummonMinions: {
                    uint32_t delay=5;
                    const uint8_t count=raidMode<uint8_t>(2,uint8_t(urand(2,4))); // 4.1707 RAID_MODE<uint8>(2, urand(2, 4))
                    for(uint8_t i=0;i<count;++i){events.schedule(kEventSummonMinionsDelayed,delay*1000,0,kPhaseAir);delay+=urand(2,5);}
                    events.repeat(48000);
                    break;
                }
                case kEventSummonMinionsDelayed: summonMinions(); break;
                case kEventFlameBreathGrounded:flameBreath();events.repeat(21000);break;
                case kEventFlameBreath:
                    removeAurasDueToSpell(kStunSelf);
                    flameBreath(); // 4.1899 carried
                    events.schedule(kEventWingBuffet,2000,0,kPhaseGround);
                    break;
                case kEventWingBuffet:
                    doCastSelf(kWingBuffet);
                    expedition(kTrapper,kActionStopControllers);
                    expedition(kCommander,kActionStopControllers);
                    events.schedule(kEventFirebolt,2000,0,kPhaseGround);
                    events.schedule(kEventResumeAir,4000,0,kPhaseGround);
                    break;
                case kEventResumeAir:
                    events.setPhase(kPhaseAir);
                    setReactState(0);
                    movePoint(kPointFlight2,619.1450f,-238.0780f,475.1800f);
                    expedition(kEngineer,kActionStartFight);
                    break;
                case kEventFirebolt:
                    doCastSelf(kFirebolt);
                    expedition(kFireState,kActionFireboltHit); // Firebolt's hit on the fire states (their SpellHit)
                    break;
                case kEventResumeChase: setCombatMovement(true); moveChase(); break;
                default: break;
            }
            if(casting())return;
        }
        if(events.isInPhase(kPhasePermaGround))doMeleeAttackIfReady();
    }
};

// port 33210 npc_expedition_commander Northrend/Ulduar/Ulduar/boss_razorscale.cpp
/// 4.1544 npc_expedition_commander (the local row's npc_ulduar_expedition_commander). Reset: the gossip flag, the broken
/// harpoons (194565) at the first two harpoon points. A gossip choice while Razorscale is out of combat: his line, Razorscale
/// starts (ACTION_START_FIGHT), no gossip flag. Actions (only ACTION_ENGINEER_DEAD while a harpoon is being built): the fight
/// started; the ground phase - his line; the engineers dead - his line, events reset; a harpoon built at its point (the
/// Harpoon Gun of its index); Destroy Harpoons (at most every 10 s): the guns gone, the broken harpoons back; Stop
/// Controllers: every Razorscale Controller within 100 yd stops casting.
/// 4.1899 the 25-player harpoons: _is25 (Is25ManRaid()) - the broken harpoons at all four points, ACTION_BUILD_HARPOON_1-4 and
/// HarpoonEntry's 25-player order (GO_RAZOR_HARPOON_3, _1, _2, _4 at points 1-4; 10-player _1, _2 at points 1-2).
struct PortExpeditionCommander : LocalCreatureAI, RazorscaleData {
    enum : uint32_t { kEventDestroyHarpoons=17 };
    std::vector<uint64_t> harpoons;
    bool building=false,destroyCd=false,started=false;
    using LocalCreatureAI::LocalCreatureAI;
    void buildBrokenHarpoons(){for(uint8_t i=0,n=is25ManRaid()?4:2;i<n;++i)summonGameObject(kBrokenHarpoon,kBrokenHarpoonPos[i][0],kBrokenHarpoonPos[i][1],kBrokenHarpoonPos[i][2],kBrokenHarpoonPos[i][3],0);}
    /// 4.1899 HarpoonEntry: _is25 ? GO_RAZOR_HARPOON_3, _1, _2, _4 : _1, _2 (0 for points 3-4 in the 10-player mode).
    uint32_t harpoonEntry(uint8_t index) const {
        if(is25ManRaid()){static constexpr uint32_t k25[4]={194542,194519,194541,194543};return index<4?k25[index]:0;}
        return index==0?194519u:index==1?194541u:0u;
    }
    uint32_t npcFlagsNow(){return g.npcEffectiveFlags(me());}
    void reset() override {events.reset();started=false;setNpcFlags(npcFlagsNow()|1u);buildBrokenHarpoons();}
    void buildHarpoon(uint8_t index) {
        if(const uint32_t e=harpoonEntry(index))if(auto* o=g.summonObject(me(),e,kHarpoonPos[index][0],kHarpoonPos[index][1],kHarpoonPos[index][2],kHarpoonPos[index][3],0,true,0,0,players()))
            harpoons.push_back(o->guid);
    }
    void destroyHarpoons() {
        const auto list=harpoons;harpoons.clear();
        g.despawnObjects([&](const LocalTransientObject& o){return std::find(list.begin(),list.end(),o.guid)!=list.end();},players());
        buildBrokenHarpoons();
        events.schedule(kEventDestroyHarpoons,10000);
    }
    void doAction(int32_t action) override {
        if(building&&action!=kActionEngineerDead)return;
        switch(action) {
            case kActionStartFight: started=true; break;
            case kActionGroundPhase: talk(1); break;
            case kActionEngineerDead: talk(2); events.reset(); building=false; break;
            case kActionBuildHarpoon1: case kActionBuildHarpoon1+1: case kActionBuildHarpoon1+2: case kActionBuildHarpoon1+3: // 4.1899 _3 / _4
                building=true;buildHarpoon(uint8_t(action-kActionBuildHarpoon1));building=false;break;
            case kActionDestroyHarpoons: if(destroyCd)return; destroyCd=true; destroyHarpoons(); break;
            case kActionStopControllers: for(auto* c:creaturesWithEntryInRange(kController,100.f))if(c&&c->npcCastingSpellId&&(!c->npcSpellLaunched||c->npcChanneling))g.npcCancelChannelOrCast(*c); break;
            default: break;
        }
    }
    void updateAI(uint32_t diff) override {
        if(!started)return;
        events.update(diff);
        while(const uint32_t id=events.execute())if(id==kEventDestroyHarpoons)destroyCd=false;
    }
    void gossipSelect(uint64_t player,uint32_t,uint32_t) override {
        if(auto* p=playerUnit(player)){p->gossip.npcGuid=0;p->gossip.options.clear();g.gossipTouch(*p);} // CloseGossipMenuFor
        auto* razorscale=instanceCreature(uld::kBossRazorscale);
        if(!razorscale||creatureEngaged(*razorscale))return;
        talk(0);
        doActionOf(*razorscale,kActionStartFight);
        setNpcFlags(npcFlagsNow()&~1u);
    }
};

// port 33287 npc_expedition_engineer Northrend/Ulduar/Ulduar/boss_razorscale.cpp
/// 4.1544 npc_expedition_engineer (NullCreatureAI; the local row's npc_ulduar_expedition_engineer). Reset: passive.
/// ACTION_START_FIGHT: the east engineer's line (home x above 594), repairing. Every 3 s while repairing: at its fire state
/// (within 5 yd) it faces it and repairs it until done; without one, Razorscale out of combat sends it home, else it walks
/// 3 yd from the westmost unrepaired fire state within 300 yd, or home when none is left. Death: Razorscale counts it.
/// Deviation: the work emote state is not sent.
struct PortExpeditionEngineer : LocalCreatureAI, RazorscaleData {
    uint8_t state=0;
    uint32_t timer=0;
    uint64_t harpoon=0;
    float homeX=0.f;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {state=0;timer=0;harpoon=0;setReactState(0);if(!homeX)homeX=me().x;}
    void doAction(int32_t action) override {
        if(me().dead||action!=kActionStartFight)return;
        if(homeX>594.f)talk(0);
        state=1;timer=0;harpoon=0;
        setUnitFlag(kLocalUnitFlagImmuneToNpc,false);
    }
    void justDied(uint64_t) override {if(auto* r=instanceCreature(uld::kBossRazorscale))doActionOf(*r,kActionEngineerDied);}
    void goHome(){state=0;enterEvadeModeOf(me());}
    void updateAI(uint32_t diff) override {
        if(state==0)return;
        if(timer>diff){timer-=diff;return;}
        timer=3000;
        if(harpoon) {
            if(auto* fs=creatureUnit(harpoon);fs&&distance2(me().x,me().y,0.f,fs->x,fs->y,0.f)<=25.f) {
                setFacing(angleTo(fs->guid));
                doActionOf(*fs,kActionFireStateRepair);
                auto* ai=g.bindAI(*fs,players());
                if(ai&&ai->getData(kFireStateRepair))harpoon=0;
            }
        }
        if(harpoon)return;
        auto* razorscale=instanceCreature(uld::kBossRazorscale);
        if(!razorscale||!creatureEngaged(*razorscale)){goHome();return;}
        auto states=creaturesWithEntryInRange(kFireState,300.f);
        std::sort(states.begin(),states.end(),[](const LocalRealmNpc* a,const LocalRealmNpc* b){return a->x<b->x;});
        for(auto* fs:states) {
            auto* ai=fs?g.bindAI(*fs,players()):nullptr;
            if(!ai||ai->getData(kFireStateRepair))continue;
            const float ang=float(urand(0,1000))*0.001f*float(M_PI);
            movePoint(0,fs->x+3.f*std::cos(ang),fs->y+3.f*std::sin(ang),fs->z);
            harpoon=fs->guid;
            return;
        }
        goHome();
    }
};

// port 33816 npc_expedition_defender Northrend/Ulduar/Ulduar/boss_razorscale.cpp
/// 4.1900 npc_expedition_defender (ScriptedAI; a Razorscale summon of GROUP_EXPEDITION since 2026_07_21_01): no health regeneration;
/// Reset: Threat (65146) on itself. Razorscale's SetData(0, n) numbers it; ACTION_START_FIGHT sends it to its DefenderPositions
/// point, which becomes its home, and there it is no longer immune to creatures. Deviation: CanAIAttack's exclusion of
/// Razorscale and her spawner is not a check here (neither is a target it picks: she flies, the spawner is passive).
struct PortExpeditionDefender : LocalCreatureAI {
    static constexpr float kPositions[6][3]={{624.3065f,-154.4163f,391.6442f},{611.6274f,-170.9375f,391.8087f},{572.1548f,-167.4471f,391.8087f},
                                             {558.4640f,-165.0114f,391.8087f},{603.3345f,-164.4297f,391.8087f},{549.1727f,-159.1180f,391.8087f}};
    uint8_t idx=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {self->npcRegenDisabled=true;doCastSelf(65146,true);}
    void setData(uint32_t,uint32_t value) override {idx=uint8_t(std::min<uint32_t>(value,5));}
    void doAction(int32_t action) override {if(action==1)movePoint(10,kPositions[idx][0],kPositions[idx][1],kPositions[idx][2]);}
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||id!=10)return;
        setHomeHere();setUnitFlag(kLocalUnitFlagImmuneToNpc,false);
    }
};

// port 33259 npc_expedition_trapper Northrend/Ulduar/Ulduar/boss_razorscale.cpp
/// 4.1900 npc_expedition_trapper (ScriptedAI; a Razorscale summon of GROUP_EXPEDITION since 2026_07_21_01): no combat movement,
/// passive. Razorscale's SetData(0, n) numbers it. ACTION_GROUND_PHASE: to its TrapperPositions point, where it casts Shackle
/// (62646, her chains while she is down); ACTION_START_FIGHT: no longer immune to creatures; ACTION_STOP_CONTROLLERS: its
/// casts stopped, 2 s later back home.
struct PortExpeditionTrapper : LocalCreatureAI {
    static constexpr float kPositions[3][3]={{574.9293f,-184.5150f,391.8921f},{539.7838f,-178.5337f,391.3053f},{627.1754f,-177.9638f,391.5553f}};
    uint8_t idx=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setCombatMovement(false);setReactState(0);scheduler.cancelAll();}
    void setData(uint32_t,uint32_t value) override {idx=uint8_t(std::min<uint32_t>(value,2));}
    void doAction(int32_t action) override {
        if(me().dead)return;
        switch(action) {
            case 2:movePoint(1,kPositions[idx][0],kPositions[idx][1],kPositions[idx][2]);break; // ACTION_GROUND_PHASE
            case 1:setUnitFlag(kLocalUnitFlagImmuneToNpc,false);break;                            // ACTION_START_FIGHT
            case 9: // ACTION_STOP_CONTROLLERS
                if(me().npcCastingSpellId)g.npcCancelChannelOrCast(*self);
                scheduler.schedule(2000,[this](LocalTaskContext&){movePoint(2,me().homeX,me().homeY,me().homeZ);});
                break;
            default:break;
        }
    }
    void movementInform(uint32_t type,uint32_t id) override {if(type==kLocalMotionPoint&&id==1)doCastSelf(62646);}
    void updateAI(uint32_t diff) override {scheduler.update(diff);}
};

// port 33245 npc_razorscale_spawner Northrend/Ulduar/Ulduar/boss_razorscale.cpp
/// 4.1900 npc_razorscale_spawner (ScriptedAI; its ScriptName since 2026_07_21_01): active, passive; Reset: Summon Mole Machine
/// (62899) after 1 s, after 6 s one time in four Trigger Summon Iron Vrykul (63798), else one of the three Trigger Summon Iron
/// Dwarves (63968 / 63970 / 63969: spell_razorscale_summon_iron_dwarves - the guardians and watchers). Razorscale summons it
/// for 15 s (her SummonMinions).
struct PortRazorscaleSpawner : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        setReactState(0);scheduler.cancelAll();
        scheduler.schedule(1000,[this](LocalTaskContext&){doCastSelf(62899);})
                 .schedule(6000,[this](LocalTaskContext&){
                     static constexpr uint32_t kDwarves[3]={63968,63970,63969};
                     doCastSelf(urand(0,99)<25?63798u:kDwarves[urand(0,2)]);});
    }
    void updateAI(uint32_t diff) override {scheduler.update(diff);}
};

// port 34001 npc_xt_void_zone Northrend/Ulduar/Ulduar/boss_xt002.cpp
/// 4.1900 npc_xt_void_zone (PassiveAI; its ScriptName since 2026_07_04_03): 2.5 s after it appears, Consumption (64209) on itself.
/// Carried: 64209 is a serverside spell_dbc row (a 1 s PERIODIC_TRIGGER_SPELL of Consumption 64208 for its whole life) the
/// decoder refuses, so the port deals 64208's 901-1101 shadow to each character within its 5 yd every second.
struct PortXtVoidZone : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {
        setReactState(0);setCombatMovement(false);scheduler.cancelAll();
        scheduler.schedule(3500,[this](LocalTaskContext& c){ // the first tick 1 s after the 2.5 s cast
            for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&
               distance2(p->x,p->y,p->z,me().x,me().y,me().z)<=5.f*5.f)g.npcAuraDamage(*self,*p,64208,32,urand(901,1101),players(),false);
            c.repeat(1000);});
    }
    void moveInLineOfSight(uint64_t) override {}
    void updateAI(uint32_t diff) override {scheduler.update(diff);}
};

// port 33282 npc_razorscale_harpoon_fire_state Northrend/Ulduar/Ulduar/boss_razorscale.cpp
/// 4.1544 npc_razorscale_harpoon_fire_state (NullCreatureAI; the local row's npc_ulduar_harpoonfirestate). Firebolt's hit:
/// Harpoon Fire State (62696) on itself, the repair lost, the commander within 200 yd destroys the harpoons. A repair step
/// (ACTION_FIRE_STATE_REPAIR) up to 25: at 25 the broken harpoon within 5 yd goes and the commander builds the harpoon of
/// that point. Deviation: Firebolt's hit arrives from Razorscale's port (see PortRazorscale).
struct PortHarpoonFireState : LocalCreatureAI, RazorscaleData {
    enum : uint32_t { kHarpoonFireState=62696 };
    uint8_t repairProgress=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {repairProgress=0;setReactState(0);setCombatMovement(false);}
    void moveInLineOfSight(uint64_t) override {}
    void updateAI(uint32_t) override {}
    void doAction(int32_t action) override {
        if(action==kActionFireboltHit) {
            doCastSelf(kHarpoonFireState);
            repairProgress=0;
            if(auto* c=findNearestCreature(kCommander,200.f))doActionOf(*c,kActionDestroyHarpoons);
            return;
        }
        if(action==kActionFireStateReset){repairProgress=0;return;}
        if(action!=kActionFireStateRepair||repairProgress>=kFireStateMaxProgress||++repairProgress<kFireStateMaxProgress)return;
        int32_t buildAction=0;uint64_t broken=0;
        for(const auto& o:g.transientObjects) {
            if(o.entry!=kBrokenHarpoon||o.mapId!=me().mapId||o.instanceId!=me().instanceId)continue;
            if(distance2(o.x,o.y,o.z,me().x,me().y,me().z)>25.f)continue;
            broken=o.guid;
            for(uint8_t i=0;i<4;++i)if(distance2(o.x,o.y,0.f,kBrokenHarpoonPos[i][0],kBrokenHarpoonPos[i][1],0.f)<1.f)buildAction=kActionBuildHarpoon1+i;
            break;
        }
        if(!broken)return;
        g.despawnObjects([&](const LocalTransientObject& o){return o.guid==broken;},players());
        if(auto* c=findNearestCreature(kCommander,200.f);c&&buildAction)doActionOf(*c,buildAction);
    }
    uint32_t getData(uint32_t id) override {return id==kFireStateRepair&&repairProgress>=kFireStateMaxProgress?1:0;}
};

/// The Dark Rune dwarves' common part: Reset - passive, 2 s later aggressive and in the zone's combat, in Razorscale's
/// summon list; out of combat a random character within 80 yd is attacked; never Razorscale or her spawners.
struct PortDarkRuneDwarf : LocalCreatureAI, RazorscaleData {
    static constexpr uint32_t kEventStartCombat=18;
    using LocalCreatureAI::LocalCreatureAI;
    void resetDwarf() {
        events.reset();
        setReactState(0);
        events.schedule(kEventStartCombat,2000);
        if(auto* r=instanceCreature(uld::kBossRazorscale))if(auto* ai=g.bindAI(*r,players()))ai->justSummoned(me());
    }
    /// UpdateAI's !UpdateVictim branch (the start event still runs from the events: the dwarf is not yet engaged).
    bool idle(uint32_t diff) {
        if(updateVictim())return false;
        events.update(diff);
        if(events.execute()==kEventStartCombat){setReactState(2);doZoneInCombat();}
        if(const uint64_t t=selectTarget(Select::Random,0,80.f,true))attackStart(me(),t);
        return true;
    }
    virtual void dwarfEvent(uint32_t id)=0;
    void updateAI(uint32_t diff) override {
        if(idle(diff))return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            if(id==kEventStartCombat){setReactState(2);doZoneInCombat();}
            else dwarfEvent(id);
            if(casting())return;
        }
        doMeleeAttackIfReady();
    }
};

// port 33453 npc_razorscale_dark_rune_watcher Northrend/Ulduar/Ulduar/boss_razorscale.cpp
/// 4.1544 npc_razorscale_dark_rune_watcher (the local row's npc_ulduar_dark_rune_watcher): see PortDarkRuneDwarf. Engaged:
/// Lightning Bolt (63809) at its victim at 5 s (3 s), Chain Lightning (64758) at 34 s (9-15 s).
struct PortDarkRuneWatcher : PortDarkRuneDwarf {
    enum : uint32_t { kLightningBolt=63809, kChainLightning=64758, kEventLightningBolt=22, kEventChainLightning=23 };
    using PortDarkRuneDwarf::PortDarkRuneDwarf;
    void reset() override {resetDwarf();}
    void justEngagedWith(uint64_t) override {events.schedule(kEventLightningBolt,5000);events.schedule(kEventChainLightning,34000);}
    void dwarfEvent(uint32_t id) override {
        if(id==kEventLightningBolt){doCastVictim(kLightningBolt);events.repeat(3000);}
        else if(id==kEventChainLightning){doCastVictim(kChainLightning);events.repeat(urand(9000,15000));}
    }
};

// port 33388 npc_razorscale_dark_rune_guardian Northrend/Ulduar/Ulduar/boss_razorscale.cpp
/// 4.1544 npc_razorscale_dark_rune_guardian (the local row's npc_ulduar_dark_rune_guardian): see PortDarkRuneDwarf.
/// Engaged: Stormstrike (64757) at its victim at 23 s (13-25 s). The Iron Dwarf, Medium Rare data (a Flame Breath kill,
/// spell_razorscale_flame_breath) is kept but not set: Flame Breath is refused.
struct PortDarkRuneGuardian : PortDarkRuneDwarf {
    enum : uint32_t { kStormstrike=64757, kEventStormstrike=24 };
    bool killed=false;
    using PortDarkRuneDwarf::PortDarkRuneDwarf;
    void reset() override {resetDwarf();}
    void justEngagedWith(uint64_t) override {events.schedule(kEventStormstrike,23000);}
    uint32_t getData(uint32_t id) override {return id==29232924u&&killed?1:0;}
    void setData(uint32_t id,uint32_t value) override {if(id==29232924u)killed=value!=0;}
    void dwarfEvent(uint32_t id) override {if(id==kEventStormstrike){doCastVictim(kStormstrike);events.repeat(urand(13000,25000));}}
};

// port 33846 npc_razorscale_dark_rune_sentinel Northrend/Ulduar/Ulduar/boss_razorscale.cpp
/// 4.1544 npc_razorscale_dark_rune_sentinel (the local row's npc_ulduar_dark_rune_sentinel): see PortDarkRuneDwarf.
/// Engaged: Heroic Strike (45026) at its victim at 9 s (5-9 s), Battle Shout (46763) at 15 s (25 s), Whirlwind (63808) at
/// 17 s (10-13 s).
struct PortDarkRuneSentinel : PortDarkRuneDwarf {
    enum : uint32_t { kHeroicStrike=45026, kBattleShout=46763, kWhirlwind=63808, kEventHeroicStrike=19, kEventBattleShout=20,
                      kEventWhirlwind=21 };
    using PortDarkRuneDwarf::PortDarkRuneDwarf;
    void reset() override {resetDwarf();}
    void justEngagedWith(uint64_t) override {
        events.schedule(kEventHeroicStrike,9000);events.schedule(kEventBattleShout,15000);events.schedule(kEventWhirlwind,17000);
    }
    void dwarfEvent(uint32_t id) override {
        switch(id) {
            case kEventHeroicStrike: doCastVictim(kHeroicStrike); events.repeat(urand(5000,9000)); break;
            case kEventBattleShout: doCastSelf(kBattleShout); events.repeat(25000); break;
            case kEventWhirlwind: doCastSelf(kWhirlwind); events.repeat(urand(10000,13000)); break;
            default: break;
        }
    }
};

/// 4.1544 go_razorscale_harpoon (the local rows' go_ulduar_working_harpoon) OnGossipHello, from useTransientObject: not
/// selectable any more; the nearest Razorscale Controller within 10 yd, unless casting, fires the gun's Harpoon Shot. Its
/// GameObjectAI's Reset (1 s after placing: the controller's line, the broken harpoon within 5 yd gone) is the commander's
/// build (PortExpeditionCommander removes the broken harpoon through the fire state).
/// Deviation: the shots (63658 / 63657 / 63659 / 63524) are refused and the local rows spawn no controller: the use has
/// Razorscale within 200 yd cast Harpoon Trigger (62505) at herself and count the hit (ACTION port kActionHarpoonHit).
bool razorscaleHarpoonUsed(LocalRealmPlayer& p,LocalTransientObject& o,const std::vector<LocalRealmPlayer*>& players,std::string& result) {
    result="Harpoon Gun";
    if(o.flags&kLocalGoFlagNotSelectable)return true;
    o.flags|=kLocalGoFlagNotSelectable;++transientObjectsRevision;
    for(auto& m:npcs)if(m.entry==uld::kNpcRazorscale&&m.mapId==o.mapId&&m.instanceId==o.instanceId&&!m.dead&&!m.npcUnsummoned&&
                        distance2(m.x,m.y,m.z,o.x,o.y,o.z)<=200.f*200.f) {
        if(auto* ai=dynamic_cast<PortRazorscale*>(bindAI(m,players))){ai->doCastSelf(PortRazorscale::kHarpoonTrigger,true);ai->doAction(RazorscaleData::kActionHarpoonHit);}
        break;
    }
    LOG_INFO("[LOCAL_BOSS] Razorscale harpoon player=",p.guid," gun=",o.guid);
    return true;
}

// ---------------------------------------------------------------- 4.1544 Ulduar: Flame Leviathan

// port 33113 boss_flame_leviathan Northrend/Ulduar/Ulduar/boss_flame_leviathan.cpp
/// 4.1544 boss_flame_leviathan (BossAI, BOSS_LEVIATHAN). Reset: Invisibility and Stealth Detection (18950) on himself, his
/// summons despawn; not SPECIAL - NOT_STARTED and not attackable, the start timer running; SPECIAL - attackable and the
/// vehicles laid out at the Formation Grounds (DATA_VEHICLE_SPAWN, VEHICLE_POS_LEVIATHAN); the gates and the lightning walls
/// back (TurnGates(false, false)). InitializeAI while SPECIAL: at his home (322.39, -14.5, 409.8). The start timer (every
/// 4 s): no Ulduar Colossus within 250 yd and a character within 250 yd start the radio: Brann's three lines (a Bronzebeard
/// Radio 150 yd west for 5 s) at 10, 20 and 40 s; at 41 s attackable, the gates, and he drives home; at 63.5 s the zone in
/// combat. No sight aggro while a timer runs. Engaged: his line, his home, the towers counted (each intact tower its loot
/// mode bit and its event: Freya's at 30 s, Thorim's at 60 s (1-2 min), Hodir's at 20 s, Mimiron's at 42 s - each its emote
/// and line), SPECIAL, the zone in combat, the gates unless the start timer runs; Flame Vents (62396) at 20 s (20 s), the
/// hard mode (or no-tower) line at 10 s, the player check every 5 s (no living character in combat with him: evade). Slay
/// line at a character. Death: his summons and the Pools of Tar within 500 yd despawn, DONE, the vehicles removed
/// (VEHICLE_POS_NONE), his line, the gates and both lightning walls open (TurnGates(false, true)).
/// Deviations: Pursued (62374, with its line, emote and the 31 s repeat), Gathering Speed (62375), Missile Barrage (62400),
/// Battering Ram (62376, his only swing) and the four tower auras (65075-65077, 64482) are refused by the generator
/// and not run (4.1900 Overload Circuit / Systems Shutdown are carried: see doAction) - he
/// drives at his threat victim and vents. The tower helpers (Freya's Ward, Hodir's Fury, Mimiron's Inferno and Thorim's
/// Hammer targets: 33366 / 33108 / 33369 / 33364) run scripts that are not ported (their spells are refused): the tower
/// events speak without summoning them. Start the Engine (62472, the seats' evade) and Electroshock (62522) arrive through
/// the seats' vehicle spells, which are not ported. The repair stations' loot state and the perm-bind are not carried.
/// 4.1899 PERSISTENT_DATA_UNBROKEN (Unbroken): set with the instance, cleared at his JustReachedHome (kept as the fail-once
/// flag of criteria 10044 / 10045); the repair stations' clearing does not arise (their repair is not ported).
struct PortFlameLeviathan : LocalBossAI {
    enum : uint32_t { kFlameVents=62396, kInvisDetect=18950, kColossus=33237, kBrannRadio=34054, kPoolOfTar=33090 };
    void justReachedHome() override {LocalBossAI::justReachedHome();failInstanceCriteria(10044);failInstanceCriteria(10045);} // StorePersistentData(UNBROKEN, 0)
    enum : uint32_t { kEventVent=3, kEventHodirsFury=6, kEventFreya=7, kEventMimironsInferno=8, kEventThorimsHammer=9,
                      kEventSoundBeginning=10, kEventCheckPlayers=12 };
    enum : uint8_t { kSayAggro=0, kSaySlay=1, kSayDeath=2, kSayHardmode=4, kSayTowerNone=5, kSayTowerFrost=6, kSayTowerFlame=7,
                     kSayTowerNature=8, kSayTowerStorm=9, kEmoteFrost=15, kEmoteFlame=16, kEmoteNature=17, kEmoteStorm=18 };
    static constexpr float kHome[4]={322.39f,-14.5f,409.8f,3.14f};
    uint32_t startTimer=0,speakTimer=0;
    uint8_t towersCount=0,overloadCircuitCount=0;
    bool shutdown=false;
    uint32_t shutdownMs=0;
    static constexpr int32_t kActionOverloadCircuit=-3311301,kActionReinstall=-3311302;
    static constexpr uint8_t kSayOverload=11,kEmoteOverload=13,kEmoteOverloadStart=20;
    using LocalBossAI::LocalBossAI;
    /// 4.1900 SpellHit(SPELL_OVERLOAD_CIRCUIT): the first one's emote; at Is25ManRaid() ? 4 : 2 Systems Shutdown (62475,
    /// carried: 20 s stunned - his chase and events held - and +50 % damage taken, its _shutdown for Shutout, his overload
    /// line and emote); its end gives the devices back (the reference's Start the Engine respawns the turrets).
    void doAction(int32_t action) override {
        if(action!=kActionOverloadCircuit||shutdownMs)return;
        ++overloadCircuitCount;
        if(overloadCircuitCount==1)talk(kEmoteOverloadStart); // (its creature_text group 20 is not installed: nothing said)
        const uint8_t threshold=is25ManRaid()?4:2;
        if(overloadCircuitCount<threshold)return;
        overloadCircuitCount=0;shutdown=true;shutdownMs=20000;
        talk(kSayOverload);talk(kEmoteOverload);
        stopMoving();holdChase(true);events.delayEvents(20000);
        LocalNpcBuff b;b.spellId=62475;b.remainingMs=b.durationMs=20000;b.casterGuid=me().guid;b.damageTakenPct=50;b.damageTakenSchool=127;
        me().npcBuffs.push_back(b);
    }
    void initializeAI() override {
        if(bossState(uld::kBossLeviathan)==kLocalBossSpecial){nearTeleportTo(kHome[0],kHome[1],kHome[2],kHome[3]);setHomeHere();stopMoving();}
        reset();
    }
    void reset() override {
        doCastSelf(kInvisDetect,true);
        despawnSummons();
        events.reset();
        shutdown=false;startTimer=1;speakTimer=0;towersCount=0;overloadCircuitCount=0;shutdownMs=0;
        if(bossState(uld::kBossLeviathan)!=kLocalBossSpecial) {
            setBossState(uld::kBossLeviathan,kLocalBossNotStarted);
            setUnitFlag(kLocalUnitFlagNonAttackable,true);
        } else {
            setUnitFlag(kLocalUnitFlagNonAttackable,false);
            g.ulduarSpawnVehicles(me().instanceId,UlduarInstance::kVehiclePosLeviathan);
            startTimer=0;
        }
        turnGates(false,false);
    }
    void turnGates(bool start,bool death) {
        const uint32_t id=me().instanceId;
        if(start) {
            g.ulduarGoState(id,UlduarInstance::kLightningWall2,1); // GO_STATE_READY
            if(bossState(uld::kBossLeviathan)==kLocalBossNotStarted)g.ulduarGoState(id,UlduarInstance::kLeviathanDoors,2); // ACTIVE_ALTERNATIVE
            return;
        }
        if(death)g.ulduarGoState(id,UlduarInstance::kLightningWall1,0);
        g.ulduarGoState(id,UlduarInstance::kLightningWall2,0);
        const auto st=bossState(uld::kBossLeviathan);
        g.ulduarGoState(id,UlduarInstance::kLeviathanDoors,st==kLocalBossSpecial||st==kLocalBossDone?2:1);
    }
    void activateTowers() {
        towersCount=0;
        for(uint32_t i=UlduarInstance::kEventTowerOfLife;i<=UlduarInstance::kEventTowerOfFlames;++i) {
            if(!g.ulduarTowerIntact(me().instanceId,i))continue;
            ++towersCount; // AddLootMode(1 << towersCount) (4.1637 lootMode); the tower's aura (refused)
            switch(i) {
                case UlduarInstance::kEventTowerOfLife: events.reschedule(kEventFreya,30000); break;
                case UlduarInstance::kEventTowerOfStorm: events.reschedule(kEventThorimsHammer,60000); break;
                case UlduarInstance::kEventTowerOfFrost: events.reschedule(kEventHodirsFury,20000); break;
                case UlduarInstance::kEventTowerOfFlames: events.reschedule(kEventMimironsInferno,42000); break;
            }
        }
    }
    void moveInLineOfSight(uint64_t) override {}
    void justSummoned(LocalRealmNpc& s) override {if(s.entry!=33139&&s.entry!=33114)summons.push_back(s.guid);}
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        events.reschedule(kEventCheckPlayers,5000);
        events.reschedule(kEventVent,20000);
        events.reschedule(kEventSoundBeginning,10000);
        talk(kSayAggro);
        me().homeX=kHome[0];me().homeY=kHome[1];me().homeZ=kHome[2]; // SetHomePosition(homePos)
        activateTowers();
        setBossState(uld::kBossLeviathan,kLocalBossSpecial);
        setInCombatWithZone();
        if(!startTimer)turnGates(true,false);
    }
    uint32_t getData(uint32_t param) override {return param==2?towersCount:param==3?uint32_t(!shutdown):0;}
    /// 4.1637 Creature::GetLootMode: LOOT_MODE_DEFAULT with AddLootMode(1 << n) for each intact tower at the pull.
    uint32_t lootMode() override {uint32_t m=1;for(uint8_t i=1;i<=towersCount;++i)m|=1u<<i;return m;}
    void killedUnit(uint64_t who) override {if(playerUnit(who))talk(kSaySlay);}
    void justDied(uint64_t killer) override {
        despawnSummons();
        for(auto* m:creaturesWithEntryInRange(kPoolOfTar,500.f))if(m)despawnOrUnsummon(*m);
        LocalBossAI::justDied(killer);
        setBossState(uld::kBossLeviathan,kLocalBossDone);
        g.ulduarSpawnVehicles(me().instanceId,UlduarInstance::kVehiclePosNone);
        talk(kSayDeath);
        turnGates(false,true);
    }
    void radioSay(uint8_t text) {
        if(auto* r=summon(kBrannRadio,me().x-150.f,me().y,me().z,me().orientation,kLocalSummonTimed,5000))talkBy(*r,text);
    }
    void updateAI(uint32_t diff) override {
        if(shutdownMs) { // Systems Shutdown: stunned
            if(shutdownMs>diff){shutdownMs-=diff;return;}
            shutdownMs=0;holdChase(false);
            for(auto* d:creaturesWithEntryInRange(33143,60.f))doActionOf(*d,kActionReinstall);
        }
        if(startTimer) {
            startTimer+=diff;
            if(startTimer>=4000) {
                if(findNearestCreature(kColossus,250.f)||!selectNearbyPlayer(250.f))startTimer=1;
                else {startTimer=0;speakTimer=1;}
            }
            return;
        }
        if(speakTimer) {
            speakTimer+=diff;
            if(speakTimer<=10000){speakTimer=10000;radioSay(0);}
            else if(speakTimer>16000&&speakTimer<20000){speakTimer=20000;radioSay(1);}
            else if(speakTimer>24000&&speakTimer<40000){speakTimer=40000;radioSay(2);}
            else if(speakTimer>41000&&speakTimer<60000) {
                setUnitFlag(kLocalUnitFlagNonAttackable,false);
                turnGates(true,false);
                movePoint(0,kHome[0],kHome[1],kHome[2]);
                speakTimer=60000;
            } else if(speakTimer>63500){setInCombatWithZone();speakTimer=0;} // no victim: Pursued (refused)
            return;
        }
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case kEventVent: doCastSelf(kFlameVents); events.repeat(20000); return;
            case kEventSoundBeginning: talk(towersCount?kSayHardmode:kSayTowerNone); return;
            case kEventThorimsHammer: events.repeat(urand(60000,120000)); talk(kEmoteStorm); talk(kSayTowerStorm); return;
            case kEventFreya: talk(kEmoteNature); talk(kSayTowerNature); return;
            case kEventMimironsInferno: talk(kEmoteFlame); talk(kSayTowerFlame); return;
            case kEventHodirsFury: talk(kEmoteFrost); talk(kSayTowerFrost); return;
            case kEventCheckPlayers: {
                bool withPlayer=false;
                for(const auto& e:me().threat)if(auto* p=playerUnit(e.guid);p&&!p->dead&&!p->ghost)withPlayer=true;
                if(engaged()&&!withPlayer)enterEvadeModeOf(me());
                else events.repeat(5000);
                return;
            }
            default: break;
        }
    }
};
