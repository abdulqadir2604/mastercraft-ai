#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <memory>
#include <string>
#include <vector>

namespace mastercraft::native {

class NativeParametricEq final : public juce::AudioProcessor {
public:
    NativeParametricEq();
    ~NativeParametricEq() override = default;

    const juce::String getName() const override { return "MASTERCRAFT Native Parametric EQ"; }
    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

private:
    void update_filters();

    juce::AudioParameterFloat* low_freq_{nullptr};
    juce::AudioParameterFloat* low_gain_{nullptr};
    juce::AudioParameterFloat* mid_freq_{nullptr};
    juce::AudioParameterFloat* mid_gain_{nullptr};
    juce::AudioParameterFloat* mid_q_{nullptr};
    juce::AudioParameterFloat* high_freq_{nullptr};
    juce::AudioParameterFloat* high_gain_{nullptr};

    struct BiquadState {
        double b0{1.0}, b1{0.0}, b2{0.0}, a1{0.0}, a2{0.0};
        double z1[2]{0.0, 0.0}, z2[2]{0.0, 0.0};
        void reset() noexcept { z1[0] = z1[1] = z2[0] = z2[1] = 0.0; }
        double process(int ch, double x) noexcept {
            const double y = b0 * x + z1[ch];
            z1[ch] = b1 * x - a1 * y + z2[ch];
            z2[ch] = b2 * x - a2 * y;
            return y;
        }
    };

    double sample_rate_{48000.0};
    BiquadState low_shelf_;
    BiquadState mid_bell_;
    BiquadState high_shelf_;
};

class NativeCompressor final : public juce::AudioProcessor {
public:
    NativeCompressor();
    ~NativeCompressor() override = default;

    const juce::String getName() const override { return "MASTERCRAFT Native Compressor"; }
    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

private:
    juce::AudioParameterFloat* threshold_db_{nullptr};
    juce::AudioParameterFloat* ratio_{nullptr};
    juce::AudioParameterFloat* attack_ms_{nullptr};
    juce::AudioParameterFloat* release_ms_{nullptr};
    juce::AudioParameterFloat* makeup_db_{nullptr};

    double sample_rate_{48000.0};
    double env_db_{-120.0};
};

class NativeMsUtility final : public juce::AudioProcessor {
public:
    NativeMsUtility();
    ~NativeMsUtility() override = default;

    const juce::String getName() const override { return "MASTERCRAFT Native M/S Utility"; }
    void prepareToPlay(double, int) override {}
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

private:
    juce::AudioParameterFloat* width_pct_{nullptr};
    juce::AudioParameterFloat* mid_gain_db_{nullptr};
    juce::AudioParameterFloat* side_gain_db_{nullptr};
};

class NativeTruePeakLimiter final : public juce::AudioProcessor {
public:
    NativeTruePeakLimiter();
    ~NativeTruePeakLimiter() override = default;

    const juce::String getName() const override { return "MASTERCRAFT Native True-Peak Limiter"; }
    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

private:
    juce::AudioParameterFloat* ceiling_dbtp_{nullptr};
    juce::AudioParameterFloat* input_gain_db_{nullptr};
    juce::AudioParameterFloat* release_ms_{nullptr};

    double sample_rate_{48000.0};
    double gain_reduction_{1.0};
};

}  // namespace mastercraft::native
