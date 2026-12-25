#include "game/local_holiday_dates.hpp"
#include <cassert>
#include <cstdio>

using namespace wowee::game;

namespace {
bool is(const std::tm& t, int y, int m, int d) { return t.tm_year + 1900 == y && t.tm_mon + 1 == m && t.tm_mday == d; }
uint32_t packed(int y, int m, int d) { return localHolidayPackDate(localHolidayMakeDate(y, m, d)); }
const LocalHolidayRule& rule(uint32_t id) {
    for (const auto& r : localHolidayRules()) if (r.holidayId == id) return r;
    assert(false);
    return localHolidayRules().front();
}
} // namespace

int main() {
    // Easter Sunday (Computus) and Noblegarden = Easter + 1.
    assert(is(localHolidayEasterSunday(2024), 2024, 3, 31) && localHolidayEasterSunday(2024).tm_wday == 0);
    assert(is(localHolidayEasterSunday(2025), 2025, 4, 20));
    assert(is(localHolidayEasterSunday(2026), 2026, 4, 5));
    assert(is(localHolidayDate(rule(181), 2026), 2026, 4, 6));
    // Pilgrim's Bounty: 4th Thursday of November - 4 days.
    assert(is(localHolidayNthWeekday(2025, 11, LocalHolidayWeekday::Thursday, 4), 2025, 11, 27));
    assert(is(localHolidayDate(rule(404), 2025), 2025, 11, 23) && localHolidayDate(rule(404), 2025).tm_wday == 0);
    // Chinese New Year (Meeus new moon, CST) and Lunar Festival = CNY - 1.
    assert(is(localHolidayLunarNewYear(2024), 2024, 2, 10));
    assert(is(localHolidayLunarNewYear(2025), 2025, 1, 29));
    assert(is(localHolidayLunarNewYear(2026), 2026, 2, 17));
    assert(is(localHolidayDate(rule(327), 2024), 2024, 2, 9));
    assert(is(localHolidayDate(rule(327), 2025), 2025, 1, 28));
    assert(is(localHolidayDate(rule(327), 2026), 2026, 2, 16));
    // Love is in the Air: first Monday on/after Feb 3 (on the day itself when it is a Monday).
    assert(is(localHolidayDate(rule(423), 2026), 2026, 2, 9));
    assert(is(localHolidayDate(rule(423), 2025), 2025, 2, 3));
    // Equinox / solstice and their rules.
    assert(is(localHolidayAutumnEquinox(2026), 2026, 9, 23) && is(localHolidayDate(rule(321), 2026), 2026, 9, 21));
    assert(is(localHolidayWinterSolstice(2027), 2027, 12, 22) && is(localHolidayDate(rule(141), 2027), 2027, 12, 16));
    // Fixed dates and month overflow normalisation.
    assert(is(localHolidayDate(rule(62), 2026), 2026, 7, 4) && localHolidayDate(rule(62), 2026).tm_wday == 6);
    assert(is(localHolidayMakeDate(2024, 2, 30), 2024, 3, 1) && is(localHolidayMakeDate(2025, 1, 0), 2024, 12, 31));
    assert(is(localHolidayMakeDate(2025, 13, 1), 2026, 1, 1));
    // Darkmoon Faire rules give the first Sunday of the first month (the -2 offset is not applied here).
    assert(is(localHolidayDate(rule(374), 2026), 2026, 3, 1));
    assert(is(localHolidayDate(rule(375), 2026), 2026, 1, 4));
    assert(is(localHolidayDate(rule(376), 2026), 2026, 2, 1));
    // Darkmoon Faire Elwynn: first Sunday of Mar/Jun/Sep/Dec, minus 2 days (Friday).
    const auto elwynn = localHolidayDarkmoonDates(0, 2025, 2, -2);
    const std::vector<uint32_t> want = {packed(2025, 2, 28), packed(2025, 5, 30), packed(2025, 9, 5), packed(2025, 12, 5),
                                        packed(2026, 2, 27), packed(2026, 6, 5), packed(2026, 9, 4), packed(2026, 12, 4)};
    assert(elwynn == want);
    for (uint32_t p : elwynn) assert(((p >> 11) & 7) == 5);
    assert(localHolidayDarkmoonDates(1, 2026, 1)[0] == packed(2026, 1, 4));
    assert(localHolidayDarkmoonDates(2, 2029, 5).size() == 8);   // stops after 2030
    assert(localHolidayDarkmoonDates(0, 2031, 1).empty());

    // Packed format and round trip.
    const std::tm d = localHolidayMakeDate(2026, 2, 9);
    const uint32_t p = localHolidayPackDate(d);
    assert(p == (26u << 24 | 1u << 20 | 8u << 14 | 1u << 11));
    const std::tm u = localHolidayUnpackDate(p);
    assert(is(u, 2026, 2, 9) && u.tm_wday == 1 && localHolidayPackDate(u) == p);
    assert(localHolidayPackDate(localHolidayMakeDate(1999, 12, 31)) >> 24 == 0);
    assert(localHolidayPackedDate(423, 2026) == p);
    assert(localHolidayPackedDate(999, 2026) == 0);
    assert(localHolidayPackedDate(375, 2026) == packed(2026, 1, 4));

    // Every rule yields a valid date in its year for 2020..2030, and packs/unpacks losslessly.
    assert(localHolidayRules().size() == 16);
    for (const auto& r : localHolidayRules())
        for (int y = 2020; y <= 2030; ++y) {
            const std::tm t = localHolidayDate(r, y);
            assert(t.tm_year + 1900 == y && t.tm_mon >= 0 && t.tm_mon < 12);
            assert(t.tm_mday >= 1 && t.tm_mday <= localHolidayDaysInMonth(y, t.tm_mon + 1));
            assert(t.tm_wday >= 0 && t.tm_wday < 7);
            const uint32_t pk = localHolidayPackedDate(r.holidayId, y);
            assert(pk == localHolidayPackDate(t) && localHolidayPackDate(localHolidayUnpackDate(pk)) == pk);
        }

    // Stage start: first date whose stage has not ended yet; 0-terminated list.
    const uint32_t dates[] = {packed(2025, 2, 3), packed(2026, 2, 9), 0, packed(2027, 2, 8)};
    const std::time_t s25 = localHolidayPackedToTime(dates[0]), s26 = localHolidayPackedToTime(dates[1]);
    assert(s26 - s25 == std::time_t(371) * 86400);
    assert(localHolidayFindStartTimeForStage(dates, 4, 0, 60, s25) == s25);
    assert(localHolidayFindStartTimeForStage(dates, 4, 0, 60, s25 + 3599) == s25);
    assert(localHolidayFindStartTimeForStage(dates, 4, 0, 60, s25 + 3600) == s26);
    assert(localHolidayFindStartTimeForStage(dates, 4, 7200, 60, s25 + 3600) == s25 + 7200);
    assert(localHolidayFindStartTimeForStage(dates, 4, 0, 60, s26 + 3600) == 0);   // stops at the 0 entry
    assert(localHolidayFindStartTimeForStage(dates, 1, 0, 60, s25 + 3600) == 0);
    // Looping start: roll the anchor forward by whole periods, keeping its phase.
    assert(localHolidayFindLoopingStartTime(0, 0, 60, s25) == 0);
    assert(localHolidayFindLoopingStartTime(dates[0], 0, 60 * 24 * 7, s25 - 10) == s25);
    assert(localHolidayFindLoopingStartTime(dates[0], 0, 60 * 24 * 7, s25 + 15 * 86400) == s25 + 14 * 86400);
    assert(localHolidayFindLoopingStartTime(dates[0], 3600, 30, s25 + 3600 + 150 * 60 + 5) == s25 + 3600 + 150 * 60);
    assert(localHolidayFindLoopingStartTime(dates[0], 0, 0, s25 + 999) == s25);

    std::puts("local holiday dates test passed");
    return 0;
}
