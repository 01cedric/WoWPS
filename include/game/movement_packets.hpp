#pragma once

#include <cstdint>

#include "game/world_packets.hpp"

namespace wowee {
namespace network { class Packet; }
namespace game {

/**
 * 4.1890 WotLK (3.3.5a) movement packets, read and written the way
 * AzerothCore 4e80596 writes and reads them. They used to be read inline in
 * MovementHandler, where nothing could check them; the handlers call these now
 * and a test builds each packet in AC's order (tools/tests/wotlk_server_packets_ac_test.cpp,
 * wotlk_client_packets_ac_test.cpp).
 *
 * Each parser returns false when a field it needs is not on the wire.
 */

/// The MovementInfo body (no guid): WorldSession::WriteMovementInfo /
/// ReadMovementInfo, WorldSession.cpp. uint32 flags, uint16 flags2, uint32 time,
/// x y z o; ONTRANSPORT: packed transport guid, x y z o, uint32 time, int8 seat,
/// INTERPOLATED_MOVEMENT (flags2 0x400): uint32 time2; SWIMMING|FLYING or
/// flags2 ALWAYS_ALLOW_PITCHING (0x20): float pitch; uint32 fallTime; FALLING:
/// zspeed, sin, cos, xyspeed; SPLINE_ELEVATION (0x04000000): float.
bool readWotlkMovementInfo(network::Packet& packet, MovementInfo& info);

/// MSG_MOVE_* relayed to observers: WriteMovementInfo (packed mover guid +
/// MovementInfo) - HandleMovementOpcodes, HandleMoveRootAck,
/// HandleMoveFlagChangeOpcode (MSG_MOVE_HOVER/FEATHER_FALL/WATER_WALK/
/// UPDATE_CAN_FLY/GRAVITY_CHNG).
bool parseMovementRelay(network::Packet& packet, uint64_t& guid, MovementInfo& info);

/// MSG_MOVE_SET_*_SPEED / TURN_RATE / PITCH_RATE and MSG_MOVE_SET_COLLISION_HGT:
/// HandleForceSpeedChangeAck, WriteMovementInfo then float newspeed.
bool parseMovementValueRelay(network::Packet& packet, uint64_t& guid, MovementInfo& info, float& value);

/// MSG_MOVE_KNOCK_BACK: HandleMoveKnockBackAck, WriteMovementInfo then
/// jump.sinAngle, jump.cosAngle, jump.xyspeed, jump.zspeed.
struct KnockBackRelay { float sinAngle = 0, cosAngle = 0, xySpeed = 0, zSpeed = 0; };
bool parseKnockBackRelay(network::Packet& packet, uint64_t& guid, MovementInfo& info, KnockBackRelay& kb);

/// SMSG_FORCE_*_SPEED_CHANGE: Unit::SendSpeedToController, packed guid,
/// uint32 counter, MOVE_RUN only: uint8 0, float speed.
bool parseForceSpeedChange(network::Packet& packet, bool runSpeed, uint64_t& guid, uint32_t& counter,
                           float& speed);

/// SMSG_FORCE_MOVE_ROOT/UNROOT (Unit::SetControlled -> SetRooted) and the
/// SMSG_MOVE_* flag toggles (Unit::SetHover/SetWaterWalking/SetFeatherFall/
/// SetCanFly/SetDisableGravity): packed guid, uint32 counter.
bool parseMoveCounter(network::Packet& packet, uint64_t& guid, uint32_t& counter);

/// SMSG_MOVE_KNOCK_BACK: Unit::KnockbackFrom, packed guid, uint32 counter,
/// float vcos, vsin, speedXY, speedZ.
struct MoveKnockBack { uint64_t guid = 0; uint32_t counter = 0; float vcos = 0, vsin = 0, hSpeed = 0, vSpeed = 0; };
bool parseMoveKnockBack(network::Packet& packet, MoveKnockBack& out);

/// SMSG_SPLINE_MOVE_*: packed guid only (Unit::SetRooted, SetHover, SetWaterWalking,
/// SetFeatherFall, SetCanFly, SetDisableGravity, Unit::SetWalk/SetSwim splines).
bool parseSplineMoveGuid(network::Packet& packet, uint64_t& guid);

/// SMSG_SPLINE_SET_*_SPEED / TURN_RATE / PITCH_RATE: Unit::SetSpeed for NPCs,
/// packed guid, float speed.
bool parseSplineSpeed(network::Packet& packet, uint64_t& guid, float& speed);

/// SMSG_MONSTER_MOVE_TRANSPORT: MoveSplineInit::Launch / Stop with a transport, packed mover guid, packed
/// transport guid, int8 seat, then PacketBuilder::WriteMonsterMove / WriteStopMovement as for SMSG_MONSTER_MOVE
/// (positions local to the transport).
struct MonsterMoveTransportData {
    MonsterMoveData move;
    uint64_t transportGuid = 0;
    int8_t seat = -1;
};
bool parseMonsterMoveTransport(network::Packet& packet, MonsterMoveTransportData& out);

/// The force acks a WotLK client sends, read by AzerothCore as packed guid,
/// uint32 counter, ReadMovementInfo, then:
///   speed/collision acks (HandleForceSpeedChangeAck): float newspeed
///   flag acks (HandleMoveFlagChangeOpcode, MiscHandler.cpp): uint32 isApplied,
///     except CMSG_MOVE_GRAVITY_DISABLE_ACK / ENABLE_ACK
///   root and knockback acks (HandleMoveRootAck / HandleMoveKnockBackAck): nothing
void writeWotlkForceAckHead(network::Packet& packet, uint64_t guid, uint32_t counter, const MovementInfo& info);

/// CMSG_TIME_SYNC_RESP, read by AC HandleTimeSyncResp: uint32 counter, uint32 client ticks.
network::Packet buildTimeSyncResp(uint32_t counter, uint32_t clientTicks);
/// CMSG_MOVE_TIME_SKIPPED, AC HandleMoveTimeSkippedOpcode: packed mover guid, uint32 time skipped.
network::Packet buildMoveTimeSkipped(uint64_t mover, uint32_t skippedMs);
/// CMSG_SUMMON_RESPONSE, AC HandleSummonResponseOpcode: uint64 summoner, uint8 agree.
network::Packet buildSummonResponse(uint64_t summoner, bool agree);
/// CMSG_REQUEST_VEHICLE_SWITCH_SEAT, AC HandleChangeSeatsOnControlledVehicle: packed vehicle guid, int8 seat.
network::Packet buildRequestVehicleSwitchSeat(uint64_t vehicle, int8_t seat);
/// CMSG_CONTROLLER_EJECT_PASSENGER, AC HandleEjectPassenger: uint64 passenger.
network::Packet buildControllerEjectPassenger(uint64_t passenger);
/// The trailer of CMSG_CHANGE_SEATS_ON_CONTROLLED_VEHICLE after the mover's movement info (AC
/// HandleChangeSeatsOnControlledVehicle: packed vehicle guid, ReadMovementInfo, packed accessory, int8 seat).
void writeChangeSeatsTrailer(network::Packet& packet, uint64_t accessory, int8_t seat);

/// MSG_MOVE_TIME_SKIPPED (server to client), AC HandleMoveTimeSkippedOpcode's relay to the mover's set: packed mover
/// guid, uint32 time skipped (the mover's movement clock jumped by it).
bool parseMoveTimeSkipped(network::Packet& packet, uint64_t& guid, uint32_t& skippedMs);

/// SMSG_SET_PROJECTILE_POSITION, AC HandleUpdateProjectilePosition: casterGuid (uint64), uint8 castCount, float x, y, z.
struct ProjectilePositionData { uint64_t caster = 0; uint8_t castCount = 0; float x = 0, y = 0, z = 0; };
bool parseSetProjectilePosition(network::Packet& packet, ProjectilePositionData& out);

/// Whether AzerothCore's HandleMoveFlagChangeOpcode reads the trailing uint32
/// isApplied for this ack (every flag ack but the two gravity acks).
bool wotlkFlagAckHasApplied(Opcode ackOpcode);

} // namespace game
} // namespace wowee
