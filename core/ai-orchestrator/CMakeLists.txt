find_package(CURL REQUIRED)

add_library(mastercraft_ai_orchestrator STATIC
    src/ai_provider.cpp
    src/command_validator.cpp
    src/feedback_loop.cpp
)

target_include_directories(mastercraft_ai_orchestrator
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_definitions(mastercraft_ai_orchestrator
    PUBLIC
        JUCE_USE_CURL=0
        JUCE_WEB_BROWSER=0
)

target_link_libraries(mastercraft_ai_orchestrator
    PUBLIC
        mastercraft_common
        mastercraft_dsp
        mastercraft_plugin_host
        mastercraft_mastering_graph
        CURL::libcurl
)

target_compile_features(mastercraft_ai_orchestrator PUBLIC cxx_std_20)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(mastercraft_ai_orchestrator PRIVATE -Wall -Wextra -Wpedantic)
endif()
