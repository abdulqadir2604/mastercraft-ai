#include "mastercraft/native/native_processors.hpp"

#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>

namespace mastercraft::native {

namespace {

constexpr double kPi = 3.14159265358979323846;

void save_params_json(const juce::AudioProcessor& proc, juce::MemoryBlock& dest) {
    nlohmann::json j = nlohmann::json::object();
    for (auto* p : proc.getParameters()) {
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(p)) {
            j[ranged->getParameterID().toStdString()] = p->getValue();
        }
    }
    const std::string dump = j.dump();
    dest.replaceAll(dump.data(), dump.size());
}

void load_params_json(juce::AudioProcessor& proc, const void* data, int size) {
    if (!data || size <= 0) return;
    try {
        const std::string raw(static_cast<const char*>(data), static_cast<size_t>(size));
        const auto j = nlohmann::json::parse(raw);
        for (auto* p : proc.getParameters()) {
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(p)) {
                const auto id = ranged->getParameterID().toStdString();
                if (j.contains(id) && j[id].is_number()) {
                    p->setValueNotifyingHost(std::clamp(j[id].get<float>(), 0.0f, 1.0f));
                }
            }
        }
    } catch (...) {
    }
}

bool supports_mono_or_stereo(const juce::AudioProcessor::BusesLayout& layouts) {
    const auto& out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) {
        return false;
    }
    return layouts.getMainInputChannelSet() == out;
}

}  // namespace

// ======================== NativeParametricEq ========================

NativeParametricEq::NativeParametricEq()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)) {
    addParameter(hpf_freq_ = new juce::AudioParameterFloat(
        juce::ParameterID{"hpf_freq_hz", 1}, "HPF Freq",
        juce::NormalisableRange<float>(16.0f, 120.0f, 0.5f, 0.4f), 20.0f, "Hz"));
    addParameter(low_freq_ = new juce::AudioParameterFloat(
        juce::ParameterID{"low_freq_hz", 1}, "Low Freq",
        juce::NormalisableRange<float>(20.0f, 400.0f, 0.5f, 0.35f), 80.0f, "Hz"));
    addParameter(low_gain_ = new juce::AudioParameterFloat(
        juce::ParameterID{"low_gain_db", 1}, "Low Gain",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f, "dB"));
    addParameter(mid_freq_ = new juce::AudioParameterFloat(
        juce::ParameterID{"mid_freq_hz", 1}, "Mid Freq",
        juce::NormalisableRange<float>(100.0f, 4000.0f, 1.0f, 0.35f), 300.0f, "Hz"));
    addParameter(mid_gain_ = new juce::AudioParameterFloat(
        juce::ParameterID{"mid_gain_db", 1}, "Mid Gain",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f, "dB"));
    addParameter(mid_q_ = new juce::AudioParameterFloat(
        juce::ParameterID{"mid_q", 1}, "Mid Q",
        juce::NormalisableRange<float>(0.3f, 8.0f, 0.05f, 0.5f), 1.0f, ""));
    addParameter(high_mid_freq_ = new juce::AudioParameterFloat(
        juce::ParameterID{"high_mid_freq_hz", 1}, "High-Mid Freq",
        juce::NormalisableRange<float>(800.0f, 10000.0f, 1.0f, 0.4f), 2500.0f, "Hz"));
    addParameter(high_mid_gain_ = new juce::AudioParameterFloat(
        juce::ParameterID{"high_mid_gain_db", 1}, "High-Mid Gain",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f, "dB"));
    addParameter(high_mid_q_ = new juce::AudioParameterFloat(
        juce::ParameterID{"high_mid_q", 1}, "High-Mid Q",
        juce::NormalisableRange<float>(0.3f, 8.0f, 0.05f, 0.5f), 1.0f, ""));
    addParameter(high_freq_ = new juce::AudioParameterFloat(
        juce::ParameterID{"high_freq_hz", 1}, "High Freq",
        juce::NormalisableRange<float>(3000.0f, 18000.0f, 1.0f, 0.4f), 10000.0f, "Hz"));
    addParameter(high_gain_ = new juce::AudioParameterFloat(
        juce::ParameterID{"high_gain_db", 1}, "High Gain",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f, "dB"));
}

bool NativeParametricEq::isBusesLayoutSupported(const BusesLayout& layouts) const {
    return supports_mono_or_stereo(layouts);
}

void NativeParametricEq::prepareToPlay(double sampleRate, int) {
    sample_rate_ = std::max(8000.0, sampleRate);
    hpf_.reset();
    low_shelf_.reset();
    mid_bell_.reset();
    high_mid_bell_.reset();
    high_shelf_.reset();
    update_filters();
}

void NativeParametricEq::update_filters() {
    const double fs = sample_rate_;
    // 2nd-order Butterworth HPF
    {
        const double w0 = 2.0 * kPi * static_cast<double>(hpf_freq_->get()) / fs;
        const double alpha = std::sin(w0) / std::sqrt(2.0);
        const double cosw = std::cos(w0);
        const double a0 = 1.0 + alpha;
        hpf_.b0 = ((1.0 + cosw) * 0.5) / a0;
        hpf_.b1 = -(1.0 + cosw) / a0;
        hpf_.b2 = ((1.0 + cosw) * 0.5) / a0;
        hpf_.a1 = (-2.0 * cosw) / a0;
        hpf_.a2 = (1.0 - alpha) / a0;
    }
    // Low shelf
    {
        const double A = std::pow(10.0, static_cast<double>(low_gain_->get()) / 40.0);
        const double w0 = 2.0 * kPi * static_cast<double>(low_freq_->get()) / fs;
        const double alpha = std::sin(w0) / 2.0 * std::sqrt(2.0);
        const double cosw = std::cos(w0);
        const double sqA = 2.0 * std::sqrt(A) * alpha;
        const double a0 = (A + 1.0) + (A - 1.0) * cosw + sqA;
        low_shelf_.b0 = (A * ((A + 1.0) - (A - 1.0) * cosw + sqA)) / a0;
        low_shelf_.b1 = (2.0 * A * ((A - 1.0) - (A + 1.0) * cosw)) / a0;
        low_shelf_.b2 = (A * ((A + 1.0) - (A - 1.0) * cosw - sqA)) / a0;
        low_shelf_.a1 = (-2.0 * ((A - 1.0) + (A + 1.0) * cosw)) / a0;
        low_shelf_.a2 = ((A + 1.0) + (A - 1.0) * cosw - sqA) / a0;
    }
    // Low-mid bell
    {
        const double A = std::pow(10.0, static_cast<double>(mid_gain_->get()) / 40.0);
        const double w0 = 2.0 * kPi * static_cast<double>(mid_freq_->get()) / fs;
        const double alpha = std::sin(w0) / (2.0 * std::max(0.1, static_cast<double>(mid_q_->get())));
        const double cosw = std::cos(w0);
        const double a0 = 1.0 + alpha / A;
        mid_bell_.b0 = (1.0 + alpha * A) / a0;
        mid_bell_.b1 = (-2.0 * cosw) / a0;
        mid_bell_.b2 = (1.0 - alpha * A) / a0;
        mid_bell_.a1 = (-2.0 * cosw) / a0;
        mid_bell_.a2 = (1.0 - alpha / A) / a0;
    }
    // High-mid bell
    {
        const double A = std::pow(10.0, static_cast<double>(high_mid_gain_->get()) / 40.0);
        const double w0 = 2.0 * kPi * static_cast<double>(high_mid_freq_->get()) / fs;
        const double alpha = std::sin(w0) / (2.0 * std::max(0.1, static_cast<double>(high_mid_q_->get())));
        const double cosw = std::cos(w0);
        const double a0 = 1.0 + alpha / A;
        high_mid_bell_.b0 = (1.0 + alpha * A) / a0;
        high_mid_bell_.b1 = (-2.0 * cosw) / a0;
        high_mid_bell_.b2 = (1.0 - alpha * A) / a0;
        high_mid_bell_.a1 = (-2.0 * cosw) / a0;
        high_mid_bell_.a2 = (1.0 - alpha / A) / a0;
    }
    // High shelf
    {
        const double A = std::pow(10.0, static_cast<double>(high_gain_->get()) / 40.0);
        const double w0 = 2.0 * kPi * static_cast<double>(high_freq_->get()) / fs;
        const double alpha = std::sin(w0) / 2.0 * std::sqrt(2.0);
        const double cosw = std::cos(w0);
        const double sqA = 2.0 * std::sqrt(A) * alpha;
        const double a0 = (A + 1.0) - (A - 1.0) * cosw + sqA;
        high_shelf_.b0 = (A * ((A + 1.0) + (A - 1.0) * cosw + sqA)) / a0;
        high_shelf_.b1 = (-2.0 * A * ((A - 1.0) + (A + 1.0) * cosw)) / a0;
        high_shelf_.b2 = (A * ((A + 1.0) + (A - 1.0) * cosw - sqA)) / a0;
        high_shelf_.a1 = (2.0 * ((A - 1.0) - (A + 1.0) * cosw)) / a0;
        high_shelf_.a2 = ((A + 1.0) - (A - 1.0) * cosw - sqA) / a0;
    }
}

void NativeParametricEq::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    update_filters();
    const int num_ch = std::min(2, buffer.getNumChannels());
    const int num_samples = buffer.getNumSamples();
    const bool hpf_active = hpf_freq_->get() > 16.5f;

    for (int ch = 0; ch < num_ch; ++ch) {
        float* data = buffer.getWritePointer(ch);
        for (int i = 0; i < num_samples; ++i) {
            double x = static_cast<double>(data[i]);
            if (hpf_active) x = hpf_.process(ch, x);
            x = low_shelf_.process(ch, x);
            x = mid_bell_.process(ch, x);
            x = high_mid_bell_.process(ch, x);
            x = high_shelf_.process(ch, x);
            data[i] = static_cast<float>(x);
        }
    }
}

void NativeParametricEq::getStateInformation(juce::MemoryBlock& destData) {
    save_params_json(*this, destData);
}

void NativeParametricEq::setStateInformation(const void* data, int sizeInBytes) {
    load_params_json(*this, data, sizeInBytes);
}

// ======================== NativeCompressor ========================

NativeCompressor::NativeCompressor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)) {
    addParameter(threshold_db_ = new juce::AudioParameterFloat(
        juce::ParameterID{"threshold_db", 1}, "Threshold",
        juce::NormalisableRange<float>(-40.0f, 0.0f, 0.1f), -14.0f, "dB"));
    addParameter(ratio_ = new juce::AudioParameterFloat(
        juce::ParameterID{"ratio", 1}, "Ratio",
        juce::NormalisableRange<float>(1.0f, 10.0f, 0.1f, 0.5f), 2.0f, ":1"));
    addParameter(attack_ms_ = new juce::AudioParameterFloat(
        juce::ParameterID{"attack_ms", 1}, "Attack",
        juce::NormalisableRange<float>(1.0f, 100.0f, 0.5f, 0.5f), 15.0f, "ms"));
    addParameter(release_ms_ = new juce::AudioParameterFloat(
        juce::ParameterID{"release_ms", 1}, "Release",
        juce::NormalisableRange<float>(20.0f, 1000.0f, 1.0f, 0.5f), 150.0f, "ms"));
    addParameter(knee_db_ = new juce::AudioParameterFloat(
        juce::ParameterID{"knee_db", 1}, "Knee",
        juce::NormalisableRange<float>(0.0f, 12.0f, 0.5f), 4.0f, "dB"));
    addParameter(makeup_db_ = new juce::AudioParameterFloat(
        juce::ParameterID{"makeup_db", 1}, "Makeup Gain",
        juce::NormalisableRange<float>(-6.0f, 12.0f, 0.1f), 0.0f, "dB"));
    addParameter(mix_pct_ = new juce::AudioParameterFloat(
        juce::ParameterID{"mix_pct", 1}, "Parallel Mix",
        juce::NormalisableRange<float>(0.0f, 100.0f, 1.0f), 100.0f, "%"));
}

bool NativeCompressor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    return supports_mono_or_stereo(layouts);
}

void NativeCompressor::prepareToPlay(double sampleRate, int) {
    sample_rate_ = std::max(8000.0, sampleRate);
    env_db_ = -120.0;
}

void NativeCompressor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    const int num_ch = buffer.getNumChannels();
    const int num_samples = buffer.getNumSamples();
    if (num_ch <= 0 || num_samples <= 0) return;

    const double thresh = static_cast<double>(threshold_db_->get());
    const double ratio = std::max(1.0, static_cast<double>(ratio_->get()));
    const double knee = static_cast<double>(knee_db_->get());
    const double atk_coeff = std::exp(-1.0 / (0.001 * static_cast<double>(attack_ms_->get()) * sample_rate_));
    const double rel_coeff = std::exp(-1.0 / (0.001 * static_cast<double>(release_ms_->get()) * sample_rate_));
    const double makeup = std::pow(10.0, static_cast<double>(makeup_db_->get()) / 20.0);
    const float mix = mix_pct_->get() / 100.0f;

    for (int i = 0; i < num_samples; ++i) {
        double peak = 0.0;
        for (int ch = 0; ch < num_ch; ++ch) {
            peak = std::max(peak, static_cast<double>(std::abs(buffer.getSample(ch, i))));
        }
        const double level_db = (peak <= 1e-6) ? -120.0 : 20.0 * std::log10(peak);
        const double coeff = (level_db > env_db_) ? atk_coeff : rel_coeff;
        env_db_ = coeff * env_db_ + (1.0 - coeff) * level_db;

        double gr_db = 0.0;
        const double over = env_db_ - thresh;
        if (knee > 0.1 && over > -knee * 0.5 && over < knee * 0.5) {
            const double x = over + knee * 0.5;
            gr_db = -(1.0 - 1.0 / ratio) * (x * x) / (2.0 * knee);
        } else if (over > 0.0) {
            gr_db = -over * (1.0 - 1.0 / ratio);
        }

        const float wet_gain = static_cast<float>(std::pow(10.0, gr_db / 20.0) * makeup);
        for (int ch = 0; ch < num_ch; ++ch) {
            const float dry = buffer.getSample(ch, i);
            const float wet = dry * wet_gain;
            buffer.setSample(ch, i, dry * (1.0f - mix) + wet * mix);
        }
    }
}

void NativeCompressor::getStateInformation(juce::MemoryBlock& destData) {
    save_params_json(*this, destData);
}

void NativeCompressor::setStateInformation(const void* data, int sizeInBytes) {
    load_params_json(*this, data, sizeInBytes);
}

// ======================== NativeHarmonicSaturator ========================

NativeHarmonicSaturator::NativeHarmonicSaturator()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)) {
    addParameter(drive_db_ = new juce::AudioParameterFloat(
        juce::ParameterID{"drive_db", 1}, "Drive",
        juce::NormalisableRange<float>(0.0f, 12.0f, 0.1f), 2.5f, "dB"));
    addParameter(warmth_ = new juce::AudioParameterFloat(
        juce::ParameterID{"warmth", 1}, "Tape/Tube Warmth",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.35f, ""));
    addParameter(mix_pct_ = new juce::AudioParameterFloat(
        juce::ParameterID{"mix_pct", 1}, "Mix",
        juce::NormalisableRange<float>(0.0f, 100.0f, 1.0f), 50.0f, "%"));
    addParameter(output_db_ = new juce::AudioParameterFloat(
        juce::ParameterID{"output_db", 1}, "Output",
        juce::NormalisableRange<float>(-6.0f, 6.0f, 0.1f), 0.0f, "dB"));
}

bool NativeHarmonicSaturator::isBusesLayoutSupported(const BusesLayout& layouts) const {
    return supports_mono_or_stereo(layouts);
}

void NativeHarmonicSaturator::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    const double drive = std::pow(10.0, static_cast<double>(drive_db_->get()) / 20.0);
    const double bias = static_cast<double>(warmth_->get()) * 0.15;
    const float mix = mix_pct_->get() / 100.0f;
    const float out_g = std::pow(10.0f, output_db_->get() / 20.0f);
    const double norm = std::tanh(drive);

    const int num_ch = buffer.getNumChannels();
    const int num_samples = buffer.getNumSamples();
    for (int ch = 0; ch < num_ch; ++ch) {
        float* data = buffer.getWritePointer(ch);
        for (int i = 0; i < num_samples; ++i) {
            const float dry = data[i];
            const double driven = static_cast<double>(dry) * drive;
            const double sat = (std::tanh(driven + bias) - std::tanh(bias)) / std::max(1.0, norm);
            const float wet = static_cast<float>(sat);
            data[i] = (dry * (1.0f - mix) + wet * mix) * out_g;
        }
    }
}

void NativeHarmonicSaturator::getStateInformation(juce::MemoryBlock& destData) {
    save_params_json(*this, destData);
}

void NativeHarmonicSaturator::setStateInformation(const void* data, int sizeInBytes) {
    load_params_json(*this, data, sizeInBytes);
}

// ======================== NativeMsUtility ========================

NativeMsUtility::NativeMsUtility()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)) {
    addParameter(width_pct_ = new juce::AudioParameterFloat(
        juce::ParameterID{"width_pct", 1}, "Stereo Width",
        juce::NormalisableRange<float>(0.0f, 200.0f, 1.0f), 100.0f, "%"));
    addParameter(mid_gain_db_ = new juce::AudioParameterFloat(
        juce::ParameterID{"mid_gain_db", 1}, "Mid Gain",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f, "dB"));
    addParameter(side_gain_db_ = new juce::AudioParameterFloat(
        juce::ParameterID{"side_gain_db", 1}, "Side Gain",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f, "dB"));
}

bool NativeMsUtility::isBusesLayoutSupported(const BusesLayout& layouts) const {
    return supports_mono_or_stereo(layouts);
}

void NativeMsUtility::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    if (buffer.getNumChannels() < 2) return;
    const float width = width_pct_->get() / 100.0f;
    const float mid_g = std::pow(10.0f, mid_gain_db_->get() / 20.0f);
    const float side_g = std::pow(10.0f, side_gain_db_->get() / 20.0f) * width;

    float* left = buffer.getWritePointer(0);
    float* right = buffer.getWritePointer(1);
    const int n = buffer.getNumSamples();
    for (int i = 0; i < n; ++i) {
        const float m = 0.5f * (left[i] + right[i]) * mid_g;
        const float s = 0.5f * (left[i] - right[i]) * side_g;
        left[i] = m + s;
        right[i] = m - s;
    }
}

void NativeMsUtility::getStateInformation(juce::MemoryBlock& destData) {
    save_params_json(*this, destData);
}

void NativeMsUtility::setStateInformation(const void* data, int sizeInBytes) {
    load_params_json(*this, data, sizeInBytes);
}

// ======================== NativeTruePeakLimiter ========================

NativeTruePeakLimiter::NativeTruePeakLimiter()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)) {
    addParameter(ceiling_dbtp_ = new juce::AudioParameterFloat(
        juce::ParameterID{"ceiling_dbtp", 1}, "Ceiling",
        juce::NormalisableRange<float>(-6.0f, -0.1f, 0.1f), -1.0f, "dBTP"));
    addParameter(input_gain_db_ = new juce::AudioParameterFloat(
        juce::ParameterID{"input_gain_db", 1}, "Input Gain",
        juce::NormalisableRange<float>(-12.0f, 18.0f, 0.1f), 0.0f, "dB"));
    addParameter(release_ms_ = new juce::AudioParameterFloat(
        juce::ParameterID{"release_ms", 1}, "Release",
        juce::NormalisableRange<float>(10.0f, 500.0f, 1.0f, 0.5f), 80.0f, "ms"));
}

bool NativeTruePeakLimiter::isBusesLayoutSupported(const BusesLayout& layouts) const {
    return supports_mono_or_stereo(layouts);
}

void NativeTruePeakLimiter::prepareToPlay(double sampleRate, int) {
    sample_rate_ = std::max(8000.0, sampleRate);
    gain_reduction_ = 1.0;
    lookahead_samples_ = std::max(1, static_cast<int>(std::llround(0.0025 * sample_rate_)));  // 2.5 ms lookahead
    delay_write_ = 0;
    delay_buf_[0].assign(static_cast<size_t>(lookahead_samples_), 0.0f);
    delay_buf_[1].assign(static_cast<size_t>(lookahead_samples_), 0.0f);
    setLatencySamples(lookahead_samples_);
}

void NativeTruePeakLimiter::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    const int num_ch = std::min(2, buffer.getNumChannels());
    const int num_samples = buffer.getNumSamples();
    if (num_ch <= 0 || num_samples <= 0) return;

    if (lookahead_samples_ <= 0) {
        prepareToPlay(sample_rate_, num_samples);
    }

    const double ceiling_lin = std::pow(10.0, static_cast<double>(ceiling_dbtp_->get()) / 20.0);
    const double in_gain = std::pow(10.0, static_cast<double>(input_gain_db_->get()) / 20.0);
    const double rel_coeff = std::exp(-1.0 / (0.001 * static_cast<double>(release_ms_->get()) * sample_rate_));
    const double atk_coeff = std::exp(-1.0 / (0.0005 * sample_rate_));

    for (int i = 0; i < num_samples; ++i) {
        double peak = 0.0;
        float delayed[2]{0.0f, 0.0f};
        for (int ch = 0; ch < num_ch; ++ch) {
            const float in_s = static_cast<float>(static_cast<double>(buffer.getSample(ch, i)) * in_gain);
            peak = std::max(peak, static_cast<double>(std::abs(in_s)));
            delayed[ch] = delay_buf_[ch][static_cast<size_t>(delay_write_)];
            delay_buf_[ch][static_cast<size_t>(delay_write_)] = in_s;
        }
        delay_write_ = (delay_write_ + 1) % lookahead_samples_;

        const double target_gr = (peak > ceiling_lin && peak > 1e-12) ? (ceiling_lin / peak) : 1.0;
        if (target_gr < gain_reduction_) {
            gain_reduction_ = atk_coeff * gain_reduction_ + (1.0 - atk_coeff) * target_gr;
        } else {
            gain_reduction_ = rel_coeff * gain_reduction_ + (1.0 - rel_coeff) * target_gr;
        }

        for (int ch = 0; ch < num_ch; ++ch) {
            const double limited = static_cast<double>(delayed[ch]) * gain_reduction_;
            buffer.setSample(ch, i, static_cast<float>(std::clamp(limited, -ceiling_lin, ceiling_lin)));
        }
    }
}

void NativeTruePeakLimiter::getStateInformation(juce::MemoryBlock& destData) {
    save_params_json(*this, destData);
}

void NativeTruePeakLimiter::setStateInformation(const void* data, int sizeInBytes) {
    load_params_json(*this, data, sizeInBytes);
}

}  // namespace mastercraft::native
