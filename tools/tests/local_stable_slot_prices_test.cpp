#include "game/local_stable_slot_prices.hpp"
#include <cassert>
#include <iostream>
#include <utility>
#include <vector>
using namespace wowee;
std::vector<uint8_t> bytes(const std::vector<std::pair<uint32_t,uint32_t>>& rows,uint32_t fields=2) {
    std::vector<uint8_t> out{'W','D','B','C'};
    const auto write=[&](uint32_t value){for(unsigned i=0;i<4;++i)out.push_back(uint8_t(value>>(8*i)));};
    write(uint32_t(rows.size()));write(fields);write(8);write(1);
    for(const auto& [slot,price]:rows){write(slot);write(price);}out.push_back(0);return out;
}
int main() {
    game::LocalStableSlotPrices result;
    assert(!result.complete()&&!result.nextPrice(0));
    pipeline::DBCFile source;
    assert(source.load(bytes({{4,0xffffffff},{2,0},{1,123},{3,987654},{0,17},{5,999}})));
    std::string error="previous error";
    assert(game::importClientStableSlotPrices(&source,result,error)&&error.empty());
    assert(result.complete());
    assert(result.nextPrice(0)==123&&result.nextPrice(1)==0&&result.nextPrice(2)==987654&&result.nextPrice(3)==0xffffffff);
    assert(!result.nextPrice(4)&&!result.nextPrice(0xffffffff));
    const auto before=result;
    pipeline::DBCFile unloaded;
    for(const auto* invalid:std::array<const pipeline::DBCFile*,2>{nullptr,&unloaded}) {
        assert(!game::importClientStableSlotPrices(invalid,result,error)&&!error.empty()&&result==before);
    }
    for(const auto& rows:std::vector<std::vector<std::pair<uint32_t,uint32_t>>>{
        {},{{1,1},{2,2},{3,3}},{{1,1},{2,2},{3,3},{4,4},{1,9}},
        {{1,1},{2,2},{3,3},{4,4},{0,7},{0,8}}}) {
        pipeline::DBCFile bad;assert(bad.load(bytes(rows)));
        assert(!game::importClientStableSlotPrices(&bad,result,error)&&!error.empty()&&result==before);
    }
    pipeline::DBCFile wrongLayout;assert(wrongLayout.load(bytes({{1,1},{2,2},{3,3},{4,4}},1)));
    assert(!game::importClientStableSlotPrices(&wrongLayout,result,error)&&result==before);
    std::cout<<"PASS actual DBCFile stable price importer: exact supplied values, zero/max price, shuffled/irrelevant IDs, missing/duplicate/layout/null/unloaded atomic refusal; no authority purchase or original-client proof\n";
}
