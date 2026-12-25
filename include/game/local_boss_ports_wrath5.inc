// Wrath 5-man bosses: Jedoga Shadowseeker (Ahn'kahet) with the Twilight Volunteers, Mage-Lord Urom (The Oculus).
// Included inside the creature AI section after local_boss_ports_dungeons2.inc; dispatch in local_creature_ports.inc.

// ---------------------------------------------------------------- 4.1476 Ahn'kahet: Jedoga Shadowseeker

// port 29310 boss_jedoga_shadowseeker Northrend/AzjolNerub/ahnkahet/boss_jedoga_shadowseeker.cpp
/// 4.1476 boss_jedoga_shadowseeker: passive, not attackable or selectable and immune to all at every reset, up at her
/// point (JedogaPosition[0]) with the Sphere Visual and Lightning Bolts; the summon group 0 (the fifteen kneeling Twilight
/// Initiates) and 1 (the two Jedoga Controllers, casting the Beam Visual at her once she is up). Once the Twilight
/// Initiates are all dead she comes down (Hover Fall) and the 25 Twilight Volunteers walk to their spots (white sphere,
/// stunned, kneeling); at the bottom she becomes attackable and joins the zone. Engaged: her line, the summon group 2
/// (the kneeling Twilight Worshippers), Cyclone Strike at 3 s (10-14 s), Lightning Bolt at a random target at 7 s (11-15 s),
/// Thundershock at a random target at 12 s (16-22 s). At 55 % the ritual: passive and not attackable, damage taken is 0;
/// she moves to the ritual point, rises, picks a random volunteer 3 s later (her line), who stands, walks to the ritual
/// point (a Jedoga Controller there casts the Sacrifice Visual for 15 s) and is sacrificed there: her line, the Sacrifice
/// Beam, the volunteer killed - Gift of the Herald when she or the volunteer killed it, the Volunteer Work achievement
/// failed when a character did - and 1 s later she comes down again. Preaching every 2 minutes out of combat while Prince
/// Taldaram is done; her slay line for a character, her death line.
/// Not run (presentation): the hover / gravity flags and the takeoff motion (point movements in their place), the damage
/// immunities the Initiates' template removal touches (ApplySpellImmune(false) of nothing the realm applied), the stand
/// states of the summons other than through the volunteers' stun.
struct PortJedogaShadowseeker : LocalBossAI {
    enum : uint32_t { kSphereVisual=56075, kWhiteSphere=56102, kLightningBolts=56327, kSacrificeBeam=56150, kHoverFall=56100,
                      kBeamVisualJedoga=56312, kGiftOfTheHerald=56219, kCycloneStrike=56855, kLightningBolt=56891, kThundershock=56926,
                      kInitiate=30114, kVolunteer=30385, kController=30181, kWorshipper=30111, kDataTaldaram=1,
                      kPointDown=1, kPointUp=2, kPointRitual=3, kPointInitial=4, kActionRitualBegin=1, kActionSacrifice=2,
                      kDataVolunteerWork=1,
                      evCyclone=1, evLightningBolt=2, evThundershock=3, evPrepareRitual=4, evMoveUp=5, evMoveDown=6, evStartRitual=7 };
    enum : uint8_t { kSayAggro=0, kSaySacrifice1=1, kSaySacrifice2=2, kSaySlay=3, kSayDeath=4, kSayPreaching=5,
                     kPhaseNormal=1, kPhaseRitual=2 };
    static constexpr float kPos[3][3]={{372.330994f,-705.278015f,-2.459692f},{372.330994f,-705.278015f,-16.179716f},{373.48f,-706.00f,-16.18f}};
    static constexpr float kVolunteerSpots[25][2][3]={
        {{400.7701f,-784.8928f,-31.60143f},{365.9514f,-719.1235f,-16.17974f}},{{397.3595f,-788.5157f,-31.59679f},{359.7433f,-715.017f,-16.17974f}},
        {{399.3177f,-787.2599f,-31.59631f},{362.0263f,-719.1036f,-16.17974f}},{{460.4623f,-719.2227f,-31.58718f},{389.266f,-679.3693f,-16.17973f}},
        {{456.0909f,-724.3412f,-31.58718f},{400.5992f,-691.7954f,-16.17973f}},{{452.6613f,-726.9518f,-31.58718f},{400.3423f,-701.5115f,-16.17974f}},
        {{447.8852f,-732.3298f,-31.58718f},{389.861f,-710.6993f,-16.17974f}},{{457.562f,-721.1855f,-31.58718f},{395.4494f,-684.5345f,-16.17973f}},
        {{451.7243f,-730.2181f,-31.58718f},{397.0945f,-708.4188f,-15.99747f}},{{413.9582f,-777.132f,-31.58716f},{388.1394f,-723.124f,-15.9938f}},
        {{411.5661f,-781.2356f,-31.58716f},{381.7102f,-730.0745f,-15.99554f}},{{407.395f,-786.793f,-31.58716f},{366.9791f,-737.3303f,-16.17974f}},
        {{404.9166f,-788.3472f,-31.58716f},{358.6124f,-735.9944f,-15.9855f}},{{401.5697f,-791.2033f,-31.58717f},{351.9383f,-729.6436f,-16.17974f}},
        {{410.1105f,-785.4691f,-31.58716f},{373.1659f,-736.2893f,-16.17974f}},{{442.5644f,-730.2499f,-31.59826f},{390.5955f,-714.6851f,-16.17974f}},
        {{445.5233f,-725.9542f,-31.60173f},{393.9694f,-708.1727f,-16.17974f}},{{448.5531f,-722.5888f,-31.60066f},{395.2702f,-702.556f,-16.17974f}},
        {{449.8521f,-719.7265f,-31.58849f},{394.5757f,-695.1004f,-16.17974f}},{{453.5134f,-717.7018f,-31.59883f},{387.6152f,-690.1782f,-16.17974f}},
        {{457.8564f,-711.7424f,-31.59773f},{378.6874f,-687.1343f,-16.17973f}},{{410.0583f,-774.4119f,-31.60115f},{383.8151f,-723.4276f,-16.17974f}},
        {{408.7458f,-777.955f,-31.59873f},{376.9857f,-725.0735f,-16.17974f}},{{405.2404f,-779.6614f,-31.60512f},{373.3736f,-722.7498f,-16.17974f}},
        {{404.0797f,-783.829f,-31.59497f},{367.8631f,-722.5212f,-16.17974f}}};
    static constexpr uint32_t kHidden=kLocalUnitFlagNotSelectable|kLocalUnitFlagNonAttackable;
    static constexpr uint32_t kImmuneAll=kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc;
    std::vector<uint64_t> oocSummons,oocTriggers;
    uint64_t sacrificeTarget=0;uint32_t sayPreachTimer=120000;bool combatSummonsSummoned=false,ritualTriggered=false,volunteerWork=true;
    explicit PortJedogaShadowseeker(Impl& owner,const LocalRealmNpc& n):LocalBossAI(owner,n){sightAggro=false;} // MoveInLineOfSight disabled
    void reset() override {
        setReactState(0);
        setUnitFlag(kHidden|kImmuneAll,true);
        movePoint(kPointInitial,kPos[0][0],kPos[0][1],kPos[0][2]);
        _reset();
        events.setPhase(kPhaseNormal);
        despawnOocSummons();
        for(auto* s:summonCreatureGroup(0)) { // SUMMON_GROUP_OOC: the kneeling Twilight Initiates
            g.npcEraseBuffs(*s,[](const LocalNpcBuff& b){return b.spellId==kWhiteSphere;});
            g.npcSetUnitFlags(*s,kHidden,false);
            oocSummons.push_back(s->guid);
        }
        for(auto* s:summonCreatureGroup(1))oocTriggers.push_back(s->guid); // SUMMON_GROUP_OOC_TRIGGERS
        sacrificeTarget=0;sayPreachTimer=120000;ritualTriggered=false;volunteerWork=true;combatSummonsSummoned=false;
    }
    /// JustSummoned: only the Jedoga Controllers and the Twilight Worshippers join the summon list (the Initiates are kept
    /// apart, the Volunteers join it where they are summoned).
    void justSummoned(LocalRealmNpc& s) override {if(s.entry==kController||s.entry==kWorshipper)LocalBossAI::justSummoned(s);}
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t killer) override {
        if(s.entry==kInitiate) {
            const auto it=std::find(oocSummons.begin(),oocSummons.end(),s.guid);
            if(it!=oocSummons.end()) {
                oocSummons.erase(it);
                if(oocSummons.empty()) {
                    despawnOocSummons();
                    doCastSelf(kHoverFall);
                    stopMoving();
                    movePoint(kPointDown,kPos[1][0],kPos[1][1],kPos[1][2]);
                    if(!combatSummonsSummoned) {
                        despawnSummonsWithEntry(kVolunteer);
                        for(const auto& spot:kVolunteerSpots)if(auto* v=summon(kVolunteer,spot[0][0],spot[0][1],spot[0][2],0.f,kLocalSummonCorpseTimed,5000)) {
                            const uint64_t id=v->guid;
                            if(auto* m=creatureUnit(id)) {
                                g.npcMovePoint(*m,kPointInitial,spot[1][0],spot[1][1],spot[1][2]);
                                m->npcReactState=0;
                                g.npcSetUnitFlags(*m,kHidden|kImmuneAll,true);
                            }
                            if(std::find(summons.begin(),summons.end(),id)==summons.end())summons.push_back(id);
                        }
                        combatSummonsSummoned=true;
                    }
                }
            }
        } else if(s.entry==kVolunteer&&(!sacrificeTarget||s.guid==sacrificeTarget)) {
            if(killer!=guid&&killer!=sacrificeTarget)volunteerWork=false;
            else doCastSelf(kGiftOfTheHerald,true);
            events.schedule(evMoveDown,1000,0,kPhaseRitual);
        }
        std::erase(summons,s.guid);despawnOrUnsummon(s); // summons.Despawn(summon)
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        if(!ritualTriggered&&healthBelowPctDamaged(55,damage)&&events.isInPhase(kPhaseNormal)) {
            setCombatMovement(false);
            interruptNonMeleeSpells();
            setReactState(0);
            setUnitFlag(kHidden,true);
            events.setPhase(kPhaseRitual);
            events.schedule(evPrepareRitual,1000,0,kPhaseRitual);
            ritualTriggered=true;
            return;
        }
        if(events.isInPhase(kPhaseRitual))damage=0;
        else LocalBossAI::damageTaken(attacker,damage);
    }
    void doAction(int32_t action) override {
        if(action==int32_t(kActionSacrifice))if(auto* t=creatureUnit(sacrificeTarget);t&&!t->dead)g.npcKillSelf(*t,players()); // Unit::Kill(me, target)
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        talk(kSayAggro);
        rescheduleCombatEvents();
        summonCreatureGroup(2); // SUMMON_GROUP_IC_WORSHIPPERS (kneeling: presentation)
    }
    void killedUnit(uint64_t victim) override {if(playerUnit(victim))talk(kSaySlay);}
    void justDied(uint64_t) override {_justDied();despawnOocSummons();talk(kSayDeath);}
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint&&type!=kLocalMotionEffect)return;
        switch(id) {
            case kPointDown:
                rescheduleCombatEvents();
                setUnitFlag(kHidden|kImmuneAll,false);
                setReactState(2);
                removeAurasDueToSpell(kSphereVisual);removeAurasDueToSpell(kLightningBolts);removeAurasDueToSpell(kHoverFall);
                setCombatMovement(true);
                setInCombatWithZone();
                if(victim()){stopMoving();moveChase();}
                break;
            case kPointUp:
                setFacing(5.66f);
                if(!summons.empty()) {
                    if(randomVolunteer())events.schedule(evStartRitual,3000,0,kPhaseRitual);
                    else { // something failed: the players continue without the achievement
                        volunteerWork=false;
                        doCastSelf(kHoverFall);
                        movePoint(kPointDown,kPos[1][0],kPos[1][1],kPos[1][2]);
                    }
                }
                break;
            case kPointRitual:
                setFacing(5.66f);
                doCastSelf(kHoverFall);
                events.schedule(evMoveUp,1000,0,kPhaseRitual);
                break;
            case kPointInitial:
                setFacing(5.66f);
                doCastSelf(kSphereVisual,true);
                doCastSelf(kLightningBolts,true);
                for(const auto t:oocTriggers)if(auto* trigger=creatureUnit(t);trigger&&!trigger->dead)castSpellBy(*trigger,guid,kBeamVisualJedoga);
                break;
            default:break;
        }
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim()) {
            if(bossState(kDataTaldaram)==kLocalBossDone) {
                if(sayPreachTimer<=diff){talk(kSayPreaching);sayPreachTimer=120000;}
                else sayPreachTimer-=diff;
            }
            return;
        }
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evCyclone:doCastSelf(kCycloneStrike);events.repeat(urand(10000,14000));break;
                case evLightningBolt:if(const uint64_t t=selectTarget(Select::Random,0,100.f,true))doCast(t,kLightningBolt);events.repeat(urand(11000,15000));break;
                case evThundershock:if(const uint64_t t=selectTarget(Select::Random,0,100.f,true))doCast(t,kThundershock);events.repeat(urand(16000,22000));break;
                case evPrepareRitual:stopMoving();movePoint(kPointRitual,kPos[1][0],kPos[1][1],kPos[1][2]);break;
                case evMoveUp:stopMoving();movePoint(kPointUp,kPos[0][0],kPos[0][1],kPos[0][2]);break; // MoveTakeoff
                case evMoveDown:
                    despawnSummonsWithEntry(kController);
                    doCastSelf(kHoverFall);
                    stopMoving();
                    movePoint(kPointDown,kPos[1][0],kPos[1][1],kPos[1][2]);
                    break;
                case evStartRitual:
                    if(auto* v=randomVolunteer()) {
                        sacrificeTarget=v->guid;
                        talk(kSaySacrifice1);
                        doActionOf(*v,kActionRitualBegin);
                    }
                    break;
                default:break;
            }
            if(casting())return;
        }
        if(events.isInPhase(kPhaseNormal))doMeleeAttackIfReady(); // passive in the ritual (REACT_PASSIVE, AttackStop)
    }
    uint32_t getData(uint32_t type) override {return type==kDataVolunteerWork&&volunteerWork?1u:0u;}
    /// SummonList::GetRandomCreatureWithEntry(NPC_TWILIGHT_VOLUNTEER).
    LocalRealmNpc* randomVolunteer() {
        std::vector<uint64_t> list;
        for(const auto id:summons)if(const auto* m=creatureUnit(id);m&&m->entry==kVolunteer&&!m->dead&&!m->npcUnsummoned)list.push_back(id);
        return list.empty()?nullptr:creatureUnit(list[urand(0,uint32_t(list.size()-1))]);
    }
    void despawnSummonsWithEntry(uint32_t entry_) { // SummonList::DespawnEntry
        const auto list=summons;
        for(const auto id:list)if(auto* m=creatureUnit(id);m&&m->entry==entry_){std::erase(summons,id);despawnOrUnsummon(*m);}
    }
    void rescheduleCombatEvents() {
        events.setPhase(kPhaseNormal);
        events.reschedule(evCyclone,3000,0,kPhaseNormal);
        events.reschedule(evLightningBolt,7000,0,kPhaseNormal);
        events.reschedule(evThundershock,12000,0,kPhaseNormal);
    }
    void despawnOocSummons() {
        for(const auto id:oocTriggers)if(auto* m=creatureUnit(id))despawnOrUnsummon(*m);
        oocTriggers.clear();
        for(const auto id:oocSummons)if(auto* m=creatureUnit(id))despawnOrUnsummon(*m);
        oocSummons.clear();
    }
};

// port 30385 npc_twilight_volunteer Northrend/AzjolNerub/ahnkahet/boss_jedoga_shadowseeker.cpp
/// 4.1476 npc_twilight_volunteer: at its spot (Jedoga's point move) it faces her, casts the white sphere, is stunned and
/// kneels. Chosen for the ritual: Activate Initiate, the sphere and the stun gone, attackable, its line, and 1.5 s later it
/// walks to the ritual point (its home there) while Jedoga summons a Jedoga Controller casting the Sacrifice Visual there
/// for 15 s. At the ritual point Jedoga says her line, casts the Sacrifice Beam and kills it; its own line. The chosen one
/// neither attacks nor evades; the others fight as any creature.
/// Not run: the regeneration stop (SetRegeneratingHealth(false)), the stand states.
struct PortTwilightVolunteer : LocalCreatureAI {
    enum : uint32_t { kWhiteSphere=56102, kActivateInitiate=56868, kSacrificeVisual=56133, kSacrificeBeam=56150, kController=30181,
                      kPointRitual=3, kPointInitial=4, kActionRitualBegin=1, kActionSacrifice=2, evRitualBeginMove=1 };
    enum : uint8_t { kSayChosen=0, kSaySacrificed=1, kJedogaSaySacrifice2=2 };
    bool sacrificeTarget=false;
    using LocalCreatureAI::LocalCreatureAI;
    LocalRealmNpc* jedoga(){return creatureUnit(self->npcSummoner);} // pInstance->GetCreature(DATA_JEDOGA_SHADOWSEEKER): its summoner
    void doAction(int32_t action) override {
        if(action!=int32_t(kActionRitualBegin))return;
        sacrificeTarget=true;
        stopMoving();
        doCastSelf(kActivateInitiate,true);
        removeAurasDueToSpell(kWhiteSphere);
        setUnitFlag(kLocalUnitFlagStunned,false); // SetControlled(false, UNIT_STATE_STUNNED)
        setUnitFlag(kLocalUnitFlagNotSelectable|kLocalUnitFlagNonAttackable|kLocalUnitFlagImmuneToPc|kLocalUnitFlagImmuneToNpc,false);
        talk(kSayChosen);
        events.schedule(evRitualBeginMove,1500);
    }
    void enterEvadeMode() override {if(!sacrificeTarget)reset();}
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint)return;
        if(id==kPointInitial) {
            if(auto* j=jedoga())setFacing(std::atan2(j->y-self->y,j->x-self->x));
            doCastSelf(kWhiteSphere);
            setUnitFlag(kLocalUnitFlagStunned,true); // SetControlled(true, UNIT_STATE_STUNNED)
        } else if(id==kPointRitual) {
            if(auto* j=jedoga();j&&!j->dead) {
                talkBy(*j,kJedogaSaySacrifice2);
                castSpellBy(*j,0,kSacrificeBeam); // @todo in the reference: the visual does not work (cosmetic)
                doActionOf(*j,kActionSacrifice);
            }
            talk(kSaySacrificed);
        }
    }
    void updateAI(uint32_t diff) override {
        if(!events.empty()) {
            events.update(diff);
            if(events.execute()==evRitualBeginMove) {
                stopMoving();
                self->homeX=373.48f;self->homeY=-706.00f;self->homeZ=-16.18f; // SetHomePosition(JedogaPosition[2])
                movePoint(kPointRitual,373.48f,-706.00f,-16.18f);
                if(auto* j=jedoga())if(auto* trigger=g.npcSummon(*j,kController,373.48f,-706.00f,-16.18f,0.f,kLocalSummonTimed,15000,0,false,players())) {
                    const uint64_t id=trigger->guid;
                    if(auto* t=creatureUnit(id))castSpellBy(*t,id,kSacrificeVisual);
                }
            }
        }
        if(!sacrificeTarget&&updateVictim())doMeleeAttackIfReady();
    }
};

// ---------------------------------------------------------------- 4.1476 The Oculus: Mage-Lord Urom

// port 27655 boss_urom Northrend/Nexus/Oculus/boss_urom.cpp
/// 4.1476 boss_urom: not attackable until Varos Cloudstrider is done, Evocation at every reset. On each of the three outer
/// platforms an attack makes him say his line and cast the platform's Summon Menagerie (a teleport to the next platform):
/// four Phantasmal summons at that platform (5 minutes) join the zone, his home moves on, he leaves combat and evokes again;
/// 5 s later the lock goes (out of combat once more if still engaged). On the centre ring (the fourth spot) his line, the
/// instance's Urom IN_PROGRESS, the zone pulled, home at the first platform, and every 30-35 s (25-30 s, the other events
/// 10 s later) he teleports to the centre, not attackable and rooted, says his lines and casts Empowered Arcane Explosion;
/// 9 s later back where he was. He attacks only within 55 yd of the centre (AttackStart) and evades not while locked. His
/// slay line, his death line and Urom DONE (his body back from the centre).
/// Not run: Frostbomb (51103: a spell group / C++ special case) and Time Bomb (51121: unsupported effects) are refused by the
/// generator - their events are not scheduled; the immunity to 49838 (refused); DestroyForVisiblePlayers (presentation);
/// flying while in the centre (presentation: he is rooted there).
struct PortMageLordUrom : LocalCreatureAI {
    enum : uint32_t { kEvocation=51602, kSummonMenagerie1=50476, kSummonMenagerie2=50495, kSummonMenagerie3=50496, kTeleport=51112,
                      kEmpoweredArcaneExplosion=51110, kDataVaros=1, kDataUrom=2, evTeleportToCenter=2, evTeleBack=3 };
    enum : uint8_t { kSaySummon1=0, kSaySummon2=1, kSaySummon3=2, kSayAggro=3, kEmoteArcaneExplosion=4, kSayArcaneExplosion=5,
                     kSayDeath=6, kSayPlayerKill=7 };
    static constexpr uint32_t kSummons[3][4]={{27650,27650,27653,27651},{27647,27647,27648,27649},{27645,27645,27642,27644}};
    static constexpr float kCords[5][4]={{1177.47f,937.722f,527.405f,2.21657f},{968.66f,1042.53f,527.32f,0.077f},{1164.02f,1170.85f,527.321f,3.66f},
                                         {1118.31f,1080.377f,508.361f,4.25f},{1177.47f,937.722f,527.405f,2.21657f}};
    bool lock=false,inCenter=false;float sx=0.f,sy=0.f,sz=0.f;uint32_t releaseLockTimer=0;uint32_t pendingSpell=0;
    explicit PortMageLordUrom(Impl& owner,const LocalRealmNpc& n):LocalCreatureAI(owner,n){sightAggro=false;} // MoveInLineOfSight disabled
    uint8_t phaseByCurrentPosition() const {
        for(uint8_t i=0;i<4;++i)if(distance2(self->x,self->y,self->z,kCords[i][0],kCords[i][1],kCords[i][2])<20.f*20.f)return i;
        return 0;
    }
    bool nearCentre() const {return distance2(self->x,self->y,self->z,1103.f,1049.f,510.f)<55.f*55.f;}
    void reset() override {
        setInstanceData(kDataUrom,kLocalBossNotStarted);
        setUnitFlag(kLocalUnitFlagNonAttackable,instanceData(kDataVaros)!=kLocalBossDone);
        doCastSelf(kEvocation,true);
        events.reset();
        lock=false;inCenter=false;sx=sy=sz=0.f;releaseLockTimer=0;pendingSpell=0;
        setCombatMovement(true);
    }
    void justEngagedWith(uint64_t) override {
        if(lock)return;
        const uint8_t phase=phaseByCurrentPosition();
        if(phase==3) {
            talk(kSayAggro);
            setInstanceData(kDataUrom,kLocalBossInProgress);
            setInCombatWithZone();
            self->homeX=kCords[0][0];self->homeY=kCords[0][1];self->homeZ=kCords[0][2];
            if(self->npcCastingSpellId==kEvocation)interruptNonMeleeSpells();
            events.reschedule(evTeleportToCenter,urand(30000,35000));
            // EVENT_FROSTBOMB (7-11 s) and EVENT_TIME_BOMB (20-25 s): their spells are refused, not scheduled
        } else {
            lock=true;
            static constexpr uint32_t kMenagerie[3]={kSummonMenagerie1,kSummonMenagerie2,kSummonMenagerie3};
            talk(uint8_t(kSaySummon1+phase));
            interruptNonMeleeSpells();
            if(castSpell(guid,kMenagerie[phase]))pendingSpell=kMenagerie[phase];
        }
    }
    /// SpellHit of his own casts. The realm's self casts reach no SpellHit hook, so the port also runs it once the
    /// pending cast has ended (the teleport effect done) - see updateAI.
    void spellHit(uint64_t,uint32_t spell) override {if(spell==pendingSpell){pendingSpell=0;ownSpellHit(spell);}}
    void ownSpellHit(uint32_t spell) {
        const int menagerie=spell==kSummonMenagerie1?0:spell==kSummonMenagerie2?1:spell==kSummonMenagerie3?2:-1;
        if(menagerie>=0) {
            for(uint8_t i=0;i<4;++i)summon(kSummons[menagerie][i],kCords[menagerie][0]+((i%2)?4.f:-4.f),kCords[menagerie][1]+(i<2?4.f:-4.f),
                                           kCords[menagerie][2],0.f,kLocalSummonTimed,300000);
            const uint8_t phase=phaseByCurrentPosition();
            self->homeX=kCords[phase+1][0];self->homeY=kCords[phase+1][1];self->homeZ=kCords[phase+1][2];self->orientation=kCords[phase+1][3];
            leaveCombat();
            doCastSelf(kEvocation,true);
            releaseLockTimer=1;
        } else if(spell==kTeleport) {
            stopMoving();
            setCombatMovement(false); // SetControlled(true, UNIT_STATE_ROOT)
            setUnitFlag(kLocalUnitFlagNonAttackable,true);
            nearTeleportTo(1103.69f,1048.76f,512.279f,1.16f);
            inCenter=true;
            talk(kSayArcaneExplosion);
            talk(kEmoteArcaneExplosion);
            doCastAOE(kEmpoweredArcaneExplosion);
            events.reschedule(evTeleBack,dungeonMode(9000u,7000u)); // DUNGEON_MODE(9s, 7s) (4.1637 heroic 7 s)
        }
    }
    void justSummoned(LocalRealmNpc& s) override {doZoneInCombat(&s);} // SetInCombatWithZone, AttackStart(SelectVictim)
    /// boss_uromAI::LeaveCombat: auras, threat and combat gone, no evade.
    void leaveCombat() {
        removeAllAuras();
        g.npcCancelChannelOrCast(*self);self->targetGuid=0;self->threat={};self->talkEngaged=false;self->smartCombatStopped=true;
    }
    void justDied(uint64_t) override {
        talk(kSayDeath);
        setInstanceData(kDataUrom,kLocalBossDone);
        if(inCenter)nearTeleportTo(sx,sy,sz,0.f);
    }
    void killedUnit(uint64_t) override {talk(kSayPlayerKill);}
    void updateAI(uint32_t diff) override {
        if(pendingSpell&&!casting()){const uint32_t spell=pendingSpell;pendingSpell=0;ownSpellHit(spell);}
        if(releaseLockTimer) {
            if(releaseLockTimer>=5000) {
                lock=false;
                if(engaged()){leaveCombat();doCastSelf(kEvocation,true);}
                releaseLockTimer=0;
            } else releaseLockTimer+=diff;
        }
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        // AttackStart: refused while locked or farther than 55 yd from the centre (no chase, no swing); rooted in the centre
        const bool attacking=!lock&&nearCentre();
        self->npcCombatMove=attacking&&!inCenter;
        if(attacking)doMeleeAttackIfReady();
        switch(events.execute()) {
            case evTeleportToCenter:
                sx=self->x;sy=self->y;sz=self->z;
                if(castSpell(guid,kTeleport))pendingSpell=kTeleport;
                events.repeat(urand(25000,30000));
                events.delayEvents(10000);
                break;
            case evTeleBack:
                stopMoving();
                nearTeleportTo(sx,sy,sz,0.f);
                setCombatMovement(true); // SetControlled(false, UNIT_STATE_ROOT)
                setUnitFlag(kLocalUnitFlagNonAttackable,false);
                moveChase();
                inCenter=false;
                break;
            default:break;
        }
    }
    void enterEvadeMode() override {
        if(lock)return; // the outer platform transitions block the evade
        inCenter=false;
        reset();
    }
};
