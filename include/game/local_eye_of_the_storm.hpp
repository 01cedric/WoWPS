#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace wowee::game {

// Host-owned Eye of the Storm objective state (4.902), pinned to AzerothCore
// 4e80596 BattlegroundEY.h/.cpp. Like LocalArathiBasin it holds the
// deterministic rules alone; the host feeds the capturing players around each
// tower and runs objects, guides and rewards from the events it drains.
inline constexpr uint32_t kLocalEyeOfTheStormMap = 566;
inline constexpr uint32_t kLocalEyMaxTeamScore = 1600;      // BG_EY_MAX_TEAM_SCORE
inline constexpr uint32_t kLocalEyNearVictoryScore = 1400;
inline constexpr uint32_t kLocalEyCheckMs = 2000;           // BG_EY_FPOINTS_CHECK_TIME
inline constexpr uint32_t kLocalEyTickMs = 2000;            // BG_EY_FPOINTS_TICK_TIME
inline constexpr uint32_t kLocalEyFlagRespawnMs = 10000;    // BG_EY_FLAG_RESPAWN_TIME
inline constexpr uint32_t kLocalEyFlagOnGroundMs = 10000;   // BG_EY_FLAG_ON_GROUND_TIME
inline constexpr float kLocalEyPointRadius = 50.0f;         // BG_EY_POINT_RADIUS
inline constexpr int kLocalEyMaxCapturers = 5;              // BG_EY_POINT_MAX_CAPTURERS_COUNT
inline constexpr int kLocalEyBarMiddle = 50, kLocalEyBarHorde = 0, kLocalEyBarNeutralLow = 30,
                     kLocalEyBarNeutralHigh = 70, kLocalEyBarAlliance = 100;
inline constexpr uint32_t kLocalEyHonorTickNormal = 260, kLocalEyHonorTickWeekend = 160;
inline constexpr uint32_t kLocalEyFlagSpell = 34976;        // BG_EY_NETHERSTORM_FLAG_SPELL
inline constexpr uint32_t kLocalEyDroppedFlagSpell = 34991; // BG_EY_PLAYER_DROPPED_FLAG_SPELL
inline constexpr std::array<uint32_t, 4> kLocalEyTickPoints = {1, 2, 5, 10};
inline constexpr std::array<uint32_t, 4> kLocalEyFlagPoints = {75, 85, 100, 500};

// Towers in BattlegroundEY's EY_POINTS order.
enum class LocalEyTowerId : uint8_t { FelReaver, BloodElf, DraeneiRuins, MageTower };
inline constexpr size_t kLocalEyTowerCount = 4;
struct LocalEyPosition { float x, y, z, orientation; };
// The tower cap points (type 29, data radius 50) whose distance counts the capturers.
inline constexpr std::array<LocalEyPosition, 4> kLocalEyTowerCapPositions = {{
    {2024.600708f, 1742.819580f, 1195.157715f, 2.443461f},
    {2050.493164f, 1372.235962f, 1194.563477f, 1.710423f},
    {2301.010498f, 1386.931641f, 1197.183472f, 1.570796f},
    {2282.121582f, 1760.006958f, 1189.707153f, 1.919862f},
}};
inline constexpr std::array<uint32_t, 4> kLocalEyTowerCapEntries = {184081, 184080, 184083, 184082};
// The capture area triggers (AT 4514/4476/4518/4516, radius 3) a flag carrier enters.
inline constexpr std::array<LocalEyPosition, 4> kLocalEyCaptureTriggers = {{
    {2044.0f, 1729.73f, 1190.03f, 0}, {2048.48f, 1393.6f, 1194.54f, 0},
    {2286.56f, 1402.36f, 1197.29f, 0}, {2284.78f, 1731.12f, 1190.08f, 0},
}};
inline constexpr float kLocalEyCaptureTriggerRadius = 3.0f;
inline constexpr std::array<uint32_t, 4> kLocalEyTowerGraveyards = {1105, 1106, 1107, 1108};
inline constexpr std::array<uint32_t, 2> kLocalEyStartingGraveyards = {1103, 1104};
inline constexpr LocalEyPosition kLocalEyFlagStand = {2174.782227f, 1569.054688f, 1160.361938f, -1.448624f};
inline constexpr uint32_t kLocalEyFlagStandEntry = 184141, kLocalEyDroppedFlagEntry = 184142, kLocalEyCapturedFlagEntry = 184493;
// the tower power-ups: one of Buff_Entries (speed, restoration, berserking) at each tower's
// buff area trigger (AT_FEL_REAVER_BUFF 4569, AT_BLOOD_ELF_BUFF 4568, AT_DRAENEI_RUINS_BUFF 4571,
// AT_MAGE_TOWER_BUFF 4570, AreaTrigger.dbc), orientation 0.907571; m_BuffChange picks the next at random.
inline constexpr std::array<LocalEyPosition, 4> kLocalEyBuffPositions = {{
    {2046.33f, 1748.81f, 1190.03f, 0.907571f}, {2050.46f, 1372.26f, 1194.56f, 0.907571f},
    {2302.69f, 1391.27f, 1197.77f, 0.907571f}, {2283.38f, 1748.98f, 1189.71f, 0.907571f}}};
inline constexpr std::array<uint32_t, 3> kLocalEyBuffEntries = {179871, 179904, 179905};
inline constexpr std::array<uint32_t, 3> kLocalEyBuffSpells = {23451, 23493, 23505};
// SPEED_BUFF_RESPAWN_TIME, RESTORATION_BUFF_RESPAWN_TIME, BERSERKING_BUFF_RESPAWN_TIME.
inline constexpr std::array<uint32_t, 3> kLocalEyBuffRespawnMs = {150000, 20000, 120000};
inline constexpr float kLocalEyFlagUseRadius = 10.0f;       // EventPlayerClickedOnFlag IsWithinDistInMap(go, 10)

// UpdatePointsState's IsWithinDistInMap(capObj, 50): both object sizes widen the
// sphere (player combat reach 1.5, the GO's .389 x scale).
inline bool localEyWithinTowerRadius(float x, float y, float z, size_t tower, float goScale = 1.0f, float playerReach = 1.5f) {
    if (tower >= kLocalEyTowerCount || !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) ||
        !std::isfinite(goScale) || goScale <= 0 || !std::isfinite(playerReach) || playerReach < 0) return false;
    const auto& p = kLocalEyTowerCapPositions[tower];
    const double r = double(kLocalEyPointRadius) + playerReach + 0.388999998569489 * goScale;
    const double dx = double(x) - p.x, dy = double(y) - p.y, dz = double(z) - p.z;
    return dx * dx + dy * dy + dz * dz <= r * r;
}
// AreaTrigger radius check (AreaTriggerHandler: the trigger sphere plus a 5 yd delta in
// the client; the server takes the point within radius + 5), and AC's Fel Reaver 2D hack.
inline bool localEyWithinCaptureTrigger(float x, float y, float z, size_t tower) {
    if (tower >= kLocalEyTowerCount || !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) return false;
    const auto& t = kLocalEyCaptureTriggers[tower];
    if (tower == size_t(LocalEyTowerId::FelReaver)) {
        const double hx = double(x) - 2043.96, hy = double(y) - 1729.68;
        if (hx * hx + hy * hy < 9.0) return true;
    }
    const double r = double(kLocalEyCaptureTriggerRadius) + 5.0;
    const double dx = double(x) - t.x, dy = double(y) - t.y, dz = double(z) - t.z;
    return dx * dx + dy * dy + dz * dz <= r * r;
}

enum class LocalEyTeam : uint8_t { Alliance = 0, Horde = 1, Neutral = 2 };
enum class LocalEyFlagState : uint8_t { OnBase = 1, OnPlayer = 2, OnGround = 3 }; // BG_EY_FLAG_STATE_*
struct LocalEyTower {
    LocalEyTeam owner = LocalEyTeam::Neutral;
    int8_t bar = kLocalEyBarMiddle;
    bool operator==(const LocalEyTower&) const = default;
};
enum class LocalEyEventKind : uint8_t { TowerCaptured, TowerLost, FlagRespawned, FlagReturned };
struct LocalEyEvent { LocalEyEventKind kind; uint8_t tower; LocalEyTeam team; };

class LocalEyeOfTheStorm {
public:
    static constexpr size_t TowerCount = kLocalEyTowerCount;
    using Counts = std::array<std::array<uint8_t, 2>, TowerCount>;

    // StartingEventOpenDoors: the points tick and the tower check both run at once.
    bool start(uint64_t match, uint32_t honorTicks = kLocalEyHonorTickNormal) {
        if (!match || active_ || !honorTicks) return false;
        match_ = match; active_ = true; finished_ = false; winner_ = LocalEyTeam::Neutral;
        towers_ = {}; owned_ = {}; score_ = {}; honorAwards_ = {}; honorTicks_ = honorTicks;
        flagState_ = LocalEyFlagState::OnBase; flagAtBase_ = true; flagTeam_ = LocalEyTeam::Neutral;
        flagArmed_ = false; flagTimerMs_ = 0; capturedFlagTower_ = -1;
        tickRemainingMs_ = 0; checkRemainingMs_ = 0; events_.clear();
        return true;
    }

    // Advances the match; `counts` are the living capturers of each team within
    // 50 yd of each tower now (read at every tower check). Order of a due instant:
    // the points tick, the flag timers, then the tower check.
    bool advance(double elapsedMs, const Counts& counts) {
        if (!active_ || finished_ || !std::isfinite(elapsedMs) || elapsedMs < 0 || elapsedMs > 86400000.0) return false;
        double remaining = elapsedMs;
        for (int guard = 0; guard < 100000 && !finished_; ++guard) {
            double next = std::min(tickRemainingMs_, checkRemainingMs_);
            if (flagArmed_) next = std::min(next, flagTimerMs_);
            if (next > remaining) {
                tickRemainingMs_ -= remaining; checkRemainingMs_ -= remaining;
                if (flagArmed_) flagTimerMs_ -= remaining;
                return true;
            }
            next = std::max(0.0, next);
            tickRemainingMs_ -= next; checkRemainingMs_ -= next;
            if (flagArmed_) flagTimerMs_ -= next;
            remaining -= next;
            if (tickRemainingMs_ <= 1e-7) {
                for (size_t t = 0; t < 2 && !finished_; ++t)
                    if (owned_[t]) addPoints(team(t), kLocalEyTickPoints[owned_[t] - 1]);
                tickRemainingMs_ = kLocalEyTickMs;
            }
            if (finished_) break;
            if (flagArmed_ && flagTimerMs_ <= 1e-7) {
                flagArmed_ = false; flagTimerMs_ = 0;
                if (flagState_ == LocalEyFlagState::OnGround) { // RespawnFlagAfterDrop
                    flagState_ = LocalEyFlagState::OnBase; flagAtBase_ = true; flagTeam_ = LocalEyTeam::Neutral;
                    events_.push_back({LocalEyEventKind::FlagReturned, 0, LocalEyTeam::Neutral});
                } else if (flagState_ == LocalEyFlagState::OnBase && !flagAtBase_) { // RespawnFlag after a capture
                    flagAtBase_ = true; capturedFlagTower_ = -1;
                    events_.push_back({LocalEyEventKind::FlagRespawned, 0, LocalEyTeam::Neutral});
                }
            }
            if (checkRemainingMs_ <= 1e-7) { updatePoints(counts); checkRemainingMs_ = kLocalEyCheckMs; }
        }
        return true;
    }

    // EventPlayerClickedOnFlag: the stand's flag or the dropped one, nobody holding it.
    bool pickFlag(LocalEyTeam team) {
        if (!active_ || finished_ || !validTeam(team)) return false;
        if (!(flagState_ == LocalEyFlagState::OnBase && flagAtBase_) && flagState_ != LocalEyFlagState::OnGround) return false;
        flagState_ = LocalEyFlagState::OnPlayer; flagAtBase_ = false; flagTeam_ = team; flagArmed_ = false; flagTimerMs_ = 0;
        return true;
    }
    // EventPlayerDroppedFlag: the carrier's death or removal leaves it on the ground for 10 s.
    bool dropFlag() {
        if (flagState_ != LocalEyFlagState::OnPlayer) return false;
        flagTeam_ = LocalEyTeam::Neutral;
        if (!active_ || finished_) { flagState_ = LocalEyFlagState::OnBase; return true; }
        flagState_ = LocalEyFlagState::OnGround; flagArmed_ = true; flagTimerMs_ = kLocalEyFlagOnGroundMs;
        return true;
    }
    // HandleAreaTrigger -> EventPlayerCapturedFlag at a tower the carrier's team controls:
    // BG_EY_FlagPoints by the towers held, the flag back at base after 10 s. Returns the points.
    uint32_t captureFlag(size_t tower, LocalEyTeam team) {
        if (!active_ || finished_ || tower >= TowerCount || !validTeam(team) || flagState_ != LocalEyFlagState::OnPlayer ||
            flagTeam_ != team || towers_[tower].owner != team) return 0;
        flagState_ = LocalEyFlagState::OnBase; flagAtBase_ = false; flagTeam_ = LocalEyTeam::Neutral;
        flagArmed_ = true; flagTimerMs_ = kLocalEyFlagRespawnMs; capturedFlagTower_ = int8_t(tower);
        const uint8_t held = owned_[index(team)];
        const uint32_t points = held ? kLocalEyFlagPoints[held - 1] : 0;
        addPoints(team, points); // the held tower makes `held` at least one
        return points;
    }
    // BattlegroundEY::EndBattleground on a premature end: the higher score wins.
    void endPrematurely() {
        if (!active_ || finished_) return;
        finish(score_[0] > score_[1] ? LocalEyTeam::Alliance : score_[1] > score_[0] ? LocalEyTeam::Horde : LocalEyTeam::Neutral);
    }

    std::vector<LocalEyEvent> drainEvents() { auto out = std::move(events_); events_.clear(); return out; }
    // The honor ticks (RewardHonorToTeam(GetBonusHonorFromKill(1))) earned since the last drain.
    uint32_t drainHonorTicks(LocalEyTeam team) {
        if (!validTeam(team)) return 0;
        const uint32_t n = honorAwards_[index(team)]; honorAwards_[index(team)] = 0; return n;
    }

    bool active() const { return active_; }
    bool finished() const { return finished_; }
    uint64_t match() const { return match_; }
    LocalEyTeam winner() const { return winner_; }
    const std::array<LocalEyTower, TowerCount>& towers() const { return towers_; }
    uint8_t owned(LocalEyTeam team) const { return validTeam(team) ? owned_[index(team)] : 0; }
    uint32_t score(LocalEyTeam team) const { return validTeam(team) ? score_[index(team)] : 0; }
    LocalEyFlagState flagState() const { return flagState_; }
    bool flagAtBase() const { return flagState_ == LocalEyFlagState::OnBase && flagAtBase_; }
    LocalEyTeam flagTeam() const { return flagTeam_; }
    int8_t capturedFlagTower() const { return capturedFlagTower_; }

private:
    static bool validTeam(LocalEyTeam t) { return t == LocalEyTeam::Alliance || t == LocalEyTeam::Horde; }
    static size_t index(LocalEyTeam t) { return size_t(t); }
    static LocalEyTeam team(size_t i) { return i == 0 ? LocalEyTeam::Alliance : LocalEyTeam::Horde; }
    // AddPoints: capped at the max score, an honor tick per honorTics crossed, the win at the max.
    void addPoints(LocalEyTeam t, uint32_t points) {
        auto& s = score_[index(t)];
        const uint32_t before = s / honorTicks_;
        s = std::min<uint32_t>(kLocalEyMaxTeamScore, s + points);
        honorAwards_[index(t)] += s / honorTicks_ - before;
        if (s >= kLocalEyMaxTeamScore) finish(t);
    }
    // UpdatePointsState: the bar moves by the clamped head-count difference; a neutral
    // tower turns to the team past 70/30, a held one is lost back in the neutral band.
    void updatePoints(const Counts& counts) {
        for (size_t p = 0; p < TowerCount; ++p) {
            auto& tower = towers_[p];
            const int diff = int(counts[p][0]) - int(counts[p][1]);
            int bar = int(tower.bar) + std::clamp(diff, -kLocalEyMaxCapturers, kLocalEyMaxCapturers);
            bar = std::clamp(bar, kLocalEyBarHorde, kLocalEyBarAlliance);
            tower.bar = int8_t(bar);
            const LocalEyTeam now = bar <= kLocalEyBarNeutralLow ? LocalEyTeam::Horde :
                                    bar >= kLocalEyBarNeutralHigh ? LocalEyTeam::Alliance : LocalEyTeam::Neutral;
            if (now == tower.owner) continue;
            if (tower.owner == LocalEyTeam::Neutral) {
                tower.owner = now; ++owned_[index(now)];
                events_.push_back({LocalEyEventKind::TowerCaptured, uint8_t(p), now});
            } else if (now == LocalEyTeam::Neutral) {
                const auto lost = tower.owner;
                --owned_[index(lost)]; tower.owner = LocalEyTeam::Neutral;
                events_.push_back({LocalEyEventKind::TowerLost, uint8_t(p), lost});
            }
        }
    }
    void finish(LocalEyTeam w) {
        active_ = false; finished_ = true; winner_ = w;
        if (flagState_ == LocalEyFlagState::OnGround) flagState_ = LocalEyFlagState::OnBase;
        flagArmed_ = false; flagTimerMs_ = 0;
    }

    uint64_t match_ = 0;
    bool active_ = false, finished_ = false;
    LocalEyTeam winner_ = LocalEyTeam::Neutral;
    std::array<LocalEyTower, TowerCount> towers_{};
    std::array<uint8_t, 2> owned_{};
    std::array<uint32_t, 2> score_{}, honorAwards_{};
    uint32_t honorTicks_ = kLocalEyHonorTickNormal;
    LocalEyFlagState flagState_ = LocalEyFlagState::OnBase;
    bool flagAtBase_ = true, flagArmed_ = false;
    LocalEyTeam flagTeam_ = LocalEyTeam::Neutral;
    int8_t capturedFlagTower_ = -1;
    double flagTimerMs_ = 0, tickRemainingMs_ = 0, checkRemainingMs_ = 0;
    std::vector<LocalEyEvent> events_;
};

} // namespace wowee::game
