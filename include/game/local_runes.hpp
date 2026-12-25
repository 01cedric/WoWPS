#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>

namespace wowee::game {
inline constexpr uint16_t kLocalRuneRechargeMs = 10000;
// Player.h RUNE_MISS_COOLDOWN and RUNE_GRACE_PERIOD.
inline constexpr uint16_t kLocalRuneMissCooldownMs = 1500;
inline constexpr uint16_t kLocalRuneGracePeriodMs = 2500;
using LocalRuneCooldowns = std::array<uint16_t, 6>;
// Runes::runes[i].GracePeriod: runtime only (Player::InitRunes clears it;
// no save or wire field carries it).
using LocalRuneGrace = std::array<uint16_t, 6>;
using LocalRuneCost = std::array<uint8_t, 3>; // Blood, Unholy, Frost (DBC order).
enum class LocalRuneType : uint8_t { Blood, Unholy, Frost, Death };
using LocalRuneTypes = std::array<LocalRuneType, 6>;
inline constexpr LocalRuneTypes kLocalBaseRuneTypes{
    LocalRuneType::Blood, LocalRuneType::Blood, LocalRuneType::Unholy,
    LocalRuneType::Unholy, LocalRuneType::Frost, LocalRuneType::Frost};
inline constexpr bool validLocalRuneType(LocalRuneType type) {
    return static_cast<uint8_t>(type) <= static_cast<uint8_t>(LocalRuneType::Death);
}
inline bool validLocalRuneTypes(const LocalRuneTypes& types) {
    for (const auto type : types) if (!validLocalRuneType(type)) return false;
    return true;
}
inline bool validLocalPlayerRuneTypes(uint8_t classId, const LocalRuneTypes& types) {
    return validLocalRuneTypes(types) && (classId == 6 || types == kLocalBaseRuneTypes);
}
// LAN124: six two-bit types, with the upper four bits reserved/canonical zero.
inline std::optional<uint16_t> packLocalRuneTypes(const LocalRuneTypes& types) {
    if (!validLocalRuneTypes(types)) return {};
    uint16_t packed = 0;
    for (uint8_t i = 0; i < 6; ++i) packed |= uint16_t(uint8_t(types[i]) << (i * 2));
    return packed;
}
inline std::optional<LocalRuneTypes> unpackLocalRuneTypes(uint16_t packed) {
    if (packed & 0xf000) return {};
    LocalRuneTypes types{};
    for (uint8_t i = 0; i < 6; ++i) types[i] = LocalRuneType((packed >> (i * 2)) & 3);
    return types;
}
inline void resetLocalRuneSession(LocalRuneTypes& types, LocalRuneGrace& grace) {
    types = kLocalBaseRuneTypes; grace.fill(0);
}

inline bool validLocalRunes(const LocalRuneCooldowns& cooldowns) {
    for (const auto remaining : cooldowns) if (remaining > kLocalRuneRechargeMs) return false;
    return true;
}
inline bool hasLocalRuneCost(const LocalRuneCost& cost) {
    return cost[0] || cost[1] || cost[2];
}
// Selection is read-only. Failed casts never spend any subset of their cost.
// Spell::TakeRunePower: spend ready current non-Death types first, then
// Death runes whose base type still has an unmet cost, then any ready Death
// rune. The default remains the six base runes: this helper alone never makes
// a conversion spell available, nor creates a Death rune for a player.
inline std::optional<uint8_t> selectLocalRunes(uint8_t classId,
        const LocalRuneCooldowns& cooldowns, const LocalRuneCost& cost,
        const LocalRuneTypes& types = kLocalBaseRuneTypes) {
    if (!validLocalRunes(cooldowns) || !validLocalRuneTypes(types)) return {};
    if (hasLocalRuneCost(cost) && classId != 6) return {};
    std::array<uint32_t, 3> required{cost[0], cost[1], cost[2]};
    uint32_t remaining = required[0] + required[1] + required[2];
    if (remaining > 6) return {};
    uint8_t mask = 0;
    for (uint8_t i = 0; i < 6; ++i) {
        const auto type = static_cast<uint8_t>(types[i]);
        if (!cooldowns[i] && type < 3 && required[type]) {
            mask |= uint8_t(1u << i); --required[type]; --remaining;
        }
    }
    for (uint8_t pass = 0; pass < 2 && remaining; ++pass) {
        for (uint8_t i = 0; i < 6 && remaining; ++i) {
            const auto base = static_cast<uint8_t>(kLocalBaseRuneTypes[i]);
            if (!cooldowns[i] && types[i] == LocalRuneType::Death &&
                    !(mask & (1u << i)) && (pass || required[base])) {
                mask |= uint8_t(1u << i); --remaining;
                if (!pass) --required[base];
            }
        }
    }
    if (remaining) return {};
    return mask;
}
// Player::GetRuneBaseCooldown(index, false): ten seconds less the rune's
// grace past its first 250 ms (no MOD_POWER_REGEN_PERCENT rune aura is admitted).
inline uint16_t localRuneBaseCooldown(uint16_t grace) {
    const uint32_t reduction = grace < 250 ? 0u : uint32_t(grace) - 250u;
    return uint16_t(kLocalRuneRechargeMs - std::min<uint32_t>(kLocalRuneRechargeMs, reduction));
}
// Spell::TakeRunePower: each selected rune takes its base cooldown when the
// spell hit its unit target, RUNE_MISS_COOLDOWN when it did not; the grace
// is read, never cleared, by the use.
inline void consumeLocalRunes(LocalRuneCooldowns& cooldowns, uint8_t selected,
        bool didHit = true, const LocalRuneGrace* grace = nullptr) {
    for (uint8_t i = 0; i < 6; ++i)
        if (selected & (1u << i))
            cooldowns[i] = didHit ? localRuneBaseCooldown(grace ? (*grace)[i] : 0) : kLocalRuneMissCooldownMs;
}
// Current player pipeline supports ownerless, one-use Death types. Temporary
// conversion aura admission waits for the lifetime/ownership adapter; callers
// needing active-aura retention must use spendLocalConvertedRunes instead.
inline void consumeLocalTypedRunes(LocalRuneCooldowns& cooldowns, LocalRuneTypes& types,
        uint8_t selected, bool didHit = true, const LocalRuneGrace* grace = nullptr) {
    consumeLocalRunes(cooldowns, selected, didHit, grace);
    if (didHit) for (uint8_t i = 0; i < 6; ++i)
        if ((selected & (1u << i)) && types[i] == LocalRuneType::Death) types[i] = kLocalBaseRuneTypes[i];
}
// Player::RegenerateAll's rune arm: a cooling rune runs down; one that comes
// off cooldown in combat starts its grace at (elapsed - remaining + 1), and a
// ready rune with a grace lets it grow to RUNE_GRACE_PERIOD, in or out of combat.
inline bool advanceLocalRunes(LocalRuneCooldowns& cooldowns, uint32_t elapsedMs,
        LocalRuneGrace* grace = nullptr, bool combat = false) {
    bool changed = false;
    if (!elapsedMs) return false;
    for (uint8_t i = 0; i < 6; ++i) {
        auto& remaining = cooldowns[i];
        if (remaining) {
            const uint32_t before = remaining;
            remaining = elapsedMs >= before ? 0 : uint16_t(before - elapsedMs);
            if (grace && combat && before <= elapsedMs)
                (*grace)[i] = uint16_t(std::min<uint32_t>(elapsedMs - before + 1, 0xffffu));
            changed = true;
        } else if (grace && (*grace)[i] && (*grace)[i] < kLocalRuneGracePeriodMs) {
            (*grace)[i] = uint16_t(std::min<uint32_t>(uint32_t((*grace)[i]) + elapsedMs, kLocalRuneGracePeriodMs));
        }
    }
    return changed;
}
} // namespace wowee::game
