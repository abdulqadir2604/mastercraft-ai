juce_add_plugin(MastercraftCompanion
    COMPANY_NAME "MASTERCRAFT AI"
    BUNDLE_ID "ai.mastercraft.companion"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE McAi
    PLUGIN_CODE McV3
    FORMATS VST3
    PRODUCT_NAME "MASTERCRAFT Companion"
)

target_sources(MastercraftCompanion
    PRIVATE
        src/PluginProcessor.cpp
        src/PluginEditor.cpp
)

target_include_directories(MastercraftCompanion
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_definitions(MastercraftCompanion
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(MastercraftCompanion
    PRIVATE
        mastercraft_common
        mastercraft_ipc
        juce::juce_audio_utils
        juce::juce_audio_processors
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)
