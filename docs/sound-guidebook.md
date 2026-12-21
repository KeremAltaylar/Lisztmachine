# Sound Design Guidebook: electronic, experimental, distortion

Claude's own reference for Lisztmachine's music, BreakMachine and any instrument in the studio. Started 2026-12-20 at
Kerem's request: "a guide book for musical genres, especially electronic, experimental and distortion-based ... every
technique, modulation method, synthesis method, sound aesthetic trick, good balance and impressive sound design tools".
Companion to `av-guidebook.md`. Read it before writing a song, a voice or an effect. Tags: **[used]** in our code,
**[approved]** Kerem liked it, **[rejected]** he said no, **[candidate]** researched, not built. Where a fact comes from
my own knowledge rather than a source found in the search, it says **(knowledge)**.

---

## 0. Our standing rules (they override everything below)

From the [[audio-quality-bar]] memory and Kerem's verdicts:
1. Timing first: sample-accurate scheduling, tempo error 0.00 %, every rate a bar division.
2. No clicks, no clipping: every gain change ramped, releases exponential to silence.
3. Effects default dry, every effect has a mix.
4. Silence makes a part change land (see `lisztmachine-transitions` memory: Stop / Pickup / Echo / Hole / Thin).
5. His kit drives the song: input 1 kick → distorted sub bass (kept, "kicks are working very good"), input 2 snare →
   the drum pad's long melody. Don't stack more on top unless asked ("dont add anything").
6. Don't render to check unless he asks; he listens on the Mac.

---

## 1. Synthesis methods

### 1.1 Subtractive (East Coast) **[used]**
Rich oscillator (saw, square, noise) → resonant filter → amplifier, shaped by envelopes. The default for pads and bass.

### 1.2 FM (Chowning 1973) **[used]** (Surge FM patches, DX EP)
Carrier c modulated by modulator m with peak deviation D; index `I = D / m`. Sidebands at `c ± k m`, amplitudes from
the Bessel functions `J_k(I)`; about `I + 1` significant sideband pairs. Ratios: integer c:m = harmonic (1:1 saw-like,
1:2 square-like), non-integer = inharmonic (bells, metal). Percussion: a sharp rise in index at the attack, slower
decay (bright onset darkening, like a real struck body).
Source: [Chowning 1973](https://web.eecs.umich.edu/%7Efessler/course/100/misc/chowning-73-tso.pdf),
[CMU FM](https://www.cs.cmu.edu/~music/icm-online/readings/fm-synthesis/index.html),
[Sound On Sound](https://www.soundonsound.com/techniques/introduction-frequency-modulation).

### 1.3 West Coast (Buchla) **[candidate]**
Complex oscillator (FM between two oscillators) → **wavefolder** (instead of a filter: folds the wave back on itself as
the drive rises, adding harmonics in a bright, vocal sweep) → **low-pass gate** (a vactrol: one control opens level and
tone together, with a natural exponential decay: "woody, rubbery, natural", plucks, congas). A strike of a vactrol
LPG is the most organic percussive voice there is.
Wavefolder (knowledge): `y = sin(drive * x)` or a triangle fold `y = 4|frac(x/4 + .25) - .5| - 1` on `drive*x`;
oversample or ADAA (it aliases hard).
Source: [Perfect Circuit LPG](https://www.perfectcircuit.com/signal/what-is-a-lowpass-gate),
[West Coast](https://www.perfectcircuit.com/signal/what-is-west-coast-synthesis),
[McGill LPG report](https://www.music.mcgill.ca/~gary/courses/projects/618_2018/rohs/MUMT618_Buchla_LPG_Report.pdf).

### 1.4 Phase distortion (Casio CZ) **[candidate]** (knowledge)
Read a sine through a bent phase ramp: the bend point sweeps from sine to saw/pulse-like without a filter. Cheap,
alias-friendly, an envelope on the bend = a filter sweep.

### 1.5 Granular / microsound **[used]** (Fieldscape, PaulXStretch bed)
Grains 1-100 ms, windowed. Density (grains/s) sets transparency: sparse = pointillist, dense = a cloud; synchronous
(fixed spacing, a pitched buzz at high rates) vs asynchronous (random spacing, "spray": clouds). Position jitter,
pitch jitter, grain size and window shape are the main controls. Short grains = fragmented, long = smooth.
Source: Roads, *Microsound* (MIT 2001); [From Grains to Forms](https://static1.squarespace.com/static/5ad03308fcf7fd547b82eaf7/t/5b759ff90e2e728f3ada974b/1534435337367/From+grains+to+forms.pdf),
[Perfect Circuit](https://www.perfectcircuit.com/signal/microsound), [Truax](https://www.sfu.ca/~truax/gran.html).

### 1.6 Physical modelling **[candidate]**
- Karplus-Strong: a noise burst into a delay line of length `fs / f0` with a lowpass in the feedback: plucked strings.
  Driven continuously it becomes a resonator: limit the feedback gain. Delay and comb lengths in simple ratios give the
  most interesting tones.
- Digital waveguides (J. O. Smith), modal synthesis (a bank of decaying resonant bandpasses = a struck body: bells,
  plates, bowls; excite with the kick for a tuned drum).
- STK has open C++ models (flute, clarinet, bowed, plucked).
Source: [Stanford Resonarium](https://web.stanford.edu/~gns/resonarium.pdf), [SFU waveguides](https://www.sfu.ca/sonic-studio/WSPDatabase/AnalysisDVD/Resonance%20Exs/reson5.html),
[CMU commuted synthesis](https://www.cs.cmu.edu/~15322/book/ch12/02.html).

### 1.7 Sampling and SFZ **[used]** (58 SFZ instruments, Instrument Pool)

### 1.8 Spectral (phase vocoder) **[used]** (PaulXStretch in Fieldscape)
STFT → edit magnitudes/phases/frame timing → resynthesise. Freeze (hold one frame forever: an infinite sustain),
time-stretch, spectral blur, cross-synthesis. PaulStretch randomises phase: smooth extreme stretching, bad at
compression; onsets smear unless the phase is locked (Laroche-Dolson).
Source: [Phase vocoder](https://www.wikipedia.org/wiki/Phase_vocoder), [CCRMA](https://ccrma.stanford.edu/~castelli/phase_vocoder.html),
[Bernardini](https://www.cs.princeton.edu/courses/archive/spring09/cos325/Bernardini.pdf).

---

## 2. Distortion (the heart of the distortion genres)

### 2.1 Types and character (knowledge + sources)
| Shaper | Formula | Character |
|---|---|---|
| soft clip (tanh) | `tanh(g x)` | warm, odd harmonics, tape/tube-like when driven gently |
| hard clip | `clamp(g x, -1, 1)` | buzzy, aggressive, aliases worst |
| asymmetric (tube) | bias before tanh, `tanh(g x + b) - tanh(b)` | even harmonics, "fat", DC to remove |
| wavefolder | see 1.3 | metallic, vocal sweeps |
| bitcrush / sample-rate reduce | quantise amplitude / hold samples | lo-fi grit, digital aliasing on purpose |
| rectify | `abs(x)` | octave up, ring-mod-like |
| tape | soft clip + slight HF loss + wow/flutter | warmth; the dub echo |

### 2.2 Aliasing: the one thing that makes digital distortion sound cheap
Nonlinearities create harmonics above Nyquist that fold back as inharmonic garbage. Fixes:
- **Oversampling** (2-8x): classic, costly, improves only linearly with the ratio.
- **ADAA** (antiderivative antialiasing, Parker et al. 2016): `y[n] = (F(x[n]) - F(x[n-1])) / (x[n] - x[n-1])` with F
  the antiderivative of the shaper (fallback to f at the midpoint when the step is tiny). Best with at least 2x
  oversampling. For tanh, F = log(cosh x).
Source: [Jatin Chowdhury ADAA notebook](https://ccrma.stanford.edu/~jatin/Notebooks/adaa.html),
[DAFx polynomial waveshapers](https://dafx.de/paper-archive/details/cu51KU_JsiXj1cvMi-2DOw).

### 2.3 Craft rules **[used]** (glitch songs: clean sub, hot mids)
- **Distort the mids, keep the sub clean**: split ~120 Hz, distort above, keep a clean sine below (our glitch songs
  do this; Kerem kept it). Multiband distortion on kicks gives the "breathing, knocking" Berghain kick.
- Filter before (sets what distorts) and after (tames the fizz, often a lowpass 6-10 kHz).
- Parallel distortion (wet mix) keeps the transient.
- Drive into the shaper, then compensate the output so louder ≠ "better".
- Distortion stacks: several gentle stages sound richer than one hard stage.

---

## 3. Modulation

| Method | What | Use |
|---|---|---|
| LFO, tempo-synced | bar divisions only (our rule) | filter breathing, tremolo, pan |
| Envelopes | ADSR; exponential curves sound natural | everything; FM index envelope = bright attack |
| Sample & hold | random steps at a rate; noise source = chaos, LFO source = repetitive | the classic random filter |
| Smoothed random / drift | slewed S&H | analogue drift, slow evolution |
| Chaos (Lorenz, NLC Sloth) | ODE attractors: never repeats, never jumps | long-form evolution of a drone |
| Audio-rate (cross-mod) | modulator at audio rate: FM, ring mod, filter FM | metallic, growl |
| Velocity → timbre | harder = brighter, not only louder | **[used]** kick bass velocity, pad velocity |
| Macro | one knob moves many targets | performance |
| Euclidean rhythms (Toussaint 2005, knowledge) | k onsets spread as evenly as possible over n steps (Bjorklund) | generative grooves: E(3,8) tresillo, E(5,8), E(7,16) |
Source: [Sweetwater S&H](https://www.sweetwater.com/insync/a-simple-guide-to-modulation-sample-and-hold/),
[Sound On Sound S&H](https://www.soundonsound.com/techniques/sample-hold-sample-rate-converters-1),
[VCV community: movement without LFOs](https://community.vcvrack.com/t/what-are-your-favorite-techniques-for-creating-movement-without-lfos/24530).

---

## 4. Genres: what makes each one

### 4.1 Techno / industrial techno
- Kick + **rumble**: a second, longer kick through a long wet reverb, lowpassed (resonance pushing the low mids),
  distorted, sidechained to the kick so it pumps and the kick cuts through. Sidechain the rumble from the dry kick.
- 909/808 sources; multiband distortion on the kick. Hypnotic repetition, change by filter and processing, not notes.
Source: [Attack: Berghain kicks](https://www.attackmagazine.com/technique/tutorials/processing-berghain-kicks-with-multiband-distortion/),
[MusicRadar rumble](https://musicradar.com/how-to/rumbling-techno-kick), [Bonedo](https://www.bonedo.de/artikel/bass-drum-rumble-rattle-for-techno),
[Ableton: the kick](https://www.ableton.com/en/blog/drop-it-kick-electronic-music/).

### 4.2 Dub techno
Minor-triad chord stabs into a tape-style delay with a **bandpass (~450 Hz) in the feedback path**, its cutoff on an
LFO, so every repeat changes colour; feedback 90 %+ self-oscillates into new tones (ride it, then pull it back).
Gentle tape saturation before the delay (warmth, not distortion); reverb *is* the sound; vinyl crackle, bit reduction.
Source: [Attack: Basic Channel style](https://www.attackmagazine.com/technique/beat-dissected/basic-channel-style-dub-techno/),
[dub delays](https://www.attackmagazine.com/technique/tutorials/creating-dub-delays-with-standard-plugins/),
[dub chords](https://www.attackmagazine.com/technique/synth-secrets/dub-techno-synth-chords/).

### 4.3 Glitch / IDM **[used]** (glitch songs, Glitch Noir)
Bitcrush and sample-rate reduction; buffer stutter / beat repeat (grid-synced: off-grid chops sound like mistakes);
granular scatter of position and pitch; reverse; micro-edits; **resample between passes** (each generation adds
detail you could not plan).
Source: [NI glitch](https://www.native-instruments.com/blogs/blog/glitch-effects), [MusicRadar resampling](https://musicradar.com/tuition/tech/how-to-create-glitch-effects-using-resampling-techniques-618299),
[MusicRadar glitch](https://www.musicradar.com/tuition/tech/10-steps-to-producing-perfect-glitch-607389).

### 4.4 Noise / harsh noise / power electronics
Mixer feedback loops (no-input mixing: Merzbow made "synth-like noise" from mixer feedback), tape loops, contact mics,
layered distortion into a dense wall; extremes of frequency and volume; harsh noise wall = one static mass, no
events. Even so: well recorded and controlled. For us: a feedback loop with a limiter and an EQ in it is a playable
instrument.
Source: [Roland: Merzbow](https://articles.roland.com/a-few-minutes-with-merzbow/), [Harsh noise](https://en.wikipedia.org/wiki/Harsh_noise),
[MusicRadar: noise creatives](https://www.musicradar.com/music-tech/we-speak-to-the-noise-music-creatives-pushing-out-at-the-extremes-of-sound-its-somehow-a-kind-of-fetish).

### 4.5 Ambient / drone (knowledge + Fieldscape experience)
Long tones, slow modulation (chaos/drift), extreme stretch, freeze, long reverbs, tape. The motion is in the timbre.

### 4.6 Drum & bass / jungle **[used]** (BreakMachine)
Chopped breaks, Reese bass (detuned saws, distorted mids, clean sub), multiband compression on the sub (3-4 dB).

---

## 4.7 Ritual rhythm and form (West African ensembles, trance rites) **[rejected for Naga 2026-12-21]** ("I didn't like the new things at all": the old score is back; knowledge kept)
- **A ritual's arc.** A Gnawa lila is a strictly encoded sequence of suites, and its music follows the stages of the
  trance: the motifs vary and escalate to a new level at each stage until the participants are cleansed
  ([Sum 2013, African Music](https://journal.ru.ac.za/index.php/africanmusic/article/view/1915), [Gnawa](https://en.wikipedia.org/wiki/Gnawa_music)).
  Form = stages of one process, not verse/chorus. Naga: Confession → Penance → Trial → Absolution (silence) →
  Catharsis (4/4 party) → Ecstasy (12/8, the shaker doubling) → Ashes.
- **Timeline + roles.** A bell timeline anchors; dundun/sangban/kenkeni interlock; the lead drum calls, the ensemble
  answers, and a signal (the call) marks every transition ([Rochester](https://sas.rochester.edu/mur/ensembles/westafricandrummingensemble),
  [Jacoby, Polak, London, Malian jembe](https://pmc.ncbi.nlm.nih.gov/articles/PMC8380984)). Naga: a unison call ends each stage; in the party
  the djembe calls every fourth bar (first half) and the whole ensemble answers (second half).
- **Two beat-spans at once.** Ghanaian groove phrases along the 6- and 8-pulse cycle simultaneously (Stover's beat-span
  theory, [Oslo thesis](https://duo.uio.no/handle/10852/90633)). Naga's Trial: sangban and dundun group the 12 pulses in
  fours (3 per bar) against the dance's sixes.
- **Non-isochronous pulse, not "swing".** Mande pulses are unequal by design (long-short-medium), not a deviation to
  humanise ([MTO 29.3](https://mtosmt.org/issues/mto.23.29.3/mto.23.29.3.morforddavid.pdf)); random micro-timing ("participatory
  discrepancies") shows weak or no groove effect in listening studies ([Frontiers 2015](https://www.frontiersin.org/journals/psychology/articles/10.3389/fpsyg.2015.01232/full)).
  So: keep the fixed lilt (Naga: .35/.68 of a beat), vary velocity, not timing.
- **Phrase dynamics.** Every 4-bar phrase leans into its last bar (velocity .84 → .9 → .96 → 1): the ear hears the
  phrase as a gesture toward the next downbeat.
- **Silence before the release.** A bar of nothing before the party (the transitions memory: silence makes a change land).

## 5. Balance (mixing and gain staging)

- **Mono below ~120 Hz** (sub, kick): stereo lows cancel across club subs. Width only up top.
- **Kick vs bass** fight at 80-120 Hz: cut ~1-1.5 dB there, give the kick 130-160 Hz; sidechain the bass to the kick.
- **Multiband the sub** to keep its weight even.
- **Loudness**: club masters cluster −6 to −10 LUFS integrated (sources disagree); streaming −14 LUFS, true peak
  ≤ −1 dBTP. For a live concert: headroom, not loudness: keep the master limiter idle most of the time.
- Gain staging in our engine: the renderer meter (`liszt_render`, "gain staging:" line) measures the pad and kick
  levels; level patches with `--audition <patch> 69 --pure`.
Source: [Mastering the Mix LUFS](https://www.masteringthemix.com/pages/how-loud-should-you-master),
[club systems](https://blog.imseankim.com/mix-for-club-sound-systems-dj-production-tips/),
[iZotope dance analysis](https://www.izotope.com/en/learn/dance-electronic-analysis), [NI mastering](https://blog.native-instruments.com/mastering-with-nihil-young/).

---

## 6. Impressive-sound tricks (the short list)

1. Distort the mids, keep a clean sine sub. 2. Bright attack, darker sustain (index/filter envelope).
3. Filter in a delay's feedback path (dub). 4. Sidechain the reverb/rumble to the kick. 5. Resample and re-process.
6. Slight detune and drift on long notes (nothing static). 7. Silence before a drop (our transition rule).
8. Velocity changes timbre, not only level. 9. Oversample/ADAA every shaper. 10. Parallel processing keeps punch.

---

## 7. Tools worth knowing (knowledge)

Surge XT (our pad engine, FM/wavetable/patches), Vital (wavetable), PaulXStretch (spectral stretch), STK (physical
models), JUCE dsp (oversampling, waveshaper, filters), Faust (DSP language → C++), SuperCollider / Max / Pd (generative),
VCV Rack (modular, Lorenz/chaos modules), sfizz (SFZ playback).

---

## 8. Backlog for Lisztmachine

- West Coast voice (complex osc → wavefolder → vactrol LPG) for the snare melody: organic plucks that decay naturally.
- Techno rumble layer behind the kick bass for dark songs (reverb → lowpass → distortion → sidechain).
- Dub delay with a bandpass in the feedback for the pad melody's echoes.
- ADAA on the kick bass distortion if it ever sounds fizzy.
- Modal resonator excited by the kick: a tuned drum body in the song's key.
