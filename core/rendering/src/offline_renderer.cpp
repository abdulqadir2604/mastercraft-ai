#include "mastercraft/rendering/offline_renderer.hpp"

#include <juce_audio_formats/juce_audio_formats.h>
#include <algorithm>
#include <cmath>
#include <memory>
#include <random>

namespace mastercraft::rendering {

namespace {

std::unique_ptr<juce::AudioFormat> make_format(const std::string& fmt) {
    if (fmt == "aiff") return std::make_unique<juce::AiffAudioFormat>();
    if (fmt == "flac") return std::make_unique<juce::FlacAudioFormat>();
    return std::make_unique<juce::WavAudioFormat>();
}

}  // namespace

mastercraft::common::Result<RenderReport> OfflineRenderer::render(
    mastercraft::audio::AudioImporter& importer,
    const std::filesystem::path& source_path,
    mastercraft::mastering::MasteringChain& chain,
    const RenderSettings& settings,
    std::atomic<bool>* cancel_flag,
    std::function<void(double progress)> on_progress) {
    if (settings.output_path.empty()) {
        return mastercraft::common::Result<RenderReport>::err(
            "RENDER_INVALID_PATH", "Output path cannot be empty.");
    }
    if (std::filesystem::exists(source_path) &&
        std::filesystem::weakly_canonical(source_path) ==
            std::filesystem::weakly_canonical(settings.output_path)) {
        return mastercraft::common::Result<RenderReport>::err(
            "RENDER_SOURCE_OVERWRITE", "Output path cannot overwrite the original source audio.");
    }

    auto reader = importer.create_reader(source_path);
    if (!reader) {
        return mastercraft::common::Result<RenderReport>::err(
            "RENDER_READ_FAILED", "Could not open source audio: " + source_path.string());
    }

    if (settings.output_path.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(settings.output_path.parent_path(), ec);
        if (ec) {
            return mastercraft::common::Result<RenderReport>::err(
                "RENDER_DIR_ERROR", "Failed to create output directory: " + ec.message());
        }
    }

    const std::filesystem::path temp_path = settings.output_path.string() + ".tmp";
    std::filesystem::remove(temp_path);

    auto format = make_format(settings.format);
    auto stream = std::make_unique<juce::FileOutputStream>(juce::File(temp_path.string()));
    if (!stream->openedOk()) {
        return mastercraft::common::Result<RenderReport>::err(
            "RENDER_OPEN_OUTPUT_FAILED", "Failed to open temporary output file: " + temp_path.string());
    }

    const int bits = (settings.bit_depth == 16 || settings.bit_depth == 24 || settings.bit_depth == 32)
                         ? settings.bit_depth
                         : 24;
    std::unique_ptr<juce::AudioFormatWriter> writer(
        format->createWriterFor(stream.get(), reader->sampleRate, reader->numChannels, bits, {}, 0));
    if (!writer) {
        std::filesystem::remove(temp_path);
        return mastercraft::common::Result<RenderReport>::err(
            "RENDER_WRITER_FAILED", "Failed to create audio writer for format: " + settings.format);
    }
    stream.release();  // writer owns stream

    constexpr int kBlockSize = 1024;
    chain.prepare(reader->sampleRate, kBlockSize);

    const int num_ch = static_cast<int>(reader->numChannels);
    const int64_t total_samples = static_cast<int64_t>(reader->lengthInSamples);
    juce::AudioBuffer<float> buffer(num_ch, kBlockSize);

    std::mt19937 rng(42);
    std::uniform_real_distribution<float> uni(-0.5f, 0.5f);
    const float dither_lsb = (bits == 16) ? (1.0f / 32768.0f) : 0.0f;

    int64_t pos = 0;
    while (pos < total_samples) {
        if (cancel_flag && cancel_flag->load()) {
            writer.reset();
            std::filesystem::remove(temp_path);
            return mastercraft::common::Result<RenderReport>::err(
                "RENDER_CANCELLED", "Offline render cancelled by user.");
        }

        const int to_read = static_cast<int>(std::min<int64_t>(kBlockSize, total_samples - pos));
        buffer.clear();
        if (!reader->read(&buffer, 0, to_read, pos, true, true)) {
            writer.reset();
            std::filesystem::remove(temp_path);
            return mastercraft::common::Result<RenderReport>::err(
                "RENDER_READ_ERROR", "Error reading source samples during offline render.");
        }

        juce::AudioBuffer<float> active_view(buffer.getArrayOfWritePointers(), num_ch, 0, to_read);
        chain.process_block(active_view);

        if (settings.enable_tpdf_dither && bits == 16) {
            for (int ch = 0; ch < num_ch; ++ch) {
                float* data = active_view.getWritePointer(ch);
                for (int i = 0; i < to_read; ++i) {
                    const float tpdf = (uni(rng) + uni(rng)) * dither_lsb;
                    data[i] = std::clamp(data[i] + tpdf, -1.0f, 1.0f);
                }
            }
        }

        if (!writer->writeFromAudioSampleBuffer(active_view, 0, to_read)) {
            writer.reset();
            std::filesystem::remove(temp_path);
            return mastercraft::common::Result<RenderReport>::err(
                "RENDER_WRITE_ERROR", "Error writing rendered audio samples.");
        }

        pos += to_read;
        if (on_progress && total_samples > 0) {
            on_progress(static_cast<double>(pos) / static_cast<double>(total_samples));
        }
    }

    writer.reset();

    std::error_code ec;
    std::filesystem::rename(temp_path, settings.output_path, ec);
    if (ec) {
        std::filesystem::remove(temp_path);
        return mastercraft::common::Result<RenderReport>::err(
            "RENDER_FINALIZE_ERROR", "Failed to finalize output file: " + ec.message());
    }

    RenderReport report;
    report.output_path = settings.output_path;
    report.samples_rendered = pos;
    report.duration_seconds = static_cast<double>(pos) / reader->sampleRate;

    if (settings.verify_post_render) {
        mastercraft::dsp::DspAnalyzer analyzer;
        auto qc = analyzer.analyze_file(importer, settings.output_path, "post_render_verification");
        if (qc.is_err()) {
            return mastercraft::common::Result<RenderReport>::err(qc.error().code, qc.error().message);
        }
        report.post_render_analysis = std::move(qc.value());
        report.passed_ceiling_check =
            (report.post_render_analysis.loudness.true_peak_dbtp <= settings.true_peak_ceiling_dbtp + 0.1);
    }

    return mastercraft::common::Result<RenderReport>::ok(std::move(report));
}

}  // namespace mastercraft::rendering
