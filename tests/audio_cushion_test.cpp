// How much the sound sink holds beyond what the device takes at once
// (runtime/audio_cushion.h): nothing while the mixer is on time and the
// device is not heard playing silence; the third most lateness of the last
// half minute's spells, as it was; and, new with aw-recomp#22, three frames
// for each burst of silence the device played (a story movie's sound over a
// level loading behind it, on two fast cores: one or two long spells over
// and over, never three in a quarter-minute, and a gap in the sound each).
#include "audio_cushion.h"

#include <cstdint>
#include <initializer_list>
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

    using namespace audio_cushion;
    constexpr int64_t kMs = 1'000'000;
    constexpr int64_t kSecond = 1'000'000'000;

    // A mixer that is on time: a frame every 5.333 ms for `seconds`, from `from`.
    int64_t OnTime(Cushion& c, int64_t from, int seconds, uint64_t silences = 0)
    {
        int64_t at = from;
        for (int64_t end = from + seconds * kSecond; at < end; at += kFrameNs)
        {
            c.Late(0, at);
            c.Underruns(silences, at);
        }
        return at;
    }

    // A spell: one frame that comes `frames` frames late, then the ones owed.
    int64_t Spell(Cushion& c, int64_t at, uint32_t frames, uint64_t silences = 0)
    {
        c.Late(int64_t(frames) * kFrameNs + 1, at);
        c.Underruns(silences, at);
        return at + frames * kFrameNs;
    }

    void NothingWhileOnTime()
    {
        Cushion c;
        OnTime(c, 0, 60);
        Check(c.Frames() == 0, "an on-time mixer with a quiet device adds no cushion");
    }

    void TheThirdSpellAsBefore()
    {
        Cushion c;
        int64_t at = OnTime(c, 0, 5);
        at = Spell(c, at, 9);
        at = OnTime(c, at + 300 * kMs, 1);
        Check(c.Frames() == 0, "one long spell (a level starting) adds nothing");
        at = Spell(c, at, 6);
        at = OnTime(c, at + 300 * kMs, 1);
        Check(c.Frames() == 0, "two long spells add nothing");
        at = Spell(c, at, 4);
        Check(c.Frames() == 4, "the third spell sets the cushion: 4 frames");
        Check(c.Heard() == 0, "lateness alone is not the device's silence");
    }

    void SilenceAddsThreeFramesAtATime()
    {
        Cushion c;
        int64_t at = OnTime(c, 0, 5);
        // 40 callbacks of silence over 100 ms are one burst.
        uint64_t silences = 0;
        for (int i = 0; i < 40; i++)
        {
            silences++;
            c.Late(0, at);
            c.Underruns(silences, at);
            at += 2500 * 1000;
        }
        Check(c.Heard() == kRaiseFrames, "a burst of silence adds three frames, once");
        Check(c.Frames() == kRaiseFrames, "and the cushion is that");
        // The same burst going on 200 ms later adds three more.
        at += 200 * kMs;
        silences++;
        c.Underruns(silences, at);
        Check(c.Heard() == 2 * kRaiseFrames, "silence 200 ms after the last addition adds three more");
        // Silence within 150 ms of it adds nothing.
        at += 50 * kMs;
        silences++;
        c.Underruns(silences, at);
        Check(c.Heard() == 2 * kRaiseFrames, "silence 50 ms after it adds nothing");
    }

    void SilenceInTheFirstSecondsIsTheStart()
    {
        Cushion c;
        uint64_t silences = 8;                 // a stream's first callbacks, before the mixer has filled it
        c.Underruns(silences, 1 * kSecond);
        silences += 4;
        c.Underruns(silences, 2 * kSecond);
        Check(c.Heard() == 0, "silence in the first three seconds adds nothing");
        silences++;
        c.Underruns(silences, 4 * kSecond);
        Check(c.Heard() == kRaiseFrames, "silence after them does");
    }

    void AReopenedStreamStartsAgain()
    {
        Cushion c;
        uint64_t silences = 0;
        int64_t at = OnTime(c, 0, 10);
        c.Reset(at, silences);
        silences += 20;                        // the app came back; the sink was refilling
        c.Underruns(silences, at + 1 * kSecond);
        Check(c.Heard() == 0, "silence just after a restart adds nothing");
        silences++;
        c.Underruns(silences, at + 4 * kSecond);
        Check(c.Heard() == kRaiseFrames, "silence well after it does");
    }

    void ItIsGivenBackSlowly()
    {
        Cushion c;
        uint64_t silences = 0;
        int64_t at = OnTime(c, 0, 5);
        for (int burst = 0; burst < 3; burst++)
        {
            silences++;
            c.Underruns(silences, at);
            at += 300 * kMs;
        }
        Check(c.Heard() == 3 * kRaiseFrames, "three bursts: nine frames");
        // Quiet: nothing is given back for twenty seconds.
        at = OnTime(c, at, 19, silences);
        Check(c.Heard() == 3 * kRaiseFrames, "nothing is given back in the first 19 quiet seconds");
        at = OnTime(c, at, 2, silences);
        Check(c.Heard() == 3 * kRaiseFrames - 1, "a frame is given back after twenty");
        at = OnTime(c, at, 5, silences);
        Check(c.Heard() == 3 * kRaiseFrames - 2, "and one more five seconds on");
        at = OnTime(c, at, 60, silences);
        Check(c.Heard() == 0 && c.Frames() == 0, "all of it is back after a minute and a half");
    }

    void ItHasALimit()
    {
        Cushion c;
        uint64_t silences = 0;
        int64_t at = OnTime(c, 0, 5);
        for (int burst = 0; burst < 40; burst++)
        {
            silences++;
            c.Underruns(silences, at);
            at += 200 * kMs;
        }
        Check(c.Heard() == kMostFrames, "160 ms at most");
        Check(c.Frames() == kMostFrames, "in the cushion too");
    }

    void TheLargerOfTheTwoCounts()
    {
        Cushion c;
        uint64_t silences = 0;
        int64_t at = OnTime(c, 0, 5);
        silences++;
        c.Underruns(silences, at);             // 3 frames from silence
        at += 300 * kMs;
        for (uint32_t frames : { 8u, 7u, 6u })
        {
            at = Spell(c, at, frames, silences);
            at = OnTime(c, at + 300 * kMs, 1, silences);
        }
        Check(c.Frames() == 6, "the third spell, 6 frames, is more than the silence's 3");
        Check(c.Heard() == kRaiseFrames, "the silence's share stays what it was");
    }

    void TheSinkFillsFasterWhenFarBehind()
    {
        Check(HurryDivisor(5, 6) == 50 && HurryDivisor(3, 6) == 50, "a frame or two short: a fiftieth");
        Check(HurryDivisor(2, 6) == 8 && HurryDivisor(0, 12) == 8, "four short or more: an eighth");
    }
}

int main()
{
    NothingWhileOnTime();
    TheThirdSpellAsBefore();
    SilenceAddsThreeFramesAtATime();
    SilenceInTheFirstSecondsIsTheStart();
    AReopenedStreamStartsAgain();
    ItIsGivenBackSlowly();
    ItHasALimit();
    TheLargerOfTheTwoCounts();
    TheSinkFillsFasterWhenFarBehind();
    if (g_failures) { std::printf("%d failure(s)\n", g_failures); return 1; }
    std::printf("audio cushion: ok\n");
    return 0;
}
