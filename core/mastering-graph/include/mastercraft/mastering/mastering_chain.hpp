#pragma once

#include "mastercraft/audio/audio_engine.hpp"
#include "mastercraft/common/result.hpp"
#include "mastercraft/plugins/vst3_plugin_host.hpp"

#include <juce_audio_processors/juce_audio_processors.h>
#include <nlohmann/json.hpp>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace mastercraft::mastering {

struct ChainNodeSnapshot {
    std::string node_id;
    std::string plugin_id;
    std::string plugin_name;
    mastercraft::plugins::PluginCategory category{mastercraft::plugins::PluginCategory::Unknown};
    bool bypassed{false};
    bool user_approved{false};
    std::string ai_proposal_ref;
    std::vector<uint8_t> state_blob;
};

struct ChainSnapshot {
    bool global_bypass{false};
    std::vector<ChainNodeSnapshot> nodes;
};

class MasteringChain final : public mastercraft::audio::IAudioInsertProcessor {
public:
    struct Node {
        std::string node_id;
        mastercraft::plugins::PluginDescriptor descriptor;
        std::unique_ptr<juce::AudioProcessor> processor;
        bool bypassed{false};
        bool user_approved{false};
        std::string ai_proposal_ref;
    };

    void prepare_insert(double sample_rate_hz, int max_block_size) override {
        prepare(sample_rate_hz, max_block_size);
    }
    void process_insert_block(juce::AudioBuffer<float>& buffer) override {
        process_block(buffer);
    }

    void prepare(double sample_rate_hz, int max_block_size);
    void process_block(juce::AudioBuffer<float>& buffer);

    mastercraft::common::Result<std::string> add_node(
        mastercraft::plugins::IPluginHost& host,
        const std::string& plugin_id,
        bool user_approved = true,
        std::string ai_proposal_ref = {});

    mastercraft::common::Result<bool> remove_node(const std::string& node_id);
    mastercraft::common::Result<bool> move_node(const std::string& node_id, size_t new_index);
    mastercraft::common::Result<bool> set_node_bypass(const std::string& node_id, bool bypassed);
    mastercraft::common::Result<bool> set_parameter_normalized(
        const std::string& node_id,
        const std::string& parameter_id,
        float normalized_value);

    void set_global_bypass(bool bypassed) noexcept;
    [[nodiscard]] bool is_global_bypassed() const noexcept;
    [[nodiscard]] int total_latency_samples() const;

    [[nodiscard]] ChainSnapshot capture_snapshot() const;
    mastercraft::common::Result<bool> restore_snapshot(
        mastercraft::plugins::IPluginHost& host,
        const ChainSnapshot& snap);

    void clear();
    [[nodiscard]] size_t size() const;
    [[nodiscard]] nlohmann::json to_json() const;

private:
    mutable std::mutex mutex_;
    double sample_rate_{48000.0};
    int max_block_size_{512};
    bool global_bypass_{false};
    std::vector<Node> nodes_;
    juce::MidiBuffer empty_midi_;
};

}  // namespace mastercraft::mastering
