// Whether a Mali builds a first visit's pipelines side by side
// (runtime/gpu/vulkan/parallel_pipelines.h): on unasked only where it was
// measured, an Arm GPU under driver r41 with two compile threads or more; off
// for every other chip, for every other release (r38, r40, r42, r48, r49 and
// on), for a phone with threads for one; MW2_PARALLEL_PIPELINES=1 turns it on
// anywhere, 0 off, and without async pipelines it is off.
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
    Check(Decide(kArm, Version(41, 0), 6, -1, true).on && Decide(kArm, Version(41, 1000), 6, -1, true).on,
          "the patch level does not matter, the release does: r41p0 and r41p1000");
    // Every other release is off unasked, and on when asked.
    for (uint32_t release : { 26u, 32u, 37u, 38u, 40u, 42u, 44u, 48u, 49u, 54u, 56u })
    {
        const std::string r = "r" + std::to_string(release);
        Check(!On(kArm, release, 6), r + " is off unasked");
        Check(On(kArm, release, 6, 1), r + " is on when MW2_PARALLEL_PIPELINES=1");
        Check(!On(kArm, release, 6, 0), r + " is off with MW2_PARALLEL_PIPELINES=0");
    }
    Check(!Decide(kArm, Version(40, 1000), 6, -1, true).on && !Decide(kArm, Version(42, 0), 6, -1, true).on,
          "r40 with a high patch and r42p0 are off");
    Check(kFirstRelease == 41 && kFirstRefusedRelease == 42, "the range is r41 alone");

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
    Check(std::string(Decide(kArm, Version(41, 0), 6, -1, true).why) == "a Mali, driver r41", "the reason, on");
    Check(std::string(Decide(kArm, Version(54, 0), 6, -1, true).why) ==
              "a Mali driver other than r41: MW2_PARALLEL_PIPELINES=1 tries it", "the reason, r54");
    Check(std::string(Decide(kArm, Version(38, 1), 6, -1, true).why) ==
              "a Mali driver other than r41: MW2_PARALLEL_PIPELINES=1 tries it", "the reason, r38p1");
    Check(std::string(Decide(kArm, Version(41, 0), 1, -1, true).why) == "fewer than two compile threads", "the reason, one thread");
    Check(std::string(Decide(0x5143, Version(41, 0), 6, -1, true).why) == "not a Mali", "the reason, not a Mali");
    Check(std::string(Decide(kArm, Version(54, 0), 6, 1, true).why) == "MW2_PARALLEL_PIPELINES=1", "the reason, asked");

    if (g_failures)
    {
        std::printf("%d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("parallel pipelines ok\n");
    return 0;
}
