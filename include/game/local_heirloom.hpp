#pragma once
// heirloom scaling (Player::_ApplyItemBonuses / _ApplyWeaponDamage with ScalingStatDistribution and
// ScalingStatValue), from generate_heirloom_scaling.py.
#include <algorithm>
#include <array>
#include <cstdint>
#include <iterator>

namespace wowee::game {
struct LocalHeirloomItem { uint32_t item, distribution, mask; };
struct LocalHeirloomDistribution { uint32_t id; int32_t stat[10]; int32_t modifier[10]; uint32_t maxLevel; };
struct LocalHeirloomValues { uint32_t level; uint32_t v[22]; };
inline constexpr LocalHeirloomItem kLocalHeirloomItems[] = {
#define LOCAL_HEIRLOOM_ITEMS
#include "game/local_heirloom_scaling_generated.inc"
#undef LOCAL_HEIRLOOM_ITEMS
};
inline constexpr LocalHeirloomDistribution kLocalHeirloomDistributions[] = {
#define LOCAL_HEIRLOOM_DISTRIBUTIONS
#include "game/local_heirloom_scaling_generated.inc"
#undef LOCAL_HEIRLOOM_DISTRIBUTIONS
};
inline constexpr LocalHeirloomValues kLocalHeirloomValues[] = {
#include "game/local_heirloom_scaling_generated.inc"
};
/// What a worn scaling item gives at the wearer's level; `active` false when the item carries no
/// ScalingStatValue (its own item_template stats apply).
struct LocalHeirloomBonus {
    bool active = false;
    std::array<std::pair<int32_t, int32_t>, 10> stats{}; // {ITEM_MOD type, value}, type -1 unused
    uint32_t armor = 0, dps = 0, spellPower = 0;
};
inline LocalHeirloomBonus localHeirloomBonus(uint32_t item, uint32_t level) {
    LocalHeirloomBonus out;
    for (auto& s : out.stats) s = {-1, 0};
    const auto* row = std::lower_bound(std::begin(kLocalHeirloomItems), std::end(kLocalHeirloomItems), item,
                                       [](const LocalHeirloomItem& r, uint32_t i) { return r.item < i; });
    if (row == std::end(kLocalHeirloomItems) || row->item != item || !row->mask) return out;
    const LocalHeirloomDistribution* ssd = nullptr;
    if (row->distribution)
        for (const auto& d : kLocalHeirloomDistributions) if (d.id == row->distribution) ssd = &d;
    uint32_t ssdLevel = std::clamp(level, 1u, 80u);
    if (ssd && ssdLevel > ssd->maxLevel) ssdLevel = ssd->maxLevel;
    const LocalHeirloomValues* ssv = nullptr;
    for (const auto& v : kLocalHeirloomValues) if (v.level == ssdLevel) ssv = &v;
    if (!ssv) return out;
    out.active = true;
    const uint32_t m = row->mask;
    // ScalingStatValuesEntry: v[0..3] ssdMultiplier, v[4..7] armorMod, v[8..13] dpsMod, v[14] spellPower,
    // v[15] ssdMultiplier2, v[16] ssdMultiplier3, v[17..21] armorMod2.
    uint32_t mult = 0;
    if (m & 0x4001F) mult = (m & 1) ? ssv->v[0] : (m & 2) ? ssv->v[1] : (m & 4) ? ssv->v[2] : (m & 8) ? ssv->v[15] : (m & 0x10) ? ssv->v[3] : ssv->v[16];
    if (ssd) for (size_t i = 0; i < 10; ++i) {
        if (ssd->stat[i] < 0) continue;
        out.stats[i] = {ssd->stat[i], int32_t(int64_t(mult) * ssd->modifier[i] / 10000)};
    }
    if (m & 0x00F801E0) out.armor = (m & 0x20) ? ssv->v[4] : (m & 0x40) ? ssv->v[5] : (m & 0x80) ? ssv->v[6] : (m & 0x100) ? ssv->v[7] :
        (m & 0x80000) ? ssv->v[17] : (m & 0x100000) ? ssv->v[18] : (m & 0x200000) ? ssv->v[19] : (m & 0x400000) ? ssv->v[20] : ssv->v[21];
    if (m & 0x7E00) out.dps = (m & 0x200) ? ssv->v[8] : (m & 0x400) ? ssv->v[9] : (m & 0x800) ? ssv->v[10] : (m & 0x1000) ? ssv->v[11] : (m & 0x2000) ? ssv->v[12] : ssv->v[13];
    if (m & 0x8000) out.spellPower = ssv->v[14];
    return out;
}
/// The bonus's value of one ITEM_MOD stat type.
inline int32_t localHeirloomStat(const LocalHeirloomBonus& b, int32_t type) {
    int32_t total = 0;
    for (const auto& [t, v] : b.stats) if (t == type) total += v;
    return total;
}
}
