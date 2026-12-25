#include "game/local_services.hpp"
#include <cassert>
#include <iostream>
#include <set>

using namespace wowee::game;

namespace wowee::game {
const LocalItemDefinition* LocalWorldContent::item(uint32_t) const { return nullptr; }
}

int main() {
    static_assert(LocalGameplay::MaxRecipes == 1536); // 4.1664 covers AzerothCore's largest legal book (1270)
    static_assert(LocalGameplay::MaxProfessions == 16); // Solo-Balance MaxPrimaryTradeSkill = 11 beside the secondaries
    static_assert(kLocalMaxPrimaryProfessions == 2);

    const auto& ranks = localProfessionRanks();
    assert(ranks.size() == 6);
    const uint16_t caps[] = {75,150,225,300,375,450};
    for (size_t i=0;i<ranks.size();++i) {
        assert(ranks[i].cap == caps[i]);
        if (i) assert(ranks[i-1].cap < ranks[i].cap);
    }
    assert(localNextProfessionRank(75) && localNextProfessionRank(75)->cap == 150);
    assert(localNextProfessionRank(375) && localNextProfessionRank(375)->cap == 450);
    assert(localNextProfessionRank(450) == nullptr);

    const auto& professions = localBuiltinProfessions();
    assert(professions.size() == 14);
    std::set<uint32_t> ids;
    size_t primaries=0, secondaries=0;
    for (const auto& p : professions) {
        assert(p.id && ids.insert(p.id).second && !p.name.empty());
        if (p.category == kLocalSkillCategoryProfession) ++primaries;
        else if (p.category == kLocalSkillCategorySecondary) ++secondaries;
        else assert(false);
    }
    assert(primaries == 11 && secondaries == 3);
    assert(ids.count(755) && ids.count(773)); // Jewelcrafting + Inscription.

    LocalRecipe recipe;
    recipe.requiredSkill = 1;
    recipe.trivialLow = 50;
    recipe.trivialHigh = 100;
    assert(localCraftSkillChance(recipe, 1) == 1000);
    // 4.1664 the expectations follow 4.978's AzerothCore rule (SkillGainChance at 100/75/25/0 %:
    // orange below TrivialLow, yellow up to (Low+High)/2, green up to TrivialHigh, grey from there).
    assert(localCraftSkillChance(recipe, 49) == 1000);
    assert(localCraftSkillChance(recipe, 50) == 750);
    assert(localCraftSkillChance(recipe, 74) == 750);
    assert(localCraftSkillChance(recipe, 75) == 250);
    assert(localCraftSkillChance(recipe, 99) == 250);
    assert(localCraftSkillChance(recipe, 100) == 0);
    assert(localCraftSkillChance(recipe, 450) == 0);

    recipe.trivialLow = 0;
    recipe.trivialHigh = 0;
    assert(localCraftSkillChance(recipe, 1) == 0);

    // A full local book comfortably exceeds the old u8/96-entry cap.
    std::vector<uint32_t> book;
    for (uint32_t i=1;i<=LocalGameplay::MaxRecipes;++i) book.push_back(100000+i);
    assert(book.size() == 1536 && book.front() == 100001 && book.back() == 101536);

    std::cout << "PASS 4.4 profession core: 14 WotLK skills, 6 rank caps, deterministic orange/yellow/green/grey progression, 1536-recipe capacity\n";
}
