#pragma once
#include "game/local_gameplay.hpp"
#include <algorithm>
#include <cmath>

namespace wowee::game {
namespace botnav {
inline bool relevant(const LocalDangerZone& a,const LocalRealmPlayer& p) {
    return p.mapId==a.mapId && p.instanceId==a.instanceId && std::abs(p.z-a.z)<=4.f && a.radius>0;
}
inline float sq(float x,float y) {return x*x+y*y;}
inline bool safe(const std::vector<LocalDangerZone>& zones,const LocalRealmPlayer& p,float x,float y,float margin) {
    for (const auto& a:zones) if (relevant(a,p) && sq(x-a.x,y-a.y)<(a.radius+margin)*(a.radius+margin)) return false;
    return true;
}
// A step out of an overlap may cross a circle we already occupy, never a fresh one.
inline bool clearPath(const std::vector<LocalDangerZone>& zones,const LocalRealmPlayer& p,
                      float x,float y,float tx,float ty) {
    const float dx=tx-x,dy=ty-y,d2=sq(dx,dy);
    if (d2<.00001f) return true;
    for (const auto& a:zones) {
        if (!relevant(a,p)) continue;
        const float r=a.radius+.55f,rx=a.x-x,ry=a.y-y;
        if (sq(rx,ry)<r*r) continue;
        const float t=std::clamp((rx*dx+ry*dy)/d2,0.f,1.f);
        if (sq(rx-t*dx,ry-t*dy)<r*r) return false;
    }
    return true;
}
// The positive root of each ray / circle intersection gives the distance to
// leave every overlapping effect. Keep the chosen exit until the ground changes.
template<class Passable>
bool exitPoint(const std::vector<LocalDangerZone>& zones,const LocalRealmPlayer& p,
               float angle,float& x,float& y,Passable passable) {
    struct Candidate {float length,x,y;};
    Candidate choices[16];
    unsigned count=0;
    for (int i=0;i<16;++i) {
        const float a=angle+float(i)*.3926990817f,dx=std::cos(a),dy=std::sin(a);
        float length=0;
        for (const auto& zone:zones) {
            if (!relevant(zone,p)) continue;
            const float u=zone.x-p.x,v=zone.y-p.y,b=dx*u+dy*v,r=zone.radius+1.25f;
            const float c=r*r-sq(u,v);
            if (c>=0) length=std::max(length,b+std::sqrt(std::max(0.f,b*b+c)));
        }
        if (length<=0) continue;
        const float tx=p.x+length*dx,ty=p.y+length*dy;
        if (safe(zones,p,tx,ty,1.f) && clearPath(zones,p,p.x,p.y,tx,ty))
            choices[count++]={length,tx,ty};
    }
    std::sort(choices,choices+count,[](const Candidate& a,const Candidate& b){return a.length<b.length;});
    for (unsigned i=0;i<count;++i) {
        const auto& c=choices[i];
        if (passable(c.x,c.y)) {x=c.x;y=c.y;return true;}
    }
    return false;
}
} // namespace botnav
} // namespace wowee::game
