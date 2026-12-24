// Brave New Worlds - editor
#include "PluginEditor.h"

using namespace bnw::ui;

namespace
{
constexpr float kUiScales[] = { 0.75f, 0.9f, 1.0f, 1.25f, 1.5f, 2.0f };
constexpr const char* kAudioTypes = "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a;*.caf;*.ogg";
bool looksLikeAudio (const juce::String& path) { return juce::String (kAudioTypes).contains ("*" + juce::File (path).getFileExtension().toLowerCase()) && juce::File (path).getFileExtension().isNotEmpty(); }
}

//==============================================================================
class BraveNewWorldsEditor::Faceplate final : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    explicit Faceplate (BraveNewWorldsProcessor& p) : panel (p), wheel (p, panel), proc (p)
    {
        addMouseListener (&clickAway, true);
        logo = pegasus (col::white);
        place (bypass, { 18, 9, 84, 24 }); bypass.setClickingTogglesState (true); place (menuZone, { 752, 9, 148, 24 }); place (saveZone, { 900, 9, 82, 24 });
        place (modeBar, { 492, 64, modeBar.neededWidth(), 36 }); place (ag, { 732, 62, 40, 40 }); ag.setClickingTogglesState (true); ag.setTooltip ("Auto gain: matches the cards' loudness to your clip");
        place (panel, { 28, 146, 276, 248 }); place (wheel, { 316, 146, 248, 248 });
        place (barsBar, { 74, 412, barsBar.neededWidth(), 36 }); place (endBar, { 353, 412, endBar.neededWidth(), 36 }); place (pageBar, { 627, 412, pageBar.neededWidth(), 36 }); place (regenerate, { 823, 412, 149, 36 }); regenerate.setTooltip ("New takes for these six, except the ones you've locked");
        for (int i = 0; i < 6; ++i) { auto* c = cards.add (new CardView (p, i)); place (*c, { 28 + i * 159, 466, 149, 176 }); c->onMessage = [this] (const juce::String& s) { toast.say (s); }; }
        place (toast, { 108, 1, 480, 40 }); toast.setAlwaysOnTop (true);

        // effects over whatever is playing, live; DRAG prints them
        knob (output, ParamIDs::output, 828, 82, "Level of the card you hear, and of the WAV"); knob (drive, ParamIDs::drive, 924, 82, "Warm saturation, level matched"); knob (filter, ParamIDs::filter, 828, 178, "Left darkens (low-pass), right thins out (high-pass), middle is off"); knob (phaser, ParamIDs::phaser, 924, 178, "Slow stereo phaser");
        knob (chorus, ParamIDs::chorus, 828, 262, "Juno chorus: I at halfway, on to the faster II"); knob (reverb, ParamIDs::reverb, 924, 262, "Room to wash: louder and longer as you turn"); knob (delay, ParamIDs::delay, 828, 346, "Echoes from side to side, each a little darker: more and longer as you turn"); knob (time, ParamIDs::delayTime, 924, 346, "Gap between the echoes, in time with your session. D is dotted, T is triplet");
        knob (intensity, ParamIDs::intensity, 678, 252, "How far the riser climbs. Re-makes the cards"); knob (density, ParamIDs::density, 678, 252, "How thick the texture is. Re-makes the cards");
        buttons.add (new juce::AudioProcessorValueTreeState::ButtonAttachment (p.apvts, ParamIDs::bypass, bypass)); buttons.add (new juce::AudioProcessorValueTreeState::ButtonAttachment (p.apvts, ParamIDs::autoGain, ag));
        modeBar.onPick = [this] (int i) { choose (ParamIDs::mode, i); }; barsBar.onPick = [this] (int i) { choose (ParamIDs::bars[proc.mode()], i); }; endBar.onPick = [this] (int i) { choose (ParamIDs::end[proc.mode()], i); }; pageBar.onPick = [this] (int i) { proc.setPage (i); };
        regenerate.onClick = [this] { proc.regenerate(); }; panel.onMessage = [this] (const juce::String& s) { toast.say (s); };
        addChildComponent (entry); refresh();
    }

    void refresh()
    {
        const int m = proc.mode(); modeBar.setSelected (m); barsBar.setLabels (m == 0 ? juce::StringArray { juce::String::fromUTF8 ("\xc2\xbd"), "1", "2", "4", "8" } : juce::StringArray { "2", "4", "8", "16", "32" }); barsBar.setSelected (index (ParamIDs::bars[m])); endBar.setLabels (m == 0 ? juce::StringArray { "CUT", "RING OUT" } : juce::StringArray { "LOOP", "FADE OUT" }); endBar.setSelected (index (ParamIDs::end[m])); pageBar.setSelected (proc.session().page[(size_t) m]);
        intensity.setVisible (m == 0); density.setVisible (m == 1); regenerate.setEnabled (! proc.session().clips.empty()); panel.refresh(); wheel.repaint(); for (auto* c : cards) c->refresh(); repaint (590, 0, 150, 42);
    }
    /** Things that move on their own: play heads, rendering dots, the capture meter. */
    void animate()
    {
        const bool moving = proc.playPosition() >= 0, waiting = ! proc.session().clips.empty() && ! proc.allReady(); if (moving || proc.isCapturing()) panel.repaint(); if (moving) wheel.repaint(); if (moving || waiting) for (auto* c : cards) c->repaint(); toast.tick();
        time.setAlpha (delay.slider.getValue() > 0.0 || time.slider.isMouseOverOrDragging() ? 1.0f : 0.45f); // nothing to time until there's some delay
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::salmon); g.setColour (col::yellow); g.fillRect (0, 0, kWidth, 42); g.setColour (col::white); g.fillRoundedRectangle (680, 9, 56, 24, 12); g.fillRoundedRectangle (752, 9, 230, 24, 12); g.setColour (col::ink.withAlpha (0.3f)); g.fillRoundedRectangle (899.2f, 14, 1.5f, 14, 0.75f);
        drawText (g, "HOST BPM", 596, 25.7f, font (Weight::SemiBold, 13, 1.6f), col::ink, Anchor::Start); const double b = proc.bpm(); drawText (g, std::abs (b - std::round (b)) < 0.05 ? juce::String (juce::roundToInt (b)) : juce::String (b, 1), 708, 25.7f, font (Weight::Bold, 13, 0.6f), col::ink);
        if (logo != nullptr) logo->drawWithin (g, { 26, 56, 64, 65 }, juce::RectanglePlacement::centred, 1.0f);
        drawText (g, "BRAVE NEW WORLDS", 104, 85, font (Weight::Bold, 27, 2.6f), col::white, Anchor::Start); drawText (g, "Sound Aquarium Recording", 105, 110, font (Weight::Medium, 15.5f, 0.3f), col::white, Anchor::Start);
        const auto small = font (Weight::Bold, 11, 1.8f); drawText (g, "BARS", 28, 434, small, col::ink, Anchor::Start); drawText (g, "END", 316, 434, small, col::ink, Anchor::Start); drawText (g, "SOUNDS", 561, 434, small, col::ink, Anchor::Start);
        const auto ends = font (Weight::SemiBold, 15); drawText (g, "0", 605, 349, ends, col::ink); drawText (g, "11", 751, 349, ends, col::ink);
    }

    // ---- dropping files anywhere on the faceplate
    bool isInterestedInFileDrag (const juce::StringArray& f) override { return std::any_of (f.begin(), f.end(), looksLikeAudio); }
    void fileDragMove (const juce::StringArray&, int x, int y) override { panel.setDropHint (true, target (x, y)); }
    void fileDragEnter (const juce::StringArray& f, int x, int y) override { fileDragMove (f, x, y); }
    void fileDragExit (const juce::StringArray&) override { panel.setDropHint (false, -1); }
    void filesDropped (const juce::StringArray& files, int x, int y) override
    {
        int replace = target (x, y); panel.setDropHint (false, -1); for (auto& f : files) if (looksLikeAudio (f)) { const auto m = proc.addClip (juce::File (f), replace); if (m.isNotEmpty()) toast.say (m); replace = -1; }
    }

    PillButton bypass { "BYPASS" }; ZoneButton menuZone { "MENU", true, true }, saveZone { "SAVE", false, false };
    SegBar modeBar { { "RISER", "TEXTURE" }, 97, 12.0f, 1.6f }, barsBar { { "", "1", "2", "4", "8" }, 42, 14.0f, 0.0f }, endBar { { "CUT", "RING OUT" }, 88, 11.0f, 1.4f }, pageBar { { juce::String::fromUTF8 ("1\xe2\x80\x93" "6"), juce::String::fromUTF8 ("7\xe2\x80\x93" "12") }, 56, 13.0f, 0.0f };
    DotButton ag { DotButton::Icon::ag, "AG" }; ActionPill regenerate { "REGENERATE", 13.0f, 2.0f }; ClipPanel panel; NoteWheel wheel; juce::OwnedArray<CardView> cards; Toast toast;
    ParamKnob output { "OUTPUT", 21, 4, true, 46, 11, 1.8f, Weight::SemiBold }, drive { "DRIVE", 21, 4, false, 46, 11, 1.8f, Weight::SemiBold }, filter { "FILTER", 21, 4, true, 46, 11, 1.8f, Weight::SemiBold }, phaser { "PHASER", 21, 4, false, 46, 11, 1.8f, Weight::SemiBold },
        chorus { "CHORUS", 21, 4, false, 46, 11, 1.8f, Weight::SemiBold }, reverb { "REVERB", 21, 4, false, 46, 11, 1.8f, Weight::SemiBold }, delay { "DELAY", 21, 4, false, 46, 11, 1.8f, Weight::SemiBold }, time { "TIME", 21, 4, false, 46, 11, 1.8f, Weight::SemiBold }, intensity { "INTENSITY", 80, 8, false, 135, 15, 3.2f }, density { "DENSITY", 80, 8, false, 135, 15, 3.2f };

private:
    template <typename C> void place (C& c, juce::Rectangle<int> r) { addAndMakeVisible (c); c.setBounds (r); }
    int target (int x, int y) const { return panel.replaceTarget (juce::Point<int> (x, y) - panel.getPosition()); }
    int index (const char* id) const { return juce::roundToInt (proc.apvts.getRawParameterValue (id)->load()); }
    void choose (const char* id, int i) { auto* p = proc.apvts.getParameter (id); p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 ((float) i)); p->endChangeGesture(); refresh(); }
    void knob (ParamKnob& k, const char* id, float x, float y, const char* tip)
    {
        addAndMakeVisible (k); k.slider.setTooltip (tip); k.placeAt (x, y); auto* p = proc.apvts.getParameter (id); sliders.add (new juce::SliderParameterAttachment (*p, k.slider)); k.slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()), juce::ModifierKeys::altModifier); k.slider.setMouseCursor (juce::MouseCursor::PointingHandCursor);
        k.slider.onDoubleClick = [this, &k, p] { entry.open (juce::Rectangle<int> (84, 28).withCentre (k.getKnobCentre().toInt()), p->getCurrentValueAsText(), [p] (const juce::String& t) { if (t.trim().isEmpty()) return; p->beginChangeGesture(); p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, p->getValueForText (t))); p->endChangeGesture(); }); };
    }

    BraveNewWorldsProcessor& proc; std::unique_ptr<juce::Drawable> logo; ValueEntry entry;
    struct ClickAway final : juce::MouseListener { explicit ClickAway (ValueEntry& e) : entry (e) {} void mouseDown (const juce::MouseEvent& e) override { if (entry.isVisible() && e.eventComponent != &entry && ! entry.isParentOf (e.eventComponent)) entry.dismiss (true); } ValueEntry& entry; } clickAway { entry };
    juce::OwnedArray<juce::SliderParameterAttachment> sliders; juce::OwnedArray<juce::AudioProcessorValueTreeState::ButtonAttachment> buttons;
};

//==============================================================================
BraveNewWorldsEditor::BraveNewWorldsEditor (BraveNewWorldsProcessor& p) : juce::AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&lnf); face = std::make_unique<Faceplate> (p); addAndMakeVisible (*face); tooltips.toFront (false); face->setBounds (0, 0, kWidth, kHeight);
    face->menuZone.onClick = [this] { showMenu(); }; face->saveZone.onClick = [this] { chooseAndSavePreset(); }; face->panel.onBrowse = [this] { chooseClip(); }; applySize(); refreshPresetLabel(); startTimerHz (30);
}
BraveNewWorldsEditor::~BraveNewWorldsEditor() { stopTimer(); proc.stopPlaying(); /* nothing left on screen to stop it with */ fileChooser.reset(); face.reset(); setLookAndFeel (nullptr); }
void BraveNewWorldsEditor::applySize() { const float s = juce::jlimit (0.5f, 3.0f, proc.uiScale.load()); face->setTransform (juce::AffineTransform::scale (s)); setSize (juce::roundToInt ((float) kWidth * s), juce::roundToInt ((float) kHeight * s)); }
void BraveNewWorldsEditor::say (const juce::String& s) { face->toast.say (s); }

void BraveNewWorldsEditor::timerCallback()
{
    if (const int r = proc.revision(); r != seenRevision) { seenRevision = r; face->refresh(); }
    if (proc.isCapturing() && proc.captureIsFull()) { const auto m = proc.finishCapture(); say (m.isNotEmpty() ? m : juce::String ("Captured the most a chord can be")); }
    face->animate(); const bool asleep = proc.hostIsAsleep(); if (asleep && ! toldAsleep) say ("Your DAW isn't running this track. Press play there to hear it"); toldAsleep = asleep;
    if (savedFlashTicks > 0 && --savedFlashTicks == 0) face->saveZone.setButtonText ("SAVE"); refreshPresetLabel();
}

void BraveNewWorldsEditor::showMenu()
{
    const auto files = proc.presets.list(); const auto current = proc.presets.currentFile; juce::PopupMenu m; m.addSectionHeader ("BRAVE NEW WORLDS " BNW_VERSION_STRING); if (files.isEmpty()) m.addItem (-1, "No presets saved yet", false, false);
    for (int i = 0; i < files.size(); ++i) m.addItem (1000 + i, PresetManager::displayName (files[i]), true, files[i] == current); m.addSeparator();
    m.addItem (1, "Previous preset", ! files.isEmpty()); m.addItem (2, "Next preset", ! files.isEmpty()); m.addItem (3, "Save preset..."); m.addItem (7, "Load preset file..."); m.addItem (4, "Delete \"" + proc.presets.currentName + "\"", current.existsAsFile()); m.addItem (5, "Reset knobs to default"); m.addItem (6, "Show presets folder"); m.addSeparator();
    m.addSectionHeader ("WAVS ARE SAVED IN"); m.addItem (-2, BraveNewWorldsProcessor::audioFolder().getFullPathName().replace (juce::File::getSpecialLocation (juce::File::userHomeDirectory).getFullPathName(), "~"), false, false); m.addItem (8, "Show that folder"); m.addItem (9, "Choose another folder..."); m.addSeparator();
    juce::PopupMenu sizes; for (int i = 0; i < (int) std::size (kUiScales); ++i) sizes.addItem (200 + i, juce::String (juce::roundToInt (kUiScales[i] * 100.0f)) + " %", true, std::abs (proc.uiScale.load() - kUiScales[i]) < 0.01f); m.addSubMenu ("Interface size", sizes);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&face->menuZone), [safe = juce::Component::SafePointer<BraveNewWorldsEditor> (this), files, current] (int r)
    {
        if (safe == nullptr) return; auto& e = *safe; auto& ps = e.proc.presets;
        if (r >= 1000 && r - 1000 < files.size()) ps.load (files[r - 1000]); else if (r >= 200 && r < 200 + (int) std::size (kUiScales)) { e.proc.uiScale.store (kUiScales[r - 200]); e.applySize(); }
        else if (r == 1) ps.step (-1); else if (r == 2) ps.step (1); else if (r == 3) e.chooseAndSavePreset(); else if (r == 4) ps.remove (current); else if (r == 5) ps.resetToDefault(); else if (r == 6) PresetManager::getFolder().startAsProcess(); else if (r == 7) e.chooseAndLoadPreset();
        else if (r == 8) { const auto f = BraveNewWorldsProcessor::audioFolder(); f.createDirectory(); f.startAsProcess(); } else if (r == 9) e.chooseAudioFolder(); e.refreshPresetLabel();
    });
}
void BraveNewWorldsEditor::chooseClip()
{
    fileChooser = std::make_unique<juce::FileChooser> ("Choose a chord", juce::File::getSpecialLocation (juce::File::userMusicDirectory), kAudioTypes);
    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe = juce::Component::SafePointer<BraveNewWorldsEditor> (this)] (const juce::FileChooser& fc) { const auto f = fc.getResult(); if (safe == nullptr || f == juce::File()) return; const auto m = safe->proc.addClip (f, -1); if (m.isNotEmpty()) safe->say (m); });
}
void BraveNewWorldsEditor::chooseAudioFolder()
{
    fileChooser = std::make_unique<juce::FileChooser> ("Where should WAVs go?", BraveNewWorldsProcessor::audioFolder());
    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [safe = juce::Component::SafePointer<BraveNewWorldsEditor> (this)] (const juce::FileChooser& fc) { const auto f = fc.getResult(); if (safe != nullptr && f.isDirectory()) { BraveNewWorldsProcessor::setAudioFolder (f); safe->say ("WAVs will be saved in " + f.getFileName()); } });
}
void BraveNewWorldsEditor::chooseAndSavePreset()
{
    const auto current = proc.presets.currentFile; const auto start = current.existsAsFile() ? current : PresetManager::getFolder().getChildFile (PresetManager::suggestName() + PresetManager::kExtension);
    fileChooser = std::make_unique<juce::FileChooser> ("Save preset", start, juce::String ("*") + PresetManager::kExtension);
    fileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting, [safe = juce::Component::SafePointer<BraveNewWorldsEditor> (this)] (const juce::FileChooser& fc) { const auto f = fc.getResult(); if (safe != nullptr && f != juce::File()) safe->savePresetTo (f); });
}
void BraveNewWorldsEditor::chooseAndLoadPreset()
{
    fileChooser = std::make_unique<juce::FileChooser> ("Load preset", PresetManager::getFolder(), juce::String ("*") + PresetManager::kExtension);
    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe = juce::Component::SafePointer<BraveNewWorldsEditor> (this)] (const juce::FileChooser& fc) { const auto f = fc.getResult(); if (safe == nullptr || f == juce::File()) return; if (! safe->proc.presets.load (f)) safe->showProblem ("Preset not loaded", f.getFileName() + " isn't a Brave New Worlds preset."); safe->refreshPresetLabel(); });
}
bool BraveNewWorldsEditor::savePresetTo (const juce::File& f)
{
    const auto r = proc.presets.saveTo (f); if (r.failed()) { showProblem ("Preset not saved", r.getErrorMessage()); return false; } face->saveZone.setButtonText ("SAVED"); savedFlashTicks = 45; refreshPresetLabel(); return true;
}
void BraveNewWorldsEditor::showProblem (const juce::String& title, const juce::String& message)
{
    juce::NativeMessageBox::showForOptionsAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::WarningIcon).withTitle (title).withMessage (message).withButton ("OK", 1).withAssociatedComponent (this), std::function<void (int)> {});
}
void BraveNewWorldsEditor::refreshPresetLabel() { const auto& f = proc.presets.currentFile; const auto l = f != juce::File() ? f.getFileNameWithoutExtension().toUpperCase() : juce::String ("MENU"); if (face->menuZone.getButtonText() != l) face->menuZone.setButtonText (l); }
