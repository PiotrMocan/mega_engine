include(dependencies.cmake)
include(configure.cmake)

add_library(vcr_render_vulkan STATIC
    render_backend.cpp renderer.cpp renderer_scene.cpp renderer_lighting.cpp
    renderer_gpu_visibility.cpp renderer_assets.cpp
    fsr3_upscaler.cpp
    gpu_buffer.cpp
    gpu_texture.cpp
    swapchain.cpp
    upload_batch.cpp
    vma.cpp
    vulkan_context.cpp
)
vcr_configure_executable(vcr_render_vulkan 1)
target_link_libraries(vcr_render_vulkan PUBLIC vcr_engine SDL3::SDL3-static)
add_library(vcr::render ALIAS vcr_render_vulkan)

if(TARGET vcr_imgui)
    include(imgui.cmake)
endif()

include(assets.cmake)

include(tools.cmake)
