#include "rendering/character_pose_cache.hpp"
#include <cassert>
#include <chrono>
#include <cstdio>

using namespace wowee;
using namespace wowee::rendering;
using Matrices = std::vector<glm::mat4>;
static auto ignore = [](size_t, const glm::mat4&){};

static void reference(const pipeline::M2Model& m, const BoneHierarchy& h, int clip,
                      float t, float g, float yaw, Matrices& result) {
    result.resize(m.bones.size());
    for (auto i : h.order) {
        const auto& b = m.bones[i];
        auto local = sampleBoneLocal(b,t,g,clip,m.globalSequenceDurations);
        if (b.keyBoneId == 4 && yaw != 0)
            local = (glm::translate(glm::mat4(1),b.pivot) *
                glm::rotate(glm::mat4(1),yaw,glm::vec3(0,0,1)) *
                glm::translate(glm::mat4(1),-b.pivot)) * local;
        int parent = h.parents[i];
        result[i] = parent < 0 ? local : multiplyBoneMatrices(result[parent], local);
    }
}

static pipeline::M2Model makeModel(int moving) {
    pipeline::M2Model m{};
    m.globalSequenceDurations = {167};
    m.bones.resize(120);
    for (int i=0;i<120;++i) {
        auto& b=m.bones[i];
        b.parentBone=i==119 ? -1 : (i+120)/2;
        b.keyBoneId=i==112?4:-1;
        b.pivot=glm::vec3(i*.02f,1,-2);
        auto& tr=b.translation;
        tr.sequences.resize(2);
        tr.interpolationType=i%3?1:0;
        tr.globalSequence=(i%7==0 && i%10<moving)?0:4;
        if (i%10<moving || i%2==0) {
            auto& k=tr.sequences[0];
            for(int j=0;j<(i%10<moving?8:1);++j) {
                k.timestamps.push_back(j*22);
                k.vec3Values.emplace_back(.2f*j,0.f,.03f*i);
            }
        }
        auto& r=b.rotation;
        r.sequences.resize(2);
        r.interpolationType=1;
        if (i%10<moving || i%2==0) {
            auto& k=r.sequences[0];
            k.timestamps={0,120};
            k.quatValues.emplace_back(1.f,.01f,0.f,.05f);
            if (i%10<moving) k.quatValues.emplace_back(1.f,.03f,.02f,.015f);
        }
        if(i==17) {
            b.scale.sequences.resize(2);
            b.scale.sequences[1].timestamps={0};
            b.scale.sequences[1].vec3Values.emplace_back(1.1f,.95f,.8f);
        }
    }
    return m;
}
static void verify(){
    CharacterPoseCache cache;
    Matrices cached, expected;
    auto a=makeModel(3), b=makeModel(0), c=makeModel(10);
    for(auto m : {&a,&b,&c,&a}) {
        auto h=buildBoneHierarchy(m->bones);
        for(int clip : {0,1,-1,77,0}) {
            for(int f=0;f<84;++f) {
                float t=f*3.3f,g=f*12.6f-67.f,yaw=(f/15)%2?.3f:0.f;
                if(f==58)cached.clear();
                reference(*m,h,clip,t,g,yaw,expected);
                bool dirty=cache.evaluate(*m,h,clip,t,g,yaw,cached,ignore);
                assert(expected==cached);
                if (m==&b) assert(dirty==(f==0 || f%15==0 || f==58));
                else assert(dirty);
            }
        }
    }
    puts("PASS 1680 pose comparisons x 120 matrices, including clip/asset switches, global tracks, static uploads and yaw");
}
int main(int argc,char**) {
    verify();
    if(argc==1)return 0;
    for(int moving : {0,3,10}) {
        auto m=makeModel(moving);
        auto h=buildBoneHierarchy(m.bones);
        CharacterPoseCache cache;
        Matrices out;
        std::vector<double> ref, fast;
        constexpr int loops=6000;
        auto run=[&](bool cached){
            auto start=std::chrono::steady_clock::now();
            double sum=0;
            for(int f=0;f<loops;++f) {
                const float t=f%148, g=f*2;
                if(cached)cache.evaluate(m,h,0,t,g,0,out,ignore);
                else reference(m,h,0,t,g,0,out);
                sum+=out[f%120][3][0];
            }
            const auto ns=std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-start).count();
            (cached?fast:ref).push_back(ns/loops);
            return sum;
        };
        for(int r=0;r<11;++r) {
            double a=run(r%2),b=run(!(r%2));
            assert(a==b);
        }
        std::sort(ref.begin(),ref.end());std::sort(fast.begin(),fast.end());
        printf("moving=%d%% reference=%.1f ns/pose cached=%.1f ns/pose delta=%+.2f%%\n",
               moving*10,ref[5],fast[5],(fast[5]/ref[5]-1)*100);
    }
}
