#include "character_wardrobe.hpp"

#include <glm/geometric.hpp>
#include <algorithm>
#include <cmath>

namespace vcr {
namespace {
[[nodiscard]] float srgb_to_linear_channel(const float c) noexcept {
    const float clamped = std::clamp(c, 0.0F, 1.0F);
    return clamped <= 0.04045F ? clamped / 12.92F : std::pow((clamped + 0.055F) / 1.055F, 2.4F);
}

[[nodiscard]] glm::vec3 srgb_to_linear_vec3(const glm::vec3& c) noexcept {
    return {
        srgb_to_linear_channel(c.r),
        srgb_to_linear_channel(c.g),
        srgb_to_linear_channel(c.b),
    };
}

[[nodiscard]] float linear_to_srgb_channel(const float c) noexcept {
    const float clamped = std::clamp(c, 0.0F, 1.0F);
    return clamped <= 0.0031308F ? clamped * 12.92F : 1.055F * std::pow(clamped, 1.0F / 2.4F) - 0.055F;
}

[[nodiscard]] std::uint8_t float_to_unorm8(const float v) noexcept {
    const float clamped = std::clamp(v, 0.0F, 1.0F);
    return static_cast<std::uint8_t>(std::lround(clamped * 255.0F));
}

[[nodiscard]] glm::vec3 safe_normalize(const glm::vec3& v, const glm::vec3& fallback) noexcept {
    const float len2 = glm::dot(v, v);
    if (!std::isfinite(len2) || len2 <= 1.0e-12F) {
        return fallback;
    }
    return v * (1.0F / std::sqrt(len2));
}

struct SurfaceMaterialSample {
    glm::vec3 albedo{0.2F};
    glm::vec3 normal_ts{0.0F, 0.0F, 1.0F};
    float roughness = 0.65F;
    float metalness = 0.0F;
    float micro_ao = 1.0F;
};

void paint(const CharacterPackage& pkg, const CharacterSubmeshBuild& submesh, float u_img, float v_img,
           SurfaceMaterialSample& surf) {
    const auto out_unpainted_base = surf;
    // Apply user/AI paint strokes targeting this slot
    for (const CharacterPaintStroke& ps : pkg.paint_strokes) {
        if (ps.target != submesh.paint_target) {
            continue;
        }
        const int mirrors = ps.mirror_u ? 2 : 1;
        for (int m = 0; m < mirrors; ++m) {
            const float pu = (m == 1) ? (1.0F - ps.uv.x) : ps.uv.x;
            const float dist = std::hypot(u_img - pu, v_img - ps.uv.y);
            if (dist >= ps.radius) {
                continue;
            }
            const float norm_d = dist / (std::max)(1.0e-5F, ps.radius);
            const float edge = 1.0F - std::pow(norm_d, 1.0F + ps.hardness * 3.0F);
            const float alpha = std::clamp(edge * ps.strength * ps.color.a, 0.0F, 1.0F);
            const glm::vec3 p_lin = srgb_to_linear_vec3(glm::vec3(ps.color));

            if (ps.mode == CharacterPaintMode::erase) {
                surf.albedo = glm::mix(surf.albedo, out_unpainted_base.albedo, alpha);
                surf.roughness = glm::mix(surf.roughness, out_unpainted_base.roughness, alpha);
                surf.metalness = glm::mix(surf.metalness, out_unpainted_base.metalness, alpha);
                surf.normal_ts = safe_normalize(glm::mix(surf.normal_ts, out_unpainted_base.normal_ts, alpha),
                                                {0.0F, 0.0F, 1.0F});
            } else if (ps.mode == CharacterPaintMode::scar) {
                surf.albedo = glm::mix(surf.albedo, glm::vec3(0.45F, 0.16F, 0.14F), alpha * 0.85F);
                const glm::vec3 delta = safe_normalize(
                    glm::vec3((u_img - pu) * 18.0F, (v_img - ps.uv.y) * 18.0F, 1.0F), {0.0F, 0.0F, 1.0F});
                surf.normal_ts = safe_normalize(glm::mix(surf.normal_ts, delta, alpha), {0.0F, 0.0F, 1.0F});
                surf.roughness = glm::mix(surf.roughness, 0.36F, alpha);
            } else if (ps.mode == CharacterPaintMode::metallic_accent) {
                surf.albedo = glm::mix(surf.albedo, p_lin, alpha);
                surf.metalness = glm::mix(surf.metalness, 0.92F, alpha);
                surf.roughness = glm::mix(surf.roughness, 0.22F, alpha);
            } else {
                surf.albedo = glm::mix(surf.albedo, p_lin, alpha);
            }
        }
    }
}

glm::vec4 sample_map(const WardrobeModelTexture& map, glm::vec2 uv) {
    const auto p = glm::clamp(uv * float(map.size) - .5F, glm::vec2(0), glm::vec2(float(map.size - 1)));
    const auto x = static_cast<unsigned>(p.x), y = static_cast<unsigned>(p.y);
    const auto at = [&](unsigned i, unsigned j) {
        const auto& c = map.pixels[std::min(j, map.size - 1) * map.size + std::min(i, map.size - 1)];
        return glm::vec4(c[0], c[1], c[2], c[3]) / 255.F;
    };
    return glm::mix(glm::mix(at(x, y), at(x + 1, y), p.x - x),
                    glm::mix(at(x, y + 1), at(x + 1, y + 1), p.x - x), p.y - y);
}

} // namespace

PbrMaterial make_wardrobe_preset_material(const OutfitMaterialPreset preset,
                                          const glm::vec3& color) noexcept {
    PbrMaterial m{};
    m.base_color = glm::vec4(color, 1.0F);
    m.model = MaterialModel::standard;
    m.ambient_occlusion = 1.0F;
    m.subsurface_profile = SubsurfaceProfile::none;
    m.subsurface_strength = 0.0F;

    switch (preset) {
    case OutfitMaterialPreset::cloth_linen:
        m.metallic = 0.0F;
        m.roughness = 0.86F;
        m.ior = 1.32F;
        break;
    case OutfitMaterialPreset::leather:
        m.metallic = 0.0F;
        m.roughness = 0.74F;
        m.ior = 1.38F;
        break;
    case OutfitMaterialPreset::denim:
        m.metallic = 0.0F;
        m.roughness = 0.88F;
        m.ior = 1.32F;
        break;
    case OutfitMaterialPreset::tactical_weave:
        m.metallic = 0.0F;
        m.roughness = 0.87F;
        m.ior = 1.32F;
        break;
    case OutfitMaterialPreset::brushed_steel:
        m.metallic = 0.91F;
        m.roughness = 0.30F;
        m.ior = 1.50F;
        break;
    case OutfitMaterialPreset::gilded_plate:
        m.metallic = 0.93F;
        m.roughness = 0.25F;
        m.ior = 1.50F;
        break;
    }

    return sanitize_pbr_material(m);
}

BakedPbrTextureSet bake_character_wardrobe_textures(const CharacterPackage& pkg,
                                                    const CharacterMeshBuildResult&,
                                                    const CharacterSubmeshBuild& submesh,
                                                    const std::uint32_t texture_resolution) {
    const unsigned res = std::clamp(texture_resolution, 64U, 2048U);
    BakedPbrTextureSet out{};
    out.slot_name = submesh.name;
    out.target = submesh.paint_target;
    out.width = out.height = res;
    const std::size_t bytes = std::size_t(res) * res * 4;
    out.base_color_rgba.resize(bytes, 255);
    out.normal_rgba.resize(bytes, 255);
    out.metallic_roughness_rgba.resize(bytes, 255);
    for (std::size_t i = 0; i < bytes; i += 4) {
        out.normal_rgba[i] = out.normal_rgba[i + 1] = 128;
        out.metallic_roughness_rgba[i + 2] = 0;
    }
    const auto& w = pkg.wardrobe;
    for (const auto& patch : submesh.garment_patches) {
        const auto map = wardrobe_model_texture(patch.model);
        const bool primary = submesh.paint_target == CharacterPaintTarget::outfit_primary;
        auto color = primary ? w.primary_color : w.secondary_color;
        auto preset = primary ? w.primary_material : w.secondary_material;
        using M = WardrobeModel;
        switch (patch.model) {
        case M::bra:
        case M::briefs:
        case M::boxers:
            preset = OutfitMaterialPreset::cloth_linen;
            color = glm::mix(glm::vec3(.18F, .19F, .21F), color, .35F);
            break;
        case M::boots:
        case M::combat_boots:
        case M::sneakers:
        case M::greave_boots:
            color = w.footwear_color;
            preset = patch.model == M::sneakers       ? OutfitMaterialPreset::cloth_linen
                     : patch.model == M::greave_boots ? OutfitMaterialPreset::brushed_steel
                                                      : OutfitMaterialPreset::leather;
            break;
        case M::armor_liner:
            color = w.secondary_color;
            [[fallthrough]];
        case M::leggings:
            color *= .74F;
            preset = OutfitMaterialPreset::tactical_weave;
            break;
        case M::undershirt:
            color = glm::mix(w.secondary_color, glm::vec3(.40F), .36F);
            preset = OutfitMaterialPreset::cloth_linen;
            break;
        case M::belt:
        case M::gloves:
            preset = OutfitMaterialPreset::leather;
            break;
        case M::buckle:
        case M::pauldrons:
            color = w.accent_color;
            preset = OutfitMaterialPreset::brushed_steel;
            break;
        default:
            break;
        }
        const auto mat = make_wardrobe_preset_material(preset, color);
        const glm::vec2 gutter = patch.size * (.008F / .984F);
        const glm::vec2 lo = patch.origin - gutter, hi = patch.origin + patch.size + gutter;
        const auto bound = [res](float v) {
            return unsigned(std::clamp(std::round(v * res), 0.F, float(res)));
        };
        for (unsigned y = bound(1 - hi.y); y < bound(1 - lo.y); ++y) {
            for (unsigned x = bound(lo.x); x < bound(hi.x); ++x) {
                const float u = (x + .5F) / res, v = (y + .5F) / res;
                const glm::vec4 tex = sample_map(map, (glm::vec2(u, 1 - v) - patch.origin) / patch.size);
                SurfaceMaterialSample s;
                const float shade = tex.r * 2.F;
                const float wear = w.wear_and_tear * std::clamp(.18F + .6F * std::abs(shade - 1.F), 0.F, 1.F);
                s.albedo = srgb_to_linear_vec3(glm::clamp(color * shade + wear * .09F, 0.F, 1.F));
                s.roughness = std::clamp(mat.roughness + .10F * wear + .035F * (1.F - shade),
                                         minimum_pbr_roughness, 1.F);
                s.metalness = mat.metallic;
                const float strength = pkg.body.detail_tier == CharacterDetailTier::low ? .32F : .72F;
                const auto xy = (glm::vec2(tex.g, tex.b) * 2.F - 1.F) * strength;
                s.normal_ts =
                    safe_normalize({xy, std::sqrt(std::max(.01F, 1.F - glm::dot(xy, xy)))}, {0, 0, 1});
                s.micro_ao = tex.a;
                if (!pkg.paint_strokes.empty())
                    paint(pkg, submesh, u, v, s);
                const std::size_t off = (std::size_t(y) * res + x) * 4;
                for (int k = 0; k < 3; ++k) {
                    out.base_color_rgba[off + k] = float_to_unorm8(linear_to_srgb_channel(s.albedo[k]));
                    out.normal_rgba[off + k] = float_to_unorm8(s.normal_ts[k] * .5F + .5F);
                }
                out.metallic_roughness_rgba[off] = float_to_unorm8(s.micro_ao);
                out.metallic_roughness_rgba[off + 1] = float_to_unorm8(s.roughness);
                out.metallic_roughness_rgba[off + 2] = float_to_unorm8(s.metalness);
            }
        }
    }
    return out;
}
} // namespace vcr
