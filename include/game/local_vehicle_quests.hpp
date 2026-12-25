#pragma once
// the vehicle quest pieces tools/local_realm/patch_vehicle_catalog.py derives from the reference data:
// the delivery abilities (a KILL_CREDIT for the vehicle's master where the spell's focus, area group and nearby
// entry allow) and the items whose use boards a vehicle (an item's CONTROL_VEHICLE ride spell).
#include <cstdint>
#include <iterator>

namespace wowee::game {

struct LocalVehicleDeliveryPlace { uint32_t mapId; float x, y, z, radius; };
struct LocalVehicleDelivery {
    uint32_t spell, credit, hitEntry;   // hitEntry: the creature the spell's DUMMY at TARGET_UNIT_NEARBY_ENTRY needs (0: none)
    float range;
    uint32_t areaGroup, flags, places;  // flags 1: the rider leaves the vehicle, 2: the hull despawns
    LocalVehicleDeliveryPlace at[4];    // RequiresSpellFocus: the focus objects' spawns (places of them)
};
inline constexpr uint32_t kLocalVehicleDeliveryEject = 1u, kLocalVehicleDeliveryDespawn = 2u;
// spell_gen_eject_passenger: the spell -> the caster's vehicle seat it empties (EFFECT_0 CalcValue - 1); the
// generator's EJECT_SEAT_SPELLS (generate_npc_spell_profiles.py) is the same table.
struct LocalEjectSeatSpell { uint32_t spell; uint8_t seat; };
inline constexpr LocalEjectSeatSpell kLocalEjectSeatSpells[] = {
    {49259u, 0}, {49261u, 1}, {62539u, 1}, {64614u, 3}, {64629u, 0}, {64630u, 1}, {64631u, 2}, {64632u, 3}, {64633u, 4},
    {64634u, 5}, {64635u, 6}, {64636u, 7}, {67393u, 1}};
inline constexpr int localEjectSeatSpell(uint32_t spell) {
    for (const auto& e : kLocalEjectSeatSpells) if (e.spell == spell) return e.seat;
    return -1;
}
// spell_q12726_song_of_wind_and_water (HandleHealPct, EFFECT_2 of Drain Storm / Monsoon Revenant 52862 / 52864):
// the hit hull toggles its display between the water and wind forms and takes the other form's template spells
// (cr->m_spells, Player::VehicleSpellInitialize) - here the hull's vehicleBarEntry between {a, b}.
struct LocalVehicleBarSwap { uint32_t spell, a, b; };
inline constexpr LocalVehicleBarSwap kLocalVehicleBarSwaps[] = {{52862u, 28999u, 28985u}, {52864u, 28999u, 28985u}};
inline constexpr const LocalVehicleBarSwap* localVehicleBarSwap(uint32_t spell) {
    for (const auto& e : kLocalVehicleBarSwaps) if (e.spell == spell) return &e;
    return nullptr;
}
inline constexpr LocalVehicleDelivery kLocalVehicleDeliveries[] = {
#include "game/local_vehicle_deliveries_generated.inc"
    {0xffffffffu, 0u, 0u, 0.f, 0u, 0u, 0u, {}}
};
inline const LocalVehicleDelivery* localVehicleDelivery(uint32_t spell) {
    for (const auto& d : kLocalVehicleDeliveries) if (d.spell == spell && spell != 0xffffffffu) return &d;
    return nullptr;
}

// a vehicle quest ability whose periodic trigger the creature hears (patch_vehicle_catalog.py's heard abilities):
// the ability spell -> the triggered spell the creature's SmartAI SPELLHIT row names (49367 -> 49370, 58658 -> 58662).
// and the aura's first tick (AuraEffect::CalculatePeriodic: one EffectAmplitude after the application, 3 s / 7.5 s).
struct LocalVehicleHeardSpell { uint32_t spell, heard, firstTickMs; };
inline constexpr LocalVehicleHeardSpell kLocalVehicleHeardSpells[] = {
#include "game/local_vehicle_heard_spells_generated.inc"
    {0xffffffffu, 0u, 0u}
};
inline constexpr const LocalVehicleHeardSpell* localVehicleHeard(uint32_t spell) {
    for (const auto& e : kLocalVehicleHeardSpells) if (e.spell == spell && spell != 0xffffffffu) return &e;
    return nullptr;
}
inline constexpr uint32_t localVehicleHeardSpell(uint32_t spell) {
    const auto* e = localVehicleHeard(spell);
    return e ? e->heard : spell;
}

// a heal on the hull and its driver (scripted vehicle ability 15): Spell::EffectHeal of one HEAL at TARGET_UNIT_CASTER
// and TARGET_UNIT_MASTER, BasePoints + 1 .. BasePoints + DieSides - the Kor'kron War Rider's 47454 (5687, 1625).
struct LocalVehicleHeal { uint32_t spell, low, high; };
inline constexpr LocalVehicleHeal kLocalVehicleHeals[] = {{47454u, 5688u, 7312u}};
inline constexpr const LocalVehicleHeal* localVehicleHeal(uint32_t spell) {
    for (const auto& e : kLocalVehicleHeals) if (e.spell == spell) return &e;
    return nullptr;
}

struct LocalVehicleItemRide { uint32_t item, spell, ride; float range; uint32_t entries[3]; };
inline constexpr LocalVehicleItemRide kLocalVehicleItemRides[] = {
#include "game/local_vehicle_item_rides_generated.inc"
    {0xffffffffu, 0u, 0u, 0.f, {0u, 0u, 0u}}
};
inline const LocalVehicleItemRide* localVehicleItemRide(uint32_t item) {
    for (const auto& r : kLocalVehicleItemRides) if (r.item == item && item != 0xffffffffu) return &r;
    return nullptr;
}

} // namespace wowee::game
