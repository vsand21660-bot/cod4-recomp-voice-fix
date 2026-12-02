#pragma once
// When the blank timer may stop while the game is away (gpu.cpp's
// VBlankWorker, runtime/away.h).
//
// D3D's interrupt handler retires a queued flip only at a blank, and a
// title's render thread waits for that retirement before it starts its next
// frame. Black Ops III's 2_Backend polls the device's pending-swap count
// (sub_82478270, through sub_826B44F0's wait loop) in guest code alone, with
// no kernel call the pause gate could hold it at: with the blanks stopped
// the moment the app left the front, the swap it had just made was never
// retired and the thread spun at a whole core for as long as the game was
// in the background. So the timer runs on until every swap the title made
// has had the blanks that flip it, with the ring read to its end (the swap's
// packet executed); the render thread then makes its next frame and is held
// at VdSwap, and the timer stops after that swap's blanks too.
//
// Used by the blank timer's thread alone.

#include <cstdint>

class BlankHold
{
public:
    // A flip waits for at most the presentation interval's blanks after the
    // last one: one at the console's pacing, four at the slowest interval
    // D3D has (D3DPRESENT_INTERVAL_FOUR).
    static constexpr uint32_t kBlanks = 4;

    // A blank was raised: `swaps` is the title's count of VdSwap calls then,
    // `ringRead` whether the ring consumer had executed everything written
    // to the ring. A blank before a new swap, or before its packet was
    // executed, flips nothing of it and is not counted.
    void Raised(uint64_t swaps, bool ringRead)
    {
        if (swaps != swaps_ || !ringRead)
        {
            swaps_ = swaps;
            since_ = 0;
            return;
        }
        if (since_ < kBlanks) since_++;
    }

    // Whether every swap so far, `swaps` of them, has had its blanks: the
    // timer may stop until the game is back.
    bool Flipped(uint64_t swaps) const { return swaps == swaps_ && since_ >= kBlanks; }

private:
    uint64_t swaps_ = 0;
    uint32_t since_ = 0;
};
