// The name lookup the relay server's start makes (runtime/online/lookup.h), with
// a resolver the test controls: what a start that must not hold the title back
// needs of it.
//
//   * a resolver that answers at once, and one that fails at once, are answered
//     at once, and a failure is looked up again by the next Ask;
//   * one that does not come back is waited for as long as Ask is told to and
//     no longer (Pending), and however often it is asked, and from however many
//     threads, it is called once: one lookup in flight, the later Asks join it;
//   * one that answers late is met by the Ask that is still waiting, and by the
//     next one;
//   * the object is gone in a moment, and Cancel ends a wait, while the resolver
//     is still out; what the resolver writes when it is back goes nowhere;
//   * what Took and Running say, and that Replace puts another resolver in.
//
// Times are a few hundred milliseconds, and the bounds are wide: a slow machine
// is a late pass, never a failure.
#include "online/lookup.h"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace
{
    using Clock = std::chrono::steady_clock;
    using std::chrono::milliseconds;
    using Answer = online::Lookup::Answer;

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

    // A resolver that does what the test says and counts what it is asked: how
    // many calls, and the most that were out at once. The state is shared, so a
    // call that outlives the test's scope still has somewhere to write.
    struct Behaviour
    {
        std::atomic<int> calls{ 0 }, inFlight{ 0 }, mostInFlight{ 0 }, returned{ 0 };
        std::atomic<bool> hold{ false };        // block until released
        std::atomic<int> delayMs{ 0 };          // then, or alone, this long
        std::atomic<bool> succeed{ true };
        std::atomic<unsigned> address{ 0x7F000001 };
    };

    online::Resolver Resolver(const std::shared_ptr<Behaviour>& b)
    {
        return [b](const std::string&, const std::string& port, sockaddr_in& out) {
            b->calls++;
            const int now = ++b->inFlight;
            int most = b->mostInFlight.load();
            while (now > most && !b->mostInFlight.compare_exchange_weak(most, now)) {}
            while (b->hold) std::this_thread::sleep_for(milliseconds(2));
            if (b->delayMs) std::this_thread::sleep_for(milliseconds(b->delayMs.load()));
            const bool ok = b->succeed;
            if (ok)
            {
                out = {};
                out.sin_family = AF_INET;
                out.sin_addr.s_addr = htonl(b->address);
                out.sin_port = htons(uint16_t(std::atoi(port.c_str())));
            }
            b->inFlight--;
            b->returned++;
            return ok;
        };
    }

    void AnswersAtOnce()
    {
        auto b = std::make_shared<Behaviour>();
        online::Lookup lookup(Resolver(b));
        sockaddr_in out{};
        const auto begun = Clock::now();
        const Answer answer = lookup.Ask("relay.test", "3074", milliseconds(5000), out);
        const double took = Since(begun);
        Check(answer == Answer::Found, "a resolver that answers at once: Found");
        Check(took < 1000, "...and the Ask is back long before its limit (" + std::to_string(took) + " ms of 5000)");
        Check(ntohl(out.sin_addr.s_addr) == 0x7F000001 && ntohs(out.sin_port) == 3074, "...with the address and the port it gave");
        Check(b->calls == 1, "...asked once");
    }

    void FailsAtOnce()
    {
        auto b = std::make_shared<Behaviour>();
        b->succeed = false;
        online::Lookup lookup(Resolver(b));
        sockaddr_in out{};
        const auto begun = Clock::now();
        Check(lookup.Ask("relay.test", "3074", milliseconds(5000), out) == Answer::Failed, "a resolver that says no: Failed");
        Check(Since(begun) < 1000, "...at once, not at the Ask's limit");
        Check(b->calls == 1, "...asked once");
        // The answer is given once: the next Ask is the retry, and it looks again.
        b->succeed = true;
        Check(lookup.Ask("relay.test", "3074", milliseconds(5000), out) == Answer::Found, "after a failure the next Ask looks again, and finds it");
        Check(b->calls == 2, "...a second call, not the old failure given twice");
        Check(lookup.Took() < milliseconds(1000), "Took is the last lookup's, a few milliseconds");
    }

    void BlockedIsWaitedForExactlyAsLongAsToldAndOnce()
    {
        auto b = std::make_shared<Behaviour>();
        b->hold = true;
        online::Lookup lookup(Resolver(b));
        sockaddr_in out{};
        auto begun = Clock::now();
        Check(lookup.Ask("relay.test", "3074", milliseconds(200), out) == Answer::Pending, "a resolver that does not come back: Pending");
        double took = Since(begun);
        Check(took >= 190 && took < 1000, "...after the 200 ms it was given (" + std::to_string(took) + " ms)");
        Check(lookup.Running() >= milliseconds(150), "Running says how long the lookup has been out");

        // Another try finds the lookup still out and waits for that one.
        begun = Clock::now();
        Check(lookup.Ask("relay.test", "3074", milliseconds(100), out) == Answer::Pending, "the next Ask: Pending too");
        took = Since(begun);
        Check(took >= 90 && took < 1000, "...after its own 100 ms (" + std::to_string(took) + " ms)");
        Check(b->calls == 1 && b->mostInFlight == 1, "...and the resolver was called once, one lookup in flight");

        // Many askers at once: still the one.
        std::vector<std::thread> askers;
        std::atomic<int> pending{ 0 };
        for (int i = 0; i < 8; i++)
            askers.emplace_back([&] {
                sockaddr_in mine{};
                if (lookup.Ask("relay.test", "3074", milliseconds(100), mine) == Answer::Pending) pending++;
            });
        for (auto& asker : askers) asker.join();
        Check(pending == 8, "eight threads asking at once: all Pending");
        Check(b->calls == 1 && b->mostInFlight == 1, "...and still one call, one in flight (" + std::to_string(b->calls.load()) + " calls)");

        // It comes back with an address: the next Ask has it, and it is not a new lookup.
        b->hold = false;
        begun = Clock::now();
        Check(lookup.Ask("relay.test", "3074", milliseconds(2000), out) == Answer::Found, "released: the next Ask has the answer");
        Check(Since(begun) < 1000, "...at once");
        Check(b->calls == 1 && b->mostInFlight == 1, "...from the same call, never two at a time");
        Check(lookup.Running() == milliseconds(0), "nothing is out any more");
    }

    void LateAnswerIsMetByTheWaitingAsk()
    {
        auto b = std::make_shared<Behaviour>();
        b->delayMs = 400;
        online::Lookup lookup(Resolver(b));
        sockaddr_in out{};
        auto begun = Clock::now();
        Check(lookup.Ask("relay.test", "3074", milliseconds(100), out) == Answer::Pending, "an answer 400 ms away: Pending at 100 ms");
        begun = Clock::now();
        Check(lookup.Ask("relay.test", "3074", milliseconds(5000), out) == Answer::Found, "the next Ask, which is waiting, gets it");
        const double took = Since(begun);
        Check(took >= 150 && took < 2500, "...when it comes, not at its limit (" + std::to_string(took) + " ms of about 300)");
        Check(b->calls == 1, "...from the one call");
        Check(lookup.Took() >= milliseconds(350), "Took is how long that one took");
    }

    void TheObjectIsGoneInAMomentWhileTheResolverIsOut()
    {
        auto b = std::make_shared<Behaviour>();
        b->hold = true;
        const auto begun = Clock::now();
        {
            online::Lookup lookup(Resolver(b));
            sockaddr_in out{};
            Check(lookup.Ask("relay.test", "3074", milliseconds(50), out) == Answer::Pending, "blocked: Pending");
            Check(b->inFlight == 1, "...and the resolver is out");
        }   // destroyed with the resolver blocked
        Check(Since(begun) < 1500, "the object is gone in a moment with the resolver still out (" + std::to_string(Since(begun)) + " ms)");
        Check(b->inFlight == 1, "...which is still out");
        b->hold = false;
        for (int i = 0; i < 200 && b->returned == 0; i++) std::this_thread::sleep_for(milliseconds(10));
        Check(b->returned == 1, "released after the object is gone, the resolver comes back and ends, writing nowhere that is read");
    }

    void CancelEndsAWaitAndLaterAsksDoNotLook()
    {
        auto b = std::make_shared<Behaviour>();
        b->hold = true;
        online::Lookup lookup(Resolver(b));
        std::atomic<bool> back{ false };
        std::atomic<int> answer{ -1 };
        std::thread asker([&] {
            sockaddr_in out{};
            answer = int(lookup.Ask("relay.test", "3074", milliseconds(10000), out));
            back = true;
        });
        std::this_thread::sleep_for(milliseconds(100));
        Check(!back, "an Ask with 10 s to wait is waiting");
        const auto begun = Clock::now();
        lookup.Cancel();
        asker.join();
        Check(Since(begun) < 1000, "Cancel ends the wait at once (" + std::to_string(Since(begun)) + " ms)");
        Check(answer == int(Answer::Pending), "...with Pending");
        sockaddr_in out{};
        const int callsBefore = b->calls;
        Check(lookup.Ask("relay.test", "3074", milliseconds(5000), out) == Answer::Pending, "after Cancel an Ask says Pending without waiting");
        Check(b->calls == callsBefore, "...and without looking");
        b->hold = false;
        for (int i = 0; i < 200 && b->returned == 0; i++) std::this_thread::sleep_for(milliseconds(10));
    }

    void ReplaceMakesAnotherResolverTheOne()
    {
        auto first = std::make_shared<Behaviour>(), second = std::make_shared<Behaviour>();
        first->succeed = false;
        online::Lookup lookup(Resolver(first));
        sockaddr_in out{};
        Check(lookup.Ask("relay.test", "3074", milliseconds(2000), out) == Answer::Failed, "the first resolver says no");
        lookup.Replace(Resolver(second));
        Check(lookup.Ask("relay.test", "3074", milliseconds(2000), out) == Answer::Found, "Replace: the next lookup is the second's");
        Check(first->calls == 1 && second->calls == 1, "...each called once");
        lookup.Cancel();
        lookup.Replace(Resolver(second));
        Check(lookup.Ask("relay.test", "3074", milliseconds(2000), out) == Answer::Found, "Replace also ends a Cancel");
    }

    void ALookupThatIsReplacedWhileOutAnswersNobody()
    {
        auto first = std::make_shared<Behaviour>(), second = std::make_shared<Behaviour>();
        first->hold = true;
        first->address = 0x0A000001;
        second->address = 0x0A000002;
        online::Lookup lookup(Resolver(first));
        sockaddr_in out{};
        Check(lookup.Ask("relay.test", "3074", milliseconds(100), out) == Answer::Pending, "the first resolver is out");
        lookup.Replace(Resolver(second));
        Check(lookup.Ask("relay.test", "3074", milliseconds(2000), out) == Answer::Found && ntohl(out.sin_addr.s_addr) == 0x0A000002,
              "Replace: the next Ask is the second resolver's, not a wait for the first");
        first->hold = false;
        for (int i = 0; i < 200 && first->returned == 0; i++) std::this_thread::sleep_for(milliseconds(10));
        Check(first->returned == 1, "the first comes back, late");
        out = {};
        Check(lookup.Ask("relay.test", "3074", milliseconds(2000), out) == Answer::Found && ntohl(out.sin_addr.s_addr) == 0x0A000002,
              "...and its answer is nobody's: the next Ask looks again with the second");
        Check(second->calls == 2, "...a second call of the second (" + std::to_string(second->calls.load()) + ")");
    }

    void WaitForTheResolver(const std::shared_ptr<Behaviour>& b)
    {
        for (int i = 0; i < 300 && b->returned == 0; i++) std::this_thread::sleep_for(milliseconds(10));
    }

    // Found(): the name is known to exist -- the title's start waits longer for a
    // start that has found it than for one that has not (service.cpp, Settle).
    // And a "no" that comes back after its asker has given up is not handed to the
    // next Ask, which would end its wait at once with a no that is old: the next
    // Ask looks again. An address that comes back late is kept.
    void FoundIsKnownAndAnUnheardNoIsNotKept()
    {
        sockaddr_in out{};
        auto good = std::make_shared<Behaviour>();
        online::Lookup lookup(Resolver(good));
        Check(!lookup.Found(), "nothing has been looked up: no name found");
        Check(lookup.Ask("relay.test", "3074", milliseconds(2000), out) == Answer::Found, "a name that answers is found");
        Check(lookup.Found(), "...and Found says so");
        lookup.Replace(Resolver(good));
        Check(!lookup.Found(), "Replace forgets it");

        auto bad = std::make_shared<Behaviour>();
        bad->succeed = false;
        online::Lookup failing(Resolver(bad));
        Check(failing.Ask("relay.test", "3074", milliseconds(2000), out) == Answer::Failed, "a name that does not exist fails");
        Check(!failing.Found(), "...and is not Found");

        auto held = std::make_shared<Behaviour>();
        held->hold = true;
        online::Lookup blocked(Resolver(held));
        Check(blocked.Ask("relay.test", "3074", milliseconds(100), out) == Answer::Pending, "a resolver that has not come back: Pending");
        Check(!blocked.Found(), "...and no name is found while it is out");

        auto late = std::make_shared<Behaviour>();
        late->succeed = false;
        late->hold = true;
        online::Lookup slowNo(Resolver(late));
        Check(slowNo.Ask("relay.test", "3074", milliseconds(100), out) == Answer::Pending, "a lookup that holds, and will say no: Pending");
        late->hold = false;
        WaitForTheResolver(late);
        Check(late->returned == 1, "it comes back, late, with no");
        Check(slowNo.Ask("relay.test", "3074", milliseconds(2000), out) == Answer::Failed && late->calls == 2,
              "...and the next Ask looks again (" + std::to_string(late->calls.load()) + " calls), not handed the old no");

        auto lateGood = std::make_shared<Behaviour>();
        lateGood->hold = true;
        online::Lookup slowYes(Resolver(lateGood));
        Check(slowYes.Ask("relay.test", "3074", milliseconds(100), out) == Answer::Pending, "a lookup that holds, and will answer: Pending");
        lateGood->hold = false;
        WaitForTheResolver(lateGood);
        Check(slowYes.Found(), "it comes back, late, with an address: the name is Found");
        Check(slowYes.Ask("relay.test", "3074", milliseconds(2000), out) == Answer::Found && lateGood->calls == 1,
              "...and the next Ask has it, with no new lookup");

        held->hold = false;
        WaitForTheResolver(held);
    }
}

int main()
{
#ifdef _WIN32
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
    AnswersAtOnce();
    FailsAtOnce();
    BlockedIsWaitedForExactlyAsLongAsToldAndOnce();
    LateAnswerIsMetByTheWaitingAsk();
    TheObjectIsGoneInAMomentWhileTheResolverIsOut();
    CancelEndsAWaitAndLaterAsksDoNotLook();
    ReplaceMakesAnotherResolverTheOne();
    ALookupThatIsReplacedWhileOutAnswersNobody();
    FoundIsKnownAndAnUnheardNoIsNotKept();
    std::printf("online lookup: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
