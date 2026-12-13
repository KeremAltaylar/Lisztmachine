#pragma once
#include <algorithm>
#include <array>

namespace liszt {

// Follow (Kerem, 2026-12-13: "if I don't play there is only one pad in the song, when I play these start to build up").
// His kick (input 1) and the drum pad (input 2) are counted bar by bar; at each bar line this gives the level the next
// bar plays at, 0 (the pad alone) to 5 (the whole band). The palette says which tracks open at which level
// (Engine: "live <track> <level>"). Nothing here moves the clock: every change lands on a bar line.
//
// Conditioned like any measured control (rulebook A-14): the hits are averaged over two bars (smoothing), the dense
// switch has two thresholds (hysteresis), and one silent bar is not him stopping (debounce): the level holds through
// it, then falls a layer a bar, and after four silent bars it is the pad alone.
struct Follow
{
    // average kicks a bar (over two bars) at which the ceiling reaches levels 2, 3, 4 and 5; any playing reaches 1
    std::array<float, 4> up { 1.5f, 3, 4.5f, 6 };
    float denseOn = 7, denseOff = 5; // his drums lead: the machine's own percussion steps back
    int rise = 2;                    // bars of playing per level climbed (the build)
    int silentToZero = 4;            // silent bars to the pad alone

    int level = 0, quiet = 0, playing = 0, prev = 0;
    float avg = 0;
    bool dense = false;

    // one bar's hits in; the level of the bar that starts now out
    int bar(int hits)
    {
        avg = 0.5f * float(hits + prev);
        prev = hits;
        if (hits == 0)
        {
            playing = 0;
            ++quiet;
            if (quiet >= silentToZero) level = 0;
            else if (quiet >= 2) level = std::max(0, level - 1);
            dense = false;
            return level;
        }
        quiet = 0;
        ++playing;
        int ceiling = 1;
        for (float u : up) ceiling += avg >= u;
        if (level < ceiling) { if (level == 0 || playing % std::max(1, rise) == 0) ++level; } // the first hit opens one at once
        else if (level > ceiling) --level;
        dense = dense ? avg > denseOff : avg >= denseOn;
        return level;
    }
    void reset() { level = quiet = playing = prev = 0; avg = 0; dense = false; }
};

} // namespace liszt
