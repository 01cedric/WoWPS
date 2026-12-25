#pragma once
#include "game/local_gameplay.hpp"
#include "game/local_weapon_imbue.hpp"
#include <algorithm>

namespace wowee::game {
inline bool localArenaEnchantAllowed(const LocalWorldContent& content,uint32_t id) {
    return content.arenaEnchantmentsReady&&id&&std::binary_search(
        content.arenaAllowedEnchantments.begin(),content.arenaAllowedEnchantments.end(),id);
}
// The local imbue holder represents the item's modifier, not an ordinary
// independently removable Unit aura. Preserve it only for the actually worn
// enchanted weapon and an enchantment allowed by the original source rule.
inline bool localArenaRetainsItemEnchantAura(const LocalRealmPlayer& player,
    const LocalWorldContent& content,const LocalSpellDefinition& spell) {
    const auto* worn=localMainHandStack(player);
    return spell.weaponImbueKind&&worn&&worn->instance.temporaryEnchantId==spell.weaponImbueEnchant&&
        localArenaEnchantAllowed(content,spell.weaponImbueEnchant);
}
inline size_t localRemoveArenaEntryTemporaryEnchantments(LocalRealmPlayer& player,
                                                        const LocalWorldContent& content) {
    if(!content.arenaEnchantmentsReady)return 0; // Explicit legacy authored content.
    std::vector<uint32_t> removed;
    for(auto& stack:player.inventory) {
        const auto id=stack.instance.temporaryEnchantId;
        if(id&&!localArenaEnchantAllowed(content,id)) {
            removed.push_back(id);stack.instance.temporaryEnchantId=0;stack.instance.temporaryEnchantRemainingMs=0;
        }
    }
    std::erase_if(player.statAuras,[&](const auto& aura){
        const auto* spell=content.spell(aura.spellId);
        return spell&&spell->weaponImbueEnchant&&
            std::find(removed.begin(),removed.end(),spell->weaponImbueEnchant)!=removed.end();
    });
    return removed.size();
}
// PlayerStorage::DestroyConjuredItems(update): only carried items, not bank.
// Equipped references reserve inventory copies in the local representation.
// Call on a staged player; failed world admission must never consume items.
inline size_t localRemoveArenaEntryConjuredItems(LocalRealmPlayer& player,
                                                const LocalWorldContent& content) {
    const auto removed = [&](uint32_t id) {
        const auto* item = content.item(id);
        return item && item->isConjuredConsumable();
    };
    size_t count = 0;
    for (const auto& stack : player.inventory)
        if (removed(stack.itemId)) count += stack.count;
    std::erase_if(player.inventory, [&](const auto& stack) { return removed(stack.itemId); });
    for (auto& equipment : player.equipment)
        if (removed(equipment)) equipment = 0;
    return count;
}
}
