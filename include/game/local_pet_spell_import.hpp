#pragma once
#include "game/local_gameplay.hpp"
#include "game/local_pet_spell.hpp"
#include "game/local_hunter_pet.hpp"
#include <algorithm>
#include <vector>
namespace wowee::game {
// Pin every non-text source column, including all three effect slots and the
// unused attribute words. A future data profile must be reviewed as a whole.
template<class Tables>
size_t importLocalPetSpells(const Tables& t,std::vector<LocalSpellDefinition>& spells) {
    if(!t.ready)return 0;
    size_t count=0;
    for(const auto& rank:kLocalPetFireboltRanks) {
        const auto row=Tables::lookup(t.spellIndex,rank.id);
        if(row<0||spells.size()>=kLocalMaxSpellDefinitions)continue;
        uint32_t hash=2166136261u;
        for(unsigned col=0;col<234;++col)if(col<136||col>=204)
            hash=(hash^t.spells->getUInt32(row,col))*16777619u;
        if(hash!=rank.sourceHash)continue;
        const auto cast=Tables::lookup(t.castIndex,t.spells->getUInt32(row,28));
        const auto range=Tables::lookup(t.rangeIndex,t.spells->getUInt32(row,46));
        if(cast<0||range<0||t.casts->getInt32(cast,2)||
           t.casts->getUInt32(cast,1)!=t.casts->getUInt32(cast,3)||
           t.ranges->getFloat(range,1)||t.ranges->getFloat(range,2)||
           t.ranges->getFloat(range,3)!=30.f||t.ranges->getFloat(range,4)!=30.f)continue;
        if(std::any_of(spells.begin(),spells.end(),[&](const auto& d){return d.id==rank.id;}))continue;
        LocalSpellDefinition d;d.id=rank.id;d.name=t.spells->getString(row,136);
        d.clientSpell=true;d.npcOnly=true;d.allowableClasses=0;
        d.schoolMask=4;d.sourceDamageClass=1;d.spellFamily=5;d.spellFamilyFlags={4096,0,0};
        d.castTimeMs=d.sourceRawCastTimeMs=t.casts->getUInt32(cast,1);
        d.sourceProjectileSpeed=t.spells->getFloat(row,47);d.range=30.f;
        d.resourceType=0;d.mana=t.spells->getUInt32(row,42);
        d.damage=t.spells->getUInt32(row,80)+1;d.damageMax=t.spells->getUInt32(row,80)+t.spells->getUInt32(row,74);
        d.damagePerLevel=t.spells->getFloat(row,77);d.baseLevel=rank.level;d.maxLevel=t.spells->getUInt32(row,37);
        d.spellLevel=rank.level;d.directEffectSlot=0;
        d.iconId=t.spells->getUInt32(row,133);d.visualId=t.spells->getUInt32(row,131);
        d.preventionType=1;d.interruptFlags=15;d.sourceDirectDamage=true;
        spells.push_back(std::move(d));++count;
    }
    // Seduction: the channelled MOD_STUN (mechanic CHARM, magic dispel) its cast places on a humanoid creature,
    // broken by damage (AuraInterruptFlags TAKE_DAMAGE), 15 s through the master's SPELLMOD_DURATION.
    if(const auto row=Tables::lookup(t.spellIndex,kLocalSeductionSpell);row>=0&&spells.size()<kLocalMaxSpellDefinitions&&
       std::none_of(spells.begin(),spells.end(),[](const auto& d){return d.id==kLocalSeductionSpell;})) {
        uint32_t hash=2166136261u;
        for(unsigned col=0;col<234;++col)if(col<136||col>=204)
            hash=(hash^t.spells->getUInt32(row,col))*16777619u;
        const auto duration=Tables::lookup(t.durationIndex,t.spells->getUInt32(row,40));
        if(hash==kLocalSeductionSourceHash&&duration>=0&&t.durations->getInt32(duration,1)==15000) {
            LocalSpellDefinition d;d.id=kLocalSeductionSpell;d.name=t.spells->getString(row,136);
            d.clientSpell=true;d.npcOnly=true;d.allowableClasses=0;
            d.schoolMask=32;d.sourceDamageClass=1;d.spellFamily=5;d.spellFamilyFlags={0x40000000u,0x10000000u,0};
            d.dispelType=1;d.mechanic=1;d.durationMs=15000;d.auraInterruptFlags=2;
            d.controlProfile=1;d.controlEffectSlot=0;d.effectMask=1;d.sourceEffect[0]=6;d.effectAura[0]=12;
            d.castTimeMs=d.sourceRawCastTimeMs=1500;d.range=30.f;d.resourceType=0;
            d.spellLevel=26;d.baseLevel=26;
            d.iconId=t.spells->getUInt32(row,133);d.visualId=t.spells->getUInt32(row,131);
            d.preventionType=1;d.interruptFlags=15;
            spells.push_back(std::move(d));++count;
        }
    }
    // the demons' party auras (Blood Pact: MOD_INCREASE_HEALTH_2; Fel Intelligence: MOD_STAT intellect and spirit),
    // each APPLY_AREA_AURA_PARTY's effect on a member: a short aura the pet refreshes while it holds the spell
    // (UnitAura::FillTargetMap - the caster's party within the radius).
    for(const auto& ability:kLocalHunterPetAbilities) {
        if(ability.kind!=23||spells.size()>=kLocalMaxSpellDefinitions)continue;
        const auto row=Tables::lookup(t.spellIndex,ability.spell);
        if(row<0||std::any_of(spells.begin(),spells.end(),[&](const auto& d){return d.id==ability.spell;}))continue;
        const auto u=[&](uint32_t c){return t.spells->getUInt32(uint32_t(row),c);};
        const bool pact=u(95)==230;
        if(u(71)!=65||u(86)!=1||u(208)!=5||u(73)||(pact?(u(72)||u(110)!=2):(u(72)!=65||u(87)!=1||u(96)!=29||u(110)!=3||u(111)!=4)))continue;
        LocalSpellDefinition d;d.id=ability.spell;d.name=t.spells->getString(uint32_t(row),136);
        d.clientSpell=true;d.allowableClasses=0;d.triggeredOnly=true;
        d.spellFamily=5;d.spellFamilyFlags={u(209),u(210),u(211)};d.durationMs=2000;
        if(pact)d.buffMaxHealth=uint32_t(std::max(0,ability.low));
        else{d.buffStats[3]=ability.low;d.buffStats[4]=ability.high;}
        d.iconId=u(133);d.visualId=u(131);d.spellLevel=ability.level;
        spells.push_back(std::move(d));++count;
    }
    // Fire Shield: the imp's DAMAGE_SHIELD (fire, its value at each attacker's landed melee - the reviewed Thorns
    // shape) on the friendly unit it is cast at, ranks 6-7 with MOD_RESISTANCE_EXCLUSIVE fire; Intercept's trigger:
    // the felguard's MOD_STUN (mechanic stun) and the SCHOOL_DAMAGE the charge lands with.
    for(const auto& ability:kLocalHunterPetAbilities) {
        if((ability.kind!=27&&ability.kind!=28)||spells.size()>=kLocalMaxSpellDefinitions)continue;
        const uint32_t id=ability.kind==27?ability.spell:ability.childSpell;
        const auto row=Tables::lookup(t.spellIndex,id);
        if(!id||row<0||std::any_of(spells.begin(),spells.end(),[&](const auto& d){return d.id==id;}))continue;
        const auto u=[&](uint32_t c){return t.spells->getUInt32(uint32_t(row),c);};
        LocalSpellDefinition d;d.id=id;d.name=t.spells->getString(uint32_t(row),136);
        d.clientSpell=true;d.allowableClasses=0;d.triggeredOnly=true;d.iconId=u(133);d.visualId=u(131);d.spellLevel=ability.level;
        if(ability.kind==27) {
            if(u(71)!=6||u(95)!=15||u(86)!=57||u(225)!=4||u(208)!=5||(u(72)&&(u(96)!=143||u(111)!=4)))continue;
            d.schoolMask=4;d.spellFamily=5;d.spellFamilyFlags={u(209),u(210),u(211)};d.dispelType=uint8_t(u(2));
            d.durationMs=uint32_t(std::max(0,ability.durationMs?int32_t(ability.durationMs):0));
            d.proc.effect=LocalProcEffect::MeleeDamageShield;d.proc.spellId=id;d.proc.amount=uint32_t(std::max(0,ability.low));
            d.proc.schoolMask=4;d.proc.flags=0x8;d.proc.chance=100;d.proc.range=4;d.proc.spellFamily=5;d.proc.spellFamilyFlags=d.spellFamilyFlags;
            if(ability.high>0){d.buffResistMask=4;d.buffResistExclusive=ability.high;}
        } else {
            if(u(71)!=6||u(95)!=12||u(72)!=2||u(86)!=6||u(87)!=6||u(83)!=12)continue;
            d.schoolMask=1;d.sourceDamageClass=2;d.controlProfile=1;d.controlEffectSlot=0;d.effectMask=3;
            d.sourceEffect={6,2,0};d.effectAura={12,0,0};d.effectMechanic={12,0,0};d.durationMs=ability.childMs;
        }
        spells.push_back(std::move(d));++count;
    }
    // P4 the stun and the root a hunter pet's hit carries at the enemy: Intimidation's 24394 (THREAT, then MOD_STUN at
    // TARGET_UNIT_TARGET_ENEMY, mechanic stun, 3 s) and Charge / Swoop's 53148 (MOD_ROOT at the enemy, 1 s; its TRIGGER_SPELL
    // 57627 at no target is the pet's own charge buff, kept by the pet runtime). Without their rows the character's harmful
    // aura views - its control, localPlayerControl - never showed them (the runtime's petChildFallback held the aura alone).
    for(const uint32_t id:{24394u,53148u}) {
        const auto row=Tables::lookup(t.spellIndex,id);
        if(row<0||spells.size()>=kLocalMaxSpellDefinitions||std::any_of(spells.begin(),spells.end(),[&](const auto& d){return d.id==id;}))continue;
        const auto u=[&](uint32_t c){return t.spells->getUInt32(uint32_t(row),c);};
        const auto duration=Tables::lookup(t.durationIndex,u(40));
        const uint8_t slot=id==24394?1:0;
        if(duration<0||t.durations->getInt32(duration,1)<=0||u(213)!=1||u(225)!=1||u(3)!=12||u(71+slot)!=6||u(86+slot)!=6||u(95+slot)!=(id==24394?12u:26u)||
           (id==24394?(u(71)!=63||u(73)):(u(72)!=64||u(87)||u(73))))continue;
        LocalSpellDefinition d;d.id=id;d.name=t.spells->getString(uint32_t(row),136);
        d.clientSpell=true;d.allowableClasses=0;d.triggeredOnly=true;d.iconId=u(133);d.visualId=u(131);
        d.schoolMask=1;d.sourceDamageClass=1;d.mechanic=12;d.spellFamily=u(208);d.spellFamilyFlags={u(209),u(210),u(211)};
        d.durationMs=uint32_t(t.durations->getInt32(duration,1));d.effectMask=uint8_t(1u<<slot);
        d.sourceEffect[slot]=6;d.effectAura[slot]=uint16_t(id==24394?12:26);d.controlProfile=id==24394?1:4;d.controlEffectSlot=slot;
        spells.push_back(std::move(d));++count;
    }
    // Serenity Dust 52014: the MOD_ATTACK_POWER_PCT (EFFECT_1, TARGET_UNIT_TARGET_ALLY) on the friendly character
    // the moth casts it at; its PERIODIC_HEAL at the caster (EFFECT_0) stays the pet runtime's. Every effect column the
    // shape reads is pinned, the amount and duration against the generated ability row.
    for(const auto& ability:kLocalHunterPetAbilities) {
        if(ability.kind!=47||spells.size()>=kLocalMaxSpellDefinitions)continue;
        const auto row=Tables::lookup(t.spellIndex,ability.spell);
        if(row<0||std::any_of(spells.begin(),spells.end(),[&](const auto& d){return d.id==ability.spell;}))continue;
        const auto u=[&](uint32_t c){return t.spells->getUInt32(uint32_t(row),c);};
        if(u(71)!=6||u(72)!=6||u(73)||u(86)!=1||u(87)!=21||u(89)||u(90)||u(95)!=8||u(96)!=166||u(46)!=1||u(116)||u(117)||
           int32_t(u(81))+(u(75)?1:0)!=ability.takenPct||ability.takenPct<=0||ability.takenPct>100||!ability.durationMs)continue;
        LocalSpellDefinition d;d.id=ability.spell;d.name=t.spells->getString(uint32_t(row),136);
        d.clientSpell=true;d.allowableClasses=0;d.triggeredOnly=true;d.triggeredChild=true;d.iconId=u(133);d.visualId=u(131);d.spellLevel=ability.level;
        d.schoolMask=uint8_t(u(225));d.spellFamily=u(208);d.durationMs=ability.durationMs;d.buffAttackPowerPct=int16_t(ability.takenPct);
        spells.push_back(std::move(d));++count;
    }
    // Suffering 5-7: the MOD_HIT_CHANCE its area threat carries at every enemy (the character debuff field).
    for(const auto& ability:kLocalHunterPetAbilities) {
        if(ability.kind!=8||spells.size()>=kLocalMaxSpellDefinitions)continue;
        const auto row=Tables::lookup(t.spellIndex,ability.spell);
        if(row<0||std::any_of(spells.begin(),spells.end(),[&](const auto& d){return d.id==ability.spell;}))continue;
        const auto u=[&](uint32_t c){return t.spells->getUInt32(uint32_t(row),c);};
        if(u(72)!=6||u(96)!=54)continue;
        const int32_t amount=int32_t(u(81))+(u(75)?1:0);
        const auto duration=Tables::lookup(t.durationIndex,u(40));
        if(amount>=0||amount<-100||duration<0)continue;
        LocalSpellDefinition d;d.id=ability.spell;d.name=t.spells->getString(uint32_t(row),136);
        d.clientSpell=true;d.allowableClasses=0;d.triggeredOnly=true;d.iconId=u(133);d.visualId=u(131);d.spellLevel=ability.level;
        d.schoolMask=u(225);d.spellFamily=u(208);d.spellFamilyFlags={u(209),u(210),u(211)};
        d.durationMs=uint32_t(std::max(0,t.durations->getInt32(duration,1)));
        d.effectMask=3;d.sourceEffect={63,6,0};d.effectAura[1]=54;d.debuffHitChancePct=amount;d.debuffHitChanceSlot=1;
        if(!d.durationMs)continue;
        spells.push_back(std::move(d));++count;
    }
    // Dust Cloud's 54404: MOD_HIT_CHANCE at every enemy within its radius of the pet (TARGET_UNIT_SRC_AREA_ENEMY),
    // the character debuff field; its DUMMY at the caster's destination is inert.
    for(const auto& ability:kLocalHunterPetAbilities) {
        if(ability.kind!=36||!ability.childSpell||spells.size()>=kLocalMaxSpellDefinitions)continue;
        const auto row=Tables::lookup(t.spellIndex,ability.childSpell);
        if(row<0||std::any_of(spells.begin(),spells.end(),[&](const auto& d){return d.id==ability.childSpell;}))continue;
        const auto u=[&](uint32_t c){return t.spells->getUInt32(uint32_t(row),c);};
        if(u(71)!=6||u(95)!=54||u(86)!=22||u(89)!=15||(u(72)&&u(72)!=3)||u(73))continue;
        const int32_t amount=int32_t(u(80))+(u(74)?1:0);
        if(amount>=0||amount<-100||!ability.childMs)continue;
        LocalSpellDefinition d;d.id=ability.childSpell;d.name=t.spells->getString(uint32_t(row),136);
        d.clientSpell=true;d.allowableClasses=0;d.triggeredOnly=true;d.iconId=u(133);d.visualId=u(131);d.spellLevel=ability.level;
        d.schoolMask=u(225);d.spellFamily=u(208);d.spellFamilyFlags={u(209),u(210),u(211)};d.durationMs=ability.childMs;
        d.effectMask=1;d.sourceEffect={6,0,0};d.effectAura[0]=54;d.debuffHitChancePct=amount;d.debuffHitChanceSlot=0;
        spells.push_back(std::move(d));++count;
    }
    // Spore Cloud: the MOD_RESISTANCE_PCT armour its persistent area keeps on the enemies inside (the character
    // debuff field), held one pulse at a time while they stand in it.
    for(const auto& ability:kLocalHunterPetAbilities) {
        if(ability.kind!=39||spells.size()>=kLocalMaxSpellDefinitions)continue;
        const auto row=Tables::lookup(t.spellIndex,ability.spell);
        if(row<0||std::any_of(spells.begin(),spells.end(),[&](const auto& d){return d.id==ability.spell;}))continue;
        const auto u=[&](uint32_t c){return t.spells->getUInt32(uint32_t(row),c);};
        if(u(72)!=27||u(96)!=101||u(111)!=1||ability.takenPct>=0||ability.takenPct<-100||!ability.dotIntervalMs)continue;
        LocalSpellDefinition d;d.id=ability.spell;d.name=t.spells->getString(uint32_t(row),136);
        d.clientSpell=true;d.allowableClasses=0;d.triggeredOnly=true;d.iconId=u(133);d.visualId=u(131);d.spellLevel=ability.level;
        d.schoolMask=u(225);d.spellFamily=u(208);d.spellFamilyFlags={u(209),u(210),u(211)};d.durationMs=ability.dotIntervalMs+250;
        d.effectMask=2;d.sourceEffect={0,6,0};d.effectAura[1]=101;d.debuffArmorPct=ability.takenPct;d.debuffArmorSlot=1;
        spells.push_back(std::move(d));++count;
    }
    // Furious Howl: the master's MOD_ATTACK_POWER / MOD_RANGED_ATTACK_POWER of the howl (the pet's own in its runtime).
    for(const auto& ability:kLocalHunterPetAbilities) {
        if(ability.kind!=32||spells.size()>=kLocalMaxSpellDefinitions)continue;
        const auto row=Tables::lookup(t.spellIndex,ability.spell);
        if(row<0||std::any_of(spells.begin(),spells.end(),[&](const auto& d){return d.id==ability.spell;}))continue;
        const auto u=[&](uint32_t c){return t.spells->getUInt32(uint32_t(row),c);};
        LocalSpellDefinition d;d.id=ability.spell;d.name=t.spells->getString(uint32_t(row),136);
        d.clientSpell=true;d.allowableClasses=0;d.triggeredOnly=true;d.iconId=u(133);d.visualId=u(131);d.spellLevel=ability.level;
        d.spellFamily=u(208);d.spellFamilyFlags={u(209),u(210),u(211)};d.durationMs=ability.durationMs;
        d.buffAttackPower=ability.low;d.buffRangedAttackPower=ability.high;
        if(!d.durationMs)continue;
        spells.push_back(std::move(d));++count;
    }
    // a hunter pet's special whose hit carries an aura at the enemy: its own record (immunity, DR, removal) with the
    // aura read as the character debuff fields - MOD_RESISTANCE_PCT armour (Acid Spit, Sting), MOD_ATTACK_POWER (Demoralizing
    // Screech), MOD_DISARM (Snatch), MOD_STUN (Ravage, Sonic Blast), MOD_ROOT (Pin, Venom Web Spray), MOD_DECREASE_SPEED (Tendon Rip).
    for(const auto& ability:kLocalHunterPetAbilities) {
        if(ability.kind!=30||spells.size()>=kLocalMaxSpellDefinitions)continue;
        const auto row=Tables::lookup(t.spellIndex,ability.spell);
        if(row<0||std::any_of(spells.begin(),spells.end(),[&](const auto& d){return d.id==ability.spell;}))continue;
        const auto u=[&](uint32_t c){return t.spells->getUInt32(uint32_t(row),c);};
        LocalSpellDefinition d;d.id=ability.spell;d.name=t.spells->getString(uint32_t(row),136);
        d.clientSpell=true;d.allowableClasses=0;d.triggeredOnly=true;d.iconId=u(133);d.visualId=u(131);d.spellLevel=ability.level;
        d.schoolMask=u(225);d.sourceDamageClass=uint8_t(u(213));d.spellFamily=u(208);d.spellFamilyFlags={u(209),u(210),u(211)};
        d.mechanic=uint8_t(u(3));d.dispelType=uint8_t(u(2));d.durationMs=ability.durationMs;d.maxAuraStacks=u(49);
        bool reviewed=true;
        for(uint8_t k=0;k<3;++k) {
            const auto effect=u(71+k);if(!effect||effect==64)continue; // 4.844 the breaths' TRIGGER_SPELL of a DUMMY: inert
            d.effectMask|=uint8_t(1u<<k);d.sourceEffect[k]=uint8_t(effect);d.effectMechanic[k]=uint8_t(u(83+k));
            if(effect!=6)continue;
            const auto aura=u(95+k);d.effectAura[k]=uint16_t(aura);
            const int32_t amount=int32_t(u(80+k))+(u(74+k)?1:0);
            if(aura==101)d.debuffArmorPct=amount,d.debuffArmorSlot=k;
            else if(aura==99)d.debuffAttackPower=amount,d.debuffAttackPowerSlot=k;
            else if(aura==67)d.debuffDisarmMask=1,d.debuffDisarmSlot=k;
            else if(aura==12)d.controlProfile=1,d.controlEffectSlot=k;
            else if(aura==26)d.controlProfile=4,d.controlEffectSlot=k;
            else if(aura==33){if(amount>=0||amount<-100)reviewed=false;else d.snarePercent=uint8_t(-amount),d.snareSlot=k;}
            else if(aura==216){if(amount>=0||amount<-1000)reviewed=false;else d.debuffCastSpeedPct=amount,d.debuffCastSpeedSlot=k;} // 4.844 Lava Breath
            else if(aura==255){const auto misc=u(110+k);if(!misc||misc>31||amount<=0||amount>1000)reviewed=false;
                else d.debuffMechanicTakenPct=amount,d.debuffMechanicTakenMechanic=uint8_t(misc),d.debuffMechanicTakenSlot=k;} // 4.845 Stampede
            else if(aura!=3)reviewed=false;
        }
        if(!reviewed||!d.durationMs)continue;
        spells.push_back(std::move(d));++count;
    }
    return count;
}
}
