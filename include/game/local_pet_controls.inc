// A creature's spell at an owned creature (Spell::DoAllEffectOnTarget
// on a pet): its direct damage and its MOD_STUN (1), MOD_ROOT (2), MOD_FEAR (3)
// and MOD_CONFUSE (4) aura. Authority-only state, included in LocalGameplay.
struct PetControl { uint64_t pet=0,caster=0; uint32_t spell=0,remainingMs=0; uint8_t kind=0; bool breakOnDamage=false; uint8_t slowPct=0; }; // 4.1078 kind 0: MOD_DECREASE_SPEED
std::vector<PetControl> petControls;
/// Bit per control kind the pet carries: 1 stun, 2 root, 4 fear, 8 confuse.
uint8_t petControlMask(uint64_t guid) const {
    uint8_t mask=0;
    for(const auto& c:petControls)if(c.pet==guid&&c.remainingMs&&c.kind>=1&&c.kind<=4)mask|=uint8_t(1u<<(c.kind-1));
    return mask;
}
/// 4.1077 a creature's PERIODIC_DAMAGE on an owned creature.
struct PetNpcDot { uint64_t pet=0,caster=0; uint32_t spell=0,amount=0,interval=0,tickMs=0,remainingMs=0,school=1; bool ignoreArmor=false; };
std::vector<PetNpcDot> petNpcDots;
void tickPetNpcDots(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    std::vector<PetNpcDot> due;
    for(auto& t:petNpcDots)for(uint32_t rest=std::min(elapsedMs,t.remainingMs);rest;) {
        const auto step=std::min(rest,t.tickMs);rest-=step;t.tickMs-=step;t.remainingMs-=step;
        if(!t.tickMs){due.push_back(t);t.tickMs=t.interval;}
    }
    std::erase_if(petNpcDots,[&](const PetNpcDot& t){return !t.remainingMs||!pet(t.pet);});
    for(const auto& t:due) {
        auto* summon=pet(t.pet);auto* caster=npc(t.caster);
        // The aura's caster is the damage's attacker; one that is gone deals no more ticks here.
        if(!summon||summon->dead||!caster||caster->dead)continue;
        damagePetByNpc(*summon,*caster,t.amount,players,LocalMeleeOutcome::Hit,t.spell,t.school,t.ignoreArmor);
    }
}
void tickPetControls(uint32_t elapsedMs) {
    for(auto& c:petControls)c.remainingMs-=std::min(c.remainingMs,elapsedMs);
    std::erase_if(petControls,[&](const PetControl& c){return !c.remainingMs||!pet(c.pet);});
}
/// 4.1078 the pet's speed after the strongest creature slow.
float petNpcSlowFactor(uint64_t guid) const {
    uint8_t slow=0;
    for(const auto& c:petControls)if(c.pet==guid&&!c.kind&&c.remainingMs)slow=std::max(slow,c.slowPct);
    return float(100-std::min<uint8_t>(slow,100))/100.f;
}
/// AURA_INTERRUPT_FLAG_TAKE_DAMAGE on the pet's controls.
void breakPetControlsOnDamage(uint64_t guid) {
    if(!petControls.empty())std::erase_if(petControls,[&](const PetControl& c){return c.pet==guid&&c.breakOnDamage;});
}
/// Unit::GetTotalAuraModifierByMiscValue(SPELL_AURA_MECHANIC_DURATION_MOD, mechanic):
/// Lionhearted's -15 / -30 % on stun (12) and fear (5).
static int32_t petMechanicDurationPct(const LocalRealmPet& summon,uint32_t mechanicMask) {
    int32_t pct=0;
    for(const auto& [id,known]:summon.spellBook.spells) {
        if(known.type!=LocalPetSpellType::Talent||known.state==LocalPetSpellState::Removed)continue;
        for(const auto& e:kLocalPetTalentEffects)if(e.spell==id&&e.aura==232&&e.misc>=0&&e.misc<32&&(mechanicMask&(1u<<e.misc)))pct+=e.amount;
    }
    return pct;
}
void applyPetControl(LocalRealmPet& summon,const LocalRealmNpc& n,const LocalSpellDefinition& d) {
    const uint8_t kind=d.npcPlayerControl;
    if(kind<1||kind>4||!d.durationMs||summon.dead)return;
    // SpellInfo::GetAllEffectsMechanicMask; an aura without a named mechanic
    // takes its aura type's (MOD_STUN stun, MOD_FEAR fear).
    uint32_t mask=d.mechanic<32?(1u<<d.mechanic):0u;
    for(const auto m:d.effectMechanic)if(m&&m<32)mask|=1u<<m;
    mask&=~1u;
    if(!mask)mask=kind==1?(1u<<12):kind==3?(1u<<5):kind==2?(1u<<7):(1u<<2);
    const int32_t pct=std::max(-100,petMechanicDurationPct(summon,mask));
    const uint32_t duration=uint32_t(std::clamp(int64_t(d.durationMs)*(100+pct)/100,int64_t(0),int64_t(600000)));
    if(!duration)return;
    // One application per caster and spell; a recast refreshes it.
    for(auto& c:petControls)if(c.pet==summon.guid&&c.caster==n.guid&&c.spell==d.id){c.remainingMs=duration;c.kind=kind;return;}
    petControls.push_back({summon.guid,n.guid,d.id,duration,kind,d.npcBreakOnDamage});
    if(kind==1||kind==3||kind==4)petCasts.erase(summon.guid); // Unit::SetStunned / SetFeared / SetConfused: CastStop
    LOG_INFO("[LOCAL_PET] control pet=",summon.guid," npc=",n.guid," spell=",d.id," kind=",int(kind)," ms=",duration);
}
/// A creature's single-target hostile spell landing on an owned creature.
LocalMeleeOutcome npcSpellOnPet(LocalRealmNpc& n,const LocalSpellDefinition& d,LocalRealmPet& summon,
                                const std::vector<LocalRealmPlayer*>& players,float damageMultiplier=1.f,bool area=false) {
    if(n.dead||!n.health||summon.dead||!summon.health||summon.mapId!=n.mapId||summon.instanceId!=n.instanceId)return LocalMeleeOutcome::Miss;
    const auto* def=content->npc(n.entry);
    const bool weapon=d.npcWeaponEffect||d.npcWeaponPercent;
    uint64_t raw=0;
    if(weapon&&def) {
        raw=npcWeaponRoll(n,*def);
        if(d.npcWeaponPercent)raw=raw*d.npcWeaponPercent/100u;
    }
    if(d.damage)raw+=npcSpellRawDamage(n,d);
    raw=uint64_t(std::clamp(float(raw)*std::max(0.f,damageMultiplier),0.f,1000000.f));
    // Unit::CalculateAOEDamageReduction: a creature's area spell (npcCaster) times the pet's
    // MOD_CREATURE_AOE_DAMAGE_AVOIDANCE of the spell's schools (Avoidance: -90 %).
    if(area&&raw)if(const int32_t avoid=petPassiveAuraTotal(summon,310,d.schoolMask?d.schoolMask:1u))
        raw=uint64_t(std::max<int64_t>(0,int64_t(raw)*(100+std::max(-100,avoid))/100));
    const bool physical=d.sourceDamageClass==2||d.sourceDamageClass==3||(d.schoolMask&1u);
    if(raw)damagePetByNpc(summon,n,uint32_t(raw),players,LocalMeleeOutcome::Hit,d.id,physical?1u:d.schoolMask);
    if(summon.dead)return LocalMeleeOutcome::Hit;
    if(d.npcPlayerControl)applyPetControl(summon,n,d);
    // MOD_DECREASE_SPEED: the strongest slow applies (Unit::GetMaxNegativeAuraModifier).
    if(d.npcSlowPercent&&d.durationMs) {
        bool refreshed=false;
        for(auto& c:petControls)if(c.pet==summon.guid&&c.caster==n.guid&&c.spell==d.id&&!c.kind){c.remainingMs=d.durationMs;c.slowPct=d.npcSlowPercent;refreshed=true;}
        if(!refreshed)petControls.push_back({summon.guid,n.guid,d.id,d.durationMs,0,d.npcBreakOnDamage,d.npcSlowPercent});
    }
    // AuraEffect::HandlePeriodicDamageAurasTick: CalcArmorReducedDamage
    // for a physical school, a bleed excepted.
    if(d.periodicDamage&&d.periodicIntervalMs&&d.durationMs&&!d.npcPeriodicPct) {
        const uint32_t amount=npcEffectValue(n,d,d.periodicDamage,std::max(d.periodicDamage,d.periodicDamageMax),d.periodicDamagePerLevel);
        const bool bleed=d.mechanic==15||std::find(d.effectMechanic.begin(),d.effectMechanic.end(),uint8_t(15))!=d.effectMechanic.end();
        bool refreshed=false;
        for(auto& t:petNpcDots)if(t.pet==summon.guid&&t.caster==n.guid&&t.spell==d.id){t.amount=amount;t.remainingMs=d.durationMs;t.tickMs=d.periodicIntervalMs;refreshed=true;}
        if(!refreshed&&amount)petNpcDots.push_back({summon.guid,n.guid,d.id,amount,d.periodicIntervalMs,d.periodicIntervalMs,d.durationMs,d.schoolMask?d.schoolMask:1u,bleed});
    }
    if(!raw&&!(d.periodicDamage&&d.periodicIntervalMs)) {
        LocalCombatEvent hit{0,n.guid,summon.guid,d.id,n.mapId,n.instanceId,0,0,0,LocalCombatEventKind::SpellHit};
        hit.attackType=LocalCombatAttackType::Magic;hit.spellTypeMask=4;hit.schoolMask=d.schoolMask;
        emitCombatEvent(hit,players);
    }
    return LocalMeleeOutcome::Hit;
}
/// 4.1101 Aura::UpdateTargetMap of a creature's APPLY_AREA_AURA_PARTY / _RAID aura every
/// 500 ms (m_updateTargetMapInterval): the same-faction creatures within its radius
/// (AnyGroupedUnitInObjectRangeCheck: Unit::IsInPartyWith / IsInRaidWith of two
/// creatures) hold it while the owner does, with the owner's remaining time; one
/// that leaves the radius or a gone owner's loses it.
std::set<std::tuple<uint64_t,uint64_t,uint32_t>> npcAreaAuraCopies; // owner, holder, spell
uint32_t npcAreaAuraTimerMs=0;
bool tickNpcAreaAuras(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    npcAreaAuraTimerMs+=elapsedMs;
    if(npcAreaAuraTimerMs<500)return false;
    npcAreaAuraTimerMs=0;
    std::set<std::tuple<uint64_t,uint64_t,uint32_t>> want;
    std::vector<std::tuple<size_t,size_t,uint32_t,uint32_t>> grants; // owner, holder, spell, remaining
    for(size_t i=0;i<npcs.size();++i) {
        const auto& n=npcs[i];
        if(n.dead||!n.health||n.npcDespawned||n.npcUnsummoned)continue;
        for(const auto& b:n.npcBuffs) {
            if(b.casterGuid!=n.guid)continue;
            const auto* d=content->spell(b.spellId);
            if(!d||d->npcAreaAuraRadius<=0.f)continue;
            const float r=d->npcAreaAuraRadius;const uint32_t faction=npcFaction(n);
            for(size_t j=0;j<npcs.size();++j) {
                const auto& m=npcs[j];
                if(j==i||m.dead||!m.health||m.npcDespawned||m.npcUnsummoned||m.mapId!=n.mapId||m.instanceId!=n.instanceId)continue;
                if(npcFaction(m)!=faction||distance2(n.x,n.y,n.z,m.x,m.y,m.z)>r*r)continue;
                want.insert({n.guid,m.guid,b.spellId});
                grants.push_back({i,j,b.spellId,b.indefinite?0u:b.remainingMs});
            }
        }
    }
    bool changed=false;
    for(const auto& [owner,holder,spell]:npcAreaAuraCopies) {
        if(want.count({owner,holder,spell}))continue;
        if(auto* m=npc(holder))changed|=npcEraseBuffs(*m,[&](const LocalNpcBuff& b){return b.spellId==spell&&b.casterGuid==owner;});
    }
    for(const auto& [i,j,spell,remaining]:grants) {
        auto& owner=npcs[i];auto& holder=npcs[j];
        const auto* d=content->spell(spell);if(!d)continue;
        const auto* source=d->npcCasterPartSpellId?content->spell(d->npcCasterPartSpellId):d;
        const auto held=std::find_if(holder.npcBuffs.begin(),holder.npcBuffs.end(),[&](const LocalNpcBuff& b){return b.spellId==spell&&b.casterGuid==owner.guid;});
        if(held==holder.npcBuffs.end()) {
            if(!source)continue;
            npcApplyPositive(owner,holder,*source,players,true);changed=true;
        }
        for(auto& b:holder.npcBuffs)if(b.spellId==spell&&b.casterGuid==owner.guid&&remaining)b.remainingMs=remaining;
    }
    npcAreaAuraCopies=std::move(want);
    return changed;
}
/// P14 Aura::UpdateTargetMap of a creature's APPLY_AREA_AURA_ENEMY aura every 500 ms (UnitAura::FillTargetMap's
/// AnyAoETargetUnitInObjectRangeCheck: the attackable units within the radius, IsWithinDistInMap with both sizes): the living
/// characters the creature may attack inside it hold the aura's effects with the owner's remaining time (an endless owner's:
/// until it goes); one that leaves the radius, the owner's loss of the aura or the owner itself gone takes them off. The owner holds
/// the aura bare (npcApplyPositive). The Wanton Hostess's Alluring Aura 29485 / Bewitching Aura 29486, the Coilfang Serpentguard's
/// Corrupt Devotion Aura 38603 (generate_npc_spell_profiles.py enemy_area_aura). NOT kept: hostile creatures inside the radius.
std::set<std::tuple<uint64_t,uint64_t,uint32_t>> npcEnemyAreaAuraHolders; // owner, character, spell
uint32_t npcEnemyAreaAuraTimerMs=0;
bool tickNpcEnemyAreaAuras(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    npcEnemyAreaAuraTimerMs+=elapsedMs;
    if(npcEnemyAreaAuraTimerMs<500)return false;
    npcEnemyAreaAuraTimerMs=0;
    std::set<std::tuple<uint64_t,uint64_t,uint32_t>> want;
    bool changed=false;
    for(size_t i=0;i<npcs.size();++i) {
        if(npcs[i].dead||!npcs[i].health||npcs[i].npcDespawned||npcs[i].npcUnsummoned)continue;
        const auto buffs=npcs[i].npcBuffs;
        for(const auto& b:buffs) {
            if(b.casterGuid!=npcs[i].guid||(!b.remainingMs&&!b.indefinite))continue;
            const auto* d=content->spell(b.spellId);
            if(!d||d->npcEnemyAreaAuraRadius<=0.f)continue;
            auto& n=npcs[i];
            const float reach=d->npcEnemyAreaAuraRadius+kLocalDefaultCombatReach+localCreatureCombatReach(content->npc(n.entry));
            const uint32_t remaining=b.indefinite?kLocalNpcEndlessAuraMs:b.remainingMs;
            for(auto* p:players) {
                if(!p||p->mapId!=n.mapId||p->instanceId!=n.instanceId||p->dead||!p->health||p->flight.active)continue;
                if(distance2(p->x,p->y,p->z,n.x,n.y,n.z)>reach*reach||!npcCanAttack(*p,n))continue;
                want.insert({n.guid,p->guid,b.spellId});
                const bool held=std::any_of(npcPeriodic.begin(),npcPeriodic.end(),[&](const auto& a){return a.caster==n.guid&&a.target==p->guid&&a.spell==b.spellId&&a.remaining;});
                if(!held) {
                    auto aura=*d;aura.durationMs=remaining;aura.npcEndlessCharacterAura=b.indefinite;
                    npcAuraApply(n,*p,aura,players,false,false);changed=true;
                }
                for(auto& a:npcPeriodic)if(a.caster==n.guid&&a.target==p->guid&&a.spell==b.spellId)a.remaining=remaining;
            }
        }
    }
    for(const auto& [owner,holder,spell]:npcEnemyAreaAuraHolders) {
        if(want.count({owner,holder,spell}))continue;
        std::erase_if(npcPeriodic,[&](const auto& a){const bool gone=a.caster==owner&&a.target==holder&&a.spell==spell;if(gone){npcControlEnded(a,nullptr);npcAuraRemoved(a);changed=true;}return gone;});
    }
    npcEnemyAreaAuraHolders=std::move(want);
    return changed;
}
