#pragma once
// SpellMgr::GetSpellForDifficultyFromSpell: a spell's SpellDifficulty.dbc variants by spawn mode, from
// generate_spell_difficulty.py.
#include <algorithm>
#include <cstdint>
#include <iterator>
namespace wowee::game {
struct LocalSpellDifficulty { uint32_t spell, variants[4]; };
inline constexpr LocalSpellDifficulty kLocalSpellDifficulties[] = {
#include "game/local_spell_difficulty_generated.inc"
};
inline const LocalSpellDifficulty* localSpellDifficulty(uint32_t spell) {
    const auto it=std::lower_bound(std::begin(kLocalSpellDifficulties),std::end(kLocalSpellDifficulties),spell,
        [](const LocalSpellDifficulty& r,uint32_t s){return r.spell<s;});
    return it!=std::end(kLocalSpellDifficulties)&&it->spell==spell?&*it:nullptr;
}
/// The spell a caster in an instance of spawn mode `mode` casts: the mode's variant, a raid heroic's normal size's
/// when it has none (mode - 2), else the spell itself.
inline uint32_t localSpellForDifficulty(uint32_t spell,uint8_t mode) {
    const auto* row=mode&&mode<4?localSpellDifficulty(spell):nullptr;
    if(!row)return spell;
    uint32_t id=row->variants[mode];
    if(!id&&mode>1)id=row->variants[mode-2];
    return id?id:spell;
}
}
