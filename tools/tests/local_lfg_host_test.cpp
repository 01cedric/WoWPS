#include "local_bg_authority_fixture.hpp"
#include "game/local_lfg_dungeons.hpp"

// 4.917 what the Dungeon Finder asks of the gameplay host: its auras, the
// teleport into the group's instance and back (TeleportPlayer /
// TeleportToEntryPoint) and the reward of a Dungeon Finder quest, once a day.
int main() {
    Fixture f;
    auto& a = f.owners[0];
    auto& b = f.owners[1];
    assert(f.game.setClientMaps({{0,0,0,0,"World"},{36,1,5,0,"Deadmines"}},f.result));
    // 71328 Dungeon Cooldown: placed, refreshed in place, removed.
    assert(f.game.addFinderAura(a,kLocalLfgSpellDungeonCooldown,900000) && LocalGameplay::hasAura(a,kLocalLfgSpellDungeonCooldown));
    assert(f.game.addFinderAura(a,kLocalLfgSpellDungeonCooldown,1000));
    assert(std::count_if(a.statAuras.begin(),a.statAuras.end(),[](const auto& x){return x.spellId==kLocalLfgSpellDungeonCooldown;})==1);
    assert(f.game.removeFinderAura(a,kLocalLfgSpellDungeonCooldown) && !LocalGameplay::hasAura(a,kLocalLfgSpellDungeonCooldown));
    assert(!f.game.removeFinderAura(a,kLocalLfgSpellDungeonCooldown));

    // Both members of a party land in the same instance of the Deadmines.
    LocalParty party; party.id = 7; party.members = {a.guid,b.guid}; party.subgroups = {0,0};
    assert(f.game.setPartyMembership({party}));
    const auto* deadmines = localLfgDungeon(6);
    for (auto* p : {&a, &b}) { p->mapId = 0; p->instanceId = 0; p->hasInstanceReturn = false; p->x = -8949.f; p->y = -132.f; p->z = 83.f; }
    const uint32_t homeMap = a.mapId; const float homeX = a.x;
    assert(f.game.teleportToFinderDungeon(a,deadmines->map,deadmines->x,deadmines->y,deadmines->z,deadmines->o,f.players,f.result));
    assert(a.mapId == 36 && a.instanceId && a.hasInstanceReturn && a.x == deadmines->x);
    assert(f.game.teleportToFinderDungeon(b,deadmines->map,deadmines->x,deadmines->y,deadmines->z,deadmines->o,f.players,f.result));
    assert(b.instanceId == a.instanceId);
    assert(!f.game.teleportToFinderDungeon(a,0,0,0,0,0,f.players,f.result));   // not an instance
    assert(f.game.teleportToEntryPoint(a,f.result) && a.mapId == homeMap && a.x == homeX && !a.instanceId);
    assert(!f.game.teleportToEntryPoint(a,f.result));

    // Daily Normal Random (1st) below the cap: XPValue as experience, RewardMoney, then done for the day.
    f.game.setQuestResetPeriods(100,10);
    a.level = 79; a.xp = 0; a.xpToLevel = 10000000;
    const uint32_t money = a.money;
    assert(!f.game.finderQuestDoneToday(a,24790));
    assert(f.game.rewardFinderQuest(a,24790,f.result));
    assert(a.money == money + 148000 && a.xp == 33100 && f.game.finderQuestDoneToday(a,24790));
    // At the cap the experience is paid as money (XPValue(80) * 6 copper).
    b.level = 80;
    const uint32_t capMoney = b.money;
    assert(f.game.rewardFinderQuest(b,24790,f.result) && b.money == capMoney + 148000 + 33100 * 6);
    // The next day's reset frees it again.
    f.game.setQuestResetPeriods(101,10);
    assert(!f.game.finderQuestDoneToday(a,24790));
    assert(!f.game.rewardFinderQuest(a,1,f.result));
    std::puts("local_lfg_host_test: ok");
    return 0;
}
