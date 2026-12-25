// 4.1878 P20: the client's WotLK (3.3.5a, build 12340) packet builders in src/game/world_packets*.cpp, each read
// back in the exact order AzerothCore 4e80596 reads it (its WorldSession::Handle* function or the Read() of its
// WorldPackets class, named next to every check). Each block builds the packet with the real builder under the
// real opcode table (Data/expansions/wotlk/opcodes.json), checks the wire opcode, reads the fields the way the
// AzerothCore handler does and checks that nothing is left over - a field the server does not read, or a missing
// one it does, fails here.
//
// Mismatches this test found and 4.1878 fixed in the builders:
//   CMSG_DUEL_ACCEPTED / CMSG_DUEL_CANCELLED  DuelHandler.cpp reads the arbiter guid; the packets were empty
//   CMSG_INSPECT                               MiscHandler.cpp HandleInspectOpcode reads a full uint64, not packed
//   CMSG_MAIL_RETURN_TO_SENDER                 MailHandler.cpp skips a uint64 sender after mailId; it was missing
//   CMSG_SWAP_INV_ITEM                         ItemPackets.cpp SwapInventoryItem::Read: destination, then source
//   CMSG_CHAR_CREATE                           CharacterHandler.cpp reads up to OutfitId; no 1.12 trailer on WotLK
//
// 4.1892 the inline requests became game::request builders (client_request_packets.cpp), tested below; one was wrong:
//   CMSG_LEAVE_BATTLEFIELD                     BattleGroundHandler.cpp HandleBattlefieldLeaveOpcode skips uint8,
//                                              uint8, uint32, uint16 first; the packet was empty, so AC dropped it
// 4.1894 more inline requests became builders; one was wrong:
//   CMSG_DECLINE_CHANNEL_INVITE                AC's HandleChannelDeclineInvite reads nothing; a channel name was sent
//   CMSG_LFG_LEAVE                             AC's WorldPackets::LFG::LFGLeave::Read() reads nothing; three zero
//                                              words were sent and left unread
#include "game/world_packets.hpp"
#include "game/client_request_packets.hpp"
#include "game/gm_survey.hpp"
#include "pipeline/dbc_loader.hpp"
#include "game/movement_packets.hpp"
#include "game/opcode_table.hpp"
#include "game/opcodes.hpp"
#include "network/packet.hpp"
#include <array>
#include <cstdio>
#include <string>
#include <vector>

using namespace wowee;
using namespace wowee::game;

static int failures = 0;
static int checked = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

// The builder's wire opcode is the table's, and the table maps it at all.
static void op(const network::Packet& p, LogicalOpcode lop, const char* name) {
    ++checked;
    uint16_t w = wireOpcode(lop);
    if (w == 0xFFFF || p.getOpcode() != w) {
        std::fprintf(stderr, "FAIL opcode %s: packet 0x%X table 0x%X\n", name, p.getOpcode(), w);
        ++failures;
    }
}
// Everything AzerothCore reads has been read, and nothing more is on the wire.
static void end(const network::Packet& p, const char* name) {
    if (p.getReadPos() != p.getSize()) {
        std::fprintf(stderr, "FAIL %s: %zu unread / missing bytes\n", name, p.getSize() - p.getReadPos());
        ++failures;
    }
}
#define OP(p, X) op(p, Opcode::X, #X)
#define END(p, X) end(p, #X)

static const uint64_t G1 = 0xF130000000001234ull;
static const uint64_t G2 = 0x0000000000000042ull;

// Packets with no body: AzerothCore's handler reads nothing (handler named per opcode).
static void emptyPacket(const network::Packet& p, LogicalOpcode lop, const char* name) {
    op(p, lop, name);
    end(p, name);
}
#define EMPTY(expr, X) emptyPacket(expr, Opcode::X, #X)

// One guid and nothing else: AzerothCore `recvData >> guid`.
static void guidOnly(network::Packet p, LogicalOpcode lop, const char* name, uint64_t g) {
    op(p, lop, name);
    CHECK(p.readUInt64() == g);
    end(p, name);
}
#define GUID(expr, X, g) guidOnly(expr, Opcode::X, #X, g)

static void authCharacter() {
    {   // CMSG_CHAR_CREATE - CharacterHandler.cpp HandleCharCreateOpcode:
        // Name >> Race >> Class >> Gender >> Skin >> Face >> HairStyle >> HairColor >> FacialHair >> OutfitId
        CharCreateData d;
        d.name = "Arthas"; d.race = Race::HUMAN; d.characterClass = Class::WARRIOR; d.gender = Gender::FEMALE;
        d.skin = 2; d.face = 3; d.hairStyle = 4; d.hairColor = 5; d.facialHair = 6;
        auto p = CharCreatePacket::build(d);
        OP(p, CMSG_CHAR_CREATE);
        CHECK(p.readString() == "Arthas");
        CHECK(p.readUInt8() == 1); CHECK(p.readUInt8() == 1); CHECK(p.readUInt8() == 1);
        CHECK(p.readUInt8() == 2); CHECK(p.readUInt8() == 3); CHECK(p.readUInt8() == 4);
        CHECK(p.readUInt8() == 5); CHECK(p.readUInt8() == 6); CHECK(p.readUInt8() == 0);
        END(p, CMSG_CHAR_CREATE);
        auto c = CharCreatePacket::build(d, true);   // the 1.12 trailer stays for classic-like servers
        CHECK(c.getSize() == p.getSize() + 4);
    }
    {   // CMSG_CHAR_RENAME - CharacterHandler.cpp HandleCharRenameOpcode: renameInfo->Guid >> renameInfo->Name
        auto p = CharRenamePacket::build(G1, "Uther");
        OP(p, CMSG_CHAR_RENAME); CHECK(p.readUInt64() == G1); CHECK(p.readString() == "Uther"); END(p, CMSG_CHAR_RENAME);
    }
    {   // CMSG_CHAR_CUSTOMIZE - CharacterHandler.cpp HandleCharCustomize: Guid, then Name >> Gender >> Skin >> HairColor
        // >> HairStyle >> FacialHair >> Face
        CharCustomizeData c;
        c.name = "Uther"; c.gender = 1; c.skin = 2; c.face = 3; c.hairStyle = 4; c.hairColor = 5; c.facialHair = 6;
        auto p = CharCustomizePacket::build(G1, c);
        OP(p, CMSG_CHAR_CUSTOMIZE);
        CHECK(p.readUInt64() == G1); CHECK(p.readString() == "Uther");
        CHECK(p.readUInt8() == 1); CHECK(p.readUInt8() == 2); CHECK(p.readUInt8() == 5);
        CHECK(p.readUInt8() == 4); CHECK(p.readUInt8() == 6); CHECK(p.readUInt8() == 3);
        END(p, CMSG_CHAR_CUSTOMIZE);
    }
    EMPTY(CharEnumPacket::build(), CMSG_CHAR_ENUM);                       // HandleCharEnumOpcode reads nothing
    GUID(PlayerLoginPacket::build(G1), CMSG_PLAYER_LOGIN, G1);           // HandlePlayerLoginOpcode: playerGuid
    {   // CMSG_SHOWING_CLOAK / CMSG_SHOWING_HELM - CharacterPackets.cpp ShowingCloak/ShowingHelm::Read: bool
        auto c = ShowingCloakPacket::build(true);
        OP(c, CMSG_SHOWING_CLOAK); CHECK(c.readUInt8() == 1); END(c, CMSG_SHOWING_CLOAK);
        auto h = ShowingHelmPacket::build(false);
        OP(h, CMSG_SHOWING_HELM); CHECK(h.readUInt8() == 0); END(h, CMSG_SHOWING_HELM);
    }
    {   // CMSG_ALTER_APPEARANCE - CharacterHandler.cpp HandleAlterAppearance: Hair >> Color >> FacialHair >> SkinColor
        auto p = AlterAppearancePacket::build(11, 12, 13, 14);
        OP(p, CMSG_ALTER_APPEARANCE);
        CHECK(p.readUInt32() == 11); CHECK(p.readUInt32() == 12); CHECK(p.readUInt32() == 13); CHECK(p.readUInt32() == 14);
        END(p, CMSG_ALTER_APPEARANCE);
    }
}

static void worldSession() {
    {   // CMSG_COMPLAIN - MiscPackets.cpp Complain::Read, SpamType 1 (chat):
        // SpamType >> SpammerGuid >> Unk1 >> MailIdOrMessageType >> ChannelId >> SecondsSinceMessage >> Description
        auto p = ComplainPacket::build(G1, "spam");
        OP(p, CMSG_COMPLAIN);
        CHECK(p.readUInt8() == 1); CHECK(p.readUInt64() == G1);
        p.readUInt32(); p.readUInt32(); p.readUInt32(); p.readUInt32();
        CHECK(p.readString() == "spam");
        END(p, CMSG_COMPLAIN);
    }
    {   // CMSG_CREATURE_QUERY / CMSG_GAMEOBJECT_QUERY / CMSG_PAGE_TEXT_QUERY - QueryHandler.cpp: entry >> guid
        auto c = CreatureQueryPacket::build(100, G1);
        OP(c, CMSG_CREATURE_QUERY); CHECK(c.readUInt32() == 100); CHECK(c.readUInt64() == G1); END(c, CMSG_CREATURE_QUERY);
        auto g = GameObjectQueryPacket::build(200, G1);
        OP(g, CMSG_GAMEOBJECT_QUERY); CHECK(g.readUInt32() == 200); CHECK(g.readUInt64() == G1); END(g, CMSG_GAMEOBJECT_QUERY);
        auto t = PageTextQueryPacket::build(300, G1);       // HandlePageTextQueryOpcode: pageID, read_skip<uint64>
        OP(t, CMSG_PAGE_TEXT_QUERY); CHECK(t.readUInt32() == 300); CHECK(t.readUInt64() == G1); END(t, CMSG_PAGE_TEXT_QUERY);
    }
    GUID(InspectPacket::build(G1), CMSG_INSPECT, G1);                    // HandleInspectOpcode: guid (8 bytes)
    GUID(NameQueryPacket::build(G1), CMSG_NAME_QUERY, G1);               // QueryPackets.cpp NameQuery::Read: Guid
    {   // CMSG_QUERY_INSPECT_ACHIEVEMENTS - MiscHandler.cpp HandleQueryInspectAchievements: guid.ReadAsPacked()
        auto p = QueryInspectAchievementsPacket::build(G1);
        OP(p, CMSG_QUERY_INSPECT_ACHIEVEMENTS); CHECK(p.readPackedGuid() == G1); END(p, CMSG_QUERY_INSPECT_ACHIEVEMENTS);
    }
    EMPTY(QueryTimePacket::build(), CMSG_QUERY_TIME);                    // HandleQueryTimeOpcode reads nothing
    EMPTY(LogoutRequestPacket::build(), CMSG_LOGOUT_REQUEST);            // HandleLogoutRequestOpcode reads nothing
    EMPTY(LogoutCancelPacket::build(), CMSG_LOGOUT_CANCEL);              // HandleLogoutCancelOpcode reads nothing
    EMPTY(TogglePvpPacket::build(), CMSG_TOGGLE_PVP);                    // HandleTogglePvP: optional bool, none sent
    GUID(ReclaimCorpsePacket::build(G1), CMSG_RECLAIM_CORPSE, G1);       // HandleReclaimCorpseOpcode: guid
    {   // CMSG_REPOP_REQUEST - MiscHandler.cpp HandleRepopRequestOpcode: read_skip<uint8>
        auto p = RepopRequestPacket::build();
        OP(p, CMSG_REPOP_REQUEST); p.readUInt8(); END(p, CMSG_REPOP_REQUEST);
    }
    {   // CMSG_RESURRECT_RESPONSE - MiscHandler.cpp HandleResurrectResponseOpcode: guid >> status
        auto p = ResurrectResponsePacket::build(G1, true);
        OP(p, CMSG_RESURRECT_RESPONSE); CHECK(p.readUInt64() == G1); CHECK(p.readUInt8() == 1); END(p, CMSG_RESURRECT_RESPONSE);
    }
    {   // CMSG_SET_ACTION_BUTTON - MiscHandler.cpp HandleSetActionButtonOpcode: button >> packetData
        // (ACTION_BUTTON_ACTION = low 24 bits, ACTION_BUTTON_TYPE = high 8: 0 spell, 0x40 macro, 0x80 item)
        auto p = SetActionButtonPacket::build(7, 2, 6948, false);
        OP(p, CMSG_SET_ACTION_BUTTON);
        CHECK(p.readUInt8() == 7);
        uint32_t packed = p.readUInt32();
        CHECK((packed & 0x00FFFFFFu) == 6948); CHECK((packed >> 24) == 0x80);
        END(p, CMSG_SET_ACTION_BUTTON);
        // 4.1948 an equipment set: ACTION_BUTTON_EQSET 0x20 (Player.h:224; HandleSetActionButtonOpcode's EQSET case,
        // MiscHandler.cpp:922) with the set's id
        auto q = SetActionButtonPacket::build(12, 4, 3, false);
        OP(q, CMSG_SET_ACTION_BUTTON);
        CHECK(q.readUInt8() == 12);
        const uint32_t eq = q.readUInt32();
        CHECK((eq & 0x00FFFFFFu) == 3); CHECK((eq >> 24) == 0x20);
        END(q, CMSG_SET_ACTION_BUTTON);
    }
    GUID(SetSelectionPacket::build(G1), CMSG_SET_SELECTION, G1);         // HandleSetSelectionOpcode: guid
    {   // CMSG_SET_TITLE - MiscHandler.cpp HandleSetTitleOpcode: int32 title
        auto p = SetTitlePacket::build(-1);
        OP(p, CMSG_SET_TITLE); CHECK(static_cast<int32_t>(p.readUInt32()) == -1); END(p, CMSG_SET_TITLE);
    }
    {   // CMSG_STANDSTATECHANGE - MiscHandler.cpp HandleStandStateChangeOpcode: uint32 animstate
        auto p = StandStateChangePacket::build(1);
        OP(p, CMSG_STANDSTATECHANGE); CHECK(p.readUInt32() == 1); END(p, CMSG_STANDSTATECHANGE);
    }
    {   // CMSG_WHO - MiscHandler.cpp HandleWhoOpcode: levelMin >> levelMax >> name >> guild >> racemask
        // >> classmask >> zonesCount (zone ids) >> strCount (strings)
        auto p = WhoPacket::build(10, 80, "Jaina", "Kirin Tor", 0x1, 0x8, 0);
        OP(p, CMSG_WHO);
        CHECK(p.readUInt32() == 10); CHECK(p.readUInt32() == 80);
        CHECK(p.readString() == "Jaina"); CHECK(p.readString() == "Kirin Tor");
        CHECK(p.readUInt32() == 0x1); CHECK(p.readUInt32() == 0x8);
        CHECK(p.readUInt32() == 0); CHECK(p.readUInt32() == 0);
        END(p, CMSG_WHO);
    }
}

static void movement() {
    {   // CMSG_ACTIVATETAXI - TaxiHandler.cpp HandleActivateTaxiOpcode: guid >> nodes[0] >> nodes[1]
        auto p = ActivateTaxiPacket::build(G1, 2, 5);
        OP(p, CMSG_ACTIVATETAXI);
        CHECK(p.readUInt64() == G1); CHECK(p.readUInt32() == 2); CHECK(p.readUInt32() == 5);
        END(p, CMSG_ACTIVATETAXI);
    }
    {   // CMSG_ACTIVATETAXIEXPRESS - TaxiHandler.cpp HandleActivateTaxiExpressOpcode: guid >> node_count, nodes
        auto p = ActivateTaxiExpressPacket::build(G1, {2, 4, 6});
        OP(p, CMSG_ACTIVATETAXIEXPRESS);
        CHECK(p.readUInt64() == G1); CHECK(p.readUInt32() == 3);
        CHECK(p.readUInt32() == 2); CHECK(p.readUInt32() == 4); CHECK(p.readUInt32() == 6);
        END(p, CMSG_ACTIVATETAXIEXPRESS);
    }
    GUID(SetActiveMoverPacket::build(G1), CMSG_SET_ACTIVE_MOVER, G1);    // HandleSetActiveMoverOpcode: guid
    GUID(TaxiNodeStatusQueryPacket::build(G1), CMSG_TAXINODE_STATUS_QUERY, G1);        // HandleTaxiNodeStatusQueryOpcode
    GUID(TaxiQueryAvailableNodesPacket::build(G1), CMSG_TAXIQUERYAVAILABLENODES, G1);  // HandleTaxiQueryAvailableNodes
}

// ---- 4.1890 movement requests: MovementPacket::build and the force acks (movement_packets.cpp) ----

// WorldSession::ReadMovementInfo (WorldSession.cpp), read here field by field.
static MovementInfo acReadMovementInfo(network::Packet& p) {
    MovementInfo m;
    m.flags = p.readUInt32(); m.flags2 = p.readUInt16(); m.time = p.readUInt32();
    m.x = p.readFloat(); m.y = p.readFloat(); m.z = p.readFloat(); m.orientation = p.readFloat();
    if (m.flags & 0x200) {
        m.transportGuid = p.readPackedGuid();
        m.transportX = p.readFloat(); m.transportY = p.readFloat(); m.transportZ = p.readFloat();
        m.transportO = p.readFloat(); m.transportTime = p.readUInt32();
        m.transportSeat = static_cast<int8_t>(p.readUInt8());
        if (m.flags2 & 0x400) m.transportTime2 = p.readUInt32();
    }
    if ((m.flags & (0x200000 | 0x2000000)) || (m.flags2 & 0x20)) m.pitch = p.readFloat();
    m.fallTime = p.readUInt32();
    if (m.flags & 0x1000) {
        m.jumpVelocity = p.readFloat(); m.jumpSinAngle = p.readFloat(); m.jumpCosAngle = p.readFloat();
        m.jumpXYSpeed = p.readFloat();
    }
    if (m.flags & 0x04000000) m.splineElevation = p.readFloat();
    return m;
}

static std::vector<MovementInfo> clientMoveVariants() {
    std::vector<MovementInfo> v;
    MovementInfo a; a.flags = 0x1; a.time = 500; a.x = 10; a.y = 20; a.z = 30; a.orientation = 1.0f; a.fallTime = 0;
    v.push_back(a);
    MovementInfo t = a; t.flags = 0x200; t.flags2 = 0x400; t.transportGuid = 0x1FC0000000000ABCull;
    t.transportX = 1; t.transportY = 2; t.transportZ = 3; t.transportO = 0.5f; t.transportTime = 500;
    t.transportSeat = 0; t.transportTime2 = 500; v.push_back(t);
    MovementInfo s = a; s.flags = 0x200000; s.pitch = 0.3f; v.push_back(s);
    MovementInfo f = a; f.flags = 0x1000 | 0x04000000; f.fallTime = 250; f.jumpVelocity = -3.0f;
    f.jumpSinAngle = 0.0f; f.jumpCosAngle = 1.0f; f.jumpXYSpeed = 7.0f; f.splineElevation = 1.25f; v.push_back(f);
    return v;
}

static void sameInfo(const MovementInfo& got, const MovementInfo& m) {
    CHECK(got.flags == m.flags); CHECK(got.flags2 == m.flags2); CHECK(got.time == m.time);
    CHECK(got.x == m.x); CHECK(got.orientation == m.orientation); CHECK(got.fallTime == m.fallTime);
    CHECK(got.transportGuid == m.transportGuid); CHECK(got.transportTime2 == m.transportTime2);
    CHECK(got.pitch == m.pitch); CHECK(got.jumpXYSpeed == m.jumpXYSpeed); CHECK(got.splineElevation == m.splineElevation);
}

struct NamedOp { LogicalOpcode op; const char* name; };
#define NOP(X) NamedOp{Opcode::X, #X}

static void movementRequests() {
    const auto variants = clientMoveVariants();
    // MovementPacket::build - AC WorldSession::HandleMovementOpcodes (MovementHandler.cpp): readPackGUID(guid),
    // ReadMovementInfo, nothing after. CMSG_MOVE_SET_FLY, CMSG_MOVE_FALL_RESET and CMSG_MOVE_CHNG_TRANSPORT share it.
    for (const NamedOp& o : {NOP(MSG_MOVE_START_FORWARD), NOP(MSG_MOVE_START_BACKWARD), NOP(MSG_MOVE_STOP),
                             NOP(MSG_MOVE_START_STRAFE_LEFT), NOP(MSG_MOVE_START_STRAFE_RIGHT),
                             NOP(MSG_MOVE_STOP_STRAFE), NOP(MSG_MOVE_JUMP), NOP(MSG_MOVE_START_TURN_LEFT),
                             NOP(MSG_MOVE_START_TURN_RIGHT), NOP(MSG_MOVE_STOP_TURN), NOP(MSG_MOVE_SET_FACING),
                             NOP(MSG_MOVE_FALL_LAND), NOP(MSG_MOVE_HEARTBEAT), NOP(MSG_MOVE_START_SWIM),
                             NOP(MSG_MOVE_STOP_SWIM), NOP(MSG_MOVE_SET_WALK_MODE), NOP(MSG_MOVE_SET_RUN_MODE),
                             NOP(MSG_MOVE_START_PITCH_UP), NOP(MSG_MOVE_START_PITCH_DOWN), NOP(MSG_MOVE_STOP_PITCH),
                             NOP(MSG_MOVE_SET_PITCH), NOP(MSG_MOVE_START_ASCEND), NOP(MSG_MOVE_STOP_ASCEND),
                             NOP(MSG_MOVE_START_DESCEND), NOP(CMSG_MOVE_SET_FLY), NOP(CMSG_MOVE_FALL_RESET),
                             NOP(CMSG_MOVE_CHNG_TRANSPORT)}) {
        for (const auto& m : variants) {
            auto p = MovementPacket::build(o.op, m, G1);
            op(p, o.op, o.name);
            CHECK(p.readPackedGuid() == G1);
            sameInfo(acReadMovementInfo(p), m);
            end(p, o.name);
        }
    }
    // The force acks (MovementHandler::buildForceAck on WotLK = writeWotlkForceAckHead): AC reads packed guid,
    // uint32 counter, ReadMovementInfo, then
    //   HandleForceSpeedChangeAck (MovementHandler.cpp): float newspeed
    for (const NamedOp& o : {NOP(CMSG_FORCE_RUN_SPEED_CHANGE_ACK), NOP(CMSG_FORCE_RUN_BACK_SPEED_CHANGE_ACK),
                             NOP(CMSG_FORCE_WALK_SPEED_CHANGE_ACK), NOP(CMSG_FORCE_SWIM_SPEED_CHANGE_ACK),
                             NOP(CMSG_FORCE_SWIM_BACK_SPEED_CHANGE_ACK), NOP(CMSG_FORCE_FLIGHT_SPEED_CHANGE_ACK),
                             NOP(CMSG_FORCE_FLIGHT_BACK_SPEED_CHANGE_ACK), NOP(CMSG_FORCE_TURN_RATE_CHANGE_ACK),
                             NOP(CMSG_FORCE_PITCH_RATE_CHANGE_ACK), NOP(CMSG_MOVE_SET_COLLISION_HGT_ACK)}) {
        for (const auto& m : variants) {
            network::Packet p(wireOpcode(o.op));
            writeWotlkForceAckHead(p, G1, 9, m); p.writeFloat(7.0f);
            op(p, o.op, o.name);
            CHECK(p.readPackedGuid() == G1); CHECK(p.readUInt32() == 9);
            sameInfo(acReadMovementInfo(p), m); CHECK(p.readFloat() == 7.0f);
            end(p, o.name);
        }
    }
    //   HandleMoveFlagChangeOpcode (MiscHandler.cpp): uint32 isApplied, except the two gravity acks
    for (const NamedOp& o : {NOP(CMSG_MOVE_HOVER_ACK), NOP(CMSG_MOVE_FEATHER_FALL_ACK), NOP(CMSG_MOVE_WATER_WALK_ACK),
                             NOP(CMSG_MOVE_SET_CAN_FLY_ACK), NOP(CMSG_MOVE_GRAVITY_DISABLE_ACK),
                             NOP(CMSG_MOVE_GRAVITY_ENABLE_ACK)}) {
        const bool applied = o.op != Opcode::CMSG_MOVE_GRAVITY_DISABLE_ACK && o.op != Opcode::CMSG_MOVE_GRAVITY_ENABLE_ACK;
        CHECK(wotlkFlagAckHasApplied(o.op) == applied);
        network::Packet p(wireOpcode(o.op));
        writeWotlkForceAckHead(p, G1, 4, variants[0]);
        if (wotlkFlagAckHasApplied(o.op)) p.writeUInt32(1);   // what handleForceMoveFlagChange appends
        op(p, o.op, o.name);
        CHECK(p.readPackedGuid() == G1); CHECK(p.readUInt32() == 4); sameInfo(acReadMovementInfo(p), variants[0]);
        if (applied) CHECK(p.readUInt32() == 1);
        end(p, o.name);
    }
    //   HandleMoveRootAck / HandleMoveKnockBackAck (MovementHandler.cpp): nothing after the movement info
    for (const NamedOp& o : {NOP(CMSG_FORCE_MOVE_ROOT_ACK), NOP(CMSG_FORCE_MOVE_UNROOT_ACK), NOP(CMSG_MOVE_KNOCK_BACK_ACK)}) {
        network::Packet p(wireOpcode(o.op));
        writeWotlkForceAckHead(p, G1, 2, variants[1]);
        op(p, o.op, o.name);
        CHECK(p.readPackedGuid() == G1); CHECK(p.readUInt32() == 2); sameInfo(acReadMovementInfo(p), variants[1]);
        end(p, o.name);
    }
    {   // CMSG_TIME_SYNC_RESP - MovementHandler.cpp HandleTimeSyncResp: counter >> clientTimestamp
        auto p = buildTimeSyncResp(3, 123456);
        OP(p, CMSG_TIME_SYNC_RESP); CHECK(p.readUInt32() == 3); CHECK(p.readUInt32() == 123456);
        END(p, CMSG_TIME_SYNC_RESP);
    }
    {   // CMSG_MOVE_TIME_SKIPPED - HandleMoveTimeSkippedOpcode: packed guid >> timeSkipped
        auto p = buildMoveTimeSkipped(G1, 1500);
        OP(p, CMSG_MOVE_TIME_SKIPPED); CHECK(p.readPackedGuid() == G1); CHECK(p.readUInt32() == 1500);
        END(p, CMSG_MOVE_TIME_SKIPPED);
    }
    {   // CMSG_SUMMON_RESPONSE - HandleSummonResponseOpcode: summoner_guid (uint64) >> agree (bool)
        auto p = buildSummonResponse(G1, true);
        OP(p, CMSG_SUMMON_RESPONSE); CHECK(p.readUInt64() == G1); CHECK(p.readUInt8() == 1);
        END(p, CMSG_SUMMON_RESPONSE);
    }
    {   // CMSG_REQUEST_VEHICLE_SWITCH_SEAT - VehicleHandler.cpp HandleChangeSeatsOnControlledVehicle: packed guid, int8
        auto p = buildRequestVehicleSwitchSeat(G1, 3);
        OP(p, CMSG_REQUEST_VEHICLE_SWITCH_SEAT); CHECK(p.readPackedGuid() == G1); CHECK(p.readUInt8() == 3);
        END(p, CMSG_REQUEST_VEHICLE_SWITCH_SEAT);
    }
    {   // CMSG_CONTROLLER_EJECT_PASSENGER - VehicleHandler.cpp HandleEjectPassenger: uint64 guid
        auto p = buildControllerEjectPassenger(G2);
        OP(p, CMSG_CONTROLLER_EJECT_PASSENGER); CHECK(p.readUInt64() == G2);
        END(p, CMSG_CONTROLLER_EJECT_PASSENGER);
    }
    {   // CMSG_CHANGE_SEATS_ON_CONTROLLED_VEHICLE - HandleChangeSeatsOnControlledVehicle: packed vehicle guid,
        // ReadMovementInfo, packed accessory, int8 seat (sendMovementFor + writeChangeSeatsTrailer)
        auto p = MovementPacket::build(Opcode::CMSG_CHANGE_SEATS_ON_CONTROLLED_VEHICLE, variants[0], G1);
        writeChangeSeatsTrailer(p, 0, -1);
        OP(p, CMSG_CHANGE_SEATS_ON_CONTROLLED_VEHICLE);
        CHECK(p.readPackedGuid() == G1); sameInfo(acReadMovementInfo(p), variants[0]);
        CHECK(p.readPackedGuid() == 0); CHECK(static_cast<int8_t>(p.readUInt8()) == -1);
        END(p, CMSG_CHANGE_SEATS_ON_CONTROLLED_VEHICLE);
    }
    {   // CMSG_GOSSIP_SELECT_OPTION - NPCHandler.cpp HandleGossipSelectOptionOpcode: guid >> menuId >> gossipListId,
        // then the code string only when the option is coded
        auto p = GossipSelectOptionPacket::build(G1, 4321, 1);
        OP(p, CMSG_GOSSIP_SELECT_OPTION);
        CHECK(p.readUInt64() == G1); CHECK(p.readUInt32() == 4321); CHECK(p.readUInt32() == 1);
        END(p, CMSG_GOSSIP_SELECT_OPTION);
        auto c = GossipSelectOptionPacket::build(G1, 4321, 2, "secret");
        c.readUInt64(); c.readUInt32(); c.readUInt32(); CHECK(c.readString() == "secret");
        END(c, CMSG_GOSSIP_SELECT_OPTION);
    }
}

static void combatSpells() {
    EMPTY(AttackStopPacket::build(), CMSG_ATTACKSTOP);                   // HandleAttackStopOpcode reads nothing
    GUID(AttackSwingPacket::build(G1), CMSG_ATTACKSWING, G1);            // HandleAttackSwingOpcode: guid
    {   // CMSG_CANCEL_AURA - SpellHandler.cpp HandleCancelAuraOpcode: spellId
        auto p = CancelAuraPacket::build(1459);
        OP(p, CMSG_CANCEL_AURA); CHECK(p.readUInt32() == 1459); END(p, CMSG_CANCEL_AURA);
    }
    {   // CMSG_CAST_SPELL - SpellHandler.cpp HandleCastSpellOpcode: castCount >> spellId >> castFlags, then
        // SpellCastTargets::Read: uint32 targetMask, packed unit guid for TARGET_FLAG_UNIT (0x2)
        auto p = CastSpellPacket::build(133, G2, 3);
        OP(p, CMSG_CAST_SPELL);
        CHECK(p.readUInt8() == 3); CHECK(p.readUInt32() == 133); CHECK(p.readUInt8() == 0);
        CHECK(p.readUInt32() == 0x2); CHECK(p.readPackedGuid() == G2);
        END(p, CMSG_CAST_SPELL);
        auto s = CastSpellPacket::build(133, 0, 4);                      // no target: TARGET_FLAG_NONE, nothing after
        s.readUInt8(); s.readUInt32(); s.readUInt8(); CHECK(s.readUInt32() == 0); END(s, CMSG_CAST_SPELL);
        // 4.1945 TARGET_FLAG_TRADE_ITEM (0x1000): the packed item "guid" is the trade slot, TRADE_SLOT_NONTRADED 6
        // (SpellCastTargets::Update, Spell.cpp:489-492)
        auto t = CastSpellPacket::buildTradeItemTarget(27924, 1);
        OP(t, CMSG_CAST_SPELL);
        CHECK(t.readUInt8() == 1); CHECK(t.readUInt32() == 27924); CHECK(t.readUInt8() == 0);
        CHECK(t.readUInt32() == 0x1000); CHECK(t.readPackedGuid() == 6);
        END(t, CMSG_CAST_SPELL);
    }
    {   // CMSG_PET_CAST_SPELL - PetHandler.cpp HandlePetCastSpellOpcode: guid >> castCount >> spellId >> castFlags, then
        // Spell.cpp SpellCastTargets::Read: targetMask; TARGET_FLAG_DEST_LOCATION (0x40) -> packed transport guid,
        // position x, y, z when it is empty
        auto p = PetCastSpellPacket::buildAtLocation(G1, 33395, 1.5f, -2.5f, 30.0f, 2);
        OP(p, CMSG_PET_CAST_SPELL);
        CHECK(p.readUInt64() == G1); CHECK(p.readUInt8() == 2); CHECK(p.readUInt32() == 33395); CHECK(p.readUInt8() == 0);
        CHECK(p.readUInt32() == 0x40); CHECK(p.readPackedGuid() == 0);
        CHECK(p.readFloat() == 1.5f); CHECK(p.readFloat() == -2.5f); CHECK(p.readFloat() == 30.0f);
        END(p, CMSG_PET_CAST_SPELL);
    }
    {   // CMSG_PET_SET_ACTION - PetHandler.cpp HandlePetSetAction: petguid; count = (size == 24) ? 2 : 1;
        // position[i] >> data[i]
        auto p = PetSetActionPacket::buildSwap(G1, 3, 0xC1000085u, 4, 0x81000011u);
        OP(p, CMSG_PET_SET_ACTION);
        CHECK(p.getSize() == 24);
        CHECK(p.readUInt64() == G1);
        CHECK(p.readUInt32() == 3); CHECK(p.readUInt32() == 0xC1000085u);
        CHECK(p.readUInt32() == 4); CHECK(p.readUInt32() == 0x81000011u);
        END(p, CMSG_PET_SET_ACTION);
    }
    GUID(DismissCritterPacket::build(G1), CMSG_DISMISS_CRITTER, G1);     // PetPackets.cpp DismissCritter::Read
    GUID(GameObjectUsePacket::build(G1), CMSG_GAMEOBJ_USE, G1);          // HandleGameObjectUseOpcode: guid
    {   // CMSG_LEARN_TALENT - SkillHandler.cpp HandleLearnTalentOpcode: talent_id >> requested_rank (0-based)
        auto p = LearnTalentPacket::build(1234, 2);
        OP(p, CMSG_LEARN_TALENT); CHECK(p.readUInt32() == 1234); CHECK(p.readUInt32() == 1); END(p, CMSG_LEARN_TALENT);
    }
    {   // CMSG_OPEN_ITEM - SpellHandler.cpp HandleOpenItemOpcode: bagIndex >> slot
        auto p = OpenItemPacket::build(255, 23);
        OP(p, CMSG_OPEN_ITEM); CHECK(p.readUInt8() == 255); CHECK(p.readUInt8() == 23); END(p, CMSG_OPEN_ITEM);
    }
    {   // CMSG_PET_RENAME - PetHandler.cpp HandlePetRename: petguid >> name >> isdeclined
        auto p = PetRenamePacket::build(G1, "Misha", 0);
        OP(p, CMSG_PET_RENAME); CHECK(p.readUInt64() == G1); CHECK(p.readString() == "Misha"); CHECK(p.readUInt8() == 0);
        END(p, CMSG_PET_RENAME);
    }
}

static void chatSocialGuild() {
    {   // CMSG_ADD_FRIEND - Socialhandler.cpp HandleAddFriendOpcode: friendName >> friendNote
        auto p = AddFriendPacket::build("Thrall", "warchief");
        OP(p, CMSG_ADD_FRIEND); CHECK(p.readString() == "Thrall"); CHECK(p.readString() == "warchief"); END(p, CMSG_ADD_FRIEND);
    }
    {   // CMSG_ADD_IGNORE - Socialhandler.cpp HandleAddIgnoreOpcode: ignoreName
        auto p = AddIgnorePacket::build("Garrosh");
        OP(p, CMSG_ADD_IGNORE); CHECK(p.readString() == "Garrosh"); END(p, CMSG_ADD_IGNORE);
    }
    GUID(DelFriendPacket::build(G1), CMSG_DEL_FRIEND, G1);               // HandleDelFriendOpcode: FriendGUID
    GUID(DelIgnorePacket::build(G1), CMSG_DEL_IGNORE, G1);               // HandleDelIgnoreOpcode: IgnoreGUID
    {   // CMSG_SET_CONTACT_NOTES - Socialhandler.cpp HandleSetContactNotesOpcode: guid >> note
        auto p = SetContactNotesPacket::build(G1, "n");
        OP(p, CMSG_SET_CONTACT_NOTES); CHECK(p.readUInt64() == G1); CHECK(p.readString() == "n"); END(p, CMSG_SET_CONTACT_NOTES);
    }
    // Guild requests with no body (GuildHandler.cpp HandleGuild*Opcode read nothing).
    EMPTY(GuildAcceptPacket::build(), CMSG_GUILD_ACCEPT);
    EMPTY(GuildDeclineInvitationPacket::build(), CMSG_GUILD_DECLINE);
    EMPTY(GuildDelRankPacket::build(), CMSG_GUILD_DEL_RANK);
    EMPTY(GuildDisbandPacket::build(), CMSG_GUILD_DISBAND);
    EMPTY(GuildInfoPacket::build(), CMSG_GUILD_INFO);
    EMPTY(GuildLeavePacket::build(), CMSG_GUILD_LEAVE);
    EMPTY(GuildRosterPacket::build(), CMSG_GUILD_ROSTER);
    // One-string guild requests (GuildPackets.cpp *::Read reads exactly one string).
    struct S { network::Packet p; LogicalOpcode op; const char* name; };
    std::vector<S> strings = {
        {GuildAddRankPacket::build("Officer"), Opcode::CMSG_GUILD_ADD_RANK, "CMSG_GUILD_ADD_RANK"},       // GuildAddRank: Name
        {GuildCreatePacket::build("Officer"), Opcode::CMSG_GUILD_CREATE, "CMSG_GUILD_CREATE"},            // GuildCreate: GuildName
        {GuildDemotePacket::build("Officer"), Opcode::CMSG_GUILD_DEMOTE, "CMSG_GUILD_DEMOTE"},            // GuildDemoteMember: Demotee
        {GuildInvitePacket::build("Officer"), Opcode::CMSG_GUILD_INVITE, "CMSG_GUILD_INVITE"},            // GuildInviteByName: Name
        {GuildLeaderPacket::build("Officer"), Opcode::CMSG_GUILD_LEADER, "CMSG_GUILD_LEADER"},            // GuildSetGuildMaster: NewMasterName
        {GuildMotdPacket::build("Officer"), Opcode::CMSG_GUILD_MOTD, "CMSG_GUILD_MOTD"},                  // GuildUpdateMotdText: MotdText
        {GuildPromotePacket::build("Officer"), Opcode::CMSG_GUILD_PROMOTE, "CMSG_GUILD_PROMOTE"},         // GuildPromoteMember: Promotee
        {GuildRemovePacket::build("Officer"), Opcode::CMSG_GUILD_REMOVE, "CMSG_GUILD_REMOVE"},            // GuildOfficerRemoveMember: Removee
    };
    for (auto& s : strings) { op(s.p, s.op, s.name); CHECK(s.p.readString() == "Officer"); end(s.p, s.name); }
    {   // CMSG_GUILD_SET_PUBLIC_NOTE / CMSG_GUILD_SET_OFFICER_NOTE - GuildPackets.cpp GuildSetMemberNote: NoteeName >> Note
        auto a = GuildSetPublicNotePacket::build("Jaina", "pub");
        OP(a, CMSG_GUILD_SET_PUBLIC_NOTE); CHECK(a.readString() == "Jaina"); CHECK(a.readString() == "pub"); END(a, CMSG_GUILD_SET_PUBLIC_NOTE);
        auto b = GuildSetOfficerNotePacket::build("Jaina", "off");
        OP(b, CMSG_GUILD_SET_OFFICER_NOTE); CHECK(b.readString() == "Jaina"); CHECK(b.readString() == "off"); END(b, CMSG_GUILD_SET_OFFICER_NOTE);
    }
    {   // CMSG_GUILD_QUERY - GuildPackets.cpp QueryGuildInfo::Read: GuildId
        auto p = GuildQueryPacket::build(77);
        OP(p, CMSG_GUILD_QUERY); CHECK(p.readUInt32() == 77); END(p, CMSG_GUILD_QUERY);
    }
    {   // CMSG_GUILD_BANK_BUY_TAB - GuildBankBuyTab::Read: Banker >> BankTab
        auto p = GuildBankBuyTabPacket::build(G1, 2);
        OP(p, CMSG_GUILD_BANK_BUY_TAB); CHECK(p.readUInt64() == G1); CHECK(p.readUInt8() == 2); END(p, CMSG_GUILD_BANK_BUY_TAB);
    }
    {   // CMSG_GUILD_BANK_DEPOSIT_MONEY / CMSG_GUILD_BANK_WITHDRAW_MONEY - Banker >> Money (uint32)
        auto d = GuildBankDepositMoneyPacket::build(G1, 5000);
        OP(d, CMSG_GUILD_BANK_DEPOSIT_MONEY); CHECK(d.readUInt64() == G1); CHECK(d.readUInt32() == 5000); END(d, CMSG_GUILD_BANK_DEPOSIT_MONEY);
        auto w = GuildBankWithdrawMoneyPacket::build(G1, 6000);
        OP(w, CMSG_GUILD_BANK_WITHDRAW_MONEY); CHECK(w.readUInt64() == G1); CHECK(w.readUInt32() == 6000); END(w, CMSG_GUILD_BANK_WITHDRAW_MONEY);
    }
    {   // CMSG_GUILD_BANK_QUERY_TAB - GuildBankQueryTab::Read: Banker >> Tab >> FullUpdate
        auto p = GuildBankQueryTabPacket::build(G1, 3, true);
        OP(p, CMSG_GUILD_BANK_QUERY_TAB); CHECK(p.readUInt64() == G1); CHECK(p.readUInt8() == 3); CHECK(p.readUInt8() == 1);
        END(p, CMSG_GUILD_BANK_QUERY_TAB);
    }
    {   // CMSG_GUILD_BANK_SWAP_ITEMS - GuildPackets.cpp GuildBankSwapItems::Read, BankOnly = 0 branch:
        // Banker >> BankOnly >> BankTab >> BankSlot >> ItemID >> AutoStore, then
        //   AutoStore: BankItemCount (int32) >> ToSlot (uint8) >> StackCount (int32)
        //   else:      ContainerSlot >> ContainerItemSlot >> ToSlot (uint8) >> StackCount (int32)
        auto a = GuildBankSwapItemsPacket::buildBankToInventory(G1, 1, 9, 0xFF, 0, 5);
        OP(a, CMSG_GUILD_BANK_SWAP_ITEMS);
        CHECK(a.readUInt64() == G1); CHECK(a.readUInt8() == 0); CHECK(a.readUInt8() == 1); CHECK(a.readUInt8() == 9);
        a.readUInt32(); CHECK(a.readUInt8() == 1);
        CHECK(a.readUInt32() == 5); CHECK(a.readUInt8() == 1); a.readUInt32();
        END(a, CMSG_GUILD_BANK_SWAP_ITEMS);
        auto b = GuildBankSwapItemsPacket::buildInventoryToBank(G1, 1, 9, 19, 3, 2);
        CHECK(b.readUInt64() == G1); CHECK(b.readUInt8() == 0); CHECK(b.readUInt8() == 1); CHECK(b.readUInt8() == 9);
        b.readUInt32(); CHECK(b.readUInt8() == 0);
        CHECK(b.readUInt8() == 19); CHECK(b.readUInt8() == 3); CHECK(b.readUInt8() == 0); CHECK(b.readUInt32() == 2);
        END(b, CMSG_GUILD_BANK_SWAP_ITEMS);
    }
    {   // CMSG_SET_GUILD_BANK_TEXT - GuildPackets.cpp GuildBankSetTabText::Read: Tab >> TabText
        auto p = GuildBankSetTabTextPacket::build(2, "rules");
        OP(p, CMSG_SET_GUILD_BANK_TEXT); CHECK(p.readUInt8() == 2); CHECK(p.readString() == "rules"); END(p, CMSG_SET_GUILD_BANK_TEXT);
    }
    {   // CMSG_JOIN_CHANNEL - ChannelHandler.cpp HandleJoinChannel: channelId >> unknown1 >> unknown2 >> name >> password
        auto p = JoinChannelPacket::build("world", "pw");
        OP(p, CMSG_JOIN_CHANNEL);
        p.readUInt32(); p.readUInt8(); p.readUInt8();
        CHECK(p.readString() == "world"); CHECK(p.readString() == "pw");
        END(p, CMSG_JOIN_CHANNEL);
    }
    {   // CMSG_LEAVE_CHANNEL - ChannelHandler.cpp HandleLeaveChannel: unk (uint32) >> channelName
        auto p = LeaveChannelPacket::build("world");
        OP(p, CMSG_LEAVE_CHANNEL); p.readUInt32(); CHECK(p.readString() == "world"); END(p, CMSG_LEAVE_CHANNEL);
    }
    {   // CMSG_PETITION_BUY - PetitionsHandler.cpp HandlePetitionBuyOpcode: guidNPC, skip u32, skip u64, name,
        // skip string, 7 x skip u32, skip u16, 3 x skip u32, 10 x skip string, clientIndex, skip u32
        auto p = PetitionBuyPacket::build(G1, "Ashbringers", 1);
        OP(p, CMSG_PETITION_BUY);
        CHECK(p.readUInt64() == G1); p.readUInt32(); p.readUInt64();
        CHECK(p.readString() == "Ashbringers"); p.readString();
        for (int i = 0; i < 7; ++i) p.readUInt32();
        p.readUInt16();
        for (int i = 0; i < 3; ++i) p.readUInt32();
        for (int i = 0; i < 10; ++i) p.readString();
        CHECK(p.readUInt32() == 1); p.readUInt32();
        END(p, CMSG_PETITION_BUY);
    }
    {   // CMSG_PETITION_QUERY - PetitionsHandler.cpp HandlePetitionQueryOpcode: guildguid (uint32) >> petitionguid
        auto p = PetitionQueryPacket::build(9, G1);
        OP(p, CMSG_PETITION_QUERY); CHECK(p.readUInt32() == 9); CHECK(p.readUInt64() == G1); END(p, CMSG_PETITION_QUERY);
    }
    GUID(PetitionShowlistPacket::build(G1), CMSG_PETITION_SHOWLIST, G1); // HandlePetitionShowListOpcode: guid
    {   // CMSG_TEXT_EMOTE - ChatHandler.cpp HandleTextEmoteOpcode: text_emote >> emoteNum >> guid
        auto p = TextEmotePacket::build(101, G1);
        OP(p, CMSG_TEXT_EMOTE); CHECK(p.readUInt32() == 101); p.readUInt32(); CHECK(p.readUInt64() == G1); END(p, CMSG_TEXT_EMOTE);
    }
}

static void itemsLootTradeMail() {
    EMPTY(AcceptTradePacket::build(), CMSG_ACCEPT_TRADE);                // TradeHandler.cpp: no read
    EMPTY(BeginTradePacket::build(), CMSG_BEGIN_TRADE);
    EMPTY(CancelTradePacket::build(), CMSG_CANCEL_TRADE);
    EMPTY(UnacceptTradePacket::build(), CMSG_UNACCEPT_TRADE);
    EMPTY(LootMoneyPacket::build(), CMSG_LOOT_MONEY);                    // LootHandler.cpp HandleLootMoneyOpcode
    GUID(InitiateTradePacket::build(G1), CMSG_INITIATE_TRADE, G1);       // HandleInitiateTradeOpcode: ID
    GUID(BankerActivatePacket::build(G1), CMSG_BANKER_ACTIVATE, G1);     // HandleBankerActivateOpcode: guid
    GUID(BuyBankSlotPacket::build(G1), CMSG_BUY_BANK_SLOT, G1);          // BankPackets.cpp BuyBankSlot::Read: Banker
    GUID(GetMailListPacket::build(G1), CMSG_GET_MAIL_LIST, G1);          // MailHandler.cpp HandleGetMailList: mailbox
    GUID(LootPacket::build(G1), CMSG_LOOT, G1);                          // HandleLootOpcode: guid
    GUID(LootReleasePacket::build(G1), CMSG_LOOT_RELEASE, G1);           // HandleLootReleaseOpcode: guid
    {   // CMSG_AUCTION_PLACE_BID - AuctionHouseHandler.cpp HandleAuctionPlaceBid: auctioneer >> auctionId >> price
        auto p = AuctionPlaceBidPacket::build(G1, 55, 9999);
        OP(p, CMSG_AUCTION_PLACE_BID); CHECK(p.readUInt64() == G1); CHECK(p.readUInt32() == 55); CHECK(p.readUInt32() == 9999);
        END(p, CMSG_AUCTION_PLACE_BID);
        auto r = AuctionRemoveItemPacket::build(G1, 55);                 // HandleAuctionRemoveItem: auctioneer >> auctionId
        OP(r, CMSG_AUCTION_REMOVE_ITEM); CHECK(r.readUInt64() == G1); CHECK(r.readUInt32() == 55); END(r, CMSG_AUCTION_REMOVE_ITEM);
    }
    // 4.1902 the rest of AuctionHouseHandler.cpp's reads.
    GUID(AuctionHelloPacket::build(G1), MSG_AUCTION_HELLO, G1);           // HandleAuctionHelloOpcode: guid
    {   // CMSG_AUCTION_SELL_ITEM - HandleAuctionSellItem: auctioneer >> itemsCount >> n x (guid >> count) >> bid >>
        // buyout >> etime
        const uint64_t item = 0x4000000000000077ull;
        auto p = AuctionSellItemPacket::build(G1, item, 5, 100, 200, 720);
        OP(p, CMSG_AUCTION_SELL_ITEM); CHECK(p.readUInt64() == G1); CHECK(p.readUInt32() == 1);
        CHECK(p.readUInt64() == item); CHECK(p.readUInt32() == 5);
        CHECK(p.readUInt32() == 100); CHECK(p.readUInt32() == 200); CHECK(p.readUInt32() == 720);
        END(p, CMSG_AUCTION_SELL_ITEM);
    }
    {   // CMSG_AUCTION_LIST_OWNER_ITEMS - HandleAuctionListOwnerItems: guid >> listfrom
        auto p = AuctionListOwnerItemsPacket::build(G1, 3);
        OP(p, CMSG_AUCTION_LIST_OWNER_ITEMS); CHECK(p.readUInt64() == G1); CHECK(p.readUInt32() == 3);
        END(p, CMSG_AUCTION_LIST_OWNER_ITEMS);
    }
    {   // CMSG_AUCTION_LIST_BIDDER_ITEMS - HandleAuctionListBidderItems: guid >> listfrom >> outbiddedCount >> ids,
        // and AC drops the request unless the size is 16 + 4 x outbiddedCount
        auto p = AuctionListBidderItemsPacket::build(G1, 0, {7, 9});
        OP(p, CMSG_AUCTION_LIST_BIDDER_ITEMS); CHECK(p.getSize() == 16 + 2 * 4);
        CHECK(p.readUInt64() == G1); CHECK(p.readUInt32() == 0); CHECK(p.readUInt32() == 2);
        CHECK(p.readUInt32() == 7); CHECK(p.readUInt32() == 9); END(p, CMSG_AUCTION_LIST_BIDDER_ITEMS);
    }
    {   // CMSG_AUTOBANK_ITEM / CMSG_AUTOSTORE_BANK_ITEM - BankPackets.cpp AutoBankItem/AutoStoreBankItem::Read: Bag >> Slot
        auto a = AutoBankItemPacket::build(19, 4);
        OP(a, CMSG_AUTOBANK_ITEM); CHECK(a.readUInt8() == 19); CHECK(a.readUInt8() == 4); END(a, CMSG_AUTOBANK_ITEM);
        auto b = AutoStoreBankItemPacket::build(67, 2);
        OP(b, CMSG_AUTOSTORE_BANK_ITEM); CHECK(b.readUInt8() == 67); CHECK(b.readUInt8() == 2); END(b, CMSG_AUTOSTORE_BANK_ITEM);
    }
    {   // CMSG_AUTOSTORE_LOOT_ITEM - LootHandler.cpp HandleAutostoreLootItemOpcode: lootSlot (uint8)
        auto p = AutostoreLootItemPacket::build(3);
        OP(p, CMSG_AUTOSTORE_LOOT_ITEM); CHECK(p.readUInt8() == 3); END(p, CMSG_AUTOSTORE_LOOT_ITEM);
    }
    {   // CMSG_CLEAR_TRADE_ITEM / CMSG_SET_TRADE_ITEM / CMSG_SET_TRADE_GOLD - TradeHandler.cpp
        auto c = ClearTradeItemPacket::build(2);                         // tradeSlot
        OP(c, CMSG_CLEAR_TRADE_ITEM); CHECK(c.readUInt8() == 2); END(c, CMSG_CLEAR_TRADE_ITEM);
        auto s = SetTradeItemPacket::build(1, 255, 24);                  // tradeSlot >> bag >> slot
        OP(s, CMSG_SET_TRADE_ITEM); CHECK(s.readUInt8() == 1); CHECK(s.readUInt8() == 255); CHECK(s.readUInt8() == 24);
        END(s, CMSG_SET_TRADE_ITEM);
        auto g = SetTradeGoldPacket::build(12345);                       // uint32 gold
        OP(g, CMSG_SET_TRADE_GOLD); CHECK(g.readUInt32() == 12345); END(g, CMSG_SET_TRADE_GOLD);
    }
    {   // CMSG_ITEM_QUERY_SINGLE - ItemHandler.cpp HandleItemQuerySingleOpcode reads the uint32 entry; the guid after
        // it is what the 3.3.5a client sends and AzerothCore leaves unread (logged as tail data, not refused).
        auto p = ItemQueryPacket::build(19019, G1);
        OP(p, CMSG_ITEM_QUERY_SINGLE); CHECK(p.readUInt32() == 19019); CHECK(p.readUInt64() == G1); END(p, CMSG_ITEM_QUERY_SINGLE);
    }
    {   // Mail - MailHandler.cpp
        auto d = MailDeletePacket::build(G1, 7, 0);                      // HandleMailDelete: mailbox >> mailId, skip u32
        OP(d, CMSG_MAIL_DELETE); CHECK(d.readUInt64() == G1); CHECK(d.readUInt32() == 7); d.readUInt32(); END(d, CMSG_MAIL_DELETE);
        auto m = MailMarkAsReadPacket::build(G1, 7);                     // HandleMailMarkAsRead: mailbox >> mailId
        OP(m, CMSG_MAIL_MARK_AS_READ); CHECK(m.readUInt64() == G1); CHECK(m.readUInt32() == 7); END(m, CMSG_MAIL_MARK_AS_READ);
        auto r = MailReturnToSenderPacket::build(G1, 7, G2);             // HandleMailReturnToSender: mailbox >> mailId, skip u64
        OP(r, CMSG_MAIL_RETURN_TO_SENDER); CHECK(r.readUInt64() == G1); CHECK(r.readUInt32() == 7); CHECK(r.readUInt64() == G2);
        END(r, CMSG_MAIL_RETURN_TO_SENDER);
        auto i = MailTakeItemPacket::build(G1, 7, 4242);                 // HandleMailTakeItem: mailbox >> mailId >> itemLowGuid
        OP(i, CMSG_MAIL_TAKE_ITEM); CHECK(i.readUInt64() == G1); CHECK(i.readUInt32() == 7); CHECK(i.readUInt32() == 4242);
        END(i, CMSG_MAIL_TAKE_ITEM);
        auto t = MailTakeMoneyPacket::build(G1, 7);                      // HandleMailTakeMoney: mailbox >> mailId
        OP(t, CMSG_MAIL_TAKE_MONEY); CHECK(t.readUInt64() == G1); CHECK(t.readUInt32() == 7); END(t, CMSG_MAIL_TAKE_MONEY);
        // HandleSendMail: mailbox >> receiver >> subject >> body >> unk1 >> unk2 >> items_count, per item
        // (skip u8 slot, guid), money >> COD (uint32 each) >> unk3 (uint64) >> unk4 (uint8)
        auto s = SendMailPacket::build(G1, "Uther", "subj", "body", 100, 0, {G2});
        OP(s, CMSG_SEND_MAIL);
        CHECK(s.readUInt64() == G1); CHECK(s.readString() == "Uther"); CHECK(s.readString() == "subj"); CHECK(s.readString() == "body");
        s.readUInt32(); s.readUInt32(); CHECK(s.readUInt8() == 1); s.readUInt8(); CHECK(s.readUInt64() == G2);
        CHECK(s.readUInt32() == 100); CHECK(s.readUInt32() == 0); s.readUInt64(); s.readUInt8();
        END(s, CMSG_SEND_MAIL);
    }
    {   // CMSG_READ_ITEM - ItemPackets.cpp ReadItem::Read: Bag >> Slot
        auto p = ReadItemPacket::build(255, 25);
        OP(p, CMSG_READ_ITEM); CHECK(p.readUInt8() == 255); CHECK(p.readUInt8() == 25); END(p, CMSG_READ_ITEM);
    }
    {   // CMSG_SOCKET_GEMS - ItemPackets.cpp SocketGems::Read: ItemGuid, MAX_GEM_SOCKETS (3) x GemGuids
        auto p = SocketGemsPacket::build(G1, {G2, 0, G2});
        OP(p, CMSG_SOCKET_GEMS); CHECK(p.readUInt64() == G1); CHECK(p.readUInt64() == G2); CHECK(p.readUInt64() == 0);
        CHECK(p.readUInt64() == G2); END(p, CMSG_SOCKET_GEMS);
    }
    {   // CMSG_SPLIT_ITEM - ItemPackets.cpp SplitItem::Read: SourceBag >> SourceSlot >> DestinationBag >> DestinationSlot >> Count
        auto p = SplitItemPacket::build(255, 23, 19, 2, 5);
        OP(p, CMSG_SPLIT_ITEM);
        CHECK(p.readUInt8() == 255); CHECK(p.readUInt8() == 23); CHECK(p.readUInt8() == 19); CHECK(p.readUInt8() == 2);
        CHECK(p.readUInt8() == 5);
        END(p, CMSG_SPLIT_ITEM);
    }
    {   // CMSG_SWAP_INV_ITEM - ItemPackets.cpp SwapInventoryItem::Read: DestinationSlot >> SourceSlot
        auto p = SwapInvItemPacket::build(23, 24);   // build(src, dst)
        OP(p, CMSG_SWAP_INV_ITEM); CHECK(p.readUInt8() == 24); CHECK(p.readUInt8() == 23); END(p, CMSG_SWAP_INV_ITEM);
    }
    {   // CMSG_SWAP_ITEM - ItemPackets.cpp SwapItem::Read: DestinationBag >> DestinationSlot >> SourceBag >> SourceSlot
        auto p = SwapItemPacket::build(19, 1, 255, 23);
        OP(p, CMSG_SWAP_ITEM);
        CHECK(p.readUInt8() == 19); CHECK(p.readUInt8() == 1); CHECK(p.readUInt8() == 255); CHECK(p.readUInt8() == 23);
        END(p, CMSG_SWAP_ITEM);
    }
}

static void questsGossip() {
    GUID(BinderActivatePacket::build(G1), CMSG_BINDER_ACTIVATE, G1);     // NPCHandler.cpp HandleBinderActivateOpcode
    GUID(GossipHelloPacket::build(G1), CMSG_GOSSIP_HELLO, G1);           // NPCHandler.cpp HandleGossipHelloOpcode
    GUID(QuestgiverHelloPacket::build(G1), CMSG_QUESTGIVER_HELLO, G1);   // QuestHandler.cpp HandleQuestgiverHelloOpcode
    GUID(SpiritHealerActivatePacket::build(G1), CMSG_SPIRIT_HEALER_ACTIVATE, G1); // HandleSpiritHealerActivateOpcode
    GUID(StablePetPacket::build(G1, 1), CMSG_STABLE_PET, G1);            // NPCHandler.cpp HandleStablePet: npcGUID
    GUID(ListStabledPetsPacket::build(G1), MSG_LIST_STABLED_PETS, G1);   // HandleListStabledPetsOpcode: npcGUID
    {   // CMSG_QUESTGIVER_COMPLETE_QUEST / CMSG_QUESTGIVER_REQUEST_REWARD - QuestHandler.cpp: guid >> questId
        auto c = QuestgiverCompleteQuestPacket::build(G1, 783);
        OP(c, CMSG_QUESTGIVER_COMPLETE_QUEST); CHECK(c.readUInt64() == G1); CHECK(c.readUInt32() == 783); END(c, CMSG_QUESTGIVER_COMPLETE_QUEST);
        auto r = QuestgiverRequestRewardPacket::build(G1, 783);
        OP(r, CMSG_QUESTGIVER_REQUEST_REWARD); CHECK(r.readUInt64() == G1); CHECK(r.readUInt32() == 783); END(r, CMSG_QUESTGIVER_REQUEST_REWARD);
    }
    {   // CMSG_TRAINER_BUY_SPELL - NPCPackets.cpp TrainerBuySpell::Read: TrainerGUID >> SpellID
        auto p = TrainerBuySpellPacket::build(G1, 2048);
        OP(p, CMSG_TRAINER_BUY_SPELL); CHECK(p.readUInt64() == G1); CHECK(p.readUInt32() == 2048); END(p, CMSG_TRAINER_BUY_SPELL);
    }
    GUID(TrainerListPacket::build(G1), CMSG_TRAINER_LIST, G1);           // HandleTrainerListOpcode: Hello::Read Unit
    GUID(TabardVendorActivatePacket::build(G1), MSG_TABARDVENDOR_ACTIVATE, G1); // HandleTabardVendorActivateOpcode: guid
    {   // CMSG_UNSTABLE_PET - NPCHandler.cpp HandleUnstablePet: npcGUID >> petnumber
        auto p = UnstablePetPacket::build(G1, 3);
        OP(p, CMSG_UNSTABLE_PET); CHECK(p.readUInt64() == G1); CHECK(p.readUInt32() == 3); END(p, CMSG_UNSTABLE_PET);
    }
}

static void groupsLfg() {
    {   // CMSG_GROUP_ACCEPT - GroupHandler.cpp HandleGroupAcceptOpcode: read_skip<uint32>
        auto p = GroupAcceptPacket::build();
        OP(p, CMSG_GROUP_ACCEPT); p.readUInt32(); END(p, CMSG_GROUP_ACCEPT);
    }
    EMPTY(GroupDeclinePacket::build(), CMSG_GROUP_DECLINE);              // HandleGroupDeclineOpcode reads nothing
    EMPTY(GroupDisbandPacket::build(), CMSG_GROUP_DISBAND);              // HandleGroupDisbandOpcode reads nothing
    EMPTY(GroupRaidConvertPacket::build(), CMSG_GROUP_RAID_CONVERT);     // HandleGroupRaidConvertOpcode reads nothing
    EMPTY(ReadyCheckPacket::build(), MSG_RAID_READY_CHECK);              // HandleRaidReadyCheckOpcode: empty = start check
    EMPTY(ReadyCheckFinishedPacket::build(), MSG_RAID_READY_CHECK_FINISHED); // HandleRaidReadyCheckFinishedOpcode reads nothing
    {   // CMSG_GROUP_INVITE - GroupHandler.cpp HandleGroupInviteOpcode: membername, read_skip<uint32>
        auto p = GroupInvitePacket::build("Varian");
        OP(p, CMSG_GROUP_INVITE); CHECK(p.readString() == "Varian"); p.readUInt32(); END(p, CMSG_GROUP_INVITE);
    }
    {   // CMSG_GROUP_UNINVITE - GroupHandler.cpp HandleGroupUninviteOpcode: membername
        auto p = GroupUninvitePacket::build("Varian");
        OP(p, CMSG_GROUP_UNINVITE); CHECK(p.readString() == "Varian"); END(p, CMSG_GROUP_UNINVITE);
    }
    GUID(GroupSetLeaderPacket::build(G1), CMSG_GROUP_SET_LEADER, G1);    // HandleGroupSetLeaderOpcode: guid
    {   // CMSG_LOOT_METHOD - GroupHandler.cpp HandleLootMethodOpcode: lootMethod (u32) >> lootMaster (guid) >> lootThreshold (u32)
        auto p = SetLootMethodPacket::build(2, 3, G1);
        OP(p, CMSG_LOOT_METHOD); CHECK(p.readUInt32() == 2); CHECK(p.readUInt64() == G1); CHECK(p.readUInt32() == 3);
        END(p, CMSG_LOOT_METHOD);
    }
    {   // MSG_RAID_TARGET_UPDATE - GroupHandler.cpp HandleRaidTargetUpdateOpcode: x (uint8); x != 0xFF then guid
        auto p = RaidTargetUpdatePacket::build(4, G1);
        OP(p, MSG_RAID_TARGET_UPDATE); CHECK(p.readUInt8() == 4); CHECK(p.readUInt64() == G1); END(p, MSG_RAID_TARGET_UPDATE);
    }
    {   // CMSG_LFG_JOIN - LFGPackets.cpp LFGJoin::Read: Roles (u32) >> NoPartialClear >> Achievements >> slot count (u8),
        // slots (u32), skip u8 needs count, 3 x needs (u8) >> Comment
        auto p = LfgJoinPacket::build({261, 262}, 0x8, "lfm");
        OP(p, CMSG_LFG_JOIN);
        CHECK(p.readUInt32() == 0x8); p.readUInt8(); p.readUInt8();
        CHECK(p.readUInt8() == 2); CHECK(p.readUInt32() == 261); CHECK(p.readUInt32() == 262);
        p.readUInt8(); p.readUInt8(); p.readUInt8(); p.readUInt8();
        CHECK(p.readString() == "lfm");
        END(p, CMSG_LFG_JOIN);
    }
}

static void pvpArena() {
    // CMSG_DUEL_ACCEPTED / CMSG_DUEL_CANCELLED - DuelHandler.cpp HandleDuelAcceptedOpcode / HandleDuelCancelledOpcode:
    // `recvPacket >> guid`, the arbiter (duel flag) SMSG_DUEL_REQUESTED named first.
    GUID(DuelAcceptPacket::build(G1), CMSG_DUEL_ACCEPTED, G1);
    GUID(DuelCancelPacket::build(G1), CMSG_DUEL_CANCELLED, G1);
}

// 4.1892 the requests that used to be written inline at their call sites, now game::request builders
// (src/game/client_request_packets.cpp), read back the way the named AzerothCore 4e80596 handler reads them.
static void u32Only(network::Packet p, LogicalOpcode lop, const char* name, uint32_t v) {
    op(p, lop, name); CHECK(p.readUInt32() == v); end(p, name);
}
#define U32(expr, X, v) u32Only(expr, Opcode::X, #X, v)
static void u8Only(network::Packet p, LogicalOpcode lop, const char* name, uint8_t v) {
    op(p, lop, name); CHECK(p.readUInt8() == v); end(p, name);
}
#define U8(expr, X, v) u8Only(expr, Opcode::X, #X, v)

static void clientRequestsWorldSession() {
    U32(request::areaTrigger(4321), CMSG_AREATRIGGER, 4321u);            // HandleAreaTriggerOpcode: triggerId
    EMPTY(request::cancelMountAura(), CMSG_CANCEL_MOUNT_AURA);           // HandleCancelMountAuraOpcode
    EMPTY(request::nextCinematicCamera(), CMSG_NEXT_CINEMATIC_CAMERA);   // HandleNextCinematicCamera
    EMPTY(request::completeCinematic(), CMSG_COMPLETE_CINEMATIC);        // HandleCompleteCinematic
    U8(request::farSight(true), CMSG_FAR_SIGHT, 1);                      // HandleFarSightOpcode: bool apply
    U8(request::farSight(false), CMSG_FAR_SIGHT, 0);
    EMPTY(request::hearthAndResurrect(), CMSG_HEARTH_AND_RESURRECT);     // HandleHearthAndResurrect
    U8(request::instanceLockResponse(true), CMSG_INSTANCE_LOCK_RESPONSE, 1);  // InstanceLockResponse::Read: Accept
    {   // CMSG_NPC_TEXT_QUERY - QueryHandler.cpp HandleNpcTextQueryOpcode: `>> textID >> guid`
        auto p = request::npcTextQuery(68, G1);
        OP(p, CMSG_NPC_TEXT_QUERY); CHECK(p.readUInt32() == 68); CHECK(p.readUInt64() == G1); END(p, CMSG_NPC_TEXT_QUERY);
    }
    {   // CMSG_QUEST_POI_QUERY - HandleQuestPOIQuery: uint32 count (> MAX_QUEST_LOG_SIZE rejected), count x uint32
        auto p = request::questPoiQuery({11, 22, 33});
        OP(p, CMSG_QUEST_POI_QUERY); CHECK(p.readUInt32() == 3);
        CHECK(p.readUInt32() == 11); CHECK(p.readUInt32() == 22); CHECK(p.readUInt32() == 33);
        END(p, CMSG_QUEST_POI_QUERY);
        std::vector<uint32_t> many(30, 7);
        auto q = request::questPoiQuery(many);
        OP(q, CMSG_QUEST_POI_QUERY); CHECK(q.readUInt32() == 25);
        for (int i = 0; i < 25; ++i) CHECK(q.readUInt32() == 7);
        END(q, CMSG_QUEST_POI_QUERY);
    }
    EMPTY(request::readyForAccountDataTimes(), CMSG_READY_FOR_ACCOUNT_DATA_TIMES);  // HandleReadyForAccountDataTimes
    EMPTY(request::resetInstances(), CMSG_RESET_INSTANCES);                         // HandleResetInstancesOpcode
    U8(request::setActionBarToggles(0x0F), CMSG_SET_ACTIONBAR_TOGGLES, 0x0F);       // HandleSetActionBarToggles
    EMPTY(request::worldStateUiTimerUpdate(), CMSG_WORLD_STATE_UI_TIMER_UPDATE);    // HandleWorldStateUITimerUpdate
    U32(request::zoneUpdate(1519), CMSG_ZONEUPDATE, 1519u);                         // HandleZoneUpdateOpcode: newZone
    EMPTY(request::corpseQuery(), MSG_CORPSE_QUERY);                                // HandleCorpseQueryOpcode
    U32(request::setDungeonDifficulty(1), MSG_SET_DUNGEON_DIFFICULTY, 1u);          // SetDungeonDifficultyClient::Read
    U32(request::setRaidDifficulty(3), MSG_SET_RAID_DIFFICULTY, 3u);                // SetRaidDifficultyClient::Read
    U8(RequestPlayedTimePacket::build(true), CMSG_PLAYED_TIME, 1);                  // HandlePlayedTime: bool unk1
}

static void clientRequestsPvp() {
    EMPTY(request::arenaTeamAccept(), CMSG_ARENA_TEAM_ACCEPT);       // ArenaTeamHandler.cpp HandleArenaTeamAcceptOpcode
    EMPTY(request::arenaTeamDecline(), CMSG_ARENA_TEAM_DECLINE);     // HandleArenaTeamDeclineOpcode
    {   // CMSG_ARENA_TEAM_INVITE / REMOVE / LEADER - `>> arenaTeamId >> name`
        auto a = request::arenaTeamInvite(9, "Jaina");
        OP(a, CMSG_ARENA_TEAM_INVITE); CHECK(a.readUInt32() == 9); CHECK(a.readString() == "Jaina"); END(a, CMSG_ARENA_TEAM_INVITE);
        auto b = request::arenaTeamRemove(9, "Thrall");
        OP(b, CMSG_ARENA_TEAM_REMOVE); CHECK(b.readUInt32() == 9); CHECK(b.readString() == "Thrall"); END(b, CMSG_ARENA_TEAM_REMOVE);
        auto c = request::arenaTeamLeader(9, "Uther");
        OP(c, CMSG_ARENA_TEAM_LEADER); CHECK(c.readUInt32() == 9); CHECK(c.readString() == "Uther"); END(c, CMSG_ARENA_TEAM_LEADER);
    }
    U32(request::arenaTeamLeave(9), CMSG_ARENA_TEAM_LEAVE, 9u);      // HandleArenaTeamLeaveOpcode: arenaTeamId
    U32(request::arenaTeamDisband(9), CMSG_ARENA_TEAM_DISBAND, 9u);  // HandleArenaTeamDisbandOpcode: arenaTeamId
    U32(request::arenaTeamRoster(9), CMSG_ARENA_TEAM_ROSTER, 9u);    // HandleArenaTeamRosterOpcode: arenaTeamId
    {   // CMSG_BATTLEFIELD_PORT - BattleGroundHandler.cpp HandleBattleFieldPortOpcode:
        // arenaType (uint8), unk2 (uint8), bgTypeId_ (uint32), unk (uint16), action (uint8)
        auto p = request::battlefieldPort(2, 6, true);
        OP(p, CMSG_BATTLEFIELD_PORT); CHECK(p.readUInt8() == 2); CHECK(p.readUInt8() == 0); CHECK(p.readUInt32() == 6);
        CHECK(p.readUInt16() == 0); CHECK(p.readUInt8() == 1); END(p, CMSG_BATTLEFIELD_PORT);
    }
    {   // CMSG_BATTLEMASTER_JOIN - HandleBattlemasterJoinOpcode: guid, bgTypeId_, instanceId, joinAsGroup
        auto p = request::battlemasterJoin(G1, 2, 77, true);
        OP(p, CMSG_BATTLEMASTER_JOIN); CHECK(p.readUInt64() == G1); CHECK(p.readUInt32() == 2); CHECK(p.readUInt32() == 77);
        CHECK(p.readUInt8() == 1); END(p, CMSG_BATTLEMASTER_JOIN);
    }
    {   // CMSG_BATTLEFIELD_LIST - HandleBattlefieldListOpcode: bgTypeId, fromWhere, canGainXP
        auto p = request::battlefieldList(3, true);
        OP(p, CMSG_BATTLEFIELD_LIST); CHECK(p.readUInt32() == 3); CHECK(p.readUInt8() == 1); CHECK(p.readUInt8() == 1);   // 4.1933 fromWhere 1, the UI
        END(p, CMSG_BATTLEFIELD_LIST);
    }
    GUID(request::reportPvpAfk(G2), CMSG_REPORT_PVP_AFK, G2);        // HandleReportPvPAFK: playerGuid
    {   // CMSG_LEAVE_BATTLEFIELD - HandleBattlefieldLeaveOpcode: read_skip<uint8>, read_skip<uint8>,
        // read_skip<uint32> (BattlegroundTypeId), read_skip<uint16>. Empty before 4.1892, so AC dropped it.
        auto p = request::leaveBattlefield(7);
        OP(p, CMSG_LEAVE_BATTLEFIELD); CHECK(p.readUInt8() == 0); CHECK(p.readUInt8() == 0); CHECK(p.readUInt32() == 7);
        CHECK(p.readUInt16() == 0); END(p, CMSG_LEAVE_BATTLEFIELD);
    }
    EMPTY(request::pvpLogDataRequest(), MSG_PVP_LOG_DATA);           // HandlePVPLogDataOpcode reads nothing
    {   // CMSG_BATTLEMASTER_JOIN_ARENA - HandleBattlemasterJoinArena: guid, arenaslot, asGroup, isRated
        auto p = request::battlemasterJoinArena(G1, 1, true, true);
        OP(p, CMSG_BATTLEMASTER_JOIN_ARENA); CHECK(p.readUInt64() == G1); CHECK(p.readUInt8() == 1);
        CHECK(p.readUInt8() == 1); CHECK(p.readUInt8() == 1); END(p, CMSG_BATTLEMASTER_JOIN_ARENA);
    }
    {   // BattlefieldHandler.cpp HandleBfQueueInviteResponse / HandleBfEntryInviteResponse: battleId, accepted
        auto q = request::battlefieldMgrQueueInviteResponse(1, true);
        OP(q, CMSG_BATTLEFIELD_MGR_QUEUE_INVITE_RESPONSE); CHECK(q.readUInt32() == 1); CHECK(q.readUInt8() == 1);
        END(q, CMSG_BATTLEFIELD_MGR_QUEUE_INVITE_RESPONSE);
        auto e = request::battlefieldMgrEntryInviteResponse(1, false);
        OP(e, CMSG_BATTLEFIELD_MGR_ENTRY_INVITE_RESPONSE); CHECK(e.readUInt32() == 1); CHECK(e.readUInt8() == 0);
        END(e, CMSG_BATTLEFIELD_MGR_ENTRY_INVITE_RESPONSE);
    }
    U32(request::battlefieldMgrExitRequest(1), CMSG_BATTLEFIELD_MGR_EXIT_REQUEST, 1u);  // HandleBfExitRequest: battleId
}

// 4.1903 misc requests: ReferAFriendHandler.cpp, TicketHandler.cpp and CalendarHandler.cpp's reads.
static void clientRequestsMisc() {
    {   // CMSG_GRANT_LEVEL - HandleGrantLevel: guid.ReadAsPacked()
        auto p = request::grantLevel(G1);
        OP(p, CMSG_GRANT_LEVEL); CHECK(p.readPackedGuid() == G1); END(p, CMSG_GRANT_LEVEL);
    }
    {   // CMSG_ACCEPT_LEVEL_GRANT - HandleAcceptGrantLevel: guid.ReadAsPacked()
        auto p = request::acceptLevelGrant(G1);
        OP(p, CMSG_ACCEPT_LEVEL_GRANT); CHECK(p.readPackedGuid() == G1); END(p, CMSG_ACCEPT_LEVEL_GRANT);
    }
    {   // CMSG_GMTICKET_UPDATETEXT - HandleGMTicketUpdateOpcode: std::string message
        auto p = request::gmTicketUpdateText("Stuck in a wall");
        OP(p, CMSG_GMTICKET_UPDATETEXT); CHECK(p.readString() == "Stuck in a wall"); END(p, CMSG_GMTICKET_UPDATETEXT);
    }
    {   // CMSG_SET_SAVED_INSTANCE_EXTEND - HandleSetSavedInstanceExtend: uint32 mapId, uint32 difficulty, uint8 toggle
        auto p = request::setSavedInstanceExtend(533, 1, true);
        OP(p, CMSG_SET_SAVED_INSTANCE_EXTEND); CHECK(p.readUInt32() == 533); CHECK(p.readUInt32() == 1);
        CHECK(p.readUInt8() == 1); END(p, CMSG_SET_SAVED_INSTANCE_EXTEND);
    }
}

// 4.1904 CharacterHandler.cpp HandleCharFactionOrRaceChange: Guid >> Name >> Gender >> Skin >> HairColor >> HairStyle >>
// FacialHair >> Face >> Race, for both opcodes.
static void clientRequestsFactionChange() {
    CharCustomizeData d; d.name = "Thrall"; d.gender = 1; d.skin = 2; d.face = 3; d.hairStyle = 4; d.hairColor = 5; d.facialHair = 6;
    for (const bool faction : {true, false}) {
        auto p = CharFactionChangePacket::build(G1, d, 2, faction);
        const char* name = faction ? "CMSG_CHAR_FACTION_CHANGE" : "CMSG_CHAR_RACE_CHANGE";
        op(p, faction ? Opcode::CMSG_CHAR_FACTION_CHANGE : Opcode::CMSG_CHAR_RACE_CHANGE, name);
        CHECK(p.readUInt64() == G1); CHECK(p.readString() == "Thrall");
        CHECK(p.readUInt8() == 1); CHECK(p.readUInt8() == 2); CHECK(p.readUInt8() == 5); CHECK(p.readUInt8() == 4);
        CHECK(p.readUInt8() == 6); CHECK(p.readUInt8() == 3); CHECK(p.readUInt8() == 2);
        end(p, name);
    }
}

// 4.1906 TicketHandler.cpp HandleReportLag and AuctionHouseHandler.cpp HandleAuctionListPendingSales.
static void clientRequestsLagAndPending() {
    {   // CMSG_GM_REPORT_LAG - HandleReportLag: lagType >> mapId >> x >> y >> z
        auto p = request::gmReportLag(4, 571, 5800.5f, 640.25f, 650.75f);
        OP(p, CMSG_GM_REPORT_LAG); CHECK(p.readUInt32() == 4); CHECK(p.readUInt32() == 571);
        CHECK(p.readFloat() == 5800.5f); CHECK(p.readFloat() == 640.25f); CHECK(p.readFloat() == 650.75f);
        END(p, CMSG_GM_REPORT_LAG);
    }
    GUID(request::auctionListPendingSales(G1), CMSG_AUCTION_LIST_PENDING_SALES, G1);   // read_skip<uint64>()
}

// 4.1919 the talent preview's one request and the mirror image's appearance query.
static void clientRequestsTalentPreviewAndMirror() {
    {   // CMSG_LEARN_PREVIEW_TALENTS - HandleLearnPreviewTalents: talentsCount, then talentId >> talentRank per row
        auto p = request::learnPreviewTalents({{2242, 2}, {1888, 0}});
        OP(p, CMSG_LEARN_PREVIEW_TALENTS); CHECK(p.readUInt32() == 2);
        CHECK(p.readUInt32() == 2242); CHECK(p.readUInt32() == 2); CHECK(p.readUInt32() == 1888); CHECK(p.readUInt32() == 0);
        END(p, CMSG_LEARN_PREVIEW_TALENTS);
    }
    GUID(request::getMirrorImageData(G1), CMSG_GET_MIRRORIMAGE_DATA, G1);   // HandleMirrorImageDataRequest: recvData >> guid
}

static void clientRequestsQuests() {
    GUID(request::questgiverStatusQuery(G1), CMSG_QUESTGIVER_STATUS_QUERY, G1);  // HandleQuestgiverStatusQueryOpcode
    EMPTY(request::questgiverStatusMultipleQuery(), CMSG_QUESTGIVER_STATUS_MULTIPLE_QUERY);
    U32(request::questQuery(5502), CMSG_QUEST_QUERY, 5502u);                      // HandleQuestQueryOpcode: questId
    U8(request::questLogRemoveQuest(4), CMSG_QUESTLOG_REMOVE_QUEST, 4);          // QuestLogRemoveQuest::Read: Slot
    {   // CMSG_QUESTLOG_SWAP_QUEST - QuestLogSwapQuest::Read: Slot1, Slot2
        auto p = request::questLogSwapQuest(2, 5);
        OP(p, CMSG_QUESTLOG_SWAP_QUEST); CHECK(p.readUInt8() == 2); CHECK(p.readUInt8() == 5); END(p, CMSG_QUESTLOG_SWAP_QUEST);
    }
    U32(request::questConfirmAccept(77), CMSG_QUEST_CONFIRM_ACCEPT, 77u);        // QuestConfirmAcceptClient::Read
    U32(request::pushQuestToParty(78), CMSG_PUSHQUESTTOPARTY, 78u);              // PushQuestToParty::Read
    EMPTY(request::queryQuestsCompleted(), CMSG_QUERY_QUESTS_COMPLETED);        // HandleQueryQuestsCompleted
    {   // CMSG_QUESTGIVER_CHOOSE_REWARD - QuestHandler.cpp HandleQuestgiverChooseRewardOpcode: guid, questId, reward
        auto p = QuestgiverChooseRewardPacket::build(G1, 99, 2);
        OP(p, CMSG_QUESTGIVER_CHOOSE_REWARD); CHECK(p.readUInt64() == G1); CHECK(p.readUInt32() == 99);
        CHECK(p.readUInt32() == 2); END(p, CMSG_QUESTGIVER_CHOOSE_REWARD);
    }
    {   // CMSG_REPAIR_ITEM - NPCHandler.cpp HandleRepairItemOpcode: npcGUID, itemGUID, guildBank (uint8)
        auto p = request::repairItem(G1, G2, true, true);
        OP(p, CMSG_REPAIR_ITEM); CHECK(p.readUInt64() == G1); CHECK(p.readUInt64() == G2); CHECK(p.readUInt8() == 1);
        END(p, CMSG_REPAIR_ITEM);
    }
    {   // CMSG_STABLE_SWAP_PET - NPCHandler.cpp HandleStableSwapPet: npcGUID, petId
        auto p = request::stableSwapPet(G1, 3);
        OP(p, CMSG_STABLE_SWAP_PET); CHECK(p.readUInt64() == G1); CHECK(p.readUInt32() == 3); END(p, CMSG_STABLE_SWAP_PET);
    }
    GUID(request::buyStableSlot(G1), CMSG_BUY_STABLE_SLOT, G1);                  // HandleBuyStableSlot: npcGUID
}

static void clientRequestsCharacter() {
    GUID(request::charDelete(G2), CMSG_CHAR_DELETE, G2);                         // HandleCharDeleteOpcode: guid
    {   // CMSG_EQUIPMENT_SET_USE - HandleEquipmentSetUse: 19 x { readPackGUID itemGuid, srcbag, srcslot }
        std::array<request::EquipmentSetUseSlot, 19> s{};
        s[0] = {G2, 0xFF, 23}; s[15] = {G1, 1, 4};
        auto p = request::equipmentSetUse(s);
        OP(p, CMSG_EQUIPMENT_SET_USE);
        for (int i = 0; i < 19; ++i) {
            CHECK(p.readPackedGuid() == s[i].itemGuid); CHECK(p.readUInt8() == s[i].srcBag); CHECK(p.readUInt8() == s[i].srcSlot);
        }
        END(p, CMSG_EQUIPMENT_SET_USE);
    }
    {   // CMSG_EQUIPMENT_SET_SAVE - HandleEquipmentSetSave: readPackGUID setGuid, index, name, iconName, 19 x packed guid
        std::array<uint64_t, 19> items{}; items[4] = G2; items[18] = G1;
        auto p = request::equipmentSetSave(G2, 3, "Tank", "INV_Shield_06", items);
        OP(p, CMSG_EQUIPMENT_SET_SAVE); CHECK(p.readPackedGuid() == G2); CHECK(p.readUInt32() == 3);
        CHECK(p.readString() == "Tank"); CHECK(p.readString() == "INV_Shield_06");
        for (int i = 0; i < 19; ++i) CHECK(p.readPackedGuid() == items[i]);
        END(p, CMSG_EQUIPMENT_SET_SAVE);
    }
    {   // CMSG_DELETEEQUIPMENT_SET - HandleEquipmentSetDelete: readPackGUID setGuid
        auto p = request::equipmentSetDelete(G2);
        OP(p, CMSG_DELETEEQUIPMENT_SET); CHECK(p.readPackedGuid() == G2); END(p, CMSG_DELETEEQUIPMENT_SET);
    }
    U32(request::removeGlyph(2), CMSG_REMOVE_GLYPH, 2u);                         // HandleRemoveGlyph: slot
    {   // CMSG_SET_FACTION_ATWAR / CMSG_SET_FACTION_INACTIVE - uint32 repListID, uint8 flag
        auto a = request::setFactionAtWar(14, true);
        OP(a, CMSG_SET_FACTION_ATWAR); CHECK(a.readUInt32() == 14); CHECK(a.readUInt8() == 1); END(a, CMSG_SET_FACTION_ATWAR);
        auto b = request::setFactionInactive(14, true);
        OP(b, CMSG_SET_FACTION_INACTIVE); CHECK(b.readUInt32() == 14); CHECK(b.readUInt8() == 1); END(b, CMSG_SET_FACTION_INACTIVE);
    }
    U32(request::setWatchedFaction(-1), CMSG_SET_WATCHED_FACTION, 0xFFFFFFFFu);  // HandleSetWatchedFactionOpcode
    U32(request::tutorialFlag(17), CMSG_TUTORIAL_FLAG, 17u);                     // HandleTutorialFlag: data
    EMPTY(request::tutorialReset(), CMSG_TUTORIAL_RESET);                        // HandleTutorialReset
    EMPTY(request::tutorialClear(), CMSG_TUTORIAL_CLEAR);                        // HandleTutorialClear
    EMPTY(request::battlefieldStatus(), CMSG_BATTLEFIELD_STATUS);                // HandleBattlefieldStatusOpcode
    EMPTY(request::lfgGetStatus(), CMSG_LFG_GET_STATUS);                         // HandleLfgGetStatus
    EMPTY(request::requestPetInfo(), CMSG_REQUEST_PET_INFO);                     // RequestPetInfo::Read (empty)
    U32(request::arenaTeamQuery(7101), CMSG_ARENA_TEAM_QUERY, 7101u);            // HandleArenaTeamQueryOpcode: arenaTeamId
    U8(request::setTaxiBenchmarkMode(true), CMSG_SET_TAXI_BENCHMARK_MODE, 1);    // HandleSetTaxiBenchmarkOpcode: uint8 mode
    U8(request::setTaxiBenchmarkMode(false), CMSG_SET_TAXI_BENCHMARK_MODE, 0);
    {   // CMSG_ITEM_NAME_QUERY - ItemHandler.cpp HandleItemNameQueryOpcode: `>> itemid`, read_skip<uint64>
        auto p = request::itemNameQuery(22510, G1);
        OP(p, CMSG_ITEM_NAME_QUERY); CHECK(p.readUInt32() == 22510u); CHECK(p.readUInt64() == G1);
        END(p, CMSG_ITEM_NAME_QUERY);
    }
    U32(request::corpseMapPositionQuery(33), CMSG_CORPSE_MAP_POSITION_QUERY, 33u); // CorpseMapPositionQuery::Read: unk
    {   // CMSG_GET_CHANNEL_MEMBER_COUNT - ChannelHandler.cpp HandleGetChannelMemberCount: `>> channelName`
        auto p = request::getChannelMemberCount("General - Elwynn Forest");
        OP(p, CMSG_GET_CHANNEL_MEMBER_COUNT); CHECK(p.readString() == "General - Elwynn Forest");
        END(p, CMSG_GET_CHANNEL_MEMBER_COUNT);
    }
}

static void clientRequestsCombat() {
    EMPTY(request::cancelAutoRepeatSpell(), CMSG_CANCEL_AUTO_REPEAT_SPELL);     // HandleCancelAutoRepeatSpellOpcode
    GUID(request::gameobjReportUse(G1), CMSG_GAMEOBJ_REPORT_USE, G1);            // HandleGameobjectReportUse: guid
    {   // CMSG_LEARN_PREVIEW_TALENTS_PET - HandleLearnPreviewTalentsPet: guid, talentsCount, count x (talentId, talentRank)
        auto p = request::learnPreviewTalentsPet(G1, {{2201, 0}, {2203, 2}});
        OP(p, CMSG_LEARN_PREVIEW_TALENTS_PET); CHECK(p.readUInt64() == G1); CHECK(p.readUInt32() == 2);
        CHECK(p.readUInt32() == 2201); CHECK(p.readUInt32() == 0); CHECK(p.readUInt32() == 2203); CHECK(p.readUInt32() == 2);
        END(p, CMSG_LEARN_PREVIEW_TALENTS_PET);
    }
    GUID(request::petAbandon(G1), CMSG_PET_ABANDON, G1);                         // HandlePetAbandon: guid
    {   // CMSG_PET_LEARN_TALENT - HandlePetLearnTalent: guid, talentId, requestedRank
        auto p = request::petLearnTalent(G1, 2201, 1);
        OP(p, CMSG_PET_LEARN_TALENT); CHECK(p.readUInt64() == G1); CHECK(p.readUInt32() == 2201); CHECK(p.readUInt32() == 1);
        END(p, CMSG_PET_LEARN_TALENT);
    }
    {   // CMSG_PET_NAME_QUERY - HandlePetNameQuery: petnumber, petguid
        auto p = request::petNameQuery(7, G1);
        OP(p, CMSG_PET_NAME_QUERY); CHECK(p.readUInt32() == 7); CHECK(p.readUInt64() == G1); END(p, CMSG_PET_NAME_QUERY);
    }
    {   // CMSG_PET_SPELL_AUTOCAST - PetSpellAutocast::Read: PetGUID, SpellID, AutocastEnabled (bool)
        auto p = request::petSpellAutocast(G1, 17253, true);
        OP(p, CMSG_PET_SPELL_AUTOCAST); CHECK(p.readUInt64() == G1); CHECK(p.readUInt32() == 17253); CHECK(p.readUInt8() == 1);
        END(p, CMSG_PET_SPELL_AUTOCAST);
    }
    GUID(request::petStopAttack(G1), CMSG_PET_STOP_ATTACK, G1);                  // PetStopAttack::Read: PetGUID
    EMPTY(request::selfRes(), CMSG_SELF_RES);                                    // HandleSelfResOpcode
    U32(request::setSheathed(1), CMSG_SET_SHEATHED, 1u);                         // SetSheathed::Read: CurrentSheathState
    U32(request::unlearnSkill(171), CMSG_UNLEARN_SKILL, 171u);                   // HandleUnlearnSkillOpcode: skillId
}

static void clientRequestsGroups() {
    {   // CMSG_GROUP_ASSISTANT_LEADER - HandleGroupAssistantLeaderOpcode: guid, bool apply
        auto p = request::groupAssistantLeader(G1, true);
        OP(p, CMSG_GROUP_ASSISTANT_LEADER); CHECK(p.readUInt64() == G1); CHECK(p.readUInt8() == 1); END(p, CMSG_GROUP_ASSISTANT_LEADER);
    }
    {   // CMSG_GROUP_CHANGE_SUB_GROUP - HandleGroupChangeSubGroupOpcode: name, uint8 groupNr
        auto p = request::groupChangeSubGroup("Anduin", 3);
        OP(p, CMSG_GROUP_CHANGE_SUB_GROUP); CHECK(p.readString() == "Anduin"); CHECK(p.readUInt8() == 3); END(p, CMSG_GROUP_CHANGE_SUB_GROUP);
    }
    {   // CMSG_GROUP_SWAP_SUB_GROUP - HandleGroupSwapSubGroupOpcode: playerName1, playerName2
        auto p = request::groupSwapSubGroup("Anduin", "Varian");
        OP(p, CMSG_GROUP_SWAP_SUB_GROUP); CHECK(p.readString() == "Anduin"); CHECK(p.readString() == "Varian"); END(p, CMSG_GROUP_SWAP_SUB_GROUP);
    }
    {   // CMSG_GROUP_UNINVITE_GUID - HandleGroupUninviteGuidOpcode: guid, reason
        auto p = request::groupUninviteGuid(G1, "afk");
        OP(p, CMSG_GROUP_UNINVITE_GUID); CHECK(p.readUInt64() == G1); CHECK(p.readString() == "afk"); END(p, CMSG_GROUP_UNINVITE_GUID);
    }
    {   // MSG_PARTY_ASSIGNMENT - HandlePartyAssignmentOpcode: uint8 assignment, bool apply, guid
        auto p = request::partyAssignment(1, true, G1);
        OP(p, MSG_PARTY_ASSIGNMENT); CHECK(p.readUInt8() == 1); CHECK(p.readUInt8() == 1); CHECK(p.readUInt64() == G1);
        END(p, MSG_PARTY_ASSIGNMENT);
    }
    {   // CMSG_LOOT_ROLL - HandleLootRoll: guid, uint32 itemSlot, uint8 rollType
        auto p = request::lootRoll(G1, 2, 1);
        OP(p, CMSG_LOOT_ROLL); CHECK(p.readUInt64() == G1); CHECK(p.readUInt32() == 2); CHECK(p.readUInt8() == 1); END(p, CMSG_LOOT_ROLL);
    }
    U32(request::optOutOfLoot(true), CMSG_OPT_OUT_OF_LOOT, 1u);                  // HandleOptOutOfLootOpcode: passOnLoot
    EMPTY(request::lfdPlayerLockInfoRequest(), CMSG_LFD_PLAYER_LOCK_INFO_REQUEST); // HandleLfgPlayerLockInfoRequestOpcode
    EMPTY(request::lfdPartyLockInfoRequest(), CMSG_LFD_PARTY_LOCK_INFO_REQUEST);   // HandleLfgPartyLockInfoRequestOpcode
    EMPTY(request::lfgLeave(), CMSG_LFG_LEAVE);                                  // LFGLeave::Read() reads nothing
    {   // CMSG_LFG_PROPOSAL_RESULT - HandleLfgProposalResultOpcode: uint32 proposalID, bool accept
        auto p = request::lfgProposalResult(9, true);
        OP(p, CMSG_LFG_PROPOSAL_RESULT); CHECK(p.readUInt32() == 9); CHECK(p.readUInt8() == 1); END(p, CMSG_LFG_PROPOSAL_RESULT);
    }
    U8(request::lfgSetBootVote(true), CMSG_LFG_SET_BOOT_VOTE, 1);                 // HandleLfgSetBootVoteOpcode: bool agree
    U8(request::lfgSetRoles(0x0A), CMSG_LFG_SET_ROLES, 0x0A);                     // HandleLfgSetRolesOpcode: uint8 roles
    U8(request::lfgTeleport(true), CMSG_LFG_TELEPORT, 1);                        // HandleLfgTeleportOpcode: bool out
    {   // CMSG_SET_LFG_COMMENT - HandleLfgSetCommentOpcode: std::string comment
        auto p = request::setLfgComment("need tank");
        OP(p, CMSG_SET_LFG_COMMENT); CHECK(p.readString() == "need tank"); END(p, CMSG_SET_LFG_COMMENT);
    }
    EMPTY(RequestRaidInfoPacket::build(), CMSG_REQUEST_RAID_INFO);               // HandleRequestRaidInfoOpcode
    {   // MSG_RANDOM_ROLL - WorldPackets::Misc::RandomRollClient::Read: Min, Max (uint32)
        auto p = RandomRollPacket::build(1, 100);
        OP(p, MSG_RANDOM_ROLL); CHECK(p.readUInt32() == 1); CHECK(p.readUInt32() == 100); END(p, MSG_RANDOM_ROLL);
    }
}

static void clientRequestsItems() {
    {   // CMSG_BUY_ITEM_IN_SLOT - BuyItemInSlot::Read: VendorGuid, Item, Slot, BagGuid, uint8 BagSlot, Count
        auto p = request::buyItemInSlot(G1, 159, 3, G2, 4, 5);
        OP(p, CMSG_BUY_ITEM_IN_SLOT); CHECK(p.readUInt64() == G1); CHECK(p.readUInt32() == 159); CHECK(p.readUInt32() == 3);
        CHECK(p.readUInt64() == G2); CHECK(p.readUInt8() == 4); CHECK(p.readUInt32() == 5); END(p, CMSG_BUY_ITEM_IN_SLOT);
    }
    U32(request::cancelTempEnchantment(16), CMSG_CANCEL_TEMP_ENCHANTMENT, 16u);  // CancelTempEnchantment::Read
    {   // CMSG_DESTROYITEM - DestroyItem::Read: uint8 Bag, Slot, Count, Data1, Data2, Data3
        auto p = request::destroyItem(255, 23, 0);
        OP(p, CMSG_DESTROYITEM); CHECK(p.readUInt8() == 255); CHECK(p.readUInt8() == 23); CHECK(p.readUInt8() == 0);
        CHECK(p.readUInt8() == 0); CHECK(p.readUInt8() == 0); CHECK(p.readUInt8() == 0); END(p, CMSG_DESTROYITEM);
    }
    GUID(request::itemRefundInfo(G2), CMSG_ITEM_REFUND_INFO, G2);                // ItemRefundInfo::Read: ItemGuid
    GUID(request::itemRefund(G2), CMSG_ITEM_REFUND, G2);                         // ItemRefund::Read: ItemGuid
    GUID(request::itemTextQuery(G2), CMSG_ITEM_TEXT_QUERY, G2);                  // HandleItemTextQuery: itemGuid
    GUID(ListInventoryPacket::build(G1), CMSG_LIST_INVENTORY, G1);               // ListInventory::Read: VendorGuid
    {   // CMSG_LOOT_MASTER_GIVE - HandleLootMasterGiveOpcode: lootguid, uint8 slotid, target_playerguid
        auto p = request::lootMasterGive(G1, 2, G2);
        OP(p, CMSG_LOOT_MASTER_GIVE); CHECK(p.readUInt64() == G1); CHECK(p.readUInt8() == 2); CHECK(p.readUInt64() == G2);
        END(p, CMSG_LOOT_MASTER_GIVE);
    }
    {   // CMSG_MAIL_CREATE_TEXT_ITEM - HandleMailCreateTextItem: mailbox, uint32 mailId
        auto p = request::mailCreateTextItem(G1, 77);
        OP(p, CMSG_MAIL_CREATE_TEXT_ITEM); CHECK(p.readUInt64() == G1); CHECK(p.readUInt32() == 77); END(p, CMSG_MAIL_CREATE_TEXT_ITEM);
    }
    {   // CMSG_SELL_ITEM - SellItem::Read: VendorGuid, ItemGuid, uint32 Count
        auto p = SellItemPacket::build(G1, G2, 3);
        OP(p, CMSG_SELL_ITEM); CHECK(p.readUInt64() == G1); CHECK(p.readUInt64() == G2); CHECK(p.readUInt32() == 3); END(p, CMSG_SELL_ITEM);
    }
    {   // CMSG_BUYBACK_ITEM - BuybackItem::Read: VendorGuid, uint32 Slot
        auto p = BuybackItemPacket::build(G1, 74);
        OP(p, CMSG_BUYBACK_ITEM); CHECK(p.readUInt64() == G1); CHECK(p.readUInt32() == 74); END(p, CMSG_BUYBACK_ITEM);
    }
    {   // CMSG_WRAP_ITEM - WrapItem::Read: uint8 GiftBag, GiftSlot, ItemBag, ItemSlot
        auto p = request::wrapItem(255, 23, 19, 4);
        OP(p, CMSG_WRAP_ITEM); CHECK(p.readUInt8() == 255); CHECK(p.readUInt8() == 23); CHECK(p.readUInt8() == 19);
        CHECK(p.readUInt8() == 4); END(p, CMSG_WRAP_ITEM);
    }
}

// A WDBC table of uint32 fields (strings by offset into the string block) - made-up rows, not client data.
static pipeline::DBCFile wdbc(const std::vector<std::vector<uint32_t>>& rows, const std::string& strings) {
    std::vector<uint8_t> b = {'W', 'D', 'B', 'C'};
    auto u32 = [&](uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back(static_cast<uint8_t>(v >> (8 * i))); };
    const uint32_t fields = static_cast<uint32_t>(rows[0].size());
    u32(static_cast<uint32_t>(rows.size())); u32(fields); u32(fields * 4); u32(static_cast<uint32_t>(strings.size()));
    for (const auto& r : rows) for (uint32_t v : r) u32(v);
    b.insert(b.end(), strings.begin(), strings.end());
    pipeline::DBCFile f;
    CHECK(f.load(b));
    return f;
}

static void clientRequestsGmSurvey() {
    // CMSG_GMSURVEY_SUBMIT - TicketHandler.cpp HandleGMSurveySubmit: mainSurvey, then up to ten
    // { subSurveyId (0 ends), uint8 rank, comment }, then the closing comment.
    const std::string str = std::string("\0Q1\0Q2\0", 8);
    auto current = wdbc({{0, 7}}, std::string(1, '\0'));
    std::vector<uint32_t> surveyRow(11, 0); surveyRow[0] = 7; surveyRow[1] = 31; surveyRow[2] = 32;
    auto surveys = wdbc({surveyRow}, std::string(1, '\0'));
    auto questions = wdbc({{31, 1}, {32, 4}}, str);
    GmSurvey survey;
    survey.load(&current, &surveys, &questions, nullptr);
    CHECK(survey.loaded()); CHECK(survey.questionCount() == 2);
    CHECK(survey.answerSubmit(1, 3, "quick"));
    CHECK(survey.answerSubmit(2, 5, ""));
    survey.commentSubmit("thanks");
    auto p = request::gmSurveySubmit(survey.buildSubmit());
    OP(p, CMSG_GMSURVEY_SUBMIT);
    CHECK(p.readUInt32() == 7);
    CHECK(p.readUInt32() == 31); CHECK(p.readUInt8() == 3); CHECK(p.readString() == "quick");
    CHECK(p.readUInt32() == 32); CHECK(p.readUInt8() == 5); CHECK(p.readString() == "");
    CHECK(p.readUInt32() == 0);
    CHECK(p.readString() == "thanks");
    END(p, CMSG_GMSURVEY_SUBMIT);
}

static void clientRequestsChatGuild() {
    {   // CMSG_CHAT_IGNORED - HandleChatIgnoredOpcode: iguid, uint8 unk
        auto p = request::chatIgnored(G1, 1);
        OP(p, CMSG_CHAT_IGNORED); CHECK(p.readUInt64() == G1); CHECK(p.readUInt8() == 1); END(p, CMSG_CHAT_IGNORED);
    }
    {   // CMSG_GUILD_BANK_UPDATE_TAB - GuildBankUpdateTab::Read: Banker, uint8 BankTab, Name, Icon
        auto p = request::guildBankUpdateTab(G2, 1, "Mats", "INV_Misc_Bag_10");
        OP(p, CMSG_GUILD_BANK_UPDATE_TAB); CHECK(p.readUInt64() == G2); CHECK(p.readUInt8() == 1);
        CHECK(p.readString() == "Mats"); CHECK(p.readString() == "INV_Misc_Bag_10"); END(p, CMSG_GUILD_BANK_UPDATE_TAB);
    }
    {   // CMSG_GUILD_INFO_TEXT - GuildUpdateInfoText::Read: InfoText
        auto p = request::guildInfoText("Raids Wed");
        OP(p, CMSG_GUILD_INFO_TEXT); CHECK(p.readString() == "Raids Wed"); END(p, CMSG_GUILD_INFO_TEXT);
    }
    {   // CMSG_GUILD_RANK - GuildSetRankPermissions::Read: RankID, Flags, RankName, WithdrawGoldLimit, 6 x (flags, limit)
        const uint32_t rights[6] = {1, 3, 0, 0, 0, 0}, slots[6] = {5, 10, 0, 0, 0, 0};
        auto p = request::guildRank(2, 0x41, "Officer", 1000, rights, slots);
        OP(p, CMSG_GUILD_RANK); CHECK(p.readUInt32() == 2); CHECK(p.readUInt32() == 0x41); CHECK(p.readString() == "Officer");
        CHECK(p.readUInt32() == 1000);
        for (int t = 0; t < 6; ++t) { CHECK(p.readUInt32() == rights[t]); CHECK(p.readUInt32() == slots[t]); }
        END(p, CMSG_GUILD_RANK);
    }
    {   // CMSG_OFFER_PETITION - HandleOfferPetitionOpcode: uint32 junk, petitionguid, plguid
        auto p = request::offerPetition(G2, G1);
        OP(p, CMSG_OFFER_PETITION); CHECK(p.readUInt32() == 0); CHECK(p.readUInt64() == G2); CHECK(p.readUInt64() == G1);
        END(p, CMSG_OFFER_PETITION);
    }
    {   // CMSG_PETITION_SIGN - HandlePetitionSignOpcode: petitionGuid, uint8 unk
        auto p = request::petitionSign(G2);
        OP(p, CMSG_PETITION_SIGN); CHECK(p.readUInt64() == G2); CHECK(p.readUInt8() == 0); END(p, CMSG_PETITION_SIGN);
    }
    GUID(request::turnInPetition(G2), CMSG_TURN_IN_PETITION, G2);                // HandleTurnInPetitionOpcode
    U8(request::queryGuildBankText(3), MSG_QUERY_GUILD_BANK_TEXT, 3);            // GuildBankTextQuery::Read: Tab
    GUID(request::petitionShowSignatures(G2), CMSG_PETITION_SHOW_SIGNATURES, G2); // HandlePetitionShowSignOpcode
    {   // CMSG_VOICE_SESSION_ENABLE - HandleVoiceSessionEnableOpcode: uint8 voice, uint8 microphone
        auto p = request::voiceSessionEnable(false, false);
        OP(p, CMSG_VOICE_SESSION_ENABLE); CHECK(p.readUInt8() == 0); CHECK(p.readUInt8() == 0); END(p, CMSG_VOICE_SESSION_ENABLE);
    }
}

static void clientRequestsChannels() {
    // ChannelHandler.cpp: channel name and target name (HandleChannelPassword ... HandleChannelUnban)
    struct Two { LogicalOpcode op; const char* name; };
    const Two two[] = {
        {Opcode::CMSG_CHANNEL_PASSWORD, "CMSG_CHANNEL_PASSWORD"}, {Opcode::CMSG_CHANNEL_SET_OWNER, "CMSG_CHANNEL_SET_OWNER"},
        {Opcode::CMSG_CHANNEL_MODERATOR, "CMSG_CHANNEL_MODERATOR"}, {Opcode::CMSG_CHANNEL_UNMODERATOR, "CMSG_CHANNEL_UNMODERATOR"},
        {Opcode::CMSG_CHANNEL_MUTE, "CMSG_CHANNEL_MUTE"}, {Opcode::CMSG_CHANNEL_UNMUTE, "CMSG_CHANNEL_UNMUTE"},
        {Opcode::CMSG_CHANNEL_INVITE, "CMSG_CHANNEL_INVITE"}, {Opcode::CMSG_CHANNEL_KICK, "CMSG_CHANNEL_KICK"},
        {Opcode::CMSG_CHANNEL_BAN, "CMSG_CHANNEL_BAN"}, {Opcode::CMSG_CHANNEL_UNBAN, "CMSG_CHANNEL_UNBAN"},
    };
    for (const auto& t : two) {
        auto p = ChannelModerationPacket::build(t.op, "Raiders", "Arthas");
        op(p, t.op, t.name); CHECK(p.readString() == "Raiders"); CHECK(p.readString() == "Arthas"); end(p, t.name);
    }
    // the channel name alone (HandleChannelList, HandleChannelDisplayListQuery, HandleChannelAnnouncements,
    // HandleChannelModerateOpcode, HandleChannelOwner)
    const Two one[] = {
        {Opcode::CMSG_CHANNEL_LIST, "CMSG_CHANNEL_LIST"}, {Opcode::CMSG_CHANNEL_DISPLAY_LIST, "CMSG_CHANNEL_DISPLAY_LIST"},
        {Opcode::CMSG_CHANNEL_ANNOUNCEMENTS, "CMSG_CHANNEL_ANNOUNCEMENTS"}, {Opcode::CMSG_CHANNEL_MODERATE, "CMSG_CHANNEL_MODERATE"},
        {Opcode::CMSG_CHANNEL_OWNER, "CMSG_CHANNEL_OWNER"},
    };
    for (const auto& t : one) {
        auto p = request::channelNameRequest(t.op, "Raiders");
        op(p, t.op, t.name); CHECK(p.readString() == "Raiders"); end(p, t.name);
    }
    EMPTY(request::declineChannelInvite(), CMSG_DECLINE_CHANNEL_INVITE);         // HandleChannelDeclineInvite reads nothing
}

// P20 the last client opcodes AzerothCore handles that the census found unsent.
static void clientRequestsP20() {
    {   // CMSG_BUG - MiscHandler.cpp HandleBugOpcode: suggestion >> contentlen >> content, typelen >> type
        auto p = request::bugReport(true, "Map tears near Dalaran", "Suggestion");
        OP(p, CMSG_BUG); CHECK(p.readUInt32() == 1); CHECK(p.readUInt32() == 23); CHECK(p.readString() == "Map tears near Dalaran");
        CHECK(p.readUInt32() == 11); CHECK(p.readString() == "Suggestion"); END(p, CMSG_BUG);
    }
    {   // CMSG_SET_CHANNEL_WATCH / CMSG_CLEAR_CHANNEL_WATCH - ChannelHandler.cpp HandleSetChannelWatch /
        // HandleClearChannelWatch: recvPacket >> channelName
        auto s = request::setChannelWatch("Trade - City");
        OP(s, CMSG_SET_CHANNEL_WATCH); CHECK(s.readString() == "Trade - City"); END(s, CMSG_SET_CHANNEL_WATCH);
        auto c = request::clearChannelWatch("Trade - City");
        OP(c, CMSG_CLEAR_CHANNEL_WATCH); CHECK(c.readString() == "Trade - City"); END(c, CMSG_CLEAR_CHANNEL_WATCH);
    }
    U32(request::emote(0), CMSG_EMOTE, 0u);                 // ChatPackets.cpp EmoteClient::Read: _worldPacket >> EmoteID
    GUID(request::enableTaxi(G1), CMSG_ENABLETAXI, G1);     // Opcodes.cpp -> HandleTaxiQueryAvailableNodes: recvData >> guid
    {   // CMSG_UPDATE_PROJECTILE_POSITION - SpellHandler.cpp HandleUpdateProjectilePosition: casterGuid, spellId,
        // castCount, x, y, z
        auto p = request::updateProjectilePosition(G1, 62306, 9, 5100.5f, 2840.25f, 409.75f);
        OP(p, CMSG_UPDATE_PROJECTILE_POSITION); CHECK(p.readUInt64() == G1); CHECK(p.readUInt32() == 62306);
        CHECK(p.readUInt8() == 9); CHECK(p.readFloat() == 5100.5f); CHECK(p.readFloat() == 2840.25f);
        CHECK(p.readFloat() == 409.75f); END(p, CMSG_UPDATE_PROJECTILE_POSITION);
    }
    EMPTY(request::moveWorldportAck(), MSG_MOVE_WORLDPORT_ACK);   // MovementHandler.cpp HandleMoveWorldportAckOpcode reads nothing
}

int main(int argc, char** argv) {
    if (argc != 2) { std::fprintf(stderr, "usage: %s opcodes.json\n", argv[0]); return 2; }
    OpcodeTable table;
    if (!table.loadFromJson(argv[1])) { std::fprintf(stderr, "cannot load %s\n", argv[1]); return 2; }
    setActiveOpcodeTable(&table);
    authCharacter();
    worldSession();
    movement();
    movementRequests();
    combatSpells();
    chatSocialGuild();
    itemsLootTradeMail();
    questsGossip();
    groupsLfg();
    pvpArena();
    clientRequestsWorldSession();
    clientRequestsPvp();
    clientRequestsQuests();
    clientRequestsCharacter();
    clientRequestsCombat();
    clientRequestsGroups();
    clientRequestsItems();
    clientRequestsGmSurvey();
    clientRequestsChatGuild();
    clientRequestsChannels();
    clientRequestsMisc();
    clientRequestsFactionChange();
    clientRequestsLagAndPending();
    clientRequestsTalentPreviewAndMirror();
    clientRequestsP20();
    setActiveOpcodeTable(nullptr);
    if (failures) { std::fprintf(stderr, "wotlk client packets vs AzerothCore: %d failure(s)\n", failures); return 1; }
    std::printf("wotlk client packets vs AzerothCore: all passed (%d packets)\n", checked);
    return 0;
}
