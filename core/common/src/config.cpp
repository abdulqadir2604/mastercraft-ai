#include "mastercraft/common/config.hpp"

#include <fstream>
#include <nlohmann/json.hpp>

namespace mastercraft::common {

Result<AppConfig> load_config(const std::filesystem::path& path) {
    if (!std::filesystem::exists(path)) {
        return Result<AppConfig>::err("CONFIG_NOT_FOUND", "Configuration file does not exist: " + path.string());
    }

    std::ifstream in(path);
    if (!in.is_open()) {
        return Result<AppConfig>::err("CONFIG_OPEN_FAILED", "Failed to open configuration file: " + path.string());
    }

    try {
        nlohmann::json j;
        in >> j;

        AppConfig cfg;
        cfg.app_name = j.value("app_name", cfg.app_name);
        cfg.app_version = j.value("app_version", cfg.app_version);
        cfg.ai_provider = j.value("ai_provider", cfg.ai_provider);
        cfg.cloud_audio_upload_enabled = j.value("cloud_audio_upload_enabled", cfg.cloud_audio_upload_enabled);
        cfg.default_sample_rate_hz = j.value("default_sample_rate_hz", cfg.default_sample_rate_hz);
        cfg.default_buffer_size = j.value("default_buffer_size", cfg.default_buffer_size);

        if (j.contains("vst3_search_paths") && j["vst3_search_paths"].is_array()) {
            for (const auto& item : j["vst3_search_paths"]) {
                if (item.is_string()) {
                    cfg.vst3_search_paths.emplace_back(item.get<std::string>());
                }
            }
        }
        return Result<AppConfig>::ok(std::move(cfg));
    } catch (const std::exception& e) {
        return Result<AppConfig>::err("CONFIG_PARSE_ERROR", e.what());
    }
}

Result<bool> save_config(const std::filesystem::path& path, const AppConfig& config) {
    try {
        if (path.has_parent_path()) {
            std::filesystem::create_directories(path.parent_path());
        }

        nlohmann::json j;
        j["app_name"] = config.app_name;
        j["app_version"] = config.app_version;
        j["ai_provider"] = config.ai_provider;
        j["cloud_audio_upload_enabled"] = config.cloud_audio_upload_enabled;
        j["default_sample_rate_hz"] = config.default_sample_rate_hz;
        j["default_buffer_size"] = config.default_buffer_size;
        j["vst3_search_paths"] = nlohmann::json::array();
        for (const auto& p : config.vst3_search_paths) {
            j["vst3_search_paths"].push_back(p.string());
        }

        std::ofstream out(path);
        if (!out.is_open()) {
            return Result<bool>::err("CONFIG_WRITE_FAILED", "Failed to open file for writing: " + path.string());
        }
        out << j.dump(2) << '\n';
        return Result<bool>::ok(true);
    } catch (const std::exception& e) {
        return Result<bool>::err("CONFIG_SAVE_ERROR", e.what());
    }
}

}  // namespace mastercraft::common
