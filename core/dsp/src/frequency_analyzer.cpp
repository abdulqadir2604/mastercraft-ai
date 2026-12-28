#include "mastercraft/dsp/frequency_analyzer.hpp"

#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <cmath>
#include <vector>

namespace mastercraft::dsp {

namespace {

constexpr int kFftOrder = 12;  // 2^12 = 4096
constexpr int kFftSize = 1 << kFftOrder;
constexpr double kPi = 3.14159265358979323846;

double power_to_db(double p) noexcept {
    if (p <= 1e-16) return -120.0;
    return std::max(-120.0, 10.0 * std::log10(p));
}

}  // namespace

FrequencyMetrics analyze_frequency(
    const juce::AudioBuffer<float>& buffer,
    double sample_rate_hz) {
    FrequencyMetrics metrics;
    const int num_channels = buffer.getNumChannels();
    const int num_samples = buffer.getNumSamples();
    if (num_channels <= 0 || num_samples <= 0 || sample_rate_hz <= 0.0) {
        return metrics;
    }

    juce::dsp::FFT fft(kFftOrder);
    std::vector<float> window(static_cast<size_t>(kFftSize), 0.0f);
    double window_power_sum = 0.0;
    for (int i = 0; i < kFftSize; ++i) {
        const double w = 0.5 * (1.0 - std::cos(2.0 * kPi * static_cast<double>(i) /
                                               static_cast<double>(kFftSize - 1)));
        window[static_cast<size_t>(i)] = static_cast<float>(w);
        window_power_sum += w * w;
    }

    const int num_bins = kFftSize / 2 + 1;
    std::vector<double> avg_power(static_cast<size_t>(num_bins), 0.0);
    std::vector<float> fft_data(static_cast<size_t>(kFftSize * 2), 0.0f);

    const int hop = kFftSize / 2;
    int frame_count = 0;

    for (int start = 0; start < num_samples; start += hop) {
        std::fill(fft_data.begin(), fft_data.end(), 0.0f);
        const int available = std::min(kFftSize, num_samples - start);
        for (int i = 0; i < available; ++i) {
            double mono = 0.0;
            for (int ch = 0; ch < num_channels; ++ch) {
                const float s = buffer.getSample(ch, start + i);
                mono += std::isfinite(s) ? static_cast<double>(s) : 0.0;
            }
            mono /= static_cast<double>(num_channels);
            fft_data[static_cast<size_t>(i)] = static_cast<float>(mono) * window[static_cast<size_t>(i)];
        }

        fft.performRealOnlyForwardTransform(fft_data.data(), true);

        for (int b = 0; b < num_bins; ++b) {
            const double re = fft_data[static_cast<size_t>(b * 2)];
            const double im = fft_data[static_cast<size_t>(b * 2 + 1)];
            const double mag2 = (re * re + im * im) / (window_power_sum * static_cast<double>(kFftSize));
            avg_power[static_cast<size_t>(b)] += (b == 0 || b == num_bins - 1) ? mag2 : 2.0 * mag2;
        }
        ++frame_count;
        if (start + kFftSize >= num_samples) break;
    }

    if (frame_count > 0) {
        for (double& p : avg_power) {
            p /= static_cast<double>(frame_count);
        }
    }

    metrics.spectrum_freqs_hz.resize(static_cast<size_t>(num_bins));
    metrics.avg_spectrum_db.resize(static_cast<size_t>(num_bins));

    const double bin_hz = sample_rate_hz / static_cast<double>(kFftSize);

    double centroid_num = 0.0;
    double centroid_den = 0.0;
    double sub_p = 0.0, bass_p = 0.0, low_mid_p = 0.0, mid_p = 0.0, pres_p = 0.0, high_p = 0.0;

    // Linear regression for spectral tilt (dB vs log2(freq)) between 50 Hz and 16 kHz
    double sum_x = 0.0, sum_y = 0.0, sum_xx = 0.0, sum_xy = 0.0;
    int tilt_count = 0;

    for (int b = 0; b < num_bins; ++b) {
        const double f = static_cast<double>(b) * bin_hz;
        const double p = avg_power[static_cast<size_t>(b)];
        const double db = power_to_db(p);

        metrics.spectrum_freqs_hz[static_cast<size_t>(b)] = f;
        metrics.avg_spectrum_db[static_cast<size_t>(b)] = db;

        if (f >= 20.0 && f <= 20000.0) {
            const double mag = std::sqrt(std::max(0.0, p));
            centroid_num += f * mag;
            centroid_den += mag;

            if (f < 60.0) sub_p += p;
            else if (f < 250.0) bass_p += p;
            else if (f < 500.0) low_mid_p += p;
            else if (f < 2000.0) mid_p += p;
            else if (f < 6000.0) pres_p += p;
            else high_p += p;
        }

        if (f >= 50.0 && f <= 16000.0 && p > 1e-15) {
            const double x = std::log2(f);
            sum_x += x;
            sum_y += db;
            sum_xx += x * x;
            sum_xy += x * db;
            ++tilt_count;
        }
    }

    if (centroid_den > 1e-15) {
        metrics.spectral_centroid_hz = centroid_num / centroid_den;
    }

    if (tilt_count >= 2) {
        const double n = static_cast<double>(tilt_count);
        const double denom = n * sum_xx - sum_x * sum_x;
        if (std::abs(denom) > 1e-12) {
            metrics.spectral_tilt_db_per_oct = (n * sum_xy - sum_x * sum_y) / denom;
        }
    }

    metrics.sub_bass_db = power_to_db(sub_p);
    metrics.bass_db = power_to_db(bass_p);
    metrics.low_mid_db = power_to_db(low_mid_p);
    metrics.midrange_db = power_to_db(mid_p);
    metrics.presence_db = power_to_db(pres_p);
    metrics.high_freq_db = power_to_db(high_p);

    return metrics;
}

}  // namespace mastercraft::dsp
