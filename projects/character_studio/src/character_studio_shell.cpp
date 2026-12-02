#include "character_studio_shell.hpp"

#include "icon_system.hpp"
#include "png_encoder.hpp"
#include "runtime_assets.hpp"
#include "fatal.hpp"
#include "window_icon_sdl.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/trigonometric.hpp>
#include <imgui_impl_sdl3.h>
#include <imgui_internal.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <utility>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#endif

namespace vcr {
namespace {

using Json = nlohmann::json;

[[nodiscard]] std::string ascii_lower(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (const char c : text) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    return out;
}

void copy_cstr(char* dst, const std::size_t dst_size, const std::string_view src) noexcept {
    if (dst == nullptr || dst_size == 0U) {
        return;
    }
    const std::size_t n = std::min(src.size(), dst_size - 1U);
    if (n > 0U) {
        std::memcpy(dst, src.data(), n);
    }
    dst[n] = '\0';
}

[[nodiscard]] std::optional<float> parse_finite_float(const std::string_view text) {
    if (text.empty()) {
        return std::nullopt;
    }
    const std::string copy(text);
    char* end_ptr = nullptr;
    const float value = std::strtof(copy.c_str(), &end_ptr);
    if (end_ptr == nullptr || end_ptr == copy.c_str()) {
        return std::nullopt;
    }
    while (*end_ptr != '\0' && std::isspace(static_cast<unsigned char>(*end_ptr)) != 0) {
        ++end_ptr;
    }
    if (*end_ptr != '\0' || !std::isfinite(value)) {
        return std::nullopt;
    }
    return value;
}

[[nodiscard]] std::optional<glm::vec3> parse_hex_rgb(std::string_view hex) noexcept {
    if (hex.starts_with('#')) {
        hex.remove_prefix(1U);
    }
    if (hex.size() != 6U) {
        return std::nullopt;
    }
    const auto nibble = [](const char c) noexcept -> int {
        if (c >= '0' && c <= '9') {
            return c - '0';
        }
        if (c >= 'a' && c <= 'f') {
            return 10 + (c - 'a');
        }
        if (c >= 'A' && c <= 'F') {
            return 10 + (c - 'A');
        }
        return -1;
    };
    std::array<float, 3U> out{};
    for (std::size_t i = 0U; i < 3U; ++i) {
        const int hi = nibble(hex[i * 2U]);
        const int lo = nibble(hex[i * 2U + 1U]);
        if (hi < 0 || lo < 0) {
            return std::nullopt;
        }
        out[i] = static_cast<float>((hi << 4) | lo) / 255.0F;
    }
    return glm::vec3(out[0], out[1], out[2]);
}

[[nodiscard]] std::optional<FootwearStyle> parse_preview_footwear_style(
    const std::string_view token) {
    const std::string low = ascii_lower(token);
    if (const auto exact = parse_footwear_style(low)) {
        return exact;
    }
    if (low == "shoes" || low == "low_shoes") {
        return FootwearStyle::sneakers;
    }
    return std::nullopt;
}

[[nodiscard]] std::optional<HairStyle> parse_preview_hair_style(
    const std::string_view token) {
    const std::string low = ascii_lower(token);
    if (const auto exact = parse_hair_style(low)) {
        return exact;
    }
    if (low == "short_tousled" || low == "tousled") {
        return HairStyle::short_crop;
    }
    if (low == "long_wavy" || low == "wavy") {
        return HairStyle::bob;
    }
    if (low == "braided_crown" || low == "braided") {
        return HairStyle::ponytail;
    }
    return std::nullopt;
}

void apply_cli_preview_overrides(
    const CharacterStudioCliArgs& args,
    CharacterPackage& pkg) {
    if (const auto v = args.find_option("base-model")) pkg.body.base_model = *parse_character_base_model(*v);
    if (const auto v = args.find_option("detail-tier")) pkg.body.detail_tier = *parse_character_detail_tier(*v);
    if (const auto v = args.find_option("top")) {
        if (const auto s = parse_top_garment_style(ascii_lower(*v))) {
            pkg.wardrobe.top_style = *s;
        }
    }
    if (const auto v = args.find_option("bottom")) {
        if (const auto s = parse_bottom_garment_style(ascii_lower(*v))) {
            pkg.wardrobe.bottom_style = *s;
        }
    }
    if (const auto v = args.find_option("footwear")) {
        if (const auto s = parse_preview_footwear_style(*v)) {
            pkg.wardrobe.footwear_style = *s;
        }
    }
    if (const auto v = args.find_option("hair")) {
        if (const auto s = parse_preview_hair_style(*v)) {
            pkg.wardrobe.hair_style = *s;
        }
    }
    if (args.has_flag("hair-physics") || args.has_flag("no-hair-physics"))
        pkg.wardrobe.groom.physics = !args.has_flag("no-hair-physics");
    if (const auto v = args.find_option("hair-density")) {
        if (const auto value = parse_finite_float(*v)) {
            pkg.wardrobe.groom.density = *value;
        }
    }
    if (const auto v = args.find_option("hair-length")) {
        if (const auto value = parse_finite_float(*v)) {
            pkg.wardrobe.groom.length = *value;
        }
    }
    if (const auto v = args.find_option("hair-width")) {
        if (const auto value = parse_finite_float(*v)) {
            pkg.wardrobe.groom.width = *value;
        }
    }
    if (const auto v = args.find_option("hair-clumping")) {
        if (const auto value = parse_finite_float(*v)) {
            pkg.wardrobe.groom.clumping = *value;
        }
    }
    if (const auto v = args.find_option("hair-flyaways")) {
        if (const auto value = parse_finite_float(*v)) {
            pkg.wardrobe.groom.flyaways = *value;
        }
    }
    if (const auto v = args.find_option("hair-tip-color")) {
        if (const auto value = parse_hex_rgb(*v)) {
            pkg.wardrobe.groom.tip_color_srgb = *value;
        }
    }
    if (const auto v = args.find_option("hair-tip-dye")) {
        if (const auto value = parse_finite_float(*v)) {
            pkg.wardrobe.groom.tip_dye_strength = *value;
        }
    }
    if (const auto v = args.find_option("hair-tip-start")) {
        if (const auto value = parse_finite_float(*v)) {
            pkg.wardrobe.groom.tip_dye_start = *value;
        }
    }
    if (const auto v = args.find_option("hair-part")) {
        if (const auto value = parse_finite_float(*v)) {
            pkg.wardrobe.groom.part = *value;
        }
    }
    if (args.has_flag("no-hood")) {
        if (pkg.wardrobe.hair_style == HairStyle::hood) {
            pkg.wardrobe.hair_style = (pkg.body.gender == CharacterGender::female)
                ? HairStyle::bob
                : HairStyle::short_crop;
        }
    } else if (args.has_flag("hood")) {
        pkg.wardrobe.hair_style = HairStyle::hood;
    }
    if (const auto v = args.find_option("material")) {
        if (const auto m = parse_outfit_material_preset(ascii_lower(*v))) {
            pkg.wardrobe.primary_material = *m;
        }
    }
    if (const auto v = args.find_option("secondary-material")) {
        if (const auto m = parse_outfit_material_preset(ascii_lower(*v))) {
            pkg.wardrobe.secondary_material = *m;
        }
    }
    if (const auto v = args.find_option("primary-color")) {
        if (const auto rgb = parse_hex_rgb(*v)) {
            pkg.wardrobe.primary_color = *rgb;
        }
    }
    if (const auto v = args.find_option("secondary-color")) {
        if (const auto rgb = parse_hex_rgb(*v)) {
            pkg.wardrobe.secondary_color = *rgb;
        }
    }
    if (const auto v = args.find_option("accent-color")) {
        if (const auto rgb = parse_hex_rgb(*v)) {
            pkg.wardrobe.accent_color = *rgb;
        }
    }
    if (const auto v = args.find_option("footwear-color")) {
        if (const auto rgb = parse_hex_rgb(*v)) {
            pkg.wardrobe.footwear_color = *rgb;
        }
    }
    if (const auto v = args.find_option("hair-color")) {
        if (const auto rgb = parse_hex_rgb(*v)) {
            pkg.wardrobe.hair_color = *rgb;
        }
    }
    if (const auto v = args.find_option("wear")) {
        if (const auto wear = parse_finite_float(*v)) {
            pkg.wardrobe.wear_and_tear = std::clamp(*wear, 0.0F, 1.0F);
        }
    }
    if (args.has_flag("belt")) {
        pkg.wardrobe.has_belt = true;
    }
    if (args.has_flag("no-belt")) {
        pkg.wardrobe.has_belt = false;
    }
    if (args.has_flag("gloves")) {
        pkg.wardrobe.has_gloves = true;
    }
    if (args.has_flag("no-gloves")) {
        pkg.wardrobe.has_gloves = false;
    }
    if (args.has_flag("pauldrons")) {
        pkg.wardrobe.has_pauldrons = true;
    }
    if (args.has_flag("no-pauldrons")) {
        pkg.wardrobe.has_pauldrons = false;
    }
    if (args.has_flag("cape")) {
        pkg.wardrobe.has_cape = true;
    }
    if (args.has_flag("no-cape")) {
        pkg.wardrobe.has_cape = false;
    }
    if (args.has_flag("studio-underwear")) {
        pkg.wardrobe.studio_underwear = true;
    }
    if (args.has_flag("no-studio-underwear")) {
        pkg.wardrobe.studio_underwear = false;
    }
    if (args.has_flag("beard")) {
        pkg.wardrobe.has_beard = true;
    }
    if (args.has_flag("no-beard")) {
        pkg.wardrobe.has_beard = false;
    }
    if (args.has_flag("occlude-body")) {
        pkg.wardrobe.occlude_covered_body = true;
    }
    if (args.has_flag("no-occlude-body")) {
        pkg.wardrobe.occlude_covered_body = false;
    }
    sanitize_character_package(pkg);
}

[[nodiscard]] CharacterPackage make_studio_character_template(
    const std::string_view slug,
    const std::string_view display_name,
    const CharacterGender gender,
    const CharacterRole role) {
    const std::string clean_slug = sanitize_character_slug(slug);
    CharacterPackage pkg = make_default_character_package(
        clean_slug.empty() ? "hero" : clean_slug,
        display_name.empty() ? "New Character" : display_name);
    pkg.identity.role = role;
    pkg.body.gender = gender;
    if (gender == CharacterGender::female) {
        pkg.body.height_meters = 1.70F;
        pkg.body.shoulder_width = 0.44F;
        pkg.body.waist_width = 0.42F;
        pkg.body.hip_width = 0.54F;
        pkg.body.musculature = 0.34F;
        pkg.body.lip_tint = 0.52F;
        pkg.wardrobe.hair_style = HairStyle::bob;
        pkg.wardrobe.has_beard = false;
        pkg.voice.pitch_hz = 195.0F;
    } else {
        pkg.wardrobe.hair_style = HairStyle::short_crop;
    }
    sanitize_character_package(pkg);
    return pkg;
}

struct ViewportRay final {
    glm::vec3 origin{0.0F};
    glm::vec3 direction{0.0F, 0.0F, -1.0F};
};

[[nodiscard]] std::optional<ViewportRay> compute_viewport_ray(
    const ImVec2 mouse,
    const ImVec2 image_min,
    const ImVec2 image_max,
    const FlyCamera& camera,
    const float vertical_fov_degrees) noexcept {
    const float width = image_max.x - image_min.x;
    const float height = image_max.y - image_min.y;
    if (width <= 1.0F || height <= 1.0F ||
        mouse.x < image_min.x || mouse.x > image_max.x ||
        mouse.y < image_min.y || mouse.y > image_max.y) {
        return std::nullopt;
    }
    const float ndc_x = ((mouse.x - image_min.x) / width) * 2.0F - 1.0F;
    // ImGui Y is top-down while camera up is +Y.
    const float ndc_y = 1.0F - ((mouse.y - image_min.y) / height) * 2.0F;
    const float tan_half_fov = std::tan(glm::radians(vertical_fov_degrees) * 0.5F);
    const float aspect = width / height;
    const glm::vec3 dir = glm::normalize(
        camera.forward() +
        camera.right() * (ndc_x * aspect * tan_half_fov) +
        camera.up() * (ndc_y * tan_half_fov));
    return ViewportRay{camera.position(), dir};
}

[[nodiscard]] std::optional<ImVec2> project_world_to_screen(
    const glm::vec3& world_pos,
    const FlyCamera& camera,
    const float vertical_fov_degrees,
    const ImVec2 image_min,
    const ImVec2 image_max) noexcept {
    const float width = image_max.x - image_min.x;
    const float height = image_max.y - image_min.y;
    if (width <= 1.0F || height <= 1.0F) {
        return std::nullopt;
    }
    const glm::vec3 rel = world_pos - camera.position();
    const float depth = glm::dot(rel, camera.forward());
    if (depth <= 0.05F) {
        return std::nullopt;
    }
    const float tan_half_fov = std::tan(glm::radians(vertical_fov_degrees) * 0.5F);
    const float aspect = width / height;
    const float ndc_x = glm::dot(rel, camera.right()) / (depth * aspect * tan_half_fov);
    const float ndc_y = glm::dot(rel, camera.up()) / (depth * tan_half_fov);
    if (std::abs(ndc_x) > 1.25F || std::abs(ndc_y) > 1.25F) {
        return std::nullopt;
    }
    const float sx = image_min.x + (ndc_x * 0.5F + 0.5F) * width;
    const float sy = image_min.y + (0.5F - ndc_y * 0.5F) * height;
    return ImVec2{sx, sy};
}

[[nodiscard]] std::filesystem::path resolve_default_project_directory(
    const std::filesystem::path& explicit_dir) {
    if (!explicit_dir.empty()) {
        std::error_code ec;
        const std::filesystem::path abs = std::filesystem::weakly_canonical(explicit_dir, ec);
        return ec ? explicit_dir : abs;
    }
    if (const auto assets = find_runtime_asset_root(); assets && assets->project_owned) {
        return assets->project_root;
    }
    // In a source checkout the studio's own example project is editable.
    if (const auto engine = find_engine_workspace_root()) {
        const auto project = engine->parent_path() / "projects" / "character_studio";
        std::error_code ec;
        if (std::filesystem::is_directory(project / "characters", ec)) return project;
        const auto bundled = *engine / "projects" / "character_studio";
        if (std::filesystem::is_directory(bundled / "characters", ec)) return bundled;
    }
    return std::filesystem::current_path();
}

void write_mcp_response(const Json& response) {
    const std::string line = response.dump();
    std::fwrite(line.data(), 1U, line.size(), stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
}

[[nodiscard]] Json character_summary_json(
    const CharacterPackage& pkg,
    const std::filesystem::path& char_path,
    const std::filesystem::path& project_dir,
    const CharacterMeshBuildResult& mesh,
    const CharacterStudioWorkspace workspace,
    const bool last_cook_verified) {
    Json clip_names = Json::array();
    clip_names.push_back("idle");
    clip_names.push_back("walk");
    clip_names.push_back("run");
    clip_names.push_back("talk");
    return Json{
        {"slug", pkg.identity.slug},
        {"display_name", pkg.identity.display_name},
        {"role", std::string(to_token(pkg.identity.role))},
        {"gender", std::string(to_token(pkg.body.gender))},
        {"base_model", to_token(pkg.body.base_model)},
        {"detail_tier", to_token(pkg.body.detail_tier)},
        {"archetype", std::string(to_token(pkg.body.archetype))},
        {"height_meters", pkg.body.height_meters},
        {"sculpt_strokes", pkg.sculpt_strokes.size()},
        {"paint_strokes", pkg.paint_strokes.size()},
        {"dialogue_nodes", pkg.dialogue.nodes.size()},
        {"top_style", std::string(to_token(pkg.wardrobe.top_style))},
        {"bottom_style", std::string(to_token(pkg.wardrobe.bottom_style))},
        {"footwear_style", std::string(to_token(pkg.wardrobe.footwear_style))},
        {"hair_style", std::string(to_token(pkg.wardrobe.hair_style))},
        {"vertex_count", mesh.vertices.size()},
        {"triangle_count", mesh.indices.size() / 3U},
        {"bone_count", mesh.skeleton.bones.size()},
        {"submesh_count", mesh.submeshes.size()},
        {"workspace", std::string(to_token(workspace))},
        {"last_cook_verified", last_cook_verified},
        {"character_path", char_path.generic_string()},
        {"project_directory", project_dir.generic_string()},
        {"default_clips", clip_names},
    };
}

} // namespace

std::string_view to_token(const CharacterStudioWorkspace workspace) noexcept {
    switch (workspace) {
    case CharacterStudioWorkspace::anatomy_groom:
        return "gen";
    case CharacterStudioWorkspace::wardrobe_paint:
        return "outfit";
    case CharacterStudioWorkspace::acting_dialogue:
        return "act";
    case CharacterStudioWorkspace::cook_export:
        return "cook";
    }
    return "gen";
}

std::optional<CharacterStudioWorkspace> parse_character_studio_workspace(
    const std::string_view token) noexcept {
    const std::string lower = ascii_lower(token);
    if (lower == "gen" || lower == "anatomy" || lower == "1") {
        return CharacterStudioWorkspace::anatomy_groom;
    }
    if (lower == "outfit" || lower == "wardrobe" || lower == "paint" || lower == "2") {
        return CharacterStudioWorkspace::wardrobe_paint;
    }
    if (lower == "act" || lower == "acting" || lower == "dialogue" || lower == "3") {
        return CharacterStudioWorkspace::acting_dialogue;
    }
    if (lower == "cook" || lower == "export" || lower == "verify" || lower == "4") {
        return CharacterStudioWorkspace::cook_export;
    }
    return std::nullopt;
}

bool CharacterStudioShell::ScopedTempPreviewDir::create(
    std::string_view prefix,
    std::string& error) {
    reset();
    std::error_code ec;
    const std::filesystem::path base = std::filesystem::temp_directory_path(ec);
    if (ec || base.empty()) {
        error = "Failed to locate system temp directory for studio preview.";
        return false;
    }
    const std::uint64_t stamp = static_cast<std::uint64_t>(
        std::chrono::steady_clock::now().time_since_epoch().count());
    dir = base / (std::string(prefix) + "_" + std::to_string(stamp));
    std::filesystem::create_directories(dir / "assets", ec);
    if (ec) {
        error = "Failed to create temporary preview workspace: " + ec.message();
        dir.clear();
        return false;
    }
    return true;
}

void CharacterStudioShell::ScopedTempPreviewDir::reset() noexcept {
    if (!dir.empty()) {
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
        dir.clear();
    }
}

CharacterStudioShell::~CharacterStudioShell() {
    shutdown_gui();
}

bool CharacterStudioShell::parse_cli_args(
    int argc,
    char** argv,
    CharacterStudioCliArgs& out_args,
    std::string& out_error) {
    out_args = CharacterStudioCliArgs{};
    out_error.clear();

    const auto require_value = [&](int& idx, std::string_view flag) -> std::optional<std::string> {
        if (idx + 1 >= argc) {
            out_error = "Missing value after option " + std::string(flag);
            return std::nullopt;
        }
        ++idx;
        return std::string(argv[idx]);
    };

    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i] != nullptr ? std::string_view(argv[i]) : std::string_view{};
        if (arg.empty()) {
            continue;
        }
        if (arg == "--help" || arg == "-h") {
            out_args.help_requested = true;
            continue;
        }
        if (arg == "--cli") {
            out_args.cli_mode = true;
            continue;
        }
        if (arg == "--mcp-stdio") {
            out_args.mcp_stdio = true;
            continue;
        }
        if (arg == "--cook") {
            out_args.cook_after_cli = true;
            continue;
        }
        if (arg == "--validation") {
            out_args.validation = true;
            continue;
        }
        if (arg == "--no-validation") {
            out_args.validation = false;
            continue;
        }
        if (arg == "--offline") {
            out_args.ollama.enable_network = false;
            continue;
        }
        if (arg == "--focus-face") {
            out_args.focus_face = true;
            continue;
        }
        if (arg == "--hair-physics" || arg == "--no-hair-physics" ||
            arg == "--verify" || arg == "--dry-run" || arg == "--json" ||
            arg == "--no-voice" || arg == "--no-prefabs" || arg == "--no-loc" ||
            arg == "--cape" || arg == "--no-cape" ||
            arg == "--pauldrons" || arg == "--no-pauldrons" ||
            arg == "--gloves" || arg == "--no-gloves" ||
            arg == "--belt" || arg == "--no-belt" ||
            arg == "--beard" || arg == "--no-beard" ||
            arg == "--studio-underwear" || arg == "--no-studio-underwear" ||
            arg == "--hood" || arg == "--no-hood" ||
            arg == "--closeup" || arg == "--motion-matching" ||
            arg == "--occlude-body" || arg == "--no-occlude-body" ||
            arg == "--rig-overlay") {
            out_args.options[std::string(arg.substr(2U))] = "true";
            continue;
        }
        if (arg == "--tab" || arg == "--workspace") {
            const auto val = require_value(i, arg);
            if (!val) {
                return false;
            }
            const auto parsed = parse_character_studio_workspace(*val);
            if (!parsed) {
                out_error = "Unknown workspace tab for " + std::string(arg) + ": " + *val;
                return false;
            }
            out_args.initial_workspace = *parsed;
            continue;
        }
        if (arg == "--screenshot") {
            const auto val = require_value(i, arg);
            if (!val) {
                return false;
            }
            out_args.screenshot_path = std::filesystem::path(*val);
            continue;
        }
        if (arg == "--project") {
            const auto val = require_value(i, arg);
            if (!val) {
                return false;
            }
            out_args.project_directory = std::filesystem::path(*val);
            continue;
        }
        if (arg == "--character" || arg == "--input") {
            const auto val = require_value(i, arg);
            if (!val) {
                return false;
            }
            const std::filesystem::path p(*val);
            if (p.has_parent_path() || p.extension() == ".json") {
                out_args.character_path = p;
            } else {
                out_args.character_slug = sanitize_character_slug(*val);
            }
            continue;
        }
        if (arg == "--slug") {
            const auto val = require_value(i, arg);
            if (!val) {
                return false;
            }
            out_args.character_slug = sanitize_character_slug(*val);
            continue;
        }
        if (arg == "--smoke-frames") {
            const auto val = require_value(i, arg);
            if (!val) {
                return false;
            }
            try {
                out_args.smoke_frames = static_cast<std::uint32_t>(std::stoul(*val));
            } catch (...) {
                out_error = "Invalid integer for --smoke-frames: " + *val;
                return false;
            }
            continue;
        }
        if (arg == "--width") {
            const auto val = require_value(i, arg);
            if (!val) {
                return false;
            }
            try {
                out_args.width = std::clamp(
                    static_cast<std::uint32_t>(std::stoul(*val)), 320U, 3840U);
            } catch (...) {
                out_error = "Invalid integer for --width: " + *val;
                return false;
            }
            continue;
        }
        if (arg == "--height") {
            const auto val = require_value(i, arg);
            if (!val) {
                return false;
            }
            try {
                out_args.height = std::clamp(
                    static_cast<std::uint32_t>(std::stoul(*val)), 240U, 2160U);
            } catch (...) {
                out_error = "Invalid integer for --height: " + *val;
                return false;
            }
            continue;
        }
        if (arg == "--ollama-host") {
            const auto val = require_value(i, arg);
            if (!val) {
                return false;
            }
            out_args.ollama.host = *val;
            continue;
        }
        if (arg == "--ollama-port") {
            const auto val = require_value(i, arg);
            if (!val) {
                return false;
            }
            try {
                const unsigned long parsed = std::stoul(*val);
                if (parsed == 0UL || parsed > 65535UL) {
                    out_error = "Ollama port out of range: " + *val;
                    return false;
                }
                out_args.ollama.port = static_cast<std::uint16_t>(parsed);
            } catch (...) {
                out_error = "Invalid integer for --ollama-port: " + *val;
                return false;
            }
            continue;
        }
        if (arg == "--ollama-model") {
            const auto val = require_value(i, arg);
            if (!val) {
                return false;
            }
            out_args.ollama.model = *val;
            continue;
        }
        if (arg.starts_with("--")) {
            const std::size_t eq = arg.find('=');
            if (eq != std::string_view::npos) {
                const std::string key(arg.substr(2U, eq - 2U));
                const std::string val(arg.substr(eq + 1U));
                out_args.options[key] = val;
            } else {
                const std::string key(arg.substr(2U));
                if (i + 1 < argc && argv[i + 1] != nullptr &&
                    std::string_view(argv[i + 1]).starts_with("--") == false) {
                    ++i;
                    out_args.options[key] = argv[i];
                } else {
                    out_args.options[key] = "true";
                }
            }
            continue;
        }
        out_args.positional.emplace_back(arg);
    }

    if (const auto v = out_args.find_option("base-model"); v && !parse_character_base_model(*v)) {
        out_error = "Unknown base model: " + std::string(*v);
        return false;
    }
    if (const auto v = out_args.find_option("detail-tier"); v && !parse_character_detail_tier(*v)) {
        out_error = "Unknown detail tier: " + std::string(*v);
        return false;
    }
    if (out_args.character_path.empty() && !out_args.character_slug.empty()) {
        out_args.project_directory =
            resolve_default_project_directory(out_args.project_directory);
        out_args.character_path =
            default_character_package_path(out_args.project_directory, out_args.character_slug);
    } else if (out_args.project_directory.empty() && !out_args.character_path.empty()) {
        std::filesystem::path parent = out_args.character_path.parent_path();
        if (parent.filename() == "characters" && parent.has_parent_path()) {
            parent = parent.parent_path();
        }
        out_args.project_directory =
            resolve_default_project_directory(parent);
    }
    if (out_args.project_directory.empty()) {
        out_args.project_directory = resolve_default_project_directory({});
    }
    return true;
}

int CharacterStudioShell::run(
    int argc,
    char** argv,
    ICharacterStudioTool& tool) {
    CharacterStudioCliArgs args;
    std::string parse_error;
    if (!parse_cli_args(argc, argv, args, parse_error)) {
        std::cerr << tool.meta().cli_program_name << ": " << parse_error << "\n";
        return 2;
    }
    if (args.help_requested) {
        tool.print_cli_help();
        return 0;
    }
    if (args.cli_mode || args.has_flag("dry-run")) {
        return tool.run_cli(args);
    }

    if (args.mcp_stdio) original_stdout_buffer_ = std::ref(*std::cout.rdbuf(std::cerr.rdbuf()));
    initialize_gui(args, tool);

    auto prev_clock = std::chrono::steady_clock::now();
    last_metrics_update_ = prev_clock;

    while (running_) {
        auto frame_begin = std::chrono::steady_clock::now();
        const float dt_seconds = std::clamp(
            std::chrono::duration<float>(frame_begin - prev_clock).count(),
            0.0001F,
            0.1F);
        prev_clock = frame_begin;

        SDL_Event event{};
        while (SDL_PollEvent(&event)) {
            handle_sdl_event(event, tool);
        }
        if (!running_) {
            break;
        }

        const SDL_WindowFlags win_flags = SDL_GetWindowFlags(window_.get());
        int win_w = 0;
        int win_h = 0;
        SDL_GetWindowSizeInPixels(window_.get(), &win_w, &win_h);
        if ((win_flags & SDL_WINDOW_MINIMIZED) != 0U || win_w <= 0 || win_h <= 0) {
            // Only permitted sleep in AGENTS.md when 0x0 or minimized.
            SDL_Delay(16U);
            continue;
        }

        audio_.update(dt_seconds);
        if (active_speech_) {
            speech_elapsed_ += dt_seconds;
            if (speech_elapsed_ > active_speech_->duration_seconds + 0.08F) {
                active_speech_.reset();
                speech_elapsed_ = 0.0F;
                speech_voice_ = AudioVoiceHandle{};
            }
        }

        if (!preview_paused_) {
            preview_time_ += dt_seconds;
        }

        poll_ai_completion(tool);
        tool.on_frame_tick(*this, dt_seconds);

        if (renderer_.poll_assets()) {
            submitted_scene_revision_ = 0U;
        }
        bool cooked_before_ui = false;
        if (preview_rebuild_requested_) {
            rebuild_preview_assets();
            preview_rebuild_requested_ = false;
            cooked_before_ui = true;
        } else {
            cooked_before_ui = update_brush_preview();
        }
        if (cooked_before_ui) {
            renderer_.reset_metrics();
            ui_metrics_ = PerformanceSnapshot{};
            frame_begin = std::chrono::steady_clock::now();
            prev_clock = frame_begin;
        }

        const auto view = preview_scene_.build_render_view(
            scene_instances_, scene_models_, scene_lights_);
        if (view.revision != submitted_scene_revision_) {
            std::string scene_err;
            const std::filesystem::path asset_root = preview_temp_dir_.dir / "assets";
            if (!renderer_.update_editor_scene(view, asset_root, scene_err) &&
                !scene_err.empty()) {
                set_status("Preview scene load error: " + scene_err, EditorTone::danger);
            }
            submitted_scene_revision_ = view.revision;
        }

        if (preview_node_id_ && !preview_mesh().skeleton.bones.empty()) {
            FacialPreviewParams effective_facial = preview_facial_;
            if (active_speech_) {
                const VisemeKeyframe vk = sample_viseme_track(
                    active_speech_->visemes, speech_elapsed_);
                effective_facial.jaw_open = std::max(effective_facial.jaw_open, vk.jaw_open);
                effective_facial.lip_round = std::max(effective_facial.lip_round, vk.lip_round);
                effective_facial.lip_wide = std::max(effective_facial.lip_wide, vk.lip_wide);
                effective_facial.upper_lip_raise =
                    std::max(effective_facial.upper_lip_raise, vk.upper_lip_raise);
            }
            if (bind_pose_override_) {
                set_bind_pose(preview_mesh().skeleton, preview_pose_);
                apply_facial_preview_pose(
                    preview_mesh().skeleton, effective_facial, preview_pose_);
                recompute_skeleton_pose_matrices(
                    preview_mesh().skeleton, preview_pose_);
            } else if (preview_matching_ && evaluate_motion_matching(
                    preview_mesh().skeleton, preview_clips_, motion_intent_,
                    preview_paused_ ? 0.0F : dt_seconds, true,
                    motion_player_, motion_scratch_, preview_pose_)) {
                apply_facial_preview_pose(preview_mesh().skeleton, effective_facial, preview_pose_);
            } else {
                evaluate_character_preview_pose(
                    preview_mesh().skeleton,
                    preview_clips_,
                    preview_clip_name_,
                    preview_time_,
                    effective_facial,
                    preview_pose_);
            }
            if (bind_pose_override_) hair_motion_ = {};
            else if (package_.wardrobe.groom.physics) {
                hair_motion_.update(preview_mesh().skeleton, preview_pose_, preview_paused_ ? 0.F : dt_seconds);
            }
            renderer_.set_skinned_model_pose(
                preview_node_id_,
                preview_model_rel_,
                preview_pose_.active_skin_matrices());
        }

        synchronize_renderer_textures();
        if (render_gui_frame(tool, dt_seconds, frame_begin, cooked_before_ui)) {
            prev_clock = std::chrono::steady_clock::now();
        }
        ++rendered_frames_;

        if (!screenshot_output_path_.empty()) {
            const std::size_t expected_textures = preview_mesh().submeshes.size() * 3U;
            const bool assets_ready =
                rendered_frames_ >= 12U &&
                renderer_.resident_editor_model_count() > 0U &&
                renderer_.resident_editor_texture_count() >= expected_textures;
            if (!screenshot_requested_once_ && (assets_ready || rendered_frames_ >= 45U)) {
                screenshot_requested_once_ = renderer_.request_screenshot();
            }
            if (auto cap = renderer_.take_completed_screenshot()) {
                if (!*cap) {
                    std::cerr << "Screenshot capture failed: " << cap->error << "\n";
                    screenshot_failed_ = true;
                } else {
                    const PngEncodeResult png = encode_png_rgba(
                        cap->rgba, cap->width, cap->height);
                    if (!png) {
                        std::cerr << "Screenshot PNG encode failed: " << png.error << "\n";
                        screenshot_failed_ = true;
                    } else {
                        std::error_code ec;
                        const auto parent = screenshot_output_path_.parent_path();
                        if (!parent.empty()) {
                            std::filesystem::create_directories(parent, ec);
                        }
                        std::ofstream ofs(
                            screenshot_output_path_, std::ios::binary | std::ios::trunc);
                        if (!ofs.write(
                                reinterpret_cast<const char*>(png.bytes.data()),
                                static_cast<std::streamsize>(png.bytes.size()))) {
                            std::cerr << "Failed writing screenshot: "
                                      << screenshot_output_path_.string() << "\n";
                            screenshot_failed_ = true;
                        }
                    }
                }
                running_ = false;
            } else if (rendered_frames_ >= 90U) {
                std::cerr << "Timed out waiting for screenshot capture.\n";
                screenshot_failed_ = true;
                running_ = false;
            }
        }

        if (smoke_frames_remaining_ > 0U) {
            --smoke_frames_remaining_;
            if (smoke_frames_remaining_ == 0U) {
                running_ = false;
            }
        }
    }

    shutdown_gui();
    return screenshot_failed_ ? 1 : 0;
}

void CharacterStudioShell::initialize_gui(
    const CharacterStudioCliArgs& args,
    ICharacterStudioTool& tool) {
    project_directory_ = resolve_default_project_directory(args.project_directory);
    character_path_ = args.character_path.empty()
        ? default_character_package_path(project_directory_, args.character_slug)
        : args.character_path;
    ollama_ = args.ollama;
    active_workspace_ = args.initial_workspace;
    window_title_base_ = std::string(tool.meta().window_title);
    smoke_frames_remaining_ = args.smoke_frames;
    screenshot_output_path_ = args.screenshot_path;
    screenshot_requested_once_ = false;
    screenshot_failed_ = false;
    rendered_frames_ = 0U;
    mcp_stdio_enabled_ = args.mcp_stdio;

    std::string err;
    if (!preview_temp_dir_.create(tool.meta().tool_id, err)) {
        throw std::runtime_error(err);
    }

    if (!load_or_create_character_package(
            character_path_, args.character_slug, package_, err)) {
        package_ = make_default_character_package(args.character_slug, args.character_slug);
        set_status("Created fresh character template: " + err, EditorTone::warning);
    } else {
        set_status("Loaded " + character_path_.filename().string(), EditorTone::success);
    }
    apply_cli_preview_overrides(args, package_);
    package_dirty_ = false;
    last_cook_verified_ = false;
    refresh_project_characters();
    tool.on_package_loaded(package_);
    tool.on_workspace_changed(*this, active_workspace_);

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        throw std::runtime_error(std::string("SDL_Init failed: ") + SDL_GetError());
    }
    sdl_initialized_ = true;

    window_.handle = SDL_CreateWindow(
        window_title_base_.c_str(),
        static_cast<int>(args.width),
        static_cast<int>(args.height),
        Renderer::window_flags() | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (window_.handle == nullptr) {
        throw std::runtime_error(std::string("SDL_CreateWindow failed: ") + SDL_GetError());
    }
    update_window_title();
    main_window_id_ = SDL_GetWindowID(window_.handle);
    apply_window_builtin_icon(window_.handle, BuiltinIconKind::editor);

    LightingSettings studio_lighting{};
    studio_lighting.dynamic = false;
    studio_lighting.voxel_gi = false;
    studio_lighting.cycle = false;
    studio_lighting.hour = 13.0;

    renderer_.initialize(
        window_.handle, args.validation,
        PresentPreference::immediate,
        RunMode::scene,
        1U,
        0U,
        AntiAliasingSettings{.method = AntiAliasingMethod::smaa, .smaa_quality = SmaaQuality::medium},
        !args.screenshot_path.empty(),
        true,
        true,
        studio_lighting,
        RenderFixture::none,
        ModelVertexFormat::automatic);
    static_cast<void>(renderer_.set_subsurface_mode(SubsurfaceMode::full_resolution));
    static_cast<void>(renderer_.set_tone_mapper(ToneMapper::gt7));
    ExposureSettings studio_exposure{};
    studio_exposure.mode = ExposureMode::fixed;
    studio_exposure.compensation_ev = 0.15F;
    static_cast<void>(renderer_.set_exposure_settings(studio_exposure));

    // Audio failure in headless/no-speaker test environments stays non-fatal.
    std::string audio_err;
    if (!audio_.initialize(AudioEngineOptions{}, audio_err)) {
        set_status("Audio initialized offline: " + audio_err, EditorTone::warning);
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    imgui_initialized_ = true;
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.ConfigDpiScaleFonts = true;

    ui_kit_.initialize();

    if (!RenderGui::initialize_platform(window_.handle)) {
        throw std::runtime_error("ImGui_ImplSDL3_InitForVulkan failed.");
    }
    initialize_render_gui();
    static_cast<void>(renderer_.prepare_editor_viewport(RenderExtent{800U, 720U}));
    register_viewport_texture();

    // Pre-reserve steady-state scene build buffers (AGENTS.md Law 5).
    scene_instances_.reserve(16U);
    scene_models_.reserve(8U);
    scene_lights_.reserve(8U);

    // Build clean 3-point front portrait studio lighting scene on a slate turntable plinth.
    preview_scene_ = SceneDocument{};
    const SceneNodeId floor_id = preview_scene_.create_node("StudioPlinth", SceneNodeKind::ground);
    if (auto n = preview_scene_.node(floor_id)) {
        n->get().transform.translation = glm::vec3(0.0F, -0.025F, 0.0F);
        n->get().transform.scale = glm::vec3(4.2F, 0.05F, 4.2F);
        n->get().material.base_color = glm::vec4(0.11F, 0.12F, 0.14F, 1.0F);
        n->get().material.roughness = 0.72F;
        n->get().material.metallic = 0.08F;
    }
    studio_light_rig_ = preview_scene_.create_node("Portrait lights", SceneNodeKind::folder);
    const SceneNodeId key_id = preview_scene_.create_node("StudioKey", SceneNodeKind::point_light, studio_light_rig_);
    if (auto n = preview_scene_.node(key_id)) {
        n->get().transform.translation = glm::vec3(1.35F, 2.80F, 1.55F);
        n->get().light.color = glm::vec3(1.00F, 0.91F, 0.81F);
        n->get().light.intensity_candela = 17.0F;
        n->get().light.range = 10.0F;
    }
    const SceneNodeId fill_id = preview_scene_.create_node("StudioFill", SceneNodeKind::point_light, studio_light_rig_);
    if (auto n = preview_scene_.node(fill_id)) {
        n->get().transform.translation = glm::vec3(-1.65F, 1.88F, 2.20F);
        n->get().light.color = glm::vec3(0.74F, 0.84F, 1.00F);
        n->get().light.intensity_candela = 5.5F;
        n->get().light.range = 10.0F;
    }
    const SceneNodeId rim_id = preview_scene_.create_node("StudioRim", SceneNodeKind::point_light, studio_light_rig_);
    if (auto n = preview_scene_.node(rim_id)) {
        n->get().transform.translation = glm::vec3(-1.10F, 2.70F, -0.90F);
        n->get().light.color = glm::vec3(0.77F, 0.86F, 1.00F);
        n->get().light.intensity_candela = 13.0F;
        n->get().light.range = 7.5F;
    }
    preview_node_id_ = preview_scene_.create_node("CharacterPreview", SceneNodeKind::model);

    rebuild_preview_assets();
    preview_rebuild_requested_ = false;
    if (args.focus_face) {
        focus_camera_face();
    } else if (args.has_flag("closeup")) {
        focus_camera_full_body();
        const float h = std::clamp(package_.body.height_meters, 1.2F, 2.5F);
        orbit_target_ = glm::vec3(0.0F, h * 0.56F, 0.03F);
        orbit_distance_ = std::max(0.90F, h * 0.54F);
        orbit_azimuth_ = 0.24F;
        orbit_elevation_ = 0.06F;
        update_orbit_camera();
    } else if (active_workspace_ == CharacterStudioWorkspace::anatomy_groom) {
        focus_camera_face();
    } else {
        focus_camera_full_body();
    }

    // Flush initial package-loaded defaults before applying deterministic CLI preview overrides.
    tool.on_frame_tick(*this, 0.0F);

    if (const auto clip_opt = args.find_option("clip")) {
        if (!clip_opt->empty()) {
            set_preview_clip(*clip_opt);
        }
    }
    if (const auto time_opt = args.find_option("anim-time")) {
        if (const auto parsed = parse_finite_float(*time_opt)) {
            set_preview_time(std::max(0.0F, *parsed));
            set_preview_paused(true);
        }
    }
    if (const auto jaw = args.find_option("jaw-open")) {
        preview_facial_.jaw_open = std::clamp(parse_finite_float(*jaw).value_or(0.F), 0.F, 1.F);
    }
    if (const auto blink = args.find_option("eye-blink")) {
        preview_facial_.eye_blink = std::clamp(parse_finite_float(*blink).value_or(0.F), 0.F, 1.F);
    }
    if (args.has_flag("motion-matching")) {
        preview_matching_ = true;
        if (const auto speed = args.find_option("motion-speed")) {
            motion_intent_.local_velocity.y = parse_finite_float(*speed).value_or(0.0F);
        }
        if (const auto turn = args.find_option("motion-turn")) {
            motion_intent_.yaw_rate = parse_finite_float(*turn).value_or(0.0F);
        }
    }
    bool camera_adjusted = false;
    if (const auto target_y_opt = args.find_option("camera-target-y")) {
        if (const auto ty = parse_finite_float(*target_y_opt)) {
            orbit_target_.y = std::clamp(*ty, 0.05F, 2.6F);
            camera_adjusted = true;
        }
    }
    if (const auto dist_opt = args.find_option("camera-distance")) {
        if (const auto dist = parse_finite_float(*dist_opt)) {
            orbit_distance_ = *dist;
            camera_adjusted = true;
        }
    }
    if (const auto zoom_opt = args.find_option("zoom")) {
        if (const auto zoom = parse_finite_float(*zoom_opt)) {
            if (*zoom > 0.05F) {
                orbit_distance_ /= std::clamp(*zoom, 0.20F, 6.0F);
                camera_adjusted = true;
            }
        }
    }
    if (const auto yaw_opt = args.find_option("yaw-deg")) {
        if (const auto yaw_deg = parse_finite_float(*yaw_opt)) {
            orbit_azimuth_ = glm::radians(*yaw_deg);
            camera_adjusted = true;
        }
    }
    if (camera_adjusted) {
        update_orbit_camera();
    }
    if (args.has_flag("rig-overlay")) {
        set_show_skeleton_overlay(true);
    }

    if (args.ollama.enable_network) {
        trigger_ollama_probe_async();
    }
    if (mcp_stdio_enabled_) {
        start_mcp_reader();
    }
    running_ = true;
}

void CharacterStudioShell::shutdown_gui() noexcept {
    running_ = false;
    brush_preview_worker_.stop();
    stop_mcp_reader();
    ai_thread_.request_stop();
    if (ai_thread_.joinable()) {
        ai_thread_.join();
    }

    static_cast<void>(renderer_.wait_idle());

    unregister_viewport_texture();
    shutdown_render_gui();
    ui_kit_.shutdown();

    if (imgui_initialized_ && ImGui::GetCurrentContext() != nullptr) {
        if (ImGui::GetIO().BackendPlatformUserData != nullptr) {
            ImGui_ImplSDL3_Shutdown();
        }
        ImGui::DestroyContext();
        imgui_initialized_ = false;
    }

    audio_.shutdown();
    renderer_.shutdown();

    if (window_.handle != nullptr) {
        SDL_DestroyWindow(window_.handle);
        window_.handle = nullptr;
    }
    if (sdl_initialized_) {
        SDL_Quit();
        sdl_initialized_ = false;
    }
    preview_temp_dir_.reset();
    if (original_stdout_buffer_) {
        std::cout.rdbuf(&original_stdout_buffer_->get());
        original_stdout_buffer_.reset();
    }
}

void CharacterStudioShell::initialize_render_gui() {
    gui_.initialize(renderer_, false);
    known_swapchain_generation_ = renderer_.swapchain_generation();
}

void CharacterStudioShell::shutdown_render_gui() noexcept {
    gui_.shutdown();
}

void CharacterStudioShell::register_viewport_texture() {
    viewport_texture_ = gui_.register_viewport(renderer_);
    known_viewport_generation_ = renderer_.editor_viewport_generation();
}

void CharacterStudioShell::unregister_viewport_texture() noexcept {
    gui_.unregister_texture(viewport_texture_);
}

void CharacterStudioShell::synchronize_renderer_textures() {
    if (renderer_.swapchain_generation() != known_swapchain_generation_) {
        if (gui_.requires_restart(renderer_)) {
            if (!renderer_.wait_idle()) throw std::runtime_error("Unable to wait for in-flight UI resources");
            unregister_viewport_texture();
            shutdown_render_gui();
            ImGui_ImplSDL3_Shutdown();
            if (!RenderGui::initialize_platform(window_.handle)) {
                throw std::runtime_error("Unable to restart ImGui SDL3 backend after resize.");
            }
            initialize_render_gui();
            register_viewport_texture();
            return;
        }
        known_swapchain_generation_ = renderer_.swapchain_generation();
    }
    if (renderer_.editor_viewport_generation() != known_viewport_generation_) {
        unregister_viewport_texture();
        register_viewport_texture();
    }
}

void CharacterStudioShell::bake_brush_preview(const CharacterPackage& package, BakedPreview& preview,
    std::stop_token stop) {
    if (!stop.stop_requested() && preview.directory.create("vcr_character_brush", preview.error) &&
        cook_character_preview(package, preview.directory.dir, preview.report, preview.geometry, preview.error) &&
        !stop.stop_requested() && preview.surface.build(std::move(preview.geometry.mesh), preview.error) &&
        !stop.stop_requested()) {
        preview.prepared = prepare_model_asset(preview.directory.dir / "assets",
            preview.report.model_asset_relative.generic_string());
        if (!preview.prepared.model) preview.error = preview.prepared.error;
    }
}

bool CharacterStudioShell::update_brush_preview() {
    bool installed = false;
    if (!left_mouse_dragging_tool_ && brush_preview_.dirty() && brush_preview_worker_.pending())
        brush_preview_worker_.invalidate();
    if (auto result = brush_preview_worker_.take()) {
        if (!brush_preview_.dirty() || left_mouse_dragging_tool_) {
            if (result->error.empty()) {
                install_preview(std::move(*result));
                installed = preview_error_.empty();
            } else if (!brush_preview_.dirty()) {
                brush_preview_.reset();
                preview_error_ = std::move(result->error);
                set_status("Preview bake error: " + preview_error_, EditorTone::danger);
            }
        }
    }
    if (!brush_preview_worker_.busy() && brush_preview_.due(left_mouse_dragging_tool_)) {
        brush_preview_worker_.submit(package_);
        brush_preview_.submitted();
        preview_error_.clear();
    }
    return installed;
}

void CharacterStudioShell::rebuild_preview_assets() {
    brush_preview_worker_.invalidate();
    brush_preview_.reset();
    left_mouse_dragging_tool_ = false;
    sanitize_character_package(package_);
    BakedPreview preview;
    if (!cook_character_preview(package_, preview_temp_dir_.dir, preview.report,
            preview.geometry, preview_error_) ||
        !preview.surface.build(std::move(preview.geometry.mesh), preview_error_)) {
        set_status("Preview bake error: " + preview_error_, EditorTone::danger);
        return;
    }
    install_preview(std::move(preview));
}

void CharacterStudioShell::install_preview(BakedPreview&& preview) {
    if (!preview.directory.dir.empty()) {
        if (!renderer_.replace_editor_preview_model(preview.prepared, preview_error_)) {
            submitted_scene_revision_ = 0U;
            if (!brush_preview_.dirty()) brush_preview_.reset();
            set_status("Preview upload failed: " + preview_error_, EditorTone::danger);
            return;
        }
        preview_temp_dir_ = std::move(preview.directory);
        brush_preview_.published();
    } else {
        renderer_.reset_editor_asset_cache();
    }
    preview_model_rel_ = preview.report.model_asset_relative.generic_string();
    if (auto node = preview_scene_.node(preview_node_id_)) {
        node->get().asset_path = preview_model_rel_;
        node->get().transform = SceneTransform{};
    }
    if (auto rig = preview_scene_.node(studio_light_rig_)) {
        rig->get().transform.translation.y = package_.body.height_meters - 1.70F;
    }
    preview_scene_.mark_content_changed();
    submitted_scene_revision_ = 0U;
    preview_matches_document_ = true;
    preview_error_.clear();
    hair_motion_ = {};
    preview_surface_ = std::move(preview.surface);
    displayed_surface_valid_ = false;
    preview_clips_ = std::move(preview.geometry.clips);
    motion_player_ = {};
    set_bind_pose(preview_mesh().skeleton, preview_pose_);
    if (frame_loaded_character_) {
        if (active_workspace_ == CharacterStudioWorkspace::anatomy_groom) focus_camera_face();
        else focus_camera_full_body();
        frame_loaded_character_ = false;
    } else if (preview_height_meters_ > 0.0F && preview_height_meters_ != package_.body.height_meters) {
        // Keep the same framing when a new stature moves the face in the viewport.
        const float scale = package_.body.height_meters / preview_height_meters_;
        orbit_target_ *= scale;
        orbit_distance_ *= scale;
        update_orbit_camera();
    }
    preview_height_meters_ = package_.body.height_meters;
}

void CharacterStudioShell::draw_motion_matching_controls() {
    if (ImGui::Checkbox("Preview motion matching", &preview_matching_)) {
        motion_player_ = {};
        hair_motion_ = {};
        if (preview_matching_) bind_pose_override_ = false;
    }
    if (!preview_matching_) return;
    ImGui::SliderFloat("Forward speed", &motion_intent_.local_velocity.y, 0.0F,
                       package_.acting.run_speed_mps, "%.2f m/s");
    ImGui::SliderFloat("Turn rate", &motion_intent_.yaw_rate, -3.14F, 3.14F, "%.2f rad/s");
    if (motion_player_.clip_index < preview_clips_.size()) {
        ImGui::Text("Matched %s   %.2f s", preview_clips_[motion_player_.clip_index].name.c_str(),
                    motion_player_.time);
    }
}

void CharacterStudioShell::update_orbit_camera() noexcept {
    orbit_distance_ = std::clamp(orbit_distance_, 0.35F, 128.0F);
    orbit_elevation_ = std::clamp(orbit_elevation_, -1.25F, 1.35F);

    const float cos_el = std::cos(orbit_elevation_);
    const glm::vec3 offset(
        cos_el * std::sin(orbit_azimuth_),
        std::sin(orbit_elevation_),
        cos_el * std::cos(orbit_azimuth_));
    const glm::vec3 eye = orbit_target_ + offset * orbit_distance_;
    const glm::vec3 forward = glm::normalize(orbit_target_ - eye);
    const float pitch = std::asin(std::clamp(forward.y, -0.99F, 0.99F));
    const float yaw = std::atan2(forward.z, forward.x);
    camera_ = FlyCamera(eye, yaw, pitch);
}

void CharacterStudioShell::focus_camera_full_body() noexcept {
    static_cast<void>(renderer_.set_vertical_fov_degrees(40.0F));
    const float h = std::clamp(package_.body.height_meters, 1.2F, 2.5F);
    orbit_target_ = glm::vec3(0.0F, h * 0.50F, 0.0F);
    orbit_distance_ = std::max(2.15F, h * 1.48F);
    orbit_azimuth_ = 0.20F;
    orbit_elevation_ = 0.08F;
    update_orbit_camera();
}

void CharacterStudioShell::focus_camera_face() noexcept {
    static_cast<void>(renderer_.set_vertical_fov_degrees(34.0F));
    const float h = std::clamp(package_.body.height_meters, 1.2F, 2.5F);
    glm::vec3 target(0.0F, h * 0.905F, 0.03F);
    if (preview_mesh().skeleton.bones.size() > 44U) {
        const glm::vec3 eye_l = glm::vec3(
            glm::inverse(preview_mesh().skeleton.bones[43].inverse_bind_matrix)[3]);
        const glm::vec3 eye_r = glm::vec3(
            glm::inverse(preview_mesh().skeleton.bones[44].inverse_bind_matrix)[3]);
        const glm::vec3 eye_mid = 0.5F * (eye_l + eye_r);
        if (std::isfinite(eye_mid.y) && eye_mid.y > 0.5F) {
            target = eye_mid + glm::vec3(0.0F, -0.015F, 0.010F);
        }
    }
    orbit_target_ = target;
    orbit_distance_ = 0.50F * (h / 1.78F) * package_.body.face.head_scale;
    orbit_azimuth_ = 0.16F;
    orbit_elevation_ = 0.04F;
    update_orbit_camera();
}

void CharacterStudioShell::start_speech_preview(SynthesizedSpeechClip clip) {
    stop_speech_preview();
    if (clip.mono_pcm.empty()) {
        return;
    }
    AudioPlayParams params{};
    params.volume = 0.85F;
    std::string err;
    speech_voice_ = audio_.play_pcm_clip(
        clip.line_id, clip.mono_pcm, 1U, params, err);
    active_speech_ = std::move(clip);
    speech_elapsed_ = 0.0F;
}

void CharacterStudioShell::stop_speech_preview() noexcept {
    if (audio_.is_voice_active(speech_voice_)) {
        audio_.stop_voice(speech_voice_, 0.02F);
    }
    speech_voice_ = AudioVoiceHandle{};
    active_speech_.reset();
    speech_elapsed_ = 0.0F;
}

void CharacterStudioShell::set_status(std::string message, EditorTone tone) {
    status_message_ = std::move(message);
    status_tone_ = tone;
}

void CharacterStudioShell::trigger_ollama_probe_async() {
    if (ai_in_flight_.exchange(true)) {
        return;
    }
    const OllamaBridgeConfig cfg = ollama_;
    ai_thread_ = std::jthread([this, cfg](std::stop_token /*st*/) {
        const OllamaStatus probe = probe_ollama_status(cfg);
        std::lock_guard<std::mutex> lock(ai_mutex_);
        ai_completed_probe_ = probe;
        ai_completed_kind_ = PendingAiKind::probe;
    });
}

void CharacterStudioShell::enqueue_ai_generation(
    std::string description,
    AiTaskCallback worker_fn) {
    if (ai_in_flight_.exchange(true)) {
        set_status("AI worker busy; wait for current generation to finish.", EditorTone::warning);
        return;
    }
    set_status("AI generating: " + description + "...", EditorTone::info);
    ai_source_revision_ = package_revision_;
    CharacterPackage snapshot = package_;
    const OllamaBridgeConfig cfg = ollama_;
    ai_thread_ = std::jthread([this, cfg, snapshot = std::move(snapshot), fn = std::move(worker_fn)](
                                  std::stop_token /*st*/) mutable {
        CharacterAiGenerationResult result{};
        const bool ok = fn(cfg, snapshot, result);
        std::lock_guard<std::mutex> lock(ai_mutex_);
        ai_completed_package_ = std::move(snapshot);
        ai_completed_result_ = std::move(result);
        ai_completed_success_ = ok;
        ai_completed_kind_ = PendingAiKind::generate;
    });
}

void CharacterStudioShell::poll_ai_completion(ICharacterStudioTool& tool) {
    PendingAiKind kind = PendingAiKind::none;
    OllamaStatus probe{};
    CharacterPackage gen_pkg{};
    CharacterAiGenerationResult gen_res{};
    bool gen_ok = false;

    {
        std::lock_guard<std::mutex> lock(ai_mutex_);
        if (ai_completed_kind_ == PendingAiKind::none) {
            return;
        }
        kind = ai_completed_kind_;
        ai_completed_kind_ = PendingAiKind::none;
        if (kind == PendingAiKind::probe) {
            probe = std::move(ai_completed_probe_);
        } else {
            gen_pkg = std::move(ai_completed_package_);
            gen_res = std::move(ai_completed_result_);
            gen_ok = ai_completed_success_;
        }
    }

    if (ai_thread_.joinable()) {
        ai_thread_.join();
    }
    ai_in_flight_.store(false);

    if (kind == PendingAiKind::probe) {
        ollama_status_ = std::move(probe);
        if (ollama_status_.reachable && ollama_.model.empty() &&
            !ollama_status_.active_model.empty()) {
            ollama_.model = ollama_status_.active_model;
        }
        return;
    }

    if (!gen_ok) {
        set_status("AI error: " + gen_res.diagnostic, EditorTone::danger);
        return;
    }
    if (ai_source_revision_ != package_revision_) {
        set_status("AI result discarded because the character was edited or switched during generation.",
            EditorTone::warning);
        return;
    }
    package_ = std::move(gen_pkg);
    preview_matches_document_ = false;
    mark_package_dirty();
    preview_rebuild_requested_ = true;
    tool.on_package_loaded(package_);
    set_status(
        std::string(gen_res.used_ollama ? "[Ollama] " : "[Offline AI] ") + gen_res.summary,
        gen_res.used_ollama ? EditorTone::success : EditorTone::info);
}

void CharacterStudioShell::update_window_title() noexcept {
    title_dirty_state_ = package_dirty_;
    title_slug_state_ = package_.identity.slug;
    if (window_.handle == nullptr) {
        return;
    }
    const std::string title = window_title_base_ + " - " +
        package_.identity.display_name + " (" + package_.identity.slug + ")" +
        (package_dirty_ ? " *" : "");
    SDL_SetWindowTitle(window_.handle, title.c_str());
}

void CharacterStudioShell::refresh_project_characters() {
    project_characters_.clear();
    const auto discovered = discover_project_character_packages(project_directory_);
    auto make_label = [](const std::filesystem::path& p) {
        std::string name = p.filename().string();
        static constexpr std::string_view suffix = ".vcrchar.json";
        if (name.size() > suffix.size() && name.ends_with(suffix)) {
            name.resize(name.size() - suffix.size());
        }
        return name;
    };
    for (const auto& p : discovered) {
        project_characters_.push_back(DiscoveredCharacterEntry{p, make_label(p)});
    }
    if (!character_path_.empty()) {
        std::error_code ec;
        const std::filesystem::path cur_norm =
            std::filesystem::weakly_canonical(character_path_, ec);
        const std::filesystem::path cur_cmp =
            ec ? character_path_.lexically_normal() : cur_norm;
        bool found = false;
        for (const auto& e : project_characters_) {
            std::error_code e_ec;
            const std::filesystem::path e_norm =
                std::filesystem::weakly_canonical(e.path, e_ec);
            const std::filesystem::path e_cmp = e_ec ? e.path.lexically_normal() : e_norm;
            if (e_cmp == cur_cmp) {
                found = true;
                break;
            }
        }
        if (!found) {
            project_characters_.push_back(
                DiscoveredCharacterEntry{character_path_, make_label(character_path_)});
        }
    }
}

bool CharacterStudioShell::load_character_file(
    const std::filesystem::path& path,
    ICharacterStudioTool& tool,
    std::string& error) {
    CharacterPackage loaded{};
    if (!load_character_package_file(path, loaded, error)) {
        set_status("Load failed: " + error, EditorTone::danger);
        return false;
    }
    stop_speech_preview();
    package_ = std::move(loaded);
    frame_loaded_character_ = true;
    preview_matches_document_ = false;
    ++package_revision_;
    character_path_ = path;
    package_dirty_ = false;
    last_cook_report_.reset();
    last_cook_verified_ = false;
    preview_rebuild_requested_ = true;
    tool.on_package_loaded(package_);
    refresh_project_characters();
    update_window_title();
    set_status("Loaded " + character_path_.filename().string(), EditorTone::success);
    return true;
}

void CharacterStudioShell::apply_new_character(
    CharacterPackage pkg,
    const std::filesystem::path& path,
    ICharacterStudioTool& tool) {
    stop_speech_preview();
    sanitize_character_package(pkg);
    package_ = std::move(pkg);
    frame_loaded_character_ = true;
    preview_matches_document_ = false;
    character_path_ = path;
    mark_package_dirty();
    last_cook_report_.reset();
    last_cook_verified_ = false;
    preview_rebuild_requested_ = true;
    tool.on_package_loaded(package_);
    refresh_project_characters();
    update_window_title();
    set_status("Created new character '" + package_.identity.display_name + "'.", EditorTone::info);
}

bool CharacterStudioShell::save_character_as_slug(
    const std::string_view slug,
    std::string& error) {
    const std::string clean_slug = sanitize_character_slug(slug);
    const auto original_path = character_path_;
    const auto original_slug = package_.identity.slug;
    package_.identity.slug = clean_slug.empty() ? package_.identity.slug : clean_slug;
    character_path_ = default_character_package_path(project_directory_, package_.identity.slug);
    if (!save_character(error)) {
        character_path_ = original_path;
        package_.identity.slug = original_slug;
        return false;
    }
    if (character_path_ != original_path || package_.identity.slug != original_slug) {
        ++package_revision_;
        preview_rebuild_requested_ = true;
    }
    return true;
}

bool CharacterStudioShell::save_character(std::string& error) {
    if (character_path_.empty()) {
        character_path_ = default_character_package_path(
            project_directory_, package_.identity.slug);
    }
    if (!save_character_package_file(character_path_, package_, error)) {
        set_status("Save failed: " + error, EditorTone::danger);
        return false;
    }
    package_dirty_ = false;
    refresh_project_characters();
    update_window_title();
    set_status("Saved " + character_path_.filename().string(), EditorTone::success);
    return true;
}

bool CharacterStudioShell::cook_to_project_with_options(
    const CharacterCookOptions& opts,
    const bool verify_after_cook,
    std::string& error) {
    if (!save_character(error)) {
        return false;
    }

    auto cook_options = opts;
    cook_options.verify_before_publish = verify_after_cook;
    CharacterCookReport report{};
    if (!cook_character_package_to_project(
            package_, project_directory_, cook_options, report, error)) {
        last_cook_verified_ = false;
        set_status("Cook failed: " + error, EditorTone::danger);
        return false;
    }

    last_cook_report_ = report;
    last_cook_verified_ = verify_after_cook;
    set_status(
        std::string(verify_after_cook ? "Cooked & verified " : "Cooked ") +
            std::to_string(report.cooked_file_count) +
            " files into assets/characters/" + report.character_slug,
        EditorTone::success);
    return true;
}

bool CharacterStudioShell::cook_to_project(std::string& error) {
    CharacterCookOptions opts{};
    opts.bake_voice_lines = true;
    opts.generate_prefabs = true;
    opts.generate_localization = true;
    opts.overwrite_existing = true;
    return cook_to_project_with_options(opts, true, error);
}

void CharacterStudioShell::handle_sdl_event(
    const SDL_Event& event,
    ICharacterStudioTool& tool) {
    if (imgui_initialized_) {
        ImGui_ImplSDL3_ProcessEvent(&event);
    }
    if (event.type == SDL_EVENT_QUIT) {
        running_ = false;
        return;
    }
    if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
        event.window.windowID == main_window_id_) {
        running_ = false;
        return;
    }
    if ((event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED ||
         event.type == SDL_EVENT_WINDOW_RESIZED) &&
        event.window.windowID == main_window_id_) {
        renderer_.request_resize();
        return;
    }
    if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat &&
        imgui_initialized_ && !ImGui::GetIO().WantTextInput) {
        const SDL_Keymod mods = SDL_GetModState();
        const bool ctrl = (mods & SDL_KMOD_CTRL) != 0;
        const bool alt = (mods & SDL_KMOD_ALT) != 0;
        if (ctrl && event.key.key == SDLK_S) {
            std::string err;
            static_cast<void>(save_character(err));
        } else if (ctrl && event.key.key == SDLK_N) {
            if (package_dirty_) {
                pending_unsaved_action_ = PendingUnsavedAction::create_new;
                pending_switch_path_.clear();
                open_unsaved_modal_ = true;
            } else {
                copy_cstr(new_char_name_buf_.data(), new_char_name_buf_.size(), "New Character");
                copy_cstr(new_char_slug_buf_.data(), new_char_slug_buf_.size(), "new_character");
                open_new_char_modal_ = true;
            }
        } else if (!ctrl && !alt && event.key.key == SDLK_1) {
            set_workspace(CharacterStudioWorkspace::anatomy_groom, &tool);
        } else if (!ctrl && !alt && event.key.key == SDLK_2) {
            set_workspace(CharacterStudioWorkspace::wardrobe_paint, &tool);
        } else if (!ctrl && !alt && event.key.key == SDLK_3) {
            set_workspace(CharacterStudioWorkspace::acting_dialogue, &tool);
        } else if (!ctrl && !alt && event.key.key == SDLK_4) {
            set_workspace(CharacterStudioWorkspace::cook_export, &tool);
        } else if (event.key.key == SDLK_F) {
            focus_camera_full_body();
        } else if (event.key.key == SDLK_G) {
            focus_camera_face();
        } else if (event.key.key == SDLK_SPACE) {
            preview_paused_ = !preview_paused_;
        }
    }
}

bool CharacterStudioShell::render_gui_frame(
    ICharacterStudioTool& tool,
    float /*dt_seconds*/,
    std::chrono::steady_clock::time_point frame_begin,
    const bool cooked_before_ui) {
    CharacterToolFrameActions actions{};
    if (mcp_stdio_enabled_) {
        process_mcp_commands(tool, actions);
    }

    gui_.new_frame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();

    const ImGuiDockNodeFlags dock_flags = ImGuiDockNodeFlags_PassthruCentralNode;
    const ImGuiViewport* main_vp = ImGui::GetMainViewport();
    const ImGuiID dockspace_id = ImGui::DockSpaceOverViewport(0U, main_vp, dock_flags);
    if (!dock_layout_initialized_) {
        ImGuiDockNode* const node = ImGui::DockBuilderGetNode(dockspace_id);
        if (node != nullptr) {
            ImGui::DockBuilderRemoveNode(dockspace_id);
            ImGui::DockBuilderAddNode(dockspace_id, ImGuiDockNodeFlags_DockSpace);
            ImGui::DockBuilderSetNodeSize(dockspace_id, main_vp->WorkSize);

            ImGuiID center = dockspace_id;
            ImGuiID top = 0U;
            ImGuiID left = 0U;
            ImGuiID right = 0U;
            ImGuiID bottom = 0U;
            ImGui::DockBuilderSplitNode(center, ImGuiDir_Up, 0.085F, &top, &center);
            ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.24F, &left, &center);
            ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.30F, &right, &center);
            ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.22F, &bottom, &center);

            if (ImGuiDockNode* top_node = ImGui::DockBuilderGetNode(top); top_node != nullptr) {
                top_node->LocalFlags |=
                    ImGuiDockNodeFlags_NoTabBar |
                    ImGuiDockNodeFlags_NoWindowMenuButton |
                    ImGuiDockNodeFlags_NoCloseButton;
            }
            ImGui::DockBuilderDockWindow("Studio Bar", top);
            ImGui::DockBuilderDockWindow("Tool Controls", left);
            ImGui::DockBuilderDockWindow("Character Viewport", center);
            ImGui::DockBuilderDockWindow("Inspector & AI", right);
            ImGui::DockBuilderDockWindow("Timeline & Output", bottom);
            ImGui::DockBuilderFinish(dockspace_id);
            dock_layout_initialized_ = true;
        }
    }

    draw_top_toolbar(tool, actions);

    ImGui::Begin("Tool Controls");
    tool.draw_left_panel(*this, actions);
    ImGui::End();

    draw_viewport_panel(tool, actions);

    ImGui::Begin("Inspector & AI");
    draw_ai_status_widget(actions);
    ImGui::Separator();
    tool.draw_right_panel(*this, actions);
    ImGui::End();

    ImGui::Begin("Timeline & Output");
    if (ImGui::SmallButton(preview_paused_ ? "Play" : "Pause")) {
        preview_paused_ = !preview_paused_;
    }
    ImGui::SameLine();
    ImGui::Checkbox("Bind Pose", &bind_pose_override_);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(125.0F);
    if (ImGui::BeginCombo("##SharedClipCombo", preview_matching_ ? "Motion Matching" : preview_clip_name_.c_str())) {
        for (const AnimationClip& clip : preview_clips_) {
            const bool sel = (clip.name == preview_clip_name_);
            if (ImGui::Selectable(clip.name.c_str(), sel)) {
                set_preview_clip(clip.name);
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Reset")) {
        motion_player_ = {};
        set_preview_time(0.F);
    }
    ImGui::SameLine();
    ImGui::TextDisabled(
        "| Source: %zu verts / %zu tris / %zu submeshes",
        preview_mesh().vertices.size(),
        preview_mesh().indices.size() / 3U,
        preview_mesh().submeshes.size());
    ImGui::SameLine();
    tool.draw_bottom_panel(*this, actions);
    ImGui::Separator();
    ui_kit_.status_text(status_message_.c_str(), status_tone_);
    ImGui::End();

    draw_modals(tool);

    ImGui::Render();
    ImDrawData* const draw_data = ImGui::GetDrawData();

    if (actions.mark_dirty) {
        mark_package_dirty();
    }
    if (!actions.status_message.empty()) {
        set_status(actions.status_message, actions.status_tone);
    }
    bool cooked_in_actions = false;
    if (actions.rebuild_preview) {
        rebuild_preview_assets();
        preview_rebuild_requested_ = false;
        cooked_in_actions = true;
    }
    if (actions.save_package) {
        std::string err;
        static_cast<void>(save_character(err));
    }
    if (actions.cook_to_project) {
        std::string err;
        static_cast<void>(cook_to_project(err));
        cooked_in_actions = true;
    }
    if (title_dirty_state_ != package_dirty_ || title_slug_state_ != package_.identity.slug) {
        update_window_title();
    }

    if (cooked_in_actions) {
        renderer_.reset_metrics();
        ui_metrics_ = PerformanceSnapshot{};
        frame_begin = std::chrono::steady_clock::now();
    }

    FrameTimings timings{};
    if (renderer_.draw_frame(timings, camera_.view_matrix(), draw_data)) {
        displayed_surface_valid_ = preview_matches_document_ && submitted_scene_revision_ != 0 &&
            renderer_.resident_editor_model_count() != 0;
        if (displayed_surface_valid_) {
            displayed_camera_ = camera_;
            displayed_fov_ = renderer_.vertical_fov_degrees();
            displayed_bones_ = renderer_.skinning_active_node_count() ? preview_pose_.bone_count : 0;
            std::copy_n(preview_pose_.skin_matrices.begin(), displayed_bones_, displayed_skin_.begin());
        }
        const auto frame_end = std::chrono::steady_clock::now();
        timings.cpu_frame_ms = std::max(
            0.001,
            std::chrono::duration<double, std::milli>(frame_end - frame_begin).count());
        last_timings_ = timings;
        renderer_.record_metrics(timings);

        if (ui_metrics_.timed_frames < 8U ||
            (ui_metrics_.latest.gpu_frame_ms < 0.0 && timings.gpu_frame_ms >= 0.0) ||
            cooked_before_ui ||
            cooked_in_actions ||
            frame_end - last_metrics_update_ >= std::chrono::milliseconds(120)) {
            ui_metrics_ = renderer_.metrics_snapshot(true);
            last_metrics_update_ = frame_end;
        }
    }
    return cooked_in_actions;
}

void CharacterStudioShell::draw_top_toolbar(
    ICharacterStudioTool& tool,
    CharacterToolFrameActions& actions) {
    const ImGuiWindowFlags bar_flags =
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
    ImGui::Begin("Studio Bar", nullptr, bar_flags);

    const CharacterStudioToolMeta meta = tool.meta();
    ui_kit_.badge(meta.short_badge.data(), EditorTone::primary);
    ImGui::SameLine();

    std::string active_label = package_.identity.slug;
    if (package_dirty_) {
        active_label += " *";
    }
    ImGui::SetNextItemWidth(165.0F);
    if (ImGui::BeginCombo("##ProjectCharCombo", active_label.c_str())) {
        std::error_code cur_ec;
        const std::filesystem::path cur_canon =
            std::filesystem::weakly_canonical(character_path_, cur_ec);
        const std::filesystem::path cur_cmp =
            cur_ec ? character_path_.lexically_normal() : cur_canon;
        for (const DiscoveredCharacterEntry& entry : project_characters_) {
            std::error_code e_ec;
            const std::filesystem::path e_canon =
                std::filesystem::weakly_canonical(entry.path, e_ec);
            const std::filesystem::path e_cmp =
                e_ec ? entry.path.lexically_normal() : e_canon;
            const bool is_cur = (e_cmp == cur_cmp);
            if (ImGui::Selectable(entry.label.c_str(), is_cur) && !is_cur) {
                if (package_dirty_) {
                    pending_unsaved_action_ = PendingUnsavedAction::switch_character;
                    pending_switch_path_ = entry.path;
                    open_unsaved_modal_ = true;
                } else {
                    std::string err;
                    static_cast<void>(load_character_file(entry.path, tool, err));
                }
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ui_kit_.icon_button(
            "RefreshChars", EditorIcon::refresh, "Refresh Characters",
            EditorButtonStyle::quiet)) {
        refresh_project_characters();
        set_status(
            "Found " + std::to_string(project_characters_.size()) + " character(s).",
            EditorTone::info);
    }
    ImGui::SameLine();
    if (ui_kit_.action_button(
            "BarNewChar", EditorIcon::add, "New",
            EditorButtonStyle::secondary)) {
        if (package_dirty_) {
            pending_unsaved_action_ = PendingUnsavedAction::create_new;
            pending_switch_path_.clear();
            open_unsaved_modal_ = true;
        } else {
            copy_cstr(new_char_name_buf_.data(), new_char_name_buf_.size(), "New Character");
            copy_cstr(new_char_slug_buf_.data(), new_char_slug_buf_.size(), "new_character");
            open_new_char_modal_ = true;
        }
    }
    ImGui::SameLine();
    if (ui_kit_.action_button(
            "BarSave", EditorIcon::save, package_dirty_ ? "Save *" : "Save",
            EditorButtonStyle::secondary)) {
        actions.save_package = true;
    }
    ImGui::SameLine();
    if (ui_kit_.action_button(
            "BarCook", EditorIcon::import_asset, "Cook & Verify",
            EditorButtonStyle::primary)) {
        actions.cook_to_project = true;
    }

    ImGui::SameLine();
    ImGui::TextDisabled("| Workspace:");
    ImGui::SameLine();

    const bool is_gen = (active_workspace_ == CharacterStudioWorkspace::anatomy_groom);
    const bool is_outfit = (active_workspace_ == CharacterStudioWorkspace::wardrobe_paint);
    const bool is_act = (active_workspace_ == CharacterStudioWorkspace::acting_dialogue);
    const bool is_cook = (active_workspace_ == CharacterStudioWorkspace::cook_export);

    if (ui_kit_.action_button(
            "TabGen", EditorIcon::cube, "1. Anatomy & Groom",
            EditorButtonStyle::quiet, true, is_gen)) {
        set_workspace(CharacterStudioWorkspace::anatomy_groom, &tool);
    }
    ImGui::SameLine();
    if (ui_kit_.action_button(
            "TabOutfit", EditorIcon::material, "2. Wardrobe & Paint",
            EditorButtonStyle::quiet, true, is_outfit)) {
        set_workspace(CharacterStudioWorkspace::wardrobe_paint, &tool);
    }
    ImGui::SameLine();
    if (ui_kit_.action_button(
            "TabAct", EditorIcon::play, "3. Acting & Dialogue",
            EditorButtonStyle::quiet, true, is_act)) {
        set_workspace(CharacterStudioWorkspace::acting_dialogue, &tool);
    }
    ImGui::SameLine();
    if (ui_kit_.action_button(
            "TabCook", EditorIcon::import_asset, "4. Cook & Verify",
            EditorButtonStyle::quiet, true, is_cook)) {
        set_workspace(CharacterStudioWorkspace::cook_export, &tool);
    }

    ImGui::SameLine();
    if (ui_kit_.action_button(
            "FocusFull", EditorIcon::camera, "Body",
            EditorButtonStyle::quiet)) {
        focus_camera_full_body();
    }
    ImGui::SameLine();
    if (ui_kit_.action_button(
            "FocusFace", EditorIcon::camera, "Face",
            EditorButtonStyle::quiet)) {
        focus_camera_face();
    }
    ImGui::SameLine();
    ImGui::Checkbox("Skeleton", &show_skeleton_overlay_);

    ImGui::End();
}

void CharacterStudioShell::draw_modals(ICharacterStudioTool& tool) {
    if (open_unsaved_modal_) {
        ImGui::OpenPopup("Unsaved Character Changes");
        open_unsaved_modal_ = false;
    }
    ImGui::SetNextWindowSize(ImVec2(440.0F, 0.0F), ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal(
            "Unsaved Character Changes", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextWrapped(
            "Character '%s' (%s) has unsaved edits. Save before continuing?",
            package_.identity.display_name.c_str(),
            package_.identity.slug.c_str());
        ImGui::Spacing();
        auto perform_pending = [&]() {
            if (pending_unsaved_action_ == PendingUnsavedAction::switch_character &&
                !pending_switch_path_.empty()) {
                std::string err;
                static_cast<void>(load_character_file(pending_switch_path_, tool, err));
            } else if (pending_unsaved_action_ == PendingUnsavedAction::create_new) {
                copy_cstr(new_char_name_buf_.data(), new_char_name_buf_.size(), "New Character");
                copy_cstr(new_char_slug_buf_.data(), new_char_slug_buf_.size(), "new_character");
                open_new_char_modal_ = true;
            }
            pending_unsaved_action_ = PendingUnsavedAction::none;
            pending_switch_path_.clear();
        };
        if (ui_kit_.action_button(
                "UnsavedSaveContinue", EditorIcon::save, "Save & Continue",
                EditorButtonStyle::primary)) {
            std::string err;
            if (save_character(err)) {
                ImGui::CloseCurrentPopup();
                perform_pending();
            }
        }
        ImGui::SameLine();
        if (ui_kit_.action_button(
                "UnsavedDiscard", EditorIcon::revert, "Discard Changes",
                EditorButtonStyle::danger)) {
            package_dirty_ = false;
            ImGui::CloseCurrentPopup();
            perform_pending();
        }
        ImGui::SameLine();
        if (ui_kit_.action_button(
                "UnsavedCancel", EditorIcon::stop, "Cancel",
                EditorButtonStyle::secondary)) {
            pending_unsaved_action_ = PendingUnsavedAction::none;
            pending_switch_path_.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    if (open_new_char_modal_) {
        ImGui::OpenPopup("Create New Character");
        open_new_char_modal_ = false;
    }
    ImGui::SetNextWindowSize(ImVec2(460.0F, 0.0F), ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal(
            "Create New Character", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (ImGui::InputText("Display Name", new_char_name_buf_.data(), new_char_name_buf_.size())) {
            const std::string auto_slug = sanitize_character_slug(new_char_name_buf_.data());
            if (!auto_slug.empty()) {
                copy_cstr(new_char_slug_buf_.data(), new_char_slug_buf_.size(), auto_slug);
            }
        }
        ImGui::InputText("Slug", new_char_slug_buf_.data(), new_char_slug_buf_.size());
        static constexpr std::array<const char*, 2U> gender_items{"female", "male"};
        ImGui::Combo("Gender", &new_char_gender_, gender_items.data(), 2);
        ImGui::Combo("Base model", &new_char_model_, character_base_labels.data(), static_cast<int>(character_base_labels.size()));
        ImGui::Combo("Detail tier", &new_char_tier_, character_tier_labels.data(), static_cast<int>(character_tier_labels.size()));
        static constexpr std::array<CharacterRole, 5U> roles{
            CharacterRole::npc,
            CharacterRole::player,
            CharacterRole::companion,
            CharacterRole::vendor,
            CharacterRole::boss,
        };
        static constexpr std::array<const char*, 5U> role_items{
            "npc", "player", "companion", "vendor", "boss"};
        ImGui::Combo("Role", &new_char_role_, role_items.data(), 5);
        ImGui::Spacing();
        if (ui_kit_.action_button(
                "CreateCharConfirm", EditorIcon::add, "Create",
                EditorButtonStyle::primary)) {
            const std::string clean_slug = sanitize_character_slug(new_char_slug_buf_.data());
            const std::string final_slug = clean_slug.empty() ? "hero" : clean_slug;
            const CharacterGender g = (new_char_gender_ == 0)
                ? CharacterGender::female
                : CharacterGender::male;
            const CharacterRole r = roles[static_cast<std::size_t>(
                std::clamp(new_char_role_, 0, static_cast<int>(roles.size()) - 1))];
            CharacterPackage new_pkg = make_studio_character_template(
                final_slug, new_char_name_buf_.data(), g, r);
            new_pkg.body.base_model = static_cast<CharacterBaseModel>(new_char_model_);
            new_pkg.body.detail_tier = static_cast<CharacterDetailTier>(new_char_tier_);
            const std::filesystem::path target_path =
                default_character_package_path(project_directory_, final_slug);
            apply_new_character(std::move(new_pkg), target_path, tool);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ui_kit_.action_button(
                "CreateCharCancel", EditorIcon::stop, "Cancel",
                EditorButtonStyle::secondary)) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void CharacterStudioShell::draw_viewport_panel(
    ICharacterStudioTool& tool,
    CharacterToolFrameActions& actions) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, 0.0F));
    ImGui::Begin("Character Viewport");
    ImGui::PopStyleVar();

    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const std::uint32_t vp_w = std::max(static_cast<std::uint32_t>(avail.x), 64U);
    const std::uint32_t vp_h = std::max(static_cast<std::uint32_t>(avail.y), 64U);
    const RenderExtent current_ext = renderer_.editor_viewport_extent();
    if (current_ext.width != vp_w || current_ext.height != vp_h) {
        if (renderer_.prepare_editor_viewport(RenderExtent{vp_w, vp_h})) {
            synchronize_renderer_textures();
        }
    }

    if (viewport_texture_ != 0) {
        ImGui::Image(
            viewport_texture_,
            ImVec2(static_cast<float>(vp_w), static_cast<float>(vp_h)),
            ImVec2(0.0F, 0.0F),
            ImVec2(1.0F, 1.0F));
    }

    const ImVec2 img_min = ImGui::GetItemRectMin();
    const ImVec2 img_max = ImGui::GetItemRectMax();
    const bool hovered = ImGui::IsItemHovered();
    const ImGuiIO& io = ImGui::GetIO();
    // Brush coordinates refer to the authored surface. Keep distance LOD for browsing.
    const bool use_distance_lod = !(preview_brush_visible_ && (hovered || left_mouse_dragging_tool_));
    auto visibility = renderer_.visibility_settings();
    if (visibility.lod != use_distance_lod) {
        visibility.lod = use_distance_lod;
        renderer_.set_visibility_settings(visibility);
    }

    if (hovered) {
        if (std::abs(io.MouseWheel) > 0.001F) {
            orbit_distance_ *= std::pow(0.88F, io.MouseWheel);
            update_orbit_camera();
        }
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Right, 0.0F)) {
            orbit_azimuth_ -= io.MouseDelta.x * 0.009F;
            orbit_elevation_ += io.MouseDelta.y * 0.008F;
            update_orbit_camera();
        }
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0.0F)) {
            const float pan_scale = orbit_distance_ * 0.0018F;
            orbit_target_ -= camera_.right() * (io.MouseDelta.x * pan_scale);
            orbit_target_ += camera_.up() * (io.MouseDelta.y * pan_scale);
            update_orbit_camera();
        }
    }

    ViewportInteractionContext vp_ctx{};
    vp_ctx.hovered = hovered;
    vp_ctx.shift_down = io.KeyShift;
    vp_ctx.ctrl_down = io.KeyCtrl;

    const auto current_skin = renderer_.skinning_active_node_count() ?
        preview_pose_.active_skin_matrices() : std::span<const glm::mat4>{};
    if (hovered && displayed_surface_valid_ && preview_matches_document_ && !preview_rebuild_requested_) {
        const auto ray = compute_viewport_ray(
            io.MousePos, img_min, img_max, displayed_camera_, displayed_fov_);
        if (ray) {
            vp_ctx.ray_origin = ray->origin;
            vp_ctx.ray_direction = ray->direction;
            vp_ctx.hit = preview_surface_.pick(ray->origin, ray->direction,
                std::span(displayed_skin_).first(displayed_bones_));
        }
        vp_ctx.left_clicked = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
        if (vp_ctx.left_clicked) {
            left_mouse_dragging_tool_ = true;
        }
        vp_ctx.left_down = left_mouse_dragging_tool_ && ImGui::IsMouseDown(ImGuiMouseButton_Left);
    }

    if (left_mouse_dragging_tool_ && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
        vp_ctx.left_released = true;
        left_mouse_dragging_tool_ = false;
    }

    if (vp_ctx.left_clicked || vp_ctx.left_down || vp_ctx.left_released) {
        tool.handle_viewport_interaction(*this, vp_ctx, actions);
    }

    ImDrawList* const dl = ImGui::GetWindowDrawList();
    brush_preview_.draw_pending([&](const CharacterSurfaceAnchor& anchor) {
        const glm::vec3 point = anchor.position(current_skin);
        if (const auto screen = project_world_to_screen(point, camera_, renderer_.vertical_fov_degrees(), img_min, img_max))
            dl->AddCircleFilled(*screen, 2.5F, IM_COL32(255, 200, 70, 210));
    });
    const bool paint_skin = vp_ctx.hit && preview_skin_radius_m_ > 0.0F &&
        (preview_skin_only_ || vp_ctx.hit->visible.target == CharacterPaintTarget::skin);
    if (vp_ctx.hit && preview_brush_visible_ && preview_brush_radius_ > 0.0F && (!paint_skin || vp_ctx.hit->paintable_skin)) {
        const glm::vec3 p = vp_ctx.hit->anchor.position(current_skin);
        const auto s_center = project_world_to_screen(
            p, camera_, renderer_.vertical_fov_degrees(), img_min, img_max);
        if (s_center) {
            const float radius = paint_skin ? preview_skin_radius_m_ : preview_brush_radius_;
            const float depth = glm::dot(p - camera_.position(), camera_.forward());
            const float focal_px = static_cast<float>(vp_h) * 0.5F /
                std::tan(glm::radians(renderer_.vertical_fov_degrees()) * 0.5F);
            const float px_radius = std::clamp(radius * focal_px / std::max(depth, 0.01F), 1.0F, float(vp_h));
            dl->AddCircle(*s_center, px_radius, IM_COL32(255, 200, 70, 220), 24, 1.8F);
        }
    }

    if (show_skeleton_overlay_ &&
        preview_pose_.bone_count == preview_mesh().skeleton.bones.size()) {
        for (std::size_t bi = 0U; bi < preview_mesh().skeleton.bones.size(); ++bi) {
            const glm::vec3 joint(preview_pose_.model_space[bi][3]);
            const auto sp = project_world_to_screen(
                joint, camera_, renderer_.vertical_fov_degrees(), img_min, img_max);
            if (!sp) {
                continue;
            }
            const bool is_face = bi >= character_body_bone_count;
            const ImU32 col = is_face ? IM_COL32(255, 130, 210, 230) : IM_COL32(90, 230, 175, 220);
            dl->AddCircleFilled(*sp, is_face ? 3.2F : 4.2F, col);
            const std::int32_t parent = preview_mesh().skeleton.bones[bi].parent_index;
            if (parent >= 0 && static_cast<std::uint32_t>(parent) < preview_pose_.bone_count) {
                const glm::vec3 p_joint(preview_pose_.model_space[static_cast<std::size_t>(parent)][3]);
                if (const auto sp_parent = project_world_to_screen(
                        p_joint, camera_, renderer_.vertical_fov_degrees(), img_min, img_max)) {
                    dl->AddLine(*sp_parent, *sp, col, 1.4F);
                }
            }
        }
    }

    char hud_buf[256]{};
    const double vp_fps = ui_metrics_.one_second_average_fps > 0.0
        ? ui_metrics_.one_second_average_fps
        : (ui_metrics_.instantaneous_fps > 0.0
               ? ui_metrics_.instantaneous_fps
               : (last_timings_.cpu_frame_ms > 0.0 ? (1000.0 / last_timings_.cpu_frame_ms) : 0.0));
    const double cpu_ms = vp_fps > 0.0
        ? (1000.0 / vp_fps)
        : (ui_metrics_.latest.cpu_frame_ms >= 0.0
               ? ui_metrics_.latest.cpu_frame_ms
               : (last_timings_.cpu_frame_ms > 0.0 ? last_timings_.cpu_frame_ms : 0.0));
    const double gpu_ms = ui_metrics_.latest.gpu_frame_ms;
    if (gpu_ms >= 0.0) {
        std::snprintf(
            hud_buf, sizeof(hud_buf),
            "%.0f FPS | CPU %.2f ms | GPU %.2f ms | %llu drawn tris / %zu bones%s%s",
            vp_fps,
            cpu_ms,
            gpu_ms,
            static_cast<unsigned long long>(renderer_.visibility_statistics().triangles),
            preview_mesh().skeleton.bones.size(),
            vp_ctx.hit ? " | Hit: " : "",
            vp_ctx.hit ? to_token(vp_ctx.hit->visible.target).data() : "");
    } else {
        std::snprintf(
            hud_buf, sizeof(hud_buf),
            "%.0f FPS | CPU %.2f ms | %llu drawn tris / %zu bones%s%s",
            vp_fps,
            cpu_ms,
            static_cast<unsigned long long>(renderer_.visibility_statistics().triangles),
            preview_mesh().skeleton.bones.size(),
            vp_ctx.hit ? " | Hit: " : "",
            vp_ctx.hit ? to_token(vp_ctx.hit->visible.target).data() : "");
    }
    const EditorTone hud_tone = vp_fps >= 60.0
        ? EditorTone::success
        : (vp_fps > 0.0 ? EditorTone::warning : EditorTone::neutral);
    ui_kit_.viewport_badge(ImVec2(img_min.x + 12.0F, img_min.y + 12.0F), hud_buf, hud_tone);

    ImGui::End();
}

void CharacterStudioShell::draw_ai_status_widget(CharacterToolFrameActions& /*actions*/) {
    ui_kit_.section_header(EditorIcon::environment, "Local AI (Ollama / Offline)");
    if (ollama_status_.reachable) {
        ui_kit_.badge(
            ("Ollama Online: " + ollama_.model).c_str(),
            EditorTone::success);
    } else {
        ui_kit_.badge("Offline Deterministic AI", EditorTone::info);
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Probe Ollama")) {
        trigger_ollama_probe_async();
    }
    if (!ollama_status_.available_models.empty()) {
        if (ImGui::BeginCombo("Model", ollama_.model.c_str())) {
            for (const std::string& m : ollama_status_.available_models) {
                const bool selected = (m == ollama_.model);
                if (ImGui::Selectable(m.c_str(), selected)) {
                    ollama_.model = m;
                }
            }
            ImGui::EndCombo();
        }
    }
}

void CharacterStudioShell::start_mcp_reader() {
    mcp_reader_thread_ = std::jthread([this](std::stop_token st) {
        std::string line;
        while (!st.stop_requested() && std::getline(std::cin, line)) {
            if (st.stop_requested()) break;
            if (line.empty()) {
                continue;
            }
            std::lock_guard<std::mutex> lock(mcp_mutex_);
            mcp_queue_.push_back(PendingMcpCommand{std::move(line)});
        }
    });
}

void CharacterStudioShell::stop_mcp_reader() noexcept {
    mcp_reader_thread_.request_stop();
    if (mcp_reader_thread_.joinable()) {
#ifdef _WIN32
        // The reader may start its blocking read just after checking the stop
        // token. Retry cancellation until the thread leaves the read loop.
        const auto thread = mcp_reader_thread_.native_handle();
        while (WaitForSingleObject(thread, 10) == WAIT_TIMEOUT)
            CancelSynchronousIo(thread);
#endif
        mcp_reader_thread_.join();
    }
}

void CharacterStudioShell::process_mcp_commands(
    ICharacterStudioTool& tool,
    CharacterToolFrameActions& actions) {
    std::deque<PendingMcpCommand> batch;
    {
        std::lock_guard<std::mutex> lock(mcp_mutex_);
        batch.swap(mcp_queue_);
    }
    for (const PendingMcpCommand& cmd : batch) {
        Json req;
        try {
            req = Json::parse(cmd.raw_line);
        } catch (const std::exception& ex) {
            write_mcp_response(Json{
                {"jsonrpc", "2.0"},
                {"id", nullptr},
                {"error", {{"code", -32700}, {"message", ex.what()}}},
            });
            continue;
        }
        const Json id = req.contains("id") ? req["id"] : Json(nullptr);
        const std::string method = req.value("method", std::string{});
        const Json params = req.contains("params") ? req["params"] : Json::object();

        const auto send_ok = [&](const Json& result) {
            if (!id.is_null()) {
                write_mcp_response(Json{
                    {"jsonrpc", "2.0"},
                    {"id", id},
                    {"result", result},
                });
            }
        };
        const auto send_err = [&](int code, const std::string& msg) {
            if (!id.is_null()) {
                write_mcp_response(Json{
                    {"jsonrpc", "2.0"},
                    {"id", id},
                    {"error", {{"code", code}, {"message", msg}}},
                });
            }
        };

        const bool is_tools_call = (method == "tools/call");
        const std::string call_name = is_tools_call
            ? params.value("name", std::string{})
            : method;
        const Json call_args =
            (is_tools_call && params.contains("arguments") && params["arguments"].is_object())
            ? params["arguments"]
            : params;

        if (method == "initialize") {
            send_ok(Json{
                {"protocolVersion", "2024-11-05"},
                {"serverInfo", {
                    {"name", "vulkan_character_studio"},
                    {"version", "1.0.0"},
                }},
                {"capabilities", {{"tools", Json::object()}}},
            });
        } else if (method == "tools/list") {
            send_ok(Json{{"tools", Json::array({
                {{"name", "get_character_summary"}, {"description", "Inspect current character metadata & stats"}},
                {{"name", "list_project_characters"}, {"description", "List .vcrchar.json packages in the project"}},
                {{"name", "load_character"}, {"description", "Load a project character by path or slug"}},
                {{"name", "new_character"}, {"description", "Create a new character template in memory"}},
                {{"name", "set_workspace_tab"}, {"description", "Switch active workspace (gen|outfit|act|cook)"}},
                {{"name", "save_character"}, {"description", "Save .vcrchar.json package"}},
                {{"name", "edit_brush_history"}, {"description", "Undo, redo or clear the sculpt or paint layer"},
                 {"inputSchema", {{"type","object"}, {"properties",{
                    {"layer", {{"type","string"}, {"enum",{"sculpt","paint"}}}},
                    {"action", {{"type","string"}, {"enum",{"undo","redo","clear"}}}}}},
                    {"required",{"layer","action"}}}}},
                {{"name", "cook_character"}, {"description", "Cook and verify package into project assets/"}},
                {{"name", "request_quit"}, {"description", "Close studio cleanly"}},
                {{"name", "ai_generate_body"}, {"description", "Generate body proportions, face & skin via AI"}},
                {{"name", "ai_generate_outfit"}, {"description", "Generate wardrobe & materials via AI"}},
                {{"name", "ai_generate_acting"}, {"description", "Generate locomotion temperament, voice & dialogue via AI"}},
                {{"name", "ai_generate_full_character"}, {"description", "Generate full character spec via AI"}},
            })}});
        } else if (call_name == "get_character_summary") {
            auto summary = character_summary_json(package_, character_path_, project_directory_,
                preview_mesh(), active_workspace_, last_cook_verified_);
            const auto& vis = renderer_.visibility_statistics();
            summary["preview_render"] = Json{
                {"pending", preview_rebuild_requested_ || brush_preview_.dirty() || brush_preview_worker_.pending()},
                {"error", preview_error_},
                {"camera_distance", orbit_distance_},
                {"drawn_triangles", vis.triangles},
                {"lod_instances", vis.lod_instances},
                {"global_aa", to_token(renderer_.anti_aliasing().method)},
                {"resident_models", renderer_.resident_editor_model_count()},
            };
            send_ok(summary);
        } else if (call_name == "list_project_characters") {
            refresh_project_characters();
            Json chars_arr = Json::array();
            for (const DiscoveredCharacterEntry& entry : project_characters_) {
                chars_arr.push_back(Json{
                    {"label", entry.label},
                    {"path", entry.path.generic_string()},
                });
            }
            send_ok(Json{
                {"project_directory", project_directory_.generic_string()},
                {"active_character", character_path_.generic_string()},
                {"characters", chars_arr},
            });
        } else if (call_name == "load_character") {
            const std::string path_str = call_args.value("path", std::string{});
            const std::string slug_str = call_args.value("slug", std::string{});
            std::filesystem::path target_path;
            if (!path_str.empty()) {
                target_path = std::filesystem::path(path_str);
            } else if (!slug_str.empty()) {
                target_path = default_character_package_path(project_directory_, slug_str);
            } else {
                send_err(-32602, "load_character requires 'path' or 'slug'.");
                continue;
            }
            std::string err;
            if (load_character_file(target_path, tool, err)) {
                send_ok(Json{
                    {"loaded", true},
                    {"slug", package_.identity.slug},
                    {"path", character_path_.generic_string()},
                });
            } else {
                send_err(-32000, err);
            }
        } else if (call_name == "new_character") {
            const std::string slug_str = call_args.value("slug", std::string{"new_character"});
            const std::string name_str = call_args.value("name", std::string{"New Character"});
            const std::string gender_str = call_args.value("gender", std::string{"female"});
            const std::string role_str = call_args.value("role", std::string{"npc"});
            const auto base = parse_character_base_model(call_args.value("base_model", "classic"));
            const auto tier = parse_character_detail_tier(call_args.value("detail_tier", "medium"));
            if (!base || !tier) {
                send_err(-32602, "Unknown base_model or detail_tier");
                continue;
            }
            const CharacterGender g = parse_character_gender(gender_str)
                .value_or(CharacterGender::female);
            const CharacterRole r = parse_character_role(role_str)
                .value_or(CharacterRole::npc);
            const std::string clean_slug = sanitize_character_slug(slug_str);
            const std::string final_slug = clean_slug.empty() ? "hero" : clean_slug;
            CharacterPackage new_pkg = make_studio_character_template(
                final_slug, name_str, g, r);
            new_pkg.body.base_model = *base;
            new_pkg.body.detail_tier = *tier;
            const std::filesystem::path target_path =
                default_character_package_path(project_directory_, final_slug);
            apply_new_character(std::move(new_pkg), target_path, tool);
            send_ok(Json{
                {"created", true},
                {"slug", package_.identity.slug},
                {"path", character_path_.generic_string()},
            });
        } else if (call_name == "set_workspace_tab") {
            const std::string tab_str = call_args.contains("workspace")
                ? call_args.value("workspace", std::string{})
                : call_args.value("tab", std::string{});
            const auto parsed = parse_character_studio_workspace(tab_str);
            if (!parsed) {
                send_err(-32602, "Unknown workspace tab: " + tab_str);
                continue;
            }
            set_workspace(*parsed, &tool);
            send_ok(Json{
                {"workspace", std::string(to_token(active_workspace_))},
            });
        } else if (call_name == "save_character") {
            std::string err;
            if (save_character(err)) {
                send_ok(Json{{"saved", true}, {"path", character_path_.generic_string()}});
            } else {
                send_err(-32000, err);
            }
        } else if (call_name == "cook_character") {
            CharacterCookOptions opts{};
            opts.texture_resolution = call_args.value(
                "texture_resolution", 0U);
            const bool verify = call_args.value("verify", true);
            std::string err;
            if (cook_to_project_with_options(opts, verify, err)) {
                send_ok(Json{
                    {"cooked", true},
                    {"verified", last_cook_verified_},
                    {"model_asset", last_cook_report_->model_asset_relative.generic_string()},
                    {"cooked_files", last_cook_report_->cooked_file_count},
                });
            } else {
                send_err(-32000, err);
            }
        } else if (call_name == "request_quit") {
            running_ = false;
            send_ok(Json{{"quitting", true}});
        } else {
            std::string custom_result_str;
            std::string custom_err;
            auto change = CharacterDocumentChange::none;
            if (tool.handle_mcp_custom_method(
                    call_name,
                    call_args.dump(),
                    package_,
                    ollama_,
                    custom_result_str,
                    change,
                    custom_err)) {
                if (change != CharacterDocumentChange::none) {
                    mark_package_dirty();
                    actions.rebuild_preview = true;
                    if (change == CharacterDocumentChange::replace_package) {
                        preview_matches_document_ = false;
                        tool.on_package_loaded(package_);
                    }
                }
                Json parsed = Json::object();
                try {
                    if (!custom_result_str.empty()) {
                        parsed = Json::parse(custom_result_str);
                    }
                } catch (...) {
                    parsed = Json{{"text", custom_result_str}};
                }
                send_ok(parsed);
            } else {
                send_err(-32601, custom_err);
            }
        }
    }
}

} // namespace vcr
