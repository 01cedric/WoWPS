#pragma once
#include <cstdint>

namespace wowee::game {
// CurrencyTypes.dbc (3.3.5a, its 26 rows): a currency is an item, and BitIndex is its bit in
// PLAYER_FIELD_KNOWN_CURRENCIES (1 << (BitIndex - 1)). CurrencyCategory.dbc names the groups the currency tab
// lists them under (row 141's category is the DBC's own garbage, and no header names it).
struct LocalCurrencyType {uint32_t id, itemId, category, bitIndex;};
inline constexpr LocalCurrencyType kLocalCurrencyTypes[] = {
    {1, 37711, 1, 1}, {2, 37742, 1, 2}, {42, 29434, 1, 7}, {61, 41596, 1, 8}, {81, 43016, 1, 9}, {241, 44990, 1, 25},
    {103, 43307, 2, 12}, {104, 43308, 2, 13}, {121, 20560, 2, 14}, {122, 20559, 2, 15}, {123, 29024, 2, 16},
    {124, 42425, 2, 17}, {125, 20558, 2, 18}, {126, 43589, 2, 19}, {161, 43228, 2, 21}, {181, 44209, 2, 22},
    {201, 37836, 2, 23}, {321, 47395, 2, 28}, {4, 38644, 3, 3}, {101, 40752, 22, 10}, {102, 40753, 22, 11},
    {221, 45624, 22, 24}, {301, 47241, 22, 27}, {341, 49426, 22, 29}, {22, 41749, 24, 5}, {141, 43949, 2089878896u, 20},
};
// Player.h ITEM_HONOR_POINTS_ID / ITEM_ARENA_POINTS_ID: the points' currencies.
inline constexpr uint32_t kLocalHonorPointsItem = 43308, kLocalArenaPointsItem = 43307;
inline constexpr uint64_t localKnownCurrencyBit(uint32_t itemId) {
    for (const auto& c : kLocalCurrencyTypes) if (c.itemId == itemId) return uint64_t(1) << (c.bitIndex - 1);
    return 0;
}
inline constexpr uint64_t kLocalKnownCurrencyMask = [] {
    uint64_t mask = 0; for (const auto& c : kLocalCurrencyTypes) mask |= uint64_t(1) << (c.bitIndex - 1); return mask;
}();
// Player::AddKnownCurrency's three callers: a currency item stored in the inventory (_StoreItem) and nonzero honor or
// arena points (SetHonorPoints / SetArenaPoints). What a character holds now; the realm keeps the union.
template <class Player> uint64_t localHeldCurrencies(const Player& p) {
    uint64_t mask = 0;
    for (const auto& s : p.inventory) if (s.itemId && s.count) mask |= localKnownCurrencyBit(s.itemId);
    if (p.honorPoints) mask |= localKnownCurrencyBit(kLocalHonorPointsItem);
    if (p.arenaPoints) mask |= localKnownCurrencyBit(kLocalArenaPointsItem);
    return mask;
}
} // namespace wowee::game
