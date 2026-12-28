#pragma once

#include "mastercraft/common/result.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace mastercraft::common {

struct AppConfig {
    std::string app_name{"MASTERCRAFT Studio"};
    std::string app_version{"0.1.0"};
    std::string ai_provider{"gemini"};
    bool cloud_audio_upload_enabled{false};
    double default_sample_rate_hz{48000.0};
    int default_buffer_size{512};
    std::vector<std::filesystem::path> vst3_search_paths;
};

Result<AppConfig> load_config(const std::filesystem::path& path);
Result<bool> save_config(const std::filesystem::path& path, const AppConfig& config);

}  // namespace mastercraft::common
