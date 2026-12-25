// HiZ occlusion: the pyramid keeps the farthest depth of each 2x2 block, and
// the cull test hides an instance only when the whole reprojected sphere is
// behind that depth; frustum and distance rejects run first.
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
using namespace glm;
using uint = unsigned;

// ---- the pyramid ------------------------------------------------------------
struct Level { int w, h; std::vector<float> d; float at(int x, int y) const { x = std::clamp(x, 0, w - 1); y = std::clamp(y, 0, h - 1); return d[y * w + x]; } };
static std::vector<Level> g_levels;        // [0] = scene depth, [1..] = pyramid mips
static Level* g_dst = nullptr;
struct Sampler { int base; };
static Sampler srcDepth{0};
static uvec3 gl_GlobalInvocationID;
static ivec2 dstSize; static int mipLevel;
static vec4 texelFetch(Sampler, ivec2 p, int lod) { return vec4(g_levels[lod + (mipLevel == 0 ? 0 : 1)].at(p.x, p.y)); }
static void imageStore(int, ivec2 p, vec4 v) { g_dst->d[p.y * g_dst->w + p.x] = v.r; }
static const int dstMip = 0;
#include "hiz_build_body.inc"

// ---- the cull ---------------------------------------------------------------
struct CullInstance { vec4 sphere; float effectiveMaxDistSq; uint flags; float _pad0, _pad1; };
static vec4 frustumPlanes[6]; static vec4 cameraPos; static uint instanceCount, hizEnabled, hizMipLevels;
static vec4 hizParams; static mat4 viewProj, prevViewProj;
static std::vector<CullInstance> cullInstances; static std::vector<uint> visibility;
struct HizSampler {} hizPyramid;
static vec4 textureLod(HizSampler, vec2 uv, float lod) {
    const Level& l = g_levels[1 + int(lod)];
    return vec4(l.at(int(uv.x * l.w), int(uv.y * l.h)));
}
// GLSL float literals are double in C++; the mixed-type built-ins the shader uses.
static float clamp(float x, double lo, float hi) { return std::min(std::max(x, float(lo)), hi); }
static float max(float a, double b) { return std::max(a, float(b)); }
using glm::max;
static vec2 operator*(vec2 v, double s) { return v * float(s); }
static vec2 operator+(vec2 v, double s) { return v + float(s); }
static vec2 operator-(vec2 v, float s) { return v - vec2(s); }
#include "m2_cull_body.inc"

static void buildPyramid(int w, int h, float background, int bx0, int by0, int bx1, int by1, float occluder) {
    g_levels.clear();
    Level scene{w, h, std::vector<float>(w * h, background)};
    for (int y = by0; y < by1; ++y) for (int x = bx0; x < bx1; ++x) scene.d[y * w + x] = occluder;
    g_levels.push_back(scene);
    int lw = w / 2, lh = h / 2;
    for (int mip = 0; lw >= 1 && lh >= 1; ++mip, lw /= 2, lh /= 2) {
        g_levels.push_back(Level{lw, lh, std::vector<float>(lw * lh, 0.0f)});
        g_dst = &g_levels.back();
        dstSize = ivec2(lw, lh); mipLevel = mip;
        for (int y = 0; y < lh; ++y) for (int x = 0; x < lw; ++x) { gl_GlobalInvocationID = uvec3(x, y, 0); hiz_build_main(); }
    }
}

static void planesFrom(const mat4& m) {
    const mat4 t = transpose(m);
    frustumPlanes[0] = t[3] + t[0]; frustumPlanes[1] = t[3] - t[0]; frustumPlanes[2] = t[3] + t[1];
    frustumPlanes[3] = t[3] - t[1]; frustumPlanes[4] = t[3] + t[2]; frustumPlanes[5] = t[3] - t[2];
    for (auto& p : frustumPlanes) p /= length(vec3(p));
}

static uint cull(vec3 c, float r, uint flags = 9u, float maxDistSq = 1e9f) {
    cullInstances = {CullInstance{vec4(c, r), maxDistSq, flags, 0, 0}};
    visibility.assign(1, 7u); instanceCount = 1;
    gl_GlobalInvocationID = uvec3(0); m2_cull_main();
    return visibility[0];
}

int main() {
    // Pyramid: max of each 2x2, all the way down.
    buildPyramid(256, 256, 1.0f, 64, 64, 192, 192, 0.3f);
    assert(g_levels[1].w == 128 && g_levels[1].at(40, 40) == 0.3f && g_levels[1].at(10, 10) == 1.0f);
    assert(g_levels[1].at(31, 64) == 1.0f && g_levels[1].at(32, 64) == 0.3f);
    assert(g_levels.back().w == 1 && g_levels.back().at(0, 0) == 1.0f);   // one far texel anywhere keeps the top far

    // Camera at the origin looking down +Y (a 0..1 depth projection), a wall filling the middle of the screen.
    const mat4 proj = perspectiveRH_ZO(radians(60.0f), 1.0f, 0.5f, 1000.0f);
    const mat4 view = lookAtRH(vec3(0), vec3(0, 1, 0), vec3(0, 0, 1));
    viewProj = prevViewProj = proj * view; planesFrom(viewProj);
    cameraPos = vec4(0, 0, 0, 1e9f); hizEnabled = 1; hizMipLevels = uint(g_levels.size() - 1);
    hizParams = vec4(128, 128, 0.5f, 0);
    // A wall 5 yd ahead filling the middle of the screen.
    auto wallAt = [&](float yd) { const vec4 c = viewProj * vec4(0, yd, 0, 1); buildPyramid(256, 256, 1.0f, 48, 48, 208, 208, c.z / c.w); };
    wallAt(5.0f);
    assert(cull(vec3(0, 60, 0), 2.0f) == 0u);               // fully behind the wall: hidden
    assert(cull(vec3(0, 3, 0), 1.0f) == 1u);                // in front of the wall: drawn
    assert(cull(vec3(0, 5.5f, 0), 2.0f) == 1u);             // straddling the wall: conservatively drawn
    assert(cull(vec3(0, 60, 0), 2.0f, 1u) == 1u);           // not visible last frame: no HiZ, drawn for a fresh test
    hizEnabled = 0; assert(cull(vec3(0, 60, 0), 2.0f) == 1u); hizEnabled = 1;
    // Never culls what is visible: anything in front of the wall at any distance is drawn.
    for (float d = 1.5f; d < 4.5f; d += 0.25f) assert(cull(vec3(0, d, 0), 0.4f) == 1u);
    // How far away an occluder may stand and still hide a 2-yd sphere 60 yd out. The
    // nearest depth is a lower bound of z/w over the sphere, (c.z - R|Zr|) / (c.w + R|Wr|),
    // so an occluder hides it from anywhere short of the inflated sphere (60 - 3 yd) less
    // the bias; earlier the linear span R|Zr|/w limited this to about 6 yd.
    float reach = 0.0f;
    for (float yd = 1.0f; yd < 59.0f; yd += 0.5f) { wallAt(yd); if (cull(vec3(0, 60, 0), 2.0f) == 0u) reach = yd; }
    assert(reach >= 50.0f && reach < 57.0f);
    // Still conservative close to the sphere: a wall inside the inflated radius never hides it.
    for (float yd = 57.5f; yd < 63.0f; yd += 0.5f) { wallAt(yd); assert(cull(vec3(0, 60, 0), 2.0f) == 1u); }
    // Far field: a wall at 300 yd hides a 20-yd sphere (over 6 px) at 600 yd, not one straddling it.
    wallAt(300.0f); assert(cull(vec3(0, 600, 0), 20.0f) == 0u); assert(cull(vec3(0, 310, 0), 20.0f) == 1u);
    wallAt(5.0f);
    // A tiny far speck is never HiZ-culled (under 6 px), only by distance.
    assert(cull(vec3(0, 900, 0), 0.05f) == 1u);
    // Frustum and distance first; invalid, smoke and trap flags are never drawn here.
    assert(cull(vec3(0, -30, 0), 2.0f) == 0u);              // behind the camera
    assert(cull(vec3(200, 50, 0), 2.0f) == 0u);             // outside the side plane
    assert(cull(vec3(0, 10, 0), 2.0f, 9u, 50.0f) == 0u);    // past its own draw distance
    assert(cull(vec3(0, 10, 0), 2.0f, 8u) == 0u && cull(vec3(0, 10, 0), 2.0f, 11u) == 0u && cull(vec3(0, 10, 0), 2.0f, 13u) == 0u);
    std::printf("PASS HiZ occlusion: max-depth pyramid to 1x1; behind a near wall hidden, in front / straddling / not-previously-visible / HiZ off / sub-6px drawn, never culls a visible sphere; frustum, distance and flag rejects\nHiZ reach: an occluder hides a 2-yd sphere at 60 yd from up to %.1f yd\n", reach);
    return 0;
}
