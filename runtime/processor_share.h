#pragma once
// The console's hardware thread 1, which a phone does not share.
//
// Modern Warfare 3, Ghosts and Advanced Warfare run their third job worker
// on the console's hardware thread 1, with the database thread that reads the
// fastfiles (and whatever else the title put there). So that the two take
// turns on it, the worker holds the others while it has work: it resets an
// event before it goes through its queues and sets it when it has nothing
// left, and a thread that shares the hardware thread stops at each point
// where it can be stopped until the event is set again --
//
//     SetEvent(the workers' wake); Sleep(0);
//     if (KeGetCurrentProcessorNumber() == 1)
//         WaitForSingleObject(the event, INFINITE);
//
// (Ghosts' multiplayer: sub_82437600, called from the fastfile's inflate
// loop; the worker's loop is sub_8262AEF8, `if (worker == 2)` around the two
// thunks sub_82437718 and sub_82437728.) Nothing but the processor number
// makes a thread wait there: a thread on another hardware thread never does,
// so the hold shares a processor and guards no data.
//
// Here every guest thread has a host thread and a core of its own, so the
// hold has nothing to share, and what is left of it is this: a job the worker
// takes may block. Ghosts' Lua menus have their garbage collected by a job
// (worker command 0x22, sub_821E8DF8: the state, a full collection or a
// step) that enters the menus' critical section; the main thread queues it
// (sub_821BADA8) and then enters that critical section itself, to run the
// menus' scripts, and under it asks the database for a material that is not
// loaded yet and waits for the database thread (DB_FindXAssetHeader,
// sub_82342978). When the worker on hardware thread 1 is the one that took
// the job and the main thread got to the critical section first, the worker
// waits for the main thread with the database thread held, the database
// thread waits for the worker, and the main thread waits for the database
// thread: the title never starts, and its renderer goes on presenting a black
// frame 120 times a second. On the console the worker on hardware thread 1
// runs only when the database thread, which shares it, lets it, and the two
// workers with a hardware thread to themselves have the job first; here the
// three wake together. On an AYN Thor 6 of 18 first starts of Ghosts'
// Extinction after a fresh install stopped this way, and 6 of 45 later ones
// (docs/android.md).
//
// So the hold is not taken: a reset of that one event is left out
// (kernel/sync_objects.cpp, NtClearEvent), it stays set, and no thread ever
// waits on it. T_DATA_Processor1Free (title.h) is where the title keeps the
// event's handle, 0 in a title without the hold (Modern Warfare 2 only yields
// with Sleep(0); Call of Duty 4, World at War and both Black Ops never read
// the processor number to wait on it). MW2_SHARE_PROCESSOR=1 takes the hold as
// the console does, to measure against; a diagnostics build's
// MW2_DEBUG_LUI_JOB_HOLD=<ms> (processor_share.cpp) then loses the race at
// every start.

#include <cstdint>

#include "env.h"

namespace processor_share
{
    // Whether resetting the event `handle` is the worker's hold: `freeEvent`
    // is the handle the title keeps at T_DATA_Processor1Free, 0 before the
    // title has made the event (no handle is 0) and in a title without one.
    constexpr bool IsHold(uint32_t handle, uint32_t freeEvent)
    {
        return freeEvent != 0 && handle == freeEvent;
    }

    // MW2_SHARE_PROCESSOR=1: the hold is taken, as on the console.
    inline bool Kept()
    {
        static const bool kept = env::Flag("MW2_SHARE_PROCESSOR");
        return kept;
    }
}
