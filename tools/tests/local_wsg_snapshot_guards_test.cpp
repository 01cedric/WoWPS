#include "game/local_wsg_snapshot.hpp"
#include <cassert>
#include <iostream>
#include <vector>
using namespace wowee::game;
namespace {
struct Writer {
    std::vector<uint8_t> bytes;
    void u8(uint8_t v){bytes.push_back(v);}
    void u32(uint32_t v){for(unsigned i=0;i<4;++i)u8(uint8_t(v>>(8*i)));}
    void u64(uint64_t v){for(unsigned i=0;i<8;++i)u8(uint8_t(v>>(8*i)));}
};
struct Reader {
    const std::vector<uint8_t>& bytes;size_t limit,pos=0;bool ok=true;
    uint8_t u8(){if(pos>=limit){ok=false;return 0;}return bytes[pos++];}
    uint32_t u32(){uint32_t v=0;for(unsigned i=0;i<4;++i)v|=uint32_t(u8())<<(8*i);return v;}
    uint64_t u64(){uint64_t v=0;for(unsigned i=0;i<8;++i)v|=uint64_t(u8())<<(8*i);return v;}
    bool done()const{return ok&&pos==limit;}
};
// Encodes deliberately malformed values without the production writer guard,
// so the real reader's transactional rejection is tested independently.
Writer raw(const LocalWsgView& v) {
    Writer w;w.u64(v.owner);w.u64(v.match);w.u64(v.directorRevision);
    w.u32(v.profile);w.u32(v.map);w.u32(v.instance);w.u32(v.positionRevision);w.u32(v.remainingMs);
    w.u8(v.bracket);w.u8(v.phase);w.u8(v.winner);
    for(auto n:v.captures)w.u8(n);for(auto n:v.flags)w.u8(n);for(auto n:v.carriers)w.u64(n);
    w.u32(v.ownerPhaseMask);w.u32(v.recentRemainingMs);w.u32(v.recentDurationMs);w.u32(v.assaultSpell);w.u64(v.ownerAuraApplication);
    return w;
}
void rejected(const LocalWsgView& bad,const LocalWsgView& sentinel) {
    assert(!validLocalWsgView(bad));Writer guarded;
    assert(!writeLocalWsgView(guarded,bad)&&guarded.bytes.empty());
    const auto wire=raw(bad);Reader r{wire.bytes,wire.bytes.size()};auto out=sentinel;
    assert(!readLocalWsgView(r,out)&&out==sentinel);
}
void accepted(const LocalWsgView& v) {
    assert(validLocalWsgView(v));Writer w;assert(writeLocalWsgView(w,v));
    assert(w.bytes.size()==kLocalWsgViewBytes);
    Reader r{w.bytes,w.bytes.size()};LocalWsgView out;
    assert(readLocalWsgView(r,out)&&out==v);
    for(size_t cut=0;cut<w.bytes.size();++cut) {
        Reader truncated{w.bytes,cut};auto sentinel=v;
        assert(!readLocalWsgView(truncated,sentinel)&&sentinel==v);
    }
}
}
int main() {
    LocalWsgView v;v.owner=1;v.match=2;v.directorRevision=3;v.profile=1;
    v.map=489;v.instance=10;v.positionRevision=1;v.phase=5;v.ownerPhaseMask=1;
    v.flags={4,4};v.remainingMs=500000;
    // Explicit neutral cancellation is valid with committed, unequal captures.
    v.captures={2,1};v.winner=2;accepted(v);
    // Timeout may select either side of a tie based on the last actual capture.
    v.captures={1,1};for(uint8_t winner:{uint8_t(0),uint8_t(1),uint8_t(2)}){v.winner=winner;accepted(v);}
    for(size_t side=0;side<2;++side) {
        auto terminal=v;terminal.captures={0,0};terminal.captures[side]=3;terminal.winner=uint8_t(side);accepted(terminal);
        auto bad=terminal;bad.winner=2;rejected(bad,v);
        bad=terminal;bad.winner=uint8_t(1-side);rejected(bad,v);
        for(uint8_t flag:{uint8_t(1),uint8_t(2),uint8_t(3)}) {
            bad=v;bad.flags[side]=flag;bad.carriers[side]=flag==2?42:0;rejected(bad,v);
        }
    }
    auto bad=v;bad.flags={2,2};bad.carriers={42,43};rejected(bad,v);
    auto active=v;active.phase=4;active.winner=2;active.flags={2,2};active.carriers={1,42};
    active.captures={0,0};active.ownerAuraApplication=99;active.assaultSpell=46392;accepted(active);
    bad=active;bad.ownerAuraApplication=0;rejected(bad,v);
    bad=active;bad.assaultSpell=46394;rejected(bad,v);
    bad=active;bad.flags[1]=1;bad.carriers[1]=0;rejected(bad,v);
    bad=active;bad.ownerPhaseMask=0;rejected(bad,v);
    bad=active;bad.recentRemainingMs=bad.recentDurationMs=3000;rejected(bad,v);
    active.flags={1,1};active.carriers={0,0};active.assaultSpell=0;
    active.recentRemainingMs=1;active.recentDurationMs=3000;accepted(active);
    bad=active;bad.recentDurationMs=60001;rejected(bad,v);
    bad=active;bad.recentRemainingMs=3001;rejected(bad,v);
    bad=active;bad.recentRemainingMs=0;rejected(bad,v);
    bad=active;bad.phase=5;bad.flags={4,4};rejected(bad,v);
    std::cout<<"PASS WSG finished projection rejects live flags/carriers and three-capture neutral/mismatched winner, preserves neutral cancellation and tie results transactionally\n";
}
