#pragma once
// the bags: the 16-slot backpack (INVENTORY_SLOT_ITEM_START..END) and the four bag slots
// (INVENTORY_SLOT_BAG_START..END), each INVTYPE_BAG item adding its ContainerSlots (generate_bag_items.py).
// A stack's cell is the backpack's 0-15 or 16 + bag * 36 + slot; a bag with a BagFamily holds only items
// sharing one of its family bits (Player::CanStoreItem_InSpecificSlot).
#include "game/local_gameplay.hpp"
#include <algorithm>
#include <array>
#include <iterator>
#include <type_traits>
namespace wowee::game {
struct LocalBagItem { uint32_t entry; uint8_t slots; uint32_t family; };
inline constexpr LocalBagItem kLocalBagItems[] = {
#include "game/local_bag_items_generated.inc"
};
struct LocalItemBagFamily { uint32_t entry, family; };
inline constexpr LocalItemBagFamily kLocalItemBagFamilies[] = {
#include "game/local_item_bag_families_generated.inc"
};
inline constexpr uint8_t kLocalBackpackCells = 16, kLocalBagCount = 4, kLocalBagMaxCells = 36;
// the keyring (KEYRING_SLOT_START 86 .. END 118): cells 160-191, keys only (BAG_FAMILY_MASK_KEYS).
inline constexpr uint8_t kLocalKeyringFirstCell = 160, kLocalKeyringCells = 32;
inline constexpr uint32_t kLocalBagFamilyKeys = 0x100;
static_assert(kLocalBackpackCells + kLocalBagCount * kLocalBagMaxCells == kLocalKeyringFirstCell, "cells 0-159");
static_assert(kLocalKeyringFirstCell + kLocalKeyringCells == LocalGameplay::MaxInventory, "the keyring 160-191");
inline const LocalBagItem* localBagItem(uint32_t entry) {
    const auto it = std::lower_bound(std::begin(kLocalBagItems), std::end(kLocalBagItems), entry,
        [](const LocalBagItem& b, uint32_t e) { return b.entry < e; });
    return it != std::end(kLocalBagItems) && it->entry == entry ? &*it : nullptr;
}
inline uint32_t localItemBagFamily(uint32_t entry) {
    const auto it = std::lower_bound(std::begin(kLocalItemBagFamilies), std::end(kLocalItemBagFamilies), entry,
        [](const LocalItemBagFamily& b, uint32_t e) { return b.entry < e; });
    return it != std::end(kLocalItemBagFamilies) && it->entry == entry ? it->family : 0;
}
inline constexpr uint8_t localBagCell(uint8_t bag, uint8_t slot) { return uint8_t(kLocalBackpackCells + bag * kLocalBagMaxCells + slot); }
/// -1 the backpack, 0-3 a bag, -3 the keyring, -2 no cell.
inline int localCellBag(uint32_t cell) {
    if (cell < kLocalBackpackCells) return -1;
    if (cell >= LocalGameplay::MaxInventory) return -2;
    if (cell >= kLocalKeyringFirstCell) return -3;
    return int((cell - kLocalBackpackCells) / kLocalBagMaxCells);
}
inline uint8_t localBagCells(const LocalRealmPlayer& p, uint8_t bag) {
    if (bag >= kLocalBagCount || !p.bags[bag].itemId) return 0;
    const auto* b = localBagItem(p.bags[bag].itemId);
    return b ? b->slots : 0;
}
inline uint32_t localBagFamily(const LocalRealmPlayer& p, uint8_t bag) {
    const auto* b = bag < kLocalBagCount && p.bags[bag].itemId ? localBagItem(p.bags[bag].itemId) : nullptr;
    return b ? b->family : 0;
}
inline bool localCellExists(const LocalRealmPlayer& p, uint32_t cell) {
    const int bag = localCellBag(cell);
    if (bag == -1 || bag == -3) return true;
    if (bag < 0) return false;
    return (cell - kLocalBackpackCells) % kLocalBagMaxCells < localBagCells(p, uint8_t(bag));
}
inline bool localCellAccepts(const LocalRealmPlayer& p, uint32_t cell, uint32_t itemId) {
    if (!localCellExists(p, cell)) return false;
    const int bag = localCellBag(cell);
    if (bag == -3) return (localItemBagFamily(itemId) & kLocalBagFamilyKeys) != 0; // the keyring holds keys alone
    if (bag < 0) return true;
    const uint32_t family = localBagFamily(p, uint8_t(bag));
    // A bag is never put inside a specialised bag (the soul-shard bags hold only shards).
    return !family || (localItemBagFamily(itemId) & family) != 0;
}
inline uint32_t localInventoryCapacity(const LocalRealmPlayer& p) {
    uint32_t total = kLocalBackpackCells;
    for (uint8_t b = 0; b < kLocalBagCount; ++b) total += localBagCells(p, b);
    return total;
}
/// Player::CanStoreItem's search for a free slot: a family item's specialised bags first, then the backpack,
/// then the ordinary bags.
template<class Fn> inline void localForEachStoreCell(const LocalRealmPlayer& p, uint32_t itemId, Fn&& fn) {
    const uint32_t family = localItemBagFamily(itemId);
    // A key goes to the keyring first (Player::CanStoreItems' BAG_FAMILY_MASK_KEYS search).
    if (family & kLocalBagFamilyKeys) for (uint8_t s = 0; s < kLocalKeyringCells; ++s) if (fn(uint8_t(kLocalKeyringFirstCell + s))) return;
    if (family) for (uint8_t b = 0; b < kLocalBagCount; ++b)
        if (localBagFamily(p, b) & family) for (uint8_t s = 0; s < localBagCells(p, b); ++s) if (fn(localBagCell(b, s))) return;
    for (uint8_t s = 0; s < kLocalBackpackCells; ++s) if (fn(s)) return;
    for (uint8_t b = 0; b < kLocalBagCount; ++b)
        if (!localBagFamily(p, b)) for (uint8_t s = 0; s < localBagCells(p, b); ++s) if (fn(localBagCell(b, s))) return;
}
// the bank: its 28 slots (bank index 1-28) and its seven bag slots, bought one by one at
// BankBagSlotPrices.dbc's price, whose cells are bank index 29 + bag * 36 + slot.
inline constexpr uint8_t kLocalBankBagCount = 7;
inline constexpr uint32_t kLocalBankCells = kLocalBankSlots + kLocalBankBagCount * kLocalBagMaxCells;
inline constexpr std::array<uint32_t, kLocalBankBagCount> kLocalBankBagSlotPrices{1000, 10000, 100000, 250000, 250000, 250000, 250000};
inline uint8_t localBankBagCells(const LocalRealmPlayer& p, uint8_t bag) {
    if (bag >= kLocalBankBagCount || bag >= p.bankBagSlots || !p.bankBags[bag].itemId) return 0;
    const auto* b = localBagItem(p.bankBags[bag].itemId);
    return b ? b->slots : 0;
}
inline uint32_t localBankBagFamily(const LocalRealmPlayer& p, uint8_t bag) {
    const auto* b = bag < kLocalBankBagCount && p.bankBags[bag].itemId ? localBagItem(p.bankBags[bag].itemId) : nullptr;
    return b ? b->family : 0;
}
/// The stack at a 1-based bank index, nullptr when the bank has no such cell.
template<class Player> inline auto* localBankCell(Player& p, uint32_t index) {
    using Stack = std::conditional_t<std::is_const_v<Player>, const LocalItemStack, LocalItemStack>;
    if (!index || index > kLocalBankCells) return static_cast<Stack*>(nullptr);
    if (index <= kLocalBankSlots) return static_cast<Stack*>(&p.bank[index - 1]);
    const uint32_t cell = index - kLocalBankSlots - 1, bag = cell / kLocalBagMaxCells, slot = cell % kLocalBagMaxCells;
    if (slot >= localBankBagCells(p, uint8_t(bag))) return static_cast<Stack*>(nullptr);
    return static_cast<Stack*>(&p.bankBagItems[cell]);
}
inline bool localBankCellAccepts(const LocalRealmPlayer& p, uint32_t index, uint32_t itemId) {
    if (!localBankCell(p, index)) return false;
    if (index <= kLocalBankSlots) return true;
    const uint32_t family = localBankBagFamily(p, uint8_t((index - kLocalBankSlots - 1) / kLocalBagMaxCells));
    return !family || (localItemBagFamily(itemId) & family) != 0;
}
/// Every bank stack, the bank's own slots then its bags' cells.
template<class Player, class Fn> inline void localForEachBankStack(Player& p, Fn&& fn) {
    for (auto& s : p.bank) fn(s);
    for (auto& s : p.bankBagItems) fn(s);
}
inline bool localBankBagEmpty(const LocalRealmPlayer& p, uint8_t bag) {
    for (uint8_t s = 0; s < kLocalBagMaxCells; ++s) if (p.bankBagItems[bag * kLocalBagMaxCells + s].itemId) return false;
    return true;
}
/// A bag's cells hold nothing (Item::IsNotEmptyBag is false).
inline bool localBagEmpty(const LocalRealmPlayer& p, uint8_t bag) {
    return std::none_of(p.inventory.begin(), p.inventory.end(), [&](const LocalItemStack& s) {
        return s.itemId && localCellBag(s.bagSlot) == int(bag); });
}
}
