#pragma once
// a character's stand state (UNIT_FIELD_BYTES_1) as Unit::SetStandState
// keeps it: sitting (Unit::IsSitState), standing (Unit::IsStandState: neither
// sitting, sleeping nor kneeling), and the auras that need their owner seated
// (AURA_INTERRUPT_FLAG_NOT_SEATED - food and drink), removed whenever the
// character is set to a standing state.
#include "game/local_gameplay.hpp"
#include <algorithm>
#include <cmath>

namespace wowee::game {

inline constexpr uint8_t kLocalStandStateStand = 0, kLocalStandStateSit = 1, kLocalStandStateSleep = 3, kLocalStandStateKneel = 8;
inline constexpr uint32_t kLocalAuraInterruptNotSeated = 0x00040000u;

/// Unit::IsSitState: sitting on the ground or on a chair (2, 4-6).
inline bool localSitState(uint8_t s) {
    return s == 1 || s == 2 || s == 4 || s == 5 || s == 6;
}
/// Unit::IsStandState.
inline bool localStandingState(uint8_t s) {
    return !localSitState(s) && s != kLocalStandStateSleep && s != kLocalStandStateKneel;
}
/// WorldSession::HandleStandStateChangeOpcode: the states a client may ask for.
inline bool localClientStandState(uint32_t s) {
    return s == kLocalStandStateStand || s == kLocalStandStateSit || s == kLocalStandStateSleep || s == kLocalStandStateKneel;
}
inline bool localSeatedAura(const LocalSpellDefinition& d) {
    return (d.auraInterruptFlags & kLocalAuraInterruptNotSeated) != 0;
}
/// Unit::SetStandState: the new state; sitting down records where (a move or
/// a turn away from it stands the character up); a standing state removes the
/// auras that need the character seated. True when anything changed; the
/// caller recomputes what the removed auras gave.
inline bool localSetStandState(LocalRealmPlayer& p, uint8_t state, const LocalWorldContent& c) {
    const bool changed = p.standState != state;
    p.standState = state;
    if (localSitState(state) && changed) {
        p.sitAnchorMap = p.mapId; p.sitAnchorX = p.x; p.sitAnchorY = p.y; p.sitAnchorZ = p.z; p.sitAnchorOrientation = p.orientation;
    }
    size_t removed = 0;
    if (localStandingState(state))
        removed = std::erase_if(p.statAuras, [&](const LocalStatAura& a) {
            const auto* d = c.spell(a.spellId);
            return d && localSeatedAura(*d);
        });
    return changed || removed;
}
/// A sitting character that moved or turned away from where it sat
/// (MOVEMENTFLAG_MASK_MOVING | MOVEMENTFLAG_MASK_TURNING in
/// HandleMovementOpcodes). Positions are compared at a centimetre, the
/// facing at a hundredth of a radian: a re-sent position is no move.
inline bool localMovedFromSeat(const LocalRealmPlayer& p) {
    if (!localSitState(p.standState)) return false;
    if (p.mapId != p.sitAnchorMap) return true;
    const float dx = p.x - p.sitAnchorX, dy = p.y - p.sitAnchorY, dz = p.z - p.sitAnchorZ;
    float turn = std::fabs(p.orientation - p.sitAnchorOrientation);
    turn = std::min(turn, 6.28318530718f - turn);
    return dx * dx + dy * dy + dz * dz > 0.0001f || turn > 0.01f;
}

}
