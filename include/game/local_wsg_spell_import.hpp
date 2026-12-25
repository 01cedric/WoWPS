#pragma once
#include "game/local_wsg_spell_metadata.hpp"
#include "game/local_spell_corrections.hpp"
#include "pipeline/dbc_loader.hpp"
#include <array>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace wowee::game {
// Owned compact records survive application Spell.dbc cache eviction. These
// are scoped objective facts; they grant no generic cast or persisted aura.
inline std::array<LocalWsgSpellMetadata,5> importClientWsgSpellMetadata(
    const pipeline::DBCFile* spells,const pipeline::DBCFile* durations,const pipeline::DBCFile* icons) {
    constexpr std::array<uint32_t,5> ids={23333,23335,42792,46392,46393};
    std::array<LocalWsgSpellMetadata,5> out;
    const auto valid=[](const pipeline::DBCFile* db,uint32_t columns){
        return db&&db->isLoaded()&&db->getFieldCount()==columns&&db->getRecordSize()==4*columns;
    };
    // Only five lookups are retained. A duplicate source ID is ambiguous and
    // fails closed instead of silently picking whichever row loaded first.
    const auto lookup=[](const pipeline::DBCFile* db,uint32_t id){
        int32_t found=-1;
        for(uint32_t row=0;row<db->getRecordCount();++row)if(db->getUInt32(row,0)==id){
            if(found>=0)return int32_t(-2);found=int32_t(row);
        }
        return found;
    };
    for(size_t index=0;index<ids.size();++index) {
        auto& m=out[index];auto& d=m.definition;d.id=ids[index];
        d.triggeredOnly=true;d.clientSpell=true;
        const auto refuse=[&](const char* reason){m.refusal=reason;d.unsupportedReason=reason;};
        if(!valid(spells,234)||!valid(durations,4)||!valid(icons,2)){
            refuse("WSG metadata requires actual build12340 Spell/Duration/Icon tables");continue;
        }
        const auto row=lookup(spells,d.id);
        if(row<0){refuse("WSG spell row missing or duplicated");continue;}
        const auto u=[&](uint32_t col){return localCorrectedSpellColumn(d.id,col,[&](uint32_t c){return spells->getUInt32(uint32_t(row),c);});};
        const auto f=[&](uint32_t col){const auto bits=u(col);float value;std::memcpy(&value,&bits,4);return value;};
        d.name=spells->getString(uint32_t(row),136);d.iconId=u(133);
        if(d.name.empty()||d.name.size()>96||!d.iconId){refuse("WSG name/icon metadata missing or oversized");continue;}
        const auto icon=lookup(icons,d.iconId);
        if(icon<0){refuse("WSG icon record missing or duplicated");continue;}
        d.iconPath=icons->getString(uint32_t(icon),1);
        if(d.iconPath.empty()||d.iconPath.size()>256){refuse("WSG icon path missing or oversized");continue;}
        const auto duration=lookup(durations,u(40));
        if(!u(40)||duration<0){refuse("WSG duration row missing or duplicated");continue;}
        const auto base=durations->getInt32(uint32_t(duration),1),maximum=durations->getInt32(uint32_t(duration),3);
        if(durations->getInt32(uint32_t(duration),2)!=0||base!=maximum){refuse("WSG variable/scaling duration unsupported");continue;}
        if(base==-1)d.indefiniteDuration=true;
        else if(base>0&&base<=86400000)d.durationMs=uint32_t(base);
        else {refuse("WSG source duration unsupported");continue;}
        if(u(2)>11||u(3)>31){refuse("WSG dispel/mechanic metadata outside build12340 range");continue;}
        d.dispelType=uint8_t(u(2));d.mechanic=uint8_t(u(3));
        m.attributes=u(4);m.auraInterruptFlags=u(32);d.auraInterruptFlags=m.auraInterruptFlags;
        m.passive=(u(4)&0x40u)!=0;m.noAuraCancel=(u(4)&0x80000000u)!=0;
        m.hidden=(u(4)&0x80u)!=0;m.positive=(u(4)&0x04000000u)==0;
        if((u(5)&0x44u)||localSpellCustomAttributes(d.id)){
            refuse("WSG channeled/custom positivity override unsupported");continue;
        }
        // Faithful restricted branch of pinned SpellInfo::_IsPositiveEffect:
        // self-target APPLY_AURA with DUMMY, speed, mechanic immunity, or
        // percent damage-taken auras. Unknown types are refused; their sign
        // cannot safely be inferred merely from a self target. This importer
        // deliberately does not claim support for arbitrary spell profiles.
        bool failed=false,speedSeen=false;
        for(uint32_t slot=0;slot<3;++slot) {
            const auto effect=u(71+slot);if(!effect)continue;
            if(effect!=6||u(86+slot)!=1||u(89+slot)||u(116+slot)||u(74+slot)>1||
               f(77+slot)!=0||f(119+slot)!=0){
                refuse("WSG requires fixed nontriggered self APPLY_AURA slots");failed=true;break;
            }
            const auto aura=u(95+slot),misc=u(110+slot);
            if(aura==77&&misc>31){refuse("WSG mechanic immunity outside build12340 range");failed=true;break;}
            if(aura!=4&&aura!=31&&aura!=33&&aura!=77&&aura!=87){
                refuse("WSG aura type needs explicit source review");failed=true;break;
            }
            const int64_t amount=int64_t(int32_t(u(80+slot)))+(u(74+slot)==1?1:0);
            if(amount<-100000||amount>100000){refuse("WSG fixed aura amount exceeds supported bound");failed=true;break;}
            m.effects[slot]={aura,misc,int32_t(amount)};m.auraEffectMask|=uint8_t(1u<<slot);
            if(aura==87) {
                if(!misc||misc>127||amount<-99||amount>1000||m.damageTakenSchoolMask){
                    refuse("WSG damage-taken percent/school shape unsupported");failed=true;break;
                }
                m.damageTakenPct=int32_t(amount);m.damageTakenSchoolMask=uint8_t(misc);
            }
            if(aura==31||aura==33) {
                if(amount<-99||amount>1000||speedSeen){refuse("WSG speed aura shape unsupported");failed=true;break;}
                speedSeen=true;m.speedAuraAmount=int32_t(amount);
            }
            // SpellInfo.cpp:2977-2988 marks these immunities negative; shield
            // mechanic29 overrides effect positivity only after attr DEBUFF.
            if(!(u(4)&0x04000000u)&&u(3)!=29&&aura==77&&(misc==16||misc==19||misc==21||misc==25))m.positive=false;
        }
        if(failed)continue;
        if(!m.auraEffectMask){refuse("WSG spell has no supported aura application");continue;}
        if((d.id==23333||d.id==23335||d.id==46392||d.id==46393)&&!d.indefiniteDuration){
            refuse("WSG carrier/assault must have source indefinite duration");continue;
        }
        if(d.id==42792&&(!d.durationMs||d.durationMs>60000)){refuse("WSG recently-dropped requires bounded source timed duration");continue;}
        d.effectMask=m.auraEffectMask;m.reviewed=true;
    }
    return out;
}
}
