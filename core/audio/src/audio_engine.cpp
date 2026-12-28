#include "mastercraft/audio/audio_engine.hpp"
#include "mastercraft/common/logger.hpp"

#include <algorithm>
#include <cmath>

namespace mastercraft::audio {

AudioEngine::AudioEngine() {
    read_ahead_thread_.startThread(juce::Thread::Priority::high);
}

AudioEngine::~AudioEngine() {
    shutdown_device();
    transport_source_.setSource(nullptr);
    reader_source_.reset();
    read_ahead_thread_.stopThread(2000);
}

mastercraft::common::Result<bool> AudioEngine::initialize_device(int num_output_channels) {
    if (device_initialized_.load()) {
        return mastercraft::common::Result<bool>::ok(true);
    }

    const juce::String error = device_manager_.initialiseWithDefaultDevices(0, num_output_channels);
    if (error.isNotEmpty()) {
        mastercraft::common::Logger::instance().warn(
            "AudioEngine", "Audio device initialization warning: " + error.toStdString());
        return mastercraft::common::Result<bool>::err("AUDIO_DEVICE_INIT_FAILED", error.toStdString());
    }

    source_player_.setSource(this);
    device_manager_.addAudioCallback(&source_player_);
    device_initialized_.store(true);
    mastercraft::common::Logger::instance().info("AudioEngine", "Audio output device initialized.");
    return mastercraft::common::Result<bool>::ok(true);
}

void AudioEngine::shutdown_device() {
    if (device_initialized_.exchange(false)) {
        device_manager_.removeAudioCallback(&source_player_);
        source_player_.setSource(nullptr);
        device_manager_.closeAudioDevice();
    }
}

void AudioEngine::set_insert_processor(IAudioInsertProcessor* processor) noexcept {
    insert_processor_.store(processor, std::memory_order_release);
}

void AudioEngine::prepareToPlay(int samplesPerBlockExpected, double sampleRate) {
    transport_source_.prepareToPlay(samplesPerBlockExpected, sampleRate);
    if (auto* proc = insert_processor_.load(std::memory_order_acquire)) {
        proc->prepare_insert(sampleRate, samplesPerBlockExpected);
    }
}

void AudioEngine::releaseResources() {
    transport_source_.releaseResources();
}

void AudioEngine::getNextAudioBlock(const juce::AudioSourceChannelInfo& bufferToFill) {
    transport_source_.getNextAudioBlock(bufferToFill);

    if (bufferToFill.buffer == nullptr || bufferToFill.numSamples <= 0) {
        return;
    }

    juce::AudioBuffer<float> active_view(
        bufferToFill.buffer->getArrayOfWritePointers(),
        bufferToFill.buffer->getNumChannels(),
        bufferToFill.startSample,
        bufferToFill.numSamples);

    if (auto* proc = insert_processor_.load(std::memory_order_acquire)) {
        proc->process_insert_block(active_view);
    }

    // Lock-free real-time output metering
    float max_peak = 0.0f;
    double sum_sq = 0.0;
    const int num_ch = active_view.getNumChannels();
    const int num_samples = active_view.getNumSamples();
    for (int ch = 0; ch < num_ch; ++ch) {
        const float* data = active_view.getReadPointer(ch);
        for (int i = 0; i < num_samples; ++i) {
            const float s = data[i];
            max_peak = std::max(max_peak, std::abs(s));
            sum_sq += static_cast<double>(s) * s;
        }
    }
    const double rms = (num_ch > 0 && num_samples > 0)
                           ? std::sqrt(sum_sq / (static_cast<double>(num_samples) * num_ch))
                           : 0.0;
    const float peak_db = (max_peak <= 1e-6f) ? -120.0f : std::max(-120.0f, 20.0f * std::log10(max_peak));
    const float rms_db = (rms <= 1e-6) ? -120.0f : static_cast<float>(std::max(-120.0, 20.0 * std::log10(rms)));
    output_peak_dbfs_.store(peak_db, std::memory_order_relaxed);
    output_rms_dbfs_.store(rms_db, std::memory_order_relaxed);
}

void AudioEngine::prepare_offline(double sample_rate_hz, int max_block_size) {
    prepareToPlay(max_block_size, sample_rate_hz);
}

void AudioEngine::render_next_block(juce::AudioBuffer<float>& buffer) {
    juce::AudioSourceChannelInfo info(&buffer, 0, buffer.getNumSamples());
    getNextAudioBlock(info);
}

mastercraft::common::Result<AudioMetadata> AudioEngine::load_file(
    AudioImporter& importer,
    const std::filesystem::path& path) {
    auto meta_res = importer.inspect(path);
    if (meta_res.is_err()) {
        return meta_res;
    }

    auto reader = importer.create_reader(path);
    if (!reader) {
        return mastercraft::common::Result<AudioMetadata>::err(
            "AUDIO_READER_FAILED", "Could not create audio reader for: " + path.string());
    }

    transport_source_.stop();
    transport_source_.setSource(nullptr);
    reader_source_.reset();

    const double file_sample_rate = reader->sampleRate;
    auto new_source = std::make_unique<juce::AudioFormatReaderSource>(reader.release(), true);
    new_source->setLooping(looping_.load());

    transport_source_.setSource(new_source.get(), 32768, &read_ahead_thread_, file_sample_rate);
    transport_source_.setGain(juce::Decibels::decibelsToGain(gain_db_.load(), -60.0f));
    reader_source_ = std::move(new_source);
    duration_seconds_.store(meta_res.value().duration_seconds);

    return meta_res;
}

void AudioEngine::play() {
    if (reader_source_) {
        transport_source_.start();
    }
}

void AudioEngine::pause() {
    transport_source_.stop();
}

void AudioEngine::stop() {
    transport_source_.stop();
    transport_source_.setPosition(0.0);
}

void AudioEngine::seek_seconds(double seconds) {
    const double dur = duration_seconds_.load();
    const double clamped = std::clamp(seconds, 0.0, dur > 0.0 ? dur : 0.0);
    transport_source_.setPosition(clamped);
}

void AudioEngine::set_looping(bool should_loop) {
    looping_.store(should_loop);
    if (reader_source_) {
        reader_source_->setLooping(should_loop);
    }
}

void AudioEngine::set_gain_db(float gain_db) {
    const float clamped = std::clamp(gain_db, -60.0f, 12.0f);
    gain_db_.store(clamped);
    transport_source_.setGain(juce::Decibels::decibelsToGain(clamped, -60.0f));
}

bool AudioEngine::is_playing() const noexcept {
    return transport_source_.isPlaying();
}

bool AudioEngine::is_looping() const noexcept {
    return looping_.load();
}

float AudioEngine::gain_db() const noexcept {
    return gain_db_.load();
}

double AudioEngine::position_seconds() const noexcept {
    return transport_source_.getCurrentPosition();
}

double AudioEngine::duration_seconds() const noexcept {
    return duration_seconds_.load();
}

bool AudioEngine::has_loaded_audio() const noexcept {
    return reader_source_ != nullptr;
}

}  // namespace mastercraft::audio
