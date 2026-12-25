#pragma once

#include "game/local_strand_of_the_ancients.hpp"
#include "game/local_battleground_snapshot.hpp"
#include <unordered_map>

namespace wowee::game {

// Live, owner-bound view of one host-authoritative Strand of the Ancients match: the LAN projection of
// LocalStrandOfTheAncients (never saved), mirroring LocalAvView.
struct LocalSaView {
    uint64_t owner = 0, match = 0, directorRevision = 0;
    uint32_t profile = 0, map = 0, instance = 0, positionRevision = 0, remainingMs = 0;
    LocalSaStatus status = LocalSaStatus::NotStarted;
    LocalSaTeam attackers = LocalSaTeam::Alliance;
    bool timerEnabled = false;
    std::array<LocalSaGateState, kLocalSaGateCount> gates{};
    std::array<LocalSaTeam, kLocalSaGraveyardCount> graveyards{};
    std::array<uint8_t, 3> timer{}; // SendTime: minutes, tens of seconds, seconds
    uint8_t bracket = 0, phase = 0, winner = 2;
    bool operator==(const LocalSaView&) const = default;
};
inline constexpr size_t kLocalSaViewBytes = 24 + 20 + 3 + kLocalSaGateCount + kLocalSaGraveyardCount + 3 + 3;
static_assert(20 + 4 + kLocalSaViewBytes <= 1400);

inline LocalSaView localEmptySaView(uint64_t owner, uint64_t revision) {
    LocalSaView v; v.owner = owner; v.directorRevision = revision; return v;
}

inline bool validLocalSaView(const LocalSaView& v) {
    if (!v.owner || v.owner > 0x0000ffffffffffffULL || !v.directorRevision) return false;
    if (!v.match) {
        return !v.profile && !v.map && !v.instance && !v.positionRevision && !v.remainingMs &&
            v.status == LocalSaStatus::NotStarted && v.attackers == LocalSaTeam::Alliance && !v.timerEnabled &&
            v.gates == std::array<LocalSaGateState, kLocalSaGateCount>{} &&
            v.graveyards == std::array<LocalSaTeam, kLocalSaGraveyardCount>{} &&
            v.timer == std::array<uint8_t, 3>{} && !v.bracket && !v.phase && v.winner == 2;
    }
    if (!v.profile || v.map != kLocalStrandOfTheAncientsMap || !v.instance || v.instance > 65535 ||
        !v.positionRevision || v.bracket >= 16 || v.phase < 3 || v.phase > 5 ||
        (v.phase == 5 ? v.winner > 2 : v.winner != 2)) return false;
    if (v.status == LocalSaStatus::NotStarted || v.status > LocalSaStatus::Ended ||
        (v.attackers != LocalSaTeam::Alliance && v.attackers != LocalSaTeam::Horde)) return false;
    if (v.timer[0] > 10 || v.timer[1] > 5 || v.timer[2] > 9 || (v.timer[0] == 10 && (v.timer[1] || v.timer[2]))) return false;
    for (const auto gate : v.gates)
        if (gate < LocalSaGateState::Ok || gate > LocalSaGateState::Destroyed) return false;
    // The beach is always the attackers'; the others are a team's, never neutral.
    if (v.graveyards[size_t(LocalSaGraveyardId::Beach)] != v.attackers) return false;
    for (const auto gy : v.graveyards) if (gy != LocalSaTeam::Alliance && gy != LocalSaTeam::Horde) return false;
    return true;
}

// BattlegroundSA::FillInitialWorldStates, SendTime and the updates of CaptureGraveyard / EventPlayerDamagedGO.
inline std::unordered_map<uint32_t, uint32_t> localSaWorldStates(const LocalSaView& v) {
    if (!v.match || !validLocalSaView(v)) return {};
    std::unordered_map<uint32_t, uint32_t> states;
    states.reserve(25);
    const bool ally = v.attackers == LocalSaTeam::Alliance, horde = v.attackers == LocalSaTeam::Horde;
    for (size_t i = 0; i < kLocalSaGateCount; ++i) states[kLocalSaGates[i].worldState] = uint32_t(v.gates[i]);
    states[kLocalSaWsBonusTimer] = 0;
    states[kLocalSaWsHordeAttacks] = horde;
    states[kLocalSaWsAllianceAttacks] = ally;
    states[kLocalSaWsEnableTimer] = v.timerEnabled;
    states[kLocalSaWsTimerMinutes] = v.timer[0];
    states[kLocalSaWsTimerTens] = v.timer[1];
    states[kLocalSaWsTimerSeconds] = v.timer[2];
    const auto gy = [&](LocalSaGraveyardId id, LocalSaTeam team) { return uint32_t(v.graveyards[size_t(id)] == team); };
    states[kLocalSaWsRightGyH] = gy(LocalSaGraveyardId::Right, LocalSaTeam::Horde);
    states[kLocalSaWsLeftGyH] = gy(LocalSaGraveyardId::Left, LocalSaTeam::Horde);
    states[kLocalSaWsCenterGyH] = gy(LocalSaGraveyardId::Central, LocalSaTeam::Horde);
    states[kLocalSaWsRightGyA] = gy(LocalSaGraveyardId::Right, LocalSaTeam::Alliance);
    states[kLocalSaWsLeftGyA] = gy(LocalSaGraveyardId::Left, LocalSaTeam::Alliance);
    states[kLocalSaWsCenterGyA] = gy(LocalSaGraveyardId::Central, LocalSaTeam::Alliance);
    states[kLocalSaWsHordeDefenseToken] = ally;
    states[kLocalSaWsAllianceDefenseToken] = horde;
    states[kLocalSaWsLeftAttackTokenH] = horde;
    states[kLocalSaWsRightAttackTokenH] = horde;
    states[kLocalSaWsRightAttackTokenA] = ally;
    states[kLocalSaWsLeftAttackTokenA] = ally;
    return states;
}

inline bool localSaCurrent(const LocalSaView& v, const LocalBgOwnerView& bg,
    uint64_t owner, uint32_t map, uint32_t instance, uint32_t positionRevision, bool loading) {
    if (loading || !v.match || !validLocalSaView(v) || !validLocalBgOwnerView(bg) ||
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

template<class Writer> bool writeLocalSaView(Writer& w, const LocalSaView& v) {
    if (!validLocalSaView(v)) return false;
    w.u64(v.owner); w.u64(v.match); w.u64(v.directorRevision);
    w.u32(v.profile); w.u32(v.map); w.u32(v.instance); w.u32(v.positionRevision); w.u32(v.remainingMs);
    w.u8(uint8_t(v.status)); w.u8(uint8_t(v.attackers)); w.u8(v.timerEnabled ? 1 : 0);
    for (auto gate : v.gates) w.u8(uint8_t(gate));
    for (auto gy : v.graveyards) w.u8(uint8_t(gy));
    for (auto digit : v.timer) w.u8(digit);
    w.u8(v.bracket); w.u8(v.phase); w.u8(v.winner);
    return true;
}

template<class Reader> bool readLocalSaView(Reader& r, LocalSaView& out) {
    LocalSaView v;
    v.owner = r.u64(); v.match = r.u64(); v.directorRevision = r.u64();
    v.profile = r.u32(); v.map = r.u32(); v.instance = r.u32();
    v.positionRevision = r.u32(); v.remainingMs = r.u32();
    const auto status = r.u8(), attackers = r.u8(), timer = r.u8();
    if (status > uint8_t(LocalSaStatus::Ended) || attackers > uint8_t(LocalSaTeam::Neutral) || timer > 1) return false;
    v.status = LocalSaStatus(status); v.attackers = LocalSaTeam(attackers); v.timerEnabled = timer != 0;
    for (auto& gate : v.gates) {
        const auto raw = r.u8();
        if (raw > uint8_t(LocalSaGateState::Destroyed)) return false;
        gate = LocalSaGateState(raw);
    }
    for (auto& gy : v.graveyards) {
        const auto raw = r.u8();
        if (raw > uint8_t(LocalSaTeam::Neutral)) return false;
        gy = LocalSaTeam(raw);
    }
    for (auto& digit : v.timer) digit = r.u8();
    v.bracket = r.u8(); v.phase = r.u8(); v.winner = r.u8();
    if (!r.done() || !validLocalSaView(v)) return false;
    out = v;
    return true;
}

} // namespace wowee::game
