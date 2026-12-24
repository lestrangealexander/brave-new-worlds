// Engine checks: aliasing at 8x against no oversampling, chunk joins, pitch, determinism, edge cases.
#include "../Source/engine/Engine.h"
#include <cstdio>
using namespace bnw;
static int bad = 0; static void check (bool ok, const char* what, double v = 0) { std::printf ("  %s  %s  (%.2f)\n", ok ? "ok  " : "FAIL", what, v); if (! ok) ++bad; }
/** Loudest component that isn't a harmonic of f0, relative to the loudest harmonic, 30 Hz to 18 kHz. */
static double inharmonic (const std::vector<float>& x, double fs, double f0)
{
    const int N = 65536; Fft fft (N); std::vector<std::complex<float>> z ((size_t) N); for (int i = 0; i < N; ++i) { const double u = 2 * kPi * i / N; z[(size_t) i] = x[x.size() - (size_t) N + (size_t) i] * (float) (0.35875 - 0.48829 * std::cos (u) + 0.14128 * std::cos (2 * u) - 0.01168 * std::cos (3 * u)); } fft.run (z, false);
    double h = 1e-20, o = 1e-20; for (int k = (int) (30 * N / fs); k < (int) (18000 * N / fs); ++k) { const double hz = k * fs / N, r = hz / f0, d = std::fabs (r - std::round (r)) * f0; const double a = std::norm (z[(size_t) k]); if (d < 8) h = std::max (h, a); else o = std::max (o, a); } return 10 * std::log10 (o / h);
}
int main()
{
    const double fs = 48000; const size_t n = 96000;
    std::puts ("Aliasing: one bright, driven saw with the filter open");
    for (double f0 : { 523.25 * 1.003, 1046.5 * 1.003, 2093.0 * 1.003 })
    {
        VoiceSpec v; v.saw = 1; v.sub = 0; v.res = 0.1f; v.ctl = [=] (double) { NoteCtl c; c.hz = f0; c.amp = 0.8f; c.cut = 12000; return c; }; JunoSetup j; j.chorus = 0; j.hiss = 0; j.drive = 2.5f;
        const Buf b = renderJuno ({ v }, 0, n, fs, j, 1); std::vector<float> naive (n); double ph = 0; for (auto& s : naive) { s = fastTanh ((float) (2 * ph - 1) * 1.4f); ph += f0 / fs; if (ph >= 1) ph -= 1; }
        const double a = inharmonic (b.l, fs, f0), c = inharmonic (naive, fs, f0); std::printf ("      %6.0f Hz: 8x engine %6.1f dB   without oversampling %6.1f dB\n", f0, a, c); check (a < -85, "aliases below -85 dB", a);
    }
    { VoiceSpec v; v.saw = 0.6f; v.pulse = 0.45f; v.sub = 0.15f; v.res = 0.13f; const double f0 = 1318.5; v.ctl = [=] (double) { NoteCtl c; c.hz = 2 * f0; c.amp = 0.6f; c.cut = 5000; c.pw = 0.36f; return c; }; JunoSetup j; j.chorus = 0; j.hiss = 0; const Buf b = renderJuno ({ v }, 0, n, fs, j, 1); check (inharmonic (b.l, fs, f0) < -95, "a high note as the recipes play it: below -95 dB", inharmonic (b.l, fs, f0)); }
    { Buf k (48000); Rng g (3); for (size_t i = 0; i < k.size(); ++i) k.l[i] = k.r[i] = (float) (std::exp (-(double) i / 20000) * (0.3 * std::sin (2 * kPi * 110 * i / fs) + 0.2 * g.range (-1, 1))); const auto w = WaveTable::fromClip (k, fs, 110, 0.01, 0.9);
      VoiceSpec v; v.saw = v.sub = 0; v.table = 1; v.res = 0.1f; const double f0 = 1244.5; v.ctl = [=] (double) { NoteCtl c; c.hz = f0; c.amp = 0.6f; c.cut = 9000; c.wt = w.get(); c.pos = 0.03f; return c; }; JunoSetup j; j.chorus = 0; j.hiss = 0; const Buf b = renderJuno ({ v }, 0, n, fs, j, 1); check (inharmonic (b.l, fs, f0) < -85, "the clip as an oscillator, bright and high: below -85 dB", inharmonic (b.l, fs, f0)); }
    { Buf t (n); for (size_t i = 0; i < n; ++i) t.l[i] = t.r[i] = 0.7f * (float) std::sin (2 * kPi * 5237.0 * i / fs); saturate8 (t, 2.0f); check (inharmonic (t.l, fs, 5237.0) < -85, "output stage: aliases of a 5.2 kHz tone below -85 dB", inharmonic (t.l, fs, 5237.0)); }
    std::puts ("Joins, pitch and repeatability");
    { VoiceSpec v; v.saw = 1; v.sub = 0; v.ctl = [] (double) { NoteCtl c; c.hz = 110; c.amp = 0.5f; c.cut = 300; return c; }; JunoSetup j; j.chorus = 0; const Buf b = renderJuno ({ v }, 0, n, fs, j, 1); double m = 0, at = 0; for (size_t i = 9000; i + 2 < n; ++i) { const double d = std::fabs (b.l[i] - 2 * b.l[i + 1] + b.l[i + 2]); m = std::max (m, d); if (i % 8192 < 160 || i % 8192 > 8032) at = std::max (at, d); } check (at <= m * 1.0001 && inharmonic (b.l, fs, 110) < -85, "no clicks where blocks meet", inharmonic (b.l, fs, 110)); }
    Chord c; c.clip = Buf ((size_t) (2.5 * fs)); for (double f : { 110.0, 164.81, 220.0, 261.63, 329.63 }) for (size_t i = 0; i < c.clip.size(); ++i) { const double t = i / fs; for (int h = 1; h < 8; ++h) { const float s = (float) (0.05 / h * std::exp (-t * (0.8 + 0.3 * h)) * std::sin (2 * kPi * f * h * t)); c.clip.l[i] += s; c.clip.r[i] += s; } }
    c.info = analyse (c.clip, fs); check (c.info.name == "Am", "hears A minor", c.info.cents); std::vector<Chord> ch { c };
    { Settings s; s.recipe = 5; Renderer a (s, ch), b (s, ch); const Buf x = a.render(), y = b.render(); check (x.l == y.l && x.r == y.r, "same seed, same sound"); s.seed = 2; Renderer d (s, ch); check (d.render().l != x.l, "new seed, new sound"); check (x.size() == (size_t) std::llround (4.0 * fs), "riser is exactly two bars", x.size() / fs); }
    std::puts ("Every recipe at awkward settings: finite, not silent, under the ceiling");
    std::vector<Chord> seven (7, c); for (size_t i = 0; i < 7; ++i) seven[i].beats = 1 + (double) (i % 3); Chord quiet; quiet.clip = Buf (4800); quiet.info = analyse (quiet.clip, fs);
    for (int m = 0; m < 2; ++m) for (int r = 0; r < kRecipes; ++r)
    {
        bool ok = true; double worst = 0; auto run = [&] (Settings s, const std::vector<Chord>& cs, bool silentOk) { s.mode = m ? Mode::texture : Mode::riser; s.recipe = r; Renderer q (s, cs); const Buf b = q.render(); const float p = peak (b); bool fin = true; for (size_t i = 0; i < b.size(); ++i) fin = fin && std::fabs (b.l[i]) < 4 && std::fabs (b.r[i]) < 4; ok = ok && fin && p < 0.86f && (silentOk || p > 0.02f); worst = std::max (worst, (double) p); };
        Settings s; s.bars = m ? 2 : 0.5; s.bpm = 200; run (s, ch, false); s.bpm = 60; s.amount = 1; s.motion = 1; s.space = 1; s.tone = 1; run (s, seven, false); s.amount = 0; s.motion = 0; s.space = 0; s.tone = 0; s.clip = 0; s.noise = 0; run (s, ch, true); s = Settings(); s.bars = 1; run (s, { quiet }, true); s.fs = 44100; s.openEnd = true; run (s, ch, false); s.fs = 96000; run (s, ch, false);
        std::fflush (stdout); std::printf ("      %-8s %-8s", m ? "texture" : "riser", recipeName (m ? Mode::texture : Mode::riser, r)); check (ok, "", worst);
    }
    std::printf (bad ? "%d PROBLEMS\n" : "all good\n", bad); return bad;
}
