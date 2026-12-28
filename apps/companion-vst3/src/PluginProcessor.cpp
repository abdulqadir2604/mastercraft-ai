#include "PluginProcessor.hpp"
#include "PluginEditor.hpp"

#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>

MastercraftCompanionProcessor::MastercraftCompanionProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)) {}

void MastercraftCompanionProcessor::prepareToPlay(double sampleRate, int) {
    sample_rate_ = sampleRate;
}

bool MastercraftCompanionProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto& out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) {
        return false;
    }
    return layouts.getMainInputChannelSet() == out;
}

void MastercraftCompanionProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    // Transparent pass-through: real-time safe atomic metering only (no allocations, no IPC, no locks)
    const int num_ch = buffer.getNumChannels();
    const int num_samples = buffer.getNumSamples();
    if (num_ch <= 0 || num_samples <= 0) return;

    float max_peak = 0.0f;
    double sum_sq = 0.0;
    double ll = 0.0, rr = 0.0, lr = 0.0;

    for (int i = 0; i < num_samples; ++i) {
        const float l = buffer.getSample(0, i);
        const float r = (num_ch > 1) ? buffer.getSample(1, i) : l;
        max_peak = std::max({max_peak, std::abs(l), std::abs(r)});
        sum_sq += static_cast<double>(l) * l + static_cast<double>(r) * r;
        ll += static_cast<double>(l) * l;
        rr += static_cast<double>(r) * r;
        lr += static_cast<double>(l) * r;
    }

    const double rms = std::sqrt(sum_sq / (static_cast<double>(num_samples) * 2.0));
    const float peak_db = (max_peak <= 1e-6f) ? -120.0f : std::max(-120.0f, 20.0f * std::log10(max_peak));
    const float rms_db = (rms <= 1e-6) ? -120.0f : static_cast<float>(std::max(-120.0, 20.0 * std::log10(rms)));
    const double denom = std::sqrt(ll * rr);
    const float corr = (denom > 1e-12) ? static_cast<float>(std::clamp(lr / denom, -1.0, 1.0)) : 1.0f;

    peak_dbfs_.store(peak_db, std::memory_order_relaxed);
    rms_dbfs_.store(rms_db, std::memory_order_relaxed);
    correlation_.store(corr, std::memory_order_relaxed);
}

bool MastercraftCompanionProcessor::send_summary_to_studio() {
    nlohmann::json msg = {
        {"source", "companion_vst3"},
        {"sample_rate_hz", sample_rate_},
        {"peak_dbfs", peak_dbfs_.load()},
        {"rms_dbfs", rms_dbfs_.load()},
        {"correlation", correlation_.load()}
    };
    return ipc_.send_message(msg.dump()).is_ok();
}

juce::AudioProcessorEditor* MastercraftCompanionProcessor::createEditor() {
    return new MastercraftCompanionEditor(*this);
}

void MastercraftCompanionProcessor::getStateInformation(juce::MemoryBlock&) {}
void MastercraftCompanionProcessor::setStateInformation(const void*, int) {}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new MastercraftCompanionProcessor();
}
