// Creature spells against creatures through the general spell path (Spell::DoAllEffectOnTarget with a creature
// unitTarget). Before, a creature's hostile spell reached a creature victim only for its direct and weapon damage
// (4.1083); the hit roll, the damage-over-time, the controls and the slows were dropped, and an area spell never reached
// the creature its caster fights. Included in the gameplay class next to local_pet_controls.inc.
//
// Faithful parts (AzerothCore 4e80596):
//  - WorldObject::MagicSpellHitResult for a creature victim: the per-level multiplier 11 (7 is a player victim's), the
//    caster's level for the target (a trigger at max(level, SpellLevel)), the victim's MOD_ATTACKER_SPELL_HIT_CHANCE,
//    the binary resist of the victim's template resistance plus its resistance buffs.
//  - Unit::MeleeSpellHitResult of a melee / ranged class spell: the creature-against-creature roll (miss, dodge, parry,
//    critical); a critical deals 200 % (Unit::SpellCriticalDamageBonus). Mobs do not crit with magic spells.
//  - Unit::IsImmunedToSpell / IsImmunedToDamage of the victim's template and aura immunities.
//  - AuraEffect::HandlePeriodicDamageAurasTick: the amount at the application, CalcArmorReducedDamage for a physical
//    school except a bleed (MECHANIC_BLEED), the caster as the attacker of every tick; one aura per caster and spell,
//    a recast refreshes it.
//  - MOD_STUN / MOD_ROOT / MOD_SILENCE on the victim as its controls, MOD_DECREASE_SPEED as its slow; the controls break
//    on damage by the spell's AURA_INTERRUPT_FLAG_TAKE_DAMAGE (breakNpcControlsOnDamage).
//  - A spell that lands no damage still engages the victim with its caster (Unit::EngageWithTarget's zero threat).
// Not kept (deviations):
//  - 4.1501: fear and confuse, diminishing returns, partial resist, the victim's damage-taken modifiers and absorbs
//    (damageNpcByNpc) and the damage-over-time in the victim's aura list (refreshHealingViews) are carried now.
//  - 4.1509: the trigger effects (EffectTriggerSpell at every creature the spell reached, the second trigger, the
//    destination trigger) and the caster's own part (npcSelfDamage, npcCasterPartSpellId) run at a creature victim too.
//    A triggered spell's hit at the creature is rolled by its own npcHostileSpellOnNpc pass (the character path rolls
//    it before npcSpellEffects).
//  - An area spell reaches only the creatures its caster already fights (its threat list and its victim), not every
//    hostile creature in the radius as Spell::SelectImplicitAreaTargets would: a creature's areas in the open world
//    must not start fights with neutral or unrelated hostile creatures that this realm keeps apart.
struct NpcNpcDot { uint64_t victim=0,caster=0; uint32_t spell=0,amount=0,interval=0,tickMs=0,remainingMs=0,school=1; bool bleed=false; };
std::vector<NpcNpcDot> npcNpcDots;

/// The living creature caster of an aura `holder` carries, on the holder's map; nullptr when there is none.
const LocalRealmNpc* npcCreatureAuraCaster(uint64_t casterGuid,const LocalRealmNpc& holder) {
    if(!casterGuid||casterGuid==holder.guid)return nullptr;
    const auto* caster=npc(casterGuid);
    if(!caster||caster->dead||!caster->health||caster->npcUnsummoned||caster->npcDespawned||
       caster->mapId!=holder.mapId||caster->instanceId!=holder.instanceId)return nullptr;
    return caster;
}

/// The hit roll of a creature's hostile spell at a creature (see the header).
LocalMeleeOutcome npcSpellOutcomeOnNpc(const LocalRealmNpc& n,const LocalRealmNpc& m,const LocalSpellDefinition& d) {
    if(d.sourceAlwaysHit)return LocalMeleeOutcome::Hit;
    if(d.sourceDamageClass==2||d.sourceDamageClass==3) {
        auto o=localRollNpcAgainstNpc(n,m,meleeRoll());
        // Unit::MeleeSpellHitResult has no crushing blow; a block is Unit::isSpellBlocked's partial block, kept as a hit.
        if(o==LocalMeleeOutcome::Crushing||o==LocalMeleeOutcome::Block)o=LocalMeleeOutcome::Hit;
        return o;
    }
    if(d.sourceDamageClass!=1)return LocalMeleeOutcome::Hit; // SPELL_DAMAGE_CLASS_NONE: SPELL_MISS_NONE
    const int32_t forTarget=int32_t(localNpcLevelForTarget(n,m.level));
    const int32_t casterLevel=npcTrigger(n)?std::max<int32_t>(forTarget,d.spellLevel):forTarget;
    const int32_t victimLevel=int32_t(localNpcLevelForTarget(m,uint8_t(std::clamp(casterLevel,0,255))));
    int32_t bonus=0;
    for(const auto& b:m.npcBuffs)if((b.remainingMs||b.indefinite)&&b.attackerSpellHitPct&&(b.attackerSpellHitMask&d.schoolMask))bonus+=b.attackerSpellHitPct;
    for(const auto& b:m.npcBuffs)if(b.remainingMs&&b.spellHitTakenPct>0&&(b.spellHitTakenSchool&d.schoolMask))bonus+=b.spellHitTakenPct;
    const uint32_t miss=localMagicMissBasisPoints(victimLevel,casterLevel,false,bonus); // 4.1513 local_combat_rules.hpp
    float binaryAverage=0.f;
    if(localBinaryResistApplies(d.schoolMask,!d.npcPositive,d.sourceNoCastLog,d.sourceBinary))
        if(const auto* def=content->npc(m.entry))
            binaryAverage=localAverageResist(uint32_t(std::max<int64_t>(0,int64_t(localResistanceForMask(def->resistances,d.schoolMask))+npcBuffResistance(m,d.schoolMask))),
                                             uint8_t(std::clamp(casterLevel,0,255)),uint8_t(std::clamp(victimLevel,0,255)),true);
    return localMagicHitOutcome(miss,binaryAverage,meleeRoll()+1);
}

/// One creature victim's share of a creature's hostile spell (all effects, one hit roll unless `roll` is false).
LocalMeleeOutcome npcHostileSpellOnNpc(LocalRealmNpc& n,const LocalSpellDefinition& d,LocalRealmNpc& m,const std::vector<LocalRealmPlayer*>& players,
                                       float multiplier=1.f,bool roll=true) {
    // P14 or the armed hull it fights (its threat moved there from the rider, ThreatManager::AddThreat's vehicle base): the
    // hull path swings at it whatever the hull's own faction, so its proc's spell reaches it too.
    const bool foughtHull=n.targetGuid==m.guid&&fightableHull(m);
    if(n.dead||m.dead||!m.health||&m==&n||!(npcsCanFight(n,m)||foughtHull))return LocalMeleeOutcome::Miss;
    const auto* victimDef=content->npc(m.entry);
    if(!victimDef)return LocalMeleeOutcome::Miss;
    const bool physical=d.sourceDamageClass==2||d.sourceDamageClass==3||(d.schoolMask&1u);
    const uint32_t school=physical?1u:(d.schoolMask?d.schoolMask:1u);
    // P14 or a script's IMMUNITY_ID (npcScriptSpellImmune: the submerged jormungar and the Iron Colossus's Ground Slam).
    if(localNpcImmuneToSpell(*victimDef,m,d,false)||npcScriptSpellImmune(m,d.npcCasterPartOf?d.npcCasterPartOf:d.id)) {
        damageNpcByNpc(m,n,0,LocalMeleeOutcome::Immune,players,d.id,school);
        return LocalMeleeOutcome::Immune;
    }
    const auto outcome=roll?npcSpellOutcomeOnNpc(n,m,d):LocalMeleeOutcome::Hit;
    if(localOutcomeNullifiesDamage(outcome)) {
        damageNpcByNpc(m,n,0,outcome,players,d.id,school); // the miss reaches the victim and engages it
        return outcome;
    }
    const uint64_t victimGuid=m.guid;
    const bool damageImmune=localNpcImmuneToDamage(*victimDef,m,d,false);
    uint64_t raw=0;
    if(d.npcWeaponEffect||d.npcWeaponPercent)if(const auto* def=content->npc(n.entry)){raw=npcWeaponRoll(n,*def);if(d.npcWeaponPercent)raw=raw*d.npcWeaponPercent/100u;}
    if(d.damage)raw+=npcSpellRawDamage(n,d);
    if(d.npcPctMaxHealthDamage)raw=uint64_t(m.maxHealth)*d.npcPctMaxHealthDamage/100u; // 4.1374 SetHitDamage
    if(d.npcLeaveHealthPct){const uint64_t keep=uint64_t(m.maxHealth)*d.npcLeaveHealthPct/100u;raw=m.health>keep?m.health-keep:0u;} // 4.1454
    raw=uint64_t(std::clamp(double(raw)*std::max(0.f,multiplier),0.0,1000000.0));
    if(outcome==LocalMeleeOutcome::Critical)raw=std::min<uint64_t>(raw*2u,1000000u);
    bool landed=false;
    if(raw) {
        npcHitLinksOnNpc(d,m,players); // 4.1377
        if(auto* victim=npc(victimGuid);victim&&!victim->dead)
            damageNpcByNpc(*victim,n,damageImmune?0u:uint32_t(raw),damageImmune?LocalMeleeOutcome::Immune:outcome==LocalMeleeOutcome::Critical?LocalMeleeOutcome::Critical:LocalMeleeOutcome::Hit,
                           players,d.id,school,d.directIgnoresArmor); // 4.1765 Unit::IsDamageReducedByArmor (a bleed, CU_IGNORE_ARMOR)
        landed=true;
    }
    auto* victim=npc(victimGuid);
    if(!victim||victim->dead||n.dead)return outcome;
    // P14 spell_gen_break_shield's EFFECT_1 on Shield-Breaker 62626 (OnEffectHitTarget): one stack of the hit unit's Defend
    // (the SpellIconID 2007 MOD_DAMAGE_PERCENT_TAKEN aura - the tournament layer 62552) goes; the rider's dummy follows it.
    // P14 and the same EFFECT_1 / spell_gen_mounted_charge's EFFECT_2 on Necrocution 63233, Shield-Breaker 65147, Charge 63003 / 63010.
    if(localDefendLayerBreakSpell(d.id))tournamentLayerBreak(victimGuid);
    // AuraEffect::HandlePeriodicDamageAurasTick (a percentage-of-health tick is left to the character path).
    if(d.periodicDamage&&d.periodicIntervalMs&&d.durationMs&&!d.npcPeriodicPct&&!damageImmune) {
        const uint32_t amount=uint32_t(std::clamp(float(npcEffectValue(n,d,d.periodicDamage,std::max(d.periodicDamage,d.periodicDamageMax),d.periodicDamagePerLevel))*std::max(0.f,multiplier),0.f,1000000.f));
        const bool bleed=d.mechanic==15||std::find(d.effectMechanic.begin(),d.effectMechanic.end(),uint8_t(15))!=d.effectMechanic.end();
        bool refreshed=false;
        // AuraEffect::CalculatePeriodic: a reapplied PERIODIC_DAMAGE keeps its running tick timer; a new one ticks
        // after one amplitude, or at once with SPELL_ATTR5_EXTRA_INITIAL_PERIOD.
        for(auto& t:npcNpcDots)if(t.victim==victimGuid&&t.caster==n.guid&&t.spell==d.id){t.amount=amount;t.remainingMs=d.durationMs;refreshed=true;}
        if(!refreshed&&amount)npcNpcDots.push_back({victimGuid,n.guid,d.id,amount,d.periodicIntervalMs,d.sourceExtraInitialPeriod?0u:d.periodicIntervalMs,d.durationMs,d.schoolMask?d.schoolMask:1u,bleed});
        landed=landed||amount;
    }
    // MOD_STUN (1), MOD_ROOT (2), MOD_FEAR (3), MOD_CONFUSE (4), MOD_SILENCE (5) and the two-control kinds 7-9
    // (localControlKindMask): the victim's controls, one per caster and spell (a recast refreshes it). 4.1501 fear and
    // confuse too (the flight takes a creature caster as its fright source), and Unit::ApplyDiminishingToDuration: the
    // DRTYPE_ALL groups (stuns, cyclone) diminish on every creature, the DRTYPE_PLAYER groups only on an ALL_DIMINISH
    // creature (flags_extra 2, localCreatureDiminishingFlags); the level is read, then raised (Spell::DoSpellHitOnUnit).
    std::array<uint8_t,2> kinds{0xff,0xff};
    switch(d.npcPlayerControl) {
        case 1:kinds[0]=uint8_t(LocalNpcControlKind::Stun);break;
        case 2:kinds[0]=uint8_t(LocalNpcControlKind::Root);break;
        case 3:kinds[0]=uint8_t(LocalNpcControlKind::Fear);break;
        case 4:kinds[0]=uint8_t(LocalNpcControlKind::Confuse);break;
        case 5:kinds[0]=uint8_t(LocalNpcControlKind::Silence);break;
        case 7:kinds={uint8_t(LocalNpcControlKind::Root),uint8_t(LocalNpcControlKind::Silence)};break;
        case 8:kinds={uint8_t(LocalNpcControlKind::Root),uint8_t(LocalNpcControlKind::Fear)};break;
        case 9:kinds={uint8_t(LocalNpcControlKind::Stun),uint8_t(LocalNpcControlKind::Fear)};break;
        default:break;
    }
    uint32_t auraMs=d.durationMs; // P14 the aura's duration after diminishing (the speed buff below shares it)
    if(kinds[0]!=0xff&&d.durationMs&&d.durationMs<=600000) {
        const auto group=localDiminishingGroupForSpell(d,false);
        const auto level=localDiminishingRead(*victim,group,authorityClockMs);
        const bool optIn=(localCreatureDiminishingFlags(victim->entry)&2u)!=0;
        const auto type=group!=LocalDiminishingGroup::None?localDiminishingGroupType(group):LocalDiminishingType::None;
        if(type==LocalDiminishingType::All||(type==LocalDiminishingType::Player&&optIn))localDiminishingIncrement(*victim,group,authorityClockMs);
        const uint32_t durationMs=uint32_t(float(d.durationMs)*localDiminishingMultiplier(group,level,optIn,false));
        auraMs=durationMs;
        if(!durationMs) {
            damageNpcByNpc(*victim,n,0,LocalMeleeOutcome::Immune,players,d.id,school); // DIMINISHING_LEVEL_IMMUNE: SPELL_MISS_IMMUNE
        } else for(const uint8_t kind:kinds) {
            if(kind==0xff)continue;
            auto held=std::find_if(victim->controls.begin(),victim->controls.end(),[&](const LocalNpcControl& a){return a.spellId==d.id&&a.casterGuid==n.guid&&a.kind==kind;});
            if(held!=victim->controls.end()){held->remainingMs=durationMs;}
            else if(victim->controls.size()<kLocalMaxNpcControls) {
                LocalNpcControl a{d.id,durationMs,n.guid,0,kind};
                victim->controls.push_back(a);
                if(group!=LocalDiminishingGroup::None)localDiminishingApply(*victim,group,true,authorityClockMs); // Unit::ApplyDiminishingAura
                if((kind==uint8_t(LocalNpcControlKind::Stun)||kind==uint8_t(LocalNpcControlKind::Fear)||kind==uint8_t(LocalNpcControlKind::Confuse))&&
                   victim->npcCastingSpellId)npcCancelChannelOrCast(*victim); // Unit::SetStunned / SetFeared / SetConfused: CastStop
            }
            landed=true;
            LOG_INFO("[LOCAL_NPC_VS_NPC] control npc=",n.guid," victim=",victimGuid," spell=",d.id," kind=",int(kind)," ms=",durationMs," dr=",int(level));
        }
    }
    // P14 MOD_INCREASE_SPEED of the same aura (Turn Undead 19725's +25 % beside its fear): the victim's speed buff for the
    // aura's duration, one per caster and spell (Unit::UpdateSpeed's largest MOD_INCREASE_SPEED, npcSpeedMultiplier).
    if(d.npcPlayerSpeedPct>0&&auraMs&&auraMs<=600000) {
        auto held=std::find_if(victim->npcBuffs.begin(),victim->npcBuffs.end(),[&](const LocalNpcBuff& b){return b.spellId==d.id&&b.casterGuid==n.guid;});
        if(held!=victim->npcBuffs.end()){held->remainingMs=auraMs;held->durationMs=auraMs;held->speedPct=std::min<int32_t>(d.npcPlayerSpeedPct,1000);}
        else {LocalNpcBuff b{};b.spellId=d.id;b.remainingMs=b.durationMs=auraMs;b.casterGuid=n.guid;b.speedPct=std::min<int32_t>(d.npcPlayerSpeedPct,1000);victim->npcBuffs.push_back(b);}
        landed=true;
    }
    // MOD_DECREASE_SPEED: the victim's slow (the strongest one counts, as for a character's slow on it).
    if(d.npcSlowPercent&&d.durationMs&&d.durationMs<=600000) {
        auto held=std::find_if(victim->snares.begin(),victim->snares.end(),[&](const LocalNpcSnare& a){return a.spellId==d.id&&a.casterGuid==n.guid;});
        if(held!=victim->snares.end()){held->remainingMs=d.durationMs;held->percent=d.npcSlowPercent;}
        else {LocalNpcSnare a{};a.spellId=d.id;a.remainingMs=d.durationMs;a.casterGuid=n.guid;a.percent=d.npcSlowPercent;victim->snares.push_back(a);}
        landed=true;
    }
    if(!raw) {
        // A hit without damage: the event, and the victim engages its caster (Unit::EngageWithTarget, zero threat).
        LocalCombatEvent hit{0,n.guid,victimGuid,d.id,n.mapId,n.instanceId,0,0,0,LocalCombatEventKind::SpellHit};
        hit.attackType=LocalCombatAttackType::Magic;hit.spellTypeMask=4;hit.schoolMask=d.schoolMask;
        emitCombatEvent(hit,players);
        if(std::none_of(victim->threat.begin(),victim->threat.end(),[&](const auto& e){return e.guid==n.guid;}))addThreat(*victim,n.guid,1);
        if(!victim->targetGuid)selectThreatTarget(*victim,players);
    }
    (void)landed;
    return outcome;
}

/// The creatures a creature's hostile area spell reaches besides the characters: those its caster already fights
/// (its victim and its threat list) within the area around its centre (see the header's deviation).
std::vector<uint64_t> npcAreaCreatureVictims(const LocalRealmNpc& n,const LocalSpellDefinition& d,uint64_t primaryGuid,const std::vector<LocalRealmPlayer*>& players) {
    std::vector<uint64_t> out;
    if(d.npcTargetShape==0||d.npcPositive||d.npcUtility||d.npcAreaRadius<=0.f||d.npcAreaAnyUnit)return out; // P14 the any-unit area: the entry table's mode 8
    float cx=n.x,cy=n.y,cz=n.z;
    // TARGET_DEST_TARGET_ENEMY / an area at the explicit target: the explicit target's position is the centre.
    if(d.npcTargetShape==6) {
        if(npcAreaPointSet){cx=npcAreaPointX;cy=npcAreaPointY;cz=npcAreaPointZ;} // 4.1785 a triggered area at a point
        else if(const auto* p=player(primaryGuid,players)){cx=p->x;cy=p->y;cz=p->z;}
        else if(const auto* m=npc(primaryGuid)){cx=m->x;cy=m->y;cz=m->z;}
        else return out;
    }
    std::set<uint64_t> fought;
    if(n.targetGuid)fought.insert(n.targetGuid);
    for(const auto& e:n.threat)if(e.guid)fought.insert(e.guid);
    const float r=d.npcAreaRadius;
    for(const uint64_t guid:fought) {
        const auto* m=npc(guid);
        if(!m||m->dead||!m->health||!npcsCanFight(n,*m))continue;
        if(distance2(cx,cy,cz,m->x,m->y,m->z)>(r+localCreatureCombatReach(content->npc(m->entry)))*(r+localCreatureCombatReach(content->npc(m->entry))))continue;
        out.push_back(guid);
    }
    std::sort(out.begin(),out.end()); // the same order on every peer
    return out;
}

void tickNpcNpcDots(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    std::vector<NpcNpcDot> due;
    for(auto& t:npcNpcDots)for(uint32_t rest=std::min(elapsedMs,t.remainingMs);rest;) {
        const auto step=std::min(rest,t.tickMs);rest-=step;t.tickMs-=step;t.remainingMs-=step;
        if(!t.tickMs){due.push_back(t);t.tickMs=t.interval;}
    }
    std::erase_if(npcNpcDots,[&](const NpcNpcDot& t){
        const auto* v=npc(t.victim);
        return !t.remainingMs||!v||v->dead;
    });
    for(const auto& t:due) {
        auto* victim=npc(t.victim);auto* caster=npc(t.caster);
        // The aura's caster is the damage's attacker; one that is gone deals no more ticks here.
        if(!victim||victim->dead||!caster||caster->dead||caster->mapId!=victim->mapId||caster->instanceId!=victim->instanceId)continue;
        damageNpcByNpc(*victim,*caster,t.amount,LocalMeleeOutcome::Hit,players,t.spell,t.school,t.bleed,true);
    }
}

/// P14 Unit::ProcSkillsAndAuras for a creature's own PROC_TRIGGER_SPELL / PROC_TRIGGER_DAMAGE buffs at a creature victim (the
/// DONE side of its white swing: PROC_FLAG_DONE_MELEE_AUTO_ATTACK). Before, these procs fired at a character victim alone
/// (npcProcBuffs); a creature fighting a vehicle hull (an unselectable passenger's threat goes to the hull,
/// ThreatManager::AddThreat) never procced. The same roll as npcProcBuffs: Spell.dbc ProcChance or spell_proc's PPM, the
/// cooldown, the charges; the trigger runs through npcHostileSpellOnNpc at the victim (a hostile single-target trigger), a
/// positive one at the creature itself; a proc damage aura deals its amount of its school to the victim.
void npcProcBuffsAtNpc(LocalRealmNpc& n,LocalRealmNpc& m,uint32_t typeMask,const std::vector<LocalRealmPlayer*>& players,bool critical) {
    if(n.dead||!n.health||m.dead||n.npcBuffs.empty()||!typeMask)return;
    struct Fired { uint32_t auraSpell,trigger,damage;uint8_t school; };
    std::vector<Fired> fired;
    for(auto& b:n.npcBuffs) {
        if(!(b.remainingMs||b.indefinite)||!(b.procFlags&typeMask)||(!b.procSpellId&&!b.procDamage))continue;
        if(b.procFrontOnly&&!localHasInArcPi(n.x,n.y,n.orientation,m.x,m.y))continue;
        if(b.procCriticalOnly&&!critical)continue;
        if(b.procCooldownMs&&authorityClockMs<b.procReadyAtMs)continue;
        if(b.procPpmMilli) {
            const double chance=double(npcAttackSeconds(n)*npcMeleeHasteMultiplier(n))*1000.0*double(b.procPpmMilli)/1000.0/600.0;
            if(double(meleeRoll(9999))>=chance*100.0)continue;
        } else if(!b.procChance||(b.procChance<100&&meleeRoll(99)>=b.procChance))continue;
        if(b.procCooldownMs)b.procReadyAtMs=authorityClockMs+b.procCooldownMs;
        fired.push_back({b.spellId,b.procSpellId,b.procDamage,b.procSchool});
        if(b.procCharges&&!--b.procCharges){b.remainingMs=0;b.indefinite=false;}
    }
    if(fired.empty())return;
    npcEraseBuffs(n,[](const auto& b){return !b.remainingMs&&!b.indefinite;});
    const uint64_t victimGuid=m.guid;
    for(const auto& f:fired) {
        auto* victim=npc(victimGuid);
        if(n.dead||!victim||victim->dead)break;
        LOG_INFO("[LOCAL_NPC_PROC] npc=",n.guid," aura=",f.auraSpell," trigger=",f.trigger," damage=",f.damage," victim npc=",victimGuid);
        if(f.trigger) {
            const auto* triggered=content->spell(f.trigger);
            if(!npcSpellUsable(triggered,1))continue;
            if(triggered->npcPositive){npcSpellEffects(n,*triggered,n.guid,players,false,false,0,1);continue;}
            if(triggered->npcTargetShape!=0)continue; // an area trigger at a creature victim is not carried here
            emitCombatEvent(localNpcSpellPhase(n,*triggered,LocalCombatEventKind::SpellCast,victimGuid),players);
            npcHostileSpellOnNpc(n,*triggered,*victim,players);
            emitCombatEvent(localNpcSpellPhase(n,*triggered,LocalCombatEventKind::SpellFinish,0,LocalMeleeOutcome::Hit),players);
        } else if(f.damage)damageNpcByNpc(*victim,n,f.damage,LocalMeleeOutcome::Hit,players,f.auraSpell,f.school?f.school:1u,true);
    }
}
