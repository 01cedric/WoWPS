#pragma once
// spell_loot_template (Player::AutoStoreLoot of LootTemplates_Spell), from generate_spell_loot.py.
#include "game/local_skinning.hpp"
namespace wowee::game {
inline constexpr LocalSkinningRow kLocalSpellLootRows[] = {
#include "game/local_spell_loot_generated.inc"
};
inline std::vector<LocalGameObjectLootRow> localSpellLootRows(uint32_t loot) {
    std::vector<LocalGameObjectLootRow> rows;
    auto it = std::lower_bound(std::begin(kLocalSpellLootRows), std::end(kLocalSpellLootRows), loot,
        [](const LocalSkinningRow& r, uint32_t l) { return r.loot < l; });
    for (; it != std::end(kLocalSpellLootRows) && it->loot == loot; ++it) {
        LocalGameObjectLootRow row; row.itemId = it->item; row.chance = it->chance; row.group = it->group;
        row.minCount = it->minCount; row.maxCount = it->maxCount; row.questRequired = it->quest != 0; row.reference = it->reference;
        rows.push_back(row);
    }
    return rows;
}
inline void localSpellLootReferences(const std::vector<LocalGameObjectLootRow>& rows, LocalLootReferences& refs, unsigned depth = 0) {
    if (depth >= 8) return;
    for (const auto& row : rows) if (row.reference && !refs.count(row.reference)) {
        refs[row.reference] = localSpellLootRows(row.reference | 0x80000000u);
        localSpellLootReferences(refs[row.reference], refs, depth + 1);
    }
}
}
