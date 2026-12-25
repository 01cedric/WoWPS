#pragma once
// the hunter's own pet (HUNTER_PET), AzerothCore 4e80596:
//   spell_hun_tame_beast::CheckCast (spell_hunter.cpp:1003-1070), Spell::
//   EffectTameCreature (SpellEffects.cpp:3148-3202), Unit::CreateTamedPetFrom /
//   InitTamedPet (Unit.cpp:13766-13835), Pet::CreateBaseAtTamed (Pet.cpp:991-
//   1015: happiness 166500 of 1050000, POWER_FOCUS), Guardian::InitStatsForLevel's
//   HUNTER_PET arm (Pet.cpp:1067, 1155-1161: pet_levelstats entry 1, a
//   BASE_ATTACK_TIME swing, weapon damage petlevel -/+ petlevel / 4), Pet::Update
//   (Pet.cpp:652-858: the hunter corpse, LoseHappiness every 7.5 s, 670 a step
//   and half again in combat), Pet::setDeathState (a death costs one happiness
//   level outside battlegrounds and arenas), Guardian::UpdateDamagePhysical
//   (StatSystem.cpp:1378-1398: 125 / 100 / 75 % damage by happiness) and
//   Spell::EffectDismissPet / EffectResurrectPet.
#include "game/local_pet.hpp"
#include "game/local_pet_talents.hpp"
#include <algorithm>
#include <cstdint>
#include <iterator>

namespace wowee::game {

struct LocalTameableCreature { uint32_t entry; uint8_t family; uint8_t exotic; };
inline constexpr LocalTameableCreature kLocalTameableCreatures[] = {
#include "game/local_tameable_creatures_generated.inc"
};
struct LocalCreatureFamilyRow { uint32_t id, foodMask, talentType, skillLine; const char* name; };
inline constexpr LocalCreatureFamilyRow kLocalCreatureFamilies[] = {
#include "game/local_creature_families_generated.inc"
};

/// CreatureTemplate::IsTameable(true): a beast with a family and
/// CREATURE_TYPE_FLAG_TAMEABLE; null otherwise.
inline const LocalTameableCreature* localTameableCreature(uint32_t entry) {
    const auto* end = std::end(kLocalTameableCreatures);
    const auto* it = std::lower_bound(std::begin(kLocalTameableCreatures), end, entry,
        [](const LocalTameableCreature& row, uint32_t key) { return row.entry < key; });
    return it != end && it->entry == entry ? it : nullptr;
}
inline const LocalCreatureFamilyRow* localCreatureFamily(uint32_t id) {
    for (const auto& row : kLocalCreatureFamilies) if (row.id == id) return &row;
    return nullptr;
}

/// 4.123 item_template rows with a FoodType: {entry, FoodType, ItemLevel}.
struct LocalPetFoodItem { uint32_t entry; uint8_t foodType; uint16_t itemLevel; };
inline constexpr LocalPetFoodItem kLocalPetFoodItems[] = {
#include "game/local_pet_food_items_generated.inc"
};
inline const LocalPetFoodItem* localPetFoodItem(uint32_t entry) {
    const auto* end = std::end(kLocalPetFoodItems);
    const auto* it = std::lower_bound(std::begin(kLocalPetFoodItems), end, entry,
        [](const LocalPetFoodItem& row, uint32_t key) { return row.entry < key; });
    return it != end && it->entry == entry ? it : nullptr;
}
/// Pet::HaveInDiet: the family's petFoodMask holds the item's FoodType bit.
inline bool localPetEatsFood(uint32_t family, const LocalPetFoodItem& food) {
    const auto* row = localCreatureFamily(family);
    return row && food.foodType && food.foodType <= 32 && (row->foodMask & (1u << (food.foodType - 1)));
}
/// Pet::GetCurrentFoodBenefitLevel: happiness a tick of Feed Pet Effect restores.
inline uint32_t localPetFoodBenefit(uint8_t petLevel, uint16_t itemLevel) {
    if (petLevel <= itemLevel + 5) return 35000;
    if (petLevel <= itemLevel + 10) return 17000;
    if (petLevel <= itemLevel + 14) return 8000;
    return 0;
}
/// UNIT_FIELD_PETNEXTLEVELEXP: GetXPForLevel(level) x RATE_XP_PET_NEXT_LEVEL (0.05);
/// this realm's experience per level is level^2 x 100 + 300 (stats()).
inline uint32_t localHunterPetNextLevelXp(uint8_t level) {
    return uint32_t(float(uint32_t(level) * level * 100u + 300u) * 0.05f);
}
inline constexpr uint32_t kLocalFeedPetSpell = 6991;
/// 1539 Feed Pet Effect's AuraInterruptFlags 0x3C03: HITBYSPELL, TAKE_DAMAGE,
/// TALK, USE, MELEE_ATTACK, SPELL_ATTACK - damage and the pet's attacks end it.

/// 4.124 a family ability Pet::InitLevelupSpellsForLevel teaches (kind 1 a basic
/// attack - Claw, Bite, Smack; kind 2 Growl; 4.125 kind 3 a family special of
/// one SCHOOL_DAMAGE at the enemy), with its client numbers.
struct LocalHunterPetAbility {
    uint32_t spell, firstRank, family, level, kind;
    int32_t low, high;
    uint32_t focus, cooldownMs, gcdMs, apBonusMicro;
    uint32_t spBonusMicro, rangeCm, damageClass, schoolMask; // 4.125
    int32_t dotAmount; uint32_t dotIntervalMs, durationMs, dotApMicro, dotSpMicro; // 4.126
    int32_t takenPct, threat;
    uint32_t childSpell, childMs, radiusCm; // 4.130
    uint32_t costPct; // 4.131 ManaCostPercentage of the pet's base mana
    uint32_t costIsHealth; // 4.132 POWER_HEALTH: the percentage is of its base health
    // P4 Spell::m_canReflect (Spell.cpp:680): DmgClass MAGIC, not SPELL_ATTR0_IS_ABILITY / PASSIVE / NO_IMMUNITIES, not
    // SPELL_ATTR1_NO_REFLECTION - the generator's last column; the hand rows below (the pet talents) are none of them.
    uint32_t canReflect=0;
    // P4 a reflectable ability's DispelType (Spell.dbc column 2; the generator's optional last column): the aura its reflection leaves
    // on the pet keeps it (Soothing Kiss, Lava Breath, Venom Web Spray: DISPEL_MAGIC), where the import keeps no row of the ability.
    uint32_t dispelType=0;
    // P4 kind 30: `takenPct` is the hit's MOD_DECREASE_SPEED (Tendon Rip, Froststorm Breath -50), 0 without one; kind 4 / 5 its
    // MOD_CASTING_SPEED_NOT_STACK (Poison Spit -25), 0 without one.
};
inline constexpr LocalHunterPetAbility kLocalHunterPetAbilities[] = {
#include "game/local_hunter_pet_abilities_generated.inc"
};
/// 4.1900 the passive auras SpellMgr::LoadPetLevelupSpellMap teaches beside the abilities: the SkillLineAbility rows
/// (AcquireMethod LEARNED_ON_SKILL_LEARN) of a family's skill lines whose spell is one APPLY_AURA on the pet, learned
/// at the spell's SpellLevel and held as a passive (Pet::addSpell, PETSPELL_FAMILY). family 0 is every hunter family
/// (their second skill line, 270); aura / misc / amount are the client's EffectApplyAuraName, MiscValue and
/// BasePoints + 1.
///   19007 Tamed Pet Passive (DND): Felhunter (189): MOD_RESISTANCE +60 on the magic schools.
///   32233 Avoidance: the demons' skill lines (Imp 188, Felhunter 189, Voidwalker 204, Succubus 205, Doomguard 207,
///   Felguard 761); 65220 Avoidance: the hunter pets' 270. MOD_CREATURE_AOE_DAMAGE_AVOIDANCE -90 % on every school
///   (Unit::CalculateAOEDamageReduction of a creature's area or chain spell).
struct LocalPetLevelupPassive { uint32_t spell, family, level, aura; uint32_t misc; int32_t amount; };
inline constexpr LocalPetLevelupPassive kLocalPetLevelupPassives[] = {
    {19007, 15, 30, 22, 126, 60},
    {32233, 15, 60, 310, 127, -90}, {32233, 16, 60, 310, 127, -90}, {32233, 17, 60, 310, 127, -90},
    {32233, 19, 60, 310, 127, -90}, {32233, 23, 60, 310, 127, -90}, {32233, 29, 60, 310, 127, -90},
    {65220, 0, 60, 310, 127, -90},
};
/// 4.384 the active pet talents Player::LearnPetTalent teaches (family 0: no
/// family learns them by level), from Spell.dbc and spell_bonus_data:
/// kind 11 Taunt (ATTACK_ME + MOD_TAUNT 3 s), kind 12 Thunderstomp (nature
/// SCHOOL_DAMAGE at every enemy within 8 yd of the pet, 0.07 AP / 0.119658 SP),
/// kind 13 Last Stand (spell_hun_last_stand_pet: 53479 adds 30 % of its maximum
/// health for 20 s).
inline constexpr LocalHunterPetAbility kLocalPetTalentAbilities[] = {
    {53477,53477,0,0,11,0,0,0,180000,1500,0,0,500,2,1,0,0,3000,0,0,0,0,0,0,0,0,0},
    {53478,53478,0,0,13,30,30,0,360000,0,0,0,0,0,1,0,0,20000,0,0,0,0,53479,0,0,0,0},
    {63900,63900,0,0,12,3,5,20,10000,1500,70000,119658,0,1,8,0,0,0,0,0,0,0,0,0,800,0,0},
    // timed talent auras (dotIntervalMs the tick, low the amount):
    // kind 14 Lick Your Wounds (OBS_MOD_HEALTH 20 % of the pet's maximum health
    // a second for 5 s), kind 15 Roar of Recovery (OBS_MOD_POWER on the master:
    // 10 % of its maximum mana every 3 s for 9 s), kind 16 Call of the Wild
    // (MOD_ATTACK_POWER_PCT +10 % for 20 s), kind 17 Rabid (20 s; a landed melee
    // swing procs Rabid Power 53403 at 50 %: +5 % attack power a stack, five stacks).
    {53426,53426,0,0,14,20,20,0,180000,0,0,0,0,0,8,0,1000,5000,0,0,0,0,0,0,0,0,0},
    {53434,53434,0,0,16,10,10,0,300000,0,0,0,0,0,1,0,0,20000,0,0,0,0,0,0,0,0,0},
    {53401,53401,0,0,17,5,5,0,45000,0,0,0,0,0,1,0,0,20000,0,0,0,0,53403,0,0,0,0},
    {53517,53517,0,0,15,10,10,0,180000,0,0,0,0,0,8,0,3000,9000,0,0,0,0,0,0,0,0,0},
    // kind 40 Wolverine Bite: physical SCHOOL_DAMAGE 5 (no spell_bonus_data row), melee class, 10 s
    // cooldown, no focus; only within REACTIVE_WOLVERINE_BITE after the pet's critical hit on the target.
    {53508,53508,0,0,40,5,5,0,10000,1500,0,0,500,2,1,0,0,0,0,0,0,0,0,0,0,0,0},
    // kind 41 Carrion Feeder: spell_hun_pet_carrion_feeder - an enemy corpse within 5 yd, then 54045 on the pet
    // (OBS_MOD_HEALTH 20 % of its maximum health every 2 s for 10 s), 30 s cooldown.
    {54044,54044,0,0,41,20,20,0,30000,0,0,0,500,0,1,0,2000,10000,0,0,0,0,54045,0,0,0,0},
    // the last active pet talents. kind 42 Dash / Dive: MOD_INCREASE_SPEED +80 % on the pet for 16 s (30 focus,
    // 32 s). kind 43 Charge / Swoop: SPELL_EFFECT_CHARGE at an enemy 8-25 yd away (radiusCm the minimum), 53148's
    // MOD_ROOT on it for 1 s, and MOD_ATTACK_POWER_PCT +25 % on the pet for 4 s with one charge its next melee attack
    // spends (35 focus, 25 s). kind 44 Bullheaded: Spell::CheckCast's IMMUNE_TO_MOVEMENT_IMPAIRMENT_AND_LOSS_CONTROL
    // dispel, then 63896's MOD_DAMAGE_PERCENT_TAKEN -20 % for 12 s (3 min). kind 45 Roar of Sacrifice at an ally
    // within 40 yd (SpellInfoCorrections: SPLIT_DAMAGE_PCT 20 % of every school to the pet, and -100 % attacker critical
    // chance) for 12 s (1 min). kind 46 Intervene: CHARGE at a group member 8-25 yd away, whose next melee attack taken
    // goes to the pet (ADD_CASTER_HIT_TRIGGER 100 %, one charge, 10 s; 20 focus, 30 s).
    {61684,61684,0,0,42,80,80,30,32000,0,0,0,0,0,1,0,0,16000,0,0,0,0,0,0,0,0,0},
    {23145,23145,0,0,42,80,80,30,32000,0,0,0,0,0,1,0,0,16000,0,0,0,0,0,0,0,0,0},
    {61685,61685,0,0,43,25,25,35,25000,1500,0,0,2500,0,1,0,0,4000,0,0,0,0,53148,1000,800,0,0},
    {52825,52825,0,0,43,25,25,35,25000,1500,0,0,2500,0,1,0,0,4000,0,0,0,0,53148,1000,800,0,0},
    {53490,53490,0,0,44,20,20,0,180000,1500,0,0,0,0,1,0,0,12000,0,0,0,0,63896,0,0,0,0},
    {53480,53480,0,0,45,20,20,0,60000,0,0,0,4000,0,8,0,0,12000,0,0,0,0,0,0,0,0,0},
    {53476,53476,0,0,46,100,100,20,30000,0,0,0,2500,0,1,0,0,10000,0,0,0,0,0,0,800,0,0},
};
inline const LocalHunterPetAbility* localHunterPetAbility(uint32_t spell) {
    for (const auto& row : kLocalHunterPetAbilities) if (row.spell == spell) return &row;
    for (const auto& row : kLocalPetTalentAbilities) if (row.spell == spell) return &row;
    return nullptr;
}
/// spell_hun_generic_scaling (34902): 22 % of the owner's ranged attack power as
/// the pet's attack power and 45 % of its stamina (ten health a point).
/// 4.125 CalculateSPAmount: 12.87 % of the owner's ranged attack power.
inline constexpr float kLocalHunterPetSpellPowerPct = 12.87f;
inline constexpr uint32_t kLocalHunterPetApPct = 22, kLocalHunterPetStaminaPct = 45, kLocalHunterPetHealthPerStamina = 10;
/// Kill Command: 34026 makes the owner cast 34027 (ADD_PCT_MODIFIER +20 % damage
/// of the pet's specials a stack) and the pet hold 58914, three stacks each,
/// 30 s; every special the pet lands spends one stack of both.
inline constexpr uint32_t kLocalKillCommandSpell = 34026, kLocalKillCommandOwnerAura = 34027, kLocalKillCommandPetAura = 58914;
inline constexpr uint32_t kLocalKillCommandStacks = 3, kLocalKillCommandPctPerStack = 20, kLocalKillCommandMs = 30000;

inline constexpr uint32_t kLocalTameBeastSpell = 1515, kLocalTameCreatureSpell = 13481;
inline constexpr uint32_t kLocalCallPetSpell = 883, kLocalDismissPetSpell = 2641, kLocalRevivePetSpell = 982;
/// SPELL_AURA_ALLOW_TAME_PET_TYPE: Beast Mastery's talent (Player::CanTameExoticPets).
inline constexpr uint32_t kLocalBeastMasterySpell = 53270;
/// Guardian::InitStatsForLevel: `creature_ID = HUNTER_PET ? 1 : entry`.
inline constexpr uint32_t kLocalHunterPetStatsEntry = 1;
inline constexpr uint32_t kLocalHunterPetAttackMs = 2000; // BASE_ATTACK_TIME
inline constexpr uint32_t kLocalPetHappinessMax = 1050000, kLocalPetHappinessTamed = 166500;
inline constexpr uint32_t kLocalPetHappinessLevel = 333000; // HAPPINESS_LEVEL_SIZE
inline constexpr uint32_t kLocalPetHappinessIntervalMs = 7500, kLocalPetHappinessLoss = 670;
/// Creature::setDeathState's corpse delay (CORPSE_DECAY_NORMAL, 60 s) before
/// Pet::Update removes a hunter corpse NOT_IN_SLOT.
inline constexpr uint32_t kLocalHunterPetCorpseMs = 60000;

inline bool localHunterPet(const LocalRealmPet& pet) {
    return pet.kind == LocalPetKind::Controlled && pet.petType == 1;
}
/// Pet::GetHappinessState: 0 unhappy, 1 content, 2 happy.
inline unsigned localPetHappinessState(uint32_t happiness) {
    return happiness < kLocalPetHappinessLevel ? 0u : happiness >= kLocalPetHappinessLevel * 2 ? 2u : 1u;
}
inline uint32_t localPetHappinessDamagePct(uint32_t happiness) {
    static constexpr uint32_t pct[3] = {75, 100, 125};
    return pct[localPetHappinessState(happiness)];
}
/// Unit::CreateTamedPetFrom: the creature's level, at least five below the hunter's.
inline uint8_t localTamedPetLevel(uint8_t creatureLevel, uint8_t ownerLevel) {
    return uint8_t(creatureLevel + 5 < ownerLevel ? ownerLevel - 5 : creatureLevel);
}
/// Pet::LoseHappiness: one step, half again while the pet is in combat.
inline void localPetLoseHappiness(LocalRealmPet& pet, bool inCombat) {
    const uint32_t loss = inCombat ? uint32_t(float(kLocalPetHappinessLoss) * 1.5f) : kLocalPetHappinessLoss;
    pet.petHappiness = pet.petHappiness > loss ? pet.petHappiness - loss : 0;
}

}
