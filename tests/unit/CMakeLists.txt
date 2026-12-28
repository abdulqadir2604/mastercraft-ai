add_executable(mastercraft_unit_tests
    test_common.cpp
    test_audio.cpp
    test_dsp.cpp
    test_mastering_suite.cpp
)

target_link_libraries(mastercraft_unit_tests
    PRIVATE
        mastercraft_common
        mastercraft_audio
        mastercraft_dsp
        mastercraft_native_processors
        mastercraft_plugin_host
        mastercraft_mastering_graph
        mastercraft_ai_orchestrator
        mastercraft_rendering
        mastercraft_project
        mastercraft_ipc
        GTest::gtest_main
)

target_compile_definitions(mastercraft_unit_tests
    PRIVATE
        MASTERCRAFT_BUILD_DIR="${CMAKE_BINARY_DIR}"
)

include(GoogleTest)
gtest_discover_tests(mastercraft_unit_tests)
