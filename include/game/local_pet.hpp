#pragma once
#include "game/local_gameplay.hpp"
#include "game/local_pet_action_bar.hpp"
#include "game/local_pet_spell_book.hpp"
#include "game/local_pet_spell_persistence.hpp"
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

// P03/D1: owned creatures as real combat-event producers and recipients.
//
// Reference: AzerothCore 9c416aaacb5537636abb13c80f55a88947838e33.
//   Unit.cpp::GetSpellModOwner            - a pet, guardian or totem resolves
//                                           spell modifiers through its owning
//                                           player; the owner is NOT the caster.
//   Unit.cpp::GetCharmerOrOwnerPlayerOrPlayerItself and Unit::Kill - reward,
//                                           experience and quest credit follow
//                                           the owner while the killing blow,
//                                           threat and proc events stay with
//                                           the creature that dealt them.
//   Pet.cpp::Regenerate                   - POWER_FOCUS adds 24 per regen tick.
//   Pet.h::PET_FOCUS_REGEN_INTERVAL       - that tick is 4 * IN_MILLISECONDS.
//   Pet.cpp::InitStatsForLevel            - a focus pet has a fixed pool of 100
//                                           and takes its owner's level.
//   SharedDefines.h::SPELL_EFFECT_SUMMON_PET (56) - the only summon effect this
//                                           package admits.
//
// CORRECTION : this comment previously said effect 28 could not be
// admitted because "the supplied client data does not carry" the
// SummonProperties record. It does. SummonProperties.dbc is present, 200
// records x 6 fields, and classifies 2,671 of 2,671 effect-28 slots with none
// unresolved (the source audit sections 0.2 and 1.1). Effect 28 is
// still not admitted here, for a different and real reason: of its 114
// player-castable slots, 98 are SUMMON_TYPE_TOTEM and the four
// SUMMON_CATEGORY_PET rows are finite-duration guardians routed through
// SummonGuardian, so they are P08's lifecycle and their classes' content, not
// this package's command bar (audit section 8.4).
//
// P07  adds commands and stances, per-level pet stat scaling from
// pet_levelstats and generated names; it still does not own stables, taming,
// feeding, autocast or revival, and P14 owns Hunter/Warlock class behaviour.
// See the source audit for what landed and what has zero producers.
namespace wowee::game {

enum class LocalPetKind : uint8_t {
    None = 0,
    /// UNIT_FLAG_PLAYER_CONTROLLED summon the owner steers and keeps.
    Controlled = 1,
    /// A summon with its own duration that the owner does not command.
    Guardian = 2,
    /// 3.82 a shaman's totem (Totem : Minion : TempSummon): one per summon
    /// slot 1-4, its own duration, no AI of its own for the passive totems of
    /// this build, never saved (a TempSummon is not), replicated like any
    /// owned creature.
    Totem = 3,
};

/// CommandStates, Unit.h:574-577. Exactly four; there is no COMMAND_MOVE_TO at
/// build 12340.
///
/// Only two of the four are ever a *stored* state, and that is the reference's
/// own shape rather than a simplification here. In
/// WorldSession::HandlePetActionHelper (PetHandler.cpp:162-304) only
/// COMMAND_STAY and COMMAND_FOLLOW call `charmInfo->SetCommandState`;
/// COMMAND_ATTACK sets the separate `SetIsCommandAttack(true)` flag and leaves
/// the command state alone, and COMMAND_ABANDON is the dismissal itself - on a
/// SUMMON_PET a death rather than an unsummon. That distinction is load-bearing:
/// PetAI::HandleReturnMovement (PetAI.cpp:561-610) branches on
/// `HasCommandState(COMMAND_STAY)` else COMMAND_FOLLOW, and `_stopAttack`
/// (:72-90) clears IsCommandAttack **without** touching the command state, so a
/// staying pet told to attack returns to its stay point when the victim is
/// gone - not to its owner. `LocalRealmPet::command` is therefore Stay or
/// Follow, and the attack order is `LocalRealmPet::commandAttack`.
enum class LocalPetCommand : uint8_t { Stay = 0, Follow = 1, Attack = 2, Abandon = 3 };
/// ReactStates, Unit.h:567-569.
enum class LocalPetReact : uint8_t { Passive = 0, Defensive = 1, Aggressive = 2 };
/// A fresh summon follows. Spell::EffectSummonPet only overrides the react
/// state when the *caster* is a creature (SpellEffects.cpp:3452-3459); for a
/// player cast it keeps the creature default, and Creature's own constructor
/// initialises m_reactState to REACT_AGGRESSIVE (Creature.cpp:263). Nothing in
/// the SUMMON_PET path changes it - Pet::LoadPetFromDB restores the SAVED one
/// (Pet.cpp:348), which is why the react state is persisted here, and the only
/// explicit override in Pet.cpp is the bloodworm's (:1371). Aggressive is also
/// exactly what this build's pet tick has always done unconditionally.
inline constexpr LocalPetCommand kLocalPetDefaultCommand = LocalPetCommand::Follow;
inline constexpr LocalPetReact kLocalPetDefaultReact = LocalPetReact::Aggressive;

/// Pet.cpp::Regenerate / Pet.h::PET_FOCUS_REGEN_INTERVAL.
inline constexpr uint32_t kLocalPetFocusRegenAmount = 24;
inline constexpr uint32_t kLocalPetFocusRegenIntervalMs = 4000;
/// Pet.cpp::InitStatsForLevel - focus pets carry a fixed pool.
inline constexpr uint32_t kLocalPetMaxFocus = 100;
/// Bounded authority roster. One controlled summon per owner, as the source
/// allows, plus room for short-lived guardians without unbounded growth.
/// 4.118 Army of the Dead's eight ghouls beside a Risen Ghoul and one more
/// guardian: ten an owner, thirty-two in the realm.
inline constexpr size_t kLocalMaxPets = 32;
inline constexpr size_t kLocalMaxGuardiansPerOwner = 10;
/// 3.82 totems are bounded apart from the pets: four summon slots per owner
/// (SUMMON_SLOT_TOTEM_FIRE..AIR) for as many owners as a realm hosts shamans.
inline constexpr size_t kLocalMaxTotemsPerOwner = 4;
inline constexpr size_t kLocalMaxTotems = 32;
/// Everything the owned-creature roster (and the LAN pet deck) may hold.
inline constexpr size_t kLocalMaxOwnedCreatures = kLocalMaxPets + kLocalMaxTotems;
/// The summon appears beside its owner and follows within this distance, and
/// is recalled when it can no longer reach them. Same eight yards every other
/// owner-scoped rule in this realm uses.
inline constexpr float kLocalPetFollowDistance = 8.0f;
inline constexpr float kLocalPetLeashDistance = 60.0f;
inline constexpr float kLocalPetMeleeRange = 4.0f;
/// PetAI::SelectNextTarget's aggressive-only arm passes MAX_AGGRO_RADIUS
/// (Unit.h:44, 45 yards) to Creature::SelectNearestTargetInAttackDistance,
/// which floors it at ATTACK_DISTANCE (ObjectDefines.h:25, 5 yards). 45 is
/// above that floor, so the floor never applies and the search radius is 45.
inline constexpr float kLocalPetAutoAcquireRange = 45.0f;

/// One owned creature. Deliberately separate from LocalRealmNpc: the spawn
/// refresher owns that list and would evict a summon on the next catalog query.
struct LocalRealmPet {
    uint64_t guid = 0, ownerGuid = 0, targetGuid = 0;
    /// Authority-only identity of this summon. A dismissed and re-summoned pet
    /// never receives a callback prepared for its predecessor.
    uint64_t summonEpoch = 0;
    uint32_t entry = 0, displayId = 0, mapId = 0, instanceId = 0;
    uint32_t summonSpellId = 0;
    // Authority-only durable identity, never derived from the Actor GUID.
    // Zero means an unbound legacy/standalone actor. The durable PetStable
    // owns persistence; the generic public LAN actor deck does not expose it.
    uint32_t petNumber = 0;
    uint32_t petExperience=0,petHappiness=0;
    uint8_t petType=4; // Source SUMMON0/HUNTER1;4 means unbound legacy/other.
    bool petWasRenamed=false;
    std::string petActionBar; // Durable source text; executable deck still separate.
    LocalPetActionBar loadedActionBar=localDefaultPetActionBar(); // Authority-only decoded buttons; not spell knowledge.
    LocalPetSpellBook spellBook; // Authority-only learned spell state, separate from buttons.
    std::vector<LocalPetSavedSpell> pendingSavedSpells; // Private restore staging, never public codec.
    LocalPetKind kind = LocalPetKind::None;
    uint8_t level = 1;
    uint32_t health = 0, maxHealth = 0;
    /// Mana for Effect56 SUMMON_PET; focus belongs to Hunter loading/taming,
    /// not to the creature type. 255 denotes a summon with no power bar.
    uint8_t resourceType = 255;
    uint32_t power = 0, maxPower = 0, powerRegenElapsedMs = 0;
    uint32_t attackPeriodMs = 2000;
    /// Guardian duration in milliseconds; zero is the indefinite controlled pet.
    uint32_t remainingMs = 0;
    float x = 0, y = 0, z = 0, orientation = 0, attackTimer = 0;
    bool dead = false;
    /// P07 . CharmInfo::GetCommandState and Creature::GetReactState, the
    /// two bytes SMSG_PET_SPELLS sends after the duration
    /// (Player::PetSpellInitialize, Player.cpp:9760-9765). Both are persisted
    /// and replicated, which is why this checkpoint bumps Save and LAN.
    LocalPetCommand command = kLocalPetDefaultCommand;
    LocalPetReact react = kLocalPetDefaultReact;
    /// CharmInfo::IsCommandAttack. Set by COMMAND_ATTACK, cleared by
    /// COMMAND_STAY, COMMAND_FOLLOW and PetAI::_stopAttack. It overrides the
    /// stance (an explicitly commanded pet attacks whatever its stance is) and
    /// it is what lets a staying pet chase the one victim it was pointed at.
    bool commandAttack = false;
    /// P03 : the Imp's learned Firebolt rank shares one persisted
    /// autocast preference. Learning a higher rank must not reset the toggle.
    /// Pet::addSpell maps ACT_DECIDE to ACT_DISABLED for autocastable spells;
    /// a new pet starts disabled. Ignored for creatures without Firebolt.
    bool fireboltAutocast = false;
    /// Where COMMAND_STAY pinned this summon. CharmInfo::SaveStayPosition /
    /// GetStayPosition - a staying pet holds the point it was told to hold,
    /// rather than drifting back to its owner.
    float stayX = 0, stayY = 0, stayZ = 0;
    std::string name;
    bool operator==(const LocalRealmPet&) const = default;
};

/// GUID space. Kept above the NPC prefix so a summon can never collide with a
/// spawn GUID, and outside the human/bot player range.
inline constexpr uint64_t kLocalPetGuidPrefix = 0xF140ULL << 48;

inline bool localPetGuid(uint64_t guid) { return (guid & (0xFFFFULL << 48)) == kLocalPetGuidPrefix; }

inline bool validLocalPet(const LocalRealmPet& pet) {
    if (!pet.guid || !localPetGuid(pet.guid) || !pet.ownerGuid || pet.guid == pet.ownerGuid) return false;
    if (pet.kind != LocalPetKind::Controlled && pet.kind != LocalPetKind::Guardian && pet.kind != LocalPetKind::Totem) return false;
    if (pet.petNumber && (pet.kind != LocalPetKind::Controlled || uint64_t(pet.petNumber) == pet.guid)) return false;
    if(pet.petType!=0&&pet.petType!=1&&pet.petType!=4)return false;
    if(pet.petActionBar.size()>65535)return false;
    if (!pet.entry || !pet.summonSpellId || !pet.level || pet.level > 80) return false;
    if (!pet.maxHealth || pet.health > pet.maxHealth) return false;
    if (pet.resourceType != 255 && pet.resourceType != 0 && pet.resourceType != 2) return false;
    if (pet.resourceType == 255 ? (pet.maxPower || pet.power) :
        (pet.power > pet.maxPower || (pet.resourceType == 2 && !pet.maxPower))) return false;
    if (pet.maxPower > 100000 || pet.powerRegenElapsedMs > kLocalPetFocusRegenIntervalMs) return false;
    if (pet.attackPeriodMs < 200 || pet.attackPeriodMs > 10000) return false;
    if (pet.kind == LocalPetKind::Controlled ? pet.remainingMs != 0 : (!pet.remainingMs || pet.remainingMs > 3600000)) return false;
    if (!std::isfinite(pet.x) || !std::isfinite(pet.y) || !std::isfinite(pet.z) || !std::isfinite(pet.orientation)) return false;
    if (!std::isfinite(pet.attackTimer) || pet.attackTimer < 0 || pet.attackTimer > 60) return false;
    if (pet.name.size() > 96) return false;
    // Only STAY and FOLLOW are command *states*: ATTACK is the separate
    // IsCommandAttack flag and ABANDON is the dismissal itself, so a persisted
    // or replicated pet carrying either is invalid rather than tolerated.
    if (pet.command != LocalPetCommand::Stay && pet.command != LocalPetCommand::Follow) return false;
    if (pet.react != LocalPetReact::Passive && pet.react != LocalPetReact::Defensive &&
        pet.react != LocalPetReact::Aggressive) return false;
    if (!std::isfinite(pet.stayX) || !std::isfinite(pet.stayY) || !std::isfinite(pet.stayZ)) return false;
    // A guardian is not commanded - HandlePetAction needs a CharmInfo, which
    // only a controlled minion has - so it keeps the defaults and no stay point.
    if (pet.kind != LocalPetKind::Controlled &&
        (pet.command != kLocalPetDefaultCommand || pet.commandAttack)) return false;
    // a totem neither moves, attacks nor carries a power bar here: its
    // AI (TotemAI) acts only for an active totem, and the passive ones of this
    // build cast their one creature spell on themselves at the summon.
    // Minion::InitStats makes it REACT_PASSIVE (TemporarySummon.cpp:369).
    if (pet.kind == LocalPetKind::Totem &&
        (pet.targetGuid || pet.resourceType != 255 || pet.react != LocalPetReact::Passive || pet.fireboltAutocast)) return false;
    // An attack order without a victim is not a state the reference can be in:
    // _stopAttack clears the flag on the same pass that clears the target.
    if (pet.commandAttack && !pet.targetGuid) return false;
    // A pet that is not staying carries no stay point. The converse is NOT
    // asserted: a pet told to stay at the world origin is legal, and a fixture
    // that works at (0,0,0) must not become invalid for saying so.
    if (pet.command != LocalPetCommand::Stay && (pet.stayX || pet.stayY || pet.stayZ)) return false;
    return true;
}

/// PetAI::UpdateAI's target-acquisition gate, reduced to the three stances.
/// REACT_AGGRESSIVE auto-selects; REACT_PASSIVE acquires from none of the four
/// routes, every one of which opens with `if (HasReactState(REACT_PASSIVE))
/// return;` (PetAI.cpp:197-213, 452-510, 832-845); REACT_DEFENSIVE acquires
/// only through AttackedBy / OwnerAttackedBy / OwnerAttacked, never by looking
/// for something to fight.
inline bool localPetAutoAcquires(const LocalRealmPet& pet) {
    return pet.react == LocalPetReact::Aggressive;
}
inline bool localPetDefendsOwner(const LocalRealmPet& pet) {
    return pet.react != LocalPetReact::Passive;
}
/// COMMAND_STAY: the pet does not leave its stay point, and only swings at a
/// victim that walked into melee range unless it was explicitly commanded to
/// attack (PetAI.cpp:186-192).
inline bool localPetHoldsPosition(const LocalRealmPet& pet) {
    return pet.command == LocalPetCommand::Stay;
}
/// PetAI::_stopAttack -> ClearCharmInfoFlags (PetAI.cpp:72-90, 816-831): the
/// attack order goes with the victim, and the command state does NOT, so the
/// pet returns to whichever of stay or follow it was holding.
inline void localPetStopAttack(LocalRealmPet& pet) {
    pet.targetGuid = 0;
    pet.commandAttack = false;
}

/// Pet.cpp::Regenerate. Advances the source interval and returns the focus
/// actually added, so the caller can report a real resource event or nothing.
/// Combat does not suspend focus regeneration in the reference.
/// 4.793 `regenPct`: the pet's MOD_POWER_REGEN_PERCENT of focus (Bestial Discipline), a multiplier on the 24.
inline uint32_t localPetRegenerate(LocalRealmPet& pet, uint32_t elapsedMs, int32_t regenPct = 0) {
    if (pet.dead || pet.resourceType != 2 || !pet.maxPower) return 0;
    pet.powerRegenElapsedMs += std::min(elapsedMs, kLocalPetFocusRegenIntervalMs);
    if (pet.powerRegenElapsedMs < kLocalPetFocusRegenIntervalMs) return 0;
    pet.powerRegenElapsedMs -= kLocalPetFocusRegenIntervalMs;
    const auto before = pet.power;
    pet.power = std::min(pet.maxPower, pet.power + uint32_t(std::max<int64_t>(0, int64_t(kLocalPetFocusRegenAmount) * (100 + regenPct) / 100)));
    return pet.power - before;
}

/// The recipient half of an owner's energize proc. Returns what was actually
/// granted; a full bar, a dead summon or a mismatched power system grants none.
inline uint32_t localPetRestorePower(LocalRealmPet& pet, uint8_t resourceType, uint32_t amount) {
    if (pet.dead || !pet.maxPower || pet.resourceType != resourceType || !amount) return 0;
    const auto before = pet.power;
    pet.power = uint32_t(std::min(uint64_t(pet.maxPower), uint64_t(before) + amount));
    return pet.power - before;
}

/// Unit::GetCharmerOrOwnerPlayerOrPlayerItself and Unit::GetSpellModOwner both
/// resolve to this player for an owned creature. It is the player that receives
/// experience, quest credit and the loot tag for the summon's killing blow, and
/// the one whose modifiers apply to the summon's own effects. It is NEVER the
/// source or target of the summon's combat events.
inline LocalRealmPlayer* localPetOwner(const LocalRealmPet& pet,
                                       const std::vector<LocalRealmPlayer*>& players) {
    for (auto* p : players)
        if (p && p->guid == pet.ownerGuid && p->mapId == pet.mapId && p->instanceId == pet.instanceId)
            return p;
    return nullptr;
}

/// Whether this summon is still allowed to exist for its owner. Travel, death,
/// logout and a lost owner all retire it immediately rather than at the next
/// catalog refresh.
inline bool localPetOwnerEligible(const LocalRealmPet& pet, const LocalRealmPlayer* owner) {
    return owner && !owner->dead && owner->health && owner->mapId == pet.mapId &&
           owner->instanceId == pet.instanceId && !owner->flight.active;
}

/// Whether a decoded spell is the reviewed controlled-summon profile.
inline bool validLocalSummonPet(const LocalSpellDefinition& d) {
    if (!d.summonPetEntry) return d.summonPetKind == 0 && d.summonPetEffectSlot == 255 && !d.summonPetDurationMs;
    // a timed guardian (Spell::SummonGuardian) beside the controlled pet.
    const bool guardian = d.summonPetKind == uint8_t(LocalPetKind::Guardian) && d.summonPetDurationMs &&
                          d.summonPetDurationMs <= 3600000 && int(d.summonGuardianAtTarget) + int(d.summonGuardianAtCaster) + int(d.summonGuardianAtDest) == 1; // 4.1901
    return (guardian || (d.summonPetKind == uint8_t(LocalPetKind::Controlled) && !d.summonPetDurationMs && !d.summonGuardianAtTarget && !d.summonGuardianAtCaster && !d.summonGuardianAtDest)) &&
           // an item proc's triggered guardian at the holder (Call of Eskhandar's 22649) is cast triggered; P13 or at a
           // missile's landing point (the Pumpkin Soldier 50062).
           d.summonPetEffectSlot < 3 && d.clientSpell && !d.passive && (!d.triggeredOnly || (guardian && d.itemSpell && (d.summonGuardianAtCaster || d.summonGuardianAtDest))) &&
           !d.damage && !d.heal && !d.periodicDamage && !d.periodicHeal && !d.buffHealth &&
           !d.buffArmor && !d.buffAbsorb && !d.manaPer5 && !d.manaPerAbsorbMilli &&
           !d.formId && !d.comboProfile && !d.meleeSpecialProfile && !d.stormstrikeProfile &&
           !d.wardProfile && !d.arcaneBlastProfile && !d.clearcastingProfile &&
           d.proc.effect == LocalProcEffect::None && d.secondaryProc.effect == LocalProcEffect::None;
}

/// 4.111 Shadowfiend (NPC_SHADOWFIEND, PetDefines.h): Guardian::
/// InitStatsForLevel's own weapon damage for it, and the creature's
/// creature_template_addon passive Mana Leech (28305: spell_pri_mana_leech
/// casts 34650, ENERGIZE_PCT of the owner's mana, on each of its melee hits).
inline constexpr uint32_t kLocalShadowfiendEntry = 19668;
inline constexpr uint32_t kLocalShadowfiendManaLeechPct = 5;

/// 4.338 Force of Nature (33831): NPC_TREANT (creature_template 1964, model
/// 18922, combat reach 1.5, BaseAttackTime 2000) has no pet_levelstats row, so
/// Guardian::InitStatsForLevel's NPC_TREANT arm sets health 30 + 30 x level
/// and weapon damage level x 2.5 -/+ level; spell_dru_treant_scaling's
/// MOD_ATTACK_POWER is 105 % of the owner's nature spell power. SummonProperties
/// 1562 is one of Spell::EffectSummonType's numSummons rows (damage: three),
/// and Spell::SummonGuardian scatters more than one guardian within 5 yd of the
/// destination (GetRandomPoint).
inline constexpr uint32_t kLocalForceOfNatureSpell = 33831;
inline constexpr uint32_t kLocalTreantEntry = 1964, kLocalTreantDisplayId = 18922, kLocalTreantAttackMs = 2000;
inline constexpr float kLocalTreantCombatReach = 1.5f;
inline constexpr uint32_t kLocalTreantNatureApPct = 105;
inline constexpr float kLocalGuardianScatterRadius = 5.f;

/// 4.339 Feral Spirit (51533): two of NPC_FERAL_SPIRIT (creature_template 29264:
/// model 21114, combat reach 1.5, BaseAttackTime 1500, unit class 1,
/// expansion 2, HealthModifier 1, no pet_levelstats row) at
/// TARGET_DEST_CASTER_FRONT (the effect radius ahead), SummonProperties 1161 a
/// numSummons row. Guardian::InitStatsForLevel takes CreatureBaseStats(level,
/// class 1).BaseHealth[2] and its NPC_FERAL_SPIRIT arm level x 4 -/+ level;
/// spell_sha_feral_spirit_scaling adds 30 % of the owner's stamina (ten health
/// a point, Guardian::UpdateMaxHealth) and 30 % of its attack power, plus Glyph
/// of Feral Spirit's amount. Spirit Hunt (58877, PROC_FLAG_DONE_MELEE_AUTO_ATTACK
/// at 100 %): spell_sha_spirit_hunt casts 58879 with 150 % of the damage at
/// the owner and at the wolf. The treant's scaling inherits 30 % of the
/// owner's stamina as well (spell_dru_treant_scaling).
/// 4.340 Summon Gargoyle (49206): one Ebon Gargoyle (creature_template 27829,
/// model 7534 - the first of its three creature_template_model rows -, combat
/// reach 1.5, no pet_levelstats row: Guardian::InitStatsForLevel's arm sets
/// health 28 + 30 x level and mana 28 + 10 x level) at TARGET_DEST_CASTER_FRONT_LEFT
/// (15 yd), its victim the spell's explicit enemy (EFFECT_1's marker aura).
/// npc_pet_dk_ebon_gargoyle: REACT_PASSIVE; every 400 ms, from 2 s on, at an
/// 80 % chance, it casts Gargoyle Strike (51963: 2 s cast, 40 yd, nature
/// SCHOOL_DAMAGE 51-69, spell_pet_dk_gargoyle_strike adds 3 a level above 60;
/// spell_bonus_data 0.453) while chasing to 40 yd; a lost victim is replaced by
/// the owner's selection; after 32 s it flies off and despawns at 36 s.
/// spell_dk_pet_scaling gives it 75 % of the owner's attack power as spell
/// power and 30 % of its stamina.
/// 4.823 NPC_BLOODWORM (creature_template 28017: model 15983, BaseAttackTime 2000,
/// no pet_levelstats row): Guardian::InitStatsForLevel's arm sets 4 x petlevel
/// health and petlevel - 30 -/+ petlevel / 4 weapon damage plus 0.6 % of the
/// owner's attack power.
inline constexpr uint32_t kLocalBloodwormEntry = 28017, kLocalBloodwormDisplayId = 15983, kLocalBloodwormAttackMs = 2000;
inline constexpr uint32_t kLocalSummonGargoyleSpell = 49206, kLocalGargoyleEntry = 27829, kLocalGargoyleDisplayId = 7534;
inline constexpr float kLocalGargoyleCombatReach = 1.5f, kLocalGargoyleStrikeRange = 40.f, kLocalGargoyleStrikeCoefficient = 0.453f;
inline constexpr uint32_t kLocalGargoyleStrikeSpell = 51963, kLocalGargoyleStrikeCastMs = 2000, kLocalGargoyleStrikeMin = 51, kLocalGargoyleStrikeMax = 69;
/// 4.1902 the item guardians whose creature carries its own AI (AzerothCore creature_template ScriptName / SmartAI):
/// npc_pet_gen_valkyr_guardian (Nibelung's Val'kyr Guardian 38391 / Protector 38392) - REACT_DEFENSIVE, never swings, and
/// DoSpellAttackIfReady(creature_template_spell 0) on each attack timer: Smite 71841 / 71842, whose
/// spell_pet_gen_valkyr_guardian_smite heals the Val'kyr itself for 25 % of the damage the Smite dealt; the Vengeful
/// Unyielding Knight 20117's SmartAI (Blade / Rod of the Unyielding's 38162): SMART_EVENT_JUST_SUMMONED ->
/// SMART_ACTION_FORCE_DESPAWN 15000 ms, otherwise the guardian's default AI.
/// P4 / P13 an endless guardian whose own AI ends it (SpellDuration -1: Spell::EffectSummonType hands -1 to
/// Map::SummonCreature, TempSummon::InitStats keeps it as the uint32 timer - no end of its own): Shahram 10718 (Blackblade
/// of Shahram's chance-on-hit 16602, SummonProperties 61 SUMMON_CATEGORY_ALLY / SUMMON_TYPE_GUARDIAN) - smart_scripts
/// 10718: SMART_EVENT_UPDATE 1000 ms (no repeat) -> SMART_ACTION_FORCE_DESPAWN 20000 ms, follow its owner, and
/// SMART_ACTION_RANDOM_CALL_TIMED_ACTIONLIST of 1071800-1071805, each one SMART_ACTION_CAST at itself: Curse 16597,
/// Might 16600, Fist 16601, Blessing 16599, Will 16598 or Flames of Shahram 16596. `endless` admits the -1 duration,
/// `castAtMs` is the cast's time after the summon, `randomSpells` the list one is chosen from.
struct LocalItemGuardianScript { uint32_t entry, spell; uint8_t casterHealPct; uint32_t despawnMs; bool endless = false;
    uint32_t castAtMs = 0; uint32_t randomSpells[6] = {}; };
inline constexpr LocalItemGuardianScript kLocalItemGuardianScripts[] = {
    {38391, 71841, 25, 0}, {38392, 71842, 25, 0}, {20117, 0, 0, 15000},
    {10718, 0, 0, 21000, true, 1000, {16597, 16600, 16601, 16599, 16598, 16596}},
    // P13 Snufflenose Gopher 4781 (Summon Snufflenose 6918, the Snufflenose Command Stick 5880; SummonProperties 61 ALLY / GUARDIAN,
    // SpellDuration -1): smart_scripts 4781 - JUST_SUMMONED say line 0 and follow the summoner; no despawn of its own, so it stays until
    // its owner is gone. GERATEN: the lifetime (AzerothCore keeps the endless guardian until the owner logs out, dies or summons another
    // pet; the realm has no such hook here) is capped at the importer's one hour.
    {4781, 0, 0, 3600000, true, 0, {}}};
inline const LocalItemGuardianScript* localItemGuardianScript(uint32_t entry) {
    for (const auto& row : kLocalItemGuardianScripts) if (row.entry == entry) return &row;
    return nullptr;
}
/// The guardian script whose random list names this spell (the children the import decodes as item-triggered casts).
inline const LocalItemGuardianScript* localItemGuardianScriptOfCast(uint32_t spell) {
    for (const auto& row : kLocalItemGuardianScripts) for (const auto s : row.randomSpells) if (s && s == spell) return &row;
    return nullptr;
}
/// 4.1902 Spell::EffectSummonType's numSummons: the SummonProperties rows whose effect value is the count
/// (AzerothCore's MiscValueB list); every other row summons one.
inline bool localSummonPropertiesCountFromValue(uint32_t props) {
    for (const uint32_t id : {64u, 61u, 1101u, 66u, 648u, 2301u, 1061u, 1261u, 629u, 181u, 715u, 1562u, 833u, 1161u, 713u})
        if (id == props) return true;
    return false;
}
inline constexpr uint32_t kLocalGargoyleLifeMs = 36000, kLocalGargoyleFlyAwayMs = 4000, kLocalGargoyleDecisionMs = 400, kLocalGargoyleInitialCastMs = 2000;
inline constexpr uint32_t kLocalGargoyleApSpellPowerPct = 75;
inline constexpr float kLocalGargoyleSummonDistance = 15.f;

/// 4.346 Hungering Cold: 49203's DUMMY starts its spell_scripts row
/// (SCRIPT_COMMAND_CAST_SPELL 51209, triggered, target to source - the caster at
/// itself); 51209's spell_linked_spell (type 1, on hit) adds Frost Fever 55095.
// Mirror Image (npc_pet_mage_mirror_image, CasterAI over creature_template_spell
// 59638 Frostbolt and 59637 Fire Blast; spell_mage_pet_scaling: 33 % of the mage's
// frost spell power; spell_bonus_data 0.3 / 0.15).
// Snake Trap (npc_pet_hunter_snake_trap): NPC_VIPER / NPC_VENOMOUS_SNAKE, their
// poisons (34657 Deadly Poison Passive: 50 % on a landed swing, 34655 15 every 2 s
// for 8 s; the viper's 33 % every 3 s of 25810 Mind-numbing or 30981 Crippling).
inline constexpr uint32_t kLocalSoulLinkSpell = 19028, kLocalSoulLinkPetAura = 25228; // 4.357
inline constexpr uint32_t kLocalDemonicEmpowermentSpell = 47193, kLocalDemonicEmpowermentVoidwalker = 54443,
    kLocalDemonicEmpowermentFelguard = 54508, kLocalDemonicEmpowermentImp = 54444; // 4.358
inline constexpr uint32_t kLocalFlareIntervalMs = 500; // 4.356 Aura::UpdateTargetMap's interval (Flare)
// Eyes of the Beast and Glyph of Possessed Strength (+50 to its third effect, MOD_DAMAGE_PERCENT_DONE);
// Glyph of Snake Trap (56849, npc_pet_hunter_snake_trap: 62915's -89 % area damage taken).
inline constexpr uint32_t kLocalEyesOfTheBeastSpell = 1002, kLocalGlyphOfPossessedStrength = 57900, kLocalGlyphOfSnakeTrap = 56849;
inline constexpr int32_t kLocalPossessedStrengthPct = 50;
inline constexpr uint32_t kLocalSnakeTrapSummonSpell = 57879, kLocalViperEntry = 19921, kLocalVenomousSnakeEntry = 19833,
    kLocalSnakeDeadlyPoisonSpell = 34655, kLocalSnakeMindNumbingSpell = 25810, kLocalSnakeCripplingSpell = 30981;
inline constexpr uint32_t kLocalMirrorImageSpell = 55342, kLocalMirrorImageTrigger = 58832, kLocalMirrorImageEntry = 31216,
    kLocalMirrorImageFrostbolt = 59638, kLocalMirrorImageFireBlast = 59637;
// Eye of Kilrogg: creature 4277 (speed_run 1.42857 of 7 yd/s) puppet-summoned by 126.
inline constexpr uint32_t kLocalEyeOfKilroggEntry = 4277;
inline constexpr uint32_t kLocalDancingRuneWeaponSpell = 49028, kLocalDancingRuneWeaponEntry = 27893; // 4.381
inline constexpr float kLocalEyeOfKilroggSpeed = 7.0f * 1.42857f;
inline constexpr uint32_t kLocalWaterElementalSpell = 31687, kLocalWaterElementalSummon = 70907, kLocalWaterElementalEntry = 510,
    kLocalWaterboltSpell = 31707; // 4.359
inline constexpr uint32_t kLocalNitroBootsSpell = 55004, kLocalNitroBootsSuccess = 54861, kLocalFlexweaveParachute = 55001; // 4.362
inline constexpr uint32_t kLocalEmpSpell = 54735, kLocalEmpDummySpell = 54773; // 4.363
inline constexpr uint32_t kLocalPathOfFrostSpell = 3714; // 4.353
inline constexpr uint32_t kLocalSealOfCommandSpell = 20375, kLocalSealOfCommandStrike = 20424, kLocalJudgementOfCommandSpell = 20425, kLocalSealOfCommandUnleashed = 20467; // 4.352
inline constexpr uint32_t kLocalGhoulFrenzySpell = 63560; // 4.351
inline constexpr uint32_t kLocalBeaconOfLightSpell = 53563, kLocalLightsBeaconSpell = 53651, kLocalBeaconHolyLightSpell = 53652, kLocalBeaconFlashSpell = 53653, kLocalBeaconHolyShockSpell = 53654; // 4.350
inline constexpr uint32_t kLocalAuraMasterySpell = 31821, kLocalAuraMasteryImmuneSpell = 64364, kLocalConcentrationAuraSpell = 19746; // 4.349
inline constexpr uint32_t kLocalKillingSpreeSpell = 51690, kLocalKillingSpreeBuffSpell = 61851, kLocalKillingSpreeStrikeSpell = 57841, kLocalKillingSpreeOffStrikeSpell = 57842, kLocalKillingSpreeTeleportSpell = 57840; // 4.348
inline constexpr uint32_t kLocalHungeringColdSpell = 49203, kLocalHungeringColdFreezeSpell = 51209, kLocalHungeringColdFeverSpell = 55095;
/// 4.345 Hammer of the Righteous (Spell::EffectSchoolDMG's paladin arm).
inline constexpr uint32_t kLocalHammerOfTheRighteousSpell = 53595;
/// 4.344 Chimera Shot (spell_hun_chimera_shot) and the three spells its script casts.
inline constexpr uint32_t kLocalChimeraShotSpell = 53209, kLocalChimeraSerpentSpell = 53353, kLocalChimeraViperSpell = 53358,
    kLocalChimeraScorpidSpell = 53359, kLocalChimeraScorpidCooldownMs = 60000;
/// 4.343 Vigilance (spell_warr_vigilance), its proc (50725: the warrior's Taunt
/// cooldown removed), the redirect (59665) and Glyph of Vigilance.
inline constexpr uint32_t kLocalVigilanceSpell = 50720, kLocalVigilanceProcSpell = 50725, kLocalVigilanceRedirectSpell = 59665,
    kLocalGlyphOfVigilanceSpell = 63326, kLocalWarriorTauntSpell = 355;
/// 4.342 Focus Magic and its proc (spell_mage_focus_magic).
inline constexpr uint32_t kLocalFocusMagicSpell = 54646, kLocalFocusMagicProcSpell = 54648;
/// 4.341 Anti-Magic Zone, its creature and the zone's aura (local_pet_import.hpp).
inline constexpr uint32_t kLocalAntiMagicZoneSpell = 51052, kLocalAntiMagicZoneEntry = 28306, kLocalAntiMagicZoneAuraSpell = 50461;

inline constexpr uint32_t kLocalFeralSpiritSpell = 51533;
inline constexpr uint32_t kLocalSpiritWolfEntry = 29264, kLocalSpiritWolfDisplayId = 21114, kLocalSpiritWolfAttackMs = 1500;
inline constexpr float kLocalSpiritWolfCombatReach = 1.5f;
inline constexpr uint32_t kLocalSpiritWolfApPct = 30, kLocalGuardianStaminaPct = 30;
inline constexpr uint32_t kLocalGlyphOfFeralSpiritSpell = 63271;
/// 4.839 Glyph of Felguard: spell_warl_generic_scaling's CalculateAPAmount adds its amount's percentage of the felguard's attack power.
inline constexpr uint32_t kLocalGlyphOfFelguardSpell = 56246;
/// 4.840 Glyph of Felhunter: Spell::EffectDispel's Devour Magic arm also heals the owner (19658).
inline constexpr uint32_t kLocalGlyphOfFelhunterSpell = 56249;
inline constexpr uint32_t kLocalSpiritHuntHealSpell = 58879, kLocalSpiritHuntPct = 150;
inline constexpr uint32_t kLocalClassOneBaseHealth2[31] = { // creature_classlevelstats class 1 basehp2, levels 50..80
    1, 1, 1, 1, 1, 5228, 5398, 5568, 5742, 1, 1, 1, 1, 1, 1, 1, 1, 1, 6986, 7984, 8982, 9291, 9610, 9940, 10282, 10635, 11001, 11379, 11770, 12175, 12600};
inline uint32_t localSpiritWolfBaseHealth(uint32_t level) {
    if (level < 50) level = 50;
    if (level > 80) level = 80;
    return kLocalClassOneBaseHealth2[level - 50];
}

/// 4.117 Raise Dead (spell_dk_raise_dead): the Risen Ghoul (NPC_RISEN_GHOUL)
/// as Spell::SummonGuardian of 46585 makes it, and Guardian::InitStatsForLevel's
/// arm for it (Pet.cpp): full energy, SPELL_RISEN_GHOUL_SELF_STUN, the DK pet
/// scaling auras (spell_dk_pet_scaling: 70 % of the owner's strength and 30 %
/// of its stamina, Glyph of the Ghoul's amount added to both), attack power
/// 589 + strength + agility (Guardian::UpdateAttackPowerAndDamage), ten health
/// per stamina point above the base (Guardian::UpdateMaxHealth), and CombatAI
/// over its creature_template_spell: Claw, Huddle, Gnaw.
inline constexpr uint32_t kLocalRisenGhoulEntry = 26125;
inline constexpr uint32_t kLocalRaiseDeadSpell = 46584;
inline constexpr uint32_t kLocalRaiseAllySpell = 61999;     // 4.1110 spell_dk_raise_ally
inline constexpr uint32_t kLocalRaiseAllyGhoulEntry = 30230; // 46619's possessed Risen Ally
inline constexpr uint32_t kLocalRaiseAllyClawSpell = 62225; // 4.1111 creature_template_spell 30230 slot 0
inline constexpr float kLocalRaiseAllyGhoulSpeed = 7.0f;     // its run (speed_run 1, the 7 yd/s base)
inline constexpr uint32_t kLocalGhoulSelfStunSpell = 47466, kLocalGhoulSelfStunMs = 4500;
inline constexpr uint32_t kLocalGhoulClawSpell = 47468, kLocalGhoulHuddleSpell = 47484, kLocalGhoulGnawSpell = 47481;
inline constexpr uint32_t kLocalGlyphOfTheGhoulSpell = 58686;
inline constexpr uint32_t kLocalGhoulBaseAttackPower = 589, kLocalGhoulStrengthPct = 70, kLocalGhoulStaminaPct = 30;
inline constexpr uint32_t kLocalGhoulMaxEnergy = 100, kLocalGhoulEnergyPerTick = 20, kLocalGhoulRegenMs = 2000;

/// 4.118 Army of the Dead (42650): the Army of the Dead Ghoul (NPC_ARMY_OF_THE_DEAD,
/// creature_template 24207: display 26079, combat reach 1.5, unit class 4,
/// expansion 2, HealthModifier 0.301265) has no pet_levelstats row, so
/// Guardian::InitStatsForLevel takes CreatureBaseStats(level, class 4).
/// BaseHealth[2] x min(1, HealthModifier), armor level x 50, weapon damage
/// level -/+ level / 4 and the fake create stats (strength 22: AP 2 x 22 - 20);
/// spell_dk_army_of_the_dead_passive adds 6.5 % of the owner's attack power
/// and 20 % of its maximum health; its creature_template_addon aura 43264
/// casts the taunt 43263 every second (ATTACK_ME and 1100 threat at the
/// enemies within 15 yd).
inline constexpr uint32_t kLocalArmyGhoulEntry = 24207, kLocalArmyGhoulDisplayId = 26079;
inline constexpr float kLocalArmyGhoulCombatReach = 1.5f, kLocalArmyGhoulHealthModifier = 0.301265f;
inline constexpr uint32_t kLocalArmyGhoulCreateStrength = 22;
inline constexpr uint32_t kLocalArmyGhoulBaseHealth[26] = { // creature_classlevelstats class 4 basehp2, levels 55..80
    5228, 5398, 5568, 5742, 1, 1, 1, 1, 1, 1, 1, 1, 1, 6986, 7984, 8982, 9291, 9610, 9940, 10282, 10635, 11001, 11379, 11770, 12175, 12600};
inline uint32_t localArmyGhoulBaseHealth(uint32_t level) {
    if (level < 55) level = 55;
    if (level > 80) level = 80;
    return std::max<uint32_t>(1, uint32_t(float(kLocalArmyGhoulBaseHealth[level - 55]) * kLocalArmyGhoulHealthModifier));
}
inline constexpr uint32_t kLocalArmyGhoulTauntSpell = 43263, kLocalArmyGhoulTauntThreat = 1100, kLocalArmyGhoulTauntIntervalMs = 1000;
inline constexpr float kLocalArmyGhoulTauntRadius = 15.f;
/// 4.121 spell_dk_ghoul_explode (47496): the ghoul's shadow damage of EFFECT_2's
/// 25 % of its maximum health at the enemies within 5 yd, then its suicide (43999).
inline constexpr uint32_t kLocalGhoulExplodeSpell = 47496, kLocalGhoulExplodeHealthPct = 25;
inline constexpr float kLocalGhoulExplodeRadius = 5.f;

/// 3.82 how many of the roster's creatures are of a kind (the pets and the
/// totems are bounded apart).
inline size_t localTotemCount(const std::vector<LocalRealmPet>& pets) {
    return size_t(std::count_if(pets.begin(), pets.end(), [](const auto& v) { return v.kind == LocalPetKind::Totem; }));
}
inline bool validLocalPets(const std::vector<LocalRealmPet>& pets) {
    if (pets.size() > kLocalMaxOwnedCreatures) return false;
    const auto totems = localTotemCount(pets);
    if (totems > kLocalMaxTotems || pets.size() - totems > kLocalMaxPets) return false;
    for (size_t i = 0; i < pets.size(); ++i) {
        if (!validLocalPet(pets[i])) return false;
        for (size_t j = 0; j < i; ++j)
            if (pets[i].guid == pets[j].guid ||
                (pets[i].petNumber && pets[i].petNumber == pets[j].petNumber)) return false;
        size_t controlled = 0, guardians = 0, owned = 0;
        for (const auto& other : pets)
            if (other.ownerGuid == pets[i].ownerGuid)
                (other.kind == LocalPetKind::Controlled ? controlled : other.kind == LocalPetKind::Totem ? owned : guardians)++;
        if (controlled > 1 || guardians > kLocalMaxGuardiansPerOwner || owned > kLocalMaxTotemsPerOwner) return false;
    }
    return true;
}
}
