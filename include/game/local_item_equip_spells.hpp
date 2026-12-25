#pragma once
// Item equip spells: Player::_ApplyItemMods casts each ITEM_SPELLTRIGGER_ON_EQUIP spell of a worn item that is
// not broken (Player::ApplyItemEquipSpell). The spells come flattened into the enchantment equip-spell types and
// Player::ApplySpellMod modifiers (tools/local_realm/generate_item_equip_spells.py).
#include <algorithm>
#include <cstdint>
#include <iterator>
#include <utility>

namespace wowee::game {

struct LocalItemEquipEffect { uint32_t item, spell, type; int32_t amount; uint32_t arg; };
struct LocalItemEquipMod { uint32_t item, spell, family, operation, percentage; int32_t amount; uint32_t mask[3]; };
inline constexpr LocalItemEquipEffect kLocalItemEquipEffects[] = {
#define LOCAL_ITEM_EQUIP_EFFECTS
#include "game/local_item_equip_spells_generated.inc"
#undef LOCAL_ITEM_EQUIP_EFFECTS
};
inline constexpr LocalItemEquipMod kLocalItemEquipMods[] = {
#define LOCAL_ITEM_EQUIP_MODS
#include "game/local_item_equip_spells_generated.inc"
#undef LOCAL_ITEM_EQUIP_MODS
};
/// 4.882 an equip spell of one PROC_TRIGGER_SPELL aura: spell_proc's Chance (x100), ProcsPerMinute (x1000) and Cooldown.
struct LocalItemEquipProc { uint32_t item, spell, chance, ppm, cooldownMs, family, mask[3]; }; // 4.885 the family filter
// an enchantment's proc EQUIP_SPELL is keyed by this bit and the enchantment id, after every item.
inline constexpr uint32_t kLocalEnchantEquipProcKey = 0x80000000u;
inline constexpr LocalItemEquipProc kLocalItemEquipProcs[] = {
#define LOCAL_ITEM_EQUIP_PROCS
#include "game/local_item_equip_spells_generated.inc"
#undef LOCAL_ITEM_EQUIP_PROCS
};
/// 4.1870 Player::CastItemCombatSpell's ITEM_SPELLTRIGGER_CHANCE_ON_HIT spells of a worn item
/// (tools/local_realm/generate_item_chance_on_hit.py): spellppmRate (x1000), Spell.dbc ProcChance, weapon class.
struct LocalItemChanceOnHit { uint32_t item, spell, ppm, procChance, weapon; };
inline constexpr LocalItemChanceOnHit kLocalItemChanceOnHit[] = {
#include "game/local_item_chance_on_hit_generated.inc"
};
inline std::pair<const LocalItemChanceOnHit*, const LocalItemChanceOnHit*> localItemChanceOnHit(uint32_t item) {
    const auto range = std::equal_range(std::begin(kLocalItemChanceOnHit), std::end(kLocalItemChanceOnHit), LocalItemChanceOnHit{item, 0, 0, 0, 0},
                                        [](const LocalItemChanceOnHit& a, const LocalItemChanceOnHit& b) { return a.item < b.item; });
    return {range.first, range.second};
}
/// GetWeaponProcChance: the hand's attack time (ms) x 1.8 / 1000 for the main hand, x 1.6 for the off hand (percent).
inline float localWeaponProcChancePct(float attackSeconds, bool offHand) { return attackSeconds * 1000.f * (offHand ? 1.6f : 1.8f) / 1000.f; }
inline std::pair<const LocalItemEquipProc*, const LocalItemEquipProc*> localItemEquipProcs(uint32_t item) {
    const auto range = std::equal_range(std::begin(kLocalItemEquipProcs), std::end(kLocalItemEquipProcs), LocalItemEquipProc{item, 0, 0, 0, 0, 0, {0, 0, 0}},
                                        [](const LocalItemEquipProc& a, const LocalItemEquipProc& b) { return a.item < b.item; });
    return {range.first, range.second};
}

/// 4.1109 an equip proc whose PROC_TRIGGER_SPELL names the inert 18350 and whose AuraScript casts instead:
/// `self` at the holder and `victim` at the event's unit (spell_item_mana_drain, spell_gen_black_bow_of_the_betrayer),
/// `stack` one more stack each proc and `victim` once the stacks reach the effect's amount (spell_item_trinket_stack),
/// or the holder's class's own buff druid / paladin / priest / shaman (spell_item_healing_trance, spell_item_soul_preserver).
// or the holder's shapeshift form's: formSpell none / bear (and dire bear) / cat / moonkin / tree, no cast in another form
// (spell_item_living_root_of_the_wildheart's CheckProc and HandleProc).
// P13 condition 1: spell_pri_t5_heal_2p_bonus's CheckProc - an effective heal that leaves its character at full health.
// P13 condition 2: spell_sha_item_mana_surge - a Healing Wave / Lesser Healing Wave returns 35 % of its base cost.
// condition 3: spell_item_darkmoon_card_greatness - the actor's highest of strength, agility, intellect and spirit
// picks statSpell 0..3 (ties go to the earlier stat); condition 4: spell_item_death_choice - strength above agility casts
// statSpell 0, else statSpell 1. Both scripts' auras have no trigger spell at all (PreventDefaultAction).
struct LocalItemScriptedProc { uint32_t spell, self, victim, stack, classSpell[4], formSpell[5]; uint8_t condition = 0; uint32_t statSpell[4] = {}; };
inline constexpr LocalItemScriptedProc kLocalItemScriptedProcs[] = {
    {27522, 29471, 27526, 0, {0, 0, 0, 0}},          // Mana Drain
    {37657, 0, 37661, 37658, {0, 0, 0, 0}},          // The Lightning Capacitor
    {37705, 0, 0, 0, {37721, 37723, 37706, 37722}},  // Eye of Gruul's Healing Discount
    {46939, 29471, 27526, 0, {0, 0, 0, 0}},          // Black Bow of the Betrayer
    {54841, 0, 54843, 54842, {0, 0, 0, 0}},          // Thunder Capacitor
    {60510, 0, 0, 0, {60512, 60513, 60514, 60515}},  // Soul Preserver
    {67712, 0, 67714, 67713, {0, 0, 0, 0}},          // Coliseum 25 Caster Trinket
    {67758, 0, 67760, 67759, {0, 0, 0, 0}},          // Coliseum 25 Heroic Caster Trinket
    {37336, 0, 0, 0, {0, 0, 0, 0}, {37344, 37340, 37341, 37343, 37342}}, // 4.1902 Living Root of the Wildheart
    // P13 spell_pri_t5_heal_2p_bonus (the priest's T5 holy 2-piece 37594, spell_proc family 6 mask 0x1000 Greater Heal,
    // HEAL / HIT): a Greater Heal that tops its target off - effective and the target at full health - casts Item -
    // Priest T5 Holy 2P: Efficiency 37595 (ENERGIZE 100 mana) on the priest.
    {37594, 37595, 0, 0, {0, 0, 0, 0}, {0, 0, 0, 0, 0}, 1},
    // P13 spell_sha_item_mana_surge (the shaman's T2 5-piece 23572, spell_proc family 11 mask 0xC0 Healing Wave / Lesser Healing
    // Wave, HIT, 1 s cooldown; DBC chance 25): CastCustomSpell(Mana Surge 23571, BASE_POINT0 = 35 % of the event spell's
    // CalcPowerCost) on the shaman.
    {23572, 23571, 0, 0, {0, 0, 0, 0}, {0, 0, 0, 0, 0}, 2},
    // Darkmoon Card: Greatness 57345 (spell_proc: 45 s cooldown) - Greatness 60229 / 60233 / 60234 / 60235, +300 of the stat.
    {57345, 0, 0, 0, {0, 0, 0, 0}, {0, 0, 0, 0, 0}, 3, {60229, 60233, 60234, 60235}},
    // Death's Choice / Death's Verdict 67702 (normal) and 67771 (heroic) - Paragon strength 67708 / 67773, agility 67703 / 67772.
    {67702, 0, 0, 0, {0, 0, 0, 0}, {0, 0, 0, 0, 0}, 4, {67708, 67703, 0, 0}},
    {67771, 0, 0, 0, {0, 0, 0, 0}, {0, 0, 0, 0, 0}, 4, {67773, 67772, 0, 0}},
    // spell_dru_t9_feral_relic (Idol of Mutilation 67353): bear / dire bear 67354, cat 67355, no proc in another form (CheckProc).
    {67353, 0, 0, 0, {0, 0, 0, 0}, {0, 67354, 67355, 0, 0}},
    // P13 spell_item_aegis_of_preservation (the on-use Aegis of Preservation 23780, its EFFECT_1 PROC_TRIGGER_SPELL of 18350 on taken
    // melee / ranged hits): PreventDefaultAction, the holder casts Aegis Heal 23781 (HEAL 35) on itself, triggered.
    {23780, 23781, 0, 0, {0, 0, 0, 0}},
    // P13 spell_sha_item_lightning_shield (the shaman's T1 8-piece 23551, spell_proc family 11 mask 0xC0 Healing Wave / Lesser
    // Healing Wave, HIT; DBC chance 25): PreventDefaultAction, CastSpell(the proc target - the healed unit, Lightning Shield 23552).
    {23551, 0, 23552, 0, {0, 0, 0, 0}},
};
inline constexpr uint32_t kLocalItemInertProcTrigger = 18350;
inline const LocalItemScriptedProc* localItemScriptedProc(uint32_t spell) {
    for (const auto& row : kLocalItemScriptedProcs) if (row.spell == spell) return &row;
    return nullptr;
}
/// 4.1896 an item proc's charged self buff: a timed stat aura whose ProcCharges the next qualifying event spends
/// (Aura::PrepareProcToTrigger drops a charge, the aura goes with the last). Its SpellProcEntry as AzerothCore 4e80596
/// builds it: the spell_proc row with its zero ProcFlags / Charges taken from Spell.dbc (SpellMgr::LoadSpellProcs),
/// or the entry SpellMgr generates for a trigger aura (isTriggerAura: SpellTypeMask of every type, SpellPhaseMask
/// HIT, the default HitMask, the trigger auras' SpellClassMask). procFlags 0: no entry at all - MOD_RATING is no
/// trigger aura and no row names the spell, so the charge is never spent and the buff runs its duration.
/// spellTypeMask 1 damage, 2 heal, 4 other (7 every type); phaseMask 1 cast, 2 hit; hitMask 0 the default, 2 critical.
/// P13 also an on-use item's own charged buff (Robe of Insight's Insight 18820, Auslese's Light Channeler's Focused Mind 31794,
/// The Eye of the Dead 28780); `charges` is the spell_proc row's Charges where it sets them (0: Spell.dbc's ProcCharges).
/// P13 schoolMask: the spell_proc row's SchoolMask (SpellMgr::CanSpellTriggerProcOnEvent: the event's school must share a bit).
struct LocalItemChargedBuff { uint32_t spell, procFlags; uint8_t spellTypeMask, phaseMask; uint32_t hitMask, family, familyFlags[3]; uint8_t charges = 0, schoolMask = 0; };
inline constexpr LocalItemChargedBuff kLocalItemChargedBuffs[] = {
    {28762, 0x10000u, 7, 2, 0, 0, {0, 0, 0}},    // MOD_THREAT -100: generated entry (DBC ProcFlags, done magic negative spell)
    {37174, 0u, 0, 0, 0, 0, {0, 0, 0}},          // MOD_RATING armor penetration: no entry, the charge is inert
    {37604, 0x15400u, 7, 2, 0, 6, {0, 0, 0}},    // MOD_DAMAGE_DONE / MOD_HEALING_DONE: spell_proc (37604, family 6, phase HIT)
    {39443, 0x14154u, 1, 2, 2, 0, {0, 0, 0}},    // MOD_RATING crit: spell_proc (39443, type DAMAGE, phase HIT, hit CRITICAL)
    // MOD_POWER_COST_SCHOOL (flat): the next spell's cost (SpellInfo::CalcPowerCost adds
    // UNIT_FIELD_POWER_COST_MODIFIER of its first school), the charge spent as that spell is cast or hits.
    {37214, 0x15510u, 7, 1, 0, 0, {0, 0, 0}},    // -270 every school: spell_proc (37214, phase CAST)
    {37601, 0x14000u, 7, 1, 0, 0, {0, 0, 0}},    // -150 magic schools: spell_proc (37601, phase CAST)
    {67210, 0x110u, 7, 2, 0, 0, {0, 0, 0}},      // -40 every school: generated entry (done melee / ranged class spell, phase HIT)
    // 4.1898
    {70806, 0x14000u, 7, 2, 0, 0, {0, 0, 0}},    // MOD_CASTING_SPEED_NOT_STACK 20: generated entry (done magic spells, phase HIT)
    // P13 Parry 23547 (23548's 4 % proc on melee and ranged hits taken): MOD_PARRY_PERCENT 100 of SpellDuration -1 and one
    // charge - spell_proc (23547, HitMask PROC_HIT_PARRY) with the DBC ProcFlags 0x28 (taken melee swing and melee-class
    // spell): the next parry spends it, until then it holds.
    {23547, 0x28u, 7, 2, 0x20u, 0, {0, 0, 0}},
    // World Breaker 36111 (the mace's chance on hit): MOD_RATING crit (melee / ranged / spell) +900 for 4 s, two charges -
    // spell_proc (36111, SpellTypeMask DAMAGE, phase HIT) with the DBC ProcFlags 0x14 (done melee swing and melee-class spell).
    {36111, 0x14u, 1, 2, 0, 0, {0, 0, 0}},
    // P13 the on-use charged buffs. Insight 18820 (MOD_POWER_COST_SCHOOL -500 of the magic schools, 10 s): spell_proc (18820,
    // SpellTypeMask 7, phase CAST, Charges 1) with the DBC ProcFlags 0x54000 - the next spell cast spends it.
    {18820, 0x54000u, 7, 1, 0, 0, {0, 0, 0}, 1},
    // Focused Mind 31794 (-215, 15 s, one DBC charge): spell_proc (31794, SpellTypeMask 0 - any, phase CAST), DBC ProcFlags 0x14100.
    {31794, 0x14100u, 7, 1, 0, 0, {0, 0, 0}},
    // The Eye of the Dead 28780 (MOD_HEALING_DONE / MOD_DAMAGE_DONE +240, 30 s, five DBC charges): no spell_proc row - the entry
    // SpellMgr::LoadSpellProcs generates for its trigger aura (MOD_DAMAGE_DONE): DBC ProcFlags 0x14000, every type, phase HIT.
    {28780, 0x14000u, 7, 2, 0, 0, {0, 0, 0}},
    // P13 Overpower Bonus 37528's child Overpower 37529 (MOD_ATTACK_POWER / MOD_RANGED_ATTACK_POWER +100, 5 s, one DBC
    // charge): no spell_proc row - the entry SpellMgr::LoadSpellProcs generates for its trigger aura (MOD_ATTACK_POWER):
    // DBC ProcFlags 0x10 (done melee-class spell), every type, phase HIT - the next melee ability spends it.
    {37529, 0x10u, 7, 2, 0, 0, {0, 0, 0}},
    // P13 the Fire Ruby's Chaos Fire 24389 (MOD_DAMAGE_DONE fire +100 beside its ENERGIZE of mana, 60 s, one DBC charge):
    // spell_proc (24389, SchoolMask 4, SpellTypeMask 0 - any, phase CAST) with the DBC ProcFlags 0x15550 - the next fire spell cast
    // spends it.
    {24389, 0x15550u, 7, 1, 0, 0, {0, 0, 0}, 0, 4},
};
inline const LocalItemChargedBuff* localItemChargedBuff(uint32_t spell) {
    for (const auto& row : kLocalItemChargedBuffs) if (row.spell == spell) return &row;
    return nullptr;
}
/// The class slot of a scripted proc's classSpell (druid, paladin, priest, shaman), or -1.
/// The form slot of a scripted proc's formSpell (none, bear / dire bear, cat, moonkin, tree), or -1 (ShapeshiftForm ids).
inline int localItemScriptedProcFormSlot(uint32_t form) {
    return form == 0 ? 0 : (form == 5 || form == 8) ? 1 : form == 1 ? 2 : form == 31 ? 3 : form == 2 ? 4 : -1;
}
inline int localItemScriptedProcClassSlot(uint8_t classId) {
    return classId == 11 ? 0 : classId == 2 ? 1 : classId == 5 ? 2 : classId == 7 ? 3 : -1;
}

/// P13 the Zandalarian charms' stack builders (AzerothCore 4e80596): the use puts `stack` at its StackAmount on the user, and each
/// event of the item aura's `dropFlags` (its DBC ProcFlags; no spell_proc row: the generated entry, phase HIT) takes one stack
/// (Aura::RemoveAuraFromStack). Brittle Armor 24574 (Zandalarian Hero Badge): EFFECT_1 TRIGGER_SPELL 29284, a spell_dbc DUMMY whose
/// Spell::EffectDummy arm casts 24575 StackAmount times; its PROC_TRIGGER_SPELL 24590 is spell_item_brittle_armor's SCRIPT_EFFECT.
/// Restless Strength 24661 (Zandalarian Hero Medallion): AuraEffect::HandleAuraDummy's apply casts 24662 StackAmount times (its
/// remove takes 24662 away); spell_item_restless_strength's OnProc. Mercurial Shield 26463 (Petrified Scarab): 29286 / 26465 as
/// Brittle Armor's.
/// P13 Unstable Power 24658 (Zandalarian Hero Charm): HandleAuraDummy's apply casts 24659 (+17 spell damage and healing) StackAmount
/// (12) times, its remove takes 24659 away; spell_proc gives 24658 ProcFlags 0x15550 (every type, phase HIT) and
/// spell_item_unstable_power's OnProc takes one stack. Deadly Precision 71563 (Nevermelting Ice Crystal):
/// spell_item_deadly_precision_dummy casts 71564 (+184 crit rating) at its StackAmount (5); 71564's spell_proc (SchoolMask 126,
/// SpellTypeMask damage | heal, phase HIT, HitMask CRITICAL; ProcFlags 0x15554 of the DBC) has spell_item_deadly_precision take
/// one stack - a magic-school direct hit or heal that crits (its 5 charges go with the 5 stacks); the -71563 link ends both.
/// `dropSchoolMask` (0: any) and `dropOnCrit` are those spell_proc filters, `dropTypeMask` its SpellTypeMask.
struct LocalItemStackBuilder { uint32_t spell, stack, dropFlags; uint8_t dropSchoolMask = 0, dropTypeMask = 7; bool dropOnCrit = false; };
inline constexpr LocalItemStackBuilder kLocalItemStackBuilders[] = {
    {24574, 24575, 0x2A8u}, {24658, 24659, 0x15550u}, {24661, 24662, 0x154u}, {26463, 26464, 0x20000u},
    {71563, 71564, 0x15554u, 126, 3, true}};
inline const LocalItemStackBuilder* localItemStackBuilder(uint32_t spell) {
    for (const auto& row : kLocalItemStackBuilders) if (row.spell == spell) return &row;
    return nullptr;
}
inline bool localItemStackBuilderChild(uint32_t spell) {
    for (const auto& row : kLocalItemStackBuilders) if (row.stack == spell) return true;
    return false;
}

/// 4.1902 an equip proc whose child is a hostile DUMMY aura holding until the unit's death, whose AuraScript then has the dying
/// unit cast a KILL_CREDIT at the aura's caster (spell_item_shadows_fate: Shadowmourne's 71168 -> Shadow's Fate 71169 -> Soul Feast
/// 71203, KILL_CREDIT of 38121; its SCRIPT_EFFECT has no script).
/// 4.1977 spell_item_unsated_craving::CheckProc (spell_item.cpp:2502-2520): only a player's hit at a creature that is not a critter
/// and not a summon, the five exception entries always (spell_item.cpp:2474-2481); the mark's own AreaGroupId (Shadow's Fate 71169:
/// group 2452, Icecrown Citadel) is SpellInfo::CheckLocation's at the wielder (Spell::CheckCast's zone check, Spell.cpp:6007-6015).
struct LocalItemDeathCreditProc { uint32_t spell, mark, credit, markAreaGroup; uint32_t exceptions[5]; };
inline constexpr LocalItemDeathCreditProc kLocalItemDeathCreditProcs[] = {
    {71168, 71169, 38121, 2452, {37886, 37868, 37934, 36791, 36853}}};
inline bool localItemDeathCreditException(const LocalItemDeathCreditProc& row, uint32_t entry) {
    for (const auto e : row.exceptions) if (e && e == entry) return true;
    return false;
}
inline const LocalItemDeathCreditProc* localItemDeathCreditProc(uint32_t spell) {
    for (const auto& row : kLocalItemDeathCreditProcs) if (row.spell == spell) return &row;
    return nullptr;
}

/// 4.1557 an equip spell of SPELL_AURA_MOD_FAKE_INEBRIATE (304) alone: AuraEffect::HandleAuraModFakeInebriation adds
/// the amount to PLAYER_FAKE_INEBRIATION while the item is worn (the Synthebrew Goggles' 65607).
struct LocalItemFakeInebriation { uint32_t item, spell, amount; };
inline constexpr LocalItemFakeInebriation kLocalItemFakeInebriations[] = {
#define LOCAL_ITEM_EQUIP_FAKE_INEBRIATION
#include "game/local_item_equip_spells_generated.inc"
#undef LOCAL_ITEM_EQUIP_FAKE_INEBRIATION
    {0u, 0u, 0u}};
inline uint32_t localItemFakeInebriation(uint32_t item) {
    for (const auto& r : kLocalItemFakeInebriations) if (r.item && r.item == item) return r.amount;
    return 0;
}

/// 4.1667 an equip spell of FORCE_REACTION (139) beside at most one MOD_INVISIBILITY_DETECT (19): while the item is worn the
/// wearer's reaction rank to the faction (ReputationMgr::ApplyForceReaction) and its detection of the invisibility type
/// (AuraEffect::HandleModInvisibilityDetect) - the Spectrecles' 37468 (Shadowmoon Valley's hidden Ashtongue, faction 1013).
struct LocalItemEquipReaction { uint32_t item, spell, faction, rank, invisType, invisAmount; };
inline constexpr LocalItemEquipReaction kLocalItemEquipReactions[] = {
#define LOCAL_ITEM_EQUIP_REACTIONS
#include "game/local_item_equip_spells_generated.inc"
#undef LOCAL_ITEM_EQUIP_REACTIONS
    {0u, 0u, 0u, 0u, 0u, 0u}};
inline const LocalItemEquipReaction* localItemEquipReaction(uint32_t item) {
    for (const auto& r : kLocalItemEquipReactions) if (r.item && r.item == item) return &r;
    return nullptr;
}

/// The equip-spell rows of an item (sorted by item).
inline std::pair<const LocalItemEquipEffect*, const LocalItemEquipEffect*> localItemEquipEffects(uint32_t item) {
    const auto range = std::equal_range(std::begin(kLocalItemEquipEffects), std::end(kLocalItemEquipEffects), LocalItemEquipEffect{item, 0, 0, 0, 0},
                                        [](const LocalItemEquipEffect& a, const LocalItemEquipEffect& b) { return a.item < b.item; });
    return {range.first, range.second};
}
inline std::pair<const LocalItemEquipMod*, const LocalItemEquipMod*> localItemEquipMods(uint32_t item) {
    const auto range = std::equal_range(std::begin(kLocalItemEquipMods), std::end(kLocalItemEquipMods), LocalItemEquipMod{item, 0, 0, 0, 0, 0, {0, 0, 0}},
                                        [](const LocalItemEquipMod& a, const LocalItemEquipMod& b) { return a.item < b.item; });
    return {range.first, range.second};
}

} // namespace wowee::game
