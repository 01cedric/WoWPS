#pragma once
// Disenchanting, prospecting and milling (Spell::EffectDisEnchant, EffectProspecting, EffectMilling): the item
// columns Spell::CheckCast reads and the loot templates Loot::FillLoot processes, from
// tools/local_realm/generate_salvage_loot.py.
#include <algorithm>
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

namespace wowee::game {

struct LocalSalvageItem { uint32_t item, disenchantId, disenchantSkill, kind, requiredSkillRank; };
struct LocalSalvageLoot { uint8_t table; uint32_t entry, item; int32_t reference; float chance; uint32_t lootMode, group, min, max; };
inline constexpr LocalSalvageItem kLocalSalvageItems[] = {
#include "game/local_salvage_items_generated.inc"
};
inline constexpr LocalSalvageLoot kLocalSalvageLoot[] = {
#include "game/local_salvage_loot_generated.inc"
};
inline constexpr uint8_t kLocalSalvageDisenchant = 0, kLocalSalvageProspecting = 1, kLocalSalvageMilling = 2, kLocalSalvageReference = 3, kLocalSalvageFishing = 4,
                          kLocalSalvageFishingHole = 5, // 4.875
                          kLocalSalvageSummonedChest = 6; // 4.1111
// a summoned chest's QuestRequired row (LootItem::needs_quest): shown only to a character the item's quest wants.
inline constexpr uint32_t kLocalLootQuestRequired = 0x40000000;
// LOOT_MODE_DEFAULT and LOOT_MODE_JUNK_FISH (LOOT_FISHING_JUNK: a catch the skill missed).
inline constexpr uint32_t kLocalLootModeDefault = 1, kLocalLootModeJunkFish = 0x8000;
struct LocalFishingSkill { uint32_t area; int32_t skill; };
inline constexpr LocalFishingSkill kLocalFishingSkills[] = {
#include "game/local_fishing_skill_generated.inc"
};
/// 4.869 ObjectMgr::GetFishingBaseSkillLevel: the area's skill_fishing_base_level row (0 none).
inline int32_t localFishingBaseSkill(uint32_t area) {
    const auto* end = std::end(kLocalFishingSkills);
    const auto* it = std::lower_bound(std::begin(kLocalFishingSkills), end, area, [](const LocalFishingSkill& r, uint32_t id) { return r.area < id; });
    return it != end && it->area == area ? it->skill : 0;
}
inline constexpr uint32_t kLocalFishingBobberEntry = 35591, kLocalFishingBobberDisplay = 668, kLocalObjectTypeFishingNode = 17;
inline constexpr uint32_t kLocalFishingBobberReadyMs = 5000; // FISHING_BOBBER_READY_TIME
inline constexpr uint16_t kLocalSkillFishing = 356;
inline bool localFishingSpell(uint32_t spell) {
    switch (spell) { case 7620: case 7731: case 7732: case 18248: case 33095: case 51294: case 62734: case 63275: return true; default: return false; }
}
inline constexpr uint32_t kLocalDisenchantSpell = 13262, kLocalProspectingSpell = 31252, kLocalMillingSpell = 51005;
inline constexpr uint16_t kLocalSkillEnchanting = 333, kLocalSkillJewelcrafting = 755, kLocalSkillInscription = 773;

inline const LocalSalvageItem* localSalvageItem(uint32_t item) {
    const auto* end = std::end(kLocalSalvageItems);
    const auto* it = std::lower_bound(std::begin(kLocalSalvageItems), end, item, [](const LocalSalvageItem& r, uint32_t id) { return r.item < id; });
    return it != end && it->item == item ? it : nullptr;
}
inline bool localSalvageHasLoot(uint8_t table, uint32_t entry) {
    return std::any_of(std::begin(kLocalSalvageLoot), std::end(kLocalSalvageLoot), [&](const LocalSalvageLoot& r) { return r.table == table && r.entry == entry; });
}

/// LootTemplate::Process (LOOT_MODE_DEFAULT, rate 1): with a group id only that group's roll; else every ungrouped row
/// and every reference row (LootStoreItem::Roll: chance >= 100 or roll_chance_f; a reference processes its template's
/// `group` MaxCount times), then each group (LootGroup::Roll: the explicitly chanced rows in order against one
/// rand_chance, else one of the equal-chanced rows at random). `chanceRoll()` is rand_chance [0, 100), `pick(n)` irand(0,
/// n - 1), `count(min, max)` urand.
template<class ChanceRoll, class Pick, class Count>
inline void localSalvageProcess(uint8_t table, uint32_t entry, uint32_t groupId, ChanceRoll&& chanceRoll, Pick&& pick, Count&& count,
                                std::vector<std::pair<uint32_t, uint32_t>>& out, unsigned depth = 0, uint32_t lootMode = kLocalLootModeDefault,
                                const std::function<bool(uint32_t)>* questOk = nullptr) {
    if (depth > 8) return;
    std::vector<const LocalSalvageLoot*> rows;
    for (const auto& r : kLocalSalvageLoot) if (r.table == table && r.entry == entry && (r.lootMode & lootMode)) rows.push_back(&r);
    const auto add = [&](const LocalSalvageLoot& r) {
        if ((r.lootMode & kLocalLootQuestRequired) && !(questOk && (*questOk)(r.item))) return; // 4.1111
        out.emplace_back(r.item, count(std::max(1u, r.min), std::max(r.min, r.max)));
    };
    const auto rollGroup = [&](uint32_t group) {
        std::vector<const LocalSalvageLoot*> explicitly, equally;
        for (const auto* r : rows) if (r->group == group && r->reference == 0) (r->chance > 0.f ? explicitly : equally).push_back(r);
        if (!explicitly.empty()) {
            float roll = chanceRoll();
            for (const auto* r : explicitly) {
                if (r->chance >= 100.f) { add(*r); return; }
                roll -= r->chance;
                if (roll < 0.f) { add(*r); return; }
            }
        }
        if (!equally.empty()) add(*equally[pick(uint32_t(equally.size()))]);
    };
    if (groupId) { rollGroup(groupId); return; }
    for (const auto* r : rows) {
        if (r->group && r->reference == 0) continue;
        if (!(r->chance >= 100.f || r->chance > chanceRoll())) continue;
        if (r->reference > 0) {
            for (uint32_t loop = 0; loop < r->max; ++loop)
                localSalvageProcess(kLocalSalvageReference, uint32_t(r->reference), r->group, chanceRoll, pick, count, out, depth + 1, lootMode, questOk);
        } else if (r->reference == 0) add(*r);
    }
    std::vector<uint32_t> groups;
    for (const auto* r : rows) if (r->group && r->reference == 0 && std::find(groups.begin(), groups.end(), r->group) == groups.end()) groups.push_back(r->group);
    std::sort(groups.begin(), groups.end());
    for (const auto group : groups) rollGroup(group);
}

} // namespace wowee::game
