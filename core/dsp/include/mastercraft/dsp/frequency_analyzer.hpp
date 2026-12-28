#pragma once

#include "mastercraft/dsp/dsp_types.hpp"

#include <juce_audio_basics/juce_audio_basics.h>

namespace mastercraft::dsp {

[[nodiscard]] FrequencyMetrics analyze_frequency(
    const juce::AudioBuffer<float>& buffer,
    double sample_rate_hz);

}  // namespace mastercraft::dsp
