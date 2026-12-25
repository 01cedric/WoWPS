#pragma once

#include "game/local_alterac_valley.hpp"
#include "game/local_battleground_snapshot.hpp"
#include <unordered_map>

namespace wowee::game {

// Live, owner-bound view of one host-authoritative Alterac Valley match: the LAN projection of
// LocalAlteracValley (never saved), mirroring LocalEyView.
struct LocalAvView {
    uint64_t owner = 0, match = 0, directorRevision = 0;
    uint32_t profile = 0, map = 0, instance = 0, positionRevision = 0, remainingMs = 0;
    std::array<int32_t, 2> score{};
    std::array<LocalAvTeam, kLocalAvNodeCount> owners{};
    std::array<LocalAvNodeState, kLocalAvNodeCount> states{};
    std::array<LocalAvTeam, 2> mines{LocalAvTeam::Neutral, LocalAvTeam::Neutral};
    uint8_t bracket = 0, phase = 0, winner = 2;
    bool operator==(const LocalAvView&) const = default;
};
inline constexpr size_t kLocalAvViewBytes = 24 + 20 + 8 + 2 * kLocalAvNodeCount + 2 + 3;
static_assert(20 + 4 + kLocalAvViewBytes <= 1400);
inline constexpr int32_t kLocalAvViewMaxScore = 65535;

inline LocalAvView localEmptyAvView(uint64_t owner, uint64_t revision) {
    LocalAvView v; v.owner = owner; v.directorRevision = revision; return v;
}

inline bool validLocalAvView(const LocalAvView& v) {
    if (!v.owner || v.owner > 0x0000ffffffffffffULL || !v.directorRevision) return false;
    if (!v.match) {
        return !v.profile && !v.map && !v.instance && !v.positionRevision && !v.remainingMs &&
            v.score == std::array<int32_t, 2>{} && v.owners == std::array<LocalAvTeam, kLocalAvNodeCount>{} &&
            v.states == std::array<LocalAvNodeState, kLocalAvNodeCount>{} &&
            v.mines == std::array<LocalAvTeam, 2>{LocalAvTeam::Neutral, LocalAvTeam::Neutral} &&
            !v.bracket && !v.phase && v.winner == 2;
    }
    if (!v.profile || v.map != kLocalAlteracValleyMap || !v.instance || v.instance > 65535 ||
        !v.positionRevision || v.bracket >= 16 || v.phase < 3 || v.phase > 5 ||
        (v.phase == 5 ? v.winner > 2 : v.winner != 2)) return false;
    for (const auto score : v.score) if (score < 0 || score > kLocalAvViewMaxScore) return false;
    for (const auto mine : v.mines) if (mine > LocalAvTeam::Neutral) return false;
    for (size_t i = 0; i < kLocalAvNodeCount; ++i) {
        const auto owner = v.owners[i];
        const auto state = v.states[i];
        if (owner > LocalAvTeam::Neutral || state > LocalAvNodeState::Controlled) return false;
        if (state == LocalAvNodeState::Neutral) return false;                       // never a live node state
        if (state == LocalAvNodeState::Destroyed && i < kLocalAvFirstTower) return false; // graveyards never burn
        // Only Snowfall is ever without an owner, and then held by nobody (InitNode TEAM_NEUTRAL).
        if (owner == LocalAvTeam::Neutral && (i != kLocalAvSnowfall || state != LocalAvNodeState::Controlled)) return false;
    }
    return true;
}

// BG_AV_NodeWorldStates (WorldStateDefines.h): alliance controlled, alliance assaulted, horde controlled,
// horde assaulted; a tower's destroyed state reports as controlled by its burner, as GetWorldStateType does.
inline constexpr std::array<std::array<uint32_t, 4>, kLocalAvNodeCount> kLocalAvNodeWorldStates = {{
    {1325, 1326, 1327, 1328}, {1333, 1335, 1334, 1336}, {1302, 1304, 1301, 1303}, {1341, 1343, 1342, 1344},
    {1346, 1348, 1347, 1349}, {1337, 1339, 1338, 1340}, {1329, 1331, 1330, 1332},
    {1361, 1375, 1370, 1378}, {1362, 1374, 1371, 1379}, {1363, 1376, 1372, 1380}, {1364, 1377, 1373, 1381},
    {1368, 1390, 1385, 1395}, {1367, 1389, 1384, 1394}, {1366, 1388, 1383, 1393}, {1365, 1387, 1382, 1392},
}};
// BG_AV_MineWorldStates: Alliance, neutral, Horde for the north (Irondeep) and south (Coldtooth) mine.
inline constexpr std::array<std::array<uint32_t, 3>, 2> kLocalAvMineWorldStates = {{{1358, 1360, 1359}, {1355, 1357, 1356}}};
inline constexpr uint32_t kLocalAvSnowfallNeutralState = 1966, kLocalAvAllianceScoreState = 3127,
    kLocalAvHordeScoreState = 3128, kLocalAvShowHordeScoreState = 3133, kLocalAvShowAllianceScoreState = 3134;

// BattlegroundAV::FillInitialWorldStates and its updates.
inline std::unordered_map<uint32_t, uint32_t> localAvWorldStates(const LocalAvView& v) {
    if (!v.match || !validLocalAvView(v)) return {};
    std::unordered_map<uint32_t, uint32_t> states;
    states.reserve(4 * kLocalAvNodeCount + 12);
    for (size_t i = 0; i < kLocalAvNodeCount; ++i) {
        const auto& ids = kLocalAvNodeWorldStates[i];
        const bool tower = i >= kLocalAvFirstTower;
        for (const auto j : {LocalAvNodeState::Assaulted, LocalAvNodeState::Controlled}) {
            const bool stateok = v.states[i] == j || (tower && v.states[i] == LocalAvNodeState::Destroyed && j == LocalAvNodeState::Controlled);
            const size_t column = j == LocalAvNodeState::Controlled ? 0 : 1;
            states[ids[column]] = v.owners[i] == LocalAvTeam::Alliance && stateok;
            states[ids[column + 2]] = v.owners[i] == LocalAvTeam::Horde && stateok;
        }
    }
    if (v.owners[kLocalAvSnowfall] == LocalAvTeam::Neutral) states[kLocalAvSnowfallNeutralState] = 1;
    states[kLocalAvAllianceScoreState] = uint32_t(v.score[0]);
    states[kLocalAvHordeScoreState] = uint32_t(v.score[1]);
    const bool inProgress = v.phase == 4;
    states[kLocalAvShowAllianceScoreState] = inProgress;
    states[kLocalAvShowHordeScoreState] = inProgress;
    for (size_t m = 0; m < 2; ++m) {
        const size_t owner = v.mines[m] == LocalAvTeam::Alliance ? 0 : v.mines[m] == LocalAvTeam::Horde ? 2 : 1;
        for (size_t k = 0; k < 3; ++k) states[kLocalAvMineWorldStates[m][k]] = k == owner;
    }
    return states;
}

inline bool localAvCurrent(const LocalAvView& v, const LocalBgOwnerView& bg,
    uint64_t owner, uint32_t map, uint32_t instance, uint32_t positionRevision, bool loading) {
    if (loading || !v.match || !validLocalAvView(v) || !validLocalBgOwnerView(bg) ||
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

template<class Writer> bool writeLocalAvView(Writer& w, const LocalAvView& v) {
    if (!validLocalAvView(v)) return false;
    w.u64(v.owner); w.u64(v.match); w.u64(v.directorRevision);
    w.u32(v.profile); w.u32(v.map); w.u32(v.instance); w.u32(v.positionRevision); w.u32(v.remainingMs);
    for (auto score : v.score) w.u32(uint32_t(score));
    for (auto owner : v.owners) w.u8(uint8_t(owner));
    for (auto state : v.states) w.u8(uint8_t(state));
    for (auto mine : v.mines) w.u8(uint8_t(mine));
    w.u8(v.bracket); w.u8(v.phase); w.u8(v.winner);
    return true;
}

template<class Reader> bool readLocalAvView(Reader& r, LocalAvView& out) {
    LocalAvView v;
    v.owner = r.u64(); v.match = r.u64(); v.directorRevision = r.u64();
    v.profile = r.u32(); v.map = r.u32(); v.instance = r.u32();
    v.positionRevision = r.u32(); v.remainingMs = r.u32();
    for (auto& score : v.score) {
        const auto raw = r.u32();
        if (raw > uint32_t(kLocalAvViewMaxScore)) return false;
        score = int32_t(raw);
    }
    for (auto& owner : v.owners) {
        const auto raw = r.u8();
        if (raw > uint8_t(LocalAvTeam::Neutral)) return false;
        owner = LocalAvTeam(raw);
    }
    for (auto& state : v.states) {
        const auto raw = r.u8();
        if (raw > uint8_t(LocalAvNodeState::Controlled)) return false;
        state = LocalAvNodeState(raw);
    }
    for (auto& mine : v.mines) {
        const auto raw = r.u8();
        if (raw > uint8_t(LocalAvTeam::Neutral)) return false;
        mine = LocalAvTeam(raw);
    }
    v.bracket = r.u8(); v.phase = r.u8(); v.winner = r.u8();
    if (!r.done() || !validLocalAvView(v)) return false;
    out = v;
    return true;
}

} // namespace wowee::game
