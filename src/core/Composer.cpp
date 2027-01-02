#include "Composer.h"
#include "Genres.h"
#include "Improv.h"
#include <algorithm>
#include <array>
#include <bitset>
#include <tuple>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace liszt {

namespace {

constexpr uint8_t bit(int t) { return uint8_t(1u << t); }
constexpr uint8_t kAll = 0x7F;

// Chord-root transitions in the minor modes, rows/cols = i ii III iv v VI VII.
// ii is never a target; its row only exists so every row is a distribution.
constexpr std::array<std::array<double, 7>, 7> kNext = { {
    { 0, 0, .10, .25, .10, .30, .25 },
    { .5, 0, 0, 0, .5, 0, 0 },
    { 0, 0, 0, .30, 0, .40, .30 },
    { .40, 0, 0, 0, .15, .15, .30 },
    { .60, 0, 0, 0, 0, .40, 0 },
    { .30, 0, .10, .25, 0, 0, .35 },
    { .55, 0, .20, 0, 0, .25, 0 },
} };

// The chord-tone ladder the upper sequence walks on, in degrees above the chord root.
constexpr std::array<int, 7> kLadder = { 0, 2, 4, 7, 9, 11, 14 };

template <class T>
void rankByPriority(std::vector<Step>& p, Rng& rng, T priority)
{
    std::vector<std::pair<double, int>> order;
    for (int i = 0; i < int(p.size()); ++i)
        order.push_back({ priority(i) + rng.uniform(), i });
    std::sort(order.begin(), order.end());
    for (int r = 0; r < int(order.size()); ++r)
        p[size_t(order[size_t(r)].second)].rank = r;
}

} // namespace

BerlinComposer::BerlinComposer(uint64_t seed) : Composer(seed)
{
    static constexpr int tonics[] = { 4, 9, 2, 7, 0, 5 }; // E A D G C F
    leadRng_ = Rng(seed * 0x9E3779B97F4A7C15ull + 7);
    booms_ = Sentence(seed);
    tonicPc_ = tonics[rng_.range(0, 5)];
    // a minor home, melancholic; the shift is the one lighter moment (aeolian to dorian, phrygian to aeolian)
    homeMode_ = rng_.chance(.6) ? &kAeolian : &kPhrygian;
    shiftMode_ = homeMode_ == &kAeolian ? &kDorian : &kAeolian;
    bpm_ = 2.0 * rng_.range(51, 56); // 102..112: slower, so the sequences breathe

    planForm();
    std::vector<bool> stops(sections_.size(), false); // a loud part into a big one
    for (size_t si = 1; si < sections_.size(); ++si) stops[si] = sections_[si - 1].energy >= .45f && sections_[si].energy >= .6f;
    turns_ = planTurns(stops, false);
    planHarmony();
    makeBassPattern();
    makeSeqPattern();
    makeMotif();
    bassHome_ = bass_;
    seqHome_ = seq_;
}

void BerlinComposer::planForm()
{
    struct T { const char* name; int bars; float energy; uint16_t layers; bool theme; };
    static const T plan[] = {
        // 2026-11-02 (Kerem: "shorten Berlin"): 288 bars to 176, about six and a half minutes; the Return
        // is gone and the quiet parts are half as long. The soloist answers the lead and has the Shift to itself.
        // 2026-11-04 (Kerem: "shorten the songs"): 176 to 144: the Song, the Theme and the Summit 24 bars, the Shift 8.
        { "Drift",      8, .15f, uint8_t(bit(Pad) | bit(Solo)), false },
        { "Pulse",      8, .30f, uint8_t(bit(Pad) | bit(Bass) | bit(Solo)), false },
        { "Motion",    16, .50f, uint8_t(bit(Pad) | bit(Bass) | bit(Seq) | bit(Solo)), false },
        { "Song",      24, .62f, kAll, false },
        { "Haze",       8, .35f, uint8_t(bit(Pad) | bit(Seq) | bit(Solo)), false },
        { "Theme",     24, .82f, kAll, true },
        { "Shift",      8, .70f, uint8_t(kAll & ~bit(Lead)), false },
        { "Summit",    24, 1.0f, kAll, true },
        { "Dissolve",  16, .30f, uint8_t(bit(Pad) | bit(Seq) | bit(Solo)), false },
        { "Afterglow",  8, .05f, uint8_t(bit(Pad) | bit(Solo)), false },
    };

    int bar = 0;
    float prevEnergy = 0;
    for (auto& t : plan)
    {
        sections_.push_back({ t.name, bar, t.bars, t.energy, t.layers, t.theme });
        const Mode* mode = std::string(t.name) == "Shift" ? shiftMode_ : homeMode_;
        for (int i = 0; i < t.bars; ++i)
        {
            sectionOfBar_.push_back(int(sections_.size()) - 1);
            modeOfBar_.push_back(mode);
            float k = std::min(1.0f, float(i + 1) / (t.bars * 0.5f));
            energyOfBar_.push_back(prevEnergy + (t.energy - prevEnergy) * k);
        }
        bar += t.bars;
        prevEnergy = t.energy;
    }
}

void BerlinComposer::planHarmony()
{
    chordOfBar_.assign(sectionOfBar_.size(), 0);
    for (size_t s = 0; s < sections_.size(); ++s)
    {
        auto& sec = sections_[s];
        if (s + 1 == sections_.size()) continue; // the ending holds the tonic

        // Harmonic rhythm follows energy: eight bars per chord when calm, two at the peak.
        int region = std::min(sec.bars, sec.energy < .4f ? 8 : sec.energy < .75f ? 4 : 2);
        int count = sec.bars / region;
        int prev = 0;
        for (int r = 0; r < count; ++r)
        {
            int c = r == 0 ? 0
                  : r == count - 1 ? (rng_.chance(.65) ? 6 : 4) // cadence into the next section's i
                  : rng_.weighted(kNext[size_t(prev)]);
            // A diminished triad has no place in this music: dorian's vi° becomes IV,
            // phrygian's v° becomes VII.
            const Mode& m = *modeOfBar_[size_t(sec.startBar)];
            if (degreeSemis(m, c + 4) - degreeSemis(m, c) != 7)
                c = c == 4 ? 6 : 3;
            for (int b = 0; b < region; ++b)
                chordOfBar_[size_t(sec.startBar + r * region + b)] = c;
            prev = c;
        }
    }
}

void BerlinComposer::makeBassPattern()
{
    static constexpr std::array<int, 3> beatDegs = { 0, 4, 7 };
    static constexpr std::array<double, 3> beatW = { .55, .25, .20 };
    static constexpr std::array<int, 5> offDegs = { 0, 7, 4, 2, -1 };
    static constexpr std::array<double, 5> offW = { .35, .30, .15, .10, .10 };

    bass_.assign(16, {});
    for (int i = 0; i < 16; ++i)
    {
        auto& s = bass_[size_t(i)];
        // 2026-12-07 (Kerem: the bass's "di di dit da di dit dat" out, change what it plays): no sixteenths,
        // beats and a few off-beat eighths, each note held to the next (emitSequence), a slow legato line
        bool beat = i % 4 == 0, eighth = i % 2 == 0;
        s.on = i == 0 || (eighth && rng_.chance(beat ? .8 : .25));
        s.deg = i == 0 ? 0 : beat ? beatDegs[size_t(rng_.weighted(beatW))] : offDegs[size_t(rng_.weighted(offW))];
        s.accent = i == 0 || (beat && rng_.chance(.3));
        s.gate = float(.45 + .35 * rng_.uniform());
    }
    rankByPriority(bass_, rng_, [](int i) { return i == 0 ? -10.0 : i % 4 == 0 ? -2.0 : i % 2 == 0 ? -1.0 : 0.0; });
}

void BerlinComposer::makeSeqPattern()
{
    static constexpr std::array<int, 4> lengths = { 12, 10, 14, 16 };
    int len = lengths[size_t(rng_.weighted(std::array<double, 4> { .35, .2, .2, .25 }))];
    seq_.assign(size_t(len), {});
    int rung = rng_.range(0, 2);
    for (int i = 0; i < len; ++i)
    {
        auto& s = seq_[size_t(i)];
        if (i > 0)
        {
            int step = rng_.chance(.15) ? 2 : 1;
            rung += rng_.chance(.5) ? step : -step;
            if (rung < 0) rung = -rung;
            if (rung > 6) rung = 12 - rung;
        }
        s.deg = kLadder[size_t(rung)];
        if (i % 2 == 1 && rng_.chance(.2)) s.deg += rng_.chance(.5) ? 1 : -1; // passing tone, weak step only
        s.on = i == 0 || rng_.chance(.9);
        s.accent = i == 0 || rng_.chance(.2);
        s.gate = float(.35 + .35 * rng_.uniform());
    }
    rankByPriority(seq_, rng_, [](int i) { return i == 0 ? -10.0 : i % 2 == 0 ? -1.0 : 0.0; });
}

void BerlinComposer::makeMotif()
{
    // Rhythms in sixteenths, each filling two bars: long notes, the occasional pickup.
    static const std::vector<std::vector<int>> rhythms = {
        { 12, 4, 8, 8 }, { 8, 4, 4, 16 }, { 6, 2, 8, 16 }, { 16, 8, 8 }, { 8, 8, 4, 4, 8 }, { 4, 4, 8, 16 },
    };
    static constexpr std::array<int, 5> steps = { -2, -1, 1, 2, 3 };
    static constexpr std::array<double, 5> stepW = { .15, .30, .30, .15, .10 };

    auto& r = rhythms[size_t(rng_.range(0, int(rhythms.size()) - 1))];
    int at = 0;
    int deg = std::array<int, 3> { 0, 2, 4 }[size_t(rng_.range(0, 2))];
    for (size_t k = 0; k < r.size(); ++k)
    {
        if (k > 0)
        {
            int s = steps[size_t(rng_.weighted(stepW))];
            bool rising = k < r.size() / 2; // an arch: up, then home
            if ((rising && s < 0) || (!rising && s > 0))
                if (rng_.chance(.5)) s = -s;
            deg += s;
        }
        motif_.push_back({ at * kSixteenth, r[k] * kSixteenth, deg });
        at += r[k];
    }
}

void BerlinComposer::mutate(std::vector<Step>& p, double chance, bool isBass)
{
    if (!rng_.chance(chance)) return;
    int i = rng_.range(1, int(p.size()) - 1); // step 0 is the spine and never moves
    if (isBass) i = rng_.range(1, int(p.size()) / 2 - 1) * 2; // the bass stays on eighths
    auto& s = p[size_t(i)];
    if (rng_.chance(.4))
        s.on = !s.on;
    else if (isBass)
        s.deg = std::array<int, 4> { 0, 7, 4, 2 }[size_t(rng_.range(0, 3))];
    else
        s.deg = kLadder[size_t(rng_.range(0, 6))];
}

std::vector<Turn> Composer::planTurns(const std::vector<bool>& stopInto, bool pedal) const
{
    std::vector<Turn> t(sections_.size(), Turn::None);
    int hole = -1;
    float most = 0;
    for (size_t si = 1; si < sections_.size(); ++si)
    {
        const float d = sections_[si].energy - sections_[si - 1].energy; // a fifth of the range either way is level
        t[si] = stopInto[si] ? Turn::Stop : d > .21f ? Turn::Pickup : d < -.21f ? Turn::Echo : pedal ? Turn::Pedal : Turn::Thin;
        if (t[si] == Turn::Pickup && d > most) most = d, hole = int(si);
    }
    if (hole > 0) t[size_t(hole)] = Turn::Hole;
    return t;
}

bool BerlinComposer::active(int track, int bar) const
{
    return bar >= 0 && bar < totalBars() && (sectionAt(bar).layers & bit(track));
}

float BerlinComposer::levelAt(int track, int bar) const
{
    if (track == Boom) return 1; // its hits follow the parts themselves
    if (!active(track, bar)) return 0;
    auto& sec = sectionAt(bar);
    if (sec.energy >= .6f) return 1; // a big part starts on its whole sound and ends on the stop
    int in = bar - sec.startBar, left = sec.startBar + sec.bars - bar;
    float fadeIn = active(track, sec.startBar - 1) ? 1.0f : std::min(1.0f, (in + 1) / 4.0f);
    float fadeOut = active(track, sec.startBar + sec.bars) ? 1.0f : std::min(1.0f, (left - 1) / 4.0f);
    return std::min(fadeIn, fadeOut);
}

int BerlinComposer::chordRootPitch(int track, int bar) const
{
    int semis = degreeSemis(modeAt(bar), chordAt(bar));
    if (track == Bass) { int p = 36 + tonicPc_ + semis; return p > 45 ? p - 12 : p; }
    int p = 60 + tonicPc_ + semis;
    return p > 67 ? p - 12 : p;
}

int BerlinComposer::stepPitch(int track, int bar, int deg) const
{
    auto& m = modeAt(bar);
    int c = chordAt(bar);
    int p = chordRootPitch(track, bar) + degreeSemis(m, c + deg) - degreeSemis(m, c);
    return foldInto(p, kRange[track][0], kRange[track][1]);
}

void BerlinComposer::emitAutomation(int bar, std::vector<Event>& out)
{
    const int64_t t0 = int64_t(bar) * kBarTicks;
    for (int tr = 0; tr < kNumTracks; ++tr)
        // a part entering a big part is at full level by its downbeat (the level glides over a bar)
        out.push_back({ t0, Event::Level, uint8_t(tr), 0, bigStart(bar + 1) && active(tr, bar + 1) ? 1.0f : levelAt(tr, bar) });

    // Slow filter sweeps, each a whole number of bars long (16 or 32), riding on energy.
    struct Sweep { int track; double periodBars, amp, phase; };
    static constexpr Sweep sweeps[] = { { Pad, 32, .20, 1.3 }, { Bass, 32, .15, 0 }, { Seq, 16, .35, 0 } };
    const float e0 = energyAt(bar), e1 = bar + 1 < totalBars() ? energyAt(bar + 1) : e0;
    for (auto& s : sweeps)
        for (int beat = 0; beat < 4; ++beat)
        {
            double e = e0 + (e1 - e0) * beat / 4.0;
            double pos = (bar * 4 + beat) / (s.periodBars * 4);
            double v = (e - .5) * 1.1 + s.amp * std::sin(6.283185307179586 * pos + s.phase);
            out.push_back({ t0 + beat * kPPQ, Event::Filter, uint8_t(s.track), 0, float(std::clamp(v, -1.0, 1.0)) });
        }
}

void BerlinComposer::emitPad(int bar, std::vector<Event>& out)
{
    const int64_t t = int64_t(bar) * kBarTicks;
    auto release = [&](int64_t at) {
        for (size_t v = 0; v < 4; ++v) if (!padGone_[v]) out.push_back({ at, Event::NoteOff, Pad, uint8_t(padVoices_[v]), 0 });
        padChord_ = -1;
        padGone_ = {};
    };

    if (!active(Pad, bar)) { if (padChord_ >= 0) release(t); return; }
    const bool loud = bigStart(bar) || stopBar(bar);
    if (loud && padChord_ >= 0) release(t); // struck again, all of it

    const int c = chordAt(bar);
    if (c != padChord_)
    {
        auto& m = modeAt(bar);
        const bool wasSounding = padChord_ >= 0;
        if (!wasSounding) padVoices_ = { 55, 59, 62, 67 };

        // Voice-lead: each voice takes the nearest pitch of its new chord tone; common tones hold.
        const std::array<int, 4> degs = { c, c + 2, c + 4, energyAt(bar) > .5f ? c + 6 : c + 7 };
        std::array<int, 4> next {};
        std::array<int, 4> old = padVoices_;
        std::sort(old.begin(), old.end());
        for (size_t v = 0; v < 4; ++v)
        {
            int pc = (tonicPc_ + degreeSemis(m, degs[v])) % 12;
            int best = -1;
            for (int p = kRange[Pad][0]; p <= kRange[Pad][1]; ++p)
                if (p % 12 == pc && std::find(next.begin(), next.begin() + long(v), p) == next.begin() + long(v)
                    && (best < 0 || std::abs(p - old[v]) < std::abs(best - old[v])))
                    best = p;
            next[v] = best;
        }

        const float vel = loud ? .9f : .45f + .2f * energyAt(bar);
        for (size_t v = 0; v < 4; ++v)
            if (wasSounding && !padGone_[v] && std::find(next.begin(), next.end(), padVoices_[v]) == next.end())
                out.push_back({ t, Event::NoteOff, Pad, uint8_t(padVoices_[v]), 0 });
        padGone_ = {};
        for (int p : next)
            if (!wasSounding || std::find(padVoices_.begin(), padVoices_.end(), p) == padVoices_.end())
                out.push_back({ t, Event::NoteOn, Pad, uint8_t(p), vel });
        padVoices_ = next;
        padChord_ = c;
        padStruck_ = bar;
    }
    else if (bar - padStruck_ >= 4)
    {
        // The sampled horns and tuba fade out within 14 s: a chord held longer is struck again every
        // four bars, or a long chord in the calm parts went silent (20 s of nothing in the Pulse).
        const float vel = .45f + .2f * energyAt(bar);
        for (int p : padVoices_) out.push_back({ t, Event::NoteOff, Pad, uint8_t(p), 0 });
        for (int p : padVoices_) out.push_back({ t, Event::NoteOn, Pad, uint8_t(p), vel });
        padStruck_ = bar;
    }

    if (stopBar(bar)) release(t + kHit - 20);
    else if (bar == totalBars() - 1) release(t + kBarTicks);
    else if (turnAt(bar) == Turn::Echo && chordAt(bar + 1) != c)
    {   // the pivot: through the silence only the notes the next chord shares ring on (if it shares any)
        auto& nm = modeAt(bar + 1);
        const int nc = chordAt(bar + 1);
        auto shared = [&](int p) { for (int d : { 0, 2, 4, 6 }) if ((tonicPc_ + degreeSemis(nm, nc + d)) % 12 == p % 12) return true; return false; };
        if (std::any_of(padVoices_.begin(), padVoices_.end(), shared))
            for (size_t v = 0; v < 4; ++v)
                if (!shared(padVoices_[v])) { out.push_back({ t + 12 * kSixteenth, Event::NoteOff, Pad, uint8_t(padVoices_[v]), 0 }); padGone_[v] = true; }
    }
}

void BerlinComposer::emitSequence(int track, int bar, std::vector<Event>& out)
{
    const auto& pat = track == Bass ? bass_ : seq_;
    const float e = energyAt(bar);
    const int len = int(pat.size());
    const int limit = std::max(1, int(std::lround((track == Bass ? .5 + .5 * e : .45 + .55 * e) * len)));
    const bool summit = std::strcmp(sectionAt(bar).name, "Summit") == 0;
    const char* fig = endFigure(bar);
    if (turnAt(bar) == Turn::Thin) // thinning into the next part: the upper sequence gone, the bass one long root
    {
        if (track == Bass)
        {
            const int p = stepPitch(Bass, bar, 0);
            out.push_back({ int64_t(bar) * kBarTicks, Event::NoteOn, Bass, uint8_t(p), .7f });
            out.push_back({ int64_t(bar + 1) * kBarTicks - 20, Event::NoteOff, Bass, uint8_t(p), 0 });
        }
        return;
    }
    if (fig && track == Bass)
    {
        const int p = stepPitch(Bass, bar, 0);
        for (int i = 0; i < 16; ++i)
        {
            if (fig[i] == '.') continue;
            int next = i + 1;
            while (next < 16 && fig[next] == '.') ++next;
            const int64_t t = int64_t(bar) * kBarTicks + i * kSixteenth;
            out.push_back({ t, Event::NoteOn, Bass, uint8_t(p), fig[i] == 'X' ? .95f : .8f });
            out.push_back({ t + std::min(next - i, 3) * kSixteenth - 20, Event::NoteOff, Bass, uint8_t(p), 0 });
        }
        return;
    }
    if (track == Seq && stopBar(bar))
    {
        const int64_t t = int64_t(bar) * kBarTicks;
        const int p = stepPitch(Seq, bar, 0);
        out.push_back({ t, Event::NoteOn, Seq, uint8_t(p), .95f });
        out.push_back({ t + kHit - 20, Event::NoteOff, Seq, uint8_t(p), 0 });
        return;
    }
    const int stop = turnAt(bar) == Turn::Hole ? 0 : fig ? 4 : 16; // the upper sequence stops after the figure's first beat

    for (int i = 0; i < stop; ++i)
    {
        // The upper sequence runs in its own length (10, 12, 14) against the 16-step bar.
        const auto& s = pat[size_t(track == Bass ? i : (bar * 16 + i) % len)];
        const bool downbeat = i == 0 && track == Seq && bigStart(bar); // a big part's first downbeat always sounds
        if (!downbeat && (!s.on || s.rank >= limit)) continue;
        const int64_t t = int64_t(bar) * kBarTicks + i * kSixteenth;
        int64_t off = t + int64_t((downbeat && !s.on ? .9f : s.gate) * kSixteenth);
        if (track == Bass) // legato: held to the next note that sounds, or the bar's end
        {
            int n = i + 1;
            while (n < stop && (!pat[size_t(n)].on || pat[size_t(n)].rank >= limit)) ++n;
            off = int64_t(bar) * kBarTicks + n * kSixteenth - 20;
        }
        float vel = std::clamp(float(.5 + .35 * e + (s.accent ? .15 : 0) + .06 * (rng_.uniform() - .5) + (i == 0 && bigStart(bar) ? .35 : 0)), .05f, 1.0f);
        int p = stepPitch(track, bar, s.deg);
        out.push_back({ t, Event::NoteOn, uint8_t(track), uint8_t(p), vel });
        out.push_back({ off, Event::NoteOff, uint8_t(track), uint8_t(p), 0 });
        if (summit && s.accent && track == Seq)
        {
            int p2 = stepPitch(track, bar, s.deg + 7);
            if (p2 != p)
            {
                out.push_back({ t, Event::NoteOn, uint8_t(track), uint8_t(p2), vel * .8f });
                out.push_back({ off, Event::NoteOff, uint8_t(track), uint8_t(p2), 0 });
            }
        }
    }
}

void BerlinComposer::emitLeadPhrase(int bar, std::vector<Event>& out)
{
    auto& sec = sectionAt(bar);
    if (soloFloor(bar)) return; // the soloist's turn

    const bool summit = std::strcmp(sec.name, "Summit") == 0;
    for (int half = 0; half < 2; ++half)
    {
        const int b0 = bar + 2 * half;
        const bool invert = half == 1 && rng_.chance(.3);
        const int tweak = rng_.chance(.25) ? rng_.range(1, int(motif_.size()) - 1) : -1;
        for (size_t k = 0; k < motif_.size(); ++k)
        {
            auto n = motif_[k];
            const int nb = b0 + n.start / kBarTicks;
            const int c = chordAt(nb);
            int rel = invert ? motif_[0].deg - (n.deg - motif_[0].deg) : n.deg;
            if (int(k) == tweak) rel += rng_.chance(.5) ? 1 : -1;
            int deg = c + rel;

            // Strong beats (1 and 3) land on chord tones; the answer cadences on the root.
            const bool last = half == 1 && k + 1 == motif_.size();
            if (last || n.start % (2 * kPPQ) == 0)
            {
                int best = deg, bestDist = 99;
                for (int d = deg - 3; d <= deg + 3; ++d)
                {
                    int r = ((d - c) % 7 + 7) % 7;
                    if ((last ? r == 0 : (r == 0 || r == 2 || r == 4)) && std::abs(d - deg) < bestDist)
                        best = d, bestDist = std::abs(d - deg);
                }
                deg = best;
            }

            int p = 60 + tonicPc_ + degreeSemis(modeAt(nb), deg) + (summit ? 12 : 0);
            p = foldInto(p, kRange[Lead][0], kRange[Lead][1]);
            const int64_t t = int64_t(b0) * kBarTicks + n.start;
            const float vel = std::clamp(.55f + .3f * energyAt(nb) + (k == 0 ? .08f : 0.0f), 0.0f, 1.0f);
            int64_t off = t + int64_t(n.dur * 0.92);
            if (!clip(t, off)) continue;
            out.push_back({ t, Event::NoteOn, Lead, uint8_t(p), vel });
            out.push_back({ off, Event::NoteOff, Lead, uint8_t(p), 0 });
        }
    }
}

void BerlinComposer::generateBar(int bar, std::vector<Event>& out)
{
    if (bar < 0 || bar >= totalBars()) return;
    auto& sec = sectionAt(bar);
    if (bar == sec.startBar && sec.restoreTheme)
    {
        bass_ = bassHome_;
        seq_ = seqHome_;
    }
    else
    {
        mutate(bass_, .06, true);
        mutate(seq_, .12 * (.5 + energyAt(bar)), false);
    }

    emitAutomation(bar, out);
    emitPad(bar, out);
    if (active(Bass, bar)) emitSequence(Bass, bar, out);
    if (active(Seq, bar)) emitSequence(Seq, bar, out);
    if (active(Lead, bar) && (bar - sec.startBar) % 4 == 0) emitLeadPhrase(bar, out);
    emitSolo(bar, out);
    emitBoom(bar, out);
    emitGuitar(bar, out);
    emitSub(bar, out);
    const int64_t t0 = int64_t(bar) * kBarTicks;
    if (turnAt(bar) == Turn::Hole) emitHint(bar, out);
    if (turnAt(bar) == Turn::Echo) // the beat before the silence goes into the echoes
        for (int tr : { Seq, Lead, Guitar, Solo }) out.push_back({ t0 + 8 * kSixteenth, Event::Throw, uint8_t(tr), 0, 1.0f });
    if (const int64_t s = silenceFrom(bar); s >= 0)
    {
        // a stop is silent, all of it; the other changes keep a part sounding (Kerem, 2026-11-06: "one
        // component can remain"), and the falls and the hole let the tails ring
        const uint8_t tails = turnAt(bar) == Turn::Hole ? 2 | 4 : turnAt(bar) == Turn::Echo ? 2 : 0; // the hole: what holds on, softly
        bool any = false;
        for (int tr = 0; tr < kNumTracks; ++tr)
            if (keeps(bar, tr)) { out.push_back({ s, Event::Hush, uint8_t(tr), uint8_t(1 | tails), 0 }); any = true; }
        if (!any) out.push_back({ s, Event::Hush, 0, tails, 0 });
        out.push_back({ t0 + kBarTicks, Event::Hush, 0, 0, 1 });
    }
}

const char* BerlinComposer::endFigure(int bar) const
{
    // The last bar of every part but the final one: what the bass and the guitar play together. All start
    // on the downbeat (the bass keeps its spine), all on the chord they are in, straight (no threes).
    switch (turnAt(bar))
    {
        case Turn::Stop: return "X...............";
        case Turn::Pickup: return "X.......x.x.....";
        case Turn::Echo: return sectionOfBar_[size_t(bar)] % 2 ? "X...x.x.X......." : "X.x.X...X......."; // the last into the echoes
        case Turn::Hole: return "................";
        default: return nullptr;
    }
}

void BerlinComposer::emitGuitar(int bar, std::vector<Event>& out)
{
    // Power chords on the chord's root (the mode's own fifth over it), let ring: one every other bar
    // while the music is calm, on one and three as it drives, and at the summit a muted pair leading
    // into each bar. A part's last bar plays its figure. Under .5 the engine's guitar mutes the string.
    if (!active(Guitar, bar) || turnAt(bar) == Turn::Thin) return;
    const int64_t t0 = int64_t(bar) * kBarTicks, six = kSixteenth;
    auto& m = modeAt(bar);
    const int c = chordAt(bar);
    const int root = foldInto(24 + tonicPc_ + degreeSemis(m, c), 33, 44), fifth = degreeSemis(m, c + 4) - degreeSemis(m, c);
    auto chord = [&](int64_t t, int64_t len, float vel) {
        for (int iv : { 0, fifth, 12 })
        {
            if (vel < .5f && iv == 12) continue;
            out.push_back({ t, Event::NoteOn, Guitar, uint8_t(root + iv), vel });
            out.push_back({ t + len, Event::NoteOff, Guitar, uint8_t(root + iv), 0 });
        }
    };
    if (const char* fig = endFigure(bar))
    {
        for (int i = 0; i < 16; ++i)
        {
            if (fig[i] == '.') continue;
            int next = i + 1;
            while (next < 16 && fig[next] == '.') ++next;
            chord(t0 + i * six, std::min(next - i, 3) * six - 20, fig[i] == 'X' ? .95f : .8f);
        }
        return;
    }
    if (bigStart(bar)) { chord(t0, kBarTicks - 20, .95f); return; }
    const float e = energyAt(bar);
    const bool summit = std::strcmp(sectionAt(bar).name, "Summit") == 0;
    const int in = bar - sectionAt(bar).startBar;
    if (e < .7f) { if (in % 2 == 0 || (bar > 0 && chordAt(bar - 1) != c)) chord(t0, kBarTicks - 20, .55f + .3f * e); }
    else
    {
        chord(t0, 2 * kPPQ - 20, .9f);
        chord(t0 + 2 * kPPQ, (summit ? 6 : 8) * six - 20, .8f);
        if (summit) { chord(t0 + 14 * six, six - 20, .38f); chord(t0 + 15 * six, six - 20, .42f); }
    }
}

bool BerlinComposer::stopBar(int bar) const
{
    // Kerem, 2026-11-02: "attacks that establish silence at the end of the parts which are just big, and
    // those main parts start on a big sound": one attack of the whole band on the downbeat of the last bar,
    // then nothing until the next part's downbeat; since 2026-11-07 only a loud part going into a big one.
    return turnAt(bar) == Turn::Stop;
}

Turn BerlinComposer::turnAt(int bar) const
{
    if (bar < 0 || bar + 1 >= totalBars() || sectionOfBar_[size_t(bar + 1)] == sectionOfBar_[size_t(bar)]) return Turn::None;
    return turns_[size_t(sectionOfBar_[size_t(bar + 1)])];
}

bool BerlinComposer::keeps(int bar, int track) const
{
    // through a part change's silence the pad holds on, and in the hole the lead hints at the theme; a fall
    // leaves only the echoes (Kerem, 2026-11-07: the held pad blurred the start of the quiet part); the
    // soloist walks through a rise into the next part (2026-11-09)
    const Turn t = turnAt(bar);
    return (track == Pad && (t == Turn::Pickup || t == Turn::Hole)) || (track == Lead && t == Turn::Hole)
        || (track == Solo && t == Turn::Pickup);
}

bool BerlinComposer::bigStart(int bar) const
{
    if (bar < 0 || bar >= totalBars()) return false;
    auto& sec = sectionAt(bar);
    return bar == sec.startBar && sec.energy >= .6f;
}

int64_t BerlinComposer::silenceFrom(int bar) const
{
    // after the stop's hit; the last beat of a rise or a fall; the whole bar of the hole
    const int64_t t0 = int64_t(bar) * kBarTicks;
    switch (turnAt(bar))
    {
        case Turn::Stop: return t0 + kHit;
        case Turn::Pickup: case Turn::Echo: return t0 + 12 * kSixteenth;
        case Turn::Hole: return t0;
        default: return -1;
    }
}

bool BerlinComposer::clip(int64_t on, int64_t& off) const
{
    // A note that would begin in a silence is dropped; one ringing into it ends where the silence begins.
    const int b = int(on / kBarTicks);
    if (const int64_t s = silenceFrom(b); s >= 0 && on >= s) return false;
    for (int x = b; x <= int(off / kBarTicks) && x < totalBars(); ++x)
        if (const int64_t s = silenceFrom(x); s >= 0) off = std::min(off, s - 20);
    return off > on;
}

void BerlinComposer::emitHint(int bar, std::vector<Event>& out)
{
    // the hole before the theme comes back: its first notes (as many as the bar holds, three at most), the
    // lead alone over the pad while Kerem fills; on the beats chord tones, as the lead plays them
    const int64_t t0 = int64_t(bar) * kBarTicks;
    const int c = chordAt(bar);
    for (size_t k = 0; k < motif_.size() && k < 3 && motif_[k].start < kBarTicks; ++k)
    {
        int deg = c + motif_[k].deg;
        if (motif_[k].start % (2 * kPPQ) == 0)
        {
            int best = deg, bestDist = 99;
            for (int d = deg - 3; d <= deg + 3; ++d)
                if (const int r = ((d - c) % 7 + 7) % 7; (r == 0 || r == 2 || r == 4) && std::abs(d - deg) < bestDist) best = d, bestDist = std::abs(d - deg);
            deg = best;
        }
        const int p = foldInto(60 + tonicPc_ + degreeSemis(modeAt(bar), deg), kRange[Lead][0], kRange[Lead][1]);
        const int64_t t = t0 + motif_[k].start;
        out.push_back({ t, Event::NoteOn, Lead, uint8_t(p), k == 0 ? .6f : .52f });
        out.push_back({ std::min<int64_t>(t + int64_t(motif_[k].dur * 0.92), t0 + kBarTicks - 20), Event::NoteOff, Lead, uint8_t(p), 0 });
    }
}

void BerlinComposer::emitSub(int bar, std::vector<Event>& out)
{
    // The sub (Kerem, 2026-11-02: "sub bass root notes on the long parts, good fat sub bass"): through the
    // big parts the chord's root, an octave under the bass (E1 to E2), held from one chord change to the
    // next, struck where a part begins and cut with the band at the stop.
    const int64_t t = int64_t(bar) * kBarTicks;
    auto release = [&](int64_t at) { if (subNote_ >= 0) out.push_back({ at, Event::NoteOff, Sub, uint8_t(subNote_), 0 }); subNote_ = -1; };
    // after a fall the quiet part lands on one sub note, its root struck on the downbeat and held the bar
    // (Kerem, 2026-11-07: the start of the part after the echoes was not sharp enough)
    const bool land = turnAt(bar - 1) == Turn::Echo;
    if (!active(Sub, bar) && !land) { release(t); return; }
    const int p = foldInto(24 + tonicPc_ + degreeSemis(modeAt(bar), chordAt(bar)), kRange[Sub][0], kRange[Sub][1]);
    const bool begin = bar == sectionAt(bar).startBar;
    if (p != subNote_ || begin || land)
    {
        release(t);
        out.push_back({ t, Event::NoteOn, Sub, uint8_t(p), begin ? 1.0f : .85f });
        subNote_ = p;
    }
    if (stopBar(bar)) release(t + kHit - 20);
    else if (bar == totalBars() - 1 || !active(Sub, bar)) release(t + kBarTicks);
}

bool BerlinComposer::soloFloor(int bar) const
{
    // Where the lead plays too, they take turns by four-bar phrase: the soloist answers every third
    // phrase, every other one at the summit. Without the lead the floor is the soloist's.
    if (!active(Solo, bar)) return false;
    if (!active(Lead, bar)) return true;
    auto& sec = sectionAt(bar);
    const int phrase = (bar - sec.startBar) / 4;
    return std::strcmp(sec.name, "Summit") == 0 ? phrase % 2 == 1 : phrase % 3 == 2;
}

void BerlinComposer::emitBoom(int bar, std::vector<Event>& out)
{
    // the low hits from the Motion on (the quiet ends of the song are without them), none in a silence
    auto& sec = sectionAt(bar);
    if (sec.energy < .3f || bar < 4) return;
    const int64_t t0 = int64_t(bar) * kBarTicks, quiet = silenceFrom(bar);
    auto& m = modeAt(bar);
    const bool last = bar + 1 == sec.startBar + sec.bars && bar + 1 < totalBars(); // a part's last bar closes the sentence: its pickup leads in
    for (auto& h : booms_.bar(last ? 7 : bar - sec.startBar, energyAt(bar)))
    {
        if (quiet >= 0 && t0 + h.at >= quiet - 20) continue;
        const int p = foldInto(24 + tonicPc_ + degreeSemis(m, chordAt(bar) + (h.fifth ? 4 : 0)), kRange[Boom][0], kRange[Boom][1]);
        out.push_back({ t0 + h.at, Event::NoteOn, Boom, uint8_t(p), h.vel });
        out.push_back({ t0 + h.at + kPPQ / 4, Event::NoteOff, Boom, uint8_t(p), 0 });
    }
}

void BerlinComposer::emitSolo(int bar, std::vector<Event>& out)
{
    // The soloist (Kerem, 2026-11-02: "add a lead soloist"; 2026-11-09: continuous, connecting the parts):
    // the Soloist's line through every part from the fourth bar, in long notes under the lead's motif
    // phrases and on its own where the motif rests (the Shift, the Dissolve, the quiet parts).
    if (bar < 4) return;
    auto& sec = sectionAt(bar);
    auto& m = modeAt(bar);
    auto tones = [&](int b) {
        const int c = chordAt(b);
        std::vector<int> ct;
        for (int d : { 0, 2, 4 }) ct.push_back((tonicPc_ + degreeSemis(modeAt(b), c + d)) % 12);
        return ct;
    };
    const int64_t t0 = int64_t(bar) * kBarTicks;
    solo_.play({ t0, energyAt(bar), sectionOfBar_[size_t(bar)], bar - sec.startBar, sec.bars, std::strcmp(sec.name, "Summit") == 0, false,
                 active(Lead, bar) && !soloFloor(bar), bar + 1 == totalBars(), tones(bar), tones(std::min(bar + 1, totalBars() - 1)),
                 [&](int p) { return inMode(m, tonicPc_, p); }, turnAt(bar) == Turn::Pickup ? -1 : silenceFrom(bar) },
               leadRng_, out);
}

std::string BerlinComposer::describe() const
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    double secs = totalBars() * 4 * 60.0 / bpm_;
    char buf[160];
    std::snprintf(buf, sizeof buf, "%s %s (shift: %s) · %.0f bpm · %d bars · %d:%02d", names[tonicPc_],
                  homeMode_->name, shiftMode_->name, bpm_, totalBars(), int(secs) / 60, int(secs) % 60);
    return buf;
}

Sentence::Sentence(uint64_t seed)
{
    Rng rng(seed * 0xD1B54A32D192ED03ull + 11);
    const int64_t e8 = kPPQ / 2;                                    // an eighth
    static const int offs[] = { 3, 5, 6, 10, 11, 12, 14 };          // where the motif answers its downbeat, in eighths over two bars
    std::vector<int> motif = { 0 };
    for (int n = rng.range(1, 2); int(motif.size()) <= n;)
        if (const int o = offs[rng.range(0, 6)]; std::find(motif.begin(), motif.end(), o) == motif.end()) motif.push_back(o);
    std::sort(motif.begin(), motif.end());
    auto put = [&](int pair, int at, float vel, bool fifth) { bars_[size_t(pair * 2 + at / 8)].push_back({ (at % 8) * e8, vel, fifth }); };
    for (int pair = 0; pair < 3; ++pair)
    {
        auto m = motif;
        if (pair == 1) m.back() = m.back() + (m.back() < 15 && rng.chance(.5) ? 1 : -1);                  // the motif, a note moved
        if (pair == 2) for (int o = rng.range(4, 7); ; o = (o + 3) % 16) if (std::find(m.begin(), m.end(), o) == m.end()) { m.push_back(o); break; } // grown
        for (size_t k = 0; k < m.size(); ++k) put(pair, m[k], k == 0 ? (pair == 0 ? 1.0f : .85f) : .62f, pair == 2 && k + 1 == m.size());
    }
    put(3, 0, .9f, false);                                           // the close: one hit, then the pickup into the next
    put(3, 12, .6f, true);
    put(3, 14, .75f, false);
    for (auto& b : bars_)
    {   // sorted, and one hit to a place (the moved note may land on another)
        std::sort(b.begin(), b.end(), [](auto& x, auto& y) { return x.at < y.at || (x.at == y.at && x.vel > y.vel); });
        b.erase(std::unique(b.begin(), b.end(), [](auto& x, auto& y) { return x.at == y.at; }), b.end());
    }
}

std::vector<Sentence::Hit> Sentence::bar(int in, float energy) const
{
    const int k = in % 8;
    std::vector<Hit> hits;
    for (auto& h : bars_[size_t(k)])
    {
        const bool head = h.at == 0 && k % 2 == 0, pickup = k == 7 && h.at > 0;
        if (energy < .35f && !head && !pickup) continue;              // the calm: the pairs' downbeats and the pickup
        if (energy < .6f && k >= 4 && k < 6 && !head) continue;       // the grown pair only where the music moves
        hits.push_back({ h.at, h.vel * (.55f + .45f * energy), h.fifth });
    }
    return hits;
}

void Soloist::play(const Bar& b, Rng& rng, std::vector<Event>& out)
{
    const int64_t q = kPPQ;
    const float e = b.energy;
    const bool lyric = sing_ || b.theme;
    if (b.part != part_)
    {   // a new part: a rhythm and a register of its own
        part_ = b.part;
        centre_ = lo_ + int(float(hi_ - lo_) * (b.summit ? .75f : b.away ? .25f : .3f + .4f * e));
        cell_.clear();
        if (lyric)
        {
            static const int64_t kLong[][3] = { { 0, -1, -1 }, { 0, 2 * kPPQ, -1 }, { 0, 3 * kPPQ, -1 }, { 0, 2 * kPPQ, 3 * kPPQ }, { 0, 3 * kPPQ / 2, 3 * kPPQ } };
            for (int64_t x : kLong[e < .35f ? rng.range(0, 2) : e < .7f ? rng.range(1, 3) : rng.range(2, 4)]) if (x >= 0) cell_.push_back(x);
        }
        else
        {   // a quarter, eighth or sixteenth grid, some of its steps, always the downbeat
            const int grid = e < .35f ? 4 : e < .7f ? 8 : 16, n = e < .35f ? rng.range(2, 3) : e < .7f ? rng.range(4, 6) : rng.range(8, 11);
            std::vector<int> steps;
            for (int i = 1; i < grid; ++i) steps.push_back(i);
            for (int i = int(steps.size()) - 1; i > 0; --i) std::swap(steps[size_t(i)], steps[size_t(rng.range(0, i))]);
            cell_.push_back(0);
            for (int i = 0; i < n - 1; ++i) cell_.push_back(steps[size_t(i)] * (kBarTicks / grid));
            std::sort(cell_.begin(), cell_.end());
        }
    }

    if (b.stopAt >= 0 && b.stopAt - b.t0 < kPPQ) { left_ = 0; return; } // the whole bar is a silence
    // this bar's rhythm: the part's, now and then a note left out
    std::vector<int64_t> on = cell_;
    if (on.size() > 2 && rng.chance(.25)) on.erase(on.begin() + rng.range(1, int(on.size()) - 1));
    const bool walk = b.in + 1 == b.bars && !b.final && b.stopAt < 0;
    const bool start = left_ == 0;
    if (start) left_ = rng.range(2, lyric ? 3 : 4);
    const bool breath = --left_ == 0 && !walk && !b.final;
    int64_t end = kBarTicks;
    if (b.stopAt >= 0)
    {   // up to the silence as the part plays it, the last note held into it
        end = b.stopAt - b.t0;
        std::erase_if(on, [&](int64_t t) { return t > 0 && t > end - kPPQ / 2; });
        left_ = 0;
    }
    else if (b.final) on = { 0 };
    else if (breath) { std::erase_if(on, [&](int64_t t) { return t > 0 && t >= 3 * q; }); end = 3 * q; }
    else if (walk)
    {   // through the change: the first half as the part plays it, then a run into the next part's chord
        std::erase_if(on, [&](int64_t t) { return t >= 3 * q; });
        const int64_t d = lyric ? q : e < .7f ? q / 2 : q / 4;
        for (int64_t t = 3 * q; t < kBarTicks; t += d) on.push_back(t);
    }

    auto has = [](const std::vector<int>& ct, int p) { return std::find(ct.begin(), ct.end(), (p % 12 + 12) % 12) != ct.end(); };
    auto toCT = [&](const std::vector<int>& ct, int p, int d) {
        for (int k = 0; k < 7; ++k) { if (has(ct, p + d * k)) return p + d * k; if (has(ct, p - d * k)) return p - d * k; }
        return p;
    };
    auto step = [&](int p, int d) { int x = p + d; for (int k = 0; k < 12 && !b.inMode(x); ++k) x += d; return x; };
    auto fold = [&](int p) { while (p > hi_) p -= 12; while (p < lo_) p += 12; return p; };

    int p = pitch_ < 0 ? toCT(b.chord, centre_, 1) : pitch_;
    // the run's goal: a chord tone of what comes next, on the side of the line's centre; the run steps up (or down) to it
    const int goal = walk ? fold(toCT(b.next, p + (p < centre_ ? 2 : -2), p < centre_ ? 1 : -1)) : -1;
    const int runs = walk ? int(std::count_if(on.begin(), on.end(), [&](int64_t t) { return t >= 3 * q; })) : 0;
    int run = 0;
    for (size_t i = 0; i < on.size(); ++i)
    {
        const int64_t t = on[i];
        const bool beat = t % (lyric ? 2 * q : q) == 0;
        if (walk && t >= 3 * q)
        {
            const int s = goal >= p ? 1 : -1;
            p = goal;
            for (int k = runs - run++; k > 0; --k) p = step(p, -s);
        }
        else if (i == 0 && (start || b.in == 0)) p = toCT(b.chord, p, dir_);       // a phrase, and a part, begin on a chord tone
        else
        {
            if (p > centre_ + 6 || p > hi_ - 3) dir_ = -1;
            else if (p < centre_ - 6 || p < lo_ + 3) dir_ = 1;
            else if (rng.chance(.15)) dir_ = -dir_;
            if (rng.chance(lyric ? .15 : .1)) { p = toCT(b.chord, p + dir_ * rng.range(4, 7), dir_); dir_ = -dir_; } // a leap, then back
            else { const int n = step(p, dir_); p = beat ? toCT(b.chord, n, dir_) : n; }
        }
        p = fold(p);
        const int64_t next = i + 1 < on.size() ? on[i + 1] : end;
        int64_t len = next - t - 20;
        if (!lyric && e > .5f && !beat && i + 1 < on.size() && rng.chance(.2)) len = std::min<int64_t>(len, q / 3);
        const float vel = std::clamp(.5f + .35f * e + (beat ? .06f : 0.0f) + (b.summit ? .05f : 0.0f) + float(rng.uniform() * .06 - .03), .2f, 1.0f);
        out.push_back({ b.t0 + t, Event::NoteOn, uint8_t(track_), uint8_t(p), vel });
        out.push_back({ b.t0 + t + std::max<int64_t>(30, len), Event::NoteOff, uint8_t(track_), uint8_t(p), 0 });
    }
    pitch_ = p;
}

const SceneInfo& sceneInfo(const std::string& scene)
{
    static const SceneInfo berlin {
        "berlin", 8, { "pad", "bass", "seq", "lead", "guitar", "solo", "sub", "boom" }, { 0, 1, 2, 3, 1, 3, 1, 1 },
        { { .15f, .35f }, { .05f, .15f }, { .35f, .25f }, { .30f, .35f }, { .05f, .15f }, { .30f, .40f }, { 0, .03f }, { 0, .12f } }, { -1, -1, -1, -1, -1, -1, -1, -1 }, {}, false,
    };
    if (int k; improvScene(scene, k)) return *genreSceneInfo(GenreComposer::all()[0]->scene); // the genre tracks
    if (auto* g = genreSceneInfo(scene)) return *g;
    return berlin;
}

namespace {
// A song after bars of silence at its own tempo, a part called Solo (the concert's opening: the drums alone, the
// visuals already the song's). The song itself is composed exactly as without it.
class AfterSilence : public Composer
{
public:
    AfterSilence(std::unique_ptr<Composer> song, double seconds) : Composer(0), song_(std::move(song))
    {
        bpm_ = song_->bpm();
        n_ = std::max(1, int(std::lround(seconds * bpm_ / 240.0)));
        sections_.push_back({ "Solo", 0, n_, 0.0f, 0u, false });
        for (auto sec : song_->sections()) { sec.startBar += n_; sections_.push_back(sec); }
        sectionOfBar_.assign(size_t(n_), 0);
        energyOfBar_.assign(size_t(n_), 0.0f);
        for (int b = 0; b < song_->totalBars(); ++b)
        {
            sectionOfBar_.push_back(1 + int(&song_->sectionAt(b) - song_->sections().data()));
            energyOfBar_.push_back(song_->energyAt(b));
        }
    }
    void generateBar(int bar, std::vector<Event>& out) override
    {
        if (bar < n_) return;
        const size_t from = out.size();
        song_->generateBar(bar - n_, out);
        for (size_t k = from; k < out.size(); ++k) out[k].tick += int64_t(n_) * kBarTicks;
    }
    std::string describe() const override { return song_->describe() + " · after " + std::to_string(n_) + " bars of solo"; }

private:
    std::unique_ptr<Composer> song_;
    int n_ = 1;
};
// The concert's way from one song into the next (Kerem, 2026-11-25: "the metronome changes while the other song
// continues ... when the metronome becomes the new one then the next song starts, but some of the elements may enter
// before the song starts"; and Berlin into Working Class Curse: "a slight silence and then starts with the click"):
// bars with no beat before the song, at its tempo. The song before has played to its end and rings out here while the
// click glides from its tempo into this one (the old engine's glideClick), landing a bar before the song: one bar of
// the new click alone, steady, then the song. What enters early is held, nothing on a beat: the pad on the song's first
// chord from the first bar, at once (no dip after the old song's end), growing to halfway; the drone, root and fifth,
// from halfway. At the song's first bar each hands over: to the song's own part if the song plays that track there,
// else it fades out over that bar. The song itself is composed exactly as without the bridge.
class Bridge : public Composer
{
public:
    Bridge(std::unique_ptr<GenreComposer> song, double seconds) : Composer(0), song_(std::move(song))
    {
        bpm_ = song_->bpm();
        n_ = std::max(2, 2 * int(std::ceil(seconds * bpm_ / 480.0)));
        sections_.push_back({ "Bridge", 0, n_, 0.0f, 0u, false, true });
        for (auto sec : song_->sections()) { sec.startBar += n_; sections_.push_back(sec); }
        sectionOfBar_.assign(size_t(n_), 0);
        energyOfBar_.assign(size_t(n_), 0.0f);
        for (int b = 0; b < song_->totalBars(); ++b)
        {
            sectionOfBar_.push_back(1 + int(&song_->sectionAt(b) - song_->sections().data()));
            energyOfBar_.push_back(song_->energyAt(b));
        }
        const auto& m = song_->modeAt(0);
        const int root = song_->rootAt(0), r = foldInto(song_->tonicAt(0) + degreeSemis(m, root), 48, 59);
        voices_[0] = { GenreComposer::Pad, 0, { r, r + degreeSemis(m, root + 2) - degreeSemis(m, root), r + degreeSemis(m, root + 4) - degreeSemis(m, root) } };
        const int d = foldInto(r, 40, 51);
        voices_[1] = { GenreComposer::Drone, n_ / 2, { d, d + 7, -1 } };
    }
    void generateBar(int bar, std::vector<Event>& out) override
    {
        const int64_t t0 = int64_t(bar) * kBarTicks;
        if (bar < n_)
        {
            for (auto& v : voices_)
            {
                if (bar < v.from) continue;
                if (bar == v.from)
                    for (int p : v.pitches) if (p >= 0) out.push_back({ t0, Event::NoteOn, uint8_t(v.track), uint8_t(p), .6f });
                for (int beat = 0; beat < 4; ++beat) // up from .7 to 1 over the first half of its time here (at .45-.8 the
                {                                    // bridge into Ecstatic fell to -37 dB)
                    const double u = ((bar - v.from) * 4 + beat) / std::max(1.0, (n_ - v.from) * 2.0);
                    out.push_back({ t0 + beat * kPPQ, Event::Level, uint8_t(v.track), 0, float(.7 + .3 * std::min(1.0, u)) });
                }
            }
            return;
        }
        const size_t from = out.size();
        song_->generateBar(bar - n_, out);
        for (size_t k = from; k < out.size(); ++k) out[k].tick += int64_t(n_) * kBarTicks;
        if (bar != n_) return;
        for (auto& v : voices_) // the hand-over, over the song's first bar
        {
            float to = 0;
            for (size_t k = from; k < out.size(); ++k)
                if (out[k].type == Event::Level && out[k].track == v.track && out[k].tick == t0) { to = out[k].value; out[k].value = 1.0f; }
            const bool plays = song_->active(v.track, 0);
            for (int p : v.pitches) if (p >= 0) out.push_back({ plays ? t0 : t0 + kBarTicks, Event::NoteOff, uint8_t(v.track), uint8_t(p), 0 });
            for (int beat = 1; beat < 4; ++beat)
                out.push_back({ t0 + beat * kPPQ, Event::Level, uint8_t(v.track), 0, float(1.0 + (to - 1.0) * beat / 3.0) });
        }
    }
    std::string describe() const override { return song_->describe() + " · after a bridge of " + std::to_string(n_) + " bars"; }

private:
    struct Voice { int track, from; std::array<int, 3> pitches; };
    std::unique_ptr<GenreComposer> song_;
    int n_ = 2;
    std::array<Voice, 2> voices_ {};
};
// Low Hertz (Kerem, 2026-11-25: "instead of Halftime a drone, but establishing low hertz pulses, in harmony, 3-4 voices
// all playing low notes, like ti ti ti ti but in different speeds, like 20 hertz, 10 hertz, and pad drones on top of it,
// an ambient sound-artish song"). Exactly 60 bpm, so a voice's pulses a beat are its rate in hertz and every rate meets
// the others again on each beat. Four low voices of one chord, root, fifth, third and ninth, each struck again and
// again at its own rate (4-20 Hz), each swelling and fading on its own slow period so the four drift in and out of
// phase; the rates rise through the piece and fall back. The chord moves once every four bars (16 s): i, VI, iv, VII.
// Over them the pad holds the chord, the choir an open fifth high up, and the drone the tonic underneath. No stops, no
// fills, no soloist: the parts flow into each other, each voice fading in over two bars and out over one.
class PulseComposer : public Composer
{
public:
    PulseComposer(uint64_t seed, double bridgeSeconds) : Composer(seed)
    {
        bpm_ = 60;
        tonic_ = std::array<int, 4> { 2, 1, 4, 11 }[size_t(rng_.range(0, 3))];
        if (bridgeSeconds > 0) // the concert's bridge (Bridge): the pad alone, the drone from halfway, no pulse
            add({ "Bridge", std::max(2, 2 * int(std::ceil(bridgeSeconds * bpm_ / 480.0))), 0.0f, { 0, 0, 0, 0, 0 }, false, true }, true);
        add({ "Hum", 8, .15f, { 4, 0, 0, 0, 2 }, false, false });
        add({ "Lattice", 8, .35f, { 6, 8, 0, 0, 3 }, true, false });   // 2026-11-26 (Kerem): a minute shorter
        add({ "Interference", 12, .60f, { 10, 12, 15, 0, 4 }, true, true });
        add({ "Standing Wave", 12, .90f, { 10, 12, 15, 20, 5 }, true, true });
        add({ "Afterimage", 8, .30f, { 0, 0, 5, 6, 2 }, true, true });
        add({ "Residue", 6, .10f, { 0, 0, 0, 0, 1 }, false, true });
    }
    void generateBar(int bar, std::vector<Event>& out) override
    {
        const int si = sectionOfBar_[size_t(bar)];
        const auto& p = parts_[size_t(si)];
        const auto& sec = sections_[size_t(si)];
        const int64_t t0 = int64_t(bar) * kBarTicks;
        const int in = bar - sec.startBar, left = sec.startBar + sec.bars - bar;
        const bool first = bar == 0, last = bar + 1 == totalBars();
        const int chordIdx = bar / 4, rootDeg = std::array<int, 4> { 0, 5, 3, 6 }[size_t(chordIdx % 4)];
        const bool newChord = bar % 4 == 0 || first;
        auto pc = [&](int deg) { return tonic_ + degreeSemis(kAeolian, rootDeg + deg); };
        auto note = [&](int track, int pitch, int64_t at, int64_t len, float vel) {
            out.push_back({ at, Event::NoteOn, uint8_t(track), uint8_t(pitch), std::clamp(vel, .05f, 1.0f) });
            out.push_back({ at + len, Event::NoteOff, uint8_t(track), uint8_t(pitch), 0 });
        };
        // the four pulsing voices: track, register, chord degree, its swell's period in seconds
        // and a fifth (Kerem, 2026-11-25: "lower sub hertz ti ti ti as well"): the root in the sub, 33-62 Hz, slower (1-5 a
        // second) so each low hit stays apart
        static constexpr int kTrack[5] = { GenreComposer::Ground, GenreComposer::Perc, GenreComposer::Body, GenreComposer::Metal, GenreComposer::Sub };
        static constexpr int kLo[5] = { 28, 35, 40, 48, 24 }, kHi[5] = { 40, 47, 55, 62, 35 }, kDeg[5] = { 0, 4, 2, 8, 0 };
        static constexpr double kSwell[5] = { 13, 17, 23, 29, 11 };
        for (int v = 0; v < 5; ++v)
        {
            out.push_back({ t0, Event::Level, uint8_t(kTrack[v]), 0, 1.0f });
            const int rate = p.rate[size_t(v)];
            if (rate <= 0) continue;
            // in over two bars where the part before did not have it, out over the last bar where the next will not
            const bool before = si > 0 && parts_[size_t(si - 1)].rate[size_t(v)] > 0;
            const bool after = si + 1 < int(parts_.size()) && parts_[size_t(si + 1)].rate[size_t(v)] > 0;
            const int pitch = foldInto(kLo[v] + ((pc(kDeg[v]) - kLo[v]) % 12 + 12) % 12, kLo[v], kHi[v]);
            const int64_t step = kPPQ / rate;
            const int n = 4 * rate;
            for (int k = 0; k < n; ++k)
            {
                const int64_t at = t0 + k * step;
                const double u = double(k) / n, sec = (bar + u) * 4.0;
                float g = 1;
                if (!before && in < 2) g *= float((in + u) / 2.0);
                if (!after && left == 1) g *= float(1.0 - u);
                const double swell = 0.55 + 0.45 * std::pow(std::sin(6.283185307179586 * sec / kSwell[v] + v * 1.3), 2.0);
                const float accent = k % rate == 0 ? 1.15f : 1.0f; // the beat, where every rate meets
                note(kTrack[v], pitch, at, step / 2, float((0.35 + 0.45 * p.energy) * swell) * accent * g);
            }
        }
        // the pad: the chord held, re-voiced at each change (root, fifth, ninth, the third above)
        const float fadeIn = std::min(1.0f, float(bar + 1) / 3.0f), fadeOut = std::min(1.0f, float(totalBars() - bar) / 3.0f);
        out.push_back({ t0, Event::Level, uint8_t(GenreComposer::Pad), 0, std::min(fadeIn, fadeOut) * (.75f + .25f * p.energy) });
        if (newChord)
        {
            const int r = foldInto(48 + ((pc(0) - 48) % 12 + 12) % 12, 48, 59);
            for (int d : { 0, 4, 8, 9 }) note(GenreComposer::Pad, r + degreeSemis(kAeolian, rootDeg + d) - degreeSemis(kAeolian, rootDeg),
                                            t0, std::min<int64_t>(4, totalBars() - bar) * kBarTicks - 20, .6f);
        }
        // the choir: an open fifth high up, from the parts that have it, swelling in
        out.push_back({ t0, Event::Level, uint8_t(GenreComposer::Harm), 0, p.harm ? std::min(1.0f, float(in + 1) / 4.0f) * fadeOut : 0.0f });
        if (p.harm && (newChord || in == 0))
        {
            const int len = std::min({ 4 - bar % 4, sec.startBar + sec.bars - bar });
            const int h = foldInto(67 + ((pc(0) - 67) % 12 + 12) % 12, 67, 78);
            note(GenreComposer::Harm, h, t0, len * kBarTicks - 20, .5f);
            note(GenreComposer::Harm, h + 7, t0, len * kBarTicks - 20, .4f);
        }
        // the drone: the tonic underneath, held through each part that has it
        out.push_back({ t0, Event::Level, uint8_t(GenreComposer::Drone), 0, p.drone ? std::min(1.0f, float(in + 1) / 2.0f) * fadeOut : 0.0f });
        if (p.drone && in == 0)
            note(GenreComposer::Drone, foldInto(36 + ((tonic_ - 36) % 12 + 12) % 12, 36, 47), t0, sec.bars * kBarTicks - 20, .6f);
        if (last) for (int t = 0; t < kGenreTracksN; ++t) out.push_back({ t0 + kBarTicks, Event::Level, uint8_t(t), 0, 0.0f });
    }
    std::string describe() const override
    {
        static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const int s = int(std::lround(totalBars() * 240.0 / bpm_));
        char b[96];
        std::snprintf(b, sizeof b, "Low Hertz · %s aeolian · 60 bpm · %d bars · %d:%02d", names[tonic_], totalBars(), s / 60, s % 60);
        return b;
    }

private:
    static constexpr int kGenreTracksN = GenreComposer::kGenreTracks;
    struct Part { const char* name; int bars; float energy; std::array<int, 5> rate; bool harm, drone; };
    void add(const Part& p, bool aside = false)
    {
        const int start = totalBars();
        sections_.push_back({ p.name, start, p.bars, p.energy, 0u, false, aside });
        parts_.push_back(p);
        for (int b = 0; b < p.bars; ++b) { sectionOfBar_.push_back(int(sections_.size()) - 1); energyOfBar_.push_back(p.energy); }
    }
    int tonic_ = 2;
    std::vector<Part> parts_;
};
// Glitch (working title; 2026-12-01, Kerem: "barcode, Qebrus or Ryoji style rhythms and grooves, complex, good timbre and
// variety"; then "increase the palette of sounds"): Ryoji Ikeda's grid (pure sines, noise, digital errors, machine-straight,
// a few materials transformed) under Qebrus's hands (bass strikes that swing, the sound itself cut, gated, repeated,
// reversed, stopped). Not in the concert. Ten percussion voices (no kick, snare or hi-hat), each on a cycle of its own length
// (Euclidean, rotated) that starts again with every four-bar sentence, so the click stays clear; a sentence is A A' A B: the
// cycle, the cycle with a hit moved, the cycle, the cycle with a fill of ratchets in its last beat. Each part writes its
// sentences anew, and they change a little every second phrase. Over it the sustained bed (pad, drone, choir) and the
// instruments the cut turns into percussion: the cello gated in sixteenths, Growlybass struck and cut, the piano stuttered,
// the guitar crushed. Edits (repeat, reverse, a hole, a crush) land on the percussion more often as the energy rises; the
// changes land by silence (a tape stop into the Data Block, a beat of nothing into Fracture).
class GlitchComposer : public Composer
{
    using G = GenreComposer;
    static constexpr int kSteps = 32;                      // a bar of 32nds
    static constexpr int64_t kStep = kBarTicks / kSteps;
    struct Voice { int track, lo, hi; };
    // tick (high sines), body (mid sines), ground (sub sines), sub (folded strikes), texture (noise), fx (zips), impact
    // (digital errors), metal (chain), mallet (glass), perc (clicks)
    static constexpr int kVoices = 10;
    static constexpr Voice kV[kVoices] = { { G::Tick, 108, 124 }, { G::Body, 64, 88 }, { G::Ground, 28, 40 }, { G::Sub, 28, 43 },
                                           { G::Texture, 72, 112 }, { G::Fx, 70, 96 }, { G::Impact, 60, 110 }, { G::Metal, 60, 84 },
                                           { G::Mallet, 72, 96 }, { G::Perc, 60, 99 } };
    struct Part { const char* name; int bars; float energy; uint16_t voices; bool cello, bass, piano, guitar, choir, drone; int spine; }; // spine: 0 none, 1 its accents, 2 whole, 3 a denser riff
    // a voice's groove: two bars of sixteenths, each a velocity (0: a rest) and how many even strokes it holds (2: 32nds,
    // 3: 32nd triplets, 4: 64ths); its sound fixed for the part, so the groove reads as one voice
    struct Groove { std::array<float, 32> vel {}; std::array<uint8_t, 32> rat {}; int pitch = 60; };
    enum class Cut : uint8_t { Open, Mute, Repeat, Reverse, Stop, Crush }; // the engine's Cutter::Mode

public:
    // noir (2026-12-01, Kerem: "make a song with this, but no emotional or melancholic melodies, dark, sexy and intriguing"):
    // the same grooves and spine; slower (86-94), phrygian, the harmony low and still (i and bII, minor ninths and a major
    // seventh), no choir theme and no cello: a saxophone's short motif instead, starting late off the beat, creeping down
    // by half steps and left hanging on the b2, the b5 or the root; space after it; in Fracture it is answered, the
    // answer hanging on the fifth; and organ stabs in the gaps
    explicit GlitchComposer(uint64_t seed, bool noir = false) : Composer(seed), noir_(noir)
    {
        bpm_ = noir ? 86 + rng_.range(0, 8) : 88 + rng_.range(0, 16);
        tonic_ = rng_.range(0, 11);
        mode_ = rng_.chance(.5) ? &kAeolian : &kPhrygian;
        if (noir) mode_ = &kPhrygian;
        add({ "Signal",     8, .15f, 0b0000000011, false, false, false, false, false, false, 0 });
        add({ "Carrier",   16, .40f, 0b1001010111, true,  false, false, false, false, true, 1 });
        add({ "Fault",     20, .65f, 0b1011011101, true,  true,  true,  false, true,  true, 2 });
        add({ "Data Block", 8, .50f, 0b0000000111, false, false, false, false, false, true, 0 });
        add({ "Fracture",  24, 1.0f, 0b1111111111, true,  true,  true,  true,  true,  true, 3 });
        add({ "Residue",    8, .20f, 0b0100000011, false, false, false, false, false, true, 1 });
        // the theme's contour: eight bars, a slow rise to its fifth bar and a fall home, in small steps
        int at = 69 + rng_.range(0, 4);
        for (int b = 0; b < 8; ++b) { themeShape_[size_t(b)] = at; at += (b < 4 ? 1 : -1) * rng_.range(1, 4) + rng_.range(-1, 1); }
        if (noir)
        {
            int when = rng_.range(2, 3), pitch = std::array<int, 3> { 3, 7, 10 }[size_t(rng_.range(0, 2))];
            const int n = rng_.range(3, 4);
            for (int k = 0; k < n; ++k)
            {
                const bool end = k == n - 1;
                const int len = end ? rng_.range(6, 10) : rng_.range(1, 2);
                motif_.push_back({ when, pitch, len });
                when += len + rng_.range(0, 2);
                if (!end) pitch = k == n - 2 ? std::array<int, 3> { 1, 6, 0 }[size_t(rng_.range(0, 2))] : pitch - (rng_.chance(.6) ? 1 : 2);
            }
        }
    }

    void generateBar(int bar, std::vector<Event>& out) override
    {
        const int si = sectionOfBar_[size_t(bar)];
        const auto& p = parts_[size_t(si)];
        const auto& sec = sections_[size_t(si)];
        const int64_t t0 = int64_t(bar) * kBarTicks;
        const int in = bar - sec.startBar, inPhrase = in % 4, left = sec.startBar + sec.bars - bar;
        const bool last = bar + 1 == totalBars(), data = std::string(p.name) == "Data Block";
        const float e = p.energy;
        // 2026-12-01 (Kerem: "more aesthetical and sublime"): the harmony moves with the form: four bars a chord in the calm
        // (i, bVI, i, bVII), two in Fault (i, iv, bVI, bVII) and in Fracture the lift (bVI, bIII, bVII, i)
        const std::string nm = p.name;
        const bool fracture = nm == "Fracture", fault = nm == "Fault";
        const int chordLen = fault || fracture ? 2 : 4;
        const int rootDeg = data ? 0
                          : noir_ ? (fracture ? std::array<int, 4> { 0, 1, 0, 5 }[size_t((in / 2) % 4)]
                                     : fault ? std::array<int, 4> { 0, 1, 0, 6 }[size_t((in / 2) % 4)] : std::array<int, 4> { 0, 0, 1, 0 }[size_t((in / 4) % 4)])
                          : fracture ? std::array<int, 4> { 5, 2, 6, 0 }[size_t((in / 2) % 4)]
                          : fault ? std::array<int, 4> { 0, 3, 5, 6 }[size_t((in / 2) % 4)] : std::array<int, 4> { 0, 5, 0, 6 }[size_t((in / 4) % 4)];
        auto pc = [&](int deg) { return tonic_ + degreeSemis(*mode_, rootDeg + deg); };
        auto fold = [&](int pitchClass, int lo, int hi) { return foldInto(lo + ((pitchClass - lo) % 12 + 12) % 12, lo, hi); };
        auto note = [&](int track, int pitch, int64_t at, int64_t len, float vel) {
            out.push_back({ at, Event::NoteOn, uint8_t(track), uint8_t(std::clamp(pitch, 0, 127)), std::clamp(vel, .05f, 1.0f) });
            out.push_back({ at + std::max<int64_t>(len, 1), Event::NoteOff, uint8_t(track), uint8_t(std::clamp(pitch, 0, 127)), 0 });
        };
        auto cut = [&](int track, int64_t at, Cut mode, float amount = 0) { out.push_back({ at, Event::Cut, uint8_t(track), uint8_t(mode), amount }); };
        const int chordTones[4] = { 0, 2, 4, 6 };

        // the levels: what plays in this part (the sustained parts swell in over two bars)
        for (int v = 0; v < kVoices; ++v)
            out.push_back({ t0, Event::Level, uint8_t(kV[v].track), 0, (p.voices >> v) & 1 || (p.spine > 0 && (v == 2 || v == 3 || v == 4 || v == 6 || v == 7)) ? 1.0f : 0.0f });
        out.push_back({ t0, Event::Level, uint8_t(G::Lead), 0, p.spine > 0 ? 1.0f : 0.0f });
        out.push_back({ t0, Event::Level, uint8_t(G::Boom), 0, p.spine > 0 ? 1.0f : 0.0f });
        const float swell = std::min(1.0f, float(in + 1) / 2.0f), fadeOut = std::min(1.0f, float(totalBars() - bar) / 3.0f);
        out.push_back({ t0, Event::Level, uint8_t(G::Pad), 0, (.55f + .45f * e) * std::min(1.0f, float(bar + 1) / 3.0f) * fadeOut });
        out.push_back({ t0, Event::Level, uint8_t(G::Drone), 0, p.drone ? swell * fadeOut : 0.0f });
        const bool theme = !noir_ && ((fault && in >= sec.bars / 2) || fracture || (nm == "Residue" && in < 6));
        const bool sax = noir_ && ((fault && in >= 4) || fracture || (nm == "Residue" && in < 4));
        out.push_back({ t0, Event::Level, uint8_t(G::Harm), 0, theme ? swell : data && !noir_ ? float(in + 1) / float(sec.bars) : 0.0f });
        out.push_back({ t0, Event::Level, uint8_t(G::Arp), 0, (noir_ ? sax : p.cello) ? 1.0f : 0.0f });
        out.push_back({ t0, Event::Level, uint8_t(G::Bass), 0, p.bass || p.spine > 0 ? 1.0f : 0.0f });
        out.push_back({ t0, Event::Level, uint8_t(G::Chord), 0, p.piano ? 1.0f : 0.0f });
        out.push_back({ t0, Event::Level, uint8_t(G::Riff), 0, p.guitar && !noir_ ? 1.0f : 0.0f });

        // the grooves: written as a part begins; every eight bars the clicks' motif turns by an eighth and a burst moves, so
        // it grows without losing itself
        if (in == 0) for (int v = 0; v < kVoices; ++v) groove_[size_t(v)] = (p.voices >> v) & 1 ? groove(v, e) : Groove {};
        else if (in % 8 == 0)
        {
            auto& c = groove_[9];
            std::rotate(c.vel.begin(), c.vel.begin() + 2, c.vel.end());
            std::rotate(c.rat.begin(), c.rat.begin() + 2, c.rat.end());
            auto& b = groove_[1];
            for (int s = 0; s < 32; ++s) if (b.vel[size_t(s)] > 0) { const int to = (s + 3) % 32; std::swap(b.vel[size_t(s)], b.vel[size_t(to)]); std::swap(b.rat[size_t(s)], b.rat[size_t(to)]); break; }
        }

        // a beat of nothing before Fracture; a tape stop over the last two beats before the Data Block and at the end
        const bool nextData = left == 1 && si + 1 < int(parts_.size()) && std::string(parts_[size_t(si + 1)].name) == "Data Block";
        const bool nextFracture = left == 1 && si + 1 < int(parts_.size()) && std::string(parts_[size_t(si + 1)].name) == "Fracture";
        const int quietFrom = nextFracture ? 24 : kSteps; // no hits from here in this bar
        static constexpr int kAll[] = { G::Pad, G::Metal, G::Tick, G::Perc, G::Bass, G::Sub, G::Arp, G::Chord, G::Fx, G::Harm,
                                        G::Ground, G::Body, G::Mallet, G::Texture, G::Impact, G::Riff, G::Drone, G::Lead, G::Boom };
        if (in == 0 && bar > 0) for (int t : kAll) cut(t, t0, Cut::Open);
        if (nextFracture) for (int t : kAll) cut(t, t0 + 3 * kPPQ, Cut::Mute);
        if (nextData || last)
            for (int t : kAll)
                if (!last || (t != G::Pad && t != G::Harm && t != G::Drone)) cut(t, t0 + (last ? 0 : 2 * kPPQ), Cut::Stop, last ? 4.0f : 2.0f);

        // the percussion (Kerem, 2026-12-01: "focus on very good grooves and rhythms"): designed parts that lock with the
        // spine, the timing exact; and the fills by the phrase (2026-10-28: a variation each 4th bar, a fill each 8th, a
        // bigger one each 16th and before a new part):
        //   1  the last beat: the tick stream doubles into 32nds, rising; a click rolls in triplets
        //   2  the last two beats: clicks and noise in sixteenths, rising, 32nds in the last beat; a run of mid sines
        //   3  after the downbeat the stream, the metal and the spine stop; clicks and noise roll faster each beat (16ths,
        //      32nds, 64ths); a zip into the next downbeat
        const bool partEnd = left == 1 && !nextData && !nextFracture && !last;
        const int fill = data || e < .3f ? 0 : (in % 16 == 15 || partEnd) ? 3 : in % 8 == 7 ? 2 : inPhrase == 3 ? 1 : 0;
        for (int v = 0; v < kVoices; ++v)
        {
            if (!((p.voices >> v) & 1) || v == 2 || v == 3 || v == 6 || (data && v <= 1)) continue;
            const auto& gv = groove_[size_t(v)];
            const int half = (bar % 2) * 16;
            for (int s = 0; s < 16; ++s)
            {
                float vel = gv.vel[size_t(half + s)];
                int rat = gv.rat[size_t(half + s)], pitch = gv.pitch;
                const int beat = s / 4;
                if (fill == 3 && beat >= 1)
                {
                    if (v == 0 || v == 1 || v == 7 || v == 8) vel = 0;
                    if (v == 9 || v == 4) { vel = .26f + .14f * float(beat) + .03f * float(s % 4); rat = beat == 1 ? 1 : beat == 2 ? 2 : 4; }
                }
                else if (fill == 2 && beat >= 2)
                {
                    if (v == 9 || v == 4) { vel = std::max(vel, .22f + .06f * float(s - 8)); rat = std::max(rat, beat == 3 ? 2 : 1); }
                    if (v == 1 && beat == 3) { vel = .45f; rat = 2; pitch = gv.pitch + (s % 2 ? 12 : 0) - 2 * (s - 12); }
                }
                else if (fill == 1 && beat == 3)
                {
                    if (v == 0) { vel = std::max(vel, .3f) + .08f * float(s - 12); rat = 2; }
                    if (v == 9 && s == 14) { vel = std::max(vel, .5f); rat = 3; }
                }
                if (fill >= 2 && v == 5 && s == 15) vel = .85f;
                if (vel <= 0 || 2 * s >= quietFrom) continue;
                const int64_t at = t0 + s * kSixteenth;
                for (int k = 0; k < rat; ++k)
                    note(kV[v].track, pitch, at + k * kSixteenth / rat, kSixteenth / rat, rat > 1 ? vel * (.7f + .3f * float(k) / float(rat - 1)) : vel);
            }
        }

        // the Data Block (Ikeda): a stream of mid sines stepping through a series of the chord's tones over three octaves,
        // in 32nds (64ths in each second bar's last beat), high ticks straight in 16ths, the sub sine on every beat
        if (data)
        {
            if (in == 0) { series_.clear(); for (int k = 0; k < 12; ++k) series_.push_back(fold(pc(chordTones[rng_.range(0, 3)]), 64, 88) + 12 * rng_.range(-1, 0)); }
            for (int s = 0; s < kSteps && s < quietFrom; ++s)
            {
                const bool fast = in % 2 == 1 && s >= 24;
                for (int k = 0; k < (fast ? 2 : 1); ++k)
                    note(G::Body, series_[size_t((in * kSteps + s * 2 + k) % 12)], t0 + s * kStep + k * kStep / 2, kStep / 2, .35f + .3f * (s % 8 == 0));
                if (s % 2 == 0) note(G::Tick, fold(pc(s % 8 == 0 ? 0 : 4), 112, 124), t0 + s * kStep, kStep, s % 8 == 0 ? .5f : .25f);
            }
            for (int b = 0; b < 4; ++b) note(G::Ground, fold(pc(0), 28, 40), t0 + b * kPPQ, kPPQ / 2, .85f);
        }

        // the sustained bed: the pad holds each chord (root, fifth, ninth) and over it a fourth that falls to the third
        // halfway through the chord where the mode has a perfect fourth there (else the third throughout)
        if (in % chordLen == 0)
        {
            const int len = std::min({ chordLen, left, totalBars() - bar });
            const int r = fold(pc(0), 48, 59);
            auto deg = [&](int d) { return r + degreeSemis(*mode_, rootDeg + d) - degreeSemis(*mode_, rootDeg); };
            if (noir_) for (int d : { 0, 4, 6, 8 }) note(G::Pad, deg(d), t0, len * kBarTicks - 20, .6f);
            else for (int d : { 0, 4, 8 }) note(G::Pad, deg(d), t0, len * kBarTicks - 20, .6f);
            if (noir_) {}
            else if (len >= 2 && deg(10) - r == 17) { note(G::Pad, deg(10), t0, len / 2 * kBarTicks - 10, .55f); note(G::Pad, deg(9), t0 + len / 2 * kBarTicks, (len - len / 2) * kBarTicks - 20, .55f); }
            else note(G::Pad, deg(9), t0, len * kBarTicks - 20, .55f);
        }
        // the Data Block's choir: an open fifth held through it, swelling (its level) to the beat of silence
        if (data && in == 0 && !noir_) { const int h = fold(pc(0), 60, 71); note(G::Harm, h, t0, sec.bars * kBarTicks - 20, .5f); note(G::Harm, h + 7, t0, sec.bars * kBarTicks - 20, .45f); }
        // the theme, sung: a note a bar, the chord tone nearest the contour, legato; in Fracture the cello sings it too, two
        // octaves down, and the third time it rises an octave
        int themeNote = -1;
        if (theme)
        {
            const int target = themeShape_[size_t(in % 8)] + (fracture && in >= 16 ? 12 : 0);
            int best = 0, bestD = 99;
            for (int d : { 0, 2, 4 })
                for (int o = -1; o <= 1; ++o)
                {
                    const int c = fold(pc(d), target - 6, target + 5) + 12 * o;
                    if (std::abs(c - target) < bestD) { bestD = std::abs(c - target); best = c; }
                }
            themeNote = best;
            const int64_t len = (left == 1 && !last ? (quietFrom < kSteps ? 3 * kPPQ : kBarTicks) : kBarTicks + kSixteenth);
            note(G::Harm, themeNote, t0, len, .55f);
        }
        if (p.drone && in == 0) note(G::Drone, fold(tonic_, 36, 47), t0, sec.bars * kBarTicks - 20, .6f);

        // the cello, gated: held two bars on the chord's third or fifth, opened and shut in sixteenths (a rotated Euclidean
        // gate, fuller with the energy); in a sentence's last beat its last sixteenth repeated in 64ths
        if (sax)
        {
            const int barOf = in % 2, phrase = (in / 2) % 2;
            if (phrase == 0 || fracture)
            {
                const int base = fold(pc(0), 55, 66);
                for (size_t k = 0; k < motif_.size(); ++k)
                {
                    const auto& m = motif_[k];
                    if (m.at / 16 != barOf || 2 * (m.at % 16) >= quietFrom) continue;
                    const bool end = k + 1 == motif_.size();
                    const int off = phrase == 1 && end ? 7 : m.pitch;
                    note(G::Arp, base + off, t0 + (m.at % 16) * kSixteenth, m.len * kSixteenth - kStep, end ? .6f : .72f);
                }
            }
        }
        else if (noir_) {}
        else if (p.cello && fracture && themeNote >= 0)
        {
            note(G::Arp, foldInto(themeNote - 24, 43, 67), t0, quietFrom < kSteps ? 3 * kPPQ : kBarTicks + kSixteenth, .7f);
            cut(G::Arp, t0, Cut::Open);
        }
        else if (p.cello && quietFrom == kSteps)
        {
            if (bar % 2 == 0 || in == 0) note(G::Arp, fold(pc(rng_.chance(.5) ? 2 : 4), 48, 62), t0, std::min(2 - bar % 2, left) * kBarTicks - 20, .7f);
            const int k = 5 + int(e * 6), rot = rng_.range(0, 15);
            for (int s = 0; s < 16; ++s) cut(G::Arp, t0 + s * kSixteenth, ((s + rot) * k) % 16 < k ? Cut::Open : Cut::Mute);
            if (inPhrase == 3) cut(G::Arp, t0 + 3 * kPPQ, Cut::Repeat, .0625f);
        }

        // the spine (Kerem, 2026-12-01: "a body and rhythmic precision with bass hits, other kinds of hits built upon it ...
        // edges with bass and other sounds"): a two-bar riff of bass hits in sixteenths, dead straight, each hit stacked: the
        // folded sub and Growlybass (cut just before the next hit) on every one; the sub sine and, where the energy is up,
        // the frame drum on its accents; the edge on every hit (a digital error, a noise tick on the accents); in a
        // sentence's last beat a hit can double in 32nds. The other hits build on it: in the sixteenth after a hit, if the
        // riff rests there, an answer (low struck metal or the chain) on a chord tone.
        if (in == 0 && p.spine > 0)
        {
            static const char* kRiffs[] = { "X.....x...x.....X..x..x...x.....", "X..x..x...X..x..X..x..x.x.X.....",
                                            "X......xX.....x.X......xX..x..x.", "X..X..X...X.x...X..X..X.....x.x.",
                                            "X.x...x.X...x.x.X.x...x.X..x.x.x" };
            spine_ = kRiffs[p.spine >= 3 ? rng_.range(3, 4) : rng_.range(0, 2)];
            if (p.spine == 1) for (auto& c : spine_) if (c == 'x') c = '.';
            // every hit on the chord's root (Kerem, 2026-12-01: "don't play melody with the bass")
        }
        std::vector<int> spineHits;
        if (p.spine > 0 && !data)
        {
            const int half = (bar % 2) * 16;
            for (int s = 0; s < 16; ++s)
            {
                const char c = spine_[size_t(half + s)];
                if (c == '.' || 2 * s >= quietFrom || (fill == 3 && s > 0)) continue;
                spineHits.push_back(s);
                const bool accent = c == 'X';
                int gap = 1;
                while (gap < 16 && spine_[size_t((half + s + gap) % 32)] == '.') ++gap; // sixteenths to the next hit (a bar at most)
                // the length follows the gap (Kerem: "if the gap between bass hits is long, sustain and release can be longer"):
                // held to a 32nd before the next hit (two beats at most), then each sound's own release
                const int64_t held = std::min<int64_t>(gap * kSixteenth - kStep, 2 * kPPQ);
                const int64_t t = t0 + s * kSixteenth;
                const int pitch = fold(pc(0), 28, 39);
                const int reps = inPhrase == 3 && s >= 12 && p.spine >= 2 && rng_.chance(.5) ? 2 : 1;
                for (int k = 0; k < reps; ++k)
                {
                    const int64_t at = t + k * kStep;
                    note(G::Sub, pitch, at, 2 * kStep, (accent ? 1.0f : .78f) * (k ? .8f : 1.0f));
                    note(G::Impact, rng_.range(100, 112), at, kStep, accent ? .9f : .6f);
                }
                note(G::Bass, pitch, t, held, accent ? .95f : .8f); // the 808: released before the next, so it never slides
                cut(G::Bass, t, Cut::Open);
                note(G::Boom, fold(pc(0), 33, 44), t, kPPQ, accent ? .9f : .6f); // the boom under every hit (Kerem: "enhance the sub boom kind of bass")
                // the sub felt (Kerem, 2026-12-01: "feel the sub more, not with saturation"): the held sine under every hit, an
                // octave down (32-62 Hz) to the next hit; and the silent pulse, so everything above it dips as it lands
                note(G::Ground, fold(pc(0), 24, 35), t, held, accent ? .95f : .55f); // the accents bigger
                note(G::Pulse, 36, t, kStep, accent ? 1.0f : .6f);
                if (accent)
                {
                    note(G::Texture, 104, t, kStep, .35f);
                    if (s > 0) note(G::Texture, 100, t - kStep, kStep, .2f); // the drag
                }
                if (gap > 1 && rng_.chance(.3 + .4 * p.energy))
                {
                    const int a = s + (gap > 2 && rng_.chance(.5) ? 2 : 1);
                    if (2 * a < quietFrom)
                        note(rng_.chance(.5) ? G::Lead : G::Metal, fold(pc(chordTones[rng_.range(0, 3)]), 52, 72), // an octave over the bass's body (2026-12-01)
                              t0 + a * kSixteenth, kSixteenth, .45f + .3f * float(rng_.uniform()));
                }
            }
        }

        // the piano's chopped attacks: the chord on two or three off-beat sixteenths, now and then stuttered in 64ths
        bool edited = false;
        if (p.piano && noir_)
            for (int n = 0, hits = 1 + rng_.chance(e); n < hits; ++n)
            {
                const int s16 = std::array<int, 4> { 3, 6, 10, 14 }[size_t(rng_.range(0, 3))];
                if (s16 * 2 >= quietFrom) continue;
                const int64_t t = t0 + s16 * kSixteenth;
                for (int d : { 0, 2, 4, 6, 8 }) note(G::Chord, fold(pc(d), 53, 74), t, (rng_.chance(.5) ? 1 : 2) * kSixteenth, .6f);
                if (rng_.chance(.25)) { cut(G::Chord, t + kSixteenth / 2, Cut::Repeat, 1.0f / 16); cut(G::Chord, t + 2 * kSixteenth, Cut::Open); edited = true; }
            }
        else if (p.piano)
            for (int n = 0, hits = 2 + rng_.chance(e); n < hits; ++n)
            {
                const int s16 = 1 + 2 * rng_.range(0, 6);
                if (s16 * 2 >= quietFrom) continue;
                const int64_t t = t0 + s16 * kSixteenth;
                for (int d : { 0, 2, 4 }) note(G::Chord, fold(pc(d), 55, 72), t, kSixteenth, .7f);
                if (rng_.chance(.3)) { cut(G::Chord, t + kSixteenth / 2, Cut::Repeat, 1.0f / 16); cut(G::Chord, t + 2 * kSixteenth, Cut::Open); edited = true; }
            }

        // the guitar: muted chugs on the spine's hits, its sound crushed or not from bar to bar
        if (p.guitar && !noir_)
        {
            for (int s : spineHits) note(G::Riff, fold(pc(0), 40, 52), t0 + s * kSixteenth, kSixteenth, .45f); // muted chugs with the spine
            if (rng_.chance(.4)) cut(G::Riff, t0, Cut::Crush, float(rng_.range(4, 16)));
            else cut(G::Riff, t0, Cut::Open);
        }

        // the edits on the percussion (and the piano): the medium fill's last beat repeated in 32nds; the big fill's last eighth
        // reversed; now and then, out of the fills, a half beat crushed or reversed
        if (!data && quietFrom == kSteps && e > .3f)
        {
            static constexpr int kEdit[] = { G::Tick, G::Body, G::Ground, G::Sub, G::Texture, G::Fx, G::Impact, G::Metal, G::Mallet, G::Perc };
            int64_t from = -1, to = 0;
            Cut m = Cut::Open;
            float amount = 0;
            if (fill == 2) { from = t0 + 3 * kPPQ; to = t0 + kBarTicks; m = Cut::Repeat; amount = .125f; }
            else if (fill == 3) { from = t0 + 3 * kPPQ + 2 * kSixteenth; to = t0 + kBarTicks; m = Cut::Reverse; }
            else if (fill == 0 && rng_.chance(.06 + .12 * e))
            {
                from = t0 + rng_.range(2, 5) * 2 * kSixteenth; to = from + 2 * kSixteenth;
                m = rng_.chance(.5) ? Cut::Crush : Cut::Reverse; amount = float(rng_.range(6, 16));
            }
            if (from >= 0)
            {
                for (int t : kEdit) { cut(t, from, m, amount); cut(t, to, Cut::Open); }
                if (p.piano && !edited) { cut(G::Chord, from, m, amount); cut(G::Chord, to, Cut::Open); }
            }
        }

        if (last) for (int t = 0; t < G::kGenreTracks; ++t) out.push_back({ t0 + kBarTicks, Event::Level, uint8_t(t), 0, 0.0f });
    }

    std::string describe() const override
    {
        static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const int s = int(std::lround(totalBars() * 240.0 / bpm_));
        char b[96];
        std::snprintf(b, sizeof b, noir_ ? "Glitch Noir · %s %s · %.0f bpm · %d bars · %d:%02d" : "Glitch · %s %s · %.0f bpm · %d bars · %d:%02d", names[tonic_], mode_->name, bpm_, totalBars(), s / 60, s % 60);
        return b;
    }

private:
    // a voice's groove for a part, from its energy
    Groove groove(int v, float e)
    {
        Groove gr;
        const auto& V = kV[size_t(v)];
        auto tone = [&](int d) { return foldInto(V.lo + ((tonic_ + degreeSemis(*mode_, d) - V.lo) % 12 + 12) % 12, V.lo, V.hi); };
        auto hum = [&](float x) { return x * float(.9 + .2 * rng_.uniform()); }; // the velocities a little alive, the timing exact
        switch (v)
        {
            case 0: // tick: the sixteenth stream, accented as a hand plays it (beat, e, and, a); eighths in the calm; with drive
                    // a 32nd pickup into every second beat
                gr.pitch = tone(0);
                for (int s = 0; s < 32; ++s)
                {
                    if (e < .3f && s % 2) continue;
                    gr.vel[size_t(s)] = hum(std::array<float, 4> { .55f, .16f, .32f, .2f }[size_t(s % 4)]);
                    if (e >= .6f && s % 8 == 7) gr.rat[size_t(s)] = 2;
                }
                break;
            case 1: // body: bursts of mid sines (three or four strokes in a sixteenth), two or three in the two bars
                gr.pitch = tone(rng_.chance(.5) ? 0 : 4);
                for (int n = 0; n < 2 + (e > .6f); ++n)
                {
                    const int s = std::array<int, 8> { 3, 6, 11, 14, 19, 22, 27, 30 }[size_t(rng_.range(0, 7))];
                    gr.vel[size_t(s)] = hum(.5f);
                    gr.rat[size_t(s)] = uint8_t(rng_.range(3, 4));
                }
                break;
            case 4: // texture: a noise burst on the second bar's fourth beat (the off-weight, not a snare) and two ghosts
                gr.pitch = rng_.range(84, 104);
                gr.vel[28] = hum(.75f);
                for (int s : { 7, 23 }) if (rng_.chance(.5 + .4 * e)) gr.vel[size_t(s)] = hum(.25f);
                break;
            case 5: // fx: a zip on the last sixteenth into the downbeat; with drive at the halfway too
                gr.pitch = tone(4);
                gr.vel[31] = .7f;
                if (e > .5f) gr.vel[15] = .5f;
                break;
            case 7: // metal: dotted eighths across the bar, 3+3+2 in its halves (tresillo) or, at the top, 3+3+3+3+4
                gr.pitch = tone(4);
                for (int b = 0; b < 2; ++b)
                    for (int s : e >= .9f ? std::vector<int> { 0, 3, 6, 9, 12 } : std::vector<int> { 0, 3, 6, 8, 11, 14 })
                        gr.vel[size_t(b * 16 + s)] = hum(s == 0 ? .75f : .45f);
                break;
            case 8: // mallet: in fives against the four at the top; elsewhere an answer on the last sixteenth of each third beat
                gr.pitch = tone(2);
                if (e >= .9f) for (int s = 0; s < 32; s += 5) gr.vel[size_t(s)] = hum(s % 10 ? .4f : .6f);
                else for (int s : { 11, 27 }) gr.vel[size_t(s)] = hum(.5f);
                break;
            case 9: // perc: a two-bar motif of clicks off the beat, with ghosts (-)
            {
                static const char* kM[] = { "..x...x...x.x.....x...x..x..x...", "-.x-..x.-.x-..x.-.x-..x.-.x-.x.x",
                                            "...x..x....x.x.....x..x...x.x..x", "-x.-.x.-x.-.x.--x.-.x.-x.-.x.-xx" };
                const char* m = kM[e > .6f ? rng_.range(1, 3) : rng_.range(0, 2)];
                gr.pitch = rng_.range(96, 99); // the noise tick
                for (int s = 0; s < 32; ++s) if (m[s] != '.') gr.vel[size_t(s)] = hum(m[s] == 'x' ? .6f : .22f);
                break;
            }
            default: break; // ground and sub are the spine's, impact its edge
        }
        for (auto& r : gr.rat) if (!r) r = 1;
        return gr;
    }
    void add(const Part& p)
    {
        const int start = totalBars();
        sections_.push_back({ p.name, start, p.bars, p.energy, 0u, false });
        parts_.push_back(p);
        for (int b = 0; b < p.bars; ++b) { sectionOfBar_.push_back(int(sections_.size()) - 1); energyOfBar_.push_back(p.energy); }
    }

    int tonic_ = 0;
    const Mode* mode_ = &kAeolian;
    std::vector<Part> parts_;
    std::array<Groove, kVoices> groove_ {};
    std::vector<int> series_;
    std::array<int, 8> themeShape_ {};
    bool noir_ = false;
    struct MotifNote { int at, pitch, len; }; // sixteenths into its two bars, semitones over the chord's root, sixteenths long
    std::vector<MotifNote> motif_;
    std::string spine_ = std::string(32, '.');
};
// Naga Diablo (Kerem, 2026-12-06: kicks only, "deep mountain suby kick hits", then "a very groovy footstep style",
// "establish African style rhythms", "8ths, sixteenths with lower volumes", "very low volume stick hits and wood hits",
// "some part endings triple-feel low kick attacks"; then "name this Naga Diablo, add it to the app, no changes needed").
// The score of the approved render (footsteps-africa-3.mp3) played on its own samples (tools/instruments/naga: the kick
// tuned to five drums, a whispered shaker, stick and wood; each voice chokes only itself). 12/8 at 100 bpm, the pulses
// long-short-medium; a Kuku section in 4/4 with swung sixteenths; part changes by a unison call, four of them closed
// by three low attacks across the last two beats.
class NagaComposer : public Composer
{
public:
    // Gorgon Diablo (Kerem, 2026-12-06: "a similar song but 1/3 faster, different kick samples, the style the same"):
    // this score at 133 bpm on its own harder kick (tools/instruments/gorgon), its own lead phrases
    // Amplimore (Kerem, 2026-12-29: "take the tones only, the guitar and bass; add the kicks from Naga and Gorgon,
    // synchronised with the guitar and bass; a tribal industrial song, not the same melodies"): this score on Gorgon's kit
    // at 112, and every footstep and dundun strikes the Doom guitar (a power chord) and bass with it, in unison
    NagaComposer(uint64_t seed, bool gorgon, bool amp = false) : Composer(seed + (gorgon ? 7717 : 0) + (amp ? 3301 : 0)), gorgon_(gorgon || amp), amp_(amp)
    {
        bpm_ = amp ? 112 : gorgon ? 133 : 100;
        strikes_.reserve(64); // filled on the audio thread: no growth there
        const int x = amp ? 4 : 0; // Amplimore (2027-01-02, Kerem: "make parts a little bit longer"): four bars more each, Out as it was
        add("Walk in", 12 + x, .25f); add("Kenkeni", 16 + x, .45f); add("Ensemble", 16 + x, .70f); add("Three over four", 12 + x, .75f);
        add("Kuku", 16 + x, .85f); add("Space", 8 + x, .35f); add("Lead", 20 + x, 1.0f); add("Out", 5, .15f);
    }
    void generateBar(int bar, std::vector<Event>& out) override
    {
        const size_t from = out.size();
        compose(bar, out);
        if (!amp_) return;
        // Amplimore's cast (2027-01-02, Kerem: "lesser elements in parts but variety so that my drum playing connects them";
        // measured: 16-18 tracks sounding from Ensemble to Lead, the same core in every part): each part its own few
        // voices; the others' notes in it are dropped (their note-offs stay, harmless). The sub drop lands in every part.
        // His hits (palette 'hit') play any track in any part.
        using G = GenreComposer;
        const auto m = [](std::initializer_list<int> ts) { uint32_t b = 1u << G::Sub; for (int t : ts) b |= 1u << t; return b; };
        static const uint32_t kWalk = m({ G::Lead, G::Drone, G::Pad, G::Texture }),                       // the cello alone in the dark
                              kKen = m({ G::Metal, G::Body, G::Tick, G::Bass, G::Chord }),                // the bells and the dundun, the quartet
                              kEns = m({ G::Riff, G::Bass, G::Body, G::Perc, G::Mallet, G::Lead }),       // the band and the skins
                              k34 = m({ G::Pad, G::Harm, G::Mallet, G::Impact, G::Fx, G::Chord }),        // the cathedral: bells, choir, wood
                              kKuku = m({ G::Riff, G::Bass, G::Pulse, G::Arp, G::Body, G::Perc, G::Mallet }), // the furnace: no strings, no cello
                              kSpace = m({ G::Drone, G::Chord, G::Texture }),                             // the drone and one violin
                              kLead = m({ G::Lead, G::Riff, G::Bass, G::Body, G::Mallet, G::Harm, G::Chord }), // the summit
                              kOut = m({ G::Lead, G::Pad, G::Drone });                                     // the last words
        const auto castOf = [&](int b) {
            const std::string nm = sectionAt(std::clamp(b, 0, totalBars() - 1)).name;
            return nm == "Walk in" ? kWalk : nm == "Kenkeni" ? kKen : nm == "Ensemble" ? kEns : nm == "Three over four" ? k34
                 : nm == "Kuku" ? kKuku : nm == "Space" ? kSpace : nm == "Lead" ? kLead : nm == "Out" ? kOut : ~0u;
        };
        const uint32_t keep = castOf(bar);
        // by the part the note starts in (a note written in a part's last bar may start on the next part's downbeat)
        out.erase(std::remove_if(out.begin() + long(from), out.end(), [&](const Event& e) {
                      return e.type == Event::NoteOn && !((castOf(int(e.tick / kBarTicks)) >> e.track) & 1); }), out.end());
        // the drone's fuzz hisses on its own (measured -41 dB rms, steady, no note held): out of the cast it is shut, from a
        // part's second bar (its last note rings a bar)
        if (!((keep >> G::Drone) & 1) && bar > 0 && &sectionAt(bar - 1) == &sectionAt(bar))
            for (size_t i = from; i < out.size(); ++i)
                if (out[i].type == Event::Level && out[i].track == G::Drone) out[i].value = 0;
        // a voice leaving at a part's start lets go of what it still holds (the drone's notes end only at its next one)
        if (bar > 0 && &sectionAt(bar - 1) != &sectionAt(bar))
            for (int t = 0; t < G::kGenreTracks; ++t)
                if (!((keep >> t) & 1) && struck_[size_t(t)].any())
                {
                    for (int p = 0; p < 128; ++p)
                        if (struck_[size_t(t)][size_t(p)]) out.push_back({ int64_t(bar) * kBarTicks, Event::NoteOff, uint8_t(t), uint8_t(p), 0 });
                    struck_[size_t(t)].reset();
                }
        for (size_t i = from; i < out.size(); ++i)
            if (out[i].type == Event::NoteOn && out[i].track < G::kGenreTracks) struck_[out[i].track].set(out[i].pitch);
    }
    std::array<std::bitset<128>, GenreComposer::kGenreTracks> struck_ {}; // Amplimore: every pitch each track has struck since it last left
    void compose(int bar, std::vector<Event>& out)
    {
        strikes_.clear();
        if (amp_)
        {   // the tension (2027-01-01, Kerem: "more professional ... parts tension differences"; measured: the whole song
            // moved 2.5 dB, Space as loud as Kuku): the drums, the guitars, the bass and the hiss by part, each part
            // rising within itself; Space drops far, Lead is the top, Out dies away
            const auto& ts = sectionAt(bar);
            const std::string tn = ts.name; const float tp = float(bar - ts.startBar) / float(std::max(1, ts.bars));
            const float dB = tn == "Walk in" ? -10 + 3 * tp : tn == "Kenkeni" ? -7 + 3 * tp : tn == "Ensemble" ? -4 + 2 * tp
                           : tn == "Three over four" ? -3 + 2 * tp : tn == "Kuku" ? -1.5f + 1.5f * tp : tn == "Space" ? -14.f
                           : tn == "Lead" ? 0.f : -6 - 10 * tp;
            tens_ = std::pow(10.0f, dB / 20);
        }
        drums(bar, out);
        if (!amp_) return;
        out.push_back({ int64_t(bar) * kBarTicks, Event::Level, uint8_t(GenreComposer::Riff), 0, tens_ });
        out.push_back({ int64_t(bar) * kBarTicks, Event::Level, uint8_t(GenreComposer::Bass), 0, tens_ });
        out.push_back({ int64_t(bar) * kBarTicks, Event::Level, uint8_t(GenreComposer::Drone), 0, tens_ });
        out.push_back({ int64_t(bar) * kBarTicks, Event::Level, uint8_t(GenreComposer::Boom), 0, 1.0f });
        out.push_back({ int64_t(bar) * kBarTicks, Event::Level, uint8_t(GenreComposer::Pulse), 0, tens_ });
        {   // the quartet (below) under the cello, by level (measured: held chords came within 2 dB of it; Kuku's eighths 11 under)
            const std::string qn = sectionAt(bar).name;
            out.push_back({ int64_t(bar) * kBarTicks, Event::Level, uint8_t(GenreComposer::Chord), 0, qn == "Kuku" || qn == "Kenkeni" || qn == "Space" ? 1.0f : qn == "Out" ? .8f : .55f });
        }
        out.push_back({ int64_t(bar) * kBarTicks, Event::Level, uint8_t(GenreComposer::Arp), 0, tens_ });
        out.push_back({ int64_t(bar) * kBarTicks, Event::Level, uint8_t(GenreComposer::Harm), 0, 1.0f });
        {   // the lantern's voice (the cello, the story below), by level: quiet alone in the dark, loudest at the god (the
            // sampler's velocity alone moved it 2 dB, measured)
            const auto& ls = sectionAt(bar);
            const std::string ln = ls.name; const float lp = float(bar - ls.startBar) / float(std::max(1, ls.bars));
            const float lr = ln == "Walk in" ? .5f : ln == "Kenkeni" ? .6f : ln == "Ensemble" ? .7f : ln == "Three over four" ? .75f
                           : ln == "Kuku" ? .8f : ln == "Space" ? .5f : ln == "Lead" ? .85f + .15f * std::min(1.f, lp * 1.4f) : .45f;
            out.push_back({ int64_t(bar) * kBarTicks, Event::Level, uint8_t(GenreComposer::Lead), 0, lr });
        }
        out.push_back({ int64_t(bar) * kBarTicks, Event::Level, uint8_t(GenreComposer::Pad), 0, 1.0f });
        out.push_back({ int64_t(bar) * kBarTicks, Event::Level, uint8_t(GenreComposer::Sub), 0, 1.0f });
        const auto& sec = sectionAt(bar);
        // the story (2026-12-31, Kerem: "a narrative ... and the music some layers to follow it ... these narrative parts
        // to process within the parts themselves"): a lantern walks into the forge and wakes the god at its heart. Each part
        // is a chapter with its own arc, so pb (the bar within the part) and pr (how far through it) shape every layer below.
        // The lantern's voice (2026-12-31, Kerem: "we need a leading instrument, but a dark characteristic one"): the solo
        // cello, low and driven, carries one four-bar theme through the whole song (A, the flat second, the minor third;
        // the tritone falling home), each chapter telling it its own way: low and alone, waking, marching an octave up,
        // stretched in the cathedral, driven in the furnace, alone and slow in the dark, full cry with the choir at the
        // god, a last time as the lantern goes out.
        const std::string nm = sec.name;
        const int pb = bar - sec.startBar;
        const float pr = float(pb) / float(std::max(1, sec.bars));
        struct TN { double at, len; int semi; };
        static constexpr TN kTheme[] = { { 0, 2, 0 }, { 2, 1, 1 }, { 3, 1, 3 }, { 4, 3, 1 }, { 7, 1, 0 },
                                         { 8, 2, 6 }, { 10, 1, 5 }, { 11, 1, 3 }, { 12, .5, 1 }, { 12.5, 3.3, 0 } };
        // bar k of the phrase (counted from where the part starts it), at base; stretch 2 = half speed (an eight-bar phrase)
        auto theme = [&](int k, int base, float g, int stretch, int track = GenreComposer::Lead) {
            const double w0 = double(k % (4 * stretch)) * 4.0 / stretch, w1 = w0 + 4.0 / stretch;
            for (const auto& n : kTheme)
                if (n.at >= w0 - 1e-9 && n.at < w1 - 1e-9)
                {
                    const auto at = int64_t(bar) * kBarTicks + int64_t(std::llround((n.at - w0) * stretch * kPPQ));
                    const float v = g * (n.len >= 2 ? 1.f : .88f);   // the long notes lean, the passing ones lighter
                    out.push_back({ at, Event::NoteOn, uint8_t(track), uint8_t(base + n.semi), v });
                    out.push_back({ at + int64_t(std::llround(n.len * stretch * .96 * kPPQ)), Event::NoteOff, uint8_t(track), uint8_t(base + n.semi), 0 });
                }
        };
        constexpr int A2 = 45, A3 = 57;   // as sent (measured: lm-cello sounds the note it gets; under its C string, nothing)
        if (nm == "Walk in" && pb >= 4) theme(pb - 4, A2, pb < 8 ? .5f : .62f, 1);              // low, alone in the dark
        else if (nm == "Kenkeni" && pb >= 8) theme(pb - 8, A2, .55f + .3f * pr, 1);             // waking with the factory
        else if (nm == "Ensemble") theme(pb, pb < 8 ? A2 : A3, .6f + .25f * pr, 1);             // the procession: up an octave halfway
        else if (nm == "Three over four") theme(pb, A3, .62f + .25f * pr, 2);                  // the cathedral: stretched, half speed
        else if (nm == "Kuku") theme(pb, A3, .72f + .2f * pr, 1);                              // the furnace: driven
        else if (nm == "Space") theme(pb, A2, .5f, 2);                                          // alone and slow in the dark
        else if (nm == "Lead") { theme(pb, A3, .95f, 1); theme(pb, A2, .8f, 1); if (pb >= 8) theme(pb, A3, .5f + .3f * pr, 1, GenreComposer::Harm); }   // full cry in octaves, the choir with it
        else if (nm == "Out" && pb < 4) theme(pb, A2, .42f, 1);                                 // the last time, as the lantern goes out
        // the quartet (2026-12-31, Kerem: "I liked the cello; add string quartet accompaniments for the leading cello"):
        // two solo violins and a viola on one track (Chord: amp-quartet, the viola under G3, the violins from it), one chord
        // a theme bar, voiced dark around the cello: A minor, B flat (the Neapolitan), A diminished under its tritone, then
        // the open fifth. The viola stays under the cello; the violins go up an octave when the cello climbs to A3.
        static constexpr int kQ[4][3] = { { 52, 57, 60 }, { 53, 58, 62 }, { 51, 57, 63 }, { 52, 57, 64 } };   // viola, violin II, violin I
        auto quartet = [&](int k, int stretch, float g, int voices, int upV, int upV1, bool pulse) {
            if (k < 0) return;
            const int cb = (k % (4 * stretch)) / stretch;
            if (!pulse && k % stretch) return;                          // a stretched chord is struck once, held over its bars
            for (int v = 0; v < 3; ++v)
                if ((voices >> v) & 1)
                {
                    const int n = kQ[cb][v] + (v ? upV : 0) + (v == 2 ? upV1 : 0);
                    const float gv = g * (v == 0 ? .9f : 1.f);
                    if (pulse)                                          // the furnace: driven eighths, the offbeats lighter
                        for (int h = 0; h < 8; ++h)
                        {
                            const auto at = int64_t(bar) * kBarTicks + int64_t(h) * kPPQ / 2;
                            out.push_back({ at, Event::NoteOn, uint8_t(GenreComposer::Chord), uint8_t(n), gv * (h % 2 ? .7f : 1.f) });
                            out.push_back({ at + kPPQ * 9 / 20, Event::NoteOff, uint8_t(GenreComposer::Chord), uint8_t(n), 0 });
                        }
                    else
                    {
                        const auto at = int64_t(bar) * kBarTicks;
                        out.push_back({ at, Event::NoteOn, uint8_t(GenreComposer::Chord), uint8_t(n), gv });
                        out.push_back({ at + int64_t(std::llround(4.0 * stretch * .97 * kPPQ)), Event::NoteOff, uint8_t(GenreComposer::Chord), uint8_t(n), 0 });
                    }
                }
        };
        if (nm == "Kenkeni" && pb >= 12) quartet(pb - 8, 1, .6f, 1, 0, 0, false);                       // the viola joins the cello
        else if (nm == "Ensemble" && pb >= 4) quartet(pb, 1, .5f + .3f * pr, pb < 8 ? 3 : 7, pb < 8 ? 0 : 12, 0, false);   // gathering
        else if (nm == "Three over four") quartet(pb, 2, .6f + .25f * pr, 7, 12, pr >= 2.f / 3 ? 12 : 0, false);   // the cathedral: violin I rises
        else if (nm == "Kuku") quartet(pb, 1, .5f + .3f * pr, 7, 12, 0, true);                           // driven
        else if (nm == "Space" && pb >= 2 && pb % 4 == 2)                                              // one high violin, alone over the dark
        {
            out.push_back({ int64_t(bar) * kBarTicks, Event::NoteOn, uint8_t(GenreComposer::Chord), 76, .6f });
            out.push_back({ int64_t(bar) * kBarTicks + 31 * kPPQ / 4, Event::NoteOff, uint8_t(GenreComposer::Chord), 76, 0 });
        }
        else if (nm == "Lead") quartet(pb, 1, .8f + .15f * pr, 7, 12, pb >= 10 ? 12 : 0, false);          // full, violin I an octave higher in the second half
        else if (nm == "Out" && pb < 2) quartet(pb, 1, .4f, 7, 0, 0, false);                             // the last chords, low
        // 2026-12-30 (Kerem: "have more improvements in the music"): each new part lands on a sub drop, and a tubular bell
        // tolls over it, the root then the tritone, every second bar in the quiet parts, every fourth in the big ones
        static constexpr int kTollCell[4] = { 0, 0, 6, 1 };   // A, A, the tritone, the flat second
        const bool newPart = bar > 0 && &sectionAt(bar - 1) != &sec;
        const int bellRoot = 69 + kTollCell[size_t(bar / 2) % 4];
        if (newPart && bar < totalBars() - 2)
        {
            out.push_back({ int64_t(bar) * kBarTicks, Event::NoteOn, uint8_t(GenreComposer::Sub), 33, 1.0f });
            out.push_back({ int64_t(bar) * kBarTicks + 10 * kPPQ, Event::NoteOff, uint8_t(GenreComposer::Sub), 33, 0 }); // 2027-01-02 Kerem: "I like the sub drop ... make it longer like 6 seconds" (was 3 beats, ~2.5 s)
        }
        // the cathedral's bells answer: Three over four tolls every fourth bar, then every second, then every bar, louder
        const int every = nm == "Three over four" ? (pr < 1.f / 3 ? 4 : pr < 2.f / 3 ? 2 : 1) : sec.energy >= .7f ? 4 : 2;
        const float tollG = nm == "Three over four" ? .5f + .45f * pr : .6f;
        if ((bar < totalBars() - 2 && (newPart || bar % every == 0)) || bar + 1 == totalBars())   // and one last toll as the lantern goes out
        {
            out.push_back({ int64_t(bar) * kBarTicks, Event::NoteOn, uint8_t(GenreComposer::Pad), uint8_t(bar + 1 == totalBars() ? 69 : bellRoot), newPart ? .9f : tollG });
            out.push_back({ int64_t(bar) * kBarTicks + 4 * kPPQ, Event::NoteOff, uint8_t(GenreComposer::Pad), uint8_t(bar + 1 == totalBars() ? 69 : bellRoot), 0 });
        }
        // the furnace's heartbeat: Kuku's sub, from its fifth bar a hit on every downbeat, swelling, two a bar at the end
        if (nm == "Kuku" && pb >= 4 && !newPart)
            for (int b : { 0, 2 })
                if (b == 0 || pr >= .75f)
                {
                    const auto at = int64_t(bar) * kBarTicks + int64_t(b) * kPPQ;
                    out.push_back({ at, Event::NoteOn, uint8_t(GenreComposer::Sub), 33, .35f + .6f * pr });
                    out.push_back({ at + kPPQ, Event::NoteOff, uint8_t(GenreComposer::Sub), 33, 0 });
                }
        // each part its own cell of four roots (semitones over A: the flat second, the minor third, the fourth, the
        // tritone, the fifth), the next one on every strike; a footstep rings, a dundun is a short stab, each let go
        // before the next strike
        static constexpr int kCell[8][4] = { { 0, 0, 0, 0 }, { 0, 0, 0, 3 }, { 0, 0, 1, 0 }, { 0, 7, 0, 6 },
                                             { 0, 0, 3, 5 }, { 0, 0, 0, 0 }, { 0, 1, 0, 7 }, { 0, 0, 0, 0 } };
        const int s = std::clamp(int(&sectionAt(bar) - sections_.data()), 0, 7);
        std::sort(strikes_.begin(), strikes_.end(), [](auto& a, auto& b) { return std::get<0>(a) < std::get<0>(b); });
        for (size_t k = 0; k < strikes_.size(); ++k)
        {
            const auto [at, g, accent] = strikes_[k];
            if (k > 0 && at - std::get<0>(strikes_[k - 1]) < kPPQ / 16) continue;      // two drums on one moment: one strike
            int64_t len = accent ? kPPQ * 2 / 3 : kPPQ / 4;
            for (size_t n = k + 1; n < strikes_.size(); ++n)
                if (std::get<0>(strikes_[n]) - at >= kPPQ / 16) { len = std::min(len, std::get<0>(strikes_[n]) - at - kPPQ / 32); break; }
            const int root = 33 + kCell[s][(size_t(bar) + k) % 4];   // by the bar and the strike: the same wherever the song is started
            for (int iv : { 0, 7, 12 })
            {
                out.push_back({ at, Event::NoteOn, uint8_t(GenreComposer::Riff), uint8_t(root + iv), g });
                out.push_back({ at + len, Event::NoteOff, uint8_t(GenreComposer::Riff), uint8_t(root + iv), 0 });
            }
            out.push_back({ at, Event::NoteOn, uint8_t(GenreComposer::Bass), uint8_t(root), g });
            out.push_back({ at + len, Event::NoteOff, uint8_t(GenreComposer::Bass), uint8_t(root), 0 });
        }
        // the long hits (Kerem, 2026-12-29: "long guitar hits as in Doom, in this context ... deep gnarly guitars that
        // syncopate with the deep kick"): the drone guitar, a power chord held about two beats, struck between the
        // footsteps (on the second or the fourth beat in 12/8, the second beat's off in 4/4), a new root every two bars
        const bool callBar = bar + 1 == sec.startBar + sec.bars && sec.startBar > 0 && std::string(sec.name) != "Out";
        const bool kuku = bar >= 56 && bar < 72, calm = bar < 4 || (bar >= 72 && bar < 80);
        if (!callBar && bar < totalBars() - 2 && !(calm && bar % 2))
        {
            const double beat = kuku ? (bar % 2 ? 3.5 : 1.5) : (bar % 2 ? 3.0 : 1.0);
            const auto at = int64_t(bar) * kBarTicks + int64_t(std::llround(beat * kPPQ));
            const int64_t len = int64_t(std::llround((bar % 2 ? 2.6 : 2.0) * kPPQ));
            const int root = 33 + kCell[s][(size_t(bar) / 2) % 4];
            const float g = sec.energy > .6f ? .9f : .7f;
            for (int iv : { 0, 7, 12 })
            {
                out.push_back({ at, Event::NoteOn, uint8_t(GenreComposer::Drone), uint8_t(root + iv), g });
                out.push_back({ at + len, Event::NoteOff, uint8_t(GenreComposer::Drone), uint8_t(root + iv), 0 });
            }
        }
        // the machine (2026-12-30): a gated hiss between the footsteps in the big parts, the press's exhaust (on arp: the
        // pulse track is the duck source, and only the footsteps should duck the mix)
        // the factory wakes in Kenkeni: none for four bars, then one a bar, two, then all four, louder as it gets going
        const int hisses = nm == "Kenkeni" ? (pb < 4 ? 0 : pb < 8 ? 1 : pb < 12 ? 2 : 4) : sec.energy > .6f ? 4 : 0;
        const float hissG = nm == "Kenkeni" ? .25f + .2f * pr : .45f;
        if (!callBar && bar < totalBars() - 2)
            for (int b = 0; b < hisses; ++b)
            {
                const int beatAt = hisses == 1 ? 1 : hisses == 2 ? b * 2 + 1 : b;
                const auto at = int64_t(bar) * kBarTicks + int64_t(std::llround((beatAt + (kuku ? .5 : 2.0 / 3)) * kPPQ));
                out.push_back({ at, Event::NoteOn, uint8_t(GenreComposer::Arp), 55, hissG });
                out.push_back({ at + kPPQ / 8, Event::NoteOff, uint8_t(GenreComposer::Arp), 55, 0 });
            }
        // the chant (2026-12-30, Kerem: "add more layers to the ritual march"): a low male choir on the drone's root and
        // fifth, two long syllables a bar, in the big parts
        const int droneRoot = 33 + kCell[s][(size_t(bar) / 2) % 4];
        // the procession gathers in Ensemble: silent four bars, the root on the downbeat, on both syllables, then the fifth
        // joins; in Lead the chant gives way to the lantern's voice (below)
        const bool ens = nm == "Ensemble";
        const float chantG = ens ? .55f + .45f * pr : 1.f;
        if (!callBar && sec.energy >= .7f && bar < totalBars() - 2 && nm != "Lead" && !(ens && pb < 4))
            for (int b : { 0, 2 })
                for (int iv : { 12, 19 })
                {
                    if (ens && ((pb < 8 && b) || (pb < 12 && iv == 19))) continue;
                    const auto at = int64_t(bar) * kBarTicks + int64_t(b) * kPPQ;
                    out.push_back({ at, Event::NoteOn, uint8_t(GenreComposer::Harm), uint8_t(droneRoot + iv), (b ? .6f : .75f) * chantG });
                    out.push_back({ at + int64_t(std::llround(1.85 * kPPQ)), Event::NoteOff, uint8_t(GenreComposer::Harm), uint8_t(droneRoot + iv), 0 });
                }
        if (bar + 1 == totalBars())
            for (int t : { GenreComposer::Riff, GenreComposer::Bass, GenreComposer::Drone, GenreComposer::Boom, GenreComposer::Pulse, GenreComposer::Chord, GenreComposer::Arp, GenreComposer::Harm, GenreComposer::Lead, GenreComposer::Pad, GenreComposer::Sub }) out.push_back({ int64_t(bar + 1) * kBarTicks + 4 * kPPQ, Event::Level, uint8_t(t), 0, 0.0f });
    }
    // Amplimore's parts are longer than the score the drums are written in (absolute bars, below): each part's bars are
    // stretched over the score's bars of that part, the events made at the score's bar and moved to the real one
    void drums(int realBar, std::vector<Event>& out)
    {
        int bar = realBar;
        if (amp_)
        {
            static constexpr int kStart[8] = { 0, 12, 28, 44, 56, 72, 80, 100 }, kBars[8] = { 12, 16, 16, 12, 16, 8, 20, 5 };
            const auto& rs = sectionAt(realBar);
            const int si = std::clamp(int(&rs - sections_.data()), 0, 7);
            bar = kStart[si] + (realBar - rs.startBar) * kBars[si] / std::max(1, rs.bars);
        }
        const size_t from = out.size(), sFrom = strikes_.size();
        score(realBar, bar, out);
        if (const int64_t d = int64_t(realBar - bar) * kBarTicks; d != 0)
        {
            for (size_t i = from; i < out.size(); ++i) out[i].tick += d;
            for (size_t i = sFrom; i < strikes_.size(); ++i) std::get<0>(strikes_[i]) += d;
        }
    }
    void score(int realBar, int bar, std::vector<Event>& out)
    {
        using P = std::vector<std::pair<double, float>>;
        static const P kOne { {0, 1} }; // one hit on the downbeat, built once
        // ponytail: the call/ghost tails below still copy a short vector once per call bar; an iterator-pair play() if it ever shows up
        enum V { Dance, Dun, San, Ken, Bell, Djembe, Ghost, Stick, Wood, kV };
        static constexpr int kTrack[kV] = { GenreComposer::Ground, GenreComposer::Body, GenreComposer::Perc, GenreComposer::Metal,
                                            GenreComposer::Tick, GenreComposer::Mallet, GenreComposer::Texture, GenreComposer::Impact, GenreComposer::Fx };
        const int64_t t0 = int64_t(bar) * kBarTicks;
        for (int v = 0; v < kV; ++v) out.push_back({ t0, Event::Level, uint8_t(kTrack[v]), 0, amp_ ? tens_ : 1.0f });
        if (!gorgon_) out.push_back({ t0, Event::Level, uint8_t(GenreComposer::Pulse), 0, 1.0f }); // the Euclidean wood (below)
        auto hitAt = [&](double beats, int v, float vel) {
            const auto at = int64_t(std::llround(beats * kPPQ));
            const float g = std::clamp(vel * float(1 + (rng_.uniform() * .1 - .05)), .01f, 1.0f);
            if (!gorgon_ && (v == Ghost || v == Djembe)) // (2026-12-21, Kerem: "do all of them") the tone moves: every shaker and djembe hit
            {                                              // opens the track's low-pass (palette: wobble) to its own height, from a hash of the moment
                const double h = std::fmod(std::sin(double(at) * 12.9898 + v * 78.233) * 43758.5453, 1.0);
                out.push_back({ std::max<int64_t>(0, at - kPPQ / 32), Event::Filter, uint8_t(kTrack[v]), 0, float(-.3 + 1.3 * std::abs(h)) });
            }
            if (!(amp_ && v == Dance)) // Amplimore (2027-01-01, Kerem: "we can remove the kick"): the footstep unheard, its strike kept
            {
                out.push_back({ at, Event::NoteOn, uint8_t(kTrack[v]), 60, g });
                out.push_back({ at + kPPQ / 8, Event::NoteOff, uint8_t(kTrack[v]), 60, 0 }); // one-shots: the off only frees the key
            }
            if (amp_ && (v == Dance || v == Dun)) strikes_.push_back({ at, g, v == Dance && g > .8f });
            if (amp_ && v == Dance) // the deep kick: Naga's own footstep under Gorgon's (the boom track), for its weight
            {
                // the machine's hiss on the footstep, which also makes the footsteps the song's duck source (pulse)
                out.push_back({ at, Event::NoteOn, uint8_t(GenreComposer::Pulse), 48, g });
                out.push_back({ at + kPPQ / 8, Event::NoteOff, uint8_t(GenreComposer::Pulse), 48, 0 });
            }
        };
        auto at12 = [&](double p) { // 12/8; a half pulse lies halfway to the next
            static constexpr double lilt[4] = { 0, .35, .68, 1 };
            const int q = int(p); const double a = lilt[q % 3], b = lilt[q % 3 + 1];
            return bar * 4.0 + q / 3 + a + (p - q) * (b - a);
        };
        auto at16 = [&](double s) { static constexpr double sw[4] = { 0, .28, .5, .78 }; const int q = int(s); return bar * 4.0 + q / 4 + sw[q % 4]; };
        auto play = [&](int v, const P& pat, float vel = 1, bool four = false) { for (auto& [p, g] : pat) hitAt(four ? at16(p) : at12(p), v, g * vel); };
        static const P bell = { {0,1},{2,.7f},{4,.8f},{5,.7f},{7,.8f},{9,.7f},{11,.7f} }, bell2 = { {0,1},{2,.7f},{4,.8f},{7,.8f},{9,.7f} },
            ken = { {2,.8f},{5,.6f},{8,.8f},{11,.6f} }, san = { {0,.9f},{3,.6f},{4,.8f},{9,.6f},{10,.8f} }, san3 = { {0,.9f},{4,.8f},{8,.8f} },
            dunA = { {0,1},{6,.7f},{7,.8f} }, dunB = { {0,1},{9,.7f},{10,.8f} }, dance = { {0,1},{6,.85f} },
            brk = { {0,1},{2,1},{3,1},{5,1},{6,1} },
            dj1 = { {0,.6f},{2,.25f},{3,1},{4,.3f},{5,.6f},{6,.6f},{8,.25f},{9,1},{10,.3f},{11,.6f} },
            dj2 = { {0,1},{1,.25f},{2,.6f},{3,.6f},{5,.25f},{6,1},{7,.25f},{8,.6f},{9,.6f},{10.5,.3f},{11,.25f} },
            ghost = [] { P g; for (int p = 0; p < 12; ++p) g.push_back({ p, p % 3 == 0 ? .55f : p % 3 == 2 ? .3f : .22f }); return g; }(),
            stick = { {.5,.5f},{1,.3f},{3.5,.4f},{5,.6f},{6.5,.5f},{8,.35f},{9.5,.45f},{11,.6f} },
            stickB = { {.5,.4f},{2.5,.5f},{3,.3f},{5,.6f},{6.5,.5f},{7.5,.3f},{9.5,.45f},{10,.3f},{11,.6f} },
            wood = { {1,.7f},{4,1},{7,.7f},{10,.9f} }, woodB = { {1,.7f},{3,.5f},{7,.7f},{8,.5f},{10,.9f} },
            pickups = { {2.5,.18f},{5.5,.15f},{8.5,.2f},{11.5,.22f} };
        static const P b4 = { {0,1},{2,.7f},{3,.8f},{6,.8f},{8,1},{10,.7f},{11,.8f},{14,.8f} }, k4 = { {2,.8f},{6,.7f},{10,.8f},{14,.7f} },
            s4 = { {0,.9f},{3,.7f},{6,.8f},{10,.7f},{12,.8f} }, dA4 = { {0,1},{6,.7f},{8,.8f} }, dB4 = { {0,1},{8,.7f},{11,.8f},{13,.7f} },
            d4 = { {0,1},{8,.85f} }, dj4 = { {0,1},{1,.2f},{2,.6f},{3,.6f},{5,.25f},{6,.6f},{7,.6f},{8,1},{9,.2f},{10,.6f},{11,.6f},{13,.25f},{14,.6f},{15,.6f} },
            g4 = [] { P g; for (int s = 0; s < 16; ++s) g.push_back({ s, s % 4 == 0 ? .5f : s % 2 == 0 ? .3f : .18f }); return g; }(),
            st4 = { {1,.5f},{3,.6f},{5,.4f},{7,.6f},{9,.5f},{11,.6f},{13,.4f},{15,.6f} }, w4 = { {0,1},{3,.8f},{6,.9f},{10,.8f},{12,.9f} };
        static const std::vector<P> solo = { { {1,.6f},{3,.8f},{4,.7f} }, { {7,.7f},{8,.8f},{10,.6f} }, { {2,.7f},{5,.8f},{9,.7f},{11,.6f} },
            { {3,.8f},{6,.7f},{10,.8f} }, { {0,.8f},{1.5,.3f},{2,.6f},{3,.9f},{4.5,.3f},{5,.6f} }, { {6,.9f},{7.5,.3f},{8,.6f},{9,.9f},{10.5,.3f},{11,.7f} } };
        static const std::vector<P> djSolo = { { {0,1},{.5,.3f},{1,.6f},{2,1},{3,.3f},{4,1} }, { {6,1},{7,1},{7.5,.3f},{8,.6f},{9,.3f},{10,1},{11,.6f} },
            { {1,.3f},{2,1},{3,.3f},{4,1},{5,1},{5.5,.35f} }, { {3,1},{4,.3f},{5,1},{8,1},{9,.3f},{11,1},{11.5,.35f} } };
        const auto& sec = sectionAt(realBar);
        const bool callBar = realBar + 1 == sec.startBar + sec.bars && sec.startBar > 0 && std::string(sec.name) != "Out";
        // (2026-12-21, Kerem: "do all of them": four rhythm attributes of the song itself, not following his playing; Naga only)
        // 1. silence before every change: the bar before each call is empty, so the call lands out of nothing
        if (!gorgon_ && realBar + 2 == sec.startBar + sec.bars && std::string(sec.name) != "Out" && bar >= 10) return;
        // 2. a Euclidean wood part on its own track (Pulse, the wood sample): k hits spread over the bar's 12 pulses (16 in Kuku),
        //    turned to a new start every 8 bars
        if (!gorgon_ && !callBar && bar >= 16 && bar < 100)
        {
            const bool kuku = bar >= 56 && bar < 72, space = bar >= 72 && bar < 80;
            const int n = kuku ? 16 : 12, k = space ? 3 : sec.energy > .72f ? 7 : 5, rot = (bar / 8) * 5;
            for (int i = 0; i < n; ++i)
                if ((i * k) % n < k)
                {
                    const int p = (i + rot) % n;
                    const auto at = int64_t(std::llround((kuku ? at16(p) : at12(p)) * kPPQ));
                    out.push_back({ at, Event::NoteOn, uint8_t(GenreComposer::Pulse), 60, i == 0 ? .55f : .38f });
                    out.push_back({ at + kPPQ / 8, Event::NoteOff, uint8_t(GenreComposer::Pulse), 60, 0 });
                }
        }
        // 3. a stutter fill at the end of every 8-bar phrase: the last beat repeats the pulse before it, then half of that
        if (!gorgon_ && !callBar && bar % 8 == 7 && bar >= 12 && bar < 100)
        {
            const double pulse = bar >= 56 && bar < 72 ? .25 : 1.0 / 3;
            for (int v = 0; v < kV; ++v)
            {
                const auto tr = uint8_t(kTrack[v]);
                out.push_back({ t0 + 3 * kPPQ, Event::Cut, tr, 2, float(pulse) });                 // Cutter::Repeat
                out.push_back({ t0 + 3 * kPPQ + kPPQ / 2, Event::Cut, tr, 2, float(pulse / 2) });
                out.push_back({ t0 + kBarTicks, Event::Cut, tr, 0, 0.0f });                        // Cutter::Open
            }
        }
        if (callBar)
        {
            const bool trip = bar == 27 || bar == 55 || bar == 71 || bar == 99;
            const P call = trip ? P(brk.begin(), brk.begin() + 4) : brk;
            for (int v : { Dance, Dun, San, Ken, Bell, Djembe }) play(v, call, .9f);
            if (trip) for (int k = 0; k < 3; ++k) { const float g = std::array<float, 3> { .85f, .92f, 1.0f }[size_t(k)];
                hitAt(bar * 4.0 + 2 + k * 2.0 / 3, Dance, g); hitAt(bar * 4.0 + 2 + k * 2.0 / 3, Dun, g * .7f); }
            play(Ghost, P(ghost.begin() + 7, ghost.end()), .6f); // the shaker carries the silence after the call
            return;
        }
        const P& dun = bar % 2 == 0 ? dunA : dunB;
        if (bar < 12)
        {
            play(Dance, dance);
            if (bar >= 4) play(Bell, bell, std::min(1.0f, (bar - 3) / 4.0f));
            if (bar >= 8) play(Ghost, ghost, (bar - 7) / 4.0f);
        }
        else if (bar < 28)
        {
            play(Dance, dance); play(Bell, bell); play(Ken, ken); play(Ghost, ghost);
            if (bar >= 16) { play(Djembe, dj1); play(Stick, bar % 2 == 0 ? stick : stickB); }
            if (bar >= 20) play(Dun, dun);
        }
        else if (bar < 44)
        {
            play(Dance, dance); play(Bell, bell); play(Ken, ken); play(San, san); play(Ghost, ghost);
            play(Dun, dun); play(Djembe, bar >= 36 ? dj2 : dj1);
            if (bar >= 32) play(Ghost, pickups);
            play(Stick, bar % 2 == 0 ? stick : stickB); play(Wood, bar % 4 < 2 ? wood : woodB);
        }
        else if (bar < 56)
        {
            play(Dance, dance); play(Bell, bell2); play(Dun, dunA); play(Ghost, ghost); play(Djembe, dj1);
            play(Stick, stickB); play(Wood, wood, .8f);
            play(San, san3); play(Ken, bar >= 50 ? san3 : ken);
        }
        else if (bar < 72)
        {
            play(Dance, d4, 1, true); play(Bell, b4, 1, true); play(Ken, k4, 1, true); play(Ghost, g4, 1, true);
            if (bar >= 58) play(Djembe, dj4, 1, true);
            play(Stick, st4, 1, true);
            if (bar >= 62) play(Wood, w4, 1, true);
            if (bar >= 60) play(Dun, bar % 2 == 0 ? dA4 : dB4, 1, true);
            if (bar >= 64) play(San, s4, 1, true);
        }
        else if (bar < 80)
        {
            play(Dance, dance); play(Bell, bell2, .8f); play(Ghost, ghost); play(Ghost, pickups);
            if (bar % 2 == 0) play(Dun, kOne);
            if (bar >= 76) play(Djembe, dj1, .7f);
            play(Stick, stick, .8f);
        }
        else if (bar < 100)
        {
            play(Dance, dance); play(Bell, bell); play(Ken, ken); play(Ghost, ghost); play(Ghost, pickups);
            play(Dun, dun); play(Stick, bar % 2 == 0 ? stick : stickB); play(Wood, bar % 4 < 2 ? wood : woodB);
            play(San, bar % 4 < 2 ? san : solo[size_t(rng_.range(0, int(solo.size()) - 1))]);
            play(Djembe, bar % 4 >= 2 && bar >= 88 ? djSolo[size_t(rng_.range(0, int(djSolo.size()) - 1))] : dj2);
        }
        else if (bar < 104)
        {
            if (bar < 102) { play(Bell, bell, (103 - bar) / 3.0f); play(Ghost, ghost, (103 - bar) / 4.0f); }
            if (realBar < totalBars() - 2) play(Dance, dance); else play(Dance, kOne); // the last step, left ringing
        }
        if (realBar + 1 == totalBars()) for (int v = 0; v < kV; ++v) out.push_back({ t0 + kBarTicks, Event::Level, uint8_t(kTrack[v]), 0, 0.0f });
    }
    std::string describe() const override
    {
        const int s = int(std::lround(totalBars() * 240.0 / bpm_));
        char b[96];
        std::snprintf(b, sizeof b, "%s · 12/8 and 4/4 · %d bpm · %d bars · %d:%02d", amp_ ? "Amplimore" : gorgon_ ? "Gorgon Diablo" : "Naga Diablo", int(bpm_), totalBars(), s / 60, s % 60);
        return b;
    }

private:
    bool gorgon_ = false, amp_ = false;
    float tens_ = 1; // Amplimore: this bar's tension (the drums', guitars', bass's level)
    std::vector<std::tuple<int64_t, float, bool>> strikes_; // this bar's footsteps and dunduns (Amplimore's guitar and bass)
    void add(const char* name, int bars, float energy)
    {
        const int start = totalBars();
        sections_.push_back({ name, start, bars, energy, 0u, false });
        for (int b = 0; b < bars; ++b) { sectionOfBar_.push_back(int(sections_.size()) - 1); energyOfBar_.push_back(energy); }
    }
};
// A genre song with its own copy of the table (the composer keeps a reference to it): the concert's stretched Seed.
struct SpecHolder { GenreComposer::Spec spec; };
class StretchedSeed : private SpecHolder, public GenreComposer
{
public:
    StretchedSeed(const GenreComposer::Spec& s, uint64_t seed) : SpecHolder { s }, GenreComposer(SpecHolder::spec, seed) {}
};
} // namespace

std::unique_ptr<Composer> makeComposer(const std::string& scene, uint64_t seed, double silence, double seedSeconds, double bridge)
{
    std::unique_ptr<Composer> c;
    if (int k; improvScene(scene, k)) c = std::make_unique<GenreComposer>(improvSong(seed, k).spec, seed * 7919 + uint64_t(k) + 1);
    else if (scene == "hertz") c = std::make_unique<PulseComposer>(seed, bridge); // composes its own bridge
    else if (scene == "glitch") c = std::make_unique<GlitchComposer>(seed); // 2026-12-01: renderer only, not in the concert or the app
    else if (scene == "naga") c = std::make_unique<NagaComposer>(seed, false); // 2026-12-06: its own score, kicks only
    else if (scene == "gorgon") c = std::make_unique<NagaComposer>(seed, true); // the same score faster, its own kick
    else if (scene == "amplimore") c = std::make_unique<NagaComposer>(seed, true, true); // 2026-12-29: Gorgon's kit, the Doom guitar and bass on its kicks
    else if (scene == "glitch2") c = std::make_unique<GlitchComposer>(seed, true); // its noir version: dark, sexy, intriguing
    else if (auto* g = GenreComposer::find(scene))
    {
        std::unique_ptr<GenreComposer> song;
        if (seedSeconds > 0) // the first part about that long, at the song's middle tempo (its own is drawn within a few %)
        {
            auto spec = *g;
            spec.form[0].bars = std::max(spec.form[0].bars, int(std::lround(seedSeconds * 0.5 * (spec.bpmLo + spec.bpmHi) / 240.0)));
            song = std::make_unique<StretchedSeed>(spec, seed);
        }
        else song = std::make_unique<GenreComposer>(*g, seed);
        if (bridge > 0) c = std::make_unique<Bridge>(std::move(song), bridge);
        else c = std::move(song);
    }
    else c = std::make_unique<BerlinComposer>(seed);
    if (silence > 0) c = std::make_unique<AfterSilence>(std::move(c), silence);
    return c;
}

} // namespace liszt
