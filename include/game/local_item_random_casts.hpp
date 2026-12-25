#pragma once
// the item scripts that cast one of several spells on the user, at random
// (each child cast triggered): spell_item_deviate_fish (RAND of six),
// spell_item_noggenfogger_elixir (urand(1, 3)) and spell_item_underbelly_elixir
// (urand(1, 3) below z 637, else urand(1, 2): case 1 the first, case 2 the
// third, otherwise the second).
#include <algorithm>
#include <cstdint>
#include <iterator>
#include "game/local_server_spells.hpp"

namespace wowee::game {
// 4.377 `genderPairs`: the children are male / female pairs, the roll picks a pair
// and the user's gender its member (spell_item_savory_deviate_delight).
// 4.1808 `scriptEffect`: the script hooks the spell's SPELL_EFFECT_SCRIPT_EFFECT at the caster instead of a DUMMY; the
// children may be server-side spells (local_server_spells.hpp).
// P13 firstPct: roll_chance_i(firstPct) casts children[0], else children[1] (two children, not a uniform pick).
// P13 up to 20 children (Mingo's Fortune Generator's twenty fortunes); a child in local_server_spells.hpp is created, not cast.
struct LocalItemRandomCast { uint32_t spell; uint32_t children[20]; uint8_t count; bool underbelly; bool genderPairs=false; bool scriptEffect=false; uint8_t firstPct=0; };
inline constexpr LocalItemRandomCast kLocalItemRandomCasts[] = {
    {8063, {8064, 8065, 8066, 8067, 8068, 8070}, 6, false},
    {16589, {16595, 16593, 16591}, 3, false},
    {59640, {59645, 59843, 59831}, 3, true},
    {8213, {8219, 8220, 8221, 8222}, 4, false, true}, // 4.377 Flip Out / Yaaarrrr, urand(1, 2)
    {24930, {24924, 24925, 24926, 24927}, 4, false}, // 4.1111 spell_hallows_end_candy: SPELL_HALLOWS_END_CANDY_1 + urand(0, 3)
    // spell_item_create_heart_candy (Create Heart Candy 26678, the Bag of Heart Candies 21813): the SCRIPT_EFFECT at
    // the player casts on it, triggered, one of the eight server-side Create Heart Candy spells
    // (SelectRandomContainerElement), each the CREATE_ITEM of one candy (21816-21823).
    {26678, {26668, 26670, 26671, 26672, 26673, 26674, 26675, 26676}, 8, false, false, true},
    // P13 spell_item_mirrens_drinking_hat (29830): urand(1, 6) - 1-3 Loch Modan Lager 29827, 4-5 Stouthammer Lite 29828,
    // 6 Aerie Peak Pale Ale 29829, each a server-side CREATE_ITEM (23584-23586) cast at the caster; listed by that roll.
    {29830, {29827, 29827, 29827, 29828, 29828, 29829}, 6, false, false, true},
    // P13 spell_item_nigh_invulnerability (Nigh Invulnerability 30458, the Nigh-Invulnerability Belt 23825): with the cast item,
    // roll_chance_i(86) casts Nigh-Invulnerability 30456 (SCHOOL_ABSORB 4000, 8 s) on the caster, else Complete Vulnerability
    // 30457 (MOD_DAMAGE_PERCENT_TAKEN +100 % of every school, 8 s), triggered.
    {30458, {30456, 30457}, 2, false, false, false, 86},
    // P13 spell_item_goblin_bomb (Goblin Bomb 23134, the Goblin Bomb Dispenser 10587): OnEffectHit, with the cast item, roll_chance_i(95)
    // the caster casts Summon Goblin Bomb 13258 (the guardian 8937 at TARGET_DEST_CASTER) on itself, else Malfunction Explosion 13261.
    {23134, {13258, 13261}, 2, false, false, false, 95},
    // P13 spell_item_vanquished_clutches (Summon Random Vanquished Tentacle 64981, Vanquished Clutches of Yogg-Saron 46312): its
    // DUMMY at TARGET_DEST_CASTER_SUMMON (OnEffectHit, once) - RAND(Crusher 64982, Constrictor 64983, Corruptor 64984) cast by the
    // caster on itself, triggered; each the item guardian of 4.240 (SUMMON of 34264 / 34266 / 34265, SummonProperties 61, 40 s).
    {64981, {64982, 64983, 64984}, 3, false},
    // P13 spell_item_mingos_fortune_generator (Mingo's Fortune Generator 40802, the PERIODIC_TRIGGER_SPELL of Mingo's Fortune
    // Giblets' Food 40768 at 25 s): its DUMMY casts on the caster, triggered, one of the twenty server-side Create Mingo's Fortune
    // spells (SelectRandomContainerElement), each the CREATE_ITEM of one fortune (32688-32713).
    {40802, {40804, 40805, 40806, 40807, 40808, 40809, 40908, 40910, 40911, 40912, 40913, 40914, 40915, 40916, 40918, 40919, 40920,
             40921, 40922, 40923}, 20, false},
};
inline const LocalItemRandomCast* localItemRandomCast(uint32_t spell) {
    for (const auto& row : kLocalItemRandomCasts) if (row.spell == spell) return &row;
    return nullptr;
}
// How many choices the script rolls among at the user's height.
inline uint8_t localItemRandomCastChoices(const LocalItemRandomCast& row, float z) {
    return row.underbelly ? uint8_t(z < 637.f ? 3 : 2) : row.genderPairs ? uint8_t(row.count / 2) : row.count;
}

// P13 spell_item_magic_dust (Sleep 1090): at a hit unit of level 30 or more the aura lands only on roll_chance_i(chance), with
// chance = 100 - std::min<uint8>(100, level - 30 * urand(3, 10)) - the subtraction in uint32, truncated to uint8 by min's
// template argument, and the result stored in a uint8 - so it is computed here exactly so. `r` is the urand(3, 10), `roll`
// a urand(0, 99) standing for roll_chance_i's rand_chance() < chance.
inline bool localMagicDustPreventsAura(uint32_t level, uint32_t r, uint32_t roll) {
    if(level<30)return false;
    const auto truncated=uint8_t(level-30u*r);
    const auto chance=uint8_t(100-std::min<uint8_t>(100,truncated));
    return !(roll<chance);
}
// P15 spell_brewfest_unfill_keg (brewfest.cpp; Use Filled Brewfest Stein 41921 / 41943-41946): AfterHit, the user gets the
// stein's empty colour (GetEmptyEntry: Green 37892, Blue 33016, Yellow 32912) and the filled stein used goes - only when the
// empty one fits (Player::AddItem, then DestroyItemCount of the cast item).
inline uint32_t localBrewfestEmptyStein(uint32_t spell, uint32_t filled) {
    if (spell != 41921u && (spell < 41943u || spell > 41946u)) return 0;
    if (filled >= 37893u && filled <= 37897u) return 37892u;
    if (filled >= 33017u && filled <= 33021u) return 33016u;
    if (filled == 32915u || (filled >= 32917u && filled <= 32920u)) return 32912u;
    return 0;
}
// P15 spell_brewfest_fill_keg (brewfest.cpp; the empty Brewfest Steins' Fill Stein 41920, OPEN_LOCK at the aimed Festive Keg -
// lock 1733 of the five brewers' kegs 186183-186187): AfterHit, a filled stein of the empty one's colour - Green 37892 / Blue
// 33016: empty + urand(1, 5); Yellow 32912: 32915, or 32916 + urand(1, 4) - and the empty one goes, only when the filled one
// fits. `roll` is urand(0, 4) (the Green / Blue +1 is added here).
inline uint32_t localBrewfestFillStein(uint32_t empty, uint32_t roll) {
    if (roll > 4) return 0;
    if (empty == 37892u || empty == 33016u) return empty + 1u + roll;
    if (empty == 32912u) return roll ? 32916u + roll : 32915u;
    return 0;
}
inline constexpr uint32_t kLocalUpperDeckFoamSwordSpell = 64142; // P13 spell_gen_upper_deck_create_foam_sword
inline constexpr uint32_t kLocalBrewfestFestiveKegs[] = {186183u, 186184u, 186185u, 186186u, 186187u};
inline constexpr float kLocalFillSteinRange = 5.f; // SpellRange 12
// P15 the Hallow's End candy chains: spell_hallows_end_candy (24930, the Bag of Treats candy's random 24924-24927 above),
// spell_hallows_end_candy_pirate_costume (24926's apply: the gender's Pirate Costume transform 44743 male / 44742 female, gone
// with it - same 20 min) and spell_hallows_end_tricky_treat (44436: 20 % Upset Tummy 42966 on the eater, beside its speed 42965).
inline constexpr uint32_t kLocalHallowsEndCandy = 24930, kLocalCandyPirate = 24926, kLocalCandyPirateFemale = 44742, kLocalCandyPirateMale = 44743,
    kLocalTrickyTreatItem = 33226, kLocalTrickyTreatSpeed = 42965, kLocalUpsetTummyStun = 43049;
// P15 spell_winter_veil_shoot_air_rifle (winter_veil.cpp): the Red Rider Air Rifle (46725, 200 charges) - Shoot Air Rifle 67533
// at a unit 5-25 yd away: urand(0, 99) < 15 Right in the Eye (65577 -> the shooter's 5 s stun 65578), < 35 Startled (61862, a
// visual dummy at the target), else Air Rifle Hit (61866 -> Pelted! 65576 at the target, whose ScriptEffect - same script -
// casts Pelted damage 67531, 5 physical, at an unfriendly target).
inline constexpr uint32_t kLocalRedRiderAirRifle = 46725, kLocalAirRifleCharges = 200, kLocalAirRifleEyeStun = 65578, kLocalAirRiflePelted = 67531;
// spell_hallows_end_put_costume (Pirate, Ninja, Leper Gnome, Ghost Costume):
// the SCRIPT_EFFECT at the raid member casts the male or the female child on it
// by the member's gender, triggered.
struct LocalItemCostumeScript { uint32_t spell, male, female; };
inline constexpr LocalItemCostumeScript kLocalItemCostumeScripts[] = {
    {24717u,24708u,24709u},{24718u,24710u,24711u},{24719u,24712u,24713u},{24737u,24735u,24736u},
    // spell_q11670_it_was_the_orcs_honest (the Warsong Orc Disguise 34870's 45759, its SCRIPT_EFFECT at the caster):
    // the caster casts 45760 (male) or 45762 (female) on itself, triggered.
    {45759u,45760u,45762u}};
inline const LocalItemCostumeScript* localItemCostumeScript(uint32_t spell) {
    for(const auto& r:kLocalItemCostumeScripts)if(r.spell==spell)return &r;
    return nullptr;
}
// AzerothCore registers spell_hallows_end_put_costume under spell_hallows_end_pirate_costume (24717),
// spell_hallows_end_ninja_costume (24718), spell_hallows_end_leper_costume (24719) and spell_hallows_end_ghost_costume
// (24737): the rows above.
// spell_hallows_end_trick (Random Costume 24720, the Hallowed Wand - Random; Trick 24750): the SCRIPT_EFFECT at the
// member casts at it, triggered, by urand(0, 7): 0 Trick (24753), 1 Leper Gnome, 2 Pirate, 3 Ghost, 4 Ninja Costume - each
// by the member's gender - 5 Skeleton (24723), 6 Bat (24732), 7 Wisp Costume (24740).
struct LocalItemRandomCostume { uint32_t spell; uint32_t male[8], female[8]; };
inline constexpr LocalItemRandomCostume kLocalItemRandomCostumes[] = {
    {24720u,{24753u,24712u,24708u,24735u,24710u,24723u,24732u,24740u},{24753u,24713u,24709u,24736u,24711u,24723u,24732u,24740u}}};
inline const LocalItemRandomCostume* localItemRandomCostume(uint32_t spell) {
    for(const auto& r:kLocalItemRandomCostumes)if(r.spell==spell)return &r;
    return nullptr;
}
}

namespace wowee::game {
// P13 a random cast whose every child is a server-side CREATE_ITEM (no client row to decode): its roll makes an item alone.
inline bool localItemRandomCastCreatesOnly(uint32_t spell) {
    const auto* row=localItemRandomCast(spell);
    if(!row||!row->count)return false;
    for(uint8_t k=0;k<row->count;++k)if(!localServerCreateItemSpell(row->children[k]))return false;
    return true;
}
}
