#include "game/local_arena_mmr_policy.hpp"
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <limits>
using namespace wowee::game;
int main() {
    uint32_t out=777;
    const LocalArenaMmrPolicy policy;
    assert(localApplyArenaMemberMmr(1910,2400,1500,-15,false,policy,out)&&out==1900);
    assert(localApplyArenaMemberMmr(1900,2400,1500,-15,false,policy,out)&&out==1900);
    assert(localApplyArenaMemberMmr(1800,2400,1500,-15,false,policy,out)&&out==1800);
    assert(localApplyArenaMemberMmr(1499,1500,1505,12,true,policy,out)&&out==1505);
    assert(localApplyArenaMemberMmr(1505,1505,1505,12,true,policy,out)&&out==1505);
    assert(localApplyArenaMemberMmr(2000,2000,1505,12,true,policy,out)&&out==2000);
    assert(localApplyArenaMemberMmr(0,0,0,INT32_MIN,false,policy,out)&&out==0);
    assert(localApplyArenaMemberMmr(4999,4999,5000,INT32_MAX,true,policy,out)&&out==5000);
    assert(localApplyArenaMemberMmr(1910,2400,1500,-15,false,{0},out)&&out==1910);
    assert(localApplyArenaMemberMmr(1910,2400,1500,INT32_MIN,false,{5000},out)&&out==0);
    for (const auto bad : {LocalArenaMmrPolicy{5001}, LocalArenaMmrPolicy{UINT32_MAX}}) {
        out=777;assert(!localApplyArenaMemberMmr(1500,1500,1500,12,true,bad,out)&&out==777);
    }
    out=777;
    assert(!localApplyArenaMemberMmr(1501,1500,1500,12,true,policy,out)&&out==777);
    assert(!localApplyArenaMemberMmr(1500,1500,5001,12,true,policy,out)&&out==777);
    assert(!localApplyArenaMemberMmr(1500,1500,1500,-1,true,policy,out)&&out==777);
    assert(!localApplyArenaMemberMmr(1500,1500,1500,1,false,policy,out)&&out==777);
    puts("PASS Arena participant MMR policy: historical floor, legacy below-floor no raise, winner team cap, extreme deltas and atomic invalid-input refusal");
}
