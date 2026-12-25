#pragma once
#include <algorithm>
#include <glm/glm.hpp>

namespace wowee::rendering {
struct SunVisibility {
    glm::vec3 eye{}, direction{};
    float gain=1.f, age=1.f;
    bool blocked=false, valid=false;
    template<class Probe>
    void update(glm::vec3 origin,glm::vec3 light,float dt,Probe probe) {
        dt=std::clamp(dt,0.f,.1f);
        age+=dt;
        const glm::vec3 move=origin-eye;
        if(!valid || age>=.075f || glm::dot(move,move)>.0625f || glm::dot(direction,light)<.99999f) {
            blocked=probe();
            if(!valid || glm::dot(move,move)>100.f) gain=blocked?0.f:1.f;
            eye=origin;direction=light;age=0.f;valid=true;
        }
        // Extinguish immediately behind rock. Ease back in across short gaps.
        gain=blocked?0.f:std::min(1.f,gain+dt*4.5f);
    }
};
inline SunVisibility worldSun;
}
