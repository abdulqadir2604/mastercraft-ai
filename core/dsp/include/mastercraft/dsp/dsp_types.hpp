#pragma once

#include "mastercraft/audio/audio_metadata.hpp"

#include <nlohmann/json.hpp>
#include <cstdint>
#include <string>
#include <vector>

namespace mastercraft::dsp {

inline constexpr const char* kAnalysisSchemaVersion = "1.0";
inline constexpr const char* kAnalysisAlgorithmVersion = "1.0.0-bs1770-4";

struct LoudnessMetrics {
    double integrated_lufs{-120.0};
    double short_term_max_lufs{-120.0};
    double momentary_max_lufs{-120.0};
    double loudness_range_lu{0.0};
    double rms_dbfs{-120.0};
    double sample_peak_dbfs{-120.0};
    double true_peak_dbtp{-120.0};
    double peak_to_average_db{0.0};
};

struct FrequencyBandEnergy {
    std::string name;
    double low_hz{0.0};
    double high_hz{0.0};
    double energy_db{-120.0};
};

struct FrequencyMetrics {
    double spectral_centroid_hz{0.0};
    double spectral_tilt_db_per_oct{0.0};
    double sub_bass_db{-120.0};     // 20 - 60 Hz
    double bass_db{-120.0};         // 60 - 250 Hz
    double low_mid_db{-120.0};      // 250 - 500 Hz
    double midrange_db{-120.0};     // 500 - 2000 Hz
    double presence_db{-120.0};     // 2000 - 6000 Hz
    double high_freq_db{-120.0};    // 6000 - 20000 Hz
    std::vector<double> avg_spectrum_db;
    std::vector<double> spectrum_freqs_hz;
};

struct DynamicsMetrics {
    double crest_factor_db{0.0};
    double macro_dynamic_range_db{0.0};
    double micro_transient_crest_db{0.0};
    double rms_std_dev_db{0.0};
};

struct StereoMetrics {
    double left_rms_dbfs{-120.0};
    double right_rms_dbfs{-120.0};
    double mid_energy_dbfs{-120.0};
    double side_energy_dbfs{-120.0};
    double correlation{1.0};
    double stereo_width{0.0};
    double mono_compatibility_db{0.0};
    double lr_balance_db{0.0};
    bool polarity_inverted_suspected{false};
};

struct IntegrityMetrics {
    double dc_offset_left{0.0};
    double dc_offset_right{0.0};
    int64_t sample_clip_count{0};
    int64_t inter_sample_peak_count{0};
    int64_t non_finite_count{0};
    double silence_ratio{0.0};
    double noise_floor_dbfs{-120.0};
};

struct SegmentSummary {
    std::string label;
    double start_seconds{0.0};
    double end_seconds{0.0};
    double rms_dbfs{-120.0};
    double sample_peak_dbfs{-120.0};
    double crest_factor_db{0.0};
};

struct AnalysisReport {
    std::string schema_version{kAnalysisSchemaVersion};
    std::string algorithm_version{kAnalysisAlgorithmVersion};
    std::string processing_context{"original_mix"};
    mastercraft::audio::AudioMetadata audio;
    LoudnessMetrics loudness;
    FrequencyMetrics frequency;
    DynamicsMetrics dynamics;
    StereoMetrics stereo;
    IntegrityMetrics integrity;
    std::vector<SegmentSummary> segments;
    std::vector<std::string> warnings;
    std::vector<std::string> reliability_notes;

    [[nodiscard]] nlohmann::json to_json() const;
};

}  // namespace mastercraft::dsp
