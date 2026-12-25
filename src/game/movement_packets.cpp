// WotLK movement packets in AzerothCore 4e80596's layout (see movement_packets.hpp).
#include "game/movement_packets.hpp"

#include "network/packet.hpp"

namespace wowee {
namespace game {

namespace {
constexpr uint32_t kOnTransport = 0x00000200;      // MOVEMENTFLAG_ONTRANSPORT
constexpr uint32_t kFalling = 0x00001000;          // MOVEMENTFLAG_FALLING
constexpr uint32_t kSwimming = 0x00200000;         // MOVEMENTFLAG_SWIMMING
constexpr uint32_t kFlying = 0x02000000;           // MOVEMENTFLAG_FLYING
constexpr uint32_t kSplineElevation = 0x04000000;  // MOVEMENTFLAG_SPLINE_ELEVATION
constexpr uint16_t kAlwaysAllowPitching = 0x0020;  // MOVEMENTFLAG2_ALWAYS_ALLOW_PITCHING
constexpr uint16_t kInterpolatedMovement = 0x0400; // MOVEMENTFLAG2_INTERPOLATED_MOVEMENT
}

// AC-layout: WorldSession::WriteMovementInfo / ReadMovementInfo (WorldSession.cpp)
bool readWotlkMovementInfo(network::Packet& packet, MovementInfo& info) {
    if (!packet.hasRemaining(4 + 2 + 4 + 16)) return false;
    info.flags = packet.readUInt32();
    info.flags2 = packet.readUInt16();
    info.time = packet.readUInt32();
    info.x = packet.readFloat();
    info.y = packet.readFloat();
    info.z = packet.readFloat();
    info.orientation = packet.readFloat();
    if (info.flags & kOnTransport) {
        if (!packet.hasFullPackedGuid()) return false;
        info.transportGuid = packet.readPackedGuid();
        if (!packet.hasRemaining(16 + 4 + 1)) return false;
        info.transportX = packet.readFloat();
        info.transportY = packet.readFloat();
        info.transportZ = packet.readFloat();
        info.transportO = packet.readFloat();
        info.transportTime = packet.readUInt32();
        info.transportSeat = static_cast<int8_t>(packet.readUInt8());
        if (info.flags2 & kInterpolatedMovement) {
            if (!packet.hasRemaining(4)) return false;
            info.transportTime2 = packet.readUInt32();
        }
    }
    if ((info.flags & (kSwimming | kFlying)) || (info.flags2 & kAlwaysAllowPitching)) {
        if (!packet.hasRemaining(4)) return false;
        info.pitch = packet.readFloat();
    }
    if (!packet.hasRemaining(4)) return false;
    info.fallTime = packet.readUInt32();
    if (info.flags & kFalling) {
        if (!packet.hasRemaining(16)) return false;
        info.jumpVelocity = packet.readFloat();
        info.jumpSinAngle = packet.readFloat();
        info.jumpCosAngle = packet.readFloat();
        info.jumpXYSpeed = packet.readFloat();
    }
    if (info.flags & kSplineElevation) {
        if (!packet.hasRemaining(4)) return false;
        info.splineElevation = packet.readFloat();
    }
    return true;
}

// AC-layout: WorldSession::WriteMovementInfo (packed mover guid first)
bool parseMovementRelay(network::Packet& packet, uint64_t& guid, MovementInfo& info) {
    if (!packet.hasFullPackedGuid()) return false;
    guid = packet.readPackedGuid();
    return readWotlkMovementInfo(packet, info);
}

// AC-layout: WorldSession::HandleForceSpeedChangeAck relay (WriteMovementInfo, float newspeed)
bool parseMovementValueRelay(network::Packet& packet, uint64_t& guid, MovementInfo& info, float& value) {
    if (!parseMovementRelay(packet, guid, info) || !packet.hasRemaining(4)) return false;
    value = packet.readFloat();
    return true;
}

// AC-layout: WorldSession::HandleMoveKnockBackAck relay (WriteMovementInfo, sin, cos, xyspeed, zspeed)
bool parseKnockBackRelay(network::Packet& packet, uint64_t& guid, MovementInfo& info, KnockBackRelay& kb) {
    if (!parseMovementRelay(packet, guid, info) || !packet.hasRemaining(16)) return false;
    kb.sinAngle = packet.readFloat();
    kb.cosAngle = packet.readFloat();
    kb.xySpeed = packet.readFloat();
    kb.zSpeed = packet.readFloat();
    return true;
}

// AC-layout: Unit::SendSpeedToController (packed guid, counter, MOVE_RUN uint8 0, speed)
bool parseForceSpeedChange(network::Packet& packet, bool runSpeed, uint64_t& guid, uint32_t& counter,
                           float& speed) {
    if (!packet.hasFullPackedGuid()) return false;
    guid = packet.readPackedGuid();
    if (!packet.hasRemaining(runSpeed ? 9 : 8)) return false;
    counter = packet.readUInt32();
    if (runSpeed) (void)packet.readUInt8();
    speed = packet.readFloat();
    return true;
}

// AC-layout: Unit::SetRooted / SetHover / SetWaterWalking / SetFeatherFall / SetCanFly / SetDisableGravity
// (player branch: packed guid, uint32 counter)
bool parseMoveCounter(network::Packet& packet, uint64_t& guid, uint32_t& counter) {
    if (!packet.hasFullPackedGuid()) return false;
    guid = packet.readPackedGuid();
    if (!packet.hasRemaining(4)) return false;
    counter = packet.readUInt32();
    return true;
}

// AC-layout: Unit::KnockbackFrom (packed guid, counter, vcos, vsin, speedXY, speedZ)
bool parseMoveKnockBack(network::Packet& packet, MoveKnockBack& out) {
    if (!packet.hasFullPackedGuid()) return false;
    out.guid = packet.readPackedGuid();
    if (!packet.hasRemaining(20)) return false;
    out.counter = packet.readUInt32();
    out.vcos = packet.readFloat();
    out.vsin = packet.readFloat();
    out.hSpeed = packet.readFloat();
    out.vSpeed = packet.readFloat();
    return true;
}

// AC-layout: Unit::SetRooted / SetHover / ... NPC branch (SMSG_SPLINE_MOVE_*: packed guid)
bool parseSplineMoveGuid(network::Packet& packet, uint64_t& guid) {
    if (!packet.hasFullPackedGuid()) return false;
    guid = packet.readPackedGuid();
    return true;
}

// AC-layout: Unit::SetSpeed NPC branch (SMSG_SPLINE_SET_*: packed guid, float speed)
bool parseSplineSpeed(network::Packet& packet, uint64_t& guid, float& speed) {
    if (!packet.hasFullPackedGuid()) return false;
    guid = packet.readPackedGuid();
    if (!packet.hasRemaining(4)) return false;
    speed = packet.readFloat();
    return true;
}

// AC-layout: SMSG_MONSTER_MOVE_TRANSPORT MoveSplineInit::Launch (MoveSplineInit.cpp): packed guid, packed
// transport guid, int8 seat, PacketBuilder::WriteMonsterMove
bool parseMonsterMoveTransport(network::Packet& packet, MonsterMoveTransportData& out) {
    if (!packet.hasFullPackedGuid()) return false;
    out.move.guid = packet.readPackedGuid();
    if (out.move.guid == 0 || !packet.hasFullPackedGuid()) return false;
    out.transportGuid = packet.readPackedGuid();
    if (!packet.hasRemaining(1)) return false;
    out.seat = static_cast<int8_t>(packet.readUInt8());
    return MonsterMoveParser::parseBody(packet, out.move);
}

// AC-layout: HandleForceSpeedChangeAck / HandleMoveFlagChangeOpcode / HandleMoveRootAck / HandleMoveKnockBackAck
// all read packed guid, uint32 counter, ReadMovementInfo first
void writeWotlkForceAckHead(network::Packet& packet, uint64_t guid, uint32_t counter, const MovementInfo& info) {
    packet.writePackedGuid(guid);
    packet.writeUInt32(counter);
    MovementPacket::writeMovementPayload(packet, info);
}

// AC-layout: CMSG_TIME_SYNC_RESP WorldSession::HandleTimeSyncResp: counter >> clientTimestamp
network::Packet buildTimeSyncResp(uint32_t counter, uint32_t clientTicks) {
    network::Packet p(wireOpcode(Opcode::CMSG_TIME_SYNC_RESP));
    p.writeUInt32(counter);
    p.writeUInt32(clientTicks);
    return p;
}

// AC-layout: MSG_MOVE_TIME_SKIPPED WorldSession::HandleMoveTimeSkippedOpcode writes guid.WriteAsPacked() << timeSkipped
bool parseMoveTimeSkipped(network::Packet& packet, uint64_t& guid, uint32_t& skippedMs) {
    if (!packet.hasRemaining(1)) return false;
    guid = packet.readPackedGuid();
    if (!packet.hasRemaining(4)) return false;
    skippedMs = packet.readUInt32();
    return true;
}

// AC-layout: SMSG_SET_PROJECTILE_POSITION WorldSession::HandleUpdateProjectilePosition writes casterGuid << uint8(castCount)
// << float(x) << float(y) << float(z)
bool parseSetProjectilePosition(network::Packet& packet, ProjectilePositionData& out) {
    if (!packet.hasRemaining(21)) return false;
    out.caster = packet.readUInt64(); out.castCount = packet.readUInt8();
    out.x = packet.readFloat(); out.y = packet.readFloat(); out.z = packet.readFloat();
    return true;
}

// AC-layout: CMSG_MOVE_TIME_SKIPPED WorldSession::HandleMoveTimeSkippedOpcode: packed guid >> timeSkipped
network::Packet buildMoveTimeSkipped(uint64_t mover, uint32_t skippedMs) {
    network::Packet p(wireOpcode(Opcode::CMSG_MOVE_TIME_SKIPPED));
    p.writePackedGuid(mover);
    p.writeUInt32(skippedMs);
    return p;
}

// AC-layout: CMSG_SUMMON_RESPONSE WorldSession::HandleSummonResponseOpcode: summoner_guid >> agree
network::Packet buildSummonResponse(uint64_t summoner, bool agree) {
    network::Packet p(wireOpcode(Opcode::CMSG_SUMMON_RESPONSE));
    p.writeUInt64(summoner);
    p.writeUInt8(agree ? 1 : 0);
    return p;
}

// AC-layout: CMSG_REQUEST_VEHICLE_SWITCH_SEAT WorldSession::HandleChangeSeatsOnControlledVehicle: packed guid >> int8
network::Packet buildRequestVehicleSwitchSeat(uint64_t vehicle, int8_t seat) {
    network::Packet p(wireOpcode(Opcode::CMSG_REQUEST_VEHICLE_SWITCH_SEAT));
    p.writePackedGuid(vehicle);
    p.writeUInt8(static_cast<uint8_t>(seat));
    return p;
}

// AC-layout: CMSG_CONTROLLER_EJECT_PASSENGER WorldSession::HandleEjectPassenger: uint64 guid
network::Packet buildControllerEjectPassenger(uint64_t passenger) {
    network::Packet p(wireOpcode(Opcode::CMSG_CONTROLLER_EJECT_PASSENGER));
    p.writeUInt64(passenger);
    return p;
}

// AC-layout: CMSG_CHANGE_SEATS_ON_CONTROLLED_VEHICLE HandleChangeSeatsOnControlledVehicle: accessory packed, int8 seat
void writeChangeSeatsTrailer(network::Packet& packet, uint64_t accessory, int8_t seat) {
    packet.writePackedGuid(accessory);
    packet.writeUInt8(static_cast<uint8_t>(seat));
}

// AC-layout: WorldSession::HandleMoveFlagChangeOpcode (MiscHandler.cpp) reads uint32 isApplied
// unless the opcode is CMSG_MOVE_GRAVITY_DISABLE_ACK or CMSG_MOVE_GRAVITY_ENABLE_ACK
bool wotlkFlagAckHasApplied(Opcode ackOpcode) {
    return ackOpcode == Opcode::CMSG_MOVE_HOVER_ACK || ackOpcode == Opcode::CMSG_MOVE_FEATHER_FALL_ACK ||
           ackOpcode == Opcode::CMSG_MOVE_WATER_WALK_ACK || ackOpcode == Opcode::CMSG_MOVE_SET_CAN_FLY_ACK;
}

} // namespace game
} // namespace wowee
