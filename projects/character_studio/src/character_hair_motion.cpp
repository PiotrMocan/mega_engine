#include "character_hair_motion.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>

namespace vcr {

void CharacterHairMotion::update(const CookedSkeletonAsset& skeleton, SkeletonPose& pose, float dt) noexcept {
    if (skeleton.bones.size() != pose.bone_count || pose.bone_count < springs.size() ||
        skeleton.bones.back().name != character_hair_bones.back()) return;
    const auto first = pose.bone_count - springs.size();
    const auto& head = pose.model_space[6];
    const auto rotation_inverse = glm::inverse(glm::mat3(head));
    for (std::size_t i = 0; i < springs.size(); ++i) {
        const auto j = first + i;
        const auto& bone = skeleton.bones[j];
        const glm::vec3 target = head * glm::vec4(bone.local_bind_translation, 1.F);
        auto& spring = springs[i];
        if (!initialized) {
            spring.offset = glm::mat3(head) * (pose.local[j].translation - bone.local_bind_translation);
            spring.velocity = {};
        } else if (dt > 0.F) {
            const glm::vec3 anchor_velocity = (target - spring.previous_target) / dt;
            // Exact critically damped step with the anchor moving linearly over this frame.
            const float frequency = i == 2 ? 15.F : 20.F;
            const float decay = std::exp(-frequency * dt);
            const glm::vec3 relative_velocity = spring.velocity - anchor_velocity;
            const glm::vec3 coefficient = relative_velocity + frequency * spring.offset;
            spring.offset = (spring.offset + coefficient * dt) * decay;
            spring.velocity = anchor_velocity + (relative_velocity - frequency * coefficient * dt) * decay;
        }
        spring.previous_target = target;
        glm::vec3 local = rotation_inverse * spring.offset;
        const float length = glm::length(local);
        if (length > character_hair_max_travel) {
            local *= character_hair_max_travel / length;
            spring.offset = glm::mat3(head) * local;
        }
        pose.local[j].translation = bone.local_bind_translation + local;
        pose.model_space[j] = glm::translate(head, pose.local[j].translation);
        pose.skin_matrices[j] = pose.model_space[j] * bone.inverse_bind_matrix;
    }
    initialized = true;
}

void bake_character_hair_motion(const CookedSkeletonAsset& skeleton, AnimationClip& clip) {
    if (skeleton.bones.size() < character_hair_bones.size() ||
        skeleton.bones.back().name != character_hair_bones.back() || clip.duration_seconds <= 0.F) return;
    const auto first = skeleton.bones.size() - character_hair_bones.size();
    std::array<BoneAnimationTrack, character_hair_bones.size()> tracks{};
    const auto intervals = std::max(2, static_cast<int>(std::ceil(clip.duration_seconds * 60.F)));
    const float dt = clip.duration_seconds / static_cast<float>(intervals);
    for (std::size_t i = 0; i < tracks.size(); ++i) {
        tracks[i].bone_index = static_cast<int>(first + i);
        tracks[i].bone_name = character_hair_bones[i];
        tracks[i].translations.reserve(static_cast<std::size_t>(intervals) + 1);
    }
    CharacterHairMotion motion{};
    SkeletonPose pose{};
    // Warm looping clips through a period so the spring also moves through the wrap.
    for (int tick = clip.looping ? -intervals : 0; tick <= intervals; ++tick) {
        const float time = tick == intervals ? clip.duration_seconds :
            static_cast<float>(tick < 0 ? intervals + tick : tick) * dt;
        sample_animation_clip(skeleton, clip, time, clip.looping, pose);
        recompute_skeleton_pose_matrices(skeleton, pose);
        motion.update(skeleton, pose, dt);
        if (tick < 0) continue;
        for (std::size_t i = 0; i < tracks.size(); ++i) {
            const auto local = clip.looping && tick == intervals ? tracks[i].translations.front().value :
                pose.local[first + i].translation;
            tracks[i].translations.push_back({time, local});
        }
    }
    for (auto& track : tracks) clip.tracks.push_back(std::move(track));
}
} // namespace vcr
