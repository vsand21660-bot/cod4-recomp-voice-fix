// What the hang monitor makes of a ring batch that has run for seconds
// (runtime/gpu/batch_watch.h): a hang, unless what took the time is a level's
// pipelines. A Mali's first visit stands still for them one after another, and
// a look that fell between two of them called the batch a hang in whatever
// stage the consumer had reached ("HANG DETECTED" in Draw_TexturesFor, with
// every thread's stack, in the log a player shares). Times are made up, in
// milliseconds.
#include "batch_watch.h"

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

    using namespace gpu::batch_watch;
}

int main()
{
    // Short of four seconds nothing is said, whatever the batch is doing.
    Check(Judge(0, 0, false) == Verdict::Fine, "a batch just begun is fine");
    Check(Judge(kHangMilliseconds - 1, 0, false) == Verdict::Fine, "a batch a millisecond short of four seconds is fine");
    Check(Judge(kHangMilliseconds - 1, kHangMilliseconds - 1, true) == Verdict::Fine,
          "a batch a millisecond short of four seconds is fine at a pipeline too");

    // Four seconds in which the consumer stood still for no pipeline: a hang.
    Check(Judge(kHangMilliseconds, 0, false) == Verdict::Hang, "four seconds of something else is a hang");
    Check(Judge(60000, 100, false) == Verdict::Hang, "a minute with a tenth of a second of pipelines in it is a hang");

    // The K56's: a batch 4704 ms old looked at in Draw_TexturesFor, between
    // two of the pipelines it stood still for.
    Check(Judge(4704, 4500, false) == Verdict::Pipelines,
          "a batch that stood still for pipelines is not a hang in the stage it reached after");
    // At a pipeline now, however little is counted yet: the one under way is
    // counted from when it began, but the two times are not read at one moment.
    Check(Judge(5015, 0, true) == Verdict::Pipelines, "a batch at a pipeline is building pipelines");
    Check(Judge(5015, 5000, true) == Verdict::Pipelines, "a batch at a pipeline it has waited five seconds for");

    // A hang after a first visit's waits in the same batch: four seconds of
    // something else on top of them, and not before.
    Check(Judge(9600 + kHangMilliseconds - 1, 9600, false) == Verdict::Pipelines,
          "the waits and less than four seconds more are the waits");
    Check(Judge(9600 + kHangMilliseconds, 9600, false) == Verdict::Hang,
          "four seconds of something else after the waits is a hang");

    // More counted than the batch has run (read at two moments): nothing else took the time.
    Check(Judge(kHangMilliseconds, kHangMilliseconds + 1000, false) == Verdict::Pipelines,
          "more pipeline time than the batch's own is all pipelines");

    if (g_failures) return 1;
    std::puts("batch-watch-test ok");
    return 0;
}
