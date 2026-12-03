// The level a stack dump is written at (runtime/stack_dump_level.h): a fault's
// report and a hang's dump stay at [E], which the launcher's report and the
// log summaries read as an error; a stall's sample, which a first visit's
// slow pipelines cause on a phone with a slow driver, goes at [I].
#include "stack_dump_level.h"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>

int main()
{
    using crash::DumpKind;
    using crash::DumpLevel;
    static_assert(DumpLevel(DumpKind::Fault) == 'E');
    static_assert(DumpLevel(DumpKind::Hang) == 'E');
    static_assert(DumpLevel(DumpKind::Sample) == 'I');
    // The letter is the one the runtime's own info lines carry ("[i] ..."), which the log summary and the
    // report ignore, not the error letter they count.
    assert(DumpLevel(DumpKind::Sample) != DumpLevel(DumpKind::Fault));
    assert(DumpLevel(DumpKind::Hang) == DumpLevel(DumpKind::Fault));
    return 0;
}
