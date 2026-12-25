#pragma once
// a shaman's weapon imbue (SPELL_EFFECT_ENCHANT_ITEM_TEMPORARY of
// SPELLFAMILY_SHAMAN, Spell::EffectEnchantItemTmp): the enchantment the item
// carries for 30 minutes and the passive aura its ITEM_ENCHANTMENT_TYPE_EQUIP_SPELL
// gives the wearer. The client's SpellItemEnchantment rows are generated below.
#include "game/local_gameplay.hpp"
#include "game/local_equipment.hpp"
#include <algorithm>
#include <utility>
#include <cstdint>
#include <iterator>

namespace wowee::game {

struct LocalWeaponImbueEnchant { uint32_t id, charges; uint32_t type[3], amount[3], spell[3]; };
inline constexpr LocalWeaponImbueEnchant kLocalWeaponImbueEnchants[] = {
#include "game/local_weapon_imbue_generated.inc"
};
inline const LocalWeaponImbueEnchant* localWeaponImbueEnchant(uint32_t id) {
    const auto* end = std::end(kLocalWeaponImbueEnchants);
    const auto* found = std::lower_bound(std::begin(kLocalWeaponImbueEnchants), end, id,
        [](const LocalWeaponImbueEnchant& e, uint32_t key) { return e.id < key; });
    return found != end && found->id == id ? found : nullptr;
}
// spell_enchant_proc_data of the imbue enchantments (the combat spell's chance).
struct LocalWeaponImbueProc { uint32_t id, customChance; float ppm; };
inline constexpr LocalWeaponImbueProc kLocalWeaponImbueProcs[] = {
#include "game/local_weapon_imbue_proc_generated.inc"
};
inline const LocalWeaponImbueProc* localWeaponImbueProc(uint32_t id) {
    for (const auto& e : kLocalWeaponImbueProcs) if (e.id == id) return &e;
    return nullptr;
}
// SpellEffects.cpp:3080-3086: a shaman weapon enchant lasts 30 minutes.
inline constexpr uint32_t kLocalShamanImbueDurationMs = 1800000;
// spell_sha_flametongue_weapon's SPELL_SHAMAN_FLAMETONGUE_ATTACK.
inline constexpr uint32_t kLocalFlametongueAttackSpell = 10444;

// Spell::EffectEnchantItemTmp's Rockbiter switch (shaman flags[0] 0x400000):
// the child by the damage value its effect computes (without Elemental Weapons).
inline constexpr std::pair<int32_t, uint32_t> kLocalRockbiterChildren[] = {
    {2, 36744u}, {4, 36753u}, {5, 36751u}, {6, 36754u}, {7, 36755u}, {9, 36761u}, {10, 36758u}, {11, 36760u}};
// spell_sha_windfury_weapon's SPELL_SHAMAN_WINDFURY_WEAPON_R1 / ATTACK_MH and
// spell_proc 33757's Cooldown.
inline constexpr uint32_t kLocalWindfuryWeaponR1 = 8232, kLocalWindfuryAttackMainHand = 25504, kLocalWindfuryProcCooldownMs = 3000;
/// The inventory stack the main hand wears (equipped items keep their copy in
/// the inventory; the first stack of the worn item id is the worn one).
inline LocalItemStack* localMainHandStack(LocalRealmPlayer& p) {
    const auto id = p.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)];
    if (!id) return nullptr;
    for (auto& s : p.inventory) if (s.itemId == id && s.count) return &s;
    return nullptr;
}
inline const LocalItemStack* localMainHandStack(const LocalRealmPlayer& p) {
    return localMainHandStack(const_cast<LocalRealmPlayer&>(p));
}
/// 4.72 the stack the off hand wears: the off hand's item id, past the main
/// hand's stack when both hands wear the same item.
inline LocalItemStack* localOffHandStack(LocalRealmPlayer& p) {
    const auto id = p.equipment[localEquipmentIndex(LocalEquipmentSlot::OffHand)];
    if (!id) return nullptr;
    const auto* main = p.equipment[localEquipmentIndex(LocalEquipmentSlot::MainHand)] == id ? localMainHandStack(p) : nullptr;
    for (auto& s : p.inventory) if (s.itemId == id && s.count && &s != main) return &s;
    return nullptr;
}
inline LocalItemStack* localWeaponHandStack(LocalRealmPlayer& p, bool offHand) {
    return offHand ? localOffHandStack(p) : localMainHandStack(p);
}

// a rogue poison (SPELLFAMILY_ROGUE ENCHANT_ITEM_TEMPORARY): its enchantment's
// COMBAT_SPELL (Player::CastItemCombatSpell) - the spell, the enchantment's
// amount as its chance, spell_enchant_proc_data's customChance / PPMChance.
struct LocalRoguePoisonEnchant { uint32_t id, spell, amount, customChance; float ppm; };
inline constexpr LocalRoguePoisonEnchant kLocalRoguePoisonEnchants[] = {
#include "game/local_rogue_poison_generated.inc"
};
// the weapon oils' COMBAT_SPELL enchantments (Shadow Oil 25 -> Shadow
// Bolt 705, Frost Oil 26 -> Frostbolt 205; SpellItemEnchantment.dbc build
// 12340, no spell_enchant_proc_data row: the amount is the chance) and the
// oil spells Spell::EffectEnchantItemTmp gives 30 minutes (3594, 3595).
inline constexpr LocalRoguePoisonEnchant kLocalWeaponOilEnchants[] = {{25u, 705u, 15u, 0u, 0.0f}, {26u, 205u, 10u, 0u, 0.0f}};
inline constexpr std::pair<uint32_t, uint32_t> kLocalWeaponOilSpells[] = {{3594u, 25u}, {3595u, 26u}};
inline constexpr uint32_t kLocalWeaponOilDurationMs = 1800000;
inline bool localWeaponOilEnchant(uint32_t id) {
    return std::any_of(std::begin(kLocalWeaponOilEnchants), std::end(kLocalWeaponOilEnchants), [&](const auto& e) { return e.id == id; });
}
inline bool localWeaponOilSpell(uint32_t spell) {
    return std::any_of(std::begin(kLocalWeaponOilSpells), std::end(kLocalWeaponOilSpells), [&](const auto& s) { return s.first == spell; });
}
inline const LocalRoguePoisonEnchant* localRoguePoisonEnchant(uint32_t id) {
    for (const auto& e : kLocalWeaponOilEnchants) if (e.id == id) return &e;
    const auto* end = std::end(kLocalRoguePoisonEnchants);
    const auto* found = std::lower_bound(std::begin(kLocalRoguePoisonEnchants), end, id,
        [](const LocalRoguePoisonEnchant& e, uint32_t key) { return e.id < key; });
    return found != end && found->id == id ? found : nullptr;
}
// Spell::EffectEnchantItemTmp: every enchantment but the listed exceptions
// lasts an hour (the rogue poisons among them).
inline constexpr uint32_t kLocalRoguePoisonDurationMs = 3600000;
// LocalSpellDefinition::weaponImbueKind of a rogue poison's item spell.
inline constexpr uint8_t kLocalRoguePoisonImbueKind = 6;
// Spell::CheckItems' IsFitToSpellRequirements of the target item: the
// spell's EquippedItemClass and SubClassMask.
inline bool localItemFitsSpell(uint32_t itemClass, uint32_t subclass, const LocalSpellDefinition& d) {
    if (d.requiredItemClass < 0) return true;
    return itemClass == uint32_t(d.requiredItemClass) &&
           (!d.requiredItemSubclasses || (subclass < 32 && (d.requiredItemSubclasses & (1u << subclass))));
}
}
