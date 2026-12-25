#pragma once
#include <cmath>
#include <cstdint>
#include <ctime>
#include <vector>

namespace wowee::game {

// holiday start dates, pinned to AzerothCore 4e80596
// Events/HolidayDateCalculator.h/.cpp: the rule table, Computus Easter, Nth
// weekday / weekday-on-or-after, Meeus new moon (Lunar New Year), equinox and
// solstice, Darkmoon Faire rotation, the packed date format and the stage /
// looping start-time lookups. Same constants, same order of operations, same
// quirks (Darkmoon rules ignore their offset in localHolidayDate, the Darkmoon
// date list stops after 2030, the astronomy uses a fixed DeltaT of 70 s).
enum class LocalHolidayCalc {
    FixedDate,          // Same month/day every year (e.g., Dec 25)
    NthWeekday,         // Nth weekday of month (e.g., 4th Thursday of Nov)
    EasterOffset,       // Days relative to Easter Sunday
    LunarNewYear,       // Chinese New Year (new moon between Jan 21 - Feb 20)
    WeekdayOnOrAfter,   // First weekday on or after a date (e.g., first Monday on or after Feb 3)
    AutumnEquinox,      // Days relative to autumn equinox (offset in days)
    WinterSolstice,     // Days relative to winter solstice (offset in days)
    DarkmoonFaire,      // First Sunday of months matching (month % 3 == locationOffset)
};
enum class LocalHolidayWeekday { Sunday = 0, Monday, Tuesday, Wednesday, Thursday, Friday, Saturday };

struct LocalHolidayRule {
    uint32_t holidayId;
    LocalHolidayCalc type;
    int month;      // 1-12 (DarkmoonFaire: the location offset)
    int day;        // FixedDate: day of month. NthWeekday: which occurrence (1-5)
    int weekday;    // NthWeekday/WeekdayOnOrAfter: 0=Sunday through 6=Saturday
    int offset;     // days added after the base date (can be negative)
};

inline constexpr double kLocalHolidayPi = 3.14159265358979323846;
inline constexpr double kLocalHolidayDegToRad = kLocalHolidayPi / 180.0;
inline double localHolidaySind(double deg) { return std::sin(deg * kLocalHolidayDegToRad); }

// mktime() rejects pre-1970 dates on MSVC; these helpers normalize without it.
inline bool localHolidayIsLeapYear(int year) { return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0); }
inline int localHolidayDaysInMonth(int year, int month) {
    static constexpr int table[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return (month == 2 && localHolidayIsLeapYear(year)) ? 29 : table[month - 1];
}
// Folds tm_mon/tm_mday overflow into a valid date and sets tm_wday (other fields untouched).
inline void localHolidayNormalizeDate(std::tm& date) {
    int year = date.tm_year + 1900, month = date.tm_mon + 1, day = date.tm_mday;
    while (month > 12) { month -= 12; ++year; }
    while (month < 1) { month += 12; --year; }
    while (day > localHolidayDaysInMonth(year, month)) {
        day -= localHolidayDaysInMonth(year, month);
        if (++month > 12) { month = 1; ++year; }
    }
    while (day < 1) {
        if (--month < 1) { month = 12; --year; }
        day += localHolidayDaysInMonth(year, month);
    }
    date.tm_year = year - 1900; date.tm_mon = month - 1; date.tm_mday = day;
    // Zeller's congruence; remap 0=Sat to POSIX 0=Sun.
    int zy = year, zm = month;
    if (zm < 3) { zm += 12; --zy; }
    const int K = zy % 100, J = zy / 100;
    const int h = (day + (13 * (zm + 1)) / 5 + K + K / 4 + J / 4 + 5 * J) % 7;
    date.tm_wday = (h + 6) % 7;
}
inline std::tm localHolidayMakeDate(int year, int month, int day) {
    std::tm r{};
    r.tm_year = year - 1900; r.tm_mon = month - 1; r.tm_mday = day;
    localHolidayNormalizeDate(r);
    return r;
}

// The static rule table, in source order; ids are Holidays.dbc (SharedDefines.h HolidayIds).
inline const std::vector<LocalHolidayRule>& localHolidayRules() {
    using C = LocalHolidayCalc;
    static const std::vector<LocalHolidayRule> rules = {
        {327, C::LunarNewYear, 0, 0, 0, -1},                                   // HOLIDAY_LUNAR_FESTIVAL: Chinese New Year - 1 day
        {423, C::WeekdayOnOrAfter, 2, 3, int(LocalHolidayWeekday::Monday), 0},  // HOLIDAY_LOVE_IS_IN_THE_AIR: first Monday on/after Feb 3
        {181, C::EasterOffset, 0, 0, 0, 1},                                    // HOLIDAY_NOBLEGARDEN: Easter + 1 day
        {201, C::WeekdayOnOrAfter, 4, 25, int(LocalHolidayWeekday::Monday), 0}, // HOLIDAY_CHILDRENS_WEEK: first Monday on/after Apr 25
        {341, C::FixedDate, 6, 21, 0, 0},                                      // HOLIDAY_FIRE_FESTIVAL: Jun 21
        {62, C::FixedDate, 7, 4, 0, 0},                                        // HOLIDAY_FIREWORKS_SPECTACULAR: Jul 4
        {398, C::FixedDate, 9, 19, 0, 0},                                      // HOLIDAY_PIRATES_DAY: Sep 19
        {372, C::FixedDate, 9, 13, 0, 0},                                      // HOLIDAY_BREWFEST: Sep 13 (prep; main event Sep 20)
        {321, C::AutumnEquinox, 0, 0, 0, -2},                                  // HOLIDAY_HARVEST_FESTIVAL: autumn equinox - 2 days
        {324, C::FixedDate, 10, 18, 0, 0},                                     // HOLIDAY_HALLOWS_END: Oct 18
        {409, C::FixedDate, 11, 1, 0, 0},                                      // HOLIDAY_DAY_OF_DEAD: Nov 1
        {404, C::NthWeekday, 11, 4, int(LocalHolidayWeekday::Thursday), -4},   // HOLIDAY_PILGRIMS_BOUNTY: 4th Thursday of Nov - 4 days
        {141, C::WinterSolstice, 0, 0, 0, -6},                                 // HOLIDAY_FEAST_OF_WINTER_VEIL: winter solstice - 6 days
        // Darkmoon Faire: month holds the location offset; offset -2 (building phase on Friday).
        {374, C::DarkmoonFaire, 0, 0, 0, -2},                                  // HOLIDAY_DARKMOON_FAIRE_ELWYNN: Mar, Jun, Sep, Dec
        {375, C::DarkmoonFaire, 1, 0, 0, -2},                                  // HOLIDAY_DARKMOON_FAIRE_THUNDER: Jan, Apr, Jul, Oct
        {376, C::DarkmoonFaire, 2, 0, 0, -2},                                  // HOLIDAY_DARKMOON_FAIRE_SHATTRATH: Feb, May, Aug, Nov
    };
    return rules;
}

// Anonymous Gregorian algorithm (Computus).
inline std::tm localHolidayEasterSunday(int year) {
    const int a = year % 19, b = year / 100, c = year % 100, d = b / 4, e = b % 4;
    const int f = (b + 8) / 25, g = (b - f + 1) / 3, h = (19 * a + b - d - g + 15) % 30;
    const int i = c / 4, k = c % 4, l = (32 + 2 * e + 2 * i - h - k) % 7;
    const int m = (a + 11 * h + 22 * l) / 451;
    const int month = (h + l - 7 * m + 114) / 31, day = ((h + l - 7 * m + 114) % 31) + 1;
    return localHolidayMakeDate(year, month, day);
}
inline std::tm localHolidayNthWeekday(int year, int month, LocalHolidayWeekday weekday, int n) {
    std::tm date = localHolidayMakeDate(year, month, 1);
    const int daysUntilWeekday = (int(weekday) - date.tm_wday + 7) % 7;
    date.tm_mday = 1 + daysUntilWeekday + (n - 1) * 7;
    localHolidayNormalizeDate(date);
    return date;
}
inline std::tm localHolidayWeekdayOnOrAfter(int year, int month, int day, LocalHolidayWeekday weekday) {
    std::tm date = localHolidayMakeDate(year, month, day);
    date.tm_mday += (int(weekday) - date.tm_wday + 7) % 7;
    localHolidayNormalizeDate(date);
    return date;
}

// Julian Day conversions (Meeus).
inline double localHolidayDateToJulianDay(int year, int month, double day) {
    if (month <= 2) { year -= 1; month += 12; }
    const int A = year / 100, B = 2 - A + (A / 4);
    return std::floor(365.25 * (year + 4716)) + std::floor(30.6001 * (month + 1)) + day + B - 1524.5;
}
inline void localHolidayJulianDayToDate(double jd, int& year, int& month, int& day) {
    jd += 0.5;
    const int Z = int(jd);
    int A = Z;
    if (Z >= 2299161) {
        const int alpha = int((Z - 1867216.25) / 36524.25);
        A = Z + 1 + alpha - (alpha / 4);
    }
    const int B = A + 1524, C = int((B - 122.1) / 365.25), D = int(365.25 * C), E = int((B - D) / 30.6001);
    day = B - D - int(30.6001 * E);
    month = (E < 14) ? E - 1 : E - 13;
    year = (month > 2) ? C - 4716 : C - 4715;
}
// New moon JDE for lunation k (Meeus "Astronomical Algorithms" chapter 49).
inline double localHolidayNewMoon(double k) {
    const double T = k / 1236.85, T2 = T * T, T3 = T2 * T, T4 = T3 * T;
    const double JDE = 2451550.09766 + 29.530588861 * k + 0.00015437 * T2 - 0.000000150 * T3 + 0.00000000073 * T4;
    const double E = 1.0 - 0.002516 * T - 0.0000074 * T2, E2 = E * E;
    const double M = 2.5534 + 29.10535670 * k - 0.0000014 * T2 - 0.00000011 * T3;
    const double MPrime = 201.5643 + 385.81693528 * k + 0.0107582 * T2 + 0.00001238 * T3 - 0.000000058 * T4;
    const double F = 160.7108 + 390.67050284 * k - 0.0016118 * T2 - 0.00000227 * T3 + 0.000000011 * T4;
    const double Omega = 124.7746 - 1.56375588 * k + 0.0020672 * T2 + 0.00000215 * T3;
    const auto s = localHolidaySind;
    double correction =
        - 0.40720 * s(MPrime)
        + 0.17241 * E * s(M)
        + 0.01608 * s(2 * MPrime)
        + 0.01039 * s(2 * F)
        + 0.00739 * E * s(MPrime - M)
        - 0.00514 * E * s(MPrime + M)
        + 0.00208 * E2 * s(2 * M)
        - 0.00111 * s(MPrime - 2 * F)
        - 0.00057 * s(MPrime + 2 * F)
        + 0.00056 * E * s(2 * MPrime + M)
        - 0.00042 * s(3 * MPrime)
        + 0.00042 * E * s(M + 2 * F)
        + 0.00038 * E * s(M - 2 * F)
        - 0.00024 * E * s(2 * MPrime - M)
        - 0.00017 * s(Omega);
    // Planetary corrections (Table 49.B).
    const double A1 = 299.77 + 0.107408 * k - 0.009173 * T2, A2 = 251.88 + 0.016321 * k,
        A3 = 251.83 + 26.651886 * k, A4 = 349.42 + 36.412478 * k, A5 = 84.66 + 18.206239 * k,
        A6 = 141.74 + 53.303771 * k, A7 = 207.14 + 2.453732 * k, A8 = 154.84 + 7.306860 * k,
        A9 = 34.52 + 27.261239 * k, A10 = 207.19 + 0.121824 * k, A11 = 291.34 + 1.844379 * k,
        A12 = 161.72 + 24.198154 * k, A13 = 239.56 + 25.513099 * k, A14 = 331.55 + 3.592518 * k;
    correction += 0.000325 * s(A1) + 0.000165 * s(A2) + 0.000164 * s(A3)
                + 0.000126 * s(A4) + 0.000110 * s(A5) + 0.000062 * s(A6)
                + 0.000060 * s(A7) + 0.000056 * s(A8) + 0.000047 * s(A9)
                + 0.000042 * s(A10) + 0.000040 * s(A11) + 0.000037 * s(A12)
                + 0.000035 * s(A13) + 0.000023 * s(A14);
    return JDE + correction;
}
// Chinese New Year: the new moon (China Standard Time) in [Jan 21, Feb 21).
inline std::tm localHolidayLunarNewYear(int year) {
    const double jan21JD = localHolidayDateToJulianDay(year, 1, 21.0);
    const double feb21JD = localHolidayDateToJulianDay(year, 2, 21.0);
    const double k = std::floor((year - 2000.0) * 12.3685);
    for (int i = -2; i <= 2; ++i) {
        double nmJD = localHolidayNewMoon(k + i) - 70.0 / 86400.0;   // TT -> UT, DeltaT ~70 s
        nmJD += 8.0 / 24.0;                                         // UTC+8
        if (nmJD >= jan21JD && nmJD < feb21JD) {
            int y, m, d;
            localHolidayJulianDayToDate(nmJD, y, m, d);
            return localHolidayMakeDate(y, m, d);
        }
    }
    return localHolidayMakeDate(year, 1, 25);   // fallback (never hit for 2000-2031)
}
// Shared tail of the equinox/solstice (Meeus chapter 27, abridged periodic terms).
inline std::tm localHolidaySeasonDate(double JDE0) {
    const double T = (JDE0 - 2451545.0) / 36525.0;
    const double W = 35999.373 * T - 2.47;
    const double deltaLambda = 1.0 + 0.0334 * std::cos(W * kLocalHolidayDegToRad)
                             + 0.0007 * std::cos(2.0 * W * kLocalHolidayDegToRad);
    const auto c = [](double deg) { return std::cos(deg * kLocalHolidayDegToRad); };
    const double S = 485 * c(324.96 + 1934.136 * T)
                   + 203 * c(337.23 + 32964.467 * T)
                   + 199 * c(342.08 + 20.186 * T)
                   + 182 * c(27.85 + 445267.112 * T)
                   + 156 * c(73.14 + 45036.886 * T)
                   + 136 * c(171.52 + 22518.443 * T)
                   + 77 * c(222.54 + 65928.934 * T)
                   + 74 * c(296.72 + 3034.906 * T)
                   + 70 * c(243.58 + 9037.513 * T)
                   + 58 * c(119.81 + 33718.147 * T)
                   + 52 * c(297.17 + 150.678 * T)
                   + 50 * c(21.02 + 2281.226 * T);
    const double JDE = JDE0 + (0.00001 * S) / deltaLambda;
    int y, m, d;
    localHolidayJulianDayToDate(JDE, y, m, d);
    return localHolidayMakeDate(y, m, d);
}
inline std::tm localHolidayAutumnEquinox(int year) {
    const double Y = (year - 2000.0) / 1000.0, Y2 = Y * Y, Y3 = Y2 * Y, Y4 = Y3 * Y;
    return localHolidaySeasonDate(2451810.21715 + 365242.01767 * Y - 0.11575 * Y2 + 0.00337 * Y3 + 0.00078 * Y4);
}
inline std::tm localHolidayWinterSolstice(int year) {
    const double Y = (year - 2000.0) / 1000.0, Y2 = Y * Y, Y3 = Y2 * Y, Y4 = Y3 * Y;
    return localHolidaySeasonDate(2451900.05952 + 365242.74049 * Y - 0.06223 * Y2 - 0.00823 * Y3 + 0.00032 * Y4);
}

// CalculateHolidayDate. A DarkmoonFaire rule yields the first Sunday of its first
// month in the year and, as in the source, does not apply rule.offset.
inline std::tm localHolidayDate(const LocalHolidayRule& rule, int year) {
    std::tm result{};
    const auto shift = [&](std::tm d) {
        if (rule.offset != 0) { d.tm_mday += rule.offset; localHolidayNormalizeDate(d); }
        return d;
    };
    switch (rule.type) {
    case LocalHolidayCalc::FixedDate: result = localHolidayMakeDate(year, rule.month, rule.day); break;
    case LocalHolidayCalc::NthWeekday:
        result = shift(localHolidayNthWeekday(year, rule.month, LocalHolidayWeekday(rule.weekday), rule.day)); break;
    case LocalHolidayCalc::EasterOffset:
        result = localHolidayEasterSunday(year);
        result.tm_mday += rule.offset; localHolidayNormalizeDate(result); break;
    case LocalHolidayCalc::LunarNewYear: result = shift(localHolidayLunarNewYear(year)); break;
    case LocalHolidayCalc::WeekdayOnOrAfter:
        result = shift(localHolidayWeekdayOnOrAfter(year, rule.month, rule.day, LocalHolidayWeekday(rule.weekday))); break;
    case LocalHolidayCalc::AutumnEquinox: result = shift(localHolidayAutumnEquinox(year)); break;
    case LocalHolidayCalc::WinterSolstice: result = shift(localHolidayWinterSolstice(year)); break;
    case LocalHolidayCalc::DarkmoonFaire:
        for (int month = 1; month <= 12; ++month)
            if (month % 3 == rule.month) { result = localHolidayNthWeekday(year, month, LocalHolidayWeekday::Sunday, 1); break; }
        break;
    }
    return result;
}

// WoW packed date (ByteBuffer::AppendPackedTime): year-2000 << 24 (pre-2000 clamps to 0),
// month0 << 20, day0 << 14, wday << 11; hour and minute are left 0 as in the source.
inline uint32_t localHolidayPackDate(const std::tm& date) {
    const int year = date.tm_year + 1900;
    const uint32_t yearOffset = (year < 2000) ? 0 : uint32_t(year - 2000);
    return (yearOffset << 24) | (uint32_t(date.tm_mon) << 20) | (uint32_t(date.tm_mday - 1) << 14) |
           (uint32_t(date.tm_wday) << 11);
}
// UnpackDate: like the source, finishes with std::mktime (host local time zone,
// tm_isdst = 0) to fill tm_wday/tm_yday; on a DST-observing host this may shift the hour.
inline std::tm localHolidayUnpackDate(uint32_t packed) {
    std::tm result{};
    result.tm_year = int(((packed >> 24) & 0x1F) + 2000 - 1900);
    result.tm_mon = int((packed >> 20) & 0xF);
    result.tm_mday = int(((packed >> 14) & 0x3F) + 1);
    result.tm_wday = int((packed >> 11) & 0x7);
    result.tm_hour = int((packed >> 6) & 0x1F);
    result.tm_min = int(packed & 0x3F);
    std::mktime(&result);
    return result;
}
// GetPackedHolidayDate: 0 when the id has no rule.
inline uint32_t localHolidayPackedDate(uint32_t holidayId, int year) {
    for (const auto& rule : localHolidayRules())
        if (rule.holidayId == holidayId) return localHolidayPackDate(localHolidayDate(rule, year));
    return 0;
}
// GetDarkmoonFaireDates. locationOffset 0=Elwynn (Mar/Jun/Sep/Dec), 1=Mulgore (Jan/Apr/Jul/Oct),
// 2=Terokkar (Feb/May/Aug/Nov); dayOffset shifts each first Sunday. Years after 2030 are skipped.
inline std::vector<uint32_t> localHolidayDarkmoonDates(int locationOffset, int startYear, int numYears, int dayOffset = 0) {
    std::vector<uint32_t> dates;
    for (int year = startYear; year < startYear + numYears && year <= 2030; ++year)
        for (int month = 1; month <= 12; ++month) {
            if (month % 3 != locationOffset) continue;
            std::tm date = localHolidayNthWeekday(year, month, LocalHolidayWeekday::Sunday, 1);
            if (dayOffset != 0) { date.tm_mday += dayOffset; localHolidayNormalizeDate(date); }
            dates.push_back(localHolidayPackDate(date));
        }
    return dates;
}

// The packed date as a time_t via std::mktime with tm_isdst = -1, exactly as the
// source: host local time. (Our realm keeps local wall time as seconds-since-epoch
// read as UTC; on a UTC host the two agree.)
inline std::time_t localHolidayPackedToTime(uint32_t date) {
    std::tm timeInfo{};
    timeInfo.tm_year = int((date >> 24) & 0x1F) + 100;
    timeInfo.tm_mon = int((date >> 20) & 0xF);
    timeInfo.tm_mday = int((date >> 14) & 0x3F) + 1;
    timeInfo.tm_hour = int((date >> 6) & 0x1F);
    timeInfo.tm_min = int(date & 0x3F);
    timeInfo.tm_sec = 0;
    timeInfo.tm_isdst = -1;
    return std::mktime(&timeInfo);
}
// FindStartTimeForStage: the first listed date (stopping at a 0 entry) whose stage
// [start + stageOffset, + stageLengthMinutes) has not ended by curTime; returns
// start + stageOffset, or 0 when none.
inline std::time_t localHolidayFindStartTimeForStage(const uint32_t* packedDates, uint8_t numDates,
                                                     std::time_t stageOffset, uint32_t stageLengthMinutes,
                                                     std::time_t curTime) {
    for (uint8_t i = 0; i < numDates && packedDates[i]; ++i) {
        const std::time_t startTime = localHolidayPackedToTime(packedDates[i]);
        if (curTime < startTime + stageOffset + std::time_t(stageLengthMinutes) * 60) return startTime + stageOffset;
    }
    return 0;
}
// FindLoopingStartTime: anchor + stageOffset rolled forward by whole occurenceMinutes
// periods to the latest occurrence not after curTime; 0 when the anchor is 0.
inline std::time_t localHolidayFindLoopingStartTime(uint32_t packedAnchor, std::time_t stageOffset,
                                                    uint32_t occurenceMinutes, std::time_t curTime) {
    if (!packedAnchor) return 0;
    std::time_t anchor = localHolidayPackedToTime(packedAnchor) + stageOffset;
    const std::time_t period = std::time_t(occurenceMinutes) * 60;
    if (period > 0 && anchor < curTime) anchor += ((curTime - anchor) / period) * period;
    return anchor;
}

} // namespace wowee::game
