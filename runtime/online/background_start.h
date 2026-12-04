#pragma once
// A start that takes as long as the network takes, made beside the title and
// not in front of it.
//
// A backend that has to reach a server -- a name lookup, a handshake, a file
// fetched -- can take any time at all, and the title's start must not wait for
// it: a run that began 4 December 2026 on a phone with a dead Wi-Fi sat 40 to
// 57 seconds at "online" with a black screen (docs/multiplayer.md). This runs
// the tries on a thread of its own, one at a time, the later ones after a wait
// that doubles from `first` to `longest` and never less than `first`, so a
// network that stays away is asked a few times a minute and not in a loop,
// and one that comes back is met within the longest wait. What a try is, and
// what it leaves behind when it works, is the caller's: this keeps no
// service, only the time.
//
// Shutdown does not wait for anything. The thread is detached and holds the
// shared state and the try itself (the try's own captures live as long as it
// does), so an owner that goes while a try is blocked -- on a resolver that
// does not come back, say -- returns at once, and the try ends on its own and
// finds nobody. A try that can leave early is given `stop`, and the cancel
// hook, run on the owner's thread when it stops, is for the one that waits on
// something `stop` does not reach.
//
// Kept apart so that it can be tested on its own, with tries that block, fail,
// work late or work at once (tests/online_start_test.cpp).
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <system_error>
#include <thread>

namespace online
{
    // What a try came to.
    enum class Attempt
    {
        Up,      // it worked: no more tries
        Later,   // the network may come: try again after the wait
        Never,   // it cannot work without the player changing something: no more tries
    };

    struct Pace
    {
        std::chrono::milliseconds first{ 5000 };      // the wait after a first try that did not work
        std::chrono::milliseconds longest{ 60000 };   // the wait doubles up to this
    };

    class BackgroundStart
    {
    public:
        using Clock = std::chrono::steady_clock;
        enum class State
        {
            Starting,   // tries are going on, or waiting for the next
            Up,         // a try worked
            GaveUp,     // a try said Never
        };
        // One try: `stop` is true when the owner has gone, and `retryIn` is how
        // long the wait to the next try will be if this one says Later, for the
        // line the try writes when it fails.
        using Try = std::function<Attempt(const std::atomic<bool>& stop, std::chrono::milliseconds retryIn)>;
        using Cancel = std::function<void()>;

        // The first try begins at once, on the thread that is made here.
        explicit BackgroundStart(Try attempt, Pace pace = {}, Cancel cancel = {}) : shared_(std::make_shared<Shared>())
        {
            shared_->attempt = std::move(attempt);
            shared_->pace = pace;
            shared_->cancel = std::move(cancel);
            shared_->began = Clock::now();
            try
            {
                std::thread([shared = shared_] { Work(shared); }).detach();
            }
            catch (const std::system_error&)
            {
                // No thread to try on: the start stays what it is, never done.
                std::lock_guard lock(shared_->lock);
                shared_->state = State::GaveUp;
            }
        }

        // Does not wait for a try that is out.
        ~BackgroundStart() { Stop(); }

        BackgroundStart(const BackgroundStart&) = delete;
        BackgroundStart& operator=(const BackgroundStart&) = delete;

        // No more tries; a wait for the next ends, `stop` is true for the one
        // that is out, and the cancel hook runs. Any thread, any number of times.
        void Stop()
        {
            shared_->stop = true;
            {
                std::lock_guard lock(shared_->lock);
                shared_->changed.notify_all();
            }
            if (shared_->cancel) shared_->cancel();
        }

        State state() const
        {
            std::lock_guard lock(shared_->lock);
            return shared_->state;
        }

        // The tries that have ended, whatever they came to.
        unsigned tries() const
        {
            std::lock_guard lock(shared_->lock);
            return shared_->tries;
        }

        // When the first try began.
        Clock::time_point began() const { return shared_->began; }

        // Waits until the start is no longer Starting or `until` has come, and
        // says whether it is no longer Starting. Stopping ends the wait too.
        bool Settle(Clock::time_point until) const
        {
            std::unique_lock lock(shared_->lock);
            shared_->changed.wait_until(lock, until, [this] { return shared_->state != State::Starting || shared_->stop; });
            return shared_->state != State::Starting;
        }

    private:
        struct Shared
        {
            mutable std::mutex lock;
            std::condition_variable changed;
            std::atomic<bool> stop{ false };
            State state = State::Starting;
            unsigned tries = 0;
            Try attempt;
            Cancel cancel;
            Pace pace;
            Clock::time_point began{};
        };

        static void Work(std::shared_ptr<Shared> shared)
        {
            auto wait = std::max(shared->pace.first, std::chrono::milliseconds(1));
            for (unsigned n = 1; !shared->stop; n++)
            {
                const Attempt came = shared->attempt(shared->stop, wait);
                std::unique_lock lock(shared->lock);
                shared->tries = n;
                if (shared->stop) return;   // the owner went while the try was out
                if (came != Attempt::Later)
                {
                    shared->state = came == Attempt::Up ? State::Up : State::GaveUp;
                    shared->changed.notify_all();
                    return;
                }
                shared->changed.wait_for(lock, wait, [&] { return shared->stop.load(); });
                wait = std::min(wait * 2, std::max(shared->pace.longest, shared->pace.first));
            }
        }

        std::shared_ptr<Shared> shared_;
    };
}
