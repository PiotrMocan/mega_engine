cmake_minimum_required(VERSION 3.22)

project(vulkan_cube_renderer VERSION 0.2.0 LANGUAGES C CXX)

include(FetchContent)
include(ExternalProject)
if(POLICY CMP0169)
    cmake_policy(SET CMP0169 OLD)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(
    VCR_ENABLE_VALIDATION
    "Force Vulkan validation on by default in every build configuration"
    OFF
)
option(VCR_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

include(cmake/VcrHost.cmake)

if(MSVC AND CMAKE_CXX_FLAGS MATCHES "/fsanitize=address")
    add_link_options(/INCREMENTAL:NO)
endif()

set(VCR_ENGINE_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}")
set(VCR_RENDER_PROVIDER "vulkan" CACHE STRING "Scene rendering provider (vulkan, OFF, or a CMake project directory)")
include(cmake/VcrModules.cmake)
vcr_resolve_module(content)
vcr_resolve_module(scene content)
vcr_resolve_module(physics scene)
vcr_resolve_module(audio_content)
vcr_resolve_module(audio audio_content)
vcr_resolve_module(gameplay physics audio_content)
vcr_resolve_module(authoring gameplay)

# A render provider consumes the scene and its assets independently of the simulation.
if(NOT VCR_HAS_scene)
    set(VCR_RENDER_PROVIDER OFF)
endif()

set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
set(SDL_AUDIO OFF CACHE BOOL "" FORCE)
set(SDL_CAMERA OFF CACHE BOOL "" FORCE)
set(SDL_DIALOG OFF CACHE BOOL "" FORCE)
set(SDL_GPU OFF CACHE BOOL "" FORCE)
set(SDL_HAPTIC OFF CACHE BOOL "" FORCE)
set(SDL_JOYSTICK OFF CACHE BOOL "" FORCE)
set(SDL_RENDER OFF CACHE BOOL "" FORCE)
set(SDL_SENSOR OFF CACHE BOOL "" FORCE)
set(SDL_TRAY OFF CACHE BOOL "" FORCE)

set(ASSIMP_BUILD_ALL_IMPORTERS_BY_DEFAULT OFF CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_FBX_IMPORTER ON CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_OBJ_IMPORTER ON CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_GLTF_IMPORTER ON CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_COLLADA_IMPORTER ON CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_PLY_IMPORTER ON CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_STL_IMPORTER ON CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_3DS_IMPORTER ON CACHE BOOL "" FORCE)
set(ASSIMP_NO_EXPORT ON CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_ZLIB ON CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_ASSIMP_TOOLS OFF CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_SAMPLES OFF CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(ASSIMP_INSTALL OFF CACHE BOOL "" FORCE)
set(ASSIMP_INSTALL_PDB OFF CACHE BOOL "" FORCE)
set(ASSIMP_WARNINGS_AS_ERRORS OFF CACHE BOOL "" FORCE)
set(ASSIMP_BUILD_USE_CCACHE OFF CACHE BOOL "" FORCE)
set(ASSIMP_IGNORE_GIT_HASH ON CACHE BOOL "" FORCE)

set(OPENEXR_INSTALL OFF CACHE BOOL "" FORCE)
set(OPENEXR_INSTALL_TOOLS OFF CACHE BOOL "" FORCE)
set(OPENEXR_INSTALL_DEVELOPER_TOOLS OFF CACHE BOOL "" FORCE)
set(OPENEXR_INSTALL_PKG_CONFIG OFF CACHE BOOL "" FORCE)
set(OPENEXR_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
set(OPENEXR_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(OPENEXR_BUILD_PYTHON OFF CACHE BOOL "" FORCE)
set(OPENEXR_BUILD_OSS_FUZZ OFF CACHE BOOL "" FORCE)
set(OPENEXR_TEST_LIBRARIES OFF CACHE BOOL "" FORCE)
set(OPENEXR_TEST_TOOLS OFF CACHE BOOL "" FORCE)
set(OPENEXR_FORCE_INTERNAL_IMATH ON CACHE BOOL "" FORCE)
set(IMATH_INSTALL OFF CACHE BOOL "" FORCE)
set(IMATH_INSTALL_PKG_CONFIG OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
    SDL3
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG release-3.4.12
    GIT_SHALLOW TRUE
)
FetchContent_Declare(
    glm
    GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG 1.0.1
    GIT_SHALLOW TRUE
)
FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.12.0
    GIT_SHALLOW TRUE
)
FetchContent_Declare(
    DearImGui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.92.8-docking
    GIT_SHALLOW TRUE
)
FetchContent_Declare(
    ImGuizmo
    GIT_REPOSITORY https://github.com/CedricGuillemet/ImGuizmo.git
    GIT_TAG 1.10
    GIT_SHALLOW TRUE
)
FetchContent_Declare(
    assimp
    GIT_REPOSITORY https://github.com/assimp/assimp.git
    GIT_TAG v6.0.5
    GIT_SHALLOW TRUE
)
FetchContent_Declare(
    OpenEXR
    GIT_REPOSITORY
        https://github.com/AcademySoftwareFoundation/openexr.git
    GIT_TAG v3.4.13
    GIT_SHALLOW TRUE
)
set(MESHOPT_BUILD_DEMO OFF CACHE BOOL "" FORCE)
set(MESHOPT_BUILD_GLTFPACK OFF CACHE BOOL "" FORCE)
set(MESHOPT_BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(meshoptimizer
    GIT_REPOSITORY https://github.com/zeux/meshoptimizer.git
    GIT_TAG 6daea4695c48338363b08022d2fb15deaef6ac09
)
FetchContent_Declare(
    miniaudio
    GIT_REPOSITORY https://github.com/mackron/miniaudio.git
    GIT_TAG 0.11.25
    GIT_SHALLOW TRUE
)
FetchContent_Declare(
    bc7enc_rdo
    GIT_REPOSITORY https://github.com/richgel999/bc7enc_rdo.git
    GIT_TAG b9438627eef73a1157e84201b6fa6eb2ffd6d9f0
)

FetchContent_MakeAvailable(glm nlohmann_json)
if(VCR_HAS_content)
    FetchContent_MakeAvailable(assimp meshoptimizer)
endif()
if(VCR_MODULE_CONTENT STREQUAL "builtin")
    FetchContent_MakeAvailable(OpenEXR)
endif()
if(VCR_RENDER_PROVIDER)
    FetchContent_MakeAvailable(SDL3)
endif()
if(VCR_RENDER_PROVIDER AND VCR_HAS_authoring)
    FetchContent_GetProperties(DearImGui)
    if(NOT dearimgui_POPULATED)
        FetchContent_Populate(DearImGui)
    endif()
    FetchContent_GetProperties(ImGuizmo)
    if(NOT imguizmo_POPULATED)
        FetchContent_Populate(ImGuizmo)
    endif()
endif()

if(VCR_MODULE_AUDIO_CONTENT STREQUAL "builtin" OR (VCR_HAS_audio AND VCR_MODULE_AUDIO STREQUAL "builtin"))
    FetchContent_GetProperties(miniaudio)
    if(NOT miniaudio_POPULATED)
        FetchContent_Populate(miniaudio)
    endif()
endif()

if(VCR_MODULE_CONTENT STREQUAL "builtin")
    FetchContent_Declare(bcdec
        GIT_REPOSITORY https://github.com/iOrange/bcdec.git
        GIT_TAG 80859ed3b7afb1c527a2a99d70c61457bea72d0c
        SOURCE_SUBDIR header_only)
    FetchContent_MakeAvailable(bcdec)
    FetchContent_GetProperties(bc7enc_rdo)
    if(NOT bc7enc_rdo_POPULATED)
        FetchContent_Populate(bc7enc_rdo)
    endif()
endif()

if(VCR_RENDER_PROVIDER AND VCR_HAS_authoring)
    add_library(vcr_imgui STATIC
        "${dearimgui_SOURCE_DIR}/imgui.cpp"
        "${dearimgui_SOURCE_DIR}/imgui_draw.cpp"
        "${dearimgui_SOURCE_DIR}/imgui_tables.cpp"
        "${dearimgui_SOURCE_DIR}/imgui_widgets.cpp"
        "${dearimgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp"
        "${imguizmo_SOURCE_DIR}/src/ImGuizmo.cpp"
    )
    target_include_directories(vcr_imgui PUBLIC
        "${dearimgui_SOURCE_DIR}"
        "${dearimgui_SOURCE_DIR}/backends"
        "${imguizmo_SOURCE_DIR}/src"
    )
    target_link_libraries(vcr_imgui PUBLIC SDL3::SDL3-static)
endif()

find_package(Threads REQUIRED)

if(VCR_MODULE_CONTENT STREQUAL "builtin")
    add_library(vcr_bc7enc STATIC
        "${bc7enc_rdo_SOURCE_DIR}/bc7enc.cpp"
        "${bc7enc_rdo_SOURCE_DIR}/bc7decomp.cpp"
        "${bc7enc_rdo_SOURCE_DIR}/rgbcx.cpp"
    )
    target_include_directories(vcr_bc7enc SYSTEM PUBLIC
        "${bc7enc_rdo_SOURCE_DIR}"
    )
    set_source_files_properties(
        "${bc7enc_rdo_SOURCE_DIR}/bc7enc.cpp"
        "${bc7enc_rdo_SOURCE_DIR}/bc7decomp.cpp"
        "${bc7enc_rdo_SOURCE_DIR}/rgbcx.cpp"
        PROPERTIES COMPILE_OPTIONS "$<IF:$<CXX_COMPILER_ID:MSVC>,/W0,-w>"
    )
endif()

add_library(vcr_engine SHARED src/job_system.cpp src/crash_log.cpp)
add_library(vcr::engine ALIAS vcr_engine)
target_compile_features(vcr_engine PUBLIC cxx_std_23)
set_target_properties(vcr_engine PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF
    WINDOWS_EXPORT_ALL_SYMBOLS ON
    OUTPUT_NAME "vcr_engine"
    DEBUG_POSTFIX "d"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib"
    ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib"
)
target_include_directories(vcr_engine PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
target_compile_definitions(vcr_engine
    PUBLIC
        GLM_FORCE_DEPTH_ZERO_TO_ONE
        GLM_FORCE_RADIANS
    PRIVATE
        "VCR_VALIDATION_DEFAULT=$<IF:$<OR:$<BOOL:${VCR_ENABLE_VALIDATION}>,$<CONFIG:Debug>>,1,0>"
)
target_link_libraries(vcr_engine
    PUBLIC
        glm::glm
        nlohmann_json::nlohmann_json
        Threads::Threads
)
if(WIN32)
    target_link_libraries(vcr_engine PRIVATE shell32 dbghelp)
elseif(UNIX AND NOT APPLE)
    target_link_libraries(vcr_engine PRIVATE m dl)
endif()
if(MSVC)
    target_compile_options(vcr_engine PRIVATE
        $<$<COMPILE_LANGUAGE:CXX>:/W4;/permissive-;/Zc:preprocessor;/GR-;/EHsc>
    )
    if(VCR_WARNINGS_AS_ERRORS)
        target_compile_options(vcr_engine PRIVATE
            $<$<COMPILE_LANGUAGE:CXX>:/WX>
        )
    endif()
else()
    target_compile_options(vcr_engine PRIVATE
        $<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic;-Wconversion;-Wshadow;-fno-rtti>
    )
    if(VCR_WARNINGS_AS_ERRORS)
        target_compile_options(vcr_engine PRIVATE
            $<$<COMPILE_LANGUAGE:CXX>:-Werror>
        )
    endif()
endif()

if(VCR_HAS_content)
    add_library(vcr_stb INTERFACE)
    target_include_directories(vcr_stb SYSTEM INTERFACE "${assimp_SOURCE_DIR}/contrib/stb")
endif()
foreach(module IN ITEMS content scene physics audio_content audio gameplay authoring)
    if(VCR_HAS_${module})
        add_subdirectory("${VCR_SOURCE_${module}}" "modules/${module}")
    endif()
endforeach()

if(VCR_HAS_audio_content AND NOT VCR_HAS_audio)
    target_sources(vcr_engine PRIVATE modules/audio_disabled/audio_engine.cpp)
endif()

if(VCR_RENDER_PROVIDER)
    add_library(vcr_window_icon STATIC src/window_icon_sdl.cpp)
    target_link_libraries(vcr_window_icon PUBLIC vcr_engine SDL3::SDL3-static)
    vcr_apply_cxx_warning_flags(vcr_window_icon)
endif()

if(VCR_HAS_authoring)
    if(NOT TARGET vcr_asset_import)
        message(FATAL_ERROR "The authoring module must supply the vcr_asset_import library")
    endif()

    # Project preparation scripts use this tool from a normal Windows build.
    add_executable(vcr_open_level tools/open_level_generator.cpp)
    target_link_libraries(vcr_open_level PRIVATE vcr_engine)
    set_target_properties(vcr_open_level PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    vcr_apply_cxx_warning_flags(vcr_open_level)

    add_executable(vcr_asset_lod_cooker
        tools/asset_lod_cooker.cpp
    )
    target_link_libraries(vcr_asset_lod_cooker PRIVATE
        vcr_engine meshoptimizer nlohmann_json::nlohmann_json)
    set_target_properties(vcr_asset_lod_cooker PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    vcr_apply_cxx_warning_flags(vcr_asset_lod_cooker)

    add_executable(vcr_content_cooker
        tools/vcr_content_cooker.cpp
    )
    target_link_libraries(vcr_content_cooker PRIVATE
        vcr_engine
        vcr_asset_import
        glm::glm
        nlohmann_json::nlohmann_json
        Threads::Threads
    )
    set_target_properties(vcr_content_cooker PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    )
    if(MSVC)
        target_compile_options(vcr_content_cooker PRIVATE
            /W4 /permissive- /Zc:preprocessor /GR- /EHsc
        )
        if(VCR_WARNINGS_AS_ERRORS)
            target_compile_options(vcr_content_cooker PRIVATE /WX)
        endif()
    else()
        target_compile_options(vcr_content_cooker PRIVATE
            -Wall -Wextra -Wpedantic -Wconversion -Wshadow -fno-rtti
        )
        if(VCR_WARNINGS_AS_ERRORS)
            target_compile_options(vcr_content_cooker PRIVATE -Werror)
        endif()
    endif()
endif()

include(cmake/VcrRenderRuntime.cmake)
if(VCR_RENDER_PROVIDER STREQUAL "vulkan")
    add_subdirectory(plugins/render_vulkan)
elseif(VCR_RENDER_PROVIDER)
    add_subdirectory("${VCR_RENDER_PROVIDER}" plugins/external_renderer)
endif()

if(VCR_HAS_gameplay)
    include(cmake/VcrFramePlugins.cmake)
    vcr_build_frame_plugins()
endif()

if(VCR_HAS_gameplay AND NOT VCR_RENDER_PROVIDER)
    add_executable(vcr_headless src/headless_main.cpp)
    target_link_libraries(vcr_headless PRIVATE vcr::engine vcr_frame_plugins)
    vcr_apply_cxx_warning_flags(vcr_headless)
    set_target_properties(vcr_headless PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
endif()

if(VCR_RENDER_PROVIDER)
    if(NOT TARGET vcr::render OR NOT TARGET vcr_runtime_assets)
        message(FATAL_ERROR "A renderer must supply vcr::render and vcr_runtime_assets")
    endif()
    if(VCR_HAS_authoring AND TARGET vcr::render_gui)
        add_library(vcr_studio STATIC src/editor_ui_kit.cpp)
        target_link_libraries(vcr_studio PUBLIC vcr::render_gui vcr_window_icon)
        vcr_apply_cxx_warning_flags(vcr_studio)
        add_library(vcr::studio ALIAS vcr_studio)
    elseif(VCR_HAS_authoring)
        message(STATUS "Renderer has no GUI adapter; omitting the editor and graphical tools")
    endif()

    if(VCR_HAS_gameplay)
        add_executable(vulkan_cube src/main.cpp src/application.cpp src/mcp_server.cpp resources/vulkan_cube.rc)
        vcr_configure_host(vulkan_cube)
        target_compile_definitions(vulkan_cube PRIVATE VCR_GAME_RUNTIME_ONLY=1)
        target_link_libraries(vulkan_cube PRIVATE vcr::render vcr_frame_plugins vcr_window_icon shell32)
        add_custom_target(Shipping DEPENDS vulkan_cube)
    endif()
    if(TARGET vcr::studio)
        add_executable(vulkan_editor src/editor_main.cpp src/editor_application.cpp src/editor_ui.cpp
            src/world_surface.cpp src/mcp_server.cpp resources/vulkan_editor.rc)
        vcr_configure_host(vulkan_editor)
        target_link_libraries(vulkan_editor PRIVATE vcr::studio vcr_frame_plugins vcr_asset_import shell32)
        foreach(tool IN ITEMS project_manager icon_tool)
            add_executable(vulkan_${tool} src/${tool}_main.cpp src/${tool}_application.cpp resources/vulkan_${tool}.rc)
            vcr_configure_host(vulkan_${tool})
            target_link_libraries(vulkan_${tool} PRIVATE vcr::studio shell32)
        endforeach()
    endif()
endif()

if(WIN32)
    add_custom_target(vcr_clang_tidy
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
            "${CMAKE_CURRENT_SOURCE_DIR}/scripts/analyze_windows.ps1"
            -Tool ClangTidy -BuildTree "${CMAKE_BINARY_DIR}"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        USES_TERMINAL VERBATIM)
    add_custom_target(vcr_msvc_analyze
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
            "${CMAKE_CURRENT_SOURCE_DIR}/scripts/analyze_windows.ps1"
            -Tool MSVC -BuildTree "${CMAKE_BINARY_DIR}"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        USES_TERMINAL VERBATIM)
endif()
if(TARGET vulkan_cube)
    add_dependencies(vulkan_cube vcr_runtime_assets)
endif()
if(TARGET vulkan_editor)
    add_dependencies(vulkan_editor vcr_runtime_assets)
    add_dependencies(vulkan_project_manager vcr_runtime_assets)
    add_dependencies(vulkan_icon_tool vcr_runtime_assets)
endif()

if(PROJECT_IS_TOP_LEVEL)
    include(CTest)
    if(BUILD_TESTING)
        include(cmake/EngineTests.cmake)
    endif()
endif()

set(VCR_PROJECTS "projects/vegetation_studio;projects/character_studio" CACHE STRING
    "Optional application project directories (semicolon-separated)")
if(TARGET vcr::studio)
    foreach(source IN LISTS VCR_PROJECTS)
        get_filename_component(project_name "${source}" NAME)
        add_subdirectory("${source}" "projects/${project_name}")
    endforeach()
endif()
