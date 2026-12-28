#include "mastercraft/ai/ai_provider.hpp"
#include "mastercraft/common/logger.hpp"

#include <curl/curl.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace mastercraft::ai {

namespace {

size_t curl_write_cb(void* contents, size_t size, size_t nmemb, void* userp) {
    const size_t total = size * nmemb;
    auto* str = static_cast<std::string*>(userp);
    str->append(static_cast<const char*>(contents), total);
    return total;
}

std::string build_prompt(
    const mastercraft::dsp::AnalysisReport& analysis,
    const MasteringTarget& target,
    const std::vector<mastercraft::plugins::PluginDescriptor>& plugins) {
    nlohmann::json catalog = nlohmann::json::array();
    for (const auto& p : plugins) {
        nlohmann::json params = nlohmann::json::array();
        for (const auto& prm : p.parameters) {
            params.push_back({
                {"parameter_id", prm.parameter_id},
                {"name", prm.name},
                {"unit", prm.unit},
                {"min_text", prm.text_at_min},
                {"mid_text", prm.text_at_mid},
                {"max_text", prm.text_at_max}
            });
        }
        catalog.push_back({
            {"plugin_id", p.plugin_id},
            {"name", p.name},
            {"category", mastercraft::plugins::category_to_string(p.category)},
            {"parameters", params}
        });
    }

    nlohmann::json req;
    req["target"] = {
        {"name", target.name},
        {"target_integrated_lufs", target.target_integrated_lufs},
        {"max_true_peak_dbtp", target.max_true_peak_dbtp},
        {"min_crest_factor_db", target.min_crest_factor_db}
    };
    req["dsp_analysis"] = analysis.to_json();
    req["available_plugins"] = catalog;

    return "You are MASTERCRAFT AI, a senior mastering engineer. Analyze the DSP report and target. "
           "Return ONLY valid JSON matching schema_version '1.0' with fields: "
           "schema_version, summary, no_processing_needed (bool), requires_user_approval (true), "
           "findings ([{category, severity, observation, confidence}]), and "
           "stages ([{plugin_id, capability, objective, suggested_position, required, reason, risk, confidence, "
           "parameters: [{parameter_id, normalized_value (0.0..1.0), reason}]}]). "
           "Use ONLY plugin_id and parameter_id values present in available_plugins. "
           "If the mix already meets the target cleanly, set no_processing_needed=true and stages=[].\n\n" +
           req.dump(2);
}

}  // namespace

GeminiAiProvider::GeminiAiProvider(std::string api_key, std::string model)
    : api_key_(std::move(api_key)), model_(std::move(model)) {
    if (api_key_.empty()) {
        if (const char* env_key = std::getenv("GEMINI_API_KEY")) {
            api_key_ = env_key;
        }
    }
}

mastercraft::common::Result<MasteringPlan> GeminiAiProvider::parse_plan_json(const std::string& json_text) {
    try {
        const auto j = nlohmann::json::parse(json_text);
        if (!j.is_object()) {
            return mastercraft::common::Result<MasteringPlan>::err(
                "AI_JSON_NOT_OBJECT", "AI response root must be a JSON object.");
        }

        MasteringPlan plan;
        plan.schema_version = j.at("schema_version").get<std::string>();
        plan.summary = j.at("summary").get<std::string>();
        plan.no_processing_needed = j.value("no_processing_needed", false);
        plan.requires_user_approval = j.value("requires_user_approval", true);

        if (j.contains("findings") && j["findings"].is_array()) {
            for (const auto& f : j["findings"]) {
                MasteringFinding mf;
                mf.category = f.value("category", "general");
                mf.severity = f.value("severity", "low");
                mf.observation = f.value("observation", "");
                mf.confidence = f.value("confidence", 0.5);
                plan.findings.push_back(std::move(mf));
            }
        }

        if (j.contains("stages") && j["stages"].is_array()) {
            for (const auto& s : j["stages"]) {
                ProposedStage st;
                st.plugin_id = s.at("plugin_id").get<std::string>();
                st.capability = s.value("capability", "unknown");
                st.objective = s.value("objective", "");
                st.suggested_position = s.value("suggested_position", 0);
                st.required = s.value("required", false);
                st.reason = s.value("reason", "");
                st.risk = s.value("risk", "");
                st.confidence = s.value("confidence", 0.5);

                if (s.contains("parameters") && s["parameters"].is_array()) {
                    for (const auto& p : s["parameters"]) {
                        ParameterProposal pp;
                        pp.parameter_id = p.at("parameter_id").get<std::string>();
                        pp.normalized_value = p.at("normalized_value").get<float>();
                        pp.reason = p.value("reason", "");
                        st.parameters.push_back(std::move(pp));
                    }
                }
                plan.stages.push_back(std::move(st));
            }
        }

        return mastercraft::common::Result<MasteringPlan>::ok(std::move(plan));
    } catch (const std::exception& e) {
        return mastercraft::common::Result<MasteringPlan>::err(
            "AI_JSON_PARSE_ERROR", std::string("Malformed AI plan JSON: ") + e.what());
    }
}

mastercraft::common::Result<MasteringPlan> GeminiAiProvider::propose_mastering_plan(
    const mastercraft::dsp::AnalysisReport& analysis,
    const MasteringTarget& target,
    const std::vector<mastercraft::plugins::PluginDescriptor>& available_plugins) {
    if (api_key_.empty()) {
        return mastercraft::common::Result<MasteringPlan>::err(
            "AI_API_KEY_MISSING", "GEMINI_API_KEY is not configured.");
    }

    const std::string url =
        "https://generativelanguage.googleapis.com/v1beta/models/" + model_ +
        ":generateContent?key=" + api_key_;

    nlohmann::json body = {
        {"contents", {{{"parts", {{{"text", build_prompt(analysis, target, available_plugins)}}}}}}},
        {"generationConfig", {{"responseMimeType", "application/json"}, {"temperature", 0.2}}}
    };
    const std::string payload = body.dump();

    CURL* curl = curl_easy_init();
    if (!curl) {
        return mastercraft::common::Result<MasteringPlan>::err("CURL_INIT_FAILED", "Failed to initialize libcurl.");
    }

    std::string response_str;
    struct curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, "Content-Type: application/json");

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, payload.c_str());
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 25L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curl_write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response_str);

    const CURLcode res = curl_easy_perform(curl);
    long http_code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK) {
        return mastercraft::common::Result<MasteringPlan>::err(
            "GEMINI_NETWORK_ERROR", curl_easy_strerror(res));
    }
    if (http_code < 200 || http_code >= 300) {
        return mastercraft::common::Result<MasteringPlan>::err(
            "GEMINI_HTTP_ERROR", "Gemini API returned HTTP " + std::to_string(http_code));
    }

    try {
        const auto resp_json = nlohmann::json::parse(response_str);
        const std::string model_text =
            resp_json.at("candidates").at(0).at("content").at("parts").at(0).at("text").get<std::string>();
        return parse_plan_json(model_text);
    } catch (const std::exception& e) {
        return mastercraft::common::Result<MasteringPlan>::err(
            "GEMINI_RESPONSE_INVALID", std::string("Unexpected Gemini response envelope: ") + e.what());
    }
}

mastercraft::common::Result<MasteringPlan> LocalDiagnosticAdvisor::propose_mastering_plan(
    const mastercraft::dsp::AnalysisReport& analysis,
    const MasteringTarget& target,
    const std::vector<mastercraft::plugins::PluginDescriptor>& available_plugins) {
    MasteringPlan plan;
    plan.requires_user_approval = true;

    auto has_plugin = [&](const std::string& id) {
        return std::any_of(available_plugins.begin(), available_plugins.end(),
                           [&](const auto& p) { return p.plugin_id == id; });
    };

    const double lufs_diff = target.target_integrated_lufs - analysis.loudness.integrated_lufs;
    const bool needs_limiter = (lufs_diff > 0.5) || (analysis.loudness.true_peak_dbtp > target.max_true_peak_dbtp);
    const bool low_mid_heavy = (analysis.frequency.low_mid_db > analysis.frequency.midrange_db + 2.0);
    const bool narrow_stereo = (analysis.stereo.stereo_width < 0.05 && analysis.audio.num_channels == 2);

    if (low_mid_heavy && has_plugin("native.parametric_eq")) {
        plan.findings.push_back({"frequency_balance", "medium",
                                 "Low-mid band (250-500 Hz) exceeds midrange energy.", 0.82});
        ProposedStage eq;
        eq.plugin_id = "native.parametric_eq";
        eq.capability = "parametric_eq";
        eq.objective = "Reduce low-mid congestion";
        eq.suggested_position = 0;
        eq.reason = "Measured low-mid energy is elevated relative to midrange.";
        eq.risk = "Over-cutting 280 Hz can thin out vocals or snare body.";
        eq.confidence = 0.80;
        eq.parameters = {
            {"mid_freq_hz", 0.25f, "Target ~280 Hz region"},
            {"mid_gain_db", 0.44f, "Gentle -1.4 dB cut"},
            {"mid_q", 0.30f, "Musical Q"}
        };
        plan.stages.push_back(std::move(eq));
    }

    if (narrow_stereo && has_plugin("native.ms_utility")) {
        plan.findings.push_back({"stereo_width", "low",
                                 "Stereo image is very narrow.", 0.75});
        ProposedStage ms;
        ms.plugin_id = "native.ms_utility";
        ms.capability = "mid_side_processor";
        ms.objective = "Subtle stereo width enhancement";
        ms.suggested_position = static_cast<int>(plan.stages.size());
        ms.reason = "Low side-to-mid energy ratio detected.";
        ms.risk = "Excessive width can reduce mono compatibility.";
        ms.confidence = 0.74;
        ms.parameters = {{"width_pct", 0.58f, "Gentle 116% width"}};
        plan.stages.push_back(std::move(ms));
    }

    if (needs_limiter && has_plugin("native.true_peak_limiter")) {
        plan.findings.push_back({"loudness_ceiling", "medium",
                                 "Integrated loudness / true-peak requires ceiling control.", 0.88});
        const double gain_boost = std::clamp(lufs_diff, 0.0, 6.0);
        // input_gain_db range [-12, +18] -> 0 dB is 12/30 = 0.40
        const float norm_gain = static_cast<float>(std::clamp((gain_boost + 12.0) / 30.0, 0.0, 0.70));
        // ceiling_dbtp range [-6.0, -0.1] -> -1.0 dBTP is (-1.0 - (-6.0)) / 5.9 = 0.847
        const float norm_ceil = static_cast<float>(std::clamp((target.max_true_peak_dbtp + 6.0) / 5.9, 0.0, 1.0));

        ProposedStage lim;
        lim.plugin_id = "native.true_peak_limiter";
        lim.capability = "limiter";
        lim.objective = "Bring integrated loudness toward target while enforcing true-peak ceiling";
        lim.suggested_position = static_cast<int>(plan.stages.size());
        lim.required = true;
        lim.reason = "Target loudness/ceiling requires controlled peak limiting.";
        lim.risk = "Excessive input drive reduces crest factor and punch.";
        lim.confidence = 0.86;
        lim.parameters = {
            {"input_gain_db", norm_gain, "Approach target LUFS conservatively"},
            {"ceiling_dbtp", norm_ceil, "Enforce true-peak ceiling"}
        };
        plan.stages.push_back(std::move(lim));
    }

    if (plan.stages.empty()) {
        plan.no_processing_needed = true;
        plan.summary = "Mix already meets target loudness and tonal/stereo balance; no processing recommended.";
    } else {
        plan.summary = "Local diagnostic plan generated based on BS.1770-4, FFT, and stereo measurements.";
    }

    return mastercraft::common::Result<MasteringPlan>::ok(std::move(plan));
}

}  // namespace mastercraft::ai
