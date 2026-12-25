#pragma once

#include "game/local_isle_of_conquest.hpp"
#include "game/local_battleground_snapshot.hpp"
#include <unordered_map>

namespace wowee::game {

// Live, owner-bound view of one host-authoritative Isle of Conquest match: the LAN projection of
// LocalIsleOfConquest (never saved), mirroring LocalSaView.
struct LocalIcView {
    uint64_t owner = 0, match = 0, directorRevision = 0;
    uint32_t profile = 0, map = 0, instance = 0, positionRevision = 0, remainingMs = 0;
    LocalIcStatus status = LocalIcStatus::NotStarted;
    bool doorsClosed = false, bossesActive = false;
    std::array<uint16_t, 2> reinforcements{};
    std::array<LocalIcNodeState, kLocalIcNodeCount> nodes{};
    std::array<LocalIcGateState, kLocalIcGateCount> gates{};
    uint8_t bracket = 0, phase = 0, winner = 2;
    bool operator==(const LocalIcView&) const = default;
};
inline constexpr size_t kLocalIcViewBytes = 24 + 20 + 3 + 4 + kLocalIcNodeCount + kLocalIcGateCount + 3;
static_assert(20 + 4 + kLocalIcViewBytes <= 1400);

inline LocalIcView localEmptyIcView(uint64_t owner, uint64_t revision) {
    LocalIcView v; v.owner = owner; v.directorRevision = revision; return v;
}

inline bool validLocalIcView(const LocalIcView& v) {
    if (!v.owner || v.owner > 0x0000ffffffffffffULL || !v.directorRevision) return false;
    if (!v.match) {
        return !v.profile && !v.map && !v.instance && !v.positionRevision && !v.remainingMs &&
            v.status == LocalIcStatus::NotStarted && !v.doorsClosed && !v.bossesActive &&
            v.reinforcements == std::array<uint16_t, 2>{} &&
            v.nodes == std::array<LocalIcNodeState, kLocalIcNodeCount>{} &&
            v.gates == std::array<LocalIcGateState, kLocalIcGateCount>{} && !v.bracket && !v.phase && v.winner == 2;
    }
    if (!v.profile || v.map != kLocalIsleOfConquestMap || !v.instance || v.instance > 65535 ||
        !v.positionRevision || v.bracket >= 16 || v.phase < 3 || v.phase > 5 ||
        (v.phase == 5 ? v.winner > 2 : v.winner != 2)) return false;
    if (v.status > LocalIcStatus::Ended) return false;
    for (const auto node : v.nodes) if (node > LocalIcNodeState::ControlledH) return false;
    // A keep's banner never turns neutral.
    if (v.nodes[size_t(LocalIcNodeId::GraveyardA)] == LocalIcNodeState::Uncontrolled ||
        v.nodes[size_t(LocalIcNodeId::GraveyardH)] == LocalIcNodeState::Uncontrolled) return false;
    bool destroyed = false;
    for (const auto gate : v.gates) {
        if (gate < LocalIcGateState::Ok || gate > LocalIcGateState::Destroyed) return false;
        destroyed |= gate == LocalIcGateState::Destroyed;
    }
    // The bosses wake with the first fallen gate; a fallen gate needs the closed doors.
    if (destroyed != v.bossesActive || (destroyed && !v.doorsClosed)) return false;
    return true;
}

// BattlegroundIC::FillInitialWorldStates and the updates of UpdateNodeWorldState, DestroyGate and the
// reinforcement changes: every state of a node or gate, the current one 1.
inline std::unordered_map<uint32_t, uint32_t> localIcWorldStates(const LocalIcView& v) {
    if (!v.match || !validLocalIcView(v)) return {};
    std::unordered_map<uint32_t, uint32_t> states;
    states.reserve(4 + 2 * kLocalIcGateCount + 5 * kLocalIcNodeCount);
    states[kLocalIcWsAllianceReinforcementSet] = 1;
    states[kLocalIcWsHordeReinforcementSet] = 1;
    states[kLocalIcWsAllianceReinforcement] = v.reinforcements[0];
    states[kLocalIcWsHordeReinforcement] = v.reinforcements[1];
    for (size_t i = 0; i < kLocalIcGateCount; ++i) {
        const bool open = v.gates[i] == LocalIcGateState::Destroyed;
        states[kLocalIcGates[i].closedWs] = !open;
        states[kLocalIcGates[i].openWs] = open;
    }
    for (size_t i = 0; i < kLocalIcNodeCount; ++i)
        for (size_t s = 0; s < 5; ++s) states[kLocalIcNodes[i].worldStates[s]] = size_t(v.nodes[i]) == s;
    return states;
}

inline bool localIcCurrent(const LocalIcView& v, const LocalBgOwnerView& bg,
    uint64_t owner, uint32_t map, uint32_t instance, uint32_t positionRevision, bool loading) {
    if (loading || !v.match || !validLocalIcView(v) || !validLocalBgOwnerView(bg) ||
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

template<class Writer> bool writeLocalIcView(Writer& w, const LocalIcView& v) {
    if (!validLocalIcView(v)) return false;
    w.u64(v.owner); w.u64(v.match); w.u64(v.directorRevision);
    w.u32(v.profile); w.u32(v.map); w.u32(v.instance); w.u32(v.positionRevision); w.u32(v.remainingMs);
    w.u8(uint8_t(v.status)); w.u8(v.doorsClosed ? 1 : 0); w.u8(v.bossesActive ? 1 : 0);
    w.u16(v.reinforcements[0]); w.u16(v.reinforcements[1]);
    for (auto node : v.nodes) w.u8(uint8_t(node));
    for (auto gate : v.gates) w.u8(uint8_t(gate));
    w.u8(v.bracket); w.u8(v.phase); w.u8(v.winner);
    return true;
}

template<class Reader> bool readLocalIcView(Reader& r, LocalIcView& out) {
    LocalIcView v;
    v.owner = r.u64(); v.match = r.u64(); v.directorRevision = r.u64();
    v.profile = r.u32(); v.map = r.u32(); v.instance = r.u32();
    v.positionRevision = r.u32(); v.remainingMs = r.u32();
    const auto status = r.u8(), doors = r.u8(), bosses = r.u8();
    if (status > uint8_t(LocalIcStatus::Ended) || doors > 1 || bosses > 1) return false;
    v.status = LocalIcStatus(status); v.doorsClosed = doors != 0; v.bossesActive = bosses != 0;
    v.reinforcements[0] = r.u16(); v.reinforcements[1] = r.u16();
    for (auto& node : v.nodes) {
        const auto raw = r.u8();
        if (raw > uint8_t(LocalIcNodeState::ControlledH)) return false;
        node = LocalIcNodeState(raw);
    }
    for (auto& gate : v.gates) {
        const auto raw = r.u8();
        if (raw > uint8_t(LocalIcGateState::Destroyed)) return false;
        gate = LocalIcGateState(raw);
    }
    v.bracket = r.u8(); v.phase = r.u8(); v.winner = r.u8();
    if (!r.done() || !validLocalIcView(v)) return false;
    out = v;
    return true;
}

} // namespace wowee::game
