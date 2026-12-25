#pragma once
#include "game/local_runes.hpp"

namespace wowee::game {
// Pure authority-side groundwork, not yet a persisted player field. A token
// identifies ONE AuraEffect application/generation, not just its spell ID.
// The future aura adapter must remove a token on expiry/cancel and map an
// exhausted ConvertRune effect back to its base aura. No pointer is serialized.
struct LocalRuneConversionOwner {
    uint64_t effectToken = 0;
    bool passive = false;
    bool convertRuneAura = false;
    bool operator==(const LocalRuneConversionOwner&) const = default;
};
struct LocalRuneConversionState {
    LocalRuneTypes types = kLocalBaseRuneTypes;
    std::array<LocalRuneConversionOwner, 6> owners{};
    bool operator==(const LocalRuneConversionState&) const = default;
};
inline bool validLocalRuneConversions(const LocalRuneConversionState& state) {
    if (!validLocalRuneTypes(state.types)) return false;
    for (uint8_t i = 0; i < 6; ++i) {
        const auto& owner = state.owners[i];
        if (!owner.effectToken && (owner.passive || owner.convertRuneAura)) return false;
        for (uint8_t j = 0; j < i; ++j)
            if (owner.effectToken && owner.effectToken == state.owners[j].effectToken &&
                    owner != state.owners[j]) return false;
    }
    return true;
}
// AuraEffect::HandleAuraConvertRune only visits READY runes of the CURRENT
// source type, in slot order. Replacing an owner does not stack conversions:
// removal of the old aura may not undo a later application's rune.
inline std::optional<uint8_t> applyLocalRuneConversion(uint8_t classId,
        const LocalRuneCooldowns& cooldowns, LocalRuneConversionState& state,
        LocalRuneType from, LocalRuneType to, uint32_t count,
        const LocalRuneConversionOwner& owner) {
    if (classId != 6 || !validLocalRunes(cooldowns) || !validLocalRuneConversions(state) ||
            !validLocalRuneType(from) || !validLocalRuneType(to) || !owner.effectToken) return {};
    for (const auto& old : state.owners)
        if (old.effectToken == owner.effectToken && old != owner) return {};
    uint8_t mask = 0;
    for (uint8_t i = 0; i < 6 && count; ++i) {
        if (!cooldowns[i] && state.types[i] == from) {
            state.types[i] = to; state.owners[i] = owner;
            mask |= uint8_t(1u << i); --count;
        }
    }
    return mask;
}
// Player::RemoveRunesByAuraEffect restores only slots still owned by this
// exact application. Cooldown/grace are deliberately not reset by removal.
inline uint8_t removeLocalRuneConversion(LocalRuneConversionState& state, uint64_t effectToken) {
    if (!effectToken || !validLocalRuneConversions(state)) return 0;
    uint8_t mask = 0;
    for (uint8_t i = 0; i < 6; ++i) if (state.owners[i].effectToken == effectToken) {
        state.types[i] = kLocalBaseRuneTypes[i]; state.owners[i] = {};
        mask |= uint8_t(1u << i);
    }
    return mask;
}
struct LocalRuneSpendResult {
    // Player::RestoreBaseRune removes a passive SPELL_AURA_CONVERT_RUNE aura
    // when its LAST owned rune is spent. It does not drop the passive talent
    // that supplied another kind of proc effect. Caller handles aura cleanup.
    std::array<uint64_t, 6> exhaustedEffects{};
    uint8_t exhaustedCount = 0;
};
inline std::optional<LocalRuneSpendResult> spendLocalConvertedRunes(
        LocalRuneCooldowns& cooldowns, LocalRuneConversionState& state, uint8_t selected,
        bool didHit = true, const LocalRuneGrace* grace = nullptr) {
    if ((selected & 0xc0) || !validLocalRunes(cooldowns) || !validLocalRuneConversions(state)) return {};
    for (uint8_t i = 0; i < 6; ++i) if ((selected & (1u << i)) && cooldowns[i]) return {};
    LocalRuneSpendResult result;
    consumeLocalRunes(cooldowns, selected, didHit, grace);
    if (!didHit) return result;
    for (uint8_t i = 0; i < 6; ++i) {
        if (!(selected & (1u << i)) || state.types[i] != LocalRuneType::Death) continue;
        const auto owner = state.owners[i];
        // An attached non-passive aura is active until its adapter removes it.
        if (owner.effectToken && !owner.passive) continue;
        state.types[i] = kLocalBaseRuneTypes[i]; state.owners[i] = {};
        if (!owner.effectToken || !owner.convertRuneAura) continue;
        bool stillOwned = false;
        for (const auto& other : state.owners) if (other.effectToken == owner.effectToken) stillOwned = true;
        if (!stillOwned) result.exhaustedEffects[result.exhaustedCount++] = owner.effectToken;
    }
    return result;
}
// Spell::EffectActivateRune checks current type; a separate optional base
// constraint is required by Blood Tap. Zero authored effect amount means one.
inline std::optional<uint8_t> activateLocalRunesByType(uint8_t classId,
        LocalRuneCooldowns& cooldowns, LocalRuneGrace& grace, const LocalRuneTypes& types,
        LocalRuneType type, uint32_t count, bool combat,
        std::optional<LocalRuneType> baseConstraint = {}) {
    if (classId != 6 || !validLocalRunes(cooldowns) || !validLocalRuneTypes(types) ||
            !validLocalRuneType(type) || (baseConstraint &&
                (!validLocalRuneType(*baseConstraint) || *baseConstraint == LocalRuneType::Death))) return {};
    if (!count) count = 1;
    uint8_t mask = 0;
    for (uint8_t i = 0; i < 6 && count; ++i) {
        if (cooldowns[i] && types[i] == type &&
                (!baseConstraint || kLocalBaseRuneTypes[i] == *baseConstraint)) {
            cooldowns[i] = 0; grace[i] = combat ? 1 : 0;
            mask |= uint8_t(1u << i); --count;
        }
    }
    return mask;
}
// Only Blood Tap's single-activation/Blood-base fallback is reviewed here.
// This is NOT a decoder for 45529, and does not assume its complete DBC row.
inline std::optional<uint8_t> activateLocalBloodTapRune(uint8_t classId,
        LocalRuneCooldowns& cooldowns, LocalRuneGrace& grace, const LocalRuneTypes& types,
        LocalRuneType currentType, bool combat) {
    const auto activated = activateLocalRunesByType(classId, cooldowns, grace, types,
        currentType, 1, combat, LocalRuneType::Blood);
    if (!activated || *activated) return activated;
    if (cooldowns[0] && cooldowns[1] && types[0] == LocalRuneType::Blood && types[1] == LocalRuneType::Blood) {
        const uint8_t slot = cooldowns[0] < cooldowns[1] ? 0 : 1;
        cooldowns[slot] = 0; grace[slot] = combat ? 1 : 0;
        return uint8_t(1u << slot);
    }
    return uint8_t(0);
}
// Reviewed Empower Rune Weapon profile has BOTH Blood and Unholy effects.
// Effect zero additionally readies every CURRENT Frost/Death rune. Each
// activation resets its own grace; already-ready slots keep their grace.
inline std::optional<uint8_t> activateLocalEmpowerRunes(uint8_t classId,
        LocalRuneCooldowns& cooldowns, LocalRuneGrace& grace, const LocalRuneTypes& types,
        uint32_t bloodCount, uint32_t unholyCount, bool combat) {
    if (!bloodCount || !unholyCount || classId != 6 ||
            !validLocalRunes(cooldowns) || !validLocalRuneTypes(types)) return {};
    uint8_t mask = *activateLocalRunesByType(classId, cooldowns, grace, types,
        LocalRuneType::Blood, bloodCount, combat);
    for (uint8_t i = 0; i < 6; ++i)
        if (cooldowns[i] && (types[i] == LocalRuneType::Frost || types[i] == LocalRuneType::Death)) {
            cooldowns[i] = 0; grace[i] = combat ? 1 : 0; mask |= uint8_t(1u << i);
        }
    mask |= *activateLocalRunesByType(classId, cooldowns, grace, types,
        LocalRuneType::Unholy, unholyCount, combat);
    return mask;
}
} // namespace wowee::game
