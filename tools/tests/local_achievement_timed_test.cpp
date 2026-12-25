// 4.1895 timed achievement criteria (AchievementMgr::StartTimedAchievement / UpdateTimedAchievements /
// RemoveTimedAchievement) against the generated Achievement_Criteria rows: Make Quick Werk of Him (10 player,
// achievement 1856, criteria 7126: kill Patchwerk 16028 within 180 s of timer event 10286), Zombiefest! (1872,
// criteria 7180: 100 Risen Zombies 27737 within 60 s, started by the first kill - ACHIEVEMENT_TIMED_TYPE_CREATURE).
#include "game/local_achievements.hpp"
#include <cstdio>
#include <cstdlib>

using namespace wowee::game;

static int failures = 0;
static void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL: %s\n", what); ++failures; }
}
static const LocalAchievementCriteria* criteria(uint32_t id) {
    for (const auto& c : kLocalAchievementCriteria) if (c.id == id) return &c;
    return nullptr;
}
static uint32_t counter(const LocalRealmPlayer& p, uint32_t id) {
    const auto* progress = localAchievementProgress(p, id);
    return progress ? progress->counter : 0;
}

int main() {
    const auto* werk = criteria(7126);
    check(werk && werk->followed && werk->timedType == 1 && werk->timedMisc == 10286 && werk->timeLimit == 180, "7126 row is a followed EVENT 10286 / 180 s timer");
    const auto* zombie = criteria(7180);
    check(zombie && zombie->followed && zombie->timedType == 7 && zombie->timedMisc == 27737 && zombie->timeLimit == 60, "7180 row is a followed CREATURE 27737 / 60 s timer");
    if (!werk || !zombie) return 1;

    LocalAchievementContext naxx; naxx.mapId = 533; naxx.now = 1000; naxx.difficulty = 0; naxx.players = 10;
    {
        LocalRealmPlayer p;
        std::vector<uint32_t> earned;
        // CanUpdateCriteria: no timer, no progress.
        localAchievementUpdate(p, LocalAchievementType::KillCreature, 16028, 1, naxx, earned);
        check(counter(p, 7126) == 0 && earned.empty(), "kill without a running timer counts nothing");
        check(localAchievementStartTimed(p, 1, 10286), "event 10286 starts the timer");
        check(localAchievementTimer(p, 7126) && localAchievementTimer(p, 7126)->remainingMs == 180000, "timer at 180 s");
        check(!localAchievementStartTimed(p, 1, 10286), "a running timer does not restart");
        localAchievementTimersTick(p, 60000);
        check(localAchievementTimer(p, 7126) && localAchievementTimer(p, 7126)->remainingMs == 120000, "timer runs down");
        localAchievementUpdate(p, LocalAchievementType::KillCreature, 16028, 1, naxx, earned);
        check(counter(p, 7126) == 1, "kill inside the timer counts");
        check(std::find(earned.begin(), earned.end(), 1856u) != earned.end(), "Make Quick Werk of Him (10) earned");
        check(!localAchievementTimer(p, 7126), "a completed criteria drops its timer");
        check(!localAchievementStartTimed(p, 1, 10286), "a completed criteria never starts again");
    }
    {
        LocalRealmPlayer p;
        std::vector<uint32_t> earned;
        localAchievementStartTimed(p, 1, 10286);
        check(localAchievementTimersTick(p, 180000), "the timer runs out at 180 s");
        check(!localAchievementTimer(p, 7126), "the run-out timer is gone");
        localAchievementUpdate(p, LocalAchievementType::KillCreature, 16028, 1, naxx, earned);
        check(counter(p, 7126) == 0 && earned.empty(), "a kill after the timer ran out counts nothing");
        localAchievementStartTimed(p, 1, 10286);
        check(localAchievementStopTimed(p, 1, 10286) && !localAchievementTimer(p, 7126), "DoStopTimedAchievement drops the timer");
    }
    {
        // ACHIEVEMENT_TIMED_TYPE_CREATURE: KilledMonsterCredit starts the timer first, then counts the kill.
        LocalRealmPlayer p;
        std::vector<uint32_t> earned;
        LocalAchievementContext cos; cos.mapId = 595; cos.now = 1000; cos.difficulty = 1; cos.players = 5;
        for (int i = 0; i < 99; ++i) {
            localAchievementStartTimed(p, 7, 27737);
            localAchievementUpdate(p, LocalAchievementType::KillCreature, 27737, 1, cos, earned);
        }
        check(counter(p, 7180) == 99, "99 zombies inside the minute");
        localAchievementTimersTick(p, 60000);
        check(counter(p, 7180) == 0 && !localAchievementTimer(p, 7180), "the minute ran out: progress removed");
        for (int i = 0; i < 100; ++i) {
            localAchievementStartTimed(p, 7, 27737);
            localAchievementUpdate(p, LocalAchievementType::KillCreature, 27737, 1, cos, earned);
        }
        check(std::find(earned.begin(), earned.end(), 1872u) != earned.end(), "Zombiefest! earned with 100 inside the minute");
    }
    if (failures) { std::printf("%d failure(s)\n", failures); return 1; }
    std::printf("local achievement timed tests passed\n");
    return 0;
}
