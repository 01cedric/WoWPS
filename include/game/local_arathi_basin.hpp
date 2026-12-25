#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace wowee::game {

// Host-owned Arathi Basin objective state.  This is deliberately not wired
// into battleground admission until map/object import, spirit guides, score
// projection and durable rewards are connected as one playable venue.
inline constexpr uint32_t kLocalArathiBasinMap = 529;
inline constexpr uint32_t kLocalAbNodeCaptureMs = 60000;
inline constexpr uint32_t kLocalAbMaxTeamScore = 1600;
inline constexpr uint32_t kLocalAbNearVictoryScore = 1400;
inline constexpr float kLocalAbNodeUseRadius = 10.0f;
inline constexpr uint32_t kLocalAbObjectPhaseMask = 1; // AddObject default PHASEMASK_NORMAL.
inline constexpr std::array<uint32_t, 5> kLocalAbNodeGraveyards = {895, 894, 893, 897, 896};
inline constexpr std::array<uint32_t, 2> kLocalAbStartingGraveyards = {898, 899};
inline constexpr std::array<uint32_t, 5> kLocalAbNodeBannerEntries = {180087, 180088, 180089, 180090, 180091};
inline constexpr uint32_t kLocalAbAllianceBannerEntry = 180058;
inline constexpr uint32_t kLocalAbAllianceContestedBannerEntry = 180059;
inline constexpr uint32_t kLocalAbHordeBannerEntry = 180060;
inline constexpr uint32_t kLocalAbHordeContestedBannerEntry = 180061;
inline constexpr uint32_t kLocalAbAllianceAuraEntry = 180100;
inline constexpr uint32_t kLocalAbHordeAuraEntry = 180101;
inline constexpr uint32_t kLocalAbNeutralAuraEntry = 180102;

struct LocalAbPosition { float x, y, z, orientation; };
enum class LocalAbNodeId : uint8_t { Stables, Blacksmith, Farm, LumberMill, GoldMine };

// Pinned BattlegroundAB.h map-529 coordinates; these are source server data,
// not evidence that this checkout includes the original client map/model files.
inline constexpr std::array<LocalAbPosition, 5> kLocalAbNodePositions = {{
    {1166.785f, 1200.132f, -56.70859f, 0.9075713f}, // Stables
    {977.0156f, 1046.616f, -44.80923f, -2.600541f}, // Blacksmith
    {806.1821f, 874.2723f, -55.99371f, -2.303835f}, // Farm
    {856.1419f, 1148.902f, 11.18469f, -2.303835f}, // Lumber Mill
    {1146.923f, 848.1782f, -110.917f, -0.7330382f} // Gold Mine
}};
inline constexpr std::array<LocalAbPosition, 5> kLocalAbBuffPositions = {{
    {1185.71f, 1185.24f, -56.36f, 2.56f},
    {990.75f, 1008.18f, -42.60f, 2.43f},
    {817.66f, 843.34f, -56.54f, 3.01f},
    {807.46f, 1189.16f, 11.92f, 5.44f},
    {1146.62f, 816.94f, -98.49f, 6.14f}
}};

enum class LocalAbTeam : uint8_t { Alliance = 0, Horde = 1, Neutral = 2 };
enum class LocalAbNodePhase : uint8_t {
    Neutral = 0, AllianceOccupied = 1, HordeOccupied = 2,
    AllianceContested = 3, HordeContested = 4
};
// AC4e80596 Player::GetDistance2d(x,y) subtracts the player's object size
// (UNIT_FIELD_COMBATREACH). Local player scale remains1, hence reach1.5.
inline bool localAbNodeWithinUseRadius(float x, float y, size_t nodeIndex,float playerReach=1.5f) {
    if (nodeIndex >= kLocalAbNodePositions.size() || !std::isfinite(x) || !std::isfinite(y)||
        !std::isfinite(playerReach)||playerReach<0)
        return false;
    const double dx = double(x) - kLocalAbNodePositions[nodeIndex].x;
    const double dy = double(y) - kLocalAbNodePositions[nodeIndex].y;
    const double radius=double(kLocalAbNodeUseRadius)+playerReach;
    return dx * dx + dy * dy < radius*radius;
}
// EventPlayerClickedOnFlag first uses IsWithinDistInMap(gameObject,10):
// strict centre sphere with both object sizes, not GO's interaction AABB.
// Object.cpp GetObjectSize: player combat reach plus .389*GO object scale.
inline bool localAbBannerWithinUseRadius(float x,float y,float z,const LocalAbPosition& banner,
    float scale,float playerReach=1.5f) {
    if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(z)||
        !std::isfinite(banner.x)||!std::isfinite(banner.y)||!std::isfinite(banner.z)||
        !std::isfinite(scale)||scale<=0||!std::isfinite(playerReach)||playerReach<0)return false;
    const float radius=kLocalAbNodeUseRadius+playerReach+0.388999998569489f*scale;
    if(!std::isfinite(radius))return false;
    const double dx=double(x)-banner.x,dy=double(y)-banner.y,dz=double(z)-banner.z;
    return dx*dx+dy*dy+dz*dz<double(radius)*radius;
}

// Slot 0 is the per-node clickable banner; slots 1..4 are the neutral/team/
// contested banner visuals selected from BattlegroundAB's node state.
inline uint32_t localAbBannerEntry(size_t nodeIndex, LocalAbNodePhase phase) {
    if (nodeIndex >= kLocalAbNodeBannerEntries.size()) return 0;
    switch (phase) {
        case LocalAbNodePhase::Neutral: return kLocalAbNodeBannerEntries[nodeIndex];
        case LocalAbNodePhase::AllianceOccupied: return kLocalAbAllianceBannerEntry;
        case LocalAbNodePhase::HordeOccupied: return kLocalAbHordeBannerEntry;
        case LocalAbNodePhase::AllianceContested: return kLocalAbAllianceContestedBannerEntry;
        case LocalAbNodePhase::HordeContested: return kLocalAbHordeContestedBannerEntry;
    }
    return 0;
}

inline uint32_t localAbAuraEntry(LocalAbNodePhase phase) {
    if (phase == LocalAbNodePhase::AllianceOccupied) return kLocalAbAllianceAuraEntry;
    if (phase == LocalAbNodePhase::HordeOccupied) return kLocalAbHordeAuraEntry;
    return kLocalAbNeutralAuraEntry;
}

enum class LocalAbClick : uint8_t {
    Invalid, Claimed, ContestSwitched, Assaulted, Defended
};

struct LocalAbNode {
    LocalAbNodePhase phase = LocalAbNodePhase::Neutral;
    LocalAbTeam owner = LocalAbTeam::Neutral;
    bool captured = false;
    double captureRemainingMs = 0;
    bool operator==(const LocalAbNode&) const = default;
};

// Pinned AzerothCore 4e80596 BattlegroundAB rules: five dynamic bases, a
// 60-second neutral/assault capture, ticks every 12/9/6/3/1 seconds for
// 1..5 controlled bases, 10 points per tick (30 at five), score cap 1600,
// and a 1600-resource win.  This isolates deterministic rules from the still-
// missing native map/object bindings.
class LocalArathiBasin {
public:
    static constexpr size_t NodeCount = 5;
    static constexpr uint32_t StartTickMs = 3000;
    static constexpr std::array<uint32_t, 6> TickDelayMs = {3000, 12000, 9000, 6000, 3000, 1000};
    static constexpr std::array<uint32_t, 6> TickPoints = {0, 10, 10, 10, 10, 30};

    bool start(uint64_t match) {
        // Never let a duplicate lifecycle callback erase an active match's
        // objective, resource or winner history.
        if (!match || active_) return false;
        match_ = match;
        active_ = true;
        finished_ = false;
        winner_ = LocalAbTeam::Neutral;
        nodes_ = {};
        controlled_ = {};
        score_ = {};
        tickRemainingMs_ = {double(StartTickMs), double(StartTickMs)};
        return true;
    }

    LocalAbClick click(size_t nodeIndex, LocalAbTeam team) {
        if (!active_ || finished_ || nodeIndex >= NodeCount || !validTeam(team)) return LocalAbClick::Invalid;
        auto& node = nodes_[nodeIndex];
        if (node.owner == team) return LocalAbClick::Invalid;

        if (node.phase == LocalAbNodePhase::Neutral) {
            setContested(node, team, false);
            return LocalAbClick::Claimed;
        }
        if (isContested(node.phase)) {
            if (contestedTeam(node.phase) == team) return LocalAbClick::Invalid;
            if (!node.captured) {
                setContested(node, team, false);
                return LocalAbClick::ContestSwitched;
            }
            // Once the base has been captured, the opposing faction may
            // instantly defend it during the 60-second hostile assault.
            occupy(nodeIndex, team);
            return LocalAbClick::Defended;
        }
        if (!isOccupied(node.phase) || node.owner == LocalAbTeam::Neutral || controlled_[teamIndex(node.owner)] == 0)
            return LocalAbClick::Invalid;

        --controlled_[teamIndex(node.owner)];
        node.owner = LocalAbTeam::Neutral;
        setContested(node, team, true);
        return LocalAbClick::Assaulted;
    }

    // Advances a bounded simulation interval atomically with respect to
    // invalid time input. Events are host-ordered: due captures, Alliance
    // score tick, then Horde score tick, matching the pinned start schedule.
    bool advance(double elapsedMs) {
        if (!active_ || finished_ || !std::isfinite(elapsedMs) || elapsedMs < 0 || elapsedMs > 86400000.0)
            return false;
        double remaining = elapsedMs;
        while (remaining > 0 && !finished_) {
            double next = remaining;
            for (const auto& node : nodes_)
                if (isContested(node.phase)) next = std::min(next, node.captureRemainingMs);
            next = std::min(next, tickRemainingMs_[0]);
            next = std::min(next, tickRemainingMs_[1]);
            if (!(next >= 0) || !std::isfinite(next)) return false;
            if (next > 0) {
                for (auto& node : nodes_)
                    if (isContested(node.phase)) node.captureRemainingMs -= next;
                tickRemainingMs_[0] -= next;
                tickRemainingMs_[1] -= next;
                remaining -= next;
            }

            for (size_t i = 0; i < NodeCount && !finished_; ++i) {
                auto& node = nodes_[i];
                if (!isContested(node.phase) || node.captureRemainingMs > 1e-7) continue;
                occupy(i, contestedTeam(node.phase));
            }
            for (size_t t = 0; t < 2 && !finished_; ++t) {
                if (tickRemainingMs_[t] > 1e-7) continue;
                const uint8_t bases = controlled_[t];
                if (bases) {
                    const uint64_t updated = uint64_t(score_[t]) + TickPoints[bases];
                    score_[t] = uint32_t(std::min<uint64_t>(kLocalAbMaxTeamScore, updated));
                    if (score_[t] >= kLocalAbMaxTeamScore) {
                        finish(t == 0 ? LocalAbTeam::Alliance : LocalAbTeam::Horde);
                        break;
                    }
                }
                tickRemainingMs_[t] = TickDelayMs[bases];
            }
            if (next == 0 && !finished_) {
                // All zero timers must be consumed above; this is a defensive
                // guard against corrupt internal state causing a spin.
                bool due = tickRemainingMs_[0] <= 0 || tickRemainingMs_[1] <= 0;
                for (const auto& node : nodes_) due = due || (isContested(node.phase) && node.captureRemainingMs <= 0);
                if (due) return false;
            }
        }
        return true;
    }

    bool active() const { return active_; }
    bool finished() const { return finished_; }
    uint64_t match() const { return match_; }
    LocalAbTeam winner() const { return winner_; }
    const std::array<LocalAbNode, NodeCount>& nodes() const { return nodes_; }
    uint8_t controlled(LocalAbTeam team) const { return validTeam(team) ? controlled_[teamIndex(team)] : 0; }
    uint32_t score(LocalAbTeam team) const { return validTeam(team) ? score_[teamIndex(team)] : 0; }

private:
    static bool validTeam(LocalAbTeam team) { return team == LocalAbTeam::Alliance || team == LocalAbTeam::Horde; }
    static size_t teamIndex(LocalAbTeam team) { return static_cast<size_t>(team); }
    static bool isContested(LocalAbNodePhase phase) {
        return phase == LocalAbNodePhase::AllianceContested || phase == LocalAbNodePhase::HordeContested;
    }
    static bool isOccupied(LocalAbNodePhase phase) {
        return phase == LocalAbNodePhase::AllianceOccupied || phase == LocalAbNodePhase::HordeOccupied;
    }
    static LocalAbTeam contestedTeam(LocalAbNodePhase phase) {
        return phase == LocalAbNodePhase::AllianceContested ? LocalAbTeam::Alliance : LocalAbTeam::Horde;
    }
    static void setContested(LocalAbNode& node, LocalAbTeam team, bool captured) {
        node.phase = team == LocalAbTeam::Alliance ? LocalAbNodePhase::AllianceContested : LocalAbNodePhase::HordeContested;
        node.owner = LocalAbTeam::Neutral;
        node.captured = captured;
        node.captureRemainingMs = kLocalAbNodeCaptureMs;
    }
    void occupy(size_t nodeIndex, LocalAbTeam team) {
        auto& node = nodes_[nodeIndex];
        if (controlled_[teamIndex(team)] >= NodeCount) return;
        node.phase = team == LocalAbTeam::Alliance ? LocalAbNodePhase::AllianceOccupied : LocalAbNodePhase::HordeOccupied;
        node.owner = team;
        node.captured = true;
        node.captureRemainingMs = 0;
        ++controlled_[teamIndex(team)];
    }
    void finish(LocalAbTeam winner) {
        active_ = false;
        finished_ = true;
        winner_ = winner;
        tickRemainingMs_ = {};
        for (auto& node : nodes_) node.captureRemainingMs = 0;
    }

    uint64_t match_ = 0;
    bool active_ = false, finished_ = false;
    LocalAbTeam winner_ = LocalAbTeam::Neutral;
    std::array<LocalAbNode, NodeCount> nodes_{};
    std::array<uint8_t, 2> controlled_{};
    std::array<uint32_t, 2> score_{};
    std::array<double, 2> tickRemainingMs_{};
};

} // namespace wowee::game
