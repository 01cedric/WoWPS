#pragma once
// Optional single-player rebalancing "in the style of Wrathnilla 2.1" (Solo-Balance). Not AzerothCore behaviour:
// every rule here is off unless the player turns the master switch on, and the realm only ever hands a switched-on
// value to its gameplay in LocalRealmState::SinglePlayer (LocalRealm::Impl::effectiveSoloBalance). A LAN host - with
// or without guests - and every LAN guest keep AzerothCore 4e80596 exactly.
//
// Wrathnilla is closed source; nothing of it is copied. The only Wrathnilla numbers used are its published rates:
// profession skill-ups x5, eleven primary professions and an experience rate of 0.82. They are applied through the
// AzerothCore worldserver.conf semantics those rates are published as (SkillGain.Crafting / .Gathering / .Weapon /
// .Defense = 5: Player::UpdateSkillPro / UpdateSkill raise the skill by `step` points, capped at its maximum;
// MaxPrimaryTradeSkill = 11: Player::SetFreePrimaryProfessions; Rate.XP.Kill / .Quest / .Explore = 0.82:
// Acore::XP::Gain, Player::CalculateQuestRewardXP, Player::CheckAreaExploreAndOutdoor). Every other number below is
// this realm's own and says so.
#include <cstdint>
#include <algorithm>
#include <cmath>

namespace wowee::game {

struct LocalSoloBalance {
    bool enabled = false;            // the master switch "Solo-Balance (Wrathnilla-Stil)"
    bool companionScaling = false;   // 1. normal creatures hit harder and last longer against a solo player with a pet
    bool dangerousOverworld = false; // 2. now and then an idle hostile creature nearby comes for the solo player
    bool professionRates = false;    // 3a. SkillGain.Crafting / .Gathering / .Weapon / .Defense = 5
    bool manyProfessions = false;    // 3b. MaxPrimaryTradeSkill = 11
    bool reducedXp = false;          // 3c. Rate.XP.Kill / .Quest / .Explore = 0.82 (off: 1.0)
    bool instanceScaling = false;    // 4. every hostile creature of a dungeon or raid the solo player is in, sized for one
    /// The single-player realm's own character, set by the realm and never by a setting: the one character these rules
    /// serve. Zero (a LAN session, a guest, a realm not started single-player) switches every rule off.
    uint64_t player = 0;
    bool operator==(const LocalSoloBalance&) const = default;
    bool active() const { return enabled && player != 0; }
    bool scaling() const { return active() && companionScaling; }
    bool danger() const { return active() && dangerousOverworld; }
    bool instances() const { return active() && instanceScaling; }
};

// --- Published Wrathnilla rates (AzerothCore config semantics) --------------------------------------------------------
inline constexpr uint16_t kLocalSoloSkillGain = 5;          // SkillGain.* = 5 (published)
inline constexpr uint16_t kLocalSoloMaxPrimaryProfessions = 11; // MaxPrimaryTradeSkill = 11 (published)
inline constexpr float kLocalSoloXpRate = 0.82f;            // Rate.XP.Kill / .Quest / .Explore = 0.82 (published)

// --- Companion scaling (own values, Wrathnilla publishes none) ---------------------------------------------------------
inline constexpr uint32_t kLocalSoloDamagePct = 150;        // own value, Wrathnilla publishes none: damage x1.5
inline constexpr uint32_t kLocalSoloHealthPct = 115;        // own value, Wrathnilla publishes none: max health x1.15
/// How near the solo player a creature must stand to be scaled: the 100 yd open-world visibility distance
/// Creature::CanCreatureAttack uses (own choice of radius, Wrathnilla publishes none).
inline constexpr float kLocalSoloScaleRange = 100.f;

// --- Dangerous overworld (the option's specified parameters; own values, Wrathnilla publishes none) -------------------
inline constexpr uint32_t kLocalDangerMinMs = 60000, kLocalDangerMaxMs = 180000; // a pull every 1-3 minutes
inline constexpr float kLocalDangerRadius = 45.f;          // yards around the player
inline constexpr uint32_t kLocalDangerPetChancePct = 70;    // with a pet it triggers only 70 % of the time ...
inline constexpr uint32_t kLocalDangerPetPulls = 3;         // ... but pulls up to three creatures

/// Player::UpdateSkill / UpdateSkillPro: value + step, capped at the maximum (a skill at or above it does not move).
inline uint16_t localSkillStepUp(uint16_t value, uint16_t max, uint16_t step) {
    if (value >= max) return value;
    return uint16_t(std::min<uint32_t>(uint32_t(value) + step, max));
}
// --- Instance scaling (own values, Wrathnilla publishes none; Wrathnilla tuned dungeons by hand) ---------------------
// Inside a party dungeon or a raid (Map.dbc InstanceType 1 / 2; never a battleground or an arena) every hostile creature
// of the solo player's instance - normal, elite, rare, boss, world boss, their adds and triggers alike - is scaled from
// the number of players the instance's difficulty is made for (MapDifficulty.dbc MaxPlayers: 5, 10, 15, 20, 25, 40):
//   health = 1.6 / N           (5: 32 %, 10: 16 %, 15: 10.7 %, 20: 8 %, 25: 6.4 %, 40: 4 %)
//   damage = 0.45 x (N/5)^-0.774, rounded to 0.5 % (5: 45 %, 10: 26.5 %, 15: 19 %, 20: 15.5 %, 25: 13 %, 40: 9 %)
// Health falls with the group's whole damage output (about 1.6 players' worth is left for one character and a pet);
// damage falls slower than 1/N because a group's damage taken lands mostly on one tank, whose healers a solo player
// lacks - the exponent puts 5 players at 45 % and 40 at 9 %. A heroic difficulty uses its own size (10 / 25 heroic:
// 10 / 25) and no further factor: its own creature templates (difficulty_entry_1..3) keep it harder than normal in
// the same proportion. With a living pet both factors rise by the open-world companion bonus x1.15 (kLocalSoloHealthPct),
// the pet taking hits the player would otherwise take. All of these are this realm's own values.
// What the scaling reaches: the creature's max health (its percentage kept), its melee, direct spell, weapon-bonus,
// periodic and aura / damage-shield / proc damage, and the flat heals, heals over time and absorb shields a creature
// receives (scaled by the receiving creature's health factor, so a heal still mends the same share of its health).
// What it cannot reach (unchanged, by design or because no number exists to scale): instant kills (Spell::EffectInstaKill,
// a script's killPlayer / "damage = current health" such as a fall off the platform or an enrage-timer wipe spell),
// hard enrage timers (the boss's own SPELL_AURA_MOD_DAMAGE_PERCENT_DONE berserk still multiplies the scaled damage, so
// a berserk boss stays lethal), percentage-of-health damage (PERIODIC_DAMAGE_PERCENT, health-pct spells), creature
// versus creature damage a script deals with its own fixed numbers, a script's fixed damage on a pet, and environmental
// damage (lava, falling). Rewards are never touched: loot, experience, reputation, kill credit, instance saves and
// achievements come from the kill itself; the player-damage share a reward needs (Creature::IsDamageEnoughForLootingAndReward)
// is rescaled together with the health so the same share of damage still earns it.
inline constexpr uint32_t kLocalSoloInstanceMinPlayers = 5, kLocalSoloInstanceMaxPlayers = 40;
struct LocalSoloInstanceScale {
    uint32_t healthPermille = 1000, damagePermille = 1000;
    bool operator==(const LocalSoloInstanceScale&) const = default;
};
/// The factors for an instance made for `intendedPlayers` (clamped to 5..40; 0, an unknown size, counts as 5), with or
/// without the player's living pet.
inline LocalSoloInstanceScale localSoloInstanceScale(uint32_t intendedPlayers, bool pet) {
    const uint32_t n = std::clamp(intendedPlayers ? intendedPlayers : kLocalSoloInstanceMinPlayers,
                                  kLocalSoloInstanceMinPlayers, kLocalSoloInstanceMaxPlayers);
    LocalSoloInstanceScale s;
    s.healthPermille = (1600u + n / 2) / n;                                                     // own value: 1.6 / N
    const double damage = 450.0 * std::pow(double(n) / 5.0, -0.774);                            // own value
    s.damagePermille = uint32_t(std::lround(damage / 5.0)) * 5u;
    if (pet) {
        s.healthPermille = (s.healthPermille * kLocalSoloHealthPct + 50u) / 100u;
        s.damagePermille = (s.damagePermille * kLocalSoloHealthPct + 50u) / 100u;
    }
    return s;
}

/// A scaled amount: value x pct / 100, kept within [0, cap].
inline uint32_t localSoloScaled(uint32_t value, uint32_t pct, uint32_t cap = 1000000u) {
    return uint32_t(std::min<uint64_t>(uint64_t(value) * pct / 100u, cap));
}
/// A scaled amount: value x permille / 1000, kept within [0, cap]; a non-zero amount stays at least 1.
inline uint32_t localSoloPermille(uint32_t value, uint32_t permille, uint32_t cap = 1000000u) {
    if (!value) return 0;
    return uint32_t(std::clamp<uint64_t>((uint64_t(value) * permille + 500u) / 1000u, 1u, std::max<uint32_t>(cap, 1u)));
}
/// Max health scaled on or off while the health percentage stays where it was (as Unit::SetMaxHealth's callers that
/// keep the percentage do; never a heal to full): returns the new health for `newMax`, at least 1 for a living unit.
inline uint32_t localSoloKeepHealthPct(uint32_t health, uint32_t oldMax, uint32_t newMax) {
    if (!health || !oldMax || !newMax) return std::min(health, newMax);
    const uint64_t scaled = (uint64_t(health) * newMax + oldMax / 2) / oldMax;
    return uint32_t(std::clamp<uint64_t>(scaled, 1, newMax));
}
/// AzerothCore's creature_template.rank 0 (CREATURE_ELITE_NORMAL) of a creature that is not a world boss:
/// elite 1, rare elite 2, boss 3 and rare 4 never scale.
inline bool localSoloNormalRank(uint32_t rank, bool worldBoss) { return rank == 0 && !worldBoss; }

} // namespace wowee::game
