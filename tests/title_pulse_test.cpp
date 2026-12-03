// When the title last came round (runtime/title_pulse.h): quiet from its
// start until it first asks for a controller, from each time it asks after
// that, and not while the app is behind another. Times are made up, in
// milliseconds.
#include "title_pulse.h"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdint>

int main()
{
    using title_pulse::Pulse;
    constexpr int64_t kSecond = 1000;

    // Before the title's start nothing is quiet, however late it is.
    {
        Pulse pulse;
        assert(pulse.QuietSeconds(0) == 0);
        assert(pulse.QuietSeconds(500 * kSecond) == 0);
    }
    // A title that stops before it first comes round is quiet from its start:
    // Ghosts' start that stopped in its menus' scripts never asked for a
    // controller.
    {
        Pulse pulse;
        pulse.Start(10 * kSecond);
        assert(pulse.QuietSeconds(10 * kSecond) == 0);
        assert(pulse.QuietSeconds(10 * kSecond + 999) == 0);
        assert(pulse.QuietSeconds(11 * kSecond) == 1);
        assert(pulse.QuietSeconds(70 * kSecond) == 60);
        // The start is said once: a second call does not begin the count again.
        pulse.Start(60 * kSecond);
        assert(pulse.QuietSeconds(70 * kSecond) == 60);
    }
    // Each time round begins the count again: a title that comes round every
    // frame is never quiet, and one that stops later is quiet from its last.
    {
        Pulse pulse;
        pulse.Start(0);
        for (int64_t t = 0; t <= 120 * kSecond; t += 16)
        {
            pulse.Beat(t);
            assert(pulse.QuietSeconds(t + 16) == 0);
        }
        assert(pulse.QuietSeconds(150 * kSecond - 1) == 29);
        assert(pulse.QuietSeconds(150 * kSecond) == 30);
    }
    // The time behind another app is not quiet time: the count stands still
    // there and goes on from the resume.
    {
        Pulse pulse;
        pulse.Start(0);
        pulse.Beat(5 * kSecond);
        pulse.Away(true, 20 * kSecond);
        assert(pulse.QuietSeconds(20 * kSecond) == 15);
        assert(pulse.QuietSeconds(500 * kSecond) == 15);
        pulse.Away(true, 30 * kSecond);             // said twice: the first counts
        pulse.Away(false, 520 * kSecond);
        assert(pulse.QuietSeconds(520 * kSecond) == 15);
        assert(pulse.QuietSeconds(535 * kSecond) == 30);
    }
    // The same for a title that has not come round yet: its start moves with
    // the pause.
    {
        Pulse pulse;
        pulse.Start(1 * kSecond);
        pulse.Away(true, 11 * kSecond);
        pulse.Away(false, 111 * kSecond);
        assert(pulse.QuietSeconds(111 * kSecond) == 10);
        assert(pulse.QuietSeconds(131 * kSecond) == 30);
    }
    // A game with other players in it is not held and comes round while
    // away: its last time is never put past now.
    {
        Pulse pulse;
        pulse.Start(0);
        pulse.Away(true, 10 * kSecond);
        pulse.Beat(50 * kSecond);
        assert(pulse.QuietSeconds(60 * kSecond) == 0);
        pulse.Away(false, 100 * kSecond);
        assert(pulse.QuietSeconds(100 * kSecond) == 0);
        assert(pulse.QuietSeconds(130 * kSecond) == 30);
    }
    // A resume nobody paused, and a pause before the start, change nothing.
    {
        Pulse pulse;
        pulse.Away(false, 5 * kSecond);
        pulse.Away(true, 6 * kSecond);
        pulse.Away(false, 7 * kSecond);
        assert(pulse.QuietSeconds(8 * kSecond) == 0);
        pulse.Start(8 * kSecond);
        pulse.Away(false, 9 * kSecond);
        assert(pulse.QuietSeconds(18 * kSecond) == 10);
    }
    // The run's own, on the steady clock: not quiet right after a time round.
    title_pulse::Start();
    title_pulse::Beat();
    assert(title_pulse::QuietSeconds() == 0);
    return 0;
}
