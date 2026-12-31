// ============================================================================
// PnordeHelpers.h - v1.0.0 a few helper threads for work that can be split (Mac and Linux)
// ============================================================================
// WHAT IT DOES
//   The window of PNORDE belongs to the same thread as the window of the DAW. While PNORDE puts a picture together, the DAW has
//   to wait. A new picture of HPPD changes every point of the window, so here a few helpers do that together.
// WHO USES IT
//   PnordeOnePass.h. All PNORDE windows of a program share the same helpers.
// HOW IT WORKS
//   share(count, work) calls work(0), work(1) ... Whoever is free takes the next number, the caller too. It comes back when all
//   of it is done. Between two jobs the helpers sleep.
//   Only a part of the processor is used, because the DAW needs the rest for the music: with 4 cores one helper, never more
//   than `most`. With 2 cores there is none, and the caller does it alone.
// BE CAREFUL
//   work() runs in several threads at once: it may only write to what belongs to its number, or to its `who`.
//   Never use it for anything that has to do with the notes.
// ============================================================================
#pragma once
#include <juce_core/juce_core.h>
#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

class PnordeHelpers
{
public:
    static constexpr int most = 3;
    PnordeHelpers() : PnordeHelpers(juce::jlimit(0, most, juce::SystemStats::getNumPhysicalCpus() / 2 - 1)) {}
    explicit PnordeHelpers(int count)
    {
        for (int i = 0; i < count; ++i) helpers.push_back(std::make_unique<Helper>(*this, i + 1));
        for (auto& h : helpers) h->startThread(juce::Thread::Priority::high);      // somebody waits for them
    }
    ~PnordeHelpers()
    {
        { const std::lock_guard<std::mutex> l(lock); closing = true; }
        wake.notify_all();
        for (auto& h : helpers) h->stopThread(-1);
    }
    int count() const noexcept { return static_cast<int>(helpers.size()); }

    // who: 0 is the caller, 1 ... most are the helpers.
    void share(int count, const std::function<void(int number, int who)>& work)
    {
        const std::unique_lock<std::mutex> mine(oneJob, std::try_to_lock);
        if (count < 2 || helpers.empty() || !mine.owns_lock()) { for (int i = 0; i < count; ++i) work(i, 0); return; }      // or another window is at it
        { const std::lock_guard<std::mutex> l(lock); job = &work; size = count; next = 0; ++jobNumber; }
        wake.notify_all();
        for (int i = next++; i < count; i = next++) work(i, 0);
        std::unique_lock<std::mutex> l(lock);
        done.wait(l, [this] { return busy == 0; });                      // somebody may still have the last ones in hand
        job = nullptr;
    }

private:
    struct Helper final : juce::Thread
    {
        Helper(PnordeHelpers& o, int number) : Thread("PNORDE picture " + juce::String(number)), owner(o), who(number) {}
        ~Helper() override { stopThread(-1); }
        void run() override { owner.help(who); }
        PnordeHelpers& owner; int who;
    };
    // What a helper does all its life: sleep until there is a job, take part in it, sleep again.
    void help(int who)
    {
        int seen = 0;
        std::unique_lock<std::mutex> l(lock);
        for (;;)
        {
            wake.wait(l, [&] { return closing || jobNumber != seen; });
            if (closing) return;
            seen = jobNumber;
            if (job == nullptr) continue;                                // too late, the others have done it
            const auto& work = *job; const int all = size;
            ++busy;
            l.unlock();
            for (int i = next++; i < all; i = next++) work(i, who);
            l.lock();
            if (--busy == 0) done.notify_all();
        }
    }
    std::vector<std::unique_ptr<Helper>> helpers;
    std::mutex oneJob, lock;                                             // lock: for everything below
    std::condition_variable wake, done;
    const std::function<void(int, int)>* job = nullptr;
    int size = 0, jobNumber = 0, busy = 0; bool closing = false;         // busy: helpers that are at work
    std::atomic<int> next { 0 };                                         // the number that nobody has taken yet
};
