// Included after the shared real-character aura container, inside Impl.
// Plain instant-impact magic controls only; mixed/periodic/trigger profiles
// remain explicitly unsupported. No human is adapted into a creature.
bool humanControlSpellProfile(const LocalSpellDefinition& d) const {
    if(d.damage||!d.durationMs||d.durationMs>600000||d.indefiniteDuration||d.controlRemovalSpell||
       d.npcRemovalSpellId||!(d.controlProfile==1||d.controlProfile==2||d.controlProfile==4||
                            d.controlProfile==5||d.controlProfile==6||d.controlProfile==7))return false; // P4 7: Hex's PACIFY_SILENCE
    auto shape=d;shape.damage=1;shape.controlProfile=0;
    if(humanControlTriggerChild(d))shape.triggerDebuffSpell=0; // P4 Psychic Horror's 64058
    // P4 a triggered NONE class control (Improved Counterspell's 18469 / 55021, cast by the talent's proc): no hit roll, its immunity.
    if(!d.sourceDamageClass&&d.triggeredOnly)shape.sourceDamageClass=1;
    return humanDirectSpellProfile(shape);
}
/// P4 a control's TRIGGER_SPELL child of hostile stat auras alone (Psychic Horror 64044's 64058: MOD_DISARM and MOD_DISARM_RANGED),
/// cast triggered at the unit the parent hit (EffectTriggerSpell at LAUNCH_TARGET: a hit, or the caster after a reflection) - a
/// NONE class child: its own immunity, no hit roll (humanControlTrigger).
const LocalSpellDefinition* humanControlTriggerChild(const LocalSpellDefinition& d) const {
    const auto* child=d.triggerDebuffSpell?content->spell(d.triggerDebuffSpell):nullptr;
    if(!child||!child->triggeredOnly||!child->unsupportedReason.empty()||child->sourceDamageClass||child->damage||child->controlProfile||
       child->snarePercent||localHasPeriodicDamage(*child)||child->areaKind||child->triggerDebuffSpell||!localHasCharacterDebuff(*child)||
       !humanDebuffFields(*child)||!child->durationMs||child->durationMs>600000||child->indefiniteDuration)return nullptr;
    return child;
}
void humanControlTrigger(LocalRealmPlayer& source,LocalRealmPlayer& target,const LocalSpellDefinition& d,LocalMeleeOutcome outcome,
                         const std::vector<LocalRealmPlayer*>& players) {
    const auto* child=humanControlTriggerChild(d);
    if(!child||(localOutcomeNullifiesDamage(outcome)&&outcome!=LocalMeleeOutcome::Reflect))return;
    auto& holder=outcome==LocalMeleeOutcome::Reflect?source:target;
    if(holder.dead||!holder.health||!humanControlRoom(source,holder,*child))return;
    applyHumanControl(source,holder,*child,child->durationMs,humanSpellImmune(holder,*child)?LocalMeleeOutcome::Immune:LocalMeleeOutcome::Hit,players);
}
/// P4 a magic control whose aura also carries a PERIODIC_DAMAGE (Entangling Roots 339 ..: MOD_ROOT and the DoT on one aura;
/// Spell::EffectApplyAura builds both effects at once): applyHumanControl holds the control with its diminishing returns and PvP
/// limit, and the aura ticks as a character's DoT (humanPeriodicTick) for the control's diminished duration. Entangling Roots is
/// SPELL_ATTR5_LIMIT_N: the druid's roots of the rank chain on another character leave (removeSingleTargetAuras).
bool humanControlPeriodicProfile(const LocalSpellDefinition& d) const {
    if(!localHasPeriodicDamage(d)||!d.controlProfile)return false;
    auto control=d;control.periodicDamage=control.periodicDamageMax=control.periodicIntervalMs=0;control.periodicDamagePerLevel=0;
    auto periodic=d;periodic.controlProfile=0;periodic.sourceLimitN=false;periodic.controlBreakable=false;periodic.controlBreakCharge=false;periodic.controlBreakCharges=0;
    return humanControlSpellProfile(control)&&humanPeriodicSpellProfile(periodic)&&d.periodicIntervalMs<=d.durationMs;
}
/// P4 Hunter's Mark (1130 .. 53338) at a character: a MAGIC class aura whose effects are SPELL_AURA_MOD_STALKED (68) and
/// RANGED_ATTACK_POWER_ATTACKER_BONUS (127) alone. applyHumanControl holds it (no control, no diminishing group) with the bonus
/// after the caster's modifiers (characterDebuffAmount: Improved Hunter's Mark, Glyph of Hunter's Mark); the stalked effect
/// keeps the character detectable by its caster (Unit::IsAlwaysDetectableFor, humanStealthDetectedBy) and the bonus joins the
/// attack power of a ranged weapon spell at it (humanRangedAttackerAp).
bool humanMarkProfile(const LocalSpellDefinition& d) const {
    bool stalked=false;
    for(unsigned k=0;k<3;++k) {
        if(!d.sourceEffect[k])continue;
        if(d.sourceEffect[k]!=6||(d.effectAura[k]!=68&&d.effectAura[k]!=127))return false;
        stalked=stalked||d.effectAura[k]==68;
    }
    if(!stalked||!d.durationMs||d.durationMs>600000||d.indefiniteDuration||d.controlRemovalSpell||d.npcRemovalSpellId)return false;
    auto shape=d;shape.debuffRangedAttackerAp=0;shape.damage=1;
    return humanDirectSpellProfile(shape);
}
/// SPELL_AURA_MOD_STALKED of `seer` on the character (Unit::HasAuraTypeWithCaster).
bool humanStalkedBy(const LocalRealmPlayer& target,uint64_t seer) const {
    return std::any_of(npcPeriodic.begin(),npcPeriodic.end(),[&](const auto& a){
        const auto* s=a.remaining&&a.target==target.guid&&a.caster==seer?content->spell(a.spell):nullptr;
        return s&&std::find(s->effectAura.begin(),s->effectAura.end(),uint16_t(68))!=s->effectAura.end();});
}
/// Unit::GetTotalAuraModifier(SPELL_AURA_RANGED_ATTACK_POWER_ATTACKER_BONUS) of a character.
int32_t humanRangedAttackerAp(const LocalRealmPlayer& target) const {
    int64_t total=0;
    for(const auto& a:npcPeriodic)if(a.remaining&&a.target==target.guid)total+=a.rangedAttackerAp;
    return int32_t(std::clamp<int64_t>(total,0,100000));
}
/// P4 SPELL_ATTR5_LIMIT_N (Hunter's Mark): Unit::_AddAura registers the new aura among the caster's single-cast auras and removes
/// every other one Aura::IsSingleTargetWith matches (GetSpellInfo()->IsRankOf: the same rank chain), whatever unit holds it - a
/// creature's (npcBuffs) and a character's (npcPeriodic) alike; `keepNpc` / `keepHuman` hold the new one.
void removeSingleTargetAuras(uint64_t caster,const LocalSpellDefinition& d,const LocalRealmNpc* keepNpc,uint64_t keepHuman,
                             const std::vector<LocalRealmPlayer*>* players=nullptr) {
    if(!d.sourceLimitN)return;
    const auto first=[](const LocalSpellDefinition& s){return s.firstRankSpell?s.firstRankSpell:s.id;};
    for(auto& other:npcs)if(&other!=keepNpc)
        npcEraseBuffs(other,[&](const LocalNpcBuff& b){const auto* old=content->spell(b.spellId);return b.casterGuid==caster&&old&&first(*old)==first(d);});
    bool removed=false;
    for(auto& a:npcPeriodic)if(a.remaining&&a.caster==caster&&a.target!=keepHuman)
        if(const auto* old=content->spell(a.spell);old&&first(*old)==first(d)) {
            auto* held=players?player(a.target,*players):nullptr;
            npcControlEnded(a,held);npcAuraRemoved(a);a.remaining=0;a.control=0;removed=true;
        }
    if(removed&&players)refreshHealingViews(*players);
}
/// P4 the hostile stat auras applyCharacterDebuff lands on a creature (Spell::EffectApplyAura of a negative aura), at a character:
/// the ones its harmful aura views carry and its stats read (localPlayerViewModifiers, localMeleeArmor) - MOD_ATTACK_POWER (99:
/// Demoralizing Shout, Curse of Weakness), MOD_MELEE_HASTE / MOD_MELEE_RANGED_HASTE (138 / 141: Thunder Clap, Frost Fever's pair),
/// MOD_HIT_CHANCE (54: Insect Swarm), MOD_RESISTANCE_PCT on armor (101: Faerie Fire, Expose Armor), MOD_RESISTANCE (22: Curse of the
/// Elements), MOD_DAMAGE_PERCENT_TAKEN (87), MOD_HEALING_PCT (118), HASTE_SPELLS (216: Curse of Tongues) and Hunter's Mark's
/// RANGED_ATTACK_POWER_ATTACKER_BONUS. A spell with any other hostile aura (MOD_STAT, MOD_DAMAGE_FROM_CASTER, the attacker
/// critical / hit chances, MOD_DETECT_RANGE) or a stacking one stays refused at a character.
/// P4 and MOD_DISARM / MOD_DISARM_OFFHAND / MOD_DISARM_RANGED (67 / 254 / 278: Disarm 676, Dismantle 51722, Psychic Horror's
/// 64058 - HandleAuraModDisarm's UNIT_FLAG_DISARMED / UNIT_FLAG2_DISARM_OFFHAND / _RANGED, Unit::CanUseAttackType), and a flat
/// MOD_DAMAGE_TAKEN with the aura's charges (14: Hemorrhage - spent by the hits the character takes of the spell's ProcFlags,
/// Aura::ConsumeProcCharges: playerDebuffChargesSpent), and Mark of Blood's DUMMY with its 20 charges (49005: spell_dk_mark_of_blood,
/// humanMarkOfBloodProc - every damaging hit of the marked character heals its victim through 61607's HEAL_PCT), and
/// MOD_DAMAGE_FROM_CASTER (271: Haunt - the caster's spells its EffectSpellClassMask names take the percentage more,
/// Unit::SpellDamageBonusTaken: humanFromCasterTaken).
static void humanClearDebuffFields(LocalSpellDefinition& d) {
    d.debuffAttackPower=0;d.debuffMeleeHastePct=0;d.debuffRangedHastePct=0;d.debuffHitChancePct=0;d.debuffArmorPct=0;d.debuffResistance=0;
    d.debuffDamageTakenPct=0;d.debuffHealingPct=0;d.debuffCastSpeedPct=0;d.debuffRangedAttackerAp=0;
    d.debuffDisarmMask=0;d.debuffDamageTakenFlat=0;d.markOfBloodCharges=0;d.debuffFromCasterPct=0;
}
static bool humanDebuffFields(const LocalSpellDefinition& d) {
    auto rest=d;humanClearDebuffFields(rest);
    return !localHasCharacterDebuff(rest)&&(d.maxAuraStacks<=1||!localHasCharacterDebuff(d))&&
        (!d.debuffRangedHastePct||d.debuffRangedHastePct==d.debuffMeleeHastePct)&&(!d.debuffDamageTakenPct||d.debuffDamageTakenMask)&&
        (!d.debuffResistance||d.debuffResistanceMask)&&d.debuffAttackPower<=0&&d.debuffMeleeHastePct<=0&&d.debuffHitChancePct<=0&&
        d.debuffArmorPct<=0&&d.debuffResistance<=0&&d.debuffDamageTakenPct>=0&&d.debuffHealingPct<=0&&d.debuffCastSpeedPct<=0&&
        d.debuffDisarmMask<8&&d.debuffDamageTakenFlat>=0&&(!d.debuffDamageTakenFlat||(d.debuffDamageTakenFlatMask&&!(d.debuffDamageTakenFlatMask&~127u)&&
        (!d.debuffDamageTakenPct||d.debuffDamageTakenFlatMask==d.debuffDamageTakenMask)))&&(!d.debuffTakenCharges||d.debuffDamageTakenFlat)&&
        (!d.markOfBloodCharges||(d.markOfBloodSpell&&d.markOfBloodPct&&d.markOfBloodPct<=100));
}
/// P4 a MAGIC class aura spell of such stat auras and / or a snare (MOD_DECREASE_SPEED: Curse of Exhaustion, Frost Shock's rank
/// shape without damage) at a character: applyHumanControl holds it on the character's harmful auras (no control).
bool humanDebuffSpellProfile(const LocalSpellDefinition& d) const {
    const bool stats=localHasCharacterDebuff(d);
    if(d.damage||d.controlProfile||!(d.snarePercent||stats)||(stats&&!humanDebuffFields(d))||d.debuffRangedAttackerAp||d.snarePercent>99||
       !d.durationMs||d.durationMs>600000||d.indefiniteDuration||d.controlRemovalSpell||d.npcRemovalSpellId)return false;
    auto shape=d;humanClearDebuffFields(shape);shape.snarePercent=0;shape.damage=1;
    if(!d.sourceDamageClass&&d.markOfBloodCharges&&!d.snarePercent)shape.sourceDamageClass=1; // P4 Mark of Blood: a NONE class aura (no hit roll)
    if(humanAfterCastDisease(d))shape.triggerDebuffSpell=0; // P4 Chains of Ice's Frost Fever
    return humanDirectSpellProfile(shape);
}
/// P4 spell_dk_chains_of_ice::HandleAfterCast: the explicit target the cast hit (missCondition NONE) gets Frost Fever 55095, cast
/// triggered by the knight - a plain periodic child (humanTriggeredPeriodicChild, applyHumanTriggeredPeriodic).
const LocalSpellDefinition* humanAfterCastDisease(const LocalSpellDefinition& d) const {
    const auto* child=d.triggerDebuffSpell&&d.spellFamily==15&&d.snarePercent&&d.snareDecayPct?content->spell(d.triggerDebuffSpell):nullptr;
    return child&&child->unsupportedReason.empty()&&humanTriggeredPeriodicChild(*child)?child:nullptr;
}
/// The amounts on the character's aura: AuraEffect::CalculateAmount with the caster's effect modifiers (characterDebuffAmount, the
/// creature path's) - one stack each (humanDebuffFields refuses a stacking one).
void fillHumanDebuff(const LocalRealmPlayer& source,const LocalSpellDefinition& d,NpcPeriodic& a) const {
    const auto amount=[&](int32_t base,float perLevel,uint8_t slot,int32_t lo,int32_t hi){return base?std::clamp(characterDebuffAmount(source,d,base,perLevel,slot),lo,hi):0;};
    a.attackPower=amount(d.debuffAttackPower,d.debuffAttackPowerPerLevel,d.debuffAttackPowerSlot,-1000000,0);
    a.hastePct=int16_t(amount(d.debuffMeleeHastePct,0.f,d.debuffHasteSlot,-1000,0));a.hasteRanged=d.debuffRangedHastePct!=0;
    a.hitChancePct=int8_t(amount(d.debuffHitChancePct,0.f,d.debuffHitChanceSlot,-100,0));
    a.armorPercent=int8_t(amount(d.debuffArmorPct,0.f,d.debuffArmorSlot,-99,0));
    a.resistance=amount(d.debuffResistance,0.f,d.debuffResistanceSlot,-100000,0);a.resistanceSchool=a.resistance?d.debuffResistanceMask:0;
    a.damageTakenPct=int16_t(amount(d.debuffDamageTakenPct,0.f,d.debuffDamageTakenSlot,0,1000));a.schoolMask=a.damageTakenPct?d.debuffDamageTakenMask:0;
    a.castSpeedPct=int16_t(amount(d.debuffCastSpeedPct,0.f,d.debuffCastSpeedSlot,-1000,0));
    a.disarmMask=d.debuffDisarmMask;a.disarmed=(d.debuffDisarmMask&1u)!=0; // P4 HandleAuraModDisarm
    a.damageTakenFlat=amount(d.debuffDamageTakenFlat,0.f,d.debuffDamageTakenFlatSlot,0,1000000); // P4 Hemorrhage's MOD_DAMAGE_TAKEN
    if(a.damageTakenFlat&&!a.schoolMask)a.schoolMask=d.debuffDamageTakenFlatMask;
    a.fromCasterPct=int16_t(amount(d.debuffFromCasterPct,0.f,d.debuffFromCasterSlot,0,1000)); // P4 Haunt
    if(d.markOfBloodCharges&&d.markOfBloodSpell){a.markOfBloodCharges=d.markOfBloodCharges;a.markOfBloodPct=d.markOfBloodPct;a.markOfBloodSpell=d.markOfBloodSpell;}
    if(a.damageTakenFlat&&d.debuffTakenCharges){a.takenCharges=d.debuffTakenCharges;a.takenChargeFlags=d.debuffTakenProcFlags;a.takenChargeSchool=0;}
}
/// Unit::IsHighestExclusiveAura(aura, true) on a character, as applyCharacterDebuff on a creature: against every held group-mate of
/// SPELL_GROUP_STACK_RULE_EXCLUSIVE_HIGHEST carrying the same amount, a weaker new aura is removed at once (false) and a stronger one
/// removes the weaker held aura (the |amount|, then the effect count on a tie).
bool humanHighestExclusive(const NpcPeriodic& fresh,const LocalSpellDefinition& d,LocalRealmPlayer& target) {
    const auto first=[](const LocalSpellDefinition& s){return s.firstRankSpell?s.firstRankSpell:s.id;};
    const auto fields=[](const NpcPeriodic& a){return std::array<int32_t,7>{a.attackPower,a.hastePct,a.hitChancePct,a.armorPercent,a.resistance,a.damageTakenPct,a.castSpeedPct};};
    const auto count=[&](const NpcPeriodic& a){unsigned k=0;for(auto v:fields(a))k+=v!=0;return k;};
    std::vector<NpcPeriodic*> weaker;
    for(auto& a:npcPeriodic) {
        const auto* old=a.remaining&&a.target==target.guid&&a.spell!=d.id?content->spell(a.spell):nullptr; // the same spell: replaced above
        if(!old||localSpellGroupStackRule(first(d),first(*old))!=LocalSpellGroupStackRule::ExclusiveHighest)continue;
        const auto now=fields(fresh),held=fields(a);
        for(size_t k=0;k<now.size();++k) {
            if(!now[k]||!held[k])continue;
            int64_t diff=int64_t(std::abs(now[k]))-int64_t(std::abs(held[k]));
            if(!diff)diff=int64_t(count(fresh))-int64_t(count(a));
            if(diff<0){LOG_INFO("[LOCAL_PVP_DEBUFF] weaker than group-mate player=",target.guid," spell=",d.id," held=",a.spell);return false;}
            if(diff>0)weaker.push_back(&a);
        }
    }
    for(auto* a:weaker)if(a->remaining){npcControlEnded(*a,&target);npcAuraRemoved(*a);a->remaining=0;a->control=0;}
    return true;
}
/// P4 an area around the caster or a destination (TARGET_UNIT_SRC_AREA_ENEMY / DEST_AREA_ENEMY / CONE_ENEMY) at the characters in it:
/// Spell::SelectImplicitAreaTargets takes every unit WorldObjectSpellAreaTargetCheck admits - a character the caster may attack
/// (IsValidAttackTarget) - with the creatures, each judged on its own (Spell::AddUnitTarget: MagicSpellHitResult with its
/// reflection, or MeleeSpellHitResult and its own critical), the damage (EffectSchoolDMG: Arcane Explosion, Thunder Clap, Holy Wrath;
/// EffectWeaponDmg's own weapon roll: Whirlwind, Fan of Knives) through DoAllEffectOnLaunchTarget's CalculateAOEDamageReduction and
/// the 10 / targets cap, then the auras of DoSpellHitOnUnit at each unit hit: a snare (Thunder Clap, Cone of Cold), a stun / root /
/// fear (Holy Wrath, Frost Nova, Psychic Scream: diminishing returns, PvP limit) and the stat auras (Demoralizing Shout, Thunder
/// Clap's MOD_MELEE_HASTE) and the knock back (Blast Wave, Thunderstorm: humanKnockback). Taunts, threat, periodic auras, script
/// hits and the death knight's area arms stay refused at characters (the creatures alone take them).
/// P4 Holy Nova's spell_linked_spell heal (15237 -> 23455 ..): the caster's party around it, cast as the parent returns whatever
/// units the hostile area took (executeCastSpell's linkedCastSpell arm) - nothing of it reaches the enemy characters.
bool humanLinkedPartyHeal(const LocalSpellDefinition& d) const {
    const auto* child=d.linkedCastSpell?content->spell(d.linkedCastSpell):nullptr;
    return child&&child->areaKind==2&&child->heal&&!child->damage&&!child->periodicHeal;
}
/// P4 spell_warl_shadowflame (-47897): OnEffectHitTarget(EFFECT_0) casts 47960 / 61291 at every unit the cone hit, triggered - a
/// plain PERIODIC_DAMAGE of SPELL_ATTR3_IGNORE_HIT_RESULT (applyHumanTriggeredPeriodic: no roll of its own, the immunity).
bool humanAreaTriggerChild(const LocalSpellDefinition& d) const {
    const auto* child=d.areaHitTriggerSpell?content->spell(d.areaHitTriggerSpell):nullptr;
    return child&&child->triggeredOnly&&child->sourceAlwaysHit&&humanTriggeredPeriodicChild(*child);
}
bool humanAreaProfile(const LocalSpellDefinition& d) const {
    if(!d.clientSpell||d.passive||d.npcOnly||d.sourceNotOnPlayer||!d.unsupportedReason.empty()||d.areaKind!=1||!(d.areaRadius>0.f)||
       !d.schoolMask||(d.schoolMask&~127u)||d.sourceDamageClass<1||d.sourceDamageClass>3)return false;
    const bool stats=localHasCharacterDebuff(d);
    if(!(d.damage||d.weaponStrike||d.snarePercent||d.controlProfile||stats))return false;
    if((stats&&!humanDebuffFields(d))||d.debuffRangedAttackerAp||d.tauntProfile||d.threatEffect||d.areaScriptThreatSpell||d.pestilenceProfile||
       (d.areaHitTriggerSpell&&!humanAreaTriggerChild(d))||d.itemSpell||localHasPeriodicDamage(d)||d.heal||d.periodicHeal||d.afterHitDamageSpell||
       (d.triggerDebuffSpell&&!d.areaExcludeExplicit)||
       d.divineStormHealPct||d.chimeraShot||d.directLeechPermille||d.scriptDamageSpell||d.scriptHealSpell||d.scriptMeleeSpell||
       d.dualDamageSpell||d.dualHealSpell||(d.linkedCastSpell&&!humanLinkedPartyHeal(d))||d.interruptCast||d.comboFinisher||d.chainTargets!=1||
       d.channelProfile||d.groundAura||d.dispelProfile||d.powerBurnPct||d.manaLeechPct||d.weaponTriggerMain||d.weaponTriggerOff||d.nextSwing||
       d.chargeTarget||d.summonPetEntry||d.totemSlot||d.areaAuraProfile||d.formId||d.deathKnightStrikeArm||(d.sourceProjectileSpeed>0.f&&d.sourceDamageClass==1)||
       d.leechPermille||d.seedBuffer||d.hauntHealPct||d.stormstrikeProfile||localSpellScript(d)!=LocalSpellScript::None)
        return false; // P4 Blood Boil's diseased arm and spell_dk_blood_boil's runic power reach characters (executeCastSpell)
    if(d.controlProfile&&!(d.controlProfile==1||d.controlProfile==2||d.controlProfile==4||d.controlProfile==5||d.controlProfile==6))return false;
    if((d.controlProfile||d.snarePercent||stats)&&(!d.durationMs||d.durationMs>600000||d.indefiniteDuration||d.controlRemovalSpell||
       d.npcRemovalSpellId||d.snarePercent>99))return false;
    // Deviation: a MELEE / RANGED class area's missile (Fan of Knives' thrown blades) lands at once, as the creature path resolves it.
    // Whirlwind's / Fan of Knives' off-hand child, cast triggered around the caster: the same shape.
    if(d.castTriggeredSpell)if(const auto* next=content->spell(d.castTriggeredSpell);!next||next->castTriggeredSpell||!humanAreaProfile(*next))return false;
    return true;
}
/// P4 a spell whose hostile effects at a character are an interrupt, a taunt or threat alone (Counterspell 2139, Mind Freeze
/// 47528, Wind Shear 57994; Taunt 355, Hand of Reckoning 62124; Feint 1966 ..): SpellHitResult of its class (a MAGIC one may be
/// reflected), then Spell::DoSpellHitOnUnit - SPELL_EFFECT_INTERRUPT_CAST (EffectInterruptCast: the school lockout of
/// interruptHumanCast), SPELL_EFFECT_ATTACK_ME (EffectTaunt), SPELL_EFFECT_THREAT / MODIFY_THREAT_PERCENT (EffectThreat,
/// EffectModifyThreatPercent) and the MOD_TAUNT aura. A character has no threat list (Unit::CanHaveThreatList), so EffectTaunt /
/// EffectThreat return and HandleModTaunt changes nothing: the spell still hits, the MOD_TAUNT aura is held for its duration
/// (DIMINISHING_TAUNT raises the level, ApplyDiminishingToDuration scales only an OBEYS_TAUNT creature) and EffectTaunt casts
/// 67485 at a target whose victim is not the paladin first (Hand of Reckoning). Mind Soothe 453's MOD_DETECT_RANGE reaches a
/// humanoid character the same way: AuraEffect::HandleModDetectRange changes only a creature's aggro range, the aura is held.
/// A MELEE class one already admitted as a strike
/// (Kick, Pummel: humanMeleeSpellProfile) stays there.
bool humanSpellHitOnlyProfile(const LocalSpellDefinition& d) const {
    if(!d.clientSpell||d.passive||d.npcOnly||d.sourceNotOnPlayer||!d.unsupportedReason.empty()||d.sourceDamageClass<1||d.sourceDamageClass>3||
       !d.schoolMask||(d.schoolMask&~127u)||d.areaKind||d.areaRadius||d.chainTargets!=1||d.groundAura||d.channelProfile||d.damage||d.weaponStrike||
       localHasPeriodicDamage(d)||d.controlProfile||d.snarePercent||humanDetectRangeRest(d)||d.interruptTriggerSpell||d.triggerDebuffSpell||
       d.castTriggeredSpell||d.linkedCastSpell||d.dispelProfile||localSpellScript(d)!=LocalSpellScript::None||humanMeleeSpellProfile(d))return false;
    bool any=false,aura=false;
    for(unsigned k=0;k<3;++k) {
        const auto e=d.sourceEffect[k];if(!e)continue;
        if((e==68&&d.interruptCast)||e==63||e==114||e==125){any=true;continue;}
        if(e==6&&d.effectAura[k]==11&&d.tauntProfile==1){any=aura=true;continue;}
        if(e==6&&d.effectAura[k]==91&&d.debuffDetectRange<0){any=aura=true;continue;} // Mind Soothe: MOD_DETECT_RANGE, a creature's aggro range only
        return false;
    }
    if(aura&&(!d.durationMs||d.durationMs>600000||d.indefiniteDuration))return false;
    if(d.tauntDamageSpell)if(const auto* child=content->spell(d.tauntDamageSpell);!child||!child->unsupportedReason.empty()||!child->triggeredOnly)return false;
    return any;
}
/// Any hostile stat aura beside Mind Soothe's MOD_DETECT_RANGE (a creature's detection; held inert on a character).
static bool humanDetectRangeRest(const LocalSpellDefinition& d) {auto rest=d;rest.debuffDetectRange=0;return localHasCharacterDebuff(rest);}
void humanSpellHitOnly(LocalRealmPlayer& source,LocalRealmPlayer& target,const LocalSpellDefinition& d,LocalMeleeOutcome outcome,uint32_t duration,
                       const std::vector<LocalRealmPlayer*>& players) {
    bool interrupt=false,attackMe=false,aura=false;
    for(unsigned k=0;k<3;++k){interrupt=interrupt||(d.sourceEffect[k]==68&&d.interruptCast);attackMe=attackMe||d.sourceEffect[k]==114;
        aura=aura||(d.sourceEffect[k]==6&&(d.effectAura[k]==11||d.effectAura[k]==91));}
    LocalRealmPlayer* holder=&target;uint64_t reflector=0;
    if(outcome==LocalMeleeOutcome::Reflect&&!aura) { // a reflected taunt aura: applyHumanControl lands it on the caster itself
        LocalCombatEvent event{0,source.guid,target.guid,d.id,source.mapId,source.instanceId,1,0,0,LocalCombatEventKind::SpellHit};
        event.outcome=outcome;event.attackType=LocalCombatAttackType::Magic;event.spellTypeMask=4;
        event.reflectionOnly=true;event.reflectionSource=target.guid;emitCombatEvent(event,players);
        reflector=target.guid;holder=&source;outcome=humanMagicHit(source,source,d);
    }
    const bool reflectedAura=outcome==LocalMeleeOutcome::Reflect&&aura;
    const bool lands=!localOutcomeNullifiesDamage(outcome)&&!reflectedAura;
    if(lands&&holder!=&source) {
        if(!d.sourceNoThreat)engageHumanCombat(source,*holder);
        // EffectTaunt, Hand of Reckoning: 67485 cast triggered at a target whose victim is not the caster (its own hit result).
        if(attackMe&&d.tauntDamageSpell&&holder->attackTarget!=source.guid)
            if(const auto* child=content->spell(d.tauntDamageSpell))castHumanChannelChild(source,*holder,*child,0,false,players);
        if(interrupt&&!holder->dead&&interruptHumanCast(*holder,d))
            LOG_INFO("[LOCAL_PVP_SPELL] interrupt player=",source.guid," target=",holder->guid," spell=",d.id);
    }
    if(aura&&lands&&holder->dead)return; // 67485 killed it
    if(aura&&(reflectedAura||lands)&&humanControlRoom(source,reflectedAura?source:*holder,d)) {
        applyHumanControl(source,*holder,d,duration,outcome,players); // the MOD_TAUNT aura and the hit's event
        return;
    }
    if(lands&&!d.sourceSuppressTargetProcs)breakStealth(*holder); // Spell::DoSpellHitOnUnit: a hostile spell ends MOD_STEALTH
    LocalCombatEvent event{0,source.guid,holder->guid,d.id,holder->mapId,holder->instanceId,0,0,0,LocalCombatEventKind::SpellHit};
    event.outcome=outcome;event.attackType=d.sourceDamageClass>=2?localProcSpellAttackType(d.sourceDamageClass):LocalCombatAttackType::Magic;
    event.spellTypeMask=4;event.schoolMask=d.schoolMask;event.reflectionSource=reflector;event.positiveSpell=false;emitCombatEvent(event,players);
}
/// P4 Spell::EffectKnockBack at a character an area hit (Blast Wave 11113 .., Thunderstorm 51490 ..): never one on a vehicle
/// seat nor a rooted one (UNIT_STATE_ROOT); its cast or channel is interrupted (InterruptNonMeleeSpells(true)), then
/// Unit::KnockbackFrom the caster's position at MiscValue / 10 and the amount / 10 (SMSG_MOVE_KNOCK_BACK: arenaKnockback).
void humanKnockback(const LocalRealmPlayer& source,LocalRealmPlayer& target,const LocalSpellDefinition& d) {
    if(target.dead||!target.health||target.vehicleGuid||(localPlayerControl(target,*content)&2u))return;
    if(target.castingSpellId)clearCast(target,LocalCastStatus::Interrupted);
    if(d.areaKnockbackSpeedXY<=0.1f&&d.areaKnockbackSpeedZ<=0.1f)return;
    arenaKnockback(target,source.x,source.y,d.areaKnockbackSpeedXY,d.areaKnockbackSpeedZ);
    LOG_INFO("[LOCAL_PVP_AREA] knock back player=",source.guid," target=",target.guid," spell=",d.id);
}
/// P4 Unit::SpellDamageBonusTaken's SPELL_AURA_MOD_DAMAGE_FROM_CASTER at a character: AddPct(TakenTotalMod) for every such aura of
/// `caster` on it that IsAffectedOnSpell (the spell's family and an EffectSpellClassMask bit of its flags) - Haunt's 20 % on the
/// warlock's shadow damage over time, direct or periodic.
uint32_t humanFromCasterTaken(const LocalRealmPlayer& target,uint64_t caster,const LocalSpellDefinition& d,uint32_t amount) const {
    float factor=1.f;
    for(const auto& a:npcPeriodic)if(a.fromCasterPct&&a.remaining&&a.target==target.guid&&a.caster==caster)
        if(const auto* s=content->spell(a.spell);s&&s->spellFamily==d.spellFamily&&((s->debuffFromCasterMask[0]&d.spellFamilyFlags[0])||
           (s->debuffFromCasterMask[1]&d.spellFamilyFlags[1])||(s->debuffFromCasterMask[2]&d.spellFamilyFlags[2])))factor*=1.f+float(a.fromCasterPct)/100.f;
    return factor==1.f?amount:uint32_t(std::clamp(float(amount)*factor,0.f,1000000.f));
}
/// P4 spell_warr_shattering_throw (64380, spell_linked_spell of 64382 - type 0, cast at the explicit target when 64382 is cast):
/// HandleScript's Unit::RemoveAurasWithMechanic(MECHANIC_IMMUNE_SHIELD, AURA_REMOVE_BY_ENEMY_SPELL) on the character - its helpful
/// auras of the mechanic (Divine Shield, Ice Block, Hand of Protection). 64380 is SPELL_ATTR0_NO_IMMUNITIES and
/// SPELL_ATTR3_ALWAYS_HIT: it lands whatever 64382's own result, before 64382's hit (64380 has no travel time).
void humanRemoveMechanicAuras(LocalRealmPlayer& target,uint32_t mask) {
    bool changed=false;
    for(auto& a:target.statAuras)if(a.remainingMs&&a.mapId==target.mapId&&a.instanceId==target.instanceId)
        if(const auto* s=content->spell(a.spellId);s&&(localSpellMechanicMask(*s)&mask)) {
            LOG_INFO("[LOCAL_PVP_SPELL] mechanic aura removed target=",target.guid," aura=",a.spellId);
            a.remainingMs=0;changed=true;
        }
    if(changed)stats(target,*content,false);
}
/// P4 Intimidating Shout 5246 at a character (spell_warr_intimidating_shout): EFFECT_0's TRIGGER_SPELL 20511 (MOD_STUN, the cower) at the
/// explicit character the shout hit (MagicSpellHitResult; 20511 a NONE class child - its immunity alone), and EFFECT_1 / EFFECT_2 (MOD_FEAR
/// with its MOD_INCREASE_SPEED) at the enemies around the warrior, FilterTargets leaving the explicit target out: each character its own
/// MagicSpellHitResult, diminishing returns and PvP limit (applyHumanControl). Deviation: a shout aimed at a character fears no creature
/// around the warrior (a shout aimed at a creature fears the characters around: humanAreaProfile).
bool humanShoutProfile(const LocalSpellDefinition& d) const {
    if(!d.areaExcludeExplicit||d.areaKind!=1||!(d.areaRadius>0.f)||d.areaRadius>30.f||d.controlProfile!=5||d.damage||localHasPeriodicDamage(d)||
       d.snarePercent||localHasCharacterDebuff(d)||!d.durationMs||d.durationMs>600000||d.indefiniteDuration||d.sourceDamageClass!=1)return false;
    const auto* child=d.triggerDebuffSpell?content->spell(d.triggerDebuffSpell):nullptr;
    if(!child||!child->triggeredOnly||!child->unsupportedReason.empty()||child->controlProfile!=1||child->damage||!child->durationMs||
       child->durationMs>600000||child->indefiniteDuration)return false;
    auto shape=d;shape.areaExcludeExplicit=false;shape.areaKind=0;shape.areaRadius=0;shape.triggerDebuffSpell=0;
    return humanControlSpellProfile(shape);
}
void humanShout(LocalRealmPlayer& p,LocalRealmPlayer& target,const LocalSpellDefinition& d,LocalMeleeOutcome outcome,uint32_t duration,
                const std::vector<LocalRealmPlayer*>& players) {
    LocalCombatEvent hit{0,p.guid,target.guid,d.id,target.mapId,target.instanceId,0,0,0,LocalCombatEventKind::SpellHit};
    hit.outcome=outcome;hit.attackType=LocalCombatAttackType::Magic;hit.spellTypeMask=4;hit.schoolMask=d.schoolMask;
    if(outcome==LocalMeleeOutcome::Reflect){hit.reflectionOnly=true;hit.reflectionSource=target.guid;}
    emitCombatEvent(hit,players);
    // EffectTriggerSpell at LAUNCH_TARGET: the unit hit, or the warrior after a reflection.
    if(const auto* child=content->spell(d.triggerDebuffSpell)) {
        auto* holder=outcome==LocalMeleeOutcome::Reflect?&p:!localOutcomeNullifiesDamage(outcome)?&target:nullptr;
        if(holder&&!holder->dead&&holder->health&&humanControlRoom(p,*holder,*child)) {
            if(holder!=&p)engageHumanCombat(p,*holder);
            applyHumanControl(p,*holder,*child,child->durationMs,humanSpellImmune(*holder,*child)?LocalMeleeOutcome::Immune:LocalMeleeOutcome::Hit,players);
        }
    }
    // SpellEffectInfo::CalcRadius with SPELLMOD_RADIUS, then WorldObjectSpellAreaTargetCheck around the warrior.
    const float radius=d.areaRadius*std::max(0.f,1.f+float(localTalentCastModifier(p,*content,d,6,true))/100.f)+float(localTalentCastModifier(p,*content,d,6,false));
    std::vector<LocalRealmPlayer*> area;
    for(auto* o:players) {
        if(!o||o==&p||o==&target||o->dead||!o->health||o->mapId!=p.mapId||o->instanceId!=p.instanceId||!humanCanAttack(p,*o,2)||!humanAttackTargetVisible(p,*o,true))continue;
        const auto dist=distance2(p.x,p.y,p.z,o->x,o->y,o->z);const float range=radius+kLocalDefaultCombatReach;
        if(!std::isfinite(dist)||dist>range*range||!localLineOfSightReadyPlayers(&collision,p.mapId,p.x,p.y,p.z,o->x,o->y,o->z))continue;
        area.push_back(o);
    }
    std::sort(area.begin(),area.end(),[](const auto* a,const auto* b){return a->guid<b->guid;});
    for(auto* o:area) {
        const auto rolled=humanSpellHitOutcome(p,*o,d);
        if(o->dead||!humanControlRoom(p,rolled==LocalMeleeOutcome::Reflect?p:*o,d))continue;
        if(!localOutcomeNullifiesDamage(rolled))engageHumanCombat(p,*o);
        applyHumanControl(p,*o,d,duration,rolled,players);
    }
}
bool humanSpellProfile(const LocalSpellDefinition& d) const {
    return humanShoutProfile(d)||humanSpellHitOnlyProfile(d)||humanControlPeriodicProfile(d)||humanDirectSpellProfile(d)||humanControlSpellProfile(d)||humanPeriodicSpellProfile(d)||humanMeleeSpellProfile(d)||humanDirectTriggerProfile(d)||humanMarkProfile(d)|| // P4
        humanDebuffSpellProfile(d)||humanMissileProfile(d)||humanMagicChain(d)||humanDispelProfile(d)||humanChannelProfile(d)||humanPossessProfile(d); // P4 stat debuffs, missiles, magic chains, Purge, channels
}
bool humanControlRoom(const LocalRealmPlayer& source,const LocalRealmPlayer& target,const LocalSpellDefinition& d) const {
    size_t retained=0;
    for(const auto& a:npcPeriodic)if(a.remaining&&a.target==target.guid) {
        const auto* old=content->spell(a.spell);
        if(a.spell==d.id||(old&&!localAuraCanStackWith(*content,d,source.guid,*old,a.caster)))continue;
        ++retained;
    }
    return retained<MaxNpcPeriodicPerTarget;
}
bool humanControlLeaseReady(const NpcPeriodic& a,const std::vector<LocalRealmPlayer*>& players) {
    const auto* source=player(a.caster,players);const auto* target=player(a.target,players);
    const auto* opponent=a.humanReflector?player(a.humanReflector,players):source;
    if(target)observePvpLifecycle(*target);
    if(source&&target&&duelPair(source->guid,target->guid))return true; // 4.850 the duel's lease
    if(opponent&&target&&duelPair(opponent->guid,target->guid))return true; // P4 a reflected aura on its caster: the reflector's duel
    if(opponent&&target&&worldPvpEnemy(*opponent,*target))return true; // 4.926 the open world's lease
    if(!source||!target||!opponent||!(opponent->phaseMask&target->phaseMask)||pvpRelation(*opponent,*target)!=LocalPvpRelation::Enemy)return false;
    // A committed control outlives its caster's death, not its match lease.
    return std::any_of(pvpInstances.begin(),pvpInstances.end(),[&](const auto& world){
        return world.id==a.instanceId&&world.mapId==a.mapId&&world.match==a.humanMatch&&activePvpMatches.count(world.match);});
}
/// P4 `withPeriodic`: the same aura's PERIODIC_DAMAGE (Entangling Roots: humanControlPeriodicProfile) ticks on the control's
/// entry (fillHumanPeriodic), one aura as on the creature. `triggered`: cast by an aura's proc (Spell::DoSpellHitOnUnit's
/// m_triggeredByAuraSpell - Intimidation's 24394), GetDiminishingReturnsGroupForSpell's triggered stun / root groups.
LocalMeleeOutcome applyHumanControl(LocalRealmPlayer& source,LocalRealmPlayer& explicitTarget,const LocalSpellDefinition& d,
                                    uint32_t duration,LocalMeleeOutcome outcome,const std::vector<LocalRealmPlayer*>& players,bool withPeriodic=false,
                                    bool triggered=false) {
    LocalRealmPlayer* target=&explicitTarget;uint64_t reflector=0;
    if(outcome==LocalMeleeOutcome::Reflect) {
        LocalCombatEvent event{0,source.guid,target->guid,d.id,source.mapId,source.instanceId,1,0,0,LocalCombatEventKind::SpellHit};
        event.outcome=outcome;event.attackType=LocalCombatAttackType::Magic;event.spellTypeMask=4;
        event.reflectionOnly=true;event.reflectionSource=target->guid;emitCombatEvent(event,players);
        reflector=target->guid;target=&source;outcome=humanMagicHit(source,source,d);
    }
    const auto group=localDiminishingGroupForSpell(d,triggered);
    if(!localOutcomeNullifiesDamage(outcome)) {
        // Existing actual victim dispel-duration modifiers before PvP clamp/DR.
        int32_t mod=0;
        if(d.dispelType)for(const auto& a:target->statAuras)
            if(a.remainingMs&&a.mapId==target->mapId&&a.instanceId==target->instanceId)
                if(const auto* buff=content->spell(a.spellId);buff&&buff->buffDispelDurationType==d.dispelType)mod+=buff->buffDispelDurationPct;
        if(mod)duration=uint32_t(std::max<int64_t>(0,int64_t(duration)+int64_t(duration)*std::max(-100,mod)/100));
        const auto limit=localDiminishingLimitDuration(group,d);if(limit)duration=std::min(duration,limit);
        const auto level=localDiminishingRead(*target,group,authorityClockMs);
        if(group!=LocalDiminishingGroup::None&&localDiminishingGroupType(group)!=LocalDiminishingType::None)
            localDiminishingIncrement(*target,group,authorityClockMs);
        duration=uint32_t(float(duration)*localDiminishingMultiplier(group,level,true,false));
        if(!duration)outcome=LocalMeleeOutcome::Immune;
    }
    if(!localOutcomeNullifiesDamage(outcome)) {
        // P4 Stealth / Prowl's one proc charge (SpellMgr's generated entry: PROC_SPELL_TYPE_DAMAGE | NO_DMG_HEAL, TAKEN hit
        // normal or critical): a hostile aura that hit the character ends them, damage or not.
        if(!d.sourceSuppressTargetProcs)breakStealth(*target); // SPELL_ATTR3_SUPPRESS_TARGET_PROCS: no proc of the victim's
        // P4 a MELEE / RANGED class snare without a control (Hamstring, Wing Clip): MOD_DECREASE_SPEED alone, control 0.
        // P4 Hex's MOD_PACIFY_SILENCE (profile 7): UNIT_FLAG_SILENCED (the silence view; its pacify half: localPlayerViewSpellEffects).
        const auto control=uint8_t(!d.controlProfile?0:d.controlProfile==1?1:d.controlProfile==2||d.controlProfile==7?5:d.controlProfile==4?2:d.controlProfile==5?3:4);
        // Preserve a refresh/replacement in the same group without dropping its
        // held stack or restamping removal. Other displaced groups release once.
        size_t slot=npcPeriodic.size();
        for(size_t i=0;i<npcPeriodic.size();++i) {
            const auto& a=npcPeriodic[i];const auto* old=content->spell(a.spell);
            if(!a.remaining||a.target!=target->guid||!(a.spell==d.id||
               (old&&!localAuraCanStackWith(*content,d,source.guid,*old,a.caster))))continue;
            if(slot==npcPeriodic.size())slot=i;
        }
        const bool created=slot==npcPeriodic.size();
        const auto previousGroup=created?LocalDiminishingGroup::None:LocalDiminishingGroup(npcPeriodic[slot].drGroup);
        for(size_t i=0;i<npcPeriodic.size();++i)if(i!=slot) {
            auto& a=npcPeriodic[i];const auto* old=content->spell(a.spell);
            if(a.remaining&&a.target==target->guid&&(a.spell==d.id||
               (old&&!localAuraCanStackWith(*content,d,source.guid,*old,a.caster)))) {
                npcControlEnded(a,target);npcAuraRemoved(a);a.remaining=0;a.control=0;
            }
        }
        if(created){npcPeriodic.push_back({});slot=npcPeriodic.size()-1;}
        else if(previousGroup!=group){npcControlEnded(npcPeriodic[slot],target);npcAuraRemoved(npcPeriodic[slot]);}
        NpcPeriodic aura;aura.caster=source.guid;aura.target=target->guid;aura.spell=d.id;
        aura.remaining=aura.durationMs=duration;aura.mapId=target->mapId;aura.instanceId=target->instanceId;
        aura.casterLevel=source.level;aura.control=control;aura.drGroup=uint8_t(group);
        if(d.snarePercent)aura.slowPercent=std::min<uint8_t>(99,talentedSnarePercent(source,d,d.snareSlot)); // P4 the snare's amount
        if(d.snarePercent&&d.snareDecayPct&&d.snareDecayIntervalMs){aura.decayPct=d.snareDecayPct;aura.decayIntervalMs=d.snareDecayIntervalMs;} // P4 Chains of Ice
        // P4 a strike's MOD_HEALING_PCT (Mortal Strike, Aimed Shot) with the caster's effect modifiers (characterDebuffAmount).
        if(d.debuffHealingPct)aura.healingPct=int16_t(std::clamp(characterDebuffAmount(source,d,d.debuffHealingPct,0.f,d.debuffHealingSlot),-100,0));
        // P4 Hunter's Mark's RANGED_ATTACK_POWER_ATTACKER_BONUS with the caster's modifiers, as on a creature (applyCharacterDebuff).
        if(d.debuffRangedAttackerAp)aura.rangedAttackerAp=std::clamp(characterDebuffAmount(source,d,d.debuffRangedAttackerAp,0.f,d.debuffRangedAttackerApSlot),0,100000);
        // P4 the stat auras (fillHumanDebuff), and Unit::IsHighestExclusiveAura against the held group-mates.
        if(localHasCharacterDebuff(d)&&humanDebuffFields(d)) {
            fillHumanDebuff(source,d,aura);
            if(!humanHighestExclusive(aura,d,*target)) {
                if(created)npcPeriodic.pop_back();
                refreshHealingViews(players);
                LocalCombatEvent event{0,source.guid,target->guid,d.id,target->mapId,target->instanceId,0,0,0,LocalCombatEventKind::SpellHit};
                event.outcome=outcome;event.attackType=d.sourceDamageClass>=2?localProcSpellAttackType(d.sourceDamageClass):LocalCombatAttackType::Magic;
                event.spellTypeMask=4;event.schoolMask=d.schoolMask;emitCombatEvent(event,players);
                return outcome;
            }
        }
        for(const auto& world:pvpInstances)if(world.id==explicitTarget.instanceId)aura.humanMatch=world.match;
        aura.humanReflector=reflector;
        aura.procBreaks=d.controlBreakable;aura.breakChance=d.controlBreakable?100:0;
        aura.breakAmount=d.controlBreakCharge?1:int32_t(localBreakableControlDamage(source.level));
        aura.breakCharges=d.controlBreakCharge?1:d.controlBreakCharges; // 4.272
        if(withPeriodic&&localHasPeriodicDamage(d))fillHumanPeriodic(source,*target,d,aura);
        npcPeriodic[slot]=aura;
        if((created||previousGroup!=group)&&group!=LocalDiminishingGroup::None)
            localDiminishingApply(*target,group,true,authorityClockMs);
        if(control==1||control==3||control==4){clearCast(*target,LocalCastStatus::Interrupted);localStopRangedAuto(*target);}
        if(control==5&&target->castingSpellId)if(const auto* casting=content->spell(target->castingSpellId);
            casting&&casting->preventionType==kLocalPreventionSilence)clearCast(*target,LocalCastStatus::Interrupted);
        refreshHealingViews(players);
    }
    LocalCombatEvent event{0,source.guid,target->guid,d.id,target->mapId,target->instanceId,0,0,0,LocalCombatEventKind::SpellHit};
    event.outcome=outcome;event.attackType=d.sourceDamageClass>=2?localProcSpellAttackType(d.sourceDamageClass):LocalCombatAttackType::Magic;event.spellTypeMask=4; // P4 the spell's class
    event.schoolMask=d.schoolMask;event.reflectionSource=reflector;emitCombatEvent(event,players);
    return outcome;
}
