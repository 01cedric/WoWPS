#pragma once
// The profession trainers of AzerothCore 4e80596 (Trainer::Trainer,
// ObjectMgr::LoadTrainers / GetTrainer): a trainer creature teaches its own
// trainer_spell rows - the recipes and the profession ranks, and (3.39) a
// class trainer its class's abilities - at their MoneyCost less the
// reputation discount, when Trainer::GetSpellState finds them Available. The
// tables come from generate_trainer_tables.py.

#include "game/local_gameplay.hpp"
#include "game/local_services.hpp"
#include "game/local_spell_ranks.hpp"
#include "game/local_trainer_tables.hpp"
#include "game/local_player_skills.hpp"

#include <algorithm>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace wowee::game {

inline constexpr uint32_t kLocalSkillRiding = 762;

/// ObjectMgr::GetTrainer: the trainer row of a creature entry, or nullptr.
inline const LocalTrainerCreatureRow* localReferenceTrainerRow(uint32_t creature) {
    const auto it = std::lower_bound(std::begin(kLocalTrainerCreatures), std::end(kLocalTrainerCreatures), creature,
        [](const LocalTrainerCreatureRow& row, uint32_t id) { return row.creature < id; });
    return it != std::end(kLocalTrainerCreatures) && it->creature == creature ? &*it : nullptr;
}
/// The Tradeskill trainer of a creature entry, or 0.
inline uint32_t localReferenceTrainer(uint32_t creature) {
    const auto* row = localReferenceTrainerRow(creature);
    return row && row->type == kLocalTrainerTypeTradeskill ? row->trainer : 0;
}
/// 3.39 the Class trainer of a creature entry that teaches `classId`
/// (Trainer::IsTrainerValidForPlayer), or 0.
inline uint32_t localReferenceClassTrainer(uint32_t creature, uint32_t classId) {
    const auto* row = localReferenceTrainerRow(creature);
    return row && row->type == kLocalTrainerTypeClass && row->requirement == classId ? row->trainer : 0;
}
/// 3.39 the rank before `id` in its spell_ranks chain (SpellMgr::GetPrevSpellInChain), or 0.
inline uint32_t localSpellRankPrevious(uint32_t id) {
    const auto* row = localSpellRankRow(id);
    if (!row || row->rank <= 1 || row == kLocalSpellRanks) return 0;
    const auto& prev = row[-1];
    return prev.first == row->first && prev.rank + 1 == row->rank ? prev.id : 0;
}
/// 4.38 the lowest trainer_spell ReqLevel at which a Class trainer of
/// `classId` teaches `spell`, or 0 when none does.
inline uint32_t localClassTrainerLevel(uint32_t spell, uint32_t classId) {
    struct Entry { uint32_t spell, classId, level; };
    static const std::vector<Entry> levels = [] {
        std::vector<std::pair<uint32_t, uint32_t>> trainerClass;
        for (const auto& row : kLocalTrainerCreatures)
            if (row.type == kLocalTrainerTypeClass && row.requirement) trainerClass.emplace_back(row.trainer, row.requirement);
        std::sort(trainerClass.begin(), trainerClass.end());
        trainerClass.erase(std::unique(trainerClass.begin(), trainerClass.end()), trainerClass.end());
        std::vector<Entry> out;
        for (const auto& offer : kLocalTrainerOffers) {
            auto it = std::lower_bound(trainerClass.begin(), trainerClass.end(), std::make_pair(offer.trainer, 0u));
            for (; it != trainerClass.end() && it->first == offer.trainer; ++it) out.push_back({offer.spell, it->second, offer.reqLevel});
        }
        std::sort(out.begin(), out.end(), [](const Entry& a, const Entry& b) {
            return a.spell != b.spell ? a.spell < b.spell : a.classId != b.classId ? a.classId < b.classId : a.level < b.level;
        });
        return out;
    }();
    const auto it = std::lower_bound(levels.begin(), levels.end(), Entry{spell, classId, 0}, [](const Entry& a, const Entry& b) {
        return a.spell != b.spell ? a.spell < b.spell : a.classId < b.classId;
    });
    return it != levels.end() && it->spell == spell && it->classId == classId ? it->level : 0;
}
/// Trainer::_spells.
inline std::span<const LocalTrainerOfferRow> localTrainerRows(uint32_t trainer) {
    const auto lo = std::lower_bound(std::begin(kLocalTrainerOffers), std::end(kLocalTrainerOffers), trainer,
        [](const LocalTrainerOfferRow& row, uint32_t id) { return row.trainer < id; });
    auto hi = lo;
    while (hi != std::end(kLocalTrainerOffers) && hi->trainer == trainer) ++hi;
    return {lo, size_t(hi - lo)};
}
inline const LocalTrainerOfferRow* localTrainerRow(uint32_t trainer, uint32_t spell) {
    for (const auto& row : localTrainerRows(trainer)) if (row.spell == spell) return &row;
    return nullptr;
}
/// The skill value of a profession (its base value), or of riding.
inline uint32_t localPlayerSkillValue(const LocalRealmPlayer& p, uint32_t skill) {
    if (skill == kLocalSkillRiding) return p.ridingSkill;
    for (const auto& s : p.professions) if (s.skillId == skill) return s.current;
    return 0;
}
inline uint32_t localPlayerSkillCap(const LocalRealmPlayer& p, uint32_t skill) {
    if (skill == kLocalSkillRiding) return p.ridingSkill;
    for (const auto& s : p.professions) if (s.skillId == skill) return s.max;
    return 0;
}
/// Player::HasSpell as the realm keeps spells: the spellbook, the recipe book,
/// and a skill rank spell (Apprentice Blacksmith, Expert Riding) while the
/// skill's cap has reached its step.
inline bool localPlayerHasSpell(const LocalRealmPlayer& p, uint32_t spell) {
    if (std::find(p.knownSpells.begin(), p.knownSpells.end(), spell) != p.knownSpells.end()) return true;
    // a spell the created weapon and armor skills teach (a rogue's Dual
    // Wield, a death knight's Parry): Trainer::GetSpellState finds it Known.
    if (localPlayerInnateSpell(p, spell)) return true;
    // the spellbook keeps a chain's top rank only; the reference keeps the
    // lower ranks (inactive), so a later rank of the chain answers for them.
    if (const auto* row = localSpellRankRow(spell))
        for (const auto known : p.knownSpells)
            if (const auto* k = localSpellRankRow(known); k && k->first == row->first && k->rank > row->rank) return true;
    if (std::binary_search(p.knownRecipes.begin(), p.knownRecipes.end(), spell)) return true;
    const auto it = std::lower_bound(std::begin(kLocalSkillRankSpells), std::end(kLocalSkillRankSpells), spell,
        [](const LocalSkillRankSpellRow& row, uint32_t id) { return row.spell < id; });
    return it != std::end(kLocalSkillRankSpells) && it->spell == spell && localPlayerSkillCap(p, it->skill) >= it->step * 75;
}
enum class LocalTrainerSpellState : uint8_t { Known = 0, Available = 1, Unavailable = 2 };
/// Trainer::GetSpellState for a recipe (`recipe` set: the client's own row,
/// whose SkillLineAbility race/class masks are IsSpellFitByClassAndRace) or a
/// skill rank (learnSkill/learnStep: known when the cap has its step; the
/// previous rank - the step below - must be known). The previous rank of a
/// recipe and spell_required are not modelled (recipes carry neither).
inline LocalTrainerSpellState localTrainerSpellState(const LocalRealmPlayer& p, const LocalTrainerOfferRow& row,
                                                     const LocalRecipe* recipe) {
    if (row.learnSkill) {
        if (localPlayerSkillCap(p, row.learnSkill) >= row.learnStep * 75) return LocalTrainerSpellState::Known;
    } else if (std::binary_search(p.knownRecipes.begin(), p.knownRecipes.end(), row.spell)) return LocalTrainerSpellState::Known;
    if (recipe && !localRecipeAllows(*recipe, p)) return LocalTrainerSpellState::Unavailable;
    if (row.reqSkillLine && localPlayerSkillValue(p, row.reqSkillLine) < row.reqSkillRank) return LocalTrainerSpellState::Unavailable;
    for (const auto ability : row.reqAbility) if (ability && !localPlayerHasSpell(p, ability)) return LocalTrainerSpellState::Unavailable;
    if (p.level < row.reqLevel) return LocalTrainerSpellState::Unavailable;
    if (row.learnSkill && row.learnStep > 1 && localPlayerSkillCap(p, row.learnSkill) < (row.learnStep - 1) * 75)
        return LocalTrainerSpellState::Unavailable;
    return LocalTrainerSpellState::Available;
}
/// 3.39 Trainer::GetSpellState for a class trainer's ability: known (or a
/// later rank known), each ReqAbility, ReqSkillRank, ReqLevel and the previous
/// rank of its chain.
inline LocalTrainerSpellState localTrainerAbilityState(const LocalRealmPlayer& p, const LocalTrainerOfferRow& row) {
    if (localPlayerHasSpell(p, row.spell)) return LocalTrainerSpellState::Known;
    if (row.reqSkillLine && localPlayerSkillValue(p, row.reqSkillLine) < row.reqSkillRank) return LocalTrainerSpellState::Unavailable;
    for (const auto ability : row.reqAbility) if (ability && !localPlayerHasSpell(p, ability)) return LocalTrainerSpellState::Unavailable;
    if (p.level < row.reqLevel) return LocalTrainerSpellState::Unavailable;
    if (const auto previous = localSpellRankPrevious(row.spell); previous && !localPlayerHasSpell(p, previous))
        return LocalTrainerSpellState::Unavailable;
    return LocalTrainerSpellState::Available;
}
/// Trainer::TeachSpell's price: int32(MoneyCost * GetReputationPriceDiscount),
/// the discount 1 - 0.05 per reputation rank above neutral, in float as the
/// reference multiplies.
inline uint32_t localTrainerMoneyCost(uint32_t moneyCost, uint8_t reputationRank) {
    const float discount = reputationRank > 3 ? 1.0f - 0.05f * float(reputationRank - 3) : 1.0f;
    return uint32_t(int32_t(float(moneyCost) * discount));
}

} // namespace wowee::game
