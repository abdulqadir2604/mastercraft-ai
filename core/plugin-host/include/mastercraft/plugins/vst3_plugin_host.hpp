#pragma once

#include "mastercraft/common/result.hpp"
#include "mastercraft/plugins/plugin_types.hpp"

#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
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
    ~Vst3PluginHost() override;

    void set_cache_directory(const std::filesystem::path& dir);
    [[nodiscard]] bool load_cache();
    bool save_cache() const;
    void clear_blacklist();

    // Fast metadata-only scan with dead-mans-pedal crash protection (no plugin instantiation)
    int scan_vst3_directory(const std::filesystem::path& directory, bool force_rescan = false);

    // Non-blocking background scan across multiple directories
    void scan_vst3_directories_async(
        std::vector<std::filesystem::path> directories,
        bool force_rescan,
        std::function<void(const std::string& current_plugin, int discovered_so_far)> on_progress,
        std::function<void(int total_discovered, int blacklisted_count)> on_complete);

    [[nodiscard]] bool is_scanning() const noexcept { return scanning_.load(); }
    void cancel_scan() noexcept { cancel_requested_.store(true); }
    [[nodiscard]] int blacklisted_count() const;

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
    void rebuild_vst3_catalog_locked();

    mutable std::mutex mutex_;
    std::filesystem::path cache_dir_;
    juce::AudioPluginFormatManager format_manager_;
    juce::KnownPluginList known_plugins_;
    std::vector<PluginDescriptor> catalog_;

    std::atomic<bool> scanning_{false};
    std::atomic<bool> cancel_requested_{false};
    std::thread scan_thread_;
};

}  // namespace mastercraft::plugins
