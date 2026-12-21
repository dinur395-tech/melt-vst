#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"

//==============================================================================
// XY pad: X = STRETCH, Y = SMEAR (up = more smear). Dragging writes the
// parameters through the host so automation records it; a timer keeps the
// dot in sync when knobs / presets / automation move the values.
class MeltXYPad final : public juce::Component, private juce::Timer
{
public:
    explicit MeltXYPad (MeltAudioProcessor& p) : processor (p)
    {
        startTimerHz (30);
    }

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override { setFromMouse (e); }
    void mouseDrag (const juce::MouseEvent& e) override { setFromMouse (e); }

private:
    void timerCallback() override { repaint(); }
    void setFromMouse (const juce::MouseEvent& e);
    juce::Point<float> valueToPoint (float stretch, float smear) const;

    MeltAudioProcessor& processor;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MeltXYPad)
};

//==============================================================================
class MeltAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                       private juce::Timer
{
public:
    explicit MeltAudioProcessorEditor (MeltAudioProcessor&);
    ~MeltAudioProcessorEditor() override = default;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override { repaint (metersArea); }
    void styleKnob (juce::Slider& s, juce::Label& l, const juce::String& name);
    void styleToggle (juce::TextButton& b);

    MeltAudioProcessor& processor;

    MeltXYPad xyPad;

    juce::Slider stretchKnob, smearKnob, pitchKnob, chaosKnob, mixKnob;
    juce::Label  stretchLabel, smearLabel, pitchLabel, chaosLabel, mixLabel;

    juce::TextButton freezeButton { "FREEZE" };
    juce::TextButton reverseButton { "REVERSE" };
    juce::TextButton randomButton { "RANDOM" };

    juce::OwnedArray<juce::TextButton> presetButtons;
    juce::Label presetLabel;

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::unique_ptr<SliderAttachment> stretchAtt, smearAtt, pitchAtt, chaosAtt, mixAtt;
    std::unique_ptr<ButtonAttachment> freezeAtt, reverseAtt;

    juce::Rectangle<int> metersArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MeltAudioProcessorEditor)
};
