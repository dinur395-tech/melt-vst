#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <algorithm>
#include <cmath>

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout
MeltAudioProcessor::createParameterLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> params;

    auto pct = [] (const char* id, const char* name, float def)
    {
        return std::make_unique<AudioParameterFloat> (
            ParameterID { id, 1 }, name,
            NormalisableRange<float> (0.0f, 1.0f, 0.001f), def,
            AudioParameterFloatAttributes().withLabel ("%")
                .withStringFromValueFunction ([] (float v, int) {
                    return String (roundToInt (v * 100.0f)) + " %";
                }));
    };

    params.push_back (pct ("stretch", "STRETCH", 0.30f));
    params.push_back (pct ("smear",   "SMEAR",   0.40f));
    params.push_back (std::make_unique<AudioParameterFloat> (
        ParameterID { "pitch", 1 }, "PITCH",
        NormalisableRange<float> (-12.0f, 12.0f, 0.01f), 0.0f,
        AudioParameterFloatAttributes().withLabel ("st")
            .withStringFromValueFunction ([] (float v, int) {
                return (v > 0.0f ? "+" : "") + String (v, 1) + " st";
            })));
    params.push_back (pct ("chaos", "CHAOS", 0.15f));
    params.push_back (pct ("mix",   "MIX",   0.60f));
    params.push_back (std::make_unique<AudioParameterBool> (
        ParameterID { "freeze", 1 }, "FREEZE", false));
    params.push_back (std::make_unique<AudioParameterBool> (
        ParameterID { "reverse", 1 }, "REVERSE", false));

    return { params.begin(), params.end() };
}

MeltAudioProcessor::MeltAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "MELT", createParameterLayout())
{
    stretchParam = apvts.getRawParameterValue ("stretch");
    smearParam   = apvts.getRawParameterValue ("smear");
    pitchParam   = apvts.getRawParameterValue ("pitch");
    chaosParam   = apvts.getRawParameterValue ("chaos");
    mixParam     = apvts.getRawParameterValue ("mix");
    freezeParam  = apvts.getRawParameterValue ("freeze");
    reverseParam = apvts.getRawParameterValue ("reverse");

    // Preallocate the capture buffer now (at a generous rate) so the plugin
    // is safe even if the host calls processBlock before prepareToPlay.
    captureSize = (int) (192000.0 * captureSeconds);
    capture.setSize (2, captureSize);
    capture.clear();
}

//==============================================================================
bool MeltAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& in  = layouts.getMainInputChannelSet();
    const auto& out = layouts.getMainOutputChannelSet();
    return (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo())
        && out == juce::AudioChannelSet::stereo();
}

void MeltAudioProcessor::prepareToPlay (double sampleRate, int)
{
    currentSampleRate = sampleRate;
    captureSize = (int) (sampleRate * captureSeconds);
    capture.setSize (2, captureSize);
    capture.clear();
    for (auto& g : grains) g.active = false;
    writePos = 0.0;
    cloudPos = 0.0;
    primed = false;
    samplesToNextGrain = 0.0;
}

//==============================================================================
float MeltAudioProcessor::readCapture (int channel, double absolutePos) const
{
    if (captureSize <= 0)
        return 0.0f;

    // Wrap into the circular buffer (positions before the stream start read
    // the cleared buffer, which is silence).
    double pos = std::fmod (absolutePos, (double) captureSize);
    if (pos < 0.0)
        pos += captureSize;

    const int i0 = (int) pos;
    const int i1 = (i0 + 1) % captureSize;
    const float frac = (float) (pos - i0);
    const float* data = capture.getReadPointer (channel);
    return data[i0] + (data[i1] - data[i0]) * frac;
}

void MeltAudioProcessor::spawnGrain (float smear, float pitchSemitones,
                                     float chaos, bool reverseAll)
{
    Grain* slot = nullptr;
    for (auto& g : grains)
        if (! g.active) { slot = &g; break; }
    if (slot == nullptr)
        return; // pool exhausted; density settings keep this rare

    const double sr = currentSampleRate;

    // Grain length: 40 ms (tight) .. 450 ms (fully smeared), chaos wobbles it.
    float lenSec = 0.04f + smear * 0.41f;
    lenSec *= 1.0f + chaos * (rng.nextFloat() * 0.8f - 0.4f);
    slot->length = juce::jmax (64, (int) (lenSec * sr));
    slot->age = 0;

    // Position: around the cloud centre, sprayed by smear + chaos.
    const double spray = (smear * 0.15 + chaos * 0.60) * sr; // up to ~0.75 s
    double pos = cloudPos + (rng.nextDouble() * 2.0 - 1.0) * spray;

    // Pitch (plus chaos detune) and direction.
    const float detune = chaos * (rng.nextFloat() * 14.0f - 7.0f); // ±7 st max
    double rate = std::pow (2.0, (pitchSemitones + detune) / 12.0);
    const bool reversed = reverseAll || (rng.nextFloat() < chaos * 0.45f);
    if (reversed)
        rate = -rate;
    slot->rate = rate;

    // Keep the whole grain inside already-captured audio: forward grains
    // must not run past the write head, reverse grains start ahead of
    // their end point.
    const double grainSpan = std::abs (rate) * slot->length;
    const double latestStart = writePos - sr * 0.02 - (rate > 0.0 ? grainSpan : 0.0);
    const double earliestStart = writePos - captureSize + sr * 0.05
                               + (rate < 0.0 ? grainSpan : 0.0);
    pos = juce::jlimit (earliestStart, juce::jmax (earliestStart, latestStart), pos);
    slot->readPos = pos;

    // Amplitude: normalise by expected overlap so SMEAR doesn't just get
    // louder. Density mirrors the scheduler in processBlock.
    const float density = 8.0f + smear * 52.0f;              // grains / second
    const float overlap = juce::jmax (1.0f, density * lenSec);
    const float amp = 1.6f / std::sqrt (overlap);

    // Stereo scatter grows with chaos.
    const float pan = (rng.nextFloat() * 2.0f - 1.0f) * (0.25f + chaos * 0.75f);
    const float angle = (pan * 0.5f + 0.5f) * juce::MathConstants<float>::halfPi;
    slot->gainL = amp * std::cos (angle);
    slot->gainR = amp * std::sin (angle);

    slot->active = true;
}

//==============================================================================
void MeltAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                       juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numIn  = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    if (numSamples == 0 || captureSize <= 0)
        return;

    const bool freeze  = freezeParam->load()  > 0.5f;
    const bool reverse = reverseParam->load() > 0.5f;

    if (! primed)
    {
        // Start the cloud a little behind the write head.
        cloudPos = writePos - currentSampleRate * 0.25;
        primed = true;
    }

    const float* inL = numIn > 0 ? buffer.getReadPointer (0) : nullptr;
    const float* inR = numIn > 1 ? buffer.getReadPointer (1) : inL;
    float* outL = numOut > 0 ? buffer.getWritePointer (0) : nullptr;
    float* outR = numOut > 1 ? buffer.getWritePointer (1) : nullptr;

    // One-pole smoothing coefficient (~30 ms) for the macros.
    const float smoothCoef = 1.0f - std::exp (-1.0f / (0.03f * (float) currentSampleRate));

    float inPeak = 0.0f, outPeak = 0.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        const float dryL = inL != nullptr ? inL[i] : 0.0f;
        const float dryR = inR != nullptr ? inR[i] : 0.0f;
        inPeak = juce::jmax (inPeak, std::abs (dryL), std::abs (dryR));

        // Capture (unless frozen).
        if (! freeze)
        {
            const int idx = (int) std::fmod (writePos, (double) captureSize);
            capture.setSample (0, idx, dryL);
            capture.setSample (1, idx, dryR);
            writePos += 1.0;
        }

        // Smooth macros.
        smoothStretch += smoothCoef * (stretchParam->load() - smoothStretch);
        smoothSmear   += smoothCoef * (smearParam->load()   - smoothSmear);
        smoothPitch   += smoothCoef * (pitchParam->load()   - smoothPitch);
        smoothChaos   += smoothCoef * (chaosParam->load()   - smoothChaos);
        smoothMix     += smoothCoef * (mixParam->load()     - smoothMix);

        // Cloud movement: STRETCH 0 = realtime, 1 = ~10x slower.
        const double cloudRate = 1.0 / (1.0 + smoothStretch * 9.0);
        cloudPos += cloudRate;

        // Keep the cloud inside the captured window. When the lag grows
        // past the buffer (heavy stretch) or the cloud catches the write
        // head, jump it back — the grain spray masks the jump.
        const double lag = writePos - cloudPos;
        const double minLag = currentSampleRate * 0.10;
        const double maxLag = captureSize - currentSampleRate * 0.60;
        if (lag > maxLag)
            cloudPos = writePos - currentSampleRate * 0.35;
        else if (lag < minLag)
            cloudPos = writePos - juce::jmin (maxLag, currentSampleRate * 1.5);

        // Grain scheduler.
        const float density = 8.0f + smoothSmear * 52.0f; // grains / second
        samplesToNextGrain -= 1.0;
        if (samplesToNextGrain <= 0.0)
        {
            spawnGrain (smoothSmear, smoothPitch, smoothChaos, reverse);
            const double interval = currentSampleRate / density;
            // Jitter the interval so grains don't comb-filter.
            samplesToNextGrain = interval * (0.6 + rng.nextDouble() * 0.8);
        }

        // Sum the grain cloud.
        float wetL = 0.0f, wetR = 0.0f;
        for (auto& g : grains)
        {
            if (! g.active)
                continue;

            const float phase = (float) g.age / (float) g.length;
            const float window = 0.5f - 0.5f * std::cos (
                juce::MathConstants<float>::twoPi * phase); // Hann

            wetL += readCapture (0, g.readPos) * window * g.gainL;
            wetR += readCapture (1, g.readPos) * window * g.gainR;

            g.readPos += g.rate;
            if (++g.age >= g.length)
                g.active = false;
        }

        // Equal-power dry/wet, then a soft limiter.
        const float mixAngle = smoothMix * juce::MathConstants<float>::halfPi;
        const float dryGain = std::cos (mixAngle);
        const float wetGain = std::sin (mixAngle);
        const float yL = std::tanh (dryL * dryGain + wetL * wetGain);
        const float yR = std::tanh (dryR * dryGain + wetR * wetGain);

        if (outL != nullptr) outL[i] = yL;
        if (outR != nullptr) outR[i] = yR;
        outPeak = juce::jmax (outPeak, std::abs (yL), std::abs (yR));
    }

    for (int ch = 2; ch < numOut; ++ch)
        buffer.clear (ch, 0, numSamples);

    inputPeak.store (inPeak);
    outputPeak.store (outPeak);
}

//==============================================================================
struct PresetDef
{
    const char* name;
    float stretch, smear, pitch, chaos, mix;
    bool freeze, reverse;
};

static const PresetDef presetDefs[] = {
    // name              stretch smear pitch chaos mix   freeze reverse
    { "Dark Melt",       0.55f,  0.65f, -5.0f, 0.20f, 0.70f, false, false },
    { "Frozen Void",     0.85f,  0.90f, -12.0f, 0.35f, 0.85f, true,  false },
    { "Reverse Portal",  0.45f,  0.55f,  0.0f, 0.25f, 0.65f, false, true  },
    { "Chaos Grain",     0.35f,  0.50f,  3.0f, 0.95f, 0.70f, false, false },
    { "Half Melt",       0.65f,  0.45f, -12.0f, 0.10f, 0.60f, false, false },
    { "Rage Stretch",    0.75f,  0.35f,  7.0f, 0.55f, 0.75f, false, false },
};

const char* const* MeltAudioProcessor::getPresetNames (int& count)
{
    static const char* names[] = { "Dark Melt", "Frozen Void", "Reverse Portal",
                                   "Chaos Grain", "Half Melt", "Rage Stretch" };
    count = (int) (sizeof (names) / sizeof (names[0]));
    return names;
}

static void setParam (juce::AudioProcessorValueTreeState& apvts,
                      const char* id, float plainValue)
{
    if (auto* p = apvts.getParameter (id))
        p->setValueNotifyingHost (p->convertTo0to1 (plainValue));
}

void MeltAudioProcessor::applyPreset (int index)
{
    if (index < 0 || index >= (int) (sizeof (presetDefs) / sizeof (presetDefs[0])))
        return;
    const auto& p = presetDefs[index];
    setParam (apvts, "stretch", p.stretch);
    setParam (apvts, "smear",   p.smear);
    setParam (apvts, "pitch",   p.pitch);
    setParam (apvts, "chaos",   p.chaos);
    setParam (apvts, "mix",     p.mix);
    setParam (apvts, "freeze",  p.freeze  ? 1.0f : 0.0f);
    setParam (apvts, "reverse", p.reverse ? 1.0f : 0.0f);
}

void MeltAudioProcessor::randomize()
{
    juce::Random r;
    setParam (apvts, "stretch", 0.15f + r.nextFloat() * 0.80f);
    setParam (apvts, "smear",   0.20f + r.nextFloat() * 0.75f);
    // Musical pitch choices instead of any random value.
    static const float pitches[] = { -12.0f, -7.0f, -5.0f, 0.0f, 0.0f, 3.0f, 5.0f, 7.0f, 12.0f };
    setParam (apvts, "pitch", pitches[r.nextInt ((int) (sizeof (pitches) / sizeof (pitches[0])))]);
    setParam (apvts, "chaos", r.nextFloat() * 0.85f);
    setParam (apvts, "mix",   0.45f + r.nextFloat() * 0.45f);
    setParam (apvts, "reverse", r.nextFloat() < 0.3f ? 1.0f : 0.0f);
    // FREEZE is left as-is: randomizing into a frozen buffer surprises.
}

//==============================================================================
juce::AudioProcessorEditor* MeltAudioProcessor::createEditor()
{
    return new MeltAudioProcessorEditor (*this);
}

void MeltAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void MeltAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MeltAudioProcessor();
}
