#include "mastercraft/audio/audio_importer.hpp"
#include "mastercraft/common/logger.hpp"

namespace mastercraft::audio {

AudioImporter::AudioImporter() {
    format_manager_.registerBasicFormats();
}

std::string AudioImporter::supported_extensions_wildcard() {
    return "*.wav;*.aiff;*.aif;*.flac;*.mp3";
}

std::unique_ptr<juce::AudioFormatReader> AudioImporter::create_reader(const std::filesystem::path& path) {
    const juce::File file(path.string());
    if (!file.existsAsFile()) {
        return nullptr;
    }
    return std::unique_ptr<juce::AudioFormatReader>(format_manager_.createReaderFor(file));
}

mastercraft::common::Result<AudioMetadata> AudioImporter::inspect(const std::filesystem::path& path) {
    std::error_code ec;
    if (!std::filesystem::exists(path, ec) || !std::filesystem::is_regular_file(path, ec)) {
        return mastercraft::common::Result<AudioMetadata>::err(
            "AUDIO_FILE_NOT_FOUND", "Audio file does not exist: " + path.string());
    }

    const auto file_size = std::filesystem::file_size(path, ec);
    if (ec || file_size == 0) {
        return mastercraft::common::Result<AudioMetadata>::err(
            "AUDIO_FILE_EMPTY", "Audio file is empty or unreadable: " + path.string());
    }

    auto reader = create_reader(path);
    if (!reader) {
        return mastercraft::common::Result<AudioMetadata>::err(
            "AUDIO_FORMAT_UNSUPPORTED",
            "Unsupported or corrupted audio file: " + path.string());
    }

    if (reader->sampleRate <= 0.0 || reader->numChannels == 0 || reader->lengthInSamples <= 0) {
        return mastercraft::common::Result<AudioMetadata>::err(
            "AUDIO_INVALID_STREAM",
            "Audio stream has invalid sample rate, channel count, or zero length.");
    }

    if (reader->numChannels > 2) {
        return mastercraft::common::Result<AudioMetadata>::err(
            "AUDIO_UNSUPPORTED_CHANNELS",
            "Initial release supports mono and stereo only; found " +
                std::to_string(reader->numChannels) + " channels.");
    }

    AudioMetadata meta;
    meta.file_path = path;
    meta.format_name = reader->getFormatName().toStdString();
    meta.sample_rate_hz = reader->sampleRate;
    meta.bit_depth = static_cast<int>(reader->bitsPerSample);
    meta.num_channels = static_cast<int>(reader->numChannels);
    meta.length_in_samples = static_cast<int64_t>(reader->lengthInSamples);
    meta.duration_seconds = static_cast<double>(reader->lengthInSamples) / reader->sampleRate;
    meta.uses_floating_point = reader->usesFloatingPointData;
    meta.file_size_bytes = file_size;

    if (!is_standard_mastering_sample_rate(meta.sample_rate_hz)) {
        mastercraft::common::Logger::instance().warn(
            "AudioImporter",
            "Non-standard mastering sample rate detected: " + std::to_string(meta.sample_rate_hz) + " Hz");
    }

    mastercraft::common::Logger::instance().info(
        "AudioImporter",
        "Imported '" + path.filename().string() + "' (" + meta.format_name + ", " +
            std::to_string(static_cast<int>(meta.sample_rate_hz)) + " Hz, " +
            std::to_string(meta.bit_depth) + "-bit, " +
            std::to_string(meta.num_channels) + " ch)");

    return mastercraft::common::Result<AudioMetadata>::ok(std::move(meta));
}

}  // namespace mastercraft::audio
