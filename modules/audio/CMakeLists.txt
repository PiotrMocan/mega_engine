target_sources(vcr_engine PRIVATE audio_engine.cpp)
target_include_directories(vcr_engine PRIVATE "${VCR_ENGINE_SOURCE}/modules/audio_content")

foreach(effect IN ITEMS thunder rain)
    set(bank "${VCR_ENGINE_SOURCE}/resources/audio/${effect}.flac")
    set(source "${CMAKE_CURRENT_BINARY_DIR}/generated/${effect}_recordings.cpp")
    add_custom_command(OUTPUT "${source}"
        COMMAND "${CMAKE_COMMAND}" "-DINPUT=${bank}" "-DOUTPUT=${source}" "-DEFFECT=${effect}"
                -P "${VCR_ENGINE_SOURCE}/cmake/embed_weather_audio.cmake"
        DEPENDS "${bank}" "${VCR_ENGINE_SOURCE}/cmake/embed_weather_audio.cmake"
        VERBATIM)
    list(APPEND banks "${source}")
endforeach()

add_custom_target(vcr_weather_banks DEPENDS "${banks}")
add_dependencies(vcr_engine vcr_weather_banks)
target_sources(vcr_engine PRIVATE ${banks})
