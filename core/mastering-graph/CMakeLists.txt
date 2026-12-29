add_library(mastercraft_mastering_graph STATIC
    src/mastering_chain.cpp
    src/chain_presets.cpp
)

target_include_directories(mastercraft_mastering_graph
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_definitions(mastercraft_mastering_graph
    PUBLIC
        JUCE_USE_CURL=0
        JUCE_WEB_BROWSER=0
)

target_link_libraries(mastercraft_mastering_graph
    PUBLIC
        mastercraft_common
        mastercraft_audio
        mastercraft_plugin_host
        juce::juce_audio_basics
        juce::juce_audio_processors
)

target_compile_features(mastercraft_mastering_graph PUBLIC cxx_std_20)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(mastercraft_mastering_graph PRIVATE -Wall -Wextra -Wpedantic)
endif()
