#pragma once
// SPELL_AURA_TRANSFORM (56) of a creature entry: AuraEffect::HandleAuraTransform
// sets the target's display to ObjectMgr::ChooseDisplayId of the creature
// template (CreatureTemplate::GetRandomValidModel); Unit::RestoreDisplayId shows
// the next transform still held, else the form's model, else the native one.
#include "game/local_gameplay.hpp"
#include "game/local_aura_identity.hpp"
#include <algorithm>
#include <cstdint>
#include <iterator>

namespace wowee::game {
struct LocalTransformModels { uint32_t entry; uint32_t display[4]; float probability[4]; };
inline constexpr LocalTransformModels kLocalTransformModels[] = {
#include "game/local_transform_models_generated.inc"
};
inline const LocalTransformModels* localTransformModels(uint32_t entry) {
    const auto* end = std::end(kLocalTransformModels);
    const auto* found = std::lower_bound(std::begin(kLocalTransformModels), end, entry,
                                         [](const LocalTransformModels& m, uint32_t e) { return m.entry < e; });
    return found != end && found->entry == entry ? found : nullptr;
}
// GetRandomValidModel: a lone model whatever its Probability, else a weighted
// pick (SelectRandomWeightedContainerElement; all weights zero: any alike).
inline uint32_t localChooseTransformDisplay(uint32_t entry, uint64_t seed) {
    const auto* m = localTransformModels(entry);
    if (!m) return 0;
    unsigned count = 0; float total = 0;
    for (unsigned i = 0; i < 4 && m->display[i]; ++i) { ++count; total += std::max(0.f, m->probability[i]); }
    if (count <= 1) return m->display[0];
    seed ^= seed >> 33; seed *= 0xff51afd7ed558ccdULL; seed ^= seed >> 33; seed *= 0xc4ceb9fe1a85ec53ULL; seed ^= seed >> 33;
    if (total <= 0) return m->display[seed % count];
    float pick = float(double(seed >> 11) / double(1ULL << 53)) * total;
    for (unsigned i = 0; i < count; ++i) { pick -= std::max(0.f, m->probability[i]); if (pick < 0) return m->display[i]; }
    return m->display[count - 1];
}
// P13 the TRANSFORMs of MiscValue 0 that AuraEffect::HandleAuraTransform resolves by spell id (SpellAuraEffects.cpp
// "special case"): Orb of Deception 16739 - the holder's own race in the other faction's look, by gender - and the
// Murloc Costume 42365 (display 21723). 0 for any other spell, or a race the table leaves unchanged.
inline constexpr uint32_t kLocalOrbOfDeception = 16739, kLocalMurlocCostume = 42365;
inline bool localCoreTransformSpell(uint32_t spell) { return spell == kLocalOrbOfDeception || spell == kLocalMurlocCostume; }
inline uint32_t localCoreTransformDisplay(uint32_t spell, uint8_t race, uint8_t gender) {
    if (spell == kLocalMurlocCostume) return 21723;
    if (spell != kLocalOrbOfDeception) return 0;
    // {race, male, female}: Blood Elf, Orc, Troll, Tauren, Undead, Draenei, Dwarf, Gnome, Human, Night Elf.
    static constexpr uint32_t table[][3] = {{10, 17829, 17830}, {2, 10139, 10140}, {8, 10135, 10134}, {6, 10136, 10147},
                                            {5, 10146, 10145}, {11, 17827, 17828}, {3, 10141, 10142}, {7, 10148, 10149},
                                            {1, 10137, 10138}, {4, 10143, 10144}};
    for (const auto& row : table) if (row[0] == race) return row[gender ? 2 : 1];
    return 0;
}
// The model is chosen once per application (a refresh keeps it: the aura is
// not reapplied) and saved with the aura.
inline void localAssignTransformDisplay(LocalStatAura& fresh, const LocalSpellDefinition& d, const LocalStatAura* previous, uint8_t gender = 0, uint8_t race = 0) {
    if (localCoreTransformSpell(d.id)) { fresh.transformDisplayId = localCoreTransformDisplay(d.id, race, gender); return; }
    // a script's SetDisplayId by the holder's gender (the Crown Parcel Service Uniform's goblin models).
    if (d.buffTransformDisplay[0]) { fresh.transformDisplayId = d.buffTransformDisplay[gender ? 1 : 0] ? d.buffTransformDisplay[gender ? 1 : 0] : d.buffTransformDisplay[0]; return; }
    if (!d.buffTransformEntry) return;
    if (previous && previous->transformDisplayId && localSameAuraApplication(*previous, fresh)) {
        fresh.transformDisplayId = previous->transformDisplayId; return;
    }
    fresh.transformDisplayId = localChooseTransformDisplay(d.buffTransformEntry, fresh.applicationGeneration ^ (uint64_t(d.id) << 32));
}
// The display a transform holds now: the latest applied one still held.
inline uint32_t localTransformDisplay(const LocalRealmPlayer& p) {
    for (auto it = p.statAuras.rbegin(); it != p.statAuras.rend(); ++it)
        if (it->remainingMs && it->transformDisplayId && it->mapId == p.mapId && it->instanceId == p.instanceId) return it->transformDisplayId;
    return 0;
}
// Unit::RecalculateObjectScale: the native scale (1 for a character) plus
// the MOD_SCALE / MOD_SCALE_2 percentages held, at least 0.1 for a character.
inline float localObjectScale(const LocalRealmPlayer& p, const LocalWorldContent& c) {
    int32_t sum = 0;
    for (const auto& a : p.statAuras) {
        if (!a.remainingMs || a.mapId != p.mapId || a.instanceId != p.instanceId) continue;
        if (const auto* d = c.spell(a.spellId); d && d->buffScalePct) sum += d->buffScalePct;
    }
    return std::max(0.1f, 1.f + float(sum) / 100.f);
}
}
