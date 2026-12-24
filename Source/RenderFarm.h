// Brave New Worlds - renders cards on background threads, most wanted first, dropping work that has gone out of date.
#pragma once

#include "Session.h"
#include <condition_variable>
#include <mutex>
#include <thread>

namespace bnw
{
class RenderFarm
{
public:
    struct Job
    {
        int slot = 0;                                      // mode * kRecipes + recipe
        juce::uint64 key = 0;
        Settings settings;
        std::shared_ptr<const std::vector<Chord>> chords;
        std::shared_ptr<std::atomic<bool>> cancel = std::make_shared<std::atomic<bool>> (false);
    };

    explicit RenderFarm (std::function<void (int slot, std::shared_ptr<const Rendered>)> whenDone);
    ~RenderFarm();

    /** Replaces the wish list, most wanted first. Work under way for a card that is still wanted as it is
        carries on; everything else is stopped or forgotten. */
    void want (std::vector<Job> jobs);
    bool isBusyWith (int slot) const;
    bool isIdle() const;

private:
    void work();
    std::function<void (int, std::shared_ptr<const Rendered>)> done;
    mutable std::mutex lock;
    std::condition_variable wake;
    std::vector<Job> queue, running;
    bool quit = false;
    std::vector<std::thread> crew;
};
} // namespace bnw
