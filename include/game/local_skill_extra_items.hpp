#pragma once
// skill_extra_item_template (canCreateExtraItems), from generate_skill_extra_items.py.
#include <algorithm>
#include <cstdint>
#include <iterator>
namespace wowee::game {
struct LocalSkillExtraItem { uint32_t spell, specialization; float chance; uint32_t maxNum; };
inline constexpr LocalSkillExtraItem kLocalSkillExtraItems[] = {
#include "game/local_skill_extra_items_generated.inc"
};
inline const LocalSkillExtraItem* localSkillExtraItem(uint32_t spell) {
    const auto it = std::lower_bound(std::begin(kLocalSkillExtraItems), std::end(kLocalSkillExtraItems), spell,
        [](const LocalSkillExtraItem& r, uint32_t s) { return r.spell < s; });
    return it != std::end(kLocalSkillExtraItems) && it->spell == spell ? &*it : nullptr;
}
}
