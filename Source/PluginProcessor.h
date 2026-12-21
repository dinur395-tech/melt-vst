#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>

//==============================================================================
// MELT — granular loop melter (Portal-style).
//
// Audio is captured into a preallocated circular buffer. A cloud of short
// Hann-windowed grains is sprayed around a slowly-moving read position:
//   STRETCH  how slowly that position moves (time-stretch amount)
//   SMEAR    grain length + density (how melted / diffuse it sounds)
//   PITCH    grain playback rate, -12..+12 semitones
//   CHAOS    random spray, detune, reverse grains and stereo scatter
//   MIX      dry / wet
//   FREEZE   stop capturing; the cloud keeps playing from the frozen buffer
//   REVERSE  every grain plays backwards
//
// No allocations happen in processBlock: the capture buffer and the grain
// pool are allocated up front (constructor / prepareToPlay).
class MeltAudioProcessor final : public juce::AudioProcessor
{
public:
    MeltAudioProcessor();
    ~MeltAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "MELT"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // Presets / randomize, called from the editor (message thread).
    void applyPreset (int index);
    void randomize();
    static const char* const* getPresetNames (int& count);

    juce::AudioProcessorValueTreeState apvts;

    // Peak levels for the editor meters.
    std::atomic<float> inputPeak  { 0.0f };
    std::atomic<float> outputPeak { 0.0f };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    struct Grain
    {
        bool   active  = false;
        int    age     = 0;      // samples since spawn
        int    length  = 0;      // total length in samples
        double readPos = 0.0;    // absolute position in capture stream
        double rate    = 1.0;    // signed playback rate (pitch / reverse)
        float  gainL   = 0.0f;
        float  gainR   = 0.0f;
    };

    static constexpr int    maxGrains      = 128;
    static constexpr double captureSeconds = 8.0;

    float readCapture (int channel, double absolutePos) const;
    void  spawnGrain (float smear, float pitchSemitones, float chaos, bool reverseAll);

    // Capture buffer (stereo, circular). writePos is an ever-growing
    // absolute sample counter; the buffer index is writePos % size.
    juce::AudioBuffer<float> capture;
    int    captureSize = 0;
    double writePos    = 0.0;   // next sample to write (absolute)
    double cloudPos    = 0.0;   // centre of the grain cloud (absolute)
    bool   primed      = false; // cloudPos initialised after prepare

    std::array<Grain, maxGrains> grains {};
    double samplesToNextGrain = 0.0;
    juce::Random rng;

    double currentSampleRate = 44100.0;

    // Smoothed macro values (per-sample one-pole in processBlock).
    float smoothStretch = 0.3f, smoothSmear = 0.4f, smoothPitch = 0.0f,
          smoothChaos = 0.15f, smoothMix = 0.6f;

    std::atomic<float>* stretchParam = nullptr;
    std::atomic<float>* smearParam   = nullptr;
    std::atomic<float>* pitchParam   = nullptr;
    std::atomic<float>* chaosParam   = nullptr;
    std::atomic<float>* mixParam     = nullptr;
    std::atomic<float>* freezeParam  = nullptr;
    std::atomic<float>* reverseParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MeltAudioProcessor)
};
