// boss ports, round 4: Varos Cloudstrider (The Oculus).

// ---------------------------------------------------------------- 4.1484 The Oculus: Varos Cloudstrider

// port 27447 boss_varos Northrend/Nexus/Oculus/boss_varos.cpp
/// 4.1484 boss_varos: Varos NOT_STARTED at every reset; while fewer than ten Centrifuge Constructs have died (the instance's
/// DATA_CC_COUNT, a saved counter the constructs' death raises - instance_oculus::OnUnitDeath) he is not attackable and casts
/// his Centrifuge Shield (50053) on himself, else he is attackable without it. At the pull his line, Varos IN_PROGRESS and the
/// zone in combat; Call Azure Ring Captain at 5 s, then every 16 s the next of the four (their events summon the captain at its
/// spot for 13 s), with his two lines and an Arcane Beam (28239, 13 s) at a random target's position that follows it and casts
/// Arcane Beam Periodic (51019) on itself; the nearest captain casts the beam visual (51024) at it. Energize Cores (thin) at
/// once: facing ZapAngle, Energize Cores (thin) on himself and 4.5 s later, rooted and facing ZapAngle, Energize Cores (the
/// cone's damage); ZapAngle turns by a quarter circle, 2 s later the thin cast again. His death line, Varos DONE and the Image of
/// Belgaristrasz (28012) at his place. The tenth construct's death (instance_oculus::SetData(DATA_CC_COUNT)) makes him
/// attackable, interrupts him and removes the shield: checked here at each update (the instance has no ported script).
/// Not run: Amplify Magic (51054: MOD_HEALING on a character, refused - EVENT_AMPLIFY_MAGIC is not scheduled); the immunity
/// to 49838 (refused); DisableRotate (the realm keeps the facing he is given until his next chase); the Centrifuge Cores'
/// glow and growth (Energize Cores' triggers, dropped by npc_spell_scripts.PLAIN_ROW_EDITS); the world-state counter.
struct PortVarosCloudstrider : LocalCreatureAI {
    enum : uint32_t { kCentrifugeShield=50053, kEnergizeCores=50785, kEnergizeCoresThin=61407, kCallCaptain1=51002, kCallCaptain2=51006,
                      kCallCaptain3=51007, kCallCaptain4=51008, kArcaneBeamVisual=51024, kArcaneBeamPeriodic=51019,
                      kAzureRingCaptain=28236, kArcaneBeam=28239, kImageOfBelgaristrasz=28012,
                      kDataVaros=1, kDataCcCount=5,
                      evCallCaptain=2, evEnergizeCoresThin=6, evEnergizeCoresDamage=7 };
    enum : uint8_t { kSayAggro=0, kSayAzure=1, kSayAzureEmote=2, kSayDeath=3 };
    float zapAngle=6.20f;uint8_t step=0;bool shielded=false;
    explicit PortVarosCloudstrider(Impl& owner,const LocalRealmNpc& n):LocalCreatureAI(owner,n){sightAggro=false;} // MoveInLineOfSight is empty
    void reset() override {
        setInstanceData(kDataVaros,kLocalBossNotStarted);
        if(instanceData(kDataCcCount)<10){setUnitFlag(kLocalUnitFlagNonAttackable,true);doCastSelf(kCentrifugeShield,true);shielded=true;}
        else {setUnitFlag(kLocalUnitFlagNonAttackable,false);interruptNonMeleeSpells();removeAurasDueToSpell(kCentrifugeShield);shielded=false;}
        events.reset();
        zapAngle=6.20f;
        setCombatMovement(true);
    }
    void justEngagedWith(uint64_t) override {
        talk(kSayAggro);
        setInstanceData(kDataVaros,kLocalBossInProgress);
        setInCombatWithZone();
        // EVENT_AMPLIFY_MAGIC (5-10 s): Amplify Magic is refused, not scheduled
        events.reschedule(evCallCaptain,5000);
        events.reschedule(evEnergizeCoresThin,0);
    }
    void justDied(uint64_t) override {
        talk(kSayDeath);
        setInstanceData(kDataVaros,kLocalBossDone);
        summon(kImageOfBelgaristrasz,me().x,me().y,me().z,me().orientation,kLocalSummonManual,0); // InstanceMap::SummonCreature
    }
    void enterEvadeMode() override {setCombatMovement(true);LocalCreatureAI::enterEvadeMode();}
    void callCaptain() {
        talk(kSayAzure);
        talk(kSayAzureEmote);
        static constexpr uint32_t kCalls[4]={kCallCaptain1,kCallCaptain2,kCallCaptain3,kCallCaptain4};
        doCastSelf(kCalls[step]);
        events.schedule(evCallCaptain,16000);
        step=uint8_t((step+1)%4);
        if(const uint64_t target=selectTarget(Select::Random,0,100.f,true)) {
            float x=0.f,y=0.f,z=0.f;
            if(auto* p=playerUnit(target)){x=p->x;y=p->y;z=p->z;}else if(auto* m=creatureUnit(target)){x=m->x;y=m->y;z=m->z;}else return;
            if(auto* beam=summon(kArcaneBeam,x,y,z,0.f,kLocalSummonTimed,13000)) {
                if(auto* captain=findNearestCreature(kAzureRingCaptain,500.f))castSpellBy(*captain,beam->guid,kArcaneBeamVisual,true);
                moveFollowBy(*beam,target,0.f,0.f);
                castSpellBy(*beam,beam->guid,kArcaneBeamPeriodic,true); // CastSpell(me, ...): the aura's own caster (TARGET_UNIT_CASTER)
            }
        }
    }
    void updateAI(uint32_t diff) override {
        // instance_oculus::SetData(DATA_CC_COUNT): the tenth construct frees him.
        if(shielded&&instanceData(kDataCcCount)>=10){setUnitFlag(kLocalUnitFlagNonAttackable,false);interruptNonMeleeSpells();removeAurasDueToSpell(kCentrifugeShield);shielded=false;}
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        doMeleeAttackIfReady();
        switch(events.execute()) {
            case evCallCaptain:callCaptain();break;
            case evEnergizeCoresThin:
                setCombatMovement(true);
                setFacing(zapAngle);
                doCastSelf(kEnergizeCoresThin,true);
                events.schedule(evEnergizeCoresDamage,4500);
                break;
            case evEnergizeCoresDamage:
                setFacing(zapAngle);
                stopMoving();
                setCombatMovement(false); // SetControlled(true, UNIT_STATE_ROOT)
                doCastSelf(kEnergizeCores); // CastSpell(nullptr): the cone ahead of him
                zapAngle+=float(M_PI)/2.f;
                if(zapAngle>=2.f*float(M_PI))zapAngle-=2.f*float(M_PI);
                events.schedule(evEnergizeCoresThin,2000);
                break;
            default:break;
        }
    }
};
