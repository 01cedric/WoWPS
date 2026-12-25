#pragma once
// AC4e80596 Player::LearnPetTalent / Pet::InitTalentForLevel /
// Pet::GetMaxTalentPointsForLevel: hunter pet talents are pet spells of
// PETSPELL_TALENT type, bought with points from the pet's level plus the
// owner's SPELL_AURA_MOD_PET_TALENT_POINTS (Beast Mastery).
#include "game/local_pet_spell_book.hpp"
#include <algorithm>
#include <cstdint>
#include <iterator>
#include <vector>
namespace wowee::game {
struct LocalPetTalent {
    uint32_t talent;
    uint8_t tree;   // CreatureFamily.petTalentType: 0 Ferocity, 1 Tenacity, 2 Cunning
    uint8_t tier, column;
    uint32_t ranks[5];
    uint8_t rankCount;
    uint32_t prereqTalent;
    uint8_t prereqRank; // DependsOnRank, 0-based
};
inline constexpr LocalPetTalent kLocalPetTalents[] = {
#include "game/local_pet_talents_generated.inc"
};
inline constexpr uint32_t kLocalPetTalentTrees = 3;
inline constexpr uint32_t kLocalMaxPetTalentRank = 3; // MAX_PET_TALENT_RANK: points per tier
inline constexpr uint32_t kLocalBeastMasteryTalent = 2139; // 53270: SPELL_AURA_MOD_PET_TALENT_POINTS +4
inline constexpr uint32_t kLocalBeastMasteryPetPoints = 4;
inline constexpr uint8_t kLocalNoPetTalentTree = 3;
inline constexpr size_t kLocalMaxPetTalentSpells = 32;
// LAN241 bounds of the pet spellbook and pet cooldown projections.
inline constexpr size_t kLocalMaxPetBookSpells = 32, kLocalMaxPetCooldowns = 16;

inline const LocalPetTalent* localPetTalent(uint32_t id) {
    for (const auto& row : kLocalPetTalents) if (row.talent == id) return &row;
    return nullptr;
}
/// The talent of a tree that a rank spell belongs to, and its 1-based rank.
/// Ferocity, Tenacity and Cunning share some rank spells, so the tree decides.
inline const LocalPetTalent* localPetTalentBySpell(uint32_t spell, uint8_t tree, uint8_t* rank = nullptr) {
    for (const auto& row : kLocalPetTalents) {
        if (row.tree != tree) continue;
        for (uint8_t i = 0; i < row.rankCount; ++i)
            if (row.ranks[i] == spell) { if (rank) *rank = uint8_t(i + 1); return &row; }
    }
    return nullptr;
}
/// Any tree's rank spell: what Pet::addSpell types PETSPELL_TALENT.
inline bool localPetTalentSpell(uint32_t spell) {
    for (uint8_t t = 0; t < kLocalPetTalentTrees; ++t) if (localPetTalentBySpell(spell, t)) return true;
    return false;
}
/// Pet::GetMaxTalentPointsForLevel without the owner's aura.
inline uint32_t localPetTalentPointsForLevel(uint32_t level) { return level >= 20 ? (level - 16) / 4 : 0; }
/// The rank held of a talent by a set of known spells (0 when none).
template<class HasSpell>
inline uint8_t localPetTalentRank(const LocalPetTalent& row, HasSpell&& has) {
    for (int i = int(row.rankCount) - 1; i >= 0; --i) if (has(row.ranks[i])) return uint8_t(i + 1);
    return 0;
}
/// Points spent in a tree (each rank one point), and in its tiers above `tier`.
template<class HasSpell>
inline uint32_t localPetTalentPointsSpent(uint8_t tree, HasSpell&& has, int belowTier = 99) {
    uint32_t spent = 0;
    for (const auto& row : kLocalPetTalents)
        if (row.tree == tree && row.tier < belowTier) spent += localPetTalentRank(row, has);
    return spent;
}
/// 4.383 a passive rank spell's APPLY_AURA effect.
struct LocalPetTalentEffect { uint32_t spell, aura; int32_t misc, amount; };
inline constexpr LocalPetTalentEffect kLocalPetTalentEffects[] = {
#include "game/local_pet_talent_effects_generated.inc"
};
/// The passive talent auras a hunter pet holds, summed the way their
/// AuraEffect handlers stack (additive percentages per modifier).
struct LocalPetTalentMods {
    int32_t staminaPct = 0;      // 137 MOD_TOTAL_STAT_PERCENTAGE, misc STAT_STAMINA
    int32_t armorPct = 0;        // 101 MOD_RESISTANCE_PCT, misc SPELL_SCHOOL_MASK_NORMAL
    int32_t dodgePct = 0;        // 49 MOD_DODGE_PERCENT
    int32_t damageDonePct = 0;   // 79 MOD_DAMAGE_PERCENT_DONE, all schools
    int32_t critPct = 0;         // 52 MOD_WEAPON_CRIT_PERCENT
    int32_t damageTakenPct = 0;  // 87 MOD_DAMAGE_PERCENT_TAKEN
    int32_t healingTakenPct = 0; // 118 MOD_HEALING_PCT
    int32_t attackSpeedPct = 0;  // 9 MOD_ATTACKSPEED
    int32_t speedPct = 0;        // 31 MOD_INCREASE_SPEED
    int32_t meleeCritTakenPct = 0; // 187 MOD_ATTACKER_MELEE_CRIT_CHANCE, 197 MOD_ATTACKER_SPELL_AND_WEAPON_CRIT_CHANCE
};
template<class Book>
inline LocalPetTalentMods localPetTalentMods(const Book& book) {
    LocalPetTalentMods m;
    for (const auto& [id, known] : book.spells) {
        if (known.type != LocalPetSpellType::Talent || known.state == LocalPetSpellState::Removed) continue;
        for (const auto& e : kLocalPetTalentEffects) {
            if (e.spell != id) continue;
            switch (e.aura) {
                case 137: if (e.misc == 2) m.staminaPct += e.amount; break;
                case 101: if (e.misc & 1) m.armorPct += e.amount; break;
                case 49: m.dodgePct += e.amount; break;
                case 79: if ((e.misc & 127) == 127) m.damageDonePct += e.amount; break;
                case 52: m.critPct += e.amount; break;
                case 87: if ((e.misc & 127) >= 124) m.damageTakenPct += e.amount; break;
                case 118: m.healingTakenPct += e.amount; break;
                case 9: m.attackSpeedPct += e.amount; break;
                case 31: m.speedPct += e.amount; break;
                case 187: m.meleeCritTakenPct += e.amount; break;
                case 197: m.meleeCritTakenPct += e.amount; break; // 4.890 Cornered: MOD_ATTACKER_SPELL_AND_WEAPON_CRIT_CHANCE (the pet takes only melee)
                default: break;
            }
        }
    }
    return m;
}
inline uint32_t localPetTalentScaled(uint32_t value, int32_t pct) {
    return uint32_t(std::clamp<int64_t>(int64_t(value) * (100 + pct) / 100, 0, 1000000));
}
/// The client's talent index ordering: a tree's talents by tier, then column.
inline std::vector<const LocalPetTalent*> localPetTalentsOfTree(uint8_t tree) {
    std::vector<const LocalPetTalent*> out;
    for (const auto& row : kLocalPetTalents) if (row.tree == tree) out.push_back(&row);
    for (size_t i = 1; i < out.size(); ++i)
        for (size_t j = i; j > 0 && (out[j]->tier < out[j-1]->tier ||
             (out[j]->tier == out[j-1]->tier && out[j]->column < out[j-1]->column)); --j)
            std::swap(out[j], out[j-1]);
    return out;
}
}
