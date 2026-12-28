#pragma once

#include "mastercraft/dsp/dsp_types.hpp"

#include <juce_audio_basics/juce_audio_basics.h>

namespace mastercraft::dsp {

[[nodiscard]] StereoMetrics analyze_stereo(const juce::AudioBuffer<float>& buffer);

}  // namespace mastercraft::dsp
