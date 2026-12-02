// What the counter of the pipeline warm-up says (runtime/gpu/vulkan/warmup_progress.h):
// the shaders counter that read 712 of 703 (101%) in an Advanced Warfare player's
// screenshot and stood at 99% for the rest of a run in Modern Warfare 2 and 3 and
// Advanced Warfare logs (Discord C0137, aw-recomp#4, #9).
#include "warmup_progress.h"

#include <cstdio>
#include <deque>
#include <string>
#include <thread>
#include <vector>

namespace
{
    int g_failures = 0;

    void Check(bool ok, const std::string& what)
    {
        if (ok) return;
        g_failures++;
        std::printf("FAILED: %s\n", what.c_str());
    }

    using vk::progress::Settling;
    using vk::progress::WarmupProgress;

    // The app's percentage (ShaderProgress.kt does the same sum): whole percent, 100 only when done.
    uint32_t Percent(const WarmupProgress::Counts& c) { return c.total ? uint32_t(uint64_t(c.done) * 100 / c.total) : 0; }

    // What a worker does with the items it takes, whichever way each comes out: built, there already, or refused.
    enum class Way { Built, ThereAlready, ShadersGone, Refused, TwinInFlight };

    void Work(WarmupProgress& progress, std::deque<Way>& queue)
    {
        while (!queue.empty())
        {
            const Way way = queue.front();
            queue.pop_front();
            Settling settling(progress);
            if (way == Way::ThereAlready || way == Way::TwinInFlight) continue;   // the early way out
            if (way == Way::ShadersGone) continue;
            if (way == Way::Refused) { settling.Done(); continue; }
            settling.Done();   // built: counted before the worker's pause
            // (the worker's pause after a build follows here, with the item already counted)
        }
    }
}

int main()
{
    {
        // Nothing asked for: nothing to show.
        WarmupProgress progress;
        const auto c = progress.Read();
        Check(c.total == 0 && c.done == 0, "a run that has queued nothing reads 0 of 0");
    }
    {
        // aw#4: nine pipelines built before the first frame, 703 queued, all of them compiled. The counter
        // stored the nine over what the workers had counted, and read 712 of 703.
        WarmupProgress progress;
        for (int i = 0; i < 9; i++) { progress.Expect(); progress.Finish(); }
        for (int i = 0; i < 703; i++) progress.Expect();
        for (int i = 0; i < 703; i++) progress.Finish();
        const auto c = progress.Read();
        Check(c.total == 712 && c.done == 712 && Percent(c) == 100,
              "built before the first frame counts on both sides: 712 of 712, not 712 of 703 (" +
              std::to_string(c.done) + " of " + std::to_string(c.total) + ")");
    }
    {
        // A cache an older version wrote: its list names pipelines whose shaders are gone, some a draw asked for
        // as well, some the driver refuses. Every item is dealt with once, and the count reaches the total.
        WarmupProgress progress;
        std::deque<Way> queue;
        for (int i = 0; i < 300; i++) queue.push_back(Way::Built);
        for (int i = 0; i < 120; i++) queue.push_back(Way::ShadersGone);
        for (int i = 0; i < 40; i++) queue.push_back(Way::ThereAlready);
        for (int i = 0; i < 25; i++) queue.push_back(Way::Refused);
        for (int i = 0; i < 6; i++) queue.push_back(Way::TwinInFlight);
        progress.Expect(uint32_t(queue.size()));
        const auto before = progress.Read();
        Check(before.done == 0 && Percent(before) == 0, "nothing done before the worker takes an item");
        Work(progress, queue);
        const auto c = progress.Read();
        Check(c.total == 491 && c.done == c.total && Percent(c) == 100,
              "an older cache's list that cannot be built still ends at 100% (" + std::to_string(c.done) + " of " +
              std::to_string(c.total) + ")");
    }
    {
        // A worker that leaves an item behind without saying so (an early way out) still finishes it.
        WarmupProgress progress;
        progress.Expect(3);
        for (int i = 0; i < 3; i++) { Settling settling(progress); }
        Check(progress.Read().done == 3, "an item left behind is finished by leaving it");
        // And once only: Done and the end of the scope are one finish.
        WarmupProgress once;
        once.Expect(1);
        {
            Settling settling(once);
            settling.Done();
            settling.Done();
        }
        Check(once.Read().done == 1, "Done twice, and the scope's end, are one finish");
    }
    {
        // The total changes in a run: a level the player has not been in asks for its pipelines when entered.
        WarmupProgress progress;
        progress.Expect(200);
        progress.Finish(200);
        Check(Percent(progress.Read()) == 100, "the list's 200 are all done: 100%");
        progress.Expect(50);   // the new level's
        auto c = progress.Read();
        Check(c.total == 250 && c.done == 200 && Percent(c) == 80, "the new level's 50 take it to 200 of 250, 80%");
        progress.Finish(49);
        c = progress.Read();
        Check(Percent(c) == 99 && c.done < c.total, "49 of the 50: 99% and not 100 (floor)");
        progress.Finish(1);
        c = progress.Read();
        Check(c.done == c.total && Percent(c) == 100, "the last one: 100%");
    }
    {
        // More finished than expected (a counting mistake anywhere) never reads as more than the total.
        WarmupProgress progress;
        progress.Expect(10);
        progress.Finish(12);
        const auto c = progress.Read();
        Check(c.total == 10 && c.done == 10 && Percent(c) == 100, "done is held to the total");
    }
    {
        // Threads: items are expected before they are taken, and a reader never sees done above total.
        WarmupProgress progress;
        std::atomic<bool> stop{ false };
        std::atomic<uint32_t> over{ 0 };
        std::thread reader([&] {
            while (!stop.load())
            {
                const auto c = progress.Read();
                if (c.done > c.total) over++;
            }
        });
        std::vector<std::thread> workers;
        for (int t = 0; t < 4; t++)
            workers.emplace_back([&] {
                for (int i = 0; i < 20000; i++)
                {
                    progress.Expect();
                    Settling settling(progress);
                }
            });
        for (std::thread& worker : workers) worker.join();
        stop = true;
        reader.join();
        const auto c = progress.Read();
        Check(over == 0, "a reader never saw done above total");
        Check(c.total == 80000 && c.done == 80000, "four threads, 80,000 items: all of them done");
    }

    std::printf("%s\n", g_failures ? "warmup progress: FAILED" : "warmup progress: ok");
    return g_failures ? 1 : 0;
}
