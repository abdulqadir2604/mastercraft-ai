#include "mastercraft/dsp/loudness_analyzer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <vector>

namespace mastercraft::dsp {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kSilenceDb = -120.0;

struct Biquad {
    double b0{1.0}, b1{0.0}, b2{0.0};
    double a1{0.0}, a2{0.0};
    double z1{0.0}, z2{0.0};

    double process(double x) noexcept {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

// ITU-R BS.1770-4 Stage 1: High-shelf pre-filter (+3.99984385 dB above ~1681.97 Hz)
Biquad make_k_stage1(double fs) {
    constexpr double db = 3.999843853973347;
    constexpr double f0 = 1681.974450955533;
    constexpr double Q = 0.7071752369554196;

    const double K = std::tan(kPi * f0 / fs);
    const double Vh = std::pow(10.0, db / 20.0);
    const double Vb = std::pow(Vh, 0.4996667741545416);
    const double a0 = 1.0 + K / Q + K * K;

    Biquad bq;
    bq.b0 = (Vh + Vb * K / Q + K * K) / a0;
    bq.b1 = 2.0 * (K * K - Vh) / a0;
    bq.b2 = (Vh - Vb * K / Q + K * K) / a0;
    bq.a1 = 2.0 * (K * K - 1.0) / a0;
    bq.a2 = (1.0 - K / Q + K * K) / a0;
    return bq;
}

// ITU-R BS.1770-4 Stage 2: Revised Low-frequency B-weighting (RLB) high-pass (~38.135 Hz)
Biquad make_k_stage2(double fs) {
    constexpr double f0 = 38.13547087602444;
    constexpr double Q = 0.5003270373238773;

    const double K = std::tan(kPi * f0 / fs);
    const double a0 = 1.0 + K / Q + K * K;

    Biquad bq;
    bq.b0 = 1.0 / a0;
    bq.b1 = -2.0 / a0;
    bq.b2 = 1.0 / a0;
    bq.a1 = 2.0 * (K * K - 1.0) / a0;
    bq.a2 = (1.0 - K / Q + K * K) / a0;
    return bq;
}

double linear_to_dbfs(double v) noexcept {
    if (v <= 1e-12) return kSilenceDb;
    return std::max(kSilenceDb, 20.0 * std::log10(v));
}

double power_to_lufs(double mean_square_sum) noexcept {
    if (mean_square_sum <= 1e-14) return kSilenceDb;
    return std::max(kSilenceDb, -0.691 + 10.0 * std::log10(mean_square_sum));
}

// 4x polyphase FIR interpolator (4 phases x 12 taps) per ITU-R BS.1770-4 Annex 2
std::array<std::array<double, 12>, 4> make_true_peak_polyphase_taps() {
    // Windowed-sinc (Kaiser/Hann) 48-tap prototype for 4x interpolation
    constexpr int kPhases = 4;
    constexpr int kTapsPerPhase = 12;
    constexpr int kTotalTaps = kPhases * kTapsPerPhase;
    std::array<std::array<double, kTapsPerPhase>, kPhases> phases{};

    const double center = static_cast<double>(kTotalTaps - 1) * 0.5;
    for (int p = 0; p < kPhases; ++p) {
        double phase_sum = 0.0;
        for (int t = 0; t < kTapsPerPhase; ++t) {
            const int n = t * kPhases + p;
            const double x = (static_cast<double>(n) - center) / static_cast<double>(kPhases);
            const double sinc = (std::abs(x) < 1e-9) ? 1.0 : std::sin(kPi * x) / (kPi * x);
            const double hann = 0.5 * (1.0 - std::cos(2.0 * kPi * static_cast<double>(n) /
                                                      static_cast<double>(kTotalTaps - 1)));
            const double h = sinc * hann;
            phases[static_cast<size_t>(p)][static_cast<size_t>(t)] = h;
            phase_sum += h;
        }
        if (std::abs(phase_sum) > 1e-12) {
            for (int t = 0; t < kTapsPerPhase; ++t) {
                phases[static_cast<size_t>(p)][static_cast<size_t>(t)] /= phase_sum;
            }
        }
    }
    return phases;
}

double compute_true_peak_linear(const juce::AudioBuffer<float>& buffer) {
    const int num_channels = buffer.getNumChannels();
    const int num_samples = buffer.getNumSamples();
    if (num_channels <= 0 || num_samples <= 0) return 0.0;

    static const auto phases = make_true_peak_polyphase_taps();
    constexpr int kTaps = 12;
    double max_tp = 0.0;

    for (int ch = 0; ch < num_channels; ++ch) {
        const float* data = buffer.getReadPointer(ch);
        std::array<double, kTaps> delay{};
        int write_idx = 0;

        for (int i = 0; i < num_samples; ++i) {
            const double raw = std::isfinite(data[i]) ? static_cast<double>(data[i]) : 0.0;
            max_tp = std::max(max_tp, std::abs(raw));

            delay[static_cast<size_t>(write_idx)] = raw;
            for (int p = 0; p < 4; ++p) {
                double acc = 0.0;
                for (int t = 0; t < kTaps; ++t) {
                    const int idx = (write_idx - t + kTaps) % kTaps;
                    acc += delay[static_cast<size_t>(idx)] *
                           phases[static_cast<size_t>(p)][static_cast<size_t>(t)];
                }
                max_tp = std::max(max_tp, std::abs(acc));
            }
            write_idx = (write_idx + 1) % kTaps;
        }
    }

    return max_tp;
}

}  // namespace

LoudnessMetrics analyze_loudness(
    const juce::AudioBuffer<float>& buffer,
    double sample_rate_hz) {
    LoudnessMetrics metrics;
    const int num_channels = buffer.getNumChannels();
    const int num_samples = buffer.getNumSamples();
    if (num_channels <= 0 || num_samples <= 0 || sample_rate_hz <= 0.0) {
        return metrics;
    }

    // 1. Sample peak & RMS across all channels
    double sum_squares = 0.0;
    double max_sample_peak = 0.0;
    for (int ch = 0; ch < num_channels; ++ch) {
        const float* data = buffer.getReadPointer(ch);
        for (int i = 0; i < num_samples; ++i) {
            const double s = std::isfinite(data[i]) ? static_cast<double>(data[i]) : 0.0;
            max_sample_peak = std::max(max_sample_peak, std::abs(s));
            sum_squares += s * s;
        }
    }

    const double total_rms = std::sqrt(sum_squares / (static_cast<double>(num_samples) * num_channels));
    metrics.rms_dbfs = linear_to_dbfs(total_rms);
    metrics.sample_peak_dbfs = linear_to_dbfs(max_sample_peak);
    metrics.peak_to_average_db = std::max(0.0, metrics.sample_peak_dbfs - metrics.rms_dbfs);

    // 2. 4x oversampled True Peak
    const double tp_linear = compute_true_peak_linear(buffer);
    metrics.true_peak_dbtp = linear_to_dbfs(tp_linear);

    // 3. K-weighting filter & block energy (400 ms blocks, 100 ms hop)
    std::vector<Biquad> s1(static_cast<size_t>(num_channels), make_k_stage1(sample_rate_hz));
    std::vector<Biquad> s2(static_cast<size_t>(num_channels), make_k_stage2(sample_rate_hz));

    const int hop_samples = std::max(1, static_cast<int>(std::llround(0.100 * sample_rate_hz)));
    std::vector<double> hop_energies;
    hop_energies.reserve(static_cast<size_t>(num_samples / hop_samples + 1));

    double current_hop_energy = 0.0;
    int samples_in_hop = 0;

    for (int i = 0; i < num_samples; ++i) {
        double frame_power = 0.0;
        for (int ch = 0; ch < num_channels; ++ch) {
            const float raw = buffer.getSample(ch, i);
            const double x = std::isfinite(raw) ? static_cast<double>(raw) : 0.0;
            const double k1 = s1[static_cast<size_t>(ch)].process(x);
            const double k2 = s2[static_cast<size_t>(ch)].process(k1);
            frame_power += k2 * k2;
        }
        current_hop_energy += frame_power;
        ++samples_in_hop;

        if (samples_in_hop >= hop_samples) {
            hop_energies.push_back(current_hop_energy / static_cast<double>(samples_in_hop));
            current_hop_energy = 0.0;
            samples_in_hop = 0;
        }
    }
    if (samples_in_hop > 0 && hop_energies.empty()) {
        hop_energies.push_back(current_hop_energy / static_cast<double>(samples_in_hop));
    }

    // Momentary (400 ms = 4 hops)
    std::vector<double> momentary_powers;
    if (hop_energies.size() >= 4) {
        for (size_t i = 0; i + 4 <= hop_energies.size(); ++i) {
            const double avg_p = (hop_energies[i] + hop_energies[i + 1] +
                                  hop_energies[i + 2] + hop_energies[i + 3]) * 0.25;
            momentary_powers.push_back(avg_p);
            metrics.momentary_max_lufs = std::max(metrics.momentary_max_lufs, power_to_lufs(avg_p));
        }
    } else if (!hop_energies.empty()) {
        const double avg_p = std::accumulate(hop_energies.begin(), hop_energies.end(), 0.0) /
                             static_cast<double>(hop_energies.size());
        momentary_powers.push_back(avg_p);
        metrics.momentary_max_lufs = power_to_lufs(avg_p);
    }

    // Short-term (3.0 s = 30 hops)
    std::vector<double> short_term_lufs;
    if (hop_energies.size() >= 30) {
        for (size_t i = 0; i + 30 <= hop_energies.size(); ++i) {
            double sum_p = 0.0;
            for (size_t j = 0; j < 30; ++j) sum_p += hop_energies[i + j];
            const double lufs = power_to_lufs(sum_p / 30.0);
            short_term_lufs.push_back(lufs);
            metrics.short_term_max_lufs = std::max(metrics.short_term_max_lufs, lufs);
        }
    } else {
        metrics.short_term_max_lufs = metrics.momentary_max_lufs;
    }

    // EBU R128 Dual Gating for Integrated LUFS
    std::vector<double> abs_gated;
    for (double p : momentary_powers) {
        if (power_to_lufs(p) > -70.0) {
            abs_gated.push_back(p);
        }
    }

    if (!abs_gated.empty()) {
        const double abs_mean = std::accumulate(abs_gated.begin(), abs_gated.end(), 0.0) /
                                static_cast<double>(abs_gated.size());
        const double rel_thresh_lufs = power_to_lufs(abs_mean) - 10.0;

        std::vector<double> rel_gated;
        for (double p : abs_gated) {
            if (power_to_lufs(p) > rel_thresh_lufs) {
                rel_gated.push_back(p);
            }
        }
        if (!rel_gated.empty()) {
            const double rel_mean = std::accumulate(rel_gated.begin(), rel_gated.end(), 0.0) /
                                    static_cast<double>(rel_gated.size());
            metrics.integrated_lufs = power_to_lufs(rel_mean);
        }
    }

    // Loudness Range (LRA) per EBU Tech 3342 (10th to 95th percentile of gated short-term)
    if (short_term_lufs.size() >= 2) {
        std::vector<double> st_abs;
        for (double l : short_term_lufs) {
            if (l > -70.0) st_abs.push_back(l);
        }
        if (!st_abs.empty()) {
            double power_sum = 0.0;
            for (double l : st_abs) power_sum += std::pow(10.0, (l + 0.691) / 10.0);
            const double rel_gate = power_to_lufs(power_sum / static_cast<double>(st_abs.size())) - 20.0;

            std::vector<double> st_rel;
            for (double l : st_abs) {
                if (l > rel_gate) st_rel.push_back(l);
            }
            if (st_rel.size() >= 2) {
                std::sort(st_rel.begin(), st_rel.end());
                const size_t idx10 = static_cast<size_t>(0.10 * static_cast<double>(st_rel.size() - 1));
                const size_t idx95 = static_cast<size_t>(0.95 * static_cast<double>(st_rel.size() - 1));
                metrics.loudness_range_lu = std::max(0.0, st_rel[idx95] - st_rel[idx10]);
            }
        }
    }

    return metrics;
}

}  // namespace mastercraft::dsp
