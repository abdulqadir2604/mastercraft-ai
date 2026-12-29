#include "mastercraft/mastering/chain_presets.hpp"

#include <utility>

namespace mastercraft::mastering {

namespace {

struct StageSpec {
    std::string plugin_id;
    std::vector<std::pair<std::string, float>> params;  // normalized [0, 1]
};

mastercraft::common::Result<bool> build_chain(
    mastercraft::plugins::IPluginHost& host,
    MasteringChain& chain,
    const std::vector<StageSpec>& specs) {
    const auto rollback = chain.capture_snapshot();
    chain.clear();

    for (const auto& spec : specs) {
        auto add_res = chain.add_node(host, spec.plugin_id, true, "builtin_preset");
        if (add_res.is_err()) {
            (void)chain.restore_snapshot(host, rollback);
            return mastercraft::common::Result<bool>::err(add_res.error().code, add_res.error().message);
        }
        for (const auto& [pid, val] : spec.params) {
            auto set_res = chain.set_parameter_normalized(add_res.value(), pid, val);
            if (set_res.is_err()) {
                (void)chain.restore_snapshot(host, rollback);
                return set_res;
            }
        }
    }
    return mastercraft::common::Result<bool>::ok(true);
}

}  // namespace

std::vector<ChainPresetInfo> list_builtin_chain_presets() {
    return {
        {"streaming_clean", "Streaming Clean Master (-14 LUFS)",
         "Surgical HPF/EQ + Soft-Knee Glue Comp + Lookahead Limiter (-1.0 dBTP)"},
        {"warm_analog", "Warm Analog Tape & Tube",
         "Low/Air Shelf EQ + Tape/Tube Saturator + Glue Comp + Lookahead Limiter"},
        {"club_punch", "Punchy Club & Electronic",
         "Tight 30 Hz HPF + Punchy Comp + Wide M/S (118%) + Saturation + Loud Limiter"},
        {"acoustic_dynamic", "Acoustic & Jazz Dynamic Master",
         "Air Shelf EQ + Ultra-Light Parallel Comp (1.5:1) + Transparent Limiter (-1.5 dBTP)"},
        {"vocal_pop_polish", "Vocal & Pop Radio Polish",
         "Low-Mid Cleanup + Presence Air + Harmonic Sheen + Parallel Glue + Limiter"}
    };
}

mastercraft::common::Result<bool> apply_builtin_chain_preset(
    const std::string& preset_id,
    mastercraft::plugins::IPluginHost& host,
    MasteringChain& chain) {
    if (preset_id == "streaming_clean") {
        return build_chain(host, chain, {
            {"native.parametric_eq", {
                {"hpf_freq_hz", 0.16f}, {"mid_gain_db", 0.46f}, {"high_gain_db", 0.53f}
            }},
            {"native.compressor", {
                {"threshold_db", 0.55f}, {"ratio", 0.20f}, {"attack_ms", 0.40f},
                {"release_ms", 0.35f}, {"knee_db", 0.50f}, {"mix_pct", 0.70f}
            }},
            {"native.true_peak_limiter", {
                {"ceiling_dbtp", 0.847f}, {"input_gain_db", 0.467f}, {"release_ms", 0.35f}
            }}
        });
    }
    if (preset_id == "warm_analog") {
        return build_chain(host, chain, {
            {"native.parametric_eq", {
                {"hpf_freq_hz", 0.12f}, {"low_gain_db", 0.54f}, {"high_gain_db", 0.54f}
            }},
            {"native.saturator", {
                {"drive_db", 0.25f}, {"warmth", 0.55f}, {"mix_pct", 0.45f}, {"output_db", 0.50f}
            }},
            {"native.compressor", {
                {"threshold_db", 0.60f}, {"ratio", 0.26f}, {"attack_ms", 0.45f},
                {"release_ms", 0.40f}, {"makeup_db", 0.38f}, {"mix_pct", 0.85f}
            }},
            {"native.true_peak_limiter", {
                {"ceiling_dbtp", 0.847f}, {"input_gain_db", 0.45f}, {"release_ms", 0.40f}
            }}
        });
    }
    if (preset_id == "club_punch") {
        return build_chain(host, chain, {
            {"native.parametric_eq", {
                {"hpf_freq_hz", 0.20f}, {"low_gain_db", 0.55f}, {"mid_gain_db", 0.45f}, {"high_gain_db", 0.54f}
            }},
            {"native.compressor", {
                {"threshold_db", 0.65f}, {"ratio", 0.38f}, {"attack_ms", 0.25f},
                {"release_ms", 0.25f}, {"mix_pct", 0.80f}
            }},
            {"native.ms_utility", {
                {"width_pct", 0.59f}, {"side_gain_db", 0.52f}
            }},
            {"native.saturator", {
                {"drive_db", 0.33f}, {"warmth", 0.30f}, {"mix_pct", 0.35f}
            }},
            {"native.true_peak_limiter", {
                {"ceiling_dbtp", 0.932f}, {"input_gain_db", 0.533f}, {"release_ms", 0.25f}
            }}
        });
    }
    if (preset_id == "acoustic_dynamic") {
        return build_chain(host, chain, {
            {"native.parametric_eq", {
                {"hpf_freq_hz", 0.10f}, {"high_gain_db", 0.52f}
            }},
            {"native.compressor", {
                {"threshold_db", 0.55f}, {"ratio", 0.15f}, {"attack_ms", 0.55f},
                {"release_ms", 0.50f}, {"knee_db", 0.65f}, {"mix_pct", 0.50f}
            }},
            {"native.true_peak_limiter", {
                {"ceiling_dbtp", 0.763f}, {"input_gain_db", 0.417f}, {"release_ms", 0.50f}
            }}
        });
    }
    if (preset_id == "vocal_pop_polish") {
        return build_chain(host, chain, {
            {"native.parametric_eq", {
                {"hpf_freq_hz", 0.16f}, {"mid_gain_db", 0.45f},
                {"high_mid_gain_db", 0.54f}, {"high_gain_db", 0.55f}
            }},
            {"native.saturator", {
                {"drive_db", 0.18f}, {"warmth", 0.40f}, {"mix_pct", 0.35f}
            }},
            {"native.compressor", {
                {"threshold_db", 0.62f}, {"ratio", 0.30f}, {"attack_ms", 0.30f},
                {"release_ms", 0.30f}, {"mix_pct", 0.75f}
            }},
            {"native.ms_utility", {
                {"width_pct", 0.55f}
            }},
            {"native.true_peak_limiter", {
                {"ceiling_dbtp", 0.847f}, {"input_gain_db", 0.50f}, {"release_ms", 0.32f}
            }}
        });
    }

    return mastercraft::common::Result<bool>::err(
        "PRESET_NOT_FOUND", "Unknown built-in preset ID: " + preset_id);
}

}  // namespace mastercraft::mastering
