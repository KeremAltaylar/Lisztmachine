# AV Live Performance Guidebook

Claude's own reference for building Lisztmachine's live visuals (Kerem on drums: input 1 kick, input 2 snare/pad
melody). Started 2026-12-20 at Kerem's request: "make an AV live performances guide book for yourself ... every
technique, physics engine, colour trick, motion trick, texture/resolution trick, light trick". Read it before any
visual work; add to it whenever a technique proves itself (or fails) on stage. Every technique lists what it does, the
formula, the parameters that worked, the cost, and the source. Status tags: **[used]** in the page, **[approved]**
Kerem liked it at the kit, **[rejected]** he said no, **[candidate]** researched, not built yet.

---

## 0. Kerem's rules (they override everything below)

1. **Kick and snare must look completely different.** Kick → speed, camera, light, *motion*. Snare/pad → *structure*
   and form (folds, shape), colour, figures. Never let both trigger the same effect. (2026-12-20)
2. **Work inside each study's own shader.** Overlays and post effects on top of a picture are "so wrong"; and a study
   with `feedback: 0` (Blood Night's nave) ignores everything done in the feedback pass. Find the study's own numbers
   (its fractal genome, folds, lattice) and drive those. (2026-12-20)
3. **No white-out.** Fast playing holds envelopes at full; stacked light (feedback max + bloom + swells + additive
   figures) burns to white and the textures are lost. Cap every light contributor, keep a path to black. (2026-12-20)
4. **Not flashy, not eye-catching jitter.** Tremors, strobes, inverted flicker and hard jolts were rejected for Hertz.
   Smooth and organic is the bar. (2026-12-20)
5. **Immediate attack, released decay.** "Immediately appearing and dissolving with a release": an AV hit behaves like
   a sound envelope (0 ms attack, ~1-2.5 s release), not a slow build-up. (2026-12-20)
6. **A motion-only effect needs something to move.** On a black screen or on content redrawn in place every frame, a
   kick that only moves things is invisible ("kick doesn't do anything"). Give it a dim, slow light of its own, and
   move the content itself, not only its trails. (2026-12-20)
7. **When the snare is silent the kick must be very obvious** (structured, aesthetic); when the snare plays, the kick
   steps back to subtle motion. (2026-12-20)
8. **No circles for the pad** (2026-11-20, "influence the colour instead of adding new circles"). The kick's
   shockwave rings are the kick's, not the pad's.
9. Flash safety: at most three flashes a second (the director already caps it). See section 9.

---

## 1. Motion and physics

### 1.1 Second-order dynamics (springs) **[used] [approved]**
What: a value follows a target the way a mass on a spring-damper does: eases in, glides, overshoots a little,
settles. The hit moves the *target*, never the picture. Fast hits blend into one flowing movement.
Formula (t3ssel8r, "Giving Personality to Procedural Animations using Math"):
```
k1 = z / (pi f);  k2 = 1 / (2 pi f)^2;  k3 = r z / (2 pi f)
xd = (x - xp) / dt;  xp = x
k2s = max(k2, dt*dt/2 + dt*k1/2, dt*k1)      // stable at any frame time
y += dt * yd;  yd += dt * (x + k3*xd - y - k1*yd) / k2s
```
f = natural frequency (Hz, speed), z = damping (<1 overshoots, 1 settles, >1 sluggish), r = initial response (0 =
eases in with no jerk, 1 = follows at once, >1 anticipates/overshoots, <0 winds up backwards first).
Worked values (Hertz, approved): scroll f .7 z .75 r 0; camera dive f 1.1 z .5 r 0; sway f .5 z .45 r 0; punch f 2.2
z .35 r 0 (one bounce). Measured for one kick at 60 fps: largest step 1 % of the screen per frame, 2 % overshoot,
settled within 0.8 s. Code: `SOD(f, z, r)` in visuals/index.html (next to `EM`).
Cost: nothing (CPU, a few flops).
Source: [derivation](https://chemicalcrux.github.io/vrc-docs/docs/code/best.crux.animator-dynamics/sources/second-order-dynamics),
[implementation](https://gist.github.com/metaphore/51aa5bfb699365f7701cfb38f402cd3d).

### 1.2 Curl noise flow **[used] [approved]**
What: a divergence-free velocity field: the rotated gradient of a smooth noise potential. Anything advected by it swirls
like a liquid and never bunches up or tears. Use it to make feedback trails and particles drift organically.
Formula: `v(p) = (dψ/dy, -dψ/dx)` with ψ = fbm noise; finite differences in the shader. Strength low at rest
(0.0015) and higher while the springs move (up to ~0.01 uv); scale ~2.2.
Cost: 3 noise evaluations per pixel (cheap).
Source: Bridson, Hourihan, Nordenstam 2007, [SIGGRAPH archive](https://history.siggraph.org/?p=115355),
[PDF](https://www.dneg.com/wp-content/uploads/2022/11/2007.pdf).

### 1.3 Verlet / position-based dynamics **[candidate]**
What: particles integrated by position (x_new = 2x - x_old + a dt²), constraints solved by moving positions directly
(cloth, ropes, soft bodies, membranes). Unconditionally stable and controllable, so it suits a stage: a kick can be an
impulse on a membrane that wobbles and settles. GPU solvers run 100k+ particles in real time.
Idea for Lisztmachine: a cell membrane as a PBD ring/mesh that the kick punches and the snare tensions.
Source: Müller et al. 2007 [PBD](https://alecjacobson.com/seminar/mueller-et-al-2007.pdf); survey Bender, Müller,
Macklin [EG 2017 course notes](https://animation.rwth-aachen.de/media/papers/2017-EG-CourseNotes.pdf).

### 1.4 Physarum (slime-mould agents) **[candidate]**
What: millions of agents with three sensors (left, front, right) steer up a trail map they themselves deposit; the map
diffuses and decays. Grows living vein networks. Audio: kick = deposit burst / sensor angle; snare = new food sources.
Cost: one compute pass for agents + a diffuse/decay pass; millions of agents run in real time.
Source: Jeff Jones 2010 ([repository](https://uwe-repository.worktribe.com/output/837922));
[GPU demo](https://apps.amandaghassaei.com/gpu-io/examples/physarum/); [interactive physarum](https://github.com/Bleuje/interactive-physarum).

### 1.5 Boids (Reynolds flocking) **[candidate]**
Separation, alignment, cohesion per agent; neighbours via a grid on the GPU. Good for swarms that scatter on a kick and
regroup (a spring back to cohesion).

### 1.6 Easing and envelopes **[used]**
- AV envelope: attack 0 (instant), release exponential `env *= exp(-dt / τ)`, τ 0.9 s (≈ 2 s audible). The light of
  a hit follows it. Peak capped (0.85) so fast playing never holds full white.
- Exponential smoothing `y += (x - y) * (1 - exp(-dt/τ))` for anything that must glide but not bounce.
- Never step a visible value on a frame boundary without one of the two.

---

## 2. Kick vocabulary (input 1: motion, camera, speed, light)

Rule: triggers (1/0 pulses) for one-shot events, envelopes/springs for continuous motion (TouchDesigner practice:
kick/snare are "great for hard on and off switching ... for something fluid, the kick alone will not get you there":
feed it through springs) ([guide](https://interactiveimmersive.io/blog/touchdesigner-lessons/audio-reactive-visuals-a-beginner-guide/),
[Audio Analysis 2.0](https://derivative.ca/community-post/asset/audio-analysis-20-extended-audio-reactive-components/73946)).

| Effect | Status | Notes |
|---|---|---|
| Scroll down (feedback taps read from above + content offset) | [used] [approved] | through a spring; ~1/3 screen per kick |
| Camera dive / zoom punch | [used] [approved] | spring; 6-14 % |
| Sideways sway, alternating | [used] [approved] | spring |
| Dust/particle rush | [used] | speed x3.5 |
| **Shockwave ring** (screen-space refraction) | [rejected for Hertz 2026-12-20] | kick alone only; see 2.1; edge breathes (5th+11th harmonics), echo ring at .8 R |
| Spiral twist of the feedback taps | [rejected for Hertz] | kick alone; spring f .8 z .5, alternating direction |
| Lunge through a 3D world (Blood Night) | [used] | camera z impulse decaying |
| Walls slam / lattice contract | [used] | Blood Night, decays 0.18 s |
| Root-based rebuild of a fractal | [used] | Blood Night: chord root → genome |
| **Microscope focus rack** (Hertz kick alone) | [used] | 3 focal planes of the cell; each kick racks focus to the next via a slow spring (f .35 z .85): the plane in focus = hard XDoG lines, others soft/faint (DoG radii grow with defocus); a raking light turned by each kick (spring f .25) swings the shadows; ice/steel only. Lesson: rings/rays on top read as an effect; a structure revealed from the content reads as the work. |
| Strobe / inverted flicker | [rejected for Hertz] | flash-capped elsewhere |
| Tremor / jitter | [rejected] | "too flashy" |
| Side jolt (instant turn) | [rejected] | replaced by the spring sway |

### 2.1 Screen-space shockwave **[used]**
Inside a band around a growing radius, each pixel samples the frame a little outward, sin-shaped across the band:
```
d = |p - c| (aspect-corrected);  R(t) = 1.15 (1 - e^(-1.6 t));  w = .06 + .1 t
t' = (d - R) / w;  if |t'| < 1:  uv += -dir * sin(pi (t'/2 + .5)) * .035 * s * e^(-1.3 t)
rim = e^(-40 t'^2) (thin light);  split red/blue along the band
```
Up to three rings at once (the rhythm as concentric waves). Source: game impact shaders
([gist](https://gist.github.com/jimmyjonezz/7866f962c10a2c77c094fe76e093fd4f), [Godot](https://godotshaders.com/shader/distortion/)),
refraction = "sampling the frame at a slightly wrong place" ([GameDev.net](https://gamedev.net/shaderlab/52-screen-space-refraction/)).

---

## 3. Snare / pad vocabulary (input 2: structure, form, colour, figures)

| Effect | Status | Notes |
|---|---|---|
| Pitch class → fractal genome (fold scale, angles, offset) | [used] | Blood Night nave; same note, same form |
| Extra fold iterations per hit (5 → 7, faded) | [used] | fractal depth |
| Kaleidoscope symmetry / blade angle / moiré by pitch | [used] | Hertz interference |
| Nested kaleidoscope | [used] | Hertz |
| Hard hit → log-polar (spiral) space | [used] | Hertz |
| Neon cell figure per note (XDoG lines + skin) | [used] | Hertz, section 5 |
| Gold → orange → red by pitch, gliding | [used] | Hertz "Gold on Ice" |
| Pitch class → Menger-fold gold genome (scale 2.7-3.15, offset, two turns); hit grows up to 3 folds, faded; inner faces of the holes glow (lantern) | [used] | Doom temple 2026-12-22: idol cores, gate crests, pyramid crowns; their gold lights the scene. Fold scale ≤ 2.2 fills space (solid blobs); 2.5 gives cushions |
| Blossom overlay in the feedback pass | [rejected] | "approach is so wrong" (and nave has no feedback) |
| Rings for the pad | [rejected] | 2026-11-20 |

---

## 4. Colour

### 4.1 Colour theory for a stage **[used]**
Cold ground (steel, teal, ice), warm accents (gold/orange/red) on their complement: the accent glows hardest. Keep the
director's cut colours inside the ground palette so warmth comes only from the player.

### 4.2 Cosine palettes **[candidate]**
`col(t) = a + b * cos(2π (c t + d))`: a = brightness, b = contrast, c = frequency, d = phase; one line, any smooth
palette, ideal for "colour by pitch" ramps. Source: [Inigo Quilez](https://iquilezles.org/articles/palettes).

### 4.3 OKLab / OKLCH interpolation **[candidate]**
Interpolating colours in sRGB goes muddy in the middle; OKLab keeps lightness and hue honest. Use OKLab for straight
blends (the safer default), OKLCH when the hue path should be controlled (shortest arc). Convert sRGB → linear → OKLab
(matrices + cube roots), mix, invert. Source: Björn Ottosson ([interview](https://smashingmagazine.com/2024/10/interview-bjorn-ottosson-creator-oklab-color-space/)).

### 4.4 Tone mapping with a path to white (AgX) **[candidate]**
Per-channel curves send saturated colours to the "notorious six" and never to white; AgX desaturates before the curve
so highlights have a path to white and colour holds. Tone map once at the end; keep feedback buffers linear.
Source: [darktable AgX](https://docs.darktable.org/usermanual/5.6/en/module-reference/processing-modules/agx/).
Current page: ACES-like curve with luminance-carried hue (keeps highlight colour).

### 4.5 Hue of a note **[used]**
Fifths apart = neighbours on the wheel: `hue = ((pc * 7) % 12) / 12`. Gold palettes: hue 0 (red) … 0.15 (gold) by height.

---

## 5. Texture and resolution

### 5.1 XDoG lines (eXtended Difference of Gaussians) **[used]**
Turns photographs into clean lines: blur twice (σ and kσ), subtract, soft-threshold.
```
D = G_σ - G_kσ                    (here: rings of 8 taps at 1.5 px and 4 px)
line = clamp(tanh(φ (D - ε)), 0, 1) * signalMask     φ 40, ε .02, mask (lum - .06)/.08
```
Draw the line in the source's own hue at full saturation. Measured on the cell micrographs: 5-33 % of pixels lines,
60-92 % black. (First version `0.5(1+tanh)` left a 0.23 grey floor: always zero the floor.)
Source: Winnemöller, Kyprianidis, Olsen 2012 ([Adobe](https://research.adobe.com/publication/xdog-advanced-image-stylization-with-extended-difference-of-gaussians),
[PDF](https://www.cs.princeton.edu/courses/archive/spring15/cos426/papers/Winnemoeller12.pdf)).

### 5.2 Skin / membrane shading **[used]**
Luminance as a height map → normal from its gradient → diffuse (raking light) + narrow specular (power ~24) for a wet
sheen. Under the lines. Cheap (4 extra taps).

### 5.3 Reaction-diffusion (Gray-Scott) **[candidate]**
Two chemicals, `A' = Da∇²A - AB² + f(1-A)`, `B' = Db∇²B + AB² - (k+f)B`; Da 1, Db .5. Coral f .0545 k .062;
f/k move across spots, stripes, mazes, mitosis. Procedural skin, coral, moss. Audio: kick injects B (a splash), snare
shifts f/k (the pattern changes species). Cost: a ping-pong compute pass, 5 fetches with bilinear tricks.
Source: [Karl Sims RD tool](https://www.karlsims.com/rdtool-help.html), [GameDev.net](https://gamedev.net/shaderlab/49-reaction-diffusion-patterns/),
[WebGPU multiscale Turing](https://rreusser.github.io/notebooks/multiscale-turing-patterns).

### 5.4 Anisotropic Kuwahara (painterly) **[candidate]**
Structure tensor → local orientation and anisotropy → an elliptical Kuwahara filter: painterly abstraction that keeps
edges. Two passes (tensor, filter). Source: Kyprianidis, Kang, Döllner 2009
([EG](https://diglib.eg.org/handle/10.2312/CGF.v28i7pp1955-1963)); Blender realtime compositor implementation.

### 5.5 Banding and grain **[partly used]**
Dither every output with noise (blue noise best: tileable texture, animated so it does not become "orange peel"); grain
after a clamped sharpen. Page: per-pixel noise grain, `lit`-gated (black stays black).
Source: [Moments in Graphics blue noise](https://momentsingraphics.de/BlueNoise.html), [Meta dithering snippets](https://developers.meta.com/vr/blog/tech-note-shader-snippets-for-efficient-2d-dithering/).

### 5.6 Photo material **[used]**
Public-domain only (NIH, CDC, NASA, NOAA, LoC, Met CC0 via Wikimedia Commons; API rate-limits: 5-6 s between calls).
Look at every picture before shipping; crop panels, insets, mounts. Tracked in git under `visuals/cells/<song>/` with
CREDITS.txt (the media zip needs a release; small sets do not).
Paintings work too (Naga, 2026-12-21: Crespi, La Tour, Caravaggio, Goya, Rembrandt, Bruegel, Ensor, an 1870 photo):
old paintings are dark, so stretch each one's levels once in the file (1st-99.5th percentile, mid tone ~.42) or the
lamp lights nothing (measured: Crespi's mean luma .07 → black frame). A concept's pictures belong to its parts (the
confession's six behind a confessional screen, the party's six with it gone).

### 5.8 Night film (Naga, 2026-12-21) **[used]**
His ask: "an aesthetical value like a dark horror movie and lights and generative visuals". Raymarched corridor of
rough bone ribs and hanging roots in wispy fog (density = .008 + .11 noise², so beams show and the rest stays black);
two lights only: a torch from the camera (the kick swings it, brightens it; it mostly lights surfaces, .4 in fog) and a
red lamp far ahead backlighting the fog (the kick flares it, the song's footsteps breathe it), so anything standing in
the corridor is a silhouette. Snare: twists and re-knots the ribs (pitch), stains the red toward ember, stands a
long-armed figure ahead until its note dies. Grade: pow 1.3 for deep blacks, soft shoulder, film grain, dark corners.

### 5.9 Relic collage: cut-outs as the parts of generative figures (Bonedub, 2026-12-27) **[used]**
His ask: real things, not abstract shapes; photos "deconstructed", cut along the object's own outline ("if there is a
tree you cut the tree's shape"), the pieces becoming parts of procedural, recursive, feedback figures. 31 public-domain
Commons photos cut with rembg (isnet-general-use; tools/cutouts.py; a cut covering <2% or >90% of the frame is skipped),
512 px transparent squares in a mipmapped texture array, drawn as instanced quads with premultiplied "over" blending
(never additive: the pieces must occlude, not burn white), big pieces underneath. Figures rebuilt every frame on the
CPU: a recursive tree (each branch a bone, skulls/shells at the tips, depth 4-7 by energy), a golden-angle bloom, a
k-fold mandala with mirrored alternates, a double spine, a droste of rings falling in forever. Kick: springs throw the
pieces outward (about 1 Hz, settles in 1.5 s), push-in and turn, a dim light lift (capped .85). Snare: a new figure
(symmetry k and spread from the pitch), the pieces glide into it (tau .07 + .75 * morph). First kick tuning burned the
frame cream-white (push .16, light +.5); halved. Photos keep 80-100% of their own colour.
3D + dramatic light (same day, his ask): world positions projected by an orbiting perspective camera (CPU), sorted far
to near, depth fog to black; a key light circling the figure lights each cut-out through a relief normal from its
alpha + luma (sampled at mip 2.5 and bump x1.6: sharper made contour bands), half-lambert (.4 + .6 diff) or the
pieces went murky; a backlight fixed in view space behind the figure rims the edges and glows in the fog (keep the glow
tiny: the page feedback stacks the background about 5x, .32 filled the frame orange). The synth never changes the
colour here (padStill).

### 5.7 A picture lit by the drums (Naga) **[rejected 2026-12-21]** (paintings under a confessional screen, shards, tiles: "not aesthetic and visually attractive at all"; also Red Blind's tiles/slats/fixed shapes rejected)
Inside the study's own one-red ramp: picture luma (levels stretched) × the kick's lamp (on at once, ~5 s fade) with a
raking light on the relief (normal from the luma gradient, angle swung by each kick, glides τ 1.1 s); each kick also
pushes in (+.1 zoom, home over 8 s) and pans to a new spot (τ 1.6 s): "fast response, slow movement" as
`x += (to - x)(1 - e^(-dt/τ))`, which starts at full speed and glides. The snare: XDoG lines of the picture (dark side
only: both sides drew contour noise on smooth gradients), the screen's holes and size by pitch, shards in the party,
ember tint by pitch, a hard note turns the picture. Checked offline (wgpu render of the WGSL with set uniforms): mean
and white% per case, then looked at.

---

## 6. Light

### 6.1 Bloom **[used]**
Mip-chain bloom (13-tap downsample with Karis average on the first, 9-tap tent upsample: the Call of Duty / Sledgehammer
scheme, as in ARM's dual filter). Keep it low when the picture is busy (bloomAdd .02 in Hertz; .12 burned white).
Source: Bjørge, SIGGRAPH 2015 [notes](https://community.arm.com:443/cfs-file/__key/communityserver-blogs-components-weblogfiles/00-00-00-20-66/siggraph2015_2D00_mmg_2D00_marius_2D00_notes.pdf).

### 6.2 Light shafts as a post-process **[rejected for Hertz]** ("dissolves in white", then "I don't like it") (Hertz kick-alone, 2026-12-20: 24 steps, weight .94, through the bloom, cap .6)
March samples from each pixel toward the light in screen space, accumulate an occlusion mask with decay and weight
(radial blur at heart); render at half resolution. Gives god rays through any picture (cells, lattices).
Source: Mitchell, GPU Gems 3 ch. 13 ([NVIDIA](https://developer.nvidia.com/gpugems/gpugems3/part-ii-light-and-shadows/chapter-13-volumetric-light-scattering-post-process)).

### 6.3 Fog, mist, lamps **[used]**
Blood Night: crimson mist and blood/moon lamps; a kick bursts the mist and fires the lamp (light belongs to the kick).

### 6.4 Envelope light, capped **[used]**
Whole-frame brightness from the hit envelope (post `a.w`), peak .85; kick-only light dim (.35-.55) and slow (0.1 s up,
2.5 s down) so motion shows without a flash.

---

## 7. Feedback (the recursion)

- Max-based recursion (`max(new, prev * decay)`) cannot exceed its brightest source, but at high decay with bloom on top
  it reads as a white haze: give dim generations a **die-back to black** (fade term ×3 for line songs) **[used]**.
- Fixed network for a song (`fbMode`, e.g. FRACTAL 3: three shrinking copies) turns figures into textures of
  themselves **[used]**; long trails `trailDecay .975` per frame for the kick's scroll to carry **[used]**.
- Scroll via tap offsets (each tap reads from above) **[used]**; curl-noise advection of the read position **[used]**.
- Slit-scan (each row from a different past frame) **[candidate]**: needs a frame history ring buffer.
- Rutt-Etra scan lines (luminance displaces horizontal lines in z) **[candidate]**
  ([Holzer 2024](https://audiovisualsymposium.github.io/symposiumnotes/2024/Holzer-Reenacting_Scan_Processing_Instruments.pdf)).
- Datamosh (motion vectors applied to a stale frame) **[candidate]**.

---

## 8. Timing and sync

- Perception: audio leading video is noticed at ~40 ms (harder to tolerate), video leading audio at ~60 ms; windows
  widen with content (75 ms lead / 188 ms lag for an impact). Hits must land on the frame they are heard
  ([NIH review](https://pmc.ncbi.nlm.nih.gov/articles/PMC4451240), [Frontiers 2015](https://www.frontiersin.org/articles/10.3389/fpsyg.2015.00736/full)).
- Our path: the app detects the onset (input), sends `hit`/`hit2` over SSE, the page reacts the next frame: keep the
  page's frame time under budget (the GPU cap is ~60 fps; see lisztmachine-visuals memory), never queue work behind a
  slow frame.
- Attack instant, motion through springs: the *start* of the response is on the hit frame even when the glide is long.

---

## 9. Safety and stage

- WCAG 2.3.1: no more than three general or red flashes in any one second (or below the area/luminance thresholds);
  saturated red flashing is the most dangerous. The director caps the strobe at 3/s; keep every new flash-like effect
  under the same cap ([W3C](https://www.w3.org/WAI/WCAG22/Understanding/three-flashes-or-below-threshold.html)).
- Projection: a pale wall lifts mid-tones; darken photo mid-tones (`dk = c³`) and keep black black (grain only on lit
  pixels).

---

## 10. Verification habits (how to check without the kit)

- WGSL: compile with wgpu-native (`pip install wgpu`; extract `COMMON + POST`, `MIX` alone, a study's template with
  `${...}` filled) and confirm the checker catches an undefined name.
- JS: `new Function(script)` for every `<script>` block.
- Image operators: run the same formula in numpy on the real assets and look at the result before shipping (XDoG grey
  floor was caught this way).
- Motion: simulate the spring at 60 fps in node and read the largest per-frame step, the overshoot, the settle time.
- Uniform layouts: when a struct grows, grow the buffer (`size = 16 * vec4 count`) and the Float32Array together.
- Still unverifiable here: how it looks projected, frame cost on his Mac. Say so every time.

---

## 11. Backlog of ideas, by song type

- Cells/organic (Hertz): PBD membrane punched by the kick; reaction-diffusion skin seeded by snare notes; physarum
  veins growing along the cell's XDoG lines.
- Fractal worlds (Blood Night): light shafts through the lattice from the blood moon on kicks; OKLCH-interpolated lamp
  colours.
- Any song: cosine palette per song as its pitch→colour ramp; blue-noise dither on the output; AgX-style tone map.
