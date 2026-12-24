// Brave New Worlds - risers and textures grown from a chord you drop in.
#pragma once

#include "Player.h"
#include "PresetManager.h"
#include "RenderFarm.h"
#include "engine/Fx.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace ParamIDs
{
    // heard straight away, and open to automation
    inline constexpr const char* output = "output";
    // the effects after the card
    inline constexpr const char* drive = "drive";
    inline constexpr const char* filter = "filter";
    inline constexpr const char* phaser = "phaser";
    inline constexpr const char* chorus = "chorus";
    inline constexpr const char* reverb = "reverb";
    inline constexpr const char* delay = "delay";
    inline constexpr const char* delayTime = "delayTime";
    inline constexpr const char* autoGain = "autoGain";
    inline constexpr const char* bypass = "bypass";
    // these re-render the cards, so the host can't automate them
    inline constexpr const char* mode = "mode";
    inline constexpr const char* intensity = "intensity";
    inline constexpr const char* density = "density";
    inline constexpr const char* bars[2] = { "riserBars", "textureBars" };
    inline constexpr const char* end[2] = { "riserEnd", "textureEnd" };
}

class BraveNewWorldsProcessor final : public juce::AudioProcessor, private juce::Timer
{
public:
    BraveNewWorldsProcessor();
    ~BraveNewWorldsProcessor() override;

    // ---------------------------------------------------------------- host
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter (ParamIDs::bypass); }
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Brave New Worlds"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    PresetManager presets { apvts };
    std::atomic<float> uiScale { 1.0f };

    // ---------------------------------------------------------------- the session (message thread)
    const bnw::Session& session() const { return doc; }
    /** Goes up whenever something the faceplate shows has changed. */
    int revision() const { return uiRevision.load(); }

    int mode() const;                                  // 0 riser, 1 texture
    double bars() const;
    double beatsPerBar() const { return hostBeats.load(); }   // in quarter notes: 6/8 is 3
    double bpm() const { return steadyBpm; }
    double totalBeats() const { return bars() * beatsPerBar(); }
    /** The smallest step a divider moves by, in beats. */
    double lengthStep() const;

    /** Loads a file as a chord: over the chord at `replace`, or as the next move if that is -1. Returns a
        message for the user, empty if all went well. */
    juce::String addClip (const juce::File&, int replace = -1);
    juce::String addClip (bnw::Buf, double fs, const juce::String& name, int replace = -1);
    void removeClip (int index);
    void selectClip (int index);
    void toggleNote (int clipIndex, int pitchClass);
    /** Moves the join after chord `index` to `beat` (from the start), snapped, leaving the outer edges alone. */
    void moveDivider (int index, double beat);

    void regenerate();                                 // new takes for the page showing, except locked cards
    void setPage (int);
    void toggleLock (int card);
    void toggleStack (int card);
    void setCardGain (int card, float db);
    int stackSize() const;

    // ---------------------------------------------------------------- cards
    enum class CardState { empty, waiting, rendering, ready };
    CardState cardState (int card) const;
    std::shared_ptr<const bnw::Rendered> cardAudio (int card) const;
    void togglePlay (int card);
    void stopPlaying();
    bool isSounding (int card) const;
    /** 0..1 through the bars asked for, then on past 1 while a riser rings out; -1 when nothing plays. */
    double playPosition() const;
    /** True if a play was asked for but the host isn't running audio through the plugin. */
    bool hostIsAsleep() const;
    bool allReady() const;                             // every card on this page is up to date

    /** Writes a card, or the whole stack if it is in one, through the effects, as a 24-bit WAV. */
    juce::File exportCard (int card, juce::String& problem);
    static juce::File audioFolder();
    static void setAudioFolder (const juce::File&);

    // ---------------------------------------------------------------- capture
    void startCapture();
    juce::String finishCapture();
    bool isCapturing() const { return capturing.load(); }
    float captureLevel() const { return captureMeter.load(); }
    bool captureIsFull() const { return tapeUsed.load() >= tape.getNumSamples(); }
    static constexpr double kMaxClipSeconds = 8.0;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    void timerCallback() override;
    float raw (const char* id) const { return apvts.getRawParameterValue (id)->load(); }
    void changed() { ++uiRevision; }
    /** The session itself changed: tell the host there's something to save. */
    void edited() { changed(); updateHostDisplay (juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged (true)); }
    juce::uint64 contentKey (int mode) const;
    juce::uint64 cardKey (int mode, int recipe, juce::uint64 content) const;
    bnw::Settings settingsFor (int mode, int recipe) const;
    void refreshRenders (juce::uint64 content);
    std::shared_ptr<const std::vector<bnw::Chord>> chordsForRender (int mode);
    std::vector<int> partners (int card) const;        // the card itself, or its whole stack
    bnw::FxSettings fxSettings (double tempo) const;   // the knobs as they stand; any thread
    /** One mix of a card or stack at the level it goes into the effects. */
    std::shared_ptr<const bnw::Buf> mixOf (const std::vector<int>& cards, double& fs) const;
    void startPlaying (int card, bool keepPosition);
    juce::ValueTree sessionTree() const;
    void restoreSession (const juce::ValueTree&);

    bnw::Session doc;
    mutable juce::CriticalSection docLock;             // hosts may ask for the state from any thread
    std::atomic<int> uiRevision { 0 };

    // rendering
    mutable juce::CriticalSection resultLock;
    std::array<std::shared_ptr<const bnw::Rendered>, 2 * bnw::kRecipes> results;
    std::atomic<bool> resultsArrived { false };
    juce::uint64 lastContent = 0, pendingContent = 0;
    int settleTicks = 0;
    std::unique_ptr<bnw::RenderFarm> farm;
    std::map<juce::uint64, std::pair<double, std::shared_ptr<const bnw::Buf>>> resampled;

    // playing
    bnw::Player player;
    int playingCard = -1, playingMode = 0;
    size_t playingLength = 0;
    double askedToPlayAt = 0.0;
    juce::uint64 playingMix = 0;
    float lastAg = -1.0f;

    // host
    std::atomic<double> rate { 0.0 }, hostBpm { 120.0 };
    std::atomic<double> hostBeats { 4.0 };
    std::atomic<juce::uint32> lastBlockAt { 0 };
    double steadyBpm = 120.0, seenBpm = 120.0;
    int bpmTicks = 0;
    juce::SmoothedValue<float> active { 1.0f }, level { 1.0f };
    bnw::Fx fx;
    std::vector<float> wetL, wetR;                     // one slice of the audition
    float heard = 0.0f, rise = 0.0f, fall = 0.0f;      // opens on play, and lets the tails down gently on stop
    static constexpr int kSlice = 512;

    // capture
    juce::AudioBuffer<float> tape;
    std::atomic<bool> capturing { false };
    std::atomic<int> tapeUsed { 0 };
    std::atomic<float> captureMeter { 0.0f };

    JUCE_DECLARE_WEAK_REFERENCEABLE (BraveNewWorldsProcessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BraveNewWorldsProcessor)
};
