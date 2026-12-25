#pragma once

#include "game/local_eye_of_the_storm.hpp"
#include "game/local_battleground_snapshot.hpp"
#include <unordered_map>

namespace wowee::game {

// Live, owner-bound view of one host-authoritative Eye of the Storm match: the LAN
// projection of LocalEyeOfTheStorm (never saved), mirroring LocalAbView.
struct LocalEyView {
    uint64_t owner = 0, match = 0, directorRevision = 0;
    uint32_t profile = 0, map = 0, instance = 0, positionRevision = 0, remainingMs = 0;
    std::array<uint32_t, 2> score{};
    std::array<LocalEyTeam, kLocalEyTowerCount> towers{LocalEyTeam::Neutral, LocalEyTeam::Neutral,
                                                       LocalEyTeam::Neutral, LocalEyTeam::Neutral};
    std::array<uint8_t, kLocalEyTowerCount> bars{50, 50, 50, 50};
    std::array<uint8_t, 2> owned{};
    LocalEyFlagState flagState = LocalEyFlagState::OnBase;
    bool flagAtBase = true;
    uint8_t bracket = 0, phase = 0, winner = 2;
    bool operator==(const LocalEyView&) const = default;
};
inline constexpr size_t kLocalEyViewBytes = 24 + 20 + 8 + 4 + 4 + 2 + 2 + 3;
static_assert(20 + 4 + kLocalEyViewBytes <= 1400);

// BattlegroundEY m_PointsIconStruct (WorldStateDefines.h) in tower order: uncontrolled, Alliance, Horde.
struct LocalEyWorldStateTowerIds { uint32_t uncontrolled, alliance, horde; };
inline constexpr std::array<LocalEyWorldStateTowerIds, kLocalEyTowerCount> kLocalEyWorldStateTowerIds = {{
    {2725, 2726, 2727}, {2722, 2723, 2724}, {2731, 2732, 2733}, {2728, 2730, 2729},
}};

inline LocalEyView localEmptyEyView(uint64_t owner, uint64_t revision) {
    LocalEyView v; v.owner = owner; v.directorRevision = revision; v.bars = {}; v.towers = {}; return v;
}

inline bool validLocalEyView(const LocalEyView& v) {
    if (!v.owner || v.owner > 0x0000ffffffffffffULL || !v.directorRevision) return false;
    if (!v.match) {
        return !v.profile && !v.map && !v.instance && !v.positionRevision && !v.remainingMs &&
            v.score == std::array<uint32_t, 2>{} && v.owned == std::array<uint8_t, 2>{} &&
            v.towers == std::array<LocalEyTeam, kLocalEyTowerCount>{} && v.bars == std::array<uint8_t, kLocalEyTowerCount>{} &&
            v.flagState == LocalEyFlagState::OnBase && v.flagAtBase && !v.bracket && !v.phase && v.winner == 2;
    }
    if (!v.profile || v.map != kLocalEyeOfTheStormMap || !v.instance || v.instance > 65535 ||
        !v.positionRevision || v.bracket >= 16 || v.phase < 3 || v.phase > 5 ||
        (v.phase == 5 ? v.winner > 2 : v.winner != 2) ||
        v.score[0] > kLocalEyMaxTeamScore || v.score[1] > kLocalEyMaxTeamScore) return false;
    if (v.flagState < LocalEyFlagState::OnBase || v.flagState > LocalEyFlagState::OnGround ||
        (v.flagState != LocalEyFlagState::OnBase && v.flagAtBase)) return false;
    std::array<uint8_t, 2> counted{};
    for (size_t t = 0; t < kLocalEyTowerCount; ++t) {
        const auto owner = v.towers[t];
        if (owner > LocalEyTeam::Neutral || v.bars[t] > kLocalEyBarAlliance) return false;
        // BattlegroundEY::UpdatePointStatuses: the owner follows the bar's band (a bar moves 5 at most a check).
        const auto band = v.bars[t] <= kLocalEyBarNeutralLow ? LocalEyTeam::Horde :
                          v.bars[t] >= kLocalEyBarNeutralHigh ? LocalEyTeam::Alliance : LocalEyTeam::Neutral;
        if (owner != band) return false;
        if (owner != LocalEyTeam::Neutral) ++counted[size_t(owner)];
    }
    if (counted != v.owned) return false;
    if (v.phase == 3 && (v.score[0] || v.score[1] || v.owned[0] || v.owned[1])) return false;
    return true;
}

// BattlegroundEY::FillInitialWorldStates and its updates.
inline std::unordered_map<uint32_t, uint32_t> localEyWorldStates(const LocalEyView& v) {
    if (!v.match || !validLocalEyView(v)) return {};
    std::unordered_map<uint32_t, uint32_t> states;
    states.reserve(24);
    states[2753] = v.owned[1]; states[2752] = v.owned[0];
    states[2750] = v.score[1]; states[2749] = v.score[0];
    for (size_t t = 0; t < kLocalEyTowerCount; ++t) {
        const auto& ids = kLocalEyWorldStateTowerIds[t];
        states[ids.uncontrolled] = v.towers[t] == LocalEyTeam::Neutral;
        states[ids.alliance] = v.towers[t] == LocalEyTeam::Alliance;
        states[ids.horde] = v.towers[t] == LocalEyTeam::Horde;
    }
    states[2757] = v.flagState == LocalEyFlagState::OnBase && v.flagAtBase;
    states[2770] = 1; states[2769] = 1;
    states[2718] = 0; states[2720] = 0; states[2719] = 0;
    return states;
}

inline bool localEyCurrent(const LocalEyView& v, const LocalBgOwnerView& bg,
    uint64_t owner, uint32_t map, uint32_t instance, uint32_t positionRevision, bool loading) {
    if (loading || !v.match || !validLocalEyView(v) || !validLocalBgOwnerView(bg) ||
        v.owner != owner || bg.owner != owner || v.directorRevision != bg.revision ||
        v.map != map || v.instance != instance || v.positionRevision != positionRevision) return false;
    const auto slot = std::find_if(bg.slots.begin(), bg.slots.end(),
        [&](const auto& row) { return row.match == v.match; });
    if (slot == bg.slots.end() || slot->rated || slot->arenaSize || slot->map != v.map ||
        slot->profile != v.profile || slot->instanceId != v.instance || slot->bracket != v.bracket ||
        slot->phase != v.phase || slot->winner != v.winner) return false;
    return std::any_of(bg.players.begin(), bg.players.end(),
        [&](const auto& p) { return p.guid == owner && p.accepted && p.entered; });
}

template<class Writer> bool writeLocalEyView(Writer& w, const LocalEyView& v) {
    if (!validLocalEyView(v)) return false;
    w.u64(v.owner); w.u64(v.match); w.u64(v.directorRevision);
    w.u32(v.profile); w.u32(v.map); w.u32(v.instance); w.u32(v.positionRevision); w.u32(v.remainingMs);
    for (auto score : v.score) w.u32(score);
    for (auto tower : v.towers) w.u8(uint8_t(tower));
    for (auto bar : v.bars) w.u8(bar);
    for (auto count : v.owned) w.u8(count);
    w.u8(uint8_t(v.flagState)); w.u8(v.flagAtBase ? 1 : 0);
    w.u8(v.bracket); w.u8(v.phase); w.u8(v.winner);
    return true;
}

template<class Reader> bool readLocalEyView(Reader& r, LocalEyView& out) {
    LocalEyView v;
    v.owner = r.u64(); v.match = r.u64(); v.directorRevision = r.u64();
    v.profile = r.u32(); v.map = r.u32(); v.instance = r.u32();
    v.positionRevision = r.u32(); v.remainingMs = r.u32();
    for (auto& score : v.score) score = r.u32();
    for (auto& tower : v.towers) {
        const auto raw = r.u8();
        if (raw > uint8_t(LocalEyTeam::Neutral)) return false;
        tower = LocalEyTeam(raw);
    }
    for (auto& bar : v.bars) bar = r.u8();
    for (auto& count : v.owned) count = r.u8();
    const auto flag = r.u8();
    if (flag < 1 || flag > 3) return false;
    v.flagState = LocalEyFlagState(flag);
    const auto atBase = r.u8();
    if (atBase > 1) return false;
    v.flagAtBase = atBase == 1;
    v.bracket = r.u8(); v.phase = r.u8(); v.winner = r.u8();
    if (!r.done() || !validLocalEyView(v)) return false;
    out = v;
    return true;
}

} // namespace wowee::game
