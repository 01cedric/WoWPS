#include "game/local_strand_of_the_ancients_snapshot.hpp"
#include <cassert>
#include <cstdio>
#include <vector>

using namespace wowee::game;

namespace {
struct Writer {
    std::vector<uint8_t> bytes;
    template<class T> void put(T v) { for (size_t i = 0; i < sizeof(T); ++i) bytes.push_back(uint8_t(uint64_t(v) >> (8 * i))); }
    void u8(uint8_t v) { put(v); } void u32(uint32_t v) { put(v); } void u64(uint64_t v) { put(v); }
};
struct Reader {
    const std::vector<uint8_t>& bytes; size_t at = 0; bool bad = false;
    template<class T> T get() {
        if (at + sizeof(T) > bytes.size()) { bad = true; return 0; }
        uint64_t v = 0; for (size_t i = 0; i < sizeof(T); ++i) v |= uint64_t(bytes[at + i]) << (8 * i);
        at += sizeof(T); return T(v);
    }
    uint8_t u8() { return get<uint8_t>(); } uint32_t u32() { return get<uint32_t>(); } uint64_t u64() { return get<uint64_t>(); }
    bool done() const { return !bad && at == bytes.size(); }
};
LocalSaView viewOf(const LocalStrandOfTheAncients& rules) {
    LocalSaView v; v.owner = 5; v.match = rules.match(); v.directorRevision = 3; v.profile = 1; v.map = kLocalStrandOfTheAncientsMap;
    v.instance = 2; v.positionRevision = 4; v.phase = rules.finished() ? 5 : 4; v.winner = rules.finished() ? uint8_t(rules.winner()) : 2;
    v.status = rules.status(); v.attackers = rules.attackers(); v.timerEnabled = rules.timerEnabled();
    for (size_t i = 0; i < kLocalSaGateCount; ++i) v.gates[i] = rules.gates()[i].state;
    v.graveyards = rules.graveyards();
    if (rules.status() == LocalSaStatus::RoundOne || rules.status() == LocalSaStatus::RoundTwo) {
        const auto t = rules.timer(); for (size_t k = 0; k < 3; ++k) v.timer[k] = uint8_t(t[k]);
    }
    return v;
}
}

// 4.944 the Strand of the Ancients LAN view and its world states (BattlegroundSA::FillInitialWorldStates).
int main() {
    const auto empty = localEmptySaView(5, 1);
    assert(validLocalSaView(empty) && localSaWorldStates(empty).empty());
    assert(!validLocalSaView(localEmptySaView(5, 0)));
    LocalStrandOfTheAncients rules;
    assert(rules.start(7, LocalSaTeam::Horde));
    auto view = viewOf(rules);
    assert(validLocalSaView(view));
    auto states = localSaWorldStates(view);
    // Warmup: every gate intact, the Horde attacks, the Alliance defends; graveyards are the defenders' but the beach.
    for (const auto& gate : kLocalSaGates) assert(states.at(gate.worldState) == 1);
    assert(states.at(kLocalSaWsHordeAttacks) == 1 && states.at(kLocalSaWsAllianceAttacks) == 0);
    assert(states.at(kLocalSaWsAllianceDefenseToken) == 1 && states.at(kLocalSaWsHordeDefenseToken) == 0);
    assert(states.at(kLocalSaWsLeftAttackTokenH) == 1 && states.at(kLocalSaWsRightAttackTokenA) == 0);
    assert(states.at(kLocalSaWsCenterGyA) == 1 && states.at(kLocalSaWsCenterGyH) == 0);
    assert(states.at(kLocalSaWsEnableTimer) == 0 && states.at(kLocalSaWsBonusTimer) == 0);
    // Round one: the timer runs, a damaged and a destroyed gate.
    while (rules.status() != LocalSaStatus::RoundOne) assert(rules.advance(1000) || rules.status() == LocalSaStatus::RoundOne);
    assert(rules.advance(61000));
    assert(rules.damageGate(0, 2500, LocalSaTeam::Horde) && rules.damageGate(2, 11000, LocalSaTeam::Horde));
    view = viewOf(rules);
    assert(validLocalSaView(view) && view.timerEnabled);
    states = localSaWorldStates(view);
    assert(states.at(kLocalSaWsEnableTimer) == 1);
    assert(states.at(kLocalSaGates[0].worldState) == 2 && states.at(kLocalSaGates[2].worldState) == 3);
    assert(states.at(kLocalSaWsTimerMinutes) * 60 + states.at(kLocalSaWsTimerTens) * 10 + states.at(kLocalSaWsTimerSeconds) <= 540);
    // A captured central graveyard switches its two states.
    view.graveyards[size_t(LocalSaGraveyardId::Central)] = LocalSaTeam::Horde;
    states = localSaWorldStates(view);
    assert(states.at(kLocalSaWsCenterGyH) == 1 && states.at(kLocalSaWsCenterGyA) == 0);
    // Round trip and the closed byte layout.
    Writer w; assert(writeLocalSaView(w, view) && w.bytes.size() == kLocalSaViewBytes);
    Reader r{w.bytes}; LocalSaView back; assert(readLocalSaView(r, back) && back == view);
    auto bad = view; bad.graveyards[size_t(LocalSaGraveyardId::Beach)] = LocalSaTeam::Alliance; assert(!validLocalSaView(bad));
    bad = view; bad.graveyards[2] = LocalSaTeam::Neutral; assert(!validLocalSaView(bad));
    bad = view; bad.gates[1] = LocalSaGateState(0); assert(!validLocalSaView(bad));
    bad = view; bad.map = 30; assert(!validLocalSaView(bad));
    bad = view; bad.timer = {10, 1, 0}; assert(!validLocalSaView(bad));
    bad = view; bad.attackers = LocalSaTeam::Neutral; assert(!validLocalSaView(bad));
    bad = view; bad.winner = 0; assert(!validLocalSaView(bad)); // a running slot has no winner
    auto truncated = w.bytes; truncated.pop_back();
    Reader shortReader{truncated}; assert(!readLocalSaView(shortReader, back));
    std::puts("local_strand_of_the_ancients_snapshot_test: ok");
    return 0;
}
