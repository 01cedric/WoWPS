#pragma once
#include "game/local_gameplay.hpp"
#include <array>
#include <initializer_list>
#include <utility>
#include <vector>

namespace wowee::game {
// Pinned build 12340 source closure, see the source audit.
// Exact gameplay records prevent partial admission of additional effects.
template<class Tables>
inline bool warriorProgressionSourceMatches(const Tables& t,uint32_t row,uint32_t id,
        std::initializer_list<std::pair<uint32_t,uint32_t>> populated) {
    if(!t.spells||t.spells->getFieldCount()!=234||t.spells->getUInt32(row,0)!=id)return false;
    for(uint32_t col=1;col<234;++col) {
        if(col>=131&&col<=203)continue;
        uint32_t expected=0;
        for(const auto& [key,value]:populated)if(key==col){expected=value;break;}
        if(t.spells->getUInt32(row,col)!=expected)return false;
    }
    return true;
}
template<class Tables>
inline bool warriorProgressionSelfTables(const Tables& t,uint32_t durationId=0,int32_t durationMs=0) {
    if(!t.casts||!t.ranges||!t.durations)return false;
    const auto cast=Tables::lookup(t.castIndex,1),range=Tables::lookup(t.rangeIndex,1);
    if(cast<0||range<0)return false;
    for(uint32_t col=1;col<=3;++col)if(t.casts->getUInt32(cast,col))return false;
    for(uint32_t col=1;col<=5;++col)if(t.ranges->getUInt32(range,col))return false;
    if(durationId) {
        const auto duration=Tables::lookup(t.durationIndex,durationId);
        if(duration<0||t.durations->getInt32(duration,1)!=durationMs||
           t.durations->getInt32(duration,2)||t.durations->getInt32(duration,3)!=durationMs)return false;
    }
    return true;
}
template<class Tables>
inline bool decodeClientWarriorProgressionTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                                LocalSpellDefinition* internalAura=nullptr) {
    if(d.allowableClasses!=1||!d.talentRank)return false;
    const uint32_t rank=d.talentRank;
    if(d.talentId==2250) { // Armored to the Teeth: TOTAL armor /108, /54, /36.
        constexpr uint32_t ids[]={61216,61221,61222};
        if(rank>3||d.id!=ids[rank-1])return false;
        const uint32_t divisor=108/rank;
        if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{9,512},{28,1},{35,101},{39,1},{46,1},
            {68,0xffffffff},{71,6},{72,3},{74,1},{75,1},{80,divisor-1},{81,rank-1},{86,1},
            {95,285},{110,1},{122,196608},{123,128},{125,196608},{126,128},{208,4},
            {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}})||
            !warriorProgressionSelfTables(t))return false;
        // Effect3 is the source dummy rank/tooltip marker, not another AP grant.
        d.passiveArmorAttackPowerDivisor=uint16_t(divisor);
    } else if(d.talentId==1581) { // Dual Wield Specialization: offhand only.
        if(rank>5||d.id!=23583+rank)return false;
        if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{28,1},{35,101},{40,21},{46,1},
            {68,0xffffffff},{71,6},{74,1},{80,rank*5-1},{86,1},{95,122},{208,4},
            {216,0x3f800000},{225,1},{229,0x3f800000}})||
            !warriorProgressionSelfTables(t,21,-1))return false;
        d.passiveOffhandDamagePct=uint8_t(rank*5);
    } else if(d.talentId==1657) { // Precision: globally active while a fitting weapon is usable.
        if(rank>3||d.id!=29589+rank)return false;
        if(!warriorProgressionSourceMatches(t,row,d.id,{{4,448},{28,1},{35,101},{40,21},{46,1},
            {68,2},{69,173555},{71,6},{74,1},{80,rank-1},{86,1},{95,54},
            {216,0x3f800000},{225,1},{229,0x3f800000}})||
            !warriorProgressionSelfTables(t,21,-1))return false;
        d.passiveWeaponHitPct=uint8_t(rank);d.requiredItemClass=2;
        d.requiredItemSubclasses=173555;d.requiredInventoryTypes=0;
    } else if(d.talentId==661) { // Blood Craze: incoming damage critical -> one percent regeneration.
        constexpr uint32_t ids[]={16487,16489,16492},children[]={16488,16490,16491};
        if(rank>3||d.id!=ids[rank-1])return false;
        const uint32_t childId=children[rank-1],interval=3000/rank;
        if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{28,1},{34,664232},{35,100},{46,1},
            {68,0xffffffff},{71,6},{86,1},{95,42},{116,childId},{216,0x3f800000},
            {217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000},{230,0x3f800000},{231,0x3f800000}})||
            !warriorProgressionSelfTables(t))return false;
        const auto child=Tables::lookup(t.spellIndex,childId);
        if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),childId,{
            {4,16777232},{8,524416},{9,8},{28,1},{35,101},{40,32},{46,1},
            {68,0xffffffff},{71,6},{74,1},{86,1},{95,20},{98,interval},
            {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{230,0x3f800000},{231,0x3f800000}})||
            !warriorProgressionSelfTables(t,32,6000))return false;
        LocalSpellDefinition aura;aura.id=childId;aura.clientSpell=true;aura.triggeredOnly=true;
        aura.allowableClasses=1;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=1;
        aura.durationMs=6000;aura.periodicIntervalMs=interval;aura.periodicHealMaxHealthPct=1;
        aura.procParentTalentId=661;aura.baseLevel=1;
        aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
        LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=childId;
        proc.flags=664232;proc.chance=100;proc.amount=1;proc.schoolMask=1;
        proc.hitMask=LocalProcHitCritical;proc.spellTypeMask=1;
        d.proc=proc;
        if(internalAura)*internalAura=std::move(aura);
    } else if(d.talentId==165) { // Death Wish: BOTH outgoing benefit and incoming penalty.
        if(rank!=1||d.id!=12292)return false;
        if(!warriorProgressionSourceMatches(t,row,d.id,{{2,9},{3,31},{4,134479888},{5,98304},{28,1},
            {29,180000},{35,101},{38,30},{39,30},{40,9},{41,1},{42,100},{46,1},{68,0xffffffff},
            {71,6},{73,6},{74,1},{75,1},{76,1},{80,19},{81,0xffffffff},{82,4},{86,1},{88,1},
            {95,79},{97,87},{110,1},{112,127},{205,133},{206,1500},{208,4},{209,1048576},
            {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}})||
            !warriorProgressionSelfTables(t,9,30000))return false;
        d.physicalDamageDonePct=20;d.damageTakenPct=5;d.durationMs=30000;
        d.resourceType=1;d.mana=10;d.cooldownMs=180000;d.globalCooldownMs=1500;
        d.schoolMask=1;d.spellFamily=4;d.spellFamilyFlags={1048576,0,0};
        d.baseLevel=30;d.castTimeMs=0;d.range=0;d.passive=false;
        d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
    } else return false;
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientSpiritTapTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                       LocalSpellDefinition* internalAura=nullptr) {
    // Spirit Tap: PROC_FLAG_KILL (spell_proc-less, SpellMgr adds
    // PROC_ATTR_REQ_EXP_OR_HONOR) -> 15271, +100% spirit and 83% casting regen.
    constexpr uint32_t ids[]={15270,15335,15336},chances[]={33,66,100};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=16||d.talentId!=465||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{28,1},{34,2},{35,chances[rank-1]},{46,1},
        {68,0xffffffff},{71,6},{74,1},{80,0xffffffff},{86,1},{95,42},{116,15271},{216,0x3f800000},
        {217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000},{230,0x3f800000},{231,0x3f800000}})||
        !warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,15271);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),15271,{
        {2,1},{4,0x8000000},{28,1},{35,101},{40,8},{46,1},{68,0xffffffff},{71,6},{72,6},{74,1},{75,1},
        {80,99},{81,82},{86,1},{87,1},{95,137},{96,134},{110,4},{208,6},{210,4096},{211,1024},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,32},{230,0x3f800000},{231,0x3f800000}})||
        !warriorProgressionSelfTables(t,8,15000))return false;
    LocalSpellDefinition aura;aura.id=15271;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=16;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=32;aura.dispelType=1;
    aura.durationMs=15000;aura.buffStatPctEach[4]=100;aura.buffManaRegenInterruptPct=83;
    aura.spellFamily=6;aura.spellFamilyFlags={0,4096,1024};
    aura.procParentTalentId=465;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=15271;
    proc.flags=2;proc.chance=uint8_t(chances[rank-1]);proc.amount=100;proc.schoolMask=1;
    proc.attributesMask=0x1; // LocalProcRequireXpOrHonor
    d.proc=proc;
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientRemorselessAttacksTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Remorseless Attacks: PROC_FLAG_KILL (spell_proc-less, SpellMgr adds
    // PROC_ATTR_REQ_EXP_OR_HONOR) -> 14143/14149, a one-charge crit spellmod.
    constexpr uint32_t ids[]={14144,14148},children[]={14143,14149};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=8||d.talentId!=272||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{28,1},{34,2},{35,100},{40,21},{46,1},
        {68,0xffffffff},{71,6},{86,1},{95,42},{116,children[rank-1]},{216,0x3f800000},{225,1},{229,0x3f800000}})||
        !warriorProgressionSelfTables(t,21,-1))return false;
    const auto child=Tables::lookup(t.spellIndex,children[rank-1]);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),children[rank-1],{
        {4,0x8000000},{28,1},{34,87376},{35,100},{36,1},{40,18},{46,1},{68,0xffffffff},{71,6},{74,1},
        {80,rank*20-1},{86,1},{95,107},{110,7},{122,100663814},{123,6},{208,8},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000}})||
        !warriorProgressionSelfTables(t,18,20000))return false;
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=children[rank-1];
    proc.flags=2;proc.chance=100;proc.amount=1;proc.schoolMask=1;
    proc.attributesMask=0x1; // LocalProcRequireXpOrHonor
    d.proc=proc;
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedSpiritTapTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                               LocalSpellDefinition* internalAura=nullptr) {
    // Improved Spirit Tap: spell_proc -15337 (family 6 0x802000/2, SpellTypeMask 1,
    // HitMask CRITICAL, PROC_ATTR_TRIGGERED_CAN_PROC); spell_pri_improved_spirit_tap
    // adds the 50 % Mind Flay roll at the proc site.
    constexpr uint32_t ids[]={15337,15338},children[]={49694,59000};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=16||d.talentId!=2027||!rank||rank>2||d.id!=ids[rank-1])return false;
    const uint32_t spirit=rank*5,regen=rank==1?17:33;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?std::initializer_list<std::pair<uint32_t,uint32_t>>{
        {4,464},{7,67108864},{28,1},{34,65536},{35,100},{46,1},{68,0xffffffff},{71,6},{74,1},{75,1},{80,4},{81,99},
        {86,1},{95,42},{116,49694},{208,6},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},
        {229,0x3f800000},{230,0x3f800000},{231,0x3f800000}}:std::initializer_list<std::pair<uint32_t,uint32_t>>{
        {4,464},{7,67108864},{28,1},{34,65536},{35,100},{46,1},{68,0xffffffff},{71,6},{74,1},{80,9},
        {86,1},{95,42},{116,59000},{208,6},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},
        {229,0x3f800000},{230,0x3f800000},{231,0x3f800000}})||
        !warriorProgressionSelfTables(t))return false;
    const uint32_t childId=children[rank-1];
    const auto child=Tables::lookup(t.spellIndex,childId);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),childId,{
        {2,1},{4,134283264},{6,524288},{12,134217728},{28,1},{35,101},{40,31},{46,1},{68,0xffffffff},
        {71,6},{72,6},{74,1},{75,1},{80,spirit-1},{81,regen-1},{86,1},{87,1},{95,137},{96,134},{110,4},
        {208,6},{210,4096},{211,1024},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,32},
        {230,0x3f800000},{231,0x3f800000}})||
        !warriorProgressionSelfTables(t,31,8000))return false;
    // Stances 0x8000000 (Shadowform) is a cast requirement a triggered cast ignores.
    LocalSpellDefinition aura;aura.id=childId;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=16;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=32;aura.dispelType=1;
    aura.durationMs=8000;aura.buffStatPctEach[4]=int8_t(spirit);aura.buffManaRegenInterruptPct=uint8_t(regen);
    aura.spellFamily=6;aura.spellFamilyFlags={0,4096,1024};
    aura.procParentTalentId=2027;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=childId;
    proc.flags=65536;proc.chance=100;proc.amount=spirit;proc.schoolMask=1;
    proc.hitMask=LocalProcHitCritical;proc.spellTypeMask=1;
    proc.triggerSpellFamily=6;proc.triggerSpellFamilyFlags={0x802000,2,0};
    proc.attributesMask=0x2; // LocalProcTriggeredCanProc
    d.proc=proc;
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientEnrageTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                    LocalSpellDefinition* internalAura=nullptr) {
    // Enrage: spell_proc -12317 (SpellTypeMask DAMAGE, HitMask default) on taken
    // damage; spell_gen_proc_from_direct_damage rejects area-targeting spells at the proc site.
    constexpr uint32_t ids[]={12317,13045,13046,13047,13048},children[]={12880,14201,14202,14203,14204};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1||d.talentId!=155||!rank||rank>5||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,262352},{28,1},{34,139944},{35,30},{39,1},{46,1},
        {68,0xffffffff},{71,6},{86,1},{95,42},{116,children[rank-1]},{216,0x3f800000},{217,0x3f800000},
        {218,0x3f800000},{225,1}})||!warriorProgressionSelfTables(t))return false;
    const uint32_t childId=children[rank-1];
    const auto child=Tables::lookup(t.spellIndex,childId);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),childId,{
        {1,21},{2,9},{3,31},{4,16777216},{8,524416},{9,8},{28,1},{35,101},{38,1},{39,1},{40,29},{46,1},
        {68,0xffffffff},{71,6},{74,1},{80,rank*2-1},{86,1},{95,79},{110,1},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{230,0x3f800000}})||
        !warriorProgressionSelfTables(t,29,12000))return false;
    LocalSpellDefinition aura;aura.id=childId;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=1;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=1;aura.dispelType=9;
    aura.durationMs=12000;aura.buffDamageDonePct=int16_t(rank*2);aura.buffDamageDoneMask=1;
    aura.procParentTalentId=155;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=childId;
    proc.flags=139944;proc.chance=30;proc.amount=rank*2;proc.schoolMask=1;proc.spellTypeMask=1;
    d.proc=proc;
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientNaturesGraceTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                          LocalSpellDefinition* internalAura=nullptr) {
    // Nature's Grace: spell_proc -16880 (SchoolMask 72, family 7 103/58720258,
    // SpellTypeMask 0, SpellPhaseMask CAST|HIT, HitMask CRITICAL) -> 16886, 20 % cast speed for 3 s.
    constexpr uint32_t ids[]={16880,61345,61346},chances[]={33,66,100};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1024||d.talentId!=789||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{7,524288},{28,1},{34,87376},{35,chances[rank-1]},{46,1},
        {68,0xffffffff},{71,6},{86,1},{95,42},{116,16886},{208,7},{216,0x3f800000},{217,0x3f800000},
        {218,0x3f800000},{225,1},{229,0x3f800000},{230,0x3f800000},{231,0x3f800000}})||
        !warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,16886);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),16886,{
        {2,1},{8,64},{28,1},{35,101},{40,27},{46,1},{68,0xffffffff},{71,6},{74,1},{75,1},{80,19},{81,0xffffffff},
        {86,1},{95,65},{110,10},{122,16777831},{123,58720288},{124,512},{125,1},{208,7},{210,2097152},
        {213,1},{214,1},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,8},{229,0x3f800000},{231,0x3f800000}})||
        !warriorProgressionSelfTables(t,27,3000))return false;
    LocalSpellDefinition aura;aura.id=16886;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=1024;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=8;aura.dispelType=1;
    aura.durationMs=3000;aura.buffCastSpeedPct=20;aura.spellFamily=7;aura.spellFamilyFlags={0,2097152,0};
    aura.procParentTalentId=789;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=16886;
    proc.flags=87376;proc.chance=uint8_t(chances[rank-1]);proc.amount=20;proc.schoolMask=1;
    proc.hitMask=LocalProcHitCritical;proc.spellTypeMask=0;proc.phaseMask=3;
    proc.triggerSchoolMask=72;proc.triggerSpellFamily=7;proc.triggerSpellFamilyFlags={103,58720258,0};
    d.proc=proc;
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientWreckingCrewTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                          LocalSpellDefinition* internalAura=nullptr) {
    // Wrecking Crew: spell_proc -46867 (SpellTypeMask DAMAGE, SpellPhaseMask HIT,
    // HitMask CRITICAL, no family filter) on melee -> 57518.., physical damage +2..10 % for 12 s.
    constexpr uint32_t ids[]={46867,56611,56612,56613,56614},children[]={57518,57519,57520,57521,57522};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1||d.talentId!=2231||!rank||rank>5||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{28,1},{34,20},{35,100},{39,1},{46,1},
        {68,0xffffffff},{71,6},{74,1},{75,1},{80,0xffffffff},{81,0xffffffff},{86,1},{95,42},{116,children[rank-1]},
        {122,1073741825},{125,8208},{126,8},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}})||
        !warriorProgressionSelfTables(t))return false;
    const uint32_t childId=children[rank-1];
    const auto child=Tables::lookup(t.spellIndex,childId);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),childId,{
        {1,21},{2,9},{3,31},{4,16777216},{8,524416},{9,8},{28,1},{35,101},{38,1},{39,1},{40,29},{46,1},
        {68,0xffffffff},{71,6},{74,1},{80,rank*2-1},{86,1},{95,79},{110,1},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{230,0x3f800000}})||
        !warriorProgressionSelfTables(t,29,12000))return false;
    LocalSpellDefinition aura;aura.id=childId;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=1;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=1;aura.dispelType=9;
    aura.durationMs=12000;aura.buffDamageDonePct=int16_t(rank*2);aura.buffDamageDoneMask=1;
    aura.procParentTalentId=2231;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=childId;
    proc.flags=20;proc.chance=100;proc.amount=rank*2;proc.schoolMask=1;proc.spellTypeMask=1;
    proc.hitMask=LocalProcHitCritical;
    d.proc=proc;
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientEradicationTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                         LocalSpellDefinition* internalAura=nullptr) {
    // Eradication: spell_proc -47195 (family 5 mask 2 = Corruption, SpellTypeMask 0,
    // SpellPhaseMask HIT, no cooldown) on its periodic damage -> 64368.., cast speed +6/12/20 % for 10 s.
    constexpr uint32_t ids[]={47195,47196,47197},children[]={64368,64370,64371},pcts[]={6,12,20};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=256||d.talentId!=1878||!rank||rank>3||d.id!=ids[rank-1])return false;
    const uint32_t childId=children[rank-1],pct=pcts[rank-1];
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,192},{28,1},{34,262144},{35,6},{46,1},
        {68,0xffffffff},{71,6},{74,1},{80,29},{86,1},{95,42},{110,12},{116,childId},{122,1026},{123,1},{208,5},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{230,0x3f800000}})||
        !warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,childId);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),childId,{
        {2,1},{28,1},{35,101},{40,1},{46,1},{68,0xffffffff},{71,6},{74,1},{75,1},{80,pct-1},{81,0xffffffff},
        {86,1},{95,65},{110,10},{122,16777831},{123,58720288},{124,512},{125,1},{208,5},{213,1},{214,1},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,32},{229,0x3f800000},{231,0x3f800000}})||
        !warriorProgressionSelfTables(t,1,10000))return false;
    LocalSpellDefinition aura;aura.id=childId;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=256;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=32;aura.dispelType=1;
    aura.durationMs=10000;aura.buffCastSpeedPct=int16_t(pct);aura.spellFamily=5;
    aura.procParentTalentId=1878;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=childId;
    proc.flags=262144;proc.chance=6;proc.amount=pct;proc.schoolMask=1;proc.spellTypeMask=0;
    proc.triggerSpellFamily=5;proc.triggerSpellFamilyFlags={2,0,0};
    d.proc=proc;
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientMasterTacticianTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                             LocalSpellDefinition* internalAura=nullptr) {
    // Master Tactician: no spell_proc row, so SpellMgr derives the entry (family 9,
    // the trigger effect's class mask, SpellTypeMask ALL, HIT) on ranged hits -> 34833..,
    // a timed aura 52 (EquippedItemClass -1) of +2..10 % physical critical chance for 8 s.
    constexpr uint32_t ids[]={34506,34507,34508,34838,34839},children[]={34833,34834,34835,34836,34837};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=4||d.talentId!=1813||!rank||rank>5||d.id!=ids[rank-1])return false;
    const uint32_t childId=children[rank-1];
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,448},{6,4},{28,1},{34,320},{35,10},{46,1},
        {68,0xffffffff},{71,6},{74,1},{80,0xffffffff},{86,1},{95,42},{116,childId},{122,522819},{123,129},
        {125,522819},{126,1},{208,9},{214,2},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,64},
        {229,0x3f800000},{231,0x3f800000}})||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,childId);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),childId,{
        {6,4},{28,1},{35,101},{40,31},{46,1},{68,0xffffffff},{71,6},{74,1},{80,rank*2-1},{86,1},{95,52},
        {122,522819},{123,129},{125,522819},{126,1},{208,9},{214,2},{216,0x3f800000},{217,0x3f800000},
        {218,0x3f800000},{225,64},{229,0x3f800000},{231,0x3f800000}})||
        !warriorProgressionSelfTables(t,31,8000))return false;
    LocalSpellDefinition aura;aura.id=childId;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=4;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=64;
    aura.durationMs=8000;aura.passiveMeleeCritPct=uint8_t(rank*2);aura.requiredItemClass=-1;
    aura.spellFamily=9;aura.procParentTalentId=1813;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=childId;
    proc.flags=320;proc.chance=10;proc.amount=rank*2;proc.schoolMask=1;
    proc.triggerSpellFamily=9;proc.triggerSpellFamilyFlags={522819,129,0};
    d.proc=proc;
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientDesolationTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                        LocalSpellDefinition* internalAura=nullptr) {
    // Desolation: spell_proc -66799 (family 15 mask 0x400000 = Blood Strike, SpellTypeMask 0,
    // SpellPhaseMask HIT) -> 63583/66800..66803, all damage done +1..5 % for 20 s.
    constexpr uint32_t ids[]={66799,66814,66815,66816,66817},children[]={63583,66800,66801,66802,66803};
    constexpr uint32_t col226[]={2327,1208,2320,2321,2322};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=2285||!rank||rank>5||d.id!=ids[rank-1])return false;
    const uint32_t childId=children[rank-1];
    std::initializer_list<std::pair<uint32_t,uint32_t>> first={{4,464},{28,1},{34,16},{35,100},{46,1},
        {68,0xffffffff},{71,6},{86,1},{95,42},{116,childId},{205,133},{208,15},{209,128},{213,1},{214,1},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,32}};
    std::initializer_list<std::pair<uint32_t,uint32_t>> later={{4,464},{28,1},{34,16},{35,100},{46,1},
        {68,0xffffffff},{71,6},{74,1},{86,1},{95,42},{116,childId},{205,133},{208,15},{209,128},{213,1},{214,1},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,32}};
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?first:later)||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,childId);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),childId,{
        {4,262144},{5,1024},{28,1},{35,101},{40,18},{41,5},{46,1},{68,0xffffffff},{71,6},{74,1},{75,1},
        {80,rank-1},{81,0xffffffff},{86,1},{95,79},{110,127},{208,15},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,32},{226,col226[rank-1]}})||
        !warriorProgressionSelfTables(t,18,20000))return false;
    LocalSpellDefinition aura;aura.id=childId;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=32;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=32;
    aura.durationMs=20000;aura.buffDamageDonePct=int16_t(rank);aura.buffDamageDoneMask=127;aura.spellFamily=15;
    aura.procParentTalentId=2285;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=childId;
    proc.flags=16;proc.chance=100;proc.amount=rank;proc.schoolMask=1;proc.spellTypeMask=0;
    proc.triggerSpellFamily=15;proc.triggerSpellFamilyFlags={0x400000,0,0};
    d.proc=proc;
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientHolyConcentrationTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                               LocalSpellDefinition* internalAura=nullptr) {
    // Holy Concentration: spell_proc -34753 (family 6 6144/4/4096, SpellTypeMask 0, HIT,
    // HitMask CRITICAL, PROC_ATTR_TRIGGERED_CAN_PROC, Cooldown 1 ms = none at the local tick)
    // -> 34754/63724/63725, MOD_POWER_REGEN_PERCENT of mana +16/32/50 % for 8 s.
    constexpr uint32_t ids[]={34753,34859,34860},children[]={34754,63724,63725},pcts[]={16,32,50};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=16||d.talentId!=1768||!rank||rank>3||d.id!=ids[rank-1])return false;
    const uint32_t childId=children[rank-1],pct=pcts[rank-1];
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{7,67108864},{28,1},{34,16384},{35,100},{39,1},{46,1},
        {68,0xffffffff},{71,6},{74,1},{80,0xffffffff},{86,1},{95,42},{116,childId},{208,6},{210,131072},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}})||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,childId);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),childId,{
        {2,1},{4,327680},{28,1},{35,101},{38,10},{39,10},{40,31},{46,6},{68,0xffffffff},{71,6},{74,1},
        {80,pct-1},{86,1},{95,110},{122,6144},{123,4},{208,6},{210,512},{211,1024},{213,1},{214,1},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,2}})||
        !warriorProgressionSelfTables(t,31,8000))return false;
    LocalSpellDefinition aura;aura.id=childId;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=16;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=2;aura.dispelType=1;
    aura.durationMs=8000;aura.buffManaSpiritRegenPct=uint8_t(pct);aura.spellFamily=6;aura.spellFamilyFlags={0,512,1024};
    aura.procParentTalentId=1768;aura.baseLevel=10;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=childId;
    proc.flags=16384;proc.chance=100;proc.amount=pct;proc.schoolMask=1;proc.spellTypeMask=0;
    proc.hitMask=LocalProcHitCritical;proc.attributesMask=0x2; // LocalProcTriggeredCanProc
    proc.triggerSpellFamily=6;proc.triggerSpellFamilyFlags={6144,4,4096};
    d.proc=proc;
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientPyroclasmTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                       LocalSpellDefinition* internalAura=nullptr) {
    // Pyroclasm: spell_proc -18096 (family 5 256/8388608 = Searing Pain, Soul Fire;
    // SpellTypeMask 0, HIT, HitMask CRITICAL) -> 18093/63243/63244, fire and shadow damage +2/4/6 % for 10 s.
    constexpr uint32_t ids[]={18096,18073,63245},children[]={18093,63243,63244},miscs[]={2188,2189,2189};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=256||d.talentId!=986||!rank||rank>3||d.id!=ids[rank-1])return false;
    const uint32_t childId=children[rank-1];
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{7,67108864},{28,1},{34,65536},{35,100},{46,1},
        {68,0xffffffff},{71,6},{74,1},{75,1},{80,0xffffffff},{81,0xffffffff},{86,1},{95,42},{110,miscs[rank-1]},
        {116,childId},{122,576},{123,8388736},{208,5},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,4},
        {229,0x3f800000},{231,0x3f800000}})||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,childId);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),childId,{
        {2,1},{28,1},{35,101},{40,1},{46,1},{68,0xffffffff},{71,6},{74,1},{80,rank*2-1},{86,1},{95,79},{110,36},
        {213,1},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,4},{229,0x3f800000},{230,0x3f800000},{231,0x3f800000}})||
        !warriorProgressionSelfTables(t,1,10000))return false;
    LocalSpellDefinition aura;aura.id=childId;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=256;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=4;aura.dispelType=1;
    aura.durationMs=10000;aura.buffDamageDonePct=int16_t(rank*2);aura.buffDamageDoneMask=36;
    aura.procParentTalentId=986;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=childId;
    proc.flags=65536;proc.chance=100;proc.amount=rank*2;proc.schoolMask=1;proc.spellTypeMask=0;
    proc.hitMask=LocalProcHitCritical;proc.triggerSpellFamily=5;proc.triggerSpellFamilyFlags={256,8388608,0};
    d.proc=proc;
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientBloodyVengeanceTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                             LocalSpellDefinition* internalAura=nullptr) {
    // Bloody Vengeance: spell_proc -48988 (SpellTypeMask DAMAGE, HIT, HitMask CRITICAL)
    // -> 50447/50448/50449, physical damage +1/2/3 % per stack, 3 stacks, 30 s.
    constexpr uint32_t ids[]={48988,49503,49504},children[]={50447,50448,50449};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=1944||!rank||rank>3||d.id!=ids[rank-1])return false;
    const uint32_t childId=children[rank-1];
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{7,67633152},{28,1},{34,69972},{35,100},{46,1},
        {68,0xffffffff},{71,6},{86,1},{95,42},{116,childId},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},
        {225,1},{229,0x3f800000},{230,0x3f800000},{231,0x3f800000}})||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,childId);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),childId,{
        {2,1},{28,1},{35,101},{40,9},{46,1},{49,3},{68,0xffffffff},{71,6},{74,1},{80,rank-1},{86,1},{95,79},{110,1},
        {208,10},{214,2},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{231,0x3f800000}})||
        !warriorProgressionSelfTables(t,9,30000))return false;
    LocalSpellDefinition aura;aura.id=childId;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=32;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=1;aura.dispelType=1;
    aura.durationMs=30000;aura.maxAuraStacks=3;aura.buffDamageDonePct=int16_t(rank);aura.buffDamageDoneMask=1;
    aura.spellFamily=10;aura.procParentTalentId=1944;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=childId;
    proc.flags=69972;proc.chance=100;proc.amount=rank;proc.schoolMask=1;proc.spellTypeMask=1;
    proc.hitMask=LocalProcHitCritical;
    d.proc=proc;
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientVengeanceTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                             LocalSpellDefinition* internalAura=nullptr) {
    // Vengeance: spell_proc -20049 (SpellTypeMask DAMAGE, HIT, HitMask CRITICAL)
    // -> 20050/20052/20053, physical and holy damage +1/2/3 % per stack, 3 stacks, 30 s.
    constexpr uint32_t ids[]={20049,20056,20057},children[]={20050,20052,20053};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=2||d.talentId!=1402||!rank||rank>3||d.id!=ids[rank-1])return false;
    const uint32_t childId=children[rank-1];
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{7,67633152},{28,1},{34,69972},{35,100},{40,21},{46,1},
        {68,0xffffffff},{71,6},{86,1},{95,42},{116,childId},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},
        {225,1},{229,0x3f800000},{230,0x3f800000},{231,0x3f800000}})||!warriorProgressionSelfTables(t,21,-1))return false;
    const auto child=Tables::lookup(t.spellIndex,childId);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),childId,{
        {2,1},{8,64},{28,1},{35,101},{40,9},{46,1},{49,3},{68,0xffffffff},{71,6},{74,1},{80,rank-1},{86,1},{95,79},{110,3},
        {208,10},{210,0x80004000u},{214,2},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{231,0x3f800000}})||
        !warriorProgressionSelfTables(t,9,30000))return false;
    LocalSpellDefinition aura;aura.id=childId;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=2;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=1;aura.dispelType=1;
    aura.durationMs=30000;aura.maxAuraStacks=3;aura.buffDamageDonePct=int16_t(rank);aura.buffDamageDoneMask=3;
    aura.spellFamily=10;aura.spellFamilyFlags={0,0x80004000u,0};aura.procParentTalentId=1402;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=childId;
    proc.flags=69972;proc.chance=100;proc.amount=rank;proc.schoolMask=1;proc.spellTypeMask=1;
    proc.hitMask=LocalProcHitCritical;
    d.proc=proc;
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientNaturalPerfectionTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                               LocalSpellDefinition* internalAura=nullptr) {
    // Natural Perfection: EFFECT1 MOD_SPELL_CRIT_CHANCE +1/2/3 % and spell_proc -33881
    // (SpellTypeMask DAMAGE, HitMask CRITICAL) on a taken critical hit -> 45281/45282/45283,
    // damage taken -2/3/4 % per stack, 3 stacks, 8 s.
    constexpr uint32_t ids[]={33881,33882,33883},children[]={45281,45282,45283};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1024||d.talentId!=1790||!rank||rank>3||d.id!=ids[rank-1])return false;
    const uint32_t childId=children[rank-1];
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const L r1={{4,464},{28,1},{34,664232},{35,100},{46,1},{68,0xffffffff},{71,6},{72,6},{74,1},{75,1},{76,1},
        {80,0xffffffff},{82,0xffffffff},{86,1},{87,1},{95,42},{96,57},{111,127},{116,45281},{122,32},{208,7},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000}};
    const L r2={{4,464},{28,1},{34,664232},{35,100},{46,1},{68,0xffffffff},{71,6},{72,6},{74,1},{75,1},{76,1},
        {80,0xffffffff},{81,1},{82,0xffffffff},{86,1},{87,1},{95,42},{96,57},{111,127},{116,45282},{122,32},{208,7},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000}};
    const L r3={{4,464},{28,1},{34,664232},{35,100},{46,1},{68,0xffffffff},{71,6},{72,6},{74,1},{75,1},
        {80,0xffffffff},{81,2},{86,1},{87,1},{88,1},{95,42},{96,57},{111,127},{116,45283},{122,32},{208,7},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000}};
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?r1:rank==2?r2:r3)||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,childId);
    const L c1={{2,1},{4,150994944},{8,128},{9,8},{28,1},{35,101},{40,31},{46,1},{49,3},{68,0xffffffff},{71,6},
        {74,1},{75,1},{76,1},{80,uint32_t(-3)},{81,0xffffffff},{82,0xffffffff},{86,1},{95,87},{110,127},{122,32},{208,7},
        {210,2097152},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000}};
    const L cn={{2,1},{4,16777216},{8,524416},{9,8},{28,1},{35,101},{40,31},{46,1},{49,3},{68,0xffffffff},{71,6},
        {74,1},{75,1},{76,1},{80,uint32_t(-int32_t(rank)-2)},{81,0xffffffff},{82,0xffffffff},{86,1},{95,87},{110,127},{122,32},{208,7},
        {210,2097152},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000}};
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),childId,rank==1?c1:cn)||
        !warriorProgressionSelfTables(t,31,8000))return false;
    LocalSpellDefinition aura;aura.id=childId;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=1024;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=1;aura.dispelType=1;
    aura.durationMs=8000;aura.maxAuraStacks=3;aura.buffDamageTakenPct=int8_t(-int32_t(rank)-1);
    aura.spellFamily=7;aura.spellFamilyFlags={0,2097152,0};aura.procParentTalentId=1790;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=childId;
    proc.flags=664232;proc.chance=100;proc.amount=rank+1;proc.schoolMask=1;proc.spellTypeMask=1;
    proc.hitMask=LocalProcHitCritical;
    d.proc=proc;d.passiveSpellCritPct=uint8_t(rank);
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientFocusedWillTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                         LocalSpellDefinition* internalAura=nullptr) {
    // Focused Will: EFFECT1 MOD_SPELL_CRIT_CHANCE +1/2/3 % and spell_proc -45234
    // (SpellTypeMask DAMAGE, HitMask CRITICAL) on a taken critical hit -> 45237/45241/45242,
    // damage taken -2/3/4 % and healing taken +3/4/5 % per stack, 3 stacks, 8 s.
    constexpr uint32_t ids[]={45234,45243,45244},children[]={45237,45241,45242};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=16||d.talentId!=1858||!rank||rank>3||d.id!=ids[rank-1])return false;
    const uint32_t childId=children[rank-1];
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const L r1={{4,464},{28,1},{34,139944},{35,100},{46,1},{68,0xffffffff},{71,6},{72,6},{74,1},{75,1},{76,1},
        {80,0xffffffff},{82,0xffffffff},{86,1},{87,1},{95,42},{96,57},{110,7},{116,45237},{122,139993232},{123,18},
        {125,39329936},{126,18},{128,44072960},{129,1024},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000}};
    const L rn={{4,464},{28,1},{34,139944},{35,100},{46,1},{68,0xffffffff},{71,6},{72,6},{74,1},{75,1},{76,1},
        {80,0xffffffff},{81,rank-1},{82,0xffffffff},{86,1},{87,1},{95,42},{96,57},{110,7},{116,childId},{122,139993232},{123,18},
        {125,39329936},{126,18},{128,44072960},{129,1024},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000}};
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?r1:rn)||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,childId);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),childId,{
        {2,1},{4,16777216},{8,524416},{9,8},{28,1},{35,101},{40,31},{46,1},{49,3},{68,0xffffffff},{71,6},{72,6},
        {74,1},{75,1},{76,1},{80,uint32_t(-int32_t(rank)-2)},{81,rank+1},{82,0xffffffff},{86,1},{87,1},{95,87},{96,118},
        {110,127},{111,127},{122,1152794256},{123,1156},{208,6},{210,4096},{211,1024},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,2}})||
        !warriorProgressionSelfTables(t,31,8000))return false;
    LocalSpellDefinition aura;aura.id=childId;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=16;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=2;aura.dispelType=1;
    aura.durationMs=8000;aura.maxAuraStacks=3;aura.buffDamageTakenPct=int8_t(-int32_t(rank)-1);
    aura.buffHealingTakenPct=int16_t(rank+2);
    aura.spellFamily=6;aura.spellFamilyFlags={0,4096,1024};aura.procParentTalentId=1858;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=childId;
    proc.flags=139944;proc.chance=100;proc.amount=rank+1;proc.schoolMask=1;proc.spellTypeMask=1;
    proc.hitMask=LocalProcHitCritical;
    d.proc=proc;d.passiveSpellCritPct=uint8_t(rank);
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientBlessedResilienceTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                               LocalSpellDefinition* internalAura=nullptr) {
    // Blessed Resilience: EFFECT1 MOD_HEALING_DONE_PERCENT +1/2/3 % and spell_proc -33142
    // (SpellTypeMask DAMAGE, HitMask CRITICAL) on a taken critical hit, 20/40/60 % -> 33143,
    // MOD_ATTACKER_SPELL_AND_WEAPON_CRIT_CHANCE -1000 % (no critical hits) for 6 s.
    constexpr uint32_t ids[]={33142,33145,33146},chances[]={20,40,60};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=16||d.talentId!=1765||!rank||rank>3||d.id!=ids[rank-1])return false;
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const L r1={{4,464},{28,1},{34,664232},{35,20},{46,1},{68,0xffffffff},{71,6},{72,6},{74,1},{75,1},
        {80,0xffffffff},{86,1},{87,1},{95,42},{96,136},{111,127},{116,33143},{208,6},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000},{231,0x3f800000}};
    const L rn={{4,464},{28,1},{34,664232},{35,chances[rank-1]},{46,1},{68,0xffffffff},{71,6},{72,6},{74,1},{75,1},
        {80,0xffffffff},{81,rank-1},{86,1},{87,1},{95,42},{96,136},{111,127},{116,33143},{208,6},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000},{231,0x3f800000}};
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?r1:rn)||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,33143);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),33143,{
        {2,1},{4,16842752},{8,524416},{9,8},{14,1073741824},{28,1},{35,101},{40,32},{46,1},{68,0xffffffff},
        {71,6},{74,1},{80,uint32_t(-1001)},{86,1},{95,197},{208,6},{210,4096},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,2}})||
        !warriorProgressionSelfTables(t,32,6000))return false;
    // -1000 % holds every attacker's critical chance at zero; 100 is that clamp locally.
    LocalSpellDefinition aura;aura.id=33143;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=16;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=2;aura.dispelType=1;
    aura.durationMs=6000;aura.buffAttackerCritReductionPct=100;aura.spellFamily=6;aura.spellFamilyFlags={0,4096,0};
    aura.procParentTalentId=1765;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=33143;
    proc.flags=664232;proc.chance=uint8_t(chances[rank-1]);proc.amount=100;proc.schoolMask=1;proc.spellTypeMask=1;
    proc.hitMask=LocalProcHitCritical;
    d.proc=proc;d.passiveHealingDonePct=uint8_t(rank);
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientLightsGraceTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                         LocalSpellDefinition* internalAura=nullptr) {
    // Light's Grace: spell_proc -31833 (family 10 0x80000000 = Holy Light, SpellTypeMask 0, HIT),
    // 33/66/100 % -> 31834, a timed SPELLMOD_CASTING_TIME -500 ms on Holy Light for 15 s.
    constexpr uint32_t ids[]={31833,31835,31836},chances[]={33,66,100};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=2||d.talentId!=1745||!rank||rank>3||d.id!=ids[rank-1])return false;
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const L r12={{4,464},{28,1},{34,16384},{35,chances[rank-1]},{40,21},{46,1},{68,0xffffffff},{71,6},{74,1},
        {80,0xffffffff},{86,1},{95,42},{116,31834},{122,4128},{126,2},{208,10},{216,0x3f800000},{217,0x3f800000},
        {225,1},{231,0x3f800000}};
    const L r3={{4,464},{28,1},{34,16384},{35,100},{46,1},{68,0xffffffff},{71,6},{74,1},
        {80,0xffffffff},{86,1},{95,42},{116,31834},{122,4128},{126,2},{208,10},{216,0x3f800000},{217,0x3f800000},
        {218,0x3f800000},{225,1},{231,0x3f800000}};
    if(!warriorProgressionSourceMatches(t,row,d.id,rank<3?r12:r3)||(rank<3?!warriorProgressionSelfTables(t,21,-1):!warriorProgressionSelfTables(t)))return false;
    const auto child=Tables::lookup(t.spellIndex,31834);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),31834,{
        {2,1},{28,1},{35,101},{40,8},{46,1},{68,0xffffffff},{71,6},{74,1},{80,uint32_t(-501)},{86,1},{95,107},{110,10},
        {122,0x80000000u},{208,10},{210,0x80004000u},{213,1},{214,1},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},
        {225,2},{229,0x3f800000},{230,0x3f800000},{231,0x3f800000}})||
        !warriorProgressionSelfTables(t,8,15000))return false;
    LocalSpellDefinition aura;aura.id=31834;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=2;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=2;aura.dispelType=1;
    aura.durationMs=15000;aura.spellFamily=10;aura.spellFamilyFlags={0,0x80004000u,0};
    auto& mod=aura.passiveCastModifiers[0];mod.operation=10;mod.percentage=false;mod.active=true;mod.anyDirection=true;
    mod.amount=-500;mod.mask={0x80000000u,0,0};aura.buffTimedSpellMods=true;
    aura.procParentTalentId=1745;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=31834;
    proc.flags=16384;proc.chance=uint8_t(chances[rank-1]);proc.amount=500;proc.schoolMask=1;proc.spellTypeMask=0;
    proc.triggerSpellFamily=10;proc.triggerSpellFamilyFlags={0x80000000u,0,0};
    d.proc=proc;
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientShieldSpecializationTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Shield Specialization: EFFECT0 MOD_BLOCK_PERCENT +1..5 % and EFFECT1 spell_proc -12298
    // (HitMask DODGE|PARRY|BLOCK, SpellTypeMask 0) on a taken melee/ranged attack, 20..100 % -> 23602,
    // ENERGIZE 50 rage (5 displayed).
    constexpr uint32_t ids[]={12298,12724,12725,12726,12727};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1||d.talentId!=1601||!rank||rank>5||d.id!=ids[rank-1])return false;
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const L r1={{4,464},{28,1},{34,680},{35,20},{39,1},{46,1},{68,0xffffffff},{71,6},{72,6},{74,1},{75,1},
        {81,0xffffffff},{86,1},{87,1},{95,51},{96,42},{117,23602},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}};
    const L rn={{4,464},{28,1},{34,680},{35,rank*20},{39,1},{46,1},{68,0xffffffff},{71,6},{72,6},{74,1},{75,1},{80,rank-1},
        {81,0xffffffff},{86,1},{87,1},{95,51},{96,42},{117,23602},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}};
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?r1:rn)||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,23602);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),23602,{{4,262160},{28,1},{34,20},{35,100},{39,1},{46,1},
        {68,0xffffffff},{71,30},{74,1},{80,49},{86,1},{110,1},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}})||
        !warriorProgressionSelfTables(t))return false;
    LocalProcDefinition proc;proc.effect=LocalProcEffect::RestorePower;proc.spellId=23602;
    proc.resourceType=1;proc.amount=5;proc.schoolMask=1;proc.flags=680;proc.chance=uint8_t(rank*20);
    proc.hitMask=LocalProcHitDodge|LocalProcHitParry|LocalProcHitBlock;proc.spellTypeMask=0;proc.sourceEffectMask=2;
    d.proc=proc;d.passiveBlockPct=uint8_t(rank);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedBerserkerRageTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Berserker Rage: spell_proc -20500 (family 4 0x10000000 = Berserker Rage,
    // SpellTypeMask 0, HIT) -> 23690/23691, ENERGIZE 100/200 rage (10/20 displayed).
    constexpr uint32_t ids[]={20500,20501},children[]={23690,23691};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1||d.talentId!=1541||!rank||rank>2||d.id!=ids[rank-1])return false;
    const uint32_t childId=children[rank-1];
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const L r1={{4,464},{28,1},{34,87376},{35,100},{40,21},{46,1},{68,0xffffffff},{71,6},{74,1},{80,0xffffffff},{86,1},
        {95,42},{116,23690},{208,4},{216,0x3f800000},{225,1},{230,0x3f800000},{231,0x3f800000}};
    const L r2={{4,464},{28,1},{34,87376},{35,101},{40,21},{46,1},{68,0xffffffff},{71,6},{74,1},{80,0xffffffff},{86,1},
        {95,42},{116,23691},{208,4},{216,0x3f800000},{225,1},{229,0x3f800000},{230,0x3f800000},{231,0x3f800000}};
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?r1:r2)||!warriorProgressionSelfTables(t,21,-1))return false;
    const auto child=Tables::lookup(t.spellIndex,childId);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),childId,{{28,1},{35,101},{46,1},{68,0xffffffff},{71,30},
        {74,1},{80,rank*100-1},{86,1},{110,1},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{230,0x3f800000},{231,0x3f800000}})||
        !warriorProgressionSelfTables(t))return false;
    LocalProcDefinition proc;proc.effect=LocalProcEffect::RestorePower;proc.spellId=childId;
    proc.resourceType=1;proc.amount=rank*10;proc.schoolMask=1;proc.flags=87376;proc.chance=100; // DBC 101 rolls as certain
    proc.spellTypeMask=0;proc.triggerSpellFamily=4;proc.triggerSpellFamilyFlags={0x10000000u,0,0};
    d.proc=proc;
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientIntensityTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Intensity: EFFECT0 MOD_MANA_REGEN_INTERRUPT 17/33/50 % and EFFECT1 spell_proc -17106
    // (family 7 0x80000 = Enrage, SpellTypeMask 0, HIT) -> 17080/35358/35359, ENERGIZE 4/7/10 rage.
    constexpr uint32_t ids[]={17106,17107,17108},children[]={17080,35358,35359},rage[]={4,7,10},regen[]={17,33,50};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1024||d.talentId!=829||!rank||rank>3||d.id!=ids[rank-1])return false;
    const uint32_t childId=children[rank-1];
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{28,1},{34,17408},{35,100},{46,1},{68,0xffffffff},{71,6},{72,6},
        {74,1},{75,1},{80,regen[rank-1]-1},{81,0xffffffff},{86,1},{87,1},{95,134},{96,42},{117,childId},{208,7},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000},{231,0x3f800000}})||
        !warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,childId);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),childId,{{4,384},{28,1},{35,101},{46,1},{68,0xffffffff},
        {71,30},{74,1},{80,rage[rank-1]*10-1},{86,1},{110,1},{216,0x3f800000},{217,0x3f800000},{225,1},{229,0x3f800000},
        {230,0x3f800000},{231,0x3f800000}})||!warriorProgressionSelfTables(t))return false;
    LocalProcDefinition proc;proc.effect=LocalProcEffect::RestorePower;proc.spellId=childId;
    proc.resourceType=1;proc.amount=rage[rank-1];proc.schoolMask=1;proc.flags=17408;proc.chance=100;
    proc.spellTypeMask=0;proc.sourceEffectMask=2;proc.triggerSpellFamily=7;proc.triggerSpellFamilyFlags={0x80000u,0,0};
    d.proc=proc;d.passiveManaRegenInterruptPct=uint8_t(regen[rank-1]);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientRunicEnergizeTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Chill of the Grave (spell_proc -49149, family 15 6/131074) and Dirge (spell_proc -49223,
    // family 15 17/134348800): SpellTypeMask 0, HIT; PROC_TRIGGER_SPELL_WITH_VALUE gives the child
    // ENERGIZE (50480/51206) the parent's 25/50 tenths of runic power.
    const bool chill=d.talentId==1981,dirge=d.talentId==2011;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||(!chill&&!dirge)||!rank||rank>2)return false;
    const uint32_t id=chill?(rank==1?49149u:50115u):(rank==1?49223u:49599u),childId=chill?50480u:51206u;
    if(d.id!=id)return false;
    const uint32_t flags=dirge&&rank==2?349200u:87056u;
    std::vector<std::pair<uint32_t,uint32_t>> cols={{4,464},{28,1},{34,flags},{35,100},{46,1},{68,0xffffffff},{71,6},{74,1},
        {80,rank*25-1},{86,1},{95,231},{110,10},{116,childId},{208,15},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},
        {225,1},{230,0x3f800000},{231,0x3f800000}};
    if(chill)cols.push_back({122,3});else{cols.push_back({122,4353});cols.push_back({123,128});}
    if(!chill||rank==1)cols.push_back({229,0x3f800000});
    if(!t.spells||t.spells->getFieldCount()!=234||t.spells->getUInt32(row,0)!=id)return false;
    for(uint32_t col=1;col<234;++col) {
        if(col>=131&&col<=203)continue;
        uint32_t expected=0;for(const auto& [k,v]:cols)if(k==col){expected=v;break;}
        if(t.spells->getUInt32(row,col)!=expected)return false;
    }
    if(!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,childId);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),childId,{{4,464},{28,1},{35,101},{46,1},{68,0xffffffff},
        {71,30},{74,1},{80,49},{86,1},{110,6},{122,3},{208,15},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},
        {230,0x3f800000},{231,0x3f800000}}))return false;
    LocalProcDefinition proc;proc.effect=LocalProcEffect::RestorePower;proc.spellId=childId;
    proc.resourceType=6;proc.amount=rank*25;proc.schoolMask=1;proc.flags=flags;proc.chance=100;proc.spellTypeMask=0;
    proc.triggerSpellFamily=15;proc.triggerSpellFamilyFlags=chill?std::array<uint32_t,3>{6,131074,0}:std::array<uint32_t,3>{17,134348800,0};
    d.proc=proc;
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientSealFateTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Seal Fate: spell_proc -14186 (family 8 1107296782/2, SpellTypeMask 0, HIT, HitMask CRITICAL,
    // PROC_ATTR_TRIGGERED_CAN_PROC, Cooldown 500 ms), 20..100 % -> 14189, one extra combo point.
    constexpr uint32_t ids[]={14186,14190,14193,14194,14195};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=8||d.talentId!=283||!rank||rank>5||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{7,524288},{28,1},{34,87376},{35,rank*20},{39,1},{46,1},
        {68,0xffffffff},{71,6},{86,1},{95,42},{116,14189},{208,8},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}})||
        !warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,14189);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),14189,{{4,16},{6,4},{28,1},{35,101},{39,1},{46,13},{49,3},
        {68,0xffffffff},{71,80},{74,1},{86,6},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000}}))return false;
    LocalProcDefinition proc;proc.effect=LocalProcEffect::AddComboPoints;proc.spellId=14189;proc.amount=1;proc.schoolMask=1;
    proc.flags=87376;proc.chance=uint8_t(rank*20);proc.cooldownMs=500;proc.hitMask=LocalProcHitCritical;proc.spellTypeMask=0;
    proc.attributesMask=0x2; // LocalProcTriggeredCanProc
    proc.triggerSpellFamily=8;proc.triggerSpellFamilyFlags={1107296782u,2,0};
    d.proc=proc;
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientBacklashTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                      LocalSpellDefinition* internalAura=nullptr) {
    // Backlash: EFFECT1 MOD_SPELL_CRIT_CHANCE +1/2/3 % and spell_proc -34935 (SpellTypeMask DAMAGE,
    // HitMask NORMAL|CRITICAL|ABSORB, Cooldown 8000) on a taken melee/ranged hit, 8/16/25 % -> 34936:
    // Shadow Bolt / Incinerate cast time -100 % for 8 s, spent at the cast (spell_proc 34936 CAST,
    // PROC_ATTR_REQ_SPELLMOD, Charges 1).
    constexpr uint32_t ids[]={34935,34938,34939},chances[]={8,16,25};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=256||d.talentId!=1817||!rank||rank>3||d.id!=ids[rank-1])return false;
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const L r1={{4,262352},{28,1},{34,680},{35,8},{39,1},{40,21},{46,1},{68,0xffffffff},{71,6},{72,6},{74,1},{75,1},
        {80,0xffffffff},{86,1},{87,1},{95,42},{96,57},{116,34936},{122,4194325},{208,3},{216,0x3f800000},{217,0x3f800000},
        {218,0x3f800000},{225,4}};
    const L rn={{4,262352},{28,1},{34,680},{35,chances[rank-1]},{39,1},{40,21},{46,1},{68,0xffffffff},{71,6},{72,6},{74,1},{75,1},
        {80,0xffffffff},{81,rank-1},{86,1},{87,1},{95,42},{96,57},{116,34936},{122,4194325},{208,3},{216,0x3f800000},{217,0x3f800000},
        {218,0x3f800000},{225,4}};
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?r1:rn)||!warriorProgressionSelfTables(t,21,-1))return false;
    const auto child=Tables::lookup(t.spellIndex,34936);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),34936,{{2,1},{4,262144},{5,32768},{7,262144},{8,64},{10,64},
        {28,1},{35,101},{39,1},{40,31},{46,1},{68,0xffffffff},{71,6},{74,1},{80,uint32_t(-101)},{86,1},{95,108},{110,10},
        {122,1},{123,64},{208,5},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,4}})||
        !warriorProgressionSelfTables(t,31,8000))return false;
    LocalSpellDefinition aura;aura.id=34936;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=256;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=4;aura.dispelType=1;
    aura.durationMs=8000;aura.spellFamily=5;
    auto& mod=aura.passiveCastModifiers[0];mod.operation=10;mod.percentage=true;mod.active=true;mod.anyDirection=true;
    mod.amount=-100;mod.mask={1,64,0};aura.buffTimedSpellMods=true;aura.spellModCharges=1;aura.spellModCastPhase=true;
    aura.procParentTalentId=1817;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=34936;
    proc.flags=680;proc.chance=uint8_t(chances[rank-1]);proc.amount=100;proc.schoolMask=1;proc.spellTypeMask=1;
    proc.hitMask=LocalProcHitNormal|LocalProcHitCritical|LocalProcHitAbsorb;proc.cooldownMs=8000;
    d.proc=proc;d.passiveSpellCritPct=uint8_t(rank);
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientBloodsurgeTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                        LocalSpellDefinition* internalAura=nullptr) {
    // Bloodsurge: spell_proc -46913 (family 4 64/1028 = Heroic Strike, Bloodthirst, Whirlwind;
    // SpellTypeMask 0, HIT; spell_warr_extra_proc only differs with the T10 set) 7/13/20 % -> 46916,
    // Slam cast time -100 % for 5 s, one charge (spell_proc 46916 spends it with the Slam).
    constexpr uint32_t ids[]={46913,46914,46915},chances[]={7,13,20};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1||d.talentId!=1866||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,448},{28,1},{34,16},{35,chances[rank-1]},{46,1},{68,0xffffffff},
        {71,6},{74,1},{75,1},{80,0xffffffff},{81,0xffffffff},{86,1},{95,42},{110,127},{116,46916},{208,4},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000}})||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,46916);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),46916,{{4,262144},{10,64},{28,1},{34,16},{35,100},{36,1},
        {40,28},{46,1},{68,0xffffffff},{71,6},{74,1},{75,1},{80,uint32_t(-101)},{81,0xffffffff},{86,1},{95,108},{110,10},
        {122,2097152},{208,4},{210,16777216},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000}})||
        !warriorProgressionSelfTables(t,28,5000))return false;
    LocalSpellDefinition aura;aura.id=46916;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=1;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=1;
    aura.durationMs=5000;aura.spellFamily=4;aura.spellFamilyFlags={0,16777216,0};
    auto& mod=aura.passiveCastModifiers[0];mod.operation=10;mod.percentage=true;mod.active=true;mod.anyDirection=true;
    mod.amount=-100;mod.mask={2097152,0,0};aura.buffTimedSpellMods=true;aura.spellModCharges=1;aura.spellModCastPhase=true;
    aura.procParentTalentId=1866;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=46916;
    proc.flags=16;proc.chance=uint8_t(chances[rank-1]);proc.amount=100;proc.schoolMask=1;proc.spellTypeMask=0;
    proc.triggerSpellFamily=4;proc.triggerSpellFamilyFlags={64,1028,0};
    d.proc=proc;
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedSteadyShotTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                                LocalSpellDefinition* internalAura=nullptr) {
    // Improved Steady Shot: spell_proc -53221 (family 9 0/1 = Steady Shot, SpellTypeMask 0, HIT)
    // 5/10/15 % -> 53220: the next Aimed / Arcane / Chimera Shot +15 % damage and -20 % cost, one charge
    // (its own DBC ProcFlags spend it on that shot).
    constexpr uint32_t ids[]={53221,53222,53224},chances[]={5,10,15},bps[]={3,9,14};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=4||d.talentId!=2133||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,208},{28,1},{34,320},{35,chances[rank-1]},{46,1},{68,0xffffffff},
        {71,6},{74,1},{75,1},{80,bps[rank-1]},{81,0xffffffff},{86,1},{95,42},{110,1},{116,53220},{122,4096},{125,8192},{208,9},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000}})||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,53220);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),53220,{{4,262160},{10,64},{28,1},{34,69952},{35,100},{36,1},
        {40,29},{46,1},{68,0xffffffff},{71,6},{72,6},{74,1},{75,1},{80,14},{81,uint32_t(-21)},{86,1},{87,1},{95,108},{96,108},
        {111,14},{122,133120},{124,1},{125,133120},{127,1},{208,9},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},
        {231,0x3f800000}})||!warriorProgressionSelfTables(t,29,12000))return false;
    LocalSpellDefinition aura;aura.id=53220;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=4;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=1;
    aura.durationMs=12000;aura.spellFamily=9;
    auto& dmg=aura.passiveCastModifiers[0];dmg.operation=0;dmg.percentage=true;dmg.active=true;dmg.anyDirection=true;
    dmg.amount=15;dmg.mask={133120,0,1};
    auto& cost=aura.passiveCastModifiers[1];cost.operation=14;cost.percentage=true;cost.active=true;cost.anyDirection=true;
    cost.amount=-20;cost.mask={133120,0,1};
    aura.buffTimedSpellMods=true;aura.spellModCharges=1;
    aura.procParentTalentId=2133;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=53220;
    proc.flags=320;proc.chance=uint8_t(chances[rank-1]);proc.amount=15;proc.schoolMask=1;proc.spellTypeMask=0;
    proc.triggerSpellFamily=9;proc.triggerSpellFamilyFlags={0,1,0};
    d.proc=proc;
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientBackdraftTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                       LocalSpellDefinition* internalAura=nullptr) {
    // Backdraft: spell_proc -47258 (family 5 0/0x800000 = Conflagrate, HIT) 100 % -> 54274/54276/54277:
    // Destruction spells' cast time and global cooldown -10/20/30 % for 15 s, three charges. 54274/54276 have
    // no spell_proc row (generated: HIT, PROC_ATTR_REQ_SPELLMOD, their magic ProcFlags 0x15000); 54277's row
    // spends at the cast and only on family 5 357/131264.
    constexpr uint32_t ids[]={47258,47259,47260},children[]={54274,54276,54277};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=256||d.talentId!=1888||!rank||rank>3||d.id!=ids[rank-1])return false;
    const uint32_t flags=rank==1?69632u:65536u,childId=children[rank-1],mask0=rank==1?293u:357u;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,448},{7,67108864},{28,1},{34,flags},{35,100},{46,1},{68,0xffffffff},
        {71,6},{74,1},{86,1},{95,42},{110,7},{116,childId},{122,516},{123,65536},{208,5},{216,0x3f800000},{217,0x3f800000},
        {218,0x3f800000},{225,1},{230,0x3f800000},{231,0x3f800000}})||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,childId);
    const uint32_t bp=uint32_t(-int32_t(10*rank)-1);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),childId,{{2,1},{28,1},{34,86016},{35,100},{36,3},{40,8},
        {46,1},{68,0xffffffff},{71,6},{72,6},{74,1},{75,1},{80,bp},{81,bp},{86,1},{87,1},{95,108},{96,108},{110,10},{111,21},
        {122,mask0},{123,200896},{125,mask0},{126,200896},{208,5},{213,1},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},
        {225,1}})||!warriorProgressionSelfTables(t,8,15000))return false;
    LocalSpellDefinition aura;aura.id=childId;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=256;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=1;aura.dispelType=1;
    aura.durationMs=15000;aura.spellFamily=5;
    for(unsigned k=0;k<2;++k) {
        auto& mod=aura.passiveCastModifiers[k];mod.operation=k?21:10;mod.percentage=true;mod.active=true;mod.anyDirection=true;
        mod.amount=-int32_t(10*rank);mod.mask={mask0,200896,0};
    }
    aura.buffTimedSpellMods=true;aura.spellModCharges=3;
    if(rank==3) {aura.spellModCastPhase=true;aura.spellModChargeMask={357,131264,0};}
    else aura.spellModMagic=true;
    aura.procParentTalentId=1888;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=childId;
    proc.flags=flags;proc.chance=100;proc.amount=10*rank;proc.schoolMask=1;proc.spellTypeMask=0;
    proc.triggerSpellFamily=5;proc.triggerSpellFamilyFlags={0,0x800000,0};
    d.proc=proc;
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientBrainFreezeTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                         LocalSpellDefinition* internalAura=nullptr) {
    // Brain Freeze: spell_proc -44546 (family 3 736/4096, ProcFlags 0x11000, HIT) 5/10/15 % -> 57761
    // "Fireball!": the next Fireball / Frostfire Bolt costs no mana and is instant for 15 s, spent at the cast
    // (spell_proc 57761 CAST, DAMAGE, PROC_ATTR_REQ_SPELLMOD, Charges 1). spell_mage_brain_freeze only refuses
    // chill spells (0x100000) other than Improved Blizzard's; none of a character's matching spells carries it.
    constexpr uint32_t ids[]={44546,44548,44549},chances[]={5,10,15};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=128||d.talentId!=1854||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,262352},{7,67633152},{28,1},{34,65536},{35,chances[rank-1]},{39,1},
        {46,1},{68,0xffffffff},{71,6},{74,1},{80,0xffffffff},{86,1},{95,42},{110,23},{116,57761},{122,64},{123,512},{208,3},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}})||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,57761);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),57761,{{2,1},{4,327680},{6,4},{7,0x40000000},{8,128},{10,64},
        {28,1},{35,101},{38,10},{39,10},{40,8},{46,6},{68,0xffffffff},{71,6},{72,6},{74,1},{75,1},{80,uint32_t(-1001)},
        {81,uint32_t(-100001)},{86,1},{87,1},{95,108},{96,108},{110,14},{111,10},{122,1},{123,4096},{125,1},{126,4096},{208,3},
        {210,2},{211,8},{213,1},{214,1},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,16}})||
        !warriorProgressionSelfTables(t,8,15000))return false;
    LocalSpellDefinition aura;aura.id=57761;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=128;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=16;aura.dispelType=1;
    aura.durationMs=15000;aura.spellFamily=3;aura.spellFamilyFlags={0,2,8};
    auto& cost=aura.passiveCastModifiers[0];cost.operation=14;cost.percentage=true;cost.active=true;cost.anyDirection=true;
    cost.amount=-1000;cost.mask={1,4096,0};
    auto& cast=aura.passiveCastModifiers[1];cast.operation=10;cast.percentage=true;cast.active=true;cast.anyDirection=true;
    cast.amount=-100000;cast.mask={1,4096,0};
    aura.buffTimedSpellMods=true;aura.spellModCharges=1;aura.spellModCastPhase=true;
    aura.procParentTalentId=1854;aura.baseLevel=10;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=57761;
    proc.flags=69632;proc.chance=uint8_t(chances[rank-1]);proc.amount=100;proc.schoolMask=1;proc.spellTypeMask=0;
    proc.triggerSpellFamily=3;proc.triggerSpellFamilyFlags={736,4096,0};
    d.proc=proc;
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientSwordAndBoardTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                           LocalSpellDefinition* internalAura=nullptr) {
    // Sword and Board: EFFECT1 ADD_FLAT_MODIFIER CRITICAL_CHANCE +5/10/15 on Devastate and spell_proc -46951
    // (family 4 1024/64 = Revenge / Devastate, HIT) 10/20/30 % -> 50227: the next Shield Slam costs no rage for 5 s,
    // one charge (generated row: HIT, PROC_ATTR_REQ_SPELLMOD); spell_warr_sword_and_board removes category 1209's
    // (Shield Slam) cooldown on the proc.
    constexpr uint32_t ids[]={46951,46952,46953},chances[]={10,20,30};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1||d.talentId!=1871||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{28,1},{34,16},{35,chances[rank-1]},{39,1},{46,1},{68,0xffffffff},
        {71,6},{72,6},{74,1},{75,1},{80,0xffffffff},{81,5*rank-1},{86,1},{87,1},{95,42},{96,107},{110,1},{111,7},{116,50227},
        {126,64},{208,4},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}})||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,50227);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),50227,{{4,16},{10,64},{28,1},{34,16},{35,100},{36,1},{39,1},
        {40,28},{46,1},{68,0xffffffff},{71,6},{74,1},{75,1},{80,uint32_t(-101)},{81,0xffffffff},{86,1},{95,108},{110,14},
        {123,512},{125,1024},{208,4},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}})||
        !warriorProgressionSelfTables(t,28,5000))return false;
    LocalSpellDefinition aura;aura.id=50227;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=1;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=1;
    aura.durationMs=5000;aura.spellFamily=4;
    auto& cost=aura.passiveCastModifiers[0];cost.operation=14;cost.percentage=true;cost.active=true;cost.anyDirection=true;
    cost.amount=-100;cost.mask={0,512,0};
    aura.buffTimedSpellMods=true;aura.spellModCharges=1;
    aura.procParentTalentId=1871;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=50227;
    proc.flags=16;proc.chance=uint8_t(chances[rank-1]);proc.amount=100;proc.schoolMask=1;proc.spellTypeMask=0;
    proc.triggerSpellFamily=4;proc.triggerSpellFamilyFlags={1024,64,0};
    d.proc=proc;d.spellFamily=4;
    auto& crit=d.passiveCastModifiers[0];crit=LocalPassiveCastModifier{};crit.operation=7;crit.active=true;
    crit.amount=int32_t(5*rank);crit.mask={0,64,0};
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientHotStreakTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                       LocalSpellDefinition* internalAura=nullptr) {
    // Hot Streak: spell_proc -44445 (family 3 19/69632 = Fireball, Fire Blast, Scorch, Frostfire Bolt,
    // Living Bomb; SpellTypeMask DAMAGE, HIT). spell_mage_hot_streak counts critical hits, a non-critical hit
    // resets the count; the second critical hit in a row resets it and on roll_chance_i(EFFECT0 33/66/100)
    // casts 48108: the next Pyroblast is instant for 10 s, spent at the cast (spell_proc 48108 CAST,
    // PROC_ATTR_REQ_SPELLMOD, Charges 1).
    constexpr uint32_t ids[]={44445,44446,44448},amounts[]={33,66,100};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=128||d.talentId!=1850||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,262352},{7,67108864},{28,1},{34,65536},{35,100},{39,1},{46,1},
        {68,0xffffffff},{71,6},{72,6},{74,1},{75,1},{80,amounts[rank-1]-1},{81,24},{86,1},{87,1},{95,4},{96,4},{123,8},
        {128,262144},{208,3},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,4}})||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,48108);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),48108,{{10,64},{28,1},{35,101},{40,1},{46,1},{49,1},
        {68,0xffffffff},{71,6},{74,1},{80,uint32_t(-101)},{86,1},{95,108},{110,10},{122,4194304},{208,3},{216,0x3f800000},
        {217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000},{230,0x3f800000},{231,0x3f800000}})||
        !warriorProgressionSelfTables(t,1,10000))return false;
    LocalSpellDefinition aura;aura.id=48108;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=128;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=1;
    aura.durationMs=10000;aura.spellFamily=3;
    auto& mod=aura.passiveCastModifiers[0];mod.operation=10;mod.percentage=true;mod.active=true;mod.anyDirection=true;
    mod.amount=-100;mod.mask={4194304,0,0};
    aura.buffTimedSpellMods=true;aura.spellModCharges=1;aura.spellModCastPhase=true;
    aura.procParentTalentId=1850;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=48108;
    proc.flags=65536;proc.chance=100;proc.amount=amounts[rank-1];proc.schoolMask=4;proc.spellTypeMask=1;
    proc.triggerSpellFamily=3;proc.triggerSpellFamilyFlags={19,69632,0};
    d.proc=proc;
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedHamstringTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Hamstring: spell_proc -12289 (family 4 2 = Hamstring, SpellTypeMask 0, HIT) 5/10/15 % ->
    // HandleProcTriggerSpellAuraProc casts 23694 (MOD_ROOT 5 s, TARGET_UNIT_TARGET_ENEMY) triggered at the target.
    constexpr uint32_t ids[]={12289,12668,23695},chances[]={5,10,15};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1||d.talentId!=129||!rank||rank>3||d.id!=ids[rank-1])return false;
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const L r12={{4,464},{7,524288},{28,1},{34,87376},{35,chances[rank-1]},{39,1},{40,21},{46,1},{68,0xffffffff},{71,6},{74,1},
        {80,0xffffffff},{86,6},{95,42},{116,23694},{208,4},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}};
    const L r3={{4,464},{7,524288},{28,1},{34,87376},{35,15},{39,1},{46,1},{68,0xffffffff},{71,6},{74,1},
        {80,0xffffffff},{86,6},{95,42},{116,23694},{208,4},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}};
    if(!warriorProgressionSourceMatches(t,row,d.id,rank<3?r12:r3)||!warriorProgressionSelfTables(t,rank<3?21:0,-1))return false;
    const auto child=Tables::lookup(t.spellIndex,23694);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),23694,{{3,7},{6,4},{28,1},{35,101},{40,28},{46,13},
        {68,0xffffffff},{71,6},{86,6},{95,26},{214,2},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},
        {229,0x3f800000},{230,0x3f800000},{231,0x3f800000}}))return false;
    LocalProcDefinition proc;proc.effect=LocalProcEffect::CastAtEnemy;proc.spellId=23694;proc.amount=1;proc.schoolMask=1;
    proc.flags=87376;proc.chance=uint8_t(chances[rank-1]);proc.spellTypeMask=0;
    proc.triggerSpellFamily=4;proc.triggerSpellFamilyFlags={2,0,0};
    d.proc=proc;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientAftermathTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Aftermath: EFFECT1 ADD_PCT_MODIFIER PERIODIC_DAMAGE +3/6 % on Immolate and spell_proc -18119
    // (family 5 0/0x800000 = Conflagrate, SpellTypeMask 0, HIT) 50/100 % -> 18118 (daze: 70 % snare for 5 s)
    // cast triggered at the target.
    constexpr uint32_t ids[]={18119,18120},chances[]={50,100};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=256||d.talentId!=982||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{7,67108864},{28,1},{34,87376},{35,chances[rank-1]},{46,1},
        {68,0xffffffff},{71,6},{72,6},{75,1},{81,rank*3-1},{86,1},{87,1},{95,42},{96,108},{111,22},{116,18118},{125,4},{208,5},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000},{231,0x3f800000}})||
        !warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,18118);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),18118,{{2,1},{3,27},{4,8388608},{5,136},{6,4},{7,131072},
        {28,1},{35,101},{40,28},{46,13},{68,0xffffffff},{71,6},{74,1},{80,uint32_t(-71)},{83,11},{86,6},{95,33},{213,1},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,4},{229,0x3f800000},{230,0x3f800000},{231,0x3f800000}}))return false;
    LocalProcDefinition proc;proc.effect=LocalProcEffect::CastAtEnemy;proc.spellId=18118;proc.amount=1;proc.schoolMask=1;
    proc.flags=87376;proc.chance=uint8_t(chances[rank-1]);proc.spellTypeMask=0;
    proc.triggerSpellFamily=5;proc.triggerSpellFamilyFlags={0,0x800000,0};
    d.proc=proc;d.spellFamily=5;
    auto& mod=d.passiveCastModifiers[0];mod=LocalPassiveCastModifier{};mod.operation=22;mod.percentage=true;mod.active=true;
    mod.amount=int32_t(3*rank);mod.mask={4,0,0};
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientThrowingSpecializationTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Throwing Specialization: EFFECT0 ADD_FLAT_MODIFIER RANGE +2/4 yards on family 8 1/1 and EFFECT1's
    // spell_proc -5952 (family 8 0/1 = Deadly Throw, SpellTypeMask 0, HIT) 50/100 % -> 51680 (INTERRUPT_CAST,
    // 3 s) cast triggered at the target.
    constexpr uint32_t ids[]={5952,51679},chances[]={50,100};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=8||d.talentId!=2072||!rank||rank>2||d.id!=ids[rank-1])return false;
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const L r1={{4,262352},{28,1},{34,349456},{35,50},{46,1},{68,0xffffffff},{71,6},{72,6},{74,1},{75,1},{80,1},{81,0xffffffff},
        {86,1},{87,1},{95,107},{96,42},{110,5},{117,51680},{122,1},{123,1},{208,8},{216,0x3f800000},{217,0x3f800000},
        {218,0x3f800000},{225,1}};
    const L r2={{4,262352},{7,67108864},{28,1},{34,349456},{35,100},{46,1},{68,0xffffffff},{71,6},{72,6},{74,1},{75,1},{80,3},
        {81,0xffffffff},{86,1},{87,1},{95,107},{96,42},{110,5},{117,51680},{122,1},{123,1},{208,8},{216,0x3f800000},
        {217,0x3f800000},{218,0x3f800000},{225,1}};
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?r1:r2)||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,51680);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),51680,{{4,16},{6,4},{7,131072},{28,1},{35,101},{40,27},
        {46,6},{68,0xffffffff},{71,68},{74,1},{80,0xffffffff},{83,26},{86,6},{122,1},{123,1},{216,0x3f800000},{217,0x3f800000},
        {218,0x3f800000},{225,1}}))return false;
    LocalProcDefinition proc;proc.effect=LocalProcEffect::CastAtEnemy;proc.spellId=51680;proc.amount=1;proc.schoolMask=1;
    proc.flags=349456;proc.chance=uint8_t(chances[rank-1]);proc.spellTypeMask=0;proc.sourceEffectMask=2;
    proc.triggerSpellFamily=8;proc.triggerSpellFamilyFlags={0,1,0};
    d.proc=proc;d.spellFamily=8;
    auto& mod=d.passiveCastModifiers[0];mod=LocalPassiveCastModifier{};mod.operation=5;mod.active=true;
    mod.amount=int32_t(2*rank);mod.mask={1,1,0};
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientVindicationTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Vindication: spell_proc -9452 (SpellTypeMask DAMAGE, HIT, PPM 3; DBC ProcFlags 0x11154) ->
    // 67 / 26017 (MOD_ATTACK_POWER -24/-47 for 10 s) cast triggered at the target.
    constexpr uint32_t ids[]={9452,26016},children[]={67,26017},chances[]={50,100};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=2||d.talentId!=1633||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{28,1},{34,69972},{35,chances[rank-1]},{46,1},{68,0xffffffff},
        {71,6},{74,1},{80,0xffffffff},{86,1},{95,42},{116,children[rank-1]},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},
        {225,1},{229,0x3f800000},{230,0x3f800000},{231,0x3f800000}})||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,children[rank-1]);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),children[rank-1],{{2,1},{5,136},{6,4},{7,131072},{10,67108864},
        {28,1},{35,101},{37,80},{38,20},{39,20},{40,1},{46,6},{68,0xffffffff},{71,6},{74,1},{75,rank==1?1u:0u},{76,1},
        {77,rank==1?3230452941u:3238841549u},{80,rank==1?uint32_t(-24):uint32_t(-47)},{81,rank==1?0xffffffffu:0u},
        {82,0xffffffff},{86,6},{95,99},{110,1},{208,10},{210,16384},{213,1},{214,1},{216,0x3f800000},{217,0x3f800000},
        {218,0x3f800000},{225,2}}))return false;
    LocalProcDefinition proc;proc.effect=LocalProcEffect::CastAtEnemy;proc.spellId=children[rank-1];proc.amount=1;proc.schoolMask=1;
    proc.flags=69972;proc.chance=uint8_t(chances[rank-1]);proc.ppm=3.f;proc.spellTypeMask=1;
    d.proc=proc;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientConcussiveBarrageTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Concussive Barrage: spell_proc -35100 (family 9 4096/0/1 = Multi-Shot / Chimera Shot, SpellTypeMask 0,
    // HIT; each rank's DBC ProcFlags) 50/100 % -> 35101 (daze: 50 % snare for 4 s) cast triggered at the target.
    constexpr uint32_t ids[]={35100,35102},chances[]={50,100},flags[]={131392,65856};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=4||d.talentId!=1351||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{7,67108864},{28,1},{34,flags[rank-1]},{35,chances[rank-1]},{46,1},
        {68,0xffffffff},{71,6},{74,1},{80,0xffffffff},{86,1},{95,42},{116,35101},{122,4096},{125,8192},{208,9},{216,0x3f800000},
        {217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000},{231,0x3f800000}})||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,35101);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),35101,{{3,11},{4,8388608},{5,128},{7,131072},{28,1},{35,101},
        {40,35},{46,1},{68,0xffffffff},{71,6},{74,1},{80,uint32_t(-51)},{86,6},{95,33},{213,1},{216,0x3f800000},{217,0x3f800000},
        {218,0x3f800000},{225,64},{230,0x3f800000},{231,0x3f800000}}))return false;
    LocalProcDefinition proc;proc.effect=LocalProcEffect::CastAtEnemy;proc.spellId=35101;proc.amount=1;proc.schoolMask=1;
    proc.flags=flags[rank-1];proc.chance=uint8_t(chances[rank-1]);proc.spellTypeMask=0;
    proc.triggerSpellFamily=9;proc.triggerSpellFamilyFlags={4096,0,1};
    d.proc=proc;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientShieldOfTheTemplarTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Shield of the Templar: EFFECT1 MOD_DAMAGE_PERCENT_TAKEN -1/2/3 % (all schools) and EFFECT2's
    // spell_proc -53709 (SchoolMask holy, family 10 16384 = Avenger's Shield, SpellTypeMask 0, HIT) 33/66/100 % ->
    // 63529 (silence 3 s) cast triggered at the target.
    constexpr uint32_t ids[]={53709,53710,53711},chances[]={33,66,100};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=2||d.talentId!=2204||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{28,1},{34,65792},{35,chances[rank-1]},{46,1},{68,0xffffffff},
        {72,6},{73,6},{75,1},{81,uint32_t(-int32_t(rank)-1)},{87,1},{88,1},{96,87},{97,42},{111,127},{118,63529},{122,16384},
        {123,1048640},{125,16384},{126,1048640},{208,10},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}})||
        !warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,63529);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),63529,{{2,1},{3,9},{6,4},{28,1},{35,101},{40,27},{41,3},
        {46,13},{68,0xffffffff},{71,6},{74,1},{86,6},{95,27},{208,8},{214,1},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},
        {225,1},{230,0x3f800000},{231,0x3f800000}}))return false;
    LocalProcDefinition proc;proc.effect=LocalProcEffect::CastAtEnemy;proc.spellId=63529;proc.amount=1;proc.schoolMask=1;
    proc.flags=65792;proc.chance=uint8_t(chances[rank-1]);proc.spellTypeMask=0;proc.sourceEffectMask=4;
    proc.triggerSchoolMask=2;proc.triggerSpellFamily=10;proc.triggerSpellFamilyFlags={16384,0,0};
    d.proc=proc;d.passiveSchoolTakenPct=int8_t(-int32_t(rank));d.passiveSchoolTakenMask=127;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientEarthAndMoonTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Earth and Moon: EFFECT1 MOD_DAMAGE_PERCENT_DONE +2/4/6 % (magic schools 126) and spell_proc -48506
    // (family 7 5 = Wrath / Starfire, SpellTypeMask 0, HIT) 100 % -> 60431/60432/60433 (MOD_DAMAGE_PERCENT_TAKEN
    // +4/9/13 % of the magic schools for 12 s) cast triggered at the target.
    constexpr uint32_t ids[]={48506,48510,48511},children[]={60431,60432,60433},done[]={2,4,6},taken[]={4,9,13};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1024||d.talentId!=1928||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,192},{28,1},{34,65536},{35,100},{46,1},{68,0xffffffff},{71,6},{72,6},
        {74,1},{75,1},{76,1},{81,done[rank-1]-1},{82,0xffffffff},{86,1},{87,1},{95,42},{96,79},{111,126},{116,children[rank-1]},
        {125,2},{126,32785},{208,7},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}})||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,children[rank-1]);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),children[rank-1],{{2,1},{4,8388608},{5,136},{6,4},{7,131072},
        {28,1},{35,101},{40,29},{46,6},{49,1},{68,0xffffffff},{71,6},{74,1},{80,taken[rank-1]-1},{86,6},{95,87},{110,126},{208,7},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,64},{229,0x3f800000},{230,0x3f800000},{231,0x3f800000}}))return false;
    LocalProcDefinition proc;proc.effect=LocalProcEffect::CastAtEnemy;proc.spellId=children[rank-1];proc.amount=1;proc.schoolMask=1;
    proc.flags=65536;proc.chance=100;proc.spellTypeMask=0;
    proc.triggerSpellFamily=7;proc.triggerSpellFamilyFlags={5,0,0};
    d.proc=proc;d.passiveSchoolDonePct=uint8_t(done[rank-1]);d.passiveSchoolDoneMask=126;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientTraumaTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Trauma: spell_proc -46854 (SpellTypeMask DAMAGE, HIT, HitMask CRITICAL; DBC ProcFlags 0x14) 100 % ->
    // 46856/46857 (MOD_MECHANIC_DAMAGE_TAKEN_PERCENT bleed +15/30 % for 60 s) cast triggered at the target.
    constexpr uint32_t ids[]={46854,46855},children[]={46856,46857},bp[]={0xffffffffu,29};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1||d.talentId!=1859||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{28,1},{34,20},{35,100},{39,1},{46,1},{68,0xffffffff},{71,6},
        {74,1},{75,1},{80,bp[rank-1]},{81,0xffffffff},{86,1},{95,42},{110,11},{116,children[rank-1]},{122,8208},{123,8},
        {125,8208},{126,8},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}})||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,children[rank-1]);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),children[rank-1],{{4,16},{7,131072},{28,1},{35,101},{39,1},
        {40,3},{46,1},{68,0xffffffff},{71,6},{74,1},{75,1},{80,rank*15-1},{81,0xffffffff},{86,6},{95,255},{110,15},{122,8208},
        {123,8},{125,8208},{126,8},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}}))return false;
    LocalProcDefinition proc;proc.effect=LocalProcEffect::CastAtEnemy;proc.spellId=children[rank-1];proc.amount=1;proc.schoolMask=1;
    proc.flags=20;proc.chance=100;proc.spellTypeMask=1;proc.hitMask=LocalProcHitCritical;
    d.proc=proc;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientBladeTwistingTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Blade Twisting (EquippedItemClass weapon, subclasses 173555): EFFECT1 ADD_PCT_MODIFIER DAMAGE +5/10 %
    // on Sinister Strike / Backstab and spell_proc -31124 (SpellTypeMask DAMAGE, HIT; DBC ProcFlags 0x14) 10 % ->
    // 31125/51585 (daze: 70 % snare for 4/8 s) cast triggered at the target.
    constexpr uint32_t ids[]={31124,31126},children[]={31125,51585};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=8||d.talentId!=1706||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,448},{28,1},{34,20},{35,10},{46,1},{68,2},{69,173555},{71,6},{72,6},
        {74,1},{75,1},{80,0xffffffff},{81,rank*5-1},{86,1},{87,1},{95,42},{96,108},{116,children[rank-1]},{125,6},{208,8},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000}})||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,children[rank-1]);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),children[rank-1],{{3,11},{4,262160},{7,131072},{28,1},{35,101},
        {39,1},{40,rank==1?35u:31u},{46,1},{68,0xffffffff},{71,6},{74,1},{80,uint32_t(-71)},{86,6},{95,33},{216,0x3f800000},
        {217,0x3f800000},{218,0x3f800000},{225,1}}))return false;
    LocalProcDefinition proc;proc.effect=LocalProcEffect::CastAtEnemy;proc.spellId=children[rank-1];proc.amount=1;proc.schoolMask=1;
    proc.flags=20;proc.chance=10;proc.spellTypeMask=1;
    d.proc=proc;d.spellFamily=8;d.requiredItemClass=2;d.requiredItemSubclasses=173555;d.requiredInventoryTypes=0;
    auto& mod=d.passiveCastModifiers[0];mod=LocalPassiveCastModifier{};mod.operation=0;mod.percentage=true;mod.active=true;
    mod.amount=int32_t(5*rank);mod.mask={6,0,0};
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientFuriousAttacksTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Furious Attacks: spell_proc 46910/46911 (PPM 5.5/7.5; DBC ProcFlags 0x4 = melee auto attack) ->
    // 56112 (MOD_HEALING_PCT -25 % for 10 s, two stacks) cast triggered at the target.
    constexpr uint32_t ids[]={46910,46911};constexpr float ppm[]={5.5f,7.5f};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1||d.talentId!=1865||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,262592},{28,1},{34,4},{35,100},{46,1},{68,0xffffffff},{71,6},{74,1},
        {75,1},{80,0xffffffff},{81,0xffffffff},{86,1},{95,42},{110,127},{116,56112},{216,0x3f800000},{217,0x3f800000},
        {218,0x3f800000},{225,1},{229,0x3f800000}})||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,56112);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),56112,{{7,131072},{28,1},{35,101},{40,1},{46,1},{49,2},
        {68,0xffffffff},{71,6},{74,1},{75,1},{80,uint32_t(-26)},{81,0xffffffff},{86,6},{95,118},{110,127},{216,0x3f800000},
        {217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000}}))return false;
    LocalProcDefinition proc;proc.effect=LocalProcEffect::CastAtEnemy;proc.spellId=56112;proc.amount=1;proc.schoolMask=1;
    proc.flags=4;proc.chance=100;proc.ppm=ppm[rank-1];proc.spellTypeMask=0;
    d.proc=proc;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedKickTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Kick: spell_proc -13754 (family 8 16 = Kick, SpellTypeMask 0, HIT) 50/100 % -> 18425
    // (silence 2 s) cast triggered at the target; Kick's hit is a NO_DMG_HEAL proc event.
    constexpr uint32_t ids[]={13754,13867},chances[]={50,100};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=8||d.talentId!=206||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{7,524288},{28,1},{34,87376},{35,chances[rank-1]},{40,21},{46,1},
        {68,0xffffffff},{71,6},{74,1},{80,0xffffffff},{86,1},{95,42},{116,18425},{208,8},{216,0x3f800000},{225,1},
        {229,0x3f800000}})||!warriorProgressionSelfTables(t,21,-1))return false;
    const auto child=Tables::lookup(t.spellIndex,18425);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),18425,{{2,1},{3,9},{6,4},{28,1},{35,101},{40,39},{41,3},
        {46,13},{68,0xffffffff},{71,6},{74,1},{86,6},{95,27},{208,8},{214,1},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},
        {225,1},{230,0x3f800000},{231,0x3f800000}}))return false;
    LocalProcDefinition proc;proc.effect=LocalProcEffect::CastAtEnemy;proc.spellId=18425;proc.amount=1;proc.schoolMask=1;
    proc.flags=87376;proc.chance=uint8_t(chances[rank-1]);proc.spellTypeMask=0;
    proc.triggerSpellFamily=8;proc.triggerSpellFamilyFlags={16,0,0};
    d.proc=proc;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedCounterspellTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Counterspell: spell_proc -11255 (family 3 16384 = Counterspell, SpellTypeMask 0, HIT) 100 % ->
    // 18469/55021 (silence 2/4 s) cast triggered at the target; Counterspell's hit is a NO_DMG_HEAL proc event.
    constexpr uint32_t ids[]={11255,12598},children[]={18469,55021},durations[]={39,35};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=128||d.talentId!=88||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{7,524288},{28,1},{34,87376},{35,100},{39,1},{46,1},{68,0xffffffff},
        {71,6},{74,1},{80,0xffffffff},{86,1},{95,42},{116,children[rank-1]},{208,3},{216,0x3f800000},{217,0x3f800000},
        {218,0x3f800000},{225,1}})||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,children[rank-1]);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),children[rank-1],{{2,1},{3,9},{5,136},{6,4},{7,1073872896},
        {28,1},{35,101},{40,durations[rank-1]},{41,3},{46,13},{68,0xffffffff},{71,6},{74,1},{86,6},{95,27},{208,3},{210,1073741824},
        {214,1},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,64},{230,0x3f800000},{231,0x3f800000}}))return false;
    LocalProcDefinition proc;proc.effect=LocalProcEffect::CastAtEnemy;proc.spellId=children[rank-1];proc.amount=1;proc.schoolMask=1;
    proc.flags=87376;proc.chance=100;proc.spellTypeMask=0;
    proc.triggerSpellFamily=3;proc.triggerSpellFamilyFlags={16384,0,0};
    d.proc=proc;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientGagOrderTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Gag Order: EFFECT1 ADD_PCT_MODIFIER EFFECT2 +5/10 % on Shield Slam (its SCHOOL_DAMAGE) and EFFECT0's
    // DUMMY spell_proc -12311 (family 4 2048/1 = Shield Bash / Heroic Throw, SpellTypeMask 0, HIT) 50/100 % ->
    // AuraEffect::HandleProc treats DUMMY as PROC_TRIGGER_SPELL: 18498 (silence 3 s) cast triggered at the target.
    constexpr uint32_t ids[]={12311,12958},chances[]={50,100};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1||d.talentId!=149||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{7,67108864},{28,1},{34,87376},{35,chances[rank-1]},{39,1},{46,1},
        {68,0xffffffff},{71,6},{72,6},{74,1},{75,1},{80,0xffffffff},{81,rank*5-1},{86,1},{87,1},{95,4},{96,108},{111,12},
        {116,18498},{126,512},{208,4},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}})||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,18498);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),18498,{{2,1},{3,9},{6,4},{7,1073741824},{28,1},{35,101},
        {40,27},{41,3},{46,13},{68,0xffffffff},{71,6},{74,1},{86,6},{95,27},{208,8},{216,0x3f800000},{217,0x3f800000},
        {218,0x3f800000},{225,1},{230,0x3f800000},{231,0x3f800000}}))return false;
    LocalProcDefinition proc;proc.effect=LocalProcEffect::CastAtEnemy;proc.spellId=18498;proc.amount=1;proc.schoolMask=1;
    proc.flags=87376;proc.chance=uint8_t(chances[rank-1]);proc.spellTypeMask=0;
    proc.triggerSpellFamily=4;proc.triggerSpellFamilyFlags={2048,1,0};
    d.proc=proc;d.spellFamily=4;
    auto& mod=d.passiveCastModifiers[0];mod=LocalPassiveCastModifier{};mod.operation=12;mod.percentage=true;mod.active=true;
    mod.amount=int32_t(5*rank);mod.mask={0,512,0};
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientElementalFocusTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                            LocalSpellDefinition* internalAura=nullptr) {
    // Elemental Focus: spell_proc 16164 (SchoolMask fire/frost/nature, ProcFlags 0x10000, SpellTypeMask DAMAGE,
    // HIT, HitMask CRITICAL, Cooldown 500) -> 16246 Clearcasting: the next two shaman spells' mana cost -40 % for 15 s,
    // spent at the cast (spell_proc 16246 CAST, REQ_MANA_COST | REQ_SPELLMOD). spell_sha_elemental_focus refuses
    // Frostbrand / Flametongue Attack (family 11 0x1200000). spell_sha_clearcasting's EFFECT1 damage bonus is Elemental
    // Oath's EFFECT1; that talent (2049) is not admitted, so the bonus stays zero as without it.
    if(d.allowableClasses!=64||d.talentId!=574||d.talentRank!=1||d.id!=16164)return false;
    if(!warriorProgressionSourceMatches(t,row,16164,{{4,464},{7,67108864},{28,1},{34,87376},{35,100},{39,1},{46,1},
        {68,0xffffffff},{71,6},{74,1},{80,0xffffffff},{86,1},{95,42},{116,16246},{208,11},{216,0x3f800000},{217,0x3f800000},
        {218,0x3f800000},{225,1}})||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,16246);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),16246,{{2,1},{4,327680},{28,1},{34,87376},{35,100},{36,2},
        {38,10},{39,10},{40,8},{46,6},{68,0xffffffff},{71,6},{72,6},{74,1},{75,1},{80,uint32_t(-41)},{81,0xffffffff},{86,1},
        {87,1},{95,108},{96,79},{110,14},{111,28},{122,2551185859u},{123,5120},{124,16},{125,2416967683u},{126,6160},{208,11},
        {210,16384},{213,1},{214,1},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,64}})||
        !warriorProgressionSelfTables(t,8,15000))return false;
    LocalSpellDefinition aura;aura.id=16246;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=64;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=64;aura.dispelType=1;
    aura.durationMs=15000;aura.spellFamily=11;aura.spellFamilyFlags={0,16384,0};
    auto& cost=aura.passiveCastModifiers[0];cost.operation=14;cost.percentage=true;cost.active=true;cost.anyDirection=true;
    cost.amount=-40;cost.mask={2551185859u,5120,16};
    aura.buffTimedSpellMods=true;aura.spellModCharges=2;aura.spellModCastPhase=true;
    aura.procParentTalentId=574;aura.baseLevel=10;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=16246;
    proc.flags=65536;proc.chance=100;proc.amount=40;proc.schoolMask=1;proc.spellTypeMask=1;proc.cooldownMs=500;
    proc.hitMask=LocalProcHitCritical;proc.triggerSchoolMask=28;
    d.proc=proc;
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientFirestarterTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                         LocalSpellDefinition* internalAura=nullptr) {
    // Firestarter: spell_proc -44442 (family 3 0x800000/64 = Blast Wave / Dragon's Breath, SpellTypeMask 0, HIT,
    // Cooldown 1000) 50/100 % -> 54741: the next Flamestrike is instant and free for 10 s, spent at its cast
    // (spell_proc 54741 CAST, family 3 4, SpellTypeMask 5, Charges 1).
    constexpr uint32_t ids[]={44442,44443},chances[]={50,100},misc[]={6971,6970};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=128||d.talentId!=1849||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,262352},{28,1},{34,65536},{35,chances[rank-1]},{39,1},{46,1},
        {68,0xffffffff},{71,6},{74,1},{80,0xffffffff},{86,1},{95,42},{110,misc[rank-1]},{116,54741},{122,8388612},{123,65536},
        {128,262144},{208,3},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,4}})||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,54741);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),54741,{{28,1},{35,101},{40,1},{46,1},{68,0xffffffff},{71,6},
        {72,6},{74,1},{75,1},{80,uint32_t(-101)},{81,uint32_t(-101)},{86,1},{87,1},{95,108},{96,108},{110,10},{111,14},{122,4},
        {125,4},{208,3},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}})||!warriorProgressionSelfTables(t,1,10000))return false;
    LocalSpellDefinition aura;aura.id=54741;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=128;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=1;
    aura.durationMs=10000;aura.spellFamily=3;
    for(unsigned k=0;k<2;++k) {
        auto& mod=aura.passiveCastModifiers[k];mod.operation=k?14:10;mod.percentage=true;mod.active=true;mod.anyDirection=true;
        mod.amount=-100;mod.mask={4,0,0};
    }
    aura.buffTimedSpellMods=true;aura.spellModCharges=1;aura.spellModCastPhase=true;aura.spellModChargeMask={4,0,0};
    aura.procParentTalentId=1849;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=54741;
    proc.flags=65536;proc.chance=uint8_t(chances[rank-1]);proc.amount=100;proc.schoolMask=4;proc.spellTypeMask=0;proc.cooldownMs=1000;
    proc.triggerSpellFamily=3;proc.triggerSpellFamilyFlags={8388608,64,0};
    d.proc=proc;
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientRapidKillingTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                          LocalSpellDefinition* internalAura=nullptr) {
    // Rapid Killing: EFFECT1 ADD_FLAT_MODIFIER COOLDOWN -60/-120 s on Rapid Fire and PROC_FLAG_KILL (no spell_proc
    // row: SpellMgr adds PROC_ATTR_REQ_EXP_OR_HONOR) -> 35098/35099: the next Aimed / Arcane / Chimera Shot +10/20 %
    // damage within 20 s, one charge (generated row: HIT, PROC_ATTR_REQ_SPELLMOD; ProcFlags 0x140 ranged).
    constexpr uint32_t ids[]={34948,34949},children[]={35098,35099};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=4||d.talentId!=1819||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{28,1},{34,2},{35,100},{46,1},{68,0xffffffff},{71,6},{72,6},{74,1},
        {75,1},{80,0xffffffff},{81,uint32_t(-int32_t(60000*rank)-1)},{86,1},{87,1},{95,42},{96,107},{111,11},
        {116,children[rank-1]},{122,2048},{125,32},{208,9},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},
        {229,0x3f800000},{231,0x3f800000}})||!warriorProgressionSelfTables(t))return false;
    const uint32_t childId=children[rank-1];
    const auto child=Tables::lookup(t.spellIndex,childId);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),childId,{{4,134217728},{28,1},{34,320},{35,100},{36,1},
        {40,18},{46,1},{68,0xffffffff},{71,6},{74,1},{80,rank*10-1},{86,1},{95,108},{122,133120},{124,1},{208,9},{210,16777216},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000}})||!warriorProgressionSelfTables(t,18,20000))return false;
    LocalSpellDefinition aura;aura.id=childId;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=4;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=1;
    aura.durationMs=20000;aura.spellFamily=9;aura.spellFamilyFlags={0,16777216,0};
    auto& dmg=aura.passiveCastModifiers[0];dmg.operation=0;dmg.percentage=true;dmg.active=true;dmg.anyDirection=true;
    dmg.amount=int32_t(10*rank);dmg.mask={133120,0,1};
    aura.buffTimedSpellMods=true;aura.spellModCharges=1;
    aura.procParentTalentId=1819;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=childId;
    proc.flags=2;proc.chance=100;proc.amount=10*rank;proc.schoolMask=1;
    proc.attributesMask=0x1; // LocalProcRequireXpOrHonor
    d.proc=proc;d.spellFamily=9;
    auto& cd=d.passiveCastModifiers[0];cd=LocalPassiveCastModifier{};cd.operation=11;cd.active=true;
    cd.amount=-int32_t(60000*rank);cd.mask={32,0,0};
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientArtOfWarTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                      LocalSpellDefinition* internalAura=nullptr) {
    // The Art of War: EFFECT0 ADD_PCT_MODIFIER DAMAGE +5/10 % on Judgements / Divine Storm / Crusader Strike and
    // EFFECT1's spell_proc -53486 (family 10 0x800000/0x28000, HIT, HitMask CRITICAL, PROC_ATTR_TRIGGERED_CAN_PROC) ->
    // 53489/59578: the next Flash of Light / Exorcism cast time -0.75 s / -100 % for 15 s, one charge (generated row:
    // HIT, PROC_ATTR_REQ_SPELLMOD; magic ProcFlags 0x14000).
    constexpr uint32_t ids[]={53486,53488},children[]={53489,59578};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=2||d.talentId!=2176||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{28,1},{34,4116},{35,100},{46,1},{68,0xffffffff},{71,6},{72,6},
        {74,1},{75,1},{76,1},{80,rank*5-1},{81,0xffffffff},{82,0xffffffff},{86,1},{87,1},{95,108},{96,42},{117,children[rank-1]},
        {122,8388608},{123,163840},{124,8},{208,10},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},
        {229,0x3f800000}})||!warriorProgressionSelfTables(t))return false;
    const uint32_t childId=children[rank-1];
    const auto child=Tables::lookup(t.spellIndex,childId);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),childId,{{2,1},{8,576},{10,64},{28,1},{34,81920},{35,100},
        {36,1},{40,8},{46,1},{68,0xffffffff},{71,6},{74,1},{75,1},{76,1},{80,rank==1?uint32_t(-751):uint32_t(-101)},
        {81,0xffffffff},{82,0xffffffff},{86,1},{95,rank==1?107u:108u},{110,10},{122,1073741824},{123,2},{208,10},{211,2},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000}})||!warriorProgressionSelfTables(t,8,15000))return false;
    LocalSpellDefinition aura;aura.id=childId;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=2;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=1;aura.dispelType=1;
    aura.durationMs=15000;aura.spellFamily=10;aura.spellFamilyFlags={0,0,2};
    auto& mod=aura.passiveCastModifiers[0];mod.operation=10;mod.percentage=rank==2;mod.active=true;mod.anyDirection=true;
    mod.amount=rank==1?-750:-100;mod.mask={1073741824,2,0};
    aura.buffTimedSpellMods=true;aura.spellModCharges=1;aura.spellModMagic=true;
    aura.procParentTalentId=2176;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=childId;
    proc.flags=4116;proc.chance=100;proc.amount=rank==1?750:100;proc.schoolMask=1;proc.spellTypeMask=0;
    proc.hitMask=LocalProcHitCritical;proc.attributesMask=0x2;proc.sourceEffectMask=2;
    proc.triggerSpellFamily=10;proc.triggerSpellFamilyFlags={8388608,163840,0};
    d.proc=proc;d.spellFamily=10;
    auto& dmg=d.passiveCastModifiers[0];dmg=LocalPassiveCastModifier{};dmg.operation=0;dmg.percentage=true;dmg.active=true;
    dmg.amount=int32_t(5*rank);dmg.mask={8388608,163840,8};
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientSurgeOfLightTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                          LocalSpellDefinition* internalAura=nullptr) {
    // Surge of Light: spell_proc -33150 (SpellTypeMask DAMAGE|HEAL, HIT, HitMask CRITICAL,
    // PROC_ATTR_TRIGGERED_CAN_PROC, Cooldown 6000; each rank's DBC ProcFlags) 25/50 % -> 33151: the next Smite /
    // Flash Heal costs no mana, is instant and cannot crit, 10 s, one charge (generated row: HIT, REQ_SPELLMOD, magic).
    constexpr uint32_t ids[]={33150,33154},chances[]={25,50},flags[]={344064,81920};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=16||d.talentId!=1766||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{7,67633152},{28,1},{34,flags[rank-1]},{35,chances[rank-1]},{46,1},
        {68,0xffffffff},{71,6},{74,1},{80,0xffffffff},{86,1},{95,42},{116,33151},{208,6},{216,0x3f800000},{217,0x3f800000},
        {218,0x3f800000},{225,1},{229,0x3f800000},{230,0x3f800000},{231,0x3f800000}})||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,33151);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),33151,{{2,1},{4,65536},{14,1073741824},{28,1},{34,81920},
        {35,100},{36,1},{40,1},{46,1},{68,0xffffffff},{71,6},{72,6},{73,6},{74,1},{75,1},{76,1},{80,uint32_t(-101)},
        {81,uint32_t(-101)},{82,uint32_t(-10001)},{86,1},{87,1},{88,1},{95,108},{96,108},{97,108},{110,14},{111,10},{112,7},
        {122,2176},{125,2176},{128,2176},{208,6},{210,4096},{211,1024},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},
        {225,2}})||!warriorProgressionSelfTables(t,1,10000))return false;
    LocalSpellDefinition aura;aura.id=33151;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=16;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=2;aura.dispelType=1;
    aura.durationMs=10000;aura.spellFamily=6;aura.spellFamilyFlags={0,4096,1024};
    constexpr uint8_t ops[]={14,10,7};constexpr int32_t amounts[]={-100,-100,-10000};
    for(unsigned k=0;k<3;++k) {
        auto& mod=aura.passiveCastModifiers[k];mod.operation=ops[k];mod.percentage=true;mod.active=true;mod.anyDirection=true;
        mod.amount=amounts[k];mod.mask={2176,0,0};
    }
    aura.buffTimedSpellMods=true;aura.spellModCharges=1;aura.spellModMagic=true;
    aura.procParentTalentId=1766;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=33151;
    proc.flags=flags[rank-1];proc.chance=uint8_t(chances[rank-1]);proc.amount=100;proc.schoolMask=1;proc.spellTypeMask=3;
    proc.hitMask=LocalProcHitCritical;proc.attributesMask=0x2;proc.cooldownMs=6000;
    d.proc=proc;
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientSerendipityTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                         LocalSpellDefinition* internalAura=nullptr) {
    // Serendipity: spell_proc -63730 (family 6 2048/4 = Flash Heal / Binding Heal, SpellTypeMask 0, HIT,
    // Cooldown 100) -> 63731/63735/63734: Greater Heal / Prayer of Healing cast time -4/8/12 % per stack, three stacks,
    // 20 s, one charge (generated row: HIT, REQ_SPELLMOD, ProcFlags 0x4400).
    constexpr uint32_t ids[]={63730,63733,63737},children[]={63731,63735,63734};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=16||d.talentId!=1904||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,448},{7,67633152},{28,1},{34,16384},{35,100},{46,1},{68,0xffffffff},
        {71,6},{74,1},{75,1},{81,0xffffffff},{86,1},{95,42},{110,8152},{116,children[rank-1]},{122,6144},{208,6},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{231,0x3f800000}})||!warriorProgressionSelfTables(t))return false;
    const uint32_t childId=children[rank-1];
    const auto child=Tables::lookup(t.spellIndex,childId);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),childId,{{2,1},{28,1},{34,17408},{35,100},{36,1},{40,18},
        {46,1},{49,3},{68,0xffffffff},{71,6},{74,1},{80,uint32_t(-int32_t(4*rank)-1)},{86,1},{95,108},{110,10},{122,4608},
        {208,6},{210,4096},{211,1024},{213,1},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,2}})||
        !warriorProgressionSelfTables(t,18,20000))return false;
    LocalSpellDefinition aura;aura.id=childId;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=16;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=2;aura.dispelType=1;aura.maxAuraStacks=3;
    aura.durationMs=20000;aura.spellFamily=6;aura.spellFamilyFlags={0,4096,1024};
    auto& mod=aura.passiveCastModifiers[0];mod.operation=10;mod.percentage=true;mod.active=true;mod.anyDirection=true;
    mod.amount=-int32_t(4*rank);mod.mask={4608,0,0};
    aura.buffTimedSpellMods=true;aura.spellModCharges=1;aura.spellModMagic=true;
    aura.procParentTalentId=1904;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=childId;
    proc.flags=16384;proc.chance=100;proc.amount=4*rank;proc.schoolMask=1;proc.spellTypeMask=0;proc.cooldownMs=100;
    proc.triggerSpellFamily=6;proc.triggerSpellFamilyFlags={2048,4,0};
    d.proc=proc;
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientTasteForBloodTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Taste for Blood: spell_proc -56636 (family 4 32 = Rend, ProcFlags 0x40000 periodic, HIT, Cooldown 5800)
    // 33/66/100 % -> 60503: ABILITY_IGNORE_AURASTATE on Overpower for 9 s, one charge (spell_proc 60503: Overpower's
    // hit) - the same Overpower-ready state as Glyph of Overpower's 68051.
    constexpr uint32_t ids[]={56636,56637,56638},chances[]={33,66,100};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1||d.talentId!=2232||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{10,64},{28,1},{34,262144},{35,chances[rank-1]},{39,1},{46,1},
        {68,0xffffffff},{71,6},{74,1},{75,1},{80,0xffffffff},{81,0xffffffff},{86,1},{95,42},{110,11},{116,60503},
        {122,33554432},{125,33554432},{208,4},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}})||
        !warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,60503);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),60503,{{4,262144},{6,4},{28,1},{34,16},{35,100},{36,1},
        {38,1},{39,1},{40,105},{41,3},{46,13},{68,0xffffffff},{71,6},{86,1},{95,262},{122,4},{208,4},{216,0x3f800000},
        {217,0x3f800000},{218,0x3f800000},{225,1}})||!warriorProgressionSelfTables(t,105,9000))return false;
    LocalProcDefinition proc;proc.effect=LocalProcEffect::OverpowerReady;proc.spellId=60503;proc.amount=9000;proc.schoolMask=1;
    proc.flags=262144;proc.chance=uint8_t(chances[rank-1]);proc.spellTypeMask=0;proc.cooldownMs=5800;
    proc.triggerSpellFamily=4;proc.triggerSpellFamilyFlags={32,0,0};
    d.proc=proc;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientTidalWavesTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                        LocalSpellDefinition* internalAura=nullptr) {
    // Tidal Waves: EFFECT1/2 ADD_FLAT_MODIFIER SPELL_BONUS_DAMAGE +4..20 on Healing Wave / +2..10 on Lesser
    // Healing Wave and spell_proc -51562 (family 11 256/0/16 = Chain Heal / Riptide, HIT) 20..100 % -> 53390:
    // Healing Wave cast time -30 %, Lesser Healing Wave crit +25 %, 15 s, two charges (generated row: HIT,
    // REQ_SPELLMOD, magic ProcFlags 0x4400).
    constexpr uint32_t ids[]={51562,51563,51564,51565,51566};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=64||d.talentId!=2063||!rank||rank>5||d.id!=ids[rank-1])return false;
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const L r1={{4,464},{7,524288},{28,1},{34,17408},{35,20},{39,1},{46,1},{68,0xffffffff},{71,6},{72,6},{73,6},{74,1},{75,1},
        {76,1},{80,19},{81,3},{82,1},{86,1},{87,1},{88,1},{95,42},{96,107},{97,107},{110,7},{111,24},{112,24},{116,53390},
        {122,192},{123,8192},{125,64},{128,128},{208,11},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}};
    if(rank==1?!warriorProgressionSourceMatches(t,row,d.id,r1):
       (t.spells->getUInt32(row,35)!=rank*20||t.spells->getUInt32(row,80)!=rank*20-1||t.spells->getUInt32(row,81)!=rank*4-1||
        t.spells->getUInt32(row,82)!=rank*2-1||t.spells->getUInt32(row,116)!=53390||t.spells->getUInt32(row,34)!=17408||
        t.spells->getUInt32(row,111)!=24||t.spells->getUInt32(row,112)!=24||t.spells->getUInt32(row,125)!=64||
        t.spells->getUInt32(row,128)!=128||t.spells->getUInt32(row,208)!=11))return false;
    if(!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,53390);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),53390,{{2,1},{8,64},{28,1},{34,17408},{35,100},{36,2},{40,8},
        {46,1},{68,0xffffffff},{71,6},{72,6},{74,1},{75,1},{80,uint32_t(-31)},{81,24},{86,1},{87,1},{95,108},{96,107},{110,10},
        {111,7},{122,64},{125,128},{208,11},{210,67108864},{213,1},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}})||
        !warriorProgressionSelfTables(t,8,15000))return false;
    LocalSpellDefinition aura;aura.id=53390;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=64;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=1;aura.dispelType=1;
    aura.durationMs=15000;aura.spellFamily=11;aura.spellFamilyFlags={0,67108864,0};
    auto& cast=aura.passiveCastModifiers[0];cast.operation=10;cast.percentage=true;cast.active=true;cast.anyDirection=true;
    cast.amount=-30;cast.mask={64,0,0};
    auto& crit=aura.passiveCastModifiers[1];crit.operation=7;crit.active=true;crit.anyDirection=true;
    crit.amount=25;crit.mask={128,0,0};
    aura.buffTimedSpellMods=true;aura.spellModCharges=2;aura.spellModMagic=true;
    aura.procParentTalentId=2063;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=53390;
    proc.flags=17408;proc.chance=uint8_t(rank*20);proc.amount=30;proc.schoolMask=1;proc.spellTypeMask=0;
    proc.triggerSpellFamily=11;proc.triggerSpellFamilyFlags={256,0,16};
    d.proc=proc;d.spellFamily=11;
    auto& hw=d.passiveCastModifiers[0];hw=LocalPassiveCastModifier{};hw.operation=24;hw.active=true;hw.amount=int32_t(4*rank);hw.mask={64,0,0};
    auto& lhw=d.passiveCastModifiers[1];lhw=LocalPassiveCastModifier{};lhw.operation=24;lhw.active=true;lhw.amount=int32_t(2*rank);lhw.mask={128,0,0};
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientRimeTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                  LocalSpellDefinition* internalAura=nullptr) {
    // Rime: EFFECT0 ADD_FLAT_MODIFIER CRITICAL_CHANCE +5/10/15 on Icy Touch / Obliterate and EFFECT1's spell_proc
    // -49188 (family 15 0/0x20000 = Obliterate, HIT; spell_gen_no_offhand_proc: not the off-hand strike) 5/10/15 % ->
    // 59052 Freezing Fog: the next Howling Blast costs no runes for 15 s, one charge (generated row: HIT, REQ_SPELLMOD,
    // magic ProcFlags); spell_dk_rime removes every Howling Blast rank's cooldown.
    constexpr uint32_t ids[]={49188,56822,59057};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=1992||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?std::initializer_list<std::pair<uint32_t,uint32_t>>{{4,464},
        {7,67108864},{28,1},{34,69904},{35,5},{46,1},{68,0xffffffff},{71,6},{72,6},{74,1},{80,4},{86,1},{87,1},{95,107},{96,42},
        {110,7},{117,59052},{122,2},{123,131072},{208,15},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},
        {229,0x3f800000}}:std::initializer_list<std::pair<uint32_t,uint32_t>>{{4,464},{7,67108864},{28,1},{34,69904},
        {35,rank*5},{46,1},{68,0xffffffff},{71,6},{72,6},{74,1},{80,rank*5-1},{86,1},{87,1},{95,107},{96,42},{110,7},
        {117,59052},{122,2},{123,131072},{208,15},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},
        {229,0x3f800000},{231,0x3f800000}})||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,59052);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),59052,{{2,1},{4,151060480},{28,1},{34,65536},{35,100},{36,1},
        {40,8},{46,1},{68,0xffffffff},{71,6},{74,1},{76,1},{80,uint32_t(-1001)},{82,0xffffffff},{86,1},{87,1},{95,108},{110,14},
        {123,2},{126,2},{128,8192},{208,15},{213,1},{214,1},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,16}})||
        !warriorProgressionSelfTables(t,8,15000))return false;
    LocalSpellDefinition aura;aura.id=59052;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=32;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=16;aura.dispelType=1;
    aura.durationMs=15000;aura.spellFamily=15;
    auto& cost=aura.passiveCastModifiers[0];cost.operation=14;cost.percentage=true;cost.active=true;cost.anyDirection=true;
    cost.amount=-1000;cost.mask={0,2,0};
    aura.buffTimedSpellMods=true;aura.spellModCharges=1;aura.spellModMagic=true;
    aura.procParentTalentId=1992;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=59052;
    proc.flags=69904;proc.chance=uint8_t(rank*5);proc.amount=100;proc.schoolMask=1;proc.spellTypeMask=0;proc.sourceEffectMask=2;
    proc.triggerSpellFamily=15;proc.triggerSpellFamilyFlags={0,131072,0};
    d.proc=proc;d.spellFamily=15;
    auto& crit=d.passiveCastModifiers[0];crit=LocalPassiveCastModifier{};crit.operation=7;crit.active=true;
    crit.amount=int32_t(5*rank);crit.mask={2,131072,0};
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientSuddenDeathTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                         LocalSpellDefinition* internalAura=nullptr) {
    // Sudden Death: spell_proc -29723 (family 4, SpellTypeMask DAMAGE, HIT; DBC ProcFlags 20 = melee
    // auto attack and melee-class spells) 3/6/9 % -> 52437: ABILITY_IGNORE_AURASTATE on Execute for 10 s,
    // spell_proc 52437 (school 1, Execute, PROC_FLAG_DONE_SPELL_MELEE_DMG_CLASS, FINISH, 1 charge) spends it.
    // spell_warr_execute keeps at least EFFECT1 3/7/10 rage of every Execute (rage save).
    constexpr uint32_t ids[]={29723,29725,29724},chances[]={3,6,9},keep[]={3,7,10};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1||d.talentId!=1662||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{28,1},{34,20},{35,chances[rank-1]},{39,1},{46,1},{68,0xffffffff},
        {71,6},{74,1},{75,1},{80,rank==1?2u:rank==2?5u:8u},{81,keep[rank-1]-1},{86,1},{95,42},{110,11},{116,52437},
        {122,8208},{123,8},{125,8208},{126,8},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}})||
        !warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,52437);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),52437,{{4,0x20000010u},{5,1024},{28,1},{35,101},{36,1},
        {40,1},{46,1},{68,0xffffffff},{71,6},{86,1},{95,262},{122,0x20000000u},{208,4},{210,0x2000000u},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}})||
        !warriorProgressionSelfTables(t,1,10000))return false;
    LocalSpellDefinition aura;aura.id=52437;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=1;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=1;
    aura.durationMs=10000;aura.spellFamily=4;aura.spellFamilyFlags={0,0x2000000u,0};
    aura.ignoreAuraStateMask={0x20000000u,0,0};
    aura.procParentTalentId=1662;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    aura.proc.effect=LocalProcEffect::ConsumeOwnerAuraCharge;aura.proc.spellId=52437;
    aura.proc.flags=16;aura.proc.chance=100;aura.proc.charges=1;aura.proc.amount=100;
    aura.proc.schoolMask=1;aura.proc.spellFamily=4;aura.proc.spellFamilyFlags=aura.spellFamilyFlags;
    aura.proc.phaseMask=LocalProcPhaseFinish;aura.proc.triggerSchoolMask=1;
    aura.proc.triggerSpellFamily=4;aura.proc.triggerSpellFamilyFlags={0x20000000u,0,0};
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=52437;
    proc.flags=20;proc.chance=uint8_t(chances[rank-1]);proc.amount=100;proc.schoolMask=1;proc.spellTypeMask=1;
    proc.triggerSpellFamily=4;
    d.proc=proc;d.spellFamily=0;d.executeRageKeep=uint8_t(keep[rank-1]);
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientMartyrdomTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                       LocalSpellDefinition* internalAura=nullptr) {
    // Martyrdom: spell_proc -14531 (SpellTypeMask DAMAGE, HitMask CRITICAL; DBC ProcFlags 680 = taken melee
    // and ranged hits) 50/100 % -> Focused Casting 14743/27828 for 6 s: SPELLMOD_NOT_LOSE_CASTING_TIME +100 % on
    // the priest's spells and MECHANIC_DURATION_MOD interrupt -10/-20 %.
    constexpr uint32_t ids[]={14531,14774},children[]={14743,27828},chances[]={50,100};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=16||d.talentId!=321||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{28,1},{34,680},{35,chances[rank-1]},{46,1},{68,0xffffffff},
        {71,6},{86,1},{95,42},{116,children[rank-1]},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},
        {229,0x3f800000}})||!warriorProgressionSelfTables(t))return false;
    const uint32_t childId=children[rank-1];
    const auto child=Tables::lookup(t.spellIndex,childId);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),childId,{{2,1},{28,1},{35,101},{40,32},{46,1},{68,0xffffffff},
        {71,6},{72,6},{74,1},{75,1},{80,99},{81,uint32_t(-1-10*int32_t(rank))},{86,1},{87,1},{95,108},{96,232},{110,9},{111,26},
        {122,1144405648},{123,1156},{124,64},{208,6},{210,4096},{211,1024},{213,1},{214,1},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,2}})||
        !warriorProgressionSelfTables(t,32,6000))return false;
    LocalSpellDefinition aura;aura.id=childId;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=16;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=2;aura.dispelType=1;
    aura.durationMs=6000;aura.spellFamily=6;aura.spellFamilyFlags={0,4096,1024};
    auto& mod=aura.passiveCastModifiers[0];mod.operation=9;mod.percentage=true;mod.active=true;mod.anyDirection=true;
    mod.amount=100;mod.mask={1144405648,1156,64};aura.buffTimedSpellMods=true;
    aura.passiveMechanicDuration[1]={uint8_t(26),int8_t(-10*int32_t(rank))};
    aura.procParentTalentId=321;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=childId;
    proc.flags=680;proc.chance=uint8_t(chances[rank-1]);proc.amount=100;proc.schoolMask=1;proc.spellTypeMask=1;
    proc.hitMask=LocalProcHitCritical;
    d.proc=proc;
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientReckoningTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                       LocalSpellDefinition* internalAura=nullptr) {
    // Reckoning: spell_proc -20177 (SpellTypeMask DAMAGE; DBC ProcFlags 139944 = taken hits) 2-10 % -> 20178
    // for 8 s, 4 charges; spell_proc 20178 (DONE_MELEE_AUTO_ATTACK, HitMask 9335, chance 100) spends one per swing and
    // casts 32746 ADD_EXTRA_ATTACKS 1 - except on the extra attack it gave (AuraEffect::CheckEffectProc).
    constexpr uint32_t ids[]={20177,20179,20181,20180,20182};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=2||d.talentId!=1426||!rank||rank>5||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{8,524288},{28,1},{34,139944},{35,2*rank},{46,1},{68,0xffffffff},
        {71,6},{86,1},{95,42},{116,20178},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},
        {229,0x3f800000},{230,0x3f800000},{231,0x3f800000}})||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,20178),extra=Tables::lookup(t.spellIndex,32746);
    if(child<0||extra<0||!warriorProgressionSourceMatches(t,uint32_t(child),20178,{{4,150994944},{7,524288},{28,1},{34,4},{35,100},
        {36,4},{40,31},{46,1},{68,0xffffffff},{71,6},{86,1},{95,42},{116,32746},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{230,0x3f800000},{231,0x3f800000}})||
       !warriorProgressionSourceMatches(t,uint32_t(extra),32746,{{28,1},{35,101},{46,1},{68,0xffffffff},{71,19},{74,1},{86,1},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000},{230,0x3f800000},{231,0x3f800000}})||
        !warriorProgressionSelfTables(t,31,8000))return false;
    LocalSpellDefinition aura;aura.id=20178;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=2;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=1;aura.durationMs=8000;
    aura.procExtraAttackSpell=32746;
    aura.procParentTalentId=1426;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    aura.proc.effect=LocalProcEffect::ConsumeOwnerAuraCharge;aura.proc.spellId=20178;
    aura.proc.flags=4;aura.proc.chance=100;aura.proc.charges=4;aura.proc.amount=100;aura.proc.schoolMask=1;
    aura.proc.hitMask=9335;aura.proc.phaseMask=LocalProcPhaseHit;
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=20178;
    proc.flags=139944;proc.chance=uint8_t(2*rank);proc.amount=100;proc.schoolMask=1;proc.spellTypeMask=1;
    proc.hitMask=LocalProcHitNormal|LocalProcHitCritical;
    d.proc=proc;
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientSwordSpecializationTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Sword Specialization: spell_proc -12281 (SpellTypeMask DAMAGE, HIT, Cooldown 6000; DBC ProcFlags 20 = melee
    // auto attack and melee-class spells) 2-10 % -> 16459 ADD_EXTRA_ATTACKS 1, only from a one- or two-handed sword in
    // the striking hand (Aura::IsProcTriggeredOnEvent); its extra attack procs no further extra attack and ignores range.
    constexpr uint32_t ids[]={12281,12812,12813,12814,12815};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1||d.talentId!=123||!rank||rank>5||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{7,524288},{28,1},{34,20},{35,2*rank},{39,1},{46,1},{68,2},{69,384},
        {71,6},{74,1},{80,0xffffffff},{86,1},{95,42},{116,16459},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}})||
       !warriorProgressionSelfTables(t))return false;
    const auto extra=Tables::lookup(t.spellIndex,16459);
    if(extra<0||!warriorProgressionSourceMatches(t,uint32_t(extra),16459,{{28,1},{35,101},{46,1},{68,0xffffffff},{71,19},{74,1},{86,1},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000},{230,0x3f800000},{231,0x3f800000}}))return false;
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ExtraAttack;proc.spellId=16459;proc.amount=1;proc.schoolMask=1;
    proc.flags=20;proc.chance=uint8_t(2*rank);proc.spellTypeMask=1;proc.cooldownMs=6000;
    proc.hitMask=LocalProcHitNormal|LocalProcHitCritical|LocalProcHitAbsorb;
    d.proc=proc;d.requiredItemClass=2;d.requiredItemSubclasses=384;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientHackAndSlashTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Hack and Slash: no spell_proc row - SpellMgr's generated entry (DBC ProcFlags 20, SpellTypeMask ALL, HIT,
    // default HitMask, no cooldown) 1-5 % -> 66923 ADD_EXTRA_ATTACKS 1, only from a one-handed axe or sword in the
    // striking hand; like Sword Specialization its extra attack procs no further extra attack and ignores range.
    constexpr uint32_t ids[]={13960,13961,13962,13963,13964};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=8||d.talentId!=242||!rank||rank>5||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{7,524288},{28,1},{34,20},{35,rank},{39,1},{46,1},{68,2},{69,129},
        {71,6},{74,1},{80,rank-1},{86,1},{95,42},{116,66923},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}})||
       !warriorProgressionSelfTables(t))return false;
    const auto extra=Tables::lookup(t.spellIndex,66923);
    if(extra<0||!warriorProgressionSourceMatches(t,uint32_t(extra),66923,{{28,1},{35,101},{46,1},{68,0xffffffff},{71,19},{74,1},{86,1},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000},{230,0x3f800000},{231,0x3f800000}}))return false;
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ExtraAttack;proc.spellId=66923;proc.amount=1;proc.schoolMask=1;
    proc.flags=20;proc.chance=uint8_t(rank);proc.spellTypeMask=7;
    proc.hitMask=LocalProcHitNormal|LocalProcHitCritical|LocalProcHitAbsorb;
    d.proc=proc;d.requiredItemClass=2;d.requiredItemSubclasses=129;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientSoulLeechTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Soul Leech: spell_proc -30293 (family 5 385/8519872 = Shadow Bolt, Shadowburn, Death Coil, Soul Fire,
    // Incinerate, Searing Pain, Conflagrate, Chaos Bolt, Shadowfury; DAMAGE, HIT; DBC ProcFlags 65536) 10/20/30 %:
    // spell_warl_soul_leech casts 30294 at the warlock healing CalculatePct(damage, EFFECT0 20). Improved Soul Leech
    // (54117) is not admitted, so its mana and Replenishment part has no rank to read.
    constexpr uint32_t ids[]={30293,30295,30296};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=256||d.talentId!=1678||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{28,1},{34,65536},{35,10*rank},{46,1},{68,0xffffffff},{71,6},{74,1},
        {80,19},{86,1},{95,4},{122,897},{123,192},{208,5},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},
        {229,0x3f800000},{230,0x3f800000},{231,0x3f800000}})||!warriorProgressionSelfTables(t))return false;
    const auto heal=Tables::lookup(t.spellIndex,30294);
    if(heal<0||!warriorProgressionSourceMatches(t,uint32_t(heal),30294,{{4,262144},{5,1024},{6,536870912},{28,1},{35,101},{46,1},
        {68,0xffffffff},{71,10},{74,1},{75,1},{81,0xffffffff},{86,1},{122,897},{123,192},{208,5},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,32},{231,0x3f800000}}))return false;
    LocalProcDefinition proc;proc.effect=LocalProcEffect::HealOwnerPctDamage;proc.spellId=30294;proc.amount=20;proc.schoolMask=32;
    proc.flags=65536;proc.chance=uint8_t(10*rank);proc.spellTypeMask=1;
    proc.hitMask=LocalProcHitNormal|LocalProcHitCritical|LocalProcHitAbsorb;
    proc.triggerSpellFamily=5;proc.triggerSpellFamilyFlags={385,8519872,0};
    d.proc=proc;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientElementalDevastationTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                                  LocalSpellDefinition* internalAura=nullptr) {
    // Elemental Devastation: spell_proc -30160 (SpellTypeMask DAMAGE, HIT, HitMask CRITICAL, Cooldown 500; DBC
    // ProcFlags 65536 = harmful magic spells) -> 30165/29177/29178, a timed aura 52 (EquippedItemClass -1) of
    // +3/6/9 % melee critical chance for 10 s - the Master Tactician child shape.
    constexpr uint32_t ids[]={30160,29179,29180},children[]={30165,29177,29178};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=64||d.talentId!=1645||!rank||rank>3||d.id!=ids[rank-1])return false;
    const uint32_t childId=children[rank-1];
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{7,67108864},{28,1},{34,65536},{35,100},{46,1},{68,0xffffffff},
        {71,6},{74,1},{80,0xffffffff},{86,1},{95,42},{116,childId},{122,1073741824},{208,11},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000},{230,0x3f800000},{231,0x3f800000}})||
       !warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,childId);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),childId,{{4,16},{28,1},{35,101},{40,1},{46,1},{68,0xffffffff},
        {71,6},{74,1},{80,rank*3-1},{86,1},{95,52},{122,1073741824},{208,11},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000},{230,0x3f800000},{231,0x3f800000}})||
        !warriorProgressionSelfTables(t,1,10000))return false;
    LocalSpellDefinition aura;aura.id=childId;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=64;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=1;
    aura.durationMs=10000;aura.passiveMeleeCritPct=uint8_t(rank*3);aura.requiredItemClass=-1;
    aura.spellFamily=11;aura.procParentTalentId=1645;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=childId;
    proc.flags=65536;proc.chance=100;proc.amount=rank*3;proc.schoolMask=1;proc.spellTypeMask=1;
    proc.hitMask=LocalProcHitCritical;proc.cooldownMs=500;
    d.proc=proc;
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientRedoubtTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                     LocalSpellDefinition* internalAura=nullptr) {
    // Redoubt (EquippedItemClass armor, shields): EFFECT1 MOD_SHIELD_BLOCKVALUE_PCT +10/20/30 and, with no
    // spell_proc row, SpellMgr's generated entry for EFFECT0 (DBC ProcFlags 680 = taken melee and ranged hits,
    // SpellTypeMask ALL, HIT, default HitMask, TRIGGERED_CAN_PROC for a taken PROC_TRIGGER_SPELL, EFFECT1 disabled)
    // 10 % -> 20128/20131/20132: block chance +10/20/30 % for 10 s, 5 charges that spell_proc 20128.. spends on a block.
    constexpr uint32_t ids[]={20127,20130,20135},children[]={20128,20131,20132};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=2||d.talentId!=1421||!rank||rank>3||d.id!=ids[rank-1])return false;
    const uint32_t childId=children[rank-1];
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{7,2},{8,524288},{28,1},{34,680},{35,10},{46,1},{68,4},{69,64},
        {71,6},{72,6},{75,1},{81,10*rank-1},{86,1},{87,1},{95,42},{96,150},{116,childId},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000},{231,0x3f800000}})||
       !warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,childId);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),childId,{{4,150994944},{28,1},{34,680},{35,100},{36,5},{40,1},
        {46,1},{68,0xffffffff},{71,6},{74,1},{80,10*rank-1},{86,1},{95,51},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000},{230,0x3f800000},{231,0x3f800000}})||
        !warriorProgressionSelfTables(t,1,10000))return false;
    LocalSpellDefinition aura;aura.id=childId;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=2;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=1;
    aura.durationMs=10000;aura.buffBlockPct=int32_t(10*rank);
    aura.procParentTalentId=1421;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    aura.proc.effect=LocalProcEffect::ConsumeOwnerAuraCharge;aura.proc.spellId=childId;
    aura.proc.flags=680;aura.proc.chance=100;aura.proc.charges=5;aura.proc.amount=100;aura.proc.schoolMask=1;
    aura.proc.hitMask=LocalProcHitBlock;aura.proc.phaseMask=LocalProcPhaseHit;
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=childId;
    proc.flags=680;proc.chance=10;proc.amount=100;proc.schoolMask=1;proc.spellTypeMask=7;
    proc.hitMask=LocalProcHitNormal|LocalProcHitCritical;
    proc.attributesMask=LocalProcTriggeredCanProc;proc.disableEffectsMask=2;
    d.proc=proc;d.passiveBlockValuePct=uint8_t(10*rank);d.requiredItemClass=4;d.requiredItemSubclasses=64;
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientNaturalReactionTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Natural Reaction (Stances Bear / Dire Bear): EFFECT0 MOD_DODGE_PERCENT +2/4/6 and EFFECT1's spell_proc
    // -57878 (SpellTypeMask DAMAGE, HitMask DODGE; DBC ProcFlags 172712 / 10920 = taken hits) -> 57893/59071/59072,
    // ENERGIZE 1/2/3 rage.
    constexpr uint32_t ids[]={57878,57880,57881},children[]={57893,59071,59072};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1024||d.talentId!=2242||!rank||rank>3||d.id!=ids[rank-1])return false;
    const uint32_t childId=children[rank-1],flags=rank==1?172712u:10920u;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{12,144},{28,1},{34,flags},{35,100},{46,1},{68,0xffffffff},
        {71,6},{72,6},{74,1},{75,1},{80,2*rank-1},{81,rank-1},{86,1},{87,1},{95,49},{96,42},{110,12},{117,childId},{122,33554432},
        {208,7},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{231,0x3f800000}})||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,childId);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),childId,{{2,1},{4,134217728},{6,4},{28,1},{35,101},{38,60},{39,60},
        {46,13},{68,0xffffffff},{71,30},{74,1},{80,rank*10-1},{86,1},{110,1},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},
        {225,1},{230,0x3f800000},{231,0x3f800000}})||!warriorProgressionSelfTables(t))return false;
    LocalProcDefinition proc;proc.effect=LocalProcEffect::RestorePower;proc.spellId=childId;
    proc.resourceType=1;proc.amount=rank;proc.schoolMask=1;proc.flags=flags;proc.chance=100;
    proc.spellTypeMask=1;proc.hitMask=LocalProcHitDodge;proc.sourceEffectMask=2;proc.requiredForms=144;
    d.proc=proc;d.passiveBearDodgePct=uint8_t(2*rank);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedDefensiveStanceTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                                     LocalSpellDefinition* internalAura=nullptr) {
    // Improved Defensive Stance (Stances: Defensive Stance): EFFECT0 MOD_DAMAGE_PERCENT_TAKEN -3/-6 % on the
    // magic schools and EFFECT1's spell_proc -29593 (SpellTypeMask DAMAGE, HitMask DODGE|PARRY|BLOCK; DBC ProcFlags
    // 174760 = taken hits) 50/100 % -> Enrage 57514/57516: physical damage done +5/10 % for 12 s.
    constexpr uint32_t ids[]={29593,29594},children[]={57514,57516};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1||d.talentId!=1652||!rank||rank>2||d.id!=ids[rank-1])return false;
    const uint32_t childId=children[rank-1];
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,448},{12,131072},{28,1},{34,174760},{35,50*rank},{46,1},{68,0xffffffff},
        {71,6},{72,6},{74,1},{75,1},{80,uint32_t(-1-3*int32_t(rank))},{81,0xffffffff},{86,1},{87,1},{95,87},{96,42},{110,126},
        {117,childId},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000}})||
       !warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,childId);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),childId,{{1,21},{2,9},{3,31},{4,16777216},{8,524416},{9,8},
        {28,1},{35,101},{38,1},{39,1},{40,29},{46,1},{68,0xffffffff},{71,6},{74,1},{80,5*rank-1},{86,1},{95,79},{110,1},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{230,0x3f800000}})||
        !warriorProgressionSelfTables(t,29,12000))return false;
    LocalSpellDefinition aura;aura.id=childId;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=1;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=1;aura.dispelType=9;
    aura.durationMs=12000;aura.buffDamageDonePct=int16_t(5*rank);aura.buffDamageDoneMask=1;
    aura.procParentTalentId=1652;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=childId;
    proc.flags=174760;proc.chance=uint8_t(50*rank);proc.amount=5*rank;proc.schoolMask=1;proc.spellTypeMask=1;
    proc.hitMask=LocalProcHitDodge|LocalProcHitParry|LocalProcHitBlock;proc.sourceEffectMask=2;proc.requiredForms=131072;
    d.proc=proc;d.passiveSchoolTakenPct=int8_t(-3*int32_t(rank));d.passiveSchoolTakenMask=126;d.passiveRequiredForms=131072;
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientJuggernautTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d,
                                        LocalSpellDefinition* internalAura=nullptr) {
    // Juggernaut: EFFECT0 ABILITY_IGNORE_AURASTATE misc 1 on Charge (Spell::CheckCast's reqCombat = false: usable
    // in combat), EFFECT2 ADD_FLAT_MODIFIER COOLDOWN +5 s on Charge and EFFECT1's spell_proc 64976 (family 4 1 = Charge,
    // HIT) -> 65156: the next Slam or Mortal Strike +25 % critical chance for 10 s, one charge (generated row: HIT,
    // PROC_ATTR_REQ_SPELLMOD).
    if(d.allowableClasses!=1||d.talentId!=2283||d.talentRank!=1||d.id!=64976)return false;
    if(!warriorProgressionSourceMatches(t,row,64976,{{4,464},{28,1},{34,4096},{35,100},{46,1},{68,0xffffffff},
        {71,6},{72,6},{73,6},{74,1},{75,1},{76,1},{80,0xffffffff},{81,0xffffffff},{82,4999},{86,1},{87,1},{88,1},
        {95,262},{96,42},{97,107},{110,1},{111,7},{112,11},{117,65156},{122,1},{125,2097152},{128,1},{208,4},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}})||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,65156);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),65156,{{4,16},{28,1},{34,69648},{35,100},{36,1},{40,1},{46,1},
        {68,0xffffffff},{71,6},{74,1},{75,1},{76,1},{80,24},{81,0xffffffff},{82,0xffffffff},{86,1},{95,107},{110,7},
        {122,35651584},{125,2097152},{128,1073741825},{129,65536},{208,4},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}})||
        !warriorProgressionSelfTables(t,1,10000))return false;
    LocalSpellDefinition aura;aura.id=65156;aura.clientSpell=true;aura.triggeredOnly=true;
    aura.allowableClasses=1;aura.buffSelfOnly=true;aura.range=0;aura.schoolMask=1;
    aura.durationMs=10000;aura.spellFamily=4;
    auto& crit=aura.passiveCastModifiers[0];crit.operation=7;crit.active=true;crit.anyDirection=true;
    crit.amount=25;crit.mask={35651584,0,0};
    aura.buffTimedSpellMods=true;aura.spellModCharges=1;
    aura.procParentTalentId=2283;aura.baseLevel=1;
    aura.name=t.spells->getString(child,136);aura.iconId=t.spells->getUInt32(child,133);
    LocalProcDefinition proc;proc.effect=LocalProcEffect::ApplyOwnerAura;proc.spellId=65156;
    proc.flags=4096;proc.chance=100;proc.amount=100;proc.schoolMask=1;proc.spellTypeMask=0;proc.sourceEffectMask=2;
    proc.triggerSpellFamily=4;proc.triggerSpellFamilyFlags={1,0,0};
    d.proc=proc;d.spellFamily=4;d.ignoreAuraStateMask={1,0,0};d.ignoreAuraStateCombat=true;
    auto& cd=d.passiveCastModifiers[0];cd=LocalPassiveCastModifier{};cd.operation=11;cd.active=true;cd.anyDirection=true;
    cd.amount=5000;cd.mask={1,0,0};
    if(internalAura)*internalAura=std::move(aura);
    d.passive=true;d.buffSelfOnly=true;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientMoltenFuryTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Molten Fury: OVERRIDE_CLASS_SCRIPTS 4919/4920 - Unit::SpellPctDamageModsDone adds 6/12 % to every spell
    // ("Molten Fury should work on all spells", before IsAffectedOnSpell) at a victim in AURA_STATE_HEALTHLESS_35_PERCENT.
    constexpr uint32_t ids[]={31679,31680},scripts[]={4919,4920};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=128||d.talentId!=1732||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{28,1},{35,101},{46,1},{68,0xffffffff},{71,6},{74,1},{80,6*rank-1},
        {86,1},{95,112},{110,scripts[rank-1]},{122,551686903},{123,102472},{125,576},{208,3},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1},{229,0x3f800000},{231,0x3f800000}})||
       !warriorProgressionSelfTables(t))return false;
    d.passiveLowHealthSpellDonePct=uint8_t(6*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientOverrideScriptDamageTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // OVERRIDE_CLASS_SCRIPTS read by Unit::SpellPctDamageModsDone and MeleeDamageBonusDone for the spells of
    // the effect's class mask (IsAffectedOnSpell - not a white swing): 7277 Tundra Stalker +3..15 % at a victim
    // holding Frost Fever (55095), 7293 Rage of Rivendare +rank*2 % at a victim holding a death knight's
    // PERIODIC_DAMAGE of flags[1] 0x02000000 (Blood Plague); EFFECT1 MOD_EXPERTISE +1..5.
    const bool tundra=d.talentId==1998,rivendare=d.talentId==2036;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||(!tundra&&!rivendare)||!rank||rank>5)return false;
    constexpr uint32_t tundraIds[]={49202,50127,50128,50129,50130},rivendareIds[]={50117,50118,50119,50120,50121};
    if(d.id!=(tundra?tundraIds:rivendareIds)[rank-1])return false;
    if(tundra) {
    bool ok=false;
    switch(rank){
        case 1:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,2u},{86,1u},{87,1u},{88,1u},{95,112u},{96,240u},{110,7277u},{122,21242899u},{123,773001510u},{124,8u},{129,131074u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,16u}});break;
        case 2:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,4u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,5u},{81,1u},{86,1u},{87,1u},{88,1u},{95,112u},{96,240u},{110,7277u},{122,21242899u},{123,738394406u},{124,9u},{129,131074u},{208,15u},{209,131072u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,16u}});break;
        case 3:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,8u},{81,2u},{86,1u},{87,1u},{88,1u},{95,112u},{96,240u},{110,7277u},{122,21242899u},{123,739442982u},{124,8u},{129,131074u},{208,15u},{209,131072u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,16u}});break;
        case 4:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,11u},{81,3u},{86,1u},{87,1u},{88,1u},{95,112u},{96,240u},{110,7277u},{122,21242899u},{123,771952934u},{124,9u},{129,131074u},{208,15u},{209,131072u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,16u}});break;
        case 5:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,14u},{81,4u},{86,1u},{87,1u},{95,112u},{96,240u},{110,7277u},{122,21241875u},{123,771948838u},{124,9u},{208,15u},{209,131072u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,16u}});break;
        default:break;}
        if(!ok)return false;
    } else {
    bool ok=false;
    switch(rank){
        case 1:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,4294967295u},{86,1u},{87,1u},{95,112u},{96,240u},{110,7293u},{122,291774739u},{123,771948838u},{124,8u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}});break;
        case 2:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,9u},{81,1u},{86,1u},{87,1u},{95,112u},{96,240u},{110,7293u},{122,23339283u},{123,771948838u},{124,8u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}});break;
        case 3:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,9u},{81,2u},{86,1u},{87,1u},{95,112u},{96,240u},{110,7293u},{122,23339283u},{123,771948838u},{124,8u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}});break;
        case 4:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,4294967295u},{81,3u},{86,1u},{87,1u},{95,112u},{96,240u},{110,7293u},{122,24387859u},{123,771948838u},{124,8u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}});break;
        case 5:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,4294967295u},{81,4u},{86,1u},{87,1u},{95,112u},{96,240u},{110,7293u},{122,21242131u},{123,771948838u},{124,9u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}});break;
        default:break;}
        if(!ok)return false;
    }
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveOverrideScript=tundra?7277u:7293u;
    d.passiveOverrideScriptPct=uint8_t(tundra?t.spells->getInt32(row,80)+1:int32_t(rank*2));
    d.passiveOverrideScriptMask={t.spells->getUInt32(row,122),t.spells->getUInt32(row,123),t.spells->getUInt32(row,124)};
    d.passiveExpertise=uint8_t(t.spells->getInt32(row,81)+1);
    d.spellFamily=15;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientMercilessCombatTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Merciless Combat: OVERRIDE_CLASS_SCRIPTS 7277 with SpellIconID 2656 - Unit::SpellPctDamageModsDone /
    // MeleeDamageBonusDone add 6/12 % to the spells of its class mask (Icy Touch, Howling Blast, Obliterate, Frost
    // Strike) at a victim not above 35 % health. Its TargetAuraState (13) is not read for a passive.
    constexpr uint32_t ids[]={49024,49538};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=1993||!rank||rank>2||d.id!=ids[rank-1])return false;
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const L r1={{4,464},{7,524288},{21,13},{28,1},{39,1},{46,1},{68,0xffffffff},{71,6},{74,1},{80,5},{86,1},{95,112},{110,7277},
        {122,2},{123,131078},{208,15},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}};
    const L r2={{4,464},{21,13},{28,1},{35,101},{39,1},{46,1},{68,0xffffffff},{71,6},{74,1},{80,11},{86,1},{95,112},{110,7277},
        {122,2},{123,131078},{208,15},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}};
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?r1:r2)||!warriorProgressionSelfTables(t))return false;
    if(t.spells->getUInt32(row,133)!=2656)return false;
    d.passiveOverrideScript=7277;d.passiveOverrideScriptBelow35=true;d.passiveOverrideScriptPct=uint8_t(6*rank);
    d.passiveOverrideScriptMask={2,131078,0};d.spellFamily=15;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientShatterTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Shatter: OVERRIDE_CLASS_SCRIPTS 849/910/911 - Unit::GetUnitCriticalChance adds 17/34/50 (the cases fall
    // through) to the critical chance of the spells of its class mask at a victim in AURA_STATE_FROZEN.
    constexpr uint32_t ids[]={11170,12982,12983},scripts[]={849,910,911},crit[]={17,34,50};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=128||d.talentId!=67||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464},{28,1},{35,101},{39,1},{46,1},{68,0xffffffff},{71,6},{74,1},{86,1},
        {95,112},{110,scripts[rank-1]},{122,552211063},{123,1151048},{124,32},{208,3},
        {216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}})||!warriorProgressionSelfTables(t))return false;
    d.passiveOverrideScript=scripts[rank-1];d.passiveOverrideScriptPct=uint8_t(crit[rank-1]);
    d.passiveOverrideScriptMask={552211063,1151048,32};d.spellFamily=3;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientDeathsEmbraceTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Death's Embrace: two OVERRIDE_CLASS_SCRIPTS read by Unit::SpellPctDamageModsDone for the spells of their
    // class masks - EFFECT0 6927/6925/6916 +10/20/30 % to Drain Life while the warlock is in AURA_STATE_HEALTHLESS_20,
    // EFFECT1 6928/6926/6917 +4/8/12 % to the shadow spells at a victim in AURA_STATE_HEALTHLESS_35.
    constexpr uint32_t ids[]={47198,47199,47200},low[]={6927,6925,6916},victim[]={6928,6926,6917};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=256||d.talentId!=1875||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,192},{28,1},{35,101},{46,1},{68,0xffffffff},{71,6},{72,6},{74,1},{75,1},
        {80,10*rank-1},{81,4*rank-1},{86,1},{87,1},{95,112},{96,112},{110,low[rank-1]},{111,victim[rank-1]},{122,8},
        {125,533643},{126,366867},{208,5},{216,0x3f800000},{217,0x3f800000},{218,0x3f800000},{225,1}})||
       !warriorProgressionSelfTables(t))return false;
    d.passiveOverrideScript=low[rank-1];d.passiveOverrideScriptPct=uint8_t(10*rank);d.passiveOverrideScriptMask={8,0,0};
    d.passiveOverrideScriptB=victim[rank-1];d.passiveOverrideScriptPctB=uint8_t(4*rank);d.passiveOverrideScriptMaskB={533643,366867,0};
    d.spellFamily=5;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientMarkedForDeathTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Marked for Death: EFFECT0 OVERRIDE_CLASS_SCRIPTS 7602..7598 read by Unit::SpellDamageBonusDone and
    // MeleeDamageBonusDone (+1..5 % to the spells of its class mask at a victim holding a hunter's Hunter's Mark,
    // MOD_STALKED family 9 flags[0] 0x400), EFFECT1 ADD_PCT_MODIFIER SPELLMOD_CRIT_DAMAGE_BONUS +2..10 %.
    constexpr uint32_t ids[]={53241,53243,53244,53245,53246},scripts[]={7602,7601,7600,7599,7598};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=4||d.talentId!=2134||!rank||rank>5||d.id!=ids[rank-1])return false;
    bool ok=false;
    switch(rank) {
        case 1:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,208u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{81,1u},{86,1u},{87,1u},{95,112u},{96,108u},{110,7602u},{111,15u},{122,399361u},{123,276955136u},{124,1u},{125,133120u},{126,8388609u},{127,1u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}});break;
        case 2:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,208u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,1u},{81,3u},{86,1u},{87,1u},{95,112u},{96,108u},{110,7601u},{111,15u},{122,399361u},{123,276955136u},{124,1u},{125,133120u},{126,8388609u},{127,1u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}});break;
        case 3:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,208u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,2u},{81,5u},{86,1u},{87,1u},{95,112u},{96,108u},{110,7600u},{111,15u},{122,399361u},{123,276955136u},{124,1u},{125,133120u},{126,8388609u},{127,1u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}});break;
        case 4:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,208u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,3u},{81,7u},{86,1u},{87,1u},{95,112u},{96,108u},{110,7599u},{111,15u},{122,399361u},{123,276955136u},{124,1u},{125,133120u},{126,8388609u},{127,1u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}});break;
        case 5:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,208u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,4u},{81,9u},{86,1u},{87,1u},{95,112u},{96,108u},{110,7598u},{111,15u},{122,399361u},{123,276955136u},{124,1u},{125,133120u},{126,8388609u},{127,1u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}});break;
    }
    if(!ok||!warriorProgressionSelfTables(t))return false;
    d.passiveOverrideScript=scripts[rank-1];d.passiveOverrideScriptPct=uint8_t(rank);d.passiveOverrideScriptMask={399361,276955136,1};
    d.passiveCastModifiers={};
    auto& crit=d.passiveCastModifiers[0];crit.operation=15;crit.percentage=true;crit.active=true;crit.amount=int32_t(2*rank);crit.mask={133120,8388609,1};
    d.spellFamily=9;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientDirtyDeedsTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Dirty Deeds: EFFECT0 ADD_FLAT_MODIFIER SPELLMOD_COST -10/-20 energy to Cheap Shot and Garrote;
    // EFFECT1/EFFECT2 OVERRIDE_CLASS_SCRIPTS 6427/6428 and 6580/6579 read by Unit::SpellPctDamageModsDone
    // (+10/20 % = -EFFECT0 amount at a victim in AURA_STATE_HEALTHLESS_35); MeleeDamageBonusDone reads only
    // 6427/6428, so the EFFECT2 mask counts for the non-physical spells alone. Rank 2's TargetAuraState 13
    // is never checked for a passive talent aura.
    constexpr uint32_t ids[]={14082,14083},a[]={6427,6428},b[]={6580,6579};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=8||d.talentId!=265||!rank||rank>2||d.id!=ids[rank-1])return false;
    bool ok=false;
    switch(rank) {
        case 1:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{80,4294967285u},{86,1u},{87,1u},{88,1u},{95,107u},{96,112u},{97,112u},{110,14u},{111,6427u},{112,6580u},{122,1280u},{125,646054430u},{126,271u},{128,1048832u},{208,8u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}});break;
        case 2:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{21,13u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{80,4294967275u},{86,1u},{87,1u},{88,1u},{95,107u},{96,112u},{97,112u},{110,14u},{111,6428u},{112,6579u},{122,1280u},{125,646054430u},{126,271u},{128,1048832u},{208,8u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}});break;
    }
    if(!ok||!warriorProgressionSelfTables(t))return false;
    d.passiveOverrideScript=a[rank-1];d.passiveOverrideScriptPct=uint8_t(10*rank);d.passiveOverrideScriptMask={646054430,271,0};
    d.passiveOverrideScriptB=b[rank-1];d.passiveOverrideScriptPctB=uint8_t(10*rank);d.passiveOverrideScriptMaskB={1048832,0,0};
    d.passiveCastModifiers={};
    auto& cost=d.passiveCastModifiers[0];cost.operation=14;cost.percentage=false;cost.active=true;cost.amount=-int32_t(10*rank);cost.mask={1280,0,0};
    d.targetAuraState=0;d.spellFamily=8;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientTestOfFaithTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Test of Faith: EFFECT0 OVERRIDE_CLASS_SCRIPTS 21/6935/6918 read by Unit::SpellPctHealingModsDone
    // (+4/8/12 % to the heals of its class mask at a target below 50 % health, HealthBelowPct); EFFECT1 is a
    // DUMMY no script of the reference reads.
    constexpr uint32_t ids[]={47558,47559,47560},scripts[]={21,6935,6918};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=16||d.talentId!=1903||!rank||rank>3||d.id!=ids[rank-1])return false;
    bool ok=false;
    switch(rank) {
        case 1:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,448u},{7,67108864u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,3u},{74,1u},{75,1u},{80,3u},{81,1u},{86,1u},{87,1u},{95,112u},{110,21u},{122,419700288u},{123,134283300u},{124,4100u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}});break;
        case 2:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,448u},{7,67108864u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,3u},{74,1u},{75,1u},{80,7u},{81,3u},{86,1u},{87,1u},{95,112u},{110,6935u},{122,419700288u},{123,134283300u},{124,4100u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}});break;
        case 3:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,448u},{7,67108864u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,3u},{74,1u},{75,1u},{80,11u},{81,5u},{86,1u},{87,1u},{95,112u},{110,6918u},{122,419700288u},{123,134283300u},{124,4100u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}});break;
    }
    if(!ok||!warriorProgressionSelfTables(t))return false;
    d.passiveOverrideScript=scripts[rank-1];d.passiveOverrideScriptPct=uint8_t(4*rank);d.passiveOverrideScriptMask={419700288,134283300,4100};
    d.spellFamily=6;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedBerserkerStanceTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Berserker Stance (Stances = Berserker, form 19): EFFECT0 MOD_TOTAL_STAT_PERCENTAGE Strength
    // +4..20 %, EFFECT1 ADD_FLAT_MODIFIER SPELLMOD_EFFECT3 -2..-10 on Berserker Stance Passive (7381, family 4
    // flags[1] 0x800): its MOD_THREAT -20 becomes -22..-30. Both hold only in Berserker Stance.
    constexpr uint32_t ids[]={29759,29760,29761,29762,29763};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1||d.talentId!=1658||!rank||rank>5||d.id!=ids[rank-1])return false;
    bool ok=false;
    switch(rank) {
        case 1:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,448u},{12,262144u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,3u},{81,4294967293u},{86,1u},{87,1u},{95,137u},{96,107u},{111,23u},{126,2048u},{208,4u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}});break;
        case 2:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,448u},{12,262144u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,7u},{81,4294967291u},{86,1u},{87,1u},{95,137u},{96,107u},{111,23u},{126,2048u},{208,4u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}});break;
        case 3:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,448u},{12,262144u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,11u},{81,4294967289u},{86,1u},{87,1u},{95,137u},{96,107u},{111,23u},{126,2048u},{208,4u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}});break;
        case 4:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,448u},{12,262144u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,15u},{81,4294967287u},{86,1u},{87,1u},{95,137u},{96,107u},{111,23u},{126,2048u},{208,4u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}});break;
        case 5:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,448u},{12,262144u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,19u},{81,4294967285u},{86,1u},{87,1u},{95,137u},{96,107u},{111,23u},{126,2048u},{208,4u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}});break;
    }
    if(!ok||!warriorProgressionSelfTables(t))return false;
    d.passiveTotalStatPct={};d.passiveTotalStatPct[0]=uint8_t(4*rank);
    d.passiveFormThreatFlat=int8_t(-2*int32_t(rank));d.passiveRequiredForms=uint32_t(1)<<18;
    d.passiveCastModifiers={};d.spellFamily=4;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientStrengthOfArmsTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Strength of Arms: two MOD_TOTAL_STAT_PERCENTAGE (Strength, Stamina +2/4 %) and MOD_EXPERTISE +2/4;
    // the class masks the client data carries on these effects are never read by those auras.
    constexpr uint32_t ids[]={46865,46866};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1||d.talentId!=1862||!rank||rank>2||d.id!=ids[rank-1])return false;
    bool ok=false;
    switch(rank) {
        case 1:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,1u},{81,1u},{82,1u},{86,1u},{87,1u},{95,137u},{96,137u},{97,240u},{111,2u},{122,1073741825u},{125,8208u},{126,8u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}});break;
        case 2:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,3u},{81,3u},{82,3u},{86,1u},{87,1u},{95,137u},{96,137u},{97,240u},{111,2u},{122,1073741825u},{125,8208u},{126,8u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}});break;
    }
    if(!ok||!warriorProgressionSelfTables(t))return false;
    d.passiveTotalStatPct={};d.passiveTotalStatPct[0]=uint8_t(2*rank);d.passiveTotalStatPct[2]=uint8_t(2*rank);
    d.passiveExpertise=uint8_t(2*rank);d.passiveCastModifiers={};
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientEndlessWinterTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Endless Winter: EFFECT0 MOD_TOTAL_STAT_PERCENTAGE Strength +2/4 % (its class mask and rank 2's
    // trigger column are not read by that aura), EFFECT1 ADD_FLAT_MODIFIER SPELLMOD_COST -100/-200 (10/20 runic
    // power) on Mind Freeze (family 15 flags[0] 0x400).
    constexpr uint32_t ids[]={49137,49657};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=1971||!rank||rank>2||d.id!=ids[rank-1])return false;
    bool ok=false;
    switch(rank) {
        case 1:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,1u},{81,4294967195u},{86,1u},{87,1u},{88,1u},{95,137u},{96,107u},{111,14u},{122,4u},{125,1024u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}});break;
        case 2:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,3u},{81,4294967095u},{86,1u},{87,1u},{88,1u},{95,137u},{96,107u},{111,14u},{116,55095u},{122,4u},{125,1024u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}});break;
    }
    if(!ok||!warriorProgressionSelfTables(t))return false;
    d.passiveTotalStatPct={};d.passiveTotalStatPct[0]=uint8_t(2*rank);
    d.passiveCastModifiers={};
    auto& cost=d.passiveCastModifiers[0];cost.operation=14;cost.percentage=false;cost.active=true;cost.amount=-int32_t(100*rank);cost.mask={1024,0,0};
    d.spellFamily=15;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientSurvivalOfTheFittestTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Survival of the Fittest: EFFECT0 MOD_TOTAL_STAT_PERCENTAGE all stats +2/4/6 %, EFFECT1
    // MOD_ATTACKER_SPELL_AND_WEAPON_CRIT_CHANCE -2/4/6; EFFECT2 DUMMY read by HandleAuraModShapeshift (icon 961):
    // in Bear / Dire Bear Form 62069 is cast with EFFECT2's CalcValue 11/22/33 as its MOD_BASE_RESISTANCE_PCT on armor.
    constexpr uint32_t ids[]={33853,33855,33856};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1024||d.talentId!=1794||!rank||rank>3||d.id!=ids[rank-1])return false;
    bool ok=false;
    switch(rank) {
        case 1:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,3u},{74,1u},{75,1u},{76,1u},{80,1u},{81,4294967293u},{82,10u},{86,1u},{87,1u},{88,1u},{95,137u},{96,187u},{110,4294967295u},{125,33554432u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u}});break;
        case 2:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,3u},{74,1u},{75,1u},{76,1u},{80,3u},{81,4294967291u},{82,21u},{86,1u},{87,1u},{88,1u},{95,137u},{96,187u},{110,4294967295u},{125,33554432u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u}});break;
        case 3:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,3u},{74,1u},{75,1u},{76,1u},{80,5u},{81,4294967289u},{82,32u},{86,1u},{87,1u},{88,1u},{95,137u},{96,187u},{110,4294967295u},{125,33554432u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u}});break;
    }
    if(!ok||!warriorProgressionSelfTables(t))return false;
    d.passiveTotalStatPct.fill(uint8_t(2*rank));d.passiveCritTakenReductionPct=uint8_t(2*rank);
    d.passiveBearItemArmorPct=uint8_t(rank==1?11:rank==2?22:33);d.passiveCastModifiers={};
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientGiftOfTheEarthmotherTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Gift of the Earthmother: EFFECT0 MOD_CASTING_SPEED_NOT_STACK +2..10 % (its class mask is not read by that
    // aura), EFFECT1 ADD_FLAT_MODIFIER SPELLMOD_GLOBAL_COOLDOWN -30..-150 ms on Lifebloom (family 7 flags[1] 0x10).
    constexpr uint32_t ids[]={51179,51180,51181,51182,51183};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1024||d.talentId!=1916||!rank||rank>5||d.id!=ids[rank-1])return false;
    bool ok=false;
    switch(rank) {
        case 1:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,448u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,1u},{81,4294967265u},{86,1u},{87,1u},{95,65u},{96,107u},{110,21u},{111,21u},{122,16u},{123,67108880u},{126,16u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}});break;
        case 2:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,448u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,3u},{81,4294967235u},{86,1u},{87,1u},{95,65u},{96,107u},{110,21u},{111,21u},{122,16u},{123,67108880u},{126,16u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}});break;
        case 3:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,448u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,5u},{81,4294967205u},{86,1u},{87,1u},{95,65u},{96,107u},{110,21u},{111,21u},{122,16u},{123,67108880u},{126,16u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}});break;
        case 4:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,448u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,7u},{81,4294967175u},{86,1u},{87,1u},{95,65u},{96,107u},{110,21u},{111,21u},{122,16u},{123,67108880u},{126,16u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}});break;
        case 5:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,448u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,9u},{81,4294967145u},{86,1u},{87,1u},{95,65u},{96,107u},{110,21u},{111,21u},{122,16u},{123,67108880u},{126,16u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}});break;
    }
    if(!ok||!warriorProgressionSelfTables(t))return false;
    d.passiveCastSpeedPct=uint8_t(2*rank);
    d.passiveCastModifiers={};
    auto& gcd=d.passiveCastModifiers[0];gcd.operation=21;gcd.percentage=false;gcd.active=true;gcd.amount=-int32_t(30*rank);gcd.mask={0,16,0};
    d.spellFamily=7;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedVampiricEmbraceTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Vampiric Embrace: ADD_PCT_MODIFIER SPELLMOD_ALL_EFFECTS +33/67 % on Vampiric Embrace (family 6
    // flags[0] 0x4); spell_pri_vampiric_embrace heals by the aura amount it raises (15 -> 19 / 25 %).
    constexpr uint32_t ids[]={27839,27840};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=16||d.talentId!=1638||!rank||rank>2||d.id!=ids[rank-1])return false;
    bool ok=false;
    switch(rank) {
        case 1:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,448u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,32u},{86,1u},{95,108u},{110,8u},{122,4u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}});break;
        case 2:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,448u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,66u},{86,1u},{95,108u},{110,8u},{122,4u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}});break;
    }
    if(!ok||!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    auto& mod=d.passiveCastModifiers[0];mod.operation=8;mod.percentage=true;mod.active=true;mod.amount=rank==1?33:67;mod.mask={4,0,0};
    d.spellFamily=6;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientShadowEmbraceTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Shadow Embrace: spell_proc -32385 (family 5, Shadow Bolt 0x1 / Haunt flags[1] 0x40000, HIT) 100 % ->
    // 32386/32388..32391 (MOD_DAMAGE_FROM_CASTER +1..5 % on the warlock's periodic shadow spells, 3 stacks, 12 s)
    // cast triggered at the target.
    constexpr uint32_t ids[]={32385,32387,32392,32393,32394},children[]={32386,32388,32389,32390,32391};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=256||d.talentId!=1763||!rank||rank>5||d.id!=ids[rank-1])return false;
    bool ok=false;
    switch(rank) {
        case 1:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{34,65536u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{116,32386u},{122,2u},{125,1026u},{126,17u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}});break;
        case 2:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{34,65536u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{116,32388u},{122,2u},{125,1026u},{126,17u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}});break;
        case 3:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{34,65536u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{116,32389u},{122,2u},{125,1026u},{126,17u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}});break;
        case 4:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{34,65536u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{116,32390u},{122,2u},{125,1026u},{126,17u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}});break;
        case 5:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{34,65536u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{116,32391u},{122,2u},{125,1026u},{126,17u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}});break;
    }
    if(!ok||!warriorProgressionSelfTables(t))return false;
    if(Tables::lookup(t.spellIndex,children[rank-1])<0)return false;
    LocalProcDefinition proc;proc.effect=LocalProcEffect::CastAtEnemy;proc.spellId=children[rank-1];proc.amount=1;proc.schoolMask=1;
    proc.flags=65536;proc.chance=100;proc.spellTypeMask=0;
    proc.triggerSpellFamily=5;proc.triggerSpellFamilyFlags={1,262144,0};
    d.proc=proc;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedLifeTapTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Life Tap: a DUMMY (warlock icon 208) spell_warl_life_tap reads with
    // GetDummyAuraEffect(SPELLFAMILY_WARLOCK, 208, 0): AddPct(mana, 10/20).
    constexpr uint32_t ids[]={18182,18183};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=256||d.talentId!=1007||!rank||rank>2||d.id!=ids[rank-1])return false;
    bool ok=false;
    switch(rank) {
        case 1:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,9u},{86,1u},{95,4u},{122,262144u},{208,5u},{216,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u},{133,208u}});break;
        case 2:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,19u},{86,1u},{95,4u},{122,262144u},{208,5u},{216,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u},{133,208u}});break;
    }
    if(!ok||!warriorProgressionSelfTables(t))return false;
    d.passiveLifeTapManaPct=uint8_t(10*rank);d.passiveCastModifiers={};
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientGlacierRotTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Glacier Rot: a DUMMY (death knight icon 196) Unit::SpellPctDamageModsDone / MeleeDamageBonusDone read
    // for Icy Touch (flags[0] 0x2), Howling Blast and Frost Strike (flags[1] 0x6): +7/13/20 % at a victim holding
    // a disease of the caster (GetDiseasesByCaster > 0).
    constexpr uint32_t ids[]={49471,49790,49791},pct[]={7,13,20};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=2030||!rank||rank>3||d.id!=ids[rank-1])return false;
    bool ok=false;
    switch(rank) {
        case 1:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,6u},{81,5u},{86,1u},{95,4u},{110,7244u},{122,1026u},{123,4103u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{230,1065353216u},{231,1065353216u},{133,196u}});break;
        case 2:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,12u},{86,1u},{95,4u},{110,7244u},{122,1026u},{123,7u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{230,1065353216u},{231,1065353216u},{133,196u}});break;
        case 3:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,19u},{86,1u},{95,4u},{110,7244u},{122,1026u},{123,7u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{230,1065353216u},{231,1065353216u},{133,196u}});break;
    }
    if(!ok||!warriorProgressionSelfTables(t))return false;
    d.passiveGlacierRotPct=uint8_t(pct[rank-1]);d.passiveCastModifiers={};d.spellFamily=15;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedIcyTouchTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Icy Touch: EFFECT0 DUMMY (death knight icon 2721) Unit::SpellPctDamageModsDone reads for
    // Icy Touch (flags[0] 0x2): +5/10/15 %; EFFECT1/2 ADD_FLAT_MODIFIER SPELLMOD_EFFECT2/EFFECT3 -2/-4/-6 on
    // Frost Fever (flags[1] 0x4000000): its MOD_MELEE_HASTE / MOD_RANGED_HASTE -14 becomes -16/-18/-20.
    constexpr uint32_t ids[]={49175,50031,51456};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=2031||!rank||rank>3||d.id!=ids[rank-1])return false;
    bool ok=false;
    switch(rank) {
        case 1:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,50u},{38,55u},{39,55u},{41,5u},{46,3u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,4u},{81,4294967293u},{82,4294967293u},{86,1u},{87,1u},{88,1u},{95,4u},{96,107u},{97,107u},{111,12u},{112,23u},{122,2u},{126,67108864u},{129,67108864u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,16u},{226,642u},{133,2721u}});break;
        case 2:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{38,55u},{39,55u},{41,5u},{46,3u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,9u},{81,4294967291u},{82,4294967291u},{86,1u},{87,1u},{88,1u},{95,4u},{96,107u},{97,107u},{111,12u},{112,23u},{122,2u},{126,67108864u},{129,67108864u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,16u},{226,799u},{133,2721u}});break;
        case 3:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{38,55u},{39,55u},{41,5u},{46,3u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,14u},{81,4294967289u},{82,4294967289u},{86,1u},{87,1u},{88,1u},{95,4u},{96,107u},{97,107u},{111,12u},{112,23u},{122,2u},{126,67108864u},{129,67108864u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,16u},{226,881u},{133,2721u}});break;
    }
    if(!ok||!warriorProgressionSelfTables(t))return false;
    d.passiveIcyTouchPct=uint8_t(5*rank);
    d.passiveCastModifiers={};
    for(unsigned k=0;k<2;++k){auto& mod=d.passiveCastModifiers[k];mod.operation=k?23:12;mod.percentage=false;mod.active=true;mod.anyDirection=true;
        mod.amount=-int32_t(2*rank);mod.mask={0,67108864,0};}
    d.spellFamily=15;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientTormentTheWeakTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Torment the Weak: a DUMMY (generic icon 3263) Unit::SpellPctDamageModsDone reads for the mage spells of
    // flags[0] 0x20600021 / flags[1] 0x9000: +4/8/12 % at a victim holding an aura with MECHANIC_SNARE or
    // MECHANIC_SLOW_ATTACK.
    constexpr uint32_t ids[]={29447,55339,55340};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=128||d.talentId!=2222||!rank||rank>3||d.id!=ids[rank-1])return false;
    bool ok=false;
    switch(rank) {
        case 1:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,3u},{81,4294967295u},{86,1u},{95,4u},{110,11u},{122,2359296u},{125,268435456u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,64u},{133,3263u}});break;
        case 2:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,7u},{81,4294967295u},{86,1u},{95,4u},{110,11u},{122,2359296u},{125,268435456u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,64u},{133,3263u}});break;
        case 3:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,11u},{81,4294967295u},{86,1u},{95,4u},{110,11u},{122,2359296u},{125,268435456u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,64u},{133,3263u}});break;
    }
    if(!ok||!warriorProgressionSelfTables(t))return false;
    d.passiveTormentTheWeakPct=uint8_t(4*rank);d.passiveCastModifiers={};
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientRendAndTearTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Rend and Tear: EFFECT0 DUMMY (druid icon 2859) Spell::EffectWeaponDmg reads for Shred / Maul (flags[0]
    // 0x8800): AddPct(totalDamagePercentMod, 4..20) at a victim in AURA_STATE_BLEEDING; EFFECT1 DUMMY
    // Unit::SpellDoneCritChance reads for Ferocious Bite (flags[0] 0x800000, icon 1680): +5..25 crit there.
    constexpr uint32_t ids[]={48432,48433,48434,51268,51269};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1024||d.talentId!=1918||!rank||rank>5||d.id!=ids[rank-1])return false;
    bool ok=false;
    switch(rank) {
        case 1:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,448u},{7,67108864u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,3u},{81,4u},{86,1u},{87,1u},{95,4u},{96,4u},{110,7u},{122,34816u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u},{133,2859u}});break;
        case 2:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,448u},{7,67108864u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,7u},{81,9u},{86,1u},{87,1u},{95,4u},{96,4u},{110,7u},{122,34816u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u},{133,2859u}});break;
        case 3:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,448u},{7,67108864u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,11u},{81,14u},{86,1u},{87,1u},{95,4u},{96,4u},{110,7u},{122,34816u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u},{133,2859u}});break;
        case 4:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,448u},{7,67108864u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,15u},{81,19u},{86,1u},{87,1u},{95,4u},{96,4u},{110,7u},{122,34816u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u},{133,2859u}});break;
        case 5:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,448u},{7,67108864u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,19u},{81,24u},{86,1u},{87,1u},{95,4u},{96,4u},{110,7u},{122,34816u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u},{133,2859u}});break;
    }
    if(!ok||!warriorProgressionSelfTables(t))return false;
    d.passiveRendAndTearPct=uint8_t(4*rank);d.passiveRendAndTearCrit=uint8_t(5*rank);d.passiveCastModifiers={};d.spellFamily=7;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedSinisterStrikeTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Sinister Strike: ADD_FLAT_MODIFIER SPELLMOD_COST -3/-5 energy on Sinister Strike (family 8
    // flags[0] 0x2); its EffectItemType column (2) is the legacy copy of that mask and is not read.
    constexpr uint32_t ids[]={13732,13863};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=8||d.talentId!=201||!rank||rank>2||d.id!=ids[rank-1])return false;
    bool ok=false;
    switch(rank) {
        case 1:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{40,21u},{41,3u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967292u},{86,1u},{95,107u},{107,2u},{110,14u},{122,2u},{208,8u},{216,1065353216u},{225,1u},{229,1065353216u}});break;
        case 2:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{40,21u},{41,3u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967290u},{86,1u},{95,107u},{107,2u},{110,14u},{122,2u},{208,8u},{216,1065353216u},{225,1u},{229,1065353216u}});break;
    }
    if(!ok||!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    auto& cost=d.passiveCastModifiers[0];cost.operation=14;cost.percentage=false;cost.active=true;cost.amount=rank==1?-3:-5;cost.mask={2,0,0};
    d.spellFamily=8;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedMindBlastTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Mind Blast: EFFECT0 ADD_FLAT_MODIFIER SPELLMOD_COOLDOWN -0.5..-2.5 s on Mind Blast (flags[0]
    // 0x2000); EFFECT1 DUMMY (priest icon 95) read by Spell::EffectSchoolDMG: in Shadowform Mind Blast casts Mind
    // Trauma (48301) at the target with its CalcValue 20..100 % chance.
    constexpr uint32_t ids[]={15273,15312,15313,15314,15316};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=16||d.talentId!=481||!rank||rank>5||d.id!=ids[rank-1])return false;
    bool ok=false;
    switch(rank) {
        case 1:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,448u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,3u},{74,1u},{75,1u},{80,4294966795u},{81,19u},{86,1u},{87,1u},{95,107u},{110,11u},{122,8192u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u},{133,95u}});break;
        case 2:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,448u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,3u},{74,1u},{75,1u},{80,4294966295u},{81,39u},{86,1u},{87,1u},{95,107u},{110,11u},{122,8192u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u},{133,95u}});break;
        case 3:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,448u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,3u},{74,1u},{75,1u},{80,4294965795u},{81,59u},{86,1u},{87,1u},{95,107u},{110,11u},{122,8192u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u},{133,95u}});break;
        case 4:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,448u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,3u},{74,1u},{75,1u},{80,4294965295u},{81,79u},{86,1u},{87,1u},{95,107u},{110,11u},{122,8192u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u},{133,95u}});break;
        case 5:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,448u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,3u},{74,1u},{75,1u},{80,4294964795u},{81,99u},{86,1u},{87,1u},{95,107u},{110,11u},{122,8192u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u},{133,95u}});break;
    }
    if(!ok||!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    auto& cd=d.passiveCastModifiers[0];cd.operation=11;cd.percentage=false;cd.active=true;cd.amount=-int32_t(500*rank);cd.mask={8192,0,0};
    d.passiveMindTraumaChance=uint8_t(20*rank);d.spellFamily=6;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedRuneTapTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Rune Tap: ADD_PCT_MODIFIER SPELLMOD_DAMAGE +33/66/100 % (Rune Tap's HEAL_PCT through
    // SpellHealingBonusDone) and ADD_FLAT_MODIFIER SPELLMOD_COOLDOWN -10/-20/-30 s on Rune Tap (flags[0] 0x8000000).
    constexpr uint32_t ids[]={48985,49488,49489},pct[]={33,66,100};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=1942||!rank||rank>3||d.id!=ids[rank-1])return false;
    bool ok=false;
    switch(rank) {
        case 1:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{6,33554432u},{28,1u},{35,101u},{37,16u},{38,6u},{39,6u},{41,5u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,32u},{81,4294957295u},{86,1u},{95,108u},{96,107u},{111,11u},{122,134217728u},{125,134217728u},{131,1225u},{208,15u},{209,262144u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,32u},{226,582u}});break;
        case 2:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{6,33554432u},{28,1u},{35,101u},{37,16u},{38,6u},{39,6u},{41,5u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,65u},{81,4294947295u},{86,1u},{95,108u},{96,107u},{111,11u},{122,134217728u},{125,134217728u},{131,1225u},{208,15u},{209,262144u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,32u},{226,661u}});break;
        case 3:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{6,33554432u},{28,1u},{35,101u},{37,16u},{38,6u},{39,6u},{41,5u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,99u},{81,4294937295u},{86,1u},{95,108u},{96,107u},{111,11u},{122,134217728u},{125,134217728u},{131,1225u},{208,15u},{209,262144u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,32u},{226,662u}});break;
    }
    if(!ok||!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    auto& heal=d.passiveCastModifiers[0];heal.operation=0;heal.percentage=true;heal.active=true;heal.amount=int32_t(pct[rank-1]);heal.mask={134217728,0,0};
    auto& cd=d.passiveCastModifiers[1];cd.operation=11;cd.percentage=false;cd.active=true;cd.amount=-int32_t(10000*rank);cd.mask={134217728,0,0};
    d.spellFamily=15;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientOutbreakTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Outbreak: two ADD_PCT_MODIFIER SPELLMOD_DAMAGE - Plague Strike (flags[0] 0x1) +10/20/30 %, Scourge Strike
    // (flags[1] 0x8000000) +7/13/20 %; its level, rune-power and difficulty columns are not read by the modifiers.
    constexpr uint32_t ids[]={49013,55236,55237},plague[]={10,20,30},scourge[]={7,13,20};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=2008||!rank||rank>3||d.id!=ids[rank-1])return false;
    bool ok=false;
    switch(rank) {
        case 1:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{38,55u},{39,55u},{41,5u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,9u},{81,6u},{86,1u},{87,1u},{95,108u},{96,108u},{122,1u},{126,134217728u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{226,584u}});break;
        case 2:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{38,55u},{39,55u},{41,5u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,19u},{81,12u},{86,1u},{87,1u},{95,108u},{96,108u},{122,1u},{126,134217728u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{226,1166u}});break;
        case 3:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{38,55u},{39,55u},{41,5u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,29u},{81,19u},{86,1u},{87,1u},{95,108u},{96,108u},{122,1u},{126,134217728u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{226,1167u}});break;
    }
    if(!ok||!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    auto& a=d.passiveCastModifiers[0];a.operation=0;a.percentage=true;a.active=true;a.amount=int32_t(plague[rank-1]);a.mask={1,0,0};
    auto& b=d.passiveCastModifiers[1];b.operation=0;b.percentage=true;b.active=true;b.amount=int32_t(scourge[rank-1]);b.mask={0,134217728,0};
    d.spellFamily=15;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientSerratedBladesTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Serrated Blades: EFFECT0 ADD_PCT_MODIFIER SPELLMOD_DOT +10/20/30 % on Rupture (flags[0] 0x100000);
    // EFFECT1 MOD_ARMOR_PENETRATION_PCT 3/6/9 with EquippedItemClass -1 and misc 1 (physical): CalcArmorReducedDamage
    // counts it for every physical hit, no weapon asked.
    constexpr uint32_t ids[]={14171,14172,14173};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=8||d.talentId!=1123||!rank||rank>3||d.id!=ids[rank-1])return false;
    bool ok=false;
    switch(rank) {
        case 1:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,9u},{81,2u},{86,1u},{87,1u},{95,108u},{96,280u},{110,22u},{111,1u},{122,1048576u},{208,8u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}});break;
        case 2:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,19u},{81,5u},{86,1u},{87,1u},{95,108u},{96,280u},{110,22u},{111,1u},{122,1048576u},{208,8u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}});break;
        case 3:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,29u},{81,8u},{86,1u},{87,1u},{95,108u},{96,280u},{110,22u},{111,1u},{122,1048576u},{208,8u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}});break;
    }
    if(!ok||!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    auto& dot=d.passiveCastModifiers[0];dot.operation=22;dot.percentage=true;dot.active=true;dot.amount=int32_t(10*rank);dot.mask={1048576,0,0};
    d.passiveArmorPenetrationPct=uint8_t(3*rank);d.requiredItemClass=-1;d.requiredItemSubclasses=0;d.requiredInventoryTypes=0;
    d.spellFamily=8;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedImmolateTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Immolate: EFFECT0 ADD_PCT_MODIFIER SPELLMOD_DAMAGE and EFFECT1 SPELLMOD_DOT +10/20/30 % on
    // Immolate (flags[0] 0x4); rank 3 also ABILITY_PERIODIC_CRIT (286) on Conflagrate (flags[1] 0x800000).
    constexpr uint32_t ids[]={17815,17833,17834};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=256||d.talentId!=961||!rank||rank>3||d.id!=ids[rank-1])return false;
    bool ok=false;
    switch(rank) {
        case 1:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,9u},{81,9u},{86,1u},{87,1u},{95,108u},{96,108u},{111,22u},{122,4u},{125,4u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}});break;
        case 2:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,19u},{81,19u},{86,1u},{87,1u},{95,108u},{96,108u},{111,22u},{122,4u},{125,4u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}});break;
        case 3:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,29u},{81,29u},{86,1u},{87,1u},{88,1u},{95,108u},{96,108u},{97,286u},{111,22u},{122,4u},{125,4u},{129,8388608u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}});break;
    }
    if(!ok||!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    auto& dmg=d.passiveCastModifiers[0];dmg.operation=0;dmg.percentage=true;dmg.active=true;dmg.amount=int32_t(10*rank);dmg.mask={4,0,0};
    auto& dot=d.passiveCastModifiers[1];dot.operation=22;dot.percentage=true;dot.active=true;dot.amount=int32_t(10*rank);dot.mask={4,0,0};
    d.periodicCritFamily=0;d.periodicCritMask={};
    if(rank==3){d.periodicCritFamily=5;d.periodicCritMask={0,0x800000,0};}
    d.spellFamily=5;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedDevouringPlagueTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Devouring Plague: EFFECT0 ADD_PCT_MODIFIER SPELLMOD_DOT +5/10/15 % on Devouring Plague
    // (flags[0] 0x02000000); EFFECT1 DUMMY 10/20/30 (icon 3790), read by Aura::HandleAuraSpecificMods.
    constexpr uint32_t ids[]={63625,63626,63627};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=16||d.talentId!=2267||!rank||rank>3||d.id!=ids[rank-1])return false;
    bool ok=false;
    switch(rank) {
        case 1:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,448u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,4u},{81,9u},{86,1u},{87,1u},{95,108u},{96,4u},{110,22u},{111,27u},{122,33554432u},{125,33554432u},{133,3790u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}});break;
        case 2:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,448u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,9u},{81,19u},{86,1u},{87,1u},{95,108u},{96,4u},{110,22u},{111,27u},{122,33554432u},{125,33554432u},{133,3790u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}});break;
        case 3:ok=warriorProgressionSourceMatches(t,row,d.id,{{4,448u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,14u},{81,29u},{86,1u},{87,1u},{95,108u},{96,4u},{110,22u},{111,27u},{122,33554432u},{125,33554432u},{133,3790u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}});break;
    }
    if(!ok||!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    auto& dot=d.passiveCastModifiers[0];dot.operation=22;dot.percentage=true;dot.active=true;dot.amount=int32_t(5*rank);dot.mask={0x02000000,0,0};
    d.passiveImprovedDevouringPlaguePct=uint8_t(10*rank);
    d.spellFamily=6;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientRestorativeTotemsTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Restorative Totems: EFFECT0 ADD_PCT_MODIFIER SPELLMOD_ALL_EFFECTS +7/12/20 % on Mana Spring
    // (flags[0] 0x4000); EFFECT1 DUMMY 15/30/45 (icon 338), read by spell_sha_healing_stream_totem.
    constexpr uint32_t ids[]={16187,16205,16206};
    constexpr uint32_t mana[]={6,11,19},stream[]={14,29,44};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=64||d.talentId!=588||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,mana[rank-1]},{81,stream[rank-1]},{86,1u},{87,1u},{95,108u},{96,4u},{110,8u},{111,8u},{122,16384u},{125,16384u},{133,338u},{208,11u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    auto& all=d.passiveCastModifiers[0];all.operation=8;all.percentage=true;all.active=true;all.amount=int32_t(mana[rank-1]+1);all.mask={0x4000,0,0};
    d.passiveRestorativeTotemsPct=uint8_t(stream[rank-1]+1);
    d.spellFamily=11;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientCelestialFocusTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Celestial Focus: EFFECT0 ADD_PCT_MODIFIER SPELLMOD_NOT_LOSE_CASTING_TIME 23/46/70 % on the druid spells of
    // flags[0] 0x400004 / flags[1] 0x20000 (Wrath, Hurricane); EFFECT1 MOD_CASTING_SPEED_NOT_STACK +1/2/3 %. Its
    // ProcFlags/ProcChance name no proc-capable effect (neither aura has a proc handler), so nothing fires.
    constexpr uint32_t ids[]={16850,16923,16924};
    constexpr uint32_t pushback[]={22,45,69},chance[]={5,10,15};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1024||d.talentId!=784||!rank||rank>3||d.id!=ids[rank-1])return false;
    bool ok=false;
    if(rank==1)ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{7,524288u},{28,1u},{34,87376u},{35,5u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,22u},{86,1u},{87,1u},{95,108u},{96,65u},{110,9u},{111,9u},{122,4194308u},{123,131072u},{125,1u},{133,1485u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}});
    else ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{7,524288u},{28,1u},{34,87376u},{35,chance[rank-1]},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,pushback[rank-1]},{81,rank-1},{86,1u},{87,1u},{95,108u},{96,65u},{110,9u},{111,9u},{122,4194308u},{123,131072u},{125,1u},{133,1485u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}});
    if(!ok||!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passivePushbackPct=uint8_t(pushback[rank-1]+1);d.pushbackSpellMask={4194308,131072,0};
    d.passiveCastSpeedPct=uint8_t(rank);
    d.spellFamily=7;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedStingsRank2Talent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Stings rank 2 (19465): EFFECT0 ADD_PCT_MODIFIER SPELLMOD_DOT +20 % on Serpent Sting / Wyvern
    // Sting's DoT (flags[0] 0x4000, flags[1] 0x100); EFFECT1 SPELLMOD_ALL_EFFECTS +20 % on Viper Sting (flags[1]
    // 0x80). Its EFFECT2 (RESIST_DISPEL_CHANCE) names TARGET_DEST_DB (17) unlike ranks 1 and 3: the learn cast's
    // DoSpellHitOnUnit builds the caster's aura mask from the effects that target it, so that modifier never applies.
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=4||d.talentId!=1348||rank!=2||d.id!=19465)return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,19u},{81,19u},{82,19u},{86,1u},{87,1u},{88,17u},{95,108u},{96,108u},{97,107u},{110,22u},{111,8u},{112,28u},{122,16384u},{123,256u},{126,128u},{128,16384u},{129,256u},{133,536u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    auto& dot=d.passiveCastModifiers[0];dot.operation=22;dot.percentage=true;dot.active=true;dot.amount=20;dot.mask={16384,256,0};
    auto& all=d.passiveCastModifiers[1];all.operation=8;all.percentage=true;all.active=true;all.amount=20;all.mask={0,128,0};
    d.spellFamily=9;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedPoisonsTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Poisons: EFFECT0 ADD_FLAT_MODIFIER SPELLMOD_CHANCE_OF_SUCCESS +4..20 on Deadly Poison
    // (flags[0] 0x10000); EFFECT1 ADD_PCT_MODIFIER SPELLMOD_PROC_PER_MINUTE +10..50 % on Instant Poison (0x2000).
    // Player::CastItemCombatSpell applies both to the poison enchant's spell.
    constexpr uint32_t ids[]={14113,14114,14115,14116,14117};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=8||d.talentId!=268||!rank||rank>5||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,4*rank-1},{81,10*rank-1},{86,1u},{87,1u},{95,107u},{96,108u},{110,18u},{111,26u},{122,65536u},{125,8192u},{133,247u},{208,8u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passivePoisonChance=uint8_t(4*rank);d.passivePoisonPpmPct=uint8_t(10*rank);
    d.spellFamily=8;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientShadowAffinityTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Shadow Affinity: EFFECT0 ADD_PCT_MODIFIER SPELLMOD_THREAT -8/-16/-25 % on the priest's shadow spells;
    // EFFECT1 DUMMY 5/10/15 (icon 178), read by Aura::HandleAuraSpecificMods only when Shadow Word: Pain or
    // Vampiric Touch is removed by an enemy spell (64103 returns that percentage of the base mana). No creature
    // here dispels a character's debuff, so that arm has no caller; the threat modifier is the whole effect.
    constexpr uint32_t ids[]={15318,15272,15320};
    constexpr uint32_t threat[]={4294967287u,4294967279u,4294967270u};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=16||d.talentId!=466||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,448u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,threat[rank-1]},{81,5*rank-1},{86,1u},{87,1u},{95,108u},{96,4u},{110,2u},{111,23u},{122,109814020u},{123,787530u},{124,8256u},{125,32768u},{126,1024u},{133,178u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    auto& mod=d.passiveCastModifiers[0];mod.operation=2;mod.percentage=true;mod.active=true;mod.amount=int32_t(threat[rank-1])+1;mod.mask={109814020,787530,8256};
    d.spellFamily=6;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedDrainSoulTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Drain Soul: EFFECT0 DUMMY 100 (no reader); EFFECT1 ADD_PCT_MODIFIER SPELLMOD_THREAT -10/-20 %
    // on the Affliction spells; EFFECT2 DUMMY effect 7/15, read by spell_warl_drain_soul HandleProc as the
    // percentage of maximum mana 18371 restores when Drain Soul's target dies.
    constexpr uint32_t ids[]={18213,18372};
    constexpr uint32_t threat[]={4294967285u,4294967275u},mana[]={6,14};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=256||d.talentId!=1101||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,3u},{74,1u},{75,1u},{76,1u},{80,99u},{81,threat[rank-1]},{82,mana[rank-1]},{86,1u},{87,1u},{88,1u},{95,4u},{96,108u},{110,18u},{111,2u},{122,16384u},{125,2152252442u},{126,266011u},{127,256u},{133,113u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    auto& mod=d.passiveCastModifiers[0];mod.operation=2;mod.percentage=true;mod.active=true;mod.amount=int32_t(threat[rank-1])+1;mod.mask={2152252442u,266011,256};
    d.passiveDrainSoulManaPct=uint8_t(mana[rank-1]+1);
    d.spellFamily=5;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientBramblesTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Brambles: EFFECT0 DUMMY 25/50/75 (SpellDamageBonusDone's Thorns arm); EFFECT1 ADD_PCT_MODIFIER
    // SPELLMOD_DOT +25/50/75 % on Entangling Roots (flags[0] 0x200); EFFECT2 ADD_FLAT_MODIFIER
    // SPELLMOD_CHANCE_OF_SUCCESS +5/10/15 on Barkskin (flags[1] 0x40000), its Dazed proc's chance. The Treants'
    // own Brambles aura (50419, spell_dru_brambles_treant) follows Force of Nature, not modelled here.
    constexpr uint32_t ids[]={16836,16839,16840};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1024||d.talentId!=782||!rank||rank>3||d.id!=ids[rank-1])return false;
    bool ok=false;
    const uint32_t pct=25*rank-1,daze=5*rank-1;
    if(rank==2)ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,pct},{81,pct},{82,daze},{86,1u},{87,1u},{88,1u},{95,4u},{96,108u},{97,107u},{110,28u},{111,22u},{112,18u},{122,256u},{125,512u},{129,262144u},{133,53u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}});
    else ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,pct},{81,pct},{82,daze},{86,1u},{87,1u},{88,1u},{95,4u},{96,108u},{97,107u},{111,22u},{112,18u},{122,256u},{125,512u},{129,262144u},{133,53u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}});
    if(!ok||!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    auto& dot=d.passiveCastModifiers[0];dot.operation=22;dot.percentage=true;dot.active=true;dot.amount=int32_t(25*rank);dot.mask={512,0,0};
    d.passiveThornsPct=uint8_t(25*rank);d.passiveBarkskinDazeChance=uint8_t(5*rank);
    d.spellFamily=7;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientHeartOfTheWildTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Heart of the Wild: EFFECT0 MOD_TOTAL_STAT_PERCENTAGE intellect +4..20 % (icon 240); EFFECT1/2 DUMMY 2..10,
    // the value HandleAuraModShapeshift casts as 24899 (Bear/Dire Bear: stamina) or 24900 (Cat: attack power)
    // - half the intellect amount, server-side rows absent from the client data.
    constexpr uint32_t ids[]={17003,17004,17005,17006,24894};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1024||d.talentId!=808||!rank||rank>5||d.id!=ids[rank-1])return false;
    bool ok=false;
    if(rank==4)ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,3u},{74,1u},{75,1u},{76,1u},{80,15u},{81,7u},{82,7u},{86,1u},{95,137u},{110,3u},{133,240u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}});
    else ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,3u},{74,1u},{75,1u},{76,1u},{80,4*rank-1},{81,2*rank-1},{82,2*rank-1},{86,1u},{87,1u},{95,137u},{110,3u},{133,240u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}});
    if(!ok||!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};d.passiveTotalStatPct={};
    d.passiveTotalStatPct[3]=uint8_t(4*rank);d.passiveWildFormPct=uint8_t(2*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientFeralInstinctTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Feral Instinct: EFFECT0 MOD_STEALTH_LEVEL +5/10/15 (STEALTH_GENERAL, Prowl's detection); EFFECT1
    // ADD_PCT_MODIFIER SPELLMOD_DAMAGE +10/20/30 % on Swipe (Bear) and Swipe (Cat) (flags[1] 0x100000, flags[2] 0x400).
    constexpr uint32_t ids[]={16947,16948,16949};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1024||d.talentId!=799||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{12,145u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,5*rank-1},{81,10*rank-1},{86,1u},{87,1u},{95,154u},{96,108u},{126,1048576u},{127,1024u},{133,103u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    auto& dmg=d.passiveCastModifiers[0];dmg.operation=0;dmg.percentage=true;dmg.active=true;dmg.amount=int32_t(10*rank);dmg.mask={0,1048576,1024};
    d.passiveStealthLevel=uint8_t(5*rank);
    d.spellFamily=7;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientMurderTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Murder: MOD_DAMAGE_PERCENT_DONE +2/4 % on MiscValue 255 (every school). Its EffectSpellClassMask names
    // the Humanoid/Giant/Beast/Dragonkin intent, but the reference's DONE_PCT predicates read only the school
    // mask and the equipped-item requirement (none here), so the bonus applies to every target.
    constexpr uint32_t ids[]={14158,14159};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=8||d.talentId!=274||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,2*rank-1},{86,1u},{95,79u},{110,255u},{122,4065152u},{133,134u},{208,8u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passivePhysicalDamagePct=uint8_t(2*rank);d.requiredItemClass=-1;d.requiredItemSubclasses=0;d.requiredInventoryTypes=0;
    d.passiveSchoolDonePct=uint8_t(2*rank);d.passiveSchoolDoneMask=126;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientEndlessRageTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Endless Rage: MOD_RAGE_FROM_DAMAGE_DEALT +25 %, Unit::RewardRage's attacker AddPct.
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1||d.talentId!=1661||rank!=1||d.id!=29623)return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{41,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,24u},{86,1u},{95,213u},{133,1962u},{208,4u},{209,1048576u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveRageFromDamagePct=25;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientAngerManagementTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Anger Management: MOD_POWER_REGEN of rage (MiscValue 1) 17 tenths per 5 s, read by Player::Regenerate
    // in and out of combat (one rage point every ~3 s).
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1||d.talentId!=137||rank!=1||d.id!=12296)return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,262352u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,16u},{86,1u},{95,85u},{110,1u},{133,238u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveRagePer5Tenths=17;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientMaledictionTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Malediction: EFFECT0 ADD_FLAT_MODIFIER SPELLMOD_CRITICAL_CHANCE +3/6/9 on Corruption (flags[0] 0x2) and
    // Unstable Affliction (flags[1] 0x100); EFFECT1 MOD_DAMAGE_PERCENT_DONE +1/2/3 % on the magic schools (126).
    constexpr uint32_t ids[]={32477,32483,32484};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=256||d.talentId!=1667||!rank||rank>3||d.id!=ids[rank-1])return false;
    bool ok=false;
    if(rank==1)ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,2u},{86,1u},{87,1u},{95,107u},{96,79u},{110,7u},{111,126u},{122,2u},{123,256u},{133,542u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}});
    else ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,3*rank-1},{81,rank-1},{86,1u},{87,1u},{95,107u},{96,79u},{110,7u},{111,126u},{122,2u},{123,256u},{133,542u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}});
    if(!ok||!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    auto& crit=d.passiveCastModifiers[0];crit.operation=7;crit.percentage=false;crit.active=true;crit.amount=int32_t(3*rank);crit.mask={2,256,0};
    d.passiveSchoolDonePct=uint8_t(rank);d.passiveSchoolDoneMask=126;
    d.spellFamily=5;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientFocusedPowerTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Focused Power: EFFECT0 ADD_FLAT_MODIFIER SPELLMOD_CASTING_TIME -500/-1000 ms on Mass Dispel (flags[1]
    // 0x80); EFFECT1 MOD_DAMAGE_PERCENT_DONE +2/4 % on the magic schools; EFFECT2 MOD_HEALING_DONE_PERCENT +2/4 %.
    constexpr uint32_t ids[]={33186,33190};
    constexpr uint32_t castTime[]={4294966795u,4294966295u};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=16||d.talentId!=1771||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,castTime[rank-1]},{81,2*rank-1},{82,2*rank-1},{86,1u},{87,1u},{88,1u},{95,107u},{96,79u},{97,136u},{110,10u},{111,126u},{112,127u},{123,128u},{125,8320u},{126,128u},{129,128u},{133,2210u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    auto& cast=d.passiveCastModifiers[0];cast.operation=10;cast.percentage=false;cast.active=true;cast.amount=-int32_t(500*rank);cast.mask={0,128,0};
    d.passiveSchoolDonePct=uint8_t(2*rank);d.passiveSchoolDoneMask=126;
    d.passiveHealingDonePct=uint8_t(2*rank);
    d.spellFamily=6;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientPyromaniacTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Pyromaniac: EFFECT0 MOD_SPELL_CRIT_CHANCE_SCHOOL +1/2/3 on MiscValue 127 (Player::UpdateSpellCritChance
    // reads the school mask only, so every school); EFFECT1 MOD_MANA_REGEN_INTERRUPT 17/33/50 %.
    constexpr uint32_t ids[]={34293,34295,34296};
    constexpr uint32_t regen[]={16,32,49};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=128||d.talentId!=1733||!rank||rank>3||d.id!=ids[rank-1])return false;
    bool ok=false;
    if(rank==1)ok=warriorProgressionSourceMatches(t,row,d.id,{{4,262352u},{7,524288u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{81,16u},{86,1u},{87,1u},{95,71u},{96,134u},{110,127u},{111,4u},{122,12582935u},{128,262144u},{133,2128u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,4u}});
    else ok=warriorProgressionSourceMatches(t,row,d.id,{{4,262352u},{7,524288u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,rank-1},{81,regen[rank-1]},{86,1u},{87,1u},{95,71u},{96,134u},{110,127u},{111,4u},{122,12582935u},{128,262144u},{133,2128u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,4u}});
    if(!ok||!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveSchoolCritPct=uint8_t(rank);d.passiveSchoolCritMask=127;
    d.passiveManaRegenInterruptPct=uint8_t(regen[rank-1]+1);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientStoicismTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Stoicism: EFFECT0 MECHANIC_DURATION_MOD of stun (12) -10/-20/-30 % (its class mask is not read by that
    // aura); EFFECT1 ADD_FLAT_MODIFIER SPELLMOD_RESIST_DISPEL_CHANCE +10/20/30 on the paladin's spells.
    constexpr uint32_t ids[]={31844,31845,53519};
    constexpr uint32_t stun[]={4294967285u,4294967275u,4294967265u};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=2||d.talentId!=1748||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,stun[rank-1]},{81,10*rank-1},{86,1u},{87,1u},{95,232u},{96,107u},{110,12u},{111,28u},{122,67240008u},{125,994124691u},{126,2269654336u},{127,2u},{133,2213u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    auto& dispel=d.passiveCastModifiers[0];dispel.operation=28;dispel.percentage=false;dispel.active=true;dispel.amount=int32_t(10*rank);dispel.mask={994124691u,2269654336u,2u};
    d.passiveMechanicDuration={};d.passiveMechanicDuration[0]={uint8_t(12),int8_t(-10*int32_t(rank))};
    d.spellFamily=10;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientPrimalPrecisionTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Primal Precision: EFFECT0 MOD_EXPERTISE +5/10; EFFECT1 ADD_PCT_MODIFIER SPELLMOD_SPELL_COST_REFUND_ON_FAIL
    // -40/-80 % on Ferocious Bite, Maim, Rip and Savage Roar (Spell::TakePower applies it to the avoided finisher).
    constexpr uint32_t ids[]={48409,48410};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1024||d.talentId!=1914||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{76,1u},{80,5*rank-1},{81,uint32_t(-40*int32_t(rank)-1)},{82,4294967295u},{86,1u},{87,1u},{95,240u},{96,108u},{111,30u},{122,4096u},{125,8388608u},{126,268435584u},{129,1024u},{133,2858u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveExpertise=uint8_t(5*rank);
    d.passiveCostRefundPct=uint8_t(40*rank);d.costRefundMask={8388608u,268435584u,0u};
    d.spellFamily=7;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientPredatoryInstinctsTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Predatory Instincts: Stances = Cat Form; EFFECT0 MOD_CRIT_DAMAGE_BONUS (physical) +3/7/10 %,
    // EFFECT1 MOD_AOE_DAMAGE_AVOIDANCE (all schools) -10/20/30 %.
    constexpr uint32_t ids[]={33859,33866,33867};
    constexpr uint32_t crit[]={2u,6u,9u};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1024||d.talentId!=1795||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{12,1u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,crit[rank-1]},{81,uint32_t(-10*int32_t(rank)-1)},{86,1u},{87,1u},{95,163u},{96,229u},{110,1u},{111,127u},{125,33554432u},{133,2252u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveCritDamagePct=uint8_t(crit[rank-1]+1);d.passiveCritDamageMask=1;
    d.passiveAoeAvoidancePct=int8_t(-10*int32_t(rank));
    d.passiveRequiredForms=1;
    d.spellFamily=7;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientProtectorOfThePackTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Protector of the Pack: Stances = Bear and Dire Bear Form; EFFECT0 MOD_ATTACK_POWER_PCT +2/4/6 %,
    // EFFECT1 MOD_DAMAGE_PERCENT_TAKEN (all schools) -4/8/12 %.
    constexpr uint32_t ids[]={57873,57876,57877};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1024||d.talentId!=2241||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{12,144u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,2*rank-1},{81,uint32_t(-4*int32_t(rank)-1)},{86,1u},{87,1u},{95,166u},{96,87u},{110,23u},{111,127u},{124,2u},{133,957u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveAttackPowerPct=uint8_t(2*rank);
    d.passiveSchoolTakenPct=int8_t(-4*int32_t(rank));d.passiveSchoolTakenMask=127;
    d.passiveRequiredForms=144;
    d.spellFamily=7;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientSerpentsSwiftnessTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Serpent's Swiftness: EFFECT0 MOD_RANGED_HASTE +4/8/12/16/20 %; EFFECT1 ADD_PCT_MODIFIER
    // SPELLMOD_ALL_EFFECTS on the pet's passive (the pet melee haste) - no hunter pet here, so inert.
    constexpr uint32_t ids[]={34466,34467,34468,34469,34470};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=4||d.talentId!=1802||!rank||rank>5||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,4*rank-1},{81,4*rank-1},{86,1u},{87,1u},{95,140u},{96,107u},{111,8u},{122,67108864u},{126,16u},{133,2225u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveRangedHastePct=uint8_t(4*rank);
    d.spellFamily=9;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientRavenousDeadTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Ravenous Dead: EFFECT0 MOD_TOTAL_STAT_PERCENTAGE of strength +1/2/3 %; EFFECT1 (a DUMMY aura on
    // rank 1, a DUMMY effect on ranks 2-3) is the ghoul's share of the owner's strength, +20/40/60 % - no
    // ghoul here, so inert. The three rows differ in more than the amounts and are pinned one by one.
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=1934||!rank||rank>3)return false;
    bool ok=false;
    if(rank==1&&d.id==48965)ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{76,1u},{81,19u},{82,4294967295u},{86,1u},{87,1u},{88,1u},{95,137u},{96,4u},{122,67108864u},{126,16u},{128,4096u},{133,3010u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}});
    else if(rank==2&&d.id==49571)ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,3u},{74,1u},{75,1u},{80,1u},{81,39u},{86,1u},{87,1u},{88,1u},{95,137u},{122,67108864u},{126,16u},{128,4096u},{133,3010u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}});
    else if(rank==3&&d.id==49572)ok=warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,3u},{74,1u},{75,1u},{76,1u},{80,2u},{81,59u},{82,4294967295u},{86,1u},{87,1u},{88,1u},{95,137u},{122,67108864u},{126,16u},{128,4096u},{133,3010u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}});
    if(!ok||!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveTotalStatPct={};d.passiveTotalStatPct[0]=uint8_t(rank);
    d.spellFamily=15;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientTwistedFaithTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Twisted Faith: EFFECT0 MOD_SPELL_DAMAGE_OF_STAT_PERCENT (spirit) and EFFECT2
    // MOD_SPELL_HEALING_OF_STAT_PERCENT (spirit) +4/8/12/16/20 %; EFFECT1 OVERRIDE_CLASS_SCRIPTS 7377 +2/4/6/8/10 %
    // on Mind Blast at a victim holding the caster's Shadow Word: Pain (Unit::SpellDamageBonusDone).
    // Rank 1 alone carries EFFECT2's MiscValueB (4); the stat is the effect's MiscValue there.
    constexpr uint32_t ids[]={47573,47577,47578,51166,51167};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=16||d.talentId!=1907||!rank||rank>5||d.id!=ids[rank-1])return false;
    const bool ok=rank==1?warriorProgressionSourceMatches(t,row,d.id,{{4,192u},{28,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,4*rank-1},{81,2*rank-1},{82,4*rank-1},{86,1u},{87,1u},{88,1u},{95,174u},{96,112u},{97,175u},{110,126u},{111,7377u},{112,4u},{113,4u},{115,4u},{122,1026u},{123,1u},{125,8192u},{133,2848u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}):
        warriorProgressionSourceMatches(t,row,d.id,{{4,192u},{28,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,4*rank-1},{81,2*rank-1},{82,4*rank-1},{86,1u},{87,1u},{88,1u},{95,174u},{96,112u},{97,175u},{110,126u},{111,7377u},{112,4u},{113,4u},{122,1026u},{123,1u},{125,8192u},{133,2848u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}});
    if(!ok)return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveSpellPowerStatPct=uint8_t(4*rank);d.passiveSpellPowerStatMask=126;d.passiveSpellPowerStat=4;
    d.passiveHealingStatPct=uint8_t(4*rank);d.passiveHealingStat=4;
    d.passiveOverrideScript=7377;d.passiveOverrideScriptPct=uint8_t(2*rank);d.passiveOverrideScriptMask={8192u,0u,0u};
    d.spellFamily=6;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedTreeOfLifeTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Tree of Life: Stances = Tree of Life (form 2); EFFECT0 MOD_BASE_RESISTANCE_PCT of armor
    // +67/133/200 % (the items' armor), EFFECT1 MOD_SPELL_HEALING_OF_STAT_PERCENT of spirit +5/10/15 %.
    constexpr uint32_t ids[]={48535,48536,48537};
    constexpr uint32_t armor[]={66u,132u,199u};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1024||d.talentId!=1930||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{12,2u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,armor[rank-1]},{81,5*rank-1},{86,1u},{87,1u},{95,142u},{96,175u},{110,1u},{111,4u},{123,1088u},{126,134217728u},{133,2861u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveEquipmentArmorPct=uint8_t(armor[rank-1]+1);
    d.passiveHealingStatPct=uint8_t(5*rank);d.passiveHealingStat=4;
    d.passiveRequiredForms=2;
    d.spellFamily=7;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedSprintTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Sprint: ADD_TARGET_TRIGGER on Sprint (rogue flags[0] 0x40), 50/100 % to cast 30918 at the
    // target hit (the rogue), whose spell_gen_remove_impairing_auras runs RemoveMovementImpairingAuras(true).
    constexpr uint32_t ids[]={13743,13875};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=8||d.talentId!=222||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,50*rank-1},{86,1u},{95,109u},{116,30918u},{122,64u},{133,516u},{208,8u},{216,1065353216u},{225,1u},{229,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveSprintPurgeChance=uint8_t(50*rank);
    d.spellFamily=8;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientInitiativeTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Initiative: ADD_TARGET_TRIGGER on Garrote, Ambush and Cheap Shot (rogue flags[0] 0x700), 33/66/100 % to
    // cast 13977 (ADD_COMBO_POINTS 1) at the unit hit.
    constexpr uint32_t ids[]={13976,13979,13980};
    constexpr uint32_t chance[]={32u,65u,99u};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=8||d.talentId!=245||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,chance[rank-1]},{86,1u},{95,109u},{116,13977u},{122,1792u},{133,233u},{208,8u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveInitiativeChance=uint8_t(chance[rank-1]+1);
    d.spellFamily=8;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientMasterShapeshifterTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Master Shapeshifter: a generic DUMMY (icon 2851) of 2/4 that AuraEffect::HandleShapeshiftBoosts reads:
    // Bear / Dire Bear 48418 (physical damage done), Cat 48420 (crit), Moonkin 48421 (arcane and nature damage
    // done), Tree of Life 48422 (healing done), each with the dummy's amount.
    constexpr uint32_t ids[]={48411,48412};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1024||d.talentId!=1915||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,536871360u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,2*rank-1},{86,1u},{95,4u},{133,2851u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,8u},{229,1065353216u},{230,1065353216u},{231,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveMasterShapeshifterPct=uint8_t(2*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedShadowformTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Shadowform: Stances = Shadowform (form 28). EFFECT0 DUMMY 50/100 %: spell_pri_improved_shadowform
    // procs on casting Fade (spell_proc family 6, flags[0] 0x4000) and runs RemoveMovementImpairingAuras(true);
    // EFFECT1 REDUCE_PUSHBACK 35/70 % (Spell::Delayed reads GetTotalAuraModifier, its school misc unread).
    // The two rows differ in Attributes.
    constexpr uint32_t ids[]={47569,47570};
    constexpr uint32_t attributes[]={65984u,448u};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=16||d.talentId!=1906||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,attributes[rank-1]},{12,134217728u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,50*rank-1},{81,35*rank-1},{86,1u},{87,1u},{95,4u},{96,149u},{110,8u},{111,32u},{122,4u},{133,217u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveFadePurgeChance=uint8_t(50*rank);d.passiveAuraPushbackPct=uint8_t(35*rank);
    d.passiveRequiredForms=134217728u;
    d.spellFamily=6;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientEnlightenedJudgementsTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Enlightened Judgements: EFFECT0 ADD_FLAT_MODIFIER SPELLMOD_RANGE +15/30 yd on the Judgements (paladin
    // flags[0] 0x800000); EFFECT1 MOD_HIT_CHANCE and EFFECT2 MOD_SPELL_HIT_CHANCE +2/4 % (no item requirement).
    constexpr uint32_t ids[]={53556,53557};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=2||d.talentId!=2191||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,5u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,15*rank-1},{81,2*rank-1},{82,2*rank-1},{86,1u},{87,1u},{88,1u},{95,107u},{96,54u},{97,55u},{110,5u},{122,8388608u},{133,3020u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    auto& range=d.passiveCastModifiers[0];range.operation=5;range.percentage=false;range.active=true;range.amount=int32_t(15*rank);range.mask={8388608u,0u,0u};
    d.passiveWeaponHitPct=uint8_t(2*rank);d.requiredItemClass=-1;d.passiveSpellHitPct=uint8_t(2*rank);
    d.spellFamily=10;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientEmpoweredRenewTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Empowered Renew: EFFECT0 ADD_PCT_MODIFIER SPELLMOD_BONUS_MULTIPLIER +5/10/15 % on Renew (priest
    // flags[0] 0x40); EFFECT1 DUMMY (icon 3021) 5/10/15 %: spell_pri_renew casts 63544 at Renew's target for that
    // share of all its ticks (after SpellHealingBonusTaken). Rank 3's EFFECT1 class mask word differs.
    constexpr uint32_t ids[]={63534,63542,63543};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=16||d.talentId!=1902||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,5*rank-1},{81,5*rank-1},{86,1u},{87,1u},{95,108u},{96,4u},{110,24u},{111,7997u},{122,64u},{125,rank==3?64u:1u},{133,3021u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    auto& bonus=d.passiveCastModifiers[0];bonus.operation=24;bonus.percentage=true;bonus.active=true;bonus.amount=int32_t(5*rank);bonus.mask={64u,0u,0u};
    d.passiveEmpoweredRenewPct=uint8_t(5*rank);
    d.spellFamily=6;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedInsectSwarmTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Insect Swarm: a druid DUMMY (icon 1771) of 1/2/3 that Spell::EffectSchoolDMG reads for Wrath
    // (+% at a victim with Insect Swarm) and Unit::SpellCriticalDamage... for Starfire (+% crit at a victim with Moonfire).
    constexpr uint32_t ids[]={57849,57850,57851};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1024||d.talentId!=2239||!rank||rank>3||d.id!=ids[rank-1])return false;
    const bool ok=rank==1?warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{86,1u},{87,1u},{95,4u},{96,4u},{110,22u},{122,6291666u},{123,67108880u},{133,1771u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}):
        warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,rank-1},{81,rank-1},{86,1u},{87,1u},{95,4u},{96,4u},{110,22u},{122,6291666u},{123,67108880u},{133,1771u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}});
    if(!ok||!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveImprovedInsectSwarmPct=uint8_t(rank);
    d.spellFamily=7;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientLavaFlowsTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Lava Flows: EFFECT1 ADD_PCT_MODIFIER SPELLMOD_CRIT_DAMAGE_BONUS +6/12/24 % on Lava Burst (shaman
    // flags[1] 0x1000). EFFECT0 DUMMY (icon 3087) is read only by spell_sha_flame_shock's AfterDispel (the haste of
    // 64694+ when the shaman's Flame Shock is dispelled); nothing here dispels a character's periodic damage, so
    // it has no caller (as Shadow Affinity's dispel return).
    constexpr uint32_t ids[]={51480,51481,51482};
    constexpr uint32_t effect0[]={9u,19u,29u};
    constexpr uint32_t crit[]={5u,11u,23u};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=64||d.talentId!=2051||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{76,1u},{80,effect0[rank-1]},{81,crit[rank-1]},{82,4294967295u},{86,1u},{87,1u},{95,4u},{96,108u},{110,5u},{111,15u},{122,268435456u},{126,4096u},{128,8388608u},{133,3087u},{208,11u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{230,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    auto& critBonus=d.passiveCastModifiers[0];critBonus.operation=15;critBonus.percentage=true;critBonus.active=true;critBonus.amount=int32_t(crit[rank-1]+1);critBonus.mask={0u,4096u,0u};
    d.spellFamily=11;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedMoonkinFormTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Moonkin Form: Stances = Moonkin Form (form 31). EFFECT1 MOD_SPELL_DAMAGE_OF_STAT_PERCENT of
    // spirit (MiscValueB 4) +10/20/30 % on the magic schools. EFFECT0's DUMMY (icon 2855) has no reader in the
    // reference (no script, no core case), so it stays inert.
    constexpr uint32_t ids[]={48384,48395,48396};
    constexpr uint32_t effect0[]={32u,65u,99u};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1024||d.talentId!=1912||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,448u},{12,1073741824u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{76,1u},{80,effect0[rank-1]},{81,10*rank-1},{82,4294967295u},{86,1u},{87,1u},{95,4u},{96,174u},{110,18u},{111,126u},{114,4u},{123,8192u},{125,1024u},{129,8192u},{133,2855u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveSpellPowerStatPct=uint8_t(10*rank);d.passiveSpellPowerStatMask=126;d.passiveSpellPowerStat=4;
    d.passiveRequiredForms=1u<<30;
    d.spellFamily=7;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientFrigidDreadplateTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Frigid Dreadplate: MOD_ATTACKER_MELEE_HIT_CHANCE -1/2/3 (Unit::GetUnitMissChance of a non-ranged attack).
    // Ranks 2-3 carry procFlags 40 at 100 % and MiscValue 1 on that aura; the aura has no proc handler, so the
    // proc does nothing.
    constexpr uint32_t ids[]={49186,51108,51109};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=1990||!rank||rank>3||d.id!=ids[rank-1])return false;
    const bool ok=rank==1?warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967294u},{86,1u},{95,184u},{133,2738u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,16u}}):
        warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{34,40u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,uint32_t(-int32_t(rank)-1)},{86,1u},{95,184u},{110,1u},{133,2738u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,16u}});
    if(!ok||!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveAttackerMeleeMissPct=uint8_t(rank);
    d.spellFamily=15;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientArcticWindsTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Arctic Winds: MOD_ATTACKER_MELEE_HIT_CHANCE and MOD_ATTACKER_RANGED_HIT_CHANCE -1..-5
    // (Unit::GetUnitMissChance), MOD_DAMAGE_PERCENT_DONE of frost +1..+5 (SpellDamagePctDone, no class mask).
    constexpr uint32_t ids[]={31674,31675,31676,31677,31678};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=128||d.talentId!=1738||!rank||rank>5||d.id!=ids[rank-1])return false;
    const uint32_t hit=uint32_t(-int32_t(rank)-1);
    const bool ok=rank==1?warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,hit},{81,hit},{86,1u},{87,1u},{88,1u},{95,184u},{96,185u},{97,79u},{112,16u},{122,512u},{123,1u},{125,576u},{133,2131u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}):
        warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,hit},{81,hit},{82,rank-1},{86,1u},{87,1u},{88,1u},{95,184u},{96,185u},{97,79u},{112,16u},{122,512u},{123,1u},{125,576u},{133,2131u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}});
    if(!ok||!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveAttackerMeleeMissPct=uint8_t(rank);d.passiveAttackerRangedMissPct=uint8_t(rank);
    d.passiveSchoolDonePct=uint8_t(rank);d.passiveSchoolDoneMask=16;
    d.spellFamily=3;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientDivinePurposeTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Divine Purpose: MOD_ATTACKER_SPELL_HIT_CHANCE (magic schools) and MOD_ATTACKER_RANGED_HIT_CHANCE -2/4;
    // EFFECT2 DUMMY 50/100 %: spell_pal_divine_purpose procs on Hand of Freedom (spell_proc family 10, flags[0] 0x10)
    // and removes the target's MECHANIC_STUN auras.
    constexpr uint32_t ids[]={31871,31872};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=2||d.talentId!=1757||!rank||rank>2||d.id!=ids[rank-1])return false;
    const uint32_t hit=uint32_t(-2*int32_t(rank)-1);
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,hit},{81,hit},{82,50*rank-1},{86,1u},{87,1u},{88,1u},{95,186u},{96,185u},{97,4u},{110,126u},{111,127u},{112,11u},{133,2170u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveAttackerSpellHitPct=uint8_t(2*rank);d.passiveAttackerSpellHitMask=126;d.passiveAttackerRangedMissPct=uint8_t(2*rank);
    d.passiveFreedomStunChance=uint8_t(50*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientDemonicResilienceTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Demonic Resilience: MOD_ATTACKER_MELEE_CRIT_CHANCE and MOD_ATTACKER_SPELL_CRIT_CHANCE (magic schools)
    // -1/2/3. EFFECT1 (ADD_PCT_MODIFIER SPELLMOD_ALL_EFFECTS on the summoned demon's passive, flags[1] 0x4000)
    // reduces the demon's damage taken; no demon here carries that passive, so it stays inert.
    constexpr uint32_t ids[]={30319,30320,30321};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=256||d.talentId!=1680||!rank||rank>3||d.id!=ids[rank-1])return false;
    const uint32_t crit=uint32_t(-int32_t(rank)-1);
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,crit},{81,uint32_t(-5*int32_t(rank)-1)},{82,crit},{86,1u},{87,1u},{88,1u},{95,187u},{96,107u},{97,179u},{111,8u},{112,126u},{122,67108864u},{126,16384u},{133,1980u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveMeleeCritTakenPct=uint8_t(rank);d.passiveSpellCritTakenPct=uint8_t(rank);
    d.spellFamily=5;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientPrimalTenacityTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Primal Tenacity: EFFECT0 MECHANIC_DURATION_MOD of fear (5) -10/20/30 %; EFFECT1 SCHOOL_ABSORB, whose
    // spell_dru_primal_tenacity absorbs 10/20/30 % of all damage taken while stunned in Cat Form.
    constexpr uint32_t ids[]={33851,33852,33957};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1024||d.talentId!=1793||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,uint32_t(-10*int32_t(rank)-1)},{81,10*rank-1},{86,1u},{87,1u},{95,232u},{96,69u},{110,5u},{111,127u},{125,33554432u},{128,3221225472u},{133,2253u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveMechanicDuration={};d.passiveMechanicDuration[0]={uint8_t(5),int8_t(-10*int32_t(rank))};
    d.passiveStunnedCatAbsorbPct=uint8_t(10*rank);
    d.spellFamily=7;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientNervesOfSteelTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Nerves of Steel: a SCHOOL_ABSORB whose spell_rog_nerves_of_steel absorbs 15/30 % of all damage taken
    // while the rogue is fleeing or stunned. (No family in the row; the talent tab is the rogue's.)
    constexpr uint32_t ids[]={31130,31131};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=8||d.talentId!=1707||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,262352u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,15*rank-1},{81,4294967295u},{86,1u},{95,69u},{110,127u},{133,2115u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveStunFearAbsorbPct=uint8_t(15*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientSpellDeflectionTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Spell Deflection: a magic SCHOOL_ABSORB whose spell_dk_spell_deflection absorbs 15/30/45 % of a direct
    // spell hit at a chance equal to the parry chance (none while casting or stunned, fleeing or confused).
    constexpr uint32_t ids[]={49145,49495,49497};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=2018||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?
        std::initializer_list<std::pair<uint32_t,uint32_t>>{{4,464u},{28,1u},{34,131072u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,14u},{86,1u},{95,69u},{110,126u},{133,3006u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:
        std::initializer_list<std::pair<uint32_t,uint32_t>>{{4,464u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,15*rank-1},{86,1u},{95,69u},{110,126u},{133,3006u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveSpellDeflectAbsorbPct=uint8_t(15*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientRelentlessStrikesTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Relentless Strikes: ADD_TARGET_TRIGGER on the finishers (rogue flags 0x3e0000 / 0x9) whose chance
    // (Spell::PrepareTriggersExecutedOnHit, CalculateSpellDamage: 0 + 4/8/12/16/20 per combo point) casts 14181
    // (ENERGIZE 25 energy) - only from the finisher's first effect hit (CanExecuteTriggersOnHit, icon 559).
    constexpr uint32_t ids[]={14179,58422,58423,58424,58425};
    constexpr uint32_t perCombo[]={1082130432u,1090519040u,1094713344u,1098907648u,1101004800u};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=8||d.talentId!=2244||!rank||rank>5||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{5,1048576u},{8,2u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,109u},{116,14181u},{119,perCombo[rank-1]},{122,4063232u},{123,9u},{133,559u},{208,8u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveRelentlessChancePerCombo=uint8_t(4*rank);
    d.spellFamily=8;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientArcaneShieldingTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Arcane Shielding: ADD_PCT_MODIFIER SPELLMOD_VALUE_MULTIPLIER -17/-33 on Mana Shield (mage flags[0]
    // 0x8000: SpellEffectInfo::CalcValueMultiplier, the mana per absorbed point in Unit::CalcAbsorbResist) and
    // SPELLMOD_EFFECT1 +25/50 on Mage Armor (0x10000000: its MOD_RESISTANCE).
    constexpr uint32_t ids[]={11252,12605};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=128||d.talentId!=83||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,262352u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,rank==1?4294967278u:4294967262u},{81,25*rank-1},{86,1u},{87,1u},{95,108u},{96,108u},{110,27u},{111,3u},{122,32768u},{125,268435456u},{133,209u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    auto& mana=d.passiveCastModifiers[0];mana.operation=27;mana.percentage=true;mana.active=true;mana.amount=rank==1?-17:-33;mana.mask={0x8000u,0,0};
    auto& armor=d.passiveCastModifiers[1];armor.operation=3;armor.percentage=true;armor.active=true;armor.amount=int32_t(25*rank);armor.mask={0x10000000u,0,0};
    d.spellFamily=3;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientPreyOnTheWeakTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Prey on the Weak: a 2 s PERIODIC_DUMMY whose spell_rog_prey_on_the_weak holds 58670
    // (MOD_CRIT_DAMAGE_BONUS 4/8/12/16/20 %, all schools) while the rogue's health percentage is above her victim's.
    constexpr uint32_t ids[]={51685,51686,51687,51688,51689};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=8||d.talentId!=2075||!rank||rank>5||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4*rank-1},{86,1u},{95,226u},{98,2000u},{110,127u},{122,4194304u},{125,4194304u},{133,2983u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passivePreyCritDamagePct=uint8_t(4*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientHeightenedSensesTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Heightened Senses: MOD_STEALTH_DETECT +3/6 (m_stealthDetect), MOD_ATTACKER_RANGED_HIT_CHANCE -2/-4
    // and MOD_ATTACKER_SPELL_HIT_CHANCE -2/-4 on the magic schools.
    constexpr uint32_t ids[]={30894,30895};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=8||d.talentId!=1701||!rank||rank>2||d.id!=ids[rank-1])return false;
    const uint32_t hit=uint32_t(-2*int32_t(rank)-1);
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,448u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,3*rank-1},{81,hit},{82,hit},{86,1u},{87,1u},{88,1u},{95,17u},{96,185u},{97,186u},{112,126u},{133,103u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t,21,-1))return false;
    d.passiveCastModifiers={};
    d.passiveStealthDetect=uint8_t(3*rank);
    d.passiveAttackerSpellHitPct=uint8_t(2*rank);d.passiveAttackerSpellHitMask=126;d.passiveAttackerRangedMissPct=uint8_t(2*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientBlessingOfTheEternalsTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Blessing of the Eternals: MOD_SPELL_CRIT_CHANCE +2/4 and a DUMMY of 40/80 that
    // spell_sha_earthliving_weapon::CheckProc adds to Earthliving's 20 % on a target below 35 % health
    // (AURA_STATE_HEALTHLESS_35_PERCENT).
    constexpr uint32_t ids[]={51554,51555};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=64||d.talentId!=2060||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{76,1u},{80,2*rank-1},{81,40*rank-1},{82,4294967295u},{86,1u},{87,1u},{95,57u},{96,4u},{110,127u},{111,12u},{122,32u},{126,1048576u},{133,3157u},{208,11u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveSpellCritPct=uint8_t(2*rank);
    d.passiveEarthlivingLowHealthChance=uint8_t(40*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedAspectOfTheMonkeyTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Aspect of the Monkey: ADD_FLAT_MODIFIER SPELLMOD_EFFECT1 +2/4/6 on Aspect of the Monkey
    // (hunter flags[0] 0x80000) and the Dragonhawk's dodge child 61848 (flags[2] 0x2000): their MOD_DODGE_PERCENT.
    constexpr uint32_t ids[]={19549,19550,19551};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=4||d.talentId!=1381||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,2*rank-1},{81,4294967295u},{86,1u},{87,1u},{95,107u},{110,3u},{122,524288u},{124,8192u},{127,4096u},{133,1549u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    auto& mod=d.passiveCastModifiers[0];mod.operation=3;mod.percentage=false;mod.active=true;mod.amount=int32_t(2*rank);mod.mask={0x80000u,0,0x2000u};
    d.spellFamily=9;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedReincarnationTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Reincarnation: on Reincarnation (shaman flags[0] 0x200) ADD_FLAT_MODIFIER SPELLMOD_COOLDOWN
    // -7/-15 min and SPELLMOD_ALL_EFFECTS +10/20 (21169's SELF_RESURRECT percentage, CalcValue).
    constexpr uint32_t ids[]={16184,16209};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=64||d.talentId!=589||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,rank==1?4294547295u:4294067295u},{81,10*rank-1},{86,1u},{87,1u},{95,107u},{96,107u},{110,11u},{111,8u},{122,512u},{125,512u},{133,24u},{208,11u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    auto& cd=d.passiveCastModifiers[0];cd.operation=11;cd.percentage=false;cd.active=true;cd.amount=rank==1?-420000:-900000;cd.mask={0x200u,0,0};
    auto& all=d.passiveCastModifiers[1];all.operation=8;all.percentage=false;all.active=true;all.amount=int32_t(10*rank);all.mask={0x200u,0,0};
    d.spellFamily=11;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientCutToTheChaseTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Cut to the Chase: a DUMMY whose spell_proc (family 8, flags 0x20000 / 0x8: Eviscerate and Envenom,
    // damage, hit phase) procs at 20-100 % and spell_rog_cut_to_the_chase sets the rogue's own Slice and Dice
    // (MOD_MELEE_HASTE, flags[0] 0x40000) to its SpellInfo maximum duration.
    constexpr uint32_t ids[]={51664,51665,51667,51668,51669};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=8||d.talentId!=2070||!rank||rank>5||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{34,16u},{35,20*rank},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,4u},{110,22u},{122,1048832u},{131,11819u},{133,2909u},{208,8u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveCutToTheChaseChance=uint8_t(20*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientQuickRecoveryTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Quick Recovery: MOD_HEALING_PCT +10/20 and a DUMMY whose spell_proc (family 8, flags 0x3a0000 / 0x9:
    // the finishers, a miss / dodge / parry hit mask) has spell_rog_quick_recovery ENERGIZE (31663) 40/80 % of
    // the failed finisher's ManaCost.
    constexpr uint32_t ids[]={31244,31245};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=8||d.talentId!=1762||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{7,524288u},{28,1u},{34,272u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,40*rank-1},{81,10*rank-1},{86,1u},{87,1u},{95,4u},{96,118u},{111,127u},{133,2116u},{208,8u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveHealingTakenPct=uint8_t(10*rank);
    d.passiveQuickRecoveryPct=uint8_t(40*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientThrillOfTheHuntTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Thrill of the Hunt: a DUMMY whose spell_proc (family 9, flags 0x60800 / 0x800001 / 0x201, damage, hit
    // phase, a CRITICAL hit) procs at 33/66/100 % and spell_hun_thrill_of_the_hunt ENERGIZEs 34720 with 40 % of the
    // shot's ManaCost + ManaCostPercentage of the create mana (Explosive Shot's periodic third is not admitted).
    constexpr uint32_t ids[]={34497,34498,34499};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=4||d.talentId!=1811||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,464u},{7,67108864u},{28,1u},{34,256u},{35,33u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,32u},{86,1u},{95,4u},{122,222u},{133,2236u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}}:
        rank==2?L{{4,464u},{7,67108864u},{28,1u},{34,256u},{35,66u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,65u},{86,1u},{95,4u},{122,222u},{133,2236u},{208,9u},{210,2155872256u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}}:
        L{{4,464u},{7,67108864u},{28,1u},{34,262400u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,99u},{86,1u},{95,4u},{122,222u},{133,2236u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveThrillOfTheHuntChance=uint8_t(rank==1?33:rank==2?66:100);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientDeadlyBrewTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Deadly Brew: a DUMMY whose spell_proc (family 8, flags[0] 0x1000a000: Instant, Mind-numbing and Wound
    // Poison, a landed triggered cast) procs at 50/100 % and spell_rog_deadly_brew casts Crippling Poison (3409)
    // triggered at the poisoned unit.
    constexpr uint32_t ids[]={51625,51626};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=8||d.talentId!=2065||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{7,67108864u},{28,1u},{34,rank==1?65536u:69904u},{35,50*rank},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,4u},{110,18u},{122,268558336u},{123,16u},{133,2963u},{208,8u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveDeadlyBrewChance=uint8_t(50*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientJudgementsOfTheWiseTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Judgements of the Wise: a DUMMY whose spell_proc (family 10, flags[0] 0x800000: a judgement's damage,
    // hit phase) procs at 33/66/100 % and spell_pal_judgements_of_the_wise casts 31930 (ENERGIZE 25 % of the create
    // mana, Spell::EffectEnergize) and Replenishment (57669) on the paladin.
    constexpr uint32_t ids[]={31876,31877,31878};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=2||d.talentId!=1758||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,464u},{7,67108864u},{28,1u},{34,272u},{35,33u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4u},{86,1u},{95,4u},{131,11906u},{133,3017u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}:
        L{{4,464u},{7,67108864u},{28,1u},{34,272u},{35,rank==2?66u:100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,rank==2?39u:59u},{86,1u},{95,4u},{133,3017u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveJudgementsOfTheWiseChance=uint8_t(rank==1?33:rank==2?66:100);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientSecondWindTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Second Wind: a DUMMY whose spell_warr_second_wind procs when another unit's stun or root lands on the
    // warrior and casts 29841 / 29842 at her (PERIODIC_ENERGIZE rage and OBS_MOD_HEALTH every 2 s for 10 s).
    constexpr uint32_t ids[]={29834,29838};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1||d.talentId!=1663||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{7,67108864u},{28,1u},{34,rank==1?174760u:699048u},{35,100u},{39,1u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,4u},{122,8208u},{123,8u},{133,1697u},{208,4u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t,21,-1))return false;
    d.passiveCastModifiers={};
    d.passiveSecondWindSpell=rank==1?29841u:29842u;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientCriticalHealArmorTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Inspiration (priest) and Ancestral Healing (shaman): PROC_TRIGGER_SPELL whose spell_proc (a critical
    // heal of the listed spells, hit phase) casts its child at the healed unit - 15 s of MOD_DAMAGE_PERCENT_TAKEN
    // physical -3/-7/-10 %.
    constexpr uint32_t priest[]={14892,15362,15363},priestChild[]={14893,15357,15359};
    constexpr uint32_t shaman[]={16176,16235,16240},shamanChild[]={16177,16236,16237};
    const uint32_t rank=d.talentRank;
    const bool isPriest=d.allowableClasses==16&&d.talentId==361,isShaman=d.allowableClasses==64&&d.talentId==581;
    if((!isPriest&&!isShaman)||!rank||rank>3||d.id!=(isPriest?priest:shaman)[rank-1])return false;
    const uint32_t child=(isPriest?priestChild:shamanChild)[rank-1];
    if(!warriorProgressionSourceMatches(t,row,d.id,isPriest?
        std::initializer_list<std::pair<uint32_t,uint32_t>>{{4,448u},{14,134217728u},{28,1u},{34,87376u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,21u},{95,42u},{116,child},{133,79u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}:
        std::initializer_list<std::pair<uint32_t,uint32_t>>{{4,464u},{28,1u},{34,87376u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,21u},{95,42u},{116,child},{133,200u},{208,11u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveCritHealChild=child;
    // spell_proc -14892: flags 0x10001e00 / 0x10004; -16176: 0x1c0 / 0 / 0x10.
    d.passiveCritHealMask=isPriest?std::array<uint32_t,3>{0x10001e00u,0x10004u,0}:std::array<uint32_t,3>{0x1c0u,0,0x10u};
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientEyeForAnEyeTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Eye for an Eye: a DUMMY whose spell_proc (any taken damage, a CRITICAL hit) has spell_pal_eye_for_an_eye
    // cast 25997 at the attacker for 5/10 % of the damage, at most half the paladin's maximum health.
    constexpr uint32_t ids[]={9799,25988};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=2||d.talentId!=1632||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{7,67108864u},{8,524288u},{28,1u},{34,664232u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,5*rank-1},{86,1u},{95,4u},{133,1820u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveEyeForAnEyePct=uint8_t(5*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientBlessedRecoveryTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Blessed Recovery: PROC_TRIGGER_SPELL whose spell_proc (a taken melee or ranged critical) has
    // spell_pri_blessed_recovery cast its rank's 27813 / 27817 / 27818 at the priest - 5/10/15 % of the damage
    // spread over the heal's ticks (6 s, every 2 s).
    constexpr uint32_t ids[]={27811,27815,27816},children[]={27813,27817,27818};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=16||d.talentId!=1636||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{28,1u},{34,680u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,5*rank-1},{86,1u},{95,42u},{116,18350u},{133,1875u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveBlessedRecoveryPct=uint8_t(5*rank);d.passiveBlessedRecoverySpell=children[rank-1];
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientNaturesGuardianTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Nature's Guardian: spell_sha_nature_guardian procs on taken damage that leaves the shaman below EFFECT1's
    // 30 % health (spell_proc cooldown 30 s): 31616 raises her health by 3-15 % of her maximum, and 39301
    // (spell_dbc: MODIFY_THREAT_PERCENT -10) lowers her threat on the attacker.
    constexpr uint32_t ids[]={30881,30883,30884,30885,30886};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=64||d.talentId!=1699||!rank||rank>5||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,{{4,464u},{7,67108864u},{8,524288u},{28,1u},{34,664232u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,3*rank-1},{81,29u},{86,1u},{95,42u},{116,18350u},{122,448u},{133,2013u},{208,11u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveNaturesGuardianPct=uint8_t(3*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientNecrosisTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Necrosis: a DUMMY whose spell_proc (ProcFlags DONE_MELEE_AUTO_ATTACK) has spell_dk_necrosis cast 51460
    // (shadow) at the struck unit for 4/8/12/16/20 % of the white swing's damage.
    constexpr uint32_t ids[]={51459,51462,51463,51464,51465};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=2047||!rank||rank>5||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,464u},{28,1u},{34,20u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,3u},{81,4294967295u},{86,1u},{95,4u},{125,1024u},{133,2709u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u}}:rank==2?L{{4,464u},{28,1u},{34,20u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,7u},{81,4294967295u},{86,1u},{95,4u},{125,1024u},{133,2709u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,32u}}:rank==3?L{{4,464u},{28,1u},{34,20u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,11u},{86,1u},{95,4u},{125,1024u},{133,2709u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:rank==4?L{{4,464u},{28,1u},{34,20u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,15u},{81,4294967295u},{86,1u},{95,4u},{125,1024u},{133,2709u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:L{{4,464u},{28,1u},{34,20u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,19u},{86,1u},{95,4u},{125,1024u},{133,2709u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveNecrosisPct=uint8_t(4*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientBloodCakedBladeTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Blood-Caked Blade: a DUMMY whose spell_proc (ProcFlags DONE_MELEE_AUTO_ATTACK, a landed swing) procs at
    // 10/20/30 and spell_dk_blood_caked_blade casts 50463 at the living unit: WEAPON_PERCENT_DAMAGE 25 of the main
    // hand, Spell::EffectWeaponDmg's icon 1736 arm adding 50 per cent per disease of the knight on it.
    constexpr uint32_t ids[]={49219,49627,49628};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=2004||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,464u},{28,1u},{34,20u},{35,10u},{39,1u},{46,1u},{68,2u},{69,173555u},{71,6u},{74,1u},{75,1u},{80,4294967295u},{81,4294967295u},{86,1u},{95,4u},{116,50463u},{125,1024u},{133,138u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:rank==2?L{{4,464u},{28,1u},{34,20u},{35,20u},{39,1u},{46,1u},{68,2u},{69,173555u},{71,6u},{74,1u},{75,1u},{80,4294967295u},{81,4294967295u},{86,1u},{95,4u},{116,50463u},{125,1024u},{133,138u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:L{{4,464u},{28,1u},{34,20u},{35,30u},{39,1u},{46,1u},{68,2u},{69,173555u},{71,6u},{74,1u},{75,1u},{80,4294967295u},{81,4294967295u},{86,1u},{95,4u},{116,50463u},{125,1024u},{133,138u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveBloodCakedChance=uint8_t(10*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientVendettaTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Vendetta: a DUMMY whose spell_proc (ProcFlags KILL, PROC_ATTR_REQ_EXP_OR_HONOR) has spell_dk_vendetta cast
    // 50181 at the knight, healing 2/4/6 % of her maximum health.
    constexpr uint32_t ids[]={49015,50154,55136};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=1953||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,464u},{28,1u},{34,2u},{35,100u},{38,55u},{39,55u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,1u},{81,4294967285u},{86,1u},{87,1u},{88,1u},{95,4u},{131,7578u},{133,3008u},{208,15u},{209,65536u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,32u},{226,586u}}:rank==2?L{{4,464u},{28,1u},{34,2u},{35,100u},{38,55u},{39,55u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,3u},{86,1u},{95,4u},{131,7578u},{133,3008u},{208,15u},{209,65536u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,32u},{226,803u}}:L{{4,464u},{28,1u},{34,2u},{35,100u},{38,55u},{39,55u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,5u},{86,1u},{95,4u},{131,7578u},{133,3008u},{208,15u},{209,65536u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,32u},{226,1147u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveVendettaPct=uint8_t(2*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientIlluminationTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Illumination: PROC_TRIGGER_SPELL whose spell_proc (-20210: family 10, flags 0xC0000000/0x10000, HEAL, HIT,
    // CRITICAL) procs at 20/40/60/80/100 on Holy Light, Flash of Light and the Holy Shock heal; spell_pal_illumination
    // energizes the paladin (20272) with EFFECT1's 30 % of the original spell's base mana cost.
    constexpr uint32_t ids[]={20210,20212,20213,20214,20215};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=2||d.talentId!=1461||!rank||rank>5||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,464u},{8,524288u},{28,1u},{34,17408u},{35,20u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{75,1u},{81,29u},{86,1u},{87,1u},{95,42u},{96,112u},{111,2689u},{116,18350u},{125,3221225472u},{133,241u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}}:rank==2?L{{4,464u},{8,524288u},{28,1u},{34,17408u},{35,40u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{75,1u},{81,29u},{86,1u},{87,1u},{95,42u},{96,112u},{111,2689u},{116,18350u},{125,3221225472u},{133,241u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}}:rank==3?L{{4,464u},{8,524288u},{28,1u},{34,17408u},{35,60u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{75,1u},{81,29u},{86,1u},{87,1u},{95,42u},{96,112u},{111,2689u},{116,18350u},{125,3221225472u},{133,241u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}}:rank==4?L{{4,464u},{8,524288u},{28,1u},{34,17408u},{35,80u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{75,1u},{81,29u},{86,1u},{87,1u},{95,42u},{96,112u},{111,2689u},{116,18350u},{125,3221225472u},{133,241u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}}:L{{4,464u},{7,67108864u},{8,524288u},{28,1u},{34,17408u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{75,1u},{81,29u},{86,1u},{87,1u},{95,42u},{96,112u},{111,2689u},{116,18350u},{125,3221225472u},{133,241u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveIlluminationChance=uint8_t(20*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientSpiritualAttunementTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Spiritual Attunement: a DUMMY whose spell_proc (-31785: HEAL; DBC ProcFlags taken positive spells and
    // periodic) has spell_pal_spiritual_attunement energize the paladin (31786) with 5/10 % of the effective heal
    // another unit's positive spell gave her.
    constexpr uint32_t ids[]={31785,33776};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=2||d.talentId!=2282||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,64u},{7,67108864u},{8,524288u},{28,1u},{34,559104u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4u},{86,1u},{95,4u},{133,1949u},{208,10u},{210,4096u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,2u}}:L{{4,64u},{7,67108864u},{8,524288u},{28,1u},{34,559104u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,9u},{86,1u},{95,4u},{133,1949u},{208,10u},{210,4096u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,2u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveSpiritualAttunementPct=uint8_t(5*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedLayOnHandsTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Lay on Hands: PROC_TRIGGER_SPELL whose spell_proc (-20234: family 10, flags 0x8000, HEAL, HIT)
    // has spell_pal_improved_lay_of_hands cast its trigger (20233/20236) at the healed unit - 15 s of
    // MOD_DAMAGE_PERCENT_TAKEN physical -10/-20 %.
    constexpr uint32_t ids[]={20234,20235},children[]={20233,20236};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=2||d.talentId!=1443||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,464u},{28,1u},{34,87376u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{75,1u},{81,4294847295u},{86,1u},{87,1u},{95,42u},{96,107u},{111,11u},{116,20233u},{125,32768u},{133,79u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}}:L{{4,464u},{28,1u},{34,87376u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{75,1u},{81,4294727295u},{86,1u},{87,1u},{95,42u},{96,107u},{111,11u},{116,20236u},{125,32768u},{133,79u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveLayOnHandsChild=children[rank-1];
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientSetupTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Setup: PROC_TRIGGER_SPELL whose spell_proc (-13983: HitMask FULL_RESIST|DODGE, 1 s cooldown) procs at 33/66/100
    // when the rogue's selected unit is the attacker (spell_rog_setup) and casts 15250 (one combo point) at it.
    constexpr uint32_t ids[]={13983,14070,14071};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=8||d.talentId!=246||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,448u},{7,67108864u},{28,1u},{34,131112u},{35,33u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{116,15250u},{133,229u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}:rank==2?L{{4,448u},{7,67108864u},{28,1u},{34,131112u},{35,66u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{116,15250u},{133,229u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}:L{{4,448u},{7,67108864u},{28,1u},{34,131112u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{116,15250u},{133,229u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveSetupChance=uint8_t(rank==1?33:rank==2?66:100);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientDamageShieldTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Damage Shield (a shield equipped): a DUMMY whose spell_proc (-58872: DAMAGE, taken melee that hit or was
    // blocked) has spell_warr_damage_shield cast 59653 (physical) at the attacker for 10/20 % of the shield block value.
    constexpr uint32_t ids[]={58872,58874};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1||d.talentId!=2246||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,464u},{7,2u},{28,1u},{34,40u},{35,100u},{39,1u},{46,1u},{68,4u},{69,64u},{71,6u},{74,1u},{75,1u},{80,9u},{81,4294967295u},{86,1u},{95,4u},{110,1u},{125,1024u},{133,3214u},{208,4u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:L{{4,464u},{7,2u},{28,1u},{34,40u},{35,100u},{39,1u},{46,1u},{68,4u},{69,64u},{71,6u},{74,1u},{75,1u},{80,19u},{81,4294967295u},{86,1u},{95,4u},{110,1u},{125,1024u},{133,3214u},{208,4u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveDamageShieldPct=uint8_t(10*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientSafeguardTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Safeguard: EFFECT1 PROC_TRIGGER_SPELL whose spell_proc (-46945: family 4, flags[1] 0x10000 Intervene, HIT)
    // casts its trigger (46946/46947) at the intervened raid member - 6 s of MOD_DAMAGE_PERCENT_TAKEN -15/-30 %.
    constexpr uint32_t ids[]={46945,46949},children[]={46946,46947};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1||d.talentId!=1870||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,464u},{28,1u},{34,1024u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{72,6u},{74,1u},{80,4294967295u},{87,1u},{96,42u},{117,46946u},{122,1073741825u},{123,65536u},{125,1024u},{133,2781u},{208,4u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:L{{4,464u},{28,1u},{34,1024u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{72,6u},{74,1u},{80,4294967295u},{87,1u},{96,42u},{117,46947u},{122,1073741825u},{123,65536u},{125,1024u},{133,2781u},{208,4u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveSafeguardChild=children[rank-1];
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientButcheryTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Butchery: EFFECT0 a DUMMY whose spell_proc (KILL, PROC_ATTR_REQ_EXP_OR_HONOR) has spell_dk_butchery cast
    // 50163 energizing its 100/200 runic power units; EFFECT1 MOD_POWER_REGEN of runic power, 10/20 units per 5 s,
    // which Player::Regenerate counts only in combat.
    constexpr uint32_t ids[]={48979,49483};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=1939||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,464u},{28,1u},{34,2u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,99u},{81,9u},{86,1u},{87,1u},{95,4u},{96,85u},{110,10u},{111,6u},{122,3u},{133,2664u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}:L{{4,464u},{28,1u},{34,2u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,199u},{81,19u},{86,1u},{87,1u},{95,4u},{96,85u},{110,10u},{111,6u},{122,3u},{133,2664u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveButcheryRunic=uint8_t(100*rank);d.passiveRunicPer5Tenths=uint8_t(10*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientUnfairAdvantageTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Unfair Advantage: PROC_TRIGGER_SPELL whose spell_proc (-51672: HitMask DODGE, 1 s cooldown) casts its
    // trigger (51675/51677) at the attacker - NORMALIZED_WEAPON_DMG with WEAPON_PERCENT_DAMAGE 50/100 of the main hand.
    constexpr uint32_t ids[]={51672,51674};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=8||d.talentId!=2073||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,464u},{28,1u},{34,8232u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,49u},{86,1u},{95,42u},{116,51675u},{122,131078u},{131,11822u},{133,2964u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}}:L{{4,464u},{28,1u},{34,8232u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,99u},{86,1u},{95,42u},{116,51677u},{122,131078u},{131,11822u},{133,2964u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveUnfairAdvantagePct=uint8_t(50*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientBladeBarrierTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Blade Barrier: PROC_TRIGGER_SPELL whose spell_proc (-49182: family 15, CAST phase) procs when
    // spell_dk_blade_barrier finds both base blood rune slots on cooldown, casting its trigger at the knight - 10 s of
    // MOD_DAMAGE_PERCENT_TAKEN -1..-5 % of every school.
    constexpr uint32_t ids[]={49182,49500,49501,55225,55226},children[]={51789,64855,64856,64858,64859};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=2017||!rank||rank>5||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,448u},{28,1u},{34,87376u},{35,100u},{38,55u},{39,55u},{41,5u},{46,1u},{68,4294967295u},{71,6u},{72,3u},{74,1u},{75,1u},{76,1u},{80,4294967294u},{81,5u},{82,4294967295u},{86,1u},{95,42u},{116,51789u},{122,14684919u},{125,12589815u},{128,4194437u},{133,85u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{226,646u}}:rank==2?L{{4,448u},{28,1u},{34,87376u},{35,100u},{38,55u},{39,55u},{41,5u},{46,1u},{68,4294967295u},{71,6u},{72,3u},{74,1u},{75,1u},{76,1u},{80,4294967293u},{81,5u},{82,4294967295u},{86,1u},{87,6u},{88,6u},{95,42u},{116,64855u},{122,14684919u},{125,12589815u},{128,4194437u},{133,85u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{226,663u}}:rank==3?L{{4,448u},{28,1u},{34,87376u},{35,100u},{38,55u},{39,55u},{41,5u},{46,1u},{68,4294967295u},{71,6u},{72,3u},{74,1u},{75,1u},{76,1u},{80,4294967292u},{81,5u},{82,4294967295u},{86,1u},{87,6u},{88,6u},{95,42u},{116,64856u},{122,14684919u},{125,12589815u},{128,4194437u},{133,85u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{226,664u}}:rank==4?L{{4,448u},{28,1u},{34,87376u},{35,100u},{38,55u},{39,55u},{41,5u},{46,1u},{68,4294967295u},{71,6u},{72,3u},{74,1u},{75,1u},{76,1u},{80,4294967291u},{81,5u},{82,4294967295u},{86,1u},{87,6u},{88,6u},{95,42u},{116,64858u},{122,14684919u},{125,12589815u},{128,4194437u},{133,85u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{226,1164u}}:L{{4,448u},{28,1u},{34,87376u},{35,100u},{38,55u},{39,55u},{41,5u},{46,1u},{68,4294967295u},{71,6u},{72,3u},{74,1u},{75,1u},{76,1u},{80,4294967290u},{81,5u},{82,4294967295u},{86,1u},{87,6u},{88,6u},{95,42u},{116,64859u},{122,14684919u},{125,12589815u},{128,4194437u},{133,85u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{226,1165u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveBladeBarrierChild=children[rank-1];
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientHuntingPartyTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Hunting Party: EFFECT1 MOD_TOTAL_STAT_PERCENTAGE agility +1/2/3 %; EFFECT0 a DUMMY whose spell_proc
    // (-53290: family 9, 0x800 / 0x1 / 0x200 - Arcane, Steady and Explosive Shot - DAMAGE, HIT, CRITICAL) procs at
    // 33/66/100 and spell_hun_hunting_party casts Replenishment (57669).
    constexpr uint32_t ids[]={53290,53291,53292};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=4||d.talentId!=2144||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,448u},{6,4u},{7,67108864u},{28,1u},{34,332096u},{35,33u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,32u},{86,1u},{87,1u},{95,4u},{96,137u},{111,1u},{133,3406u},{208,9u},{214,2u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}:rank==2?L{{4,448u},{6,4u},{7,67108864u},{28,1u},{34,332096u},{35,66u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{81,1u},{86,1u},{87,1u},{95,4u},{96,137u},{111,1u},{133,3406u},{208,9u},{214,2u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}:L{{4,448u},{6,4u},{7,67108864u},{28,1u},{34,279872u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{81,2u},{86,1u},{87,1u},{95,4u},{96,137u},{111,1u},{133,3406u},{208,9u},{214,2u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveTotalStatPct={};d.passiveTotalStatPct[1]=uint8_t(rank);
    d.passiveHuntingPartyChance=uint8_t(rank==1?33:rank==2?66:100);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedBlinkTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Blink: EFFECT0 ADD_PCT_MODIFIER cost -25/-50 % on Blink (left to the modifier rules below);
    // EFFECT1 PROC_TRIGGER_SPELL whose spell_proc (-31569: family 3, 0x10000 Blink, HIT) casts its trigger at the
    // mage - 4 s of MOD_ATTACKER_MELEE / RANGED / SPELL_HIT_CHANCE -15/-30.
    constexpr uint32_t ids[]={31569,31570},children[]={47000,46989};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=128||d.talentId!=1724||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,464u},{28,1u},{34,16384u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{80,4294967270u},{86,1u},{87,1u},{95,108u},{96,42u},{110,14u},{117,47000u},{122,65536u},{133,1499u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:L{{4,464u},{28,1u},{34,16384u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{80,4294967245u},{86,1u},{87,1u},{95,108u},{96,42u},{110,14u},{117,46989u},{122,65536u},{133,1499u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveImprovedBlinkChild=children[rank-1];
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientEnduringWinterTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Enduring Winter: EFFECT0 ADD_FLAT_MODIFIER SPELLMOD_DURATION +5/10/15 s on Summon Water Elemental (kept
    // for the modifier validator); EFFECT1 PROC_TRIGGER_SPELL whose spell_proc (-44557: family 3, 0x20 Frostbolt, HIT,
    // 6 s cooldown) procs at 33/66/100 and casts Replenishment (57669).
    constexpr uint32_t ids[]={44557,44560,44561};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=128||d.talentId!=1855||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,262352u},{28,1u},{34,65536u},{35,33u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,4999u},{81,5u},{86,1u},{87,1u},{95,107u},{96,42u},{110,1u},{111,8u},{117,57669u},{123,2048u},{126,1024u},{133,2134u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:rank==2?L{{4,262352u},{28,1u},{34,65536u},{35,66u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,9999u},{81,5u},{86,1u},{87,1u},{95,107u},{96,42u},{110,1u},{111,8u},{117,57669u},{123,2048u},{126,1024u},{133,2134u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:L{{4,262352u},{28,1u},{34,65536u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{76,1u},{80,14999u},{81,5u},{82,19u},{86,1u},{87,1u},{95,107u},{96,42u},{110,1u},{111,8u},{117,57669u},{123,2048u},{126,1024u},{133,2134u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveEnduringWinterChance=uint8_t(rank==1?33:rank==2?66:100);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientWildQuiverTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Wild Quiver: PROC_TRIGGER_SPELL whose spell_proc (-53215: family 9, 0x1 Auto Shot, HIT) procs at 4/8/12
    // and casts 53254 at the target - WEAPON_PERCENT_DAMAGE 80 of the ranged weapon as nature; EFFECT1's
    // CONSUME_NO_AMMO on that shot changes nothing here.
    constexpr uint32_t ids[]={53215,53216,53217};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=4||d.talentId!=2132||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,208u},{28,1u},{34,320u},{35,4u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{80,3u},{86,1u},{87,1u},{95,42u},{96,274u},{110,1u},{116,53254u},{122,4096u},{127,128u},{133,2935u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}:rank==2?L{{4,464u},{28,1u},{34,320u},{35,8u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{80,6u},{86,1u},{87,1u},{95,42u},{96,274u},{110,1u},{116,53254u},{122,4096u},{127,128u},{133,2935u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}:L{{4,208u},{28,1u},{34,69952u},{35,12u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{80,9u},{86,1u},{87,1u},{95,42u},{96,274u},{110,1u},{116,53254u},{122,4096u},{127,128u},{133,2935u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveWildQuiverChance=uint8_t(4*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientSiphonLifeTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Siphon Life: EFFECT1 ADD_PCT_MODIFIER SPELLMOD_DOT +5 % (kept for the modifier validator); EFFECT0 a DUMMY
    // whose spell_proc (63108: family 5, 0x2 Corruption, HIT) has spell_warl_siphon_life heal the warlock (63106) for
    // 40 % of the tick's damage, Glyph of Siphon Life (56216) adding its 25 %.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    if(d.allowableClasses!=256||d.talentId!=1041||d.talentRank!=1||d.id!=63108)return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,L{{4,448u},{7,67108864u},{28,1u},{34,327680u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{76,1u},{80,39u},{81,4u},{82,4294967295u},{86,1u},{87,1u},{95,4u},{96,108u},{111,22u},{122,67108864u},{125,2u},{126,272u},{133,152u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{232,83u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveSiphonLifePct=40;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientAnnihilationTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Annihilation: EFFECT1 ADD_FLAT_MODIFIER SPELLMOD_CRITICAL_CHANCE +1/2/3 (kept for the modifier validator);
    // EFFECT0 the DUMMY (icon 2710) Spell::EffectWeaponDmg reads on Obliterate - roll_chance_i(33/66/100) and the
    // diseases are not consumed.
    constexpr uint32_t ids[]={51468,51472,51473};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=2048||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,32u},{86,1u},{87,1u},{88,1u},{95,4u},{96,107u},{110,23u},{111,7u},{122,8454144u},{125,20971793u},{126,671219716u},{128,4194305u},{133,2710u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:rank==2?L{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,65u},{81,1u},{86,1u},{87,1u},{88,1u},{95,4u},{96,107u},{110,23u},{111,7u},{122,8454144u},{125,20971793u},{126,671219716u},{128,4194305u},{133,2710u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:L{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,99u},{81,2u},{86,1u},{87,1u},{88,1u},{95,4u},{96,107u},{110,23u},{111,7u},{122,8454144u},{125,20971793u},{126,671219716u},{128,4194305u},{133,2710u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveAnnihilationChance=uint8_t(rank==1?33:rank==2?66:100);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientChilblainsTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Chilblains: ADD_TARGET_TRIGGER at 100 on flags[1] 0x4000000 (Frost Fever) - Spell::DoTriggersOnSpellHit
    // casts Icy Clutch (50434/50435/50436: 10 s of MOD_DECREASE_SPEED -15/-30/-50) at the unit the fever lands on.
    constexpr uint32_t ids[]={50040,50041,50043},children[]={50434,50435,50436};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=2260||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,262352u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,99u},{81,4294967295u},{86,1u},{95,109u},{110,1u},{116,50434u},{123,67108864u},{125,1048576u},{128,1048576u},{133,143u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:rank==2?L{{4,262352u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,99u},{86,1u},{87,1u},{95,109u},{110,1u},{116,50435u},{123,67108864u},{125,1048576u},{128,1048576u},{133,143u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:L{{4,262352u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,99u},{81,4294967295u},{86,1u},{95,109u},{110,1u},{116,50436u},{123,67108864u},{125,1048576u},{128,1048576u},{133,143u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveChilblainsChild=children[rank-1];
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedFlashHealTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Flash Heal: EFFECT1 ADD_PCT_MODIFIER SPELLMOD_COST -5/-10/-15 % on Flash Heal (kept for the
    // modifier validator); EFFECT0 is a DUMMY (misc 7997, icon 2542) no handler of the reference reads.
    constexpr uint32_t ids[]={63504,63505,63506};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=16||d.talentId!=1773||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,3u},{81,4294967290u},{86,1u},{87,1u},{95,4u},{96,108u},{110,7997u},{111,14u},{122,4096u},{123,65536u},{125,2048u},{133,2542u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}}:rank==2?L{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,6u},{81,4294967285u},{86,1u},{87,1u},{95,4u},{96,108u},{110,7997u},{111,14u},{122,4096u},{123,65536u},{125,2048u},{133,2542u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}}:L{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,9u},{81,4294967280u},{86,1u},{87,1u},{95,4u},{96,108u},{110,7997u},{111,14u},{122,4096u},{123,65536u},{125,2048u},{133,2542u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientFireAndBrimstoneTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Fire and Brimstone: EFFECT1 ADD_FLAT_MODIFIER SPELLMOD_CRITICAL_CHANCE +5..25 on Conflagrate (kept for the
    // modifier validator); EFFECT0 the DUMMY (icon 3173) Unit::SpellDamageBonusDone's warlock arm reads - Incinerate and
    // Chaos Bolt (flags[1] 0x20040) +2..10 % at a victim in AURA_STATE_CONFLAGRATE.
    constexpr uint32_t ids[]={47266,47267,47268,47269,47270};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=256||d.talentId!=1890||!rank||rank>5||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,192u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,1u},{81,4u},{86,1u},{87,1u},{95,4u},{96,107u},{110,24u},{111,7u},{122,4u},{126,8388608u},{133,3173u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:rank==2?L{{4,192u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,3u},{81,9u},{86,1u},{87,1u},{95,4u},{96,107u},{110,24u},{111,7u},{122,4u},{126,8388608u},{133,3173u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:rank==3?L{{4,192u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,5u},{81,14u},{86,1u},{87,1u},{95,4u},{96,107u},{110,24u},{111,7u},{122,4u},{126,8388608u},{133,3173u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:rank==4?L{{4,192u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,7u},{81,19u},{86,1u},{87,1u},{95,4u},{96,107u},{110,24u},{111,7u},{122,4u},{126,8388608u},{133,3173u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:L{{4,192u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,9u},{81,24u},{86,1u},{87,1u},{95,4u},{96,107u},{110,24u},{111,7u},{122,4u},{126,8388608u},{133,3173u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveFireAndBrimstonePct=uint8_t(2*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientSoulSiphonTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Soul Siphon: EFFECT1 OVERRIDE_CLASS_SCRIPTS 4992/4993 on Drain Life and Drain Soul (flags[0] 0x4008) -
    // Unit::SpellDamageBonusDone adds EFFECT0's 3/6 % per warlock affliction aura stack on the victim (flags[1]
    // 0x4071B or flags[0] 0x8044C402), at most EFFECT1's 9/18 %.
    constexpr uint32_t ids[]={17804,17805};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=256||d.talentId!=1004||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,2u},{81,8u},{86,1u},{87,1u},{95,4u},{96,112u},{111,4992u},{122,8u},{125,16392u},{133,546u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}:L{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,5u},{81,17u},{86,1u},{87,1u},{95,4u},{96,112u},{111,4993u},{122,8u},{125,16392u},{133,546u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveSoulSiphonStep=uint8_t(3*rank);d.passiveSoulSiphonMax=uint8_t(9*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedSoulLeechTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Soul Leech: the DUMMY effects spell_warl_soul_leech reads after its heal - the warlock's 54300 / 59117
    // and the pet's 54607 / 59118 (ENERGIZE_PCT 1/2 % of maximum mana), then EFFECT1's 50/100 % for Replenishment.
    constexpr uint32_t ids[]={54117,54118};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=256||d.talentId!=1889||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{81,49u},{86,1u},{87,1u},{95,4u},{96,4u},{122,897u},{123,192u},{133,3176u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}:L{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,1u},{81,99u},{86,1u},{87,1u},{95,4u},{96,4u},{122,897u},{123,192u},{133,3176u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveSoulLeechManaPct=uint8_t(rank);d.passiveSoulLeechReplenishChance=uint8_t(50*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientNightfallTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Nightfall: a DUMMY whose spell_proc (-18094: family 5, 0x2 / 0x8 Corruption and Drain Life, DAMAGE, HIT,
    // 6 s cooldown) procs at 2/4 and spell_warl_nightfall casts Shadow Trance (17941) at the warlock.
    constexpr uint32_t ids[]={18094,18095};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=256||d.talentId!=1002||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,464u},{8,524288u},{28,1u},{34,327680u},{35,2u},{38,1u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{86,1u},{95,4u},{122,1u},{133,164u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{230,1065353216u},{231,1065353216u}}:L{{4,464u},{8,524288u},{28,1u},{34,327680u},{35,4u},{38,1u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{86,1u},{95,4u},{122,1u},{133,164u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{230,1065353216u},{231,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveNightfallChance=uint8_t(2*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientMoltenCoreTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Molten Core: EFFECT1 ADD_FLAT_MODIFIER SPELLMOD_DURATION +3/6/9 s on Immolate (kept for the modifier
    // validator); EFFECT0 PROC_TRIGGER_SPELL whose spell_proc (-47245: family 5, 0x2 Corruption, ProcFlags periodic, HIT)
    // procs at 4/8/12 and casts its trigger (47383 / 71162 / 71165, three charges) at the warlock.
    constexpr uint32_t ids[]={47245,47246,47247},children[]={47383,71162,71165};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=256||d.talentId!=1283||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,464u},{28,1u},{34,327680u},{35,4u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{81,2999u},{86,1u},{87,1u},{95,42u},{96,107u},{110,4u},{111,1u},{116,47383u},{125,4u},{133,3175u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}}:rank==2?L{{4,464u},{28,1u},{34,327680u},{35,8u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{81,5999u},{86,1u},{87,1u},{95,42u},{96,107u},{111,1u},{116,71162u},{125,4u},{133,3175u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}}:L{{4,464u},{28,1u},{34,262144u},{35,12u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{81,8999u},{86,1u},{87,1u},{95,42u},{96,107u},{111,1u},{116,71165u},{125,4u},{133,3175u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveMoltenCoreChild=children[rank-1];d.passiveMoltenCoreChance=uint8_t(4*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientRuthlessnessTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Ruthlessness: PROC_TRIGGER_SPELL whose spell_proc (-14156: family 8, the finishers 0x3E0000 / 0x9, FINISH
    // phase) procs at 20/40/60 and casts 14157 (one combo point) at the finisher's target.
    constexpr uint32_t ids[]={14156,14160,14161};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=8||d.talentId!=273||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,464u},{28,1u},{34,87376u},{35,20u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,6u},{95,42u},{116,14157u},{133,494u},{208,8u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}:rank==2?L{{4,464u},{28,1u},{34,87376u},{35,40u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,6u},{95,42u},{116,14157u},{133,494u},{208,8u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}:L{{4,464u},{28,1u},{34,87376u},{35,60u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{116,14157u},{133,494u},{208,8u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveRuthlessnessChance=uint8_t(20*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientBlazingSpeedTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Blazing Speed: PROC_TRIGGER_SPELL (ProcFlags 680: taken melee / ranged, no spell_proc row) at 5/10 whose
    // spell_mage_blazing_speed casts 31643 at the mage instead of the DBC trigger.
    constexpr uint32_t ids[]={31641,31642};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=128||d.talentId!=1731||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,262352u},{8,524288u},{28,1u},{34,680u},{35,5u},{39,1u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{116,18350u},{122,4194325u},{133,2127u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,4u}}:L{{4,262352u},{8,524288u},{28,1u},{34,680u},{35,10u},{39,1u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{116,18350u},{122,4194325u},{133,2127u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,4u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveBlazingSpeedChance=uint8_t(5*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientSpellCritDebuffTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // PROC_TRIGGER_SPELL talents whose child is a MOD_ATTACKER_SPELL_CRIT_CHANCE debuff at the spell's target
    // (EFFECT1's spell modifier is kept for the modifier validator):
    // Improved Shadow Bolt (spell_proc -17793: family 5, Shadow Bolt 0x1, HIT) 20..100 -> 17800;
    // Improved Scorch (-11095: family 3, Scorch 0x10, HIT) 33/66/100 -> 22959;
    // Winter's Chill (-11180: Frost school, family 3, HIT, NORMAL|CRITICAL) 33/66/100 -> 12579.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.talentId==944) {
        constexpr uint32_t ids[]={17793,17796,17801,17802,17803};
        if(d.allowableClasses!=256||!rank||rank>5||d.id!=ids[rank-1])return false;
        if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,464u},{28,1u},{34,87376u},{35,20u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,4294967295u},{81,1u},{86,1u},{87,1u},{95,42u},{96,108u},{116,17800u},{125,1u},{133,213u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}:rank==2?L{{4,464u},{28,1u},{34,87376u},{35,40u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,4294967295u},{81,3u},{86,1u},{87,1u},{95,42u},{96,108u},{116,17800u},{125,1u},{133,213u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}:rank==3?L{{4,464u},{28,1u},{34,87376u},{35,60u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,4294967295u},{81,5u},{86,1u},{87,1u},{95,42u},{96,108u},{116,17800u},{125,1u},{133,213u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}:rank==4?L{{4,464u},{28,1u},{34,87376u},{35,80u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,4294967295u},{81,7u},{86,1u},{87,1u},{95,42u},{96,108u},{116,17800u},{125,1u},{133,213u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}:L{{4,464u},{28,1u},{34,87376u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,4294967295u},{81,9u},{86,1u},{87,1u},{95,42u},{96,108u},{116,17800u},{125,1u},{133,213u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}))return false;
        d.passiveSpellCritDebuffChild=17800;d.passiveSpellCritDebuffChance=uint8_t(20*rank);
    } else if(d.talentId==25) {
        constexpr uint32_t ids[]={11095,12872,12873};
        if(d.allowableClasses!=128||!rank||rank>3||d.id!=ids[rank-1])return false;
        if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,448u},{28,1u},{34,65536u},{35,33u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,4294967295u},{86,1u},{87,1u},{95,42u},{96,107u},{111,7u},{116,22959u},{122,16u},{125,17u},{126,4096u},{133,816u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:rank==2?L{{4,448u},{28,1u},{34,65536u},{35,66u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,4294967295u},{81,1u},{86,1u},{87,1u},{95,42u},{96,107u},{111,7u},{116,22959u},{122,16u},{125,17u},{126,4096u},{133,816u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:L{{4,448u},{28,1u},{34,65536u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,4294967295u},{81,2u},{86,1u},{87,1u},{95,42u},{96,107u},{111,7u},{116,22959u},{122,16u},{125,17u},{126,4096u},{133,816u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
        d.passiveSpellCritDebuffChild=22959;d.passiveSpellCritDebuffChance=uint8_t(rank==3?100:33*rank);
    } else if(d.talentId==68) {
        constexpr uint32_t ids[]={11180,28592,28593};
        if(d.allowableClasses!=128||!rank||rank>3||d.id!=ids[rank-1])return false;
        if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,262352u},{7,67108864u},{28,1u},{34,65536u},{35,33u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,4294967295u},{86,1u},{87,1u},{95,42u},{96,107u},{111,7u},{116,12579u},{125,32u},{133,187u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:rank==2?L{{4,262352u},{7,67108864u},{28,1u},{34,65536u},{35,66u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,4294967295u},{81,1u},{86,1u},{87,1u},{95,42u},{96,107u},{111,7u},{116,12579u},{125,32u},{133,187u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:L{{4,262352u},{7,67108864u},{28,1u},{34,65536u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,4294967295u},{81,2u},{86,1u},{87,1u},{95,42u},{96,107u},{111,7u},{116,12579u},{125,32u},{133,187u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
        d.passiveSpellCritDebuffChild=12579;d.passiveSpellCritDebuffChance=uint8_t(rank==3?100:33*rank);
    } else return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientBodyAndSoulTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // spell_pri_body_and_soul: EFFECT0's PROC_TRIGGER_SPELL (spell_proc -64127: family 6, Power Word: Shield 0x1)
    // casts 64128 / 65081 at the shielded unit; EFFECT1's DUMMY rolls its 50 / 100 when the priest casts Abolish
    // Disease (552) on herself and casts 64136 (one poison dispelled) at her.
    constexpr uint32_t ids[]={64127,64129},children[]={64128,65081};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=16||d.talentId!=2279||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,448u},{28,1u},{34,16384u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{76,1u},{80,29u},{81,49u},{82,4294967295u},{86,1u},{87,1u},{95,42u},{96,4u},{116,64128u},{122,402653696u},{123,4u},{127,4u},{129,32u},{133,2218u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}:L{{4,448u},{28,1u},{34,16384u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{76,1u},{80,59u},{81,99u},{82,4294967295u},{86,1u},{87,1u},{95,42u},{96,4u},{116,65081u},{122,402653696u},{123,4u},{127,4u},{129,32u},{133,2218u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveBodyAndSoulChild=children[rank-1];d.passiveBodyAndSoulPoisonChance=uint8_t(50*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientStealthAfterTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Aura::HandleAuraSpecificMods on the rogue's Stealth (flags[0] 0x400000): Master of Subtlety's DUMMY
    // (4/7/10) casts 31665 with its amount, Overkill's DUMMY (58426) casts 58427; both stay while stealthed and
    // 6 s / 20 s after.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=8||!rank)return false;
    if(d.talentId==1713) {
        constexpr uint32_t ids[]={31221,31222,31223};
        if(rank>3||d.id!=ids[rank-1])return false;
        if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,131536u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,3u},{86,1u},{95,4u},{133,2114u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:rank==2?L{{4,131536u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,6u},{86,1u},{95,4u},{133,2114u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:L{{4,131536u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,9u},{86,1u},{95,4u},{122,4194304u},{133,2114u},{208,8u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
        d.passiveSubtletyPct=uint8_t(rank==1?4:rank==2?7:10);
    } else if(d.talentId==281) {
        if(rank!=1||d.id!=58426)return false;
        if(!warriorProgressionSourceMatches(t,row,d.id,L{{4,131536u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,9u},{86,1u},{95,4u},{133,2285u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
        d.passiveOverkill=true;
    } else return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientEclipseTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // spell_dru_eclipse (spell_proc -48516: family 7, Wrath 0x1 / Starfire 0x4, HIT, CRITICAL): a critical Wrath
    // procs at 60 % of 33/66/100 into Eclipse (Lunar) 48518, a critical Starfire at the full chance into Eclipse
    // (Solar) 48517 - each with its own 30 s internal cooldown, never while either Eclipse is held.
    constexpr uint32_t ids[]={48516,48521,48525};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1024||d.talentId!=1924||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,192u},{28,1u},{34,69632u},{35,33u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,29u},{81,11u},{86,1u},{87,1u},{95,4u},{96,4u},{110,12u},{122,1026u},{123,1u},{133,2856u},{208,7u},{211,1048576u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:rank==2?L{{4,192u},{28,1u},{34,69632u},{35,66u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,29u},{81,11u},{86,1u},{87,1u},{95,4u},{96,4u},{110,12u},{122,1026u},{123,1u},{133,2856u},{208,7u},{211,1048576u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:L{{4,192u},{28,1u},{34,69632u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,29u},{81,11u},{86,1u},{87,1u},{95,4u},{96,4u},{110,12u},{122,1026u},{123,1u},{133,2856u},{208,7u},{211,1048576u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveEclipseChance=uint8_t(rank==3?100:33*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientHeartOfTheCrusaderTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // spell_pal_heart_of_the_crusader (spell_proc -20335: family 10, the judgements' damage 0x800000, ProcFlags
    // melee class spell, chance 100): the rank's 21183 / 54498 / 54499 at the judged unit.
    constexpr uint32_t ids[]={20335,20336,20337},children[]={21183,54498,54499};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=2||d.talentId!=1464||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,464u},{28,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{86,1u},{87,1u},{95,4u},{110,12u},{122,536870912u},{125,536870912u},{133,237u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}:rank==2?L{{4,464u},{28,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,1u},{86,1u},{87,1u},{95,4u},{110,12u},{122,536870912u},{125,536870912u},{133,237u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}:L{{4,464u},{28,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,2u},{86,1u},{87,1u},{95,4u},{110,12u},{122,536870912u},{125,536870912u},{133,237u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveCrusaderChild=children[rank-1];
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientIcyTalonsTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Icy Talons: PROC_TRIGGER_SPELL_WITH_VALUE (spell_proc -50880: family 15, Frost Fever flags[1] 0x4000000, HIT,
    // triggered can proc) casts the rank's own child (its MOD_MELEE_HASTE equals the value) at the knight; EFFECT1's
    // DUMMY carries Improved Icy Talons' reference only.
    constexpr uint32_t ids[]={50880,50884,50885,50886,50887},children[]={50882,58575,58576,58577,58578};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=2042||!rank||rank>5||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,448u},{7,67108864u},{28,1u},{34,4112u},{35,100u},{38,55u},{39,55u},{41,5u},{46,3u},{68,4294967295u},{71,6u},{72,3u},{74,1u},{75,1u},{76,1u},{80,3u},{81,3u},{82,4294967295u},{86,1u},{95,231u},{116,50882u},{122,2u},{125,12589815u},{128,4194437u},{133,3785u},{208,15u},{209,2u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,16u},{226,846u}}:rank==2?L{{4,448u},{7,67108864u},{28,1u},{34,4112u},{35,100u},{38,55u},{39,55u},{41,5u},{46,3u},{68,4294967295u},{71,6u},{72,3u},{74,1u},{75,1u},{76,1u},{80,7u},{81,7u},{82,4294967295u},{86,1u},{95,231u},{116,58575u},{122,2u},{125,12589815u},{128,4194437u},{133,3785u},{208,15u},{209,2u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,16u},{226,847u}}:rank==3?L{{4,448u},{7,67108864u},{28,1u},{34,4112u},{35,100u},{38,55u},{39,55u},{41,5u},{46,3u},{68,4294967295u},{71,6u},{72,3u},{74,1u},{75,1u},{76,1u},{80,11u},{81,11u},{82,4294967295u},{86,1u},{95,231u},{116,58576u},{122,2u},{125,12589815u},{128,4194437u},{133,3785u},{208,15u},{209,2u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,16u},{226,848u}}:rank==4?L{{4,448u},{7,67108864u},{28,1u},{34,4112u},{35,100u},{38,55u},{39,55u},{41,5u},{46,3u},{68,4294967295u},{71,6u},{72,3u},{74,1u},{75,1u},{76,1u},{80,15u},{81,15u},{82,4294967295u},{86,1u},{95,231u},{116,58577u},{122,2u},{125,12589815u},{128,4194437u},{133,3785u},{208,15u},{209,2u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,16u},{226,849u}}:L{{4,448u},{7,67108864u},{28,1u},{34,4112u},{35,100u},{38,55u},{39,55u},{41,5u},{46,3u},{68,4294967295u},{71,6u},{72,3u},{74,1u},{75,1u},{76,1u},{80,19u},{81,19u},{82,4294967295u},{86,1u},{95,231u},{116,58578u},{122,2u},{125,12589815u},{128,4194437u},{133,3785u},{208,15u},{209,2u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,16u},{226,850u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveIcyTalonsChild=children[rank-1];
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientInfectedWoundsTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Infected Wounds: PROC_TRIGGER_SPELL (spell_proc -48483: family 7, Shred / Maul 0x8800, Mangle 0x440 of
    // flags[1], melee class spell, HIT, chance 100) casts the rank's 58179 / 58180 / 58181 at the struck unit.
    constexpr uint32_t ids[]={48483,48484,48485},children[]={58179,58180,58181};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1024||d.talentId!=1919||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,448u},{7,524288u},{28,1u},{34,16u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{116,58179u},{133,2857u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}:rank==2?L{{4,448u},{7,524288u},{28,1u},{34,16u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{116,58180u},{133,2857u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}:L{{4,448u},{7,524288u},{28,1u},{34,16u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{116,58181u},{133,2857u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveInfectedWoundsChild=children[rank-1];
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientWaylayTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Waylay: PROC_TRIGGER_SPELL (spell_proc -51692: family 8, Backstab 0x4 / Ambush 0x200, melee class spell,
    // HIT) at 50 / 100 casts 51693 at the struck unit.
    constexpr uint32_t ids[]={51692,51696};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=8||d.talentId!=2077||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,464u},{28,1u},{34,16u},{35,50u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,4294967295u},{81,4294967295u},{86,1u},{95,42u},{110,1u},{116,51693u},{125,33554436u},{133,2958u},{208,8u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:L{{4,464u},{28,1u},{34,16u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,4294967295u},{81,4294967295u},{86,1u},{95,42u},{110,1u},{116,51693u},{125,33554436u},{133,2958u},{208,8u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveWaylayChance=uint8_t(50*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientSuddenDoomTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // spell_dk_sudden_doom (spell_proc -49018: family 15, Blood Strike 0x400000 / Heart Strike 0x1000000, DAMAGE,
    // HIT) at 5/10/15: the knight's highest learned Death Coil (rank chain of 47541) cast triggered at the struck unit.
    constexpr uint32_t ids[]={49018,49529,49530};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=1955||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,464u},{28,1u},{34,16u},{35,5u},{46,1u},{68,4294967295u},{71,6u},{86,1u},{95,4u},{133,1939u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{230,1065353216u},{231,1065353216u}}:rank==2?L{{4,464u},{28,1u},{34,16u},{35,10u},{46,1u},{68,4294967295u},{71,6u},{86,1u},{95,4u},{133,1939u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{230,1065353216u},{231,1065353216u}}:L{{4,464u},{28,1u},{34,16u},{35,15u},{46,1u},{68,4294967295u},{71,6u},{86,1u},{95,4u},{133,1939u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{230,1065353216u},{231,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveSuddenDoomChance=uint8_t(5*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientDelayedDotTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Unit::CastDelayedSpellWithPeriodicAmount talents: spell_pal_righteous_vengeance (spell_proc -53380: family 10,
    // the judgements' damage 0x800000, Crusader Strike / Divine Storm flags[1] 0x28000, CRITICAL) puts 10/20/30 % of the
    // damage over 61840's four ticks; spell_dk_unholy_blight (49194: family 15, Death Coil flags[2] 0x1) puts 10 % (Glyph
    // of Unholy Blight +40 %) over 50536's ten ticks.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.talentId==2149) {
        constexpr uint32_t ids[]={53380,53381,53382};
        if(d.allowableClasses!=2||!rank||rank>3||d.id!=ids[rank-1])return false;
        if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,464u},{28,1u},{34,69904u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,9u},{81,4294967295u},{86,1u},{95,4u},{110,15u},{122,8388608u},{123,131072u},{133,3025u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:rank==2?L{{4,464u},{28,1u},{34,69904u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,19u},{81,4294967295u},{86,1u},{95,4u},{110,15u},{122,8388608u},{123,131072u},{133,3025u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:L{{4,464u},{28,1u},{34,69904u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,29u},{81,4294967295u},{86,1u},{95,4u},{110,15u},{122,8388608u},{123,131072u},{133,3025u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
        d.passiveDelayedDotPct=uint8_t(10*rank);
    } else if(d.talentId==1996) {
        if(d.allowableClasses!=32||rank!=1||d.id!=49194)return false;
        if(!warriorProgressionSourceMatches(t,row,d.id,L{{4,192u},{7,67108864u},{8,524288u},{28,1u},{34,65536u},{35,100u},{38,55u},{39,55u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,9u},{86,1u},{95,4u},{133,1494u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,32u}}))return false;
        d.passiveDelayedDotPct=10;
    } else return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientDeepWoundsTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // spell_warr_deep_wounds_aura (spell_proc -12834: DAMAGE, HIT, CRITICAL): the hand's mean weapon damage cast
    // into 12162 / 12850 / 12868, whose spell_warr_deep_wounds takes 16 x rank / 6 % of it per tick of 12721
    // (Unit::CastDelayedSpellWithPeriodicAmount).
    constexpr uint32_t ids[]={12834,12849,12867};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1||d.talentId!=121||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,464u},{7,2u},{28,1u},{34,69972u},{35,100u},{39,1u},{46,1u},{68,2u},{69,173555u},{71,6u},{86,1u},{95,42u},{116,12162u},{133,243u},{208,4u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:rank==2?L{{4,464u},{7,2u},{28,1u},{34,69972u},{35,100u},{39,1u},{46,1u},{68,2u},{69,173555u},{71,6u},{86,1u},{95,42u},{116,12850u},{133,243u},{208,4u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:L{{4,464u},{7,67108866u},{28,1u},{34,69972u},{35,100u},{39,1u},{46,1u},{68,2u},{69,173555u},{71,6u},{86,1u},{95,42u},{116,12868u},{133,243u},{208,4u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveDeepWoundsRank=uint8_t(rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientAncestralAwakeningTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // spell_sha_ancestral_awakening (spell_proc -51556: family 11, Healing Wave / Lesser Healing Wave 0xC0, Riptide
    // flags[2] 0x10, HEAL, HIT, CRITICAL): 10/20/30 % of the heal cast into 52759, whose script heals the raid member in
    // its 40 yd with the lowest health percentage by it (52752).
    constexpr uint32_t ids[]={51556,51557,51558};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=64||d.talentId!=2061||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,464u},{28,1u},{34,16384u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,9u},{86,1u},{95,4u},{133,3065u},{208,11u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}:rank==2?L{{4,464u},{28,1u},{34,16384u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,19u},{86,1u},{95,4u},{133,3065u},{208,11u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}:L{{4,464u},{10,67108864u},{28,1u},{34,16384u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,29u},{86,1u},{95,4u},{133,3065u},{208,11u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveAncestralAwakeningPct=uint8_t(10*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientScentOfBloodTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Scent of Blood: one PROC_TRIGGER_SPELL per rank (spell_proc -49004: DODGE / PARRY / NORMAL / CRITICAL taken,
    // chance 15) each casting 50421 at the knight - a stack apiece, three at most, 20 s; 50421's own proc (her melee
    // swing) casts 50422 (10 runic power) and spell_dk_scent_of_blood takes a stack.
    constexpr uint32_t ids[]={49004,49508,49509};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=1948||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,464u},{7,67108864u},{28,1u},{34,139944u},{35,15u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{86,1u},{95,42u},{116,50421u},{133,2283u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:rank==2?L{{4,464u},{7,67108864u},{28,1u},{34,139944u},{35,15u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{86,1u},{87,1u},{95,42u},{96,42u},{116,50421u},{117,50421u},{133,2283u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:L{{4,464u},{7,67108864u},{28,1u},{34,139944u},{35,15u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{86,1u},{87,1u},{88,1u},{95,42u},{96,42u},{97,42u},{116,50421u},{117,50421u},{118,50421u},{133,2283u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveScentOfBloodStacks=uint8_t(rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientPainAndSufferingTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Pain and Suffering: PROC_TRIGGER_SPELL (spell_proc -47580: family 6, Mind Flay flags[2] 0x40, HIT) at 33/66/100
    // casts 47948, whose spell_pri_pain_and_suffering_proc refreshes the priest's Shadow Word: Pain (flags[0] 0x8000)
    // on the unit. EFFECT1's DUMMY (spell_pri_pain_and_suffering_dummy never procs) is read only by Shadow Word: Death's
    // backlash.
    constexpr uint32_t ids[]={47580,47581,47582};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=16||d.talentId!=1909||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,192u},{28,1u},{34,65536u},{35,33u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{81,4294967285u},{86,1u},{87,1u},{95,42u},{96,4u},{116,47948u},{125,2u},{126,32785u},{133,2874u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:rank==2?L{{4,192u},{28,1u},{34,65536u},{35,66u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{81,4294967275u},{86,1u},{87,1u},{95,42u},{96,4u},{116,47948u},{125,2u},{126,32785u},{133,2874u},{208,6u},{209,8388608u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:L{{4,192u},{28,1u},{34,65536u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{81,4294967265u},{86,1u},{87,1u},{95,42u},{96,4u},{116,47948u},{125,2u},{126,32785u},{133,2874u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passivePainAndSufferingChance=uint8_t(rank==3?100:33*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientDecimationTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // spell_warl_decimation (spell_proc -63156: family 5, Shadow Bolt 0x1 / Incinerate, Soul Fire flags[1] 0xC0,
    // DAMAGE, HIT, EFFECT1 disabled): the hit unit in AURA_STATE_HEALTHLESS_35_PERCENT casts 63165 / 63167 at the warlock.
    constexpr uint32_t ids[]={63156,63158},children[]={63165,63167};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=256||d.talentId!=2261||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,448u},{7,67108864u},{28,1u},{34,65536u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{76,1u},{80,19u},{81,34u},{82,4294967295u},{86,1u},{87,1u},{95,42u},{96,4u},{110,8u},{116,63165u},{122,67108864u},{126,16384u},{133,184u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:L{{4,448u},{7,67108864u},{28,1u},{34,69632u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{76,1u},{80,39u},{81,34u},{82,4294967295u},{86,1u},{87,1u},{95,42u},{96,4u},{110,8u},{116,63167u},{122,67108864u},{126,16384u},{133,184u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveDecimationChild=children[rank-1];
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientRefundRefreshTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // spell_mage_master_of_elements (spell_proc -29074: Fire / Frost school 20, family 3, HIT, CRITICAL): 10/20/30 %
    // of the spell's base mana cost (ManaCost + ManaCostPercentage of the create mana, no spell mods) back (29077).
    // Everlasting Affliction (spell_proc -47201: family 5, Shadow Bolt / Drain Life / Drain Soul 0x4009, Haunt flags[1]
    // 0x40000, HIT) at 20..100 casts 47422, whose spell_warl_everlasting_affliction refreshes the warlock's Corruption
    // (flags[0] 0x2) on the unit; EFFECT1's SPELLMOD_CRIT_CHANCE stays with the modifier validator.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.talentId==1639) {
        constexpr uint32_t ids[]={29074,29075,29076};
        if(d.allowableClasses!=128||!rank||rank>3||d.id!=ids[rank-1])return false;
        if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,262352u},{7,67108864u},{28,1u},{34,65536u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,9u},{86,1u},{95,4u},{133,1920u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,4u}}:rank==2?L{{4,262352u},{7,67108864u},{28,1u},{34,65536u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,19u},{86,1u},{95,4u},{133,1920u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,4u}}:L{{4,262352u},{7,67108864u},{28,1u},{34,65536u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,29u},{86,1u},{95,4u},{133,1920u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,4u}}))return false;
        d.passiveCastModifiers={};
        d.passiveMasterOfElementsPct=uint8_t(10*rank);
    } else if(d.talentId==1876) {
        constexpr uint32_t ids[]={47201,47202,47203,47204,47205};
        if(d.allowableClasses!=256||!rank||rank>5||d.id!=ids[rank-1])return false;
        if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,192u},{28,1u},{34,65536u},{35,20u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{86,1u},{87,1u},{95,42u},{96,107u},{111,24u},{116,47422u},{126,273u},{133,3169u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:rank==2?L{{4,192u},{28,1u},{34,65536u},{35,40u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{81,1u},{86,1u},{87,1u},{95,42u},{96,107u},{111,24u},{116,47422u},{126,257u},{133,3169u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:rank==3?L{{4,192u},{28,1u},{34,65536u},{35,60u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{81,2u},{86,1u},{87,1u},{95,42u},{96,107u},{111,24u},{116,47422u},{126,257u},{133,3169u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:rank==4?L{{4,192u},{28,1u},{34,65536u},{35,80u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{81,3u},{86,1u},{87,1u},{95,42u},{96,107u},{111,24u},{116,47422u},{126,257u},{133,3169u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:L{{4,192u},{28,1u},{34,65536u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{81,4u},{86,1u},{87,1u},{95,42u},{96,107u},{111,24u},{116,47422u},{126,257u},{133,3169u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
        d.passiveEverlastingAfflictionChance=uint8_t(20*rank);
    } else return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientMiseryTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Misery: PROC_TRIGGER_SPELL (spell_proc -33191: family 6, Shadow Word: Pain 0x8000, Vampiric Touch flags[1]
    // 0x400, Mind Flay flags[2] 0x40, HIT) casts 33196 / 33197 / 33198 (MOD_ATTACKER_SPELL_HIT_CHANCE +1/2/3) at the
    // unit; EFFECT2's spell modifier stays with the modifier validator.
    constexpr uint32_t ids[]={33191,33192,33193},children[]={33196,33197,33198};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=16||d.talentId!=1816||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,464u},{28,1u},{34,65536u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{73,6u},{74,1u},{76,1u},{80,99u},{82,4u},{86,1u},{88,1u},{95,42u},{97,108u},{112,24u},{116,33196u},{122,9469952u},{125,8421376u},{126,1024u},{128,8396800u},{129,524288u},{133,2211u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:rank==2?L{{4,464u},{28,1u},{34,65536u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{73,6u},{74,1u},{76,1u},{80,99u},{82,9u},{86,1u},{88,1u},{95,42u},{97,108u},{112,24u},{116,33197u},{122,9469952u},{125,8421376u},{126,1024u},{128,8396800u},{129,524288u},{133,2211u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:L{{4,464u},{28,1u},{34,65536u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{73,6u},{74,1u},{76,1u},{80,99u},{82,14u},{86,1u},{88,1u},{95,42u},{97,108u},{112,24u},{116,33198u},{122,9469952u},{125,8421376u},{126,1024u},{128,8396800u},{129,524288u},{133,2211u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveMiseryChild=children[rank-1];
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedBlizzardTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // spell_mage_imp_blizzard: the OVERRIDE_CLASS_SCRIPTS aura (836 / 988 / 989) procs on Blizzard's damage
    // (spell_proc -11185: family 3, 0x80, HIT) and casts the rank's Chilled (12484 / 12485 / 12486) at the unit.
    constexpr uint32_t ids[]={11185,12487,12488},children[]={12484,12485,12486};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=128||d.talentId!=63||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,464u},{28,1u},{35,101u},{39,1u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{86,1u},{95,112u},{107,128u},{110,836u},{122,128u},{133,285u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:rank==2?L{{4,464u},{28,1u},{35,101u},{39,1u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{86,1u},{95,112u},{107,128u},{110,988u},{122,128u},{133,285u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:L{{4,464u},{28,1u},{35,101u},{39,1u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{86,1u},{95,112u},{107,128u},{110,989u},{122,128u},{133,285u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveBlizzardChill=children[rank-1];
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientCryptFeverTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Crypt Fever: the OVERRIDE_CLASS_SCRIPTS 7282 Aura::HandleAuraSpecificMods reads when the knight's Frost Fever or
    // Blood Plague (flags[2] 0x2) lands on another unit - the rank's 50508 / 50509 / 50510 is cast at it.
    constexpr uint32_t ids[]={49032,49631,49632},children[]={50508,50509,50510};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=1962||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,112u},{110,7282u},{123,2048u},{133,264u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,8u}}:rank==2?L{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,112u},{110,7282u},{123,2048u},{133,264u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,8u}}:L{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,4294967295u},{81,4294967295u},{86,1u},{95,112u},{110,7282u},{123,2048u},{133,264u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,8u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveCryptFeverChild=children[rank-1];
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientRevitalizeTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // spell_dru_revitalize (spell_proc -48539: family 7, Rejuvenation 0x10 / Wild Growth flags[1] 0x4000000, periodic,
    // HEAL, HIT): the OVERRIDE_CLASS_SCRIPTS amount 5/10/15 is the chance; the healed unit's power decides the energize -
    // 48542 one mana, 48541 4 rage, 48540 8 energy, 48543 16 runic power. EFFECT1's modifier stays with the validator.
    constexpr uint32_t ids[]={48539,48544,48545};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1024||d.talentId!=1929||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,192u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,4u},{81,4u},{86,1u},{87,1u},{95,112u},{96,107u},{110,7010u},{111,12u},{122,16u},{126,67108864u},{133,2862u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:rank==2?L{{4,192u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,9u},{81,9u},{86,1u},{87,1u},{95,112u},{96,107u},{110,7011u},{111,12u},{122,16u},{126,67108864u},{133,2862u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:L{{4,192u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,14u},{81,14u},{86,1u},{87,1u},{95,112u},{96,107u},{110,7012u},{111,12u},{122,16u},{126,67108864u},{133,2862u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveRevitalizeChance=uint8_t(5*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientPeriodicCritTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // SPELL_AURA_ABILITY_PERIODIC_CRIT on a talent: Pandemic (Corruption 0x2, Unstable Affliction flags[1] 0x100;
    // EFFECT1's SPELLMOD_CRIT_DAMAGE_BONUS stays with the modifier validator) and Primal Gore (Rip 0x800000, Lacerate
    // flags[1] 0x100) - the periodic damage of the masked spells rolls the caster's spell critical chance.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    if(d.talentRank!=1)return false;
    if(d.talentId==2245) {
        if(d.allowableClasses!=256||d.id!=58435||!warriorProgressionSourceMatches(t,row,d.id,L{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,99u},{81,99u},{86,1u},{87,1u},{95,286u},{96,108u},{110,12u},{111,15u},{122,2u},{123,256u},{125,2u},{126,262400u},{133,2042u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}))return false;
        d.periodicCritFamily=5;d.periodicCritMask={2u,256u,0u};
    } else if(d.talentId==2266) {
        if(d.allowableClasses!=1024||d.id!=63503||!warriorProgressionSourceMatches(t,row,d.id,L{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,32u},{86,1u},{95,286u},{110,12u},{122,8388608u},{123,256u},{127,256u},{133,262u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}))return false;
        d.passiveCastModifiers={};
        d.periodicCritFamily=7;d.periodicCritMask={8388608u,256u,0u};
    } else return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientFrostbiteTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Frostbite: SPELL_AURA_ADD_TARGET_TRIGGER (Spell::PrepareTriggersExecutedOnHit) - Frostbolt 0x20, Cone of Cold
    // 0x200, Chilled 0x100000 and Frostfire Bolt flags[1] 0x1000 that hit a unit roll the amount 5/10/15 % for 12494's
    // 5 s root at it.
    constexpr uint32_t ids[]={11071,12496,12497};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=128||d.talentId!=38||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,464u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,4u},{81,4294967295u},{86,1u},{95,109u},{116,12494u},{122,1049120u},{123,4096u},{126,4096u},{133,119u},{208,3u},{210,512u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,16u}}:rank==2?L{{4,464u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,9u},{81,4294967295u},{86,1u},{95,109u},{116,12494u},{122,1049120u},{123,4096u},{126,4096u},{133,119u},{208,3u},{210,512u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,16u}}:L{{4,464u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,14u},{81,4294967295u},{86,1u},{95,109u},{116,12494u},{122,1049120u},{123,4096u},{126,4096u},{133,119u},{208,3u},{210,512u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,16u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveFrostbiteChance=uint8_t(5*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientShadowWeavingTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Shadow Weaving: SPELL_AURA_ADD_TARGET_TRIGGER - the priest's spells of flags[0] 0x288a010 / flags[1] 0x80402
    // that hit a unit roll the amount 33/66/100 for 15258 on the priest (2 pct shadow damage done, 15 s, five stacks).
    constexpr uint32_t ids[]={15257,15331,15332};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=16||d.talentId!=461||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,448u},{7,67108864u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,32u},{86,6u},{95,109u},{116,15258u},{122,42508304u},{123,525314u},{133,9u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}}:rank==2?L{{4,448u},{7,67108864u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,65u},{86,6u},{95,109u},{116,15258u},{122,42508304u},{123,525314u},{133,9u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}}:L{{4,448u},{7,67108864u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,99u},{86,6u},{95,109u},{116,15258u},{122,42508304u},{123,525314u},{133,9u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{230,1065353216u},{231,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.passiveCastModifiers={};
    d.passiveShadowWeavingChance=uint8_t(rank==3?100:33*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientGraceTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Grace (spell_proc -47516: priest Flash Heal 0x800 / Greater Heal 0x1000, Penance flags[1] 0x10000, a hit,
    // PROC_ATTR_TRIGGERED_CAN_PROC): the DBC chance 50/100 casts 47930 at the healed unit.
    constexpr uint32_t ids[]={47516,47517};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=16||d.talentId!=1901||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,448u},{28,1u},{34,16384u},{35,50u},{46,1u},{49,3u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{81,4294967295u},{86,21u},{95,42u},{116,47930u},{122,6144u},{123,65536u},{133,2819u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}}:L{{4,448u},{28,1u},{34,16384u},{35,100u},{46,1u},{49,3u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,1u},{81,4294967295u},{86,21u},{95,42u},{116,47930u},{122,6144u},{123,65536u},{133,2819u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveGraceChance=uint8_t(50*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientInfusionOfLightTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // spell_pal_infusion_of_light (spell_proc -53569: paladin flags[0] 0x40200000 / flags[1] 0x10000, damage or
    // heal, a hit): a critical Holy Shock casts 53672 / 54149 on the paladin; a Flash of Light heal at a holder of
    // Sacred Shield casts 66922 there instead, EFFECT2 (50 / 100) of the heal over its duration.
    constexpr uint32_t ids[]={53569,53576},children[]={53672,54149};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=2||d.talentId!=2193||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,464u},{28,1u},{34,81920u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{76,1u},{80,11u},{82,49u},{86,1u},{95,42u},{110,5u},{116,53672u},{122,8388608u},{133,3021u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}}:L{{4,464u},{28,1u},{34,81920u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{76,1u},{80,23u},{82,99u},{86,1u},{95,42u},{110,5u},{116,54149u},{122,8388608u},{133,3021u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveInfusionChild=children[rank-1];d.passiveInfusionHotPct=uint8_t(50*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientFingersOfFrostTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Fingers of Frost: spell_proc 44543 / 44545 (mage 0x100220 / flags[1] 0x1000, SpellPhaseMask CAST,
    // PROC_ATTR_TRIGGERED_CAN_PROC, chance 7 / 15) -> 44544 on the mage with 74396's two charges.
    constexpr uint32_t ids[]={44543,44545};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=128||d.talentId!=1853||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?L{{4,262352u},{7,67108864u},{28,1u},{34,65536u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,6u},{86,1u},{95,42u},{116,44544u},{133,2947u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}:L{{4,262352u},{7,67108864u},{28,1u},{34,65536u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,14u},{86,1u},{95,42u},{116,44544u},{133,2947u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveFingersOfFrostChance=uint8_t(rank==1?7:15);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientMissileBarrageTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Missile Barrage: spell_proc -44404 (mage 0x20000021 / flags[1] 0x9000, DAMAGE, HIT) at the DBC chance
    // 8-40; spell_mage_missile_barrage keeps Arcane Blast's whole and halves the rest's - 44401 on the mage.
    constexpr uint32_t ids[]={44404,54486,54488,54489,54490};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=128||d.talentId!=2209||!rank||rank>5||d.id!=ids[rank-1])return false;
    static const L pins[]={L{{4,464u},{28,1u},{34,65536u},{35,8u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{116,44401u},{133,3261u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},L{{4,464u},{28,1u},{34,65536u},{35,16u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{116,44401u},{133,3261u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},L{{4,464u},{28,1u},{34,65536u},{35,24u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{116,44401u},{133,3261u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},L{{4,464u},{28,1u},{34,65536u},{35,32u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{116,44401u},{133,3261u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},L{{4,464u},{28,1u},{34,65536u},{35,40u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{116,44401u},{133,3261u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveMissileBarrageChance=uint8_t(8*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientExposeWeaknessTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Expose Weakness: spell_proc -34500 (SpellTypeMask DAMAGE, HIT, HitMask CRITICAL; DBC ProcFlags 0x40140 =
    // ranged auto attacks, ranged-class spells and periodic damage) 33/66/100 -> 34501 on the hunter.
    constexpr uint32_t ids[]={34500,34502,34503};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=4||d.talentId!=1812||!rank||rank>3||d.id!=ids[rank-1])return false;
    static const L pins[]={L{{4,448u},{6,4u},{7,67108864u},{28,1u},{34,262464u},{35,33u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{116,34501u},{133,2112u},{208,9u},{214,2u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,64u},{229,1065353216u},{230,1065353216u},{231,1065353216u}},L{{4,448u},{6,4u},{7,67108864u},{28,1u},{34,262464u},{35,66u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{116,34501u},{133,2112u},{208,9u},{214,2u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,64u},{229,1065353216u},{230,1065353216u},{231,1065353216u}},L{{4,448u},{6,4u},{7,67108864u},{28,1u},{34,262464u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{116,34501u},{133,2112u},{208,9u},{214,2u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,64u},{229,1065353216u},{230,1065353216u},{231,1065353216u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveExposeWeaknessChance=uint8_t(rank==3?100:33*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientOwlkinFrenzyTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Owlkin Frenzy (Stances: Moonkin Form; no spell_proc row - the DBC ProcFlags 0x202a8 of damage taken from
    // melee, ranged and spells, the generated row's HitMask NORMAL | CRITICAL) 5/10/15 -> 48391 on the druid.
    constexpr uint32_t ids[]={48389,48392,48393};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1024||d.talentId!=1913||!rank||rank>3||d.id!=ids[rank-1])return false;
    static const L pins[]={L{{4,262352u},{8,524288u},{12,1073741824u},{28,1u},{34,131752u},{35,5u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{116,48391u},{122,4194325u},{133,2853u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},L{{4,262352u},{8,524288u},{12,1073741824u},{28,1u},{34,131752u},{35,10u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{116,48391u},{122,4194325u},{133,2853u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},L{{4,262352u},{8,524288u},{12,1073741824u},{28,1u},{34,131752u},{35,15u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{116,48391u},{122,4194325u},{133,2853u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveOwlkinFrenzyChance=uint8_t(5*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientDivineAegisTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // spell_pri_divine_aegis (spell_proc -47509: HEAL, HIT, HitMask CRITICAL; DBC ProcFlags 0x4000): a critical
    // heal casts 47753 at the healed unit, the amount 10/20/30 pct of the heal plus a held 47753, at most level x 125.
    constexpr uint32_t ids[]={47509,47511,47515};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=16||d.talentId!=1895||!rank||rank>3||d.id!=ids[rank-1])return false;
    static const L pins[]={L{{4,448u},{7,67108864u},{14,134217728u},{28,1u},{34,16384u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,9u},{86,1u},{95,4u},{133,2820u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},L{{4,448u},{7,67108864u},{14,134217728u},{28,1u},{34,16384u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,19u},{86,1u},{95,4u},{133,2820u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},L{{4,448u},{7,67108864u},{14,134217728u},{28,1u},{34,17408u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,29u},{86,1u},{95,4u},{133,2820u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveDivineAegisPct=uint8_t(10*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientLivingSeedTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // spell_dru_living_seed (spell_proc -48496: druid flags 96 / 0x2000002, HIT, HitMask CRITICAL) 33/66/100:
    // a critical heal casts 48504 at the healed unit holding 30 pct of the heal.
    constexpr uint32_t ids[]={48496,48499,48500};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1024||d.talentId!=1922||!rank||rank>3||d.id!=ids[rank-1])return false;
    static const L pins[]={L{{4,448u},{14,134217728u},{28,1u},{34,16384u},{35,33u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,29u},{86,1u},{95,4u},{133,2860u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},L{{4,448u},{14,134217728u},{28,1u},{34,16384u},{35,66u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,29u},{86,1u},{95,4u},{133,2860u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},L{{4,448u},{14,134217728u},{28,1u},{34,16384u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,29u},{86,1u},{95,4u},{133,2860u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveLivingSeedChance=uint8_t(rank==3?100:33*rank);d.passiveLivingSeedPct=30;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientRapidRecuperationTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // spell_hun_rapid_recuperation_trigger (spell_proc -53228: hunter 0x20 / flags[1] 0x1000000, NO_DMG_HEAL, HIT):
    // Rapid Fire casts EFFECT0's 53230 / 54227, Rapid Killing the rank's 56654 / 58882, both on the hunter.
    constexpr uint32_t ids[]={53228,53232};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=4||d.talentId!=2131||!rank||rank>2||d.id!=ids[rank-1])return false;
    static const L pins[]={L{{4,208u},{28,1u},{34,17408u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,1u},{86,1u},{87,1u},{95,42u},{96,4u},{110,1u},{116,53230u},{122,4096u},{125,8192u},{133,3560u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},L{{4,208u},{28,1u},{34,17408u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{81,1u},{86,1u},{87,1u},{95,42u},{96,4u},{110,1u},{116,54227u},{122,4096u},{125,8192u},{133,3560u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveRapidFireManaAura=rank==1?53230u:54227u;d.passiveRapidKillingManaAura=rank==1?56654u:58882u;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientBlessedLifeTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Blessed Life: PROC_TRIGGER_SPELL of 31934 (TAKEN_DAMAGE 4/7/10 pct), a spell the client data does not hold
    // and no script supplies - Unit::HandleProcTriggerSpellAuraProc finds no triggered spell and does nothing.
    constexpr uint32_t ids[]={31828,31829,31830};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=2||d.talentId!=1744||!rank||rank>3||d.id!=ids[rank-1])return false;
    static const L pins[]={L{{4,464u},{28,1u},{34,1048576u},{35,4u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{116,31934u},{122,4128u},{126,2u},{133,2137u},{208,10u},{216,1065353216u},{217,1065353216u},{225,1u},{231,1065353216u}},L{{4,464u},{28,1u},{34,1048576u},{35,7u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{116,31934u},{122,4128u},{126,2u},{133,2137u},{208,10u},{216,1065353216u},{217,1065353216u},{225,1u},{231,1065353216u}},L{{4,464u},{28,1u},{34,1048576u},{35,10u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{116,31934u},{122,4128u},{126,2u},{133,2137u},{208,10u},{216,1065353216u},{217,1065353216u},{225,1u},{231,1065353216u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t)||Tables::lookup(t.spellIndex,31934)>=0)return false;
    d.proc={};d.passiveCastModifiers={};
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientNetherProtectionTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // spell_warl_nether_protection (spell_proc -30299: SchoolMask 126; DBC ProcFlags TAKEN_SPELL_MAGIC_DMG_CLASS_NEG)
    // 10/20/30: the first school of the damage casts its child - holy 54370, fire 54371, nature 54375, frost 54372,
    // shadow 54374, arcane 54373 - on the warlock.
    constexpr uint32_t ids[]={30299,30301,30302};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=256||d.talentId!=1679||!rank||rank>3||d.id!=ids[rank-1])return false;
    static const L pins[]={L{{4,464u},{8,524288u},{28,1u},{34,131072u},{35,10u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{86,1u},{95,42u},{116,1206u},{122,997u},{133,1985u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}},L{{4,464u},{8,524288u},{28,1u},{34,131072u},{35,20u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{116,1206u},{122,997u},{133,1985u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}},L{{4,464u},{8,524288u},{28,1u},{34,131072u},{35,30u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{116,1206u},{122,997u},{133,1985u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveNetherProtectionChance=uint8_t(10*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientAcclimationTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // spell_dk_acclimation (spell_proc -49200: SchoolMask 126, DAMAGE; DBC ProcFlags TAKEN_SPELL_MAGIC_DMG_CLASS_NEG)
    // 10/20/30: the first school of the damage casts its child (+50 resistance, three stacks) - holy 50490, fire 50362,
    // nature 50488, frost 50485, shadow 50489, arcane 50486.
    constexpr uint32_t ids[]={49200,50151,50152};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=1997||!rank||rank>3||d.id!=ids[rank-1])return false;
    static const L pins[]={L{{4,464u},{7,67108864u},{28,1u},{34,131072u},{35,10u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967195u},{86,1u},{87,1u},{95,42u},{110,10u},{116,1206u},{122,3u},{126,536870912u},{133,1930u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},L{{4,464u},{7,67108864u},{28,1u},{34,131072u},{35,20u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,99u},{81,4294967295u},{86,1u},{87,1u},{95,42u},{110,10u},{116,1206u},{122,3u},{126,536870912u},{133,1930u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},L{{4,464u},{7,67108864u},{28,1u},{34,131072u},{35,30u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,99u},{81,4294967295u},{86,1u},{87,1u},{95,42u},{110,10u},{116,1206u},{122,3u},{126,536870912u},{133,1930u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveAcclimationChance=uint8_t(10*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientReflectiveShieldTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Reflective Shield: the DUMMY spell_pri_power_word_shield_aura::ReflectDamage reads on the shield's owner -
    // 22/45 pct of what the Power Word: Shield absorbed is cast back at the attacker as 33619's holy damage.
    constexpr uint32_t ids[]={33201,33202};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=16||d.talentId!=2268||!rank||rank>2||d.id!=ids[rank-1])return false;
    static const L pins[]={L{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,21u},{86,1u},{95,4u},{110,5065u},{122,1u},{133,566u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},L{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,44u},{86,1u},{95,4u},{110,5064u},{122,1u},{133,566u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveReflectiveShieldPct=uint8_t(rank==1?22:45);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientIncantersAbsorptionTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Incanter's Absorption: the DUMMY spell_mage_incanters_absorbtion_base_AuraScript::Trigger reads after the
    // mage's Fire / Frost Ward, Ice Barrier or Mana Shield absorbed - 5/10/15 pct of it as 44413's spell damage, a held
    // 44413 adding its amount x the duration left / the maximum, refreshed.
    constexpr uint32_t ids[]={44394,44395,44396};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=128||d.talentId!=1844||!rank||rank>3||d.id!=ids[rank-1])return false;
    static const L pins[]={L{{4,464u},{7,67108864u},{8,524288u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4u},{86,1u},{95,4u},{116,44413u},{133,2941u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},L{{4,464u},{7,67108864u},{8,524288u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,9u},{86,1u},{95,4u},{133,2941u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},L{{4,464u},{7,67108864u},{8,524288u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,14u},{86,1u},{95,4u},{133,2941u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveIncantersAbsorptionPct=uint8_t(5*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientShatteredBarrierTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Shattered Barrier: the DUMMY (icon 2945) Aura::HandleAuraSpecificMods reads when damage takes the mage's Ice Barrier
    // (AURA_REMOVE_BY_ENEMY_SPELL, the absorb spent) - its ProcChance 50/100 casts 55080 (an 8 s root within 10 yd).
    constexpr uint32_t ids[]={44745,54787};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=128||d.talentId!=2214||!rank||rank>2||d.id!=ids[rank-1])return false;
    static const L pins[]={L{{4,464u},{28,1u},{35,50u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,4u},{110,1u},{133,2945u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,16u}},L{{4,464u},{28,1u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,4u},{110,1u},{133,2945u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,16u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveShatteredBarrierChance=uint8_t(50*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientRaptureTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Rapture: the DUMMYs Aura::HandleAuraSpecificMods reads when damage spends the priest's Power Word: Shield
    // (AURA_REMOVE_BY_ENEMY_SPELL) - 47755 gives the priest EFFECT0's 2 pct of the maximum mana (-0.5 rank 1, +0.5 rank 3)
    // once per 12 s (the rank's spell cooldown, a bubble within its first 0.5 s still counting), and EFFECT1's 33/66/100
    // chance gives the shielded unit 2 pct mana (63654), 8 rage (63653), 16 energy (63655) or 32 runic power (63652).
    constexpr uint32_t ids[]={47535,47536,47537};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=16||d.talentId!=1896||!rank||rank>3||d.id!=ids[rank-1])return false;
    static const L pins[]={L{{4,448u},{7,67108864u},{8,524288u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,1u},{81,32u},{86,1u},{87,1u},{95,4u},{96,4u},{122,64u},{125,1u},{126,16777216u},{133,2894u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}},L{{4,448u},{7,67108864u},{8,524288u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,1u},{81,65u},{86,1u},{87,1u},{95,4u},{96,4u},{122,64u},{125,1u},{126,16777216u},{133,2894u},{208,6u},{209,6144u},{210,65536u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}},L{{4,448u},{7,67108864u},{8,524288u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,1u},{81,99u},{86,1u},{87,1u},{95,4u},{96,4u},{122,64u},{125,1u},{126,16777216u},{133,2894u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveRaptureManaTenthsPct=uint8_t(rank==1?15:rank==2?20:25);d.passiveRaptureTargetChance=uint8_t(rank==3?100:33*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientCheatDeathTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Cheat Death: spell_rog_cheat_death's unlimited SCHOOL_ABSORB - a hit at least the rogue's health, outside the
    // 60 s cooldown of 31231 and within EFFECT0's 33/66/100 chance, casts Cheating Death (45182) and is absorbed down to
    // 10 pct of the maximum health (all of it at or below that).
    constexpr uint32_t ids[]={31228,31229,31230};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=8||d.talentId!=1722||!rank||rank>3||d.id!=ids[rank-1])return false;
    static const L pins[]={L{{4,464u},{7,524288u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,32u},{86,1u},{95,69u},{110,127u},{133,2109u},{208,8u},{210,1024u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},L{{4,464u},{7,524288u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,65u},{86,1u},{95,69u},{110,127u},{133,2109u},{208,8u},{210,1024u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},L{{4,464u},{7,524288u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,99u},{86,1u},{95,69u},{110,127u},{133,2109u},{208,8u},{210,1024u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveCheatDeathChance=uint8_t(rank==3?100:33*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientArdentDefenderTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Ardent Defender: spell_pal_ardent_defender's unlimited SCHOOL_ABSORB - EFFECT0's 7/13/20 pct of the part of a
    // hit below 35 pct health (all of it already below), and a killing hit absorbed whole while 66233 is absent: 66235
    // heals EFFECT1's 10/20/30 pct of the maximum health, scaled by the defense skill up to level x 5 + 140.
    constexpr uint32_t ids[]={31850,31851,31852};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=2||d.talentId!=1751||!rank||rank>3||d.id!=ids[rank-1])return false;
    static const L pins[]={L{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,6u},{81,9u},{86,1u},{87,1u},{95,69u},{96,4u},{110,127u},{122,4194304u},{125,4194304u},{133,2135u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}},L{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,12u},{81,19u},{86,1u},{87,1u},{95,69u},{96,4u},{110,127u},{122,4194304u},{125,4194304u},{133,2135u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}},L{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,19u},{81,29u},{86,1u},{87,1u},{95,69u},{96,4u},{110,127u},{122,4194304u},{125,4194304u},{133,2135u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveArdentDefenderPct=uint8_t(rank==1?7:rank==2?13:20);d.passiveArdentDefenderHealPct=uint8_t(10*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientArcanePotencyTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Arcane Potency: spell_mage_arcane_potency - Clearcasting (icon 212) landing or Presence of Mind (icon 139) cast
    // gives the mage 57529 / 57531, MOD_SPELL_CRIT_CHANCE +15/+30 until a spell of its spell_proc mask spends the charge.
    constexpr uint32_t ids[]={31571,31572};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=128||d.talentId!=1725||!rank||rank>2||d.id!=ids[rank-1])return false;
    static const L pins[]={L{{4,464u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,14u},{86,1u},{95,4u},{110,12u},{123,34u},{125,2099200u},{133,2120u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},L{{4,464u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,29u},{86,1u},{95,4u},{110,12u},{123,34u},{125,2099200u},{133,2120u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveArcanePotencyChild=rank==1?57529u:57531u;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImpactTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Impact: PROC_TRIGGER_SPELL 64343 - spell_proc (-11103) SpellTypeMask DAMAGE at HIT on the DBC's
    // DONE_SPELL_MAGIC_DMG_CLASS_NEG, ProcChance 4/7/10; 64343's one charge (spell_proc: mage flags[0] 0x2, Fire Blast)
    // casts the 2 s stun 12355 on the Fire Blast's target.
    constexpr uint32_t ids[]={11103,12357,12358};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=128||d.talentId!=30||!rank||rank>3||d.id!=ids[rank-1])return false;
    static const L pins[]={L{{4,464u},{5,136u},{7,67108864u},{28,1u},{34,65536u},{35,4u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{116,64343u},{133,45u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,4u}},L{{4,464u},{5,136u},{7,67108864u},{28,1u},{34,65536u},{35,7u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{116,64343u},{133,45u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,4u}},L{{4,464u},{5,136u},{7,67108864u},{28,1u},{34,65536u},{35,10u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{116,64343u},{133,45u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,4u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveImpactChance=uint8_t(rank==1?4:rank==2?7:10);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientKillingMachineTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Killing Machine: PROC_TRIGGER_SPELL 51124 on DONE_MELEE_AUTO_ATTACK, never the off-hand
    // (spell_gen_no_offhand_proc). spell_proc holds only rank 1 (51123: ProcsPerMinute 1); ranks 2-5 take
    // SpellMgr's generated entry, the DBC's ProcChance 100.
    constexpr uint32_t ids[]={51123,51127,51128,51129,51130};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=2044||!rank||rank>5||d.id!=ids[rank-1])return false;
    static const L pins[]={L{{4,464u},{7,67108864u},{28,1u},{34,4u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{86,1u},{95,42u},{116,51124u},{133,2702u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},L{{4,464u},{7,67108864u},{28,1u},{34,4u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{86,1u},{95,42u},{116,51124u},{133,2702u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},L{{4,464u},{7,67108864u},{28,1u},{34,4u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{86,1u},{95,42u},{116,51124u},{133,2702u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},L{{4,464u},{7,67108864u},{28,1u},{34,4u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{86,1u},{95,42u},{116,51124u},{133,2702u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},L{{4,464u},{7,67108864u},{28,1u},{34,4u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{86,1u},{95,42u},{116,51124u},{133,2702u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    if(rank==1)d.passiveKillingMachinePpm=1;else d.passiveKillingMachineChance=100;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientPiercingShotsTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Piercing Shots: spell_hun_piercing_shots - spell_proc (-53234: hunter 0x20000/0x1/0x1, HIT, CRITICAL) on a
    // critical Aimed, Steady or Chimera Shot: 10/20/30 pct of the damage over 63468's ticks
    // (CastDelayedSpellWithPeriodicAmount: the running bleed's remainder carried in).
    constexpr uint32_t ids[]={53234,53237,53238};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=4||d.talentId!=2130||!rank||rank>3||d.id!=ids[rank-1])return false;
    static const L pins[]={L{{4,464u},{28,1u},{34,256u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,9u},{86,1u},{95,42u},{110,13u},{122,131072u},{123,1u},{125,8192u},{133,3247u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},L{{4,464u},{28,1u},{34,256u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,19u},{86,1u},{95,42u},{110,13u},{122,131072u},{123,1u},{125,8192u},{133,3247u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},L{{4,464u},{28,1u},{34,256u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,29u},{86,1u},{95,42u},{110,13u},{122,131072u},{123,1u},{125,8192u},{133,3247u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passivePiercingShotsPct=uint8_t(10*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientSacredCleansingTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Sacred Cleansing: PROC_TRIGGER_SPELL 53659 - spell_proc (-53551: paladin flags[0] 0x1000, Cleanse, HIT) at
    // ProcChance 10/20/30; 53659 gives the cleansed ally 10 s of MOD_DEBUFF_RESISTANCE +30 on disease, magic and poison.
    constexpr uint32_t ids[]={53551,53552,53553};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=2||d.talentId!=2190||!rank||rank>3||d.id!=ids[rank-1])return false;
    static const L pins[]={L{{4,464u},{28,1u},{34,16384u},{35,10u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{110,7u},{116,53659u},{122,2149580800u},{123,65536u},{133,3019u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}},L{{4,464u},{28,1u},{34,16384u},{35,20u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{110,7u},{116,53659u},{122,2149580800u},{123,65536u},{133,3019u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}},L{{4,464u},{28,1u},{34,16384u},{35,30u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{110,7u},{116,53659u},{122,2149580800u},{123,65536u},{133,3019u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveSacredCleansingChance=uint8_t(10*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientBorrowedTimeTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Borrowed Time: EFFECT0 PROC_TRIGGER_SPELL of the rank's 59887-59891 - spell_proc (-52795: priest
    // flags[0] 0x1, Power Word: Shield, HIT); EFFECT1 the DUMMY (icon 2899) spell_pri_power_word_shield adds,
    // CalculatePct(1, 8/16/24/32/40), to the shield's 0.8068 spell power coefficient.
    constexpr uint32_t ids[]={52795,52797,52798,52799,52800};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=16||d.talentId!=1202||!rank||rank>5||d.id!=ids[rank-1])return false;
    static const L pins[]={L{{4,464u},{28,1u},{34,16384u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,4u},{81,7u},{86,1u},{87,1u},{95,42u},{96,4u},{110,21u},{111,24u},{116,59887u},{122,1u},{125,1u},{133,2899u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{230,1065353216u},{231,1065353216u}},L{{4,464u},{28,1u},{34,16384u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,9u},{81,15u},{86,1u},{87,1u},{95,42u},{96,4u},{110,21u},{111,24u},{116,59888u},{122,1u},{125,1u},{133,2899u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{230,1065353216u},{231,1065353216u}},L{{4,464u},{28,1u},{34,16384u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,14u},{81,23u},{86,1u},{87,1u},{95,42u},{96,4u},{110,21u},{111,24u},{116,59889u},{122,1u},{125,1u},{133,2899u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{230,1065353216u},{231,1065353216u}},L{{4,464u},{28,1u},{34,16384u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,19u},{81,31u},{86,1u},{87,1u},{95,42u},{96,4u},{110,21u},{111,24u},{116,59890u},{122,1u},{125,1u},{133,2899u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{230,1065353216u},{231,1065353216u}},L{{4,464u},{28,1u},{34,16384u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,24u},{81,39u},{86,1u},{87,1u},{95,42u},{96,4u},{110,21u},{111,24u},{116,59891u},{122,1u},{125,1u},{133,2899u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{230,1065353216u},{231,1065353216u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveBorrowedTimeChild=59886u+rank;d.passiveBorrowedTimeShieldPct=uint8_t(8*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientBurnoutTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Burnout: EFFECT0 ADD_PCT_MODIFIER CRIT_DAMAGE_BONUS +10..+50 on the mage's spells; EFFECT1 the DUMMY
    // spell_mage_burnout reads - spell_proc (-44449: mage 0x20E1D077/0x19048, HIT, CRITICAL) burns 44450's
    // CalculatePct(CalcPowerCost, 1..5) of the mage's mana.
    constexpr uint32_t ids[]={44449,44469,44470,44471,44472};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=128||d.talentId!=1851||!rank||rank>5||d.id!=ids[rank-1])return false;
    static const L pins[]={L{{4,262352u},{7,67633152u},{28,1u},{34,327680u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,9u},{86,1u},{87,1u},{95,108u},{96,4u},{110,15u},{122,551686903u},{123,233544u},{128,262144u},{133,2998u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,4u}},L{{4,262352u},{7,67633152u},{28,1u},{34,327680u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,19u},{81,1u},{86,1u},{87,1u},{95,108u},{96,4u},{110,15u},{122,551686903u},{123,233544u},{128,262144u},{133,2998u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,4u}},L{{4,262352u},{7,67633152u},{28,1u},{34,327680u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,29u},{81,2u},{86,1u},{87,1u},{95,108u},{96,4u},{110,15u},{122,551686903u},{123,233544u},{128,262144u},{133,2998u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,4u}},L{{4,262352u},{7,67633152u},{28,1u},{34,327680u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,39u},{81,3u},{86,1u},{87,1u},{95,108u},{96,4u},{110,15u},{122,551686903u},{123,233544u},{128,262144u},{133,2998u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,4u}},L{{4,262352u},{7,67633152u},{28,1u},{34,327680u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,49u},{81,4u},{86,1u},{87,1u},{95,108u},{96,4u},{110,15u},{122,551686903u},{123,233544u},{128,262144u},{133,2998u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,4u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    auto& crit=d.passiveCastModifiers[0];crit.operation=15;crit.percentage=true;crit.active=true;crit.amount=int32_t(10*rank);crit.mask={551686903u,233544u,0u};
    d.passiveBurnoutManaPct=uint8_t(rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientEmpoweredFireTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Empowered Fire: ADD_FLAT_MODIFIER SPELL_BONUS_DAMAGE +5/+10/+15 on Fireball, Frostfire Bolt and Pyroblast;
    // spell_mage_empowered_fire - spell_proc (-31656: fire, mage flags[0] 0x8000000, HIT) on the DBC's DONE_PERIODIC
    // at ProcChance 33/67/100, Ignite's tick alone: 67545 gives CalculatePct(GetCreateMana, 2) mana.
    constexpr uint32_t ids[]={31656,31657,31658};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=128||d.talentId!=1734||!rank||rank>3||d.id!=ids[rank-1])return false;
    static const L pins[]={L{{4,262352u},{28,1u},{34,262144u},{35,33u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4u},{86,1u},{95,107u},{110,24u},{122,4194305u},{123,4096u},{128,262144u},{133,185u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,4u}},L{{4,262352u},{28,1u},{34,262144u},{35,67u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,9u},{86,1u},{95,107u},{110,24u},{122,4194305u},{123,4096u},{128,262144u},{133,185u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,4u}},L{{4,262352u},{28,1u},{34,262144u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,14u},{86,1u},{95,107u},{110,24u},{122,4194305u},{123,4096u},{128,262144u},{133,185u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,4u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    auto& bonus=d.passiveCastModifiers[0];bonus.operation=24;bonus.percentage=false;bonus.active=true;bonus.amount=int32_t(5*rank);bonus.mask={4194305u,4096u,0u};
    d.passiveEmpoweredFireChance=uint8_t(rank==1?33:rank==2?67:100);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientMaelstromWeaponTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Maelstrom Weapon: PROC_TRIGGER_SPELL 53817 on the DBC's melee ProcFlags (white swings and melee spells,
    // either hand) - spell_proc 51528-51532: SpellTypeMask DAMAGE, HIT, ProcsPerMinute 2/4/6/8/10.
    constexpr uint32_t ids[]={51528,51529,51530,51531,51532};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=64||d.talentId!=2057||!rank||rank>5||d.id!=ids[rank-1])return false;
    static const L pins[]={L{{4,262608u},{28,1u},{34,12582932u},{35,100u},{39,1u},{46,1u},{68,2u},{69,61243u},{71,6u},{74,1u},{75,1u},{76,1u},{80,4294967295u},{81,4294967295u},{82,4294967295u},{86,1u},{95,42u},{116,53817u},{133,3156u},{208,11u},{210,2u},{211,512u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},L{{4,262608u},{28,1u},{34,12582932u},{35,100u},{39,1u},{46,1u},{68,2u},{69,64563u},{71,6u},{74,1u},{75,1u},{76,1u},{80,7u},{81,4294967295u},{82,4294967295u},{86,1u},{95,42u},{116,53817u},{133,3156u},{208,11u},{211,512u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},L{{4,262608u},{28,1u},{34,12582932u},{35,100u},{39,1u},{46,1u},{68,2u},{69,59187u},{71,6u},{74,1u},{75,1u},{76,1u},{81,4294967295u},{82,4294967295u},{86,1u},{95,42u},{116,53817u},{133,3156u},{208,11u},{211,512u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},L{{4,262608u},{28,1u},{34,12582932u},{35,100u},{39,1u},{46,1u},{68,2u},{69,64563u},{71,6u},{74,1u},{75,1u},{76,1u},{81,4294967295u},{82,4294967295u},{86,1u},{95,42u},{116,53817u},{133,3156u},{208,11u},{211,512u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},L{{4,262608u},{7,67108864u},{28,1u},{34,12582932u},{35,100u},{39,1u},{46,1u},{68,2u},{69,64563u},{71,6u},{74,1u},{75,1u},{76,1u},{80,19u},{81,4294967295u},{82,4294967295u},{86,1u},{95,42u},{116,53817u},{133,3156u},{208,11u},{211,512u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveMaelstromPpm=uint8_t(2*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientLightningOverloadTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Lightning Overload: spell_sha_lightning_overload - spell_proc (-30675: shaman flags[0] 0x3, DAMAGE, HIT) at
    // ProcChance 11/22/33, Chain Lightning only a further 33 pct: 45284 / 45297 at the unit with half the damage dealt
    // (a critical one halved again).
    constexpr uint32_t ids[]={30675,30678,30679};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=64||d.talentId!=1686||!rank||rank>3||d.id!=ids[rank-1])return false;
    static const L pins[]={L{{4,464u},{28,1u},{34,65536u},{35,11u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,6u},{86,1u},{95,4u},{122,3u},{125,576u},{133,2018u},{208,11u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},L{{4,464u},{28,1u},{34,65536u},{35,22u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,13u},{86,1u},{95,4u},{122,3u},{125,576u},{133,2018u},{208,11u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},L{{4,464u},{28,1u},{34,65536u},{35,33u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,19u},{86,1u},{95,4u},{122,3u},{125,576u},{133,2018u},{208,11u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveLightningOverloadChance=uint8_t(11*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedBloodPresenceTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Blood Presence: spell_dk_presence - outside Blood Presence 63611 with EFFECT1 the DUMMY's 2/4
    // (no 63611 already held); EFFECT1 ADD_FLAT_MODIFIER EFFECT2 +5/+10 on Blood Presence's zero MOD_HEALING_PCT.
    constexpr uint32_t ids[]={50365,50371};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=1936||!rank||rank>2||d.id!=ids[rank-1])return false;
    static const L pins[]={L{{4,151322688u},{5,2147483648u},{7,65536u},{8,2097152u},{28,1u},{34,332116u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,1u},{81,4u},{86,1u},{87,1u},{95,4u},{96,107u},{111,12u},{125,8388608u},{133,2636u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},L{{4,151322688u},{5,2147483648u},{7,65536u},{8,2097152u},{28,1u},{34,332116u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,3u},{81,9u},{86,1u},{87,1u},{95,4u},{96,107u},{111,12u},{125,8388608u},{133,2636u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    auto& heal=d.passiveCastModifiers[1];heal.operation=12;heal.percentage=false;heal.active=true;heal.amount=int32_t(5*rank);heal.mask={0x800000u,0u,0u};
    d.passiveImpBloodPresenceHealPct=uint8_t(2*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedFrostPresenceTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Frost Presence: spell_dk_presence - outside Frost Presence 61261 with EFFECT0 the DUMMY's 4/8
    // (no 61261 already held; its Icy Touch threat effect rides along); EFFECT1 ADD_FLAT_MODIFIER EFFECT3 -1/-2 on
    // Frost Presence's MOD_DAMAGE_PERCENT_TAKEN.
    constexpr uint32_t ids[]={50384,50385};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=2029||!rank||rank>2||d.id!=ids[rank-1])return false;
    static const L pins[]={L{{4,151322688u},{5,2147483648u},{7,65536u},{8,2097152u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,3u},{81,4294967294u},{86,1u},{87,1u},{95,4u},{96,107u},{111,23u},{125,32768u},{133,2632u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},L{{4,151322688u},{5,2147483648u},{7,65536u},{8,2097152u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,7u},{81,4294967293u},{86,1u},{87,1u},{95,4u},{96,107u},{111,23u},{125,32768u},{133,2632u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    auto& taken=d.passiveCastModifiers[1];taken.operation=23;taken.percentage=false;taken.active=true;taken.anyDirection=true;taken.amount=-int32_t(rank);taken.mask={0x8000u,0u,0u};
    d.passiveImpFrostPresenceStaminaPct=uint8_t(4*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedUnholyPresenceTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Unholy Presence: spell_dk_presence - in Unholy Presence 63622 with EFFECT1's CalcValue 5/10 on all
    // three effects (rune regeneration of blood, frost and unholy runes); outside it 49772 with the DUMMY's 8/15
    // (no 49772 already held). CastCustomSpell's base points still take the child's die (+1).
    constexpr uint32_t ids[]={50391,50392};
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=2013||!rank||rank>2||d.id!=ids[rank-1])return false;
    static const L pins[]={L{{4,151322688u},{5,2147483648u},{7,65536u},{8,2097152u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,7u},{81,4u},{86,1u},{95,4u},{125,256u},{133,2633u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},L{{4,151322688u},{5,2147483648u},{7,65536u},{8,2097152u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,14u},{81,9u},{86,1u},{95,4u},{125,256u},{133,2633u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveImpUnholyPresenceSpeedPct=uint8_t(rank==1?8:15);d.passiveImpUnholyPresenceRunePct=uint8_t(5*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientLeaderOfThePackTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Leader of the Pack: the DUMMY AuraEffect::HandleShapeshiftBoosts reads - in Cat, Bear or Dire Bear Form
    // (24932's Stances) the druid casts 24932, the raid aura the form keeps.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    if(d.allowableClasses!=1024||d.talentId!=809||d.talentRank!=1||d.id!=17007)return false;
    static const L pins={{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,4u},{133,312u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveLeaderOfThePack=true;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientBeastWithinTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // The Beast Within: an all-school MOD_DAMAGE_PERCENT_DONE +10 on the hunter, and Aura::HandleAuraSpecificMods'
    // Bestial Wrath (19574) hook - the pet's wrath casts 34471 on an owner with the talent, and its removal takes it off.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    if(d.allowableClasses!=4||d.talentId!=1803||d.talentRank!=1||d.id!=34692)return false;
    static const L pins={{4,464u},{17,1u},{28,1u},{35,101u},{38,50u},{39,50u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,9u},{86,1u},{95,79u},{110,127u},{126,33554432u},{133,2229u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passivePhysicalDamagePct=10;d.passiveSchoolDonePct=10;d.passiveSchoolDoneMask=126;
    d.requiredItemClass=-1;d.requiredItemSubclasses=0;d.requiredInventoryTypes=0;
    d.passiveBeastWithin=true;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientWarbringerTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Warbringer: ABILITY_IGNORE_AURASTATE misc 1 on Charge (reqCombat = false), MOD_IGNORE_SHAPESHIFT on Charge,
    // Intercept and Intervene, and OVERRIDE_CLASS_SCRIPTS 6953 on Intervene - Spell::CheckCast's strict SPELL_EFFECT_CHARGE
    // check removes the warrior's root and snare auras (RemoveMovementImpairingAuras(true)) before its root check.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    if(d.allowableClasses!=1||d.talentId!=2236||d.talentRank!=1||d.id!=57499)return false;
    static const L pins={{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,4294967295u},{81,4294967295u},{82,4294967295u},{86,1u},{87,1u},{88,1u},{95,262u},{96,275u},{97,112u},{110,1u},{112,6953u},{122,1u},{125,1073741825u},{126,65536u},{129,65536u},{133,3518u},{208,4u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.spellFamily=4;d.ignoreAuraStateMask={1,0,0};d.ignoreAuraStateCombat=true;
    d.ignoreShapeshiftMask={0x40000001u,0x10000u,0};d.passiveWarbringer=true;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientNurturingInstinctTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Nurturing Instinct: MOD_SPELL_HEALING_OF_STAT_PERCENT of agility +35/70 %; spell_dru_nurturing_instinct teaches
    // 47179 / 47180, which HandleShapeshiftBoosts casts in Cat Form (Stances 1, removed with the form): MOD_HEALING_PCT
    // +10/20 % of every school, infinite.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1024||d.talentId!=1792||!rank||rank>2||d.id!=(rank==1?33872u:33873u))return false;
    static const L pins1={{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,34u},{86,1u},{95,175u},{110,1u},{125,33554432u},{133,2254u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},pins2={{4,464u},{7,67108864u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,69u},{86,1u},{87,1u},{95,175u},{110,1u},{125,33554432u},{133,2254u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}};
    static const L cat1={{4,400u},{12,1u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,9u},{86,1u},{95,118u},{110,127u},{125,33554432u},{133,2254u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},cat2={{4,400u},{12,1u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,19u},{81,4294967295u},{86,1u},{95,118u},{110,127u},{125,33554432u},{133,2254u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}};
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?pins1:pins2))return false;
    if(!warriorProgressionSelfTables(t))return false;
    const uint32_t child=rank==1?47179u:47180u;
    const auto c=Tables::lookup(t.spellIndex,child);
    if(c<0||!warriorProgressionSourceMatches(t,uint32_t(c),child,rank==1?cat1:cat2))return false;
    const auto du=Tables::lookup(t.durationIndex,21);
    if(du<0||t.durations->getInt32(uint32_t(du),1)!=-1)return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveHealingStatPct=uint8_t(35*rank);d.passiveHealingStat=1;
    d.passiveNurturingCatHealPct=uint8_t(10*rank);
    d.spellFamily=7;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImpurityTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Impurity: SpellInfoCorrections turns EFFECT0 into a DUMMY aura on the caster of SPELLFAMILY_DEATHKNIGHT;
    // SpellDamageBonusDone / SpellHealingBonusDone add its 4/8/12/16/20 % to a knight spell's ApCoeffMod.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    constexpr uint32_t ids[]={49220,49633,49635,49636,49638};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=2005||!rank||rank>5||d.id!=ids[rank-1])return false;
    static const L pins[5]={{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,3u},{74,1u},{80,3u},{86,1u},{125,33554432u},{133,1986u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,3u},{74,1u},{80,7u},{86,1u},{125,33554432u},{133,1986u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,3u},{74,1u},{80,11u},{86,1u},{125,33554432u},{133,1986u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,3u},{74,1u},{80,15u},{86,1u},{125,33554432u},{133,1986u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,3u},{74,1u},{80,19u},{86,1u},{125,33554432u},{133,1986u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveImpurityPct=uint8_t(4*rank);d.spellFamily=15;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientKingOfTheJungleTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // King of the Jungle: EFFECT0 DUMMY 5/10/15 - spell_dru_enrage casts 51185 (MOD_DAMAGE_PERCENT_DONE physical at that
    // amount) while Enrage lasts; EFFECT1 DUMMY 20/40/60 - spell_dru_tiger_s_fury's hit energizes 51178 (energy) by it;
    // EFFECT2 ADD_PCT_MODIFIER SPELLMOD_COST -20/40/60 % on Cat and Bear Form (flags[0] 0xC0000000).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    constexpr uint32_t ids[]={48492,48494,48495};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1024||d.talentId!=1921||!rank||rank>3||d.id!=ids[rank-1])return false;
    static const L pins[3]={{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,4u},{81,19u},{82,4294967275u},{86,1u},{87,1u},{88,1u},{95,4u},{96,4u},{97,108u},{110,126u},{111,1u},{112,14u},{128,3221225472u},{133,2850u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{230,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,9u},{81,39u},{82,4294967255u},{86,1u},{87,1u},{88,1u},{95,4u},{96,4u},{97,108u},{110,126u},{111,1u},{112,14u},{128,3221225472u},{133,2850u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,14u},{81,59u},{82,4294967235u},{86,1u},{87,1u},{88,1u},{95,4u},{96,4u},{97,108u},{110,126u},{112,14u},{128,3221225472u},{133,2850u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    auto& cost=d.passiveCastModifiers[2];cost.operation=14;cost.percentage=true;cost.active=true;cost.amount=-int32_t(20*rank);cost.mask={0xC0000000u,0,0};
    d.passiveKotjEnragePct=uint8_t(5*rank);d.passiveKotjTigerEnergy=uint8_t(20*rank);d.spellFamily=7;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedKidneyShotTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Kidney Shot: ADD_FLAT_MODIFIER SPELLMOD_ALL_EFFECTS +3/6/9 on Kidney Shot (flags[0] 0x200000), whose
    // EFFECT2 MOD_DAMAGE_PERCENT_TAKEN of every school is 0 without it - the stunned target takes that much more.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    constexpr uint32_t ids[]={14174,14175,14176};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=8||d.talentId!=279||!rank||rank>3||d.id!=ids[rank-1])return false;
    static const L pins[3]={{{4,464u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,2u},{86,1u},{95,107u},{110,8u},{122,2097152u},{133,499u},{208,8u},{216,1065353216u},{225,1u},{229,1065353216u}},{{4,464u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,5u},{86,1u},{95,107u},{110,8u},{122,2097152u},{133,499u},{208,8u},{216,1065353216u},{225,1u},{229,1065353216u}},{{4,464u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,8u},{86,1u},{95,107u},{110,8u},{122,2097152u},{133,499u},{208,8u},{216,1065353216u},{225,1u},{229,1065353216u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveKidneyTakenPct=uint8_t(3*rank);d.spellFamily=8;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientJudgementsOfThePureTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Judgements of the Pure: EFFECT0 PROC_TRIGGER_SPELL (spell_proc -53671: SPELLFAMILY_PALADIN flags[0] 0x800000, hit
    // phase) - a judgement's damage that landed casts the rank's 53655/53656/53657/54152/54153 (MELEE_SLOW +3..15 % for
    // 60 s) on the paladin; EFFECT1 / EFFECT2 ADD_PCT_MODIFIER SPELLMOD_DAMAGE / SPELLMOD_DOT +5..25 % on seals and judgements.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    constexpr uint32_t ids[]={53671,53673,54151,54154,54155},kids[]={53655,53656,53657,54152,54153};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=2||d.talentId!=2199||!rank||rank>5||d.id!=ids[rank-1])return false;
    static const L pins[5]={{{4,464u},{7,67108864u},{28,1u},{34,69904u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,4294967295u},{81,4u},{82,4u},{86,1u},{87,1u},{88,1u},{95,42u},{96,108u},{97,108u},{110,7u},{112,22u},{116,53655u},{122,2149580800u},{123,65536u},{125,33555456u},{126,541068800u},{127,24u},{128,41943040u},{129,536873984u},{130,8u},{131,12015u},{133,3018u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},{{4,464u},{7,67108864u},{28,1u},{34,69904u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,4294967295u},{81,9u},{82,9u},{86,1u},{87,1u},{88,1u},{95,42u},{96,108u},{97,108u},{110,7u},{112,22u},{116,53656u},{122,2149580800u},{123,65536u},{125,33555456u},{126,541068800u},{127,24u},{128,41943040u},{129,536873984u},{130,8u},{131,12015u},{133,3018u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},{{4,464u},{7,67108864u},{28,1u},{34,69904u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,4294967295u},{81,14u},{82,14u},{86,1u},{87,1u},{88,1u},{95,42u},{96,108u},{97,108u},{110,7u},{112,22u},{116,53657u},{122,2149580800u},{123,65536u},{125,33555456u},{126,541068800u},{127,24u},{128,25165824u},{129,536873984u},{130,8u},{131,12015u},{133,3018u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},{{4,464u},{7,67108864u},{28,1u},{34,69904u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,4294967295u},{81,19u},{82,19u},{86,1u},{87,1u},{88,1u},{95,42u},{96,108u},{97,108u},{110,7u},{112,22u},{116,54152u},{122,2149580800u},{123,65536u},{125,33555456u},{126,541068800u},{127,24u},{128,41943040u},{129,536873984u},{130,8u},{131,12015u},{133,3018u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},{{4,464u},{7,67108864u},{28,1u},{34,69904u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,4294967295u},{81,24u},{82,24u},{86,1u},{87,1u},{88,1u},{95,42u},{96,108u},{97,108u},{110,7u},{112,22u},{116,54153u},{122,2149580800u},{123,65536u},{125,33555456u},{126,541068800u},{127,24u},{128,41943040u},{129,536873984u},{130,8u},{131,12015u},{133,3018u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    auto& done=d.passiveCastModifiers[1];done.operation=0;done.percentage=true;done.active=true;done.amount=int32_t(5*rank);done.mask={33555456u,541068800u,24u};
    auto& dot=d.passiveCastModifiers[2];dot.operation=22;dot.percentage=true;dot.active=true;dot.amount=int32_t(5*rank);dot.mask={41943040u,536873984u,8u};
    d.passiveJudgementsOfThePureChild=kids[rank-1];d.spellFamily=10;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedFearTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Fear: the DUMMY (icon 98) Aura::HandleAuraSpecificMods reads as a warlock Fear (flags[1] 0x400) leaves
    // its target - the caster casts Nightmare 60946 / 60947 (MOD_DECREASE_SPEED 15/30 %, 5 s) at it. Its ProcFlags carry
    // no spell_proc row or script: the proc is inert.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=256||d.talentId!=2205||!rank||rank>2||d.id!=(rank==1?53754u:53759u))return false;
    static const L pins[2]={{{4,464u},{7,524288u},{28,1u},{34,69632u},{35,50u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,4294967295u},{81,4294967295u},{86,1u},{95,4u},{110,3u},{122,32768u},{126,2097152u},{133,98u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},{{4,464u},{7,524288u},{28,1u},{34,87040u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{81,4294967295u},{86,1u},{95,4u},{110,3u},{122,32768u},{126,2097152u},{133,98u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveImprovedFearChild=rank==1?60946u:60947u;d.spellFamily=5;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientFelSynergyTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Fel Synergy: spell_warl_fel_synergy - the warlock's damage of the ProcFlags (spells, periodic, wand; spell_proc
    // DAMAGE, HIT, triggered too) at 50/100 % heals her pet by 15 % of it (54181, TARGET_UNIT_PET).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=256||d.talentId!=1883||!rank||rank>2||d.id!=(rank==1?47230u:47231u))return false;
    static const L pins[2]={{{4,464u},{7,67108864u},{28,1u},{34,332096u},{35,50u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,14u},{81,4294967295u},{86,1u},{88,1u},{95,4u},{110,8u},{122,67108864u},{126,16384u},{133,3222u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,464u},{7,67108864u},{28,1u},{34,332096u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,14u},{81,4294967295u},{86,1u},{88,1u},{95,4u},{122,67108864u},{126,16384u},{133,3222u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveFelSynergyChance=uint8_t(50*rank);d.passiveFelSynergyPct=15;d.spellFamily=5;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientSleightOfHandTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Sleight of Hand: EFFECT0 ADD_PCT_MODIFIER SPELLMOD_ALL_EFFECTS +10/20 % on Feint (flags[0] 0x8000000 - its threat
    // and its AoE avoidance); EFFECT1 / EFFECT2 MOD_ATTACKER_MELEE / RANGED_CRIT_CHANCE -1/-2 %.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=8||d.talentId!=1700||!rank||rank>2||d.id!=(rank==1?30892u:30893u))return false;
    static const L pins[2]={{{4,192u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,9u},{81,4294967294u},{82,4294967294u},{86,1u},{87,1u},{88,1u},{95,108u},{96,187u},{97,188u},{110,8u},{122,134217728u},{125,134217728u},{133,539u},{208,8u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,192u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,19u},{81,4294967293u},{82,4294967293u},{86,1u},{87,1u},{88,1u},{95,108u},{96,187u},{97,188u},{110,8u},{122,134217728u},{125,134217728u},{133,539u},{208,8u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    auto& feint=d.passiveCastModifiers[0];feint.operation=8;feint.percentage=true;feint.active=true;feint.amount=int32_t(10*rank);feint.mask={0x8000000u,0,0};
    d.passiveMeleeCritTakenPct=uint8_t(rank);d.spellFamily=8;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientAmplifyCurseTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Amplify Curse: EFFECT1 ADD_FLAT_MODIFIER SPELLMOD_GLOBAL_COOLDOWN -500 ms on the warlock's curses (EFFECT0 empty).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    if(d.allowableClasses!=256||d.talentId!=1061||d.talentRank!=1||d.id!=18288)return false;
    static const L pins={{2,1u},{4,65984u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{72,6u},{75,1u},{81,4294966795u},{87,1u},{96,107u},{111,21u},{122,1024u},{123,2u},{125,4228096u},{126,2097666u},{127,2048u},{131,4600u},{133,1494u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,32u},{230,1065353216u},{231,1065353216u}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    auto& gcd=d.passiveCastModifiers[1];gcd.operation=21;gcd.percentage=false;gcd.active=true;gcd.amount=-500;gcd.mask={4228096u,2097666u,2048u};
    d.spellFamily=5;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientSurpriseAttacksTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Surprise Attacks: EFFECT0 IGNORE_COMBAT_RESULT of MELEE_HIT_DODGE (misc 2) on the rogue's finishers - Unit::
    // MeleeSpellHitResult leaves the dodge out; EFFECT1 ADD_PCT_MODIFIER SPELLMOD_DAMAGE +10 % on Sinister Strike,
    // Backstab, Shiv, Hemorrhage and Gouge.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    if(d.allowableClasses!=8||d.talentId!=1709||d.talentRank!=1||d.id!=32601)return false;
    static const L pins={{4,464u},{28,1u},{35,101u},{41,3u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,4294967295u},{81,9u},{86,1u},{87,1u},{95,202u},{96,108u},{110,2u},{122,3801088u},{123,9u},{125,570425358u},{133,2119u},{208,8u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    auto& done=d.passiveCastModifiers[1];done.operation=0;done.percentage=true;done.active=true;done.amount=10;done.mask={570425358u,0,0};
    d.passiveNoDodgeMask={3801088u,9u,0};d.spellFamily=8;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientBeastMasteryTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Beast Mastery: ALLOW_TAME_PET_TYPE (exotic beasts, Player::CanTameExoticPets) and MOD_PET_TALENT_POINTS +4
    // (Pet::GetMaxTalentPointsForLevel) - both read where the learned 53270 is (kLocalBeastMasterySpell).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    if(d.allowableClasses!=4||d.talentId!=2139||d.talentRank!=1||d.id!=53270)return false;
    static const L pins={{4,208u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{76,1u},{81,3u},{82,4294967295u},{86,1u},{87,1u},{95,146u},{96,145u},{110,1u},{122,4096u},{125,131072u},{126,8388609u},{133,3519u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};d.spellFamily=9;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientManaFeedTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Mana Feed (icon 1982): ADD_FLAT_MODIFIER SPELLMOD_EFFECT2 +100 on Drain Mana (flags[0] 0x10), whose zero EFFECT1
    // DUMMY HandlePeriodicManaLeechAuraTick reads, and the amount spell_warl_life_tap reads - the pet gets that share of the
    // mana a Life Tap or a Drain Mana tick gave the warlock (32553 / 32554, TARGET_UNIT_PET).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    if(d.allowableClasses!=256||d.talentId!=1281||d.talentRank!=1||d.id!=30326)return false;
    static const L pins={{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,99u},{86,1u},{95,107u},{110,12u},{122,16u},{133,1982u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};d.passiveManaFeedPct=100;d.spellFamily=5;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientMentalQuicknessTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Mental Quickness: EFFECT0 ADD_PCT_MODIFIER SPELLMOD_COST -2/4/6 % on the shaman's instant spells; EFFECT1
    // MOD_SPELL_DAMAGE_OF_ATTACK_POWER (every magic school) and EFFECT2 MOD_SPELL_HEALING_OF_ATTACK_POWER 10/20/30 %:
    // Unit::SpellBaseDamageBonusDone / SpellBaseHealingBonusDone add CalculatePct(GetTotalAttackPowerValue(BASE_ATTACK)).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    constexpr uint32_t ids[]={30812,30813,30814};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=64||d.talentId!=1691||!rank||rank>3||d.id!=ids[rank-1])return false;
    static const L pins[3]={{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,4294967293u},{81,9u},{82,9u},{86,1u},{87,1u},{88,1u},{95,108u},{96,237u},{97,238u},{110,14u},{111,126u},{112,127u},{114,1u},{122,3092780056u},{123,68728u},{124,28u},{133,2022u},{208,11u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,4294967291u},{81,19u},{82,19u},{86,1u},{87,1u},{88,1u},{95,108u},{96,237u},{97,238u},{110,14u},{111,126u},{112,127u},{114,1u},{122,3092780056u},{123,68728u},{124,28u},{133,2022u},{208,11u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,4294967289u},{81,29u},{82,29u},{86,1u},{87,1u},{88,1u},{95,108u},{96,237u},{97,238u},{110,14u},{111,126u},{112,127u},{114,1u},{122,3092780056u},{123,68728u},{124,28u},{133,2022u},{208,11u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    auto& cost=d.passiveCastModifiers[0];cost.operation=14;cost.percentage=true;cost.active=true;cost.amount=-int32_t(2*rank);cost.mask={3092780056u,68728u,28u};
    d.passiveApSpellDamagePct=uint8_t(10*rank);d.passiveApSpellDamageMask=126;d.passiveApHealingPct=uint8_t(10*rank);d.spellFamily=11;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientPathfindingTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Pathfinding: EFFECT0 ADD_FLAT_MODIFIER SPELLMOD_EFFECT1 +4/8 on Aspect of the Cheetah and of the Pack (flags[0]
    // 0x200000, their speed), EFFECT1 MOD_MOUNTED_SPEED_NOT_STACK and EFFECT2 MOD_FLIGHT_SPEED_MOUNTED_NOT_STACKING +5/10 %.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=4||d.talentId!=1384||!rank||rank>2||d.id!=(rank==1?19559u:19560u))return false;
    static const L pins[2]={{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,3u},{81,4u},{82,4u},{86,1u},{87,1u},{88,1u},{95,107u},{96,172u},{97,211u},{110,3u},{122,2097152u},{133,1181u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,7u},{81,9u},{82,9u},{86,1u},{87,1u},{88,1u},{95,107u},{96,172u},{97,211u},{110,3u},{122,2097152u},{133,1181u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    auto& speed=d.passiveCastModifiers[0];speed.operation=3;speed.percentage=false;speed.active=true;speed.amount=int32_t(4*rank);speed.mask={0x200000u,0,0};
    d.passiveMountedSpeedPct=uint8_t(5*rank);d.passiveFlightSpeedPct=uint8_t(5*rank);d.spellFamily=9;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientBloodFrenzyTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Blood Frenzy: EFFECT0 ADD_TARGET_TRIGGER (100 %) on Rend (flags[0] 0x20) and Deep Wounds (flags[1] 0x10) - each
    // hit casts 30069 / 30070 (MOD_DAMAGE_PERCENT_TAKEN physical +2/4 %, SpellDuration -1) at the target, which Spell::
    // DoAllEffectOnTarget gives the triggering aura's duration (the longer one kept); EFFECT1 MOD_MELEE_HASTE +5/10 %.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1||d.talentId!=1664||!rank||rank>2||d.id!=(rank==1?29836u:29859u))return false;
    static const L pins[2]={{{4,464u},{7,67108864u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,99u},{81,4u},{86,1u},{87,1u},{95,109u},{96,138u},{116,30069u},{122,32u},{123,16u},{133,2005u},{208,4u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,464u},{7,67108864u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,99u},{81,9u},{86,1u},{87,1u},{95,109u},{96,138u},{116,30070u},{122,32u},{123,16u},{133,2005u},{208,4u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}};
    static const L kids[2]={{{4,256u},{6,4u},{28,1u},{35,101u},{39,1u},{40,21u},{46,13u},{68,4294967295u},{71,6u},{74,1u},{80,1u},{86,6u},{95,87u},{110,1u},{133,2005u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,256u},{6,4u},{28,1u},{35,101u},{39,1u},{40,21u},{46,13u},{68,4294967295u},{71,6u},{74,1u},{80,3u},{86,6u},{95,87u},{110,1u},{133,2005u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    const uint32_t child=rank==1?30069u:30070u;
    const auto c=Tables::lookup(t.spellIndex,child);
    if(c<0||!warriorProgressionSourceMatches(t,uint32_t(c),child,kids[rank-1]))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveMeleeHastePct=uint8_t(5*rank);d.passiveBloodFrenzyChild=child;d.passiveBloodFrenzyPct=uint8_t(2*rank);d.spellFamily=4;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientMagicSuppressionTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Magic Suppression: EFFECT0 ADD_FLAT_MODIFIER SPELLMOD_EFFECT1 +8/16/25 on Anti-Magic Shell (flags[0] 0x20000) -
    // spell_dk_anti_magic_shell_self's absorbPct is EFFECT_0's CalcValue (ApplyEffectModifiers); EFFECT1
    // MOD_DAMAGE_PERCENT_TAKEN -2/4/6 % of the magic schools. SpellInfoCorrections clears its ProcCharges.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    constexpr uint32_t ids[]={49224,49610,49611};
    constexpr int32_t shell[]={8,16,25};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=2009||!rank||rank>3||d.id!=ids[rank-1])return false;
    static const L pins[3]={{{4,464u},{28,1u},{35,101u},{36,1u},{38,55u},{39,55u},{41,5u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,7u},{81,4294967293u},{83,26u},{86,1u},{87,1u},{95,107u},{96,87u},{110,3u},{111,126u},{122,131072u},{133,99u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,32u},{226,655u}},{{4,464u},{28,1u},{35,101u},{38,55u},{39,55u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,15u},{81,4294967291u},{86,1u},{87,1u},{95,107u},{96,87u},{110,3u},{111,126u},{122,131072u},{133,99u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,32u},{226,690u}},{{4,464u},{28,1u},{35,101u},{36,1u},{38,55u},{39,55u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,24u},{81,4294967289u},{83,26u},{86,1u},{87,1u},{95,107u},{96,87u},{110,3u},{111,126u},{122,131072u},{133,99u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,32u},{226,691u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    auto& ams=d.passiveCastModifiers[0];ams.operation=3;ams.percentage=false;ams.active=true;ams.amount=shell[rank-1];ams.mask={131072u,0,0};
    d.passiveSchoolTakenPct=int8_t(-2*int32_t(rank));d.passiveSchoolTakenMask=126;d.spellFamily=15;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientFrostWardingTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Frost Warding: EFFECT0 ADD_PCT_MODIFIER SPELLMOD_ALL_EFFECTS +25/50 % on Frost Armor and Ice Armor (flags[0]
    // 0x2000000); EFFECT1 a DUMMY of 15/30 that spell_mage_fire_frost_ward::Absorb rolls - the ward then takes the whole
    // hit without spending itself and 57776 energizes that much mana.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=128||d.talentId!=70||!rank||rank>2||d.id!=(rank==1?11189u:28332u))return false;
    static const L pins[2]={{{4,208u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,3u},{74,1u},{75,1u},{80,24u},{81,14u},{86,1u},{95,108u},{110,8u},{122,33554432u},{133,501u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,208u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,3u},{74,1u},{75,1u},{80,49u},{81,29u},{86,1u},{95,108u},{110,8u},{122,33554432u},{133,501u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    auto& armor=d.passiveCastModifiers[0];armor.operation=8;armor.percentage=true;armor.active=true;armor.amount=int32_t(25*rank);armor.mask={0x2000000u,0,0};
    d.passiveFrostWardingChance=uint8_t(15*rank);d.spellFamily=3;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientPointOfNoEscapeTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Point of No Escape: ADD_FLAT_MODIFIER SPELLMOD_EFFECT2 on Freezing Trap's effects (flags[0] 0x8) and
    // SPELLMOD_EFFECT3 on Frost Trap Aura (0x10), +3/6 each - their MOD_CRIT_CHANCE_FOR_CASTER of 0.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=4||d.talentId!=2142||!rank||rank>2||d.id!=(rank==1?53298u:53299u))return false;
    static const L pins[2]={{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{76,1u},{80,2u},{81,2u},{82,4294967295u},{86,1u},{87,1u},{95,107u},{96,107u},{110,12u},{111,23u},{122,8u},{125,16u},{129,67108864u},{133,3520u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{76,1u},{80,5u},{81,5u},{82,4294967295u},{86,1u},{87,1u},{95,107u},{96,107u},{110,12u},{111,23u},{122,8u},{125,16u},{129,67108864u},{133,3520u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passivePointOfNoEscapeCrit=uint8_t(3*rank);d.spellFamily=9;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientJudgementsOfTheJustTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Judgements of the Just: ADD_FLAT_MODIFIER SPELLMOD_EFFECT2 -10/-20 on 68055 (flags[2] 0x40), SPELLMOD_COOLDOWN
    // -10/-20 s on Hammer of Justice (flags[0] 0x800) and SPELLMOD_DURATION +0.5/1 s on Seal of Justice's stun (0x200);
    // spell_pal_judgement casts 68055 at the judged unit.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=2||d.talentId!=2200||!rank||rank>2||d.id!=(rank==1?53695u:53696u))return false;
    static const L pins[2]={{{4,464u},{28,1u},{34,69904u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,4294967285u},{81,4294962295u},{82,499u},{86,1u},{87,1u},{88,1u},{95,107u},{96,107u},{97,107u},{110,12u},{111,11u},{112,1u},{124,64u},{125,2048u},{128,512u},{133,3015u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},{{4,464u},{28,1u},{34,69904u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,4294967275u},{81,4294957295u},{82,999u},{86,1u},{87,1u},{88,1u},{95,107u},{96,107u},{97,107u},{110,12u},{111,11u},{112,1u},{124,64u},{125,2048u},{128,512u},{133,3015u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    auto& slow=d.passiveCastModifiers[0];slow.operation=12;slow.active=true;slow.anyDirection=true;slow.amount=-10*int32_t(rank);slow.mask={0,0,0x40u};
    auto& cd=d.passiveCastModifiers[1];cd.operation=11;cd.active=true;cd.amount=-10000*int32_t(rank);cd.mask={0x800u,0,0};
    auto& stun=d.passiveCastModifiers[2];stun.operation=1;stun.active=true;stun.amount=500*int32_t(rank);stun.mask={0x200u,0,0};
    d.passiveJudgementsOfTheJustRank=uint8_t(rank);d.spellFamily=10;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientChilledToTheBoneTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Chilled to the Bone: ADD_PCT_MODIFIER SPELLMOD_DAMAGE +1..5 % on Frostbolt, Ice Lance and Frostfire Bolt
    // (flags[0] 0x20020, flags[1] 0x1000); ADD_FLAT_MODIFIER SPELLMOD_EFFECT1 -2..-10 on the MOD_DECREASE_SPEED of
    // Frostbolt, Cone of Cold, Chilled and Frostfire Bolt (flags[0] 0x100220, flags[1] 0x1000).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    constexpr uint32_t ids[]={44566,44567,44568,44570,44571};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=128||d.talentId!=1856||!rank||rank>5||d.id!=ids[rank-1])return false;
    static const L pins[5]={{{4,262352u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{81,4294967293u},{86,1u},{87,1u},{95,108u},{96,107u},{111,3u},{122,131104u},{123,4096u},{125,1049120u},{126,4096u},{133,2965u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,262352u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,1u},{81,4294967291u},{86,1u},{87,1u},{95,108u},{96,107u},{111,3u},{122,131104u},{123,4096u},{125,1049120u},{126,4096u},{133,2965u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,262352u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,2u},{81,4294967289u},{86,1u},{87,1u},{95,108u},{96,107u},{111,3u},{122,131104u},{123,4096u},{125,1049120u},{126,4096u},{133,2965u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,262352u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,3u},{81,4294967287u},{86,1u},{87,1u},{95,108u},{96,107u},{111,3u},{122,131104u},{123,4096u},{125,1049120u},{126,4096u},{133,2965u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,262352u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,4u},{81,4294967285u},{86,1u},{87,1u},{95,108u},{96,107u},{111,3u},{122,131104u},{123,4096u},{125,1049120u},{126,4096u},{133,2965u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    auto& damage=d.passiveCastModifiers[0];damage.operation=0;damage.percentage=true;damage.active=true;damage.amount=int32_t(rank);damage.mask={0x20020u,0x1000u,0};
    auto& snare=d.passiveCastModifiers[1];snare.operation=3;snare.active=true;snare.anyDirection=true;snare.amount=-2*int32_t(rank);snare.mask={0x100220u,0x1000u,0};
    d.passiveChilledToTheBoneRank=uint8_t(rank);d.spellFamily=3;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientPermafrostTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Permafrost: ADD_FLAT_MODIFIER SPELLMOD_DURATION +1/2/3 s and SPELLMOD_EFFECT1 -4/-7/-10 on the chill effects
    // (flags[0] 0x100220, flags[1] 0x1000), SPELLMOD_EFFECT3 -7/-13/-20 on their MOD_HEALING_PCT (flags[0] 0x100220,
    // flags[2] 0x10).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    constexpr uint32_t ids[]={11175,12569,12571};constexpr int32_t slow[]={-4,-7,-10},heal[]={-7,-13,-20};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=128||d.talentId!=65||!rank||rank>3||d.id!=ids[rank-1])return false;
    static const L pins[3]={{{4,262352u},{28,1u},{34,65536u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,999u},{81,4294967291u},{82,4294967288u},{86,1u},{87,1u},{88,1u},{95,107u},{96,107u},{97,107u},{110,1u},{111,3u},{112,23u},{122,1049120u},{123,4096u},{125,1049120u},{126,4096u},{128,1049120u},{130,16u},{133,143u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,262352u},{28,1u},{34,65536u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,1999u},{81,4294967288u},{82,4294967282u},{86,1u},{87,1u},{88,1u},{95,107u},{96,107u},{97,107u},{110,1u},{111,3u},{112,23u},{122,1049120u},{123,4096u},{125,1049120u},{126,4096u},{128,1049120u},{130,16u},{133,143u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,262352u},{28,1u},{34,65536u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,2999u},{81,4294967285u},{82,4294967275u},{86,1u},{87,1u},{88,1u},{95,107u},{96,107u},{97,107u},{110,1u},{111,3u},{112,23u},{122,1049120u},{123,4096u},{125,1049120u},{126,4096u},{128,1049120u},{130,16u},{133,143u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    auto& duration=d.passiveCastModifiers[0];duration.operation=1;duration.active=true;duration.amount=1000*int32_t(rank);duration.mask={0x100220u,0x1000u,0};
    auto& snare=d.passiveCastModifiers[1];snare.operation=3;snare.active=true;snare.anyDirection=true;snare.amount=slow[rank-1];snare.mask={0x100220u,0x1000u,0};
    auto& healing=d.passiveCastModifiers[2];healing.operation=23;healing.active=true;healing.anyDirection=true;healing.amount=heal[rank-1];healing.mask={0x100220u,0,0x10u};
    d.passivePermafrostRank=uint8_t(rank);d.spellFamily=3;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientSniperTrainingTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Sniper Training: EFFECT0 PERIODIC_TRIGGER_SPELL (1 s) that spell_hun_sniper_training counts down from 6 while
    // the hunter stands still and then casts 64418..64420; EFFECT1 ADD_FLAT_MODIFIER SPELLMOD_CRITICAL_CHANCE +5/10/15
    // on Kill Shot (flags[1] 0x800000).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    constexpr uint32_t ids[]={53302,53303,53304};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=4||d.talentId!=2143||!rank||rank>3||d.id!=ids[rank-1])return false;
    static const L pins[3]={{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,5u},{81,4u},{86,1u},{87,1u},{95,23u},{96,107u},{98,1000u},{110,14u},{111,7u},{122,222u},{123,540672u},{126,8388608u},{133,3437u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,5u},{81,9u},{86,1u},{87,1u},{95,23u},{96,107u},{98,1000u},{110,14u},{111,7u},{122,222u},{123,540672u},{126,8388608u},{133,3437u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,5u},{81,14u},{86,1u},{87,1u},{95,23u},{96,107u},{98,1000u},{110,14u},{111,7u},{122,222u},{123,540672u},{126,8388608u},{133,3437u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    auto& crit=d.passiveCastModifiers[0];crit.operation=7;crit.active=true;crit.amount=5*int32_t(rank);crit.mask={0,0x800000u,0};
    d.passiveSniperTrainingChild=64417u+rank;d.spellFamily=9;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedFaerieFireTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Faerie Fire: EFFECT0 a DUMMY (icon 109) of 1/2/3 - Unit::SpellTakenCritChance adds it to the druid's
    // spells at a victim in AURA_STATE_FAERIE_FIRE; EFFECT1 ADD_FLAT_MODIFIER SPELLMOD_EFFECT3 +1/2/3 on Faerie Fire and
    // Faerie Fire (Feral) (flags[0] 0x400) - their MOD_ATTACKER_SPELL_HIT_CHANCE of 0.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    constexpr uint32_t ids[]={33600,33601,33602};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1024||d.talentId!=1785||!rank||rank>3||d.id!=ids[rank-1])return false;
    static const L pins[3]={{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{86,1u},{87,1u},{95,4u},{96,107u},{111,23u},{122,1024u},{125,1024u},{133,109u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,1u},{81,1u},{86,1u},{87,1u},{95,4u},{96,107u},{111,23u},{122,1024u},{125,1024u},{133,109u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,2u},{81,2u},{86,1u},{87,1u},{95,4u},{96,107u},{111,23u},{122,1024u},{125,1024u},{133,109u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    auto& hit=d.passiveCastModifiers[0];hit.operation=23;hit.active=true;hit.anyDirection=true;hit.amount=int32_t(rank);hit.mask={0x400u,0,0};
    d.passiveImprovedFaerieFireCrit=uint8_t(rank);d.spellFamily=7;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientFocusedAimTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Focused Aim: ADD_PCT_MODIFIER SPELLMOD_NOT_LOSE_CASTING_TIME 23/46/70 % on Aimed Shot and Steady Shot
    // (flags[0] 0x20000, flags[1] 0x1) and MOD_HIT_CHANCE +1/2/3 with no item requirement.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    constexpr uint32_t ids[]={53620,53621,53622},pushback[]={23,46,70};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=4||d.talentId!=2197||!rank||rank>3||d.id!=ids[rank-1])return false;
    static const L pins[3]={{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,22u},{86,1u},{87,1u},{95,108u},{96,54u},{110,9u},{122,131072u},{123,1u},{133,3411u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,45u},{81,1u},{86,1u},{87,1u},{95,108u},{96,54u},{110,9u},{122,131072u},{123,1u},{133,3411u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,69u},{81,2u},{86,1u},{87,1u},{95,108u},{96,54u},{110,9u},{122,131072u},{123,1u},{133,3411u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passivePushbackPct=uint8_t(pushback[rank-1]);d.pushbackSpellMask={0x20000u,0x1u,0};
    d.passiveWeaponHitPct=uint8_t(rank);d.requiredItemClass=-1;d.spellFamily=9;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedLeaderOfThePackTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Leader of the Pack: ADD_FLAT_MODIFIER SPELLMOD_EFFECT2 +2/4 on Leader of the Pack (flags[1] 0x800) -
    // the DUMMY spell_dru_leader_of_the_pack heals by; EFFECT1 a DUMMY effect without aura.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1024||d.talentId!=1798||!rank||rank>2||d.id!=(rank==1?34297u:34300u))return false;
    static const L pins[2]={{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,3u},{74,1u},{75,1u},{80,1u},{81,3u},{86,1u},{87,1u},{95,107u},{110,12u},{123,2048u},{125,1024u},{133,312u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,3u},{74,1u},{75,1u},{80,3u},{81,7u},{86,1u},{87,1u},{95,107u},{110,12u},{123,2048u},{125,1024u},{133,312u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    auto& heal=d.passiveCastModifiers[0];heal.operation=12;heal.active=true;heal.amount=2*int32_t(rank);heal.mask={0,0x800u,0};
    d.passiveImprovedLotpPct=uint8_t(2*rank);d.spellFamily=7;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientMagicAbsorptionTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Magic Absorption: EFFECT0 a DUMMY of 1/2 (spell_mage_magic_absorption's mana on a full resist); EFFECT1
    // MOD_RESISTANCE of misc 124 at 0 + 0.5/1 per level above 1.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=128||d.talentId!=1650||!rank||rank>2||d.id!=(rank==1?29441u:29444u))return false;
    static const L pins[2]={{{4,464u},{7,67108864u},{8,524288u},{28,1u},{34,131072u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{78,1056964608u},{81,4294967295u},{86,1u},{87,1u},{95,4u},{96,22u},{111,124u},{122,2359296u},{125,268435456u},{133,459u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,64u}},{{4,464u},{7,67108864u},{8,524288u},{28,1u},{34,131072u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{78,1065353216u},{80,1u},{81,4294967295u},{86,1u},{87,1u},{95,4u},{96,22u},{111,124u},{122,2359296u},{125,268435456u},{133,459u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,64u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveMagicAbsorptionManaPct=uint8_t(rank);d.passiveMagicAbsorptionTenthsPerLevel=uint8_t(5*rank);d.spellFamily=3;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientStaticShockTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Static Shock: EFFECT0 a DUMMY whose proc (2/4/6 %) spell_sha_static_shock turns into a Lightning Shield
    // strike at the melee target; EFFECT1 ADD_FLAT_MODIFIER SPELLMOD_CHARGES +2/4/6 on Lightning Shield (flags[0] 0x400).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    constexpr uint32_t ids[]={51525,51526,51527};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=64||d.talentId!=2055||!rank||rank>3||d.id!=ids[rank-1])return false;
    static const L pins[3]={{{4,464u},{28,1u},{34,12652564u},{35,2u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,1u},{81,1u},{86,1u},{87,1u},{95,4u},{96,107u},{111,4u},{122,3u},{125,1024u},{133,3059u},{208,11u},{211,8192u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{34,12652564u},{35,4u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,3u},{81,3u},{86,1u},{87,1u},{95,4u},{96,107u},{111,4u},{122,3u},{125,1024u},{133,3059u},{208,11u},{211,8192u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{34,12652884u},{35,6u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,5u},{81,5u},{86,1u},{87,1u},{95,4u},{96,107u},{111,4u},{122,3u},{125,1024u},{133,3059u},{208,11u},{211,8192u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    auto& charges=d.passiveCastModifiers[0];charges.operation=4;charges.active=true;charges.amount=2*int32_t(rank);charges.mask={0x400u,0,0};
    d.passiveStaticShockChance=uint8_t(2*rank);d.spellFamily=11;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedWaterShieldTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Water Shield: a DUMMY whose proc (33/66/100 % on the critical heals of spell_proc's mask) casts the
    // shaman's Water Shield mana spell (spell_sha_imp_water_shield).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    constexpr uint32_t ids[]={16180,16196,16198},chance[]={33,66,100};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=64||d.talentId!=583||!rank||rank>3||d.id!=ids[rank-1])return false;
    static const L pins[3]={{{4,464u},{28,1u},{34,16384u},{35,33u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,32u},{86,1u},{95,4u},{122,64u},{133,2287u},{208,11u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{34,16384u},{35,66u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,65u},{81,4294967295u},{86,1u},{95,4u},{122,64u},{133,2287u},{208,11u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{34,16384u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,99u},{81,4294967295u},{86,1u},{95,4u},{122,64u},{133,2287u},{208,11u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveImprovedWaterShieldChance=uint8_t(chance[rank-1]);d.spellFamily=11;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientSheathOfLightTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Sheath of Light: MOD_SPELL_DAMAGE_OF_ATTACK_POWER (misc 126) and MOD_SPELL_HEALING_OF_ATTACK_POWER 10/20/30 %;
    // EFFECT1 a DUMMY of 20/40/60 whose critical-heal proc spell_pal_sheath_of_light turns into 54203.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    constexpr uint32_t ids[]={53501,53502,53503};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=2||d.talentId!=2179||!rank||rank>3||d.id!=ids[rank-1])return false;
    static const L pins[3]={{{4,464u},{28,1u},{34,16384u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,9u},{81,19u},{82,9u},{86,1u},{87,1u},{88,1u},{95,237u},{96,4u},{97,238u},{110,126u},{112,127u},{133,3030u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},{{4,464u},{28,1u},{34,16384u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,19u},{81,39u},{82,19u},{86,1u},{87,1u},{88,1u},{95,237u},{96,4u},{97,238u},{110,126u},{112,127u},{133,3030u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},{{4,464u},{28,1u},{34,16384u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,29u},{81,59u},{82,29u},{86,1u},{87,1u},{88,1u},{95,237u},{96,4u},{97,238u},{110,126u},{112,127u},{133,3030u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveApSpellDamagePct=uint8_t(10*rank);d.passiveApSpellDamageMask=126;d.passiveApHealingPct=uint8_t(10*rank);
    d.passiveSheathHotPct=uint8_t(20*rank);d.spellFamily=10;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientGuardedByTheLightTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Guarded by the Light: EFFECT0 ADD_FLAT_MODIFIER SPELLMOD_RESIST_DISPEL_CHANCE +50/100 on Divine Plea (no
    // creature dispels a character's magic here, so it has nothing to act on); EFFECT1 MOD_DAMAGE_PERCENT_TAKEN -3/-6 of
    // the magic schools; EFFECT2 PROC_TRIGGER_SPELL 63521 at 50/100 % on melee hits (Divine Plea refreshed).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=2||d.talentId!=2194||!rank||rank>2||d.id!=(rank==1?53583u:53585u))return false;
    static const L pins[2]={{{4,464u},{28,1u},{34,20u},{35,50u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{80,49u},{81,4294967292u},{86,1u},{87,1u},{88,1u},{95,107u},{96,87u},{97,42u},{110,28u},{111,126u},{118,63521u},{124,1u},{133,3026u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,464u},{28,1u},{34,20u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{80,99u},{81,4294967289u},{86,1u},{87,1u},{88,1u},{95,107u},{96,87u},{97,42u},{110,28u},{111,126u},{118,63521u},{124,1u},{133,3026u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveSchoolTakenPct=int8_t(-3*int32_t(rank));d.passiveSchoolTakenMask=126;
    d.passiveGuardedByLightChance=uint8_t(50*rank);d.spellFamily=10;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientEbonPlaguebringerTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Ebon Plaguebringer: OVERRIDE_CLASS_SCRIPTS 7282 (Ebon Plague in place of Crypt Fever's child), MOD_CRIT_PCT and
    // MOD_SPELL_CRIT_CHANCE +1/2/3.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    constexpr uint32_t ids[]={51099,51160,51161},children[]={51726,51734,51735};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=2043||!rank||rank>3||d.id!=ids[rank-1])return false;
    static const L pins[3]={{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,99u},{86,1u},{87,1u},{88,1u},{95,112u},{96,52u},{97,57u},{110,7282u},{111,127u},{123,2048u},{133,1766u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,4294967295u},{81,1u},{82,1u},{86,1u},{87,1u},{88,1u},{95,112u},{96,52u},{97,57u},{110,7282u},{123,2048u},{133,1766u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,4294967295u},{81,2u},{82,2u},{86,1u},{87,1u},{88,1u},{95,112u},{96,52u},{97,57u},{110,7282u},{123,2048u},{133,1766u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveCryptFeverChild=children[rank-1];d.passiveEbonPlaguebringer=true;
    d.passiveMeleeCritPct=uint8_t(rank);d.passiveSpellCritPct=uint8_t(rank);
    d.requiredItemClass=-1;d.requiredItemSubclasses=0;d.requiredInventoryTypes=0;d.spellFamily=15;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientDesecrationTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Desecration: PROC_TRIGGER_SPELL of 55741 / 68766 on the knight's Plague Strike and Scourge Strike hits.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=2226||!rank||rank>2||d.id!=(rank==1?55666u:55667u))return false;
    static const L pins[2]={{{4,464u},{28,1u},{31,15u},{33,31756u},{34,16u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{86,1u},{95,42u},{116,55741u},{133,2296u},{205,133u},{206,1500u},{208,15u},{209,128u},{213,1u},{214,1u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,32u}},{{4,464u},{28,1u},{31,15u},{33,31756u},{34,16u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{86,1u},{95,42u},{116,68766u},{133,2296u},{205,133u},{206,1500u},{208,15u},{209,128u},{213,1u},{214,1u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,32u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveDesecrationZone=rank==1?55741u:68766u;d.spellFamily=15;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientWanderingPlagueTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Wandering Plague: a DUMMY of 33/66/100 whose periodic proc spell_dk_wandering_plague_aura turns into 50526.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    constexpr uint32_t ids[]={49217,49654,49655},pct[]={33,66,100};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=2003||!rank||rank>3||d.id!=ids[rank-1])return false;
    static const L pins[3]={{{4,464u},{28,1u},{34,262144u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,32u},{86,1u},{95,4u},{110,7288u},{123,2048u},{133,1614u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,8u}},{{4,464u},{28,1u},{34,262144u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,65u},{86,1u},{95,4u},{110,7288u},{123,2048u},{133,1614u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,32u}},{{4,464u},{28,1u},{34,262144u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,99u},{86,1u},{95,4u},{110,7288u},{123,2048u},{133,1614u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,32u}}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1]))return false;
    if(!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveWanderingPlaguePct=uint8_t(pct[rank-1]);d.spellFamily=15;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientHunterPetPassiveTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // the hunter's ADD_FLAT_MODIFIER SPELLMOD_ALL_EFFECTS on a Tamed Pet Passive (base 0): Endurance Training (19581
    // health +2..10 %, and MOD_INCREASE_HEALTH_PERCENT +1..5 on the hunter), Thick Hide (19580 armor +7/14/20 %, and her
    // MOD_BASE_RESISTANCE_PCT armor +4/7/10), Ferocity (19591 critical +2..10), Unleashed Fury (8875 damage +3..15 %),
    // Bestial Discipline (19589 focus regeneration +50/100 %).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L endurance[5]={{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,1u},{86,1u},{87,1u},{95,107u},{96,133u},{110,8u},{122,134217728u},{133,24u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,3u},{81,1u},{86,1u},{87,1u},{95,107u},{96,133u},{110,8u},{122,134217728u},{133,24u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,5u},{81,2u},{86,1u},{87,1u},{95,107u},{96,133u},{110,8u},{122,134217728u},{133,24u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,7u},{81,3u},{86,1u},{87,1u},{95,107u},{96,133u},{110,8u},{122,134217728u},{133,24u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,9u},{81,4u},{86,1u},{87,1u},{95,107u},{96,133u},{110,8u},{122,134217728u},{133,24u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}};
    static const L hide[3]={{{4,464u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,6u},{81,3u},{86,1u},{87,1u},{95,107u},{96,142u},{110,8u},{111,1u},{122,67108864u},{133,1558u},{208,9u},{216,1065353216u},{217,1065353216u},{225,1u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,13u},{81,6u},{86,1u},{87,1u},{95,107u},{96,142u},{110,8u},{111,1u},{122,67108864u},{133,1558u},{208,9u},{216,1065353216u},{217,1065353216u},{225,1u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,19u},{81,9u},{86,1u},{87,1u},{95,107u},{96,142u},{110,8u},{111,1u},{122,67108864u},{133,1558u},{208,9u},{216,1065353216u},{217,1065353216u},{225,1u},{231,1065353216u}}};
    static const L ferocity[5]={{{4,464u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,1u},{86,1u},{95,107u},{110,8u},{122,1073741824u},{133,1561u},{208,9u},{216,1065353216u},{217,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,3u},{86,1u},{95,107u},{110,8u},{122,1073741824u},{133,1561u},{208,9u},{216,1065353216u},{217,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,5u},{86,1u},{95,107u},{110,8u},{122,1073741824u},{133,1561u},{208,9u},{216,1065353216u},{217,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,7u},{86,1u},{95,107u},{110,8u},{122,1073741824u},{133,1561u},{208,9u},{216,1065353216u},{217,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,9u},{86,1u},{95,107u},{110,8u},{122,1073741824u},{133,1561u},{208,9u},{216,1065353216u},{217,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}};
    static const L fury[5]={{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,2u},{86,1u},{95,107u},{110,8u},{122,33554432u},{133,50u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,5u},{86,1u},{95,107u},{110,8u},{122,33554432u},{133,50u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,8u},{86,1u},{95,107u},{110,8u},{122,33554432u},{133,50u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,11u},{86,1u},{95,107u},{110,8u},{122,33554432u},{133,50u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,14u},{86,1u},{95,107u},{110,8u},{122,33554432u},{133,50u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}}};
    static const L discipline[2]={{{4,464u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,49u},{86,1u},{95,107u},{110,8u},{122,536870912u},{133,263u},{208,9u},{216,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,99u},{86,1u},{95,107u},{110,8u},{122,536870912u},{133,263u},{208,9u},{216,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}}};
    constexpr uint32_t enduranceIds[]={19583,19584,19585,19586,19587},hideIds[]={19609,19610,19612},ferocityIds[]={19598,19599,19600,19601,19602},
        furyIds[]={19616,19617,19618,19619,19620},disciplineIds[]={19590,19592};
    constexpr uint8_t hidePet[]={7,14,20},hideOwner[]={4,7,10};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=4||!rank)return false;
    const L* pins=nullptr;
    if(d.talentId==1389&&rank<=5&&d.id==enduranceIds[rank-1])pins=&endurance[rank-1];
    else if(d.talentId==1395&&rank<=3&&d.id==hideIds[rank-1])pins=&hide[rank-1];
    else if(d.talentId==1393&&rank<=5&&d.id==ferocityIds[rank-1])pins=&ferocity[rank-1];
    else if(d.talentId==1396&&rank<=5&&d.id==furyIds[rank-1])pins=&fury[rank-1];
    else if(d.talentId==1390&&rank<=2&&d.id==disciplineIds[rank-1])pins=&discipline[rank-1];
    if(!pins||!warriorProgressionSourceMatches(t,row,d.id,*pins)||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    if(d.talentId==1389){d.passivePetHealthPct=uint8_t(2*rank);d.passiveMaxHealthPct=uint8_t(rank);}
    else if(d.talentId==1395){d.passivePetArmorPct=hidePet[rank-1];d.passiveEquipmentArmorPct=hideOwner[rank-1];}
    else if(d.talentId==1393)d.passivePetCritPct=uint8_t(2*rank);
    else if(d.talentId==1396)d.passivePetDamagePct=uint8_t(3*rank);
    else d.passivePetFocusRegenPct=uint8_t(50*rank);
    d.spellFamily=9;d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientDemonAbilityTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // the warlock's ADD_FLAT_MODIFIERs on her demon's abilities (the pet's SpellModOwner is its master):
    // Demonic Power (SPELLMOD_CASTING_TIME -250/-500 ms on Firebolt flags[0] 0x1000, SPELLMOD_COOLDOWN -3/-6 s on
    // Lash of Pain flags[0] 0x2000) and Improved Felhunter (SPELLMOD_COOLDOWN -2/-4 s on Shadow Bite flags[1] 0x400000,
    // ADD_PCT_MODIFIER EFFECT1/EFFECT2 +5/10 % on Fel Intelligence flags[2] 0x2000000; and EffectSchoolDMG's Shadow
    // Bite arm: a hit casts 54425, ENERGIZE_PCT 4/8 % of the felhunter's mana, bp0 4 for 54037 and 8 otherwise).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L power[2]={{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,4294967045u},{81,4294964295u},{86,1u},{87,1u},{95,107u},{96,107u},{110,10u},{111,11u},{122,4096u},{125,8192u},{133,18u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,4294966795u},{81,4294961295u},{86,1u},{87,1u},{95,107u},{96,107u},{110,10u},{111,11u},{122,4096u},{125,8192u},{133,18u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}};
    static const L felhunter[2]={{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,4294965295u},{81,4u},{82,4u},{86,1u},{87,1u},{88,1u},{95,107u},{96,108u},{97,108u},{110,11u},{111,3u},{112,12u},{123,4194304u},{126,33554432u},{129,33554432u},{133,214u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,4294963295u},{81,9u},{82,9u},{86,1u},{87,1u},{88,1u},{95,107u},{96,108u},{97,108u},{110,11u},{111,3u},{112,12u},{123,4194304u},{126,33554432u},{129,33554432u},{133,214u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u}}};
    constexpr uint32_t powerIds[]={18126,18127},felhunterIds[]={54037,54038};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=256||!rank||rank>2)return false;
    const L* pins=d.talentId==983&&d.id==powerIds[rank-1]?&power[rank-1]:d.talentId==1873&&d.id==felhunterIds[rank-1]?&felhunter[rank-1]:nullptr;
    if(!pins||!warriorProgressionSourceMatches(t,row,d.id,*pins)||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    const auto mod=[&](unsigned k,uint8_t op,bool pct,int32_t amount,std::array<uint32_t,3> mask) {
        auto& m=d.passiveCastModifiers[k];m.operation=op;m.percentage=pct;m.active=true;m.anyDirection=true;m.amount=amount;m.mask=mask;
    };
    if(d.talentId==983){mod(0,10,false,-250*int32_t(rank),{0x1000u,0,0});mod(1,11,false,-3000*int32_t(rank),{0x2000u,0,0});}
    else {
        mod(0,11,false,-2000*int32_t(rank),{0,0x400000u,0});
        mod(1,3,true,5*int32_t(rank),{0,0,0x2000000u});mod(2,12,true,5*int32_t(rank),{0,0,0x2000000u});
        d.passiveShadowBiteManaPct=uint8_t(rank==1?4:8);
    }
    d.passiveDemonAbilityMods=true;d.spellFamily=5;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientDemonPassiveTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // the warlock's ADD_PCT/FLAT_MODIFIER SPELLMOD_ALL_EFFECTS on her demon's passives (base 0): Unholy Power
    // (Tamed Pet Passive flags[0] 0x4000000, MOD_DAMAGE_PERCENT_DONE +4..20 % of melee and magic), Demonic Tactics
    // (Pet Passive 35695 flags[1] 0x2000, MOD_SPELL_CRIT_CHANCE and MOD_WEAPON_CRIT_PERCENT +2..10, and the same
    // MOD_SPELL_CRIT_CHANCE / MOD_WEAPON_CRIT_PERCENT (any item class) on the warlock).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L tactics[5]={{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,1u},{81,1u},{82,1u},{86,1u},{87,1u},{88,1u},{95,107u},{96,57u},{97,52u},{110,8u},{123,8192u},{133,1981u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,3u},{81,3u},{82,3u},{86,1u},{87,1u},{88,1u},{95,107u},{96,57u},{97,52u},{110,8u},{123,8192u},{133,1981u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,5u},{81,5u},{82,5u},{86,1u},{87,1u},{88,1u},{95,107u},{96,57u},{97,52u},{110,8u},{123,8192u},{133,1981u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,7u},{81,7u},{82,7u},{86,1u},{87,1u},{88,1u},{95,107u},{96,57u},{97,52u},{110,8u},{123,8192u},{133,1981u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,9u},{81,9u},{82,9u},{86,1u},{87,1u},{88,1u},{95,107u},{96,57u},{97,52u},{110,8u},{123,8192u},{133,1981u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}};
    static const L unholy[5]={{{4,464u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,3u},{86,1u},{95,107u},{107,67108864u},{110,8u},{122,67108864u},{133,235u},{208,5u},{216,1065353216u},{217,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,7u},{86,1u},{95,107u},{107,67108864u},{110,8u},{122,67108864u},{133,235u},{208,5u},{216,1065353216u},{217,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,11u},{86,1u},{95,107u},{107,67108864u},{110,8u},{122,67108864u},{133,235u},{208,5u},{216,1065353216u},{217,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,15u},{86,1u},{95,107u},{107,67108864u},{110,8u},{122,67108864u},{133,235u},{208,5u},{216,1065353216u},{217,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,19u},{86,1u},{95,107u},{107,67108864u},{110,8u},{122,67108864u},{133,235u},{208,5u},{216,1065353216u},{217,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}};
    constexpr uint32_t tacticsIds[]={30242,30245,30246,30247,30248},unholyIds[]={18769,18770,18771,18772,18773};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=256||!rank||rank>5)return false;
    const L* pins=d.talentId==1673&&d.id==tacticsIds[rank-1]?&tactics[rank-1]:d.talentId==1262&&d.id==unholyIds[rank-1]?&unholy[rank-1]:nullptr;
    if(!pins||!warriorProgressionSourceMatches(t,row,d.id,*pins)||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    if(d.talentId==1262)d.passivePetDamagePct=uint8_t(4*rank);
    else {
        d.passivePetCritPct=uint8_t(2*rank);d.passiveMeleeCritPct=uint8_t(2*rank);d.passiveSpellCritPct=uint8_t(2*rank);
        d.requiredItemClass=-1;d.requiredItemSubclasses=0;d.requiredInventoryTypes=0;
    }
    d.spellFamily=5;d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImpTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Empowered Imp: ADD_PCT_MODIFIER SPELLMOD_DAMAGE +10/20/30 % on Firebolt (flags[0] 0x1000) and ADD_FLAT_MODIFIER
    // SPELLMOD_CHANCE_OF_SUCCESS +33/66/100 on the imp's 54278 (flags[1] 0x1000000: PROC_TRIGGER_SPELL 47283 at chance 0,
    // spell_proc HitMask CRITICAL of a damaging spell). Improved Imp: ADD_PCT_MODIFIER SPELLMOD_ALL_EFFECTS +10/20/30 % on
    // Firebolt, Blood Pact and Fire Shield (flags[0] 0x801000) - the imp here casts Firebolt alone.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L empowered[3]={{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,9u},{81,32u},{86,1u},{87,1u},{88,1u},{95,108u},{96,107u},{111,18u},{122,4096u},{126,16777216u},{133,3171u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},{{4,464u},{28,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,19u},{81,65u},{86,1u},{87,1u},{88,1u},{95,108u},{96,107u},{111,18u},{122,4096u},{126,16777216u},{133,3171u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,29u},{81,99u},{86,1u},{87,1u},{88,1u},{95,108u},{96,107u},{111,18u},{122,4096u},{126,16777216u},{133,3171u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}};
    static const L improved[3]={{{4,464u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,9u},{86,1u},{95,108u},{107,8392704u},{110,8u},{122,8392704u},{133,215u},{208,5u},{216,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,19u},{86,1u},{95,108u},{107,8392704u},{110,8u},{122,8392704u},{133,215u},{208,5u},{216,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,29u},{86,1u},{95,108u},{107,8392704u},{110,8u},{122,8392704u},{133,215u},{208,5u},{216,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}}};
    constexpr uint32_t empoweredIds[]={47220,47221,47223},improvedIds[]={18694,18695,18696};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=256||!rank||rank>3)return false;
    const L* pins=d.talentId==2045&&d.id==empoweredIds[rank-1]?&empowered[rank-1]:d.talentId==1222&&d.id==improvedIds[rank-1]?&improved[rank-1]:nullptr;
    if(!pins||!warriorProgressionSourceMatches(t,row,d.id,*pins)||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    auto& m=d.passiveCastModifiers[0];m.percentage=true;m.active=true;m.amount=10*int32_t(rank);
    if(d.talentId==2045){m.operation=0;m.mask={0x1000u,0,0};d.passiveEmpoweredImpChance=uint8_t(rank==1?33:rank==2?66:100);}
    else {m.operation=8;m.mask={0x801000u,0,0};}
    d.passiveDemonAbilityMods=true;d.spellFamily=5;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientDemonicBrutalityTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Demonic Brutality: ADD_PCT_MODIFIER SPELLMOD_ALL_EFFECTS +10/20/30 % on the voidwalker's Torment, Suffering,
    // Sacrifice and Consume Shadows (flags[0] 0x2000000) and ADD_FLAT_MODIFIER SPELLMOD_EFFECT1 +1/2/3 on the felguard's
    // Demonic Frenzy (flags[1] 0x8) - a passive no summon here holds yet, so that part reads nothing.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins[3]={{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,9u},{86,1u},{87,1u},{95,108u},{96,107u},{110,8u},{111,3u},{122,33554432u},{127,8u},{133,217u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,19u},{81,1u},{86,1u},{87,1u},{95,108u},{96,107u},{110,8u},{111,3u},{122,33554432u},{127,8u},{133,217u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,29u},{81,2u},{86,1u},{87,1u},{95,108u},{96,107u},{110,8u},{111,3u},{122,33554432u},{127,8u},{133,217u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}};
    constexpr uint32_t ids[]={18705,18706,18707};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=256||d.talentId!=1225||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1])||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    auto& all=d.passiveCastModifiers[0];all.operation=8;all.percentage=true;all.active=true;all.anyDirection=true;all.amount=10*int32_t(rank);all.mask={0x2000000u,0,0};
    auto& frenzy=d.passiveCastModifiers[1];frenzy.operation=3;frenzy.active=true;frenzy.anyDirection=true;frenzy.amount=int32_t(rank);frenzy.mask={0,0x8u,0};
    d.passiveDemonAbilityMods=true;d.spellFamily=5;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientAnimalHandlerTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Animal Handler: ADD_FLAT_MODIFIER SPELLMOD_DURATION +3/6 s on Master's Call's 54216 / 62305 (flags[2] 0x80000)
    // and a DUMMY of 5/10 that spell_hun_animal_handler reads for the pet's 68361 (spell_pet_auras: MOD_ATTACK_POWER_PCT).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins[2]={{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{76,1u},{80,2999u},{81,4u},{82,4294967295u},{86,1u},{87,1u},{95,107u},{96,4u},{110,1u},{111,8u},{124,524288u},{126,4u},{133,2234u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{76,1u},{80,5999u},{81,9u},{82,4294967295u},{86,1u},{87,1u},{95,107u},{96,4u},{110,1u},{111,8u},{124,524288u},{126,4u},{133,2234u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}};
    constexpr uint32_t ids[]={34453,34454};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=4||d.talentId!=1799||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1])||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    auto& m=d.passiveCastModifiers[0];m.operation=1;m.active=true;m.amount=3000*int32_t(rank);m.mask={0,0,0x80000u};
    d.passivePetApPct=uint8_t(5*rank);d.passiveDemonAbilityMods=true;d.spellFamily=9;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedHawkTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Aspect of the Hawk: ADD_FLAT_MODIFIER SPELLMOD_CHANCE_OF_SUCCESS +10 on Aspect of the Hawk / Dragonhawk
    // (flags[0] 0x100000, flags[2] 0x1000: their PROC_TRIGGER_SPELL of Quick Shots at chance 0, spell_proc ranged auto
    // shots at HIT) and SPELLMOD_ALL_EFFECTS +3..15 on Quick Shots' MOD_RANGED_HASTE (flags[1] 0x200).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins[5]={{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,9u},{81,2u},{86,1u},{87,1u},{95,107u},{96,107u},{110,18u},{111,8u},{122,1048576u},{124,4096u},{126,512u},{133,112u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,9u},{81,5u},{86,1u},{87,1u},{95,107u},{96,107u},{110,18u},{111,8u},{122,1048576u},{124,4096u},{126,512u},{133,112u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,9u},{81,8u},{86,1u},{87,1u},{95,107u},{96,107u},{110,18u},{111,8u},{122,1048576u},{124,4096u},{126,512u},{133,112u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,9u},{81,11u},{86,1u},{87,1u},{95,107u},{96,107u},{110,18u},{111,8u},{122,1048576u},{124,4096u},{126,512u},{133,112u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,9u},{81,14u},{86,1u},{87,1u},{95,107u},{96,107u},{110,18u},{111,8u},{122,1048576u},{124,4096u},{126,512u},{133,112u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}}};
    constexpr uint32_t ids[]={19552,19553,19554,19555,19556};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=4||d.talentId!=1382||!rank||rank>5||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1])||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    auto& chance=d.passiveCastModifiers[0];chance.operation=18;chance.active=true;chance.anyDirection=true;chance.amount=10;chance.mask={0x100000u,0,0x1000u};
    auto& haste=d.passiveCastModifiers[1];haste.operation=8;haste.active=true;haste.anyDirection=true;haste.amount=3*int32_t(rank);haste.mask={0,0x200u,0};
    d.passiveDemonAbilityMods=true;d.spellFamily=9;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientAspectMasteryTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Aspect Mastery: ADD_FLAT_MODIFIER SPELLMOD_EFFECT2 +10 on Aspect of the Viper (flags[1] 0x40000: its
    // MOD_DAMAGE_PERCENT_DONE -50 becomes -40), SPELLMOD_EFFECT2 -5 on Aspect of the Monkey and the Dragonhawk's 61848
    // (flags[0] 0x80000, flags[2] 0x2000: their zero MOD_DAMAGE_PERCENT_TAKEN) and ADD_PCT_MODIFIER SPELLMOD_EFFECT1 +30 % on
    // Aspect of the Hawk / Dragonhawk (flags[0] 0x100000, flags[2] 0x1000: MOD_RANGED_ATTACK_POWER).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins={{4,208u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,9u},{81,4294967290u},{82,29u},{86,1u},{87,1u},{88,1u},{95,107u},{96,107u},{97,108u},{110,12u},{111,12u},{112,3u},{123,262144u},{125,524288u},{127,8192u},{128,1048576u},{130,4096u},{133,3523u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}};
    if(d.allowableClasses!=4||d.talentId!=2138||d.talentRank!=1||d.id!=53265)return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins)||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    const auto mod=[&](unsigned k,uint8_t op,bool pct,int32_t amount,std::array<uint32_t,3> mask) {
        auto& m=d.passiveCastModifiers[k];m.operation=op;m.percentage=pct;m.active=true;m.anyDirection=true;m.amount=amount;m.mask=mask;
    };
    mod(0,12,false,10,{0,0x40000u,0});mod(1,12,false,-5,{0x80000u,0,0x2000u});mod(2,3,true,30,{0x100000u,0,0x1000u});
    d.passiveDemonAbilityMods=true;d.spellFamily=9;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientNoxiousStingsTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Noxious Stings: ADD_FLAT_MODIFIER SPELLMOD_EFFECT2 +1/2/3 on Serpent Sting (flags[0] 0x4000: its zero
    // MOD_DAMAGE_FROM_CASTER) and OVERRIDE_CLASS_SCRIPTS 7991/7990/7989 (a dispelled sting copied to the dispeller for
    // 16/25/50 % of its duration - no creature here dispels a character's aura, so that part reads nothing).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins[3]={{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{81,15u},{86,1u},{87,1u},{95,107u},{96,112u},{110,12u},{111,7991u},{122,16384u},{126,4096u},{133,3521u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,1u},{81,24u},{86,1u},{87,1u},{95,107u},{96,112u},{110,12u},{111,7990u},{122,16384u},{126,4096u},{133,3521u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,2u},{81,49u},{86,1u},{87,1u},{95,107u},{96,112u},{110,12u},{111,7989u},{122,16384u},{126,4096u},{133,3521u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}};
    constexpr uint32_t ids[]={53295,53296,53297};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=4||d.talentId!=2141||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1])||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveNoxiousStingsPct=uint8_t(rank);d.spellFamily=9;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientHunterFrenzyTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Frenzy: ADD_FLAT_MODIFIER SPELLMOD_CHANCE_OF_SUCCESS +20..100 on the pet's Tamed Pet Passive 07 (flags[0]
    // 0x80000000: its PROC_TRIGGER_SPELL of Frenzy Effect at chance 0).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins[5]={{{4,464u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,19u},{86,1u},{95,107u},{107,2147483648u},{110,18u},{122,2147483648u},{133,1562u},{208,9u},{216,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,39u},{86,1u},{95,107u},{107,2147483648u},{110,18u},{122,2147483648u},{133,1562u},{208,9u},{216,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,59u},{86,1u},{95,107u},{107,2147483648u},{110,18u},{122,2147483648u},{133,1562u},{208,9u},{216,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,79u},{86,1u},{95,107u},{107,2147483648u},{110,18u},{122,2147483648u},{133,1562u},{208,9u},{216,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{40,21u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,99u},{86,1u},{95,107u},{107,2147483648u},{110,18u},{122,2147483648u},{133,1562u},{208,9u},{216,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}}};
    constexpr uint32_t ids[]={19621,19622,19623,19624,19625};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=4||d.talentId!=1397||!rank||rank>5||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1])||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passivePetFrenzyChance=uint8_t(20*rank);d.spellFamily=9;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientKindredSpiritsTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Kindred Spirits: two DUMMY effects whose spell_pet_auras rows give the pet 57447..57458 (MOD_DAMAGE_PERCENT_DONE
    // +4..20 %) and 57485..57475 (APPLY_AREA_AURA_OWNER MOD_INCREASE_SPEED +2..10 %).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins[5]={{{4,208u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{76,1u},{80,3u},{81,1u},{82,4294967295u},{86,1u},{87,1u},{95,4u},{96,4u},{110,1u},{111,12u},{122,4096u},{125,524288u},{128,1048576u},{133,3559u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},{{4,208u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{76,1u},{80,7u},{81,3u},{82,4294967295u},{86,1u},{87,1u},{95,4u},{96,4u},{110,1u},{111,12u},{122,4096u},{125,524288u},{128,1048576u},{133,3559u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},{{4,208u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{76,1u},{80,11u},{81,5u},{82,4294967295u},{86,1u},{87,1u},{95,4u},{96,4u},{110,1u},{111,12u},{122,4096u},{125,524288u},{128,1048576u},{133,3559u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},{{4,208u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{76,1u},{80,15u},{81,7u},{82,4294967295u},{86,1u},{87,1u},{95,4u},{96,4u},{110,1u},{111,12u},{122,4096u},{125,524288u},{128,1048576u},{133,3559u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},{{4,208u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{76,1u},{80,19u},{81,9u},{82,4294967295u},{86,1u},{87,1u},{95,4u},{96,4u},{110,1u},{111,12u},{122,4096u},{125,524288u},{128,1048576u},{133,3559u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}};
    constexpr uint32_t ids[]={56314,56315,56316,56317,56318},speed[]={57485,57484,57483,57482,57475};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=4||d.talentId!=2227||!rank||rank>5||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1])||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passivePetKindredPct=uint8_t(4*rank);d.passiveKindredSpeedSpell=speed[rank-1];d.spellFamily=9;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientSpiritBondTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Spirit Bond: two DUMMY effects; spell_pet_auras gives the pet 19579 / 24529 (APPLY_AREA_AURA_OWNER of
    // OBS_MOD_HEALTH +1/2 % every 10 s and MOD_HEALING_PCT +5/10 % within 100 yd).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins[2]={{{4,328128u},{5,1024u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,4294967295u},{81,4u},{86,1u},{87,1u},{90,5u},{95,4u},{96,4u},{111,127u},{133,960u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,8u}},{{4,328144u},{5,1024u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,4294967295u},{81,9u},{86,1u},{87,1u},{90,5u},{95,4u},{96,4u},{111,127u},{133,960u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,8u}}};
    constexpr uint32_t ids[]={19578,20895},auras[]={19579,24529};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=4||d.talentId!=1388||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1])||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveSpiritBondSpell=auras[rank-1];d.passiveSpiritBondHealPct=uint8_t(rank);d.passiveSpiritBondTakenPct=uint8_t(5*rank);
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientFocusedFireTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Focused Fire: a DUMMY whose spell_pet_auras row gives the pet 35060 / 35061 (APPLY_AREA_AURA_OWNER of
    // MOD_DAMAGE_PERCENT_DONE +1/2 %) and a DUMMY of +10/20 on Kill Command (flags[1] 0x800) no script reads.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins[2]={{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,3u},{72,6u},{74,1u},{75,1u},{81,9u},{86,1u},{87,1u},{96,4u},{111,12u},{122,134217728u},{126,2048u},{133,2221u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,3u},{72,6u},{74,1u},{75,1u},{80,1u},{81,19u},{86,1u},{87,1u},{96,4u},{111,12u},{122,134217728u},{126,2048u},{133,2221u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}}};
    constexpr uint32_t ids[]={35029,35030},auras[]={35060,35061};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=4||d.talentId!=1624||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1])||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveFocusedFireSpell=auras[rank-1];d.spellFamily=9;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedMendPetTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Mend Pet: ADD_PCT_MODIFIER SPELLMOD_COST -10/-20 % on Mend Pet (flags[0] 0x800000) and a DUMMY of
    // 25/50 % that Mend Pet's tick reads to cleanse one of the pet's harmful effects - no creature here lays an aura on a
    // pet, so that part has nothing to cleanse.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins[2]={{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,24u},{81,4294967285u},{86,1u},{87,1u},{95,4u},{96,108u},{110,4086u},{111,14u},{122,8388608u},{125,8388608u},{133,267u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,49u},{81,4294967275u},{86,1u},{87,1u},{95,4u},{96,108u},{110,4087u},{111,14u},{122,8388608u},{125,8388608u},{133,267u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}};
    constexpr uint32_t ids[]={19572,19573};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=4||d.talentId!=1385||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1])||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    auto& m=d.passiveCastModifiers[0];m.operation=14;m.percentage=true;m.active=true;m.amount=-10*int32_t(rank);m.mask={0x800000u,0,0};
    d.spellFamily=9;d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientInvigorationTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Invigoration: the DUMMY (icon 3487) of 50/100 spell_hun_invigoration reads when the pet's 53397 procs 53412.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins[2]={{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,49u},{86,1u},{95,4u},{110,8u},{123,134217728u},{126,64u},{133,3487u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,99u},{86,1u},{95,4u},{110,8u},{126,64u},{133,3487u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}}};
    constexpr uint32_t ids[]={53252,53253};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=4||d.talentId!=2136||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1])||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveInvigorationChance=uint8_t(50*rank);d.spellFamily=9;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientCobraStrikesTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Cobra Strikes: PROC_TRIGGER_SPELL of 53257 at 20/40/60 % (spell_proc -53256: Arcane Shot flags[0] 0x800, Steady
    // Shot and Kill Shot flags[1] 0x800001, HIT, CRITICAL; spell_hun_cobra_strikes casts it with its StackAmount of 2).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins[3]={{{4,464u},{28,1u},{34,69952u},{35,20u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,19u},{81,4294967295u},{86,1u},{95,42u},{110,18u},{116,53257u},{123,32u},{126,64u},{133,2936u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}},{{4,464u},{28,1u},{34,69952u},{35,40u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,39u},{81,4294967295u},{86,1u},{95,42u},{110,18u},{116,53257u},{123,32u},{126,64u},{133,2936u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}},{{4,464u},{28,1u},{34,69952u},{35,60u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,59u},{81,4294967295u},{86,1u},{95,42u},{110,18u},{116,53257u},{123,32u},{126,64u},{133,2936u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}}};
    constexpr uint32_t ids[]={53256,53259,53260};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=4||d.talentId!=2137||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1])||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveCobraStrikesChance=uint8_t(20*rank);d.spellFamily=9;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientEntrapmentTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Entrapment: PROC_TRIGGER_SPELL of 19185 / 64803 / 64804 (MOD_ROOT 2/3/4 s, 10 yd around the trap).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins[3]={{{4,464u},{7,67108864u},{28,1u},{34,2097152u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,1u},{86,1u},{95,42u},{116,19185u},{133,20u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}},{{4,464u},{7,67108864u},{28,1u},{34,2097152u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,3u},{86,1u},{95,42u},{116,64803u},{133,20u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}},{{4,464u},{7,67108864u},{28,1u},{34,2097152u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,5u},{86,1u},{95,42u},{116,64804u},{133,20u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}}};
    constexpr uint32_t ids[]={19184,19387,19388},roots[]={19185,64803,64804};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=4||d.talentId!=1304||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1])||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveEntrapmentSpell=roots[rank-1];d.passiveEntrapmentMs=uint16_t(1000*(rank+1));d.spellFamily=9;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientLockAndLoadTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Lock and Load: PROC_TRIGGER_SPELL of 56453 at 33/66/100 % on a frost trap's activation and a DUMMY of 2/4/6 %
    // for a periodic tick (spell_hun_lock_and_load, spell_proc -56342: 22 s cooldown).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins[3]={{{4,464u},{8,524288u},{28,1u},{34,2359296u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,32u},{81,1u},{82,21u},{86,1u},{87,1u},{95,42u},{96,4u},{97,4u},{110,2u},{116,56453u},{133,3579u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},{{4,464u},{8,524288u},{28,1u},{34,2359296u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,65u},{81,3u},{86,1u},{87,1u},{95,42u},{96,4u},{110,2u},{116,56453u},{133,3579u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}},{{4,464u},{8,524288u},{28,1u},{34,2359296u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,99u},{81,5u},{86,1u},{87,1u},{95,42u},{96,4u},{110,2u},{116,56453u},{133,3579u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}}};
    constexpr uint32_t ids[]={56342,56343,56344};constexpr uint8_t trap[]={33,66,100};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=4||d.talentId!=1306||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1])||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveLockAndLoadTrapChance=trap[rank-1];d.passiveLockAndLoadTickChance=uint8_t(2*rank);d.spellFamily=9;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientTntTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // T.N.T.: ADD_PCT_MODIFIER SPELLMOD_DAMAGE +2/4/6 % on Explosive Shot, Immolation and Explosive Trap (flags[0] 0x4,
    // flags[1] 0x80000000 (and 0x8000000 at rank 3), flags[2] 0x240) and SPELLMOD_DOT +2/4/6 % on Black Arrow and the trap
    // effects (flags[0] 0x4, flags[1] 0x8000000, flags[2] 0x20000); its DUMMY (icon 355, 33/66/100) has no reader.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins[3]={{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,32u},{81,1u},{82,1u},{86,1u},{87,1u},{88,1u},{95,4u},{96,108u},{97,108u},{112,22u},{125,4u},{126,2147483648u},{127,576u},{128,4u},{129,134217728u},{130,131072u},{133,355u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,65u},{81,3u},{82,3u},{86,1u},{87,1u},{88,1u},{95,4u},{96,108u},{97,108u},{112,22u},{125,4u},{126,2147483648u},{127,576u},{128,4u},{129,134217728u},{130,131072u},{133,355u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,99u},{81,5u},{82,5u},{86,1u},{87,1u},{88,1u},{95,4u},{96,108u},{97,108u},{112,22u},{125,4u},{126,2281701376u},{127,576u},{128,4u},{129,134217728u},{130,131072u},{133,355u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}};
    constexpr uint32_t ids[]={56333,56336,56337};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=4||d.talentId!=2229||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1])||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    auto& damage=d.passiveCastModifiers[0];damage.operation=0;damage.percentage=true;damage.active=true;damage.amount=2*int32_t(rank);
    damage.mask={0x4u,rank==3?0x88000000u:0x80000000u,0x240u};
    auto& dot=d.passiveCastModifiers[1];dot.operation=22;dot.percentage=true;dot.active=true;dot.amount=2*int32_t(rank);dot.mask={0x4u,0x8000000u,0x20000u};
    d.spellFamily=9;d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientBurningDeterminationTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Burning Determination: PROC_TRIGGER_SPELL of 54748 at 50/100 % on a taken spell (ProcFlags 0x22220) whose
    // effects carry MECHANIC_INTERRUPT or MECHANIC_SILENCE (spell_mage_burning_determination).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins[2]={{{4,262352u},{7,67108864u},{11,1073741824u},{28,1u},{34,139808u},{35,50u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{110,6971u},{116,54748u},{122,8388612u},{123,65536u},{128,262144u},{133,2019u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,4u}},{{4,262352u},{7,67108864u},{11,1073741824u},{28,1u},{34,139808u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,42u},{110,6971u},{116,54748u},{122,8388612u},{123,65536u},{128,262144u},{133,2019u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,4u}}};
    constexpr uint32_t ids[]={54747,54749};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=128||d.talentId!=2212||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1])||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveBurningDeterminationChance=uint8_t(50*rank);d.spellFamily=3;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientAstralShiftTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Astral Shift: SCHOOL_ABSORB of 10/20/30 % (spell_sha_astral_shift: unlimited, only while stunned, feared or
    // silenced) and PROC_TRIGGER_SPELL of 52179, its visual dummy.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins[3]={{{4,262352u},{7,67108864u},{8,524288u},{28,1u},{34,174624u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{80,9u},{86,1u},{87,1u},{95,69u},{96,42u},{110,127u},{117,52179u},{122,4194325u},{133,3066u},{208,11u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,262352u},{7,67108864u},{8,524288u},{28,1u},{34,174624u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{80,19u},{86,1u},{87,1u},{95,69u},{96,42u},{110,127u},{117,52179u},{122,4194325u},{133,3066u},{208,11u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,262336u},{7,67108864u},{8,524288u},{28,1u},{34,174624u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{80,29u},{86,1u},{87,1u},{95,69u},{96,42u},{110,127u},{117,52179u},{122,4194325u},{133,3066u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}};
    constexpr uint32_t ids[]={51474,51478,51479};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=64||d.talentId!=2050||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1])||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveAstralShiftPct=uint8_t(10*rank);d.spellFamily=11;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientFrozenPowerTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Frozen Power: ADD_FLAT_MODIFIER SPELLMOD_EFFECT3 +5/10 on Frostbrand Attack (flags[0] 0x1000000) - its
    // MOD_DAMAGE_FROM_CASTER of 0; EFFECT1 a DUMMY of 50/100 - spell_sha_frozen_power's chance for Freeze (63685).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins[2]={{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,4u},{81,49u},{86,1u},{87,1u},{95,107u},{96,4u},{110,23u},{122,16777216u},{126,4u},{128,8388608u},{133,3780u},{208,11u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,9u},{81,99u},{86,1u},{87,1u},{95,107u},{96,4u},{110,23u},{122,16777216u},{126,4u},{128,8388608u},{133,3780u},{208,11u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}};
    constexpr uint32_t ids[]={63373,63374};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=64||d.talentId!=2263||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1])||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveFrozenPowerPct=uint8_t(5*rank);d.passiveFrozenPowerChance=uint8_t(50*rank);d.spellFamily=11;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientStormEarthAndFireTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Storm, Earth and Fire: ADD_FLAT_MODIFIER SPELLMOD_COOLDOWN -0.75/1.5/2.5 s on Chain Lightning (flags[0] 0x2),
    // a DUMMY of 33/66/100 - spell_sha_earthbind_totem's chance for Earthgrab - and ADD_PCT_MODIFIER SPELLMOD_DOT
    // +20/40/60 % on Flame Shock (flags[0] 0x10000000).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins[3]={{{4,464u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,4294966545u},{81,32u},{82,19u},{86,1u},{87,1u},{88,1u},{95,107u},{96,4u},{97,108u},{110,11u},{111,5u},{112,22u},{122,2u},{125,1048576u},{126,134217728u},{128,268435456u},{133,3063u},{208,11u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,464u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,4294965795u},{81,65u},{82,39u},{86,1u},{87,1u},{88,1u},{95,107u},{96,4u},{97,108u},{110,11u},{111,5u},{112,22u},{122,2u},{125,1048576u},{126,134217728u},{128,268435456u},{133,3063u},{208,11u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,464u},{28,1u},{35,101u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,4294964795u},{81,99u},{82,59u},{86,1u},{87,1u},{88,1u},{95,107u},{96,4u},{97,108u},{110,11u},{111,5u},{112,22u},{122,2u},{125,1048576u},{126,134217728u},{128,268435456u},{133,3063u},{208,11u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}};
    constexpr uint32_t ids[]={51483,51485,51486};
    constexpr int32_t cooldown[]={750,1500,2500};constexpr uint8_t chance[]={33,66,100};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=64||d.talentId!=2052||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1])||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    auto& cd=d.passiveCastModifiers[0];cd.operation=11;cd.percentage=false;cd.active=true;cd.amount=-cooldown[rank-1];cd.mask={0x2u,0,0};
    auto& dot=d.passiveCastModifiers[1];dot.operation=22;dot.percentage=true;dot.active=true;dot.amount=int32_t(20*rank);dot.mask={0x10000000u,0,0};
    d.passiveEarthgrabChance=chance[rank-1];d.spellFamily=11;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientEarthenPowerTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Earthen Power: a DUMMY (icon 2289) of 50/100 - spell_sha_earthbind_totem's chance per pulse for 59566; EFFECT1
    // a DUMMY of the same amount the script never reads.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins[2]={{{4,448u},{28,1u},{35,101u},{38,50u},{39,50u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,49u},{81,49u},{86,1u},{87,1u},{95,4u},{96,108u},{111,3u},{125,1048576u},{133,2289u},{205,133u},{208,11u},{214,1u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,448u},{28,1u},{35,101u},{38,1u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,99u},{81,99u},{86,1u},{87,1u},{95,4u},{96,108u},{111,3u},{125,1048576u},{133,2289u},{205,133u},{208,11u},{214,1u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}};
    constexpr uint32_t ids[]={51523,51524};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=64||d.talentId!=2056||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1])||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveEarthenPowerChance=uint8_t(50*rank);d.spellFamily=11;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientRenewedHopeTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Renewed Hope: OVERRIDE_CLASS_SCRIPTS 7997/7998 of 2/4 (Unit::SpellTakenCritChance: the priest's Flash Heal,
    // Greater Heal and Penance at a target with Weakened Soul) and PROC_TRIGGER_SPELL of 63944 on Power Word: Shield.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins[2]={{{4,464u},{28,1u},{34,16384u},{35,50u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{76,1u},{80,1u},{81,4294967295u},{82,14u},{86,1u},{87,1u},{95,112u},{96,42u},{110,7997u},{117,63944u},{122,4096u},{123,65536u},{125,1u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}},{{4,464u},{28,1u},{34,16384u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{76,1u},{80,3u},{81,4294967295u},{82,14u},{86,1u},{87,1u},{95,112u},{96,42u},{110,7998u},{117,63944u},{122,4096u},{123,65536u},{125,1u},{208,6u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}}};
    constexpr uint32_t ids[]={57470,57472};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=16||d.talentId!=2235||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1])||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveRenewedHopeCrit=uint8_t(2*rank);d.passiveRenewedHopeChance=uint8_t(50*rank);d.spellFamily=6;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedSpellReflectionTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Spell Reflection: EFFECT1 a DUMMY of 2/4 - the party members spell_warr_improved_spell_reflection's
    // 59725 reaches; EFFECT2 MOD_ATTACKER_SPELL_HIT_CHANCE -2/4 of every magic school (126).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins[2]={{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,4294967295u},{81,1u},{82,4294967293u},{87,1u},{88,1u},{96,4u},{97,186u},{112,126u},{123,2u},{208,4u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,4294967295u},{81,3u},{82,4294967291u},{87,1u},{88,1u},{96,4u},{97,186u},{112,126u},{123,2u},{208,4u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}};
    constexpr uint32_t ids[]={59088,59089};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1||d.talentId!=2247||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1])||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveSpellReflectTargets=uint8_t(2*rank);d.passiveAttackerSpellHitPct=uint8_t(2*rank);d.passiveAttackerSpellHitMask=126;d.spellFamily=4;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedDemonicTacticsTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Demonic Tactics: a DUMMY of 10/20/30 that SpellInfoCorrections splits into EFFECT1 / EFFECT2 spell
    // modifiers on the demon's passive - its spell and melee critical take that percent of the warlock's.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins[3]={{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{76,1u},{80,9u},{81,4294967295u},{82,4294967295u},{86,1u},{95,4u},{110,15u},{122,524773u},{123,8884224u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{76,1u},{80,19u},{81,4294967295u},{82,4294967295u},{86,1u},{95,4u},{110,15u},{122,524773u},{123,8884224u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{76,1u},{80,29u},{81,4294967295u},{82,4294967295u},{86,1u},{95,4u},{110,15u},{122,524773u},{123,8884224u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}};
    constexpr uint32_t ids[]={54347,54348,54349};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=256||d.talentId!=1882||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1])||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passivePetOwnerCritPct=uint8_t(10*rank);d.spellFamily=5;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientTouchedByTheLightTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Touched by the Light: MOD_SPELL_DAMAGE_OF_STAT_PERCENT and MOD_SPELL_HEALING_OF_STAT_PERCENT of 20/40/60 % of
    // Strength (MiscValueB 0) on the magic schools, and MOD_CRITICAL_HEALING_AMOUNT +10/20/30 %.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins[3]={{{4,464u},{28,1u},{35,10u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,19u},{81,9u},{82,19u},{86,1u},{87,1u},{88,1u},{95,174u},{96,50u},{97,175u},{110,126u},{111,126u},{122,2048u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,464u},{28,1u},{35,10u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,39u},{81,19u},{82,39u},{86,1u},{87,1u},{88,1u},{95,174u},{96,50u},{97,175u},{110,126u},{111,126u},{122,2048u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,464u},{28,1u},{35,10u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,59u},{81,29u},{82,59u},{86,1u},{87,1u},{88,1u},{95,174u},{96,50u},{97,175u},{110,126u},{111,126u},{122,2048u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}};
    constexpr uint32_t ids[]={53590,53591,53592};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=2||d.talentId!=2195||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1])||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveSpellPowerStatPct=uint8_t(20*rank);d.passiveSpellPowerStatMask=126;d.passiveSpellPowerStat=0;
    d.passiveHealingStatPct=uint8_t(20*rank);d.passiveHealingStat=0;d.passiveCritHealAmountPct=uint8_t(10*rank);d.spellFamily=10;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientSanctifiedWrathTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Sanctified Wrath: ADD_FLAT_MODIFIER SPELLMOD_COOLDOWN -30/60 s on Avenging Wrath (flags[1] 0x2000), SPELLMOD_CRITICAL_CHANCE
    // +25/50 on Hammer of Wrath (flags[1] 0x80), and a DUMMY of 25/50 spell_pal_avenging_wrath gives 57318.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins[2]={{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,4294937295u},{81,24u},{82,24u},{86,1u},{87,1u},{88,1u},{95,107u},{96,107u},{97,4u},{110,11u},{111,7u},{123,8192u},{126,128u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,4294907295u},{81,49u},{82,49u},{86,1u},{87,1u},{88,1u},{95,107u},{96,107u},{97,4u},{110,11u},{111,7u},{123,8192u},{126,128u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}};
    constexpr uint32_t ids[]={53375,53376};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=2||d.talentId!=2147||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1])||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    auto& cd=d.passiveCastModifiers[0];cd.operation=11;cd.percentage=false;cd.active=true;cd.amount=-int32_t(30000*rank);cd.mask={0,0x2000u,0};
    auto& crit=d.passiveCastModifiers[1];crit.operation=7;crit.percentage=false;crit.active=true;crit.amount=int32_t(25*rank);crit.mask={0,0x80u,0};
    d.passiveSanctifiedWrathPct=uint8_t(25*rank);d.spellFamily=10;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientSavageCombatTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Savage Combat: MOD_ATTACK_POWER_PCT +2/4 % and PROC_TRIGGER_SPELL of 58684 / 58683 (MOD_DAMAGE_PERCENT_TAKEN
    // physical +2/4 %) at the target of the rogue's poisons.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins[2]={{{4,464u},{7,67108864u},{28,1u},{34,69632u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{81,1u},{86,1u},{87,1u},{95,42u},{96,166u},{110,127u},{116,58684u},{122,4194304u},{125,4194304u},{208,8u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}},{{4,464u},{7,67108864u},{28,1u},{34,69632u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,1u},{81,3u},{86,1u},{87,1u},{95,42u},{96,166u},{110,127u},{116,58683u},{122,4194304u},{125,4194304u},{208,8u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}}};
    using C=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const C childPins[2]={{{6,4u},{7,131072u},{28,1u},{32,4718592u},{35,101u},{39,1u},{40,21u},{46,13u},{68,4294967295u},{71,6u},{74,1u},{80,1u},{86,6u},{95,87u},{110,1u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{6,4u},{7,131072u},{28,1u},{32,4718592u},{35,101u},{39,1u},{40,21u},{46,13u},{68,4294967295u},{71,6u},{74,1u},{80,3u},{86,6u},{95,87u},{110,1u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}};
    constexpr uint32_t ids[]={51682,58413},children[]={58684,58683};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=8||d.talentId!=2074||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1])||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,children[rank-1]);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),children[rank-1],childPins[rank-1]))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveAttackPowerPct=uint8_t(2*rank);d.passiveSavageCombatChild=children[rank-1];d.passiveSavageCombatPct=uint8_t(2*rank);d.spellFamily=8;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientMasterPoisonerTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Master Poisoner: PROC_TRIGGER_SPELL_WITH_VALUE of 45176 (server-side MOD_CRIT_CHANCE_FOR_CASTER) with 1/2/3,
    // MOD_AURA_DURATION_BY_DISPEL_NOT_STACK -17/34/50 % on poisons, and a DUMMY of 33/66/100 Envenom's arm reads.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins[3]={{{4,464u},{7,67108864u},{28,1u},{34,69632u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{76,1u},{81,4294967278u},{82,32u},{86,1u},{87,1u},{95,231u},{96,246u},{110,23u},{111,4u},{116,45176u},{123,524288u},{129,8u},{208,8u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,464u},{7,67108864u},{28,1u},{34,69632u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{76,1u},{80,1u},{81,4294967261u},{82,65u},{86,1u},{87,1u},{95,231u},{96,246u},{110,23u},{111,4u},{116,45176u},{123,524288u},{129,8u},{208,8u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,464u},{7,67108864u},{28,1u},{34,69632u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{76,1u},{80,2u},{81,4294967245u},{82,99u},{86,1u},{87,1u},{95,231u},{96,246u},{110,23u},{111,4u},{116,45176u},{123,524288u},{208,8u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}};
    constexpr uint32_t ids[]={31226,31227,58410};
    constexpr int8_t duration[]={-17,-34,-50};constexpr uint8_t keep[]={33,66,100};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=8||d.talentId!=1715||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1])||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveDispelDuration={};d.passiveDispelDuration[0]={uint8_t(4),duration[rank-1]};
    d.passiveMasterPoisonerCrit=uint8_t(rank);d.passiveMasterPoisonerKeepChance=keep[rank-1];d.spellFamily=8;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientPredatoryStrikesTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Predatory Strikes: DUMMYs (icon 1563) of 50/100/150 % (x level) and 7/14/20 % (the weapon's feral attack power) the
    // druid's attack power reads in a feral form, and ADD_TARGET_TRIGGER of Predatory Swiftness (69369) at 7/14/20 per point.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins[3]={{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,49u},{81,6u},{82,4294967295u},{86,1u},{87,1u},{88,1u},{95,4u},{96,4u},{97,109u},{118,69369u},{121,1088421888u},{128,8388608u},{129,268435584u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,99u},{81,13u},{82,4294967295u},{86,1u},{87,1u},{88,1u},{95,4u},{96,4u},{97,109u},{118,69369u},{121,1095761920u},{128,8388608u},{129,268435584u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,149u},{81,19u},{82,4294967295u},{86,1u},{87,1u},{88,1u},{95,4u},{96,4u},{97,109u},{116,4294967295u},{118,69369u},{121,1101004800u},{128,8388608u},{129,268435584u},{208,7u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}};
    constexpr uint32_t ids[]={16972,16974,16975};
    constexpr uint8_t weapon[]={7,14,20};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=1024||d.talentId!=803||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1])||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passivePredatoryLevelPct=uint8_t(50*rank);d.passivePredatoryWeaponPct=weapon[rank-1];d.passivePredatorySwiftnessPerCombo=weapon[rank-1];d.spellFamily=7;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientFerociousInspirationTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Ferocious Inspiration: the pet aura's DUMMY (spell_pet_auras -> 75593 / 75446 / 75447) and ADD_PCT_MODIFIER
    // SPELLMOD_DAMAGE +3/6/9 % on Arcane Shot (flags[0] 0x800) and Steady Shot (flags[1] 0x1).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins[3]={{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,99u},{81,4294967295u},{82,2u},{86,1u},{88,1u},{95,4u},{97,108u},{110,18u},{123,32u},{126,64u},{128,2048u},{129,1u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,99u},{81,4294967295u},{82,5u},{86,1u},{88,1u},{95,4u},{97,108u},{110,18u},{123,32u},{126,64u},{128,2048u},{129,1u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,99u},{81,4294967295u},{82,8u},{86,1u},{88,1u},{95,4u},{97,108u},{110,18u},{123,32u},{126,64u},{128,2048u},{129,1u},{208,9u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}};
    constexpr uint32_t ids[]={34455,34459,34460},children[]={75593,75446,75447};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=4||d.talentId!=1800||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1])||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    auto& dmg=d.passiveCastModifiers[0];dmg.operation=0;dmg.percentage=true;dmg.active=true;dmg.amount=int32_t(3*rank);dmg.mask={0x800u,0x1u,0};
    d.passiveFerociousInspirationChild=children[rank-1];d.spellFamily=9;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientBloodwormsTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Bloodworms: PROC_TRIGGER_SPELL_WITH_VALUE of 50452 (SUMMON 28017, SummonProperties 713, 20 s) at 3/6/9 % on the
    // knight's melee hits; spell_dk_bloodworms rolls 2-4 worms, their 50453 heals her for 150 % of their damage (50454).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins[3]={{{4,464u},{28,1u},{34,20u},{35,3u},{46,1u},{68,4294967295u},{71,6u},{74,3u},{80,1u},{86,1u},{95,231u},{110,7252u},{116,50452u},{123,2048u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,8u}},{{4,464u},{28,1u},{34,20u},{35,6u},{46,1u},{68,4294967295u},{71,6u},{74,3u},{80,1u},{86,1u},{95,231u},{110,7252u},{116,50452u},{123,2048u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,8u}},{{4,464u},{28,1u},{34,20u},{35,9u},{46,1u},{68,4294967295u},{71,6u},{74,3u},{80,1u},{86,1u},{95,231u},{110,7252u},{116,50452u},{123,2048u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,8u}}};
    static const L summonPins={{4,262144u},{5,268435456u},{6,1u},{28,1u},{29,300000u},{35,101u},{38,66u},{39,66u},{40,18u},{46,4u},{68,4294967295u},{71,28u},{74,1u},{86,53u},{110,28017u},{113,713u},{205,133u},{206,1500u},{208,15u},{214,1u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,32u}};
    constexpr uint32_t ids[]={49027,49542,49543};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=1960||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1])||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,50452);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),50452,summonPins))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveBloodwormChance=uint8_t(3*rank);d.spellFamily=15;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientDeathRuneTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // spell_dk_death_rune (-54639 Blood of the North, -49208 Reaping, -49467 Death Rune Mastery): a PERIODIC_DUMMY
    // (30 s) whose proc turns the runes the spell just spent into Death Runes. spell_proc: Blood Strike (flags[0] 0x400000)
    // or Pestilence (flags[1] 0x10000) at 100 % for the first two, Death Strike (0x10) or Obliterate (flags[1] 0x20000) at
    // the client's chance for Death Rune Mastery (SpellIconID 2622: two non-Blood runes). Blood of the North's
    // ADD_PCT_MODIFIER: SPELLMOD_DAMAGE +3/6/10 % on Blood Strike and Frost Strike (flags[1] 0x4).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L north[3]={{{4,464u},{7,67108864u},{28,1u},{34,87312u},{35,30u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{76,1u},{81,2u},{86,1u},{87,1u},{95,226u},{96,108u},{98,30000u},{125,4194304u},{126,4u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,32u}},{{4,464u},{7,67108864u},{28,1u},{34,87312u},{35,60u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{76,1u},{81,5u},{86,1u},{87,1u},{95,226u},{96,108u},{98,30000u},{125,4194304u},{126,4u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,32u}},{{4,448u},{7,67108864u},{28,1u},{34,87312u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{76,1u},{81,9u},{86,1u},{87,1u},{95,226u},{96,108u},{98,30000u},{125,4194304u},{126,4u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,32u}}};
    static const L reaping[3]={{{4,464u},{7,67108864u},{28,1u},{34,69648u},{35,33u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,226u},{98,30000u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}},{{4,464u},{7,67108864u},{28,1u},{34,69648u},{35,66u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,226u},{98,30000u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}},{{4,464u},{7,67108864u},{28,1u},{34,69648u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967295u},{86,1u},{95,226u},{98,30000u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}}};
    static const L mastery[3]={{{4,464u},{7,67108864u},{28,1u},{34,87312u},{35,33u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{76,1u},{86,1u},{95,226u},{98,30000u},{208,15u},{209,16384u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,32u}},{{4,464u},{7,67108864u},{28,1u},{29,180000u},{34,87376u},{35,66u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{86,1u},{95,226u},{98,30000u},{206,1500u},{208,15u},{209,16384u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,32u}},{{4,464u},{7,67108864u},{28,1u},{29,180000u},{34,87376u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{86,1u},{87,1u},{88,1u},{95,226u},{98,30000u},{206,1500u},{208,15u},{209,16384u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,32u}}};
    constexpr uint32_t northIds[]={54639,54638,54637},reapingIds[]={49208,56834,56835},masteryIds[]={49467,50033,50034};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||!rank||rank>3)return false;
    const bool isNorth=d.talentId==2210,isReaping=d.talentId==2001,isMastery=d.talentId==2086;
    const uint32_t* ids=isNorth?northIds:isReaping?reapingIds:isMastery?masteryIds:nullptr;
    if(!ids||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,(isNorth?north:isReaping?reaping:mastery)[rank-1])||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    if(isNorth) {
        constexpr int32_t amounts[]={3,6,10};
        auto& dmg=d.passiveCastModifiers[0];dmg.operation=0;dmg.percentage=true;dmg.active=true;dmg.amount=amounts[rank-1];dmg.mask={0x400000u,0x4u,0};
    }
    d.passiveDeathRuneKind=isMastery?2:1;
    d.passiveDeathRuneChance=uint8_t(isMastery?(rank==3?100:33*rank):100);
    d.passiveDeathRuneMask=isMastery?std::array<uint32_t,3>{0x10u,0x20000u,0}:std::array<uint32_t,3>{0x400000u,0x10000u,0};
    d.spellFamily=15;d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientDivineGuardianTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Divine Guardian: PROC_TRIGGER_SPELL_WITH_VALUE of 70940 (-10 / -20) on Divine Sacrifice (spell_proc -53527),
    // ADD_PCT_MODIFIER SPELLMOD_DURATION +50/100 % and SPELLMOD_EFFECT1 +10/20 % on Sacred Shield (flags[1] 0x80000).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins[2]={{{4,464u},{28,1u},{34,16384u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,4294967285u},{81,49u},{82,9u},{86,1u},{87,1u},{88,1u},{95,231u},{96,108u},{97,108u},{110,3u},{111,1u},{112,3u},{116,70940u},{124,4u},{126,524288u},{129,524288u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,464u},{28,1u},{34,16384u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,4294967275u},{81,99u},{82,19u},{86,1u},{87,1u},{88,1u},{95,231u},{96,108u},{97,108u},{110,3u},{111,1u},{112,3u},{116,70940u},{124,4u},{126,524288u},{129,524288u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}};
    constexpr uint32_t ids[]={53527,53530};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=2||d.talentId!=2281||!rank||rank>2||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1])||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    auto& duration=d.passiveCastModifiers[0];duration.operation=1;duration.percentage=true;duration.active=true;duration.amount=int32_t(50*rank);duration.mask={0,0x80000u,0};
    auto& absorb=d.passiveCastModifiers[1];absorb.operation=3;absorb.percentage=true;absorb.active=true;absorb.amount=int32_t(10*rank);absorb.mask={0,0x80000u,0};
    d.passiveDivineGuardianPct=uint8_t(10*rank);d.spellFamily=10;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientTitansGripTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Titan's Grip: SPELL_EFFECT_TITAN_GRIP (Player::SetCanTitanGrip, two-handed axes, maces and swords in one hand)
    // casting 49152 - MOD_DAMAGE_PERCENT_DONE physical, -10 % while a two-hander shares the hands (CalculateAmount).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins={{4,448u},{28,1u},{35,101u},{46,1u},{68,2u},{69,41395u},{70,6291456u},{71,155u},{72,140u},{76,1u},{82,4294967295u},{86,1u},{87,1u},{110,49152u},{117,50483u},{128,778044516u},{129,17733u},{208,4u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}};
    static const L penalty={{4,448u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294967285u},{86,1u},{95,79u},{110,1u},{122,778044516u},{123,17733u},{208,4u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}};
    if(d.allowableClasses!=1||d.talentId!=1867||d.talentRank!=1||d.id!=46917)return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins)||!warriorProgressionSelfTables(t))return false;
    const auto child=Tables::lookup(t.spellIndex,49152);
    if(child<0||!warriorProgressionSourceMatches(t,uint32_t(child),49152,penalty))return false;
    d.proc={};d.passiveCastModifiers={};d.requiredItemClass=-1;d.requiredItemSubclasses=0;d.requiredInventoryTypes=0;
    d.passiveTitansGripPenaltyPct=10;d.spellFamily=4;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientHonorAmongThievesTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Honor Among Thieves: APPLY_AREA_AURA_PARTY (100 yd) of PROC_TRIGGER_SPELL 52916 - spell_rog_honor_among_thieves
    // has the member cast it at the rogue, whose apply casts 51699 (one combo point at her selection, a 1 s aura that
    // blocks the next). spell_proc: 33/66/100 %, damage or heal, FINISH, CRITICAL, 1 s cooldown; the client's ProcFlags.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins[3]={{{4,464u},{7,67109120u},{8,524288u},{28,1u},{34,349520u},{35,100u},{46,1u},{68,4294967295u},{71,35u},{74,1u},{75,1u},{80,32u},{81,4294967295u},{86,1u},{92,12u},{95,42u},{116,52916u},{125,33554436u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,464u},{7,67109120u},{8,524288u},{28,1u},{34,349520u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,35u},{74,1u},{75,1u},{80,65u},{81,4294967295u},{86,1u},{92,12u},{95,42u},{116,52916u},{125,33554436u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}},{{4,464u},{7,67109120u},{8,524288u},{28,1u},{34,349456u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,35u},{74,1u},{75,1u},{80,99u},{81,4294967295u},{86,1u},{92,12u},{95,42u},{116,52916u},{125,33554436u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}}};
    static const L comboPins={{4,136314896u},{5,268436480u},{6,4u},{7,393216u},{9,64u},{10,1028u},{28,1u},{35,101u},{40,36u},{46,6u},{68,4294967295u},{71,80u},{72,6u},{74,1u},{86,6u},{87,1u},{88,6u},{96,4u},{125,33554436u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}};
    constexpr uint32_t ids[]={51698,51700,51701};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=8||d.talentId!=2078||!rank||rank>3||d.id!=ids[rank-1])return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins[rank-1])||!warriorProgressionSelfTables(t))return false;
    const auto combo=Tables::lookup(t.spellIndex,51699);
    if(combo<0||!warriorProgressionSourceMatches(t,uint32_t(combo),51699,comboPins))return false;
    d.proc={};d.passiveCastModifiers={};d.areaAuraProfile=0;d.areaKind=0;
    constexpr uint8_t chances[]={33,66,100};
    d.passiveHonorAmongThievesChance=chances[rank-1];
    d.passiveHonorAmongThievesRanged=(t.spells->getUInt32(row,34)&0x40u)!=0; // PROC_FLAG_DONE_RANGED_AUTO_ATTACK
    d.spellFamily=8;d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientTurnTheTablesTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Turn the Tables: APPLY_AREA_AURA_RAID (100 yd) of PROC_TRIGGER_SPELL - a member's dodge, parry or block of a
    // melee attack (spell_proc -51627 HitMask 0x70) has the rogue cast 52914 / 52915 / 52910 at herself.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    constexpr uint32_t ids[]={51627,51628,51629},children[]={52914,52915,52910};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=8||d.talentId!=2066||!rank||rank>3||d.id!=ids[rank-1])return false;
    const L pins={{4,464u},{28,1u},{34,40u},{35,100u},{46,1u},{68,4294967295u},{71,65u},{74,1u},{80,2*rank-1},{86,1u},{92,12u},{95,42u},{116,children[rank-1]},{122,268558336u},{123,16u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins)||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};d.areaAuraProfile=0;d.areaKind=0;
    d.passiveTurnTheTablesChild=children[rank-1];d.spellFamily=8;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientDemonicPactTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Demonic Pact: the DUMMY spell_warl_demonic_pact reads (2..10 % of the warlock's spell power for 48090),
    // ADD_FLAT_MODIFIER SPELLMOD_CHANCE_OF_SUCCESS +100 on the demons' 53646 (flags[1] 0x100000) and
    // MOD_DAMAGE_PERCENT_DONE +2..10 % on fire and shadow (Unit::SpellPctDamageModsDone reads no class mask).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=256||d.talentId!=1885||!rank||rank>5||d.id!=47235u+rank)return false;
    const uint32_t bp=2*rank-1;
    const L pins={{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,bp},{81,99u},{82,bp},{86,1u},{87,1u},{88,1u},{95,4u},{96,107u},{97,79u},{110,12u},{111,18u},{112,36u},{123,524288u},{126,1048576u},{128,525799u},{129,8886738u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}};
    const L last={{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,bp},{81,99u},{82,bp},{86,1u},{87,1u},{88,1u},{95,4u},{96,107u},{97,79u},{110,12u},{111,18u},{112,36u},{123,524288u},{126,1048576u},{128,525799u},{129,8886738u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}};
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==5?last:pins)||!warriorProgressionSelfTables(t))return false; // rank 5 has no EffectDamageMultiplier[0]
    d.proc={};d.passiveCastModifiers={};
    d.passiveDemonicPactPct=uint8_t(2*rank);d.passiveSchoolDonePct=uint8_t(2*rank);d.passiveSchoolDoneMask=36;
    d.spellFamily=5;d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientMasterConjurorTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Master Conjuror: ADD_PCT_MODIFIER SPELLMOD_EFFECT3 +150/300 % on the Firestone (flags[0] 0x200000) and the
    // Spellstone (0x20000) equip spells; localItemEnchantTotals reads it on the stones' MOD_RATING.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=256||d.talentId!=1261||!rank||rank>2||d.id!=(rank==1?18767u:18768u))return false;
    const uint32_t bp=rank==1?149u:299u;
    const L pins={{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,bp},{81,bp},{86,1u},{87,1u},{95,108u},{96,108u},{110,23u},{111,23u},{122,2097152u},{125,131072u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins)||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveMasterConjurorPct=uint16_t(bp+1);d.spellFamily=5;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientMasterDemonologistTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Master Demonologist: a DUMMY - spell_pet_auras gives the summoned demon its rank's aura by entry (416 Imp,
    // 417 Felhunter, 1860 Voidwalker, 1863 Succubus, 17252 Felguard), which also reaches the warlock.
    constexpr uint32_t ids[]={23785,23822,23823,23824,23825};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=256||d.talentId!=1244||!rank||rank>5||d.id!=ids[rank-1])return false;
    if(t.spells->getUInt32(row,71)!=6||t.spells->getUInt32(row,95)!=4||t.spells->getUInt32(row,72)||t.spells->getUInt32(row,73)||
       t.spells->getUInt32(row,116)||t.spells->getUInt32(row,86)!=1||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveMasterDemonologistRank=uint8_t(rank);d.spellFamily=5;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedPaladinAuraTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Devotion Aura: ADD_PCT_MODIFIER EFFECT1 +17/34/50 % on Devotion Aura (flags[0] 0x40), ADD_FLAT_MODIFIER
    // EFFECT2 +2/4/6 there - 63514's MOD_HEALING_PCT. Improved Concentration Aura: ADD_FLAT_MODIFIER EFFECT1 +5/10/15 on
    // Concentration Aura's pushback (flags[0] 0x20000), EFFECT2 / EFFECT3 -10/20/30 - 63510's interrupt and silence durations.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=2||!rank||rank>3)return false;
    // Sanctified Retribution: ADD_FLAT_MODIFIER EFFECT2 +3 (63531's damage) and ADD_PCT_MODIFIER EFFECT1 +50 % on
    // Retribution Aura (flags[0] 0x8); Swift Retribution: ADD_FLAT_MODIFIER EFFECT3 +1/2/3 (63531's haste).
    if(d.talentId==1756) {
        const L pins={{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,2u},{81,49u},{86,1u},{87,1u},{95,107u},{96,108u},{110,12u},{111,3u},{122,8u},{125,8u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}};
        if(rank!=1||d.id!=31869||!warriorProgressionSourceMatches(t,row,d.id,pins)||!warriorProgressionSelfTables(t))return false;
        d.proc={};d.passiveCastModifiers={};
        auto& aura=d.passiveCastModifiers[0];aura.operation=3;aura.percentage=true;aura.active=true;aura.amount=50;aura.mask={8u,0,0};
        d.passiveSanctifiedRetributionPct=3;
        d.spellFamily=10;d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
    }
    if(d.talentId==2148) {
        constexpr uint32_t swiftIds[]={53379,53484,53648};
        if(d.id!=swiftIds[rank-1])return false;
        const L first={{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{81,4294967295u},{86,1u},{95,107u},{110,23u},{122,8u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}};
        const L higher={{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{75,1u},{80,rank-1},{81,4294967295u},{86,1u},{95,107u},{110,23u},{122,8u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}};
        const L& pins=rank==1?first:higher;
        if(!warriorProgressionSourceMatches(t,row,d.id,pins)||!warriorProgressionSelfTables(t))return false;
        d.proc={};d.passiveCastModifiers={};
        d.passiveSwiftRetributionPct=uint8_t(rank);
        d.spellFamily=10;d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
    }
    const bool devotion=d.talentId==1422;
    constexpr uint32_t devotionIds[]={20138,20139,20140},concentrationIds[]={20254,20255,20256};
    if(d.id!=(devotion?devotionIds:concentrationIds)[rank-1])return false;
    if(devotion) {
        constexpr uint32_t pct[]={16,33,49},flat[]={1,3,5};
        const L pins={{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,pct[rank-1]},{81,flat[rank-1]},{86,1u},{87,1u},{95,108u},{96,107u},{110,3u},{111,12u},{122,64u},{125,64u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}};
        if(!warriorProgressionSourceMatches(t,row,d.id,pins)||!warriorProgressionSelfTables(t))return false;
        d.proc={};d.passiveCastModifiers={};
        auto& armor=d.passiveCastModifiers[0];armor.operation=3;armor.percentage=true;armor.active=true;armor.amount=int32_t(pct[rank-1]+1);armor.mask={64u,0,0};
        d.passiveImprovedDevotionHealPct=uint8_t(flat[rank-1]+1);
    } else {
        const uint32_t pushback=5*rank-1,reduction=uint32_t(-1-10*int32_t(rank));
        const L pins={{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,pushback},{81,reduction},{82,reduction},{86,1u},{87,1u},{88,1u},{95,107u},{96,107u},{97,107u},{110,3u},{111,12u},{112,23u},{122,131072u},{125,131072u},{128,131072u},{208,10u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}};
        if(!warriorProgressionSourceMatches(t,row,d.id,pins)||!warriorProgressionSelfTables(t))return false;
        d.proc={};d.passiveCastModifiers={};
        auto& push=d.passiveCastModifiers[0];push.operation=3;push.percentage=false;push.active=true;push.amount=int32_t(5*rank);push.mask={0x20000u,0,0};
        d.passiveImprovedConcentrationPct=uint8_t(10*rank);
    }
    d.spellFamily=10;d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientSpiritOfRedemptionTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Spirit of Redemption: the DUMMY Unit::Kill reads (GetAuraEffectDummy(20711)) and MOD_TOTAL_STAT_PERCENTAGE
    // spirit +5 %.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    static const L pins={{4,464u},{28,1u},{35,101u},{38,30u},{39,30u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{75,1u},{81,4u},{86,1u},{87,1u},{95,4u},{96,137u},{111,4u},{208,6u},{211,512u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}};
    if(d.allowableClasses!=16||d.talentId!=1561||d.talentRank!=1||d.id!=20711)return false;
    if(!warriorProgressionSourceMatches(t,row,d.id,pins)||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveTotalStatPct={};d.passiveTotalStatPct[4]=5;d.passiveSpiritOfRedemption=true;
    d.spellFamily=6;d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientDemonicKnowledgeTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Demonic Knowledge: a DUMMY whose BasePoints spell_pet_auras gives the demon's 35696 (Unit::CastPetAura's custom
    // value); spell_warl_demonic_knowledge reads BaseAmount + DieSides: 4/8/12 % of the demon's stamina plus intellect.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    constexpr uint32_t ids[]={35691,35692,35693};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=256||d.talentId!=1263||!rank||rank>3||d.id!=ids[rank-1])return false;
    const L pins={{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4*rank-1},{86,1u},{95,4u},{122,67108864u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{231,1065353216u}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins)||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveDemonicKnowledgePct=uint8_t(4*rank);d.spellFamily=5;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientFelVitalityTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Fel Vitality: SPELLMOD_ALL_EFFECTS flat +5/10/15 on the demons' Tamed Pet Passives (flags[0] 0x18000000,
    // MOD_TOTAL_STAT_PERCENTAGE of stamina and intellect), and the warlock's MOD_INCREASE_ENERGY_PERCENT (mana) and
    // MOD_INCREASE_HEALTH_PERCENT of 1/2/3 %.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    constexpr uint32_t ids[]={18731,18743,18744};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=256||d.talentId!=1242||!rank||rank>3||d.id!=ids[rank-1])return false;
    const L first={{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,4u},{86,1u},{87,1u},{88,1u},{95,107u},{96,132u},{97,133u},{110,8u},{122,402653184u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}};
    const L higher={{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{73,6u},{74,1u},{75,1u},{76,1u},{80,5*rank-1},{81,rank-1},{82,rank-1},{86,1u},{87,1u},{88,1u},{95,107u},{96,132u},{97,133u},{110,8u},{122,402653184u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}};
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==1?first:higher)||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveFelVitalityPct=uint8_t(5*rank);d.passiveMaxManaPct=uint8_t(rank);d.passiveMaxHealthPct=uint8_t(rank);d.spellFamily=5;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientThreatOfThassarianTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Threat of Thassarian: a DUMMY whose amount (30/60/100) spell_dk_threat_of_thassarian rolls on the knight's
    // strikes (spell_proc -65661); the runtime casts the off-hand chain. Rank 3 carries an inert second DUMMY.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    constexpr uint32_t ids[]={65661,66191,66192};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=32||d.talentId!=2284||!rank||rank>3||d.id!=ids[rank-1])return false;
    const L lower={{4,464u},{28,1u},{46,1u},{68,2u},{69,41105u},{71,6u},{74,1u},{80,30*rank-1},{86,1u},{95,4u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}};
    const L top={{4,464u},{28,1u},{35,100u},{46,1u},{68,2u},{69,41105u},{71,6u},{72,3u},{74,1u},{80,99u},{86,1u},{95,4u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}};
    if(!warriorProgressionSourceMatches(t,row,d.id,rank==3?top:lower)||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    d.passiveThassarianChance=uint8_t(rank==3?100:30*rank);d.spellFamily=15;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientImprovedSuccubusTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Improved Succubus: ADD_PCT_MODIFIER SPELLMOD_CASTING_TIME -22/-44/-67 and SPELLMOD_DURATION +10/20/30 on the
    // succubus's spells (flags[0] 0x40000000: Seduction, Soothing Kiss, Lesser Invisibility), applied by her master.
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    constexpr uint32_t ids[]={18754,18755,18756};
    constexpr int32_t cast[]={-23,-45,-67};
    const uint32_t rank=d.talentRank;
    if(d.allowableClasses!=256||d.talentId!=1243||!rank||rank>3||d.id!=ids[rank-1])return false;
    const L pins={{4,464u},{28,1u},{35,101u},{46,1u},{68,4294967295u},{71,6u},{72,6u},{74,1u},{75,1u},{80,uint32_t(cast[rank-1])},{81,10*rank-1},{86,5u},{87,1u},{95,108u},{96,108u},{110,10u},{111,1u},{122,1073741824u},{125,1073741824u},{208,5u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u},{230,1065353216u},{231,1065353216u}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins)||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    auto& castMod=d.passiveCastModifiers[0];castMod.operation=10;castMod.percentage=true;castMod.active=true;castMod.amount=cast[rank-1]+1;castMod.mask={0x40000000u,0,0};
    auto& duration=d.passiveCastModifiers[1];duration.operation=1;duration.percentage=true;duration.active=true;duration.amount=int32_t(10*rank);duration.mask={0x40000000u,0,0};
    d.spellFamily=5;d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
template<class Tables>
inline bool decodeClientMasterOfGhoulsTalent(const Tables& t,uint32_t row,LocalSpellDefinition& d) {
    // Master of Ghouls: spell_dk_raise_dead's HasAura check (52150, the ghoul as a controlled pet) and the talent's
    // ADD_FLAT_MODIFIER SPELLMOD_COOLDOWN -60 s on Raise Dead (flags[0] 0x1000).
    using L=std::initializer_list<std::pair<uint32_t,uint32_t>>;
    if(d.allowableClasses!=32||d.talentId!=1984||d.talentRank!=1||d.id!=52143)return false;
    const L pins={{4,464u},{28,1u},{35,101u},{41,6u},{42,10u},{46,1u},{68,4294967295u},{71,6u},{74,1u},{80,4294907295u},{86,1u},{87,1u},{95,107u},{110,11u},{122,4096u},{126,32u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{231,1065353216u}};
    if(!warriorProgressionSourceMatches(t,row,d.id,pins)||!warriorProgressionSelfTables(t))return false;
    d.proc={};d.passiveCastModifiers={};
    auto& cooldown=d.passiveCastModifiers[0];cooldown.operation=11;cooldown.percentage=false;cooldown.active=true;cooldown.amount=-60000;cooldown.mask={0x1000u,0,0};
    d.passiveMasterOfGhouls=true;d.spellFamily=15;
    d.passive=true;d.buffSelfOnly=true;d.durationMs=0;d.unsupportedReason.clear();return true;
}
}
