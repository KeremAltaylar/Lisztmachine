#pragma once
#include "Composer.h"
#include "Follow.h"
#include <cmath>
#include <functional>
#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <memory>

namespace liszt {

// One Surge XT Effects instance: its type and parameters, written exactly as Surge
// displays them ("Reverb Decay Time" = "7.0 s"). Every value is read back after setting.
struct FxParam { const char* name; const char* value; };
struct FxSpec
{
    const char* type;
    std::vector<FxParam> params;
};

// The sound palette: every patch a part may play, darkest first. Read from a text file
// (sounds/berlin.txt) so the sounds can be changed without touching code.
struct PaletteEntry
{
    juce::String patch; // Surge XT factory patch, "Category/Name"
    float gainDb;       // this patch's level in the mix
    float brightness;   // measured spectral centroid, Hz: the dark-to-bright order
    juce::String from;  // "enter <part> ...": a sound that enters at that part of the song and stays (not in the plan's draw)
};
// A per-track echo, ping-pong between left and right: its time in beats, how much comes back,
// and how much is heard.
// `throws`: only the hits the composer throws go into the echo, not the whole track.
struct InsertDelay { float beats = 0, feedback = 0, mix = 0; bool throws = false; };
// The drums' processing, each with its own mix (0 = dry): a crusher (bits, and samples held so the
// rate drops), a compressor for punch (a slow attack lets the transient through), how deep the kick ducks it.
struct CrushSpec { float bits = 16, hold = 1, mix = 0; };
struct CompSpec { float thresholdDb = 0, ratio = 1, attackMs = 10, releaseMs = 120, mix = 0; };
// A per-track drive, like an amp or a tape pushed hard: how hard (0..1) and where its top rolls off.
struct DriveSpec { float amount = 0, toneHz = 6000; };
// An amp: how hard (0..1), the cabinet's presence peak, how much of it against the dry track.
// tightHz: the high-pass before the clipping (110: tight, 40: the doom guitar's whole low end into the fuzz);
// pushDb: the mids boosted into it (+7 drives the honk, +1 leaves the fuzz scooped)
// cabHz, thumpDb: the cabinet's top and its thump at 110 Hz (a doom guitar's cabinet is darker and bigger)
// scoopHz: where the cabinet's 5 dB scoop sits (450: metal; 1000: a fuzz's mid notch)
struct AmpSpec { float gain = 0, presenceHz = 2500, mix = 0, tightHz = 110, pushDb = 7, cabHz = 5200, thumpDb = 3, scoopHz = 450; };
struct Palette
{
    std::string scene = "berlin";
    const SceneInfo* info = &sceneInfo("berlin");
    std::vector<PaletteEntry> parts[kMaxTracks];
    float trackGainDb[kMaxTracks] = {}; // "gain <track> dB": the balance between tracks
    float masterDb = 0;                 // "master dB": drive into the master's soft clipper
    float hushS = 0.5f;                 // "hush s": a silence's release, -60 dB in this long (Kerem, Basilica: "smoothness and long releases")
    float returnDb[3] = {};             // "return delay|reverb|feedback dB": the shared buses' level in the mix (their sends unchanged)
    float feeds[kMaxTracks] = {};       // "feed <track> amount": into the feedback bus
    float fbBeats = 0.75f, fbAmount = 0; // "feedback beats amount": its echo time and how much comes round (over 1: it swells and holds)
    InsertDelay delays[kMaxTracks];     // "delay <track> beats feedback mix"
    DriveSpec drives[kMaxTracks];       // "drive <track> amount toneHz"
    // "bus amount toneHz gainDb <track>..." (2026-12-01, the glitch grooves saturated together): those tracks summed, driven
    // as one, then that many dB, into the mix; their sends stay their own
    DriveSpec busDrive;
    uint32_t busMask = 0;
    float busGainDb = 0;
    // "busduck depth", "buslowcut hz": after the bus's drive (Kerem, 2026-12-01: the saturated mids shadowed the bass hits),
    // the bus dips with the kick's duck and loses its lows, so the drive cannot fill them back
    float busDuck = 0, busLowCutHz = 0;
    // "sidechain thresholdDb ratio attackMs releaseMs <track>..." (Kerem, 2026-12-01: "the rhythm and bass in front, other
    // things compressed by these two"): those tracks compressed by the sum of all the others (the key)
    uint32_t scMask = 0;
    float scThresholdDb = -30, scRatio = 4, scAttackMs = 2, scReleaseMs = 150;
    AmpSpec amps[kMaxTracks];           // "amp <track> gain presenceHz mix [tightHz pushDb cabHz thumpDb scoopHz]"
    CrushSpec crushes[kMaxTracks];      // "crush <track> bits hold mix"
    CompSpec comps[kMaxTracks];         // "comp <track> thresholdDb ratio attackMs releaseMs mix"
    float duckDepth[kMaxTracks];        // "duck <track> depth": over the mix stage's own; -1 keeps it
    float lowCutHz[kMaxTracks];         // "lowcut <track> Hz": over the mix stage's own; -1 keeps it
    float pan[kMaxTracks];              // "pan <track> -1..1": over the mix stage's own; below -1 keeps it
    float wobbleHz[kMaxTracks][2] = {}; // "wobble <track> lowHz highHz": the engine's own resonant low-pass, its cutoff the track's filter
    float glideS[kMaxTracks];           // "glide <track> seconds": how fast its filter follows the music (0.25 unless said)
    float releaseS[kMaxTracks] = {};    // "release <track> seconds": a Surge sound's amp envelope lets go at least this slowly
    float sends[kMaxTracks][2];         // "send <track>|all delay|reverb amount": over the scene's sends; -1 keeps them
    float shimmer = 0;                  // "shimmer amount": the reverb also fed an octave up
    std::vector<std::pair<juce::String, juce::String>> reverbParams; // "reverb predelay|size|decay|mod|diffusion|buildup|lf|hf <value with unit>": the room reshaped (Amplimore: a warehouse)
    // Follow (2026-12-13): the song builds as Kerem plays. "live <track> <level> [inMs]": the track sounds from that level
    // up (0 the pad alone .. 5 the whole band), opening on the bar line over inMs (5 unless said); "livethin <track>...":
    // those step back while his drums are dense; "livefollow up2 up3 up4 up5 denseOn denseOff rise": Follow's thresholds
    // (kicks a bar). No "live" line: the song does not follow (every other song).
    int liveLevel[kMaxTracks] = {};
    float liveInMs[kMaxTracks] = {};
    uint32_t liveThin = 0;
    bool follows = false;
    // "kickbass <dB> [drive 0..1] [toneHz]" (Kerem, 2026-12-13: "kick should trigger a good distorted bass sound ... immediate
    // actions"): his kick (input 1) strikes a driven 808 on the chord's root, the moment it lands
    float kickBassDb = -200;
    DriveSpec kickBassDrive { 0.8f, 2500 };
    // "kickbass <dB> <drive> <toneHz> <kickDb>" (Kerem, 2026-12-25: "add good kick for their kick bass, add to it and combine
    // it"): a clean tuned kick drum on the same strike and note, under the driven 808, not through its drive
    float kickHitDb = -200;
    juce::String kickVoice = "internal/808"; // 6th field (2026-12-25, Naga): the struck voice instead of the 808, e.g. internal/modal-log
    int kickVoiceShift = 0;             // 7th field: semitones the voice plays above the E1..D#2 root (the kick drum stays there)
    // "snare <sound> <dB> <mode> [base] [splitDb] [amp 0..1]" (Kerem, 2026-12-19, a trial: "input 2 connected to snare ...
    // I hit a lot to the snare with different velocities"): input 2 plays this sound instead of the drum pad's note.
    // sound: internal/<kind> (as a track's), sfz/..., or a Surge patch. mode: note (the root), chord (root fifth octave),
    // walk (the next note of the chord, as the drum pad), swell (accents only: root and fifth swelling in over a beat).
    // base: the lowest note the root may take; splitDb over the trigger's threshold parts ghosts from accents
    juce::String snareSound;
    float snareDb = -200, snareSplitDb = 10;
    float snareHoldSec = 0; // > 0: every hit holds this long (Amplimore 2026-12-30: one hit, a 6-7 s note)
    // "padmelody" (Kerem, 2026-12-19: "change this snare pads to synth pad logic that plays a long melody and relatively
    // long envelopes for each song"): his snare plays the drum pad's voice as the concert's solo does, the next note of a
    // 32-note melody in the song's key, held and sustained, a long release
    bool padMelody = false;
    int snareMode = 0, snareBase = 48;
    // "hit <kick|snare> <track> <note|fifth|chord|fixed> <base> <beats> <vel> <part name>" (2027-01-02, Amplimore, Kerem:
    // "the synth pad and kick pad I want them to behave different in each part"): in that part his hit plays the song's
    // own track, on the root heard now from base up (fixed: base itself), held that many beats. A part may have several.
    // Once any snare rule exists the snare line's own voice is silent.
    struct HitRule { int pad, track, mode, base; float beats, vel; std::string part; };
    std::vector<HitRule> hits;
    AmpSpec snareAmp { 0, 2500, 0 };
    DriveSpec snareDrive { 0, 2500 }; // "snaredrive amount toneHz"
    Follow follow;
    juce::String padPatch;              // "drumpad gainDb Category/Patch": the Surge sound the drum pad (input 2) plays;
    float padGainDb = 0;
    bool padGainSet = false;            // a 'drumpad' line set the level (with or without a patch)                // none: one of the song's own keys, bells or plucks (Engine::load)
    // Lines: "part gain bright Category/Patch" (a Surge patch, or internal/click|blip|sub),
    // "voices ..." for every track of the voice group, "gain ...", "delay ...".
    juce::String load(const juce::File& file, const std::string& scene = "berlin"); // returns an error or empty
};
juce::File findPalette(const juce::String& name); // sounds/<name>.txt, searched upward from the executable
// Improvisation song k of chain `seed`: its palette (borrowed track by track, src/core/Improv.cpp) written to a temporary file
juce::File writeImprovPalette(uint64_t seed, int k);
// Improvisation's changeover sums two songs, each limited to -1 dBFS on its own; together they passed full scale
// (+0.13 dBFS measured, 2026-11-14). Untouched below -1 dBFS, above it a soft knee that never reaches 0 dBFS.
inline float ceilingClip(float x)
{
    constexpr float k = 0.891f, top = 0.999f;
    const float a = std::abs(x);
    return a <= k ? x : std::copysign(k + (top - k) * std::tanh((a - k) / (top - k)), x);
}
// A song's show for the visuals, through its notes (JSON without the closing brace): what liszt_render writes, and the app sends live
juce::String showHead(const std::string& scene, uint64_t seed, double levelRate, double silence = 0, double seedSeconds = 0, double bridge = 0);

// When each part changes sound, and to which palette entry.
struct SoundChange { int bar, track, entry; };
// Calm sections take darker patches, the peak the brightest; parts change at alternate
// sections and a few bars apart, never all at once. Deterministic per seed.
std::vector<SoundChange> planSounds(const Composer& composer, const Palette& palette, uint64_t seed);

// The engine's own instrument for impulses: no plugin, sample-exact, nothing to detune.
//   click: under note 96 a sine impulse (pitch +36 semitones, up to 15 kHz) decaying in 2-6 ms;
//          from 96 up a noise tick, 1.5 ms
//   blip:  a sine at the note's pitch, 1 ms attack, 30-90 ms decay by velocity
//   sub:   a held sine (and a little of its octave, for small speakers), 40 ms in, 400 ms out
//   snare: a falling tone body and a burst of noise; from note 60 up a short rimshot
//   deep:  struck metal low and long: FM on inharmonic ratios, its brightness fading over a second
//   boom:  a big frame drum and a sub at once: a skin's first three modes (1, 1.59, 2.14), the pitch dropping
//          from a fourth above in 40 ms, a felt mallet's thump, rounded by a soft saturation; long
//   808:   a held, saturated sine with a short pitch punch; a note started while one is held slides there
//   modal-<material>: struck, scraped or shaken objects (wood, log drum, skin, glass, bowl, kalimba,
//          plate, scrape, rattle, chain, crackle): a bank of resonant modes excited by a short noise
//          burst, a noise held while the note is, or bouncing impulses; tuned to the note
class InternalSynth
{
public:
    // 2026-12-01 the glitch palette (after Boom, so the struck path below takes them):
    //   sine:  a pure sine pulse on the note, 1-30 ms (velocity), from the very low to the very high
    //   noise: a noise burst through a band-pass on the note, 2-60 ms
    //   zip:   a sine sweeping onto the note in a few ms, from three octaves above (odd notes: from below)
    //   error: digital garbage, random levels held for a few samples (higher note: faster), 1-8 ms
    //   fold:  a sub strike, wave-folded: its bite fades into the round sine
    //   subhit: a pure sine struck at once, its pitch settling from a fifth above in 15 ms, held while the note is (fading slowly), then released
    //          (0.15-0.45 s); the composer sets the length;
    //          a new hit ends the one before in 5 ms, so the hits never smear (Kerem: "feel the sub more with the sub hits")
    enum Kind { Click, Blip, Sub, Kick, Hat, Clap, Snare, Metal, Zap, None, Deep, Bass808, Modal, Guitar, Boom, Sine, Noise, Zip, Error, Fold, SubHit };
    enum Excite { Strike, Scrape, Rattle, Crackle };
    struct Material { const char* name; std::array<float, 8> ratios; int modes; float tau, damp, exciteMs, slap; Excite excite; };
    void prepare(double sampleRate, Kind kind, const juce::String& material = {});
    void render(const juce::MidiBuffer& midi, float* left, float* right, int numSamples);
    void allOff() { for (auto& v : voices_) v.note = -1; for (auto& st : strings_) st.held = false; }

private:
    struct Voice { int note = -1; double phase = 0, phase2 = 0, phase3 = 0, inc = 0, env = 0, gain = 0, decay = 0, attack = 0, release = 0; double target = 0, glideMul = 1; int glideLeft = 0; float panL = 0.7f, panR = 0.7f;
                    std::array<float, 8> y1 {}, y2 {}, c1 {}, c2 {}, gin {}; int modes = 0; float exc = 1, excTarget = 1, maxTau = 0, nextImp = 0, impGap = 0; bool noise = false, held = false; float lastNoise = 0, lastNoise2 = 0; int64_t age = 0; };
    void start(int note, float velocity);
    void stopNote(int note);
    void run(float* l, float* r, int from, int to);
    void startModal(Voice& v, int note, float velocity);
    void runModal(Voice& v, float* l, float* r, int from, int to);
    std::array<Voice, 64> voices_;
    // The guitar: plucked strings (Karplus-Strong, a fractional allpass keeping the pitch exact),
    // two for every note, one each side, as a rhythm part is doubled: played twice, not detuned.
    // A velocity under .5 is palm-muted. A fifth or a twelfth over a sounding root is tuned pure (3:2).
    struct Str { std::vector<float> buf; int len = 1, w = 0, wait = 0, repick = 0, note = -1, side = 0; float repickVel = 0; bool repickPalm = false; float a = 0, apX = 0, apY = 0, lpX = 0, g = 0, gOff = 0, s = .3f, hz = 0, dcX = 0, dcY = 0, env = 0;
                 bool held = false; int64_t age = 0; };
    std::vector<Str> strings_;
    void startGuitar(int note, float velocity);
    void pluck(Str& st, float velocity, bool palm, float pick);
    void runGuitar(float* l, float* r, int from, int to);
    const Material* material_ = nullptr;
    double sr_ = 48000;
    Kind kind_ = Click;
public:
    double holdTau = 0; // subhit: the held fade's time constant, 0 = by velocity (internal/subdrop: 3 s, Amplimore's drop)
private:
    uint32_t seed_ = 12345;
    int flip_ = 0;
};

// The cut (2026-12-01, the glitch songs; Kerem: Qebrus's "volume/cut knob freakery"): a track's sound itself cut, to the
// sample, by the composer's Cut events, before its echo (so a cut's echoes ring on). It keeps the last two seconds:
//   Open     as played            Mute     silence
//   Repeat   the last `amount` beats looped (a buffer repeat: a 1/16 as 1/64s)
//   Reverse  backwards from the cut          Stop     a tape stop, slowing to nothing over `amount` beats
//   Crush    each sample held `amount` samples (the rate down)
// Every change crossfades over half a millisecond: a cut, never a click.
class Cutter
{
public:
    enum Mode : uint8_t { Open, Mute, Repeat, Reverse, Stop, Crush };
    void prepare(double sampleRate) { sr_ = sampleRate; l_.assign(size_t(2 * sampleRate), 0); r_ = l_; w_ = 0; mode_ = Open; fade_ = 1; cmds_.clear(); }
    void cut(int at, uint8_t mode, float amount) { cmds_.push_back({ at, mode, amount }); }
    void process(float* l, float* r, int numSamples, double samplesPerBeat);
    bool idle() const { return mode_ == Open && cmds_.empty() && fade_ >= 1; }

private:
    struct Cmd { int at; uint8_t mode; float amount; };
    std::vector<Cmd> cmds_;
    std::vector<float> l_, r_;
    double sr_ = 48000, read_ = 0, rate_ = 1, rateStep_ = 0;
    int w_ = 0, from_ = 0, len_ = 1, k_ = 0, hold_ = 1;
    uint8_t mode_ = Open;
    float fade_ = 1, lastL_ = 0, lastR_ = 0, xL_ = 0, xR_ = 0, holdL_ = 0, holdR_ = 0;
};

// The ping-pong echo of one track: the dry signal and its echoes, darkened and thinned a
// little each time round so long feedback stays clear instead of muddy.
class FeedbackDelay
{
public:
    void prepare(double sampleRate);
    void set(double seconds, float feedback, float mix, bool throwsOnly = false);
    void process(float* left, float* right, int numSamples);
    void throwFor(int at, int samples) { throwAt_ = at; throwLeft_ = samples; } // in this block, from sample `at`
    void letGo(float to, float step) { fb_ = juce::jmax(juce::jmin(fb_, to), fb_ - step); } // the song's end: ease the feedback down

private:
    std::vector<float> l_, r_;
    int w_ = 0, d_ = 1;
    float fb_ = 0, mix_ = 0, lpL_ = 0, lpR_ = 0, hpL_ = 0, hpR_ = 0, lpA_ = 0.4f, hpA_ = 0.02f;
    bool throwsOnly_ = false;
    float send_ = 1, sendStep_ = 0.01f;
    int throwAt_ = -1, throwLeft_ = 0;
};

// The feedback bus (Kerem's "feedback amount channel"): a ping-pong echo the guitars and the bass
// feed, darker and thinner each time round, through a soft clip, so a feedback over 1 swells into a
// held howl that cannot run away. Only the echoes come out. The mixer page rebuilds it in Web Audio
// from the same numbers (one-pole filters as IIR filters, the clip as a wave shaper).
class FeedbackBus
{
public:
    void prepare(double sampleRate);
    void set(double seconds, float feedback) { d_ = juce::jlimit(1, int(l_.size()) - 1, int(std::lround(seconds * sr_))); fb_ = juce::jlimit(0.0f, 1.5f, feedback); }
    void process(float* left, float* right, int numSamples);
    void letGo(float to, float step) { fb_ = juce::jmax(juce::jmin(fb_, to), fb_ - step); }
    void glideTo(float to, float step) { fb_ += juce::jlimit(-step, step, juce::jlimit(0.0f, 1.5f, to) - fb_); } // the app's slider, no jumps

private:
    std::vector<float> l_, r_;
    double sr_ = 48000;
    int w_ = 0, d_ = 1;
    float fb_ = 0, lpL_ = 0, lpR_ = 0, hpL_ = 0, hpR_ = 0, lpA_ = 0.4f, hpA_ = 0.02f;
    float env_ = 0, envRel_ = 0.9999f; // the loop's level (peak, half-second release): the in-loop limiter
};

// The shared buses. Delay times are set from the tempo when a concert starts.
inline const FxSpec kDelayBus { "Delay", { { "Feedback/EQ Feedback", "68 %" }, { "Feedback/EQ Crossfeed", "35 %" },
                                           { "Feedback/EQ Low Cut", "180 Hz" }, { "Feedback/EQ High Cut", "2200 Hz" },
                                           { "Modulation Depth", "8 cents" }, { "Output Mix", "100 %" } } };
inline const FxSpec kReverbBus { "Reverb 2", { { "Pre-Delay Pre-Delay", "40 ms" }, { "Reverb Room Size", "85 %" },
                                               { "Reverb Decay Time", "7 s" }, { "Reverb Modulation", "60 %" },
                                               { "EQ LF Damping", "10 %" }, { "EQ HF Damping", "65 %" },
                                               { "Output Mix", "100 %" } } };
constexpr float kDelayToReverb = 0.35f;

juce::File findSurgeEffects();
// Sets a parameter from the text Surge displays, then reads it back. Returns an error or empty.
juce::String setParameterText(juce::AudioPluginInstance& p, const juce::String& name, const juce::String& value);
std::unique_ptr<juce::AudioPluginInstance> createSurgeEffect(const FxSpec& spec, double sampleRate, int maxBlock,
                                                             juce::String& error);

juce::File findSurgePlugin();
juce::File findSurgePatch(const juce::String& categoryAndName);

// Loads a Surge XT factory patch (.fxp) into a hosted Surge instance and reads the
// state back to confirm it took. Returns an error, or empty on success.
juce::String loadSurgePatch(juce::AudioPluginInstance& surge, const juce::File& fxp);
// Pure tuning for a loaded patch: one voice per oscillator, no detune or drift, whole-semitone
// oscillators, no chorus-type effects.
void purify(juce::AudioPluginInstance& surge, bool roundTuning = true);

std::unique_ptr<juce::AudioPluginInstance> createSurge(double sampleRate, int maxBlock, juce::String& error);
// Dexed, the free DX7: "dexed/<voice name>" in a palette plays one of its cartridge's voices.
std::unique_ptr<juce::AudioPluginInstance> createDexed(double sampleRate, int maxBlock, juce::String& error);
juce::String loadDexedVoice(juce::AudioPluginInstance& dexed, const juce::String& patch);
bool isDexedSound(const juce::String& patch);
// Any other VST3 synth: "vst/<plugin file name>/<program name or #index>[|Parameter=value...]" in a
// palette (a value is the parameter's 0..1 position, or its text), found in ~/liszt-deps/synths/vst3,
// ~/Music/Lisztmachine/plugins or the standard VST3 folders. A fresh instance per sound.
bool isVstSound(const juce::String& patch);
juce::File findVst(const juce::String& patch);
std::unique_ptr<juce::AudioPluginInstance> createVstSound(const juce::String& patch, double sampleRate, int maxBlock, juce::String& error);
// Sampled instruments: "sfz/<library folder>/<file>.sfz" in a palette, played by sfizz, found under
// the instruments folder (C:/Users/kerem/liszt-instruments, or ~/Music/Lisztmachine/instruments on
// the Mac). Its one parameter, "Expression", is the mod wheel and expression pedal: the dynamics
// crossfade the libraries are built on, moved by the song's filter automation.
bool isSfzSound(const juce::String& patch);
juce::File findSfz(const juce::String& patch);
// minRelease > 0: every note lets go at least this slowly (the palette's "release <track> s", as for Surge)
std::unique_ptr<juce::AudioPluginInstance> createSfz(double sampleRate, int maxBlock, const juce::File& sfz, juce::String& error, float minRelease = 0);
void setOfflineRendering(bool offline); // the renderer: sfizz waits for its disk streaming instead of dropping out

// Lookahead peak limiter. The signal is delayed 1.5 ms so the gain is already down when
// a peak arrives; below the threshold it is exactly unity. (juce::dsp::Limiter was measured
// adding ~5 dB of gain, which is a level control hiding inside a safety stage.)
class PeakLimiter
{
public:
    void prepare(double sampleRate, float thresholdDb, float releaseMs);
    void reset();
    void process(float* left, float* right, int numSamples);
    float maxReductionDb = 0; // deepest gain reduction so far
    int64_t clipped = 0;      // samples the final safety clamp had to touch

private:
    std::vector<float> need_, delayL_, delayR_;
    int look_ = 72, at_ = 0;
    float threshold_ = 0.89f, attack_ = 0.07f, release_ = 0.9998f, gain_ = 1;
};

// RBJ 12 dB/octave high-pass: clears the low end of everything that is not kick or bass.
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void highpass(double sampleRate, double hz, double q = 0.7071);
    void lowpass(double sampleRate, double hz, double q = 0.7071);
    void peak(double sampleRate, double hz, double q, double dB);
    void shelf(double sampleRate, double hz, double dB, bool high); // RBJ shelf, slope 1
    void retune(const Biquad& o) { b0 = o.b0; b1 = o.b1; b2 = o.b2; a1 = o.a1; a2 = o.a2; } // new coefficients, the state kept: no click
    float process(float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
};

// The ears' guard, always on, last before the limiter (Kerem, 2026-11-23: "some harsh upper frequencies are dangerous to
// play loud"): the 2-6 kHz band is pulled down, up to 8 dB, only while it stands out of the mix (more than `threshold`
// dB of the whole), and nothing above 16 kHz reaches the speakers (a fourth-order low-pass: the synths' and the
// shapers' near-ultrasonic tones, which tweeters and ears take worst).
class EarGuard
{
public:
    float threshold = -8.0f;  // Doom and Working Class Curse sit at -10 half the time (their gnarl): only what stands out more
    float cutDb = 0;         // the 2-6 kHz cut now (for the measuring)
    void prepare(double sampleRate);
    void process(float* l, float* r, int n);
private:
    double sr_ = 48000;
    Biquad hp_, lp_, bell_[2], top_[2][2];
    float eBand_ = 0, eAll_ = 0, a_ = 0;
};

// The master bus before the limiter: a gentle stereo-linked compressor (2:1, soft knee) that
// glues the mix, then makeup gain into a tanh soft clipper with its ceiling at -1 dBFS, which
// is where the loudness comes from. ponytail: no oversampling, so a hard drive aliases a little;
// oversample the clipper if the hats ever sound gritty.
// Gnarl without fizz: an asymmetric tanh (odd and even harmonics, like a valve) run at twice the
// sample rate, then a gentle low-pass at the tone frequency, and a DC blocker for the asymmetry.
// The level is held about where it was, so the balance between tracks stays.
class Drive
{
public:
    void prepare(double sampleRate, const DriveSpec& spec);
    bool on() const { return k_ > 1; }
    float process(float x, int channel);

private:
    float k_ = 1, comp_ = 1, lpA_ = 1, bias_ = 0.2f;
    float last_[2] = {}, lp_[2] = {}, dcIn_[2] = {}, dcOut_[2] = {};
    float shape(float x) const { return std::tanh(k_ * x + bias_) - std::tanh(bias_); }
};

// An amplifier and its cabinet, for aggression that still sounds like an instrument: a tight low
// cut and a mid push into two gain stages (the second asymmetric, like a valve), at twice the sample
// rate; then a 4x12 cabinet's curve (a scooped low-mid, a presence peak, the speaker's steep top
// roll-off). The clean low end comes back under it, so the bass and the 808 keep their weight, and
// the level follows the dry track's, so the balance stays.
class Amp
{
public:
    void prepare(double sampleRate, const AmpSpec& spec);
    bool on() const { return spec_.mix > 0; }
    void process(float& l, float& r);

private:
    AmpSpec spec_;
    float g1_ = 1, g2_ = 1, lowA_ = 0, envA_ = 0, envIn_ = 1e-6f, envOut_ = 1e-6f;
    Biquad tight_[2], push_[2], inter_[2], cab_[2][5];
    float last_[2] = {}, low_[2] = {}, lp_[2] = {}, lpA_ = 1;
    float stage(float x, int c);
};

class Crusher
{
public:
    void prepare(const CrushSpec& s) { spec_ = s; levels_ = std::pow(2.0f, s.bits - 1); count_ = 0; }
    bool on() const { return spec_.mix > 0; }
    void process(float& l, float& r)
    {
        if (count_++ % std::max(1, int(spec_.hold)) == 0) { hl_ = std::round(l * levels_) / levels_; hr_ = std::round(r * levels_) / levels_; }
        l += (hl_ - l) * spec_.mix;
        r += (hr_ - r) * spec_.mix;
    }

private:
    CrushSpec spec_;
    float levels_ = 32768, hl_ = 0, hr_ = 0;
    int64_t count_ = 0;
};

// A stereo-linked compressor with a parallel mix: the squashed copy under the dry one ("New York").
class Compressor
{
public:
    void prepare(double sampleRate, const CompSpec& s);
    bool on() const { return spec_.mix > 0; }
    void process(float& l, float& r);
    float maxReductionDb = 0;

private:
    CompSpec spec_;
    float env_ = 0, attack_ = 0, release_ = 0, makeup_ = 1;
};

class GlueBus
{
public:
    void prepare(double sampleRate);
    void reset() { env_ = 0; }
    void process(float* left, float* right, int numSamples);
    float thresholdDb = -18, ratio = 2, makeupDb = 0;
    float maxReductionDb = 0; // the compressor's deepest reduction so far

private:
    float env_ = 0, attack_ = 0, release_ = 0;
};

// The master FX rack (Kerem, 2026-11-11: "a master fx panel ... everything will go through those fx and I can
// adjust ... the feedback of delay"): the whole PA mix, before the glue and the limiter, runs through a drive
// (Decapitator-like: five styles, a low push, tone, auto level, mix, output) and a tempo-synced ping-pong delay whose
// send is high-passed, so the low end stays dry ("1000 Hz cut won't be affected by delay"). The app's knobs write the
// atomics; the audio thread glides to them, so nothing clicks. Every unit starts off. A delay switched off stops
// taking signal and lets its echoes ring out. Last, a four-band EQ for the frequency balance (Kerem: "a master eq
// that I can adjust"): shelves at 100 Hz and 8 kHz, bells at 400 Hz and 2.5 kHz, +-12 dB each.
class MasterFx
{
public:
    enum Param { DriveOn, Drive, Style, Low, Tone, DriveMix, Output, DelayOn, Time, LowCut, Feedback, DelayMix,
                 EqOn, EqLow, EqLowMid, EqHighMid, EqHigh, NumParams };
    static constexpr const char* paramNames[NumParams] = { "DriveOn", "Drive", "Style", "Low", "Tone", "DriveMix", "Output",
        "DelayOn", "Time", "LowCut", "Feedback", "DelayMix", "EqOn", "EqLow", "EqLowMid", "EqHighMid", "EqHigh" };
    static constexpr float eqHz[4] = { 100, 400, 2500, 8000 };
    static constexpr const char* styleNames[] = { "Tape", "Tube", "Overdrive", "Amp", "Fuzz" };
    static constexpr float timeBeats[] = { 0.25f, 0.5f, 0.75f, 1, 1.5f, 2, 4 };
    static constexpr const char* timeNames[] = { "1/16", "1/8", "1/8 dotted", "1/4", "1/4 dotted", "1/2", "1 bar" };
    static constexpr float defaults[NumParams] = { 0, 0.5f, 0, 0.5f, 0, 1, 0, 0, 3, 1000, 0.5f, 0.3f, 0, 0, 0, 0, 0 };
    std::atomic<float> p[NumParams];

    MasterFx() { for (int i = 0; i < NumParams; ++i) p[i] = defaults[i]; }
    void prepare(double sampleRate, int maxBlock);
    // add (the drum pad, Kerem 2026-11-23: "add it"): mixed in after the drive and the delay, so only the EQ shapes it
    void process(float* left, float* right, int numSamples, double bpm, const float* addL = nullptr, const float* addR = nullptr, float addGain = 0);

private:
    double sr_ = 48000;
    float glide_ = 0.001f;
    // glided: drive, low push, tone, drive wet, output gain, delay low cut, delay send, delay mix
    float drive_ = 0.5f, low_ = 0.5f, tone_ = 0, driveWet_ = 0, out_ = 1, cutHz_ = 1000, send_ = 0, delayMix_ = 0.3f;
    float last_[2] = {}, toneLp_[2] = {}, toneA_ = 0, dcIn_[2] = {}, dcOut_[2] = {}, envIn_ = 1e-6f, envOut_ = 1e-6f, envA_ = 0;
    float lowPre_[2] = {}, lowPost_[2] = {}, lowA_ = 0;
    Biquad push_[2], ampTight_[2], ampInter_[2], cab_[2];
    float ic1_[2] = {}, ic2_[2] = {};   // the delay send's high-pass (a state-variable filter, stable while its knob moves)
    FeedbackBus delay_;
    int timeIndex_ = -1;
    double bpm_ = 0;
    std::vector<float> echoL_, echoR_;
    Biquad eq_[2][4];
    float eqDb_[4] = {}; // the bands' gains as they glide (a block at a time)
    float shape(float x, int style, float k, int c);
};
class Engine
{
public:
    Engine();
    ~Engine();

    // Message thread. Creates two Surge instances per part and the shared buses.
    juce::String load(double sampleRate, int maxBlock, const Palette& palette);
    // Message thread. A new concert from this seed, from bar 0 or from any later bar.
    // play = false: everything made ready (the composer, the first sounds loaded) but silent until go()
    void start(uint64_t seed, int startBar = 0, bool play = true);
    void go() { panic_ = true; playing_ = true; }
    // Any thread: the whole song fades to silence over that many seconds (the concert's long change: the old song leaves
    // the bed to the new one's Seed and Kerem's drums; both at full level summed into the ceiling, 2026-11-22)
    // -60 dB over `seconds`, exponential: down 10 dB in its first sixth (an equal-power fall stayed full too long, and the
    // two songs still touched the ceiling)
    void fadeOut(double seconds) { fadeStep_ = float(std::exp(std::log(0.001) / juce::jmax(0.01, seconds * sampleRate_))); }
    // Audio thread: go(), `delay` samples into the coming block (the whole concert starts each song on the sample its
    // click lands on)
    void goIn(int64_t delay) { pos_ -= delay; go(); }
    int64_t position() const { return pos_; } // audio thread
    // The whole concert's click (Kerem, 2026-11-04: "so abrupt ... I adapt to the tempo shift before the next song starts";
    // in the app 2026-11-15): over this song's last 12-24 s the click glides to the next song's tempo, a whole number of
    // bars, landing on its first beat at `landSec` (this song's time). The song does not finish before then. Message
    // thread, once, while it plays.
    // Improvisation (Kerem, 2026-11-18: "30 seconds or so between songs ... the metronome slowly transforms") glides over
    // 24-40 s instead, across the overlap of this song's Release and the next one's Seed.
    void glideClick(double nextBpm, double landSec, double minSec = 12, double maxSec = 24);
    bool gliding() const { return glideN_.load() > 0; }
    std::atomic<int64_t> clickFrom { 0 }; // no click before this sample (the next song's Seed: the old song's glide clicks)
    int64_t landing() const { return holdUntil_.load(); } // the sample the next song's beat 0 falls on
    // The drum pad on input 2 (Kerem, 2026-11-15): each hit plays one note of the chord sounding now; successive hits
    // climb the chord. 2026-11-20 (Kerem: "shorter notes, not plucks, short but decay sustained ... a little different
    // than the songs synths so they are noticeable"): its own struck voice in every song, ringing out. Any thread.
    void padHit(float velocity) { padHit_ = juce::jlimit(0.05f, 1.0f, velocity); }
    // Follow (palette "live" lines): a hit Kerem played, on the audio thread before render(). The kick also ducks the
    // mix as the composer's ghost kick does in other songs; the drum pad only counts as playing.
    void liveHit(float velocity, bool kick) { if (kick) liveKick_ = juce::jmax(liveKick_, juce::jlimit(0.3f, 1.0f, velocity)); ++liveHits_; ++liveNew_; }
    bool follows() const { return palette_.follows; }
    bool snares() const { return palette_.snareDb > -100; }
    bool kickBass() const { return palette_.kickBassDb > -100; }
    bool padMelody() const { return palette_.padMelody; }
    void routeHits(float kickVel, int bar); // the palette's hit rules (audio thread)
    void snareHit(float dbOver) { snareDbOver_ = juce::jmax(snareDbOver_, juce::jmax(0.01f, dbOver)); } // audio thread
    std::atomic<int> followLock { -1 };   // -1: the song follows his drums; 0..5: it holds that level (the lock switch)
    std::atomic<int> followLevel { 0 }, followHits { 0 }; // the level now, the last beat's hits (for the page)
    std::atomic<float> followAvg { 0 };
    std::atomic<bool> followDense { false };
    std::atomic<int> padStruck { 0 };      // notes struck since the app last read it (exchange(0)), the last one's note
    std::atomic<int> padStruckNote { 60 };
    double measPadSq = 0, measKickSq = 0;  // offline only (the renderer's gain-staging meter): the drum pad's and the kick bass's energy, left channel, as mixed
    juce::String padInfo() const { return pad_.patch.isEmpty() ? juce::String("no sound") : pad_.patch + pad_.info + (pad_.plugin ? "" : " (not loaded)"); } // which sound, and anything its envelope refused
    std::atomic<float> padLevel { 1.0f }; // the app's pad volume (gain)
    // Audio threads: the tracks render on a few realtime threads besides the audio thread (2026-11-22: one core was not
    // enough for Hollow Wake on the Mac mini, 13 dropouts); false: all on the calling thread (the renderer's --serial)
    bool parallel = true;
    // Message thread, before start(): the concert's options for this song's composer (makeComposer)
    double silence = 0, seedSeconds = 0, bridge = 0;
    // Message thread: the audio device's workgroup, which the helper threads join (Apple Silicon schedules them with the
    // audio thread, on the performance cores)
    static void setAudioWorkgroup(juce::AudioWorkgroup workgroup);
    double trackMaxMs[kMaxTracks] = {};   // audio thread: each track's slowest block in ms (read after a render)
    std::atomic<double> padSq { 0 };      // the pad's sum of squares, both channels, for measuring its level
    std::atomic<int64_t> padN { 0 };
    // Set by a caller that loads off the message thread (the app's next Improvisation song): every plugin is made and
    // given its sound inside it, so it can take the message manager's lock for just that long.
    std::function<void(const std::function<void()>&)> onMessageThread;
    std::string scene = "berlin"; // which composer start() uses: the palette's scene
    float feedbackOverride = -1;  // >= 0: every track's echo feeds back this much (the app's control, the renderer's --feedback)
    std::atomic<float> feedbackBus { -1 }; // >= 0: the feedback bus's amount, live (the app's slider, 0 to 0.8); -1: the palette's
    bool hasFeedbackBus() const { for (float f : palette_.feeds) if (f > 0) return true; return false; }
    void stop();
    // Message thread, often (a timer): loads each part's next sound into its idle instance
    // ahead of the change. The audio thread never waits for this; a sound not ready in
    // time is skipped and counted in missedChanges.
    void service();
    juce::String currentPatch(int track) const;
    const std::vector<SoundChange>& soundPlan() const { return plan_; }
    const Palette& palette() const { return palette_; }

    // Audio thread. Channels 0/1 are the PA mix; 2/3, when present, carry the click.
    void render(float* const* out, int numChannels, int numSamples);

    const Composer* composer() const { return composer_.get(); }
    bool isPlaying() const { return playing_.load(); }
    bool isFinished() const { return finished_.load(); }
    int64_t preRollSamples() const { return int64_t(0.05 * sampleRate_); }
    juce::String delayDescription() const; // "1/8. · 0.39 s | 1/4 · 0.52 s"

    std::atomic<int> bar { 0 };
    std::atomic<double> seconds { 0 }; // playhead
    std::atomic<float> peakPre { 0 }, peakPost { 0 }; // master, before and after the limiter
    struct Meter { std::atomic<float> peak { 0 }; std::atomic<double> sumSquares { 0 }; std::atomic<int64_t> samples { 0 }; };
    Meter meters[kMaxTracks];
    Meter delayMeter, reverbMeter; // what the shared buses return to the mix
    bool effects = true;           // false: no delay or reverb (the renderer's --dry)
    std::atomic<int> changesMade { 0 }, missedChanges { 0 };
    float clickLevel = 0.5f;
    // the click also on outputs 1/2 (Kerem, 2026-11-14: rehearsing without the in-ear outputs, the click must come
    // from the same clock as the music), a little lower than on 3/4
    std::atomic<bool> clickToMain { false };
    PeakLimiter limiter;
    GlueBus glue;
    EarGuard guard;
    MasterFx masterFx;             // the app's master FX panel: the whole PA mix, before the glue
    Drive busDrive_;               // the palette's bus (Palette::busDrive)
    Biquad busHp_[2];
    juce::AudioBuffer<float> scBuf_, keyBuf_; // the sidechain's compressed tracks and its key, summed
    float scEnv_ = 0;
    std::vector<float> scGain_; // this block's sidechain gain, for the reverb's return too
    juce::AudioBuffer<float> busBuf_;
    bool mixStage = true;          // false: no ducking, low cuts, width or glue (the renderer's --raw)
    uint32_t enabledTracks = 0xFFFFFFFF; // bit per track; the renderer's --solo
    float* const* stemOut = nullptr;     // the renderer's --stems: 2 channels per track, then the delay and the reverb returns, before the glue

private:
    // Each part has two instances: one live, the other loading the next sound or ringing out.
    enum SlotState { Idle, Loading, Ready, Live, Tail };
    struct Slot
    {
        std::unique_ptr<juce::AudioPluginInstance> plugin;
        juce::AudioProcessorParameter* cutoff = nullptr;
        float cutoffBase = 0.5f, gain = 1;
        int entry = -1;
        bool dexed = false;            // the instance is Dexed, not Surge
        juce::String sfz;              // the instance is sfizz playing this file
        std::atomic<int> state { Idle };
        int64_t quiet = 0, tailed = 0; // samples of silence, and in all, while ringing out
        int64_t releaseAt = -1;        // the old sound lets go of its held notes here: a crossfade
        bool releasing[128] = {};
        juce::MidiBuffer midi;
    };
    struct TrackState
    {
        Slot slots[2];
        std::atomic<int> live { 0 };
        float filterTarget = 0, filterNow = 0, glide = 0.25f;
        float wobLo = 0, wobHi = 0, wobCut = 0, wobS1[2] {}, wobS2[2] {}; // the wobble filter (palette `wobble`), its state
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> gain;
        juce::AudioBuffer<float> buffer;
        float held[128] = {}; // velocity of each note sounding now, 0 when off
        int64_t hitEnd[128] = {}; // the tick a routed hit's note ends (routeHits), -1 once the song strikes that pitch again
        std::vector<SoundChange> changes;
        std::atomic<size_t> nextChange { 0 };
        bool internal = false;      // the engine's own instrument, not Surge
        InternalSynth synth;
        FeedbackDelay echo;
        bool hasEcho = false;
        Cutter cutter;
        float trim = 1;             // the track's balance gain
        // The mix stage: how deep the kick ducks it, its stereo width (0 mono, 1 as played),
        // its pan gains and its low cut.
        float duck = 0, width = 1, panL = 1, panR = 1;
        bool lowCut = false;
        Biquad hp[2];
        Drive drive;
        Amp amp;
        Crusher crush;
        Compressor comp;
        // The widener: the track's mid, delayed a few ms and high-passed, added as side. Mono
        // sum unchanged, low end stays centred.
        std::vector<float> wide;
        int wideAt = 0;
        float wideAmount = 0, wideLp = 0;
        juce::AudioBuffer<float> mix; // the track's slots summed, before the mix stage; after it, what goes to the buses
        std::vector<float> gains;     // this block's gain curve (each track its own: the tracks render in parallel)
        bool out = false;             // this block's sound is in `mix`, ready to be summed
        float cost = 0;               // how long it takes, smoothed (the heaviest are started first)
        float liveG = 1, liveTo = 1, liveNext = 1; // Follow's gate: now, its target, the target from this block's bar line
    };
    int liveHits_ = 0;   // hits in the beat so far (audio thread)
    int liveNew_ = 0;    // hits since the last block (audio thread): the first out of silence opens level 1 at once
    InternalSynth kickBass_, kickHit_;
    Drive kickDrive_;
    juce::MidiBuffer kickBassMidi_;
    std::vector<float> kickBassBuf_[4]; // 0-1 the 808, 2-3 the kick drum
    int kickBassNote_ = -1, kickVoiceNote_ = -1;
    juce::MidiBuffer kickVoiceMidi_;
    int64_t kickBassLeft_ = 0;
    InternalSynth snareSynth_;
    std::unique_ptr<juce::AudioPluginInstance> snarePlug_;
    juce::AudioBuffer<float> snarePlugBuf_;
    int snareWalk_ = 0;
    float snareEnv_ = 1, snareEnvInc_ = 0; // the swell: the voice's level rising to 1
    float snareVel_ = 1, snareVelTo_ = 1;  // a sampled or Surge voice's level by the hit (their own velocity barely moves them)
    Amp snareAmp_;
    Drive snareDrive_;
    std::unique_ptr<juce::AudioPluginInstance> kickPlug_; // the kick's sampled voice (kickbass ... sfz/...)
    juce::AudioBuffer<float> kickPlugBuf_;
    juce::MidiBuffer snareMidi_;
    std::vector<float> snareBuf_[2];
    int snareNotes_[3] = { -1, -1, -1 };
    int64_t snareLeft_ = 0;
    float snareDbOver_ = 0; // the hit in this block, dB over the trigger's threshold (0: none)
    int rootNow() const;    // the root heard now, a pitch class (-1: none)
    float liveKick_ = 0; // a kick waiting to duck the next block
    int liveAt_ = -1;    // this block's bar line (a sample in it), -1: none
    Follow follow_;
    juce::String loadInto(Slot& slot, int track, int entry);
    void guarded(const std::function<void()>& f) { if (onMessageThread) onMessageThread(f); else f(); }
    void changeSound(int track, int at);

    void renderChunk(float* const* out, int numChannels, int offset, int len);
    void renderClick(float* const* out, int numChannels, int offset, int len);
    int64_t sampleOf(int64_t tick) const { return std::llround(double(tick) * samplesPerTick_); }

    double sampleRate_ = 48000;
    int maxBlock_ = 512;
    TrackState tracks_[kMaxTracks];
    int numTracks_ = 4;
    Palette palette_;
    std::vector<SoundChange> plan_;
    std::unique_ptr<juce::AudioPluginInstance> delay_, reverb_;
    juce::AudioBuffer<float> delayBus_, reverbBus_, fbBuf_;
    FeedbackBus fbBus_;
    Biquad reverbLowCut_[2]; // the reverb's lows smear the kick and the bass, and spread them wide
    // The shimmer: what goes into the reverb, also an octave up (fed back from the reverb's output it ran
    // away: a 7 s reverb gains more than the loop can lose)
    struct OctaveUp
    {
        std::vector<float> buf;
        int at = 0, n = 1;
        float phase = 0, lp = 0;
        void prepare(double sampleRate) { n = int(0.06 * sampleRate); buf.assign(size_t(n + 2), 0); at = 0; phase = 0; lp = 0; }
        float process(float x);
    } octaveUp_[2];
    juce::MidiBuffer noMidi_;
    float delaySeconds_[2] = { 0, 0 }; // left, right: shown with their bar division

    juce::SpinLock lock_;
    std::unique_ptr<Composer> composer_;
    std::vector<Event> events_;
    size_t head_ = 0;
    int nextBar_ = 0;
    int64_t pos_ = 0, endSample_ = 0, quiet_ = 0; // quiet_: samples of silence after the last bar
    double samplesPerTick_ = 1;
    std::atomic<bool> playing_ { false }, finished_ { false }, panic_ { false };
    static constexpr int kMaxGlide = 256;
    int64_t glideAt_[kMaxGlide] = {}; // the glide's clicks (samples), beat glideJ_ on
    int glideJ_ = 0, glideI_ = 0;
    std::atomic<int> glideN_ { 0 };
    std::atomic<int64_t> holdUntil_ { 0 };
    struct PadVoice
    {
        std::unique_ptr<juce::AudioPluginInstance> plugin;
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> buf;
        float gain = 1;
        int note = -1, count = 0;
        int64_t left = 0; // samples until the note lets go
        juce::String patch, info;
        // the concert's drum solo (Kerem, 2026-11-26: "the tails longer, still with this attack, sustain and decay like
        // 2 secs ... a melody, long like 32 notes, rather than a scale"): its own melody and a held, sustained note
        std::array<int, 32> melody {};
        int melodyAt = 0;
        juce::AudioProcessorParameter* sustain[2] = {};
        float sustainNormal[2] = {}, sustainSolo[2] = {};
        bool soloEnv = false;
    } pad_;
    int64_t soloEnd_ = 0; // the sample the concert's opening Solo ends (0: no solo)
    juce::Reverb padVerb_; // the pad's own room (2026-11-25: the patch's echoes off, "one, more reverby synth")
    std::atomic<float> padHit_ { 0 };
    std::atomic<float> fadeStep_ { 0 }; // the fade's factor per sample (0: none)
    float fade_ = 1;
    int padMask_ = 0; // the chord's pitch classes, bit per class: the last one heard (the key's tonic and fifth before any)

    int kickTrack_ = -1;           // its notes duck the others
    float duckEnv_ = 0, duckTarget_ = 0, duckDecay_ = 1;
    int duckRamp_ = 0;
    std::vector<float> duckCurve_;
    float hush_ = 1, hushTarget_ = 1;               // the whole mix, tracks and returns: 0 at a stop's silence
    bool hushSoft_ = false, hushSoftNext_ = false;   // a soft silence (pitch bit 4): the kept tracks further down
    uint32_t hushKeep_ = 0, hushKeepNext_ = 0;      // the tracks a part change's silence leaves sounding (a bit each)
    bool hushTails_ = false, hushTailsNext_ = false; // the silence lets the echoes and the reverb ring on (only the playing stops)
    std::vector<float> hushCurve_, ringCurve_;      // the silence; its slower twin for the tails that ring through it
    float ring_ = 1;
    std::vector<std::pair<int, float>> hushAt_;    // this chunk's hush events: sample, target
    std::vector<std::pair<int, float>> kickHits_; // this chunk's kicks: sample, velocity

    double clickPhase_ = 0, clickFreq_ = 0, clickEnv_ = 0;
};

} // namespace liszt
