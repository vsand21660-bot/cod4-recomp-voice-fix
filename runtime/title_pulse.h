#pragma once
// When the title last came round its loop.
//
// A title asks for the controllers once a frame from its main thread
// (XamInputGetState, kernel/input.cpp), whatever it is showing: a logo, a
// film it lets the player skip, a menu, play. A title whose main thread has
// stopped -- waiting for a thread that waits for it (processor_share.h has
// one such start) -- asks no more, while its renderer's thread goes on
// presenting the last thing it was told to draw, which at a start is black.
// To the frame counter and to a look at the frames (gpu/vulkan/
// picture_probe.h) that is a driver that draws nothing; this is what tells
// the two apart (FrameWatch.kt: a minute of one colour from a title that has
// not come round for half of it is the title's doing, not the driver's).
//
// The time counts from the title's start until it has come round once, so a
// title that stops before its first frame is as quiet as one that stops
// after; and the time the app spent behind another (away.h) is left out: a
// game held in the background has not stopped.
//
// Kept apart so it can be tested on its own (tests/title_pulse_test.cpp);
// times are milliseconds on one clock the caller chooses.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>

namespace title_pulse
{
    class Pulse
    {
    public:
        // The title's own code starts. Once: a later call changes nothing.
        void Start(int64_t nowMs)
        {
            int64_t none = -1;
            last_.compare_exchange_strong(none, nowMs, std::memory_order_relaxed);
        }

        // The title came round. Any thread.
        void Beat(int64_t nowMs) { last_.store(nowMs, std::memory_order_relaxed); }

        // The app went behind another, or came back: the time between the two
        // is taken out of the quiet. One thread (the app's).
        void Away(bool paused, int64_t nowMs)
        {
            if (paused)
            {
                int64_t none = -1;
                awaySince_.compare_exchange_strong(none, nowMs, std::memory_order_relaxed);
                return;
            }
            const int64_t since = awaySince_.exchange(-1, std::memory_order_relaxed);
            const int64_t last = last_.load(std::memory_order_relaxed);
            if (since < 0 || last < 0 || nowMs <= since) return;
            // A game with other players in it is not held and comes round
            // while away: its last time is never put past now.
            last_.store(std::min(last + (nowMs - since), nowMs), std::memory_order_relaxed);
        }

        // Whole seconds since the title last came round, or since its start
        // when it has not yet; 0 before its start. Any thread.
        int32_t QuietSeconds(int64_t nowMs) const
        {
            const int64_t last = last_.load(std::memory_order_relaxed);
            const int64_t since = awaySince_.load(std::memory_order_relaxed);
            const int64_t until = since >= 0 ? since : nowMs;
            if (last < 0 || until <= last) return 0;
            return int32_t(std::min<int64_t>((until - last) / 1000, INT32_MAX));
        }

    private:
        std::atomic<int64_t> last_{ -1 };
        std::atomic<int64_t> awaySince_{ -1 };
    };

    namespace detail
    {
        inline Pulse pulse;

        inline int64_t NowMs()
        {
            return std::chrono::duration_cast<std::chrono::milliseconds>(
                       std::chrono::steady_clock::now().time_since_epoch()).count();
        }
    }

    // The run's own, on the steady clock.
    inline void Start() { detail::pulse.Start(detail::NowMs()); }
    inline void Beat() { detail::pulse.Beat(detail::NowMs()); }
    inline void Away(bool paused) { detail::pulse.Away(paused, detail::NowMs()); }
    inline int32_t QuietSeconds() { return detail::pulse.QuietSeconds(detail::NowMs()); }
}
