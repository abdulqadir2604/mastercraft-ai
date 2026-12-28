#include "WaveformView.hpp"

#include <algorithm>

void WaveformView::set_waveform(mastercraft::audio::WaveformSummary summary) {
    summary_ = std::move(summary);
    playhead_norm_ = 0.0;
    repaint();
}

void WaveformView::clear() {
    summary_.reset();
    playhead_norm_ = 0.0;
    repaint();
}

void WaveformView::set_playhead_normalized(double normalized_pos) {
    const double clamped = std::clamp(normalized_pos, 0.0, 1.0);
    if (std::abs(clamped - playhead_norm_) > 1e-4) {
        playhead_norm_ = clamped;
        repaint();
    }
}

void WaveformView::paint(juce::Graphics& g) {
    const auto bounds = getLocalBounds().toFloat();
    g.setColour(juce::Colour(0xff1a1d24));
    g.fillRoundedRectangle(bounds, 6.0f);
    g.setColour(juce::Colour(0xff2d3340));
    g.drawRoundedRectangle(bounds.reduced(0.5f), 6.0f, 1.0f);

    if (!summary_.has_value() || summary_->channels.empty() || summary_->channels[0].empty()) {
        g.setColour(juce::Colour(0xff7d8590));
        g.setFont(juce::FontOptions(15.0f));
        g.drawText("Import a stereo or mono audio file (WAV, AIFF, FLAC, MP3) to inspect waveform",
                   bounds, juce::Justification::centred);
        return;
    }

    const int num_ch = static_cast<int>(summary_->channels.size());
    const float lane_height = bounds.getHeight() / static_cast<float>(num_ch);

    for (int ch = 0; ch < num_ch; ++ch) {
        const auto lane = bounds.withY(bounds.getY() + lane_height * static_cast<float>(ch))
                                .withHeight(lane_height)
                                .reduced(8.0f, 6.0f);
        const float mid_y = lane.getCentreY();
        const float half_h = lane.getHeight() * 0.45f;

        g.setColour(juce::Colour(0xff2b313c));
        g.drawHorizontalLine(static_cast<int>(mid_y), lane.getX(), lane.getRight());

        const auto& bins = summary_->channels[static_cast<size_t>(ch)];
        const float step_x = lane.getWidth() / static_cast<float>(bins.size());

        g.setColour(juce::Colour(0xff4da3ff));
        for (size_t i = 0; i < bins.size(); ++i) {
            const float x = lane.getX() + static_cast<float>(i) * step_x;
            const float y_top = mid_y - bins[i].max_val * half_h;
            const float y_bot = mid_y - bins[i].min_val * half_h;
            const float bar_h = std::max(1.0f, y_bot - y_top);
            g.fillRect(x, y_top, std::max(1.0f, step_x * 0.85f), bar_h);
        }
    }

    // Draw playhead
    const float px = bounds.getX() + 8.0f +
                     static_cast<float>(playhead_norm_) * (bounds.getWidth() - 16.0f);
    g.setColour(juce::Colour(0xfff59e0b));
    g.drawVerticalLine(static_cast<int>(px), bounds.getY() + 4.0f, bounds.getBottom() - 4.0f);
}

void WaveformView::mouseDown(const juce::MouseEvent& event) {
    handle_seek_at_x(event.x);
}

void WaveformView::mouseDrag(const juce::MouseEvent& event) {
    handle_seek_at_x(event.x);
}

void WaveformView::handle_seek_at_x(int x) {
    if (!summary_.has_value() || !on_seek) return;
    const float usable_w = static_cast<float>(getWidth() - 16);
    if (usable_w <= 0.0f) return;
    const double norm = std::clamp(static_cast<double>(x - 8) / static_cast<double>(usable_w), 0.0, 1.0);
    on_seek(norm);
}
