#include "mastercraft/audio/audio_engine.hpp"
#include "mastercraft/audio/audio_importer.hpp"
#include "mastercraft/audio/waveform_summary.hpp"

#include <gtest/gtest.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>

namespace {

using namespace mastercraft::audio;

std::filesystem::path create_test_wav(const std::string& filename,
                                      double sample_rate,
                                      int num_channels,
                                      double duration_sec,
                                      float amplitude,
                                      double freq_hz) {
    const auto path = std::filesystem::temp_directory_path() / filename;
    std::filesystem::remove(path);

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::FileOutputStream> stream(
        std::make_unique<juce::FileOutputStream>(juce::File(path.string())));
    EXPECT_TRUE(stream->openedOk());

    std::unique_ptr<juce::AudioFormatWriter> writer(
        wav.createWriterFor(stream.get(), sample_rate, static_cast<unsigned int>(num_channels), 24, {}, 0));
    EXPECT_NE(writer, nullptr);
    if (writer) {
        stream.release();  // writer owns stream
        const int total_samples = static_cast<int>(sample_rate * duration_sec);
        juce::AudioBuffer<float> buf(num_channels, total_samples);
        constexpr double two_pi = 6.28318530717958647692;
        for (int i = 0; i < total_samples; ++i) {
            const float sample = amplitude * static_cast<float>(
                std::sin(two_pi * freq_hz * static_cast<double>(i) / sample_rate));
            for (int ch = 0; ch < num_channels; ++ch) {
                buf.setSample(ch, i, sample);
            }
        }
        writer->writeFromAudioSampleBuffer(buf, 0, total_samples);
    }

    return path;
}

TEST(AudioImporterTest, ExtractsAccurateMetadataWithoutModifyingSource) {
    const auto wav_path = create_test_wav("mc_test_sine.wav", 48000.0, 2, 1.0, 0.5f, 440.0);
    const auto size_before = std::filesystem::file_size(wav_path);
    const auto mtime_before = std::filesystem::last_write_time(wav_path);

    AudioImporter importer;
    auto res = importer.inspect(wav_path);
    ASSERT_TRUE(res.is_ok()) << res.error().message;

    const auto& meta = res.value();
    EXPECT_DOUBLE_EQ(meta.sample_rate_hz, 48000.0);
    EXPECT_EQ(meta.bit_depth, 24);
    EXPECT_EQ(meta.num_channels, 2);
    EXPECT_EQ(meta.length_in_samples, 48000);
    EXPECT_NEAR(meta.duration_seconds, 1.0, 1e-6);

    EXPECT_EQ(std::filesystem::file_size(wav_path), size_before);
    EXPECT_EQ(std::filesystem::last_write_time(wav_path), mtime_before);

    std::filesystem::remove(wav_path);
}

TEST(AudioImporterTest, RejectsMissingAndCorruptedFilesGracefully) {
    AudioImporter importer;

    auto missing = importer.inspect("/nonexistent/audio/file.wav");
    EXPECT_TRUE(missing.is_err());
    EXPECT_EQ(missing.error().code, "AUDIO_FILE_NOT_FOUND");

    const auto corrupt_path = std::filesystem::temp_directory_path() / "mc_corrupt.wav";
    {
        std::ofstream out(corrupt_path, std::ios::binary);
        out << "NOT_A_VALID_RIFF_WAV_HEADER";
    }
    auto corrupt = importer.inspect(corrupt_path);
    EXPECT_TRUE(corrupt.is_err());
    EXPECT_EQ(corrupt.error().code, "AUDIO_FORMAT_UNSUPPORTED");

    std::filesystem::remove(corrupt_path);
}

TEST(WaveformSummaryTest, ComputesAccuratePeaksForSineAndSilence) {
    const auto sine_path = create_test_wav("mc_wf_sine.wav", 48000.0, 2, 0.5, 0.8f, 440.0);
    AudioImporter importer;
    auto wf_res = compute_waveform_summary(importer, sine_path, 64);
    ASSERT_TRUE(wf_res.is_ok()) << wf_res.error().message;
    ASSERT_EQ(wf_res.value().channels.size(), 2u);
    ASSERT_EQ(wf_res.value().channels[0].size(), 64u);

    float global_max = 0.0f;
    float global_min = 0.0f;
    for (const auto& bin : wf_res.value().channels[0]) {
        global_max = std::max(global_max, bin.max_val);
        global_min = std::min(global_min, bin.min_val);
    }
    EXPECT_NEAR(global_max, 0.8f, 0.01f);
    EXPECT_NEAR(global_min, -0.8f, 0.01f);
    std::filesystem::remove(sine_path);

    const auto silent_path = create_test_wav("mc_wf_silence.wav", 44100.0, 1, 0.2, 0.0f, 440.0);
    auto silent_res = compute_waveform_summary(importer, silent_path, 32);
    ASSERT_TRUE(silent_res.is_ok());
    for (const auto& bin : silent_res.value().channels[0]) {
        EXPECT_FLOAT_EQ(bin.min_val, 0.0f);
        EXPECT_FLOAT_EQ(bin.max_val, 0.0f);
    }
    std::filesystem::remove(silent_path);
}

TEST(AudioEngineTest, PlaybackTransportSeekAndGainControl) {
    const auto wav_path = create_test_wav("mc_engine_test.wav", 48000.0, 2, 1.0, 0.25f, 440.0);
    AudioImporter importer;
    AudioEngine engine;

    auto load_res = engine.load_file(importer, wav_path);
    ASSERT_TRUE(load_res.is_ok()) << load_res.error().message;
    EXPECT_TRUE(engine.has_loaded_audio());
    EXPECT_NEAR(engine.duration_seconds(), 1.0, 1e-6);

    engine.prepare_offline(48000.0, 512);
    juce::AudioBuffer<float> block(2, 512);

    // Stopped -> silent output
    block.clear();
    engine.render_next_block(block);
    EXPECT_FLOAT_EQ(block.getMagnitude(0, 512), 0.0f);

    // Playing at 0 dB -> ~0.25 peak
    engine.play();
    EXPECT_TRUE(engine.is_playing());
    block.clear();
    engine.render_next_block(block);
    EXPECT_NEAR(block.getMagnitude(0, 512), 0.25f, 0.02f);

    // +6.02 dB gain -> ~0.50 peak
    engine.set_gain_db(6.0206f);
    block.clear();
    engine.render_next_block(block);
    EXPECT_NEAR(block.getMagnitude(0, 512), 0.50f, 0.03f);

    // Seek and stop
    engine.seek_seconds(0.5);
    EXPECT_NEAR(engine.position_seconds(), 0.5, 0.02);
    engine.stop();
    EXPECT_FALSE(engine.is_playing());
    EXPECT_NEAR(engine.position_seconds(), 0.0, 1e-6);

    std::filesystem::remove(wav_path);
}

}  // namespace
