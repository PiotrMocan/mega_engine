function(vcr_apply_cxx_warning_flags target)
    if(MSVC)
        target_compile_options(${target} PRIVATE
            /W4 /permissive- /Zc:preprocessor /GR- /EHsc
        )
        if(VCR_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${target} PRIVATE
            -Wall -Wextra -Wpedantic -Wconversion -Wshadow -fno-rtti
        )
        if(VCR_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()
endfunction()

function(vcr_configure_host target)
    vcr_apply_cxx_warning_flags(${target})
    target_compile_features(${target} PRIVATE cxx_std_23)
    target_compile_definitions(${target} PRIVATE VCR_EDITOR_ENABLED=1
        "VCR_BUILD_TYPE=\"$<CONFIG>\""
        "VCR_VALIDATION_DEFAULT=$<IF:$<OR:$<BOOL:${VCR_ENABLE_VALIDATION}>,$<CONFIG:Debug>>,1,0>")
    if(MSVC)
        target_link_options(${target} PRIVATE /STACK:8388608)
        target_include_directories(${target} PRIVATE "$<$<COMPILE_LANGUAGE:RC>:${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../resources>")
    endif()
    set_target_properties(${target} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
endfunction()
