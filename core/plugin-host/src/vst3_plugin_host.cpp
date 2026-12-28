#include "mastercraft/plugins/vst3_plugin_host.hpp"
#include "mastercraft/common/logger.hpp"
#include "mastercraft/native/native_processors.hpp"

#include <algorithm>
#include <cctype>

namespace mastercraft::plugins {

namespace {

std::string to_lower(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

std::string extract_param_id(juce::AudioProcessorParameter* p, int index) {
    if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(p)) {
        return ranged->getParameterID().toStdString();
    }
    if (auto* hosted = dynamic_cast<juce::HostedAudioProcessorParameter*>(p)) {
        return hosted->getParameterID().toStdString();
    }
    return "param_" + std::to_string(index);
}

}  // namespace

Vst3PluginHost::Vst3PluginHost() {
    format_manager_.addDefaultFormats();
    register_native_catalog();
}

void Vst3PluginHost::register_native_catalog() {
    auto add_native = [this](const std::string& id,
                             PluginCategory cat,
                             std::unique_ptr<juce::AudioProcessor> proto) {
        PluginDescriptor desc;
        desc.plugin_id = id;
        desc.name = proto->getName().toStdString();
        desc.manufacturer = "MASTERCRAFT AI";
        desc.version = "0.1.0";
        desc.format = "Native";
        desc.category = cat;
        desc.file_or_identifier = id;
        desc.latency_samples = proto->getLatencySamples();
        desc.is_native = true;
        desc.parameters = discover_parameters(*proto);
        catalog_.push_back(std::move(desc));
    };

    add_native("native.parametric_eq", PluginCategory::ParametricEq,
               std::make_unique<mastercraft::native::NativeParametricEq>());
    add_native("native.compressor", PluginCategory::Compressor,
               std::make_unique<mastercraft::native::NativeCompressor>());
    add_native("native.ms_utility", PluginCategory::MidSideProcessor,
               std::make_unique<mastercraft::native::NativeMsUtility>());
    add_native("native.true_peak_limiter", PluginCategory::Limiter,
               std::make_unique<mastercraft::native::NativeTruePeakLimiter>());
}

PluginCategory Vst3PluginHost::classify_by_metadata(
    const std::string& name,
    const std::string& category_hint) {
    const std::string n = to_lower(name + " " + category_hint);
    if (n.find("dynamic eq") != std::string::npos) return PluginCategory::DynamicEq;
    if (n.find("eq") != std::string::npos || n.find("equaliz") != std::string::npos) return PluginCategory::ParametricEq;
    if (n.find("multiband") != std::string::npos) return PluginCategory::MultibandCompressor;
    if (n.find("limit") != std::string::npos || n.find("maxim") != std::string::npos) return PluginCategory::Limiter;
    if (n.find("clip") != std::string::npos) return PluginCategory::Clipper;
    if (n.find("comp") != std::string::npos) return PluginCategory::Compressor;
    if (n.find("saturat") != std::string::npos || n.find("tape") != std::string::npos) return PluginCategory::Saturation;
    if (n.find("excite") != std::string::npos) return PluginCategory::Exciter;
    if (n.find("mid/side") != std::string::npos || n.find("m/s") != std::string::npos) return PluginCategory::MidSideProcessor;
    if (n.find("width") != std::string::npos || n.find("image") != std::string::npos || n.find("stereo") != std::string::npos)
        return PluginCategory::StereoImager;
    if (n.find("de-ess") != std::string::npos || n.find("deess") != std::string::npos) return PluginCategory::DeEsser;
    if (n.find("noise") != std::string::npos || n.find("denoise") != std::string::npos) return PluginCategory::NoiseReduction;
    if (n.find("meter") != std::string::npos || n.find("analy") != std::string::npos) return PluginCategory::Metering;
    return PluginCategory::Unknown;
}

int Vst3PluginHost::scan_vst3_directory(const std::filesystem::path& directory) {
    std::error_code ec;
    if (!std::filesystem::exists(directory, ec)) {
        return 0;
    }

    const int before_count = known_plugins_.getNumTypes();
    juce::FileSearchPath search_path(directory.string());

    for (int i = 0; i < format_manager_.getNumFormats(); ++i) {
        auto* format = format_manager_.getFormat(i);
        if (format->getName() != "VST3") continue;

        juce::PluginDirectoryScanner scanner(
            known_plugins_, *format, search_path, true, juce::File(), false);
        juce::String plugin_name;
        while (scanner.scanNextFile(true, plugin_name)) {
        }
    }
    const int discovered = known_plugins_.getNumTypes() - before_count;

    // Remove previous non-native entries and rebuild from known_plugins_
    catalog_.erase(
        std::remove_if(catalog_.begin(), catalog_.end(),
                       [](const PluginDescriptor& d) { return !d.is_native; }),
        catalog_.end());

    for (const auto& pd : known_plugins_.getTypes()) {
        PluginDescriptor desc;
        desc.plugin_id = "vst3." + pd.createIdentifierString().toStdString();
        desc.name = pd.name.toStdString();
        desc.manufacturer = pd.manufacturerName.toStdString();
        desc.version = pd.version.toStdString();
        desc.format = pd.pluginFormatName.toStdString();
        desc.category = classify_by_metadata(desc.name, pd.category.toStdString());
        desc.file_or_identifier = pd.fileOrIdentifier.toStdString();
        desc.is_native = false;

        // Probe parameters by instantiating briefly if possible
        juce::String err;
        if (auto inst = format_manager_.createPluginInstance(pd, 48000.0, 512, err)) {
            desc.latency_samples = inst->getLatencySamples();
            desc.parameters = discover_parameters(*inst);
        } else {
            mastercraft::common::Logger::instance().warn(
                "Vst3PluginHost", "Failed parameter probe for '" + desc.name + "': " + err.toStdString());
        }
        catalog_.push_back(std::move(desc));
    }

    return discovered;
}

const std::vector<PluginDescriptor>& Vst3PluginHost::catalog() const noexcept {
    return catalog_;
}

std::optional<PluginDescriptor> Vst3PluginHost::find_plugin(const std::string& plugin_id) const {
    for (const auto& d : catalog_) {
        if (d.plugin_id == plugin_id) {
            return d;
        }
    }
    return std::nullopt;
}

mastercraft::common::Result<std::unique_ptr<juce::AudioProcessor>> Vst3PluginHost::instantiate(
    const std::string& plugin_id,
    double sample_rate_hz,
    int max_block_size) {
    std::unique_ptr<juce::AudioProcessor> proc;
    if (plugin_id == "native.parametric_eq") {
        proc = std::make_unique<mastercraft::native::NativeParametricEq>();
    } else if (plugin_id == "native.compressor") {
        proc = std::make_unique<mastercraft::native::NativeCompressor>();
    } else if (plugin_id == "native.ms_utility") {
        proc = std::make_unique<mastercraft::native::NativeMsUtility>();
    } else if (plugin_id == "native.true_peak_limiter") {
        proc = std::make_unique<mastercraft::native::NativeTruePeakLimiter>();
    } else {
        for (const auto& pd : known_plugins_.getTypes()) {
            if ("vst3." + pd.createIdentifierString().toStdString() == plugin_id) {
                juce::String err;
                proc = format_manager_.createPluginInstance(pd, sample_rate_hz, max_block_size, err);
                if (!proc) {
                    return mastercraft::common::Result<std::unique_ptr<juce::AudioProcessor>>::err(
                        "VST3_LOAD_FAILED", err.toStdString());
                }
                break;
            }
        }
    }

    if (!proc) {
        return mastercraft::common::Result<std::unique_ptr<juce::AudioProcessor>>::err(
            "PLUGIN_NOT_FOUND", "Plugin ID not found in catalog: " + plugin_id);
    }

    proc->setRateAndBufferSizeDetails(sample_rate_hz, max_block_size);
    proc->prepareToPlay(sample_rate_hz, max_block_size);
    return mastercraft::common::Result<std::unique_ptr<juce::AudioProcessor>>::ok(std::move(proc));
}

std::vector<PluginParameterInfo> Vst3PluginHost::discover_parameters(juce::AudioProcessor& proc) {
    std::vector<PluginParameterInfo> params;
    const auto& raw = proc.getParameters();
    params.reserve(static_cast<size_t>(raw.size()));

    for (int i = 0; i < raw.size(); ++i) {
        auto* p = raw[i];
        PluginParameterInfo info;
        info.parameter_id = extract_param_id(p, i);
        info.index = i;
        info.name = p->getName(128).toStdString();
        info.unit = p->getLabel().toStdString();
        info.default_normalized = p->getDefaultValue();
        info.num_steps = p->getNumSteps();
        info.is_automatable = p->isAutomatable();
        info.is_discrete = p->isDiscrete();
        info.text_at_min = p->getText(0.0f, 32).toStdString();
        info.text_at_mid = p->getText(0.5f, 32).toStdString();
        info.text_at_max = p->getText(1.0f, 32).toStdString();
        params.push_back(std::move(info));
    }
    return params;
}

mastercraft::common::Result<bool> Vst3PluginHost::set_parameter_normalized(
    juce::AudioProcessor& proc,
    const std::string& parameter_id,
    float normalized_value) {
    if (!(normalized_value >= 0.0f && normalized_value <= 1.0f)) {
        return mastercraft::common::Result<bool>::err(
            "PARAM_OUT_OF_RANGE",
            "Normalized parameter value must be in [0.0, 1.0]; got " + std::to_string(normalized_value));
    }

    const auto& raw = proc.getParameters();
    for (int i = 0; i < raw.size(); ++i) {
        auto* p = raw[i];
        if (extract_param_id(p, i) == parameter_id) {
            p->setValueNotifyingHost(normalized_value);
            return mastercraft::common::Result<bool>::ok(true);
        }
    }

    return mastercraft::common::Result<bool>::err(
        "PARAM_NOT_FOUND", "Parameter ID not found: " + parameter_id);
}

mastercraft::common::Result<float> Vst3PluginHost::get_parameter_normalized(
    const juce::AudioProcessor& proc,
    const std::string& parameter_id) {
    const auto& raw = proc.getParameters();
    for (int i = 0; i < raw.size(); ++i) {
        auto* p = raw[i];
        if (extract_param_id(p, i) == parameter_id) {
            return mastercraft::common::Result<float>::ok(p->getValue());
        }
    }
    return mastercraft::common::Result<float>::err(
        "PARAM_NOT_FOUND", "Parameter ID not found: " + parameter_id);
}

std::vector<uint8_t> Vst3PluginHost::save_state(juce::AudioProcessor& proc) {
    juce::MemoryBlock mb;
    proc.getStateInformation(mb);
    const auto* ptr = static_cast<const uint8_t*>(mb.getData());
    return std::vector<uint8_t>(ptr, ptr + mb.getSize());
}

void Vst3PluginHost::restore_state(juce::AudioProcessor& proc, const std::vector<uint8_t>& state_blob) {
    if (state_blob.empty()) return;
    proc.setStateInformation(state_blob.data(), static_cast<int>(state_blob.size()));
}

}  // namespace mastercraft::plugins
