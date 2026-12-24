// Brave New Worlds - auditions a card (or a stack) through the plugin's output, without ever blocking the audio thread.
#pragma once

#include "Session.h"
#include <juce_audio_basics/juce_audio_basics.h>

namespace bnw
{
/** Everything one audition needs, mixed beforehand on the message thread. */
struct PlaySet
{
    juce::uint64 serial = 0;
    std::shared_ptr<const Buf> wet, dry;   // the new sound; your clips, placed where they belong against it
    size_t length = 0;                     // samples until it ends (or loops)
    bool loop = false, keepPosition = false;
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
    void prepare (double fs) { fadeLen = juce::jmax (1, (int) (0.012 * fs)); mixer.reset (fs, 0.03); level.reset (fs, 0.03); }
    /** Adds the audition to what is already in the buffer. mix 0..1, gain linear. */
    void render (juce::AudioBuffer<float>& out, float mix, float gain)
    {
        const int n = out.getNumSamples(), channels = juce::jmin (2, out.getNumChannels());
        if (auto* p = next.exchange (nullptr))
        {
            fading = now; fadingPos = pos; fadeLeft = fading != nullptr ? fadeLen : 0;
            if (! (p->keepPosition && now != nullptr)) pos = 0;
            else if (p->loop && p->length > 0) pos %= (juce::int64) p->length;
            now = p; fadeIn = fading != nullptr && p->keepPosition ? 0 : fadeLen; ending = -1;
        }
        if (stopAsked.exchange (false) && now != nullptr && ending < 0) ending = fadeLen;
        mixer.setTargetValue (mix); level.setTargetValue (gain);
        if (now == nullptr && fading == nullptr)
        {
            mixer.skip (n); level.skip (n); playing.store (false); oldestInUse.store (seen + 1); return;
        }
        for (int i = 0; i < n; ++i)
        {
            const float m = mixer.getNextValue(), g = level.getNextValue();
            const float wet = std::sin (m * juce::MathConstants<float>::halfPi), dry = std::cos (m * juce::MathConstants<float>::halfPi); float l = 0, r = 0;
            if (now != nullptr)
            {
                float a = 1.0f;
                if (fadeIn < fadeLen) a *= (float) ++fadeIn / (float) fadeLen;
                if (ending >= 0) a *= (float) ending / (float) fadeLen;
                take (*now, pos, wet * a, dry * a, l, r);
                if (++pos >= (juce::int64) now->length) { if (now->loop) pos = 0; else { seen = now->serial; now = nullptr; } }
                if (ending >= 0 && --ending < 0) { if (now != nullptr) seen = now->serial; now = nullptr; }
            }
            if (fading != nullptr)
            {
                const float a = (float) fadeLeft / (float) fadeLen; take (*fading, fadingPos, wet * a, dry * a, l, r);
                if (++fadingPos >= (juce::int64) fading->length) fadingPos = fading->loop ? 0 : (juce::int64) fading->length;
                if (--fadeLeft <= 0) { seen = juce::jmax (seen, fading->serial); fading = nullptr; }
            }
            if (channels == 2) { out.getWritePointer (0)[i] += l * g; out.getWritePointer (1)[i] += r * g; }
            else if (channels == 1) out.getWritePointer (0)[i] += 0.5f * (l + r) * g;
        }
        shownPosition.store (pos); playing.store (now != nullptr);
        oldestInUse.store (fading != nullptr ? fading->serial : now != nullptr ? now->serial : seen + 1);
    }

private:
    static void take (const PlaySet& s, juce::int64 p, float wet, float dry, float& l, float& r)
    {
        const auto i = (size_t) p;
        if (s.wet != nullptr && i < s.wet->size()) { l += wet * s.wet->l[i]; r += wet * s.wet->r[i]; }
        if (s.dry != nullptr && i < s.dry->size()) { l += dry * s.dry->l[i]; r += dry * s.dry->r[i]; }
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
    juce::SmoothedValue<float> mixer { 0.7f }, level { 1.0f };
};
} // namespace bnw
