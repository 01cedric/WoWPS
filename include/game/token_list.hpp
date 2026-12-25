#pragma once

// The currency tab (Blizzard_TokenUI): GetCurrencyListSize / GetCurrencyListInfo /
// ExpandCurrencyList / SetCurrencyUnused / SetCurrencyBackpack / GetBackpackCurrencyInfo.
//
// The rows are the currencies the player holds, grouped under their CurrencyCategory header
// (CurrencyTypes: 0 ID, 1 ItemID, 2 CategoryID, 3 BitIndex; CurrencyCategory: 0 ID, 1 Flags,
// 2 Name). In AzerothCore a currency is an item in the currency-token bag (Player::
// ModifyCurrency... sets PLAYER_FIELD_KNOWN_CURRENCIES bit BitIndex-1 when one arrives);
// honor and arena points are player fields, shown as the PvP rows with extraCurrencyType
// 2 (honor) and 1 (arena) - the client's convention. Collapsing a header, moving a currency
// to "Unused" and watching up to three on the backpack are the client's own display choices;
// AzerothCore has no opcode for them, so they live here for the session.

#include <cstdint>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace wowee {
namespace pipeline { class DBCFile; }
namespace game {

class TokenList {
public:
    static constexpr uint32_t kArenaPointsItem = 43307;
    static constexpr uint32_t kHonorPointsItem = 43308;
    static constexpr uint32_t kUnusedCategory = 3;   // CurrencyCategory "Unused" (Flags 3)
    static constexpr size_t kMaxWatched = 3;         // MAX_WATCHED_TOKENS

    struct Source {
        uint32_t currencyId = 0, itemId = 0, categoryId = 0;
        std::string name, icon;
        uint32_t count = 0;
    };
    struct Row {
        std::string name, icon;
        bool header = false, expanded = true, unused = false, watched = false;
        uint32_t count = 0, extraCurrencyType = 0, itemId = 0, categoryId = 0, currencyId = 0;
    };

    void loadCategories(const pipeline::DBCFile* currencyCategory);
    void addCategory(uint32_t id, std::string name, uint32_t flags = 0);

    /// The held currencies (count > 0); rebuilds the rows.
    void setSources(std::vector<Source> sources);

    [[nodiscard]] size_t size() const { return rows_.size(); }
    /// 1-based; nullptr out of range.
    [[nodiscard]] const Row* row(int index) const;

    /// ExpandCurrencyList(index, expand): a header's currencies shown or hidden.
    void expand(int index, bool expand);
    /// SetCurrencyUnused(index, unused): the currency moves under / out of "Unused".
    void setUnused(int index, bool unused);
    /// SetCurrencyBackpack(index, watch): false when three are watched already.
    bool setBackpack(int index, bool watch);
    /// GetBackpackCurrencyInfo(index): the watched currencies in the order they were picked.
    [[nodiscard]] const Row* backpack(int index) const;

private:
    void rebuild();
    struct Category { std::string name; uint32_t flags = 0; };
    std::unordered_map<uint32_t, Category> categories_;
    std::vector<Source> sources_;
    std::vector<Row> rows_;
    std::vector<Row> watchedRows_;
    std::set<uint32_t> collapsed_;      // category ids
    std::set<uint32_t> unused_;         // currency ids
    std::vector<uint32_t> watched_;     // currency ids, pick order
};

} // namespace game
} // namespace wowee
