#pragma once
#include <cstdint>
#include <limits>
#include <vector>
namespace wowee::game {
// Session-only committed counters. BonusHonor is committed WSG objective
// entitlement only; this is not a kill-honor ledger, rating or Save journal.
// Producers must commit the underlying action before updating a row.
// Damage is final mitigated damage BEFORE overkill; healing excludes overheal.
struct LocalPvpScoreRow {
    uint64_t guid=0,damageDone=0,healingDone=0;
    uint32_t killingBlows=0,deaths=0;
    // Host-committed BG objectives: WSG flag captures/returns or AB bases
    // assaulted/defended. The map selects the labels; never guest inputs.
    uint32_t flagCaptures=0,flagReturns=0;
    uint32_t bonusHonor=0; // Committed raw objective award, independent of currency cap.
    uint32_t honorableKills=0; // 4.890 SCORE_HONORABLE_KILLS (Battleground::HandleKillPlayer); never in an arena.
    // Alterac Valley's other three columns (graveyards use flagCaptures/flagReturns).
    uint32_t towersAssaulted=0,towersDefended=0,minesCaptured=0;
    bool operator==(const LocalPvpScoreRow&) const = default;
};
struct LocalPvpScoreCheckpoint {
    uint64_t match=0;
    std::vector<LocalPvpScoreRow> rows;
};
template<class T> inline void localPvpScoreAdd(T& total,T amount){
    total=amount>std::numeric_limits<T>::max()-total?std::numeric_limits<T>::max():total+amount;
}
} // namespace wowee::game
