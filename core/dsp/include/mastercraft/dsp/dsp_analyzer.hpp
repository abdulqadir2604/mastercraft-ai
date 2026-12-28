#pragma once

#include "mastercraft/audio/audio_importer.hpp"
#include "mastercraft/common/result.hpp"
#include "mastercraft/dsp/dsp_types.hpp"

#include <juce_audio_basics/juce_audio_basics.h>
#include <filesystem>
#include <string>

namespace mastercraft::dsp {

class IDspAnalyzer {
public:
    virtual ~IDspAnalyzer() = default;

    [[nodiscard]] virtual mastercraft::common::Result<AnalysisReport> analyze_buffer(
        const juce::AudioBuffer<float>& buffer,
        const mastercraft::audio::AudioMetadata& metadata,
        std::string processing_context = "original_mix") = 0;

    [[nodiscard]] virtual mastercraft::common::Result<AnalysisReport> analyze_file(
        mastercraft::audio::AudioImporter& importer,
        const std::filesystem::path& path,
        std::string processing_context = "original_mix") = 0;
};

class DspAnalyzer final : public IDspAnalyzer {
public:
    [[nodiscard]] mastercraft::common::Result<AnalysisReport> analyze_buffer(
        const juce::AudioBuffer<float>& buffer,
        const mastercraft::audio::AudioMetadata& metadata,
        std::string processing_context = "original_mix") override;

    [[nodiscard]] mastercraft::common::Result<AnalysisReport> analyze_file(
        mastercraft::audio::AudioImporter& importer,
        const std::filesystem::path& path,
        std::string processing_context = "original_mix") override;
};

}  // namespace mastercraft::dsp
