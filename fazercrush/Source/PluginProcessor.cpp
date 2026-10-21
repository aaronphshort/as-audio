#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    juce::String tenScale (float v, int)     { return juce::String (v * 10.0f, 1); }
    juce::String percent (float v, int)      { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; }
    juce::String decayText (float v, int)    { return juce::String (fz::spaceDecaySeconds (v), 1) + "s"; }   // reverb time (RT60)
    juce::String hzText (double f)
    {
        return f >= 1000.0 ? juce::String (f / 1000.0, 2) + " kHz" : juce::String (juce::roundToInt (f)) + " Hz";
    }
    juce::String filterText (float v, int)
    {
        int mode; double hz, fade;
        fz::filterSetting (v, mode, hz, fade);
        if (mode == 0 || fade < 0.5) return "off";
        return (mode < 0 ? "LP " : "HP ") + hzText (hz);
    }
    juce::String toneText (float v, int)
    {
        const int s = juce::roundToInt ((v - 0.5f) * 200.0f);
        return s == 0 ? juce::String ("neutral") : (s < 0 ? "dark " : "light ") + juce::String (std::abs (s)) + " %";
    }
    juce::String trimDb (float v, int)       { return (v >= 0.0f ? "+" : "") + juce::String (v, 1) + " dB"; }
    juce::String widthText (float v, int)    { return v < 0.005f ? juce::String ("mono") : juce::String (juce::roundToInt (v * 100.0f)) + " %"; }
    // Stereo width: left half of the knob 0..100% (mono to as-is), right half 100..400%.
    // Plain values stay ratios (1.0 = 100%), so saved sessions keep their meaning.
    float widthFromNorm (float n) { n = juce::jlimit (0.0f, 1.0f, n); return n < 0.5f ? 2.0f * n : 1.0f + 6.0f * (n - 0.5f); }
    float widthToNorm (float v)   { v = juce::jlimit (0.0f, 4.0f, v); return v < 1.0f ? 0.5f * v : 0.5f + (v - 1.0f) / 6.0f; }

    std::unique_ptr<juce::AudioParameterFloat> knob (const char* id, const char* name, float def,
                                                     juce::String (*fmt) (float, int))
    {
        return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name,
            juce::NormalisableRange<float> (0.0f, 1.0f), def,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction (fmt));
    }
    std::unique_ptr<juce::AudioParameterFloat> ranged (const char* id, const char* name, float lo, float hi, float def,
                                                       juce::String (*fmt) (float, int))
    {
        return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name,
            juce::NormalisableRange<float> (lo, hi, 0.0f), def,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction (fmt));
    }
    std::unique_ptr<juce::AudioParameterBool> toggle (const char* id, const char* name, bool def)
    {
        return std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def);
    }
    std::unique_ptr<juce::AudioParameterChoice> rateChoice (const char* id, const char* name, int def)
    {
        return std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name,
            juce::StringArray { "1", "1/2", "1/4", "1/8", "1/16", "1/32" }, def);
    }
}

// Defaults here are the Init patch: every module on with its amount at 0% (Tube 25%), soften on,
// filter cutoff at its neutral centre with resonance 15%, trims linked.
juce::AudioProcessorValueTreeState::ParameterLayout FazercrushProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (toggle (ids::power,       "Power",         true));
    l.add (toggle (ids::distOn,      "Distort",       true));
    l.add (knob   (ids::tube,        "Tube",          0.25f, tenScale));
    l.add (knob   (ids::mag,        "Mag",          0.00f, tenScale));
    l.add (toggle (ids::autoGain,    "Soften",        true));
    l.add (toggle (ids::filterOn,    "Filter",        true));
    l.add (knob   (ids::cutoff,      "Filter Cutoff", 0.50f, filterText));
    l.add (knob   (ids::resonance,   "Resonance",     0.15f, tenScale));
    l.add (toggle (ids::compOn,      "Compress",      true));
    l.add (knob   (ids::amount,      "Compress Amount", 0.00f, tenScale));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { ids::compMode, 1 }, "Compress Mode", false,
            juce::AudioParameterBoolAttributes().withStringFromValueFunction ([] (bool v, int) { return juce::String (v ? "punchy" : "smooth"); })
                                                .withValueFromStringFunction ([] (const juce::String& t) { return t.trim().startsWithIgnoreCase ("punch"); })));
    l.add (toggle (ids::pulseOn,     "Pulse",         true));
    l.add (knob   (ids::pulseAmt,    "Pulse Amount",  0.00f, percent));
    l.add (rateChoice (ids::pulseRate, "Pulse Rate",  2));
    l.add (toggle (ids::reverbOn,    "Space",         true));
    l.add (knob   (ids::reverbAmt,   "Space Amount",  0.00f, percent));
    l.add (knob   (ids::reverbDecay, "Space Decay",   0.6094678f, decayText));   // 2.2 s
    l.add (knob   (ids::reverbTone,  "Space Tone",    0.50f, toneText));
    l.add (toggle (ids::delayOn,     "Echo",          true));
    l.add (knob   (ids::delaySlap,   "Echo Slap",     0.00f, percent));
    l.add (knob   (ids::delayAmt,    "Echo Delay",    0.00f, percent));
    l.add (rateChoice (ids::delayRate, "Echo Rate",   2));
    l.add (toggle (ids::dazeFirst,   "Daze Then Crush", false));
    l.add (ranged (ids::inTrim,      "In Trim",  -24.0f, 24.0f, 0.0f, trimDb));
    l.add (ranged (ids::outTrim,     "Out Trim", -24.0f, 24.0f, 0.0f, trimDb));
    l.add (toggle (ids::trimLink,    "Trim Link",     true));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { ids::width, 1 }, "Stereo Width",
            juce::NormalisableRange<float> (0.0f, 4.0f, [] (float, float, float n) { return widthFromNorm (n); },
                                            [] (float, float, float v) { return widthToNorm (v); }),
            1.0f, juce::AudioParameterFloatAttributes().withStringFromValueFunction (widthText)));
    l.add (knob   (ids::mix,         "Mix",           1.00f, percent));
    l.add (toggle (ids::filterPre, "Filter Pre Distortion", false));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { ids::spaceMod, 1 }, "Space Mode", true,
            juce::AudioParameterBoolAttributes().withStringFromValueFunction ([] (bool v, int) { return juce::String (v ? "mod" : "clean"); })
                                                .withValueFromStringFunction ([] (const juce::String& t) { return t.trim().equalsIgnoreCase ("mod"); })));
    return l;
}

FazercrushProcessor::FazercrushProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Fazercrush", createLayout())
{
    const char* order[kNumParams] = { ids::power, ids::distOn, ids::tube, ids::mag, ids::autoGain,
                                      ids::filterOn, ids::cutoff, ids::resonance,
                                      ids::compOn, ids::amount, ids::compMode,
                                      ids::pulseOn, ids::pulseAmt, ids::pulseRate,
                                      ids::reverbOn, ids::reverbAmt, ids::reverbDecay, ids::reverbTone,
                                      ids::delayOn, ids::delaySlap, ids::delayAmt, ids::delayRate,
                                      ids::dazeFirst, ids::inTrim, ids::outTrim, ids::trimLink, ids::width, ids::mix, ids::filterPre, ids::spaceMod };
    for (int i = 0; i < kNumParams; ++i) { p[i] = apvts.getRawParameterValue (order[i]); jassert (p[i] != nullptr); }
}

bool FazercrushProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return layouts.getMainInputChannelSet() == out;
}

fz::Params FazercrushProcessor::readParams() const
{
    auto b = [this] (int i) { return p[i]->load() > 0.5f; };
    auto f = [this] (int i) { return p[i]->load(); };
    fz::Params q;
    q.power = b (0); q.distOn = b (1); q.tube = f (2); q.mag = f (3); q.autoGain = b (4);
    q.filterOn = b (5); q.cutoff = f (6); q.resonance = f (7);
    q.compOn = b (8); q.amount = f (9); q.punch = b (10);
    q.pulseOn = b (11); q.pulseAmount = f (12); q.pulseRate = juce::roundToInt (f (13));
    q.reverbOn = b (14); q.reverbAmount = f (15); q.reverbDecay = f (16); q.reverbTone = f (17);
    q.delayOn = b (18); q.delaySlap = f (19); q.delayAmount = f (20); q.delayRate = juce::roundToInt (f (21));
    q.dazeFirst = b (22); q.inTrimDb = f (23); q.outTrimDb = f (24); q.trimLink = b (25); q.width = f (26); q.mix = f (27);
    q.filterPre = b (28); q.spaceMod = b (29);
    return q;
}

void FazercrushProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    needSnap = true;
}

void FazercrushProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numCh = juce::jmin (buffer.getNumChannels(), 2), n = buffer.getNumSamples();
    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c) buffer.clear (c, 0, n);

    const auto q = readParams();
    if (needSnap.exchange (false)) engine.snapTo (q);

    if (auto* ph = getPlayHead())
        if (const auto pos = ph->getPosition())
            engine.setHostTransport (pos->getIsPlaying(), pos->getPpqPosition().orFallback (0.0), pos->getBpm().orFallback (120.0));

    engine.process (buffer.getArrayOfWritePointers(), numCh, n, q);

    float peak = 0.0f;
    for (int c = 0; c < numCh; ++c) peak = juce::jmax (peak, buffer.getMagnitude (c, 0, n));
    const float prev = outputLevel.load();
    outputLevel.store (peak > prev ? peak : prev * 0.92f);
    gainReduction.store ((float) (1.0 - engine.getCompGain()));
}

void FazercrushProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void FazercrushProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto state = juce::ValueTree::fromXml (*xml);
            // Sessions saved before 0.7.9 store the second distortion model under its old id.
            if (auto legacy = state.getChildWithProperty ("id", "mech");
                legacy.isValid() && ! state.getChildWithProperty ("id", ids::mag).isValid())
                legacy.setProperty ("id", ids::mag, nullptr);
            // Any parameter a session doesn't contain (added or renamed since it was saved, e.g.
            // filterPre, spaceMod, compMode) loads at its default rather than keeping whatever
            // value this instance happened to have.
            for (auto* param : getParameters())
                if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
                    if (! state.getChildWithProperty ("id", ranged->getParameterID()).isValid())
                    {
                        juce::ValueTree child ("PARAM");
                        child.setProperty ("id", ranged->getParameterID(), nullptr);
                        child.setProperty ("value", ranged->convertFrom0to1 (ranged->getDefaultValue()), nullptr);
                        state.addChild (child, -1, nullptr);
                    }
            apvts.replaceState (state);
            needSnap = true;
        }
}

namespace
{
    constexpr int kDefaultEditorWidth = 900;   // "Medium"
    const juce::Identifier kUiWidth ("uiWidth");
   #ifndef FAZERCRUSH_SNAPSHOT
    juce::PropertiesFile::Options uiPrefsOptions()
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "Fazercrush"; o.folderName = "AS.AUDIO";
        o.filenameSuffix = ".settings"; o.osxLibrarySubFolder = "Application Support";
        return o;
    }
   #endif
}

int FazercrushProcessor::getSavedEditorWidth() const
{
    int w = (int) apvts.state.getProperty (kUiWidth, 0);   // this session's own size first
   #ifndef FAZERCRUSH_SNAPSHOT
    if (w <= 0) { juce::PropertiesFile prefs (uiPrefsOptions()); w = prefs.getIntValue (kUiWidth.toString(), 0); }
   #endif
    return w > 0 ? w : kDefaultEditorWidth;
}

void FazercrushProcessor::rememberEditorWidth (int width)
{
    apvts.state.setProperty (kUiWidth, width, nullptr);
}

void FazercrushProcessor::saveEditorWidthForNewInstances (int width)
{
   #ifndef FAZERCRUSH_SNAPSHOT
    juce::PropertiesFile prefs (uiPrefsOptions());
    prefs.setValue (kUiWidth.toString(), width);
    prefs.saveIfNeeded();
   #else
    juce::ignoreUnused (width);
   #endif
}

juce::AudioProcessorEditor* FazercrushProcessor::createEditor() { return new FazercrushEditor (*this); }

#ifndef FAZERCRUSH_SNAPSHOT
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FazercrushProcessor(); }
#endif
