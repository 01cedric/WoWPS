#pragma once
#include "game/local_gameplay.hpp"
#include <initializer_list>
#include <utility>

namespace wowee::game {
// Narrow, complete 12340 profiles for the normal Enhancement path to Flurry.
// Cosmetic text, icons and visuals are excluded; every gameplay column must
// match. These profiles do not grant points or bypass tier/prerequisite gates.
template<class Tables>
inline bool localProgressionSourceMatches(const Tables& t,uint32_t row,
        std::initializer_list<std::pair<uint32_t,uint32_t>> populated) {
    for(uint32_t col=1;col<234;++col) {
        if(col>=131&&col<=203)continue;
        uint32_t expected=0;
        for(const auto& [key,value]:populated)if(key==col){expected=value;break;}
        if(t.spells->getUInt32(row,col)!=expected)return false;
    }
    const auto cast=Tables::lookup(t.castIndex,t.spells->getUInt32(row,28));
    const auto range=Tables::lookup(t.rangeIndex,t.spells->getUInt32(row,46));
    if(cast<0||range<0||t.casts->getInt32(cast,1)||t.casts->getInt32(cast,2)||
       t.casts->getInt32(cast,3)||t.ranges->getFloat(range,1)||
       t.ranges->getFloat(range,2)||t.ranges->getFloat(range,3)||t.ranges->getFloat(range,4)||
       t.ranges->getUInt32(range,5))return false;
    if(const auto id=t.spells->getUInt32(row,40)) {
        const auto duration=Tables::lookup(t.durationIndex,id);
        if(duration<0||t.durations->getInt32(duration,1)!=-1||
           t.durations->getInt32(duration,2)||t.durations->getInt32(duration,3)!=-1)return false;
    }
    return true;
}
// Weapon Expertise (rogue talent 1703): MOD_EXPERTISE 5 / 10 on the learner, no
// EquippedItemClass requirement (Player::UpdateExpertise counts it for every weapon).
template<class Tables>
inline bool decodeClientWeaponExpertiseTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    if(!t.spells||t.spells->getFieldCount()!=234||t.spells->getUInt32(row,0)!=d.id||
       d.talentId!=1703||d.allowableClasses!=8||!d.talentRank||d.talentRank>2)return false;
    const uint32_t rank=d.talentRank;
    if(d.id!=(rank==1?30919u:30920u)||!localProgressionSourceMatches(t,row,
       {{4,448},{28,1},{35,101},{40,21},{46,1},{68,0xffffffff},{71,6},{74,1},{80,rank*5-1},
        {86,1},{87,1},{88,1},{95,240},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}}))return false;
    d.passiveExpertise=uint8_t(rank*5);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
// Combat Expertise (paladin talent 1753): MOD_EXPERTISE, MOD_TOTAL_STAT_PERCENTAGE of
// stamina and MOD_CRIT_PCT (melee, ranged and spell: UpdateCritPercentage, UpdateSpellCritChance),
// 2 / 4 / 6 each.
template<class Tables>
inline bool decodeClientCombatExpertiseTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    if(!t.spells||t.spells->getFieldCount()!=234||t.spells->getUInt32(row,0)!=d.id||
       d.talentId!=1753||d.allowableClasses!=2||!d.talentRank||d.talentRank>3)return false;
    const uint32_t rank=d.talentRank,amount=rank*2;
    if(d.id!=31857+rank||!localProgressionSourceMatches(t,row,
       {{4,464},{28,1},{35,101},{46,1},{68,0xffffffff},{71,6},{72,6},{73,6},{74,1},{75,1},{76,1},
        {80,amount-1},{81,amount-1},{82,amount-1},{86,1},{87,1},{88,1},{95,240},{96,137},{97,290},{111,2},
        {122,4194304},{125,4194304},{208,10},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}}))return false;
    d.passiveExpertise=uint8_t(amount);
    d.passiveTotalStatPct={};d.passiveTotalStatPct[2]=uint8_t(amount);
    d.passiveMeleeCritPct=uint8_t(amount);d.passiveSpellCritPct=uint8_t(amount);
    d.requiredItemClass=-1;d.requiredItemSubclasses=0;d.requiredInventoryTypes=0;
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
// a passive talent rank of one self aura and nothing else: MOD_TOTAL_STAT_PERCENTAGE of
// one stat (aura 137, misc 0-4) or MOD_WEAPON_CRIT_PERCENT without an EquippedItemClass (aura 52,
// melee and ranged). Every gameplay column outside the profile must be empty.
template<class Tables>
inline bool decodeClientSimpleStatTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    if(!t.spells||t.spells->getFieldCount()!=234||t.spells->getUInt32(row,0)!=d.id||!d.talentId||!d.talentRank)return false;
    const auto u=[&](uint32_t c){return t.spells->getUInt32(row,c);};
    const int32_t amount=t.spells->getInt32(row,80)+1;
    const uint32_t aura=u(95),misc=u(110);
    // a rank of MECHANIC_DURATION_MOD / _NOT_STACK effects only (Iron Will, Unbreakable Will):
    // Unit::ModSpellDuration takes the strongest negative per mechanic.
    // or MOD_AURA_DURATION_BY_DISPEL_NOT_STACK per dispel type (Pure of Heart).
    // or the attacker's MOD_COMBAT_RESULT_CHANCE against dodge (Weapon Mastery).
    if(aura==232||aura==234||aura==246||aura==248) {
        if(!(u(4)&0x40u)||(u(4)&~0x401d0u)||u(28)!=1||u(46)!=1)return false; // NOT_SHAPESHIFT as for the weapon specializations (4.468)
        std::array<std::pair<uint8_t,int8_t>,3> mechanics{};
        uint8_t speed=0;
        std::array<std::pair<uint8_t,int8_t>,3> dispels{};
        int8_t dodge=0;
        for(uint32_t e=0;e<3;++e) {
            if(!u(71+e)){if(t.spells->getInt32(row,80+e)!=0&&t.spells->getInt32(row,80+e)!=-1)return false;continue;}
            const int32_t v=t.spells->getInt32(row,80+e)+1;const uint32_t a=u(95+e),m=u(110+e);
            // beside the durations a MOD_INCREASE_SPEED (Fleet Footed).
            if(e&&a==31&&!m&&!speed&&v>=1&&v<=100&&u(71+e)==6&&u(74+e)==1&&u(86+e)==1&&!u(116+e)&&!u(98+e)&&!u(89+e)&&!u(113+e)){speed=uint8_t(v);continue;}
            if(a==248&&m==2&&!dodge&&u(71+e)==6&&v<=-1&&v>=-100&&u(74+e)==1&&u(86+e)==1&&!u(116+e)&&!u(98+e)&&!u(89+e)&&!u(113+e)){dodge=int8_t(v);continue;}
            if(a==246&&u(71+e)==6&&m&&m<=9&&v<=-1&&v>=-100&&u(74+e)==1&&u(86+e)==1&&!u(116+e)&&!u(98+e)&&!u(89+e)&&!u(113+e)){dispels[e]={uint8_t(m),int8_t(v)};continue;}
            if(u(71+e)!=6||(a!=232&&a!=234)||!m||m>31||v>-1||v<-100||u(74+e)!=1||u(86+e)!=1||u(116+e)||u(98+e)||u(89+e)||u(113+e))return false;
            mechanics[e]={uint8_t(m),int8_t(v)};
        }
        // every other gameplay column empty: the profile, its effects, class masks (not read for these auras) and the multipliers only
        for(uint32_t col=1;col<234;++col) {
            if(col>=131&&col<=203)continue;
            const bool allowed=col==4||col==28||col==35||col==37||col==38||col==39||col==40||col==46||col==68||col==208||(col>=216&&col<=218)||col==225||(col>=229&&col<=231)||
                (col>=71&&col<=76)||(col>=80&&col<=82)||(col>=86&&col<=88)||(col>=95&&col<=97)||(col>=110&&col<=112)||(col>=122&&col<=130)||(col==7&&u(7)==0x80000u);
            if(!allowed&&u(col))return false;
        }
        if(t.spells->getInt32(row,68)!=-1)return false;
        if(const auto id=u(40)){const auto dur=Tables::lookup(t.durationIndex,id);
            if(dur<0||t.durations->getInt32(dur,1)!=-1)return false;}
        d.passiveMechanicDuration=mechanics;
        d.passiveSpeedPct=speed; // 4.501
        d.passiveDispelDuration=dispels; // 4.502
        d.passiveTargetDodgePct=dodge; // 4.503
        d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
    }
    const bool weaponAura=aura==79||aura==52||aura==280||aura==54; // 4.511 MOD_HIT_CHANCE with a weapon (Precision)
    // MOD_ARMOR_PENETRATION_PCT with a weapon (Mace Specialization) // 4.468 / 4.469 the auras that may carry a weapon requirement
    // a weapon specialization may carry NOT_SHAPESHIFT (0x40000) and AttributesEx5 0x10000: neither bears on a passive.
    if(!(u(4)&0x40u)||(u(4)&~(weaponAura?0x401d0u:0x1d0u))||u(71)!=6||u(74)!=1||u(86)!=1||((aura==87||aura==229||aura==72)?(amount>-1||amount<-100):(aura==285||aura==182||(aura==35&&misc==6))?(amount<1||amount>1000):(amount<1||amount>100)))return false;
    if(!((aura==137&&misc<=4)||(aura==52&&!misc)||aura==49||aura==47||(aura==57&&!misc)||(aura==79&&misc==1)||(aura==79&&misc==127&&t.spells->getInt32(row,68)==2)||(aura==166&&!misc)||(aura==87&&misc&&misc<=127)||(aura==79&&misc&&misc<=126&&!(misc&1u)&&t.spells->getInt32(row,68)==-1)||(aura==71&&misc&&misc<=127)||(aura==142&&misc==1)/* 4.480 */||(aura==174&&misc&&misc<=126&&u(113)<=4)/* 4.483 */||(aura==154&&!misc)/* 4.484 */||(aura==65&&!misc)/* 4.485 */||(aura==175&&misc<=4)/* 4.487 */||(aura==199&&misc&&misc<=127)/* 4.489 */||(aura==118&&misc==127)/* 4.492 */||(aura==182&&misc==1&&u(113)<=4)/* 4.493 armor only */||(aura==212&&misc<=4)/* 4.494 */||(aura==110&&misc==3)/* 4.495 energy */||(aura==35&&(misc==3||misc==6))/* 4.496 */||(aura==31&&!misc)/* 4.497 */||(aura==229&&misc==127)/* 4.500 MOD_AOE_DAMAGE_AVOIDANCE */||(aura==268&&misc<=4)/* 4.516 */||(aura==54&&!misc&&t.spells->getInt32(row,68)==2)/* 4.511 */||(aura==72&&misc&&misc<=127)/* 4.504 MOD_POWER_COST_SCHOOL_PCT */||(aura==168&&misc&&misc<0x8000u)/* 4.498 creature type mask */||(aura==285&&misc==1)/* 4.490 */||(aura==280&&t.spells->getInt32(row,68)==2)/* 4.488 the misc is not read for a weapon requirement */||(aura==55&&misc<=127)/* 4.486 m_modSpellHitChance: the misc is not read */||(aura==122&&!misc)||(aura==136&&misc==127)))return false; // 4.473 MOD_OFFHAND_DAMAGE_PCT, MOD_HEALING_DONE_PERCENT // 4.470 MOD_ATTACK_POWER_PCT, 4.471 MOD_DAMAGE_PERCENT_TAKEN // 4.469 an all-school weapon specialization is weapon damage only
    // a MOD_TOTAL_STAT_PERCENTAGE rank may hold further self effects of another stat's
    // MOD_TOTAL_STAT_PERCENTAGE or MOD_EXPERTISE (Combat Experience, Veteran of the Third War).
    // or a base armor percentage with a MECHANIC_DURATION_MOD (Toughness: snares).
    uint8_t extraMask=0;std::array<uint8_t,5> extraStat{};uint8_t extraExpertise=0,extraCastSpeed=0;std::pair<uint8_t,int8_t> extraMechanic{};
    // or dodge / parry with a MECHANIC_DURATION_MOD_NOT_STACK (Unit::ModSpellDuration: the strongest negative of both kinds).
    // or a stat's spell damage with the same or another stat's healing (Spiritual Guidance, Lunar Guidance).
    int32_t extraHealingPct=-1;uint32_t extraHealingStat=0;
    if(aura==174&&u(72)) {
        const int32_t v=t.spells->getInt32(row,81)+1;
        if(u(72)!=6||u(96)!=175||u(75)!=1||u(87)!=1||u(111)>4||u(114)||u(117)||u(73)||v<1||v>100)return false;
        extraHealingPct=v;extraHealingStat=u(111);
    }
    // or an attack power per armor with a rank-marker DUMMY effect (Bladed Armor, as Armored to the Teeth).
    bool extraDummy=false;
    if(aura==285&&u(72)) {
        if(u(72)!=3||u(96)||u(111)||u(75)!=1||u(87)>1||u(117)||u(73)||t.spells->getInt32(row,81)<0||t.spells->getInt32(row,81)>9)return false;
        extraDummy=true;
    }
    // or a creature-type damage with an all-school MOD_DAMAGE_PERCENT_DONE (Crusade).
    int32_t extraAllDamage=0;
    if(aura==168&&u(72)) {
        const int32_t v=t.spells->getInt32(row,81)+1;
        if(u(72)!=6||u(96)!=79||u(111)!=127||u(75)!=1||u(87)!=1||u(117)||u(73)||v<1||v>100)return false;
        extraAllDamage=v;
    }
    // or a spell-school damage with the same schools' spell critical (Arcane Instability)
    // or their MOD_DAMAGE_PERCENT_TAKEN increase (Playing with Fire).
    int32_t extraSchoolCrit=0,extraSchoolTaken=0;
    if(aura==79&&!(misc&1u)&&misc&&t.spells->getInt32(row,68)==-1&&u(72)) {
        const int32_t v=t.spells->getInt32(row,81)+1;
        if(u(72)!=6||(u(96)!=71&&u(96)!=87)||u(111)!=misc||u(75)!=1||u(87)!=1||u(117)||u(73)||v<1||v>100)return false;
        if(u(96)==71)extraSchoolCrit=v;else extraSchoolTaken=v;
    }
    // or a healing taken percentage with a healing done percentage (63646…).
    int32_t extraHealingDone=0;
    if(aura==118&&u(72)) {
        const int32_t v=t.spells->getInt32(row,81)+1;
        if(u(72)!=6||u(96)!=136||u(111)!=127||u(75)!=1||u(87)!=1||u(117)||u(73)||v<1||v>100)return false;
        extraHealingDone=v;
    }
    // or a school's spell hit with that school's MOD_THREAT or MOD_DAMAGE_PERCENT_TAKEN.
    int32_t extraThreat=0,extraTaken=0;uint32_t extraSchoolMask=0;
    // or a school cost reduction with a school's MOD_THREAT (Frost Channeling).
    if((aura==199||aura==72)&&u(72)) {
        const int32_t v=t.spells->getInt32(row,81)+1;const uint32_t a=u(96),m=u(111);
        if(u(72)!=6||(a!=10&&a!=87)||(aura==72&&a!=10)||!m||m>127||u(75)!=1||u(87)!=1||u(117)||u(73)||v>-1||v<-100)return false;
        if(a==10)extraThreat=v;else extraTaken=v;extraSchoolMask=m;
    }
    // or a weapon-free melee critical with a spell critical (Conviction-style ranks).
    int32_t extraSpellCrit=0;
    // or a weapon's MOD_CRIT_DAMAGE_BONUS (Poleaxe Specialization: physical).
    int32_t extraCritDamage=0;uint32_t extraCritDamageMask=0;
    if(aura==52&&u(72)&&u(96)==163) {
        const int32_t v=t.spells->getInt32(row,81)+1;
        if(u(72)!=6||!u(111)||u(111)>127||u(75)!=1||u(87)>1||u(117)||u(73)||u(114)||v<1||v>100)return false;
        extraCritDamage=v;extraCritDamageMask=u(111);
    }
    if(aura==52&&u(72)&&u(96)==57) { // 4.512 with a weapon too (Dark Conviction); the crit is gated by localSpellEquipmentReady
        const int32_t v=t.spells->getInt32(row,81)+1;
        if(u(72)!=6||u(96)!=57||u(111)||u(75)!=1||u(87)!=1||u(117)||u(73)||v<1||v>100)return false;
        extraSpellCrit=v;
    }
    // or a spell hit chance with a MOD_POWER_COST_SCHOOL_PCT (Elemental Precision).
    int32_t extraCostPct=0;uint32_t extraCostMask=0;
    if(aura==55&&u(72)) {
        const int32_t v=t.spells->getInt32(row,81)+1;
        if(u(72)!=6||u(96)!=72||u(75)!=1||u(87)!=1||!u(111)||u(111)>127||u(117)||u(73)||v>-1||v<-100)return false;
        extraCostPct=v;extraCostMask=u(111);
    }
    // or a weapon's MOD_HIT_CHANCE with MOD_SPELL_HIT_CHANCE (Precision: poisons).
    int32_t extraSpellHit=0,extraOffhand=0;
    if(aura==54&&u(72)) {
        const int32_t v=t.spells->getInt32(row,81)+1;
        if(u(72)!=6||(u(96)!=55&&u(96)!=122)||u(75)!=1||u(87)>1/* 4.513 a target-none second effect inherits the self target (Nerves of Cold Steel) */||u(117)||u(73)||u(114)||u(111)||v<1||v>100)return false;
        if(u(96)==55)extraSpellHit=v;else extraOffhand=v; // 4.512 or MOD_OFFHAND_DAMAGE_PCT (Nerves of Cold Steel)
    }
    // or an attack power of a stat with the same stat's ranged attack power (Hunter vs. Wild).
    int32_t extraRangedApStat=0;
    if(aura==268&&u(72)) {
        const int32_t v=t.spells->getInt32(row,81)+1;
        if(u(72)!=6||u(96)!=212||u(111)!=misc||u(75)!=1||u(87)>1||u(117)||u(73)||u(114)||v<1||v>100)return false;
        extraRangedApStat=v;
    }
    // or dodge with a MOD_MELEE_HASTE (Lightning Reflexes).
    uint8_t extraHaste=0;
    if(aura==49&&u(72)==6&&u(96)==138&&!u(73)) {
        const int32_t v=t.spells->getInt32(row,81)+1;
        if(u(75)!=1||u(87)!=1||u(111)||u(117)||v<1||v>100)return false;
        extraHaste=uint8_t(v);
    }
    if(aura==137||aura==142||aura==31||((aura==49||aura==47)&&!extraHaste))for(uint32_t e=1;e<3;++e)if(u(71+e)) {
        const int32_t v=t.spells->getInt32(row,80+e)+1;const uint32_t a=u(95+e),m=u(110+e);
        if(u(71+e)!=6||u(74+e)!=1||u(86+e)!=1||u(116+e))return false;
        if(aura==142||aura==49||aura==47||aura==31||(aura==137&&a==232)){if((a!=232&&a!=234)||((aura==142||aura==137)&&a!=232)||!m||m>31||v>-1||v<-100||extraMechanic.first)return false;extraMechanic={uint8_t(m),int8_t(v)};}
        else {
            if(v<1||v>100||!((a==137&&m<=4&&m!=misc&&!extraStat[m])||(a==240&&!m&&!extraExpertise)||(aura==137&&a==65&&!extraCastSpeed)))return false; // 4.510 MOD_CASTING_SPEED_NOT_STACK reads no misc (Enlightenment)
            if(a==137)extraStat[m]=uint8_t(v);else if(a==65)extraCastSpeed=uint8_t(v);else extraExpertise=uint8_t(v);
        }
        extraMask|=uint8_t(1u<<e);
    }
    if(extraHaste||extraHealingPct>0||extraCostPct||extraSpellCrit||extraThreat||extraTaken||extraDummy||extraHealingDone||extraAllDamage||extraSchoolCrit||extraSchoolTaken||extraSpellHit||extraOffhand||extraCritDamage||extraRangedApStat)extraMask=2u;
    const auto extraColumn=[&](uint32_t col){
        for(uint32_t e=1;e<3;++e)if((extraMask>>e)&1u)
            if(col==71+e||col==74+e||col==80+e||col==86+e||col==95+e||col==110+e)return true;
        return false;};
    for(uint32_t col=1;col<234;++col) {
        if(col>=131&&col<=203)continue;
        if(extraColumn(col))continue;
        switch(col){case 4:case 28:case 35:case 37:case 38:case 39:case 40:case 46:case 71:case 74:case 80:case 86:case 95:case 110:
            case 208:case 216:case 217:case 218:case 225:case 229:case 230:case 231:continue;
            case 68:if(t.spells->getInt32(row,68)!=-1&&!(weaponAura&&t.spells->getInt32(row,68)==2))return false;continue;
            case 69:case 70:if(!weaponAura&&u(col))return false;continue;
            case 9:if(u(9)&&!(weaponAura&&u(9)==0x10000u)&&!(aura==285&&u(9)==0x200u))return false;continue; // 4.468 a weapon specialization's subclass / inventory types
            case 75:case 76:if(u(col)>1)return false;continue; // an unused effect's die side 1
            case 6:if(u(6)&&!(aura==268&&u(6)==4u))return false;continue; // 4.516 SPELL_ATTR2_IGNORE_LINE_OF_SIGHT on a self passive (Hunter vs. Wild)
            case 7:if(u(7)&&!(aura==87&&u(7)==0x80000u)&&!(aura==268&&u(7)==0x10000000u))return false;continue; // 4.472 SPELL_ATTR3_INSTANT_TARGET_PROCS: no procs on this passive
            case 81:case 82:if(u(col)&&!(u(col)==0xffffffffu&&!u(col-9))&&!(aura==35&&col==81&&u(81)==7u&&!u(72)))return false;continue; // 4.472 an unused effect's base points -1; 4.767 or Runic Power Mastery 2's leftover 7 beside no effect (SpellInfo skips effect 0)
            case 122:case 123:case 124:case 125:case 126:case 127:case 128:case 129:case 130:if(u(col)&&aura!=87&&aura!=72&&aura!=136&&aura!=71&&aura!=137&&aura!=174&&aura!=175&&aura!=55&&aura!=199&&aura!=212&&aura!=35&&!(aura==79&&!(misc&1u)))return false;continue; // 4.479 MOD_TOTAL_STAT_PERCENTAGE too // 4.472 MOD_DAMAGE_PERCENT_TAKEN, 4.473 MOD_HEALING_DONE_PERCENT, 4.474 MOD_DAMAGE_PERCENT_DONE ignore class masks
            case 114:if(u(114)&&!extraCostPct)return false;continue; // 4.486 the cost aura's MiscValueB (not read)
 case 209:case 210:case 211:if(u(col)&&aura!=35)return false;continue; // 4.496 the talent's own family flags (Vigor), read by nothing for this aura
            case 87:case 88:if(u(col)&&!(u(col)==1&&!u(col-15)))return false;continue; // 4.494 an unused effect's self target
            case 113:if(u(113)&&aura!=174&&aura!=182&&aura!=72)return false;continue; // 4.504 the cost aura's MiscValueB (not read); 4.483 the spell damage's stat (MiscValueB)
            case 14:continue; // 4.521 StancesNot: a learned passive ignores it (IsRemovedOnShapeLost / IsNeedCastPassiveSpellAtLearn read Stances only)
            case 215:if(u(215)&&u(215)!=0xffffffffu)return false;continue; // 4.474 StanceBarOrder -1: client UI only
            default:if(u(col))return false;}
    }
    const auto cast=Tables::lookup(t.castIndex,u(28));const auto range=Tables::lookup(t.rangeIndex,u(46));
    if(cast<0||range<0||t.casts->getInt32(cast,1)||t.casts->getInt32(cast,2)||t.casts->getInt32(cast,3)||
       (!(aura==268&&u(46)==13)&&(t.ranges->getFloat(range,1)||t.ranges->getFloat(range,2)||t.ranges->getFloat(range,3)||t.ranges->getFloat(range,4))))return false; // 4.516 an anywhere range on a self passive
    if(const auto id=u(40)){const auto dur=Tables::lookup(t.durationIndex,id);
        if(dur<0||t.durations->getInt32(dur,1)!=-1||t.durations->getInt32(dur,3)!=-1)return false;}
    if(aura==137){d.passiveTotalStatPct=extraStat;d.passiveTotalStatPct[misc]=uint8_t(amount);if(extraExpertise)d.passiveExpertise=extraExpertise;if(extraCastSpeed)d.passiveCastSpeedPct=extraCastSpeed;
        if(extraMechanic.first){d.passiveMechanicDuration={};d.passiveMechanicDuration[0]=extraMechanic;}} // 4.479, 4.491 a stat with a snare duration
    else if(aura==49){d.passiveDodgePct=uint8_t(amount);d.passiveMeleeHastePct=extraHaste;d.passiveMechanicDuration={};d.passiveMechanicDuration[0]=extraMechanic;} // 4.481
    else if(aura==47){d.passiveParryPct=uint8_t(amount);d.passiveMechanicDuration={};d.passiveMechanicDuration[0]=extraMechanic;}
    else if(aura==57)d.passiveSpellCritPct=uint8_t(amount);
    else if(aura==166)d.passiveAttackPowerPct=uint8_t(amount);
    else if(aura==71){d.passiveSchoolCritPct=uint8_t(amount);d.passiveSchoolCritMask=uint8_t(misc);} // 4.475
    else if(aura==168){d.passiveVersusPct=uint8_t(amount);d.passiveVersusMask=misc; // 4.498
        if(extraAllDamage){d.passivePhysicalDamagePct=uint8_t(extraAllDamage);d.requiredItemClass=-1;d.requiredItemSubclasses=0;d.requiredInventoryTypes=0;
            d.passiveSchoolDonePct=uint8_t(extraAllDamage);d.passiveSchoolDoneMask=126;}}
    else if(aura==31){d.passiveSpeedPct=uint8_t(amount);d.passiveMechanicDuration={};d.passiveMechanicDuration[0]=extraMechanic;} // 4.497
    else if(aura==35){if(misc==3)d.passiveMaxEnergy=uint8_t(amount);else{if(amount%10||amount/10>255)return false;d.passiveMaxRunicPower=uint8_t(amount/10);}} // 4.496 runic power in tenths
    else if(aura==110)d.passiveEnergyRegenPct=uint8_t(amount); // 4.495
    else if(aura==72){d.passiveSchoolCostPct=int8_t(amount);d.passiveSchoolCostMask=uint8_t(misc); // 4.504 Frost Channeling
        if(extraThreat){d.passiveSchoolThreatPercent=int16_t(extraThreat);d.passiveSchoolThreatMask=uint8_t(extraSchoolMask);}}
    else if(aura==229)d.passiveAoeAvoidancePct=int8_t(amount); // 4.500 Enveloping Shadows
    else if(aura==268){d.passiveMeleeApStatPct=uint8_t(amount);d.passiveMeleeApStat=uint8_t(misc); // 4.516
        if(extraRangedApStat){d.passiveRangedApStatPct=uint8_t(extraRangedApStat);d.passiveRangedApStat=uint8_t(misc);}}
    else if(aura==54){d.passiveWeaponHitPct=uint8_t(amount);d.passiveSpellHitPct=uint8_t(extraSpellHit);d.passiveOffhandDamagePct=uint8_t(extraOffhand);d.requiredItemClass=2; // 4.511 Precision
        d.requiredItemSubclasses=u(69);d.requiredInventoryTypes=u(70);if(!d.requiredItemSubclasses)return false;}
    else if(aura==212){d.passiveRangedApStatPct=uint8_t(amount);d.passiveRangedApStat=uint8_t(misc);} // 4.494
    else if(aura==182){d.passiveArmorStatPct=uint8_t(amount);d.passiveArmorStat=uint8_t(u(113));} // 4.493
    else if(aura==118){d.passiveHealingTakenPct=uint8_t(amount);d.passiveHealingDonePct=uint8_t(extraHealingDone);} // 4.492
    else if(aura==285)d.passiveArmorAttackPowerDivisor=uint16_t(amount); // 4.490 GetArmor() / amount
    else if(aura==199){d.passiveSchoolHitPct=uint8_t(amount);d.passiveSchoolHitMask=uint8_t(misc); // 4.489
        if(extraThreat){d.passiveSchoolThreatPercent=int16_t(extraThreat);d.passiveSchoolThreatMask=uint8_t(extraSchoolMask);}
        if(extraTaken){d.passiveSchoolTakenPct=int8_t(extraTaken);d.passiveSchoolTakenMask=uint8_t(extraSchoolMask);}}
    else if(aura==280){d.passiveArmorPenetrationPct=uint8_t(amount);d.requiredItemClass=2;d.requiredItemSubclasses=u(69);d.requiredInventoryTypes=u(70);if(!d.requiredItemSubclasses)return false;} // 4.488
    else if(aura==175){d.passiveHealingStatPct=uint8_t(amount);d.passiveHealingStat=uint8_t(misc);} // 4.487
    else if(aura==55){d.passiveSpellHitPct=uint8_t(amount);d.passiveSchoolCostPct=int8_t(extraCostPct);d.passiveSchoolCostMask=uint8_t(extraCostMask);} // 4.486
    else if(aura==65)d.passiveCastSpeedPct=uint8_t(amount); // 4.485
    else if(aura==154)d.passiveStealthLevel=uint8_t(amount); // 4.484
    else if(aura==174){d.passiveSpellPowerStatPct=uint8_t(amount);d.passiveSpellPowerStatMask=uint8_t(misc);d.passiveSpellPowerStat=uint8_t(u(113));
        if(extraHealingPct>0){d.passiveHealingStatPct=uint8_t(extraHealingPct);d.passiveHealingStat=uint8_t(extraHealingStat);}} // 4.483
    else if(aura==142){d.passiveEquipmentArmorPct=uint8_t(amount);d.passiveMechanicDuration={};d.passiveMechanicDuration[0]=extraMechanic;} // 4.480 Toughness
    else if(aura==122)d.passiveOffhandDamagePct=uint8_t(amount); // 4.473 Dual Wield Specialization
    else if(aura==136)d.passiveHealingDonePct=uint8_t(amount); // 4.473 Purification
    else if(aura==87){d.passiveSchoolTakenPct=int8_t(amount);d.passiveSchoolTakenMask=uint8_t(misc);}
    else if(aura==79&&!(misc&1u)){d.passiveSchoolDonePct=uint8_t(amount);d.passiveSchoolDoneMask=uint8_t(misc); // 4.474
        if(extraSchoolCrit){d.passiveSchoolCritPct=uint8_t(extraSchoolCrit);d.passiveSchoolCritMask=uint8_t(misc);} // 4.509
        if(extraSchoolTaken){d.passiveSchoolTakenPct=int8_t(extraSchoolTaken);d.passiveSchoolTakenMask=uint8_t(misc);}}
    else if(aura==79){d.passivePhysicalDamagePct=uint8_t(amount);d.requiredItemClass=int8_t(t.spells->getInt32(row,68));
        d.requiredItemSubclasses=u(69);d.requiredInventoryTypes=u(70);if(d.requiredItemClass>=0&&!d.requiredItemSubclasses)return false;}
    else {d.passiveMeleeCritPct=uint8_t(amount);d.requiredItemClass=int8_t(t.spells->getInt32(row,68)); // 4.469 a weapon-qualified one too
        d.requiredItemSubclasses=u(69);d.requiredInventoryTypes=u(70);if(d.requiredItemClass>=0&&!d.requiredItemSubclasses)return false;
        if(extraSpellCrit)d.passiveSpellCritPct=uint8_t(extraSpellCrit);
        if(extraCritDamage){d.passiveCritDamagePct=uint8_t(extraCritDamage);d.passiveCritDamageMask=uint8_t(extraCritDamageMask);}} // 4.514 // 4.487
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientProgressionTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    if(!t.spells||t.spells->getFieldCount()!=234||t.spells->getUInt32(row,0)!=d.id||
       d.allowableClasses!=64||!d.talentRank||d.talentRank>5)return false;
    const uint32_t rank=d.talentRank;
    if(d.talentId==614) {
        if(d.id!=17484+rank||!localProgressionSourceMatches(t,row,
           {{4,464},{28,1},{35,101},{46,1},{68,0xffffffff},{71,6},{74,1},
            {80,rank*2-1},{86,1},{95,137},{110,3},{216,0x3f800000},
            {217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000},
            {230,0x3f800000},{231,0x3f800000}}))return false;
        d.passiveTotalStatPct={};d.passiveTotalStatPct[3]=uint8_t(rank*2);
    } else if(d.talentId==613) {
        constexpr uint32_t ids[]={16255,16302,16303,16304,16305};
        if(d.id!=ids[rank-1]||!localProgressionSourceMatches(t,row,
           {{4,464},{28,1},{35,101},{39,1},{46,1},{68,0xffffffff},
            {71,6},{72,6},{74,1},{75,1},{80,rank-1},{81,rank-1},{86,1},{87,1},
            {95,52},{96,57},{216,0x3f800000},{217,0x3f800000},
            {218,0x3f800000},{225,1}}))return false;
        d.passiveMeleeCritPct=uint8_t(rank);d.passiveSpellCritPct=uint8_t(rank);
        d.requiredItemClass=-1;d.requiredItemSubclasses=0;d.requiredInventoryTypes=0;
    } else if(d.talentId==605) {
        if(rank>2||d.id!=(rank==1?16262u:16287u))return false;
        const bool valid=rank==1?localProgressionSourceMatches(t,row,
           {{4,464},{28,1},{35,101},{40,21},{46,1},{68,0xffffffff},{71,6},{74,1},
            {80,uint32_t(-1001)},{86,1},{95,107},{107,2048},{110,10},{122,2048},
            {208,11},{216,0x3f800000},{225,1},{229,0x3f800000},
            {230,0x3f800000},{231,0x3f800000}}):localProgressionSourceMatches(t,row,
           {{4,464},{28,1},{35,101},{46,1},{68,0xffffffff},{71,6},{72,6},{74,1},{75,1},
            {80,uint32_t(-2001)},{81,0xffffffff},{86,1},{87,1},{95,107},{96,108},
            {110,10},{111,14},{122,2048},{125,2048},{208,11},{211,8},
            {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},
            {229,0x3f800000},{231,0x3f800000}});
        if(!valid)return false;
        d.passiveCastModifiers={};auto& mod=d.passiveCastModifiers[0];
        mod.active=true;mod.operation=10;mod.percentage=false;
        mod.amount=-int32_t(rank*1000);mod.mask={2048,0,0};
        // Rank 2's second effect is the source zero-percent cost marker.
        // Its complete zero profile was checked above; it changes no cost.
    } else return false;
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
}
