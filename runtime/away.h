#pragma once
// The game is away: nobody sees or hears it. On Android the app's activity is
// not in front (window.cpp closes the gate in nativeSetPaused and opens it on
// resume); a desktop diagnostics build closes it on a schedule for tests
// (MW2_PAUSE_AT, away.cpp). Every part of the runtime that runs the title
// stops at the gate while it is closed (Wait), so a game left in the
// background uses no processor: the frame loop once a frame (VdSwap), the
// mixer once a mixer frame, the ring consumer and the blank timer when idle,
// and every thread of the title's that runs out a wait's time, sleeps or
// yields (kernel::HoldWhileAway). Modern Warfare 3's multiplayer took 240% of
// an AYN Thor's behind another app, rendering frames nobody saw.
//
// A game with other players in it (OnlineWithOthers) is not held, so their
// match goes on; its frames are paced to ten a second (PaceWhileAway).
//
// Inline, so the kernel's sources that hold here link without the rest of the
// runtime (the unit tests compile them on their own).

#include "pause_gate.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <thread>

namespace away
{
    namespace detail
    {
        inline PauseGate gate;
        // When the title last took a datagram from another copy (NoteOthersHeard).
        inline std::atomic<int64_t> othersHeardNs{ 0 };

        inline int64_t SteadyNs()
        {
            return std::chrono::duration_cast<std::chrono::nanoseconds>(
                       std::chrono::steady_clock::now().time_since_epoch()).count();
        }
    }

    // The title took a datagram from another copy of the game: through the
    // online service (relay, LAN or Steam), whoever hosts (net.cpp's recvfrom
    // and a lobby stream's recv). A match or a lobby with other players sends
    // several a second; bots, the campaign and a game alone send none to this
    // copy, and with no service (MW2_NETWORK=none) nothing else can reach it.
    inline void NoteOthersHeard()
    {
        detail::othersHeardNs.store(detail::SteadyNs(), std::memory_order_relaxed);
    }
    // Whether it took one in the last `seconds`.
    inline bool OthersHeard(double seconds)
    {
        const int64_t heard = detail::othersHeardNs.load(std::memory_order_relaxed);
        return heard && double(detail::SteadyNs() - heard) < seconds * 1e9;
    }

    // Away: nothing is presented, the sound stream is paused (Android), and
    // the title is held (WaitWhilePaused).
    inline bool Paused() { return detail::gate.Closed(); }

    // Other players are in this game with the player: a game held while they
    // play is a host gone or a player timed out, and their match ends with
    // it. Five seconds is many of a match's or a lobby's packets.
    inline bool OnlineWithOthers() { return OthersHeard(5.0); }

    // Blocks while away, until back or the run ends; true when it waited.
    // With other players in the game it returns at once, unless `evenOnline`
    // (the mixer and the voice capture: nobody hears them): the frame loop is
    // then only slowed (PaceWhileAway).
    inline bool WaitWhilePaused(bool evenOnline = false)
    {
        if (!detail::gate.Closed()) return false;
        if (!evenOnline && OnlineWithOthers()) return false;
        return detail::gate.Wait();
    }

    // Away and not held (OnlineWithOthers): a game kept running for the
    // others has nobody to draw for, and ten frames a second keep its
    // simulation and its packets going with a fraction of the drawing of play.
    inline void PaceWhileAway()
    {
        constexpr auto kFrame = std::chrono::milliseconds(100);
        static thread_local std::chrono::steady_clock::time_point next{};
        if (!detail::gate.Closed()) return;
        const auto now = std::chrono::steady_clock::now();
        if (now < next) std::this_thread::sleep_until(next);
        next = std::max(now, next) + kFrame;
    }

    // Closes (`paused`) or opens the gate, and tells the stall watchdog, which
    // must not read the pause as a hang (away.cpp).
    void Set(bool paused);
    // The run is ending: nothing is held from now on, so its shutdown can
    // join the runtime's threads.
    inline void Release() { detail::gate.Release(); }

    // MW2_PAUSE_AT=<s>:<s>[,<s>:<s>...] (desktop diagnostics builds): the run
    // goes away at each first time, in seconds from the start, and comes back
    // at the second, as an Android app's onPause and onResume do it. For
    // measuring what a title does in the background on a PC.
    void StartSchedule();
}
