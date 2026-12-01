#pragma once

#include "character_package.hpp"

namespace vcr {

inline constexpr std::array<std::string_view, 3> character_hair_bones{"hair_left", "hair_right", "hair_back"};
inline constexpr float character_hair_max_travel = 0.024F;

[[nodiscard]] inline bool uses_character_hair_motion(const CharacterWardrobeSpec& wardrobe) noexcept {
    return wardrobe.groom.physics && wardrobe.hair_style != HairStyle::hood && wardrobe.hair_style != HairStyle::bald;
}

struct CharacterHairMotion {
    struct Spring {
        glm::vec3 previous_target{}, offset{}, velocity{};
    };
    std::array<Spring, character_hair_bones.size()> springs{};
    bool initialized = false;

    void update(const CookedSkeletonAsset& skeleton, SkeletonPose& pose, float dt) noexcept;
};

void bake_character_hair_motion(const CookedSkeletonAsset& skeleton, AnimationClip& clip);

} // namespace vcr
