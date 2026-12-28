add_library(mastercraft_audio STATIC
    src/audio_importer.cpp
    src/audio_engine.cpp
    src/waveform_summary.cpp
)

target_include_directories(mastercraft_audio
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_definitions(mastercraft_audio
    PUBLIC
        JUCE_USE_FLAC=1
        JUCE_USE_MP3AUDIOFORMAT=1
        JUCE_USE_CURL=0
        JUCE_WEB_BROWSER=0
)

target_link_libraries(mastercraft_audio
    PUBLIC
        mastercraft_common
        juce::juce_audio_basics
        juce::juce_audio_devices
        juce::juce_audio_formats
)

target_compile_features(mastercraft_audio PUBLIC cxx_std_20)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(mastercraft_audio PRIVATE -Wall -Wextra -Wpedantic)
endif()
