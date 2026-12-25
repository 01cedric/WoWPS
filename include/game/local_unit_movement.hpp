#pragma once
// P20 LAN267 the movement state other clients see of a unit: what AzerothCore 4e80596 broadcasts of another character
// (the MSG_MOVE_* relays of WorldSession::HandleMovementOpcodes / HandleMoveFlagChangeOpcode / HandleForceSpeedChangeAck:
// its MovementInfo flags, pitch and jump, and MSG_MOVE_SET_*_SPEED with Unit::GetSpeed) and of a creature (the
// SMSG_SPLINE_MOVE_* / SMSG_SPLINE_SET_*_SPEED of Unit::SetWalk / SetRooted / SetCanFly / SetDisableGravity / SetHover /
// SetSpeed). Shared by the authority (which computes it), the LAN wire (UnitMovement) and the client presentation.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
namespace wowee::game {
// MovementFlags (Unit.h / MovementInfo) - the values the 3.3.5a wire carries.
inline constexpr uint32_t kLocalMoveForward=0x1,kLocalMoveBackward=0x2,kLocalMoveStrafeLeft=0x4,kLocalMoveStrafeRight=0x8,
    kLocalMoveTurnLeft=0x10,kLocalMoveTurnRight=0x20,kLocalMovePitchUp=0x40,kLocalMovePitchDown=0x80,kLocalMoveWalking=0x100,
    kLocalMoveDisableGravity=0x400,kLocalMoveRoot=0x800,kLocalMoveFalling=0x1000,kLocalMoveFallingFar=0x2000,
    kLocalMoveSwimming=0x200000,kLocalMoveAscending=0x400000,kLocalMoveDescending=0x800000,kLocalMoveCanFly=0x1000000,
    kLocalMoveFlying=0x2000000,kLocalMoveWaterWalking=0x10000000,kLocalMoveFeatherFall=0x20000000,kLocalMoveHover=0x40000000;
// What a character's own client reports (its input state); the authority adds the rest (root, can-fly, the auras' flags).
inline constexpr uint32_t kLocalMoveReportMask=kLocalMoveForward|kLocalMoveBackward|kLocalMoveStrafeLeft|kLocalMoveStrafeRight|
    kLocalMoveTurnLeft|kLocalMoveTurnRight|kLocalMovePitchUp|kLocalMovePitchDown|kLocalMoveWalking|kLocalMoveFalling|
    kLocalMoveFallingFar|kLocalMoveSwimming|kLocalMoveAscending|kLocalMoveDescending|kLocalMoveFlying;
inline constexpr uint32_t kLocalMoveAuthorityMask=kLocalMoveRoot|kLocalMoveCanFly|kLocalMoveWaterWalking|kLocalMoveFeatherFall|
    kLocalMoveHover|kLocalMoveDisableGravity;
inline constexpr uint32_t kLocalMoveWireMask=kLocalMoveReportMask|kLocalMoveAuthorityMask;
// UnitMoveType order (MOVE_WALK .. MOVE_PITCH_RATE) and Unit.cpp's playerBaseMoveSpeed / baseMoveSpeed.
enum LocalMoveType : uint8_t { kLocalMoveWalk, kLocalMoveRun, kLocalMoveRunBack, kLocalMoveSwim, kLocalMoveSwimBack,
    kLocalMoveTurnRate, kLocalMoveFlight, kLocalMoveFlightBack, kLocalMovePitchRate, kLocalMoveTypes };
inline constexpr std::array<float,kLocalMoveTypes> kLocalBaseMoveSpeeds{2.5f,7.f,4.5f,4.722222f,2.5f,3.141594f,7.f,4.5f,3.14f};
struct LocalUnitMovement {
    uint64_t guid=0; uint32_t flags=0; std::array<float,kLocalMoveTypes> speeds=kLocalBaseMoveSpeeds; float pitch=0;
    uint8_t jumpSerial=0; // a character's jumps (MSG_MOVE_JUMP), counted by its own client; 0 for a creature
    bool operator==(const LocalUnitMovement&) const = default;
    bool isDefault() const { return !flags&&speeds==kLocalBaseMoveSpeeds&&!pitch&&!jumpSerial; }
};
inline bool validLocalUnitMovement(const LocalUnitMovement& m) {
    if(!m.guid||(m.flags&~kLocalMoveWireMask)||!std::isfinite(m.pitch)||std::abs(m.pitch)>1.58f)return false;
    if((m.flags&kLocalMoveFlying)&&!(m.flags&(kLocalMoveCanFly|kLocalMoveDisableGravity)))return false; // flying needs CAN_FLY
    if((m.flags&kLocalMoveSwimming)&&(m.flags&kLocalMoveFlying))return false;
    for(const float s:m.speeds)if(!std::isfinite(s)||s<0.f||s>200.f)return false;
    return true;
}
/// P20 what a script's held movement flags (SmartAI SET_FLY / SET_SWIM / SET_HOVER: CAN_FLY, DISABLE_GRAVITY, SWIMMING,
/// HOVER) keep through Creature::UpdateMovementFlags: in the flight branch (flight allowed, in the air) it sets CAN_FLY or
/// DISABLE_GRAVITY and clears HOVER; otherwise it clears CAN_FLY and DISABLE_GRAVITY and sets HOVER for a Hover template;
/// SWIMMING always follows the liquid. A cleared flag is re-derived either way, so only a set CAN_FLY / DISABLE_GRAVITY in
/// the air and a set HOVER on the ground survive. Returns the held flags that stay (mask and values alike).
inline uint32_t localScriptMoveAfterRelocation(uint32_t heldSet,bool flightBranch) {
    uint32_t keep=heldSet&(kLocalMoveCanFly|kLocalMoveDisableGravity|kLocalMoveHover);
    return keep&(flightBranch?~kLocalMoveHover:~(kLocalMoveCanFly|kLocalMoveDisableGravity));
}
/// The speed a unit moves at for a movement state (MoveSpline's velocity: flight, swim or ground, walk or run, back).
inline float localUnitMovementPace(const LocalUnitMovement& m) {
    const bool back=(m.flags&kLocalMoveBackward)!=0;
    if(m.flags&kLocalMoveFlying)return m.speeds[back?kLocalMoveFlightBack:kLocalMoveFlight];
    if(m.flags&kLocalMoveSwimming)return m.speeds[back?kLocalMoveSwimBack:kLocalMoveSwim];
    if(m.flags&kLocalMoveWalking)return m.speeds[kLocalMoveWalk];
    return m.speeds[back?kLocalMoveRunBack:kLocalMoveRun];
}
}
