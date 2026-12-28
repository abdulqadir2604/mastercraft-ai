#include "mastercraft/dsp/dynamics_analyzer.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <vector>

namespace mastercraft::dsp {

namespace {

double linear_to_db(double v) noexcept {
    if (v <= 1e-12) return -120.0;
    return std::max(-120.0, 20.0 * std::log10(v));
}

}  // namespace

DynamicsMetrics analyze_dynamics(
    const juce::AudioBuffer<float>& buffer,
    double sample_rate_hz) {
    DynamicsMetrics metrics;
    const int num_channels = buffer.getNumChannels();
    const int num_samples = buffer.getNumSamples();
    if (num_channels <= 0 || num_samples <= 0 || sample_rate_hz <= 0.0) {
        return metrics;
    }

    double sum_sq = 0.0;
    double peak = 0.0;
    for (int ch = 0; ch < num_channels; ++ch) {
        const float* data = buffer.getReadPointer(ch);
        for (int i = 0; i < num_samples; ++i) {
            const double s = std::isfinite(data[i]) ? static_cast<double>(data[i]) : 0.0;
            peak = std::max(peak, std::abs(s));
            sum_sq += s * s;
        }
    }

    const double rms = std::sqrt(sum_sq / (static_cast<double>(num_samples) * num_channels));
    if (rms > 1e-12 && peak > 1e-12) {
        metrics.crest_factor_db = std::max(0.0, linear_to_db(peak) - linear_to_db(rms));
    }

    // Macro-dynamics: 500 ms windows
    const int macro_win = std::max(1, static_cast<int>(std::llround(0.50 * sample_rate_hz)));
    std::vector<double> macro_rms_db;
    for (int start = 0; start < num_samples; start += macro_win) {
        const int len = std::min(macro_win, num_samples - start);
        double w_sq = 0.0;
        for (int ch = 0; ch < num_channels; ++ch) {
            const float* data = buffer.getReadPointer(ch);
            for (int i = 0; i < len; ++i) {
                const double s = std::isfinite(data[start + i]) ? static_cast<double>(data[start + i]) : 0.0;
                w_sq += s * s;
            }
        }
        const double w_rms = std::sqrt(w_sq / (static_cast<double>(len) * num_channels));
        const double db = linear_to_db(w_rms);
        if (db > -70.0) {
            macro_rms_db.push_back(db);
        }
    }

    if (macro_rms_db.size() >= 2) {
        const double mean = std::accumulate(macro_rms_db.begin(), macro_rms_db.end(), 0.0) /
                            static_cast<double>(macro_rms_db.size());
        double var = 0.0;
        for (double v : macro_rms_db) {
            const double d = v - mean;
            var += d * d;
        }
        metrics.rms_std_dev_db = std::sqrt(var / static_cast<double>(macro_rms_db.size()));

        std::sort(macro_rms_db.begin(), macro_rms_db.end());
        const size_t i10 = static_cast<size_t>(0.10 * static_cast<double>(macro_rms_db.size() - 1));
        const size_t i95 = static_cast<size_t>(0.95 * static_cast<double>(macro_rms_db.size() - 1));
        metrics.macro_dynamic_range_db = std::max(0.0, macro_rms_db[i95] - macro_rms_db[i10]);
    }

    // Micro-transient crest: average crest factor over active 50 ms windows
    const int micro_win = std::max(1, static_cast<int>(std::llround(0.05 * sample_rate_hz)));
    double micro_crest_sum = 0.0;
    int micro_count = 0;
    for (int start = 0; start < num_samples; start += micro_win) {
        const int len = std::min(micro_win, num_samples - start);
        double w_sq = 0.0;
        double w_peak = 0.0;
        for (int ch = 0; ch < num_channels; ++ch) {
            const float* data = buffer.getReadPointer(ch);
            for (int i = 0; i < len; ++i) {
                const double s = std::isfinite(data[start + i]) ? static_cast<double>(data[start + i]) : 0.0;
                w_peak = std::max(w_peak, std::abs(s));
                w_sq += s * s;
            }
        }
        const double w_rms = std::sqrt(w_sq / (static_cast<double>(len) * num_channels));
        if (linear_to_db(w_rms) > -60.0 && w_peak > 1e-12) {
            micro_crest_sum += std::max(0.0, linear_to_db(w_peak) - linear_to_db(w_rms));
            ++micro_count;
        }
    }
    if (micro_count > 0) {
        metrics.micro_transient_crest_db = micro_crest_sum / static_cast<double>(micro_count);
    }

    return metrics;
}

}  // namespace mastercraft::dsp
