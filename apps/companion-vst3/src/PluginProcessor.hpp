#pragma once

#include "mastercraft/ipc/ipc_transport.hpp"

#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>

class MastercraftCompanionProcessor final : public juce::AudioProcessor {
public:
    MastercraftCompanionProcessor();
    ~MastercraftCompanionProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    [[nodiscard]] float peak_dbfs() const noexcept { return peak_dbfs_.load(); }
    [[nodiscard]] float rms_dbfs() const noexcept { return rms_dbfs_.load(); }
    [[nodiscard]] float correlation() const noexcept { return correlation_.load(); }
    [[nodiscard]] bool send_summary_to_studio();

private:
    std::atomic<float> peak_dbfs_{-120.0f};
    std::atomic<float> rms_dbfs_{-120.0f};
    std::atomic<float> correlation_{1.0f};
    double sample_rate_{48000.0};
    mastercraft::ipc::LocalIpcTransport ipc_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MastercraftCompanionProcessor)
};
