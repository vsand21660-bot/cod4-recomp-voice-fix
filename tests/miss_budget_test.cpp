// How much of a frame may be skipped for a pipeline still compiling before
// the next draw waits for its own (runtime/gpu/vulkan/miss_budget.h): a
// tenth on a Mali, whose first visit builds its pipelines one at a time and
// showed a grey picture while every draw was skipped, and nothing anywhere
// else, where every draw is skipped as it was.
#include "miss_budget.h"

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

    using namespace vk::miss_budget;

    // A frame of `draws` colour draws of which `missing`, from the `from`th on,
    // ask for a pipeline that is not built (from 0 with all missing: a level's
    // first frame, which has none built); how many were skipped and how many
    // waited.
    struct Outcome { uint64_t skipped = 0, waited = 0; };
    Outcome Frame(uint32_t share, uint64_t draws, uint64_t missing, uint64_t from = 0)
    {
        Outcome out;
        uint64_t seen = 0, missed = 0;
        for (uint64_t draw = 0; draw < draws; draw++)
        {
            seen++;
            if (draw < from || draw >= from + missing) continue;
            if (MaySkip(share, seen, missed)) { missed++; out.skipped++; }
            else out.waited++;   // its pipeline arrives: the draw is made
        }
        return out;
    }
}

int main()
{
    // The vendor's share: a Mali's, and nothing for any other.
    Check(Share(kArm, -1) == kMaliShare, "an Arm device takes a Mali's share");
    Check(Share(0x5143, -1) == 0, "a Qualcomm device (Adreno, Turnip) takes none");
    Check(Share(0x144D, -1) == 0, "a Samsung device takes none");
    Check(Share(0x1010, -1) == 0, "an Imagination device takes none");
    Check(Share(0, -1) == 0, "an unnamed device takes none");
    // MW2_MISS_SHARE_PCT says otherwise, either way.
    Check(Share(kArm, 0) == 0, "0 turns a Mali's off");
    Check(Share(0x5143, 25) == 25, "25 turns it on elsewhere");
    Check(Share(kArm, 400) == 100, "more than all is all");

    // No share: every draw is skipped, whatever has been seen: the rule that was.
    for (uint64_t seen : { uint64_t(1), uint64_t(100), uint64_t(100000) })
        for (uint64_t missed : { uint64_t(0), uint64_t(50), uint64_t(1000000) })
            Check(MaySkip(0, seen, missed), "no share never waits");

    // A frame may always skip kFree draws, with nothing seen to take a share of.
    for (uint64_t missed = 0; missed < kFree; missed++) Check(MaySkip(kMaliShare, 1, missed), "the free skips");
    Check(!MaySkip(kMaliShare, 1, kFree), "the first draw past the free ones, in a frame of one, waits");

    // A tenth of 2000 draws is 200: the 201st miss waits.
    Check(MaySkip(kMaliShare, 2000, 199), "the 200th skip of 2000 draws");
    Check(!MaySkip(kMaliShare, 2000, 200), "the 201st does not");

    // A first visit's frame, where nothing is built: 2000 draws, all missing.
    // The ones past the share wait, so the frame shows nine in ten of what it
    // draws; skipped alone it showed none.
    {
        const Outcome first = Frame(kMaliShare, 2000, 2000);
        Check(first.skipped * 100 <= 2000 * kMaliShare + 100 * kFree, "a frame of misses skips about a tenth");
        Check(first.skipped + first.waited == 2000, "every miss is skipped or waited for");
        Check(first.waited >= 1700, "and the rest wait");
    }
    // A frame in play that misses 30 of 2000 draws, the way a new area does,
    // from its middle: all skipped, nothing waited for.
    {
        const Outcome play = Frame(kMaliShare, 2000, 30, 1000);
        Check(play.skipped == 30 && play.waited == 0, "thirty misses of 2000 are skipped");
    }
    // Where the share is 0 nothing waits in either.
    Check(Frame(0, 2000, 2000).waited == 0, "no share, no waiting, in a first visit");
    // A draw that is not of the scene (the HUD's, a screen pass) is never
    // skipped where the UI waits, at any point of a frame, and as any other
    // where it does not; and where the share is 0 it is skipped as it was.
    for (uint64_t seen : { uint64_t(1), uint64_t(50), uint64_t(100000) })
    {
        Check(!MaySkip(kMaliShare, seen, 0, false, true), "a UI draw waits where the UI waits");
        Check(MaySkip(kMaliShare, seen, 0, false, false), "a UI draw within the share is skipped where it does not");
        Check(MaySkip(kMaliShare, seen, 0, true, true), "a scene draw within the share is skipped either way");
        Check(MaySkip(0, seen, 7, false, true), "no share skips every draw, a UI one too");
    }

    if (g_failures)
    {
        std::printf("%d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("miss budget ok\n");
    return 0;
}
