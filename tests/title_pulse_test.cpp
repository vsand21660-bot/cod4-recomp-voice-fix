// The title's signs of life (runtime/title_pulse.h): quiet from its start
// until its main thread first asks for a controller or a thread of its reads
// a file, from the later of the two after that, and not while the app is
// behind another; and what a time round hands back for the log. Times are
// made up, in milliseconds.
#include "title_pulse.h"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdint>

int main()
{
    using title_pulse::Pulse;
    using title_pulse::Round;
    constexpr int64_t kSecond = 1000;

    // Before the title's start nothing is quiet, however late it is.
    {
        Pulse pulse;
        assert(pulse.QuietSeconds(0) == 0);
        assert(pulse.QuietSeconds(500 * kSecond) == 0);
    }
    // A title that stops before its first sign is quiet from its start.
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
    // Ghosts' start that stopped in its menus' scripts: a second of reading,
    // then three threads waiting for each other, no time round and no read.
    {
        Pulse pulse;
        pulse.Start(0);
        pulse.Read(900);
        pulse.Read(1000);
        assert(pulse.QuietSeconds(1000) == 0);
        assert(pulse.QuietSeconds(31 * kSecond) == 30);
        assert(pulse.QuietSeconds(61 * kSecond) == 60);
    }
    // A title that comes round every frame is never quiet and has nothing to
    // say; one that stops later is quiet from its last time round.
    {
        Pulse pulse;
        pulse.Start(0);
        for (int64_t t = 0; t <= 120 * kSecond; t += 16)
        {
            const Round round = pulse.Beat(t);
            assert(round.seconds == 0 && round.still == 0);
            assert(pulse.QuietSeconds(t + 16) == 0);
        }
        assert(pulse.QuietSeconds(150 * kSecond - 1) == 29);
        assert(pulse.QuietSeconds(150 * kSecond) == 30);
    }
    // A level being loaded: the main thread away for forty seconds, the
    // database thread reading all the while. Never quiet; the time round says
    // how long it was, and that no second of it went without a read.
    {
        Pulse pulse;
        pulse.Start(0);
        pulse.Beat(1 * kSecond);
        for (int64_t t = 1 * kSecond + 200; t <= 41 * kSecond; t += 200)
        {
            pulse.Read(t);
            assert(pulse.QuietSeconds(t + 199) == 0);
        }
        assert(pulse.QuietSeconds(43 * kSecond) == 2);
        const Round round = pulse.Beat(41 * kSecond + 500);
        assert(round.seconds == 40);
        assert(round.still == 0);
    }
    // A load that stands still in the middle: reads for ten seconds, nothing
    // for twelve, reads again, and the main thread back at thirty.
    {
        Pulse pulse;
        pulse.Start(0);
        pulse.Beat(0);
        for (int64_t t = 100; t <= 10 * kSecond; t += 100) pulse.Read(t);
        assert(pulse.QuietSeconds(22 * kSecond) == 12);
        for (int64_t t = 22 * kSecond; t <= 29 * kSecond; t += 100) pulse.Read(t);
        Round round = pulse.Beat(30 * kSecond);
        assert(round.seconds == 30);
        assert(round.still == 12);
        // The next time round begins afresh.
        round = pulse.Beat(30 * kSecond + 16);
        assert(round.seconds == 0 && round.still == 0);
    }
    // The time behind another app is not quiet time: the count stands still
    // there and goes on from the resume, for the watch and for the log.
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
        const Round round = pulse.Beat(540 * kSecond);
        assert(round.seconds == 35);
        assert(round.still == 35);
    }
    // The same for a title that has shown no sign yet: its start moves with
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
    // The run's own, on the steady clock: not quiet right after a sign.
    title_pulse::Start();
    title_pulse::Read();
    const Round round = title_pulse::Beat();
    assert(round.seconds == 0 && round.still == 0);
    assert(title_pulse::QuietSeconds() == 0);
    return 0;
}
