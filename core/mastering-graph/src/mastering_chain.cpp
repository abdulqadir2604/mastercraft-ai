#include "mastercraft/mastering/mastering_chain.hpp"
#include "mastercraft/common/uuid.hpp"

#include <algorithm>

namespace mastercraft::mastering {

void MasteringChain::prepare(double sample_rate_hz, int max_block_size) {
    std::lock_guard<std::mutex> lock(mutex_);
    sample_rate_ = sample_rate_hz;
    max_block_size_ = max_block_size;
    for (auto& node : nodes_) {
        if (node.processor) {
            node.processor->setRateAndBufferSizeDetails(sample_rate_hz, max_block_size);
            node.processor->prepareToPlay(sample_rate_hz, max_block_size);
        }
    }
}

void MasteringChain::process_block(juce::AudioBuffer<float>& buffer) {
    std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
    if (!lock.owns_lock() || global_bypass_) {
        return;
    }

    for (auto& node : nodes_) {
        if (!node.bypassed && node.processor) {
            empty_midi_.clear();
            node.processor->processBlock(buffer, empty_midi_);
        }
    }
}

mastercraft::common::Result<std::string> MasteringChain::add_node(
    mastercraft::plugins::IPluginHost& host,
    const std::string& plugin_id,
    bool user_approved,
    std::string ai_proposal_ref) {
    auto desc_opt = host.find_plugin(plugin_id);
    if (!desc_opt.has_value()) {
        return mastercraft::common::Result<std::string>::err(
            "PLUGIN_NOT_IN_CATALOG", "Unknown plugin ID: " + plugin_id);
    }

    auto inst_res = host.instantiate(plugin_id, sample_rate_, max_block_size_);
    if (inst_res.is_err()) {
        return mastercraft::common::Result<std::string>::err(
            inst_res.error().code, inst_res.error().message);
    }

    Node node;
    node.node_id = mastercraft::common::generate_uuid_v4();
    node.descriptor = *desc_opt;
    node.processor = std::move(inst_res.value());
    node.user_approved = user_approved;
    node.ai_proposal_ref = std::move(ai_proposal_ref);

    const std::string id = node.node_id;
    std::lock_guard<std::mutex> lock(mutex_);
    nodes_.push_back(std::move(node));
    return mastercraft::common::Result<std::string>::ok(id);
}

mastercraft::common::Result<bool> MasteringChain::remove_node(const std::string& node_id) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = std::find_if(nodes_.begin(), nodes_.end(),
                           [&](const Node& n) { return n.node_id == node_id; });
    if (it == nodes_.end()) {
        return mastercraft::common::Result<bool>::err("NODE_NOT_FOUND", "Node not found: " + node_id);
    }
    nodes_.erase(it);
    return mastercraft::common::Result<bool>::ok(true);
}

mastercraft::common::Result<bool> MasteringChain::move_node(const std::string& node_id, size_t new_index) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = std::find_if(nodes_.begin(), nodes_.end(),
                           [&](const Node& n) { return n.node_id == node_id; });
    if (it == nodes_.end()) {
        return mastercraft::common::Result<bool>::err("NODE_NOT_FOUND", "Node not found: " + node_id);
    }

    const size_t old_index = static_cast<size_t>(std::distance(nodes_.begin(), it));
    const size_t clamped_new = std::min(new_index, nodes_.size() - 1);
    if (old_index != clamped_new) {
        Node moved = std::move(*it);
        nodes_.erase(it);
        nodes_.insert(nodes_.begin() + static_cast<ptrdiff_t>(clamped_new), std::move(moved));
    }
    return mastercraft::common::Result<bool>::ok(true);
}

mastercraft::common::Result<bool> MasteringChain::set_node_bypass(const std::string& node_id, bool bypassed) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& n : nodes_) {
        if (n.node_id == node_id) {
            n.bypassed = bypassed;
            return mastercraft::common::Result<bool>::ok(true);
        }
    }
    return mastercraft::common::Result<bool>::err("NODE_NOT_FOUND", "Node not found: " + node_id);
}

mastercraft::common::Result<bool> MasteringChain::set_parameter_normalized(
    const std::string& node_id,
    const std::string& parameter_id,
    float normalized_value) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& n : nodes_) {
        if (n.node_id == node_id && n.processor) {
            return mastercraft::plugins::Vst3PluginHost::set_parameter_normalized(
                *n.processor, parameter_id, normalized_value);
        }
    }
    return mastercraft::common::Result<bool>::err("NODE_NOT_FOUND", "Node not found: " + node_id);
}

void MasteringChain::set_global_bypass(bool bypassed) noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    global_bypass_ = bypassed;
}

bool MasteringChain::is_global_bypassed() const noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    return global_bypass_;
}

int MasteringChain::total_latency_samples() const {
    std::lock_guard<std::mutex> lock(mutex_);
    int total = 0;
    for (const auto& n : nodes_) {
        if (!n.bypassed && n.processor) {
            total += n.processor->getLatencySamples();
        }
    }
    return total;
}

ChainSnapshot MasteringChain::capture_snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    ChainSnapshot snap;
    snap.global_bypass = global_bypass_;
    snap.nodes.reserve(nodes_.size());
    for (const auto& n : nodes_) {
        ChainNodeSnapshot ns;
        ns.node_id = n.node_id;
        ns.plugin_id = n.descriptor.plugin_id;
        ns.plugin_name = n.descriptor.name;
        ns.category = n.descriptor.category;
        ns.bypassed = n.bypassed;
        ns.user_approved = n.user_approved;
        ns.ai_proposal_ref = n.ai_proposal_ref;
        if (n.processor) {
            ns.state_blob = mastercraft::plugins::Vst3PluginHost::save_state(*n.processor);
        }
        snap.nodes.push_back(std::move(ns));
    }
    return snap;
}

mastercraft::common::Result<bool> MasteringChain::restore_snapshot(
    mastercraft::plugins::IPluginHost& host,
    const ChainSnapshot& snap) {
    std::vector<Node> restored;
    restored.reserve(snap.nodes.size());

    for (const auto& ns : snap.nodes) {
        auto desc_opt = host.find_plugin(ns.plugin_id);
        if (!desc_opt.has_value()) {
            return mastercraft::common::Result<bool>::err(
                "MISSING_PLUGIN",
                "Cannot restore chain: missing plugin '" + ns.plugin_name + "' (" + ns.plugin_id + ")");
        }
        auto inst_res = host.instantiate(ns.plugin_id, sample_rate_, max_block_size_);
        if (inst_res.is_err()) {
            return mastercraft::common::Result<bool>::err(
                inst_res.error().code, inst_res.error().message);
        }
        mastercraft::plugins::Vst3PluginHost::restore_state(*inst_res.value(), ns.state_blob);

        Node n;
        n.node_id = ns.node_id;
        n.descriptor = *desc_opt;
        n.processor = std::move(inst_res.value());
        n.bypassed = ns.bypassed;
        n.user_approved = ns.user_approved;
        n.ai_proposal_ref = ns.ai_proposal_ref;
        restored.push_back(std::move(n));
    }

    std::lock_guard<std::mutex> lock(mutex_);
    global_bypass_ = snap.global_bypass;
    nodes_ = std::move(restored);
    return mastercraft::common::Result<bool>::ok(true);
}

void MasteringChain::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    nodes_.clear();
}

size_t MasteringChain::size() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return nodes_.size();
}

nlohmann::json MasteringChain::to_json() const {
    std::lock_guard<std::mutex> lock(mutex_);
    nlohmann::json j;
    j["global_bypass"] = global_bypass_;
    j["nodes"] = nlohmann::json::array();
    for (size_t i = 0; i < nodes_.size(); ++i) {
        const auto& n = nodes_[i];
        j["nodes"].push_back({
            {"order", i},
            {"node_id", n.node_id},
            {"plugin_id", n.descriptor.plugin_id},
            {"plugin_name", n.descriptor.name},
            {"category", mastercraft::plugins::category_to_string(n.descriptor.category)},
            {"bypassed", n.bypassed},
            {"user_approved", n.user_approved},
            {"latency_samples", n.processor ? n.processor->getLatencySamples() : 0}
        });
    }
    return j;
}

}  // namespace mastercraft::mastering
