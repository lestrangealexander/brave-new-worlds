// Brave New Worlds - the effects after a card. Everything here is linear except DRIVE, which runs at 8x.
#include "Fx.h"
#include <array>

namespace bnw
{
namespace
{
constexpr int kStep = 16;                         // samples between knob updates; gains ramp in between
constexpr double kLpTop = 18000, kLpLow = 150, kHpLow = 20, kHpTop = 5000;

struct Glide { float v = 0, step = 0; void aim (float to, float k, int n) { const float next = std::fabs (to - v) < 1e-5f ? to : v + (to - v) * k; step = (next - v) / (float) n; end = next; } float next() { return v += step; } void land() { v = end; } float end = 0; };

/** A ring that can always be read as one straight run. */
template <int N> struct Tape { std::array<float, 2 * N> d {}; int w = 0; void put (float x) { d[(size_t) w] = d[(size_t) (w + N)] = x; w = (w + 1) % N; } const float* last (int n) const { return d.data() + w + N - n; } };

struct Ring
{
    std::vector<float> d; size_t w = 0, mask = 0, age = 0;
    void size (size_t n) { size_t p = 1; while (p < n + 8) p <<= 1; d.assign (p, 0.0f); mask = p - 1; w = age = 0; }
    void forget() { age = 0; }           // empty at once: seconds of echo are too much to wipe on the audio thread
    void put (float x) { d[w] = x; w = (w + 1) & mask; ++age; }
    /** `back` samples ago (2 or more), between samples by a four-point curve. */
    float at (double back) const
    {
        if (back + 3 > (double) age) return 0;
        const double p = (double) w - 1 - back + (double) d.size(); const auto i = (size_t) p; const float f = (float) (p - (double) i), a = d[(i - 1) & mask], b = d[i & mask], c = d[(i + 1) & mask], e = d[(i + 2) & mask];
        return b + 0.5f * f * (c - a + f * (2 * a - 5 * b + 4 * c - e + f * (3 * (b - c) + e - a)));
    }
};

float hop (float amount) { return 0.35f + 0.45f * amount; }          // DELAY: what each repeat keeps of the last
double t60For (float amount) { return xlerp (1.5, 9.0, amount); }    // REVERB: decay

/** How loud a driven signal comes out, so DRIVE changes the tone and not the level. */
const std::array<float, 65>& driveLevel()
{
    static const auto t = [] { std::array<float, 65> a {}; for (int i = 0; i < 65; ++i) { const double g = std::pow (10.0, 24.0 * i / 64 / 20), s = 0.13; double m = 0, e = 0, w = 0; for (double x = -4; x <= 4; x += 0.02) { const double p = std::exp (-0.5 * x * x), y = fastTanh ((float) (g * s * x) + 0.12f); m += p * y; e += p * y * y; w += p; } a[(size_t) i] = (float) (s / std::sqrt (e / w - m * m / w / w)); } return a; }();
    return t;
}
} // namespace

double filterHz (float k) { return k < 0 ? xlerp (kLpTop, kLpLow, -k) : xlerp (kHpLow, kHpTop, k); }
float filterKnob (double hz, bool high) { const double u = high ? std::log (hz / kHpLow) / std::log (kHpTop / kHpLow) : std::log (hz / kLpTop) / std::log (kLpLow / kLpTop); return (float) (high ? clamp01 (u) : -clamp01 (u)); }

struct Fx::Impl
{
    double fs = 48000, time = 0; bool fresh = true;
    Glide drive, filter, phase, chorus, delay, reverb;

    // drive
    std::array<Tape<64>, 2> in; std::array<Tape<512>, 2> up; std::array<std::array<float, 49>, kOs> poly {}; std::vector<float> kernel; std::array<OnePole, 2> warm, dc;
    // filter: two state-variable stages, which stay well behaved while the corner moves
    double ic[2][2][2] = {}, fg = 0, a1[2] = {}, a2[2] = {}, a3[2] = {}, res[2] = { 1 / 0.54, 1 / 1.6 };
    // phaser
    float z[2][6] = {}, fb[2] = {}, co[2] = {}; double lfoP = 0;
    // chorus: the Juno's, with its two speeds
    std::array<Ring, 2> bbd; std::array<OnePole, 2> pre, post, post2; double lfoC = 0;
    // delay: ping-pong, each repeat a little darker; TIME glides like a tape machine changing speed
    std::array<Ring, 2> echo; std::array<OnePole, 2> dark, dark2, thin; double span = 0;
    // reverb: sixteen slowly wandering lines
    static constexpr int M = 16;
    struct Line { std::vector<float> d; size_t w = 0; double len = 1; float g = 0; OnePole lp, hp; Wander wd; double off = 0, step = 0; };
    struct Ap { std::vector<float> d; size_t w = 0; float run (float x) { const float o = d[w], y = o - 0.62f * x; d[w] = x + 0.62f * y; if (++w == d.size()) w = 0; return y; } };
    std::array<Line, M> line; std::array<std::array<Ap, 4>, 2> ap; std::array<Ring, 2> ahead; double t60 = 0;

    void prepare (double rate)
    {
        fs = rate; kernel = osKernel(); for (int p = 0; p < kOs; ++p) for (int k = 0; k < 49; ++k) { const int i = p + kOs * (48 - k); poly[(size_t) p][(size_t) k] = i < (int) kernel.size() ? kernel[(size_t) i] * kOs : 0.0f; }
        for (auto& b : bbd) b.size ((size_t) (0.0056 * fs)); for (auto& e : echo) e.size ((size_t) (4.05 * fs)); for (auto& a : ahead) a.size ((size_t) (0.05 * fs));
        Rng rng (1977); static const double ms[M] = { 31.3, 36.7, 41.9, 45.1, 49.7, 53.9, 58.3, 61.7, 66.1, 71.9, 77.3, 82.1, 88.7, 94.3, 101.9, 109.1 };
        for (int i = 0; i < M; ++i) { auto& q = line[(size_t) i]; q.len = ms[i] * 0.001 * fs * rng.range (0.97f, 1.03f); q.d.assign ((size_t) (q.len + 0.004 * fs + 8), 0.0f); q.lp.lp (5200 * rng.range (0.85f, 1.15f), fs); q.hp.lp (60, fs); q.wd = Wander (rng.next(), rng.range (0.25f, 0.7f)); }
        static const double aps[4] = { 4.7, 7.3, 11.9, 17.1 }; for (int c = 0; c < 2; ++c) for (int k = 0; k < 4; ++k) ap[(size_t) c][(size_t) k].d.assign ((size_t) ((aps[k] + c * 0.61) * 0.001 * fs), 0.0f);
        for (int c = 0; c < 2; ++c) { const auto i = (size_t) c; pre[i].lp (11000, fs); post[i].lp (11000, fs); post2[i].lp (12000, fs); dark[i].lp (5600, fs); dark2[i].lp (7500, fs); thin[i].lp (140, fs); dc[i].lp (8, fs); }
        reset();
    }
    void reset()
    {
        fresh = true; time = 0; lfoP = lfoC = 0; for (auto& t : in) t = {}; for (auto& t : up) t = {}; std::fill (&ic[0][0][0], &ic[0][0][0] + 8, 0.0); std::fill (&z[0][0], &z[0][0] + 12, 0.0f); fb[0] = fb[1] = 0;
        for (auto* s : { &warm, &dc, &pre, &post, &post2, &dark, &dark2, &thin }) for (auto& o : *s) o.z = 0;
        for (auto* s : { &bbd, &echo, &ahead }) for (auto& k : *s) k.forget(); for (auto& q : line) { std::fill (q.d.begin(), q.d.end(), 0.0f); q.lp.z = q.hp.z = 0; q.w = 0; } for (auto& s : ap) for (auto& a : s) { std::fill (a.d.begin(), a.d.end(), 0.0f); a.w = 0; }
    }

    void run (float* l, float* r, int n, const FxSettings& s)
    {
        const float k = fresh ? 1.0f : (float) (1 - std::exp (-n / (0.018 * fs)));
        const auto c01 = [] (float x) { return (float) clamp01 (x); }; drive.aim (c01 (s.drive), k, n); phase.aim (c01 (s.phaser), k, n); chorus.aim (c01 (s.chorus), k, n); delay.aim (c01 (s.delay), k, n); reverb.aim (c01 (s.reverb), k, n); filter.aim (std::clamp (s.filter, -1.0f, 1.0f), k, n);
        if (fresh) for (auto* g : { &drive, &filter, &phase, &chorus, &delay, &reverb }) { g->v = g->end; g->step = 0; }
        runDrive (l, r, n); runFilter (l, r, n); runPhaser (l, r, n); runChorus (l, r, n); runDelay (l, r, n, s.delaySeconds); runReverb (l, r, n);
        for (auto* g : { &drive, &filter, &phase, &chorus, &delay, &reverb }) g->land(); fresh = false; time += n / fs;
    }

    void runDrive (float* l, float* r, int n)
    {
        const bool on = drive.v > 0 || drive.end > 0; const float at = drive.end * 64; const int i0 = std::min (63, (int) at); const float comp = (float) lerp (driveLevel()[(size_t) i0], driveLevel()[(size_t) i0 + 1], at - i0), bias = fastTanh (0.12f); if (on) for (auto& w : warm) w.lp (xlerp (17000, 7500, drive.end), fs);
        for (int i = 0; i < n; ++i)
        {
            const float d = drive.next(), g = on ? std::pow (10.0f, 1.2f * d) : 1.0f, mix = (float) smooth (d / 0.08);
            for (int c = 0; c < 2; ++c)
            {
                const auto k = (size_t) c; float& s = c ? r[i] : l[i]; in[k].put (s); const float* x = in[k].last (49); const float dry = x[0];
                if (! on) { s = dry; continue; }
                // the decimator's newest point is the first of the eight, so its delay is a whole number of samples
                for (int p = 0; p < kOs; ++p) { float v = 0; for (int q = 0; q < 49; ++q) v += poly[(size_t) p][(size_t) q] * x[q]; up[k].put (fastTanh (g * v + 0.12f) - bias); }
                const float* u = up[k].last (385 + 7); float y = 0; for (int q = 0; q < 385; ++q) y += kernel[(size_t) q] * u[q];
                y = dc[k].high (warm[k].low (y)) * comp; s = dry + mix * (y - dry);
            }
        }
    }
    void runFilter (float* l, float* r, int n)
    {
        const bool high = filter.end > 0 || (filter.end == 0 && filter.v > 0); const double hz = std::min (filterHz (filter.end), 0.45 * fs), g = std::tan (kPi * hz / fs); for (int q = 0; q < 2; ++q) { a1[q] = 1 / (1 + g * (g + res[q])); a2[q] = g * a1[q]; a3[q] = g * a2[q]; }
        for (int i = 0; i < n; ++i)
        {
            const float mix = (float) smooth (std::fabs (filter.next()) / 0.05);
            for (int c = 0; c < 2; ++c)
            {
                float& s = c ? r[i] : l[i]; double x = s; for (int q = 0; q < 2; ++q) { auto& m = ic[c][q]; const double v3 = x - m[1], v1 = a1[q] * m[0] + a2[q] * v3, v2 = m[1] + a2[q] * m[0] + a3[q] * v3; m[0] = 2 * v1 - m[0]; m[1] = 2 * v2 - m[1]; x = high ? x - res[q] * v1 - v2 : v2; } if (mix > 0) s += mix * ((float) x - s);
            }
        }
    }
    void runPhaser (float* l, float* r, int n)
    {
        lfoP += 0.17 * n / fs; if (lfoP >= 1) lfoP -= 1; const float back = 0.15f + 0.45f * phase.end;
        for (int c = 0; c < 2; ++c) { const double u = 0.5 - 0.5 * std::cos (2 * kPi * (lfoP + c * 0.16)), t = std::tan (kPi * xlerp (190, 3000, u) / fs); co[c] = (float) ((t - 1) / (t + 1)); }
        for (int i = 0; i < n; ++i)
        {
            const float w = 0.5f * (float) smooth (phase.next() * 1.6);
            for (int c = 0; c < 2; ++c) { float& s = c ? r[i] : l[i]; float x = s + back * fb[c]; for (int q = 0; q < 6; ++q) { const float y = co[c] * x + z[c][q]; z[c][q] = x - co[c] * y; x = y; } fb[c] = x; if (w > 0) s = (s * (1 - w) + x * w) * (1 + 0.83f * w); }
        }
    }
    void runChorus (float* l, float* r, int n)
    {
        const double rate = lerp (0.513, 0.863, smooth (2 * chorus.end - 1)) / fs;
        for (int i = 0; i < n; ++i)
        {
            const float w = 0.83f * (float) smooth (chorus.next() * 1.8), tidy = w > 0 ? 1 / std::sqrt (1 + w * w) : 1.0f; const double tri = lfoC < 0.5 ? 4 * lfoC - 1 : 3 - 4 * lfoC; lfoC += rate; if (lfoC >= 1) lfoC -= 1;
            for (int c = 0; c < 2; ++c) { const auto k = (size_t) c; float& s = c ? r[i] : l[i]; bbd[k].put (pre[k].low (s)); const float y = post2[k].low (post[k].low (bbd[k].at ((0.00154 + 0.001805 * ((c ? -tri : tri) + 1)) * fs))); if (w > 0) s = (s + w * y) * tidy; }
        }
    }
    void runDelay (float* l, float* r, int n, double seconds)
    {
        while (seconds > 4.0) seconds *= 0.5; const double want = std::max (0.02, seconds) * fs; if (fresh) span = want; const double ease = 1 / (0.09 * fs); const float keep = hop (delay.end);
        for (int i = 0; i < n; ++i)
        {
            span += std::clamp ((want - span) * ease, -0.5, 0.5); const float w = 0.85f * (float) smooth (0.18 + 0.82 * delay.next()) * (float) clamp01 (delay.v * 12); const double t = time + i / fs, wow = (0.00016 * std::sin (2 * kPi * 0.43 * t) + 0.00003 * std::sin (2 * kPi * 2.9 * t)) * fs;
            const float a = echo[0].at (span + wow), b = echo[1].at (span - wow); const auto soft = [&] (size_t c, float x) { return thin[c].high (dark2[c].low (dark[c].low (x))); };
            echo[0].put (0.6f * (l[i] + r[i]) + keep * soft (0, b)); echo[1].put (keep * soft (1, a)); if (w > 0) { l[i] += w * (a + 0.22f * b); r[i] += w * (b + 0.22f * a); }
        }
    }
    void runReverb (float* l, float* r, int n)
    {
        const double want = t60For (reverb.end); if (std::fabs (want - t60) > 0.002 * want) { t60 = want; for (auto& q : line) q.g = (float) std::pow (10.0, -3.0 * q.len / fs / t60); }
        for (auto& q : line) { const double to = q.wd.at (time + n / fs) * 0.0006 * fs; if (fresh) q.off = to; q.step = (to - q.off) / n; } const double gap = (0.010 + 0.022 * reverb.end) * fs, level = 1.55 / std::sqrt (t60 / 2);
        for (int i = 0; i < n; ++i)
        {
            const float amount = reverb.next(), w = (float) (level * std::pow (amount, 1.15)), dry = 1.0f - 0.4f * (float) smooth (2 * amount - 1); ahead[0].put (l[i]); ahead[1].put (r[i]); float a = ahead[0].at (gap), b = ahead[1].at (gap); for (auto& q : ap[0]) a = q.run (a); for (auto& q : ap[1]) b = q.run (b);
            float y[M], sum = 0; for (int k = 0; k < M; ++k) { auto& q = line[(size_t) k]; q.off += q.step; double p = (double) q.w - q.len + q.off; if (p < 0) p += (double) q.d.size(); const auto i0 = (size_t) p; const size_t i1 = i0 + 1 == q.d.size() ? 0 : i0 + 1; const float f = (float) (p - (double) i0); const float v = q.hp.high (q.lp.low (q.d[i0] * (1 - f) + q.d[i1] * f)) * q.g; y[k] = v; sum += v; }
            sum *= 2.0f / M; float ol = 0, orr = 0; for (int k = 0; k < M; ++k) { auto& q = line[(size_t) k]; q.d[q.w] = y[k] - sum + ((k & 1) ? b : a) * 0.35f; if (++q.w == q.d.size()) q.w = 0; const float sg = (k & 2) ? -1.0f : 1.0f; if (k & 1) orr += sg * y[k]; else ol += sg * y[k]; }
            if (amount > 0) { l[i] = dry * l[i] + w * 0.5f * ol; r[i] = dry * r[i] + w * 0.5f * orr; }
        }
    }
};

Fx::Fx() : p (std::make_unique<Impl>()) {}
Fx::~Fx() = default;
void Fx::prepare (double fs) { p->prepare (fs); }
void Fx::reset() { p->reset(); }
void Fx::process (float* l, float* r, int n, const FxSettings& s) { for (int i = 0; i < n; i += kStep) p->run (l + i, r + i, std::min (kStep, n - i), s); }

Buf applyFx (const Buf& in, double fs, const FxSettings& s, bool loop, bool ring)
{
    const size_t n = in.size(); if (s.neutral() || n == 0) return in; Fx fx; fx.prepare (fs); const size_t late = Fx::kLatency;
    double tail = 0.25; if (s.delay > 0) tail = std::max (tail, std::min (4.0, s.delaySeconds) * 60 / (-20 * std::log10 (hop (s.delay)))); if (s.reverb > 0) tail = std::max (tail, t60For (s.reverb)); tail = std::min (tail, 14.0);
    if (loop)
    {
        // run it round first so the tails are already there, then blend the join: chorus and phaser keep their own time
        const size_t lead = (size_t) (tail * fs), nx = std::min (n / 4, (size_t) (0.6 * fs)), total = lead + n + nx + late; Buf b (total); const size_t from = n - lead % n; for (size_t i = 0; i < total; ++i) { b.l[i] = in.l[(from + i) % n]; b.r[i] = in.r[(from + i) % n]; }
        for (size_t i = 0; i < total; i += 4096) fx.process (b.l.data() + i, b.r.data() + i, (int) std::min ((size_t) 4096, total - i), s);
        Buf out (n); const size_t a = lead + late; std::copy_n (b.l.begin() + (long) a, n, out.l.begin()); std::copy_n (b.r.begin() + (long) a, n, out.r.begin());
        for (int c = 0; c < 2; ++c) { const auto& x = c ? b.r : b.l; auto& o = c ? out.r : out.l; double aa = 1e-12, bb = 1e-12, ab = 0; for (size_t i = 0; i < nx; ++i) { const double u = x[a + i], v = x[a + n + i]; aa += u * u; bb += v * v; ab += u * v; } const double rho = std::max (-0.5, ab / std::sqrt (aa * bb)); for (size_t i = 0; i < nx; ++i) { const double g = (double) i / (double) nx, u = std::sin (g * kPi / 2), v = std::cos (g * kPi / 2); o[i] = (float) ((u * x[a + i] + v * x[a + n + i]) / std::sqrt (1 + 2 * rho * u * v)); } }
        return out;
    }
    const size_t extra = ring && s.rings() ? (size_t) (tail * fs) : 0, total = n + extra + late; Buf b (total); std::copy (in.l.begin(), in.l.end(), b.l.begin()); std::copy (in.r.begin(), in.r.end(), b.r.begin());
    for (size_t i = 0; i < total; i += 4096) fx.process (b.l.data() + i, b.r.data() + i, (int) std::min ((size_t) 4096, total - i), s);
    size_t end = n + extra; if (extra) { const float quiet = 0.0004f * peak (b); while (end > n && std::fabs (b.l[end - 1 + late]) < quiet && std::fabs (b.r[end - 1 + late]) < quiet) --end; }
    Buf out (end); std::copy_n (b.l.begin() + (long) late, end, out.l.begin()); std::copy_n (b.r.begin() + (long) late, end, out.r.begin());
    const size_t f = std::min (end, (size_t) ((extra ? 0.08 : 0.004) * fs)); for (size_t i = 0; i < f; ++i) { const float g = (float) i / (float) f; out.l[end - 1 - i] *= g; out.r[end - 1 - i] *= g; } return out;
}
} // namespace bnw
