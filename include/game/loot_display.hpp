#pragma once
#include <cstddef>

namespace wowee::game {
// FrameXML keeps the original button numbers until LOOT_CLOSED. The wire
// indices can be sparse and are unrelated to the optional coin button.
template<class Loot>
int lootDisplaySlot(const Loot& layout, unsigned wire) {
    int slot = layout.gold ? 1 : 0;
    for (const auto& item : layout.items) {
        ++slot;
        if (item.slotIndex == wire) return slot;
    }
    return 0;
}
template<class Loot>
auto lootDisplayItem(const Loot& layout, const Loot& live, int slot)
    -> decltype(&live.items.front()) {
    if (slot < 1 || layout.lootGuid != live.lootGuid) return nullptr;
    const auto index = static_cast<std::size_t>(slot - 1);
    const std::size_t coin = layout.gold ? 1u : 0u;
    if (index < coin || index - coin >= layout.items.size()) return nullptr;
    const auto wire = layout.items[index - coin].slotIndex;
    for (const auto& item : live.items) if (item.slotIndex == wire) return &item;
    return nullptr;
}
}
