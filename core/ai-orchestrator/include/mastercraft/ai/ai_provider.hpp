#pragma once

#include "mastercraft/ai/ai_types.hpp"
#include "mastercraft/common/result.hpp"
#include "mastercraft/dsp/dsp_types.hpp"
#include "mastercraft/plugins/plugin_types.hpp"

#include <string>
#include <vector>

namespace mastercraft::ai {

class IAiProvider {
public:
    virtual ~IAiProvider() = default;

    [[nodiscard]] virtual std::string provider_name() const = 0;

    [[nodiscard]] virtual mastercraft::common::Result<MasteringPlan> propose_mastering_plan(
        const mastercraft::dsp::AnalysisReport& analysis,
        const MasteringTarget& target,
        const std::vector<mastercraft::plugins::PluginDescriptor>& available_plugins) = 0;
};

class GeminiAiProvider final : public IAiProvider {
public:
    explicit GeminiAiProvider(std::string api_key = {}, std::string model = "gemini-2.5-flash");

    [[nodiscard]] std::string provider_name() const override { return "gemini"; }

    [[nodiscard]] mastercraft::common::Result<MasteringPlan> propose_mastering_plan(
        const mastercraft::dsp::AnalysisReport& analysis,
        const MasteringTarget& target,
        const std::vector<mastercraft::plugins::PluginDescriptor>& available_plugins) override;

    [[nodiscard]] static mastercraft::common::Result<MasteringPlan> parse_plan_json(
        const std::string& json_text);

private:
    std::string api_key_;
    std::string model_;
};

// Deterministic local fallback advisor when offline or API key is absent
class LocalDiagnosticAdvisor final : public IAiProvider {
public:
    [[nodiscard]] std::string provider_name() const override { return "local_diagnostic_fallback"; }

    [[nodiscard]] mastercraft::common::Result<MasteringPlan> propose_mastering_plan(
        const mastercraft::dsp::AnalysisReport& analysis,
        const MasteringTarget& target,
        const std::vector<mastercraft::plugins::PluginDescriptor>& available_plugins) override;
};

}  // namespace mastercraft::ai
