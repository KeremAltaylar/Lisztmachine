# Renders the 2026-12 instrument pool (tools/instruments/pool-2026-12.md) playing the same short phrase
# (liszt_render --demo) into pool/media/<id>.mp3 and writes pool/manifest.json for the Instrument Pool page.
#   python tools/pool_audition.py
import json, os, re, subprocess, soundfile as sf

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RENDER = r'C:\Users\kerem\build\Lisztmachine\liszt_render_artefacts\Release\liszt_render.exe'
LIB = os.path.expanduser('~/liszt-instruments/lib')
OUT = os.path.join(ROOT, 'pool')
TMP = os.environ.get('TEMP', '.') + '/liszt-pool-demo.wav'

FAMILIES = [  # (card title, about, [(folder prefix, label)])
    ('Keys', 'pianos, electric pianos, organs, accordion', [
        ('Osiris Piano', 'Osiris grand piano'), ('jlearman.jRhodes3c', 'Rhodes Mark I'),
        ('GregSullivan.E-Pianos', 'Yamaha CP80'), ('PianoFB', 'Old upright piano'), ('FM-Piano1', 'FM piano'),
        ('Clavecin', 'Harpsichord'), ('OrgueEglise', 'Church organ (sampled)'),
        ('ChurchOrganEmulation', 'Church organ emulation'), ('DrawbarOrganEmulation', 'Drawbar organ'),
        ('Button Accordion', 'Button accordion')]),
    ('Plucked', 'zither, lyre, harps, banjos, guitars, basses', [
        ('hungarian_prime_zither', 'Hungarian zither'), ('cithara-barbarica', 'Medieval lyre'),
        ('PickedLapharp', 'Lap harp'), ('ConcertHarp', 'Concert harp (non-commercial licence)'),
        ('FlameStudios.Kay5StringBanjo', 'Kay 5-string banjo'), ('ganjo', 'Guitar-banjo'),
        ('Terkelsen.Mandolin', 'Mandolin'), ('Ukulele', 'Ukulele'), ('SpanishClassicalGuitar', 'Spanish classical guitar'),
        ('OvationGuitar', 'Ovation guitar'), ('DamiensFunkyGuitar', 'Funky muted guitar'),
        ('EGuitarFSBS-jazz', 'Jazz electric guitar'), ('EGuitarFSBS-dist1', 'Distorted guitar 1'),
        ('EGuitarFSBS-dist2', 'Distorted guitar 2'), ('Project16Rickenbacker4001', 'Rickenbacker 4001 bass (slap)'),
        ('FingerBassYR', 'Finger bass')]),
    ('Winds and voice', 'saxophones, flute, old reeds, horns, pipes, a voice', [
        ('MTG.SoloSax', 'Alto saxophone (MTG: soprano to baritone)'), ('Ixox.Flute', 'Flute'),
        ('Krumhorn', 'Krumhorn'), ('Starbirth.KuduShofar', 'Kudu shofar'), ('Bagpipe', 'Bagpipe'),
        ('Ocarina', 'Ocarina'), ('Recorder', 'Recorder'), ('sfz_legato_vocal_tutorial', 'Legato voice')]),
    ('Mallets and percussion', 'glass, metal, wood, skins, a church', [
        ('Glass', 'Glass'), ('Hang-D-minor', 'Hang drum (D minor)'), ('TubularBells', 'Tubular bells'),
        ('Xylophone', 'Xylophone'), ('Terkelsen.Marimba', 'Marimba'), ('Kalimba', 'Kalimba'), ('Timpani', 'Timpani'),
        ('WorldPercussion', 'World percussion'), ('kinwie.dim-cabasa', 'Cabasa'),
        ('EthanWiner.Soundfonts', 'Ethan Winer collection'), ('GTownChurchSamplingProject', 'Church found sounds')]),
    ('Electronic', 'glitch machines, drum machines, synth pads, synth effects', [
        ('Zamenhof_Stickmusterstuch_Error', 'Zamenhof error machine'), ('TicTokMen.Moogdrums1', 'Moog drums'),
        ('TicTokMen.RetroDrums1', 'Retro drum machine'), ('SynthesizerPercussion', 'Synth percussion'),
        ('SynthPadChoir', 'Synth choir pad'), ('SynthPadBowed', 'Bowed synth pad'), ('SynthStrings1', 'Synth strings'),
        ('SynthBrass2', 'Synth brass'), ('LatelyBass', 'Synth bass'), ('SynthFifths', 'Synth fifths'),
        ('SynthCrystal', 'Crystal'), ('SynthGoblins', 'Goblins'), ('SynthSciFi', 'Sci-fi')]),
]

# the tested program of each library, from the catalogue
progs = re.findall(r'\| sfz/([^|]+?) \|', open(os.path.join(ROOT, 'tools/instruments/pool-2026-12.md'), encoding='utf-8').read())

os.makedirs(os.path.join(OUT, 'media'), exist_ok=True)
man = {'synths': []}
for title, about, items in FAMILIES:
    card = {'plugin': title, 'about': f'{title}: {about}', 'sounds': []}
    for prefix, label in items:
        rel = next(p for p in progs if p.startswith(prefix))
        fid = re.sub(r'[^A-Za-z0-9]+', '_', prefix).strip('_')
        ok = False
        patch = 'sfz/' + rel
        for up in (0, 12, 24, 36):  # high instruments play the phrase an octave or more up
            r = subprocess.run([RENDER, '--demo', patch, TMP, str(up)], capture_output=True, text=True, timeout=300)
            if r.returncode == 0 and os.path.exists(TMP):
                x, sr = sf.read(TMP)
                sf.write(os.path.join(OUT, 'media', fid + '.mp3'), x, sr, format='MP3', compression_level=0.5)
                ok = True
                break
        card['sounds'].append({'id': fid, 'label': label + (f' (+{up // 12} oct)' if ok and up else ''), 'patch': patch, 'ok': ok})
        print(('ok  ' if ok else 'FAIL') + f' {label}: {patch} +{up}', flush=True)
    man['synths'].append(card)
json.dump(man, open(os.path.join(OUT, 'manifest.json'), 'w', encoding='utf-8'), indent=1, ensure_ascii=False)
