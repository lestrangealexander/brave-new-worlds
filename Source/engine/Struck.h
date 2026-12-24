// Brave New Worlds - soft marimba and harp. Each note is a handful of ringing modes (decaying sines),
// so there is nothing to alias, and hardness comes from how much of the high modes the touch excites.
#pragma once
#include "Dsp.h"

namespace bnw
{
struct Strike { double t, midi; float vel = 0.7f, pan = 0; };
enum class Struck { marimba, harp };

inline Buf renderStruck (const std::vector<Strike>& hits, Struck kind, double t0, size_t n, double fs, double cents, double softness, uint64_t seed, double grit = 1.0)
{
    Buf out (n); Rng rng (seed);
    auto ring = [&] (double at, double hz, double amp, double t60, double attack, double pan) {
        if (hz > 0.42 * fs || amp < 1e-6) return; const double w = 2 * kPi * hz / fs, d = std::pow (10.0, -3.0 / (t60 * fs)); const long a = std::lround ((at - t0) * fs), len = (long) (t60 * fs * std::min (1.25, std::log10 (amp / 3e-6) / 3)); if (len < 1) return; // quiet modes stop once inaudible
       
        const double ph = rng.u() * 0.5, cr = std::cos (w) * d, ci = std::sin (w) * d; double x = std::sin (ph) * amp, y = std::cos (ph) * amp; const double pl = std::cos ((pan + 1) * kPi / 4) * 1.414, pr = std::sin ((pan + 1) * kPi / 4) * 1.414, k = std::exp (-1.0 / (attack * fs)); double e = 1, e2 = 1;
        for (long i = 0; i < len; ++i) { e *= k; e2 *= k; const double g = (1 - e) * (1 - e2), v = x * g; const long o = a + i; if (o >= (long) n) break; if (o >= 0) { out.l[(size_t) o] += (float) (v * pl); out.r[(size_t) o] += (float) (v * pr); } const double nx = x * cr + y * ci; y = y * cr - x * ci; x = nx; } };
    for (const auto& h : hits)
    {
        pollCancel(); const double f = midiHz (h.midi + (cents + rng.range (-2.0f, 2.0f)) / 100.0), v = h.vel, p = h.pan + 0.012 * (h.midi - 64);
        if (kind == Struck::marimba)
        {
            // Rosewood bar tuned 1 : 4 : 10 the way makers do, over a tube that holds the fundamental.
            const double open = lerp (6800, 3200, softness) * (0.70 + 0.5 * v), t1 = 3.6 * std::pow (220.0 / f, 0.5), at = lerp (0.0008, 0.0030, softness), w = 0.6 + 0.4 * grit;
            static const double r[4] = { 1, 3.95, 9.6, 16.7 }, a[4] = { 1.0, 0.74, 0.34, 0.15 }, q[4] = { 1, 0.15, 0.06, 0.035 };
            for (int i = 0; i < 4; ++i) { const double hz = f * r[i], x = hz / open; ring (h.t, hz, v * a[i] * (i ? w : 1) / (1 + x * x), t1 * q[i], at, p); }
            ring (h.t, f * 1.0025, 0.20 * v, t1 * 1.3, 0.02, -p); // the tube, blooming just behind the bar
            // what makes it wood and not metal: twisting modes no maker tunes, gone in a few hundredths of a second
            static const double wr[4] = { 2.72, 5.15, 6.63, 8.21 }, wa[4] = { 0.62, 0.52, 0.38, 0.27 };
            for (int i = 0; i < 4; ++i) { const double hz = f * wr[i] * rng.range (0.985f, 1.015f), x = hz / (1.5 * open); ring (h.t, hz, w * v * wa[i] / (1 + x * x), 0.060 * std::pow (400.0 / hz, 0.25) * rng.range (0.8f, 1.2f), 0.0007, p); }
            const long s = std::lround ((h.t - t0) * fs);
            { // the mallet's knock, coloured by the bar and the frame
                Biquad b1, b2, b3; b1.lowpass (430 * rng.range (0.95f, 1.05f), 5, fs); b2.lowpass (880, 6, fs); b3.lowpass (1500, 4, fs); OnePole hp; hp.lp (220, fs); const long len = (long) (0.05 * fs);
                for (long i = 0; i < len; ++i) { const double u = i / fs; const float x = rng.range (-1, 1) * (float) (std::exp (-u / lerp (0.0022, 0.0042, softness)) * (1 - std::exp (-u / 0.0004))); const float k = hp.high (0.10f * b1.run (x) + 0.09f * b2.run (x) + 0.10f * b3.run (x)) * (float) (1.35 * w * v); if (s + i >= 0 && s + i < (long) n) { out.l[(size_t) (s + i)] += k * 1.05f; out.r[(size_t) (s + i)] += k * 0.95f; } }
            }
            { // grit: a skin on the resonator that rattles on each push of air, as on a Guatemalan marimba
                const double tb = 0.42 * t1, w0 = 2 * kPi * f / fs; const long len = (long) (0.9 * tb * fs); OnePole lo1, lo2, hi; lo1.lp (3600, fs); lo2 = lo1; hi.lp (750, fs); double ph = rng.u() * 6.28; const double g = 0.30 * grit * v * (0.75 + 0.5 * v), k = std::pow (10.0, -3.0 / (tb * fs)); double e = 1;
                for (long i = 0; i < len; ++i) { e *= k; ph += w0; const double push = std::max (0.0, std::sin (ph)); const float z = hi.high (lo2.low (lo1.low (rng.range (-1, 1)))) * (float) (g * e * push * push * (1 - std::exp (-i / (0.004 * fs)))) * 2.4f; if (s + i < 0) continue; if (s + i >= (long) n) break; out.l[(size_t) (s + i)] += z * (float) (1 - 0.3 * p); out.r[(size_t) (s + i)] += z * (float) (1 + 0.3 * p); }
                for (int m = 2; m <= 5; ++m) ring (h.t, f * m, 0.13 * grit * v * (0.45 + 0.55 * v) / (m - 1), t1 * 0.75 / m, 0.004, p); // and the overtones it adds, note by note, so chords stay clear
            }
        }
        else
        {
            // finger pads near the middle of a gut string: few odd corners, highs gone quickly
            const double open = lerp (5600, 2600, softness) * (0.5 + 0.7 * v), t1 = 7.5 * std::pow (220.0 / f, 0.4), at = lerp (0.0014, 0.004, softness), beta = 0.31;
            for (int k = 1; k <= 22; ++k) { const double hz = f * k * std::sqrt (1 + 0.00012 * k * k), x = hz / open, amp = v * std::fabs (std::sin (k * kPi * beta)) / std::pow (k, 1.15) / (1 + x * x), t = t1 / (1 + 0.13 * (k - 1) + std::pow (hz / 3000, 1.6)); ring (h.t, hz, 0.72 * amp, t, at, p); if (k < 5) ring (h.t, hz * 1.0007, 0.34 * amp, t * 1.5, at * 2, -p); }
            ring (h.t, 118, 0.03 * v, 0.10, 0.004, 0); // the soundboard answering
        }
    }
    return out;
}
struct DroneNote { double midi; float level = 1, pan = 0; };

/** The marimba with nothing striking it: bars kept sounding as if rubbed, so there is no beginning to any note.
    Same ingredients as a stroke, in steady form. The untuned wood modes become broad, breathing bands: held as
    pitches they would sour the chord. `open` runs 0 (dark, closed) to 1. */
inline Buf marimbaDrone (const std::vector<DroneNote>& notes, std::function<double (double)> amp, std::function<double (double)> open, double t0, size_t n, double fs, double cents, double grit, uint64_t seed)
{
    Buf out (n); Rng rng (seed); constexpr int hop = 64;
    struct Res { double a1 = 0, a2 = 0, g = 0, y1 = 0, y2 = 0; void set (double hz, double bw, double fs) { const double r = std::exp (-kPi * bw / fs), w = 2 * kPi * hz / fs; a1 = 2 * r * std::cos (w); a2 = -r * r; g = std::sqrt (3 * (1 - r * r) * (1 - 2 * r * r * std::cos (2 * w) + r * r * r * r) / (1 + r * r)); } double run (double x) { const double y = g * x + a1 * y1 + a2 * y2; y2 = y1; y1 = y; return y; } };
    for (const auto& nt : notes)
    {
        const double f = midiHz (nt.midi + cents / 100.0); const double pl = std::cos ((nt.pan + 1) * kPi / 4) * 1.414, pr = std::sin ((nt.pan + 1) * kPi / 4) * 1.414;
        struct Tone { double ratio, a, ph; Wander lev, dr; bool top; }; std::vector<Tone> tones; auto tone = [&] (double r, double a, bool top) { if (f * r < 0.4 * fs) tones.push_back ({ r, a, rng.u() * 6.28, Wander (rng.next(), rng.range (0.16f, 0.42f)), Wander (rng.next(), 0.3), top }); };
        tone (1, 1.0, false); tone (1.0022, 0.30, false); tone (2, 0.15 * grit, true); tone (3, 0.10 * grit, true); tone (3.95, 0.34, true); tone (5, 0.045 * grit, true); tone (6, 0.03 * grit, true);
        struct Band { Res l, r; double a; Wander lev; }; std::vector<Band> bands; auto band = [&] (double hz, double bw, double a) { if (hz > 0.4 * fs) return; Band b; b.l.set (hz, bw, fs); b.r.set (hz * 1.01, bw, fs); b.a = a; b.lev = Wander (rng.next(), 0.5); bands.push_back (b); };
        band (f * 2.72, 0.16 * f * 2.72, 0.085); band (f * 5.15, 0.14 * f * 5.15, 0.075); band (f * 6.63, 0.14 * f * 6.63, 0.055); band (f * 9.6, 0.05 * f * 9.6, 0.050); band (430, 110, 0.030); band (880, 190, 0.036); band (1500, 380, 0.034);
        OnePole lo1, lo2, hi; lo1.lp (3800, fs); lo2 = lo1; hi.lp (750, fs); double bph = rng.u() * 6.28; const Wander rattle (rng.next(), 0.6), body (rng.next(), 0.23);
        std::vector<double> ta (tones.size(), 0.0), ba (bands.size(), 0.0); double za = 0; bool cold = true;
        for (size_t c = 0; c < n; c += hop)
        {
            if (c % 8192 == 0) pollCancel();
            const double t = t0 + (c + hop) / fs, lv = amp (t) * nt.level * (0.86 + 0.14 * body.at (t)), op = open (t); if (lv < 1e-5 && cold) continue; cold = lv < 1e-5;
            std::vector<double> dta (tones.size()), dba (bands.size()), dw (tones.size());
            for (size_t k = 0; k < tones.size(); ++k) { auto& q = tones[k]; const double tgt = lv * q.a * (q.top ? lerp (0.30, 1.15, op) : 1) * (1 + 0.28 * q.lev.at (t)); dta[k] = (tgt - ta[k]) / hop; dw[k] = 2 * kPi * f * q.ratio * std::pow (2.0, 2.5 * q.dr.at (t) / 1200) / fs; }
            for (size_t k = 0; k < bands.size(); ++k) { const double tgt = lv * bands[k].a * lerp (0.25, 1.2, op) * (1 + 0.3 * bands[k].lev.at (t)); dba[k] = (tgt - ba[k]) / hop; }
            const double zt = lv * 0.36 * grit * lerp (0.22, 1.1, op) * (1 + 0.35 * rattle.at (t)), dz = (zt - za) / hop, w0 = 2 * kPi * f / fs;
            for (size_t i = c; i < std::min (n, c + hop); ++i)
            {
                double m = 0, l = 0, r = 0; for (size_t k = 0; k < tones.size(); ++k) { ta[k] += dta[k]; tones[k].ph += dw[k]; m += ta[k] * std::sin (tones[k].ph); }
                const double na = rng.range (-1, 1), nb = rng.range (-1, 1), nc = 0.6 * na + 0.8 * nb;
                for (size_t k = 0; k < bands.size(); ++k) { ba[k] += dba[k]; l += ba[k] * bands[k].l.run (na); r += ba[k] * bands[k].r.run (nc); }
                za += dz; bph += w0; const double push = std::max (0.0, std::sin (bph)); const float z = hi.high (lo2.low (lo1.low ((float) nb))) * (float) (2.4 * za * push * push);
                out.l[i] += (float) ((m + l + z) * pl); out.r[i] += (float) ((m + r + z) * pr);
            }
            for (auto& q : tones) q.ph = std::fmod (q.ph, 2 * kPi); bph = std::fmod (bph, 2 * kPi);
        }
    }
    return out;
}
} // namespace bnw
