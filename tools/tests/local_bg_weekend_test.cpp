// 4.967 the battleground Call to Arms weekends: a Looping Holidays.dbc row resolved like
// GameEventMgr::SetHolidayEventTime / HolidayDateCalculator::FindLoopingStartTime, the map's
// weekend event and Battleground::GetBonusHonorFromKill.
#include "game/local_world_event.hpp"
#include "game/local_wsg_rewards.hpp"
#include <cassert>
#include <iostream>

using namespace wowee::game;

int main() {
    // Holidays.dbc 283 (build 12340): stages 96 h and 912 h, Date[0] 0x07967800 (2007-10-26 00:00), Looping.
    LocalHolidayDefinition av; av.id = 283; av.durationHours[0] = 96; av.durationHours[1] = 912; av.dates[0] = 0x07967800; av.looping = 1;
    const std::vector<LocalHolidayDefinition> holidays{av};
    LocalWorldEventSchedule event; event.id = 0x70000000u | 18; event.name = "Call to Arms: Alterac Valley!";
    event.clock = LocalWorldEventClock::Holiday; event.holidayId = 283; event.holidayStage = 1;
    assert(validLocalWorldEventSchedule(event));
    const auto at = [&](int64_t seconds) {
        const int64_t days = seconds / 86400, rest = seconds % 86400;
        // civil date from days since 1970 (inverse of localCivilDays)
        const int64_t z = days + 719468, era = (z >= 0 ? z : z - 146096) / 146097;
        const unsigned doe = unsigned(z - era * 146097), yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
        const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
        LocalCalendarTime t; t.day = doy - (153 * mp + 2) / 5 + 1; t.month = mp < 10 ? mp + 3 : mp - 9;
        t.year = int(int64_t(yoe) + era * 400 + (t.month <= 2)); t.hour = unsigned(rest / 3600); t.minute = unsigned(rest % 3600 / 60);
        bool resolved = false; const bool active = localHolidayEventActive(event, holidays, t, resolved);
        assert(resolved); return active;
    };
    const int64_t anchor = localDateSeconds(2007, 10, 26), period = 1008 * 3600;
    const int64_t k = (localDateSeconds(2026, 10, 28) - anchor) / period;
    assert(at(anchor + k * period + 3600));              // a weekend running: the first 96 hours
    assert(at(anchor + k * period + 95 * 3600 + 3540));
    assert(!at(anchor + k * period + 96 * 3600));         // stage 2's 912 hours are the gap
    assert(!at(anchor + k * period - 3600));
    assert(at(anchor + (k + 1) * period));                // six weeks later again
    auto nonLooping = av; nonLooping.looping = 0;          // no date rule: unresolved, never active
    LocalCalendarTime now; now.year = 2026; now.month = 10; now.day = 28; bool resolved = true;
    assert(!localHolidayEventActive(event, {nonLooping}, now, resolved) && !resolved);

    assert(localBgBonusHonorFromKill(80, 30) == 3720 && localBgBonusHonorFromKill(80, 15) == 1860);
    assert(localBgBonusHonorFromKill(85, 5) == 620 && localBgBonusHonorFromKill(39, 5) == 303);
    assert(localBattlegroundWeekendEvent(30).event == 18 && localBattlegroundWeekendEvent(489).event == 19 &&
           localBattlegroundWeekendEvent(529).event == 20 && localBattlegroundWeekendEvent(566).event == 21 &&
           localBattlegroundWeekendEvent(607).event == 53 && localBattlegroundWeekendEvent(628).event == 54 &&
           !localBattlegroundWeekendEvent(559).event);
    assert(localBattlegroundWeekendEvent(489).quests[0] == 11338);
    std::cout << "PASS battleground weekend: looping Call to Arms holiday window, six-week period, bonus honor by bracket, map events\n";
}
