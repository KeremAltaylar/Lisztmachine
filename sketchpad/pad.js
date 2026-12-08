{
// Lisztmachine Sketch Pad. Songs: songs/<id>.json (tools/sketch_export.py). Notes: [beat, length, midi, velocity].
// Kept: edits in localStorage per song (a draft), sent parts in db asks/<id>, saved lanes in db sketches/<song>,
// Claude's answers in db takes/<id> (song, from, to, name, meta, lanes {id: encoded}, audio 'takes/<file>.mp3').
const $ = (id) => document.getElementById(id);
const NN = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
const nname = (m) => NN[m % 12] + (Math.floor(m / 12) - 1);
const esc = (s) => String(s).replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
const enc = (ns) => ns.map((n) => n.map((v) => +(+v).toFixed(4)).join(',')).join(';');
const dec = (s) => (s ? String(s).split(';').map((x) => x.split(',').map(Number)).filter((n) => n.length === 4 && n.every(Number.isFinite)) : []);
const GROUPS = [['rhythm', 'Rhythm'], ['bass', 'Bass'], ['harmony', 'Harmony'], ['melody', 'Melody']];
const HIT = { boom: 'kick', pulse: 'kick', kick: 'kick', ground: 'low', body: 'skin', perc: 'rim', snare: 'snare', metal: 'bell', tick: 'hat', hat: 'hat',
  texture: 'shaker', impact: 'tom', fx: 'glitch', mallet: 'skin' };
const MODES = { 'minor': [0, 2, 3, 5, 7, 8, 10], 'harmonic minor': [0, 2, 3, 5, 7, 8, 11], 'phrygian': [0, 1, 3, 5, 7, 8, 10], 'dorian': [0, 2, 3, 5, 7, 9, 10], 'major': [0, 2, 4, 5, 7, 9, 11] };

const S = { index: [], song: null, pristine: null, part: 0, page: 0, tab: 'rhythm', pick: {}, muted: new Set(), solo: null, undo: [], dirty: new Set(),
  ask: 'Continue', db: null, takes: [], unsub: null, sel: null };

// ------------------------------------------------------------------ loading
async function boot() {
  try { S.index = await (await fetch('songs/index.json')).json(); }
  catch (e) { $('stage').innerHTML = '<div class="msg err">The song list did not load. Reload the page to try again.</div>'; return; }
  $('song').innerHTML = S.index.map((s) => `<option value="${esc(s.id)}">${esc(s.title)}</option>`).join('') + '<option value="new">New sketch</option>';
  let start = 'wake'; try { start = localStorage.getItem('pad:last') || start; } catch (e) {}
  if (!S.index.some((s) => s.id === start) && start !== 'new') start = S.index[0].id;
  $('song').value = start; await openSong(start);
}
async function openSong(id) {
  stop(); $('stage').innerHTML = '<div class="msg">Loading…</div>';
  try {
    if (id === 'new') S.pristine = blankSketch();
    else S.pristine = await (await fetch(`songs/${encodeURIComponent(id)}.json`)).json();
  } catch (e) { $('stage').innerHTML = '<div class="msg err">This song did not load. Pick it again to retry.</div>'; return; }
  S.song = JSON.parse(JSON.stringify(S.pristine)); S.part = 0; S.page = 0; S.undo = []; S.dirty = new Set(); S.sel = null; S.muted = new Set(); S.solo = null;
  try { localStorage.setItem('pad:last', id); const d = JSON.parse(localStorage.getItem('pad:' + id) || 'null'); if (d) applyDraft(d); } catch (e) {}
  for (const [g] of GROUPS) S.pick[g] = (S.song.lanes.find((l) => l.group === g) || {}).id;
  if (!S.song.lanes.some((l) => l.group === S.tab)) S.tab = (S.song.lanes[0] || { group: 'rhythm' }).group;
  subscribeTakes(); render();
}
function blankSketch() {
  const L = (id, label, group) => ({ id, label, sound: '', group, notes: [] });
  return { id: 'new', title: 'New sketch', bpm: 120, root: 2, mode: 'minor', scale: MODES.minor.map((p) => (p + 2) % 12).sort((a, b) => a - b),
    parts: [{ name: 'A', bar: 0, bars: 8 }, { name: 'B', bar: 8, bars: 8 }],
    lanes: [L('kick', 'Kick', 'rhythm'), L('snare', 'Snare', 'rhythm'), L('hat', 'Hat', 'rhythm'), L('perc', 'Perc', 'rhythm'), L('bass', 'Bass', 'bass'),
      L('chord', 'Chords', 'harmony'), L('lead', 'Melody', 'melody')] };
}
function applyDraft(d) {
  for (const [id, s] of Object.entries(d.lanes || {})) { const l = S.song.lanes.find((x) => x.id === id); if (l) { l.notes = dec(s); S.dirty.add(id); } }
  if (d.bpm && S.song.id === 'new') { S.song.bpm = d.bpm; S.song.root = d.root; S.song.mode = d.mode; S.song.scale = d.scale; }
}
let draftT = 0;
function saveDraft() {
  clearTimeout(draftT);
  draftT = setTimeout(() => {
    const lanes = {}; for (const id of S.dirty) lanes[id] = enc(lane(id).notes);
    const d = { lanes }; if (S.song.id === 'new') Object.assign(d, { bpm: S.song.bpm, root: S.song.root, mode: S.song.mode, scale: S.song.scale });
    try { localStorage.setItem('pad:' + S.song.id, JSON.stringify(d)); } catch (e) {}
  }, 400);
}

// ------------------------------------------------------------------ helpers
const lane = (id) => S.song.lanes.find((l) => l.id === id);
const part = () => S.song.parts[S.part];
function win() { const p = part(); const bars = Math.min(8, p.bars - S.page * 8); const from = (p.bar + S.page * 8) * 4; return { from, to: from + bars * 4, bars }; }
const inWin = (n, w) => n[0] >= w.from - 1e-6 && n[0] < w.to - 1e-6;
function remember(id) { S.undo.push([id, lane(id).notes.map((n) => n.slice())]); if (S.undo.length > 60) S.undo.shift(); $('undo').disabled = false; }
function changed(id) { lane(id).notes.sort((a, b) => a[0] - b[0] || a[2] - b[2]); S.dirty.add(id); saveDraft(); markParts(); }
function typical(l) {
  const c = {}; for (const n of l.notes) c[n[2]] = (c[n[2]] || 0) + 1;
  const best = Object.entries(c).sort((a, b) => b[1] - a[1])[0];
  return best ? +best[0] : ({ kick: 36, snare: 38, hat: 42, perc: 39 }[l.id] || 48);
}

// ------------------------------------------------------------------ render
function render() {
  const s = S.song, w = win();
  const scale = s.scale.length >= 5 ? s.scale.map((p) => NN[p]).join(' ') : 'drums only';
  $('meta').innerHTML = s.id === 'new'
    ? `<label><b>tempo </b><input type="number" id="bpm" min="40" max="240" value="${s.bpm}" style="width:5em"></label>
       <label><b>key </b><select id="root">${NN.map((n, i) => `<option value="${i}"${i === s.root ? ' selected' : ''}>${n}</option>`).join('')}</select>
       <select id="mode">${Object.keys(MODES).map((m) => `<option${m === s.mode ? ' selected' : ''}>${m}</option>`).join('')}</select></label>`
    : `<span><b>tempo </b>${s.bpm} bpm</span><span><b>scale </b>${esc(scale)}</span><span><b>part </b>${part().bars} bars</span>`;
  if (s.id === 'new') {
    $('bpm').onchange = (e) => { s.bpm = Math.max(40, Math.min(240, +e.target.value || 120)); saveDraft(); };
    $('root').onchange = $('mode').onchange = () => { s.root = +$('root').value; s.mode = $('mode').value; s.scale = MODES[s.mode].map((p) => (p + s.root) % 12).sort((a, b) => a - b); saveDraft(); render(); };
  }
  const parts = s.parts.map((p, i) => `<button class="chip" data-i="${i}" aria-pressed="${i === S.part}">${esc(p.name)} <small>${p.bars}</small></button>`).join('');
  const pages = part().bars > 8 ? `<span class="lab" style="margin-left:12px">Bars</span>` + Array.from({ length: Math.ceil(part().bars / 8) }, (_, i) =>
    `<button class="chip" data-page="${i}" aria-pressed="${i === S.page}">${i * 8 + 1}–${Math.min(part().bars, i * 8 + 8)}</button>`).join('') : '';
  $('parts').innerHTML = parts + pages; markParts();
  $('tabs').innerHTML = GROUPS.map(([g, n]) => `<button class="tab" role="tab" data-g="${g}" aria-selected="${g === S.tab}">${n}</button>`).join('');
  $('chords').style.gridTemplateColumns = `repeat(${w.bars},minmax(0,1fr))`;
  $('chords').innerHTML = chordNames(w).map((c, i) => `<div class="chord"><span>${S.page * 8 + i + 1}</span>${esc(c)}</div>`).join('');
  $('asks').innerHTML = ['Continue', 'Improve', 'Vary', 'Harmonise'].map((a) => `<button class="chip" data-ask="${a}" aria-pressed="${a === S.ask}" style="flex:1 1 45%;justify-content:center">${a}</button>`).join('');
  if (S.tab === 'rhythm') renderGrid(w); else renderRoll(w);
  renderTakes();
}
function markParts() {
  const s = S.song;
  document.querySelectorAll('#parts [data-i]').forEach((b) => {
    const p = s.parts[+b.dataset.i], from = p.bar * 4, to = from + p.bars * 4;
    const edited = [...S.dirty].some((id) => { const now = lane(id).notes.filter((n) => n[0] >= from && n[0] < to), was = (S.pristine.lanes.find((l) => l.id === id) || { notes: [] }).notes.filter((n) => n[0] >= from && n[0] < to); return enc(now) !== enc(was); });
    b.classList.toggle('edited', edited); b.title = edited ? 'You changed this part' : '';
  });
}
function chordNames(w) {
  const T = [['', [0, 4, 7]], ['m', [0, 3, 7]], ['dim', [0, 3, 6]], ['aug', [0, 4, 8]], ['sus4', [0, 5, 7]], ['sus2', [0, 2, 7]], ['5', [0, 7]]];
  const L = S.song.lanes.filter((l) => l.group === 'harmony' || l.group === 'bass');
  return Array.from({ length: w.bars }, (_, b) => {
    const a = w.from + b * 4, z = a + 4, wt = new Array(12).fill(0); let low = 999;
    for (const l of L) for (const n of l.notes) { const o = Math.min(z, n[0] + n[1]) - Math.max(a, n[0]); if (o > 0) { wt[n[2] % 12] += o; if (n[2] < low) low = n[2]; } }
    if (!wt.some((x) => x > 0)) return '–';
    let best = null;
    for (let r = 0; r < 12; r++) for (const [q, iv] of T) {
      const sc = iv.reduce((s, i) => s + (wt[(r + i) % 12] > 0 ? wt[(r + i) % 12] : -2), 0) + (low % 12 === r ? 2 : 0) - (q === '5' ? 1.5 : 0);
      if (!best || sc > best[0]) best = [sc, NN[r] + q];
    }
    return best[1];
  });
}

// ---- the drum grid
function renderGrid(w) {
  $('pickrow').style.display = 'none'; $('chordrow').style.display = '';
  const L = S.song.lanes.filter((l) => l.group === 'rhythm'), steps = w.bars * 16;
  if (!L.length) { $('stage').innerHTML = `<div class="msg">This song has no rhythm lanes yet.<br><button class="add" id="addBtn" style="margin-top:12px;padding:0 16px">+ Add an instrument</button></div>`; $('addBtn').onclick = openAdd; return; }
  $('stage').innerHTML = L.map((l) => {
    const on = new Map();
    for (const n of l.notes) if (inWin(n, w)) { const i = Math.floor((n[0] - w.from) * 4 + 1e-6); on.set(i, Math.max(on.get(i) || 0, n[3])); }
    const cells = Array.from({ length: steps }, (_, i) => {
      const v = on.get(i), cls = v ? (v < 70 ? 'soft' : 'on') : i % 16 === 0 ? 'bar' : i % 4 === 0 ? 'beat' : '';
      return `<button class="cell ${cls}" data-i="${i}" aria-label="${esc(l.label)}, bar ${S.page * 8 + Math.floor(i / 16) + 1} step ${i % 16 + 1}${v ? ', hit' : ''}"></button>`;
    }).join('');
    return `<div class="lane"><button class="lname" data-mute="${esc(l.id)}" aria-pressed="${S.muted.has(l.id)}" title="Click to mute in the preview"><span>${esc(l.label)}</span><small>${esc(l.sound || '')}</small></button>
      <div class="cells" data-lane="${esc(l.id)}" style="grid-template-columns:repeat(${steps},minmax(0,1fr))">${cells}</div></div>`;
  }).join('') + `<button class="add" id="addBtn">+ Add an instrument: a new lane you can write to</button><div class="head" id="head"></div>`;
  $('addBtn').onclick = openAdd;
}
function gridClick(e) {
  const c = e.target.closest('.cell'); if (!c) return;
  const id = c.parentElement.dataset.lane, l = lane(id), w = win(), i = +c.dataset.i, a = w.from + i / 4, z = a + .25;
  remember(id);
  const hits = l.notes.filter((n) => n[0] >= a - 1e-6 && n[0] < z - 1e-6);
  if (hits.length) l.notes = l.notes.filter((n) => !hits.includes(n));
  else { l.notes.push([a, .25, typical(l), 100]); if (ctx) voice(l, [0, .25, typical(l), 100], ctx.currentTime + .01); }
  changed(id); renderGrid(w);
}

// ---- the piano roll
let cv = null, rows = [], geo = null;
function renderRoll(w) {
  $('chordrow').style.display = S.tab === 'harmony' || S.tab === 'bass' || S.tab === 'melody' ? '' : 'none';
  const L = S.song.lanes.filter((l) => l.group === S.tab);
  $('pickrow').style.display = '';
  $('pick').innerHTML = L.map((l) => `<button class="chip" data-pick="${esc(l.id)}" aria-pressed="${l.id === S.pick[S.tab]}">${esc(l.label)} <small>${esc(l.sound || '')}</small></button>`).join('')
    + (L.length ? `<button class="chip" id="soloBtn" aria-pressed="${S.solo === S.pick[S.tab]}">Hear only this lane</button>` : '');
  if (!L.length) { $('stage').innerHTML = `<div class="msg">This song has no ${S.tab} lanes yet.<br><button class="add" id="addBtn" style="margin-top:12px;padding:0 16px">+ Add an instrument</button></div>`; $('addBtn').onclick = openAdd; return; }
  const l = lane(S.pick[S.tab]) || L[0]; S.pick[S.tab] = l.id;
  const dflt = { bass: [28, 52], harmony: [48, 74], melody: [55, 84] }[S.tab];
  let lo = 127, hi = 0; for (const n of l.notes) { lo = Math.min(lo, n[2]); hi = Math.max(hi, n[2]); }
  if (lo > hi) [lo, hi] = dflt; lo -= 2; hi += 2;
  if (hi - lo > 30) { const ws = l.notes.filter((n) => inWin(n, w)).map((n) => n[2]).sort((a, b) => a - b); const mid = ws.length ? ws[ws.length >> 1] : (lo + hi) >> 1; lo = mid - 15; hi = mid + 15; }
  const used = new Set(l.notes.filter((n) => inWin(n, w)).map((n) => n[2] % 12)), sc = S.song.scale.length >= 5 ? new Set(S.song.scale) : null;
  rows = []; for (let m = hi; m >= lo; m--) if (!sc || sc.has(m % 12) || used.has(m % 12)) rows.push(m);
  $('stage').innerHTML = `<div class="roll"><div class="keys">${rows.map((m) => `<div style="${S.song.scale[0] !== undefined && m % 12 === (S.song.root ?? -1) ? 'color:var(--ink)' : ''}">${nname(m)}</div>`).join('')}</div>
    <div class="cv"><canvas id="cv" tabindex="0" aria-label="Piano roll for ${esc(l.label)}: click to add a note, drag to move, Delete removes the selected note"></canvas></div></div>
    <button class="add" id="addBtn">+ Add an instrument</button><div class="head" id="head"></div>`;
  $('addBtn').onclick = openAdd;
  cv = $('cv'); bindRoll(); new ResizeObserver(drawRoll).observe(cv.parentElement); drawRoll();
}
function drawRoll() {
  if (!cv || !cv.isConnected) return;
  const w = win(), r = cv.parentElement.getBoundingClientRect(), dpr = devicePixelRatio || 1;
  cv.width = r.width * dpr; cv.height = r.height * dpr;
  const g = cv.getContext('2d'); g.setTransform(dpr, 0, 0, dpr, 0, 0);
  const W = r.width, H = r.height, rh = H / rows.length, span = w.to - w.from;
  geo = { W, H, rh, span, from: w.from };
  const css = getComputedStyle(document.documentElement), col = (v) => css.getPropertyValue(v).trim();
  rows.forEach((m, i) => { g.fillStyle = i % 2 ? col('--ground') : col('--panel'); g.fillRect(0, i * rh, W, rh); });
  for (let b = 0; b <= span * 4; b++) { const x = Math.round(b / 4 / span * W) + .5; g.strokeStyle = b % 16 === 0 ? col('--dim') : b % 4 === 0 ? col('--hair') : col('--raised'); g.globalAlpha = b % 4 === 0 ? 1 : .5; g.beginPath(); g.moveTo(x, 0); g.lineTo(x, H); g.stroke(); }
  g.globalAlpha = 1;
  const X = (b) => (b - w.from) / span * W, me = S.pick[S.tab];
  for (const l of S.song.lanes) if (l.group === S.tab && l.id !== me) for (const n of l.notes) {
    const i = rows.indexOf(n[2]); if (i < 0 || !inWin(n, w)) continue;
    g.fillStyle = col('--hair'); g.fillRect(X(n[0]) + 1, i * rh + 2, Math.max(3, n[1] / span * W - 2), rh - 4);
  }
  for (const n of lane(me).notes) {
    const i = rows.indexOf(n[2]); if (i < 0 || n[0] + n[1] <= w.from || n[0] >= w.to) continue;
    g.globalAlpha = .45 + .55 * n[3] / 127; g.fillStyle = col('--lamp');
    g.fillRect(X(n[0]) + 1, i * rh + 1, Math.max(3, n[1] / span * W - 2), rh - 2);
    if (n === S.sel) { g.globalAlpha = 1; g.strokeStyle = col('--ink'); g.lineWidth = 2; g.strokeRect(X(n[0]) + 1, i * rh + 1, Math.max(3, n[1] / span * W - 2), rh - 2); }
  }
  g.globalAlpha = 1;
}
function bindRoll() {
  let drag = null;
  const at = (e) => { const r = cv.getBoundingClientRect(); const x = e.clientX - r.left, y = e.clientY - r.top;
    return { x, y, beat: geo.from + x / geo.W * geo.span, row: Math.max(0, Math.min(rows.length - 1, Math.floor(y / geo.rh))) }; };
  const hit = (p) => lane(S.pick[S.tab]).notes.find((n) => n[2] === rows[p.row] && p.beat >= n[0] && p.beat < n[0] + n[1]);
  const snap = (b) => Math.round(b * 4) / 4;
  cv.onpointerdown = (e) => {
    const p = at(e), id = S.pick[S.tab], l = lane(id); remember(id);
    let n = hit(p), mode = 'move';
    if (n) {
      const xEnd = (n[0] + n[1] - geo.from) / geo.span * geo.W;
      mode = e.shiftKey ? 'vel' : xEnd - p.x < 7 ? 'len' : 'move';
    } else {
      n = [Math.floor(p.beat * 4) / 4, S.tab === 'harmony' ? 1 : .5, rows[p.row], 96]; l.notes.push(n); mode = 'len';
      if (ctx) voice(l, [0, .3, n[2], 96], ctx.currentTime + .01);
    }
    S.sel = n; drag = { id, n, mode, p0: p, b0: n[0], r0: rows.indexOf(n[2]), l0: n[1], v0: n[3], moved: false };
    try { cv.setPointerCapture(e.pointerId); } catch (_) {}
    drawRoll();
  };
  cv.onpointermove = (e) => {
    if (!drag) return; const p = at(e), n = drag.n, w = win(); drag.moved = true;
    if (drag.mode === 'move') { n[0] = Math.max(w.from, Math.min(w.to - .25, drag.b0 + snap(p.beat - drag.p0.beat))); const r = Math.max(0, Math.min(rows.length - 1, drag.r0 + p.row - drag.p0.row)); n[2] = rows[r]; }
    else if (drag.mode === 'len') n[1] = Math.max(.25, snap(p.beat - n[0]) || .25);
    else n[3] = Math.max(1, Math.min(127, Math.round(drag.v0 + (drag.p0.y - p.y))));
    drawRoll();
  };
  cv.onpointerup = () => { if (!drag) return; if (!drag.moved && drag.mode !== 'len') S.undo.pop(); else changed(drag.id); drag = null; $('undo').disabled = !S.undo.length; drawRoll(); chordsOnly(); };
  cv.ondblclick = (e) => { const p = at(e), id = S.pick[S.tab], n = hit(p); if (!n) return; remember(id); lane(id).notes = lane(id).notes.filter((x) => x !== n); S.sel = null; changed(id); drawRoll(); chordsOnly(); };
  cv.onkeydown = (e) => {
    const id = S.pick[S.tab], n = S.sel; if (!n) return;
    const r = rows.indexOf(n[2]), w = win(); let used = true; remember(id);
    if (e.key === 'Delete' || e.key === 'Backspace') { lane(id).notes = lane(id).notes.filter((x) => x !== n); S.sel = null; }
    else if (e.key === 'ArrowUp' && r > 0) n[2] = rows[r - 1];
    else if (e.key === 'ArrowDown' && r < rows.length - 1) n[2] = rows[r + 1];
    else if (e.key === 'ArrowLeft') n[0] = Math.max(w.from, n[0] - .25);
    else if (e.key === 'ArrowRight') n[0] = Math.min(w.to - .25, n[0] + .25);
    else { used = false; S.undo.pop(); }
    if (used) { e.preventDefault(); changed(id); drawRoll(); chordsOnly(); }
  };
}
function chordsOnly() { $('chords').innerHTML = chordNames(win()).map((c, i) => `<div class="chord"><span>${S.page * 8 + i + 1}</span>${esc(c)}</div>`).join(''); }

// ------------------------------------------------------------------ preview audio (a lookahead scheduler; sounds are stand-ins)
let ctx = null, out = null, bufs = {}, timer = 0, t0 = 0, cursor = 0, playing = false, voices = 0;
// The song's effects, from its palette: a reverb send per lane (send all / send <part>) and the tempo-synced delays
// (delay <part> beats feedback mix; 'throws' lanes send half). ponytail: no shimmer, and a generated room, not the engine's reverb.
let verb = null, buses = {}, busSong = '', fxOn = localStorage.getItem('pad:fx') !== 'off';
function room(sec) {
  const n = Math.round(ctx.sampleRate * sec), b = ctx.createBuffer(2, n, ctx.sampleRate);
  for (let c = 0; c < 2; c++) { const d = b.getChannelData(c); let lp = 0; for (let i = 0; i < n; i++) { lp += .35 * (Math.random() * 2 - 1 - lp); d[i] = lp * Math.exp(-5 * i / n) * Math.min(1, i / (ctx.sampleRate * .012)); } }
  return b;
}
function bus(l) {
  if (busSong !== S.song.id) { dropBuses(); busSong = S.song.id; }
  if (buses[l.id]) return buses[l.id].g;
  const fx = S.song.fx || { reverb: { '*': .2 }, delay: {} }, g = ctx.createGain(), sends = [], nodes = [g];
  g.connect(out);
  const rv = fx.reverb[l.id] ?? fx.reverb['*'] ?? 0;
  if (rv) { const s = ctx.createGain(); s.gain.value = fxOn ? rv : 0; g.connect(s).connect(verb); sends.push([s, rv]); }
  const D = fx.delay[l.id];
  if (D) {
    const s = ctx.createGain(), dl = ctx.createDelay(4), fb = ctx.createGain(), amt = D[2] * (D[3] ? .5 : 1);
    s.gain.value = fxOn ? amt : 0; dl.delayTime.value = D[0] * 60 / S.song.bpm; fb.gain.value = Math.min(.9, D[1]);
    g.connect(s).connect(dl); dl.connect(fb).connect(dl); dl.connect(out); sends.push([s, amt]); nodes.push(dl, fb);
  }
  buses[l.id] = { g, sends, nodes }; return g;
}
function dropBuses() { for (const k in buses) for (const n of buses[k].nodes) n.disconnect(); buses = {}; }
function setFx(on) {
  fxOn = on; localStorage.setItem('pad:fx', on ? 'on' : 'off'); $('fx').setAttribute('aria-pressed', on);
  if (ctx) for (const k in buses) for (const [s, v] of buses[k].sends) s.gain.setTargetAtTime(on ? v : 0, ctx.currentTime, .03);
}
async function ensureAudio() {
  if (!ctx) {
    ctx = new AudioContext({ latencyHint: 'interactive' });
    const lim = ctx.createDynamicsCompressor(); lim.threshold.value = -6; lim.knee.value = 0; lim.ratio.value = 20; lim.attack.value = .002; lim.release.value = .12;
    out = ctx.createGain(); out.gain.value = .8; out.connect(lim).connect(ctx.destination);
    verb = ctx.createConvolver(); verb.buffer = room(3.2); const wet = ctx.createGain(); wet.gain.value = 1.75; // measured: puts the reverb about 9.5 dB under the dry mix, as in the engine verb.connect(wet).connect(out);
    for (const k of new Set(Object.values(HIT))) fetch(`hits/${k}.mp3`).then((r) => r.arrayBuffer()).then((b) => ctx.decodeAudioData(b)).then((d) => { bufs[k] = d; }).catch(() => {});
  }
  if (ctx.state !== 'running') await ctx.resume();
}
function voice(l, n, when) {
  if (voices > 48) return; // ponytail: a plain cap, not voice stealing
  const vel = n[3] / 127, spb = 60 / S.song.bpm, dur = Math.max(.05, n[1] * spb);
  if (l.group === 'rhythm') {
    const b = bufs[HIT[l.id] || 'rim']; if (!b) return;
    const s = ctx.createBufferSource(), g = ctx.createGain(); s.buffer = b; g.gain.value = Math.pow(vel, 1.5) * .9;
    s.connect(g).connect(bus(l)); s.start(when); voices++; live.add(s); s.onended = () => { voices--; live.delete(s); }; return;
  }
  const P = { bass: ['sawtooth', 380, .004, .12, .32], harmony: ['triangle', 1500, .08, .5, .1], melody: ['triangle', 3200, .01, .25, .2] }[l.group];
  const f = 440 * Math.pow(2, (n[2] - 69) / 12), g = ctx.createGain(), lp = ctx.createBiquadFilter(); lp.type = 'lowpass'; lp.frequency.value = P[1];
  const oscs = (l.group === 'harmony' ? [-6, 6] : [0]).map((c) => { const o = ctx.createOscillator(); o.type = P[0]; o.frequency.value = f; o.detune.value = c; o.connect(lp); return o; });
  lp.connect(g).connect(bus(l));
  const peak = P[4] * (.4 + .6 * vel), end = when + dur;
  g.gain.setValueAtTime(0, when); g.gain.linearRampToValueAtTime(peak, when + P[2]);
  g.gain.setValueAtTime(peak, Math.max(when + P[2], end)); g.gain.setTargetAtTime(0, Math.max(when + P[2], end), P[3] / 5);
  for (const o of oscs) { o.start(when); o.stop(end + P[3] * 1.2); live.add(o); o.onended = () => live.delete(o); }
  voices++; oscs[0].addEventListener('ended', () => voices--);
}
function tick() {
  const w = win(), spb = 60 / S.song.bpm, len = w.to - w.from;
  while (t0 + cursor * spb < ctx.currentTime + .12) {
    const a = w.from + cursor, z = a + .25;
    for (const l of S.song.lanes) {
      if (S.solo ? l.id !== S.solo : S.muted.has(l.id)) continue;
      for (const n of l.notes) if (n[0] >= a - 1e-6 && n[0] < z - 1e-6) voice(l, n, t0 + (n[0] - w.from) * spb);
    }
    cursor += .25; if (cursor >= len - 1e-6) { cursor = 0; t0 += len * spb; }
  }
}
async function play() {
  await ensureAudio(); stop(); playing = true; cursor = 0; t0 = ctx.currentTime + .08;
  timer = setInterval(tick, 25); tick(); requestAnimationFrame(head);
}
const live = new Set(); // every scheduled source, so Stop silences notes still held or not yet started
function stop() {
  playing = false; clearInterval(timer); const h = $('head'); if (h) h.style.display = 'none';
  if (!ctx || !live.size) return;
  const now = ctx.currentTime, gone = [...live]; live.clear();
  out.gain.cancelScheduledValues(now); out.gain.setTargetAtTime(0, now, .015);
  setTimeout(() => { for (const s of gone) try { s.stop(); } catch (e) {} dropBuses(); out.gain.setTargetAtTime(.8, ctx.currentTime, .01); }, 90);
}
function head() {
  if (!playing) return; const h = $('head'); const w = win(), spb = 60 / S.song.bpm, len = w.to - w.from;
  const tgt = document.querySelector('#stage .cells, #stage canvas');
  if (h && tgt) {
    let rel = (ctx.currentTime - t0) / spb; if (rel < 0) rel += len;
    const st = $('stage').getBoundingClientRect(), r = tgt.getBoundingClientRect();
    h.style.display = 'block'; h.style.left = (r.left - st.left + rel / len * r.width) + 'px'; h.style.top = (r.top - st.top) + 'px'; h.style.bottom = 'auto'; h.style.height = r.height * (tgt.tagName === 'CANVAS' ? 1 : $('stage').querySelectorAll('.cells').length) + 'px';
    if (tgt.tagName !== 'CANVAS') { const last = [...$('stage').querySelectorAll('.cells')].pop().getBoundingClientRect(); h.style.height = (last.bottom - r.top) + 'px'; }
  }
  requestAnimationFrame(head);
}

// ------------------------------------------------------------------ Claude: asks and takes
async function connect() {
  try { S.db = await claude.use('db'); } catch (e) { S.db = null; }
  if (!S.db) { $('status').textContent = 'Sending to Claude needs you signed in to Claude; your edits stay in this browser.'; $('send').disabled = true; return; }
  subscribeTakes();
}
function subscribeTakes() {
  if (!S.db || !S.song) return;
  if (S.unsub) S.unsub();
  const t = setTimeout(() => { if (!S.takes.length) $('takes').innerHTML = '<li class="note">The takes cannot be reached yet.</li>'; }, 10000);
  S.unsub = S.db.collection('takes').where('song', '==', S.song.id).onSnapshot((snap) => {
    clearTimeout(t); S.takes = snap.docs.map((d) => ({ id: d.id, ...d.data() })).sort((a, b) => (a.at || 0) - (b.at || 0)); renderTakes();
  }, () => { clearTimeout(t); $('takes').innerHTML = '<li class="note err">The takes could not be loaded.</li>'; });
}
function renderTakes() {
  if (!S.takes.length) { $('takes').innerHTML = '<li class="note">No takes yet. Send a part and Claude\'s answers appear here.</li>'; return; }
  $('takes').innerHTML = S.takes.map((t, i) => `<li class="take" title="${esc(t.meta || '')}"><div><span>${esc(t.name || 'Take ' + (i + 1))}</span><small>${esc(t.meta || '')}</small></div>
    <div class="acts">${/^takes\/[\w.-]+\.mp3$/.test(t.audio || '') ? `<button class="btn" data-listen="${i}" aria-label="Listen to the rendered take">Listen</button>` : ''}<button class="btn" data-open="${i}">Open</button></div></li>`).join('');
}
let audioEl = null;
function takeAction(e) {
  const b = e.target.closest('button'); if (!b) return;
  if (b.dataset.listen) { const t = S.takes[+b.dataset.listen]; if (audioEl) audioEl.pause(); audioEl = new Audio(t.audio); audioEl.play().catch(() => { $('status').textContent = 'That take\'s audio did not play.'; }); return; }
  if (b.dataset.open) {
    const t = S.takes[+b.dataset.open], from = +t.from, to = +t.to;
    for (const [id, s] of Object.entries(t.lanes || {})) {
      let l = lane(id);
      if (!l) { l = { id, label: t.labels?.[id] || id, sound: t.sounds?.[id] || '', group: t.groups?.[id] || 'melody', notes: [] }; S.song.lanes.push(l); }
      remember(id); l.notes = l.notes.filter((n) => n[0] < from || n[0] >= to).concat(dec(s)); changed(id);
    }
    const pi = S.song.parts.findIndex((p) => from >= p.bar * 4 && from < (p.bar + p.bars) * 4);
    if (pi >= 0) { S.part = pi; S.page = Math.floor((from / 4 - S.song.parts[pi].bar) / 8); }
    $('status').textContent = `Opened "${t.name || 'take'}" into the part. Undo puts your version back.`; render();
  }
}
async function send() {
  if (!S.db) return;
  const w = win(), lanes = {};
  for (const l of S.song.lanes) { const ns = l.notes.filter((n) => inWin(n, w)); if (ns.length || S.dirty.has(l.id)) lanes[l.id] = enc(ns); }
  const body = { song: S.song.id, title: S.song.title, bpm: S.song.bpm, scale: S.song.scale, part: part().name, from: w.from, to: w.to, ask: S.ask,
    note: $('text').value.slice(0, 2000), edited: [...S.dirty], lanes, at: Date.now(), status: 'waiting' };
  if (S.song.id === 'new') body.groups = Object.fromEntries(S.song.lanes.map((l) => [l.id, l.group]));
  $('send').disabled = true; $('status').textContent = 'Sending…';
  try {
    await S.db.collection('asks').add(body);
    if (S.dirty.size) { const sk = {}; for (const id of S.dirty) sk[id] = enc(lane(id).notes); await S.db.doc('sketches/' + S.song.id).set({ lanes: sk, at: Date.now() }); }
    $('status').textContent = `Sent: ${S.ask.toLowerCase()} ${part().name}, bars ${S.page * 8 + 1}–${S.page * 8 + w.bars}. Tell Claude in the chat to look at the pad.`;
  } catch (e) { $('status').textContent = e && e.code === 'quota_exceeded' ? 'The pad\'s storage is full; ask Claude to clear old takes.' : 'Sending failed. Try again in a moment.'; }
  $('send').disabled = false;
}
function openAdd() { $('addText').value = ''; $('addDlg').showModal(); }
async function addInstrument() {
  const t = $('addText').value.trim(); if (!t) return;
  if (!S.db) { $('status').textContent = 'Asking for an instrument needs you signed in.'; return; }
  try { await S.db.collection('asks').add({ song: S.song.id, title: S.song.title, ask: 'Add instrument', note: t.slice(0, 500), at: Date.now(), status: 'waiting' });
    $('status').textContent = 'Asked for the instrument. Tell Claude in the chat; it appears here as a new lane.'; }
  catch (e) { $('status').textContent = 'That did not send. Try again in a moment.'; }
}

// ------------------------------------------------------------------ events
$('song').onchange = (e) => openSong(e.target.value);
$('parts').onclick = (e) => { const b = e.target.closest('button'); if (!b) return; if (b.dataset.i) { S.part = +b.dataset.i; S.page = 0; } else S.page = +b.dataset.page; S.sel = null; if (playing) { cursor = 0; t0 = ctx.currentTime + .05; } render(); };
$('tabs').onclick = (e) => { const b = e.target.closest('[data-g]'); if (b) { S.tab = b.dataset.g; S.sel = null; render(); } };
$('pick').onclick = (e) => { const b = e.target.closest('button'); if (!b) return; if (b.id === 'soloBtn') S.solo = S.solo ? null : S.pick[S.tab]; else { S.pick[S.tab] = b.dataset.pick; if (S.solo) S.solo = S.pick[S.tab]; S.sel = null; } render(); };
$('stage').onclick = (e) => { if (e.target.closest('.cell')) gridClick(e); const m = e.target.closest('[data-mute]'); if (m) { const id = m.dataset.mute; S.muted.has(id) ? S.muted.delete(id) : S.muted.add(id); m.setAttribute('aria-pressed', S.muted.has(id)); } };
$('asks').onclick = (e) => { const b = e.target.closest('[data-ask]'); if (b) { S.ask = b.dataset.ask; render(); } };
$('takes').onclick = takeAction;
$('fx').onclick = () => setFx(!fxOn); $('fx').setAttribute('aria-pressed', fxOn);
$('play').onclick = play; $('stop').onclick = stop; $('send').onclick = send;
$('undo').onclick = () => { const u = S.undo.pop(); if (!u) return; lane(u[0]).notes = u[1]; S.sel = null; changed(u[0]); $('undo').disabled = !S.undo.length; render(); };
$('revert').onclick = () => { stop(); try { localStorage.removeItem('pad:' + S.song.id); } catch (e) {} openSong(S.song.id); $('status').textContent = 'Back to the song\'s own notes.'; };
$('addOk').onclick = addInstrument;
boot(); connect();
window.padProbe = () => ({ ctx, out, buses, verb }); // for measuring the preview from the console
}
