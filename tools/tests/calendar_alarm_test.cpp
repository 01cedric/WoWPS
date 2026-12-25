// 4.1928 CALENDAR_EVENT_ALARM's timing (calendar_alarm.hpp): fifteen minutes ahead, once per event.
#include "game/calendar_alarm.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
static WowDate dateOf(std::time_t t) {
    const std::tm tm = *std::localtime(&t);
    WowDate d; d.yearSince2000 = tm.tm_year + 1900 - 2000; d.month = tm.tm_mon + 1; d.day = tm.tm_mday;
    d.hour = tm.tm_hour; d.minute = tm.tm_min; return d;
}
int main() {
    std::tm base{}; base.tm_year = 2026 - 1900; base.tm_mon = 10; base.tm_mday = 18; base.tm_hour = 19; base.tm_min = 0; base.tm_isdst = -1;
    const std::time_t now = std::mktime(&base);
    std::vector<CalendarEvent> events(4);
    events[0].eventId = 1; events[0].title = "Icecrown"; events[0].eventTime = dateOf(now + 14 * 60);   // in 14 minutes: rings
    events[1].eventId = 2; events[1].title = "Later"; events[1].eventTime = dateOf(now + 30 * 60);      // too far ahead
    events[2].eventId = 3; events[2].title = "Past"; events[2].eventTime = dateOf(now - 60);           // already begun
    events[3].eventId = 4; events[3].title = "Undated";                                                // packed zero: no date
    std::set<uint64_t> alarmed;
    auto due = calendarAlarmsDue(events, now, alarmed);
    assert(due.size() == 1 && due[0]->title == "Icecrown" && due[0]->eventTime.minute == 14);
    assert(calendarAlarmsDue(events, now + 60, alarmed).empty());                                      // once only
    due = calendarAlarmsDue(events, now + 16 * 60, alarmed);                                           // 14 min before "Later"
    assert(due.size() == 1 && due[0]->eventId == 2);
    std::cout << "PASS calendar alarm: fifteen minutes ahead, once per event, none for past or undated events" << std::endl;
}
