// 4.966 Skinning (Spell::CheckCast SPELL_EFFECT_SKINNING, Spell::EffectSkinning): the production
// skinning loot table, the skinnable corpse, the skill requirement and the gathering skill-up.
#include "game/local_gameplay.hpp"
#include "game/local_skinning.hpp"
#include <algorithm>
#include <cassert>
#include <iostream>

using namespace wowee::game;

int main() {
    const auto* boar = localSkinningCreature(113);   // Stonetusk Boar: skinning_loot_template 100002.
    assert(boar && boar->loot == 100002 && boar->skill == 393 && !boar->elite);
    const auto* bog = localSkinningCreature(17723);  // an elite skinned with Herbalism (type_flags 0x100).
    assert(bog && bog->skill == 182 && bog->elite);
    assert(localSkinningRows(100002).size() == 2);
    assert(localSkinningCheckValue(1, 5) <= 1 && localSkinningCheckValue(50, 15) == 50 && localSkinningCheckValue(100, 30) == 150);
    assert(localSkinningGainBasis(5) == 0 && localSkinningGainBasis(15) == 50 && localSkinningGainBasis(40) == 200);

    auto content = std::make_shared<LocalWorldContent>();
    for (uint32_t id : {2318u, 2934u}) {
        LocalItemDefinition item; item.id = id; item.name = id == 2318 ? "Light Leather" : "Ruined Leather Scraps"; item.stack = 20;
        content->items.push_back(item);
    }
    for (uint32_t id : {113u, 17723u}) {
        LocalNpcDefinition npc; npc.id = id; npc.name = "Fixture beast";
        if (id == 113) npc.loot = {{2934, 1}};
        content->npcs.push_back(npc);
    }
    std::sort(content->items.begin(), content->items.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
    std::sort(content->npcs.begin(), content->npcs.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
    LocalGameplay game; game.useContent(content);
    LocalRealmNpc corpse; corpse.guid = 10; corpse.entry = 113; corpse.name = "Stonetusk Boar"; corpse.x = 1; corpse.level = 5;
    corpse.dead = true; corpse.skinnable = true; corpse.lootOwner = 1;
    game.setRemoteNpcs({corpse});
    LocalRealmPlayer p; p.guid = 1; p.name = "Skinner"; p.x = p.y = p.z = 0;
    std::vector<LocalRealmPlayer*> players{&p}; std::string result;
    LocalRealmCommand skin{LocalAction::SkinCreature, 10, 0};
    auto reject = [&](const char* why) {
        const auto before = p;
        assert(!game.execute(p, skin, players, result));
        assert(result.find(why) != std::string::npos);
        assert(p.inventory == before.inventory && p.professions.size() == before.professions.size() &&
               (p.professions.empty() || p.professions[0].current == before.professions[0].current));
    };
    reject("Requires Skinning");
    p.professions.push_back({393, 1, 75, 0});
    corpse.lootable = true; game.setRemoteNpcs({corpse}); reject("not looted");
    // Creature::AllLootRemovedFromCorpse: taking the corpse's loot leaves it skinnable.
    corpse.skinnable = false; game.setRemoteNpcs({corpse});
    assert(game.execute(p, LocalRealmCommand{LocalAction::Loot, 10, 0}, players, result));
    assert(game.npcs()[0].skinnable && !game.npcs()[0].lootable && p.inventory.size() == 1 && p.inventory[0].itemId == 2934);
    p.inventory.clear(); corpse.skinnable = true;
    corpse.lootable = false; corpse.level = 25; game.setRemoteNpcs({corpse}); reject("skill is not high enough"); // (25 - 10) * 10
    corpse.level = 5; game.setRemoteNpcs({corpse});
    p.inventory.assign(LocalGameplay::MaxInventory, {117, 1}); reject("Inventory full");
    p.inventory.clear();
    assert(game.execute(p, skin, players, result) && result.find("Skinned") == 0);
    assert(p.inventory.size() == 1 && (p.inventory[0].itemId == 2318 || p.inventory[0].itemId == 2934));
    assert(p.professions[0].current == 2);                  // orange: every skinning teaches a point
    const auto skinned = game.npcs();
    assert(std::none_of(skinned.begin(), skinned.end(), [](const auto& n) { return n.skinnable; }));
    reject("unskinnable");                                   // UNIT_FLAG_SKINNABLE was cleared
    corpse.dead = false; game.setRemoteNpcs({corpse}); reject("unskinnable");

    // Herbalism on a creature that skins with it; an elite doubles the gathering chance.
    LocalRealmNpc bogling = corpse; bogling.guid = 11; bogling.entry = 17723; bogling.dead = true; bogling.skinnable = true;
    bogling.level = 5; game.setRemoteNpcs({bogling});
    LocalRealmCommand herb{LocalAction::SkinCreature, 11, 0};
    assert(!game.execute(p, herb, players, result) && result.find("Herbalism") != std::string::npos);

    // P20 LAN270 with loot windows (LootWindows) Spell::EffectSkinning's SendLoot(LOOT_SKINNING) opens the skinning loot in
    // the window: nothing reaches the bags until it is taken; released with loot left it stays on the corpse for the
    // skinner's next CMSG_LOOT ("if loot is already skinning loot"), looted and released it ends (AllLootRemovedFromCorpse).
    assert(game.execute(p, LocalRealmCommand{LocalAction::LootWindows, 0, 1}, players, result));
    LocalRealmNpc wolf = corpse; wolf.guid = 12; wolf.dead = true; wolf.skinnable = true; wolf.lootable = false; wolf.level = 5;
    game.setRemoteNpcs({wolf}); p.inventory.clear();
    assert(game.execute(p, LocalRealmCommand{LocalAction::SkinCreature, 12, 0}, players, result) && p.inventory.empty());
    auto view = game.lootWindowView(p.guid);
    assert(view.npc == 12 && view.type == 6 && view.openSerial && view.slots.size() == 1 && !game.npcs()[0].skinnable);
    const uint32_t skinItem = view.slots[0].itemId;
    LocalRealmPlayer other = p; other.guid = 2;
    assert(!game.execute(other, LocalRealmCommand{LocalAction::LootOpen, 12, 0}, players, result) && result == "Loot is reserved for another player");
    assert(game.execute(p, LocalRealmCommand{LocalAction::LootRelease, 12, 0}, players, result) && !game.lootWindowView(p.guid).npc);
    assert(game.execute(p, LocalRealmCommand{LocalAction::LootOpen, 12, 0}, players, result));
    view = game.lootWindowView(p.guid); assert(view.npc == 12 && view.type == 6 && view.slots.size() == 1);
    assert(game.execute(p, LocalRealmCommand{LocalAction::LootItem, 12, 0}, players, result) && p.inventory.size() == 1 && p.inventory[0].itemId == skinItem);
    assert(!game.execute(p, LocalRealmCommand{LocalAction::LootItem, 12, 0}, players, result) && result == "That item is no longer there");
    assert(game.execute(p, LocalRealmCommand{LocalAction::LootRelease, 12, 0}, players, result));
    assert(!game.execute(p, LocalRealmCommand{LocalAction::LootOpen, 12, 0}, players, result)); // the skinning loot ended
    std::cout << "PASS skinning: generated skinloot table (skill by type_flags, elite), skinnable corpse, looted first, (level - 10) * 10 requirement, bag space, gathering skill-up, flag cleared; "
                 "LAN270 the skinning loot window (LOOT_SKINNING), owner only, kept on release, reopened, taken, ended\n";
}
