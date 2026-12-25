#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "game/packed_time.hpp"

namespace wowee {
namespace network { class Packet; }
namespace game {

/**
 * The calendar the server sends in one packet, unpacked.
 *
 * SMSG_CALENDAR_SEND_CALENDAR is the answer to CMSG_CALENDAR_GET_CALENDAR and
 * carries six lists back to back, each a count followed by its rows. Nothing
 * in it is length-prefixed as a whole and four of the six rows contain a
 * packed guid or a string, so a row read wrong does not fail - it slides
 * everything after it, and the next count is read out of the middle of a
 * string. That is why this is a parser with a test rather than a read done
 * inline: the failure mode is silent and total.
 *
 * Layout, from AzerothCore's WorldSession::HandleCalendarGetCalendar
 * (CalendarHandler.cpp:53) which is the writer this parses:
 *
 *     uint32 numInvites
 *       uint64 eventId, uint64 inviteId, uint8 status, uint8 rank,
 *       uint8 isGuildEvent, packedGuid creator
 *     uint32 numEvents
 *       uint64 eventId, cstring title, uint32 type, packedTime eventTime,
 *       uint32 flags, int32 dungeonId, packedGuid creator
 *     uint32 serverTime, packedTime zoneTime
 *     uint32 numLockouts
 *       uint32 mapId, uint32 difficulty, uint32 secondsLeft, uint64 instanceGuid
 *     uint32 resetRelationTime
 *     uint32 numResets
 *       int32 mapId, int32 period, int32 offset
 *     uint32 numHolidays
 *       uint32 id, region, looping, priority, calendarFilterType,
 *       uint32 date[26], uint32 duration[10], uint32 calendarFlags[10],
 *       cstring textureFilename
 *
 * The holiday row is 49 uint32s and a string; the three array lengths are the
 * server's MAX_HOLIDAY_DATES, MAX_HOLIDAY_DURATIONS and MAX_HOLIDAY_FLAGS
 * (DBCStructure.h:1122). Getting one of those counts wrong misreads every
 * holiday after the first and nothing says so.
 */

/// An invitation waiting on an answer.
struct CalendarInvite {
    uint64_t eventId = 0;
    uint64_t inviteId = 0;
    uint8_t status = 0;        ///< CalendarInviteStatus
    uint8_t rank = 0;          ///< CalendarModerationRank
    bool isGuildEvent = false;
    uint64_t creatorGuid = 0;  ///< the sender's, when the event itself is gone
};

/// An event the player can see, whether or not they have answered it.
struct CalendarEvent {
    uint64_t eventId = 0;
    std::string title;
    uint32_t type = 0;         ///< CalendarEventType
    WowDate eventTime;
    uint32_t eventTimePacked = 0;  ///< kept raw: the interface sorts on it
    uint32_t flags = 0;
    int32_t dungeonId = 0;
    uint64_t creatorGuid = 0;
};

/// A raid the player is saved to, and how long that lasts.
struct CalendarRaidLockout {
    uint32_t mapId = 0;
    uint32_t difficulty = 0;
    uint32_t secondsRemaining = 0;
    uint64_t instanceGuid = 0;
};

/// When a raid's lock resets, and how often.
struct CalendarRaidReset {
    int32_t mapId = 0;
    int32_t periodSeconds = 0;
    int32_t offsetSeconds = 0;
};

/// A world holiday, with the dates it runs on.
struct CalendarHoliday {
    static constexpr int kNumDates = 26;      ///< server MAX_HOLIDAY_DATES
    static constexpr int kNumDurations = 10;  ///< server MAX_HOLIDAY_DURATIONS
    static constexpr int kNumFlags = 10;      ///< server MAX_HOLIDAY_FLAGS

    uint32_t id = 0;
    uint32_t region = 0;
    uint32_t looping = 0;
    uint32_t priority = 0;
    uint32_t calendarFilterType = 0;
    uint32_t dates[kNumDates] = {};
    uint32_t durations[kNumDurations] = {};
    uint32_t calendarFlags[kNumFlags] = {};
    std::string textureFilename;
};

/// Everything the packet carried.
struct CalendarData {
    std::vector<CalendarInvite> invites;
    std::vector<CalendarEvent> events;
    /// The server's own clock, so a client whose clock is wrong still places
    /// events on the right day.
    uint32_t serverTimeUnix = 0;
    WowDate zoneTime;
    std::vector<CalendarRaidLockout> lockouts;
    uint32_t resetRelationTime = 0;
    std::vector<CalendarRaidReset> resets;
    std::vector<CalendarHoliday> holidays;
};

/**
 * Read one SMSG_CALENDAR_SEND_CALENDAR.
 *
 * False when the packet runs out mid-row, and `out` is then whatever had been
 * read whole - a truncated calendar rather than a mixture of real values and
 * values read past the end. Every count is checked against what is left before
 * it is trusted: the counts are server-controlled uint32s and a corrupt one
 * would otherwise reserve four billion rows.
 */
bool parseCalendarSendCalendar(network::Packet& packet, CalendarData& out);

/// One person on an event's invite list.
struct CalendarEventInvitee {
    uint64_t guid = 0;
    uint64_t inviteId = 0;
    uint8_t level = 0;
    uint8_t status = 0;        ///< CalendarInviteStatus
    uint8_t rank = 0;          ///< CalendarModerationRank
    bool isGuildMember = false;
    WowDate statusTime;
    std::string note;
};

/**
 * One event in full, as SMSG_CALENDAR_SEND_EVENT sends it.
 *
 * The answer to opening an event. Laid out against CalendarMgr::
 * SendCalendarEvent (CalendarMgr.cpp:627): a header, then a count and that
 * many invitee rows - and every row carries a packed guid, a packed time and
 * a string, so a row read wrong slides the rest exactly as the calendar packet
 * does.
 */
struct CalendarEventDetail {
    uint8_t sendType = 0;
    uint64_t creatorGuid = 0;
    uint64_t eventId = 0;
    std::string title;
    std::string description;
    uint8_t type = 0;
    uint8_t repeatOption = 0;
    uint32_t maxInvites = 0;
    int32_t dungeonId = -1;
    uint32_t flags = 0;
    WowDate eventTime;
    uint32_t eventTimePacked = 0;
    WowDate timeZoneTime;
    uint32_t guildId = 0;
    std::vector<CalendarEventInvitee> invitees;
};

/// Read one SMSG_CALENDAR_SEND_EVENT. False when it runs out mid-row.
bool parseCalendarSendEvent(network::Packet& packet, CalendarEventDetail& out);

// the smaller calendar packets, each read in the order AzerothCore 4e80596's CalendarMgr writes it
// (CalendarMgr.cpp; named per function below) and tested against that order in
// tools/tests/wotlk_server_packets_ac_test.cpp. They were read inline in the dispatch table before, where nothing
// could check them. Every reader returns false when the packet runs out mid-field.

/// SMSG_CALENDAR_EVENT_INVITE_ALERT - CalendarMgr::SendCalendarEventInviteAlert: eventId, title, packed eventTime,
/// flags, uint32 type, int32 dungeonId, inviteId, status, rank, packed creator, packed sender.
struct CalendarInviteAlert { CalendarEvent event; CalendarInvite invite; uint64_t senderGuid = 0; };
bool parseCalendarEventInviteAlert(network::Packet& packet, CalendarInviteAlert& out);

/// SMSG_CALENDAR_EVENT_STATUS - CalendarMgr::SendCalendarEventStatus: packed invitee, eventId, packed eventTime,
/// flags, status, rank, packed statusTime.
struct CalendarStatusUpdate {
    uint64_t invitee = 0, eventId = 0;
    uint32_t eventTimePacked = 0, flags = 0;
    uint8_t status = 0, rank = 0;
    WowDate statusTime;
};
bool parseCalendarEventStatus(network::Packet& packet, CalendarStatusUpdate& out);

/// SMSG_CALENDAR_EVENT_INVITE - CalendarMgr::SendCalendarEventInvite: packed invitee, eventId, inviteId, level,
/// status, hasStatusTime [packed statusTime], uint8 (false only for a sign-up).
struct CalendarInviteUpdate { CalendarEventInvitee row; uint64_t eventId = 0; bool isSignUp = false; };
bool parseCalendarEventInvite(network::Packet& packet, CalendarInviteUpdate& out);

/// SMSG_CALENDAR_EVENT_INVITE_REMOVED - CalendarMgr::SendCalendarEventInviteRemove: packed invitee, eventId,
/// uint32 flags, uint8 1.
struct CalendarInviteRemoved { uint64_t invitee = 0, eventId = 0; uint32_t flags = 0; };
bool parseCalendarEventInviteRemoved(network::Packet& packet, CalendarInviteRemoved& out);

/// SMSG_CALENDAR_EVENT_INVITE_REMOVED_ALERT - CalendarMgr::SendCalendarEventInviteRemoveAlert: eventId,
/// packed eventTime, flags, uint8 status.
struct CalendarInviteRemovedAlert { uint64_t eventId = 0; uint32_t eventTimePacked = 0, flags = 0; uint8_t status = 0; };
bool parseCalendarEventInviteRemovedAlert(network::Packet& packet, CalendarInviteRemovedAlert& out);

/// SMSG_CALENDAR_EVENT_UPDATED_ALERT - CalendarMgr::SendCalendarEventUpdateAlert: uint8 1, eventId, packed old
/// time, flags, packed time, uint8 type, int32 dungeonId, title, description, uint8 repeat, uint32 maxInvites,
/// uint32 0.
struct CalendarEventUpdate {
    uint64_t eventId = 0;
    uint32_t oldTimePacked = 0, flags = 0, eventTimePacked = 0;
    uint8_t type = 0, repeatOption = 0;
    int32_t dungeonId = 0;
    std::string title, description;
    uint32_t maxInvites = 0;
};
bool parseCalendarEventUpdatedAlert(network::Packet& packet, CalendarEventUpdate& out);

/// SMSG_CALENDAR_EVENT_REMOVED_ALERT - CalendarMgr::SendCalendarEventRemovedAlert: uint8 1, eventId, packed time.
struct CalendarEventRemoved { uint64_t eventId = 0; uint32_t eventTimePacked = 0; };
bool parseCalendarEventRemovedAlert(network::Packet& packet, CalendarEventRemoved& out);

/// SMSG_CALENDAR_EVENT_MODERATOR_STATUS_ALERT - CalendarMgr::SendCalendarEventModeratorStatusAlert: packed
/// invitee, eventId, rank, uint8 1.
struct CalendarModeratorStatus { uint64_t invitee = 0, eventId = 0; uint8_t rank = 0; };
bool parseCalendarEventModeratorStatus(network::Packet& packet, CalendarModeratorStatus& out);

/// SMSG_CALENDAR_COMMAND_RESULT - CalendarMgr::SendCalendarCommandResult: uint32 0, uint8 0, cstring param (one
/// zero byte for errors that name no one), uint32 CalendarError.
struct CalendarCommandResult { std::string param; uint32_t error = 0; };
bool parseCalendarCommandResult(network::Packet& packet, CalendarCommandResult& out);

/// SMSG_CALENDAR_RAID_LOCKOUT_ADDED / _REMOVED - WorldSession::SendCalendarRaidLockout: [packed now, ADDED only]
/// mapId, difficulty, seconds to reset, uint64 instance guid.
struct CalendarLockoutChange { uint32_t nowPacked = 0; CalendarRaidLockout lockout; };
bool parseCalendarRaidLockout(network::Packet& packet, bool added, CalendarLockoutChange& out);

/// SMSG_CALENDAR_RAID_LOCKOUT_UPDATED - WorldSession::SendCalendarRaidLockoutUpdated: packed now, mapId,
/// difficulty, uint32 old seconds to reset, uint32 new seconds to reset.
struct CalendarLockoutUpdate { uint32_t nowPacked = 0, mapId = 0, difficulty = 0, oldSeconds = 0, newSeconds = 0; };
bool parseCalendarRaidLockoutUpdated(network::Packet& packet, CalendarLockoutUpdate& out);

/// SMSG_CALENDAR_FILTER_GUILD / SMSG_CALENDAR_ARENA_TEAM - Guild:: and ArenaTeam::MassInviteToEvent: uint32 count, then per member a packed guid and uint8 0.
/// At most `limit` guids are kept; false only on a truncated row.
bool parseCalendarMassInvite(network::Packet& packet, std::vector<uint64_t>& out, size_t limit);

/// An event being built up before it is sent.
///
/// The interface fills this in over several calls - a title here, a date
/// there - and commits it with one, so it has to be held somewhere between
/// them. That is how WoW works too: CalendarNewEvent starts one,
/// CalendarEventSetTitle and friends fill it, CalendarAddEvent sends it.
struct CalendarEventDraft {
    std::string title;
    std::string description;
    uint8_t type = 0;            ///< CalendarEventType
    uint8_t repeatOption = 0;    ///< CalendarRepeatType: 0 never, 1 weekly, 2 fortnightly
    uint32_t maxInvites = 100;
    int32_t dungeonId = -1;      ///< -1 for no dungeon, and signed for that reason
    WowDate eventTime;
    uint32_t flags = 0;
    /// The invitees picked before the event exists; the creator is added as
    /// its owner when the request is written.
    struct Invite { uint64_t guid = 0; uint8_t status = 0, rank = 0; };
    std::vector<Invite> invites;
};

/// What a row on a given day came from. The interface reads a day's rows
/// through one index space - `CalendarGetNumDayEvents` counts them and
/// `CalendarGetDayEvent`, `CalendarGetHolidayInfo` and `CalendarGetRaidInfo`
/// all index into the same list - so the order has to be decided once, here,
/// rather than in each of those.
enum class CalendarEntryKind { Holiday, RaidLockout, Event };

struct CalendarDayEntry {
    CalendarEntryKind kind = CalendarEntryKind::Event;
    /// Into CalendarData::holidays, ::lockouts or ::events, by kind.
    size_t index = 0;
    /// For a raid lockout, the hour and minute it expires. The packet gives
    /// seconds remaining rather than a time, so it is worked out once here
    /// with the rest of the day's placement rather than at each reader.
    int hour = 0;
    int minute = 0;
    /// True on every day of a holiday after the first. FrameXML skips a row
    /// whose sequenceType is "ONGOING" when drawing the day's list, so a
    /// week-long holiday draws its name once rather than seven times.
    bool ongoing = false;
};

/**
 * The rows for one day, holidays first and then events by time.
 *
 * Holidays lead because that is the order WoW draws them in - a world event
 * heads the day and the player's own events follow underneath.
 *
 * A holiday covers `durations[i]` hours from `dates[i]`, and both arrays are
 * walked together: a holiday with several date/duration pairs is several
 * separate runs in the same row, which is how a recurring one is sent.
 */
std::vector<CalendarDayEntry> calendarEntriesForDay(const CalendarData& data,
                                                    int month, int day,
                                                    int year);

}  // namespace game
}  // namespace wowee
