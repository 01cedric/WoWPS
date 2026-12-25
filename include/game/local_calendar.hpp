#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <ctime>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace wowee::game {

// the in-game calendar, pinned to AzerothCore 4e80596 CalendarMgr.h/.cpp
// and Handlers/CalendarHandler.cpp: player and guild events, invites with
// their status and moderator rank, the handlers' checks and the server
// packets byte for byte. The host supplies who is online, levels, guilds,
// mail and the clock; the packets go to the client's own SMSG_CALENDAR_*
// handlers like the Dungeon Finder's.
inline constexpr uint32_t kLocalCalendarFlagAllAllowed = 0x001, kLocalCalendarFlagInvitesLocked = 0x010,
    kLocalCalendarFlagWithoutInvites = 0x040, kLocalCalendarFlagGuildEvent = 0x400;
inline constexpr uint8_t kLocalCalendarRankPlayer = 0, kLocalCalendarRankModerator = 1, kLocalCalendarRankOwner = 2;
inline constexpr uint8_t kLocalCalendarSendGet = 0, kLocalCalendarSendAdd = 1, kLocalCalendarSendCopy = 2;
inline constexpr uint8_t kLocalCalendarStatusInvited = 0, kLocalCalendarStatusAccepted = 1, kLocalCalendarStatusDeclined = 2,
    kLocalCalendarStatusConfirmed = 3, kLocalCalendarStatusOut = 4, kLocalCalendarStatusStandby = 5,
    kLocalCalendarStatusSignedUp = 6, kLocalCalendarStatusNotSignedUp = 7, kLocalCalendarStatusTentative = 8,
    kLocalCalendarStatusRemoved = 9;
inline constexpr uint32_t kLocalCalendarOk = 0, kLocalCalendarErrGuildEventsExceeded = 1, kLocalCalendarErrEventsExceeded = 2,
    kLocalCalendarErrEventInvalid = 6, kLocalCalendarErrInternal = 8, kLocalCalendarErrGuildPlayerNotInGuild = 9,
    kLocalCalendarErrPlayerNotFound = 11, kLocalCalendarErrNotAllied = 12, kLocalCalendarErrIgnoringYou = 13,
    kLocalCalendarErrEventPassed = 20, kLocalCalendarErrEventLocked = 21, kLocalCalendarErrDeleteCreatorFailed = 22,
    kLocalCalendarErrNoInvite = 29, kLocalCalendarErrNoGuildInvites = 38;
inline constexpr uint32_t kLocalCalendarMaxEvents = 30, kLocalCalendarMaxGuildEvents = 100, kLocalCalendarMaxInvites = 100;
inline constexpr int64_t kLocalCalendarCreateCooldown = 5, kLocalCalendarOldEventsDeletion = 30 * 86400;   // MONTH
inline constexpr int64_t kLocalCalendarDefaultStatusTime = 946684800;   // 01/01/2000 00:00:00

struct LocalCalendarEvent {
    uint64_t id = 0, creator = 0;
    uint32_t guildId = 0;
    uint8_t type = 4;            // CALENDAR_TYPE_OTHER
    int32_t dungeonId = -1;
    int64_t eventTime = 0, timezoneTime = 0;
    uint32_t flags = 0;
    std::string title, description;
    bool guildEvent() const { return flags & kLocalCalendarFlagGuildEvent; }
    bool guildAnnouncement() const { return flags & kLocalCalendarFlagWithoutInvites; }
    bool operator==(const LocalCalendarEvent&) const = default;
};
struct LocalCalendarInvite {
    uint64_t id = 0, eventId = 0, invitee = 0, sender = 0;
    int64_t statusTime = kLocalCalendarDefaultStatusTime;
    uint8_t status = kLocalCalendarStatusInvited, rank = kLocalCalendarRankPlayer;
    std::string text;
    bool operator==(const LocalCalendarInvite&) const = default;
};

enum class LocalCalendarPacket : uint8_t {
    SendCalendar = 1, SendEvent, EventInvite, EventInviteAlert, EventInviteRemoved, EventInviteRemovedAlert,
    EventStatus, EventUpdatedAlert, EventRemovedAlert, EventModeratorStatusAlert, CommandResult,
    ClearPendingAction, SendNumPending, FilterGuild, ArenaTeam,
    // P20 WorldSession::SendCalendarRaidLockout (InstanceSaveMgr::PlayerBindToInstance / PlayerUnbindInstance of a
    // permanent bind) and SendCalendarRaidLockoutUpdated (HandleSetSavedInstanceExtend).
    RaidLockoutAdded, RaidLockoutRemoved, RaidLockoutUpdated,
};
inline bool validLocalCalendarPacket(uint8_t kind) { return kind >= 1 && kind <= uint8_t(LocalCalendarPacket::RaidLockoutUpdated); }
// the client's CMSG_CALENDAR_* requests, each carrying its packet body unchanged.
enum class LocalCalendarRequest : uint8_t {
    GetCalendar = 1, GetEvent, GuildFilter, ArenaTeam, AddEvent, UpdateEvent, RemoveEvent, CopyEvent, EventInvite,
    EventSignup, EventRsvp, EventRemoveInvite, EventStatus, EventModeratorStatus, Complain, GetNumPending,
};
inline bool validLocalCalendarRequest(uint8_t kind) { return kind >= 1 && kind <= uint8_t(LocalCalendarRequest::GetNumPending); }

struct LocalCalendarWriter {
    std::vector<uint8_t> bytes;
    void u8(uint8_t v) { bytes.push_back(v); }
    void u32(uint32_t v) { for (int i = 0; i < 4; ++i) bytes.push_back(uint8_t(v >> (8 * i))); }
    void i32(int32_t v) { u32(uint32_t(v)); }
    void u64(uint64_t v) { for (int i = 0; i < 8; ++i) bytes.push_back(uint8_t(v >> (8 * i))); }
    void str(const std::string& s) { bytes.insert(bytes.end(), s.begin(), s.end()); bytes.push_back(0); }
    // ObjectGuid::WriteAsPacked: a mask byte, then each non-zero byte.
    void packedGuid(uint64_t g) {
        uint8_t mask = 0; std::vector<uint8_t> rest;
        for (int i = 0; i < 8; ++i) if (const uint8_t b = uint8_t(g >> (8 * i))) { mask |= uint8_t(1u << i); rest.push_back(b); }
        u8(mask); bytes.insert(bytes.end(), rest.begin(), rest.end());
    }
};
// ByteBuffer::AppendPackedTime of a broken-down local time.
inline uint32_t localCalendarPackTime(const std::tm& t) {
    return uint32_t(t.tm_year - 100) << 24 | uint32_t(t.tm_mon) << 20 | uint32_t(t.tm_mday - 1) << 14 |
           uint32_t(t.tm_wday) << 11 | uint32_t(t.tm_hour) << 6 | uint32_t(t.tm_min);
}
// Days since 1970-01-01 of a civil date.
inline int64_t localCalendarCivilDays(int64_t y, unsigned m, unsigned d) {
    y -= m <= 2;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = unsigned(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + int64_t(doe) - 719468;
}
// ByteBuffer::ReadPackedTime: the seconds of the packed local date (the realm counts local time as if it were UTC).
inline int64_t localCalendarUnpackSeconds(uint32_t packed) {
    const unsigned minute = packed & 0x3F, hour = (packed >> 6) & 0x1F, mday = ((packed >> 14) & 0x3F) + 1,
        mon = (packed >> 20) & 0xF, year = 2000 + ((packed >> 24) & 0x1F);
    return localCalendarCivilDays(year, mon + 1, mday) * 86400 + int64_t(hour) * 3600 + int64_t(minute) * 60;
}
// ByteBuffer::ReadPackedTime: the fields back, the weekday ignored.
inline std::tm localCalendarUnpackTime(uint32_t packed) {
    std::tm t{};
    t.tm_min = int(packed & 0x3F);
    t.tm_hour = int((packed >> 6) & 0x1F);
    t.tm_mday = int(((packed >> 14) & 0x3F) + 1);
    t.tm_mon = int((packed >> 20) & 0xF);
    t.tm_year = int(((packed >> 24) & 0x1F) + 100);
    t.tm_isdst = -1;
    return t;
}

// What the realm tells the calendar about the world.
struct LocalCalendarWorld {
    std::function<bool(uint64_t)> online;                                  // ObjectAccessor::FindConnectedPlayer
    std::function<uint8_t(uint64_t)> level;
    std::function<uint32_t(uint64_t)> guildOf;
    std::function<std::vector<uint64_t>(uint32_t)> guildMembersOnline;     // Guild::BroadcastPacket
    std::function<std::tm(int64_t)> localTime;                             // Acore::Time::TimeBreakdown
    std::function<void(uint64_t, LocalCalendarPacket, std::vector<uint8_t>)> send;
    std::function<void(uint64_t, const std::string&, const std::string&)> mail;   // MailDraft to an invitee
};
// A permanent bind for SMSG_CALENDAR_SEND_CALENDAR, and a raid map's reset period.
struct LocalCalendarLockout { uint32_t mapId = 0, difficulty = 0, secondsLeft = 0; uint64_t instanceGuid = 0; };
struct LocalCalendarRaidReset { int32_t mapId = 0, period = 0, offset = 0; };
// a Holidays.dbc row of GameEventMgr::ModifiedHolidays, its dates set by LoadHolidayDates.
struct LocalCalendarHoliday {
    uint32_t id = 0, region = 0, looping = 0, priority = 0, filterType = 0;
    std::array<uint32_t, 26> dates{};
    std::array<uint32_t, 10> durations{}, flags{};
    std::string texture;
};

class LocalCalendar {
public:
    explicit LocalCalendar(LocalCalendarWorld world = {}) : w_(std::move(world)) {}
    void setWorld(LocalCalendarWorld world) { w_ = std::move(world); }
    const std::vector<LocalCalendarEvent>& events() const { return events_; }
    const std::map<uint64_t, std::vector<LocalCalendarInvite>>& invites() const { return invites_; }
    const LocalCalendarEvent* event(uint64_t id) const {
        for (const auto& e : events_) if (e.id == id) return &e;
        return nullptr;
    }
    const LocalCalendarInvite* invite(uint64_t id) const {
        for (const auto& [eventId, list] : invites_) for (const auto& i : list) if (i.id == id) return &i;
        return nullptr;
    }
    // CalendarMgr::LoadFromDB: the saved events and invites, and the free ids below the highest.
    bool load(std::vector<LocalCalendarEvent> events, std::vector<LocalCalendarInvite> invites) {
        events_.clear(); invites_.clear(); freeEventIds_.clear(); freeInviteIds_.clear(); maxEventId_ = maxInviteId_ = 0;
        for (auto& e : events) {
            if (!e.id || event(e.id)) return false;
            maxEventId_ = std::max(maxEventId_, e.id);
            events_.push_back(std::move(e));
        }
        for (auto& i : invites) {
            if (!i.id || !event(i.eventId) || invite(i.id)) return false;
            maxInviteId_ = std::max(maxInviteId_, i.id);
            invites_[i.eventId].push_back(std::move(i));
        }
        for (uint64_t i = 1; i < maxEventId_; ++i) if (!event(i)) freeEventIds_.push_back(i);
        for (uint64_t i = 1; i < maxInviteId_; ++i) if (!invite(i)) freeInviteIds_.push_back(i);
        return true;
    }
    std::vector<LocalCalendarInvite> allInvites() const {
        std::vector<LocalCalendarInvite> out;
        for (const auto& [eventId, list] : invites_) out.insert(out.end(), list.begin(), list.end());
        return out;
    }

    // ---- CalendarMgr queries ----
    std::vector<const LocalCalendarEvent*> eventsCreatedBy(uint64_t guid, bool includeGuildEvents = false) const {
        std::vector<const LocalCalendarEvent*> out;
        for (const auto& e : events_)
            if (e.creator == guid && (includeGuildEvents || (!e.guildEvent() && !e.guildAnnouncement()))) out.push_back(&e);
        return out;
    }
    std::vector<const LocalCalendarEvent*> guildEvents(uint32_t guildId) const {
        std::vector<const LocalCalendarEvent*> out;
        if (!guildId) return out;
        for (const auto& e : events_) if ((e.guildEvent() || e.guildAnnouncement()) && e.guildId == guildId) out.push_back(&e);
        return out;
    }
    std::vector<const LocalCalendarEvent*> playerEvents(uint64_t guid) const {
        std::vector<const LocalCalendarEvent*> out;
        const auto add = [&](const LocalCalendarEvent* e) { if (e && std::find(out.begin(), out.end(), e) == out.end()) out.push_back(e); };
        for (const auto& [eventId, list] : invites_)
            for (const auto& i : list) if (i.invitee == guid) add(event(eventId));
        if (online(guid))
            if (const uint32_t guild = guildOf(guid))
                for (const auto& e : events_) if (e.guildId == guild) add(&e);
        return out;
    }
    std::vector<const LocalCalendarInvite*> playerInvites(uint64_t guid) const {
        std::vector<const LocalCalendarInvite*> out;
        for (const auto& [eventId, list] : invites_) for (const auto& i : list) if (i.invitee == guid) out.push_back(&i);
        return out;
    }
    uint32_t playerNumPending(uint64_t guid) const {
        uint32_t n = 0;
        for (const auto* i : playerInvites(guid))
            if (i->status == kLocalCalendarStatusInvited || i->status == kLocalCalendarStatusTentative ||
                i->status == kLocalCalendarStatusNotSignedUp) ++n;
        return n;
    }

    // ---- CalendarHandler ----
    // HandleCalendarGetCalendar.
    void getCalendar(uint64_t guid, int64_t now, const std::vector<LocalCalendarLockout>& lockouts,
                     const std::vector<LocalCalendarRaidReset>& resets, uint32_t relationTime, uint32_t unixNow = 0,
                     const std::vector<LocalCalendarHoliday>& holidays = {}) {
        LocalCalendarWriter d;
        const auto invites = playerInvites(guid);
        d.u32(uint32_t(invites.size()));
        for (const auto* i : invites) {
            d.u64(i->eventId); d.u64(i->id); d.u8(i->status); d.u8(i->rank);
            if (const auto* e = event(i->eventId)) { d.u8(e->guildEvent()); d.packedGuid(e->creator); }
            else { d.u8(0); d.packedGuid(i->sender); }
        }
        const auto events = playerEvents(guid);
        d.u32(uint32_t(events.size()));
        for (const auto* e : events) {
            d.u64(e->id); d.str(e->title); d.u32(e->type); d.u32(pack(e->eventTime)); d.u32(e->flags);
            d.i32(e->dungeonId); d.packedGuid(e->creator);
        }
        d.u32(unixNow ? unixNow : uint32_t(now)); d.u32(pack(now));   // server time, zone time
        d.u32(uint32_t(lockouts.size()));
        for (const auto& l : lockouts) { d.u32(l.mapId); d.u32(l.difficulty); d.u32(l.secondsLeft); d.u64(l.instanceGuid); }
        d.u32(relationTime);
        d.u32(uint32_t(resets.size()));
        for (const auto& r : resets) { d.i32(r.mapId); d.i32(r.period); d.i32(r.offset); }
        d.u32(uint32_t(holidays.size()));   // GameEventMgr::ModifiedHolidays
        for (const auto& h : holidays) {
            d.u32(h.id); d.u32(h.region); d.u32(h.looping); d.u32(h.priority); d.u32(h.filterType);
            for (const auto v : h.dates) d.u32(v);
            for (const auto v : h.durations) d.u32(v);
            for (const auto v : h.flags) d.u32(v);
            d.str(h.texture);
        }
        emit(guid, LocalCalendarPacket::SendCalendar, std::move(d.bytes));
    }
    // HandleCalendarGetEvent.
    void getEvent(uint64_t guid, uint64_t eventId) {
        if (const auto* e = event(eventId)) sendEvent(guid, *e, kLocalCalendarSendGet);
        else commandResult(guid, kLocalCalendarErrEventInvalid);
    }
    struct InviteRow { uint64_t invitee = 0; uint8_t status = 0, rank = 0; };
    // HandleCalendarAddEvent: the event, then its invites (the creator's own among them).
    uint64_t addEvent(uint64_t guid, int64_t now, const std::string& title, const std::string& description, uint8_t type,
                      int32_t dungeonId, int64_t eventTime, int64_t timezoneTime, uint32_t flags,
                      const std::vector<InviteRow>& invites, bool invitesReadable = true) {
        if (title.size() > 31 || description.size() > 255) return 0;
        if (eventTime < now - 86400) { commandResult(guid, kLocalCalendarErrEventPassed); return 0; }
        const bool guildish = (flags & kLocalCalendarFlagGuildEvent) || (flags & kLocalCalendarFlagWithoutInvites);
        if (guildish && !guildOf(guid)) { commandResult(guid, kLocalCalendarErrGuildPlayerNotInGuild); return 0; }
        if (guildish) { if (guildEvents(guildOf(guid)).size() >= kLocalCalendarMaxGuildEvents) { commandResult(guid, kLocalCalendarErrGuildEventsExceeded); return 0; } }
        else if (eventsCreatedBy(guid).size() >= kLocalCalendarMaxEvents) { commandResult(guid, kLocalCalendarErrEventsExceeded); return 0; }
        if (!cooldownReady(guid, now)) { commandResult(guid, kLocalCalendarErrInternal); return 0; }
        // A short invite list throws ByteBufferException after the cooldown is set: no event.
        if (!(flags & kLocalCalendarFlagWithoutInvites) && !invitesReadable) return 0;
        LocalCalendarEvent e;
        e.id = freeEventId(); e.creator = guid; e.type = type; e.dungeonId = dungeonId; e.eventTime = eventTime;
        e.flags = flags; e.timezoneTime = timezoneTime; e.title = title; e.description = description;
        if ((e.guildEvent() || e.guildAnnouncement()) && online(guid)) e.guildId = guildOf(guid);
        // The invites are added before CalendarMgr::AddEvent stores the event, so their
        // SMSG_CALENDAR_EVENT_INVITE goes to the creator alone (the pre-invite path).
        if (e.guildAnnouncement()) {
            addInvite(e, LocalCalendarInvite{0, e.id, 0, guid, kLocalCalendarDefaultStatusTime, kLocalCalendarStatusNotSignedUp, kLocalCalendarRankPlayer, ""});
        } else {
            for (size_t i = 0; i < invites.size() && i < kLocalCalendarMaxInvites; ++i)
                addInvite(e, LocalCalendarInvite{freeInviteId(), e.id, invites[i].invitee, guid, kLocalCalendarDefaultStatusTime,
                                                 invites[i].status, invites[i].rank, ""});
        }
        const uint64_t id = e.id;
        events_.push_back(std::move(e));
        // CalendarMgr::AddEvent sends the event to its creator.
        if (const auto* added = event(id)) sendEvent(added->creator, *added, kLocalCalendarSendAdd);
        return id;
    }
    // HandleCalendarUpdateEvent.
    bool updateEvent(uint64_t guid, int64_t now, uint64_t eventId, const std::string& title, const std::string& description,
                     uint8_t type, int32_t dungeonId, int64_t eventTime, int64_t timezoneTime, uint32_t flags) {
        if (title.size() > 31 || description.size() > 255) return false;
        if (eventTime < now - 86400) return false;
        auto* e = mutableEvent(eventId);
        if (!e) { commandResult(guid, kLocalCalendarErrEventInvalid); return false; }
        const int64_t oldTime = e->eventTime;
        e->type = type; e->flags = flags; e->eventTime = eventTime; e->timezoneTime = timezoneTime;
        e->dungeonId = dungeonId; e->title = title; e->description = description;
        updatedAlert(*e, oldTime);
        return true;
    }
    // HandleCalendarRemoveEvent / CalendarMgr::RemoveEvent: everyone is told, every other invitee gets a mail.
    bool removeEvent(uint64_t eventId, uint64_t remover) {
        auto it = std::find_if(events_.begin(), events_.end(), [&](const auto& e) { return e.id == eventId; });
        if (it == events_.end()) { if (remover) commandResult(remover, kLocalCalendarErrEventInvalid); return false; }
        removedAlert(*it);
        const std::string subject = std::to_string(remover) + ':' + it->title;
        const std::string body = std::to_string(pack(it->eventTime));
        for (const auto& i : invitesOf(eventId)) {
            if (remover && i.invitee != remover && w_.mail) w_.mail(i.invitee, subject, body);
            freeInviteId(i.id);
        }
        invites_.erase(eventId);
        freeEventId(it->id);
        events_.erase(it);
        return true;
    }
    // HandleCalendarCopyEvent.
    uint64_t copyEvent(uint64_t guid, int64_t now, uint64_t eventId, int64_t eventTime) {
        if (eventTime < now - 86400) { commandResult(guid, kLocalCalendarErrEventPassed); return 0; }
        const auto* old = event(eventId);
        if (!old) { commandResult(guid, kLocalCalendarErrEventInvalid); return 0; }
        const bool guildish = old->guildEvent() || old->guildAnnouncement();
        if (guildish ? old->guildId != guildOf(guid) : old->creator != guid) { commandResult(guid, kLocalCalendarErrEventInvalid); return 0; }
        if (guildish) { if (guildEvents(guildOf(guid)).size() >= kLocalCalendarMaxGuildEvents) { commandResult(guid, kLocalCalendarErrGuildEventsExceeded); return 0; } }
        else if (eventsCreatedBy(guid).size() >= kLocalCalendarMaxEvents) { commandResult(guid, kLocalCalendarErrEventsExceeded); return 0; }
        if (!cooldownReady(guid, now)) { commandResult(guid, kLocalCalendarErrInternal); return 0; }
        LocalCalendarEvent copy = *old;
        copy.id = freeEventId(); copy.eventTime = eventTime;
        events_.push_back(copy);
        const uint64_t id = copy.id;
        if (const auto* added = event(id)) sendEvent(added->creator, *added, kLocalCalendarSendCopy);
        const auto oldInvites = invitesOf(eventId);
        for (const auto& i : oldInvites) {
            LocalCalendarInvite next = i; next.id = freeInviteId(); next.eventId = id;
            addInvite(id, next);
        }
        return id;
    }
    // HandleCalendarEventInvite (the realm resolved the name: 0 = not found).
    bool inviteToEvent(uint64_t guid, uint64_t eventId, uint64_t preInviteId, uint64_t invitee, bool inviteeAllied,
                       bool inviteeIgnoresYou, const std::string& name, bool isPreInvite, bool isGuildEvent) {
        if (!invitee) { commandResult(guid, kLocalCalendarErrPlayerNotFound); return false; }
        if (!inviteeAllied) { commandResult(guid, kLocalCalendarErrNotAllied); return false; }
        if (inviteeIgnoresYou) { commandResult(guid, kLocalCalendarErrIgnoringYou, name); return false; }
        if (!isPreInvite) {
            const auto* e = event(eventId);
            if (!e) { commandResult(guid, kLocalCalendarErrEventInvalid); return false; }
            if (e->guildEvent() && e->guildId == guildOf(invitee)) { commandResult(guid, kLocalCalendarErrNoGuildInvites); return false; }
            LocalCalendarInvite invite{freeInviteId(), eventId, invitee, guid, kLocalCalendarDefaultStatusTime,
                                       kLocalCalendarStatusInvited, kLocalCalendarRankPlayer, ""};
            addInvite(eventId, invite);
            return true;
        }
        if (isGuildEvent && guildOf(invitee) == guildOf(guid)) { commandResult(guid, kLocalCalendarErrNoGuildInvites); return false; }
        // A pre-invite (the event is not made yet) goes back to its sender only.
        LocalCalendarInvite invite{preInviteId, 0, invitee, guid, kLocalCalendarDefaultStatusTime,
                                   kLocalCalendarStatusInvited, kLocalCalendarRankPlayer, ""};
        sendEventInvite(invite);
        return true;
    }
    // HandleCalendarEventSignup.
    bool signup(uint64_t guid, int64_t now, uint64_t eventId, bool tentative) {
        const auto* e = event(eventId);
        if (!e) { commandResult(guid, kLocalCalendarErrEventInvalid); return false; }
        if (e->guildEvent() && e->guildId != guildOf(guid)) { commandResult(guid, kLocalCalendarErrGuildPlayerNotInGuild); return false; }
        LocalCalendarInvite invite{freeInviteId(), eventId, guid, guid, now,
                                   tentative ? kLocalCalendarStatusTentative : kLocalCalendarStatusSignedUp, kLocalCalendarRankPlayer, ""};
        addInvite(eventId, invite);
        clearPendingAction(guid);
        return true;
    }
    // HandleCalendarEventRsvp.
    bool rsvp(uint64_t guid, int64_t now, uint64_t eventId, uint64_t inviteId, uint32_t status) {
        const auto* e = event(eventId);
        if (!e) { commandResult(guid, kLocalCalendarErrEventInvalid); return false; }
        if (status != kLocalCalendarStatusRemoved && (e->flags & kLocalCalendarFlagInvitesLocked)) { commandResult(guid, kLocalCalendarErrEventLocked); return false; }
        auto* i = mutableInvite(inviteId);
        if (!i) { commandResult(guid, kLocalCalendarErrNoInvite); return false; }
        i->status = uint8_t(status); i->statusTime = now;
        eventStatus(*e, *i);
        clearPendingAction(guid);
        return true;
    }
    // HandleCalendarEventRemoveInvite.
    bool removeInvite(uint64_t guid, uint64_t eventId, uint64_t inviteId, uint64_t invitee) {
        const auto* e = event(eventId);
        if (!e) { commandResult(guid, kLocalCalendarErrNoInvite); return false; }
        if (e->creator == invitee) { commandResult(guid, kLocalCalendarErrDeleteCreatorFailed); return false; }
        auto& list = invites_[eventId];
        auto it = std::find_if(list.begin(), list.end(), [&](const auto& i) { return i.id == inviteId; });
        if (it == list.end()) return false;
        if (!e->guildEvent()) inviteRemovedAlert(it->invitee, *e, kLocalCalendarStatusRemoved);
        inviteRemoved(*e, *it, e->flags);
        freeInviteId(it->id);
        list.erase(it);
        return true;
    }
    // HandleCalendarEventStatus (a moderator sets someone's status).
    bool setStatus(uint64_t guid, int64_t now, uint64_t eventId, uint64_t inviteId, uint64_t invitee, uint8_t status) {
        const auto* e = event(eventId);
        if (!e) { commandResult(guid, kLocalCalendarErrEventInvalid); return false; }
        auto* i = mutableInvite(inviteId);
        if (!i) { commandResult(guid, kLocalCalendarErrNoInvite); return false; }
        i->status = status; i->statusTime = now;
        eventStatus(*e, *i);
        clearPendingAction(invitee);
        return true;
    }
    // HandleCalendarEventModeratorStatus.
    bool setModerator(uint64_t guid, uint64_t eventId, uint64_t inviteId, uint8_t rank) {
        const auto* e = event(eventId);
        if (!e) { commandResult(guid, kLocalCalendarErrEventInvalid); return false; }
        auto* i = mutableInvite(inviteId);
        if (!i) { commandResult(guid, kLocalCalendarErrNoInvite); return false; }
        i->rank = rank;
        LocalCalendarWriter d; d.packedGuid(i->invitee); d.u64(i->eventId); d.u8(i->rank); d.u8(1);
        toRelatives(*e, LocalCalendarPacket::EventModeratorStatusAlert, d.bytes);
        return true;
    }
    // HandleCalendarGetNumPending.
    void getNumPending(uint64_t guid) {
        LocalCalendarWriter d; d.u32(playerNumPending(guid));
        emit(guid, LocalCalendarPacket::SendNumPending, std::move(d.bytes));
    }
    // Guild::MassInviteToEvent (CMSG_CALENDAR_GUILD_FILTER): the other members in the level range and of minRank or higher.
    struct MemberRow { uint64_t guid = 0; uint8_t level = 0, rank = 0; };
    void guildFilter(uint64_t guid, uint32_t minLevel, uint32_t maxLevel, uint32_t minRank, const std::vector<MemberRow>& members) {
        LocalCalendarWriter d; d.u32(0);
        uint32_t n = 0;
        for (const auto& m : members) {
            if (n >= kLocalCalendarMaxInvites) { commandResult(guid, 14); return; }   // CALENDAR_ERROR_INVITES_EXCEEDED
            if (m.guid != guid && m.level >= minLevel && m.level <= maxLevel && m.rank <= minRank) { d.packedGuid(m.guid); d.u8(0); ++n; }
        }
        for (int i = 0; i < 4; ++i) d.bytes[size_t(i)] = uint8_t(n >> (8 * i));
        emit(guid, LocalCalendarPacket::FilterGuild, std::move(d.bytes));
    }
    // ArenaTeam::MassInviteToEvent (CMSG_CALENDAR_ARENA_TEAM): the team's other members.
    void arenaTeam(uint64_t guid, const std::vector<uint64_t>& members) {
        LocalCalendarWriter d; d.u32(uint32_t(members.empty() ? 0 : members.size() - 1));
        for (const auto m : members) if (m != guid) { d.packedGuid(m); d.u8(0); }
        emit(guid, LocalCalendarPacket::ArenaTeam, std::move(d.bytes));
    }
    // CalendarMgr::DeleteOldEvents: events a month past go, without mail.
    size_t deleteOldEvents(int64_t now) {
        std::vector<uint64_t> old;
        for (const auto& e : events_) if (e.eventTime < now - kLocalCalendarOldEventsDeletion) old.push_back(e.id);
        for (const auto id : old) removeEvent(id, 0);
        return old.size();
    }
    // RemoveAllPlayerEventsAndInvites (a deleted character).
    void removeAllPlayerEventsAndInvites(uint64_t guid) {
        std::vector<uint64_t> mine;
        for (const auto& e : events_) if (e.creator == guid) mine.push_back(e.id);
        for (const auto id : mine) removeEvent(id, 0);
        for (const auto* i : playerInvites(guid)) { const auto inviteId = i->id, eventId = i->eventId; dropInvite(inviteId, eventId); }
    }
    // RemovePlayerGuildEventsAndSignups (leaving a guild).
    void removePlayerGuildEventsAndSignups(uint64_t guid, uint32_t guildId) {
        std::vector<uint64_t> mine;
        for (const auto& e : events_) if (e.creator == guid && (e.guildEvent() || e.guildAnnouncement())) mine.push_back(e.id);
        for (const auto id : mine) removeEvent(id, guid);
        std::vector<std::pair<uint64_t, uint64_t>> drop;
        for (const auto* i : playerInvites(guid))
            if (const auto* e = event(i->eventId); e && e->guildEvent() && e->guildId == guildId) drop.push_back({i->id, i->eventId});
        for (const auto& [inviteId, eventId] : drop) dropInvite(inviteId, eventId);
    }

private:
    bool online(uint64_t g) const { return w_.online ? w_.online(g) : false; }
    uint32_t guildOf(uint64_t g) const { return w_.guildOf ? w_.guildOf(g) : 0; }
    uint8_t levelOf(uint64_t g) const { return w_.level ? w_.level(g) : 0; }
    uint32_t pack(int64_t t) const {
        if (w_.localTime) return localCalendarPackTime(w_.localTime(t));
        const std::time_t tt = std::time_t(t); std::tm tm{};
#if defined(_WIN32)
        gmtime_s(&tm, &tt);
#else
        gmtime_r(&tt, &tm);
#endif
        return localCalendarPackTime(tm);
    }
    void emit(uint64_t guid, LocalCalendarPacket kind, std::vector<uint8_t> bytes) {
        if (guid && online(guid) && w_.send) w_.send(guid, kind, std::move(bytes));
    }
    const std::vector<LocalCalendarInvite>& invitesOf(uint64_t eventId) const {
        static const std::vector<LocalCalendarInvite> none;
        const auto it = invites_.find(eventId);
        return it == invites_.end() ? none : it->second;
    }
    LocalCalendarEvent* mutableEvent(uint64_t id) { for (auto& e : events_) if (e.id == id) return &e; return nullptr; }
    LocalCalendarInvite* mutableInvite(uint64_t id) {
        for (auto& [eventId, list] : invites_) for (auto& i : list) if (i.id == id) return &i;
        return nullptr;
    }
    bool cooldownReady(uint64_t guid, int64_t now) {
        auto& until = cooldowns_[guid];
        if (until > now) return false;
        until = now + kLocalCalendarCreateCooldown;
        return true;
    }
    uint64_t freeEventId() {
        if (freeEventIds_.empty()) return ++maxEventId_;
        const auto id = freeEventIds_.front(); freeEventIds_.pop_front(); return id;
    }
    void freeEventId(uint64_t id) { if (id == maxEventId_) --maxEventId_; else freeEventIds_.push_back(id); }
    uint64_t freeInviteId() {
        if (freeInviteIds_.empty()) return ++maxInviteId_;
        const auto id = freeInviteIds_.front(); freeInviteIds_.pop_front(); return id;
    }
    void freeInviteId(uint64_t id) { if (!id) return; if (id == maxInviteId_) --maxInviteId_; else freeInviteIds_.push_back(id); }
    void dropInvite(uint64_t inviteId, uint64_t eventId) {
        const auto* e = event(eventId);
        if (!e) return;
        auto& list = invites_[eventId];
        auto it = std::find_if(list.begin(), list.end(), [&](const auto& i) { return i.id == inviteId; });
        if (it == list.end()) return;
        if (!e->guildEvent()) inviteRemovedAlert(it->invitee, *e, kLocalCalendarStatusRemoved);
        inviteRemoved(*e, *it, e->flags);
        freeInviteId(it->id);
        list.erase(it);
    }
    // CalendarMgr::AddInvite.
    void addInvite(uint64_t eventId, const LocalCalendarInvite& invite) {
        if (const auto* e = event(eventId)) addInvite(*e, invite);
    }
    void addInvite(const LocalCalendarEvent& e, const LocalCalendarInvite& invite) {
        if (!e.guildAnnouncement()) sendEventInvite(invite);
        if (!e.guildEvent() || invite.invitee == e.creator) inviteAlert(e, invite);
        if (!e.guildAnnouncement()) invites_[e.id].push_back(invite);
    }
    // ---- CalendarMgr::Send* ----
    void toRelatives(const LocalCalendarEvent& e, LocalCalendarPacket kind, const std::vector<uint8_t>& bytes) {
        if ((e.guildEvent() || e.guildAnnouncement()) && w_.guildMembersOnline)
            for (const auto g : w_.guildMembersOnline(e.guildId)) emit(g, kind, bytes);
        for (const auto& i : invitesOf(e.id))
            if (online(i.invitee) && (!e.guildEvent() || guildOf(i.invitee) != e.guildId)) emit(i.invitee, kind, bytes);
    }
    void sendEventInvite(const LocalCalendarInvite& i) {
        const auto* e = event(i.eventId);
        const bool hasStatusTime = i.statusTime != kLocalCalendarDefaultStatusTime;
        LocalCalendarWriter d;
        d.packedGuid(i.invitee); d.u64(i.eventId); d.u64(i.id); d.u8(levelOf(i.invitee)); d.u8(i.status);
        d.u8(hasStatusTime);
        if (hasStatusTime) d.u32(pack(i.statusTime));
        d.u8(i.sender != i.invitee);
        if (!e) emit(i.sender, LocalCalendarPacket::EventInvite, std::move(d.bytes));
        else if (e->creator != i.invitee) toRelatives(*e, LocalCalendarPacket::EventInvite, d.bytes);
    }
    void inviteAlert(const LocalCalendarEvent& e, const LocalCalendarInvite& i) {
        LocalCalendarWriter d;
        d.u64(e.id); d.str(e.title); d.u32(pack(e.eventTime)); d.u32(e.flags); d.u32(e.type); d.i32(e.dungeonId);
        d.u64(i.id); d.u8(i.status); d.u8(i.rank); d.packedGuid(e.creator); d.packedGuid(i.sender);
        if (e.guildEvent() || e.guildAnnouncement()) {
            if (w_.guildMembersOnline) for (const auto g : w_.guildMembersOnline(e.guildId)) emit(g, LocalCalendarPacket::EventInviteAlert, d.bytes);
        } else emit(i.invitee, LocalCalendarPacket::EventInviteAlert, std::move(d.bytes));
    }
    void sendEvent(uint64_t guid, const LocalCalendarEvent& e, uint8_t sendType) {
        const auto& list = invitesOf(e.id);
        LocalCalendarWriter d;
        d.u8(sendType); d.packedGuid(e.creator); d.u64(e.id); d.str(e.title); d.str(e.description); d.u8(e.type);
        d.u8(0); d.u32(kLocalCalendarMaxInvites); d.i32(e.dungeonId); d.u32(e.flags); d.u32(pack(e.eventTime));
        d.u32(pack(e.timezoneTime)); d.u32(e.guildId); d.u32(uint32_t(list.size()));
        for (const auto& i : list) {
            d.packedGuid(i.invitee); d.u8(levelOf(i.invitee)); d.u8(i.status); d.u8(i.rank);
            d.u8(e.guildEvent() && e.guildId == guildOf(i.invitee)); d.u64(i.id); d.u32(pack(i.statusTime)); d.str(i.text);
        }
        emit(guid, LocalCalendarPacket::SendEvent, std::move(d.bytes));
    }
    void updatedAlert(const LocalCalendarEvent& e, int64_t oldTime) {
        LocalCalendarWriter d;
        d.u8(1); d.u64(e.id); d.u32(pack(oldTime)); d.u32(e.flags); d.u32(pack(e.eventTime)); d.u8(e.type);
        d.i32(e.dungeonId); d.str(e.title); d.str(e.description); d.u8(0); d.u32(kLocalCalendarMaxInvites); d.u32(0);
        toRelatives(e, LocalCalendarPacket::EventUpdatedAlert, d.bytes);
    }
    void eventStatus(const LocalCalendarEvent& e, const LocalCalendarInvite& i) {
        LocalCalendarWriter d;
        d.packedGuid(i.invitee); d.u64(e.id); d.u32(pack(e.eventTime)); d.u32(e.flags); d.u8(i.status); d.u8(i.rank);
        d.u32(pack(i.statusTime));
        toRelatives(e, LocalCalendarPacket::EventStatus, d.bytes);
    }
    void removedAlert(const LocalCalendarEvent& e) {
        LocalCalendarWriter d; d.u8(1); d.u64(e.id); d.u32(pack(e.eventTime));
        toRelatives(e, LocalCalendarPacket::EventRemovedAlert, d.bytes);
    }
    void inviteRemoved(const LocalCalendarEvent& e, const LocalCalendarInvite& i, uint32_t flags) {
        LocalCalendarWriter d; d.packedGuid(i.invitee); d.u64(i.eventId); d.u32(flags); d.u8(1);
        toRelatives(e, LocalCalendarPacket::EventInviteRemoved, d.bytes);
    }
    void inviteRemovedAlert(uint64_t guid, const LocalCalendarEvent& e, uint8_t status) {
        LocalCalendarWriter d; d.u64(e.id); d.u32(pack(e.eventTime)); d.u32(e.flags); d.u8(status);
        emit(guid, LocalCalendarPacket::EventInviteRemovedAlert, std::move(d.bytes));
    }
    void clearPendingAction(uint64_t guid) { emit(guid, LocalCalendarPacket::ClearPendingAction, {}); }
    void commandResult(uint64_t guid, uint32_t err, const std::string& param = {}) {
        LocalCalendarWriter d; d.u32(0); d.u8(0);
        if (err == 4 || err == 10 || err == kLocalCalendarErrIgnoringYou) d.str(param); else d.u8(0);
        d.u32(err);
        emit(guid, LocalCalendarPacket::CommandResult, std::move(d.bytes));
    }

    LocalCalendarWorld w_;
    std::vector<LocalCalendarEvent> events_;
    std::map<uint64_t, std::vector<LocalCalendarInvite>> invites_;
    std::deque<uint64_t> freeEventIds_, freeInviteIds_;
    uint64_t maxEventId_ = 0, maxInviteId_ = 0;
    std::map<uint64_t, int64_t> cooldowns_;
};

// The body of a CMSG_CALENDAR_* packet as the client wrote it.
struct LocalCalendarReader {
    const std::vector<uint8_t>& b;
    size_t at = 0;
    bool ok = true;
    explicit LocalCalendarReader(const std::vector<uint8_t>& bytes) : b(bytes) {}
    uint8_t u8() { if (at + 1 > b.size()) { ok = false; return 0; } return b[at++]; }
    uint32_t u32() { uint32_t v = 0; for (int i = 0; i < 4; ++i) v |= uint32_t(u8()) << (8 * i); return v; }
    uint64_t u64() { uint64_t v = 0; for (int i = 0; i < 8; ++i) v |= uint64_t(u8()) << (8 * i); return v; }
    std::string str() {
        std::string out;
        while (true) { if (at >= b.size()) { ok = false; return out; } const char c = char(b[at++]); if (!c) return out; out.push_back(c); }
    }
    uint64_t packedGuid() {
        const uint8_t mask = u8(); uint64_t g = 0;
        for (int i = 0; i < 8; ++i) if (mask & (1u << i)) g |= uint64_t(u8()) << (8 * i);
        return g;
    }
};
// What CalendarHandler looks up outside the calendar.
struct LocalCalendarInvitee { uint64_t guid = 0; bool sameTeam = true, ignoresYou = false; uint32_t guildId = 0; };
struct LocalCalendarRequestContext {
    int64_t now = 0;                 // GameTime in the realm's local seconds
    uint32_t unixNow = 0;            // the server time of SMSG_CALENDAR_SEND_CALENDAR
    std::function<LocalCalendarInvitee(const std::string&)> findByName;  // FindPlayerByName / CharacterCache
    std::vector<LocalCalendarLockout> lockouts;
    std::vector<LocalCalendarRaidReset> resets;
    uint32_t relationTime = 1135814400u + 4u * 3600u;   // Instance.ResetTimeRelativeTimestamp + ResetTimeHour
    std::function<std::vector<LocalCalendar::MemberRow>()> guildMembers;
    std::function<std::vector<uint64_t>(uint32_t)> arenaTeamMembers;
    std::vector<LocalCalendarHoliday> holidays;
};
inline bool localCalendarUtf8(const std::string& s) {
    for (size_t i = 0; i < s.size();) {
        const auto c = uint8_t(s[i]);
        const size_t n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
        if (!n || i + n > s.size()) return false;
        for (size_t k = 1; k < n; ++k) if ((uint8_t(s[i + k]) & 0xC0) != 0x80) return false;
        i += n;
    }
    return true;
}
// WorldSession::HandleCalendar*: read the body, then the same steps against the calendar.
// A body that cannot be read whole is dropped, as a ByteBufferException drops the packet.
inline bool localCalendarHandle(LocalCalendar& cal, uint64_t guid, LocalCalendarRequest kind, const std::vector<uint8_t>& body,
                                const LocalCalendarRequestContext& ctx) {
    LocalCalendarReader r(body);
    switch (kind) {
    case LocalCalendarRequest::GetCalendar:
        cal.getCalendar(guid, ctx.now, ctx.lockouts, ctx.resets, ctx.relationTime, ctx.unixNow, ctx.holidays);
        return true;
    case LocalCalendarRequest::GetEvent: {
        const auto eventId = r.u64();
        if (!r.ok) return false;
        cal.getEvent(guid, eventId);
        return true;
    }
    case LocalCalendarRequest::GuildFilter: {
        const auto minLevel = r.u32(), maxLevel = r.u32(), minRank = r.u32();
        if (!r.ok) return false;
        if (ctx.guildMembers) { const auto rows = ctx.guildMembers(); if (!rows.empty()) cal.guildFilter(guid, minLevel, maxLevel, minRank, rows); }
        return true;
    }
    case LocalCalendarRequest::ArenaTeam: {
        const auto team = r.u32();
        if (!r.ok) return false;
        if (ctx.arenaTeamMembers) { const auto rows = ctx.arenaTeamMembers(team); if (!rows.empty()) cal.arenaTeam(guid, rows); }
        return true;
    }
    case LocalCalendarRequest::AddEvent:
    case LocalCalendarRequest::UpdateEvent: {
        uint64_t eventId = 0;
        if (kind == LocalCalendarRequest::UpdateEvent) { eventId = r.u64(); r.u64(); }
        const auto title = r.str(), description = r.str();
        const uint8_t type = r.u8(); r.u8(); r.u32();   // repeatable, maxInvites
        const auto dungeonId = int32_t(r.u32());
        const auto eventTime = localCalendarUnpackSeconds(r.u32()), timezoneTime = localCalendarUnpackSeconds(r.u32());
        const auto flags = r.u32();
        if (!r.ok) return false;
        if (!localCalendarUtf8(title) || title.size() > 31 || !localCalendarUtf8(description) || description.size() > 255) return false;
        if (kind == LocalCalendarRequest::UpdateEvent)
            return cal.updateEvent(guid, ctx.now, eventId, title, description, type, dungeonId, eventTime, timezoneTime, flags);
        std::vector<LocalCalendar::InviteRow> invites;
        bool readable = true;
        if (!(flags & kLocalCalendarFlagWithoutInvites)) {
            const auto count = r.u32();
            for (uint32_t i = 0; r.ok && i < count && i < kLocalCalendarMaxInvites; ++i) {
                LocalCalendar::InviteRow row; row.invitee = r.packedGuid(); row.status = r.u8(); row.rank = r.u8();
                invites.push_back(row);
            }
            readable = r.ok;
        }
        return cal.addEvent(guid, ctx.now, title, description, type, dungeonId, eventTime, timezoneTime, flags, invites, readable) != 0;
    }
    case LocalCalendarRequest::RemoveEvent: {
        const auto eventId = r.u64();
        if (!r.ok) return false;
        return cal.removeEvent(eventId, guid);
    }
    case LocalCalendarRequest::CopyEvent: {
        const auto eventId = r.u64(); r.u64();
        const auto eventTime = localCalendarUnpackSeconds(r.u32());
        if (!r.ok) return false;
        return cal.copyEvent(guid, ctx.now, eventId, eventTime) != 0;
    }
    case LocalCalendarRequest::EventInvite: {
        const auto eventId = r.u64(), inviteId = r.u64();
        const auto name = r.str();
        const bool preInvite = r.u8(), guildEvent = r.u8();
        if (!r.ok) return false;
        const auto who = ctx.findByName ? ctx.findByName(name) : LocalCalendarInvitee{};
        return cal.inviteToEvent(guid, eventId, inviteId, who.guid, who.sameTeam, who.ignoresYou, name, preInvite, guildEvent);
    }
    case LocalCalendarRequest::EventSignup: {
        const auto eventId = r.u64();
        const bool tentative = r.u8();
        if (!r.ok) return false;
        return cal.signup(guid, ctx.now, eventId, tentative);
    }
    case LocalCalendarRequest::EventRsvp: {
        const auto eventId = r.u64(), inviteId = r.u64();
        const auto status = r.u32();
        if (!r.ok) return false;
        return cal.rsvp(guid, ctx.now, eventId, inviteId, status);
    }
    case LocalCalendarRequest::EventRemoveInvite: {
        const auto invitee = r.packedGuid();
        const auto inviteId = r.u64(); r.u64();
        const auto eventId = r.u64();
        if (!r.ok) return false;
        return cal.removeInvite(guid, eventId, inviteId, invitee);
    }
    case LocalCalendarRequest::EventStatus:
    case LocalCalendarRequest::EventModeratorStatus: {
        const auto invitee = r.packedGuid();
        const auto eventId = r.u64(), inviteId = r.u64(); r.u64();
        const auto value = r.u8();
        if (!r.ok) return false;
        if (kind == LocalCalendarRequest::EventStatus) return cal.setStatus(guid, ctx.now, eventId, inviteId, invitee, value);
        return cal.setModerator(guid, eventId, inviteId, value);
    }
    case LocalCalendarRequest::Complain:
        return true;   // CONFIG_LOGSPAMREPORTS only writes a spam report row
    case LocalCalendarRequest::GetNumPending:
        cal.getNumPending(guid);
        return true;
    }
    return false;
}

} // namespace wowee::game
