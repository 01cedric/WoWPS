#pragma once
// Item set bonuses: AddItemsSetItem / RemoveItemsSetItem count the worn items of each item_template.ItemSet (a
// broken one too) and hold every ItemSet.dbc bonus spell whose threshold the count reaches while the wearer's
// RequiredSkill reaches RequiredSkillRank. The bonus spells come flattened into the enchantment equip-spell types
// and Player::ApplySpellMod modifiers (tools/local_realm/generate_item_sets.py).
#include "game/local_gameplay.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <iterator>
#include <utility>

namespace wowee::game {

struct LocalItemSetItem { uint32_t item, set; };
struct LocalItemSet { uint32_t set, requiredSkill, requiredSkillRank; };
struct LocalItemSetEffect { uint32_t set, threshold, spell, type; int32_t amount; uint32_t arg; };
struct LocalItemSetMod { uint32_t set, threshold, spell, family, operation, percentage; int32_t amount; uint32_t mask[3]; };
inline constexpr LocalItemSetItem kLocalItemSetItems[] = {
#define LOCAL_ITEM_SET_ITEMS
#include "game/local_item_sets_generated.inc"
#undef LOCAL_ITEM_SET_ITEMS
};
inline constexpr LocalItemSet kLocalItemSets[] = {
#define LOCAL_ITEM_SETS
#include "game/local_item_sets_generated.inc"
#undef LOCAL_ITEM_SETS
};
inline constexpr LocalItemSetEffect kLocalItemSetEffects[] = {
#define LOCAL_ITEM_SET_EFFECTS
#include "game/local_item_sets_generated.inc"
#undef LOCAL_ITEM_SET_EFFECTS
};
inline constexpr LocalItemSetMod kLocalItemSetMods[] = {
#define LOCAL_ITEM_SET_MODS
#include "game/local_item_sets_generated.inc"
#undef LOCAL_ITEM_SET_MODS
};
// a bonus of one PROC_TRIGGER_SPELL aura: spell_proc's Chance (x100), ProcsPerMinute (x1000) and Cooldown.
struct LocalItemSetProc { uint32_t set, threshold, spell, chance, ppm, cooldownMs, family, mask[3]; };
inline constexpr LocalItemSetProc kLocalItemSetProcs[] = {
#define LOCAL_ITEM_SET_PROCS
#include "game/local_item_sets_generated.inc"
#undef LOCAL_ITEM_SET_PROCS
};

/// item_template.ItemSet of an item (0 none).
inline uint32_t localItemSetOf(uint32_t item) {
    const auto* end = std::end(kLocalItemSetItems);
    const auto* it = std::lower_bound(std::begin(kLocalItemSetItems), end, item, [](const LocalItemSetItem& r, uint32_t id) { return r.item < id; });
    return it != end && it->item == item ? it->set : 0;
}
/// The worn sets and their item counts (ItemSetEffect::item_count), the skill requirement met.
struct LocalWornItemSets { std::array<std::pair<uint32_t, uint32_t>, kLocalEquipmentSlotCount> sets{}; size_t count = 0; };
inline LocalWornItemSets localWornItemSets(const LocalRealmPlayer& p) {
    LocalWornItemSets out;
    for (const auto id : p.equipment) {
        const uint32_t set = id ? localItemSetOf(id) : 0;
        if (!set) continue;
        auto* found = std::find_if(out.sets.begin(), out.sets.begin() + out.count, [&](const auto& s) { return s.first == set; });
        if (found != out.sets.begin() + out.count) ++found->second;
        else if (out.count < out.sets.size()) out.sets[out.count++] = {set, 1};
    }
    // AddItemsSetItem: a set whose RequiredSkill the wearer lacks applies nothing.
    size_t kept = 0;
    for (size_t i = 0; i < out.count; ++i) {
        const auto* row = std::find_if(std::begin(kLocalItemSets), std::end(kLocalItemSets), [&](const LocalItemSet& s) { return s.set == out.sets[i].first; });
        bool ok = row != std::end(kLocalItemSets);
        if (ok && row->requiredSkill) {
            uint32_t value = 0;
            for (const auto& s : p.professions) if (s.skillId == row->requiredSkill) value = s.current;
            ok = value >= row->requiredSkillRank;
        }
        if (ok) out.sets[kept++] = out.sets[i];
    }
    out.count = kept;
    return out;
}
/// Each held bonus effect (type, amount, arg) of the worn sets.
template<class Fn>
inline void forEachLocalItemSetEffect(const LocalRealmPlayer& p, Fn&& fn) {
    if (p.dead) return;
    const auto worn = localWornItemSets(p);
    for (size_t i = 0; i < worn.count; ++i)
        for (const auto& e : kLocalItemSetEffects) if (e.set == worn.sets[i].first && e.threshold <= worn.sets[i].second) fn(e.type, e.amount, e.arg);
}
/// 4.884 each held proc bonus of the worn sets.
template<class Fn>
inline void forEachLocalItemSetProc(const LocalRealmPlayer& p, Fn&& fn) {
    if (p.dead) return;
    const auto worn = localWornItemSets(p);
    for (size_t i = 0; i < worn.count; ++i)
        for (const auto& r : kLocalItemSetProcs) if (r.set == worn.sets[i].first && r.threshold <= worn.sets[i].second) fn(r);
}
/// Each held bonus spell modifier of the worn sets on the spell family.
template<class Fn>
inline void forEachLocalItemSetMod(const LocalRealmPlayer& p, uint32_t family, Fn&& fn) {
    if (p.dead || !family) return;
    const auto worn = localWornItemSets(p);
    for (size_t i = 0; i < worn.count; ++i)
        for (const auto& m : kLocalItemSetMods) if (m.set == worn.sets[i].first && m.family == family && m.threshold <= worn.sets[i].second) fn(m);
}

} // namespace wowee::game
