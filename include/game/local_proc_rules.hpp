#pragma once
#include "game/local_gameplay.hpp"
#include "game/local_preparation_reagents.hpp"
#include "game/local_school_power_cost.hpp"
#include "game/local_proc_event_metadata.hpp"
#include "game/local_proc_attributes.hpp"
#include "game/local_ignite.hpp"
#include <algorithm>
#include <cmath>

namespace wowee::game {
inline bool validLocalProcFilters(const LocalProcDefinition& p) {
    // Only actual local event producers are admitted. Kill/killed/death are
    // distinct lifecycle events; unimplemented trap activation stays rejected.
    constexpr uint32_t supportedFlags=0x1dfffffu;
    return validLocalProcAttributes(p) && !(p.flags&~supportedFlags) && p.triggerSchoolMask<=127 && p.triggerSpellFamily<=1000 &&
        (!(p.triggerSpellFamilyFlags[0]|p.triggerSpellFamilyFlags[1]|p.triggerSpellFamilyFlags[2])||p.triggerSpellFamily) &&
        !(p.hitMask&~LocalProcSupportedHits) && !(p.phaseMask&~7u) &&
        !(p.spellTypeMask&~7u) &&
        std::isfinite(p.ppm) && p.ppm>=0 && p.ppm<=100 && p.chance<=100;
}
inline uint32_t localProcEventFlags(const LocalCombatEvent& event,uint64_t ownerGuid) {
    if(!ownerGuid || (ownerGuid!=event.source&&ownerGuid!=event.target))return 0;
    if(event.kind==LocalCombatEventKind::ProcMana||event.kind==LocalCombatEventKind::ProcPower||event.kind==LocalCombatEventKind::ProcCombo||event.kind==LocalCombatEventKind::ProcAura)return 0; // Resource/aura observations are not damage/heal events.
    if(event.kind==LocalCombatEventKind::Kill)return (ownerGuid==event.source?0x2u:0u)|(ownerGuid==event.target?0x1u:0u);
    if(event.kind==LocalCombatEventKind::Death)return ownerGuid==event.source?0x1000000u:0u;
    if(event.reflectionOnly)return ownerGuid==event.target?0x20000u:0u;
    uint32_t done=0,taken=0;
    const bool periodic=event.kind==LocalCombatEventKind::PeriodicDamage||event.kind==LocalCombatEventKind::PeriodicHeal;
    const bool positive=event.kind==LocalCombatEventKind::DirectHeal||event.kind==LocalCombatEventKind::PeriodicHeal||
        event.kind==LocalCombatEventKind::ProcHeal||((event.kind==LocalCombatEventKind::SpellCast||event.kind==LocalCombatEventKind::SpellHit||event.kind==LocalCombatEventKind::SpellFinish)&&event.positiveSpell);
    const bool swing=event.kind==LocalCombatEventKind::PlayerMelee||event.kind==LocalCombatEventKind::NpcMelee||
        event.kind==LocalCombatEventKind::PetMelee||event.kind==LocalCombatEventKind::PlayerRanged||event.sourceRangedAuto;
    const auto type=event.attackType==LocalCombatAttackType::Unspecified?
        (event.kind==LocalCombatEventKind::PlayerRanged?LocalCombatAttackType::Ranged:swing?LocalCombatAttackType::Melee:LocalCombatAttackType::Magic):event.attackType;
    if(periodic){done=0x40000;taken=0x80000;}
    else if(type==LocalCombatAttackType::Melee){done=swing?0x4:0x10;taken=swing?0x8:0x20;}
    else if(type==LocalCombatAttackType::Ranged){done=swing?0x40:0x100;taken=swing?0x80:0x200;}
    else if(type==LocalCombatAttackType::None){done=positive?0x400:0x1000;taken=positive?0x800:0x2000;}
    else if(type==LocalCombatAttackType::Magic){done=positive?0x4000:0x10000;taken=positive?0x8000:0x20000;}
    uint32_t flags=ownerGuid==event.source?done:0;
    if(ownerGuid==event.source&&type==LocalCombatAttackType::Melee&&!periodic&&!positive&&event.kind!=LocalCombatEventKind::SpellCast&&event.kind!=LocalCombatEventKind::SpellFinish)
        flags|=event.offHand?0x800000:0x400000;
    // Cast completion is a source event; its recipient has not yet been hit.
    if(ownerGuid==event.target&&event.kind!=LocalCombatEventKind::SpellCast&&event.kind!=LocalCombatEventKind::SpellFinish){
        flags|=taken;
        if(!positive&&event.effective)flags|=0x100000; // Actual damage taken.
    }
    return flags;
}
inline uint32_t localProcEventHitMask(const LocalCombatEvent& event) {
    if(event.reflectionOnly)return LocalProcHitReflect;
    if(event.kind==LocalCombatEventKind::SpellCast)return LocalProcHitNormal;
    if(event.kind==LocalCombatEventKind::SpellFinish)return LocalProcHitNormal|(event.outcome==LocalMeleeOutcome::Critical?LocalProcHitCritical:0u);
    uint32_t mask=(event.absorbed?LocalProcHitAbsorb:0u)|(event.blocked?LocalProcHitBlock:0u);
    if((event.kind==LocalCombatEventKind::PlayerMelee||event.kind==LocalCombatEventKind::NpcMelee||
        event.kind==LocalCombatEventKind::PetMelee||event.kind==LocalCombatEventKind::PlayerRanged)&&
       event.blocked&&event.attempted<=event.blocked&&!event.effective)mask|=LocalProcHitFullBlock;
    switch(event.outcome){
        case LocalMeleeOutcome::Reflect:return LocalProcHitReflect;
        case LocalMeleeOutcome::Miss:return mask|LocalProcHitMiss;
        case LocalMeleeOutcome::Dodge:return mask|LocalProcHitDodge;
        case LocalMeleeOutcome::Parry:return mask|LocalProcHitParry;
        // A non-NONE SpellMissInfo yields only its own bit: DamageInfo never
        // adds NORMAL or CRITICAL on top of an avoidance result.
        case LocalMeleeOutcome::Resist:return mask|LocalProcHitFullResist;
        case LocalMeleeOutcome::Immune:return mask|LocalProcHitImmune;
        case LocalMeleeOutcome::Deflect:return mask|LocalProcHitDeflect;
        case LocalMeleeOutcome::Block:mask|=LocalProcHitBlock;break;
        default:break;
    }
    if(event.kind==LocalCombatEventKind::SpellHit)return mask|LocalProcHitNormal;
    if(event.kind==LocalCombatEventKind::PeriodicDamage&&!event.effective)return mask;
    // A completely absorbed/blocked hit retains its explicit outcome, without
    // pretending health changed. Overheal still records a real attempted heal.
    if(event.effective || event.attempted>uint64_t(event.absorbed)+event.blocked ||
       (event.kind==LocalCombatEventKind::SpellDamage&&event.attackType==LocalCombatAttackType::Melee))
        mask|=event.outcome==LocalMeleeOutcome::Critical?LocalProcHitCritical:LocalProcHitNormal;
    return mask;
}
// P4 DamageInfo's hit mask of a landed hit for the worn items' and buffs' procs (Unit::CalculateMeleeDamage, the SpellNonMeleeDamage
// constructor): PROC_HIT_CRITICAL or PROC_HIT_NORMAL - neither for a swing the absorbs took whole (damageNullified) - | BLOCK for
// a partial block, | ABSORB for an absorb.
inline uint32_t localItemProcHit(bool critical,bool blocked=false,bool absorbed=false,bool nullified=false) {
    return (nullified?0u:critical?uint32_t(LocalProcHitCritical):uint32_t(LocalProcHitNormal))|(blocked?uint32_t(LocalProcHitBlock):0u)|
        (absorbed?uint32_t(LocalProcHitAbsorb):0u);
}
inline bool localProcMatches(const LocalProcDefinition& p,const LocalCombatEvent& event,uint64_t ownerGuid) {
    const uint32_t flags=localProcEventFlags(event,ownerGuid);
    constexpr uint32_t requiredPhaseFlags=0x255550u; // SPELL_PROC_FLAG_MASK & DONE_HIT_PROC_FLAG_MASK
    if(!validLocalProcFilters(p)||!(p.flags&flags))return false;
    // SpellMgr accepts lifecycle flags after XP/cost attributes, before all
    // ordinary hit, school, spell-type and family checks. Runtime applies
    // localProcAttributeEligible with its actual aura application context.
    if(flags&0x1000003u)return true;
    if((flags&requiredPhaseFlags)&&!(p.phaseMask&(event.kind==LocalCombatEventKind::SpellCast?LocalProcPhaseCast:
        event.kind==LocalCombatEventKind::SpellFinish?LocalProcPhaseFinish:LocalProcPhaseHit)))return false;
    constexpr uint32_t takenHitFlags=0x1aaaa8u,doneHitFlags=0xe55554u;
    if((flags&takenHitFlags)||((flags&doneHitFlags)&&(event.kind!=LocalCombatEventKind::SpellCast||p.hitMask))) {
        const uint32_t hitMask=p.hitMask?p.hitMask:LocalProcHitNormal|LocalProcHitCritical|
            ((flags&takenHitFlags)?0u:LocalProcHitAbsorb);
        if(!(hitMask&localProcEventHitMask(event)))return false;
    }
    // SpellMgr filters spell type only for spell/periodic/ranged-auto flags;
    // plain melee auto attacks do not carry a spell-type qualification.
    if(p.spellTypeMask&&(localProcEventFlags(event,ownerGuid)&LocalProcSpellEventFlags)&&
       !(p.spellTypeMask&localProcEventSpellTypeMask(event)))return false;
    const bool triggered=event.procDepth||event.auraSpell||event.kind==LocalCombatEventKind::ProcDamage||
        event.kind==LocalCombatEventKind::ProcMana||event.kind==LocalCombatEventKind::ProcPower||event.kind==LocalCombatEventKind::ProcCombo||event.kind==LocalCombatEventKind::ProcHeal;
    // Aura::GetProcEffectMask exempts all auto attacks, including ranged
    // auto shots, from the generic triggered-spell exclusion.
    const bool autoAttack=(flags&0xccu)!=0;
    if(triggered&&!p.allowTriggered&&!(p.attributesMask&LocalProcTriggeredCanProc)&&!autoAttack&&!event.sourceNotAProc)return false;
    if(p.effect==LocalProcEffect::ConsumeOwnerAuraCharge && p.spellFamily==11 &&
       (event.spell==17364||event.spell==60103||(event.spellFamily==11&&(event.spellFamilyFlags[0]&0x00800000))))return false;
    if(p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==16870&&event.spell&&!event.omenProcEligible)return false;
    if(p.triggerSchoolMask&&!(p.triggerSchoolMask&event.schoolMask))return false;
    if(!(flags&LocalProcSpellEventFlags)||!event.spell)return true;
    if(p.triggerSpellFamily&&p.triggerSpellFamily!=event.spellFamily)return false;
    const auto& mask=p.triggerSpellFamilyFlags;
    return !(mask[0]|mask[1]|mask[2]) || (mask[0]&event.spellFamilyFlags[0]) ||
        (mask[1]&event.spellFamilyFlags[1]) || (mask[2]&event.spellFamilyFlags[2]);
}
inline uint32_t localProcChanceBasisPoints(const LocalProcDefinition& p,const LocalCombatEvent& event) {
    if(!validLocalProcFilters(p))return 0;
    if(!p.ppm)return uint32_t(p.chance)*100;
    const bool swing=event.kind==LocalCombatEventKind::PlayerMelee||event.kind==LocalCombatEventKind::NpcMelee||
        event.kind==LocalCombatEventKind::PetMelee||event.kind==LocalCombatEventKind::PlayerRanged;
    const auto type=event.attackType==LocalCombatAttackType::Unspecified?
        (event.kind==LocalCombatEventKind::PlayerRanged?LocalCombatAttackType::Ranged:swing?LocalCombatAttackType::Melee:LocalCombatAttackType::Magic):event.attackType;
    if(p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==16870&&event.spell&&type==LocalCombatAttackType::Magic&&
       (event.kind==LocalCombatEventKind::SpellDamage||event.kind==LocalCombatEventKind::DirectHeal||event.kind==LocalCombatEventKind::SpellHit)) {
        if(event.sourceRawCastTimeMs>600000)return 0;
        return uint32_t(std::clamp(std::llround(double(p.ppm)*std::max(1500u,event.sourceRawCastTimeMs)/6.0),0LL,10000LL));
    }
    if((type!=LocalCombatAttackType::Melee&&type!=LocalCombatAttackType::Ranged)||
       !event.weaponPeriodMs||event.weaponPeriodMs>60000||
       !(swing||event.kind==LocalCombatEventKind::SpellDamage||event.kind==LocalCombatEventKind::ProcDamage))return 0;
    // PPM * base weapon milliseconds / 60000 is a probability; retain 1/100
    // percent precision and cap the final probability at one.
    return uint32_t(std::clamp(std::llround(double(p.ppm)*event.weaponPeriodMs/6.0),0LL,10000LL));
}
// Aura::CalcProcChance resolves the original aura caster at dispatch time.
// This timing is deliberately separate from the attacker's event metadata.
struct LocalProcCasterTiming {
    bool available=false;
    uint32_t weaponPeriodMs=0;
};
struct LocalProcChanceModifiers {
    float chanceFlat=0,chanceMultiplier=1,ppmFlat=0,ppmMultiplier=1;
};
inline uint32_t localProcChanceBasisPoints(const LocalProcDefinition& p,const LocalCombatEvent& event,
                                          LocalProcCasterTiming caster,LocalProcChanceModifiers modifiers={}) {
    if(!validLocalProcFilters(p))return 0;
    float chance=p.chance;
    if(caster.available) {
        if(!std::isfinite(modifiers.chanceFlat)||!std::isfinite(modifiers.chanceMultiplier)||
           !std::isfinite(modifiers.ppmFlat)||!std::isfinite(modifiers.ppmMultiplier))return 0;
        const bool swing=event.kind==LocalCombatEventKind::PlayerMelee||event.kind==LocalCombatEventKind::NpcMelee||
            event.kind==LocalCombatEventKind::PetMelee||event.kind==LocalCombatEventKind::PlayerRanged;
        const bool damage=swing||event.kind==LocalCombatEventKind::SpellDamage||
            event.kind==LocalCombatEventKind::PeriodicDamage||event.kind==LocalCombatEventKind::ProcDamage;
        const bool heal=event.kind==LocalCombatEventKind::DirectHeal||event.kind==LocalCombatEventKind::PeriodicHeal||event.kind==LocalCombatEventKind::ProcHeal;
        const bool spellHit=event.kind==LocalCombatEventKind::SpellHit;
        if(p.ppm&&(damage||heal||spellHit)) {
            const auto type=event.attackType==LocalCombatAttackType::Unspecified?
                (event.kind==LocalCombatEventKind::PlayerRanged?LocalCombatAttackType::Ranged:swing?LocalCombatAttackType::Melee:LocalCombatAttackType::Magic):event.attackType;
            uint32_t period=0;
            if(swing||type==LocalCombatAttackType::Melee||type==LocalCombatAttackType::Ranged) {
                period=caster.weaponPeriodMs;
                if(!period||period>60000)return 0;
            } else {
                if(event.sourceRawCastTimeMs>600000)return 0;
                period=std::max(1500u,event.sourceRawCastTimeMs);
            }
            const float ppm=p.ppm*modifiers.ppmMultiplier+modifiers.ppmFlat;
            chance=float(period)*ppm/600.0f;
        }
        chance=chance*modifiers.chanceMultiplier+modifiers.chanceFlat;
    }
    return localProcReducedChanceBasisPoints(p,event,chance*100.0);
}
inline bool localRollProcBasisPoints(uint32_t chance,uint64_t& state) {
    if(chance>=10000)return true;
    if(!chance)return false;
    if(!state)state=0x9e3779b97f4a7c15ULL;
    state^=state>>12;state^=state<<25;state^=state>>27;
    return ((state*2685821657736338717ULL)>>32)%10000<chance;
}
inline bool localHasTimedAura(const LocalSpellDefinition& d) {
    return !d.passive&&(localSourcePreparationAura(d) || localSourcePreparationCostAura(d) || d.buffHealth || d.buffArmor || d.buffAbsorb || d.proc.effect!=LocalProcEffect::None ||
        d.buffStats[0] || d.buffStats[1] || d.buffStats[2] || d.buffStats[3] || d.buffStats[4] ||
        d.buffAttackPower || d.buffRangedAttackPower || d.buffRangedHastePct || d.buffDodgePct || d.buffWeaponCritPct || d.buffMeleeHitPct /* 4.1910 */ || d.buffStatPct || d.buffMaxHealth || d.buffResistExclusive || d.manaPer5 || d.buffHealthRegenPer5 || d.foodMaxPct || d.itemPeriodicTriggerSpell ||
        d.periodicHealMaxHealthPct || d.physicalDamageDonePct || d.damageTakenPct || d.arcaneBlastProfile==2 ||
        d.buffPeriodicEnergize || d.buffInterruptRegen || d.buffBearEnrageArmor || d.rageToHealthMs || d.buffPushbackPct || d.buffParryPct || d.buffDeflectPct || // 3.77, 4.54 Enrage, Frenzied Regeneration, Barkskin, Deterrence
        d.buffMechanicImmunityMask || // 3.79 Weakened Soul
        d.buffApVersusMask || d.buffSpellCritPct || d.buffSkillBonus || d.buffStealthLevel || d.buffSpellDamageVersus || d.buffTargetResist || d.buffArmorTotalPct || d.buffStatPctEach!=std::array<int8_t,5>{}||d.buffBaseStatPct!=std::array<int8_t,5>{}/* P14 */ || d.healthPctAtCast || d.strikeSelfDodgePct || d.retainComboPoints || d.guardianSpiritPct || d.ignoreShapeshiftMask!=std::array<uint32_t,3>{} || // 4.253, 4.254, 4.259, 4.260, 4.265
        d.itemAreaMarker || // 4.197 the Shattrath flasks' own aura
        d.itemSelfDotAmount || // 4.396 an item's PERIODIC_DAMAGE on its user
        d.buffHealthRegenInCombat || d.buffSwimSpeedPct || // 4.156
        d.buffHealingTakenPct || // 3.80 Demon Skin, Demon Armor
        d.buffDamageTakenPct || d.buffSchoolTakenPct || d.buffSpeedPct || d.buffThreatPct || d.buffSlowPct || d.takenDazeSpell || d.threatRedirectPct || d.splitDamagePct || d.divineSacrificePct || d.auraMasteryPct || d.beaconOfLightPct || d.hitRedirectPct || d.sanctuaryManaPct || d.salvationThreatPct || d.viperManaProc || d.mendingAuraSpell || d.mendingCharges || d.interventionSpell || d.buffUnattackable || d.righteousDefenseSpell || d.mastersCallSpell || d.savageDefensePct || d.sacredShieldSpell || d.buffAoeAvoidancePct || d.starfallStarSpell || d.demonicCircleObject || d.buffMaxManaPct || // 3.95 Shield Wall, Sprint, Dash; 4.74 Aspect of the Cheetah, Dazed
        d.buffResistAdd || d.buffRatingMask || d.buffSpellDamage || d.buffSpellHealing || d.buffManaRegenInterruptPct || d.buffManaSpiritRegenPct || // 4.00 Inner Fire, Mage Armor; 4.536
        (d.stealthAmount && !d.formId) || // 4.02 Prowl
        d.buffSpellPowerStatPct || d.buffHealthPctPerTick || d.buffEnergyRegenPct || d.buffDispelDurationPct || // 4.05 Fel Armor, Mage Armor
        d.buffAttackerCritReductionPct || // 4.407
        (d.procParentTalentId && d.passiveMeleeCritPct) || // 4.534 Master Tactician
        d.buffMeleeHastePct || d.trackCreatureMask || (d.weaponImbueEnchant && d.weaponImbueKind != 6) || // 4.06 Slice and Dice, 4.07 tracking, 4.08-4.10 imbues (4.72 kind 6, a rogue poison, is the item's own)
        d.buffWeaponDamage || d.buffTempThreat || // 4.19 Tiger's Fury, 4.21 Fade
        d.buffDamageTakenFlat || d.buffHealingTakenFlat || d.buffMeleeTakenFlat || // 4.24 Dampen / Amplify Magic, P13 the crabs
        d.buffAttackerRangedHitPct || d.buffAttackerMeleeHitPct || // 4.31 Evasion 2, 4.686 Improved Blink
        d.attackerGraspSpell || // 4.35 Nature's Grasp
        d.itemProcSpell || // 4.216 an item buff's proc
        d.buffTransformEntry || d.buffTransformDisplay[0] || d.buffScalePct || d.buffXpPct || d.buffRepFactions[0] || d.buffRepAllPct || d.buffSpeedAlwaysPct || // 4.223 Favor's 32172; 4.221 an item buff's transform, 4.222 its scale
        d.retaliationSpell || // 4.54 Retaliation
        d.buffBlockPct || d.blockProcDamage || d.buffBlockValuePct || d.buffBlockValueFlat || /* 4.896 */ d.buffRangedAttackPowerPct || /* 4.897 */ d.buffAttackPowerPct || /* 4.1203 */ // 4.36 Holy Shield, 4.42 Shield Block
        d.sealProfile || // 4.44 the seals
        d.runeHealPct || d.damageDoneCharges || // 4.116 Unholy Strength, Cinderglacier
        d.buffPhaseMask || /* 4.1415 */
        d.buffFeignDeath || d.buffInvisibilityFade || d.buffInvisibility || // 4.119, 4.120
        d.paladinMarker || d.buffHealingReceivedPct /* 4.720 */ || d.buffMeleeApStatPct || d.buffRangedApStatPct /* 4.724 */ || d.buffPeriodicOwnCreateManaPct /* 4.725 */ || d.buffCheatingDeath /* 4.736 */ || d.buffArdentDefenderLockout /* 4.737 */ || d.buffImpactStunSpell /* 4.739 */ || d.buffDebuffResistPct /* 4.742 */ || d.buffPresenceHealPct /* 4.748 */ || d.buffRuneRegenPct /* 4.750 */ || (d.triggeredOnly && d.ignoreAuraStateMask != std::array<uint32_t, 3>{}) /* 4.722 */ || d.buffDamageDonePct || d.buffHealingDonePct || d.buffSchoolImmunity || d.buffDamageImmunity /* 4.1901 */ || d.buffPacify || // 4.46
        d.raidHasteMarker || d.buffCastSpeedPct || // 4.47
        d.buffDispelImmuneMask || d.buffFeatherFall || d.buffHover || d.buffWaterWalk || d.buffInvisDetect || d.buffWaterBreathing || d.buffStealthDetect || // 4.48, 4.98 Detect Invisibility
        d.buffSelfStun || d.buffSelfControl || d.buffFly || d.buffInertDummy || d.markerDebuff || d.buffTimedSpellMods || d.buffPeriodicManaPct || d.buffPeriodicCreateManaPct || // 4.49
        d.buffAttackerSpellHitPct || d.buffReflectSchoolMask || // 4.52, P13 the spell reflectors
        d.buffPeriodicMaxManaPermille || // 4.53 Replenishment
        std::any_of(d.runeConversions.begin(),d.runeConversions.end(),[](const auto& e){return e.active;})); // 4.63
}
// a negative timed aura a character holds (SpellInfo::IsPositive false:
// Weakened Soul's SPELL_ATTR0_AURA_IS_DEBUFF), the only marker admitted: drawn
// as a debuff, never cancelled (WorldSession::HandleCancelAuraOpcode).
inline bool localNegativeTimedAura(const LocalSpellDefinition& d) {
    // and Forbearance (SPELL_ATTR0_AURA_IS_DEBUFF beside its mechanic immunity).
    return (d.buffMechanicImmunityMask!=0&&!d.buffImmunityPurges&&d.excludeTargetAuraSpell==0&&d.triggeredOnly)||d.paladinMarker==1||d.raidHasteMarker||d.markerDebuff; // 4.47 Sated, Exhaustion; 4.49 Hypothermia
}
inline bool validLocalProcDefinition(const LocalSpellDefinition& d,const LocalProcDefinition& p) {
    if(p.spellFamily>1000||!validLocalProcFilters(p)||d.sourceDamageClass>3||d.mageArmorGroup>1)return false;
    // A recipient other than the aura owner is admitted only for the effect
    // that actually names one. Owner and recipient stay distinct concepts.
    if(p.recipient>uint8_t(LocalProcRecipient::OwnedPet))return false;
    if((p.recipient!=uint8_t(LocalProcRecipient::AuraOwner))!=(p.effect==LocalProcEffect::RestorePetPower))return false;
    // Owned-creature energize: a learned passive talent, no saved aura of its
    // own, one source power system and a bounded source amount. Its runtime
    // requires an actual live summon; a missing recipient grants nothing.
    if(p.effect==LocalProcEffect::RestorePetPower)
        return d.passive && d.talentId && !d.durationMs && !d.triggeredOnly && d.buffSelfOnly &&
            p.resourceType==2 && p.spellId && p.spellId!=d.id && p.flags &&
            p.chance && p.chance<=100 && !p.ppm && !p.charges && !p.cooldownMs &&
            p.amount && p.amount<=1000 && !p.amountPerLevel && !p.baseLevel && !p.maxLevel &&
            !p.range && !p.pushbackPercent && !p.requiredForms && !p.allowTriggered &&
            p.phaseMask==LocalProcPhaseHit && p.schoolMask && p.schoolMask<=127 &&
            !p.spellFamily && p.spellFamilyFlags==std::array<uint32_t,3>{} &&
            d.maxAuraStacks==1 && !d.buffHealth && !d.buffArmor && !d.buffAbsorb && !d.damage &&
            !d.heal && !d.periodicDamage && !d.periodicHeal && !d.manaPer5 && !d.manaPerAbsorbMilli &&
            !d.triggeredAuraSpellId && !d.meleeSpecialProfile && !d.procParentTalentId &&
            !d.stormstrikeProfile && !d.arcaneBlastProfile && !d.clearcastingProfile &&
            !d.physicalDamageDonePct && !d.damageTakenPct && !d.periodicHealMaxHealthPct;
    if(d.stormstrikeProfile) {
        if(d.stormstrikeProfile>5||!d.clientSpell||d.allowableClasses!=64||d.schoolMask!=(d.stormstrikeProfile==5?8u:1u)||
           d.clearcastingProfile||d.arcaneBlastProfile||d.meleeSpecialProfile||d.meleeHastePct||
           d.chargedCostPct||d.buffHealth||d.buffArmor||d.buffAbsorb||d.manaPer5||d.manaPerAbsorbMilli||
           d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.periodicHealMaxHealthPct||
           d.physicalDamageDonePct||d.damageTakenPct||d.maxAuraStacks!=1)return false;
        if(d.stormstrikeProfile==4) {
            const auto rank=d.talentRank;
            return rank>=1&&rank<=2&&d.id==51520u+rank&&d.talentId==2054&&d.passive&&
                !d.triggeredOnly&&d.buffSelfOnly&&!d.durationMs&&!d.procParentTalentId&&
                d.stormstrikeManaChancePct==rank*50&&p.effect==LocalProcEffect::RestoreMana&&
                p.spellId==63375&&p.amount==20&&p.flags==16&&p.chance==rank*50&&!p.charges&&
                !p.cooldownMs&&!p.ppm&&!p.allowTriggered&&!p.amountPerLevel&&!p.baseLevel&&
                !p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&!p.requiredForms&&
                p.schoolMask==8&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
                !p.triggerSchoolMask&&p.triggerSpellFamily==11&&
                p.triggerSpellFamilyFlags==std::array<uint32_t,3>{0,16777216,0}&&
                p.phaseMask==LocalProcPhaseCast&&p.spellTypeMask==7&&p.hitMask==LocalProcSupportedHits;
        }
        const LocalSpellDefinition empty;
        if(d.stormstrikeManaChancePct||d.passive||p.effect!=LocalProcEffect::None||
           !validLocalProcDefinition(empty,p))return false;
        if(d.stormstrikeProfile==1)return d.id==17364&&!d.triggeredOnly&&d.talentId==901&&
            d.talentRank==1&&!d.buffSelfOnly&&d.durationMs==12000&&d.cooldownMs==8000&&
            d.manaPercent==8&&!d.mana&&!d.resourceType&&d.range==5&&d.sourceDamageClass==2&&
            d.spellFamily==11&&d.spellFamilyFlags==std::array<uint32_t,3>{0,16777232,0}&&
            d.requiredItemClass==2&&d.requiredItemSubclasses==173555&&!d.weaponDamage;
        if(d.stormstrikeProfile==5)return d.id==63375&&d.triggeredOnly&&d.buffSelfOnly&&
            !d.durationMs&&!d.weaponDamage&&!d.procParentTalentId&&d.range==100;
        return d.id==(d.stormstrikeProfile==2?32175u:32176u)&&d.triggeredOnly&&
            d.procParentTalentId==901&&!d.durationMs&&d.weaponDamage&&d.weaponPercent==100&&
            !d.normalizedWeapon&&d.sourceDamageClass==2&&d.spellFamily==11&&
            d.spellFamilyFlags==std::array<uint32_t,3>{0,16,5120}&&d.range==5&&
            d.requiredItemClass==2&&d.requiredItemSubclasses==173555&&
            d.requiresMainHand==(d.stormstrikeProfile==2)&&d.requiresOffHand==(d.stormstrikeProfile==3);
    }
    if(d.arcaneBlastProfile) {
        if(d.arcaneBlastProfile>2||!d.clientSpell||d.allowableClasses!=128||d.passive||d.spellFamily!=3||d.schoolMask!=64||
           d.clearcastingProfile||d.chargedCostPct||d.periodicHealMaxHealthPct||d.physicalDamageDonePct||d.damageTakenPct||
           d.meleeHastePct||d.procParentTalentId||d.manaPer5||d.buffHealth||d.buffArmor||d.buffAbsorb||d.manaPerAbsorbMilli||
           d.triggeredAuraSpellId||d.meleeSpecialProfile||p.effect!=LocalProcEffect::None)return false;
        if(d.arcaneBlastProfile==2&&(d.id!=36032||!d.triggeredOnly||d.durationMs!=6000||d.maxAuraStacks!=4||
           !d.buffSelfOnly||d.damage||d.heal||d.periodicDamage||d.periodicHeal))return false;
        if(d.arcaneBlastProfile==1&&(d.triggeredOnly||(d.id!=30451&&d.id!=42894&&d.id!=42896&&d.id!=42897)||
           d.durationMs||d.maxAuraStacks!=1||d.sourceDamageClass!=1||!d.damage||d.heal||d.periodicDamage||d.periodicHeal))return false;
    }
    if(d.physicalDamageDonePct||d.damageTakenPct) {
        if(d.id!=12292||d.physicalDamageDonePct!=20||d.damageTakenPct!=5||d.passive||d.triggeredOnly||
           d.allowableClasses!=1||d.talentId!=165||d.talentRank!=1||!d.buffSelfOnly||d.durationMs!=30000||
           d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||d.buffAbsorb||d.damage||d.heal||d.periodicDamage||
           d.periodicHeal||d.periodicHealMaxHealthPct||d.manaPer5||d.manaPerAbsorbMilli||d.meleeHastePct||
           d.procParentTalentId||d.triggeredAuraSpellId||d.meleeSpecialProfile||p.effect!=LocalProcEffect::None)return false;
    }
    if(d.talentId==2283||d.procParentTalentId==2283) { // 4.589 Juggernaut
        if(d.allowableClasses!=1||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.buffDamageDonePct)return false;
        if(d.talentId==2283) {
            const auto& cd=d.passiveCastModifiers[0];
            return d.id==64976&&d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==1&&!d.buffTimedSpellMods&&
                d.spellFamily==4&&d.ignoreAuraStateMask==std::array<uint32_t,3>{1,0,0}&&d.ignoreAuraStateCombat&&
                cd.active&&cd.anyDirection&&!cd.percentage&&cd.operation==11&&cd.amount==5000&&cd.mask==std::array<uint32_t,3>{1,0,0}&&
                !d.passiveCastModifiers[1].active&&!d.passiveCastModifiers[2].active&&!d.spellModCharges&&
                p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==65156&&p.amount==100&&
                p.flags==4096&&p.chance==100&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
                !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==2&&
                p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
                !p.spellTypeMask&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
                !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
                !p.requiredForms&&!p.triggerSchoolMask&&p.triggerSpellFamily==4&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{1,0,0};
        }
        const LocalSpellDefinition empty;
        const auto& crit=d.passiveCastModifiers[0];
        return d.id==65156&&!d.passive&&d.triggeredOnly&&d.durationMs==10000&&!d.talentId&&d.buffTimedSpellMods&&
            d.spellModCharges==1&&!d.spellModCastPhase&&!d.spellModMagic&&d.spellModChargeMask==std::array<uint32_t,3>{}&&
            crit.active&&crit.anyDirection&&!crit.percentage&&crit.operation==7&&crit.amount==25&&
            crit.mask==std::array<uint32_t,3>{35651584,0,0}&&!d.passiveCastModifiers[1].active&&!d.passiveCastModifiers[2].active&&
            !d.ignoreAuraStateCombat&&d.schoolMask==1&&d.spellFamily==4&&d.spellFamilyFlags==std::array<uint32_t,3>{}&&
            p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==1652||d.procParentTalentId==1652) { // 4.587 Improved Defensive Stance
        constexpr std::array<uint32_t,2> parents{29593,29594},children{57514,57516};
        const auto pi=std::find(parents.begin(),parents.end(),d.id),ci=std::find(children.begin(),children.end(),d.id);
        const unsigned rank=pi!=parents.end()?unsigned(pi-parents.begin())+1:ci!=children.end()?unsigned(ci-children.begin())+1:0u;
        if(!rank||d.allowableClasses!=1||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.spellModCharges||d.buffTimedSpellMods)return false;
        if(d.talentId==1652)return pi!=parents.end()&&d.passive&&!d.triggeredOnly&&!d.durationMs&&
            !d.procParentTalentId&&d.talentRank==rank&&d.passiveSchoolTakenPct==-3*int32_t(rank)&&d.passiveSchoolTakenMask==126&&
            d.passiveRequiredForms==131072&&!d.buffDamageDonePct&&
            p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==children[rank-1]&&p.amount==rank*5&&
            p.flags==174760&&p.chance==rank*50&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==2&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            p.spellTypeMask==1&&p.hitMask==(LocalProcHitDodge|LocalProcHitParry|LocalProcHitBlock)&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            p.requiredForms==131072&&!p.triggerSchoolMask&&!p.triggerSpellFamily&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{};
        const LocalSpellDefinition empty;
        return ci!=children.end()&&!d.passive&&d.triggeredOnly&&d.durationMs==12000&&!d.talentId&&d.dispelType==9&&
            d.buffDamageDonePct==int16_t(5*rank)&&d.buffDamageDoneMask==1&&!d.passiveSchoolTakenPct&&!d.passiveRequiredForms&&
            d.schoolMask==1&&!d.spellFamily&&d.spellFamilyFlags==std::array<uint32_t,3>{}&&
            p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==2242) { // 4.586 Natural Reaction
        constexpr std::array<uint32_t,3> parents{57878,57880,57881},children{57893,59071,59072};
        const auto pi=std::find(parents.begin(),parents.end(),d.id);
        if(pi==parents.end())return false;
        const unsigned rank=unsigned(pi-parents.begin())+1;
        return d.allowableClasses==1024&&d.buffSelfOnly&&d.maxAuraStacks==1&&!d.buffHealth&&!d.buffArmor&&!d.buffAbsorb&&!d.damage&&
            !d.heal&&!d.periodicDamage&&!d.periodicHeal&&!d.manaPer5&&!d.manaPerAbsorbMilli&&!d.meleeHastePct&&!d.passiveDodgePct&&
            !d.periodicHealMaxHealthPct&&!d.triggeredAuraSpellId&&!d.meleeSpecialProfile&&!d.clearcastingProfile&&!d.passiveFeralDodgePct&&
            d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&d.passiveBearDodgePct==2*rank&&
            p.effect==LocalProcEffect::RestorePower&&p.spellId==children[rank-1]&&p.amount==rank&&p.resourceType==1&&
            p.flags==(rank==1?172712u:10920u)&&p.chance==100&&!p.ppm&&!p.charges&&!p.cooldownMs&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==2&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            p.spellTypeMask==1&&p.hitMask==LocalProcHitDodge&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&
            p.requiredForms==144&&!p.triggerSchoolMask&&!p.triggerSpellFamily&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{};
    }
    if(d.talentId==1421||d.procParentTalentId==1421) { // 4.585 Redoubt
        constexpr std::array<uint32_t,3> parents{20127,20130,20135},children{20128,20131,20132};
        const auto pi=std::find(parents.begin(),parents.end(),d.id),ci=std::find(children.begin(),children.end(),d.id);
        const unsigned rank=pi!=parents.end()?unsigned(pi-parents.begin())+1:ci!=children.end()?unsigned(ci-children.begin())+1:0u;
        if(!rank||d.allowableClasses!=2||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||d.blockProcCharges||
           d.clearcastingProfile||d.chargedCostPct||d.spellModCharges||d.buffTimedSpellMods||d.blockProcDamage)return false;
        if(d.talentId==1421)return pi!=parents.end()&&d.passive&&!d.triggeredOnly&&!d.durationMs&&
            !d.procParentTalentId&&d.talentRank==rank&&d.passiveBlockValuePct==rank*10&&!d.buffBlockPct&&
            d.requiredItemClass==4&&d.requiredItemSubclasses==64&&!d.requiredInventoryTypes&&
            p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==children[rank-1]&&p.amount==100&&
            p.flags==680&&p.chance==10&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
            p.attributesMask==LocalProcTriggeredCanProc&&p.disableEffectsMask==2&&p.sourceEffectMask==1&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            p.spellTypeMask==7&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&!p.triggerSpellFamily&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{};
        return ci!=children.end()&&!d.passive&&d.triggeredOnly&&d.durationMs==10000&&!d.talentId&&
            d.buffBlockPct==int32_t(rank*10)&&!d.passiveBlockValuePct&&d.requiredItemClass<0&&
            d.schoolMask==1&&!d.spellFamily&&d.spellFamilyFlags==std::array<uint32_t,3>{}&&
            p.effect==LocalProcEffect::ConsumeOwnerAuraCharge&&p.spellId==children[rank-1]&&p.amount==100&&
            p.flags==680&&p.chance==100&&p.charges==5&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&p.schoolMask==1&&!p.spellFamily&&
            p.spellFamilyFlags==std::array<uint32_t,3>{}&&!p.spellTypeMask&&p.hitMask==LocalProcHitBlock&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&!p.triggerSpellFamily&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{};
    }
    if(d.talentId==1645||d.procParentTalentId==1645) { // 4.584 Elemental Devastation
        constexpr std::array<uint32_t,3> parents{30160,29179,29180},children{30165,29177,29178};
        const auto pi=std::find(parents.begin(),parents.end(),d.id),ci=std::find(children.begin(),children.end(),d.id);
        const unsigned rank=pi!=parents.end()?unsigned(pi-parents.begin())+1:ci!=children.end()?unsigned(ci-children.begin())+1:0u;
        if(!rank||d.allowableClasses!=64||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.spellModCharges||d.requiredItemClass>=0)return false;
        if(d.talentId==1645)return pi!=parents.end()&&d.passive&&!d.triggeredOnly&&!d.durationMs&&
            !d.procParentTalentId&&d.talentRank==rank&&!d.passiveMeleeCritPct&&
            p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==children[rank-1]&&p.amount==rank*3&&
            p.flags==65536&&p.chance==100&&!p.charges&&p.cooldownMs==500&&!p.ppm&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            p.spellTypeMask==1&&p.hitMask==LocalProcHitCritical&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&!p.triggerSpellFamily&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{};
        const LocalSpellDefinition empty;
        return ci!=children.end()&&!d.passive&&d.triggeredOnly&&d.durationMs==10000&&!d.talentId&&
            d.passiveMeleeCritPct==rank*3&&d.schoolMask==1&&d.spellFamily==11&&
            d.spellFamilyFlags==std::array<uint32_t,3>{}&&p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==1678) { // 4.583 Soul Leech
        const unsigned rank=d.id==30293?1u:d.id==30295?2u:d.id==30296?3u:0u;
        return rank&&d.allowableClasses==256&&d.buffSelfOnly&&d.maxAuraStacks==1&&!d.buffHealth&&!d.buffArmor&&!d.buffAbsorb&&!d.damage&&
            !d.heal&&!d.periodicDamage&&!d.periodicHeal&&!d.manaPer5&&!d.manaPerAbsorbMilli&&!d.meleeHastePct&&
            !d.periodicHealMaxHealthPct&&!d.triggeredAuraSpellId&&!d.meleeSpecialProfile&&!d.clearcastingProfile&&
            !d.chargedCostPct&&!d.buffDamageDonePct&&!d.buffTimedSpellMods&&!d.spellModCharges&&
            d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&
            p.effect==LocalProcEffect::HealOwnerPctDamage&&p.spellId==30294&&p.amount==20&&
            p.flags==65536&&p.chance==rank*10&&!p.ppm&&!p.charges&&!p.cooldownMs&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
            p.schoolMask==32&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            p.spellTypeMask==1&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical|LocalProcHitAbsorb)&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&p.triggerSpellFamily==5&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{385,8519872,0};
    }
    if(d.talentId==242) { // 4.582 Hack and Slash
        constexpr std::array<uint32_t,5> parents{13960,13961,13962,13963,13964};
        const auto pi=std::find(parents.begin(),parents.end(),d.id);
        if(pi==parents.end())return false;
        const unsigned rank=unsigned(pi-parents.begin())+1;
        return d.allowableClasses==8&&d.buffSelfOnly&&d.maxAuraStacks==1&&!d.buffHealth&&!d.buffArmor&&!d.buffAbsorb&&!d.damage&&
            !d.heal&&!d.periodicDamage&&!d.periodicHeal&&!d.manaPer5&&!d.manaPerAbsorbMilli&&!d.meleeHastePct&&
            !d.periodicHealMaxHealthPct&&!d.triggeredAuraSpellId&&!d.meleeSpecialProfile&&!d.clearcastingProfile&&!d.extraAttackSpell&&
            !d.chargedCostPct&&!d.buffDamageDonePct&&!d.buffTimedSpellMods&&!d.spellModCharges&&!d.procExtraAttackSpell&&
            d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&
            d.requiredItemClass==2&&d.requiredItemSubclasses==129&&!d.requiredInventoryTypes&&
            p.effect==LocalProcEffect::ExtraAttack&&p.spellId==66923&&p.amount==1&&
            p.flags==20&&p.chance==rank&&!p.ppm&&!p.charges&&!p.cooldownMs&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            p.spellTypeMask==7&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical|LocalProcHitAbsorb)&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&!p.triggerSpellFamily&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{};
    }
    if(d.talentId==123) { // 4.581 Sword Specialization
        constexpr std::array<uint32_t,5> parents{12281,12812,12813,12814,12815};
        const auto pi=std::find(parents.begin(),parents.end(),d.id);
        if(pi==parents.end())return false;
        const unsigned rank=unsigned(pi-parents.begin())+1;
        return d.allowableClasses==1&&d.buffSelfOnly&&d.maxAuraStacks==1&&!d.buffHealth&&!d.buffArmor&&!d.buffAbsorb&&!d.damage&&
            !d.heal&&!d.periodicDamage&&!d.periodicHeal&&!d.manaPer5&&!d.manaPerAbsorbMilli&&!d.meleeHastePct&&
            !d.periodicHealMaxHealthPct&&!d.triggeredAuraSpellId&&!d.meleeSpecialProfile&&!d.clearcastingProfile&&!d.extraAttackSpell&&
            !d.chargedCostPct&&!d.buffDamageDonePct&&!d.buffTimedSpellMods&&!d.spellModCharges&&!d.procExtraAttackSpell&&
            d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&
            d.requiredItemClass==2&&d.requiredItemSubclasses==384&&!d.requiredInventoryTypes&&
            p.effect==LocalProcEffect::ExtraAttack&&p.spellId==16459&&p.amount==1&&
            p.flags==20&&p.chance==rank*2&&!p.ppm&&!p.charges&&p.cooldownMs==6000&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            p.spellTypeMask==1&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical|LocalProcHitAbsorb)&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&!p.triggerSpellFamily&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{};
    }
    if(d.talentId==1426||d.procParentTalentId==1426) { // 4.580 Reckoning
        constexpr std::array<uint32_t,5> parents{20177,20179,20181,20180,20182};
        if(d.allowableClasses!=2||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||d.extraAttackSpell||
           d.clearcastingProfile||d.chargedCostPct||d.buffDamageDonePct||d.spellModCharges||d.buffTimedSpellMods||
           d.passiveCastModifiers[0].active||d.passiveCastModifiers[1].active||d.passiveCastModifiers[2].active)return false;
        if(d.talentId==1426) {
            const auto pi=std::find(parents.begin(),parents.end(),d.id);
            if(pi==parents.end())return false;
            const unsigned rank=unsigned(pi-parents.begin())+1;
            return d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&!d.procExtraAttackSpell&&
                p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==20178&&p.amount==100&&
                p.flags==139944&&p.chance==rank*2&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
                !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
                p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
                p.spellTypeMask==1&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
                !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
                !p.requiredForms&&!p.triggerSchoolMask&&!p.triggerSpellFamily&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{};
        }
        return d.id==20178&&!d.passive&&d.triggeredOnly&&d.durationMs==8000&&!d.talentId&&d.procExtraAttackSpell==32746&&
            d.schoolMask==1&&!d.spellFamily&&d.spellFamilyFlags==std::array<uint32_t,3>{}&&
            p.effect==LocalProcEffect::ConsumeOwnerAuraCharge&&p.spellId==20178&&p.amount==100&&
            p.flags==4&&p.chance==100&&p.charges==4&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&p.schoolMask==1&&!p.spellFamily&&
            p.spellFamilyFlags==std::array<uint32_t,3>{}&&!p.spellTypeMask&&p.hitMask==9335&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&!p.triggerSpellFamily&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{};
    }
    if(d.talentId==321||d.procParentTalentId==321) { // 4.579 Martyrdom
        constexpr std::array<uint32_t,2> parents{14531,14774},children{14743,27828};
        if(d.allowableClasses!=16||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.buffDamageDonePct||d.spellModCharges||d.passivePushbackPct)return false;
        if(d.talentId==321) {
            const auto pi=std::find(parents.begin(),parents.end(),d.id);
            if(pi==parents.end())return false;
            const unsigned rank=unsigned(pi-parents.begin())+1;
            return d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&!d.buffTimedSpellMods&&
                d.passiveMechanicDuration==std::array<std::pair<uint8_t,int8_t>,3>{}&&!d.passiveCastModifiers[0].active&&
                p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==children[rank-1]&&p.amount==100&&
                p.flags==680&&p.chance==rank*50&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
                !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
                p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
                p.spellTypeMask==1&&p.hitMask==LocalProcHitCritical&&p.phaseMask==LocalProcPhaseHit&&
                !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
                !p.requiredForms&&!p.triggerSchoolMask&&!p.triggerSpellFamily&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{};
        }
        const auto ci=std::find(children.begin(),children.end(),d.id);
        if(ci==children.end())return false;
        const int rank=int(ci-children.begin())+1;
        const LocalSpellDefinition empty;
        const auto& mod=d.passiveCastModifiers[0];
        return !d.passive&&d.triggeredOnly&&d.durationMs==6000&&!d.talentId&&d.buffTimedSpellMods&&d.dispelType==1&&
            mod.active&&mod.anyDirection&&mod.operation==9&&mod.percentage&&mod.amount==100&&
            mod.mask==std::array<uint32_t,3>{1144405648,1156,64}&&!d.passiveCastModifiers[1].active&&!d.passiveCastModifiers[2].active&&
            !d.passiveMechanicDuration[0].first&&d.passiveMechanicDuration[1]==std::pair<uint8_t,int8_t>{26,int8_t(-10*rank)}&&
            !d.passiveMechanicDuration[2].first&&
            d.schoolMask==2&&d.spellFamily==6&&d.spellFamilyFlags==std::array<uint32_t,3>{0,4096,1024}&&
            p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==1662||d.procParentTalentId==1662) { // 4.578 Sudden Death
        constexpr std::array<uint32_t,3> parents{29723,29725,29724};
        if(d.allowableClasses!=1||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.buffDamageDonePct||d.spellModCharges||d.buffTimedSpellMods||
           d.passiveCastModifiers[0].active||d.passiveCastModifiers[1].active||d.passiveCastModifiers[2].active)return false;
        if(d.talentId==1662) {
            const auto pi=std::find(parents.begin(),parents.end(),d.id);
            if(pi==parents.end())return false;
            const unsigned rank=unsigned(pi-parents.begin())+1;
            return d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&
                d.executeRageKeep==(rank==1?3:rank==2?7:10)&&d.ignoreAuraStateMask==std::array<uint32_t,3>{}&&
                p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==52437&&p.amount==100&&
                p.flags==20&&p.chance==rank*3&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
                !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
                p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
                p.spellTypeMask==1&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
                !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
                !p.requiredForms&&!p.triggerSchoolMask&&p.triggerSpellFamily==4&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{};
        }
        return d.id==52437&&!d.passive&&d.triggeredOnly&&d.durationMs==10000&&!d.talentId&&!d.executeRageKeep&&
            d.ignoreAuraStateMask==std::array<uint32_t,3>{0x20000000u,0,0}&&
            d.schoolMask==1&&d.spellFamily==4&&d.spellFamilyFlags==std::array<uint32_t,3>{0,0x2000000u,0}&&
            p.effect==LocalProcEffect::ConsumeOwnerAuraCharge&&p.spellId==52437&&p.amount==100&&
            p.flags==16&&p.chance==100&&p.charges==1&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&p.schoolMask==1&&p.spellFamily==4&&
            p.spellFamilyFlags==d.spellFamilyFlags&&!p.spellTypeMask&&!p.hitMask&&p.phaseMask==LocalProcPhaseFinish&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&p.triggerSchoolMask==1&&p.triggerSpellFamily==4&&
            p.triggerSpellFamilyFlags==std::array<uint32_t,3>{0x20000000u,0,0};
    }
    if(d.talentId==1992||d.procParentTalentId==1992) { // 4.577 Rime
        if(d.allowableClasses!=32||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.buffDamageDonePct)return false;
        if(d.talentId==1992) {
            const unsigned rank=d.id==49188?1u:d.id==56822?2u:d.id==59057?3u:0u;
            const auto& crit=d.passiveCastModifiers[0];
            return rank&&d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&!d.buffTimedSpellMods&&
                d.spellFamily==15&&crit.active&&!crit.anyDirection&&!crit.percentage&&crit.operation==7&&crit.amount==int32_t(5*rank)&&
                crit.mask==std::array<uint32_t,3>{2,131072,0}&&!d.passiveCastModifiers[1].active&&!d.passiveCastModifiers[2].active&&
                !d.spellModCharges&&p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==59052&&p.amount==100&&
                p.flags==69904&&p.chance==rank*5&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
                !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==2&&
                p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
                !p.spellTypeMask&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
                !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
                !p.requiredForms&&!p.triggerSchoolMask&&p.triggerSpellFamily==15&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{0,131072,0};
        }
        const LocalSpellDefinition empty;
        const auto& cost=d.passiveCastModifiers[0];
        return d.id==59052&&!d.passive&&d.triggeredOnly&&d.durationMs==15000&&!d.talentId&&d.buffTimedSpellMods&&d.dispelType==1&&
            d.spellModCharges==1&&!d.spellModCastPhase&&d.spellModMagic&&d.spellModChargeMask==std::array<uint32_t,3>{}&&
            cost.active&&cost.anyDirection&&cost.operation==14&&cost.percentage&&cost.amount==-1000&&
            cost.mask==std::array<uint32_t,3>{0,2,0}&&!d.passiveCastModifiers[1].active&&!d.passiveCastModifiers[2].active&&
            d.schoolMask==16&&d.spellFamily==15&&d.spellFamilyFlags==std::array<uint32_t,3>{}&&
            p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==2063||d.procParentTalentId==2063) { // 4.576 Tidal Waves
        if(d.allowableClasses!=64||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.buffDamageDonePct)return false;
        if(d.talentId==2063) {
            constexpr std::array<uint32_t,5> ids{51562,51563,51564,51565,51566};
            const auto pi=std::find(ids.begin(),ids.end(),d.id);
            if(pi==ids.end())return false;
            const unsigned rank=unsigned(pi-ids.begin())+1;
            const auto& hw=d.passiveCastModifiers[0];const auto& lhw=d.passiveCastModifiers[1];
            return d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&!d.buffTimedSpellMods&&
                d.spellFamily==11&&hw.active&&!hw.anyDirection&&!hw.percentage&&hw.operation==24&&hw.amount==int32_t(4*rank)&&
                hw.mask==std::array<uint32_t,3>{64,0,0}&&lhw.active&&!lhw.anyDirection&&!lhw.percentage&&lhw.operation==24&&
                lhw.amount==int32_t(2*rank)&&lhw.mask==std::array<uint32_t,3>{128,0,0}&&!d.passiveCastModifiers[2].active&&
                !d.spellModCharges&&p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==53390&&p.amount==30&&
                p.flags==17408&&p.chance==rank*20&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
                !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
                p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
                !p.spellTypeMask&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
                !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
                !p.requiredForms&&!p.triggerSchoolMask&&p.triggerSpellFamily==11&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{256,0,16};
        }
        const LocalSpellDefinition empty;
        const auto& cast=d.passiveCastModifiers[0];const auto& crit=d.passiveCastModifiers[1];
        return d.id==53390&&!d.passive&&d.triggeredOnly&&d.durationMs==15000&&!d.talentId&&d.buffTimedSpellMods&&d.dispelType==1&&
            d.spellModCharges==2&&!d.spellModCastPhase&&d.spellModMagic&&d.spellModChargeMask==std::array<uint32_t,3>{}&&
            cast.active&&cast.anyDirection&&cast.operation==10&&cast.percentage&&cast.amount==-30&&cast.mask==std::array<uint32_t,3>{64,0,0}&&
            crit.active&&crit.anyDirection&&crit.operation==7&&!crit.percentage&&crit.amount==25&&crit.mask==std::array<uint32_t,3>{128,0,0}&&
            !d.passiveCastModifiers[2].active&&d.schoolMask==1&&d.spellFamily==11&&d.spellFamilyFlags==std::array<uint32_t,3>{0,67108864,0}&&
            p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==2232) { // 4.575 Taste for Blood
        const unsigned rank=d.id==56636?1u:d.id==56637?2u:d.id==56638?3u:0u;
        return rank&&d.allowableClasses==1&&d.buffSelfOnly&&d.maxAuraStacks==1&&!d.buffHealth&&!d.buffArmor&&!d.buffAbsorb&&!d.damage&&
            !d.heal&&!d.periodicDamage&&!d.periodicHeal&&!d.manaPer5&&!d.manaPerAbsorbMilli&&!d.meleeHastePct&&
            !d.periodicHealMaxHealthPct&&!d.triggeredAuraSpellId&&!d.meleeSpecialProfile&&!d.clearcastingProfile&&
            !d.chargedCostPct&&!d.buffDamageDonePct&&!d.buffTimedSpellMods&&!d.spellModCharges&&
            d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&
            p.effect==LocalProcEffect::OverpowerReady&&p.spellId==60503&&p.amount==9000&&
            p.flags==262144&&p.chance==(rank==1?33u:rank==2?66u:100u)&&!p.ppm&&!p.charges&&p.cooldownMs==5800&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            !p.spellTypeMask&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&p.triggerSpellFamily==4&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{32,0,0};
    }
    if(d.talentId==1904||d.procParentTalentId==1904) { // 4.574 Serendipity
        if(d.allowableClasses!=16||!d.buffSelfOnly||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.buffDamageDonePct)return false;
        if(d.talentId==1904) {
            const unsigned rank=d.id==63730?1u:d.id==63733?2u:d.id==63737?3u:0u;
            return rank&&d.maxAuraStacks==1&&d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&
                !d.buffTimedSpellMods&&!d.spellModCharges&&p.effect==LocalProcEffect::ApplyOwnerAura&&
                p.spellId==(rank==1?63731u:rank==2?63735u:63734u)&&p.amount==rank*4&&
                p.flags==16384&&p.chance==100&&!p.charges&&p.cooldownMs==100&&!p.ppm&&!p.allowTriggered&&
                !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
                p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
                !p.spellTypeMask&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
                !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
                !p.requiredForms&&!p.triggerSchoolMask&&p.triggerSpellFamily==6&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{2048,4,0};
        }
        const LocalSpellDefinition empty;
        const auto& mod=d.passiveCastModifiers[0];
        const unsigned rank=d.id==63731?1u:d.id==63735?2u:d.id==63734?3u:0u;
        return rank&&d.maxAuraStacks==3&&!d.passive&&d.triggeredOnly&&d.durationMs==20000&&!d.talentId&&d.buffTimedSpellMods&&d.dispelType==1&&
            d.spellModCharges==1&&!d.spellModCastPhase&&d.spellModMagic&&d.spellModChargeMask==std::array<uint32_t,3>{}&&
            mod.active&&mod.anyDirection&&mod.operation==10&&mod.percentage&&mod.amount==-int32_t(rank*4)&&
            mod.mask==std::array<uint32_t,3>{4608,0,0}&&!d.passiveCastModifiers[1].active&&!d.passiveCastModifiers[2].active&&
            d.schoolMask==2&&d.spellFamily==6&&d.spellFamilyFlags==std::array<uint32_t,3>{0,4096,1024}&&
            p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==1766||d.procParentTalentId==1766) { // 4.573 Surge of Light
        if(d.allowableClasses!=16||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.buffDamageDonePct)return false;
        if(d.talentId==1766) {
            const unsigned rank=d.id==33150?1u:d.id==33154?2u:0u;
            return rank&&d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&!d.buffTimedSpellMods&&
                !d.spellModCharges&&p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==33151&&p.amount==100&&
                p.flags==(rank==1?344064u:81920u)&&p.chance==rank*25&&!p.charges&&p.cooldownMs==6000&&!p.ppm&&!p.allowTriggered&&
                p.attributesMask==0x2&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
                p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
                p.spellTypeMask==3&&p.hitMask==LocalProcHitCritical&&p.phaseMask==LocalProcPhaseHit&&
                !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
                !p.requiredForms&&!p.triggerSchoolMask&&!p.triggerSpellFamily&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{};
        }
        const LocalSpellDefinition empty;
        const auto& cost=d.passiveCastModifiers[0];const auto& cast=d.passiveCastModifiers[1];const auto& crit=d.passiveCastModifiers[2];
        constexpr std::array<uint32_t,3> mask{2176,0,0};
        return d.id==33151&&!d.passive&&d.triggeredOnly&&d.durationMs==10000&&!d.talentId&&d.buffTimedSpellMods&&d.dispelType==1&&
            d.spellModCharges==1&&!d.spellModCastPhase&&d.spellModMagic&&d.spellModChargeMask==std::array<uint32_t,3>{}&&
            cost.active&&cost.anyDirection&&cost.operation==14&&cost.percentage&&cost.amount==-100&&cost.mask==mask&&
            cast.active&&cast.anyDirection&&cast.operation==10&&cast.percentage&&cast.amount==-100&&cast.mask==mask&&
            crit.active&&crit.anyDirection&&crit.operation==7&&crit.percentage&&crit.amount==-10000&&crit.mask==mask&&
            d.schoolMask==2&&d.spellFamily==6&&d.spellFamilyFlags==std::array<uint32_t,3>{0,4096,1024}&&
            p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==2176||d.procParentTalentId==2176) { // 4.572 The Art of War
        if(d.allowableClasses!=2||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.buffDamageDonePct)return false;
        if(d.talentId==2176) {
            const unsigned rank=d.id==53486?1u:d.id==53488?2u:0u;
            const auto& dmg=d.passiveCastModifiers[0];
            return rank&&d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&!d.buffTimedSpellMods&&
                d.spellFamily==10&&dmg.active&&!dmg.anyDirection&&dmg.percentage&&dmg.operation==0&&dmg.amount==int32_t(5*rank)&&
                dmg.mask==std::array<uint32_t,3>{8388608,163840,8}&&!d.passiveCastModifiers[1].active&&!d.passiveCastModifiers[2].active&&
                !d.spellModCharges&&p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==(rank==1?53489u:59578u)&&
                p.amount==(rank==1?750u:100u)&&p.flags==4116&&p.chance==100&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
                p.attributesMask==0x2&&!p.disableEffectsMask&&p.sourceEffectMask==2&&
                p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
                !p.spellTypeMask&&p.hitMask==LocalProcHitCritical&&p.phaseMask==LocalProcPhaseHit&&
                !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
                !p.requiredForms&&!p.triggerSchoolMask&&p.triggerSpellFamily==10&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{8388608,163840,0};
        }
        const LocalSpellDefinition empty;
        const auto& mod=d.passiveCastModifiers[0];
        const unsigned rank=d.id==53489?1u:d.id==59578?2u:0u;
        return rank&&!d.passive&&d.triggeredOnly&&d.durationMs==15000&&!d.talentId&&d.buffTimedSpellMods&&d.dispelType==1&&
            d.spellModCharges==1&&!d.spellModCastPhase&&d.spellModMagic&&d.spellModChargeMask==std::array<uint32_t,3>{}&&
            mod.active&&mod.anyDirection&&mod.operation==10&&mod.percentage==(rank==2)&&mod.amount==(rank==1?-750:-100)&&
            mod.mask==std::array<uint32_t,3>{1073741824,2,0}&&!d.passiveCastModifiers[1].active&&!d.passiveCastModifiers[2].active&&
            d.schoolMask==1&&d.spellFamily==10&&d.spellFamilyFlags==std::array<uint32_t,3>{0,0,2}&&
            p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==1819||d.procParentTalentId==1819) { // 4.571 Rapid Killing
        if(d.allowableClasses!=4||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.buffDamageDonePct)return false;
        if(d.talentId==1819) {
            const unsigned rank=d.id==34948?1u:d.id==34949?2u:0u;
            const auto& cd=d.passiveCastModifiers[0];
            return rank&&d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&!d.buffTimedSpellMods&&
                d.spellFamily==9&&cd.active&&!cd.anyDirection&&!cd.percentage&&cd.operation==11&&cd.amount==-int32_t(60000*rank)&&
                cd.mask==std::array<uint32_t,3>{32,0,0}&&!d.passiveCastModifiers[1].active&&!d.passiveCastModifiers[2].active&&
                !d.spellModCharges&&p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==(rank==1?35098u:35099u)&&p.amount==rank*10&&
                p.flags==2&&p.chance==100&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
                p.attributesMask==0x1&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
                p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
                p.spellTypeMask==7&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
                !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
                !p.requiredForms&&!p.triggerSchoolMask&&!p.triggerSpellFamily&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{};
        }
        const LocalSpellDefinition empty;
        const auto& dmg=d.passiveCastModifiers[0];
        const unsigned rank=d.id==35098?1u:d.id==35099?2u:0u;
        return rank&&!d.passive&&d.triggeredOnly&&d.durationMs==20000&&!d.talentId&&d.buffTimedSpellMods&&
            d.spellModCharges==1&&!d.spellModCastPhase&&!d.spellModMagic&&d.spellModChargeMask==std::array<uint32_t,3>{}&&
            dmg.active&&dmg.anyDirection&&dmg.operation==0&&dmg.percentage&&dmg.amount==int32_t(rank*10)&&
            dmg.mask==std::array<uint32_t,3>{133120,0,1}&&!d.passiveCastModifiers[1].active&&!d.passiveCastModifiers[2].active&&
            d.schoolMask==1&&d.spellFamily==9&&d.spellFamilyFlags==std::array<uint32_t,3>{0,16777216,0}&&
            p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==1849||d.procParentTalentId==1849) { // 4.570 Firestarter
        if(d.allowableClasses!=128||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.buffDamageDonePct)return false;
        if(d.talentId==1849) {
            const unsigned rank=d.id==44442?1u:d.id==44443?2u:0u;
            return rank&&d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&!d.buffTimedSpellMods&&
                !d.spellModCharges&&p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==54741&&p.amount==100&&
                p.flags==65536&&p.chance==rank*50&&!p.charges&&p.cooldownMs==1000&&!p.ppm&&!p.allowTriggered&&
                !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
                p.schoolMask==4&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
                !p.spellTypeMask&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
                !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
                !p.requiredForms&&!p.triggerSchoolMask&&p.triggerSpellFamily==3&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{8388608,64,0};
        }
        const LocalSpellDefinition empty;
        const auto& cast=d.passiveCastModifiers[0];const auto& cost=d.passiveCastModifiers[1];
        constexpr std::array<uint32_t,3> mask{4,0,0};
        return d.id==54741&&!d.passive&&d.triggeredOnly&&d.durationMs==10000&&!d.talentId&&d.buffTimedSpellMods&&
            d.spellModCharges==1&&d.spellModCastPhase&&!d.spellModMagic&&d.spellModChargeMask==mask&&
            cast.active&&cast.anyDirection&&cast.operation==10&&cast.percentage&&cast.amount==-100&&cast.mask==mask&&
            cost.active&&cost.anyDirection&&cost.operation==14&&cost.percentage&&cost.amount==-100&&cost.mask==mask&&
            !d.passiveCastModifiers[2].active&&d.schoolMask==1&&d.spellFamily==3&&d.spellFamilyFlags==std::array<uint32_t,3>{}&&
            p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==574||d.procParentTalentId==574) { // 4.569 Elemental Focus
        if(d.allowableClasses!=64||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.buffDamageDonePct)return false;
        if(d.talentId==574)
            return d.id==16164&&d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==1&&!d.buffTimedSpellMods&&
                !d.spellModCharges&&p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==16246&&p.amount==40&&
                p.flags==65536&&p.chance==100&&!p.charges&&p.cooldownMs==500&&!p.ppm&&!p.allowTriggered&&
                !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
                p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
                p.spellTypeMask==1&&p.hitMask==LocalProcHitCritical&&p.phaseMask==LocalProcPhaseHit&&
                !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
                !p.requiredForms&&p.triggerSchoolMask==28&&!p.triggerSpellFamily&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{};
        const LocalSpellDefinition empty;
        const auto& cost=d.passiveCastModifiers[0];
        return d.id==16246&&!d.passive&&d.triggeredOnly&&d.durationMs==15000&&!d.talentId&&d.buffTimedSpellMods&&d.dispelType==1&&
            d.spellModCharges==2&&d.spellModCastPhase&&!d.spellModMagic&&d.spellModChargeMask==std::array<uint32_t,3>{}&&
            cost.active&&cost.anyDirection&&cost.operation==14&&cost.percentage&&cost.amount==-40&&
            cost.mask==std::array<uint32_t,3>{2551185859u,5120,16}&&!d.passiveCastModifiers[1].active&&!d.passiveCastModifiers[2].active&&
            d.schoolMask==64&&d.spellFamily==11&&d.spellFamilyFlags==std::array<uint32_t,3>{0,16384,0}&&
            p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==149) { // 4.568 Gag Order
        const unsigned rank=d.id==12311?1u:d.id==12958?2u:0u;
        const auto& mod=d.passiveCastModifiers[0];
        return rank&&d.allowableClasses==1&&d.buffSelfOnly&&d.maxAuraStacks==1&&!d.buffHealth&&!d.buffArmor&&!d.buffAbsorb&&!d.damage&&
            !d.heal&&!d.periodicDamage&&!d.periodicHeal&&!d.manaPer5&&!d.manaPerAbsorbMilli&&!d.meleeHastePct&&
            !d.periodicHealMaxHealthPct&&!d.triggeredAuraSpellId&&!d.meleeSpecialProfile&&!d.clearcastingProfile&&
            !d.chargedCostPct&&!d.buffDamageDonePct&&!d.buffTimedSpellMods&&!d.spellModCharges&&
            d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&d.spellFamily==4&&
            mod.active&&!mod.anyDirection&&mod.percentage&&mod.operation==12&&mod.amount==int32_t(rank*5)&&
            mod.mask==std::array<uint32_t,3>{0,512,0}&&!d.passiveCastModifiers[1].active&&!d.passiveCastModifiers[2].active&&
            p.effect==LocalProcEffect::CastAtEnemy&&p.spellId==18498&&p.amount==1&&
            p.flags==87376&&p.chance==rank*50&&!p.ppm&&!p.charges&&!p.cooldownMs&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            !p.spellTypeMask&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&p.triggerSpellFamily==4&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{2048,1,0};
    }
    if(d.talentId==88) { // 4.567 Improved Counterspell
        const unsigned rank=d.id==11255?1u:d.id==12598?2u:0u;
        return rank&&d.allowableClasses==128&&d.buffSelfOnly&&d.maxAuraStacks==1&&!d.buffHealth&&!d.buffArmor&&!d.buffAbsorb&&!d.damage&&
            !d.heal&&!d.periodicDamage&&!d.periodicHeal&&!d.manaPer5&&!d.manaPerAbsorbMilli&&!d.meleeHastePct&&
            !d.periodicHealMaxHealthPct&&!d.triggeredAuraSpellId&&!d.meleeSpecialProfile&&!d.clearcastingProfile&&
            !d.chargedCostPct&&!d.buffDamageDonePct&&!d.buffTimedSpellMods&&!d.spellModCharges&&
            d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&
            p.effect==LocalProcEffect::CastAtEnemy&&p.spellId==(rank==1?18469u:55021u)&&p.amount==1&&
            p.flags==87376&&p.chance==100&&!p.ppm&&!p.charges&&!p.cooldownMs&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            !p.spellTypeMask&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&p.triggerSpellFamily==3&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{16384,0,0};
    }
    if(d.talentId==206) { // 4.566 Improved Kick
        const unsigned rank=d.id==13754?1u:d.id==13867?2u:0u;
        return rank&&d.allowableClasses==8&&d.buffSelfOnly&&d.maxAuraStacks==1&&!d.buffHealth&&!d.buffArmor&&!d.buffAbsorb&&!d.damage&&
            !d.heal&&!d.periodicDamage&&!d.periodicHeal&&!d.manaPer5&&!d.manaPerAbsorbMilli&&!d.meleeHastePct&&
            !d.periodicHealMaxHealthPct&&!d.triggeredAuraSpellId&&!d.meleeSpecialProfile&&!d.clearcastingProfile&&
            !d.chargedCostPct&&!d.buffDamageDonePct&&!d.buffTimedSpellMods&&!d.spellModCharges&&
            d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&
            p.effect==LocalProcEffect::CastAtEnemy&&p.spellId==18425&&p.amount==1&&
            p.flags==87376&&p.chance==rank*50&&!p.ppm&&!p.charges&&!p.cooldownMs&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            !p.spellTypeMask&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&p.triggerSpellFamily==8&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{16,0,0};
    }
    if(d.talentId==1865) { // 4.565 Furious Attacks
        const unsigned rank=d.id==46910?1u:d.id==46911?2u:0u;
        return rank&&d.allowableClasses==1&&d.buffSelfOnly&&d.maxAuraStacks==1&&!d.buffHealth&&!d.buffArmor&&!d.buffAbsorb&&!d.damage&&
            !d.heal&&!d.periodicDamage&&!d.periodicHeal&&!d.manaPer5&&!d.manaPerAbsorbMilli&&!d.meleeHastePct&&
            !d.periodicHealMaxHealthPct&&!d.triggeredAuraSpellId&&!d.meleeSpecialProfile&&!d.clearcastingProfile&&
            !d.chargedCostPct&&!d.buffDamageDonePct&&!d.buffTimedSpellMods&&!d.spellModCharges&&
            d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&
            p.effect==LocalProcEffect::CastAtEnemy&&p.spellId==56112&&p.amount==1&&
            p.flags==4&&p.chance==100&&p.ppm==(rank==1?5.5f:7.5f)&&!p.charges&&!p.cooldownMs&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            !p.spellTypeMask&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&!p.triggerSpellFamily&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{};
    }
    if(d.talentId==1706) { // 4.564 Blade Twisting
        const unsigned rank=d.id==31124?1u:d.id==31126?2u:0u;
        const auto& mod=d.passiveCastModifiers[0];
        return rank&&d.allowableClasses==8&&d.buffSelfOnly&&d.maxAuraStacks==1&&!d.buffHealth&&!d.buffArmor&&!d.buffAbsorb&&!d.damage&&
            !d.heal&&!d.periodicDamage&&!d.periodicHeal&&!d.manaPer5&&!d.manaPerAbsorbMilli&&!d.meleeHastePct&&
            !d.periodicHealMaxHealthPct&&!d.triggeredAuraSpellId&&!d.meleeSpecialProfile&&!d.clearcastingProfile&&
            !d.chargedCostPct&&!d.buffDamageDonePct&&!d.buffTimedSpellMods&&!d.spellModCharges&&
            d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&d.spellFamily==8&&
            d.requiredItemClass==2&&d.requiredItemSubclasses==173555&&!d.requiredInventoryTypes&&
            mod.active&&!mod.anyDirection&&mod.percentage&&mod.operation==0&&mod.amount==int32_t(rank*5)&&
            mod.mask==std::array<uint32_t,3>{6,0,0}&&!d.passiveCastModifiers[1].active&&!d.passiveCastModifiers[2].active&&
            p.effect==LocalProcEffect::CastAtEnemy&&p.spellId==(rank==1?31125u:51585u)&&p.amount==1&&
            p.flags==20&&p.chance==10&&!p.ppm&&!p.charges&&!p.cooldownMs&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            p.spellTypeMask==1&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&!p.triggerSpellFamily&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{};
    }
    if(d.talentId==1859) { // 4.563 Trauma
        const unsigned rank=d.id==46854?1u:d.id==46855?2u:0u;
        return rank&&d.allowableClasses==1&&d.buffSelfOnly&&d.maxAuraStacks==1&&!d.buffHealth&&!d.buffArmor&&!d.buffAbsorb&&!d.damage&&
            !d.heal&&!d.periodicDamage&&!d.periodicHeal&&!d.manaPer5&&!d.manaPerAbsorbMilli&&!d.meleeHastePct&&
            !d.periodicHealMaxHealthPct&&!d.triggeredAuraSpellId&&!d.meleeSpecialProfile&&!d.clearcastingProfile&&
            !d.chargedCostPct&&!d.buffDamageDonePct&&!d.buffTimedSpellMods&&!d.spellModCharges&&
            d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&
            p.effect==LocalProcEffect::CastAtEnemy&&p.spellId==(rank==1?46856u:46857u)&&p.amount==1&&
            p.flags==20&&p.chance==100&&!p.ppm&&!p.charges&&!p.cooldownMs&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            p.spellTypeMask==1&&p.hitMask==LocalProcHitCritical&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&!p.triggerSpellFamily&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{};
    }
    if(d.talentId==1763) { // 4.604 Shadow Embrace
        constexpr uint32_t ids[]={32385,32387,32392,32393,32394},children[]={32386,32388,32389,32390,32391};
        const unsigned rank=d.talentRank;
        return rank>=1&&rank<=5&&d.id==ids[rank-1]&&d.allowableClasses==256&&d.buffSelfOnly&&d.maxAuraStacks<=1&&!d.buffHealth&&!d.buffArmor&&
            !d.buffAbsorb&&!d.damage&&!d.heal&&!d.periodicDamage&&!d.periodicHeal&&!d.triggeredAuraSpellId&&!d.meleeSpecialProfile&&
            d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&
            p.effect==LocalProcEffect::CastAtEnemy&&p.spellId==children[rank-1]&&p.amount==1&&
            p.flags==65536&&p.chance==100&&!p.ppm&&!p.charges&&!p.cooldownMs&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            !p.spellTypeMask&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&p.triggerSpellFamily==5&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{1,262144,0};
    }
    if(d.talentId==1928) { // 4.562 Earth and Moon
        const unsigned rank=d.id==48506?1u:d.id==48510?2u:d.id==48511?3u:0u;
        return rank&&d.allowableClasses==1024&&d.buffSelfOnly&&d.maxAuraStacks==1&&!d.buffHealth&&!d.buffArmor&&!d.buffAbsorb&&!d.damage&&
            !d.heal&&!d.periodicDamage&&!d.periodicHeal&&!d.manaPer5&&!d.manaPerAbsorbMilli&&!d.meleeHastePct&&
            !d.periodicHealMaxHealthPct&&!d.triggeredAuraSpellId&&!d.meleeSpecialProfile&&!d.clearcastingProfile&&
            !d.chargedCostPct&&!d.buffDamageDonePct&&!d.buffTimedSpellMods&&!d.spellModCharges&&
            d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&
            d.passiveSchoolDonePct==rank*2&&d.passiveSchoolDoneMask==126&&
            p.effect==LocalProcEffect::CastAtEnemy&&p.spellId==(rank==1?60431u:rank==2?60432u:60433u)&&p.amount==1&&
            p.flags==65536&&p.chance==100&&!p.ppm&&!p.charges&&!p.cooldownMs&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            !p.spellTypeMask&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&p.triggerSpellFamily==7&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{5,0,0};
    }
    if(d.talentId==2204) { // 4.561 Shield of the Templar
        const unsigned rank=d.id==53709?1u:d.id==53710?2u:d.id==53711?3u:0u;
        return rank&&d.allowableClasses==2&&d.buffSelfOnly&&d.maxAuraStacks==1&&!d.buffHealth&&!d.buffArmor&&!d.buffAbsorb&&!d.damage&&
            !d.heal&&!d.periodicDamage&&!d.periodicHeal&&!d.manaPer5&&!d.manaPerAbsorbMilli&&!d.meleeHastePct&&
            !d.periodicHealMaxHealthPct&&!d.triggeredAuraSpellId&&!d.meleeSpecialProfile&&!d.clearcastingProfile&&
            !d.chargedCostPct&&!d.buffDamageDonePct&&!d.buffTimedSpellMods&&!d.spellModCharges&&
            d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&
            d.passiveSchoolTakenPct==-int32_t(rank)&&d.passiveSchoolTakenMask==127&&
            p.effect==LocalProcEffect::CastAtEnemy&&p.spellId==63529&&p.amount==1&&
            p.flags==65792&&p.chance==(rank==1?33u:rank==2?66u:100u)&&!p.ppm&&!p.charges&&!p.cooldownMs&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==4&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            !p.spellTypeMask&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&p.triggerSchoolMask==2&&p.triggerSpellFamily==10&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{16384,0,0};
    }
    if(d.talentId==1351) { // 4.560 Concussive Barrage
        const unsigned rank=d.id==35100?1u:d.id==35102?2u:0u;
        return rank&&d.allowableClasses==4&&d.buffSelfOnly&&d.maxAuraStacks==1&&!d.buffHealth&&!d.buffArmor&&!d.buffAbsorb&&!d.damage&&
            !d.heal&&!d.periodicDamage&&!d.periodicHeal&&!d.manaPer5&&!d.manaPerAbsorbMilli&&!d.meleeHastePct&&
            !d.periodicHealMaxHealthPct&&!d.triggeredAuraSpellId&&!d.meleeSpecialProfile&&!d.clearcastingProfile&&
            !d.chargedCostPct&&!d.buffDamageDonePct&&!d.buffTimedSpellMods&&!d.spellModCharges&&
            d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&
            p.effect==LocalProcEffect::CastAtEnemy&&p.spellId==35101&&p.amount==1&&
            p.flags==(rank==1?131392u:65856u)&&p.chance==rank*50&&!p.ppm&&!p.charges&&!p.cooldownMs&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            !p.spellTypeMask&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&p.triggerSpellFamily==9&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{4096,0,1};
    }
    if(d.talentId==1633) { // 4.559 Vindication
        const unsigned rank=d.id==9452?1u:d.id==26016?2u:0u;
        return rank&&d.allowableClasses==2&&d.buffSelfOnly&&d.maxAuraStacks==1&&!d.buffHealth&&!d.buffArmor&&!d.buffAbsorb&&!d.damage&&
            !d.heal&&!d.periodicDamage&&!d.periodicHeal&&!d.manaPer5&&!d.manaPerAbsorbMilli&&!d.meleeHastePct&&
            !d.periodicHealMaxHealthPct&&!d.triggeredAuraSpellId&&!d.meleeSpecialProfile&&!d.clearcastingProfile&&
            !d.chargedCostPct&&!d.buffDamageDonePct&&!d.buffTimedSpellMods&&!d.spellModCharges&&
            d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&
            p.effect==LocalProcEffect::CastAtEnemy&&p.spellId==(rank==1?67u:26017u)&&p.amount==1&&
            p.flags==69972&&p.chance==rank*50&&p.ppm==3.f&&!p.charges&&!p.cooldownMs&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            p.spellTypeMask==1&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&!p.triggerSpellFamily&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{};
    }
    if(d.talentId==2072) { // 4.558 Throwing Specialization
        const unsigned rank=d.id==5952?1u:d.id==51679?2u:0u;
        const auto& mod=d.passiveCastModifiers[0];
        return rank&&d.allowableClasses==8&&d.buffSelfOnly&&d.maxAuraStacks==1&&!d.buffHealth&&!d.buffArmor&&!d.buffAbsorb&&!d.damage&&
            !d.heal&&!d.periodicDamage&&!d.periodicHeal&&!d.manaPer5&&!d.manaPerAbsorbMilli&&!d.meleeHastePct&&
            !d.periodicHealMaxHealthPct&&!d.triggeredAuraSpellId&&!d.meleeSpecialProfile&&!d.clearcastingProfile&&
            !d.chargedCostPct&&!d.buffDamageDonePct&&!d.buffTimedSpellMods&&!d.spellModCharges&&
            d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&d.spellFamily==8&&
            mod.active&&!mod.anyDirection&&!mod.percentage&&mod.operation==5&&mod.amount==int32_t(rank*2)&&
            mod.mask==std::array<uint32_t,3>{1,1,0}&&!d.passiveCastModifiers[1].active&&!d.passiveCastModifiers[2].active&&
            p.effect==LocalProcEffect::CastAtEnemy&&p.spellId==51680&&p.amount==1&&
            p.flags==349456&&p.chance==rank*50&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==2&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            !p.spellTypeMask&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&p.triggerSpellFamily==8&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{0,1,0};
    }
    if(d.talentId==982) { // 4.557 Aftermath
        const unsigned rank=d.id==18119?1u:d.id==18120?2u:0u;
        const auto& mod=d.passiveCastModifiers[0];
        return rank&&d.allowableClasses==256&&d.buffSelfOnly&&d.maxAuraStacks==1&&!d.buffHealth&&!d.buffArmor&&!d.buffAbsorb&&!d.damage&&
            !d.heal&&!d.periodicDamage&&!d.periodicHeal&&!d.manaPer5&&!d.manaPerAbsorbMilli&&!d.meleeHastePct&&
            !d.periodicHealMaxHealthPct&&!d.triggeredAuraSpellId&&!d.meleeSpecialProfile&&!d.clearcastingProfile&&
            !d.chargedCostPct&&!d.buffDamageDonePct&&!d.buffTimedSpellMods&&!d.spellModCharges&&
            d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&d.spellFamily==5&&
            mod.active&&!mod.anyDirection&&mod.percentage&&mod.operation==22&&mod.amount==int32_t(rank*3)&&
            mod.mask==std::array<uint32_t,3>{4,0,0}&&!d.passiveCastModifiers[1].active&&!d.passiveCastModifiers[2].active&&
            p.effect==LocalProcEffect::CastAtEnemy&&p.spellId==18118&&p.amount==1&&
            p.flags==87376&&p.chance==rank*50&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            !p.spellTypeMask&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&p.triggerSpellFamily==5&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{0,0x800000,0};
    }
    if(d.talentId==129) { // 4.556 Improved Hamstring
        constexpr std::array<uint32_t,3> parents{12289,12668,23695};
        const auto pi=std::find(parents.begin(),parents.end(),d.id);
        if(pi==parents.end())return false;
        const unsigned rank=unsigned(pi-parents.begin())+1;
        return d.allowableClasses==1&&d.buffSelfOnly&&d.maxAuraStacks==1&&!d.buffHealth&&!d.buffArmor&&!d.buffAbsorb&&!d.damage&&
            !d.heal&&!d.periodicDamage&&!d.periodicHeal&&!d.manaPer5&&!d.manaPerAbsorbMilli&&!d.meleeHastePct&&
            !d.periodicHealMaxHealthPct&&!d.triggeredAuraSpellId&&!d.meleeSpecialProfile&&!d.clearcastingProfile&&
            !d.chargedCostPct&&!d.buffDamageDonePct&&!d.buffTimedSpellMods&&!d.spellModCharges&&
            d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&
            p.effect==LocalProcEffect::CastAtEnemy&&p.spellId==23694&&p.amount==1&&
            p.flags==87376&&p.chance==rank*5&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            !p.spellTypeMask&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&p.triggerSpellFamily==4&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{2,0,0};
    }
    if(d.talentId==1850||d.procParentTalentId==1850) { // 4.555 Hot Streak
        constexpr std::array<uint32_t,3> parents{44445,44446,44448},amounts{33,66,100};
        if(d.allowableClasses!=128||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.buffDamageDonePct)return false;
        if(d.talentId==1850) {
            const auto pi=std::find(parents.begin(),parents.end(),d.id);
            if(pi==parents.end())return false;
            const unsigned rank=unsigned(pi-parents.begin())+1;
            return d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&!d.buffTimedSpellMods&&
                !d.spellModCharges&&p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==48108&&p.amount==amounts[rank-1]&&
                p.flags==65536&&p.chance==100&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
                !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
                p.schoolMask==4&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
                p.spellTypeMask==1&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
                !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
                !p.requiredForms&&!p.triggerSchoolMask&&p.triggerSpellFamily==3&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{19,69632,0};
        }
        const LocalSpellDefinition empty;
        const auto& mod=d.passiveCastModifiers[0];
        return d.id==48108&&!d.passive&&d.triggeredOnly&&d.durationMs==10000&&!d.talentId&&d.buffTimedSpellMods&&
            d.spellModCharges==1&&d.spellModCastPhase&&!d.spellModMagic&&d.spellModChargeMask==std::array<uint32_t,3>{}&&
            mod.active&&mod.anyDirection&&mod.operation==10&&mod.percentage&&mod.amount==-100&&
            mod.mask==std::array<uint32_t,3>{4194304,0,0}&&!d.passiveCastModifiers[1].active&&!d.passiveCastModifiers[2].active&&
            d.schoolMask==1&&d.spellFamily==3&&d.spellFamilyFlags==std::array<uint32_t,3>{}&&
            p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==1871||d.procParentTalentId==1871) { // 4.554 Sword and Board
        constexpr std::array<uint32_t,3> parents{46951,46952,46953};
        if(d.allowableClasses!=1||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.buffDamageDonePct)return false;
        if(d.talentId==1871) {
            const auto pi=std::find(parents.begin(),parents.end(),d.id);
            if(pi==parents.end())return false;
            const unsigned rank=unsigned(pi-parents.begin())+1;
            const auto& crit=d.passiveCastModifiers[0];
            return d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&!d.buffTimedSpellMods&&
                d.spellFamily==4&&crit.active&&!crit.anyDirection&&!crit.percentage&&crit.operation==7&&crit.amount==int32_t(rank*5)&&
                crit.mask==std::array<uint32_t,3>{0,64,0}&&!d.passiveCastModifiers[1].active&&!d.passiveCastModifiers[2].active&&
                !d.spellModCharges&&p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==50227&&p.amount==100&&
                p.flags==16&&p.chance==rank*10&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
                !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
                p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
                !p.spellTypeMask&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
                !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
                !p.requiredForms&&!p.triggerSchoolMask&&p.triggerSpellFamily==4&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{1024,64,0};
        }
        const LocalSpellDefinition empty;
        const auto& cost=d.passiveCastModifiers[0];
        return d.id==50227&&!d.passive&&d.triggeredOnly&&d.durationMs==5000&&!d.talentId&&d.buffTimedSpellMods&&
            d.spellModCharges==1&&!d.spellModCastPhase&&!d.spellModMagic&&d.spellModChargeMask==std::array<uint32_t,3>{}&&
            cost.active&&cost.anyDirection&&cost.operation==14&&cost.percentage&&cost.amount==-100&&
            cost.mask==std::array<uint32_t,3>{0,512,0}&&!d.passiveCastModifiers[1].active&&!d.passiveCastModifiers[2].active&&
            d.schoolMask==1&&d.spellFamily==4&&d.spellFamilyFlags==std::array<uint32_t,3>{}&&
            p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==1854||d.procParentTalentId==1854) { // 4.553 Brain Freeze
        constexpr std::array<uint32_t,3> parents{44546,44548,44549};
        if(d.allowableClasses!=128||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.buffDamageDonePct)return false;
        if(d.talentId==1854) {
            const auto pi=std::find(parents.begin(),parents.end(),d.id);
            if(pi==parents.end())return false;
            const unsigned rank=unsigned(pi-parents.begin())+1;
            return d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&!d.buffTimedSpellMods&&
                !d.spellModCharges&&p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==57761&&p.amount==100&&
                p.flags==69632&&p.chance==rank*5&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
                !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
                p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
                !p.spellTypeMask&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
                !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
                !p.requiredForms&&!p.triggerSchoolMask&&p.triggerSpellFamily==3&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{736,4096,0};
        }
        const LocalSpellDefinition empty;
        const auto& cost=d.passiveCastModifiers[0];const auto& cast=d.passiveCastModifiers[1];
        constexpr std::array<uint32_t,3> mask{1,4096,0};
        return d.id==57761&&!d.passive&&d.triggeredOnly&&d.durationMs==15000&&!d.talentId&&d.buffTimedSpellMods&&d.dispelType==1&&
            d.spellModCharges==1&&d.spellModCastPhase&&!d.spellModMagic&&d.spellModChargeMask==std::array<uint32_t,3>{}&&
            cost.active&&cost.anyDirection&&cost.operation==14&&cost.percentage&&cost.amount==-1000&&cost.mask==mask&&
            cast.active&&cast.anyDirection&&cast.operation==10&&cast.percentage&&cast.amount==-100000&&cast.mask==mask&&
            !d.passiveCastModifiers[2].active&&d.schoolMask==16&&d.spellFamily==3&&d.spellFamilyFlags==std::array<uint32_t,3>{0,2,8}&&
            p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==1888||d.procParentTalentId==1888) { // 4.552 Backdraft
        constexpr std::array<uint32_t,3> parents{47258,47259,47260},children{54274,54276,54277};
        if(d.allowableClasses!=256||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.buffDamageDonePct)return false;
        if(d.talentId==1888) {
            const auto pi=std::find(parents.begin(),parents.end(),d.id);
            if(pi==parents.end())return false;
            const unsigned rank=unsigned(pi-parents.begin())+1;
            return d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&!d.buffTimedSpellMods&&
                !d.spellModCharges&&p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==children[rank-1]&&p.amount==rank*10&&
                p.flags==(rank==1?69632u:65536u)&&p.chance==100&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
                !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
                p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
                !p.spellTypeMask&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
                !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
                !p.requiredForms&&!p.triggerSchoolMask&&p.triggerSpellFamily==5&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{0,0x800000,0};
        }
        const auto ci=std::find(children.begin(),children.end(),d.id);
        if(ci==children.end())return false;
        const unsigned rank=unsigned(ci-children.begin())+1;
        const LocalSpellDefinition empty;
        const std::array<uint32_t,3> mask{rank==1?293u:357u,200896,0};
        const auto& cast=d.passiveCastModifiers[0];const auto& gcd=d.passiveCastModifiers[1];
        return !d.passive&&d.triggeredOnly&&d.durationMs==15000&&!d.talentId&&d.buffTimedSpellMods&&d.dispelType==1&&
            d.spellModCharges==3&&d.spellModCastPhase==(rank==3)&&d.spellModMagic==(rank!=3)&&
            d.spellModChargeMask==(rank==3?std::array<uint32_t,3>{357,131264,0}:std::array<uint32_t,3>{})&&
            cast.active&&cast.anyDirection&&cast.operation==10&&cast.percentage&&cast.amount==-int32_t(rank*10)&&cast.mask==mask&&
            gcd.active&&gcd.anyDirection&&gcd.operation==21&&gcd.percentage&&gcd.amount==-int32_t(rank*10)&&gcd.mask==mask&&
            !d.passiveCastModifiers[2].active&&d.schoolMask==1&&d.spellFamily==5&&d.spellFamilyFlags==std::array<uint32_t,3>{}&&
            p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==2133||d.procParentTalentId==2133) { // 4.551 Improved Steady Shot
        constexpr std::array<uint32_t,3> parents{53221,53222,53224};
        const auto pi=std::find(parents.begin(),parents.end(),d.id);
        if(d.allowableClasses!=4||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.buffDamageDonePct)return false;
        if(d.talentId==2133) {
            if(pi==parents.end())return false;
            const unsigned rank=unsigned(pi-parents.begin())+1;
            return d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&!d.buffTimedSpellMods&&
                !d.spellModCharges&&p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==53220&&p.amount==15&&
                p.flags==320&&p.chance==rank*5&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
                !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
                p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
                !p.spellTypeMask&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
                !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
                !p.requiredForms&&!p.triggerSchoolMask&&p.triggerSpellFamily==9&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{0,1,0};
        }
        const LocalSpellDefinition empty;
        const auto& dmg=d.passiveCastModifiers[0];const auto& cost=d.passiveCastModifiers[1];
        return d.id==53220&&!d.passive&&d.triggeredOnly&&d.durationMs==12000&&!d.talentId&&d.buffTimedSpellMods&&
            d.spellModCharges==1&&!d.spellModCastPhase&&dmg.active&&dmg.anyDirection&&dmg.operation==0&&dmg.percentage&&dmg.amount==15&&
            dmg.mask==std::array<uint32_t,3>{133120,0,1}&&cost.active&&cost.anyDirection&&cost.operation==14&&cost.percentage&&
            cost.amount==-20&&cost.mask==std::array<uint32_t,3>{133120,0,1}&&!d.passiveCastModifiers[2].active&&
            d.schoolMask==1&&d.spellFamily==9&&d.spellFamilyFlags==std::array<uint32_t,3>{}&&
            p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==1866||d.procParentTalentId==1866) { // 4.550 Bloodsurge
        constexpr std::array<uint32_t,3> parents{46913,46914,46915};
        const auto pi=std::find(parents.begin(),parents.end(),d.id);
        if(d.allowableClasses!=1||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.buffDamageDonePct)return false;
        if(d.talentId==1866) {
            if(pi==parents.end())return false;
            const unsigned rank=unsigned(pi-parents.begin())+1;
            return d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&!d.buffTimedSpellMods&&
                !d.spellModCharges&&p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==46916&&p.amount==100&&
                p.flags==16&&p.chance==(rank==1?7u:rank==2?13u:20u)&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
                !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
                p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
                !p.spellTypeMask&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
                !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
                !p.requiredForms&&!p.triggerSchoolMask&&p.triggerSpellFamily==4&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{64,1028,0};
        }
        const LocalSpellDefinition empty;
        const auto& mod=d.passiveCastModifiers[0];
        return d.id==46916&&!d.passive&&d.triggeredOnly&&d.durationMs==5000&&!d.talentId&&d.buffTimedSpellMods&&
            d.spellModCharges==1&&d.spellModCastPhase&&mod.active&&mod.anyDirection&&mod.operation==10&&mod.percentage&&
            mod.amount==-100&&mod.mask==std::array<uint32_t,3>{2097152,0,0}&&!d.passiveCastModifiers[1].active&&
            !d.passiveCastModifiers[2].active&&d.schoolMask==1&&d.spellFamily==4&&d.spellFamilyFlags==std::array<uint32_t,3>{0,16777216,0}&&
            p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==1817||d.procParentTalentId==1817) { // 4.549 Backlash
        constexpr std::array<uint32_t,3> parents{34935,34938,34939};
        const auto pi=std::find(parents.begin(),parents.end(),d.id);
        if(d.allowableClasses!=256||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.buffDamageDonePct)return false;
        if(d.talentId==1817) {
            if(pi==parents.end())return false;
            const unsigned rank=unsigned(pi-parents.begin())+1;
            return d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&!d.buffTimedSpellMods&&
                !d.spellModCharges&&d.passiveSpellCritPct==rank&&
                p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==34936&&p.amount==100&&
                p.flags==680&&p.chance==(rank==1?8u:rank==2?16u:25u)&&!p.charges&&p.cooldownMs==8000&&!p.ppm&&!p.allowTriggered&&
                !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
                p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
                p.spellTypeMask==1&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical|LocalProcHitAbsorb)&&p.phaseMask==LocalProcPhaseHit&&
                !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
                !p.requiredForms&&!p.triggerSchoolMask&&!p.triggerSpellFamily&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{};
        }
        const LocalSpellDefinition empty;
        const auto& mod=d.passiveCastModifiers[0];
        return d.id==34936&&!d.passive&&d.triggeredOnly&&d.durationMs==8000&&!d.talentId&&d.buffTimedSpellMods&&
            d.spellModCharges==1&&d.spellModCastPhase&&!d.passiveSpellCritPct&&
            mod.active&&mod.anyDirection&&mod.operation==10&&mod.percentage&&mod.amount==-100&&
            mod.mask==std::array<uint32_t,3>{1,64,0}&&!d.passiveCastModifiers[1].active&&!d.passiveCastModifiers[2].active&&
            d.schoolMask==4&&d.spellFamily==5&&d.spellFamilyFlags==std::array<uint32_t,3>{}&&
            p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==1745||d.procParentTalentId==1745) { // 4.543 Light's Grace
        constexpr std::array<uint32_t,3> parents{31833,31835,31836};
        const auto pi=std::find(parents.begin(),parents.end(),d.id);
        if(d.allowableClasses!=2||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.spellModCharges||d.buffDamageDonePct)return false;
        if(d.talentId==1745) {
            if(pi==parents.end())return false;
            const unsigned rank=unsigned(pi-parents.begin())+1;
            return d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&!d.buffTimedSpellMods&&
                p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==31834&&p.amount==500&&
                p.flags==16384&&p.chance==(rank==3?100u:rank*33u)&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
                !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
                p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
                !p.spellTypeMask&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
                !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
                !p.requiredForms&&!p.triggerSchoolMask&&p.triggerSpellFamily==10&&
                p.triggerSpellFamilyFlags==std::array<uint32_t,3>{0x80000000u,0,0};
        }
        const LocalSpellDefinition empty;
        const auto& mod=d.passiveCastModifiers[0];
        return d.id==31834&&!d.passive&&d.triggeredOnly&&d.durationMs==15000&&!d.talentId&&d.buffTimedSpellMods&&
            mod.active&&mod.anyDirection&&mod.operation==10&&!mod.percentage&&mod.amount==-500&&
            mod.mask==std::array<uint32_t,3>{0x80000000u,0,0}&&!d.passiveCastModifiers[1].active&&!d.passiveCastModifiers[2].active&&
            d.schoolMask==2&&d.spellFamily==10&&d.spellFamilyFlags==std::array<uint32_t,3>{0,0x80004000u,0}&&
            p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==1765||d.procParentTalentId==1765) { // 4.542 Blessed Resilience
        constexpr std::array<uint32_t,3> parents{33142,33145,33146};
        const auto pi=std::find(parents.begin(),parents.end(),d.id);
        if(d.allowableClasses!=16||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.spellModCharges||d.buffDamageDonePct)return false;
        if(d.talentId==1765) {
            if(pi==parents.end())return false;
            const unsigned rank=unsigned(pi-parents.begin())+1;
            return d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&
                !d.buffAttackerCritReductionPct&&d.passiveHealingDonePct==rank&&
                p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==33143&&p.amount==100&&
                p.flags==664232&&p.chance==rank*20&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
                !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
                p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
                p.spellTypeMask==1&&p.hitMask==LocalProcHitCritical&&p.phaseMask==LocalProcPhaseHit&&
                !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
                !p.requiredForms&&!p.triggerSchoolMask&&!p.triggerSpellFamily&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{};
        }
        const LocalSpellDefinition empty;
        return d.id==33143&&!d.passive&&d.triggeredOnly&&d.durationMs==6000&&!d.talentId&&d.buffAttackerCritReductionPct==100&&
            !d.passiveHealingDonePct&&d.schoolMask==2&&d.spellFamily==6&&d.spellFamilyFlags==std::array<uint32_t,3>{0,4096,0}&&
            p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==1858||d.procParentTalentId==1858) { // 4.541 Focused Will
        constexpr std::array<uint32_t,3> parents{45234,45243,45244},children{45237,45241,45242};
        const auto pi=std::find(parents.begin(),parents.end(),d.id),ci=std::find(children.begin(),children.end(),d.id);
        const unsigned rank=pi!=parents.end()?unsigned(pi-parents.begin())+1:ci!=children.end()?unsigned(ci-children.begin())+1:0u;
        if(!rank||d.allowableClasses!=16||!d.buffSelfOnly||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.spellModCharges||d.buffDamageDonePct)return false;
        if(d.talentId==1858)return pi!=parents.end()&&d.passive&&!d.triggeredOnly&&!d.durationMs&&d.maxAuraStacks==1&&
            !d.procParentTalentId&&d.talentRank==rank&&!d.buffDamageTakenPct&&!d.buffHealingTakenPct&&d.passiveSpellCritPct==rank&&
            p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==children[rank-1]&&p.amount==rank+1&&
            p.flags==139944&&p.chance==100&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            p.spellTypeMask==1&&p.hitMask==LocalProcHitCritical&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&!p.triggerSpellFamily&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{};
        const LocalSpellDefinition empty;
        return ci!=children.end()&&!d.passive&&d.triggeredOnly&&d.durationMs==8000&&d.maxAuraStacks==3&&!d.talentId&&
            d.buffDamageTakenPct==-int32_t(rank)-1&&d.buffHealingTakenPct==int32_t(rank)+2&&d.schoolMask==2&&d.spellFamily==6&&
            !d.passiveSpellCritPct&&d.spellFamilyFlags==std::array<uint32_t,3>{0,4096,1024}&&
            p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==1790||d.procParentTalentId==1790) { // 4.540 Natural Perfection
        constexpr std::array<uint32_t,3> parents{33881,33882,33883},children{45281,45282,45283};
        const auto pi=std::find(parents.begin(),parents.end(),d.id),ci=std::find(children.begin(),children.end(),d.id);
        const unsigned rank=pi!=parents.end()?unsigned(pi-parents.begin())+1:ci!=children.end()?unsigned(ci-children.begin())+1:0u;
        if(!rank||d.allowableClasses!=1024||!d.buffSelfOnly||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.spellModCharges||d.buffDamageDonePct)return false;
        if(d.talentId==1790)return pi!=parents.end()&&d.passive&&!d.triggeredOnly&&!d.durationMs&&d.maxAuraStacks==1&&
            !d.procParentTalentId&&d.talentRank==rank&&!d.buffDamageTakenPct&&d.passiveSpellCritPct==rank&&
            p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==children[rank-1]&&p.amount==rank+1&&
            p.flags==664232&&p.chance==100&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            p.spellTypeMask==1&&p.hitMask==LocalProcHitCritical&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&!p.triggerSpellFamily&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{};
        const LocalSpellDefinition empty;
        return ci!=children.end()&&!d.passive&&d.triggeredOnly&&d.durationMs==8000&&d.maxAuraStacks==3&&!d.talentId&&
            d.buffDamageTakenPct==-int32_t(rank)-1&&d.schoolMask==1&&d.spellFamily==7&&!d.passiveSpellCritPct&&
            d.spellFamilyFlags==std::array<uint32_t,3>{0,2097152,0}&&p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==1402||d.procParentTalentId==1402) { // 4.539 Vengeance
        constexpr std::array<uint32_t,3> parents{20049,20056,20057},children{20050,20052,20053};
        const auto pi=std::find(parents.begin(),parents.end(),d.id),ci=std::find(children.begin(),children.end(),d.id);
        const unsigned rank=pi!=parents.end()?unsigned(pi-parents.begin())+1:ci!=children.end()?unsigned(ci-children.begin())+1:0u;
        if(!rank||d.allowableClasses!=2||!d.buffSelfOnly||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.spellModCharges||d.physicalDamageDonePct)return false;
        if(d.talentId==1402)return pi!=parents.end()&&d.passive&&!d.triggeredOnly&&!d.durationMs&&d.maxAuraStacks==1&&
            !d.procParentTalentId&&d.talentRank==rank&&!d.buffDamageDonePct&&
            p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==children[rank-1]&&p.amount==rank&&
            p.flags==69972&&p.chance==100&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            p.spellTypeMask==1&&p.hitMask==LocalProcHitCritical&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&!p.triggerSpellFamily&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{};
        const LocalSpellDefinition empty;
        return ci!=children.end()&&!d.passive&&d.triggeredOnly&&d.durationMs==30000&&d.maxAuraStacks==3&&!d.talentId&&
            d.buffDamageDonePct==int16_t(rank)&&d.buffDamageDoneMask==3&&d.schoolMask==1&&d.spellFamily==10&&
            d.spellFamilyFlags==std::array<uint32_t,3>{0,0x80004000u,0}&&p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==1944||d.procParentTalentId==1944) { // 4.538 Bloody Vengeance
        constexpr std::array<uint32_t,3> parents{48988,49503,49504},children{50447,50448,50449};
        const auto pi=std::find(parents.begin(),parents.end(),d.id),ci=std::find(children.begin(),children.end(),d.id);
        const unsigned rank=pi!=parents.end()?unsigned(pi-parents.begin())+1:ci!=children.end()?unsigned(ci-children.begin())+1:0u;
        if(!rank||d.allowableClasses!=32||!d.buffSelfOnly||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.spellModCharges||d.physicalDamageDonePct)return false;
        if(d.talentId==1944)return pi!=parents.end()&&d.passive&&!d.triggeredOnly&&!d.durationMs&&d.maxAuraStacks==1&&
            !d.procParentTalentId&&d.talentRank==rank&&!d.buffDamageDonePct&&
            p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==children[rank-1]&&p.amount==rank&&
            p.flags==69972&&p.chance==100&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            p.spellTypeMask==1&&p.hitMask==LocalProcHitCritical&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&!p.triggerSpellFamily&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{};
        const LocalSpellDefinition empty;
        return ci!=children.end()&&!d.passive&&d.triggeredOnly&&d.durationMs==30000&&d.maxAuraStacks==3&&!d.talentId&&
            d.buffDamageDonePct==int16_t(rank)&&d.buffDamageDoneMask==1&&d.schoolMask==1&&d.spellFamily==10&&
            d.spellFamilyFlags==std::array<uint32_t,3>{}&&p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==986||d.procParentTalentId==986) { // 4.537 Pyroclasm
        constexpr std::array<uint32_t,3> parents{18096,18073,63245},children{18093,63243,63244};
        const auto pi=std::find(parents.begin(),parents.end(),d.id),ci=std::find(children.begin(),children.end(),d.id);
        const unsigned rank=pi!=parents.end()?unsigned(pi-parents.begin())+1:ci!=children.end()?unsigned(ci-children.begin())+1:0u;
        if(!rank||d.allowableClasses!=256||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.spellModCharges||d.physicalDamageDonePct)return false;
        if(d.talentId==986)return pi!=parents.end()&&d.passive&&!d.triggeredOnly&&!d.durationMs&&
            !d.procParentTalentId&&d.talentRank==rank&&!d.buffDamageDonePct&&
            p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==children[rank-1]&&p.amount==rank*2&&
            p.flags==65536&&p.chance==100&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            !p.spellTypeMask&&p.hitMask==LocalProcHitCritical&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&p.triggerSpellFamily==5&&
            p.triggerSpellFamilyFlags==std::array<uint32_t,3>{256,8388608,0};
        const LocalSpellDefinition empty;
        return ci!=children.end()&&!d.passive&&d.triggeredOnly&&d.durationMs==10000&&!d.talentId&&
            d.buffDamageDonePct==int16_t(rank*2)&&d.buffDamageDoneMask==36&&d.schoolMask==4&&!d.spellFamily&&
            p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==1768||d.procParentTalentId==1768) { // 4.536 Holy Concentration
        constexpr std::array<uint32_t,3> parents{34753,34859,34860},children{34754,63724,63725},pcts{16,32,50};
        const auto pi=std::find(parents.begin(),parents.end(),d.id),ci=std::find(children.begin(),children.end(),d.id);
        const unsigned rank=pi!=parents.end()?unsigned(pi-parents.begin())+1:ci!=children.end()?unsigned(ci-children.begin())+1:0u;
        if(!rank||d.allowableClasses!=16||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.spellModCharges||d.buffManaRegenInterruptPct)return false;
        if(d.talentId==1768)return pi!=parents.end()&&d.passive&&!d.triggeredOnly&&!d.durationMs&&
            !d.procParentTalentId&&d.talentRank==rank&&!d.buffManaSpiritRegenPct&&
            p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==children[rank-1]&&p.amount==pcts[rank-1]&&
            p.flags==16384&&p.chance==100&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
            p.attributesMask==LocalProcTriggeredCanProc&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            !p.spellTypeMask&&p.hitMask==LocalProcHitCritical&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&p.triggerSpellFamily==6&&
            p.triggerSpellFamilyFlags==std::array<uint32_t,3>{6144,4,4096};
        const LocalSpellDefinition empty;
        return ci!=children.end()&&!d.passive&&d.triggeredOnly&&d.durationMs==8000&&!d.talentId&&
            d.buffManaSpiritRegenPct==pcts[rank-1]&&d.schoolMask==2&&d.spellFamily==6&&
            d.spellFamilyFlags==std::array<uint32_t,3>{0,512,1024}&&p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==2285||d.procParentTalentId==2285) { // 4.535 Desolation
        constexpr std::array<uint32_t,5> parents{66799,66814,66815,66816,66817},children{63583,66800,66801,66802,66803};
        const auto pi=std::find(parents.begin(),parents.end(),d.id),ci=std::find(children.begin(),children.end(),d.id);
        const unsigned rank=pi!=parents.end()?unsigned(pi-parents.begin())+1:ci!=children.end()?unsigned(ci-children.begin())+1:0u;
        if(!rank||d.allowableClasses!=32||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.spellModCharges||d.physicalDamageDonePct)return false;
        if(d.talentId==2285)return pi!=parents.end()&&d.passive&&!d.triggeredOnly&&!d.durationMs&&
            !d.procParentTalentId&&d.talentRank==rank&&!d.buffDamageDonePct&&
            p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==children[rank-1]&&p.amount==rank&&
            p.flags==16&&p.chance==100&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            !p.spellTypeMask&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&p.triggerSpellFamily==15&&
            p.triggerSpellFamilyFlags==std::array<uint32_t,3>{0x400000,0,0};
        const LocalSpellDefinition empty;
        return ci!=children.end()&&!d.passive&&d.triggeredOnly&&d.durationMs==20000&&!d.talentId&&
            d.buffDamageDonePct==int16_t(rank)&&d.buffDamageDoneMask==127&&d.schoolMask==32&&d.spellFamily==15&&
            d.spellFamilyFlags==std::array<uint32_t,3>{}&&p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==1813||d.procParentTalentId==1813) { // 4.534 Master Tactician
        constexpr std::array<uint32_t,5> parents{34506,34507,34508,34838,34839},children{34833,34834,34835,34836,34837};
        const auto pi=std::find(parents.begin(),parents.end(),d.id),ci=std::find(children.begin(),children.end(),d.id);
        const unsigned rank=pi!=parents.end()?unsigned(pi-parents.begin())+1:ci!=children.end()?unsigned(ci-children.begin())+1:0u;
        if(!rank||d.allowableClasses!=4||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.spellModCharges||d.requiredItemClass>=0)return false;
        if(d.talentId==1813)return pi!=parents.end()&&d.passive&&!d.triggeredOnly&&!d.durationMs&&
            !d.procParentTalentId&&d.talentRank==rank&&!d.passiveMeleeCritPct&&
            p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==children[rank-1]&&p.amount==rank*2&&
            p.flags==320&&p.chance==10&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            p.spellTypeMask==7&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&p.triggerSpellFamily==9&&
            p.triggerSpellFamilyFlags==std::array<uint32_t,3>{522819,129,0};
        const LocalSpellDefinition empty;
        return ci!=children.end()&&!d.passive&&d.triggeredOnly&&d.durationMs==8000&&!d.talentId&&
            d.passiveMeleeCritPct==rank*2&&d.schoolMask==64&&d.spellFamily==9&&
            d.spellFamilyFlags==std::array<uint32_t,3>{}&&p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==1878||d.procParentTalentId==1878) { // 4.533 Eradication
        constexpr std::array<uint32_t,3> parents{47195,47196,47197},children{64368,64370,64371},pcts{6,12,20};
        const auto pi=std::find(parents.begin(),parents.end(),d.id),ci=std::find(children.begin(),children.end(),d.id);
        const unsigned rank=pi!=parents.end()?unsigned(pi-parents.begin())+1:ci!=children.end()?unsigned(ci-children.begin())+1:0u;
        if(!rank||d.allowableClasses!=256||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.spellModCharges)return false;
        if(d.talentId==1878)return pi!=parents.end()&&d.passive&&!d.triggeredOnly&&!d.durationMs&&
            !d.procParentTalentId&&d.talentRank==rank&&!d.buffCastSpeedPct&&
            p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==children[rank-1]&&p.amount==pcts[rank-1]&&
            p.flags==262144&&p.chance==6&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            !p.spellTypeMask&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&p.triggerSpellFamily==5&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{2,0,0};
        const LocalSpellDefinition empty;
        return ci!=children.end()&&!d.passive&&d.triggeredOnly&&d.durationMs==10000&&!d.talentId&&
            d.buffCastSpeedPct==int16_t(pcts[rank-1])&&d.schoolMask==32&&d.spellFamily==5&&
            d.spellFamilyFlags==std::array<uint32_t,3>{}&&p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==2231||d.procParentTalentId==2231) { // 4.532 Wrecking Crew
        constexpr std::array<uint32_t,5> parents{46867,56611,56612,56613,56614},children{57518,57519,57520,57521,57522};
        const auto pi=std::find(parents.begin(),parents.end(),d.id),ci=std::find(children.begin(),children.end(),d.id);
        const unsigned rank=pi!=parents.end()?unsigned(pi-parents.begin())+1:ci!=children.end()?unsigned(ci-children.begin())+1:0u;
        if(!rank||d.allowableClasses!=1||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.spellModCharges||d.physicalDamageDonePct)return false;
        if(d.talentId==2231)return pi!=parents.end()&&d.passive&&!d.triggeredOnly&&!d.durationMs&&
            !d.procParentTalentId&&d.talentRank==rank&&!d.buffDamageDonePct&&
            p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==children[rank-1]&&p.amount==rank*2&&
            p.flags==20&&p.chance==100&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            p.spellTypeMask==1&&p.hitMask==LocalProcHitCritical&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&!p.triggerSpellFamily&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{};
        const LocalSpellDefinition empty;
        return ci!=children.end()&&!d.passive&&d.triggeredOnly&&d.durationMs==12000&&!d.talentId&&
            d.buffDamageDonePct==int16_t(rank*2)&&d.buffDamageDoneMask==1&&d.schoolMask==1&&!d.spellFamily&&
            p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==789||d.procParentTalentId==789) { // 4.531 Nature's Grace
        constexpr std::array<uint32_t,3> parents{16880,61345,61346};
        const auto pi=std::find(parents.begin(),parents.end(),d.id);
        if(d.allowableClasses!=1024||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.spellModCharges)return false;
        if(d.talentId==789) {
            if(pi==parents.end())return false;
            const unsigned rank=unsigned(pi-parents.begin())+1;
            return d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentRank==rank&&!d.buffCastSpeedPct&&
                p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==16886&&p.amount==20&&
                p.flags==87376&&p.chance==(rank==3?100u:rank*33u)&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
                !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
                p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
                !p.spellTypeMask&&p.hitMask==LocalProcHitCritical&&p.phaseMask==3&&
                !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
                !p.requiredForms&&p.triggerSchoolMask==72&&p.triggerSpellFamily==7&&
                p.triggerSpellFamilyFlags==std::array<uint32_t,3>{103,58720258,0};
        }
        const LocalSpellDefinition empty;
        return d.id==16886&&!d.passive&&d.triggeredOnly&&d.durationMs==3000&&!d.talentId&&d.buffCastSpeedPct==20&&
            d.schoolMask==8&&d.spellFamily==7&&d.spellFamilyFlags==std::array<uint32_t,3>{0,2097152,0}&&
            p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==155||d.procParentTalentId==155) { // 4.530 Enrage
        constexpr std::array<uint32_t,5> parents{12317,13045,13046,13047,13048},children{12880,14201,14202,14203,14204};
        const auto pi=std::find(parents.begin(),parents.end(),d.id),ci=std::find(children.begin(),children.end(),d.id);
        const unsigned rank=pi!=parents.end()?unsigned(pi-parents.begin())+1:ci!=children.end()?unsigned(ci-children.begin())+1:0u;
        if(!rank||d.allowableClasses!=1||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.spellModCharges||d.physicalDamageDonePct)return false;
        if(d.talentId==155)return pi!=parents.end()&&d.passive&&!d.triggeredOnly&&!d.durationMs&&
            !d.procParentTalentId&&d.talentRank==rank&&!d.buffDamageDonePct&&
            p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==children[rank-1]&&p.amount==rank*2&&
            p.flags==139944&&p.chance==30&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
            !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            p.spellTypeMask==1&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&!p.triggerSpellFamily&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{};
        const LocalSpellDefinition empty;
        return ci!=children.end()&&!d.passive&&d.triggeredOnly&&d.durationMs==12000&&!d.talentId&&
            d.buffDamageDonePct==int16_t(rank*2)&&d.buffDamageDoneMask==1&&d.schoolMask==1&&!d.spellFamily&&
            p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==2027||d.procParentTalentId==2027) { // 4.529 Improved Spirit Tap
        const unsigned rank=d.id==15337||d.id==49694?1u:d.id==15338||d.id==59000?2u:0u;
        if(!rank||d.allowableClasses!=16||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct||d.spellModCharges)return false;
        if(d.talentId==2027)return (d.id==15337||d.id==15338)&&d.passive&&!d.triggeredOnly&&!d.durationMs&&
            !d.procParentTalentId&&d.talentRank==rank&&d.buffStatPctEach==std::array<int8_t,5>{}&&!d.buffManaRegenInterruptPct&&
            p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==(rank==1?49694u:59000u)&&p.amount==rank*5&&
            p.flags==65536&&p.chance==100&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
            p.attributesMask==LocalProcTriggeredCanProc&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            p.spellTypeMask==1&&p.hitMask==LocalProcHitCritical&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&p.triggerSpellFamily==6&&
            p.triggerSpellFamilyFlags==std::array<uint32_t,3>{0x802000,2,0};
        const LocalSpellDefinition empty;
        return (d.id==49694||d.id==59000)&&!d.passive&&d.triggeredOnly&&d.durationMs==8000&&!d.talentId&&
            d.buffStatPctEach==std::array<int8_t,5>{0,0,0,0,int8_t(rank*5)}&&d.buffManaRegenInterruptPct==(rank==1?17:33)&&
            d.schoolMask==32&&d.spellFamily==6&&d.spellFamilyFlags==std::array<uint32_t,3>{0,4096,1024}&&
            p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.talentId==272||d.procParentTalentId==272) { // 4.528 Remorseless Attacks
        if(d.allowableClasses!=8||!d.buffSelfOnly)return false;
        if(d.talentId==272)return (d.id==14144||d.id==14148)&&d.talentRank==(d.id==14144?1u:2u)&&d.passive&&!d.triggeredOnly&&
            !d.durationMs&&!d.procParentTalentId&&!d.spellModCharges&&
            p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==(d.id==14144?14143u:14149u)&&p.amount==1&&p.flags==2&&
            p.chance==100&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
            p.attributesMask==LocalProcRequireXpOrHonor&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            p.spellTypeMask==7&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&!p.triggerSpellFamily&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{};
        // The child is Cold Blood's shape: one spellmod charge, no proc parent of its own.
        LocalSpellDefinition free=d;free.procParentTalentId=0;
        return (d.id==14143||d.id==14149)&&!d.passive&&d.triggeredOnly&&d.durationMs==20000&&d.spellModCharges==1&&
            !d.spellModCastPhase&&d.spellFamily==8&&!d.talentId&&validLocalProcDefinition(free,p);
    }
    constexpr std::array<uint32_t,3> spiritTapParents{15270,15335,15336};
    const auto spiritTapParent=std::find(spiritTapParents.begin(),spiritTapParents.end(),d.id);
    if(d.id==15271||spiritTapParent!=spiritTapParents.end()) { // 4.527 Spirit Tap
        if(d.allowableClasses!=16||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.periodicHealMaxHealthPct||d.triggeredAuraSpellId||d.meleeSpecialProfile||
           d.clearcastingProfile||d.chargedCostPct)return false;
        if(spiritTapParent!=spiritTapParents.end()) {
            const unsigned rank=unsigned(spiritTapParent-spiritTapParents.begin())+1;
            return d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.procParentTalentId&&d.talentId==465&&
                d.talentRank==rank&&d.buffStatPctEach==std::array<int8_t,5>{}&&!d.buffManaRegenInterruptPct&&
                p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==15271&&p.amount==100&&p.flags==2&&
                p.chance==(rank==3?100u:rank*33u)&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
                p.attributesMask==LocalProcRequireXpOrHonor&&!p.disableEffectsMask&&p.sourceEffectMask==1&&
                p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
                p.spellTypeMask==7&&p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&
                !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
                !p.requiredForms&&!p.triggerSchoolMask&&!p.triggerSpellFamily&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{};
        }
        const LocalSpellDefinition empty;
        return !d.passive&&d.triggeredOnly&&d.durationMs==15000&&d.procParentTalentId==465&&
            d.buffStatPctEach==std::array<int8_t,5>{0,0,0,0,100}&&d.buffManaRegenInterruptPct==83&&
            d.schoolMask==32&&d.spellFamily==6&&d.spellFamilyFlags==std::array<uint32_t,3>{0,4096,1024}&&
            p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    constexpr std::array<uint32_t,3> bloodParents{16487,16489,16492},bloodChildren{16488,16490,16491};
    const auto bloodParent=std::find(bloodParents.begin(),bloodParents.end(),d.id);
    if(d.periodicHealMaxHealthPct||bloodParent!=bloodParents.end()) {
        const bool parent=bloodParent!=bloodParents.end();
        const auto child=std::find(bloodChildren.begin(),bloodChildren.end(),d.id);
        const unsigned rank=parent?unsigned(bloodParent-bloodParents.begin())+1:unsigned(child-bloodChildren.begin())+1;
        if(rank>3||d.allowableClasses!=1||!d.buffSelfOnly||d.maxAuraStacks!=1||d.buffHealth||d.buffArmor||
           d.buffAbsorb||d.damage||d.heal||d.periodicDamage||d.periodicHeal||d.manaPer5||d.manaPerAbsorbMilli||
           d.meleeHastePct||d.triggeredAuraSpellId||d.meleeSpecialProfile||d.clearcastingProfile||d.chargedCostPct)return false;
        if(parent)return d.passive&&!d.triggeredOnly&&!d.durationMs&&!d.periodicHealMaxHealthPct&&
            !d.periodicIntervalMs&&!d.procParentTalentId&&d.talentId==661&&d.talentRank==rank&&
            p.effect==LocalProcEffect::ApplyOwnerAura&&p.spellId==bloodChildren[rank-1]&&p.amount==1&&
            p.flags==664232&&p.chance==100&&!p.charges&&!p.cooldownMs&&!p.ppm&&!p.allowTriggered&&
            p.schoolMask==1&&!p.spellFamily&&p.spellFamilyFlags==std::array<uint32_t,3>{}&&
            p.spellTypeMask==1&&p.hitMask==LocalProcHitCritical&&p.phaseMask==LocalProcPhaseHit&&
            !p.amountPerLevel&&!p.baseLevel&&!p.maxLevel&&!p.range&&!p.pushbackPercent&&!p.resourceType&&
            !p.requiredForms&&!p.triggerSchoolMask&&!p.triggerSpellFamily&&p.triggerSpellFamilyFlags==std::array<uint32_t,3>{};
        const LocalSpellDefinition empty;
        return !d.passive&&d.triggeredOnly&&d.durationMs==6000&&d.periodicHealMaxHealthPct==1&&
            d.periodicIntervalMs==3000/rank&&d.procParentTalentId==661&&d.schoolMask==1&&!d.spellFamily&&
            d.spellFamilyFlags==std::array<uint32_t,3>{}&&p.effect==LocalProcEffect::None&&validLocalProcDefinition(empty,p);
    }
    if(d.spiritCritRatingPct||d.incomingCritReductionPct||d.procCanCrit) {
        const uint32_t child=d.id==30482?34913:d.id==43045?43043:d.id==43046?43044:0;
        const uint32_t amount=d.id==30482?75:d.id==43045?130:d.id==43046?170:0;
        if(!child||d.spiritCritRatingPct!=35||d.incomingCritReductionPct!=5||d.mageArmorGroup!=1||
           !d.procCanCrit||d.sourceDamageClass!=1||d.sourceCantCrit||d.triggeredOnly||d.passive||
           !d.buffSelfOnly||d.durationMs!=1800000||d.allowableClasses!=128||
           p.effect!=LocalProcEffect::DamageAttacker||p.spellId!=child||p.amount!=amount||
           p.flags!=139944||p.chance!=100||p.charges||p.cooldownMs||p.ppm||!p.allowTriggered||
           p.hitMask!=(LocalProcHitNormal|LocalProcHitCritical|LocalProcHitAbsorb)||
           p.spellTypeMask!=1||p.phaseMask!=LocalProcPhaseHit||p.schoolMask!=4||
           p.spellFamily!=3||p.spellFamilyFlags!=std::array<uint32_t,3>{0,8,0}||
           p.amountPerLevel||p.pushbackPercent||p.resourceType||p.requiredForms||
           p.triggerSchoolMask||p.triggerSpellFamily||
           p.triggerSpellFamilyFlags!=std::array<uint32_t,3>{})return false;
    }
    if(d.clearcastingProfile || d.chargedCostPct || (d.chargedCostMask[0]|d.chargedCostMask[1]|d.chargedCostMask[2]) ||
       p.effect==LocalProcEffect::ConsumeSpellCostCharge) {
        const bool parent=d.clearcastingProfile==1||d.clearcastingProfile==2;
        const bool druid=d.clearcastingProfile==2||d.clearcastingProfile==4;
        const uint32_t childId=druid?16870:12536,family=druid?7:3,talent=druid?827:75;
        constexpr std::array<uint32_t,5> mageRanks{11213,12574,12575,12576,12577};
        const std::array<uint32_t,3> flags{0,druid?2097152u:2u,druid?0u:8u};
        const std::array<uint32_t,3> masks=druid?std::array<uint32_t,3>{14924799u,126879699u,263168u}:
            std::array<uint32_t,3>{549591799u,168000u,0};
        if(d.clearcastingProfile<1||d.clearcastingProfile>4 || d.allowableClasses!=(druid?1024u:128u) ||
           p.spellId!=childId || p.amount!=1 || p.schoolMask!=(druid?8u:64u) || p.spellFamily!=family ||
           p.spellFamilyFlags!=flags || p.cooldownMs || p.amountPerLevel || p.baseLevel || p.maxLevel || p.range ||
           p.pushbackPercent || p.resourceType || p.requiredForms || p.triggerSchoolMask ||
           p.hitMask!=(LocalProcHitNormal|LocalProcHitCritical|LocalProcHitAbsorb) ||
           d.meleeHastePct || d.manaPer5 || d.manaPerAbsorbMilli || d.buffHealth || d.buffArmor || d.buffAbsorb ||
           d.damage || d.heal || d.periodicDamage || d.periodicHeal || d.triggeredAuraSpellId || d.meleeSpecialProfile ||
           d.maxAuraStacks!=1 || !d.buffSelfOnly)return false;
        if(parent)return d.passive && !d.triggeredOnly && !d.durationMs && !d.procParentTalentId &&
            !d.chargedCostPct && d.chargedCostMask==std::array<uint32_t,3>{} &&
            d.talentId==talent && (druid?(d.id==16864&&d.talentRank==1):
                (d.talentRank>=1&&d.talentRank<=5&&d.id==mageRanks[d.talentRank-1])) &&
            p.effect==LocalProcEffect::ApplyOwnerAura && p.flags==(druid?81924u:87376u) &&
            p.chance==(druid?100:2*d.talentRank) && p.ppm==(druid?3.5f:0.f) && !p.charges &&
            p.allowTriggered && p.spellTypeMask==(druid?7:1) && p.phaseMask==LocalProcPhaseHit &&
            p.triggerSpellFamily==(druid?0u:3u) && p.triggerSpellFamilyFlags==std::array<uint32_t,3>{};
        return d.id==childId && !d.passive && d.triggeredOnly && d.durationMs==15000 &&
            d.procParentTalentId==talent && d.chargedCostPct==(druid?-100:-1000) && d.chargedCostMask==masks &&
            d.spellFamily==family && d.spellFamilyFlags==flags && d.schoolMask==(druid?8u:64u) &&
            p.effect==LocalProcEffect::ConsumeSpellCostCharge && p.flags==87376 && p.chance==100 && p.charges==1 &&
            p.attributesMask==(LocalProcRequireManaCost|LocalProcRequireSpellMod) && p.sourceEffectMask==1 && !p.disableEffectsMask &&
            !p.ppm && !p.allowTriggered && p.phaseMask==LocalProcPhaseCast && p.spellTypeMask==7 &&
            p.triggerSpellFamily==family && p.triggerSpellFamilyFlags==masks;
    }
    if(d.meleeHastePct||d.procParentTalentId) {
        if(p.effect!=LocalProcEffect::ConsumeOwnerAuraCharge || !d.meleeHastePct || d.meleeHastePct>100 || !d.procParentTalentId)return false;
    }
    // an item proc's charged self buff (kLocalItemChargedBuffs): only its charge is spent.
    if(d.itemBuffCharges&&p.effect==LocalProcEffect::ConsumeOwnerAuraCharge)
        return p.spellId==d.id&&p.charges==d.itemBuffCharges&&p.chance==100&&!p.ppm&&!p.cooldownMs&&
            !p.allowTriggered&&!p.attributesMask&&d.itemSpell/* P13 an on-use item's own too (Insight 18820) */&&d.buffSelfOnly&&(d.durationMs||d.indefiniteDuration)/* P13 Parry 23547 */&&!d.passive&&
            !d.damage&&!d.heal&&!d.periodicDamage&&!d.periodicHeal&&!d.meleeHastePct&&!d.procParentTalentId;
    if(p.effect==LocalProcEffect::ApplyOwnerAura||p.effect==LocalProcEffect::ConsumeOwnerAuraCharge) {
        const bool parent=p.effect==LocalProcEffect::ApplyOwnerAura;
        return p.spellId && p.amount && p.amount<=100 && p.chance==100 && !p.ppm &&
            p.allowTriggered==parent && !p.pushbackPercent && !p.resourceType && !p.requiredForms &&
            !p.amountPerLevel && !p.range && !p.baseLevel && !p.maxLevel &&
            !p.triggerSchoolMask && !p.triggerSpellFamily &&
            !(p.triggerSpellFamilyFlags[0]|p.triggerSpellFamilyFlags[1]|p.triggerSpellFamilyFlags[2]) &&
            p.phaseMask==LocalProcPhaseHit && d.maxAuraStacks==1 &&
            !d.buffHealth && !d.buffArmor && !d.buffAbsorb && !d.damage && !d.heal &&
            !d.periodicDamage && !d.periodicHeal && !d.manaPer5 && !d.manaPerAbsorbMilli &&
            !d.triggeredAuraSpellId && !d.meleeSpecialProfile &&
            (parent ? (d.passive && !d.triggeredOnly && !d.durationMs && !d.meleeHastePct && !d.procParentTalentId &&
                !p.charges && !p.cooldownMs && p.flags==0x14 && p.hitMask==LocalProcHitCritical && p.spellTypeMask==1) :
                (!d.passive && d.triggeredOnly && d.durationMs==15000 && d.meleeHastePct==p.amount && d.procParentTalentId &&
                p.spellId==d.id && p.charges==3 && (p.cooldownMs==0||p.cooldownMs==500) && p.flags==4 &&
                p.hitMask==(LocalProcHitNormal|LocalProcHitCritical|LocalProcHitAbsorb) && p.spellTypeMask==7));
    }
    if(d.manaPerAbsorbMilli && (d.manaPerAbsorbMilli<1000 || d.manaPerAbsorbMilli>10000 ||
       !d.buffAbsorb || !d.buffSelfOnly || d.maxAuraStacks!=1 || !d.durationMs ||
       d.durationMs>3600000 || d.absorbSchoolMask!=127 || d.passive ||
       d.buffHealth || d.buffArmor || d.damage || d.heal || d.periodicDamage || d.periodicHeal))return false;
    if(p.effect==LocalProcEffect::Ignite)return d.passive&&d.talentId==34&&d.talentRank>=1&&d.talentRank<=5&&d.allowableClasses==128&&!d.durationMs&&p.amount==8u*d.talentRank&&validLocalIgniteProc(p);
    // a timed MOD_POWER_REGEN buff without a proc (Blessing of Wisdom).
    if(p.effect==LocalProcEffect::None)return !p.spellId&&!p.flags&&!p.charges&&!p.chance&&!p.cooldownMs&&
        (!d.manaPer5||(!d.passive&&d.durationMs&&d.durationMs<=3600000&&d.manaPer5<=100000))&&
        !p.amount&&!p.baseLevel&&!p.maxLevel&&!p.schoolMask&&!p.spellFamily&&
        !(p.spellFamilyFlags[0]|p.spellFamilyFlags[1]|p.spellFamilyFlags[2])&&!p.amountPerLevel&&!p.range&&
        !p.triggerSchoolMask&&!p.triggerSpellFamily&&!(p.triggerSpellFamilyFlags[0]|p.triggerSpellFamilyFlags[1]|p.triggerSpellFamilyFlags[2])&&
        p.hitMask==(LocalProcHitNormal|LocalProcHitCritical)&&p.phaseMask==LocalProcPhaseHit&&p.spellTypeMask==7&&
        !p.ppm&&!p.allowTriggered&&!p.pushbackPercent&&!p.resourceType&&!p.requiredForms&&
        !p.attributesMask&&!p.disableEffectsMask&&p.sourceEffectMask==1;
    if(p.effect==LocalProcEffect::MeleeDamageShield)
        return p.spellId==d.id && p.flags==0x8 && p.chance==100 && !p.charges && !p.cooldownMs &&
            p.amount && p.amount<=100000 && p.amountPerLevel==0 && p.range==4 &&
            d.durationMs && d.durationMs<=3600000 && d.maxAuraStacks==1 && (!d.buffSelfOnly || d.itemSpell) /* 4.1901 an item's own shield (The Green Tower) */ &&
            !d.manaPer5 && !d.manaPerAbsorbMilli && !d.passive && !d.buffHealth && !d.buffArmor &&
            !d.buffAbsorb && !d.damage && !d.heal && !d.periodicDamage && !d.periodicHeal && !p.ppm&&!p.pushbackPercent&&!p.resourceType&&!p.requiredForms;
    // The runtime executes only these bounded leaf actions. Metadata may use
    // any supported event filter or PPM; the client importer separately admits
    // only source-reviewed profiles and rejects unimplemented secondary effects.
    if(p.effect==LocalProcEffect::HealOwnerPctMaxHealth)
        return d.triggeredOnly && !d.passive && d.durationMs && d.durationMs<=600000 && d.maxAuraStacks==1 &&
            p.spellId && p.flags && p.chance==100 && p.charges && !p.cooldownMs &&
            p.amount && p.amount<=100 && !p.amountPerLevel && !p.ppm && !p.pushbackPercent && !p.resourceType &&
            !p.requiredForms && !p.allowTriggered && p.phaseMask==LocalProcPhaseHit &&
            !d.buffHealth && !d.buffArmor && !d.buffAbsorb && !d.damage && !d.heal &&
            !d.periodicDamage && !d.periodicHeal && !d.manaPer5 && !d.manaPerAbsorbMilli &&
            !d.triggeredAuraSpellId && !d.meleeSpecialProfile;
    const bool passivePower=(p.effect==LocalProcEffect::RestorePower||p.effect==LocalProcEffect::AddComboPoints)&&d.passive;
    return (p.effect==LocalProcEffect::DamageAttacker || p.effect==LocalProcEffect::RestoreMana ||
            p.effect==LocalProcEffect::HealOwner || p.effect==LocalProcEffect::RestorePower || p.effect==LocalProcEffect::AddComboPoints) &&
        p.spellId && p.flags && (p.chance||p.ppm>0) &&
        p.cooldownMs<=60000 && p.amount && p.amount<=100000 && p.schoolMask<=127 &&
        (p.effect!=LocalProcEffect::DamageAttacker||p.schoolMask) && p.pushbackPercent<=100 &&
        (!p.pushbackPercent||p.effect==LocalProcEffect::HealOwner) &&
        (p.effect==LocalProcEffect::RestorePower?(p.resourceType==1||p.resourceType==3||p.resourceType==6):!p.resourceType) && // 4.547 runic power
        (p.effect!=LocalProcEffect::AddComboPoints||(d.passive&&p.amount<=5&&!p.amountPerLevel)) &&
        (!p.requiredForms||d.passive) &&
        std::isfinite(p.amountPerLevel) && p.amountPerLevel>=0 && p.amountPerLevel<=10000 &&
        std::isfinite(p.range) && p.range>=0 && p.range<=100 && d.manaPer5<=100000 &&
        (passivePower?((d.talentId||d.glyphId)&&!d.durationMs&&!p.charges&&!d.manaPer5&&p.amount<=100):/* 4.548 a cooldown is held per player */
            (!d.passive&&d.durationMs&&d.durationMs<=3600000)) &&
        ((p.attributesMask&LocalProcUseStacksForCharges)?(!d.passive&&d.maxAuraStacks>0):d.maxAuraStacks==1) &&
        !d.buffHealth && !d.buffArmor && !d.buffAbsorb && !d.damage && !d.heal &&
        !d.periodicDamage && !d.periodicHeal && !d.manaPerAbsorbMilli;
}
inline bool validLocalProc(const LocalSpellDefinition& d) {
    if(!validLocalProcDefinition(d,d.proc))return false;
    if(d.secondaryProc.effect==LocalProcEffect::None) {
        // Empty metadata must retain every descriptor default; use an empty
        // parent because unrelated mana/shield payload belongs to primary only.
        const LocalSpellDefinition empty;
        return validLocalProcDefinition(empty,d.secondaryProc);
    }
    // A dual-aura profile is admitted only with two complete, disjoint passive
    // form branches. Neither branch can become an invisible timed/saved aura.
    return d.passive && d.proc.effect==LocalProcEffect::RestorePower &&
        d.secondaryProc.effect==LocalProcEffect::AddComboPoints &&
        d.proc.requiredForms && d.secondaryProc.requiredForms &&
        !(d.proc.requiredForms&d.secondaryProc.requiredForms) &&
        validLocalProcDefinition(d,d.secondaryProc);
}
// The same SpellEffectInfo::CalcValue (SpellInfo.cpp:414-431) the direct and
// periodic amounts use, over the proc record's own level columns. The record
// carries one level field, read from Spell.dbc column 39 (SpellLevel): over the
// 28 accepted definitions whose proc carries a non-zero one, columns 38 and 39
// agree on every row, so that single field already *is* the reference's
// max(BaseLevel, SpellLevel) subtrahend and a second column here would be a
// definition field with no producer (the implementation, measured).
inline uint32_t localProcAmount(const LocalRealmPlayer& owner,const LocalProcDefinition& d) {
    double amount=double(d.amount);
    if(d.amountPerLevel!=0.f) {
        int64_t level=int64_t(owner.level);
        if(level>int64_t(d.maxLevel)&&d.maxLevel>0)level=int64_t(d.maxLevel);
        else if(level<int64_t(d.baseLevel))level=int64_t(d.baseLevel);
        level-=int64_t(d.baseLevel);
        amount+=double(level)*double(d.amountPerLevel);
    }
    return std::isfinite(amount)?uint32_t(std::clamp(amount,0.0,1000000.0)):0;
}
// Rolls live on the authority. The deterministic PRNG has no guest-supplied roll.
inline bool localRollProc(uint8_t chance,uint64_t& state) {
    if(chance>=100)return true;
    if(!chance)return false;
    if(!state)state=0x9e3779b97f4a7c15ULL;
    state^=state>>12;state^=state<<25;state^=state>>27;
    return ((state*2685821657736338717ULL)>>32)%100<chance;
}
}
