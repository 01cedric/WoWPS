#include "game/local_isle_of_conquest_snapshot.hpp"
#include <cassert>
#include <cstdio>
#include <vector>

using namespace wowee::game;

namespace {
struct Writer {
    std::vector<uint8_t> bytes;
    template<class T> void put(T v) { for (size_t i = 0; i < sizeof(T); ++i) bytes.push_back(uint8_t(uint64_t(v) >> (8 * i))); }
    void u8(uint8_t v) { put(v); } void u16(uint16_t v) { put(v); } void u32(uint32_t v) { put(v); } void u64(uint64_t v) { put(v); }
};
struct Reader {
    const std::vector<uint8_t>& bytes; size_t at = 0; bool bad = false;
    template<class T> T get() {
        if (at + sizeof(T) > bytes.size()) { bad = true; return 0; }
        uint64_t v = 0; for (size_t i = 0; i < sizeof(T); ++i) v |= uint64_t(bytes[at + i]) << (8 * i);
        at += sizeof(T); return T(v);
    }
    uint8_t u8() { return get<uint8_t>(); } uint16_t u16() { return get<uint16_t>(); }
    uint32_t u32() { return get<uint32_t>(); } uint64_t u64() { return get<uint64_t>(); }
    bool done() const { return !bad && at == bytes.size(); }
};
LocalIcView viewOf(const LocalIsleOfConquest& rules) {
    LocalIcView v; v.owner = 5; v.match = rules.match(); v.directorRevision = 3; v.profile = 1; v.map = kLocalIsleOfConquestMap;
    v.instance = 2; v.positionRevision = 4; v.phase = rules.finished() ? 5 : 4; v.winner = rules.finished() ? uint8_t(rules.winner()) : 2;
    v.status = rules.status(); v.doorsClosed = rules.doorsClosed(); v.bossesActive = rules.bossesActive();
    v.reinforcements = rules.reinforcements();
    for (size_t i = 0; i < kLocalIcNodeCount; ++i) v.nodes[i] = rules.nodes()[i].state;
    for (size_t i = 0; i < kLocalIcGateCount; ++i) v.gates[i] = rules.gates()[i].state;
    return v;
}
LocalIcView roundTrip(const LocalIcView& v) {
    Writer w; assert(writeLocalIcView(w, v) && w.bytes.size() == kLocalIcViewBytes);
    Reader r{w.bytes}; LocalIcView out; assert(readLocalIcView(r, out) && out == v);
    return out;
}
}

// 4.950 the Isle of Conquest LAN view and its world states (BattlegroundIC::FillInitialWorldStates).
int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const auto empty = localEmptyIcView(5, 1);
    assert(validLocalIcView(empty) && localIcWorldStates(empty).empty());
    LocalIsleOfConquest ic; assert(ic.start(9));
    auto v = roundTrip(viewOf(ic));
    auto ws = localIcWorldStates(v);
    assert(ws.at(kLocalIcWsAllianceReinforcementSet) == 1 && ws.at(kLocalIcWsHordeReinforcementSet) == 1);
    assert(ws.at(kLocalIcWsAllianceReinforcement) == 300 && ws.at(kLocalIcWsHordeReinforcement) == 300);
    assert(ws.at(4311) == 1 && ws.at(4315) == 0 && ws.at(4313) == 0);         // refinery neutral
    assert(ws.at(4339) == 1 && ws.at(4341) == 0 && ws.at(4344) == 0 && ws.at(4345) == 1); // keeps controlled
    assert(ws.at(4328) == 1 && ws.at(4323) == 0);                                 // the Alliance front gate closed
    assert(ws.size() == 4 + 2 * kLocalIcGateCount + 5 * kLocalIcNodeCount);
    std::puts("PASS initial world states");
    // An assault turns the refinery contested; the closed doors and a fallen gate open its world state.
    assert(ic.setInProgress() && ic.advance(20000) && ic.clickFlag(195343, LocalIcTeam::Alliance));
    v = roundTrip(viewOf(ic)); ws = localIcWorldStates(v);
    assert(v.doorsClosed && ws.at(4315) == 1 && ws.at(4311) == 0);
    assert(ic.damageGate(2, 600001, LocalIcTeam::Horde) && ic.bossesActive());
    v = roundTrip(viewOf(ic)); ws = localIcWorldStates(v);
    assert(ws.at(4328) == 0 && ws.at(4323) == 1 && v.bossesActive);
    assert(ic.playerKilled(LocalIcTeam::Alliance, LocalIcTeam::Horde));
    v = roundTrip(viewOf(ic)); assert(localIcWorldStates(v).at(kLocalIcWsAllianceReinforcement) == 299);
    std::puts("PASS banner, gate and reinforcement updates");
    // Inconsistent views are refused.
    auto bad = v; bad.bossesActive = false; assert(!validLocalIcView(bad));
    bad = v; bad.nodes[size_t(LocalIcNodeId::GraveyardA)] = LocalIcNodeState::Uncontrolled; assert(!validLocalIcView(bad));
    bad = v; bad.map = 607; assert(!validLocalIcView(bad));
    bad = v; bad.winner = 0; assert(!validLocalIcView(bad));
    Writer w; assert(writeLocalIcView(w, v)); w.bytes.back() = 7; Reader r{w.bytes}; LocalIcView out; assert(!readLocalIcView(r, out));
    Writer t; assert(writeLocalIcView(t, v)); t.bytes.push_back(0); Reader tr{t.bytes}; assert(!readLocalIcView(tr, out));
    std::puts("PASS refusals");
    // The boss ends it: phase 5 with the winner.
    assert(ic.bossKilled(kLocalIcAllianceBoss));
    v = roundTrip(viewOf(ic)); assert(v.status == LocalIcStatus::Ended && v.phase == 5 && v.winner == 1);
    std::puts("local_isle_of_conquest_snapshot_test: ok");
    return 0;
}
