#pragma once

#include "mastercraft/audio/waveform_summary.hpp"

#include <juce_gui_extra/juce_gui_extra.h>
#include <functional>
#include <optional>

class WaveformView : public juce::Component {
public:
    WaveformView() = default;

    void set_waveform(mastercraft::audio::WaveformSummary summary);
    void clear();
    void set_playhead_normalized(double normalized_pos);

    std::function<void(double normalized_pos)> on_seek;

    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& event) override;
    void mouseDrag(const juce::MouseEvent& event) override;

private:
    void handle_seek_at_x(int x);

    std::optional<mastercraft::audio::WaveformSummary> summary_;
    double playhead_norm_{0.0};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(WaveformView)
};
