#include "rendering/pose_clock.hpp"
#include "rendering/m2_track_sampler.hpp"
#include "rendering/frame_timing_window.hpp"
#include "ui/game_select_input.hpp"
#include <cassert>
#include <array>
#include <cstdio>
#include <limits>
using namespace wowee;
int main() {
    using namespace rendering;
    struct Clip { unsigned id,variationIndex; };
    std::vector<Clip> clips{{1,1},{0,0},{1,0},{9,3}};
    assert(pose::primary(clips,1)==2 && pose::primary(clips,9)==3 && pose::primary(clips,10)==-1);
    assert(pose::wrap(4001.f,400.f)==1.f && pose::wrap(INFINITY,1)==0 && pose::wrap(25,0)==0);
    for (unsigned interval : {1u,2u,4u}) {
        std::array<unsigned,16> updates{};
        for (unsigned id=1; id<=256; ++id) {
            unsigned count=0;
            assert(pose::due(id,0,interval,true));
            for (unsigned f=0;f<updates.size();++f)
                if (pose::due(id,f,interval,false)) { ++count; ++updates[f]; }
            assert(count==updates.size()/interval);
        }
        for (unsigned n:updates) assert(n==256/interval);
        std::printf("PASS %u-frame interval, 256 instances, peak %u -> %u evaluations after first pose, same total\n",
            interval,256u,updates[0]);
    }
    pipeline::M2AnimationTrack t;
    t.sequences.resize(1);
    auto& k=t.sequences[0];
    k.timestamps={0,0,100};k.vec3Values={{-1,0,0},{0,0,0},{10,0,0}};
    k.quatValues={{0,0,0,0},{1,0,0,0},{0,0,0,1}};
    t.interpolationType=1;
    assert(m2_track::sampleVec3(t,0,0,0,{},{}).x==0);
    assert(m2_track::sampleVec3(t,0,50,0,{},{}).x==5);
    auto q=m2_track::sampleQuat(t,0,50,0,{});
    assert(std::abs(glm::length(q)-1.f)<.0001f && std::abs(q.w-.70710678f)<.0001f);
    assert(m2_track::sampleQuat(t,-1,50,0,{}).w==1);
    t.globalSequence=0;
    assert(m2_track::sampleVec3(t,4,0,350,{100},{}).x==5);
    t.interpolationType=0;
    assert(m2_track::sampleVec3(t,0,0,98,{100},{}).x==0);
    t.globalSequence=-1;
    k.quatValues[1]={NAN,NAN,NAN,NAN};
    assert(m2_track::sampleQuat(t,0,30,0,{}).w==1);
    FrameTimingWindow w;
    for(int i=0;i<300;++i) w.add(1./60.,4.,9.);
    assert(w.overBudget==0 && std::abs(w.fps()-60.)<.001);
    w.add(.025,18,3);
    assert(w.overBudget==1 && w.over25ms==0 && w.updateOverBudget==1 && !w.renderOverBudget);
    w.reset();assert(!w.overBudget);
    ui::GameSelectInput input;
    assert(core::kGameVersionCount==7 && core::chosenGameVersion()=="wotlk");
    assert(input.advance(0,-1)==6 && input.advance(6,1)==0);
    assert(input.step(.4f,0,0,.01f)==0 && input.step(.6f,0,0,.01f)==1);
    assert(input.step(.4f,0,0,.1f)==0 && input.step(.6f,0,0,.31f)==1);
    assert(input.step(.1f,0,0,.01f)==0 && input.step(0,1,0,.01f)==-1);
    assert(input.step(0,0,1,.01f)==1 && input.step(0,1,1,.1f)==0);
    core::setChosenGameVersion("retail");assert(core::chosenGameVersion()=="wotlk");
    std::puts("PASS clip selection, duplicate keys, quaternion, global and discrete clocks, 60 Hz timing, edition navigation");
}
