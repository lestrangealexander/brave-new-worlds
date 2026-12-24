// Brave New Worlds - the parts of the faceplate: clip panel, note wheel, cards and the strip's switches
#pragma once

#include "../PluginProcessor.h"
#include "Widgets.h"

namespace bnw::ui
{
/** A white pill of choices; the chosen one is charcoal. */
class SegBar final : public juce::Component
{
public:
    SegBar (juce::StringArray labels, int cellWidth, float textSize, float spacing);
    std::function<void (int)> onPick;
    void setLabels (const juce::StringArray&);
    void setSelected (int);
    int getSelected() const { return selected; }
    const juce::StringArray& getLabels() const { return labels; }
    void pick (int i) { if (juce::isPositiveAndBelow (i, labels.size()) && onPick != nullptr) onPick (i); }
    int neededWidth() const { return labels.size() * cell + 6; }
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent& e) override { const int h = at (e.x); if (h != hover) { hover = h; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override { pick (at (e.x)); }
private:
    int at (int x) const { const int i = (x - 3) / cell; return x >= 3 && i < labels.size() ? i : -1; }
    juce::StringArray labels; int cell; float size, spacing; int selected = 0, hover = -1;
};

/** Round buttons: AG, and a card's stack, lock and play. */
class DotButton final : public juce::Button
{
public:
    enum class Icon { ag, stack, lock, play };
    DotButton (Icon, const juce::String& name);
    void paintButton (juce::Graphics&, bool over, bool down) override;
private:
    Icon icon;
};

/** Cream pills are things you do; charcoal ones are things that are on. */
class ActionPill final : public juce::Button
{
public:
    ActionPill (const juce::String& label, float textSize, float spacing, bool recordDot = false);
    void paintButton (juce::Graphics&, bool over, bool down) override;
private:
    float size, spacing; bool dot;
};

//==============================================================================
/** The chord sequence: waveforms, dividers, and the box the next chord drops into. */
class ClipPanel final : public juce::Component
{
public:
    explicit ClipPanel (BraveNewWorldsProcessor&);
    ActionPill capture { "CAPTURE", 11.0f, 1.4f, true };
    std::function<void()> onBrowse;                       // the drop box was clicked
    std::function<void (const juce::String&)> onMessage;
    void refresh();
    /** Which chord a file dropped at this point would replace; -1 means it joins the end. */
    int replaceTarget (juce::Point<int> local) const;
    void setDropHint (bool active, int replacing);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    /** The cross that takes a chord out, shown while the mouse is over it. */
    juce::Rectangle<float> crossOf (int clip) const;
    /** The chord the wheel shows: whichever is sounding, or the one you picked. */
    int shownClip() const;
private:
    struct Spot { float x, w; };
    std::vector<Spot> spots() const;
    int dividerAt (juce::Point<float>) const;
    const std::vector<float>& outlineOf (const bnw::ClipAudio&);
    static constexpr float bx = 14, by = 50, bw = 248, bh = 86;
    static juce::Rectangle<int> box() { return { 14, 188, 248, 46 }; }
    static juce::Rectangle<int> removeArea() { return { 196, 141, 66, 20 }; }
    BraveNewWorldsProcessor& proc; std::map<juce::uint64, std::vector<float>> outlines; int dragging = -1, dropping = 0, dropOn = -1, hover = -1; bool overCross = false;
};

/** The notes heard, around the circle of fifths. Click one to add or remove it. */
class NoteWheel final : public juce::Component
{
public:
    NoteWheel (BraveNewWorldsProcessor& p, ClipPanel& c) : proc (p), panel (c) {}
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    static juce::Point<float> labelCentre (int place) { return polar (124, 124, 104, 30.0f * (float) place); }
private:
    int placeAt (juce::Point<float>) const;
    BraveNewWorldsProcessor& proc; ClipPanel& panel; int hover = -1;
};

/** DRAG: pull it onto the timeline, or click it to save the WAV. */
class DragPill final : public juce::Component, public juce::SettableTooltipClient
{
public:
    std::function<juce::File()> makeFile;
    std::function<void (const juce::File&)> onSaved;
    void setLabel (const juce::String&, bool usable);
    const juce::String& getLabel() const { return label; }
    int neededWidth() const;
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override { gone = false; }
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    juce::String label { "DRAG" }; bool usable = false, gone = false;
};

class CardView final : public juce::Component
{
public:
    CardView (BraveNewWorldsProcessor&, int place);
    int card() const;
    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    DotButton stack { DotButton::Icon::stack, "Stack" }, lock { DotButton::Icon::lock, "Lock" }, play { DotButton::Icon::play, "Play" };
    DragPill drag;
    std::function<void (const juce::String&)> onMessage;
private:
    static juce::Rectangle<float> wave() { return { 10.0f, 47.0f, 129.0f, 72.0f }; }
    BraveNewWorldsProcessor& proc; int place; float gainAtDown = 0;
};

/** One line that says what just happened, then fades. */
class Toast final : public juce::Component
{
public:
    Toast() { setInterceptsMouseClicks (false, false); }
    void say (const juce::String&);
    void tick();
    const juce::String& getText() const { return text; }
    void paint (juce::Graphics&) override;
private:
    juce::String text; double until = 0; float alpha = 0;
};
} // namespace bnw::ui
