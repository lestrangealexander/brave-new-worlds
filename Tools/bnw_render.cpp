// Developer tool: hear a clip and render recipes to 24-bit WAV, with the same engine the plugin uses.
//   bnw_render hear clip.wav ...
//   bnw_render riser|texture <recipe 0-5> out.wav clip.wav[:beats] ... [--bpm 84] [--bars 2] [--seed 1] [--amount .6] [--open] [--fs 48000]
//              [--clip .7] [--synth .45] [--noise .3] [--space .62] [--motion .38] [--tone .55]
#include "../Source/engine/Engine.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
using namespace bnw;

static bool readWav (const std::string& p, Buf& b, double& fs)
{
    std::ifstream f (p, std::ios::binary); std::vector<uint8_t> d ((std::istreambuf_iterator<char> (f)), {}); if (d.size() < 44 || std::memcmp (d.data(), "RIFF", 4)) return false;
    auto u16 = [&] (size_t o) { return (unsigned) (d[o] | d[o + 1] << 8); }; auto u32 = [&] (size_t o) { return (uint32_t) (d[o] | d[o + 1] << 8 | d[o + 2] << 16 | (uint32_t) d[o + 3] << 24); };
    unsigned fmt = 1, ch = 2, bits = 16; for (size_t o = 12; o + 8 <= d.size();)
    {
        const size_t len = u32 (o + 4), q = o + 8; if (! std::memcmp (&d[o], "fmt ", 4)) { fmt = u16 (q); ch = u16 (q + 2); fs = u32 (q + 4); bits = u16 (q + 14); if (fmt == 0xFFFE) fmt = u16 (q + 24); }
        if (! std::memcmp (&d[o], "data", 4))
        {
            const size_t bytes = bits / 8, n = std::min (len, d.size() - q) / (bytes * ch); b = Buf (n);
            for (size_t i = 0; i < n; ++i) for (unsigned c = 0; c < ch && c < 2; ++c) { const uint8_t* s = &d[q + (i * ch + c) * bytes]; float v = 0; if (fmt == 3 && bits == 32) std::memcpy (&v, s, 4); else if (bits == 16) v = (int16_t) (s[0] | s[1] << 8) / 32768.0f; else if (bits == 24) v = ((int32_t) (s[0] << 8 | s[1] << 16 | (uint32_t) s[2] << 24) >> 8) / 8388608.0f; else if (bits == 32) { int32_t x; std::memcpy (&x, s, 4); v = x / 2147483648.0f; } (c ? b.r : b.l)[i] = v; }
            if (ch == 1) b.r = b.l; return n > 0;
        }
        o = q + len + (len & 1);
    }
    return false;
}
static void writeWav (const std::string& p, const Buf& b, double fs)
{
    std::ofstream f (p, std::ios::binary); const uint32_t n = (uint32_t) b.size() * 6; auto w32 = [&] (uint32_t v) { f.write ((char*) &v, 4); }; auto w16 = [&] (uint16_t v) { f.write ((char*) &v, 2); };
    f.write ("RIFF", 4); w32 (36 + n); f.write ("WAVEfmt ", 8); w32 (16); w16 (1); w16 (2); w32 ((uint32_t) fs); w32 ((uint32_t) fs * 6); w16 (6); w16 (24); f.write ("data", 4); w32 (n);
    Rng g (7); for (size_t i = 0; i < b.size(); ++i) for (float v : { b.l[i], b.r[i] }) { const int32_t x = (int32_t) std::lround (std::max (-1.0, std::min (1.0, (double) v)) * 8388607.0 + (g.u() - g.u())); const int32_t y = std::max (-8388608, std::min (8388607, x)); f.write ((char*) &y, 3); }
}
int main (int argc, char** argv)
{
    std::vector<std::string> a (argv + 1, argv + argc); if (a.size() < 2) { std::puts ("see the top of bnw_render.cpp"); return 1; }
    auto load = [] (std::string p, Chord& c, double want) { const auto colon = p.rfind (':'); if (colon != std::string::npos && colon > 1) { c.beats = std::atof (p.c_str() + colon + 1); p = p.substr (0, colon); } double fs = 0; if (! readWav (p, c.clip, fs)) { std::printf ("can't read %s\n", p.c_str()); return false; } if (want > 0 && fs != want) { std::printf ("%s is %g Hz\n", p.c_str(), fs); return false; } c.info = analyse (c.clip, fs); return true; };
    if (a[0] == "hear") { for (size_t i = 1; i < a.size(); ++i) { Chord c; if (! load (a[i], c, 0)) return 1; std::printf ("%s: %s  %+.1f cents  onset %.2f s  notes", a[i].c_str(), c.info.name.c_str(), c.info.cents, c.info.onset); static const char* nn[12] = { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" }; for (int p = 0; p < 12; ++p) if (c.info.strength[(size_t) p] > 0.05f) std::printf (" %s%s%.2f", nn[p], c.info.on[(size_t) p] ? "=" : "~", c.info.strength[(size_t) p]); std::puts (""); } return 0; }
    Settings s; s.mode = a[0] == "riser" ? Mode::riser : Mode::texture; s.recipe = std::atoi (a[1].c_str()); s.bars = s.mode == Mode::riser ? 2 : 8; const std::string out = a[2]; std::vector<std::string> clips;
    for (size_t i = 3; i < a.size(); ++i)
    {
        auto val = [&] { return std::atof (a[++i].c_str()); };
        if (a[i] == "--bpm") s.bpm = val(); else if (a[i] == "--bars") s.bars = val(); else if (a[i] == "--seed") s.seed = (uint64_t) val(); else if (a[i] == "--amount") s.amount = val(); else if (a[i] == "--open") s.openEnd = true; else if (a[i] == "--fs") s.fs = val();
        else if (a[i] == "--clip") s.clip = val(); else if (a[i] == "--synth") s.synth = val(); else if (a[i] == "--noise") s.noise = val(); else if (a[i] == "--space") s.space = val(); else if (a[i] == "--motion") s.motion = val(); else if (a[i] == "--tone") s.tone = val(); else if (a[i] == "--grit") s.grit = val(); else clips.push_back (a[i]);
    }
    std::vector<Chord> ch (clips.size()); for (size_t i = 0; i < clips.size(); ++i) if (! load (clips[i], ch[i], s.fs)) return 1;
    const auto t = std::chrono::steady_clock::now(); Renderer r (s, ch); const Buf b = r.render(); const double sec = std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count(); writeWav (out, b, s.fs);
    std::printf ("%-8s %-8s %6.2f s audio  %5.2f s to render  peak %5.1f dBFS  integrated %5.1f LUFS  loudest %5.1f LUFS\n", a[0].c_str(), recipeName (s.mode, s.recipe), b.size() / s.fs, sec, 20 * std::log10 (peak (b) + 1e-9), integrated (b, s.fs), maxMomentary (b, s.fs)); return 0;
}
