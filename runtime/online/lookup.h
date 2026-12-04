#pragma once
// A name lookup nobody has to wait for.
//
// getaddrinfo takes no time limit a caller can set, and the system's resolver
// has its own: on a phone whose Wi-Fi was up and carried nothing, Android's
// gave up on mw3.yassin.app after 40.0 to 57.4 seconds (the one lookup of each
// start, every run of 4 December 2026), and the server transport made it on the
// thread that starts the game, so for that long no step after "online" ran and
// no picture came (docs/multiplayer.md, "When the network is slow or dead").
//
// So the lookup runs on a thread of its own, and Ask waits for it only as long
// as it is told to. What this holds back is the caller's wait, never the
// resolver, which cannot be called off:
//   * One lookup is in flight at a time, however often it is asked and however
//     many tries come while the resolver is still out: a resolver that hangs
//     holds one thread, not one for each retry. A try that finds the lookup
//     still running waits for that one.
//   * An answer is given once. After a Failed the next Ask looks again, which
//     is the retry.
//   * The object, and the process, never wait for the resolver: its thread is
//     detached and holds what it needs (the shared state, a copy of the
//     resolver), so the lookup that comes back after its owner has gone writes
//     into state nobody reads and ends.
//
// The resolver is a parameter so that a test can make it block, fail, answer
// late or answer at once (tests/online_lookup_test.cpp), and the runtime can
// make it do the same (MW2_DEBUG_DNS, server.cpp) to see the title start with
// a network that does not answer.
#include "udp.h"

#include <chrono>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <system_error>
#include <thread>

namespace online
{
    // The first IPv4 address host:port leads to, or false: no such address. It
    // may take as long as it likes, and runs on a thread that is not the
    // caller's.
    using Resolver = std::function<bool(const std::string& host, const std::string& port, sockaddr_in& out)>;

    class Lookup
    {
    public:
        enum class Answer
        {
            Found,     // `out` is the address
            Failed,    // the resolver came back and said no
            Pending,   // it has not come back: the same lookup is waited for by the next Ask
        };

        explicit Lookup(Resolver resolver) : shared_(std::make_shared<Shared>()) { shared_->resolver = std::move(resolver); }

        // Does not wait for the resolver.
        ~Lookup() { Cancel(); }

        Lookup(const Lookup&) = delete;
        Lookup& operator=(const Lookup&) = delete;

        // The address `host`:`port` leads to, waiting for the resolver for at
        // most `within`.
        Answer Ask(const std::string& host, const std::string& port, std::chrono::milliseconds within, sockaddr_in& out)
        {
            std::unique_lock lock(shared_->lock);
            if (shared_->cancelled) return Answer::Pending;
            if (!shared_->running && !shared_->done)
            {
                shared_->running = true;
                shared_->began = Clock::now();
                try
                {
                    std::thread([shared = shared_, resolver = shared_->resolver, host, port, generation = shared_->generation] {
                        Run(shared, resolver, host, port, generation);
                    }).detach();
                }
                catch (const std::system_error&)
                {
                    // No thread to look on: nothing is out, and the next try asks again.
                    shared_->running = false;
                    return Answer::Failed;
                }
            }
            shared_->waiting++;
            shared_->changed.wait_for(lock, within, [this] { return shared_->done || shared_->cancelled; });
            shared_->waiting--;
            if (!shared_->done) return Answer::Pending;
            shared_->done = false;
            if (!shared_->found) return Answer::Failed;
            out = shared_->address;
            return Answer::Found;
        }

        // From now on nobody waits: a wait that is going on ends, and Ask says
        // Pending without looking. For a process that is going.
        void Cancel()
        {
            std::lock_guard lock(shared_->lock);
            shared_->cancelled = true;
            shared_->changed.notify_all();
        }

        // How long the last lookup that came back took, for the log.
        std::chrono::milliseconds Took() const
        {
            std::lock_guard lock(shared_->lock);
            return shared_->took;
        }

        // How long the lookup still out has been out; zero when there is none.
        std::chrono::milliseconds Running() const
        {
            std::lock_guard lock(shared_->lock);
            return shared_->running ? std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - shared_->began)
                                    : std::chrono::milliseconds(0);
        }

        // True once a lookup has come back with an address -- the name is known to exist -- until Replace. The
        // title's start waits longer for a start that has this (service.cpp, Settle): what is left of it is the
        // handshake's own, which has limits of its own.
        bool Found() const
        {
            std::lock_guard lock(shared_->lock);
            return shared_->everFound;
        }

        // Another resolver for the lookups to come, and the end of a Cancel: for
        // a test, which uses the one object of the runtime. A lookup already out
        // goes on with the one it had, and its answer, when it is back, is
        // nobody's: it does not answer an Ask made after this.
        void Replace(Resolver resolver)
        {
            std::lock_guard lock(shared_->lock);
            shared_->resolver = std::move(resolver);
            shared_->cancelled = false;
            shared_->generation++;
            shared_->running = false;
            shared_->done = false;
            shared_->everFound = false;
        }

    private:
        using Clock = std::chrono::steady_clock;

        struct Shared
        {
            mutable std::mutex lock;
            std::condition_variable changed;
            Resolver resolver;
            bool running = false;    // a resolver call is out
            bool done = false;       // it came back, and nobody has taken the answer
            bool found = false;
            bool everFound = false;  // a resolver call has come back with an address (Found)
            bool cancelled = false;
            unsigned waiting = 0;    // Asks that are waiting for the resolver
            unsigned generation = 0; // counts the Replaces: a lookup of an earlier one is ignored when it is back
            sockaddr_in address{};
            Clock::time_point began{};
            std::chrono::milliseconds took{ 0 };
        };

        static void Run(std::shared_ptr<Shared> shared, Resolver resolver, std::string host, std::string port, unsigned generation)
        {
            sockaddr_in address{};
            const bool found = resolver && resolver(host, port, address);
            std::lock_guard lock(shared->lock);
            if (generation != shared->generation) return;   // replaced meanwhile: its answer is nobody's
            shared->running = false;
            shared->took = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - shared->began);
            shared->everFound = shared->everFound || found;
            // A "no" that nobody waits for any more -- the asker gave up on a lookup that took longer than it
            // would wait -- is not kept for the next Ask: that one looks again, which is what the wait between
            // tries is for. An address that comes late is kept: the next Ask has it at once.
            if (!found && shared->waiting == 0) return;
            shared->done = true;
            shared->found = found;
            shared->address = address;
            shared->changed.notify_all();
        }

        std::shared_ptr<Shared> shared_;
    };
}
