// M2 bones with the spherical billboard flag (0x8) turn their +X axis to the
// camera in model space; other bones keep their authored rotation.
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/quaternion.hpp>
#include "rendering/simd_matrix.hpp"
#define ZoneScopedN(x)
using wowee::rendering::multiplyBoneMatrices;
constexpr uint32_t kMaxBonesPerInstance = 512;
struct Track {};
struct Bone { uint32_t flags = 0; int16_t parentBone = -1; glm::vec3 pivot{0.0f}; Track translation, rotation, scale; };
struct M2ModelGPU { std::vector<Bone> bones; std::vector<uint32_t> globalSequenceDurations; };
struct M2Instance { std::vector<glm::mat4> boneMatrices; glm::mat4 invModelMatrix{1.0f}; int currentSequenceIndex = 0;
                    float animTime = 0.0f; float globalSequenceTime = 0.0f; bool bonesDirty[2]{}; };
namespace m2_track {
static glm::quat g_rot{1, 0, 0, 0};
inline glm::vec3 sampleVec3(const Track&, int, float, float, const std::vector<uint32_t>&, glm::vec3 d) { return d; }
inline glm::quat sampleQuat(const Track&, int, float, float, const std::vector<uint32_t>&) { return g_rot; }
}
#include "m2_billboard_source.inc"

static glm::vec3 axisX(const glm::mat4& m) { return glm::normalize(glm::vec3(m[0])); }

int main() {
    M2ModelGPU model;
    model.bones.resize(3);
    model.bones[0].pivot = {0, 0, 2};
    model.bones[1].flags = kM2BoneSphericalBillboard; model.bones[1].pivot = {0, 0, 2};
    model.bones[2].flags = kM2BoneSphericalBillboard; model.bones[2].pivot = {1, 0, 0}; model.bones[2].parentBone = 0;
    m2_track::g_rot = glm::angleAxis(glm::radians(90.0f), glm::vec3(0, 0, 1));
    M2Instance inst;
    const glm::vec3 cams[] = {{10, 0, 2}, {0, 10, 2}, {-7, -7, 2}, {3, 4, 20}};
    for (const auto& cam : cams) {
        computeBoneMatrices(model, inst, &cam);
        assert(inst.boneMatrices.size() == 3 && inst.bonesDirty[0] && inst.bonesDirty[1]);
        // The flagged bone's +X points from its pivot to the camera.
        const glm::vec3 want = glm::normalize(cam - model.bones[1].pivot);
        assert(glm::dot(axisX(inst.boneMatrices[1]), want) > 0.9999f);
        // Its pivot stays where it is.
        const glm::vec3 p = glm::vec3(inst.boneMatrices[1] * glm::vec4(model.bones[1].pivot, 1.0f));
        assert(glm::length(p - model.bones[1].pivot) < 1e-4f);
        // The unflagged bone keeps its authored 90-degree turn whatever the camera does.
        assert(glm::dot(axisX(inst.boneMatrices[0]), glm::vec3(0, 1, 0)) > 0.9999f);
    }
    // Straight overhead the up vector switches instead of collapsing.
    const glm::vec3 overhead{0, 0, 50};
    computeBoneMatrices(model, inst, &overhead);
    for (int c = 0; c < 4; ++c) for (int r = 0; r < 4; ++r) assert(std::isfinite(inst.boneMatrices[1][c][r]));
    assert(glm::dot(axisX(inst.boneMatrices[1]), glm::vec3(0, 0, 1)) > 0.9999f);
    // The instance's own transform is honoured: camera given in world space.
    inst.invModelMatrix = glm::inverse(glm::translate(glm::mat4(1.0f), glm::vec3(100, 0, 0)));
    const glm::vec3 worldCam{100, 10, 2};
    computeBoneMatrices(model, inst, &worldCam);
    assert(glm::dot(axisX(inst.boneMatrices[1]), glm::vec3(0, 1, 0)) > 0.9999f);
    // Without a camera (shadow pass) the authored rotation is used.
    computeBoneMatrices(model, inst, nullptr);
    assert(glm::dot(axisX(inst.boneMatrices[1]), glm::vec3(0, 1, 0)) > 0.9999f);
    std::printf("PASS M2 billboards: flag 0x8 bones face the camera in model space from 5 directions incl. overhead, pivot fixed, instance transform honoured, unflagged bones keep their rotation\n");
    return 0;
}
