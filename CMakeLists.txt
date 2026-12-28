cmake_minimum_required(VERSION 3.22)

project(MastercraftAI VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(MASTERCRAFT_BUILD_TESTS "Build automated unit and integration tests" ON)
option(MASTERCRAFT_BUILD_DESKTOP "Build MASTERCRAFT Studio desktop application" ON)
option(MASTERCRAFT_BUILD_COMPANION_VST3 "Build MASTERCRAFT Companion VST3 plugin" ON)

include(FetchContent)

# JUCE (GPLv3) - includes bundled VST3 SDK headers for VST3 hosting & plugin builds
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.6
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(JUCE)

# nlohmann/json (MIT)
FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.3
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(nlohmann_json)

# Core libraries
add_subdirectory(core/common)
add_subdirectory(core/audio)
add_subdirectory(core/dsp)
add_subdirectory(core/native-processors)
add_subdirectory(core/plugin-host)
add_subdirectory(core/mastering-graph)
add_subdirectory(core/ai-orchestrator)
add_subdirectory(core/rendering)
add_subdirectory(core/project)
add_subdirectory(core/ipc)

# Applications
if(MASTERCRAFT_BUILD_DESKTOP)
    add_subdirectory(apps/desktop)
endif()

if(MASTERCRAFT_BUILD_COMPANION_VST3)
    add_subdirectory(apps/companion-vst3)
endif()

# Tests
if(MASTERCRAFT_BUILD_TESTS)
    enable_testing()
    FetchContent_Declare(
        googletest
        GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG v1.15.2
        GIT_SHALLOW TRUE
    )
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
    add_subdirectory(tests/unit)
endif()
