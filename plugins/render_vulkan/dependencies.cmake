FetchContent_Declare(
    VulkanHeaders
    GIT_REPOSITORY https://github.com/KhronosGroup/Vulkan-Headers.git
    GIT_TAG vulkan-sdk-1.3.296.0
    GIT_SHALLOW TRUE
)
FetchContent_Declare(
    volk
    GIT_REPOSITORY https://github.com/zeux/volk.git
    GIT_TAG vulkan-sdk-1.3.296.0
    GIT_SHALLOW TRUE
)
FetchContent_Declare(
    VulkanMemoryAllocator
    GIT_REPOSITORY https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git
    GIT_TAG v3.2.1
    GIT_SHALLOW TRUE
)
if(WIN32 AND MSVC)
    FetchContent_Declare(
        FidelityFXSDK
        GIT_REPOSITORY https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK.git
        GIT_TAG v1.1.4
        GIT_SHALLOW TRUE
    )
endif()
FetchContent_MakeAvailable(VulkanHeaders VulkanMemoryAllocator)

FetchContent_GetProperties(volk)
if(NOT volk_POPULATED)
    FetchContent_Populate(volk)
endif()
set(VCR_HAS_FSR3 OFF)
if(WIN32 AND MSVC)
    FetchContent_GetProperties(FidelityFXSDK)
    if(NOT fidelityfxsdk_POPULATED)
        FetchContent_Populate(FidelityFXSDK)
    endif()

    find_program(VCR_MSVC_LIB_EXECUTABLE NAMES lib.exe lib REQUIRED)
    set(VCR_FFX_RUNTIME_PREFIX "${CMAKE_BINARY_DIR}/ffx-runtime")
    set(VCR_FFX_VULKAN_LIBRARY "${VCR_FFX_RUNTIME_PREFIX}/vulkan-1.lib")
    file(MAKE_DIRECTORY "${VCR_FFX_RUNTIME_PREFIX}")
    execute_process(
        COMMAND
            "${VCR_MSVC_LIB_EXECUTABLE}"
            /nologo
            /machine:x64
            "/def:${VCR_ENGINE_SOURCE}/cmake/vulkan-1.def"
            "/out:${VCR_FFX_VULKAN_LIBRARY}"
        RESULT_VARIABLE VCR_FFX_IMPORT_LIBRARY_RESULT
        OUTPUT_VARIABLE VCR_FFX_IMPORT_LIBRARY_OUTPUT
        ERROR_VARIABLE VCR_FFX_IMPORT_LIBRARY_ERROR
    )
    if(NOT VCR_FFX_IMPORT_LIBRARY_RESULT EQUAL 0)
        message(FATAL_ERROR
            "Failed to create the Vulkan loader import library required by "
            "FidelityFX:\n${VCR_FFX_IMPORT_LIBRARY_OUTPUT}"
            "${VCR_FFX_IMPORT_LIBRARY_ERROR}"
        )
    endif()

    set(
        VCR_FFX_RUNTIME_DLL
        "${fidelityfxsdk_SOURCE_DIR}/ffx-api/bin/amd_fidelityfx_vk.dll"
    )
    ExternalProject_Add(
        vcr_fidelityfx_runtime
        PREFIX "${VCR_FFX_RUNTIME_PREFIX}"
        SOURCE_DIR "${fidelityfxsdk_SOURCE_DIR}/ffx-api"
        BINARY_DIR "${VCR_FFX_RUNTIME_PREFIX}/build"
        DOWNLOAD_COMMAND ""
        UPDATE_COMMAND ""
        PATCH_COMMAND
            "${CMAKE_COMMAND}"
            "-DFFX_SDK_SOURCE_DIR=${fidelityfxsdk_SOURCE_DIR}"
            -P "${VCR_ENGINE_SOURCE}/cmake/patch_fidelityfx_fsr3.cmake"
        CMAKE_GENERATOR "Visual Studio 17 2022"
        CMAKE_GENERATOR_PLATFORM x64
        CMAKE_ARGS
            -DFFX_API_BACKEND=VK_X64
            "-DVulkan_INCLUDE_DIR:PATH=${vulkanheaders_SOURCE_DIR}/include"
            "-DVulkan_LIBRARY:FILEPATH=${VCR_FFX_VULKAN_LIBRARY}"
        BUILD_COMMAND
            "${CMAKE_COMMAND}" --build <BINARY_DIR>
            --config Release --parallel
        INSTALL_COMMAND ""
        BUILD_BYPRODUCTS "${VCR_FFX_RUNTIME_DLL}"
        USES_TERMINAL_BUILD TRUE
    )
    set(VCR_HAS_FSR3 ON)
endif()

add_library(vcr_volk STATIC "${volk_SOURCE_DIR}/volk.c")
target_include_directories(vcr_volk PUBLIC
    "${volk_SOURCE_DIR}"
    "${vulkanheaders_SOURCE_DIR}/include"
)
target_link_libraries(vcr_volk PUBLIC ${CMAKE_DL_LIBS})
add_library(volk::volk ALIAS vcr_volk)
