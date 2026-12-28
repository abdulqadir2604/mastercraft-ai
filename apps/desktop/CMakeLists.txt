juce_add_gui_app(MastercraftStudio
    PRODUCT_NAME "MASTERCRAFT Studio"
    COMPANY_NAME "MASTERCRAFT AI"
    BUNDLE_ID "ai.mastercraft.studio"
    VERSION "0.1.0"
)

target_sources(MastercraftStudio
    PRIVATE
        src/main.cpp
        src/MainWindow.cpp
        src/MainComponent.cpp
        src/WaveformView.cpp
)

target_include_directories(MastercraftStudio
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_definitions(MastercraftStudio
    PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_PLUGINHOST_VST3=1
        JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:MastercraftStudio,JUCE_PRODUCT_NAME>"
        JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:MastercraftStudio,JUCE_VERSION>"
)

target_link_libraries(MastercraftStudio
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
        juce::juce_gui_extra
        juce::juce_audio_utils
        juce::juce_audio_processors
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)
