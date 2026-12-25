#pragma once
#include <cstddef>
#include <cstdint>

namespace wowee::game {
/// 4.1726 the per-row runOnce mask (SmartScriptHolder::runOnce) of a SmartAI owner's rows: 128 bits,
/// kLocalMaxNpcSpellProfilesPerEntry (Legoso 9759 has 71 rows; the old 64-bit mask refused it).
struct LocalSmartRowMask {
    uint64_t w[2]{};
    bool test(size_t i) const { return i<128&&((w[i>>6]>>(i&63))&1u); }
    void set(size_t i) { if(i<128)w[i>>6]|=uint64_t(1)<<(i&63); }
    void reset(size_t i) { if(i<128)w[i>>6]&=~(uint64_t(1)<<(i&63)); }
    void clear() { w[0]=w[1]=0; }
    void keep(const LocalSmartRowMask& m) { w[0]&=m.w[0]; w[1]&=m.w[1]; }
};
}
