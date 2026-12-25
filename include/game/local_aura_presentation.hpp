#pragma once
#include "game/local_gameplay.hpp"
#include "game/local_area_aura.hpp"
#include "game/local_spell_groups.hpp"
#include "game/local_proc_rules.hpp"
#include "game/local_rune_aura_snapshot.hpp"
#include "game/local_item_enchant.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>
namespace wowee::game {
// The aura flag byte this build already speaks, as its own packet reader
// decodes it (src/game/world_packets_world.cpp:236-260): 0x01/0x02/0x04 name
// the effect indices the application carries, 0x08 NOT_CASTER, 0x20 DURATION,
// 0x80 harmful. The reference builds the same byte per application in
// AuraApplication::BuildUpdatePacket. Only the effect bits vary per owner row;
// every owner aura is a positive one with its caster written out.
inline constexpr uint8_t kLocalOwnerAuraEffectMask=0x07;
inline constexpr uint8_t kLocalOwnerAuraFlags=0x18;
/// One owner-facing aura row, in the shape the client's buff cache wants.
static_assert(kLocalMaxPublicAuraIcons==kLocalMaxStatAuras+2*kLocalMaxHealingAuraViews+kLocalMaxAreaAuraApplications+2);
/// Derived area aura applications the owner presents. The authority already
/// bounds them; clamping here keeps a malformed snapshot from growing the
/// client's buff cache past kLocalMaxAreaAuraApplications.
inline size_t localOwnerAreaAuraCount(const LocalRealmPlayer& p){
    return std::min(p.areaAuras.size(),kLocalMaxAreaAuraApplications);
}
/// Stat auras, then healing views, then area aura applications. Area auras are
/// appended last on purpose: GetPlayerBuff hands the interface this index back
/// and asks four more questions with it (src/addons/lua_spell_api.cpp:368-394),
/// so an area aura arriving or going must not renumber the timed buffs.
inline size_t localOwnerHarmfulAuraCount(const LocalRealmPlayer& p){
    return std::min(p.harmfulAuras.size(),kLocalMaxHealingAuraViews);
}
inline size_t localOwnerAuraCount(const LocalRealmPlayer& p){
    return p.statAuras.size()+p.healingAuras.size()+localOwnerAreaAuraCount(p)+localOwnerHarmfulAuraCount(p);
}
/// Harmful rows: NOT_CASTER | NEGATIVE with the effect bits (0x88|0x07).
inline constexpr uint8_t kLocalOwnerHarmfulAuraFlags=0x88;
template<class Content>
LocalOwnerAuraView localOwnerAuraAt(const LocalRealmPlayer& p,const Content& c,size_t i){
    const size_t timed=p.statAuras.size()+p.healingAuras.size();
    // Creature debuffs come after area auras so buff indices never renumber.
    if(i>=timed+localOwnerAreaAuraCount(p)){
        const auto& h=p.harmfulAuras.at(i-timed-localOwnerAreaAuraCount(p));
        return {h.spellId,h.remainingMs,h.durationMs,h.casterGuid,h.stacks,
            uint8_t(kLocalOwnerHarmfulAuraFlags|kLocalOwnerAuraEffectMask)};
    }
    if(i>=timed){
        // P03/D2: one derived raid area aura application, drawn as an ordinary
        // buff. The reference sends one aura row per application, and the
        // emitter's own application is one of them - UnitAura::FillTargetMap
        // applies the aura to its caster unconditionally - so it is presented
        // like any other and not special-cased away.
        const auto& a=p.areaAuras.at(i-timed);
        // No timer, ever. SpellDuration.dbc row 21 is -1: the emitter holds no
        // lease, LocalSpellDefinition::durationMs is 0 and indefiniteDuration
        // carries the source fact. Both duration fields therefore stay 0, which
        // every reader here already means by "permanent": UnitAura answers
        // duration 0 and expirationTime 0 (src/addons/lua_spell_api.cpp:
        // 283-292), GetPlayerBuff answers untilCancelled=1 (:384) and the HUD
        // draws no sweep (src/ui/game_screen_hud.cpp:1260). Nothing counts down
        // from an invented value. -1 reads the same to those three but is this
        // client's mount/form marker (src/game/entity_controller.cpp:606,
        // src/ui/chat/game_state_adapter.cpp:88), and a self-emitted indefinite
        // aura tagged that way is mistaken for the mount aura.
        //
        // The caster shown is the emitter, never the recipient: the reference
        // keys an application on Aura::GetCasterGUID, and the recipient's own
        // emitter is just the case where the two GUIDs are equal.
        //
        // effective==false is kept visible. The reference keeps the application
        // and empties its effect mask (SpellAuras.cpp:621-625), which on the
        // wire is this flag byte losing bits 0..2; that is carried verbatim
        // below. The original UI cannot express the difference: GetPlayerBuff
        // and its four follow-ups, and UnitAura, expose name, icon, count,
        // duration and caster and never the effect mask, so a stripped
        // application is drawn exactly like a live one. Nothing is faked to
        // suggest otherwise - blanking the icon or zeroing the count would
        // claim a distinction the reference does not make.
        return {a.spellId,0,0,a.emitterGuid,1,
                uint8_t(kLocalOwnerAuraFlags|(a.effectMask&kLocalOwnerAuraEffectMask))};
    }
    if(i>=p.statAuras.size()){const auto& h=p.healingAuras.at(i-p.statAuras.size());
        return {h.spellId,h.remainingMs,h.durationMs,h.casterGuid,h.stacks,
            uint8_t(kLocalOwnerAuraFlags|kLocalOwnerAuraEffectMask)};}
    const auto& a=p.statAuras[i];const auto* d=c.spell(a.spellId);
    // an indefinite aura draws as the area auras do: both durations 0.
    const bool indefinite=a.remainingMs==kLocalIndefiniteStatAuraMs;
    // Rune application values already include exact-slot/talent modifiers.
    // Presentation must neither revert to the DBC duration nor recalculate
    // today's talents after login. Unrelated/malformed rows keep the old view.
    const bool runeSnapshot=a.hasRuneAuraSnapshot&&validLocalRuneAuraSnapshot(a)&&d&&
        std::any_of(d->runeConversions.begin(),d->runeConversions.end(),[](const auto& effect){return effect.active;});
    const bool normalSnapshot=!a.hasRuneAuraSnapshot&&a.applicationDurationMs&&validLocalRuneAuraSnapshot(a);
    const uint32_t duration=runeSnapshot||normalSnapshot?a.applicationDurationMs:d?d->durationMs:a.remainingMs;
    return {a.spellId,indefinite?0u:a.remainingMs,indefinite?0u:duration,a.casterGuid?a.casterGuid:p.guid,
        uint8_t(d&&d->proc.charges?a.procCharges:a.stacks),
        // a negative one (Weakened Soul) is a harmful row.
        uint8_t((d&&localNegativeTimedAura(*d)?kLocalOwnerHarmfulAuraFlags:kLocalOwnerAuraFlags)|kLocalOwnerAuraEffectMask)};
}
inline bool validLocalHarmfulAuraViews(const LocalRealmPlayer& p){
    if(p.harmfulAuras.size()>kLocalMaxHealingAuraViews)return false;
    for(size_t i=0;i<p.harmfulAuras.size();++i){const auto& a=p.harmfulAuras[i];
        if(!a.spellId||!a.casterGuid||!a.stacks||a.remainingMs>a.durationMs||!a.durationMs)return false;
        // LAN104 amounts: a slow below 100 % and an armor reduction, never a bonus.
        // LAN104 amounts: a slow below 100 %; LAN108 admits armor bonuses too.
        if(a.slowPercent>=100||a.armorModifier>100000||a.armorModifier<-100000||a.armorPercent<-99||a.controlKind>11)return false; // 4.1092 7-9 two controls, P4 LAN273 11 possessed by a character
        // LAN107 amounts: bounded modifiers, a school for the scoped ones.
        if(a.attackPower>100000||a.attackPower<-100000||a.damageDoneFlat>100000||a.damageDoneFlat<-100000||
           a.damageTakenFlat>100000||a.damageTakenFlat<-100000||a.damageDonePct<-99||a.damageDonePct>1000||
           std::any_of(a.statPct.begin(),a.statPct.end(),[](int8_t v){return v<-100||v>100;})||
           a.damageTakenPct<-99||a.damageTakenPct>1000||a.healingPct<-100||a.healingPct>0||a.hastePct<-1000||a.hastePct>1000||
           a.schoolMask>127||a.damageDoneSchool2>127||std::any_of(a.baseStatLevel.begin(),a.baseStatLevel.end(),[](int8_t v){return v<-100||v>100;})||a.damageDoneFlat2>100000||a.damageDoneFlat2<-100000||(a.damageDoneFlat2&&!a.damageDoneSchool2)||((a.damageDoneFlat||a.damageDonePct||a.damageTakenFlat||a.damageTakenPct)&&!a.schoolMask))return false;
        if(a.breakOnDamage&&!a.controlKind)return false;
        // LAN108 amounts: cast speed, hit chance, avoidance, a scoped resistance.
        if(a.castSpeedPct<-1000||a.castSpeedPct>1000|| /* P14 a creature MELEE_SLOW to -1000 (Impending Coma 34800: -150) */a.resistance>100000||a.resistance<-100000||a.resistanceSchool>127||
           (a.resistance&&!a.resistanceSchool)||(a.resistanceSchool&&(a.resistanceSchool&1))||
           a.hitChancePct<-100||a.hitChancePct>100||a.dodgePct<-100||a.dodgePct>100||a.parryPct<-100||a.parryPct>100||a.blockPct<-100||a.blockPct>100)return false;
        for(size_t j=0;j<i;++j)if(p.harmfulAuras[j].spellId==a.spellId&&p.harmfulAuras[j].casterGuid==a.casterGuid)return false;
    }
    if(p.schoolLockouts.size()>kLocalMaxSchoolLockouts)return false;
    for(const auto& l:p.schoolLockouts)if(!l.schoolMask||l.schoolMask>127||!l.remainingMs||l.remainingMs>600000)return false;
    if(!std::isfinite(p.knockbackCos)||!std::isfinite(p.knockbackSin)||!std::isfinite(p.knockbackSpeedXY)||!std::isfinite(p.knockbackSpeedZ)||
       std::abs(p.knockbackCos)>1.001f||std::abs(p.knockbackSin)>1.001f||p.knockbackSpeedXY<0||p.knockbackSpeedXY>1000||p.knockbackSpeedZ<0||p.knockbackSpeedZ>1000)return false;
    return true;
}
/// Creature controls on a character, from its harmful views (host and guest
/// alike): bit 1 = stunned (UNIT_STATE_STUNNED), bit 2 = rooted, bit 4 =
/// fleeing (UNIT_STATE_FLEEING), bit 8 = confused, bit 16 = silenced,
/// 4.1061 bit 32 = charmed by a creature (Unit::SetCharmedBy: SetClientControl
/// false, CastStop, AttackStop), held like a stun (bit 1 as well).
inline uint8_t localPlayerControl(const LocalRealmPlayer& p){
    uint8_t mask=0;
    for(const auto& a:p.harmfulAuras)mask|=localControlKindMask(a.controlKind); // 4.1092
    return mask;
}
/// Whether a creature control keeps the character from moving on its own
/// (stun, root, fear, confuse all take the client's control away).
inline bool localPlayerMovementHeld(const LocalRealmPlayer& p){ return (localPlayerControl(p)&0x4f)!=0; } // P4 64: possessed
/// The strongest scoped modifiers of the creature views on a character.
struct LocalPlayerViewModifiers { int32_t attackPower=0,damageDoneFlat=0,damageTakenFlat=0; int32_t damageDonePct=0,damageTakenPct=0,healingPct=0,hastePct=0;
    // LAN108: MOD_CASTING_SPEED_NOT_STACK (the strongest, Unit::ApplyCastTimePercentMod
    // of a NOT_STACK aura), MOD_HIT_CHANCE, MOD_DODGE/PARRY/BLOCK_PERCENT, a
    // scoped MOD_RESISTANCE and MOD_DISARM.
    int32_t castSpeedPct=0,hitChancePct=0,dodgePct=0,parryPct=0,blockPct=0,resistance=0; bool disarmed=false; };
inline LocalPlayerViewModifiers localPlayerViewModifiers(const LocalRealmPlayer& p,uint8_t schoolMask){
    LocalPlayerViewModifiers m;
    // SPELL_GROUP_STACK_RULE_EXCLUSIVE_SAME_EFFECT: a grouped amount counts
    // only as its group's largest |amount| (the first such view keeps a tie).
    struct Grouped{uint32_t group,field;int32_t amount;};Grouped grouped[24];size_t groupedCount=0;
    const auto add=[&](uint32_t spell,uint32_t field,int32_t amount,int32_t& total){
        if(!amount)return;
        const uint32_t group=localSameEffectGroup(spell,field);
        if(!group){total+=amount;return;}
        for(size_t k=0;k<groupedCount;++k)if(grouped[k].group==group&&grouped[k].field==field){
            if(std::abs(amount)>std::abs(grouped[k].amount)){total+=amount-grouped[k].amount;grouped[k].amount=amount;}
            return;}
        if(groupedCount<std::size(grouped))grouped[groupedCount++]={group,field,amount};
        total+=amount;
    };
    // Unit::GetTotalAuraModifier sums flat amounts; the percentage ones multiply
    // (GetTotalAuraMultiplier), which the callers do with the summed percent.
    for(const auto& a:p.harmfulAuras){
        m.attackPower+=a.attackPower;m.healingPct+=a.healingPct;add(a.spellId,kLocalSameEffectHaste,a.hastePct,m.hastePct);
        add(a.spellId,kLocalSameEffectHitChance,a.hitChancePct,m.hitChancePct);m.dodgePct+=a.dodgePct;m.parryPct+=a.parryPct;m.blockPct+=a.blockPct;
        if(a.castSpeedPct<m.castSpeedPct||(a.castSpeedPct>0&&a.castSpeedPct>m.castSpeedPct&&m.castSpeedPct>=0))m.castSpeedPct=a.castSpeedPct;
        if(a.disarmed)m.disarmed=true;
        if(a.schoolMask&schoolMask){m.damageDoneFlat+=a.damageDoneFlat;m.damageDonePct+=a.damageDonePct;m.damageTakenFlat+=a.damageTakenFlat;add(a.spellId,kLocalSameEffectDamageTakenPct,a.damageTakenPct,m.damageTakenPct);}
        if(a.damageDoneSchool2&schoolMask)m.damageDoneFlat+=a.damageDoneFlat2; // P14 round 6 F1b
        if(a.resistanceSchool&schoolMask)m.resistance+=a.resistance;
    }
    return m;
}
/// 2.54 SPELL_AURA_MOD_TOTAL_STAT_PERCENTAGE from creature views on a
/// character: Unit::GetTotalAuraMultiplier's product of (100 + amount) / 100
/// over the views naming the stat (the TOTAL_PCT modifier of UNIT_MOD_STAT_*).
inline float localPlayerViewStatMultiplier(const LocalRealmPlayer& p,size_t stat){
    if(stat>=5)return 1.f;
    float multiplier=1.f;
    for(const auto& a:p.harmfulAuras)if(a.statPct[stat])multiplier*=(100.f+float(a.statPct[stat]))/100.f;
    return multiplier;
}
/// 2.91: the creature views whose spell itself carries the amount (fixed per
/// spell - no die, no level term - times the view's stacks), read through the
/// content: the largest MOD_INCREASE_SPEED, the SCHOOL_IMMUNITY mask, the
/// MOD_PERCENT_STAT BASE_PCT multipliers, MOD_PACIFY (1) / PACIFY_SILENCE (2),
/// an any-weapon MOD_WEAPON_CRIT_PERCENT and MOD_SPELL_CRIT_CHANCE.
struct LocalPlayerViewSpellEffects {
    float mountedSpeedAlwaysMultiplier=1.f; // 4.939
    int32_t speedPct=0,critPct=0,spellCritPct=0,mountedSpeedNotStackPct=0; uint8_t schoolImmunity=0,damageImmunity=0/* 4.1901 */,pacify=0,slowPct=0;bool silence=false; // 4.243 a statAura's MOD_SILENCE
    float speedAlwaysMultiplier=1.f; // 4.226 GetTotalAuraMultiplier(SPELL_AURA_MOD_SPEED_ALWAYS)
    std::array<float,5> baseStatMultiplier{1.f,1.f,1.f,1.f,1.f};
    float attackPowerMultiplier=1.f; // 4.1390 GetTotalAuraMultiplier(SPELL_AURA_MOD_ATTACK_POWER_PCT) of the creature views
    // UNIT_MOD_HEALTH's TOTAL_VALUE (MOD_INCREASE_HEALTH) and TOTAL_PCT (MOD_INCREASE_HEALTH_PERCENT: the multipliers
    // multiply) of the creature views.
    int32_t maxHealthFlat=0; float maxHealthMultiplier=1.f;
};
inline LocalPlayerViewSpellEffects localPlayerViewSpellEffects(const LocalRealmPlayer& p,const LocalWorldContent& c){
    LocalPlayerViewSpellEffects e;
    for(const auto& a:p.harmfulAuras){
        const auto* d=c.spell(a.spellId);if(!d)continue;
        const int32_t stacks=std::max<int32_t>(1,a.stacks);
        e.speedPct=std::max<int32_t>(e.speedPct,int32_t(d->npcPlayerSpeedPct)*stacks);
        e.schoolImmunity|=d->npcPlayerSchoolImmunity;e.pacify=std::max(e.pacify,d->npcPlayerPacify);
        if(d->controlProfile==7&&!d->npcOnly&&a.controlKind==5)e.pacify=std::max<uint8_t>(e.pacify,2); // P4 a character's Hex: MOD_PACIFY_SILENCE
        // Unit::HandleStatModifier(BASE_PCT): the multipliers of the auras multiply.
        for(size_t i=0;i<5;++i)if(d->npcPlayerBaseStatPct[i])e.baseStatMultiplier[i]*=std::max(0.f,(100.f+float(int32_t(d->npcPlayerBaseStatPct[i])*stacks+int32_t(a.baseStatLevel[i])*stacks))/100.f);
        e.critPct+=int32_t(d->npcPlayerCritPct)*stacks;e.spellCritPct+=int32_t(d->npcPlayerSpellCritPct)*stacks;
        // UNIT_MOD_ATTACK_POWER's TOTAL_PCT: the multipliers of the auras multiply (Demoralizing Shout 61044).
        if(d->npcPlayerAttackPowerPct)e.attackPowerMultiplier*=std::max(0.f,(100.f+float(int32_t(d->npcPlayerAttackPowerPct)*stacks))/100.f);
        // Withering Roar 48256 (TOTAL_VALUE), Decrepit Fever 29998 (TOTAL_PCT).
        e.maxHealthFlat+=d->npcPlayerMaxHealth*stacks;
        if(d->npcPlayerMaxHealthPct)e.maxHealthMultiplier*=std::max(0.f,(100.f+float(int32_t(d->npcPlayerMaxHealthPct)*stacks))/100.f);
    }
    // Unit::UpdateSpeed: the largest MOD_INCREASE_SPEED, a timed self buff's
    // (Sprint, Dash) among them.
    for(const auto& a:p.statAuras)if(a.remainingMs)if(const auto* d=c.spell(a.spellId);d&&d->buffSpeedPct>0)
        e.speedPct=std::max<int32_t>(e.speedPct,int32_t(float(((d->id==49772&&a.hasProcAmountSnapshot)?int32_t(a.procAmountSnapshot)/* 4.750 */:d->buffSpeedPct)+a.effectModFlat)*(1.f+float(a.effectModPct)/100.f))); // 4.184 the aura's ALL_EFFECTS snapshot
    // a talent rank's MOD_INCREASE_SPEED, the same maximum (the talent index lookup inline).
    if(!p.dead&&c.talentIndexReady&&p.classId>=1&&p.classId<=11)for(auto [id,rank]:p.talents) {
        const std::array<uint32_t,3> key{id,rank,0};
        const auto found=std::lower_bound(c.talentSpellIndex.begin(),c.talentSpellIndex.end(),key);
        if(found==c.talentSpellIndex.end()||(*found)[0]!=id||(*found)[1]!=rank)continue;
        if(const auto* d=c.spell((*found)[2]);d&&d->passive&&d->unsupportedReason.empty()&&d->passiveSpeedPct&&(d->allowableClasses&(1u<<(p.classId-1))))
            e.speedPct=std::max<int32_t>(e.speedPct,d->passiveSpeedPct);
    }
    // Unit::UpdateSpeed's stack bonus: the MOD_SPEED_ALWAYS auras multiply.
    for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* d=c.spell(a.spellId);d&&d->buffSpeedAlwaysPct)e.speedAlwaysMultiplier*=std::max(0.f,1.f+float(d->buffSpeedAlwaysPct)/100.f);
    // and a worn enchantment's (Minor Speed, Cat's Swiftness).
    forEachLocalItemEnchantAmount(p,131,0u,[&](int32_t pct){e.speedPct=std::max<int32_t>(e.speedPct,pct);});
    // and a raid area aura's MOD_INCREASE_SPEED (Aspect of the Pack).
    for(const auto& a:p.areaAuras)if(!p.dead&&a.effective&&(a.effectMask&1)&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* d=c.spell(a.spellId);d&&d->areaAuraProfile&&(d->areaAuraEffectMask&1)) {
            if(d->areaAuraTypes[0]==31)e.speedPct=std::max<int32_t>(e.speedPct,int32_t(a.amount));
            // Crusader Aura: the largest MOD_MOUNTED_SPEED_NOT_STACK.
            if(d->areaAuraTypes[0]==172)e.mountedSpeedNotStackPct=std::max<int32_t>(e.mountedSpeedNotStackPct,int32_t(a.amount));
        }
    // spell_item_with_mount_speed (Riding Crop, Carrot on a Stick, Mithril Spurs) up to level 70: the crop's
    // MOD_MOUNTED_SPEED_NOT_STACK joins the largest, the others' MOD_MOUNTED_SPEED_ALWAYS multiply.
    if(p.level<=70) {
        forEachLocalItemEnchantAmount(p,240,0u,[&](int32_t pct){e.mountedSpeedNotStackPct=std::max(e.mountedSpeedNotStackPct,pct);});
        forEachLocalItemEnchantAmount(p,241,0u,[&](int32_t pct){e.mountedSpeedAlwaysMultiplier*=std::max(0.f,1.f+float(pct)/100.f);});
    }
    // and a known passive's (On a Pale Horse), the largest of them all.
    for(const auto id:p.knownSpells)if(const auto* d=c.spell(id);d&&d->passive&&d->passiveMountedSpeedPct&&d->unsupportedReason.empty())
        e.mountedSpeedNotStackPct=std::max<int32_t>(e.mountedSpeedNotStackPct,d->passiveMountedSpeedPct);
    // and the strongest MOD_DECREASE_SPEED of the character's own (Dazed).
    for(const auto& a:p.statAuras)if(a.remainingMs)if(const auto* d=c.spell(a.spellId);d&&d->buffSlowPct)e.slowPct=std::max(e.slowPct,d->buffSlowPct);
    // a timed buff's SCHOOL_IMMUNITY and MOD_PACIFY (Divine Shield, Hand of Protection).
    for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* d=c.spell(a.spellId);d&&d->unsupportedReason.empty()){e.schoolImmunity|=d->buffSchoolImmunity;e.damageImmunity|=d->buffDamageImmunity;if(d->buffPacify==1||d->buffPacify==2)e.pacify=std::max<uint8_t>(e.pacify,d->buffPacify);e.spellCritPct+=d->buffSpellCritPct;e.critPct+=d->buffWeaponCritPct/* 4.1910 */;if(d->buffPacify==3)e.silence=true;}
    // Player::BuildPlayerRepop's Ghost (8326: MOD_INCREASE_SPEED +50) or a night elf's Wisp (20584: +75).
    if(p.ghost)e.speedPct=std::max<int32_t>(e.speedPct,p.race==4?75:50);
    return e;
}
/// 4.48 the character's timed FEATHER_FALL (1), HOVER (2) and WATER_WALK (4).
inline uint8_t localPlayerMovementAuras(const LocalRealmPlayer& p,const LocalWorldContent& c){
    uint8_t mask=0;
    if(p.ghost)return 4; // 4.989 BuildPlayerRepop: SetWaterWalking(true) for the ghost
    if(p.dead)return 0;
    for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* d=c.spell(a.spellId);d&&d->unsupportedReason.empty())
            mask=uint8_t(mask|(d->buffFeatherFall?1u:0u)|(d->buffHover?2u:0u)|(d->buffWaterWalk?4u:0u));
    return mask;
}
/// 4.49 localPlayerControl with the character's own MOD_STUN (Ice Block):
/// AuraEffect::HandleAuraModStun sets UNIT_STATE_STUNNED on the mage herself.
inline uint8_t localPlayerControl(const LocalRealmPlayer& p,const LocalWorldContent& c){
    uint8_t mask=localPlayerControl(p);
    if(!p.dead)for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* d=c.spell(a.spellId);d&&d->unsupportedReason.empty())mask|=uint8_t((d->buffSelfStun?1u:0u)|d->buffSelfControl); // 4.379 root / fear
    // P4 an item self channel's MOD_ROOT on the channeller (Ravager's Bladestorm 9632): held while the channel lasts.
    if(!p.dead&&p.castChanneling)if(const auto* d=c.spell(p.castingSpellId);d&&d->unsupportedReason.empty()&&d->channelSelfRoot)mask|=2u;
    return mask;
}
/// 4.54 Spell::CheckCasterAuras (Spell.cpp:6898-7065) for a character's cast
/// under a control, its reason or null. A stun refuses a cast without
/// SPELL_ATTR5_ALLOW_WHILE_STUNNED, and with it any stun whose spell has a
/// mechanic outside STUN / FREEZE / HORROR (Barkskin also SAPPED and SLEEP,
/// Hand of Freedom SAPPED and FEAR); else a confuse or a fear refuses a cast
/// without ALLOW_WHILE_CONFUSED / _FLEEING. A refused cast whose own effects
/// grant an immunity is checked again aura by aura: an aura its immunity
/// covers (mechanic, school unless the aura's spell has
/// IMMUNITY_TO_HOSTILE_AND_FRIENDLY_EFFECTS, dispel type) is skipped, a stun
/// then needs ALLOW_WHILE_STUNNED and a STUN mechanic (with the same two
/// exceptions), a confuse or fear its attribute.
inline const char* localCasterControlFailure(const LocalRealmPlayer& p,const LocalWorldContent& c,const LocalSpellDefinition& cast,
                                             uint8_t control,bool usableInStun) {
    constexpr const char* kStunned="Can't do that while stunned";
    constexpr const char* kFleeing="Can't do that while fleeing";
    constexpr const char* kConfused="Can't do that while confused";
    // a charmed character has no client control: nothing it casts goes through (SPELL_FAILED_CHARMED).
    if(control&(32u|64u))return "Can't do that while charmed"; // P4 a character's possession (64) too
    uint32_t extra=0;
    if(cast.id==22812)extra=(1u<<30)|(1u<<24)|(1u<<10); // Barkskin
    if(cast.id==1044)extra=(1u<<30)|(1u<<5); // Hand of Freedom
    // The stun sources: a creature view's MOD_STUN and the character's own (Ice Block).
    struct Source{const LocalSpellDefinition* spell;uint8_t kind;};
    std::vector<Source> sources;
    for(const auto& a:p.harmfulAuras)if(const auto m=localControlKindMask(a.controlKind);m&(1|4|8))sources.push_back({c.spell(a.spellId),uint8_t((m&1)?1:(m&4)?3:4)});
    if(!p.dead)for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* d=c.spell(a.spellId);d&&d->unsupportedReason.empty()&&(d->buffSelfStun||(d->buffSelfControl&4u)))sources.push_back({d,uint8_t(d->buffSelfStun?1:3)});
    const char* reason=nullptr;
    if(control&1u) {
        if(usableInStun) {
            const uint32_t allowed=(1u<<12)|(1u<<13)|(1u<<24)|extra;
            for(const auto& s:sources)if(s.kind==1&&s.spell)
                if(const auto mask=localSpellMechanicMask(*s.spell);mask&&!(mask&allowed)){reason=kStunned;break;}
        } else reason=kStunned;
    } else if((control&8u)&&!(cast.sourceAllowWhileControl&4u))reason=kConfused;
    else if((control&4u)&&!(cast.sourceAllowWhileControl&2u))reason=kFleeing;
    if(!reason||(!cast.castImmuneSchoolMask&&!cast.castImmuneMechanicMask&&!cast.castImmuneDispelMask))return reason;
    for(const auto& s:sources) {
        if(s.spell) {
            const auto mask=localSpellMechanicMask(*s.spell);
            if(mask&cast.castImmuneMechanicMask)continue;
            if((s.spell->schoolMask&cast.castImmuneSchoolMask)&&!s.spell->sourceImmunityToFriendly)continue;
            if(s.spell->dispelType<32&&((1u<<s.spell->dispelType)&cast.castImmuneDispelMask))continue;
            if(s.kind==1&&(!usableInStun||!(mask&((1u<<12)|extra))))return kStunned;
        } else if(s.kind==1)return kStunned;
        if(s.kind==4&&!(cast.sourceAllowWhileControl&4u))return kConfused;
        if(s.kind==3&&!(cast.sourceAllowWhileControl&2u))return kFleeing;
    }
    return nullptr;
}
/// 2.91 ReputationMgr::GetForcedRankIfAny: the reaction rank a creature view's
/// FORCE_REACTION sets for the faction (not the template), or -1.
// the quests' SourceSpellID FORCE_REACTION auras: Player::AddQuest casts the endless aura, abandoning the quest
// removes it (WorldSession::HandleQuestLogRemoveQuest) - here it holds while the quest is in the log or rewarded.
struct LocalQuestForcedReaction { uint32_t quest, faction, rank; };
inline constexpr LocalQuestForcedReaction kLocalQuestForcedReactions[] = {
#include "game/local_quest_forced_reactions_generated.inc"
    {0u,0u,0u}};
inline int localPlayerForcedRank(const LocalRealmPlayer& p,const LocalWorldContent& c,uint32_t faction){
    if(!faction)return -1;
    for(const auto& r:kLocalQuestForcedReactions)if(r.quest&&r.faction==faction&&
        (std::any_of(p.quests.begin(),p.quests.end(),[&](const auto& q){return q.id==r.quest;})||
         std::binary_search(p.completedQuestIds.begin(),p.completedQuestIds.end(),r.quest)))return int(r.rank);
    if(const int worn=localWornForcedRank(p,faction);worn>=0)return worn; // 4.1667 a worn item's equip FORCE_REACTION (the Spectrecles)
    for(const auto& a:p.harmfulAuras)if(const auto* d=c.spell(a.spellId))
        for(size_t i=0;i<d->npcForcedReactionCount&&i<d->npcForcedReactions.size();++i)
            if(d->npcForcedReactions[i].faction==faction)return d->npcForcedReactions[i].rank;
    // a spell_area aura's FORCE_REACTION the character holds as its own aura.
    // P15 or a character aura transcribed with its FORCE_REACTION (characterForcedReaction: the Crab Disguise).
    for(const auto& a:p.statAuras)if(a.remainingMs)if(const auto* d=c.spell(a.spellId);d&&(d->areaAuraSpell||d->characterForcedReaction))
        for(size_t i=0;i<d->npcForcedReactionCount&&i<d->npcForcedReactions.size();++i)
            if(d->npcForcedReactions[i].faction==faction)return d->npcForcedReactions[i].rank;
    return -1;
}
/// Unit::CanUseAttackType: a disarmed character swings without its weapon.
inline bool localPlayerDisarmed(const LocalRealmPlayer& p){ for(const auto& a:p.harmfulAuras)if(a.disarmed)return true; return false; }
/// P4 UNIT_FLAG2_DISARM_OFFHAND / UNIT_FLAG2_DISARM_RANGED on the character (Unit::CanUseAttackType OFF_ATTACK / RANGED_ATTACK).
inline bool localPlayerDisarmedOffHand(const LocalRealmPlayer& p){ for(const auto& a:p.harmfulAuras)if(a.disarmedOffHand)return true; return false; }
inline bool localPlayerDisarmedRanged(const LocalRealmPlayer& p){ for(const auto& a:p.harmfulAuras)if(a.disarmedRanged)return true; return false; }
/// Unit::ApplyCastTimePercentMod's NOT_STACK term on a cast time: a negative
/// amount lengthens the cast (100 + |amount|) %, a positive one shortens it.
inline uint32_t localPlayerCastTimeModified(const LocalRealmPlayer& p,uint32_t castTimeMs){
    const auto pct=localPlayerViewModifiers(p,0).castSpeedPct;
    if(!pct||!castTimeMs)return castTimeMs;
    const float factor=pct<0?(100.f+float(-pct))/100.f:100.f/(100.f+float(pct));
    return uint32_t(std::clamp<int64_t>(int64_t(float(castTimeMs)*factor),1,3600000));
}
/// Unit::IsSpellProhibited: a school lockout refuses a cast of that school.
inline bool localPlayerSchoolLocked(const LocalRealmPlayer& p,uint32_t schoolMask){
    for(const auto& l:p.schoolLockouts)if((l.schoolMask&schoolMask)&&l.remainingMs)return true;
    return false;
}
inline bool validLocalHealingAuraViews(const LocalRealmPlayer& p){
    if(p.healingAuras.size()>kLocalMaxHealingAuraViews)return false;
    for(size_t i=0;i<p.healingAuras.size();++i){const auto& a=p.healingAuras[i];
        if(!a.stacks||!a.spellId||!a.casterGuid||!a.remainingMs||a.remainingMs>a.durationMs||a.durationMs>7200000)return false;
        for(size_t j=0;j<i;++j)if(p.healingAuras[j].spellId==a.spellId&&p.healingAuras[j].casterGuid==a.casterGuid)return false;
    }return true;
}
// Shared by the original UI command and focused host tests.
inline uint64_t localSpellCommandTarget(const LocalSpellDefinition& s,const LocalRealmPlayer& self,
        uint64_t selected,const std::vector<LocalRealmPlayer>& players){
    if(s.damage||s.periodicDamage||s.snarePercent||s.controlProfile)return selected;
    const bool friendly=((s.heal||s.periodicHeal)&&!s.healingSelfOnly)||
        ((s.buffHealth||s.buffArmor||s.buffAbsorb||s.proc.effect!=LocalProcEffect::None)&&!s.buffSelfOnly)||
        s.resurrectHealth; // 4.34 an ally's corpse
    if(friendly&&std::any_of(players.begin(),players.end(),[&](const auto& p){return p.guid==selected;}))return selected;
    return self.guid;
}
}
