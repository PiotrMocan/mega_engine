if(NOT TARGET vcr::render OR NOT VCR_HAS_audio)
    return()
endif()

add_library(vcr_weather_audio INTERFACE)
target_include_directories(vcr_weather_audio INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(vcr_weather_audio INTERFACE vcr::render vcr::engine)
vcr_register_frame_plugin(vcr_weather_audio weather_audio.hpp vcr::WeatherAudio)
