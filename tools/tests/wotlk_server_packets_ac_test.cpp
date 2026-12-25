// 4.1883 P20: the client's WotLK (3.3.5a, build 12340) parsers for server packets, each fed a packet written in the
// exact order AzerothCore 4e80596 writes it (the writing function is named next to every block). Each block builds
// the packet field by field under the real opcode table (Data/expansions/wotlk/opcodes.json), runs the client
// parser on it, checks every field it hands back and checks that the parser stopped at the packet's end - a field
// the server writes that the client leaves on the wire, or one it reads that the server never wrote, fails here.
//
// Mismatches this test found and 4.1883 fixed in the parsers:
//   SMSG_PARTY_COMMAND_RESULT     GroupHandler.cpp WorldSession::SendPartyResult ends with uint32 val (the LFD boot
//                                 cooldown); PartyCommandResultParser stopped after the result and dropped it
//   SMSG_CALENDAR_*               the calendar packets were read inline in the dispatch table, where nothing could
//                                 check them; they are calendar_data.cpp functions now, tested below. The update
//                                 alert's repeat option and invite limit were skipped unread; kept now
//
// Mismatches 4.1888 found and fixed (the inline reads moved to session_packets.cpp so they can be called here):
//   SMSG_LFG_ROLE_CHECK_UPDATE    the member count was read and the members behind it (guid, ready, roles,
//                                 level, leader first) were not
//   SMSG_LFG_JOIN_RESULT          BuildPartyLockDungeonBlock after result/state was left unread
//   SMSG_LFG_UPDATE_PLAYER/PARTY  the comment after the dungeon list was left unread
//   SMSG_SPELL_GO                 nothing after SpellCastTargets was read: power left, rune list, missile
//                                 elevation/delay, ammo, visual chain, the DEST_LOCATION byte
//   SMSG_SPELL_START              power left, ammo and the UNKNOWN_23 pair after SpellCastTargets unread
//   SMSG_LOGIN_SETTIMESPEED       the uint32 0 after the speed ("added in 3.1.2") unread
//
// Mismatches 4.1890 found and fixed (the movement reads moved to movement_packets.cpp):
//   SMSG_MONSTER_MOVE_TRANSPORT   MoveSplineInit::Launch writes packed mover, packed transport, int8 seat; the
//                                 client read uint64 mover, a byte and uint64 transport, so every field was off
//   MSG_MOVE_* relays             only up to the transport block was read; pitch, fall time, jump and spline
//                                 elevation (WriteMovementInfo) were left on the wire
//   MSG_MOVE_SET_*_SPEED          the speed was taken from the packet's last four bytes, not read in order
//   SMSG_NAME_QUERY_RESPONSE      NameQueryResponse::Write's Declined byte (and 5 declined names) left unread
//   SMSG_CREATURE_QUERY_RESPONSE  ModHealth, ModMana, RacialLeader, 6 quest items, movementId left unread
//   SMSG_GAMEOBJECT_QUERY_RESPONSE  size and 6 quest items after the data fields left unread
//   SMSG_QUESTGIVER_QUEST_DETAILS cast spell, title, talents, arena, factions and emotes left unread
//   SMSG_ARENA_TEAM_QUERY_RESPONSE  the five emblem/border fields after the type left unread
//   SMSG_AUTH_CHALLENGE           WorldSocket::SendAuthChallenge's 32 trailing seed bytes left unread
// Mismatches 4.1892 found and fixed (SMSG_BATTLEFIELD_STATUS, MSG_PVP_LOG_DATA and the quest notices tested here):
//   SMSG_BATTLEFIELD_STATUS       STATUS_IN_PROGRESS: Time2 (elapsed) and the arena faction byte left unread, and
//                                 Time1 (auto-leave) stored as an invitation timeout
//   SMSG_QUESTGIVER_QUEST_COMPLETE  experience, money, honor, talents, arena points left unread
//   SMSG_QUESTUPDATE_ADD_KILL     the trailing objective guid left unread
// and in client requests (wotlk_client_packets_ac_test.cpp):
//   CMSG_LEAVE_BATTLEFIELD        sent empty; HandleBattlefieldLeaveOpcode skips 8 bytes first, so AC dropped it
// and in a client request (wotlk_client_packets_ac_test.cpp):
//   CMSG_MOVE_HOVER/FEATHER_FALL/WATER_WALK/SET_CAN_FLY_ACK  MiscHandler.cpp HandleMoveFlagChangeOpcode reads a
//                                 uint32 isApplied after the movement info; it was missing, so AC aborted the ack
//
// Mismatches 4.1894 found and fixed (the combat notices moved to notice_packets.cpp):
//   SMSG_SPELLNONMELEEDAMAGELOG   Unit::SendSpellNonMeleeDamageLog ends with uint8(HitInfo & debug bits); unread
//   SMSG_SPELLHEALLOG             Unit::SendHealSpellLog ends with uint8 0 after the crit byte; unread
//   SMSG_PROCRESIST               Unit::SendSpellDamageResist ends with uint8 0; unread
//   SMSG_PET_CAST_FAILED          Spell::SendPetCastResult writes WriteCastResultInfo; the result's trailing ids
//                                 (spell focus, totems, area) were left unread - CastFailedParser reads it now
//   SMSG_MIRRORIMAGE_DATA         HandleMirrorImageDataRequest's 53-byte appearance/item block was left unread
//   SMSG_GROUP_INVITE             HandleGroupInviteOpcode's uint32 0, uint8 count, uint32 0 after the name; unread
//   SMSG_INSTANCE_SAVE_CREATED    InstanceMap::PermBindAllPlayers' uint32 0; unread
//   SMSG_LOOT_ALL_PASSED          Group::SendLootAllPassed writes the random property before the suffix; the
//                                 two were named the other way round
//   SMSG_ITEM_PUSH_RESULT         Player::SendNewItem's last uint32 (count in inventory) was left unread
//   SMSG_SELL_ITEM / BUY_FAILED   SendSellError / SendBuyError put a uint32 param before the result when it is
//                                 non-zero; its low byte was read as the result
//   SMSG_INVENTORY_CHANGE_FAILURE SendEquipError's required level for PURCHASE_LEVEL_TOO_LOW (87) and the 81 /
//                                 84 / 85 / 89 tails were left unread
//   SMSG_SOCKET_GEMS_RESULT       Item::SendUpdateSockets' four enchant ids were left unread
//   SMSG_LOOT_RELEASE_RESPONSE    Player::SendLootRelease's guid and uint8 1 were left unread
//   SMSG_READ_ITEM_FAILED         HandleReadItem's item guid was left unread
//   SMSG_UPDATE_OBJECT            a LIVING block's spline (Movement::PacketBuilder::WriteCreate) was read with an
//                                 animation byte and time after the duration mods whenever the ANIMATION spline
//                                 flag was set; WriteCreate never writes them
//   SMSG_TRIGGER_CINEMATIC / SMSG_TRIGGER_MOVIE / SMSG_RESET_FAILED_NOTIFY  the uint32 each carries was skipped
//   SMSG_ARENA_TEAM_EVENT         ArenaTeam::BroadcastEvent's trailing guid was left unread
//   SMSG_CHANNEL_NOTIFY           the shared read took "a guid if eight bytes remain" for every notice: YOU_JOINED's
//                                 flags and ids, YOU_LEFT's, MODE_CHANGE's flag bytes and the second guid of a kick
//                                 or ban were misread or left; parseChannelNotify follows each Channel::Make* body
// Mismatches 4.1902 found and fixed (the auction, item and mail notices moved to session_packets.cpp):
//   SMSG_ITEM_NAME_QUERY_RESPONSE HandleItemNameQueryOpcode's trailing uint32 InventoryType was left unread
//   SMSG_ITEM_REFUND_RESULT       Player::RefundItem's refunded money, honor, arena and costs after a success were
//                                 left unread
//   SMSG_SEND_MAIL_RESULT         Player::SendMailResult's equip error / taken item guid and count were left unread
// Mismatch 4.1903 found and fixed (the achievement blocks moved to session_packets.cpp):
//   SMSG_RESPOND_INSPECT_ACHIEVEMENTS  BuildAllDataPacket's criteria records carry two packed guids; they were read
//                                 as a fixed uint64 and two words, so every record after the first was misread
// 4.1894 the Warden cheat-check exchange: WardenWin::RequestChecks read by parseWardenCheatChecksRequest, and
//   buildWardenCheatChecksResult's answer read as WardenWin::HandleData reads it (length, BuildChecksum, results)
//   SMSG_PETITION_QUERY_RESPONSE  SendPetitionQueryOpcode's eleven trailing fields were skipped
#include "game/world_packets.hpp"
#include "game/entity.hpp"
#include "game/calendar_data.hpp"
#include "game/session_packets.hpp"
#include "game/notice_packets.hpp"
#include "game/framexml_notice_events.hpp"
#include "game/warden_packets.hpp"
#include "auth/crypto.hpp"
#include "game/movement_packets.hpp"
#include "game/collision_height_packet.hpp"
#include "game/achievement_criteria.hpp"
#include "game/opcode_table.hpp"
#include "game/opcodes.hpp"
#include "network/packet.hpp"
#include <cstdio>
#include <zlib.h>
#include <string>
#include <vector>

using namespace wowee;
using namespace wowee::game;

static int failures = 0;
static int checked = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

// A server packet under its wire opcode; the table must map it.
static network::Packet make(LogicalOpcode lop, const char* name) {
    ++checked;
    uint16_t w = wireOpcode(lop);
    if (w == 0xFFFF) { std::fprintf(stderr, "FAIL opcode %s: not in the table\n", name); ++failures; }
    return network::Packet(w);
}
// The parser read exactly what AzerothCore wrote.
static void end(const network::Packet& p, const char* name) {
    if (p.getReadPos() != p.getSize()) {
        std::fprintf(stderr, "FAIL %s: read %zu of %zu bytes\n", name, p.getReadPos(), p.getSize());
        ++failures;
    }
}
#define MAKE(X) make(Opcode::X, #X)
#define END(p, X) end(p, #X)

static const uint64_t G1 = 0x0600000000001234ull;   // a player
static const uint64_t G2 = 0xF130000000005678ull;   // a creature
static const uint64_t G3 = 0x0000000000000042ull;

static uint32_t packed(int y, int mo, int d, int h, int mi) {
    WowDate t; t.yearSince2000 = y; t.month = mo; t.day = d; t.hour = h; t.minute = mi; t.weekday = 3;
    return packWowPackedTime(t);
}

static void calendar() {
    const uint32_t T1 = packed(10, 6, 15, 20, 30), T2 = packed(10, 6, 16, 21, 0), T3 = packed(10, 6, 14, 9, 5);

    {   // SMSG_CALENDAR_SEND_EVENT - CalendarMgr::SendCalendarEvent: uint8 sendType, packed creator, uint64 eventId,
        // title, description, uint8 type, uint8 repeat, uint32 maxInvites, int32 dungeonId, uint32 flags,
        // packed time, packed timezone time, uint32 guildId, uint32 count,
        // count x {packed guid, uint8 level, uint8 status, uint8 rank, uint8 guildMember, uint64 inviteId,
        // packed statusTime, text}
        auto p = MAKE(SMSG_CALENDAR_SEND_EVENT);
        p.writeUInt8(1); p.writePackedGuid(G1); p.writeUInt64(77); p.writeString("Naxx"); p.writeString("Bring flasks");
        p.writeUInt8(1); p.writeUInt8(0); p.writeUInt32(100); p.writeUInt32(static_cast<uint32_t>(-1));
        p.writeUInt32(0x400); p.writeUInt32(T1); p.writeUInt32(T2); p.writeUInt32(9); p.writeUInt32(2);
        p.writePackedGuid(G1); p.writeUInt8(80); p.writeUInt8(1); p.writeUInt8(2); p.writeUInt8(1);
        p.writeUInt64(501); p.writeUInt32(T3); p.writeString("");
        p.writePackedGuid(G3); p.writeUInt8(79); p.writeUInt8(3); p.writeUInt8(0); p.writeUInt8(0);
        p.writeUInt64(502); p.writeUInt32(T2); p.writeString("late");
        CalendarEventDetail d;
        CHECK(parseCalendarSendEvent(p, d));
        CHECK(d.sendType == 1); CHECK(d.creatorGuid == G1); CHECK(d.eventId == 77);
        CHECK(d.title == "Naxx"); CHECK(d.description == "Bring flasks"); CHECK(d.type == 1);
        CHECK(d.repeatOption == 0); CHECK(d.maxInvites == 100); CHECK(d.dungeonId == -1); CHECK(d.flags == 0x400);
        CHECK(d.eventTimePacked == T1); CHECK(packWowPackedTime(d.timeZoneTime) == T2); CHECK(d.guildId == 9);
        CHECK(d.invitees.size() == 2);
        if (d.invitees.size() == 2) {
            CHECK(d.invitees[0].guid == G1); CHECK(d.invitees[0].level == 80); CHECK(d.invitees[0].status == 1);
            CHECK(d.invitees[0].rank == 2); CHECK(d.invitees[0].isGuildMember); CHECK(d.invitees[0].inviteId == 501);
            CHECK(packWowPackedTime(d.invitees[0].statusTime) == T3); CHECK(d.invitees[0].note.empty());
            CHECK(d.invitees[1].guid == G3); CHECK(!d.invitees[1].isGuildMember); CHECK(d.invitees[1].note == "late");
        }
        END(p, SMSG_CALENDAR_SEND_EVENT);
    }
    {   // SMSG_CALENDAR_EVENT_INVITE_ALERT - CalendarMgr::SendCalendarEventInviteAlert: uint64 eventId, title,
        // packed time, uint32 flags, uint32 type, int32 dungeonId, uint64 inviteId, uint8 status, uint8 rank,
        // packed creator, packed sender
        auto p = MAKE(SMSG_CALENDAR_EVENT_INVITE_ALERT);
        p.writeUInt64(77); p.writeString("Naxx"); p.writeUInt32(T1); p.writeUInt32(0x400); p.writeUInt32(1);
        p.writeUInt32(static_cast<uint32_t>(-1)); p.writeUInt64(501); p.writeUInt8(0); p.writeUInt8(1);
        p.writePackedGuid(G1); p.writePackedGuid(G3);
        CalendarInviteAlert a;
        CHECK(parseCalendarEventInviteAlert(p, a));
        CHECK(a.event.eventId == 77); CHECK(a.event.title == "Naxx"); CHECK(a.event.eventTimePacked == T1);
        CHECK(a.event.flags == 0x400); CHECK(a.event.type == 1); CHECK(a.event.dungeonId == -1);
        CHECK(a.invite.inviteId == 501); CHECK(a.invite.status == 0); CHECK(a.invite.rank == 1);
        CHECK(a.event.creatorGuid == G1); CHECK(a.senderGuid == G3);
        CHECK(a.invite.eventId == 77); CHECK(a.invite.isGuildEvent); CHECK(a.invite.creatorGuid == G1);
        END(p, SMSG_CALENDAR_EVENT_INVITE_ALERT);
    }
    {   // SMSG_CALENDAR_EVENT_STATUS - CalendarMgr::SendCalendarEventStatus: packed invitee, uint64 eventId,
        // packed time, uint32 flags, uint8 status, uint8 rank, packed statusTime
        auto p = MAKE(SMSG_CALENDAR_EVENT_STATUS);
        p.writePackedGuid(G3); p.writeUInt64(77); p.writeUInt32(T1); p.writeUInt32(0x40); p.writeUInt8(1);
        p.writeUInt8(0); p.writeUInt32(T3);
        CalendarStatusUpdate s;
        CHECK(parseCalendarEventStatus(p, s));
        CHECK(s.invitee == G3); CHECK(s.eventId == 77); CHECK(s.eventTimePacked == T1); CHECK(s.flags == 0x40);
        CHECK(s.status == 1); CHECK(s.rank == 0); CHECK(packWowPackedTime(s.statusTime) == T3);
        END(p, SMSG_CALENDAR_EVENT_STATUS);
    }
    {   // SMSG_CALENDAR_EVENT_INVITE - CalendarMgr::SendCalendarEventInvite: packed invitee, uint64 eventId,
        // uint64 inviteId, uint8 level, uint8 status, uint8 hasStatusTime, [packed statusTime],
        // uint8 (sender != invitee: false only for a sign-up)
        auto p = MAKE(SMSG_CALENDAR_EVENT_INVITE);
        p.writePackedGuid(G3); p.writeUInt64(77); p.writeUInt64(502); p.writeUInt8(79); p.writeUInt8(3);
        p.writeUInt8(1); p.writeUInt32(T2); p.writeUInt8(1);
        CalendarInviteUpdate u;
        CHECK(parseCalendarEventInvite(p, u));
        CHECK(u.row.guid == G3); CHECK(u.eventId == 77); CHECK(u.row.inviteId == 502); CHECK(u.row.level == 79);
        CHECK(u.row.status == 3); CHECK(packWowPackedTime(u.row.statusTime) == T2); CHECK(!u.isSignUp);
        END(p, SMSG_CALENDAR_EVENT_INVITE);

        auto q = MAKE(SMSG_CALENDAR_EVENT_INVITE);   // a sign-up: no status time, and the last byte 0
        q.writePackedGuid(G1); q.writeUInt64(78); q.writeUInt64(503); q.writeUInt8(80); q.writeUInt8(7);
        q.writeUInt8(0); q.writeUInt8(0);
        CHECK(parseCalendarEventInvite(q, u));
        CHECK(u.row.guid == G1); CHECK(u.eventId == 78); CHECK(u.row.status == 7); CHECK(u.isSignUp);
        END(q, SMSG_CALENDAR_EVENT_INVITE);
    }
    {   // SMSG_CALENDAR_EVENT_INVITE_REMOVED - CalendarMgr::SendCalendarEventInviteRemove: packed invitee,
        // uint64 eventId, uint32 flags, uint8 1
        auto p = MAKE(SMSG_CALENDAR_EVENT_INVITE_REMOVED);
        p.writePackedGuid(G3); p.writeUInt64(77); p.writeUInt32(0x400); p.writeUInt8(1);
        CalendarInviteRemoved r;
        CHECK(parseCalendarEventInviteRemoved(p, r));
        CHECK(r.invitee == G3); CHECK(r.eventId == 77); CHECK(r.flags == 0x400);
        END(p, SMSG_CALENDAR_EVENT_INVITE_REMOVED);
    }
    {   // SMSG_CALENDAR_EVENT_INVITE_REMOVED_ALERT - CalendarMgr::SendCalendarEventInviteRemoveAlert:
        // uint64 eventId, packed time, uint32 flags, uint8 status
        auto p = MAKE(SMSG_CALENDAR_EVENT_INVITE_REMOVED_ALERT);
        p.writeUInt64(77); p.writeUInt32(T1); p.writeUInt32(0x400); p.writeUInt8(4);
        CalendarInviteRemovedAlert r;
        CHECK(parseCalendarEventInviteRemovedAlert(p, r));
        CHECK(r.eventId == 77); CHECK(r.eventTimePacked == T1); CHECK(r.flags == 0x400); CHECK(r.status == 4);
        END(p, SMSG_CALENDAR_EVENT_INVITE_REMOVED_ALERT);
    }
    {   // SMSG_CALENDAR_EVENT_UPDATED_ALERT - CalendarMgr::SendCalendarEventUpdateAlert: uint8 1, uint64 eventId,
        // packed old time, uint32 flags, packed time, uint8 type, int32 dungeonId, title, description,
        // uint8 repeat, uint32 maxInvites, uint32 0
        auto p = MAKE(SMSG_CALENDAR_EVENT_UPDATED_ALERT);
        p.writeUInt8(1); p.writeUInt64(77); p.writeUInt32(T3); p.writeUInt32(0x400); p.writeUInt32(T1);
        p.writeUInt8(2); p.writeUInt32(533); p.writeString("Naxx 25"); p.writeString("moved");
        p.writeUInt8(0); p.writeUInt32(100); p.writeUInt32(0);
        CalendarEventUpdate u;
        CHECK(parseCalendarEventUpdatedAlert(p, u));
        CHECK(u.eventId == 77); CHECK(u.oldTimePacked == T3); CHECK(u.flags == 0x400); CHECK(u.eventTimePacked == T1);
        CHECK(u.type == 2); CHECK(u.dungeonId == 533); CHECK(u.title == "Naxx 25"); CHECK(u.description == "moved");
        CHECK(u.repeatOption == 0); CHECK(u.maxInvites == 100);
        END(p, SMSG_CALENDAR_EVENT_UPDATED_ALERT);
    }
    {   // SMSG_CALENDAR_EVENT_REMOVED_ALERT - CalendarMgr::SendCalendarEventRemovedAlert: uint8 1, uint64 eventId,
        // packed time
        auto p = MAKE(SMSG_CALENDAR_EVENT_REMOVED_ALERT);
        p.writeUInt8(1); p.writeUInt64(77); p.writeUInt32(T1);
        CalendarEventRemoved r;
        CHECK(parseCalendarEventRemovedAlert(p, r));
        CHECK(r.eventId == 77); CHECK(r.eventTimePacked == T1);
        END(p, SMSG_CALENDAR_EVENT_REMOVED_ALERT);
    }
    {   // SMSG_CALENDAR_EVENT_MODERATOR_STATUS_ALERT - CalendarMgr::SendCalendarEventModeratorStatusAlert:
        // packed invitee, uint64 eventId, uint8 rank, uint8 1
        auto p = MAKE(SMSG_CALENDAR_EVENT_MODERATOR_STATUS_ALERT);
        p.writePackedGuid(G3); p.writeUInt64(77); p.writeUInt8(1); p.writeUInt8(1);
        CalendarModeratorStatus m;
        CHECK(parseCalendarEventModeratorStatus(p, m));
        CHECK(m.invitee == G3); CHECK(m.eventId == 77); CHECK(m.rank == 1);
        END(p, SMSG_CALENDAR_EVENT_MODERATOR_STATUS_ALERT);
    }
    {   // SMSG_CALENDAR_COMMAND_RESULT - CalendarMgr::SendCalendarCommandResult: uint32 0, uint8 0,
        // param (CALENDAR_ERROR_ALREADY_INVITED_TO_EVENT_S and the like) or uint8 0, uint32 err
        auto p = MAKE(SMSG_CALENDAR_COMMAND_RESULT);
        p.writeUInt32(0); p.writeUInt8(0); p.writeString("Jaina"); p.writeUInt32(21);
        CalendarCommandResult r;
        CHECK(parseCalendarCommandResult(p, r));
        CHECK(r.param == "Jaina"); CHECK(r.error == 21);
        END(p, SMSG_CALENDAR_COMMAND_RESULT);

        auto q = MAKE(SMSG_CALENDAR_COMMAND_RESULT);
        q.writeUInt32(0); q.writeUInt8(0); q.writeUInt8(0); q.writeUInt32(1);
        CHECK(parseCalendarCommandResult(q, r));
        CHECK(r.param.empty()); CHECK(r.error == 1);
        END(q, SMSG_CALENDAR_COMMAND_RESULT);
    }
    {   // SMSG_CALENDAR_RAID_LOCKOUT_ADDED / _REMOVED - WorldSession::SendCalendarRaidLockout: [packed now, added
        // only], uint32 mapId, uint32 difficulty, uint32 seconds to reset, ObjectGuid instance (uint64)
        auto p = MAKE(SMSG_CALENDAR_RAID_LOCKOUT_ADDED);
        p.writeUInt32(T1); p.writeUInt32(533); p.writeUInt32(1); p.writeUInt32(86400); p.writeUInt64(0x1F40000000000007ull);
        CalendarLockoutChange c;
        CHECK(parseCalendarRaidLockout(p, true, c));
        CHECK(c.nowPacked == T1); CHECK(c.lockout.mapId == 533); CHECK(c.lockout.difficulty == 1);
        CHECK(c.lockout.secondsRemaining == 86400); CHECK(c.lockout.instanceGuid == 0x1F40000000000007ull);
        END(p, SMSG_CALENDAR_RAID_LOCKOUT_ADDED);

        auto q = MAKE(SMSG_CALENDAR_RAID_LOCKOUT_REMOVED);
        q.writeUInt32(533); q.writeUInt32(1); q.writeUInt32(0); q.writeUInt64(0x1F40000000000007ull);
        CHECK(parseCalendarRaidLockout(q, false, c));
        CHECK(c.nowPacked == 0); CHECK(c.lockout.mapId == 533); CHECK(c.lockout.secondsRemaining == 0);
        CHECK(c.lockout.instanceGuid == 0x1F40000000000007ull);
        END(q, SMSG_CALENDAR_RAID_LOCKOUT_REMOVED);
    }
    {   // SMSG_CALENDAR_RAID_LOCKOUT_UPDATED - WorldSession::SendCalendarRaidLockoutUpdated: packed now,
        // uint32 mapId, uint32 difficulty, uint32 old seconds to reset, uint32 new seconds to reset
        auto p = MAKE(SMSG_CALENDAR_RAID_LOCKOUT_UPDATED);
        p.writeUInt32(T1); p.writeUInt32(631); p.writeUInt32(3); p.writeUInt32(3600); p.writeUInt32(608400);
        CalendarLockoutUpdate u;
        CHECK(parseCalendarRaidLockoutUpdated(p, u));
        CHECK(u.nowPacked == T1); CHECK(u.mapId == 631); CHECK(u.difficulty == 3);
        CHECK(u.oldSeconds == 3600); CHECK(u.newSeconds == 608400);
        END(p, SMSG_CALENDAR_RAID_LOCKOUT_UPDATED);
    }
    {   // SMSG_CALENDAR_FILTER_GUILD - Guild::MassInviteToEvent: uint32 count, count x {packed guid, uint8 0};
        // SMSG_CALENDAR_ARENA_TEAM - ArenaTeam::MassInviteToEvent, the same rows
        auto p = MAKE(SMSG_CALENDAR_FILTER_GUILD);
        p.writeUInt32(3); p.writePackedGuid(G1); p.writeUInt8(0); p.writePackedGuid(G3); p.writeUInt8(0);
        p.writePackedGuid(0x0600000000000099ull); p.writeUInt8(0);
        std::vector<uint64_t> v;
        CHECK(parseCalendarMassInvite(p, v, 100));
        CHECK(v.size() == 3);
        if (v.size() == 3) { CHECK(v[0] == G1); CHECK(v[1] == G3); CHECK(v[2] == 0x0600000000000099ull); }
        END(p, SMSG_CALENDAR_FILTER_GUILD);

        auto q = MAKE(SMSG_CALENDAR_ARENA_TEAM);
        q.writeUInt32(2); q.writePackedGuid(G3); q.writeUInt8(0); q.writePackedGuid(G1); q.writeUInt8(0);
        CHECK(parseCalendarMassInvite(q, v, 100));
        CHECK(v.size() == 2);
        if (v.size() == 2) { CHECK(v[0] == G3); CHECK(v[1] == G1); }
        END(q, SMSG_CALENDAR_ARENA_TEAM);
    }
}

static void achievements() {
    {   // SMSG_CRITERIA_UPDATE - AchievementMgr::SendCriteriaUpdate: uint32 criteria id (read by the handler),
        // then appendPackGUID(counter), packed player, uint32 timed flag, packed date, uint32 timeElapsed,
        // uint32 timeElapsed again (or seconds since creation, for an average criteria)
        auto p = MAKE(SMSG_CRITERIA_UPDATE);
        const uint32_t T = packed(10, 1, 2, 3, 4);
        p.writeUInt32(4224); p.writePackedGuid(1500); p.writePackedGuid(G1); p.writeUInt32(1); p.writeUInt32(T);
        p.writeUInt32(30); p.writeUInt32(30);
        CriteriaProgressRecord r;
        r.criteriaId = p.readUInt32();
        CHECK(readCriteriaProgressTail(p, r));
        CHECK(r.criteriaId == 4224); CHECK(r.counter == 1500); CHECK(r.playerGuid == G1); CHECK(r.flags == 1);
        CHECK(r.date == T); CHECK(r.timeElapsed == 30);
        END(p, SMSG_CRITERIA_UPDATE);
    }
}

static void combatSpells() {
    {   // SMSG_ATTACKSTART - Unit::SendMeleeAttackStart: ObjectGuid attacker, ObjectGuid victim (full uint64s)
        auto p = MAKE(SMSG_ATTACKSTART);
        p.writeUInt64(G1); p.writeUInt64(G2);
        AttackStartData d;
        CHECK(AttackStartParser::parse(p, d));
        CHECK(d.attackerGuid == G1); CHECK(d.victimGuid == G2);
        END(p, SMSG_ATTACKSTART);
    }
    {   // SMSG_ATTACKSTOP - WorldPackets::Combat::SAttackStop::Write: packed attacker, packed victim, uint32 NowDead
        auto p = MAKE(SMSG_ATTACKSTOP);
        p.writePackedGuid(G1); p.writePackedGuid(G2); p.writeUInt32(1);
        AttackStopData d;
        CHECK(AttackStopParser::parse(p, d));
        CHECK(d.attackerGuid == G1); CHECK(d.victimGuid == G2); CHECK(d.unknown == 1);
        END(p, SMSG_ATTACKSTOP);
    }
    {   // SMSG_CAST_FAILED - Spell::SendCastResult -> Spell::WriteCastResultInfo: uint8 castCount, uint32 spellId,
        // uint8 result, then per result: REQUIRES_SPELL_FOCUS (102) uint32 focus; TOTEMS (131) / TOTEM_CATEGORY
        // (130) a uint32 per non-zero id
        auto p = MAKE(SMSG_CAST_FAILED);
        p.writeUInt8(2); p.writeUInt32(2550); p.writeUInt8(102); p.writeUInt32(4);
        CastFailedData d;
        CHECK(CastFailedParser::parse(p, d));
        CHECK(d.castCount == 2); CHECK(d.spellId == 2550); CHECK(d.result == 102); CHECK(d.miscArg == 4);
        END(p, SMSG_CAST_FAILED);

        auto q = MAKE(SMSG_CAST_FAILED);
        q.writeUInt8(0); q.writeUInt32(2657); q.writeUInt8(130); q.writeUInt32(165); q.writeUInt32(14);
        CHECK(CastFailedParser::parse(q, d));
        CHECK(d.spellId == 2657); CHECK(d.result == 130); CHECK(d.miscArg == 165); CHECK(d.miscArg2 == 14);
        END(q, SMSG_CAST_FAILED);

        auto r = MAKE(SMSG_CAST_FAILED);   // a result with no trailer
        r.writeUInt8(1); r.writeUInt32(133); r.writeUInt8(12);
        CHECK(CastFailedParser::parse(r, d));
        CHECK(d.spellId == 133); CHECK(d.result == 12); CHECK(d.miscArg == 0);
        END(r, SMSG_CAST_FAILED);
    }
    {   // SMSG_AURA_UPDATE - AuraApplication::ClientUpdate: packed target, then AuraApplication::BuildUpdatePacket:
        // uint8 slot, uint32 spellId, uint8 flags, uint8 casterLevel, uint8 stacks/charges,
        // [!AFLAG_CASTER(0x08)] packed caster, [AFLAG_DURATION(0x20)] uint32 maxDuration, uint32 duration
        auto p = MAKE(SMSG_AURA_UPDATE);
        p.writePackedGuid(G1); p.writeUInt8(5); p.writeUInt32(48441); p.writeUInt8(0x10 | 0x20 | 0x01);
        p.writeUInt8(80); p.writeUInt8(1); p.writePackedGuid(G3); p.writeUInt32(15000); p.writeUInt32(12000);
        AuraUpdateData d;
        CHECK(AuraUpdateParser::parse(p, d, false));
        CHECK(d.guid == G1); CHECK(d.updates.size() == 1);
        if (d.updates.size() == 1) {
            const auto& [slot, a] = d.updates[0];
            CHECK(slot == 5); CHECK(a.spellId == 48441); CHECK(a.flags == 0x31); CHECK(a.level == 80);
            CHECK(a.charges == 1); CHECK(a.casterGuid == G3); CHECK(a.maxDurationMs == 15000);
            CHECK(a.durationMs == 12000);
        }
        END(p, SMSG_AURA_UPDATE);

        auto q = MAKE(SMSG_AURA_UPDATE);   // BuildUpdatePacket(remove): slot, uint32 0 and nothing else
        q.writePackedGuid(G2); q.writeUInt8(7); q.writeUInt32(0);
        CHECK(AuraUpdateParser::parse(q, d, false));
        CHECK(d.guid == G2); CHECK(!d.updates.empty() && d.updates.back().first == 7);
        CHECK(!d.updates.empty() && d.updates.back().second.spellId == 0);
        END(q, SMSG_AURA_UPDATE);
    }
    {   // SMSG_AURA_UPDATE_ALL - Player::SendAurasForTarget: packed target, then BuildUpdatePacket(false) per
        // visible aura; a self-cast (AFLAG_CASTER) aura carries no caster guid, one without a duration no times
        auto p = MAKE(SMSG_AURA_UPDATE_ALL);
        p.writePackedGuid(G1);
        p.writeUInt8(0); p.writeUInt32(25898); p.writeUInt8(0x08 | 0x10 | 0x07); p.writeUInt8(80); p.writeUInt8(0);
        p.writeUInt8(1); p.writeUInt32(57724); p.writeUInt8(0x80 | 0x20 | 0x01); p.writeUInt8(80); p.writeUInt8(0);
        p.writePackedGuid(G2); p.writeUInt32(600000); p.writeUInt32(599000);
        AuraUpdateData d;
        CHECK(AuraUpdateParser::parse(p, d, true));
        CHECK(d.guid == G1); CHECK(d.updates.size() == 2);
        if (d.updates.size() == 2) {
            CHECK(d.updates[0].first == 0); CHECK(d.updates[0].second.spellId == 25898);
            CHECK(d.updates[0].second.casterGuid == 0); CHECK(d.updates[0].second.flags == 0x1F);
            CHECK(d.updates[1].first == 1); CHECK(d.updates[1].second.spellId == 57724);
            CHECK(d.updates[1].second.casterGuid == G2); CHECK(d.updates[1].second.maxDurationMs == 600000);
            CHECK(d.updates[1].second.durationMs == 599000);
        }
        END(p, SMSG_AURA_UPDATE_ALL);
    }
    {   // SMSG_INITIAL_SPELLS - Player::SendInitialSpells: uint8 0, uint16 count, count x {uint32 spell, uint16 0},
        // uint16 cooldowns, cooldowns x {uint32 spell, uint16 itemid, uint16 category, uint32 cooldown,
        // uint32 category cooldown}
        auto p = MAKE(SMSG_INITIAL_SPELLS);
        p.writeUInt8(0); p.writeUInt16(3);
        p.writeUInt32(78); p.writeUInt16(0); p.writeUInt32(2457); p.writeUInt16(0); p.writeUInt32(58984); p.writeUInt16(0);
        p.writeUInt16(2);
        p.writeUInt32(20594); p.writeUInt16(0); p.writeUInt16(0); p.writeUInt32(90000); p.writeUInt32(0);
        p.writeUInt32(2894); p.writeUInt16(5512); p.writeUInt16(1153); p.writeUInt32(0); p.writeUInt32(120000);
        InitialSpellsData d;
        CHECK(InitialSpellsParser::parse(p, d, false));
        CHECK(d.talentSpec == 0); CHECK(d.spellIds.size() == 3);
        if (d.spellIds.size() == 3) { CHECK(d.spellIds[0] == 78); CHECK(d.spellIds[1] == 2457); CHECK(d.spellIds[2] == 58984); }
        CHECK(d.cooldowns.size() == 2);
        if (d.cooldowns.size() == 2) {
            CHECK(d.cooldowns[0].spellId == 20594); CHECK(d.cooldowns[0].cooldownMs == 90000);
            CHECK(d.cooldowns[0].categoryCooldownMs == 0);
            CHECK(d.cooldowns[1].spellId == 2894); CHECK(d.cooldowns[1].itemId == 5512);
            CHECK(d.cooldowns[1].categoryId == 1153); CHECK(d.cooldowns[1].categoryCooldownMs == 120000);
        }
        END(p, SMSG_INITIAL_SPELLS);
    }
}

static void groupsLfg() {
    {   // SMSG_PARTY_COMMAND_RESULT - WorldSession::SendPartyResult: uint32 operation, member, uint32 result,
        // uint32 val (LFD boot cooldown)
        auto p = MAKE(SMSG_PARTY_COMMAND_RESULT);
        p.writeUInt32(0); p.writeString("Thrall"); p.writeUInt32(4); p.writeUInt32(0);
        PartyCommandResultData d;
        CHECK(PartyCommandResultParser::parse(p, d));
        CHECK(d.command == PartyCommand::INVITE); CHECK(d.name == "Thrall");
        CHECK(d.result == PartyResult::GROUP_FULL); CHECK(d.value == 0);
        END(p, SMSG_PARTY_COMMAND_RESULT);

        auto q = MAKE(SMSG_PARTY_COMMAND_RESULT);
        q.writeUInt32(4); q.writeString(""); q.writeUInt32(30); q.writeUInt32(118);
        CHECK(PartyCommandResultParser::parse(q, d));
        CHECK(static_cast<uint32_t>(d.command) == 4); CHECK(d.name.empty());
        CHECK(static_cast<uint32_t>(d.result) == 30); CHECK(d.value == 118);
        END(q, SMSG_PARTY_COMMAND_RESULT);
    }
    {   // SMSG_GROUP_DECLINE - WorldSession::HandleGroupDeclineOpcode: the decliner's name
        auto p = MAKE(SMSG_GROUP_DECLINE);
        p.writeString("Sylvanas");
        GroupDeclineData d;
        CHECK(GroupDeclineResponseParser::parse(p, d));
        CHECK(d.playerName == "Sylvanas");
        END(p, SMSG_GROUP_DECLINE);
    }
    {   // SMSG_GROUP_LIST - Group::SendUpdateToPlayer: uint8 groupType, uint8 subgroup, uint8 flags, uint8 roles,
        // [isLFGGroup: uint8 state, uint32 dungeon], uint64 group guid, uint32 counter, uint32 members-1,
        // per other member {name, uint64 guid, uint8 online, uint8 group, uint8 flags, uint8 roles},
        // uint64 leader, [members > 1: uint8 lootMethod, uint64 looter, uint8 threshold, uint8 dungeon difficulty,
        // uint8 raid difficulty, uint8 dynamic heroic]
        auto p = MAKE(SMSG_GROUP_LIST);
        p.writeUInt8(0x08 | 0x04); p.writeUInt8(0); p.writeUInt8(0); p.writeUInt8(2);
        p.writeUInt8(0); p.writeUInt32(261);
        p.writeUInt64(0x1F50000000000011ull); p.writeUInt32(5); p.writeUInt32(2);
        p.writeString("Tank"); p.writeUInt64(G3); p.writeUInt8(1); p.writeUInt8(0); p.writeUInt8(0); p.writeUInt8(2);
        p.writeString("Heal"); p.writeUInt64(0x0600000000000099ull); p.writeUInt8(0); p.writeUInt8(0); p.writeUInt8(1);
        p.writeUInt8(4);
        p.writeUInt64(G3); p.writeUInt8(3); p.writeUInt64(0); p.writeUInt8(2); p.writeUInt8(1); p.writeUInt8(0);
        p.writeUInt8(0);
        GroupListData d;
        CHECK(GroupListParser::parse(p, d, true, false));
        CHECK(d.groupType == 0x0C); CHECK(d.roles == 2); CHECK(d.memberCount == 2); CHECK(d.members.size() == 2);
        if (d.members.size() == 2) {
            CHECK(d.members[0].name == "Tank"); CHECK(d.members[0].guid == G3); CHECK(d.members[0].isOnline == 1);
            CHECK(d.members[0].roles == 2);
            CHECK(d.members[1].name == "Heal"); CHECK(d.members[1].isOnline == 0); CHECK(d.members[1].flags == 1);
            CHECK(d.members[1].roles == 4);
        }
        CHECK(d.leaderGuid == G3); CHECK(d.lootMethod == 3); CHECK(d.looterGuid == 0); CHECK(d.lootThreshold == 2);
        CHECK(d.difficultyId == 1); CHECK(d.raidDifficultyId == 0);
        END(p, SMSG_GROUP_LIST);

        auto q = MAKE(SMSG_GROUP_LIST);   // the last member's view of a disbanding party: no loot block
        q.writeUInt8(0); q.writeUInt8(0); q.writeUInt8(0); q.writeUInt8(0);
        q.writeUInt64(0x1F50000000000012ull); q.writeUInt32(9); q.writeUInt32(0); q.writeUInt64(G1);
        CHECK(GroupListParser::parse(q, d, true, false));
        CHECK(d.memberCount == 0); CHECK(d.leaderGuid == G1);
        END(q, SMSG_GROUP_LIST);
    }
}

// ---- 4.1888 guild (GuildPackets.cpp) ----
static void guild() {
    {   // SMSG_GUILD_QUERY_RESPONSE - QueryGuildInfoResponse::Write: uint32 id, name, 10 rank names, 5 x uint32
        // emblem, uint32 rankCount
        auto p = MAKE(SMSG_GUILD_QUERY_RESPONSE);
        p.writeUInt32(42); p.writeString("Knights");
        const char* ranks[10] = {"GM", "Officer", "Veteran", "Member", "Initiate", "", "", "", "", ""};
        for (const char* r : ranks) p.writeString(r);
        p.writeUInt32(3); p.writeUInt32(7); p.writeUInt32(1); p.writeUInt32(9); p.writeUInt32(14); p.writeUInt32(5);
        GuildQueryResponseData d;
        CHECK(GuildQueryResponseParser::parse(p, d));
        CHECK(d.guildId == 42); CHECK(d.guildName == "Knights"); CHECK(d.rankNames[0] == "GM");
        CHECK(d.rankNames[4] == "Initiate"); CHECK(d.rankNames[9].empty());
        CHECK(d.emblemStyle == 3); CHECK(d.emblemColor == 7); CHECK(d.borderStyle == 1); CHECK(d.borderColor == 9);
        CHECK(d.backgroundColor == 14); CHECK(d.rankCount == 5);
        END(p, SMSG_GUILD_QUERY_RESPONSE);
    }
    {   // SMSG_GUILD_INFO - GuildInfoResponse::Write: name, packed create date, int32 members, int32 accounts
        auto p = MAKE(SMSG_GUILD_INFO);
        p.writeString("Knights"); p.writeUInt32(packed(8, 11, 13, 0, 0)); p.writeUInt32(57); p.writeUInt32(31);
        GuildInfoData d;
        CHECK(GuildInfoParser::parse(p, d));
        CHECK(d.guildName == "Knights"); CHECK(d.numMembers == 57); CHECK(d.numAccounts == 31);
        END(p, SMSG_GUILD_INFO);
    }
    {   // SMSG_GUILD_ROSTER - GuildRoster::Write: uint32 members, motd, info, uint32 ranks, ranks x GuildRankData
        // {uint32 flags, uint32 goldLimit, 6 x {uint32 tabFlags, uint32 tabItems}}, members x GuildRosterMemberData
        // {uint64 guid, uint8 status, name, int32 rank, uint8 level, uint8 class, uint8 gender, int32 area,
        // [float lastSave when offline], note, officerNote}
        auto p = MAKE(SMSG_GUILD_ROSTER);
        p.writeUInt32(2); p.writeString("Raid at 8"); p.writeString("Be nice"); p.writeUInt32(2);
        p.writeUInt32(0xF1FFF); p.writeUInt32(0xFFFFFFFF);
        for (int t = 0; t < 6; ++t) { p.writeUInt32(3); p.writeUInt32(100 + t); }
        p.writeUInt32(0x43); p.writeUInt32(5000);
        for (int t = 0; t < 6; ++t) { p.writeUInt32(t == 0 ? 1 : 0); p.writeUInt32(t == 0 ? 2 : 0); }
        p.writeUInt64(G1); p.writeUInt8(1); p.writeString("Arthas"); p.writeUInt32(0); p.writeUInt8(80);
        p.writeUInt8(6); p.writeUInt8(0); p.writeUInt32(4395); p.writeString("tank"); p.writeString("");
        p.writeUInt64(G3); p.writeUInt8(0); p.writeString("Jaina"); p.writeUInt32(1); p.writeUInt8(79);
        p.writeUInt8(8); p.writeUInt8(1); p.writeUInt32(1519); p.writeFloat(2.5f); p.writeString("");
        p.writeString("alt of X");
        GuildRosterData d;
        CHECK(GuildRosterParser::parse(p, d));
        CHECK(d.motd == "Raid at 8"); CHECK(d.guildInfo == "Be nice"); CHECK(d.ranks.size() == 2);
        if (d.ranks.size() == 2) {
            CHECK(d.ranks[0].rights == 0xF1FFF); CHECK(d.ranks[0].goldLimit == 0xFFFFFFFFu);
            CHECK(d.ranks[0].bankTabRights[5] == 3); CHECK(d.ranks[0].bankTabSlotsPerDay[5] == 105);
            CHECK(d.ranks[1].rights == 0x43); CHECK(d.ranks[1].goldLimit == 5000);
            CHECK(d.ranks[1].bankTabRights[0] == 1); CHECK(d.ranks[1].bankTabSlotsPerDay[0] == 2);
        }
        CHECK(d.members.size() == 2);
        if (d.members.size() == 2) {
            CHECK(d.members[0].guid == G1); CHECK(d.members[0].online); CHECK(d.members[0].name == "Arthas");
            CHECK(d.members[0].rankIndex == 0); CHECK(d.members[0].level == 80); CHECK(d.members[0].classId == 6);
            CHECK(d.members[0].gender == 0); CHECK(d.members[0].zoneId == 4395); CHECK(d.members[0].publicNote == "tank");
            CHECK(d.members[1].guid == G3); CHECK(!d.members[1].online); CHECK(d.members[1].rankIndex == 1);
            CHECK(d.members[1].gender == 1); CHECK(d.members[1].lastOnline == 2.5f);
            CHECK(d.members[1].officerNote == "alt of X");
        }
        END(p, SMSG_GUILD_ROSTER);
    }
    {   // SMSG_GUILD_EVENT - GuildEvent::Write: uint8 type, uint8 n, n strings, uint64 guid only for GE_JOINED 3,
        // GE_LEFT 4, GE_SIGNED_ON 12, GE_SIGNED_OFF 13 (Guild.h)
        auto p = MAKE(SMSG_GUILD_EVENT);
        p.writeUInt8(12); p.writeUInt8(1); p.writeString("Arthas"); p.writeUInt64(G1);
        GuildEventData d;
        CHECK(GuildEventParser::parse(p, d));
        CHECK(d.eventType == 12); CHECK(d.numStrings == 1); CHECK(d.strings[0] == "Arthas"); CHECK(d.guid == G1);
        END(p, SMSG_GUILD_EVENT);

        auto q = MAKE(SMSG_GUILD_EVENT);   // GE_PROMOTION 0: three strings, no guid
        q.writeUInt8(0); q.writeUInt8(3); q.writeString("Arthas"); q.writeString("Jaina"); q.writeString("Officer");
        CHECK(GuildEventParser::parse(q, d));
        CHECK(d.eventType == 0); CHECK(d.numStrings == 3); CHECK(d.strings[2] == "Officer"); CHECK(d.guid == 0);
        END(q, SMSG_GUILD_EVENT);
    }
    {   // SMSG_GUILD_INVITE - GuildInvite::Write: inviter, guild
        auto p = MAKE(SMSG_GUILD_INVITE);
        p.writeString("Arthas"); p.writeString("Knights");
        GuildInviteResponseData d;
        CHECK(GuildInviteResponseParser::parse(p, d));
        CHECK(d.inviterName == "Arthas"); CHECK(d.guildName == "Knights");
        END(p, SMSG_GUILD_INVITE);
    }
    {   // SMSG_GUILD_COMMAND_RESULT - GuildCommandResult::Write: int32 command, name, int32 result
        auto p = MAKE(SMSG_GUILD_COMMAND_RESULT);
        p.writeUInt32(1); p.writeString("Jaina"); p.writeUInt32(4);
        GuildCommandResultData d;
        CHECK(GuildCommandResultParser::parse(p, d));
        CHECK(d.command == 1); CHECK(d.name == "Jaina"); CHECK(d.errorCode == 4);
        END(p, SMSG_GUILD_COMMAND_RESULT);
    }
    {   // SMSG_GUILD_BANK_LIST - GuildBankQueryResults::Write: uint64 money, uint8 tab, int32 withdrawals,
        // uint8 fullUpdate, [tab 0 and full: uint8 n, n x {name, icon}], uint8 items, items x {uint8 slot,
        // uint32 item, [item: int32 flags, int32 randomProp, [prop: int32 seed], int32 count, int32 enchant,
        // uint8 charges, uint8 sockets, sockets x {uint8 index, int32 enchant}]}
        auto p = MAKE(SMSG_GUILD_BANK_LIST);
        p.writeUInt64(123456789); p.writeUInt8(0); p.writeUInt32(static_cast<uint32_t>(-1)); p.writeUInt8(1);
        p.writeUInt8(2); p.writeString("Mats"); p.writeString("INV_Misc_Bag_10"); p.writeString("Gear"); p.writeString("");
        p.writeUInt8(3);
        p.writeUInt8(0); p.writeUInt32(36912); p.writeUInt32(0); p.writeUInt32(0); p.writeUInt32(20); p.writeUInt32(0);
        p.writeUInt8(0); p.writeUInt8(0);
        p.writeUInt8(5); p.writeUInt32(40000); p.writeUInt32(1); p.writeUInt32(static_cast<uint32_t>(-37));
        p.writeUInt32(99); p.writeUInt32(1); p.writeUInt32(3820); p.writeUInt8(0); p.writeUInt8(1);
        p.writeUInt8(0); p.writeUInt32(3520);
        p.writeUInt8(7); p.writeUInt32(0);
        GuildBankData d;
        CHECK(GuildBankListParser::parse(p, d, true));
        CHECK(d.money == 123456789); CHECK(d.tabId == 0); CHECK(d.withdrawAmount == -1); CHECK(d.tabsIncluded);
        CHECK(d.tabs.size() == 2);
        if (d.tabs.size() == 2) { CHECK(d.tabs[0].tabName == "Mats"); CHECK(d.tabs[0].tabIcon == "INV_Misc_Bag_10"); }
        CHECK(d.tabItems.size() == 3);
        if (d.tabItems.size() == 3) {
            CHECK(d.tabItems[0].itemEntry == 36912); CHECK(d.tabItems[0].stackCount == 20);
            CHECK(d.tabItems[1].slotId == 5); CHECK(d.tabItems[1].randomPropertyId == static_cast<uint32_t>(-37));
            CHECK(d.tabItems[1].stackCount == 1); CHECK(d.tabItems[1].enchantId == 3820);
            CHECK(d.tabItems[2].slotId == 7); CHECK(d.tabItems[2].itemEntry == 0);
        }
        END(p, SMSG_GUILD_BANK_LIST);

        auto q = MAKE(SMSG_GUILD_BANK_LIST);   // a full update of tab 2 carries no tab list
        q.writeUInt64(5); q.writeUInt8(2); q.writeUInt32(4); q.writeUInt8(1); q.writeUInt8(0);
        CHECK(GuildBankListParser::parse(q, d, true));
        CHECK(d.tabId == 2); CHECK(d.withdrawAmount == 4); CHECK(!d.tabsIncluded); CHECK(d.tabItems.empty());
        END(q, SMSG_GUILD_BANK_LIST);
    }
    {   // MSG_GUILD_BANK_LOG_QUERY - GuildBankLogQueryResults::Write: uint8 tab, uint8 n, n x {int8 type, uint64
        // player, deposit 1/withdraw 2: uint32 item, uint32 count; move 3/move2 7: item, count, uint8 otherTab;
        // otherwise uint32 money; uint32 timeOffset}
        auto p = MAKE(MSG_GUILD_BANK_LOG_QUERY);
        p.writeUInt8(1); p.writeUInt8(3);
        p.writeUInt8(1); p.writeUInt64(G1); p.writeUInt32(36912); p.writeUInt32(20); p.writeUInt32(60);
        p.writeUInt8(7); p.writeUInt64(G3); p.writeUInt32(40000); p.writeUInt32(1); p.writeUInt8(3); p.writeUInt32(120);
        p.writeUInt8(4); p.writeUInt64(G1); p.writeUInt32(250000); p.writeUInt32(3600);
        uint8_t tab = 0;
        std::vector<GuildBankLogEntry> log;
        CHECK(parseGuildBankLog(p, tab, log));
        CHECK(tab == 1); CHECK(log.size() == 3);
        if (log.size() == 3) {
            CHECK(log[0].type == 1); CHECK(log[0].playerGuid == G1); CHECK(log[0].itemId == 36912);
            CHECK(log[0].count == 20); CHECK(log[0].secondsAgo == 60);
            CHECK(log[1].type == 7); CHECK(log[1].otherTab == 3); CHECK(log[1].secondsAgo == 120);
            CHECK(log[2].type == 4); CHECK(log[2].itemId == 0); CHECK(log[2].count == 250000);
            CHECK(log[2].secondsAgo == 3600);
        }
        END(p, MSG_GUILD_BANK_LOG_QUERY);
    }
    {   // MSG_GUILD_EVENT_LOG_QUERY - GuildEventLogQueryResults::Write: uint8 n, n x {uint8 type, uint64 player,
        // [uint64 other unless JOIN 2 / LEAVE 6], [uint8 rank for PROMOTE 3 / DEMOTE 4], uint32 date}
        auto p = MAKE(MSG_GUILD_EVENT_LOG_QUERY);
        p.writeUInt8(3);
        p.writeUInt8(2); p.writeUInt64(G3); p.writeUInt32(10);
        p.writeUInt8(3); p.writeUInt64(G1); p.writeUInt64(G3); p.writeUInt8(2); p.writeUInt32(20);
        p.writeUInt8(1); p.writeUInt64(G1); p.writeUInt64(G2); p.writeUInt32(30);
        std::vector<GuildEventLogEntry> log;
        CHECK(parseGuildEventLog(p, log));
        CHECK(log.size() == 3);
        if (log.size() == 3) {
            CHECK(log[0].type == 2); CHECK(log[0].playerGuid == G3); CHECK(log[0].otherGuid == 0);
            CHECK(log[0].secondsAgo == 10);
            CHECK(log[1].type == 3); CHECK(log[1].otherGuid == G3); CHECK(log[1].newRank == 2);
            CHECK(log[1].secondsAgo == 20);
            CHECK(log[2].type == 1); CHECK(log[2].otherGuid == G2); CHECK(log[2].secondsAgo == 30);
        }
        END(p, MSG_GUILD_EVENT_LOG_QUERY);
    }
}

// ---- 4.1888 dungeon finder (LFGHandler.cpp) ----
static void dungeonFinder() {
    {   // SMSG_LFG_UPDATE_PLAYER - WorldSession::SendLfgUpdatePlayer: uint8 type, uint8 extra, [uint8 queued,
        // uint8 0, uint8 0, uint8 n, n x uint32 entry, comment]
        auto p = MAKE(SMSG_LFG_UPDATE_PLAYER);
        p.writeUInt8(13); p.writeUInt8(1); p.writeUInt8(1); p.writeUInt8(0); p.writeUInt8(0);
        p.writeUInt8(2); p.writeUInt32(261 | (6u << 24)); p.writeUInt32(262); p.writeString("need heals");
        LfgUpdateData d;
        CHECK(parseLfgUpdate(p, false, d));
        CHECK(d.updateType == 13); CHECK(d.extraInfo); CHECK(d.queued); CHECK(!d.joined);
        CHECK(d.dungeonEntries.size() == 2);
        if (d.dungeonEntries.size() == 2) CHECK(d.dungeonEntries[0] == (261 | (6u << 24)));
        CHECK(d.comment == "need heals");
        END(p, SMSG_LFG_UPDATE_PLAYER);

        auto q = MAKE(SMSG_LFG_UPDATE_PLAYER);   // no dungeons: no body
        q.writeUInt8(8); q.writeUInt8(0);
        CHECK(parseLfgUpdate(q, false, d));
        CHECK(d.updateType == 8); CHECK(!d.extraInfo); CHECK(d.dungeonEntries.empty());
        END(q, SMSG_LFG_UPDATE_PLAYER);
    }
    {   // SMSG_LFG_UPDATE_PARTY - WorldSession::SendLfgUpdateParty: uint8 type, uint8 extra, [uint8 join,
        // uint8 queued, uint8 0, uint8 0, 3 x uint8 0, uint8 n, n x uint32 entry, comment]
        auto p = MAKE(SMSG_LFG_UPDATE_PARTY);
        p.writeUInt8(13); p.writeUInt8(1); p.writeUInt8(1); p.writeUInt8(1); p.writeUInt8(0); p.writeUInt8(0);
        for (int i = 0; i < 3; ++i) p.writeUInt8(0);
        p.writeUInt8(1); p.writeUInt32(258); p.writeString("");
        LfgUpdateData d;
        CHECK(parseLfgUpdate(p, true, d));
        CHECK(d.updateType == 13); CHECK(d.joined); CHECK(d.queued); CHECK(d.dungeonEntries.size() == 1);
        CHECK(d.comment.empty());
        END(p, SMSG_LFG_UPDATE_PARTY);
    }
    {   // SMSG_LFG_ROLE_CHECK_UPDATE - WorldSession::SendLfgRoleCheckUpdate: uint32 state, uint8 initiating,
        // uint8 n, n x uint32 entry, uint8 members, members x {uint64 guid, uint8 ready, uint32 roles, uint8 level},
        // leader first
        auto p = MAKE(SMSG_LFG_ROLE_CHECK_UPDATE);
        p.writeUInt32(2); p.writeUInt8(1); p.writeUInt8(1); p.writeUInt32(261 | (6u << 24));
        p.writeUInt8(2);
        p.writeUInt64(G1); p.writeUInt8(1); p.writeUInt32(0x03); p.writeUInt8(80);
        p.writeUInt64(G3); p.writeUInt8(0); p.writeUInt32(0); p.writeUInt8(78);
        LfgRoleCheckData d;
        CHECK(parseLfgRoleCheckUpdate(p, d));
        CHECK(d.state == 2); CHECK(d.initiating); CHECK(d.dungeonEntries.size() == 1); CHECK(d.memberCount == 2);
        CHECK(d.members.size() == 2);
        if (d.members.size() == 2) {
            CHECK(d.members[0].guid == G1); CHECK(d.members[0].ready); CHECK(d.members[0].roles == 3);
            CHECK(d.members[0].level == 80);
            CHECK(d.members[1].guid == G3); CHECK(!d.members[1].ready); CHECK(d.members[1].level == 78);
        }
        END(p, SMSG_LFG_ROLE_CHECK_UPDATE);
    }
    {   // SMSG_LFG_JOIN_RESULT - WorldSession::SendLfgJoinResult: uint32 result, uint32 state, then
        // BuildPartyLockDungeonBlock only when locks: uint8 n, n x {uint64 guid, uint32 m, m x {entry, status}}
        auto p = MAKE(SMSG_LFG_JOIN_RESULT);
        p.writeUInt32(0); p.writeUInt32(0);
        LfgJoinResultData d;
        CHECK(parseLfgJoinResult(p, d));
        CHECK(d.result == 0); CHECK(d.partyLocks.empty());
        END(p, SMSG_LFG_JOIN_RESULT);

        auto q = MAKE(SMSG_LFG_JOIN_RESULT);
        q.writeUInt32(6); q.writeUInt32(0); q.writeUInt8(1);
        q.writeUInt64(G3); q.writeUInt32(2); q.writeUInt32(261 | (1u << 24)); q.writeUInt32(2);
        q.writeUInt32(262 | (1u << 24)); q.writeUInt32(4);
        CHECK(parseLfgJoinResult(q, d));
        CHECK(d.result == 6); CHECK(d.partyLocks.size() == 1);
        if (d.partyLocks.size() == 1) {
            CHECK(d.partyLocks[0].guid == G3); CHECK(d.partyLocks[0].locks.size() == 2);
            CHECK(d.partyLocks[0].locks.count(261) && d.partyLocks[0].locks.at(261) == 2);
            CHECK(d.partyLocks[0].locks.count(262) && d.partyLocks[0].locks.at(262) == 4);
        }
        END(q, SMSG_LFG_JOIN_RESULT);
    }
    {   // SMSG_LFG_QUEUE_STATUS - WorldSession::SendLfgQueueStatus: uint32 dungeon, 5 x int32 waits, 3 x uint8
        // needed, uint32 queued
        auto p = MAKE(SMSG_LFG_QUEUE_STATUS);
        p.writeUInt32(261); p.writeUInt32(300); p.writeUInt32(static_cast<uint32_t>(-1)); p.writeUInt32(10);
        p.writeUInt32(20); p.writeUInt32(30); p.writeUInt8(1); p.writeUInt8(0); p.writeUInt8(2); p.writeUInt32(95);
        LfgQueueStatusData d;
        CHECK(parseLfgQueueStatus(p, d));
        CHECK(d.dungeonEntry == 261); CHECK(d.avgWait == 300); CHECK(d.myWait == -1); CHECK(d.waitTank == 10);
        CHECK(d.waitHealer == 20); CHECK(d.waitDps == 30); CHECK(d.needTank == 1); CHECK(d.needHealer == 0);
        CHECK(d.needDps == 2); CHECK(d.queuedSeconds == 95);
        END(p, SMSG_LFG_QUEUE_STATUS);
    }
    {   // SMSG_LFG_PROPOSAL_UPDATE - WorldSession::SendLfgUpdateProposal: uint32 dungeon, uint8 state, uint32 id,
        // uint32 encounters, uint8 silent, uint8 n, n x {uint32 role, uint8 self, uint8 inDungeon, uint8 sameGroup,
        // uint8 answered, uint8 accepted}
        auto p = MAKE(SMSG_LFG_PROPOSAL_UPDATE);
        p.writeUInt32(261 | (1u << 24)); p.writeUInt8(0); p.writeUInt32(77); p.writeUInt32(0x5); p.writeUInt8(0);
        p.writeUInt8(2);
        p.writeUInt32(0x02); p.writeUInt8(1); p.writeUInt8(0); p.writeUInt8(0); p.writeUInt8(1); p.writeUInt8(1);
        p.writeUInt32(0x08); p.writeUInt8(0); p.writeUInt8(0); p.writeUInt8(0); p.writeUInt8(0); p.writeUInt8(0);
        LfgProposalData d;
        CHECK(parseLfgProposalUpdate(p, d));
        CHECK(d.dungeonEntry == (261 | (1u << 24))); CHECK(d.state == 0); CHECK(d.proposalId == 77);
        CHECK(d.encounters == 5); CHECK(!d.silent); CHECK(d.members.size() == 2);
        if (d.members.size() == 2) {
            CHECK(d.members[0].role == 2); CHECK(d.members[0].isSelf); CHECK(d.members[0].accepted);
            CHECK(d.members[1].role == 8); CHECK(!d.members[1].answered);
        }
        END(p, SMSG_LFG_PROPOSAL_UPDATE);
    }
    {   // SMSG_LFG_PLAYER_REWARD - WorldSession::SendLfgPlayerReward: uint32 rdungeon, uint32 sdungeon, uint8 done,
        // uint32 1, uint32 money, uint32 xp, uint32 0, uint32 0, uint8 n, n x {item, display, count}
        auto p = MAKE(SMSG_LFG_PLAYER_REWARD);
        p.writeUInt32(261 | (6u << 24)); p.writeUInt32(209 | (1u << 24)); p.writeUInt8(1); p.writeUInt32(1);
        p.writeUInt32(53000); p.writeUInt32(24000); p.writeUInt32(0); p.writeUInt32(0); p.writeUInt8(1);
        p.writeUInt32(49426); p.writeUInt32(64062); p.writeUInt32(2);
        LfgCompletionReward d;
        CHECK(parseLfgPlayerReward(p, d));
        CHECK(d.randomDungeonId == (261 | (6u << 24))); CHECK(d.dungeonId == (209 | (1u << 24))); CHECK(d.done);
        CHECK(d.money == 53000); CHECK(d.xp == 24000); CHECK(d.items.size() == 1); CHECK(d.valid);
        if (d.items.size() == 1) {
            CHECK(d.items[0].itemId == 49426); CHECK(d.items[0].displayId == 64062); CHECK(d.items[0].count == 2);
        }
        END(p, SMSG_LFG_PLAYER_REWARD);
    }
    {   // SMSG_LFG_BOOT_PROPOSAL_UPDATE - WorldSession::SendLfgBootProposalUpdate: uint8 inProgress, uint8 didVote,
        // uint8 agree, uint64 victim, uint32 votes, uint32 agrees, uint32 left, uint32 needed, reason
        auto p = MAKE(SMSG_LFG_BOOT_PROPOSAL_UPDATE);
        p.writeUInt8(1); p.writeUInt8(1); p.writeUInt8(0); p.writeUInt64(G3); p.writeUInt32(3); p.writeUInt32(2);
        p.writeUInt32(45); p.writeUInt32(3); p.writeString("afk");
        LfgBootData d;
        CHECK(parseLfgBootProposalUpdate(p, d));
        CHECK(d.inProgress); CHECK(d.didVote); CHECK(!d.myVote); CHECK(d.victim == G3); CHECK(d.totalVotes == 3);
        CHECK(d.agreeVotes == 2); CHECK(d.timeLeft == 45); CHECK(d.votesNeeded == 3); CHECK(d.reason == "afk");
        END(p, SMSG_LFG_BOOT_PROPOSAL_UPDATE);
    }
}

// ---- 4.1888 spell casts and the login session ----
static void spellsAndSession() {
    {   // SMSG_SPELL_START - Spell::SendSpellStart: packed item-or-caster, packed caster, uint8 castCount,
        // uint32 spell, uint32 castFlags, int32 timer, SpellCastTargets::Write, [POWER_LEFT_SELF 0x800: uint32],
        // [PROJECTILE 0x20: WriteAmmoToPacket uint32 display, uint32 invType], [UNKNOWN_23 0x400000: 2 x uint32]
        auto p = MAKE(SMSG_SPELL_START);
        p.writePackedGuid(G1); p.writePackedGuid(G1); p.writeUInt8(3); p.writeUInt32(75); p.writeUInt32(0x2 | 0x20 | 0x800);
        p.writeUInt32(500);
        p.writeUInt32(0x2); p.writePackedGuid(G2);
        p.writeUInt32(4100);
        p.writeUInt32(5996); p.writeUInt32(24);
        SpellStartData d;
        CHECK(SpellStartParser::parse(p, d));
        CHECK(d.casterGuid == G1); CHECK(d.castCount == 3); CHECK(d.spellId == 75); CHECK(d.castTime == 500);
        CHECK(d.targetGuid == G2); CHECK(d.powerLeft == 4100); CHECK(d.ammoDisplayId == 5996);
        CHECK(d.ammoInventoryType == 24);
        END(p, SMSG_SPELL_START);
    }
    {   // SMSG_SPELL_GO - Spell::SendSpellGo: packed item-or-caster, packed caster, uint8 castCount, uint32 spell,
        // uint32 castFlags, uint32 timestamp, WriteSpellGoTargets {uint8 hits, hits x uint64, uint8 misses,
        // misses x {uint64, uint8 cond, [REFLECT 11: uint8]}}, SpellCastTargets::Write, [POWER_LEFT_SELF: uint32],
        // [RUNE_LIST 0x200000: uint8 before, uint8 after, uint8 per rune spent], [ADJUST_MISSILE 0x20000: float
        // elevation, uint32 delay], [PROJECTILE: 2 x uint32], [VISUAL_CHAIN 0x80000: 2 x uint32],
        // [target DEST_LOCATION 0x40: uint8 0]
        auto p = MAKE(SMSG_SPELL_GO);
        p.writePackedGuid(G1); p.writePackedGuid(G1); p.writeUInt8(0); p.writeUInt32(49020);
        p.writeUInt32(0x100 | 0x800 | 0x200000 | 0x40000); p.writeUInt32(123456);
        p.writeUInt8(1); p.writeUInt64(G2);
        p.writeUInt8(1); p.writeUInt64(G3); p.writeUInt8(11); p.writeUInt8(2);
        p.writeUInt32(0x2); p.writePackedGuid(G2);
        p.writeUInt32(65);
        p.writeUInt8(0x3F); p.writeUInt8(0x3F & ~0x05); p.writeUInt8(10); p.writeUInt8(20);
        SpellGoData d;
        CHECK(SpellGoParser::parse(p, d));
        CHECK(d.spellId == 49020); CHECK(d.hitTargets.size() == 1); CHECK(d.missTargets.size() == 1);
        if (d.missTargets.size() == 1) CHECK(d.missTargets[0].missType == 11);
        CHECK(d.targetGuid == G2); CHECK(d.powerLeft == 65); CHECK(d.runesBefore == 0x3F);
        CHECK(d.runesAfter == (0x3F & ~0x05)); CHECK(d.runeCooldowns.size() == 2);
        if (d.runeCooldowns.size() == 2) { CHECK(d.runeCooldowns[0] == 10); CHECK(d.runeCooldowns[1] == 20); }
        END(p, SMSG_SPELL_GO);

        auto q = MAKE(SMSG_SPELL_GO);   // a ranged ground shot: trajectory, ammo, visual chain, dest location byte
        q.writePackedGuid(G1); q.writePackedGuid(G1); q.writeUInt8(1); q.writeUInt32(1510);
        q.writeUInt32(0x100 | 0x20 | 0x20000 | 0x80000); q.writeUInt32(7);
        q.writeUInt8(0); q.writeUInt8(0);
        q.writeUInt32(0x40); q.writePackedGuid(0); q.writeFloat(1.0f); q.writeFloat(2.0f); q.writeFloat(3.0f);
        q.writeFloat(0.25f); q.writeUInt32(800);
        q.writeUInt32(5996); q.writeUInt32(24);
        q.writeUInt32(0); q.writeUInt32(0);
        q.writeUInt8(0);
        CHECK(SpellGoParser::parse(q, d));
        CHECK(d.spellId == 1510); CHECK(d.hitTargets.empty()); CHECK(d.elevation == 0.25f);
        CHECK(d.missileDelay == 800); CHECK(d.ammoDisplayId == 5996); CHECK(d.ammoInventoryType == 24);
        END(q, SMSG_SPELL_GO);
    }
    {   // SMSG_SPELLENERGIZELOG - Unit::SendEnergizeSpellLog: packed victim, packed caster, uint32 spell,
        // uint32 power, uint32 amount
        auto p = MAKE(SMSG_SPELLENERGIZELOG);
        p.writePackedGuid(G1); p.writePackedGuid(G2); p.writeUInt32(29166); p.writeUInt32(0); p.writeUInt32(1200);
        SpellEnergizeData d;
        CHECK(parseSpellEnergizeLog(p, false, d));
        CHECK(d.victim == G1); CHECK(d.caster == G2); CHECK(d.spellId == 29166); CHECK(d.powerType == 0);
        CHECK(d.amount == 1200);
        END(p, SMSG_SPELLENERGIZELOG);
    }
    {   // SMSG_EQUIPMENT_SET_LIST - Player::SendEquipmentSetList: uint32 n, n x {packed set guid, uint32 index,
        // name, icon, 19 x packed item guid, 1 = ignored slot}
        auto p = MAKE(SMSG_EQUIPMENT_SET_LIST);
        p.writeUInt32(2);
        p.writePackedGuid(1); p.writeUInt32(0); p.writeString("Tank"); p.writeString("INV_Shield_06");
        for (int s = 0; s < 19; ++s) p.writePackedGuid(s == 0 ? 0x4000000000000123ull : (s == 3 ? 1 : 0));
        p.writePackedGuid(2); p.writeUInt32(1); p.writeString("DPS"); p.writeString("INV_Sword_04");
        for (int s = 0; s < 19; ++s) p.writePackedGuid(s == 15 ? 0x4000000000000456ull : 0);
        std::vector<EquipmentSetRecord> d;
        CHECK(parseEquipmentSetList(p, d));
        CHECK(d.size() == 2);
        if (d.size() == 2) {
            CHECK(d[0].setGuid == 1); CHECK(d[0].setId == 0); CHECK(d[0].name == "Tank");
            CHECK(d[0].iconName == "INV_Shield_06"); CHECK(d[0].itemGuids[0] == 0x4000000000000123ull);
            CHECK(d[0].ignoreSlotMask == (1u << 3)); CHECK(d[0].itemGuids[3] == 0);
            CHECK(d[1].setGuid == 2); CHECK(d[1].setId == 1); CHECK(d[1].itemGuids[15] == 0x4000000000000456ull);
            CHECK(d[1].ignoreSlotMask == 0);
        }
        END(p, SMSG_EQUIPMENT_SET_LIST);
    }
    {   // SMSG_LOGIN_SETTIMESPEED - Player.cpp:11793: packed time, float 0.01666667, uint32 0 ("added in 3.1.2")
        auto p = MAKE(SMSG_LOGIN_SETTIMESPEED);
        const uint32_t T = packed(10, 6, 15, 20, 30);
        p.writeUInt32(T); p.writeFloat(0.01666667f); p.writeUInt32(0);
        LoginTimeSpeedData d;
        CHECK(parseLoginSetTimeSpeed(p, d));
        CHECK(d.packedTime == T); CHECK(d.speed == 0.01666667f); CHECK(d.trailing == 0);
        END(p, SMSG_LOGIN_SETTIMESPEED);
    }
}

// ---- Movement (AC WorldSession.cpp WriteMovementInfo, MovementHandler.cpp, MiscHandler.cpp, Unit.cpp,
// MoveSplineInit.cpp) ----

// WorldSession::WriteMovementInfo, written here field by field rather than with the client's own writer.
static void acWriteMovementInfo(network::Packet& p, const MovementInfo& m) {
    p.writeUInt32(m.flags); p.writeUInt16(m.flags2); p.writeUInt32(m.time);
    p.writeFloat(m.x); p.writeFloat(m.y); p.writeFloat(m.z); p.writeFloat(m.orientation);
    if (m.flags & 0x200) {                                        // MOVEMENTFLAG_ONTRANSPORT
        p.writePackedGuid(m.transportGuid);
        p.writeFloat(m.transportX); p.writeFloat(m.transportY); p.writeFloat(m.transportZ); p.writeFloat(m.transportO);
        p.writeUInt32(m.transportTime); p.writeUInt8(static_cast<uint8_t>(m.transportSeat));
        if (m.flags2 & 0x400) p.writeUInt32(m.transportTime2);     // MOVEMENTFLAG2_INTERPOLATED_MOVEMENT
    }
    if ((m.flags & (0x200000 | 0x2000000)) || (m.flags2 & 0x20)) p.writeFloat(m.pitch);
    p.writeUInt32(m.fallTime);
    if (m.flags & 0x1000) {                                       // MOVEMENTFLAG_FALLING
        p.writeFloat(m.jumpVelocity); p.writeFloat(m.jumpSinAngle); p.writeFloat(m.jumpCosAngle);
        p.writeFloat(m.jumpXYSpeed);
    }
    if (m.flags & 0x04000000) p.writeFloat(m.splineElevation);    // MOVEMENTFLAG_SPLINE_ELEVATION
}

// The MovementInfo variants every relay is checked with: plain, on a transport with interpolation, swimming
// (pitch), ALWAYS_ALLOW_PITCHING, and falling + flying + spline elevation together.
static std::vector<MovementInfo> movementVariants() {
    std::vector<MovementInfo> v;
    MovementInfo a; a.flags = 0x1; a.time = 1000; a.x = 1; a.y = 2; a.z = 3; a.orientation = 0.5f; a.fallTime = 7;
    v.push_back(a);
    MovementInfo t = a; t.flags = 0x200; t.flags2 = 0x400; t.transportGuid = 0x1FC0000000000ABCull;
    t.transportX = 4; t.transportY = 5; t.transportZ = 6; t.transportO = 1.5f; t.transportTime = 99;
    t.transportSeat = 2; t.transportTime2 = 101; v.push_back(t);
    MovementInfo s = a; s.flags = 0x200000; s.pitch = -0.25f; v.push_back(s);
    MovementInfo q = a; q.flags2 = 0x20; q.pitch = 0.75f; v.push_back(q);
    MovementInfo f = a; f.flags = 0x1000 | 0x04000000 | 0x2000000; f.pitch = 0.1f; f.jumpVelocity = -7.9f;
    f.jumpSinAngle = 0.6f; f.jumpCosAngle = 0.8f; f.jumpXYSpeed = 7.0f; f.splineElevation = 2.5f; v.push_back(f);
    return v;
}

static void checkInfo(const MovementInfo& got, const MovementInfo& m) {
    CHECK(got.flags == m.flags); CHECK(got.flags2 == m.flags2); CHECK(got.time == m.time);
    CHECK(got.x == m.x); CHECK(got.y == m.y); CHECK(got.z == m.z); CHECK(got.orientation == m.orientation);
    if (m.flags & 0x200) {
        CHECK(got.transportGuid == m.transportGuid); CHECK(got.transportO == m.transportO);
        CHECK(got.transportTime == m.transportTime); CHECK(got.transportSeat == m.transportSeat);
        if (m.flags2 & 0x400) CHECK(got.transportTime2 == m.transportTime2);
    }
    CHECK(got.pitch == m.pitch); CHECK(got.fallTime == m.fallTime);
    CHECK(got.jumpVelocity == m.jumpVelocity); CHECK(got.jumpXYSpeed == m.jumpXYSpeed);
    CHECK(got.splineElevation == m.splineElevation);
}

struct NamedOp { LogicalOpcode op; const char* name; };
#define NOP(X) NamedOp{Opcode::X, #X}

static void movement() {
    const auto variants = movementVariants();
    // MSG_MOVE_* relays - WorldSession::HandleMovementOpcodes (MovementHandler.cpp): mover->SendMessageToSet of
    // WriteMovementInfo (packed mover guid + MovementInfo); MSG_MOVE_ROOT/UNROOT from HandleMoveRootAck,
    // MSG_MOVE_HOVER/FEATHER_FALL/WATER_WALK/UPDATE_CAN_FLY/GRAVITY_CHNG from HandleMoveFlagChangeOpcode.
    for (const NamedOp& o : {NOP(MSG_MOVE_START_FORWARD), NOP(MSG_MOVE_START_BACKWARD), NOP(MSG_MOVE_STOP),
                             NOP(MSG_MOVE_START_STRAFE_LEFT), NOP(MSG_MOVE_START_STRAFE_RIGHT),
                             NOP(MSG_MOVE_STOP_STRAFE), NOP(MSG_MOVE_JUMP), NOP(MSG_MOVE_START_TURN_LEFT),
                             NOP(MSG_MOVE_START_TURN_RIGHT), NOP(MSG_MOVE_STOP_TURN), NOP(MSG_MOVE_SET_FACING),
                             NOP(MSG_MOVE_FALL_LAND), NOP(MSG_MOVE_HEARTBEAT), NOP(MSG_MOVE_START_SWIM),
                             NOP(MSG_MOVE_STOP_SWIM), NOP(MSG_MOVE_SET_WALK_MODE), NOP(MSG_MOVE_SET_RUN_MODE),
                             NOP(MSG_MOVE_START_PITCH_UP), NOP(MSG_MOVE_START_PITCH_DOWN), NOP(MSG_MOVE_STOP_PITCH),
                             NOP(MSG_MOVE_START_ASCEND), NOP(MSG_MOVE_STOP_ASCEND), NOP(MSG_MOVE_START_DESCEND),
                             NOP(MSG_MOVE_SET_PITCH), NOP(MSG_MOVE_GRAVITY_CHNG), NOP(MSG_MOVE_UPDATE_CAN_FLY),
                             NOP(MSG_MOVE_UPDATE_CAN_TRANSITION_BETWEEN_SWIM_AND_FLY), NOP(MSG_MOVE_HOVER),
                             NOP(MSG_MOVE_FEATHER_FALL), NOP(MSG_MOVE_WATER_WALK), NOP(MSG_MOVE_ROOT),
                             NOP(MSG_MOVE_UNROOT)}) {
        for (const auto& m : variants) {
            auto p = make(o.op, o.name);
            p.writePackedGuid(G1); acWriteMovementInfo(p, m);
            uint64_t guid = 0; MovementInfo got;
            CHECK(parseMovementRelay(p, guid, got));
            CHECK(guid == G1); checkInfo(got, m);
            end(p, o.name);
        }
    }
    // MSG_MOVE_SET_*_SPEED / TURN_RATE / PITCH_RATE - HandleForceSpeedChangeAck: WriteMovementInfo, float newspeed
    for (const NamedOp& o : {NOP(MSG_MOVE_SET_RUN_SPEED), NOP(MSG_MOVE_SET_RUN_BACK_SPEED),
                             NOP(MSG_MOVE_SET_WALK_SPEED), NOP(MSG_MOVE_SET_SWIM_SPEED),
                             NOP(MSG_MOVE_SET_SWIM_BACK_SPEED), NOP(MSG_MOVE_SET_FLIGHT_SPEED),
                             NOP(MSG_MOVE_SET_FLIGHT_BACK_SPEED), NOP(MSG_MOVE_SET_TURN_RATE),
                             NOP(MSG_MOVE_SET_PITCH_RATE)}) {
        for (const auto& m : variants) {
            auto p = make(o.op, o.name);
            p.writePackedGuid(G1); acWriteMovementInfo(p, m); p.writeFloat(9.5f);
            uint64_t guid = 0; MovementInfo got; float v = 0;
            CHECK(parseMovementValueRelay(p, guid, got, v));
            CHECK(guid == G1); CHECK(v == 9.5f); checkInfo(got, m);
            end(p, o.name);
        }
    }
    {   // MSG_MOVE_KNOCK_BACK - HandleMoveKnockBackAck: WriteMovementInfo, sinAngle, cosAngle, xyspeed, zspeed
        for (const auto& m : variants) {
            auto p = MAKE(MSG_MOVE_KNOCK_BACK);
            p.writePackedGuid(G1); acWriteMovementInfo(p, m);
            p.writeFloat(0.6f); p.writeFloat(0.8f); p.writeFloat(12.0f); p.writeFloat(-5.0f);
            uint64_t guid = 0; MovementInfo got; KnockBackRelay kb;
            CHECK(parseKnockBackRelay(p, guid, got, kb));
            CHECK(kb.sinAngle == 0.6f); CHECK(kb.cosAngle == 0.8f); CHECK(kb.xySpeed == 12.0f); CHECK(kb.zSpeed == -5.0f);
            checkInfo(got, m);
            END(p, MSG_MOVE_KNOCK_BACK);
        }
    }
    {   // MSG_MOVE_SET_COLLISION_HGT - HandleMoveSetCollisionHgtAck relay: WriteMovementInfo, float height;
        // SMSG_MOVE_SET_COLLISION_HGT - Unit::SetCollisionHeight: packed guid, uint32 counter, float height
        for (const auto& m : variants) {
            auto p = MAKE(MSG_MOVE_SET_COLLISION_HGT);
            p.writePackedGuid(G1); acWriteMovementInfo(p, m); p.writeFloat(2.25f);
            CollisionHeightChange c;
            CHECK(readCollisionHeightChange(p, c, true));
            CHECK(c.guid == G1); CHECK(c.height == 2.25f); checkInfo(c.movement, m);
            END(p, MSG_MOVE_SET_COLLISION_HGT);
        }
        auto p = MAKE(SMSG_MOVE_SET_COLLISION_HGT);
        p.writePackedGuid(G1); p.writeUInt32(17); p.writeFloat(3.0f);
        CollisionHeightChange c;
        CHECK(readCollisionHeightChange(p, c, false));
        CHECK(c.guid == G1); CHECK(c.counter == 17); CHECK(c.height == 3.0f);
        END(p, SMSG_MOVE_SET_COLLISION_HGT);
    }
    // SMSG_FORCE_*_SPEED_CHANGE - Unit::SendSpeedToController: packed guid, uint32 counter, MOVE_RUN: uint8 0, speed
    for (const NamedOp& o : {NOP(SMSG_FORCE_RUN_SPEED_CHANGE), NOP(SMSG_FORCE_WALK_SPEED_CHANGE),
                             NOP(SMSG_FORCE_RUN_BACK_SPEED_CHANGE), NOP(SMSG_FORCE_SWIM_SPEED_CHANGE),
                             NOP(SMSG_FORCE_SWIM_BACK_SPEED_CHANGE), NOP(SMSG_FORCE_FLIGHT_SPEED_CHANGE),
                             NOP(SMSG_FORCE_FLIGHT_BACK_SPEED_CHANGE), NOP(SMSG_FORCE_TURN_RATE_CHANGE),
                             NOP(SMSG_FORCE_PITCH_RATE_CHANGE)}) {
        const bool run = o.op == Opcode::SMSG_FORCE_RUN_SPEED_CHANGE;
        auto p = make(o.op, o.name);
        p.writePackedGuid(G1); p.writeUInt32(42); if (run) p.writeUInt8(0); p.writeFloat(8.75f);
        uint64_t guid = 0; uint32_t counter = 0; float speed = 0;
        CHECK(parseForceSpeedChange(p, run, guid, counter, speed));
        CHECK(guid == G1); CHECK(counter == 42); CHECK(speed == 8.75f);
        end(p, o.name);
    }
    // SMSG_FORCE_MOVE_ROOT/UNROOT (Unit::SetRooted) and the SMSG_MOVE_* toggles (Unit::SetHover, SetWaterWalking,
    // SetFeatherFall, SetCanFly, SetDisableGravity), player branch: packed guid, uint32 counter
    for (const NamedOp& o : {NOP(SMSG_FORCE_MOVE_ROOT), NOP(SMSG_FORCE_MOVE_UNROOT), NOP(SMSG_MOVE_SET_HOVER),
                             NOP(SMSG_MOVE_UNSET_HOVER), NOP(SMSG_MOVE_WATER_WALK), NOP(SMSG_MOVE_LAND_WALK),
                             NOP(SMSG_MOVE_FEATHER_FALL), NOP(SMSG_MOVE_NORMAL_FALL), NOP(SMSG_MOVE_SET_CAN_FLY),
                             NOP(SMSG_MOVE_UNSET_CAN_FLY), NOP(SMSG_MOVE_GRAVITY_DISABLE),
                             NOP(SMSG_MOVE_GRAVITY_ENABLE)}) {
        auto p = make(o.op, o.name);
        p.writePackedGuid(G1); p.writeUInt32(5);
        uint64_t guid = 0; uint32_t counter = 0;
        CHECK(parseMoveCounter(p, guid, counter));
        CHECK(guid == G1); CHECK(counter == 5);
        end(p, o.name);
    }
    {   // SMSG_MOVE_KNOCK_BACK - Unit::KnockbackFrom: packed guid, counter, vcos, vsin, speedXY, -speedZ
        auto p = MAKE(SMSG_MOVE_KNOCK_BACK);
        p.writePackedGuid(G1); p.writeUInt32(3); p.writeFloat(0.8f); p.writeFloat(0.6f); p.writeFloat(10.0f);
        p.writeFloat(-4.0f);
        MoveKnockBack kb;
        CHECK(parseMoveKnockBack(p, kb));
        CHECK(kb.guid == G1); CHECK(kb.counter == 3); CHECK(kb.vcos == 0.8f); CHECK(kb.vsin == 0.6f);
        CHECK(kb.hSpeed == 10.0f); CHECK(kb.vSpeed == -4.0f);
        END(p, SMSG_MOVE_KNOCK_BACK);
    }
    // SMSG_SPLINE_MOVE_* - the NPC branches of Unit::SetRooted/SetHover/SetWaterWalking/SetFeatherFall/SetCanFly/
    // SetDisableGravity and Unit::SetWalk / SetSwim (MoveSplineInit flags): packed guid only
    for (const NamedOp& o : {NOP(SMSG_SPLINE_MOVE_ROOT), NOP(SMSG_SPLINE_MOVE_UNROOT),
                             NOP(SMSG_SPLINE_MOVE_SET_HOVER), NOP(SMSG_SPLINE_MOVE_UNSET_HOVER),
                             NOP(SMSG_SPLINE_MOVE_WATER_WALK), NOP(SMSG_SPLINE_MOVE_LAND_WALK),
                             NOP(SMSG_SPLINE_MOVE_FEATHER_FALL), NOP(SMSG_SPLINE_MOVE_NORMAL_FALL),
                             NOP(SMSG_SPLINE_MOVE_SET_FLYING), NOP(SMSG_SPLINE_MOVE_UNSET_FLYING),
                             NOP(SMSG_SPLINE_MOVE_GRAVITY_DISABLE), NOP(SMSG_SPLINE_MOVE_GRAVITY_ENABLE),
                             NOP(SMSG_SPLINE_MOVE_SET_WALK_MODE), NOP(SMSG_SPLINE_MOVE_SET_RUN_MODE),
                             NOP(SMSG_SPLINE_MOVE_START_SWIM), NOP(SMSG_SPLINE_MOVE_STOP_SWIM)}) {
        auto p = make(o.op, o.name);
        p.writePackedGuid(G2);
        uint64_t guid = 0;
        CHECK(parseSplineMoveGuid(p, guid));
        CHECK(guid == G2);
        end(p, o.name);
    }
    // SMSG_SPLINE_SET_* - Unit::SetSpeed NPC branch (SetSpeed2Opc_table NPC column): packed guid, float speed
    for (const NamedOp& o : {NOP(SMSG_SPLINE_SET_WALK_SPEED), NOP(SMSG_SPLINE_SET_RUN_SPEED),
                             NOP(SMSG_SPLINE_SET_RUN_BACK_SPEED), NOP(SMSG_SPLINE_SET_SWIM_SPEED),
                             NOP(SMSG_SPLINE_SET_SWIM_BACK_SPEED), NOP(SMSG_SPLINE_SET_FLIGHT_SPEED),
                             NOP(SMSG_SPLINE_SET_FLIGHT_BACK_SPEED), NOP(SMSG_SPLINE_SET_TURN_RATE),
                             NOP(SMSG_SPLINE_SET_PITCH_RATE)}) {
        auto p = make(o.op, o.name);
        p.writePackedGuid(G2); p.writeFloat(3.14f);
        uint64_t guid = 0; float speed = 0;
        CHECK(parseSplineSpeed(p, guid, speed));
        CHECK(guid == G2); CHECK(speed == 3.14f);
        end(p, o.name);
    }
    {   // SMSG_MONSTER_MOVE_TRANSPORT - MoveSplineInit::Launch with a transport: packed guid, packed transport guid,
        // int8 seat, PacketBuilder::WriteCommonMonsterMovePart (uint8 0, start point, spline id, uint8 facing
        // type + facing, uint32 flags, uint32 duration) then WriteLinearPath (uint32 n, last point, n-1 packed
        // offsets)
        auto p = MAKE(SMSG_MONSTER_MOVE_TRANSPORT);
        p.writePackedGuid(G2); p.writePackedGuid(0x1FC0000000000ABCull); p.writeUInt8(static_cast<uint8_t>(-1));
        p.writeUInt8(0); p.writeFloat(1.0f); p.writeFloat(2.0f); p.writeFloat(3.0f); p.writeUInt32(77);
        p.writeUInt8(2); p.writeFloat(10.0f); p.writeFloat(20.0f); p.writeFloat(3.0f);   // MonsterMoveFacingSpot
        p.writeUInt32(0x00000000); p.writeUInt32(1500);
        p.writeUInt32(1); p.writeFloat(5.0f); p.writeFloat(6.0f); p.writeFloat(3.0f);
        MonsterMoveTransportData d;
        CHECK(parseMonsterMoveTransport(p, d));
        CHECK(d.move.guid == G2); CHECK(d.transportGuid == 0x1FC0000000000ABCull); CHECK(d.seat == -1);
        CHECK(d.move.x == 1.0f); CHECK(d.move.splineId == 77); CHECK(d.move.moveType == 2);
        CHECK(d.move.facingSpotX == 10.0f); CHECK(d.move.facingSpotY == 20.0f); CHECK(d.move.duration == 1500);
        CHECK(d.move.hasDest); CHECK(d.move.destX == 5.0f); CHECK(d.move.destY == 6.0f);
        END(p, SMSG_MONSTER_MOVE_TRANSPORT);

        auto q = MAKE(SMSG_MONSTER_MOVE_TRANSPORT);   // PacketBuilder::WriteStopMovement: ..., uint8 MonsterMoveStop
        q.writePackedGuid(G2); q.writePackedGuid(0x1FC0000000000ABCull); q.writeUInt8(1);
        q.writeUInt8(0); q.writeFloat(1.0f); q.writeFloat(2.0f); q.writeFloat(3.0f); q.writeUInt32(78); q.writeUInt8(1);
        MonsterMoveTransportData e;
        CHECK(parseMonsterMoveTransport(q, e));
        CHECK(e.seat == 1); CHECK(e.move.moveType == 1); CHECK(e.move.splineId == 78);
        END(q, SMSG_MONSTER_MOVE_TRANSPORT);
    }
}

// ---- World session queries (AC QueryHandler.cpp, QueryPackets.cpp, CharacterPackets.cpp, WorldSocket.cpp) ----

static void worldSessionQueries() {
    {   // SMSG_NAME_QUERY_RESPONSE - WorldPackets::Query::NameQueryResponse::Write: packed guid, uint8 NameUnknown,
        // name, realm name, uint8 race, sex, class, uint8 Declined, [Declined: 5 x declined name]
        auto p = MAKE(SMSG_NAME_QUERY_RESPONSE);
        p.writePackedGuid(G1); p.writeUInt8(0); p.writeString("Arthas"); p.writeString("");
        p.writeUInt8(1); p.writeUInt8(0); p.writeUInt8(6); p.writeUInt8(0);
        NameQueryResponseData d;
        CHECK(NameQueryResponseParser::parse(p, d));
        CHECK(d.guid == G1); CHECK(d.found == 0); CHECK(d.name == "Arthas"); CHECK(d.race == 1); CHECK(d.classId == 6);
        END(p, SMSG_NAME_QUERY_RESPONSE);

        auto q = MAKE(SMSG_NAME_QUERY_RESPONSE);   // with declined names (Russian clients)
        q.writePackedGuid(G1); q.writeUInt8(0); q.writeString("Name"); q.writeString("Realm");
        q.writeUInt8(2); q.writeUInt8(1); q.writeUInt8(8); q.writeUInt8(1);
        for (int i = 0; i < 5; ++i) q.writeString("decl");
        CHECK(NameQueryResponseParser::parse(q, d));
        CHECK(d.realmName == "Realm"); CHECK(d.gender == 1);
        END(q, SMSG_NAME_QUERY_RESPONSE);

        auto u = MAKE(SMSG_NAME_QUERY_RESPONSE);   // NameUnknown: Write stops after the flag
        u.writePackedGuid(G1); u.writeUInt8(1);
        CHECK(NameQueryResponseParser::parse(u, d)); CHECK(d.found == 1);
        END(u, SMSG_NAME_QUERY_RESPONSE);
    }
    {   // SMSG_CREATURE_QUERY_RESPONSE - HandleCreatureQueryOpcode: entry, name, 3 x "", title, icon, type_flags,
        // type, family, rank, 2 x KillCredit, 4 x display id, float ModHealth, float ModMana, uint8 RacialLeader,
        // 6 x quest item, uint32 movementId
        auto p = MAKE(SMSG_CREATURE_QUERY_RESPONSE);
        p.writeUInt32(1234); p.writeString("Hogger"); p.writeUInt8(0); p.writeUInt8(0); p.writeUInt8(0);
        p.writeString("Gnoll Chieftain"); p.writeString("");
        p.writeUInt32(0); p.writeUInt32(7); p.writeUInt32(0); p.writeUInt32(1);
        p.writeUInt32(0); p.writeUInt32(0);
        p.writeUInt32(384); p.writeUInt32(0); p.writeUInt32(0); p.writeUInt32(0);
        p.writeFloat(1.5f); p.writeFloat(1.0f); p.writeUInt8(0);
        for (int i = 0; i < 6; ++i) p.writeUInt32(i == 0 ? 1931 : 0);
        p.writeUInt32(100);
        CreatureQueryResponseData d;
        CHECK(CreatureQueryResponseParser::parse(p, d));
        CHECK(d.entry == 1234); CHECK(d.name == "Hogger"); CHECK(d.subName == "Gnoll Chieftain");
        CHECK(d.creatureType == 7); CHECK(d.rank == 1); CHECK(d.displayId[0] == 384);
        END(p, SMSG_CREATURE_QUERY_RESPONSE);

        auto n = MAKE(SMSG_CREATURE_QUERY_RESPONSE);   // unknown entry: uint32(entry | 0x80000000) only
        n.writeUInt32(99 | 0x80000000u);
        CHECK(CreatureQueryResponseParser::parse(n, d));
        END(n, SMSG_CREATURE_QUERY_RESPONSE);
    }
    {   // SMSG_GAMEOBJECT_QUERY_RESPONSE - HandleGameObjectQueryOpcode: entry, type, displayId, name, 3 x "", icon,
        // cast bar caption, unk1, 24 x uint32 data, float size, 6 x quest item
        auto p = MAKE(SMSG_GAMEOBJECT_QUERY_RESPONSE);
        p.writeUInt32(176231); p.writeUInt32(15); p.writeUInt32(3031); p.writeString("Zeppelin");
        p.writeUInt8(0); p.writeUInt8(0); p.writeUInt8(0); p.writeString(""); p.writeString(""); p.writeString("");
        for (int i = 0; i < 24; ++i) p.writeUInt32(i == 0 ? 1149 : 0);
        p.writeFloat(1.25f);
        for (int i = 0; i < 6; ++i) p.writeUInt32(0);
        GameObjectQueryResponseData d;
        CHECK(GameObjectQueryResponseParser::parse(p, d));
        CHECK(d.entry == 176231); CHECK(d.type == 15); CHECK(d.displayId == 3031); CHECK(d.name == "Zeppelin");
        CHECK(d.hasData); CHECK(d.data[0] == 1149); CHECK(d.size == 1.25f);
        END(p, SMSG_GAMEOBJECT_QUERY_RESPONSE);
    }
    {   // SMSG_PAGE_TEXT_QUERY_RESPONSE - HandlePageTextQueryOpcode: pageID, text, uint32 NextPage
        auto p = MAKE(SMSG_PAGE_TEXT_QUERY_RESPONSE);
        p.writeUInt32(15); p.writeString("Dear diary"); p.writeUInt32(16);
        PageTextQueryResponseData d;
        CHECK(PageTextQueryResponseParser::parse(p, d));
        CHECK(d.pageId == 15); CHECK(d.text == "Dear diary"); CHECK(d.nextPageId == 16);
        END(p, SMSG_PAGE_TEXT_QUERY_RESPONSE);
    }
    {   // SMSG_QUERY_TIME_RESPONSE - WorldPackets::Query::TimeQueryResponse::Write: uint32 ServerTime, TimeResponse
        auto p = MAKE(SMSG_QUERY_TIME_RESPONSE);
        p.writeUInt32(1700000000); p.writeUInt32(3600);
        QueryTimeResponseData d;
        CHECK(QueryTimeResponseParser::parse(p, d));
        CHECK(d.serverTime == 1700000000); CHECK(d.timeOffset == 3600);
        END(p, SMSG_QUERY_TIME_RESPONSE);
    }
    {   // SMSG_PLAYED_TIME - WorldPackets::Character::PlayedTime::Write: uint32 TotalTime, LevelTime, uint8 trigger
        auto p = MAKE(SMSG_PLAYED_TIME);
        p.writeUInt32(86400); p.writeUInt32(600); p.writeUInt8(1);
        PlayedTimeData d;
        CHECK(PlayedTimeParser::parse(p, d));
        CHECK(d.totalTimePlayed == 86400); CHECK(d.levelTimePlayed == 600); CHECK(d.triggerMessage);
        END(p, SMSG_PLAYED_TIME);
    }
    {   // SMSG_PONG - WorldSocket::HandlePing: packet << ping (uint32)
        auto p = MAKE(SMSG_PONG);
        p.writeUInt32(77);
        PongData d;
        CHECK(PongParser::parse(p, d)); CHECK(d.sequence == 77);
        END(p, SMSG_PONG);
    }
}

// ---- Quests and gossip (AC GossipDef.cpp PlayerMenu::Send*) ----

static void questsGossip() {
    {   // SMSG_GOSSIP_MESSAGE - PlayerMenu::SendGossipMenu: guid, menuId, titleTextId, uint32 n, n x {uint32 index,
        // uint8 icon, uint8 coded, uint32 box money, text, box text}, uint32 quests, x {id, icon, int32 level,
        // uint32 flags, uint8 repeatable, title}
        auto p = MAKE(SMSG_GOSSIP_MESSAGE);
        p.writeUInt64(G2); p.writeUInt32(4321); p.writeUInt32(68);
        p.writeUInt32(2);
        p.writeUInt32(0); p.writeUInt8(1); p.writeUInt8(0); p.writeUInt32(0); p.writeString("Browse goods"); p.writeString("");
        p.writeUInt32(1); p.writeUInt8(0); p.writeUInt8(1); p.writeUInt32(500); p.writeString("Code?"); p.writeString("Sure?");
        p.writeUInt32(1);
        p.writeUInt32(176); p.writeUInt32(2); p.writeUInt32(static_cast<uint32_t>(-1)); p.writeUInt32(0x8); p.writeUInt8(0);
        p.writeString("Wanted: Hogger");
        GossipMessageData d;
        CHECK(GossipMessageParser::parse(p, d));
        CHECK(d.npcGuid == G2); CHECK(d.menuId == 4321); CHECK(d.titleTextId == 68); CHECK(d.options.size() == 2);
        if (d.options.size() == 2) { CHECK(d.options[1].isCoded); CHECK(d.options[1].boxMoney == 500); CHECK(d.options[1].boxText == "Sure?"); }
        CHECK(d.quests.size() == 1);
        if (d.quests.size() == 1) { CHECK(d.quests[0].questId == 176); CHECK(d.quests[0].questLevel == -1); CHECK(d.quests[0].title == "Wanted: Hogger"); }
        END(p, SMSG_GOSSIP_MESSAGE);
    }
    {   // SMSG_QUESTGIVER_QUEST_DETAILS - PlayerMenu::SendQuestGiverQuestDetails: guid, divider guid, id, title,
        // details, objectives, uint8 autoFinish, flags, suggested, uint8 0, choice n x {id,count,display},
        // reward n x {id,count,display}, money, xp, honor x10, float 0, spell, int32 cast, title, talents, arena,
        // uint32 0, 5 x faction, 5 x value id, 5 x override, uint32 4, 4 x {emote, delay}
        auto p = MAKE(SMSG_QUESTGIVER_QUEST_DETAILS);
        p.writeUInt64(G2); p.writeUInt64(0); p.writeUInt32(176); p.writeString("Wanted: Hogger");
        p.writeString("Kill him."); p.writeString("Bring his claw."); p.writeUInt8(0); p.writeUInt32(0x8); p.writeUInt32(0);
        p.writeUInt8(0);
        p.writeUInt32(1); p.writeUInt32(2224); p.writeUInt32(1); p.writeUInt32(6461);
        p.writeUInt32(1); p.writeUInt32(1931); p.writeUInt32(2); p.writeUInt32(0);
        p.writeUInt32(1500); p.writeUInt32(250); p.writeUInt32(0); p.writeFloat(0.0f); p.writeUInt32(133);
        p.writeUInt32(0); p.writeUInt32(0); p.writeUInt32(0); p.writeUInt32(0); p.writeUInt32(0);
        for (int i = 0; i < 15; ++i) p.writeUInt32(0);
        p.writeUInt32(4); for (int i = 0; i < 8; ++i) p.writeUInt32(i);
        QuestDetailsData d;
        CHECK(QuestDetailsParser::parse(p, d));
        CHECK(d.questId == 176); CHECK(d.objectives == "Bring his claw."); CHECK(d.rewardChoiceItems.size() == 1);
        CHECK(d.rewardItems.size() == 1); CHECK(d.rewardMoney == 1500); CHECK(d.rewardXp == 250); CHECK(d.rewardSpellId == 133);
        END(p, SMSG_QUESTGIVER_QUEST_DETAILS);
    }
    {   // SMSG_QUESTGIVER_REQUEST_ITEMS - PlayerMenu::SendQuestGiverRequestItems: guid, id, title, text, uint32 0,
        // emote, uint32 closeOnCancel, flags, suggested, money, n x {id, count, display}, uint32 0/3, 0x04, 0x08, 0x10
        auto p = MAKE(SMSG_QUESTGIVER_REQUEST_ITEMS);
        p.writeUInt64(G2); p.writeUInt32(176); p.writeString("Wanted: Hogger"); p.writeString("Got the claw?");
        p.writeUInt32(0); p.writeUInt32(6); p.writeUInt32(0); p.writeUInt32(0x8); p.writeUInt32(0);
        p.writeUInt32(0);
        p.writeUInt32(1); p.writeUInt32(1931); p.writeUInt32(1); p.writeUInt32(0);
        p.writeUInt32(3); p.writeUInt32(0x04); p.writeUInt32(0x08); p.writeUInt32(0x10);
        QuestRequestItemsData d;
        CHECK(QuestRequestItemsParser::parse(p, d, true));
        CHECK(d.questId == 176); CHECK(d.completionText == "Got the claw?"); CHECK(d.requiredItems.size() == 1);
        CHECK(d.isCompletable());
        END(p, SMSG_QUESTGIVER_REQUEST_ITEMS);
    }
    {   // SMSG_QUESTGIVER_OFFER_REWARD - PlayerMenu::SendQuestGiverOfferReward: guid, id, title, text, uint8 auto,
        // flags, suggested, emote n x {delay, emote}, choice n x {id,count,display}, reward n x {...}, money, xp,
        // honor x10, float 0, uint32 0x08, spell, int32 cast, title, talents, arena, uint32 0, 5 x faction id,
        // 5 x value id, 5 x override
        auto p = MAKE(SMSG_QUESTGIVER_OFFER_REWARD);
        p.writeUInt64(G2); p.writeUInt32(176); p.writeString("Wanted: Hogger"); p.writeString("Well done.");
        p.writeUInt8(0); p.writeUInt32(0x8); p.writeUInt32(0);
        p.writeUInt32(1); p.writeUInt32(0); p.writeUInt32(4);
        p.writeUInt32(2); p.writeUInt32(2224); p.writeUInt32(1); p.writeUInt32(6461);
        p.writeUInt32(2225); p.writeUInt32(1); p.writeUInt32(6462);
        p.writeUInt32(0);
        p.writeUInt32(1500); p.writeUInt32(250); p.writeUInt32(20); p.writeFloat(0.0f); p.writeUInt32(0x08);
        p.writeUInt32(133); p.writeUInt32(0); p.writeUInt32(42); p.writeUInt32(1); p.writeUInt32(25); p.writeUInt32(0);
        for (int i = 0; i < 5; ++i) p.writeUInt32(i == 0 ? 72 : 0);
        for (int i = 0; i < 5; ++i) p.writeUInt32(i == 0 ? 5 : 0);
        for (int i = 0; i < 5; ++i) p.writeUInt32(0);
        QuestOfferRewardData d;
        CHECK(QuestOfferRewardParser::parse(p, d, QuestPacketEra::WOTLK));
        CHECK(d.questId == 176); CHECK(d.rewardText == "Well done."); CHECK(d.choiceRewards.size() == 2);
        CHECK(d.fixedRewards.empty()); CHECK(d.rewardMoney == 1500); CHECK(d.rewardXp == 250);
        CHECK(d.rewardHonor == 2);   // AC writes 10 x honor; the parser keeps honor CHECK(d.rewardTitleId == 42); CHECK(d.rewardTalents == 1);
        CHECK(d.rewardArenaPoints == 25); CHECK(d.factionRewards[0].factionId == 72); CHECK(d.factionRewards[0].valueId == 5);
        END(p, SMSG_QUESTGIVER_OFFER_REWARD);
    }
}

// ---- Arena teams (AC ArenaTeam.cpp) ----

static void arenaTeams() {
    {   // SMSG_ARENA_TEAM_QUERY_RESPONSE - ArenaTeam::Query: id, name, type, background, emblem style, emblem colour,
        // border style, border colour
        auto p = MAKE(SMSG_ARENA_TEAM_QUERY_RESPONSE);
        p.writeUInt32(7); p.writeString("Gladiators"); p.writeUInt32(3);
        p.writeUInt32(0xFF112233); p.writeUInt32(12); p.writeUInt32(0xFF445566); p.writeUInt32(2); p.writeUInt32(0xFF778899);
        ArenaTeamQueryData d;
        CHECK(parseArenaTeamQueryResponse(p, d));
        CHECK(d.teamId == 7); CHECK(d.name == "Gladiators"); CHECK(d.type == 3); CHECK(d.emblemStyle == 12);
        CHECK(d.borderColor == 0xFF778899);
        END(p, SMSG_ARENA_TEAM_QUERY_RESPONSE);
    }
    {   // SMSG_ARENA_TEAM_ROSTER - ArenaTeam::Roster, unk308 = 1 (two trailing floats per member)
        auto p = MAKE(SMSG_ARENA_TEAM_ROSTER);
        p.writeUInt32(7); p.writeUInt8(1); p.writeUInt32(2); p.writeUInt32(2);
        p.writeUInt64(G1); p.writeUInt8(1); p.writeString("Cap"); p.writeUInt32(0); p.writeUInt8(80); p.writeUInt8(1);
        p.writeUInt32(10); p.writeUInt32(6); p.writeUInt32(50); p.writeUInt32(30); p.writeUInt32(1850);
        p.writeFloat(0.0f); p.writeFloat(0.0f);
        p.writeUInt64(G3); p.writeUInt8(0); p.writeString("Mate"); p.writeUInt32(1); p.writeUInt8(0); p.writeUInt8(5);
        p.writeUInt32(9); p.writeUInt32(5); p.writeUInt32(40); p.writeUInt32(20); p.writeUInt32(1700);
        p.writeFloat(0.0f); p.writeFloat(0.0f);
        ArenaTeamRoster d;
        CHECK(parseArenaTeamRoster(p, d));
        CHECK(d.teamId == 7); CHECK(d.members.size() == 2);
        if (d.members.size() == 2) {
            CHECK(d.members[0].isCaptain); CHECK(d.members[0].level == 80); CHECK(d.members[0].personalRating == 1850);
            CHECK(!d.members[1].isCaptain); CHECK(d.members[1].classId == 5); CHECK(d.members[1].seasonWins == 20);
        }
        END(p, SMSG_ARENA_TEAM_ROSTER);
    }
    {   // SMSG_ARENA_TEAM_STATS - ArenaTeam::SendStats: id, rating, week games, week wins, season games, wins, rank
        auto p = MAKE(SMSG_ARENA_TEAM_STATS);
        p.writeUInt32(7); p.writeUInt32(2100); p.writeUInt32(10); p.writeUInt32(7); p.writeUInt32(100);
        p.writeUInt32(60); p.writeUInt32(12);
        ArenaTeamStats d;
        CHECK(parseArenaTeamStats(p, d));
        CHECK(d.teamId == 7); CHECK(d.rating == 2100); CHECK(d.seasonWins == 60); CHECK(d.rank == 12);
        END(p, SMSG_ARENA_TEAM_STATS);
    }
}

// ---- Battlegrounds (AC BattlegroundMgr.cpp, Battleground.cpp, Arena.cpp) ----

// BattlegroundMgr::BuildBattlegroundStatusPacket: uint32 slot, then (not STATUS_NONE) uint8 arenatype, uint8 0xE /
// 0, uint32 bgTypeId, uint16 0x1F90, uint8 min level, uint8 max level, uint32 client instance id, uint8 rated,
// uint32 status and the status's tail.
static network::Packet acBattlefieldStatusHead(uint32_t slot, uint8_t arenaType, uint32_t bgType, uint32_t status) {
    auto p = MAKE(SMSG_BATTLEFIELD_STATUS);
    p.writeUInt32(slot);
    p.writeUInt8(arenaType); p.writeUInt8(arenaType ? 0xE : 0); p.writeUInt32(bgType); p.writeUInt16(0x1F90);
    p.writeUInt8(71); p.writeUInt8(79); p.writeUInt32(5); p.writeUInt8(arenaType ? 1 : 0);
    p.writeUInt32(status);
    return p;
}

// ---- Quest and gossip notifications (AC GossipDef.cpp, PlayerQuest.cpp, QuestPackets.cpp) ----

static void questNotifications() {
    {   // SMSG_QUESTGIVER_STATUS - PlayerMenu::SendQuestGiverStatus: npcGUID, uint8 questStatus
        auto p = MAKE(SMSG_QUESTGIVER_STATUS);
        p.writeUInt64(G2); p.writeUInt8(8);
        QuestgiverStatusEntry d;
        CHECK(parseQuestgiverStatus(p, d)); CHECK(d.guid == G2); CHECK(d.status == 8);
        END(p, SMSG_QUESTGIVER_STATUS);
    }
    {   // SMSG_QUESTGIVER_STATUS_MULTIPLE - Player::SendQuestGiverStatusMultiple: uint32 count, {guid, uint8 status}
        auto p = MAKE(SMSG_QUESTGIVER_STATUS_MULTIPLE);
        p.writeUInt32(2); p.writeUInt64(G2); p.writeUInt8(5); p.writeUInt64(G3); p.writeUInt8(10);
        std::vector<QuestgiverStatusEntry> d;
        CHECK(parseQuestgiverStatusMultiple(p, d)); CHECK(d.size() == 2);
        if (d.size() == 2) { CHECK(d[0].guid == G2); CHECK(d[0].status == 5); CHECK(d[1].guid == G3); CHECK(d[1].status == 10); }
        END(p, SMSG_QUESTGIVER_STATUS_MULTIPLE);
    }
    {   // SMSG_GOSSIP_POI - PlayerMenu::SendPointOfInterest: flags, x, y, icon, importance, name
        auto p = MAKE(SMSG_GOSSIP_POI);
        p.writeUInt32(99); p.writeFloat(-8833.5f); p.writeFloat(622.25f); p.writeUInt32(7); p.writeUInt32(6);
        p.writeString("Stormwind Bank");
        GossipPoiData d;
        CHECK(parseGossipPoi(p, d)); CHECK(d.flags == 99); CHECK(d.x == -8833.5f); CHECK(d.y == 622.25f);
        CHECK(d.icon == 7); CHECK(d.importance == 6); CHECK(d.name == "Stormwind Bank");
        END(p, SMSG_GOSSIP_POI);
    }
    {   // SMSG_QUERY_QUESTS_COMPLETED_RESPONSE - HandleQueryQuestsCompleted: uint32 rew_count, rew_count x uint32
        auto p = MAKE(SMSG_QUERY_QUESTS_COMPLETED_RESPONSE);
        p.writeUInt32(3); p.writeUInt32(10); p.writeUInt32(783); p.writeUInt32(13000);
        std::vector<uint32_t> d;
        CHECK(parseQueryQuestsCompletedResponse(p, d)); CHECK(d.size() == 3);
        if (d.size() == 3) CHECK(d[2] == 13000);
        END(p, SMSG_QUERY_QUESTS_COMPLETED_RESPONSE);
    }
    {   // SMSG_QUESTGIVER_QUEST_COMPLETE - QuestGiverQuestComplete::Write: QuestId, Experience, RewardMoney,
        // RewardHonor, RewardTalents, RewardArena
        auto p = MAKE(SMSG_QUESTGIVER_QUEST_COMPLETE);
        p.writeUInt32(783); p.writeUInt32(450); p.writeUInt32(1200); p.writeUInt32(0); p.writeUInt32(0); p.writeUInt32(25);
        QuestRewardedData d;
        CHECK(parseQuestgiverQuestComplete(p, d)); CHECK(d.questId == 783); CHECK(d.experience == 450);
        CHECK(d.money == 1200); CHECK(d.arenaPoints == 25);
        END(p, SMSG_QUESTGIVER_QUEST_COMPLETE);
    }
    {   // SMSG_QUESTGIVER_QUEST_FAILED - QuestGiverQuestFailed::Write: QuestId, FailureReason
        auto p = MAKE(SMSG_QUESTGIVER_QUEST_FAILED);
        p.writeUInt32(783); p.writeUInt32(50);
        uint32_t q = 0, r = 0;
        CHECK(parseQuestgiverQuestFailed(p, q, r)); CHECK(q == 783); CHECK(r == 50);
        END(p, SMSG_QUESTGIVER_QUEST_FAILED);
    }
    {   // SMSG_QUESTUPDATE_COMPLETE / SMSG_QUESTUPDATE_FAILEDTIMER - QuestUpdateComplete / QuestUpdateFailedTimer::Write
        auto p = MAKE(SMSG_QUESTUPDATE_COMPLETE);
        p.writeUInt32(784);
        uint32_t q = 0;
        CHECK(parseQuestIdOnly(p, q)); CHECK(q == 784);
        END(p, SMSG_QUESTUPDATE_COMPLETE);
        auto t = MAKE(SMSG_QUESTUPDATE_FAILEDTIMER);
        t.writeUInt32(785);
        CHECK(parseQuestIdOnly(t, q)); CHECK(q == 785);
        END(t, SMSG_QUESTUPDATE_FAILEDTIMER);
    }
    {   // SMSG_QUEST_CONFIRM_ACCEPT - QuestConfirmAccept::Write: QuestId, QuestTitle, PlayerGuid
        auto p = MAKE(SMSG_QUEST_CONFIRM_ACCEPT);
        p.writeUInt32(786); p.writeString("The Escape"); p.writeUInt64(G1);
        QuestConfirmAcceptData d;
        CHECK(parseQuestConfirmAccept(p, d)); CHECK(d.questId == 786); CHECK(d.title == "The Escape");
        CHECK(d.sharerGuid == G1);
        END(p, SMSG_QUEST_CONFIRM_ACCEPT);
    }
    {   // SMSG_QUESTUPDATE_ADD_KILL - QuestUpdateAddKill::Write: QuestId, CreatureEntry (gameobject: id | 0x80000000),
        // CurrentCount, RequiredCount, ObjectiveGuid
        auto p = MAKE(SMSG_QUESTUPDATE_ADD_KILL);
        p.writeUInt32(787); p.writeUInt32(0x80000000u | 1234); p.writeUInt32(3); p.writeUInt32(8); p.writeUInt64(G2);
        QuestAddKillData d;
        CHECK(parseQuestUpdateAddKill(p, d)); CHECK(d.questId == 787); CHECK(d.entry == (0x80000000u | 1234));
        CHECK(d.count == 3); CHECK(d.required == 8); CHECK(d.objectGuid == G2);
        END(p, SMSG_QUESTUPDATE_ADD_KILL);
    }
}

// ---- One-field notices (AC writer named per block) ----

static void oneFieldNotices() {
    {   // 4.1922 SMSG_PET_ACTION_SOUND - PetActionSound::Write: UnitGUID, int32 Action; SMSG_PET_DISMISS_SOUND -
        // PetDismissSound::Write: int32 ModelId, float x, y, z
        auto p = MAKE(SMSG_PET_ACTION_SOUND); p.writeUInt64(G2); p.writeUInt32(1);
        uint64_t g = 0; int32_t a = -1; CHECK(parsePetActionSound(p, g, a)); CHECK(g == G2 && a == 1); END(p, SMSG_PET_ACTION_SOUND);
        auto d = MAKE(SMSG_PET_DISMISS_SOUND); d.writeUInt32(9096); d.writeFloat(-8913.5f); d.writeFloat(554.25f); d.writeFloat(93.0f);
        int32_t m = 0; float x = 0, y = 0, z = 0;
        CHECK(parsePetDismissSound(d, m, x, y, z)); CHECK(m == 9096 && x == -8913.5f && y == 554.25f && z == 93.0f);
        END(d, SMSG_PET_DISMISS_SOUND);
    }
    {   // 4.1920 SMSG_ADDON_INFO - WorldSession::SendAddonsInfo: per listed addon State, UsePublicKeyOrCRC
        // [usepk [256-byte key], uint32 0], uint8 0; then uint32 banned count, rows of id, 2 x 16-byte MD5, timestamp, 1
        auto p = MAKE(SMSG_ADDON_INFO);
        p.writeUInt8(2); p.writeUInt8(1); p.writeUInt8(0); p.writeUInt32(0); p.writeUInt8(0);   // a standard-CRC addon
        p.writeUInt8(2); p.writeUInt8(1); p.writeUInt8(1); for (int i = 0; i < 256; ++i) p.writeUInt8(uint8_t(i));
        p.writeUInt32(0); p.writeUInt8(0);                                                        // a wrong CRC: the key
        p.writeUInt32(1); p.writeUInt32(7); for (int i = 0; i < 32; ++i) p.writeUInt8(0xAB); p.writeUInt32(1234); p.writeUInt32(1);
        AddonInfoData d; CHECK(parseAddonInfo(p, 2, d));
        CHECK(d.addons.size() == 2 && d.addons[0].crcChecked && !d.addons[0].publicKeySent && d.addons[1].publicKeySent);
        CHECK(d.banned.size() == 1 && d.banned[0].id == 7 && d.banned[0].timestamp == 1234 && d.banned[0].banned == 1);
        END(p, SMSG_ADDON_INFO);
        auto e = MAKE(SMSG_ADDON_INFO); e.writeUInt32(0);   // no addon listed (this client's WotLK auth), none banned
        CHECK(parseAddonInfo(e, 0, d)); CHECK(d.addons.empty() && d.banned.empty()); END(e, SMSG_ADDON_INFO);
    }
    {   // 4.1918 SMSG_STANDSTATE_UPDATE - Unit::SetStandState: uint8 state; SMSG_LOOT_REMOVED -
        // Player::SendNotifyLootItemRemoved: uint8 loot slot
        auto p = MAKE(SMSG_STANDSTATE_UPDATE); p.writeUInt8(8);
        uint8_t v = 0; CHECK(parseU8Notice(p, v)); CHECK(v == 8); END(p, SMSG_STANDSTATE_UPDATE);
        auto l = MAKE(SMSG_LOOT_REMOVED); l.writeUInt8(3);
        CHECK(parseU8Notice(l, v)); CHECK(v == 3); END(l, SMSG_LOOT_REMOVED);
    }
    {   // 4.1918 SMSG_TRANSFER_PENDING - Player::TeleportTo: uint32 map [uint32 transport entry, uint32 old map]
        auto p = MAKE(SMSG_TRANSFER_PENDING); p.writeUInt32(571);
        TransferPendingData d; CHECK(parseTransferPending(p, d)); CHECK(d.mapId == 571 && !d.onTransport); END(p, SMSG_TRANSFER_PENDING);
        auto t = MAKE(SMSG_TRANSFER_PENDING); t.writeUInt32(1); t.writeUInt32(164871); t.writeUInt32(0);
        CHECK(parseTransferPending(t, d)); CHECK(d.onTransport && d.transportEntry == 164871 && d.transportMapId == 0);
        END(t, SMSG_TRANSFER_PENDING);
    }
    {   // 4.1918 SMSG_TRANSFER_ABORTED - Player::SendTransferAborted: uint32 map, uint8 reason, uint8 arg for 7 / 8 / 9 only
        auto p = MAKE(SMSG_TRANSFER_ABORTED); p.writeUInt32(631); p.writeUInt8(2);
        TransferAbortedData d; CHECK(parseTransferAborted(p, d)); CHECK(d.mapId == 631 && d.reason == 2 && !d.hasArg);
        END(p, SMSG_TRANSFER_ABORTED);
        auto a = MAKE(SMSG_TRANSFER_ABORTED); a.writeUInt32(631); a.writeUInt8(8); a.writeUInt8(1);
        CHECK(parseTransferAborted(a, d)); CHECK(d.hasArg && d.arg == 1); END(a, SMSG_TRANSFER_ABORTED);
        auto s = MAKE(SMSG_TRANSFER_ABORTED); s.writeUInt32(631); s.writeUInt8(9);
        CHECK(!parseTransferAborted(s, d));   // the unique message without its argument
    }
    {   // SMSG_BATTLEGROUND_PLAYER_JOINED / _LEFT - BattlegroundMgr::BuildPlayerJoined/LeftBattlegroundPacket: guid
        auto p = MAKE(SMSG_BATTLEGROUND_PLAYER_JOINED);
        p.writeUInt64(G1);
        uint64_t g = 0;
        CHECK(parseGuidNotice(p, g)); CHECK(g == G1); END(p, SMSG_BATTLEGROUND_PLAYER_JOINED);
        auto l = MAKE(SMSG_BATTLEGROUND_PLAYER_LEFT);
        l.writeUInt64(G3);
        CHECK(parseGuidNotice(l, g)); CHECK(g == G3); END(l, SMSG_BATTLEGROUND_PLAYER_LEFT);
    }
    {   // SMSG_CORPSE_RECLAIM_DELAY - Player::SendCorpseReclaimDelay: uint32 delay (ms)
        auto p = MAKE(SMSG_CORPSE_RECLAIM_DELAY);
        p.writeUInt32(30000);
        uint32_t v = 0;
        CHECK(parseUInt32Notice(p, v)); CHECK(v == 30000); END(p, SMSG_CORPSE_RECLAIM_DELAY);
    }
    {   // SMSG_BARBER_SHOP_RESULT - WorldSession::HandleAlterAppearance: uint32 (0 ok, 1 no money, 2 not seated)
        auto p = MAKE(SMSG_BARBER_SHOP_RESULT);
        p.writeUInt32(2);
        uint32_t v = 0;
        CHECK(parseUInt32Notice(p, v)); CHECK(v == 2); END(p, SMSG_BARBER_SHOP_RESULT);
    }
    {   // SMSG_CLIENTCACHE_VERSION - WorldSession::SendClientCacheVersion: uint32 version
        auto p = MAKE(SMSG_CLIENTCACHE_VERSION);
        p.writeUInt32(3);
        uint32_t v = 0;
        CHECK(parseUInt32Notice(p, v)); CHECK(v == 3); END(p, SMSG_CLIENTCACHE_VERSION);
    }
    {   // SMSG_EQUIPMENT_SET_USE_RESULT - WorldSession::HandleEquipmentSetUse: uint8 errorId (4 inventory full)
        auto p = MAKE(SMSG_EQUIPMENT_SET_USE_RESULT);
        p.writeUInt8(4);
        uint8_t v = 0;
        CHECK(parseUInt8Notice(p, v)); CHECK(v == 4); END(p, SMSG_EQUIPMENT_SET_USE_RESULT);
    }
    {   // SMSG_CHARACTER_LOGIN_FAILED - WorldSession::SendCharLoginFailed: uint8 reason
        auto p = MAKE(SMSG_CHARACTER_LOGIN_FAILED);
        p.writeUInt8(3);
        uint8_t v = 0;
        CHECK(parseUInt8Notice(p, v)); CHECK(v == 3); END(p, SMSG_CHARACTER_LOGIN_FAILED);
    }
    {   // SMSG_PVP_CREDIT - Player::RewardHonor: honor, victim_guid, victim_rank
        auto p = MAKE(SMSG_PVP_CREDIT);
        p.writeUInt32(87); p.writeUInt64(G1); p.writeUInt32(6);
        PvpCreditData d;
        CHECK(parsePvpCredit(p, d)); CHECK(d.honor == 87); CHECK(d.victimGuid == G1); CHECK(d.victimRank == 6);
        END(p, SMSG_PVP_CREDIT);
    }
}

static void battlegrounds() {
    {   // SMSG_BATTLEFIELD_STATUS STATUS_NONE - `<< uint32(QueueSlot) << uint64(0)` and nothing else
        auto p = MAKE(SMSG_BATTLEFIELD_STATUS);
        p.writeUInt32(1); p.writeUInt64(0);
        BattlefieldStatusData d; d.statusId = 3;
        CHECK(BattlefieldStatusPacket::parse(p, d, false, true));
        CHECK(d.queueSlot == 1); CHECK(d.statusId == 0); CHECK(d.bgTypeId == 0);
        END(p, SMSG_BATTLEFIELD_STATUS);
    }
    {   // STATUS_WAIT_QUEUE (1): uint32 average wait (Time1), uint32 time in queue (Time2)
        auto p = acBattlefieldStatusHead(0, 0, 2, 1);
        p.writeUInt32(90000); p.writeUInt32(12000);
        BattlefieldStatusData d;
        CHECK(BattlefieldStatusPacket::parse(p, d, false, true));
        CHECK(d.bgTypeId == 2); CHECK(d.minLevel == 71); CHECK(d.maxLevel == 79); CHECK(d.instanceId == 5);
        CHECK(!d.isRated); CHECK(d.statusId == 1); CHECK(d.avgWaitMs == 90000); CHECK(d.timeInQueueMs == 12000);
        END(p, SMSG_BATTLEFIELD_STATUS);
    }
    {   // STATUS_WAIT_JOIN (2): uint32 map id, uint64 0 ("3.3.5, unknown"), uint32 time to remove from queue
        auto p = acBattlefieldStatusHead(1, 3, 4, 2);
        p.writeUInt32(559); p.writeUInt64(0); p.writeUInt32(80000);
        BattlefieldStatusData d;
        CHECK(BattlefieldStatusPacket::parse(p, d, false, true));
        CHECK(d.queueSlot == 1); CHECK(d.arenaType == 3); CHECK(d.bgTypeId == 4); CHECK(d.isRated);
        CHECK(d.statusId == 2); CHECK(d.mapId == 559); CHECK(d.inviteTimeoutMs == 80000);
        END(p, SMSG_BATTLEFIELD_STATUS);
    }
    {   // STATUS_IN_PROGRESS (3): uint32 map id, uint64 0, uint32 auto-leave (Time1), uint32 elapsed (Time2),
        // uint8 arena faction (1 alliance). Before 4.1892 the last five bytes were left unread.
        auto p = acBattlefieldStatusHead(0, 0, 3, 3);
        p.writeUInt32(529); p.writeUInt64(0); p.writeUInt32(120000); p.writeUInt32(654321); p.writeUInt8(1);
        BattlefieldStatusData d;
        CHECK(BattlefieldStatusPacket::parse(p, d, false, true));
        CHECK(d.statusId == 3); CHECK(d.mapId == 529); CHECK(d.autoLeaveMs == 120000); CHECK(d.elapsedMs == 654321);
        CHECK(d.arenaFaction == 1); CHECK(d.inviteTimeoutMs == 0);
        END(p, SMSG_BATTLEFIELD_STATUS);
    }
    {   // STATUS_WAIT_LEAVE (4): the switch writes nothing after the status
        auto p = acBattlefieldStatusHead(2, 0, 7, 4);
        BattlefieldStatusData d;
        CHECK(BattlefieldStatusPacket::parse(p, d, false, true));
        CHECK(d.queueSlot == 2); CHECK(d.bgTypeId == 7); CHECK(d.statusId == 4);
        END(p, SMSG_BATTLEFIELD_STATUS);
    }
    {   // MSG_PVP_LOG_DATA, battleground still running - Battleground::BuildPvPLogDataPacket: uint8 0, uint8 0
        // (not ended), uint32 n, BattlegroundScore::AppendToPacket rows (guid, kb, hk, deaths, bonus honor, damage,
        // healing) each with BuildObjectivesBlock (BattlegroundWS: uint32 2, flag captures, flag returns)
        auto p = MAKE(MSG_PVP_LOG_DATA);
        p.writeUInt8(0); p.writeUInt8(0); p.writeUInt32(2);
        p.writeUInt64(G1); p.writeUInt32(4); p.writeUInt32(20); p.writeUInt32(3); p.writeUInt32(400);
        p.writeUInt32(150000); p.writeUInt32(2000); p.writeUInt32(2); p.writeUInt32(1); p.writeUInt32(2);
        p.writeUInt64(G3); p.writeUInt32(1); p.writeUInt32(9); p.writeUInt32(6); p.writeUInt32(100);
        p.writeUInt32(30000); p.writeUInt32(90000); p.writeUInt32(2); p.writeUInt32(0); p.writeUInt32(3);
        BgScoreboardData d;
        CHECK(parsePvpLogData(p, d));
        CHECK(!d.isArena); CHECK(!d.hasWinner); CHECK(d.players.size() == 2);
        if (d.players.size() == 2) {
            CHECK(d.players[0].guid == G1); CHECK(d.players[0].killingBlows == 4); CHECK(d.players[0].honorableKills == 20);
            CHECK(d.players[0].deaths == 3); CHECK(d.players[0].bonusHonor == 400); CHECK(d.players[0].damageDone == 150000);
            CHECK(d.players[0].healingDone == 2000); CHECK(!d.players[0].hasTeam);
            CHECK(d.players[0].bgStats.size() == 2); CHECK(d.players[1].bgStats.size() == 2);
            if (d.players[1].bgStats.size() == 2) CHECK(d.players[1].bgStats[1].second == 3);
        }
        END(p, MSG_PVP_LOG_DATA);
    }
    {   // MSG_PVP_LOG_DATA, arena ended - uint8 1, ArenaTeamScore::BuildRatingInfoBlock x2 (rating lost, rating won,
        // MMR), BuildTeamInfoBlock x2 (name), uint8 1 + winner, uint32 n, ArenaScore::AppendToPacket rows (guid, kb,
        // uint8 PvPTeamId, damage, healing) with ArenaScore::BuildObjectivesBlock (uint32 0)
        auto p = MAKE(MSG_PVP_LOG_DATA);
        p.writeUInt8(1);
        p.writeUInt32(12); p.writeUInt32(0); p.writeUInt32(1800);
        p.writeUInt32(0); p.writeUInt32(14); p.writeUInt32(1900);
        p.writeString("Losers"); p.writeString("Winners");
        p.writeUInt8(1); p.writeUInt8(1);
        p.writeUInt32(1);
        p.writeUInt64(G1); p.writeUInt32(2); p.writeUInt8(1); p.writeUInt32(80000); p.writeUInt32(500); p.writeUInt32(0);
        BgScoreboardData d;
        CHECK(parsePvpLogData(p, d));
        CHECK(d.isArena); CHECK(d.hasWinner); CHECK(d.winner == 1);
        CHECK(d.arenaTeams[0].ratingBefore == 12); CHECK(d.arenaTeams[0].matchmakerRating == 1800);
        CHECK(d.arenaTeams[1].newRating == 14); CHECK(d.arenaTeams[1].matchmakerRating == 1900);
        CHECK(d.arenaTeams[0].teamName == "Losers"); CHECK(d.arenaTeams[1].teamName == "Winners");
        CHECK(d.players.size() == 1);
        if (d.players.size() == 1) {
            CHECK(d.players[0].hasTeam); CHECK(d.players[0].team == 1); CHECK(d.players[0].killingBlows == 2);
            CHECK(d.players[0].damageDone == 80000); CHECK(d.players[0].healingDone == 500); CHECK(d.players[0].bgStats.empty());
        }
        END(p, MSG_PVP_LOG_DATA);
    }
}

// ---- Auth and character session (AC WorldSocket.cpp, CharacterHandler.cpp, CharacterPackets.cpp) ----

// 4.1925 SMSG_CHAR_ENUM - WorldSession::HandleCharEnum (uint8 count) + Player::BuildEnumData per character: guid,
// name, race, class, gender, skin, face, hair style, hair color, facial style, level, zone, map, x, y, z, guild id,
// character flags, customize flags, uint8 first login, pet display / level / family, then INVENTORY_SLOT_BAG_END (23) x
// (uint32 display, uint8 inventory type, uint32 enchant aura).
static void charEnum() {
    auto p = MAKE(SMSG_CHAR_ENUM);
    p.writeUInt8(1);
    p.writeUInt64(G1); p.writeString("Thrall"); p.writeUInt8(2); p.writeUInt8(7); p.writeUInt8(0);
    p.writeUInt8(3); p.writeUInt8(4); p.writeUInt8(5); p.writeUInt8(6); p.writeUInt8(1);    // skin face hair color, facial
    p.writeUInt8(80); p.writeUInt32(1637); p.writeUInt32(1);
    p.writeFloat(1633.5f); p.writeFloat(-4439.25f); p.writeFloat(15.75f);
    p.writeUInt32(42); p.writeUInt32(0x02000000); p.writeUInt32(0x00010000); p.writeUInt8(0);
    p.writeUInt32(1060); p.writeUInt32(80); p.writeUInt32(1);
    for (int slot = 0; slot < 23; ++slot) { p.writeUInt32(slot == 4 ? 46118u : 0u); p.writeUInt8(slot == 4 ? 5 : 0); p.writeUInt32(0); }
    CharEnumResponse r; CHECK(CharEnumParser::parse(p, r)); CHECK(r.characters.size() == 1);
    const auto& c = r.characters[0];
    CHECK(c.guid == G1 && c.name == "Thrall" && static_cast<int>(c.race) == 2 && static_cast<int>(c.characterClass) == 7);
    CHECK(c.appearanceBytes == (3u | 4u << 8 | 5u << 16 | 6u << 24) && c.facialFeatures == 1 && c.level == 80);
    CHECK(c.zoneId == 1637 && c.mapId == 1 && c.x == 1633.5f && c.y == -4439.25f && c.z == 15.75f && c.guildId == 42);
    CHECK(c.flags == 0x02000000 && c.customizeFlags == 0x00010000 && c.pet.displayModel == 1060 && c.pet.family == 1);
    CHECK(c.equipment.size() == 23 && c.equipment[4].displayModel == 46118 && c.equipment[4].inventoryType == 5);
    END(p, SMSG_CHAR_ENUM);
}

static void authSession() {
    {   // SMSG_AUTH_CHALLENGE - WorldSocket::SendAuthChallenge: uint32 1, uint32 auth seed, 32 random bytes
        auto p = MAKE(SMSG_AUTH_CHALLENGE);
        p.writeUInt32(1); p.writeUInt32(0xDEADBEEF);
        for (int i = 0; i < 32; ++i) p.writeUInt8(static_cast<uint8_t>(i));
        AuthChallengeData d;
        CHECK(AuthChallengeParser::parse(p, d));
        CHECK(d.unknown1 == 1); CHECK(d.serverSeed == 0xDEADBEEF);
        END(p, SMSG_AUTH_CHALLENGE);
    }
    {   // SMSG_CHAR_CREATE - WorldSession::HandleCharCreateOpcode / SendCharCreate: uint8 result
        auto p = MAKE(SMSG_CHAR_CREATE);
        p.writeUInt8(0x2F);   // CHAR_CREATE_SUCCESS
        CharCreateResponseData d;
        CHECK(CharCreateResponseParser::parse(p, d));
        CHECK(static_cast<uint8_t>(d.result) == 0x2F);
        END(p, SMSG_CHAR_CREATE);
    }
    {   // SMSG_LOGIN_VERIFY_WORLD - CharacterHandler.cpp HandlePlayerLoginFromDB: map, x, y, z, orientation
        auto p = MAKE(SMSG_LOGIN_VERIFY_WORLD);
        p.writeUInt32(571); p.writeFloat(5804.0f); p.writeFloat(624.0f); p.writeFloat(647.5f); p.writeFloat(1.6f);
        LoginVerifyWorldData d;
        CHECK(LoginVerifyWorldParser::parse(p, d));
        CHECK(d.mapId == 571); CHECK(d.x == 5804.0f); CHECK(d.z == 647.5f); CHECK(d.orientation == 1.6f);
        END(p, SMSG_LOGIN_VERIFY_WORLD);
    }
    {   // SMSG_LOGOUT_RESPONSE - WorldPackets::Character::LogoutResponse::Write: uint32 result, uint8 instant
        auto p = MAKE(SMSG_LOGOUT_RESPONSE);
        p.writeUInt32(0); p.writeUInt8(1);
        LogoutResponseData d;
        CHECK(LogoutResponseParser::parse(p, d));
        CHECK(d.result == 0); CHECK(d.instant == 1);
        END(p, SMSG_LOGOUT_RESPONSE);
    }
}

static void combatNotices() {
    {   // SMSG_ADD_RUNE_POWER - Player::AddRunePower: uint32 mask
        auto p = MAKE(SMSG_ADD_RUNE_POWER); p.writeUInt32(0x24);
        uint32_t m = 0; CHECK(parseAddRunePower(p, m)); CHECK(m == 0x24); END(p, SMSG_ADD_RUNE_POWER);
    }
    {   // SMSG_CLEAR_TARGET - Spell::EffectForceDeselect: data << m_caster->GetGUID()
        auto p = MAKE(SMSG_CLEAR_TARGET); p.writeUInt64(G2);
        uint64_t g = 0; CHECK(parseClearTarget(p, g)); CHECK(g == G2); END(p, SMSG_CLEAR_TARGET);
    }
    {   // SMSG_CONVERT_RUNE - Player::ConvertRune: uint8 index, uint8 newType
        auto p = MAKE(SMSG_CONVERT_RUNE); p.writeUInt8(4); p.writeUInt8(3);
        ConvertRuneData d; CHECK(parseConvertRune(p, d)); CHECK(d.index == 4); CHECK(d.type == 3); END(p, SMSG_CONVERT_RUNE);
    }
    {   // SMSG_RESYNC_RUNES - Player::ResyncRunes: uint32 count, count x { uint8 type, uint8 255 - cd*51 }
        auto p = MAKE(SMSG_RESYNC_RUNES); p.writeUInt32(6);
        for (int i = 0; i < 6; ++i) { p.writeUInt8(static_cast<uint8_t>(i / 2)); p.writeUInt8(static_cast<uint8_t>(255 - i * 51)); }
        ResyncRunesData d; CHECK(parseResyncRunes(p, d)); CHECK(d.runes.size() == 6);
        CHECK(d.runes[5].type == 2); CHECK(d.runes[5].elapsed == 0); CHECK(d.runes[0].elapsed == 255);
        END(p, SMSG_RESYNC_RUNES);
    }
    {   // SMSG_DESTRUCTIBLE_BUILDING_DAMAGE - GameObject::ModifyHealth: packed go, packed attacker,
        // packed player, uint32 -change, uint32 spellId
        auto p = MAKE(SMSG_DESTRUCTIBLE_BUILDING_DAMAGE);
        p.writePackedGuid(G2); p.writePackedGuid(G3); p.writePackedGuid(G1);
        p.writeUInt32(static_cast<uint32_t>(-(-1500))); p.writeUInt32(56350);
        DestructibleDamageData d; CHECK(parseDestructibleBuildingDamage(p, d));
        CHECK(d.building == G2); CHECK(d.attacker == G3); CHECK(d.owner == G1); CHECK(d.change == 1500); CHECK(d.spellId == 56350);
        END(p, SMSG_DESTRUCTIBLE_BUILDING_DAMAGE);
    }
    {   // SMSG_THREAT_UPDATE - ThreatManager::SendThreatListToClients(false): packed owner, uint32 count,
        // count x { packed victim, uint32 threat*100 }
        auto p = MAKE(SMSG_THREAT_UPDATE);
        p.writePackedGuid(G2); p.writeUInt32(2); p.writePackedGuid(G1); p.writeUInt32(12000); p.writePackedGuid(G3); p.writeUInt32(500);
        ThreatUpdateData d; CHECK(parseThreatUpdate(p, false, d));
        CHECK(d.unitGuid == G2); CHECK(d.rows.size() == 2); CHECK(d.rows[0].victimGuid == G1); CHECK(d.rows[1].threat == 500);
        END(p, SMSG_THREAT_UPDATE);
    }
    {   // SMSG_HIGHEST_THREAT_UPDATE - SendThreatListToClients(true): owner, the new victim, then the list
        auto p = MAKE(SMSG_HIGHEST_THREAT_UPDATE);
        p.writePackedGuid(G2); p.writePackedGuid(G1); p.writeUInt32(1); p.writePackedGuid(G1); p.writeUInt32(9900);
        ThreatUpdateData d; CHECK(parseThreatUpdate(p, true, d));
        CHECK(d.unitGuid == G2); CHECK(d.highestGuid == G1); CHECK(d.rows.size() == 1); CHECK(d.rows[0].threat == 9900);
        END(p, SMSG_HIGHEST_THREAT_UPDATE);
    }
    {   // SMSG_THREAT_REMOVE - ThreatManager::SendRemoveToClients: packed owner, packed victim
        auto p = MAKE(SMSG_THREAT_REMOVE); p.writePackedGuid(G2); p.writePackedGuid(G1);
        uint64_t u = 0, v = 0; CHECK(parseThreatRemove(p, u, v)); CHECK(u == G2); CHECK(v == G1); END(p, SMSG_THREAT_REMOVE);
    }
    {   // SMSG_ZONE_UNDER_ATTACK - Creature::SendZoneUnderAttackMessage: uint32 area
        auto p = MAKE(SMSG_ZONE_UNDER_ATTACK); p.writeUInt32(1519);
        uint32_t a = 0; CHECK(parseZoneUnderAttack(p, a)); CHECK(a == 1519); END(p, SMSG_ZONE_UNDER_ATTACK);
    }
    {   // SMSG_PLAY_SPELL_IMPACT - Unit::SendPlaySpellImpact: ObjectGuid guid, uint32 id
        auto p = MAKE(SMSG_PLAY_SPELL_IMPACT); p.writeUInt64(G2); p.writeUInt32(3045);
        uint64_t g = 0; uint32_t v = 0; CHECK(parsePlaySpellImpact(p, g, v)); CHECK(g == G2); CHECK(v == 3045);
        END(p, SMSG_PLAY_SPELL_IMPACT);
    }
    {   // SMSG_POWER_UPDATE - Unit::SetPower: GetPackGUID, uint8 power, uint32 val
        auto p = MAKE(SMSG_POWER_UPDATE); p.writePackedGuid(G1); p.writeUInt8(6); p.writeUInt32(850);
        PowerUpdateData d; CHECK(parsePowerUpdate(p, d)); CHECK(d.guid == G1); CHECK(d.power == 6); CHECK(d.value == 850);
        END(p, SMSG_POWER_UPDATE);
    }
    {   // SMSG_PROCRESIST - Unit::SendSpellDamageResist: GetGUID, target GetGUID, uint32 spellId, uint8 0
        auto p = MAKE(SMSG_PROCRESIST); p.writeUInt64(G1); p.writeUInt64(G2); p.writeUInt32(5782); p.writeUInt8(0);
        SpellTargetNoticeData d; CHECK(parseSpellTargetNotice(p, d));
        CHECK(d.caster == G1); CHECK(d.target == G2); CHECK(d.spellId == 5782); END(p, SMSG_PROCRESIST);
    }
    {   // SMSG_SPELLORDAMAGE_IMMUNE - Unit::SendSpellDamageImmune: GetGUID, target GetGUID, uint32 spellId, uint8 0
        auto p = MAKE(SMSG_SPELLORDAMAGE_IMMUNE); p.writeUInt64(G2); p.writeUInt64(G1); p.writeUInt32(642); p.writeUInt8(0);
        SpellTargetNoticeData d; CHECK(parseSpellTargetNotice(p, d));
        CHECK(d.caster == G2); CHECK(d.target == G1); CHECK(d.spellId == 642); END(p, SMSG_SPELLORDAMAGE_IMMUNE);
    }
    {   // SMSG_SPELLDAMAGESHIELD - Unit::DealDamageShieldDamage: victim GUID, caster GUID, uint32 spell,
        // uint32 damage, uint32 overkill, uint32 schoolMask
        auto p = MAKE(SMSG_SPELLDAMAGESHIELD);
        p.writeUInt64(G2); p.writeUInt64(G1); p.writeUInt32(467); p.writeUInt32(9); p.writeUInt32(0); p.writeUInt32(8);
        DamageShieldData d; CHECK(parseDamageShield(p, d));
        CHECK(d.victim == G2); CHECK(d.caster == G1); CHECK(d.spellId == 467); CHECK(d.damage == 9); CHECK(d.schoolMask == 8);
        END(p, SMSG_SPELLDAMAGESHIELD);
    }
    {   // SMSG_SPELLNONMELEEDAMAGELOG - Unit::SendSpellNonMeleeDamageLog: packed target, packed attacker, spell,
        // damage, overkill, uint8 school, absorb, resist, uint8 physicalLog, uint8 unused, blocked, HitInfo,
        // uint8(HitInfo & debug bits)
        auto p = MAKE(SMSG_SPELLNONMELEEDAMAGELOG);
        p.writePackedGuid(G2); p.writePackedGuid(G1); p.writeUInt32(133); p.writeUInt32(420); p.writeUInt32(0);
        p.writeUInt8(4); p.writeUInt32(10); p.writeUInt32(5); p.writeUInt8(0); p.writeUInt8(0); p.writeUInt32(0);
        p.writeUInt32(0x02); p.writeUInt8(0);
        SpellDamageLogData d; CHECK(SpellDamageLogParser::parse(p, d));
        CHECK(d.targetGuid == G2); CHECK(d.attackerGuid == G1); CHECK(d.spellId == 133); CHECK(d.damage == 420);
        CHECK(d.absorbed == 10); CHECK(d.resisted == 5); CHECK(d.isCrit);
        END(p, SMSG_SPELLNONMELEEDAMAGELOG);
    }
    {   // SMSG_SPELLHEALLOG - Unit::SendHealSpellLog: packed target, packed caster, spell, heal, overheal,
        // absorb, uint8 critical, uint8 0 (unused)
        auto p = MAKE(SMSG_SPELLHEALLOG);
        p.writePackedGuid(G1); p.writePackedGuid(G1); p.writeUInt32(2061); p.writeUInt32(900); p.writeUInt32(100);
        p.writeUInt32(0); p.writeUInt8(1); p.writeUInt8(0);
        SpellHealLogData d; CHECK(SpellHealLogParser::parse(p, d));
        CHECK(d.targetGuid == G1); CHECK(d.spellId == 2061); CHECK(d.heal == 900); CHECK(d.overheal == 100); CHECK(d.isCrit);
        END(p, SMSG_SPELLHEALLOG);
    }
    {   // SMSG_RESURRECT_REQUEST - Spell::SendResurrectRequest: GetGUID, uint32 name size + 1, name, uint8 0,
        // uint8 sickness (non-player caster), uint32 0 when the spell waives the reclaim delay
        auto p = MAKE(SMSG_RESURRECT_REQUEST);
        p.writeUInt64(G1); p.writeUInt32(7); p.writeString("Jaina"); p.writeUInt8(0); p.writeUInt8(0); p.writeUInt32(0);
        ResurrectRequestData d; CHECK(parseResurrectRequest(p, d));
        CHECK(d.caster == G1); CHECK(d.name == "Jaina"); CHECK(!d.sickness); CHECK(d.noTimer);
        END(p, SMSG_RESURRECT_REQUEST);
        auto q = MAKE(SMSG_RESURRECT_REQUEST);   // a spirit healer, the timer kept
        q.writeUInt64(G2); q.writeUInt32(1); q.writeString(""); q.writeUInt8(0); q.writeUInt8(1);
        ResurrectRequestData e; CHECK(parseResurrectRequest(q, e)); CHECK(e.sickness); CHECK(!e.noTimer);
        END(q, SMSG_RESURRECT_REQUEST);
    }
    {   // SMSG_SUMMON_REQUEST - Spell::EffectSummonPlayer: caster GetGUID, uint32 zone, uint32 delay ms
        auto p = MAKE(SMSG_SUMMON_REQUEST); p.writeUInt64(G1); p.writeUInt32(1637); p.writeUInt32(120000);
        SummonRequestData d; CHECK(parseSummonRequest(p, d));
        CHECK(d.summoner == G1); CHECK(d.zoneId == 1637); CHECK(d.timeoutMs == 120000); END(p, SMSG_SUMMON_REQUEST);
    }
    {   // SMSG_MIRRORIMAGE_DATA - WorldSession::HandleMirrorImageDataRequest: guid, uint32 displayId, uint8 race,
        // gender, class; a player creator: 5 x uint8 appearance, uint32 guildId, 11 x uint32 item display
        auto p = MAKE(SMSG_MIRRORIMAGE_DATA);
        p.writeUInt64(G2); p.writeUInt32(19723); p.writeUInt8(1); p.writeUInt8(1); p.writeUInt8(8);
        for (uint8_t b = 1; b <= 5; ++b) p.writeUInt8(b);
        p.writeUInt32(77);
        for (uint32_t i = 0; i < 11; ++i) p.writeUInt32(1000 + i);
        MirrorImageData d; CHECK(parseMirrorImageData(p, d));
        CHECK(d.guid == G2); CHECK(d.displayId == 19723); CHECK(d.cls == 8); CHECK(d.appearance[4] == 5);
        CHECK(d.guildId == 77); CHECK(d.itemDisplay[10] == 1010);
        END(p, SMSG_MIRRORIMAGE_DATA);
        auto q = MAKE(SMSG_MIRRORIMAGE_DATA);    // a creature creator: uint8 0 and thirteen uint32 0
        q.writeUInt64(G2); q.writeUInt32(11686); q.writeUInt8(0); q.writeUInt8(0); q.writeUInt8(1);
        q.writeUInt8(0); for (int i = 0; i < 13; ++i) q.writeUInt32(0);
        MirrorImageData e; CHECK(parseMirrorImageData(q, e)); CHECK(e.displayId == 11686);
        END(q, SMSG_MIRRORIMAGE_DATA);
    }
    {   // SMSG_PET_CAST_FAILED - Spell::SendPetCastResult -> WriteCastResultInfo: castCount, spell, result
        // (+ the result's ids: REQUIRES_SPELL_FOCUS 102 writes uint32 focus)
        auto p = MAKE(SMSG_PET_CAST_FAILED); p.writeUInt8(0); p.writeUInt32(17253); p.writeUInt8(102); p.writeUInt32(3);
        CastFailedData d; CHECK(CastFailedParser::parse(p, d));
        CHECK(d.spellId == 17253); CHECK(d.result == 102); CHECK(d.miscArg == 3); END(p, SMSG_PET_CAST_FAILED);
    }
    {   // SMSG_PET_ACTION_FEEDBACK - Unit::SendPetActionFeedback: uint8 msg
        auto p = MAKE(SMSG_PET_ACTION_FEEDBACK); p.writeUInt8(2);
        uint8_t v = 0; CHECK(parseU8Notice(p, v)); CHECK(v == 2); END(p, SMSG_PET_ACTION_FEEDBACK);
    }
    {   // SMSG_PET_TAME_FAILURE - Unit::SendTameFailure: uint8 result
        auto p = MAKE(SMSG_PET_TAME_FAILURE); p.writeUInt8(4);
        uint8_t v = 0; CHECK(parseU8Notice(p, v)); CHECK(v == 4); END(p, SMSG_PET_TAME_FAILURE);
    }
    {   // SMSG_PET_LEARNED_SPELL / SMSG_PET_UNLEARNED_SPELL - PetLearnedSpell / PetUnlearnedSpell::Write: uint32 SpellID
        auto p = MAKE(SMSG_PET_LEARNED_SPELL); p.writeUInt32(24604);
        uint32_t v = 0; CHECK(parseU32Notice(p, v)); CHECK(v == 24604); END(p, SMSG_PET_LEARNED_SPELL);
        auto q = MAKE(SMSG_PET_UNLEARNED_SPELL); q.writeUInt32(24604);
        CHECK(parseU32Notice(q, v)); CHECK(v == 24604); END(q, SMSG_PET_UNLEARNED_SPELL);
    }
}

static void groupNotices() {
    {   // SMSG_GROUP_INVITE - WorldSession::HandleGroupInviteOpcode: uint8 1 (0: already grouped), name,
        // uint32 0, uint8 0 (count), uint32 0
        auto p = MAKE(SMSG_GROUP_INVITE);
        p.writeUInt8(1); p.writeString("Thrall"); p.writeUInt32(0); p.writeUInt8(0); p.writeUInt32(0);
        GroupInviteResponseData d; CHECK(GroupInviteResponseParser::parse(p, d, true));
        CHECK(d.canAccept == 1); CHECK(d.inviterName == "Thrall"); END(p, SMSG_GROUP_INVITE);
    }
    {   // SMSG_GROUP_SET_LEADER - Group::ChangeLeader: data << slot->name
        auto p = MAKE(SMSG_GROUP_SET_LEADER); p.writeString("Jaina");
        std::string n; CHECK(parseStringNotice(p, n)); CHECK(n == "Jaina"); END(p, SMSG_GROUP_SET_LEADER);
    }
    {   // MSG_RAID_READY_CHECK_CONFIRM - HandleRaidReadyCheckOpcode / Group::OfflineReadyCheck: GetGUID, uint8 state
        auto p = MAKE(MSG_RAID_READY_CHECK_CONFIRM); p.writeUInt64(G1); p.writeUInt8(1);
        uint64_t g = 0; uint8_t v = 0; CHECK(parseGuidByteNotice(p, g, v)); CHECK(g == G1); CHECK(v == 1);
        END(p, MSG_RAID_READY_CHECK_CONFIRM);
    }
    {   // SMSG_RAID_GROUP_ONLY - Player::UpdateHomebindTime: uint32 m_HomebindTimer, uint32 1
        auto p = MAKE(SMSG_RAID_GROUP_ONLY); p.writeUInt32(60000); p.writeUInt32(1);
        uint32_t a = 0, b = 0; CHECK(parseU32PairNotice(p, a, b)); CHECK(a == 60000); CHECK(b == 1); END(p, SMSG_RAID_GROUP_ONLY);
    }
    {   // SMSG_INSTANCE_LOCK_WARNING_QUERY - InstanceMap::AddPlayerToMap: uint32 60000, uint32 completed mask, uint8 0
        auto p = MAKE(SMSG_INSTANCE_LOCK_WARNING_QUERY); p.writeUInt32(60000); p.writeUInt32(0x5); p.writeUInt8(0);
        InstanceLockWarningData d; CHECK(parseInstanceLockWarning(p, d));
        CHECK(d.timerMs == 60000); CHECK(d.completedMask == 5); END(p, SMSG_INSTANCE_LOCK_WARNING_QUERY);
    }
    {   // SMSG_INSTANCE_RESET - WorldPackets::Instance::InstanceReset::Write: MapId
        auto p = MAKE(SMSG_INSTANCE_RESET); p.writeUInt32(574);
        uint32_t m = 0; CHECK(parseU32Notice(p, m)); CHECK(m == 574); END(p, SMSG_INSTANCE_RESET);
    }
    {   // SMSG_INSTANCE_SAVE_CREATED - InstanceMap::PermBindAllPlayers / Player::BindToInstance: uint32 0
        auto p = MAKE(SMSG_INSTANCE_SAVE_CREATED); p.writeUInt32(0);
        uint32_t v = 1; CHECK(parseU32Notice(p, v)); CHECK(v == 0); END(p, SMSG_INSTANCE_SAVE_CREATED);
    }
    {   // SMSG_RAID_INSTANCE_INFO - Player::SendRaidInfo: uint32 count, count x { map, difficulty,
        // ObjectGuid instance, uint8 1, uint8 extended, uint32 seconds left }
        auto p = MAKE(SMSG_RAID_INSTANCE_INFO); p.writeUInt32(2);
        p.writeUInt32(533); p.writeUInt32(1); p.writeUInt64(0x1F40000000000007ull); p.writeUInt8(1); p.writeUInt8(0); p.writeUInt32(3600);
        p.writeUInt32(615); p.writeUInt32(0); p.writeUInt64(0x1F40000000000009ull); p.writeUInt8(1); p.writeUInt8(1); p.writeUInt32(90);
        std::vector<RaidInstanceInfoRow> rows; CHECK(parseRaidInstanceInfo(p, rows)); CHECK(rows.size() == 2);
        CHECK(rows[0].mapId == 533); CHECK(rows[0].secondsLeft == 3600); CHECK(rows[1].extended); CHECK(rows[1].secondsLeft == 90);
        END(p, SMSG_RAID_INSTANCE_INFO);
    }
    {   // SMSG_LFG_OFFER_CONTINUE - SendLfgOfferContinue: uint32 dungeonEntry
        auto p = MAKE(SMSG_LFG_OFFER_CONTINUE); p.writeUInt32(0x01000106);
        uint32_t v = 0; CHECK(parseU32Notice(p, v)); CHECK(v == 0x01000106u); END(p, SMSG_LFG_OFFER_CONTINUE);
    }
    {   // SMSG_LFG_TELEPORT_DENIED - SendLfgTeleportError: uint32 err
        auto p = MAKE(SMSG_LFG_TELEPORT_DENIED); p.writeUInt32(4);
        uint32_t v = 0; CHECK(parseU32Notice(p, v)); CHECK(v == 4); END(p, SMSG_LFG_TELEPORT_DENIED);
    }
    {   // SMSG_LFG_UPDATE_SEARCH - SendLfgUpdateSearch: uint8 update
        auto p = MAKE(SMSG_LFG_UPDATE_SEARCH); p.writeUInt8(1);
        uint8_t v = 0; CHECK(parseU8Notice(p, v)); CHECK(v == 1); END(p, SMSG_LFG_UPDATE_SEARCH);
    }
    {   // SMSG_LFG_ROLE_CHOSEN - SendLfgRoleChosen: guid, uint8 roles > 0, uint32 roles
        auto p = MAKE(SMSG_LFG_ROLE_CHOSEN); p.writeUInt64(G1); p.writeUInt8(1); p.writeUInt32(0x0A);
        LfgRoleChosenData d; CHECK(parseLfgRoleChosen(p, d));
        CHECK(d.guid == G1); CHECK(d.ready); CHECK(d.roles == 0x0A); END(p, SMSG_LFG_ROLE_CHOSEN);
    }
    {   // SMSG_LOOT_START_ROLL - Group::SendLootStartRoll: item guid, map, slot, itemid, suffix, property, count,
        // countdown, uint8 vote mask
        auto p = MAKE(SMSG_LOOT_START_ROLL);
        p.writeUInt64(G2); p.writeUInt32(36); p.writeUInt32(2); p.writeUInt32(1491); p.writeUInt32(0); p.writeUInt32(7);
        p.writeUInt32(1); p.writeUInt32(60000); p.writeUInt8(0x0F);
        LootStartRollData d; CHECK(parseLootStartRoll(p, d));
        CHECK(d.guid == G2); CHECK(d.mapId == 36); CHECK(d.slot == 2); CHECK(d.itemId == 1491); CHECK(d.randomPropertyId == 7);
        CHECK(d.count == 1); CHECK(d.countdownMs == 60000); CHECK(d.voteMask == 0x0F); END(p, SMSG_LOOT_START_ROLL);
    }
    {   // SMSG_LOOT_ROLL - Group::SendLootRoll: item guid, slot, player guid, itemid, suffix, property,
        // uint8 rollNumber, uint8 rollType, uint8 autoPass
        auto p = MAKE(SMSG_LOOT_ROLL);
        p.writeUInt64(G2); p.writeUInt32(2); p.writeUInt64(G1); p.writeUInt32(1491); p.writeUInt32(0); p.writeUInt32(7);
        p.writeUInt8(87); p.writeUInt8(1); p.writeUInt8(0);
        LootRollData d; CHECK(parseLootRoll(p, d));
        CHECK(d.player == G1); CHECK(d.itemId == 1491); CHECK(d.rollNumber == 87); CHECK(d.rollType == 1); END(p, SMSG_LOOT_ROLL);
    }
    {   // SMSG_LOOT_ROLL_WON - Group::SendLootRollWon: item guid, slot, itemid, suffix, property, winner guid,
        // uint8 rollNumber, uint8 rollType
        auto p = MAKE(SMSG_LOOT_ROLL_WON);
        p.writeUInt64(G2); p.writeUInt32(2); p.writeUInt32(1491); p.writeUInt32(0); p.writeUInt32(7); p.writeUInt64(G1);
        p.writeUInt8(87); p.writeUInt8(2);
        LootRollWonData d; CHECK(parseLootRollWon(p, d));
        CHECK(d.winner == G1); CHECK(d.randomPropertyId == 7); CHECK(d.rollType == 2); END(p, SMSG_LOOT_ROLL_WON);
    }
    {   // SMSG_LOOT_ALL_PASSED - Group::SendLootAllPassed: item guid, slot, itemid, property, suffix
        auto p = MAKE(SMSG_LOOT_ALL_PASSED);
        p.writeUInt64(G2); p.writeUInt32(2); p.writeUInt32(1491); p.writeUInt32(7); p.writeUInt32(12);
        LootAllPassedData d; CHECK(parseLootAllPassed(p, d));
        CHECK(d.itemId == 1491); CHECK(d.randomPropertyId == 7); CHECK(d.randomSuffix == 12); END(p, SMSG_LOOT_ALL_PASSED);
    }
    {   // SMSG_LOOT_MASTER_LIST - Group::MasterLoot: uint8 count, count x GetGUID
        auto p = MAKE(SMSG_LOOT_MASTER_LIST); p.writeUInt8(2); p.writeUInt64(G1); p.writeUInt64(G3);
        std::vector<uint64_t> v; CHECK(parseLootMasterList(p, v)); CHECK(v.size() == 2); CHECK(v[1] == G3);
        END(p, SMSG_LOOT_MASTER_LIST);
    }
}

// 4.1902 AuctionHouseHandler.cpp / AuctionHouseSearcher.cpp's server packets.
static void acAuctionInfo(network::Packet& p, uint32_t id, uint32_t entry) {   // AuctionEntry::BuildAuctionInfo
    p.writeUInt32(id); p.writeUInt32(entry);
    for (int i = 0; i < 7; ++i) { p.writeUInt32(i == 0 ? 2564 : 0); p.writeUInt32(i == 0 ? 3600 : 0); p.writeUInt32(i == 0 ? 1 : 0); }
    p.writeUInt32(uint32_t(-5)); p.writeUInt32(11); p.writeUInt32(4); p.writeUInt32(0); p.writeUInt32(0);
    p.writeUInt64(G1); p.writeUInt32(100); p.writeUInt32(105); p.writeUInt32(500); p.writeUInt32(86400000);
    p.writeUInt64(G1 + 1); p.writeUInt32(100);
}
static void auctionHouse() {
    {   // MSG_AUCTION_HELLO - SendAuctionHello: guid, uint32(ahEntry->houseId), uint8(1)
        auto p = MAKE(MSG_AUCTION_HELLO);
        p.writeUInt64(G1); p.writeUInt32(7); p.writeUInt8(1);
        AuctionHelloData d;
        CHECK(AuctionHelloParser::parse(p, d)); CHECK(d.auctioneerGuid == G1); CHECK(d.enabled == 1); END(p, MSG_AUCTION_HELLO);
    }
    {   // SMSG_AUCTION_COMMAND_RESULT - SendAuctionCommandResult: auctionId, Action, ErrorCode, and bidError only when
        // !ErrorCode && Action
        auto p = MAKE(SMSG_AUCTION_COMMAND_RESULT);
        p.writeUInt32(55); p.writeUInt32(2); p.writeUInt32(0); p.writeUInt32(0);
        AuctionCommandResult d;
        CHECK(AuctionCommandResultParser::parse(p, d)); CHECK(d.auctionId == 55 && d.action == 2 && d.errorCode == 0);
        END(p, SMSG_AUCTION_COMMAND_RESULT);
        auto q = MAKE(SMSG_AUCTION_COMMAND_RESULT);
        q.writeUInt32(55); q.writeUInt32(1); q.writeUInt32(10);
        CHECK(AuctionCommandResultParser::parse(q, d)); CHECK(d.errorCode == 10); END(q, SMSG_AUCTION_COMMAND_RESULT);
    }
    // SMSG_AUCTION_LIST_RESULT / SMSG_AUCTION_OWNER_LIST_RESULT / SMSG_AUCTION_BIDDER_LIST_RESULT - AuctionHouseSearcher:
    // count, BuildAuctionInfo per auction, totalCount, uint32(AUCTION_SEARCH_DELAY 300)
    const std::pair<LogicalOpcode, const char*> lists[] = {{Opcode::SMSG_AUCTION_LIST_RESULT, "SMSG_AUCTION_LIST_RESULT"},
        {Opcode::SMSG_AUCTION_OWNER_LIST_RESULT, "SMSG_AUCTION_OWNER_LIST_RESULT"},
        {Opcode::SMSG_AUCTION_BIDDER_LIST_RESULT, "SMSG_AUCTION_BIDDER_LIST_RESULT"}};
    for (const auto& [lop, name] : lists) {
        auto p = make(lop, name);
        p.writeUInt32(2); acAuctionInfo(p, 41, 2589); acAuctionInfo(p, 42, 2592); p.writeUInt32(9); p.writeUInt32(300);
        AuctionListResult d;
        CHECK(AuctionListResultParser::parse(p, d, 7)); CHECK(d.auctions.size() == 2);
        CHECK(d.auctions[0].auctionId == 41 && d.auctions[0].itemEntry == 2589 && d.auctions[0].enchantId == 2564);
        CHECK(d.auctions[1].randomPropertyId == -5 && d.auctions[1].suffixFactor == 11 && d.auctions[1].stackCount == 4);
        CHECK(d.auctions[1].ownerGuid == G1 && d.auctions[1].startBid == 100 && d.auctions[1].minBidIncrement == 105);
        CHECK(d.auctions[1].buyoutPrice == 500 && d.auctions[1].timeLeftMs == 86400000 && d.auctions[1].bidderGuid == G1 + 1);
        CHECK(d.auctions[1].currentBid == 100 && d.totalCount == 9 && d.searchDelay == 300);
        end(p, name);
    }
    {   // SMSG_AUCTION_OWNER_NOTIFICATION - SendAuctionOwnerNotification: Id, bid, uint32 0, uint64 0, item_template,
        // uint32 0, float 0
        auto p = MAKE(SMSG_AUCTION_OWNER_NOTIFICATION);
        p.writeUInt32(55); p.writeUInt32(700); p.writeUInt32(0); p.writeUInt64(0); p.writeUInt32(2589); p.writeUInt32(0);
        p.writeFloat(0);
        AuctionOwnerNotificationData d;
        CHECK(parseAuctionOwnerNotification(p, d)); CHECK(d.auctionId == 55 && d.bid == 700 && d.itemEntry == 2589);
        END(p, SMSG_AUCTION_OWNER_NOTIFICATION);
    }
    {   // SMSG_AUCTION_BIDDER_NOTIFICATION - SendAuctionBidderNotification: location, auctionId, bidder, bidSum, diff,
        // item_template, uint32 0
        auto p = MAKE(SMSG_AUCTION_BIDDER_NOTIFICATION);
        p.writeUInt32(7); p.writeUInt32(55); p.writeUInt64(G1); p.writeUInt32(800); p.writeUInt32(100); p.writeUInt32(2589);
        p.writeUInt32(0);
        AuctionBidderNotificationData d;
        CHECK(parseAuctionBidderNotification(p, d)); CHECK(d.location == 7 && d.auctionId == 55 && d.bidder == G1);
        CHECK(d.bidSum == 800 && d.diff == 100 && d.itemEntry == 2589 && d.randomProperty == 0);
        END(p, SMSG_AUCTION_BIDDER_NOTIFICATION);
    }
}

// 4.1902 ItemHandler.cpp and Player.cpp's item and mail notices.
static void itemMailNotices() {
    {   // SMSG_ITEM_NAME_QUERY_RESPONSE - HandleItemNameQueryOpcode: uint32(itemid), Name, uint32(InventoryType)
        auto p = MAKE(SMSG_ITEM_NAME_QUERY_RESPONSE);
        p.writeUInt32(6948); p.writeString("Hearthstone"); p.writeUInt32(0);
        ItemNameQueryData d;
        CHECK(parseItemNameQueryResponse(p, d)); CHECK(d.itemId == 6948 && d.name == "Hearthstone" && d.inventoryType == 0);
        END(p, SMSG_ITEM_NAME_QUERY_RESPONSE);
    }
    {   // SMSG_ITEM_REFUND_INFO_RESPONSE - Player::SendRefundInfo: guid, paid money, honor, arena, 5 x (item, count),
        // uint32(0), played time since the purchase
        auto p = MAKE(SMSG_ITEM_REFUND_INFO_RESPONSE);
        p.writeUInt64(G1); p.writeUInt32(1000); p.writeUInt32(200); p.writeUInt32(30);
        for (uint32_t i = 0; i < 5; ++i) { p.writeUInt32(i == 1 ? 29434 : 0); p.writeUInt32(i == 1 ? 15 : 0); }
        p.writeUInt32(0); p.writeUInt32(1800);
        ItemRefundData d;
        CHECK(parseItemRefundInfoResponse(p, d)); CHECK(d.itemGuid == G1 && d.money == 1000 && d.honor == 200 && d.arena == 30);
        CHECK(d.items[1].first == 29434 && d.items[1].second == 15 && d.playedSincePurchase == 1800);
        END(p, SMSG_ITEM_REFUND_INFO_RESPONSE);
    }
    {   // SMSG_ITEM_REFUND_RESULT - Player::RefundItem: guid, uint32(0) and the refunded costs; or guid, uint32(10)
        auto p = MAKE(SMSG_ITEM_REFUND_RESULT);
        p.writeUInt64(G1); p.writeUInt32(0); p.writeUInt32(1000); p.writeUInt32(200); p.writeUInt32(30);
        for (uint32_t i = 0; i < 5; ++i) { p.writeUInt32(i == 0 ? 29434 : 0); p.writeUInt32(i == 0 ? 15 : 0); }
        ItemRefundData d;
        CHECK(parseItemRefundResult(p, d)); CHECK(d.result == 0 && d.money == 1000 && d.items[0].first == 29434);
        END(p, SMSG_ITEM_REFUND_RESULT);
        auto q = MAKE(SMSG_ITEM_REFUND_RESULT);
        q.writeUInt64(G1); q.writeUInt32(10);
        CHECK(parseItemRefundResult(q, d)); CHECK(d.result == 10 && d.money == 0); END(q, SMSG_ITEM_REFUND_RESULT);
    }
    {   // SMSG_SEND_MAIL_RESULT - Player::SendMailResult: mailId, action, error, then equipError (MAIL_ERR_EQUIP_ERROR)
        // or item_guid, item_count (MAIL_ITEM_TAKEN)
        auto p = MAKE(SMSG_SEND_MAIL_RESULT);
        p.writeUInt32(9); p.writeUInt32(2); p.writeUInt32(0); p.writeUInt32(77); p.writeUInt32(3);
        SendMailResultData d;
        CHECK(parseSendMailResult(p, d)); CHECK(d.mailId == 9 && d.action == 2 && d.itemGuidLow == 77 && d.itemCount == 3);
        END(p, SMSG_SEND_MAIL_RESULT);
        auto q = MAKE(SMSG_SEND_MAIL_RESULT);
        q.writeUInt32(9); q.writeUInt32(2); q.writeUInt32(1); q.writeUInt32(50);
        CHECK(parseSendMailResult(q, d)); CHECK(d.error == 1 && d.equipError == 50 && d.itemCount == 0); END(q, SMSG_SEND_MAIL_RESULT);
        auto r = MAKE(SMSG_SEND_MAIL_RESULT);
        r.writeUInt32(0); r.writeUInt32(0); r.writeUInt32(0);
        CHECK(parseSendMailResult(r, d)); CHECK(d.action == 0 && d.error == 0); END(r, SMSG_SEND_MAIL_RESULT);
    }
    {   // SMSG_ITEM_TEXT_QUERY_RESPONSE - HandleItemTextQuery: uint8(0), itemGuid, GetText(); or uint8(1)
        auto p = MAKE(SMSG_ITEM_TEXT_QUERY_RESPONSE);
        p.writeUInt8(0); p.writeUInt64(G1); p.writeString("Dear friend");
        ItemTextQueryData d;
        CHECK(parseItemTextQueryResponse(p, d)); CHECK(d.hasText && d.itemGuid == G1 && d.text == "Dear friend");
        END(p, SMSG_ITEM_TEXT_QUERY_RESPONSE);
        auto q = MAKE(SMSG_ITEM_TEXT_QUERY_RESPONSE);
        q.writeUInt8(1);
        CHECK(parseItemTextQueryResponse(q, d)); CHECK(!d.hasText); END(q, SMSG_ITEM_TEXT_QUERY_RESPONSE);
    }
    {   // SMSG_RECEIVED_MAIL - Player::SendNewMail: (uint32) 0
        auto p = MAKE(SMSG_RECEIVED_MAIL);
        p.writeUInt32(0);
        uint32_t v = 1;
        CHECK(parseUInt32Notice(p, v)); CHECK(v == 0); END(p, SMSG_RECEIVED_MAIL);
    }
}

// 4.1903 AchievementMgr.cpp, TicketHandler.cpp and ReferAFriendHandler.cpp's notices.
static void acAchievementBlock(network::Packet& p) {   // AchievementMgr::BuildAllDataPacket
    p.writeUInt32(6); p.writeUInt32(0x0A1B2C3D);        // id, AppendPackedTime
    p.writeUInt32(1283); p.writeUInt32(0x0A1B2C3E);
    p.writeUInt32(uint32_t(-1));
    p.writeUInt32(111); p.writePackedGuid(5); p.writePackedGuid(G1); p.writeUInt32(0); p.writeUInt32(0x0A1B2C3F);
    p.writeUInt32(30); p.writeUInt32(30);
    p.writeUInt32(222); p.writePackedGuid(70000); p.writePackedGuid(G1); p.writeUInt32(0); p.writeUInt32(0x0A1B2C40);
    p.writeUInt32(40); p.writeUInt32(900);
    p.writeUInt32(uint32_t(-1));
}
static void checkAchievementBlock(const AchievementDataBlock& d) {
    CHECK(d.earned.size() == 2 && d.earned[0].first == 6 && d.earned[0].second == 0x0A1B2C3D && d.earned[1].first == 1283);
    CHECK(d.criteria.size() == 2 && d.criteria[0].criteriaId == 111 && d.criteria[0].counter == 5 && d.criteria[0].playerGuid == G1);
    CHECK(d.criteria[1].criteriaId == 222 && d.criteria[1].counter == 70000 && d.criteria[1].date == 0x0A1B2C40 &&
          d.criteria[1].timeElapsed == 40);
}
static void achievementsAndMisc() {
    {   // SMSG_ALL_ACHIEVEMENT_DATA - AchievementMgr::SendAllAchievementData: BuildAllDataPacket
        auto p = MAKE(SMSG_ALL_ACHIEVEMENT_DATA);
        acAchievementBlock(p);
        AchievementDataBlock d;
        CHECK(parseAllAchievementData(p, d)); checkAchievementBlock(d); END(p, SMSG_ALL_ACHIEVEMENT_DATA);
    }
    {   // SMSG_RESPOND_INSPECT_ACHIEVEMENTS - SendRespondInspectAchievements: GetPackGUID(), BuildAllDataPacket
        auto p = MAKE(SMSG_RESPOND_INSPECT_ACHIEVEMENTS);
        p.writePackedGuid(G1); acAchievementBlock(p);
        uint64_t inspected = 0; AchievementDataBlock d;
        CHECK(parseRespondInspectAchievements(p, inspected, d)); CHECK(inspected == G1); checkAchievementBlock(d);
        END(p, SMSG_RESPOND_INSPECT_ACHIEVEMENTS);
    }
    {   // SMSG_GMTICKET_DELETETICKET - HandleGMTicketDeleteOpcode: uint32(GMTICKET_RESPONSE_TICKET_DELETED = 9)
        auto p = MAKE(SMSG_GMTICKET_DELETETICKET);
        p.writeUInt32(9);
        uint32_t v = 0;
        CHECK(parseUInt32Notice(p, v)); CHECK(v == 9); END(p, SMSG_GMTICKET_DELETETICKET);
    }
    {   // SMSG_PROPOSE_LEVEL_GRANT - HandleGrantLevel: data2 << _player->GetPackGUID()
        auto p = MAKE(SMSG_PROPOSE_LEVEL_GRANT);
        p.writePackedGuid(G1);
        uint64_t g = 0;
        CHECK(parsePackedGuidNotice(p, g)); CHECK(g == G1); END(p, SMSG_PROPOSE_LEVEL_GRANT);
    }
}

// 4.1904 CharacterHandler.cpp SendCharCustomize / SendCharFactionChange.
static void characterChanges() {
    {   // SMSG_CHAR_CUSTOMIZE - uint8(result); success: Guid, Name, Gender, Skin, Face, HairStyle, HairColor, FacialHair
        auto p = MAKE(SMSG_CHAR_CUSTOMIZE);
        p.writeUInt8(0); p.writeUInt64(G1); p.writeString("Jaina");
        for (uint8_t v : {1, 2, 3, 4, 5, 6}) p.writeUInt8(v);
        CharChangeResultData d;
        CHECK(parseCharChangeResult(p, false, d)); CHECK(d.result == 0 && d.guid == G1 && d.name == "Jaina");
        CHECK(d.gender == 1 && d.skin == 2 && d.face == 3 && d.hairStyle == 4 && d.hairColor == 5 && d.facialHair == 6);
        END(p, SMSG_CHAR_CUSTOMIZE);
        auto q = MAKE(SMSG_CHAR_CUSTOMIZE);
        q.writeUInt8(0x32);                                    // CHAR_CREATE_ERROR: the result alone
        CHECK(parseCharChangeResult(q, false, d)); CHECK(d.result == 0x32 && d.guid == 0); END(q, SMSG_CHAR_CUSTOMIZE);
    }
    {   // SMSG_CHAR_FACTION_CHANGE - the same, then uint8(Race)
        auto p = MAKE(SMSG_CHAR_FACTION_CHANGE);
        p.writeUInt8(0); p.writeUInt64(G1); p.writeString("Jaina");
        for (uint8_t v : {1, 2, 3, 4, 5, 6, 2}) p.writeUInt8(v);
        CharChangeResultData d;
        CHECK(parseCharChangeResult(p, true, d)); CHECK(d.result == 0 && d.name == "Jaina" && d.facialHair == 6 && d.race == 2);
        END(p, SMSG_CHAR_FACTION_CHANGE);
    }
}

static void itemNotices() {
    {   // SMSG_ITEM_PUSH_RESULT - Player::SendNewItem: GetGUID, received, created, chat, uint8 bag slot, slot,
        // itemid, suffix factor, int32 property, count, count in inventory
        auto p = MAKE(SMSG_ITEM_PUSH_RESULT);
        p.writeUInt64(G1); p.writeUInt32(1); p.writeUInt32(0); p.writeUInt32(1); p.writeUInt8(255); p.writeUInt32(23);
        p.writeUInt32(6948); p.writeUInt32(0); p.writeUInt32(static_cast<uint32_t>(-5)); p.writeUInt32(1); p.writeUInt32(3);
        ItemPushResultData d; CHECK(parseItemPushResult(p, d));
        CHECK(d.playerGuid == G1); CHECK(d.bagSlot == 255); CHECK(d.slot == 23); CHECK(d.itemId == 6948);
        CHECK(d.randomPropertyId == -5); CHECK(d.count == 1); CHECK(d.countInInventory == 3); END(p, SMSG_ITEM_PUSH_RESULT);
    }
    {   // SMSG_SELL_ITEM - Player::SendSellError: vendor guid, item guid, [uint32 param if > 0], uint8 msg
        auto p = MAKE(SMSG_SELL_ITEM); p.writeUInt64(G2); p.writeUInt64(G3); p.writeUInt8(2);
        VendorResultData d; CHECK(parseSellItemResult(p, d)); CHECK(d.vendor == G2); CHECK(d.itemGuid == G3); CHECK(d.msg == 2);
        END(p, SMSG_SELL_ITEM);
        auto q = MAKE(SMSG_SELL_ITEM); q.writeUInt64(G2); q.writeUInt64(G3); q.writeUInt32(300); q.writeUInt8(4);
        CHECK(parseSellItemResult(q, d)); CHECK(d.param == 300); CHECK(d.msg == 4); END(q, SMSG_SELL_ITEM);
    }
    {   // SMSG_BUY_FAILED - Player::SendBuyError: vendor guid, uint32 item, [uint32 param if > 0], uint8 msg
        auto p = MAKE(SMSG_BUY_FAILED); p.writeUInt64(G2); p.writeUInt32(159); p.writeUInt8(2);
        VendorResultData d; CHECK(parseBuyFailed(p, d)); CHECK(d.item == 159); CHECK(d.msg == 2); END(p, SMSG_BUY_FAILED);
        auto q = MAKE(SMSG_BUY_FAILED); q.writeUInt64(G2); q.writeUInt32(159); q.writeUInt32(20); q.writeUInt8(6);
        CHECK(parseBuyFailed(q, d)); CHECK(d.param == 20); CHECK(d.msg == 6); END(q, SMSG_BUY_FAILED);
    }
    {   // SMSG_BUY_ITEM - Player::_StoreOrEquipNewItem: vendor guid, vendorslot + 1, int32 new count, uint32 count
        auto p = MAKE(SMSG_BUY_ITEM); p.writeUInt64(G2); p.writeUInt32(3); p.writeUInt32(0xFFFFFFFFu); p.writeUInt32(5);
        BuyItemData d; CHECK(parseBuyItem(p, d)); CHECK(d.vendorSlot == 3); CHECK(d.newCount == 0xFFFFFFFFu); CHECK(d.count == 5);
        END(p, SMSG_BUY_ITEM);
    }
    {   // SMSG_INVENTORY_CHANGE_FAILURE - Player::SendEquipError: uint8 msg, item1, item2, uint8 0, per-msg tail
        auto p = MAKE(SMSG_INVENTORY_CHANGE_FAILURE);
        p.writeUInt8(87); p.writeUInt64(G3); p.writeUInt64(0); p.writeUInt8(0); p.writeUInt32(70);
        InventoryChangeFailureData d; CHECK(parseInventoryChangeFailure(p, d));
        CHECK(d.msg == 87); CHECK(d.item1 == G3); CHECK(d.requiredLevel == 70); END(p, SMSG_INVENTORY_CHANGE_FAILURE);
        auto q = MAKE(SMSG_INVENTORY_CHANGE_FAILURE);   // EVENT_AUTOEQUIP_BIND_CONFIRM: guid, uint32 slot, guid
        q.writeUInt8(81); q.writeUInt64(0); q.writeUInt64(0); q.writeUInt8(0); q.writeUInt64(0); q.writeUInt32(0); q.writeUInt64(0);
        CHECK(parseInventoryChangeFailure(q, d)); CHECK(d.msg == 81); END(q, SMSG_INVENTORY_CHANGE_FAILURE);
        auto r = MAKE(SMSG_INVENTORY_CHANGE_FAILURE);   // ITEM_MAX_LIMIT_CATEGORY_EQUIPPED_EXCEEDED: uint32 category
        r.writeUInt8(89); r.writeUInt64(G3); r.writeUInt64(0); r.writeUInt8(0); r.writeUInt32(2);
        CHECK(parseInventoryChangeFailure(r, d)); CHECK(d.limitCategory == 2); END(r, SMSG_INVENTORY_CHANGE_FAILURE);
        auto e = MAKE(SMSG_INVENTORY_CHANGE_FAILURE);   // EQUIP_ERR_OK: the byte alone
        e.writeUInt8(0); CHECK(parseInventoryChangeFailure(e, d)); CHECK(d.msg == 0); END(e, SMSG_INVENTORY_CHANGE_FAILURE);
    }
    {   // SMSG_EQUIPMENT_SET_SAVED - Player::SetEquipmentSet: uint32 index, appendPackGUID(eqslot.Guid)
        auto p = MAKE(SMSG_EQUIPMENT_SET_SAVED); p.writeUInt32(2); p.writePackedGuid(0x1A);
        uint32_t i = 0; uint64_t g = 0; CHECK(parseEquipmentSetSaved(p, i, g)); CHECK(i == 2); CHECK(g == 0x1A);
        END(p, SMSG_EQUIPMENT_SET_SAVED);
    }
    {   // SMSG_LOOT_MONEY_NOTIFY - HandleLootMoneyOpcode: uint32 gold, uint8 (1: sole looter)
        auto p = MAKE(SMSG_LOOT_MONEY_NOTIFY); p.writeUInt32(1234); p.writeUInt8(1);
        uint32_t m = 0; uint8_t s1 = 0; CHECK(parseLootMoneyNotify(p, m, s1)); CHECK(m == 1234); CHECK(s1 == 1);
        END(p, SMSG_LOOT_MONEY_NOTIFY);
    }
    {   // SMSG_LOOT_RELEASE_RESPONSE - Player::SendLootRelease: data << guid << uint8(1)
        auto p = MAKE(SMSG_LOOT_RELEASE_RESPONSE); p.writeUInt64(G2); p.writeUInt8(1);
        uint64_t g = 0; uint8_t v = 0; CHECK(parseGuidByteNotice(p, g, v)); CHECK(g == G2); CHECK(v == 1);
        END(p, SMSG_LOOT_RELEASE_RESPONSE);
    }
    {   // SMSG_READ_ITEM_FAILED - HandleReadItem: data << pItem->GetGUID()
        auto p = MAKE(SMSG_READ_ITEM_FAILED); p.writeUInt64(G3);
        uint64_t g = 0; CHECK(parseGuidNotice(p, g)); CHECK(g == G3); END(p, SMSG_READ_ITEM_FAILED);
    }
    {   // SMSG_ITEM_TIME_UPDATE - Item::SendTimeUpdate: GetGUID, uint32 duration
        auto p = MAKE(SMSG_ITEM_TIME_UPDATE); p.writeUInt64(G3); p.writeUInt32(3600);
        uint64_t g = 0; uint32_t v = 0; CHECK(parseGuidU32Notice(p, g, v)); CHECK(g == G3); CHECK(v == 3600);
        END(p, SMSG_ITEM_TIME_UPDATE);
    }
    {   // SMSG_SOCKET_GEMS_RESULT - Item::SendUpdateSockets: GetGUID, uint32 x 4 (SOCK_ENCHANTMENT_SLOT..BONUS)
        auto p = MAKE(SMSG_SOCKET_GEMS_RESULT); p.writeUInt64(G3);
        for (uint32_t i = 0; i < 4; ++i) p.writeUInt32(3500 + i);
        SocketGemsResultData d; CHECK(parseSocketGemsResult(p, d)); CHECK(d.itemGuid == G3); CHECK(d.enchantIds[3] == 3503);
        END(p, SMSG_SOCKET_GEMS_RESULT);
    }
    {   // SMSG_SHOW_BANK - WorldPackets::Bank::ShowBank::Write: Banker
        auto p = MAKE(SMSG_SHOW_BANK); p.writeUInt64(G2);
        uint64_t g = 0; CHECK(parseGuidNotice(p, g)); CHECK(g == G2); END(p, SMSG_SHOW_BANK);
    }
    {   // SMSG_BUY_BANK_SLOT_RESULT - WorldPackets::Bank::BuyBankSlotResult::Write: uint32 Result
        auto p = MAKE(SMSG_BUY_BANK_SLOT_RESULT); p.writeUInt32(0);
        uint32_t v = 9; CHECK(parseU32Notice(p, v)); CHECK(v == 0); END(p, SMSG_BUY_BANK_SLOT_RESULT);
    }
}

// ---- SMSG_UPDATE_OBJECT, written the way AzerothCore 4e80596 writes it ----
// UpdateData::BuildPacket: uint32 block count (+1 for the out-of-range block), then UPDATETYPE_OUT_OF_RANGE_OBJECTS
// (uint8 4, uint32 n, n x packed guid) when any, then the blocks. Object::BuildCreateUpdateBlockForPlayer: uint8
// type, packed guid, uint8 typeId, BuildMovementUpdate, BuildValuesUpdate. BuildValuesUpdateBlockForPlayer: uint8 0,
// packed guid, BuildValuesUpdate. BuildMovementUpdateBlock: uint8 1, packed guid, BuildMovementUpdate.
enum : uint16_t {   // AC UpdateData.h ObjectUpdateFlags
    UF_SELF = 0x1, UF_TRANSPORT = 0x2, UF_HAS_TARGET = 0x4, UF_UNKNOWN = 0x8, UF_LOWGUID = 0x10, UF_LIVING = 0x20,
    UF_STATIONARY = 0x40, UF_VEHICLE = 0x80, UF_POSITION = 0x100, UF_ROTATION = 0x200,
};
// Object::BuildValuesUpdate: uint8 mask block count, the mask words, a uint32 per set bit in index order.
static void acValues(network::Packet& p, const std::vector<std::pair<uint16_t, uint32_t>>& fields, uint8_t blocks) {
    std::vector<uint32_t> mask(blocks, 0);
    for (const auto& f : fields) mask[f.first / 32] |= 1u << (f.first % 32);
    p.writeUInt8(blocks);
    for (uint32_t m : mask) p.writeUInt32(m);
    for (const auto& f : fields) p.writeUInt32(f.second);   // fields given in index order
}
static void f3(network::Packet& p, float a, float b, float c) { p.writeFloat(a); p.writeFloat(b); p.writeFloat(c); }

static void updateObject() {
    {   // Out-of-range block, then a unit CREATE_OBJECT with LIVING (Unit::BuildMovementPacket with ONTRANSPORT,
        // INTERPOLATED_MOVEMENT time2, SWIMMING pitch, FALLING jump, SPLINE_ELEVATION), the nine speeds,
        // UNKNOWN (uint32 0), LOWGUID (uint32 0xB for a unit), HAS_TARGET (victim packed guid), VEHICLE
        // (uint32 id, float orientation), then the values.
        auto p = MAKE(SMSG_UPDATE_OBJECT);
        p.writeUInt32(2);
        p.writeUInt8(4); p.writeUInt32(2); p.writePackedGuid(G3); p.writePackedGuid(0xF130000000000099ull);
        p.writeUInt8(2); p.writePackedGuid(G2); p.writeUInt8(3);
        p.writeUInt16(UF_LIVING | UF_UNKNOWN | UF_LOWGUID | UF_HAS_TARGET | UF_VEHICLE);
        const uint32_t mf = 0x200 | 0x200000 | 0x1000 | 0x04000000;   // ONTRANSPORT SWIMMING FALLING SPLINE_ELEVATION
        p.writeUInt32(mf); p.writeUInt16(0x400); p.writeUInt32(123456);
        f3(p, 100.f, 200.f, 30.f); p.writeFloat(1.5f);
        p.writePackedGuid(0x1FC0000000000011ull); f3(p, 1.f, 2.f, 3.f); p.writeFloat(0.5f); p.writeUInt32(777); p.writeUInt8(2);
        p.writeUInt32(888);                                       // transport time2
        p.writeFloat(0.25f);                                      // pitch
        p.writeUInt32(40);                                        // fall time
        p.writeFloat(-7.f); p.writeFloat(0.f); p.writeFloat(1.f); p.writeFloat(3.f);   // jump
        p.writeFloat(2.f);                                        // spline elevation
        for (float sp : {2.5f, 7.f, 4.5f, 4.722f, 2.5f, 7.f, 4.5f, 3.14159f, 3.14159f}) p.writeFloat(sp);
        p.writeUInt32(0);                                         // UPDATEFLAG_UNKNOWN
        p.writeUInt32(0x0000000B);                                // UPDATEFLAG_LOWGUID, TYPEID_UNIT
        p.writePackedGuid(G1);                                    // UPDATEFLAG_HAS_TARGET
        p.writeUInt32(312); p.writeFloat(0.5f);                   // UPDATEFLAG_VEHICLE
        acValues(p, {{0, 0x5678u}, {1, 0xF1300000u}, {2, 0x9u}, {34, 1000u}}, 5);
        UpdateObjectData d; CHECK(UpdateObjectParser::parse(p, d));
        CHECK(d.outOfRangeGuids.size() == 2); CHECK(d.outOfRangeGuids[0] == G3);
        CHECK(d.blocks.size() == 1);
        if (d.blocks.size() == 1) {
            const auto& b = d.blocks[0];
            CHECK(b.guid == G2); CHECK(b.objectType == ObjectType::UNIT); CHECK(b.onTransport);
            CHECK(b.transportGuid == 0x1FC0000000000011ull); CHECK(b.transportX == 1.f); CHECK(b.runSpeed == 7.f);
            CHECK(b.pitchRate == 3.14159f); CHECK(b.moveFlags == mf); CHECK(b.fields.size() == 4);
        }
        END(p, SMSG_UPDATE_OBJECT);
    }
    {   // A unit with SPLINE_ENABLED: Movement::PacketBuilder::WriteCreate - flags (FINAL_TARGET | ANIMATION),
        // ObjectGuid target, timePassed, duration, id, float 1, float 1, vertical acceleration, int32 effect
        // start, uint32 nodes, nodes x Vector3, uint8 mode, Vector3 final destination.
        auto p = MAKE(SMSG_UPDATE_OBJECT);
        p.writeUInt32(1);
        p.writeUInt8(2); p.writePackedGuid(G2); p.writeUInt8(3);
        p.writeUInt16(UF_LIVING);
        p.writeUInt32(0x08000000); p.writeUInt16(0); p.writeUInt32(1);
        f3(p, 100.f, 200.f, 30.f); p.writeFloat(0.f);
        p.writeUInt32(0);                                          // fall time
        for (int i = 0; i < 9; ++i) p.writeFloat(1.f);
        p.writeUInt32(0x00010000 | 0x00200000); p.writeUInt64(G1);
        p.writeUInt32(500); p.writeUInt32(3000); p.writeUInt32(42);
        p.writeFloat(1.f); p.writeFloat(1.f); p.writeFloat(0.f); p.writeUInt32(0);
        p.writeUInt32(3); f3(p, 100.f, 200.f, 30.f); f3(p, 105.f, 205.f, 30.f); f3(p, 110.f, 210.f, 31.f);
        p.writeUInt8(0); f3(p, 110.f, 210.f, 31.f);
        acValues(p, {{0, 0x5678u}}, 1);
        UpdateObjectData d; CHECK(UpdateObjectParser::parse(p, d)); CHECK(d.blocks.size() == 1);
        if (d.blocks.size() == 1) CHECK(d.blocks[0].fields.size() == 1);
        END(p, SMSG_UPDATE_OBJECT);
    }
    {   // A gameobject CREATE_OBJECT: POSITION (packed transport or uint8 0, x y z, offsets or x y z again, o,
        // float 0), LOWGUID (uint32 counter), TRANSPORT (uint32 path progress), ROTATION (int64 packed rotation).
        auto p = MAKE(SMSG_UPDATE_OBJECT);
        p.writeUInt32(1);
        p.writeUInt8(2); p.writePackedGuid(0xF110000000000321ull); p.writeUInt8(5);
        p.writeUInt16(UF_POSITION | UF_LOWGUID | UF_TRANSPORT | UF_ROTATION);
        p.writeUInt8(0); f3(p, 10.f, 20.f, 30.f); f3(p, 10.f, 20.f, 30.f); p.writeFloat(2.f); p.writeFloat(0.f);
        p.writeUInt32(0x321); p.writeUInt32(15000); p.writeUInt64(0x0000000000ABCDEFull);
        acValues(p, {{0, 0x321u}, {2, 0x21u}}, 1);
        UpdateObjectData d; CHECK(UpdateObjectParser::parse(p, d)); CHECK(d.blocks.size() == 1);
        if (d.blocks.size() == 1) { CHECK(d.blocks[0].x == 10.f); CHECK(d.blocks[0].orientation == 2.f); CHECK(!d.blocks[0].onTransport); }
        END(p, SMSG_UPDATE_OBJECT);
    }
    {   // A dynamic object CREATE_OBJECT: STATIONARY_POSITION (x y z o) and LOWGUID; then a VALUES block
        // (BuildValuesUpdateBlockForPlayer) and a MOVEMENT block (BuildMovementUpdateBlock, stationary).
        auto p = MAKE(SMSG_UPDATE_OBJECT);
        p.writeUInt32(3);
        p.writeUInt8(2); p.writePackedGuid(0xF100000000000777ull); p.writeUInt8(6);
        p.writeUInt16(UF_STATIONARY | UF_LOWGUID); f3(p, 1.f, 2.f, 3.f); p.writeFloat(4.f); p.writeUInt32(0x777);
        acValues(p, {{0, 0x777u}}, 1);
        p.writeUInt8(0); p.writePackedGuid(G2); acValues(p, {{23, 950u}, {64, 3u}}, 3);
        p.writeUInt8(1); p.writePackedGuid(0xF100000000000777ull); p.writeUInt16(UF_STATIONARY); f3(p, 5.f, 6.f, 7.f); p.writeFloat(0.f);
        UpdateObjectData d; CHECK(UpdateObjectParser::parse(p, d)); CHECK(d.blocks.size() == 3);
        if (d.blocks.size() == 3) {
            CHECK(d.blocks[0].z == 3.f); CHECK(d.blocks[1].updateType == UpdateType::VALUES);
            CHECK(d.blocks[1].fields.size() == 2); CHECK(d.blocks[2].updateType == UpdateType::MOVEMENT); CHECK(d.blocks[2].x == 5.f);
        }
        END(p, SMSG_UPDATE_OBJECT);
    }
    {   // The player's own CREATE_OBJECT2: LIVING | SELF | LOWGUID (uint32 0x2F for a player's own block);
        // standing still - no pitch, no jump, no elevation.
        auto p = MAKE(SMSG_UPDATE_OBJECT);
        p.writeUInt32(1);
        p.writeUInt8(3); p.writePackedGuid(G1); p.writeUInt8(4);
        p.writeUInt16(UF_LIVING | UF_SELF | UF_LOWGUID);
        p.writeUInt32(0); p.writeUInt16(0); p.writeUInt32(99); f3(p, -8949.95f, -132.49f, 83.53f); p.writeFloat(0.f);
        p.writeUInt32(0);
        for (int i = 0; i < 9; ++i) p.writeFloat(1.f);
        p.writeUInt32(0x0000002F);
        acValues(p, {{0, 0x1234u}, {2, 0x19u}, {1325, 7u}}, 42);
        UpdateObjectData d; CHECK(UpdateObjectParser::parse(p, d)); CHECK(d.blocks.size() == 1);
        if (d.blocks.size() == 1) { CHECK(d.blocks[0].objectType == ObjectType::PLAYER); CHECK(d.blocks[0].fields.size() == 3); }
        END(p, SMSG_UPDATE_OBJECT);
    }
}

static void worldSessionNotices() {
    {   // SMSG_EXPLORATION_EXPERIENCE - Player::SendExplorationExperience: uint32 Area, uint32 Experience
        auto p = MAKE(SMSG_EXPLORATION_EXPERIENCE); p.writeUInt32(12); p.writeUInt32(80);
        uint32_t a = 0, b = 0; CHECK(parseU32PairNotice(p, a, b)); CHECK(a == 12); CHECK(b == 80); END(p, SMSG_EXPLORATION_EXPERIENCE);
    }
    {   // SMSG_DEATH_RELEASE_LOC - Player::ResurrectPlayer: uint32(-1), float 0 x 3
        auto p = MAKE(SMSG_DEATH_RELEASE_LOC); p.writeUInt32(0xFFFFFFFFu); f3(p, 0.f, 0.f, 0.f);
        DeathReleaseLocData d; CHECK(parseDeathReleaseLoc(p, d)); CHECK(d.mapId == 0xFFFFFFFFu); END(p, SMSG_DEATH_RELEASE_LOC);
    }
    {   // SMSG_BREAK_TARGET - Unit::BreakTarget: GetPackGUID
        auto p = MAKE(SMSG_BREAK_TARGET); p.writePackedGuid(G2);
        uint64_t g = 0; CHECK(parsePackedGuidNotice(p, g)); CHECK(g == G2); END(p, SMSG_BREAK_TARGET);
    }
    {   // SMSG_PRE_RESURRECT - Player::BuildPlayerRepop: GetPackGUID
        auto p = MAKE(SMSG_PRE_RESURRECT); p.writePackedGuid(G1);
        uint64_t g = 0; CHECK(parsePackedGuidNotice(p, g)); CHECK(g == G1); END(p, SMSG_PRE_RESURRECT);
    }
    {   // SMSG_UPDATE_COMBO_POINTS - Unit::SendComboPoints: packGUID, uint8 m_comboPoints
        auto p = MAKE(SMSG_UPDATE_COMBO_POINTS); p.writePackedGuid(G2); p.writeUInt8(5);
        uint64_t g = 0; CHECK(parsePackedGuidNotice(p, g)); CHECK(g == G2); CHECK(p.readUInt8() == 5); END(p, SMSG_UPDATE_COMBO_POINTS);
    }
    {   // SMSG_SET_PROFICIENCY - Player::SendProficiency: uint8 itemClass, uint32 itemSubclassMask
        auto p = MAKE(SMSG_SET_PROFICIENCY); p.writeUInt8(2); p.writeUInt32(0x1A5);
        uint8_t c = 0; uint32_t m = 0; CHECK(parseU8U32Notice(p, c, m)); CHECK(c == 2); CHECK(m == 0x1A5); END(p, SMSG_SET_PROFICIENCY);
    }
    {   // SMSG_TRIGGER_CINEMATIC / SMSG_TRIGGER_MOVIE - Player::SendCinematicStart / SendMovieStart: uint32 id
        auto p = MAKE(SMSG_TRIGGER_CINEMATIC); p.writeUInt32(81);
        uint32_t v = 0; CHECK(parseU32Notice(p, v)); CHECK(v == 81); END(p, SMSG_TRIGGER_CINEMATIC);
        auto q = MAKE(SMSG_TRIGGER_MOVIE); q.writeUInt32(14);
        CHECK(parseU32Notice(q, v)); CHECK(v == 14); END(q, SMSG_TRIGGER_MOVIE);
    }
    {   // SMSG_RESET_FAILED_NOTIFY - WorldPackets::Instance::ResetFailedNotify::Write: MapId
        auto p = MAKE(SMSG_RESET_FAILED_NOTIFY); p.writeUInt32(189);
        uint32_t v = 0; CHECK(parseU32Notice(p, v)); CHECK(v == 189); END(p, SMSG_RESET_FAILED_NOTIFY);
    }
    {   // SMSG_GAMEOBJECT_DESPAWN_ANIM - WorldObject::SendObjectDeSpawnAnim: data << guid
        auto p = MAKE(SMSG_GAMEOBJECT_DESPAWN_ANIM); p.writeUInt64(0xF110000000000321ull);
        uint64_t g = 0; CHECK(parseGuidNotice(p, g)); CHECK(g == 0xF110000000000321ull); END(p, SMSG_GAMEOBJECT_DESPAWN_ANIM);
    }
    {   // SMSG_WEATHER - WorldPackets::Misc::Weather::Write: uint32 WeatherID, float Intensity, uint8 Abrupt
        auto p = MAKE(SMSG_WEATHER); p.writeUInt32(4); p.writeFloat(0.5f); p.writeUInt8(1);
        WeatherData d; CHECK(parseWeather(p, d)); CHECK(d.weatherId == 4); CHECK(d.intensity == 0.5f); CHECK(d.abrupt == 1);
        END(p, SMSG_WEATHER);
    }
    {   // SMSG_PLAY_SOUND / SMSG_PLAY_MUSIC - Playsound / PlayMusic::Write: SoundKitID
        auto p = MAKE(SMSG_PLAY_SOUND); p.writeUInt32(8960);
        uint32_t v = 0; CHECK(parseU32Notice(p, v)); CHECK(v == 8960); END(p, SMSG_PLAY_SOUND);
        auto q = MAKE(SMSG_PLAY_MUSIC); q.writeUInt32(11803);
        CHECK(parseU32Notice(q, v)); CHECK(v == 11803); END(q, SMSG_PLAY_MUSIC);
    }
    {   // SMSG_PLAY_OBJECT_SOUND - PlayObjectSound::Write: SoundKitID, SourceObjectGUID
        auto p = MAKE(SMSG_PLAY_OBJECT_SOUND); p.writeUInt32(8960); p.writeUInt64(G2);
        uint32_t v = 0; uint64_t g = 0; CHECK(parseU32GuidNotice(p, v, g)); CHECK(v == 8960); CHECK(g == G2);
        END(p, SMSG_PLAY_OBJECT_SOUND);
    }
    {   // SMSG_START_MIRROR_TIMER - StartMirrorTimer::Write: Timer, Value, MaxValue, int32 Scale, uint8 Paused, SpellID
        auto p = MAKE(SMSG_START_MIRROR_TIMER);
        p.writeUInt32(1); p.writeUInt32(180000); p.writeUInt32(180000); p.writeUInt32(static_cast<uint32_t>(-1)); p.writeUInt8(0); p.writeUInt32(0);
        StartMirrorTimerData d; CHECK(parseStartMirrorTimer(p, d)); CHECK(d.timer == 1); CHECK(d.scale == -1);
        END(p, SMSG_START_MIRROR_TIMER);
    }
    {   // SMSG_PAUSE_MIRROR_TIMER - PauseMirrorTimer::Write: Timer, uint8 Paused; SMSG_STOP_MIRROR_TIMER: Timer
        auto p = MAKE(SMSG_PAUSE_MIRROR_TIMER); p.writeUInt32(1); p.writeUInt8(1);
        uint32_t t1 = 0; uint8_t pz = 0; CHECK(parsePauseMirrorTimer(p, t1, pz)); CHECK(t1 == 1); CHECK(pz == 1);
        END(p, SMSG_PAUSE_MIRROR_TIMER);
        auto q = MAKE(SMSG_STOP_MIRROR_TIMER); q.writeUInt32(2);
        CHECK(parseU32Notice(q, t1)); CHECK(t1 == 2); END(q, SMSG_STOP_MIRROR_TIMER);
    }
    {   // SMSG_CROSSED_INEBRIATION_THRESHOLD - CrossedInebriationThreshold::Write: Guid, Threshold, ItemID
        auto p = MAKE(SMSG_CROSSED_INEBRIATION_THRESHOLD); p.writeUInt64(G1); p.writeUInt32(2); p.writeUInt32(2593);
        InebriationData d; CHECK(parseCrossedInebriation(p, d)); CHECK(d.guid == G1); CHECK(d.itemId == 2593);
        END(p, SMSG_CROSSED_INEBRIATION_THRESHOLD);
    }
    {   // SMSG_COMPLAIN_RESULT - WorldPackets::Misc::ComplainResult::Write: uint8 Unk
        auto p = MAKE(SMSG_COMPLAIN_RESULT); p.writeUInt8(0);
        uint8_t v = 9; CHECK(parseU8Notice(p, v)); CHECK(v == 0); END(p, SMSG_COMPLAIN_RESULT);
    }
    {   // SMSG_AI_REACTION - Creature::SendAIReaction: guid, uint32 reaction
        auto p = MAKE(SMSG_AI_REACTION); p.writeUInt64(G2); p.writeUInt32(2);
        uint64_t g = 0; uint32_t v = 0; CHECK(parseGuidU32Notice(p, g, v)); CHECK(g == G2); CHECK(v == 2); END(p, SMSG_AI_REACTION);
    }
    {   // SMSG_SET_PHASE_SHIFT - WorldSession::SendSetPhaseShift: uint32 PhaseShift
        auto p = MAKE(SMSG_SET_PHASE_SHIFT); p.writeUInt32(0x40);
        uint32_t v = 0; CHECK(parseU32Notice(p, v)); CHECK(v == 0x40); END(p, SMSG_SET_PHASE_SHIFT);
    }
    {   // SMSG_OVERRIDE_LIGHT - Map::SendZoneDynamicInfo: uint32 default light, uint32 override, uint32 fade
        auto p = MAKE(SMSG_OVERRIDE_LIGHT); p.writeUInt32(1); p.writeUInt32(2); p.writeUInt32(3000);
        uint32_t a = 0, b = 0, c = 0; CHECK(parseU32TripleNotice(p, a, b, c)); CHECK(b == 2); CHECK(c == 3000); END(p, SMSG_OVERRIDE_LIGHT);
    }
    {   // SMSG_SET_FACTION_VISIBLE - ReputationMgr::SendVisible: faction->ReputationListID
        auto p = MAKE(SMSG_SET_FACTION_VISIBLE); p.writeUInt32(47);
        uint32_t v = 0; CHECK(parseU32Notice(p, v)); CHECK(v == 47); END(p, SMSG_SET_FACTION_VISIBLE);
    }
}

static void worldSessionMore() {
    {   // SMSG_NEW_WORLD - Player::TeleportTo: uint32 mapid, PositionXYZOStream
        auto p = MAKE(SMSG_NEW_WORLD); p.writeUInt32(571); f3(p, 5804.f, 624.f, 647.f); p.writeFloat(1.6f);
        NewWorldData d; CHECK(parseNewWorld(p, d)); CHECK(d.mapId == 571); CHECK(d.o == 1.6f); END(p, SMSG_NEW_WORLD);
    }
    {   // SMSG_LEVELUP_INFO - LevelUpInfo::Write: Level, HealthDelta, 7 x PowerDelta, 5 x StatDelta
        auto p = MAKE(SMSG_LEVELUP_INFO); p.writeUInt32(12); p.writeUInt32(25);
        for (uint32_t i = 0; i < 7; ++i) p.writeUInt32(i == 0 ? 30 : 0);
        for (uint32_t i = 0; i < 5; ++i) p.writeUInt32(i + 1);
        LevelUpInfoData d; CHECK(parseLevelUpInfo(p, d));
        CHECK(d.level == 12); CHECK(d.healthDelta == 25); CHECK(d.powerDelta[0] == 30); CHECK(d.statDelta[4] == 5);
        END(p, SMSG_LEVELUP_INFO);
    }
    {   // SMSG_TUTORIAL_FLAGS - WorldSession::SendTutorialsData: 8 x uint32
        auto p = MAKE(SMSG_TUTORIAL_FLAGS); for (uint32_t i = 0; i < 8; ++i) p.writeUInt32(i * 3);
        std::array<uint32_t, 8> f{}; CHECK(parseTutorialFlags(p, f)); CHECK(f[7] == 21); END(p, SMSG_TUTORIAL_FLAGS);
    }
    {   // SMSG_WHOIS - WorldSession::HandleWhoisOpcode: data << msg
        auto p = MAKE(SMSG_WHOIS); p.writeString("Players with that name: 1");
        std::string m; CHECK(parseStringNotice(p, m)); CHECK(m == "Players with that name: 1"); END(p, SMSG_WHOIS);
    }
    {   // SMSG_GAMEOBJECT_PAGETEXT - GameObject::Use: data << GetGUID()
        auto p = MAKE(SMSG_GAMEOBJECT_PAGETEXT); p.writeUInt64(0xF110000000000321ull);
        uint64_t g = 0; CHECK(parseGuidNotice(p, g)); CHECK(g == 0xF110000000000321ull); END(p, SMSG_GAMEOBJECT_PAGETEXT);
    }
    {   // SMSG_COMPRESSED_UPDATE_OBJECT - EncryptableAndCompressiblePacket::CompressIfNeeded: uint32 size, then
        // the deflated SMSG_UPDATE_OBJECT body; the inflated body is a dynamic object's create block.
        network::Packet body(0);
        body.writeUInt32(1);
        body.writeUInt8(2); body.writePackedGuid(0xF100000000000777ull); body.writeUInt8(6);
        body.writeUInt16(UF_STATIONARY | UF_LOWGUID); f3(body, 1.f, 2.f, 3.f); body.writeFloat(4.f); body.writeUInt32(0x777);
        acValues(body, {{0, 0x777u}}, 1);
        const auto& raw = body.getData();
        uLongf zlen = compressBound(static_cast<uLong>(raw.size()));
        std::vector<uint8_t> z(zlen);
        CHECK(compress2(z.data(), &zlen, raw.data(), static_cast<uLong>(raw.size()), Z_DEFAULT_COMPRESSION) == Z_OK);
        auto p = MAKE(SMSG_COMPRESSED_UPDATE_OBJECT); p.writeUInt32(static_cast<uint32_t>(raw.size())); p.writeBytes(z.data(), zlen);
        std::vector<uint8_t> out; CHECK(inflateCompressedUpdate(p, out)); CHECK(out == raw);
        END(p, SMSG_COMPRESSED_UPDATE_OBJECT);
        network::Packet inner(wireOpcode(Opcode::SMSG_UPDATE_OBJECT), out);
        UpdateObjectData d; CHECK(UpdateObjectParser::parse(inner, d)); CHECK(d.blocks.size() == 1);
        CHECK(inner.getReadPos() == inner.getSize());
    }
    {   // SMSG_WHO - WorldSession::HandleWhoOpcode: displaycount, matchCount, per row name, guild, level, class,
        // race, uint8 gender, zone
        auto p = MAKE(SMSG_WHO); p.writeUInt32(2); p.writeUInt32(5);
        p.writeString("Thrall"); p.writeString("Horde"); p.writeUInt32(80); p.writeUInt32(7); p.writeUInt32(2); p.writeUInt8(0); p.writeUInt32(1637);
        p.writeString("Jaina"); p.writeString(""); p.writeUInt32(80); p.writeUInt32(8); p.writeUInt32(1); p.writeUInt8(1); p.writeUInt32(1519);
        WhoData d; CHECK(parseWho(p, d)); CHECK(d.displayCount == 2); CHECK(d.matchCount == 5); CHECK(d.rows.size() == 2);
        if (d.rows.size() == 2) { CHECK(d.rows[0].guild == "Horde"); CHECK(d.rows[1].gender == 1); CHECK(d.rows[1].zoneId == 1519); }
        END(p, SMSG_WHO);
    }
}

// ---- Warden, plaintext: what AzerothCore 4e80596 sends in SMSG_WARDEN_DATA and the client must answer in
// CMSG_WARDEN_DATA (warden_packets.cpp; the RC4 layer is WardenCrypto's) ----
static void warden() {
    ++checked;
    {   // SMSG_WARDEN_DATA WardenModuleUse - Warden::RequestModule: uint8 0, ModuleId[16], ModuleKey[16], uint32 Size
        std::vector<uint8_t> m{0};
        for (uint8_t i = 0; i < 16; ++i) m.push_back(static_cast<uint8_t>(0xA0 + i));
        for (uint8_t i = 0; i < 16; ++i) m.push_back(static_cast<uint8_t>(0x10 + i));
        m.push_back(0x34); m.push_back(0x12); m.push_back(0x01); m.push_back(0x00);
        WardenModuleUseData d; CHECK(parseWardenModuleUse(m, d));
        CHECK(d.moduleId[15] == 0xAF); CHECK(d.moduleKey[0] == 0x10); CHECK(d.size == 0x11234u);
        m[0] = 1; CHECK(!parseWardenModuleUse(m, d));
    }
    {   // SMSG_WARDEN_DATA WardenModuleTransfer - Warden::SendModuleToClient: uint8 1, uint16 DataSize, Data
        std::vector<uint8_t> m{1, 3, 0, 7, 8, 9};
        std::vector<uint8_t> chunk{1};
        CHECK(parseWardenModuleCache(m, chunk)); CHECK((chunk == std::vector<uint8_t>{1, 7, 8, 9}));
        std::vector<uint8_t> shortChunk{1, 4, 0, 7, 8, 9};
        CHECK(!parseWardenModuleCache(shortChunk, chunk));
    }
    {   // SMSG_WARDEN_DATA WardenHashRequest - WardenWin::RequestHash: uint8 5, Seed[16]
        std::vector<uint8_t> m{5};
        for (uint8_t i = 0; i < 16; ++i) m.push_back(i);
        std::array<uint8_t, 16> seed{}; CHECK(parseWardenHashRequest(m, seed)); CHECK(seed[15] == 15);
    }
    {   // CMSG_WARDEN_DATA answers - WorldSession::HandleWardenDataOpcode: `recvData >> opcode`, then
        // MODULE_MISSING (0) and MODULE_OK (1) read nothing more; HASH_RESULT (4) is the opcode and 20 bytes
        // that WardenWin::HandleHashResult compares with ClientKeySeedHash.
        CHECK((wardenModuleMissing() == std::vector<uint8_t>{0}));
        CHECK((wardenModuleOk() == std::vector<uint8_t>{1}));
        uint8_t reply[20]; for (uint8_t i = 0; i < 20; ++i) reply[i] = static_cast<uint8_t>(i * 7);
        auto h = wardenHashResult(reply);
        CHECK(h.size() == 21); CHECK(h[0] == 4); CHECK(h[20] == 133);
        auto p = wardenDataPacket(h);
        CHECK(p.getOpcode() == wireOpcode(Opcode::CMSG_WARDEN_DATA));
        CHECK(p.readUInt8() == 4);
        for (int i = 0; i < 20; ++i) CHECK(p.readUInt8() == reply[i]);
        END(p, CMSG_WARDEN_DATA);
    }
}

static void lfgLarger() {
    {   // SMSG_LFG_PLAYER_INFO - HandleLfgPlayerLockInfoRequestOpcode: uint8 random count, per dungeon { entry,
        // uint8 done, money, xp, 0, 0, uint8 items, items x { item, display, count } }, then
        // BuildPlayerLockDungeonBlock: uint32 n, n x { entry, status }
        auto p = MAKE(SMSG_LFG_PLAYER_INFO);
        p.writeUInt8(2);
        p.writeUInt32(0x06000105); p.writeUInt8(0); p.writeUInt32(14000); p.writeUInt32(9000); p.writeUInt32(0); p.writeUInt32(0);
        p.writeUInt8(1); p.writeUInt32(49426); p.writeUInt32(60000); p.writeUInt32(2);
        p.writeUInt32(0x06000106); p.writeUInt8(0); p.writeUInt32(0); p.writeUInt32(0); p.writeUInt32(0); p.writeUInt32(0); p.writeUInt8(0);
        p.writeUInt32(2); p.writeUInt32(0x01000044); p.writeUInt32(1); p.writeUInt32(0x0100004B); p.writeUInt32(2);
        LfgPlayerInfoData d; CHECK(parseLfgPlayerInfo(p, d));
        CHECK(d.rewards.size() == 2); CHECK(d.locks.size() == 2);
        if (d.rewards.size() == 2) { CHECK(d.rewards[0].items.size() == 1); CHECK(d.rewards[0].xp == 9000); CHECK(d.rewards[1].items.empty()); }
        END(p, SMSG_LFG_PLAYER_INFO);
    }
    {   // SMSG_UPDATE_INSTANCE_ENCOUNTER_UNIT - InstanceScript::SendEncounterUnit: uint32 type, then per type
        auto p = MAKE(SMSG_UPDATE_INSTANCE_ENCOUNTER_UNIT); p.writeUInt32(0); p.writePackedGuid(G2); p.writeUInt8(1);
        EncounterUnitData d; CHECK(parseEncounterUnit(p, d)); CHECK(d.type == 0); CHECK(d.guid == G2); CHECK(d.param1 == 1);
        END(p, SMSG_UPDATE_INSTANCE_ENCOUNTER_UNIT);
        auto q = MAKE(SMSG_UPDATE_INSTANCE_ENCOUNTER_UNIT); q.writeUInt32(5); q.writeUInt8(2); q.writeUInt8(7);
        CHECK(parseEncounterUnit(q, d)); CHECK(d.param2 == 7); END(q, SMSG_UPDATE_INSTANCE_ENCOUNTER_UNIT);
        auto r = MAKE(SMSG_UPDATE_INSTANCE_ENCOUNTER_UNIT); r.writeUInt32(3); r.writeUInt8(30);
        CHECK(parseEncounterUnit(r, d)); CHECK(d.param1 == 30); END(r, SMSG_UPDATE_INSTANCE_ENCOUNTER_UNIT);
        auto e = MAKE(SMSG_UPDATE_INSTANCE_ENCOUNTER_UNIT); e.writeUInt32(7);
        CHECK(parseEncounterUnit(e, d)); END(e, SMSG_UPDATE_INSTANCE_ENCOUNTER_UNIT);
    }
}

static void chatGuildPetitions() {
    {   // SMSG_FRIEND_STATUS - SocialMgr::SendFriendStatus: uint8 result, friend guid, ADDED_*: note,
        // ADDED_ONLINE / ONLINE: uint8 status, uint32 area, uint32 level, uint32 class
        auto p = MAKE(SMSG_FRIEND_STATUS); p.writeUInt8(6); p.writeUInt64(G1); p.writeString("tank");
        p.writeUInt8(1); p.writeUInt32(1519); p.writeUInt32(80); p.writeUInt32(1);
        FriendStatusData d; CHECK(FriendStatusParser::parse(p, d));
        CHECK(d.status == 6); CHECK(d.guid == G1); CHECK(d.note == "tank"); CHECK(d.areaId == 1519); END(p, SMSG_FRIEND_STATUS);
        auto q = MAKE(SMSG_FRIEND_STATUS); q.writeUInt8(3); q.writeUInt64(G1);   // FRIEND_OFFLINE: guid only
        CHECK(FriendStatusParser::parse(q, d)); END(q, SMSG_FRIEND_STATUS);
    }
    {   // SMSG_MOTD - MotdMgr::CreateWorldPacket: uint32 line count, the lines
        auto p = MAKE(SMSG_MOTD); p.writeUInt32(2); p.writeString("Welcome"); p.writeString("Have fun");
        MotdData d; CHECK(MotdParser::parse(p, d)); CHECK(d.lines.size() == 2); END(p, SMSG_MOTD);
    }
    {   // SMSG_NOTIFICATION - AutobroadcastMgr: data << localizedMessage
        auto p = MAKE(SMSG_NOTIFICATION); p.writeString("Server restart in 5 minutes");
        std::string m; CHECK(parseStringNotice(p, m)); CHECK(m == "Server restart in 5 minutes"); END(p, SMSG_NOTIFICATION);
    }
    {   // SMSG_PETITION_SHOWLIST - WorldSession::SendPetitionShowList: npc guid, uint8 count, count x { index,
        // entry, display, cost, unknown, required signs } (one guild charter, or the three arena charters)
        auto p = MAKE(SMSG_PETITION_SHOWLIST); p.writeUInt64(G2); p.writeUInt8(3);
        for (uint32_t i = 1; i <= 3; ++i) { p.writeUInt32(i); p.writeUInt32(23559 + i); p.writeUInt32(16161); p.writeUInt32(800000); p.writeUInt32(i + 1); p.writeUInt32(i + 1); }
        PetitionShowlistData d; CHECK(PetitionShowlistParser::parse(p, d)); CHECK(d.charters.size() == 3); END(p, SMSG_PETITION_SHOWLIST);
    }
    {   // SMSG_TURN_IN_PETITION_RESULTS - HandleTurnInPetitionOpcode: uint32 result
        auto p = MAKE(SMSG_TURN_IN_PETITION_RESULTS); p.writeUInt32(4);
        uint32_t r = 0; CHECK(TurnInPetitionResultsParser::parse(p, r)); CHECK(r == 4); END(p, SMSG_TURN_IN_PETITION_RESULTS);
    }
    {   // SMSG_PETITION_QUERY_RESPONSE - SendPetitionQueryOpcode (guild charter)
        auto p = MAKE(SMSG_PETITION_QUERY_RESPONSE);
        p.writeUInt32(9); p.writeUInt64(G1); p.writeString("Knights"); p.writeUInt8(0);
        p.writeUInt32(9); p.writeUInt32(9); p.writeUInt32(0);
        for (int i = 0; i < 4; ++i) p.writeUInt32(0);
        p.writeUInt16(0); for (int i = 0; i < 3; ++i) p.writeUInt32(0); for (int i = 0; i < 10; ++i) p.writeUInt8(0);
        p.writeUInt32(0); p.writeUInt32(0);
        PetitionQueryData d; CHECK(parsePetitionQueryResponse(p, d));
        CHECK(d.owner == G1); CHECK(d.name == "Knights"); CHECK(d.needed == 9); CHECK(d.arenaType == 0); CHECK(d.isArena == 0);
        END(p, SMSG_PETITION_QUERY_RESPONSE);
    }
    {   // SMSG_PETITION_SIGN_RESULTS - HandlePetitionSignOpcode: petition guid, player guid, uint32 result
        auto p = MAKE(SMSG_PETITION_SIGN_RESULTS); p.writeUInt64(G3); p.writeUInt64(G1); p.writeUInt32(0);
        PetitionSignResultData d; CHECK(parsePetitionSignResults(p, d)); CHECK(d.petition == G3); CHECK(d.player == G1);
        END(p, SMSG_PETITION_SIGN_RESULTS);
    }
    {   // MSG_QUERY_GUILD_BANK_TEXT reply - GuildBankTextQueryResult::Write: uint8 Tab, Text
        auto p = MAKE(MSG_QUERY_GUILD_BANK_TEXT); p.writeUInt8(2); p.writeString("Mats only");
        uint8_t t1 = 0; std::string txt; CHECK(parseGuildBankText(p, t1, txt)); CHECK(t1 == 2); CHECK(txt == "Mats only");
        END(p, MSG_QUERY_GUILD_BANK_TEXT);
    }
}

static void pvpQuestsAuth() {
    {   // SMSG_UPDATE_WORLD_STATE - WorldPackets::WorldState::UpdateWorldState::Write: int32 VariableID, int32 Value
        auto p = MAKE(SMSG_UPDATE_WORLD_STATE); p.writeUInt32(3191); p.writeUInt32(1);
        uint32_t a = 0, b = 0; CHECK(parseU32PairNotice(p, a, b)); CHECK(a == 3191); CHECK(b == 1); END(p, SMSG_UPDATE_WORLD_STATE);
    }
    {   // SMSG_WORLD_STATE_UI_TIMER_UPDATE - WorldPackets::Misc::UITime::Write: uint32 Time
        auto p = MAKE(SMSG_WORLD_STATE_UI_TIMER_UPDATE); p.writeUInt32(1700000000u);
        uint32_t v = 0; CHECK(parseU32Notice(p, v)); CHECK(v == 1700000000u); END(p, SMSG_WORLD_STATE_UI_TIMER_UPDATE);
    }
    {   // SMSG_BATTLEFIELD_MGR_ENTRY_INVITE - SendBfInvitePlayerToWar: battleId, zoneId, accept-by time
        auto p = MAKE(SMSG_BATTLEFIELD_MGR_ENTRY_INVITE); p.writeUInt32(1); p.writeUInt32(4197); p.writeUInt32(1700000060u);
        uint32_t a = 0, b = 0, c = 0; CHECK(parseU32TripleNotice(p, a, b, c)); CHECK(b == 4197); END(p, SMSG_BATTLEFIELD_MGR_ENTRY_INVITE);
    }
    {   // SMSG_BATTLEFIELD_MGR_QUEUE_INVITE - SendBfInvitePlayerToQueue: battleId, uint8 1
        auto p = MAKE(SMSG_BATTLEFIELD_MGR_QUEUE_INVITE); p.writeUInt32(1); p.writeUInt8(1);
        uint32_t a = 0; uint8_t f = 0; CHECK(parseU32U8Notice(p, a, f)); CHECK(f == 1); END(p, SMSG_BATTLEFIELD_MGR_QUEUE_INVITE);
    }
    {   // SMSG_BATTLEFIELD_MGR_ENTERED - SendBfEntered: battleId, uint8 1, uint8 1, uint8 AFK cleared
        auto p = MAKE(SMSG_BATTLEFIELD_MGR_ENTERED); p.writeUInt32(1); p.writeUInt8(1); p.writeUInt8(1); p.writeUInt8(0);
        U32ThreeBytesData d; CHECK(parseU32ThreeBytes(p, d)); CHECK(d.value == 1); END(p, SMSG_BATTLEFIELD_MGR_ENTERED);
    }
    {   // SMSG_BATTLEFIELD_MGR_EJECTED - SendBfLeaveMessage: battleId, uint8 reason, uint8 2, uint8 relocated
        auto p = MAKE(SMSG_BATTLEFIELD_MGR_EJECTED); p.writeUInt32(1); p.writeUInt8(4); p.writeUInt8(2); p.writeUInt8(0);
        U32ThreeBytesData d; CHECK(parseU32ThreeBytes(p, d)); CHECK(d.a == 4); CHECK(d.b == 2); END(p, SMSG_BATTLEFIELD_MGR_EJECTED);
    }
    {   // SMSG_ARENA_TEAM_INVITE - HandleArenaTeamInviteOpcode: inviter name, team name
        auto p = MAKE(SMSG_ARENA_TEAM_INVITE); p.writeString("Thrall"); p.writeString("Gladiators");
        std::string a, b; CHECK(parseTwoStrings(p, a, b)); CHECK(b == "Gladiators"); END(p, SMSG_ARENA_TEAM_INVITE);
    }
    {   // SMSG_ARENA_TEAM_EVENT - ArenaTeam::BroadcastEvent: uint8 event, uint8 strCount, strings, guid if given
        auto p = MAKE(SMSG_ARENA_TEAM_EVENT); p.writeUInt8(3); p.writeUInt8(2); p.writeString("Jaina"); p.writeString("Gladiators"); p.writeUInt64(G1);
        ArenaTeamEventData d; CHECK(parseArenaTeamEvent(p, d)); CHECK(d.event == 3); CHECK(d.strings.size() == 2); CHECK(d.guid == G1);
        END(p, SMSG_ARENA_TEAM_EVENT);
        auto q = MAKE(SMSG_ARENA_TEAM_EVENT); q.writeUInt8(8); q.writeUInt8(2); q.writeString("Thrall"); q.writeString("Gladiators");
        CHECK(parseArenaTeamEvent(q, d)); CHECK(d.guid == 0); END(q, SMSG_ARENA_TEAM_EVENT);
    }
    {   // SMSG_QUESTUPDATE_ADD_PVP_KILL - QuestUpdateAddPvPKill::Write: QuestId, CurrentCount, RequiredCount
        auto p = MAKE(SMSG_QUESTUPDATE_ADD_PVP_KILL); p.writeUInt32(11340); p.writeUInt32(3); p.writeUInt32(10);
        uint32_t a = 0, b = 0, c = 0; CHECK(parseU32TripleNotice(p, a, b, c)); CHECK(c == 10); END(p, SMSG_QUESTUPDATE_ADD_PVP_KILL);
    }
    {   // SMSG_BINDER_CONFIRM - Player::SetBindPoint: data << guid; SMSG_SHOW_MAILBOX - SendShowMailBox: guid
        auto p = MAKE(SMSG_BINDER_CONFIRM); p.writeUInt64(G2);
        uint64_t g = 0; CHECK(parseGuidNotice(p, g)); CHECK(g == G2); END(p, SMSG_BINDER_CONFIRM);
        auto q = MAKE(SMSG_SHOW_MAILBOX); q.writeUInt64(0xF110000000000321ull);
        CHECK(parseGuidNotice(q, g)); END(q, SMSG_SHOW_MAILBOX);
    }
    {   // SMSG_STABLE_RESULT - WorldSession::SendStableResult: uint8 res
        auto p = MAKE(SMSG_STABLE_RESULT); p.writeUInt8(8);
        uint8_t v = 0; CHECK(parseU8Notice(p, v)); CHECK(v == 8); END(p, SMSG_STABLE_RESULT);
    }
    {   // SMSG_TRAINER_BUY_SUCCEEDED / SMSG_TRAINER_BUY_FAILED - TrainerBuySucceeded / TrainerBuyFailed::Write
        auto p = MAKE(SMSG_TRAINER_BUY_SUCCEEDED); p.writeUInt64(G2); p.writeUInt32(2061);
        uint64_t g = 0; uint32_t s1 = 0, r = 0; CHECK(parseGuidU32Notice(p, g, s1)); CHECK(s1 == 2061); END(p, SMSG_TRAINER_BUY_SUCCEEDED);
        auto q = MAKE(SMSG_TRAINER_BUY_FAILED); q.writeUInt64(G2); q.writeUInt32(2061); q.writeUInt32(1);
        CHECK(parseTrainerBuyFailed(q, g, s1, r)); CHECK(r == 1); END(q, SMSG_TRAINER_BUY_FAILED);
    }
    {   // SMSG_LEARNED_DANCE_MOVES - WorldSession::HandlePlayerLoginFromDB: uint32 0, uint32 0
        auto p = MAKE(SMSG_LEARNED_DANCE_MOVES); p.writeUInt32(0); p.writeUInt32(0);
        uint32_t a = 1, b = 1; CHECK(parseU32PairNotice(p, a, b)); CHECK(a == 0); END(p, SMSG_LEARNED_DANCE_MOVES);
    }
}

// The cheat-check exchange: a request written the way WardenWin::RequestChecks writes it, read by the client's
// parser, and the client's answer read the way WardenWin::HandleData reads it.
static uint32_t acBuildChecksum(const uint8_t* data, size_t len) {   // Warden::BuildChecksum
    const auto h = auth::Crypto::sha1(std::vector<uint8_t>(data, data + len));
    uint32_t sum = 0;
    for (int i = 0; i < 5; ++i)
        sum ^= uint32_t(h[i * 4]) | (uint32_t(h[i * 4 + 1]) << 8) | (uint32_t(h[i * 4 + 2]) << 16) | (uint32_t(h[i * 4 + 3]) << 24);
    return sum;
}

static void wardenCheatChecks() {
    ++checked;
    const uint8_t x = 0x5A;   // _inputKey[0]
    const auto op = acWardenCheckOpcodes();
    enum : uint8_t { MEM = 0xF3, PAGE_A = 0xB2, MPQ = 0x98, LUA = 139, DRIVER = 0x71, TIMING = 0x57, MODULE = 0xD9 };
    std::vector<uint8_t> req{2};
    for (std::string s : {std::string("Interface\\FrameXML\\Bindings.xml"), std::string("CheckLua"), std::string("dbk64.sys")}) {
        req.push_back(static_cast<uint8_t>(s.size())); req.insert(req.end(), s.begin(), s.end());
    }
    req.push_back(0x00);
    req.push_back(TIMING ^ x);
    req.push_back(MEM ^ x); req.push_back(0); for (uint8_t b : {0x10, 0x20, 0x8C, 0x00}) req.push_back(b); req.push_back(4);
    req.push_back(PAGE_A ^ x); for (int i = 0; i < 24; ++i) req.push_back(uint8_t(i)); for (uint8_t b : {0, 0x10, 0x40, 0}) req.push_back(b); req.push_back(16);
    req.push_back(MPQ ^ x); req.push_back(1);
    req.push_back(LUA ^ x); req.push_back(2);
    req.push_back(DRIVER ^ x); for (int i = 0; i < 24; ++i) req.push_back(uint8_t(0x80 + i)); req.push_back(3);
    req.push_back(MODULE ^ x); for (int i = 0; i < 24; ++i) req.push_back(uint8_t(0xC0 + i));
    req.push_back(x);

    WardenCheatChecksRequest r;
    CHECK(parseWardenCheatChecksRequest(req, op, r));
    CHECK(r.strings.size() == 3); CHECK(r.xorByte == x); CHECK(r.checks.size() == 7);
    if (r.checks.size() == 7) {
        CHECK(r.checks[0].kind == WardenCheckKind::Timing); CHECK(r.checks[1].kind == WardenCheckKind::Mem);
        CHECK(r.checks[1].bodySize == 6); CHECK(req[r.checks[1].bodyOffset + 5] == 4);
        CHECK(r.checks[2].kind == WardenCheckKind::PageA); CHECK(r.checks[2].bodySize == 29);
        CHECK(r.checks[3].kind == WardenCheckKind::Mpq); CHECK(r.checks[4].kind == WardenCheckKind::Lua);
        CHECK(r.checks[5].kind == WardenCheckKind::Driver); CHECK(req[r.checks[5].bodyOffset + 24] == 3);
        CHECK(r.checks[6].kind == WardenCheckKind::Module);
        CHECK(r.checks[6].bodyOffset + r.checks[6].bodySize == req.size() - 1);
    }
    std::vector<uint8_t> shortReq(req.begin(), req.end() - 3); shortReq.push_back(x);
    CHECK(!parseWardenCheatChecksRequest(shortReq, op, r));   // a body cut short does not parse

    // The client's results, in check order: timing (1, ticks), MEM (0 + the 4 bytes), PAGE (0xE9 not found),
    // MPQ (0 + SHA1), LUA (1: no value), DRIVER (0xE9), MODULE (0xE9).
    std::vector<uint8_t> res{1, 0x10, 0x27, 0, 0};
    res.push_back(0); for (uint8_t b : {0xDE, 0xAD, 0xBE, 0xEF}) res.push_back(b);
    res.push_back(0xE9);
    res.push_back(0); for (int i = 0; i < 20; ++i) res.push_back(uint8_t(i * 3));
    res.push_back(1);
    res.push_back(0xE9);
    res.push_back(0xE9);
    auto p = wardenDataPacket(buildWardenCheatChecksResult(res));
    CHECK(p.getOpcode() == wireOpcode(Opcode::CMSG_WARDEN_DATA));
    // WardenWin::HandleData, after HandleWardenDataOpcode's `recvData >> opcode`:
    CHECK(p.readUInt8() == 2);
    const uint16_t length = p.readUInt16();
    const uint32_t checksum = p.readUInt32();
    CHECK(length == p.getSize() - p.getReadPos());
    CHECK(checksum == acBuildChecksum(p.getData().data() + p.getReadPos(), length));
    CHECK(p.readUInt8() != 0); (void)p.readUInt32();                        // TIMING_CHECK
    CHECK(p.readUInt8() == 0); for (int i = 0; i < 4; ++i) (void)p.readUInt8();   // MEM_CHECK, rd->Length bytes
    CHECK(p.readUInt8() == 0xE9);                                         // PAGE_CHECK_A
    CHECK(p.readUInt8() == 0); for (int i = 0; i < 20; ++i) (void)p.readUInt8();  // MPQ_CHECK
    const uint8_t lua = p.readUInt8(); if (lua == 0) { const uint8_t n = p.readUInt8(); for (uint8_t i = 0; i < n; ++i) (void)p.readUInt8(); }
    CHECK(p.readUInt8() == 0xE9);                                         // DRIVER_CHECK
    CHECK(p.readUInt8() == 0xE9);                                         // MODULE_CHECK
    END(p, CMSG_WARDEN_DATA);
}

static void questQuery() {
    // SMSG_QUEST_QUERY_RESPONSE - PlayerMenu::SendQuestQueryResponse, every field in its order
    auto p = MAKE(SMSG_QUEST_QUERY_RESPONSE);
    p.writeUInt32(783); p.writeUInt32(2); p.writeUInt32(1); p.writeUInt32(1); p.writeUInt32(12); p.writeUInt32(0);
    p.writeUInt32(0); p.writeUInt32(0); p.writeUInt32(0); p.writeUInt32(0); p.writeUInt32(0);   // suggested, rep x4
    p.writeUInt32(7); p.writeUInt32(5); p.writeUInt32(35); p.writeUInt32(120);              // next, xpId, money, money max
    p.writeUInt32(0); p.writeUInt32(0); p.writeUInt32(0); p.writeFloat(0.f);                 // spell, cast, honor, multiplier
    p.writeUInt32(0); p.writeUInt32(0x8); p.writeUInt32(0); p.writeUInt32(0); p.writeUInt32(0); p.writeUInt32(0); p.writeUInt32(0);
    for (int i = 0; i < 4; ++i) { p.writeUInt32(i == 0 ? 6070 : 0); p.writeUInt32(i == 0 ? 1 : 0); }
    for (int i = 0; i < 6; ++i) { p.writeUInt32(i < 2 ? 2000 + i : 0); p.writeUInt32(i < 2 ? 1 : 0); }
    for (int i = 0; i < 5; ++i) p.writeUInt32(i == 0 ? 72 : 0);
    for (int i = 0; i < 5; ++i) p.writeUInt32(i == 0 ? 3 : 0);
    for (int i = 0; i < 5; ++i) p.writeUInt32(0);
    p.writeUInt32(0); p.writeFloat(0.f); p.writeFloat(0.f); p.writeUInt32(0);
    p.writeString("A Threat Within"); p.writeString("Speak with Marshal McBride."); p.writeString("Details");
    p.writeString(""); p.writeString("Return to Marshal McBride.");
    p.writeUInt32(80u | 0x80000000u); p.writeUInt32(1); p.writeUInt32(0); p.writeUInt32(0);   // a gameobject objective
    p.writeUInt32(299); p.writeUInt32(8); p.writeUInt32(0); p.writeUInt32(0);
    for (int i = 0; i < 2; ++i) { p.writeUInt32(0); p.writeUInt32(0); p.writeUInt32(0); p.writeUInt32(0); }
    p.writeUInt32(750); p.writeUInt32(10); for (int i = 1; i < 6; ++i) { p.writeUInt32(0); p.writeUInt32(0); }
    p.writeString("Torch lit"); p.writeString(""); p.writeString(""); p.writeString("");
    QuestQueryData d; CHECK(parseQuestQueryResponse(p, d));
    CHECK(d.questId == 783); CHECK(d.level == 1); CHECK(d.zoneOrSort == 12); CHECK(d.xpId == 5); CHECK(d.rewardMoney == 35);
    CHECK(d.flags == 0x8); CHECK(d.rewardItem[0] == 6070); CHECK(d.choiceItem[1] == 2001); CHECK(d.factionId[0] == 72);
    CHECK(d.factionValue[0] == 3); CHECK(d.title == "A Threat Within"); CHECK(d.completedText == "Return to Marshal McBride.");
    CHECK(d.npcOrGo[0] == -80); CHECK(d.npcOrGo[1] == 299); CHECK(d.npcOrGoCount[1] == 8);
    CHECK(d.requiredItem[0] == 750); CHECK(d.requiredItemCount[0] == 10); CHECK(d.objectiveText[0] == "Torch lit");
    END(p, SMSG_QUEST_QUERY_RESPONSE);
    {   // the older offset-based reward reader on the same body agrees with the field-by-field read
        const auto r = QuestQueryRewardsParser::parse(p.getData(), 5);
        CHECK(r.valid); CHECK(r.rewardMoney == 35); CHECK(r.itemId[0] == 6070); CHECK(r.choiceItemId[1] == 2001);
        CHECK(r.xpId == 5); CHECK(r.factionId[0] == 72);
    }
}

static void npcTextAndPoi() {
    {   // SMSG_NPC_TEXT_UPDATE - HandleNpcTextQueryOpcode: textID, 8 x { float prob, text0, text1, uint32 lang,
        // 3 x { uint32 delay, uint32 emote } }
        auto p = MAKE(SMSG_NPC_TEXT_UPDATE); p.writeUInt32(68);
        for (int i = 0; i < 8; ++i) {
            p.writeFloat(i == 0 ? 1.f : 0.f); p.writeString(i == 0 ? "Greetings, $N." : ""); p.writeString("");
            p.writeUInt32(0); for (int e = 0; e < 6; ++e) p.writeUInt32(i == 0 && e == 1 ? 1 : 0);
        }
        NpcTextData d; CHECK(parseNpcText(p, d)); CHECK(d.textId == 68); CHECK(d.options.size() == 8);
        if (!d.options.empty()) { CHECK(d.options[0].text0 == "Greetings, $N."); CHECK(d.options[0].emotes[1] == 1); }
        END(p, SMSG_NPC_TEXT_UPDATE);
    }
    {   // SMSG_QUEST_POI_QUERY_RESPONSE - HandleQuestPOIQuery: count, per quest { id, POI count, per POI { id, int32
        // objective, map, area, floor, unk3, unk4, point count, points } }
        auto p = MAKE(SMSG_QUEST_POI_QUERY_RESPONSE); p.writeUInt32(2);
        p.writeUInt32(783); p.writeUInt32(1);
        p.writeUInt32(0); p.writeUInt32(static_cast<uint32_t>(-1)); p.writeUInt32(0); p.writeUInt32(12); p.writeUInt32(0);
        p.writeUInt32(0); p.writeUInt32(0); p.writeUInt32(2);
        p.writeUInt32(static_cast<uint32_t>(-8949)); p.writeUInt32(static_cast<uint32_t>(-132)); p.writeUInt32(static_cast<uint32_t>(-8940)); p.writeUInt32(static_cast<uint32_t>(-130));
        p.writeUInt32(7); p.writeUInt32(0);   // a quest without POIs
        std::vector<QuestPoiQuestData> d; CHECK(parseQuestPoiQueryResponse(p, d)); CHECK(d.size() == 2);
        if (d.size() == 2) {
            CHECK(d[0].pois.size() == 1); CHECK(d[1].pois.empty());
            if (!d[0].pois.empty()) { CHECK(d[0].pois[0].objectiveIndex == -1); CHECK(d[0].pois[0].points.size() == 2); CHECK(d[0].pois[0].points[1].y == -130); }
        }
        END(p, SMSG_QUEST_POI_QUERY_RESPONSE);
    }
}

static void chatChannels() {
    // SMSG_CHANNEL_NOTIFY - Channel::MakeNotifyPacket + each Channel::Make* body
    auto head = [](uint8_t notice) { auto p = MAKE(SMSG_CHANNEL_NOTIFY); p.writeUInt8(notice); p.writeString("Trade - City"); return p; };
    for (uint8_t n : {0, 1, 7, 8, 13, 14, 15, 16, 23, 24, 34, 35}) {   // MakeJoined ... MakeVoiceOff: one guid
        auto p = head(n); p.writeUInt64(G1);
        ChannelNoticeData d; CHECK(parseChannelNotify(p, d)); CHECK(d.notice == n); CHECK(d.channel == "Trade - City"); CHECK(d.guid == G1);
        END(p, SMSG_CHANNEL_NOTIFY);
    }
    {   auto p = head(2); p.writeUInt8(0x18); p.writeUInt32(2); p.writeUInt32(0);   // MakeYouJoined: flags, id, 0
        ChannelNoticeData d; CHECK(parseChannelNotify(p, d)); CHECK(d.flags == 0x18); CHECK(d.channelId == 2); END(p, SMSG_CHANNEL_NOTIFY);
    }
    {   auto p = head(3); p.writeUInt32(2); p.writeUInt8(1);                         // MakeYouLeft: id, constant
        ChannelNoticeData d; CHECK(parseChannelNotify(p, d)); CHECK(d.channelId == 2); CHECK(d.constant == 1); END(p, SMSG_CHANNEL_NOTIFY);
    }
    for (uint8_t n : {9, 11, 22, 29, 30}) {                                       // a player name
        auto p = head(n); p.writeString("Leeroyjenkins");
        ChannelNoticeData d; CHECK(parseChannelNotify(p, d)); CHECK(d.name == "Leeroyjenkins"); END(p, SMSG_CHANNEL_NOTIFY);
    }
    {   auto p = head(12); p.writeUInt64(G1); p.writeUInt8(0); p.writeUInt8(2);       // MakeModeChange
        ChannelNoticeData d; CHECK(parseChannelNotify(p, d)); CHECK(d.newFlags == 2); END(p, SMSG_CHANNEL_NOTIFY);
    }
    for (uint8_t n : {18, 20, 21}) {                                              // kicked / banned / unbanned
        auto p = head(n); p.writeUInt64(G3); p.writeUInt64(G1);
        ChannelNoticeData d; CHECK(parseChannelNotify(p, d)); CHECK(d.guid == G3); CHECK(d.guid2 == G1); END(p, SMSG_CHANNEL_NOTIFY);
    }
    for (uint8_t n : {4, 5, 6, 10, 17, 19, 25, 26, 27, 28, 31, 32, 33}) {        // the bare notices
        auto p = head(n);
        ChannelNoticeData d; CHECK(parseChannelNotify(p, d)); END(p, SMSG_CHANNEL_NOTIFY);
    }
    {   // SMSG_CHANNEL_MEMBER_COUNT - HandleGetChannelMemberCount: name, uint8 flags, uint32 count
        auto p = MAKE(SMSG_CHANNEL_MEMBER_COUNT); p.writeString("General - Elwynn Forest"); p.writeUInt8(0x18); p.writeUInt32(42);
        std::string c; uint8_t f = 0; uint32_t n = 0; CHECK(parseChannelMemberCount(p, c, f, n)); CHECK(n == 42); END(p, SMSG_CHANNEL_MEMBER_COUNT);
    }
}

// 4.1909 SMSG_RAID_INSTANCE_MESSAGE - Player::SendRaidReset, and the FrameXML events the client raises from notices.
static void raidInstanceMessage() {
    {   auto p = MAKE(SMSG_RAID_INSTANCE_MESSAGE); p.writeUInt32(4); p.writeUInt32(631); p.writeUInt32(1); p.writeUInt32(86400);
        p.writeUInt8(1); p.writeUInt8(0);   // RAID_INSTANCE_WELCOME: bind->perm, bind->extended
        RaidInstanceMessageData d; CHECK(parseRaidInstanceMessage(p, d)); CHECK(d.type == 4 && d.mapId == 631 && d.difficulty == 1);
        CHECK(d.seconds == 86400 && d.locked == 1 && d.extended == 0); END(p, SMSG_RAID_INSTANCE_MESSAGE);
        const auto e = raidInstanceWelcomeEvent("Icecrown Citadel", d.seconds, d.locked, d.extended);
        CHECK(e.name == "RAID_INSTANCE_WELCOME" && e.args == std::vector<std::string>({"Icecrown Citadel", "86400", "1", "0"}));
    }
    for (uint32_t type : {1u, 2u, 3u}) {   // the warnings carry no bytes after the seconds
        auto p = MAKE(SMSG_RAID_INSTANCE_MESSAGE); p.writeUInt32(type); p.writeUInt32(631); p.writeUInt32(0); p.writeUInt32(600);
        RaidInstanceMessageData d; CHECK(parseRaidInstanceMessage(p, d)); CHECK(d.seconds == 600 && !d.locked); END(p, SMSG_RAID_INSTANCE_MESSAGE);
    }
    {   auto p = MAKE(SMSG_RAID_INSTANCE_MESSAGE); p.writeUInt32(4); p.writeUInt32(631); p.writeUInt32(0); p.writeUInt32(1);
        RaidInstanceMessageData d; CHECK(!parseRaidInstanceMessage(p, d));   // a welcome without its two bytes
    }
    CHECK(titleChangeEvent(false, "Kingslayer Hero").name == "NEW_TITLE_EARNED" && titleChangeEvent(true, "x").name == "OLD_TITLE_LOST");
    CHECK(arenaTeamInviteEvent("Hero", "Team").args == std::vector<std::string>({"Hero", "Team"}));
    CHECK(channelInviteEvent("Secret", "Hero").args == std::vector<std::string>({"Secret", "Hero"}));
    CHECK(channelPasswordEvent("Secret").name == "CHANNEL_PASSWORD_REQUEST");
}

// P20 the last two server packets the census found unread.
static void timeSkippedAndProjectile() {
    {   // MSG_MOVE_TIME_SKIPPED - MovementHandler.cpp HandleMoveTimeSkippedOpcode: guid.WriteAsPacked() << timeSkipped
        auto p = MAKE(MSG_MOVE_TIME_SKIPPED); p.writePackedGuid(G2); p.writeUInt32(1500);
        uint64_t guid = 0; uint32_t skipped = 0;
        CHECK(parseMoveTimeSkipped(p, guid, skipped)); CHECK(guid == G2 && skipped == 1500); END(p, MSG_MOVE_TIME_SKIPPED);
    }
    {   // SMSG_SET_PROJECTILE_POSITION - SpellHandler.cpp HandleUpdateProjectilePosition: casterGuid << uint8(castCount)
        // << float(x) << float(y) << float(z)
        auto p = MAKE(SMSG_SET_PROJECTILE_POSITION); p.writeUInt64(G2); p.writeUInt8(7);
        p.writeFloat(5100.5f); p.writeFloat(2840.25f); p.writeFloat(409.75f);
        ProjectilePositionData d; CHECK(parseSetProjectilePosition(p, d));
        CHECK(d.caster == G2 && d.castCount == 7 && d.x == 5100.5f && d.y == 2840.25f && d.z == 409.75f);
        END(p, SMSG_SET_PROJECTILE_POSITION);
        auto s = MAKE(SMSG_SET_PROJECTILE_POSITION); s.writeUInt64(G2); s.writeUInt8(7); s.writeFloat(1.0f);
        CHECK(!parseSetProjectilePosition(s, d));   // short: nothing is taken
    }
}

int main(int argc, char** argv) {
    if (argc != 2) { std::fprintf(stderr, "usage: %s opcodes.json\n", argv[0]); return 2; }
    OpcodeTable table;
    if (!table.loadFromJson(argv[1])) { std::fprintf(stderr, "cannot load %s\n", argv[1]); return 2; }
    setActiveOpcodeTable(&table);
    calendar();
    raidInstanceMessage();
    timeSkippedAndProjectile();
    achievements();
    combatSpells();
    groupsLfg();
    guild();
    dungeonFinder();
    spellsAndSession();
    movement();
    worldSessionQueries();
    questsGossip();
    arenaTeams();
    questNotifications();
    oneFieldNotices();
    battlegrounds();
    authSession();
    charEnum();
    combatNotices();
    groupNotices();
    itemNotices();
    auctionHouse();
    itemMailNotices();
    achievementsAndMisc();
    characterChanges();
    updateObject();
    worldSessionNotices();
    worldSessionMore();
    warden();
    wardenCheatChecks();
    lfgLarger();
    chatGuildPetitions();
    pvpQuestsAuth();
    questQuery();
    npcTextAndPoi();
    chatChannels();
    setActiveOpcodeTable(nullptr);
    if (failures) { std::fprintf(stderr, "wotlk server packets vs AzerothCore: %d failure(s)\n", failures); return 1; }
    std::printf("wotlk server packets vs AzerothCore: all passed (%d packets)\n", checked);
    return 0;
}
