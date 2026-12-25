#include "game/local_lfg_dungeons.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>

using namespace wowee::game;

int main() {
    // LoadLFGDungeons keeps the dungeon, raid, heroic and random rows, sorted by id.
    static_assert(std::size(kLocalLfgDungeons) == 136);
    for (size_t i = 1; i < std::size(kLocalLfgDungeons); ++i) assert(kLocalLfgDungeons[i - 1].id < kLocalLfgDungeons[i].id);
    for (const auto& d : kLocalLfgDungeons) {
        assert(d.type == kLocalLfgTypeDungeon || d.type == kLocalLfgTypeRaid || d.type == kLocalLfgTypeHeroic ||
               d.type == kLocalLfgTypeRandom);
        assert(d.hasPosition == (d.type != kLocalLfgTypeRandom));   // every other one has a teleport point
    }
    const auto* deadmines = localLfgDungeon(6);
    assert(deadmines && deadmines->map == 36 && deadmines->minLevel == 15 && deadmines->maxLevel == 25 &&
           !std::strcmp(deadmines->name, "Deadmines"));
    // lfg_dungeon_template wins over the entrance trigger (Scholomance 196.37 / 127.05).
    const auto* scholo = localLfgDungeon(2);
    assert(scholo && scholo->x == 196.37f && scholo->y == 127.05f);
    assert(localLfgDungeon(261)->entry() == 261u + (6u << 24));
    assert(localLfgDungeon(261 + (6u << 24)) == localLfgDungeon(261));   // entries carry the type in the top byte
    assert(!localLfgDungeon(3) && localLfgDungeonType(258) == kLocalLfgTypeRandom && !localLfgDungeonType(9999));

    // GetDungeonsByRandom: a random stands for the non-random dungeons of its group.
    const auto wotlk = localLfgDungeonsByRandom(261);
    assert(!wotlk.empty() && !wotlk.count(261) && wotlk.count(251));   // The Forge of Souls (normal)
    for (const auto id : wotlk) assert(localLfgDungeon(id)->group == 4 && localLfgDungeon(id)->type != kLocalLfgTypeRandom);
    assert(localLfgDungeonsByRandom(262).count(252) && !localLfgDungeonsByRandom(262).count(251));
    assert(localLfgDungeonsByRandom(0).size() == std::size(kLocalLfgDungeons));

    // GetRandomDungeonReward: the first bracket at or above the level, else the highest.
    assert(localLfgRandomReward(258, 10)->firstQuest == 24881);
    assert(localLfgRandomReward(258, 15)->firstQuest == 24881);
    assert(localLfgRandomReward(258, 16)->firstQuest == 24882);
    assert(localLfgRandomReward(258, 60)->firstQuest == 24886 && localLfgRandomReward(258, 70)->firstQuest == 24886);
    assert(localLfgRandomReward(261, 80)->firstQuest == 24790 && localLfgRandomReward(261, 80)->otherQuest == 24791);
    assert(localLfgRandomReward(285, 80)->otherQuest == 0 && !localLfgRandomReward(6, 20));

    // instance_encounters.lastEncounterDungeon: Edwin VanCleef (DungeonEncounter 167) ends Deadmines.
    assert(localLfgFinalEncounterDungeon(167) == 6);
    assert(!localLfgFinalEncounterDungeon(161));

    // 4.917 the reward quests: XPValue below the cap, XPValue(80) * 6 copper at it, plus RewardMoney.
    const auto* normal = localLfgQuest(24790);
    assert(normal && normal->level == 80 && normal->xpDifficulty == 7 && normal->money == 148000 &&
           normal->items[0][0] == 47241 && normal->items[0][1] == 2);
    assert(localLfgQuestXpValue(*normal, 79) == 33100);
    auto pay = localLfgQuestPayout(*normal, 80);
    assert(pay.xp == 0 && pay.money == 33100u * 6 + 148000);
    pay = localLfgQuestPayout(*normal, 79);
    assert(pay.xp == 33100 && pay.money == 148000);
    for (const auto& r : kLocalLfgRewards) {
        assert(localLfgQuest(r.firstQuest));
        assert(!r.otherQuest || localLfgQuest(r.otherQuest));
    }
    // A quest far below the player gives a tenth (diffFactor 1), rounded to 5.
    const auto* low = localLfgQuest(24881);
    assert(low && localLfgQuestXpValue(*low, 60) <= localLfgQuestXpValue(*low, 15) / 10 + 5);

    LocalLfgHoliday h{};
    assert(localLfgSeasonHoliday(285, h) && h == LocalLfgHoliday::HallowsEnd);
    assert(localLfgSeasonHoliday(288, h) && h == LocalLfgHoliday::LoveIsInTheAir && !localLfgSeasonHoliday(6, h));

    // InitializeLockedDungeons, in its order.
    LocalLfgLockFacts f;
    f.level = 20;
    assert(!localLfgLockStatus(*deadmines, f));
    f.level = 14; assert(localLfgLockStatus(*deadmines, f) == kLocalLfgLockTooLowLevel);
    f.level = 26; assert(localLfgLockStatus(*deadmines, f) == kLocalLfgLockTooHighLevel);
    f.level = 20; f.expansion = 0;
    assert(localLfgLockStatus(*localLfgDungeon(251), f) == kLocalLfgLockExpansion);
    f.expansion = 2; f.level = 80; f.permBoundHeroic = true;
    assert(localLfgLockStatus(*localLfgDungeon(252), f) == kLocalLfgLockRaidLocked);
    assert(!localLfgLockStatus(*localLfgDungeon(251), f));                  // the normal mode has no save
    f.permBoundHeroic = false;
    assert(localLfgLockStatus(*localLfgDungeon(285), f) == kLocalLfgLockNotInSeason);
    f.seasonActive = true; assert(!localLfgLockStatus(*localLfgDungeon(285), f));
    f.deathKnightWithoutQuest = true; assert(localLfgLockStatus(*localLfgDungeon(251), f) == kLocalLfgLockQuest);
    f.deathKnightWithoutQuest = false;
    f.missingItem = true; f.missingQuest = true;
    assert(localLfgLockStatus(*localLfgDungeon(251), f) == kLocalLfgLockQuest);  // the later check wins
    f.missingAchievement = true;
    assert(localLfgLockStatus(*localLfgDungeon(251), f) == kLocalLfgLockAchievement);

    // GetCompatibleDungeons: locks drop dungeons; the lock map only stays when nothing is left.
    std::map<uint64_t, std::map<uint32_t, uint32_t>> locks;
    auto lockOf = [](uint64_t guid, uint32_t dungeon) -> uint32_t {
        if (guid == 2 && dungeon == 6) return kLocalLfgLockTooHighLevel;
        if (guid == 3 && dungeon == 8) return kLocalLfgLockRaidLocked;
        return 0;
    };
    auto left = localLfgCompatibleDungeons({6, 8}, {1, 2, 3}, 0, lockOf, locks);
    assert(left.empty() && locks.at(2).at(6) == kLocalLfgLockTooHighLevel && locks.at(3).at(8) == kLocalLfgLockRaidLocked);
    left = localLfgCompatibleDungeons({6, 8}, {1, 2, 3}, 258, lockOf, locks);  // random: a save is no lock
    assert(left == LocalLfgDungeons{8} && locks.empty());
    std::puts("local_lfg_dungeons_test: ok");
    return 0;
}
