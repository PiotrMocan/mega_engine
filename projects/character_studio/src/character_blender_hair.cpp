#include "character_blender_hair.hpp"
#include "character_hair_contact.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <string_view>

namespace vcr {
namespace {
constexpr unsigned resolution = 2048;
struct Anchor {
  std::array<std::uint32_t, 3> ids;
  std::array<float, 2> bary;
  std::array<float, 3> offset, normal, flow;
  std::array<float, 2> uv;
};
static_assert(sizeof(Anchor) == 64);
glm::vec3 xyz(const std::array<float, 3> &a) { return {a[0], a[1], a[2]}; }
std::uint8_t channel(float x) {
  return static_cast<std::uint8_t>(std::lround(std::clamp(x, 0.F, 255.F)));
}
} // namespace

CharacterFittedHair fit_blender_hair(const std::filesystem::path &library,
                                     const CharacterGroomInputs &in) {
  if (in.hair_style == HairStyle::bald || in.hair_style == HairStyle::hood)
    return {};
  const std::string style(to_token(in.hair_style));
  const char *sex = in.gender == CharacterGender::female ? "-female" : "-male";
  std::ifstream mesh(library / (style + sex + ".vcrhair"),
                     std::ios::binary | std::ios::ate);
  const auto bytes = mesh.tellg();
  mesh.seekg(0);
  std::array<char, 8> magic{};
  std::array<std::uint32_t, 3> counts{};
  if (!mesh.read(magic.data(), magic.size()) ||
      std::string_view(magic.data(), 8) != "VCRHAIR1" ||
      !mesh.read(reinterpret_cast<char *>(counts.data()), sizeof(counts)))
    return {};
  const auto [nv, ni, primary] = counts;
  if (nv == 0 || nv > 160000 || primary == 0 || primary > ni || ni > 480000 ||
      primary % 3 || ni % 3 ||
      bytes != std::streamoff(20ULL + sizeof(Anchor) * nv + 4ULL * ni))
    return {};
  std::vector<Anchor> anchors(nv);
  CharacterFittedHair out;
  out.indices.resize(ni);
  if (!mesh.read(reinterpret_cast<char *>(anchors.data()),
                 nv * sizeof(Anchor)) ||
      !mesh.read(reinterpret_cast<char *>(out.indices.data()),
                 ni * sizeof(std::uint32_t)) ||
      std::ranges::any_of(out.indices, [nv](auto i) { return i >= nv; }))
    return {};
  std::ifstream map(library / (style + ".fibers"),
                    std::ios::binary | std::ios::ate);
  constexpr std::size_t map_bytes = resolution * resolution * 2U;
  if (map.tellg() != std::streamoff(map_bytes))
    return {};
  map.seekg(0);
  out.fiber_map.resize(map_bytes);
  if (!map.read(reinterpret_cast<char *>(out.fiber_map.data()), map_bytes))
    return {};
  out.vertices.reserve(nv);
  out.skin.reserve(nv);
  out.primary_count = primary;
  out.density = in.settings.density;
  const CharacterHairContact surface(in);
  const float scale = in.head_scale;
  // Blender appends the silhouette guides after the material-bearing surfaces.
  const auto detail_begin = primary < ni ? out.indices[primary] : nv;
  for (const auto &a : anchors) {
    const auto finite = [](const auto &values) {
      return std::ranges::all_of(values,
                                 [](float x) { return std::isfinite(x); });
    };
    if (std::ranges::any_of(
            a.ids, [&](auto id) { return id >= in.body_positions.size(); }) ||
        !finite(a.bary) || !finite(a.offset) || !finite(a.normal) ||
        !finite(a.flow) || !finite(a.uv))
      return {};
    const auto base = in.body_positions[a.ids[0]];
    const auto foot = base + a.bary[0] * (in.body_positions[a.ids[1]] - base) +
                      a.bary[1] * (in.body_positions[a.ids[2]] - base);
    auto n = xyz(a.normal);
    auto p = foot + xyz(a.offset) * scale;
    const float length = std::max(0.F, in.crown_y - p.y);
    const float t = glm::smoothstep(.018F * scale, .19F * scale, length);
    // Modify the continuous volume so adjacent locks stay aligned when
    // adjusting a preset.
    p.y -= (in.settings.length - 1.F) * length * t;
    p.x += (in.settings.part - .25F) * .015F * scale * (1.F - t);
    const auto radial =
        p - glm::vec3(in.head_center.x, in.crown_y - .105F * scale,
                      in.head_center.z);
    const auto outward = radial / std::max(glm::length(radial), .0001F);
    if (glm::dot(n, outward) < 0.F)
      n = -n;
    n = glm::normalize(n + .65F * outward);
    auto comb = xyz(a.flow);
    if (in.hair_style == HairStyle::ponytail) {
      // The cap's UV islands rotate around the tie. Lighting follows one
      // continuous combing direction across their seams, then turns down along
      // the loose tail.
      const glm::vec3 tie(in.head_center.x, in.crown_y - .085F * scale,
                          in.head_center.z - .097F * scale);
      const auto towards_tie = tie - p;
      const float tail =
          glm::smoothstep(.080F * scale, .15F * scale, in.head_center.z - p.z);
      const auto direction =
          glm::mix(towards_tie, glm::vec3(0, -.12F * scale, 0), tail);
      const auto projected = direction - n * glm::dot(direction, n);
      if (glm::length(projected) > .002F * scale)
        comb = glm::normalize(projected);
    }
    auto flow = comb - n * glm::dot(n, comb);
    if (glm::length(flow) < .001F)
      flow = glm::cross(n, std::abs(n.y) < .8F ? glm::vec3(0, 1, 0)
                                               : glm::vec3(1, 0, 0));
    flow = glm::normalize(flow);
    p += n * scale *
         (.002F * (in.settings.width - 1.F) +
          .0025F * (.35F - in.settings.clumping));
    if (out.vertices.size() >= detail_begin)
      p += n * (in.settings.flyaways - .15F) * .007F * scale;
    const auto contact = surface.nearest(p, .018F * scale);
    if (contact.face != SIZE_MAX && contact.distance < .0008F * scale)
      p += contact.normal * (.0008F * scale - contact.distance);
    CookedModelVertex v{};
    v.position = {p.x, p.y, p.z};
    v.normal = {n.x, n.y, n.z};
    v.tangent = {flow.x, flow.y, flow.z, 1.F};
    v.texcoord = {std::clamp(a.uv[0], .00001F, .99999F),
                  std::clamp(a.uv[1], .00001F, .99999F)};
    out.vertices.push_back(v);
    CookedSkinVertex binding{};
    binding.joints[0] = 6;
    binding.weights = {1.F, 0.F, 0.F, 0.F};
    if (in.settings.physics && (in.hair_style == HairStyle::bob ||
                                in.hair_style == HairStyle::ponytail)) {
      const auto side = p - in.head_center;
      binding.joints[1] = static_cast<std::uint16_t>(
          in.hair_bone_start + (-side.z > std::abs(side.x) ? 2U
                                : side.x >= 0.F            ? 0U
                                                           : 1U));
      const float clearance = std::max(0.F, contact.distance - .001F * scale);
      binding.weights[1] = t * glm::smoothstep(0.F, .014F * scale, clearance);
      binding.weights[0] -= binding.weights[1];
    }
    out.skin.push_back(binding);
  }
  // Omit portrait fibers for lower detail presets.
  if (in.detail_tier != CharacterDetailTier::high ||
      in.settings.flyaways <= 0.F) {
    out.indices.resize(primary);
  }
  return out;
}

BakedPbrTextureSet bake_blender_hair_texture(const CharacterFittedHair &fitted,
                                             const BakedPbrTextureSet &pigment,
                                             unsigned size) {
  BakedPbrTextureSet out;
  out.slot_name = "hairstyle";
  out.target = CharacterPaintTarget::hair;
  size = std::clamp(size, 64U, resolution);
  std::span<const std::uint8_t> fibers = fitted.fiber_map;
  std::vector<std::uint8_t> filtered;
  if (size < resolution) {
    filtered.resize(2ULL * size * size);
    for (unsigned y = 0; y < size; ++y) {
      const auto top = y * resolution / size,
                 bottom = (y + 1) * resolution / size;
      for (unsigned x = 0; x < size; ++x) {
        const auto left = x * resolution / size,
                   right = (x + 1) * resolution / size;
        unsigned opacity = 0, weighted_pigment = 0;
        for (auto sy = top; sy < bottom; ++sy)
          for (auto sx = left; sx < right; ++sx) {
            const auto texel = 2U * (sy * resolution + sx);
            const unsigned a = fibers[texel + 1];
            opacity += a;
            weighted_pigment += a * fibers[texel];
          }
        const auto dst = 2U * (y * size + x);
        filtered[dst] =
            opacity ? channel(float(weighted_pigment) / opacity) : 124;
        filtered[dst + 1] =
            channel(float(opacity) / ((right - left) * (bottom - top)));
      }
    }
    fibers = filtered;
  }
  out.width = out.height = size;
  const auto pixels = size * size;
  out.base_color_rgba.resize(pixels * 4);
  out.normal_rgba.resize(pixels * 4);
  out.metallic_roughness_rgba.resize(pixels * 4);
  for (unsigned i = 0; i < pixels; ++i) {
    const auto x = i % size, y = i / size;
    const unsigned u = x * 360U * pigment.width / (512U * size);
    const unsigned v = y * pigment.height / size;
    const auto src = 4U * (v * pigment.width + u), dst = 4U * i;
    const auto shade = fibers[2U * i];
    const float modulation = shade / 124.F;
    for (unsigned k = 0; k < 3; ++k)
      out.base_color_rgba[dst + k] =
          channel(pigment.base_color_rgba[src + k] * modulation);
    out.base_color_rgba[dst + 3] =
        channel(fibers[2U * i + 1] *
                std::clamp(.65F + .35F * fitted.density, .5F, 1.25F));
    const auto prev = fibers[2U * (x ? i - 1 : i)];
    out.normal_rgba[dst] = channel(128.F + .22F * (float(shade) - prev));
    out.normal_rgba[dst + 1] = 128;
    out.normal_rgba[dst + 2] = out.normal_rgba[dst + 3] = 255;
    out.metallic_roughness_rgba[dst] =
        channel(158.F + .36F * pigment.metallic_roughness_rgba[src]);
    out.metallic_roughness_rgba[dst + 1] =
        channel(139.F + 17.F * (1.F - modulation));
    out.metallic_roughness_rgba[dst + 2] = 0;
    out.metallic_roughness_rgba[dst + 3] = 255;
  }
  return out;
}
} // namespace vcr
