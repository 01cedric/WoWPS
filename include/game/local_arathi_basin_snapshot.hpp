#pragma once

#include "game/local_arathi_basin.hpp"
#include "game/local_battleground_snapshot.hpp"

namespace wowee::game {

// Live, owner-bound view of one host-authoritative AB match. This is a LAN
// projection only; it is deliberately absent from character/replay saves.
struct LocalAbView {
    uint64_t owner = 0, match = 0, directorRevision = 0;
    uint32_t profile = 0, map = 0, instance = 0, positionRevision = 0, remainingMs = 0;
    std::array<uint32_t, 2> score{};
    std::array<uint16_t, LocalArathiBasin::NodeCount> captureRemainingMs{};
    std::array<uint8_t, 2> controlled{};
    std::array<LocalAbNodePhase, LocalArathiBasin::NodeCount> nodes{};
    uint8_t bracket = 0, phase = 0, winner = 2;
    bool operator==(const LocalAbView&) const = default;
};

inline constexpr size_t kLocalAbViewBytes = 24 + 20 + 8 + 10 + 2 + 5 + 3;
static_assert(20 + 4 + kLocalAbViewBytes <= 1400);

struct LocalAbWorldStateNodeIds { uint32_t neutralIcon, captureBase; };
// AzerothCore BattlegroundAB::Init / WorldStateDefines.h, ordered like
// LocalAbNodeId. Each node has a neutral icon plus one-hot state ids for
// Alliance occupied, Horde occupied, Alliance contested and Horde contested.
inline constexpr std::array<LocalAbWorldStateNodeIds, LocalArathiBasin::NodeCount>
    kLocalAbWorldStateNodeIds = {{{1842,1767},{1846,1782},{1845,1772},{1844,1792},{1843,1787}}};

inline bool validLocalAbView(const LocalAbView& v) {
    if (!v.owner || v.owner > 0x0000ffffffffffffULL || !v.directorRevision) return false;
    if (!v.match) {
        return !v.profile && !v.map && !v.instance && !v.positionRevision && !v.remainingMs &&
            v.score == std::array<uint32_t, 2>{} &&
            v.captureRemainingMs == std::array<uint16_t, LocalArathiBasin::NodeCount>{} &&
            v.controlled == std::array<uint8_t, 2>{} &&
            v.nodes == std::array<LocalAbNodePhase, LocalArathiBasin::NodeCount>{} &&
            !v.bracket && !v.phase && v.winner == 2;
    }
    if (!v.profile || v.map != kLocalArathiBasinMap || !v.instance || v.instance > 65535 ||
        !v.positionRevision || v.bracket >= 16 || v.phase < 3 || v.phase > 5 ||
        (v.phase == 5 ? v.winner > 1 : v.winner != 2) ||
        v.score[0] > kLocalAbMaxTeamScore || v.score[1] > kLocalAbMaxTeamScore ||
        (v.phase == 3 && (v.score[0] || v.score[1] || v.controlled[0] || v.controlled[1]))) return false;

    std::array<uint8_t, 2> counted{};
    for (size_t i = 0; i < v.nodes.size(); ++i) {
        const auto phase = v.nodes[i];
        if (phase > LocalAbNodePhase::HordeContested) return false;
        const bool contested = phase == LocalAbNodePhase::AllianceContested ||
            phase == LocalAbNodePhase::HordeContested;
        if (contested != (v.captureRemainingMs[i] != 0) ||
            v.captureRemainingMs[i] > kLocalAbNodeCaptureMs) return false;
        if (phase == LocalAbNodePhase::AllianceOccupied) ++counted[0];
        if (phase == LocalAbNodePhase::HordeOccupied) ++counted[1];
    }
    if (counted != v.controlled) return false;
    if (v.phase == 3 && std::any_of(v.nodes.begin(), v.nodes.end(),
        [](auto node) { return node != LocalAbNodePhase::Neutral; })) return false;
    if (v.phase == 5 && v.score[v.winner] < kLocalAbMaxTeamScore) return false;
    return true;
}

inline std::unordered_map<uint32_t,uint32_t> localAbWorldStates(const LocalAbView& v) {
    if (!v.match || !validLocalAbView(v)) return {};
    std::unordered_map<uint32_t,uint32_t> states;
    states.reserve(32);
    states[1779]=v.controlled[0]; states[1778]=v.controlled[1];
    states[1776]=v.score[0]; states[1777]=v.score[1];
    states[1780]=kLocalAbMaxTeamScore; states[1955]=kLocalAbNearVictoryScore; states[1861]=2;
    for (size_t i=0;i<v.nodes.size();++i) {
        const auto raw=uint32_t(v.nodes[i]);
        states[kLocalAbWorldStateNodeIds[i].neutralIcon]=raw==0;
        for(uint32_t phase=1;phase<=4;++phase)
            states[kLocalAbWorldStateNodeIds[i].captureBase+phase-1]=raw==phase;
    }
    return states;
}

inline bool localAbCurrent(const LocalAbView& v, const LocalBgOwnerView& bg,
    uint64_t owner, uint32_t map, uint32_t instance, uint32_t positionRevision, bool loading) {
    if (loading || !v.match || !validLocalAbView(v) || !validLocalBgOwnerView(bg) ||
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

template<class Writer> bool writeLocalAbView(Writer& w, const LocalAbView& v) {
    if (!validLocalAbView(v)) return false;
    w.u64(v.owner); w.u64(v.match); w.u64(v.directorRevision);
    w.u32(v.profile); w.u32(v.map); w.u32(v.instance); w.u32(v.positionRevision); w.u32(v.remainingMs);
    for (auto score : v.score) w.u32(score);
    for (auto remaining : v.captureRemainingMs) w.u16(remaining);
    for (auto count : v.controlled) w.u8(count);
    for (auto node : v.nodes) w.u8(uint8_t(node));
    w.u8(v.bracket); w.u8(v.phase); w.u8(v.winner);
    return true;
}

template<class Reader> bool readLocalAbView(Reader& r, LocalAbView& out) {
    LocalAbView v;
    v.owner = r.u64(); v.match = r.u64(); v.directorRevision = r.u64();
    v.profile = r.u32(); v.map = r.u32(); v.instance = r.u32();
    v.positionRevision = r.u32(); v.remainingMs = r.u32();
    for (auto& score : v.score) score = r.u32();
    for (auto& remaining : v.captureRemainingMs) remaining = r.u16();
    for (auto& count : v.controlled) count = r.u8();
    for (auto& node : v.nodes) {
        const auto raw = r.u8();
        if (raw > uint8_t(LocalAbNodePhase::HordeContested)) return false;
        node = LocalAbNodePhase(raw);
    }
    v.bracket = r.u8(); v.phase = r.u8(); v.winner = r.u8();
    if (!r.done() || !validLocalAbView(v)) return false;
    out = v;
    return true;
}

} // namespace wowee::game
