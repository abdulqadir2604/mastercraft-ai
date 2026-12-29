#include "MainComponent.hpp"

#include "mastercraft/common/logger.hpp"
#include "mastercraft/dsp/reference_comparator.hpp"

#include <iomanip>
#include <sstream>

namespace {

std::string format_time(double seconds) {
    if (seconds < 0.0) seconds = 0.0;
    const int mins = static_cast<int>(seconds) / 60;
    const double secs = seconds - static_cast<double>(mins * 60);
    std::ostringstream oss;
    oss << std::setw(2) << std::setfill('0') << mins << ":"
        << std::fixed << std::setprecision(1) << std::setw(4) << std::setfill('0') << secs;
    return oss.str();
}

}  // namespace

MainComponent::MainComponent() {
    audioEngine_.set_insert_processor(&masteringChain_);
    (void)audioEngine_.initialize_device(2);

    const auto app_data_dir =
        juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
            .getChildFile("MASTERCRAFT_AI");
    pluginHost_.set_cache_directory(
        std::filesystem::path(app_data_dir.getFullPathName().toStdString()));
    (void)pluginHost_.load_cache();

    const auto db_path = std::filesystem::temp_directory_path() / "mastercraft_studio.db";
    projectRepo_ = std::make_unique<mastercraft::project::ProjectRepository>(db_path);
    (void)projectRepo_->initialize();

    (void)ipcServer_.start_server([](const std::string& msg) {
        mastercraft::common::Logger::instance().info("IPC", "Received from Companion VST3: " + msg);
    });

    titleLabel_.setText("MASTERCRAFT Studio", juce::dontSendNotification);
    titleLabel_.setFont(juce::FontOptions(20.0f, juce::Font::bold));
    addAndMakeVisible(titleLabel_);

    importButton_.onClick = [this] { open_import_dialog(); };
    addAndMakeVisible(importButton_);

    analyzeButton_.setEnabled(false);
    analyzeButton_.onClick = [this] { run_dsp_analysis(); };
    addAndMakeVisible(analyzeButton_);

    referenceButton_.setEnabled(false);
    referenceButton_.onClick = [this] { load_reference_dialog(); };
    addAndMakeVisible(referenceButton_);

    scanVst3Button_.onClick = [this] { scan_vst3_plugins(); };
    addAndMakeVisible(scanVst3Button_);

    aiPlanButton_.setEnabled(false);
    aiPlanButton_.onClick = [this] { generate_ai_plan(); };
    addAndMakeVisible(aiPlanButton_);

    approveButton_.setEnabled(false);
    approveButton_.onClick = [this] { approve_and_apply_plan(); };
    addAndMakeVisible(approveButton_);

    exportButton_.setEnabled(false);
    exportButton_.onClick = [this] { export_master_dialog(); };
    addAndMakeVisible(exportButton_);

    metadataLabel_.setText(
        "No audio loaded  |  Catalog: " +
            juce::String(static_cast<int>(pluginHost_.catalog().size())) + " plugins (cached)",
        juce::dontSendNotification);
    metadataLabel_.setColour(juce::Label::textColourId, juce::Colour(0xff9da7b3));
    addAndMakeVisible(metadataLabel_);

    waveformView_.on_seek = [this](double norm) {
        const double dur = audioEngine_.duration_seconds();
        if (dur > 0.0) {
            audioEngine_.seek_seconds(norm * dur);
            update_transport_ui();
        }
    };
    addAndMakeVisible(waveformView_);

    const auto presets = mastercraft::mastering::list_builtin_chain_presets();
    for (size_t i = 0; i < presets.size(); ++i) {
        presetSelector_.addItem(presets[i].name, static_cast<int>(i) + 1);
    }
    presetSelector_.setSelectedId(1, juce::dontSendNotification);
    addAndMakeVisible(presetSelector_);

    applyPresetButton_.onClick = [this] { apply_selected_preset(); };
    addAndMakeVisible(applyPresetButton_);

    chainBox_.setMultiLine(true);
    chainBox_.setReadOnly(true);
    chainBox_.setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xff181b22));
    chainBox_.setColour(juce::TextEditor::textColourId, juce::Colour(0xffc9d1d9));
    addAndMakeVisible(chainBox_);
    refresh_chain_box();

    analysisReportBox_.setMultiLine(true);
    analysisReportBox_.setReadOnly(true);
    analysisReportBox_.setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xff1a1d24));
    analysisReportBox_.setColour(juce::TextEditor::textColourId, juce::Colour(0xffd0d7de));
    analysisReportBox_.setText("1. Import audio\n2. Analyze Mix\n3. Generate AI Master Plan\n4. Approve & Apply\n5. Export Master");
    addAndMakeVisible(analysisReportBox_);

    playPauseButton_.onClick = [this] {
        if (!audioEngine_.has_loaded_audio()) return;
        if (audioEngine_.is_playing()) {
            audioEngine_.pause();
        } else {
            audioEngine_.play();
        }
        update_transport_ui();
    };
    addAndMakeVisible(playPauseButton_);

    stopButton_.onClick = [this] {
        audioEngine_.stop();
        update_transport_ui();
    };
    addAndMakeVisible(stopButton_);

    loopToggle_.onClick = [this] {
        audioEngine_.set_looping(loopToggle_.getToggleState());
    };
    addAndMakeVisible(loopToggle_);

    bypassToggle_.onClick = [this] {
        masteringChain_.set_global_bypass(bypassToggle_.getToggleState());
    };
    addAndMakeVisible(bypassToggle_);

    timeLabel_.setText("00:00.0 / 00:00.0", juce::dontSendNotification);
    timeLabel_.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(timeLabel_);

    meterLabel_.setText("Out: -120.0 dBFS | RMS: -120.0 dBFS", juce::dontSendNotification);
    meterLabel_.setJustificationType(juce::Justification::centred);
    meterLabel_.setColour(juce::Label::textColourId, juce::Colour(0xff58a6ff));
    addAndMakeVisible(meterLabel_);

    gainLabel_.setText("Output Gain", juce::dontSendNotification);
    gainLabel_.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(gainLabel_);

    gainSlider_.setRange(-24.0, 6.0, 0.1);
    gainSlider_.setValue(0.0, juce::dontSendNotification);
    gainSlider_.setTextValueSuffix(" dB");
    gainSlider_.setSliderStyle(juce::Slider::LinearHorizontal);
    gainSlider_.setTextBoxStyle(juce::Slider::TextBoxRight, false, 70, 24);
    gainSlider_.onValueChange = [this] {
        audioEngine_.set_gain_db(static_cast<float>(gainSlider_.getValue()));
    };
    addAndMakeVisible(gainSlider_);

    setSize(1280, 760);
    startTimerHz(30);
}

MainComponent::~MainComponent() {
    stopTimer();
    ipcServer_.stop_server();
    audioEngine_.shutdown_device();
    audioEngine_.set_insert_processor(nullptr);
}

void MainComponent::paint(juce::Graphics& g) {
    g.fillAll(juce::Colour(0xff14161a));
}

void MainComponent::resized() {
    auto area = getLocalBounds().reduced(16);

    auto top_bar = area.removeFromTop(40);
    titleLabel_.setBounds(top_bar.removeFromLeft(195));
    importButton_.setBounds(top_bar.removeFromLeft(110).reduced(3));
    analyzeButton_.setBounds(top_bar.removeFromLeft(100).reduced(3));
    referenceButton_.setBounds(top_bar.removeFromLeft(110).reduced(3));
    scanVst3Button_.setBounds(top_bar.removeFromLeft(95).reduced(3));
    aiPlanButton_.setBounds(top_bar.removeFromLeft(110).reduced(3));
    approveButton_.setBounds(top_bar.removeFromLeft(120).reduced(3));
    exportButton_.setBounds(top_bar.removeFromLeft(115).reduced(3));

    auto meta_bar = area.removeFromTop(24);
    metadataLabel_.setBounds(meta_bar);

    area.removeFromTop(8);
    auto bottom_bar = area.removeFromBottom(48);
    area.removeFromBottom(8);

    auto right_panel = area.removeFromRight(360);
    area.removeFromRight(10);

    auto chain_panel = area.removeFromBottom(165);
    area.removeFromBottom(8);

    waveformView_.setBounds(area);
    auto preset_bar = chain_panel.removeFromTop(30);
    presetSelector_.setBounds(preset_bar.removeFromLeft(340).reduced(0, 2));
    applyPresetButton_.setBounds(preset_bar.removeFromLeft(160).reduced(6, 2));
    chain_panel.removeFromTop(4);
    chainBox_.setBounds(chain_panel);
    analysisReportBox_.setBounds(right_panel);

    playPauseButton_.setBounds(bottom_bar.removeFromLeft(80).reduced(4));
    stopButton_.setBounds(bottom_bar.removeFromLeft(70).reduced(4));
    loopToggle_.setBounds(bottom_bar.removeFromLeft(65).reduced(4));
    bypassToggle_.setBounds(bottom_bar.removeFromLeft(110).reduced(4));
    timeLabel_.setBounds(bottom_bar.removeFromLeft(130).reduced(4));
    meterLabel_.setBounds(bottom_bar.removeFromLeft(240).reduced(4));
    gainSlider_.setBounds(bottom_bar.removeFromRight(220).reduced(4));
    gainLabel_.setBounds(bottom_bar.removeFromRight(80).reduced(4));
}

void MainComponent::timerCallback() {
    update_transport_ui();
}

void MainComponent::open_import_dialog() {
    fileChooser_ = std::make_unique<juce::FileChooser>(
        "Import Audio Mix",
        juce::File::getSpecialLocation(juce::File::userHomeDirectory),
        mastercraft::audio::AudioImporter::supported_extensions_wildcard());

    fileChooser_->launchAsync(
        juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this](const juce::FileChooser& chooser) {
            const auto file = chooser.getResult();
            if (file.existsAsFile()) {
                load_audio_file(std::filesystem::path(file.getFullPathName().toStdString()));
            }
        });
}

void MainComponent::load_audio_file(const std::filesystem::path& path) {
    auto load_res = audioEngine_.load_file(audioImporter_, path);
    if (load_res.is_err()) {
        metadataLabel_.setText("Error: " + juce::String(load_res.error().message), juce::dontSendNotification);
        analyzeButton_.setEnabled(false);
        exportButton_.setEnabled(false);
        return;
    }

    currentAudioPath_ = path;
    feedbackIteration_ = 0;
    lastAnalysis_.reset();
    pendingPlan_.reset();
    analyzeButton_.setEnabled(true);
    referenceButton_.setEnabled(true);
    aiPlanButton_.setEnabled(true);
    approveButton_.setEnabled(false);
    exportButton_.setEnabled(true);

    if (projectRepo_) {
        auto proj = projectRepo_->create_project(path.stem().string(), path);
        if (proj.is_ok()) {
            currentProjectId_ = proj.value().project_id;
        }
    }

    const auto& meta = load_res.value();
    std::ostringstream oss;
    oss << path.filename().string() << "  |  " << meta.format_name << "  |  "
        << static_cast<int>(meta.sample_rate_hz) << " Hz  |  "
        << meta.bit_depth << "-bit  |  "
        << meta.num_channels << " ch  |  "
        << format_time(meta.duration_seconds);
    metadataLabel_.setText(oss.str(), juce::dontSendNotification);

    auto wf_res = mastercraft::audio::compute_waveform_summary(audioImporter_, path, 1024);
    if (wf_res.is_ok()) {
        waveformView_.set_waveform(std::move(wf_res.value()));
    } else {
        waveformView_.clear();
    }

    update_transport_ui();
}

void MainComponent::run_dsp_analysis() {
    if (currentAudioPath_.empty()) return;

    auto res = dspAnalyzer_.analyze_file(audioImporter_, currentAudioPath_, "original_mix");
    if (res.is_err()) {
        analysisReportBox_.setText("Analysis failed: " + juce::String(res.error().message));
        return;
    }

    lastAnalysis_ = res.value();
    if (projectRepo_ && !currentProjectId_.empty()) {
        (void)projectRepo_->save_analysis(currentProjectId_, *lastAnalysis_);
    }

    const auto& r = *lastAnalysis_;
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2)
        << "=== DSP ANALYSIS REPORT ===\n"
        << "LOUDNESS (BS.1770-4)\n"
        << "  Integrated:  " << r.loudness.integrated_lufs << " LUFS\n"
        << "  Short-Term:  " << r.loudness.short_term_max_lufs << " LUFS\n"
        << "  Momentary:   " << r.loudness.momentary_max_lufs << " LUFS\n"
        << "  LRA:         " << r.loudness.loudness_range_lu << " LU\n"
        << "  RMS:         " << r.loudness.rms_dbfs << " dBFS\n"
        << "  Sample Peak: " << r.loudness.sample_peak_dbfs << " dBFS\n"
        << "  True Peak:   " << r.loudness.true_peak_dbtp << " dBTP\n\n"
        << "DYNAMICS\n"
        << "  Crest:       " << r.dynamics.crest_factor_db << " dB\n"
        << "  Macro DR:    " << r.dynamics.macro_dynamic_range_db << " dB\n\n"
        << "FREQUENCY\n"
        << "  Centroid:    " << r.frequency.spectral_centroid_hz << " Hz\n"
        << "  Tilt:        " << r.frequency.spectral_tilt_db_per_oct << " dB/oct\n\n"
        << "STEREO\n"
        << "  Correlation: " << r.stereo.correlation << "\n"
        << "  Width:       " << r.stereo.stereo_width << "\n"
        << "  Mono Compat: " << r.stereo.mono_compatibility_db << " dB\n\n"
        << "STREAMING NORMALIZATION\n";

    for (const auto& sp : mastercraft::dsp::compute_streaming_previews(r)) {
        oss << "  " << sp.platform << " (" << sp.target_lufs << "): "
            << (sp.gain_adjustment_db >= 0.0 ? "+" : "") << sp.gain_adjustment_db << " dB\n";
    }

    if (!r.warnings.empty()) {
        oss << "\nWARNINGS\n";
        for (const auto& w : r.warnings) {
            oss << "  ! " << w << "\n";
        }
    }

    analysisReportBox_.setText(oss.str());
}

void MainComponent::load_reference_dialog() {
    if (!lastAnalysis_.has_value()) {
        run_dsp_analysis();
        if (!lastAnalysis_.has_value()) return;
    }

    fileChooser_ = std::make_unique<juce::FileChooser>(
        "Select Reference Track",
        juce::File::getSpecialLocation(juce::File::userHomeDirectory),
        mastercraft::audio::AudioImporter::supported_extensions_wildcard());

    fileChooser_->launchAsync(
        juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this](const juce::FileChooser& chooser) {
            const auto file = chooser.getResult();
            if (!file.existsAsFile()) return;

            auto ref_res = dspAnalyzer_.analyze_file(
                audioImporter_,
                std::filesystem::path(file.getFullPathName().toStdString()),
                "reference_track");
            if (ref_res.is_err()) {
                analysisReportBox_.setText("Reference analysis failed: " + juce::String(ref_res.error().message));
                return;
            }
            referenceAnalysis_ = ref_res.value();
            const auto cmp = mastercraft::dsp::compare_with_reference(*lastAnalysis_, *referenceAnalysis_);

            std::ostringstream oss;
            oss << std::fixed << std::setprecision(2)
                << "=== REFERENCE COMPARISON ===\n"
                << "Ref File:       " << file.getFileName().toStdString() << "\n"
                << "LUFS Delta:     " << cmp.loudness_delta_lu << " LU\n"
                << "A/B Match Gain: " << cmp.suggested_ab_match_gain_db << " dB\n"
                << "Crest Delta:    " << cmp.crest_factor_delta_db << " dB\n"
                << "Tilt Delta:     " << cmp.spectral_tilt_delta_db_per_oct << " dB/oct\n"
                << "Width Delta:    " << cmp.stereo_width_delta << "\n\n"
                << "BAND DELTAS (Work - Ref)\n"
                << "  Sub-Bass: " << cmp.sub_bass_delta_db << " dB\n"
                << "  Bass:     " << cmp.bass_delta_db << " dB\n"
                << "  Low-Mid:  " << cmp.low_mid_delta_db << " dB\n"
                << "  Midrange: " << cmp.midrange_delta_db << " dB\n"
                << "  Presence: " << cmp.presence_delta_db << " dB\n"
                << "  Highs:    " << cmp.high_freq_delta_db << " dB\n";

            if (!cmp.observations.empty()) {
                oss << "\nOBSERVATIONS\n";
                for (const auto& o : cmp.observations) {
                    oss << "  - " << o << "\n";
                }
            }
            analysisReportBox_.setText(oss.str());
        });
}

void MainComponent::scan_vst3_plugins() {
    if (pluginHost_.is_scanning()) {
        pluginHost_.cancel_scan();
        scanVst3Button_.setButtonText("Scan VST3s");
        return;
    }

    std::vector<std::filesystem::path> dirs;
#if defined(_WIN32)
    dirs.emplace_back("C:/Program Files/Common Files/VST3");
    dirs.emplace_back("C:/Program Files (x86)/Common Files/VST3");
#else
    dirs.emplace_back("/usr/lib/vst3");
    dirs.emplace_back("/usr/local/lib/vst3");
    dirs.emplace_back(
        std::filesystem::path(
            juce::File::getSpecialLocation(juce::File::userHomeDirectory).getFullPathName().toStdString()) /
        ".vst3");
#endif

    scanVst3Button_.setButtonText("Cancel Scan");
    metadataLabel_.setText("Scanning VST3 plugins in background (cached & crash-protected)...",
                           juce::dontSendNotification);

    juce::Component::SafePointer<MainComponent> safe_this(this);
    pluginHost_.scan_vst3_directories_async(
        std::move(dirs),
        false,
        [safe_this](const std::string& current, int count) {
            juce::MessageManager::callAsync([safe_this, current, count]() {
                if (!safe_this) return;
                safe_this->metadataLabel_.setText(
                    "Scanning: " + juce::String(current) + " (" + juce::String(count) + " cached)",
                    juce::dontSendNotification);
            });
        },
        [safe_this](int total, int blacklisted) {
            juce::MessageManager::callAsync([safe_this, total, blacklisted]() {
                if (!safe_this) return;
                safe_this->scanVst3Button_.setButtonText("Scan VST3s");
                safe_this->refresh_chain_box();
                safe_this->metadataLabel_.setText(
                    "VST3 scan saved to cache. VST3s: " + juce::String(total) +
                        " | Blacklisted (crashed): " + juce::String(blacklisted) +
                        " | Total catalog: " + juce::String(static_cast<int>(safe_this->pluginHost_.catalog().size())),
                    juce::dontSendNotification);
            });
        });
}

void MainComponent::apply_selected_preset() {
    const int idx = presetSelector_.getSelectedItemIndex();
    const auto presets = mastercraft::mastering::list_builtin_chain_presets();
    if (idx < 0 || static_cast<size_t>(idx) >= presets.size()) return;

    const auto& preset = presets[static_cast<size_t>(idx)];
    auto res = mastercraft::mastering::apply_builtin_chain_preset(preset.id, pluginHost_, masteringChain_);
    if (res.is_err()) {
        analysisReportBox_.setText("Failed to apply preset: " + juce::String(res.error().message));
        return;
    }

    refresh_chain_box();
    if (projectRepo_ && !currentProjectId_.empty()) {
        (void)projectRepo_->save_chain(currentProjectId_, masteringChain_);
    }
    analysisReportBox_.setText(
        "=== APPLIED BUILT-IN CHAIN ===\n"
        "Preset: " + juce::String(preset.name) + "\n\n" +
        juce::String(preset.description) +
        "\n\nLive playback and offline export now process through this chain. Toggle 'Bypass Chain' to A/B.");
}

void MainComponent::generate_ai_plan() {
    if (!lastAnalysis_.has_value()) {
        run_dsp_analysis();
        if (!lastAnalysis_.has_value()) return;
    }

    mastercraft::ai::MasteringTarget target;
    auto plan_res = geminiProvider_.propose_mastering_plan(*lastAnalysis_, target, pluginHost_.catalog());
    std::string source_note = "Gemini API";
    if (plan_res.is_err()) {
        source_note = "Local Diagnostic Fallback (" + plan_res.error().code + ")";
        plan_res = localAdvisor_.propose_mastering_plan(*lastAnalysis_, target, pluginHost_.catalog());
    }

    if (plan_res.is_err()) {
        analysisReportBox_.setText("Plan generation failed: " + juce::String(plan_res.error().message));
        return;
    }

    auto val_res = commandValidator_.validate_plan(plan_res.value(), pluginHost_);
    if (val_res.is_err()) {
        analysisReportBox_.setText("AI Plan rejected by CommandValidator:\n" + juce::String(val_res.error().message));
        return;
    }

    pendingPlan_ = val_res.value();
    approveButton_.setEnabled(true);

    std::ostringstream oss;
    oss << "=== PROPOSED MASTERING PLAN ===\n"
        << "Source: " << source_note << "\n"
        << "Summary: " << pendingPlan_->summary << "\n\n";
    for (const auto& f : pendingPlan_->findings) {
        oss << "[" << f.severity << "] " << f.observation << "\n";
    }
    oss << "\nProposed Stages (" << pendingPlan_->stages.size() << "):\n";
    for (size_t i = 0; i < pendingPlan_->stages.size(); ++i) {
        const auto& s = pendingPlan_->stages[i];
        oss << "  " << (i + 1) << ". " << s.plugin_id << " (" << s.objective << ")\n"
            << "     Reason: " << s.reason << "\n"
            << "     Risk:   " << s.risk << "\n";
    }
    oss << "\nClick 'Approve & Apply' to configure plugins & evaluate.";
    analysisReportBox_.setText(oss.str());
}

void MainComponent::approve_and_apply_plan() {
    if (!pendingPlan_.has_value() || currentAudioPath_.empty()) return;

    auto reader = audioImporter_.create_reader(currentAudioPath_);
    auto meta_res = audioImporter_.inspect(currentAudioPath_);
    if (!reader || meta_res.is_err()) return;

    juce::AudioBuffer<float> buf(static_cast<int>(reader->numChannels),
                                 static_cast<int>(reader->lengthInSamples));
    reader->read(&buf, 0, buf.getNumSamples(), 0, true, true);

    mastercraft::ai::MasteringTarget target;
    auto eval_res = feedbackLoop_.apply_and_evaluate(
        *pendingPlan_, target, pluginHost_, masteringChain_, dspAnalyzer_,
        buf, meta_res.value(), feedbackIteration_);

    if (eval_res.is_err()) {
        analysisReportBox_.setText("Feedback evaluation error: " + juce::String(eval_res.error().message));
        return;
    }

    const auto& ev = eval_res.value();
    feedbackIteration_ = ev.iteration;
    refresh_chain_box();
    if (projectRepo_ && !currentProjectId_.empty()) {
        (void)projectRepo_->save_chain(currentProjectId_, masteringChain_);
    }

    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2)
        << "=== DSP FEEDBACK (Iter " << ev.iteration << ") ===\n"
        << "LUFS:       " << ev.before.loudness.integrated_lufs << " -> " << ev.after.loudness.integrated_lufs << "\n"
        << "True Peak:  " << ev.before.loudness.true_peak_dbtp << " -> " << ev.after.loudness.true_peak_dbtp << " dBTP\n"
        << "Crest:      " << ev.before.dynamics.crest_factor_db << " -> " << ev.after.dynamics.crest_factor_db << " dB\n"
        << "Corr:       " << ev.before.stereo.correlation << " -> " << ev.after.stereo.correlation << "\n"
        << "Rolled back: " << (ev.rolled_back ? "YES" : "NO") << "\n";
    for (const auto& n : ev.notes) {
        oss << "  ! " << n << "\n";
    }
    analysisReportBox_.setText(oss.str());
}

void MainComponent::export_master_dialog() {
    if (currentAudioPath_.empty()) return;

    fileChooser_ = std::make_unique<juce::FileChooser>(
        "Export Mastered Audio (WAV)",
        currentAudioPath_.parent_path().empty()
            ? juce::File::getSpecialLocation(juce::File::userHomeDirectory)
            : juce::File(currentAudioPath_.parent_path().string()),
        "*.wav");

    fileChooser_->launchAsync(
        juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
        [this](const juce::FileChooser& chooser) {
            const auto out = chooser.getResult();
            if (out == juce::File{}) return;

            mastercraft::rendering::RenderSettings settings;
            settings.output_path = std::filesystem::path(out.getFullPathName().toStdString());
            settings.format = "wav";
            settings.bit_depth = 24;

            auto res = offlineRenderer_.render(audioImporter_, currentAudioPath_, masteringChain_, settings);
            if (res.is_err()) {
                analysisReportBox_.setText("Export failed: " + juce::String(res.error().message));
                return;
            }
            if (projectRepo_ && !currentProjectId_.empty()) {
                (void)projectRepo_->save_render_output(currentProjectId_, res.value());
            }

            std::ostringstream oss;
            oss << std::fixed << std::setprecision(2)
                << "=== EXPORT VERIFIED ===\n"
                << "File:       " << res.value().output_path.filename().string() << "\n"
                << "LUFS:       " << res.value().post_render_analysis.loudness.integrated_lufs << " LUFS\n"
                << "True Peak:  " << res.value().post_render_analysis.loudness.true_peak_dbtp << " dBTP\n"
                << "Ceiling OK: " << (res.value().passed_ceiling_check ? "PASS" : "FAIL") << "\n";
            analysisReportBox_.setText(oss.str());
        });
}

void MainComponent::refresh_chain_box() {
    std::ostringstream oss;
    oss << "MASTERING CHAIN (" << masteringChain_.size() << " stages | Catalog: "
        << pluginHost_.catalog().size() << " plugins)\n";
    const auto j = masteringChain_.to_json();
    if (j.contains("nodes") && j["nodes"].is_array() && !j["nodes"].empty()) {
        for (const auto& n : j["nodes"]) {
            oss << "  [" << n["order"].get<int>() + 1 << "] "
                << n["plugin_name"].get<std::string>()
                << " (" << n["category"].get<std::string>() << ")"
                << (n["bypassed"].get<bool>() ? " [BYPASSED]" : " [ACTIVE]") << "\n";
        }
    } else {
        oss << "  (Empty chain - click 'AI Master Plan' after analyzing audio)";
    }
    chainBox_.setText(oss.str());
}

void MainComponent::update_transport_ui() {
    const double pos = audioEngine_.position_seconds();
    const double dur = audioEngine_.duration_seconds();

    playPauseButton_.setButtonText(audioEngine_.is_playing() ? "Pause" : "Play");
    timeLabel_.setText(format_time(pos) + " / " + format_time(dur), juce::dontSendNotification);

    std::ostringstream m_oss;
    m_oss << std::fixed << std::setprecision(1)
          << "Out: " << audioEngine_.output_peak_dbfs()
          << " dBFS | RMS: " << audioEngine_.output_rms_dbfs() << " dBFS";
    meterLabel_.setText(m_oss.str(), juce::dontSendNotification);

    if (dur > 0.0) {
        waveformView_.set_playhead_normalized(pos / dur);
    } else {
        waveformView_.set_playhead_normalized(0.0);
    }
}
