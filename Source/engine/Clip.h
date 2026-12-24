// Texture Lab - more ways of playing the clip itself: its changing tone laid over another sound, and
// tuned strings that it sets ringing. All linear, so nothing here can alias.
#pragma once
#include "Dsp.h"
#include <array>

namespace bnw
{
/** The stretch of a clip worth playing, and how much each moment needs lifting to match its loudest, so a
    chord that has nearly died away can still be scanned. */
struct Reach
{
    double from = 0, to = 0.4; std::vector<float> lift; static constexpr double step = 0.02;
    Reach() = default;
    Reach (const Buf& c, double fs, double onset, double sustainEnd)
    {
        const double len = c.size() / fs; from = std::min (onset + 0.012, 0.5 * len); to = std::min (len - 0.005, std::max (onset + 0.4, std::min (sustainEnd - 0.05, onset + 2.6))); to = std::max (to, from + 0.05);
        const long w = (long) (0.04 * fs); std::vector<double> e; double top = 1e-9;
        for (double t = 0; t < len; t += step) { double s = 0; const long a = std::max (0L, (long) (t * fs) - w), b = std::min ((long) c.size(), (long) (t * fs) + w); for (long i = a; i < b; ++i) s += c.l[(size_t) i] * c.l[(size_t) i] + c.r[(size_t) i] * c.r[(size_t) i]; e.push_back (std::sqrt (s / std::max (1L, b - a))); if (t >= from && t <= to) top = std::max (top, e.back()); }
        for (double x : e) lift.push_back ((float) std::min (8.0, std::pow (top / std::max (x, top * 1e-3), 0.9)));
    }
    double at (double u) const { return from + (to - from) * clamp01 (u); }
    float gain (double t) const { if (lift.empty()) return 1; const double x = std::max (0.0, t / step); const size_t i = std::min (lift.size() - 1, (size_t) x), j = std::min (lift.size() - 1, i + 1); return (float) lerp (lift[i], lift[j], clamp01 (x - (double) i)); }
};

/** The clip's tone as a row of band levels, moment by moment: what a vocoder hears. */
struct Mouth
{
    static constexpr int bands = 26, shots = 72; using Shape = std::array<float, bands>; std::vector<Shape> g;
    static double hzOf (double b) { return 130.0 * std::pow (9500.0 / 130.0, b / (bands - 1)); }
    static double bandOf (double hz) { return (bands - 1) * std::log (hz / 130.0) / std::log (9500.0 / 130.0); }
    Mouth (const Buf& c, double fs, const Reach& where) : g ((size_t) shots)
    {
        const int N = fs > 60000 ? 8192 : 4096; Fft fft (N); std::vector<std::complex<float>> x ((size_t) N); Shape mean {}; mean.fill (1e-9f);
        for (int s = 0; s < shots; ++s)
        {
            const long at = (long) (where.at ((double) s / (shots - 1)) * fs) - N / 2; for (int i = 0; i < N; ++i) { const long j = at + i; x[(size_t) i] = j >= 0 && j < (long) c.size() ? (c.l[(size_t) j] + c.r[(size_t) j]) * (float) (0.5 - 0.5 * std::cos (2 * kPi * (i + 0.5) / N)) : 0.0f; }
            fft.run (x, false); Shape e {}, w {}; for (int k = 2; k < N / 2; ++k) { const double b = bandOf (k * fs / N); if (b < -1 || b > bands) continue; const int i0 = (int) std::floor (b); const float f = (float) (b - i0), p = std::norm (x[(size_t) k]); if (i0 >= 0 && i0 < bands) { e[(size_t) i0] += (1 - f) * p; w[(size_t) i0] += 1 - f; } if (i0 + 1 >= 0 && i0 + 1 < bands) { e[(size_t) i0 + 1] += f * p; w[(size_t) i0 + 1] += f; } }
            double sum = 1e-12; for (int b = 0; b < bands; ++b) { e[(size_t) b] = std::sqrt (e[(size_t) b] / std::max (w[(size_t) b], 1e-3f)); sum += e[(size_t) b] * e[(size_t) b]; } for (int b = 0; b < bands; ++b) { e[(size_t) b] = (float) (e[(size_t) b] / std::sqrt (sum / bands)); mean[(size_t) b] += e[(size_t) b] / shots; } g[(size_t) s] = e;
        }
        // half the clip's colour, and rather more of how it changes: that is what makes it speak
        for (auto& s : g) for (size_t b = 0; b < (size_t) bands; ++b) s[b] = std::pow (s[b] + 1e-4f, 0.55f) * std::pow (std::max (0.05f, s[b] / mean[b]), 1.5f);
    }
    /** u: how far through the clip; shift: bands up or down, like a mouth getting smaller or larger. */
    Shape at (double u, double shift) const
    {
        const double p = clamp01 (u) * (shots - 1); const size_t i = std::min ((size_t) (shots - 2), (size_t) p); const float f = (float) (p - (double) i); Shape o {};
        for (int b = 0; b < bands; ++b) { const double q = std::max (0.0, std::min (bands - 1.001, b - shift)); const size_t k = (size_t) q; const float v = (float) (q - (double) k); const auto rd = [&] (const Shape& s) { return s[k] * (1 - v) + s[k + 1] * v; }; o[(size_t) b] = rd (g[i]) * (1 - f) + rd (g[i + 1]) * f; } return o;
    }
};

/** Lays a moving band shape over a sound, keeping its loudness. */
inline Buf vocode (const Buf& in, double t0, double fs, const std::function<Mouth::Shape (double)>& shape)
{
    const int N = fs > 60000 ? 4096 : 2048, hop = N / 4; Fft fft (N); const size_t n = in.size(); Buf out (n); std::vector<float> win ((size_t) N), curve ((size_t) N / 2 + 1); for (int i = 0; i < N; ++i) win[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2 * kPi * (i + 0.5) / N));
    std::vector<int> i0 (curve.size()); std::vector<float> fr (curve.size()); for (size_t k = 1; k < curve.size(); ++k) { const double b = std::max (0.0, std::min (Mouth::bands - 1.001, Mouth::bandOf (k * fs / N))); i0[k] = (int) b; fr[k] = (float) (b - i0[k]); }
    std::vector<std::complex<float>> x ((size_t) N); double held = 1;
    for (long c = -(long) N + hop; c < (long) n; c += hop)
    {
        if ((c / hop) % 64 == 0) pollCancel(); const auto g = shape (t0 + (c + N / 2) / fs); for (size_t k = 1; k < curve.size(); ++k) { const float v = fr[k]; curve[k] = g[(size_t) i0[k]] * (1 - v) + g[(size_t) i0[k] + 1] * v; } curve[0] = 0;
        // both channels ride in one transform: the shape is the same for each
        for (int i = 0; i < N; ++i) { const long j = c + i; x[(size_t) i] = j >= 0 && j < (long) n ? std::complex<float> (in.l[(size_t) j], in.r[(size_t) j]) * win[(size_t) i] : std::complex<float> (0, 0); }
        fft.run (x, false); double a = 1e-12, b = 1e-12; for (int k = 0; k < N; ++k) { const float m = curve[(size_t) (k <= N / 2 ? k : N - k)]; a += std::norm (x[(size_t) k]); x[(size_t) k] *= m; b += std::norm (x[(size_t) k]); }
        const double want = std::pow (a / b, 0.45); held += (want - held) * (c < 0 ? 1.0 : 0.25); fft.run (x, true);
        for (int i = 0; i < N; ++i) { const long j = c + i; if (j < 0 || j >= (long) n) continue; const float w = win[(size_t) i] * (float) (held / 1.5); out.l[(size_t) j] += x[(size_t) i].real() * w; out.r[(size_t) j] += x[(size_t) i].imag() * w; }
    }
    return out;
}

/** One tuned string, bowed or knocked by whatever is fed to it. Rings at its note whatever goes in. */
inline std::vector<float> ringString (const std::vector<float>& in, double fs, double hz, double t60, double bright, double pick)
{
    OnePole lp; lp.lp (std::max (bright, 11 * hz), fs); const double w = 2 * kPi * hz / fs, r = 1 - lp.a, late = std::atan2 (r * std::sin (w), 1 - r * std::cos (w)) / w; const double d = fs / hz - late; const float g = (float) std::min (0.9998, std::pow (10.0, -3.0 / (hz * t60)));
    size_t size = 16; while ((double) size < d + 8) size <<= 1; std::vector<float> ring (size, 0.0f), out (in.size()); size_t at = 0; const size_t mask = size - 1, back = (size_t) (pick * fs / hz); const size_t di = (size_t) d; const float f = (float) (d - di); // reads d samples ago
    for (size_t i = 0; i < in.size(); ++i)
    {
        const float y0 = ring[(at - di + 1) & mask], y1 = ring[(at - di) & mask], y2 = ring[(at - di - 1) & mask], y3 = ring[(at - di - 2) & mask]; const float y = y1 + 0.5f * f * (y2 - y0 + f * (2 * y0 - 5 * y1 + 4 * y2 - y3 + f * (3 * (y1 - y2) + y3 - y0)));
        const float x = in[i] - (i >= back ? 0.85f * in[i - back] : 0.0f), v = x + g * lp.low (y); ring[at] = v; at = (at + 1) & mask; out[i] = v;
    }
    return out;
}

/** Evens out slow swells and sags, by a share (0 none, 1 all). */
inline void iron (Buf& b, double fs, double seconds, double share)
{
    const size_t n = b.size(); if (n == 0) return; std::vector<float> e (n); OnePole a; a.lp (1 / (2 * kPi * seconds), fs); double mean = 0; for (size_t i = 0; i < n; ++i) mean += b.l[i] * b.l[i] + b.r[i] * b.r[i]; mean /= n; if (mean < 1e-14) return;
    a.z = (float) mean; for (size_t i = 0; i < n; ++i) e[i] = a.low (b.l[i] * b.l[i] + b.r[i] * b.r[i]); a.z = e[n - 1]; for (size_t i = n; i-- > 0;) e[i] = a.low (e[i]); // there and back, so it doesn't lag
    b.shape ([&] (size_t i) { return (float) std::max (0.25, std::min (4.0, std::pow (mean / (e[i] + 1e-3 * mean), 0.5 * share))); });
}
} // namespace bnw
