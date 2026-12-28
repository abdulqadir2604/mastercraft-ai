add_library(mastercraft_ipc STATIC
    src/ipc_transport.cpp
)

target_include_directories(mastercraft_ipc
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(mastercraft_ipc
    PUBLIC
        mastercraft_common
)

target_compile_features(mastercraft_ipc PUBLIC cxx_std_20)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(mastercraft_ipc PRIVATE -Wall -Wextra -Wpedantic)
endif()
