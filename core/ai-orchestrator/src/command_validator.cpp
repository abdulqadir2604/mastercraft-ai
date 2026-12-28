#include "mastercraft/ai/command_validator.hpp"

#include <algorithm>
#include <cmath>

namespace mastercraft::ai {

mastercraft::common::Result<MasteringPlan> CommandValidator::validate_plan(
    const MasteringPlan& plan,
    const mastercraft::plugins::IPluginHost& host) const {
    if (plan.schema_version != "1.0") {
        return mastercraft::common::Result<MasteringPlan>::err(
            "VALIDATOR_UNSUPPORTED_SCHEMA",
            "Unsupported AI plan schema_version: " + plan.schema_version);
    }

    for (const auto& stage : plan.stages) {
        auto plugin_opt = host.find_plugin(stage.plugin_id);
        if (!plugin_opt.has_value()) {
            return mastercraft::common::Result<MasteringPlan>::err(
                "VALIDATOR_UNKNOWN_PLUGIN",
                "AI proposed unknown plugin_id: " + stage.plugin_id);
        }

        const auto& params = plugin_opt->parameters;
        for (const auto& p : stage.parameters) {
            if (!std::isfinite(p.normalized_value) ||
                p.normalized_value < 0.0f ||
                p.normalized_value > 1.0f) {
                return mastercraft::common::Result<MasteringPlan>::err(
                    "VALIDATOR_PARAM_OUT_OF_RANGE",
                    "Parameter '" + p.parameter_id + "' value " +
                        std::to_string(p.normalized_value) + " is outside [0.0, 1.0] (never silently clamped).");
            }

            const bool exists = std::any_of(
                params.begin(), params.end(),
                [&](const auto& info) { return info.parameter_id == p.parameter_id; });
            if (!exists) {
                return mastercraft::common::Result<MasteringPlan>::err(
                    "VALIDATOR_UNKNOWN_PARAM",
                    "Parameter '" + p.parameter_id + "' does not exist on plugin '" + stage.plugin_id + "'.");
            }
        }
    }

    return mastercraft::common::Result<MasteringPlan>::ok(plan);
}

}  // namespace mastercraft::ai
