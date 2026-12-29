#pragma once

#include "mastercraft/common/result.hpp"
#include "mastercraft/mastering/mastering_chain.hpp"
#include "mastercraft/plugins/vst3_plugin_host.hpp"

#include <string>
#include <vector>

namespace mastercraft::mastering {

struct ChainPresetInfo {
    std::string id;
    std::string name;
    std::string description;
};

[[nodiscard]] std::vector<ChainPresetInfo> list_builtin_chain_presets();

[[nodiscard]] mastercraft::common::Result<bool> apply_builtin_chain_preset(
    const std::string& preset_id,
    mastercraft::plugins::IPluginHost& host,
    MasteringChain& chain);

}  // namespace mastercraft::mastering
