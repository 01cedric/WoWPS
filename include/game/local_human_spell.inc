// Included inside Impl. Instant-impact direct magic is connected to real
// characters. Delayed missiles/periodic/controls/chains/weapon/script children
// remain explicit unsupported profiles, never silently treated as direct hits.
bool humanDirectSpellProfile(const LocalSpellDefinition& d) const {
    return d.clientSpell&&d.sourceDamageClass==1&&d.damage&&d.schoolMask&&!(d.schoolMask&~127u)&&
        !d.passive&&!d.npcOnly&&!d.sourceNotOnPlayer&&d.unsupportedReason.empty()&&!d.sourceProjectileSpeed&&
        !d.heal&&!d.periodicHeal&&!localHasPeriodicDamage(d)&&!d.snarePercent&&!d.controlProfile&&
        !localHasTimedAura(d)&&!localHasCharacterDebuff(d)&&!d.interruptCast&&!d.dispelProfile&&
        !d.powerBurnPct&&!d.manaLeechPct&&!d.threatEffect&&!d.tauntProfile&&!d.channelProfile&&
        !d.comboProfile&&!d.comboFinisher&&!d.comboGain&&!d.meleeSpecialProfile&&!d.stormstrikeProfile&&
        !d.weaponDamage&&!d.weaponStrike&&!d.nextSwing&&!d.weaponTriggerMain&&!d.weaponTriggerOff&&
        !d.rangedAutoProfile&&!d.areaRadius&&!d.areaKind&&!d.groundAura&&d.chainTargets==1&&
        !d.chainFromCaster&&!d.rangedChain&&!d.scriptDamageSpell&&!d.scriptHealSpell&&!d.scriptMeleeSpell&&
        !d.dualDamageSpell&&!d.dualHealSpell&&!d.triggerDebuffSpell&&!d.castTriggeredSpell&&!d.linkedCastSpell&&
        !d.directLeechPermille&&!d.afterHitDamageSpell&&!d.afterHitRunicPower&&
        !d.chargeTarget&&!d.removeTargetMechanicMask&&!d.formId&&!d.mountDisplayId&&!d.casterTeleport&&
        !d.summonPetEntry&&!d.totemSlot&&!d.areaAuraProfile&&!d.resurrectHealth&&!d.talentSpecSelect&&
        localSpellScript(d)==LocalSpellScript::None;
}
/// P4 a MAGIC class direct hit at a character with a missile's travel time (SpellInfo::Speed: Frostbolt, Fireball, Shadow Bolt)
/// and / or the auras of the same cast that land with it (Spell::DoSpellHitOnUnit after the damage): Frostbolt's / Frost Shock's
/// MOD_DECREASE_SPEED, Fireball's / Frostfire Bolt's PERIODIC_DAMAGE, the stat auras of humanDebuffFields. The hit result is
/// rolled once at the cast (Spell::AddUnitTarget) and the damage computed at the launch (HandleLaunchPhase); for a missile the
/// target's effects wait the travel time (TargetInfo::timeDelay: the distance - 5 yd at least - over the speed) and land if the
/// character still lives in the caster's world (humanMissiles).
bool humanMagicRiderProfile(const LocalSpellDefinition& d) const {
    if(!d.damage||!std::isfinite(d.sourceProjectileSpeed)||d.sourceProjectileSpeed<0.f)return false;
    const bool periodic=localHasPeriodicDamage(d),stats=localHasCharacterDebuff(d);
    if(!(d.sourceProjectileSpeed>0.f||d.snarePercent||periodic||stats||d.controlProfile||d.directLeechPermille))return false; // the plain direct hit: humanDirectSpellProfile
    if((stats&&!humanDebuffFields(d))||d.debuffRangedAttackerAp||d.snarePercent>99)return false;
    // P4 a control beside the damage (Death Coil's MOD_FEAR of mechanic horror) and a HEALTH_LEECH (Death Coil: humanDirectLeech).
    if(d.controlProfile&&!(d.controlProfile==1||d.controlProfile==2||d.controlProfile==4||d.controlProfile==5||d.controlProfile==6))return false;
    if(d.directLeechPermille>100000||(d.controlProfile&&periodic))return false;
    if((d.snarePercent||stats||periodic||d.controlProfile)&&(!d.durationMs||d.durationMs>600000||d.indefiniteDuration||d.controlRemovalSpell||d.npcRemovalSpellId))return false;
    if(periodic&&(!d.periodicIntervalMs||d.periodicIntervalMs>d.durationMs||d.sourceExtraInitialPeriod||d.sourceLimitN||(d.schoolMask&1u)||
       d.leechPermille||d.seedBuffer||d.seedExplosionSpell||d.periodicCastSpell||d.periodicDispelSpell||d.npcPeriodicPct||d.npcPeriodicLeech||
       d.npcPeriodicManaLeech||d.npcPeriodicTriggerSpellId||d.npcRemovedAtFullHealth))return false;
    auto shape=d;shape.sourceProjectileSpeed=0.f;shape.snarePercent=0;humanClearDebuffFields(shape);
    shape.periodicDamage=shape.periodicDamageMax=shape.periodicIntervalMs=0;shape.periodicDamagePerLevel=0;
    shape.controlProfile=0;shape.directLeechPermille=0;
    return humanDirectSpellProfile(shape);
}
/// P4 Spell::DoAllEffectOnTarget's health leech at a character (Death Coil's SPELL_EFFECT_HEALTH_LEECH, the creature path's 4.16):
/// the damage dealt after the absorbs, up to the character's health, x EffectMultipleValue, then the caster's SpellHealingBonusDone
/// and its healing taken; Unit::HealBySpell.
void humanDirectLeech(LocalRealmPlayer& source,const LocalSpellDefinition& d,uint32_t dealt,const std::vector<LocalRealmPlayer*>& players) {
    if(!d.directLeechPermille||!dealt||source.dead||!source.health)return;
    const auto& c=*content;
    const uint32_t heal=localPlayerHealingTaken(source,c,localSpellAmountWithBonus(source,c,d,uint32_t(uint64_t(dealt)*d.directLeechPermille/1000),false,true),d,false);
    const auto before=source.health;
    source.health=uint32_t(std::min(uint64_t(source.maxHealth),uint64_t(source.health)+healAbsorb(source,heal)));
    if(heal)emitCombatEvent({0,source.guid,source.guid,d.id,source.mapId,source.instanceId,heal,source.health-before,0,
        LocalCombatEventKind::DirectHeal,false,0,LocalMeleeOutcome::Hit},players);
}
bool humanMissileProfile(const LocalSpellDefinition& d) const {return humanMagicRiderProfile(d);}
/// P4 a channel whose aura is the channel's PERIODIC_DAMAGE at the character: Drain Life's leech (1), Drain Soul (8).
static bool humanChannelPeriodic(const LocalSpellDefinition& d) {return d.channelProfile==1||d.channelProfile==8;}
/// P4 a MAGIC class damage chain from its target (Chain Lightning's ChainTarget 3, a glyph's SPELLMOD_JUMP_TARGETS more) at a
/// character, or reaching characters from a creature: Spell::SearchChainTargets' bouncing chain (isBouncingFar for the MAGIC class)
/// among creatures and characters, each jump its own SpellHitResult (the reflection included) and the DamageMultiplier per jump.
bool humanMagicChain(const LocalSpellDefinition& d) const {
    if(d.chainTargets<2||d.chainTargets>3||d.heal||!d.damage||d.chainFromCaster||d.rangedChain||d.revengeChain||!std::isfinite(d.chainRadius)||
       d.chainRadius<=0||d.chainRadius>12.5f||!d.chainMultiplierPermille||d.chainMultiplierPermille>1000)return false;
    auto shape=d;shape.chainTargets=1;
    return humanDirectSpellProfile(shape);
}
/// P4 a channel at a character (3.53's shapes 2 and 3: Arcane Missiles' PERIODIC_TRIGGER_SPELL, Mind Flay's
/// PERIODIC_TRIGGER_SPELL_WITH_VALUE beside its MOD_DECREASE_SPEED): the channel holds the character (alive, in the caster's world,
/// in range, still attackable: Spell::UpdateChanneledTargetList) and every amplitude its child - a plain magic hit - is cast
/// triggered at it (castHumanChannelChild); the snare lands with the parent's hit and leaves with the channel.
bool humanChannelProfile(const LocalSpellDefinition& d) const {
    // P4 shape 1: Drain Life's PERIODIC_LEECH at the character (applyHumanPeriodic; humanPeriodicTick heals the caster).
    if(d.channelProfile==1) {
        if(!d.leechPermille||!localHasPeriodicDamage(d))return false;
        auto shape=d;shape.channelProfile=0;shape.leechPermille=0;
        return humanPeriodicSpellProfile(shape);
    }
    // P4 shape 8: Drain Soul's PERIODIC_DAMAGE at the character (applyHumanPeriodic; spell_warl_drain_soul's tick shard and the
    // CHANNEL_DEATH_ITEM of a death while channelled: humanPeriodicTick, killPlayerByScript; the x4 under 25 % health of
    // Unit::SpellDamageBonusDone at CalculateAmount: fillHumanPeriodic).
    if(d.channelProfile==8) {
        if(d.leechPermille||!localHasPeriodicDamage(d)||!d.deathItem||d.spellFamily!=5)return false;
        auto shape=d;shape.channelProfile=0;shape.deathItem=0;shape.deathItemCount=0;shape.id=shape.firstRankSpell=0;
        return humanPeriodicSpellProfile(shape);
    }
    // P4 shape 6: Mind Sear's PERIODIC_TRIGGER_SPELL on the character, its child 49821 around it, never on it (castHumanAreaChild).
    if(d.channelProfile==6) {
        const auto* child=d.channelTriggerSpell?content->spell(d.channelTriggerSpell):nullptr;
        if(!child||!child->triggeredOnly||!child->unsupportedReason.empty()||!child->damage||child->sourceDamageClass!=1||child->areaKind!=1||
           !(child->areaRadius>0.f)||child->areaRadius>30.f||localHasPeriodicDamage(*child)||child->controlProfile||child->snarePercent||
           localHasCharacterDebuff(*child)||!d.channelIntervalMs||!d.durationMs||d.durationMs>600000||d.indefiniteDuration||d.damage||
           localHasPeriodicDamage(d)||d.controlProfile||d.snarePercent||localHasCharacterDebuff(d)||d.sourceDamageClass!=1||!d.clientSpell||
           d.passive||d.npcOnly||!d.unsupportedReason.empty()||localSpellScript(d)!=LocalSpellScript::None)return false;
        return true;
    }
    if((d.channelProfile!=2&&d.channelProfile!=3)||!d.channelTriggerSpell||!d.channelIntervalMs||!d.clientSpell||d.passive||d.npcOnly||
       d.sourceNotOnPlayer||!d.unsupportedReason.empty()||d.sourceDamageClass>1||!d.schoolMask||(d.schoolMask&~127u)||d.damage||
       localHasPeriodicDamage(d)||d.controlProfile||localHasCharacterDebuff(d)||d.areaKind||d.areaRadius||d.chainTargets!=1||d.groundAura||
       d.triggerDebuffSpell||d.castTriggeredSpell||d.linkedCastSpell||d.dispelProfile||d.manaLeechPct||d.powerBurnPct||d.snarePercent>99||
       !d.durationMs||d.durationMs>600000||d.indefiniteDuration||localSpellScript(d)!=LocalSpellScript::None)return false;
    const auto* child=content->spell(d.channelTriggerSpell);
    if(!child||!child->triggeredOnly)return false;
    auto shape=*child;shape.sourceProjectileSpeed=0.f;shape.triggeredOnly=false;
    if(d.channelProfile==3)shape.damage=std::max<uint32_t>(shape.damage,1); // Mind Flay's child: the aura's amount is its base points
    return humanDirectSpellProfile(shape);
}
/// HandlePeriodicTriggerSpell(WithValue)AuraTick at the character: the child's own immunity, MagicSpellHitResult (its reflection),
/// CalcValue (`value` its base points for Mind Flay), SpellDamageBonusDone and its critical (damageHumanSpell).
void castHumanChannelChild(LocalRealmPlayer& p,LocalRealmPlayer& target,const LocalSpellDefinition& child,uint32_t value,bool withValue,
                           const std::vector<LocalRealmPlayer*>& players) {
    if(target.dead||!target.health)return;
    const auto outcome=humanSpellHitOutcome(p,target,child);
    uint32_t amount=0;
    if(!localOutcomeNullifiesDamage(outcome)||outcome==LocalMeleeOutcome::Reflect) {
        const uint32_t base=localSpellEffectAmountAfterTalents(p,*content,child,withValue?value:spellAmount(p,child,false),false);
        amount=localSpellAmountAfterTalents(p,*content,child,localSpellAmountWithBonus(p,*content,child,base,false,false,0,0),false);
    }
    damageHumanSpell(p,target,child,amount,outcome,players,-1.f,2);
}
/// P4 a triggered area child around a point (Mind Sear's 49821 around its channel target; Seed of Corruption's detonation around
/// the holder): Spell::SelectImplicitAreaTargets' characters - WorldObjectSpellAreaTargetCheck's IsValidAttackTarget (humanCanAttack;
/// an area needs no detection), the exact 3D distance within the radius and the character's combat reach, the line of sight from
/// the centre and `except` (the channel target Mind Sear's FilterTargets leaves out) - each its own MagicSpellHitResult (the
/// reflection) and EffectSchoolDMG through CalculateAOEDamageReduction (damageHumanSpell's area mode). `value` a custom base point.
void castHumanAreaChild(LocalRealmPlayer& p,const LocalSpellDefinition& child,float x,float y,float z,uint64_t except,
                        const std::vector<LocalRealmPlayer*>& players,uint32_t value=0) {
    if(p.dead||!(child.areaRadius>0.f)||(!child.damage&&!value))return;
    std::vector<LocalRealmPlayer*> hit;
    const float range=child.areaRadius+kLocalDefaultCombatReach;
    for(auto* o:players) {
        if(!o||o==&p||o->guid==except||o->dead||!o->health||o->mapId!=p.mapId||o->instanceId!=p.instanceId||!humanCanAttack(p,*o,2))continue;
        const auto dist=distance2(x,y,z,o->x,o->y,o->z);
        if(!std::isfinite(dist)||dist>range*range)continue;
        if(!child.sourceIgnoreLineOfSight&&!localLineOfSightReadyPlayers(&collision,p.mapId,x,y,z,o->x,o->y,o->z))continue;
        hit.push_back(o);
    }
    std::sort(hit.begin(),hit.end(),[](const auto* a,const auto* b){return a->guid<b->guid;});
    for(auto* o:hit) {
        if(o->dead||p.dead)continue;
        const auto outcome=humanSpellHitOutcome(p,*o,child);
        uint32_t amount=0;
        if(!localOutcomeNullifiesDamage(outcome)||outcome==LocalMeleeOutcome::Reflect) {
            const uint32_t base=localSpellEffectAmountAfterTalents(p,*content,child,value?value:spellAmount(p,child,false),false);
            amount=localSpellAmountAfterTalents(p,*content,child,localSpellAmountWithBonus(p,*content,child,base,false,false,0,0),false);
        }
        damageHumanSpell(p,*o,child,amount,outcome,players,-1.f,1);
    }
}
/// The auras of a landed magic hit at the character (or at its caster after a reflection: applyHumanControl / applyHumanPeriodic
/// redirect a Reflect outcome).
/// P4 spell_warl_haunt (48181 ..) `dealt`: AfterHit sets the aura's EFFECT_1 DUMMY to hauntHealPct of the hit's damage - the amount
/// spell_warl_haunt_aura's HandleRemove has the holder heal the warlock with (48210, npcAuraRemoved); a refresh's REAPPLY removal
/// hands the old amount over first.
void landHumanMagicRiders(LocalRealmPlayer& source,LocalRealmPlayer& target,const LocalSpellDefinition& d,uint32_t duration,
                          LocalMeleeOutcome outcome,const std::vector<LocalRealmPlayer*>& players,uint32_t dealt=0) {
    if(localOutcomeNullifiesDamage(outcome)&&outcome!=LocalMeleeOutcome::Reflect)return;
    auto* holder=outcome==LocalMeleeOutcome::Reflect?&source:&target;
    if(holder->dead||!holder->health||!duration||duration>600000)return;
    if(d.hauntHealPct)for(auto& a:npcPeriodic)if(a.remaining&&a.target==holder->guid&&a.caster==source.guid&&a.spell==d.id&&a.removalHeal)
        {queueRemovalHeal(a.caster,a.removalHeal);a.removalHeal=0;}
    if((d.snarePercent||d.controlProfile||localHasCharacterDebuff(d))&&humanControlRoom(source,*holder,d))applyHumanControl(source,target,d,duration,outcome,players); // P4 Death Coil's horror
    if(d.hauntHealPct)for(auto& a:npcPeriodic)if(a.remaining&&a.target==holder->guid&&a.caster==source.guid&&a.spell==d.id)
        a.removalHeal=uint32_t(uint64_t(dealt)*d.hauntHealPct/100);
    if(localHasPeriodicDamage(d)&&!holder->dead&&humanPeriodicRoom(source,*holder,d))applyHumanPeriodic(source,target,d,duration,outcome,players);
}
struct HumanMissile{uint64_t source=0,target=0;uint32_t spell=0,raw=0,remainingMs=0,duration=0,mapId=0,instanceId=0;LocalMeleeOutcome outcome=LocalMeleeOutcome::Hit;};
std::vector<HumanMissile> humanMissiles;
/// Spell::AddUnitTarget's timeDelay for a missile at the character.
static uint32_t humanMissileDelay(const LocalRealmPlayer& source,const LocalRealmPlayer& target,const LocalSpellDefinition& d) {
    const float dist=std::max(5.f,std::sqrt(distance2(source.x,source.y,source.z,target.x,target.y,target.z)));
    return d.sourceProjectileSpeed>0.f?uint32_t(std::floor(dist/d.sourceProjectileSpeed*1000.f)):0u;
}
/// The direct hit of a rider / missile profile at the character: at once, or queued for the missile's travel time.
uint32_t hitHumanMagic(LocalRealmPlayer& source,LocalRealmPlayer& target,const LocalSpellDefinition& d,uint32_t raw,LocalMeleeOutcome outcome,
                       uint32_t duration,const std::vector<LocalRealmPlayer*>& players) {
    const bool flies=d.sourceProjectileSpeed>0.f&&(!localOutcomeNullifiesDamage(outcome)||outcome==LocalMeleeOutcome::Reflect);
    if(flies&&humanMissiles.size()<MaxNpcs*4) {
        humanMissiles.push_back({source.guid,target.guid,d.id,raw,std::max(1u,humanMissileDelay(source,target,d)),duration,target.mapId,target.instanceId,outcome});
        return 0;
    }
    if(flies)return 0;
    const auto dealt=damageHumanSpell(source,target,d,raw,outcome,players);
    if(outcome!=LocalMeleeOutcome::Reflect)humanDirectLeech(source,d,dealt,players); // P4 Death Coil
    landHumanMagicRiders(source,target,d,duration,outcome,players,dealt);
    return dealt;
}
bool tickHumanMissiles(uint32_t elapsedMs,const std::vector<LocalRealmPlayer*>& players) {
    bool changed=false;
    for(size_t i=0;i<humanMissiles.size();) {
        auto& m=humanMissiles[i];
        if(m.remainingMs>elapsedMs){m.remainingMs-=elapsedMs;++i;continue;}
        const auto hit=m;humanMissiles.erase(humanMissiles.begin()+long(i));changed=true;
        auto* source=player(hit.source,players);auto* target=player(hit.target,players);const auto* d=content?content->spell(hit.spell):nullptr;
        if(!source||!target||!d||target->dead||!target->health||target->mapId!=hit.mapId||target->instanceId!=hit.instanceId||source->mapId!=hit.mapId||
           source->instanceId!=hit.instanceId)continue;
        const auto dealt=d->damage?damageHumanSpell(*source,*target,*d,hit.raw,hit.outcome,players):0; // P4 Seed of Corruption: its aura alone
        if(hit.outcome!=LocalMeleeOutcome::Reflect)humanDirectLeech(*source,*d,dealt,players); // P4 Death Coil's missile
        landHumanMagicRiders(*source,*target,*d,hit.duration,hit.outcome,players,dealt);
        LOG_INFO("[LOCAL_PVP_MISSILE] impact source=",hit.source," target=",hit.target," spell=",hit.spell);
    }
    return changed;
}
bool humanDirectSpellTargetReady(const LocalRealmPlayer& source,const LocalRealmPlayer& target,
                                 const LocalSpellDefinition& d,bool strictRange) const {
    const auto* form=localActiveForm(target);
    if(!humanCanAttack(source,target,2)||!localSpellCreatureTypeAllowed(d,localFormCreatureType(form?form->form:0),true)||
       !localSpellTargetInRange(source,*content,d,target.mapId,target.instanceId,target.x,target.y,target.z,
                               kLocalDefaultCombatReach,strictRange))return false;
    // TargetAuraState: HEALTHLESS_20_PERCENT, P4 DEADLY_POISON (Envenom: a Deadly Poison on the character).
    if(d.targetAuraState&&!(d.targetAuraState==2&&target.health<uint32_t(float(target.maxHealth)*20.f/100.f))&&!(d.targetAuraState==16&&humanDeadlyPoisoned(target)))return false;
    if(!humanAttackTargetVisible(source,target,d.areaKind||d.areaRadius))return false; // P4 a stealthed character it cannot detect
    if(d.sourceOnlyPeacefulTargets&&combatActive(target))return false;
    if(d.excludeNpcAuraSpell&&std::any_of(target.statAuras.begin(),target.statAuras.end(),[&](const auto& aura){
        return aura.spellId==d.excludeNpcAuraSpell&&aura.remainingMs&&aura.mapId==target.mapId&&aura.instanceId==target.instanceId;}))return false;
    if(localSpellRequiresFacing(d)&&!localSpellFacingReady(source.x,source.y,source.orientation,target.x,target.y,target.z,
                                                       source.z,kLocalWorldObjectSize))return false;
    if(localWardIncomingReflectChanceBasisPoints(target,*content,d,source.guid)&&!humanResilienceBonus(source,2))return false;
    return d.sourceIgnoreLineOfSight||localLineOfSightReadyPlayers(&collision,source.mapId,source.x,source.y,source.z,
                                                                  target.x,target.y,target.z);
}
bool humanSpellImmune(const LocalRealmPlayer& target,const LocalSpellDefinition& d) const {
    return (!d.sourceNoImmunities&&!d.sourceNoSchoolImmunities&&playerImmuneToSchool(target,d.schoolMask))||
        localPlayerImmuneToSpell(playerMechanicImmunity(target),d);
}
LocalMeleeOutcome humanMagicHit(const LocalRealmPlayer& source,const LocalRealmPlayer& target,const LocalSpellDefinition& d) {
    if(humanSpellImmune(target,d))return LocalMeleeOutcome::Immune;
    // The returning instant spell uses the original caster as both source and
    // victim: SpellHitResult's self branch cannot introduce a second miss roll.
    if(source.guid==target.guid)return LocalMeleeOutcome::Hit;
    LocalHumanMagicHitModifiers modifiers;
    modifiers.castHitPercent=localTalentCastModifier(source,*content,d,16,false);
    modifiers.victimHitPercent=localPlayerAttackerSpellHit(target,*content,d.schoolMask);
    modifiers.casterHitPercent=localSpellHitRatingPercent(source,*content)+float(npcViewSpellHitPercent(source));
    modifiers.deflectPercent=localMeleeStats(target,*content).deflect;
    modifiers.victimStunned=(localPlayerControl(target,*content)&1u)!=0;
    if(!(d.schoolMask&3u)&&localBinaryResistApplies(d.schoolMask,true,d.sourceNoCastLog,d.sourceBinary))
        modifiers.binaryAverage=localAverageResist(localResistanceAfterPenetration(source,localResistanceForMask(localPlayerResistances(target,*content),d.schoolMask),d.schoolMask,content.get()), // 4.159
                                                   source.level,target.level,true);
    return localHumanMagicHitOutcome(source,target,d,meleeRoll()+1,modifiers);
}
LocalMeleeOutcome humanSpellHitOutcome(const LocalRealmPlayer& source,const LocalRealmPlayer& target,const LocalSpellDefinition& d) {
    // Source SpellHitResult: immunity, reflection, then damage-class hit.
    if(humanSpellImmune(target,d))return LocalMeleeOutcome::Immune;
    const auto chance=localWardIncomingReflectChanceBasisPoints(target,*content,d,source.guid);
    if(chance&&meleeRoll()<chance)return LocalMeleeOutcome::Reflect;
    return humanMagicHit(source,target,d);
}
bool lastHumanSpellCritical=false;
uint32_t lastHumanSpellBeforeAbsorb=0; // P4 damageHumanMeleeSpell's dealt damage before the absorbs (PROC_FLAG_TAKEN_DAMAGE)
/// P4 `wandCrit` (0 or more): a wand's Shoot 5019 at a character (tickHumanAutoShot) - the MAGIC class autorepeat shot of the ranged
/// slot (RANGED_ATTACK), its critical chance the shot's own (the weapon school's spell critical; SpellTakenCritChance below), the
/// magic critical's +50 %.
uint32_t damageHumanSpell(LocalRealmPlayer& source,LocalRealmPlayer& explicitTarget,const LocalSpellDefinition& d,
                         uint32_t raw,LocalMeleeOutcome outcome,const std::vector<LocalRealmPlayer*>& players,float wandCrit=-1.f,uint8_t areaMode=0) {
    const bool area=areaMode==1; // P4 1: an area's unit (CalculateAOEDamageReduction); 2: a ground aura's triggered hit the caller admitted
    lastHumanSpellCritical=false;
    const bool wand=wandCrit>=0.f;
    // P4 Icy Touch too; P4 a missile / rider profile (humanMagicRiderProfile), an area's target (humanAreaProfile, `area`).
    if(!(wand||areaMode||humanDirectSpellProfile(d)||humanDirectTriggerProfile(d)||humanMagicRiderProfile(d)||humanMagicChain(d))||!humanCanAttack(source,explicitTarget,2))return 0;
    LocalRealmPlayer* target=&explicitTarget;uint64_t reflector=0;
    if(outcome==LocalMeleeOutcome::Reflect) {
        LocalCombatEvent reflect{0,source.guid,explicitTarget.guid,d.id,source.mapId,source.instanceId,1,0,0,LocalCombatEventKind::SpellHit};
        reflect.outcome=LocalMeleeOutcome::Reflect;reflect.attackType=LocalCombatAttackType::Magic;
        reflect.spellTypeMask=4;reflect.reflectionOnly=true;reflect.reflectionSource=explicitTarget.guid;
        emitCombatEvent(reflect,players);
        reflector=explicitTarget.guid;target=&source; // Original caster's stats, not reflector's.
        if(!humanResilienceBonus(source,2))return 0;
        outcome=humanMagicHit(source,source,d); // No second reflection and no arbitrary self-target admission.
    }
    const auto resilience=humanResilienceBonus(*target,2);if(!resilience)return 0;
    const auto& c=*content;
    const bool landed=!localOutcomeNullifiesDamage(outcome);
    uint32_t attempted=0,resisted=0,absorbed=0,damage=0;
    if(landed) {
        uint32_t raw2=std::min(raw,1000000u);
        // P4 Spell::DoAllEffectOnLaunchTarget: an area effect's damage at each unit times its CalculateAOEDamageReduction
        // (MOD_AOE_DAMAGE_AVOIDANCE of the spell's schools).
        if(area)if(const float factor=playerAoeAvoidanceFactor(*target);factor!=1.f)raw2=uint32_t(std::max(0.f,float(raw2)*factor));
        uint32_t amount=localFormDamage(*target,humanFromCasterTaken(*target,source.guid,d,playerSpellDamageTaken(*target,raw2,d.schoolMask,&d,false,false)),true); // P4 Haunt
        if((d.schoolMask&1u)&&!d.directIgnoresArmor) {
            const auto armor=localArmorAfterPenetration(localMeleeArmor(*target,c),target->level,float(localFormArmorPenetrationPct(source,c))+localArmorPenetrationRatingPct(source,c)); // 4.211 CR_ARMOR_PENETRATION
            amount=localArmorReducedDamage(amount,armor,source.level);
        }
        if(wand||localDirectMagicCritEligible(d)) {
            const float chance=(wand?wandCrit:localSpellCritChance(source,c,d))-localIncomingCritReductionPct(*target,c)-*resilience;
            lastHumanSpellCritical=std::isfinite(chance)&&chance>0&&meleeRoll()<std::clamp(chance,0.f,100.f)*100;
        }
        attempted=lastHumanSpellCritical?localMagicCriticalAmount(amount):amount;
        const auto reduced=localHumanResilienceDamage(attempted,*resilience,lastHumanSpellCritical);
        resisted=playerPartialResist(*target,source.level,reduced,d.schoolMask,&d);
        damage=absorbPlayerDamage(*target,reduced-resisted,d.schoolMask);absorbed=reduced-resisted-damage;
        npcBreakControlsOnDamage(*target,&d,damage);stats(*target,c,false);
    }
    duelLethal(source.guid,*target,damage); // 4.850
    const auto effective=std::min(damage,target->health);
    if(damage&&damage>=target->health) {
        emitCombatEvent(localKillProcEvent(source.guid,target->guid,target->mapId,target->instanceId,true,
                         source.level,target->level>localProcGrayLevel(source.level)),players);
        killPlayerByScript(*target,players,source.guid,damage);humanCombatUntil.erase(target->guid);
    } else if(landed) {
        target->health-=damage;humanTakeDirectHit(*target,damage,&d,absorbed>0); // 4.1488 the spell's own pushback attributes
        recordPvpDamage(source.guid,*target,damage);
        if(damage+absorbed)localRewardRage(*target,damage+absorbed,0,false);
    }
    LocalCombatEvent event{0,source.guid,target->guid,d.id,target->mapId,target->instanceId,attempted,effective,absorbed,
                          LocalCombatEventKind::SpellDamage,target->dead};
    event.outcome=lastHumanSpellCritical?LocalMeleeOutcome::Critical:outcome;
    event.attackType=wand?LocalCombatAttackType::Ranged:LocalCombatAttackType::Magic;event.spellTypeMask=1;event.schoolMask=d.schoolMask;
    event.resisted=resisted;event.reflectionSource=reflector;
    emitCombatEvent(event,players);
    if(landed)humanTakenHitProcs(source,*target,wand?0x80u:humanTakenFlagOf(d),d.schoolMask,damage,players); // P4
    return effective;
}
// a creature's spell reflection (SPELL_AURA_REFLECT_SPELLS 28 / REFLECT_SPELLS_SCHOOL 74). Unit::SpellHitResult, after
// the immunity and the evade: a spell Spell's m_canReflect allows (MAGIC class, not IS_ABILITY / NO_REFLECTION /
// NO_IMMUNITIES / passive, not positive - sourceCantReflect) is reflected with the sum of REFLECT_SPELLS and the matching
// REFLECT_SPELLS_SCHOOL amounts. Deviation: only a direct magic profile (humanDirectSpellProfile - the one the realm can
// land on a character) is re-aimed at its caster; any other reflectable spell is not reflected and lands on the creature.
// The reflecting aura's charges are not consumed (ReflectEvent's PROC_EX_REFLECT proc).
bool npcReflectsSpell(const LocalRealmNpc& n,const LocalSpellDefinition& d) {
    if(n.dead||d.sourceCantReflect||!humanDirectSpellProfile(d)||npcEvadingAttacks(n))return false;
    int32_t chance=0;
    for(const auto& b:n.npcBuffs)if((b.remainingMs||b.indefinite)&&b.reflectPct>0&&(b.reflectSchool&d.schoolMask))chance+=b.reflectPct;
    return chance>0&&meleeRoll()<uint32_t(std::min(chance,100))*100u; // roll_chance_i
}
// The reflected spell at its caster: Spell::DoAllEffectOnTarget with the reflect result rolled caster on caster
// (SpellHitResult's self branch: SPELL_MISS_NONE), so the caster's own bonuses, its crit, its partial resist and
// absorbs. Deviation: `raw` carries the bonuses computed for the creature target (creature-type modifiers), and the
// caster's resilience is not applied.
uint32_t damageReflectedSpell(LocalRealmPlayer& caster,const LocalRealmNpc& reflector,const LocalSpellDefinition& d,uint32_t raw,
                              const std::vector<LocalRealmPlayer*>& players) {
    LocalCombatEvent reflect{0,caster.guid,reflector.guid,d.id,caster.mapId,caster.instanceId,1,0,0,LocalCombatEventKind::SpellHit};
    reflect.outcome=LocalMeleeOutcome::Reflect;reflect.attackType=LocalCombatAttackType::Magic;
    reflect.spellTypeMask=4;reflect.reflectionOnly=true;reflect.reflectionSource=reflector.guid;
    emitCombatEvent(reflect,players);
    if(caster.dead||!content)return 0;
    const auto& c=*content;
    const uint32_t amount=localFormDamage(caster,playerSpellDamageTaken(caster,std::min(raw,1000000u),d.schoolMask,&d,false,false),true);
    bool critical=false;
    if(localDirectMagicCritEligible(d)) {
        const float chance=localSpellCritChance(caster,c,d)-localIncomingCritReductionPct(caster,c);
        critical=std::isfinite(chance)&&chance>0&&meleeRoll()<std::clamp(chance,0.f,100.f)*100;
    }
    const uint32_t attempted=critical?localMagicCriticalAmount(amount):amount;
    const uint32_t resisted=playerPartialResist(caster,caster.level,attempted,d.schoolMask,&d);
    const uint32_t damage=absorbPlayerDamage(caster,attempted-resisted,d.schoolMask);const uint32_t absorbed=attempted-resisted-damage;
    npcBreakControlsOnDamage(caster,&d,damage);stats(caster,c,false);
    const auto effective=std::min(damage,caster.health);
    if(damage&&damage>=caster.health)killPlayerByScript(caster,players,caster.guid,damage);
    else {
        caster.health-=damage;humanTakeDirectHit(caster,damage,&d,absorbed>0);
        if(damage+absorbed)localRewardRage(caster,damage+absorbed,0,false);
    }
    LocalCombatEvent event{0,caster.guid,caster.guid,d.id,caster.mapId,caster.instanceId,attempted,effective,absorbed,
                          LocalCombatEventKind::SpellDamage,caster.dead};
    event.outcome=critical?LocalMeleeOutcome::Critical:LocalMeleeOutcome::Hit;
    event.attackType=LocalCombatAttackType::Magic;event.spellTypeMask=1;event.schoolMask=d.schoolMask;
    event.resisted=resisted;event.reflectionSource=reflector.guid;
    emitCombatEvent(event,players);
    LOG_INFO("[LOCAL_REFLECT] npc=",reflector.guid," entry=",reflector.entry," spell=",d.id," caster=",caster.guid," damage=",effective);
    return effective;
}
