// Texture Lab - what the engine is asked for: a mode, a recipe, the chords and the knobs.
#pragma once
#include "Analysis.h"

namespace bnw
{
enum class Mode { riser, texture };
constexpr int kRecipes = 18, kScanPage = 12; // per mode: three pages of six, the last all played from the clip
inline const char* recipeName (Mode m, int i)
{
    static const char* r[kRecipes] = { "REVERSE", "FREEZE", "CLIMB", "NOISE", "ENDLESS", "HYBRID", "MARIMBA", "HARP", "SCAN", "LONE", "VEIL", "TIDE", "GRAINS", "SYNC", "GLASS", "VOCODE", "STRINGS", "SKIP" };
    static const char* t[kRecipes] = { "FREEZE", "BOWED", "SHIMMER", "DRONE", "AIR", "DRIFT", "MARIMBA", "HARP", "SCAN", "LONE", "VEIL", "TIDE", "GRAINS", "SYNC", "GLASS", "VOCODE", "STRINGS", "SKIP" };
    return m == Mode::riser ? r[i] : t[i];
}

struct Chord { Buf clip; ChordInfo info; double beats = 1; }; // beats: relative length in the sequence

struct Settings
{
    Mode mode = Mode::riser; int recipe = 0; uint64_t seed = 1;
    double fs = 48000, bpm = 120, bars = 2, beatsPerBar = 4 /* in quarter notes, so 6/8 is 3 */;
    double amount = 0.6;                                   // INTENSITY or DENSITY
    double clip = 0.70, synth = 0.45, noise = 0.30;        // what goes in (defaults = the recipe as voiced)
    double space = 0.62, motion = 0.38, tone = 0.55;
    double grit = 1.4;                                     // marimba's buzz and bark (voicing control, not on the faceplate)
    bool openEnd = false;                                  // riser: RING OUT; texture: FADE OUT (instead of LOOP)
};
} // namespace bnw
