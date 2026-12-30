# Cuts a --stems render into one mp3 per section and stem for the mixer page, and checks that the
# stems through the glue rebuild the mix. Usage: python tools/stems.py <render.wav> <page dir> <master dB>
import sys, json, os, re, numpy as np, soundfile as sf

wav, page, master = sys.argv[1], sys.argv[2], float(sys.argv[3])
CHECK = "--check" in sys.argv  # only the rebuild check, no mp3s
base = wav[:-4]
names = [l.split()[2] for l in open(base + ".sections.txt").read().splitlines()[1:]]
times = [float(l.split()[0]) for l in open(base + ".sections.txt").read().splitlines()[1:]]
stems = [s for s in "pad pulse metal tick perc bass sub arp chord fx harm ground body mallet texture impact riff drone seq lead solo guitar soprano alto tenor drums micro blips piano boom delay reverb feedback".split()
         if os.path.exists(f"{base}.{s}.wav")]
os.makedirs(f"{page}/media", exist_ok=True)

def glue(x, sr):  # the engine's GlueBus, sample by sample
    a, r = 1 - np.exp(-1 / (0.010 * sr)), 1 - np.exp(-1 / (0.150 * sr))
    peak = np.abs(x).max(1); env = np.empty_like(peak); e = 0.0
    for i, p in enumerate(peak): e += (p - e) * (a if p > e else r); env[i] = e
    over = 20 * np.log10(np.maximum(env, 1e-6)) + 18
    cut = np.where(over <= -3, 0, np.where(over >= 3, over / 2, 0.5 * (over + 3) ** 2 / 12))
    g = 10 ** (-cut / 20) * 10 ** (master / 20)
    return 0.89 * np.tanh(x * g[:, None] / 0.89)

data = {s: sf.read(f"{base}.{s}.wav", dtype="float32")[0] for s in stems}
sr = 48000
LOOK = 72  # PeakLimiter look_
mix = sf.read(wav, dtype="float32")[0]
LABELS = dict(berlin=dict(pad="Pads", seq="Sequence", lead="Lead", solo="Soloist", guitar="Power Synth", sub="Sub"),
              doom=dict(ground="Log", body="Skin", mallet="Bowl", texture="Chain", chord="Brass", fx="Unsettler"),
              halftime=dict(ground="Low Drums", body="Hand Drums", mallet="Bowl", texture="Chain", impact="Plate", perc="Deep Metal", fx="Unsettler", drone="Cello"),
              jungle=dict(ground="Low Logs", body="Hand Drums", mallet="Glass", texture="Rattle", impact="Plate", perc="Deep Metal", fx="Unsettler", chord="E.Piano", harm="Choir", riff="Brass Synth", drone="Voice Synth"),
              ecstatic=dict(ground="Low Logs", body="Hand Drums", mallet="Kalimba", texture="Scrape", impact="Bowl", perc="Deep Metal", fx="Unsettler", arp="Sequence", harm="Choir", riff="Guitar Drone"),
              noir=dict(ground="Low Drums", body="Hand Drums", mallet="Bowl", texture="Chain", impact="Plate", perc="Deep Metal", fx="Unsettler", arp="Sax", bass="Contrabass", drone="Dark Pad", harm="Choir"),
              amplimore=dict(ground="Gorgon Kick", boom="Naga Kick", body="Dundunba", perc="Sangban", metal="Kenkeni", tick="Bell", mallet="Djembe", texture="Shaker", impact="Stick", fx="Wood", riff="Stab Guitar", drone="Long Guitar", bass="Bass Guitar"),
              deconstructed=dict(ground="Low Logs", body="Block", mallet="Glass", texture="Scrape", impact="Plate", perc="Tubes", chord="Stabs", riff="Riff Synth", arp="Erhu", fx="Unsettler", harm="Cello"))  # strip names where the page's (Blackgaze's) are wrong
song = os.path.basename(base).rstrip('0123456789')
pal = open(f"sounds/{song}.txt", encoding="utf8").read()
man = {"song": song, "title": dict(deconstructed="Deconstructed Club", ecstatic="Ecstatic Arpeggios", jungle="Liquid").get(song, song.title()), "bpm": float(open(base + ".sections.txt").readline().split()[1]),
       "labels": LABELS.get(song, {}), "sections": [], "master": master,  # the palette's balance, which the page's faders add to
       "base": {t: float(g) for t, g in re.findall(r"^gain (\w+)\s+([-\d.]+)", pal, re.M)},
       "returns": {t: float(g) for t, g in re.findall(r"^return (\w+)\s+([-\d.]+)", pal, re.M)}}
fb = re.search(r"^feedback\s+([\d.]+)\s+([\d.]+)", pal, re.M)
if fb:  # the page rebuilds the feedback bus live from the parts that feed it: no stem for it
    man["feedback"] = {"beats": float(fb[1]), "amount": float(fb[2]),
                       "feeds": {t: float(g) for t, g in re.findall(r"^feed (\w+)\s+([\d.]+)", pal, re.M)}}
for k, name in enumerate(names[:-1]):
    a, b = int(times[k] * sr), int(times[k + 1] * sr)
    present = []
    for s in stems:
        x = data[s][a:b]
        if np.sqrt((x ** 2).mean()) < 10 ** (-70 / 20): continue
        if not CHECK and not (fb and s == "feedback"): sf.write(f"{page}/media/{k}_{s}.mp3", x, sr, format="MP3", compression_level=0.3)
        present.append(s)
    man["sections"].append({"name": name, "start": times[k], "end": times[k + 1], "stems": present})
    rebuilt = glue(sum(data[s][a:b] for s in stems), sr)[:-LOOK]
    ref = mix[a + LOOK:b]  # the mix passed the limiter, LOOK samples later
    err = 20 * np.log10(np.sqrt(((rebuilt - ref) ** 2).mean()) / np.sqrt((ref ** 2).mean()))
    print(f"{name:<10} {len(present):2} stems, rebuilt vs mix {err:6.1f} dB")
json.dump(man, open(f"{page}/manifest.json", "w"), indent=1)
