#include "rendering/terrain_layer_plan.hpp"
#include <cassert>
#include <cstdio>
#include <cmath>
using namespace wowee::rendering;
int main() {
    int checks=0;
    for(int n=0;n<=3;++n) for(int index=0;index<(1<<(n*2));++index) {
        TerrainLayerPlan plan;
        using Mask=TerrainLayerPlan::Cache::Mask;
        std::array<Mask,3> masks{};
        for(int i=0;i<n;++i) {
            int type=(index>>(2*i))&3;
            if (type==1 || type==2) masks[i].fill(255);
            if (type==3) for(int j=0;j<4096;++j) masks[i][j]=(j*17+i*41)%256;
            if (type==2) plan.append(i+1,{});
            else plan.append(i+1,masks[i]);
        }
        std::array<uint8_t,16384> packed{};
        if(plan.overlays>=2)plan.interleave(packed);
        for(int j=0;j<4096;++j) {
            auto mix=[](float a,float b,int v){return (a*(255-v)+b*v)/255.f;};
            float oldColor=0, newColor=plan.sources[0];
            for(int i=0;i<n;++i) oldColor=mix(oldColor,i+1,masks[i][j]);
            for(unsigned i=0;i<plan.overlays;++i) {
                int a=plan.masks[i][j];
                if(plan.overlays>=2)assert(a==packed[4*j+i]);
                newColor=mix(newColor,plan.sources[i+1],a);
            }
            assert(std::abs(oldColor-newColor)<1e-6);
            ++checks;
        }
    }
    TerrainLayerPlan truncated;
    std::array<uint8_t,2> shortMask{};
    truncated.append(1,shortMask);
    assert(truncated.overlays==1 && truncated.masks[0][1]==0 && truncated.masks[0][2]==255);
    printf("PASS 85 material stacks, %d texels, truncated alpha, RGB and R8 paths\n",checks);
}
