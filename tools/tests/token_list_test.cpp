// 4.1895 Blizzard_TokenUI (TokenFrame) over game::TokenList: headers by CurrencyCategory, the
// honor/arena rows (extraCurrencyType 2/1), collapse, "Unused" and the three backpack watches.
#include "game/token_list.hpp"
#include "synthetic_dbc.hpp"

#include <cstdlib>

using testdbc::check;
using wowee::game::TokenList;

int main(int argc, char** argv) {
    TokenList t;
    auto cats = testdbc::make(19, {{int64_t(1), int64_t(0), std::string("Miscellaneous")},
                                   {int64_t(2), int64_t(0), std::string("Player vs. Player")},
                                   {int64_t(22), int64_t(0), std::string("Dungeon and Raid")},
                                   {int64_t(3), int64_t(3), std::string("Unused")}});
    t.loadCategories(cats.get());
    auto src = [](uint32_t id, uint32_t item, uint32_t cat, const char* name, uint32_t count) {
        TokenList::Source s; s.currencyId = id; s.itemId = item; s.categoryId = cat; s.name = name; s.icon = "icon"; s.count = count;
        return s;
    };
    t.setSources({src(101, 40752, 22, "Emblem of Heroism", 12), src(102, 40753, 22, "Emblem of Valor", 3),
                  src(104, TokenList::kHonorPointsItem, 2, "Honor Points", 1500),
                  src(103, TokenList::kArenaPointsItem, 2, "Arena Points", 200),
                  src(1, 37711, 1, "Currency Token Test", 0)});
    check(t.size() == 6, "two headers with two currencies each (a currency held zero times is not listed)");
    check(t.row(1)->header && t.row(1)->name == "Dungeon and Raid", "headers in name order");
    check(t.row(2)->name == "Emblem of Heroism" && t.row(2)->count == 12, "currencies under their header by name");
    check(t.row(4)->header && t.row(4)->name == "Player vs. Player", "the PvP header");
    check(t.row(5)->name == "Arena Points" && t.row(5)->extraCurrencyType == 1, "arena points: extraCurrencyType 1");
    check(t.row(6)->extraCurrencyType == 2 && t.row(6)->count == 1500, "honor points: extraCurrencyType 2, the player field");
    check(!t.row(0) && !t.row(7), "out of range: nil");

    t.expand(1, false);
    check(t.size() == 4 && !t.row(1)->expanded && t.row(2)->header, "collapsing a header hides its currencies");
    t.expand(1, true);
    check(t.size() == 6 && t.row(1)->expanded, "expanding shows them again");

    check(t.setBackpack(2, true) && t.row(2)->watched, "watch Heroism on the backpack");
    check(t.setBackpack(5, true) && t.setBackpack(6, true), "watch arena and honor");
    check(!t.setBackpack(3, true), "a fourth watch is refused (three at most)");
    check(t.backpack(1)->name == "Emblem of Heroism" && t.backpack(3)->name == "Honor Points" && !t.backpack(4),
          "the backpack lists watches in pick order");
    check(t.setBackpack(5, false) && t.backpack(2)->name == "Honor Points", "unwatching closes the gap");

    t.setUnused(2, true);
    check(t.row(t.size() - 1)->header && t.row(t.size() - 1)->name == "Unused", "an unused currency moves under Unused, last");
    check(t.row(static_cast<int>(t.size()))->name == "Emblem of Heroism" && t.row(static_cast<int>(t.size()))->unused, "flagged unused");
    check(!t.backpack(1) || t.backpack(1)->name != "Emblem of Heroism", "and leaves the backpack");
    t.setUnused(static_cast<int>(t.size()), false);
    check(t.row(2)->name == "Emblem of Heroism" && !t.row(2)->unused, "back under its own header");

    // Client tables: every CurrencyTypes category names a CurrencyCategory row.
    const auto dir = testdbc::clientDir(argc, argv);
    auto types = testdbc::load(dir, "CurrencyTypes.dbc");
    auto realCats = testdbc::load(dir, "CurrencyCategory.dbc");
    if (!types || !realCats) {
        std::printf("SKIP no client DBCs in %s\n", dir.c_str());
    } else {
        TokenList real;
        real.loadCategories(realCats.get());
        std::vector<TokenList::Source> all;
        for (uint32_t r = 0; r < types->getRecordCount(); ++r)
            all.push_back(src(types->getUInt32(r, 0), types->getUInt32(r, 1), types->getUInt32(r, 2), "x", 1));
        real.setSources(all);
        size_t misc = 0, headers = 0;
        for (size_t i = 1; i <= real.size(); ++i)
            if (real.row(int(i))->header) { ++headers; misc += real.row(int(i))->name == "Miscellaneous"; }
        check(headers >= 4 && misc == 1, "client: the currencies fall under the client's categories");
        bool honor = false;
        for (size_t i = 1; i <= real.size(); ++i) honor |= real.row(int(i))->extraCurrencyType == 2;
        check(honor, "client: honor points item 43308 is a CurrencyTypes row");
    }
    return testdbc::finish();
}
