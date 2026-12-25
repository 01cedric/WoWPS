// The Oculus drakes: npc_oculus_drake and the drakes' spell and aura scripts (Northrend/Nexus/Oculus/oculus.cpp).

// port 27692 npc_oculus_drake Northrend/Nexus/Oculus/oculus.cpp
// port 27755 npc_oculus_drake Northrend/Nexus/Oculus/oculus.cpp
// port 27756 npc_oculus_drake Northrend/Nexus/Oculus/oculus.cpp
// the Emerald (27692), Amber (27755) and Ruby (27756) Drakes (VehicleAI). An essence's Call ... Drake (49345 / 49461 /
// 49462; patch_quest_catalog.py SCRIPTED_ITEM_RECORDS, creatureVehicle) summons the drake at the character, who rides its
// controlling seat at once (IsSummonedBy's Ride ... Drake Que 49427 / 49459 / 49463: a periodic trigger whose tick has the
// character cast the ride 49346 / 49460 / 49464 at the drake). IsSummonedBy: while Eregos is IN_PROGRESS he is despawned (AC's
// "abusive call of drake during engaged Eregos"). First update (JustSummoned): an encounter IN_PROGRESS other than Eregos makes
// the drake leave (despawn 2050 ms); else, Mage-Lord Urom DONE gives the bar its sixth spell (m_spells[5]: Dream Funnel 50344,
// Temporal Rift 49592, Martyr 50253 - the kit carries slot 5 and useAbility refuses it before that). No rider within 5 s of the
// summon, or the rider leaving, despawns it (2050 ms). The bar (patch_vehicle_catalog.py SCRIPTED_VEHICLE_ABILITIES 13,
// local_vehicle_scenes.inc) runs useAbility here:
//  * Emerald - Leeching Poison 50328 (PERIODIC_LEECH 1300 nature every 2 s for 12 s, the drake healed by it), Touch the
//    Nightmare 50341 (25000 nature, the target's MOD_DAMAGE_PERCENT_DONE -25 % for 30 s, spell_oculus_touch_the_nightmare: 30 %
//    of the drake's maximum health off the drake), Dream Funnel 50344 (spell_oculus_dream_funnel_aura: 10 s, each second 5 % of
//    the drake's maximum health healed on the friendly target and taken from the drake).
//  * Amber - Shock Lance 49840 (4822-5602 arcane, spell_oculus_shock_lance: + 6525 per Shock Charge 49836 of this drake on the
//    target, the charges removed), Stop Time 49838 (MOD_STUN 10 s at the enemies within 200 yd; spell_oculus_stop_time_aura: each
//    stunned one takes five Shock Charges), Temporal Rift 49592 (10 s: MOD_DAMAGE_PERCENT_TAKEN +100 % on the target;
//    spell_oculus_temporal_rift_aura: every 15000 damage it takes is a Shock Charge).
//  * Ruby - Searing Wrath 50232 (6800-9200 fire), Evasive Maneuvers 50240 (CasterAuraState 22: only with Evasive Charges; 30 s,
//    every hit at the drake avoided and one charge used, spell_oculus_evasive_maneuvers_aura - none left ends it), Martyr 50253
//    (SPELL_MAGNET for 10 s: the harm aimed at the friendly drakes within 60 yd hits this drake instead).
// The rider's ride: Ruby Evasive Aura 50248 (PROC_TRIGGER_SPELL on every harmful hit taken: Evasive Charges 50241, at most 20
// stacks; spell_oculus_evasive_charges_aura), Soar 50325 (spell_oculus_soar_aura: every 5 s with no attacker the Soar buff
// 50024 and 20 % of its maximum health back; any attacker removes the buff).
// Deviations:
//  * The summon's flight down to the character (MovePoint POINT_LAND from 12 yd up, spell_oculus_call_ruby_emerald_amber_drake)
//    and the take-off when the rider leaves are not shown: it stands at the character and leaves in place.
//  * SpellHitTarget's rule (a drake spell hitting a living hostile creature that cannot fly kills the drake's charmer) is not
//    kept: the realm's creature definitions carry no flight ability.
//  * The rider aura's NON_ATTACKABLE on the character, the Drake Flag visual 53797 and Scale Stats 66667 (the drake's health and
//    damage from the rider's) are not carried; the drake keeps its template's health.
//  * Touch the Nightmare's -25 % and Temporal Rift's +100 % are realm buffs on the creature (damagePct / damageTakenPct, all
//    schools). Martyr redirects every hit a creature lands on those drakes (melee too), not only spells; Evasive Maneuvers and
//    the charges count every hit the drake takes (CreatureAI::DamageTaken), the proc flags not told apart.
//  * Dream Funnel's MOD_HEALTH_REGEN_PERCENT on the drake is not kept; its channel is not broken by movement.
struct PortOculusDrake : LocalCreatureAI {
    enum : uint32_t { kEmerald=27692, kAmber=27755, kRuby=27756, kEregos=27656, kDataUrom=2, kDataEregos=3,
                      kLeechingPoison=50328, kTouchNightmare=50341, kDreamFunnel=50344,
                      kShockLance=49840, kStopTime=49838, kTemporalRift=49592, kShockCharge=49836,
                      kSearingWrath=50232, kEvasiveManeuvers=50240, kMartyr=50253, kEvasiveCharges=50241, kSoarBuff=50024,
                      kNature=8, kArcane=64, kFire=4, kOculusMap=578 };
    struct Periodic { uint64_t target=0,rider=0; uint32_t spell=0,amount=0,tickMs=0,periodMs=0; uint8_t ticks=0; };
    std::vector<Periodic> periodic;
    bool justSummoned=true,slotFive=false,boarded=false;
    uint32_t despawnTimer=0,leaveMs=0,soarMs=5000,maneuverMs=0,martyrMs=0,riftMs=0;
    uint8_t evasiveCharges=0;
    uint64_t riftTarget=0;uint32_t riftLastHealth=0,riftDamage=0;
    using LocalCreatureAI::LocalCreatureAI;
    void reset() override {setReactState(0);sightAggro=false;}
    void moveInLineOfSight(uint64_t) override {}
    bool encounterInProgress() const {
        for(uint32_t d=0;d<4;++d)if(instanceData(d)==kLocalBossInProgress)return true; // InstanceScript::IsEncounterInProgress
        return false;
    }
    void leave(){if(!leaveMs)leaveMs=2050;} // DespawnOrUnsummon(2050ms)
    void isSummonedBy(uint64_t summoner) override {
        if(!playerUnit(summoner))return;
        if(instanceData(kDataEregos)==kLocalBossInProgress)
            if(auto* eregos=findNearestCreature(kEregos,450.f,true))despawnOrUnsummon(*eregos);
    }
    void passengerBoarded(uint64_t who,bool apply) override {
        if(!playerUnit(who))return;
        if(apply){despawnTimer=0;boarded=true;return;}
        leave();
    }
    LocalRealmPlayer* rider() {
        for(auto* p:players())if(p&&p->vehicleGuid==me().guid)return p;
        return nullptr;
    }
    /// The ally a drake may help: another character's drake (or a character) of this instance.
    bool martyrCovers(const LocalRealmNpc& m) const {
        return martyrMs&&m.guid!=self->guid&&(m.entry==kEmerald||m.entry==kAmber||m.entry==kRuby)&&!m.dead&&
               m.mapId==self->mapId&&m.instanceId==self->instanceId&&distance2(m.x,m.y,m.z,self->x,self->y,self->z)<=60.f*60.f;
    }
    void damageTaken(uint64_t attacker,uint32_t& damage) override {
        if(!damage)return;
        // Martyr (SPELL_MAGNET) of a Ruby Drake within 60 yd: the creature's hit lands on it instead.
        if(attacker!=self->guid)if(auto* by=creatureUnit(attacker);by&&!by->vehicleId)
            for(auto& m:g.npcs)if(m.entry==kRuby&&&m!=self)if(auto* ai=dynamic_cast<PortOculusDrake*>(g.ensureCreatureAI(m,players()));ai&&ai->martyrCovers(me())) {
                const uint32_t moved=damage;damage=0;
                g.damageNpcByNpc(m,*by,moved,LocalMeleeOutcome::Hit,players(),kMartyr,1,true);
                return;
            }
        if(attacker==self->guid)return; // its own spell's cost (Touch the Nightmare, Dream Funnel)
        if(maneuverMs&&evasiveCharges) { // Evasive Maneuvers: avoided, one charge used
            damage=0;
            if(!--evasiveCharges)maneuverMs=0;
            return;
        }
        if(entry==kRuby&&boarded&&evasiveCharges<20)++evasiveCharges; // Ruby Evasive Aura's proc: Evasive Charges
    }
    void selfDamage(uint32_t amount){if(amount)g.damageNpcByNpc(me(),me(),amount,LocalMeleeOutcome::Hit,players(),0,kNature,true);}
    void healSelf(uint32_t amount){auto& m=me();if(!m.dead&&m.health)m.health=uint32_t(std::min<uint64_t>(m.maxHealth,uint64_t(m.health)+amount));}
    LocalNpcBuff* buffOn(LocalRealmNpc& m,uint32_t spell,uint32_t ms) {
        for(auto& b:m.npcBuffs)if(b.spellId==spell&&b.casterGuid==self->guid){b.remainingMs=ms;b.durationMs=ms;return &b;}
        if(m.npcBuffs.size()>=kLocalMaxNpcBuffs)return nullptr;
        LocalNpcBuff b;b.spellId=spell;b.casterGuid=self->guid;b.remainingMs=ms;b.durationMs=ms;
        m.npcBuffs.push_back(b);return &m.npcBuffs.back();
    }
    /// Shock Charge (49836, 30 s, StackAmount 10) of this drake on the creature: `count` more stacks, the duration refreshed.
    void shockCharges(LocalRealmNpc& m,uint8_t count) {
        uint32_t had=0;
        for(const auto& b:m.npcBuffs)if(b.spellId==kShockCharge&&b.casterGuid==self->guid&&b.remainingMs)had=b.stacks;
        if(auto* b=buffOn(m,kShockCharge,30000))b->stacks=uint8_t(std::min<uint32_t>(10,had+count));
    }
    LocalRealmNpc* enemyAt(LocalRealmPlayer& p,uint64_t aimed,float range) {
        auto* m=aimed?creatureUnit(aimed):nullptr;
        if(!m||!g.vehicleScriptEnemy(me(),&p,*m))return nullptr;
        const float reach=range+localCreatureCombatReach(g.content->npc(m->entry));
        if(distance2(self->x,self->y,self->z,m->x,m->y,m->z)>reach*reach)return nullptr;
        if(!g.collision.isInLineOfSight(self->mapId,self->x,self->y,self->z+2,m->x,m->y,m->z+2,false))return nullptr;
        return m;
    }
    void hit(LocalRealmNpc& m,LocalRealmPlayer& p,uint32_t amount,uint32_t spell,uint8_t school) {
        const uint64_t target=m.guid;
        g.damageNpcByVehicle(m,me(),p,amount,spell,school,players());
        if(auto* heard=creatureUnit(target);heard&&!heard->dead)g.smartFireEvents(*heard,kLocalSmartEventSpellHit,p.guid,players(),spell,school);
    }
    /// The bar's spell `spell` at `aimed`, driven by `p`: 0 used, 1 refused.
    int useAbility(LocalRealmPlayer& p,uint32_t spell,uint64_t aimed) {
        if(me().dead||!me().health)return 1;
        if((spell==kDreamFunnel||spell==kTemporalRift||spell==kMartyr)&&!slotFive)return 1; // m_spells[5] only after Urom
        switch(spell) {
            case kLeechingPoison: {
                auto* m=enemyAt(p,aimed,60.f);if(!m)return 1;
                std::erase_if(periodic,[&](const Periodic& d){return d.spell==spell&&d.target==m->guid;});
                periodic.push_back({m->guid,p.guid,spell,1300,2000,2000,6});
                buffOn(*m,spell,12000);
                return 0;
            }
            case kTouchNightmare: {
                auto* m=enemyAt(p,aimed,60.f);if(!m)return 1;
                if(auto* b=buffOn(*m,spell,30000)){b->damagePct=-25;b->damagePctSchool=127;}
                hit(*m,p,25000,spell,kNature);
                selfDamage(uint32_t(uint64_t(me().maxHealth)*30/100)); // CountPctFromMaxHealth(30)
                return 0;
            }
            case kDreamFunnel: { // TARGET_UNIT_TARGET_ALLY: another drake, or a character
                if(!aimed||aimed==self->guid)return 1;
                if(auto* m=creatureUnit(aimed)) {
                    if(m->dead||!(m->entry==kEmerald||m->entry==kAmber||m->entry==kRuby)||m->instanceId!=self->instanceId||
                       distance2(self->x,self->y,self->z,m->x,m->y,m->z)>60.f*60.f)return 1;
                } else if(auto* q=playerUnit(aimed)) {
                    if(q->dead||!q->health||q->instanceId!=self->instanceId||distance2(self->x,self->y,self->z,q->x,q->y,q->z)>60.f*60.f)return 1;
                } else return 1;
                std::erase_if(periodic,[&](const Periodic& d){return d.spell==spell;});
                periodic.push_back({aimed,p.guid,spell,uint32_t(uint64_t(me().maxHealth)*5/100),1000,1000,10});
                return 0;
            }
            case kShockLance: {
                auto* m=enemyAt(p,aimed,60.f);if(!m)return 1;
                uint32_t damage=4822+(urand(0,780));
                for(auto it=m->npcBuffs.begin();it!=m->npcBuffs.end();++it)if(it->spellId==kShockCharge&&it->casterGuid==self->guid) {
                    damage+=uint32_t(it->stacks)*6525u;m->npcBuffs.erase(it);break;
                }
                hit(*m,p,damage,spell,kArcane);
                return 0;
            }
            case kStopTime: {
                std::vector<uint64_t> near;
                for(const auto& m:g.npcs)if(g.vehicleScriptEnemy(me(),&p,m)&&!m.vehicleId&&
                    distance2(self->x,self->y,self->z,m.x,m.y,m.z)<=200.f*200.f)near.push_back(m.guid);
                std::sort(near.begin(),near.end()); // the same order on every peer
                for(const auto guid:near)if(auto* m=creatureUnit(guid)) {
                    const auto* def=g.content->npc(m->entry);
                    if(!def||((def->immuneMechanicsMask>>12)&1u))continue; // MECHANIC_STUN immune: no aura, no charges
                    g.vehicleStunNpc(*m,me(),spell,10000);
                    buffOn(*m,spell,10000);
                    shockCharges(*m,5);
                }
                return 0;
            }
            case kTemporalRift: {
                auto* m=enemyAt(p,aimed,60.f);if(!m)return 1;
                if(auto* b=buffOn(*m,spell,10000)){b->damageTakenPct=100;b->damageTakenSchool=127;}
                riftTarget=m->guid;riftMs=10000;riftLastHealth=m->health;riftDamage=0;
                return 0;
            }
            case kSearingWrath: {
                auto* m=enemyAt(p,aimed,60.f);if(!m)return 1;
                hit(*m,p,6800+urand(0,2400),spell,kFire);
                return 0;
            }
            case kEvasiveManeuvers:
                if(!evasiveCharges)return 1; // CasterAuraState 22 (spell_oculus_evasive_charges_aura's state)
                maneuverMs=30000;
                return 0;
            case kMartyr:
                martyrMs=10000;
                return 0;
            default:return 1;
        }
    }
    void tickPeriodic(uint32_t diff) {
        std::vector<Periodic> due;
        for(auto& d:periodic) {
            for(uint32_t rest=diff;rest&&d.ticks;) {
                const uint32_t step=std::min(rest,d.tickMs);rest-=step;d.tickMs-=step;
                if(!d.tickMs){due.push_back(d);--d.ticks;d.tickMs=d.periodMs;}
            }
        }
        std::erase_if(periodic,[](const Periodic& d){return !d.ticks;});
        for(const auto& d:due) {
            if(me().dead)return;
            if(d.spell==kLeechingPoison) { // PERIODIC_LEECH: the damage, the drake healed by it
                auto* m=creatureUnit(d.target);auto* p=playerUnit(d.rider);
                if(!m||m->dead||!p)continue;
                const uint32_t before=m->health;
                g.damageNpcByVehicle(*m,me(),*p,d.amount,d.spell,kNature,players());
                const auto* after=creatureUnit(d.target);
                healSelf(after?before-std::min(before,after->health):before);
            } else if(d.spell==kDreamFunnel) { // PERIODIC_HEAL on the ally, PERIODIC_DAMAGE on the drake
                if(auto* m=creatureUnit(d.target);m&&!m->dead&&m->health)m->health=uint32_t(std::min<uint64_t>(m->maxHealth,uint64_t(m->health)+d.amount));
                else if(auto* q=playerUnit(d.target);q&&!q->dead&&q->health)q->health=uint32_t(std::min<uint64_t>(q->maxHealth,uint64_t(q->health)+d.amount));
                selfDamage(d.amount);
            }
        }
    }
    void updateAI(uint32_t diff) override {
        if(leaveMs){if(leaveMs<=diff){leaveMs=0;despawnOrUnsummon(me());}else leaveMs-=diff;return;}
        if(justSummoned) {
            justSummoned=false;despawnTimer=1;
            if(self->mapId!=kOculusMap){leave();return;} // the essences' item Map 578 (the use is refused elsewhere in AC)
            if(encounterInProgress()&&instanceData(kDataEregos)!=kLocalBossInProgress){leave();return;}
            slotFive=instanceData(kDataUrom)==kLocalBossDone;
        }
        if(despawnTimer){if(despawnTimer>=5000){leave();return;}despawnTimer+=diff;}
        tickPeriodic(diff);
        if(maneuverMs)maneuverMs=maneuverMs>diff?maneuverMs-diff:0;
        if(martyrMs)martyrMs=martyrMs>diff?martyrMs-diff:0;
        if(riftMs) { // spell_oculus_temporal_rift_aura: the damage the target takes, a Shock Charge each 15000
            riftMs=riftMs>diff?riftMs-diff:0;
            if(auto* m=creatureUnit(riftTarget);m&&!m->dead) {
                if(m->health<riftLastHealth)riftDamage+=riftLastHealth-m->health;
                riftLastHealth=m->health;
                if(riftDamage>=15000){shockCharges(*m,uint8_t(std::min<uint32_t>(10,riftDamage/15000)));riftDamage%=15000;}
            } else riftMs=0;
        }
        if(!boarded)return;
        if(soarMs>diff){soarMs-=diff;return;}
        soarMs=5000;
        bool attacked=false;
        for(const auto& m:g.npcs)if(!m.dead&&m.targetGuid==self->guid&&m.instanceId==self->instanceId){attacked=true;break;}
        if(attacked){removeAurasDueToSpell(kSoarBuff);return;}
        if(!unitHasAura(self->guid,kSoarBuff))if(auto* b=buffOn(me(),kSoarBuff,0))b->indefinite=true;
        if(me().health<me().maxHealth)healSelf(uint32_t(uint64_t(me().maxHealth)/5)); // the 20 % regen of the soar tick
    }
    void justDied(uint64_t) override {periodic.clear();}
};
