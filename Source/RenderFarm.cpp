// Brave New Worlds - background rendering
#include "RenderFarm.h"
#include <juce_core/juce_core.h>

namespace bnw
{
RenderFarm::RenderFarm (std::function<void (int, std::shared_ptr<const Rendered>)> whenDone) : done (std::move (whenDone))
{
    // leave the machine room to play the session: at most four workers, never more than half the cores
    const int hands = juce::jlimit (1, 4, juce::SystemStats::getNumCpus() / 2);
    for (int i = 0; i < hands; ++i) crew.emplace_back ([this] { work(); });
}

RenderFarm::~RenderFarm()
{
    {
        const std::lock_guard<std::mutex> hold (lock);
        quit = true; queue.clear();
        for (auto& j : running) j.cancel->store (true);
    }
    wake.notify_all();
    for (auto& t : crew) t.join();
}

void RenderFarm::want (std::vector<Job> jobs)
{
    {
        const std::lock_guard<std::mutex> hold (lock);
        for (auto& r : running)
        {
            const auto same = std::find_if (jobs.begin(), jobs.end(), [&r] (const Job& j) { return j.slot == r.slot && j.key == r.key; });
            if (same != jobs.end() && ! r.cancel->load()) jobs.erase (same); // already on it
            else r.cancel->store (true);
        }
        queue = std::move (jobs);
    }
    wake.notify_all();
}

bool RenderFarm::isBusyWith (int slot) const
{
    const std::lock_guard<std::mutex> hold (lock);
    return std::any_of (running.begin(), running.end(), [slot] (const Job& j) { return j.slot == slot && ! j.cancel->load(); });
}

bool RenderFarm::isIdle() const
{
    const std::lock_guard<std::mutex> hold (lock);
    return queue.empty() && running.empty();
}

void RenderFarm::work()
{
    juce::Thread::setCurrentThreadName ("Brave New Worlds render");
    const juce::ScopedNoDenormals fast;
    for (;;)
    {
        Job job;
        {
            std::unique_lock<std::mutex> hold (lock);
            wake.wait (hold, [this] { return quit || ! queue.empty(); });
            if (quit) return;
            job = queue.front(); queue.erase (queue.begin()); running.push_back (job);
        }
        std::shared_ptr<Rendered> out;
        try
        {
            cancelFlag() = job.cancel.get();
            auto made = std::make_shared<Rendered>(); made->key = job.key; made->fs = job.settings.fs; made->audio = renderCard (job.settings, *job.chords);
            made->peak = peak (made->audio); made->outline.assign (Rendered::kOutline, 0.0f);
            const auto& b = made->audio; const double per = (double) b.size() / Rendered::kOutline;
            for (int i = 0; i < Rendered::kOutline; ++i)
            {
                float m = 0; const auto from = (size_t) (i * per), to = juce::jmin (b.size(), (size_t) ((i + 1) * per) + 1);
                for (size_t k = from; k < to; ++k) m = juce::jmax (m, std::abs (b.l[k]), std::abs (b.r[k]));
                made->outline[(size_t) i] = m / juce::jmax (1.0e-6f, made->peak);
            }
            out = made;
        }
        catch (const Cancelled&) {}
        catch (const std::bad_alloc&) {}
        cancelFlag() = nullptr;
        {
            const std::lock_guard<std::mutex> hold (lock);
            std::erase_if (running, [&job] (const Job& j) { return j.cancel == job.cancel; });
        }
        if (out != nullptr && ! job.cancel->load()) done (job.slot, out);
    }
}

//==============================================================================
juce::String packClip (const Buf& b, double fs)
{
    juce::MemoryBlock raw;
    {
        const float top = juce::jmax (1.0f, peak (b)); // FLAC stops at full scale
        juce::AudioBuffer<float> a (2, (int) b.size()); for (int i = 0; i < a.getNumSamples(); ++i) { a.setSample (0, i, b.l[(size_t) i] / top); a.setSample (1, i, b.r[(size_t) i] / top); }
        std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::MemoryOutputStream> (raw, false); juce::FlacAudioFormat flac;
        auto w = flac.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (fs).withNumChannels (2).withBitsPerSample (24));
        if (w == nullptr || ! w->writeFromAudioSampleBuffer (a, 0, a.getNumSamples())) return {};
    }
    return juce::Base64::toBase64 (raw.getData(), raw.getSize());
}

bool unpackClip (const juce::String& s, Buf& b, double& fs)
{
    juce::MemoryOutputStream raw; if (! juce::Base64::convertFromBase64 (raw, s)) return false;
    juce::FlacAudioFormat flac; std::unique_ptr<juce::AudioFormatReader> r (flac.createReaderFor (new juce::MemoryInputStream (raw.getData(), raw.getDataSize(), true), true)); if (r == nullptr || r->lengthInSamples <= 0) return false;
    juce::AudioBuffer<float> a (2, (int) r->lengthInSamples); if (! r->read (&a, 0, a.getNumSamples(), 0, true, true)) return false;
    b = Buf ((size_t) a.getNumSamples()); std::copy_n (a.getReadPointer (0), a.getNumSamples(), b.l.begin()); std::copy_n (a.getReadPointer (1), a.getNumSamples(), b.r.begin()); fs = r->sampleRate; return true;
}
} // namespace bnw
