target_sources(vcr_engine PRIVATE
    asset_browser.cpp
    editor_scene_tools.cpp
    open_level.cpp
    project_shipping.cpp
    studio_asset_publication.cpp
)

add_library(vcr_asset_import STATIC asset_importer.cpp)
target_compile_definitions(vcr_asset_import PRIVATE VCR_HAS_ASSIMP=1)
target_link_libraries(vcr_asset_import PUBLIC vcr::engine PRIVATE assimp::assimp glm::glm nlohmann_json::nlohmann_json)
vcr_apply_cxx_warning_flags(vcr_asset_import)
