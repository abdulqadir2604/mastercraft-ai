#pragma once

#include "WaveformView.hpp"
#include "mastercraft/ai/ai_provider.hpp"
#include "mastercraft/ai/command_validator.hpp"
#include "mastercraft/ai/feedback_loop.hpp"
#include "mastercraft/audio/audio_engine.hpp"
#include "mastercraft/audio/audio_importer.hpp"
#include "mastercraft/dsp/dsp_analyzer.hpp"
#include "mastercraft/ipc/ipc_transport.hpp"
#include "mastercraft/mastering/chain_presets.hpp"
#include "mastercraft/mastering/mastering_chain.hpp"
#include "mastercraft/plugins/vst3_plugin_host.hpp"
#include "mastercraft/project/project_repository.hpp"
#include "mastercraft/rendering/offline_renderer.hpp"

#include <juce_gui_extra/juce_gui_extra.h>
#include <filesystem>
#include <memory>
#include <optional>

class MainComponent : public juce::Component, private juce::Timer {
public:
    MainComponent();
    ~MainComponent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void timerCallback() override;
    void open_import_dialog();
    void load_audio_file(const std::filesystem::path& path);
    void run_dsp_analysis();
    void load_reference_dialog();
    void scan_vst3_plugins();
    void generate_ai_plan();
    void approve_and_apply_plan();
    void apply_selected_preset();
    void export_master_dialog();
    void update_transport_ui();
    void refresh_chain_box();

    mastercraft::audio::AudioImporter audioImporter_;
    mastercraft::audio::AudioEngine audioEngine_;
    mastercraft::dsp::DspAnalyzer dspAnalyzer_;
    mastercraft::plugins::Vst3PluginHost pluginHost_;
    mastercraft::mastering::MasteringChain masteringChain_;
    mastercraft::ai::LocalDiagnosticAdvisor localAdvisor_;
    mastercraft::ai::GeminiAiProvider geminiProvider_;
    mastercraft::ai::CommandValidator commandValidator_;
    mastercraft::ai::DspFeedbackLoop feedbackLoop_;
    mastercraft::rendering::OfflineRenderer offlineRenderer_;
    mastercraft::ipc::LocalIpcTransport ipcServer_;
    std::unique_ptr<mastercraft::project::ProjectRepository> projectRepo_;

    std::filesystem::path currentAudioPath_;
    std::string currentProjectId_;
    std::optional<mastercraft::dsp::AnalysisReport> lastAnalysis_;
    std::optional<mastercraft::dsp::AnalysisReport> referenceAnalysis_;
    std::optional<mastercraft::ai::MasteringPlan> pendingPlan_;
    int feedbackIteration_{0};
    std::unique_ptr<juce::FileChooser> fileChooser_;

    juce::Label titleLabel_;
    juce::TextButton importButton_{"Import Audio..."};
    juce::TextButton analyzeButton_{"Analyze Mix"};
    juce::TextButton referenceButton_{"Compare Ref..."};
    juce::TextButton scanVst3Button_{"Scan VST3s"};
    juce::TextButton aiPlanButton_{"AI Master Plan"};
    juce::TextButton approveButton_{"Approve & Apply"};
    juce::TextButton exportButton_{"Export Master..."};
    juce::Label metadataLabel_;

    WaveformView waveformView_;
    juce::ComboBox presetSelector_;
    juce::TextButton applyPresetButton_{"Apply Built-In Chain"};
    juce::TextEditor chainBox_;
    juce::TextEditor analysisReportBox_;

    juce::TextButton playPauseButton_{"Play"};
    juce::TextButton stopButton_{"Stop"};
    juce::ToggleButton loopToggle_{"Loop"};
    juce::ToggleButton bypassToggle_{"Bypass Chain"};
    juce::Label timeLabel_;
    juce::Label meterLabel_;
    juce::Label gainLabel_;
    juce::Slider gainSlider_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainComponent)
};
