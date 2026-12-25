#pragma once
#include <bitset>
#include "game/local_gameplay.hpp"
#include "game/local_diminishing.hpp"
namespace wowee::game {
inline bool validLocalNpcStormstrikeAuras(const LocalRealmNpc& n,const LocalWorldContent& c) {
    if(n.stormstrikeAuras.size()>kLocalMaxNpcStormstrikeAuras||(n.dead&&!n.stormstrikeAuras.empty()))return false;
    for(size_t i=0;i<n.stormstrikeAuras.size();++i) {
        const auto& a=n.stormstrikeAuras[i];const auto* d=c.spell(a.spellId);
        if(!d||!d->unsupportedReason.empty()||d->id!=17364||d->stormstrikeProfile!=1||d->durationMs!=12000||
           !a.casterGuid||!a.remainingMs||a.remainingMs>12000||!a.charges||a.charges>4)return false;
        for(size_t j=0;j<i;++j)if(n.stormstrikeAuras[j].casterGuid==a.casterGuid)return false;
    }
    return true;
}
// Piecewise integration preserves partial-tick expiry: a weaker aura takes
// over only after the stronger one ends. Reductions never add or multiply.
inline bool localNpcRootedByBuff(const LocalRealmNpc& n);
inline float localNpcPursuitDistance(const LocalRealmNpc& n,uint32_t elapsedMs) {
    if(localNpcRootedByBuff(n))return 0.f; // 2.78
    uint32_t at=0;uint64_t weighted=0;
    while(at<elapsedMs) {
        uint32_t next=elapsedMs;uint8_t strongest=0;
        for(const auto& a:n.snares)if(a.remainingMs>at) {
            strongest=std::max(strongest,a.percent);next=std::min(next,a.remainingMs);
        }
        weighted+=uint64_t(next-at)*(100-std::min(uint8_t(99),strongest));at=next;
    }
    return float(weighted)*0.00004f; // Existing NPC base pursuit is 4 units/s.
}
inline bool validLocalNpcSnares(const LocalRealmNpc& n,const LocalWorldContent& c) {
    if(n.snares.size()>kLocalMaxNpcSnares || ((n.dead||n.transportEntry)&&!n.snares.empty()))return false;
    for(size_t i=0;i<n.snares.size();++i) {
        const auto& a=n.snares[i];const auto* d=c.spell(a.spellId);
        if(!d||!d->unsupportedReason.empty()||!d->snarePercent||d->snarePercent>99||
           (d->snareDecayPct?a.percent>d->snarePercent:a.percent!=d->snarePercent)||!a.casterGuid||!a.remainingMs|| // 4.32 a lifting slow
           a.remainingMs>d->durationMs||d->durationMs>600000)return false;
        for(size_t j=0;j<i;++j)if(n.snares[j].casterGuid==a.casterGuid&&
            n.snares[j].spellId==a.spellId)return false;
    }
    return true;
}

// P04. The reference's stun implies root (Unit::SetStunned clears the unit's
// movement before anything else), so one predicate answers both the pursuit and
// the swing question. Silence suppresses only the cast tick.
inline bool localNpcStunned(const LocalRealmNpc& n) {
    for(const auto& a:n.controls)
        if(a.remainingMs&&a.kind==uint8_t(LocalNpcControlKind::Stun))return true;
    // 2.78: a creature-cast MOD_STUN buff on the creature (its own, 2.39, or an
    // entry-selected target's) stuns it as well.
    for(const auto& b:n.npcBuffs)if(b.selfControl==1&&(b.remainingMs||b.indefinite))return true;
    return false;
}
/// 3.11 Unit::InterruptSpell: a spell that is executing is not interruptable
/// ("do not let self-stun aura interrupt itself"), so the stun a channelled
/// spell puts on its own caster leaves that channel running (Noxxion's
/// channelled 21708). True when a stun other than the channel's own holds.
inline bool localNpcStunnedByOther(const LocalRealmNpc& n) {
    for(const auto& a:n.controls)
        if(a.remainingMs&&a.kind==uint8_t(LocalNpcControlKind::Stun))return true;
    for(const auto& b:n.npcBuffs)
        if(b.selfControl==1&&(b.remainingMs||b.indefinite)&&!(n.npcChanneling&&b.spellId==n.npcCastingSpellId&&b.casterGuid==n.guid))return true;
    return false;
}
/// 2.79 spell_gen_feign_death_all_flags (1: UNIT_DYNFLAG_DEAD, FEIGN_DEATH,
/// PREVENT_EMOTES, REACT_PASSIVE) and spell_gen_feign_death_no_dyn_flag (2: the
/// same without the dead look) on their SPELL_AURA_DUMMY, by the spells the
/// pin binds (the generator asserts the lists).
inline uint8_t localFeignDeathKind(uint32_t spellId) {
    switch(spellId) {
        case 28728:case 29266:case 31261:case 35356:case 55795:case 57685:case 70592:case 70628:case 74490:return 1;
        case 35357:case 51329:case 58951/* 4.1432 spell_gen_feign_death_no_prevent_emotes */:return 2;
        default:return 0;
    }
}
/// A creature under a feign death aura: passive (SetReactState(REACT_PASSIVE)).
inline bool localNpcFeigning(const LocalRealmNpc& n) {
    for(const auto& b:n.npcBuffs)if(localFeignDeathKind(b.spellId)&&(b.remainingMs||b.indefinite))return true;
    return false;
}
/// ... and one that looks dead (UNIT_DYNFLAG_DEAD).
inline bool localNpcFeignDead(const LocalRealmNpc& n) {
    for(const auto& b:n.npcBuffs)if(localFeignDeathKind(b.spellId)==1&&(b.remainingMs||b.indefinite))return true;
    return false;
}
/// 2.78: a creature-cast MOD_ROOT buff on the creature.
inline bool localNpcRootedByBuff(const LocalRealmNpc& n) {
    for(const auto& b:n.npcBuffs)if(b.selfControl==2&&(b.remainingMs||b.indefinite))return true;
    return false;
}
// Silence alone. Unit::SetStunned sets UNIT_FLAG_STUNNED and nothing else, and
// UNIT_FLAG_SILENCED has exactly one writer in the reference,
// AuraEffect::HandleAuraModSilence - so a stunned creature must not be
// replicated as silenced. The cast gate reads `stunned || (silenced && ...)`
// and therefore loses nothing by this narrowing.
// a character's root holds the creature where it stands.
inline bool localNpcRootedByControl(const LocalRealmNpc& n) {
    for(const auto& a:n.controls)
        if(a.remainingMs&&a.kind==uint8_t(LocalNpcControlKind::Root))return true;
    return false;
}
// the fear a character holds the creature in (the first that lasts).
inline const LocalNpcControl* localNpcFearControl(const LocalRealmNpc& n) {
    for(const auto& a:n.controls)
        if(a.remainingMs&&a.kind==uint8_t(LocalNpcControlKind::Fear))return &a;
    return nullptr;
}
// the control kind a character's control profile holds the creature in.
inline uint8_t localNpcControlKindFor(uint8_t profile) {
    return uint8_t(profile==2?LocalNpcControlKind::Silence:profile==4?LocalNpcControlKind::Root:
                   profile==5?LocalNpcControlKind::Fear:profile==6?LocalNpcControlKind::Confuse:
                   profile==7?LocalNpcControlKind::PacifySilence:LocalNpcControlKind::Stun);
}
// the confusion a character holds the creature in (the first that lasts).
inline LocalNpcControl* localNpcConfuseControl(LocalRealmNpc& n) {
    for(auto& a:n.controls)
        if(a.remainingMs&&a.kind==uint8_t(LocalNpcControlKind::Confuse))return &a;
    return nullptr;
}
inline bool localNpcSilenced(const LocalRealmNpc& n) {
    for(const auto& a:n.controls)
        if(a.remainingMs&&(a.kind==uint8_t(LocalNpcControlKind::Silence)||a.kind==uint8_t(LocalNpcControlKind::PacifySilence)))return true;
    return false;
}
// SPELL_AURA_MOD_PACIFY_SILENCE from a character (Hex): UNIT_FLAG_PACIFIED -
// Unit::AttackerStateUpdate returns - beside the silence; the creature still moves.
inline bool localNpcPacified(const LocalRealmNpc& n) {
    for(const auto& a:n.controls)
        if(a.remainingMs&&a.kind==uint8_t(LocalNpcControlKind::PacifySilence))return true;
    return false;
}
inline bool validLocalNpcControls(const LocalRealmNpc& n,const LocalWorldContent& c) {
    if(n.controls.size()>kLocalMaxNpcControls || ((n.dead||n.transportEntry)&&!n.controls.empty()))return false;
    for(size_t i=0;i<n.controls.size();++i) {
        const auto& a=n.controls[i];const auto* d=c.spell(a.spellId);
        if(!d||!d->unsupportedReason.empty()||!d->controlProfile||
           a.kind!=localNpcControlKindFor(d->controlProfile)||
           !a.casterGuid||!a.remainingMs||a.remainingMs>d->durationMs||d->durationMs>600000)return false;
        // One application per caster per spell, exactly as a snare. A second
        // rank replaces rather than stacks; the cast path resolves that.
        for(size_t j=0;j<i;++j)if(n.controls[j].casterGuid==a.casterGuid&&
            n.controls[j].spellId==a.spellId)return false;
    }
    return true;
}

// SpellInfo::LoadAuraState (SpellInfo.cpp:1971-2046 at 4e80596) for the
// two states a creature cast reads here (CasterAuraStateNot): FAERIE_FIRE (12)
// and FROZEN (4), in the reference's order - every rule that answers first
// with another state is kept ahead of them. The seal rule (GetSpellSpecific)
// is not carried: no seal is a frost stun or root, nor a Faerie Fire.
inline uint8_t localSpellAuraState(const LocalSpellDefinition& d) {
    const auto family=d.spellFamily;const auto& flags=d.spellFamilyFlags;
    if(family==5&&((flags[0]&4u)||(flags[2]&2u)))return 14;          // CONFLAGRATE (Immolate, Shadowflame)
    if(family==10&&((flags[1]&0x26000C00u)||(flags[0]&0x0A000000u)))return 5; // P14 F5 JUDGEMENT: SpellInfo::LoadAuraState's SPELL_SPECIFIC_SEAL (paladin seal family flags)
    if(d.id==41459||d.id==41469)return 5;                             // P14 F5 Gathios' seals (SPELL_SPECIFIC_SEAL by id)
    if(family==7&&(flags[0]&0x400u))return 12;                       // FAERIE_FIRE (druid)
    if(d.cooldownCategory==1133)return 12;                           // Sting (category 1133)
    if(family==4&&(flags[1]&0x00040000u))return 10;                  // WARRIOR_VICTORY_RUSH
    if(family==7&&(flags[0]&0x50u))return 15;                        // SWIFTMEND
    if(family==8&&(flags[0]&0x10000u))return 16;                     // DEADLY_POISON
    if(d.dispelType==9)return 17;                                    // ENRAGE (DISPEL_ENRAGE)
    const auto mechanics=[&]{uint64_t m=d.mechanic?1ULL<<d.mechanic:0;for(auto e:d.effectMechanic)if(e)m|=1ULL<<e;return m;}();
    if(mechanics&(1ULL<<15))return 18;                               // BLEEDING
    if(d.mechanic==18)return 8;                                      // BANISHED
    if(d.schoolMask&16u)for(unsigned k=0;k<3;++k) {
        const auto e=d.sourceEffect[k];
        const bool aura=e==6||e==27||e==35||e==65||e==119||e==128||e==129||e==143;
        if(aura&&(d.effectAura[k]==12||d.effectAura[k]==26))return 4; // FROZEN
    }
    switch(d.id){case 71465:case 50241:return 22;
        case 9991:case 35331:case 9806:case 35325:case 35328:case 35329:case 16498:case 6950:case 20656:case 25602:case 32129:case 49163:return 12;
        default:return 0;}
}

// ---------------------------------------------------------------------------
// P04 creature template immunity. AzerothCore 9c416aaacb5537636abb13c80f55a88947838e33.
// The container the reference walks is Unit::m_spellImmune, eight multimaps
// keyed by the granting spell (Unit.h:2092-2093); a creature template fills the
// IMMUNITY_SCHOOL and IMMUNITY_MECHANIC maps from its creature_immunities set
// with the placeholder id UINT32_MAX (Creature.cpp:2246-2283). This build has
// no aura-granted immunity on either side, so the two definition masks ARE the
// container, and the predicates below are the reference's read of it.
// ---------------------------------------------------------------------------
// Which effect slots of `d` a creature template strips, as a bit per slot.
// Creature::IsImmunedToSpellEffect (Creature.cpp:2318-2328): the EFFECT-level
// mechanic against the template's mechanic set, tested before anything else
// and therefore not bypassed by SPELL_ATTR0_NO_IMMUNITIES (that bit is read
// only in Unit::IsImmunedToSpellEffect, :9822, which runs after). The
// mechanical-creature heal arm (:2324-2325) is not written: no player heal can
// target a creature here. Unit::IsImmunedToSpellEffect's own arms - IMMUNITY_EFFECT,
// IMMUNITY_STATE, aura 267 - read the set's Effects and Auras lists and
// aura-granted state, and the source audit section 6.5
// measured both lists to intersect no admitted spell, so they are not carried.
// Spell.cpp:2413-2416 (AddUnitTarget) and :3101-3118 (DoSpellHitOnUnit) drop
// the stripped slots from what the cast applies; the rest lands, and no immune
// line is shown for a partially stripped cast.
// 2.37: the immunity container of one creature - the template's two masks
// plus what SmartAI's ADD_IMMUNITY (ApplySpellImmune) and its own aura
// immunities (SCHOOL_IMMUNITY, DAMAGE_IMMUNITY, MECHANIC_IMMUNITY) granted:
// Unit::m_spellImmune[IMMUNITY_SCHOOL / _DAMAGE / _MECHANIC / _ID].
// 3.54: and the template's IMMUNITY_EFFECT / IMMUNITY_STATE lists (the set's
// Effects and Auras, LocalNpcDefinition::immuneEffects / immuneAuras).
struct LocalNpcImmunitySet {
    uint32_t schoolMask=0,damageSchoolMask=0;
    uint64_t mechanicsMask=0;
    const std::vector<uint32_t>* spellIds=nullptr;
    const std::bitset<165>* effects=nullptr;
    const std::bitset<317>* auras=nullptr;
};
inline LocalNpcImmunitySet localNpcImmunitySet(const LocalNpcDefinition& def,const LocalRealmNpc& n) {
    LocalNpcImmunitySet set{def.immuneSchoolMask,0,def.immuneMechanicsMask,&n.npcSpellImmunity,&def.immuneEffects,&def.immuneAuras};
    set.schoolMask|=n.npcSchoolImmunity;set.damageSchoolMask|=n.npcDamageImmunity;set.mechanicsMask|=uint64_t(n.npcMechanicImmunity);
    for(const auto& b:n.npcBuffs)if(b.remainingMs||b.indefinite){set.schoolMask|=b.schoolImmunity;set.damageSchoolMask|=b.damageImmunity;set.mechanicsMask|=uint64_t(b.mechanicImmunity);}
    return set;
}
inline uint8_t localNpcStrippedEffects(uint64_t immuneMechanicsMask,const LocalSpellDefinition& d) {
    uint8_t stripped=0;
    for(unsigned k=0;k<3;++k) {
        if(!(d.effectMask&(1u<<k)))continue;
        const auto mechanic=d.effectMechanic[k];
        if(mechanic&&mechanic<64&&((immuneMechanicsMask>>mechanic)&1u))stripped|=uint8_t(1u<<k);
    }
    return stripped;
}
inline uint8_t localNpcStrippedEffects(const LocalNpcDefinition& def,const LocalSpellDefinition& d) {
    return localNpcStrippedEffects(def.immuneMechanicsMask,d);
}
// Unit::IsImmunedToSpellEffect (Unit.cpp:10114-10160) after the creature's
// mechanic arm: SPELL_ATTR0_NO_IMMUNITIES answers not immune; then the effect
// against IMMUNITY_EFFECT, the effect mechanic, and - unless
// SPELL_ATTR3_ALWAYS_HIT - the applied aura against IMMUNITY_STATE (the taunt
// immunity of the bosses: ATTACK_ME 114, MOD_TAUNT 11).
inline uint8_t localNpcStrippedEffects(const LocalNpcImmunitySet& set,const LocalSpellDefinition& d) {
    uint8_t stripped=localNpcStrippedEffects(set.mechanicsMask,d);
    if(d.sourceNoImmunities)return stripped;
    for(unsigned k=0;k<3;++k) {
        if(!(d.effectMask&(1u<<k)))continue;
        const auto effect=d.sourceEffect[k];const auto aura=d.effectAura[k];
        if(set.effects&&effect&&effect<set.effects->size()&&set.effects->test(effect))stripped|=uint8_t(1u<<k);
        if(set.auras&&!d.sourceAlwaysHit&&aura&&aura<set.auras->size()&&set.auras->test(aura))stripped|=uint8_t(1u<<k);
    }
    return stripped;
}
// Unit::IgnoresSchoolImmunityFromFriendlyCaster (Unit.cpp:9571-9581): template
// immunity, recognisable by its placeholder id, never applies against a
// friendly caster - a player may heal a nature-immune friendly creature. Every
// caller here has already passed canAttack, so the caster is hostile and the
// clause is a constant; it is written on the caller as the reference writes
// it, so the shape survives a friendly-target producer.
inline bool localNpcSchoolImmune(uint32_t immuneSchoolMask,uint32_t schoolMask,bool casterFriendly) {
    if(!schoolMask||casterFriendly)return false;
    return (immuneSchoolMask&schoolMask)==schoolMask;
}
inline bool localNpcSchoolImmune(const LocalNpcDefinition& def,uint32_t schoolMask,bool casterFriendly) {
    return localNpcSchoolImmune(uint32_t(def.immuneSchoolMask),schoolMask,casterFriendly);
}
// Creature::IsImmunedToSpell (Creature.cpp:2286-2316) followed by
// Unit::IsImmunedToSpell (Unit.cpp:9733-9799), reduced to the template
// population, in the reference's order:
//   1. SPELL_ATTR0_CU_BYPASS_MECHANIC_IMMUNITY (a spell_custom_attr bit on two
//      raid ids, neither admitted) - not carried, so never true.
//   2. the SPELL-level Mechanic (column 3) against the template's mechanic set
//      (:2298-2299) - ahead of the NO_IMMUNITIES read, so not bypassed by it.
//   3. immune to every IsEffect() slot (:2305-2313) through
//      localNpcStrippedEffects.
//   4. Unit::IsImmunedToSpell: IMMUNITY_ID / IMMUNITY_ALLOW_ID are script-only
//      (:9739-9749; no producer); NO_IMMUNITIES answers not immune (:9751);
//      IMMUNITY_DISPEL reads DispelTypeMask, zero on all 456 sets (:9754); the
//      spell mechanic and all-effects arms repeat 2 and 3; then, unless
//      SPELL_ATTR2_NO_SCHOOL_IMMUNITIES, HasSchoolImmunityForMask (:9583-9608)
//      - the template's school mask must COVER the spell's whole mask.
// WorldObject::SpellHitResult (Object.cpp:3746-3770) asks this before the hit
// roll, and Spell::DoSpellHitOnUnit reads the diminishing record only for a
// target that was not immune (Spell.cpp:3195), which is why the caller must
// run this before any diminishing read. Immunity is decided at hit, never at
// cast (there is no SPELL_FAILED_IMMUNE site), so the cost is always paid.
inline bool localNpcImmuneToSpell(const LocalNpcImmunitySet& set,const LocalSpellDefinition& d,bool casterFriendly) {
    if(d.mechanic&&d.mechanic<64&&((set.mechanicsMask>>d.mechanic)&1u))return true;
    if(d.effectMask&&localNpcStrippedEffects(set,d)==d.effectMask)return true;
    // Unit::IsImmunedToSpell's IMMUNITY_ID arm (script-granted, 2.37) comes
    // before the NO_IMMUNITIES read (Unit.cpp:9739-9749).
    if(set.spellIds&&std::find(set.spellIds->begin(),set.spellIds->end(),d.id)!=set.spellIds->end())return true;
    if(d.sourceNoImmunities)return false;
    if(!d.sourceNoSchoolImmunities&&localNpcSchoolImmune(set.schoolMask,d.schoolMask,casterFriendly))return true;
    return false;
}
// Unit::IsImmunedToSpell (Unit.cpp:10036-10095 at 4e80596) for a
// character, whose only immunity here is the IMMUNITY_MECHANIC a creature's
// SPELL_AURA_MECHANIC_IMMUNITY grants: IMMUNITY_ID / ALLOW_ID and
// IMMUNITY_DISPEL have no player producer; SPELL_ATTR0_NO_IMMUNITIES answers
// not immune (:10054; Spirit of Redemption is not modelled); then the spell
// Mechanic (:10065-10070) and immunity to every IsEffect() slot through its
// EffectMechanic (IsImmunedToSpellEffect :10116-10121; the EFFECT and STATE
// lists and school immunity have no player producer).
inline bool localPlayerImmuneToSpell(uint64_t mechanicsMask,const LocalSpellDefinition& d) {
    if(!mechanicsMask||d.sourceNoImmunities)return false;
    if(d.mechanic&&d.mechanic<64&&((mechanicsMask>>d.mechanic)&1u))return true;
    return d.effectMask&&localNpcStrippedEffects(mechanicsMask,d)==d.effectMask;
}
inline bool localNpcImmuneToSpell(const LocalNpcDefinition& def,const LocalSpellDefinition& d,bool casterFriendly) {
    return localNpcImmuneToSpell(LocalNpcImmunitySet{def.immuneSchoolMask,0,def.immuneMechanicsMask,nullptr,&def.immuneEffects,&def.immuneAuras},d,casterFriendly);
}
inline bool localNpcImmuneToSpell(const LocalNpcDefinition& def,const LocalRealmNpc& n,const LocalSpellDefinition& d,bool casterFriendly) {
    return localNpcImmuneToSpell(localNpcImmunitySet(def,n),d,casterFriendly);
}
// Unit::IsImmunedToDamage(caster, spellInfo) (Unit.cpp:9629-9669), the form
// every periodic damage tick asks first (SpellAuraEffects.cpp:6287:
// SendTickImmune, the aura kept): NO_IMMUNITIES or NO_SCHOOL_IMMUNITIES
// answers not immune, then the template school mask must cover the spell's.
// IMMUNITY_DAMAGE is aura-granted only and has no producer here.
// 2.37: IMMUNITY_DAMAGE (aura 40 / ADD_IMMUNITY type 3) is read the same way
// (Unit.cpp:9646-9660), so the merged set answers both.
inline bool localNpcImmuneToDamage(const LocalNpcImmunitySet& set,const LocalSpellDefinition& d,bool casterFriendly) {
    if(d.sourceNoImmunities||d.sourceNoSchoolImmunities)return false;
    return localNpcSchoolImmune(set.schoolMask,d.schoolMask,casterFriendly)||localNpcSchoolImmune(set.damageSchoolMask,d.schoolMask,casterFriendly);
}
inline bool localNpcImmuneToDamage(const LocalNpcDefinition& def,const LocalSpellDefinition& d,bool casterFriendly) {
    return localNpcImmuneToDamage(LocalNpcImmunitySet{def.immuneSchoolMask,0,def.immuneMechanicsMask,nullptr,&def.immuneEffects,&def.immuneAuras},d,casterFriendly);
}
inline bool localNpcImmuneToDamage(const LocalNpcDefinition& def,const LocalRealmNpc& n,const LocalSpellDefinition& d,bool casterFriendly) {
    return localNpcImmuneToDamage(localNpcImmunitySet(def,n),d,casterFriendly);
}
/// Unit::IsImmunedToDamageOrSchool(SPELL_SCHOOL_MASK_NORMAL) for a white
/// swing (Unit::CalculateMeleeDamage: VICTIMSTATE_IS_IMMUNE, no damage).
inline bool localNpcImmuneToMelee(const LocalNpcDefinition& def,const LocalRealmNpc& n) {
    const auto set=localNpcImmunitySet(def,n);
    return ((set.schoolMask|set.damageSchoolMask)&1u)!=0;
}

// ---------------------------------------------------------------------------
// P04 dispel: Unit::GetDispellableAuraList (Unit.cpp:5612-5673) over the four
// creature containers, which hold player-cast harmful auras and nothing else.
// The candidate list is built from visible, non-passive auras whose
// (1 << Dispel) meets the mask; for DISPEL_MAGIC only, an aura is skipped when
// its sign equals the caster's friendliness to the target (:5650-5655) - so an
// OFFENSIVE magic dispel removes helpful auras only. Curse, disease, poison and
// enrage have no sign test; MECHANIC_BANISH yields only to a NO_IMMUNITIES
// dispel (:5659-5662). The count pushed per aura is stacks, or charges under
// SPELL_ATTR7_DISPEL_REMOVES_CHARGES - it decides how many draws an aura
// survives, never which aura is drawn. Every aura a creature holds in this
// build is harmful, so the list is empty for the one admitted shape (an
// offensive magic dispel) by the reference's own rule; the draw loop of
// SpellEffects.cpp:2744-2795 therefore has no candidate to remove and is not
// transcribed. The suite asserts the count is zero for every accepted
// definition against fully populated containers.
inline uint32_t localDispelMask(uint8_t dispelType) {
    // SpellInfo::GetDispelMask (SpellInfo.cpp:1975-1986): DISPEL_ALL (7) is the
    // four-bit magic|curse|disease|poison mask, never stealth or enrage.
    if(dispelType==7)return (1u<<1)|(1u<<2)|(1u<<3)|(1u<<4);
    return 1u<<dispelType;
}
inline size_t localNpcDispellableAuraCount(const LocalRealmNpc& n,const LocalWorldContent& c,
                                           uint32_t dispelMask,bool casterFriendlyToTarget,bool dispellerNoImmunities) {
    size_t count=0;
    // `positive` is the reference's "target is friendly to the caster"; a
    // creature-held aura is harmful (IsPositive false), so the magic arm skips
    // it exactly when the dispeller is hostile.
    const auto candidate=[&](uint32_t spellId,uint32_t stacks) {
        const auto* d=c.spell(spellId);if(!d||d->passive||!stacks)return;
        if(!(localDispelMask(d->dispelType)&dispelMask))return;
        constexpr bool auraPositive=false;
        if(d->dispelType==1&&auraPositive==casterFriendlyToTarget)return;
        if(d->mechanic==kLocalMechanicBanish&&!dispellerNoImmunities)return;
        ++count;
    };
    for(const auto& a:n.controls)if(a.remainingMs)candidate(a.spellId,1);
    for(const auto& a:n.snares)if(a.remainingMs)candidate(a.spellId,1);
    for(const auto& a:n.damageAuras)if(a.remainingMs)candidate(a.spellId,a.stacks);
    for(const auto& a:n.stormstrikeAuras)if(a.remainingMs)candidate(a.spellId,a.charges);
    return count;
}

inline bool validLocalNpcDamageAuras(const LocalRealmNpc& n,const LocalWorldContent& c) {
    if(n.damageAuras.size()>kLocalMaxNpcDamageAuras||(n.dead&&!n.damageAuras.empty()))return false;
    for(size_t i=0;i<n.damageAuras.size();++i) {
        const auto& a=n.damageAuras[i];const auto* d=c.spell(a.spellId);
        if(!d||!d->unsupportedReason.empty()||!localHasPeriodicDamage(*d)||!a.casterGuid||!a.remainingMs||
           a.durationMs!=d->durationMs||a.remainingMs>a.durationMs||a.durationMs>600000||!a.stacks||a.stacks>d->maxAuraStacks)return false;
        for(size_t j=0;j<i;++j)if(n.damageAuras[j].casterGuid==a.casterGuid&&n.damageAuras[j].spellId==a.spellId)return false;
    }
    return true;
}
}
