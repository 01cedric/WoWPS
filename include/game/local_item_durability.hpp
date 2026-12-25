#pragma once
// Item durability: item_template MaxDurability (Item::Create gives a new item all of it), the losses of
// Player::DurabilityLossAll / DurabilityPointsLoss, a broken item's mods off (Player::_ApplyItemMods skips an item
// at 0 durability), and Player::DurabilityRepair's price from the client DurabilityCosts / DurabilityQuality tables
// (tools/local_realm/generate_item_durability.py).
#include <algorithm>
#include <array>
#include <cstdint>
#include <iterator>

namespace wowee::game {

struct LocalItemDurability { uint32_t item, maxDurability, itemLevel, quality, itemClass, subClass; };
struct LocalDurabilityCost { uint32_t itemLevel; std::array<uint32_t, 29> multiplier; };
struct LocalDurabilityQuality { uint32_t id; float qualityMod; };
inline constexpr LocalItemDurability kLocalItemDurability[] = {
#include "game/local_item_durability_generated.inc"
};
inline constexpr LocalDurabilityCost kLocalDurabilityCosts[] = {
#include "game/local_durability_costs_generated.inc"
};
inline constexpr LocalDurabilityQuality kLocalDurabilityQuality[] = {
#include "game/local_durability_quality_generated.inc"
};
// worldserver.conf defaults: DurabilityLoss.OnDeath 10, DurabilityLoss.OnSpiritResurrect 25, DurabilityLossChance.Damage 0.5.
inline constexpr uint32_t kLocalDurabilityLossOnDeathPct = 10, kLocalDurabilityLossOnSpiritResurrectPct = 25;
inline constexpr uint32_t kLocalDurabilityLossDamageChanceBp = 50; // 0.5 % in 1/100 percent

inline const LocalItemDurability* localItemDurability(uint32_t item) {
    const auto* end = std::end(kLocalItemDurability);
    const auto* it = std::lower_bound(std::begin(kLocalItemDurability), end, item, [](const LocalItemDurability& r, uint32_t id) { return r.item < id; });
    return it != end && it->item == item ? it : nullptr;
}
inline uint32_t localItemMaxDurability(uint32_t item) { const auto* d = localItemDurability(item); return d ? d->maxDurability : 0; }

/// ItemSubClassToDurabilityMultiplierId: a weapon's subclass, an armour's subclass + 21, else 0.
inline uint32_t localDurabilityMultiplierId(uint32_t itemClass, uint32_t subClass) {
    return itemClass == 2 ? subClass : itemClass == 4 ? subClass + 21 : 0;
}
/// Player::DurabilityRepair of one item with cost: LostDurability x the DurabilityCosts multiplier of the item level and
/// subclass x the DurabilityQuality row (Quality + 1) * 2, then x the reputation discount (RATE_REPAIRCOST 1); a cost
/// of 0 is 1 (ITEM_QUALITY_ARTIFACT). 0 when nothing is lost or a table row is missing.
inline uint32_t localDurabilityRepairCost(uint32_t item, uint32_t curDurability, uint32_t maxDurability, float discountMod) {
    if (!maxDurability || curDurability >= maxDurability) return 0;
    const auto* d = localItemDurability(item);
    if (!d) return 0;
    const auto cost = std::find_if(std::begin(kLocalDurabilityCosts), std::end(kLocalDurabilityCosts),
                                   [&](const LocalDurabilityCost& r) { return r.itemLevel == d->itemLevel; });
    const uint32_t qualityId = (d->quality + 1) * 2;
    const auto quality = std::find_if(std::begin(kLocalDurabilityQuality), std::end(kLocalDurabilityQuality),
                                      [&](const LocalDurabilityQuality& r) { return r.id == qualityId; });
    const uint32_t multiplierId = localDurabilityMultiplierId(d->itemClass, d->subClass);
    if (cost == std::end(kLocalDurabilityCosts) || quality == std::end(kLocalDurabilityQuality) || multiplierId >= cost->multiplier.size()) return 0;
    const uint32_t lost = maxDurability - curDurability;
    uint32_t costs = uint32_t(lost * cost->multiplier[multiplierId] * double(quality->qualityMod));
    costs = uint32_t(costs * discountMod);
    return costs ? costs : 1;
}

} // namespace wowee::game
