#pragma once

#include "mastercraft/audio/audio_importer.hpp"
#include "mastercraft/audio/audio_metadata.hpp"
#include "mastercraft/common/result.hpp"

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>
#include <filesystem>
#include <memory>

namespace mastercraft::audio {

class IAudioInsertProcessor {
public:
    virtual ~IAudioInsertProcessor() = default;
    virtual void prepare_insert(double sample_rate_hz, int max_block_size) = 0;
    virtual void process_insert_block(juce::AudioBuffer<float>& buffer) = 0;
};

class IAudioEngine {
public:
    virtual ~IAudioEngine() = default;

    [[nodiscard]] virtual mastercraft::common::Result<AudioMetadata> load_file(
        AudioImporter& importer,
        const std::filesystem::path& path) = 0;

    virtual void play() = 0;
    virtual void pause() = 0;
    virtual void stop() = 0;
    virtual void seek_seconds(double seconds) = 0;
    virtual void set_looping(bool should_loop) = 0;
    virtual void set_gain_db(float gain_db) = 0;

    [[nodiscard]] virtual bool is_playing() const noexcept = 0;
    [[nodiscard]] virtual bool is_looping() const noexcept = 0;
    [[nodiscard]] virtual float gain_db() const noexcept = 0;
    [[nodiscard]] virtual double position_seconds() const noexcept = 0;
    [[nodiscard]] virtual double duration_seconds() const noexcept = 0;
};

class AudioEngine final : public IAudioEngine, private juce::AudioSource {
public:
    AudioEngine();
    ~AudioEngine() override;

    mastercraft::common::Result<bool> initialize_device(int num_output_channels = 2);
    void shutdown_device();

    void set_insert_processor(IAudioInsertProcessor* processor) noexcept;

    // Deterministic headless/test preparation and block rendering
    void prepare_offline(double sample_rate_hz, int max_block_size);
    void render_next_block(juce::AudioBuffer<float>& buffer);

    [[nodiscard]] mastercraft::common::Result<AudioMetadata> load_file(
        AudioImporter& importer,
        const std::filesystem::path& path) override;

    void play() override;
    void pause() override;
    void stop() override;
    void seek_seconds(double seconds) override;
    void set_looping(bool should_loop) override;
    void set_gain_db(float gain_db) override;

    [[nodiscard]] bool is_playing() const noexcept override;
    [[nodiscard]] bool is_looping() const noexcept override;
    [[nodiscard]] float gain_db() const noexcept override;
    [[nodiscard]] double position_seconds() const noexcept override;
    [[nodiscard]] double duration_seconds() const noexcept override;

    [[nodiscard]] bool has_loaded_audio() const noexcept;
    [[nodiscard]] float output_peak_dbfs() const noexcept { return output_peak_dbfs_.load(std::memory_order_relaxed); }
    [[nodiscard]] float output_rms_dbfs() const noexcept { return output_rms_dbfs_.load(std::memory_order_relaxed); }

private:
    void prepareToPlay(int samplesPerBlockExpected, double sampleRate) override;
    void releaseResources() override;
    void getNextAudioBlock(const juce::AudioSourceChannelInfo& bufferToFill) override;

    juce::TimeSliceThread read_ahead_thread_{"MastercraftAudioReadAhead"};
    juce::AudioDeviceManager device_manager_;
    juce::AudioSourcePlayer source_player_;
    juce::AudioTransportSource transport_source_;
    std::unique_ptr<juce::AudioFormatReaderSource> reader_source_;

    std::atomic<IAudioInsertProcessor*> insert_processor_{nullptr};
    std::atomic<bool> device_initialized_{false};
    std::atomic<bool> looping_{false};
    std::atomic<float> gain_db_{0.0f};
    std::atomic<double> duration_seconds_{0.0};
    std::atomic<float> output_peak_dbfs_{-120.0f};
    std::atomic<float> output_rms_dbfs_{-120.0f};
};

}  // namespace mastercraft::audio
