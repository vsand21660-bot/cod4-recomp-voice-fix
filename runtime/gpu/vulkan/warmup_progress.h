#pragma once
// How far the pipeline warm-up has got, for the counter the app shows ("shader
// 99%", and "Shaders: 712 / 703 (101%)" in the expanded card). No device in it
// (tests/warmup_progress_test.cpp); renderer_pipelines.cpp keeps one.
//
// The counter was two numbers that did not count the same thing. The total was
// the pipelines put on the warm-up's queues; the done count was the ones a
// worker had compiled, plus -- stored over it once the recorded list had been
// walked -- the ones built before the first frame, which no queue had ever
// held. So a run that built nine before its first frame and queued 703 showed
// 712 of 703. And a pipeline a worker found built already (a draw's twin of
// one on the recorded list that the scheduler had not reached: queued twice,
// compiled once), built by another thread, whose shaders were not both loaded,
// or refused by the driver, was queued and never counted: a counter that
// stops one short for the rest of the run.
//
// Here both numbers count the same thing, one item at a time. An item is
// expected when it is put on a queue (or is built at once, before the first
// frame), and finished when the warm-up has dealt with it, however it came
// out. Settling is the last thing a worker does with an item it has taken, on
// every path out (Settling), so a queue that has been emptied has finished
// all it was given: done reaches the total. The total can grow in a run (a
// level the player has not been in asks for its pipelines when it is entered)
// and the counter goes down with it; it never shows more done than the total.
#include <atomic>
#include <cstdint>

namespace vk::progress
{
    class WarmupProgress
    {
    public:
        struct Counts
        {
            uint32_t total = 0;
            uint32_t done = 0;
        };

        // [n] pipelines the warm-up has been given to get through.
        void Expect(uint32_t n = 1) { total_.fetch_add(n, std::memory_order_release); }

        // [n] of them dealt with: built, there already, or not to be built.
        void Finish(uint32_t n = 1) { done_.fetch_add(n, std::memory_order_release); }

        // Done is read before the total: an item is expected before it can be
        // finished, so the total read second is at least what the done count
        // read first was counting; and it is held there all the same.
        Counts Read() const
        {
            const uint32_t done = done_.load(std::memory_order_acquire);
            const uint32_t total = total_.load(std::memory_order_acquire);
            return { total, done < total ? done : total };
        }

    private:
        std::atomic<uint32_t> total_{ 0 };
        std::atomic<uint32_t> done_{ 0 };
    };

    // An item a worker has taken off a queue: finished when [Done] says so
    // (as soon as its pipeline is there, before the worker's pause), and in
    // any case when the worker leaves the item behind, by whatever way.
    class Settling
    {
    public:
        explicit Settling(WarmupProgress& progress) : progress_(progress) {}
        Settling(const Settling&) = delete;
        Settling& operator=(const Settling&) = delete;
        ~Settling() { Done(); }

        void Done()
        {
            if (settled_) return;
            settled_ = true;
            progress_.Finish();
        }

    private:
        WarmupProgress& progress_;
        bool settled_ = false;
    };
}
