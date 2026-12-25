#include "game/local_battleground_snapshot.hpp"
#include <cassert>
#include <cstdio>
using namespace wowee::game;
struct Writer {
    std::vector<uint8_t> bytes;
    void u8(uint8_t v) { bytes.push_back(v); }
    void u32(uint32_t v) { for (unsigned i = 0; i < 4; ++i) u8(uint8_t(v >> (8 * i))); }
    void u64(uint64_t v) { for (unsigned i = 0; i < 8; ++i) u8(uint8_t(v >> (8 * i))); }
};
struct Reader {
    const std::vector<uint8_t>& bytes; size_t at = 0; bool ok = true;
    uint8_t u8() { if (at >= bytes.size()) { ok = false; return 0; } return bytes[at++]; }
    uint32_t u32() { uint32_t v = 0; for (unsigned i = 0; i < 4; ++i) v |= uint32_t(u8()) << (8 * i); return v; }
    uint64_t u64() { uint64_t v = 0; for (unsigned i = 0; i < 8; ++i) v |= uint64_t(u8()) << (8 * i); return v; }
    bool done() const { return ok && at == bytes.size(); }
};
static void reject(const std::vector<uint8_t>& bytes) {
    LocalBgOwnerView previous; previous.owner = 777; previous.revision = 99;
    Reader r{bytes}; assert(!readLocalBgOwnerView(r, previous));
    assert(previous.owner == 777 && previous.revision == 99 && previous.slots.empty() && previous.players.empty());
}
int main() {
    LocalBgOwnerView view; view.owner = 1; view.revision = 100;
    view.slots = {{1, 0, 3, 529, 0, 0, 0, 1, 0, 2, false},
                  {2, 0, 7, 566, 0, 0, 0, 1, 0, 2, false},
                  {3, 1234, 1, 30, 60000, 0, 0, 2, 0, 2, false}};
    for (uint64_t id = 1; id <= 80; ++id) view.players.push_back({id, uint8_t(id > 40), false, false});
    assert(validLocalBgOwnerView(view)); Writer w; assert(writeLocalBgOwnerView(w, view));
    assert(w.bytes.size() == kLocalBgOwnerViewMaxBytes && 20 + w.bytes.size() < 1400);
    Reader r{w.bytes}; LocalBgOwnerView decoded; assert(readLocalBgOwnerView(r, decoded));
    assert(decoded.owner == 1 && decoded.revision == 100 && decoded.slots.size() == 3 && decoded.players.size() == 80);
    for (size_t size = 0; size < w.bytes.size(); ++size) reject({w.bytes.begin(), w.bytes.begin() + size});
    auto corrupt = w.bytes; corrupt.push_back(0); reject(corrupt);
    corrupt = w.bytes; corrupt[16] = 4; reject(corrupt);
    corrupt = w.bytes; corrupt[17 + 33] = 2; reject(corrupt); // Invalid boolean, not normalized.
    corrupt = w.bytes; corrupt[17 + 3 * kLocalBgQueueViewBytes] = 81; reject(corrupt);
    corrupt = w.bytes; corrupt[17 + 3 * kLocalBgQueueViewBytes + 1 + 9] = 4; reject(corrupt);
    corrupt = w.bytes; corrupt[17 + 3 * kLocalBgQueueViewBytes + 1 + 8] = 2; reject(corrupt);
    auto bad = view; bad.players[1].guid = 1; Writer invalid; assert(!writeLocalBgOwnerView(invalid, bad)); assert(invalid.bytes.empty());
    bad = view; bad.players[0].guid = 999; assert(!validLocalBgOwnerView(bad));
    bad = view; bad.slots[1].profile = bad.slots[0].profile; assert(!validLocalBgOwnerView(bad));
    bad = view; bad.slots[1].ticket = bad.slots[0].ticket; assert(!validLocalBgOwnerView(bad));
    bad = view; bad.slots[1].match = 999; bad.slots[1].phase = 2; assert(!validLocalBgOwnerView(bad));
    view.slots.resize(1); view.slots[0] = {1, 1, 4, 559, 0, 0, 2, 4, 0, 2, false};
    view.players = {{1, 0, true, true}, {2, 0, true, true}, {3, 1, true, true}, {4, 1, true, true}};
    assert(validLocalBgOwnerView(view)); view.players[0].entered = false; assert(!validLocalBgOwnerView(view));
    view.slots[0].phase = 3; assert(validLocalBgOwnerView(view)); view.players[0].accepted = false; assert(!validLocalBgOwnerView(view));
    view.players[0].accepted=true;view.slots[0].instanceId=65535;
    Writer enteredWorld;assert(writeLocalBgOwnerView(enteredWorld,view));
    Reader enteredReader{enteredWorld.bytes};LocalBgOwnerView enteredView;
    assert(readLocalBgOwnerView(enteredReader,enteredView)&&enteredView.slots[0].instanceId==65535);
    view.slots[0].instanceId=65536;assert(!validLocalBgOwnerView(view));
    view.slots[0].instanceId=7;view.slots[0].phase=2;assert(!validLocalBgOwnerView(view));
    view.slots[0].instanceId=0;
    view.players[0].accepted=false; // Restore the following entered-without-acceptance refusal case.
    view.slots[0].phase = 2; assert(validLocalBgOwnerView(view));
    view.players[0].entered = true; assert(!validLocalBgOwnerView(view));
    view.players[0].entered = false; view.slots[0].arenaSize = 3; assert(!validLocalBgOwnerView(view));
    std::puts("PASS 932-byte80-participant/3-slot codec, every truncation, malformed atomic rejection and phase/entry guards");
    return 0;
}
