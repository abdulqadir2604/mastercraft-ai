add_library(mastercraft_common STATIC
    src/logger.cpp
    src/config.cpp
    src/uuid.cpp
)

target_include_directories(mastercraft_common
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(mastercraft_common
    PUBLIC
        nlohmann_json::nlohmann_json
)

target_compile_features(mastercraft_common PUBLIC cxx_std_20)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(mastercraft_common PRIVATE -Wall -Wextra -Wpedantic)
endif()
