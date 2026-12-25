// 4.1652 CPU-side tests of local_ground_height.hpp: Map::GetHeight's choice between the grid height and the
// static-tree floor (AzerothCore Map.cpp:1166-1198), and the fallback to the asked height without a sampler.
#include "game/local_ground_height.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;

static LocalGroundSample s(std::optional<float> grid,std::optional<float> vmap){return {grid,vmap};}

int main(){
    // Neither half: invalid.
    assert(localSelectGroundHeight(10.f,s({},{}))==kLocalInvalidHeight);
    // Only the grid: used when z is not below it (fuzzy by 0.05), else invalid (under the terrain).
    assert(localSelectGroundHeight(10.f,s(5.f,{}))==5.f);
    assert(localSelectGroundHeight(4.96f,s(5.f,{}))==5.f);
    assert(localSelectGroundHeight(4.9f,s(5.f,{}))==kLocalInvalidHeight);
    // Only the vmap floor.
    assert(localSelectGroundHeight(10.f,s({},8.f))==8.f);
    // Both: the vmap floor above the terrain wins (a building floor over the ground).
    assert(localSelectGroundHeight(10.f,s(5.f,8.f))==8.f);
    // Both, vmap below the terrain: the closer to z wins - the terrain here.
    assert(localSelectGroundHeight(10.f,s(5.f,2.f))==5.f);
    // Under the terrain (a cave): the grid half drops out, the vmap floor stays.
    assert(localSelectGroundHeight(-3.f,s(5.f,-4.f))==-4.f);
    // Fallback helper: no sampler keeps z; a sampler answering nothing keeps z; an answer replaces it.
    LocalGroundSampler none;
    assert(localGroundZOr(none,0,1.f,2.f,33.f)==33.f);
    LocalGroundSampler empty=[](uint32_t,float,float,float,float){return LocalGroundSample{};};
    assert(localGroundZOr(empty,0,1.f,2.f,33.f)==33.f);
    float seenSearch=0.f;
    LocalGroundSampler terrain=[&](uint32_t map,float,float,float,float search){seenSearch=search;return map==571?s(30.f,{}):LocalGroundSample{};};
    assert(localGroundZOr(terrain,571,1.f,2.f,33.f)==30.f);
    assert(seenSearch==kLocalDefaultHeightSearch);
    assert(localGroundZOr(terrain,0,1.f,2.f,33.f)==33.f);
    std::cout<<"local ground height tests passed\n";
}
