add_library(mastercraft_rendering STATIC
    src/offline_renderer.cpp
)

target_include_directories(mastercraft_rendering
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_definitions(mastercraft_rendering
    PUBLIC
        JUCE_USE_FLAC=1
        JUCE_USE_CURL=0
        JUCE_WEB_BROWSER=0
)

target_link_libraries(mastercraft_rendering
    PUBLIC
        mastercraft_common
        mastercraft_audio
        mastercraft_dsp
        mastercraft_mastering_graph
        juce::juce_audio_formats
)

target_compile_features(mastercraft_rendering PUBLIC cxx_std_20)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(mastercraft_rendering PRIVATE -Wall -Wextra -Wpedantic)
endif()
