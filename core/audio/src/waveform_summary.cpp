#include "mastercraft/audio/waveform_summary.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace mastercraft::audio {

mastercraft::common::Result<WaveformSummary> compute_waveform_summary(
    AudioImporter& importer,
    const std::filesystem::path& path,
    int num_bins) {
    if (num_bins <= 0) {
        return mastercraft::common::Result<WaveformSummary>::err(
            "WAVEFORM_INVALID_BINS", "Number of waveform bins must be positive.");
    }

    auto reader = importer.create_reader(path);
    if (!reader) {
        return mastercraft::common::Result<WaveformSummary>::err(
            "WAVEFORM_READ_FAILED", "Failed to open audio file for waveform generation: " + path.string());
    }

    const int num_channels = static_cast<int>(reader->numChannels);
    const int64_t total_samples = static_cast<int64_t>(reader->lengthInSamples);
    if (num_channels <= 0 || total_samples <= 0) {
        return mastercraft::common::Result<WaveformSummary>::err(
            "WAVEFORM_EMPTY_AUDIO", "Audio file contains no samples.");
    }

    const int actual_bins = static_cast<int>(std::min<int64_t>(num_bins, total_samples));

    WaveformSummary summary;
    summary.num_channels = num_channels;
    summary.sample_rate_hz = reader->sampleRate;
    summary.total_samples = total_samples;
    summary.channels.resize(static_cast<size_t>(num_channels));
    for (auto& ch : summary.channels) {
        ch.assign(static_cast<size_t>(actual_bins),
                  WaveformPeak{std::numeric_limits<float>::max(), std::numeric_limits<float>::lowest()});
    }

    constexpr int64_t kBlockSize = 16384;
    juce::AudioBuffer<float> buffer(num_channels, static_cast<int>(kBlockSize));

    int64_t sample_pos = 0;
    while (sample_pos < total_samples) {
        const int64_t remaining = total_samples - sample_pos;
        const int to_read = static_cast<int>(std::min(kBlockSize, remaining));

        if (!reader->read(&buffer, 0, to_read, sample_pos, true, true)) {
            return mastercraft::common::Result<WaveformSummary>::err(
                "WAVEFORM_READ_ERROR", "Error reading samples at offset " + std::to_string(sample_pos));
        }

        for (int ch = 0; ch < num_channels; ++ch) {
            const float* data = buffer.getReadPointer(ch);
            auto& bins = summary.channels[static_cast<size_t>(ch)];
            for (int i = 0; i < to_read; ++i) {
                const int64_t global_idx = sample_pos + i;
                const size_t bin_idx = static_cast<size_t>(
                    (global_idx * actual_bins) / total_samples);
                const float s = data[i];
                auto& peak = bins[std::min(bin_idx, bins.size() - 1)];
                if (s < peak.min_val) peak.min_val = s;
                if (s > peak.max_val) peak.max_val = s;
            }
        }

        sample_pos += to_read;
    }

    for (auto& ch : summary.channels) {
        for (auto& peak : ch) {
            if (peak.min_val > peak.max_val) {
                peak.min_val = 0.0f;
                peak.max_val = 0.0f;
            }
        }
    }

    return mastercraft::common::Result<WaveformSummary>::ok(std::move(summary));
}

}  // namespace mastercraft::audio
