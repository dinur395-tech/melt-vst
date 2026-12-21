#include "PluginEditor.h"

#include <cmath>

// Lava palette: near-black background, molten red -> orange accents.
namespace MeltColours
{
    const juce::Colour backgroundTop    { 0xff160607 };
    const juce::Colour backgroundBottom { 0xff050203 };
    const juce::Colour panel            { 0xff1d0a0b };
    const juce::Colour panelEdge        { 0xff4a1618 };
    const juce::Colour lavaRed          { 0xffff2d3c };
    const juce::Colour lavaOrange       { 0xffff7a1a };
    const juce::Colour lavaYellow       { 0xffffc24d };
    const juce::Colour text             { 0xfff5e9e4 };
    const juce::Colour textDim          { 0xffb08d84 };
}

//==============================================================================
juce::Point<float> MeltXYPad::valueToPoint (float stretch, float smear) const
{
    auto b = getLocalBounds().toFloat().reduced (18.0f);
    return { b.getX() + stretch * b.getWidth(),
             b.getBottom() - smear * b.getHeight() };
}

void MeltXYPad::setFromMouse (const juce::MouseEvent& e)
{
    auto b = getLocalBounds().toFloat().reduced (18.0f);
    const float stretch = juce::jlimit (0.0f, 1.0f,
        (e.position.x - b.getX()) / juce::jmax (1.0f, b.getWidth()));
    const float smear = juce::jlimit (0.0f, 1.0f,
        1.0f - (e.position.y - b.getY()) / juce::jmax (1.0f, b.getHeight()));

    if (auto* p = processor.apvts.getParameter ("stretch"))
        p->setValueNotifyingHost (p->convertTo0to1 (stretch));
    if (auto* p = processor.apvts.getParameter ("smear"))
        p->setValueNotifyingHost (p->convertTo0to1 (smear));
    repaint();
}

void MeltXYPad::paint (juce::Graphics& g)
{
    using namespace MeltColours;
    auto bounds = getLocalBounds().toFloat();

    // Panel with a lava glow rising from the bottom.
    g.setGradientFill (juce::ColourGradient (panel.brighter (0.25f), bounds.getCentreX(), bounds.getY(),
                                             juce::Colour (0xff2b0d06), bounds.getCentreX(), bounds.getBottom(), false));
    g.fillRoundedRectangle (bounds, 14.0f);
    g.setColour (panelEdge);
    g.drawRoundedRectangle (bounds.reduced (0.75f), 14.0f, 1.5f);

    auto inner = bounds.reduced (18.0f);

    // Grid.
    g.setColour (lavaRed.withAlpha (0.10f));
    for (int i = 1; i < 4; ++i)
    {
        const float x = inner.getX() + inner.getWidth()  * (float) i / 4.0f;
        const float y = inner.getY() + inner.getHeight() * (float) i / 4.0f;
        g.drawVerticalLine   ((int) x, inner.getY(), inner.getBottom());
        g.drawHorizontalLine ((int) y, inner.getX(), inner.getRight());
    }

    const float stretch = processor.apvts.getRawParameterValue ("stretch")->load();
    const float smear   = processor.apvts.getRawParameterValue ("smear")->load();
    const auto dot = valueToPoint (stretch, smear);

    // Deterministic grain particles drifting around the dot; more smear =
    // wider, brighter cloud.
    juce::Random rng (12345);
    const float spread = 26.0f + smear * 130.0f;
    for (int i = 0; i < 90; ++i)
    {
        const float a = rng.nextFloat() * juce::MathConstants<float>::twoPi;
        const float r = std::pow (rng.nextFloat(), 1.6f) * spread;
        const float px = dot.x + std::cos (a) * r * 1.5f;
        const float py = dot.y + std::sin (a) * r * 0.8f;
        if (! inner.contains (px, py))
            continue;
        const float alpha = 0.10f + 0.55f * (1.0f - r / spread);
        g.setColour ((i % 3 == 0 ? lavaYellow : lavaOrange).withAlpha (alpha));
        const float s = 1.5f + rng.nextFloat() * 3.0f;
        g.fillEllipse (px - s * 0.5f, py - s * 0.5f, s, s);
    }

    // Crosshair lines.
    g.setColour (lavaOrange.withAlpha (0.35f));
    g.drawVerticalLine   ((int) dot.x, inner.getY(), inner.getBottom());
    g.drawHorizontalLine ((int) dot.y, inner.getX(), inner.getRight());

    // The molten dot: layered glow.
    for (int i = 4; i >= 1; --i)
    {
        const float r = 7.0f + (float) i * 7.0f;
        g.setColour (lavaRed.withAlpha (0.10f));
        g.fillEllipse (dot.x - r, dot.y - r, r * 2.0f, r * 2.0f);
    }
    g.setGradientFill (juce::ColourGradient (lavaYellow, dot.x - 6.0f, dot.y - 6.0f,
                                             lavaRed,    dot.x + 8.0f, dot.y + 8.0f, false));
    g.fillEllipse (dot.x - 9.0f, dot.y - 9.0f, 18.0f, 18.0f);
    g.setColour (juce::Colours::white.withAlpha (0.85f));
    g.fillEllipse (dot.x - 2.5f, dot.y - 2.5f, 5.0f, 5.0f);

    // Axis labels.
    g.setColour (textDim);
    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    g.drawText ("STRETCH >", (int) inner.getX(), (int) inner.getBottom() - 16,
                (int) inner.getWidth(), 14, juce::Justification::centredRight);
    g.drawText ("SMEAR ^", (int) inner.getX() + 2, (int) inner.getY() + 2,
                90, 14, juce::Justification::topLeft);
}

//==============================================================================
MeltAudioProcessorEditor::MeltAudioProcessorEditor (MeltAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p), xyPad (p)
{
    using namespace MeltColours;
    addAndMakeVisible (xyPad);

    styleKnob (stretchKnob, stretchLabel, "STRETCH");
    styleKnob (smearKnob,   smearLabel,   "SMEAR");
    styleKnob (pitchKnob,   pitchLabel,   "PITCH");
    styleKnob (chaosKnob,   chaosLabel,   "CHAOS");
    styleKnob (mixKnob,     mixLabel,     "MIX");

    auto& apvts = processor.apvts;
    stretchAtt = std::make_unique<SliderAttachment> (apvts, "stretch", stretchKnob);
    smearAtt   = std::make_unique<SliderAttachment> (apvts, "smear",   smearKnob);
    pitchAtt   = std::make_unique<SliderAttachment> (apvts, "pitch",   pitchKnob);
    chaosAtt   = std::make_unique<SliderAttachment> (apvts, "chaos",   chaosKnob);
    mixAtt     = std::make_unique<SliderAttachment> (apvts, "mix",     mixKnob);

    styleToggle (freezeButton);
    styleToggle (reverseButton);
    freezeButton.setClickingTogglesState (true);
    reverseButton.setClickingTogglesState (true);
    freezeAtt  = std::make_unique<ButtonAttachment> (apvts, "freeze",  freezeButton);
    reverseAtt = std::make_unique<ButtonAttachment> (apvts, "reverse", reverseButton);

    styleToggle (randomButton);
    randomButton.onClick = [this]
    {
        processor.randomize();
        presetLabel.setText ("Random", juce::dontSendNotification);
    };

    int presetCount = 0;
    const char* const* names = MeltAudioProcessor::getPresetNames (presetCount);
    for (int i = 0; i < presetCount; ++i)
    {
        auto* b = presetButtons.add (new juce::TextButton (names[i]));
        styleToggle (*b);
        b->onClick = [this, i, names]
        {
            processor.applyPreset (i);
            presetLabel.setText (names[i], juce::dontSendNotification);
        };
        addAndMakeVisible (b);
    }

    presetLabel.setText ("Dark Melt", juce::dontSendNotification);
    presetLabel.setJustificationType (juce::Justification::centred);
    presetLabel.setColour (juce::Label::textColourId, lavaOrange);
    presetLabel.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    addAndMakeVisible (presetLabel);

    setSize (960, 700);
    startTimerHz (20);
}

void MeltAudioProcessorEditor::styleKnob (juce::Slider& s, juce::Label& l,
                                          const juce::String& name)
{
    using namespace MeltColours;
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 84, 20);
    s.setColour (juce::Slider::rotarySliderFillColourId, lavaOrange);
    s.setColour (juce::Slider::rotarySliderOutlineColourId, panelEdge);
    s.setColour (juce::Slider::thumbColourId, lavaYellow);
    s.setColour (juce::Slider::textBoxTextColourId, text);
    s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    addAndMakeVisible (s);

    l.setText (name, juce::dontSendNotification);
    l.setJustificationType (juce::Justification::centred);
    l.setColour (juce::Label::textColourId, textDim);
    l.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    addAndMakeVisible (l);
}

void MeltAudioProcessorEditor::styleToggle (juce::TextButton& b)
{
    using namespace MeltColours;
    b.setColour (juce::TextButton::buttonColourId, panel);
    b.setColour (juce::TextButton::buttonOnColourId, lavaRed);
    b.setColour (juce::TextButton::textColourOffId, text);
    b.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    addAndMakeVisible (b);
}

//==============================================================================
void MeltAudioProcessorEditor::paint (juce::Graphics& g)
{
    using namespace MeltColours;
    auto bounds = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (backgroundTop, bounds.getCentreX(), 0.0f,
                                             backgroundBottom, bounds.getCentreX(), bounds.getBottom(), false));
    g.fillAll();

    // Title, letterspaced, molten gradient. No subtitle.
    g.setFont (juce::FontOptions (44.0f, juce::Font::bold));
    g.setGradientFill (juce::ColourGradient (lavaYellow, 330.0f, 18.0f,
                                             lavaRed,    630.0f, 62.0f, false));
    g.drawText ("M E L T", 0, 14, getWidth(), 52, juce::Justification::centred);

    // Level meters (IN / OUT) top-right.
    auto m = metersArea.toFloat();
    const float inDb  = juce::Decibels::gainToDecibels (processor.inputPeak.load(),  -60.0f);
    const float outDb = juce::Decibels::gainToDecibels (processor.outputPeak.load(), -60.0f);
    auto drawMeter = [&] (float y, float db, const char* label)
    {
        g.setColour (textDim);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (label, (int) m.getX(), (int) y - 2, 34, 14, juce::Justification::centredLeft);
        auto bar = juce::Rectangle<float> (m.getX() + 36.0f, y, m.getWidth() - 36.0f, 9.0f);
        g.setColour (panel);
        g.fillRoundedRectangle (bar, 4.0f);
        const float frac = juce::jlimit (0.0f, 1.0f, (db + 48.0f) / 48.0f);
        if (frac > 0.0f)
        {
            g.setGradientFill (juce::ColourGradient (lavaOrange, bar.getX(), y,
                                                     lavaRed, bar.getRight(), y, false));
            g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * frac), 4.0f);
        }
    };
    drawMeter (m.getY() + 4.0f,  inDb,  "IN");
    drawMeter (m.getY() + 22.0f, outDb, "OUT");
}

void MeltAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (24);
    area.removeFromTop (58); // title

    metersArea = { getWidth() - 244, 16, 220, 40 };

    // Preset label + buttons row at the bottom.
    auto presetRow = area.removeFromBottom (38);
    const int presetW = presetRow.getWidth() / juce::jmax (1, presetButtons.size());
    for (auto* b : presetButtons)
        b->setBounds (presetRow.removeFromLeft (presetW).reduced (4, 2));
    presetLabel.setBounds (area.removeFromBottom (26));

    // Macro knobs row.
    auto knobRow = area.removeFromBottom (138);
    juce::Slider* knobs[] = { &stretchKnob, &smearKnob, &pitchKnob, &chaosKnob, &mixKnob };
    juce::Label* labels[] = { &stretchLabel, &smearLabel, &pitchLabel, &chaosLabel, &mixLabel };
    const int knobW = knobRow.getWidth() / 5;
    for (int i = 0; i < 5; ++i)
    {
        auto cell = knobRow.removeFromLeft (knobW);
        labels[i]->setBounds (cell.removeFromTop (20));
        knobs[i]->setBounds (cell.reduced (14, 0));
    }

    // XY pad centre, toggle buttons on the right.
    auto side = area.removeFromRight (150);
    freezeButton.setBounds  (side.removeFromTop (52).reduced (8, 6));
    reverseButton.setBounds (side.removeFromTop (52).reduced (8, 6));
    randomButton.setBounds  (side.removeFromTop (52).reduced (8, 6));

    xyPad.setBounds (area.reduced (6));
}
