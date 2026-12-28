#include "mastercraft/dsp/reference_comparator.hpp"

#include <algorithm>
#include <cmath>

namespace mastercraft::dsp {

ReferenceComparison compare_with_reference(
    const AnalysisReport& working,
    const AnalysisReport& reference) {
    ReferenceComparison cmp;
    cmp.loudness_delta_lu = working.loudness.integrated_lufs - reference.loudness.integrated_lufs;
    cmp.true_peak_delta_db = working.loudness.true_peak_dbtp - reference.loudness.true_peak_dbtp;
    cmp.crest_factor_delta_db = working.dynamics.crest_factor_db - reference.dynamics.crest_factor_db;
    cmp.spectral_tilt_delta_db_per_oct =
        working.frequency.spectral_tilt_db_per_oct - reference.frequency.spectral_tilt_db_per_oct;
    cmp.stereo_width_delta = working.stereo.stereo_width - reference.stereo.stereo_width;

    // Loudness-matched A/B gain applied to reference when auditioning against working mix
    cmp.suggested_ab_match_gain_db = std::clamp(cmp.loudness_delta_lu, -24.0, 24.0);

    cmp.sub_bass_delta_db = working.frequency.sub_bass_db - reference.frequency.sub_bass_db;
    cmp.bass_delta_db = working.frequency.bass_db - reference.frequency.bass_db;
    cmp.low_mid_delta_db = working.frequency.low_mid_db - reference.frequency.low_mid_db;
    cmp.midrange_delta_db = working.frequency.midrange_db - reference.frequency.midrange_db;
    cmp.presence_delta_db = working.frequency.presence_db - reference.frequency.presence_db;
    cmp.high_freq_delta_db = working.frequency.high_freq_db - reference.frequency.high_freq_db;

    if (cmp.low_mid_delta_db > 2.5) {
        cmp.observations.push_back("Working mix has noticeably more low-mid (250-500 Hz) energy than reference.");
    }
    if (cmp.high_freq_delta_db < -3.0) {
        cmp.observations.push_back("Working mix is darker above 6 kHz than reference.");
    }
    if (cmp.crest_factor_delta_db > 3.0) {
        cmp.observations.push_back("Working mix is more dynamic (higher crest factor) than reference.");
    } else if (cmp.crest_factor_delta_db < -2.5) {
        cmp.observations.push_back("Working mix is more compressed/limited than reference.");
    }

    return cmp;
}

std::vector<StreamingNormalizationPreview> compute_streaming_previews(
    const AnalysisReport& report) {
    struct PlatformTarget {
        const char* name;
        double lufs;
    };
    constexpr PlatformTarget kPlatforms[] = {
        {"Spotify", -14.0},
        {"Apple Music", -16.0},
        {"YouTube", -14.0},
        {"Tidal", -14.0}
    };

    std::vector<StreamingNormalizationPreview> out;
    for (const auto& p : kPlatforms) {
        StreamingNormalizationPreview prev;
        prev.platform = p.name;
        prev.target_lufs = p.lufs;
        prev.gain_adjustment_db = p.lufs - report.loudness.integrated_lufs;
        out.push_back(std::move(prev));
    }
    return out;
}

}  // namespace mastercraft::dsp
