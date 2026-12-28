#pragma once

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <string>

namespace mastercraft::audio {

struct AudioMetadata {
    std::filesystem::path file_path;
    std::string format_name;
    double sample_rate_hz{0.0};
    int bit_depth{0};
    int num_channels{0};
    int64_t length_in_samples{0};
    double duration_seconds{0.0};
    bool uses_floating_point{false};
    uintmax_t file_size_bytes{0};
};

[[nodiscard]] inline bool is_standard_mastering_sample_rate(double sample_rate_hz) noexcept {
    constexpr double kRates[] = {44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0};
    for (double r : kRates) {
        if (std::abs(sample_rate_hz - r) < 1e-6) {
            return true;
        }
    }
    return false;
}

}  // namespace mastercraft::audio
