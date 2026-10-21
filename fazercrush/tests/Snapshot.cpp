// Renders the Fazercrush editor to PNG (for previews without a DAW).
#include <juce_gui_basics/juce_gui_basics.h>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    FazercrushProcessor proc;
    if (argc > 1 && juce::String (argv[1]) == "--selftest")
    {
        // process noise at several block sizes and settings; check for NaN/inf and runaway levels
        int failures = 0;
        for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
            for (int block : { 1, 64, 512, 2048 })
            {
                proc.setPlayConfigDetails (2, 2, sr, block);
                proc.prepareToPlay (sr, block);
                auto set = [&] (const char* id, float v) { proc.apvts.getParameter (id)->setValueNotifyingHost (v); };
                set (ids::filterOn, 1.0f); set (ids::resonance, 1.0f); set (ids::tube, 1.0f); set (ids::mag, 1.0f);
                set (ids::compOn, 1.0f); set (ids::amount, 1.0f); set (ids::compMode, 1.0f); set (ids::cutoff, 0.3f);
                set (ids::pulseOn, 1.0f); set (ids::pulseAmt, 1.0f);
                set (ids::reverbOn, 1.0f); set (ids::reverbAmt, 1.0f); set (ids::reverbDecay, 1.0f);
                set (ids::delayOn, 1.0f); set (ids::delaySlap, 1.0f); set (ids::delayAmt, 1.0f);
                set (ids::dazeFirst, 1.0f); set (ids::autoGain, 1.0f); set (ids::reverbTone, 1.0f);
                // leave trims at 0 dB here - they can legitimately push output past unity by
                // design (that's exercised separately), which would trip this peak check.
                juce::AudioBuffer<float> buf (2, block); juce::MidiBuffer midi; juce::Random rng (7);
                float peak = 0.0f;
                for (int i = 0; i < (int) (sr * 2) / block; ++i)
                {
                    for (int c = 0; c < 2; ++c) for (int n = 0; n < block; ++n) buf.setSample (c, n, 4.0f * (rng.nextFloat() - 0.5f));
                    if (i == 20) set (ids::cutoff, 0.95f);
                    if (i == 40) set (ids::power, 0.0f);
                    if (i == 60) set (ids::power, 1.0f);
                    proc.processBlock (buf, midi);
                    for (int c = 0; c < 2; ++c) for (int n = 0; n < block; ++n)
                    {
                        const float v = buf.getSample (c, n);
                        if (! std::isfinite (v)) { ++failures; break; }
                        const int settle = 60 + (int) std::ceil (0.05 * sr / block);
                        if (i < 40 || i > settle) peak = juce::jmax (peak, std::abs (v));
                    }
                }
                std::printf ("sr %6.0f block %5d peak %.4f\n", sr, block, peak);
                if (peak > 1.0001f) ++failures;
                set (ids::power, 1.0f);
            }
        // automation stress: every parameter jumps to a random value every few blocks (as hard as
        // any host automation could), at every rate/block size; output must stay finite and bounded
        {
            juce::Random rng (99);
            auto& params = proc.getParameters();
            for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
                for (int block : { 1, 32, 512 })
                {
                    proc.setPlayConfigDetails (2, 2, sr, block);
                    proc.prepareToPlay (sr, block);
                    juce::AudioBuffer<float> buf (2, block); juce::MidiBuffer midi;
                    float peak = 0.0f; int bad = 0;
                    const int blocks = (int) (sr * 3) / block;
                    for (int i = 0; i < blocks; ++i)
                    {
                        if (i % juce::jmax (1, 2048 / block) == 0)
                            for (auto* q : params) q->setValueNotifyingHost (rng.nextFloat());
                        for (int c = 0; c < 2; ++c) for (int n = 0; n < block; ++n) buf.setSample (c, n, 1.6f * (rng.nextFloat() - 0.5f));
                        proc.processBlock (buf, midi);
                        for (int c = 0; c < 2; ++c) for (int n = 0; n < block; ++n)
                        {
                            const float v = buf.getSample (c, n);
                            if (! std::isfinite (v)) ++bad; else peak = juce::jmax (peak, std::abs (v));
                        }
                    }
                    // +24 dB out trim on a full-scale signal is the legitimate worst case (~16x)
                    std::printf ("automation stress sr %6.0f block %4d: peak %.2f, non-finite %d\n", sr, block, peak, bad);
                    if (bad > 0 || peak > 17.0f) ++failures;
                }
            for (auto* q : params) q->setValueNotifyingHost (q->getDefaultValue());
        }
        // every parameter must be automatable
        for (auto* q : proc.getParameters())
            if (! q->isAutomatable()) { std::printf ("not automatable: %s\n", q->getName (64).toRawUTF8()); ++failures; }
        std::printf ("parameters: %d, all automatable\n", proc.getParameters().size());
        // latency
        std::printf ("reported latency: %d samples\n", proc.getLatencySamples());
        if (proc.getLatencySamples() != 0) ++failures;

        // Init patch defaults
        {
            FazercrushProcessor fresh;
            const std::pair<const char*, float> expected[] = {
                { ids::power, 1 }, { ids::distOn, 1 }, { ids::tube, .25f }, { ids::mag, 0 }, { ids::autoGain, 1 },
                { ids::filterOn, 1 }, { ids::cutoff, .5f }, { ids::resonance, .15f },
                { ids::compOn, 1 }, { ids::amount, 0 }, { ids::compMode, 0 },
                { ids::pulseOn, 1 }, { ids::pulseAmt, 0 }, { ids::pulseRate, 2 },
                { ids::reverbOn, 1 }, { ids::reverbAmt, 0 }, { ids::reverbDecay, 0.6094678f }, { ids::reverbTone, .5f },
                { ids::delayOn, 1 }, { ids::delaySlap, 0 }, { ids::delayAmt, 0 }, { ids::delayRate, 2 },
                { ids::dazeFirst, 0 }, { ids::inTrim, 0 }, { ids::outTrim, 0 }, { ids::trimLink, 1 },
                { ids::width, 1 }, { ids::mix, 1 }, { ids::filterPre, 0 }, { ids::spaceMod, 1 }
            };
            for (auto [id, value] : expected)
                if (std::abs (fresh.apvts.getRawParameterValue (id)->load() - value) > 1e-6f)
                { std::printf ("INIT mismatch: %s\n", id); ++failures; }
            const int checked = (int) (sizeof (expected) / sizeof (expected[0]));
            if (checked != proc.getParameters().size()) { std::printf ("INIT list covers %d of %d parameters\n", checked, proc.getParameters().size()); ++failures; }
            std::printf ("Requested INIT: all %d parameter defaults checked\n", checked);

        }
        // state round trip
        juce::MemoryBlock mb; proc.apvts.getParameter (ids::tube)->setValueNotifyingHost (0.123f); proc.getStateInformation (mb);
        proc.apvts.getParameter (ids::tube)->setValueNotifyingHost (0.9f); proc.setStateInformation (mb.getData(), (int) mb.getSize());
        const float t = proc.apvts.getRawParameterValue (ids::tube)->load();
        std::printf ("state round trip tube = %.3f\n", t);
        if (std::abs (t - 0.123f) > 1e-3f) ++failures;
        std::printf ("%s\n", failures == 0 ? "SELFTEST PASS" : "SELFTEST FAIL");
        return failures == 0 ? 0 : 1;
    }
    if (argc > 1 && juce::String (argv[1]) == "--ui-test")
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
        int sliders = 0, buttons = 0, steppers = 0, failures = 0;
        std::function<void (juce::Component&)> check = [&] (juce::Component& c)
        {
            if (auto* slider = dynamic_cast<juce::Slider*> (&c))
            {
                auto* p = proc.apvts.getParameter (slider->getName());
                if (p == nullptr) { ++failures; return; }
                ++sliders;
                for (float n : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
                {
                    p->setValueNotifyingHost (n);
                    if (std::abs (slider->getValue() - p->convertFrom0to1 (n)) > 1.0e-4) ++failures;
                    const float reverse = 1.0f - n;
                    slider->setValue (p->convertFrom0to1 (reverse), juce::sendNotificationSync);
                    if (std::abs (p->getValue() - reverse) > 1.0e-4) ++failures;
                }
                p->setValueNotifyingHost (static_cast<juce::RangedAudioParameter*> (p)->getDefaultValue());
            }
            if (auto* button = dynamic_cast<juce::ToggleButton*> (&c))
            {
                auto* p = proc.apvts.getParameter (button->getName());
                if (p == nullptr) { ++failures; return; }
                ++buttons;
                for (bool on : { false, true })
                {
                    p->setValueNotifyingHost (on ? 1.0f : 0.0f);
                    if (button->getToggleState() != on) ++failures;
                    button->setToggleState (! on, juce::sendNotificationSync);
                    if ((p->getValue() > 0.5f) == on) ++failures;
                }
                p->setValueNotifyingHost (static_cast<juce::RangedAudioParameter*> (p)->getDefaultValue());
            }
            if (auto* stepper = dynamic_cast<RateStepper*> (&c))
            {
                ++steppers;
                auto* p = dynamic_cast<juce::AudioParameterChoice*> (proc.apvts.getParameter (stepper->getName()));
                auto* left = dynamic_cast<juce::TextButton*> (stepper->getChildComponent (0));
                auto* right = dynamic_cast<juce::TextButton*> (stepper->getChildComponent (1));
                if (p == nullptr || left == nullptr || right == nullptr) { ++failures; return; }
                p->setValueNotifyingHost (0);
                left->onClick(); if (p->getIndex() != 0) ++failures;
                for (int i = 1; i < p->choices.size(); ++i) { right->onClick(); if (p->getIndex() != i) ++failures; }
                right->onClick(); if (p->getIndex() != p->choices.size() - 1) ++failures;
                p->setValueNotifyingHost (static_cast<juce::RangedAudioParameter*> (p)->getDefaultValue());
            }
            for (auto* child : c.getChildren()) check (*child);
        };
        check (*editor);
        if (proc.apvts.getRawParameterValue (ids::filterPre)->load() != 0) ++failures;
        proc.apvts.getParameter (ids::filterPre)->setValueNotifyingHost (1);
        juce::MemoryBlock state; proc.getStateInformation (state);
        proc.apvts.getParameter (ids::filterPre)->setValueNotifyingHost (0); proc.setStateInformation (state.getData(), (int) state.getSize());
        if (proc.apvts.getRawParameterValue (ids::filterPre)->load() != 1) ++failures;
        auto olderState = proc.apvts.copyState(); olderState.removeChild (olderState.getChildWithProperty ("id", ids::filterPre), nullptr);
        auto xml = olderState.createXml(); juce::AudioProcessor::copyXmlToBinary (*xml, state);
        proc.setStateInformation (state.getData(), (int) state.getSize());
        if (proc.apvts.getRawParameterValue (ids::filterPre)->load() != 0) ++failures;
        CentreSlider detent; detent.getProperties().set ("centreDetent", true);
        if (detent.snapValue (0.49, juce::Slider::absoluteDrag) != 0.5 || detent.snapValue (0.51, juce::Slider::absoluteDrag) != 0.5 || detent.snapValue (0.46, juce::Slider::absoluteDrag) != 0.46) ++failures;
        int adjusted = 0;
        std::function<void (juce::Component&)> checkAdjustment = [&] (juce::Component& c)
        {
            if (auto* knob = dynamic_cast<Knob*> (&c))
            {
                if (knob->isValueVisible()) ++failures;
                knob->slider.onDragStart(); if (! knob->isValueVisible()) ++failures;
                knob->slider.onDragEnd(); if (! knob->isValueVisible()) ++failures;
                ++adjusted;
            }
            for (auto* child : c.getChildren()) checkAdjustment (*child);
        };
        checkAdjustment (*editor);
        if (adjusted != 15) ++failures;

        if (sliders != 15 || buttons != 13 || steppers != 2) ++failures;
        // the host keeps the keyboard: no control takes focus on click, and the switches ignore
        // the space bar (play/stop in every DAW)
        int grabbers = 0, spaceEaters = 0;
        std::function<void (juce::Component&)> checkKeys = [&] (juce::Component& c)
        {
            if (&c != editor.get() && c.getMouseClickGrabsKeyboardFocus()) ++grabbers;
            if (auto* seg = dynamic_cast<SegmentToggle*> (&c))
            {
                const bool before = seg->getToggleState();
                if (seg->keyPressed (juce::KeyPress (juce::KeyPress::spaceKey)) || seg->getToggleState() != before) ++spaceEaters;
            }
            for (auto* child : c.getChildren()) checkKeys (*child);
        };
        checkKeys (*editor);
        std::printf ("keyboard: %d controls take focus on click, %d switches react to space\n", grabbers, spaceEaters);
        if (grabbers != 0 || spaceEaters != 0) ++failures;
        // window size is remembered: resize, close, reopen (and through a session save/load)
        {
            dynamic_cast<FazercrushEditor*> (editor.get())->setToPresetWidth (1125);
            editor.reset();
            std::unique_ptr<juce::AudioProcessorEditor> reopened (proc.createEditor());
            const int w1 = reopened->getWidth();
            reopened.reset();
            juce::MemoryBlock session; proc.getStateInformation (session);
            FazercrushProcessor other; other.setStateInformation (session.getData(), (int) session.getSize());
            std::unique_ptr<juce::AudioProcessorEditor> restored (other.createEditor());
            const int w2 = restored->getWidth();
            restored.reset();
            std::printf ("window size: reopened %d, restored from session %d (expected 1125)\n", w1, w2);
            if (w1 != 1125 || w2 != 1125) ++failures;
            editor.reset (proc.createEditor());   // the remaining checks use a fresh editor
        }
        // size presets from the corner menu, and exactly one (custom) resize corner
        {
            auto* fe = dynamic_cast<FazercrushEditor*> (editor.get());
            int corners = 0, presetFailures = 0;
            for (auto* child : editor->getChildren())
            {
                if (dynamic_cast<ResizeCorner*> (child) != nullptr) ++corners;
                if (dynamic_cast<juce::ResizableCornerComponent*> (child) != nullptr) ++failures;   // no drag-resizer any more
            }
            if (editor->isResizable()) ++failures;   // sizes come from the menu only
            for (const auto& p : ResizeCorner::presets)
            {
                fe->setToPresetWidth (p.width);
                const int h = juce::roundToInt (p.width * 580.0 / 1040.0);
                if (editor->getWidth() != p.width || editor->getHeight() != h || (int) proc.apvts.state.getProperty ("uiWidth", 0) != p.width) ++presetFailures;
                std::printf ("preset %s: %d x %d\n", p.name, editor->getWidth(), editor->getHeight());
            }
            if (corners != 1 || presetFailures != 0) ++failures;
            fe->setToPresetWidth (1300); if (editor->getWidth() != 1125) ++failures;   // off-preset requests snap to the nearest preset
            fe->setToPresetWidth (900);
        }   // 13 toggles incl. space clean | mod
        for (int width : { 720, 900, 1560 })
        {
            editor->setSize (width, width * 580 / 1040);
            auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
            if (! image.isValid() || image.getWidth() != width) ++failures;
        }
        std::printf ("UI attachments: %d sliders, %d toggles, bidirectional and scaled rendering: %s (%d failures)\n", sliders, buttons, failures == 0 ? "PASS" : "FAIL", failures);
        return failures == 0 ? 0 : 1;
    }
    if (argc > 2) proc.outputLevel.store ((float) std::atof (argv[2]));
    if (argc > 3 && juce::String (argv[3]) == "demo")   // a busier state for previews
    {
        auto set = [&] (const char* id, float plain) { auto* q = proc.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (plain)); };
        set (ids::compOn, 1); set (ids::tube, 0.42f); set (ids::mag, 0.28f); set (ids::amount, 0.64f);
        set (ids::filterOn, 1); set (ids::cutoff, 0.45f); set (ids::resonance, 0.32f);
        set (ids::reverbOn, 1); set (ids::reverbAmt, 0.64f); set (ids::reverbTone, 0.5f); set (ids::delayOn, 1); set (ids::delaySlap, 0.28f); set (ids::delayAmt, 0.47f);
        set (ids::pulseOn, 1); set (ids::compMode, 0); set (ids::inTrim, 0.0f); set (ids::outTrim, -0.3f); set (ids::width, 1.0f); set (ids::mix, 0.72f); set (ids::dazeFirst, 0);
    }
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    ed->setSize (ed->getWidth(), ed->getHeight());
    if (argc > 5 && juce::String (argv[5]) == "design") ed->setSize (1040, 580);
    if (argc > 5 && juce::String (argv[5]) == "minimum") ed->setSize (720, 402);
    if (argc > 4)
    {
        const int variant = juce::String (argv[4]).getIntValue();
        std::function<void (juce::Component&)> setVariant = [&] (juce::Component& c)
        {
            if (auto* slider = dynamic_cast<juce::Slider*> (&c)) slider->getProperties().set ("faderVariant", variant);
            for (auto* child : c.getChildren()) setVariant (*child);
        };
        setVariant (*ed);
    }
    // run one timer tick so the glow / dimming state is applied
    if (auto* e = dynamic_cast<FazercrushEditor*> (ed.get())) for (int i = 0; i < 20; ++i) e->refreshNow();
    if (argc > 6 && juce::String (argv[6]) == "adjust")
    {
        std::function<void (juce::Component&)> adjust = [&] (juce::Component& c)
        {
            if (auto* knob = dynamic_cast<Knob*> (&c)) knob->slider.onDragStart();
            for (auto* child : c.getChildren()) adjust (*child);
        };
        adjust (*ed);
    }
    if (argc > 6 && (juce::String (argv[6]) == "low" || juce::String (argv[6]) == "high"))
    {
        const bool high = juce::String (argv[6]) == "high";
        std::function<void (juce::Component&)> extremes = [&] (juce::Component& c)
        {
            if (auto* slider = dynamic_cast<juce::Slider*> (&c))
                if (slider->getSliderStyle() == juce::Slider::LinearVertical)
                    slider->setValue (high ? slider->getMaximum() : slider->getMinimum(), juce::sendNotificationSync);
            for (auto* child : c.getChildren()) extremes (*child);
        };
        extremes (*ed);
    }
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, argc > 7 && juce::String (argv[7]) == "1x" ? 1.0f : 2.0f);
    juce::File out (argc > 1 ? juce::String (argv[1]) : juce::String ("snapshot.png"));
    juce::MemoryOutputStream encoded;
    if (! juce::PNGImageFormat().writeImageToStream (img, encoded))
    { std::fprintf (stderr, "PNG encoding failed\n"); return 1; }
    if (! out.replaceWithData (encoded.getData(), encoded.getDataSize()))
    { std::fprintf (stderr, "PNG save failed\n"); return 1; }
    return 0;
}
