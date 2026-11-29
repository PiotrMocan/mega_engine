if(VCR_HAS_physics)
    add_executable(vcr_gameplay_tests tests/gameplay_tests.cpp)
    target_link_libraries(vcr_gameplay_tests PRIVATE vcr_engine glm::glm)
    set_target_properties(vcr_gameplay_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    )
    vcr_apply_cxx_warning_flags(vcr_gameplay_tests)
    add_test(NAME vcr_gameplay_tests COMMAND vcr_gameplay_tests)
endif()

if(VCR_HAS_gameplay AND VCR_HAS_audio)
    add_executable(vcr_audio_input_tests tests/audio_input_tests.cpp)
    target_link_libraries(vcr_audio_input_tests PRIVATE
        vcr_engine
        glm::glm
        nlohmann_json::nlohmann_json
        Threads::Threads
    )
    set_target_properties(vcr_audio_input_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    )
    vcr_apply_cxx_warning_flags(vcr_audio_input_tests)
    add_test(NAME vcr_audio_input_tests COMMAND vcr_audio_input_tests)
endif()

add_executable(vcr_fog_tests tests/fog_tests.cpp)
target_include_directories(vcr_fog_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
set_target_properties(vcr_fog_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
vcr_apply_cxx_warning_flags(vcr_fog_tests)
add_test(NAME vcr_fog_tests COMMAND vcr_fog_tests)

add_executable(vcr_packed_model_vertex_tests tests/packed_model_vertex_tests.cpp)
target_include_directories(vcr_packed_model_vertex_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(vcr_packed_model_vertex_tests PRIVATE glm::glm)
set_target_properties(vcr_packed_model_vertex_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
vcr_apply_cxx_warning_flags(vcr_packed_model_vertex_tests)
add_test(NAME vcr_packed_model_vertex_tests COMMAND vcr_packed_model_vertex_tests)

add_executable(vcr_gpu_grass_tests tests/gpu_grass_tests.cpp)
target_include_directories(vcr_gpu_grass_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(vcr_gpu_grass_tests PRIVATE glm::glm)
set_target_properties(vcr_gpu_grass_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
vcr_apply_cxx_warning_flags(vcr_gpu_grass_tests)
add_test(NAME vcr_gpu_grass_tests COMMAND vcr_gpu_grass_tests)

add_executable(vcr_exposure_tests tests/exposure_tests.cpp)
target_include_directories(vcr_exposure_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
set_target_properties(vcr_exposure_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
vcr_apply_cxx_warning_flags(vcr_exposure_tests)
add_test(NAME vcr_exposure_tests COMMAND vcr_exposure_tests)

add_executable(vcr_lod_transition_tests tests/lod_transition_tests.cpp)
target_include_directories(vcr_lod_transition_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
set_target_properties(vcr_lod_transition_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
vcr_apply_cxx_warning_flags(vcr_lod_transition_tests)
add_test(NAME vcr_lod_transition_tests COMMAND vcr_lod_transition_tests)

if(VCR_HAS_scene)
    add_executable(vcr_lighting_tests tests/lighting_tests.cpp)
    target_link_libraries(vcr_lighting_tests PRIVATE vcr_engine glm::glm)
    set_target_properties(vcr_lighting_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    )
    vcr_apply_cxx_warning_flags(vcr_lighting_tests)
    add_test(NAME vcr_lighting_tests COMMAND vcr_lighting_tests)
endif()

if(VCR_HAS_physics)
    add_executable(vcr_runtime_tests tests/runtime_scene_tests.cpp)
    target_link_libraries(vcr_runtime_tests PRIVATE vcr_engine glm::glm meshoptimizer Threads::Threads)
    set_target_properties(vcr_runtime_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    )
    vcr_apply_cxx_warning_flags(vcr_runtime_tests)
    add_test(NAME vcr_runtime_tests COMMAND vcr_runtime_tests)
endif()

if(VCR_HAS_authoring)
    add_executable(vcr_core_tests tests/core_tests.cpp)
    target_compile_definitions(vcr_core_tests PRIVATE VCR_VALIDATION_DEFAULT=0)
    target_link_libraries(
        vcr_core_tests PRIVATE
        vcr_engine
        glm::glm
        nlohmann_json::nlohmann_json
        Threads::Threads
    )
    set_target_properties(vcr_core_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    )
    vcr_apply_cxx_warning_flags(vcr_core_tests)
    add_test(NAME vcr_core_tests COMMAND vcr_core_tests)
endif()

if(VCR_HAS_authoring)
    add_executable(vcr_asset_import_tests
        src/world_surface.cpp
        tests/asset_import_tests.cpp
    )
    target_link_libraries(
        vcr_asset_import_tests PRIVATE
        vcr_engine
        vcr_asset_import
        nlohmann_json::nlohmann_json
    )
    set_target_properties(vcr_asset_import_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    )
    vcr_apply_cxx_warning_flags(vcr_asset_import_tests)
    add_test(
        NAME vcr_asset_import_tests
        COMMAND vcr_asset_import_tests
    )
    if(UNIX)
        # WSL can inherit Windows TEMP paths on DrvFs, whose renameat2
        # implementation does not support RENAME_NOREPLACE. Exercise the
        # Linux atomic publication path on the native temporary filesystem.
        set_tests_properties(vcr_asset_import_tests PROPERTIES
            ENVIRONMENT "TMPDIR=/tmp;TMP=/tmp;TEMP=/tmp"
        )
    endif()
endif()

if(VCR_HAS_content)
    add_executable(vcr_cooked_model_asset_tests
        tests/cooked_model_asset_tests.cpp
    )
    target_link_libraries(
        vcr_cooked_model_asset_tests PRIVATE
        vcr_engine
        nlohmann_json::nlohmann_json
    )
    set_target_properties(vcr_cooked_model_asset_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    )
    vcr_apply_cxx_warning_flags(vcr_cooked_model_asset_tests)
    add_test(
        NAME vcr_cooked_model_asset_tests
        COMMAND vcr_cooked_model_asset_tests
    )
    if(UNIX)
        set_tests_properties(vcr_cooked_model_asset_tests PROPERTIES
            ENVIRONMENT "TMPDIR=/tmp;TMP=/tmp;TEMP=/tmp"
        )
    endif()
endif()

if(VCR_HAS_content AND TARGET OpenEXR::OpenEXR)
    add_executable(vcr_cooked_texture_asset_tests
        tests/cooked_texture_asset_tests.cpp
    )
    target_include_directories(
        vcr_cooked_texture_asset_tests SYSTEM PRIVATE
        "${openexr_SOURCE_DIR}/src/lib/OpenEXR"
        "${openexr_BINARY_DIR}/src/lib/OpenEXR"
        "${openexr_BINARY_DIR}/cmake"
    )
    target_link_libraries(
        vcr_cooked_texture_asset_tests PRIVATE
        vcr_engine
        OpenEXR::OpenEXR
        nlohmann_json::nlohmann_json
    )
    set_target_properties(vcr_cooked_texture_asset_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    )
    vcr_apply_cxx_warning_flags(vcr_cooked_texture_asset_tests)
    add_test(
        NAME vcr_cooked_texture_asset_tests
        COMMAND vcr_cooked_texture_asset_tests
    )
    if(UNIX)
        set_tests_properties(vcr_cooked_texture_asset_tests PROPERTIES
            ENVIRONMENT "TMPDIR=/tmp;TMP=/tmp;TEMP=/tmp"
        )
    endif()
endif()

if(TARGET vulkan_project_manager)
    add_executable(vcr_project_tests tests/project_tests.cpp)
    target_compile_definitions(vcr_project_tests PRIVATE
        VCR_VALIDATION_DEFAULT=0
        "VCR_TEST_ENGINE_ROOT=\"${CMAKE_CURRENT_SOURCE_DIR}\""
    )
    target_link_libraries(
        vcr_project_tests PRIVATE
        vcr_engine
        vcr_window_icon
        SDL3::SDL3-static
        glm::glm
        nlohmann_json::nlohmann_json
        Threads::Threads
    )
    set_target_properties(vcr_project_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    )
    if(WIN32)
        target_link_libraries(vcr_project_tests PRIVATE shell32)
    endif()
    vcr_apply_cxx_warning_flags(vcr_project_tests)
    add_test(NAME vcr_project_tests COMMAND vcr_project_tests)
endif()

if(VCR_HAS_authoring)
    add_executable(vcr_animation_gameplay_tests tests/animation_gameplay_tests.cpp)
    target_link_libraries(vcr_animation_gameplay_tests PRIVATE
        vcr_engine
        glm::glm
        nlohmann_json::nlohmann_json
        Threads::Threads
    )
    set_target_properties(vcr_animation_gameplay_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    )
    vcr_apply_cxx_warning_flags(vcr_animation_gameplay_tests)
    add_test(NAME vcr_animation_gameplay_tests COMMAND vcr_animation_gameplay_tests)
endif()

if(VCR_HAS_authoring)
    add_executable(vcr_sequencer_camera_tests tests/sequencer_camera_tests.cpp)
    target_link_libraries(vcr_sequencer_camera_tests PRIVATE
        vcr_engine
        glm::glm
        nlohmann_json::nlohmann_json
        Threads::Threads
    )
    set_target_properties(vcr_sequencer_camera_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    )
    vcr_apply_cxx_warning_flags(vcr_sequencer_camera_tests)
    add_test(NAME vcr_sequencer_camera_tests COMMAND vcr_sequencer_camera_tests)
endif()

if(TARGET vulkan_cube)
    add_executable(vcr_navigation_ai_tests tests/navigation_ai_tests.cpp)
    target_link_libraries(vcr_navigation_ai_tests PRIVATE
        vcr_engine
        glm::glm
        nlohmann_json::nlohmann_json
        Threads::Threads
    )
    set_target_properties(vcr_navigation_ai_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    )
    if(WIN32)
        target_link_libraries(vcr_navigation_ai_tests PRIVATE shell32)
    endif()
    add_dependencies(vcr_navigation_ai_tests vulkan_cube vcr_runtime_assets)
    vcr_apply_cxx_warning_flags(vcr_navigation_ai_tests)
    add_test(NAME vcr_navigation_ai_tests COMMAND vcr_navigation_ai_tests)
endif()

if(VCR_HAS_authoring)
    add_executable(vcr_engine_gameplay_api_tests tests/engine_gameplay_api_tests.cpp)
    target_compile_definitions(vcr_engine_gameplay_api_tests PRIVATE
        VCR_EDITOR_ENABLED=0
        "VCR_CONTENT_COOKER_BIN=\"$<TARGET_FILE:vcr_content_cooker>\""
    )
    target_link_libraries(vcr_engine_gameplay_api_tests PRIVATE
        vcr_engine
        vcr_asset_import
        glm::glm
        nlohmann_json::nlohmann_json
        Threads::Threads
    )
    set_target_properties(vcr_engine_gameplay_api_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    )
    add_dependencies(vcr_engine_gameplay_api_tests vcr_content_cooker)
    vcr_apply_cxx_warning_flags(vcr_engine_gameplay_api_tests)
    add_test(NAME vcr_engine_gameplay_api_tests COMMAND vcr_engine_gameplay_api_tests)
endif()

if(TARGET vcr::render)
    add_executable(vcr_renderer_skinning_tests tests/renderer_skinning_tests.cpp)
    vcr_configure_host(vcr_renderer_skinning_tests)
    target_link_libraries(vcr_renderer_skinning_tests PRIVATE vcr::render vcr_window_icon)
    add_dependencies(vcr_renderer_skinning_tests vcr_runtime_assets)
    add_test(NAME vcr_renderer_skinning_tests COMMAND vcr_renderer_skinning_tests)
endif()

if(TARGET vulkan_cube)
    add_executable(vcr_game_ui_localization_tests
        tests/game_ui_localization_tests.cpp
    )
    target_compile_definitions(vcr_game_ui_localization_tests PRIVATE
        VCR_VALIDATION_DEFAULT=0
    )
    target_link_libraries(
        vcr_game_ui_localization_tests PRIVATE
        vcr_engine
        vcr_window_icon
        SDL3::SDL3-static
        glm::glm
        nlohmann_json::nlohmann_json
        Threads::Threads
    )
    set_target_properties(vcr_game_ui_localization_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    )
    if(WIN32)
        target_link_libraries(vcr_game_ui_localization_tests PRIVATE shell32)
    endif()
    add_dependencies(vcr_game_ui_localization_tests vulkan_cube vcr_runtime_assets)
    vcr_apply_cxx_warning_flags(vcr_game_ui_localization_tests)
    add_test(NAME vcr_game_ui_localization_tests COMMAND vcr_game_ui_localization_tests)
endif()
