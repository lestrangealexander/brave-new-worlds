// Brave New Worlds — faceplate controls
#include "Widgets.h"

namespace bnw::ui
{
//==============================================================================
FaceLookAndFeel::FaceLookAndFeel()
{
    setColour (juce::PopupMenu::backgroundColourId, col::white);
    setColour (juce::PopupMenu::textColourId, col::ink);
    setColour (juce::PopupMenu::headerTextColourId, col::ink.withAlpha (0.6f));
    setColour (juce::PopupMenu::highlightedBackgroundColourId, col::yellow);
    setColour (juce::PopupMenu::highlightedTextColourId, col::ink);
    setColour (juce::AlertWindow::backgroundColourId, col::white);
    setColour (juce::AlertWindow::textColourId, col::ink);
    setColour (juce::AlertWindow::outlineColourId, col::salmon);
    setColour (juce::TextButton::buttonColourId, col::yellow);
    setColour (juce::TextButton::buttonOnColourId, col::ink);
    setColour (juce::TextButton::textColourOffId, col::ink);
    setColour (juce::TextButton::textColourOnId, col::white);
    setColour (juce::TextEditor::backgroundColourId, col::white);
    setColour (juce::TextEditor::textColourId, col::ink);
    setColour (juce::TextEditor::outlineColourId, col::salmonDk);
    setColour (juce::TextEditor::focusedOutlineColourId, col::ink);
    setColour (juce::TextEditor::highlightColourId, col::yellow);
    setColour (juce::CaretComponent::caretColourId, col::ink);
}

void FaceLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider& s)
{
    const auto& pr = s.getProperties();
    const float bodyR = (float) pr.getWithDefault ("bodyR", 20.0);
    const float ringW = (float) pr.getWithDefault ("ringW", 4.0);
    const bool bipolar = (bool) pr.getWithDefault ("bipolar", false);
    const float cx = (float) x + (float) w * 0.5f, cy = (float) y + (float) h * 0.5f;
    const float a0 = -135.0f, a1 = 135.0f, av = a0 + (a1 - a0) * pos;
    const float rr = bodyR + ringW * 0.5f + std::max (4.0f, bodyR * 0.06f);

    g.setColour (col::salmonDk);
    strokeRound (g, arc (cx, cy, rr, a0, a1), ringW);
    const auto vc = pr["valueColour"];
    g.setColour (vc.isVoid() ? col::white : juce::Colour ((juce::uint32) (juce::int64) vc));
    if (bipolar)
    {
        const float s0 = std::min (0.0f, av), s1 = std::max (0.0f, av);
        if (s1 - s0 > 0.5f)
            strokeRound (g, arc (cx, cy, rr, s0, s1), ringW);
        else
        {
            const auto p = polar (cx, cy, rr, 0.0f);
            g.fillEllipse (p.x - ringW * 0.5f, p.y - ringW * 0.5f, ringW, ringW);
        }
    }
    else if (av - a0 > 0.5f)
        strokeRound (g, arc (cx, cy, rr, a0, av), ringW);

    g.setColour (col::white);
    g.fillEllipse (cx - bodyR, cy - bodyR, 2.0f * bodyR, 2.0f * bodyR);
    const auto p1 = polar (cx, cy, bodyR * 0.42f, av), p2 = polar (cx, cy, bodyR * 0.8f, av);
    g.setColour (col::ink);
    juce::Path ptr;
    ptr.startNewSubPath (p1);
    ptr.lineTo (p2);
    strokeRound (g, ptr, std::max (2.6f, bodyR * 0.06f));
}

juce::Font FaceLookAndFeel::getPopupMenuFont() { return font (Weight::Medium, 14.0f, 0.4f); }

void FaceLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    g.fillAll (col::white);
    g.setColour (col::salmon.withAlpha (0.6f));
    g.drawRect (0, 0, width, height, 1);
}

// tooltips: a small white pill with charcoal text, like the top strip's controls
juce::Rectangle<int> FaceLookAndFeel::getTooltipBounds (const juce::String& tip, juce::Point<int> screenPos, juce::Rectangle<int> parentArea)
{
    const int w = (int) std::ceil (textWidth (font (Weight::SemiBold, 13.0f, 0.4f), tip)) + 24, h = 26;
    return juce::Rectangle<int> (screenPos.x > parentArea.getCentreX() ? screenPos.x - (w + 12) : screenPos.x + 16,
                                 screenPos.y > parentArea.getCentreY() ? screenPos.y - (h + 8) : screenPos.y + 18, w, h)
               .constrainedWithin (parentArea);
}

void FaceLookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& text, int width, int height)
{
    const auto r = juce::Rectangle<float> ((float) width, (float) height);
    g.setColour (col::white);
    g.fillRoundedRectangle (r, (float) height * 0.5f);
    g.setColour (col::ink.withAlpha (0.18f));
    g.drawRoundedRectangle (r.reduced (0.5f), (float) height * 0.5f - 0.5f, 1.0f);
    drawText (g, text, (float) width * 0.5f, (float) height * 0.5f + 13.0f * 0.36f, font (Weight::SemiBold, 13.0f, 0.4f), col::ink);
}

juce::Font FaceLookAndFeel::getAlertWindowTitleFont() { return font (Weight::Bold, 16.0f, 1.2f); }
juce::Font FaceLookAndFeel::getAlertWindowMessageFont() { return font (Weight::Medium, 14.0f); }
juce::Font FaceLookAndFeel::getAlertWindowFont() { return font (Weight::Medium, 14.0f); }
juce::Font FaceLookAndFeel::getTextButtonFont (juce::TextButton&, int) { return font (Weight::SemiBold, 13.0f, 1.2f); }

void FaceLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bg, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    auto c = bg;
    if (down) c = c.darker (0.08f);
    else if (over) c = c.brighter (0.04f);
    g.setColour (c);
    g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
}

void FaceLookAndFeel::fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor& te)
{
    g.setColour (te.findColour (juce::TextEditor::backgroundColourId).withAlpha (1.0f));
    g.fillRoundedRectangle (0.0f, 0.0f, (float) w, (float) h, std::min (10.0f, (float) h * 0.5f));
}

void FaceLookAndFeel::drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& te)
{
    const auto c = te.findColour (te.hasKeyboardFocus (true) ? juce::TextEditor::focusedOutlineColourId
                                                              : juce::TextEditor::outlineColourId);
    if (c.isTransparent()) return;
    g.setColour (c);
    g.drawRoundedRectangle (0.75f, 0.75f, (float) w - 1.5f, (float) h - 1.5f, std::min (10.0f, (float) h * 0.5f) - 0.75f, 1.5f);
}

//==============================================================================
ValueEntry::ValueEntry()
{
    setJustification (juce::Justification::centred);
    setFont (font (Weight::SemiBold, 14.0f, 0.3f));
    setIndents (6, 0);
    setBorder ({});
    setSelectAllWhenFocused (true);
    setScrollbarsShown (false);
    setPopupMenuEnabled (false);
    setInputRestrictions (16);
    setColour (juce::TextEditor::backgroundColourId, col::white.withAlpha (0.995f));
    setColour (juce::TextEditor::outlineColourId, col::salmonDk);
    setColour (juce::TextEditor::focusedOutlineColourId, col::ink.withAlpha (0.45f));
    setColour (juce::TextEditor::textColourId, col::ink);
    setColour (juce::TextEditor::highlightColourId, col::yellow);
    setColour (juce::TextEditor::highlightedTextColourId, col::ink);
    onReturnKey = [this] { dismiss (true); };
    onEscapeKey = [this] { dismiss (false); };
    onFocusLost = [this] { dismiss (true); };
    setVisible (false);
}

void ValueEntry::open (juce::Rectangle<int> area, const juce::String& text, std::function<void (const juce::String&)> onCommit)
{
    dismiss (true);
    commit = std::move (onCommit);
    setBounds (area);
    setText (text, false);
    setVisible (true);
    toFront (false);
    grabKeyboardFocus();
    selectAll();
}

void ValueEntry::dismiss (bool apply)
{
    if (! isVisible()) return;
    auto cb = std::move (commit);
    commit = nullptr;
    const auto t = getText();
    setVisible (false);
    if (apply && cb != nullptr) cb (t);
}

//==============================================================================
ParamKnob::ParamKnob (const juce::String& n, float bodyRadius, float ringWidth, bool bipolar, float labelBaselineFromCentre,
                      float lSize, float lSpacing, Weight lWeight)
    : name (n), bodyR (bodyRadius), ringW (ringWidth), labelOffset (labelBaselineFromCentre),
      labelSize (lSize), labelSpacing (lSpacing), labelWeight (lWeight)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    slider.setMouseDragSensitivity (240);
    slider.getProperties().set ("bodyR", bodyRadius);
    slider.getProperties().set ("ringW", ringWidth);
    slider.getProperties().set ("bipolar", bipolar);
    slider.setScrollWheelEnabled (true);
    addAndMakeVisible (slider);
    slider.addMouseListener (this, false);
}

ParamKnob::~ParamKnob() { slider.removeMouseListener (this); }

void ParamKnob::placeAt (float cx, float cy)
{
    const float ro = ringOuter();
    const float halfW = std::max (ro, 52.0f);
    const float hgt = ro + labelOffset + 8.0f;
    setBounds (juce::roundToInt (cx - halfW), juce::roundToInt (cy - ro), juce::roundToInt (2.0f * halfW), juce::roundToInt (hgt));
}

void ParamKnob::resized()
{
    const float ro = ringOuter();
    const float cx = (float) getWidth() * 0.5f;
    slider.setBounds (juce::Rectangle<float> (cx - ro, 0.0f, 2.0f * ro, 2.0f * ro).getSmallestIntegerContainer());
}

void ParamKnob::paint (juce::Graphics& g)
{
    const bool touching = slider.isMouseOverOrDragging() || slider.isMouseButtonDown();
    const auto s = touching ? slider.getTextFromValue (slider.getValue()).toUpperCase() : name;
    drawText (g, s, (float) getWidth() * 0.5f, ringOuter() + labelOffset, font (labelWeight, labelSize, labelSpacing), col::ink);
}

//==============================================================================
PillButton::PillButton (const juce::String& label, float textSize, float sp, Weight w)
    : juce::Button (label), size (textSize), spacing (sp), weight (w) {}

void PillButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    const bool on = getToggleState();
    auto b = getLocalBounds().toFloat();
    auto body = on ? col::ink : col::white;
    if (! on && (over || down)) body = col::white.interpolatedWith (col::yellow, down ? 0.7f : 0.45f);
    if (on && over) body = col::ink.brighter (0.12f);
    g.setColour (body);
    g.fillRoundedRectangle (b, b.getHeight() * 0.5f);
    drawText (g, getButtonText(), b.getCentreX(), b.getCentreY() + size * 0.36f, font (weight, size, spacing), on ? col::white : col::ink);
}

ZoneButton::ZoneButton (const juce::String& label, bool leftHalf, bool withBurger)
    : juce::Button (label), left (leftHalf), burger (withBurger) {}

void ZoneButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto b = getLocalBounds().toFloat();
    if (over || down)
    {
        juce::Path p;
        p.addRoundedRectangle (b.getX(), b.getY(), b.getWidth(), b.getHeight(), 12.0f, 12.0f, left, ! left, left, ! left);
        g.setColour (col::yellow.withAlpha (down ? 0.9f : 0.6f));
        g.fillPath (p);
    }
    const auto f = font (Weight::SemiBold, 12.0f, 1.6f);
    if (burger)
    {
        g.setColour (col::ink);
        for (int i = 0; i < 3; ++i)
        {
            juce::Path l;
            l.startNewSubPath (15.0f, 7.0f + 5.0f * (float) i);
            l.lineTo (29.0f, 7.0f + 5.0f * (float) i);
            strokeRound (g, l, 2.0f);
        }
        // long preset names first lose some letter-spacing, then get cut short with an ellipsis
        auto label = getButtonText();
        const float room = b.getWidth() - 40.0f - 8.0f;
        auto nf = f;
        if (textWidth (nf, label) > room)
            nf = font (Weight::SemiBold, 12.0f, 0.5f);
        if (textWidth (nf, label) > room)
        {
            const auto dots = juce::String::fromUTF8 ("\xe2\x80\xa6");
            while (label.isNotEmpty() && textWidth (nf, label.trimEnd() + dots) > room)
                label = label.dropLastCharacters (1);
            label = label.trimEnd() + dots;
        }
        drawText (g, label, 40.0f, 16.6f, nf, col::ink, Anchor::Start);
    }
    else
        drawText (g, getButtonText(), b.getCentreX(), 16.6f, f, col::ink);
}

} // namespace bnw::ui
