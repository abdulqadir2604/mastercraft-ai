#include "mastercraft/dsp/dsp_analyzer.hpp"
#include "mastercraft/dsp/dynamics_analyzer.hpp"
#include "mastercraft/dsp/frequency_analyzer.hpp"
#include "mastercraft/dsp/integrity_analyzer.hpp"
#include "mastercraft/dsp/loudness_analyzer.hpp"
#include "mastercraft/dsp/stereo_analyzer.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace mastercraft::dsp {

namespace {

double linear_to_db(double v) noexcept {
    if (v <= 1e-12) return -120.0;
    return std::max(-120.0, 20.0 * std::log10(v));
}

SegmentSummary measure_segment(const juce::AudioBuffer<float>& buffer,
                               int start_sample,
                               int num_samples,
                               double sample_rate_hz,
                               std::string label) {
    SegmentSummary seg;
    seg.label = std::move(label);
    seg.start_seconds = static_cast<double>(start_sample) / sample_rate_hz;
    seg.end_seconds = static_cast<double>(start_sample + num_samples) / sample_rate_hz;

    const int num_ch = buffer.getNumChannels();
    double sq = 0.0;
    double peak = 0.0;
    for (int ch = 0; ch < num_ch; ++ch) {
        const float* data = buffer.getReadPointer(ch);
        for (int i = 0; i < num_samples; ++i) {
            const double s = std::isfinite(data[start_sample + i])
                                 ? static_cast<double>(data[start_sample + i])
                                 : 0.0;
            peak = std::max(peak, std::abs(s));
            sq += s * s;
        }
    }

    const double rms = std::sqrt(sq / (static_cast<double>(num_samples) * num_ch));
    seg.rms_dbfs = linear_to_db(rms);
    seg.sample_peak_dbfs = linear_to_db(peak);
    if (rms > 1e-12 && peak > 1e-12) {
        seg.crest_factor_db = std::max(0.0, seg.sample_peak_dbfs - seg.rms_dbfs);
    }
    return seg;
}

}  // namespace

nlohmann::json AnalysisReport::to_json() const {
    nlohmann::json j;
    j["schema_version"] = schema_version;
    j["algorithm_version"] = algorithm_version;
    j["processing_context"] = processing_context;

    j["audio"] = {
        {"file_name", audio.file_path.filename().string()},
        {"format", audio.format_name},
        {"sample_rate_hz", audio.sample_rate_hz},
        {"bit_depth", audio.bit_depth},
        {"channels", audio.num_channels},
        {"duration_seconds", audio.duration_seconds}
    };

    j["loudness"] = {
        {"integrated_lufs", loudness.integrated_lufs},
        {"short_term_max_lufs", loudness.short_term_max_lufs},
        {"momentary_max_lufs", loudness.momentary_max_lufs},
        {"loudness_range_lu", loudness.loudness_range_lu},
        {"rms_dbfs", loudness.rms_dbfs},
        {"sample_peak_dbfs", loudness.sample_peak_dbfs},
        {"true_peak_dbtp", loudness.true_peak_dbtp},
        {"peak_to_average_db", loudness.peak_to_average_db}
    };

    j["frequency"] = {
        {"spectral_centroid_hz", frequency.spectral_centroid_hz},
        {"spectral_tilt_db_per_oct", frequency.spectral_tilt_db_per_oct},
        {"sub_bass_db", frequency.sub_bass_db},
        {"bass_db", frequency.bass_db},
        {"low_mid_db", frequency.low_mid_db},
        {"midrange_db", frequency.midrange_db},
        {"presence_db", frequency.presence_db},
        {"high_freq_db", frequency.high_freq_db}
    };

    j["dynamics"] = {
        {"crest_factor_db", dynamics.crest_factor_db},
        {"macro_dynamic_range_db", dynamics.macro_dynamic_range_db},
        {"micro_transient_crest_db", dynamics.micro_transient_crest_db},
        {"rms_std_dev_db", dynamics.rms_std_dev_db}
    };

    j["stereo"] = {
        {"left_rms_dbfs", stereo.left_rms_dbfs},
        {"right_rms_dbfs", stereo.right_rms_dbfs},
        {"mid_energy_dbfs", stereo.mid_energy_dbfs},
        {"side_energy_dbfs", stereo.side_energy_dbfs},
        {"correlation", stereo.correlation},
        {"stereo_width", stereo.stereo_width},
        {"mono_compatibility_db", stereo.mono_compatibility_db},
        {"lr_balance_db", stereo.lr_balance_db},
        {"polarity_inverted_suspected", stereo.polarity_inverted_suspected}
    };

    j["integrity"] = {
        {"dc_offset_left", integrity.dc_offset_left},
        {"dc_offset_right", integrity.dc_offset_right},
        {"sample_clip_count", integrity.sample_clip_count},
        {"inter_sample_peak_count", integrity.inter_sample_peak_count},
        {"non_finite_count", integrity.non_finite_count},
        {"silence_ratio", integrity.silence_ratio},
        {"noise_floor_dbfs", integrity.noise_floor_dbfs}
    };

    j["segments"] = nlohmann::json::array();
    for (const auto& s : segments) {
        j["segments"].push_back({
            {"label", s.label},
            {"start_seconds", s.start_seconds},
            {"end_seconds", s.end_seconds},
            {"rms_dbfs", s.rms_dbfs},
            {"sample_peak_dbfs", s.sample_peak_dbfs},
            {"crest_factor_db", s.crest_factor_db}
        });
    }

    j["warnings"] = warnings;
    j["reliability_notes"] = reliability_notes;
    return j;
}

mastercraft::common::Result<AnalysisReport> DspAnalyzer::analyze_buffer(
    const juce::AudioBuffer<float>& buffer,
    const mastercraft::audio::AudioMetadata& metadata,
    std::string processing_context) {
    if (buffer.getNumChannels() <= 0 || buffer.getNumSamples() <= 0 || metadata.sample_rate_hz <= 0.0) {
        return mastercraft::common::Result<AnalysisReport>::err(
            "DSP_INVALID_INPUT", "Cannot analyze empty audio buffer or invalid sample rate.");
    }

    AnalysisReport report;
    report.processing_context = std::move(processing_context);
    report.audio = metadata;
    report.loudness = analyze_loudness(buffer, metadata.sample_rate_hz);
    report.frequency = analyze_frequency(buffer, metadata.sample_rate_hz);
    report.dynamics = analyze_dynamics(buffer, metadata.sample_rate_hz);
    report.stereo = analyze_stereo(buffer);
    report.integrity = analyze_integrity(buffer, metadata.sample_rate_hz, report.loudness.true_peak_dbtp);

    // Time-segmented analysis: whole track + loudest 2s section + quietest active 2s section
    const int total_samples = buffer.getNumSamples();
    report.segments.push_back(
        measure_segment(buffer, 0, total_samples, metadata.sample_rate_hz, "whole_track"));

    const int seg_len = static_cast<int>(std::llround(2.0 * metadata.sample_rate_hz));
    if (total_samples > seg_len * 2) {
        int loudest_start = 0;
        double loudest_rms = -200.0;
        int quietest_start = 0;
        double quietest_rms = 100.0;
        bool found_quiet_active = false;

        for (int start = 0; start + seg_len <= total_samples; start += seg_len / 2) {
            const auto seg = measure_segment(buffer, start, seg_len, metadata.sample_rate_hz, "scan");
            if (seg.rms_dbfs > loudest_rms) {
                loudest_rms = seg.rms_dbfs;
                loudest_start = start;
            }
            if (seg.rms_dbfs > -60.0 && seg.rms_dbfs < quietest_rms) {
                quietest_rms = seg.rms_dbfs;
                quietest_start = start;
                found_quiet_active = true;
            }
        }

        report.segments.push_back(
            measure_segment(buffer, loudest_start, seg_len, metadata.sample_rate_hz, "loudest_section"));
        if (found_quiet_active) {
            report.segments.push_back(
                measure_segment(buffer, quietest_start, seg_len, metadata.sample_rate_hz, "quietest_active_section"));
        }
    }

    // Objective technical warnings
    if (report.integrity.non_finite_count > 0) {
        report.warnings.push_back("Non-finite (NaN/Inf) samples detected.");
    }
    if (report.integrity.sample_clip_count > 0) {
        report.warnings.push_back("Sample-level digital clipping detected.");
    }
    if (report.loudness.true_peak_dbtp > 0.0) {
        report.warnings.push_back("True peak exceeds 0.0 dBTP (inter-sample clipping risk).");
    }
    if (std::abs(report.integrity.dc_offset_left) > 0.005 ||
        std::abs(report.integrity.dc_offset_right) > 0.005) {
        report.warnings.push_back("Significant DC offset detected.");
    }
    if (report.stereo.correlation < 0.0) {
        report.warnings.push_back("Negative stereo correlation detected (mono compatibility risk).");
    }
    if (report.integrity.silence_ratio > 0.95) {
        report.warnings.push_back("Audio is mostly silent.");
    }

    if (metadata.duration_seconds < 3.0) {
        report.reliability_notes.push_back(
            "Track duration under 3 seconds: short-term LUFS and LRA are approximate.");
    }

    return mastercraft::common::Result<AnalysisReport>::ok(std::move(report));
}

mastercraft::common::Result<AnalysisReport> DspAnalyzer::analyze_file(
    mastercraft::audio::AudioImporter& importer,
    const std::filesystem::path& path,
    std::string processing_context) {
    auto meta_res = importer.inspect(path);
    if (meta_res.is_err()) {
        return mastercraft::common::Result<AnalysisReport>::err(
            meta_res.error().code, meta_res.error().message);
    }

    auto reader = importer.create_reader(path);
    if (!reader) {
        return mastercraft::common::Result<AnalysisReport>::err(
            "DSP_READ_FAILED", "Failed to create audio reader for: " + path.string());
    }

    const int num_ch = static_cast<int>(reader->numChannels);
    const int total_samples = static_cast<int>(reader->lengthInSamples);
    juce::AudioBuffer<float> buffer(num_ch, total_samples);
    if (!reader->read(&buffer, 0, total_samples, 0, true, true)) {
        return mastercraft::common::Result<AnalysisReport>::err(
            "DSP_READ_ERROR", "Failed to read audio samples from: " + path.string());
    }

    return analyze_buffer(buffer, meta_res.value(), std::move(processing_context));
}

}  // namespace mastercraft::dsp
