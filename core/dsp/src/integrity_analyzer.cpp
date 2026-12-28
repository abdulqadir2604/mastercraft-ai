#include "mastercraft/dsp/integrity_analyzer.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace mastercraft::dsp {

IntegrityMetrics analyze_integrity(
    const juce::AudioBuffer<float>& buffer,
    double sample_rate_hz,
    double true_peak_dbtp) {
    IntegrityMetrics metrics;
    const int num_channels = buffer.getNumChannels();
    const int num_samples = buffer.getNumSamples();
    if (num_channels <= 0 || num_samples <= 0) {
        return metrics;
    }

    double sum_l = 0.0, sum_r = 0.0;
    int64_t silent_frames = 0;

    for (int i = 0; i < num_samples; ++i) {
        double max_frame_abs = 0.0;
        for (int ch = 0; ch < num_channels; ++ch) {
            const float s = buffer.getSample(ch, i);
            if (!std::isfinite(s)) {
                ++metrics.non_finite_count;
                continue;
            }
            const double ds = static_cast<double>(s);
            const double abs_s = std::abs(ds);
            max_frame_abs = std::max(max_frame_abs, abs_s);

            if (abs_s >= 0.9999) {
                ++metrics.sample_clip_count;
            }
            if (ch == 0) sum_l += ds;
            if (ch == 1) sum_r += ds;
        }
        if (max_frame_abs < 1e-4) {  // < -80 dBFS
            ++silent_frames;
        }
    }

    metrics.dc_offset_left = sum_l / static_cast<double>(num_samples);
    metrics.dc_offset_right = (num_channels > 1) ? (sum_r / static_cast<double>(num_samples)) : metrics.dc_offset_left;
    metrics.silence_ratio = static_cast<double>(silent_frames) / static_cast<double>(num_samples);
    if (true_peak_dbtp > 0.0) {
        metrics.inter_sample_peak_count = 1;  // At least one true-peak excursion > 0 dBTP detected
    }

    // Estimate noise floor from lowest 5th percentile of 100 ms RMS frames
    const int frame_len = std::max(1, static_cast<int>(std::llround(0.100 * std::max(1.0, sample_rate_hz))));
    std::vector<double> frame_db;
    for (int start = 0; start < num_samples; start += frame_len) {
        const int len = std::min(frame_len, num_samples - start);
        double sq = 0.0;
        for (int ch = 0; ch < num_channels; ++ch) {
            const float* data = buffer.getReadPointer(ch);
            for (int i = 0; i < len; ++i) {
                const double s = std::isfinite(data[start + i]) ? static_cast<double>(data[start + i]) : 0.0;
                sq += s * s;
            }
        }
        const double rms = std::sqrt(sq / (static_cast<double>(len) * num_channels));
        const double db = (rms <= 1e-12) ? -120.0 : std::max(-120.0, 20.0 * std::log10(rms));
        frame_db.push_back(db);
    }

    if (!frame_db.empty()) {
        std::sort(frame_db.begin(), frame_db.end());
        const size_t idx5 = static_cast<size_t>(0.05 * static_cast<double>(frame_db.size() - 1));
        metrics.noise_floor_dbfs = frame_db[idx5];
    }

    return metrics;
}

}  // namespace mastercraft::dsp
