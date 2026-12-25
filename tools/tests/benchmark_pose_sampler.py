"""Compare animation track sampling with an uploaded source ZIP. Host CPU only."""
import os, pathlib, subprocess, sys, tempfile, zipfile
root = pathlib.Path(__file__).resolve().parents[2]
source = r'''
#include "rendering/m2_track_sampler.hpp"
#include "reference.hpp"
#include <chrono>
#include <cstdio>
#include <vector>
#include <cassert>
using namespace wowee;
using Clock=std::chrono::steady_clock;
using Track=pipeline::M2AnimationTrack;
template<bool before>
float sample(const std::vector<Track>& data,int phase) {
    float sum=0;
    for(unsigned frame=0;frame<64;++frame) {
        float t=float((frame+phase)*17%600);
        for(auto& track : data) {
            glm::quat q;
            if constexpr(before) q=rendering::old_track::sampleQuat(track,0,t,t,{});
            else q=rendering::m2_track::sampleQuat(track,0,t,t,{});
            sum += q.w + .375f*q.z;
        }
    }
    return sum;
}
int main() {
    std::vector<Track> tracks(8192);
    for (int i=0;i<8192;++i) {
        Track& track=tracks[i];
        track.interpolationType = i%4 != 0;
        track.sequences.resize(1);
        auto& seq=track.sequences.front();
        for(int j=0;j<8;++j) {
            seq.timestamps.push_back(j*100);
            seq.quatValues.push_back(glm::angleAxis(.03f*(i%5+j), glm::vec3(0,0,1)));
        }
    }
    std::vector<double> oldTimes,newTimes;
    for(int n=0;n<=12;++n) {
        float x=0,y=0;
        for(int r=0;r<2;++r) {
            bool before=(r+n)%2;
            auto start=Clock::now();
            if (before) x=sample<true>(tracks,n);
            else y=sample<false>(tracks,n);
            auto dt=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
            if(n) (before?oldTimes:newTimes).push_back(dt);
        }
        assert(std::abs(x-y)<.00001f*x);
    }
    auto median=[](auto v){std::sort(v.begin(),v.end()); return (v[5]+v[6])*.5;};
    auto a=median(oldTimes),b=median(newTimes);
    printf("PASS host CPU, synthetic 25%% step/75%% linear rotation tracks, 524288 samples, 12 interleaved runs. Median %.3f -> %.3f ms (%+.1f%%). No scene or GPU.\n",a,b,(b/a-1)*100);
}
'''
with zipfile.ZipFile(sys.argv[1]) as z, tempfile.TemporaryDirectory() as tmp:
    tmp=pathlib.Path(tmp)
    header=next(n for n in z.namelist() if n.endswith('/include/rendering/m2_track_sampler.hpp'))
    (tmp/'reference.hpp').write_text(z.read(header).decode().replace('::m2_track','::old_track'))
    (tmp/'measure.cpp').write_text(source)
    subprocess.run([os.getenv('CXX','clang++'),'-std=c++20','-O3','-I'+str(root/'include'),'-I'+str(root/'extern/glm'),str(tmp/'measure.cpp'),'-o',str(tmp/'measure')],check=True)
    subprocess.run([str(tmp/'measure')],check=True)
