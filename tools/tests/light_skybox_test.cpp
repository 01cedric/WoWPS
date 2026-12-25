// The LightSkybox model a place uses (LightingManager::update ->
// getActiveSkyboxPath): Light volume -> LightParams.lightSkyboxId -> LightSkybox
// path, with the current sky held while any in-range volume still names it.
#include <cassert>
#include <cstdio>
#include <string>
#include <glm/glm.hpp>
#define private public
#include "rendering/lighting_manager.hpp"
#undef private
using namespace wowee::rendering;

static LightParamsProfile profile(uint32_t id, uint32_t skybox) {
    LightParamsProfile p{};
    p.lightParamsId = id;
    p.lightSkyboxId = skybox;
    for (auto& b : p.colorBands) { b.numKeyframes = 1; b.times[0] = 0; b.colors[0] = {0.5f, 0.5f, 0.5f}; }
    for (auto& b : p.floatBands) { b.numKeyframes = 1; b.times[0] = 0; b.values[0] = 0.3f; }
    p.floatBands[0].values[0] = 12000.f;
    return p;
}

int main() {
    LightingManager m;
    m.initialized_ = true;
    m.lightParamsProfiles_[1] = profile(1, 10);
    m.lightParamsProfiles_[2] = profile(2, 20);
    m.lightParamsProfiles_[3] = profile(3, 0);           // a volume with no sky model
    m.lightSkyboxPaths_[10] = "Environments\\Stars\\TirisfalGladesSky.m2";
    m.lightSkyboxPaths_[20] = "Environments\\Stars\\NetherstormSky.m2";
    m.lightSkyboxFlags_[10] = 0; m.lightSkyboxFlags_[20] = 2;
    LightVolume a; a.lightId = 1; a.lightParamsId = 1; a.position = {0, 0, 0}; a.innerRadius = 100; a.outerRadius = 200;
    LightVolume b; b.lightId = 2; b.lightParamsId = 2; b.position = {300, 0, 0}; b.innerRadius = 100; b.outerRadius = 200;
    LightVolume c; c.lightId = 3; c.lightParamsId = 3; c.position = {0, 2000, 0}; c.innerRadius = 100; c.outerRadius = 200;
    m.lightVolumesByMap_[0] = {a, b, c};

    m.update({0, 0, 0}, 0, 85, 12.f);
    assert(m.getActiveSkyboxPath() == "Environments\\Stars\\TirisfalGladesSky.m2" && m.getActiveSkyboxFlags() == 0);
    // Between the two, both in range: the current sky is kept (no restart at the seam).
    m.update({150, 0, 0}, 0, 85, 12.f);
    assert(m.getActiveSkyboxPath() == "Environments\\Stars\\TirisfalGladesSky.m2");
    // Out of the first volume's falloff: the other zone's sky, with its flags.
    m.update({350, 0, 0}, 0, 85, 12.f);
    assert(m.getActiveSkyboxPath() == "Environments\\Stars\\NetherstormSky.m2" && m.getActiveSkyboxFlags() == 2);
    // And back across the seam the new sky is held in turn.
    m.update({150, 0, 0}, 0, 85, 12.f);
    assert(m.getActiveSkyboxPath() == "Environments\\Stars\\NetherstormSky.m2");
    // Indoors there is no sky model.
    m.setIndoors(true);
    m.update({350, 0, 0}, 0, 85, 12.f);
    assert(m.getActiveSkyboxPath().empty());
    m.setIndoors(false);
    // A place whose LightParams names no skybox draws none.
    m.update({0, 2000, 0}, 0, 85, 12.f);
    assert(m.getActiveSkyboxPath().empty());
    std::printf("PASS LightSkybox: volume -> LightParams -> LightSkybox path and flags, held across the seam both ways, none indoors or where LightParams names none\n");
    return 0;
}
