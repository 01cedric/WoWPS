#pragma once
// the spell_area rows no other realm table carries (tools/local_realm/generate_area_auras.py): the auras
// Player::UpdateZoneDependentAuras / UpdateAreaDependentAuras cast (autocast) and SpellInfo::CheckLocation removes.
#include <cstdint>

namespace wowee::game {
struct LocalAreaAura { uint32_t spell, area, questStart, questStartStatus, questEnd, questEndStatus; int32_t auraSpell;
                       uint32_t raceMask, gender; bool autocast; };
inline constexpr LocalAreaAura kLocalAreaAuras[] = {
#include "game/local_area_auras_generated.inc"
    {0u, 0u, 0u, 0u, 0u, 0u, 0, 0u, 2u, false}};
// the rows' spells whose only effect is SPELL_EFFECT_QUEST_COMPLETE at the caster (Spell::EffectQuestComplete:
// Player::AreaExploredOrEventHappens of the quest) - {spell, quest}.
struct LocalAreaQuestComplete { uint32_t spell, quest; };
inline constexpr LocalAreaQuestComplete kLocalAreaQuestCompletes[] = {
#include "game/local_area_quest_completes_generated.inc"
    {0u, 0u}};
// Restricted Flight Area (No fly Zone - Dalaran): SpellArea's extra condition and its expire cast of 58601.
inline constexpr uint32_t kLocalRestrictedFlightArea = 58600;
}
