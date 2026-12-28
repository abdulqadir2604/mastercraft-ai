#pragma once

#include "mastercraft/common/result.hpp"
#include "mastercraft/plugins/plugin_types.hpp"

#include <juce_audio_processors/juce_audio_processors.h>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace mastercraft::plugins {

class IPluginHost {
public:
    virtual ~IPluginHost() = default;

    [[nodiscard]] virtual const std::vector<PluginDescriptor>& catalog() const noexcept = 0;
    [[nodiscard]] virtual std::optional<PluginDescriptor> find_plugin(const std::string& plugin_id) const = 0;
    [[nodiscard]] virtual mastercraft::common::Result<std::unique_ptr<juce::AudioProcessor>> instantiate(
        const std::string& plugin_id,
        double sample_rate_hz,
        int max_block_size) = 0;
};

class Vst3PluginHost final : public IPluginHost {
public:
    Vst3PluginHost();
    ~Vst3PluginHost() override = default;

    int scan_vst3_directory(const std::filesystem::path& directory);

    [[nodiscard]] const std::vector<PluginDescriptor>& catalog() const noexcept override;
    [[nodiscard]] std::optional<PluginDescriptor> find_plugin(const std::string& plugin_id) const override;

    [[nodiscard]] mastercraft::common::Result<std::unique_ptr<juce::AudioProcessor>> instantiate(
        const std::string& plugin_id,
        double sample_rate_hz,
        int max_block_size) override;

    [[nodiscard]] static std::vector<PluginParameterInfo> discover_parameters(juce::AudioProcessor& proc);

    [[nodiscard]] static mastercraft::common::Result<bool> set_parameter_normalized(
        juce::AudioProcessor& proc,
        const std::string& parameter_id,
        float normalized_value);

    [[nodiscard]] static mastercraft::common::Result<float> get_parameter_normalized(
        const juce::AudioProcessor& proc,
        const std::string& parameter_id);

    [[nodiscard]] static std::vector<uint8_t> save_state(juce::AudioProcessor& proc);
    static void restore_state(juce::AudioProcessor& proc, const std::vector<uint8_t>& state_blob);

    [[nodiscard]] static PluginCategory classify_by_metadata(
        const std::string& name,
        const std::string& category_hint);

private:
    void register_native_catalog();

    juce::AudioPluginFormatManager format_manager_;
    juce::KnownPluginList known_plugins_;
    std::vector<PluginDescriptor> catalog_;
};

}  // namespace mastercraft::plugins
