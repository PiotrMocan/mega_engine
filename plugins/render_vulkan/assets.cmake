# Both executables share one output directory. A single dependency target
# prevents parallel post-build copy_directory commands from racing over the
# same shader and asset files.
set(VCR_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
# copy_directory preserves retired binaries in existing build trees.
file(GLOB VCR_RETIRED_SHADOW_SHADERS LIST_DIRECTORIES false
    "${VCR_RUNTIME_OUTPUT_DIRECTORY}/shaders/*_rt.frag.spv"
    "${VCR_RUNTIME_OUTPUT_DIRECTORY}/shaders/voxel_light_rt.comp.spv")
if(VCR_RETIRED_SHADOW_SHADERS)
    file(REMOVE ${VCR_RETIRED_SHADOW_SHADERS})
endif()
add_custom_target(vcr_runtime_assets
    COMMAND "${CMAKE_COMMAND}" -E make_directory
            "${VCR_RUNTIME_OUTPUT_DIRECTORY}/shaders"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${VCR_ENGINE_SOURCE}/shaders/spv"
            "${VCR_RUNTIME_OUTPUT_DIRECTORY}/shaders"
    COMMAND "${CMAKE_COMMAND}" -E make_directory
            "${VCR_RUNTIME_OUTPUT_DIRECTORY}/assets"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${VCR_ENGINE_SOURCE}/assets"
            "${VCR_RUNTIME_OUTPUT_DIRECTORY}/assets"
    COMMAND "${CMAKE_COMMAND}" -E make_directory
            "${VCR_RUNTIME_OUTPUT_DIRECTORY}/LICENSES"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${VCR_ENGINE_SOURCE}/LICENSES"
            "${VCR_RUNTIME_OUTPUT_DIRECTORY}/LICENSES"
    COMMENT "Copying shared SPIR-V shaders, assets, and licenses"
)
if(VCR_HAS_FSR3)
    add_dependencies(vcr_runtime_assets vcr_fidelityfx_runtime)
    add_custom_command(TARGET vcr_runtime_assets POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${VCR_FFX_RUNTIME_DLL}"
                "${VCR_RUNTIME_OUTPUT_DIRECTORY}/amd_fidelityfx_vk.dll"
        COMMENT "Copying the source-built FidelityFX Vulkan runtime"
    )
endif()

file(GLOB shader_files CONFIGURE_DEPENDS RELATIVE "${VCR_ENGINE_SOURCE}/shaders/spv" "${VCR_ENGINE_SOURCE}/shaders/spv/*.spv")
list(TRANSFORM shader_files PREPEND "shaders/")
set(libraries "")
if(VCR_HAS_FSR3)
    list(APPEND libraries amd_fidelityfx_vk.dll)
endif()
vcr_render_manifest(vulkan FILES ${shader_files} assets/sky_clouds.png
    assets/smaa/AreaTexRG8.dds assets/smaa/SearchTexR8.dds LIBRARIES ${libraries})
