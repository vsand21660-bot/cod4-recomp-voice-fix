#pragma once
// The title's signs of life.
//
// A title asks for the controllers once a frame from its main thread
// (XamInputGetState, kernel/input.cpp), whatever it is showing: a logo, a
// film it lets the player skip, a menu, play. Where its main thread does not
// come round for a while, it is waiting for something that shows otherwise:
// a level being loaded, whose fastfiles its database thread reads
// (NtReadFile, kernel/files.cpp), or a frame with something new in it, whose
// draws ask the renderer for pipelines it has not made yet
// (gpu/vulkan/renderer_pipelines.cpp) and wait for a slow driver to compile
// them. A title whose threads wait for each other (processor_share.h has one
// such start) shows none of the three, while its renderer's thread goes on
// presenting the last thing it was told to draw, which at a start is black.
// To the frame counter and to a look at the frames
// (gpu/vulkan/picture_probe.h) that is a driver that draws nothing; this is
// what tells the two apart (FrameWatch.kt: a minute of one colour from a
// title that has given no sign of life for half of it is the title's doing,
// not the driver's).
//
// Not every read is a sign: the title's sound goes on streaming from its
// files while the threads that load wait for each other (a stopped start on
// an AYN Thor read from some file all through its black minute).
//
// The time counts from the title's start until its first sign, so a title
// that stops before its first frame is as quiet as one that stops after; and
// the time the app spent behind another (away.h) is left out: a game held in
// the background has not stopped.
//
// Each time the main thread comes round, how long it had been away and the
// longest of that without another sign are handed back, and the log says so
// when it was long (kernel/input.cpp): that line is how the watch's half
// minute is checked against real runs.
//
// Kept apart so it can be tested on its own (tests/title_pulse_test.cpp);
// times are milliseconds on one clock the caller chooses.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>

namespace title_pulse
{
    // What a time round ends: the whole seconds the main thread had not come
    // round for, and the longest stretch of them without another sign.
    struct Round
    {
        int32_t seconds = 0;
        int32_t still = 0;
    };

    // Seconds away from which a time round is worth a line of the log.
    inline constexpr int32_t kWorthSaying = 5;

    class Pulse
    {
    public:
        // The title's own code starts. Once: a later call changes nothing.
        void Start(int64_t nowMs)
        {
            int64_t none = -1;
            start_.compare_exchange_strong(none, nowMs, std::memory_order_relaxed);
        }

        // The main thread came round: it asked for a controller. Any thread.
        Round Beat(int64_t nowMs)
        {
            const int64_t previous = round_.exchange(nowMs, std::memory_order_relaxed);
            const int64_t since = previous >= 0 ? previous : start_.load(std::memory_order_relaxed);
            const int64_t sign = std::max(since, sign_.load(std::memory_order_relaxed));
            const int64_t last = sign >= 0 && nowMs > sign ? nowMs - sign : 0;
            const int64_t still = std::max(still_.exchange(0, std::memory_order_relaxed), last);
            Round round;
            if (since >= 0 && nowMs > since) round.seconds = Seconds(nowMs - since);
            round.still = std::min(Seconds(still), round.seconds);
            return round;
        }

        // Another sign: a fastfile was read from, or a draw asked for a
        // pipeline that had not been made. Any thread.
        void Sign(int64_t nowMs)
        {
            const int64_t sign = std::max({ start_.load(std::memory_order_relaxed),
                                            round_.load(std::memory_order_relaxed),
                                            sign_.exchange(nowMs, std::memory_order_relaxed) });
            // Signs a moment apart are one stretch of work.
            if (sign < 0 || nowMs - sign < 1000) return;
            const int64_t stretch = nowMs - sign;
            int64_t longest = still_.load(std::memory_order_relaxed);
            while (stretch > longest && !still_.compare_exchange_weak(longest, stretch, std::memory_order_relaxed)) {}
        }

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
            if (since < 0 || nowMs <= since) return;
            // A game with other players in it is not held and shows its signs
            // while away: none is ever put past now.
            for (std::atomic<int64_t>* time : { &start_, &round_, &sign_ })
            {
                const int64_t was = time->load(std::memory_order_relaxed);
                if (was >= 0) time->store(std::min(was + (nowMs - since), nowMs), std::memory_order_relaxed);
            }
        }

        // Whole seconds since the title's last sign of life, or since its
        // start when it has shown none; 0 before its start. Any thread.
        int32_t QuietSeconds(int64_t nowMs) const
        {
            const int64_t sign = std::max({ start_.load(std::memory_order_relaxed),
                                            round_.load(std::memory_order_relaxed),
                                            sign_.load(std::memory_order_relaxed) });
            const int64_t since = awaySince_.load(std::memory_order_relaxed);
            const int64_t until = since >= 0 ? since : nowMs;
            if (sign < 0 || until <= sign) return 0;
            return Seconds(until - sign);
        }

    private:
        static int32_t Seconds(int64_t ms) { return int32_t(std::min<int64_t>(ms / 1000, INT32_MAX)); }

        std::atomic<int64_t> start_{ -1 };
        std::atomic<int64_t> round_{ -1 };
        std::atomic<int64_t> sign_{ -1 };
        std::atomic<int64_t> awaySince_{ -1 };
        // The longest stretch without a sign since the last time round.
        std::atomic<int64_t> still_{ 0 };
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
    inline Round Beat() { return detail::pulse.Beat(detail::NowMs()); }
    inline void Sign() { detail::pulse.Sign(detail::NowMs()); }
    inline void Away(bool paused) { detail::pulse.Away(paused, detail::NowMs()); }
    inline int32_t QuietSeconds() { return detail::pulse.QuietSeconds(detail::NowMs()); }
}
