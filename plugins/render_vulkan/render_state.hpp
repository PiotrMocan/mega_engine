#pragma once
#include "vulkan_renderer.hpp"

namespace vcr {
struct Renderer::State {
    explicit State(SkyPanorama panorama) : renderer(std::move(panorama)) {}
    VulkanContext device;
    VulkanRenderer renderer;
};
} // namespace vcr
