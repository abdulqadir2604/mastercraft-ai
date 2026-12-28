#pragma once

#include "mastercraft/audio/audio_metadata.hpp"
#include "mastercraft/common/result.hpp"

#include <juce_audio_formats/juce_audio_formats.h>
#include <filesystem>
#include <memory>
#include <string>

namespace mastercraft::audio {

class IAudioImporter {
public:
    virtual ~IAudioImporter() = default;
    [[nodiscard]] virtual mastercraft::common::Result<AudioMetadata> inspect(
        const std::filesystem::path& path) = 0;
};

class AudioImporter final : public IAudioImporter {
public:
    AudioImporter();
    ~AudioImporter() override = default;

    [[nodiscard]] mastercraft::common::Result<AudioMetadata> inspect(
        const std::filesystem::path& path) override;

    [[nodiscard]] std::unique_ptr<juce::AudioFormatReader> create_reader(
        const std::filesystem::path& path);

    [[nodiscard]] static std::string supported_extensions_wildcard();

private:
    juce::AudioFormatManager format_manager_;
};

}  // namespace mastercraft::audio
