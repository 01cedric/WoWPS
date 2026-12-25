#pragma once
#include "rendering/bone_hierarchy.hpp"
#include "rendering/m2_track_sampler.hpp"
#include "rendering/simd_matrix.hpp"
#include <glm/gtc/matrix_transform.hpp>

namespace wowee::rendering {
inline glm::mat4 sampleBoneLocal(const pipeline::M2Bone& bone, float animTime, float globalSeqTime,
                                 int sequenceIndex, const std::vector<uint32_t>& globalSeqDurations) {
    // Resolve global sequences: bones with globalSequence >= 0 use sequence 0
    // with time wrapped at the global sequence duration, independent of the
    // character's current animation.
    glm::vec3 translation = m2_track::sampleVec3(
        bone.translation, sequenceIndex, animTime, globalSeqTime,
        globalSeqDurations, glm::vec3(0.0f));
    glm::quat rotation = m2_track::sampleQuat(
        bone.rotation, sequenceIndex, animTime, globalSeqTime,
        globalSeqDurations);
    glm::vec3 scale = m2_track::sampleVec3(
        bone.scale, sequenceIndex, animTime, globalSeqTime,
        globalSeqDurations, glm::vec3(1.0f));

    // M2 bone transform: T(pivot) * T(trans) * R(rot) * S(scale) * T(-pivot).
    // Build directly instead of chaining glm::translate/rotate/scale (each of
    // those is a full mat4 multiply). The composed matrix has:
    //   linear part      = R * diag(scale)     (3 column scales of R)
    //   translation part = pivot + trans - RS * pivot
    glm::mat3 R = glm::mat3_cast(rotation);
    glm::vec3 c0 = R[0] * scale.x;
    glm::vec3 c1 = R[1] * scale.y;
    glm::vec3 c2 = R[2] * scale.z;
    glm::vec3 t  = (bone.pivot + translation)
                   - (c0 * bone.pivot.x + c1 * bone.pivot.y + c2 * bone.pivot.z);
    glm::mat4 transform;
    transform[0] = glm::vec4(c0, 0.0f);
    transform[1] = glm::vec4(c1, 0.0f);
    transform[2] = glm::vec4(c2, 0.0f);
    transform[3] = glm::vec4(t,  1.0f);
    return transform;
}

// Each character keeps only the active clip. Parsed M2 assets are immutable.
// Cache local transforms, never the world space result of a moving parent.
class CharacterPoseCache {
    static constexpr int32_t Sample = -1, Inherit = -2, Frozen = -3;
    static constexpr int32_t SpineLow = 4;
    const pipeline::M2Model* asset_ = nullptr;
    int clip_ = -1;
    float yaw_ = 0;
    bool animated_ = false, spine_ = false;
    bool allMoving_ = false;
    std::vector<int32_t> slots_;
    std::vector<glm::mat4> constants_;

    // Exactly the same global-sequence fallback and truncated-key policy as
    // m2_track. A discrete track with multiple keys can still move.
    size_t keyCount(const pipeline::M2AnimationTrack& t, bool quaternion) const {
        const int index = t.globalSequence >= 0 &&
            static_cast<size_t>(t.globalSequence) < asset_->globalSequenceDurations.size() ? 0 : clip_;
        if (index < 0 || static_cast<size_t>(index) >= t.sequences.size()) return 0;
        const auto& k = t.sequences[static_cast<size_t>(index)];
        return std::min(k.timestamps.size(), quaternion ? k.quatValues.size() : k.vec3Values.size());
    }
    static glm::mat4 withYaw(const pipeline::M2Bone& bone, float yaw, const glm::mat4& local) {
        const glm::mat4 extra = glm::translate(glm::mat4(1.0f), bone.pivot)
            * glm::rotate(glm::mat4(1.0f), yaw, glm::vec3(0,0,1))
            * glm::translate(glm::mat4(1.0f), -bone.pivot);
        return extra * local;
    }
public:
    template<class Inspect>
    bool evaluate(const pipeline::M2Model& model, const BoneHierarchy& hierarchy, int clip,
                  float time, float globalTime, float yaw, std::vector<glm::mat4>& out, Inspect inspect) {
        const auto count = model.bones.size();
        const bool rebuild = asset_ != &model || clip_ != clip ||
                             slots_.size() != count || out.size() != count;
        if (rebuild) {
            asset_ = &model;
            clip_ = clip;
            out.resize(count);
            slots_.resize(count);
            constants_.clear();
            animated_ = spine_ = false;
            allMoving_ = true;
        } else if (allMoving_) {
            // Fully keyed clips have no reusable parts. Do not touch the slot table.
            for (size_t i : hierarchy.order) {
                const auto& b = model.bones[i];
                glm::mat4 local = sampleBoneLocal(b,time,globalTime,clip,model.globalSequenceDurations);
                if (b.keyBoneId == SpineLow && yaw != 0.0f) local = withYaw(b,yaw,local);
                const int32_t parent = hierarchy.parents[i];
                out[i] = parent < 0 ? local : multiplyBoneMatrices(out[parent],local);
                inspect(i,local);
            }
            return true;
        } else if (!animated_ && (!spine_ || yaw == yaw_)) {
            return false; // Both frame slots retain their own upload validity.
        }
        yaw_ = yaw;
        for (size_t i : hierarchy.order) {
            int32_t& slot = slots_[i];
            if (!rebuild && slot == Frozen) continue;
            const auto& bone = model.bones[i];
            const int32_t parent = hierarchy.parents[i];
            const bool spine = bone.keyBoneId == SpineLow;
            const auto& durations = model.globalSequenceDurations;
            // A spine override may change independently of the animation clock.
            bool freeze = false;
            if (rebuild) {
                const size_t keys = std::max({keyCount(bone.translation, false),
                    keyCount(bone.rotation, true), keyCount(bone.scale, false)});
                animated_ |= keys > 1;
                allMoving_ &= keys > 1;
                spine_ |= spine;
                freeze = keys <= 1 && !spine && (parent < 0 || slots_[parent] == Frozen);
                if (keys == 0) slot = Inherit;
                else if (keys > 1 || freeze) slot = Sample;
                else {
                    slot = static_cast<int32_t>(constants_.size());
                    constants_.push_back(sampleBoneLocal(bone, time, globalTime, clip, durations));
                }
            }
            const bool twist = spine && yaw != 0.0f;
            if (slot == Inherit && !twist) {
                out[i] = parent < 0 ? glm::mat4(1.0f) : out[parent];
                inspect(i, glm::mat4(1.0f));
            } else {
                glm::mat4 local = slot >= 0 ? constants_[slot] : slot == Inherit ? glm::mat4(1.0f)
                    : sampleBoneLocal(bone, time, globalTime, clip, durations);
                if (twist) {
                    local = withYaw(bone, yaw, local);
                }
                out[i] = parent < 0 ? local : multiplyBoneMatrices(out[parent], local);
                inspect(i, local);
            }
            if (freeze) slot = Frozen;
        }
        return true;
    }
};
} // namespace wowee::rendering
