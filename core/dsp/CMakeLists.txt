add_library(mastercraft_dsp STATIC
    src/loudness_analyzer.cpp
    src/frequency_analyzer.cpp
    src/dynamics_analyzer.cpp
    src/stereo_analyzer.cpp
    src/integrity_analyzer.cpp
    src/dsp_analyzer.cpp
    src/reference_comparator.cpp
)

target_include_directories(mastercraft_dsp
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_definitions(mastercraft_dsp
    PUBLIC
        JUCE_USE_CURL=0
        JUCE_WEB_BROWSER=0
)

target_link_libraries(mastercraft_dsp
    PUBLIC
        mastercraft_common
        mastercraft_audio
        juce::juce_dsp
)

target_compile_features(mastercraft_dsp PUBLIC cxx_std_20)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(mastercraft_dsp PRIVATE -Wall -Wextra -Wpedantic)
endif()
