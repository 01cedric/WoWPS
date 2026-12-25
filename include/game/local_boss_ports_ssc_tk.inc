// boss ports: Tempest Keep - The Eye (High Astromancer Solarian, Al'ar).
// Serpentshrine Cavern and Kael'thas are not ported this round (see the round's commit message).

// ---------------------------------------------------------------- 4.1524 The Eye: High Astromancer Solarian

// port 18805 boss_high_astromancer_solarian Outland/TempestKeep/Eye/boss_astromancer.cpp
/// 4.1524 boss_high_astromancer_solarian (BossAI, DATA_ASTROMANCER, callForHelpRange 105). Engaged: her line; Arcane
/// Missiles at a random target within 40 yd without Wrath of the Astromancer at 3.65 s (0.8-7.3 s), else she chases to 30 yd;
/// Wrath of the Astromancer at a random target within 100 yd at 21.8 s (21.8-23.35 s); Blinding Light at 33.9 s (33.9-48.1 s);
/// at 52.1 s (87.5-91.2 s) the split: passive, everything delayed 22 s, back to her start position, three spotlights (one on
/// the inner circle of 14 yd, two on the outer of 28 yd) at 1 s, her summon line at 2 s, all auras off and invisible at 3 s,
/// at 7 s she stands on the inner light (Select True Beam at it) and four Solarium Agents come at every light, at 23 s she is
/// aggressive again with a fresh threat list - visible at the inner light, a Solarium Priest at each outer one. Below 20 %:
/// her void line, the casts stop, Void Bolt at 3 s (7 s), Psychic Scream at 7 s (12 s), Solarian Transform on herself.
/// Deviations:
///  - Arcane Missiles 33031 is refused (its SCRIPT_EFFECT and the DUMMY on the channel target): the port carries the channel's
///    work - Arcane Missiles 39414 (TARGET_UNIT_CHANNEL_TARGET) at the chosen target once a second for the channel's 3 s
///    (SpellDuration 27), she holds still meanwhile; an interrupt of hers does not end the ticks.
///  - Solarian Transform 39117 (spell_astromancer_solarian_transform: +400 % armor, a TRANSFORM to 22290) is refused, so the
///    void form is neither shown nor armored.
///  - Teleport Start Position 33244 is server-side: she is placed at the start position directly.
///  - SetModelVisible(false) hides the whole creature here (npcHidden), not only its model.
struct PortSolarian : LocalBossAI {
    enum : uint32_t { kArcaneMissilesTick=39414, kWrath=42783, kBlindingLight=33009, kPsychicScream=34322, kVoidBolt=39329,
                      kTrueBeam=33365, kSpotlight=18928, kAgent=18925, kPriest=18806 };
    enum : uint8_t { kSayAggro=0, kSaySummon=1, kSayKill=2, kSayDeath=3, kSayVoid=4 };
    static constexpr float kCenterX=432.909f, kCenterY=-373.424f, kCenterZ=17.9608f, kPortalZ=17.005f,
                           kStartX=432.74f, kStartY=-373.645f, kStartZ=18.0138f, kInner=14.f, kOuter=28.f;
    bool aggressive=true;
    uint64_t missileTarget=0; uint32_t missileTicks=0, missileTimer=0;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        setVisible(true);setReactState(2);aggressive=true;missileTicks=0;missileTarget=0;
        scheduleHealthCheck({20},[this]{
            talk(kSayVoid);
            interruptNonMeleeSpells();missileTicks=0;
            scheduler.cancelAll();
            setVisible(true);holdChase(false);
            scheduler.schedule(3000,[this](LocalTaskContext& c){doCastVictim(kVoidBolt);c.repeat(7000);})
                     .schedule(7000,[this](LocalTaskContext& c){doCastSelf(kPsychicScream);c.repeat(12000);});
            // DoCastSelf(SPELL_SOLARIAN_TRANSFORM, true): refused (see above)
        });
    }
    void killedUnit(uint64_t victim) override {talk(kSayKill,victim);}
    void justDied(uint64_t killer) override {setVisible(true);talk(kSayDeath);LocalBossAI::justDied(killer);}
    void justSummoned(LocalRealmNpc& s) override {
        summons.push_back(s.guid);
        if(s.entry!=kSpotlight)setInCombatWithZoneOf(s); // !summon->IsTrigger(): the spotlight is a trigger
    }
    void setInCombatWithZoneOf(LocalRealmNpc& s){g.smartSetInCombatWithZone(s,0.f,players());}
    std::vector<LocalRealmNpc*> spotlights() {
        std::vector<LocalRealmNpc*> out;
        for(const uint64_t s:summons)if(auto* m=creatureUnit(s);m&&!m->dead&&m->entry==kSpotlight)out.push_back(m);
        return out;
    }
    void justEngagedWith(uint64_t who) override {
        talk(kSayAggro);
        LocalBossAI::justEngagedWith(who);
        scheduler.schedule(3650,[this](LocalTaskContext& c){
            if(const uint64_t t=selectTarget(Select::Random,0,40.f,false,true,-int32_t(kWrath))) {
                missileTarget=t;missileTicks=3;missileTimer=0;holdChase(true); // the channel's three ticks
            } else holdChase(false); // MoveChase(victim, 30): she closes in
            c.repeat(800+urand(0,6500));
        }).schedule(21800,[this](LocalTaskContext& c){doCastRandomTarget(kWrath,0,100.f,false);c.repeat(21800+urand(0,1550));})
          .schedule(33900,[this](LocalTaskContext& c){doCastSelf(kBlindingLight);c.repeat(33900+urand(0,14200));})
          .schedule(52100,[this](LocalTaskContext& c){split();c.repeat(87500+urand(0,3700));});
    }
    void split() {
        setReactState(0);aggressive=false;missileTicks=0;
        scheduler.delayAll(22000);
        nearTeleportTo(kStartX,kStartY,kStartZ,me().orientation); // SPELL_TELEPORT_START_POSITION (server-side)
        stopMoving();
        scheduler.schedule(1000,[this](LocalTaskContext&){
            for(uint8_t i=0;i<3;++i) {
                const float o=float(urand(0,10000))/10000.f*2.f*float(M_PI);
                if(i==0)summon(kSpotlight,kCenterX+std::cos(o)*kInner,kCenterY+std::sin(o)*kInner,kCenterZ,0.f,kLocalSummonTimed,25000);
                else summon(kSpotlight,kCenterX+std::cos(o)*kOuter,kCenterY+std::sin(o)*kOuter,kPortalZ,0.f,kLocalSummonTimed,25000);
            }
        }).schedule(2000,[this](LocalTaskContext&){talk(kSaySummon);})
          .schedule(3000,[this](LocalTaskContext&){removeAllAuras();setVisible(false);})
          .schedule(7000,[this](LocalTaskContext&){
              for(auto* light:spotlights()) {
                  if(std::hypot(light->x-kCenterX,light->y-kCenterY)<20.f) {
                      castSpell(light->guid,kTrueBeam);
                      nearTeleportTo(light->x,light->y,light->z,me().orientation);stopMoving();
                  }
                  for(uint8_t j=0;j<4;++j)
                      summon(kAgent,light->x+float(int(urand(0,600))-300)/100.f,light->y+float(int(urand(0,600))-300)/100.f,light->z,0.f,kLocalSummonCorpseTimed,10000);
              }
          })
          .schedule(23000,[this](LocalTaskContext&){
              setReactState(2);aggressive=true;resetAllThreat();
              for(auto* light:spotlights()) {
                  g.npcClearBuffs(*light);
                  if(std::hypot(light->x-kCenterX,light->y-kCenterY)<20.f){removeAllAuras();setVisible(true);}
                  else summon(kPriest,light->x+float(int(urand(0,600))-300)/100.f,light->y+float(int(urand(0,600))-300)/100.f,light->z,0.f,kLocalSummonCorpseTimed,10000);
              }
          });
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        scheduler.update(diff);
        if(missileTicks) { // Arcane Missiles' channel ticks (see the deviation above)
            if(missileTimer<=diff) {
                if(auto* t=playerUnit(missileTarget);t&&!t->dead)castSpell(missileTarget,kArcaneMissilesTick,true);
                --missileTicks;missileTimer=1000;
                if(!missileTicks)holdChase(false);
            } else missileTimer-=diff;
        }
        if(aggressive)doMeleeAttackIfReady();
    }
};

// ---------------------------------------------------------------- 4.1524 The Eye: Al'ar

// port 19514 boss_alar Outland/TempestKeep/Eye/boss_alar.cpp
/// 4.1524 boss_alar (BossAI, DATA_ALAR, no combat movement). Out of combat he flies his spawn path 1580410. Engaged: the
/// platform cycle at once (16 s after a quill, else 30 s) - with a chance of 20 % per skipped cycle he flies up to the quill
/// point (and starts again from platform 0 or 3), otherwise to the next of the four platforms, an Ember of Al'ar at the inner
/// circle from the second platform on; Flame Buffet around him every 2 s while no target is in his reach and he is not moving.
/// At the quill point the buffet stops, Flame Quills 1 s later, the buffet again after 13 s. A lethal hit in phase 1 is taken
/// as 0: Ember Blast, he plays dead, unselectable and passive; invisible at 1 s, at the middle at 8 s, visible with Clear All
/// Debuffs and Rebirth at 12 s, full health and phase 2 at 16 s: Melt Armor at the victim at 57 s (60 s), a Flame Patch for
/// 2 minutes under a random character within 50 yd at 20 s (30 s), the dive at 34 s (57 s: up to the dive point, everything
/// delayed 15 s; the dive visual at 1 s, at 5 s he lands on a random character within 90 yd, two Embers at a random character
/// within 110 yd 2 s later, visible with Rebirth 4 s after that, chasing again at 10 s), Berserk at 10 minutes. His death
/// completes Ruse of the Ashtongue for every character inside who has it incomplete and wears the ruse.
/// Deviations:
///  - Flame Quills 34229 (spell_alar_flame_quills: 24 quill missiles 34269-34289 / 34314-34316 at their spell_target_position
///    points, school damage at TARGET_DEST_DB / TARGET_UNIT_DEST_AREA_ENEMY) is refused, and so are the missiles (a DB point
///    area is not carried): at the quill point he only pauses the Flame Buffet for 13 s.
///  - Charge 35412 (SPELL_EFFECT_CHARGE) is refused and not cast.
///  - Dive Bomb 35181 (custom attribute) and its visual 35367 (spell_alar_dive_bomb) are refused: he is hidden for the visual
///    and placed on the target for the bomb, without the bomb's damage.
///  - CanAIAttack (no melee out of melee range while not moving) is the runtime's reach check; EnterEvadeMode's threat-list
///    exception (he evades only with an empty threat list or at the boundary) is not kept.
///  - SetModelVisible / SetVisible hide the whole creature here (npcHidden).
struct PortAlar : LocalBossAI {
    enum : uint32_t { kBerserk=45078, kClearAllDebuffs=34098, kFlameBuffet=34121, kEmberBlast=34341, kRebirthPhase2=34342,
                      kMeltArmor=35410, kRebirthDive=35369, kEmber=19551, kFlamePatch=20602,
                      kRuseAura=42090, kRuseQuest=10946, kPath=1580410 };
    enum : uint8_t { kPointPlatform=0, kPointQuill=6, kPointMiddle=7, kPointDive=8, kGroupBuffet=1 };
    static constexpr float kPoints[9][4]={{335.638f,59.4879f,17.9319f,4.60f},{388.751007f,31.731199f,20.263599f,1.61f},
        {388.790985f,-33.105900f,20.263599f,0.52f},{332.722992f,-61.159f,17.979099f,5.71f},{258.959015f,-38.687099f,20.262899f,5.21f},
        {259.2277997f,35.879002f,20.263f,4.81f},{332.0f,0.01f,43.0f,0.0f},{331.0f,0.01f,-2.38f,0.0f},{332.0f,0.01f,43.0f,0.0f}};
    static constexpr float kInnerRadius=60.f;
    bool pretended=false, noMelee=false; uint8_t platform=0, noQuillTimes=0; uint32_t platformRepeat=16000;
    uint32_t berserkTimer=0;
    LocalTaskScheduler transition;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        pretended=false;noMelee=false;platform=0;noQuillTimes=0;platformRepeat=16000;berserkTimer=0;
        transition.cancelAll();
        setCombatMovement(false);
        setVisible(true);setReactState(2);
        moveWaypoint(kPath,true); // ConstructWaypointsAndMove
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        setCombatMovement(false);
        scheduler.schedule(0,[this](LocalTaskContext& c){
            if(urand(0,99)<20u*noQuillTimes) {
                noQuillTimes=0;
                platform=urand(0,1)?0:3;
                movePoint(kPointQuill,kPoints[kPointQuill][0],kPoints[kPointQuill][1],kPoints[kPointQuill][2]);
                platformRepeat=16000;
            } else {
                if(noQuillTimes++>0){setFacing(kPoints[platform][3]);spawnPhoenixes(1,guid);}
                movePoint(kPointPlatform,kPoints[platform][0],kPoints[platform][1],kPoints[platform][2]);
                platform=uint8_t((platform+1)%4);
                platformRepeat=30000;
            }
            c.repeat(platformRepeat);
        });
        scheduleMainAttack(0);
    }
    void scheduleMainAttack(uint32_t ms) {
        scheduler.scheduleGroup(ms,kGroupBuffet,[this](LocalTaskContext& c){
            // !SelectNearestTarget(GetCombatReach()) && !isMoving()
            bool near=false;
            for(auto* p:players())if(p&&!p->dead&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&
                                     std::sqrt(distance2(p->x,p->y,p->z,me().x,me().y,me().z))<=ownReach()){near=true;break;}
            if(!near&&me().npcMotion!=1)doCastAOE(kFlameBuffet);
            c.repeat(2000);
        });
    }
    void justDied(uint64_t killer) override {
        LocalBossAI::justDied(killer);
        setVisible(true);
        for(auto* p:players())if(p&&p->mapId==me().mapId&&p->instanceId==me().instanceId&&
                                 (unitHasAura(p->guid,kRuseAura)||unitHasAura(p->guid,39527u)))groupEventHappens(p->guid,kRuseQuest); // 4.1654 or the cowl's Ashtongue Ruse 39527, which carries its triggered 42090
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalBossAI::damageTaken(attacker,damage);
        if(damage<me().health||platform>=kPointMiddle)return;
        damage=0;
        if(pretended)return;
        pretended=true;
        doCastSelf(kEmberBlast,true);
        pretendToDie();
        transition.schedule(1000,[this](LocalTaskContext&){setVisible(false);})
                  .schedule(8000,[this](LocalTaskContext&){nearTeleportTo(kPoints[kPointMiddle][0],kPoints[kPointMiddle][1],kPoints[kPointMiddle][2],kPoints[kPointMiddle][3]);})
                  .schedule(12000,[this](LocalTaskContext&){setVisible(true);doCastSelf(kClearAllDebuffs,true);doCastSelf(kRebirthPhase2);})
                  .schedule(16001,[this](LocalTaskContext&){
                      me().health=me().maxHealth;
                      setReactState(2);noMelee=false;
                      setUnitFlag(kLocalUnitFlagNotSelectable,false);
                      platform=kPointMiddle;
                      moveChase();
                      scheduleAbilities();
                  });
    }
    void pretendToDie() {
        noMelee=true;
        scheduler.cancelAll();
        interruptNonMeleeSpells();
        removeAllAuras();
        setUnitFlag(kLocalUnitFlagNotSelectable,true);
        setReactState(0);
        stopMoving();
    }
    void scheduleAbilities() {
        transition.cancelAll();
        scheduler.schedule(57000,[this](LocalTaskContext& c){doCastVictim(kMeltArmor);c.repeat(60000);})
                 .schedule(20000,[this](LocalTaskContext& c){
                     if(const uint64_t t=selectTarget(Select::Random,0,50.f,true)) {
                         float x,y,z;if(unitPosition(t,x,y,z))summon(kFlamePatch,x,y,z,0.f,kLocalSummonTimed,120000);
                     }
                     c.repeat(30000);})
                 .schedule(34000,[this](LocalTaskContext& c){
                     movePoint(kPointDive,kPoints[kPointDive][0],kPoints[kPointDive][1],kPoints[kPointDive][2]);
                     scheduler.delayAll(15000);
                     c.repeat(57000);});
        berserkTimer=600000;
        scheduleMainAttack(0);
    }
    /// DeterminePhoenixPosition: on the 60 yd circle around the middle, in the target's direction.
    void spawnPhoenixes(uint8_t count,uint64_t at) {
        float px,py,pz;if(!unitPosition(at,px,py,pz))return;
        float fx=px,fy=py,fz=pz;
        const float cx=kPoints[kPointMiddle][0],cy=kPoints[kPointMiddle][1];
        const float dx=std::abs(px-cx),dy=std::abs(py-cy);
        if(dy!=0.f) if(const float frac=dx/dy;frac!=0.f) {
            const float a=std::atan(frac);
            fx=cx+(px<cx?-1.f:1.f)*std::sin(a)*kInnerRadius;
            fy=cy+(py<cy?-1.f:1.f)*std::cos(a)*kInnerRadius;
            fz=0.f;
        }
        for(uint8_t i=0;i<count;++i)summon(kEmber,fx,fy,fz,0.f,kLocalSummonCorpseTimed,6000);
    }
    void doDiveBomb() {
        noMelee=true;
        scheduler.schedule(2000,[this](LocalTaskContext&){if(const uint64_t t=selectTarget(Select::Random,0,110.f,true))spawnPhoenixes(2,t);})
                 .schedule(6000,[this](LocalTaskContext&){setVisible(true);doCastSelf(kRebirthDive);})
                 .schedule(10000,[this](LocalTaskContext&){moveChase();noMelee=false;});
        if(const uint64_t t=selectTarget(Select::Random,0,90.f,true)) { // DoCast(target, SPELL_DIVE_BOMB): refused
            float x,y,z;if(unitPosition(t,x,y,z)){nearTeleportTo(x,y,z,me().orientation);stopMoving();}
        }
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint)return;
        if(id==kPointQuill) {
            scheduler.cancelGroup(kGroupBuffet);
            // DoCastSelf(SPELL_FLAME_QUILLS) 1 s later: refused (see the deviation above)
            scheduleMainAttack(13000);
        } else if(id==kPointDive) {
            scheduler.schedule(1000,[this](LocalTaskContext&){setVisible(false);}) // Dive Bomb visual (refused): hidden
                     .schedule(5000,[this](LocalTaskContext&){doDiveBomb();});
        }
    }
    void updateAI(uint32_t diff) override {
        transition.update(diff);
        if(berserkTimer){if(berserkTimer<=diff){berserkTimer=0;doCastSelf(kBerserk,true);}else berserkTimer-=diff;}
        scheduler.update(diff);
        if(!updateVictim())return;
        if(casting())return;
        if(!noMelee)doMeleeAttackIfReady();
    }
};
