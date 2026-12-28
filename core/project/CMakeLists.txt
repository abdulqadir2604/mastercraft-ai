find_package(SQLite3 REQUIRED)

add_library(mastercraft_project STATIC
    src/project_repository.cpp
)

target_include_directories(mastercraft_project
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_definitions(mastercraft_project
    PUBLIC
        JUCE_USE_CURL=0
        JUCE_WEB_BROWSER=0
)

target_link_libraries(mastercraft_project
    PUBLIC
        mastercraft_common
        mastercraft_dsp
        mastercraft_mastering_graph
        mastercraft_rendering
        SQLite::SQLite3
)

target_compile_features(mastercraft_project PUBLIC cxx_std_20)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(mastercraft_project PRIVATE -Wall -Wextra -Wpedantic)
endif()
