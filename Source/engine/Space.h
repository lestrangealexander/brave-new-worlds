// Brave New Worlds - clip smearing, tuned noise, reverb and phaser. All linear, so no aliasing to manage.
#pragma once
#include "Dsp.h"
#include <array>
#include <memory>

namespace bnw
{
/** Holds a moment of the clip and lets it breathe: long overlapping windows with the phases blurred.
    `ratio` moves the pitch (2 = an octave up) without touching time. */
struct SmearSpec
{
    int size = 32768;
    std::function<double (double)> pos;   // output time -> clip time, seconds
    std::function<float (double)> amp;    // output time -> level
    std::function<double (double)> cut;   // output time -> gentle low-pass, Hz
    double ratio = 1.0, lowCut = 60; float width = 0.6f;
};

inline Buf smear (const Buf& src, double t0, size_t n, double fs, const SmearSpec& sp, uint64_t seed)
{
    const int N = sp.size, hop = N / 4; Fft fft (N); Rng rng (seed);
    std::vector<float> win ((size_t) N); for (int i = 0; i < N; ++i) win[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2 * kPi * (i + 0.5) / N));
    Buf out (n); std::vector<std::complex<float>> xl ((size_t) N), xr ((size_t) N); std::vector<float> ml ((size_t) N / 2 + 1), mr (ml.size());
    const double bin = fs / N;
    for (long c = -(long) N; c < (long) n; c += hop)
    {
        pollCancel(); const double t = t0 + (c + N / 2) / fs; const float level = sp.amp (t); if (level < 1e-5f) continue;
        const long s0 = (long) (sp.pos (t) * fs) - N / 2;
        for (int i = 0; i < N; ++i)
        {
            const long j = s0 + i; const bool ok = j >= 0 && j < (long) src.size();
            xl[(size_t) i] = ok ? src.l[(size_t) j] * win[(size_t) i] : 0.0f; xr[(size_t) i] = ok ? src.r[(size_t) j] * win[(size_t) i] : 0.0f;
        }
        fft.run (xl, false); fft.run (xr, false);
        std::fill (ml.begin(), ml.end(), 0.0f); std::fill (mr.begin(), mr.end(), 0.0f);
        const double cut = sp.cut ? sp.cut (t) : 9000; double e = 0;
        for (int k = 1; k < N / 2; ++k)
        {
            const double p = k / sp.ratio; const int i0 = (int) p; if (i0 + 1 >= N / 2) break; const float f = (float) (p - i0);
            const double hz = k * bin, a = hz / cut, lo = hz / sp.lowCut;
            const float eq = (float) (1.0 / std::sqrt (1 + a * a * a * a) * (lo * lo / (1 + lo * lo)) * (hz > 350 ? std::pow (hz / 350, 0.32) : 1.0)); // a gentle lift: blurring dulls a sound, and guitar bodies pile up around 200 Hz
            ml[(size_t) k] = eq * ((1 - f) * std::abs (xl[(size_t) i0]) + f * std::abs (xl[(size_t) i0 + 1]));
            mr[(size_t) k] = eq * ((1 - f) * std::abs (xr[(size_t) i0]) + f * std::abs (xr[(size_t) i0 + 1]));
            e += ml[(size_t) k] * ml[(size_t) k] + mr[(size_t) k] * mr[(size_t) k];
        }
        if (e < 1e-9) continue;
        const float g = level * (float) (0.13 * N / std::sqrt (e)); // every frame at the same energy: the decay is ironed out
        for (int k = 1; k < N / 2; ++k)
        {
            const float ph = rng.u() * (float) (2 * kPi), d = (rng.u() - 0.5f) * (float) (2 * kPi) * sp.width;
            xl[(size_t) k] = std::polar (ml[(size_t) k] * g, ph); xr[(size_t) k] = std::polar (mr[(size_t) k] * g, ph + d);
            xl[(size_t) (N - k)] = std::conj (xl[(size_t) k]); xr[(size_t) (N - k)] = std::conj (xr[(size_t) k]);
        }
        xl[0] = xr[0] = xl[(size_t) N / 2] = xr[(size_t) N / 2] = 0;
        fft.run (xl, true); fft.run (xr, true);
        for (int i = 0; i < N; ++i) { const long j = c + i; if (j < 0 || j >= (long) n) continue; out.l[(size_t) j] += xl[(size_t) i].real() * win[(size_t) i]; out.r[(size_t) j] += xr[(size_t) i].real() * win[(size_t) i]; }
    }
    return out;
}

/** Noise with the clip's own colour, gathered around the chord's notes: tape air and radio between stations. */
struct NoiseSpec
{
    std::array<float, 12> notes {};            // strength per pitch class
    double cents = 0, spread = 0.022, floor = 0.10; // spread in octaves; floor = how much plain air stays
    std::function<float (double)> amp; std::function<double (double)> centre; double widthOct = 1.6; // moving band
};

inline Buf tunedNoise (const Buf& clip, double t0, size_t n, double fs, const NoiseSpec& sp, uint64_t seed)
{
    const int N = 4096, hop = N / 4; Fft fft (N); Rng rng (seed); const double bin = fs / N;
    // the clip's long-term colour, smoothed over a third of an octave
    std::vector<double> col ((size_t) N / 2 + 1, 1e-9);
    { std::vector<std::complex<float>> x ((size_t) N); int frames = 0;
      for (size_t s = 0; s + (size_t) N <= clip.size() && frames < 64; s += (size_t) N / 2, ++frames)
      { for (int i = 0; i < N; ++i) x[(size_t) i] = (clip.l[s + (size_t) i] + clip.r[s + (size_t) i]) * (float) (0.5 - 0.5 * std::cos (2 * kPi * i / N)); fft.run (x, false); for (int k = 0; k <= N / 2; ++k) col[(size_t) k] += std::norm (x[(size_t) k]); } }
    std::vector<double> cum (col.size() + 1, 0.0); for (size_t k = 0; k < col.size(); ++k) cum[k + 1] = cum[k] + col[k];
    std::vector<float> shape (col.size(), 0.0f);
    for (int k = 2; k < N / 2; ++k)
    {
        const int a = std::max (1, (int) (k * 0.89)), b = std::min (N / 2, (int) (k * 1.122) + 1); const double hz = k * bin;
        const double colour = std::pow ((cum[(size_t) b] - cum[(size_t) a]) / (b - a) + 1e-9, 0.25);
        double comb = 0; const double note = 69 + 12 * std::log2 (hz / 440.0) - sp.cents / 100.0;
        for (int p = 0; p < 12; ++p) if (sp.notes[(size_t) p] > 0) { double d = std::fmod (note - p, 12.0); if (d < 0) d += 12; if (d > 6) d -= 12; const double wd = std::max (sp.spread, 0.75 * bin / hz * 1.44) * 12; comb += sp.notes[(size_t) p] * std::exp (-0.5 * d * d / (wd * wd)); }
        shape[(size_t) k] = (float) (colour * (sp.floor + comb));
    }
    std::vector<float> win ((size_t) N); for (int i = 0; i < N; ++i) win[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2 * kPi * (i + 0.5) / N));
    Buf out (n); std::vector<std::complex<float>> xl ((size_t) N), xr ((size_t) N);
    for (long c = -(long) N; c < (long) n; c += hop)
    {
        pollCancel(); const double t = t0 + (c + N / 2) / fs; const float level = sp.amp (t); if (level < 1e-5f) continue; const double fc = sp.centre (t); double e = 0;
        for (int k = 1; k < N / 2; ++k)
        {
            const double o = std::log2 (k * bin / fc) / sp.widthOct; const float band = (float) std::exp (-0.5 * o * o), m = shape[(size_t) k] * band;
            const float ra = std::sqrt (-2.0f * std::log (rng.u() + 1e-9f)) * m, rb = std::sqrt (-2.0f * std::log (rng.u() + 1e-9f)) * m;
            xl[(size_t) k] = std::polar (ra, rng.u() * 6.2831853f); xr[(size_t) k] = 0.45f * xl[(size_t) k] + 0.89f * std::polar (rb, rng.u() * 6.2831853f);
            xl[(size_t) (N - k)] = std::conj (xl[(size_t) k]); xr[(size_t) (N - k)] = std::conj (xr[(size_t) k]); e += 2.0 * m * m;
        }
        xl[0] = xr[0] = xl[(size_t) N / 2] = xr[(size_t) N / 2] = 0; const float g = level * (float) (0.1 * N / std::sqrt (e + 1e-12));
        fft.run (xl, true); fft.run (xr, true);
        for (int i = 0; i < N; ++i) { const long j = c + i; if (j < 0 || j >= (long) n) continue; out.l[(size_t) j] += g * xl[(size_t) i].real() * win[(size_t) i]; out.r[(size_t) j] += g * xr[(size_t) i].real() * win[(size_t) i]; }
    }
    return out;
}

/** Dark, slowly moving 16-line reverb (feedback delay network). Returns the wet signal only. */
inline Buf reverb (const Buf& in, double fs, double t60, double dampHz, double predelay, uint64_t seed, double mod = 1.0)
{
    constexpr int M = 16; static const double ms[M] = { 31.3, 36.7, 41.9, 45.1, 49.7, 53.9, 58.3, 61.7, 66.1, 71.9, 77.3, 82.1, 88.7, 94.3, 101.9, 109.1 };
    Rng rng (seed); struct Line { std::vector<float> d; size_t w = 0; double len; float g; OnePole lp, hp; Wander wd; }; std::array<Line, M> ln;
    for (int i = 0; i < M; ++i)
    {
        auto& q = ln[(size_t) i]; q.len = ms[i] * 0.001 * fs * rng.range (0.97f, 1.03f); q.d.assign ((size_t) (q.len + 0.004 * fs + 8), 0.0f);
        q.g = (float) std::pow (10.0, -3.0 * q.len / fs / t60); q.lp.lp (dampHz * rng.range (0.85f, 1.15f), fs); q.hp.lp (45, fs); q.wd = Wander (rng.next(), rng.range (0.25f, 0.7f));
    }
    struct Ap { std::vector<float> d; size_t w = 0; float g; float run (float x) { const float z = d[w], y = z - g * x; d[w] = x + g * y; w = (w + 1) % d.size(); return y; } };
    std::array<std::array<Ap, 4>, 2> ap; static const double aps[4] = { 4.7, 7.3, 11.9, 17.1 };
    for (int c = 0; c < 2; ++c) for (int k = 0; k < 4; ++k) { ap[(size_t) c][(size_t) k].d.assign ((size_t) ((aps[k] + c * 0.61) * 0.001 * fs), 0.0f); ap[(size_t) c][(size_t) k].g = 0.62f; }
    const size_t n = in.size(), pd = (size_t) (predelay * fs); Buf out (n); std::array<double, M> off {}, doff {};
    for (size_t i = 0; i < n; ++i)
    {
        if (i % 8192 == 0) pollCancel();
        if (i % 64 == 0) for (int k = 0; k < M; ++k) { const double tgt = ln[(size_t) k].wd.at ((i + 64) / fs) * 0.0006 * fs * mod; if (i == 0) off[(size_t) k] = tgt; doff[(size_t) k] = (tgt - off[(size_t) k]) / 64; }
        float a = i >= pd ? in.l[i - pd] : 0, b = i >= pd ? in.r[i - pd] : 0;
        for (auto& q : ap[0]) a = q.run (a); for (auto& q : ap[1]) b = q.run (b);
        float y[M], sum = 0;
        for (int k = 0; k < M; ++k)
        {
            auto& q = ln[(size_t) k]; off[(size_t) k] += doff[(size_t) k]; double p = (double) q.w - q.len + off[(size_t) k]; while (p < 0) p += (double) q.d.size();
            const size_t i0 = (size_t) p % q.d.size(), i1 = (i0 + 1) % q.d.size(); const float f = (float) (p - std::floor (p));
            float v = q.d[i0] * (1 - f) + q.d[i1] * f; v = q.hp.high (q.lp.low (v)) * q.g; y[k] = v; sum += v;
        }
        sum *= 2.0f / M; float ol = 0, orr = 0;
        for (int k = 0; k < M; ++k)
        {
            auto& q = ln[(size_t) k]; q.d[q.w] = y[k] - sum + ((k & 1) ? b : a) * 0.35f; q.w = (q.w + 1) % q.d.size();
            const float sg = (k & 2) ? -1.0f : 1.0f; if (k & 1) orr += sg * y[k]; else ol += sg * y[k];
        }
        out.l[i] = ol * 0.5f; out.r[i] = orr * 0.5f;
    }
    return out;
}

/** Slow six-stage phaser with the two sides slightly apart. */
inline void phaser (Buf& b, double fs, double t0, double rate, double depth, double mix, uint64_t seed)
{
    Rng g (seed); const double ph0 = g.u(); Wander wd (seed + 5, rate * 0.6); float z[2][6] = {}, fb[2] = {};
    for (size_t i = 0; i < b.size(); ++i)
    {
        const double t = t0 + i / fs; static thread_local float co[2];
        if (i % 16 == 0) for (int c = 0; c < 2; ++c) { const double u = 0.5 + 0.5 * std::sin (2 * kPi * (rate * t + ph0 + c * 0.14)) * depth + 0.12 * wd.at (t); const double f = xlerp (210, 2600, clamp01 (u)); const double tn = std::tan (kPi * f / fs); co[c] = (float) ((tn - 1) / (tn + 1)); }
        for (int c = 0; c < 2; ++c)
        {
            float& s = c ? b.r[i] : b.l[i]; float x = s + 0.28f * fb[c];
            for (int k = 0; k < 6; ++k) { const float y = co[c] * x + z[c][k]; z[c][k] = x - co[c] * y; x = y; }
            fb[c] = x; s = (float) (s * (1 - 0.5 * mix) + x * 0.5 * mix);
        }
    }
}
} // namespace bnw
