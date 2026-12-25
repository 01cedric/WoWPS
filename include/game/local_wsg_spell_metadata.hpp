#pragma once
#include "game/local_gameplay.hpp"
#include <array>
#include <string>
namespace wowee::game {
struct LocalWsgSpellEffectMetadata {
    uint32_t auraType=0,miscValue=0;
    int32_t amount=0;
};
struct LocalWsgSpellMetadata {
    LocalSpellDefinition definition;
    std::array<LocalWsgSpellEffectMetadata,3> effects{};
    uint32_t attributes=0,auraInterruptFlags=0;
    int32_t damageTakenPct=0,speedAuraAmount=0; // raw; aura33 is a slow, not a boost
    uint8_t damageTakenSchoolMask=0;
    uint8_t auraEffectMask=0;
    bool positive=false,passive=false,noAuraCancel=false,hidden=false,reviewed=false;
    bool cancelable() const {return reviewed&&positive&&!passive&&!noAuraCancel;}
    std::string refusal;
};

inline constexpr std::array<uint32_t,5> kLocalWsgObjectiveSpellIds={23333,23335,42792,46392,46393};
// Trap spells are ordinary timed player auras, imported from Spell.dbc by the
// starter importer but kept classless/triggered-only so they cannot be learned.
inline constexpr std::array<uint32_t,3> kLocalWsgBuffSpellIds={23451,23493,23505};
// every power-up trap's aura the starter import decodes: WSG/EotS's three and the arenas' Shadow Sight.
inline constexpr std::array<uint32_t,4> kLocalBgTrapBuffSpellIds={23451,23493,23505,34709};
inline std::array<LocalWsgSpellMetadata,5> localEmptyWsgSpellMetadata() {
    std::array<LocalWsgSpellMetadata,5> rows;
    for(size_t i=0;i<rows.size();++i) {
        rows[i].definition.id=kLocalWsgObjectiveSpellIds[i];
        rows[i].definition.triggeredOnly=true;rows[i].definition.clientSpell=true;
    }
    return rows;
}
inline const LocalWsgSpellMetadata* localReviewedWsgSpellMetadata(
    const std::array<LocalWsgSpellMetadata,5>& rows,uint32_t id) {
    for(const auto& row:rows)if(row.definition.id==id&&row.reviewed)return &row;
    return nullptr;
}
inline bool validLocalWsgSpellMetadata(
    const std::array<LocalWsgSpellMetadata,5>& rows,std::string& error) {
    const auto reject=[&](const char* why){error=why;return false;};
    for(size_t index=0;index<rows.size();++index) {
        const auto& row=rows[index];const auto& d=row.definition;
        if(d.id!=kLocalWsgObjectiveSpellIds[index])return reject("WSG metadata IDs must be canonical");
        if(!row.reviewed)continue; // Explicit refused rows never grant effects.
        if(!d.clientSpell||!d.triggeredOnly||!d.unsupportedReason.empty()||
           d.name.empty()||d.name.size()>96||!d.iconId||d.iconPath.empty()||d.iconPath.size()>256||
           !row.auraEffectMask||row.auraEffectMask>7||d.effectMask!=row.auraEffectMask||
           d.dispelType>11||d.mechanic>31)return reject("Invalid reviewed WSG definition");
        if(d.id==42792) {
            if(d.indefiniteDuration||!d.durationMs||d.durationMs>60000)
                return reject("RecentlyDropped metadata needs bounded fixed duration");
        } else if(!d.indefiniteDuration||d.durationMs)
            return reject("Carrier/assault metadata must be indefinite");
        if(row.passive!=bool(row.attributes&0x40u)||
           row.noAuraCancel!=bool(row.attributes&0x80000000u)||
           row.hidden!=bool(row.attributes&0x80u)||d.auraInterruptFlags!=row.auraInterruptFlags)
            return reject("WSG attribute projection disagrees");
        bool positive=!(row.attributes&0x04000000u),speedSeen=false,takenSeen=false;
        int32_t speed=0,taken=0;uint8_t school=0;
        for(size_t slot=0;slot<3;++slot) {
            const auto& effect=row.effects[slot];
            if(!(row.auraEffectMask&(1u<<slot))) {
                if(effect.auraType||effect.miscValue||effect.amount)return reject("Inactive WSG effect contains data");
                continue;
            }
            if(effect.amount<-100000||effect.amount>100000)return reject("WSG amount exceeds bound");
            if(effect.auraType!=4&&effect.auraType!=31&&effect.auraType!=33&&
               effect.auraType!=77&&effect.auraType!=87)return reject("Unreviewed WSG effect type");
            if(effect.auraType==77) {
                if(effect.miscValue>31)return reject("Invalid WSG immunity mechanic");
                if(!(row.attributes&0x04000000u)&&d.mechanic!=29&&
                   (effect.miscValue==16||effect.miscValue==19||effect.miscValue==21||effect.miscValue==25))
                    positive=false;
            }
            if(effect.auraType==31||effect.auraType==33) {
                if(speedSeen||effect.amount<-99||effect.amount>1000)return reject("Invalid WSG speed effect");
                speedSeen=true;speed=effect.amount;
            }
            if(effect.auraType==87) {
                if(takenSeen||!effect.miscValue||effect.miscValue>127||effect.amount<-99||effect.amount>1000)
                    return reject("Invalid WSG damage-taken effect");
                takenSeen=true;taken=effect.amount;school=uint8_t(effect.miscValue);
            }
        }
        if(row.positive!=positive||row.speedAuraAmount!=speed||
           row.damageTakenPct!=taken||row.damageTakenSchoolMask!=school)
            return reject("WSG derived metadata disagrees with effects");
    }
    error.clear();return true;
}
inline uint32_t localWsgSpellMetadataFingerprint(
    const std::array<LocalWsgSpellMetadata,5>& rows,uint32_t seed) {
    const auto hash=[&](uint32_t value){for(unsigned b=0;b<4;++b)
        seed=(seed^uint8_t(value>>(8*b)))*16777619u;};
    hash(0x57534d31u);
    for(const auto& row:rows) {
        hash(row.definition.id);hash(row.reviewed);
        if(!row.reviewed)continue; // Refusal text is diagnostic, not semantics.
        hash(row.attributes);hash(row.auraInterruptFlags);
        hash(row.definition.dispelType);hash(row.definition.mechanic);
        hash(row.positive);hash(row.passive);hash(row.noAuraCancel);hash(row.hidden);
        hash(row.auraEffectMask);hash(uint32_t(row.damageTakenPct));hash(row.damageTakenSchoolMask);
        hash(uint32_t(row.speedAuraAmount));hash(row.definition.durationMs);
        hash(row.definition.indefiniteDuration);
        for(const auto& effect:row.effects){hash(effect.auraType);hash(effect.miscValue);hash(uint32_t(effect.amount));}
    }
    return seed;
}
}
