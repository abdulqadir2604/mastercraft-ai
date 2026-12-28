#include "mastercraft/ai/feedback_loop.hpp"

namespace mastercraft::ai {

mastercraft::common::Result<FeedbackEvaluation> DspFeedbackLoop::apply_and_evaluate(
    const MasteringPlan& validated_plan,
    const MasteringTarget& target,
    mastercraft::plugins::IPluginHost& host,
    mastercraft::mastering::MasteringChain& chain,
    mastercraft::dsp::IDspAnalyzer& analyzer,
    const juce::AudioBuffer<float>& source_buffer,
    const mastercraft::audio::AudioMetadata& metadata,
    int current_iteration) {
    if (current_iteration >= kMaxIterations) {
        return mastercraft::common::Result<FeedbackEvaluation>::err(
            "MAX_ITERATIONS_REACHED",
            "Refinement stopped: maximum iteration limit (" + std::to_string(kMaxIterations) + ") reached.");
    }

    auto before_res = analyzer.analyze_buffer(source_buffer, metadata, "before_processing");
    if (before_res.is_err()) {
        return mastercraft::common::Result<FeedbackEvaluation>::err(
            before_res.error().code, before_res.error().message);
    }

    const auto rollback_snap = chain.capture_snapshot();
    chain.clear();
    chain.prepare(metadata.sample_rate_hz, 512);

    for (const auto& stage : validated_plan.stages) {
        auto add_res = chain.add_node(host, stage.plugin_id, true, "ai_plan");
        if (add_res.is_err()) {
            (void)chain.restore_snapshot(host, rollback_snap);
            return mastercraft::common::Result<FeedbackEvaluation>::err(
                add_res.error().code, add_res.error().message);
        }
        const std::string& node_id = add_res.value();
        for (const auto& p : stage.parameters) {
            auto set_res = chain.set_parameter_normalized(node_id, p.parameter_id, p.normalized_value);
            if (set_res.is_err()) {
                (void)chain.restore_snapshot(host, rollback_snap);
                return mastercraft::common::Result<FeedbackEvaluation>::err(
                    set_res.error().code, set_res.error().message);
            }
        }
    }

    // Process a non-destructive copy of source_buffer
    juce::AudioBuffer<float> processed;
    processed.makeCopyOf(source_buffer);
    const int total = processed.getNumSamples();
    constexpr int kBlock = 512;
    for (int pos = 0; pos < total; pos += kBlock) {
        const int n = std::min(kBlock, total - pos);
        juce::AudioBuffer<float> sub(processed.getArrayOfWritePointers(),
                                     processed.getNumChannels(), pos, n);
        chain.process_block(sub);
    }

    auto after_res = analyzer.analyze_buffer(processed, metadata, "after_processing");
    if (after_res.is_err()) {
        (void)chain.restore_snapshot(host, rollback_snap);
        return mastercraft::common::Result<FeedbackEvaluation>::err(
            after_res.error().code, after_res.error().message);
    }

    FeedbackEvaluation eval;
    eval.iteration = current_iteration + 1;
    eval.before = std::move(before_res.value());
    eval.after = std::move(after_res.value());

    // Degradation guardrails
    const double crest_drop = eval.before.dynamics.crest_factor_db - eval.after.dynamics.crest_factor_db;
    const double lufs_gain = eval.after.loudness.integrated_lufs - eval.before.loudness.integrated_lufs;
    const double corr_drop = eval.before.stereo.correlation - eval.after.stereo.correlation;

    if (eval.after.loudness.true_peak_dbtp > target.max_true_peak_dbtp + 0.3) {
        eval.degradation_detected = true;
        eval.notes.push_back("True peak exceeded target ceiling by > 0.3 dB.");
    }
    if (crest_drop > 4.0 && lufs_gain < 0.5) {
        eval.degradation_detected = true;
        eval.notes.push_back("Disproportionate crest factor collapse without loudness benefit.");
    }
    if (corr_drop > 0.30 || eval.after.stereo.correlation < 0.0) {
        eval.degradation_detected = true;
        eval.notes.push_back("Stereo correlation degraded significantly.");
    }

    if (eval.degradation_detected) {
        (void)chain.restore_snapshot(host, rollback_snap);
        eval.rolled_back = true;
    }

    return mastercraft::common::Result<FeedbackEvaluation>::ok(std::move(eval));
}

}  // namespace mastercraft::ai
