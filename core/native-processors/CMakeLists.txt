add_library(mastercraft_native_processors STATIC
    src/native_processors.cpp
)

target_include_directories(mastercraft_native_processors
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_definitions(mastercraft_native_processors
    PUBLIC
        JUCE_USE_CURL=0
        JUCE_WEB_BROWSER=0
)

target_link_libraries(mastercraft_native_processors
    PUBLIC
        mastercraft_common
        juce::juce_audio_basics
        juce::juce_audio_processors
        juce::juce_dsp
)

target_compile_features(mastercraft_native_processors PUBLIC cxx_std_20)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(mastercraft_native_processors PRIVATE -Wall -Wextra -Wpedantic)
endif()
