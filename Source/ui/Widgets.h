// Brave New Worlds — faceplate controls
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Theme.h"

namespace bnw::ui
{
//==============================================================================
/** Knobs (white disc, salmon track, white value arc, charcoal pointer), menus, dialogs. */
class FaceLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    FaceLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    juce::Font getPopupMenuFont() override;
    void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;
    juce::Font getAlertWindowTitleFont() override;
    juce::Font getAlertWindowMessageFont() override;
    juce::Font getAlertWindowFont() override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void fillTextEditorBackground (juce::Graphics&, int width, int height, juce::TextEditor&) override;
    void drawTextEditorOutline (juce::Graphics&, int width, int height, juce::TextEditor&) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String& tip, juce::Point<int> screenPos, juce::Rectangle<int> parentArea) override;
    void drawTooltip (juce::Graphics&, const juce::String& text, int width, int height) override;
};

//==============================================================================
/** A slider whose double-click opens type-in instead of resetting (Alt/Option-click still resets). */
class ValueSlider : public juce::Slider
{
public:
    std::function<void()> onDoubleClick;
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (onDoubleClick != nullptr) onDoubleClick();
        else juce::Slider::mouseDoubleClick (e);
    }
};

/** Small type-in box that opens over a control. Enter or clicking away applies it, Esc cancels. */
class ValueEntry final : public juce::TextEditor
{
public:
    ValueEntry();
    void open (juce::Rectangle<int> area, const juce::String& text, std::function<void (const juce::String&)> onCommit);
    void dismiss (bool apply);
private:
    std::function<void (const juce::String&)> commit;
};

//==============================================================================
/** A rotary knob with its label underneath; the label shows the value while you touch it. */
class ParamKnob final : public juce::Component
{
public:
    ParamKnob (const juce::String& name, float bodyRadius, float ringWidth, bool bipolar,
               float labelBaselineFromCentre, float labelSize, float labelSpacing, Weight labelWeight = Weight::Bold);
    ~ParamKnob() override;

    ValueSlider slider;
    /** Places the knob so its centre lands on (cx, cy) in the parent. */
    void placeAt (float cx, float cy);
    juce::Point<float> getKnobCentre() const { return { (float) getX() + (float) getWidth() * 0.5f, (float) getY() + ringOuter() }; }
    float getKnobRadius() const { return bodyR; }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDrag (const juce::MouseEvent&) override { repaint(); }
    void mouseUp (const juce::MouseEvent&) override { repaint(); }

    juce::String name;
    float bodyR, ringW, labelOffset, labelSize, labelSpacing;
    Weight labelWeight;
    float ringOuter() const { return bodyR + ringW * 0.5f + std::max (4.0f, bodyR * 0.06f) + ringW * 0.5f; }
};

//==============================================================================
/** Rounded pill (BYPASS, OS): white, charcoal when on. */
class PillButton final : public juce::Button
{
public:
    PillButton (const juce::String& label, float textSize = 12.0f, float spacing = 1.4f, Weight w = Weight::SemiBold);
    void paintButton (juce::Graphics&, bool over, bool down) override;
    void setLabel (const juce::String& s) { setButtonText (s); repaint(); }
private:
    float size, spacing;
    Weight weight;
};

/** MENU / SAVE halves of the white pill in the top strip. */
class ZoneButton final : public juce::Button
{
public:
    ZoneButton (const juce::String& label, bool leftHalf, bool burger);
    void paintButton (juce::Graphics&, bool over, bool down) override;
private:
    bool left, burger;
};

} // namespace bnw::ui
