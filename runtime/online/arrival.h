#pragma once
// What a service that comes up after the title has started changes for the
// title, and what is settled once at the start and kept for the run.
//
// The relay server's start goes on beside the title (service.cpp), and a
// network that is slow or dead lets the title start without it. A title that
// is running must not have the ground changed under it, so:
//
//   * Xbox LIVE -- the sign-in, the online player ids, which stats file is
//     used -- is decided when the title starts and kept (LiveOnce). A service
//     that comes up later brings the link, System Link over the relay and the
//     relay's lists, and Xbox LIVE waits for the next start. A title can be
//     released from that one by one (LiveMayArriveLate), once a phone run has
//     shown that it takes a sign-in changing under it.
//   * The player's number -- the profile's and the copy of the save folder it
//     is -- is taken at the start as well (service.cpp, Inputs).
//
// Kept apart from the kernel and the service so that it can be tested on its
// own (tests/online_start_test.cpp).
#include <atomic>

namespace online
{
    // What the title is told when the service comes up.
    struct Arrival
    {
        bool link = false;         // the Ethernet link changed: a title whose link follows the service, never one forced
        bool connection = false;   // the Xbox LIVE connection and the sign-in changed: a title released to it only
    };

    constexpr Arrival ArrivalFor(bool linkFollowsService, bool serviceUp, bool liveMayArriveLate, bool liveNow)
    {
        return Arrival{ linkFollowsService && serviceUp, liveMayArriveLate && serviceUp && liveNow };
    }

    // What Live() says: asked when the title starts, and then kept for the run, unless the title may have it
    // arrive late.
    class LiveOnce
    {
    public:
        template <typename F>
        bool Get(F liveNow, bool mayArriveLate) const
        {
            const int settled = settled_.load(std::memory_order_acquire);
            if (settled >= 0 && !mayArriveLate) return settled != 0;
            return liveNow();
        }
        // The first answer is the one kept.
        void Settle(bool liveNow)
        {
            int expected = -1;
            settled_.compare_exchange_strong(expected, liveNow ? 1 : 0, std::memory_order_acq_rel);
        }
        bool Settled() const { return settled_.load(std::memory_order_acquire) >= 0; }

    private:
        std::atomic<int> settled_{ -1 };
    };
}
