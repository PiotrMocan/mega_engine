#include "character_wardrobe.hpp"
#include "runtime_assets.hpp"

#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <mutex>
#include <stdexcept>
#include <string>

namespace vcr {
namespace {
using Model = WardrobeModel;
using Zone = GarmentZoneId;
constexpr std::array names{"tunic",        "jacket",    "coat",   "cuirass", "hoodie",    "jeans",
                           "cargo",        "leg_armor", "skirt",  "shorts",  "boots",     "combat_boots",
                           "greave_boots", "sneakers",  "bra",    "briefs",  "boxers",    "hood",
                           "cape",         "belt",      "buckle", "gloves",  "pauldrons", "undershirt", "leggings", "armor_liner"};
constexpr std::array zones{
    Zone::torso_main,       Zone::torso_main,   Zone::coat_skirt,     Zone::armor_plate,
    Zone::torso_main,       Zone::trouser_leg,  Zone::trouser_leg,    Zone::armor_plate,
    Zone::skirt_pleats,     Zone::trouser_leg,  Zone::boot_upper,     Zone::boot_upper,
    Zone::boot_upper,       Zone::boot_upper,   Zone::underwear_top,  Zone::underwear_bottom,
    Zone::underwear_bottom, Zone::hood_outer,   Zone::cape_cloth,     Zone::belt_strap,
    Zone::belt_buckle,      Zone::glove_dorsal, Zone::pauldron_plate, Zone::torso_main, Zone::trouser_leg, Zone::armor_undersuit};
static_assert(names.size() == static_cast<std::size_t>(Model::count) && zones.size() == names.size());
constexpr std::size_t template_vertices = 19158;

struct Binding {
    std::array<std::uint16_t, 3> anchors;
    std::uint16_t weld;
    std::array<float, 3> weights, offset;
    std::array<float, 2> uv;
};
struct AxisScale {
    std::uint16_t a, b;
    float length;
};
static_assert(sizeof(Binding) == 40 && sizeof(AxisScale) == 8);

struct Garment {
    std::array<AxisScale, 3> scales{};
    std::vector<Binding> bindings;
    std::array<std::vector<CookedSkinVertex>, 2> skins;
    std::vector<std::uint32_t> indices;
    std::array<std::vector<std::uint16_t>, 2> hidden;
    std::uint32_t resolution{}, weld_count{};
    std::vector<std::array<std::uint8_t, 4>> pixels;
};

Garment load_garment(const char* name) {
    const auto dir = executable_directory();
    if (!dir)
        throw std::runtime_error("Cannot locate Character Studio assets");
    std::ifstream file(*dir / "character_studio" / "character_templates" / "wardrobe" /
                           (std::string(name) + ".vcrgarment"),
                       std::ios::binary);
    const auto invalid = [&] {
        throw std::runtime_error(std::string("Missing or invalid wardrobe model: ") + name);
    };
    const auto read = [&](auto& values) {
        if (!file.read(reinterpret_cast<char*>(values.data()),
                       static_cast<std::streamsize>(values.size() * sizeof(values[0]))))
            invalid();
    };
    std::array<char, 8> magic{};
    std::array<std::uint32_t, 5> counts{};
    read(magic);
    read(counts);
    const auto [nv, ni, size, nm, nf] = counts;
    if (std::string_view(magic.data(), magic.size()) != "VCRGAR02" || !nv || nv > 150000 || !ni || ni % 3 ||
        ni > 600000 || (size != 256 && size != 512) || nm > template_vertices || nf > template_vertices)
        invalid();
    Garment g;
    read(g.scales);
    for (const auto& s : g.scales) {
        if (s.a >= template_vertices || s.b >= template_vertices || !std::isfinite(s.length) || s.length <= 0)
            invalid();
    }
    g.bindings.resize(nv);
    g.indices.resize(ni);
    g.hidden[0].resize(nm);
    g.hidden[1].resize(nf);
    g.resolution = size;
    g.pixels.resize(static_cast<std::size_t>(size) * size);
    read(g.bindings);
    for (auto& skin : g.skins) {
        skin.resize(nv);
        read(skin);
        for (const auto& v : skin) {
            float total = 0;
            for (int k = 0; k < 4; ++k) {
                if (v.joints[k] >= character_total_bone_count || !(v.weights[k] >= 0 && v.weights[k] <= 1))
                    invalid();
                total += v.weights[k];
            }
            if (std::abs(total - 1.F) > .001F)
                invalid();
        }
    }
    read(g.indices);
    read(g.hidden[0]);
    read(g.hidden[1]);
    read(g.pixels);
    if (file.peek() != std::ifstream::traits_type::eof())
        invalid();
    for (const Binding& v : g.bindings) {
        for (std::size_t k = 0; k < 3; ++k) {
            if (v.anchors[k] >= template_vertices || !std::isfinite(v.weights[k]) ||
                !std::isfinite(v.offset[k]))
                invalid();
        }
        for (float x : v.uv)
            if (!(x >= 0 && x <= 1))
                invalid();
        g.weld_count = std::max(g.weld_count, std::uint32_t(v.weld) + 1U);
    }
    for (auto index : g.indices)
        if (index >= nv)
            invalid();
    for (const auto& mask : g.hidden)
        for (auto index : mask)
            if (index >= template_vertices)
                invalid();
    return g;
}

const Garment& garment(Model model) {
    struct Entry {
        std::once_flag once;
        Garment value;
    };
    static std::array<Entry, names.size()> cache;
    const auto i = static_cast<std::size_t>(model);
    auto& entry = cache.at(i);
    std::call_once(entry.once, [&] { entry.value = load_garment(names[i]); });
    return entry.value;
}

glm::vec3 unit(glm::vec3 value, glm::vec3 fallback) {
    const float l2 = glm::dot(value, value);
    return l2 > 1.e-16F ? value / std::sqrt(l2) : fallback;
}

void fit_model(const CharacterWardrobeBuildInputs& in, const WardrobeModelPatch& patch,
               WardrobeSlotMesh& slot, std::vector<std::uint8_t>& hidden, float ease) {
    const Garment& g = garment(patch.model);
    const auto base = static_cast<std::uint32_t>(slot.vertices.size());
    glm::vec3 scale;
    for (int k = 0; k < 3; ++k) {
        const auto& s = g.scales[k];
        scale[k] = s.a != s.b ? std::abs(in.positions[s.a][k] - in.positions[s.b][k]) / s.length
                              : .1F * in.package.body.height_meters / 1.78F;
    }
    std::vector<glm::vec3> positions(g.bindings.size()), normals(g.weld_count, glm::vec3(0));
    for (std::size_t i = 0; i < positions.size(); ++i) {
        const auto& b = g.bindings[i];
        positions[i] = scale * glm::vec3(b.offset[0], b.offset[1], b.offset[2]);
        for (int k = 0; k < 3; ++k)
            positions[i] += in.positions[b.anchors[k]] * b.weights[k];
    }
    for (std::size_t i = 0; i < g.indices.size(); i += 3) {
        const auto a = g.indices[i], b = g.indices[i + 1], c = g.indices[i + 2];
        const auto n = glm::cross(positions[b] - positions[a], positions[c] - positions[a]);
        for (const auto k : {a, b, c})
            normals[g.bindings[k].weld] += n;
    }
    for (auto& n : normals)
        n = unit(n, {0, 1, 0});
    std::vector<float> curvature(g.weld_count), degrees(g.weld_count);
    for (std::size_t i = 0; i < g.indices.size(); i += 3) {
        for (int k = 0; k < 3; ++k) {
            const auto a = g.indices[i + k], b = g.indices[i + (k + 1) % 3];
            const auto va = g.bindings[a].weld, vb = g.bindings[b].weld;
            const glm::vec3 edge = unit(positions[b] - positions[a], {});
            curvature[va] -= glm::dot(edge, normals[va]);
            curvature[vb] += glm::dot(edge, normals[vb]);
            degrees[va]++;
            degrees[vb]++;
        }
    }
    for (std::size_t i = 0; i < positions.size(); ++i) {
        const auto& b = g.bindings[i];
        const auto n = normals[b.weld];
        const bool plate = patch.model == Model::leg_armor || patch.model == Model::cuirass ||
                           patch.model == Model::pauldrons;
        auto p = positions[i] + (ease + (plate ? .006F : 0.F)) * n;
        // Place the sole on the Studio ground plane without translating the ankle.
        if (zones[static_cast<std::size_t>(patch.model)] == Zone::boot_upper && p.y < .03F)
            p.y = std::max(0.F, p.y);
        const auto uv = patch.origin + patch.size * glm::vec2(b.uv[0], b.uv[1]);
        CookedModelVertex vertex{};
        vertex.position = {p.x, p.y, p.z};
        vertex.normal = {n.x, n.y, n.z};
        vertex.texcoord = {uv.x, uv.y};
        vertex.tangent = {1, 0, 0, 1}; // Global UV tangent pass follows assembly.
        slot.vertices.push_back(vertex);
        slot.skin_vertices.push_back(g.skins[in.package.body.gender == CharacterGender::female ? 1 : 0][i]);
        auto zone = zones[static_cast<std::size_t>(patch.model)];
        if (patch.model == Model::gloves) {
            zone = n.y > .4F ? Zone::glove_knuckle : (p.x * n.x < 0 ? Zone::glove_palm : Zone::glove_dorsal);
        }
        slot.vertex_zones.push_back(static_cast<std::uint8_t>(zone));
        const float curve = curvature[b.weld] / std::max(1.F, degrees[b.weld]);
        slot.vertex_curv.push_back(std::clamp(.5F + curve, 0.F, 1.F));
        slot.vertex_ao.push_back(1.F - std::clamp(-curve, 0.F, .45F));
    }
    for (auto i : g.indices)
        slot.indices.push_back(base + i);
    if (in.package.wardrobe.occlude_covered_body) {
        for (auto i : g.hidden[in.package.body.gender == CharacterGender::female ? 1 : 0])
            hidden[i] = 1;
    }
    slot.patches.push_back(patch);
}

void fit_slot(const CharacterWardrobeBuildInputs& in, const std::vector<Model>& models,
              WardrobeSlotMesh& slot, std::vector<std::uint8_t>& hidden, bool primary) {
    const auto& w = in.package.wardrobe;
    slot.material = make_wardrobe_preset_material(primary ? w.primary_material : w.secondary_material,
                                                  primary ? w.primary_color : w.secondary_color);
    // Fixed UV regions keep painted garments aligned when accessories are toggled.
    for (Model model : models) {
        glm::vec4 rect{0, 0, .75F, 1};
        switch (model) {
        case Model::armor_liner:
        case Model::undershirt:
            rect = {.75F, 0, 1, .6F};
            break;
        case Model::hood:
            rect = {.75F, .6F, 1, 1};
            break;
        case Model::boots:
        case Model::combat_boots:
        case Model::greave_boots:
        case Model::sneakers:
            rect = {.62F, 0, 1, .38F};
            break;
        case Model::gloves:
            rect = {.62F, .38F, .82F, .68F};
            break;
        case Model::pauldrons:
            rect = {.82F, .38F, 1, .68F};
            break;
        case Model::belt:
            rect = {0, .76F, .30F, 1};
            break;
        case Model::buckle:
            rect = {.30F, .76F, .45F, 1};
            break;
        case Model::leg_armor:
            rect = {.45F, .76F, .62F, 1};
            break;
        case Model::cape:
            rect = {.62F, .68F, 1, 1};
            break;
        default:
            if (!primary)
                rect = {0, 0, .62F, .76F};
            break;
        }
        const glm::vec2 tile{rect.z - rect.x, rect.w - rect.y};
        const auto ease = primary ? w.top_thickness - .016F : w.bottom_thickness - .014F;
        fit_model(in, {model, glm::vec2(rect) + tile * .008F, tile * .984F}, slot, hidden,
                  .002F + .4F * ease);
    }
}
} // namespace

WardrobeModelTexture wardrobe_model_texture(WardrobeModel id) {
    const auto& g = garment(id);
    return {g.resolution, g.pixels};
}

CharacterWardrobeMeshOutputs build_character_wardrobe_meshes(const CharacterWardrobeBuildInputs& in) {
    if (in.positions.size() != template_vertices)
        throw std::runtime_error("Clothing requires a matching Character Studio base mesh");
    const auto& w = in.package.wardrobe;
    std::vector<Model> top, bottom;
    switch (w.top_style) {
    case TopGarmentStyle::none:
        if (w.studio_underwear && in.package.body.gender == CharacterGender::female)
            top.push_back(Model::bra);
        break;
    case TopGarmentStyle::tunic:
        top.push_back(Model::tunic);
        break;
    case TopGarmentStyle::jacket:
        top.push_back(Model::jacket);
        break;
    case TopGarmentStyle::trench_coat:
        top = {Model::coat, Model::undershirt};
        break;
    case TopGarmentStyle::armor_cuirass:
        top = {Model::cuirass, Model::armor_liner};
        break;
    case TopGarmentStyle::hoodie:
        top.push_back(Model::hoodie);
        break;
    }
    switch (w.bottom_style) {
    case BottomGarmentStyle::none:
        if (w.studio_underwear)
            bottom.push_back(in.package.body.gender == CharacterGender::female ? Model::briefs
                                                                               : Model::boxers);
        break;
    case BottomGarmentStyle::trousers:
        bottom.push_back(Model::jeans);
        break;
    case BottomGarmentStyle::cargo_pants:
        bottom.push_back(Model::cargo);
        break;
    case BottomGarmentStyle::tactical_greaves:
        bottom = {Model::leggings, Model::leg_armor};
        break;
    case BottomGarmentStyle::skirt:
        bottom.push_back(Model::skirt);
        break;
    case BottomGarmentStyle::shorts:
        bottom.push_back(Model::shorts);
        break;
    }
    switch (w.footwear_style) {
    case FootwearStyle::barefoot:
        break;
    case FootwearStyle::boots:
        bottom.push_back(Model::boots);
        break;
    case FootwearStyle::combat_boots:
        bottom.push_back(Model::combat_boots);
        break;
    case FootwearStyle::greave_boots:
        bottom.push_back(Model::greave_boots);
        break;
    case FootwearStyle::sneakers:
        bottom.push_back(Model::sneakers);
        break;
    }
    if (w.hair_style == HairStyle::hood)
        top.push_back(Model::hood);
    if (w.has_pauldrons)
        bottom.push_back(Model::pauldrons);
    if (w.has_gloves)
        bottom.push_back(Model::gloves);
    if (w.has_cape)
        bottom.push_back(Model::cape);
    if (w.has_belt) {
        bottom.push_back(Model::belt);
        bottom.push_back(Model::buckle);
    }
    CharacterWardrobeMeshOutputs out;
    out.covered_body.resize(template_vertices);
    fit_slot(in, top, out.primary, out.covered_body, true);
    fit_slot(in, bottom, out.secondary, out.covered_body, false);
    return out;
}
} // namespace vcr
