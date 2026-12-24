// Brave New Worlds - hears a clip: onset, tuning, notes and the chord's name.
#pragma once
#include "Dsp.h"
#include <array>
#include <string>

namespace bnw
{
struct ChordInfo
{
    std::array<float, 12> strength {}; // 0..1 per pitch class, C = 0
    std::array<bool, 12> on {};
    double cents = 0, onset = 0, sustainEnd = 1; // seconds
    int bass = 0; std::string name;
};

inline std::string nameChord (const std::array<bool, 12>& on, const std::array<float, 12>& st, int bass)
{
    static const char* nn[12] = { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    struct T { const char* suffix; std::vector<int> iv; };
    static const std::vector<T> tpl { { "", { 0, 4, 7 } }, { "m", { 0, 3, 7 } }, { "5", { 0, 7 } }, { "7", { 0, 4, 7, 10 } }, { "maj7", { 0, 4, 7, 11 } }, { "m7", { 0, 3, 7, 10 } },
        { "add9", { 0, 2, 4, 7 } }, { "m(add9)", { 0, 2, 3, 7 } }, { "9", { 0, 2, 4, 7, 10 } }, { "maj9", { 0, 2, 4, 7, 11 } }, { "m9", { 0, 2, 3, 7, 10 } }, { "sus4", { 0, 5, 7 } }, { "sus2", { 0, 2, 7 } },
        { "6", { 0, 4, 7, 9 } }, { "m6", { 0, 3, 7, 9 } }, { "7sus4", { 0, 5, 7, 10 } }, { "dim", { 0, 3, 6 } }, { "m7b5", { 0, 3, 6, 10 } }, { "dim7", { 0, 3, 6, 9 } }, { "aug", { 0, 4, 8 } }, { "m11", { 0, 2, 3, 5, 7, 10 } },
        { "maj7", { 0, 4, 11 } }, { "m7", { 0, 3, 10 } }, { "7", { 0, 4, 10 } }, { "", { 0, 4 } }, { "m", { 0, 3 } } };
    std::vector<int> pcs; for (int p = 0; p < 12; ++p) if (on[(size_t) p]) pcs.push_back (p);
    if (pcs.empty()) return "None"; if (pcs.size() == 1) return nn[pcs[0]];
    auto roots = pcs; std::sort (roots.begin(), roots.end(), [&] (int a, int b) { return st[(size_t) a] + (a == bass ? 1.0f : 0) > st[(size_t) b] + (b == bass ? 1.0f : 0); });
    for (int r : roots)
    {
        std::vector<int> iv; for (int p : pcs) iv.push_back ((p - r + 12) % 12); std::sort (iv.begin(), iv.end());
        for (auto& t : tpl) if (t.iv == iv) return std::string (nn[r]) + t.suffix + (r != bass && on[(size_t) bass] ? std::string ("/") + nn[bass] : "");
    }
    if (pcs.size() > 3) // nothing fits exactly: name it by its strongest notes
    { auto o = on; int weak = pcs[0]; for (int p : pcs) if (st[(size_t) p] < st[(size_t) weak]) weak = p; o[(size_t) weak] = false; return nameChord (o, st, bass); }
    return std::string (nn[bass]) + "?";
}

inline ChordInfo analyse (const Buf& clip, double fs)
{
    ChordInfo info; const size_t n = clip.size(); if (n < 2048) return info;
    // onset and usable sustain, from a 10 ms level curve
    const size_t h = (size_t) (0.01 * fs); std::vector<float> env; float top = 0;
    for (size_t i = 0; i + h <= n; i += h) { float s = 0; for (size_t k = i; k < i + h; ++k) s += clip.l[k] * clip.l[k] + clip.r[k] * clip.r[k]; env.push_back (std::sqrt (s / h)); top = std::max (top, env.back()); }
    size_t on = 0; while (on < env.size() && env[on] < 0.1f * top) ++on; size_t off = env.size(); while (off > on + 10 && env[off - 1] < 0.02f * top) --off;
    info.onset = on * 0.01; info.sustainEnd = std::max (info.onset + 0.25, off * 0.01);
    // average power spectrum of the sustain
    int N = 32768; while (N > 4096 && N > (info.sustainEnd - info.onset) * fs * 1.2) N /= 2; const int hop = N / 4; Fft fft (N); std::vector<std::complex<float>> x ((size_t) N); std::vector<double> P ((size_t) N / 2, 0.0);
    for (long s = (long) ((info.onset + 0.03) * fs); s < (long) (std::min (info.sustainEnd, info.onset + 4.0) * fs); s += hop)
    { double e = 1e-12; for (int i = 0; i < N; ++i) { const long j = s + i; const float v = j < (long) n ? clip.l[(size_t) j] + clip.r[(size_t) j] : 0; x[(size_t) i] = v * (float) (0.5 - 0.5 * std::cos (2 * kPi * i / N)); }
      fft.run (x, false); for (int k = 0; k < N / 2; ++k) e += std::norm (x[(size_t) k]); for (int k = 0; k < N / 2; ++k) P[(size_t) k] += std::norm (x[(size_t) k]) / std::sqrt (e); }
    // spectral peaks with interpolated frequency. Tuned on
    // a real two-minute acoustic take as well as on simulated chords
    struct Pk { double hz, a; }; std::vector<Pk> pk; double mx = 0; for (double v : P) mx = std::max (mx, v);
    // the noise under the strings (pick, fingers, wood): a running median over about two semitones either side
    auto under = [&] (int k) { const int w = std::max (40, (int) (k * 0.3)), a = std::max (1, k - w), b = std::min (N / 2 - 1, k + w), st = std::max (1, (b - a) / 60); std::vector<double> q; for (int i = a; i <= b; i += st) q.push_back (P[(size_t) i]); std::nth_element (q.begin(), q.begin() + (long) q.size() / 2, q.end()); return q[q.size() / 2]; };
    // loud partials may sit in a crowd, quiet ones must stand well clear of it
    auto stands = [&] (int k) { const double loud = 10 * std::log10 (P[(size_t) k] / mx + 1e-12); if (loud < -46) return false; const double clear = 10 * std::log10 (P[(size_t) k] / (under (k) + 1e-30)); return clear > 9 && loud + clear > -16; };
    for (int k = 3; k < N / 2 - 3; ++k)
    {
        const double hz0 = k * fs / N; if (hz0 < 60 || hz0 > 5000) continue;
        if (P[(size_t) k] > P[(size_t) k - 1] && P[(size_t) k] >= P[(size_t) k + 1] && stands (k))
        { const double a = std::log (P[(size_t) k - 1] + 1e-30), b = std::log (P[(size_t) k] + 1e-30), c = std::log (P[(size_t) k + 1] + 1e-30), d = 0.5 * (a - c) / (a - 2 * b + c); pk.push_back ({ (k + d) * fs / N, std::sqrt (P[(size_t) k]) }); }
    }
    // tuning: where the partials sit between the semitones
    double cx = 0, sx = 0; for (auto& p : pk) if (p.hz < 1500) { const double m = 69 + 12 * std::log2 (p.hz / 440), f = m - std::round (m), w = std::sqrt (p.a); cx += w * std::cos (2 * kPi * f); sx += w * std::sin (2 * kPi * f); }
    info.cents = 100 * std::atan2 (sx, cx) / (2 * kPi);
    // notes: explain the whole spectrum at once as a sum of plucked/bowed harmonic series (non-negative
    // factorisation with fixed templates), so an overtone is only a note if the lower notes can't account for it
    constexpr int perSemi = 3, lo = 36, span = (112 - lo) * perSemi; std::vector<double> V ((size_t) span, 0.0);
    for (auto& p : pk) { const double m = 69 + 12 * std::log2 (p.hz / 440) - info.cents / 100, x = (m - lo) * perSemi; for (int k = std::max (0, (int) x - 2); k <= std::min (span - 1, (int) x + 3); ++k) V[(size_t) k] = std::max (V[(size_t) k], std::pow (p.a, 0.6) * std::exp (-0.5 * (k - x) * (k - x) / 0.5)); }
    constexpr int mLo = 38, mHi = 86, kinds = 3; const int nt = (mHi - mLo + 1) * kinds; std::vector<std::vector<double>> W; static const double fall[kinds] = { 0.55, 0.72, 0.86 };
    for (int m = mLo; m <= mHi; ++m) for (double q : fall)
    { std::vector<double> w ((size_t) span, 0.0); double sum = 0; for (int hh = 1; hh <= 14; ++hh) { const double x = (m - lo + 12 * std::log2 ((double) hh)) * perSemi, a = std::pow (q, 0.6 * (hh - 1)); for (int k = std::max (0, (int) x - 2); k <= std::min (span - 1, (int) x + 3); ++k) w[(size_t) k] += a * std::exp (-0.5 * (k - x) * (k - x) / 0.5); } for (double v : w) sum += v; for (double& v : w) v /= sum; W.push_back (w); }
    std::vector<double> H ((size_t) nt, 1.0), Y ((size_t) span); double vs = 0; for (double v : V) vs += v; const double sparse = 0.04;
    for (int it = 0; it < 250; ++it)
    {
        std::fill (Y.begin(), Y.end(), vs * 1e-6 + 1e-12); for (int k = 0; k < nt; ++k) for (int f = 0; f < span; ++f) Y[(size_t) f] += H[(size_t) k] * W[(size_t) k][(size_t) f];
        for (int k = 0; k < nt; ++k) { double u = 0; for (int f = 0; f < span; ++f) u += W[(size_t) k][(size_t) f] * V[(size_t) f] / Y[(size_t) f]; H[(size_t) k] *= u / (1 + sparse); }
    }
    std::array<double, 12> chroma {}; int bassMidi = 200; double hm = 1e-12; std::vector<double> note ((size_t) (mHi - mLo + 1), 0.0); for (int m = mLo; m <= mHi; ++m) { for (int q = 0; q < kinds; ++q) note[(size_t) (m - mLo)] += H[(size_t) ((m - mLo) * kinds + q)]; hm = std::max (hm, note[(size_t) (m - mLo)]); }
    for (int m = mLo; m <= mHi; ++m) { const double a = note[(size_t) (m - mLo)]; if (a < 0.06 * hm) continue; chroma[(size_t) (m % 12)] += a; if (a > 0.25 * hm) bassMidi = std::min (bassMidi, m); }
    double cm = 1e-12; for (double v : chroma) cm = std::max (cm, v);
    for (size_t p = 0; p < 12; ++p) { info.strength[p] = (float) (chroma[p] / cm); info.on[p] = info.strength[p] > 0.24f; }
    info.bass = bassMidi < 200 ? bassMidi % 12 : 0;
    // a chord's third or fifth can ring much more quietly than its root, while a stray needs to be loud to count:
    // find the best triad, then keep its notes on a lower threshold than the extensions
    double bestTriad = 0; int br = -1, bt = 4; auto S = [&] (int p) { return (double) info.strength[(size_t) ((p % 12 + 12) % 12)]; };
    for (int r = 0; r < 12; ++r) for (int third : { 3, 4 }) { if (S (r) < 0.24 || S (r + third) < 0.09) continue; const double sc = 1.2 * S (r) + S (r + third) + 0.8 * S (r + 7) + (r == info.bass ? 0.35 : 0) + (third == 4 ? 0.02 : 0); if (sc > bestTriad) { bestTriad = sc; br = r; bt = third; } }
    if (br >= 0 && S (br + bt) < 0.22 && S (br + 5) > 1.6 * S (br + bt)) { info.on[(size_t) br] = info.on[(size_t) ((br + 5) % 12)] = true; if (S (br + 7) > 0.09) info.on[(size_t) ((br + 7) % 12)] = true; } // sus4
    else if (br >= 0) { info.on[(size_t) br] = info.on[(size_t) ((br + bt) % 12)] = true; if (S (br + 7) > 0.09) info.on[(size_t) ((br + 7) % 12)] = true; const int other = br + 7 - bt; if (S (other) < 0.45) info.on[(size_t) (other % 12)] = false; /* never both thirds unless both really sound */ } info.name = nameChord (info.on, info.strength, info.bass);
    return info;
}
} // namespace bnw
