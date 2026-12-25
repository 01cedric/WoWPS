#pragma once
// Pure decisions of the environmental damage rules (package 3), split out of the authority so CPU-side tests
// can pin them without linking local_gameplay.cpp: Player::HandleFall, Player::IsImmuneToEnvironmentalDamage and the
// durability rule of Player::EnvironmentalDamage (AzerothCore 4e80596, Player.cpp:811-870 and :14165-14216).
#include <cmath>
#include <cstdint>

namespace wowee::game {

// Player.cpp:14165-14171.
inline constexpr float kLocalFallDamageSlope = 0.018f;      // FALL_DMG_EQU_SLOPE
inline constexpr float kLocalFallDamageIntercept = -0.2426f; // FALL_DMG_EQU_INTERCEPT
inline constexpr float kLocalFallMinDamageDistance = 13.48f; // MIN_FALL_DMG_DIST
inline constexpr uint32_t kLocalSpellGustOfWind = 43621;     // SPELL_GUST_OF_WIND
inline constexpr uint32_t kLocalSpellDivineProtection = 498; // SPELL_DIVINE_PROTECTION

// The state Player::HandleFall reads besides the drop.
struct LocalFallInput {
    float zDiff = 0;               // m_lastFallZ - the landing z
    float safeFall = 0;            // GetTotalAuraModifier(SPELL_AURA_SAFE_FALL)
    uint32_t maxHealth = 0;
    bool dead = false;
    bool hoverOrFeatherFall = false; // HasHoverAura() || HasFeatherFallAura()
    bool flying = false;             // HasFlyAura()
    bool physicalImmune = false;     // IsImmunedToDamageOrSchool(SPELL_SCHOOL_MASK_NORMAL)
    bool gustOfWind = false;         // HasAura(SPELL_GUST_OF_WIND)
    bool divineProtection = false;   // HasAura(SPELL_DIVINE_PROTECTION)
};

// Player::HandleFall's damage, before Player::EnvironmentalDamage (which can still refuse it: see
// localEnvironmentImmune). The gate is the raw drop against MIN_FALL_DMG_DIST (13.48), the safe fall only comes off the
// height in the formula: damage = uint32((0.018 * (zDiff - safeFall) - 0.2426) * maxHealth), capped at the maximum
// health; Gust of Wind sets it to half the maximum health, Divine Protection then halves it.
// (RATE_DAMAGE_FALL is the default 1; GM and CHEAT_GOD do not exist here.)
inline uint32_t localFallDamage(const LocalFallInput& in) {
    if (!std::isfinite(in.zDiff) || !std::isfinite(in.safeFall) || !in.maxHealth) return 0;
    if (!(in.zDiff >= kLocalFallMinDamageDistance) || in.dead || in.hoverOrFeatherFall || in.flying) return 0;
    const float damagePct = kLocalFallDamageSlope * (in.zDiff - in.safeFall) + kLocalFallDamageIntercept;
    if (!(damagePct > 0) || in.physicalImmune) return 0;
    const float raw = damagePct * float(in.maxHealth);
    uint32_t damage = raw >= 4294967040.f ? 0xFFFFFFFFu : uint32_t(raw);
    if (!damage) return 0;
    if (damage > in.maxHealth) damage = in.maxHealth;
    if (in.gustOfWind) damage = in.maxHealth / 2;
    if (in.divineProtection) damage /= 2;
    return damage;
}

// Player::IsImmuneToEnvironmentalDamage: !isTargetableForAttack(false) - here a dead character (GM mode and
// UNIT_FLAG_NON_ATTACKABLE have no counterpart on a character in this realm) - or isTotalImmune(), which ORs the
// SCHOOL_IMMUNITY misc values and answers true as soon as the mask shares any bit with SPELL_SCHOOL_MASK_ALL: so any
// school immunity at all (Divine Shield, Ice Block, Hand of Protection's physical one) counts, as upstream does.
// Player::EnvironmentalDamage asks it for every type except DAMAGE_FALL_TO_VOID.
inline constexpr uint8_t kLocalEnvironmentFall = 2;       // DAMAGE_FALL
inline constexpr uint8_t kLocalEnvironmentVoid = 6;       // DAMAGE_FALL_TO_VOID
inline bool localEnvironmentImmune(uint8_t environment, bool dead, uint32_t schoolImmunityMask) {
    if (environment == kLocalEnvironmentVoid) return false;
    return dead || (schoolImmunityMask & 0x7Fu) != 0;
}

// Player::EnvironmentalDamage: a death by DAMAGE_FALL costs RATE_DURABILITY_LOSS_ON_DEATH of every item, whether or not
// the character is in a battleground (unlike Unit::Kill's rule); the other types die through DealDamage's SELF_DAMAGE
// with durabilityLoss false, so they cost nothing.
inline bool localEnvironmentDeathCostsDurability(uint8_t environment) { return environment == kLocalEnvironmentFall; }

} // namespace wowee::game
