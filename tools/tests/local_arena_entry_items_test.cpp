#include "game/local_arena_entry_items.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
int main() {
    LocalWorldContent content;
    for (uint32_t id = 1; id <= 4; ++id) {
        LocalItemDefinition item; item.id = id;
        item.sourceItemClass = id == 3 ? 2 : id == 4 ? 255 : 0;
        item.sourceItemFlags = id == 2 ? 0 : 2;
        content.items.push_back(item);
    }
    LocalRealmPlayer player;
    player.inventory = {{1,5,0},{2,2,1},{1,3,2},{3,1,3},{4,1,4},{999,1,5}};
    player.equipment[0] = 1; player.equipment[1] = 3;
    player.bank[0] = {1,10,0}; player.bank[0].instance.permanentEnchantId = 99;
    const auto bank = player.bank;
    const auto original = player;
    auto staged = player;
    assert(localRemoveArenaEntryConjuredItems(staged,content) == 8);
    assert(player.inventory == original.inventory && player.equipment == original.equipment);
    assert(staged.bank == bank && staged.inventory.size() == 4);
    assert(staged.equipment[0] == 0 && staged.equipment[1] == 3);
    assert(staged.inventory[0].itemId == 2 && staged.inventory[0].bagSlot == 1);
    assert(localRemoveArenaEntryConjuredItems(staged,content) == 0);
    std::cout << "PASS staged carried conjured-consumable removal, bank preservation, non-consumable/unknown retention and idempotence; host integration not covered\n";
    return 0;
}
