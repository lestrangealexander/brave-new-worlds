// Brave New Worlds - loops a card (or a stack) until it's stopped, without ever blocking the audio thread.
#pragma once

#include "Session.h"
#include <juce_audio_basics/juce_audio_basics.h>

namespace bnw
{
/** Everything one audition needs, mixed beforehand on the message thread. */
struct PlaySet
{
    juce::uint64 serial = 0;
    std::shared_ptr<const Buf> sound;
    bool keepPosition = false;
};

class Player
{
public:
    // ---- message thread
    void play (std::unique_ptr<PlaySet> set)
    {
        set->serial = ++lastSerial; stopAsked.store (false);
        next.exchange (set.get());
        sets.push_back (std::move (set));
        tidy();
    }
    void stop() { next.exchange (nullptr); stopAsked.store (true); }
    void tidy()
    {
        const auto oldest = oldestInUse.load();
        std::erase_if (sets, [oldest] (const std::unique_ptr<PlaySet>& s) { return s->serial < oldest; });
    }
    bool isPlaying() const { return playing.load() || next.load() != nullptr; }
    juce::int64 position() const { return shownPosition.load(); }

    // ---- audio thread
    void prepare (double fs) { fadeLen = juce::jmax (1, (int) (0.012 * fs)); }
    /** Writes the next n samples; false (and nothing written) if there is nothing to hear. */
    bool render (float* outL, float* outR, int n)
    {
        if (auto* p = next.exchange (nullptr))
        {
            fading = now; fadingPos = pos; fadeLeft = fading != nullptr ? fadeLen : 0;
            pos = p->keepPosition && now != nullptr ? pos % (juce::int64) p->sound->size() : 0;
            now = p; fadeIn = fading != nullptr && p->keepPosition ? 0 : fadeLen; ending = -1;
        }
        if (stopAsked.exchange (false) && now != nullptr && ending < 0) ending = fadeLen;
        if (now == nullptr && fading == nullptr) { playing.store (false); oldestInUse.store (seen + 1); return false; }
        for (int i = 0; i < n; ++i)
        {
            float l = 0, r = 0;
            if (now != nullptr)
            {
                float a = 1.0f;
                if (fadeIn < fadeLen) a *= (float) ++fadeIn / (float) fadeLen;
                if (ending >= 0) a *= (float) ending / (float) fadeLen;
                take (*now, pos, a, l, r);
                if (ending >= 0 && --ending < 0) { seen = now->serial; now = nullptr; }
            }
            if (fading != nullptr)
            {
                take (*fading, fadingPos, (float) fadeLeft / (float) fadeLen, l, r);
                if (--fadeLeft <= 0) { seen = juce::jmax (seen, fading->serial); fading = nullptr; }
            }
            outL[i] = l; outR[i] = r;
        }
        shownPosition.store (pos); playing.store (now != nullptr);
        oldestInUse.store (fading != nullptr ? fading->serial : now != nullptr ? now->serial : seen + 1);
        return true;
    }

private:
    static void take (const PlaySet& s, juce::int64& p, float a, float& l, float& r)
    {
        const auto i = (size_t) p; l += a * s.sound->l[i]; r += a * s.sound->r[i];
        if (++p >= (juce::int64) s.sound->size()) p = 0;
    }

    std::vector<std::unique_ptr<PlaySet>> sets;
    juce::uint64 lastSerial = 0;
    std::atomic<PlaySet*> next { nullptr };
    std::atomic<bool> stopAsked { false }, playing { false };
    std::atomic<juce::uint64> oldestInUse { 0 };
    std::atomic<juce::int64> shownPosition { 0 };
    // audio thread only
    PlaySet* now = nullptr;
    PlaySet* fading = nullptr;
    juce::int64 pos = 0, fadingPos = 0;
    juce::uint64 seen = 0;
    int fadeLen = 512, fadeIn = 0, fadeLeft = 0, ending = -1;
};
} // namespace bnw
