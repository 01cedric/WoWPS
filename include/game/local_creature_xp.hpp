#pragma once
// the kill experience of Acore::XP (Formulas.h / Formulas.cpp) and its creature inputs
// from generate_creature_xp.py.
#include <algorithm>
#include <cstdint>
#include <iterator>
namespace wowee::game {
struct LocalCreatureXp { uint32_t entry, flags; float experienceMod, healthMod; };
#if defined(WOWEE_PS4) && !defined(WOWPS_DEFINE_CREATURE_XP)
extern const LocalCreatureXp kLocalCreatureXp[17393];
#else
#if defined(WOWEE_PS4)
extern constexpr LocalCreatureXp kLocalCreatureXp[] = {
#else
inline constexpr LocalCreatureXp kLocalCreatureXp[] = {
#endif
#include "game/local_creature_xp_generated.inc"
};
static_assert(sizeof(kLocalCreatureXp) / sizeof(kLocalCreatureXp[0]) == 17393);
#endif
inline constexpr uint32_t kLocalCreatureXpElite = 1, kLocalCreatureXpNone = 2;
inline LocalCreatureXp localCreatureXp(uint32_t entry) {
    const auto it = std::lower_bound(std::begin(kLocalCreatureXp), std::end(kLocalCreatureXp), entry,
        [](const LocalCreatureXp& r, uint32_t e) { return r.entry < e; });
    return it != std::end(kLocalCreatureXp) && it->entry == entry ? *it : LocalCreatureXp{entry, 0, 1.0f, 1.0f};
}
inline uint8_t localXpGrayLevel(uint8_t pl) {
    if (pl <= 5) return 0;
    if (pl <= 39) return uint8_t(pl - 5 - pl / 10);
    if (pl <= 59) return uint8_t(pl - 1 - pl / 5);
    return uint8_t(pl - 9);
}
inline uint8_t localXpZeroDifference(uint8_t pl) {
    if (pl < 8) return 5;
    if (pl < 10) return 6;
    if (pl < 12) return 7;
    if (pl < 16) return 8;
    if (pl < 20) return 9;
    if (pl < 30) return 11;
    if (pl < 40) return 12;
    if (pl < 45) return 13;
    if (pl < 50) return 14;
    if (pl < 55) return 15;
    if (pl < 60) return 16;
    return 17;
}
/// GetContentLevelsForMapAndZone: 0 CONTENT_1_60, 1 CONTENT_61_70, 2 CONTENT_71_80 by the map's
/// expansion; GetVirtualMapForMapAndZone puts the blood elf and draenei starting zones of
/// Outland's map 530 on the old world's.
inline uint8_t localXpContentLevel(uint32_t mapId, uint32_t zoneId, uint32_t mapExpansion) {
    if (mapId == 530) switch (zoneId) { case 3430: case 3433: case 3487: case 3524: case 3525: case 3557: return 0; default: break; }
    if (mapId < 2) return 0;
    return uint8_t(std::min<uint32_t>(mapExpansion, 2));
}
/// Acore::XP::BaseGain.
inline uint32_t localXpBaseGain(uint8_t pl, uint8_t mob, uint8_t content) {
    const uint32_t nBaseExp = content == 2 ? 580u : content == 1 ? 235u : 45u;
    if (mob >= pl) {
        const uint32_t diff = std::min<uint32_t>(mob - pl, 4u);
        return ((pl * 5u + nBaseExp) * (20u + diff) / 10u + 1u) / 2u;
    }
    if (mob <= localXpGrayLevel(pl)) return 0;
    const uint32_t zd = localXpZeroDifference(pl);
    return (pl * 5u + nBaseExp) * (zd + mob - pl) / zd;
}
/// Acore::XP::xp_in_group_rate.
inline float localXpGroupRate(uint32_t count, bool raid) {
    if (raid || count <= 2) return 1.0f;
    if (count == 3) return 1.166f;
    if (count == 4) return 1.3f;
    return 1.4f;
}
/// Acore::XP::Gain and KillRewarder::_InitXP for a creature: the base, an elite's double, ModExperience,
/// RATE_XP_KILL outside a battleground (`rate`, Rate.XP.Kill: 1 by default; the battleground rates stay 1),
/// the CREATURE_FLAG_EXTRA_NO_PLAYER_DAMAGE_REQ share (`damageReq` of `maxHealth` still owed), then ModHealth
/// at most 0.75 outside a battleground.
inline uint32_t localCreatureKillXp(uint8_t pl, uint32_t entry, uint8_t mob, uint8_t content, uint32_t damageReq,
                                    uint32_t maxHealth, bool battleground, float rate = 1.0f) {
    const auto row = localCreatureXp(entry);
    if (row.flags & kLocalCreatureXpNone) return 0;
    uint32_t gain = localXpBaseGain(pl, mob, content);
    if (!gain) return 0;
    float mod = (row.flags & kLocalCreatureXpElite) ? 2.0f : 1.0f;
    mod *= row.experienceMod;
    if (!battleground) mod *= rate;
    if (damageReq && maxHealth) mod *= 1.0f - 2.0f * float(damageReq) / float(maxHealth);
    gain = uint32_t(float(gain) * mod);
    if (gain && !battleground && row.healthMod <= 0.75f && row.healthMod >= 0.0f) gain = uint32_t(float(gain) * row.healthMod);
    return gain;
}
}
