// Brave New Worlds - faceplate parts
#include "Face.h"

namespace bnw::ui
{
namespace
{
    const juce::Colour cream { 0xFFFEF5DF }, faint { 0xFF75675F }, ghost { 0xFFF6E3DB };
    const char* const kFifths[12] = { "C", "G", "D", "A", "E", "B", "F#", "Db", "Ab", "Eb", "Bb", "F" };
    float mid (float centreY, float size) { return centreY + size * 0.36f; } // baseline for text centred on a line

    void drawOutline (juce::Graphics& g, const std::vector<float>& o, juce::Rectangle<float> r, juce::Colour c, float scale, float until = 1.0f)
    {
        if (o.size() < 2) return; juce::Path p; const float cy = r.getCentreY(), half = r.getHeight() * 0.5f - 1.0f; const auto x = [&] (size_t i) { return r.getX() + r.getWidth() * (float) i / (float) (o.size() - 1); };
        const auto a = [&] (size_t i) { return juce::jmax (0.7f, juce::jmin (1.0f, o[i] * scale) * half); }; p.startNewSubPath (x (0), cy - a (0)); for (size_t i = 1; i < o.size(); ++i) p.lineTo (x (i), cy - a (i)); for (size_t i = o.size(); i-- > 0;) p.lineTo (x (i), cy + a (i)); p.closeSubPath();
        const juce::Graphics::ScopedSaveState save (g); if (until < 1.0f) g.reduceClipRegion (r.withWidth (r.getWidth() * juce::jmax (0.0f, until)).getSmallestIntegerContainer()); g.setColour (c); g.fillPath (p);
    }
    juce::String lengthText (double beats, double perBar)
    {
        const double b = beats / perBar; if (std::abs (b - std::round (b)) < 0.01 && b > 0.5) return juce::String (juce::roundToInt (b)) + (juce::roundToInt (b) == 1 ? " bar" : " bars");
        const double r = std::round (beats * 100.0) / 100.0; return (std::abs (r - std::round (r)) < 0.005 ? juce::String (juce::roundToInt (r)) : juce::String (r, std::abs (r * 10 - std::round (r * 10)) < 0.01 ? 1 : 2)) + (std::abs (r - 1.0) < 0.005 ? " beat" : " beats");
    }
} // namespace

//==============================================================================
SegBar::SegBar (juce::StringArray l, int c, float s, float sp) : labels (std::move (l)), cell (c), size (s), spacing (sp) {}
void SegBar::setLabels (const juce::StringArray& l) { if (l != labels) { labels = l; repaint(); } }
void SegBar::setSelected (int i) { if (i != selected) { selected = i; repaint(); } }
void SegBar::paint (juce::Graphics& g)
{
    g.setColour (col::white); g.fillRoundedRectangle (getLocalBounds().toFloat(), (float) getHeight() * 0.5f);
    for (int i = 0; i < labels.size(); ++i)
    {
        const juce::Rectangle<float> r (3.0f + (float) (i * cell), 3.0f, (float) cell, (float) getHeight() - 6.0f);
        if (i == selected || i == hover) { g.setColour (i == selected ? col::ink : col::yellow.withAlpha (0.55f)); g.fillRoundedRectangle (r, r.getHeight() * 0.5f); }
        drawText (g, labels[i], r.getCentreX() + spacing * 0.5f, mid (r.getCentreY(), size), font (Weight::Bold, size, spacing), i == selected ? col::white : col::ink);
    }
}

DotButton::DotButton (Icon i, const juce::String& name) : juce::Button (name), icon (i) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
void DotButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    const bool on = getToggleState(); const auto b = getLocalBounds().toFloat(); const auto c = b.getCentre(); const bool solid = icon == Icon::play || on || icon == Icon::ag;
    auto body = icon == Icon::ag ? (on ? col::ink : col::white) : col::ink; if (! isEnabled()) body = body.withAlpha (0.35f); if (over && isEnabled()) body = body == col::white ? col::white.interpolatedWith (col::yellow, 0.5f) : body.brighter (down ? 0.25f : 0.14f);
    if (solid) { g.setColour (body); g.fillEllipse (b); } else if (over) { g.setColour (col::yellow.withAlpha (0.7f)); g.fillEllipse (b); }
    const auto fg = on || icon == Icon::play ? col::white : icon == Icon::ag ? col::ink : faint; g.setColour (fg); juce::Path p;
    switch (icon)
    {
        case Icon::ag: drawText (g, "AG", c.x + 0.3f, mid (c.y, 13.0f), font (Weight::Bold, 13.0f, 0.6f), fg); break;
        case Icon::play:
            if (on) g.fillRoundedRectangle (c.x - 5.2f, c.y - 5.2f, 10.4f, 10.4f, 1.0f); else { p.addTriangle (c.x - 3.6f, c.y - 5.6f, c.x + 5.4f, c.y, c.x - 3.6f, c.y + 5.6f); g.fillPath (p); g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved)); } break;
        case Icon::stack:
        {
            const float x = c.x - 7.5f, y = c.y - 7.5f; p.startNewSubPath (x + 7.5f, y + 1.5f); p.lineTo (x + 13.5f, y + 4.8f); p.lineTo (x + 7.5f, y + 8.1f); p.lineTo (x + 1.5f, y + 4.8f); p.closeSubPath(); g.fillPath (p); g.strokePath (p, juce::PathStrokeType (1.2f, juce::PathStrokeType::curved));
            for (float d : { 8.0f, 10.8f }) { juce::Path q; q.startNewSubPath (x + 1.5f, y + d); q.lineTo (x + 7.5f, y + d + 3.2f); q.lineTo (x + 13.5f, y + d); strokeRound (g, q, 1.5f); } break;
        }
        case Icon::lock:
        {
            const float x = c.x - 6.5f, y = c.y - 7.5f; g.fillRoundedRectangle (x + 1.4f, y + 6.6f, 10.2f, 7.6f, 1.9f); p.startNewSubPath (x + 3.7f, y + 6.6f); p.lineTo (x + 3.7f, y + 4.1f);
            if (on) { p.addCentredArc (x + 6.5f, y + 4.1f, 2.8f, 2.8f, 0, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi); p.lineTo (x + 9.3f, y + 6.6f); } else p.addCentredArc (x + 6.5f, y + 3.7f, 2.8f, 2.8f, 0, -juce::MathConstants<float>::halfPi, 1.25f); strokeRound (g, p, 1.7f); break;
        }
    }
}

ActionPill::ActionPill (const juce::String& l, float s, float sp, bool d) : juce::Button (l), size (s), spacing (sp), dot (d) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
void ActionPill::paintButton (juce::Graphics& g, bool over, bool down)
{
    const bool on = getToggleState(); const auto b = getLocalBounds().toFloat(); auto body = on ? col::ink : col::yellow; if (over) body = on ? body.brighter (0.12f) : body.interpolatedWith (col::white, 0.4f); if (down) body = on ? body : col::yellowLn;
    if (! isEnabled()) body = body.withAlpha (0.55f); g.setColour (body); g.fillRoundedRectangle (b, b.getHeight() * 0.5f); const auto f = font (size > 12.0f ? Weight::Bold : Weight::SemiBold, size, spacing); const float w = textWidth (f, getButtonText()), x = b.getCentreX() + (dot ? 8.0f : 0.0f);
    if (dot) { g.setColour (on ? col::salmon : col::ink); g.fillEllipse (x - w * 0.5f - 16.0f, b.getCentreY() - 4.5f, 9.0f, 9.0f); } drawText (g, getButtonText(), x, mid (b.getCentreY(), size), f, on ? col::white : col::ink);
}

//==============================================================================
ClipPanel::ClipPanel (BraveNewWorldsProcessor& p) : proc (p)
{
    addAndMakeVisible (capture); capture.setTooltip ("Record a chord from the track this plugin is on");
    capture.onClick = [this] { if (proc.isCapturing()) { const auto m = proc.finishCapture(); if (m.isNotEmpty() && onMessage != nullptr) onMessage (m); } else proc.startCapture(); refresh(); };
}
void ClipPanel::resized() { const int w = capture.getToggleState() ? 114 : 101; capture.setBounds (262 - w, 14, w, 28); }
void ClipPanel::refresh()
{
    const bool on = proc.isCapturing(); if (capture.getToggleState() != on) { capture.setToggleState (on, juce::dontSendNotification); capture.setButtonText (on ? "LISTENING" : "CAPTURE"); resized(); }
    std::map<juce::uint64, std::vector<float>> keep; for (auto& c : proc.session().clips) if (auto it = outlines.find (c.clip->id); it != outlines.end()) keep[c.clip->id] = std::move (it->second); outlines = std::move (keep); repaint();
}
const std::vector<float>& ClipPanel::outlineOf (const ClipAudio& c)
{
    auto& o = outlines[c.id]; if (! o.empty()) return o; o.assign (160, 0.0f); const double per = (double) c.audio.size() / (double) o.size(); float top = 1e-6f;
    for (size_t i = 0; i < o.size(); ++i) { const auto from = (size_t) ((double) i * per), to = juce::jmin (c.audio.size(), (size_t) ((double) (i + 1) * per) + 1); for (size_t k = from; k < to; ++k) o[i] = juce::jmax (o[i], std::abs (c.audio.l[k]), std::abs (c.audio.r[k])); top = juce::jmax (top, o[i]); } for (auto& v : o) v /= top; return o;
}
std::vector<ClipPanel::Spot> ClipPanel::spots() const
{
    const auto& c = proc.session().clips; const int n = (int) c.size(), held = proc.heldClips(); std::vector<Spot> s; const float room = held < n ? 200.0f : bw; double sum = 0, at = 0; for (int i = 0; i < held; ++i) sum += c[(size_t) i].len;
    for (int i = 0; i < n; ++i) { if (i < held) { const double f = c[(size_t) i].len / sum; s.push_back ({ (float) at * room, (float) f * room }); at += f; } else s.push_back ({ room, bw - room }); } return s;
}
int ClipPanel::shownClip() const
{
    const int n = (int) proc.session().clips.size(); if (n == 0) return -1; const double p = proc.playPosition(); if (p < 0 || n == 1) return juce::jlimit (0, n - 1, proc.session().selected); if (proc.mode() == 0 && p >= 1.0) return n - 1;
    const int held = proc.heldClips(); double sum = 0, at = 0; for (int i = 0; i < held; ++i) sum += proc.session().clips[(size_t) i].len; for (int i = 0; i < held; ++i) { at += proc.session().clips[(size_t) i].len / sum; if (p < at) return i; } return held - 1;
}
int ClipPanel::dividerAt (juce::Point<float> p) const { if (p.y < by || p.y > by + bh) return -1; const auto s = spots(); int best = -1; float bd = 8.0f; for (int i = 1; i < proc.heldClips(); ++i) if (const float d = std::abs (p.x - bx - s[(size_t) i].x + 1.0f); d < bd) { bd = d; best = i - 1; } return best; }
int ClipPanel::replaceTarget (juce::Point<int> p) const { const auto s = spots(); if (! juce::Rectangle<float> (bx, by, bw, bh).contains (p.toFloat())) return -1; for (int i = 0; i < (int) s.size(); ++i) if ((float) p.x - bx < s[(size_t) i].x + s[(size_t) i].w) return i; return -1; }
void ClipPanel::setDropHint (bool a, int r) { if (dropping != (a ? 1 : 0) || dropOn != r) { dropping = a; dropOn = r; repaint(); } }

void ClipPanel::paint (juce::Graphics& g)
{
    g.setColour (col::white); g.fillRoundedRectangle (getLocalBounds().toFloat(), 14.0f); drawText (g, "CLIP", 14.0f, mid (28.0f, 13.0f), font (Weight::Bold, 13.0f, 2.2f), col::ink, Anchor::Start);
    const juce::Rectangle<float> area (bx, by, bw, bh); const auto& clips = proc.session().clips; const int n = (int) clips.size(), shown = shownClip(); const auto s = spots(); const double pos = proc.playPosition(); const bool dry = pos >= 0 && proc.dryIsHeard(), riser = proc.mode() == 0;
    { const juce::Graphics::ScopedSaveState save (g); juce::Path clip; clip.addRoundedRectangle (area, 8.0f); g.reduceClipRegion (clip); g.setColour (cream); g.fillRect (area);
      if (n == 0) { if (proc.isCapturing()) { const float l = juce::jlimit (0.0f, 1.0f, 1.0f + juce::Decibels::gainToDecibels (proc.captureLevel(), -60.0f) / 60.0f); g.setColour (col::salmonDk); g.fillRoundedRectangle (area.withSizeKeepingCentre (juce::jmax (6.0f, 200.0f * l), 6.0f), 3.0f); }
                    else { drawText (g, "Drop a chord here", area.getCentreX(), mid (area.getCentreY() - 9.0f, 14.0f), font (Weight::Bold, 14.0f), col::ink); drawText (g, "or press CAPTURE to record one", area.getCentreX(), mid (area.getCentreY() + 11.0f, 12.0f), font (Weight::Medium, 12.0f), col::ink); } }
      for (int i = 0; i < n; ++i)
      {
          const auto& c = clips[(size_t) i]; const float x = bx + s[(size_t) i].x, w = n > 1 ? s[(size_t) i].w - 2.0f : bw; if (n > 1 && i == shown) { g.setColour (col::yellow); g.fillRect (x, by, w, bh); } const auto r = n > 1 ? juce::Rectangle<float> (x, by + 25.0f, w, 56.0f) : area; const auto& o = outlineOf (*c.clip); drawOutline (g, o, r, col::salmonDk, 1.0f);
          if (dry) { double f = 0; if (! riser) { if (n == 1) f = pos * proc.totalBeats() * 60.0 / proc.bpm() / c.clip->seconds(); else f = (pos * bw - s[(size_t) i].x) / s[(size_t) i].w * juce::jmax (1.0, s[(size_t) i].w / bw * proc.totalBeats() * 60.0 / proc.bpm() / c.clip->seconds()); } else if (i == n - 1) f = (pos - 1.0) * proc.totalBeats() * 60.0 / proc.bpm() / c.clip->seconds(); if (f > 0) drawOutline (g, o, r, col::ink, 1.0f, (float) juce::jmin (1.0, f)); }
          if (n > 1) { auto name = c.chordName(); float size = w < 46 ? 10.5f : 12.0f; if (textWidth (font (Weight::Bold, size), name) > w - 2.0f) { size = 9.5f; if (textWidth (font (Weight::Bold, size), name) > w - 1.0f) name = name.substring (0, name.length() > 1 && (name[1] == '#' || name[1] == 'b') ? 2 : 1) + (name.contains ("m") && ! name.contains ("maj") ? "m" : ""); } drawText (g, name, x + w * 0.5f, mid (by + 13.0f, size), font (Weight::Bold, size), col::ink); }
          if (dropping && dropOn == i) { g.setColour (col::ink.withAlpha (0.16f)); g.fillRect (x, by, w, bh); }
      }
      for (int i = 1; i < proc.heldClips(); ++i) { const float x = bx + s[(size_t) i].x - 1.0f; g.setColour (col::ink.withAlpha (0.55f)); g.fillRect (x - 1.0f, by, 2.0f, bh); g.setColour (col::ink); g.fillRoundedRectangle (x - 4.0f, by + bh - 18.0f, 8.0f, 14.0f, 4.0f); } }
    if (n > 0)
    {
        const auto& c = clips[(size_t) shown]; const double total = proc.totalBeats(); const double per = proc.beatsPerBar(); const float base = mid (151.0f, 12.0f); const auto f = font (Weight::Medium, 12.0f); juce::String left = c.clip->name, right;
        if (n == 1) right = lengthText (std::round (c.clip->seconds() * proc.bpm() / 60.0 * 10.0) / 10.0, 1000) + juce::String::fromUTF8 (" \xe2\x86\x92 ") + lengthText (total, per);
        else { double sum = 0; for (int i = 0; i < proc.heldClips(); ++i) sum += clips[(size_t) i].len; right = "REMOVE"; const auto tail = shown < proc.heldClips() ? ", " + lengthText (c.len / sum * total, per) : juce::String (", landing"); const float room = bw - 64.0f - textWidth (f, tail); while (left.length() > 3 && textWidth (f, left) > room) left = left.dropLastCharacters (left.endsWith (juce::String::fromUTF8 ("\xe2\x80\xa6")) ? 2 : 1).trimEnd() + juce::String::fromUTF8 ("\xe2\x80\xa6"); left << tail; }
        if (n == 1) { const float room = bw - 10.0f - textWidth (f, right); while (left.length() > 3 && textWidth (f, left) > room) left = left.dropLastCharacters (left.endsWith (juce::String::fromUTF8 ("\xe2\x80\xa6")) ? 2 : 1).trimEnd() + juce::String::fromUTF8 ("\xe2\x80\xa6"); drawText (g, right, bx + bw, base, f, col::ink, Anchor::End); }
        else { const auto rf = font (Weight::Bold, 10.0f, 1.2f); drawText (g, right, bx + bw, mid (151.0f, 10.0f), rf, col::ink, Anchor::End); g.fillRect (bx + bw - textWidth (rf, right), 157.0f, textWidth (rf, right), 1.0f); } drawText (g, left, bx, base, f, col::ink, Anchor::Start);
    }
    drawText (g, riser ? "LANDS ON" : "MOVES TO", bx, mid (175.0f, 11.0f), font (Weight::Bold, 11.0f, 1.8f), col::ink, Anchor::Start); drawText (g, juce::String (juce::jmax (0, n - 1)) + " of 6", bx + bw, mid (175.0f, 11.0f), font (Weight::SemiBold, 11.0f, 0.4f), col::ink, Anchor::End);
    const bool full = n >= Session::kMaxClips; const auto r = box().toFloat().reduced (1.0f); if (dropping && dropOn < 0 && ! full) { g.setColour (col::yellow); g.fillRoundedRectangle (r, 7.0f); }
    juce::Path edge; edge.addRoundedRectangle (r, 7.0f); g.setColour (col::salmonDk); if (full) g.strokePath (edge, juce::PathStrokeType (2.0f)); else { const float dash[] = { 5.0f, 4.0f }; juce::Path d; juce::PathStrokeType (2.0f).createDashedStroke (d, edge, dash, 2); g.fillPath (d); }
    juce::String hint = n == 0 ? "Drop audio here, or click to choose a file" : full ? "All six moves added" : riser ? (n > 1 ? "Lands on " + clips.back().chordName() + ", or drop the next" : "Same chord, or drop the next one") : (n > 1 ? "Drop the next chord" : "Holds this chord, or drop the next");
    if (proc.isCapturing()) hint = "Play your chord, then press LISTENING"; drawText (g, hint, r.getCentreX(), mid (r.getCentreY(), 12.0f), font (Weight::Medium, 12.0f), col::ink);
}
void ClipPanel::mouseMove (const juce::MouseEvent& e)
{
    const int n = (int) proc.session().clips.size(); const bool hand = (box().contains (e.getPosition()) && n < Session::kMaxClips) || (n > 1 && (removeArea().contains (e.getPosition()) || replaceTarget (e.getPosition()) >= 0));
    setMouseCursor (dividerAt (e.position) >= 0 ? juce::MouseCursor::LeftRightResizeCursor : hand ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}
void ClipPanel::mouseDown (const juce::MouseEvent& e)
{
    const int n = (int) proc.session().clips.size(); dragging = dividerAt (e.position); if (dragging >= 0) return; if (const int i = replaceTarget (e.getPosition()); i >= 0) { proc.selectClip (i); return; }
    if (n > 1 && removeArea().contains (e.getPosition())) proc.removeClip (shownClip()); else if (box().contains (e.getPosition()) && n < Session::kMaxClips && onBrowse != nullptr) onBrowse();
}
void ClipPanel::mouseDrag (const juce::MouseEvent& e) { if (dragging < 0) return; const float room = proc.heldClips() < (int) proc.session().clips.size() ? 200.0f : bw; proc.moveDivider (dragging, (double) juce::jlimit (0.0f, 1.0f, (e.position.x - bx) / room) * proc.totalBeats()); repaint(); }
void ClipPanel::mouseUp (const juce::MouseEvent&) { dragging = -1; }

//==============================================================================
int NoteWheel::placeAt (juce::Point<float> p) const { for (int i = 0; i < 12; ++i) if (labelCentre (i).getDistanceFrom (p) < 17.0f) return i; return -1; }
void NoteWheel::mouseMove (const juce::MouseEvent& e) { const int h = proc.session().clips.empty() ? -1 : placeAt (e.position); if (h != hover) { hover = h; repaint(); } setMouseCursor (h >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor); }
void NoteWheel::mouseDown (const juce::MouseEvent& e) { if (const int i = placeAt (e.position); i >= 0) proc.toggleNote (panel.shownClip(), (i * 7) % 12); }
void NoteWheel::paint (juce::Graphics& g)
{
    g.setColour (col::white); g.fillEllipse (getLocalBounds().toFloat()); const int k = panel.shownClip(); const ClipItem* c = k >= 0 ? &proc.session().clips[(size_t) k] : nullptr;
    for (int i = 0; i < 12; ++i)
    {
        const auto pc = (size_t) ((i * 7) % 12); const bool on = c != nullptr && c->on[pc]; const float a = 30.0f * (float) i; float amt = c != nullptr ? c->clip->heard.strength[pc] : 0.03f; amt = on ? juce::jmax (0.35f, amt) : juce::jmin (0.5f, juce::jmax (0.03f, amt));
        juce::Path p; p.startNewSubPath (polar (124, 124, 53, a)); p.lineTo (polar (124, 124, 53.1f + 25.0f * amt, a)); g.setColour (on ? col::salmonDk : ghost); strokeRound (g, p, 15.0f);
        const auto at = labelCentre (i); if (on || i == hover) { g.setColour (on ? (i == hover ? col::ink.brighter (0.14f) : col::ink) : col::yellow); g.fillEllipse (juce::Rectangle<float> (30.0f, 30.0f).withCentre (at)); } drawText (g, kFifths[i], at.x, mid (at.y, 13.0f), font (Weight::Bold, 13.0f), on ? col::white : i == hover ? col::ink : faint);
    }
    if (c == nullptr) { drawText (g, "Notes", 124, mid (124, 14), font (Weight::SemiBold, 14.0f), faint); return; }
    const auto name = c->chordName(); float size = 29.0f; while (size > 11.0f && textWidth (font (Weight::Bold, size), name) > 78.0f) size -= 1.0f; drawText (g, name, 124, mid (114, size), font (Weight::Bold, size), col::ink);
    const int cents = juce::roundToInt (c->clip->heard.cents); drawText (g, cents == 0 ? juce::String ("in tune") : (cents > 0 ? "+" : juce::String::fromUTF8 ("\xe2\x88\x92")) + juce::String (std::abs (cents)) + " cents", 124, mid (137, 11), font (Weight::SemiBold, 11.0f), col::ink);
}

//==============================================================================
void DragPill::setLabel (const juce::String& l, bool u) { if (l != label || u != usable) { label = l; usable = u; setMouseCursor (u ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor); repaint(); } }
int DragPill::neededWidth() const { const bool many = label.length() > 4; return juce::roundToInt (textWidth (font (Weight::Bold, 11.0f, many ? 0.8f : 1.4f), label) + 13.0f + (many ? 18.0f : 24.0f)); }
void DragPill::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat(); const bool many = label.length() > 4; g.setColour ((isMouseOver() && usable ? col::yellow.interpolatedWith (col::white, 0.4f) : col::yellow).withAlpha (usable ? 1.0f : 0.5f)); g.fillRoundedRectangle (b, b.getHeight() * 0.5f);
    const auto ink = col::ink.withAlpha (usable ? 1.0f : 0.45f); g.setColour (ink); const float x = many ? 9.0f : 12.0f, y = b.getCentreY(); for (int i = 0; i < 6; ++i) g.fillEllipse (x + (float) (i % 2) * 4.6f, y - 5.9f + (float) (i / 2) * 4.8f, 2.2f, 2.2f);
    drawText (g, label, x + 13.0f, mid (y, 11.0f), font (Weight::Bold, 11.0f, many ? 0.8f : 1.4f), ink, Anchor::Start);
}
void DragPill::mouseDrag (const juce::MouseEvent& e)
{
    if (gone || ! usable || e.getDistanceFromDragStart() < 4 || makeFile == nullptr) return; gone = true; const auto f = makeFile(); if (f == juce::File()) return;
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this);
}
void DragPill::mouseUp (const juce::MouseEvent& e) { if (gone || ! getLocalBounds().contains (e.getPosition()) || makeFile == nullptr) return; const auto f = makeFile(); if (f != juce::File() && onSaved != nullptr) onSaved (f); }

//==============================================================================
CardView::CardView (BraveNewWorldsProcessor& p, int i) : proc (p), place (i)
{
    for (juce::Component* c : { (juce::Component*) &stack, (juce::Component*) &lock, (juce::Component*) &play, (juce::Component*) &drag }) addAndMakeVisible (c);
    stack.setTooltip ("Stack: stacked cards play and drag together"); lock.setTooltip ("Lock: REGENERATE leaves this one alone"); drag.setTooltip ("Drag to your timeline, or click to save the WAV");
    stack.onClick = [this] { proc.toggleStack (card()); }; lock.onClick = [this] { proc.toggleLock (card()); }; play.onClick = [this] { proc.togglePlay (card()); };
    drag.makeFile = [this] { juce::String problem; const auto f = proc.exportCard (card(), problem); if (problem.isNotEmpty() && onMessage != nullptr) onMessage (problem); return f; }; drag.onSaved = [this] (const juce::File& f) { if (onMessage != nullptr) onMessage ("Saved " + f.getFileName()); };
}
int CardView::card() const { return proc.session().page[(size_t) proc.mode()] * 6 + place; }
void CardView::resized() { stack.setBounds (83, 10, 27, 27); lock.setBounds (112, 10, 27, 27); play.setBounds (10, 130, 36, 36); const int w = drag.neededWidth(); drag.setBounds (139 - w, 133, w, 30); }
void CardView::refresh()
{
    const auto& c = proc.session().cards[(size_t) proc.mode()][(size_t) card()]; const int n = proc.stackSize(); const bool has = proc.cardAudio (card()) != nullptr; stack.setToggleState (c.stacked, juce::dontSendNotification); lock.setToggleState (c.locked, juce::dontSendNotification); play.setToggleState (proc.isSounding (card()), juce::dontSendNotification); play.setEnabled (has);
    drag.setLabel (c.stacked && n > 1 ? "DRAG " + juce::String::fromUTF8 ("\xc3\x97") + juce::String (n) : juce::String ("DRAG"), proc.cardState (card()) == BraveNewWorldsProcessor::CardState::ready); resized(); repaint();
}
void CardView::paint (juce::Graphics& g)
{
    const int k = card(); const auto& c = proc.session().cards[(size_t) proc.mode()][(size_t) k]; const auto b = getLocalBounds().toFloat(); g.setColour (col::white); g.fillRoundedRectangle (b, 14.0f); if (c.stacked || proc.isSounding (k)) { g.setColour (col::ink); g.drawRoundedRectangle (b.reduced (1.5f), 12.5f, 3.0f); }
    drawText (g, recipeName (proc.mode() == 0 ? Mode::riser : Mode::texture, k), 13.0f, mid (23.5f, 12.0f), font (Weight::Bold, 12.0f, 1.4f), col::ink, Anchor::Start);
    const auto state = proc.cardState (k); const auto w = wave(); const auto r = proc.cardAudio (k); const float t = (float) (juce::Time::getMillisecondCounterHiRes() * 0.001); const bool busy = state == BraveNewWorldsProcessor::CardState::waiting || state == BraveNewWorldsProcessor::CardState::rendering;
    if (r != nullptr) { const float scale = c.stacked ? juce::Decibels::decibelsToGain (c.gainDb) : 1.0f; drawOutline (g, r->outline, w, col::salmonDk.withAlpha (busy ? 0.38f : 1.0f), scale); if (proc.isSounding (k)) if (const double p = proc.playPosition(); p >= 0) { const double whole = (double) r->audio.size() / r->fs, body = proc.totalBeats() * 60.0 / proc.bpm(); drawOutline (g, r->outline, w, col::ink, scale, (float) juce::jlimit (0.0, 1.0, p * body / whole)); } }
    if (busy) for (int i = 0; i < 3; ++i) { const float u = 0.5f + 0.5f * std::sin (t * 5.0f - (float) i * 0.9f); g.setColour (col::ink.withAlpha (0.25f + 0.55f * u)); g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ w.getCentreX() + (float) (i - 1) * 14.0f, w.getCentreY() })); }
    if (state == BraveNewWorldsProcessor::CardState::empty) { g.setColour (ghost); g.fillRoundedRectangle (w.withSizeKeepingCentre (w.getWidth(), 3.0f), 1.5f); }
    if (c.stacked && r != nullptr) { const auto s = (c.gainDb > 0.04f ? "+" : c.gainDb < -0.04f ? juce::String::fromUTF8 ("\xe2\x88\x92") : juce::String()) + juce::String (std::abs (c.gainDb), 1) + " dB"; const auto f = font (Weight::Bold, 10.5f); g.setColour (col::white.withAlpha (0.9f)); g.fillRoundedRectangle (w.getX(), w.getBottom() - 16.0f, textWidth (f, s) + 12.0f, 16.0f, 8.0f); drawText (g, s, w.getX() + 6.0f, mid (w.getBottom() - 8.0f, 10.5f), f, col::ink, Anchor::Start); }
}
void CardView::mouseMove (const juce::MouseEvent& e) { setMouseCursor (stack.getToggleState() && wave().contains (e.position) ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor); }
void CardView::mouseDown (const juce::MouseEvent&) { gainAtDown = proc.session().cards[(size_t) proc.mode()][(size_t) card()].gainDb; }
void CardView::mouseDrag (const juce::MouseEvent& e) { if (stack.getToggleState() && wave().contains (e.mouseDownPosition)) proc.setCardGain (card(), std::round ((gainAtDown - (float) e.getDistanceFromDragStartY() * 0.15f) * 10.0f) / 10.0f); }
void CardView::mouseDoubleClick (const juce::MouseEvent& e) { if (stack.getToggleState() && wave().contains (e.position)) proc.setCardGain (card(), 0.0f); }

//==============================================================================
void Toast::say (const juce::String& s) { text = s; until = juce::Time::getMillisecondCounterHiRes() + 1800.0 + 45.0 * s.length(); alpha = 1.0f; repaint(); }
void Toast::tick() { if (alpha > 0 && juce::Time::getMillisecondCounterHiRes() > until) { alpha = juce::jmax (0.0f, alpha - 0.12f); repaint(); } }
void Toast::paint (juce::Graphics& g)
{
    if (alpha <= 0) return; const auto f = font (Weight::SemiBold, 13.0f, 0.2f); auto s = text; while (s.length() > 8 && textWidth (f, s) > (float) getWidth() - 44.0f) s = s.dropLastCharacters (s.endsWith (juce::String::fromUTF8 ("\xe2\x80\xa6")) ? 2 : 1) + juce::String::fromUTF8 ("\xe2\x80\xa6");
    const auto r = juce::Rectangle<float> (textWidth (f, s) + 36.0f, 34.0f).withCentre (getLocalBounds().toFloat().getCentre()); g.setColour (col::ink.withAlpha (alpha)); g.fillRoundedRectangle (r, 17.0f); drawText (g, s, r.getCentreX(), mid (r.getCentreY(), 13.0f), f, col::white.withAlpha (alpha));
}
} // namespace bnw::ui
