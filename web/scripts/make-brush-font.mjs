// Writes src/fonts/brush.ttf: a display font of bold brush strokes (flared, slightly bouncy
// capitals with a koru spiral for O) for the site's titles and headings. Every glyph is drawn here
// from stroke paths, so the font is our own and needs no font tool:
// `node scripts/make-brush-font.mjs` regenerates it. Capitals only: lower case maps to the same
// glyphs. Characters it lacks fall back to the next font in the CSS stack.
import { writeFileSync } from 'node:fs';

const CAP = 700; // cap height in font units (1000 per em)
const HALF = 62; // half the stroke thickness at full pressure

// A stroke is a smooth path through `p` ([x, y] pairs) whose width follows `w`: the pressure
// factors at its start, middle and end. Paths start where the brush lands.
const S = (w, ...p) => ({ p, w });
const FLARE = [1.3, 0.72, 1.2]; // flared at both ends, pinched in the middle
const TAIL = [1.25, 0.85, 0.2]; // lands heavy, lifts off thin
const THIN = [0.55, 0.42, 0.7];

// A closed loop (for rings): an ellipse traced a little past its start so the ends overlap.
const ring = (cx, cy, rx, ry, w) => {
  const p = [];
  for (let i = 0; i <= 14; i++) {
    const a = Math.PI * 0.75 - (i / 12) * Math.PI * 2;
    p.push([cx + rx * Math.cos(a), cy + ry * Math.sin(a)]);
  }
  return { p, w };
};

// The koru: a spiral from the centre outwards, two turns, growing heavier as it unwinds.
const koru = (cx, cy, r0, r1, turns) => {
  const p = [];
  const n = Math.round(turns * 40);
  for (let i = 0; i <= n; i++) {
    const t = i / n, a = Math.PI / 2 + t * turns * Math.PI * 2, r = r0 + (r1 - r0) * t;
    p.push([cx + r * Math.cos(a) * 0.92, cy + r * Math.sin(a)]);
  }
  return { p, w: [0.35, 0.8, 1.05], raw: true };
};

const STEM = (x, w = FLARE) => S(w, [x + 15, CAP + 10], [x - 5, 350], [x + 10, -10]);

// Glyphs: `w` is the box width, `s` the strokes.
const glyphs = {
  A: { w: 460, s: [S([0.5, 0.9, 1.2], [235, 730], [120, 360], [10, 0]), S([0.6, 1, 1.25], [235, 730], [350, 360], [460, 0]), S(THIN, [110, 270], [240, 290], [360, 260])] },
  B: { w: 410, s: [STEM(20), S([0.5, 0.85, 0.45], [25, 690], [230, 720], [340, 620], [270, 410], [40, 370]), S([0.45, 1, 0.55], [40, 380], [300, 370], [410, 190], [290, 10], [20, 5])] },
  C: { w: 410, s: [S([1.1, 0.95, 0.35], [390, 590], [270, 710], [90, 630], [0, 350], [80, 80], [250, 0], [410, 90])] },
  D: { w: 430, s: [STEM(20), S([0.45, 1.05, 0.45], [25, 700], [270, 700], [430, 500], [430, 210], [270, 5], [20, 5])] },
  E: { w: 410, s: [STEM(30), S([0.6, 0.7, 1.15], [30, 690], [220, 715], [405, 660]), S(THIN, [30, 370], [190, 385], [320, 360]), S([0.6, 0.7, 1.15], [30, 10], [220, -10], [410, 50])] },
  F: { w: 410, s: [STEM(50, TAIL), S([0.6, 0.7, 1.15], [50, 680], [240, 720], [410, 650]), S(THIN, [45, 380], [170, 395], [300, 370])] },
  G: { w: 430, s: [S([1.1, 0.95, 0.8], [400, 600], [270, 710], [90, 630], [0, 350], [80, 80], [250, 0], [410, 120], [410, 330]), S(THIN, [220, 330], [320, 345], [425, 320])] },
  H: { w: 430, s: [STEM(20), STEM(410), S(THIN, [20, 360], [200, 380], [410, 350])] },
  I: { w: 40, s: [S([1.3, 0.8, 1.2], [30, 730], [0, 350], [25, -10])] },
  J: { w: 320, s: [S([1.25, 1, 0.3], [290, 730], [310, 300], [230, 40], [90, 10], [0, 120])] },
  K: { w: 420, s: [STEM(20), S([1.15, 0.8, 0.35], [380, 710], [210, 520], [40, 360]), S([0.5, 0.9, 1.3], [150, 430], [290, 200], [420, -10])] },
  L: { w: 400, s: [S([1.2, 0.8, 1.05], [70, 730], [30, 300], [60, 30], [250, 0], [400, 80])] },
  M: { w: 560, s: [S([1.2, 0.9, 0.6], [0, -10], [50, 400], [110, 720]), S([0.6, 0.9, 0.6], [110, 720], [200, 450], [275, 250]), S([0.6, 0.9, 0.6], [275, 250], [370, 500], [460, 720]), S([0.6, 0.9, 1.25], [460, 720], [510, 350], [560, -10])] },
  N: { w: 430, s: [S([1.15, 0.8, 0.6], [20, -10], [10, 350], [30, 720]), S([0.6, 1, 0.6], [30, 720], [220, 360], [410, 0]), S([0.6, 0.8, 1.15], [410, 0], [420, 350], [400, 730])] },
  O: { w: 660, s: [koru(330, 350, 30, 385, 2)] },
  P: { w: 400, s: [STEM(40, TAIL), S([0.5, 1.05, 0.4], [40, 700], [300, 715], [400, 530], [280, 350], [40, 340])] },
  Q: { w: 480, s: [ring(230, 350, 230, 350, [1, 0.85, 1]), S([0.5, 0.9, 1.3], [220, 170], [340, 40], [480, -70])] },
  R: { w: 420, s: [STEM(30, TAIL), S([0.5, 1.05, 0.4], [30, 700], [300, 715], [400, 530], [280, 350], [40, 340]), S([0.5, 0.9, 1.3], [180, 340], [300, 160], [420, -10])] },
  S: { w: 410, s: [S([1.1, 1, 0.8], [390, 620], [250, 715], [80, 650], [80, 470], [330, 300], [405, 120], [260, 0], [10, 60])] },
  T: { w: 460, s: [S([1.2, 0.7, 1.1], [0, 660], [220, 710], [460, 690]), S([0.7, 0.9, 1.25], [240, 700], [215, 350], [235, -10])] },
  U: { w: 430, s: [S([1.25, 0.9, 1.1], [20, 730], [0, 260], [120, 10], [300, 10], [420, 260], [410, 730])] },
  V: { w: 460, s: [S([1.3, 0.8, 0.3], [0, 730], [120, 330], [230, 0]), S([0.3, 0.8, 1.25], [230, 0], [340, 330], [460, 730])] },
  W: { w: 580, s: [S([1.25, 0.85, 0.3], [0, 730], [70, 330], [140, 0]), S([0.3, 0.8, 0.6], [140, 0], [220, 260], [290, 480]), S([0.6, 0.8, 0.3], [290, 480], [360, 260], [440, 0]), S([0.3, 0.85, 1.25], [440, 0], [510, 330], [580, 730])] },
  X: { w: 450, s: [S([1.25, 0.8, 1.3], [0, 730], [225, 360], [450, -10]), S([1, 0.7, 1.15], [450, 730], [225, 360], [0, -10])] },
  Y: { w: 450, s: [S([1.25, 0.85, 0.5], [0, 730], [130, 500], [240, 340]), S([1.25, 0.95, 0.3], [450, 730], [270, 300], [110, -60])] },
  Z: { w: 440, s: [S([1.1, 0.7, 0.8], [20, 690], [200, 720], [420, 700]), S([0.8, 0.95, 0.8], [420, 700], [200, 350], [0, 10]), S([0.8, 0.7, 1.2], [0, 10], [220, -10], [440, 40])] },
  0: { w: 380, s: [ring(190, 350, 190, 350, [1, 0.85, 1])] },
  1: { w: 200, s: [S([0.4, 0.7, 0.8], [0, 540], [80, 620], [170, 720]), S([1.1, 0.85, 1.2], [180, 730], [160, 350], [175, -10])] },
  2: { w: 400, s: [S([0.4, 1, 0.8], [20, 560], [120, 700], [300, 695], [365, 520], [200, 280], [0, 10]), S([0.8, 0.7, 1.2], [0, 10], [200, -10], [400, 40])] },
  3: { w: 380, s: [S([0.5, 0.9, 0.5], [20, 640], [200, 720], [345, 600], [170, 380]), S([0.5, 1, 0.4], [170, 380], [360, 280], [355, 80], [180, 0], [0, 60])] },
  4: { w: 420, s: [S([1.1, 0.8, 0.5], [300, 730], [150, 450], [0, 220]), S(THIN, [0, 220], [200, 240], [420, 220]), S([0.8, 0.9, 1.2], [320, 450], [310, 200], [320, -10])] },
  5: { w: 400, s: [S([1.1, 0.7, 0.6], [390, 700], [200, 715], [40, 690]), S([0.8, 0.8, 0.6], [40, 690], [30, 400]), S([0.6, 1, 0.35], [30, 400], [250, 440], [390, 280], [335, 60], [160, 0], [0, 60])] },
  6: { w: 390, s: [S([1.1, 1, 0.4], [340, 720], [120, 560], [10, 300], [80, 40], [250, 0], [385, 160], [300, 360], [100, 330], [30, 220])] },
  7: { w: 420, s: [S([1.1, 0.7, 0.8], [0, 690], [200, 720], [420, 700]), S([0.8, 0.95, 0.4], [420, 700], [250, 350], [150, -10])] },
  8: { w: 400, s: [ring(200, 545, 150, 165, [0.8, 0.7, 0.8]), ring(200, 185, 195, 190, [0.95, 0.85, 0.95])] },
  9: { w: 390, s: [S([0.4, 1, 1.1], [380, 450], [200, 340], [30, 450], [80, 670], [250, 715], [385, 560], [360, 250], [200, -10])] },
  '.': { w: 30, s: [S([1, 1.15, 0.95], [0, 0], [15, 30], [30, 60])] },
  ',': { w: 60, s: [S([1.1, 0.8, 0.2], [60, 60], [40, -20], [0, -130])] },
  ':': { w: 30, s: [S([1, 1.15, 0.95], [0, 0], [15, 30], [30, 60]), S([1, 1.15, 0.95], [0, 380], [15, 410], [30, 440])] },
  ';': { w: 60, s: [S([1.1, 0.8, 0.2], [60, 60], [40, -20], [0, -130]), S([1, 1.15, 0.95], [30, 380], [45, 410], [60, 440])] },
  '-': { w: 260, s: [S([1, 0.8, 0.9], [0, 320], [130, 335], [260, 320])] },
  '–': { w: 420, s: [S([1, 0.8, 0.9], [0, 320], [210, 335], [420, 320])] },
  '—': { w: 640, s: [S([1, 0.8, 0.9], [0, 320], [320, 335], [640, 320])] },
  "'": { w: 30, s: [S([1, 0.8, 0.4], [30, 730], [15, 630], [0, 540])] },
  'ʻ': { w: 80, s: [S([0.3, 0.8, 1.2], [80, 730], [10, 650], [40, 540])] }, // ʻokina, as in Hawaiʻi
  '‘': { w: 80, s: [S([0.3, 0.8, 1.2], [80, 730], [10, 650], [40, 540])] },
  '’': { w: 80, s: [S([1.2, 0.8, 0.3], [40, 730], [70, 620], [0, 540])] },
  '"': { w: 140, s: [S([1, 0.8, 0.4], [30, 730], [15, 630], [0, 540]), S([1, 0.8, 0.4], [140, 730], [125, 630], [110, 540])] },
  '!': { w: 40, s: [S([1.25, 0.8, 0.3], [40, 730], [10, 450], [20, 240]), S([1, 1.15, 0.95], [5, 0], [20, 30], [35, 60])] },
  '?': { w: 360, s: [S([0.5, 0.9, 0.4], [0, 600], [140, 720], [335, 640], [300, 450], [170, 360], [170, 230]), S([1, 1.15, 0.95], [155, 0], [170, 30], [185, 60])] },
  '/': { w: 320, s: [S([0.9, 0.8, 0.9], [0, -40], [160, 350], [320, 740])] },
  '(': { w: 140, s: [S([0.3, 0.9, 0.3], [140, 770], [10, 350], [140, -70])] },
  ')': { w: 140, s: [S([0.3, 0.9, 0.3], [0, 770], [130, 350], [0, -70])] },
  '+': { w: 360, s: [S(THIN, [0, 320], [180, 330], [360, 320]), S(THIN, [180, 140], [175, 320], [180, 500])] },
  '×': { w: 300, s: [S(THIN, [0, 170], [150, 320], [300, 470]), S(THIN, [0, 470], [150, 320], [300, 170])] },
  '&': { w: 440, s: [S([1.1, 0.9, 0.5], [440, 0], [150, 350], [80, 560], [180, 715], [300, 620], [240, 470], [30, 250], [60, 40], [230, 0], [420, 200])] },
};

// Catmull-Rom through the stroke's points, so a few points make a smooth brush path.
function smooth(p) {
  const out = [];
  const at = (i) => p[Math.max(0, Math.min(p.length - 1, i))];
  for (let i = 0; i < p.length - 1; i++) {
    const [a, b, c, d] = [at(i - 1), at(i), at(i + 1), at(i + 2)];
    for (let k = 0; k < 10; k++) {
      const t = k / 10, t2 = t * t, t3 = t2 * t;
      const f = (j) => 0.5 * (2 * b[j] + (c[j] - a[j]) * t + (2 * a[j] - 5 * b[j] + 4 * c[j] - d[j]) * t2 + (3 * b[j] - a[j] - 3 * c[j] + d[j]) * t3);
      out.push([f(0), f(1)]);
    }
  }
  out.push(p.at(-1));
  return out;
}

// One stroke as a closed outline: the left edge forward, a rounded tip, the right edge back and a
// rounded heel. Going round it this way is clockwise wherever the brush travels, which TrueType
// fills, so a stroke that crosses itself or another stroke stays filled.
function brush({ p, w, raw }) {
  const c = raw ? p : smooth(p);
  const lens = [0];
  for (let i = 1; i < c.length; i++) lens.push(lens[i - 1] + Math.hypot(c[i][0] - c[i - 1][0], c[i][1] - c[i - 1][1]));
  const total = lens.at(-1) || 1;
  const width = (t) => HALF * (w[0] * (1 - t) * (1 - 2 * t) + w[1] * 4 * t * (1 - t) + w[2] * t * (2 * t - 1));
  const left = [], right = [], dirs = [];
  for (let i = 0; i < c.length; i++) {
    const [x0, y0] = c[Math.max(0, i - 1)], [x1, y1] = c[Math.min(c.length - 1, i + 1)];
    const len = Math.hypot(x1 - x0, y1 - y0) || 1;
    const ux = (x1 - x0) / len, uy = (y1 - y0) / len;
    const h = width(lens[i] / total);
    dirs.push([ux, uy, h]);
    left.push([c[i][0] - uy * h, c[i][1] + ux * h]);
    right.push([c[i][0] + uy * h, c[i][1] - ux * h]);
  }
  const cap = ([x, y], [ux, uy, h], sign) => {
    const pts = [];
    for (let k = 1; k < 6; k++) {
      const a = (k / 6) * Math.PI; // from the left edge round the tip to the right edge
      const s = 0.55 * Math.sin(a); // flattened: a chiselled brush end rather than a round one
      const nx = -uy * Math.cos(a) + sign * ux * s, ny = ux * Math.cos(a) + sign * uy * s;
      pts.push([x + nx * h, y + ny * h]);
    }
    return pts;
  };
  const pts = [...left, ...cap(c.at(-1), dirs.at(-1), 1), ...right.reverse(), ...cap(c[0], dirs[0], -1).reverse()];
  return pts.map(([x, y]) => [Math.round(x), Math.round(y)]).filter((q, i, a) => i === 0 || q[0] !== a[i - 1][0] || q[1] !== a[i - 1][1]);
}

// Each letter sits a little up or down, so a word bounces like hand lettering.
let seed = 11;
const bounce = () => {
  seed = (seed * 1103515245 + 12345) % 2147483648;
  return Math.round(((seed / 2147483648) * 2 - 1) * 14);
};

const SIDE = 95; // side bearing: half a stroke plus a gap
const order = [['.notdef', null], ['space', 0x20], ...Object.keys(glyphs).map((c) => [c, c.codePointAt(0)])];
const built = order.map(([name, code]) => {
  if (name === 'space') return { code, advance: 260, contours: [] };
  if (name === '.notdef') return { code, advance: 500, contours: [brush(ring(180, 350, 180, 350, THIN))], shift: [SIDE, 0] };
  const g = glyphs[name];
  return { code, advance: g.w + 2 * SIDE, contours: g.s.map(brush), shift: [SIDE, /[A-Z0-9]/.test(name) ? bounce() : 0] };
});

// ---- TrueType binary ----
class Buf {
  constructor() { this.b = []; }
  u8(v) { this.b.push(v & 255); return this; }
  u16(v) { return this.u8(v >> 8).u8(v); }
  i16(v) { return this.u16(v & 0xffff); }
  u32(v) { return this.u16((v >>> 16) & 0xffff).u16(v & 0xffff); }
  tag(s) { for (const c of s) this.u8(c.charCodeAt(0)); return this; }
  bytes(a) { for (const v of a) this.u8(v); return this; }
  pad4() { while (this.b.length % 4) this.u8(0); return this; }
  get length() { return this.b.length; }
}

const glyf = new Buf();
const loca = [];
let bbox = [Infinity, Infinity, -Infinity, -Infinity];
let maxPoints = 0, maxContours = 0;
const metrics = [];
for (const g of built) {
  loca.push(glyf.length);
  if (!g.contours.length) { metrics.push([g.advance, 0, 0]); continue; }
  const contours = g.contours.map((c) => c.map(([x, y]) => [x + g.shift[0], y + g.shift[1]]));
  const all = contours.flat();
  const xs = all.map((p) => p[0]), ys = all.map((p) => p[1]);
  const box = [Math.min(...xs), Math.min(...ys), Math.max(...xs), Math.max(...ys)];
  bbox = [Math.min(bbox[0], box[0]), Math.min(bbox[1], box[1]), Math.max(bbox[2], box[2]), Math.max(bbox[3], box[3])];
  maxPoints = Math.max(maxPoints, all.length);
  maxContours = Math.max(maxContours, contours.length);
  metrics.push([g.advance, box[0], box[2]]);
  glyf.i16(contours.length).i16(box[0]).i16(box[1]).i16(box[2]).i16(box[3]);
  let end = -1;
  for (const c of contours) glyf.u16((end += c.length));
  glyf.u16(0); // no instructions
  for (let i = 0; i < all.length; i++) glyf.u8(1); // every point on the curve, 16-bit deltas
  let px = 0, py = 0;
  for (const [x] of all) { glyf.i16(x - px); px = x; }
  for (const [, y] of all) { glyf.i16(y - py); py = y; }
  glyf.pad4();
}
loca.push(glyf.length);

const ASC = 900, DESC = 250;
const head = new Buf().u32(0x10000).u32(0x10000).u32(0).u32(0x5f0f3cf5).u16(0x000b).u16(1000)
  .u32(0).u32(0).u32(0).u32(0).i16(bbox[0]).i16(bbox[1]).i16(bbox[2]).i16(bbox[3])
  .u16(0).u16(8).i16(2).i16(1).i16(0);
const advMax = Math.max(...metrics.map((m) => m[0]));
const hhea = new Buf().u32(0x10000).i16(ASC).i16(-DESC).i16(0).u16(advMax)
  .i16(Math.min(...metrics.map((m) => m[1]))).i16(Math.min(...metrics.map((m) => m[0] - m[2])))
  .i16(Math.max(...metrics.map((m) => m[2]))).i16(1).i16(0).i16(0).i16(0).i16(0).i16(0).i16(0).i16(0)
  .u16(built.length);
const hmtx = new Buf();
for (const [adv, lsb] of metrics) hmtx.u16(adv).i16(lsb);
const maxp = new Buf().u32(0x10000).u16(built.length).u16(maxPoints).u16(maxContours)
  .u16(0).u16(0).u16(2).u16(0).u16(0).u16(0).u16(0).u16(0).u16(0).u16(0).u16(0);
const locaBuf = new Buf();
for (const o of loca) locaBuf.u32(o);

const mapped = built.map((g, id) => [g.code, id]).filter(([c]) => c !== null);
for (let c = 0x61; c <= 0x7a; c++) mapped.push([c, mapped.find(([u]) => u === c - 32)[1]]); // a-z = A-Z
mapped.sort((p, q) => p[0] - q[0]);
const codes = mapped.map(([c]) => c);
const segs = [...mapped.map(([c, id]) => [c, (id - c) & 0xffff]), [0xffff, 1]];
const sc = segs.length, sr = 2 ** Math.floor(Math.log2(sc)) * 2;
const sub = new Buf().u16(4).u16(16 + sc * 8).u16(0).u16(sc * 2).u16(sr).u16(Math.log2(sr / 2)).u16(sc * 2 - sr);
for (const [c] of segs) sub.u16(c);
sub.u16(0);
for (const [c] of segs) sub.u16(c);
for (const [, d] of segs) sub.u16(d);
for (let i = 0; i < sc; i++) sub.u16(0);
const cmap = new Buf().u16(0).u16(1).u16(3).u16(1).u32(12).bytes(sub.b);

const avg = Math.round(metrics.filter((m) => m[0]).reduce((s, m) => s + m[0], 0) / metrics.length);
const os2 = new Buf().u16(4).i16(avg).u16(400).u16(5).u16(0)
  .i16(650).i16(600).i16(0).i16(75).i16(650).i16(600).i16(0).i16(350).i16(50).i16(320).i16(0)
  .bytes([0, 0, 0, 0, 0, 0, 0, 0, 0, 0]).u32(1).u32(0).u32(0).u32(0).tag('NONE')
  .u16(0xc0).u16(codes[0]).u16(Math.min(codes.at(-1), 0xffff))
  .i16(800).i16(-200).i16(0).u16(ASC).u16(DESC).u32(1).u32(0)
  .i16(CAP).i16(CAP).u16(0).u16(0x20).u16(1);
const post = new Buf().u32(0x30000).u32(0).i16(-100).i16(50).u32(0).u32(0).u32(0).u32(0).u32(0);

const names = ['', 'Koru Brush', 'Regular', 'Koru Brush Regular', 'Koru Brush', 'Version 1.0', 'KoruBrush-Regular'];
const nameRecords = [1, 2, 3, 4, 5, 6];
const strings = new Buf();
const name = new Buf().u16(0).u16(nameRecords.length).u16(6 + nameRecords.length * 12);
for (const id of nameRecords) {
  const s = names[id];
  name.u16(3).u16(1).u16(0x409).u16(id).u16(s.length * 2).u16(strings.length);
  for (const ch of s) strings.u16(ch.charCodeAt(0));
}
name.bytes(strings.b);

const tables = { 'OS/2': os2, cmap, glyf, head, hhea, hmtx, loca: locaBuf, maxp, name, post };
const tags = Object.keys(tables).sort();
const checksum = (bytes) => {
  let sum = 0;
  for (let i = 0; i < bytes.length; i += 4) {
    sum = (sum + (((bytes[i] << 24) | ((bytes[i + 1] ?? 0) << 16) | ((bytes[i + 2] ?? 0) << 8) | (bytes[i + 3] ?? 0)) >>> 0)) >>> 0;
  }
  return sum;
};
const n = tags.length, es = Math.floor(Math.log2(n)), range = 2 ** es * 16;
const font = new Buf().u32(0x10000).u16(n).u16(range).u16(es).u16(n * 16 - range);
let offset = 12 + n * 16;
for (const t of tags) {
  const len = tables[t].length;
  font.tag(t).u32(checksum(tables[t].b)).u32(offset).u32(len);
  offset += Math.ceil(len / 4) * 4;
}
let headOffset = 0;
for (const t of tags) {
  if (t === 'head') headOffset = font.length;
  font.bytes(tables[t].b).pad4();
}
const out = Buffer.from(font.b);
out.writeUInt32BE((0xb1b0afba - checksum(font.b)) >>> 0, headOffset + 8);
const dest = new URL('../src/fonts/brush.ttf', import.meta.url);
writeFileSync(dest, out);
console.log(`wrote ${dest.pathname}: ${built.length} glyphs, ${out.length} bytes`);
