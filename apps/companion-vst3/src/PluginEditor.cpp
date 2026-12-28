#include "PluginEditor.hpp"

#include <iomanip>
#include <sstream>

MastercraftCompanionEditor::MastercraftCompanionEditor(MastercraftCompanionProcessor& p)
    : AudioProcessorEditor(&p), processor_(p) {
    titleLabel_.setText("MASTERCRAFT Companion VST3", juce::dontSendNotification);
    titleLabel_.setFont(juce::FontOptions(18.0f, juce::Font::bold));
    titleLabel_.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(titleLabel_);

    meterLabel_.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(meterLabel_);

    sendButton_.onClick = [this] {
        const bool ok = processor_.send_summary_to_studio();
        statusLabel_.setText(ok ? "Summary sent to MASTERCRAFT Studio."
                                : "MASTERCRAFT Studio IPC server not running.",
                             juce::dontSendNotification);
    };
    addAndMakeVisible(sendButton_);

    statusLabel_.setText("Ready (DAW pass-through active)", juce::dontSendNotification);
    statusLabel_.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(statusLabel_);

    setSize(380, 220);
    startTimerHz(15);
}

MastercraftCompanionEditor::~MastercraftCompanionEditor() {
    stopTimer();
}

void MastercraftCompanionEditor::paint(juce::Graphics& g) {
    g.fillAll(juce::Colour(0xff14161a));
}

void MastercraftCompanionEditor::resized() {
    auto area = getLocalBounds().reduced(16);
    titleLabel_.setBounds(area.removeFromTop(32));
    area.removeFromTop(8);
    meterLabel_.setBounds(area.removeFromTop(64));
    area.removeFromTop(8);
    sendButton_.setBounds(area.removeFromTop(34).reduced(24, 0));
    area.removeFromTop(8);
    statusLabel_.setBounds(area.removeFromTop(24));
}

void MastercraftCompanionEditor::timerCallback() {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(1)
        << "Peak: " << processor_.peak_dbfs() << " dBFS  |  "
        << "RMS: " << processor_.rms_dbfs() << " dBFS\n"
        << std::setprecision(2)
        << "Stereo Correlation: " << processor_.correlation();
    meterLabel_.setText(oss.str(), juce::dontSendNotification);
}
