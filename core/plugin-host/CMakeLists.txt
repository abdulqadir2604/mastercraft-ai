add_library(mastercraft_plugin_host STATIC
    src/vst3_plugin_host.cpp
)

target_include_directories(mastercraft_plugin_host
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_definitions(mastercraft_plugin_host
    PUBLIC
        JUCE_PLUGINHOST_VST3=1
        JUCE_USE_CURL=0
        JUCE_WEB_BROWSER=0
)

target_link_libraries(mastercraft_plugin_host
    PUBLIC
        mastercraft_common
        mastercraft_native_processors
        juce::juce_audio_basics
        juce::juce_audio_processors
)

target_compile_features(mastercraft_plugin_host PUBLIC cxx_std_20)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(mastercraft_plugin_host PRIVATE -Wall -Wextra -Wpedantic)
endif()
