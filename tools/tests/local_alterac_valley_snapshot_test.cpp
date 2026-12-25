#include "game/local_alterac_valley_snapshot.hpp"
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
LocalAvView viewOf(const LocalAlteracValley& rules) {
    LocalAvView v; v.owner = 5; v.match = rules.match(); v.directorRevision = 3; v.profile = 1; v.map = kLocalAlteracValleyMap;
    v.instance = 2; v.positionRevision = 4; v.phase = rules.finished() ? 5 : 4; v.winner = rules.finished() ? uint8_t(rules.winner()) : 2;
    v.score = {rules.score(LocalAvTeam::Alliance), rules.score(LocalAvTeam::Horde)};
    for (size_t i = 0; i < kLocalAvNodeCount; ++i) { v.owners[i] = rules.nodes()[i].owner; v.states[i] = rules.nodes()[i].state; }
    v.mines = rules.mines();
    return v;
}
}

// 4.910 the Alterac Valley LAN view and its world states (BattlegroundAV::FillInitialWorldStates).
int main() {
    const auto empty = localEmptyAvView(5, 1);
    assert(validLocalAvView(empty) && localAvWorldStates(empty).empty());
    LocalAlteracValley rules;
    assert(rules.start(7));
    auto view = viewOf(rules);
    assert(validLocalAvView(view));
    auto states = localAvWorldStates(view);
    // Start: the Alliance holds its aid station and Dun Baldar South, the Horde Frostwolf Hut and West tower.
    assert(states.at(1325) == 1 && states.at(1326) == 0 && states.at(1327) == 0 && states.at(1328) == 0);
    assert(states.at(1361) == 1 && states.at(1370) == 0 && states.at(1378) == 0);
    assert(states.at(1330) == 1 && states.at(1382) == 1 && states.at(1365) == 0);
    assert(states.at(1966) == 1 && states.at(3127) == 600 && states.at(3128) == 600 && states.at(3134) == 1);
    assert(states.at(1360) == 1 && states.at(1358) == 0 && states.at(1357) == 1);
    // Snowfall assaulted by the Horde: no neutral state, Horde assaulted on.
    assert(rules.assault(kLocalAvSnowfall, LocalAvTeam::Horde));
    // Dun Baldar South burnt by the Horde: reported as the Horde's "controlled" column (DESTROYED 1370).
    assert(rules.assault(7, LocalAvTeam::Horde) && rules.advance(kLocalAvSnowfallFirstCaptureMs));
    assert(rules.changeMineOwner(1, LocalAvTeam::Horde));
    view = viewOf(rules);
    states = localAvWorldStates(view);
    assert(!states.count(1966) && states.at(1342) == 1 && states.at(1344) == 0); // Snowfall now Horde controlled
    assert(states.at(1370) == 1 && states.at(1361) == 0 && states.at(1378) == 0);
    assert(states.at(3127) == 525 && states.at(1356) == 1 && states.at(1357) == 0);
    // Round trip and the closed byte layout.
    Writer w; assert(writeLocalAvView(w, view) && w.bytes.size() == kLocalAvViewBytes);
    Reader r{w.bytes}; LocalAvView back; assert(readLocalAvView(r, back) && back == view);
    auto bad = view; bad.states[2] = LocalAvNodeState::Destroyed; assert(!validLocalAvView(bad)); // graveyards never burn
    bad = view; bad.owners[1] = LocalAvTeam::Neutral; assert(!validLocalAvView(bad));
    bad = view; bad.map = 529; assert(!validLocalAvView(bad));
    bad = view; bad.score[0] = -1; assert(!validLocalAvView(bad));
    auto truncated = w.bytes; truncated.pop_back();
    Reader shortReader{truncated}; assert(!readLocalAvView(shortReader, back));
    std::puts("local_alterac_valley_snapshot_test: ok");
    return 0;
}
