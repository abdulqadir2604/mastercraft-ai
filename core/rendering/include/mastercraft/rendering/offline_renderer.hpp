#pragma once

#include "mastercraft/audio/audio_importer.hpp"
#include "mastercraft/common/result.hpp"
#include "mastercraft/dsp/dsp_analyzer.hpp"
#include "mastercraft/mastering/mastering_chain.hpp"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>

namespace mastercraft::rendering {

struct RenderSettings {
    std::filesystem::path output_path;
    std::string format{"wav"};  // "wav", "aiff", "flac"
    int bit_depth{24};          // 16, 24, 32
    bool enable_tpdf_dither{true};
    double true_peak_ceiling_dbtp{-1.0};
    bool verify_post_render{true};
};

struct RenderReport {
    std::filesystem::path output_path;
    int64_t samples_rendered{0};
    double duration_seconds{0.0};
    bool passed_ceiling_check{true};
    mastercraft::dsp::AnalysisReport post_render_analysis;
};

class OfflineRenderer {
public:
    [[nodiscard]] mastercraft::common::Result<RenderReport> render(
        mastercraft::audio::AudioImporter& importer,
        const std::filesystem::path& source_path,
        mastercraft::mastering::MasteringChain& chain,
        const RenderSettings& settings,
        std::atomic<bool>* cancel_flag = nullptr,
        std::function<void(double progress)> on_progress = nullptr);
};

}  // namespace mastercraft::rendering
