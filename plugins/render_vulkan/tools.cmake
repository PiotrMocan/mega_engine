# Explicit GPU numerical gate; ordinary CPU CTest does not silently require a GPU.
add_executable(vcr_tone_mapping_gpu_tests EXCLUDE_FROM_ALL
    "${VCR_ENGINE_SOURCE}/tests/tone_mapping_gpu_tests.cpp" vulkan_context.cpp vma.cpp gpu_buffer.cpp)
vcr_configure_executable(vcr_tone_mapping_gpu_tests 0)
target_compile_definitions(vcr_tone_mapping_gpu_tests PRIVATE
    "VCR_TONE_MAPPING_TEST_SPV=\"${VCR_ENGINE_SOURCE}/shaders/spv/tone_mapping_reference.comp.spv\"")
# Explicit exposure histogram/adaptation numeric gate; ordinary CTest stays CPU-only.
add_executable(vcr_exposure_gpu_tests EXCLUDE_FROM_ALL
    "${VCR_ENGINE_SOURCE}/tests/exposure_gpu_tests.cpp" vulkan_context.cpp vma.cpp gpu_buffer.cpp)
vcr_configure_executable(vcr_exposure_gpu_tests 0)
target_compile_definitions(vcr_exposure_gpu_tests PRIVATE
    "VCR_EXPOSURE_TEST_SPV=\"${VCR_ENGINE_SOURCE}/shaders/spv/exposure_reference.comp.spv\"")
# Explicit material numeric/ABI gate; never part of the ordinary CPU CTest run.
add_executable(vcr_material_gpu_tests EXCLUDE_FROM_ALL
    "${VCR_ENGINE_SOURCE}/tests/material_gpu_tests.cpp" vulkan_context.cpp vma.cpp gpu_buffer.cpp)
vcr_configure_executable(vcr_material_gpu_tests 0)
target_compile_definitions(vcr_material_gpu_tests PRIVATE
    "VCR_MATERIAL_TEST_SPV=\"${VCR_ENGINE_SOURCE}/shaders/spv/material_reference.comp.spv\"")
add_executable(vcr_lod_fade_gpu_tests EXCLUDE_FROM_ALL
    "${VCR_ENGINE_SOURCE}/tests/lod_fade_gpu_tests.cpp" vulkan_context.cpp vma.cpp gpu_buffer.cpp)
vcr_configure_executable(vcr_lod_fade_gpu_tests 0)
target_compile_definitions(vcr_lod_fade_gpu_tests PRIVATE
    "VCR_LOD_FADE_TEST_SPV=\"${VCR_ENGINE_SOURCE}/shaders/spv/lod_fade_reference.comp.spv\"")
# Explicit 3D LUT interpolation gate; ordinary CPU CTest never requires a GPU.
add_executable(vcr_color_grading_gpu_tests EXCLUDE_FROM_ALL
    "${VCR_ENGINE_SOURCE}/tests/color_grading_gpu_tests.cpp" vulkan_context.cpp vma.cpp
    gpu_buffer.cpp gpu_texture.cpp)
vcr_configure_executable(vcr_color_grading_gpu_tests 0)
target_compile_definitions(vcr_color_grading_gpu_tests PRIVATE
    "VCR_COLOR_GRADING_TEST_SPV=\"${VCR_ENGINE_SOURCE}/shaders/spv/color_grading_reference.comp.spv\"")
