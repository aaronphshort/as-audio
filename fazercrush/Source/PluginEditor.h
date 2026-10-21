#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

namespace theme
{
    const juce::Colour ink       { 0xff0b2140 };
    const juce::Colour logo      { 0xff74adff };
    const juce::Colour ice       { 0xffe4f8ff };
    const juce::Colour blue      { 0xff3a5bd8 };
    const juce::Colour violet    { 0xff9a82e6 };
    const juce::Colour haze      { 0xff5d7fa8 };
    const juce::Colour text      { 0xffc9d4f5 };
}

class FazerLookAndFeel : public juce::LookAndFeel_V4
{
public:
    FazerLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    int getSliderThumbRadius (juce::Slider& slider) override
    {
        if (slider.getSliderStyle() == juce::Slider::LinearVertical) return 10;
        if (slider.getSliderStyle() == juce::Slider::LinearHorizontal) return 5;
        return juce::LookAndFeel_V4::getSliderThumbRadius (slider);
    }
    void drawSliderHalos (juce::Graphics&, juce::Slider&, float alpha);
    void drawLinearSlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider::SliderStyle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;

    juce::Font script (float h) const;
    juce::Font light (float h) const;
    juce::Font regular (float h) const;

private:
    juce::Typeface::Ptr scriptFace, lightFace, regularFace;
    std::vector<juce::Path> powerStrands;
    float powerRadius = -1.0f;
};

// Parameter control with interaction-driven name/value labels. Bipolar knobs
// (centre = neutral) draw their arc out from 12 o'clock and can label both ends.
// A centre detent affects only user interaction; host automation remains continuous.
class CentreSlider : public juce::Slider
{
public:
    double snapValue (double attempted, DragMode) override
    {
        return getProperties().getWithDefault ("centreDetent", false) && std::abs (attempted - 0.5) < 0.025 ? 0.5 : attempted;
    }
};

class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState&, const juce::String& paramId, const juce::String& label);
    void setFader (bool horizontal = false);
    void setBipolar (const juce::String& leftEnd = {}, const juce::String& rightEnd = {});
    void resized() override;
    void paint (juce::Graphics&) override;
    CentreSlider slider;
    void setCompact() { compact = true; }
    void setValueSwap() { valueSwap = true; }
    bool isValueVisible() const { return adjusting || (lastAdjustment != 0 && juce::Time::getMillisecondCounter() - lastAdjustment < 600); }
private:
    juce::String label, endL, endR, paramId;
    juce::RangedAudioParameter* parameter = nullptr;
    bool fader = false, horizontal = false, compact = false, valueSwap = false, adjusting = false;
    juce::uint32 lastAdjustment = 0;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attach;
};

class RateStepper : public juce::Component, private juce::Timer
{
public:
    RateStepper (juce::AudioProcessorValueTreeState&, const juce::String& paramId);
    ~RateStepper() override;
    void resized() override;
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override;
    void step (int dir);
    juce::RangedAudioParameter* param = nullptr;
    juce::TextButton left { "<" }, right { ">" };
    int shownIndex = -1;
};

// Clicking a segment selects it; clicking the selected segment leaves it selected.
class SegmentToggle : public juce::ToggleButton
{
public:
    bool keyPressed (const juce::KeyPress& key) override
    {
        const int code = key.getKeyCode();
        if (code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey)
        { setToggleState (code == juce::KeyPress::rightKey, juce::sendNotificationSync); return true; }
        // the space bar is deliberately not handled: it's the host's play/stop key
        if (code == juce::KeyPress::returnKey)
        { setToggleState (! getToggleState(), juce::sendNotificationSync); return true; }
        return juce::ToggleButton::keyPressed (key);
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        juce::ToggleButton::mouseUp (e);
        if (getLocalBounds().contains (e.getPosition()) && ! e.mouseWasDraggedSinceMouseDown())
            setToggleState (e.position.x >= getWidth() * 0.5f, juce::sendNotificationSync);
    }
};

// Bottom-right corner: drag to resize freely (as before), or click for preset sizes.
// Bottom-right corner: a plain button. Any click on it opens the Small / Medium / Large menu
// (there is no free drag-resizing, so every click lands on the menu).
class ResizeCorner : public juce::Component, public juce::SettableTooltipClient
{
public:
    struct Preset { const char* name; int width; };
    static constexpr Preset presets[] = { { "Small", 720 }, { "Medium", 900 }, { "Large", 1125 } };   // 80% / default / 125%
    static int nearestPreset (int width)
    {
        int best = presets[1].width;
        for (const auto& p : presets) if (std::abs (p.width - width) < std::abs (best - width)) best = p.width;
        return best;
    }

    ResizeCorner (juce::Component* target, std::function<void (int)> pick)
        : editor (target), onPick (std::move (pick))
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTooltip ("window size");
    }
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseUp (const juce::MouseEvent&) override;
    void showMenu();
private:
    juce::Component* editor;
    std::function<void (int)> onPick;
};

class FazercrushEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit FazercrushEditor (FazercrushProcessor&);
    ~FazercrushEditor() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void refreshNow() { timerCallback(); }   // used by the snapshot tool

private:
    void timerCallback() override;
    void buildBackground();
    juce::Rectangle<int> module (int index) const;   // 0-3 Crush, 4-5 Daze; single row

    FazercrushProcessor& proc;
    const int initialWidth;      // read before any setup resize can overwrite it
    bool sizeRestored = false;
    std::unique_ptr<ResizeCorner> sizeCorner;
public:
    void setToPresetWidth (int newWidth);   // Small / Medium / Large from the corner menu
private:
    FazerLookAndFeel lnf;
    juce::Image background, grain;
    float lastGhost = -1.0f;
    void paintStatic (juce::Graphics&);
    float moduleAlpha (int moduleIndex) const;   // same dimming as the module's controls

    juce::Component canvas;
    juce::TooltipWindow tooltips { this, 700 };
    juce::Image headerArt, wordmark, crushLettering, dazeLettering;
    Knob tube, mag, cutoff, resonance, amount, pulseAmt, spaceAmt, spaceDecay, spaceTone, slap, delay;
    Knob inTrim, outTrim, width, mix;
    RateStepper pulseRate, delayRate;
    juce::ToggleButton distOn, filterOn, compOn, pulseOn, spaceOn, echoOn;   // module headers
    juce::ToggleButton soften, preDist, link, power;
    SegmentToggle compMode, spaceMode, order;   // compMode: smooth | punchy, spaceMode: clean | mod
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::vector<std::unique_ptr<BA>> buttonAttachments;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FazercrushEditor)
};
