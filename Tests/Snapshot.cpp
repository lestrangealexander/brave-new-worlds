// Developer tool: works the Texture Lab faceplate the way a user would, with audio running, and saves PNGs.
//   BNWSnapshot <output folder> [clip.wav ...]
// With no clips it plays itself some plucked chords.
#include "PluginEditor.h"
#include <cmath>

#include "ui/Face.h"

using namespace bnw::ui;

namespace
{
int failures = 0;
void check (bool ok, const juce::String& what) { std::printf ("  %s  %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8()); std::fflush (stdout); if (! ok) ++failures; }

template <typename T> void collect (juce::Component& root, std::vector<T*>& out) { for (auto* c : root.getChildren()) { if (auto* t = dynamic_cast<T*> (c)) out.push_back (t); collect<T> (*c, out); } }
template <typename T> std::vector<T*> all (juce::Component& root) { std::vector<T*> v; collect<T> (root, v); return v; }

juce::MouseEvent mouse (juce::Component& c, juce::Point<float> at, juce::Point<float> from, int clicks = 1)
{
    const auto now = juce::Time::getCurrentTime();
    return { juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, from, now, clicks, at != from };
}
void press (juce::Component& c, juce::Point<float> p) { c.mouseDown (mouse (c, p, p)); c.mouseUp (mouse (c, p, p)); }

/** Six plucked strings, roughly a guitar: bright at the start, each partial dying at its own rate. */
juce::File pluck (const juce::File& dir, const juce::String& name, std::initializer_list<int> midi, double seconds, double fs)
{
    juce::AudioBuffer<float> b (2, (int) (seconds * fs)); b.clear(); int s = 0; juce::Random rng (7);
    for (int m : midi)
    {
        const double f = 440.0 * std::pow (2.0, (m - 69) / 12.0); const int from = (int) (s * 0.012 * fs);
        for (int h = 1; h < 24 && f * h < 9000.0; ++h)
        {
            const double a = 0.11 * std::pow (h, -1.25) * std::abs (std::sin (0.19 * h * juce::MathConstants<double>::pi)) * 2.2, d = 1.1 + 0.55 * h + f / 700.0, w = juce::MathConstants<double>::twoPi * f * h * std::sqrt (1.0 + 0.00006 * h * h) / fs, ph = rng.nextDouble() * 6.28;
            for (int i = from; i < b.getNumSamples(); ++i) { const double t = (i - from) / fs; const auto v = (float) (a * std::exp (-d * t) * (1.0 - std::exp (-t * 900.0)) * std::sin (w * (i - from) + ph)); b.addSample (0, i, v * (0.6f + 0.13f * (float) s)); b.addSample (1, i, v * (1.25f - 0.13f * (float) s)); }
        }
        ++s;
    }
    const auto f = dir.getChildFile (name + ".wav"); f.deleteFile(); std::unique_ptr<juce::OutputStream> os = f.createOutputStream(); juce::WavAudioFormat wav; auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (fs).withNumChannels (2).withBitsPerSample (24)); w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); return f;
}

struct Head final : juce::AudioPlayHead
{
    double bpm = 102.0; int num = 4, den = 4;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setBpm (bpm); p.setTimeSignature (juce::AudioPlayHead::TimeSignature { num, den }); p.setIsPlaying (true); return p; }
};

struct WavInfo { double fs = 0, seconds = 0; int bits = 0, channels = 0; float peak = 0; juce::AudioBuffer<float> audio; };
WavInfo readWav (const juce::File& f)
{
    WavInfo w; juce::AudioFormatManager m; m.registerBasicFormats(); std::unique_ptr<juce::AudioFormatReader> r (m.createReaderFor (f)); if (r == nullptr) return w;
    w.fs = r->sampleRate; w.seconds = (double) r->lengthInSamples / r->sampleRate; w.bits = (int) r->bitsPerSample; w.channels = (int) r->numChannels; w.audio.setSize (2, (int) r->lengthInSamples); r->read (&w.audio, 0, w.audio.getNumSamples(), 0, true, true); w.peak = w.audio.getMagnitude (0, w.audio.getNumSamples()); return w;
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File outDir (argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (argv[1])) : juce::File::getCurrentWorkingDirectory()); outDir.createDirectory();
    const auto scratch = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("bnw-snapshot"); scratch.deleteRecursively(); scratch.createDirectory(); const auto wavs = scratch.getChildFile ("wavs"); wavs.createDirectory();
    const auto folderBefore = TextureLabProcessor::audioFolder(); TextureLabProcessor::setAudioFolder (wavs);

    // presets saved while it was called Brave New Worlds come along the first time it runs
    if (const juce::File now = PresetManager::primaryFolder(), old (now.getFullPathName().replace ("Texture Lab", "Brave New Worlds")); ! now.isDirectory())
    {
        const bool mine = ! old.isDirectory(); old.getChildFile ("Pads").createDirectory(); old.getChildFile ("Pads/Wide.bnwpreset").replaceWithText ("<BNW/>"); const auto got = PresetManager::getFolder(); check (got == now && got.getChildFile ("Pads/Wide.texturelab").existsAsFile() && old.getChildFile ("Pads/Wide.bnwpreset").existsAsFile(), "presets from the old name are copied over, and the originals left"); if (mine) old.deleteRecursively(); got.getChildFile ("Pads").deleteRecursively();
    }

    std::vector<juce::File> clips; for (int i = 2; i < argc; ++i) clips.push_back (juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (argv[i]))); const bool own = ! clips.empty();
    if (! own) { clips = { pluck (scratch, "Guitar Em", { 40, 47, 52, 55, 59, 64 }, 2.6, 48000), pluck (scratch, "Guitar F", { 41, 48, 53, 57, 60, 65 }, 2.4, 48000), pluck (scratch, "Guitar Am", { 45, 52, 57, 60, 64 }, 2.4, 44100), pluck (scratch, "Guitar Dm", { 50, 57, 62, 65 }, 2.2, 48000) }; }

    constexpr double fs = 48000.0; constexpr int block = 256; Head head; TextureLabProcessor proc; proc.setPlayHead (&head); proc.setPlayConfigDetails (2, 2, fs, block); proc.prepareToPlay (fs, block);
    auto set = [&proc] (const char* id, float v) { auto* p = proc.apvts.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (v)); }; auto get = [&proc] (const char* id) { return proc.apvts.getRawParameterValue (id)->load(); };
    juce::AudioBuffer<float> buf (2, block); juce::MidiBuffer midi; float loudestIn = 0, loudestOut = 0, biggestStep = 0, last = 0; std::vector<float>* tape = nullptr; const juce::AudioBuffer<float>* feed = nullptr; int feedAt = 0; double slowest = 0;
    // audio and messages take turns; audio runs in step with the clock so play heads move as they would
    auto run = [&] (int ms)
    {
        for (int done = 0; done < ms; done += 16)
        {
            for (int b = 0; b < 3; ++b)
            {
                buf.clear(); if (feed != nullptr) { const int n = juce::jmin (block, feed->getNumSamples() - feedAt); if (n > 0) { for (int c = 0; c < 2; ++c) buf.copyFrom (c, 0, *feed, c, feedAt, n); feedAt += n; } } loudestIn = juce::jmax (loudestIn, buf.getMagnitude (0, block));
                const auto t = juce::Time::getHighResolutionTicks(); proc.processBlock (buf, midi); slowest = juce::jmax (slowest, juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t)); loudestOut = juce::jmax (loudestOut, buf.getMagnitude (0, block)); if (tape != nullptr) tape->insert (tape->end(), buf.getReadPointer (0), buf.getReadPointer (0) + block); for (int i = 0; i < block; ++i) { biggestStep = juce::jmax (biggestStep, std::abs (buf.getSample (0, i) - last)); last = buf.getSample (0, i); }
            }
            juce::MessageManager::getInstance()->runDispatchLoopUntil (16);
        }
    };
    auto waitReady = [&] (double most = 240.0) { const auto t0 = juce::Time::getMillisecondCounterHiRes(); run (400); while (! proc.allReady() && juce::Time::getMillisecondCounterHiRes() - t0 < most * 1000.0) run (100); run (100); return (juce::Time::getMillisecondCounterHiRes() - t0) * 0.001; };

    std::unique_ptr<juce::AudioProcessorEditor> made (proc.createEditor()); auto& ed = dynamic_cast<TextureLabEditor&> (*made); ed.setVisible (true); auto* drop = all<juce::Component> (ed).empty() ? nullptr : dynamic_cast<juce::FileDragAndDropTarget*> (ed.getChildComponent (0));
    auto shoot = [&] (const juce::String& name) { auto img = ed.createComponentSnapshot (ed.getLocalBounds(), true, 1.0f); const auto f = outDir.getChildFile (name); f.deleteFile(); juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os); std::printf ("wrote %s\n", f.getFileName().toRawUTF8()); };
    auto cards = all<CardView> (ed); auto* panel = all<ClipPanel> (ed)[0]; auto* wheel = all<NoteWheel> (ed)[0]; auto* toast = all<Toast> (ed)[0]; auto bars = all<SegBar> (ed); auto named = [&] (const juce::String& s) { for (auto* b : all<juce::Button> (ed)) if (b->getButtonText() == s || b->getName() == s) return b; return (juce::Button*) nullptr; };

    std::printf ("Texture Lab %s: faceplate checks\n", BNW_VERSION_STRING); run (700);
    check (ed.getWidth() == 1000 && ed.getHeight() == 660, "1000 x 660 at 100 %"); check (cards.size() == 6 && bars.size() == 4 && drop != nullptr, "six cards, four switches, somewhere to drop a clip"); check (std::abs (proc.bpm() - 102.0) < 0.001, "follows the host's tempo: " + juce::String (proc.bpm(), 1)); shoot ("bnw_empty.png");

    // ---- one chord: drop it, and the first six appear
    check (drop->isInterestedInFileDrag ({ clips[0].getFullPathName() }) && ! drop->isInterestedInFileDrag ({ "/tmp/readme.txt" }), "takes audio files, not others"); drop->filesDropped ({ clips[0].getFullPathName() }, 100, 350); run (30);
    check (proc.session().clips.size() == 1, "a dropped file becomes the first chord"); std::printf ("        heard %s, %.0f cents\n", proc.session().clips[0].chordName().toRawUTF8(), (double) proc.session().clips[0].clip->heard.cents); if (! own) check (proc.session().clips[0].chordName() == "Em", "hears it as Em");
    shoot ("bnw_rendering.png"); double secs = waitReady(); check (proc.allReady(), "six risers rendered by themselves in " + juce::String (secs, 1) + " s"); shoot ("bnw_riser_one.png");

    // ---- play it, watch it move, stop it
    const auto& firstOutline = proc.cardAudio (1)->outline; check (firstOutline.back() > firstOutline.front(), "a riser ends louder than it starts"); loudestOut = biggestStep = 0; slowest = 0; press (*cards[0], { 5, 5 }); cards[1]->play.onClick(); run (1500); const double p1 = proc.playPosition();
    check (p1 > 0.1 && proc.isSounding (1) && ! proc.isSounding (0), "one card plays alone (" + juce::String (p1 * 100, 0) + " % through)"); check (loudestOut > 0.003f, "it is heard at the output"); shoot ("bnw_playing.png"); cards[3]->play.onClick(); run (300); check (proc.isSounding (3) && ! proc.isSounding (1), "starting another stops the first");
    cards[3]->play.onClick(); run (100); loudestOut = 0; run (100); check (loudestOut < 1e-6f && proc.playPosition() < 0, "stop is silent"); cards[2]->play.onClick(); cards[2]->play.onClick(); run (60); loudestOut = 0; run (100); check (loudestOut < 1e-6f, "play then stop straight away stays stopped"); std::printf ("        slowest audio block %.2f ms of %.2f\n", slowest * 1000, block / fs * 1000);

    // ---- a card goes round until it's stopped, with nothing else in the sound
    { std::vector<float> took; tape = &took; cards[0]->play.onClick(); run (11000); tape = nullptr; const auto c = proc.cardAudio (0); const size_t n = c->audio.size(); check (proc.isSounding (0) && took.size() > 2 * n + 2000, "a riser is still looping after two times round"); size_t from = 0; while (from < took.size() && juce::exactlyEqual (took[from], 0.0f)) ++from; juce::ignoreUnused (from);
      // line the recording up with the card, then every sample should be the card at one fixed gain
      double best = -1; size_t shift = 0; for (size_t s = 0; s < 2400; ++s) { double ab = 0, aa = 1e-12, bb = 1e-12; for (size_t i = n - 6000; i < n - 200; i += 3) { const double x = took[i + s], y = c->audio.l[i]; ab += x * y; aa += x * x; bb += y * y; } const double r = ab / std::sqrt (aa * bb); if (r > best) { best = r; shift = s; } } double ab = 0, bb = 1e-12; for (size_t i = n / 2; i < n; ++i) { ab += took[i + shift] * c->audio.l[i]; bb += c->audio.l[i] * c->audio.l[i]; } const double g = ab / bb; double worst = 0; for (size_t i = 4000; i + shift < took.size(); ++i) worst = juce::jmax (worst, std::abs (took[i + shift] - g * c->audio.l[i % n]));
      check (worst < 1e-4, "and it is only the card, sample for sample, all the way (largest stray " + juce::String (juce::Decibels::gainToDecibels (worst, -200.0), 0) + " dB)"); cards[0]->play.onClick(); run (250); check (! proc.isSounding (0), "until stop"); }

    // ---- the effects, live
    { const auto level = [&] (int ms) { std::vector<float> t; tape = &t; run (ms); tape = nullptr; double e = 0; for (float v : t) e += v * v; return 10.0 * std::log10 (e / (double) t.size() + 1e-20); };
      const auto plainWav = readWav (cards[1]->drag.makeFile()); proc.togglePlay (1); run (2600); set (ParamIDs::filter, -1.0f); run (200); const double shut = level (500); set (ParamIDs::filter, 0.0f); run (200); const double open = level (500); check (open - shut > 4.0, "closing FILTER is heard at once while the card plays (" + juce::String (shut - open, 1) + " dB)"); check (proc.cardState (1) == TextureLabProcessor::CardState::ready, "without making the card again");
      ParamKnob* timeKnob = nullptr; for (auto* k : all<ParamKnob> (ed)) if (k->getBounds().contains (924, 346)) timeKnob = k; check (timeKnob != nullptr && timeKnob->getAlpha() < 0.6f, "TIME is faint while there's no DELAY"); set (ParamIDs::delay, 0.6f); run (120); check (timeKnob->getAlpha() > 0.99f, "and lights up with it"); set (ParamIDs::reverb, 0.5f); set (ParamIDs::chorus, 0.5f); set (ParamIDs::drive, 0.3f); set (ParamIDs::filter, -0.25f); run (700); shoot ("bnw_effects.png"); std::printf ("        FILTER %s, TIME %s, DELAY %s\n", proc.apvts.getParameter (ParamIDs::filter)->getCurrentValueAsText().toRawUTF8(), proc.apvts.getParameter (ParamIDs::delayTime)->getCurrentValueAsText().toRawUTF8(), proc.apvts.getParameter (ParamIDs::delay)->getCurrentValueAsText().toRawUTF8());
      const auto wetWav = readWav (cards[1]->drag.makeFile()); check (wetWav.audio.getNumSamples() == plainWav.audio.getNumSamples(), "DRAG prints the effects, still exactly in time"); float d = 0; for (int i = 0; i < juce::jmin (wetWav.audio.getNumSamples(), plainWav.audio.getNumSamples()); ++i) d = juce::jmax (d, std::abs (wetWav.audio.getSample (0, i) - plainWav.audio.getSample (0, i))); check (d > 0.02f, "and they are in the file"); check (wetWav.peak < 0.97f, "which doesn't clip"); proc.stopPlaying(); run (300); loudestOut = 0; run (200); check (loudestOut < 1e-6f, "stopping lets the echoes go too");
      const auto typed = [&] (const char* id, const char* t) { auto* p = proc.apvts.getParameter (id); return p->convertFrom0to1 (p->getValueForText (t)); }; check (std::abs (typed (ParamIDs::filter, "hp 300") - bnw::filterKnob (300, true)) < 0.01f && std::abs (typed (ParamIDs::filter, "LP 1.2k") - bnw::filterKnob (1200, false)) < 0.01f && std::abs (typed (ParamIDs::filter, "off")) < 0.001f, "FILTER takes typed frequencies"); check (std::abs (typed (ParamIDs::delayTime, "1/4 d") - 6.0f) < 0.01f && std::abs (typed (ParamIDs::delay, "40") - 0.4f) < 0.01f, "TIME and DELAY take typed values");
      for (auto* id : { ParamIDs::drive, ParamIDs::filter, ParamIDs::chorus, ParamIDs::reverb, ParamIDs::delay }) set (id, 0.0f); const auto again = readWav (cards[1]->drag.makeFile()); float e = 0; for (int i = 0; i < again.audio.getNumSamples(); ++i) e = juce::jmax (e, std::abs (again.audio.getSample (0, i) - plainWav.audio.getSample (0, i))); check (e < 3.0f / 8388608.0f, "all back to zero: the plain card again"); }

    // ---- the chord sequence
    for (size_t i = 1; i < clips.size() && i < 4; ++i) { drop->filesDropped ({ clips[i].getFullPathName() }, 160, 356); run (30); } check (proc.session().clips.size() == juce::jmin ((size_t) 4, clips.size()), "each new drop joins the sequence"); 
    for (auto& c : proc.session().clips) std::printf ("        %-10s %s\n", c.chordName().toRawUTF8(), c.clip->name.toRawUTF8());
    if (! own) check (proc.session().clips[1].chordName() == "F" && proc.session().clips[2].chordName() == "Am" && proc.session().clips[3].chordName() == "Dm", "hears F, Am and Dm");
    proc.selectClip (1); run (40); { const juce::Point<float> a (14 + 248.0f * 0.25f, 80), b (14 + 248.0f * 0.375f, 80); panel->mouseDown (mouse (*panel, a, a)); panel->mouseDrag (mouse (*panel, b, a)); panel->mouseUp (mouse (*panel, b, a)); }
    { double sum = 0; for (auto& c : proc.session().clips) sum += c.len; check (std::abs (proc.session().clips[0].len / sum - 0.375) < 0.01, "dragging a divider gives the first chord three beats of eight"); }
    const auto nameWas = proc.session().clips[1].chordName(); const auto on = proc.session().clips[1].on; press (*wheel, NoteWheel::labelCentre (7)); check (proc.session().clips[1].on[1] != on[1], "clicking Db on the wheel changes the chord (" + nameWas + " to " + proc.session().clips[1].chordName() + ")"); press (*wheel, NoteWheel::labelCentre (7)); check (proc.session().clips[1].on == on, "clicking it again puts it back");
    secs = waitReady(); check (proc.allReady(), "re-rendered for the new sequence in " + juce::String (secs, 1) + " s"); shoot ("bnw_riser.png");

    // ---- stack, level, lock, regenerate, drag out
    cards[0]->stack.onClick(); cards[2]->stack.onClick(); run (40); check (proc.stackSize() == 2 && cards[0]->drag.getLabel().startsWith ("DRAG ") && cards[1]->drag.getLabel() == "DRAG", "two cards stacked; their DRAG says so"); { const juce::Point<float> a (70, 80), b (70, 120); cards[2]->mouseDown (mouse (*cards[2], a, a)); cards[2]->mouseDrag (mouse (*cards[2], b, a)); } check (std::abs (proc.session().cards[0][2].gainDb + 6.0f) < 0.05f, "dragging down on a stacked waveform turns it down (" + juce::String (proc.session().cards[0][2].gainDb, 1) + " dB)");
    cards[0]->play.onClick(); run (500); check (proc.isSounding (0) && proc.isSounding (2) && ! proc.isSounding (1), "stacked cards play together"); shoot ("bnw_stack.png"); proc.stopPlaying(); cards[1]->lock.onClick(); const auto seeds = proc.session().cards[0]; named ("REGENERATE")->onClick(); run (30); const auto& now = proc.session().cards[0];
    check (now[1].seed == seeds[1].seed && now[0].seed != seeds[0].seed && now[5].seed != seeds[5].seed && now[6].seed == seeds[6].seed, "REGENERATE gives new takes on this page, except the locked card"); check (proc.cardState (1) == TextureLabProcessor::CardState::ready && proc.cardState (0) != TextureLabProcessor::CardState::ready, "only those re-render"); { juce::String p; check (proc.exportCard (0, p) == juce::File() && p.isNotEmpty(), "saving mid-render says to wait"); } waitReady();
    const auto one = cards[1]->drag.makeFile(); const auto w1 = readWav (one); std::printf ("        %s\n", one.getFileName().toRawUTF8()); const double want = 2 * 4 * 60.0 / 102.0; check (w1.bits == 24 && w1.channels == 2 && std::abs (w1.fs - fs) < 0.1 && std::abs (w1.seconds - want) < 1.5 / fs, "DRAG writes a 24-bit stereo WAV exactly two bars long (" + juce::String (w1.seconds, 4) + " s)"); check (w1.peak > 0.01f && w1.peak <= 1.0f, "peaking at " + juce::String (juce::Decibels::gainToDecibels (w1.peak), 1) + " dBFS");
    const auto two = cards[0]->drag.makeFile(); std::printf ("        %s\n", two.getFileName().toRawUTF8()); check (two.existsAsFile() && two.getFileName().contains ("+"), "a stack saves as one WAV"); check (one.getParentDirectory() == wavs, "saved in the chosen folder"); cards[1]->drag.mouseDown (mouse (cards[1]->drag, { 10, 10 }, { 10, 10 })); cards[1]->drag.mouseUp (mouse (cards[1]->drag, { 10, 10 }, { 10, 10 })); check (toast->getText().startsWith ("Saved "), "clicking DRAG saves and says so");

    // ---- lengths and endings
    bars[1]->pick (1); run (60); check (std::abs (proc.bars() - 1.0) < 1e-9 && std::abs (get (ParamIDs::bars[0]) - 1.0f) < 0.01f, "BARS 1"); bars[2]->pick (1); waitReady(); const auto ring = readWav (cards[1]->drag.makeFile()); set (ParamIDs::reverb, 1.0f); const auto longer = readWav (cards[1]->drag.makeFile()); set (ParamIDs::reverb, 0.0f); check (longer.seconds > ring.seconds + 1.0, "and REVERB rings on after that (" + juce::String (longer.seconds, 2) + " s)"); check (ring.seconds > want * 0.5 + 0.3, "RING OUT runs on past the bar (" + juce::String (ring.seconds, 2) + " s for " + juce::String (want * 0.5, 2) + ")"); bars[2]->pick (0); bars[1]->pick (2);

    // ---- textures
    bars[0]->pick (1); run (60); check (proc.mode() == 1 && bars[1]->getLabels()[0] == "2" && bars[2]->getLabels()[0] == "LOOP", "TEXTURE has its own lengths and endings"); bars[1]->pick (1); secs = waitReady(); check (proc.allReady(), "six textures rendered in " + juce::String (secs, 1) + " s"); check (! proc.session().cards[1][1].locked && proc.stackSize() == 0, "cards keep their own state in each mode");
    set (ParamIDs::chorus, 0.5f); set (ParamIDs::phaser, 0.4f); set (ParamIDs::reverb, 0.3f); cards[0]->play.onClick(); biggestStep = 0; run (700); shoot ("bnw_texture.png"); { const auto t = readWav (cards[0]->drag.makeFile()); const int n = t.audio.getNumSamples(); float inside = 0; for (int i = 1; i < n; ++i) inside = juce::jmax (inside, std::abs (t.audio.getSample (0, i) - t.audio.getSample (0, i - 1))); const float join = std::abs (t.audio.getSample (0, 0) - t.audio.getSample (0, n - 1)); check (join <= inside, "the loop joins without a step, effects and all"); for (auto* id : { ParamIDs::chorus, ParamIDs::phaser, ParamIDs::reverb }) set (id, 0.0f); check (std::abs (t.seconds - 2 * want) < 1.5 / fs, "four bars exactly"); } proc.stopPlaying(); bars[3]->pick (1); secs = waitReady(); check (proc.session().page[1] == 1 && cards[0]->card() == 6, "sounds 7 to 12 in " + juce::String (secs, 1) + " s"); shoot ("bnw_texture_2.png");

    // ---- the page played from the clip, in both modes
    bars[3]->pick (2); secs = waitReady(); check (proc.session().page[1] == 2 && cards[0]->card() == 12 && proc.allReady(), "six textures played from the clip in " + juce::String (secs, 1) + " s"); { const auto seeds2 = proc.session().cards[1]; const auto was = proc.cardAudio (13); named ("REGENERATE")->onClick(); waitReady(); const auto is = proc.cardAudio (13); check (proc.session().cards[1][12].seed != seeds2[12].seed && proc.session().cards[1][11].seed == seeds2[11].seed && was != nullptr && is != nullptr && was->audio.l != is->audio.l, "REGENERATE deals new ones on that page only"); } cards[2]->play.onClick(); run (500); check (proc.isSounding (14), "and they play"); shoot ("bnw_scan_texture.png"); proc.stopPlaying(); { const auto t = readWav (cards[5]->drag.makeFile()); check (std::abs (t.seconds - 2 * want) < 1.5 / fs, "and drag out in time"); }
    bars[0]->pick (0); bars[3]->pick (2); waitReady(); cards[4]->play.onClick(); run (900); shoot ("bnw_scan_riser.png"); proc.stopPlaying(); bars[3]->pick (0); bars[0]->pick (1); bars[3]->pick (1); run (60);

    // ---- capture from the track
    WavInfo src = readWav (clips[0]); juce::AudioBuffer<float> live (2, src.audio.getNumSamples() + 24000); live.clear(); for (int c = 0; c < 2; ++c) live.copyFrom (c, 12000, src.audio, c, 0, src.audio.getNumSamples()); const auto had = proc.session().clips.size(); panel->capture.onClick(); check (proc.isCapturing(), "CAPTURE listens"); feed = &live; feedAt = 0; run (600); shoot ("bnw_capture.png"); while (feedAt < live.getNumSamples()) run (50); feed = nullptr; panel->capture.onClick(); run (30);
    check (! proc.isCapturing() && proc.session().clips.size() == had + 1 && proc.session().clips.back().chordName() == proc.session().clips.front().chordName(), "and hears the same chord as the file: " + proc.session().clips.back().chordName()); check (proc.session().clips.back().clip->seconds() < (double) live.getNumSamples() / fs - 0.2, "with the silence before it trimmed"); panel->capture.onClick(); run (100); panel->capture.onClick(); check (proc.session().clips.size() == had + 1 && toast->getText().contains ("silence"), "capturing silence says so");
    while (proc.session().clips.size() < 7) drop->filesDropped ({ clips[0].getFullPathName() }, 160, 356); drop->filesDropped ({ clips[0].getFullPathName() }, 160, 356); check (proc.session().clips.size() == 7 && toast->getText().contains ("six moves"), "a seventh move is turned away"); run (60); shoot ("bnw_seven.png"); { const auto second = proc.session().clips[1].clip; const auto x = panel->crossOf (0).getCentre(); panel->mouseMove (mouse (*panel, x, x)); shoot ("bnw_cross.png"); press (*panel, x); check (proc.session().clips.size() == 6 && proc.session().clips[0].clip == second, "the cross takes the first chord out"); panel->mouseExit (mouse (*panel, x, x)); } { const auto r = panel->getPosition(); const auto old = proc.session().clips[0].clip; drop->filesDropped ({ clips.back().getFullPathName() }, r.x + 20, r.y + 90); check (proc.session().clips.size() == 6 && proc.session().clips[0].clip != old, "dropping on a chord replaces it"); }

    // ---- save and reopen
    while (proc.session().clips.size() > 3) proc.removeClip ((int) proc.session().clips.size() - 1); bars[0]->pick (0); set (ParamIDs::reverb, 0.4f); run (200); waitReady(); juce::MemoryBlock state; proc.getStateInformation (state); std::printf ("        session size %.2f MB\n", (double) state.getSize() / 1048576.0);
    { TextureLabProcessor again; again.setPlayHead (&head); again.setPlayConfigDetails (2, 2, fs, block); again.prepareToPlay (fs, block); again.setStateInformation (state.getData(), (int) state.getSize()); const auto& a = proc.session(); const auto& b = again.session(); bool same = a.clips.size() == b.clips.size() && a.page == b.page; for (size_t i = 0; same && i < a.clips.size(); ++i) same = a.clips[i].on == b.clips[i].on && std::abs (a.clips[i].len - b.clips[i].len) < 1e-6 && a.clips[i].clip->audio.size() == b.clips[i].clip->audio.size(); for (size_t m = 0; same && m < 2; ++m) for (size_t i = 0; i < a.cards[m].size(); ++i) same = same && a.cards[m][i].seed == b.cards[m][i].seed && a.cards[m][i].locked == b.cards[m][i].locked && a.cards[m][i].stacked == b.cards[m][i].stacked && std::abs (a.cards[m][i].gainDb - b.cards[m][i].gainDb) < 0.01f; check (same, "chords, notes, lengths, takes, locks and stack all come back");
      check (std::abs (again.apvts.getRawParameterValue (ParamIDs::reverb)->load() - 0.4f) < 0.01f, "and the knobs"); juce::AudioBuffer<float> q (2, block); for (int i = 0; i < 4000 && ! again.allReady(); ++i) { q.clear(); again.processBlock (q, midi); juce::MessageManager::getInstance()->runDispatchLoopUntil (20); } const auto x = proc.cardAudio (0), y = again.cardAudio (0); float worst = 1; if (x != nullptr && y != nullptr && x->audio.size() == y->audio.size()) { worst = 0; for (size_t i = 0; i < x->audio.size(); ++i) worst = juce::jmax (worst, std::abs (x->audio.l[i] - y->audio.l[i])); } check (worst < 0.001f, "and the same sound: largest difference " + juce::String (juce::Decibels::gainToDecibels (worst, -200.0f), 0) + " dB");
      again.setStateInformation ("junk", 4); check (again.session().clips.size() == b.clips.size(), "a damaged session is ignored"); }
    { const auto f = scratch.getChildFile ("Test.texturelab"); check (ed.savePresetTo (f), "saves a preset"); set (ParamIDs::reverb, 0.9f); const auto n = proc.session().clips.size(); check (proc.presets.load (f) && std::abs (get (ParamIDs::reverb) - 0.4f) < 0.01f && proc.session().clips.size() == n, "loading it restores the knobs and leaves your chords alone"); }

    set (ParamIDs::reverb, 0.0f);
    // ---- host changes, bypass, dozing host
    head.bpm = 88.0; run (900); check (std::abs (proc.bpm() - 88.0) < 0.001, "a tempo change is followed"); waitReady(); check (std::abs (readWav (cards[1]->drag.makeFile()).seconds - 2 * 4 * 60.0 / 88.0) < 1.5 / fs, "and the length with it"); head.num = 6; head.den = 8; run (100); check (std::abs (proc.beatsPerBar() - 3.0) < 1e-9, "6/8 counts as three quarter notes a bar"); head.num = head.den = 4; run (60); waitReady();
    set (ParamIDs::bypass, 1.0f); run (60); proc.togglePlay (0); loudestOut = 0; run (200); check (loudestOut < 1e-5f, "BYPASS silences the audition"); set (ParamIDs::bypass, 0.0f); proc.stopPlaying(); run (100); { juce::AudioBuffer<float> t (2, block); for (int i = 0; i < block; ++i) { t.setSample (0, i, std::sin (0.1f * (float) i)); t.setSample (1, i, std::cos (0.1f * (float) i)); } auto u = t; proc.processBlock (t, midi); float d = 0; for (int c = 0; c < 2; ++c) for (int i = 0; i < block; ++i) d = juce::jmax (d, std::abs (t.getSample (c, i) - u.getSample (c, i))); check (juce::exactlyEqual (d, 0.0f), "the track passes through untouched"); }
    proc.togglePlay (0); for (int i = 0; i < 60; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (25); check (proc.hostIsAsleep() && toast->getText().contains ("Press play"), "says so when the DAW isn't running the track"); shoot ("bnw_asleep.png"); proc.stopPlaying();
    proc.prepareToPlay (96000.0, block); run (100); waitReady(); check (std::abs (readWav (cards[1]->drag.makeFile()).fs - 96000.0) < 0.1, "a 96 kHz session gets 96 kHz files");

    // ---- down to nothing
    proc.togglePlay (0); run (200); while (proc.session().clips.size() > 1) press (*panel, { 240, 151 }); check (proc.session().clips.size() == 1, "REMOVE works while playing"); press (*panel, { 240, 151 }); run (300); check (proc.session().clips.empty() && proc.playPosition() < 0 && proc.cardAudio (0) == nullptr && ! cards[0]->play.isEnabled(), "and takes out the last chord, leaving it empty"); loudestOut = 0; run (100); check (loudestOut < 1e-6f, "and silent"); shoot ("bnw_cleared.png"); drop->filesDropped ({ clips[0].getFullPathName() }, 100, 350); waitReady(); check (proc.session().clips.size() == 1 && proc.allReady(), "ready for the next one");
    made.reset(); { std::unique_ptr<juce::AudioProcessorEditor> e2 (proc.createEditor()); check (e2 != nullptr, "the window closes and opens again"); } TextureLabProcessor::setAudioFolder (folderBefore); scratch.deleteRecursively();
    std::printf (failures == 0 ? "all good\n" : "%d FAILED\n", failures); return failures == 0 ? 0 : 1;
}
