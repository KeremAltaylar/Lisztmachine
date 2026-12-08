# Exports the twelve app songs into the Sketch Pad (sketchpad/): each song's seed-1 render (its .mid: one track
# a part, and its .sections.txt) -> sketchpad/songs/<scene>.json, plus sketchpad/songs/index.json.
#   python tools/sketch_export.py <render dir>      (the dir holds <scene>1.mid and <scene>1.sections.txt)
# A song's JSON: bpm, the scale (the 7 most used pitch classes), parts (name, first bar, bars), and lanes:
# id, label (the palette's first sound for that part), group (rhythm, bass, harmony, melody) and notes
# [beat, length in beats, midi note, velocity 1-127], beats from the song's start, rounded to 1/24 beat.
import json, os, re, sys, collections
import mido

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SONGS = [('berlin', 'Berlin'), ('ecstatic', 'Ecstatic Arpeggios'), ('basilica', 'Blood Night'), ('doom', 'Doom'),
         ('gorgon', 'Gorgon Diablo'), ('naga', 'Naga Diablo'), ('wake', 'Hollow Wake'), ('noir', 'Noir'),
         ('ossuary', 'Ossuary'), ('stoner', 'Working Class Curse'), ('jungle', 'Liquid'), ('hertz', 'Low Hertz')]
GROUP = {**dict.fromkeys(['pulse', 'metal', 'tick', 'perc', 'ground', 'body', 'texture', 'impact', 'boom', 'fx'], 'rhythm'),
         **dict.fromkeys(['bass', 'sub'], 'bass'),
         **dict.fromkeys(['pad', 'chord', 'harm', 'drone'], 'harmony')}  # everything else: melody
NAMES = {'pulse': 'Pulse', 'metal': 'Metal', 'tick': 'Tick', 'perc': 'Perc', 'ground': 'Low hit', 'body': 'Skin', 'texture': 'Texture',
         'impact': 'Impact', 'boom': 'Boom', 'fx': 'FX', 'bass': 'Bass', 'sub': 'Sub', 'pad': 'Pad', 'chord': 'Chords', 'harm': 'Choir',
         'drone': 'Drone', 'arp': 'Arpeggio', 'lead': 'Lead', 'riff': 'Riff', 'mallet': 'Mallet', 'seq': 'Sequence', 'guitar': 'Guitar', 'solo': 'Solo'}

def sound_names(scene):
    """the first sound the palette gives each part, as a short name"""
    out = {}
    for line in open(os.path.join(ROOT, 'sounds', scene + '.txt'), encoding='utf-8'):
        line = re.sub(r'\s+#.*', '', line).strip()
        t = line.split()
        if len(t) < 4 or t[0] == 'enter' or not re.match(r'^-?[\d.]+$', t[1]) or not re.match(r'^-?[\d.]+$', t[2]): continue
        patch = line.split(None, 3)[3]
        if '/' not in patch or t[0] in out: continue
        n = patch.split('|')[0].rstrip('/')
        if n.startswith('vst/'): n = n.split('/')[1]
        elif n.startswith('internal/'): n = n.split('/')[1].replace('modal-', '')
        else: n = re.sub(r'\.sfz$', '', n.split('/')[-1])
        out[t[0]] = n.replace('_', ' ').replace('-', ' ')
    return out

def effects(scene):
    """the palette's reverb sends and delays, for the pad's preview: reverb {part or '*': send}, delay {part: [beats, feedback, mix, throws]}"""
    fx = {'reverb': {}, 'delay': {}, 'shimmer': 0}
    for line in open(os.path.join(ROOT, 'sounds', scene + '.txt'), encoding='utf-8'):
        t = re.sub(r'#.*', '', line).split()
        if len(t) == 4 and t[0] == 'send' and t[2] == 'reverb': fx['reverb']['*' if t[1] == 'all' else t[1]] = float(t[3])
        elif len(t) >= 5 and t[0] == 'delay': fx['delay'][t[1]] = [float(t[2]), float(t[3]), float(t[4]), int('throws' in t)]
        elif len(t) == 2 and t[0] == 'shimmer': fx['shimmer'] = float(t[1])
    return fx

def export(scene, title, d):
    mid = os.path.join(d, scene + '1.mid'); sec = os.path.join(d, scene + '1.sections.txt')
    m = mido.MidiFile(mid); tpb = m.ticks_per_beat
    lines = open(sec, encoding='utf-8').read().split('\n')
    bpm = float(lines[0].split()[1]); bar_s = 240 / bpm
    marks = [(float(l.split()[0]), l.split(None, 2)[2]) for l in lines[1:] if l.strip()]
    parts = [{'name': n, 'bar': round(t / bar_s), 'bars': round((marks[i + 1][0] - t) / bar_s)} for i, (t, n) in enumerate(marks[:-1])]
    snd = sound_names(scene); lanes = []; pcs = collections.Counter()
    for tr in m.tracks:
        name = next((x.name for x in tr if x.type == 'track_name'), None)
        if not name: continue
        t = 0; on = {}; notes = []
        for x in tr:
            t += x.time
            if x.type == 'note_on' and x.velocity > 0: on.setdefault(x.note, []).append((t, x.velocity))
            elif x.type in ('note_off', 'note_on') and on.get(x.note):
                s, v = on[x.note].pop(0)
                notes.append([round(s / tpb * 24) / 24, max(1, round((t - s) / tpb * 24)) / 24, x.note, v])
        if not notes: continue
        notes.sort()
        g = GROUP.get(name, 'melody')
        if g == 'melody' and len({n[2] for n in notes}) <= 4: g = 'rhythm'  # a drum on a melody track (Gorgon's djembe)
        if g != 'rhythm':
            for n in notes: pcs[n[2] % 12] += n[1]
        lanes.append({'id': name, 'label': NAMES.get(name, name.title()), 'sound': {'none': 'silent'}.get(snd.get(name, ''), snd.get(name, '')), 'group': g, 'notes': notes})
    scale = sorted(p for p, _ in pcs.most_common(7))
    song = {'id': scene, 'title': title, 'bpm': bpm, 'scale': scale, 'parts': parts, 'lanes': lanes, 'fx': effects(scene)}
    out = os.path.join(ROOT, 'sketchpad', 'songs', scene + '.json')
    json.dump(song, open(out, 'w', encoding='utf-8'), separators=(',', ':'))
    return {'id': scene, 'title': title, 'bpm': bpm, 'bars': parts[-1]['bar'] + parts[-1]['bars'], 'parts': len(parts),
            'lanes': len(lanes), 'notes': sum(len(l['notes']) for l in lanes), 'kb': os.path.getsize(out) // 1000}

if __name__ == '__main__':
    d = sys.argv[1]; os.makedirs(os.path.join(ROOT, 'sketchpad', 'songs'), exist_ok=True)
    index = [export(s, t, d) for s, t in SONGS]
    json.dump([{k: i[k] for k in ('id', 'title', 'bpm', 'bars')} for i in index], open(os.path.join(ROOT, 'sketchpad', 'songs', 'index.json'), 'w', encoding='utf-8'))
    for i in index: print(i)
