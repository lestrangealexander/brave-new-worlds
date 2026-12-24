#include "Render.h"
#include "Engine.h"

namespace bnw
{
Buf renderCard (const Settings& s, const std::vector<Chord>& c) { Renderer r (s, c); return r.render(); }
ChordInfo hearChord (const Buf& b, double fs) { return analyse (b, fs); }
double loudestMoment (const Buf& b, double fs) { return maxMomentary (b, fs); }

Buf resample (const Buf& in, double fsIn, double fsOut)
{
    if (std::abs (fsIn - fsOut) < 0.01) return in;
    const double ratio = fsOut / fsIn, cut = std::min (1.0, ratio) * 0.94; const int half = (int) std::ceil (40 / cut); Buf out ((size_t) std::floor ((double) in.size() * ratio));
    auto i0 = [] (double x) { double s = 1, t = 1; for (int k = 1; k < 25; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; }; const double norm = i0 (9.0);
    // the window is looked up, the sinc is exact
    std::vector<double> win (4097); for (int i = 0; i <= 4096; ++i) { const double r = i / 4096.0; win[(size_t) i] = i0 (9.0 * std::sqrt (std::max (0.0, 1 - r * r))) / norm; }
    for (size_t i = 0; i < out.size(); ++i)
    {
        const double x = i / ratio; const long c = (long) std::floor (x); double l = 0, r = 0;
        for (long k = c - half + 1; k <= c + half; ++k)
        { if (k < 0 || k >= (long) in.size()) continue; const double d = x - (double) k, a = kPi * d * cut, w = win[(size_t) std::min (4096.0, std::abs (d) / half * 4096.0)] * (std::abs (a) < 1e-9 ? 1.0 : std::sin (a) / a) * cut; l += w * in.l[(size_t) k]; r += w * in.r[(size_t) k]; }
        out.l[i] = (float) l; out.r[i] = (float) r;
    }
    return out;
}
} // namespace bnw
