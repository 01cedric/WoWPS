// Black Temple part 4 boss ports (AzerothCore 4e80596 boss_illidan.cpp): Illidan Stormrage with Akama's intro and
// door, the Illidari Elite, the Blades and Flames of Azzinoth, the Parasitic Shadowfiends, the Shadow Demons, Maiev Shadowsong
// with her Cage Trap and the outro. Included by local_creature_ai.inc (Impl scope) after local_boss_ports_bt3.inc, whose
// bt3PlayersNear / bt3Creature helpers it uses. The instance's doors (186261 / 186262 with DATA_ILLIDAN_STORMRAGE) and boss
// states come from the generated instance tables; the gate 185905 (DATA_AKAMA_ILLIDAN, DOOR_TYPE_PASSAGE) is not in them, so
// Akama's port opens it.

static constexpr uint32_t kLocalIllidanStormrage=22917,kLocalAkamaIllidan=23089,kLocalMaievIllidan=23197,
    kLocalBladeOfAzzinoth=22996,kLocalFlameOfAzzinoth=22997,kLocalParasiticShadowfiend=23498,kLocalShadowDemon=23375,
    kLocalIllidanDbTarget=23070,kLocalDemonFire=23069,kLocalFlameCrashNpc=23336,kLocalBlazeNpc=23259,kLocalIllidariElite=23226,
    kLocalSpiritOfUdalo=23410,kLocalSpiritOfOlum=23411,kLocalIllidanDoorTrigger=23412,kLocalCageTrapTrigger=23304;
static constexpr uint32_t kLocalBtDataAkamaIllidan=8,kLocalBtDataIllidan=9,kLocalBtDataCouncil=7;
static constexpr uint32_t kLocalIllidanGate=185905;

/// 4.1541 me->m_Events for the Illidan ports: offset events in groups that run beside the TaskScheduler (a scheduler
/// CancelAll leaves them) and while the creature is out of combat.
struct IllidanEvents {
    struct Ev { uint32_t ms; uint8_t group; std::function<void()> fn; };
    std::vector<Ev> list;
    void add(uint32_t ms,std::function<void()> fn,uint8_t group=0){list.push_back({ms,group,std::move(fn)});}
    void cancelGroup(uint8_t group){std::erase_if(list,[&](const Ev& e){return e.group==group;});}
    void killAll(){list.clear();}
    void tick(uint32_t diff) {
        std::vector<std::function<void()>> due;
        for(auto it=list.begin();it!=list.end();) {
            if(it->ms<=diff){due.push_back(std::move(it->fn));it=list.erase(it);}
            else{it->ms-=diff;++it;}
        }
        for(auto& f:due)f();
    }
};

/// 4.1541 Unit::SetStandState / UNIT_NPC_EMOTESTATE on the creature's own fields.
static void illidanStand(LocalRealmNpc& m,uint8_t state) {
    if(!m.npcBytes1Set){const auto* addon=localCreatureAddon(m.spawnId,m.entry);m.npcBytes1=addon?addon->standState:0u;m.npcBytes1Set=true;}
    m.npcBytes1=(m.npcBytes1&~0xFFu)|state;
}
static void illidanEmoteState(LocalRealmNpc& m,uint32_t emote){m.npcEmoteState=emote;m.npcEmoteStateSet=true;}
/// 4.1541 the living characters of an instance within a radius of a character (an area around a hit character).
std::vector<LocalRealmPlayer*> illidanPlayersNear(const LocalRealmPlayer& around,float radius,const std::vector<LocalRealmPlayer*>& players) {
    std::vector<LocalRealmPlayer*> out;
    for(auto* p:players)if(p&&!p->dead&&p->health&&p->mapId==around.mapId&&p->instanceId==around.instanceId&&
                             distance2(p->x,p->y,p->z,around.x,around.y,around.z)<=radius*radius)out.push_back(p);
    return out;
}

static constexpr float kIllidanEyeBeamPos[8][3]={
    {639.97f,301.63f,354.0f},{658.83f,265.10f,354.0f},{656.86f,344.07f,354.0f},{640.70f,310.47f,354.0f},
    {706.22f,273.26f,354.0f},{717.55f,328.33f,354.0f},{718.06f,286.08f,354.0f},{705.92f,337.14f,354.0f}};
static constexpr float kIllidanAirHoverPos[4][3]={
    {658.83f,265.10f,356.0f},{706.22f,273.26f,356.0f},{705.92f,337.14f,356.0f},{656.86f,344.07f,356.0f}};
static constexpr float kIllidanTakeoff[3]={727.6356f,305.62753f,359.1486f};
static constexpr float kIllidanLand[4]={676.648f,304.76074f,354.18906f,6.230825424194335937f};
static constexpr float kIllidanRoomCenter[3]={676.021f,305.455f,353.582f};
static constexpr float kIllidanBlades[2][2]={{676.226013f,325.230988f},{678.059998f,285.220001f}};

// ---------------------------------------------------------------- 4.1541 Black Temple: Illidan Stormrage

// port 22917 boss_illidan_stormrage Outland/BlackTemple/boss_illidan.cpp
/// 4.1541 boss_illidan_stormrage (BossAI, DATA_ILLIDAN_STORMRAGE). Reset: immune to characters and creatures, kneeling, Dual
/// Wield, the glaives; health checks at 90 % (the minion line, Akama's ACTION_AKAMA_MINIONS), 65 % (liftoff) and 30 % (the
/// Maiev scene: back from the demon form, Shadow Prison). ACTION_START_EVENT (Akama facing him): stands, his lines at 2.21 s /
/// 26.95 s / 39.71 s with the question emotes, at 43.37 s the immunities go and he is in combat with the zone. Engaged: Akama
/// attacks him, Berserk at 25 min. Phase 1: Flame Crash at the victim 25-30 s then every 26-35 s, Draw Soul every 32 s,
/// Parasitic Shadowfiend at a random target within 100 yd 25-30 s, the taunt line 30-60 s. Liftoff: passive, not selectable,
/// Clear All Debuffs, faces 2.84, the takeoff line at 3.64 s, flies to the takeoff point at 7.29 s; there the flames line,
/// the glaives thrown (1.21 s / 2.43 s, unarmed) and at 3.09 s the flying phase: Fireball at a random character every 2.4 s
/// while it goes out; Eye Blast at 25-45 s (its line, the beam target walking from one beam point to the opposite one, and
/// 20 s later he hovers to another air point and the flying phase starts again); every 3 s from 5 s: no character within
/// 150 yd evades, no living Flame of Azzinoth lands him: the blades return, glaives at 1.215 s, at 6.095 s threat reset,
/// selectable, aggressive and the landing phase (phase 1 with Agonizing Flames every 24 s from 25 s and the demon transform
/// every 60 s), Hit Chance at 7.305 s. Demon transform: passive, rooted, threat reset, the morph line at 2.63 s, 12.23 s later
/// the demon phase: Shadow Demons at 30 s / every 100 s, Shadow Blast at the victim 1-2.5 s / 2.5 s, Flame Burst 7 s /
/// 19.5 s, and 60 s later back (the Maiev or the landing phase, threat reset). Shadow Prison (30 %): in cutscene, passive and
/// not selectable; the question emote 1.2 s, the line 1.43 s, Maiev at 10.94 s, the confront line 19.49 s, ready stance
/// 23.08 s, at 32.83 s the Maiev phase: the landing phase, Frenzy with its line at 40 s / 100 s, Cage Trap at Maiev 30 s /
/// 45 s. Caged: Frenzy goes, the cage 15 s, then the demon transform. A killing blow leaves him at 1 health: Maiev's and
/// Akama's endings (Akama's again 1 s later), rooted, Clear All Debuffs, Death, non-attackable, the defeat line at 7.49 s, and
/// at 25.53 s he dies. Evade (not in a cutscene): Akama and he despawn. He never attacks Akama or Maiev.
/// Deviations: Flame Crash (40832: an area at the victim, refused) is the port's - 925 fire damage to each character within
/// 10 yd of the victim and the Flame Crash ground creature 23336 for 120 s at its spot. Draw Soul (40904, spell script) is the
/// port's: 4500 shadow damage to each character in a 90 degree cone in front within 100 yd, each hit healing him 100000 (the
/// script's 40903). Parasitic Shadowfiend (41917, aura script) is the port's: 3000 shadow damage every 2 s for 10 s, and when
/// it ends (or the character dies) two Parasitic Shadowfiends at the character unless in the Shadow Prison scene. Throw
/// Glaive (39635 / 39849, spell script; 41466 summons) is the port's two Blades of Azzinoth at their places. Eye Blast (39908,
/// a C++ special case) is the port's: while the beam target walks, a Demon Fire 23069 (its aura 40029) every second at its
/// spot for 60 s; no beam visual. Flame Burst (41126 / 41131) is the port's: each character takes 3238 fire damage for every
/// character (itself included) within 5 yd of it. Summon Shadow Demon (41117 / 41118 / 41119 / 41120) is the port's four
/// Shadow Demons 5 yd in front, behind, right and left. Shadow Prison (40647, spell script) is not cast: the characters are
/// not stunned or immune; he is non-attackable during the scene instead. The demon transform auras (40511 / 40398, aura
/// scripts) are the port's timers: unarmed at 1.25 s, Demon Form (40506) at 4.25 s, Demon Transform 3 (40510) at 7.25 s;
/// their stuns are the root and passive state. Cage Trap (40693, refused) is the port's call to Maiev (she moves to a random
/// point within 40 yd of him facing him and places the trap); the cage (40760, aura script) is Caged (40695) itself for 15 s
/// without the eight cage visuals 40696-40703. Summon Maiev (40403) is the port's own summon 15 yd away so the summon
/// handling runs. Dark Barrage (40585) is never cast at the pin and is not carried. Hover / disable gravity, the sheath
/// states and the liftoff / land emotes are not shown.
struct PortIllidanStormrage : LocalBossAI {
    enum : int32_t { kActionStart=1, kActionLiftoff=2, kActionCaged=3, kActionPrison=4, kActionDie=5, kActionDemon=6, kActionDemonBack=7 };
    enum : uint8_t { kSayMinion=0, kSayKill=1, kSayTakeoff=2, kSaySummonFlames=3, kSayEyeBlast=4, kSayMorph=5, kSayTaunt=7,
        kSayDuplicity=8, kSayUnconvinced=9, kSayPrepared=10, kSayShadowPrison=11, kSayConfrontMaiev=12, kSayFrenzy=13, kSayDefeated=14 };
    enum : uint32_t { kDualWield=42459, kBerserk=45078, kEmoteTalkQuestion=41616, kClearAllDebuffs=34098, kHitChance=43689,
        kFlameCrash=40832, kDrawSoul=40904, kParasite=41917, kParasiteTrigger=41914, kFireball=40598, kAgonizingFlames=40932,
        kDemonTransform3=40510, kDemonForm=40506, kShadowBlast=41078, kFlameBurst=41131, kFrenzy=40683, kDeath=41218,
        kCaged=40695, kGlaiveReturns=39873 };
    enum : uint8_t { kGroupBerserk=1, kGroupFlying=2, kGroupDemon=3 };
    enum : uint32_t { kPhaseInitial=1, kPhaseFlying=2, kPhaseLanding=3, kPhaseDemon=4, kPhaseMaiev=5 };
    enum : uint32_t { kPointTakeoff=1, kPointHover=2, kPointLand=3 };
    struct Parasite { uint64_t player; uint32_t spell; uint32_t ticks; uint32_t ms; };
    IllidanEvents ev;
    std::vector<Parasite> parasites;
    bool dying=false,inCutscene=false,prison=false,demonForm=false,flying=false;
    uint8_t beamPosId=0;
    uint64_t beamTarget=0;
    uint32_t beamMs=0;
    using LocalBossAI::LocalBossAI;
    LocalRealmNpc* akama(){return g.bt3Creature(me().mapId,me().instanceId,kLocalAkamaIllidan);}
    LocalRealmNpc* maiev() {
        for(const uint64_t id:summons)if(auto* m=creatureUnit(id);m&&m->entry==kLocalMaievIllidan&&!m->npcUnsummoned)return m;
        return nullptr;
    }
    void glaives(bool on){me().npcEquipSet=!on;if(!on)me().npcEquipOverride={0u,0u,0u};} // LoadEquipment(GLAIVES / UNARMED)
    void reset() override {
        LocalBossAI::reset();
        ev.cancelGroup(kGroupBerserk);ev.cancelGroup(kGroupFlying);ev.cancelGroup(kGroupDemon);
        dying=inCutscene=prison=demonForm=flying=false;
        parasites.clear();beamTarget=0;beamMs=0;
        beamPosId=uint8_t(urand(0,3));
        setUnitFlag(kLocalUnitFlagNotSelectable|kLocalUnitFlagNonAttackable,false);
        setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,true);
        doCastSelf(kDualWield,true);
        glaives(true);
        illidanStand(me(),8); // UNIT_STAND_STATE_KNEEL
        setCombatMovement(true);
        setReactState(2);
        scheduleHealthCheck({90},[this]{
            talk(kSayMinion);
            if(auto* a=akama())doActionOf(*a,1); // ACTION_AKAMA_MINIONS
        });
        scheduleHealthCheck({65},[this]{scheduler.cancelAll();doAction(kActionLiftoff);});
        scheduleHealthCheck({30},[this]{
            scheduler.cancelAll();
            if(demonForm)doAction(kActionDemonBack);
            ev.cancelGroup(kGroupDemon);
            doAction(kActionPrison);
        });
    }
    void doAction(int32_t param) override {
        scheduler.cancelAll();
        switch(param) {
            case kActionStart:
                illidanStand(me(),0);
                ev.add(2210,[this]{talk(kSayDuplicity);});
                for(const uint32_t t:{5670u,8100u,11750u,29980u})ev.add(t,[this]{g.npcHandleEmote(me(),6,players());}); // EMOTE_ONESHOT_QUESTION
                ev.add(26950,[this]{talk(kSayUnconvinced);});
                ev.add(39710,[this]{talk(kSayPrepared);});
                ev.add(43370,[this]{setUnitFlag(kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);setInCombatWithZone();});
                break;
            case kActionLiftoff:
                setReactState(0);
                flying=true;
                stopMoving();
                doCastSelf(kClearAllDebuffs,true);
                setFacing(2.837961435317993164f);
                setUnitFlag(kLocalUnitFlagNotSelectable,true);
                ev.add(3640,[this]{talk(kSayTakeoff);});
                ev.add(7290,[this]{movePoint(kPointTakeoff,kIllidanTakeoff[0],kIllidanTakeoff[1],kIllidanTakeoff[2]);});
                break;
            case kActionPrison:
                inCutscene=prison=true;
                setReactState(0);
                stopMoving();
                setUnitFlag(kLocalUnitFlagNotSelectable|kLocalUnitFlagNonAttackable,true); // Shadow Prison's immunity (see the deviations)
                ev.add(1200,[this]{doCastSelf(kEmoteTalkQuestion);});
                ev.add(1430,[this]{talk(kSayShadowPrison);});
                ev.add(10940,[this]{ // SPELL_SUMMON_MAIEV
                    const float a=float(urand(0,6283))/1000.f;
                    summon(kLocalMaievIllidan,me().x+15.f*std::cos(a),me().y+15.f*std::sin(a),me().z,a+3.14159265f,kLocalSummonManual,0);
                });
                ev.add(19490,[this]{talk(kSayConfrontMaiev);});
                ev.add(23080,[this]{illidanEmoteState(me(),333);}); // EMOTE_STATE_READY1H
                ev.add(32830,[this]{
                    setUnitFlag(kLocalUnitFlagNotSelectable|kLocalUnitFlagNonAttackable,false);
                    prison=false;
                    setReactState(2);
                    scheduleAbilities(kPhaseMaiev);
                    inCutscene=false;
                });
                break;
            case kActionDemon:
                setReactState(0);
                stopMoving();
                setCombatMovement(false);
                resetAllThreat();
                ev.add(1250,[this]{glaives(false);},kGroupDemon); // 40511's tick: 40398, unarmed
                ev.add(4250,[this]{demonForm=true;doCastSelf(kDemonForm,true);},kGroupDemon); // 40398's first tick
                ev.add(7250,[this]{doCastSelf(kDemonTransform3,true);},kGroupDemon); // its second tick
                ev.add(2630,[this]{talk(kSayMorph);});
                ev.add(12230,[this]{setReactState(2);scheduleAbilities(kPhaseDemon);},kGroupDemon);
                break;
            case kActionDemonBack:
                setReactState(2);
                setCombatMovement(true);
                removeAurasDueToSpell(kDemonTransform3);
                removeAurasDueToSpell(kDemonForm);
                demonForm=false;
                glaives(true);
                break;
            case kActionCaged:
                removeAurasDueToSpell(kFrenzy);
                doCastSelf(kCaged,true);
                ev.add(15000,[this]{doAction(kActionDemon);},kGroupDemon);
                break;
            case kActionDie:
                ev.cancelGroup(kGroupDemon);
                if(demonForm)doAction(kActionDemonBack);
                dying=true;
                if(auto* m=maiev())doActionOf(*m,1); // ACTION_MAIEV_ENDING
                if(auto* a=akama())doActionOf(*a,2); // ACTION_AKAMA_ENDING
                ev.add(1000,[this]{if(auto* a=akama())doActionOf(*a,2);});
                stopMoving();
                setCombatMovement(false);
                doCastSelf(kClearAllDebuffs,true);
                doCastSelf(kDeath,true);
                setUnitFlag(kLocalUnitFlagNonAttackable,true);
                ev.add(7490,[this]{talk(kSayDefeated);});
                ev.add(25530,[this]{g.killNpcByNpc(me(),me(),players());});
                break;
            default:break;
        }
    }
    void faceRoomCenter(){setFacing(std::atan2(kIllidanRoomCenter[1]-me().y,kIllidanRoomCenter[0]-me().x));}
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint)return;
        if(id==kPointTakeoff) {
            faceRoomCenter();
            talk(kSaySummonFlames);
            ev.add(2430,[this]{ // SPELL_THROW_GLAIVE (and 39849 1.22 s before): the two blades
                for(const auto& b:kIllidanBlades)summon(kLocalBladeOfAzzinoth,b[0],b[1],kIllidanRoomCenter[2],0.f,kLocalSummonManual,0);
                glaives(false);
            });
            ev.add(3090,[this]{scheduleAbilities(kPhaseFlying);});
        } else if(id==kPointHover) {
            scheduler.cancelAll();
            scheduleAbilities(kPhaseFlying);
        } else if(id==kPointLand) {
            for(const uint64_t s:summons)if(auto* b=creatureUnit(s);b&&b->entry==kLocalBladeOfAzzinoth&&!b->dead)doActionOf(*b,2); // ACTION_RETURN_BLADE
            ev.add(1215,[this]{glaives(true);});
            ev.add(6095,[this]{
                resetAllThreat();
                flying=false;
                setUnitFlag(kLocalUnitFlagNotSelectable,false);
                setReactState(2);
                scheduleAbilities(kPhaseLanding);
            });
            ev.add(7305,[this]{doCastSelf(kHitChance,true);});
        }
    }
    void cycleBeamPos(){uint8_t n;do n=uint8_t(urand(0,3));while(n==beamPosId);beamPosId=n;}
    bool flamesAlive() {
        return std::any_of(summons.begin(),summons.end(),[&](uint64_t id){const auto* m=g.npc(id);return m&&m->entry==kLocalFlameOfAzzinoth&&!m->dead&&!m->npcUnsummoned;})||
            !creaturesWithEntryInRange(kLocalFlameOfAzzinoth,200.f).empty();
    }
    void scheduleLanding() {
        scheduleTimedEvent(25000,30000,[this]{flameCrash();},26000,35000);
        scheduleTimedEvent(32000,32000,[this]{drawSoul();},32000);
        scheduleTimedEvent(25000,30000,[this]{
            if(const uint64_t t=selectTarget(Select::Random,0,100.f,true))startParasite(t,kParasite);
        },25000,30000);
    }
    void scheduleAbilities(uint32_t phase) {
        switch(phase) {
            case kPhaseInitial:
                scheduleLanding();
                scheduleTimedEvent(30000,60000,[this]{talk(kSayTaunt);},30000,60000); // custom from SunwellCore at the pin
                break;
            case kPhaseFlying:
                faceRoomCenter();
                scheduler.schedule(0,[this](LocalTaskContext& c){
                    if(doCastRandomTarget(kFireball,0,50000.f,true,false,true))c.repeat(2400); // not repeated once Eye Blast interrupts
                });
                scheduler.schedule(25000,45000,[this](LocalTaskContext&){
                    interruptNonMeleeSpells();
                    talk(kSayEyeBlast);
                    const auto& from=kIllidanEyeBeamPos[beamPosId];
                    const auto& to=kIllidanEyeBeamPos[beamPosId+4];
                    if(auto* t=summon(kLocalIllidanDbTarget,from[0],from[1],from[2],0.f,kLocalSummonTimed,30000)) {
                        g.npcMovePoint(*t,0,to[0],to[1],to[2]);
                        beamTarget=t->guid;beamMs=0; // SPELL_EYE_BLAST at the target (JustSummoned)
                    }
                    ev.add(20000,[this]{
                        scheduler.cancelAll();
                        interruptNonMeleeSpells();
                        beamTarget=0;
                        cycleBeamPos();
                        movePoint(kPointHover,kIllidanAirHoverPos[beamPosId][0],kIllidanAirHoverPos[beamPosId][1],kIllidanAirHoverPos[beamPosId][2]);
                    },kGroupFlying);
                });
                scheduler.schedule(5000,[this](LocalTaskContext& c){
                    if(g.bt3PlayersNear(me(),150.f,players()).empty()){enterEvadeMode();return;}
                    if(!flamesAlive()) {
                        interruptNonMeleeSpells();
                        ev.cancelGroup(kGroupFlying);
                        beamTarget=0;
                        movePoint(kPointLand,kIllidanLand[0],kIllidanLand[1],kIllidanLand[2]);
                        scheduler.cancelAll();
                    } else c.repeat(3000);
                });
                break;
            case kPhaseLanding:
                scheduler.cancelAll();
                scheduleLanding();
                scheduleTimedEvent(25000,25000,[this]{doCastSelf(kAgonizingFlames);},24000);
                scheduleTimedEvent(60000,60000,[this]{if(!inCutscene)doAction(kActionDemon);},60000);
                break;
            case kPhaseDemon:
                scheduler.cancelAll();
                scheduleTimedEvent(30000,30000,[this]{shadowDemons();},100000);
                scheduleTimedEvent(1000,2500,[this]{doCastVictim(kShadowBlast);},2500);
                scheduleTimedEvent(7000,7000,[this]{flameBurst();},19500);
                ev.add(60000,[this]{
                    doAction(kActionDemonBack);
                    scheduleAbilities(maiev()?kPhaseMaiev:kPhaseLanding);
                    resetAllThreat();
                });
                break;
            case kPhaseMaiev:
                scheduleAbilities(kPhaseLanding);
                scheduleTimedEvent(40000,40000,[this]{talk(kSayFrenzy);doCastSelf(kFrenzy,true);},100000);
                scheduleTimedEvent(30000,30000,[this]{if(auto* m=maiev())doActionOf(*m,10);},45000); // SPELL_CAGE_TRAP at Maiev
                break;
            default:break;
        }
    }
    /// SPELL_FLAME_CRASH at the victim (see the deviations).
    void flameCrash() {
        auto* v=playerUnit(victim());
        if(!v)return;
        for(auto* p:g.illidanPlayersNear(*v,10.f,players()))g.npcAuraDamage(me(),*p,kFlameCrash,4,925,players(),false);
        summon(kLocalFlameCrashNpc,v->x,v->y,v->z,0.f,kLocalSummonTimed,120000);
    }
    /// SPELL_DRAW_SOUL: the cone in front, each hit heals him (spell_illidan_draw_soul / 40903).
    void drawSoul() {
        for(auto* p:g.bt3PlayersNear(me(),100.f,players())) {
            float diff=std::atan2(p->y-me().y,p->x-me().x)-me().orientation;
            while(diff>3.14159265f)diff-=6.2831853f;
            while(diff<-3.14159265f)diff+=6.2831853f;
            if(std::fabs(diff)>3.14159265f/4.f)continue;
            g.npcAuraDamage(me(),*p,kDrawSoul,32,4500,players(),false);
            me().health=uint32_t(std::min<uint64_t>(me().maxHealth,uint64_t(me().health)+100000u));
        }
    }
    /// SPELL_PARASITIC_SHADOWFIEND / the shadowfiend's 41914 (see the deviations).
    void startParasite(uint64_t player,uint32_t spell) {
        if(hasParasite(player))return;
        parasites.push_back({player,spell,0,2000});
    }
    bool hasParasite(uint64_t player) const {return std::any_of(parasites.begin(),parasites.end(),[&](const Parasite& x){return x.player==player;});}
    void tickParasites(uint32_t diff) {
        std::vector<uint64_t> ended;
        for(auto it=parasites.begin();it!=parasites.end();) {
            auto* p=playerUnit(it->player);
            if(!p||p->dead||!p->health){if(p)ended.push_back(p->guid);it=parasites.erase(it);continue;}
            if(it->ms>diff){it->ms-=diff;++it;continue;}
            it->ms=2000;++it->ticks;
            g.npcAuraDamage(me(),*p,it->spell,32,3000,players(),false);
            if(it->ticks>=5){ended.push_back(it->player);it=parasites.erase(it);}else ++it;
        }
        for(const uint64_t id:ended) { // AfterEffectRemove: SPELL_SUMMON_PARASITIC_SHADOWFIENDS unless in the Shadow Prison
            if(prison||!engaged())continue;
            float x=0,y=0,z=0;
            if(!unitPosition(id,x,y,z))continue;
            for(uint32_t k=0;k<2;++k)summon(kLocalParasiticShadowfiend,x+float(k)*1.f,y,z,0.f,kLocalSummonTimedOrDead,21000);
        }
    }
    /// SPELL_FLAME_BURST / 41131 (see the deviations).
    void flameBurst() {
        const auto all=g.bt3PlayersNear(me(),50000.f,players());
        for(auto* src:all)for(auto* p:g.illidanPlayersNear(*src,5.f,players()))g.npcAuraDamage(me(),*p,kFlameBurst,4,3238,players(),false);
    }
    /// SPELL_SUMMON_SHADOW_DEMON and its chain (41118 / 41119 / 41120): front, back, right, left at 5 yd.
    void shadowDemons() {
        for(const float off:{0.f,3.14159265f,-3.14159265f/2.f,3.14159265f/2.f}) {
            const float a=me().orientation+off;
            summon(kLocalShadowDemon,me().x+5.f*std::cos(a),me().y+5.f*std::sin(a),me().z,a,kLocalSummonCorpseTimed,10000);
        }
    }
    void tickBeam(uint32_t diff) {
        if(!beamTarget)return;
        auto* t=creatureUnit(beamTarget);
        if(!t||t->npcUnsummoned){beamTarget=0;return;}
        if(beamMs>diff){beamMs-=diff;return;}
        beamMs=1000;
        summon(kLocalDemonFire,t->x,t->y,t->z,0.f,kLocalSummonTimed,60000);
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        scheduleAbilities(kPhaseInitial);
        if(auto* a=akama())attackStart(*a,me().guid);
        ev.add(25u*60u*1000u,[this]{doCastSelf(kBerserk,true);},kGroupBerserk);
    }
    void enterEvadeMode() override {
        if(inCutscene)return;
        if(auto* a=akama())despawnOrUnsummon(*a);
        LocalBossAI::enterEvadeMode();
        ev.cancelGroup(kGroupBerserk);ev.cancelGroup(kGroupFlying);ev.cancelGroup(kGroupDemon);
        despawnOrUnsummon(me());
    }
    void justSummoned(LocalRealmNpc& s) override {
        summons.push_back(s.guid);
        if(engaged()&&s.entry!=kLocalMaievIllidan&&s.entry!=kLocalIllidanDbTarget&&s.entry!=kLocalDemonFire&&s.entry!=kLocalFlameCrashNpc)doZoneInCombat(&s);
        if(s.entry==kLocalMaievIllidan)setFacing(std::atan2(s.y-me().y,s.x-me().x));
    }
    void killedUnit(uint64_t) override {talk(kSayKill);}
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        if(damage>=me().health) {
            damage=me().health?me().health-1:0;
            if(!dying)doAction(kActionDie);
        }
        if(!dying)LocalBossAI::damageTaken(attacker,damage);
    }
    void justDied(uint64_t killer) override {summons.clear();parasites.clear();LocalBossAI::justDied(killer);}
    void preUpdate(uint32_t diff) override {
        LocalBossAI::preUpdate(diff);
        ev.tick(diff);
    }
    void updateAI(uint32_t diff) override {
        if(engaged()) {
            tickParasites(diff);
            tickBeam(diff);
        }
        // the flying phase and the scenes hold no victim (REACT_PASSIVE) yet keep their timers
        if(engaged()&&(flying||inCutscene||dying)){scheduler.update(diff);return;}
        if(!updateVictim())return;
        if(auto* m=creatureUnit(victim());m&&(m->entry==kLocalAkamaIllidan||m->entry==kLocalMaievIllidan)) // CanAIAttack
            modifyThreatByPercent(m->guid,-100);
        scheduler.update(diff);
        if(casting())return;
        doMeleeAttackIfReady();
    }
};

// port 23089 npc_akama_illidan Outland/BlackTemple/boss_illidan.cpp
/// 4.1541 npc_akama_illidan (ScriptedAI). Reset: aggressive, the gossip unless Illidan is done, Reduced Threat. The Council's
/// end (ACTION_ILLIDARI_COUNCIL_DONE): he teleports to the Council room and walks path 230891, at its end his two Council
/// lines and the gossip. Gossip: no npc flags; the door not open yet - path 230892 to the door: the door line 4.6 s, the
/// failing door spell 8.12 s, his alone line 17.86 s, the spirits of Udalo and Olum 23.93 s (60 s) with their lines at
/// 25.19 s / 31.37 s, the door spells 39.71 s, the door trigger's explosion 50.66 s, DATA_AKAMA_ILLIDAN done at 50.68 s, the
/// salute line 56.955 s, path 230893 at 64.03 s, at its end the betrayer line and the gossip; the door open - he walks to
/// face Illidan, starts Illidan's event there (home here), his lines at 15.4 s / 33.84 s with their emotes. Illidan at 90 %:
/// he evades home and there (Illidan in progress, not dying) turns passive with the ready stance, the minions line at 6.7 s,
/// the exclamation 9.53 s, path 230894 at 14.4 s; at its end rooted and aggressive, ten Illidari Elite at their places that
/// fight him (a million threat each way), one more at a random place for each he kills. In combat: Chain Lightning at the
/// victim 12-18 s / 16-24 s, the healing potion under 20 % every 5-10 s. He cannot die. Illidan's ending: engaged - the
/// summons go, passive; otherwise he walks to the defeated point and then 15 yd from Illidan. ACTION_AKAMA_MAIEV_DESPAWN: his
/// light line, the salute 3.49 s, the despawn spell 8.34 s and he goes 8.74 s.
/// Deviations: Akama Teleport (41077, a spell_target_position teleport) at path 230894's third point is the port's teleport to
/// the path's next point (799.115, 304.432, 319.752). The Council's end is the port watching DATA_ILLIDARI_COUNCIL turn done
/// (the instance script's DoAction(0)). The gate 185905 opens with DATA_AKAMA_ILLIDAN done from the port (it is not in the
/// generated door table). The sheath states and SetRespawnDelay(WEEK) are not carried.
struct PortAkamaIllidan : LocalCreatureAI {
    enum : uint32_t { kDoorOpen=41268, kDoorFail=41271, kDeathswornDoorOpen=41269, kArcaneExplosionVis=35426, kHealingPotion=40535,
        kChainLightning=40536, kReducedThreat=41000, kAkamaDespawn=41242 };
    enum : uint32_t { kPathCouncil1=230891, kPathCouncil2=230892, kPathCouncil3=230893, kPathMinions=230894 };
    enum : uint32_t { kPointFaceIllidan=1, kPointDefeated1=2, kPointDefeated2=3 };
    enum : uint8_t { kSayDoor=0, kSayAlone=1, kSaySalute=2, kSayBetrayer=3, kSayFree=4, kSayTimeHasCome=5, kSayMinions=6, kSayLight=7,
        kSayCouncil1=8, kSayCouncil2=9 };
    static constexpr float kCouncilTeleport[4]={609.772f,308.456f,271.826f,6.1972566f};
    static constexpr float kUdalo[4]={751.4565f,311.01065f,312.18997f,0.f};
    static constexpr float kOlum[4]={751.6437f,297.2233f,312.20825f,6.038839340209960937f};
    static constexpr float kFaceIllidan[3]={745.225f,304.946f,352.98593f};
    static constexpr float kDefeated[3]={753.04553f,369.30273f,353.1165f};
    static constexpr float kMinionPos[10][4]={
        {750.0472f,282.32742f,309.4353f,3.071779489517211914f},{747.0576f,326.42682f,309.06885f,0.0f},
        {754.0332f,325.81363f,310.31952f,2.914699792861938476f},{745.25525f,322.15738f,310.45963f,6.038839340209960937f},
        {748.8422f,288.06195f,310.9782f,1.884955525398254394f},{745.3237f,283.986f,309.2765f,0.628318548202514648f},
        {743.9686f,289.64468f,311.18066f,6.056292533874511718f},{751.08777f,327.6505f,309.45758f,6.17846536636352539f},
        {750.03217f,323.60635f,310.27567f,5.497786998748779296f},{753.8425f,286.56195f,310.9353f,1.029744267463684082f}};
    IllidanEvents ev;
    std::vector<uint64_t> summons;
    bool councilDone=false;
    using LocalCreatureAI::LocalCreatureAI;
    LocalRealmNpc* illidan(){return g.bt3Creature(me().mapId,me().instanceId,kLocalIllidanStormrage);}
    PortIllidanStormrage* illidanAI() {
        auto* i=illidan();
        return i?dynamic_cast<PortIllidanStormrage*>(g.bindAI(*i,players())):nullptr;
    }
    void gossip(bool on){setNpcFlags(on?3u:2u);} // UNIT_NPC_FLAG_GOSSIP on the template's gossip | quest giver
    void despawnAll(){for(const uint64_t id:summons)if(auto* m=creatureUnit(id))despawnOrUnsummon(*m);summons.clear();}
    void openGate(){if(const auto* o=findNearestGameObject(kLocalIllidanGate,200.f))setGoState(o,0);}
    void initializeAI() override {
        councilDone=bossState(kLocalBtDataCouncil)==kLocalBossDone;
        if(bossState(kLocalBtDataAkamaIllidan)==kLocalBossDone)openGate();
        reset();
    }
    void reset() override {
        scheduler.cancelAll();
        ev.killAll();
        setReactState(2);
        gossip(bossState(kLocalBtDataIllidan)!=kLocalBossDone);
        despawnAll();
        doCastSelf(kReducedThreat,true);
        setCombatMovement(true);
    }
    void gossipSelect(uint64_t,uint32_t,uint32_t) override {
        setNpcFlags(0);
        if(bossState(kLocalBtDataAkamaIllidan)!=kLocalBossDone)moveWaypoint(kPathCouncil2,false);
        else movePoint(kPointFaceIllidan,kFaceIllidan[0],kFaceIllidan[1],kFaceIllidan[2]);
    }
    void doAction(int32_t param) override {
        switch(param) {
            case 0: // ACTION_ILLIDARI_COUNCIL_DONE
                nearTeleportTo(kCouncilTeleport[0],kCouncilTeleport[1],kCouncilTeleport[2],kCouncilTeleport[3]);
                gossip(false);
                moveWaypoint(kPathCouncil1,false);
                break;
            case 1: // ACTION_AKAMA_MINIONS
                enterEvadeMode();
                break;
            case 2: // ACTION_AKAMA_ENDING
                if(engaged()){despawnAll();setReactState(0);setCombatMovement(true);}
                else{gossip(false);movePoint(kPointDefeated1,kDefeated[0],kDefeated[1],kDefeated[2]);}
                break;
            case 3: // ACTION_AKAMA_MAIEV_DESPAWN
                talk(kSayLight);
                ev.add(3490,[this]{g.npcHandleEmote(me(),66,players());}); // EMOTE_ONESHOT_SALUTE
                ev.add(8340,[this]{doCastSelf(kAkamaDespawn);});
                ev.add(8740,[this]{despawnOrUnsummon(me());});
                break;
            default:break;
        }
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type==kLocalMotionPoint) {
            if(id==kPointFaceIllidan) {
                if(auto* i=illidan()) {
                    setFacing(std::atan2(i->y-me().y,i->x-me().x));
                    doActionOf(*i,PortIllidanStormrage::kActionStart);
                    setHomeHere();
                }
                ev.add(15400,[this]{talk(kSayFree);});
                ev.add(19440,[this]{g.npcHandleEmote(me(),1,players());}); // EMOTE_ONESHOT_TALK
                ev.add(23080,[this]{g.npcHandleEmote(me(),66,players());});
                ev.add(33840,[this]{talk(kSayTimeHasCome);});
                ev.add(35210,[this]{g.npcHandleEmote(me(),15,players());}); // EMOTE_ONESHOT_ROAR
                ev.add(37640,[this]{g.npcHandleEmote(me(),15,players());illidanEmoteState(me(),333);});
            } else if(id==kPointDefeated1) {
                me().npcWalking=true;
                if(auto* i=illidan()) {
                    const float a=std::atan2(i->y-me().y,i->x-me().x);
                    movePoint(kPointDefeated2,i->x-15.f*std::cos(a),i->y-15.f*std::sin(a),i->z);
                }
            }
        } else if(type==kLocalMotionWaypoint&&me().patrolPathId==kPathMinions&&id==3) {
            nearTeleportTo(799.115f,304.432f,319.752f,3.07178f); // SPELL_AKAMA_TELEPORT (see the deviations)
        }
    }
    void pathEndReached(uint32_t pathId) override {
        switch(pathId) {
            case kPathCouncil1:
                ev.add(200,[this]{talk(kSayCouncil1);});
                ev.add(8000,[this]{talk(kSayCouncil2);gossip(true);});
                break;
            case kPathCouncil2:
                ev.add(4600,[this]{talk(kSayDoor);});
                ev.add(8120,[this]{doCastSelf(kDoorFail);});
                ev.add(17860,[this]{talk(kSayAlone);});
                ev.add(23930,[this]{
                    summon(kLocalSpiritOfUdalo,kUdalo[0],kUdalo[1],kUdalo[2],kUdalo[3],kLocalSummonTimed,60000);
                    summon(kLocalSpiritOfOlum,kOlum[0],kOlum[1],kOlum[2],kOlum[3],kLocalSummonTimed,60000);
                });
                ev.add(25190,[this]{if(auto* u=findNearestCreature(kLocalSpiritOfUdalo,15.f))talkBy(*u,0);});
                ev.add(31370,[this]{if(auto* o=findNearestCreature(kLocalSpiritOfOlum,15.f))talkBy(*o,0);});
                ev.add(39710,[this]{
                    doCastSelf(kDoorOpen);
                    for(const uint32_t e:{kLocalSpiritOfUdalo,kLocalSpiritOfOlum})
                        if(auto* s=findNearestCreature(e,15.f))castSpellBy(*s,s->guid,kDeathswornDoorOpen);
                });
                ev.add(50660,[this]{if(auto* d=findNearestCreature(kLocalIllidanDoorTrigger,15.f))castSpellBy(*d,d->guid,kArcaneExplosionVis);});
                ev.add(50680,[this]{
                    interruptNonMeleeSpells();
                    for(const uint32_t e:{kLocalSpiritOfUdalo,kLocalSpiritOfOlum})if(auto* s=findNearestCreature(e,15.f))g.npcCancelChannelOrCast(*s);
                    setBossState(kLocalBtDataAkamaIllidan,kLocalBossNotStarted);
                    setBossState(kLocalBtDataAkamaIllidan,kLocalBossDone);
                    openGate();
                });
                ev.add(56955,[this]{talk(kSaySalute);});
                ev.add(64030,[this]{moveWaypoint(kPathCouncil3,false);});
                break;
            case kPathCouncil3:
                talk(kSayBetrayer);
                gossip(true);
                break;
            case kPathMinions:
                stopMoving();
                setCombatMovement(false);
                setReactState(2);
                for(const auto& p:kMinionPos)summon(kLocalIllidariElite,p[0],p[1],p[2],p[3],kLocalSummonTimedOutOfCombat,1200);
                break;
            default:break;
        }
    }
    void justReachedHome() override {
        auto* ai=illidanAI();
        if(ai&&bossState(kLocalBtDataIllidan)==kLocalBossInProgress&&!ai->dying) {
            setReactState(0);
            gossip(false);
            illidanEmoteState(me(),333);
            ev.add(6700,[this]{talk(kSayMinions);});
            ev.add(9530,[this]{g.npcHandleEmote(me(),5,players());}); // EMOTE_ONESHOT_EXCLAMATION
            ev.add(14400,[this]{moveWaypoint(kPathMinions,false);});
        }
    }
    void justSummoned(LocalRealmNpc& s) override {
        summons.push_back(s.guid);
        s.npcFlagsOverridden=true;s.npcFlagsOverride=0;
        if(s.entry==kLocalIllidariElite) {
            addThreat(s.guid,1000000);
            attackStart(s,me().guid);
            attackStart(me(),s.guid);
        }
    }
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {std::erase(summons,s.guid);despawnOrUnsummon(s);}
    void killedUnit(uint64_t victim_) override {
        if(auto* m=creatureUnit(victim_);m&&m->entry==kLocalIllidariElite) {
            const auto& p=kMinionPos[urand(0,9)];
            summon(kLocalIllidariElite,p[0],p[1],p[2],p[3],kLocalSummonTimedOutOfCombat,1200);
        }
    }
    void justEngagedWith(uint64_t) override {
        scheduleTimedEvent(12000,18000,[this]{doCastVictim(kChainLightning);},16000,24000);
        scheduleTimedEvent(5000,10000,[this]{if(healthBelowPct(20))doCastSelf(kHealingPotion);},5000,10000);
    }
    void damageTaken(uint64_t,uint32_t& damage) override {if(damage>=me().health)damage=me().health?me().health-1:0;}
    void updateAI(uint32_t diff) override {
        ev.tick(diff);
        if(!councilDone&&bossState(kLocalBtDataCouncil)==kLocalBossDone){councilDone=true;doAction(0);}
        scheduler.update(diff);
        if(!updateVictim())return;
        doMeleeAttackIfReady();
    }
};

// port 23197 npc_maiev_illidan Outland/BlackTemple/boss_illidan.cpp
/// 4.1541 npc_maiev_illidan (ScriptedAI). Summoned: passive, facing Illidan, her appear line 25 ms, the exclamation 2.415 s,
/// the justice line 14.815 s, yes 17.015 s, roar 19.445 s, aggressive 21.92 s, she attacks Illidan (within 15 yd) at
/// 23.095 s. Engaged: Throw Dagger at the victim 7 s / 30 s, Shadow Strike 22 s / 30 s (her taunt line at 50 %), Maiev Down
/// with her line under 20 % (checked every 1.2 s); her timers hold while she is down. She cannot die. Illidan's ending: the
/// outro (passive, out of combat, Maiev Down goes, she walks 15 yd from Illidan), her lines at 1.42 s / 28.55 s / 39.51 s,
/// the teleport visual 41.7 s, at 43.32 s Akama's ACTION_AKAMA_MAIEV_DESPAWN and she goes.
/// Deviations: the Cage Trap hit (SpellHit 40693, refused at Illidan) is the port's action 10: she moves to a random point
/// within 40 yd of Illidan facing him (40693's TELEPORT_UNITS_FACE_CASTER), casts Cage Trap (40694: the trap 185916 and its
/// trigger 23304) and says the trap line. JustExitedCombat's evade is the realm's own.
struct PortMaievIllidan : LocalCreatureAI {
    enum : uint32_t { kMaievDown=40409, kThrowDagger=41152, kShadowStrike=40685, kCageTrapSummon=40694, kTeleportVisual=41236 };
    enum : uint8_t { kSayTaunt=0, kSayAppear=1, kSayJustice=2, kSayTrap=3, kSayDown=4, kSayFinished=5, kSayOutro=6, kSayFarewell=7 };
    IllidanEvents ev;
    bool outro=false;
    using LocalCreatureAI::LocalCreatureAI;
    LocalRealmNpc* illidan(){return g.bt3Creature(me().mapId,me().instanceId,kLocalIllidanStormrage);}
    void reset() override {if(outro)return;scheduler.cancelAll();ev.killAll();}
    void doAction(int32_t param) override {
        if(param==1) { // ACTION_MAIEV_ENDING
            outro=true;
            scheduler.cancelAll();
            setReactState(0);
            resetAllThreat();
            stopMoving();
            removeAurasDueToSpell(kMaievDown);
            me().npcWalking=true;
            if(auto* i=illidan();i&&!withinDist(i->guid,15.f)) {
                const float a=std::atan2(i->y-me().y,i->x-me().x);
                movePoint(3,i->x-15.f*std::cos(a),i->y-15.f*std::sin(a),i->z);
            }
            ev.add(1420,[this]{talk(kSayFinished);});
            ev.add(28550,[this]{talk(kSayOutro);});
            ev.add(39510,[this]{talk(kSayFarewell);});
            ev.add(41700,[this]{doCastSelf(kTeleportVisual);});
            ev.add(43320,[this]{
                if(auto* a=g.bt3Creature(me().mapId,me().instanceId,kLocalAkamaIllidan))doActionOf(*a,3);
                despawnOrUnsummon(me());
            });
        } else if(param==10) { // Illidan's SPELL_CAGE_TRAP (see the deviations)
            auto* i=illidan();
            if(!i)return;
            const float a=float(urand(0,6283))/1000.f,r=float(urand(0,4000))/100.f;
            const float x=i->x+r*std::cos(a),y=i->y+r*std::sin(a);
            nearTeleportTo(x,y,i->z,std::atan2(i->y-y,i->x-x));
            doCastSelf(kCageTrapSummon,true);
            talk(kSayTrap);
        }
    }
    void isSummonedBy(uint64_t summoner) override {
        setReactState(0);
        if(auto* s=creatureUnit(summoner))setFacing(std::atan2(s->y-me().y,s->x-me().x));
        ev.add(25,[this]{talk(kSayAppear);});
        ev.add(2415,[this]{g.npcHandleEmote(me(),5,players());});
        ev.add(14815,[this]{talk(kSayJustice);});
        ev.add(17015,[this]{g.npcHandleEmote(me(),273,players());}); // EMOTE_ONESHOT_YES
        ev.add(19445,[this]{g.npcHandleEmote(me(),15,players());});
        ev.add(21920,[this]{setReactState(2);});
        ev.add(23095,[this]{if(auto* i=findNearestCreature(kLocalIllidanStormrage,15.f))attackStart(me(),i->guid);});
    }
    void justEngagedWith(uint64_t) override {
        scheduleTimedEvent(7000,7000,[this]{doCastVictim(kThrowDagger);},30000);
        scheduleTimedEvent(22000,22000,[this]{doCastVictim(kShadowStrike);if(urand(0,99)<50)talk(kSayTaunt);},30000);
        scheduleTimedEvent(1200,1200,[this]{if(healthBelowPct(20)){talk(kSayDown);doCastSelf(kMaievDown);}},1200);
    }
    void damageTaken(uint64_t,uint32_t& damage) override {if(damage>=me().health)damage=me().health?me().health-1:0;}
    void updateAI(uint32_t diff) override {
        ev.tick(diff);
        if(!unitHasAura(me().guid,kMaievDown))scheduler.update(diff); // UNIT_STATE_STUNNED
        if(outro||!updateVictim())return;
        doMeleeAttackIfReady();
    }
};

// port 23304  smart_scripts (Cage Trap Disturb Trigger)
// port 23304 npc_cage_trap_disturb_trigger smart_scripts (Cage Trap Disturb Trigger)
/// 4.1541 Cage Trap Disturb Trigger's SmartAI (23304): data 1 (a character using the trap 185916) arms it and it goes 20 s
/// later; armed, from 0.5 s every 0.2 s Cage Trap (40761, spell_illidan_cage_trap): Illidan within 4 yd (2D) is caged
/// (ACTION_ILLIDAN_CAGED) and the trigger goes.
/// Deviations: 40761 (spell script) is the port's check; the trap object is not set to just deactivated.
struct PortCageTrapTrigger : LocalCreatureAI {
    bool armed=false;
    uint32_t checkMs=500;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(0);}
    void setData(uint32_t type,uint32_t data) override {
        if(type!=1||data!=1||armed)return;
        armed=true;checkMs=500;
        scheduler.schedule(20000,[this](LocalTaskContext&){despawnOrUnsummon(me());});
    }
    void updateAI(uint32_t diff) override {
        scheduler.update(diff);
        if(!armed)return;
        if(checkMs>diff){checkMs-=diff;return;}
        checkMs=200;
        auto* i=findNearestCreature(kLocalIllidanStormrage,10.f);
        if(!i||i->dead)return;
        const float dx=i->x-me().x,dy=i->y-me().y;
        if(dx*dx+dy*dy>=16.f)return;
        armed=false;
        doActionOf(*i,PortIllidanStormrage::kActionCaged);
        despawnOrUnsummon(me());
    }
};

// port 23498 npc_parasitic_shadowfiend Outland/BlackTemple/boss_illidan.cpp
/// 4.1541 npc_parasitic_shadowfiend (ScriptedAI). Summoned: defensive, and every 2.4 s aggressive and in combat with the zone.
/// It attacks only characters without the parasite; it goes when it evades.
/// Deviations: its passive's proc (41913 triggering 41914 on a melee hit, spell script) is the port's: its swing at a victim
/// without the parasite gives Illidan's port the parasite (3000 shadow damage every 2 s for 10 s, two new shadowfiends when it
/// ends) and the shadowfiend goes (41914's EFFECT_1); misses are not told apart.
struct PortParasiticShadowfiend : LocalCreatureAI {
    using LocalCreatureAI::LocalCreatureAI;
    PortIllidanStormrage* illidanAI() {
        auto* i=g.bt3Creature(me().mapId,me().instanceId,kLocalIllidanStormrage);
        return i?dynamic_cast<PortIllidanStormrage*>(g.bindAI(*i,players())):nullptr;
    }
    void isSummonedBy(uint64_t) override {
        setReactState(1); // REACT_DEFENSIVE
        scheduler.schedule(2400,[this](LocalTaskContext& c){setReactState(2);setInCombatWithZone();c.repeat();});
    }
    void enterEvadeMode() override {despawnOrUnsummon(me());}
    void updateAI(uint32_t diff) override {
        scheduler.update(diff);
        if(!updateVictim())return;
        auto* ai=illidanAI();
        const uint64_t v=victim();
        if(!playerUnit(v)||(ai&&ai->hasParasite(v))){modifyThreatByPercent(v,-100);return;} // CanAIAttack
        if(ai&&attackReady()&&withinMeleeRange(v)) {
            ai->startParasite(v,PortIllidanStormrage::kParasiteTrigger);
            doMeleeAttackIfReady();
            despawnOrUnsummon(me());
            return;
        }
        doMeleeAttackIfReady();
    }
};

// port 22996 npc_blade_of_azzinoth Outland/BlackTemple/boss_illidan.cpp
/// 4.1541 npc_blade_of_azzinoth (ScriptedAI): non-attackable and not selectable. Summoned: passive, in combat with the zone and
/// 2.7 s later the Flame of Azzinoth. ACTION_RETURN_BLADE: Glaive Returns at Illidan, invisible 10 ms later and gone at 2.02 s.
/// Deviations: Summon Tear of Azzinoth (39855) is the port's own summon 5 yd away so the flame is known; the tear channel
/// (39857, aura script) is the port's check every second: the flame more than 30 yd (2D) from the blade casts Uncaged Wrath
/// (39869) on itself and the check ends. The spawn sound 11689 and the channel visual are not played.
struct PortBladeOfAzzinoth : LocalCreatureAI {
    enum : uint32_t { kUncagedWrath=39869 };
    IllidanEvents ev;
    uint64_t flame=0;
    uint32_t tearMs=1000;
    using LocalCreatureAI::LocalCreatureAI;
    void initializeAI() override {setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagNotSelectable,true);}
    void reset() override {}
    void isSummonedBy(uint64_t) override {
        setReactState(0);
        setInCombatWithZone();
        ev.add(2700,[this]{
            const float a=float(urand(0,6283))/1000.f;
            if(auto* f=summon(kLocalFlameOfAzzinoth,me().x+5.f*std::cos(a),me().y+5.f*std::sin(a),me().z,a,kLocalSummonCorpseTimed,2000))flame=f->guid;
        });
    }
    void doAction(int32_t param) override {
        if(param!=2)return; // ACTION_RETURN_BLADE
        if(auto* i=findNearestCreature(kLocalIllidanStormrage,100.f))doCast(i->guid,PortIllidanStormrage::kGlaiveReturns,true);
        ev.add(10,[this]{me().displayId=11686;}); // MODEL_INVISIBLE
        ev.add(2020,[this]{despawnOrUnsummon(me());});
    }
    void updateAI(uint32_t diff) override {
        ev.tick(diff);
        if(!flame)return;
        if(tearMs>diff){tearMs-=diff;return;}
        tearMs=1000;
        auto* f=creatureUnit(flame);
        if(!f||f->dead){flame=0;return;}
        const float dx=f->x-me().x,dy=f->y-me().y;
        if(dx*dx+dy*dy>30.f*30.f){castSpellBy(*f,f->guid,kUncagedWrath,true);flame=0;}
    }
};

// port 22997 npc_flame_of_azzinoth Outland/BlackTemple/boss_illidan.cpp
/// 4.1541 npc_flame_of_azzinoth (ScriptedAI). Summoned: the nearest blade within 15 yd, defensive and 2.02 s later aggressive
/// in combat with the zone. Engaged: Charge at a random character more than 25 yd (2D) from both blade places at 10 s, then
/// every 5-20 s; Flame Blast at the victim 10-20 s / 15-20 s and 1 s later Blaze at the victim's spot (the Blaze creature
/// passive, unmoving, with Blaze 40610).
/// Deviations: Blaze (40637, cast by the victim on itself) is the port's summon of the Blaze creature 23259 for 60 s at the
/// victim's spot; the corpse delay of 2 s is the summon's corpse time.
struct PortFlameOfAzzinoth : LocalCreatureAI {
    enum : uint32_t { kBlazeEffect=40610, kFlameBlast=40631, kCharge=42003 };
    IllidanEvents ev;
    uint64_t blade=0;
    using LocalCreatureAI::LocalCreatureAI;
    void isSummonedBy(uint64_t) override {
        if(auto* b=findNearestCreature(kLocalBladeOfAzzinoth,15.f))blade=b->guid;
        setReactState(1);
        ev.add(2020,[this]{setReactState(2);setInCombatWithZone();});
    }
    void justEngagedWith(uint64_t) override {
        scheduleTimedEvent(10000,10000,[this]{
            std::vector<uint64_t> list;
            for(const auto& e:me().threat) {
                auto* p=playerUnit(e.guid);
                if(!p||p->dead)continue;
                bool far=true;
                for(const auto& b:kIllidanBlades){const float dx=p->x-b[0],dy=p->y-b[1];if(dx*dx+dy*dy<=25.f*25.f)far=false;}
                if(far)list.push_back(p->guid);
            }
            if(!list.empty())doCast(list[urand(0,uint32_t(list.size()-1))],kCharge);
        },5000,20000);
        scheduleTimedEvent(10000,20000,[this]{
            doCastVictim(kFlameBlast);
            ev.add(1000,[this]{
                if(auto* v=playerUnit(victim()))
                    if(auto* b=summon(kLocalBlazeNpc,v->x,v->y,v->z,0.f,kLocalSummonTimed,60000)) {
                        b->npcReactState=0;
                        castSpellBy(*b,b->guid,kBlazeEffect,true);
                    }
            });
        },15000,20000);
    }
    void justSummoned(LocalRealmNpc& s) override {if(s.entry==kLocalBlazeNpc)s.npcReactState=0;}
    void updateAI(uint32_t diff) override {
        ev.tick(diff);
        scheduler.update(diff);
        if(!updateVictim())return;
        doMeleeAttackIfReady();
    }
};

// port 23375  smart_scripts (Shadow Demon)
// port 23375 npc_shadow_demon smart_scripts (Shadow Demon)
/// 4.1541 the Shadow Demon's SmartAI (23375): passive; Find Target (41081) picks a character - a million threat, it walks to
/// it and Paralyzes it; at the character, Found Target (41082, spell_illidan_found_target): within 2 yd Consume Soul (41080,
/// an instant kill) and Find Target again.
/// Deviations: Found Target / Consume Soul and Paralyze (41082 / 41080 / 41083, refused) are the port's: it follows a random
/// living character of the instance, kills it (Consume Soul's shadow damage of four times its maximum health) once within
/// 2 yd and picks the next; the character is not paralysed.
struct PortShadowDemonIllidan : LocalCreatureAI {
    enum : uint32_t { kConsumeSoul=41080 };
    uint64_t target=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(0);target=0;}
    void findTarget() {
        const auto list=g.bt3PlayersNear(me(),50000.f,players());
        target=0;
        if(list.empty())return;
        auto* p=list[urand(0,uint32_t(list.size()-1))];
        target=p->guid;
        addThreat(target,1000000);
        moveFollow(target,0.f,0.f);
    }
    void updateAI(uint32_t) override {
        auto* p=playerUnit(target);
        if(!p||p->dead||!p->health){findTarget();return;}
        const float dx=p->x-me().x,dy=p->y-me().y,dz=p->z-me().z;
        if(dx*dx+dy*dy+dz*dz>=4.f)return;
        // P20 Consume Soul's EFFECT_0 INSTAKILL at the character (the Shadow Demon its caster): SMSG_SPELLINSTAKILLLOG, the kill.
        if(g.instakillLog(*p,me().guid,kConsumeSoul,me()))
            g.npcAuraDamage(me(),*p,kConsumeSoul,32,std::max<uint32_t>(p->maxHealth,1u)*4u,players(),false,false); /* Solo-Balance: a kill or a share of health, never scaled */
        findTarget();
    }
};
