# v1.92.8 stores the first secondary viewport's VkFormat address in the
# long-lived backend InitInfo. That viewport can then be destroyed while the
# pointer is retained. Generate a reviewable pinned-source patch that moves
# the format into backend-owned storage. We also keep the renderer contract's
# IMMEDIATE -> MAILBOX -> FIFO preference for secondary windows.
set(
    VCR_IMGUI_GENERATED_DIR
    "${CMAKE_CURRENT_BINARY_DIR}/generated/imgui"
)
file(MAKE_DIRECTORY "${VCR_IMGUI_GENERATED_DIR}")
file(
    READ
    "${dearimgui_SOURCE_DIR}/backends/imgui_impl_vulkan.cpp"
    VCR_IMGUI_VULKAN_SOURCE
)
set(
    VCR_IMGUI_PIPELINE_MEMBER_MARKER
    "    VkPipeline                  PipelineForViewports;   // pipeline for secondary viewports (created by backend)"
)
set(
    VCR_IMGUI_FORMAT_POINTER_MARKER
    "            pipeline_info->PipelineRenderingCreateInfo.pColorAttachmentFormats = &wd->SurfaceFormat.format;"
)
set(
    VCR_IMGUI_PRESENT_MODES_MARKER
    "    VkPresentModeKHR present_modes[] = { VK_PRESENT_MODE_MAILBOX_KHR, VK_PRESENT_MODE_IMMEDIATE_KHR, VK_PRESENT_MODE_FIFO_KHR };"
)
foreach(
    VCR_IMGUI_PATCH_MARKER IN ITEMS
    VCR_IMGUI_PIPELINE_MEMBER_MARKER
    VCR_IMGUI_FORMAT_POINTER_MARKER
    VCR_IMGUI_PRESENT_MODES_MARKER
)
    string(
        FIND
        "${VCR_IMGUI_VULKAN_SOURCE}"
        "${${VCR_IMGUI_PATCH_MARKER}}"
        VCR_IMGUI_PATCH_MARKER_POSITION
    )
    if(VCR_IMGUI_PATCH_MARKER_POSITION EQUAL -1)
        message(FATAL_ERROR
            "Pinned Dear ImGui Vulkan backend marker "
            "${VCR_IMGUI_PATCH_MARKER} was not found"
        )
    endif()
endforeach()
set(VCR_IMGUI_VULKAN_PATCHED "${VCR_IMGUI_VULKAN_SOURCE}")
string(
    REPLACE
    "${VCR_IMGUI_PIPELINE_MEMBER_MARKER}"
    "    VkPipeline                  PipelineForViewports;   // pipeline for secondary viewports (created by backend)\n    VkFormat                    PipelineForViewportsColorFormat; // VCR: lifetime owned by backend"
    VCR_IMGUI_VULKAN_PATCHED
    "${VCR_IMGUI_VULKAN_PATCHED}"
)
string(
    REPLACE
    "${VCR_IMGUI_FORMAT_POINTER_MARKER}"
    "            bd->PipelineForViewportsColorFormat = wd->SurfaceFormat.format;\n            pipeline_info->PipelineRenderingCreateInfo.pColorAttachmentFormats = &bd->PipelineForViewportsColorFormat;"
    VCR_IMGUI_VULKAN_PATCHED
    "${VCR_IMGUI_VULKAN_PATCHED}"
)
string(
    REPLACE
    "${VCR_IMGUI_PRESENT_MODES_MARKER}"
    "    VkPresentModeKHR present_modes[] = { VK_PRESENT_MODE_IMMEDIATE_KHR, VK_PRESENT_MODE_MAILBOX_KHR, VK_PRESENT_MODE_FIFO_KHR };"
    VCR_IMGUI_VULKAN_PATCHED
    "${VCR_IMGUI_VULKAN_PATCHED}"
)
if(VCR_IMGUI_VULKAN_PATCHED STREQUAL VCR_IMGUI_VULKAN_SOURCE)
    message(FATAL_ERROR
        "Pinned Dear ImGui Vulkan backend patch markers were not found"
    )
endif()
file(
    WRITE
    "${VCR_IMGUI_GENERATED_DIR}/imgui_impl_vulkan_vcr.cpp"
    "${VCR_IMGUI_VULKAN_PATCHED}"
)

add_library(vcr_imgui_vk STATIC imgui_vulkan_backend.cpp)
target_include_directories(vcr_imgui_vk PRIVATE "${VCR_IMGUI_GENERATED_DIR}")
target_compile_definitions(vcr_imgui_vk PRIVATE IMGUI_IMPL_VULKAN_USE_VOLK VK_NO_PROTOTYPES)
target_link_libraries(vcr_imgui_vk PUBLIC vcr_imgui volk::volk)

add_library(vcr_render_gui STATIC gui_window.cpp render_gui.cpp ui_texture_preview.cpp)
vcr_configure_executable(vcr_render_gui 1)
target_link_libraries(vcr_render_gui PUBLIC vcr::render vcr_imgui PRIVATE vcr_imgui_vk)
add_library(vcr::render_gui ALIAS vcr_render_gui)
