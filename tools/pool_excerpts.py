# Short excerpts that bring the 2026-12 pool instruments in one at a time, so each can be told apart by ear.
# Each instrument plays its part as its own render (liszt_render --demo <patch> <wav> <up> <score>), then they are
# mixed here. Writes pool/excerpts/NN <name>.mp3 and pool/excerpts/cues.txt (when each instrument comes in).
#   python tools/pool_excerpts.py [excerpt number...]
import json, os, random, subprocess, sys, tempfile
import numpy as np, soundfile as sf

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RENDER = r'C:\Users\kerem\build\Lisztmachine\liszt_render_artefacts\Release\liszt_render.exe'
OUT = os.path.join(ROOT, 'pool', 'excerpts')
MAN = json.load(open(os.path.join(ROOT, 'pool', 'manifest.json'), encoding='utf-8'))
SOUNDS = {x['id']: x for s in MAN['synths'] for x in s['sounds']}
MINOR = [0, 2, 3, 5, 7, 8, 10]
SR, BAR_EVERY = 48000, 2  # a new instrument every two bars

# (name, key root midi, bpm, chords as scale degrees ('V' = major dominant), [(sound id, role, octave)])
EXCERPTS = [
    ('Old Room', 50, 66, [0, 5, 3, 'V'], [('Timpani', 'bass', 0), ('OrgueEglise', 'pad', 0), ('Osiris_Piano', 'broken', 0),
        ('hungarian_prime_zither', 'arp', -1), ('sfz_legato_vocal_tutorial', 'slow', -1), ('Glass', 'bell', 1)]),
    ('Rhodes Night', 45, 84, [0, 3, 6, 2], [('FingerBassYR', 'bass', 0), ('jlearman_jRhodes3c', 'pulse', 0), ('SynthStrings1', 'pad', 0),
        ('EGuitarFSBS_jazz', 'arp', 0), ('kinwie_dim_cabasa', 'shaker', 2), ('MTG_SoloSax', 'melody', -1)]),
    ('Dust Road', 52, 100, [0, 6, 5, 6], [('WorldPercussion', 'perc', 0), ('OvationGuitar', 'pulse', 0), ('SpanishClassicalGuitar', 'arp', 0),
        ('FlameStudios_Kay5StringBanjo', 'arp', 0), ('Ukulele', 'pulse', 1), ('Terkelsen_Mandolin', 'melody', 0)]),
    ('Mallet Garden', 50, 92, [0, 5, 2, 6], [('LatelyBass', 'bass', 0), ('Terkelsen_Marimba', 'arp', 0), ('Kalimba', 'broken', 0),
        ('Hang_D_minor', 'bell', 0), ('TubularBells', 'bell', 1), ('Xylophone', 'melody', 0)]),
    ('Crypt', 48, 60, [0, 5, 0, 'V'], [('GTownChurchSamplingProject', 'perc', 0), ('ChurchOrganEmulation', 'pad', 0), ('Clavecin', 'arp', 0),
        ('EthanWiner_Soundfonts', 'perc', 0), ('Krumhorn', 'melody', -1), ('Starbirth_KuduShofar', 'call', 0), ('Bagpipe', 'slow', 0)]),
    ('Heavy', 50, 70, [0, 5, 6, 0], [('Zamenhof_Stickmusterstuch_Error', 'perc', 0), ('Project16Rickenbacker4001', 'bass', 0),
        ('EGuitarFSBS_dist1', 'power', 0), ('SynthBrass2', 'pad', 0), ('EGuitarFSBS_dist2', 'melody', -1), ('SynthGoblins', 'slow', 0)]),
    ('Lyre', 55, 76, [0, 3, 5, 'V'], [('cithara_barbarica', 'arp', -1), ('PickedLapharp', 'broken', 0), ('ConcertHarp', 'arp', 0),
        ('Recorder', 'melody', 1), ('Ocarina', 'slow', 1), ('Ixox_Flute', 'melody', 1)]),
    ('Neon', 53, 108, [0, 5, 3, 6], [('DrawbarOrganEmulation', 'pad', 0), ('GregSullivan_E_Pianos', 'pulse', 0), ('DamiensFunkyGuitar', 'funk', 0),
        ('FM_Piano1', 'arp', 0), ('SynthFifths', 'stab', 0), ('SynthCrystal', 'bell', 1)]),
    ('Haze', 50, 72, [0, 2, 5, 6], [('SynthPadBowed', 'pad', 0), ('SynthPadChoir', 'pad', 1), ('PianoFB', 'broken', 0),
        ('ganjo', 'arp', 0), ('Button_Accordion', 'slow', 0), ('SynthSciFi', 'bell', 0)]),
]
GAIN = {'bass': .9, 'pad': .45, 'arp': .55, 'broken': .6, 'pulse': .55, 'melody': .85, 'slow': .8, 'call': .7, 'bell': .5,
        'perc': .5, 'shaker': .35, 'power': .6, 'funk': .5, 'stab': .5}

def chord(key, d):
    """three chord tones (midi, any octave) of scale degree d; 'V' is the major dominant"""
    if d == 'V': return [key + 7, key + 11, key + 14]
    return [key + MINOR[(d + i) % 7] + 12 * ((d + i) // 7) for i in (0, 2, 4)]

def near(pcs, lo, hi):
    """the chord's notes inside [lo, hi]"""
    return sorted(n for n in range(lo, hi + 1) if n % 12 in {p % 12 for p in pcs})

def part(role, key, chords, start, bars, rng):
    """notes (at beat, len, vel, midi...) for one role from bar `start` to `bars`"""
    ev, scale = [], [key + MINOR[i % 7] + 12 * (i // 7) - 12 for i in range(28)]
    motif = None
    for b in range(start, bars):
        c, t = chord(key, chords[b % len(chords)]), b * 4
        last = b == bars - 1
        if role == 'bass':
            r = c[0] - 12 if c[0] - 12 >= 36 else c[0]
            ev += [(t, 1.9, .85, r)] if last else [(t, 1.4, .85, r), (t + 1.5, .45, .6, r), (t + 2, 1.9, .7, r + 7 if r + 7 < 55 else r - 5)]
        elif role == 'pad':
            ev.append((t, 3.95, .65, *near(c, 55, 67)[:3]))
        elif role == 'arp':
            ns = near(c, 57, 76)
            ev += [(t + i / 2, .5, .55 + .15 * (i % 4 == 0), ns[(i * (1 if b % 2 == 0 else 2)) % len(ns)]) for i in range(8 if not last else 1)]
        elif role == 'broken':
            ns = near(c, 48, 69)
            ev += [(t + i, 1.0 if i < 3 else 1.9, .6, ns[[0, 2, 1, 3][i] % len(ns)]) for i in range(4 if not last else 1)]
        elif role == 'pulse':
            ns = near(c, 55, 67)[:3]
            ev += [(t + i, .45, .6 + .1 * (i == 0), *ns) for i in ([0, 1.5, 2, 3] if not last else [0])]
        elif role == 'power':
            r = c[0] if c[0] < 52 else c[0] - 12
            ev += [(t + i, .9 if i == 0 else .4, .8, r, r + 7) for i in ([0, 1.5, 2.5, 3] if not last else [0])]
        elif role == 'funk':
            ns = near(c, 60, 72)[:3]
            ev += [(t + i / 4, .2, .5 + .2 * (i % 4 == 0), *ns) for i in range(16) if i in (0, 3, 6, 8, 10, 13, 14)]
        elif role == 'stab':
            ns = near(c, 60, 72)[:3]
            ev += [(t + 1.5, .4, .7, *ns), (t + 3, .4, .6, *ns)] if not last else [(t, 2, .7, *ns)]
        elif role == 'bell':
            ns = near(c, 60, 72)
            ev.append((t, 3.5, .6, ns[b % len(ns)]))
        elif role == 'call':
            if b % 2 == 0: ev.append((t, 3.5, .7, [48, 55, 50][b // 2 % 3]))  # the shofar maps blasts to white keys only
        elif role in ('melody', 'slow'):
            if motif is None:  # a two-bar shape in scale steps, reused with the chord moving under it
                motif = [(0, 1.5, 0), (1.5, .5, 1), (2, 1, 2), (3, 1, 1), (4, 1, 0), (5, 1, -1), (6, 2, 0)] if role == 'melody' else [(0, 2, 0), (2, 2, 1), (4, 4, 0)]
            top = near(c, 62, 74)[0 if b % 4 < 2 else 1]
            base = min(range(len(scale)), key=lambda i: abs(scale[i] - top))
            for at, ln, step in motif:
                if (b % 2) * 4 <= at < (b % 2) * 4 + 4:
                    ev.append((t + at - (b % 2) * 4, ln * .95, .7 + .1 * (at == 0), scale[base + step + (b % 4 >= 2)]))
        elif role in ('perc', 'shaker'):
            hits = [0, .75, 1.5, 2, 2.5, 3.25] if role == 'perc' else [i / 2 for i in range(8)]
            keys = [45, 47, 50, 52, 48]
            ev += [(t + h, .3, .5 + .3 * (h in (0, 2)) + rng.uniform(-.1, .1), keys[(i + b) % len(keys)]) for i, h in enumerate(hits if not last else [0])]
    return ev

def render(sid, score, up):
    fd, sc = tempfile.mkstemp('.txt'); os.close(fd)
    wav = sc[:-4] + '.wav'
    open(sc, 'w').write(score)
    r = subprocess.run([RENDER, '--demo', SOUNDS[sid]['patch'], wav, str(up), sc], capture_output=True, text=True, timeout=600)
    os.remove(sc)
    if r.returncode: raise SystemExit(f'{sid}: {r.stderr.strip()}')
    x, _ = sf.read(wav); os.remove(wav)
    return x

os.makedirs(OUT, exist_ok=True)
pick = [int(a) for a in sys.argv[1:]] or range(1, len(EXCERPTS) + 1)
cues = {}
for n in pick:
    name, key, bpm, chords, inst = EXCERPTS[n - 1]
    rng, beat = random.Random(n), 60 / bpm
    bars = BAR_EVERY * len(inst) + 4
    stems, cue = [], []
    for i, (sid, role, octv) in enumerate(inst):
        ev = part(role, key, chords, BAR_EVERY * i, bars, rng)
        score = f'beat {beat}\n' + ''.join(f'{a:.3f} {l:.3f} {v:.2f} ' + ' '.join(map(str, ns)) + '\n' for a, l, v, *ns in ev)
        x = render(sid, score, 12 * octv)
        # every bar that should sound does: catches notes outside the instrument's range
        quiet = [b for b in range(BAR_EVERY * i, bars) if np.sqrt(np.mean(x[int(b * 4 * beat * SR):int((b * 4 + 4) * beat * SR)] ** 2)) < 10 ** (-50 / 20)]
        pan = (i / max(1, len(inst) - 1) - .5) * .6 if role not in ('bass', 'pad') else 0
        stems.append(x * GAIN[role] * np.array([1 - max(0, pan), 1 + min(0, pan)]))
        label = SOUNDS[sid]['label'].split(' (+')[0]
        cue.append(f'{int(BAR_EVERY * i * 4 * beat) // 60}:{int(BAR_EVERY * i * 4 * beat) % 60:02d}  {label}')
        print(f'{n:02d} {name}: {cue[-1]}' + (f'  QUIET bars {quiet}' if quiet else ''), flush=True)
    mix = np.zeros((max(len(s) for s in stems), 2))
    for s in stems: mix[:len(s)] += s
    mix *= 10 ** (-17 / 20) / np.sqrt(np.mean(mix ** 2))
    mix = np.tanh(mix * 1.1) / 1.1 if np.abs(mix).max() > .95 else mix
    fade = int(1.5 * SR); mix[-fade:] *= np.linspace(1, 0, fade)[:, None]
    sf.write(os.path.join(OUT, f'{n:02d} {name}.mp3'), mix, SR, format='MP3', compression_level=.3)
    cues[n] = f'{n:02d} {name}  ({bpm} bpm, {len(mix) / SR:.0f} s)\n' + '\n'.join('  ' + c for c in cue)
old = {}
cf = os.path.join(OUT, 'cues.txt')
if os.path.exists(cf):
    for blk in open(cf, encoding='utf-8').read().strip().split('\n\n'): old[int(blk[:2])] = blk
old.update(cues)
open(cf, 'w', encoding='utf-8').write('\n\n'.join(old[k] for k in sorted(old)) + '\n')
