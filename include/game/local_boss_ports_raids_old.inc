// the Classic and Burning Crusade raids' boss scripts (included right after local_boss_ports_raids.inc;
// makeCreatureAI dispatches them). Each port follows its pinned source (`// port <entry> <script> <source>`;
// tools/local_realm/creature_ports.json).

// ---------------------------------------------------------------- Zul'Gurub: the Edge of Madness
// The Brazier of Madness (180327, go_brazier_of_madness in instance_zulgurub.cpp) summons the one boss whose world event
// runs (Edge of Madness: Gri'lek 27, Hazza'rah 28, Renataki 29, Wushoolay 30) at the summoning spot, a corpse-timed summon
// of two hours, once per instance (the instance script's DATA_EDGE_OF_MADNESS guid) - Impl::brazierOfMadnessUsed.

/// 4.1446 BossAI::CanAIAttack of Renataki and Hazza'rah: with more than one entry on the threat list, a target holding
/// the control aura (Gouge, Sleep) is not attacked unless it is the lowest on the list - the victim moves to the highest
/// entry without the aura (UpdateVictim's SelectVictim skips the targets CanAIAttack refuses).
static void edgeOfMadnessSkipControlled(LocalCreatureAI& ai,LocalRealmNpc& self,uint32_t aura) {
    std::vector<std::pair<uint64_t,uint64_t>> list;
    for(const auto& e:self.threat)if(e.guid)list.emplace_back(e.amount,e.guid);
    if(list.size()<2)return;
    std::sort(list.begin(),list.end(),[](const auto& a,const auto& b){return a.first>b.first;});
    const uint64_t lowest=list.back().second;
    const auto refused=[&](uint64_t guid){return guid!=lowest&&ai.unitHasAura(guid,aura);};
    if(!self.targetGuid||!refused(self.targetGuid))return;
    for(const auto& e:list)if(!refused(e.second)){self.targetGuid=e.second;return;}
}

// port 15082 boss_grilek EasternKingdoms/ZulGurub/boss_grilek.cpp
// Gri'lek: Avatar at 20-30 s (45-50 s) - on himself, passive and his threat reset, 2 s later aggressive again with a
// million threat on a random target (picked as Avatar is cast) for 15 s, then that threat taken off; Ground Tremor on his
// victim at 15-25 s (12-16 s, triggered), Entangling Roots on his victim at 5-15 s (10-20 s), Sweeping Strikes on himself at
// 30 s (30 s, triggered). The events wait while he casts.
struct PortGrilek : LocalBossAI {
    enum : uint32_t { kAvatar=24646, kGroundTremor=6524, kEntanglingRoots=24648, kSweepingStrikes=18765 };
    enum : uint32_t { evAvatar=1, evGroundTremor=2, evStartPursuit=3, evStopPursuit=4, evEntanglingRoots=5, evSweepingStrikes=6 };
    uint64_t pursuit=0;
    using LocalBossAI::LocalBossAI;
    void reset() override {pursuit=0;_reset();}
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        events.schedule(evAvatar,urand(20000,30000));
        events.schedule(evGroundTremor,urand(15000,25000));
        events.schedule(evEntanglingRoots,urand(5000,15000));
        events.schedule(evSweepingStrikes,30000);
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
            case evAvatar:
                pursuit=selectTarget(Select::Random,0);
                doCastSelf(kAvatar);
                setReactState(0);
                resetAllThreat();
                events.schedule(evStartPursuit,2000);
                events.schedule(evStopPursuit,15000);
                events.schedule(evAvatar,urand(45000,50000));
                break;
            case evGroundTremor:doCastVictim(kGroundTremor,true);events.schedule(evGroundTremor,urand(12000,16000));break;
            case evStartPursuit:
                setReactState(2);
                if(pursuit)addThreat(pursuit,1000000);
                break;
            case evStopPursuit:
                // ThreatManager::AddThreat(-1000000): the entry falls back, not below zero.
                for(auto& e:self->threat)if(e.guid==pursuit&&pursuit)e.amount=e.amount>1000000?e.amount-1000000:0;
                pursuit=0;
                break;
            case evEntanglingRoots:doCastVictim(kEntanglingRoots);events.schedule(evEntanglingRoots,urand(10000,20000));break;
            case evSweepingStrikes:doCastSelf(kSweepingStrikes,true);events.schedule(evSweepingStrikes,30000);break;
        }
    }
};

// port 15083 boss_hazzarah EasternKingdoms/ZulGurub/boss_hazzarah.cpp
// Hazza'rah: Sleep on his victim at 12-15 s (24-32 s, triggered; the rest of that update is skipped), Earth Shock on
// his victim at 8-18 s (8-18 s), Chain Burn at 12-28 s (12-28 s) while his mana is above 5 % at a random mana user that is
// no pet and not his victim, and his three Nightmare Illusions at 16-24 s (15-25 s). An illusion (15163) stands passive and
// unable to move, unseen for 2 s, and after 5 s attacks the zone; it leaves at once when it dies. With more than one entry on
// his threat list he does not attack a slept target unless it is the lowest. Summon Nightmare Illusion Left / Back / Right
// (24681 / 24728 / 24729: SUMMON at TARGET_DEST_CASTER_LEFT / BACK / RIGHT, radius 10 yd) are carried as the summons at
// those spots (the corpse delay of 10 s is the illusion's leaving at its death).
struct PortHazzarah : LocalBossAI {
    enum : uint32_t { kSleep=24664, kEarthShock=24685, kChainBurn=24684, kIllusion=15163 };
    enum : uint32_t { evSleep=1, evEarthShock=2, evChainBurn=3, evIllusions=4 };
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        events.schedule(evSleep,urand(12000,15000));
        events.schedule(evEarthShock,urand(8000,18000));
        events.schedule(evChainBurn,urand(12000,28000));
        events.schedule(evIllusions,urand(16000,24000));
    }
    void justSummoned(LocalRealmNpc& s) override {
        summons.push_back(s.guid);
        s.npcReactState=0;g.npcSetUnitFlags(s,kLocalUnitFlagDisableMove,true);s.npcHidden=true;
        // The summon's own event queue (m_Events): it runs whether or not Hazza'rah casts.
        g.creatureTimedEvent(s.guid,2000,[](Impl&,LocalRealmNpc& m,const std::vector<LocalRealmPlayer*>&){m.npcHidden=false;});
        g.creatureTimedEvent(s.guid,5000,[](Impl& w,LocalRealmNpc& m,const std::vector<LocalRealmPlayer*>& ps){
            w.npcSetUnitFlags(m,kLocalUnitFlagDisableMove,false);m.npcReactState=2;w.zoneInCombat(m,ps);});
    }
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {std::erase(summons,s.guid);despawnOrUnsummon(s);}
    void summonIllusions() {
        // TARGET_DEST_CASTER_LEFT / BACK / RIGHT: the spell radius (10 yd) at that side of the caster's facing.
        static constexpr float kSides[3]={1.5707964f,3.1415927f,-1.5707964f};
        for(const float side:kSides) {
            const float a=self->orientation+side;
            summon(kIllusion,self->x+10.f*std::cos(a),self->y+10.f*std::sin(a),self->z,self->orientation,kLocalSummonCorpseTimed,10000);
        }
    }
    uint64_t chainBurnTarget() {
        std::vector<uint64_t> out;
        for(const auto& e:self->threat) {
            if(!e.guid||e.guid==self->targetGuid)continue;
            // Players only: a pet (IsPet) is refused, a mana-using creature on the list is not carried.
            auto* p=playerUnit(e.guid);
            if(!p||p->dead||!p->health||p->resourceType!=LocalResourceType::Mana)continue;
            out.push_back(p->guid);
        }
        return out.empty()?0:out[urand(0,uint32_t(out.size()-1))];
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        edgeOfMadnessSkipControlled(*this,me(),kSleep);
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evSleep:doCastVictim(kSleep,true);events.schedule(evSleep,urand(24000,32000));return;
                case evEarthShock:doCastVictim(kEarthShock);events.schedule(evEarthShock,urand(8000,18000));break;
                case evChainBurn:
                    if(self->npcMaxMana&&uint64_t(self->npcMana)*100>uint64_t(self->npcMaxMana)*5)
                        if(const uint64_t t=chainBurnTarget())doCast(t,kChainBurn);
                    events.schedule(evChainBurn,urand(12000,28000));
                    break;
                case evIllusions:summonIllusions();events.schedule(evIllusions,urand(15000,25000));break;
            }
            if(casting())return;
        }
        doMeleeAttackIfReady();
    }
};

// port 15084 boss_renataki EasternKingdoms/ZulGurub/boss_renataki.cpp
// Renataki: Thrash on himself at the pull (triggered); Vanish at 23-25 s (38-45 s) - passive and unseen, the other
// events 5 s later, and 5 s on Ambush: at a random target (no tank preference), there in an instant, Ambush cast triggered,
// seen and aggressive again; Gouge around him at 5-10 s (10-15 s); Thousand Blades at 15-20 s - 2 to 5 targets on his threat
// list within 100 yd (the ranged ones first, then those in melee range, cut at random to the count), one at random every
// half second until the list is spent, then 15-22 s and a new count. Enrage once below 30 %. He swings only while
// aggressive; with more than one entry on his threat list he does not attack a gouged target unless it is the lowest.
// Not kept: the "becomes enraged" text emote and the tracking flag.
struct PortRenataki : LocalBossAI {
    enum : uint32_t { kVanish=24699, kAmbush=24337, kGouge=24698, kThousandBlades=24649, kThrash=3417, kEnrage=8269 };
    enum : uint32_t { evVanish=1, evAmbush=2, evGouge=3, evThousandBlades=4 };
    bool enraged=false;
    uint32_t bladesCount=2;
    std::vector<uint64_t> bladesTargets;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        _reset();
        setReactState(2);setVisible(true);
        enraged=false;bladesCount=urand(2,5);bladesTargets.clear();
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        events.schedule(evVanish,urand(23000,25000));
        events.schedule(evGouge,urand(5000,10000));
        events.schedule(evThousandBlades,urand(15000,20000));
        doCastSelf(kThrash,true);
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalBossAI::damageTaken(attacker,damage);
        if(!enraged&&healthBelowPct(30)){doCast(guid,kEnrage);enraged=true;}
    }
    void thousandBlades() {
        if(bladesTargets.empty()) {
            std::vector<uint64_t> list;
            for(const auto& e:self->threat) {
                if(!e.guid)continue;
                float x,y,z;
                auto* p=playerUnit(e.guid);auto* m=p?nullptr:creatureUnit(e.guid);
                if(p?(p->dead||!p->health):(!m||m->dead))continue;
                if(!unitPosition(e.guid,x,y,z))continue;
                if(std::hypot(x-self->x,y-self->y)<=100.f)list.push_back(e.guid);
            }
            if(!list.empty()) {
                // Containers::RandomShuffle.
                for(size_t i=list.size();i>1;--i)std::swap(list[i-1],list[urand(0,uint32_t(i-1))]);
                for(const auto t:list)if(!withinMeleeRange(t))bladesTargets.push_back(t);
                if(bladesTargets.size()<bladesCount)for(const auto t:list)if(withinMeleeRange(t))bladesTargets.push_back(t);
                // Containers::RandomResize: a random selection of the count, order kept.
                while(bladesTargets.size()>bladesCount)bladesTargets.erase(bladesTargets.begin()+urand(0,uint32_t(bladesTargets.size()-1)));
            }
        }
        if(bladesTargets.empty()){bladesCount=urand(2,5);events.schedule(evThousandBlades,urand(15000,22000));return;}
        const auto at=bladesTargets.begin()+urand(0,uint32_t(bladesTargets.size()-1));
        doCast(*at,kThousandBlades);
        // vector::erase returns the element after it: the event repeats unless the last one was taken.
        if(bladesTargets.erase(at)!=bladesTargets.end())events.schedule(evThousandBlades,500);
        else{bladesCount=urand(2,5);events.schedule(evThousandBlades,urand(15000,22000));}
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        edgeOfMadnessSkipControlled(*this,me(),kGouge);
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evVanish:
                    setReactState(0);setVisible(false);
                    doCastSelf(kVanish);
                    events.delayEvents(5000);
                    events.schedule(evAmbush,5000);
                    events.schedule(evVanish,urand(38000,45000));
                    return;
                case evAmbush:
                    if(const uint64_t t=selectTarget(Select::Random,0,0.f,false,false)) {
                        float x,y,z;
                        if(unitPosition(t,x,y,z))nearTeleportTo(x,y,z,self->orientation);
                        doCast(t,kAmbush,true);
                    }
                    setVisible(true);removeAurasDueToSpell(kVanish);setReactState(2);
                    break;
                case evGouge:doCastAOE(kGouge);events.schedule(evGouge,urand(10000,15000));return;
                case evThousandBlades:thousandBlades();break;
            }
            if(casting())return;
        }
        if(self->npcReactState==2)doMeleeAttackIfReady();
    }
};

// port 15085 boss_wushoolay EasternKingdoms/ZulGurub/boss_wushoolay.cpp
// Wushoolay: Lightning Cloud at a random target's spot at 7-15 s (9-20 s), Chain Lightning at a random target at
// 12-16 s (12-24 s), Forked Lightning around him at 8-12 s (8-20 s). The events wait while he casts.
struct PortWushoolay : LocalBossAI {
    enum : uint32_t { kLightningCloud=24683, kChainLightning=24680, kForkedLightning=24682 };
    enum : uint32_t { evLightningCloud=1, evChainLightning=2, evForkedLightning=3 };
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        events.schedule(evLightningCloud,urand(7000,15000));
        events.schedule(evChainLightning,urand(12000,16000));
        events.schedule(evForkedLightning,urand(8000,12000));
    }
    void executeEvent(uint32_t id) override {
        switch(id) {
            // CastSpell(x, y, z) at the target's position: the cloud's destination there.
            case evLightningCloud:if(const uint64_t t=selectTarget(Select::Random,0))doCast(t,kLightningCloud);
                events.schedule(evLightningCloud,urand(9000,20000));break;
            case evChainLightning:if(const uint64_t t=selectTarget(Select::Random,0))doCast(t,kChainLightning);
                events.schedule(evChainLightning,urand(12000,24000));break;
            case evForkedLightning:doCastAOE(kForkedLightning);events.schedule(evForkedLightning,urand(8000,20000));break;
        }
    }
};

// go_brazier_of_madness (instance_zulgurub.cpp) GossipHello: nothing once the instance holds its Edge of Madness boss
// (DATA_EDGE_OF_MADNESS, set when the boss is created and never cleared); otherwise the boss of the first running world event
// of the four at the summoning spot (TEMPSUMMON_CORPSE_TIMED_DESPAWN, 2 h). It returns false: the button's own use follows.
// The instance's mark is not saved: a restarted realm forgets it.
static constexpr uint32_t kLocalBrazierOfMadness=180327;
static constexpr std::pair<uint32_t,uint32_t> kLocalEdgeOfMadnessBosses[]{{27,15082},{28,15083},{29,15084},{30,15085}};
std::unordered_set<uint32_t> edgeOfMadnessInstances;
void brazierOfMadnessUsed(const LocalGameObject& o,const LocalRealmPlayer& p,const std::vector<LocalRealmPlayer*>& players) {
    if(o.entry!=kLocalBrazierOfMadness||!p.instanceId||edgeOfMadnessInstances.contains(p.instanceId))return;
    for(const auto& [event,boss]:kLocalEdgeOfMadnessBosses) {
        if(!std::binary_search(activeWorldEvents.begin(),activeWorldEvents.end(),event))continue;
        if(npcSummonAt(o.mapId,p.instanceId,0,boss,-11901.229f,-1906.366f,65.358f,0.942f,kLocalSummonCorpseTimed,7200000,0,players)) {
            edgeOfMadnessInstances.insert(p.instanceId);
            LOG_INFO("[LOCAL_BOSS] Brazier of Madness instance=",p.instanceId," boss=",boss," event=",event);
        }
        break;
    }
}

// ---------------------------------------------------------------- Zul'Gurub: High Priest Thekal
// boss_thekal.cpp: Thekal and his zealots Lor'Khan and Zath (the instance's DATA_THEKAL / DATA_LORKHAN / DATA_ZATH
// are the one creature of the entry in the instance). A zealot's death tells Thekal (SetData); 10 s later the zealot rises
// again (Creature::Respawn, then the zone in combat) unless all three are down. Not kept: the idle emote loops and
// LoadEquipment (presentation).
static constexpr uint32_t kLocalThekal=14509,kLocalZealotLorkhan=11347,kLocalZealotZath=11348;
/// The instance's creature of the entry, dead or despawned included (InstanceScript::GetCreature).
LocalRealmNpc* thekalEncounterCreature(const LocalRealmNpc& near,uint32_t entry) {
    for(auto& m:npcs)if(m.entry==entry&&m.mapId==near.mapId&&m.instanceId==near.instanceId&&!m.npcUnsummoned&&!m.npcSummonType)return &m;
    return nullptr;
}

// port 14509 boss_thekal EasternKingdoms/ZulGurub/boss_thekal.cpp
// High Priest Thekal: Mortal Cleave on his victim at 4 s (15-20 s), Silence at 9 s (20-25 s), Bloodlust on himself at
// 16 s (20-28 s). Damage that would kill him outside Tiger Form leaves him at 1 health: the first time he lies down (not
// selectable, passive, UNIT_STAND_STATE_DEAD, his threat reset; emote 2) - once Lor'Khan and Zath are down as well he
// stands 3 s later with the Resurrection Impact Visual, says 0, and 6 s after that takes Tiger Form at full health:
// Frenzy every 30 s, Force Punch on his victim at 4 s (16-21 s), Charge at a random target beyond 8 yd at 12 s (15-22 s;
// his threat reset, that target attacked), his tigers at 25 s (10-14 s), Enrage once below 20 %. Otherwise he rises 10 s
// later at full health. Summon Zulian Guardians (24183: two 15068 at TARGET_DEST_CASTER_BACK, radius 5 yd, 4 min) is
// carried as the two summons behind him. At his death both zealots die; his reset resets theirs.
struct PortThekal : LocalBossAI {
    enum : uint32_t { kCharge=24193, kEnrage=8269, kForcePunch=24189, kFrenzy=8269, kMortalCleave=22859, kResurrectionVisual=24171,
                      kSilence=22666, kTigerForm=24169, kBloodlust=24185, kZulianGuardian=15068 };
    enum : uint8_t { kSayAggro=0, kSayDeath=1, kEmoteDies=2 };
    bool lorkhanDied=false,zathDied=false,wasDead=false;
    explicit PortThekal(Impl& owner,const LocalRealmNpc& n):LocalBossAI(owner,n){}
    void setStandState(uint8_t state) {
        if(!self->npcBytes1Set){const auto* addon=localCreatureAddon(self->spawnId,self->entry);self->npcBytes1=addon?addon->standState:0u;self->npcBytes1Set=true;}
        self->npcBytes1=(self->npcBytes1&~0xFFu)|state;
    }
    void reset() override {
        _reset();
        lorkhanDied=zathDied=wasDead=false;
        scheduler.cancelAll();
        setStandState(0);setReactState(2);removeAurasDueToSpell(kFrenzy);setUnitFlag(kLocalUnitFlagNotSelectable,false);
        for(const uint32_t z:{kLocalZealotLorkhan,kLocalZealotZath})
            if(auto* m=g.thekalEncounterCreature(me(),z);m&&!m->dead)if(auto* ai=g.bindAI(*m,players()))ai->reset();
    }
    void justDied(uint64_t) override {
        _justDied();talk(kSayDeath);
        for(const uint32_t z:{kLocalZealotLorkhan,kLocalZealotZath})
            if(auto* m=g.thekalEncounterCreature(me(),z);m&&!m->dead)g.npcKillSelf(*m,players());
    }
    void justEngagedWith(uint64_t) override {
        _justEngagedWith();
        scheduler.cancelAll();
        scheduler.schedule(4000,[this](LocalTaskContext& c){doCastVictim(kMortalCleave);c.repeat(15000,20000);})
            .schedule(9000,[this](LocalTaskContext& c){doCastVictim(kSilence);c.repeat(20000,25000);})
            .schedule(16000,[this](LocalTaskContext& c){doCastSelf(kBloodlust);c.repeat(20000,28000);});
    }
    void setData(uint32_t,uint32_t data) override {
        updateZealotStatus(data,true);
        checkPhaseTransition();
        scheduler.schedule(10000,[this,data](LocalTaskContext&){if(!lorkhanDied||!zathDied||!wasDead)reviveZealot(data);});
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        if(!unitHasAura(guid,kTigerForm)&&damage>=self->health) {
            damage=self->health?self->health-1:0;
            if(!wasDead) {
                // AttackStop is not modelled as a cleared victim: passive, he neither swings nor chases while down.
                setUnitFlag(kLocalUnitFlagNotSelectable,true);setReactState(0);setStandState(7);
                resetAllThreat();
                wasDead=true;
                checkPhaseTransition();
                talk(kEmoteDies);
            }
        }
        LocalBossAI::damageTaken(attacker,damage);
    }
    void doAction(int32_t action) override {
        if(action!=1)return; // ACTION_RESSURRECT
        self->npcBytes1=0;self->npcBytes1Set=true; // SetUInt32Value(UNIT_FIELD_BYTES_1, 0)
        setUnitFlag(kLocalUnitFlagNotSelectable,false);setFaction(0);setReactState(2);
        self->health=self->maxHealth;
        wasDead=false;
    }
    void updateAI(uint32_t diff) override {
        // IsEngaged rather than the victim: while he lies down his threat list holds.
        if(!engaged())return;
        if(!updateVictim()&&self->npcReactState!=0)return;
        scheduler.update(diff);
        if(self->npcReactState==2&&!casting())doMeleeAttackIfReady();
    }
    void reviveZealot(uint32_t zealot) {
        auto* m=g.thekalEncounterCreature(me(),zealot);
        if(!m)return;
        // Creature::Respawn(true): the dead zealot returns at its next update (the formation respawn's rule); SetInCombatWithZone
        // once it stands.
        if(m->dead){m->respawnTimer=0.f;g.respawnAt[m->guid]=g.now;}
        const uint64_t id=m->guid;
        scheduler.schedule(1000,[this,id](LocalTaskContext&){if(auto* z=g.npc(id);z&&!z->dead&&!z->npcDespawned)doZoneInCombat(z);});
        updateZealotStatus(zealot,false);
    }
    void updateZealotStatus(uint32_t zealot,bool dead) {
        if(zealot==kLocalZealotLorkhan)lorkhanDied=dead;
        else if(zealot==kLocalZealotZath)zathDied=dead;
    }
    void summonTigers() {
        // TARGET_DEST_CASTER_BACK at the radius: behind him.
        const float a=self->orientation+3.1415927f;
        for(int i=0;i<2;++i)summon(kZulianGuardian,self->x+5.f*std::cos(a),self->y+5.f*std::sin(a),self->z,self->orientation,kLocalSummonTimedOrDead,240000);
    }
    void checkPhaseTransition() {
        if(wasDead&&lorkhanDied&&zathDied) {
            scheduler.schedule(3000,[this](LocalTaskContext&){
                setStandState(0);
                doCastSelf(kResurrectionVisual,true);
                scheduler.schedule(50,[this](LocalTaskContext&){talk(kSayAggro);});
                scheduler.schedule(6000,[this](LocalTaskContext&){
                    doCastSelf(kTigerForm);
                    self->health=self->maxHealth;
                    setReactState(2);setUnitFlag(kLocalUnitFlagNotSelectable,false);
                    scheduler.schedule(30000,[this](LocalTaskContext& c){doCastSelf(kFrenzy);c.repeat();})
                        .schedule(4000,[this](LocalTaskContext& c){doCastVictim(kForcePunch);c.repeat(16000,21000);})
                        .schedule(12000,[this](LocalTaskContext& c){
                            // SelectTarget(Random, 0, -8.0f): beyond 8 yd (the charge's minimum range).
                            if(const uint64_t t=selectTarget(Select::Random,0,-8.f)) {
                                doCast(t,kCharge);
                                resetAllThreat();
                                attackStart(me(),t);
                            }
                            c.repeat(15000,22000);
                        })
                        .schedule(25000,[this](LocalTaskContext& c){summonTigers();c.repeat(10000,14000);});
                    scheduleHealthCheck({20},[this]{doCastSelf(kEnrage);});
                });
            });
        } else {
            scheduler.schedule(10000,[this](LocalTaskContext&){if(!(wasDead&&lorkhanDied&&zathDied))doAction(1);});
        }
    }
};

/// 4.1457 the zealots' shared part: ScriptedAI with its own TaskScheduler (it holds while casting), the swing only while
/// engaged, and at the death emote 0 and Thekal's SetData(ACTION_RESSURRECT, the zealot).
struct PortThekalZealot : LocalCreatureAI {
    explicit PortThekalZealot(Impl& owner,const LocalRealmNpc& n):LocalCreatureAI(owner,n){scheduler.setValidator([this]{return !casting();});}
    void reset() override {scheduler.cancelAll();}
    void justDied(uint64_t) override {
        talk(0);
        if(auto* t=g.thekalEncounterCreature(me(),kLocalThekal);t&&!t->dead)setDataOn(*t,1,entry);
    }
    void updateAI(uint32_t diff) override {
        if(!engaged())return;
        if(!updateVictim())return;
        scheduler.update(diff);
        if(!casting())doMeleeAttackIfReady();
    }
};

// port 11347 npc_zealot_lorkhan EasternKingdoms/ZulGurub/boss_thekal.cpp
// Zealot Lor'Khan: Shield on the zealot at 1 s (1 min), Disarm on the victim at 6 s (15-25 s), Greater Heal at 32 s
// (15-20 s): on the zealot when its health share is at or below Thekal's or Zath's, else on the lower of Zath and Thekal.
struct PortZealotLorkhan : PortThekalZealot {
    enum : uint32_t { kShield=20545, kGreaterHeal=24208, kDisarm=6713 };
    using PortThekalZealot::PortThekalZealot;
    static float pct(const LocalRealmNpc& m){return m.maxHealth?float(m.health)*100.f/float(m.maxHealth):0.f;}
    void justEngagedWith(uint64_t) override {
        scheduler.cancelAll();
        scheduler.schedule(1000,[this](LocalTaskContext& c){doCastSelf(kShield);c.repeat(60000);})
            .schedule(32000,[this](LocalTaskContext& c){
                auto* thekal=g.thekalEncounterCreature(me(),kLocalThekal);
                auto* zath=g.thekalEncounterCreature(me(),kLocalZealotZath);
                if(!thekal||!zath)return;
                if(pct(me())<=pct(*thekal)||pct(me())<=pct(*zath))doCastSelf(kGreaterHeal);
                else if(pct(*zath)<=pct(*thekal))doCast(zath->guid,kGreaterHeal);
                else doCast(thekal->guid,kGreaterHeal);
                c.repeat(15000,20000);
            })
            .schedule(6000,[this](LocalTaskContext& c){doCastVictim(kDisarm);c.repeat(15000,25000);});
    }
};

// port 11348 npc_zealot_zath EasternKingdoms/ZulGurub/boss_thekal.cpp
// Zealot Zath: Sweeping Strikes at 13 s (1 min), Bloodlust at 16 s (22-26 s), Sinister Strike at 8 s (8-16 s),
// Gouge at 25 s (17-27 s; the victim's threat then taken to nothing), Kick at 18 s (15-25 s), Blind at 5 s (10-20 s).
struct PortZealotZath : PortThekalZealot {
    enum : uint32_t { kSweepingStrikes=18765, kSinisterStrike=15581, kGouge=12540, kKick=15614, kBlind=21060, kBloodlust=24185 };
    using PortThekalZealot::PortThekalZealot;
    void justEngagedWith(uint64_t) override {
        scheduler.cancelAll();
        scheduler.schedule(13000,[this](LocalTaskContext& c){doCastSelf(kSweepingStrikes);c.repeat(60000);})
            .schedule(16000,[this](LocalTaskContext& c){doCastSelf(kBloodlust);c.repeat(22000,26000);})
            .schedule(8000,[this](LocalTaskContext& c){doCastVictim(kSinisterStrike);c.repeat(8000,16000);})
            .schedule(25000,[this](LocalTaskContext& c){
                doCastVictim(kGouge);
                if(const uint64_t v=victim())modifyThreatByPercent(v,-100);
                c.repeat(17000,27000);
            })
            .schedule(18000,[this](LocalTaskContext& c){doCastVictim(kKick);c.repeat(15000,25000);})
            .schedule(5000,[this](LocalTaskContext& c){doCastVictim(kBlind);c.repeat(10000,20000);});
    }
};

// ---------------------------------------------------------------- Ruins of Ahn'Qiraj: Kurinnaxx
// port 15348 boss_kurinnaxx Kalimdor/RuinsOfAhnQiraj/boss_kurinnaxx.cpp
// Kurinnaxx: Mortal Wound on his victim at 8-10 s (8-10 s), a Sand Trap under a random player within 100 yd that is
// not his victim at 5-15 s (5-15 s), Wide Slash at 10-15 s (12-15 s), Thrash at 16 s (16 s), Enrage once below 30 %. At
// his death Ossirian (the instance's DATA_OSSIRIAN) says 5. The Sand Trap (25648: the target's SUMMON_OBJECT_WILD of
// 180647 at its feet for 60 s, Kurinnaxx its original caster) is carried as Kurinnaxx's own object there; its go_sand_trap
// Use(kurinnaxx) 5 s later fires the trap's 25656 from the object with him as the caster (objectTrapFire; a type 1 trap
// leaves after it). Not kept: m_CombatDistance 50, General Andorov summoned by the killer (npc_general_andorov is not
// ported), and a trap still pending once Kurinnaxx is dead does not fire.
struct PortKurinnaxx : LocalBossAI {
    enum : uint32_t { kMortalWound=25646, kSandTrapEffect=25656, kEnrage=26527, kWideSlash=25814, kThrash=3391,
                      kSandTrapObject=180647, kOssirian=15339 };
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        scheduler.schedule(8000,10000,[this](LocalTaskContext& c){doCastVictim(kMortalWound);c.repeat(8000,10000);})
            .schedule(5000,15000,[this](LocalTaskContext& c){
                if(const uint64_t t=selectTarget(Select::Random,0,100.f,true,false))sandTrap(t);
                c.repeat(5000,15000);
            })
            .schedule(10000,15000,[this](LocalTaskContext& c){doCastSelf(kWideSlash);c.repeat(12000,15000);})
            .schedule(16000,[this](LocalTaskContext& c){doCastSelf(kThrash);c.repeat(16000);});
        scheduleHealthCheck({30},[this]{doCastSelf(kEnrage);});
    }
    void sandTrap(uint64_t target) {
        float x,y,z;
        if(!unitPosition(target,x,y,z))return;
        auto* trap=g.summonObject(me(),kSandTrapObject,x,y,z,self->orientation,60000,true,0,0,players());
        if(!trap)return;
        const uint64_t id=trap->guid;
        g.creatureTimedEvent(guid,5000,[id](Impl& w,LocalRealmNpc& m,const std::vector<LocalRealmPlayer*>& ps){
            if(auto* o=w.transientObject(id))w.objectTrapFire(*o,m,nullptr,ps);
        });
    }
    void justDied(uint64_t killer) override {
        for(auto& m:g.npcs)if(m.entry==kOssirian&&m.mapId==self->mapId&&m.instanceId==self->instanceId&&!m.dead&&!m.npcUnsummoned){talkOf(m,5);break;}
        LocalBossAI::justDied(killer);
    }
};

// ---------------------------------------------------------------- Battle for Mount Hyjal: Rage Winterchill, Anetheron
// both come with the Hyjal waves (instance_hyjal.cpp summons them; their DoAction walks the base charge and patrol
// paths). 4.1477 the wave event is ported (local_instance_ports.inc): DoAction (instance_hyjal's OnCreatureCreate with the
// boss wave) says SAY_ONSPAWN 1.2 s later and, for its own wave, walks one of the Alliance base's three charges; a charge's
// end walks one of the base's three patrols (repeating) 1 s later (LocalHyjalDelayedMove, local_boss_ports_events.inc).

// port 17767 boss_rage_winterchill Kalimdor/CavernsOfTime/BattleForMountHyjal/boss_rage_winterchill.cpp
// Rage Winterchill: Frost Armor on himself at 18-24 s (30-45 s), Icebolt at a random target at 5-9 s (9-15 s), Frost
// Nova at a random target within 45 yd at 12-17 s (25-30 s; says 3 when cast) - these three the frost group - Death and Decay
// at a random target within 40 yd at 21-28 s (45 s; when cast he says 2 and the frost group waits 15 s more), Enrage at
// 10 min (5 min). He says 1 at a kill, 0 at his death.
struct PortRageWinterchill : LocalBossAI {
    enum : uint32_t { kFrostArmor=31256, kDeathAndDecay=31258, kFrostNova=31250, kIcebolt=31249, kEnrage=26662 };
    enum : uint8_t { kSayDeath=0, kSaySlay=1, kSayDecay=2, kSayNova=3, kSayOnSpawn=4, kGroupFrost=1 };
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        scheduler.scheduleGroup(18000,24000,kGroupFrost,[this](LocalTaskContext& c){doCastSelf(kFrostArmor);c.repeat(30000,45000);})
            .scheduleGroup(5000,9000,kGroupFrost,[this](LocalTaskContext& c){doCastRandomTarget(kIcebolt);c.repeat(9000,15000);})
            .scheduleGroup(12000,17000,kGroupFrost,[this](LocalTaskContext& c){
                if(doCastRandomTarget(kFrostNova,0,45.f))talk(kSayNova);
                c.repeat(25000,30000);
            })
            .schedule(21000,28000,[this](LocalTaskContext& c){
                if(doCastRandomTarget(kDeathAndDecay,0,40.f)){talk(kSayDecay);c.delayGroup(kGroupFrost,15000);}
                c.repeat(45000);
            })
            .schedule(600000,[this](LocalTaskContext& c){doCastSelf(kEnrage);c.repeat(300000);});
    }
    // DoAction: Talk(SAY_ONSPAWN, 1200ms); its own wave's charge. PathEndReached: the patrol 1 s after a charge.
    uint32_t onSpawnTalkMs=0;
    LocalHyjalDelayedMove delayed;
    void doAction(int32_t action) override {
        onSpawnTalkMs=1200;
        if(action==LocalHyjalPaths::kDataWinterchill)moveWaypoint(urand(LocalHyjalPaths::kAllianceCharge1,LocalHyjalPaths::kAllianceCharge3),false);
    }
    void pathEndReached(uint32_t path) override {
        if(path>=LocalHyjalPaths::kAllianceCharge1&&path<=LocalHyjalPaths::kAllianceCharge3)
            delayed.set(urand(LocalHyjalPaths::kAlliancePatrol1,LocalHyjalPaths::kAlliancePatrol3),true);
    }
    void updateAI(uint32_t diff) override {
        if(onSpawnTalkMs){if(onSpawnTalkMs>diff)onSpawnTalkMs-=diff;else{onSpawnTalkMs=0;talk(kSayOnSpawn);}}
        delayed.update(*this,diff);
        LocalBossAI::updateAI(diff);
    }
    void killedUnit(uint64_t victim) override {if(!self->dead)talk(kSaySlay,victim);}
    void justDied(uint64_t killer) override {talk(kSayDeath);LocalBossAI::justDied(killer);}
};

// port 17808 boss_anetheron Kalimdor/CavernsOfTime/BattleForMountHyjal/boss_anetheron.cpp
// Anetheron: Carrion Swarm at a random target within 60 yd at 20-28 s (10-15 s; says 2 when cast), Sleep at 25-32 s
// (35-48 s; says 3 first) at a random player not his victim, Inferno at a random target at 30-48 s (50-55 s; says 4 when
// cast), Enrage at 10 min (5 min). His summon (the Towering Infernal of Inferno) casts Infernal Stun and takes the zone in
// combat. He says 1 at a kill, 0 at his death. (spell_anetheron_sleep's filter: the decoder's victim-excluded area.)
struct PortAnetheron : LocalBossAI {
    enum : uint32_t { kCarrionSwarm=31306, kSleep=31298, kInferno=31299, kEnrage=26662, kInfernalStun=31302 };
    enum : uint8_t { kSayDeath=0, kSaySlay=1, kSaySwarm=2, kSaySleep=3, kSayInferno=4, kSayOnSpawn=5 };
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        scheduler.schedule(20000,28000,[this](LocalTaskContext& c){
                if(doCastRandomTarget(kCarrionSwarm,0,60.f,false))talk(kSaySwarm);
                c.repeat(10000,15000);
            })
            .schedule(25000,32000,[this](LocalTaskContext& c){
                talk(kSaySleep);
                doCastRandomTarget(kSleep,0,0.f,true,false,false);
                c.repeat(35000,48000);
            })
            .schedule(30000,48000,[this](LocalTaskContext& c){
                if(doCastRandomTarget(kInferno))talk(kSayInferno);
                c.repeat(50000,55000);
            })
            .schedule(600000,[this](LocalTaskContext& c){doCastSelf(kEnrage);c.repeat(300000);});
    }
    void justSummoned(LocalRealmNpc& s) override {
        castSpellBy(s,0,kInfernalStun); // summon->AI()->DoCast(SPELL_INFERNAL_STUN)
        doZoneInCombat(&s);
        LocalBossAI::justSummoned(s);
    }
    // DoAction: Talk(SAY_ONSPAWN, 1200ms); its own wave's charge. PathEndReached: the patrol 1 s after a charge.
    uint32_t onSpawnTalkMs=0;
    LocalHyjalDelayedMove delayed;
    void doAction(int32_t action) override {
        onSpawnTalkMs=1200;
        if(action==LocalHyjalPaths::kDataAnetheron)moveWaypoint(urand(LocalHyjalPaths::kAllianceCharge1,LocalHyjalPaths::kAllianceCharge3),false);
    }
    void pathEndReached(uint32_t path) override {
        if(path>=LocalHyjalPaths::kAllianceCharge1&&path<=LocalHyjalPaths::kAllianceCharge3)
            delayed.set(urand(LocalHyjalPaths::kAlliancePatrol1,LocalHyjalPaths::kAlliancePatrol3),true);
    }
    void updateAI(uint32_t diff) override {
        if(onSpawnTalkMs){if(onSpawnTalkMs>diff)onSpawnTalkMs-=diff;else{onSpawnTalkMs=0;talk(kSayOnSpawn);}}
        delayed.update(*this,diff);
        LocalBossAI::updateAI(diff);
    }
    void killedUnit(uint64_t victim) override {if(!self->dead)talk(kSaySlay,victim);}
    void justDied(uint64_t killer) override {talk(kSayDeath);LocalBossAI::justDied(killer);}
};

// ---------------------------------------------------------------- Battle for Mount Hyjal: Kaz'rogal, Azgalor
// the Horde base's two bosses come with the Hyjal waves (instance_hyjal.cpp: creature_summon_groups 26 and 35 of the
// map); DoAction (OnCreatureCreate with the boss wave) says SAY_ONSPAWN 1.2 s later and, for its own wave, walks the Horde
// base's boss path (HORDE_BOSS_PATH 178527, not repeating).
struct LocalHyjalHordeBoss {
    static constexpr uint32_t kHordeBossPath=178527;
};

// port 17888 boss_kazrogal Kalimdor/CavernsOfTime/BattleForMountHyjal/boss_kazrogal.cpp
// Kaz'rogal: Malevolent Cleave at his victim at 6-21 s (again at that interval), War Stomp at 12-18 s when a unit
// stands within 12 yd (15-30 s; else checked again 1.2 s later), Cripple at a random unit within 20 yd at 15 s (12-20 s),
// Mark of Kaz'rogal at himself at 45 s (says 1) - again 45 s less 5 s per mark cast, at least 10 s. He says 0 at a kill
// (alive). Mark of Kaz'rogal (spell_mark_of_kazrogal) is the decoder's kind 20 mechanism: the units with mana around him
// lose 600 mana a second, a holder below 600 mana casts 31463 at itself and its allies around it. Malevolent Cleave's
// SPELL_ATTR0_CU_SHARE_DAMAGE shares the damage among its one target (npc_spell_scripts.py SHARE_DAMAGE). Not kept: his
// death sound (PlayDirectSound 11018: the realm plays no sound).
struct PortKazrogal : LocalBossAI {
    enum : uint32_t { kMalevolentCleave=31436, kWarStomp=31480, kCripple=31477, kMark=31447 };
    enum : uint8_t { kSaySlay=0, kSayMark=1, kSayOnSpawn=2 };
    uint8_t markCounter=0;
    uint32_t onSpawnTalkMs=0;
    using LocalBossAI::LocalBossAI;
    void reset() override {markCounter=0;LocalBossAI::reset();}
    uint32_t markRepeatTimer() {
        ++markCounter;
        const int32_t timer=45000-5000*int32_t(markCounter);
        return timer<=10000?10000u:uint32_t(timer);
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        // TaskScheduler::Schedule(min, max, task) with context.Repeat(): the same interval again (the drawn one).
        const uint32_t cleave=urand(6000,21000);
        scheduler.schedule(cleave,[this,cleave](LocalTaskContext& c){doCastVictim(kMalevolentCleave);c.repeat(cleave);})
            .schedule(12000,18000,[this](LocalTaskContext& c){
                if(selectTarget(Select::Random,0,12.f)){doCastAOE(kWarStomp);c.repeat(15000,30000);}
                else c.repeat(1200);
            })
            .schedule(15000,[this](LocalTaskContext& c){doCastRandomTarget(kCripple,0,20.f);c.repeat(12000,20000);})
            .schedule(45000,[this](LocalTaskContext& c){
                doCastSelf(kMark);
                talk(kSayMark);
                c.repeat(markRepeatTimer());
            });
    }
    void doAction(int32_t action) override {
        onSpawnTalkMs=1200;
        if(action==LocalHyjalPaths::kDataKazrogal)moveWaypoint(LocalHyjalHordeBoss::kHordeBossPath,false);
    }
    void updateAI(uint32_t diff) override {
        if(onSpawnTalkMs){if(onSpawnTalkMs>diff)onSpawnTalkMs-=diff;else{onSpawnTalkMs=0;talk(kSayOnSpawn);}}
        LocalBossAI::updateAI(diff);
    }
    void killedUnit(uint64_t victim) override {if(!self->dead)talk(kSaySlay,victim);}
};

// port 17842 boss_azgalor Kalimdor/CavernsOfTime/BattleForMountHyjal/boss_azgalor.cpp
// Azgalor: Cleave at his victim at 10-16 s (8-16 s), Rain of Fire at a random unit within 40 yd (not only players) at
// 20-25 s (12-35 s), Howl of Azgalor around himself at 30 s (18-20 s), Berserk at 10 min (5 min). He says 1 at a kill
// (alive), 0 at his death. Not kept: Doom (31347) and its Talk(SAY_DOOM) at 45-55 s - the decoder runs no character's
// instakill (Doom's periodic tick: the holder summons a Lesser Doomguard 31350 and dies, AuraEffect's special case; and
// spell_azgalor_doom_aura's summon at an earlier death), so Doom is refused; the Lesser Doomguards come with it. Rain of
// Fire keeps its area damage alone (npc_spell_scripts.py: its lingering burn 31341 is dropped). His death's Archimonde
// call (ACTION_BECOME_ACTIVE_AND_CHANNEL and SAY_ARCHIMONDE_INTRO 25 s later): Archimonde is not ported.
struct PortAzgalor : LocalBossAI {
    enum : uint32_t { kRainOfFire=31340, kHowl=31344, kCleave=31345, kBerserk=26662 };
    enum : uint8_t { kSayDeath=0, kSaySlay=1, kSayOnSpawn=3 };
    uint32_t onSpawnTalkMs=0;
    using LocalBossAI::LocalBossAI;
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        scheduler.schedule(10000,16000,[this](LocalTaskContext& c){doCastVictim(kCleave);c.repeat(8000,16000);})
            .schedule(20000,25000,[this](LocalTaskContext& c){doCastRandomTarget(kRainOfFire,0,40.f,false);c.repeat(12000,35000);})
            .schedule(30000,[this](LocalTaskContext& c){doCastAOE(kHowl);c.repeat(18000,20000);})
            .schedule(600000,[this](LocalTaskContext& c){doCastSelf(kBerserk);c.repeat(300000);});
    }
    void doAction(int32_t action) override {
        onSpawnTalkMs=1200;
        if(action==LocalHyjalPaths::kDataAzgalor)moveWaypoint(LocalHyjalHordeBoss::kHordeBossPath,false);
    }
    void updateAI(uint32_t diff) override {
        if(onSpawnTalkMs){if(onSpawnTalkMs>diff)onSpawnTalkMs-=diff;else{onSpawnTalkMs=0;talk(kSayOnSpawn);}}
        LocalBossAI::updateAI(diff);
    }
    void killedUnit(uint64_t victim) override {if(!self->dead)talk(kSaySlay,victim);}
    void justDied(uint64_t killer) override {talk(kSayDeath);LocalBossAI::justDied(killer);}
};

// ---------------------------------------------------------------- Naxxramas: Heigan the Unclean
// instance_naxxramas.cpp keeps the Plague Fissures (the objects of display 1287 / 6785) in four sections around
// Heigan's spot (GetEruptionSection) and, at SetData(DATA_HEIGAN_ERUPTION, section), every fissure outside that section
// casts Eruption (29371). The fissures (GAMEOBJECT_TYPE_TRAP of diameter 0: only a script fires them) are not in the
// instance catalog; the port stands them as Heigan's own trap objects at their spawn points (gameobject rows of map 533,
// both difficulties) for as long as he lives, and fires them with him as the caster (objectTrapFire).
static constexpr float kLocalHeiganFissures[][3]={
    {2737.170f,-3675.160f,274.317f},{2738.400f,-3703.130f,274.385f},{2740.490f,-3692.130f,274.387f},{2743.090f,-3671.320f,274.317f},
    {2746.130f,-3700.190f,274.317f},{2747.130f,-3684.350f,274.352f},{2749.340f,-3662.210f,274.352f},{2752.930f,-3706.520f,274.317f},
    {2752.930f,-3693.020f,274.317f},{2754.010f,-3673.770f,274.387f},{2754.190f,-3718.120f,274.317f},{2755.240f,-3649.900f,274.317f},
    {2757.850f,-3659.560f,274.317f},{2758.160f,-3667.130f,274.352f},{2760.580f,-3688.310f,274.387f},{2761.820f,-3711.920f,274.315f},
    {2763.330f,-3680.530f,274.352f},{2763.550f,-3654.040f,274.317f},{2764.290f,-3698.090f,274.422f},{2765.330f,-3728.610f,274.315f},
    {2765.770f,-3718.730f,274.317f},{2769.250f,-3671.420f,274.422f},{2772.080f,-3692.150f,274.352f},{2772.290f,-3711.440f,274.422f},
    {2774.300f,-3660.660f,274.317f},{2774.960f,-3701.130f,274.317f},{2774.990f,-3731.790f,274.387f},{2776.160f,-3721.790f,274.387f},
    {2777.410f,-3677.640f,274.387f},{2778.430f,-3651.310f,274.317f},{2781.560f,-3671.000f,274.352f},{2782.400f,-3660.400f,274.315f},
    {2783.360f,-3688.360f,274.385f},{2784.170f,-3724.730f,274.385f},{2787.260f,-3654.130f,274.317f},{2787.400f,-3730.940f,273.616f},
    {2792.330f,-3684.130f,274.317f},{2793.240f,-3664.130f,274.317f},{2795.810f,-3677.560f,274.073f},{2800.150f,-3682.710f,274.352f},
    {2802.510f,-3664.730f,274.317f},{2802.930f,-3675.300f,273.667f},{2805.960f,-3691.670f,274.317f},{2810.560f,-3680.580f,274.317f},
    {2812.000f,-3671.980f,274.073f},{2821.090f,-3691.970f,275.804f},
};
static constexpr uint32_t kLocalHeiganFissureObject=181510;
static uint8_t localHeiganEruptionSection(float x,float y) {
    constexpr float hx=2796.f,hy=-3707.f;
    constexpr float slopes[3]={(-3685.f-hy)/(2724.f-hx),(-3647.f-hy)/(2749.f-hx),(-3637.f-hy)/(2771.f-hx)};
    y-=hy;
    if(y<1.f)return 0;
    x-=hx;
    if(x>-1.f)return 3;
    const float slope=y/x;
    for(uint8_t i=0;i<3;++i)if(slope>slopes[i])return i;
    return 3;
}

// port 15936 boss_heigan Northrend/Naxxramas/boss_heigan.cpp
// Heigan the Unclean: the slow dance - aggressive, the zone in combat, Spell Disruption at 12-15 s (10 s), Decrepit
// Fever at 17 s (22-25 s), an eruption at 15 s then every 10 s (says 2), the fast dance at 90 s; the fast dance - emotes 4
// and 6, passive, his cast and movement stopped, Teleport Self, facing 2.40, Plague Cloud 1 s later, an eruption at 7 s then
// every 4 s, the slow dance again at 45 s (emote 5). An eruption spares the current section, which sweeps from the third to
// the first and back. He says 0 at the pull, 1 at a player's kill, emote 3 at his death. Not kept: the Safety Dance check
// every 5 s (the achievement and the immortal data alone) and AttackStop as a cleared victim (passive, he does not swing).
struct PortHeigan : LocalBossAI {
    enum : uint32_t { kSpellDisruption=29310, kDecrepitFever=29998, kPlagueCloud=29350, kTeleportSelf=30211 };
    enum : uint8_t { kSayAggro=0, kSaySlay=1, kSayTaunt=2, kEmoteDeath=3, kEmoteDance=4, kEmoteDanceEnd=5, kSayDance=6 };
    uint8_t currentSection=3;
    bool moveRight=true;
    LocalTaskScheduler eruptions;
    std::vector<uint64_t> fissures;
    explicit PortHeigan(Impl& owner,const LocalRealmNpc& n):LocalBossAI(owner,n){
        eruptions.setRandom([this](uint32_t lo,uint32_t hi){return g.smartRoll(lo,hi);});
    }
    void reset() override {
        LocalBossAI::reset();
        currentSection=3;moveRight=true;
        eruptions.cancelAll();
        placeFissures();
        setInstanceCriteria(7264,7548,true); // 4.1871 SetBossState(BOSS_HEIGAN, NOT_STARTED): _heiganAchievement = true
    }
    /// 4.1871 CheckSafetyDance: a dead character inside Heigan's boundary (instance_naxxramas' circle of 56 yd around
    /// (2772.57, -3685.28) and rectangle 2723..2826 x -3736..-3641) fails The Safety Dance (DATA_DANCE_FAIL).
    void checkSafetyDance() {
        for(const auto* p:players()) {
            if(!p||!p->dead||p->mapId!=self->mapId||p->instanceId!=self->instanceId)continue;
            const float dx=p->x-2772.57f,dy=p->y+3685.28f;
            if(dx*dx+dy*dy>56.f*56.f||p->x<2723.f||p->x>2826.f||p->y<-3736.f||p->y>-3641.f)continue;
            setInstanceCriteria(7264,7548,false);failInstanceCriteria(7616);return; // 4.1877 and IMMORTAL_FAIL
        }
    }
    void placeFissures() {
        std::erase_if(fissures,[this](uint64_t id){return !g.transientObject(id);});
        if(!fissures.empty())return;
        for(const auto& f:kLocalHeiganFissures)
            if(auto* o=g.summonObject(me(),kLocalHeiganFissureObject,f[0],f[1],f[2],0.f,0,true,0,0,players()))fissures.push_back(o->guid);
    }
    void eruptSections(uint8_t section) {
        for(const auto id:fissures)
            if(auto* o=g.transientObject(id);o&&localHeiganEruptionSection(o->x,o->y)!=section)g.objectTrapFire(*o,me(),nullptr,players());
    }
    void killedUnit(uint64_t victim) override {if(playerUnit(victim)){talk(kSaySlay);naxxImmortalKill(victim);}} // 4.1877 IMMORTAL_FAIL
    void justDied(uint64_t killer) override {
        eruptions.cancelAll();
        LocalBossAI::justDied(killer);
        talk(kEmoteDeath);
        g.despawnObjects([this](const LocalTransientObject& o){return std::find(fissures.begin(),fissures.end(),o.guid)!=fissures.end();},players());
        fissures.clear();
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        setInCombatWithZone();
        talk(kSayAggro);
        startFightPhase(0);
    }
    void eruptionStep(bool taunt) {
        eruptSections(currentSection);
        if(currentSection==3)moveRight=false;
        else if(currentSection==0)moveRight=true;
        moveRight?++currentSection:--currentSection;
        if(taunt)talk(kSayTaunt);
    }
    void startFightPhase(uint8_t phase) {
        currentSection=3;
        scheduler.cancelAll();
        eruptions.cancelAll();
        if(phase==0) {
            interruptNonMeleeSpells();
            setReactState(2);
            doZoneInCombat();
            scheduleTimedEvent(12000,15000,[this]{doCastSelf(kSpellDisruption);},10000);
            scheduleTimedEvent(0,17000,[this]{doCastSelf(kDecrepitFever);},22000,25000);
            eruptions.schedule(15000,[this](LocalTaskContext& c){eruptionStep(true);c.repeat(10000);})
                .schedule(90000,[this](LocalTaskContext&){startFightPhase(1);});
        } else {
            talk(kEmoteDance);talk(kSayDance);
            stopMoving();
            setReactState(0);
            castSpell(guid,kTeleportSelf);
            setFacing(2.40f);
            scheduler.schedule(1000,[this](LocalTaskContext&){doCastSelf(kPlagueCloud);});
            eruptions.schedule(7000,[this](LocalTaskContext& c){eruptionStep(false);c.repeat(4000);})
                .schedule(45000,[this](LocalTaskContext&){startFightPhase(0);talk(kEmoteDanceEnd);});
        }
        scheduleTimedEvent(5000,5000,[this]{checkSafetyDance();},5000); // 4.1871 ScheduleTimedEvent(5s, CheckSafetyDance, 5s)
    }
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        eruptions.update(diff);
        scheduler.update(diff);
        if(self->npcReactState==2)doMeleeAttackIfReady();
    }
};

// ---------------------------------------------------------------- Naxxramas: the Four Horsemen
// instance_naxxramas.cpp's BOSS_HORSEMAN, as the port carries it: the four share one encounter - a horseman's pull
// puts the others in combat with the zone (IN_PROGRESS), a reset while some lie dead respawns those at home (NOT_STARTED
// with horsemen killed), and the last death summons the Four Horsemen Chest (181366, 25-man 193426) at its spot for 7 days.
// Not kept: the boundary evade (EVADE_REASON_BOUNDARY), the achievement data, the wing portal.
static constexpr uint32_t kLocalHorsemen[4]={16063,16065,30549,16064}; // HORSEMAN_ZELIEK, _BLAUMEUX, _RIVENDARE, _KORTHAZZ

// port 16063 boss_four_horsemen Northrend/Naxxramas/boss_four_horsemen.cpp
// Sir Zeliek, Lady Blaumeux, Baron Rivendare, Thane Korth'azz (one script by entry): at the pull says 0, passive, rides
// along its three corner points (MovePoint; the next one at MovementInform); at the last one aggressive, the zone in combat
// (Blaumeux and Zeliek then stand: MoveIdle). Its mark on itself (the area around it) at 24 s (12 s; Blaumeux / Zeliek 15 s),
// Berserk at 10 min (says 2), Rivendare / Korth'azz their primary spell at the victim at 10-15 s (15 s; says 1 first),
// Blaumeux / Zeliek their secondary at 15 s (15 s). Every update without an event Blaumeux and Zeliek attack the nearest
// player within 300 yd without melee and cast their bolt at the victim within 45 yd, else their punishment around them (emote
// 7). It says 3 at a player's kill, 4 at its death. Not kept: the run speed rate reset at the pull (SetSpeed).
// port 16064 boss_four_horsemen Northrend/Naxxramas/boss_four_horsemen.cpp
// port 16065 boss_four_horsemen Northrend/Naxxramas/boss_four_horsemen.cpp
// port 30549 boss_four_horsemen Northrend/Naxxramas/boss_four_horsemen.cpp
struct PortFourHorsemen : LocalBossAI {
    enum : uint32_t { kBerserk=26662 };
    enum : uint32_t { evMarkCast=1, evPrimarySpell=2, evSecondarySpell=3, evBerserk=4 };
    enum : uint8_t { kSayAggro=0, kSayTaunt=1, kSaySpecial=2, kSaySlay=3, kSayDeath=4, kEmoteRagecast=7 };
    static constexpr uint32_t kMark[4]={28835,28833,28834,28832},kPrimary[4]={57376,57374,28882,28884},kPunish[4]={57377,57381,0,0},kSecondary[4]={28883,28863,0,0};
    static constexpr float kWaypoints[12][4]={
        {2542.3f,-2984.1f,241.49f,5.362f},{2547.6f,-2999.4f,241.34f,5.049f},{2542.9f,-3015.0f,241.35f,4.654f},  // Thane
        {2498.3f,-2961.8f,241.28f,3.267f},{2487.7f,-2959.2f,241.28f,2.890f},{2469.4f,-2947.6f,241.28f,2.576f},  // Lady
        {2553.8f,-2968.4f,241.33f,5.757f},{2564.3f,-2972.5f,241.33f,5.890f},{2583.9f,-2971.6f,241.35f,0.008f},  // Baron
        {2534.5f,-2921.7f,241.53f,1.363f},{2523.5f,-2902.8f,241.28f,2.095f},{2517.8f,-2896.6f,241.28f,2.315f}}; // Sir
    uint8_t horsemanId=0,currentWaypoint=0,movementPhase=0; // MOVE_PHASE_NONE / STARTED / FINISHED
    explicit PortFourHorsemen(Impl& owner,const LocalRealmNpc& n):LocalBossAI(owner,n){
        for(uint8_t i=0;i<4;++i)if(kLocalHorsemen[i]==n.entry)horsemanId=i;
    }
    bool caster() const {return horsemanId<2;} // Lady Blaumeux, Sir Zeliek
    void reset() override {
        LocalBossAI::reset();
        nearTeleportTo(self->homeX,self->homeY,self->homeZ,self->orientation); // SetPosition(GetHomePosition())
        movementPhase=0;currentWaypoint=0;
        setReactState(2);setCombatMovement(true);
        events.reset();
        events.reschedule(evMarkCast,24000);events.reschedule(evBerserk,600000);
        if(!caster())events.reschedule(evPrimarySpell,urand(10000,15000));else events.reschedule(evSecondarySpell,15000);
        // NOT_STARTED with horsemen killed: the dead ones respawn at home.
        if(!engaged())for(const uint32_t e:kLocalHorsemen)for(auto* m:creaturesWithEntry(e))if(m->dead){m->respawnTimer=0.f;g.respawnAt[m->guid]=g.now;}
        // NOT_STARTED: _horsemanAchievement = true, EVENT_AND_THEY_WOULD_ALL_GO_DOWN_TOGETHER cancelled.
        if(!engaged()){setInstanceCriteria(7600,7601,true);instanceCounter(16063,-1);}
    }
    void moveToCorner() {
        currentWaypoint=uint8_t(entry==16064?0:entry==16065?3:entry==30549?6:9);
        const auto& w=kWaypoints[currentWaypoint];movePoint(currentWaypoint,w[0],w[1],w[2]);
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint)return;
        if(id%3==2) {
            movementPhase=2;
            setReactState(2);setInCombatWithZone();
            if(!updateVictim()&&!engaged()){enterEvadeModeOf(me());return;}
            if(caster())setCombatMovement(false); // MotionMaster Clear + MoveIdle
            return;
        }
        currentWaypoint=uint8_t(id+1);
    }
    void killedUnit(uint64_t victim) override {if(playerUnit(victim))talk(kSaySlay);}
    void justDied(uint64_t killer) override {
        LocalBossAI::justDied(killer);
        talk(kSayDeath);
        // DONE of a horseman: RescheduleEvent(EVENT_AND_THEY_WOULD_ALL_GO_DOWN_TOGETHER, 15s), whose firing fails And They Would
        // All Go Down Together - a horseman dying more than 15 s after the previous one (instance time in 0.1 s units, 0 = none yet).
        {
            const uint32_t at=uint32_t(g.now*10.0)+1,last=instanceCounter(16063,0);
            if(last&&at>last+150)setInstanceCriteria(7600,7601,false);
            instanceCounter(16063,-1);instanceCounter(16063,int32_t(at));
        }
        bool all=true;
        for(const uint32_t e:kLocalHorsemen){bool dead=false;for(auto* m:creaturesWithEntry(e))if(m->dead)dead=true;if(!dead)all=false;}
        if(all)g.summonObject(me(),raidMode(181366u,193426u),2514.8f,-2944.9f,245.55f,5.51f,7u*86400000u,false,0,0,players());
    }
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        // IN_PROGRESS: every horseman in combat with the zone.
        for(const uint32_t e:kLocalHorsemen)if(e!=entry)for(auto* m:creaturesWithEntry(e))if(!m->dead)doZoneInCombat(m);
        if(movementPhase==0) {
            talk(kSayAggro);
            setReactState(0);
            movementPhase=1;
            moveToCorner();
        }
    }
    void updateAI(uint32_t diff) override {
        if(movementPhase==1&&currentWaypoint) {
            const auto& w=kWaypoints[currentWaypoint];movePoint(currentWaypoint,w[0],w[1],w[2]);
            currentWaypoint=0;
        }
        if(movementPhase<2||!updateVictim())return;
        events.update(diff);
        if(casting())return;
        switch(events.execute()) {
            case evMarkCast:castSpell(guid,kMark[horsemanId]);events.repeat(caster()?15000:12000);return;
            case evBerserk:talk(kSaySpecial);castSpell(guid,kBerserk,true);return;
            case evPrimarySpell:talk(kSayTaunt);castSpell(victim(),kPrimary[horsemanId]);events.repeat(15000);return;
            case evSecondarySpell:castSpell(victim(),kSecondary[horsemanId]);events.repeat(15000);return;
            default:break;
        }
        if(caster()) {
            // SelectNearestPlayer(300) and Attack(who, false): the victim without the melee swing.
            uint64_t nearest=0;float best=300.f;
            for(auto* p:players())if(p&&!p->dead&&p->health&&p->mapId==self->mapId&&p->instanceId==self->instanceId&&g.npcCanAttack(*p,*self))
                if(const float d=distanceTo(p->guid);d<=best){best=d;nearest=p->guid;}
            if(nearest&&nearest!=victim()){addThreat(nearest,1);self->targetGuid=nearest;}
            if(victim()&&withinDist(victim(),45.f))doCastVictim(kPrimary[horsemanId]);
            else{doCastAOE(kPunish[horsemanId]);talk(kEmoteRagecast);}
        } else doMeleeAttackIfReady();
    }
};

// ---------------------------------------------------------------- Ruins of Ahn'Qiraj: Ossirian the Unscarred
// the Ossirian Crystals (180619, go_ossirian_crystal) and their triggers (15590): each crystal stands at its trigger's
// spot (the realm's own summoned object, deleted with the trigger); its use (GossipHello) - when the trigger is not casting -
// tells Ossirian (SetGUID ACTION_TRIGGER_WEAKNESS: the next crystal unless it is the first) and the trigger casts a random
// weakness of the five (the SRC_AREA_ENTRY of Ossirian alone within its radius: npc_spell_scripts SCRIPT_ENTRY_TARGETS).
// Impl::ossirianCrystalUsed (useTransientObject). Not kept: the goober's own use spell (data10 25186) and GO_FLAG_IN_USE.
static constexpr uint32_t kLocalOssirian=15339,kLocalOssirianTrigger=15590,kLocalOssirianCrystal=180619;
static constexpr uint32_t kLocalOssirianWeakness[5]={25177,25178,25180,25181,25183};
std::unordered_map<uint64_t,uint64_t> ossirianCrystalTriggers; // crystal object -> its trigger creature

// port 15339 boss_ossirian Kalimdor/RuinsOfAhnQiraj/boss_ossirian.cpp
// Ossirian the Unscarred: at each reset the first crystal (a map summon of the trigger at the first spot, the crystal
// beside it) unless it stands; the next crystal spot is a random one of the other eleven. At the pull Strength of Ossirian,
// says 2, three crystals in turn (the spots cycle past the first), the two Sand Vortices on their paths (1446800, 1446790);
// Speed Burst at 10 s, Curse of Tongues around him at 30 s (20-30 s), Enveloping Winds at his victim at 20 s (20 s), War Stomp
// around him at 30 s (30 s). A weakness hitting him removes Strength of Ossirian; with neither he takes Strength again and
// says 0. He says 1 the first time a unit comes into sight, 3 at a kill. Not kept: the heavy sandstorm weather.
struct PortOssirian : LocalBossAI {
    enum : uint32_t { kCurseOfTongues=25195, kEnvelopingWinds=25189, kWarStomp=25188, kStrength=25176, kSpeedBurst=25184, kSandVortex=15428 };
    enum : uint32_t { evSilence=1, evCyclone=2, evStomp=3, evSpeedup=4 };
    enum : uint8_t { kSaySupreme=0, kSayIntro=1, kSayAggro=2, kSaySlay=3 };
    static constexpr float kCrystals[12][4]={
        {-9407.7197265625f,1960.20996093750f,85.6390991210937f,1.11700999736786f},{-9388.4404296875f,1940.20996093750f,85.6390991210937f,3.17650008201599f},
        {-9357.8603515625f,1929.07995605469f,85.6390991210937f,1.06465005874634f},{-9383.2900390625f,2012.68005371094f,85.6511001586914f,2.93214988708496f},
        {-9248.4101562500f,1974.82995605469f,85.6390991210937f,5.89920997619629f},{-9432.4003906250f,1782.53002929687f,85.6390991210937f,5.86430978775024f},
        {-9299.7304687500f,1748.44995117187f,85.6390991210937f,1.44861996173859f},{-9406.0996093750f,1862.38000488281f,85.6390991210937f,6.23082017898560f},
        {-9506.1904296875f,1865.56994628906f,85.6390991210937f,4.27606010437012f},{-9282.0800781250f,1887.33996582031f,85.6390991210937f,2.00712990760803f},
        {-9244.4101562500f,1808.97998046875f,85.6390991210937f,5.63741016387939f},{-9367.1699218750f,1780.89001464844f,85.6390991210937f,1.90241003036499f}};
    static constexpr float kVortices[2][3]={{-9524.06f,1881.9224f,85.64029f},{-9228.479f,1925.3331f,85.64147f}};
    uint8_t crystalIterator=1;
    uint64_t firstCrystal=0;
    bool saidIntro=false;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        LocalBossAI::reset();
        // The crystals of the despawned triggers go with them (SummonedCreatureDespawn: the closest crystal is deleted).
        std::vector<uint64_t> gone;
        for(const auto& [crystal,trigger]:g.ossirianCrystalTriggers){const auto* t=g.npc(trigger);if(!t||t->npcUnsummoned||t->dead)gone.push_back(crystal);}
        for(const auto c:gone){g.despawnObjects([c](const LocalTransientObject& o){return o.guid==c;},players());g.ossirianCrystalTriggers.erase(c);}
        crystalIterator=uint8_t(urand(1,11));
        if(!firstCrystal||!g.transientObject(firstCrystal)) {
            const auto& c=kCrystals[0];
            if(auto* trigger=g.npcSummonAt(self->mapId,self->instanceId,0,kLocalOssirianTrigger,c[0],c[1],c[2],c[3],kLocalSummonManual,0,0,players()))
                if(auto* crystal=g.summonObject(me(),kLocalOssirianCrystal,c[0],c[1],c[2],0.f,0,false,0,0,players())) {
                    firstCrystal=crystal->guid;g.ossirianCrystalTriggers[crystal->guid]=trigger->guid;
                }
        }
    }
    void spawnNextCrystal(uint8_t count=1) {
        for(uint8_t i=0;i<count;++i) {
            if(crystalIterator==12)crystalIterator=1;
            const auto& c=kCrystals[crystalIterator];
            if(auto* trigger=summon(kLocalOssirianTrigger,c[0],c[1],c[2],c[3],kLocalSummonManual,0))
                if(auto* crystal=g.summonObject(*trigger,kLocalOssirianCrystal,c[0],c[1],c[2],0.f,0,false,0,0,players())) {
                    ++crystalIterator;g.ossirianCrystalTriggers[crystal->guid]=trigger->guid;
                }
        }
    }
    void crystalUsed(uint64_t crystal){if(crystal!=firstCrystal)spawnNextCrystal();} // SetGUID ACTION_TRIGGER_WEAKNESS
    void justSummoned(LocalRealmNpc& s) override {summons.push_back(s.guid);}
    void justEngagedWith(uint64_t who) override {
        LocalBossAI::justEngagedWith(who);
        events.reset();
        events.schedule(evSpeedup,10000);events.schedule(evSilence,30000);events.schedule(evCyclone,20000);events.schedule(evStomp,30000);
        doCastSelf(kStrength);
        talk(kSayAggro);
        spawnNextCrystal(3);
        uint32_t paths[2]={1446800,1446790};
        for(const auto& v:kVortices)if(auto* vortex=summon(kSandVortex,v[0],v[1],v[2],0.f,kLocalSummonManual,0)){g.npcPatrolStart(*vortex,paths[0],true,0);std::swap(paths[0],paths[1]);}
    }
    void moveInLineOfSight(uint64_t) override {if(!saidIntro){talk(kSayIntro);saidIntro=true;}}
    void killedUnit(uint64_t) override {talk(kSaySlay);}
    void updateAI(uint32_t diff) override {
        if(!updateVictim())return;
        events.update(diff);
        bool weak=false;for(const uint32_t w:kLocalOssirianWeakness)if(unitHasAura(guid,w))weak=true;
        if(weak&&unitHasAura(guid,kStrength))removeAurasDueToSpell(kStrength); // SpellHit of a weakness
        if(!weak&&!unitHasAura(guid,kStrength)){doCastSelf(kStrength);talk(kSaySupreme);}
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evSpeedup:doCastSelf(kSpeedBurst);break;
                case evSilence:doCastAOE(kCurseOfTongues);events.schedule(evSilence,urand(20000,30000));break;
                case evCyclone:doCastVictim(kEnvelopingWinds);events.schedule(evCyclone,20000);break;
                case evStomp:doCastAOE(kWarStomp);events.schedule(evStomp,30000);break;
                default:break;
            }
        }
        doMeleeAttackIfReady();
    }
};
bool ossirianCrystalUsed(LocalRealmPlayer& p,const LocalTransientObject& o,const std::vector<LocalRealmPlayer*>& players,std::string& result) {
    result="Ossirian Crystal";
    const auto it=ossirianCrystalTriggers.find(o.guid);
    if(it==ossirianCrystalTriggers.end())return true;
    LocalRealmNpc* ossirian=nullptr;
    for(auto& m:npcs)if(m.entry==kLocalOssirian&&m.mapId==o.mapId&&m.instanceId==o.instanceId&&!m.dead&&!m.npcUnsummoned){ossirian=&m;break;}
    auto* trigger=npc(it->second);
    if(!ossirian||!trigger||trigger->dead||trigger->npcCastingSpellId)return true;
    if(auto* ai=dynamic_cast<PortOssirian*>(bindAI(*ossirian,players)))ai->crystalUsed(o.guid);
    const uint32_t weakness=kLocalOssirianWeakness[smartRoll(0,4)];
    if(auto* ai=bindAI(*ossirian,players))ai->castSpellBy(*trigger,0,weakness);
    LOG_INFO("[LOCAL_BOSS] Ossirian crystal player=",p.guid," crystal=",o.guid," weakness=",weakness);
    return true;
}

// ---------------------------------------------------------------- Molten Core: Majordomo Executus, Ragnaros
// instance_molten_core.cpp SummonMajordomoExecutus, as the port carries it: once Magmadar, Gehennas, Garr, Shazzrah,
// Baron Geddon, Sulfuron Harbinger and Golemagg lie dead in the instance (Lucifron is not needed), Majordomo comes at his
// spot (says 1) - once per instance (moltenCoreUnitDeath, from creatureAIDied). Not kept: the boss states themselves (the
// realm runs no Molten Core instance script), the summon at the Ragnaros spot for a returning raid once he is defeated, the
// runes and circles, the Cache of the Firelord's respawn.
static constexpr uint32_t kLocalMajordomo=12018,kLocalRagnaros=11502;
static constexpr uint32_t kLocalMoltenCoreBosses[7]={11982,12259,12057,12264,12056,12098,11988};
std::unordered_set<uint32_t> moltenCoreMajordomoSummoned,moltenCoreMajordomoDone;
void moltenCoreUnitDeath(LocalRealmNpc& n,const std::vector<LocalRealmPlayer*>& players) {
    if(n.mapId!=409||!n.instanceId||moltenCoreMajordomoSummoned.contains(n.instanceId))return;
    if(std::find(std::begin(kLocalMoltenCoreBosses),std::end(kLocalMoltenCoreBosses),n.entry)==std::end(kLocalMoltenCoreBosses))return;
    for(const uint32_t e:kLocalMoltenCoreBosses) {
        bool seen=false,alive=false;
        for(const auto& m:npcs)if(m.entry==e&&m.mapId==409&&m.instanceId==n.instanceId&&!m.npcUnsummoned){seen=true;if(!m.dead)alive=true;}
        if(!seen||alive)return;
    }
    for(const auto& m:npcs)if((m.entry==kLocalRagnaros||m.entry==kLocalMajordomo)&&m.mapId==409&&m.instanceId==n.instanceId&&!m.dead&&!m.npcUnsummoned)return;
    moltenCoreMajordomoSummoned.insert(n.instanceId);
    if(auto* m=npcSummonAt(409,n.instanceId,0,kLocalMajordomo,759.542f,-1173.43f,-118.974f,3.3048f,kLocalSummonManual,0,0,players)) {
        if(content->creatureText(kLocalMajordomo,1))smartSpeak(m->guid,1,0,players); // Talk(SAY_SPAWN)
        LOG_INFO("[LOCAL_BOSS] Majordomo Executus summoned instance=",n.instanceId);
    }
}

// port 12018 boss_majordomo EasternKingdoms/BlackrockMountain/MoltenCore/boss_majordomo_executus.cpp
// Majordomo Executus: with his eight Flamewakers (summon group 1: four healers 11663, four elites 11664, dead despawn),
// re-summoned at their spots at a reset while the encounter stands. At the pull says 0 and takes Aegis of Ragnaros (triggered);
// Magic or Damage Reflection (one chance in two) at 30 s (30 s), Teleport at a random player not his victim at 25 s (30 s) and
// Teleport around him at 15 s (30 s), each after his threat reset. He cannot die while it stands. At a Flamewaker's death:
// the last one says 6, every other death Encouragement around him; none left - the encounter done: his events stop,
// immune to all, faction 1080, he evades and says 3; back home 7.5 s later says 7, 8 s later 8, 21.5 s later Teleport Self,
// then the gossip flag and his home at the Ragnaros spot (teleported there). The gossip of menu 4108: the flag goes, says 9 to
// the player, 5 s later says 10 and walks to the lava; there summons Ragnaros and 11.5 s later faces it and says 4; Ragnaros
// emerges 15 s later (Submerge gone, Emerge) and says 1 at 16.7 s; Majordomo says 5 11.7 s later; Ragnaros says 3 8.7 s later
// and 16.5 s later casts Elemental Fire at him and ends his intro (DoAction -2). At his death says 11 and leaves 10 s later.
// Not kept: Separation Anxiety (21094, its 40 yd check on the adds), Champion and Immune to Polymorph (21090 / 21087, server
// side areas on the adds), Hate to Zero (20538, a cast whose script resets his threat: the threat reset itself is done), the
// lava splash and steam objects' refresh, and Summon Ragnaros (19774: its AfterCast's SummonCreature at the spot,
// TEMPSUMMON_TIMED_DESPAWN_OUT_OF_COMBAT 2 h, is done directly). His creature_text groups are not installed
// (CREATURE_TALK_REPORT): his Talk calls say nothing until they are.
struct PortMajordomo : LocalBossAI {
    enum : uint32_t { kMagicReflection=20619, kDamageReflection=21075, kAegis=20620, kTeleportRandom=20618, kTeleportTarget=20534,
                      kEncouragement=21086, kTeleportSelf=19484, kElementalFire=19773, kRagnaEmerge=20568, kRagnarosFade=21107,
                      kRagnarosSubmergeEffect=21859, kHealer=11663, kElite=11664 };
    enum : uint32_t { evShieldReflection=1, evTeleportRandom=2, evTeleportTarget=3, evDefeat1=1, evDefeat2=2, evDefeat3=3,
                      evSummon1=1, evSummon2=2, evSummon3=3, evSummon4=4, evSummon5=5, evSummon6=6, evEmerge=8 };
    enum : uint8_t { kPhaseNone=1, kPhaseCombat=2, kPhaseDefeatOutro=3, kPhaseSummoning=4 };
    enum : uint8_t { kSayAggro=0, kSaySlay=2, kSayDefeat=3, kSaySummonMaj=4, kSayArrival2Maj=5, kSayLastAdd=6, kSayDefeat2=7, kSayDefeat3=8,
                     kSayRagSum1=9, kSayRagSum2=10, kSayDeath=11, kSayArrival1Rag=1, kSayArrival3Rag=3 };
    static constexpr float kAdds[8][5]={{11663,761.652f,-1164.3f,-119.533f,3.3919f},{11663,747.323f,-1149.24f,-120.06f,3.6629f},
        {11663,766.734f,-1183.16f,-119.292f,2.9889f},{11663,757.364f,-1198.31f,-118.652f,2.3095f},{11664,752.349f,-1159.19f,-119.261f,3.6032f},
        {11664,738.015f,-1152.22f,-119.512f,4.0792f},{11664,757.246f,-1189.79f,-118.633f,2.5333f},{11664,745.916f,-1199.35f,-118.119f,1.8932f}};
    std::vector<uint64_t> minions,aliveMinions;
    uint64_t ragnaros=0;
    using LocalBossAI::LocalBossAI;
    bool done() const {return g.moltenCoreMajordomoDone.contains(self->instanceId);}
    void initializeAI() override {
        reset();
        if(!done()) {
            events.setPhase(kPhaseCombat);
            for(const auto& a:kAdds)if(auto* s=summon(uint32_t(a[0]),a[1],a[2],a[3],a[4],kLocalSummonDead,10000))minions.push_back(s->guid);
        } else {
            events.setPhase(kPhaseNone);
            setUnitFlag(0x100|0x200,true); // SetImmuneToAll (IMMUNE_TO_PC | IMMUNE_TO_NPC)
            setNpcFlags(1);setFaction(1080);
        }
    }
    void reset() override {
        events.reset();aliveMinions.clear();
        if(!done()) {
            events.setPhase(kPhaseCombat);
            for(size_t i=0;i<minions.size()&&i<8;++i) {
                const auto* m=g.npc(minions[i]);
                if(m&&!m->dead&&!m->npcUnsummoned)continue;
                const auto& a=kAdds[i];
                if(auto* s=summon(uint32_t(a[0]),a[1],a[2],a[3],a[4],kLocalSummonDead,10000))minions[i]=s->guid;
            }
            setNpcFlags(0);
        } else minions.clear();
    }
    void justSummoned(LocalRealmNpc& s) override {
        if(s.entry!=kLocalRagnaros)return;
        castSpellBy(s,s.guid,kRagnarosFade);castSpellBy(s,s.guid,kRagnarosSubmergeEffect,true);
        g.npcSetUnitFlags(s,kLocalUnitFlagNonAttackable|0x100|0x200,true);s.npcReactState=0;
        ragnaros=s.guid;
    }
    void justDied(uint64_t) override {talk(kSayDeath);g.creatureTimedEvent(guid,10000,[](Impl& w,LocalRealmNpc& m,const std::vector<LocalRealmPlayer*>& ps){w.npcUnsummon(m,ps);});}
    void killedUnit(uint64_t victim) override {talk(kSaySlay,victim);}
    void justEngagedWith(uint64_t) override {
        if(!events.isInPhase(kPhaseCombat))return;
        _justEngagedWith();
        talk(kSayAggro);
        doCastSelf(kAegis,true);
        events.schedule(evShieldReflection,30000,kPhaseCombat,kPhaseCombat);
        events.schedule(evTeleportRandom,25000,kPhaseCombat,kPhaseCombat);
        events.schedule(evTeleportTarget,15000,kPhaseCombat,kPhaseCombat);
        aliveMinions=minions;
    }
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {
        std::erase(aliveMinions,s.guid);
        if(s.entry!=kHealer&&s.entry!=kElite)return;
        const auto remaining=std::count_if(aliveMinions.begin(),aliveMinions.end(),[this](uint64_t id){const auto* m=g.npc(id);return m&&(m->entry==kHealer||m->entry==kElite);});
        if(remaining==1)talk(kSayLastAdd);
        else if(!remaining) {
            minions.clear();
            g.moltenCoreMajordomoDone.insert(self->instanceId);
            events.cancelGroup(kPhaseCombat);
            setUnitFlag(0x100|0x200,true);setFaction(1080);
            enterEvadeModeOf(me());
            talk(kSayDefeat);
            events.setPhase(kPhaseDefeatOutro);
            events.schedule(evDefeat1,7500,kPhaseDefeatOutro,kPhaseDefeatOutro); // JustReachedHome: 7.5 s after the evade's return
            return;
        }
        doCastAOE(kEncouragement);
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalBossAI::damageTaken(attacker,damage);
        if(events.isInPhase(kPhaseCombat)&&self->health<=damage)damage=0;
    }
    void gossipSelect(uint64_t player,uint32_t menu,uint32_t) override {
        if(menu!=4108||events.isInPhase(kPhaseSummoning))return;
        setNpcFlags(0);
        talk(kSayRagSum1,player);
        events.setPhase(kPhaseSummoning);
        events.schedule(evSummon1,5000,kPhaseSummoning,kPhaseSummoning);
    }
    void movementInform(uint32_t type,uint32_t id) override {
        if(type!=kLocalMotionPoint||id!=1||!events.isInPhase(kPhaseSummoning))return;
        summon(kLocalRagnaros,838.3082f,-831.4665f,-232.1853f,2.199115f,kLocalSummonTimedOutOfCombat,7200000);
        events.schedule(evSummon2,11500,kPhaseSummoning,kPhaseSummoning);
    }
    LocalRealmNpc* rag(){auto* r=g.npc(ragnaros);return r&&!r->dead&&!r->npcUnsummoned?r:nullptr;}
    void updateAI(uint32_t diff) override {
        if(events.isInPhase(kPhaseCombat)&&events.phaseMask()==(1u<<(kPhaseCombat-1))) {
            if(!updateVictim())return;
            events.update(diff);
            if(casting())return;
            while(const uint32_t id=events.execute()) {
                switch(id) {
                    case evShieldReflection:doCastSelf(urand(0,1)?kMagicReflection:kDamageReflection);events.repeat(30000);break;
                    case evTeleportRandom:
                        if(const uint64_t t=selectTarget(Select::Random,0,0.f,true,false)){resetAllThreat();doCast(t,kTeleportRandom);}
                        events.repeat(30000);break;
                    case evTeleportTarget:resetAllThreat();doCastAOE(kTeleportTarget);events.repeat(30000);break;
                }
                if(casting())return;
            }
            doMeleeAttackIfReady();
            return;
        }
        events.update(diff);
        if(events.isInPhase(kPhaseDefeatOutro)&&events.phaseMask()==(1u<<(kPhaseDefeatOutro-1))) {
            while(const uint32_t id=events.execute()) {
                switch(id) {
                    case evDefeat1:talk(kSayDefeat2);events.schedule(evDefeat2,8000,kPhaseDefeatOutro,kPhaseDefeatOutro);break;
                    case evDefeat2:talk(kSayDefeat3);events.schedule(evDefeat3,21500,kPhaseDefeatOutro,kPhaseDefeatOutro);break;
                    case evDefeat3:
                        doCastSelf(kTeleportSelf);
                        // SpellHit of Teleport Self: the gossip flag, the home and the place at the Ragnaros spot.
                        setNpcFlags(1);
                        self->homeX=848.933f;self->homeY=-812.875f;self->homeZ=-229.601f;
                        nearTeleportTo(848.933f,-812.875f,-229.601f,4.046f);
                        events.setPhase(kPhaseNone);
                        break;
                }
            }
            return;
        }
        if(events.isInPhase(kPhaseSummoning)&&events.phaseMask()==(1u<<(kPhaseSummoning-1))) {
            while(const uint32_t id=events.execute()) {
                switch(id) {
                    case evSummon1:talk(kSayRagSum2);self->npcWalking=true;movePoint(1,830.9636f,-814.7055f,-228.9733f);break;
                    case evSummon2:
                        talk(kSaySummonMaj);
                        events.schedule(evSummon3,16700,kPhaseSummoning,kPhaseSummoning);
                        events.schedule(evEmerge,15000,kPhaseSummoning,kPhaseSummoning);
                        break;
                    case evSummon3:if(auto* r=rag())talkOf(*r,kSayArrival1Rag);events.schedule(evSummon4,11700,kPhaseSummoning,kPhaseSummoning);break;
                    case evSummon4:talk(kSayArrival2Maj);events.schedule(evSummon5,8700,kPhaseSummoning,kPhaseSummoning);break;
                    case evSummon5:if(auto* r=rag())talkOf(*r,kSayArrival3Rag);events.schedule(evSummon6,16500,kPhaseSummoning,kPhaseSummoning);break;
                    case evSummon6:
                        if(auto* r=rag()){castSpellBy(*r,guid,kElementalFire,true);doActionOf(*r,-2);} // ACTION_FINISH_RAGNAROS_INTRO
                        break;
                    case evEmerge:
                        if(auto* r=rag()){g.npcEraseBuffs(*r,[](const LocalNpcBuff& b){return b.spellId==kRagnarosFade;});castSpellBy(*r,r->guid,kRagnaEmerge);}
                        break;
                }
            }
        }
    }
};

// port 11502 boss_ragnaros EasternKingdoms/BlackrockMountain/MoltenCore/boss_ragnaros.cpp
// Ragnaros: rooted (no combat movement). The intro (DoAction -2 from Majordomo): 5 s later says 4, 2.5 s later Submerge
// Effect gone, attackable, aggressive, the zone in combat. Emerged: Wrath of Ragnaros at the victim at 30 s (25 s; says 8 one
// time in two), Hand of Ragnaros around him at 25 s (20 s; says 7 unless said within 5 s), Lava Burst at 10 s (its three
// traps, then one fired each second, the next Lava Burst 10 s after the last), Might of Ragnaros at a random mana-using player
// at 11 s (11-30 s; says 7 as Hand), a melee scan every 500 ms (nobody in melee range: Magma Blast at the victim 4 s later and
// every 4 s while it lasts, says 10 once), submerge at 180 s: passive, cast stopped, threat reset, not selectable nor
// attackable, Submerge Visual, says 5 (6 the next times), Summon Sons of Flame around him, emerge 90 s later or once no Son of
// Flame is left (attackable again, Submerge Visual gone, a random player attacked). While submerged he cannot die. The Flame of
// Ragnaros summon casts Intense Heat; a Son of Flame takes the zone in combat. He says 9 at a kill. Not kept: the emote states
// (EMOTE_STATE_SUBMERGED, EMOTE_ONESHOT_EMERGE), the death facing. The Lava Burst traps (178088, the self-cast list's summon
// objects) are found as his own summoned objects 1 s after the cast (SetGUID from instance_molten_core's OnGameObjectCreate).
struct PortRagnaros : LocalBossAI {
    enum : uint32_t { kHandOfRagnaros=19780, kWrathOfRagnaros=20566, kLavaBurst=21908, kMagmaBlast=20565, kSonsOfFlame=21108,
                      kSubmergeVisual=20567, kSubmergeEffect=21859, kMightOfRagnaros=21154, kIntenseHeat=21155,
                      kSonOfFlame=12143, kFlameOfRagnaros=13148, kLavaBurstObject=178088 };
    enum : uint32_t { evWrath=2, evHand=3, evMight=4, evLavaBurst=5, evMagmaBlast=6, evMeleeScan=7, evSubmerge=8, evLavaBurstTrigger=9,
                      evEmerge=10, evIntroSay=11, evIntroAttackable=12, evResetKnockbackEmote=13 };
    enum : uint8_t { kPhaseIntro=1, kPhaseEmerged=2, kPhaseSubmerged=3 };
    enum : uint8_t { kSayArrival5=4, kSayReinforcements1=5, kSayReinforcements2=6, kSayKnockback=7, kSayWrath=8, kSayKill=9, kSayMagmaBurst=10 };
    LocalBossEventMap extraEvents;
    bool introDone=false,yelledMagmaBurst=false,processingMagmaBurst=false,submergedOnce=false,knockbackEmote=true;
    std::vector<uint64_t> lavaBursts;
    using LocalBossAI::LocalBossAI;
    void reset() override {
        _reset();
        if(introDone&&!extraEvents.isInPhase(kPhaseIntro)) {
            extraEvents.reset();extraEvents.setPhase(kPhaseEmerged);
            setReactState(2);setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagNotSelectable|0x100|0x200,false);
        }
        yelledMagmaBurst=processingMagmaBurst=submergedOnce=false;knockbackEmote=true;
        setCombatMovement(false); // SetControlled(true, UNIT_STATE_ROOT); AttackStart: DoStartNoMovement
        lavaBursts.clear();
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        LocalBossAI::damageTaken(attacker,damage);
        if(events.isInPhase(kPhaseSubmerged)&&damage>=self->health)damage=0;
    }
    void doAction(int32_t action) override {
        if(action!=-2)return;
        extraEvents.setPhase(kPhaseIntro);
        extraEvents.schedule(evIntroSay,5000,0,kPhaseIntro);
    }
    void justSummoned(LocalRealmNpc& s) override {
        LocalBossAI::justSummoned(s);
        if(s.entry==kFlameOfRagnaros)castSpellBy(s,0,kIntenseHeat,true);
        else if(s.entry==kSonOfFlame)doZoneInCombat(&s);
    }
    void summonedCreatureDies(LocalRealmNpc& s,uint64_t) override {
        std::erase(summons,s.guid);despawnOrUnsummon(s);
        if(events.isInPhase(kPhaseSubmerged)&&!summonsHaveEntry(kSonOfFlame))handleEmerge();
    }
    void justEngagedWith(uint64_t) override {_justEngagedWith();events.setPhase(kPhaseEmerged);scheduleCombatEvents();}
    void justDied(uint64_t) override {_justDied();extraEvents.reset();}
    void killedUnit(uint64_t victim) override {talk(kSayKill,victim);}
    void knockbackSay() {
        if(!knockbackEmote)return;
        talk(kSayKnockback);knockbackEmote=false;extraEvents.reschedule(evResetKnockbackEmote,5000);
    }
    void collectLavaBursts() {
        for(const auto& o:g.transientObjects)if(o.entry==kLavaBurstObject&&o.summoner==guid&&std::find(lavaBursts.begin(),lavaBursts.end(),o.guid)==lavaBursts.end())lavaBursts.push_back(o.guid);
    }
    void updateAI(uint32_t diff) override {
        if(!extraEvents.empty()) {
            extraEvents.update(diff);
            while(const uint32_t id=extraEvents.execute()) {
                switch(id) {
                    case evIntroSay:talk(kSayArrival5);extraEvents.schedule(evIntroAttackable,2500,0,kPhaseIntro);break;
                    case evIntroAttackable:
                        introDone=true;extraEvents.setPhase(kPhaseEmerged);
                        removeAurasDueToSpell(kSubmergeEffect);
                        setUnitFlag(kLocalUnitFlagNonAttackable|0x100|0x200,false);
                        setReactState(2);doZoneInCombat();
                        break;
                    case evEmerge:handleEmerge();break;
                    case evResetKnockbackEmote:knockbackEmote=true;break;
                    case evLavaBurstTrigger:
                        collectLavaBursts();
                        std::erase_if(lavaBursts,[this](uint64_t id){return !g.transientObject(id);});
                        if(!lavaBursts.empty()) {
                            const auto at=lavaBursts.begin()+urand(0,uint32_t(lavaBursts.size()-1));
                            if(auto* o=g.transientObject(*at))g.objectTrapFire(*o,me(),nullptr,players());
                            lavaBursts.erase(at);
                            extraEvents.repeat(1000);
                        } else events.reschedule(evLavaBurst,10000,kPhaseEmerged,kPhaseEmerged);
                        break;
                }
            }
        }
        if(!updateVictim())return;
        events.update(diff);
        if(casting())return;
        while(const uint32_t id=events.execute()) {
            switch(id) {
                case evWrath:doCastVictim(kWrathOfRagnaros);if(urand(0,1))talk(kSayWrath);events.repeat(25000);break;
                case evHand:doCastSelf(kHandOfRagnaros);knockbackSay();events.repeat(20000);break;
                case evLavaBurst:doCastAOE(kLavaBurst);extraEvents.schedule(evLavaBurstTrigger,1000);break;
                case evMeleeScan:
                    if(!(victim()&&withinMeleeRange(victim()))) {
                        if(!processingMagmaBurst){processingMagmaBurst=true;events.schedule(evMagmaBlast,4000,kPhaseEmerged,kPhaseEmerged);}
                    } else if(processingMagmaBurst){events.cancel(evMagmaBlast);processingMagmaBurst=false;}
                    events.repeat(500);
                    break;
                case evMagmaBlast:
                    processingMagmaBurst=false;
                    if(victim()&&withinMeleeRange(victim()))break;
                    if(const uint64_t v=victim()) {
                        doCast(v,kMagmaBlast);
                        if(!yelledMagmaBurst){talk(kSayMagmaBurst);yelledMagmaBurst=true;}
                        processingMagmaBurst=true;
                        events.schedule(evMagmaBlast,4000,kPhaseEmerged,kPhaseEmerged);
                    }
                    break;
                case evMight: {
                    std::vector<uint64_t> list;
                    for(const auto& e:self->threat)if(auto* p=playerUnit(e.guid);p&&!p->dead&&p->health&&p->resourceType==LocalResourceType::Mana)list.push_back(p->guid);
                    if(!list.empty()&&castSpell(list[urand(0,uint32_t(list.size()-1))],kMightOfRagnaros))knockbackSay();
                    events.repeat(urand(11000,30000));
                    break;
                }
                case evSubmerge:
                    events.cancelGroup(kPhaseEmerged);
                    events.setPhase(kPhaseSubmerged);extraEvents.setPhase(kPhaseSubmerged);
                    setReactState(0);interruptNonMeleeSpells();resetAllThreat();
                    setUnitFlag(kLocalUnitFlagNotSelectable|kLocalUnitFlagNonAttackable,true);
                    doCastSelf(kSubmergeVisual,true);
                    talk(submergedOnce?kSayReinforcements2:kSayReinforcements1);
                    doCastAOE(kSonsOfFlame);
                    submergedOnce=true;
                    extraEvents.schedule(evEmerge,90000,kPhaseSubmerged,kPhaseSubmerged);
                    break;
            }
            if(casting())return;
        }
        if(self->npcReactState==2)doMeleeAttackIfReady();
    }
    void handleEmerge() {
        if(events.isInPhase(kPhaseEmerged))return;
        events.setPhase(kPhaseEmerged);
        scheduleCombatEvents();
        extraEvents.cancelGroup(kPhaseSubmerged);extraEvents.setPhase(kPhaseEmerged);
        setReactState(2);setUnitFlag(kLocalUnitFlagNonAttackable|kLocalUnitFlagNotSelectable,false);
        removeAurasDueToSpell(kSubmergeVisual);
        if(const uint64_t t=selectTarget(Select::Random,0,0.f,true))attackStart(me(),t);
    }
    void scheduleCombatEvents() {
        events.reschedule(evWrath,30000,kPhaseEmerged,kPhaseEmerged);
        events.reschedule(evHand,25000,kPhaseEmerged,kPhaseEmerged);
        events.reschedule(evLavaBurst,10000,kPhaseEmerged,kPhaseEmerged);
        events.reschedule(evSubmerge,180000,kPhaseEmerged,kPhaseEmerged);
        events.reschedule(evMight,11000,kPhaseEmerged,kPhaseEmerged);
        events.reschedule(evMeleeScan,500,kPhaseEmerged,kPhaseEmerged);
    }
};
