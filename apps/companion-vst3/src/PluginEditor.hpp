#pragma once

#include "PluginProcessor.hpp"
#include <juce_gui_extra/juce_gui_extra.h>

class MastercraftCompanionEditor final : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit MastercraftCompanionEditor(MastercraftCompanionProcessor& p);
    ~MastercraftCompanionEditor() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void timerCallback() override;

    MastercraftCompanionProcessor& processor_;
    juce::Label titleLabel_;
    juce::Label meterLabel_;
    juce::TextButton sendButton_{"Send Summary to Studio"};
    juce::Label statusLabel_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MastercraftCompanionEditor)
};
