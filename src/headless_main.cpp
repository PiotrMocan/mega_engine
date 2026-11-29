#include "game_module_loader.hpp"
#include "frame_plugins.hpp"
#include "fly_camera.hpp"
#include "gameplay_session.hpp"
#include "runtime_assets.hpp"
#include "scene_io.hpp"

#include <charconv>
#include <iostream>

namespace {
int simulate(const vcr::RuntimeAssetRoot& root, std::uint32_t ticks) {
    vcr::SceneDocument scene;
    std::string error;
    if (!vcr::load_startup_scene(root.path / root.startup_scene_relative_path, scene, error)) {
        std::cerr << error << '\n';
        return 1;
    }
    vcr::InputActionSystem input;
    input.set_hardware_polling_enabled(false);
    vcr::GameplaySession session;
    vcr::LoadedGameModule module;
    session.set_content_asset_root(root.path);
    const vcr::GameModuleHostContext host{
        .project_root = &root.project_root, .asset_root = &root.path,
        .scene = &scene, .session = &session, .input_actions = &input,
    };
    if (!root.game_module_path.empty() && !module.load(root.game_module_path, host, false, error)) {
        std::cerr << error << '\n';
        return 1;
    }
    std::vector<vcr::SceneGpuInstance> instances;
    std::vector<vcr::SceneModelInstance> models;
    std::vector<vcr::ScenePunctualLight> lights;
    const auto initial = scene.build_render_view(instances, models, lights);
    const auto start_camera = vcr::scene_startup_camera(scene);
    auto camera = start_camera;
    if (!session.start(scene, initial, start_camera, camera, error, nullptr, nullptr, &input)) {
        std::cerr << error << '\n';
        return 1;
    }
    std::uint32_t completed = 0;
    constexpr float step = 1.0F / 60.0F;
    {
        vcr::FramePlugins plugins({scene, session, input});
        while (completed < ticks) {
            input.begin_frame(step);
            plugins.before_update(step);
            if (!session.update_headless({}, step, scene, camera, {}, {}, {1280U, 720U}, nullptr, &input)) break;
            ++completed;
        }
    }
    session.stop();
    module.unload(&session);
    std::cout << "Simulated " << completed << " ticks for " << root.project_name << '\n';
    return completed == ticks ? 0 : 1;
}
}

int main(int argc, char** argv) {
    if ((argc != 3 && argc != 5) || std::string_view(argv[1]) != "--project" ||
        (argc == 5 && std::string_view(argv[3]) != "--ticks")) {
        std::cerr << "Usage: vcr_headless --project <directory> [--ticks <positive count>]\n";
        return 2;
    }
    std::uint32_t ticks = 1;
    if (argc == 5) {
        const std::string_view text = argv[4];
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), ticks);
        if (error != std::errc{} || end != text.data() + text.size() || !ticks) {
            std::cerr << "Invalid tick count\n";
            return 2;
        }
    }
    try {
        const auto root = vcr::find_runtime_asset_root(argv[2]);
        if (root) return simulate(*root, ticks);
        std::cerr << "Cannot open project " << argv[2] << '\n';
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
    }
    return 1;
}
