// Brave New Worlds - processor: the session, what gets rendered and when, auditioning, capture and saving
#include "PluginProcessor.h"
#include "ParamText.h"
#include "PluginEditor.h"

using namespace bnw;

namespace
{
constexpr double kBars[2][5] = { { 0.5, 1, 2, 4, 8 }, { 2, 4, 8, 16, 32 } };
constexpr const char* kDelayNames[] = { "1/16", "1/8T", "1/8", "1/4T", "1/8D", "1/4", "1/4D", "1/2" };
constexpr double kDelayBeats[] = { 0.25, 1.0 / 3.0, 0.5, 2.0 / 3.0, 0.75, 1.0, 1.5, 2.0 };

struct Hash
{
    juce::uint64 h = 1469598103934665603ull;
    void add (juce::uint64 v) { for (int i = 0; i < 8; ++i) { h ^= (v >> (8 * i)) & 0xff; h *= 1099511628211ull; } }
    void add (double v) { add ((juce::uint64) (juce::int64) std::llround (v * 100000.0)); }
};

/** Settings shared by every instance. Opened when needed rather than kept, so nothing outlives the host. */
juce::PropertiesFile::Options globals()
{
    juce::PropertiesFile::Options o; o.applicationName = "Brave New Worlds"; o.filenameSuffix = ".settings"; o.folderName = "Sound Aquarium"; o.osxLibrarySubFolder = "Application Support"; return o;
}

float knobGain (float db) { return juce::Decibels::decibelsToGain (db); }
} // namespace

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout BraveNewWorldsProcessor::layout()
{
    using Float = juce::AudioParameterFloat; using Choice = juce::AudioParameterChoice; using Bool = juce::AudioParameterBool;
    const auto percent = [] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; };
    const auto fromPercent = [] (const juce::String& t) { return parseTypedValue (t, false).value_or (0.0f) / 100.0f; };
    const auto eleven = [] (float v, int) { return juce::String (v * 11.0f, 1); };
    const auto fromEleven = [] (const juce::String& t) { return parseTypedValue (t, false).value_or (0.0f) / 11.0f; };
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<Float> (juce::ParameterID { ParamIDs::output, 1 }, "Output", juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, juce::AudioParameterFloatAttributes()
               .withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return (v > 0.04f ? "+" : "") + juce::String (v, 1) + " dB"; }).withValueFromStringFunction ([] (const juce::String& t) { return parseTypedValue (t, false).value_or (0.0f); })));
    const auto effect = [&] (const char* id, const char* name) { l.add (std::make_unique<Float> (juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (0.0f, 1.0f, 0.005f), 0.0f, juce::AudioParameterFloatAttributes().withStringFromValueFunction ([percent] (float v, int n) { return v < 0.0025f ? juce::String ("Off") : percent (v, n); }).withValueFromStringFunction (fromPercent))); };
    effect (ParamIDs::drive, "Drive");
    l.add (std::make_unique<Float> (juce::ParameterID { ParamIDs::filter, 1 }, "Filter", juce::NormalisableRange<float> (-1.0f, 1.0f, 0.005f), 0.0f, juce::AudioParameterFloatAttributes()
               .withStringFromValueFunction ([] (float v, int) { if (std::abs (v) < 0.0025f) return juce::String ("Off"); const double hz = filterHz (v); return (v < 0 ? "LP " : "HP ") + (hz >= 1000.0 ? juce::String (hz / 1000.0, 1) + "k" : juce::String (juce::roundToInt (hz))); })
               .withValueFromStringFunction ([] (const juce::String& t) { const auto hz = parseTypedValue (t, true, 0.0f).value_or (0.0f); return hz < 10.0f ? 0.0f : filterKnob (hz, t.trimStart().startsWithIgnoreCase ("h")); })));
    effect (ParamIDs::phaser, "Phaser"); effect (ParamIDs::chorus, "Chorus"); effect (ParamIDs::reverb, "Reverb"); effect (ParamIDs::delay, "Delay");
    l.add (std::make_unique<Choice> (juce::ParameterID { ParamIDs::delayTime, 1 }, "Delay Time", juce::StringArray (kDelayNames, (int) std::size (kDelayNames)), 4, juce::AudioParameterChoiceAttributes().withValueFromStringFunction ([] (const juce::String& t)
    {
        const auto want = t.removeCharacters (" ").toUpperCase().replace (".", "D"); for (int i = 0; i < (int) std::size (kDelayNames); ++i) if (want == kDelayNames[i]) return i; return 4;
    })));
    l.add (std::make_unique<Bool> (juce::ParameterID { ParamIDs::autoGain, 1 }, "Auto Gain", true));
    l.add (std::make_unique<Bool> (juce::ParameterID { ParamIDs::bypass, 1 }, "Bypass", false));
    const auto shaping = [&] (const char* id, const char* name)
    {
        l.add (std::make_unique<Float> (juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (0.0f, 1.0f, 0.005f), 0.6f,
            juce::AudioParameterFloatAttributes().withAutomatable (false).withStringFromValueFunction (eleven).withValueFromStringFunction (fromEleven)));
    };
    shaping (ParamIDs::intensity, "Intensity");
    shaping (ParamIDs::density, "Density");
    const auto quiet = juce::AudioParameterChoiceAttributes().withAutomatable (false);
    l.add (std::make_unique<Choice> (juce::ParameterID { ParamIDs::mode, 1 }, "Mode", juce::StringArray { "Riser", "Texture" }, 0, quiet));
    l.add (std::make_unique<Choice> (juce::ParameterID { ParamIDs::bars[0], 1 }, "Riser Bars", juce::StringArray { "1/2", "1", "2", "4", "8" }, 2, quiet));
    l.add (std::make_unique<Choice> (juce::ParameterID { ParamIDs::bars[1], 1 }, "Texture Bars", juce::StringArray { "2", "4", "8", "16", "32" }, 2, quiet));
    l.add (std::make_unique<Choice> (juce::ParameterID { ParamIDs::end[0], 1 }, "Riser End", juce::StringArray { "Cut", "Ring Out" }, 0, quiet));
    l.add (std::make_unique<Choice> (juce::ParameterID { ParamIDs::end[1], 1 }, "Texture End", juce::StringArray { "Loop", "Fade Out" }, 0, quiet));
    return l;
}

BraveNewWorldsProcessor::BraveNewWorldsProcessor()
    : juce::AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true).withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "BNW", layout())
{
    farm = std::make_unique<RenderFarm> ([this] (int slot, std::shared_ptr<const Rendered> r)
    {
        const juce::ScopedLock hold (resultLock);
        results[(size_t) slot] = std::move (r);
        resultsArrived.store (true);
    });
    startTimerHz (30);
}

BraveNewWorldsProcessor::~BraveNewWorldsProcessor()
{
    stopTimer();
    farm.reset();
}

//============================================================================== host
bool BraveNewWorldsProcessor::isBusesLayoutSupported (const BusesLayout& b) const
{
    const auto in = b.getMainInputChannelSet(), out = b.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
}

void BraveNewWorldsProcessor::prepareToPlay (double sampleRate, int)
{
    capturing.store (false); tapeUsed.store (0);
    tape.setSize (2, (int) std::ceil ((kMaxClipSeconds + 0.5) * sampleRate)); tape.clear();
    rate.store (sampleRate); player.prepare (sampleRate);
    fx.prepare (sampleRate); wetL.assign (kSlice, 0.0f); wetR.assign (kSlice, 0.0f); heard = 0.0f; rise = (float) (1.0 / (0.004 * sampleRate)); fall = (float) (1.0 / (0.15 * sampleRate));
    level.reset (sampleRate, 0.02); level.setCurrentAndTargetValue (knobGain (raw (ParamIDs::output)));
    active.reset (sampleRate, 0.02); active.setCurrentAndTargetValue (raw (ParamIDs::bypass) > 0.5f ? 0.0f : 1.0f);
}

void BraveNewWorldsProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    const juce::ScopedNoDenormals fast;
    const int n = buffer.getNumSamples(), ins = getTotalNumInputChannels(), outs = getTotalNumOutputChannels();
    lastBlockAt.store (juce::Time::getMillisecondCounter());
    if (auto* head = getPlayHead())
        if (const auto at = head->getPosition())
        {
            if (const auto b = at->getBpm(); b && *b > 10.0 && *b < 1000.0) hostBpm.store (*b);
            if (const auto sig = at->getTimeSignature(); sig && sig->numerator > 0 && sig->denominator > 0) hostBeats.store (juce::jlimit (1.0, 16.0, 4.0 * sig->numerator / sig->denominator));
        }
    // the track passes through untouched; a mono track feeding stereo goes to both sides
    for (int c = ins; c < outs; ++c)
    {
        if (ins == 1) buffer.copyFrom (c, 0, buffer, 0, 0, n); else buffer.clear (c, 0, n);
    }
    if (capturing.load())
    {
        const int used = tapeUsed.load(), room = juce::jmin (n, tape.getNumSamples() - used);
        if (room > 0 && ins > 0)
        {
            for (int c = 0; c < 2; ++c) tape.copyFrom (c, used, buffer, juce::jmin (c, ins - 1), 0, room);
            captureMeter.store (juce::jmax (buffer.getMagnitude (0, n), 0.8f * captureMeter.load())); tapeUsed.store (used + room);
        }
    }
    // the audition is added on top, faded by BYPASS; it never prints into an offline bounce
    if (isNonRealtime()) return;
    active.setTargetValue (raw (ParamIDs::bypass) > 0.5f ? 0.0f : 1.0f); level.setTargetValue (knobGain (raw (ParamIDs::output)));
    const auto knobs = fxSettings (hostBpm.load());
    for (int at = 0; at < n; at += kSlice)
    {
        const int len = juce::jmin (kSlice, n - at); const bool sounding = player.render (wetL.data(), wetR.data(), len);
        if (! sounding && heard <= 0.0f) { active.skip (len); level.skip (len); continue; }
        if (! sounding) { std::fill_n (wetL.begin(), len, 0.0f); std::fill_n (wetR.begin(), len, 0.0f); }
        fx.process (wetL.data(), wetR.data(), len, knobs);
        auto* l = buffer.getWritePointer (0, at); auto* r = outs > 1 ? buffer.getWritePointer (1, at) : nullptr;
        for (int i = 0; i < len; ++i)
        {
            heard = juce::jlimit (0.0f, 1.0f, heard + (sounding ? rise : -fall)); const float g = active.getNextValue() * level.getNextValue() * heard;
            if (r != nullptr) { l[i] += g * wetL[(size_t) i]; r[i] += g * wetR[(size_t) i]; } else l[i] += 0.5f * g * (wetL[(size_t) i] + wetR[(size_t) i]);
        }
        if (! sounding && heard <= 0.0f) fx.reset();
    }
}

FxSettings BraveNewWorldsProcessor::fxSettings (double tempo) const
{
    FxSettings f; f.drive = raw (ParamIDs::drive); f.filter = raw (ParamIDs::filter); f.phaser = raw (ParamIDs::phaser); f.chorus = raw (ParamIDs::chorus); f.reverb = raw (ParamIDs::reverb); f.delay = raw (ParamIDs::delay);
    f.delaySeconds = kDelayBeats[juce::jlimit (0, (int) std::size (kDelayBeats) - 1, juce::roundToInt (raw (ParamIDs::delayTime)))] * 60.0 / tempo; return f;
}

//============================================================================== the session
int BraveNewWorldsProcessor::mode() const { return raw (ParamIDs::mode) > 0.5f ? 1 : 0; }
double BraveNewWorldsProcessor::bars() const { const int m = mode(); return kBars[m][juce::jlimit (0, 4, juce::roundToInt (raw (ParamIDs::bars[m])))]; }
double BraveNewWorldsProcessor::lengthStep() const { return juce::jmin (1.0, totalBeats() / (2.0 * juce::jmax (1, (int) doc.clips.size()))); }

juce::String BraveNewWorldsProcessor::addClip (const juce::File& file, int replace)
{
    juce::AudioFormatManager formats; formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (file));
    if (r == nullptr || r->lengthInSamples < 64) return "Couldn't read " + file.getFileName();
    // a long file: listen to the first minute for where the sound starts, and take a chord's worth from there
    const int n = (int) juce::jmin (r->lengthInSamples, (juce::int64) (60.0 * r->sampleRate));
    juce::AudioBuffer<float> a (2, n); r->read (&a, 0, n, 0, true, true);
    Buf b ((size_t) n); std::copy_n (a.getReadPointer (0), n, b.l.begin()); std::copy_n (a.getReadPointer (r->numChannels > 1 ? 1 : 0), n, b.r.begin());
    return addClip (std::move (b), r->sampleRate, file.getFileNameWithoutExtension(), replace);
}

juce::String BraveNewWorldsProcessor::addClip (Buf b, double fs, const juce::String& name, int replace)
{
    if (replace < 0 && (int) doc.clips.size() >= Session::kMaxClips) return "All six moves are in use";
    // trim to where the sound starts and stops
    const float top = peak (b); if (top < 0.001f) return "That clip is silent";
    const size_t h = (size_t) juce::jmax (1.0, 0.01 * fs); const auto loudAt = [&] (size_t i) { float m = 0; for (size_t k = i; k < juce::jmin (b.size(), i + h); ++k) m = juce::jmax (m, std::abs (b.l[k]), std::abs (b.r[k])); return m; };
    size_t from = 0, to = b.size(); while (from + h < to && loudAt (from) < 0.02f * top) from += h; while (to > from + h && loudAt (to - h) < 0.003f * top) to -= h;
    from = from > h ? from - h : 0; const auto most = (size_t) (kMaxClipSeconds * fs); const bool cut = to - from > most; to = juce::jmin (to, from + most);
    if ((double) (to - from) < 0.06 * fs) return "That clip is too short to hear a chord in";
    auto made = std::make_shared<ClipAudio>(); made->name = name.trim().isEmpty() ? juce::String ("Clip") : name.trim(); made->fs = fs; made->audio = Buf (to - from);
    std::copy (b.l.begin() + (long) from, b.l.begin() + (long) to, made->audio.l.begin()); std::copy (b.r.begin() + (long) from, b.r.begin() + (long) to, made->audio.r.begin());
    for (size_t i = 0, f = juce::jmin ((size_t) (0.01 * fs), made->audio.size() / 4); i < f; ++i) { const float g = (float) i / (float) f; const auto e = made->audio.size() - 1 - i; made->audio.l[e] *= g; made->audio.r[e] *= g; }
    made->heard = hearChord (made->audio, fs); made->loudest = loudestMoment (made->audio, fs); made->packed = packClip (made->audio, fs);
    ClipItem item; item.clip = made; item.on = made->heard.on;
    {
        const juce::ScopedLock hold (docLock);
        if (juce::isPositiveAndBelow (replace, (int) doc.clips.size())) { item.len = doc.clips[(size_t) replace].len; doc.clips[(size_t) replace] = item; doc.selected = replace; }
        else
        {
            double sum = 0; for (auto& c : doc.clips) sum += c.len; item.len = doc.clips.empty() ? 1.0 : sum / (double) doc.clips.size();
            doc.clips.push_back (item); doc.selected = (int) doc.clips.size() - 1;
        }
    }
    edited(); return cut ? "Used the first " + juce::String (juce::roundToInt (kMaxClipSeconds)) + " seconds of " + made->name : juce::String();
}

void BraveNewWorldsProcessor::removeClip (int i)
{
    if (! juce::isPositiveAndBelow (i, (int) doc.clips.size())) return;
    if (doc.clips.size() == 1) { stopPlaying(); const juce::ScopedLock hold (resultLock); results = {}; }
    { const juce::ScopedLock hold (docLock); doc.clips.erase (doc.clips.begin() + i); doc.selected = juce::jlimit (0, juce::jmax (0, (int) doc.clips.size() - 1), i - 1); }
    edited();
}
void BraveNewWorldsProcessor::selectClip (int i) { if (juce::isPositiveAndBelow (i, (int) doc.clips.size()) && i != doc.selected) { doc.selected = i; changed(); } }
void BraveNewWorldsProcessor::toggleNote (int i, int pc)
{
    if (! juce::isPositiveAndBelow (i, (int) doc.clips.size()) || ! juce::isPositiveAndBelow (pc, 12)) return;
    { const juce::ScopedLock hold (docLock); auto& on = doc.clips[(size_t) i].on; on[(size_t) pc] = ! on[(size_t) pc]; if (std::none_of (on.begin(), on.end(), [] (bool b) { return b; })) on[(size_t) pc] = true; }
    edited();
}
void BraveNewWorldsProcessor::moveDivider (int i, double beat)
{
    const int held = (int) doc.clips.size(); if (i < 0 || i + 1 >= held) return; const double total = totalBeats(), step = lengthStep(); double sum = 0; for (int k = 0; k < held; ++k) sum += doc.clips[(size_t) k].len;
    std::vector<double> len; for (int k = 0; k < held; ++k) len.push_back (doc.clips[(size_t) k].len / sum * total);
    double a = 0; for (int k = 0; k < i; ++k) a += len[(size_t) k]; const double z = a + len[(size_t) i] + len[(size_t) i + 1]; if (z - a < 2 * step - 1e-6) return;
    const double x = juce::jlimit (a + step, z - step, std::round (beat / step) * step); if (std::abs (x - a - len[(size_t) i]) < 1e-6) return;
    len[(size_t) i] = x - a; len[(size_t) i + 1] = z - x;
    { const juce::ScopedLock hold (docLock); for (int k = 0; k < held; ++k) doc.clips[(size_t) k].len = len[(size_t) k]; }
    edited();
}

void BraveNewWorldsProcessor::regenerate()
{
    const int m = mode(), p = doc.page[(size_t) m];
    { const juce::ScopedLock hold (docLock); for (int i = p * 6; i < p * 6 + 6; ++i) if (auto& c = doc.cards[(size_t) m][(size_t) i]; ! c.locked) ++c.seed; }
    if (! doc.clips.empty()) refreshRenders (contentKey (m));
    edited();
}
void BraveNewWorldsProcessor::setPage (int p) { const auto m = (size_t) mode(); if (doc.page[m] != p) { { const juce::ScopedLock hold (docLock); doc.page[m] = juce::jlimit (0, kRecipes / 6 - 1, p); } if (! doc.clips.empty()) refreshRenders (contentKey ((int) m)); edited(); } }
void BraveNewWorldsProcessor::toggleLock (int i) { { const juce::ScopedLock hold (docLock); auto& c = doc.cards[(size_t) mode()][(size_t) i]; c.locked = ! c.locked; } edited(); }
void BraveNewWorldsProcessor::toggleStack (int i)
{
    { const juce::ScopedLock hold (docLock); auto& c = doc.cards[(size_t) mode()][(size_t) i]; c.stacked = ! c.stacked; }
    if (playingCard >= 0 && playingMode == mode()) startPlaying (playingCard, true);
    edited();
}
void BraveNewWorldsProcessor::setCardGain (int i, float db)
{
    { const juce::ScopedLock hold (docLock); doc.cards[(size_t) mode()][(size_t) i].gainDb = juce::jlimit (-24.0f, 6.0f, db); }
    if (isSounding (i)) startPlaying (playingCard, true);
    edited();
}
int BraveNewWorldsProcessor::stackSize() const { const auto& c = doc.cards[(size_t) mode()]; return (int) std::count_if (c.begin(), c.end(), [] (const Card& k) { return k.stacked; }); }

//============================================================================== rendering
juce::uint64 BraveNewWorldsProcessor::contentKey (int m) const
{
    if (doc.clips.empty()) return 0;
    Hash h; h.add ((juce::uint64) m); h.add ((double) raw (m == 0 ? ParamIDs::intensity : ParamIDs::density));
    for (auto* id : { ParamIDs::bars[m], ParamIDs::end[m] }) h.add ((double) raw (id));
    h.add (steadyBpm); h.add (hostBeats.load()); h.add (rate.load());
    double sum = 0; for (auto& c : doc.clips) sum += c.len;
    for (auto& c : doc.clips) { h.add (c.clip->id); juce::uint64 mask = 0; for (size_t p = 0; p < 12; ++p) if (c.on[p]) mask |= 1ull << p; h.add (mask); h.add (c.len / sum); }
    return h.h;
}
juce::uint64 BraveNewWorldsProcessor::cardKey (int m, int r, juce::uint64 content) const { Hash h; h.add (content); h.add ((juce::uint64) r); h.add ((juce::uint64) doc.cards[(size_t) m][(size_t) r].seed); return h.h; }

Settings BraveNewWorldsProcessor::settingsFor (int m, int r) const
{
    Settings s; s.mode = m == 0 ? Mode::riser : Mode::texture; s.recipe = r; s.seed = doc.cards[(size_t) m][(size_t) r].seed; s.fs = rate.load() > 0 ? rate.load() : 48000.0; s.bpm = steadyBpm; s.beatsPerBar = hostBeats.load();
    s.bars = kBars[m][juce::jlimit (0, 4, juce::roundToInt (raw (ParamIDs::bars[m])))]; s.amount = raw (m == 0 ? ParamIDs::intensity : ParamIDs::density);
    s.openEnd = raw (ParamIDs::end[m]) > 0.5f; return s;
}

std::shared_ptr<const std::vector<Chord>> BraveNewWorldsProcessor::chordsForRender (int)
{
    const double fs = rate.load() > 0 ? rate.load() : 48000.0; auto out = std::make_shared<std::vector<Chord>>(); std::map<juce::uint64, std::pair<double, std::shared_ptr<const Buf>>> keep;
    for (auto& c : doc.clips)
    {
        auto it = resampled.find (c.clip->id); std::shared_ptr<const Buf> b = it != resampled.end() && juce::exactlyEqual (it->second.first, fs) ? it->second.second : std::make_shared<const Buf> (resample (c.clip->audio, c.clip->fs, fs)); keep[c.clip->id] = { fs, b };
        Chord ch; ch.clip = *b; ch.info = c.clip->heard; ch.info.on = c.on; for (size_t p = 0; p < 12; ++p) if (c.on[p]) ch.info.strength[p] = juce::jmax (0.35f, ch.info.strength[p]); if (! ch.info.on[(size_t) ch.info.bass]) for (int p = 0; p < 12; ++p) if (ch.info.on[(size_t) p]) { ch.info.bass = p; break; }
        ch.beats = c.len; out->push_back (std::move (ch));
    }
    resampled = std::move (keep); return out;
}

void BraveNewWorldsProcessor::refreshRenders (juce::uint64 content)
{
    lastContent = pendingContent = content; const int m = mode(); if (doc.clips.empty()) { farm->want ({}); return; }
    std::vector<int> order; if (playingCard >= 0 && playingMode == m) for (int p : partners (playingCard)) order.push_back (p);
    const int page = doc.page[(size_t) m]; for (int i = 0; i < 6; ++i) order.push_back (page * 6 + i); for (int i = 0; i < kRecipes; ++i) if (doc.cards[(size_t) m][(size_t) i].stacked) order.push_back (i);
    // the other page is made ready too, unless the cards are so long that it would cost a lot of memory for nothing
    if (totalBeats() * 60.0 / steadyBpm < 40.0) for (int i = 0; i < kRecipes; ++i) order.push_back (i);
    else for (int i = 0; i < kRecipes; ++i) if (std::find (order.begin(), order.end(), i) == order.end()) { const juce::ScopedLock hold (resultLock); if (auto& have = results[(size_t) (m * kRecipes + i)]; have != nullptr && have->key != cardKey (m, i, content)) have.reset(); }
    std::vector<RenderFarm::Job> jobs; std::shared_ptr<const std::vector<Chord>> chords; std::array<bool, kRecipes> had {};
    for (int r : order)
    {
        if (had[(size_t) r]) continue; had[(size_t) r] = true; const auto key = cardKey (m, r, content); { const juce::ScopedLock hold (resultLock); if (auto& have = results[(size_t) (m * kRecipes + r)]; have != nullptr && have->key == key) continue; }
        if (chords == nullptr) chords = chordsForRender (m); RenderFarm::Job j; j.slot = m * kRecipes + r; j.key = key; j.settings = settingsFor (m, r); j.chords = chords; jobs.push_back (std::move (j));
    }
    farm->want (std::move (jobs));
}

BraveNewWorldsProcessor::CardState BraveNewWorldsProcessor::cardState (int r) const
{
    if (doc.clips.empty()) return CardState::empty; const int m = mode();
    { const juce::ScopedLock hold (resultLock); if (auto& have = results[(size_t) (m * kRecipes + r)]; have != nullptr && have->key == cardKey (m, r, contentKey (m))) return CardState::ready; }
    return farm->isBusyWith (m * kRecipes + r) ? CardState::rendering : CardState::waiting;
}
std::shared_ptr<const Rendered> BraveNewWorldsProcessor::cardAudio (int r) const { if (doc.clips.empty()) return nullptr; const juce::ScopedLock hold (resultLock); return results[(size_t) (mode() * kRecipes + r)]; }
bool BraveNewWorldsProcessor::allReady() const { const int p = doc.page[(size_t) mode()]; for (int i = p * 6; i < p * 6 + 6; ++i) if (cardState (i) != CardState::ready) return false; return true; }

//============================================================================== playing
std::vector<int> BraveNewWorldsProcessor::partners (int card) const
{
    const auto& c = doc.cards[(size_t) mode()]; if (! c[(size_t) card].stacked) return { card };
    std::vector<int> v; for (int i = 0; i < kRecipes; ++i) if (c[(size_t) i].stacked) v.push_back (i); return v;
}

std::shared_ptr<const Buf> BraveNewWorldsProcessor::mixOf (const std::vector<int>& cards, double& fs) const
{
    const auto m = (size_t) mode(); auto out = std::make_shared<Buf>(); fs = 0;
    // AG: a riser peaks as loud as your clip does; a texture sits 3 dB under it
    float ag = 0; if (raw (ParamIDs::autoGain) > 0.5f && ! doc.clips.empty()) { double sum = 0; for (auto& c : doc.clips) sum += c.clip->loudest; ag = (float) juce::jlimit (-24.0, 15.0, juce::jmax (-45.0, sum / (double) doc.clips.size()) - (m == 0 ? -15.0 : -17.0)); }
    for (int i : cards)
    {
        std::shared_ptr<const Rendered> r; { const juce::ScopedLock hold (resultLock); r = results[m * (size_t) kRecipes + (size_t) i]; } if (r == nullptr || (fs > 0 && ! juce::exactlyEqual (r->fs, fs))) continue; fs = r->fs;
        if (r->audio.size() > out->size()) { out->l.resize (r->audio.size(), 0.0f); out->r.resize (r->audio.size(), 0.0f); } const auto& c = doc.cards[m][(size_t) i]; out->add (r->audio, knobGain (ag + (c.stacked ? c.gainDb : 0.0f)));
    }
    const float top = peak (*out); if (top > 0.891f) out->gain (0.891f / top); return out;
}

void BraveNewWorldsProcessor::startPlaying (int card, bool keep)
{
    double fs = 0; auto sound = mixOf (partners (card), fs); if (sound->size() == 0 || std::abs (fs - rate.load()) > 0.5) return;
    auto set = std::make_unique<PlaySet>(); const auto body = (size_t) std::llround (totalBeats() * 60.0 / steadyBpm * fs); set->sound = std::move (sound); set->keepPosition = keep;
    playingCard = card; playingMode = mode(); playingLength = juce::jmin (body, set->sound->size()); if (! keep) askedToPlayAt = juce::Time::getMillisecondCounterHiRes(); lastAg = raw (ParamIDs::autoGain); player.play (std::move (set)); changed();
}
void BraveNewWorldsProcessor::togglePlay (int card) { if (isSounding (card)) stopPlaying(); else if (cardAudio (card) != nullptr) startPlaying (card, false); }
void BraveNewWorldsProcessor::stopPlaying() { player.stop(); playingCard = -1; changed(); }
bool BraveNewWorldsProcessor::isSounding (int card) const
{
    if (playingCard < 0 || playingMode != mode()) return false; if (card == playingCard) return true;
    const auto& c = doc.cards[(size_t) playingMode]; return c[(size_t) playingCard].stacked && c[(size_t) card].stacked;
}
double BraveNewWorldsProcessor::playPosition() const { return playingCard < 0 || playingLength == 0 ? -1.0 : (double) player.position() / (double) playingLength; }
bool BraveNewWorldsProcessor::hostIsAsleep() const { return playingCard >= 0 && juce::Time::getMillisecondCounterHiRes() - askedToPlayAt > 600.0 && juce::Time::getMillisecondCounter() - lastBlockAt.load() > 600u; }

//============================================================================== files
juce::File BraveNewWorldsProcessor::audioFolder()
{
    const auto chosen = juce::PropertiesFile (globals()).getValue ("audioFolder"); if (juce::File::isAbsolutePath (chosen)) if (const juce::File f (chosen); f.isDirectory()) return f;
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Sound Aquarium").getChildFile ("Brave New Worlds");
}
void BraveNewWorldsProcessor::setAudioFolder (const juce::File& f) { juce::PropertiesFile p (globals()); p.setValue ("audioFolder", f.getFullPathName()); p.saveIfNeeded(); }

juce::File BraveNewWorldsProcessor::exportCard (int card, juce::String& problem)
{
    const auto who = partners (card); for (int i : who) if (cardState (i) != CardState::ready) { problem = "Still rendering, try again in a moment"; return {}; }
    double fs = 0; const auto dry = mixOf (who, fs); if (dry->size() == 0) { problem = "Nothing to save yet"; return {}; }
    const auto folder = audioFolder(); if (const auto made = folder.createDirectory(); made.failed()) { problem = "Couldn't create " + folder.getFullPathName(); return {}; }
    // the effects as they stand, with OUTPUT; turned down if they'd clip the file
    const bool open = raw (ParamIDs::end[mode()]) > 0.5f; Buf mix = applyFx (*dry, fs, fxSettings (steadyBpm), mode() == 1 && ! open, open);
    float g = knobGain (raw (ParamIDs::output)); if (const float top = peak (mix) * g; top > 0.966f) g *= 0.966f / top;
    juce::StringArray names; for (int i : who) names.add (recipeName (mode() == 0 ? Mode::riser : Mode::texture, i)); if (names.size() > 3) { const int more = names.size() - 3; names.removeRange (3, more); names.add ("and " + juce::String (more) + " more"); }
    juce::StringArray path; for (auto& c : doc.clips) path.add (c.chordName().replace ("#", "sharp").replace ("/", " over ").replace ("?", "")); if (path.size() > 4) { path.removeRange (3, path.size() - 4); path.insert (3, "to"); }
    const double b = bars(); const auto length = b < 1 ? juce::String ("half bar") : juce::String (juce::roundToInt (b)) + (b > 1.5 ? " bars" : " bar");
    const auto file = folder.getNonexistentChildFile (juce::File::createLegalFileName (names.joinIntoString ("+") + (mode() == 0 ? " riser " : " texture ") + path.joinIntoString (" ") + " " + juce::String (juce::roundToInt (steadyBpm)) + "bpm " + length), ".wav", false);
    std::unique_ptr<juce::OutputStream> os = file.createOutputStream(); if (os == nullptr) { problem = "Couldn't write to " + folder.getFullPathName(); return {}; }
    juce::WavAudioFormat wav; auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (fs).withNumChannels (2).withBitsPerSample (24)); if (w == nullptr) { problem = "Couldn't write the WAV"; return {}; }
    juce::AudioBuffer<float> out (2, (int) mix.size()); const float lsb = 1.0f / 8388608.0f; Rng rng (mix.size()); // TPDF dither to 24 bits
    for (int i = 0; i < out.getNumSamples(); ++i) { out.setSample (0, i, juce::jlimit (-1.0f, 1.0f, mix.l[(size_t) i] * g + (rng.u() - rng.u()) * lsb)); out.setSample (1, i, juce::jlimit (-1.0f, 1.0f, mix.r[(size_t) i] * g + (rng.u() - rng.u()) * lsb)); }
    if (! w->writeFromAudioSampleBuffer (out, 0, out.getNumSamples())) { problem = "Couldn't write the WAV"; return {}; }
    w.reset(); return file;
}

//============================================================================== capture
void BraveNewWorldsProcessor::startCapture() { if (rate.load() <= 0) return; tapeUsed.store (0); captureMeter.store (0.0f); capturing.store (true); changed(); }
juce::String BraveNewWorldsProcessor::finishCapture()
{
    capturing.store (false); changed(); const int n = tapeUsed.load(); if (n < 64) return "No audio reached the plugin. Is the track playing?";
    Buf b ((size_t) n); std::copy_n (tape.getReadPointer (0), n, b.l.begin()); std::copy_n (tape.getReadPointer (1), n, b.r.begin()); if (peak (b) < 0.001f) return "Only silence came through. Is the track playing?";
    return addClip (std::move (b), rate.load(), "Captured " + juce::String ((int) doc.clips.size() + 1), -1);
}

//============================================================================== housekeeping
void BraveNewWorldsProcessor::timerCallback()
{
    player.tidy();
    // follow the host's tempo once it holds still, so a tempo ramp doesn't re-render everything all the way along
    const double b = hostBpm.load(); if (std::abs (b - seenBpm) > 0.005) { seenBpm = b; bpmTicks = 0; } else if (bpmTicks < 12 && ++bpmTicks == 12 && std::abs (steadyBpm - b) > 0.005) { steadyBpm = std::round (b * 1000.0) / 1000.0; changed(); }
    const auto content = contentKey (mode());
    if (content != pendingContent) { pendingContent = content; settleTicks = 0; changed(); }
    else if (content != lastContent && ++settleTicks >= 5) { refreshRenders (content); changed(); }
    if (resultsArrived.exchange (false))
    {
        changed();
        if (playingCard >= 0 && playingMode == mode())
        {
            Hash h; for (int p : partners (playingCard)) { const juce::ScopedLock hold (resultLock); if (auto& r = results[(size_t) (playingMode * kRecipes + p)]; r != nullptr) h.add (r->key); }
            if (h.h != playingMix) { const bool first = playingMix == 0; playingMix = h.h; if (! first) startPlaying (playingCard, true); }
        }
    }
    if (playingCard < 0) playingMix = 0;
    else if (playingMix == 0) { Hash h; for (int p : partners (playingCard)) { const juce::ScopedLock hold (resultLock); if (auto& r = results[(size_t) (playingMode * kRecipes + p)]; r != nullptr) h.add (r->key); } playingMix = h.h; }
    if (playingCard >= 0 && playingMode != mode()) stopPlaying();
    if (playingCard >= 0 && std::abs (lastAg - raw (ParamIDs::autoGain)) > 0.5f) startPlaying (playingCard, true);
    if (playingCard >= 0 && ! player.isPlaying() && juce::Time::getMillisecondCounterHiRes() - askedToPlayAt > 300.0 && ! hostIsAsleep()) { playingCard = -1; changed(); }
}

juce::ValueTree BraveNewWorldsProcessor::sessionTree() const
{
    juce::ValueTree t ("SESSION"); t.setProperty ("selected", doc.selected, nullptr); t.setProperty ("pageR", doc.page[0], nullptr); t.setProperty ("pageT", doc.page[1], nullptr);
    for (auto& c : doc.clips) { juce::ValueTree k ("CLIP"); k.setProperty ("name", c.clip->name, nullptr); k.setProperty ("len", c.len, nullptr); int mask = 0; for (int p = 0; p < 12; ++p) if (c.on[(size_t) p]) mask |= 1 << p; k.setProperty ("notes", mask, nullptr); k.setProperty ("flac", c.clip->packed, nullptr); t.appendChild (k, nullptr); }
    for (int m = 0; m < 2; ++m) for (int i = 0; i < kRecipes; ++i) { const auto& c = doc.cards[(size_t) m][(size_t) i]; juce::ValueTree k ("CARD"); k.setProperty ("m", m, nullptr); k.setProperty ("i", i, nullptr); k.setProperty ("seed", (int) c.seed, nullptr); k.setProperty ("locked", c.locked, nullptr); k.setProperty ("stacked", c.stacked, nullptr); k.setProperty ("gain", c.gainDb, nullptr); t.appendChild (k, nullptr); }
    return t;
}

void BraveNewWorldsProcessor::restoreSession (const juce::ValueTree& t)
{
    Session s; s.page = { juce::jlimit (0, 1, (int) t.getProperty ("pageR", 0)), juce::jlimit (0, 1, (int) t.getProperty ("pageT", 0)) };
    for (const auto& k : t)
    {
        if (k.hasType ("CLIP") && (int) s.clips.size() < Session::kMaxClips)
        {
            auto a = std::make_shared<ClipAudio>(); a->packed = k["flac"].toString(); if (! unpackClip (a->packed, a->audio, a->fs)) continue; a->name = k["name"].toString(); a->heard = hearChord (a->audio, a->fs); a->loudest = loudestMoment (a->audio, a->fs);
            ClipItem c; c.clip = a; c.len = juce::jmax (0.01, (double) k.getProperty ("len", 1.0)); const int mask = k.getProperty ("notes", 0); for (int p = 0; p < 12; ++p) c.on[(size_t) p] = (mask >> p) & 1; if (mask == 0) c.on = a->heard.on; s.clips.push_back (std::move (c));
        }
        else if (k.hasType ("CARD"))
        {
            const int m = k["m"], i = k["i"]; if (! juce::isPositiveAndBelow (m, 2) || ! juce::isPositiveAndBelow (i, kRecipes)) continue; auto& c = s.cards[(size_t) m][(size_t) i]; c.seed = (juce::uint32) juce::jmax (1, (int) k.getProperty ("seed", 1)); c.locked = k["locked"]; c.stacked = k["stacked"]; c.gainDb = juce::jlimit (-24.0f, 6.0f, (float) (double) k["gain"]);
        }
    }
    s.selected = juce::jlimit (0, juce::jmax (0, (int) s.clips.size() - 1), (int) t.getProperty ("selected", 0));
    { const juce::ScopedLock hold (docLock); doc = std::move (s); }
    changed();
}

void BraveNewWorldsProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto st = apvts.copyState(); st.setProperty ("presetName", presets.currentName, nullptr); st.setProperty ("presetFile", presets.currentFile.getFullPathName(), nullptr); st.setProperty ("uiScale", uiScale.load(), nullptr); st.setProperty ("version", BNW_VERSION_STRING, nullptr);
    { const juce::ScopedLock hold (docLock); st.appendChild (sessionTree(), nullptr); }
    if (auto xml = st.createXml()) copyXmlToBinary (*xml, dest);
}

void BraveNewWorldsProcessor::setStateInformation (const void* data, int size)
{
    const auto xml = getXmlFromBinary (data, size); if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    auto tree = juce::ValueTree::fromXml (*xml); presets.currentName = tree.getProperty ("presetName", "default").toString(); const auto path = tree.getProperty ("presetFile", {}).toString(); presets.currentFile = juce::File::isAbsolutePath (path) ? juce::File (path) : juce::File(); uiScale.store ((float) (double) tree.getProperty ("uiScale", 1.0));
    const auto saved = tree.getChildWithName ("SESSION").createCopy(); tree.removeChild (tree.getChildWithName ("SESSION"), nullptr); for (auto* id : { "presetName", "presetFile", "uiScale", "version" }) tree.removeProperty (id, nullptr);
    apvts.replaceState (tree);
    // the faceplate reads the session on the message thread, so that is where it changes hands
    if (juce::MessageManager::existsAndIsCurrentThread()) restoreSession (saved);
    else juce::MessageManager::callAsync ([me = juce::WeakReference<BraveNewWorldsProcessor> (this), saved] { if (me != nullptr) me->restoreSession (saved); });
}

juce::AudioProcessorEditor* BraveNewWorldsProcessor::createEditor() { return new BraveNewWorldsEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BraveNewWorldsProcessor(); }
