#pragma once
#include <algorithm>
#include <array>

namespace liszt {

// Follow (Kerem, 2026-12-13: "if I don't play there is only one pad in the song, when I play these start to build up";
// then: "immediate actions for sound is more good for me ... it should be more immediate").
// His kick (input 1) and the drum pad (input 2) are counted beat by beat; the last four beats (a rolling bar) give the
// ceiling, and at each beat line the level steps toward it, 0 (the pad alone) to 5 (the whole band). The palette says
// which tracks open at which level (Engine: "live <track> <level>"). Nothing here moves the clock: every change lands
// on a beat line, except the very first hit out of silence, which opens level 1 at once (Engine).
// Conditioned (rulebook A-14): the rolling bar smooths (one missed kick in four keeps the level), and the dense switch
// has two thresholds (hysteresis). Stopping empties the rolling bar within four beats: the pad alone again.
struct Follow
{
    // hits in the rolling bar at which the ceiling reaches levels 2, 3, 4 and 5; any hit in it reaches 1
    std::array<float, 4> up { 1.5f, 3, 4.5f, 6 };
    float denseOn = 7, denseOff = 5; // his drums lead: the machine's own percussion steps back
    int rise = 1;                    // beats per level climbed (the build)

    int level = 0, beatsUp = 0, at = 0;
    std::array<int, 4> win {};
    float avg = 0; // hits in the rolling bar
    bool dense = false;

    // one beat's hits in; the level from this beat line on out
    int beat(int hits)
    {
        win[size_t(at++ % 4)] = hits;
        int sum = 0;
        for (int h : win) sum += h;
        avg = float(sum);
        int ceiling = sum > 0 ? 1 : 0;
        if (sum > 0) for (float u : up) ceiling += avg >= u;
        if (level < ceiling) { if (++beatsUp >= std::max(1, rise)) { ++level; beatsUp = 0; } }
        else { beatsUp = 0; level = ceiling; } // down at once: stopping is heard on the beat
        dense = dense ? avg > denseOff : avg >= denseOn;
        return level;
    }
    void reset() { level = beatsUp = at = 0; win = {}; avg = 0; dense = false; }
};

} // namespace liszt
