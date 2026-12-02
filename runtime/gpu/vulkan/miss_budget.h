#pragma once
// How much of a frame's colour draws may be skipped for a pipeline still
// compiling (MW2_ASYNC_PIPELINES) before the renderer's thread stands still
// for the next one instead, which is a Mali's alone. The rule only, with no
// device in it (tests/miss_budget_test.cpp); renderer_draw.cpp applies it.
//
// A Mali's driver is given one creation at a time, so a first visit's two
// hundred pipelines are built one after the other, and the draws that wait
// for them are skipped for twenty seconds and more. A title that does not
// clear its colour target (Call of Duty 4) then shows what the frames before
// left where a skipped draw would have drawn: grey, and the HUD's text piled
// up as noise. That is a frame that misses most of what it draws, the level's
// first, where a frame that misses a few in play shows nothing wrong. So a
// frame skips until a tenth of what it has drawn so far is skipped, and the
// next draw that would exceed that waits for its pipeline, which the workers
// build before the others (renderer_pipelines.cpp, WaitForMissedPipeline).
// Everywhere else the share is 0: nothing waits and nothing changes.
#include <cstdint>

namespace vk::miss_budget
{
    constexpr uint32_t kArm = 0x13B5;
    // The share of a Mali's frame that may be skipped, in percent.
    constexpr uint32_t kMaliShare = 10;
    // A frame may always skip this many draws: the first draws of a frame
    // have nothing yet to take a share of, and one new pipeline in play is
    // better skipped (or waited for within the allowance of
    // MW2_PIPELINE_WAIT_MS) than stood still for.
    constexpr uint32_t kFree = 8;
    // The longest a draw stands still for one pipeline, in milliseconds: one
    // the workers have not built by then is skipped from then on.
    constexpr uint32_t kWaitMilliseconds = 3000;
    // What the player is told while a run of waits goes on (a held picture is
    // read as a hang, this as a load): once the waits of a run have taken
    // kNoticeAfterMicroseconds, until kNoticeGapMicroseconds pass without one.
    // A key, not a text: the app says it in the player's language
    // (NoticeKeys.kt, string notice_preparing_graphics: "Preparing graphics
    // for this level (first visit only)..."), and NoticeKeysTest holds the
    // two to this one.
    constexpr const char* kNotice = "notice:preparing_graphics";
    constexpr uint64_t kNoticeAfterMicroseconds = 200'000;
    constexpr int64_t kNoticeGapMicroseconds = 1'500'000;

    // MW2_MISS_SHARE_PCT where it is set (`asked` is -1 where it is not), else
    // the vendor's.
    constexpr uint32_t Share(uint32_t vendorID, int64_t asked)
    {
        return asked >= 0 ? uint32_t(asked > 100 ? 100 : asked) : vendorID == kArm ? kMaliShare : 0;
    }

    // Whether a draw that would be skipped may be: `seen` colour draws of the
    // frame so far counted it, `missed` skipped before it. A draw that is not
    // of the scene (`scene` false: not depth tested and indexed: the HUD's
    // text and boxes, the screen's passes) is never skipped where `uiWaits`:
    // there are few of their pipelines, and a skipped one is what shows as
    // text piled up as noise where the title does not clear its target. 0
    // share is never waiting.
    constexpr bool MaySkip(uint32_t share, uint64_t seen, uint64_t missed, bool scene = true, bool uiWaits = false)
    {
        if (!share) return true;
        if (!scene && uiWaits) return false;
        const uint64_t allowed = seen * share / 100;
        return missed < (allowed > kFree ? allowed : kFree);
    }
}
