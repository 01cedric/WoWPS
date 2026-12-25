#pragma once
// the creatures' addon invisibility and the spell_area invisibility detections
// (tools/local_realm/generate_creature_invisibility.py).
#include <cstdint>
#include <iterator>

namespace wowee::game {
/// Creature::LoadCreaturesAddon's MOD_INVISIBILITY aura: creature_addon by spawn guid (byGuid 1; a row
/// without one masks the template's: spell 0), else creature_template_addon by entry.
struct LocalAddonInvisibility { uint32_t key, byGuid, spell, type, amount; };
inline constexpr LocalAddonInvisibility kLocalAddonInvisibility[] = {
#define LOCAL_ADDON_INVISIBILITY_ROWS
#include "game/local_creature_invisibility_generated.inc"
#undef LOCAL_ADDON_INVISIBILITY_ROWS
    {0u, 2u, 0u, 0u, 0u}};
inline const LocalAddonInvisibility* localAddonInvisibility(uint32_t spawnGuid, uint32_t entry) {
    if (spawnGuid && !(spawnGuid & 0x40000000u))  // a summon's serial is no spawn guid
        for (const auto& r : kLocalAddonInvisibility) if (r.byGuid == 1 && r.key == spawnGuid) return r.spell ? &r : nullptr;
    for (const auto& r : kLocalAddonInvisibility) if (r.byGuid == 0 && r.key == entry) return &r;
    return nullptr;
}
/// 4.1324 Creature::LoadCreaturesAddon's other auras (AddAura on itself), as SMART_ACTION_ADD_AURA admits them:
/// a spawn's row (byGuid 1, maybe without spells) replaces its template's (byGuid 0).
struct LocalCreatureAddonAuras { uint32_t key, byGuid; uint32_t spells[4]; };
inline constexpr LocalCreatureAddonAuras kLocalCreatureAddonAuras[] = {
#include "game/local_creature_addon_auras_generated.inc"
    {0u, 2u, {0u, 0u, 0u, 0u}}};
inline const LocalCreatureAddonAuras* localCreatureAddonAuras(uint32_t spawnGuid, uint32_t entry) {
    if (spawnGuid && !(spawnGuid & 0x40000000u))
        for (const auto& r : kLocalCreatureAddonAuras) if (r.byGuid == 1 && r.key == spawnGuid) return &r;
    for (const auto& r : kLocalCreatureAddonAuras) if (r.byGuid == 0 && r.key == entry) return &r;
    return nullptr;
}
/// A spell_area row of a spell whose effects are MOD_INVISIBILITY_DETECT at the caster alone.
struct LocalAreaInvisDetect { uint32_t spell, area, questStart, questStartStatus, questEnd, questEndStatus; int32_t auraSpell;
                              uint32_t raceMask, gender; bool autocast; uint32_t type, amount; };
inline constexpr LocalAreaInvisDetect kLocalAreaInvisDetects[] = {
#define LOCAL_AREA_INVIS_DETECT_ROWS
#include "game/local_creature_invisibility_generated.inc"
#undef LOCAL_AREA_INVIS_DETECT_ROWS
    {0u, 0u, 0u, 0u, 0u, 0u, 0, 0u, 2u, false, 0u, 0u}};
}
