target_sources(vcr_engine PRIVATE
    asset_pak.cpp
    asset_preparation.cpp
    content_manifest.cpp
    cooked_model_asset.cpp
    cooked_texture_asset.cpp
    texture_compression.cpp
    icon_system.cpp
    model_lod.cpp
    png_encoder.cpp
    skeletal_animation.cpp
    motion_matching.cpp
)

target_include_directories(vcr_engine SYSTEM PRIVATE
    "${bcdec_SOURCE_DIR}" "${openexr_SOURCE_DIR}/src/lib/OpenEXR"
    "${openexr_BINARY_DIR}/src/lib/OpenEXR" "${openexr_BINARY_DIR}/cmake")
target_link_libraries(vcr_engine PRIVATE OpenEXR::OpenEXR meshoptimizer vcr_bc7enc vcr_stb)
