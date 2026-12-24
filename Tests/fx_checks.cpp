// Effects checks: transparent at zero, no aliasing, loops that still join, steady levels, and the cost of running live.
#include "../Source/engine/Fx.h"
#include <chrono>
#include <cstdio>
using namespace bnw;
static int bad = 0; static void check (bool ok, const char* what, double v = 0) { std::printf ("  %s  %s  (%.2f)\n", ok ? "ok  " : "FAIL", what, v); if (! ok) ++bad; }
static double rms (const Buf& b, size_t a, size_t z) { double e = 0; for (size_t i = a; i < z; ++i) e += b.l[i] * b.l[i] + b.r[i] * b.r[i]; return 10 * std::log10 (e / (2.0 * (z - a)) + 1e-20); }
static double jump (const std::vector<float>& x, bool wrapped) // largest second difference, at the join or anywhere
{ const size_t n = x.size(); auto d = [&] (size_t i) { return std::fabs (x[i % n] - 2 * x[(i + 1) % n] + x[(i + 2) % n]); }; double m = 0; if (wrapped) { for (size_t i = n - 3; i < n + 1; ++i) m = std::max (m, (double) d (i)); } else for (size_t i = 0; i + 2 < n; ++i) m = std::max (m, (double) d (i)); return m; }
static double inharmonic (const std::vector<float>& x, double fs, double f0)
{
    const int N = 65536; Fft fft (N); std::vector<std::complex<float>> z ((size_t) N); for (int i = 0; i < N; ++i) { const double u = 2 * kPi * i / N; z[(size_t) i] = x[x.size() - (size_t) N - 200 + (size_t) i] * (float) (0.35875 - 0.48829 * std::cos (u) + 0.14128 * std::cos (2 * u) - 0.01168 * std::cos (3 * u)); } fft.run (z, false);
    double h = 1e-20, o = 1e-20; for (int k = (int) (30 * N / fs); k < (int) (18000 * N / fs); ++k) { const double hz = k * fs / N, d = std::fabs (hz / f0 - std::round (hz / f0)) * f0, a = std::norm (z[(size_t) k]); if (d < 8) h = std::max (h, a); else o = std::max (o, a); } return 10 * std::log10 (o / h);
}
/** A sustained, slightly noisy chord that repeats exactly, like a texture card, at about -18 dB RMS. */
static Buf pad (double fs, double seconds)
{
    Buf b ((size_t) std::llround (fs * seconds)); const double len = b.size() / fs; int v = 0; for (double f : { 110.0, 164.8, 220.0, 261.6, 329.6, 440.0 }) { ++v; for (int h = 1; h < 14; ++h) { const double cyc = std::round (f * h * (1 + 0.001 * v) * len); for (size_t i = 0; i < b.size(); ++i) { const double p = 2 * kPi * cyc * i / b.size(); b.l[i] += (float) (0.085 / h * std::sin (p + v + h)); b.r[i] += (float) (0.085 / h * std::sin (p + 2 * v + h * 1.7)); } } } return b;
}
int main()
{
    for (double fs : { 48000.0, 44100.0, 96000.0 })
    {
        std::printf ("%.0f Hz\n", fs); const Buf x = pad (fs, 4.0); const FxSettings none; { Fx fx; fx.prepare (fs); Buf y = x; for (size_t i = 0; i < y.size(); i += 333) fx.process (y.l.data() + i, y.r.data() + i, (int) std::min ((size_t) 333, y.size() - i), none); float d = 0; for (size_t i = 0; i + Fx::kLatency < x.size(); ++i) d = std::max (d, std::fabs (y.l[i + Fx::kLatency] - x.l[i]) + std::fabs (y.r[i + Fx::kLatency] - x.r[i])); check (d == 0, "every knob at zero: sample for sample the card", d); check (applyFx (x, fs, none, true, false).l == x.l, "and so is the file"); }
        const double in = rms (x, 0, x.size()); const char* names[] = { "DRIVE", "PHASER", "CHORUS", "DELAY", "REVERB", "FILTER low", "FILTER high" };
        for (int k = 0; k < 7; ++k)
        {
            std::printf ("      %-12s", names[k]); double lo = 99, hi = -99, join = 0; for (float v : { 0.25f, 0.5f, 0.75f, 1.0f })
            {
                FxSettings s; s.delaySeconds = 0.44; (k == 0 ? s.drive : k == 1 ? s.phaser : k == 2 ? s.chorus : k == 3 ? s.delay : k == 4 ? s.reverb : s.filter) = k == 5 ? -v : v; const Buf y = applyFx (x, fs, s, true, false); const double g = rms (y, 0, y.size()) - in; std::printf (" %+5.1f dB", g); lo = std::min (lo, g); hi = std::max (hi, g); join = std::max (join, std::max (jump (y.l, true) / jump (y.l, false), jump (y.r, true) / jump (y.r, false))); if (y.size() != x.size()) ++bad; if (peak (y) > 4 || ! (peak (y) > 0)) ++bad;
            }
            std::printf ("\n"); if (k < 5) check (lo > -4 && hi < 5.5, "level stays put", hi); check (join <= 1.0, "loop still joins", join);
        }
    }
    const double fs = 48000; const size_t n = 96000 + 400; std::puts ("DRIVE flat out");
    for (double f0 : { 1244.5, 5237.0 }) { Buf t (n); for (size_t i = 0; i < n; ++i) t.l[i] = t.r[i] = 0.5f * (float) std::sin (2 * kPi * f0 * i / fs); FxSettings s; s.drive = 1; check (inharmonic (applyFx (t, fs, s, false, false).l, fs, f0) < -85, "aliases below -85 dB", inharmonic (applyFx (t, fs, s, false, false).l, fs, f0)); }
    { Buf t (24000); t.l[0] = t.r[0] = 0.8f; FxSettings s; s.delay = 0.8f; s.delaySeconds = 0.44; const Buf y = applyFx (t, fs, s, false, true); size_t a = 0, b = 0; for (size_t i = 5000; i < 30000; ++i) if (std::fabs (y.l[i]) > std::fabs (y.l[a > 0 ? a : 5000])) a = i; for (size_t i = 30000; i < 52000; ++i) if (std::fabs (y.r[i]) > std::fabs (y.r[b > 0 ? b : 30000])) b = i; std::puts ("DELAY"); check (std::fabs (a / fs - 0.44) < 0.001, "first repeat on time, left", a / fs); check (std::fabs (b / fs - 0.88) < 0.0015, "second on the right", b / fs); check (y.size() > 3 * 48000, "RING OUT keeps the repeats", y.size() / fs); }
    std::puts ("Turning knobs while it plays"); { const Buf x = pad (fs, 6.0); const double still = std::max (jump (x.l, false), 1e-9); for (int k = 0; k < 7; ++k) { Fx fx; fx.prepare (fs); Buf y = x; for (size_t i = 0; i < y.size(); i += 256) { const float u = (float) (0.5 - 0.5 * std::cos (2 * kPi * i / fs / 1.3)); FxSettings s; if (k == 0) s.drive = u; if (k == 1) s.phaser = u; if (k == 2) s.chorus = u; if (k == 3) s.delay = u; if (k == 4) s.reverb = u; if (k == 5) s.filter = 2 * u - 1; if (k == 6) { s.delay = 0.7f; s.delaySeconds = u > 0.5f ? 1.1 : 0.3; } fx.process (y.l.data() + i, y.r.data() + i, (int) std::min ((size_t) 256, y.size() - i), s); } const char* w[] = { "DRIVE", "PHASER", "CHORUS", "DELAY", "REVERB", "FILTER", "TIME" }; const double j = jump (std::vector<float> (y.l.begin() + 100, y.l.end()), false) / still; check (j < 4.0 && peak (y) < 3, w[k], j); } }
    { const Buf x = pad (fs, 20.0); FxSettings s; s.drive = s.phaser = s.chorus = s.delay = s.reverb = 0.6f; s.filter = -0.3f; Fx fx; fx.prepare (fs); Buf y = x; const auto t = std::chrono::steady_clock::now(); fx.process (y.l.data(), y.r.data(), (int) y.size(), s); const double took = std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count(); check (took / 20.0 < 0.2, "everything on, live: % of one core", took / 20.0 * 100); }
    std::printf (bad ? "%d PROBLEMS\n" : "all good\n", bad); return bad;
}
