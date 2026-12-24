// Texture Lab - the recipes and the renderer around them.
#pragma once
#include "Types.h"
#include "Juno.h"
#include "Space.h"
#include "Struck.h"
#include "Clip.h"

namespace bnw
{
class Renderer
{
public:
    Renderer (const Settings& st, const std::vector<Chord>& ch) : s (st), chords (ch), rng (st.seed * 97 + (uint64_t) st.recipe * 13 + (st.mode == Mode::riser ? 0 : 1000)) {}

    Buf render()
    {
        riser = s.mode == Mode::riser; L = s.bars * s.beatsPerBar * 60.0 / s.bpm; beat = 60.0 / s.bpm; buildHarmony();
        const size_t nL = (size_t) std::llround (L * s.fs); Buf out;
        if (riser)
        {
            t0 = 0; n = nL + (s.openEnd ? (size_t) (tail() * s.fs) : 0); out = finish (recipe());
            const size_t f = (size_t) (0.008 * s.fs), fe = (size_t) ((s.openEnd ? 1.5 : 0.004) * s.fs);
            fades (out, f, fe); level (out, true);
        }
        else
        {
            const double pre = 4.0, xf = s.openEnd ? 0 : std::min (2.0, L * 0.25); t0 = -pre; const size_t np = (size_t) (pre * s.fs), nx = (size_t) (xf * s.fs);
            n = np + nL + nx; Buf b = finish (recipe()); out = Buf (nL);
            for (size_t i = 0; i < nL; ++i) { out.l[i] = b.l[np + i]; out.r[i] = b.r[np + i]; }
            if (nx)
            {
                // the end already runs on into the start; blend so neither side dips or bumps
                double aa = 1e-12, bb = 1e-12, ab = 0; for (size_t i = 0; i < nx; ++i) { const float x = b.l[np + i], y = b.l[np + nL + i]; aa += x * x; bb += y * y; ab += x * y; } const double rho = std::max (-0.5, ab / std::sqrt (aa * bb));
                for (size_t i = 0; i < nx; ++i) { const double g = (double) i / nx, a = std::sin (g * kPi / 2), c = std::cos (g * kPi / 2), k = 1 / std::sqrt (1 + 2 * rho * a * c); out.l[i] = (float) (k * (a * b.l[np + i] + c * b.l[np + nL + i])); out.r[i] = (float) (k * (a * b.r[np + i] + c * b.r[np + nL + i])); }
            }
            else fades (out, (size_t) (0.6 * s.fs), (size_t) (0.35 * L * s.fs));
            level (out, false);
        }
        return out;
    }
    double seconds() const { return L; }

private:
    // ----------------------------------------------------------------------------------- harmony
    struct Seg { double a, b; const Chord* c; std::array<int, 6> voice; std::vector<int> ladder; int root, fifth; };
    std::vector<Seg> segs;

    static std::vector<int> pcsOf (const ChordInfo& c) { std::vector<int> v; for (int p = 0; p < 12; ++p) if (c.on[(size_t) p]) v.push_back (p); if (v.empty()) v.push_back (c.bass); return v; }

    void buildHarmony()
    {
        const size_t use = chords.size(); double sum = 0; for (size_t i = 0; i < use; ++i) sum += chords[i].beats; double at = 0;
        for (size_t i = 0; i < use; ++i)
        {
            Seg g; g.c = &chords[i]; g.a = at * L; at += chords[i].beats / sum; g.b = i + 1 == use ? L : at * L; const auto pcs = pcsOf (g.c->info); const int bass = g.c->info.on[(size_t) g.c->info.bass] ? g.c->info.bass : pcs[0];
            g.root = 36 + bass; if (g.root < 38) g.root += 12; auto has = [&] (int p) { return std::find (pcs.begin(), pcs.end(), (p % 12 + 12) % 12) != pcs.end(); };
            g.fifth = has (bass + 7) ? g.root + 7 : has (bass + 5) ? g.root + 5 : g.root + 12;
            for (int m = g.root; m < 98; ++m) if (has (m)) { if (m < 48 && m != g.root && m != g.fifth) continue; g.ladder.push_back (m); }
            g.voice[0] = g.root; std::vector<int> cand; for (int m = 50; m <= 77; ++m) if (has (m)) cand.push_back (m);
            const std::array<int, 5> want = segs.empty() ? std::array<int, 5> { 52 + rng.pick (3), 57, 62 + rng.pick (2), 67, 72 + rng.pick (3) } : std::array<int, 5> { segs.back().voice[1], segs.back().voice[2], segs.back().voice[3], segs.back().voice[4], segs.back().voice[5] };
            // smoothest voice leading that still plays every chord note
            std::array<int, 5> cur {}, best {}; double bc = 1e9;
            std::function<void (int, int, double)> go = [&] (int v, int lo, double cost) {
                if (cost >= bc) return;
                if (v == 5) { double c = cost; for (int p : pcs) { bool f = p == bass; for (int q : cur) f = f || q % 12 == p; if (! f) c += 9; } if (c < bc) { bc = c; best = cur; } return; }
                for (int m : cand) if (m > lo && std::abs (m - want[(size_t) v]) <= 8) { cur[(size_t) v] = m; go (v + 1, m, cost + std::abs (m - want[(size_t) v]) + (m - lo < 3 && lo > 0 ? 2.5 : 0)); } };
            go (0, 0, 0); if (bc > 1e8) for (int v = 0; v < 5; ++v) best[(size_t) v] = cand[(size_t) ((v * (int) cand.size()) / 5)];
            for (int v = 0; v < 5; ++v) g.voice[(size_t) v + 1] = best[(size_t) v]; segs.push_back (g);
        }
    }
    double wrap (double t) const { if (riser) return std::max (0.0, std::min (t, L - 1e-6)); t = std::fmod (t, L); return t < 0 ? t + L : t; }
    size_t segAt (double t) const { t = wrap (t); size_t k = 0; while (k + 1 < segs.size() && t >= segs[k].b) ++k; return k; }
    size_t prevSeg (size_t k) const { return k ? k - 1 : riser ? 0 : segs.size() - 1; }
    double cents() const { return segs[0].c->info.cents; } // the synth tunes to the first clip
    double hz (double midi, double centsOff = 0) const { return midiHz (midi + (cents() + centsOff) / 100.0); }
    /** Follows one line through the chords, gliding into each change. */
    template <typename F> double line (double t, double glide, F pick) const
    {
        const size_t k = segAt (t); const double now = pick (segs[k]); if (segs.size() < 2) return now; const double into = wrap (t) - segs[k].a; if (into >= glide || (riser && k == 0)) return now;
        return lerp (pick (segs[prevSeg (k)]), now, smooth (into / glide));
    }
    /** 1, dipping gently around chord changes so notes re-speak instead of sliding about. */
    double breath (double t, double depth, double width) const
    {
        if (segs.size() < 2) return 1; const double w = wrap (t); double d = 1e9; for (size_t i = 0; i < segs.size(); ++i) { if (riser && i == 0) continue; double x = std::fabs (w - segs[i].a); if (! riser) x = std::min (x, L - x); d = std::min (d, x); } return 1 - depth * std::exp (-(d * d) / (width * width));
    }
    double xfadeWeight (size_t k, double t) const
    {
        if (segs.size() < 2) return 1; const double x = std::min (0.9, 0.3 * (segs[k].b - segs[k].a)); double best = 0;
        for (int m = riser ? 0 : -1; m <= (riser ? 0 : 1); ++m)
        { const double a = segs[k].a + m * L, b = segs[k].b + m * L, in = riser && k == 0 ? 1 : smooth ((t - a) / x + 0.5), out = riser && k + 1 == segs.size() ? 1 : 1 - smooth ((t - b) / x + 0.5); best = std::max (best, in * out); }
        if (! riser) for (int m : { -2, 2 }) { const double a = segs[k].a + m * L, b = segs[k].b + m * L; best = std::max (best, smooth ((t - a) / x + 0.5) * (1 - smooth ((t - b) / x + 0.5))); }
        return std::sqrt (best);
    }

    // ----------------------------------------------------------------------------------- layers
    double U (double t) const { return clamp01 (t / L); }
    double gate (double t) const { return ! riser || t < L ? 1.0 : std::exp (-(t - L) / 0.10); }
    double tail() const { return 3.5 + 3.0 * s.space; }
    float knob (double v, double def) const { return (float) std::pow (v / def, 1.4); }

    Buf smearLayer (int size, double ratio, std::function<double (double)> amp, std::function<double (double)> cut, float width, double lowCut = 70)
    {
        Buf out (n);
        for (size_t k = 0; k < segs.size(); ++k)
        {
            const auto& in = segs[k].c->info; const double a = in.onset + 0.14, b = std::max (a + 0.1, std::min (in.sustainEnd, in.onset + 1.9)); Wander w (rng.next(), 0.11);
            SmearSpec sp; sp.size = size; sp.ratio = ratio; sp.width = width; sp.lowCut = lowCut; sp.cut = cut; const double half = size * 0.5 / s.fs;
            sp.pos = [=, this] (double t) { return std::max (in.onset + 0.7 * half, lerp (a, b, 0.42 + 0.42 * w.at (t))); };
            sp.amp = [this, k, amp] (double t) { return (float) (amp (t) * xfadeWeight (k, t) * gate (t)); };
            out.add (smear (segs[k].c->clip, t0, n, s.fs, sp, rng.next()));
        }
        return out;
    }
    Buf noiseLayer (std::function<double (double)> amp, std::function<double (double)> centre, double widthOct, double spread, double floor)
    {
        Buf out (n);
        for (size_t k = 0; k < segs.size(); ++k)
        {
            NoiseSpec sp; for (size_t p = 0; p < 12; ++p) sp.notes[p] = segs[k].c->info.on[p] ? 0.4f + 0.6f * segs[k].c->info.strength[p] : 0; sp.cents = cents(); sp.spread = spread; sp.floor = floor; sp.widthOct = widthOct; sp.centre = centre;
            sp.amp = [this, k, amp] (double t) { return (float) (amp (t) * xfadeWeight (k, t) * gate (t)); }; out.add (tunedNoise (segs[k].c->clip, t0, n, s.fs, sp, rng.next()));
        }
        return out;
    }
    /** Broad pad on the six voiced notes. */
    Buf pad (std::function<double (double, int)> amp, std::function<double (double, int)> cut, float saw, float pulse, float sub, int chorus, double glide, double dip, double vibrato = 0, double hpf = 60)
    {
        std::vector<VoiceSpec> v;
        for (int i = 0; i < 6; ++i)
        {
            VoiceSpec q; q.saw = saw; q.pulse = pulse; q.sub = i == 0 ? sub * 0.35f : sub * 0.5f; q.res = 0.10f; q.seed = rng.next(); const Wander dr (rng.next(), 0.35), pwm (rng.next(), 0.21), lev (rng.next(), 0.17); const double vp = rng.u() * 6.28, vr = rng.range (4.4f, 5.3f), cs = 3.0 + 9.0 * s.motion;
            q.ctl = [=, this] (double t) { NoteCtl c; const double a = amp (t, i); const double m = line (t, glide, [i] (const Seg& g) { return (double) g.voice[(size_t) i]; });
                c.hz = hz (m, cs * dr.at (t) + vibrato * std::min (1.0, a * 1.3) * std::sin (vr * 2 * kPi * t + vp)); c.amp = (float) (a * (0.85 + 0.3 * s.motion * lev.at (t)) * breath (t, dip, 0.16) * gate (t) * (i == 0 ? 0.50 : 0.62));
                c.cut = (float) (cut (t, i) * std::pow (c.hz / 260.0, 0.35)); c.pw = (float) (0.5 - 0.16 - 0.12 * pwm.at (t)); return c; };
            v.push_back (q);
        }
        JunoSetup j; j.chorus = chorus; j.hpf = hpf; return renderJuno (v, t0, n, s.fs, j, rng.next());
    }
    struct Ev { double t, midi; float vel; double dec, atk; };
    /** Short, soft notes: the filter does the plucking, not the attack. */
    Buf plucks (std::vector<Ev> ev, double bright, int chorus)
    {
        std::sort (ev.begin(), ev.end(), [] (const Ev& a, const Ev& b) { return a.t < b.t; }); const int V = 8; std::vector<std::vector<Ev>> lanes ((size_t) V); for (size_t i = 0; i < ev.size(); ++i) lanes[i % (size_t) V].push_back (ev[i]);
        std::vector<VoiceSpec> v;
        for (auto& lane : lanes)
        {
            VoiceSpec q; q.saw = 0.45f; q.pulse = 0.5f; q.sub = 0.18f; q.res = 0.16f; q.seed = rng.next(); const Wander dr (rng.next(), 0.5); const auto L2 = lane; const double cs = 4 + 8 * s.motion;
            q.ctl = [=, this] (double t) { NoteCtl c; auto it = std::upper_bound (L2.begin(), L2.end(), t, [] (double x, const Ev& e) { return x < e.t; }); if (it == L2.begin()) return c; const Ev& e = *(it - 1); const double x = t - e.t; double a = (x < e.atk ? smooth (x / e.atk) : std::exp (-(x - e.atk) / e.dec));
                if (it != L2.end()) a *= clamp01 ((it->t - t) / 0.02); c.hz = hz (e.midi, cs * dr.at (t)); c.amp = (float) (a * e.vel * gate (t)); c.cut = (float) (c.hz * 1.3 + 160 + bright * a * a * (0.4 + 0.6 * e.vel)); c.pw = 0.42f; return c; };
            v.push_back (q);
        }
        JunoSetup j; j.chorus = chorus; j.hpf = 110; j.hiss = 0.4f; return renderJuno (v, t0, n, s.fs, j, rng.next());
    }
    /** Pieces of the clip itself, long or short, forwards or backwards, always through soft windows. */
    struct Grain { double t, dur, pos, rate, pan; float g; bool rev; double lp; };
    Buf grains (const std::vector<Grain>& gs)
    {
        Buf out (n);
        for (auto& g : gs)
        {
            const Buf& c = segs[segAt (g.t + 0.3 * g.dur)].c->clip; const long a = (long) ((g.t - t0) * s.fs), len = (long) (g.dur * s.fs); OnePole fl, fr, gl, gr, hl, hr; hl.lp (140, s.fs); hr = hl; const double lp = std::min (g.lp, 0.42 * s.fs); fl.lp (lp, s.fs); fr = gl = gr = fl; const float pl = (float) std::cos ((g.pan + 1) * kPi / 4) * 1.41f, pr = (float) std::sin ((g.pan + 1) * kPi / 4) * 1.41f;
            const Wander var (rng.next(), 0.8); double x = g.pos * s.fs + (g.rev ? len * g.rate : 0);
            for (long i = 0; i < len; ++i)
            {
                const double u = (i + 0.5) / len, w = std::pow (std::sin (kPi * std::pow (u, 0.8)), 1.6);
                const long k = (long) std::floor (x); const float f = (float) (x - k); auto rd = [&] (const std::vector<float>& d) { auto at = [&] (long q) { return q >= 0 && q < (long) d.size() ? d[(size_t) q] : 0.0f; }; const float y0 = at (k - 1), y1 = at (k), y2 = at (k + 1), y3 = at (k + 2); return y1 + 0.5f * f * (y2 - y0 + f * (2 * y0 - 5 * y1 + 4 * y2 - y3 + f * (3 * (y1 - y2) + y3 - y0))); };
                const float l = hl.high (gl.low (fl.low (rd (c.l)))), r = hr.high (gr.low (fr.low (rd (c.r)))); const long o = a + i; if (o >= 0 && o < (long) n) { const float q = (float) (w * g.g); out.l[(size_t) o] += q * pl * l; out.r[(size_t) o] += q * pr * r; }
                x += (g.rev ? -g.rate : g.rate) * (1 + 0.006 * s.motion * var.at (i / s.fs));
            }
        }
        return out;
    }
    /** The clip through a long reverb, turned around so it blooms into each chord change. */
    Buf reversed (double curve)
    {
        Buf out (n);
        for (size_t k = 0; k < segs.size(); ++k)
        {
            const double len = segs[k].b - segs[k].a; const size_t m = (size_t) std::llround (len * s.fs), at = (size_t) std::llround (segs[k].a * s.fs); Buf x (m); const auto& c = *segs[k].c; const long on = (long) (std::max (0.0, c.info.onset - 0.005) * s.fs);
            for (size_t i = 0; i < m && on + (long) i < (long) c.clip.size(); ++i) { const float a = (float) std::min (1.0, i / (0.03 * s.fs)); x.l[i] = a * c.clip.l[(size_t) on + i]; x.r[i] = a * c.clip.r[(size_t) on + i]; } // a softened pick, so it lands without a slap
            Buf w = reverb (x, s.fs, std::max (2.0, std::min (9.0, len * 0.9)), 3600, 0.0, rng.next(), 1.2); normTo (x, s.fs, -17.5); normTo (w, s.fs, -17); w.add (x); w.reverse(); const double rise = segs.size() > 1 ? 0.45 + 0.55 * (k + 1.0) / segs.size() : 1;
            for (size_t i = 0; i < m && at + i < n; ++i) { const float g = (float) (rise * std::pow ((double) i / m, curve)); out.l[at + i] += g * w.l[i]; out.r[at + i] += g * w.r[i]; }
        }
        return out;
    }

    /** The six voiced notes played on the clip's own waveform, through the same filter and chorus as the synth. */
    std::vector<std::shared_ptr<WaveTable>> tables;
    Buf scan (std::function<double (double, int)> amp, std::function<double (double, int)> cut, std::function<double (double, int)> pos, int chorus, float sub, VoiceSpec::Warp kind = VoiceSpec::none, std::function<double (double, int, double)> warp = {}, double ratio = 1)
    {
        tables.clear(); for (auto& g : segs) { const auto& in = g.c->info; tables.push_back (WaveTable::fromClip (g.c->clip, s.fs, hz (g.root < 45 ? g.root + 12 : g.root), in.onset + 0.012, std::max (in.onset + 0.4, std::min (in.sustainEnd - 0.05, in.onset + 2.6)))); }
        std::vector<VoiceSpec> v; for (int i = 0; i < 6; ++i)
        {
            VoiceSpec q; q.saw = q.pulse = 0; q.sub = i == 0 ? sub : 0; q.table = 1; q.res = 0.12f; q.warping = kind; q.ratio = ratio * (1 + 0.0004 * (i - 2.5)); q.seed = rng.next(); const Wander dr (rng.next(), 0.3), lev (rng.next(), 0.15); const double cs = 3 + 8 * s.motion;
            q.ctl = [=, this] (double t) { NoteCtl c; c.hz = hz (line (t, 0.3, [i] (const Seg& g) { return (double) g.voice[(size_t) i]; }), cs * dr.at (t)); c.amp = (float) (amp (t, i) * (0.85 + 0.25 * lev.at (t)) * breath (t, 0.35, 0.18) * gate (t) * (i == 0 ? 0.6 : 0.62)); c.cut = (float) (cut (t, i) * std::pow (c.hz / 260, 0.3)); const size_t k = segAt (t); const double into = wrap (t) - segs[k].a; const bool melt = segs.size() > 1 && into < 0.35 && ! (riser && k == 0); c.wt = tables[melt ? prevSeg (k) : k].get(); if (melt) { c.next = tables[k].get(); c.blend = (float) smooth (into / 0.35); } c.pos = (float) clamp01 (pos (t, i)); if (warp) c.warp = (float) warp (t, i, c.hz); return c; }; v.push_back (q);
        }
        JunoSetup j; j.chorus = chorus; j.hpf = 85; j.hiss = 0.5f; return renderJuno (v, t0, n, s.fs, j, rng.next());
    }
    /** One Juno voice on its own, with a player's glide and late vibrato. */
    struct Phrase { double t, len, midi; float vel; };
    Buf solo (std::vector<Phrase> ph, std::function<double (double)> bright, float saw, float pulse, double attack, double release, int chorus)
    {
        VoiceSpec q; q.saw = saw; q.pulse = pulse; q.sub = 0.22f; q.res = 0.14f; q.seed = rng.next(); const Wander dr (rng.next(), 0.4), pw (rng.next(), 0.2); const double vr = rng.range (4.5f, 5.2f); const auto P = std::move (ph);
        q.ctl = [=, this] (double t) { NoteCtl c; size_t k = 0; while (k + 1 < P.size() && t >= P[k + 1].t) ++k; const auto& e = P[k]; const double x = t - e.t; if (x < 0) return c; double m = e.midi; if (k && P[k - 1].t + P[k - 1].len > e.t - 0.05) m = lerp (P[k - 1].midi, e.midi, smooth (x / 0.16)); const bool tied = k && P[k - 1].t + P[k - 1].len > e.t - 0.05;
            double a = (tied ? lerp (0.7, 1, smooth (x / attack)) : lerp (k ? 0.9 * std::exp (-(e.t - P[k - 1].t - P[k - 1].len) / release) * P[k - 1].vel / e.vel : 0, 1, smooth (x / attack))) * (x > e.len ? std::exp (-(x - e.len) / release) : 1.0); c.hz = hz (m, 5 * dr.at (t) + 9 * smooth ((x - 0.7) / 1.2) * std::sin (2 * kPi * vr * t)); c.amp = (float) (a * e.vel * gate (t)); c.cut = (float) (bright (t) * (0.45 + 0.55 * a) * std::pow (c.hz / 260, 0.4)); c.pw = (float) (0.33 - 0.1 * pw.at (t)); return c; };
        JunoSetup j; j.chorus = chorus; j.hpf = 90; j.hiss = 0.5f; return renderJuno ({ q }, t0, n, s.fs, j, rng.next());
    }
    /** The whole chord on a struck instrument, then held: one full strike per chord is rendered and its ring is
        kept going for as long as the bars ask, so the sustain is the instrument's own tone. */
    Buf held (Struck kind, double softness, std::function<double (double)> amp, std::function<double (double)> cut)
    {
        Buf out (n);
        for (size_t k = 0; k < segs.size(); ++k)
        {
            std::vector<Strike> h; for (int i = 0; i < 6; ++i) h.push_back ({ 0.02 + 0.004 * i, (double) segs[k].voice[(size_t) i], i == 0 ? 0.55f : 0.7f, (float) (-0.3 + 0.12 * i) });
            const Buf src = renderStruck (h, kind, 0, (size_t) (3.2 * s.fs), s.fs, cents(), softness, rng.next(), s.grit); const Wander w (rng.next(), 0.13);
            SmearSpec sp; sp.size = 32768; sp.width = 0.6f; sp.lowCut = 90; sp.cut = cut; sp.pos = [=, this] (double t) { return 0.85 + 0.45 * w.at (t); }; sp.amp = [this, k, amp] (double t) { return (float) (amp (t) * xfadeWeight (k, t) * gate (t)); }; out.add (smear (src, t0, n, s.fs, sp, rng.next()));
        }
        return out;
    }
    /** The chord on bars that never stop sounding. Changes of chord melt into one another. */
    Buf woodDrone (std::function<double (double)> amp, std::function<double (double)> open)
    {
        Buf out (n);
        for (size_t k = 0; k < segs.size(); ++k)
        {
            std::vector<DroneNote> d; for (int i = 0; i < 6; ++i) d.push_back ({ (double) segs[k].voice[(size_t) i] + (i == 0 && segs[k].voice[0] < 45 ? 12 : 0), i == 0 ? 0.75f : i == 5 ? 0.62f : 0.80f, (float) (-0.45 + 0.18 * i) });
            out.add (marimbaDrone (d, [this, k, amp] (double t) { return amp (t) * xfadeWeight (k, t) * gate (t); }, open, t0, n, s.fs, cents(), s.grit, rng.next()));
        }
        return out;
    }
    /** Every note of the chord, over and over, too close together to be a tune: a mallet roll or a harpist's tremolo. */
    std::vector<Strike> tremolo (std::function<double (double)> rate, std::function<double (double)> vel, double from, double to)
    {
        std::vector<Strike> h; static const int hands[2][3] = { { 0, 2, 4 }, { 1, 3, 5 } }; int hand = 0; // each hand takes half the chord, so both together are always the whole of it
        for (double t = from; t < to;) { const auto& g = segs[segAt (t + 0.02)]; for (int k : hands[hand]) h.push_back ({ t + rng.range (0, 0.012f), (double) g.voice[(size_t) k], (float) (vel (t) * rng.range (0.85f, 1.1f) * (k == 0 ? 0.8 : k == 5 ? 0.8 : 1.0)), hand ? 0.3f : -0.3f }); hand ^= 1; t += rng.range (0.93f, 1.08f) / rate (t); } return h;
    }
    /** The full chord at once, spread just enough to sound like hands. */
    void chordHit (std::vector<Strike>& h, double t, double vel, double spread)
    { const auto& g = segs[segAt (t + 0.02)]; double x = t; for (int k = 0; k < 6; ++k) { h.push_back ({ x, (double) g.voice[(size_t) k], (float) (vel * rng.range (0.9f, 1.05f) * (k == 0 ? 0.85 : 1.0)), (float) (-0.35 + 0.14 * k) }); x += spread * rng.range (0.8f, 1.25f); } }
    std::vector<int> rungs (const Seg& g, int lo, int hi) const { std::vector<int> c; for (int m : g.ladder) if (m >= lo && m <= hi) c.push_back (m); if (c.empty()) c.push_back (g.root + 24); return c; }

    // ------------------------------------------------------------------------------ mixing desk
    struct Desk { Buf dry, send; };
    Desk desk;
    enum Src { kClip, kSynth, kNoise };
    void put (Buf b, double lufs, double send, Src src)
    {
        if (b.size() == 0) return; normTo (b, s.fs, lufs); const float g = src == kClip ? knob (s.clip, 0.70) : src == kSynth ? knob (s.synth, 0.45) : knob (s.noise, 0.30); desk.dry.add (b, g); desk.send.add (b, (float) (g * send));
    }
    Buf close (double t60, double damp, double phase = 0)
    {
        Buf wet = reverb (desk.send, s.fs, t60 * (0.45 + 0.9 * s.space), damp, 0.018, rng.next(), 0.6 + s.motion); wet.gain ((float) (std::pow (s.space / 0.62, 1.2) * 1.6)); Buf b = std::move (desk.dry); b.add (wet);
        const double mix = phase * (0.35 + 1.7 * s.motion); if (mix > 0.01) phaser (b, s.fs, t0, 0.09 + 0.12 * rng.u() + 0.15 * s.motion, 0.75, std::min (1.0, mix), rng.next()); return b;
    }
    Buf finish (Buf b)
    {
        const double tilt = (s.tone - 0.55) * 14; // dark to open; never brittle, whatever the knob says
        for (auto* ch : { &b.l, &b.r })
        { Biquad hs, ls, hp, air; hs.highShelf (2600, tilt + 1.5, s.fs); ls.lowShelf (260, -0.5 * tilt, s.fs); hp.highpass (riser ? 92 : s.recipe == 3 ? 36 : 74, 0.7, s.fs); air.lowpass (std::min (13500.0, 0.44 * s.fs), 0.55, s.fs); for (auto& x : *ch) x = air.run (hp.run (ls.run (hs.run (x)))); }
        normTo (b, s.fs, s.recipe >= kScanPage ? -17 : s.recipe > 5 ? -19 : -15); saturate8 (b, 1.15f); return b; // struck and sparse sounds keep their peaks
    }
    void fades (Buf& b, size_t in, size_t out) const
    {
        for (size_t i = 0; i < std::min (in, b.size()); ++i) { const float g = (float) smooth ((double) i / in); b.l[i] *= g; b.r[i] *= g; }
        for (size_t i = 0; i < std::min (out, b.size()); ++i) { const float g = (float) smooth ((double) i / out); b.l[b.size() - 1 - i] *= g; b.r[b.size() - 1 - i] *= g; }
    }
    void level (Buf& b, bool byPeakMoment) const
    {
        b.gain (dbToGain ((float) ((byPeakMoment ? -15.0 - maxMomentary (b, s.fs) : -20.0 - integrated (b, s.fs))))); const float p = peak (b), top = dbToGain (-1.5f); if (p > top) b.gain (top / p);
    }

    // ------------------------------------------------------------------------------- the recipes
    std::vector<Ev> flutter (double from, double to, double r0, double r1, double lowMidi, double highMidi, double dec, double velCurve)
    {
        std::vector<Ev> ev; for (double t = from; t < to;)
        {
            const double u = riser ? U (t) : 0.5, r = xlerp (r0, r1, std::pow (u, 1.5)); const auto& g = segs[segAt (t)]; const double top = riser ? lerp (lowMidi + 10, highMidi, u) : highMidi; std::vector<int> c; for (int m : g.ladder) if (m >= lowMidi && m <= top) c.push_back (m);
            if (! c.empty()) ev.push_back ({ t, (double) c[(size_t) rng.pick ((int) c.size())], (float) ((0.35 + 0.65 * std::pow (u, velCurve)) * rng.range (0.45f, 1.0f)), dec * rng.range (0.7f, 1.4f), rng.range (0.018f, 0.045f) }); t += rng.range (0.72f, 1.3f) / r;
        }
        return ev;
    }

    // ----------------------------------------------------------------------- the page played from the clip
    std::vector<Reach> reach;
    /** A piece of the clip played straight, joined to its neighbours by short equal-power fades. */
    struct Slice { double t, dur, pos, rate, pan, fade; float g; bool rev; double lp; size_t seg; };
    Buf slices (const std::vector<Slice>& all)
    {
        Buf out (n); size_t count = 0;
        for (auto& p : all)
        {
            if ((++count & 31) == 0) pollCancel(); const Buf& c = segs[p.seg].c->clip; const long a = (long) ((p.t - t0) * s.fs), len = (long) (p.dur * s.fs), fade = std::max (1L, std::min (len / 2, (long) (p.fade * s.fs))); OnePole fl, fr, gl, gr, hl, hr; hl.lp (110, s.fs); hr = hl; fl.lp (std::min (p.lp, 0.42 * s.fs), s.fs); fr = gl = gr = fl; const float pl = (float) std::cos ((p.pan + 1) * kPi / 4) * 1.41f * p.g, pr = (float) std::sin ((p.pan + 1) * kPi / 4) * 1.41f * p.g; double x = p.pos * s.fs + (p.rev ? len * p.rate : 0);
            for (long i = 0; i < len; ++i)
            {
                const long k = (long) std::floor (x); const float f = (float) (x - k); const auto rd = [&] (const std::vector<float>& d) { const auto at = [&] (long q) { return q >= 0 && q < (long) d.size() ? d[(size_t) q] : 0.0f; }; const float y0 = at (k - 1), y1 = at (k), y2 = at (k + 1), y3 = at (k + 2); return y1 + 0.5f * f * (y2 - y0 + f * (2 * y0 - 5 * y1 + 4 * y2 - y3 + f * (3 * (y1 - y2) + y3 - y0))); };
                const long o = a + i, near = std::min (i, len - 1 - i); const float w = near < fade ? (float) std::sin (0.5 * kPi * (near + 0.5) / fade) : 1.0f, l = hl.high (gl.low (fl.low (rd (c.l)))), r = hr.high (gr.low (fr.low (rd (c.r)))); if (o >= 0 && o < (long) n) { out.l[(size_t) o] += w * pl * l; out.r[(size_t) o] += w * pr * r; } x += p.rev ? -p.rate : p.rate;
            }
        }
        return out;
    }
    /** Guitars and pianos pile up around 200 Hz; pieces of them want a little air to be heard as pieces. */
    Buf lifted (Buf b, double db) const
    { for (auto* ch : { &b.l, &b.r }) { Biquad hs, lo; hs.highShelf (900, db, s.fs); lo.lowShelf (210, -0.55 * db, s.fs); for (auto& x : *ch) x = lo.run (hs.run (x)); } return b; }
    Buf scanPage (double A, double stop)
    {
        reach.clear(); for (auto& g : segs) reach.emplace_back (g.c->clip, s.fs, g.c->info.onset, g.c->info.sustainEnd);
        // what REGENERATE deals out: where the reading starts, how far it goes, which way, how fast and how unsteadily
        const int path = rng.pick (3); const double from = rng.range (0.02f, 0.20f), far = rng.range (0.50f, 0.78f), pace = rng.range (0.6f, 1.7f), lag = rng.range (0.01f, 0.05f), bow = rng.range (0.9f, 1.6f); const Wander wa (rng.next(), 0.16 * pace), wb (rng.next(), 0.075), wc (rng.next(), 0.12 * pace), wd (rng.next(), 0.9 * pace); const double turns = std::max (1.0, std::round (L * pace / 7.0)), at0 = rng.u();
        const auto where = [=, this] (double t, int i) { double x;
            if (riser) { const double u = U (t); x = path == 0 ? 1 - std::pow (u, 0.9) : path == 1 ? std::sin (kPi * (0.5 + 0.5 * u)) + 0.12 * wa.at (t * 3) : std::fabs (1 - 1.6 * u) * (1 - 0.3 * u); x += lag * i * (1 - u); }
            else x = (path == 0 ? 0.5 - 0.5 * std::cos (2 * kPi * (t / L * turns + at0)) : 0.5 + 0.5 * wa.at (t + 40 * lag * i)) + lag * i;
            return clamp01 (from + far * clamp01 (x)); };
        const auto rise = [=, this] (double t, double floor, double curve) { return riser ? floor + (1 - floor) * std::pow (U (t), curve) : 0.86 + 0.14 * wb.at (t); };
        const auto open = [=, this] (double t, double low, double top, double hold) { return riser ? xlerp (low, top, std::pow (U (t), 1.2)) : hold * std::pow (2.0, 0.75 * wb.at (t * 1.3)); };
        const auto enter = [=, this] (double t, int i) { return riser ? smooth ((U (t) + 0.15 - 0.07 * i) / 0.4) * (0.22 + 0.78 * std::pow (U (t), 1.3)) : 0.68 + 0.32 * wa.at (t * 1.3 + i * 7); };
        const auto under = [&] (double lufs) { put (scan (enter, [=] (double t, int) { return open (t, 340, 1500, 850); }, where, 1, 0.2f), lufs, 0.3, kClip); }; // the plain scan, low down, so the chord is always whole
        switch (s.recipe - kScanPage)
        {
            case 0: // GRAINS: a cloud of tiny pieces drifting through the clip
            {
                std::vector<Grain> gs; const double size = rng.range (0.060f, 0.130f), scatter = rng.range (0.02f, 0.09f), high = rng.range (0.22f, 0.42f), turned = rng.u();
                for (double t = t0; t < stop;)
                {
                    const double r = riser ? xlerp (11, 26 + 24 * A, U (t)) : 16 + 32 * A, z = rng.u(); const size_t k = segAt (t + 0.02); const auto& w = reach[k]; Grain g; g.rate = z < high ? 2.0 : z > 0.90 ? 0.5 : 1.0; g.t = t; g.dur = std::min (size * rng.range (0.7f, 1.5f) * (g.rate < 1 ? 1.6 : 1.0), stop - t + 0.02); g.pos = std::max (w.from, std::min (w.to - g.dur * g.rate, w.at (where (t, 0)) + scatter * rng.range (-1, 1)));
                    g.g = (float) (rise (t, 0.10, 1.5) * rng.range (0.45f, 1.0f) * w.gain (g.pos + 0.5 * g.dur * g.rate) * (g.rate > 1 ? 0.7 : 1.0)); g.rate *= std::pow (2.0, rng.range (-7, 7) / 1200.0); g.pan = rng.range (-0.85f, 0.85f); g.rev = rng.u() < turned; g.lp = open (t, 1500, 5200 + 4200 * A, 3300 + 3600 * A) * rng.range (0.7f, 1.3f); gs.push_back (g); t += rng.range (0.6f, 1.4f) / r;
                }
                put (lifted (grains (gs), 8), -17, 0.40, kClip); under (-24); return close (3.2, 4200, 0.12);
            }
            case 1: // SYNC: the clip's cycle racing ahead of the note and being called back
            {
                // it lingers at whole numbers up to four: octaves and fifths of each note. Past that, a minor chord hears its own major third
                const double top = A > 0.7 ? 4 : A > 0.3 ? 3 + rng.pick (2) : 2 + rng.pick (2); const auto race = [=, this] (double t, int i, double) { const double x = riser ? lerp (1, top, std::pow (U (t), bow)) : lerp (1, top, clamp01 (0.5 + 0.75 * wc.at (t + 0.7 * i * lag * 20))), w = std::floor (x), f = x - w; return w + lerp (f, smooth (smooth (f)), 0.85) + 0.004 * i; };
                put (scan (enter, [=] (double t, int) { return open (t, 420, 1900 + 3000 * A, 1000 + 1900 * A); }, where, 1, 0.16f, VoiceSpec::sync, race), -17, 0.26, kClip);
                put (pad ([=] (double t, int i) { return i < 2 ? rise (t, 0.1, 1.8) : 0.0; }, [=] (double t, int) { return open (t, 240, 900, 480); }, 0.6f, 0.3f, 0.4f, 1, 0.3, 0.3), -28, 0.2, kSynth); return close (3.0, 3900, 0.10);
            }
            case 2: // GLASS: the clip leaning on its own phase, from a sine to a struck glass
            {
                const double ratio = 1 + rng.pick (4), beatHz = rng.range (2.4f, 4.3f), deep = rng.range (0.10f, 0.26f), most = (0.20 + 0.22 * A) * (ratio > 2 ? 0.75 : 1.0); const auto lean = [=, this] (double t, int i, double f) { return std::pow (260 / std::max (130.0, f), 0.45) * (riser ? lerp (0.02, most, std::pow (U (t), bow)) : most * (0.30 + 0.62 * (0.5 + 0.5 * wc.at (t + i * lag * 20)))); };
                put (scan ([=] (double t, int i) { return enter (t, i) * (1 - deep * (0.5 + 0.5 * std::sin (2 * kPi * beatHz * t + 0.9 * i))); }, [=] (double t, int) { return open (t, 900, 3600 + 2600 * A, 2500 + 2200 * A); }, where, 1, 0.10f, VoiceSpec::bend, lean, ratio), -17, 0.42, kClip);
                put (smearLayer (16384, 2, [=] (double t) { return rise (t, 0.05, 1.8); }, [=] (double) { return 4200.0; }, 0.9f, 300), -29, 0.6, kClip); return close (4.0, 4300, 0.08);
            }
            case 3: // VOCODE: the clip's changing tone, spoken by Juno saws
            {
                std::vector<Mouth> mouths; for (size_t k = 0; k < segs.size(); ++k) mouths.emplace_back (segs[k].c->clip, s.fs, reach[k]); const double size = rng.range (1.6f, 3.4f), breathy = rng.range (-33, -28); const Wander jaw (rng.next(), 0.34 * pace);
                Buf voice = pad ([=] (double t, int i) { return (i == 0 ? 0.7 : 0.85) * (riser ? smooth ((t / L + 0.2 - 0.06 * i) / 0.35) : 1.0); }, [=] (double, int i) { return i == 0 ? 520.0 : 6200.0; /* the lowest note's upper harmonics would sing the wrong third */ }, 0.9f, 0.35f, 0.0f, 2, 0.25, 0.25); normTo (voice, s.fs, -17); { Buf air = noiseLayer ([] (double) { return 1.0; }, [] (double) { return 2600.0; }, 1.7, 0.03, 0.2); normTo (air, s.fs, breathy); voice.add (air); }
                Buf said = vocode (voice, t0, s.fs, [&, this] (double t)
                {
                    const size_t k = segAt (t); const double u = clamp01 (0.7 * where (t, 0) + 0.3 * (0.5 + 0.5 * wd.at (t))), shift = size * jaw.at (t) + (riser ? lerp (-3.5, 1.5, U (t)) : 0.0), cut = open (t, 900, 4200 + 4200 * A, 2900 + 3000 * A), into = wrap (t) - segs[k].a; auto g = mouths[k].at (u, shift);
                    if (segs.size() > 1 && into < 0.3 && ! (riser && k == 0)) { const auto o = mouths[prevSeg (k)].at (u, shift); const float f = (float) smooth (into / 0.3); for (size_t b = 0; b < o.size(); ++b) g[b] = o[b] * (1 - f) + g[b] * f; }
                    for (int b = 0; b < Mouth::bands; ++b) { const double x = Mouth::hzOf (b) / cut; g[(size_t) b] *= (float) (1 / std::sqrt (1 + x * x * x * x)); } return g;
                });
                said.shape ([=, this] (size_t i) { return (float) (rise (t0 + i / s.fs, 0.08, 1.5) * gate (t0 + i / s.fs)); }); put (lifted (std::move (said), 5), -17, 0.26, kClip); return close (3.0, 3800, 0.14);
            }
            case 4: // STRINGS: the clip setting off strings tuned to its own chord
            {
                const double t60 = rng.range (2.4f, 5.6f), bright = rng.range (2000, 4800), pick = rng.range (0.09f, 0.36f), gap = rng.range (1.1f, 2.6f) / (0.6 + A); std::vector<Grain> gs;
                for (double t = t0 + 0.02; t < stop;) { const auto& w = reach[segAt (t + 0.02)]; Grain g; g.t = t; g.dur = std::min (rng.range (0.10f, 0.26f), (float) (stop - t + 0.02)); g.rate = 1; g.pos = std::max (w.from, std::min (w.to - g.dur, w.at (where (t, 0)))); g.g = rng.range (0.5f, 1.0f) * w.gain (g.pos + 0.5 * g.dur); g.pan = rng.range (-0.5f, 0.5f); g.rev = rng.u() < 0.5f; g.lp = 7000; gs.push_back (g); t += gap * rng.range (0.6f, 1.5f); }
                Buf touch = grains (gs); normTo (touch, s.fs, -20); Buf rung (n);
                for (size_t k = 0; k < segs.size(); ++k)
                {
                    SmearSpec sp; sp.size = 8192; sp.width = 0.9f; sp.lowCut = 120; sp.cut = [=] (double t) { return open (t, 1600, 6500 + 2500 * A, 4200 + 3000 * A); }; sp.pos = [=, this] (double t) { return reach[k].at (where (t, 0)); }; sp.amp = [=, this] (double t) { return (float) (xfadeWeight (k, t) * gate (t)); };
                    Buf bow8 = smear (segs[k].c->clip, t0, n, s.fs, sp, rng.next()); normTo (bow8, s.fs, -20); for (size_t i = 0; i < n; ++i) { const float g = 0.9f * (float) (xfadeWeight (k, t0 + i / s.fs)); bow8.l[i] += g * touch.l[i]; bow8.r[i] += g * touch.r[i]; }
                    for (int v = 0; v < 8; ++v)
                    {
                        pollCancel(); const double m = v < 6 ? segs[k].voice[(size_t) v] : segs[k].voice[(size_t) (v == 6 ? 3 : 5)] + 12, det = rng.range (1.2f, 3.6f); const float level = v == 0 ? 0.60f : v < 6 ? 0.62f : 0.20f, pan = (float) (-0.5 + v / 7.0);
                        auto a = ringString (bow8.l, s.fs, hz (m, -det), t60, bright, pick), b = ringString (bow8.r, s.fs, hz (m, det), t60, bright, pick * 0.93); double e = 1e-12; for (size_t i = 0; i < n; ++i) e += 0.5 * (a[i] * a[i] + b[i] * b[i]); const float g = (float) (0.1 * level / std::sqrt (e / n)) * (float) std::sqrt ((segs[k].b - segs[k].a) / L); for (size_t i = 0; i < n; ++i) { rung.l[i] += g * (1 - 0.35f * pan) * (a[i] + 0.4f * b[i]); rung.r[i] += g * (1 + 0.35f * pan) * (b[i] + 0.4f * a[i]); }
                    }
                }
                iron (rung, s.fs, 0.45, 0.6); rung.shape ([=, this] (size_t i) { return (float) rise (t0 + i / s.fs, 0.07, 1.5); }); put (std::move (rung), -17, 0.30, kClip); return close (4.0, 3800, 0.06);
            }
            default: // SKIP: short loops of the clip, each its own length, drifting in and out of step
            {
                static const double sets[4][4] = { { 0.5, 0.625, 0.75, 0.375 }, { 0.75, 0.5, 1.0, 0.625 }, { 0.375, 0.5, 0.875, 0.75 }, { 0.625, 0.75, 0.5, 1.125 } }; const auto& lens = sets[rng.pick (4)]; const double turned = rng.range (0.1f, 0.6f), scale = beat > 0.75 ? 0.5 : beat < 0.32 ? 2 : 1; std::vector<Slice> all; const int lanes = A > 0.75 ? 4 : A > 0.3 ? 3 : 2;
                for (int j = 0; j < lanes; ++j)
                {
                    const Wander lane (rng.next(), 0.22); int left = 0; size_t had = 99; double pos = 0; bool rev = false; const double rate = j == 2 ? 0.5 : j == 3 ? 2.0 : 1.0, pan = j == 0 ? -0.35 : j == 1 ? 0.35 : j == 2 ? 0.0 : 0.6, fade = rng.range (0.022f, 0.040f); std::array<float, 7> hits; for (auto& h : hits) h = rng.u() < 0.62f ? rng.range (0.8f, 1.0f) : rng.range (0.12f, 0.45f); const size_t cycle = 3 + (size_t) rng.pick (5); size_t count = 0; const double lit = riser ? 0 : 1; // some repeats step forward, some hang back
                    for (double t = t0; t < stop - 0.03;)
                    {
                        const size_t k = segAt (t + 0.004); const auto& w = reach[k]; const double u = U (t); double len = (riser ? lerp (lens[j], 0.5, smooth ((u - 0.35) / 0.5)) : lens[j]) * beat * scale; len = std::min (len, 0.92 * (w.to - w.from) / rate); double end = std::min (t + std::max (0.05, len), stop); if (segs.size() > 1) end = std::min (end, t + std::max (0.05, segs[k].b - wrap (t + 0.004)));
                        if (left-- <= 0 || k != had) { had = k; left = 2 + rng.pick (riser ? 4 : 7); pos = w.at (where (t, j) * 0.8 + rng.range (0, 0.2f)); rev = rng.u() < turned; } const double dur = end - t + fade, p = std::max (w.from, std::min (w.to - dur * rate, pos));
                        const double in = riser ? smooth ((u + 0.12 - 0.16 * j) / 0.3) * (0.16 + 0.84 * std::pow (u, 1.4)) : 0.62 + 0.38 * lane.at (t); all.push_back ({ t - 0.5 * fade, dur, p, rate, pan, fade, (float) (in * w.gain (p + 0.5 * dur * rate) * (rate > 1 ? 0.35 : rate < 1 ? 0.7 : 1.0) * lerp (hits[count++ % cycle], 1, (1 - lit) * smooth ((u - 0.5) / 0.4))), rev, open (t, 1300, 4800 + 3600 * A, 3000 + 3300 * A), k }); t = end;
                    }
                }
                put (lifted (slices (all), 7), -17, 0.24, kClip); under (-26.5); return close (2.8, 4000, 0.10);
            }
        }
    }

    Buf recipe()
    {
        desk.dry = Buf (n); desk.send = Buf (n); const double A = s.amount; const double end = t0 + n / s.fs, stop = riser ? L : end; if (s.recipe >= kScanPage) return scanPage (A, stop);
        if (riser) switch (s.recipe)
        {
            case 0: // REVERSE: the chord un-happening, with a Juno pad opening underneath it
                put (reversed (0.15 + 0.7 * A), -17, 0.10, kClip);
                put (pad ([=, this] (double t, int) { return 0.06 + 0.94 * std::pow (U (t), 1.5); }, [=, this] (double t, int) { return xlerp (260, 1500 + 3600 * A, std::pow (U (t), 1.3)); }, 0.8f, 0.3f, 0.5f, 1, 0.35, 0.3), -22, 0.35, kSynth);
                put (noiseLayer ([=, this] (double t) { return std::pow (U (t), 2.2); }, [=, this] (double t) { return xlerp (320, 1700, U (t)); }, 1.3, 0.03, 0.15), -34, 0.3, kNoise);
                return close (3.6, 3600, 0.25);
            case 1: // FREEZE: slices of the chord fluttering closer together until they fuse
            {
                std::vector<Grain> gs; for (double t = 0.02; t < stop;)
                { const double u = U (t), r = xlerp (2.4, 8 + 6 * A, std::pow (u, 1.35)), dur = std::min (0.95, 2.6 / r) * rng.range (0.8f, 1.25f), z = rng.u(); const auto& in = segs[segAt (t)].c->info;
                  Grain g { t, std::min (dur, stop - t + 0.02), in.onset + lerp (1.3, 0.04, std::pow (u, 0.8)) * rng.range (0.8f, 1.1f), z < 0.18 + 0.12 * u ? 2.0 : z > 0.93 ? 0.5 : 1.0, rng.range (-0.7f, 0.7f), (float) ((0.22 + 0.78 * std::pow (u, 1.3)) * rng.range (0.55f, 1.0f)), rng.u() < 0.4f, xlerp (1500, 4500 + 4500 * A, u) };
                  if (g.rate == 2.0) g.g *= 0.55f; gs.push_back (g); t += rng.range (0.7f, 1.32f) / r; }
                put (grains (gs), -18, 0.42, kClip); put (plucks (flutter (beat, stop, 1.1, 5 + 4 * A, 52, 81, 0.28, 1.2), 3400, 1), -23, 0.5, kSynth);
                put (pad ([=, this] (double t, int) { return std::pow (U (t), 2.0); }, [=, this] (double t, int) { return xlerp (240, 2400, U (t)); }, 0.6f, 0.4f, 0.5f, 1, 0.3, 0.3), -26, 0.3, kSynth);
                return close (3.2, 4200, 0.2);
            }
            case 2: // CLIMB: the chord assembling itself from the bottom up
            {
                const int K = 11; std::vector<VoiceSpec> v;
                for (int k = 0; k < K; ++k)
                {
                    VoiceSpec q; q.saw = 0.62f; q.pulse = 0.45f; q.sub = k < 2 ? 0.12f : 0.15f; q.res = 0.13f; q.seed = rng.next(); const double in = 0.86 * L * std::pow ((double) k / K, 0.82) + (k ? rng.range (-0.1f, 0.1f) * beat : 0), atk = rng.range (0.35f, 0.9f) * std::min (1.0, L / 5); const Wander dr (rng.next(), 0.3), pw (rng.next(), 0.23); const double cs = 3 + 9 * s.motion;
                    q.ctl = [=, this] (double t) { NoteCtl c; const double e = smooth ((t - in) / atk); const double m = line (t, 0.4, [k] (const Seg& g) { return (double) g.ladder[(size_t) std::min (k, (int) g.ladder.size() - 1)]; }); c.hz = hz (m, cs * dr.at (t)); const double u = U (t);
                        c.amp = (float) (e * (0.45 + 0.55 * u) * 0.5 * (k == 0 ? 0.6 : 1.0) * std::pow (0.97, k) * gate (t)); c.cut = (float) (xlerp (420, 1700 + 3600 * A, std::pow (u, 1.15)) * std::pow (c.hz / 260, 0.45) * (0.7 + 0.5 * std::exp (-std::max (0.0, t - in) / 0.5))); c.pw = (float) (0.36 - 0.12 * pw.at (t)); return c; }; v.push_back (q);
                }
                JunoSetup j; j.chorus = 2; j.hpf = 65; put (renderJuno (v, t0, n, s.fs, j, rng.next()), -17, 0.30, kSynth);
                put (smearLayer (16384, 1, [=, this] (double t) { return 0.2 + 0.8 * U (t); }, [=, this] (double t) { return xlerp (800, 5200, U (t)); }, 0.7f), -22, 0.25, kClip);
                put (noiseLayer ([=, this] (double t) { return std::pow (U (t), 2); }, [=, this] (double t) { return xlerp (500, 2000, U (t)); }, 1.2, 0.03, 0.1), -36, 0.3, kNoise); return close (3.8, 3800, 0.3);
            }
            case 3: // NOISE: tuning across a radio until the chord comes in
            {
                const Wander radio (rng.next(), 5.5), slow (rng.next(), 0.8); auto sig = [=, this] (double t) { const double u = U (t), f = 0.5 + 0.5 * radio.at (t); return (0.10 + 0.90 * std::pow (u, 1.4)) * (1 - (0.55 - 0.35 * u) * f * f) * (0.85 + 0.15 * slow.at (t)); };
                put (noiseLayer (sig, [=, this] (double t) { return xlerp (190, 1200 + 1500 * A, std::pow (U (t), 1.15)) * std::pow (2.0, 0.25 * slow.at (t)); }, 1.15, 0.05, 0.30), -19, 0.16, kNoise);
                put (noiseLayer ([=, this] (double t) { return std::pow (U (t), 1.2) * (0.7 + 0.3 * slow.at (t * 1.7)); }, [=, this] (double t) { return xlerp (300, 1100, U (t)); }, 1.5, 0.007, 0.004), -21, 0.4, kNoise);
                put (smearLayer (16384, 1, [=, this] (double t) { return std::pow (U (t), 1.6); }, [=, this] (double t) { return xlerp (700, 5000, U (t)); }, 0.8f), -22, 0.3, kClip);
                put (pad ([=, this] (double t, int) { return std::pow (U (t), 2.4); }, [=, this] (double t, int) { return xlerp (260, 2600, U (t)); }, 0.7f, 0.3f, 0.4f, 1, 0.4, 0.3), -25, 0.35, kSynth); return close (3.4, 3300, 0.35);
            }
            case 4: // ENDLESS: a line that keeps climbing the chord and never gets there
            {
                const int V = 7; std::vector<VoiceSpec> v; const double r0 = 1.1, r1 = 1.5 + 1.6 * A; const uint64_t sh = rng.next();
                for (int k = 0; k < V; ++k)
                {
                    VoiceSpec q; q.saw = 0.4f; q.pulse = 0.55f; q.sub = 0.12f; q.res = 0.15f; q.seed = rng.next(); const Wander dr (rng.next(), 0.35); const double off = (double) k / V + 0.013 * (double) (sh % 7);
                    q.ctl = [=, this] (double t) { NoteCtl c; const auto& lad = segs[segAt (t)].ladder; const int K = (int) lad.size(); const double u = U (t), x = t / beat, steps = r0 * x + (r1 - r0) * x * 0.5 * u; double p = std::fmod (off * K + steps, (double) K); if (p < 0) p += K; const int i = (int) p; const double f = p - i, m0 = lad[(size_t) i], m1 = lad[(size_t) std::min (i + 1, K - 1)];
                        c.hz = hz (lerp (m0, m1, smooth ((f - 0.62) / 0.38)), (3 + 8 * s.motion) * dr.at (t)); const double ctr = xlerp (240, 460, u), o = std::log2 (c.hz / ctr) / 1.05, bell = std::exp (-0.5 * o * o), edge = clamp01 (p / 0.7) * clamp01 ((K - 0.3 - p) / 0.7);
                        c.amp = (float) (0.75 * bell * edge * (0.22 + 0.78 * std::pow (u, 1.2)) * (0.72 + 0.28 * std::exp (-3.5 * f)) * gate (t)); c.cut = (float) (c.hz * lerp (2.4, 4.5 + 3 * A, u) + 420); c.pw = 0.44f; return c; }; v.push_back (q);
                }
                JunoSetup j; j.chorus = 1; j.hpf = 80; put (renderJuno (v, t0, n, s.fs, j, rng.next()), -17, 0.42, kSynth); put (smearLayer (16384, 1, [=, this] (double t) { return 0.15 + 0.85 * std::pow (U (t), 1.5); }, [=, this] (double t) { return xlerp (900, 5200, U (t)); }, 0.8f), -21, 0.3, kClip);
                put (noiseLayer ([=, this] (double t) { return std::pow (U (t), 2); }, [=, this] (double t) { return xlerp (400, 1600, U (t)); }, 1.2, 0.03, 0.12), -35, 0.3, kNoise); return close (4.0, 3800, 0.45);
            }
            case 5: // HYBRID: the reversed chord, a flutter of notes and the radio, folded together
                put (reversed (0.2 + 0.7 * A), -18, 0.12, kClip); put (plucks (flutter (0.15 * L, stop, 1.4, 6 + 4 * A, 55, 84, 0.34, 1.4), 3300, 2), -21, 0.5, kSynth);
                put (pad ([=, this] (double t, int i) { return smooth ((U (t) + 0.12 - 0.10 * i) / 0.5) * (0.35 + 0.65 * U (t)); }, [=, this] (double t, int) { return xlerp (300, 1600 + 3300 * A, std::pow (U (t), 1.4)); }, 0.7f, 0.4f, 0.55f, 2, 0.4, 0.3), -20, 0.35, kSynth);
                put (noiseLayer ([=, this] (double t) { return std::pow (U (t), 1.8); }, [=, this] (double t) { return xlerp (260, 1900, U (t)); }, 1.2, 0.03, 0.2), -27, 0.25, kNoise); return close (4.0, 3700, 0.6);
            case 6: // MARIMBA: the chord drawn out of the wood, no strokes, growing rougher as it rises
                put (woodDrone ([=, this] (double t) { return 0.12 + 0.88 * std::pow (U (t), 1.25); }, [=, this] (double t) { return 0.10 + (0.55 + 0.45 * A) * std::pow (U (t), 1.1); }), -17, 0.24, kSynth);
                put (held (Struck::marimba, 0.3, [=, this] (double t) { return 0.25 + 0.75 * std::pow (U (t), 1.2); }, [=, this] (double t) { return xlerp (900, 4600, U (t)); }), -22, 0.30, kSynth);
                put (smearLayer (32768, 1, [=, this] (double t) { return std::pow (U (t), 1.3); }, [=, this] (double t) { return xlerp (500, 2600, U (t)); }, 0.7f, 120), -27, 0.3, kClip); return close (3.2, 4200);
            case 7: // HARP: full chords strummed and left ringing, a hush of tremolo filling in behind them
            {
                std::vector<Strike> h = tremolo ([=, this] (double t) { return 6.5 + 3.0 * U (t); }, [=, this] (double t) { return 0.05 + 0.40 * std::pow (U (t), 1.7); }, 0.3, stop - 0.05); const int hits = L > 7 ? 5 : L > 3 ? 4 : 2; for (int k = 0; k < hits; ++k) { const double u = (double) k / hits; chordHit (h, L * u, 0.42 + 0.34 * u, lerp (0.045, 0.026, u)); }
                put (renderStruck (h, Struck::harp, t0, n, s.fs, cents(), 0.66 - 0.4 * A, rng.next()), -18.5, 0.42, kSynth); put (held (Struck::harp, 0.4, [=, this] (double t) { return 0.25 + 0.75 * std::pow (U (t), 1.25); }, [=, this] (double t) { return xlerp (1000, 5200, U (t)); }), -20, 0.4, kSynth);
                put (smearLayer (32768, 1, [=, this] (double t) { return std::pow (U (t), 1.5); }, [=, this] (double t) { return xlerp (600, 2800, U (t)); }, 0.8f, 130), -27, 0.35, kClip); return close (4.2, 4400);
            }
            case 8: // SCAN: a synth playing the clip's own waveform, read from the fading tail back to the pick
                put (scan ([=, this] (double t, int i) { return smooth ((U (t) + 0.15 - 0.07 * i) / 0.4) * (0.25 + 0.75 * std::pow (U (t), 1.3)); }, [=, this] (double t, int) { return xlerp (400, 2000 + 3600 * A, std::pow (U (t), 1.25)); }, [=, this] (double t, int i) { return 0.96 - 0.94 * std::pow (U (t), 0.9) + 0.03 * i * (1 - U (t)); }, 1, 0.14f), -17, 0.24, kClip);
                put (pad ([=, this] (double t, int) { return std::pow (U (t), 2); }, [=, this] (double t, int) { return xlerp (260, 1400, U (t)); }, 0.6f, 0.3f, 0.4f, 1, 0.3, 0.3), -29, 0.3, kSynth); return close (3.0, 4000, 0.12);
            case 9: // LONE: a single Juno note leaning in, joined late by the root
            {
                const auto& g = segs[0]; const auto c = rungs (g, 62, 74); const double top = c[(size_t) rng.pick ((int) c.size())]; std::vector<Phrase> a, b; for (size_t k = 0; k < segs.size(); ++k) { const auto cc = rungs (segs[k], 60, 76); double best = cc[0]; for (int m : cc) if (std::fabs (m - (k ? a.back().midi : top)) < std::fabs (best - (k ? a.back().midi : top))) best = m; a.push_back ({ segs[k].a, segs[k].b - segs[k].a + 1, k ? best : top, 0.8f }); const double s0 = std::max (segs[k].a, 0.45 * L); if (segs[k].b > s0) b.push_back ({ s0, segs[k].b - s0 + 1, (double) segs[k].root + 12, 0.55f }); }
                Buf x = solo (a, [=, this] (double t) { return xlerp (330, 1500 + 3600 * A, std::pow (U (t), 1.25)); }, 0.55f, 0.6f, 0.8, 0.3, 1); x.add (solo (b, [=, this] (double t) { return xlerp (300, 1300, U (t)); }, 0.7f, 0.3f, 0.3 * L, 0.3, 1)); x.shape ([=, this] (size_t i) { return (float) (0.12 + 0.88 * std::pow (U (t0 + i / s.fs), 1.35)); });
                put (std::move (x), -18, 0.28, kSynth); put (smearLayer (32768, 1, [=, this] (double t) { return std::pow (U (t), 2); }, [=, this] (double) { return 1600.0; }, 0.8f, 200), -30, 0.4, kClip); return close (3.4, 3600, 0.1);
            }
            case 10: // VEIL: only the clip, out of focus, coming slowly into the light
                put (smearLayer (32768, 1, [=, this] (double t) { return 0.10 + 0.90 * std::pow (U (t), 1.25); }, [=, this] (double t) { return xlerp (380, 2600 + 5000 * A, std::pow (U (t), 1.2)); }, 0.55f, 110), -18, 0.12, kClip);
                put (noiseLayer ([=, this] (double t) { return std::pow (U (t), 1.6); }, [=, this] (double t) { return xlerp (500, 1500, U (t)); }, 1.1, 0.02, 0.08), -38, 0.2, kNoise); return close (2.8, 3400);
            default: // TIDE: the chord washing in a few times, each wave reaching further up the sand
            {
                const int W = L > 7 ? 4 : 3; std::vector<double> e; for (int k = 0; k <= W; ++k) e.push_back (L * std::pow ((double) k / W, 0.9)); const auto wave = [=, this] (double t, double bias) { t = std::min (t, L - 1e-6); int k = 0; while (k + 1 < W && t >= e[(size_t) k + 1]) ++k; const double u = (t - e[(size_t) k]) / (e[(size_t) k + 1] - e[(size_t) k]), back = k ? std::exp (-(t - e[(size_t) k]) / 0.20) * std::pow ((double) k / W, 1.3) : 0; return std::max (back, std::pow (u, 1.7) * std::pow ((k + 1.0) / W, 1.3 + bias)); };
                put (smearLayer (8192, 1, [=, this] (double t) { return wave (t, 0); }, [=, this] (double t) { return 420 + (1600 + 3800 * A) * wave (t, 0.5); }, 0.8f, 110), -18, 0.16, kClip); put (pad ([=, this] (double t, int i) { return i < 1 + (int) (U (t) * 5.5) ? wave (t, 0.3) : 0.0; }, [=, this] (double t, int) { return 300 + 1900 * wave (t, 0.6); }, 0.65f, 0.35f, 0.3f, 1, 0.3, 0.2), -24, 0.3, kSynth); return close (1.7, 3500);
            }
        }

        const double dens = A; const Wander w1 (rng.next(), 0.10), w2 (rng.next(), 0.16);
        switch (s.recipe)
        {
            case 0: // FREEZE: the chord held still, with the light changing on it
                put (smearLayer (32768, 1, [=, this] (double t) { return 0.86 + 0.14 * w1.at (t); }, [=, this] (double t) { return xlerp (1700, 3200 + 4200 * dens, 0.5 + 0.5 * w2.at (t)); }, 0.7f), -18, 0.28, kClip); put (smearLayer (32768, 0.5, [=, this] (double t) { return 0.8 + 0.2 * w2.at (t); }, [=, this] (double) { return 520.0; }, 0.35f, 45), -26, 0.1, kClip);
                put (pad ([=, this] (double t, int i) { return 0.55 + 0.35 * w1.at (t * 0.8 + i * 9); }, [=, this] (double t, int i) { return 700 + 1000 * dens * (1 + w2.at (t + i * 5)); }, 0.7f, 0.25f, 0.5f, 1, 0.5, 0.35), -24, 0.35, kSynth); return close (5.0, 3400, 0.25);
            case 1: // BOWED: every note swelling in its own time, as if a small string section were breathing
            {
                std::array<std::array<double, 2>, 6> per; for (auto& p : per) { p[0] = beat * rng.range (3.2f, 7.5f); p[1] = rng.u() * p[0]; } auto bow = [=, this] (double t, int i) { const double x = std::sin (kPi * (t + per[(size_t) i][1]) / per[(size_t) i][0]); return 0.14 + 0.86 * std::pow (x * x, 1.35); };
                put (pad (bow, [=, this] (double t, int i) { return 380 + (1500 + 2900 * dens) * std::pow (bow (t, i), 1.4); }, 0.55f, 0.6f, 0.3f, 1, 0.45, 0.45, 6.5, 80), -18, 0.42, kSynth);
                put (smearLayer (32768, 1, [=, this] (double t) { return 0.35 + 0.65 * bow (t, 2); }, [=, this] (double t) { return 1500 + 4200 * bow (t, 3); }, 0.6f), -20.5, 0.35, kClip); put (noiseLayer ([=, this] (double t) { return bow (t, 4); }, [=, this] (double) { return 1500.0; }, 0.9, 0.03, 0.15), -38, 0.3, kNoise); return close (4.2, 3600, 0.15);
            }
            case 2: // SHIMMER: the chord's reflection an octave up, and small notes falling through it
            {
                put (smearLayer (16384, 2, [=, this] (double t) { return 0.75 + 0.25 * w1.at (t); }, [=, this] (double t) { return 4600 + 2200 * w2.at (t); }, 0.95f, 160), -21, 0.5, kClip); put (smearLayer (32768, 1, [=, this] (double) { return 0.9; }, [=, this] (double) { return 3200.0; }, 0.7f, 120), -22, 0.35, kClip);
                std::vector<Ev> ev; for (double t = t0; t < stop;) { const auto& g = segs[segAt (t)]; std::vector<int> c; for (int m : g.ladder) if (m >= 64 && m <= 91) c.push_back (m); const int run = rng.u() < 0.3f ? 2 + rng.pick (4) : 1; int i = rng.pick ((int) c.size()); double x = t; for (int k = 0; k < run; ++k) { ev.push_back ({ x, (double) c[(size_t) i], rng.range (0.25f, 0.9f), rng.range (0.35f, 1.0f), rng.range (0.012f, 0.035f) }); i = std::max (0, std::min ((int) c.size() - 1, i + (rng.u() < 0.7f ? -1 : 1))); x += rng.range (0.07f, 0.14f); } t = x + rng.range (0.4f, 1.5f) / (0.7 + 3.0 * dens); }
                put (plucks (ev, 3600, 2), -21, 0.75, kSynth); return close (6.5, 4300, 0.1);
            }
            case 3: // DRONE: root and fifth, two of each, leaning against one another
            {
                std::vector<VoiceSpec> v; const Wander open (rng.next(), 0.07);
                for (int k = 0; k < 6; ++k)
                { VoiceSpec q; q.saw = 0.9f; q.pulse = 0.2f; q.sub = k < 2 ? 0.14f : 0.2f; q.res = 0.2f; q.seed = rng.next(); const Wander dr (rng.next(), 0.2), lv (rng.next(), 0.13); const double det = (k & 1 ? 1 : -1) * (1.6 + 3.2 * s.motion);
                  q.ctl = [=, this] (double t) { NoteCtl c; c.hz = hz (line (t, 0.7, [k] (const Seg& g) { return (double) (k < 2 ? g.root : k < 4 ? g.root + 12 : g.fifth + 12); }), det + 3 * dr.at (t)); c.amp = (float) ((k < 2 ? 0.42 : k < 4 ? 0.5 : 0.45) * (0.72 + 0.28 * lv.at (t)) * breath (t, 0.25, 0.3)); c.cut = (float) (320 + (700 + 2100 * dens) * std::pow (0.5 + 0.5 * open.at (t + k * 1.3), 1.5)); c.pw = 0.4f; return c; }; v.push_back (q); }
                JunoSetup j; j.chorus = 1; j.hpf = 38; put (renderJuno (v, t0, n, s.fs, j, rng.next()), -17.5, 0.2, kSynth); put (smearLayer (32768, 0.5, [=, this] (double t) { return 0.75 + 0.25 * w1.at (t); }, [=, this] (double t) { return 1500 + 800 * w2.at (t); }, 0.5f, 60), -21, 0.25, kClip); put (smearLayer (32768, 1, [=, this] (double t) { return 0.5 + 0.5 * w2.at (t); }, [=, this] (double) { return 4200.0; }, 0.9f, 300), -23.5, 0.5, kClip);
                put (noiseLayer ([=, this] (double t) { return 0.7 + 0.3 * w1.at (t); }, [=, this] (double) { return 700.0; }, 1.0, 0.03, 0.2), -38, 0.2, kNoise); return close (4.6, 2800, 0.3);
            }
            case 4: // AIR: breath with the chord inside it
            {
                const double br = beat * s.beatsPerBar * (rng.u() < 0.5f ? 1.0 : 0.75), ph = rng.u(); auto lung = [=, this] (double t) { const double x = std::sin (kPi * (t / br + ph)); return 0.30 + 0.70 * std::pow (x * x, 1.2) * (0.9 + 0.1 * w1.at (t)); };
                put (noiseLayer (lung, [=, this] (double t) { return 650 + (500 + 900 * dens) * lung (t); }, 1.1, 0.035, 0.22), -20, 0.25, kNoise); put (noiseLayer ([=, this] (double t) { return 0.5 + 0.5 * lung (t + 0.4 * br); }, [=, this] (double t) { return 620 + 260 * w2.at (t); }, 1.3, 0.006, 0.003), -20, 0.45, kNoise);
                put (smearLayer (16384, 1, [=, this] (double t) { return 0.4 + 0.6 * lung (t); }, [=, this] (double t) { return 1700 + 3600 * lung (t); }, 0.95f, 180), -21, 0.45, kClip); put (pad ([=, this] (double t, int) { return 0.3 + 0.7 * lung (t); }, [=, this] (double t, int) { return 450 + 1200 * lung (t); }, 0.6f, 0.3f, 0.3f, 1, 0.5, 0.35), -25, 0.4, kSynth); return close (4.8, 3600, 0.2);
            }
            case 5: // DRIFT: fragments of the clip turning over in the current, with quick little runs of notes
            {
                std::vector<Grain> gs; for (double t = t0; t < stop;) { const auto& in = segs[segAt (t)].c->info; const double dur = rng.range (0.6f, 2.0f), z = rng.u(); Grain g { t, dur, in.onset + rng.range (0.0f, (float) std::max (0.2, std::min (1.6, in.sustainEnd - in.onset - 0.3))), z < 0.16 ? 2.0 : z > 0.82 ? 0.5 : 1.0, rng.range (-0.85f, 0.85f), rng.range (0.35f, 1.0f), rng.u() < 0.45f, rng.range (2200.0f, 7000.0f) }; if (g.rate == 2.0) g.g *= 0.5f; gs.push_back (g); t += rng.range (0.6f, 1.4f) / (1.1 + 2.6 * dens); }
                put (grains (gs), -18.5, 0.45, kClip); put (smearLayer (32768, 1, [=, this] (double t) { return 0.7 + 0.3 * w1.at (t); }, [=, this] (double) { return 2600.0; }, 0.8f), -25, 0.3, kClip);
                std::vector<Ev> ev; for (double t = t0 + 0.4; t < stop;) { const auto& g = segs[segAt (t)]; std::vector<int> c; for (int m : g.ladder) if (m >= 55 && m <= 84) c.push_back (m); int i = rng.pick ((int) c.size()); const int run = 3 + rng.pick (6), dir = rng.u() < 0.5f ? 1 : -1; double x = t, gap = rng.range (0.085f, 0.15f); for (int k = 0; k < run; ++k) { ev.push_back ({ x, (double) c[(size_t) i], (float) ((0.35 + 0.5 * std::sin (kPi * (k + 0.5) / run)) * rng.range (0.7f, 1.0f)), rng.range (0.16f, 0.4f), rng.range (0.010f, 0.026f) }); i += rng.u() < 0.75f ? dir : -dir; if (i < 0) i = 1 % (int) c.size(); if (i >= (int) c.size()) i = std::max (0, (int) c.size() - 2); x += gap * rng.range (0.85f, 1.2f); gap *= rng.range (0.93f, 1.12f); } t = x + rng.range (0.6f, 2.4f) / (0.6 + 1.6 * dens); }
                put (plucks (ev, 3000, 1), -21, 0.6, kSynth); return close (4.4, 3700, 0.5);
            }
            case 6: // MARIMBA: a drone of wood: the bars never struck, only kept moving
            {
                const Wander sw (rng.next(), 0.14); put (woodDrone ([=, this] (double t) { return 0.80 + 0.20 * sw.at (t); }, [=, this] (double t) { return clamp01 (0.38 + 0.45 * dens + 0.22 * w2.at (t)); }), -18, 0.26, kSynth);
                put (held (Struck::marimba, 0.3, [=, this] (double t) { return 0.75 + 0.25 * w1.at (t); }, [=, this] (double t) { return 2500 + 1300 * w2.at (t); }), -23, 0.30, kSynth); put (smearLayer (32768, 1, [=, this] (double t) { return 0.7 + 0.3 * w1.at (t); }, [=, this] (double) { return 1700.0; }, 0.7f, 110), -27, 0.3, kClip); return close (3.6, 4000);
            }
            case 7: // HARP: a full chord rolled across the strings every other bar, ringing over its own sustain
            {
                const double bar = beat * s.beatsPerBar; const Wander sw (rng.next(), 0.2); std::vector<Strike> h = tremolo ([=, this] (double t) { return 5.6 + 0.8 * w1.at (t); }, [=, this] (double t) { return (0.05 + 0.13 * dens) * (0.6 + 0.4 * sw.at (t)); }, t0, stop); for (long b = (long) std::floor (t0 / bar); b * bar < stop; b += 2) if (b * bar >= t0) chordHit (h, b * bar, 0.46, 0.055);
                put (renderStruck (h, Struck::harp, t0, n, s.fs, cents(), 0.72 - 0.35 * dens, rng.next()), -19.5, 0.48, kSynth); put (held (Struck::harp, 0.45, [=, this] (double t) { return 0.66 + 0.34 * sw.at (t * 1.2); }, [=, this] (double t) { return 2300 + 1300 * w2.at (t); }), -20.5, 0.42, kSynth); put (smearLayer (32768, 1, [=, this] (double t) { return 0.7 + 0.3 * w2.at (t); }, [=, this] (double) { return 1900.0; }, 0.8f, 130), -27, 0.35, kClip); return close (4.8, 4100);
            }
            case 8: // SCAN: the clip's own waveform held as a pad, the reading point wandering through it
                put (scan ([=, this] (double t, int i) { return 0.6 + 0.4 * w1.at (t * 1.3 + i * 7); }, [=, this] (double t, int i) { return (800 + 2100 * dens) * std::pow (2.0, 1.05 * w2.at (t * 1.2 + i * 4)); }, [=, this] (double t, int i) { return 0.38 + 0.40 * w2.at (t * 1.1 + i * 3) + 0.14 * w1.at (t * 3); }, 1, 0.12f), -18.5, 0.26, kClip); return close (3.8, 3800, 0.15);
            case 9: // LONE: one Juno line finding its way, with long rests
            {
                std::vector<Phrase> ph; double t = t0; const auto c0 = rungs (segs[segAt (t0)], 59, 77); double m = c0[c0.size() / 2]; while (t < stop) { const auto c = rungs (segs[segAt (t + 0.05)], 57, 79); size_t near = 0; for (size_t i = 0; i < c.size(); ++i) if (std::fabs (c[i] - m) < std::fabs (c[near] - m)) near = i; const float z = rng.u(); int step = z < 0.10f ? 0 : z < 0.42f ? -1 : z < 0.72f ? 1 : z < 0.86f ? 2 : -2; if ((long) near + step < 0 || (long) near + step >= (long) c.size()) step = -step; /* steps and small leaps, seldom the same note twice */ m = c[(size_t) std::max (0, std::min ((int) c.size() - 1, (int) near + step))]; double len = beat * (1 + rng.pick (4)) * (rng.u() < 0.3f ? 0.5 : 1); const double w = segs.size() > 1 ? segs[segAt (t + 0.05)].b - wrap (t) : 1e9; if (w > 0.2) len = std::min (len, w); ph.push_back ({ t, len, m, rng.range (0.55f, 0.85f) }); t += len + (rng.u() < 0.42 - 0.3 * dens ? beat * (1 + rng.pick (3)) : 0.0); }
                put (solo (ph, [=, this] (double x) { return (900 + 1900 * dens) * (1 + 0.35 * w1.at (x)); }, 0.45f, 0.65f, 0.28, 0.5, 1), -19.5, 0.5, kSynth); put (smearLayer (32768, 1, [=, this] (double x) { return 0.7 + 0.3 * w2.at (x); }, [=, this] (double) { return 1400.0; }, 0.8f, 110), -26.5, 0.3, kClip); return close (4.6, 3500);
            }
            case 10: // VEIL: hardly there: the clip far off, and two held notes
                put (smearLayer (32768, 1, [=, this] (double t) { return 0.62 + 0.38 * w1.at (t); }, [=, this] (double t) { return (1100 + 1800 * dens) * std::pow (2.0, 0.6 * w2.at (t)); }, 0.8f, 190), -20, 0.32, kClip); put (pad ([=, this] (double t, int i) { return i == 0 ? 0.8 : i == 3 ? 0.55 + 0.45 * w2.at (t) : 0.0; }, [=, this] (double, int) { return 520.0; }, 0.55f, 0.25f, 0.25f, 1, 0.8, 0.3), -26, 0.25, kSynth); return close (4.2, 3000);
            default: // TIDE: the chord rolls in, draws back almost to silence, and rolls in again
            {
                const double per = beat * s.beatsPerBar * (dens > 0.75 ? 1 : 2), off = 0.0; const Wander size (rng.next(), 0.9 / per); const auto wave = [=, this] (double t, double lag) { double x = std::fmod ((t - off - lag) / per, 1.0); if (x < 0) x += 1; return (x < 0.45 ? std::pow (smooth (x / 0.45), 1.5) : std::pow (1 - smooth ((x - 0.45) / 0.55), 1.6)) * (0.82 + 0.18 * size.at (t)); };
                put (smearLayer (16384, 1, [=, this] (double t) { return wave (t, 0); }, [=, this] (double t) { return 500 + (1700 + 2600 * dens) * wave (t, 0); }, 0.85f, 90), -19, 0.25, kClip); put (pad ([=, this] (double t, int i) { return wave (t, 0.045 * i * per); }, [=, this] (double t, int i) { return 320 + 1700 * wave (t, 0.045 * i * per); }, 0.6f, 0.4f, 0.3f, 1, 0.4, 0.25), -23, 0.3, kSynth); return close (3.0, 3500);
            }
        }
    }

    const Settings s; const std::vector<Chord>& chords; Rng rng; bool riser = true; double L = 1, beat = 0.5, t0 = 0; size_t n = 0;
};
} // namespace bnw
