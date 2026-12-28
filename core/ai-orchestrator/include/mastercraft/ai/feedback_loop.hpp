#pragma once

#include "mastercraft/ai/ai_types.hpp"
#include "mastercraft/common/result.hpp"
#include "mastercraft/dsp/dsp_analyzer.hpp"
#include "mastercraft/mastering/mastering_chain.hpp"
#include "mastercraft/plugins/vst3_plugin_host.hpp"

#include <juce_audio_basics/juce_audio_basics.h>
#include <string>
#include <vector>

namespace mastercraft::ai {

struct FeedbackEvaluation {
    int iteration{0};
    mastercraft::dsp::AnalysisReport before;
    mastercraft::dsp::AnalysisReport after;
    bool degradation_detected{false};
    bool rolled_back{false};
    std::vector<std::string> notes;
};

class DspFeedbackLoop {
public:
    static constexpr int kMaxIterations = 3;

    [[nodiscard]] mastercraft::common::Result<FeedbackEvaluation> apply_and_evaluate(
        const MasteringPlan& validated_plan,
        const MasteringTarget& target,
        mastercraft::plugins::IPluginHost& host,
        mastercraft::mastering::MasteringChain& chain,
        mastercraft::dsp::IDspAnalyzer& analyzer,
        const juce::AudioBuffer<float>& source_buffer,
        const mastercraft::audio::AudioMetadata& metadata,
        int current_iteration);
};

}  // namespace mastercraft::ai
