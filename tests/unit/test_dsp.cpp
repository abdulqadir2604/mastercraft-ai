#include "mastercraft/dsp/dsp_analyzer.hpp"
#include "mastercraft/dsp/reference_comparator.hpp"

#include <gtest/gtest.h>
#include <cmath>
#include <limits>

namespace {

using namespace mastercraft::dsp;

constexpr double kTwoPi = 6.28318530717958647692;

juce::AudioBuffer<float> make_sine_buffer(double sample_rate,
                                          int num_channels,
                                          double duration_sec,
                                          float amplitude,
                                          double freq_hz,
                                          double phase_offset_right = 0.0) {
    const int n = static_cast<int>(std::llround(sample_rate * duration_sec));
    juce::AudioBuffer<float> buf(num_channels, n);
    for (int i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / sample_rate;
        buf.setSample(0, i, amplitude * static_cast<float>(std::sin(kTwoPi * freq_hz * t)));
        if (num_channels > 1) {
            buf.setSample(1, i, amplitude * static_cast<float>(std::sin(kTwoPi * freq_hz * t + phase_offset_right)));
        }
    }
    return buf;
}

mastercraft::audio::AudioMetadata make_meta(double sr, int ch, int samples) {
    mastercraft::audio::AudioMetadata m;
    m.file_path = "test_signal.wav";
    m.format_name = "WAV";
    m.sample_rate_hz = sr;
    m.bit_depth = 32;
    m.num_channels = ch;
    m.length_in_samples = samples;
    m.duration_seconds = static_cast<double>(samples) / sr;
    return m;
}

TEST(DspLoudnessTest, Reference1kHzSineMatchesExpectedRmsPeakAndCrest) {
    constexpr double kSr = 48000.0;
    auto buf = make_sine_buffer(kSr, 2, 2.0, 1.0f, 1000.0);
    DspAnalyzer analyzer;
    auto res = analyzer.analyze_buffer(buf, make_meta(kSr, 2, buf.getNumSamples()));
    ASSERT_TRUE(res.is_ok()) << res.error().message;

    const auto& r = res.value();
    // 1.0 peak sine -> Sample Peak 0.0 dBFS, RMS -3.01 dBFS, Crest Factor ~3.01 dB
    EXPECT_NEAR(r.loudness.sample_peak_dbfs, 0.0, 0.01);
    EXPECT_NEAR(r.loudness.rms_dbfs, -3.0103, 0.05);
    EXPECT_NEAR(r.dynamics.crest_factor_db, 3.0103, 0.05);
    // Stereo 0 dBFS 1 kHz sine with K-weighting (+0.69 dB) & 2-channel power sum (~ +3.01 dB) - 0.691 offset
    EXPECT_NEAR(r.loudness.integrated_lufs, -0.691, 1.2);
}

TEST(DspLoudnessTest, DetectsInterSamplePeaksAboveSamplePeak) {
    // Fs/4 sine shifted by pi/4: sample values are +/- 0.7071 (-3.01 dBFS),
    // while continuous-time true peak reaches ~1.0 (0.0 dBTP), scaled x1.2 -> > 0 dBTP
    constexpr double kSr = 48000.0;
    const int n = 4800;
    juce::AudioBuffer<float> buf(2, n);
    constexpr double kPi = 3.14159265358979323846;
    for (int i = 0; i < n; ++i) {
        const float s = 0.85f * static_cast<float>(std::sin(kPi * 0.5 * i + kPi * 0.25));
        buf.setSample(0, i, s);
        buf.setSample(1, i, s);
    }

    DspAnalyzer analyzer;
    auto res = analyzer.analyze_buffer(buf, make_meta(kSr, 2, n));
    ASSERT_TRUE(res.is_ok());

    const auto& r = res.value();
    EXPECT_LT(r.loudness.sample_peak_dbfs, -3.5);
    EXPECT_GT(r.loudness.true_peak_dbtp, r.loudness.sample_peak_dbfs + 2.0);
}

TEST(DspStereoTest, DistinguishesMonoAndPhaseOpposedSignals) {
    constexpr double kSr = 48000.0;
    DspAnalyzer analyzer;

    auto mono_buf = make_sine_buffer(kSr, 2, 0.5, 0.5f, 440.0, 0.0);
    auto mono_res = analyzer.analyze_buffer(mono_buf, make_meta(kSr, 2, mono_buf.getNumSamples()));
    ASSERT_TRUE(mono_res.is_ok());
    EXPECT_NEAR(mono_res.value().stereo.correlation, 1.0, 1e-4);
    EXPECT_NEAR(mono_res.value().stereo.stereo_width, 0.0, 1e-4);
    EXPECT_FALSE(mono_res.value().stereo.polarity_inverted_suspected);

    // 180-degree phase-opposed L = -R
    constexpr double kPi = 3.14159265358979323846;
    auto opp_buf = make_sine_buffer(kSr, 2, 0.5, 0.5f, 440.0, kPi);
    auto opp_res = analyzer.analyze_buffer(opp_buf, make_meta(kSr, 2, opp_buf.getNumSamples()));
    ASSERT_TRUE(opp_res.is_ok());
    EXPECT_NEAR(opp_res.value().stereo.correlation, -1.0, 1e-4);
    EXPECT_NEAR(opp_res.value().stereo.stereo_width, 1.0, 1e-4);
    EXPECT_TRUE(opp_res.value().stereo.polarity_inverted_suspected);
}

TEST(DspFrequencyTest, SpectralCentroidTracksLowVsHighTone) {
    constexpr double kSr = 48000.0;
    DspAnalyzer analyzer;

    auto low_buf = make_sine_buffer(kSr, 1, 0.5, 0.5f, 120.0);
    auto high_buf = make_sine_buffer(kSr, 1, 0.5, 0.5f, 6000.0);

    auto low_res = analyzer.analyze_buffer(low_buf, make_meta(kSr, 1, low_buf.getNumSamples()));
    auto high_res = analyzer.analyze_buffer(high_buf, make_meta(kSr, 1, high_buf.getNumSamples()));
    ASSERT_TRUE(low_res.is_ok());
    ASSERT_TRUE(high_res.is_ok());

    EXPECT_NEAR(low_res.value().frequency.spectral_centroid_hz, 120.0, 30.0);
    EXPECT_NEAR(high_res.value().frequency.spectral_centroid_hz, 6000.0, 100.0);
}

TEST(DspIntegrityTest, DetectsDcOffsetSilenceAndNonFiniteSamples) {
    constexpr double kSr = 48000.0;
    const int n = 24000;
    juce::AudioBuffer<float> buf(2, n);
    buf.clear();
    for (int i = 0; i < n; ++i) {
        buf.setSample(0, i, 0.1f);
        buf.setSample(1, i, 0.1f);
    }
    buf.setSample(0, 100, std::numeric_limits<float>::quiet_NaN());

    DspAnalyzer analyzer;
    auto res = analyzer.analyze_buffer(buf, make_meta(kSr, 2, n));
    ASSERT_TRUE(res.is_ok());

    const auto& r = res.value();
    EXPECT_NEAR(r.integrity.dc_offset_left, 0.1, 1e-3);
    EXPECT_EQ(r.integrity.non_finite_count, 1);
    EXPECT_FALSE(r.warnings.empty());

    // Verify deterministic JSON serialization
    const auto j = r.to_json();
    EXPECT_EQ(j["schema_version"], "1.0");
    EXPECT_TRUE(j.contains("loudness"));
    EXPECT_TRUE(j.contains("frequency"));
    EXPECT_TRUE(j.contains("stereo"));
    EXPECT_TRUE(j.contains("segments"));
}

TEST(ReferenceComparatorTest, ComputesDeltasAndStreamingNormalizationPreviews) {
    constexpr double kSr = 48000.0;
    DspAnalyzer analyzer;

    auto work_buf = make_sine_buffer(kSr, 2, 1.0, 0.25f, 440.0);
    auto ref_buf = make_sine_buffer(kSr, 2, 1.0, 0.50f, 440.0);

    auto work_res = analyzer.analyze_buffer(work_buf, make_meta(kSr, 2, work_buf.getNumSamples()));
    auto ref_res = analyzer.analyze_buffer(ref_buf, make_meta(kSr, 2, ref_buf.getNumSamples()));
    ASSERT_TRUE(work_res.is_ok());
    ASSERT_TRUE(ref_res.is_ok());

    const auto cmp = compare_with_reference(work_res.value(), ref_res.value());
    EXPECT_NEAR(cmp.loudness_delta_lu, -6.02, 0.2);
    EXPECT_NEAR(cmp.suggested_ab_match_gain_db, -6.02, 0.2);

    const auto previews = compute_streaming_previews(ref_res.value());
    ASSERT_GE(previews.size(), 3u);
    EXPECT_EQ(previews[0].platform, "Spotify");
    EXPECT_DOUBLE_EQ(previews[0].target_lufs, -14.0);
}

}  // namespace
