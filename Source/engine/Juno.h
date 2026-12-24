// Texture Lab - the synth: one Juno-60 style voice per note, then the stereo BBD chorus.
//
// Per voice: saw + variable pulse + square sub from one oscillator, a 4-pole OTA low-pass with a
// saturating stage in every pole, and a VCA. All voices share one high-pass and one chorus, as the
// instrument did. The whole path runs at 8x the session rate and is decimated once at the end.
//
// Chorus figures: LFO I 0.513 Hz, II 0.863 Hz, triangle, delay sweeping 1.54 to 5.15 ms, the right
// channel's sweep inverted. (Published measurements of Juno-60 recordings; written from the numbers.)
#pragma once
#include "Dsp.h"

#include <memory>

namespace bnw
{
/** The clip turned into something playable: slices one cycle long, taken all the way from the attack to the
    tail, each reduced to its harmonics. Position 0 is the pick, 1 is the last of the ring. Playing the
    chord recording itself at several pitches would stack chords on chords; a cycle has only one pitch. */
struct WaveTable
{
    static constexpr int size = 2048, frames = 40, mips = 9; // mip m keeps 512 >> m harmonics
    std::vector<float> d; WaveTable() : d ((size_t) (size + 3) * frames * mips, 0.0f) {}
    float* at (int m, int f) { return d.data() + (size_t) ((m * frames + f) * (size + 3)) + 1; }
    const float* at (int m, int f) const { return d.data() + (size_t) ((m * frames + f) * (size + 3)) + 1; }
    static float cubic (const float* t, double ph) { const double x = ph * size; const int i = (int) x; const float f = (float) (x - i), a = t[i - 1], b = t[i], c = t[i + 1], e = t[i + 2]; return b + 0.5f * f * (c - a + f * (2 * a - 5 * b + 4 * c - e + f * (3 * (b - c) + e - a))); }
    float read (int m, float pos, double ph) const { const float p = std::max (0.0f, std::min (0.9999f, pos)) * (frames - 1); const int f = (int) p; const float u = p - f; return cubic (at (m, f), ph) * (1 - u) + cubic (at (m, f + 1), ph) * u; }
    static int mipFor (double hz) { int m = 0; while (m < mips - 1 && (512 >> m) * hz > 19000) ++m; return m; }

    static std::shared_ptr<WaveTable> fromClip (const Buf& clip, double fs, double rootHz, double from, double to)
    {
        auto w = std::make_shared<WaveTable>(); Fft fft (size); std::vector<std::complex<float>> z ((size_t) size); Rng g (11); std::vector<float> phase (513); for (auto& p : phase) p = g.u() * 6.2831853f; phase[1] = 0; // one fixed set of phases, so slices melt into each other
        const double period = fs / rootHz; const int len = (int) (3 * period); std::vector<std::vector<double>> mag ((size_t) frames, std::vector<double> (513, 0.0));
        for (int f = 0; f < frames; ++f)
        {
            const double u = (double) f / (frames - 1), c = (from + (to - from) * u * u) * fs; // more slices near the attack, where the tone moves fastest
            for (int h = 1; h <= 512; ++h)
            {
                const double om = 2 * kPi * h / period; if (om > 0.85 * kPi) break; double re = 0, im = 0; const double dr = std::cos (om), di = -std::sin (om); double pr = 1, pi = 0;
                for (int i = 0; i < len; ++i) { const long j = (long) c + i - len / 2; const double x = j >= 0 && j < (long) clip.size() ? (clip.l[(size_t) j] + clip.r[(size_t) j]) * (0.5 - 0.5 * std::cos (2 * kPi * (i + 0.5) / len)) : 0; re += x * pr; im += x * pi; const double q = pr * dr - pi * di; pi = pr * di + pi * dr; pr = q; }
                mag[(size_t) f][(size_t) h] = std::sqrt (re * re + im * im);
            }
        }
        for (int f = 0; f < frames; ++f)
        {
            std::vector<double> a (513, 0.0); double e = 1e-12; for (int h = 1; h <= 512; ++h) { a[(size_t) h] = 0.25 * mag[(size_t) std::max (0, f - 1)][(size_t) h] + 0.5 * mag[(size_t) f][(size_t) h] + 0.25 * mag[(size_t) std::min (frames - 1, f + 1)][(size_t) h]; }
            a[1] = std::max (a[1], 0.5 * std::max (a[2], a[3])); for (double v : a) e += v * v; // always a clear fundamental
            for (int m = 0; m < mips; ++m)
            {
                std::fill (z.begin(), z.end(), std::complex<float> (0, 0)); const int top = 512 >> m; for (int h = 1; h <= top; ++h) { const float soft = h > 0.75 * top ? (float) (1 - (h - 0.75 * top) / (0.25 * top + 1)) : 1.0f; z[(size_t) h] = std::polar ((float) (a[(size_t) h] / std::sqrt (e)) * soft * size * 0.6f, phase[(size_t) h]); }
                fft.run (z, true); float* o = w->at (m, f); for (int i = 0; i < size; ++i) o[i] = z[(size_t) i].real(); o[-1] = o[size - 1]; o[size] = o[0]; o[size + 1] = o[1];
            }
        }
        return w;
    }
};

struct NoteCtl { double hz = 220; float amp = 0; float cut = 800; float pw = 0.5f; const WaveTable* wt = nullptr; const WaveTable* next = nullptr; float pos = 0, blend = 0; float warp = 0; }; // blend: how far wt has melted into next; warp: see VoiceSpec::Warp

struct VoiceSpec
{
    std::function<NoteCtl (double)> ctl; // time in seconds -> what the voice is doing
    float saw = 1, pulse = 0, sub = 0.3f, res = 0.1f, table = 0;
    uint64_t seed = 1;
    /** sync: the clip's cycle runs `warp` times faster but is pulled back to its start at every cycle of the note,
        with a short melt instead of a snap, so there's the sound of sync without its hard edge.
        bend: the clip's lowest harmonics push its own phase back and forth by `warp` of a cycle, `ratio` times a cycle. */
    enum Warp { none, sync, bend } warping = none; double ratio = 1;
};

struct JunoSetup { int chorus = 1; double hpf = 70; float hiss = 1.0f; float drive = 1.0f; };

/** Smooths a waveform edge with an integrated cubic B-spline, two samples each side. At 8x, whatever
    folds back into the audible band is pushed below -100 dB. */
inline float polyBlep (double p, double dt)
{
    double d; if (p < 2 * dt) d = p / dt; else if (p > 1.0 - 2 * dt) d = (p - 1.0) / dt; else return 0.0f;
    const double u = 2 - std::fabs (d), u2 = u * u; // 0 at the far end, 2 at the edge
    const double area = u < 1 ? u2 * u2 / 24 : (-0.75 * u2 * u2 + 4 * u2 * u - 6 * u2 + 4 * u - 1) / 6;
    return (float) (d < 0 ? 2 * area : -2 * area);
}

inline Buf renderJuno (const std::vector<VoiceSpec>& voices, double t0, size_t n, double fs, const JunoSetup& su, uint64_t seed)
{
    const double fs8 = fs * kOs; const int ctlLen = 32;               // controls every 32 session samples
    Buf out (n);
    // chunked: 8x buffers stay small however long the texture is
    const size_t chunk = 8192, pad = 64;
    struct State { double ph, subPh, modPh = 0; float s[4] { 0, 0, 0, 0 }; float last = 0; Biquad in1, in2; };
    std::vector<State> st; for (auto& v : voices) { Rng g (v.seed); State s; s.in1.lowpass (24000, 0.541, fs8); s.in2.lowpass (24000, 1.307, fs8); s.ph = g.u(); s.subPh = g.u() < 0.5f ? s.ph * 0.5 : s.ph * 0.5 + 0.5; st.push_back (s); }
    const size_t dl = 1u << 12; std::vector<float> delay (dl, 0.0f); size_t w = 0; // 4096 samples at 8x covers the longest sweep
    while ((double) delay.size() < 0.0062 * fs8) delay.resize (delay.size() * 2, 0.0f);
    const size_t mask = delay.size() - 1;
    const double lfoHz = su.chorus == 2 ? 0.863 : 0.513; Rng g (seed); double lfo = g.u();
    OnePole hp; hp.lp (su.hpf, fs8); Biquad pre, postL, postR, hissL, hissR; pre.lowpass (9800, 0.62, fs8); postL.lowpass (9000, 0.62, fs8); postR.lowpass (9000, 0.62, fs8);
    hissL.lowpass (6500, 0.6, fs8); hissR.lowpass (6500, 0.6, fs8);
    // 8x stream with overlap for the decimator
    std::vector<float> mono, L, R, keepL (2 * pad * kOs, 0.0f), keepR (2 * pad * kOs, 0.0f);
    size_t written = 0; size_t rendered = 0;
    while (written < n)
    {
        pollCancel(); const size_t m = chunk; mono.assign (m * kOs, 0.0f);
        const double tc = t0 + rendered / fs;
        for (size_t vi = 0; vi < voices.size(); ++vi)
        {
            const auto& v = voices[vi]; auto& s = st[vi];
            NoteCtl a = v.ctl (tc);
            for (size_t c = 0; c < m; c += ctlLen)
            {
                const NoteCtl b = v.ctl (tc + (c + ctlLen) / fs);
                if (a.amp < 1e-5f && b.amp < 1e-5f) { a = b; for (auto& z : s.s) z *= 0.5f; continue; }
                const int len = ctlLen * kOs; const float inv = 1.0f / len;
                double dt = a.hz / fs8; const double dt1 = b.hz / fs8, ddt = (dt1 - dt) * inv;
                float amp = a.amp; const float damp = (b.amp - a.amp) * inv;
                // four poles in a row are already 12 dB down at the pole frequency, so it sits above the named cutoff
                const float g0 = 1.0f - std::exp ((float) (-2 * kPi * std::min (1.45f * a.cut, 18000.0f) / fs8)), g1 = 1.0f - std::exp ((float) (-2 * kPi * std::min (1.45f * b.cut, 18000.0f) / fs8));
                float gg = g0; const float dgg = (g1 - g0) * inv; float pw = a.pw; const float dpw = (b.pw - a.pw) * inv;
                const NoteCtl& tb = a.next ? a : b; const WaveTable* wa = tb.wt; const WaveTable* wb = tb.next; float mixw = a.next ? a.blend : 0; const float dmix = ((b.next ? b.blend : a.next ? 1.0f : 0.0f) - mixw) * inv; const int ma = WaveTable::mipFor (std::max (a.hz, b.hz)); float pos = a.pos; const float dpos = (b.pos - a.pos) * inv; float warp = a.warp; const float dwarp = (b.warp - a.warp) * inv; const int ms = v.warping == VoiceSpec::sync ? WaveTable::mipFor (std::max (a.hz, b.hz) * std::max (1.0f, std::max (a.warp, b.warp))) : std::max (ma, 6); float* o = mono.data() + c * kOs; const float fb = v.res * 4.0f;
                for (int i = 0; i < len; ++i)
                {
                    float x = 0;
                    if (v.saw > 0) x += v.saw * ((float) (2 * s.ph - 1) - polyBlep (s.ph, dt));
                    if (v.pulse > 0)
                    {
                        double p2 = s.ph + 1.0 - pw; if (p2 >= 1) p2 -= 1;
                        x += v.pulse * ((s.ph < pw ? 1.0f : -1.0f) + polyBlep (s.ph, dt) - polyBlep (p2, dt) - (2 * pw - 1));
                    }
                    if (v.sub > 0)
                    {
                        double p2 = s.subPh + 0.5; if (p2 >= 1) p2 -= 1;
                        x += v.sub * ((s.subPh < 0.5 ? 1.0f : -1.0f) + polyBlep (s.subPh, dt * 0.5) - polyBlep (p2, dt * 0.5));
                    }
                    if (v.warping != VoiceSpec::none && wa != nullptr)
                    {
                        const auto rd = [&] (int m, double p) { p -= std::floor (p); const float t = wa->read (m, pos, p); return wb != nullptr ? t * (1 - mixw) + wb->read (m, pos, p) * mixw : t; }; float t;
                        if (v.warping == VoiceSpec::sync) { t = rd (ms, s.ph * warp); const double join = s.ph - 0.86; if (join > 0) { const float f = (float) smooth (join / 0.14); t = t * (1 - f) + rd (ms, (s.ph - 1) * warp) * f; } }
                        else { t = rd (ms, s.ph + warp * rd (7, s.modPh)); s.modPh += dt * v.ratio; s.modPh -= std::floor (s.modPh); }
                        x += v.table * 1.6f * t; pos += dpos; warp += dwarp; if (wb != nullptr) mixw += dmix;
                    }
                    else if (v.table > 0 && wa != nullptr) { float t = wa->read (ma, pos, s.ph); if (wb != nullptr) { t = t * (1 - mixw) + wb->read (ma, pos, s.ph) * mixw; mixw += dmix; } x += v.table * 1.6f * t; pos += dpos; }
                    // nothing above hearing reaches the saturating stages, or they would fold it back down
                    x = s.in2.run (s.in1.run (x));
                    // OTA ladder; the half-sample average keeps the resonance in tune
                    const float back = 0.5f * (s.s[3] + s.last); s.last = s.s[3];
                    float in = 0.55f * x * su.drive - fb * (back - 0.35f * 0.55f * x);
                    float y0 = fastTanh (in), y1 = fastTanh (s.s[0]), y2 = fastTanh (s.s[1]), y3 = fastTanh (s.s[2]), y4 = fastTanh (s.s[3]);
                    s.s[0] += gg * (y0 - y1); s.s[1] += gg * (y1 - y2); s.s[2] += gg * (y2 - y3); s.s[3] += gg * (y3 - y4);
                    o[i] += s.s[3] * amp;
                    s.ph += dt; if (s.ph >= 1) s.ph -= 1; s.subPh += dt * 0.5; if (s.subPh >= 1) s.subPh -= 1;
                    dt += ddt; amp += damp; gg += dgg; pw += dpw;
                }
                a = b;
            }
        }
        L.assign (keepL.begin(), keepL.end()); R.assign (keepR.begin(), keepR.end()); L.resize (keepL.size() + m * kOs); R.resize (L.size());
        const float hiss = 0.00055f * su.hiss * (su.chorus > 0 ? 1.0f : 0.0f);
        for (size_t i = 0; i < m * kOs; ++i)
        {
            const float dry = hp.high (mono[i]); float a = dry, b = dry;
            if (su.chorus > 0)
            {
                delay[w] = fastTanh (pre.run (dry) * 0.8f) * 1.25f;
                const double tri = lfo < 0.5 ? 4 * lfo - 1 : 3 - 4 * lfo; lfo += lfoHz / fs8; if (lfo >= 1) lfo -= 1;
                auto tap = [&] (double tr) { const double d = (0.00154 + 0.00361 * 0.5 * (tr + 1)) * fs8; const size_t di = (size_t) d; const float f = (float) (d - di);
                                             return delay[(w - di) & mask] * (1 - f) + delay[(w - di - 1) & mask] * f; };
                a += 0.83f * postL.run (tap (tri)) + hissL.run (g.range (-1, 1)) * hiss * 8;
                b += 0.83f * postR.run (tap (-tri)) + hissR.run (g.range (-1, 1)) * hiss * 8;
                w = (w + 1) & mask;
            }
            L[keepL.size() + i] = a; R[keepR.size() + i] = b;
        }
        const auto dL = decimate8 (L), dR = decimate8 (R);
        // the first `pad` samples lack left context and the last `pad` lack right context: both come from the neighbour chunk
        const size_t first = rendered == 0 ? 2 * pad : pad, last = dL.size() - pad;
        for (size_t i = first; i < last && written < n; ++i, ++written) { out.l[written] = dL[i]; out.r[written] = dR[i]; }
        std::copy (L.end() - (long) keepL.size(), L.end(), keepL.begin()); std::copy (R.end() - (long) keepR.size(), R.end(), keepR.begin());
        rendered += m;
    }
    return out;
}
} // namespace bnw
