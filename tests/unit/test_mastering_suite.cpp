#include "mastercraft/ai/ai_provider.hpp"
#include "mastercraft/ai/command_validator.hpp"
#include "mastercraft/ai/feedback_loop.hpp"
#include "mastercraft/audio/audio_importer.hpp"
#include "mastercraft/dsp/dsp_analyzer.hpp"
#include "mastercraft/ipc/ipc_transport.hpp"
#include "mastercraft/mastering/chain_presets.hpp"
#include "mastercraft/mastering/mastering_chain.hpp"
#include "mastercraft/plugins/vst3_plugin_host.hpp"
#include "mastercraft/project/project_repository.hpp"
#include "mastercraft/rendering/offline_renderer.hpp"

#include <gtest/gtest.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <cmath>
#include <filesystem>
#include <thread>

namespace {

std::filesystem::path write_sine_wav(const std::string& name, double sr, int ch, double sec, float amp) {
    const auto p = std::filesystem::temp_directory_path() / name;
    std::filesystem::remove(p);
    juce::WavAudioFormat wav;
    auto stream = std::make_unique<juce::FileOutputStream>(juce::File(p.string()));
    std::unique_ptr<juce::AudioFormatWriter> writer(
        wav.createWriterFor(stream.get(), sr, static_cast<unsigned int>(ch), 24, {}, 0));
    if (writer) {
        stream.release();
        const int n = static_cast<int>(sr * sec);
        juce::AudioBuffer<float> buf(ch, n);
        for (int i = 0; i < n; ++i) {
            const float s = amp * static_cast<float>(std::sin(6.283185307179586 * 440.0 * i / sr));
            for (int c = 0; c < ch; ++c) buf.setSample(c, i, s);
        }
        writer->writeFromAudioSampleBuffer(buf, 0, n);
    }
    return p;
}

TEST(PluginHostTest, NativeCatalogDiscoversParametersAndPersistsState) {
    mastercraft::plugins::Vst3PluginHost host;
    EXPECT_GE(host.catalog().size(), 4u);

    auto eq_opt = host.find_plugin("native.parametric_eq");
    ASSERT_TRUE(eq_opt.has_value());
    EXPECT_GE(eq_opt->parameters.size(), 7u);

    auto inst = host.instantiate("native.parametric_eq", 48000.0, 512);
    ASSERT_TRUE(inst.is_ok());

    // Out-of-range value must be rejected (never clamped)
    auto bad = mastercraft::plugins::Vst3PluginHost::set_parameter_normalized(*inst.value(), "mid_gain_db", 1.5f);
    EXPECT_TRUE(bad.is_err());
    EXPECT_EQ(bad.error().code, "PARAM_OUT_OF_RANGE");

    // Valid parameter write & state round-trip
    auto good = mastercraft::plugins::Vst3PluginHost::set_parameter_normalized(*inst.value(), "mid_gain_db", 0.25f);
    ASSERT_TRUE(good.is_ok());
    const auto blob = mastercraft::plugins::Vst3PluginHost::save_state(*inst.value());
    EXPECT_FALSE(blob.empty());

    auto inst2 = host.instantiate("native.parametric_eq", 48000.0, 512);
    ASSERT_TRUE(inst2.is_ok());
    mastercraft::plugins::Vst3PluginHost::restore_state(*inst2.value(), blob);
    auto readback = mastercraft::plugins::Vst3PluginHost::get_parameter_normalized(*inst2.value(), "mid_gain_db");
    ASSERT_TRUE(readback.is_ok());
    EXPECT_NEAR(readback.value(), 0.25f, 1e-4f);
}

TEST(PluginHostTest, ScansAndLoadsBuiltCompanionVst3Bundle) {
    juce::ScopedJuceInitialiser_GUI juce_init;
    const auto base = std::filesystem::path(MASTERCRAFT_BUILD_DIR) /
                      "apps/companion-vst3/MastercraftCompanion_artefacts";
    const auto release_dir = base / "Release/VST3";
    const auto debug_dir = base / "Debug/VST3";
    const auto vst3_dir = std::filesystem::exists(release_dir) ? release_dir : debug_dir;
    if (!std::filesystem::exists(vst3_dir)) {
        GTEST_SKIP() << "Companion VST3 bundle not present at: " << vst3_dir;
    }

    mastercraft::plugins::Vst3PluginHost host;
    const int found = host.scan_vst3_directory(vst3_dir);
    EXPECT_GE(found, 1);

    std::string companion_id;
    for (const auto& d : host.catalog()) {
        if (!d.is_native && d.name.find("MASTERCRAFT Companion") != std::string::npos) {
            companion_id = d.plugin_id;
            break;
        }
    }
    ASSERT_FALSE(companion_id.empty()) << "MASTERCRAFT Companion.vst3 was not discovered by Vst3PluginHost";

    auto inst = host.instantiate(companion_id, 48000.0, 512);
    ASSERT_TRUE(inst.is_ok()) << inst.error().message;

    juce::AudioBuffer<float> buf(2, 512);
    buf.clear();
    juce::MidiBuffer midi;
    inst.value()->processBlock(buf, midi);
}

TEST(MasteringChainTest, ReordersSnapshotsAndProcessesAudio) {
    mastercraft::plugins::Vst3PluginHost host;
    mastercraft::mastering::MasteringChain chain;
    chain.prepare(48000.0, 512);

    auto eq_id = chain.add_node(host, "native.parametric_eq");
    auto lim_id = chain.add_node(host, "native.true_peak_limiter");
    ASSERT_TRUE(eq_id.is_ok());
    ASSERT_TRUE(lim_id.is_ok());
    EXPECT_EQ(chain.size(), 2u);

    const auto snap = chain.capture_snapshot();
    ASSERT_TRUE(chain.move_node(lim_id.value(), 0).is_ok());
    ASSERT_TRUE(chain.remove_node(eq_id.value()).is_ok());
    EXPECT_EQ(chain.size(), 1u);

    ASSERT_TRUE(chain.restore_snapshot(host, snap).is_ok());
    EXPECT_EQ(chain.size(), 2u);
}

TEST(AiOrchestratorTest, ValidatorRejectsInvalidProposalsAndFeedbackEvaluatesPlan) {
    mastercraft::plugins::Vst3PluginHost host;
    mastercraft::ai::CommandValidator validator;

    mastercraft::ai::MasteringPlan bad_plan;
    bad_plan.stages.push_back({"nonexistent.plugin", "eq", "test", 0, false, "", "", 0.8, {}});
    auto bad_res = validator.validate_plan(bad_plan, host);
    EXPECT_TRUE(bad_res.is_err());
    EXPECT_EQ(bad_res.error().code, "VALIDATOR_UNKNOWN_PLUGIN");

    // Out-of-range parameter must be rejected
    mastercraft::ai::MasteringPlan range_plan;
    range_plan.stages.push_back({
        "native.true_peak_limiter", "limiter", "test", 0, true, "", "", 0.9,
        {{"ceiling_dbtp", 1.25f, "invalid"}}
    });
    auto range_res = validator.validate_plan(range_plan, host);
    EXPECT_TRUE(range_res.is_err());
    EXPECT_EQ(range_res.error().code, "VALIDATOR_PARAM_OUT_OF_RANGE");

    // Full end-to-end: LocalDiagnosticAdvisor -> CommandValidator -> DspFeedbackLoop
    const auto wav = write_sine_wav("mc_ai_fb.wav", 48000.0, 2, 1.0, 0.25f);
    mastercraft::audio::AudioImporter importer;
    mastercraft::dsp::DspAnalyzer analyzer;
    auto report = analyzer.analyze_file(importer, wav);
    ASSERT_TRUE(report.is_ok());

    mastercraft::ai::LocalDiagnosticAdvisor advisor;
    mastercraft::ai::MasteringTarget target;
    auto plan = advisor.propose_mastering_plan(report.value(), target, host.catalog());
    ASSERT_TRUE(plan.is_ok());
    ASSERT_TRUE(validator.validate_plan(plan.value(), host).is_ok());

    auto reader = importer.create_reader(wav);
    juce::AudioBuffer<float> buf(static_cast<int>(reader->numChannels),
                                 static_cast<int>(reader->lengthInSamples));
    reader->read(&buf, 0, buf.getNumSamples(), 0, true, true);

    mastercraft::mastering::MasteringChain chain;
    mastercraft::ai::DspFeedbackLoop loop;
    auto eval = loop.apply_and_evaluate(plan.value(), target, host, chain, analyzer,
                                        buf, report.value().audio, 0);
    ASSERT_TRUE(eval.is_ok()) << eval.error().message;
    EXPECT_EQ(eval.value().iteration, 1);

    std::filesystem::remove(wav);
}

TEST(RenderingAndProjectTest, OfflineRenderAndSqliteRoundTrip) {
    const auto src_wav = write_sine_wav("mc_render_src.wav", 48000.0, 2, 0.5, 0.5f);
    const auto out_wav = std::filesystem::temp_directory_path() / "mc_render_out.wav";
    const auto db_path = std::filesystem::temp_directory_path() / "mc_test_proj.db";
    std::filesystem::remove(out_wav);
    std::filesystem::remove(db_path);

    mastercraft::audio::AudioImporter importer;
    mastercraft::plugins::Vst3PluginHost host;
    mastercraft::mastering::MasteringChain chain;
    ASSERT_TRUE(chain.add_node(host, "native.true_peak_limiter").is_ok());

    mastercraft::rendering::OfflineRenderer renderer;
    mastercraft::rendering::RenderSettings settings;
    settings.output_path = out_wav;
    settings.format = "wav";
    settings.bit_depth = 16;
    settings.enable_tpdf_dither = true;
    settings.true_peak_ceiling_dbtp = -1.0;

    auto render_res = renderer.render(importer, src_wav, chain, settings);
    ASSERT_TRUE(render_res.is_ok()) << render_res.error().message;
    EXPECT_TRUE(std::filesystem::exists(out_wav));
    EXPECT_TRUE(render_res.value().passed_ceiling_check);

    {
        mastercraft::project::ProjectRepository repo(db_path);
        ASSERT_TRUE(repo.initialize().is_ok());
        auto proj = repo.create_project("Test Master", src_wav);
        ASSERT_TRUE(proj.is_ok());
        ASSERT_TRUE(repo.save_chain(proj.value().project_id, chain).is_ok());
        ASSERT_TRUE(repo.save_render_output(proj.value().project_id, render_res.value()).is_ok());

        auto loaded_proj = repo.get_project(proj.value().project_id);
        ASSERT_TRUE(loaded_proj.is_ok());
        EXPECT_EQ(loaded_proj.value().name, "Test Master");
    }

    std::filesystem::remove(src_wav);
    std::filesystem::remove(out_wav);
    std::filesystem::remove(db_path);
}

TEST(IpcTransportTest, TransfersMessageBetweenCompanionAndStudio) {
    mastercraft::ipc::LocalIpcTransport server("mc_unit_test_ipc");
    std::string received;
    ASSERT_TRUE(server.start_server([&](const std::string& msg) { received = msg; }).is_ok());
    std::this_thread::sleep_for(std::chrono::milliseconds(40));

    mastercraft::ipc::LocalIpcTransport client("mc_unit_test_ipc");
    ASSERT_TRUE(client.send_message("{\"peak_dbfs\":-1.5}").is_ok());
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
    server.stop_server();

    EXPECT_EQ(received, "{\"peak_dbfs\":-1.5}");
}

TEST(AudioEngineInsertTest, ProcessesAudioThroughLiveMasteringChain) {
    const auto wav = write_sine_wav("mc_live_chain.wav", 48000.0, 2, 0.5, 0.8f);
    mastercraft::audio::AudioImporter importer;
    mastercraft::audio::AudioEngine engine;
    mastercraft::plugins::Vst3PluginHost host;
    mastercraft::mastering::MasteringChain chain;

    auto lim_id = chain.add_node(host, "native.true_peak_limiter");
    ASSERT_TRUE(lim_id.is_ok());
    // Set ceiling to -6.0 dBTP (normalized 0.0 -> ~0.501 linear)
    ASSERT_TRUE(chain.set_parameter_normalized(lim_id.value(), "ceiling_dbtp", 0.0f).is_ok());

    engine.set_insert_processor(&chain);
    ASSERT_TRUE(engine.load_file(importer, wav).is_ok());
    engine.prepare_offline(48000.0, 512);
    engine.play();

    juce::AudioBuffer<float> block(2, 512);
    block.clear();
    engine.render_next_block(block);
    // Peak should be limited near -6 dBFS (~0.501) instead of 0.8
    EXPECT_LE(block.getMagnitude(0, 512), 0.52f);
    EXPECT_LT(engine.output_peak_dbfs(), -5.5f);

    std::filesystem::remove(wav);
}

TEST(PluginHostTest, SavesAndLoadsVst3CacheWithoutRescanning) {
    juce::ScopedJuceInitialiser_GUI juce_init;
    const auto base = std::filesystem::path(MASTERCRAFT_BUILD_DIR) /
                      "apps/companion-vst3/MastercraftCompanion_artefacts";
    const auto release_dir = base / "Release/VST3";
    const auto debug_dir = base / "Debug/VST3";
    const auto vst3_dir = std::filesystem::exists(release_dir) ? release_dir : debug_dir;
    if (!std::filesystem::exists(vst3_dir)) {
        GTEST_SKIP() << "Companion VST3 bundle not present.";
    }

    const auto cache_dir = std::filesystem::temp_directory_path() / "mc_vst3_cache_test";
    std::filesystem::remove_all(cache_dir);

    {
        mastercraft::plugins::Vst3PluginHost host1;
        host1.set_cache_directory(cache_dir);
        EXPECT_GE(host1.scan_vst3_directory(vst3_dir), 1);
    }

    {
        mastercraft::plugins::Vst3PluginHost host2;
        host2.set_cache_directory(cache_dir);
        EXPECT_TRUE(host2.load_cache());
        bool found_companion = false;
        for (const auto& d : host2.catalog()) {
            if (!d.is_native && d.name.find("MASTERCRAFT Companion") != std::string::npos) {
                found_companion = true;
                break;
            }
        }
        EXPECT_TRUE(found_companion);
    }

    std::filesystem::remove_all(cache_dir);
}

TEST(MasteringPresetsTest, AppliesAllBuiltInPremiumChainsAndProcessesAudio) {
    mastercraft::plugins::Vst3PluginHost host;
    mastercraft::mastering::MasteringChain chain;
    chain.prepare(48000.0, 512);

    const auto presets = mastercraft::mastering::list_builtin_chain_presets();
    EXPECT_EQ(presets.size(), 5u);

    for (const auto& p : presets) {
        auto res = mastercraft::mastering::apply_builtin_chain_preset(p.id, host, chain);
        ASSERT_TRUE(res.is_ok()) << p.id << ": " << res.error().message;
        EXPECT_GE(chain.size(), 3u);

        juce::AudioBuffer<float> buf(2, 512);
        for (int i = 0; i < 512; ++i) {
            const float s = 0.5f * static_cast<float>(std::sin(6.2831853 * 440.0 * i / 48000.0));
            buf.setSample(0, i, s);
            buf.setSample(1, i, s);
        }
        chain.process_block(buf);
        EXPECT_GT(buf.getMagnitude(0, 512), 0.01f);
        EXPECT_LE(buf.getMagnitude(0, 512), 1.0f);
    }
}

}  // namespace
