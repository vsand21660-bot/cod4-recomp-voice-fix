// Which reset of an event is the job worker's hold on the console's hardware
// thread 1 (runtime/processor_share.h): the one event the title keeps for it,
// once the title has made it, and no other.
#include "processor_share.h"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdint>

int main()
{
    using processor_share::IsHold;

    // Ghosts' start on the Thor: the event's handle was 00010014, and the
    // workers' wake, which is reset as ever, 00010010.
    static_assert(IsHold(0x00010014, 0x00010014));
    static_assert(!IsHold(0x00010010, 0x00010014));
    // The word the title keeps the handle in is 0 before it has made the
    // event, and in a title without the hold: nothing is the hold then, a
    // handle of 0 least of all.
    static_assert(!IsHold(0x00010014, 0));
    static_assert(!IsHold(0, 0));

    // Not only where the compiler works it out.
    volatile uint32_t handle = 0xF8000004;
    assert(IsHold(handle, 0xF8000004));
    assert(!IsHold(handle, 0xF8000008));
    return 0;
}
