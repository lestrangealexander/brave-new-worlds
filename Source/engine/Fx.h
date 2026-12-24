// Brave New Worlds - the effects after a card: drive, filter, phaser, chorus, delay, reverb.
// The same code runs live under the knobs and offline when a card is saved, so the file is what you heard.
#pragma once
#include "Dsp.h"
#include <memory>

namespace bnw
{
struct FxSettings
{
    float drive = 0, phaser = 0, chorus = 0, delay = 0, reverb = 0; // 0..1
    float filter = 0;                                               // -1..0 closes a low-pass, 0..1 raises a high-pass
    double delaySeconds = 0.44;
    /** Nothing turned up: the card passes through sample for sample. */
    bool neutral() const { return drive <= 0 && phaser <= 0 && chorus <= 0 && delay <= 0 && reverb <= 0 && std::fabs (filter) < 0.001f; }
    bool rings() const { return delay > 0 || reverb > 0; }
};

/** Where the FILTER knob puts its corner, and back again. */
double filterHz (float knob);
float filterKnob (double hz, bool highPass);

class Fx
{
public:
    static constexpr int kLatency = 48;   // samples, always; from the 8x stage
    Fx(); ~Fx();
    void prepare (double fs);             // allocates
    void reset();                         // silence; the next block starts at its settings, without gliding
    void process (float* l, float* r, int n, const FxSettings&);
private:
    struct Impl; std::unique_ptr<Impl> p;
};

/** A whole card through the effects. loop: comes back the same length and still joins up, tails wrapped round.
    ring: tails run on past the end. Neither: stops dead where the card does. */
Buf applyFx (const Buf&, double fs, const FxSettings&, bool loop, bool ring);
} // namespace bnw
