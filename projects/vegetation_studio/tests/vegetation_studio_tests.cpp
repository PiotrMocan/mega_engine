#include "asset_preparation.hpp"
#include "cooked_model_asset.hpp"
#include "cooked_texture_asset.hpp"
#include "gpu_grass.hpp"
#include "editor_scene_tools.hpp"
#include "model_lod.hpp"
#include "studio_brush_history.hpp"
#include "vegetation_generator.hpp"
#include "vegetation_surface_picker.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <string>
#include <vector>

namespace {

using namespace vcr;

struct ScopedTempDir final {
    std::filesystem::path path{};

    explicit ScopedTempDir(const char* prefix) {
        const std::filesystem::path base = std::filesystem::temp_directory_path();
        const auto ticks = static_cast<std::uint64_t>(
            std::chrono::steady_clock::now().time_since_epoch().count());
        path = base / (std::string(prefix) + "_" + std::to_string(ticks));
        std::filesystem::create_directories(path);
    }

    ~ScopedTempDir() noexcept {
        if (!path.empty()) {
            std::error_code ec;
            std::filesystem::remove_all(path, ec);
        }
    }

    ScopedTempDir(const ScopedTempDir&) = delete;
    ScopedTempDir& operator=(const ScopedTempDir&) = delete;
};

bool expect(const bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "[FAIL] " << message << '\n';
        return false;
    }
    return true;
}

bool vertices_equal(
    const std::vector<CookedModelVertex>& a,
    const std::vector<CookedModelVertex>& b) noexcept {
    if (a.size() != b.size()) {
        return false;
    }
    if (a.empty()) {
        return true;
    }
    return std::memcmp(
        a.data(), b.data(), a.size() * sizeof(CookedModelVertex)) == 0;
}

bool materials_equal(
    const std::vector<CookedModelMaterial>& a,
    const std::vector<CookedModelMaterial>& b) noexcept {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0U; i < a.size(); ++i) {
        if (a[i].name != b[i].name ||
            a[i].factors.base_color != b[i].factors.base_color ||
            a[i].factors.roughness != b[i].factors.roughness ||
            std::abs(a[i].factors.ior - b[i].factors.ior) > 1.0e-4F ||
            a[i].coverage != b[i].coverage) {
            return false;
        }
    }
    return true;
}

bool test_visible_brush_surface(bool authored_wind) {
    // An asymmetric atlas distinguishes repeat addressing, bilinear filtering and the render-time V flip.
    GeneratedVegetationAsset asset;
    asset.foliage_atlas = {2, 2, std::vector<std::uint8_t>(16, 0)};
    asset.foliage_atlas.pixels[3] = 255;
    auto& model = asset.lod_models.front();
    model.materials.resize(3);
    model.materials[0].coverage = 3U | (32768U << 16U);
    model.materials[1] = model.materials[0];
    model.materials[1].factors.base_color.a = 0.2F;
    const auto add = [&](float x, float z, float u, float v, std::uint32_t slot) {
        const auto first = static_cast<std::uint32_t>(model.vertices.size());
        for (const auto offset : {glm::vec2(-1,-1), glm::vec2(1,-1), glm::vec2(0,1)}) {
            model.vertices.push_back({.position = {x + offset.x, offset.y, z}, .texcoord = {u, v}});
            model.indices.push_back(static_cast<std::uint32_t>(model.indices.size()));
        }
        model.submeshes.push_back({.first_index = first, .index_count = 3, .material_index = slot});
    };
    add(0, 2, 0.25F, 0.25F, 0);  // transparent row
    add(0, 1, 1.25F, 0.75F, 1);  // material alpha below cutoff
    add(0, 0, 1.40F, 0.75F, 0);  // wrapped bilinear alpha 0.7
    add(3, 2, 0.50F, 0.75F, 0);  // alpha 0.5 is just below cutoff
    add(6, 2, 0, 0, 2);          // one-sided bark in front of a leaf
    add(6, 1, 0.25F, 0.75F, 0);
    VegetationSurfacePicker picker;
    std::string error;
    if (!expect(picker.build(std::move(asset), error), error)) return false;
    const auto front = picker.pick({0,0,4}, {0,0,-2}, 0);
    const auto back = picker.pick({0,0,-1}, {0,0,1}, 0);
    const auto bark = picker.pick({6,0,4}, {0,0,-1}, 0);
    const auto behind_bark = picker.pick({6,0,1.5F}, {0,0,1}, 0);
    if (!expect(front && front->paintable && front->first_index == 6 && front->reference_position == glm::vec3(0) &&
        back && back->first_index == 6 && bark && !bark->paintable && !behind_bark &&
        !picker.pick({3,0,4}, {0,0,-1}, 0), "Leaf mask filtering, backfaces and bark occlusion")) return false;
    GeneratedVegetationAsset invalid;
    invalid.lod_models.front().submeshes.push_back({.index_count = 3});
    if (!expect(!picker.build(std::move(invalid), error) && picker.pick({0,0,4}, {0,0,-1}, 0).has_value(),
        "A failed index rebuild preserves the resident surface")) return false;

    GeneratedVegetationAsset grass;
    auto& blades = grass.lod_models.front();
    blades.materials.emplace_back().factors.model = MaterialModel::gpu_grass;
    blades.materials.front().coverage = 2;
    blades.materials.front().grass_wind = {.enabled = authored_wind, .direction_degrees = 118.F, .bend = 0.44F};
    const auto wave = grass_wind_uniform(blades.materials.front().grass_wind);
    constexpr std::array<float, 3> heights{0.6F, 0.6F, 1};
    constexpr std::array<GpuGrassCorner, 3> corners{GpuGrassCorner::left_edge, GpuGrassCorner::right_edge,
        GpuGrassCorner::center_tip};
    constexpr std::array<float, 3> sides{0,1,0.5F};
    constexpr std::uint32_t blade = 13;
    const auto points = [&](float wind) {
        std::array<glm::vec3, 3> p{};
        for (std::size_t i = 0; i < p.size(); ++i) {
            const auto rest = evaluate_gpu_grass_blade(blade, sides[i], heights[i]).position;
            p[i] = authored_wind ? rest + grass_wave_offset(wave, rest, wind) :
                evaluate_gpu_grass_blade(blade, sides[i], heights[i], wind).position;
        }
        return p;
    };
    const auto centroid = [](const auto& p) { return (p[0] + p[1] + p[2]) / 3.0F; };
    const auto rest = points(0);
    for (std::size_t i = 0; i < rest.size(); ++i) {
        const auto p = rest[i];
        blades.vertices.push_back({.position = {p.x,p.y,p.z}, .texcoord = encode_gpu_grass_uv(blade, corners[i], heights[i])});
        blades.indices.push_back(static_cast<std::uint32_t>(i));
    }
    blades.submeshes.push_back({.index_count = 3});
    if (!expect(picker.build(std::move(grass), error), error)) return false;
    for (float wind : {0.0F, 0.25F, 1.0F, 27.0F, 300.0F}) {
        const auto p = points(wind);
        const auto normal = glm::normalize(glm::cross(p[1] - p[0], p[2] - p[0]));
        const auto hit = picker.pick(centroid(p) + normal, -normal, wind);
        if (!expect(hit && hit->paintable && glm::distance(hit->visible_position, centroid(p)) < 1e-5F &&
            glm::distance(hit->reference_position, centroid(rest)) < 1e-5F &&
            glm::distance(hit->position_at(47.0F), centroid(points(47.0F))) < 1e-5F,
            "A grass hit retains its position on the animated triangle across wind phases")) return false;
    }
    return true;
}

bool test_leaf_sky_visibility() {
    GeneratedVegetationAsset plant;
    plant.recipe.crown_ao = 1;
    plant.foliage_atlas = {64, 64, std::vector<std::uint8_t>(64 * 64 * 4, 255)};
    plant.foliage_orm = plant.foliage_atlas;
    auto& model = plant.lod_models.front();
    model.materials.emplace_back().coverage = 3U | (32768U << 16U);
    const auto card = [&](float x, float y, float size, float u) {
        const auto first = static_cast<std::uint32_t>(model.vertices.size());
        for (const auto corner : {glm::vec2(-1,-1), glm::vec2(1,-1), glm::vec2(1,1), glm::vec2(-1,1)})
            model.vertices.push_back({.position = {x + size * corner.x, y, size * corner.y}, .texcoord = {u, 0.875F}});
        for (auto index : {0U,1U,2U,0U,2U,3U}) model.indices.push_back(first + index);
    };
    card(0, 0, 0.3F, 0.125F);
    card(20, 0, 0.3F, 0.375F);
    card(0, 0.2F, 3.0F, 0.625F);
    model.submeshes.push_back({.index_count = model.indices.size()});
    auto cutout = plant;
    for (unsigned y = 0; y < 16; ++y) for (unsigned x = 32; x < 48; ++x)
        cutout.foliage_atlas.pixels[(y * 64 + x) * 4 + 3] = 0;
    std::string error;
    if (!expect(VegetationSurfacePicker::bake_sky_visibility(plant, error) &&
                VegetationSurfacePicker::bake_sky_visibility(cutout, error), error)) return false;
    const auto shaded = (8 * 64 + 8) * 4, exposed = (8 * 64 + 24) * 4;
    return expect(plant.foliage_orm.pixels[shaded] < 16 && plant.foliage_orm.pixels[exposed] == 255 &&
        cutout.foliage_orm.pixels[shaded] == 255 && plant.foliage_orm.pixels[shaded + 1] == 255 &&
        plant.foliage_orm.pixels[shaded + 2] == 255,
        "An opaque upper leaf shelters the lower leaf; a hole transmits the sky and preserves roughness/metallic");
}

bool test_all_presets_and_lods() {
    const auto& presets = vegetation_presets();
    if (!expect(presets.size() == 21U, "Expected 21 curated vegetation presets.")) {
        return false;
    }

    std::set<VegetationArchetype> seen_archetypes;
    std::string error;
    for (const VegetationPresetInfo& preset : presets) {
        seen_archetypes.insert(preset.recipe.archetype);
        VegetationRecipe restored{};
        if (!expect(deserialize_vegetation_recipe_json(serialize_vegetation_recipe_json(preset.recipe), restored, error) &&
                    restored == sanitize_vegetation_recipe(preset.recipe), "Preset lost a growth or foliage setting on reopen."))
            return false;

        GeneratedVegetationAsset asset{};
        const bool gen_ok = generate_vegetation_asset(preset.recipe, asset, error);
        if (!expect(
                gen_ok,
                "Preset '" + preset.id + "' generation failed: " + error)) {
            return false;
        }

        if (!expect(
                std::isfinite(asset.bounds.center.x) &&
                std::isfinite(asset.bounds.center.y) &&
                std::isfinite(asset.bounds.center.z) &&
                std::isfinite(asset.bounds.extent.x) &&
                std::isfinite(asset.bounds.extent.y) &&
                std::isfinite(asset.bounds.extent.z) &&
                asset.bounds.extent.x > 0.0F &&
                asset.bounds.extent.y > 0.0F &&
                asset.bounds.extent.z > 0.0F,
                "Preset '" + preset.id + "' produced invalid bounds.")) {
            return false;
        }

        const std::string& grade = asset.report.budget_grade;
        if (!expect(
                grade == "A" || grade == "B" || grade == "C" || grade == "D",
                "Preset '" + preset.id + "' invalid budget grade: " + grade)) {
            return false;
        }

        for (std::size_t lod = 0U; lod < vcr::model_lod_count; ++lod) {
            const CookedModelAsset& m = asset.lod_models[lod];
            if (!expect(
                    !m.vertices.empty() && !m.indices.empty() &&
                    !m.submeshes.empty() && !m.materials.empty(),
                    "Preset '" + preset.id + "' LOD" + std::to_string(lod) + " is empty.")) {
                return false;
            }
            if (!expect(
                    asset.report.triangles[lod] > 0U,
                    "Preset '" + preset.id + "' zero triangles on LOD" + std::to_string(lod))) {
                return false;
            }
        }

        if (!expect(
                asset.report.triangles[0U] > asset.report.triangles[1U] &&
                asset.report.triangles[1U] > asset.report.triangles[2U] &&
                asset.report.triangles[2U] > asset.report.triangles[3U] &&
                asset.report.triangles[3U] > asset.report.triangles[4U] &&
                asset.report.triangles[4U] > asset.report.triangles[5U],
                "Preset '" + preset.id + "' triangles must decrease strictly across LOD0..LOD5.")) {
            return false;
        }

        // Verify PBR textures & material ORM contracts
        if (asset.has_bark_textures) {
            if (!expect(
                    asset.bark_albedo.valid() &&
                    asset.bark_normal.valid() &&
                    asset.bark_orm.valid() &&
                    asset.bark_albedo.width == asset.recipe.bark_resolution &&
                    asset.bark_normal.width == asset.recipe.bark_resolution &&
                    asset.bark_orm.width == asset.recipe.bark_resolution,
                    "Preset '" + preset.id + "' bark PBR textures invalid or wrong resolution.")) {
                return false;
            }
        }
        if (asset.has_foliage_textures) {
            if (!expect(
                    asset.foliage_atlas.valid() &&
                    asset.foliage_normal.valid() &&
                    asset.foliage_orm.valid() &&
                    asset.foliage_atlas.width == asset.recipe.atlas_resolution &&
                    asset.foliage_normal.width == asset.recipe.atlas_resolution &&
                    asset.foliage_orm.width == asset.recipe.atlas_resolution &&
                    asset.report.alpha_coverage_ratio > 0.05F &&
                    asset.report.alpha_coverage_ratio < 0.95F,
                    "Preset '" + preset.id + "' foliage PBR atlas textures or alpha coverage invalid.")) {
                return false;
            }
        }
        if (preset.recipe.archetype == VegetationArchetype::grass_patch_gpu) {
            if (!expect(
                    asset.has_grass_textures &&
                    asset.grass_albedo.valid() &&
                    asset.grass_normal.valid() &&
                    asset.grass_orm.valid() &&
                    asset.grass_albedo.width == 256U &&
                    asset.grass_normal.width == 256U &&
                    asset.grass_orm.width == 256U,
                    "Preset '" + preset.id + "' grass PBR textures missing or invalid.")) {
                return false;
            }
        }

        // Verify geometry attributes across LOD0..LOD3
        std::array<double, vcr::model_lod_count> foliage_areas{};
        for (std::size_t lod = 0U; lod < vcr::model_lod_count; ++lod) {
            const CookedModelAsset& m = asset.lod_models[lod];
            for (const CookedModelMaterial& mat : m.materials) {
                if (!expect(
                        mat.normal_texture.has_value() &&
                        mat.metallic_roughness_texture.has_value() &&
                        (mat.coverage & material_coverage_packed_ao_bit) != 0U,
                        "Preset '" + preset.id + "' LOD" + std::to_string(lod) +
                        " material '" + mat.name + "' missing PBR normal/ORM or packed AO bit.")) {
                    return false;
                }
            }
            for (const CookedModelVertex& v : m.vertices) {
                const float nlen = std::sqrt(
                    v.normal[0] * v.normal[0] + v.normal[1] * v.normal[1] + v.normal[2] * v.normal[2]);
                const float tlen = std::sqrt(
                    v.tangent[0] * v.tangent[0] + v.tangent[1] * v.tangent[1] + v.tangent[2] * v.tangent[2]);
                if (!expect(
                        std::isfinite(v.position[0]) && std::isfinite(v.position[1]) && std::isfinite(v.position[2]) &&
                        std::isfinite(v.texcoord[0]) && std::isfinite(v.texcoord[1]) &&
                        std::abs(nlen - 1.0F) < 1.5e-2F &&
                        std::abs(tlen - 1.0F) < 1.5e-2F &&
                        std::abs(std::abs(v.tangent[3]) - 1.0F) < 1.0e-3F,
                        "Preset '" + preset.id + "' LOD" + std::to_string(lod) +
                        " has non-finite position/UV or non-unit normal/tangent.")) {
                    return false;
                }
            }
            double lod_foliage_area = 0.0;
            bool found_foliage_submesh = false;
            for (const CookedModelSubmesh& sm : m.submeshes) {
                if (sm.name == "foliage_canopy") {
                    found_foliage_submesh = true;
                    if (!expect(
                            sm.index_count >= 6U,
                            "Preset '" + preset.id + "' LOD" + std::to_string(lod) +
                            " foliage_canopy has too few indices.")) {
                        return false;
                    }
                    const std::size_t end_idx = static_cast<std::size_t>(sm.first_index + sm.index_count);
                    for (std::size_t ii = static_cast<std::size_t>(sm.first_index); ii < end_idx; ++ii) {
                        const CookedModelVertex& v = m.vertices[m.indices[ii]];
                        if (!expect(
                                v.texcoord[0] >= 0.0F && v.texcoord[0] <= 1.0F &&
                                v.texcoord[1] >= 0.0F && v.texcoord[1] <= 1.0F,
                                "Preset '" + preset.id + "' LOD" + std::to_string(lod) +
                                " foliage_canopy vertex has out-of-range atlas UV.")) {
                            return false;
                        }
                    }
                    for (std::size_t ii = static_cast<std::size_t>(sm.first_index); ii + 2U < end_idx; ii += 3U) {
                        const auto& pa = m.vertices[m.indices[ii + 0U]].position;
                        const auto& pb = m.vertices[m.indices[ii + 1U]].position;
                        const auto& pc = m.vertices[m.indices[ii + 2U]].position;
                        const glm::vec3 va(pa[0], pa[1], pa[2]);
                        const glm::vec3 vb(pb[0], pb[1], pb[2]);
                        const glm::vec3 vc(pc[0], pc[1], pc[2]);
                        lod_foliage_area += 0.5 * static_cast<double>(glm::length(glm::cross(vb - va, vc - va)));
                    }
                }
            }
            if (preset.recipe.archetype != VegetationArchetype::grass_patch_gpu &&
                preset.recipe.foliage_mode != VegetationFoliageMode::bare) {
                if (!expect(
                        found_foliage_submesh && lod_foliage_area > 0.01,
                        "Preset '" + preset.id + "' LOD" + std::to_string(lod) +
                        " must retain visible foliage_canopy geometry.")) {
                    return false;
                }
                foliage_areas[lod] = lod_foliage_area;
            }
        }
        if (preset.recipe.archetype != VegetationArchetype::grass_patch_gpu &&
            preset.recipe.foliage_mode != VegetationFoliageMode::bare) {
            if (!expect(
                    foliage_areas[1U] >= 0.65 * foliage_areas[0U] &&
                    foliage_areas[2U] >= 0.60 * foliage_areas[0U] &&
                    foliage_areas[3U] >= 0.50 * foliage_areas[0U],
                    "Preset '" + preset.id + "' foliage surface area dropped too sharply across LOD1..LOD3.")) {
                return false;
            }
        }
    }

    return expect(seen_archetypes.size() == 6U, "Expected all 6 VegetationArchetype variants covered.");
}

bool test_seed_determinism() {
    const auto birch = find_vegetation_preset("silver_birch");
    if (!expect(birch.has_value(), "Missing silver_birch preset.")) {
        return false;
    }

    GeneratedVegetationAsset run1{};
    GeneratedVegetationAsset run2{};
    GeneratedVegetationAsset diff_seed{};
    std::string error;
    if (!expect(generate_vegetation_asset(birch->recipe, run1, error), error) ||
        !expect(generate_vegetation_asset(birch->recipe, run2, error), error)) {
        return false;
    }

    VegetationRecipe alt = birch->recipe;
    alt.seed = 987654U;
    if (!expect(generate_vegetation_asset(alt, diff_seed, error), error)) {
        return false;
    }

    if (!expect(
            vertices_equal(run1.lod_models[0U].vertices, run2.lod_models[0U].vertices) &&
            run1.lod_models[0U].indices == run2.lod_models[0U].indices &&
            run1.foliage_atlas.pixels == run2.foliage_atlas.pixels &&
            run1.foliage_normal.pixels == run2.foliage_normal.pixels &&
            run1.foliage_orm.pixels == run2.foliage_orm.pixels &&
            run1.bark_albedo.pixels == run2.bark_albedo.pixels &&
            run1.bark_normal.pixels == run2.bark_normal.pixels &&
            run1.bark_orm.pixels == run2.bark_orm.pixels,
            "Same seed did not reproduce identical vertex/index/texture bytes.")) {
        return false;
    }

    return expect(
        !vertices_equal(run1.lod_models[0U].vertices, diff_seed.lod_models[0U].vertices) ||
        run1.lod_models[0U].indices != diff_seed.lod_models[0U].indices,
        "Different seed produced identical geometry.");
}

std::set<std::uint32_t> blade_ids(const CookedModelAsset& model) {
    std::set<std::uint32_t> ids;
    for (const auto& vertex : model.vertices) {
        const auto uv = decode_gpu_grass_uv(vertex.texcoord);
        if (uv && uv->corner == GpuGrassCorner::center_tip) ids.insert(uv->blade_index);
    }
    return ids;
}

bool test_grass_tiles() {
    auto recipe = find_vegetation_preset("meadow_fescue_gpu")->recipe;
    auto old_json = serialize_vegetation_recipe_json(recipe);
    old_json.erase("grass_tile");
    old_json.erase("grass_wind");
    VegetationRecipe old_recipe;
    std::string error;
    if (!expect(deserialize_vegetation_recipe_json(old_json, old_recipe, error) && grass_tile_pitch(old_recipe) == 0 &&
                !old_recipe.grass_wind.enabled, "Older recipes retain their clumps and original motion.")) return false;
    GrassWindSettings settings{.enabled = true, .direction_degrees = 0.F, .wavelength = 4.F, .speed = 2.F};
    const auto wind = grass_wind_uniform(settings);
    const glm::vec3 tip{1.F, 1.F, 0.F};
    const auto crest = grass_wave_offset(wind, tip, 2.F);
    if (!expect(std::abs(crest.x - settings.bend) < 1e-5F &&
        glm::length(grass_wave_offset(wind, tip, 1.F)) < 1e-5F &&
        glm::distance(crest, grass_wave_offset(wind, tip + glm::vec3(2.F, 0.F, 0.F), 3.F)) < 1e-5F &&
        glm::distance(crest, grass_wave_offset(wind, tip, 2.F + grass_wind_period)) < 1e-5F &&
        grass_wave_offset(wind, {1,0,0}, 2.F) == glm::vec3(0),
        "Wave crests travel at the authored speed, wrap continuously and keep roots fixed.")) return false;
    settings.speed = 0.F;
    settings.direction_degrees = 180.F;
    const auto standing = grass_wind_uniform(settings);
    if (!expect(grass_wave_offset(standing, {-1,1,0}, 1.F).x < -0.19F &&
        grass_wave_offset(standing, tip, 1.F) == grass_wave_offset(standing, tip, 47.F),
        "Reversing the wind reverses the lean. Zero speed holds the wave in place.")) return false;
    recipe.grass_blade_count = 2048;
    auto& tile = recipe.grass_tile;
    GeneratedVegetationAsset asset;
    tile.overlap = 0.3F;
    if (!expect(generate_vegetation_asset(recipe, asset, error), error)) return false;
    auto ids = blade_ids(asset.lod_models[0]);
    std::array<unsigned, 16> bins{};
    for (auto id : ids) {
        const auto p = evaluate_gpu_grass_blade(id, 0.5F, 0.0F).position;
        const auto uv = glm::fract(glm::vec2(p.x, p.z) / grass_tile_pitch(recipe) + 0.5F);
        ++bins[static_cast<unsigned>(uv.x * 4) + 4 * static_cast<unsigned>(uv.y * 4)];
    }
    const float average = static_cast<float>(ids.size()) / static_cast<float>(bins.size());
    for (auto bin : bins) if (!expect(bin > average * 0.65F && bin < average * 1.35F,
        "Uniform overlapping tiles must cover edge, corner and interior bins at comparable density.")) return false;
    for (std::size_t lod = 1; lod < model_lod_count; ++lod) {
        const auto coarser = blade_ids(asset.lod_models[lod]);
        if (!expect(!coarser.empty() && std::ranges::includes(ids, coarser),
                    "Every coarser LOD retains a subset of the same tile roots.")) return false;
        ids = coarser;
    }
    tile.overlap = 0.0F;
    tile.transition_softness = 0.0F;
    for (const bool dense_center : {true, false}) {
        tile.center_density = dense_center ? 1.F : 0.F;
        tile.edge_density = 1.F - tile.center_density;
        if (!expect(generate_vegetation_asset(recipe, asset, error), error)) return false;
        for (const auto id : blade_ids(asset.lod_models[0])) {
            const auto d = glm::abs(gpu_grass_root_uv(id) - 0.5F);
            if (!expect((std::max(d.x, d.y) < 0.25F) == dense_center,
                        "Zero-softness tile obeys both density directions.")) return false;
        }
    }
    tile.transition_softness = 1.F;
    if (!expect(generate_vegetation_asset(recipe, asset, error), error)) return false;
    const auto soft = blade_ids(asset.lod_models[0]);
    if (!expect(std::ranges::any_of(soft, [](auto id) {
            const auto d = glm::abs(gpu_grass_root_uv(id) - 0.5F);
            return std::max(d.x, d.y) < 0.22F;
        }), "Softness blends the edge profile into the interior.")) return false;
    auto mesh = find_vegetation_preset("meadow_rush_tile")->recipe;
    mesh.grass_tile.overlap = 0.0F;
    mesh.grass_tile.tufts_per_tile = 32;
    if (!expect(generate_vegetation_asset(mesh, asset, error), error)) return false;
    std::array<bool, 4> corners{};
    for (const auto& p : asset.foliage_cluster_centers) {
        if (std::min(std::abs(p.x), std::abs(p.z)) > grass_tile_pitch(mesh) * 0.29F)
            corners[(p.x > 0 ? 1U : 0U) + (p.z > 0 ? 2U : 0U)] = true;
    }
    return expect(std::ranges::all_of(corners, [](bool present) { return present; }),
                  "Mesh grass reaches all four corners of the tile.");
}

bool test_gpu_grass_validation() {
    for (const char* id : {"meadow_fescue_gpu", "steppe_dry_grass_gpu"}) {
        const auto preset = find_vegetation_preset(id);
        if (!expect(preset.has_value(), std::string("Missing preset ") + id)) {
            return false;
        }
        for (const VegetationFoliageMode mode :
             {VegetationFoliageMode::full, VegetationFoliageMode::sparse, VegetationFoliageMode::bare}) {
            VegetationRecipe mod_r = preset->recipe;
            mod_r.foliage_mode = mode;
            GeneratedVegetationAsset asset{};
            std::string error;
            if (!expect(generate_vegetation_asset(mod_r, asset, error), error)) {
                return false;
            }
            if (!expect(
                    asset.report.uses_gpu_grass && asset.has_grass_textures,
                    std::string(id) + " must report uses_gpu_grass=true and has_grass_textures=true.")) {
                return false;
            }
            for (std::size_t lod = 0U; lod < vcr::model_lod_count; ++lod) {
                const CookedModelAsset& m = asset.lod_models[lod];
                for (const CookedModelSubmesh& sm : m.submeshes) {
                    const bool grass_ok = validate_gpu_grass_submesh(m.vertices, m.indices, sm, error);
                    if (!expect(
                            grass_ok,
                            std::string(id) + " mode=" + std::string(to_token(mode)) +
                            " LOD" + std::to_string(lod) + " failed gpu_grass validation: " + error)) {
                        return false;
                    }
                }
            }
        }
    }
    return true;
}

bool test_foliage_variations_and_painting() {
    const auto oak = find_vegetation_preset("ancient_oak");
    if (!expect(oak.has_value(), "Missing ancient_oak preset.")) {
        return false;
    }

    std::string error;
    VegetationRecipe full_r = oak->recipe;
    full_r.foliage_mode = VegetationFoliageMode::full;
    VegetationRecipe sparse_r = oak->recipe;
    sparse_r.foliage_mode = VegetationFoliageMode::sparse;
    VegetationRecipe bare_r = oak->recipe;
    bare_r.foliage_mode = VegetationFoliageMode::bare;

    GeneratedVegetationAsset full_a{};
    GeneratedVegetationAsset sparse_a{};
    GeneratedVegetationAsset bare_a{};
    if (!expect(generate_vegetation_asset(full_r, full_a, error), error) ||
        !expect(generate_vegetation_asset(sparse_r, sparse_a, error), error) ||
        !expect(generate_vegetation_asset(bare_r, bare_a, error), error)) {
        return false;
    }

    if (!expect(
            full_a.report.triangles[0U] > sparse_a.report.triangles[0U] &&
            sparse_a.report.triangles[0U] > bare_a.report.triangles[0U] &&
            !bare_a.report.has_foliage_submesh,
            "full > sparse > bare triangle reduction or bare foliage check failed.")) {
        return false;
    }

    if (!expect(
            !full_a.foliage_cluster_centers.empty(),
            "Expected foliage cluster centers for interactive crown brush testing.")) {
        return false;
    }

    VegetationRecipe pruned_r = full_r;
    pruned_r.paint_strokes.push_back(VegetationPaintStroke{
        .local_center = full_a.foliage_cluster_centers.front(),
        .radius = 8.0F,
        .strength = 1.0F,
        .falloff = 0.0F,
        .mode = VegetationPaintMode::prune_bare,
        .tint_srgb = glm::vec3(1.0F),
    });
    GeneratedVegetationAsset pruned_a{};
    if (!expect(generate_vegetation_asset(pruned_r, pruned_a, error), error)) {
        return false;
    }
    if (!expect(
            pruned_a.report.triangles[0U] < full_a.report.triangles[0U],
            "prune_bare stroke did not reduce LOD0 triangle count.")) {
        return false;
    }

    VegetationRecipe painted_r = full_r;
    painted_r.paint_strokes.push_back(VegetationPaintStroke{
        .local_center = full_a.foliage_cluster_centers.front(),
        .radius = 6.0F,
        .strength = 1.0F,
        .falloff = 0.2F,
        .mode = VegetationPaintMode::tint,
        .tint_srgb = glm::vec3(0.95F, 0.12F, 0.85F),
    });
    GeneratedVegetationAsset painted_a{};
    if (!expect(generate_vegetation_asset(painted_r, painted_a, error), error)) {
        return false;
    }

    const bool any_change =
        (painted_a.foliage_atlas.pixels != full_a.foliage_atlas.pixels) ||
        !vertices_equal(painted_a.lod_models[0U].vertices, full_a.lod_models[0U].vertices) ||
        !materials_equal(painted_a.lod_models[0U].materials, full_a.lod_models[0U].materials);
    if (!expect(any_change, "tint stroke had no measurable effect on foliage/model/material.")) {
        return false;
    }

    const nlohmann::json encoded = serialize_vegetation_recipe_json(painted_r);
    VegetationRecipe decoded{};
    if (!expect(deserialize_vegetation_recipe_json(encoded, decoded, error), error)) {
        return false;
    }
    return expect(
        decoded == sanitize_vegetation_recipe(painted_r),
        "Painted VegetationRecipe failed JSON round-trip equality.");
}

bool test_export_import_and_preview_round_trip() {
    ScopedTempDir tmp("vcr_veg_tests");
    const auto asset_root = tmp.path / "worldbuilding-team/production/environment/seasonal-variants/project/assets";
    const std::filesystem::path preview_root = tmp.path / "preview_assets";
    std::string error;

    const auto palm = find_vegetation_preset("tropical_coconut_palm");
    const auto grass = find_vegetation_preset("meadow_fescue_gpu");
    if (!expect(palm.has_value() && grass.has_value(), "Missing palm or grass preset.")) {
        return false;
    }

    GeneratedVegetationAsset palm_asset{};
    GeneratedVegetationAsset grass_asset{};
    if (!expect(generate_vegetation_asset(palm->recipe, palm_asset, error), error) ||
        !expect(generate_vegetation_asset(grass->recipe, grass_asset, error), error)) {
        return false;
    }

    VegetationExportSummary palm_summary{};
    VegetationExportSummary grass_summary{};
    const bool palm_exported = export_vegetation_package(
        palm_asset, asset_root, "models/vegetation", palm_summary, error);
    if (!expect(palm_exported, "Palm export failed: " + error)) {
        return false;
    }
    const bool grass_exported = export_vegetation_package(
        grass_asset, asset_root, "models/vegetation", grass_summary, error);
    if (!expect(grass_exported, "Grass export failed: " + error)) {
        return false;
    }
    if (!expect(model_tile_pitch(grass_summary.lod0_model_file) == grass_tile_pitch(grass->recipe),
                "Editor tiled surface reads the pitch used by the Studio preview.")) return false;

    const CookedModelLoadResult loaded_palm =
        load_cooked_model_asset(asset_root, palm_summary.lod0_relative_path);
    if (!expect(
            static_cast<bool>(loaded_palm),
            "load_cooked_model_asset failed for palm: " + loaded_palm.error().message)) {
        return false;
    }
    if (!expect(loaded_palm->lods.size() == vcr::model_lod_count - 1U, "Expected 5 LOD references on exported palm.")) {
        return false;
    }

    std::vector<CookedModelAsset> lod_levels;
    lod_levels.reserve(loaded_palm->lods.size());
    for (const CookedModelLodReference& ref : loaded_palm->lods) {
        const CookedModelLoadResult r = load_cooked_model_asset(asset_root, ref.model);
        if (!expect(
                static_cast<bool>(r),
                "Failed loading LOD ref '" + ref.model.generic_string() + "': " + r.error().message)) {
            return false;
        }
        lod_levels.push_back(r.value());
    }

    CookedModelAsset prepared = loaded_palm.value();
    prepare_authored_model_lods(prepared, lod_levels, 64ULL * 1024ULL * 1024ULL);
    if (!expect(!prepared.submeshes.empty(), "Prepared palm has no submeshes.")) {
        return false;
    }

    for (const CookedModelMaterial& mat : loaded_palm->materials) {
        if (mat.base_color_texture.has_value()) {
            const CookedTextureLoadResult tr =
                load_cooked_texture_asset(asset_root, *mat.base_color_texture);
            if (!expect(
                    static_cast<bool>(tr),
                    "Failed loading base_color_texture: " + tr.error().message)) {
                return false;
            }
        }
        if (mat.normal_texture.has_value()) {
            const CookedTextureLoadResult tr =
                load_cooked_texture_asset(asset_root, *mat.normal_texture);
            if (!expect(
                    static_cast<bool>(tr),
                    "Failed loading normal_texture: " + tr.error().message)) {
                return false;
            }
        }
        if (mat.metallic_roughness_texture.has_value()) {
            const CookedTextureLoadResult tr =
                load_cooked_texture_asset(asset_root, *mat.metallic_roughness_texture);
            if (!expect(
                    static_cast<bool>(tr),
                    "Failed loading metallic_roughness_texture: " + tr.error().message)) {
                return false;
            }
        }
    }

    const CookedModelLoadResult loaded_grass =
        load_cooked_model_asset(asset_root, grass_summary.lod0_relative_path);
    if (!expect(
            static_cast<bool>(loaded_grass),
            "load_cooked_model_asset failed for GPU grass: " + loaded_grass.error().message)) {
        return false;
    }
    for (const CookedModelMaterial& mat : loaded_grass->materials) {
        if (!expect(mat.grass_wind == grass->recipe.grass_wind && (mat.coverage & material_grass_wind_bit),
                    "The engine restores the authored wind on the exported blade material.")) return false;
        if (!expect(
                mat.base_color_texture.has_value() &&
                mat.normal_texture.has_value() &&
                mat.metallic_roughness_texture.has_value(),
                "Exported GPU grass material missing base_color/normal/ORM textures.")) {
            return false;
        }
        for (const auto& tex_opt : {mat.base_color_texture, mat.normal_texture, mat.metallic_roughness_texture}) {
            const CookedTextureLoadResult tr = load_cooked_texture_asset(asset_root, *tex_opt);
            if (!expect(
                    static_cast<bool>(tr),
                    "Failed loading exported GPU grass texture: " + tr.error().message)) {
                return false;
            }
        }
    }

    std::array<std::string, vcr::model_lod_count> preview_rels{};
    const bool preview_ok = export_vegetation_preview_package(
        palm_asset, preview_root, preview_rels, error);
    if (!expect(preview_ok, "Preview package export failed: " + error)) {
        return false;
    }
    for (std::size_t i = 0U; i < vcr::model_lod_count; ++i) {
        const CookedModelLoadResult pr =
            load_cooked_model_asset(preview_root, preview_rels[i]);
        if (!expect(static_cast<bool>(pr), "Preview LOD load failed: " + pr.error().message)) {
            return false;
        }
        if (i == 0U) {
            if (!expect(pr->lods.size() == vcr::model_lod_count - 1U, "Preview slot 0 must expose 5 LOD references.")) {
                return false;
            }
        } else {
            if (!expect(pr->lods.empty(), "Preview slots 1..3 must have empty lods.")) {
                return false;
            }
        }
    }

    VegetationRecipe opened_from_veg{};
    VegetationRecipe opened_from_asset{};
    const bool open_veg_ok = open_vegetation_package(
        palm_summary.recipe_file, opened_from_veg, error);
    if (!expect(open_veg_ok, "open_vegetation_package(.vcrveg.json) failed: " + error)) {
        return false;
    }
    const bool open_asset_ok = open_vegetation_package(
        palm_summary.lod0_model_file, opened_from_asset, error);
    if (!expect(open_asset_ok, "open_vegetation_package(.vcrasset.json) failed: " + error)) {
        return false;
    }
    if (!expect(
            opened_from_veg == sanitize_vegetation_recipe(palm->recipe) &&
            opened_from_asset == sanitize_vegetation_recipe(palm->recipe),
            "Opened recipes do not match original tropical_coconut_palm recipe.")) {
        return false;
    }

    std::vector<ProjectVegetationEntry> listed{};
    const bool list_ok = list_project_vegetation_assets(asset_root, listed, error);
    if (!expect(list_ok, "list_project_vegetation_assets failed: " + error)) {
        return false;
    }
    if (!expect(listed.size() == 2U, "Expected 2 discovered project vegetation packages.")) {
        return false;
    }
    bool found_palm = false;
    bool found_grass = false;
    for (const ProjectVegetationEntry& e : listed) {
        if (e.asset_slug == palm->recipe.asset_slug) {
            found_palm = true;
        }
        if (e.asset_slug == grass->recipe.asset_slug) {
            found_grass = true;
        }
    }
    if (!expect(found_palm && found_grass, "Did not find both exported packages in scan.")) return false;

    // The recipe is the last file installed. A sharing violation there must
    // also undo earlier replacements and remove newly installed grass files.
    grass_asset.recipe.asset_slug = palm_asset.recipe.asset_slug;
    const auto custom = palm_summary.package_directory / "artist-notes.txt";
    std::ofstream(custom) << "Keep these notes";
    VegetationExportSummary replacement;
    {
        std::ifstream lock(palm_summary.recipe_file);
        if (!expect(lock.is_open() && !export_vegetation_package(grass_asset, asset_root,
                "models/vegetation", replacement, error), "A locked recipe must fail publication.")) return false;
    }
    const auto restored = load_cooked_model_asset(asset_root, palm_summary.lod0_relative_path);
    if (!expect(replacement.model_files.front().empty() && restored &&
            vertices_equal(restored->vertices, loaded_palm->vertices) &&
            !std::filesystem::exists(palm_summary.package_directory / "textures/grass_normal.png"),
            "A failed replacement left mixed palm and grass outputs.")) return false;
    if (!expect(export_vegetation_package(grass_asset, asset_root, "models/vegetation", replacement, error), error))
        return false;
    const auto updated = load_cooked_model_asset(asset_root, palm_summary.lod0_relative_path);
    return expect(updated && vertices_equal(updated->vertices, loaded_grass->vertices) &&
        std::filesystem::is_regular_file(custom), "Retry must publish grass at the same scene reference and keep artist files.");
}

bool test_gloss_styles_and_mip_coverage() {
    const auto hazel = find_vegetation_preset("forest_hazel_bush");
    if (!expect(hazel.has_value(), "Missing forest_hazel_bush preset.")) {
        return false;
    }

    std::string error;
    VegetationRecipe matte_r = hazel->recipe;
    matte_r.foliage_gloss = 0.05F;
    matte_r.atlas_resolution = 512U;
    matte_r.bark_resolution = 256U;
    VegetationRecipe glossy_r = matte_r;
    glossy_r.foliage_gloss = 0.90F;
    matte_r.bark_roughness = 0.72F;
    glossy_r.bark_roughness = 0.32F;

    GeneratedVegetationAsset matte_asset{};
    GeneratedVegetationAsset glossy_asset{};
    if (!expect(generate_vegetation_asset(matte_r, matte_asset, error), error) ||
        !expect(generate_vegetation_asset(glossy_r, glossy_asset, error), error)) {
        return false;
    }

    const auto find_foliage_mat = [](const CookedModelAsset& model) -> const CookedModelMaterial* {
        for (const auto& mat : model.materials) {
            if (mat.name == "foliage") {
                return &mat;
            }
        }
        return nullptr;
    };
    const CookedModelMaterial* matte_mat = find_foliage_mat(matte_asset.lod_models[0]);
    const CookedModelMaterial* glossy_mat = find_foliage_mat(glossy_asset.lod_models[0]);
    if (!expect(matte_mat != nullptr && glossy_mat != nullptr, "Missing foliage material for gloss test.")) {
        return false;
    }
    if (!expect(
            glossy_mat->factors.ior > matte_mat->factors.ior + 0.25F,
            "Expected higher foliage_gloss to increase dielectric IOR.")) {
        return false;
    }

    const auto mean_orm_roughness = [](const IconRgbaImage& orm) {
        double sum = 0.0;
        const std::size_t n = static_cast<std::size_t>(orm.width) * orm.height;
        for (std::size_t i = 0U; i < n; ++i) {
            sum += static_cast<double>(orm.pixels[i * 4U + 1U]) / 255.0;
        }
        return n > 0U ? (sum / static_cast<double>(n)) : 1.0;
    };
    const auto& bark_materials = glossy_asset.lod_models[0].materials;
    const auto bark = std::ranges::find_if(bark_materials, [](const auto& m) { return m.name == "bark"; });
    if (!expect(bark != bark_materials.end() && bark->factors.roughness == 1.F &&
            std::abs(mean_orm_roughness(matte_asset.bark_orm) -
                mean_orm_roughness(glossy_asset.bark_orm) - 0.40) < 0.005,
            "Bark ORM must follow the authored roughness exactly once.")) return false;
    const double matte_rough = mean_orm_roughness(matte_asset.foliage_orm);
    const double glossy_rough = mean_orm_roughness(glossy_asset.foliage_orm);
    if (!expect(
            matte_rough > glossy_rough + 0.35,
            "Expected matte foliage ORM roughness to significantly exceed glossy ORM roughness.")) {
        return false;
    }

    // Verify bark_style and foliage_style round-trip through JSON serialization and affect pixel output.
    VegetationRecipe styled_a = matte_r;
    styled_a.bark_style = 1U;
    styled_a.foliage_style = 2U;
    VegetationRecipe styled_b = matte_r;
    styled_b.bark_style = 3U;
    styled_b.foliage_style = 4U;

    const nlohmann::json styled_json = serialize_vegetation_recipe_json(styled_b);
    VegetationRecipe styled_b_parsed{};
    if (!expect(deserialize_vegetation_recipe_json(styled_json, styled_b_parsed, error), error) ||
        !expect(styled_b_parsed == sanitize_vegetation_recipe(styled_b),
                "bark_style / foliage_style / foliage_gloss did not round-trip cleanly.")) {
        return false;
    }

    GeneratedVegetationAsset styled_asset_a{};
    GeneratedVegetationAsset styled_asset_b{};
    if (!expect(generate_vegetation_asset(styled_a, styled_asset_a, error), error) ||
        !expect(generate_vegetation_asset(styled_b, styled_asset_b, error), error)) {
        return false;
    }
    if (!expect(
            styled_asset_a.bark_albedo.pixels != styled_asset_b.bark_albedo.pixels &&
            styled_asset_a.foliage_atlas.pixels != styled_asset_b.foliage_atlas.pixels,
            "Distinct bark_style / foliage_style overrides must produce distinct texture pixels.")) {
        return false;
    }

    // Verify coverage-preserving mipmap chain generation on an exported foliage asset.
    ScopedTempDir temp_dir("vcr_veg_mip_test");
    const std::filesystem::path asset_root = temp_dir.path / "assets";
    VegetationExportSummary summary{};
    if (!expect(
            export_vegetation_package(matte_asset, asset_root, "models/vegetation", summary, error),
            "Failed to export package for mip coverage test: " + error)) {
        return false;
    }

    const PreparedModel prepared = prepare_model_asset(asset_root, summary.lod0_relative_path);
    if (!expect(
            prepared.error.empty() && prepared.model.has_value(),
            "prepare_model_asset failed for vegetation package: " + prepared.error)) {
        return false;
    }

    const PreparedTexture* foliage_tex = nullptr;
    for (const PreparedTexture& t : prepared.textures) {
        if (t.path.find("foliage_atlas") != std::string::npos) {
            foliage_tex = &t;
            break;
        }
    }
    if (!expect(
            foliage_tex != nullptr && foliage_tex->texture.has_value() &&
            !foliage_tex->mip_chain_rgba.empty() && foliage_tex->mip_byte_offsets.size() >= 4U,
            "Expected coverage-preserving mip chain on prepared foliage_atlas texture.")) {
        return false;
    }

    const std::uint32_t cutoff_u8 = static_cast<std::uint32_t>(std::lround(matte_r.alpha_cutoff * 255.0F));
    const auto compute_cov = [&](const std::size_t byte_off, const std::uint32_t w, const std::uint32_t h) {
        const std::size_t n = static_cast<std::size_t>(w) * h;
        std::size_t pass = 0U;
        for (std::size_t i = 0U; i < n; ++i) {
            if (foliage_tex->mip_chain_rgba[byte_off + i * 4U + 3U] >= cutoff_u8) {
                ++pass;
            }
        }
        return static_cast<double>(pass) / static_cast<double>(std::max<std::size_t>(1U, n));
    };

    const std::uint32_t w0 = foliage_tex->texture->width;
    const std::uint32_t h0 = foliage_tex->texture->height;
    const std::uint32_t w3 = std::max(1U, w0 >> 3U);
    const std::uint32_t h3 = std::max(1U, h0 >> 3U);
    const double cov0 = compute_cov(foliage_tex->mip_byte_offsets[0U], w0, h0);
    const double cov3 = compute_cov(foliage_tex->mip_byte_offsets[3U], w3, h3);
    return expect(
        cov0 > 0.05 && std::abs(cov3 - cov0) <= 0.12,
        "Mip 3 alpha coverage drifted too far from mip 0 (cov0=" + std::to_string(cov0) +
        ", cov3=" + std::to_string(cov3) + ").");
}

} // namespace

int main() {
    {
        StudioBrushHistory<int> history;
        std::vector<int> layer{8}; // A dab from a reopened recipe.
        if (!expect(history.append(layer, 1, 4, false) && history.append(layer, 2, 4, true) &&
                history.append(layer, 3, 4, false) && !history.append(layer, 4, 4, false) &&
                layer == std::vector<int>{8,1,2,3}, "A full layer retains every accepted dab.")) return 1;
        if (!expect(history.undo(layer) && layer == std::vector<int>{8,1,2} &&
                history.undo(layer) && layer == std::vector<int>{8} &&
                history.redo(layer) && layer == std::vector<int>{8,1,2},
                "Undo and redo must group each drag independently.")) return 1;
        if (!expect(history.clear(layer) && layer.empty() && !history.can_redo() &&
                !history.clear(layer) && history.undo(layer) && layer == std::vector<int>{8,1,2} &&
                history.redo(layer) && layer.empty(), "Clear must be reversible as one edit.")) return 1;
        history.reset();
        layer = {12,13};
        if (!expect(!history.can_redo() && history.undo(layer) && layer == std::vector<int>{12} &&
                history.redo(layer) && layer == std::vector<int>{12,13},
                "A reopened recipe supports individual dabs without reviving another document.")) return 1;
    }
    if (!test_visible_brush_surface(false) || !test_visible_brush_surface(true)) return 1;
    if (!test_leaf_sky_visibility()) return 1;
    if (!test_all_presets_and_lods()) {
        return 1;
    }
    if (!test_seed_determinism()) {
        return 1;
    }
    if (!test_grass_tiles() || !test_gpu_grass_validation()) {
        return 1;
    }
    if (!test_foliage_variations_and_painting()) {
        return 1;
    }
    if (!test_export_import_and_preview_round_trip()) {
        return 1;
    }
    if (!test_gloss_styles_and_mip_coverage()) {
        return 1;
    }
    std::cout << "All vcr_vegetation_studio_tests passed.\n";
    return 0;
}
