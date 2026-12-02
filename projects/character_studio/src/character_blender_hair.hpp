#pragma once
#include "character_strand_groom.hpp"

namespace vcr {
[[nodiscard]] CharacterFittedHair
fit_blender_hair(const std::filesystem::path &library,
                 const CharacterGroomInputs &in);
[[nodiscard]] BakedPbrTextureSet
bake_blender_hair_texture(const CharacterFittedHair &fitted,
                          const BakedPbrTextureSet &pigment, unsigned size);
} // namespace vcr
