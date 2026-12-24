// Brave New Worlds - what a session holds besides the knobs: the chords you dropped in and the state of each card.
#pragma once

#include "engine/Render.h"
#include <juce_audio_formats/juce_audio_formats.h>

namespace bnw
{
/** A clip's audio, as it came in. Never changes once made, so any thread may read it. */
struct ClipAudio
{
    ClipAudio() { static std::atomic<juce::uint64> count { 0 }; id = ++count; }
    juce::uint64 id = 0;         // never reused, so a new clip can't be mistaken for an old one
    juce::String name;
    double fs = 48000.0;
    Buf audio;
    ChordInfo heard;
    double loudest = -60.0;      // LUFS of its loudest 400 ms
    juce::String packed;         // FLAC in base64, kept for the session file

    double seconds() const { return (double) audio.size() / fs; }
};

/** One chord in the sequence: its audio, the notes as you left them on the wheel, and its share of the length. */
struct ClipItem
{
    std::shared_ptr<const ClipAudio> clip;
    std::array<bool, 12> on {};
    double len = 1.0;

    juce::String chordName() const { return juce::String (nameChord (on, clip->heard.strength, clip->heard.bass)); }
};

struct Card
{
    juce::uint32 seed = 1;
    bool locked = false, stacked = false;
    float gainDb = 0.0f;
};

struct Session
{
    static constexpr int kMaxClips = 7;       // the first chord and six moves
    std::vector<ClipItem> clips;
    int selected = 0;
    std::array<std::array<Card, kRecipes>, 2> cards;
    std::array<int, 2> page { 0, 0 };
};

/** A finished card. */
struct Rendered
{
    juce::uint64 key = 0;
    double fs = 48000.0;
    Buf audio;
    std::vector<float> outline;  // loudest sample in each of kOutline slices, 0..1 against the card's own peak
    float peak = 0.0f;
    static constexpr int kOutline = 129;
};

inline constexpr const char* kFlacName = "clip.flac";

juce::String packClip (const Buf&, double fs);
bool unpackClip (const juce::String&, Buf&, double& fs);
} // namespace bnw
