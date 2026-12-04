#pragma once
// Whether a Mali builds a level's first-visit pipelines side by side, and on
// how many threads. The rule only, with no device and no driver in it
// (tests/parallel_pipelines_test.cpp); pipeline.cpp, renderer.cpp and
// renderer_pipelines.cpp apply it.
//
// A Mali's driver was given one pipeline creation at a time, so a first
// visit's two to four hundred pipelines were built in a row, each draw's
// waited for when the renderer reached it: a Black Ops III bots match's
// longest world frame was 15.3 s on the K56 (Mali-G57, driver r41p0), World
// at War's Semper Fi 9.4 s. "Parallel" is three things that only work
// together (alone, either does little: the look-ahead with one creation at a
// time kept the single compiler at pipelines nobody was waiting for yet, and
// several threads without it were given a frame's pipelines one wait at a
// time):
//   - the driver is given several creations at once (MW2_ONE_PIPELINE_CREATION
//     0), on the compile threads (renderer_pipelines.cpp, CompileThreads);
//   - at a draw that misses its pipeline the command stream is read on, not
//     run, and the pipelines the draws after it will ask for go to those
//     threads at once (MW2_MISS_LOOKAHEAD);
//   - the renderer's thread builds one itself while it stands still
//     (MW2_MISS_HELP).
// Measured on the K56 alone: the hold halved at best, which is what an
// interim is worth; the level's own list built during loading is what takes
// it away (docs/android.md, "A first visit on a Mali").
//
// Where it is on by default, and why there:
//   - a Mali (vendor 0x13B5): it is the one driver that builds a first
//     visit's pipelines in a row; Turnip is given several creations already,
//     and a Qualcomm driver or any other gets nothing changed;
//   - Mali driver releases r38 to r48 (the K56's r41p0 was measured; a second
//     creation thread crashed the compiler of a Mali-G52 and a G57 at r49p1,
//     and a Mali-G68 MC4's compiler hung with two under way before October
//     2026, no release kept: the releases from r49 on have a crash reported
//     and none of the ones before r38 has been tried since);
//   - where the compile threads number at least two: a phone with two or
//     three cores for them gets the one thread it had, and nothing changes.
// MW2_PARALLEL_PIPELINES=0 turns it off anywhere, 1 on in any chip and
// release (the three switches below still say otherwise, each its own).
#include <algorithm>
#include <cstdint>

#include "pipeline_cache_rules.h"

namespace vk::parallel_pipelines
{
    constexpr uint32_t kArm = pipeline::cache_rules::kArm;
    // The first and the first refused Mali release (a driverVersion's
    // release: pipeline::cache_rules::MaliRelease).
    constexpr uint32_t kFirstRelease = 38;
    constexpr uint32_t kFirstRefusedRelease = 49;
    // The fewest compile threads for which it is on unasked, and the most
    // there are unasked (the K56 has two fast cores, and six threads built
    // 10.1 pipelines a second against 5.1 for one).
    constexpr uint32_t kLeastThreads = 2;
    constexpr uint32_t kMostThreads = 6;

    // How many threads compile the pipelines draws wait for, where the
    // driver takes several creations and MW2_COMPILE_THREADS has no number:
    // all but one of the cores a title's spare threads have, six at most,
    // where threads are held to cores (a phone: `spareCores` is not 0);
    // elsewhere a quarter of the processor's threads, three at most.
    constexpr uint32_t DefaultThreads(uint32_t spareCores, uint32_t hardwareThreads)
    {
        if (spareCores) return std::clamp(spareCores - 1, 1u, kMostThreads);
        return std::clamp(hardwareThreads / 4, 1u, 3u);
    }

    struct Plan
    {
        bool on = false;
        // For the log: why, in a few words.
        const char* why = "";
    };

    // `asked`: MW2_PARALLEL_PIPELINES as set (-1 where it is not), `async`:
    // MW2_ASYNC_PIPELINES is not 0 (nothing else builds for a draw),
    // `threads`: DefaultThreads for this phone.
    constexpr Plan Decide(uint32_t vendorID, uint32_t driverVersion, uint32_t threads, int asked, bool async)
    {
        if (!async) return { false, "MW2_ASYNC_PIPELINES=0" };
        if (asked == 0) return { false, "MW2_PARALLEL_PIPELINES=0" };
        if (asked > 0) return { true, "MW2_PARALLEL_PIPELINES" };
        if (vendorID != kArm) return { false, "not a Mali" };
        const uint32_t release = pipeline::cache_rules::MaliRelease(driverVersion);
        if (release < kFirstRelease) return { false, "a Mali driver older than r38" };
        if (release >= kFirstRefusedRelease) return { false, "a Mali driver from r49 on" };
        if (threads < kLeastThreads) return { false, "fewer than two compile threads" };
        return { true, "a Mali, driver r38 to r48" };
    }
}
