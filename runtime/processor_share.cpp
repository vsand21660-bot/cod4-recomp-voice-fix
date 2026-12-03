// The start that never ends, on demand (processor_share.h): a diagnostics
// build's way to lose the race at every start instead of at one in three.
//
// MW2_DEBUG_LUI_JOB_HOLD=<ms>, for the first eight of the Lua menus' garbage
// collections on a worker:
//
//  - a thread that waits for work on another hardware thread than the
//    console's 1 comes back from that wait a millisecond late, so the worker
//    on hardware thread 1 is the one that takes the job;
//  - the worker that took it waits <ms> before it runs it, so the main thread
//    is in the menus' critical section, asking the database for what the
//    scripts name, by the time the job asks for the section.
//
// MW2_DEBUG_LUI_JOB_YIELD_US=<us> beside it, where that does not suffice:
// until the first collection is taken, a thread on hardware thread 1 waits
// <us> at each of its yields, so the database thread has not yet loaded what
// the menus' scripts ask for when they ask.
//
// With the hold taken (MW2_SHARE_PROCESSOR=1; every build before 3 December
// 2026) such a start of Ghosts' multiplayer stops for good, as the one in
// processor_share.h (9 of 9 on an AYN Thor): the database thread is held
// from the moment the worker woke. Without the hold the worker waits for the
// main thread, the database thread loads what the main thread asked for, and
// the title goes on, a little late (10 of 10). Ghosts' campaign and Advanced
// Warfare's went on with the hold as well, in one start each: their menus
// were asking the database for nothing while the collection waited.
//
// Only what the title does is delayed; no event is touched from here, so what
// is seen is the title's own hold meeting the title's own critical section.
#include <ppc_recomp_shared.h>
#include "title.h"
#include "diagnostics.h"
#include "log.h"

#include <atomic>
#include <chrono>
#include <thread>

#if MW2_DIAGNOSTICS && defined(T_LUI_WorkerJob) && defined(T_Job_WakeWait) && defined(T_DB_Yield)
namespace
{
    constexpr uint32_t kJobs = 8;
    std::atomic<uint32_t> g_jobs{ 0 };

    uint32_t HoldMs()
    {
        static const uint32_t ms = uint32_t(diag::Number("MW2_DEBUG_LUI_JOB_HOLD"));
        return ms;
    }

    uint32_t YieldUs()
    {
        static const uint32_t us = uint32_t(diag::Number("MW2_DEBUG_LUI_JOB_YIELD_US"));
        return us;
    }

    // KPCR.CurrentProcessorNumber, where the title reads it (kernel/threads.cpp).
    bool OnProcessor1(const PPCContext& ctx, uint8_t* base) { return PPC_LOAD_U8(ctx.r13.u32 + 268) == 1; }
}

GUEST_HOOK(T_Job_WakeWait)
{
    GUEST_ORIG(T_Job_WakeWait)(ctx, base);
    if (HoldMs() && g_jobs.load(std::memory_order_relaxed) < kJobs && !OnProcessor1(ctx, base))
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
}

GUEST_HOOK(T_DB_Yield)
{
    if (HoldMs() && YieldUs() && g_jobs.load(std::memory_order_relaxed) == 0 && OnProcessor1(ctx, base))
        std::this_thread::sleep_for(std::chrono::microseconds(YieldUs()));
    GUEST_ORIG(T_DB_Yield)(ctx, base);
}

GUEST_HOOK(T_LUI_WorkerJob)
{
    if (const uint32_t ms = HoldMs())
    {
        const uint32_t job = g_jobs.fetch_add(1, std::memory_order_relaxed);
        if (job < kJobs)
        {
            LOGW("processor share: MW2_DEBUG_LUI_JOB_HOLD: the Lua menus' collection %u of %u is on %s, which waits %u ms"
                 " before it asks for the menus' critical section",
                 job + 1, kJobs,
                 OnProcessor1(ctx, base) ? "the worker on the console's hardware thread 1" : "a worker on another hardware thread",
                 ms);
            std::this_thread::sleep_for(std::chrono::milliseconds(ms));
        }
    }
    GUEST_ORIG(T_LUI_WorkerJob)(ctx, base);
}
#endif
