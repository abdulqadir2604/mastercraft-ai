#pragma once

#include "mastercraft/dsp/dsp_types.hpp"

#include <string>
#include <vector>

namespace mastercraft::dsp {

struct StreamingNormalizationPreview {
    std::string platform;
    double target_lufs{-14.0};
    double gain_adjustment_db{0.0};
};

struct ReferenceComparison {
    double loudness_delta_lu{0.0};
    double true_peak_delta_db{0.0};
    double crest_factor_delta_db{0.0};
    double spectral_tilt_delta_db_per_oct{0.0};
    double stereo_width_delta{0.0};
    double suggested_ab_match_gain_db{0.0};

    double sub_bass_delta_db{0.0};
    double bass_delta_db{0.0};
    double low_mid_delta_db{0.0};
    double midrange_delta_db{0.0};
    double presence_delta_db{0.0};
    double high_freq_delta_db{0.0};

    std::vector<std::string> observations;
};

[[nodiscard]] ReferenceComparison compare_with_reference(
    const AnalysisReport& working,
    const AnalysisReport& reference);

[[nodiscard]] std::vector<StreamingNormalizationPreview> compute_streaming_previews(
    const AnalysisReport& report);

}  // namespace mastercraft::dsp
