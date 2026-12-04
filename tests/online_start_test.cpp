// The start that runs beside the title (runtime/online/background_start.h), with
// tries the test controls: a start that takes as long as the network takes must
// never hold the title or its shutdown, and must not be a loop either.
//
//   * the start is not delayed -- it returns at once -- whether the try blocks,
//     fails, works late or works at once;
//   * a try that works is the last; one that says Never is the last; one that
//     says Later is tried again after a wait that doubles from the first to the
//     longest and never less, so that a network that stays away is asked a few
//     times and not in a loop, and one that comes back is met;
//   * one try is out at a time, however short the waits;
//   * the owner returns at once with a try blocked, the try is told to stop and
//     the cancel hook runs, and what is left runs out by itself: no further try,
//     nothing of the owner's touched;
//   * Settle waits for the start for as long as it is told to, and says whether
//     the start had finished by then.
//
// Times are tens to hundreds of milliseconds with wide bounds: a slow machine is
// a late pass, never a failure.
#include "online/background_start.h"
#include "online/arrival.h"

#include <atomic>
#include <cstdio>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace
{
    using Clock = std::chrono::steady_clock;
    using std::chrono::milliseconds;
    using online::Attempt;
    using online::BackgroundStart;
    using online::Pace;

    int g_failures = 0;
    int g_checks = 0;

    void Check(bool ok, const std::string& what)
    {
        g_checks++;
        if (ok) return;
        g_failures++;
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    }

    double Since(Clock::time_point from) { return std::chrono::duration<double, std::milli>(Clock::now() - from).count(); }

    bool Eventually(const std::function<bool()>& what, int limitMs = 5000)
    {
        for (int waited = 0; waited < limitMs; waited += 5)
        {
            if (what()) return true;
            std::this_thread::sleep_for(milliseconds(5));
        }
        return what();
    }

    // What the tries do: the results they give in turn (the last one repeats),
    // an optional block that holds a try until released, how many are out and
    // when each began. Held by a shared pointer, as a try's captures must
    // outlive an owner that is gone.
    struct Script
    {
        std::vector<Attempt> results;
        std::atomic<bool> hold{ false };
        std::atomic<int> tries{ 0 }, inFlight{ 0 }, mostInFlight{ 0 }, finished{ 0 }, stopSeen{ 0 }, cancelled{ 0 };
        std::mutex lock;
        std::vector<Clock::time_point> began;
        std::vector<std::chrono::milliseconds> toldRetryIn;
    };

    BackgroundStart::Try MakeTry(const std::shared_ptr<Script>& script)
    {
        return [script](const std::atomic<bool>& stop, milliseconds retryIn) {
            const int number = script->tries++;
            {
                std::lock_guard g(script->lock);
                script->began.push_back(Clock::now());
                script->toldRetryIn.push_back(retryIn);
            }
            const int now = ++script->inFlight;
            int most = script->mostInFlight.load();
            while (now > most && !script->mostInFlight.compare_exchange_weak(most, now)) {}
            while (script->hold) std::this_thread::sleep_for(milliseconds(2));
            if (stop) script->stopSeen++;
            const Attempt result = script->results[std::min<size_t>(size_t(number), script->results.size() - 1)];
            script->inFlight--;
            script->finished++;
            return result;
        };
    }

    void NotDelayedWhateverTheTryDoes()
    {
        // Blocks, fails, works late, works at once: the constructor is back at once in each.
        struct Case { const char* name; std::vector<Attempt> results; bool hold; } cases[] = {
            { "a try that blocks", { Attempt::Up }, true },
            { "a try that fails", { Attempt::Later }, false },
            { "a try that works late", { Attempt::Later, Attempt::Later, Attempt::Up }, false },
            { "a try that works at once", { Attempt::Up }, false },
        };
        for (const Case& c : cases)
        {
            auto script = std::make_shared<Script>();
            script->results = c.results;
            script->hold = c.hold;
            const auto begun = Clock::now();
            BackgroundStart start(MakeTry(script), Pace{ milliseconds(30), milliseconds(60) });
            const double took = Since(begun);
            Check(took < 200, std::string(c.name) + ": the start returns at once (" + std::to_string(took) + " ms)");
            Check(start.state() == BackgroundStart::State::Starting || !c.hold,
                  std::string(c.name) + ": and says it is starting while the try is out");
            script->hold = false;
            Check(Eventually([&] { return script->tries >= 1; }), std::string(c.name) + ": the first try ran, on a thread of its own");
        }
    }

    void WorksAtOnceIsTheLastTry()
    {
        auto script = std::make_shared<Script>();
        script->results = { Attempt::Up };
        BackgroundStart start(MakeTry(script), Pace{ milliseconds(20), milliseconds(40) });
        Check(start.Settle(Clock::now() + milliseconds(5000)), "a try that works: Settle says the start is done");
        Check(start.state() == BackgroundStart::State::Up, "...Up");
        std::this_thread::sleep_for(milliseconds(150));
        Check(script->tries == 1 && start.tries() == 1, "...and no try follows it");
    }

    void NeverIsTheLastTry()
    {
        auto script = std::make_shared<Script>();
        script->results = { Attempt::Never };
        BackgroundStart start(MakeTry(script), Pace{ milliseconds(20), milliseconds(40) });
        Check(start.Settle(Clock::now() + milliseconds(5000)), "a try that says Never: Settle says the start is done");
        Check(start.state() == BackgroundStart::State::GaveUp, "...GaveUp");
        std::this_thread::sleep_for(milliseconds(150));
        Check(script->tries == 1, "...and no try follows it");
    }

    void LaterIsTriedAgainAfterAWaitThatDoubles()
    {
        auto script = std::make_shared<Script>();
        script->results = { Attempt::Later, Attempt::Later, Attempt::Later, Attempt::Later, Attempt::Up };
        const auto begun = Clock::now();
        BackgroundStart start(MakeTry(script), Pace{ milliseconds(40), milliseconds(100) });
        Check(start.Settle(begun + milliseconds(10000)), "a network that comes back at the fifth try: the start finishes");
        Check(start.state() == BackgroundStart::State::Up && start.tries() == 5, "...Up at the fifth try");
        std::lock_guard g(script->lock);
        // The waits: 40, 80, 100, 100 (the longest), each from the end of a try that took nothing.
        const double expected[] = { 40, 80, 100, 100 };
        for (size_t i = 0; i + 1 < script->began.size() && i < 4; i++)
        {
            const double gap = std::chrono::duration<double, std::milli>(script->began[i + 1] - script->began[i]).count();
            Check(gap >= expected[i] - 5, "wait " + std::to_string(i + 1) + " is at least " + std::to_string(expected[i]) +
                                              " ms (" + std::to_string(gap) + ")");
            Check(gap < expected[i] + 500, "...and not many times that (" + std::to_string(gap) + ")");
        }
        Check(script->toldRetryIn.size() >= 4 && script->toldRetryIn[0] == milliseconds(40) && script->toldRetryIn[1] == milliseconds(80) &&
                  script->toldRetryIn[2] == milliseconds(100) && script->toldRetryIn[3] == milliseconds(100),
              "each try is told the wait that follows it: 40, 80, 100, 100 ms");
    }

    void NeverATightLoop()
    {
        auto script = std::make_shared<Script>();
        script->results = { Attempt::Later };
        BackgroundStart start(MakeTry(script), Pace{ milliseconds(50), milliseconds(200) });
        std::this_thread::sleep_for(milliseconds(1000));
        const int tries = script->tries;
        // Tries at 0, 50, 150, 350, 550, 750, 950 ms: seven, never a try for every spin.
        Check(tries >= 3 && tries <= 9, "a network that stays away is tried a few times in a second, not in a loop (" + std::to_string(tries) + ")");
        Check(start.state() == BackgroundStart::State::Starting, "...and the start is still going");
        Check(script->mostInFlight == 1, "one try was out at a time");
    }

    void OneTryAtATimeWhateverTheWaits()
    {
        auto script = std::make_shared<Script>();
        script->results = { Attempt::Later };
        BackgroundStart start(MakeTry(script), Pace{ milliseconds(1), milliseconds(2) });
        std::this_thread::sleep_for(milliseconds(300));
        start.Stop();
        Check(script->tries > 10, "waits of a millisecond: many tries (" + std::to_string(script->tries.load()) + ")");
        Check(script->mostInFlight == 1, "...and never two at once");
    }

    void TheOwnerGoesWithATryBlocked()
    {
        auto script = std::make_shared<Script>();
        script->results = { Attempt::Up };
        script->hold = true;
        auto cancelHook = std::make_shared<std::atomic<int>>(0);
        const auto token = std::make_shared<int>(1);   // owned by the try's captures: its count says when the thread is gone
        auto attempt = MakeTry(script);
        const auto begun = Clock::now();
        {
            BackgroundStart start([attempt, token](const std::atomic<bool>& stop, milliseconds retryIn) { return attempt(stop, retryIn); },
                                  Pace{ milliseconds(20), milliseconds(40) }, [cancelHook] { (*cancelHook)++; });
            Check(Eventually([&] { return script->inFlight == 1; }), "a try is out and blocked");
            std::this_thread::sleep_for(milliseconds(50));
        }   // destroyed with the try blocked
        const double took = Since(begun);
        Check(took < 1500, "the owner is gone in a moment with a try blocked (" + std::to_string(took) + " ms, 50 of them the test's)");
        Check(*cancelHook == 1, "...the cancel hook ran");
        Check(script->inFlight == 1, "...and the try is still out");
        Check(token.use_count() > 1, "...holding what it captured");
        script->hold = false;
        Check(Eventually([&] { return script->finished == 1; }), "released, the try comes back");
        Check(script->stopSeen == 1, "...having been told to stop");
        Check(Eventually([&] { return token.use_count() == 1; }), "...and the thread ends and lets go of what it held");
        std::this_thread::sleep_for(milliseconds(150));
        Check(script->tries == 1, "...with no try after it");
    }

    void StopEndsTheWaitBetweenTries()
    {
        auto script = std::make_shared<Script>();
        script->results = { Attempt::Later };
        const auto token = std::make_shared<int>(1);   // held by the try, which the thread holds: its count says when the thread is gone
        auto attempt = MakeTry(script);
        auto start = std::make_unique<BackgroundStart>(
            [attempt, token](const std::atomic<bool>& stop, milliseconds retryIn) { return attempt(stop, retryIn); },
            Pace{ milliseconds(60000), milliseconds(60000) });   // a minute's wait
        Check(Eventually([&] { return script->finished == 1; }), "the first try ran and said Later: the wait is a minute");
        Check(token.use_count() > 1, "...and the thread holds the try");
        const auto begun = Clock::now();
        start->Stop();
        Check(start->state() == BackgroundStart::State::Starting, "a stopped start did not work, and is not said to have");
        start.reset();   // the thread is the only one that holds the try now
        Check(Eventually([&] { return token.use_count() == 1; }, 3000), "Stop ends the minute's wait: the thread is gone and lets go");
        Check(Since(begun) < 3000, "...within a moment (" + std::to_string(Since(begun)) + " ms)");
        Check(script->tries == 1, "...with no further try");
    }

    void SettleWaitsAsToldAndSaysWhetherItIsDone()
    {
        auto script = std::make_shared<Script>();
        script->results = { Attempt::Up };
        script->hold = true;
        BackgroundStart start(MakeTry(script), Pace{ milliseconds(20), milliseconds(40) });
        auto begun = Clock::now();
        Check(!start.Settle(begun + milliseconds(150)), "a try that is blocked: Settle says no");
        double took = Since(begun);
        Check(took >= 140 && took < 1500, "...after the 150 ms it was given (" + std::to_string(took) + " ms)");
        // Released while a Settle waits: it ends then, not at its limit.
        std::thread release([&] { std::this_thread::sleep_for(milliseconds(100)); script->hold = false; });
        begun = Clock::now();
        Check(start.Settle(begun + milliseconds(10000)), "released while Settle waits: Settle says yes");
        took = Since(begun);
        Check(took < 3000, "...when it is, not at the limit (" + std::to_string(took) + " ms)");
        release.join();
        Check(start.began() <= Clock::now(), "began() is when the first try began");
    }

    // A try that ends after `ms` with `result`, or, with `ms` < 0, when `release` is set.
    BackgroundStart::Try Takes(std::shared_ptr<std::atomic<bool>> release, int ms, Attempt result)
    {
        return [release, ms, result](const std::atomic<bool>& stop, milliseconds) {
            if (ms < 0)
            {
                while (!release->load() && !stop) std::this_thread::sleep_for(milliseconds(2));
            }
            else
                std::this_thread::sleep_for(milliseconds(ms));
            return result;
        };
    }

    // How long the title waits for the start that goes on beside it (WaitForStart):
    // the first try, for the grace; when the grace runs out with the server's name
    // found, for the handshake that follows, within its limits; a name that is not
    // found holds it for the grace and no longer.
    void TheTitleWaitsForTheFirstTryAndNoLongerThanTheNameAllows()
    {
        const std::function<bool()> found = [] { return true; }, notFound = [] { return false; };
        const milliseconds grace(300), handshake(2000);
        {
            auto release = std::make_shared<std::atomic<bool>>(false);
            BackgroundStart start(Takes(release, 30, Attempt::Up));
            const auto begun = Clock::now();
            Check(online::WaitForStart(start, notFound, grace, handshake) == online::Wait::InGrace, "a try that works at once: the wait ends in the grace");
            Check(Since(begun) < 250 && start.state() == BackgroundStart::State::Up, "...at once, with the start up (" + std::to_string(Since(begun)) + " ms)");
        }
        {
            auto release = std::make_shared<std::atomic<bool>>(false);
            BackgroundStart start(Takes(release, 30, Attempt::Later), Pace{ milliseconds(5000), milliseconds(60000) });
            const auto begun = Clock::now();
            Check(online::WaitForStart(start, notFound, milliseconds(1000), handshake) == online::Wait::InGrace,
                  "a try that says no at once ends the wait: the retry, seconds later, is not waited for");
            Check(Since(begun) < 500, "...in a moment, not after the whole grace (" + std::to_string(Since(begun)) + " ms)");
            Check(start.state() == BackgroundStart::State::Starting, "...and the start goes on");
        }
        {
            auto release = std::make_shared<std::atomic<bool>>(false);
            BackgroundStart start(Takes(release, -1, Attempt::Up));
            const auto begun = Clock::now();
            Check(online::WaitForStart(start, notFound, grace, handshake) == online::Wait::NoAnswer,
                  "a try that is out and a name that is not found (a dead resolver): the title does not wait for the handshake");
            const double took = Since(begun);
            Check(took >= 250 && took < 900, "...the grace and no more (" + std::to_string(took) + " ms)");
            release->store(true);
        }
        {
            auto release = std::make_shared<std::atomic<bool>>(false);
            BackgroundStart start(Takes(release, 800, Attempt::Up));
            const auto begun = Clock::now();
            Check(online::WaitForStart(start, found, grace, handshake) == online::Wait::InHandshake,
                  "a try that outlasts the grace with the name found: the title waits for the handshake");
            const double took = Since(begun);
            Check(took >= 750 && took < 1800 && start.state() == BackgroundStart::State::Up,
                  "...until it is up, not until the handshake's limit (" + std::to_string(took) + " ms)");
        }
        {
            auto release = std::make_shared<std::atomic<bool>>(false);
            BackgroundStart start(Takes(release, -1, Attempt::Up));
            const auto begun = Clock::now();
            Check(online::WaitForStart(start, found, milliseconds(200), milliseconds(300)) == online::Wait::Overran,
                  "a handshake that outlasts its limits: the title goes on without it");
            const double took = Since(begun);
            Check(took >= 450 && took < 1200, "...after the grace and the limit and no more (" + std::to_string(took) + " ms)");
            release->store(true);
        }
        {
            auto release = std::make_shared<std::atomic<bool>>(false);
            BackgroundStart start(Takes(release, -1, Attempt::Up));
            const auto begun = Clock::now();
            Check(online::WaitForStart(start, found, milliseconds(0), handshake) == online::Wait::Off, "no wait asked for: none");
            Check(Since(begun) < 100, "...and none made (" + std::to_string(Since(begun)) + " ms)");
            release->store(true);
        }
    }

    // What a service that comes up late changes for a title that is running:
    // Live() was settled when the title started and stays; the link is told only to
    // a title whose link follows the service; the sign-in only to one released to it.
    void LiveIsSettledOnceAndAnArrivalTellsOnlyWhatCannotHurt()
    {
        online::LiveOnce live;
        bool now = false;
        const auto liveNow = [&] { return now; };
        Check(!live.Get(liveNow, false), "before the title starts Live is what it is now: no service, no");
        now = true;
        Check(live.Get(liveNow, false), "...and yes when the service has come up");
        online::LiveOnce started;
        now = false;
        started.Settle(now);   // the title starts without the service
        now = true;            // ...which comes up later
        Check(!started.Get(liveNow, false), "settled without the service: Live stays no for the run, whatever the service does");
        started.Settle(true);
        Check(!started.Get(liveNow, false) && started.Settled(), "...and the first answer is the one that is kept");
        Check(started.Get(liveNow, true), "a title released to a late Live follows the service");
        online::LiveOnce with;
        with.Settle(true);
        now = false;
        Check(with.Get(liveNow, false), "settled with the service: Live stays yes, whatever happens to the network after");

        online::Arrival a = online::ArrivalFor(true, true, false, true);
        Check(a.link && !a.connection, "a title whose link follows the service is told the link, and not the sign-in");
        a = online::ArrivalFor(false, true, false, true);
        Check(!a.link && !a.connection, "a title whose link does not follow it (always up, or forced) is told nothing");
        a = online::ArrivalFor(true, false, false, false);
        Check(!a.link && !a.connection, "no service, no notice");
        a = online::ArrivalFor(true, true, true, true);
        Check(a.link && a.connection, "a title released to a late Live is told both");
        a = online::ArrivalFor(true, true, true, false);
        Check(a.link && !a.connection, "...the sign-in only when Live is carried");
        static_assert(!online::ArrivalFor(true, true, false, true).connection, "no title is released to a late Live yet");
    }
}

int main()
{
    NotDelayedWhateverTheTryDoes();
    WorksAtOnceIsTheLastTry();
    NeverIsTheLastTry();
    LaterIsTriedAgainAfterAWaitThatDoubles();
    NeverATightLoop();
    OneTryAtATimeWhateverTheWaits();
    TheOwnerGoesWithATryBlocked();
    StopEndsTheWaitBetweenTries();
    SettleWaitsAsToldAndSaysWhetherItIsDone();
    TheTitleWaitsForTheFirstTryAndNoLongerThanTheNameAllows();
    LiveIsSettledOnceAndAnArrivalTellsOnlyWhatCannotHurt();
    std::printf("online start: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
