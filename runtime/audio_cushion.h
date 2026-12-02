// How far ahead of the device the mixer keeps the sound sink, beyond what
// the device takes at once (android/audio.cpp; the mixer's thread asks it
// for its frames, apu/audio.cpp reads it).
//
// A processor with more to do than it has cores for runs the mixer, and what
// the mixer waits for (the title's sound threads, in the same frame), tens of
// milliseconds late several times a second. Each late spell is a gap in the
// sound unless the sink holds enough to play through it, and what the sink
// holds is latency: a gunshot behind its muzzle flash, a movie's speech behind
// its picture. So the sink holds as little as the device needs while the
// mixer is on time, and more as it is not, from two things it hears:
//
//  - How late the mixer has been (Late): the third most lateness of this
//    quarter-minute's spells or of the one before's. The third, because one or
//    two long ones are a level starting, where the sound would be late by
//    them for half a minute to cover a pause that is over (the AYN Thor's
//    start of Seoul: 27 ms more for the level's first half minute, by the
//    most). That is also why it is not enough alone: a story movie's sound
//    over a level loading behind it is those one or two long spells, again
//    and again, and the gap in it is the crackle a Snapdragon 730G (two fast
//    cores) player heard (aw-recomp#22).
//
//  - Whether the device has played silence (Underruns): the cushion was not
//    enough, whatever the spells said. Each burst of silence adds three
//    frames (16 ms), no sooner than 150 ms after the last addition, up to
//    160 ms; a quiet half minute gives them back, a frame in five seconds.
//    Silence in the first seconds of a stream, before the mixer has filled
//    it, or after the stream was started again (Reset) is not heard: it is
//    the start, not the processor.
//
// Times are in nanoseconds on any steady clock; a frame is the mixer's 256
// samples at 48 kHz.
#pragma once

#include <algorithm>
#include <cstdint>

namespace audio_cushion
{
    constexpr uint32_t kFrameSamples = 256;
    constexpr uint32_t kRate = 48000;
    constexpr int64_t kFrameNs = 1'000'000'000ll * kFrameSamples / kRate;

    constexpr uint32_t kMostFrames = 30;                   // 160 ms
    constexpr int64_t kLatePeriodNs = 15'000'000'000;
    constexpr int64_t kSpellApartNs = 250'000'000;

    constexpr uint32_t kRaiseFrames = 3;
    constexpr int64_t kRaiseApartNs = 150'000'000;
    constexpr int64_t kQuietNs = 20'000'000'000;
    constexpr int64_t kGiveBackNs = 5'000'000'000;
    constexpr int64_t kStartNs = 3'000'000'000;

    // A period's three longest spells, the longest first, in frames.
    struct Spells
    {
        uint32_t worst[3]{};
        void Add(uint32_t frames)
        {
            for (uint32_t& place : worst)
                if (frames > place) std::swap(frames, place);
        }
    };

    class Cushion
    {
    public:
        // The mixer finished a frame `lateNs` after it was due, at `nowNs`.
        void Late(int64_t lateNs, int64_t nowNs)
        {
            // The frames mixed straight after a late one are late with it: a
            // spell is over when none has been late for a quarter of a
            // second, and after a second in any case -- a processor that is
            // always busy makes one late frame run into the next, and that
            // is many spells, not one.
            if (m_spellFrames && (nowNs - m_lastLateAt >= kSpellApartNs || nowNs - m_spellBegan >= 4 * kSpellApartNs))
            {
                m_now.Add(m_spellFrames);
                m_spellFrames = 0;
            }
            if (nowNs >= m_periodEnds)
            {
                m_before = m_now;
                m_now = Spells{};
                m_periodEnds = nowNs + kLatePeriodNs;
            }
            // The cushion has a frame for the mixer's lateness already.
            if (lateNs > kFrameNs)
            {
                if (!m_spellFrames) m_spellBegan = nowNs;
                m_spellFrames = std::max(m_spellFrames, std::min(kMostFrames, uint32_t((lateNs - 1) / kFrameNs)));
                m_lastLateAt = nowNs;
            }
        }

        // The device has played silence `total` times so far (it only grows),
        // heard at `nowNs`, the mixer's frame being made.
        void Underruns(uint64_t total, int64_t nowNs)
        {
            if (!m_began) { m_began = true; m_ignoreUntil = nowNs + kStartNs; }
            if (nowNs < m_ignoreUntil)
            {
                m_heard = total;
                return;
            }
            if (total != m_heard)
            {
                m_heard = total;
                m_brokeAt = nowNs;
                if (!m_raised || nowNs - m_raisedAt >= kRaiseApartNs)
                {
                    m_boost = std::min(kMostFrames, m_boost + kRaiseFrames);
                    m_raised = true;
                    m_raisedAt = nowNs;
                    m_gaveAt = nowNs;
                }
                return;
            }
            // Quiet for long enough: a frame back every few seconds.
            if (m_boost && nowNs - m_brokeAt >= kQuietNs && nowNs - m_gaveAt >= kGiveBackNs)
            {
                m_boost--;
                m_gaveAt = nowNs;
            }
        }

        // The stream was started again (the app came back, the output was
        // reopened): what the device plays before the mixer has filled it is
        // not heard as silence for a few seconds.
        void Reset(int64_t nowNs, uint64_t total)
        {
            m_began = true;
            m_ignoreUntil = nowNs + kStartNs;
            m_heard = total;
        }

        // Frames beyond what the device takes at once, as of the last call.
        uint32_t Frames() const
        {
            Spells withThis = m_now;
            withThis.Add(m_spellFrames);
            return std::max({ withThis.worst[2], m_before.worst[2], m_boost });
        }

        // What the underruns have added, which is part of Frames.
        uint32_t Heard() const { return m_boost; }

    private:
        Spells m_now, m_before;                         // this period's and the last one's
        uint32_t m_spellFrames = 0;                     // the spell under way
        int64_t m_periodEnds = 0, m_lastLateAt = 0, m_spellBegan = 0;

        uint32_t m_boost = 0;
        uint64_t m_heard = 0;
        bool m_began = false, m_raised = false;
        int64_t m_ignoreUntil = 0, m_brokeAt = 0, m_raisedAt = 0, m_gaveAt = 0;
    };

    // How much faster than its clock the mixer fills the sink, as a share of
    // a frame, when the sink holds `held` frames and is to hold `wanted`: a
    // fiftieth for a frame or two short, an eighth for more, which a cushion
    // just raised needs (a fiftieth is a frame in a hundred and some
    // milliseconds, and a gap does not wait that long).
    constexpr uint32_t HurryDivisor(uint32_t held, uint32_t wanted)
    {
        return wanted >= held + 4 ? 8u : 50u;
    }
}
