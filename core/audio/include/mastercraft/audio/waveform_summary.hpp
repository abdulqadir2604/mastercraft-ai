#pragma once

#include "mastercraft/audio/audio_importer.hpp"
#include "mastercraft/common/result.hpp"

#include <cstdint>
#include <filesystem>
#include <vector>

namespace mastercraft::audio {

struct WaveformPeak {
    float min_val{0.0f};
    float max_val{0.0f};
};

struct WaveformSummary {
    int num_channels{0};
    double sample_rate_hz{0.0};
    int64_t total_samples{0};
    std::vector<std::vector<WaveformPeak>> channels;
};

[[nodiscard]] mastercraft::common::Result<WaveformSummary> compute_waveform_summary(
    AudioImporter& importer,
    const std::filesystem::path& path,
    int num_bins = 1024);

}  // namespace mastercraft::audio
