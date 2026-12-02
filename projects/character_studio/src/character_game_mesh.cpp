#include "character_game_mesh.hpp"
#include "character_blender_hair.hpp"

#include <glm/glm.hpp>
#include <meshoptimizer.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace vcr {
namespace {
constexpr unsigned columns = 32, rows = 16;
// Padding belongs to the tile so its neighbours cannot bleed into a close-up.
constexpr float inset = .07F;

glm::vec3 vector3(const std::array<float, 3>& a) { return {a[0], a[1], a[2]}; }
glm::vec3 unit(glm::vec3 v, glm::vec3 fallback) {
    const float length2 = glm::dot(v, v);
    return length2 > 1.e-12F ? v / std::sqrt(length2) : fallback;
}
unsigned mix_bits(unsigned n) {
    n ^= n >> 16;
    n *= 0x7feb352dU;
    n ^= n >> 15;
    n *= 0x846ca68bU;
    return n ^ (n >> 16);
}

// Keep all 512 painted clumps (including brows, lashes and beard). Each tile
// carries the original root-to-tip pigment, roughness and volumetric occlusion.
void make_card_atlas(BakedPbrTextureSet& texture) {
    const auto source = std::move(texture);
    texture.slot_name = source.slot_name;
    texture.target = source.target;
    const unsigned tile = std::clamp(source.height / 16U, 32U, 64U);
    texture.width = columns * tile;
    const unsigned tile_height = tile * 2U;
    texture.height = rows * tile_height;
    const auto bytes = static_cast<std::size_t>(texture.width) * texture.height * 4U;
    texture.base_color_rgba.resize(bytes);
    texture.normal_rgba.resize(bytes);
    texture.metallic_roughness_rgba.resize(bytes);
    struct Fiber {
        float u, bend, phase, start, end, radius, pigment;
    };
    struct Sample {
        float coverage{}, weight{}, pigment{}, slope{};
    };
    const auto byte = [](float v) { return static_cast<std::uint8_t>(std::lround(std::clamp(v, 0.F, 255.F))); };
    for (unsigned clump = 0; clump < columns * rows; ++clump) {
        unsigned seed = mix_bits(clump + 97U);
        const auto random = [&]() {
            seed = mix_bits(seed + 0x9e3779b9U);
            return static_cast<float>(seed >> 8) * (1.F / 16777216.F);
        };
        // A tile is a set of overlapping fibers. Each one has its own root,
        // tip, pigment and curvature; empty texels between them stay transparent.
        std::array<Fiber, 48> fibers{};
        const auto count = clump % 5U == 0U ? 26U : 48U;
        const float comb = random() * 6.283185F;
        for (unsigned i = 0; i < count; ++i) {
            const float u = (i + .2F + .6F * random()) / count;
            const float edge = std::abs(2.F * u - 1.F);
            fibers[i] = {u, .025F + .055F * random(), random() * 6.283185F,
                -.12F + .18F * random() + .11F * edge * edge,
                .84F + .15F * random() - .23F * edge * edge,
                .50F + .35F * random(), .76F + .47F * random()};
        }
        const unsigned sx = (2 * clump + 1) * source.width / (2 * columns * rows);
        for (unsigned y = 0; y < tile_height; ++y) {
            const float v = ((y + .5F) / tile_height - inset) / (1.F - 2.F * inset);
            const auto sy = static_cast<unsigned>(std::clamp(v, 0.F, 1.F) * (source.height - 1));
            const auto from = (static_cast<std::size_t>(sy) * source.width + sx) * 4;
            std::array<Sample, 64> line{};
            for (unsigned i = 0; i < count; ++i) {
                const auto& f = fibers[i];
                if (v < f.start || v > f.end) continue;
                const float t = (v - f.start) / (f.end - f.start);
                const float wave = std::sin(4.5F * t + f.phase);
                const float fan = std::sin(3.141593F * t);
                const float bundle = std::sin(3.F * t + comb + 8.F * f.u);
                const float u = f.u + fan * (f.bend * wave + .055F * bundle);
                const float x = (inset + (1.F - 2.F * inset) * u) * tile - .5F;
                const float radius = f.radius * (tile / 64.F) *
                    glm::mix(.22F, 1.F, glm::smoothstep(0.F, .09F, t)) *
                    (1.F - .87F * glm::smoothstep(.64F, 1.F, t));
                for (int ix = std::max(0, static_cast<int>(std::floor(x - radius - .5F)));
                     ix <= std::min(static_cast<int>(tile) - 1, static_cast<int>(std::ceil(x + radius + .5F))); ++ix) {
                    const float offset = static_cast<float>(ix) - x;
                    const float area = std::max(0.F, std::min(.5F, radius - offset) - std::max(-.5F, -radius - offset));
                    auto& pixel = line[ix];
                    pixel.coverage += (1.F - pixel.coverage) * area;
                    pixel.weight += area;
                    pixel.pigment += f.pigment * area;
                    pixel.slope += area * glm::clamp(offset / std::max(radius, .01F), -1.F, 1.F);
                }
            }
            for (unsigned x = 0; x < tile; ++x) {
                const auto& p = line[x];
                const auto px = (clump % columns) * tile + x;
                const auto py = (clump / columns) * tile_height + y;
                const auto to = (static_cast<std::size_t>(py) * texture.width + px) * 4;
                const float inverse = 1.F / std::max(p.weight, .001F);
                const float u = (x + .5F) / tile;
                const float ridge = std::sin(14.F * u + 1.1F * std::sin(v * 3.5F + comb));
                const float pigment = (p.weight ? p.pigment * inverse : 1.F) * (1.F + .13F * ridge);
                for (unsigned k = 0; k < 3; ++k)
                    texture.base_color_rgba[to + k] = byte(source.base_color_rgba[from + k] * pigment);
                // Dense inner locks also contain unresolved fibers. Keep their
                // optical depth in the middle without filling the feathered edges.
                const float core = count > 26U ? .63F * glm::smoothstep(.09F, .33F, std::min(u, 1.F-u)) *
                    glm::smoothstep(.05F, .20F, v) * (1.F - glm::smoothstep(.55F, .85F, v)) : 0.F;
                texture.base_color_rgba[to + 3] = byte(255.F * (p.coverage + (1.F - p.coverage) * core));
                const auto n = glm::normalize(glm::vec3(.12F * std::cos(3.5F * v + comb),
                    .23F * ridge + .24F * p.slope * inverse, 1.F));
                for (unsigned k = 0; k < 3; ++k)
                    texture.normal_rgba[to + k] = byte(127.5F * (n[k] + 1.F));
                texture.normal_rgba[to + 3] = 255;
                std::copy_n(source.metallic_roughness_rgba.data() + from, 4, texture.metallic_roughness_rgba.data() + to);
                texture.metallic_roughness_rgba[to + 1] = byte(source.metallic_roughness_rgba[from + 1] *
                    (1.F + .16F * ridge));
            }
        }
    }
}

struct Strand {
    std::size_t first, segments;
    unsigned clump, region, first_point;
    float edge_weight;
};

// Project the actual follicles onto the painted skin, including the back of the
// head. Sampling the original triangles also handles asymmetric parts and hats.
void bake_scalp(const CharacterMeshBuildResult& mesh, BakedPbrTextureSet& skin,
                const BakedPbrTextureSet& pigment) {
    const auto hair = std::ranges::find(mesh.submeshes, std::string("hair"), &CharacterSubmeshBuild::name);
    const auto body = std::ranges::find(mesh.submeshes, std::string("skin"), &CharacterSubmeshBuild::name);
    if (hair == mesh.submeshes.end() || body == mesh.submeshes.end())
        return;
    std::vector<glm::vec3> roots;
    roots.reserve(mesh.groom.curves.size());
    for (const auto& curve : mesh.groom.curves) {
        if (curve.clump < 360U)
            roots.push_back(mesh.groom.points[curve.first_point]);
    }
    if (roots.empty())
        return;
    glm::vec3 lo = roots.front(), hi = lo;
    for (auto p : roots) {
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    }
    constexpr int n = 80;
    const auto size = hi - lo;
    const float step = std::max({size.x, size.y, size.z, .10F}) / (n - 6);
    lo -= 3.F * step;
    hi += 3.F * step;
    std::vector<float> density(n * n * n, 0.F);
    const auto offset = [](glm::ivec3 p) { return (p.z * n + p.y) * n + p.x; };
    for (const auto p : roots) {
        const auto c = glm::ivec3(glm::round((p - lo) / step));
        for (int z = -2; z <= 2; ++z)
            for (int y = -2; y <= 2; ++y)
                for (int x = -2; x <= 2; ++x)
                    density[offset(c + glm::ivec3(x, y, z))] +=
                        .32F * std::exp(-.70F * static_cast<float>(x * x + y * y + z * z));
    }
    const glm::vec2 dimensions{skin.width, skin.height};
    const auto uv = [&](const CookedModelVertex& v) {
        return glm::vec2(v.texcoord[0], 1.F - v.texcoord[1]) * dimensions - .5F;
    };
    const auto cross = [](glm::vec2 a, glm::vec2 b) { return a.x * b.y - a.y * b.x; };
    glm::vec3 root_color{};
    const unsigned samples = std::min(pigment.width, 360U * pigment.width / 512U);
    for (unsigned x = 0; x < samples; ++x)
        for (unsigned k = 0; k < 3; ++k)
            root_color[k] += pigment.base_color_rgba[4 * x + k];
    root_color *= .92F / static_cast<float>(std::max(1U, samples));
    for (unsigned i = body->first_index; i < body->first_index + body->index_count; i += 3) {
        const auto& a = mesh.vertices[mesh.indices[i]];
        const auto& b = mesh.vertices[mesh.indices[i + 1]];
        const auto& c = mesh.vertices[mesh.indices[i + 2]];
        const auto p = vector3(a.position), q = vector3(b.position), r = vector3(c.position);
        if (glm::any(glm::lessThan(glm::max(p, glm::max(q, r)), lo)) ||
            glm::any(glm::greaterThan(glm::min(p, glm::min(q, r)), hi)))
            continue;
        const auto u = uv(a), v = uv(b), w = uv(c);
        const auto area = cross(v - u, w - u);
        if (std::abs(area) < 1.e-7F)
            continue;
        const auto first = glm::max(glm::ivec2(0), glm::ivec2(glm::ceil(glm::min(u, glm::min(v, w)))));
        const auto last =
            glm::min(glm::ivec2(dimensions) - 1, glm::ivec2(glm::floor(glm::max(u, glm::max(v, w)))));
        for (int y = first.y; y <= last.y; ++y)
            for (int x = first.x; x <= last.x; ++x) {
                const auto delta = glm::vec2(x, y) - u;
                const float s = cross(delta, w - u) / area, t = cross(v - u, delta) / area;
                if (s < 0 || t < 0 || s + t > 1)
                    continue;
                const auto grid = (p + s * (q - p) + t * (r - p) - lo) / step;
                const auto cell = glm::ivec3(glm::floor(grid));
                if (glm::any(glm::lessThan(cell, glm::ivec3(0))) ||
                    glm::any(glm::greaterThanEqual(cell, glm::ivec3(n - 1))))
                    continue;
                const auto f = glm::fract(grid);
                float value = 0.F;
                for (int dz = 0; dz < 2; ++dz)
                    for (int dy = 0; dy < 2; ++dy)
                        for (int dx = 0; dx < 2; ++dx)
                            value += density[offset(cell + glm::ivec3(dx, dy, dz))] * (dx ? f.x : 1 - f.x) *
                                     (dy ? f.y : 1 - f.y) * (dz ? f.z : 1 - f.z);
                const auto pixel = 4 * (static_cast<std::size_t>(y) * skin.width + x);
                const float coverage = 1.F - std::exp(-value);
                for (unsigned k = 0; k < 3; ++k)
                    skin.base_color_rgba[pixel + k] = static_cast<std::uint8_t>(std::round(glm::mix(
                        static_cast<float>(skin.base_color_rgba[pixel + k]), root_color[k], coverage)));
            }
    }
}

void append_locks(CharacterMeshBuildResult& out, const CharacterMeshBuildResult& src,
                  std::span<const unsigned> indices, CharacterDetailTier tier,
                  std::vector<unsigned>& facial, std::vector<unsigned>& details) {
    std::vector<Strand> strands;
    std::array<unsigned, 2> counts{}, seen{};
    std::size_t first = 0;
    for (const auto& curve : src.groom.curves) {
        const std::size_t length = curve.point_count - 1U;
        const auto clump = curve.clump;
        const auto end = first + length * 6U;
        // Brows and lashes are already short. Their subpixel coverage requires
        // the original tapered fibers on close-ups, with their own coarse LODs.
        if (clump >= 360 && clump < 456) {
            facial.insert(facial.end(), indices.begin() + first, indices.begin() + end);
            first = end;
            continue;
        }
        // The scalp bake already integrates the short undercoat. Inflating its
        // two-segment fibers into cards puts rectangular flakes on the crown.
        if (clump < 360 && (length <= 2 || !src.fitted_hair.indices.empty())) {
            first = end;
            continue;
        }
        const unsigned region = clump >= 456 ? 1U : 0U;
        strands.push_back({first, length, clump, region, curve.first_point, curve.edge_weight});
        first = end;
        ++counts[region];
    }
    const float quality = tier == CharacterDetailTier::high     ? 1.F
                          : tier == CharacterDetailTier::medium ? .65F
                                                                : .32F;
    constexpr std::array<unsigned, 2> budgets{760, 440}; // scalp, beard
    for (const auto& strand : strands) {
        const auto region = strand.region;
        const auto keep = std::min(counts[region], static_cast<unsigned>(budgets[region] * quality));
        const auto ordinal = seen[region]++;
        // Exactly one representative of each evenly sized block, including the
        // sparse facial regions. A hashed offset avoids comb-like repeated gaps.
        const auto block = static_cast<unsigned>(static_cast<std::uint64_t>(ordinal) * keep / counts[region]);
        const auto begin = (block * counts[region] + keep - 1) / keep;
        const auto end = ((block + 1) * counts[region] + keep - 1) / keep;
        const bool primary = ordinal == begin + mix_bits(block + region * 7919U) % (end - begin);
        // A few narrow outer fibers give the contour and part a soft edge in
        // portraits. They have their own visibility range and share the atlas.
        const bool detail = !primary && region == 0 && tier == CharacterDetailTier::high &&
            (strand.edge_weight > .4F || block % 6U == 0U) &&
            ordinal == begin + (mix_bits(block + 519U) % (end - begin));
        if (!primary && !detail)
            continue;
        auto& target_indices = detail ? details : out.indices;
        const float widen =
            std::min(region == 0 ? 13.F : 5.F,
                     1.F + 2.65F * (std::sqrt(static_cast<float>(counts[region]) / keep) - 1.F));
        const auto base = static_cast<unsigned>(out.vertices.size());
        glm::vec3 old_side{};
        // Piecewise-linear guides have redundant samples on straight locks.
        // Always preserve both ends and bends that deviate visibly from a chord.
        glm::vec3 previous_center{};
        unsigned pairs = 0;
        for (std::size_t j = 0; j <= strand.segments; ++j) {
            const bool tip = j == strand.segments;
            const auto q = strand.first + 6 * (tip ? j - 1 : j);
            const unsigned a = indices[q + (tip ? 2 : 0)], b = indices[q + (tip ? 5 : 1)];
            const auto& left = src.vertices[a];
            const auto& right = src.vertices[b];
            const auto delta = vector3(right.position) - vector3(left.position);
            auto center = src.groom.points[strand.first_point + j];
            if (j && !tip && (j % 2U == 1U)) {
                const auto next = src.groom.points[strand.first_point + j + 1];
                const auto chord = next - previous_center;
                const float t = glm::clamp(glm::dot(center - previous_center, chord) /
                    std::max(glm::dot(chord, chord), 1.e-12F), 0.F, 1.F);
                if (glm::distance(previous_center + t * chord, center) < .00068F)
                    continue;
            }
            previous_center = center;
            if (tip && region == 0) {
                const auto previous = src.groom.points[strand.first_point + j - 1];
                const float trim = static_cast<float>(mix_bits(ordinal) & 255U) / 255.F;
                center = glm::mix(center, previous, .32F * trim);
            }
            auto normal = unit(vector3(left.normal) + vector3(right.normal), vector3(left.normal));
            if (region == 0) {
                auto offset = center - src.groom.scalp_center;
                offset.y = std::max(offset.y, 0.F);
                const auto envelope = unit(offset / (src.groom.scalp_radii * src.groom.scalp_radii), normal);
                normal = unit(glm::mix(normal, envelope, .66F), normal);
            }
            const glm::vec3 tangent{left.tangent[0], left.tangent[1], left.tangent[2]};
            auto side = unit(glm::cross(normal, tangent), unit(delta, {1, 0, 0}));
            if (glm::dot(side, j ? old_side : delta) < 0.F)
                side = -side;
            old_side = side;
            const float t = static_cast<float>(j) / static_cast<float>(strand.segments);
            // Feather the broad ends at the scalp. The painted roots underneath
            // carry coverage while each lock opens along its direction of growth.
            const float root_taper = region == 0 ? glm::mix(.16F, 1.F, glm::smoothstep(0.F, .23F, t)) : 1.F;
            const float edge_taper = region == 0 ? glm::mix(1.F, .48F, strand.edge_weight) : 1.F;
            const float half_width = std::min(region == 0 ? .010F : .003F,
                glm::length(delta) * widen * .5F) * root_taper * edge_taper * (tip ? .33F : 1.F);
            if (detail) {
                center += normal * (.0018F * std::sin(3.141593F * t) + .0006F * t);
            }
            for (unsigned k = 0; k < 2; ++k) {
                auto vertex = k ? right : left;
                const float sign = k ? 1.F : -1.F;
                const auto p = center + sign * (detail ? .00045F * (1.F - .88F * t) : half_width) * side;
                const auto n = unit(normal + sign * .045F * side, normal);
                vertex.position = {p.x, p.y, p.z};
                vertex.normal = {n.x, n.y, n.z};
                vertex.texcoord = {(strand.clump % columns + (detail ? .38F + .18F * k : inset + k * (1.F - 2.F * inset))) / columns,
                                   1.F - (strand.clump / columns + inset +
                                          (1.F - vertex.texcoord[1]) * (1.F - 2.F * inset)) /
                                             rows};
                out.vertices.push_back(vertex);
                out.skin_vertices.push_back(src.skin_vertices[k ? b : a]);
                out.vertex_paint_targets.push_back(static_cast<std::uint8_t>(CharacterPaintTarget::hair));
            }
            if (pairs++) {
                const auto p = base + (pairs - 2U) * 2U;
                target_indices.insert(target_indices.end(), {p, p + 1, p + 2, p + 2, p + 1, p + 3});
            }
        }
    }
}
} // namespace

glm::vec2 hair_card_paint_uv(glm::vec2 uv) noexcept {
    const auto tile = glm::clamp(glm::ivec2(uv * glm::vec2(columns, rows)), {0, 0}, {columns - 1, rows - 1});
    return {(tile.y * columns + tile.x + .5F) / (columns * rows),
            std::clamp((uv.y * rows - tile.y - inset) / (1.F - 2.F * inset), 0.F, 1.F)};
}

void prepare_character_game_mesh(CharacterMeshBuildResult& mesh, std::vector<BakedPbrTextureSet>& textures,
                                 CharacterDetailTier tier) {
    const auto skin = std::ranges::find(textures, std::string("skin"), &BakedPbrTextureSet::slot_name);
    const auto hair = std::ranges::find(textures, std::string("hair"), &BakedPbrTextureSet::slot_name);
    if (skin != textures.end() && hair != textures.end() && mesh.fitted_hair.indices.empty())
        bake_scalp(mesh, *skin, *hair);
    CharacterMeshBuildResult out;
    out.bounds_min = mesh.bounds_min;
    out.bounds_max = mesh.bounds_max;
    out.skeleton = std::move(mesh.skeleton);
    constexpr unsigned missing = std::numeric_limits<unsigned>::max();
    std::vector<unsigned> remap(mesh.vertices.size(), missing);
    std::vector<unsigned> reduced;
    std::vector<unsigned> facial, details;
    std::optional<CharacterSubmeshBuild> facial_part;
    const auto append_original = [&](std::span<const unsigned> section) {
        for (const auto i : section) {
            if (remap[i] == missing) {
                remap[i] = static_cast<unsigned>(out.vertices.size());
                out.vertices.push_back(mesh.vertices[i]);
                out.skin_vertices.push_back(mesh.skin_vertices[i]);
                out.vertex_paint_targets.push_back(mesh.vertex_paint_targets[i]);
            }
            out.indices.push_back(remap[i]);
        }
    };
    for (auto& part : mesh.submeshes) {
        std::span<const unsigned> section =
            std::span(mesh.indices).subspan(part.first_index, part.index_count);
        part.first_index = static_cast<unsigned>(out.indices.size());
        if (part.material.model == MaterialModel::strand_hair && mesh.groom.curves.empty()) {
            append_original(section);
        } else if (part.material.model == MaterialModel::strand_hair) {
            append_locks(out, mesh, section, tier, facial, details);
            if (out.indices.size() == part.first_index) {
                append_original(facial);
                facial.clear();
            } else if (hair != textures.end()) {
                if (!facial.empty())
                    facial_part = part;
            }
        } else {
            // Preserve seams and skinning at articulations. Optimize against
            // normals and texture coordinates of the actual sculpted surface.
            const unsigned skin_budget = tier == CharacterDetailTier::high     ? 54000U
                                         : tier == CharacterDetailTier::medium ? 32000U
                                                                               : 14000U;
            const unsigned budget = part.name == "skin"          ? skin_budget
                                    : part.name == "inner_mouth" ? 3200U
                                                                 : 24000U;
            if (section.size() > 3U * budget) {
                std::vector<unsigned char> locked(mesh.vertices.size());
                const auto joint = [&](unsigned i) {
                    const auto& s = mesh.skin_vertices[i];
                    return s.joints[std::max_element(s.weights.begin(), s.weights.end()) - s.weights.begin()];
                };
                for (std::size_t i = 0; i < section.size(); i += 3)
                    for (unsigned k = 0; k < 3; ++k) {
                        const auto a = section[i + k], b = section[i + (k + 1) % 3];
                        if (joint(a) != joint(b))
                            locked[a] = locked[b] = 1;
                    }
                constexpr std::array weights{.18F, .18F, .18F, 1.F, 1.F};
                reduced.resize(section.size());
                const auto count = meshopt_simplifyWithAttributes(
                    reduced.data(), section.data(), section.size(), mesh.vertices.front().position.data(),
                    mesh.vertices.size(), sizeof(CookedModelVertex), mesh.vertices.front().normal.data(),
                    sizeof(CookedModelVertex), weights.data(), weights.size(), locked.data(), budget * 3,
                    .02F, meshopt_SimplifyLockBorder | meshopt_SimplifySparse, nullptr);
                section = std::span(reduced).first(count);
            }
            append_original(section);
        }
        part.index_count = static_cast<unsigned>(out.indices.size()) - part.first_index;
        part.garment_patches.clear(); // Authoring index ranges have already been baked.
    }
    out.submeshes = std::move(mesh.submeshes);
    if (facial_part) {
        facial_part->name = "facial_hair";
        facial_part->material_index = static_cast<unsigned>(out.submeshes.size());
        facial_part->first_index = static_cast<unsigned>(out.indices.size());
        facial_part->index_count = static_cast<unsigned>(facial.size());
        append_original(facial);
        out.submeshes.push_back(std::move(*facial_part));
    }
    if (!details.empty()) {
        auto detail = *std::ranges::find(out.submeshes, std::string("hair"), &CharacterSubmeshBuild::name);
        detail.name = "hair_detail";
        detail.first_index = static_cast<unsigned>(out.indices.size());
        detail.index_count = static_cast<unsigned>(details.size());
        out.indices.insert(out.indices.end(), details.begin(), details.end());
        out.submeshes.push_back(std::move(detail));
    }
    auto fitted = std::move(mesh.fitted_hair);
    mesh = std::move(out);
    if (hair == textures.end()) return;
    const auto locks = std::ranges::find(mesh.submeshes, std::string("hair"), &CharacterSubmeshBuild::name);
    if (locks == mesh.submeshes.end() || !locks->index_count) return;
    auto style = *locks;
    BakedPbrTextureSet atlas;
    if (!fitted.indices.empty()) {
        const unsigned limit = tier == CharacterDetailTier::high ? 2048U : tier == CharacterDetailTier::medium ? 1024U : 512U;
        atlas = bake_blender_hair_texture(fitted, *hair, skin == textures.end() ? limit : std::min(limit, skin->width));
    }
    if (mesh.vertices[mesh.indices[locks->first_index]].texcoord[0] < 1.F) {
        if (facial_part) {
            auto facial_texture = *hair;
            facial_texture.slot_name = "facial_hair";
            make_card_atlas(*hair);
            textures.push_back(std::move(facial_texture));
        } else {
            make_card_atlas(*hair);
        }
    }
    if (fitted.indices.empty()) return;
    const auto vertex_base = static_cast<unsigned>(mesh.vertices.size());
    style.name = "hairstyle";
    style.material_index = static_cast<unsigned>(mesh.submeshes.size());
    style.first_index = static_cast<unsigned>(mesh.indices.size());
    style.index_count = fitted.primary_count;
    for (const auto& v : fitted.vertices) {
        const auto pos = vector3(v.position);
        mesh.bounds_min = glm::min(mesh.bounds_min, pos);
        mesh.bounds_max = glm::max(mesh.bounds_max, pos);
    }
    mesh.vertices.insert(mesh.vertices.end(), fitted.vertices.begin(), fitted.vertices.end());
    mesh.skin_vertices.insert(mesh.skin_vertices.end(), fitted.skin.begin(), fitted.skin.end());
    mesh.vertex_paint_targets.resize(mesh.vertices.size(), static_cast<std::uint8_t>(CharacterPaintTarget::hair));
    for (const auto i : fitted.indices) mesh.indices.push_back(vertex_base + i);
    mesh.submeshes.push_back(style);
    textures.push_back(std::move(atlas));
    if (fitted.indices.size() > fitted.primary_count) {
        style.name = "hair_detail";
        style.first_index += fitted.primary_count;
        style.index_count = static_cast<unsigned>(fitted.indices.size()) - fitted.primary_count;
        mesh.submeshes.push_back(std::move(style));
    }
}
} // namespace vcr
