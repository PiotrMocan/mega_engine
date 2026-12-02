cmake_minimum_required(VERSION 3.22)
project(character_studio LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(PROJECT_IS_TOP_LEVEL)
    if(NOT VCR_ENGINE_ROOT)
        if(DEFINED ENV{VCR_ENGINE_ROOT})
            set(VCR_ENGINE_ROOT "$ENV{VCR_ENGINE_ROOT}")
        elseif(EXISTS "${CMAKE_CURRENT_LIST_DIR}/../../mega_engine/cmake/VcrHost.cmake")
            set(VCR_ENGINE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../mega_engine")
        else()
            set(VCR_ENGINE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
        endif()
    endif()
    set(VCR_PROJECTS "")
    add_subdirectory("${VCR_ENGINE_ROOT}" engine EXCLUDE_FROM_ALL)
    include("${VCR_ENGINE_ROOT}/cmake/VcrHost.cmake")
    include(CTest)
endif()

add_library(character_studio_authoring STATIC
    src/character_ai_bridge.cpp
    src/character_hair_motion.cpp
    src/character_game_mesh.cpp
    src/character_blender_hair.cpp
    src/character_package.cpp
    src/character_paint_projection.cpp
    src/character_strand_groom.cpp
    src/character_surface_picker.cpp
    src/character_wardrobe_mesh.cpp
    src/character_wardrobe_textures.cpp
)
target_include_directories(character_studio_authoring PUBLIC src)
target_link_libraries(character_studio_authoring PUBLIC vcr::engine PRIVATE winhttp meshoptimizer)
vcr_apply_cxx_warning_flags(character_studio_authoring)

add_executable(vulkan_character_studio
    src/character_studio_application.cpp
    src/character_studio_main.cpp
    src/character_studio_shell.cpp
    resources/vulkan_character_studio.rc
)
target_link_libraries(vulkan_character_studio PRIVATE character_studio_authoring vcr::studio)
vcr_configure_host(vulkan_character_studio)

add_custom_target(character_studio_assets
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/assets" "${CMAKE_BINARY_DIR}/bin/character_studio"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/characters" "${CMAKE_BINARY_DIR}/bin/character_studio/examples/characters"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/LICENSES" "${CMAKE_BINARY_DIR}/bin/character_studio/LICENSES"
    VERBATIM)
add_dependencies(vulkan_character_studio character_studio_assets vcr_runtime_assets)

if(BUILD_TESTING)
    add_executable(vcr_character_suite_tests tests/character_suite_tests.cpp)
    target_link_libraries(vcr_character_suite_tests PRIVATE character_studio_authoring shell32)
    set_target_properties(vcr_character_suite_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    vcr_apply_cxx_warning_flags(vcr_character_suite_tests)
    add_dependencies(vcr_character_suite_tests vulkan_character_studio)
    add_test(NAME vcr_character_suite_tests COMMAND vcr_character_suite_tests)
endif()
