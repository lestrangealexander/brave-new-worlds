// Developer tool: a user in a hurry. Audio runs on its own thread while clips, knobs, cards and playback change
// at random and the host asks for the session from a third thread. Best run from a ThreadSanitizer build.
//   BNWStress [seconds] [seed]
#include "PluginProcessor.h"
#include <cmath>
#include <thread>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui; const double seconds = argc > 1 ? std::atof (argv[1]) : 20.0; juce::Random rng (argc > 2 ? std::atoi (argv[2]) : 1);
    constexpr double fs = 48000.0; auto proc = std::make_unique<BraveNewWorldsProcessor>(); proc->setPlayConfigDetails (2, 2, fs, 256); proc->prepareToPlay (fs, 256);
    const auto chord = [&] { const int root = 40 + rng.nextInt (12); bnw::Buf b ((size_t) ((0.3 + rng.nextDouble() * 0.9) * fs)); for (int step : { 0, 7, 12, rng.nextBool() ? 15 : 16 }) for (int h = 1; h < 8; ++h) { const double w = juce::MathConstants<double>::twoPi * 440.0 * std::pow (2.0, (root + step - 69) / 12.0) * h / fs; for (size_t i = 0; i < b.size(); ++i) { const auto v = (float) (0.08 / h * std::exp (-2.0 * (double) i / fs) * std::sin (w * (double) i)); b.l[i] += v; b.r[i] += v; } } return b; };
    std::atomic<bool> quit { false }; std::atomic<int> bad { 0 }; std::atomic<float> loudest { 0 }; std::atomic<double> slowest { 0 };
    std::thread audio ([&] { juce::Random r (99); juce::MidiBuffer midi; while (! quit.load()) { const int n = 16 + r.nextInt (240); juce::AudioBuffer<float> b (2, n); b.clear(); const auto t = juce::Time::getHighResolutionTicks(); proc->processBlock (b, midi); const double took = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t); if (took > slowest.load()) slowest.store (took); for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) if (! std::isfinite (b.getSample (c, i))) ++bad; loudest.store (juce::jmax (loudest.load(), b.getMagnitude (0, n))); std::this_thread::sleep_for (std::chrono::microseconds (1000)); } });
    std::thread host ([&] { while (! quit.load()) { juce::MemoryBlock m; proc->getStateInformation (m); if (m.isEmpty()) ++bad; std::this_thread::sleep_for (std::chrono::milliseconds (170)); } });
    const auto knob = [&] (const char* id, float v) { proc->apvts.getParameter (id)->setValueNotifyingHost (v); }; const auto t0 = juce::Time::getMillisecondCounterHiRes(); int did = 0; juce::MemoryBlock saved; proc->addClip (chord(), fs, "First"); knob (ParamIDs::bars[0], 0.0f); knob (ParamIDs::bars[1], 0.0f); proc->getStateInformation (saved);
    while (juce::Time::getMillisecondCounterHiRes() - t0 < seconds * 1000.0)
    {
        ++did; const int card = proc->session().page[(size_t) proc->mode()] * 6 + rng.nextInt (6);
        switch (rng.nextInt (21))
        {
            case 0: proc->addClip (chord(), fs, "Clip", rng.nextBool() ? -1 : rng.nextInt (7)); break;
            case 1: if (proc->session().clips.size() > 2 || rng.nextInt (4) == 0) proc->removeClip (rng.nextInt (juce::jmax (1, (int) proc->session().clips.size()))); break;
            case 2: proc->toggleNote (0, rng.nextInt (12)); break;
            case 3: proc->moveDivider (rng.nextInt (5), rng.nextDouble() * proc->totalBeats()); break;
            case 4: proc->regenerate(); break;
            case 5: proc->setPage (rng.nextInt (2)); break;
            case 6: proc->toggleLock (card); break;
            case 7: case 8: proc->toggleStack (card); break;
            case 9: proc->setCardGain (card, rng.nextFloat() * 20.0f - 14.0f); break;
            case 10: case 11: case 12: proc->togglePlay (card); break;
            case 13: proc->stopPlaying(); break;
            case 14: case 18: case 19: case 20: { const char* ids[] = { ParamIDs::intensity, ParamIDs::density, ParamIDs::drive, ParamIDs::filter, ParamIDs::phaser, ParamIDs::chorus, ParamIDs::reverb, ParamIDs::delay, ParamIDs::delayTime, ParamIDs::output, ParamIDs::autoGain, ParamIDs::bypass }; knob (ids[rng.nextInt (12)], rng.nextFloat()); break; }
            case 15: if (rng.nextInt (3) == 0) knob (ParamIDs::mode, (float) rng.nextInt (2)); break;
            case 16: if (proc->isCapturing()) proc->finishCapture(); else proc->startCapture(); break;
            case 17: if (rng.nextInt (6) == 0) proc->setStateInformation (saved.getData(), (int) saved.getSize()); break;
        }
        juce::MessageManager::getInstance()->runDispatchLoopUntil (1 + rng.nextInt (rng.nextInt (8) == 0 ? 900 : 40));
    }
    quit.store (true); audio.join(); host.join(); const auto t1 = juce::Time::getMillisecondCounterHiRes(); proc.reset(); const double closing = juce::Time::getMillisecondCounterHiRes() - t1;
    std::printf ("%d actions, loudest %.2f, slowest block %.2f ms, closed mid-render in %.0f ms, %d bad\n", did, (double) loudest.load(), slowest.load() * 1000.0, closing, bad.load()); return bad.load() == 0 && loudest.load() > 0.01f && loudest.load() < 8.0f ? 0 : 1;
}
