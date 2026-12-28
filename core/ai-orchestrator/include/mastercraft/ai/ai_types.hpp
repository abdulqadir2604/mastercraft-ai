#pragma once

#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace mastercraft::ai {

struct MasteringTarget {
    std::string name{"Streaming (-14 LUFS)"};
    double target_integrated_lufs{-14.0};
    double max_true_peak_dbtp{-1.0};
    double min_crest_factor_db{6.0};
};

struct MasteringFinding {
    std::string category;
    std::string severity;  // "low", "medium", "high"
    std::string observation;
    double confidence{0.8};
};

struct ParameterProposal {
    std::string parameter_id;
    float normalized_value{0.0f};
    std::string reason;
};

struct ProposedStage {
    std::string plugin_id;
    std::string capability;
    std::string objective;
    int suggested_position{0};
    bool required{false};
    std::string reason;
    std::string risk;
    double confidence{0.8};
    std::vector<ParameterProposal> parameters;
};

struct MasteringPlan {
    std::string schema_version{"1.0"};
    std::string summary;
    bool no_processing_needed{false};
    bool requires_user_approval{true};
    std::vector<MasteringFinding> findings;
    std::vector<ProposedStage> stages;

    [[nodiscard]] nlohmann::json to_json() const {
        nlohmann::json j;
        j["schema_version"] = schema_version;
        j["summary"] = summary;
        j["no_processing_needed"] = no_processing_needed;
        j["requires_user_approval"] = requires_user_approval;

        j["findings"] = nlohmann::json::array();
        for (const auto& f : findings) {
            j["findings"].push_back({
                {"category", f.category},
                {"severity", f.severity},
                {"observation", f.observation},
                {"confidence", f.confidence}
            });
        }

        j["stages"] = nlohmann::json::array();
        for (const auto& s : stages) {
            nlohmann::json params = nlohmann::json::array();
            for (const auto& p : s.parameters) {
                params.push_back({
                    {"parameter_id", p.parameter_id},
                    {"normalized_value", p.normalized_value},
                    {"reason", p.reason}
                });
            }
            j["stages"].push_back({
                {"plugin_id", s.plugin_id},
                {"capability", s.capability},
                {"objective", s.objective},
                {"suggested_position", s.suggested_position},
                {"required", s.required},
                {"reason", s.reason},
                {"risk", s.risk},
                {"confidence", s.confidence},
                {"parameters", params}
            });
        }
        return j;
    }
};

}  // namespace mastercraft::ai
