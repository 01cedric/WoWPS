#pragma once
#include "pipeline/dbc_loader.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace wowee::game {
// Unit.h CR_CRIT_TAKEN_MELEE/RANGED/SPELL = 14/15/16. The Player.cpp
// GetRatingMultiplier uses class scalar ID (class-1)*32+rating+1 and the
// level's actual gtCombatRatings row, not a linearly interpolated substitute.
struct LocalHumanRatingRatio {
    uint8_t clazz=0,level=0;
    std::array<float,3> criticalTaken{};
    bool operator==(const LocalHumanRatingRatio&) const = default;
};
inline bool validLocalHumanRatingRatios(const std::vector<LocalHumanRatingRatio>& rows) {
    if(rows.size()!=800)return false;
    size_t index=0;
    for(unsigned clazz=1;clazz<=11;++clazz)if(clazz!=10)
        for(unsigned level=1;level<=80;++level) {
            const auto& row=rows[index++];
            if(row.clazz!=clazz||row.level!=level)return false;
            for(float ratio:row.criticalTaken)if(!std::isfinite(ratio)||ratio<=0||ratio>1000000)return false;
        }
    return true;
}
// Strict bounded original-layout importer. Output is atomic on every error;
// fixtures can verify parsing but cannot establish original DBC provenance.
inline bool importLocalHumanRatingRatios(const pipeline::DBCFile& ratings,
        const pipeline::DBCFile& scalars,std::vector<LocalHumanRatingRatio>& output,std::string& error) {
    const auto fail=[&](const char* text){error=text;return false;};
    if(!ratings.isLoaded()||!scalars.isLoaded()||ratings.getFieldCount()!=1||scalars.getFieldCount()!=2||
       ratings.getRecordCount()<1700||ratings.getRecordCount()>3200||
       scalars.getRecordCount()>352)return fail("Missing or unsupported12340 combat rating tables");
    std::array<float,353> byId{};
    for(uint32_t row=0;row<scalars.getRecordCount();++row) {
        const auto id=scalars.getUInt32(row,0);const auto value=scalars.getFloat(row,1);
        if(!id||id>=byId.size()||byId[id]!=0||!std::isfinite(value)||value<=0||value>1000000)
            return fail("Invalid or duplicate original combat class scalar");
        byId[id]=value;
    }
    std::vector<LocalHumanRatingRatio> staged;staged.reserve(800);
    for(unsigned clazz=1;clazz<=11;++clazz)if(clazz!=10)
        for(unsigned level=1;level<=80;++level) {
            LocalHumanRatingRatio row;row.clazz=uint8_t(clazz);row.level=uint8_t(level);
            for(unsigned school=0;school<3;++school) {
                const auto cr=14+school;
                const float scalar=byId[(clazz-1)*32+cr+1],coefficient=ratings.getFloat(cr*100+level-1,0);
                if(!scalar||!std::isfinite(coefficient)||coefficient<=0||coefficient>1000000)
                    return fail("Unresolved original resilience class/level coefficient");
                row.criticalTaken[school]=scalar/coefficient;
            }
            staged.push_back(row);
        }
    if(!validLocalHumanRatingRatios(staged))return fail("Invalid original resilience ratios");
    output=std::move(staged);error.clear();return true;
}
inline std::optional<float> localHumanRatingBonus(const std::vector<LocalHumanRatingRatio>& rows,
        uint8_t clazz,uint8_t level,unsigned school,int32_t rating) {
    if(rating<0||rating>1000000||!clazz||clazz>11||clazz==10||!level||level>80||school>=3)return std::nullopt;
    if(!rating)return 0.f;
    const auto key=std::pair<unsigned,unsigned>{clazz,level};
    const auto found=std::lower_bound(rows.begin(),rows.end(),key,[](const auto& row,const auto& wanted){
        return std::pair<unsigned,unsigned>{row.clazz,row.level}<wanted;
    });
    if(found==rows.end()||found->clazz!=clazz||found->level!=level||
       !std::isfinite(found->criticalTaken[school])||found->criticalTaken[school]<=0)return std::nullopt;
    const auto value=float(rating)*found->criticalTaken[school];
    return std::isfinite(value)?std::optional<float>(value):std::nullopt;
}
// Unit.cpp ApplyResilience subtracts integer reductions successively. Truncating
// the retained percent instead loses another damage point for fractional cases.
inline uint32_t localHumanResilienceDamage(uint32_t damage,float bonus,bool critical) {
    if(!std::isfinite(bonus)||bonus<0)return 0; // Invalid authority data must not create an unmitigated hit.
    const auto reduction=[](uint32_t amount,float percent){
        return uint32_t(double(amount)*std::clamp(double(percent),0.0,100.0)/100.0);
    };
    if(critical)damage-=reduction(damage,std::min(bonus*2.2f,33.f));
    damage-=reduction(damage,std::min(bonus*2.f,100.f));
    return damage;
}
} // namespace wowee::game
