#include "game/trajectory_cast.hpp"
#include "game/opcode_table.hpp"
#include "game/opcodes.hpp"
#include "pipeline/asset_manager.hpp"
#include "pipeline/dbc_loader.hpp"
#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace wowee {
namespace game {

TrajectoryShot solveTrajectory(float x, float y, float z, float serverYaw, float elevation, float speed, float maxRange,
                               const std::function<std::optional<float>(float, float)>& heightAt) {
    TrajectoryShot shot;
    shot.srcX = x; shot.srcY = y; shot.srcZ = z;
    shot.elevation = elevation; shot.speed = speed;
    const float cosE = std::cos(elevation), tanE = std::tan(elevation);
    const float dirX = std::cos(serverYaw), dirY = std::sin(serverYaw);
    const float range = std::clamp(maxRange, 1.0f, 300.0f);  // SelectImplicitTrajTargets caps the search at 300 yd
    // z(d) relative to the source: the parabola of a launch at elevation and speed under kTrajectoryGravity.
    const float k = (speed > 0.0f && cosE > 1e-4f) ? kTrajectoryGravity / (2.0f * speed * speed * cosE * cosE) : 0.0f;
    auto height = [&](float d) { return z + d * tanE - k * d * d; };
    float prevD = 0.0f, prevGap = 0.0f;
    bool havePrev = false;
    for (float d = 1.0f; d <= range + 1e-3f; d += 1.0f) {
        const float px = x + dirX * d, py = y + dirY * d, pz = height(d);
        const auto ground = heightAt ? heightAt(px, py) : std::nullopt;
        if (ground) {
            const float gap = pz - *ground;
            if (gap <= 0.0f) {
                float hit = d;
                if (havePrev && prevGap > 0.0f) hit = prevD + (d - prevD) * (prevGap / (prevGap - gap));
                shot.dstX = x + dirX * hit; shot.dstY = y + dirY * hit; shot.dstZ = height(hit);
                shot.groundHit = true;
                return shot;
            }
            prevD = d; prevGap = gap; havePrev = true;
        }
    }
    shot.dstX = x + dirX * range; shot.dstY = y + dirY * range; shot.dstZ = height(range);
    return shot;
}

network::Packet buildTrajectoryCast(uint32_t spellId, uint8_t castCount, const TrajectoryShot& shot) {
    network::Packet packet(wireOpcode(Opcode::CMSG_CAST_SPELL));
    packet.writeUInt8(castCount);
    packet.writeUInt32(spellId);
    packet.writeUInt8(0x02);           // castFlags: the trajectory block follows the targets
    packet.writeUInt32(0x20 | 0x40);   // TARGET_FLAG_SOURCE_LOCATION | TARGET_FLAG_DEST_LOCATION
    packet.writePackedGuid(0);         // source: no transport
    packet.writeFloat(shot.srcX); packet.writeFloat(shot.srcY); packet.writeFloat(shot.srcZ);
    packet.writePackedGuid(0);         // destination: no transport
    packet.writeFloat(shot.dstX); packet.writeFloat(shot.dstY); packet.writeFloat(shot.dstZ);
    packet.writeFloat(shot.elevation);
    packet.writeFloat(shot.speed);
    packet.writeUInt8(0);              // hasMovementData: the movement goes on its own opcodes
    return packet;
}

network::Packet buildUpdateMissileTrajectory(uint64_t casterGuid, uint32_t spellId, const TrajectoryShot& shot) {
    network::Packet packet(wireOpcode(Opcode::CMSG_UPDATE_MISSILE_TRAJECTORY));
    packet.writeUInt64(casterGuid);
    packet.writeUInt32(spellId);
    packet.writeFloat(shot.elevation);
    packet.writeFloat(shot.speed);
    packet.writeFloat(shot.srcX); packet.writeFloat(shot.srcY); packet.writeFloat(shot.srcZ);
    packet.writeFloat(shot.dstX); packet.writeFloat(shot.dstY); packet.writeFloat(shot.dstZ);
    packet.writeUInt8(0);  // moveStop
    return packet;
}

TrajectorySpellInfo trajectorySpellInfo(pipeline::AssetManager* assets, uint32_t spellId) {
    static std::unordered_map<uint32_t, TrajectorySpellInfo> table;
    static bool loaded = false;
    if (!loaded && assets && assets->isInitialized()) {
        loaded = true;
        auto dbc = assets->loadDBC("Spell.dbc");
        if (dbc && dbc->isLoaded() && dbc->getFieldCount() >= 92) {
            for (uint32_t r = 0; r < dbc->getRecordCount(); ++r) {
                bool traj = false;
                for (uint32_t f = 86; f <= 91; ++f) traj = traj || dbc->getUInt32(r, f) == kTargetDestTraj;
                if (traj) table[dbc->getUInt32(r, 0)] = {true, dbc->getFloat(r, 47)};
            }
        }
    }
    const auto it = table.find(spellId);
    return it == table.end() ? TrajectorySpellInfo{} : it->second;
}

VehicleAimLimits vehicleAimLimits(pipeline::AssetManager* assets, uint32_t vehicleId) {
    if (!assets || !assets->isInitialized() || vehicleId == 0) return {};
    auto dbc = assets->loadDBC("Vehicle.dbc");
    if (!dbc || !dbc->isLoaded() || dbc->getFieldCount() < 6) return {};
    const int32_t row = dbc->findRecordById(vehicleId);
    if (row < 0) return {};
    const auto r = static_cast<uint32_t>(row);
    VehicleAimLimits out;
    out.available = (dbc->getUInt32(r, 1) & kVehicleFlagAllowPitching) != 0;
    out.pitchSpeed = dbc->getFloat(r, 3);
    out.pitchMin = dbc->getFloat(r, 4);
    out.pitchMax = dbc->getFloat(r, 5);
    if (!std::isfinite(out.pitchMin) || !std::isfinite(out.pitchMax) || out.pitchMax < out.pitchMin) out.available = false;
    return out;
}

}  // namespace game
}  // namespace wowee
