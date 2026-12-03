#pragma once
// What a ring batch that has run for seconds is, for the hang monitor
// (runtime/crash.cpp): the consumer hung, or a level's pipelines being built.
// The rule only, with no clock and no device in it
// (tests/batch_watch_test.cpp).
//
// The monitor called a batch of four seconds a hang unless the consumer was
// building a pipeline at the moment it looked. A first visit to a level on a
// Mali stands still for its pipelines one after another (miss_budget.h), and
// between two of them the consumer goes on with the draw: a look that fell
// there found a batch seconds old in `Draw_TexturesFor`, wrote "HANG DETECTED:
// GPU ring batch running for 4704 ms" and every thread's stack into the log a
// player shares, and the hang was read into it. The stage, besides, was
// written by the threads that build pipelines as well as by the consumer, so
// what it named was whichever of them wrote last.
//
// So the time the consumer stood still for pipelines in the batch is counted
// (vk::renderer::StoodForPipelines) and taken off: a hang is four seconds of
// anything else.
#include <cstdint>

namespace gpu::batch_watch
{
    // A batch is looked at once it has run this long.
    constexpr uint64_t kHangMilliseconds = 4000;

    enum class Verdict
    {
        Fine,        // not long enough to say anything of
        Pipelines,   // long for the pipelines it stood still for
        Hang,        // long for something else
    };

    // `elapsedMs`: how long the batch has run; `pipelineMs`: how much of that
    // the consumer stood still for pipelines, the one it stands for now
    // included; `atPipeline`: whether it is building or waiting for one now.
    constexpr Verdict Judge(uint64_t elapsedMs, uint64_t pipelineMs, bool atPipeline)
    {
        if (elapsedMs < kHangMilliseconds) return Verdict::Fine;
        if (atPipeline) return Verdict::Pipelines;
        const uint64_t other = elapsedMs - (pipelineMs < elapsedMs ? pipelineMs : elapsedMs);
        return other < kHangMilliseconds ? Verdict::Pipelines : Verdict::Hang;
    }
}
