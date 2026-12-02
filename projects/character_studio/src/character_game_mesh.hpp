#pragma once

#include "character_package.hpp"

namespace vcr {
// Bake after painting, projection and groom contact have used the authoring mesh.
void prepare_character_game_mesh(CharacterMeshBuildResult& mesh, std::vector<BakedPbrTextureSet>& textures,
                                 CharacterDetailTier tier);
glm::vec2 hair_card_paint_uv(glm::vec2 atlas_uv) noexcept;
} // namespace vcr
