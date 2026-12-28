#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace mastercraft::plugins {

enum class PluginCategory {
    ParametricEq,
    DynamicEq,
    Compressor,
    MultibandCompressor,
    Limiter,
    Clipper,
    Saturation,
    Exciter,
    StereoImager,
    MidSideProcessor,
    DeEsser,
    NoiseReduction,
    Metering,
    Utility,
    Unknown
};

[[nodiscard]] inline std::string category_to_string(PluginCategory cat) {
    switch (cat) {
        case PluginCategory::ParametricEq: return "parametric_eq";
        case PluginCategory::DynamicEq: return "dynamic_eq";
        case PluginCategory::Compressor: return "compressor";
        case PluginCategory::MultibandCompressor: return "multiband_compressor";
        case PluginCategory::Limiter: return "limiter";
        case PluginCategory::Clipper: return "clipper";
        case PluginCategory::Saturation: return "saturation";
        case PluginCategory::Exciter: return "exciter";
        case PluginCategory::StereoImager: return "stereo_imager";
        case PluginCategory::MidSideProcessor: return "mid_side_processor";
        case PluginCategory::DeEsser: return "de_esser";
        case PluginCategory::NoiseReduction: return "noise_reduction";
        case PluginCategory::Metering: return "metering";
        case PluginCategory::Utility: return "utility";
        case PluginCategory::Unknown: return "unknown";
    }
    return "unknown";
}

struct PluginParameterInfo {
    std::string parameter_id;
    int index{0};
    std::string name;
    std::string unit;
    float default_normalized{0.0f};
    int num_steps{0};
    bool is_automatable{true};
    bool is_discrete{false};
    std::string text_at_min;
    std::string text_at_mid;
    std::string text_at_max;
};

struct PluginDescriptor {
    std::string plugin_id;
    std::string name;
    std::string manufacturer;
    std::string version;
    std::string format;  // "Native" or "VST3"
    PluginCategory category{PluginCategory::Unknown};
    std::string file_or_identifier;
    int latency_samples{0};
    bool is_native{false};
    std::vector<PluginParameterInfo> parameters;
};

}  // namespace mastercraft::plugins
