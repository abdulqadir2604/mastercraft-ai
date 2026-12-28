#pragma once

#include "mastercraft/dsp/dsp_types.hpp"

#include <juce_audio_basics/juce_audio_basics.h>

namespace mastercraft::dsp {

[[nodiscard]] IntegrityMetrics analyze_integrity(
    const juce::AudioBuffer<float>& buffer,
    double sample_rate_hz,
    double true_peak_dbtp);

}  // namespace mastercraft::dsp
