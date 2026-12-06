# Media for the visual lab (visuals/lab): the three December songs' recordings (2026-12-05), slimmed show data, and the Doom + Hollow Wake
# photographs letterboxed to 1024x1024 for the Magic Lantern projectors. Read-only on the songs' media.
#   python tools/lab_media.py
import json, os, shutil
from PIL import Image

V = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'visuals')
OUT = os.path.join(V, 'lab', 'media')
os.makedirs(OUT, exist_ok=True)
for song in ('basilica1', 'ossuary1', 'phantasmagoria1', 'mycelium1'):
    d = json.load(open(os.path.join(V, 'media', song + '.show.json')))
    lv = d['levels'][::2]                                   # 46.875 Hz is plenty for light
    cols = [0, 1, 2, 3, len(d['levelNames']) - 1]           # pad bass seq lead master
    peak = [max(1e-6, max(r[c] for r in lv)) for c in cols]
    flat = [round(255 * min(1, r[c] / peak[k])) for r in lv for k, c in enumerate(cols)]
    notes = [[round(n[0], 3), round(n[1], 3), n[3], n[5] if len(n) > 5 else 0] for n in d['notes']]
    json.dump({'bpm': d['bpm'], 'key': d['key'], 'sections': d['sections'], 'rate': d['levelRate'] / 2, 'lv': flat,
               'notes': sorted(notes)}, open(os.path.join(OUT, song + '.json'), 'w'), separators=(',', ':'))
    shutil.copyfile(os.path.join(V, 'media', song + '.mp3'), os.path.join(OUT, song + '.mp3'))
k = 0
for folder in ('wake', 'doom'):
    for f in sorted(os.listdir(os.path.join(V, 'media', 'img', folder))):
        im = Image.open(os.path.join(V, 'media', 'img', folder, f)).convert('L')
        im.thumbnail((1024, 1024), Image.LANCZOS)
        sq = Image.new('L', (1024, 1024), 0)
        sq.paste(im, ((1024 - im.width) // 2, (1024 - im.height) // 2))
        sq.save(os.path.join(OUT, f'img{k}.jpg'), quality=82)
        k += 1
print(k, 'images')
