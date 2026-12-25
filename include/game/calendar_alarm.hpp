#pragma once
// P19 CALENDAR_EVENT_ALARM (title, hour, minute): GameTime.lua prints CALENDAR_EVENT_ALARM_MESSAGE ("%s begins in
// 15 minutes.") when the client raises it, once for each calendar event the player is on that starts within the next
// fifteen minutes. The events are SMSG_CALENDAR_SEND_CALENDAR's (CalendarMgr sends the player's own and invited ones);
// their start is the realm's local time, compared with this machine's local clock as CalendarGetDate does.
#include "game/calendar_data.hpp"
#include <ctime>
#include <set>
#include <vector>

namespace wowee::game {

inline constexpr int kCalendarAlarmLeadSeconds = 15 * 60;

/// The local time_t of a WowDate (seconds zero), or -1 for "no date" (1 January 2000, packed zero).
inline std::time_t calendarLocalTime(const WowDate& d) {
    if (d.yearSince2000 == 0 && d.month == 1 && d.day == 1 && d.hour == 0 && d.minute == 0) return -1;
    std::tm t{};
    t.tm_year = d.fullYear() - 1900; t.tm_mon = d.month - 1; t.tm_mday = d.day;
    t.tm_hour = d.hour; t.tm_min = d.minute; t.tm_isdst = -1;
    return std::mktime(&t);
}

/// The events whose alarm is due at `now`: starting after now and no more than fifteen minutes away, not yet alarmed.
/// Each one returned is recorded in `alarmed`, so an event rings once.
inline std::vector<const CalendarEvent*> calendarAlarmsDue(const std::vector<CalendarEvent>& events, std::time_t now,
                                                          std::set<uint64_t>& alarmed) {
    std::vector<const CalendarEvent*> due;
    for (const auto& e : events) {
        const std::time_t start = calendarLocalTime(e.eventTime);
        if (start < 0 || start <= now || start - now > kCalendarAlarmLeadSeconds) continue;
        if (!alarmed.insert(e.eventId).second) continue;
        due.push_back(&e);
    }
    return due;
}

} // namespace wowee::game
