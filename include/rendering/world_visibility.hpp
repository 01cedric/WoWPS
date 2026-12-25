#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>

namespace wowee::rendering {

// Only solid, actually submitted triangles contribute. Each occupied cell
// certifies coverage of the entire cell, including a guard band. A partial
// cell, missing mesh or near-plane crossing always leaves the object visible.
class WorldVisibility {
    static constexpr int width=64, height=36;
    float depth[height][width]{};
    static constexpr float epsilon=0.08f;
    static float edge(glm::vec2 a, glm::vec2 b, glm::vec2 p) {
        return (b.x-a.x)*(p.y-a.y)-(b.y-a.y)*(p.x-a.x);
    }
    static bool usable(glm::vec4 p) {
        return p.w>0.20f && p.w<128.f && p.z>0.f && p.z<p.w &&
            std::abs(p.x)<8.f*p.w && std::abs(p.y)<8.f*p.w;
    }
    static glm::vec2 screen(glm::vec4 p) {
        return (glm::vec2(p)/p.w+1.f)*glm::vec2(width*.5f,height*.5f);
    }
    bool covered(glm::vec4 c,glm::vec4 e) const {
        if (!cells || !(c.w-e.w>1.f && c.z>e.z) || !std::isfinite(c.w)) return false;
        const float inv=1.f/c.w;
        const glm::vec2 centre=glm::vec2(c)*inv;
        const glm::vec2 delta=(glm::vec2(e)+glm::abs(centre)*e.w)/(c.w-e.w);
        const auto lo=(centre-delta+1.f)*glm::vec2(width*.5f,height*.5f)-epsilon;
        const auto hi=(centre+delta+1.f)*glm::vec2(width*.5f,height*.5f)+epsilon;
        if (!(lo.x>=0.f && lo.y>=0.f && hi.x<width && hi.y<height)) return false;
        const float front=c.w-e.w-.15f;
        for(int y=int(lo.y);y<=int(hi.y);++y)
            for(int x=int(lo.x);x<=int(hi.x);++x)
                if(!(depth[y][x]>0.f && depth[y][x]<front)) return false;
        return true;
    }
public:
    unsigned cells=0, tested=0, rejectedRanges=0, rejectedChunks=0, writes=0;
    glm::mat4 vp{1.f};
    const void* owner=nullptr;
    float projectionScale=0.f;
    void begin(const void* wmo,const glm::mat4& projectionView) {
        owner=wmo; vp=projectionView;
        for(auto& row:depth) std::fill_n(row,width,0.f);
        cells=tested=rejectedRanges=rejectedChunks=writes=0;
    }
    void end() {owner=nullptr;projectionScale=0.f;}
    bool full() const { return tested>=4096 || writes>=24576; }
    void triangle(glm::vec4 a,glm::vec4 b,glm::vec4 c) {
        ++tested;
        if(!usable(a)||!usable(b)||!usable(c))return;
        const glm::vec2 p=screen(a), q=screen(b), r=screen(c);
        const float area=edge(p,q,r);
        if(std::abs(area)<3.f)return;
        const auto lo=glm::min(glm::min(p,q),r),hi=glm::max(glm::max(p,q),r);
        const int left=std::max(0,int(std::ceil(lo.x))),right=std::min(width,int(std::floor(hi.x)));
        const int top=std::max(0,int(std::ceil(lo.y))),bottom=std::min(height,int(std::floor(hi.y)));
        if(left>=right || top>=bottom)return;
        const float z=std::max({a.w,b.w,c.w});
        const float sign=area>0.f?1.f:-1.f;
        const auto line=[sign](glm::vec2 u,glm::vec2 v) {
            const glm::vec2 n=sign*glm::vec2(u.y-v.y,v.x-u.x);
            return glm::vec3(n,-glm::dot(n,u)-(.5f+epsilon)*(std::abs(n.x)+std::abs(n.y)));
        };
        const auto ab=line(p,q),bc=line(q,r),ca=line(r,p);
        for(int y=top;y<bottom;++y) {
            writes+=unsigned(right-left);
            for(int x=left;x<right;++x) {
                const glm::vec3 at(x+.5f,y+.5f,1.f);
                if (glm::dot(ab,at)<=0.f || glm::dot(bc,at)<=0.f || glm::dot(ca,at)<=0.f) continue;
                auto& old=depth[y][x];
                if (!old) ++cells;
                if (!old || old>z) old=z;
            }
        }
    }
    bool hidden(const glm::mat4& m, glm::vec3 low, glm::vec3 high) const {
        if(!owner || !cells || !glm::all(glm::lessThanEqual(low,high)))return false;
        const auto h=(high-low)*.5f;
        return covered(m*glm::vec4((low+high)*.5f,1.f),
            glm::abs(m[0])*h.x+glm::abs(m[1])*h.y+glm::abs(m[2])*h.z);
    }
    bool hiddenSphere(glm::vec3 center,float radius) const {
        return radius>0.f && hidden(vp,center-radius,center+radius);
    }
};

// The PS4 primary command stream builds the mask before the read-only
// classification jobs and retires it before another camera can use it.
inline WorldVisibility worldVisibility;

inline uint16_t worldDetailLevel(float distance2,float radius,float verticalScale,uint32_t mask) {
    unsigned wanted=distance2>22500.f?3:distance2>6400.f?2:distance2>1600.f?1:0;
    if (distance2>900.f && radius>0.f && verticalScale>0.f) {
        const float h=radius*verticalScale;
        // Projected diameter as a fraction of screen height. Keep near props
        // intact and prefer the closest available finer mesh on sparse models.
        if (h*h<distance2*.000144f) wanted=3;
        else if(h*h<distance2*.000625f) wanted=std::max(wanted,2u);
    }
    while(wanted && !(mask&(1u<<wanted))) --wanted;
    if (!(mask&(1u<<wanted))) for (unsigned i=1;i<8;++i) if(mask&(1u<<i)) return i;
    return static_cast<uint16_t>(wanted);
}
}
