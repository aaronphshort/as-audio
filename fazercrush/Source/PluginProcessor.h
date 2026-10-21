#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "FazercrushDSP.h"

namespace ids
{
    static constexpr const char* power       = "power";
    static constexpr const char* distOn      = "distOn";
    static constexpr const char* tube        = "tube";
    static constexpr const char* mag        = "mag";
    static constexpr const char* autoGain    = "autoGain";      // shown as "soften"
    static constexpr const char* filterPre   = "filterPre";
    static constexpr const char* spaceMod    = "spaceMod";      // space mode: off = clean, on = mod
    static constexpr const char* filterOn    = "filterOn";
    static constexpr const char* cutoff      = "cutoff";        // DJM-style LP / off / HP
    static constexpr const char* resonance   = "resonance";
    static constexpr const char* compOn      = "compOn";
    static constexpr const char* amount      = "amount";
    static constexpr const char* compMode    = "compMode";      // compress mode: off = smooth, on = punchy
    static constexpr const char* pulseOn     = "pulseOn";
    static constexpr const char* pulseAmt    = "pulseAmount";
    static constexpr const char* pulseRate   = "pulseRate";
    static constexpr const char* reverbOn    = "reverbOn";      // "space"
    static constexpr const char* reverbAmt   = "reverbAmount";
    static constexpr const char* reverbDecay = "reverbDecay";
    static constexpr const char* reverbTone  = "reverbTone";
    static constexpr const char* delayOn     = "delayOn";       // "echo"
    static constexpr const char* delaySlap   = "delaySlap";
    static constexpr const char* delayAmt    = "delayAmount";
    static constexpr const char* delayRate   = "delayRate";
    static constexpr const char* dazeFirst   = "dazeFirst";
    static constexpr const char* inTrim      = "inTrim";
    static constexpr const char* outTrim     = "outTrim";
    static constexpr const char* trimLink    = "trimLink";
    static constexpr const char* width       = "width";
    static constexpr const char* mix         = "mix";
}

class FazercrushProcessor : public juce::AudioProcessor
{
public:
    FazercrushProcessor();
    ~FazercrushProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Fazercrush"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 12.0; }   // space + echo tails

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // Editor window size: saved with the session (per instance), and the last size used is
    // remembered for new instances in ~/Library/Application Support/AS.AUDIO/Fazercrush.settings.
    int  getSavedEditorWidth() const;
    void rememberEditorWidth (int width);        // session state only (cheap, called on resize)
    void saveEditorWidthForNewInstances (int width);   // writes the settings file (on close)

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    std::atomic<float> outputLevel { 0.0f }, gainReduction { 0.0f };

private:
    fz::Params readParams() const;
    fz::Engine engine;
    static constexpr int kNumParams = 30;
    std::atomic<float>* p[kNumParams] {};
    std::atomic<bool> needSnap { true };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FazercrushProcessor)
};
