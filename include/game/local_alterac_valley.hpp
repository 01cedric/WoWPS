#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

namespace wowee::game {

// Host-owned Alterac Valley objective state (4.907), pinned to AzerothCore
// 4e80596 BattlegroundAV.h/.cpp. Like LocalArathiBasin and LocalEyeOfTheStorm
// it holds the deterministic rules alone: the fifteen nodes (seven graveyards,
// eight towers), the reinforcements, the two mines, captains and generals and
// the end-of-match bonuses. The host feeds the clicks, kills and time.
inline constexpr uint32_t kLocalAlteracValleyMap = 30;
inline constexpr uint32_t kLocalAvCaptureMs = 240000;         // BG_AV_CAPTIME
inline constexpr uint32_t kLocalAvSnowfallFirstCaptureMs = 300000; // BG_AV_SNOWFALL_FIRSTCAP
inline constexpr int32_t kLocalAvInitialReinforcements = 600; // Battleground.Alterac.Reinforcements
inline constexpr int32_t kLocalAvNearLose = 120;              // SEND_MSG_NEAR_LOSE
inline constexpr int32_t kLocalAvTowerReinforcements = 75;    // BG_AV_RES_TOWER
inline constexpr int32_t kLocalAvCaptainReinforcements = 100; // BG_AV_RES_CAPTAIN
inline constexpr uint8_t kLocalAvKillBoss = 4, kLocalAvKillCaptain = 3, kLocalAvKillTower = 3,
                         kLocalAvKillSurvivingTower = 2, kLocalAvKillSurvivingCaptain = 2;
inline constexpr uint32_t kLocalAvMineTickMs = 45000;         // AV_MINE_TICK_TIMER
inline constexpr uint32_t kLocalAvMineReclaimMs = 1200000;    // AV_MINE_RECLAIM_TIMER
inline constexpr uint32_t kLocalAvBossReputationDefault = 350; // Battleground.Alterac.ReputationOnBossDeath
inline constexpr uint32_t kLocalAvStormpikeFaction = 730, kLocalAvFrostwolfFaction = 729;
inline constexpr size_t kLocalAvNodeCount = 15, kLocalAvFirstTower = 7, kLocalAvSnowfall = 3;

enum class LocalAvTeam : uint8_t { Alliance = 0, Horde = 1, Neutral = 2 };
enum class LocalAvNodeState : uint8_t { Neutral = 0, Assaulted = 1, Destroyed = 2, Controlled = 3 }; // POINT_*
enum class LocalAvEventKind : uint8_t {
    NodeAssaulted, NodeDefended, GraveyardTaken, TowerDestroyed, MineChanged, CaptainKilled, BossKilled, NearLose, Finished
};
struct LocalAvEvent {
    LocalAvEventKind kind = LocalAvEventKind::NodeAssaulted;
    uint8_t index = 0; // node or mine
    LocalAvTeam team = LocalAvTeam::Neutral;
};
// RewardHonorToTeam(GetBonusHonorFromKill(kills)) and RewardReputationToTeam(faction, amount).
struct LocalAvReward {
    LocalAvTeam team = LocalAvTeam::Neutral;
    uint8_t kills = 0;
    uint32_t reputation = 0;
};
struct LocalAvNode {
    LocalAvTeam owner = LocalAvTeam::Neutral, totalOwner = LocalAvTeam::Neutral, prevOwner = LocalAvTeam::Neutral;
    LocalAvNodeState state = LocalAvNodeState::Neutral, prevState = LocalAvNodeState::Neutral;
    uint32_t timerMs = 0;
    bool tower = false;
    bool operator==(const LocalAvNode&) const = default;
};
inline constexpr LocalAvTeam localAvOther(LocalAvTeam team) {
    return team == LocalAvTeam::Alliance ? LocalAvTeam::Horde : team == LocalAvTeam::Horde ? LocalAvTeam::Alliance : LocalAvTeam::Neutral;
}

class LocalAlteracValley {
public:
    static constexpr size_t NodeCount = kLocalAvNodeCount;
    // SetupBattleground's reputation amounts (rate 1, RATE_REPUTATION_GAIN_AV).
    struct Reputation { uint32_t tower, captain, boss, graveyard, survivingCaptain, survivingTower, mine; };
    static constexpr Reputation reputationFor(bool weekend, uint32_t bossReputation = kLocalAvBossReputationDefault) {
        return weekend ? Reputation{18, 185, 525, 18, 175, 18, 36} : Reputation{12, 125, bossReputation, 12, 125, 12, 24};
    }

    // ResetBGSubclass + StartingEventOpenDoors.
    bool start(uint64_t match, bool weekend = false, int32_t reinforcements = kLocalAvInitialReinforcements) {
        if (!match || match_ || reinforcements < 0) return false;
        match_ = match; weekend_ = weekend; reputation_ = reputationFor(weekend);
        scores_ = {reinforcements, reinforcements}; initial_ = reinforcements;
        for (size_t i = 0; i < NodeCount; ++i) {
            const auto team = i <= 2 || (i >= 7 && i <= 10) ? LocalAvTeam::Alliance :
                              i == kLocalAvSnowfall ? LocalAvTeam::Neutral : LocalAvTeam::Horde;
            auto& n = nodes_[i];
            n = {}; n.totalOwner = n.owner = team; n.prevOwner = LocalAvTeam::Neutral;
            n.state = n.prevState = LocalAvNodeState::Controlled; n.tower = i >= kLocalAvFirstTower;
        }
        mines_ = {LocalAvTeam::Neutral, LocalAvTeam::Neutral}; mineReclaimMs_ = {};
        mineTimerMs_ = int64_t(kLocalAvMineTickMs);
        captainAlive_ = {true, true}; nearLose_ = {false, false};
        return true;
    }
    uint64_t match() const { return match_; }
    bool active() const { return match_ && !finished_; }
    bool finished() const { return finished_; }
    LocalAvTeam winner() const { return winner_; }
    int32_t score(LocalAvTeam team) const { return team == LocalAvTeam::Neutral ? 0 : scores_[size_t(team)]; }
    const std::array<LocalAvNode, NodeCount>& nodes() const { return nodes_; }
    const std::array<LocalAvTeam, 2>& mines() const { return mines_; }
    bool captainAlive(LocalAvTeam team) const { return team != LocalAvTeam::Neutral && captainAlive_[size_t(team)]; }
    const Reputation& reputation() const { return reputation_; }

    // EventPlayerAssaultsPoint + AssaultNode. The neutral Snowfall banner is the first capture.
    bool assault(size_t node, LocalAvTeam team) {
        if (!active() || node >= NodeCount || team == LocalAvTeam::Neutral) return false;
        auto& n = nodes_[node];
        if (n.owner == team || n.totalOwner == team || n.state == LocalAvNodeState::Destroyed) return false;
        if (n.state == LocalAvNodeState::Assaulted && n.totalOwner != LocalAvTeam::Neutral) return false;
        n.timerMs = n.prevOwner != LocalAvTeam::Neutral ? kLocalAvCaptureMs : kLocalAvSnowfallFirstCaptureMs;
        n.prevOwner = n.owner; n.owner = team; n.prevState = n.state; n.state = LocalAvNodeState::Assaulted;
        events_.push_back({LocalAvEventKind::NodeAssaulted, uint8_t(node), team});
        return true;
    }
    // EventPlayerDefendsPoint + DefendNode: the previous owner retakes its assaulted node.
    bool defend(size_t node, LocalAvTeam team) {
        if (!active() || node >= NodeCount || team == LocalAvTeam::Neutral) return false;
        auto& n = nodes_[node];
        if (n.owner == team || n.state != LocalAvNodeState::Assaulted) return false;
        if (n.totalOwner == LocalAvTeam::Neutral) return assault(node, team);
        if (n.prevOwner != team || n.totalOwner != team) return false;
        n.prevOwner = n.owner; n.owner = team; n.prevState = n.state; n.state = LocalAvNodeState::Controlled; n.timerMs = 0;
        events_.push_back({LocalAvEventKind::NodeDefended, uint8_t(node), team});
        return true;
    }
    // HandleKillPlayer: the victim's team loses one reinforcement.
    void killPlayer(LocalAvTeam victimTeam) { if (active() && victimTeam != LocalAvTeam::Neutral) updateScore(victimTeam, -1); }
    // HandleKillUnit for the captains (Balinda Stonehearth, Galvangar).
    bool killCaptain(LocalAvTeam captainTeam) {
        if (!active() || captainTeam == LocalAvTeam::Neutral || !captainAlive_[size_t(captainTeam)]) return false;
        captainAlive_[size_t(captainTeam)] = false;
        const auto killers = localAvOther(captainTeam);
        rewards_.push_back({killers, kLocalAvKillCaptain, reputation_.captain});
        events_.push_back({LocalAvEventKind::CaptainKilled, 0, captainTeam});
        updateScore(captainTeam, -kLocalAvCaptainReinforcements);
        return true;
    }
    // HandleKillUnit for the generals (Vanndar Stormpike, Drek'Thar): the killers win.
    bool killBoss(LocalAvTeam bossTeam) {
        if (!active() || bossTeam == LocalAvTeam::Neutral) return false;
        const auto killers = localAvOther(bossTeam);
        rewards_.push_back({killers, kLocalAvKillBoss, reputation_.boss});
        events_.push_back({LocalAvEventKind::BossKilled, 0, bossTeam});
        finish(killers);
        return true;
    }
    // ChangeMineOwner after the mine's boss falls (or the neutral reclaim).
    bool changeMineOwner(size_t mine, LocalAvTeam team) {
        if (!active() || mine >= 2 || mines_[mine] == team) return false;
        mines_[mine] = team;
        if (team != LocalAvTeam::Neutral) mineReclaimMs_[mine] = kLocalAvMineReclaimMs;
        events_.push_back({LocalAvEventKind::MineChanged, uint8_t(mine), team});
        return true;
    }
    // PostUpdateImpl, split at every timer edge so a long frame keeps the original order.
    bool advance(double elapsedMs) {
        if (!active() || !(elapsedMs >= 0) || elapsedMs > 3.6e6) return false;
        auto remaining = uint64_t(elapsedMs);
        do {
            uint64_t step = remaining;
            if (mineTimerMs_ > 0) step = std::min<uint64_t>(step, uint64_t(mineTimerMs_));
            for (size_t m = 0; m < 2; ++m)
                if (mines_[m] != LocalAvTeam::Neutral && mineReclaimMs_[m]) step = std::min<uint64_t>(step, mineReclaimMs_[m]);
            for (const auto& n : nodes_)
                if (n.state == LocalAvNodeState::Assaulted && n.timerMs) step = std::min<uint64_t>(step, n.timerMs);
            update(uint32_t(step));
            remaining -= step;
        } while (remaining && active());
        return true;
    }
    std::vector<LocalAvEvent> drainEvents() { auto out = std::move(events_); events_.clear(); return out; }
    std::vector<LocalAvReward> drainRewards() { auto out = std::move(rewards_); rewards_.clear(); return out; }
    void endPrematurely() { if (match_ && !finished_) { finished_ = true; winner_ = LocalAvTeam::Neutral; } }

private:
    void update(uint32_t diff) {
        mineTimerMs_ -= int64_t(diff);
        for (size_t m = 0; m < 2 && active(); ++m) {
            if (mines_[m] == LocalAvTeam::Neutral) continue;
            if (mineTimerMs_ <= 0) updateScore(mines_[m], 1);
            if (mineReclaimMs_[m] > diff) mineReclaimMs_[m] -= diff;
            else { mineReclaimMs_[m] = 0; changeMineOwner(m, LocalAvTeam::Neutral); }
        }
        if (mineTimerMs_ <= 0) mineTimerMs_ = int64_t(kLocalAvMineTickMs);
        for (size_t i = 0; i < NodeCount && active(); ++i) {
            auto& n = nodes_[i];
            if (n.state != LocalAvNodeState::Assaulted) continue;
            if (n.timerMs > diff) n.timerMs -= diff;
            else destroyed(i);
        }
    }
    // EventPlayerDestroyedPoint + DestroyNode.
    void destroyed(size_t node) {
        auto& n = nodes_[node];
        n.totalOwner = n.owner; n.prevOwner = n.owner; n.prevState = n.state;
        n.state = n.tower ? LocalAvNodeState::Destroyed : LocalAvNodeState::Controlled; n.timerMs = 0;
        if (n.tower) {
            events_.push_back({LocalAvEventKind::TowerDestroyed, uint8_t(node), n.owner});
            rewards_.push_back({n.owner, kLocalAvKillTower, reputation_.tower});
            updateScore(localAvOther(n.owner), -kLocalAvTowerReinforcements);
        } else {
            events_.push_back({LocalAvEventKind::GraveyardTaken, uint8_t(node), n.owner});
        }
    }
    void updateScore(LocalAvTeam team, int32_t points) {
        if (!initial_ || team == LocalAvTeam::Neutral || finished_) return;
        auto& score = scores_[size_t(team)];
        score += points;
        if (points >= 0) return;
        if (score < 1) { score = 0; finish(localAvOther(team)); }
        else if (!nearLose_[size_t(team)] && score < kLocalAvNearLose) {
            nearLose_[size_t(team)] = true;
            events_.push_back({LocalAvEventKind::NearLose, 0, team});
        }
    }
    // EndBattleground's bonuses: surviving towers, owned graveyards and mines, a living captain.
    void finish(LocalAvTeam winner) {
        if (finished_) return;
        std::array<uint32_t, 2> kills{}, rep{};
        if (weekend_ && winner != LocalAvTeam::Neutral) kills[size_t(winner)] += 4;
        for (size_t i = kLocalAvFirstTower; i < NodeCount; ++i) {
            const auto& n = nodes_[i];
            if (n.state != LocalAvNodeState::Controlled || n.owner == LocalAvTeam::Neutral) continue;
            rep[size_t(n.owner)] += reputation_.survivingTower; kills[size_t(n.owner)] += kLocalAvKillSurvivingTower;
        }
        for (size_t i = 0; i < kLocalAvFirstTower; ++i) {
            const auto& n = nodes_[i];
            if (n.state == LocalAvNodeState::Controlled && n.owner != LocalAvTeam::Neutral) rep[size_t(n.owner)] += reputation_.graveyard;
        }
        for (const auto owner : mines_) if (owner != LocalAvTeam::Neutral) rep[size_t(owner)] += reputation_.mine;
        for (size_t t = 0; t < 2; ++t) {
            if (captainAlive_[t]) { kills[t] += kLocalAvKillSurvivingCaptain; rep[t] += reputation_.survivingCaptain; }
            if (kills[t] || rep[t]) rewards_.push_back({LocalAvTeam(t), uint8_t(std::min<uint32_t>(kills[t], 255)), rep[t]});
        }
        finished_ = true; winner_ = winner;
        events_.push_back({LocalAvEventKind::Finished, 0, winner});
    }

    uint64_t match_ = 0;
    bool weekend_ = false, finished_ = false;
    LocalAvTeam winner_ = LocalAvTeam::Neutral;
    int32_t initial_ = kLocalAvInitialReinforcements;
    std::array<int32_t, 2> scores_{};
    std::array<LocalAvNode, NodeCount> nodes_{};
    std::array<LocalAvTeam, 2> mines_{LocalAvTeam::Neutral, LocalAvTeam::Neutral};
    std::array<uint32_t, 2> mineReclaimMs_{};
    int64_t mineTimerMs_ = int64_t(kLocalAvMineTickMs);
    std::array<bool, 2> captainAlive_{true, true}, nearLose_{};
    Reputation reputation_ = reputationFor(false);
    std::vector<LocalAvEvent> events_;
    std::vector<LocalAvReward> rewards_;
};

// the host's node objects and graveyards (BattlegroundAV::SetupBattleground, GetClosestGraveyard).
// BG_AV_GraveyardIds: the seven node graveyards in node order, then the Alliance and Horde main graveyards.
inline constexpr std::array<uint32_t, 9> kLocalAvGraveyards = {751, 689, 729, 169, 749, 690, 750, 611, 610};
inline constexpr uint32_t kLocalAvSnowfallNeutralBanner = 180418; // BG_AV_OBJECTID_BANNER_SNOWFALL_N
// The banner a node shows: graveyards BANNER_A_B/H_B (178365/178364) or CONT_A_B/H_B (179286/179287) while
// assaulted, towers BANNER_A/H (178925/178943) or CONT_A/H (178940/179435); a destroyed tower shows none.
inline uint32_t localAvBannerEntry(size_t node, const LocalAvNode& n) {
    if (node >= kLocalAvNodeCount || n.state == LocalAvNodeState::Destroyed || n.state == LocalAvNodeState::Neutral) return 0;
    if (n.owner == LocalAvTeam::Neutral) return node == kLocalAvSnowfall && n.state == LocalAvNodeState::Controlled ? kLocalAvSnowfallNeutralBanner : 0;
    const bool alliance = n.owner == LocalAvTeam::Alliance;
    if (n.state == LocalAvNodeState::Controlled)
        return n.tower ? (alliance ? 178925u : 178943u) : (alliance ? 178365u : 178364u);
    return n.tower ? (alliance ? 178940u : 179435u) : (alliance ? 179286u : 179287u);
}
// EventPlayerClickedOnFlag: a controlled banner (or Snowfall's neutral one) is assaulted, a contested one defended.
inline bool localAvBannerDefends(uint32_t entry) {
    return entry == 178940u || entry == 179435u || entry == 179286u || entry == 179287u;
}
// The spirit guide of a graveyard slot (0..6 nodes, 7/8 the main ones): PopulateNode adds one for a node's owner,
// EventPlayerAssaultsPoint removes it; the two main guides stand all match.
inline uint32_t localAvSpiritGuideEntry(const LocalAlteracValley& state, size_t slot) {
    if (slot == 7) return 13116u;
    if (slot == 8) return 13117u;
    if (slot >= 7) return 0;
    const auto& n = state.nodes()[slot];
    if (n.state != LocalAvNodeState::Controlled || n.owner == LocalAvTeam::Neutral) return 0;
    return n.owner == LocalAvTeam::Alliance ? 13116u : 13117u;
}
// ChangeMineOwner's boss of each mine by owner (BG_AV_CreatureInfo: AV_NPC_N_MINE_*_4 / AV_NPC_S_MINE_*_4)
// at AV_CPLACE_MINE_N_3 / AV_CPLACE_MINE_S_3: Morloch / Taskmaster Snivvle while neutral.
inline constexpr std::array<std::array<uint32_t, 3>, 2> kLocalAvMineBosses = {{{13078, 13079, 11657}, {13086, 13088, 11677}}};
inline constexpr std::array<size_t, 2> kLocalAvMineBossPlaces = {193, 300};
inline uint32_t localAvMineBossEntry(const LocalAlteracValley& state, size_t mine) {
    if (mine >= 2) return 0;
    return kLocalAvMineBosses[mine][size_t(state.mines()[mine])];
}
// The mine a boss entry belongs to (HandleKillUnit's AV_NPC_*_MINE_*_4 checks), or 2.
inline size_t localAvMineOfBoss(uint32_t entry) {
    for (size_t m = 0; m < 2; ++m)
        for (const auto boss : kLocalAvMineBosses[m]) if (boss == entry) return m;
    return 2;
}

// GetClosestGraveyard: the team's main graveyard, then each node graveyard the team controls; strictly
// closer in 2D replaces it. Requires the real graveyard records.
template<class Sites>
std::optional<uint32_t> localAvNearestControlledGraveyard(
    const LocalAlteracValley& state, LocalAvTeam team, float x, float y, const Sites& sites) {
    if (!state.active() || (team != LocalAvTeam::Alliance && team != LocalAvTeam::Horde) || !std::isfinite(x) || !std::isfinite(y))
        return std::nullopt;
    std::optional<uint32_t> selected;
    double nearest = 0;
    const auto consider = [&](uint32_t id) {
        size_t count = 0;
        double distance = 0;
        for (const auto& site : sites) if (site.id == id) {
            ++count;
            if (site.mapId != kLocalAlteracValleyMap || !std::isfinite(site.x) || !std::isfinite(site.y)) return false;
            const double dx = double(site.x) - x, dy = double(site.y) - y;
            distance = dx * dx + dy * dy;
        }
        if (count != 1) return false;
        if (!selected || distance < nearest) { selected = id; nearest = distance; }
        return true;
    };
    if (!consider(kLocalAvGraveyards[7 + size_t(team)])) return std::nullopt;
    for (size_t i = 0; i < kLocalAvFirstTower; ++i) {
        const auto& n = state.nodes()[i];
        if (n.owner == team && n.state == LocalAvNodeState::Controlled && !consider(kLocalAvGraveyards[i])) return std::nullopt;
    }
    return selected;
}

} // namespace wowee::game
