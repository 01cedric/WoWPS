#pragma once
// trajectory casting on the external realm, faithful to AzerothCore 4e80596:
//  - a vehicle whose Vehicle.dbc m_flags has VEHICLE_FLAG_ALLOW_PITCHING (0x10) aims by pitch between m_pitchMin and
//    m_pitchMax (Vehicle::InitMovementInfoForBase puts MOVEMENTFLAG2_ALWAYS_ALLOW_PITCHING on the base, so its movement
//    info carries the pitch; MSG_MOVE_SET_PITCH reports it);
//  - a spell with an effect at TARGET_DEST_TRAJ (89) is cast with castFlags 0x02: after SpellCastTargets
//    (TARGET_FLAG_SOURCE_LOCATION | TARGET_FLAG_DEST_LOCATION) float elevation, float speed, uint8 hasMovementData
//    (WorldSession::HandleClientCastFlags);
//  - the destination is where the arc meets the ground: z(d) = d tan(e) - g d^2 / (2 v^2 cos^2 e) with AzerothCore's
//    Movement::gravity, the parabola Spell::SelectImplicitTrajTargets reconstructs from source, destination and
//    elevation (a = (dz - d tan e) / d^2).
#include "network/packet.hpp"
#include <cstdint>
#include <functional>
#include <optional>

namespace wowee {
namespace pipeline { class AssetManager; }
namespace game {

inline constexpr float kTrajectoryGravity = 19.29110527038574f;  // AzerothCore Movement::gravity
inline constexpr uint32_t kTargetDestTraj = 89;                   // TARGET_DEST_TRAJ
inline constexpr uint32_t kVehicleFlagAllowPitching = 0x10;       // VEHICLE_FLAG_ALLOW_PITCHING

/// One shot on the arc, in server coordinates (x, y, z as on the wire).
struct TrajectoryShot {
    float srcX = 0, srcY = 0, srcZ = 0;
    float dstX = 0, dstY = 0, dstZ = 0;
    float elevation = 0, speed = 0;
    bool groundHit = false;  // false: the arc reached maxRange before the ground
};

/// The arc from (x, y, z) facing serverYaw at elevation and speed, sampled every yard of horizontal travel against
/// heightAt (server x, y -> ground z; nullopt where unknown). The first sample at or below the ground is the impact,
/// interpolated between the last two samples; with no impact within maxRange the point on the arc at maxRange.
TrajectoryShot solveTrajectory(float x, float y, float z, float serverYaw, float elevation, float speed, float maxRange,
                               const std::function<std::optional<float>(float, float)>& heightAt);

/// CMSG_CAST_SPELL for a trajectory spell: castCount, spellId, castFlags 0x02, targetMask 0x60, source and destination
/// (packed transport guid 0, x, y, z), float elevation, float speed, uint8 hasMovementData 0.
network::Packet buildTrajectoryCast(uint32_t spellId, uint8_t castCount, const TrajectoryShot& shot);

/// CMSG_UPDATE_MISSILE_TRAJECTORY - AzerothCore WorldSession::HandleUpdateMissileTrajectory: uint64 caster guid,
/// uint32 spellId, float elevation, float speed, float curX, curY, curZ, float targetX, targetY, targetZ,
/// uint8 moveStop (0: no movement follows). The caster's CURRENT_GENERIC_SPELL takes the new source, destination,
/// elevation and speed.
network::Packet buildUpdateMissileTrajectory(uint64_t casterGuid, uint32_t spellId, const TrajectoryShot& shot);

/// Spell.dbc (3.3.5a columns: Speed 47, EffectImplicitTargetA 86..88, EffectImplicitTargetB 89..91): whether a spell
/// has an effect at TARGET_DEST_TRAJ, and its Speed. Loaded once.
struct TrajectorySpellInfo { bool trajectory = false; float speed = 0; };
TrajectorySpellInfo trajectorySpellInfo(pipeline::AssetManager* assets, uint32_t spellId);

/// Vehicle.dbc's aim limits (m_flags 1, m_pitchSpeed 3, m_pitchMin 4, m_pitchMax 5); available only with
/// VEHICLE_FLAG_ALLOW_PITCHING.
struct VehicleAimLimits { bool available = false; float pitchSpeed = 0, pitchMin = 0, pitchMax = 0; };
VehicleAimLimits vehicleAimLimits(pipeline::AssetManager* assets, uint32_t vehicleId);

}  // namespace game
}  // namespace wowee
