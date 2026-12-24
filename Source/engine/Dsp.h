// Brave New Worlds - building blocks. Plain C++17, no framework, so the tools and the plugin share it.
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstdint>
#include <functional>
#include <vector>

namespace bnw
{
constexpr double kPi = 3.14159265358979323846;

/** A render can be abandoned part-way (a knob has moved on): the worker sets this flag and the engine
    throws at its next check. Tools that never set it are unaffected. */
struct Cancelled {};
inline const std::atomic<bool>*& cancelFlag() { static thread_local const std::atomic<bool>* f = nullptr; return f; }
inline void pollCancel() { if (auto* f = cancelFlag()) if (f->load (std::memory_order_relaxed)) throw Cancelled(); }

struct Buf
{
    std::vector<float> l, r;
    Buf() = default;
    explicit Buf (size_t n) : l (n, 0.0f), r (n, 0.0f) {}
    size_t size() const { return l.size(); }
    void add (const Buf& o, float g = 1.0f)
    {
        const size_t n = std::min (size(), o.size());
        for (size_t i = 0; i < n; ++i) { l[i] += g * o.l[i]; r[i] += g * o.r[i]; }
    }
    void gain (float g) { for (auto& x : l) x *= g; for (auto& x : r) x *= g; }
    void reverse() { std::reverse (l.begin(), l.end()); std::reverse (r.begin(), r.end()); }
    template <typename F> void shape (F f) { for (size_t i = 0; i < size(); ++i) { const float g = f (i); l[i] *= g; r[i] *= g; } }
};

inline float dbToGain (float db) { return std::pow (10.0f, db / 20.0f); }
inline double clamp01 (double x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
inline double smooth (double x) { x = clamp01 (x); return x * x * (3 - 2 * x); }
inline double lerp (double a, double b, double u) { return a + (b - a) * u; }
inline double xlerp (double a, double b, double u) { return a * std::pow (b / a, u); } // geometric, for frequencies
inline double midiHz (double m) { return 440.0 * std::pow (2.0, (m - 69.0) / 12.0); }
inline float fastTanh (float x)
{
    if (x > 3.0f) return 1.0f;
    if (x < -3.0f) return -1.0f;
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

struct Rng
{
    uint64_t s;
    explicit Rng (uint64_t seed) : s (seed * 0x9E3779B97F4A7C15ull + 0x1234567ull) { next(); next(); }
    uint64_t next() { s ^= s >> 12; s ^= s << 25; s ^= s >> 27; return s * 0x2545F4914F6CDD1Dull; }
    float u() { return (float) ((next() >> 40) * (1.0 / 16777216.0)); }
    float range (float a, float b) { return a + (b - a) * u(); }
    int pick (int n) { return (int) (next() % (uint64_t) n); }
};

/** Smooth random movement in -1..1: like a hand on a knob, never a regular LFO. */
struct Wander
{
    uint64_t seed; double rate;
    Wander (uint64_t sd = 1, double r = 0.2) : seed (sd), rate (r) {}
    double node (long k) const { Rng g (seed + (uint64_t) (k + 100000) * 7919ull); return g.u() * 2.0 - 1.0; }
    double at (double t) const
    {
        const double x = t * rate; const long k = (long) std::floor (x); const double f = x - k;
        const double a = node (k - 1), b = node (k), c = node (k + 1), d = node (k + 2);
        const double v = b + 0.5 * f * (c - a + f * (2 * a - 5 * b + 4 * c - d + f * (3 * (b - c) + d - a)));
        return std::max (-1.0, std::min (1.0, v));
    }
};

// ------------------------------------------------------------------------------------------- FFT
class Fft
{
public:
    explicit Fft (int size) : n (size), tw ((size_t) size / 2), rev ((size_t) size)
    {
        for (int i = 0; i < n / 2; ++i) tw[(size_t) i] = std::polar (1.0f, (float) (-2.0 * kPi * i / n));
        int bits = 0; while ((1 << bits) < n) ++bits;
        for (int i = 0; i < n; ++i) { int r = 0; for (int b = 0; b < bits; ++b) if (i & (1 << b)) r |= 1 << (bits - 1 - b); rev[(size_t) i] = r; }
    }
    void run (std::vector<std::complex<float>>& x, bool inverse) const
    {
        for (int i = 0; i < n; ++i) if (i < rev[(size_t) i]) std::swap (x[(size_t) i], x[(size_t) rev[(size_t) i]]);
        for (int len = 2; len <= n; len <<= 1)
        {
            const int half = len / 2, step = n / len;
            for (int i = 0; i < n; i += len)
                for (int k = 0; k < half; ++k)
                {
                    const auto w = inverse ? std::conj (tw[(size_t) (k * step)]) : tw[(size_t) (k * step)];
                    const auto a = x[(size_t) (i + k)];
                    const auto b0 = x[(size_t) (i + k + half)];
                    const std::complex<float> b (b0.real() * w.real() - b0.imag() * w.imag(), b0.real() * w.imag() + b0.imag() * w.real());
                    x[(size_t) (i + k)] = a + b; x[(size_t) (i + k + half)] = a - b;
                }
        }
        if (inverse) for (auto& v : x) v /= (float) n;
    }
    const int n;
private:
    std::vector<std::complex<float>> tw;
    std::vector<int> rev;
};

// --------------------------------------------------------------------------- 8x up / down sampling
constexpr int kOs = 8;

/** Kaiser-windowed low-pass for the 8x stages: flat to 0.417 fs, about 100 dB down from 0.583 fs. */
inline const std::vector<float>& osKernel()
{
    static const std::vector<float> h = []
    {
        const int N = 8 * 48 + 1; const double beta = 10.06, fc = 0.5 / kOs;
        auto i0 = [] (double x) { double s = 1, t = 1; for (int k = 1; k < 40; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; };
        std::vector<double> d ((size_t) N); double sum = 0;
        for (int i = 0; i < N; ++i)
        {
            const double x = i - (N - 1) / 2.0, r = 2.0 * i / (N - 1) - 1.0;
            const double sinc = std::abs (x) < 1e-12 ? 2 * fc : std::sin (2 * kPi * fc * x) / (kPi * x);
            d[(size_t) i] = sinc * i0 (beta * std::sqrt (std::max (0.0, 1 - r * r))) / i0 (beta); sum += d[(size_t) i];
        }
        std::vector<float> f ((size_t) N); for (int i = 0; i < N; ++i) f[(size_t) i] = (float) (d[(size_t) i] / sum);
        return f;
    }();
    return h;
}

/** Decimates a whole 8x signal; the filter's delay is removed, so timing stays exact. */
inline std::vector<float> decimate8 (const std::vector<float>& x)
{
    const auto& h = osKernel(); const int N = (int) h.size(), half = (N - 1) / 2, len = (int) x.size();
    std::vector<float> y (x.size() / kOs);
    for (size_t i = 0; i < y.size(); ++i)
    {
        const int c = (int) i * kOs, a = std::max (0, half - c), b = std::min (N, len - c + half);
        const float* xp = x.data() + (c - half); float s = 0;
        for (int k = a; k < b; ++k) s += h[(size_t) k] * xp[k];
        y[i] = s;
    }
    return y;
}

inline std::vector<float> interpolate8 (const std::vector<float>& x)
{
    const auto& h = osKernel(); const int N = (int) h.size(), half = (N - 1) / 2;
    std::vector<float> y (x.size() * kOs, 0.0f);
    for (int i = 0; i < (int) y.size(); ++i)
    {
        const int top = i + half; float s = 0;
        for (int k = top % kOs; k < N; k += kOs) { const int j = (top - k) / kOs; if (j >= 0 && j < (int) x.size()) s += h[(size_t) k] * x[(size_t) j]; }
        y[(size_t) i] = s * kOs;
    }
    return y;
}

/** Gentle, slightly asymmetric output stage, run at 8x. */
inline void saturate8 (Buf& b, float drive)
{
    for (auto* ch : { &b.l, &b.r })
    {
        // in chunks, so a long texture never needs an 8x copy of itself
        const size_t chunk = 16384, pad = 64; std::vector<float> out (ch->size());
        for (size_t s = 0; s < ch->size(); s += chunk)
        {
            pollCancel(); const size_t a = s > pad ? s - pad : 0, e = std::min (ch->size(), s + chunk + pad);
            auto up = interpolate8 (std::vector<float> (ch->begin() + (long) a, ch->begin() + (long) e));
            for (auto& v : up) { const float x = v * drive; v = (fastTanh (x + 0.06f) - fastTanh (0.06f)) / drive; }
            const auto dn = decimate8 (up);
            for (size_t i = s; i < std::min (ch->size(), s + chunk); ++i) out[i] = dn[i - a];
        }
        *ch = std::move (out);
    }
}

// ------------------------------------------------------------------------------------ small filters
struct OnePole
{
    float z = 0, a = 1;
    void lp (double hz, double fs) { a = (float) (1.0 - std::exp (-2.0 * kPi * hz / fs)); }
    float low (float x) { z += a * (x - z); return z; }
    float high (float x) { z += a * (x - z); return x - z; }
};

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    float run (float x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return (float) y; }
    void set (double B0, double B1, double B2, double A0, double A1, double A2) { b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0; }
    void highpass (double f, double q, double fs) { const double w = 2 * kPi * f / fs, c = std::cos (w), al = std::sin (w) / (2 * q); set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al); }
    void lowpass (double f, double q, double fs) { const double w = 2 * kPi * f / fs, c = std::cos (w), al = std::sin (w) / (2 * q); set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al); }
    void highShelf (double f, double db, double fs)
    {
        const double A = std::pow (10.0, db / 40), w = 2 * kPi * f / fs, c = std::cos (w), al = std::sin (w) / 2 * std::sqrt (2.0), r = 2 * std::sqrt (A) * al;
        set (A * ((A + 1) + (A - 1) * c + r), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - r), (A + 1) - (A - 1) * c + r, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - r);
    }
    void lowShelf (double f, double db, double fs)
    {
        const double A = std::pow (10.0, db / 40), w = 2 * kPi * f / fs, c = std::cos (w), al = std::sin (w) / 2 * std::sqrt (2.0), r = 2 * std::sqrt (A) * al;
        set (A * ((A + 1) - (A - 1) * c + r), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - r), (A + 1) + (A - 1) * c + r, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - r);
    }
};

// ----------------------------------------------------------------------------------------- loudness
/** BS.1770 K-weighted loudness per 400 ms window, 100 ms steps. */
inline std::vector<double> momentary (const Buf& b, double fs)
{
    std::vector<double> e (b.size(), 0.0);
    for (auto* ch : { &b.l, &b.r })
    {
        Biquad sh, hp; sh.highShelf (1681.97, 4.0, fs); hp.highpass (38.135, 0.5003, fs);
        for (size_t i = 0; i < ch->size(); ++i) { const double v = hp.run (sh.run ((*ch)[i])); e[i] += v * v; }
    }
    const size_t w = (size_t) (0.4 * fs), h = (size_t) (0.1 * fs); std::vector<double> out;
    if (b.size() < w) { double s = 0; for (double v : e) s += v; out.push_back (-0.691 + 10 * std::log10 (s / std::max<size_t> (1, b.size()) + 1e-12)); return out; }
    double s = 0; size_t i = 0; for (; i < w; ++i) s += e[i];
    out.push_back (-0.691 + 10 * std::log10 (std::max (0.0, s) / w + 1e-12));
    for (; i + h <= b.size();) { for (size_t k = 0; k < h; ++k, ++i) s += e[i] - e[i - w]; out.push_back (-0.691 + 10 * std::log10 (std::max (0.0, s) / w + 1e-12)); }
    return out;
}
inline double maxMomentary (const Buf& b, double fs) { double m = -120; for (double v : momentary (b, fs)) m = std::max (m, v); return m; }
inline double integrated (const Buf& b, double fs)
{
    const auto m = momentary (b, fs); double s = 0; int n = 0;
    for (double v : m) if (v > -70) { s += std::pow (10, v / 10); ++n; }
    if (! n) return -120; const double gate = 10 * std::log10 (s / n) - 10; s = 0; n = 0;
    for (double v : m) if (v > gate) { s += std::pow (10, v / 10); ++n; }
    return n ? 10 * std::log10 (s / n) : -120;
}
inline float peak (const Buf& b) { float p = 0; for (size_t i = 0; i < b.size(); ++i) p = std::max (p, std::max (std::fabs (b.l[i]), std::fabs (b.r[i]))); return p; }
/** Sets a layer's loudest 400 ms to a known level, so recipe balances mean the same for any clip. */
inline void normTo (Buf& b, double fs, double lufs) { const double m = maxMomentary (b, fs); if (m > -100) b.gain (dbToGain ((float) (lufs - m))); }
} // namespace bnw
