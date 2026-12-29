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

Vst3PluginHost::~Vst3PluginHost() {
    cancel_scan();
    if (scan_thread_.joinable()) {
        scan_thread_.join();
    }
}

void Vst3PluginHost::set_cache_directory(const std::filesystem::path& dir) {
    std::lock_guard<std::mutex> lock(mutex_);
    cache_dir_ = dir;
    if (!cache_dir_.empty()) {
        std::error_code ec;
        std::filesystem::create_directories(cache_dir_, ec);
    }
}

bool Vst3PluginHost::load_cache() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (cache_dir_.empty()) return false;

    const auto xml_path = cache_dir_ / "vst3_known_plugins.xml";
    const juce::File xml_file(xml_path.string());
    if (!xml_file.existsAsFile()) return false;

    if (auto xml = juce::XmlDocument::parse(xml_file)) {
        known_plugins_.recreateFromXml(*xml);
        rebuild_vst3_catalog_locked();
        mastercraft::common::Logger::instance().info(
            "Vst3PluginHost",
            "Loaded " + std::to_string(known_plugins_.getNumTypes()) + " cached VST3 plugins from disk.");
        return true;
    }
    return false;
}

bool Vst3PluginHost::save_cache() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (cache_dir_.empty()) return false;

    std::error_code ec;
    std::filesystem::create_directories(cache_dir_, ec);
    const auto xml_path = cache_dir_ / "vst3_known_plugins.xml";
    const juce::File xml_file(xml_path.string());
    if (auto xml = known_plugins_.createXml()) {
        return xml->writeTo(xml_file);
    }
    return false;
}

void Vst3PluginHost::clear_blacklist() {
    std::lock_guard<std::mutex> lock(mutex_);
    known_plugins_.clearBlacklistedFiles();
}

int Vst3PluginHost::blacklisted_count() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return known_plugins_.getBlacklistedFiles().size();
}

void Vst3PluginHost::register_native_catalog() {
    auto add_native = [this](const std::string& id,
                             PluginCategory cat,
                             std::unique_ptr<juce::AudioProcessor> proto) {
        PluginDescriptor desc;
        desc.plugin_id = id;
        desc.name = proto->getName().toStdString();
        desc.manufacturer = "MASTERCRAFT AI";
        desc.version = "0.2.0";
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
    add_native("native.saturator", PluginCategory::Saturation,
               std::make_unique<mastercraft::native::NativeHarmonicSaturator>());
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
    if (n.find("saturat") != std::string::npos || n.find("tape") != std::string::npos || n.find("tube") != std::string::npos)
        return PluginCategory::Saturation;
    if (n.find("excite") != std::string::npos) return PluginCategory::Exciter;
    if (n.find("mid/side") != std::string::npos || n.find("m/s") != std::string::npos) return PluginCategory::MidSideProcessor;
    if (n.find("width") != std::string::npos || n.find("image") != std::string::npos || n.find("stereo") != std::string::npos)
        return PluginCategory::StereoImager;
    if (n.find("de-ess") != std::string::npos || n.find("deess") != std::string::npos) return PluginCategory::DeEsser;
    if (n.find("noise") != std::string::npos || n.find("denoise") != std::string::npos) return PluginCategory::NoiseReduction;
    if (n.find("meter") != std::string::npos || n.find("analy") != std::string::npos) return PluginCategory::Metering;
    return PluginCategory::Unknown;
}

void Vst3PluginHost::rebuild_vst3_catalog_locked() {
    catalog_.erase(
        std::remove_if(catalog_.begin(), catalog_.end(),
                       [](const PluginDescriptor& d) { return !d.is_native; }),
        catalog_.end());

    for (const auto& pd : known_plugins_.getTypes()) {
        if (pd.isInstrument) continue;  // Mastering host: skip heavy virtual instruments

        PluginDescriptor desc;
        desc.plugin_id = "vst3." + pd.createIdentifierString().toStdString();
        desc.name = pd.name.toStdString();
        desc.manufacturer = pd.manufacturerName.toStdString();
        desc.version = pd.version.toStdString();
        desc.format = pd.pluginFormatName.toStdString();
        desc.category = classify_by_metadata(desc.name, pd.category.toStdString());
        desc.file_or_identifier = pd.fileOrIdentifier.toStdString();
        desc.is_native = false;
        // Parameters are probed lazily when instantiated to avoid crashes/hangs during scanning
        catalog_.push_back(std::move(desc));
    }
}

int Vst3PluginHost::scan_vst3_directory(const std::filesystem::path& directory, bool force_rescan) {
    std::error_code ec;
    if (!std::filesystem::exists(directory, ec)) {
        return 0;
    }

    juce::File dead_mans_pedal;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (force_rescan) {
            known_plugins_.clear();
        }
        if (!cache_dir_.empty()) {
            dead_mans_pedal = juce::File((cache_dir_ / "vst3_deadmans_pedal.txt").string());
        }
    }

    int before_count = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        before_count = known_plugins_.getNumTypes();
    }

    juce::FileSearchPath search_path(directory.string());
    for (int i = 0; i < format_manager_.getNumFormats(); ++i) {
        auto* format = format_manager_.getFormat(i);
        if (format->getName() != "VST3") continue;

        juce::KnownPluginList temp_list;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (auto xml = known_plugins_.createXml()) {
                temp_list.recreateFromXml(*xml);
            }
        }

        // Fast metadata-only scan with dead-mans-pedal crash protection
        juce::PluginDirectoryScanner scanner(
            temp_list, *format, search_path, true, dead_mans_pedal, false);
        juce::String plugin_name;
        while (!cancel_requested_.load() && scanner.scanNextFile(true, plugin_name)) {
        }

        std::lock_guard<std::mutex> lock(mutex_);
        if (auto xml = temp_list.createXml()) {
            known_plugins_.recreateFromXml(*xml);
        }
        rebuild_vst3_catalog_locked();
    }

    int after_count = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        after_count = known_plugins_.getNumTypes();
    }

    (void)save_cache();
    return std::max(0, after_count - before_count);
}

void Vst3PluginHost::scan_vst3_directories_async(
    std::vector<std::filesystem::path> directories,
    bool force_rescan,
    std::function<void(const std::string& current_plugin, int discovered_so_far)> on_progress,
    std::function<void(int total_discovered, int blacklisted_count)> on_complete) {
    if (scanning_.exchange(true)) {
        return;
    }
    if (scan_thread_.joinable()) {
        scan_thread_.join();
    }
    cancel_requested_.store(false);

    scan_thread_ = std::thread([this,
                                dirs = std::move(directories),
                                force_rescan,
                                progress_cb = std::move(on_progress),
                                done_cb = std::move(on_complete)]() {
        juce::File dead_mans_pedal;
        juce::KnownPluginList working_list;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (force_rescan) {
                known_plugins_.clear();
            } else if (auto xml = known_plugins_.createXml()) {
                working_list.recreateFromXml(*xml);
            }
            if (!cache_dir_.empty()) {
                dead_mans_pedal = juce::File((cache_dir_ / "vst3_deadmans_pedal.txt").string());
            }
        }

        for (const auto& dir : dirs) {
            if (cancel_requested_.load()) break;
            std::error_code ec;
            if (!std::filesystem::exists(dir, ec)) continue;

            juce::FileSearchPath search_path(dir.string());
            for (int i = 0; i < format_manager_.getNumFormats(); ++i) {
                auto* format = format_manager_.getFormat(i);
                if (format->getName() != "VST3") continue;

                juce::PluginDirectoryScanner scanner(
                    working_list, *format, search_path, true, dead_mans_pedal, false);
                juce::String plugin_name;
                bool more = true;
                while (more && !cancel_requested_.load()) {
                    more = scanner.scanNextFile(true, plugin_name);
                    if (progress_cb && plugin_name.isNotEmpty()) {
                        progress_cb(plugin_name.toStdString(), working_list.getNumTypes());
                    }
                }
            }
        }

        int total = 0;
        int blacklisted = 0;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (auto xml = working_list.createXml()) {
                known_plugins_.recreateFromXml(*xml);
            }
            rebuild_vst3_catalog_locked();
            total = known_plugins_.getNumTypes();
            blacklisted = known_plugins_.getBlacklistedFiles().size();
        }
        (void)save_cache();
        scanning_.store(false);

        if (done_cb) {
            done_cb(total, blacklisted);
        }
    });
}

const std::vector<PluginDescriptor>& Vst3PluginHost::catalog() const noexcept {
    return catalog_;
}

std::optional<PluginDescriptor> Vst3PluginHost::find_plugin(const std::string& plugin_id) const {
    std::lock_guard<std::mutex> lock(mutex_);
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
    } else if (plugin_id == "native.saturator") {
        proc = std::make_unique<mastercraft::native::NativeHarmonicSaturator>();
    } else if (plugin_id == "native.ms_utility") {
        proc = std::make_unique<mastercraft::native::NativeMsUtility>();
    } else if (plugin_id == "native.true_peak_limiter") {
        proc = std::make_unique<mastercraft::native::NativeTruePeakLimiter>();
    } else {
        std::optional<juce::PluginDescription> target_pd;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            for (const auto& pd : known_plugins_.getTypes()) {
                if ("vst3." + pd.createIdentifierString().toStdString() == plugin_id) {
                    target_pd = pd;
                    break;
                }
            }
        }
        if (target_pd.has_value()) {
            juce::String err;
            proc = format_manager_.createPluginInstance(*target_pd, sample_rate_hz, max_block_size, err);
            if (!proc) {
                return mastercraft::common::Result<std::unique_ptr<juce::AudioProcessor>>::err(
                    "VST3_LOAD_FAILED", err.toStdString());
            }
        }
    }

    if (!proc) {
        return mastercraft::common::Result<std::unique_ptr<juce::AudioProcessor>>::err(
            "PLUGIN_NOT_FOUND", "Plugin ID not found in catalog: " + plugin_id);
    }

    proc->setRateAndBufferSizeDetails(sample_rate_hz, max_block_size);
    proc->prepareToPlay(sample_rate_hz, max_block_size);

    // Lazily populate discovered parameters in catalog on first instantiation
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto& d : catalog_) {
            if (d.plugin_id == plugin_id && d.parameters.empty()) {
                d.parameters = discover_parameters(*proc);
                d.latency_samples = proc->getLatencySamples();
                break;
            }
        }
    }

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
