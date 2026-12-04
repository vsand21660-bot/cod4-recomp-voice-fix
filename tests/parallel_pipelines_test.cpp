// Whether a Mali builds a first visit's pipelines side by side
// (runtime/gpu/vulkan/parallel_pipelines.h): on from driver r38 to r48 on an
// Arm GPU with two compile threads or more, off for every other chip, for a
// release that crashed a second creation thread, for a phone with threads for
// one, and where MW2_PARALLEL_PIPELINES or async pipelines say otherwise.
#include "parallel_pipelines.h"

#include <cstdint>
#include <cstdio>
#include <string>

namespace
{
    int g_failures = 0;

    void Check(bool ok, const std::string& what)
    {
        if (ok) return;
        g_failures++;
        std::printf("FAILED: %s\n", what.c_str());
    }

    using namespace vk::parallel_pipelines;

    // A Mali's driverVersion is VK_MAKE_VERSION(release, patch, 0): r41p0 is 41.0.0.
    constexpr uint32_t Version(uint32_t release, uint32_t patch) { return (release << 22) | (patch << 12); }

    bool On(uint32_t vendor, uint32_t release, uint32_t threads, int asked = -1, bool async = true)
    {
        return Decide(vendor, Version(release, 0), threads, asked, async).on;
    }
}

int main()
{
    // The K56 as measured: a Mali-G57 under r41p0, with threads to spare.
    Check(On(kArm, 41, 6), "a Mali under r41 builds side by side");
    // The releases the phones reporting run, and the edges of the range.
    Check(On(kArm, 38, 6), "r38 is in");
    Check(On(kArm, 48, 6), "r48 is in");
    Check(!On(kArm, 37, 6), "r37 is out: nothing has been tried on the releases before r38");
    Check(!On(kArm, 26, 6) && !On(kArm, 32, 6), "r26 and r32 are out");
    Check(!On(kArm, 49, 6), "r49 is out: a second creation thread crashed its compiler");
    Check(!On(kArm, 54, 6) && !On(kArm, 56, 6), "r54 and r56 are out");
    // The patch level does not matter, the release does.
    Check(Decide(kArm, Version(41, 7), 6, -1, true).on, "r41p7 is r41");
    Check(Decide(kArm, Version(48, 1000), 6, -1, true).on && !Decide(kArm, Version(49, 0), 6, -1, true).on,
          "r48 with a high patch is in, r49p0 out");

    // Every other chip is as it was.
    Check(!On(0x5143, 41, 6), "a Qualcomm device (Adreno, Turnip) is out");
    Check(!On(0x144D, 41, 6), "a Samsung device is out");
    Check(!On(0x1010, 41, 6), "an Imagination device is out");
    Check(!On(0, 41, 6), "an unnamed device is out");

    // Threads: two or more, or the one thread a Mali had stays.
    Check(!On(kArm, 41, 0) && !On(kArm, 41, 1), "no thread to spare, no change");
    Check(On(kArm, 41, 2), "two threads are enough");
    Check(DefaultThreads(8, 8) == 6, "eight cores to spare: all but one, six at most");
    Check(DefaultThreads(7, 8) == 6 && DefaultThreads(5, 8) == 4, "all but one of the spare cores");
    Check(DefaultThreads(3, 4) == 2, "three spare cores, two threads");
    Check(DefaultThreads(2, 4) == 1 && DefaultThreads(1, 4) == 1, "two spare cores or fewer, one thread");
    Check(DefaultThreads(16, 16) == 6, "never more than six");
    Check(DefaultThreads(0, 32) == 3 && DefaultThreads(0, 8) == 2 && DefaultThreads(0, 4) == 1 && DefaultThreads(0, 0) == 1,
          "threads not held to cores: a quarter of the processor's, three at most, one at least");
    // A phone of four cores with three of them spare: on, with two.
    Check(On(kArm, 41, DefaultThreads(3, 4)), "three spare cores are on");
    Check(!On(kArm, 41, DefaultThreads(2, 4)), "two spare cores are off");

    // The switch: 0 off anywhere, 1 on anywhere, async off beats both.
    Check(!On(kArm, 41, 6, 0), "0 turns it off on a Mali");
    Check(On(0x5143, 41, 6, 1), "1 turns it on elsewhere");
    Check(On(kArm, 54, 6, 1), "1 turns it on under r54");
    Check(On(kArm, 41, 1, 1), "1 turns it on with one thread");
    Check(!On(kArm, 41, 6, -1, false) && !On(kArm, 41, 6, 1, false) && !On(kArm, 41, 6, 0, false),
          "without async pipelines nothing builds for a draw: off");

    // The log says why.
    Check(std::string(Decide(kArm, Version(41, 0), 6, -1, true).why) == "a Mali, driver r38 to r48", "the reason, on");
    Check(std::string(Decide(kArm, Version(54, 0), 6, -1, true).why) == "a Mali driver from r49 on", "the reason, r54");
    Check(std::string(Decide(0x5143, Version(41, 0), 6, -1, true).why) == "not a Mali", "the reason, not a Mali");

    if (g_failures)
    {
        std::printf("%d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("parallel pipelines ok\n");
    return 0;
}
