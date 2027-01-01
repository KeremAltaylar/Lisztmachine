# Lisztmachine: the Black and Green guitars' ord maps with each sample's silence before the pick skipped (an sfz offset).
# Kerem 2027-01-01 (Amplimore): "there is a latency when I play synth input": the twangs start 0-25 ms late.
# Run in the library's Programs folder: python3 mktrim.py <outdir>  -> <outdir>/lm_maps_green/ord.sfz, lm_maps_black/ord.sfz
import os, re, struct, sys

def onset(path):
    b = open(path, "rb").read(); i = 12
    while i < len(b):
        cid, sz = b[i:i+4], struct.unpack("<I", b[i+4:i+8])[0]
        if cid == b"fmt ": ch, sr = struct.unpack("<HI", b[i+10:i+16]); bits = struct.unpack("<H", b[i+22:i+24])[0]
        if cid == b"data": d = b[i+8:i+8+min(sz, sr*ch*bits//8)]; break
        i += 8 + sz + (sz & 1)
    sw = bits // 8; st = sw * ch
    v = [abs(int.from_bytes(d[o:o+sw], "little", signed=True)) for o in range(0, len(d) - st + 1, st)]
    pk = max(v)
    first = next(k for k, x in enumerate(v) if x > pk * 0.25) # the pick (the scrape before it sits -40..-22 dB)
    return max(0, first - int(0.001 * sr)) # a millisecond before the pick

out = sys.argv[1]
for col in ("green", "black"):
    src = open(f"modules/maps_{col}/ord.sfz").read()
    cache = {}
    def add(m):
        s = m.group(1)
        if s not in cache: cache[s] = onset(s)
        return f"sample={s}\noffset={cache[s]}"
    os.makedirs(f"{out}/lm_maps_{col}", exist_ok=True)
    open(f"{out}/lm_maps_{col}/ord.sfz", "w").write(re.sub(r"sample=(\S+)", add, src))
    print(col, len(cache), "samples, offset ms max", round(max(cache.values()) / 44.1, 1))
