#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace wowee::game {
// AzerothCore 4e80596: Formulas::hk_honor_at_level, stock Rate.Honor=1,
// Rate.XP.BattlegroundBonus=1, MaxHonorPoints=75000. Ordinary WSG only;
// no random/daily/weekend, kill honor, arena points or rating entitlement.
inline constexpr uint32_t kLocalHonorPointsCap=75000;
inline constexpr uint32_t localWsgBonusHonor(uint8_t bracketMaxLevel,uint8_t kills) {
    if(!bracketMaxLevel||bracketMaxLevel>80||!kills||kills>4)return 0;
    const float amount=float(kills)*float(bracketMaxLevel)*1.55f;
    const auto integral=uint32_t(amount);
    return integral+(float(integral)<amount?1u:0u);
}
inline uint32_t localWsgBonusExperience(uint32_t honor,uint8_t level) {
    if(!level||level>=80||honor>496)return 0;
    return uint32_t(float(honor)*(3.0f+float(level)*.30f));
}
/// 4.967 Battleground::GetBonusHonorFromKill: Acore::Honor::hk_honor_at_level(min(bracket max level, 80), kills),
/// ceil(kills * level * 1.55).
inline uint32_t localBgBonusHonorFromKill(uint8_t bracketMaxLevel,uint32_t kills) {
    if(!bracketMaxLevel||!kills||kills>100)return 0;
    const float amount=float(kills)*float(std::min<uint8_t>(bracketMaxLevel,80))*1.55f;
    const auto integral=uint32_t(amount);
    return integral+(float(integral)<amount?1u:0u);
}
/// 4.967 BattlegroundMgr::BGTypeToWeekendHolidayId by map, as the game_event that carries the holiday
/// (Call to Arms: AV 18, WS 19, AB 20, EY 21, SA 53, IC 54) and the quests of its "Call to Arms!" criteria.
struct LocalBgWeekend { uint32_t event=0; std::array<uint32_t,2> quests{}; };
inline LocalBgWeekend localBattlegroundWeekendEvent(uint32_t mapId) {
    switch(mapId) {
        case 30: return {18,{11336,11340}};
        case 489: return {19,{11338,11342}};
        case 529: return {20,{11335,11339}};
        case 566: return {21,{11337,11341}};
        case 607: return {53,{0,0}};
        case 628: return {54,{0,0}};
        default: return {};
    }
}
inline uint32_t localAddHonorPoints(uint32_t current,uint32_t award) {
    return uint32_t(std::min(uint64_t(kLocalHonorPointsCap),uint64_t(current)+award));
}
} // namespace wowee::game
