"""Cut real things out of public-domain photographs for a song's relic collage (visuals, study 'relic').

python tools/cutouts.py <picks.json> <out dir, e.g. visuals/cells/bonedub>

picks.json: [{"url", "title", "kind", "lic", "artist", "page"}, ...]; kind is one of skull, bone, skeleton, tree,
shell, bird (the figures ask for pieces by kind). Each picture is downloaded (slowly: Wikimedia's robot policy),
its object cut out along its own outline (rembg, isnet-general-use), cropped to the object, its levels stretched,
and fitted into a 512 px transparent square: <n>.png, list.json ({f, k}) and CREDITS.txt.
A pick may carry "mode": "crop" with "box": [x0, y0, x1, y1] (fractions; a window or a door, kept whole and square-
cornered), or "tile" (a wall's or the ground's surface: the middle square, opaque, tiled by the shader). --append adds
to the pictures already in the out dir instead of starting over.
"""
import io, json, os, sys, time, urllib.parse, urllib.request
from PIL import Image
from rembg import new_session, remove

UA = {'User-Agent': 'LiveVisualsResearch/1.0 (public-domain image collection)'}
S = 512

def main(picks, out, append=False):
    os.makedirs(out, exist_ok=True)
    session = new_session('isnet-general-use')
    items, credits = [], []
    if append:
        items = json.load(open(f'{out}/list.json'))
        credits = open(f'{out}/CREDITS.txt', encoding='utf-8').read().splitlines()[1:]
    for o in json.load(open(picks, encoding='utf-8')):
        # the file's 960 px thumbnail, as the Commons API hands it out (built URLs are refused by its robot policy)
        name = o['title'] if o['title'].startswith('File:') else 'File:' + urllib.parse.unquote(o['url'].rsplit('/', 1)[1]).replace('_', ' ')
        api = 'https://commons.wikimedia.org/w/api.php?' + urllib.parse.urlencode(dict(action='query', format='json',
              titles=name, redirects=1, prop='imageinfo', iiprop='url', iiurlwidth=960))
        raw = None
        for tries in range(4):
            try:
                pg = next(iter(json.load(urllib.request.urlopen(urllib.request.Request(api, headers=UA), timeout=30))['query']['pages'].values()))
                url = pg['imageinfo'][0].get('thumburl') or pg['imageinfo'][0]['url']
                raw = urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=60).read(); break
            except Exception as e:
                print('  retry', name[:50], e); time.sleep(20)
        if raw is None: continue
        im = Image.open(io.BytesIO(raw)).convert('RGB'); im.thumbnail((1280, 1280))
        mode = o.get('mode', 'cut')
        if mode == 'tile':                                                # the middle square, opaque
            if 'box' in o: b = o['box']; im = im.crop((int(b[0] * im.width), int(b[1] * im.height), int(b[2] * im.width), int(b[3] * im.height)))
            m = min(im.size); x0, y0 = (im.width - m) // 2, (im.height - m) // 2
            sq = im.crop((x0, y0, x0 + m, y0 + m)).resize((S, S), Image.LANCZOS).convert('RGBA')
            n = len(items) + 1; sq.save(f'{out}/{n}.png', optimize=True); items.append({'f': f'{n}.png', 'k': o['kind']})
            credits.append(f"{n}.png  {o['title'].removeprefix('File:')} | {o['lic']} | {o['artist']} | {o['page']}")
            print(n, o['kind'], 'tile', o['title'][:60]); time.sleep(4); continue
        if mode == 'crop':                                                # a window, a door: the rectangle, whole
            b = o['box']; cut = im.crop((int(b[0] * im.width), int(b[1] * im.height), int(b[2] * im.width), int(b[3] * im.height))).convert('RGBA')
        else: cut = remove(im, session=session)
        a = cut.getchannel('A'); bb = a.getbbox()
        cover = sum(1 for p in a.getdata() if p > 128) / (a.size[0] * a.size[1])
        if not bb or cover < .02 or (cover > .9 and mode == 'cut'):
            print('  skip (no clean cut, cover %.2f)' % cover, o['title'][:60]); continue
        cut = cut.crop(bb)
        rgb = cut.convert('RGB'); px = [p for p, al in zip(rgb.convert('L').getdata(), cut.getchannel('A').getdata()) if al > 128]
        px.sort(); lo, hi = px[len(px) // 100], px[min(len(px) - 1, len(px) * 995 // 1000)]
        if hi - lo > 10:                                                  # stretch the object's own levels, not the background's
            k = 255 / (hi - lo); rgb = rgb.point(lambda v: max(0, min(255, int((v - lo) * k))))
        cut = Image.merge('RGBA', (*rgb.split(), cut.getchannel('A')))
        cut.thumbnail((S - 8, S - 8), Image.LANCZOS)
        sq = Image.new('RGBA', (S, S), (0, 0, 0, 0)); sq.paste(cut, ((S - cut.width) // 2, (S - cut.height) // 2))
        n = len(items) + 1
        sq.save(f'{out}/{n}.png', optimize=True)
        items.append({'f': f'{n}.png', 'k': o['kind']})
        credits.append(f"{n}.png  {o['title'].removeprefix('File:')} | {o['lic']} | {o['artist']} | {o['page']}")
        print(n, o['kind'], o['title'][:60], 'cover %.2f' % cover)
        time.sleep(4)
    json.dump(items, open(f'{out}/list.json', 'w'), indent=0)
    open(f'{out}/CREDITS.txt', 'w', encoding='utf-8').write(
        'Relic collage pieces: Wikimedia Commons, public domain; each object cut out along its outline (tools/cutouts.py).\n'
        + '\n'.join(credits) + '\n')

if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2], '--append' in sys.argv)
