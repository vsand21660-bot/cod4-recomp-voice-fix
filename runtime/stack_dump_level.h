#pragma once
// The level a stack dump is written at (runtime/crash.cpp).
//
// A fault's report and a hang's dump are what a log's reader looks for: they
// are written at [E], and the launcher's REPORT A BUG says "the run ended on
// a fault" from their first line (launcher/report.cpp). A sample is not
// either of those: the stall watch (stutters.cpp WatchForStalls) sends the
// process SIGUSR2 when no world frame has come for a second, which is what
// every first visit's pipelines do on a phone whose driver builds them slowly
// (a Mali: 5 to 20 seconds in one frame), and the sample shows what each
// thread is doing meanwhile. Written at [E] it put four hundred to fifteen
// hundred error lines into a log that had no error in it, and the summary a
// player shares counted every stack frame as an error of its own. A sample
// goes to the log at [I], as the pipelines' hold is (crash.cpp "Pipelines being built"); nothing that is wrong is hidden by it, the stall
// itself is still the [w] line "STALL: no world frame since ...".
//
// Kept apart so the choice can be tested (tests/stack_dump_level_test.cpp).

namespace crash
{
    enum class DumpKind
    {
        Fault,    // a crash: the process is ending
        Hang,     // a batch or a watchdog that has given up: the run is wedged
        Sample,   // the stall watch's, or `kill -USR2`: the run goes on
    };

    // The runtime's level letter for a dump of this kind.
    constexpr char DumpLevel(DumpKind kind)
    {
        return kind == DumpKind::Sample ? 'I' : 'E';
    }
}
