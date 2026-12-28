#include "mastercraft/dsp/stereo_analyzer.hpp"

#include <algorithm>
#include <cmath>

namespace mastercraft::dsp {

namespace {

double linear_to_db(double v) noexcept {
    if (v <= 1e-12) return -120.0;
    return std::max(-120.0, 20.0 * std::log10(v));
}

}  // namespace

StereoMetrics analyze_stereo(const juce::AudioBuffer<float>& buffer) {
    StereoMetrics metrics;
    const int num_channels = buffer.getNumChannels();
    const int num_samples = buffer.getNumSamples();
    if (num_channels <= 0 || num_samples <= 0) {
        return metrics;
    }

    if (num_channels == 1) {
        double sum_sq = 0.0;
        const float* data = buffer.getReadPointer(0);
        for (int i = 0; i < num_samples; ++i) {
            const double s = std::isfinite(data[i]) ? static_cast<double>(data[i]) : 0.0;
            sum_sq += s * s;
        }
        const double rms = std::sqrt(sum_sq / static_cast<double>(num_samples));
        const double db = linear_to_db(rms);
        metrics.left_rms_dbfs = db;
        metrics.right_rms_dbfs = db;
        metrics.mid_energy_dbfs = db;
        metrics.side_energy_dbfs = -120.0;
        metrics.correlation = 1.0;
        metrics.stereo_width = 0.0;
        metrics.mono_compatibility_db = 0.0;
        metrics.lr_balance_db = 0.0;
        return metrics;
    }

    const float* left = buffer.getReadPointer(0);
    const float* right = buffer.getReadPointer(1);

    double ll = 0.0, rr = 0.0, lr = 0.0;
    double mid_sq = 0.0, side_sq = 0.0;

    for (int i = 0; i < num_samples; ++i) {
        const double l = std::isfinite(left[i]) ? static_cast<double>(left[i]) : 0.0;
        const double r = std::isfinite(right[i]) ? static_cast<double>(right[i]) : 0.0;

        ll += l * l;
        rr += r * r;
        lr += l * r;

        const double m = 0.5 * (l + r);
        const double s = 0.5 * (l - r);
        mid_sq += m * m;
        side_sq += s * s;
    }

    const double n = static_cast<double>(num_samples);
    const double l_rms = std::sqrt(ll / n);
    const double r_rms = std::sqrt(rr / n);
    const double m_rms = std::sqrt(mid_sq / n);
    const double s_rms = std::sqrt(side_sq / n);

    metrics.left_rms_dbfs = linear_to_db(l_rms);
    metrics.right_rms_dbfs = linear_to_db(r_rms);
    metrics.mid_energy_dbfs = linear_to_db(m_rms);
    metrics.side_energy_dbfs = linear_to_db(s_rms);
    metrics.lr_balance_db = metrics.left_rms_dbfs - metrics.right_rms_dbfs;

    const double denom = std::sqrt(ll * rr);
    if (denom > 1e-14) {
        metrics.correlation = std::clamp(lr / denom, -1.0, 1.0);
    } else {
        metrics.correlation = 1.0;
    }

    const double total_ms = mid_sq + side_sq;
    if (total_ms > 1e-14) {
        metrics.stereo_width = std::clamp(side_sq / total_ms, 0.0, 1.0);
    }

    const double stereo_avg_rms = std::sqrt(0.5 * (ll + rr) / n);
    if (stereo_avg_rms > 1e-12) {
        metrics.mono_compatibility_db = linear_to_db(m_rms) - linear_to_db(stereo_avg_rms);
    }

    metrics.polarity_inverted_suspected = (metrics.correlation < -0.5);

    return metrics;
}

}  // namespace mastercraft::dsp
