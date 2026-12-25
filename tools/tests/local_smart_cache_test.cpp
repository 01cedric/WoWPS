#include "game/local_smart_cache.hpp"
#include "game/local_npc_spell_profiles.hpp"
#include <cassert>
#include <cstdio>
#include <chrono>
#include <algorithm>
#include <vector>
using namespace wowee::game;
using Cache = LocalSmartCache<LocalNpcSmartRange>;

int main(int argc,char**) {
    Cache cache;
    int validations=0,lookups=0;
    const auto lookup=[&](int64_t id){++lookups;return localNpcSmartRows(id);};
    bool allowed=false;
    const auto check=[&](auto rows){++validations;return allowed && rows.first!=rows.second;};
    assert(!cache.usable(4008,lookup,check));
    allowed=true;
    assert(cache.usable(4008,lookup,check) && validations==2 && lookups==1);
    {
        Cache::Step step(cache);
        for(int i=0;i<100;++i)assert(cache.usable(4008,lookup,check));
        assert(lookups==1 && validations==3);
        assert(cache.rows(4520,lookup)==localNpcSmartRows(4520));
        assert(cache.usable(4008,lookup,check) && validations==4 && lookups==3);
        assert(cache.rows(-128993,lookup)==localNpcSmartRows(-128993));
        assert(cache.rows(128993,lookup)==localNpcSmartRows(128993));
        assert(cache.rows(0,lookup)==localNpcSmartRows(0));
    }
    allowed=false;
    {
        Cache::Step step(cache);
        for(int i=0;i<100;++i)assert(!cache.usable(4008,lookup,check));
        assert(validations==5);
    }
    for(const auto& r : kLocalNpcSpellProfiles)
        assert(cache.rows(r.owner,lookup)==localNpcSmartRows(r.owner));
    puts("PASS all generated SmartAI owner ranges, collisions, signed identities, positive and negative admission");
    if(argc==1)return 0;
    std::vector<int64_t> ids;
    for(const auto& r:kLocalNpcSpellProfiles)if(ids.empty() || ids.back()!=r.owner)ids.push_back(r.owner);
    std::vector<double> results[2];
    for(int rep=0;rep<11;++rep){
        uint64_t sums[2]{};
        for(int side=0;side<2;++side) {
            int mode=side^(rep%2);
            auto start=std::chrono::steady_clock::now();
            for(int step=0;step<1200;++step){
                Cache::Step tick(cache);
                for(int i=0;i<256;++i){
                    const auto id=ids[(step+i%64)%ids.size()];
                    const auto rows=mode?cache.rows(id,localNpcSmartRows):localNpcSmartRows(id);
                    sums[mode]+=rows.second-rows.first;
                }
            }
            results[mode].push_back(std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count()/1200);
        }
        assert(sums[0]==sums[1]);
    }
    for(auto& list:results)std::sort(list.begin(),list.end());
    printf("256 SmartAI range lookups (64 owners) median of 11: %.2f -> %.2f us\n",results[0][5],results[1][5]);
}
