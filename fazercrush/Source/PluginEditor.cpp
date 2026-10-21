#include "PluginEditor.h"
#include "BinaryData.h"

#ifndef JucePlugin_VersionString
 #define JucePlugin_VersionString "dev"
#endif

namespace
{
    constexpr int W = 1040, H = 580;
    const float kStart = juce::MathConstants<float>::pi * 1.25f;
    const float kEnd   = juce::MathConstants<float>::pi * 2.75f;

    // Approved single-row layout, in design coordinates.
    const juce::Rectangle<int> crushGroup { 22, 152, 644, 332 };
    const juce::Rectangle<int> dazeGroup  { 700, 152, 318, 332 };

    juce::Font withSpacing (juce::Font f, float k) { return f.withExtraKerningFactor (k); }

    void blob (juce::Graphics& g, juce::Point<float> c, float r, juce::Colour col, float alpha)
    {
        juce::ColourGradient cg (col.withAlpha (alpha), c, col.withAlpha (0.0f), c.translated (r, 0), true);
        cg.addColour (0.25, col.withAlpha (alpha * 0.78f));
        cg.addColour (0.50, col.withAlpha (alpha * 0.40f));
        cg.addColour (0.75, col.withAlpha (alpha * 0.12f));
        g.setGradientFill (cg);
        g.fillEllipse (juce::Rectangle<float> (r * 2, r * 2).withCentre (c));
    }

    // Border lines: a full 1 px translucent stroke, so each line stays crisp at every window size
    // while its colour still picks up whatever is behind it (panel, divider and outline strokes).
    const juce::Colour kLine = theme::logo;
    constexpr float kLineAlpha = 0.63f;

    void edgeRect (juce::Graphics& g, juce::Rectangle<float> r, float radius, float alpha = kLineAlpha, juce::Colour c = kLine)
    {
        g.setColour (c.withAlpha (alpha));
        g.drawRoundedRectangle (r, radius, 1.0f);
    }
    void edgeLine (juce::Graphics& g, float x0, float y0, float x1, float y1, float alpha = kLineAlpha)
    {
        g.setColour (kLine.withAlpha (alpha));
        g.drawLine (x0, y0, x1, y1, 1.0f);
    }

    void plate (juce::Graphics& g, juce::Rectangle<float> r, float radius, float fill)
    {
        g.setColour (theme::ink.withAlpha (fill));
        g.fillRoundedRectangle (r, radius);
        edgeRect (g, r.reduced (0.5f), radius);
    }
}

//============================================================================== look and feel
FazerLookAndFeel::FazerLookAndFeel()
{
    scriptFace  = juce::Typeface::createSystemTypefaceFor (BinaryData::SedgwickAveRegular_ttf, BinaryData::SedgwickAveRegular_ttfSize);
    lightFace   = juce::Typeface::createSystemTypefaceFor (BinaryData::PoppinsLight_ttf, BinaryData::PoppinsLight_ttfSize);
    regularFace = juce::Typeface::createSystemTypefaceFor (BinaryData::PoppinsRegular_ttf, BinaryData::PoppinsRegular_ttfSize);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::TextButton::buttonColourId, juce::Colours::white.withAlpha (0.04f));
    setColour (juce::TextButton::textColourOffId, theme::text.withAlpha (0.75f));
    setColour (juce::ComboBox::outlineColourId, theme::text.withAlpha (0.25f));
    // popup menus (the window-size menu) in the skin's colours
    setColour (juce::PopupMenu::backgroundColourId, theme::ink.darker (0.35f));
    setColour (juce::PopupMenu::textColourId, theme::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, theme::violet.withAlpha (0.35f));
    setColour (juce::PopupMenu::highlightedTextColourId, theme::ice);
}

//============================================================================== resize corner
void ResizeCorner::paint (juce::Graphics& g)
{
    // a small diagonal double arrow
    const auto r = getLocalBounds().toFloat().reduced (getWidth() * 0.2f);
    const bool hot = isMouseOver (true);
    g.setColour (theme::text.withAlpha (hot ? 0.95f : 0.5f));
    const float t = juce::jmax (1.0f, getWidth() / 14.0f), head = r.getWidth() * 0.38f;
    const juce::Point<float> a (r.getX(), r.getY()), b (r.getRight(), r.getBottom());
    g.drawLine ({ a, b }, t);
    juce::Path heads;
    heads.startNewSubPath (a.translated (head, 0.0f)); heads.lineTo (a); heads.lineTo (a.translated (0.0f, head));
    heads.startNewSubPath (b.translated (-head, 0.0f)); heads.lineTo (b); heads.lineTo (b.translated (0.0f, -head));
    g.strokePath (heads, juce::PathStrokeType (t, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
}

void ResizeCorner::mouseUp (const juce::MouseEvent& e)
{
    // any click that ends on the button opens the menu, even if the mouse moved a little
    if (getLocalBounds().contains (e.getPosition())) showMenu();
}

void ResizeCorner::showMenu()
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("Window size");
    for (int i = 0; i < 3; ++i)
    {
        const auto& p = presets[i];
        const int h = juce::roundToInt (p.width * 580.0 / 1040.0);
        menu.addItem (i + 1, juce::String (p.name) + (p.width == 900 ? " (default)" : "") + "   " + juce::String (p.width)
                                 + juce::String (juce::CharPointer_UTF8 (" \xc3\x97 ")) + juce::String (h),
                      true, std::abs (editor->getWidth() - p.width) <= 1);
    }
    juce::Component::SafePointer<ResizeCorner> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
                        [safe] (int result) { if (safe != nullptr && result > 0) safe->onPick (presets[result - 1].width); });
}

void FazercrushEditor::setToPresetWidth (int newWidth)
{
    newWidth = ResizeCorner::nearestPreset (newWidth);
    setSize (newWidth, juce::roundToInt (newWidth * (double) H / W));
}

juce::Font FazerLookAndFeel::script (float h) const  { return juce::Font (juce::FontOptions (scriptFace).withHeight (h)); }
juce::Font FazerLookAndFeel::light (float h) const   { return juce::Font (juce::FontOptions (lightFace).withHeight (h)); }
juce::Font FazerLookAndFeel::regular (float h) const { return juce::Font (juce::FontOptions (regularFace).withHeight (h)); }

void FazerLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                         float a0, float a1, juce::Slider& s)
{
    auto area = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.0f);
    const float size = juce::jmin (area.getWidth(), area.getHeight());
    area = area.withSizeKeepingCentre (size, size);
    const auto c = area.getCentre();
    const float r = size * 0.5f - 2.0f;
    const float ang = a0 + pos * (a1 - a0);
    const bool bipolar = (bool) s.getProperties()["bipolar"];
    const float from = bipolar ? (a0 + a1) * 0.5f : a0;

    g.setColour (juce::Colours::black.withAlpha (0.25f));
    g.fillEllipse (area.reduced (r * 0.28f));

    juce::Path track; track.addCentredArc (c.x, c.y, r, r, 0.0f, a0, a1, true);
    g.setGradientFill (juce::ColourGradient (theme::logo, area.getTopLeft(), theme::violet, area.getBottomRight(), false));
    g.strokePath (track, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    if (bipolar)   // centre tick at 12 o'clock
    {
        // The tick is painted with the halos on the shared background layer.
    }

    if (std::abs (ang - from) > 0.01f)
    {
        juce::Path val; val.addCentredArc (c.x, c.y, r, r, 0.0f, juce::jmin (from, ang), juce::jmax (from, ang), true);
        const float amt = bipolar ? std::abs (pos - 0.5f) * 2.0f : pos;
        juce::ColourGradient cg (theme::logo, c.getPointOnCircumference (r, from),
                                 theme::violet.interpolatedWith (theme::ice, amt * 0.6f), c.getPointOnCircumference (r, ang), false);
        g.setGradientFill (cg);
        g.strokePath (val, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // ghost marker: where the trim really sits once the link compensation is applied
    if (s.getProperties().contains ("ghost"))
    {
        const float gp = (float) (double) s.getProperties()["ghost"];
        const auto gpt = c.getPointOnCircumference (r, a0 + gp * (a1 - a0));
        g.setColour (theme::violet.withAlpha (0.85f));
        g.drawEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre (gpt), 1.3f);
    }

    const auto tip = c.getPointOnCircumference (r, ang);
    g.setColour (theme::ice);
    g.fillEllipse (juce::Rectangle<float> (4.5f, 4.5f).withCentre (tip));

    g.setColour (theme::text.withAlpha (0.45f));
    g.drawLine ({ c.getPointOnCircumference (r * 0.18f, ang), c.getPointOnCircumference (r * 0.42f, ang) }, 1.6f);
}

// Halos are painted by the editor behind the controls, with the same geometry.
// This avoids the child-component clip at track ends and rotary centre markers.
void FazerLookAndFeel::drawSliderHalos (juce::Graphics& g, juce::Slider& slider, float alpha)
{
    const auto style = slider.getSliderStyle();
    if (style == juce::Slider::LinearVertical || style == juce::Slider::LinearHorizontal)
    {
        const bool horizontal = style == juce::Slider::LinearHorizontal;
        const auto bounds = getSliderLayout (slider).sliderBounds.toFloat();
        const float pos = slider.getPositionOfValue (slider.getValue());
        const auto c = horizontal ? juce::Point<float> (pos, bounds.getCentreY())
                                  : juce::Point<float> (bounds.getCentreX(), pos);
        const auto colour = (bool) slider.getProperties()["violet"] ? theme::violet : juce::Colour (0xff58beff);
        if (! horizontal) blob (g, c, 24.0f, colour, 0.23f * alpha);
        blob (g, c, slider.isMouseOverOrDragging() ? 18.0f : 15.0f, colour, 0.5f * alpha);
        return;
    }
    auto area = getSliderLayout (slider).sliderBounds.toFloat().reduced (2.0f);
    const float size = juce::jmin (area.getWidth(), area.getHeight());
    area = area.withSizeKeepingCentre (size, size);
    const auto c = area.getCentre(); const float r = size * 0.5f - 2.0f;
    const float pos = (float) slider.valueToProportionOfLength (slider.getValue());
    const float ang = kStart + pos * (kEnd - kStart);
    const bool bipolar = (bool) slider.getProperties()["bipolar"];
    const float from = bipolar ? (kStart + kEnd) * 0.5f : kStart;
    blob (g, c, r * 1.05f, theme::ice, (slider.isMouseOverOrDragging() ? 0.10f : 0.06f) * alpha);
    if (bipolar)
    {
        g.setColour (theme::text.withAlpha (0.35f * alpha));
        g.drawLine (c.x, c.y - r - 5.0f, c.x, c.y - r + 3.0f, 1.2f);
    }
    if (std::abs (ang - from) > 0.01f)
    {
        juce::Path val; val.addCentredArc (c.x, c.y, r, r, 0.0f, juce::jmin (from, ang), juce::jmax (from, ang), true);
        const float amt = bipolar ? std::abs (pos - 0.5f) * 2.0f : pos;
        for (const auto layer : { std::pair<float, float> { 14.0f, 0.08f }, { 7.0f, 0.20f } })
        {
            g.setGradientFill (juce::ColourGradient (theme::logo.withAlpha (layer.second * alpha), c.getPointOnCircumference (r, from),
                theme::violet.interpolatedWith (theme::ice, amt * 0.6f).withAlpha (layer.second * alpha), c.getPointOnCircumference (r, ang), false));
            g.strokePath (val, juce::PathStrokeType (layer.first, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }
    blob (g, c.getPointOnCircumference (r, ang), 9.0f, theme::ice, 0.55f * alpha);
}

void FazerLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h,
    float pos, float, float, juce::Slider::SliderStyle style, juce::Slider& slider)
{
    const bool horizontal = style == juce::Slider::LinearHorizontal;
    const auto colour = (bool) slider.getProperties()["violet"] ? theme::violet : juce::Colour (0xff58beff);
    const float cx = x + w * 0.5f, cy = y + h * 0.5f;
    const auto c = horizontal ? juce::Point<float> (pos, cy) : juce::Point<float> (cx, pos);
    if (horizontal)
    {
        // A tapered, slightly ragged painted stroke; the handle still marks the value.
        juce::Path brush;
        brush.startNewSubPath ((float) x, cy - 0.4f);
        brush.cubicTo (x + w * 0.35f, cy - 1.0f, x + w * 0.68f, cy - 2.6f, (float) (x + w), cy - 5.1f);
        brush.lineTo (x + w - 2.0f, cy - 2.7f); brush.lineTo ((float) (x + w), cy - 1.8f);
        brush.lineTo (x + w - 1.0f, cy + 4.2f); brush.lineTo (x + w - 7.0f, cy + 3.3f);
        brush.cubicTo (x + w * 0.67f, cy + 2.3f, x + w * 0.30f, cy + 1.0f, (float) x, cy + 0.4f);
        brush.closeSubPath();
        g.setColour (theme::logo.withAlpha (0.27f)); g.fillPath (brush);
        { juce::Graphics::ScopedSaveState save (g);
          g.reduceClipRegion (juce::Rectangle<int> (x, y, juce::jmax (0, juce::roundToInt (pos - x)), h));
          g.setGradientFill (juce::ColourGradient (theme::logo, (float) x, cy, theme::ice.withAlpha (0.85f), (float) (x + w), cy, false));
          g.fillPath (brush); }
        g.setColour (theme::logo.withAlpha (0.45f));
        g.drawLine ((float) x, cy, (float) (x + w - 5), cy - 1.1f, 0.6f);
    }
    else
    {
        const juce::Rectangle<float> track (cx - 2, (float) y, 4, (float) h);
        g.setColour (juce::Colour (0xff050f2b)); g.fillRoundedRectangle (track, 2);
        g.setColour (theme::text.withAlpha (0.65f)); g.drawRoundedRectangle (track, 2, 0.8f);
        g.setColour (colour.withAlpha (0.85f)); g.drawLine (cx, pos, cx, (float) (y + h), 2.0f);
    }
    const int variant = (int) slider.getProperties().getWithDefault ("faderVariant", 1);
    auto handle = horizontal ? juce::Rectangle<float> (7, 16).withCentre (c)
        : (variant == 1 ? juce::Rectangle<float> (5, 15) : variant == 2 ? juce::Rectangle<float> (10, 10) : juce::Rectangle<float> (14, 4)).withCentre (c);
    if (! horizontal && (bool) slider.getProperties()["centreDetent"])
    {
        g.setColour (theme::text.withAlpha (0.75f));
        g.drawLine (cx - 9, cy, cx - 4, cy, 0.9f); g.drawLine (cx + 4, cy, cx + 9, cy, 0.9f);
    }
    g.setGradientFill (juce::ColourGradient (theme::ice, handle.getTopLeft(), colour, handle.getBottomRight(), false));
    if (! horizontal && variant == 2)
    { g.fillEllipse (handle); g.setColour (theme::ice); g.drawEllipse (handle, 0.8f); }
    else { g.fillRoundedRectangle (handle, 2); g.setColour (theme::ice); g.drawRoundedRectangle (handle, 2, 0.8f); }
}

void FazerLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    g.setColour (theme::blue.withAlpha (down ? 0.4f : over ? 0.22f : 0.08f));
    g.fillRoundedRectangle (b.getLocalBounds().toFloat().reduced (1), 9);
}
void FazerLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setColour (theme::ice); g.setFont (light (20));
    g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
}

void FazerLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
{
    const auto style = b.getProperties()["style"].toString();
    const bool on = b.getToggleState();
    auto r = b.getLocalBounds().toFloat();

    if (style == "power")
    {
        const auto c = r.getCentre(); const float rad = juce::jmin (r.getWidth(), r.getHeight()) * 0.5f - 4.0f;
        g.setColour (on ? theme::ice : theme::text.withAlpha (over ? 0.6f : 0.35f));
        juce::Path icon;
        icon.startNewSubPath (-0.46f, -0.70f);
        icon.cubicTo (-1.00f, -0.42f, -1.10f, 0.45f, -0.48f, 0.82f);
        icon.cubicTo (0.04f, 1.10f, 0.87f, 0.63f, 0.91f, 0.03f);
        icon.cubicTo (0.95f, -0.27f, 0.82f, -0.48f, 0.60f, -0.66f);
        icon.applyTransform (juce::AffineTransform::scale (rad * 0.83f).translated (c.x, c.y));
        juce::Path stem; stem.startNewSubPath (c.x + 0.7f, c.y - rad * 0.92f);
        stem.cubicTo (c.x - 0.7f, c.y - rad * 0.68f, c.x - 1.2f, c.y - rad * 0.39f, c.x - 2.2f, c.y - rad * 0.14f);
        const auto paint = on ? theme::logo : theme::text;
        g.setColour (paint.withAlpha (on ? 0.18f : 0.12f));
        g.strokePath (icon, juce::PathStrokeType (8.0f));
        // Uneven overlapping bristles give the stroke a dry painted edge.
        if (powerStrands.empty() || powerRadius != rad)
        {
            powerStrands.clear(); powerRadius = rad;
            const float arcLength = icon.getLength();
            for (int bristle = 0; bristle < 9; ++bristle)
            {
                juce::Path strand;
                const float offset = (bristle - 4) * 0.55f;
                for (int point = 0; point <= 90; ++point)
                {
                    const float t = point / 90.0f;
                    auto at = icon.getPointAlongPath (arcLength * t);
                    auto next = icon.getPointAlongPath (juce::jmin (arcLength, arcLength * t + 0.2f));
                    auto tangent = next - at;
                    const float length = juce::jmax (0.001f, tangent.getDistanceFromOrigin());
                    at += juce::Point<float> (-tangent.y, tangent.x) * ((offset + 0.22f * std::sin (point * 1.7f + bristle)) / length);
                    if (point == 0) strand.startNewSubPath (at); else strand.lineTo (at);
                }
                powerStrands.push_back (std::move (strand));
            }
        }
        for (int bristle = 0; bristle < (int) powerStrands.size(); ++bristle)
        {
            g.setColour (paint.withAlpha (on ? 0.6f + 0.04f * (bristle % 4) : 0.25f));
            g.strokePath (powerStrands[(size_t) bristle], juce::PathStrokeType (bristle % 3 == 0 ? 0.7f : 1.1f));
        }
        juce::Path paintedStem;
        paintedStem.startNewSubPath (c.x + 1.2f, c.y - rad * 0.99f);
        paintedStem.lineTo (c.x + 2.7f, c.y - rad * 0.71f);
        paintedStem.lineTo (c.x + 0.2f, c.y - rad * 0.14f);
        paintedStem.lineTo (c.x - 3.1f, c.y - rad * 0.10f);
        paintedStem.lineTo (c.x - 1.6f, c.y - rad * 0.79f);
        paintedStem.closeSubPath();
        g.setColour (paint.withAlpha (on ? 0.92f : 0.35f)); g.fillPath (paintedStem);
        g.setColour (theme::ice.withAlpha (on ? 0.28f : 0.08f));
        g.strokePath (stem, juce::PathStrokeType (0.7f));
        return;
    }

    if (style == "link")
    {
        auto p = r.reduced (1.0f); const auto c = p.getCentre();
        if (on) blob (g, c, 20, theme::blue, 0.35f);
        g.setColour (theme::blue.withAlpha (on ? 0.24f : 0.08f)); g.fillRoundedRectangle (p, 8);
        edgeRect (g, p, 8, 0.8f);
        g.setColour (on ? theme::ice : theme::text.withAlpha (0.4f));
        g.drawRoundedRectangle (c.x - 10, c.y - 2, 13, 8, 4, 1.3f);
        g.drawRoundedRectangle (c.x - 3, c.y - 7, 13, 8, 4, 1.3f);
        g.drawLine (c.x - 4, c.y + 1, c.x + 4, c.y - 3, 1.3f);
        return;
    }

    if (style == "switch")   // two-position: left label when off, right label when on
    {
        auto p = r.reduced (1.0f);
        const float rad = p.getHeight() * 0.5f;
        edgeRect (g, p, rad, over ? 0.85f : kLineAlpha);
        auto leftHalf = p.withWidth (p.getWidth() * 0.5f), rightHalf = p.withTrimmedLeft (p.getWidth() * 0.5f);
        const auto act = on ? rightHalf : leftHalf;
        blob (g, act.getCentre(), act.getWidth() * 0.55f, theme::violet, 0.22f);
        g.setColour (theme::violet.withAlpha (0.38f));
        g.fillRoundedRectangle (act, rad);
        g.setFont (withSpacing (regular (12.0f), 0.06f));
        g.setColour (on ? theme::text.withAlpha (0.5f) : theme::ice);
        g.drawText (b.getProperties()["left"].toString(), leftHalf, juce::Justification::centred);
        g.setColour (on ? theme::ice : theme::text.withAlpha (0.5f));
        g.drawText (b.getProperties()["right"].toString(), rightHalf, juce::Justification::centred);
        return;
    }

    if (style == "pill")
    {
        auto p = r.reduced (1.0f);
        if (on)
        {
            blob (g, p.getCentre(), p.getWidth() * 0.75f, theme::violet, 0.30f);
            g.setColour (theme::blue.withAlpha (0.15f));
            g.fillRoundedRectangle (p, p.getHeight() * 0.5f);
        }
        edgeRect (g, p, p.getHeight() * 0.5f, on ? 0.9f : (over ? 0.85f : kLineAlpha), on ? theme::ice : kLine);
        g.setFont (withSpacing (regular (14.0f), 0.08f));
        g.setColour (on ? theme::ice : theme::text.withAlpha (over ? 0.8f : 0.55f));
        blob (g, { p.getX() + 22, p.getCentreY() }, 10, theme::logo, on ? 0.6f : 0.0f);
        g.setColour (on ? theme::ice : theme::haze); g.fillEllipse (p.getX() + 18, p.getCentreY() - 4, 8, 8);
        g.drawText (b.getButtonText().toUpperCase(), p.withTrimmedLeft (30), juce::Justification::centred);
        return;
    }

    // module header: glowing dot + lowercase title
    const float d = 10.0f;
    const auto dot = juce::Rectangle<float> (d, d).withCentre ({ r.getX() + 12.0f, r.getY() + 13.0f });
    if (on) { blob (g, dot.getCentre(), 12.0f, theme::logo, 0.7f); g.setColour (theme::ice); g.fillEllipse (dot.reduced (1.0f)); }
    else    { g.setColour (theme::text.withAlpha (over ? 0.6f : 0.35f)); g.drawEllipse (dot, 1.2f); }
    g.setFont (withSpacing (regular (14.0f), 0.14f));
    g.setColour (theme::text.withAlpha (on ? 0.92f : (over ? 0.6f : 0.42f)));
    g.drawText (b.getButtonText().toUpperCase(), r.withTrimmedTop (29.0f), juce::Justification::centred);
    const auto symbol = b.getButtonText(); const float cx = r.getCentreX(), cy = r.getY() + 12;
    juce::Path glyph;
    if (symbol == "distort")
    {
        glyph.startNewSubPath (cx - 13, cy);
        for (int i = 1; i <= 40; ++i) { float t = i / 40.0f; glyph.lineTo (cx - 13 + t * 26, cy + std::sin (t * juce::MathConstants<float>::twoPi * 2.5f) * 5); }
    }
    else if (symbol == "filter")
    { glyph.startNewSubPath (cx - 14, cy + 3); glyph.lineTo (cx + 14, cy + 3); glyph.startNewSubPath (cx - 11, cy + 7); glyph.cubicTo (cx - 4, cy + 4, cx - 3, cy - 10, cx + 2, cy - 7); glyph.cubicTo (cx + 6, cy - 7, cx + 7, cy + 3, cx + 12, cy + 6); }
    else if (symbol == "compress") glyph.addEllipse (cx - 8, cy - 8, 16, 16);
    else if (symbol == "pulse")
    { for (int i = 0; i < 6; ++i) { float h = i < 3 ? 4.0f + i * 4 : 16.0f - (i - 2) * 4; glyph.startNewSubPath (cx - 9 + i * 3.6f, cy + 7); glyph.lineTo (cx - 9 + i * 3.6f, cy + 7 - h); } }
    else if (symbol == "echo") { glyph.addEllipse (cx - 13, cy - 8, 16, 16); glyph.addEllipse (cx - 3, cy - 8, 16, 16); }
    else if (symbol == "space")
    { glyph.addEllipse (cx - 4, cy - 4, 8, 8); glyph.addCentredArc (cx, cy, 8, 8, 0, 0.35f, 2.7f, true); glyph.addCentredArc (cx, cy, 12, 12, 0, 3.5f, 5.8f, true); }
    g.strokePath (glyph, juce::PathStrokeType (0.9f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

//============================================================================== knob
Knob::Knob (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& l) : label (l), paramId (id), parameter (s.getParameter (id))
{
    slider.setName (id);
    slider.setTooltip (s.getParameter (id)->getName (64));
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (kStart, kEnd, true);
    slider.setMouseDragSensitivity (220);
    slider.setVelocityBasedMode (false);
    slider.setDoubleClickReturnValue (true, (double) s.getParameter (id)->convertFrom0to1 (s.getParameter (id)->getDefaultValue()));
    slider.onValueChange = [this] { if (slider.isMouseOver() || slider.hasKeyboardFocus (true)) lastAdjustment = juce::Time::getMillisecondCounter(); repaint(); };
    slider.onDragStart = [this] { adjusting = true; repaint(); };
    slider.onDragEnd = [this] { adjusting = false; lastAdjustment = juce::Time::getMillisecondCounter(); repaint(); };
    slider.addMouseListener (this, false);
    addAndMakeVisible (slider);
    attach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, id, slider);
    slider.setPopupDisplayEnabled (false, false, nullptr);
}

void Knob::setBipolar (const juce::String& l, const juce::String& r)
{
    slider.getProperties().set ("bipolar", true);
    endL = l; endR = r;
}

void Knob::setFader (bool isHorizontal)
{
    fader = true; horizontal = isHorizontal;
    slider.setSliderStyle (horizontal ? juce::Slider::LinearHorizontal : juce::Slider::LinearVertical);
}
void Knob::resized()
{
    auto r = getLocalBounds();
    if (horizontal) slider.setBounds (0, 14, getWidth() - 48, 26);
    else slider.setBounds (r.removeFromTop (r.getHeight() - (fader ? 44 : compact ? 18 : 30)));
}
void Knob::paint (juce::Graphics& g)
{
    auto* lf = dynamic_cast<FazerLookAndFeel*> (&getLookAndFeel());
    if (lf == nullptr) return;
    g.setColour (theme::text); g.setFont (withSpacing (lf->light (15.0f), 0.10f));
    const auto name = label.toUpperCase();
    juce::String value;
    if (paramId == ids::cutoff || paramId == ids::inTrim || paramId == ids::outTrim || paramId == ids::reverbDecay)
        value = parameter->getText (parameter->convertTo0to1 ((float) slider.getValue()), 64);
    else if (paramId == ids::width) value = juce::String (juce::roundToInt (slider.getValue() * 100)) + "%";
    else value = juce::String (juce::roundToInt (slider.getValue() * 100)) + "%";
    if (horizontal)
    {
        g.drawText (name, 0, 0, 70, 14, juce::Justification::centredLeft);
        g.drawText (value, getWidth() - 44, 14, 44, 26, juce::Justification::centredRight);
    }
    else if (compact)
    {
        const auto text = isValueVisible() ? value : name;
        g.drawFittedText (text, 0, getHeight() - 18, getWidth(), 18, juce::Justification::centred, 1, 0.65f);
    }
    else
    {
        const int y = getHeight() - (fader ? 44 : compact ? 18 : 30);
        g.drawFittedText (valueSwap && isValueVisible() ? value : name, 0, y, getWidth(), 18, juce::Justification::centred, 1, 0.65f);
        g.setFont (lf->light (fader ? 16.0f : 13.0f));
        if (endL.isNotEmpty() && ! fader)
            g.drawText (endL.toUpperCase() + "   " + endR.toUpperCase(), 0, y + 16, getWidth(), 14, juce::Justification::centred);
        else if (! valueSwap) g.drawFittedText (value, 0, y + 18, getWidth(), 18, juce::Justification::centred, 1, 0.6f);
    }
}

//============================================================================== rate stepper
RateStepper::RateStepper (juce::AudioProcessorValueTreeState& s, const juce::String& id)
{
    setName (id);
    param = s.getParameter (id);
    jassert (param != nullptr);
    for (auto* b : { &left, &right }) { b->setMouseCursor (juce::MouseCursor::PointingHandCursor); addAndMakeVisible (*b); }
    left.onClick  = [this] { step (-1); };
    right.onClick = [this] { step (1); };
    startTimerHz (15);
}
RateStepper::~RateStepper() { stopTimer(); }

void RateStepper::step (int dir)
{
    auto* choice = dynamic_cast<juce::AudioParameterChoice*> (param);
    if (choice == nullptr) return;
    const int next = juce::jlimit (0, choice->choices.size() - 1, choice->getIndex() + dir);
    param->beginChangeGesture();
    param->setValueNotifyingHost (param->convertTo0to1 ((float) next));
    param->endChangeGesture();
    repaint();
}

void RateStepper::resized()
{
    auto r = getLocalBounds();
    left.setBounds (r.removeFromLeft (34));
    right.setBounds (r.removeFromRight (34));
}

void RateStepper::paint (juce::Graphics& g)
{
    auto* lf = dynamic_cast<FazerLookAndFeel*> (&getLookAndFeel());
    auto outer = getLocalBounds().toFloat().reduced (1);
    edgeRect (g, outer, 14);
    auto r = outer.withTrimmedLeft (34).withTrimmedRight (34);
    juce::String text = "?";
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (param)) text = choice->getCurrentChoiceName();
    if (lf != nullptr) g.setFont (withSpacing (lf->regular (16.0f), 0.02f));
    g.setColour (theme::ice.withAlpha (0.92f));
    g.drawText (text, r, juce::Justification::centred);
}

void RateStepper::timerCallback()
{
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (param))
        if (choice->getIndex() != shownIndex) { shownIndex = choice->getIndex(); repaint(); }
}

//============================================================================== editor
FazercrushEditor::FazercrushEditor (FazercrushProcessor& p)
    : AudioProcessorEditor (p), proc (p), initialWidth (ResizeCorner::nearestPreset (p.getSavedEditorWidth())),
      tube (p.apvts, ids::tube, "tube"), mag (p.apvts, ids::mag, "mag"),
      cutoff (p.apvts, ids::cutoff, "cutoff"), resonance (p.apvts, ids::resonance, "res"),
      amount (p.apvts, ids::amount, "amount"), pulseAmt (p.apvts, ids::pulseAmt, "amount"),
      spaceAmt (p.apvts, ids::reverbAmt, "amount"), spaceDecay (p.apvts, ids::reverbDecay, "decay"),
      spaceTone (p.apvts, ids::reverbTone, "shape"),
      slap (p.apvts, ids::delaySlap, "slap"), delay (p.apvts, ids::delayAmt, "delay"),
      inTrim (p.apvts, ids::inTrim, "in trim"), outTrim (p.apvts, ids::outTrim, "out trim"),
      width (p.apvts, ids::width, "width"), mix (p.apvts, ids::mix, "mix"),
      pulseRate (p.apvts, ids::pulseRate), delayRate (p.apvts, ids::delayRate)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (canvas);
    canvas.setInterceptsMouseClicks (false, true);
    canvas.setBounds (0, 0, W, H);
    for (auto* k : { &tube, &mag, &cutoff, &resonance, &amount, &pulseAmt, &spaceAmt, &slap, &delay }) k->setFader();
    mix.setFader (true);
    for (auto* k : { &tube, &mag, &cutoff, &resonance, &amount, &pulseAmt, &spaceAmt, &spaceDecay, &slap, &delay }) k->setValueSwap();
    for (auto* k : { &inTrim, &outTrim, &width }) k->setCompact();
    cutoff.slider.getProperties().set ("centreDetent", true);
    mag.slider.getProperties().set ("violet", true);
    cutoff.slider.getProperties().set ("violet", true);
    amount.slider.getProperties().set ("violet", true);
    delay.slider.getProperties().set ("violet", true);
    cutoff.setBipolar ("lp", "hp");
    spaceTone.setBipolar ("dark", "light");
    inTrim.setBipolar(); outTrim.setBipolar();
    width.setBipolar();

    for (auto* k : { &tube, &mag, &cutoff, &resonance, &amount, &pulseAmt, &spaceAmt, &spaceDecay, &spaceTone,
                     &slap, &delay, &inTrim, &outTrim, &width, &mix })
        canvas.addAndMakeVisible (k);
    canvas.addAndMakeVisible (pulseRate);
    canvas.addAndMakeVisible (delayRate);

    auto setup = [this, &p] (juce::ToggleButton& b, const juce::String& text, const char* style, const char* paramId)
    {
        b.setName (paramId);
        b.setButtonText (text);
        b.getProperties().set ("style", style);
        b.setClickingTogglesState (juce::String (style) != "switch");
        b.setMouseCursor (juce::MouseCursor::PointingHandCursor);
        canvas.addAndMakeVisible (b);
        buttonAttachments.push_back (std::make_unique<BA> (p.apvts, paramId, b));
    };
    setup (distOn, "distort", "header", ids::distOn);
    setup (filterOn, "filter", "header", ids::filterOn);
    setup (compOn, "compress", "header", ids::compOn);
    setup (pulseOn, "pulse", "header", ids::pulseOn);
    setup (spaceOn, "space", "header", ids::reverbOn);
    setup (echoOn, "echo", "header", ids::delayOn);
    setup (soften, "soften", "pill", ids::autoGain);
    setup (preDist, "pre dist", "pill", ids::filterPre);
    preDist.setTooltip ("on: filter before tube / mag; off: filter after tube / mag");
    setup (compMode, "mode", "switch", ids::compMode);
    setup (spaceMode, "space mode", "switch", ids::spaceMod);
    setup (link, "link", "link", ids::trimLink);
    setup (order, "order", "switch", ids::dazeFirst);
    setup (power, "power", "power", ids::power);
    compMode.getProperties().set ("left", "SMOOTH");
    compMode.getProperties().set ("right", "PUNCHY");
    compMode.setTooltip ("smooth: LA-2A style, gentle and even.  punchy: 1176 style, fast and aggressive");
    spaceMode.getProperties().set ("left", "CLEAN");
    spaceMode.getProperties().set ("right", "MOD");
    spaceMode.setTooltip ("clean: plain plate.  mod: modulated plate with a slow stereo chorus");
    order.getProperties().set ("left", juce::String (juce::CharPointer_UTF8 ("crush \xe2\x86\x92 daze")));
    order.getProperties().set ("right", juce::String (juce::CharPointer_UTF8 ("daze \xe2\x86\x92 crush")));
    soften.setTooltip ("compensates for added gain from tube / mag");
    link.setTooltip ("in trim is compensated after the effects, so driving harder doesn't get louder");

    // Clicking a control never takes keyboard focus away from the host, so the space bar
    // (play/stop) and other DAW shortcuts keep working after touching the plugin.
    std::function<void (juce::Component&)> noClickFocus = [&] (juce::Component& c)
    {
        c.setMouseClickGrabsKeyboardFocus (false);
        for (auto* child : c.getChildren()) noClickFocus (*child);
    };
    buildBackground();
    setResizable (false, false);   // sizes come from the corner menu only (Small / Medium / Large)
    sizeCorner = std::make_unique<ResizeCorner> (this, [this] (int w) { setToPresetWidth (w); });
    addAndMakeVisible (*sizeCorner);
    setSize (initialWidth, juce::roundToInt (initialWidth * (double) H / W));   // last size this session / user used
    sizeRestored = true;   // from here on, resizes are the user's and get remembered
    noClickFocus (*this);   // after creating the size button, so it's covered too
    startTimerHz (30);
}

FazercrushEditor::~FazercrushEditor() { if (sizeRestored) proc.saveEditorWidthForNewInstances (getWidth()); stopTimer(); setLookAndFeel (nullptr); }

juce::Rectangle<int> FazercrushEditor::module (int i) const
{
    static const juce::Rectangle<int> bounds[] = {
        { 22, 152, 158, 332 }, { 180, 152, 186, 332 }, { 366, 152, 150, 332 },
        { 516, 152, 150, 332 }, { 700, 152, 164, 332 }, { 864, 152, 154, 332 }
    };
    return bounds[juce::jlimit (0, 5, i)];
}
void FazercrushEditor::buildBackground()
{
    headerArt = juce::ImageCache::getFromMemory (BinaryData::Fazercrush_png, BinaryData::Fazercrush_pngSize);
    auto lettering = [this] (juce::Rectangle<int> bounds)
    {
        juce::Image result (juce::Image::ARGB, bounds.getWidth(), bounds.getHeight(), true);
        for (int y = 0; y < result.getHeight(); ++y) for (int x = 0; x < result.getWidth(); ++x)
        {
            const int sx = bounds.getX() + x, sy = bounds.getY() + y;
            auto col = headerArt.getPixelAt (sx, sy);
            int green[25], n = 0;
            for (int dy : { -20, -10, 0, 10, 20 }) for (int dx : { -20, -10, 0, 10, 20 })
                green[n++] = headerArt.getPixelAt (juce::jlimit (0, headerArt.getWidth()-1, sx+dx), juce::jlimit (0, headerArt.getHeight()-1, sy+dy)).getGreen();
            std::sort (green, green + 25);
            const float alpha = juce::jlimit (0.0f, 1.0f, (col.getGreen() - green[12] - 8.0f) / 80.0f);
            result.setPixelAt (x, y, col.withAlpha (alpha));
        }
        return result;
    };
    wordmark = lettering ({ 20, 24, 590, 94 });
    crushLettering = lettering ({ 28, 118, 642, 29 });
    dazeLettering = lettering ({ 690, 105, 335, 42 });
    background = juce::Image (juce::Image::RGB, W * 2, H * 2, true);
    juce::Graphics g (background); g.addTransform (juce::AffineTransform::scale (2));
    g.fillAll (juce::Colour (0xff101e40));
    blob (g, { 570, 10 }, 300, juce::Colour (0xff429dd7), 0.6f);
    blob (g, { 1040, 40 }, 280, theme::violet, 0.55f);
    blob (g, { 180, 500 }, 300, theme::blue, 0.4f);
    blob (g, { 350, 210 }, 280, theme::blue, 0.20f);
    blob (g, { 900, 650 }, 260, theme::logo, 0.45f);
    // the background artwork (2080 x 1160, i.e. the 1040 x 580 design at 2x); the gradient above
    // is only a fallback in case the image ever fails to load
    const auto art = juce::ImageCache::getFromMemory (BinaryData::Background_jpg, BinaryData::Background_jpgSize);
    if (art.isValid()) { g.setOpacity (1.0f); g.drawImage (art, juce::Rectangle<float> (0, 0, (float) W, (float) H)); }
    grain = juce::Image (juce::Image::ARGB, W * 2, H * 2, true);
    juce::Random rng (1234); juce::Image::BitmapData px (grain, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < px.height; ++y) for (int x = 0; x < px.width; ++x)
    { auto v = (juce::uint8) rng.nextInt (256); px.setPixelColour (x, y, juce::Colour (v, v, v, (juce::uint8) rng.nextInt (30))); }
}
void FazercrushEditor::paint (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / W));
    g.drawImage (background, juce::Rectangle<float> (0, 0, W, H));
    g.drawImage (grain, juce::Rectangle<float> (0, 0, W, H));
    g.setOpacity (1.0f);
    g.saveState(); g.addTransform (juce::AffineTransform::translation (20, 14));
    juce::DropShadow (theme::logo.withAlpha (0.25f), 8, {}).drawForImage (g, wordmark);
    g.setOpacity (1.0f); g.drawImageAt (wordmark, 0, 0); g.restoreState();
    g.drawImageAt (crushLettering, 28, 118);
    g.drawImageAt (dazeLettering, 690, 105);
    paintStatic (g);
}
float FazercrushEditor::moduleAlpha (int i) const
{
    const juce::Button* toggles[] = { &distOn, &filterOn, &compOn, &pulseOn, &spaceOn, &echoOn };
    if (! power.getToggleState()) return 0.25f;
    return toggles[juce::jlimit (0, 5, i)]->getToggleState() ? 1.0f : 0.38f;
}
void FazercrushEditor::paintStatic (juce::Graphics& g)
{
    // Borders fade half as far as the controls (split the difference with fully on).
    auto borderAlpha = [this] (int i) { return 0.5f * (1.0f + moduleAlpha (i)); };
    // Group outlines (no tint: the background shows through), drawn one module column at a time
    // so an inactive module's stretch of the outline fades with its controls.
    for (int i = 0; i < 6; ++i)
    {
        const auto col = module (i);
        const bool firstInGroup = (i == 0 || i == 4), lastInGroup = (i == 3 || i == 5);
        const auto group = (i < 4 ? crushGroup : dazeGroup).toFloat();
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (col.getX() - (firstInGroup ? 4 : 0), col.getY() - 4,
                            col.getWidth() + (firstInGroup ? 4 : 0) + (lastInGroup ? 4 : 0), col.getHeight() + 8);
        edgeRect (g, group.reduced (0.5f), 6, kLineAlpha * borderAlpha (i));
    }
    // Dividers fade only when both neighbouring modules are inactive; title rules follow their module.
    const int dividerX[] = { 180, 366, 516, 864 }, leftOf[] = { 0, 1, 2, 4 };
    for (int d = 0; d < 4; ++d)
        edgeLine (g, (float) dividerX[d], 160, (float) dividerX[d], 476,
                  kLineAlpha * juce::jmax (borderAlpha (leftOf[d]), borderAlpha (leftOf[d] + 1)));
    for (int i = 0; i < 6; ++i) { auto r = module (i); edgeLine (g, (float) r.getX() + 10, 211, (float) r.getRight() - 10, 211, kLineAlpha * borderAlpha (i)); }

    g.setFont (withSpacing (lnf.light (14), 0.12f)); g.setColour (theme::text);
    g.drawText ("AS.AUDIO  |  V" + juce::String (JucePlugin_VersionString), 850, 70, 160, 24, juce::Justification::centredRight);

    g.setFont (lnf.light (13)); g.drawText ("ROUTING", 739, 502, 130, 16, juce::Justification::centredLeft);
    for (int x : { 260, 391, 714, 934 }) edgeLine (g, (float) x, 514, (float) x, 562);
    // Curves are schematic artwork; they do not claim to be frequency or gain meters.
    // Approved Filter A and Distort B artwork (schematic, not live meters).
    // Each module's schematic artwork fades with the module, like its controls.
    auto fadeLayer = [&g] (float a) { if (a < 0.999f) g.beginTransparencyLayer (a); };
    auto endLayer  = [&g] (float a) { if (a < 0.999f) g.endTransparencyLayer(); };
    const float filterA = moduleAlpha (1), distA = moduleAlpha (0), compA = moduleAlpha (2), pulseA = moduleAlpha (3);
    fadeLayer (filterA);
    g.setFont (lnf.light (12)); g.setColour (theme::text.withAlpha (0.75f));
    g.drawText ("HP", 190, 215, 24, 16, juce::Justification::centred);
    g.drawText ("LP", 190, 398, 24, 16, juce::Justification::centred);
    juce::Path upper, lower;
    upper.startNewSubPath (192, 309); upper.cubicTo (214, 297, 218, 247, 245, 226);
    lower.startNewSubPath (192, 313); lower.cubicTo (214, 325, 218, 375, 245, 396);
    g.setColour (theme::violet); g.strokePath (upper, juce::PathStrokeType (1.2f));
    g.setColour (theme::logo); g.strokePath (lower, juce::PathStrokeType (1.2f));
    g.setColour (theme::text.withAlpha (0.6f)); g.drawLine (189, 311, 204, 311, 0.9f);
    endLayer (filterA);
    fadeLayer (distA);
    for (int row = 0; row < 10; ++row)
    {
        const float y = 231 + row * 17.6f, drive = 1.0f + (9 - row) * 0.35f;
        juce::Path wave;
        for (int i = 0; i <= 70; ++i)
        {
            const float t = i / 70.0f;
            const float v = std::tanh (std::sin (t * juce::MathConstants<float>::twoPi) * drive);
            const juce::Point<float> at (89.5f + t * 24, y - v * 4.5f);
            if (i == 0) wave.startNewSubPath (at); else wave.lineTo (at);
        }
        g.setColour (theme::violet.interpolatedWith (theme::logo, row / 9.0f).withAlpha (0.85f));
        g.strokePath (wave, juce::PathStrokeType (1.0f));
    }
    endLayer (distA);
    // Reference-inspired compression schematic: the final fifth rises vertically
    // beyond the knee, reflecting the increasingly steep upper compression range.
    constexpr float graphicTop = 222.0f, graphicBottom = 400.0f, compRight = 431.0f;
    const float kneeY = graphicBottom - (graphicBottom - graphicTop) * 0.8f;
    fadeLayer (compA);
    blob (g, { compRight - 2, (graphicTop + kneeY) * 0.5f }, 30, theme::violet, 0.28f);
    const float windowScale = (float) getWidth() / W;
    const float lineHeight = juce::jmax (0.9f, 1.0f / windowScale);
    for (int i = 0; i < 40; ++i)
    {
        const float y = graphicTop + (graphicBottom - graphicTop) * i / 39.0f;
        const float upper = 1.0f - juce::jlimit (0.0f, 1.0f, (y - kneeY) / 65.0f);
        const float alpha = 0.08f + 0.65f * upper;
        g.setGradientFill (juce::ColourGradient (theme::logo.withAlpha (0.0f), 378, y,
                           theme::ice.withAlpha (alpha), compRight, y, false));
        const float alignedY = (std::floor (y * windowScale) + 0.5f) / windowScale;
        g.fillRect (juce::Rectangle<float> (378, alignedY - lineHeight * 0.5f, compRight - 378, lineHeight));
    }
    juce::Path comp; comp.startNewSubPath (378, graphicBottom);
    comp.cubicTo (391, 346, 407, kneeY + 13, compRight, kneeY);
    comp.lineTo (compRight, graphicTop);
    g.setColour (theme::logo.withAlpha (0.12f)); g.strokePath (comp, juce::PathStrokeType (7.0f));
    g.setColour (theme::logo.withAlpha (0.26f)); g.strokePath (comp, juce::PathStrokeType (3.0f));
    g.setGradientFill (juce::ColourGradient (theme::violet, 378, graphicBottom, theme::ice, compRight, graphicTop, false));
    g.strokePath (comp, juce::PathStrokeType (1.1f));
    endLayer (compA);
    fadeLayer (pulseA);
    // Align the first/last Pulse bars with the actual slider track, including bar thickness.
    for (int i = 0; i < 16; ++i)
    {
        const float y = graphicTop + 1.5f + i * (graphicBottom - graphicTop - 3.0f) / 15.0f;
        const float w = 3 + 39 * std::exp (-std::pow ((i - 8.0f) / 3.0f, 2.0f));
        blob (g, { 561, y }, w, theme::blue, 0.23f);
        g.setColour (juce::Colour (0xff6bd3ff)); g.fillRoundedRectangle (561 - w / 2, y - 1.5f, w, 3, 1.5f);
    }
    endLayer (pulseA);

    for (auto* k : { &tube, &mag, &cutoff, &resonance, &amount, &pulseAmt, &spaceAmt, &spaceDecay, &spaceTone,
                     &slap, &delay, &inTrim, &outTrim, &width, &mix })
    {
        juce::Graphics::ScopedSaveState save (g);
        const auto origin = k->getPosition() + k->slider.getPosition();
        g.addTransform (juce::AffineTransform::translation ((float) origin.x, (float) origin.y));
        lnf.drawSliderHalos (g, k->slider, k->getAlpha() * k->slider.getAlpha());
    }
    if (power.getToggleState())
        blob (g, power.getBounds().toFloat().getCentre(), 37.7f, theme::logo, 0.45f);

}
void FazercrushEditor::paintOverChildren (juce::Graphics&) {}
void FazercrushEditor::resized()
{
    canvas.setTransform (juce::AffineTransform::scale ((float) getWidth() / W));
    if (sizeRestored) proc.rememberEditorWidth (getWidth());
    if (sizeCorner != nullptr)
    {
        const int s = juce::jmax (22, juce::roundToInt (24.0 * getWidth() / 900.0));   // a comfortable click target at every size
        sizeCorner->setBounds (getWidth() - s - 2, getHeight() - s - 2, s, s);
        sizeCorner->toFront (false);
    }
    juce::ToggleButton* headers[] = { &distOn, &filterOn, &compOn, &pulseOn, &spaceOn, &echoOn };
    for (int i = 0; i < 6; ++i) { auto r = module (i); headers[i]->setBounds (r.getX() + 8, 157, r.getWidth() - 16, 48); }
    auto fader = [] (Knob& k, int x) { k.setBounds (x - 33, 211, 66, 243); };
    fader (tube, 69); fader (mag, 134); fader (cutoff, 274); fader (resonance, 333);
    fader (amount, 472); fader (pulseAmt, 625); fader (spaceAmt, 747); fader (slap, 906); fader (delay, 976);
    soften.setBounds (43, 440, 119, 31); preDist.setBounds (215, 440, 127, 31); compMode.setBounds (374, 440, 133, 31); spaceMode.setBounds (715, 440, 134, 31);
    pulseRate.setBounds (526, 440, 131, 31); delayRate.setBounds (872, 440, 137, 31);
    spaceDecay.setBounds (790, 248, 65, 82); spaceTone.setBounds (790, 344, 65, 82);
    inTrim.setBounds (45, 500, 70, 64); outTrim.setBounds (172, 500, 72, 64);
    link.setBounds (131, 512, 26, 22); width.setBounds (296, 500, 72, 64);
    mix.setBounds (414, 508, 279, 45); order.setBounds (735, 521, 184, 30); power.setBounds (947, 501, 60, 60);
}

void FazercrushEditor::timerCallback()
{
    const bool on = power.getToggleState();
    auto dim = [on] (juce::Component& c, bool sectionOn) { c.setAlpha (on ? (sectionOn ? 1.0f : 0.38f) : 0.25f); };
    dim (tube, distOn.getToggleState()); dim (mag, distOn.getToggleState()); dim (soften, distOn.getToggleState());
    dim (preDist, filterOn.getToggleState());
    dim (cutoff, filterOn.getToggleState()); dim (resonance, filterOn.getToggleState());
    dim (amount, compOn.getToggleState()); dim (compMode, compOn.getToggleState());
    dim (pulseAmt, pulseOn.getToggleState()); dim (pulseRate, pulseOn.getToggleState());
    dim (spaceAmt, spaceOn.getToggleState()); dim (spaceDecay, spaceOn.getToggleState()); dim (spaceTone, spaceOn.getToggleState()); dim (spaceMode, spaceOn.getToggleState());
    dim (slap, echoOn.getToggleState()); dim (delay, echoOn.getToggleState()); dim (delayRate, echoOn.getToggleState());
    for (auto* c : std::initializer_list<juce::Component*> { &inTrim, &outTrim, &width, &mix, &link, &order })
        c->setAlpha (on ? 1.0f : 0.4f);
    for (auto* b : { &distOn, &filterOn, &compOn, &pulseOn, &spaceOn, &echoOn }) b->setAlpha (on ? 1.0f : 0.4f);

    // out trim ghost marker: effective position once the link compensation is included
    const float inDb = (float) inTrim.slider.getValue(), outDb = (float) outTrim.slider.getValue();
    auto& props = outTrim.slider.getProperties();
    if (link.getToggleState() && std::abs (inDb) > 0.05f)
    {
        const float gpos = juce::jlimit (0.0f, 1.0f, (outDb - inDb + 24.0f) / 48.0f);
        if (std::abs (gpos - lastGhost) > 1.0e-4f) { lastGhost = gpos; props.set ("ghost", (double) gpos); outTrim.slider.repaint(); }
    }
    else if (props.contains ("ghost")) { props.remove ("ghost"); lastGhost = -1.0f; outTrim.slider.repaint(); }

    repaint(); // refresh schematic status indicators after automation

}
