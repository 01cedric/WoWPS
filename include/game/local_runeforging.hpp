#pragma once
// the death knight's Runeforging (AzerothCore 4e80596): a rune is
// SPELL_EFFECT_ENCHANT_ITEM on the weapon (Spell::EffectEnchantItemPerm) at a
// Runeforge (RequiresSpellFocus 1552), and its SpellItemEnchantment's
// ITEM_ENCHANTMENT_TYPE_EQUIP_SPELL effects are the weapon's own auras while
// it is worn (Player::ApplyEnchantment -> CastSpell(this, spell, item)).
#include "game/local_weapon_imbue.hpp"
#include "game/local_melee.hpp"
#include <cmath>
#include <cstdint>

namespace wowee::game {

/// The Runeforge spell focus: gameobject_template type 8, Data0 1552, Data1
/// its distance - entries 190557 (10 yd) and 191757/191758 (15 yd) - at their
/// gameobject spawns (map, position, phaseMask).
inline constexpr uint32_t kLocalRuneforgeFocus = 1552;
struct LocalRuneforgeSpawn { uint32_t map; float x, y, z, distance; uint32_t phaseMask; };
inline constexpr LocalRuneforgeSpawn kLocalRuneforgeSpawns[] = {
    {571, 8601.33f, 2632.94f, 652.433f, 15.f, 3}, {571, 6827.48f, 1651.72f, 389.112f, 15.f, 1},
    {571, 8570.63f, 2732.61f, 652.433f, 15.f, 1},
    {0, 2493.01f, -5641.83f, 420.644f, 10.f, 449}, {0, 2508.75f, -5560.79f, 420.644f, 10.f, 449},
    {0, 2411.87f, -5626.11f, 420.644f, 10.f, 1}, {0, 2411.87f, -5626.11f, 420.644f, 10.f, 64},
    {0, 2427.61f, -5544.96f, 420.644f, 10.f, 449},
    {609, 2426.39f, -5543.21f, 420.643f, 10.f, 1 | 4 | 64}, {609, 2493.57f, -5642.81f, 420.643f, 10.f, 1 | 4 | 64},
    {609, 2509.47f, -5560.17f, 420.643f, 10.f, 1 | 4 | 64},
    {631, -59.4583f, 2157.47f, 30.6542f, 10.f, 1},
};
/// Spell::CheckCast's SPELL_FAILED_REQUIRES_SPELL_FOCUS: a Runeforge the
/// caster sees within its distance (GameObject::IsWithinDistInMap: the
/// distance plus both objects' sizes, here the caster's reach).
inline bool localRuneforgeNearby(const LocalRealmPlayer& p, float casterReach) {
    for (const auto& f : kLocalRuneforgeSpawns) {
        if (f.map != p.mapId || !(f.phaseMask & p.phaseMask)) continue;
        const float dx = p.x - f.x, dy = p.y - f.y, dz = p.z - f.z, reach = f.distance + casterReach;
        if (dx * dx + dy * dy + dz * dz <= reach * reach) return true;
    }
    return false;
}

/// The ten runes and their enchantments (Spell.dbc EffectMiscValue[0]), with
/// the EQUIP_SPELL effects of the six whose enchantment has nothing else
/// (SpellItemEnchantment.dbc type 3); the other four carry COMBAT_SPELL procs.
struct LocalRuneProfile { uint32_t spell, enchant, equipSpell0, equipSpell1; };
inline constexpr LocalRuneProfile kLocalRunes[] = {
    {53323, 3365, 53387, 43588}, // Rune of Swordshattering
    {53331, 3366, 0, 0},         // Rune of Lichbane (combat spell)
    {53341, 3369, 0, 0},         // Rune of Cinderglacier (combat spell)
    {53342, 3367, 53362, 60209}, // Rune of Spellshattering
    {53343, 3370, 0, 0},         // Rune of Razorice (combat spell)
    {53344, 3368, 0, 0},         // Rune of the Fallen Crusader (combat spell)
    {54446, 3594, 54448, 43588}, // Rune of Swordbreaking
    {54447, 3595, 54449, 60209}, // Rune of Spellbreaking
    {62158, 3847, 62157, 0},     // Rune of the Stoneskin Gargoyle
    {70164, 3883, 70163, 0},     // Rune of the Nerubian Carapace
};
/// 4.1154 the runes' spell_scripts (Spell::EffectScriptEffect -> ScriptsStart): EFFECT_1's
/// SCRIPT_COMMAND_CAST_SPELL of Runeforging Credit 54586 on the caster, whose
/// SPELL_EFFECT_QUEST_COMPLETE is AreaExploredOrEventHappens(12842) (Runeforging: Preparation For Battle).
/// tools/local_realm/patch_quest_catalog.py's RUNE_SCRIPT_CREDITS mirrors it.
struct LocalRuneScriptCredit { uint32_t spell, quest; };
inline constexpr LocalRuneScriptCredit kLocalRuneScriptCredits[] = {{53341, 12842}, {53343, 12842}};
inline uint32_t localRuneScriptQuest(uint32_t spell) {
    for (const auto& r : kLocalRuneScriptCredits) if (r.spell == spell) return r.quest;
    return 0;
}
inline const LocalRuneProfile* localRuneProfile(uint32_t spell) {
    for (const auto& r : kLocalRunes) if (r.spell == spell) return &r;
    return nullptr;
}
inline const LocalRuneProfile* localRuneOfEnchant(uint32_t enchant) {
    if (!enchant) return nullptr;
    for (const auto& r : kLocalRunes) if (r.enchant == enchant) return &r;
    return nullptr;
}

/// 4.115 the four runes whose enchantment carries ITEM_ENCHANTMENT_TYPE_-
/// COMBAT_SPELL effects (SpellItemEnchantment.dbc spell / amount) and their
/// spell_enchant_proc_data PPMChance; Player::CastItemCombatSpell rolls each.
struct LocalRuneCombatSpells { uint32_t enchant, spell[2], amount[2]; float ppm; };
inline constexpr LocalRuneCombatSpells kLocalRuneCombatSpells[] = {
    {3366, {56903, 0}, {100, 0}, 0.f},       // Lichbane: Lichflame
    {3368, {53365, 0}, {0, 0}, 2.f},         // Fallen Crusader: Unholy Strength
    {3369, {53386, 0}, {0, 0}, 1.f},         // Cinderglacier
    {3370, {50401, 51714}, {100, 100}, 0.f}, // Razorice: Razor Frost, Frost Vulnerability
};
inline const LocalRuneCombatSpells* localRuneCombatSpells(uint32_t enchant) {
    if (!enchant) return nullptr;
    for (const auto& r : kLocalRuneCombatSpells) if (r.enchant == enchant) return &r;
    return nullptr;
}

/// The weapon a rune goes on (Spell::CheckItems against the spell's
/// EquippedItemClass / SubClassMask for the target item): the client names the
/// item; here the main hand when it fits, else the off hand.
inline LocalItemStack* localRuneWeapon(LocalRealmPlayer& p, const LocalWorldContent&, const LocalSpellDefinition& d) {
    for (const bool offHand : {false, true}) {
        auto* worn = localWeaponHandStack(p, offHand);
        const auto* item = worn ? localMeleeItem(worn->itemId) : nullptr;
        if (!item || item->itemClass != 2 || item->subclass >= 32 || !(d.requiredItemSubclasses & (1u << item->subclass))) continue;
        return worn;
    }
    return nullptr;
}

/// The worn weapons' rune auras, as the reference sums them: MOD_TOTAL_STAT_
/// PERCENTAGE and MOD_DAMAGE_PERCENT_TAKEN multiply (GetTotalAuraMultiplier...),
/// MOD_SKILL defense and MOD_PARRY_PERCENT add, MECHANIC_DURATION_MOD_NOT_STACK
/// keeps the strongest (GetMaxNegativeAuraModifierByMiscValue).
struct LocalRuneEquipTotals {
    float staminaMultiplier = 1.f, magicTakenMultiplier = 1.f;
    int32_t defense = 0, parryPct = 0, silencePct = 0, disarmPct = 0;
    bool any = false;
};
inline LocalRuneEquipTotals localRuneEquipTotals(const LocalRealmPlayer& p, const LocalWorldContent& c) {
    LocalRuneEquipTotals t;
    if (p.classId != 6) return t;
    auto& mutableP = const_cast<LocalRealmPlayer&>(p);
    for (const auto* worn : {static_cast<const LocalItemStack*>(localMainHandStack(mutableP)),
                             static_cast<const LocalItemStack*>(localOffHandStack(mutableP))}) {
        const auto* rune = worn ? localRuneOfEnchant(worn->instance.permanentEnchantId) : nullptr;
        const auto* d = rune ? c.spell(rune->spell) : nullptr;
        if (!d || !d->unsupportedReason.empty() || d->runeEnchantId != rune->enchant) continue;
        t.any = true;
        t.staminaMultiplier *= 1.f + float(d->runeStaminaPct) / 100.f;
        t.magicTakenMultiplier *= 1.f + float(d->runeMagicTakenPct) / 100.f;
        t.defense += d->runeDefense;
        t.parryPct += d->runeParryPct;
        t.silencePct = std::min<int32_t>(t.silencePct, d->runeSilencePct);
        t.disarmPct = std::min<int32_t>(t.disarmPct, d->runeDisarmPct);
    }
    return t;
}

} // namespace wowee::game
