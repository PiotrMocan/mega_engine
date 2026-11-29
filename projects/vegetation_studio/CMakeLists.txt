cmake_minimum_required(VERSION 3.22)
project(vegetation_studio LANGUAGES C CXX)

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

add_library(vegetation_studio_authoring STATIC
    src/vegetation_generator.cpp
    src/vegetation_surface_picker.cpp
)
target_include_directories(vegetation_studio_authoring PUBLIC src)
target_link_libraries(vegetation_studio_authoring PUBLIC vcr::engine PRIVATE vcr_stb)
vcr_apply_cxx_warning_flags(vegetation_studio_authoring)

add_executable(vulkan_vegetation_studio
    src/vegetation_studio_application.cpp
    src/vegetation_studio_main.cpp
    src/vegetation_studio_mcp.cpp
    resources/vulkan_vegetation_studio.rc
)
target_link_libraries(vulkan_vegetation_studio PRIVATE vegetation_studio_authoring vcr::studio)
vcr_configure_host(vulkan_vegetation_studio)

add_custom_target(vegetation_studio_assets
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/assets" "${CMAKE_BINARY_DIR}/bin/vegetation_studio"
    VERBATIM)
add_dependencies(vulkan_vegetation_studio vegetation_studio_assets vcr_runtime_assets)

if(BUILD_TESTING)
    add_executable(vcr_vegetation_studio_tests tests/vegetation_studio_tests.cpp)
    target_link_libraries(vcr_vegetation_studio_tests PRIVATE vegetation_studio_authoring meshoptimizer shell32)
    set_target_properties(vcr_vegetation_studio_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    vcr_apply_cxx_warning_flags(vcr_vegetation_studio_tests)
    add_dependencies(vcr_vegetation_studio_tests vulkan_vegetation_studio)
    add_test(NAME vcr_vegetation_studio_tests COMMAND vcr_vegetation_studio_tests)
endif()
