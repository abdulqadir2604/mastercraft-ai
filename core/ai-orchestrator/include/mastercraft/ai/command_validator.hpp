#pragma once

#include "mastercraft/ai/ai_types.hpp"
#include "mastercraft/common/result.hpp"
#include "mastercraft/plugins/vst3_plugin_host.hpp"

namespace mastercraft::ai {

class ICommandValidator {
public:
    virtual ~ICommandValidator() = default;
    [[nodiscard]] virtual mastercraft::common::Result<MasteringPlan> validate_plan(
        const MasteringPlan& plan,
        const mastercraft::plugins::IPluginHost& host) const = 0;
};

class CommandValidator final : public ICommandValidator {
public:
    [[nodiscard]] mastercraft::common::Result<MasteringPlan> validate_plan(
        const MasteringPlan& plan,
        const mastercraft::plugins::IPluginHost& host) const override;
};

}  // namespace mastercraft::ai
