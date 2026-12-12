/* The hand, drawn live: a model of the real device (a five-finger servo hand, black plates,
 * steel links, one white servo horn) built from code, with no model file and no library.
 * Each servo bends to the pulse width the real hand is sent for the grip (grips.js, baked
 * from config/grips.conf by host/bake_grips.py), so the drawing and the device agree.
 *
 * Frame: millimetres. Y runs up the fingers, Z out of the palm (the side the fingers curl
 * to, where the servos sit), X toward the thumb. It is a right hand, standing on its wrist.
 *
 * Brand: plates are iron ink, the horn and the light are chalk, the steel takes the table's
 * sage, the servo leads use the lead colours. No plum: plum is the level's.
 * If WebGL is missing the page keeps its paintings (see view.js). */
(() => {
  "use strict";

  /* ---------------- small matrix kit (column-major, like WebGL) ---------------- */
  const mul = (a, b) => {
    const o = new Array(16);
    for (let c = 0; c < 4; c++) for (let r = 0; r < 4; r++) {
      o[c * 4 + r] = a[r] * b[c * 4] + a[4 + r] * b[c * 4 + 1] + a[8 + r] * b[c * 4 + 2] + a[12 + r] * b[c * 4 + 3];
    }
    return o;
  };
  const mm = (...ms) => ms.reduce(mul);
  const tr = (x, y, z) => [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, x, y, z, 1];
  const sc = (x, y, z) => [x, 0, 0, 0, 0, y, 0, 0, 0, 0, z, 0, 0, 0, 0, 1];
  const rx = (a) => { const c = Math.cos(a), s = Math.sin(a); return [1, 0, 0, 0, 0, c, s, 0, 0, -s, c, 0, 0, 0, 0, 1]; };
  const ry = (a) => { const c = Math.cos(a), s = Math.sin(a); return [c, 0, -s, 0, 0, 1, 0, 0, s, 0, c, 0, 0, 0, 0, 1]; };
  const rz = (a) => { const c = Math.cos(a), s = Math.sin(a); return [c, s, 0, 0, -s, c, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]; };
  const xf = (m, p) => [m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[12],
                        m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[13],
                        m[2] * p[0] + m[6] * p[1] + m[10] * p[2] + m[14]];
  const sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
  const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
  const norm = (a) => { const l = Math.hypot(a[0], a[1], a[2]) || 1; return [a[0] / l, a[1] / l, a[2] / l]; };
  const persp = (fovy, aspect, n, f) => {
    const t = 1 / Math.tan(fovy / 2);
    return [t / aspect, 0, 0, 0, 0, t, 0, 0, 0, 0, (f + n) / (n - f), -1, 0, 0, (2 * f * n) / (n - f), 0];
  };
  const look = (eye, at, up) => {
    const z = norm(sub(eye, at)), x = norm(cross(up, z)), y = cross(z, x);
    return [x[0], y[0], z[0], 0, x[1], y[1], z[1], 0, x[2], y[2], z[2], 0,
            -(x[0] * eye[0] + x[1] * eye[1] + x[2] * eye[2]),
            -(y[0] * eye[0] + y[1] * eye[1] + y[2] * eye[2]),
            -(z[0] * eye[0] + z[1] * eye[1] + z[2] * eye[2]), 1];
  };
  // A bar built along +Y, `built` long, laid from a to b (its width stays as built).
  const barBetween = (a, b, hint, built) => {
    const d = sub(b, a), len = Math.hypot(d[0], d[1], d[2]) || 1, y = [d[0] / len, d[1] / len, d[2] / len];
    const x = norm(cross(y, hint)), z = cross(x, y), k = len / built;
    return [x[0], x[1], x[2], 0, y[0] * k, y[1] * k, y[2] * k, 0, z[0], z[1], z[2], 0, a[0], a[1], a[2], 1];
  };
  // Profiles are drawn flat (u, v) and pushed out along w. These turn that into the frame.
  const AX_X = [0, 1, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 0, 0, 0, 1];     // u up the finger, v out of the palm, w toward the thumb
  const AX_XZ = [1, 0, 0, 0, 0, 0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1];   // u toward the thumb, v out of the palm, w down
  const AX_Y = [0, 0, 1, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1];      // u out of the palm, v toward the thumb, w up

  /* ---------------- flat shapes ---------------- */
  const circ = (r, n, cx = 0, cy = 0) =>
    Array.from({ length: n }, (_, i) => [cx + r * Math.cos((i * 2 * Math.PI) / n), cy + r * Math.sin((i * 2 * Math.PI) / n)]);
  function hull(points) {
    const p = points.slice().sort((a, b) => a[0] - b[0] || a[1] - b[1]);
    const turn = (o, a, b) => (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]);
    const lo = [], hi = [];
    for (const q of p) { while (lo.length > 1 && turn(lo[lo.length - 2], lo[lo.length - 1], q) <= 0) lo.pop(); lo.push(q); }
    for (const q of p.reverse()) { while (hi.length > 1 && turn(hi[hi.length - 2], hi[hi.length - 1], q) <= 0) hi.pop(); hi.push(q); }
    return lo.slice(0, -1).concat(hi.slice(0, -1));   // counter-clockwise
  }
  // The outline around a set of discs [x, y, r]: how a cut plate with round ends is drawn.
  const around = (discs, n = 16) => hull(discs.flatMap(([x, y, r]) => circ(r, n, x, y)));
  const rrect = (w, h, r, cx = 0, cy = 0) =>
    around([[cx - w / 2 + r, cy - h / 2 + r, r], [cx + w / 2 - r, cy - h / 2 + r, r],
            [cx + w / 2 - r, cy + h / 2 - r, r], [cx - w / 2 + r, cy + h / 2 - r, r]], 12);

  /* ---------------- mesh builder: position, normal, colour, (metal, gloss) ---------------- */
  class Builder {
    constructor() { this.d = []; this.m = tr(0, 0, 0); }
    at(m) { this.m = m; return this; }
    vert(p, n, o) {
      const m = this.m, q = xf(m, p);
      const k = norm([m[0] * n[0] + m[4] * n[1] + m[8] * n[2], m[1] * n[0] + m[5] * n[1] + m[9] * n[2], m[2] * n[0] + m[6] * n[1] + m[10] * n[2]]);
      this.d.push(q[0], q[1], q[2], k[0], k[1], k[2], o.col[0], o.col[1], o.col[2], o.metal || 0, o.gloss == null ? 0.5 : o.gloss);
    }
    quad(a, b, c, d, na, nb, nc, nd, o) {
      this.vert(a, na, o); this.vert(b, nb, o); this.vert(c, nc, o);
      this.vert(a, na, o); this.vert(c, nc, o); this.vert(d, nd, o);
    }
    // Push a counter-clockwise outline out from w0 to w1, with a small chamfer on both faces
    // so every plate edge catches the light.
    prism(pts, w0, w1, o) {
      const n = pts.length, bev = Math.min(o.bevel == null ? 0.5 : o.bevel, (w1 - w0) / 2);
      const en = pts.map((a, i) => {
        const b = pts[(i + 1) % n], dx = b[0] - a[0], dy = b[1] - a[1], l = Math.hypot(dx, dy) || 1;
        return [dy / l, -dx / l];
      });
      const vn = pts.map((_, i) => {
        const a = en[(i + n - 1) % n], b = en[i], l = Math.hypot(a[0] + b[0], a[1] + b[1]) || 1;
        const s = [(a[0] + b[0]) / l, (a[1] + b[1]) / l];
        return a[0] * b[0] + a[1] * b[1] > 0.75 ? { a: s, b: s, s } : { a, b, s };   // round corners shade smooth
      });
      const ins = pts.map((p, i) => [p[0] - vn[i].s[0] * bev, p[1] - vn[i].s[1] * bev]);
      const r2 = Math.SQRT1_2;
      let cx = 0, cy = 0;
      for (const p of ins) { cx += p[0] / n; cy += p[1] / n; }
      for (let i = 0; i < n; i++) {
        const j = (i + 1) % n, p = pts[i], q = pts[j], pi = ins[i], qi = ins[j], na = vn[i].b, nb = vn[j].a;
        this.quad([p[0], p[1], w0 + bev], [q[0], q[1], w0 + bev], [q[0], q[1], w1 - bev], [p[0], p[1], w1 - bev],
                  [na[0], na[1], 0], [nb[0], nb[1], 0], [nb[0], nb[1], 0], [na[0], na[1], 0], o);
        if (bev > 0) {
          const ta = [na[0] * r2, na[1] * r2, r2], tb = [nb[0] * r2, nb[1] * r2, r2];
          this.quad([p[0], p[1], w1 - bev], [q[0], q[1], w1 - bev], [qi[0], qi[1], w1], [pi[0], pi[1], w1], ta, tb, tb, ta, o);
          const ba = [na[0] * r2, na[1] * r2, -r2], bb = [nb[0] * r2, nb[1] * r2, -r2];
          this.quad([pi[0], pi[1], w0], [qi[0], qi[1], w0], [q[0], q[1], w0 + bev], [p[0], p[1], w0 + bev], ba, bb, bb, ba, o);
        }
        const up = [0, 0, 1], dn = [0, 0, -1];
        this.vert([cx, cy, w1], up, o); this.vert([pi[0], pi[1], w1], up, o); this.vert([qi[0], qi[1], w1], up, o);
        this.vert([cx, cy, w0], dn, o); this.vert([qi[0], qi[1], w0], dn, o); this.vert([pi[0], pi[1], w0], dn, o);
      }
      return this;
    }
    data() { return new Float32Array(this.d); }
  }

  /* ---------------- colour: the page's own tokens, as light ---------------- */
  const lin = (c) => (c <= 0.04045 ? c / 12.92 : Math.pow((c + 0.055) / 1.055, 2.4));
  function rgb(text, fallback) {
    const m = /^#?([0-9a-f]{6})$/i.exec((text || "").trim()) || /^#?([0-9a-f]{6})$/i.exec(fallback);
    const v = parseInt(m[1], 16);
    return [lin(((v >> 16) & 255) / 255), lin(((v >> 8) & 255) / 255), lin((v & 255) / 255)];
  }
  const mix = (a, b, t) => [a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t];
  const times = (a, k) => [a[0] * k, a[1] * k, a[2] * k];
  const token = (name) => getComputedStyle(document.documentElement).getPropertyValue(name);

  /* ---------------- the device, part by part ---------------- */
  const GROUND = 30;                                   // the table, below the wrist
  const ZK = 9.5;                                      // how far the knuckle pins stand off the back plate
  const L1 = 34, L2 = 25, L3 = 27;                     // finger links
  // The steel link on each finger is a crossed four-bar: pin A on the knuckle, pin B on a
  // tail behind the second joint. Bending the first joint drags the second with it.
  const BAR = { a: [1, 10], b: [-7, -4], x: 7.7 };
  BAR.len = Math.hypot(L1 + BAR.b[0] - BAR.a[0], BAR.b[1] - BAR.a[1]);
  const FINGERS = [   // name, x, knuckle height, fan, size
    ["index", 28.5, 102, -0.035, 0.97],
    ["middle", 9.5, 105, -0.008, 1.0],
    ["ring", -9.5, 102, 0.02, 0.96],
    ["little", -28.5, 94, 0.05, 0.86],
  ];
  const SERVO_Y = { index: 64, middle: 69, ring: 61, little: 51 };
  const THUMB = { x: 50, y: 46, z: 11, crank: [9, -13, 3] };
  const HORN = { x: -5, y: 23, z: 17, arm: 12 };
  const ROD = 66;                                      // the push rod from the horn to the thumb, as built
  const MCP_MAX = 62 * Math.PI / 180, DIP_RATIO = 0.5, THUMB_MAX = 105 * Math.PI / 180;

  // Second-joint angle for a first-joint angle, from the four-bar.
  function secondJoint(a1, prev) {
    const px = L1 * Math.cos(a1), py = L1 * Math.sin(a1);
    const rb = Math.hypot(BAR.b[0], BAR.b[1]), dx = BAR.a[0] - px, dy = BAR.a[1] - py, d = Math.hypot(dx, dy);
    const a = (rb * rb - BAR.len * BAR.len + d * d) / (2 * d), h = Math.sqrt(Math.max(0, rb * rb - a * a));
    const mx = px + (a * dx) / d, my = py + (a * dy) / d, base = Math.atan2(BAR.b[1], BAR.b[0]);
    let best = prev;
    let gap = Infinity;
    for (const s of [1, -1]) {
      const bx = mx - (s * h * dy) / d, by = my + (s * h * dx) / d;
      let a2 = Math.atan2(by - py, bx - px) - base - a1;
      a2 = ((a2 + Math.PI) % (2 * Math.PI) + 2 * Math.PI) % (2 * Math.PI) - Math.PI;
      if (Math.abs(a2 - prev) < gap) { gap = Math.abs(a2 - prev); best = a2; }
    }
    return best;
  }

  function buildParts(C) {
    const iron = { col: C.iron, gloss: 0.85 }, body = { col: C.body, gloss: 0.3 }, pad = { col: C.body, gloss: 0.12, bevel: 0.9 };
    const steel = { col: C.steel, metal: 1, gloss: 0.8, bevel: 0.3 }, brass = { col: C.brass, metal: 1, gloss: 0.7, bevel: 0.3 };
    const chalk = { col: C.chalk, gloss: 0.4, bevel: 0.4 };
    const parts = {};
    const make = (name, fn) => { const b = new Builder(); fn(b); parts[name] = b.data(); };
    // a pin through the plates with a screw head on both faces
    const pin = (b, u, v, w0, w1, r = 1.4, head = 2.5) => {
      b.prism(circ(r, 8, u, v), w0, w1, steel);
      b.prism(circ(head, 10, u, v), w1 - 0.2, w1 + 0.9, steel);
      b.prism(circ(head, 10, u, v), w0 - 0.9, w0 + 0.2, steel);
    };
    const head = (b, x, y, w0, r = 1.7) => b.prism(circ(r, 10, x, y), w0, w0 + 0.9, steel);

    make("base", (b) => {
      b.at(mm(tr(0, 0, 4), AX_XZ));
      b.prism(rrect(104, 76, 10), GROUND - 3, GROUND, { ...iron, bevel: 0.7 });
      b.prism(rrect(48, 34, 3), 5, GROUND - 3, { ...body, bevel: 1 });       // the wrist servo
      for (const [x, z] of [[-43, -29], [43, -29], [43, 29], [-43, 29]]) head(b, x, z, GROUND - 3.7, 2.2);
    });

    make("palm", (b) => {
      b.at(mm(tr(0, 0, 4), AX_XZ));
      b.prism(circ(15, 28), 0, 5, { ...iron, bevel: 0.8 });                    // the turntable on the wrist servo
      b.at(tr(0, 0, 0));
      // back plate: wider at the wrist, the knuckle line slanting down to the little finger
      b.prism(around([[-38, 6, 6], [40, 6, 6], [46, 34, 5], [42, 97, 5], [10, 100, 5], [-39, 88, 5], [-45, 40, 5]]), 0, 3, { ...iron, bevel: 0.7 });
      // four finger servos lying on the plate, staggered, leads at the wrist end
      for (const [name, x] of FINGERS) {
        const y = SERVO_Y[name];
        b.prism(rrect(12.6, 30, 1.2, x, y), 3, 16, { ...body, bevel: 0.9 });
        b.prism(rrect(12.6, 40, 1.2, x, y), 10.5, 12.6, { ...body, bevel: 0.3 });   // mounting tabs
        b.prism(rrect(8.6, 15, 0.8, x, y + 3), 16, 16.25, { col: C.label, gloss: 0.55, bevel: 0.1 });
        for (const sy of [-17.6, 17.6]) for (const sx of [-3.4, 3.4]) head(b, x + sx, y + sy, 12.4, 1.25);
        [C.leadYellow, C.leadRed, C.leadBrown].forEach((col, k) => {
          b.prism(rrect(1.7, 11, 0.6, x - 2.1 + k * 2.1, y - 21), 6, 7.7, { col, gloss: 0.5, bevel: 0.4 });
        });
      }
      // the strap across the knuckle end of the servos, on four posts
      b.prism(around([[-39, 73, 5], [-39, 85, 5], [41, 96, 5], [41, 83, 5]]), 16.6, 19.2, { ...iron, bevel: 0.7 });
      for (const [x, y] of [[-39, 79], [41, 89.5], [-13, 82.5], [14, 86]]) {
        b.prism(circ(2.1, 10, x, y), 3, 16.6, steel);
        head(b, x, y, 19, 2.3);
      }
      for (const [x, y] of [[-38, 8], [40, 8], [-43, 42], [44, 60]]) head(b, x, y, 2.8, 2.3);
      // the thumb servo across the wrist end, shaft toward the little finger
      b.prism(rrect(31, 12.6, 1.2, 6, HORN.y), 3, 15.4, { ...body, bevel: 0.9 });
      b.prism(rrect(41, 12.6, 1.2, 6, HORN.y), 10, 12.1, { ...body, bevel: 0.3 });
      for (const sx of [-18.4, 18.4]) head(b, 6 + sx, HORN.y, 11.9, 1.25);
      b.prism(circ(3.2, 12, HORN.x, HORN.y), 15.4, 16.6, body);
      // the bracket the thumb hinges on
      b.prism(rrect(12, 26, 3, THUMB.x - 3, THUMB.y), 0, 6.5, { ...iron, bevel: 0.7 });
      b.at(mm(tr(THUMB.x, THUMB.y, THUMB.z), AX_XZ));
      pin(b, 0, 0, -8.2, 8.2, 1.6, 2.8);
      // knuckles: two cheeks per finger, the thumb-side one reaching up to carry pin A
      for (const [, x, y, fan, size] of FINGERS) {
        b.at(mm(tr(x, y, ZK), rz(fan), sc(size, size, size), AX_X));
        b.prism(around([[0, 0, 5.8], [-13, -4, 5], [-13, 4, 5]]), -6.6, -3.8, { ...iron, bevel: 0.6 });
        b.prism(around([[0, 0, 5.8], [-13, -4, 5], [-13, 4, 5], [BAR.a[0], BAR.a[1], 3.3]]), 3.8, 6.6, { ...iron, bevel: 0.6 });
        pin(b, 0, 0, -6.6, 6.6);
        pin(b, BAR.a[0], BAR.a[1], 6.6, BAR.x + 1, 1.2, 2.2);
      }
    });

    make("prox", (b) => {
      b.at(AX_X);
      b.prism(around([[0, 0, 5.6], [L1, 0, 5.2]]), -3.5, 3.5, { ...iron, bevel: 0.8 });
      head(b, L1 * 0.5, 0, 3.4, 1.5);
    });
    make("mid", (b) => {
      b.at(AX_X);
      b.prism(around([[0, 0, 5.6], [L2, 0, 4.9]]), -6.6, -3.8, { ...iron, bevel: 0.6 });
      b.prism(around([[0, 0, 5.6], [L2, 0, 4.9], [BAR.b[0], BAR.b[1], 3.2]]), 3.8, 6.6, { ...iron, bevel: 0.6 });
      b.prism(rrect(9, 6.5, 1, L2 * 0.52, 0), -3.8, 3.8, { ...iron, bevel: 0.3 });
      pin(b, 0, 0, -6.6, 6.6);
      pin(b, L2, 0, -6.6, 6.6, 1.3, 2.2);
      pin(b, BAR.b[0], BAR.b[1], 6.6, BAR.x + 1, 1.2, 2.2);
    });
    make("dist", (b) => {
      b.at(AX_X);
      b.prism(around([[0, 0, 4.9], [L3 - 5, 0, 4.2]]), -3.5, 3.5, { ...iron, bevel: 0.8 });
      // the fingertip: a wide flat pad with a round end, facing the palm
      b.at(tr(0, 0, 0));
      b.prism(around([[-1.6, 8, 4.6], [1.6, 8, 4.6], [0, L3 - 4.5, 6.6]]), 1.2, 5.2, pad);
    });
    make("bar", (b) => {
      // a bowed steel strip, one unit long so it can be laid between its two pins
      b.at(AX_X);
      const pts = [], n = 14, half = 1.75, bow = 3.2;
      const mid = (s) => [s * BAR.len, bow * 4 * s * (1 - s)];
      const slope = (s) => { const v = [BAR.len, bow * 4 * (1 - 2 * s)], l = Math.hypot(v[0], v[1]); return [-v[1] / l, v[0] / l]; };
      for (let i = 0; i <= n; i++) { const c = mid(i / n), k = slope(i / n); pts.push([c[0] - k[0] * half, c[1] - k[1] * half]); }
      for (let i = n; i >= 0; i--) { const c = mid(i / n), k = slope(i / n); pts.push([c[0] + k[0] * half, c[1] + k[1] * half]); }
      b.prism(pts, -0.7, 0.7, steel);
      b.prism(circ(2.9, 14, 0, 0), -0.7, 0.7, steel);
      b.prism(circ(2.9, 14, BAR.len, 0), -0.7, 0.7, steel);
    });
    make("thumb", (b) => {
      // two plates on a pin that runs up the hand, so the thumb swings on one axis only
      b.at(AX_XZ);
      const plate = around([[0, 0, 7], [30, 2.5, 6.4], [58, 6, 5.2]]);
      b.prism(plate, 3.2, 5.8, { ...iron, bevel: 0.6 });
      b.prism(plate, -5.8, -3.2, { ...iron, bevel: 0.6 });
      b.prism(around([[15, 1.2, 3.2], [44, 4.2, 3]]), -3.2, 3.2, { ...iron, bevel: 0.3 });
      b.prism(around([[0, 0, 8.4], [17, 1.4, 6.2]]), -7.2, -5.8, steel);       // the steel bracket at its root
      for (const [u, v] of [[17, 1.4], [33, 2.9], [50, 5]]) pin(b, u, v, -5.8, 5.8, 1.2, 2.2);
      b.prism(circ(2.1, 10, THUMB.crank[0], THUMB.crank[2]), 5.8, -THUMB.crank[1] + 1, brass);   // the brass post the rod pulls
    });
    make("horn", (b) => {
      b.at(tr(0, 0, 0));
      b.prism(around([[0, 0, 4.2], [0, HORN.arm, 2.7]]), 0, 2, chalk);
      b.prism(circ(3.4, 14), 2, 3.3, chalk);
      head(b, 0, 0, 3.2, 1.6);
      head(b, 0, HORN.arm, 1.9, 1.3);
    });
    make("rod", (b) => {
      b.at(AX_Y);
      b.prism(circ(1.5, 10), 0, ROD, { ...iron, bevel: 0.3 });
      b.at(AX_XZ);
      b.prism(circ(2.6, 12), -ROD - 1.2, -ROD + 1.2, steel);
      b.prism(circ(2.6, 12), -1.2, 1.2, steel);
    });
    return parts;
  }

  /* ---------------- shaders ---------------- */
  const VERT = `
attribute vec3 aPos; attribute vec3 aNor; attribute vec3 aCol; attribute vec2 aMat;
uniform mat4 uModel, uViewProj, uFlat; uniform mediump float uShadow;
varying vec3 vPos, vNor, vCol; varying vec2 vMat;
void main() {
  vec4 w = uModel * vec4(aPos, 1.0);
  if (uShadow > 0.5) w = uFlat * w;
  vPos = w.xyz; vNor = (uModel * vec4(aNor, 0.0)).xyz; vCol = aCol; vMat = aMat;
  gl_Position = uViewProj * w;
}`;
  const FRAG = `
precision mediump float;
uniform vec3 uEye, uKey, uKeyCol, uSky, uGround, uDusk, uShade; uniform float uShadow, uShadeA;
varying vec3 vPos, vNor, vCol; varying vec2 vMat;
vec3 room(vec3 r) {            // what a shiny part sees: the table below, the paper room above
  vec3 c = mix(uGround, uDusk, smoothstep(-0.7, -0.02, r.y));
  c = mix(c, uSky, smoothstep(-0.02, 0.55, r.y));
  return c + uKeyCol * pow(max(dot(r, uKey), 0.0), 18.0) * 1.4;
}
void main() {
  if (uShadow > 0.5) { gl_FragColor = vec4(pow(uShade, vec3(1.0 / 2.2)) * uShadeA, uShadeA); return; }
  vec3 n = normalize(vNor), v = normalize(uEye - vPos), h = normalize(uKey + v);
  float metal = vMat.x, gloss = vMat.y;
  float ndl = max(dot(n, uKey), 0.0), ndv = max(dot(n, v), 0.0);
  vec3 amb = mix(uGround, uSky, n.y * 0.5 + 0.5);
  float fres = pow(1.0 - ndv, 4.0);
  float spec = pow(max(dot(n, h), 0.0), mix(10.0, 110.0, gloss)) * (0.15 + gloss);
  vec3 seen = room(reflect(-v, n));
  vec3 plastic = vCol * (amb * 0.6 + uKeyCol * ndl * 0.95) + seen * gloss * (0.03 + 0.6 * fres) + uKeyCol * spec * 0.4 * ndl;
  vec3 steel = vCol * (seen * 1.05 + amb * 0.12) + uKeyCol * spec * 0.9;
  vec3 c = mix(plastic, steel, metal);
  gl_FragColor = vec4(pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2)), 1.0);
}`;

  /* ---------------- pose: pulse widths to bends ---------------- */
  const G = window.UNSPILT_GRIPS;
  function poseOf(grip) {
    const row = G && (G.grips[grip] || G.grips.open);
    if (!row) return null;
    const us = {};
    G.servos.forEach((s, i) => { us[s] = row[i]; });
    const f = G.travel.finger, t = G.travel.thumb;
    const curl = (v) => (f.straight - v) / (f.straight - f.curled);
    return [(us.thumb - t.out) / (t.folded - t.out), curl(us.index), curl(us.middle), curl(us.ring), curl(us.little),
            (us.wrist - 1500) / 1000];
  }

  const LABEL = {
    open: "The servo hand, open: four fingers straight and the thumb out to the side.",
    power: "The servo hand in a power grip: four fingers curled and the thumb folded in.",
    tripod: "The servo hand in a tripod grip: index and middle fingers half curled, ring and little fingers curled.",
    pinch: "The servo hand in a pinch: the index finger curled toward the thumb, three fingers straight.",
    lateral: "The servo hand in a lateral grip: four fingers curled, the thumb half up beside them.",
    point: "The servo hand pointing: the index finger straight, the other fingers curled.",
  };

  /* ---------------- mount ---------------- */
  function mount(figure, opts = {}) {
    if (!G || !poseOf("open")) return null;
    const canvas = document.createElement("canvas");
    canvas.className = "hand-gl";
    canvas.setAttribute("role", "img");
    const attrs = { alpha: true, antialias: true, stencil: true, depth: true, premultipliedAlpha: true, powerPreference: "low-power" };
    let gl = null;
    try { gl = canvas.getContext("webgl", attrs) || canvas.getContext("experimental-webgl", attrs); } catch (_) { gl = null; }
    if (!gl) return null;

    const still = matchMedia("(prefers-reduced-motion: reduce)");
    const BASE_YAW = 0.56, BASE_PITCH = 0.27;
    const S = {
      grip: null, target: poseOf("open"), pos: poseOf("open"), vel: [0, 0, 0, 0, 0, 0], a2: [0, 0, 0, 0],
      turn: 0, turnVel: 0, drag: null, dirty: true, seen: true, lastTs: 0, t0: 0, ready: false, lost: false, shift: 0, odd: false,
    };
    let prog, loc, bufs, colours, light;

    function readColours() {
      const chalk = rgb(token("--chalk"), "#f1eee6"), sage = rgb(token("--paper-lift"), "#8e988e"), paper = rgb(token("--paper"), "#e4e8e2");
      const dark = paper[1] < 0.2;                     // the room after dark
      const iron = rgb("#221d19"), iron2 = rgb("#332c27");
      colours = {
        iron: dark ? mix(iron, iron2, 0.5) : iron, body: dark ? mix(iron2, sage, 0.12) : iron2, label: mix(iron2, sage, dark ? 0.3 : 0.16),
        steel: mix(chalk, sage, 0.3), brass: rgb(token("--lead-yellow"), "#ae8e2e"), chalk,
        leadYellow: rgb(token("--lead-yellow"), "#ae8e2e"), leadRed: rgb(token("--lead-red"), "#a8322d"), leadBrown: rgb(token("--lead-brown"), "#75533b"),
      };
      light = dark
        ? { sky: mix(sage, chalk, 0.45), ground: sage, dusk: times(iron, 0.7), key: times(chalk, 2.1), shade: rgb("#141210"), shadeA: 0.42 }
        : { sky: mix(paper, chalk, 0.5), ground: sage, dusk: mix(iron, sage, 0.35), key: times(chalk, 1.25), shade: iron, shadeA: 0.24 };
    }

    function glInit() {
      const sh = (type, src) => {
        const s = gl.createShader(type);
        gl.shaderSource(s, src); gl.compileShader(s);
        if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(s) || "shader");
        return s;
      };
      prog = gl.createProgram();
      gl.attachShader(prog, sh(gl.VERTEX_SHADER, VERT));
      gl.attachShader(prog, sh(gl.FRAGMENT_SHADER, FRAG));
      ["aPos", "aNor", "aCol", "aMat"].forEach((n, i) => gl.bindAttribLocation(prog, i, n));
      gl.linkProgram(prog);
      if (!gl.getProgramParameter(prog, gl.LINK_STATUS)) throw new Error(gl.getProgramInfoLog(prog) || "link");
      gl.useProgram(prog);
      loc = {};
      for (const u of ["uModel", "uViewProj", "uFlat", "uShadow", "uEye", "uKey", "uKeyCol", "uSky", "uGround", "uDusk", "uShade", "uShadeA"]) {
        loc[u] = gl.getUniformLocation(prog, u);
      }
      upload();
      gl.enable(gl.DEPTH_TEST); gl.enable(gl.CULL_FACE);
      gl.clearColor(0, 0, 0, 0);
    }
    function upload() {
      readColours();
      const parts = buildParts(colours);
      if (bufs) for (const k in bufs) gl.deleteBuffer(bufs[k].buf);
      bufs = {};
      for (const k in parts) {
        const buf = gl.createBuffer();
        gl.bindBuffer(gl.ARRAY_BUFFER, buf);
        gl.bufferData(gl.ARRAY_BUFFER, parts[k], gl.STATIC_DRAW);
        bufs[k] = { buf, n: parts[k].length / 11 };
      }
      S.dirty = true;
    }

    /* where every part is, for the bends in S.pos */
    function place() {
      const p = S.pos, out = [];
      const root = tr(0, GROUND, 0);
      out.push(["base", root]);
      const palm = mm(root, ry(p[5] * Math.PI / 2));
      out.push(["palm", palm]);
      FINGERS.forEach(([, x, y, fan, size], i) => {
        const a1 = p[i + 1] * MCP_MAX, a2 = (S.a2[i] = secondJoint(a1, S.a2[i])), a3 = a2 * DIP_RATIO;
        const root = mm(palm, tr(x, y, ZK), rz(fan), sc(size, size, size));
        const prox = mul(root, rx(a1)), mid = mm(prox, tr(0, L1, 0), rx(a2));
        out.push(["prox", prox], ["mid", mid], ["dist", mm(mid, tr(0, L2, 0), rx(a3))]);
        const by = L1 * Math.cos(a1) + BAR.b[0] * Math.cos(a1 + a2) - BAR.b[1] * Math.sin(a1 + a2);
        const bz = L1 * Math.sin(a1) + BAR.b[0] * Math.sin(a1 + a2) + BAR.b[1] * Math.cos(a1 + a2);
        out.push(["bar", mm(root, tr(BAR.x, BAR.a[0], BAR.a[1]), rx(Math.atan2(bz - BAR.a[1], by - BAR.a[0])))]);
      });
      const fold = p[0] * THUMB_MAX;
      const thumb = mm(palm, tr(THUMB.x, THUMB.y, THUMB.z), ry(-fold));
      out.push(["thumb", thumb]);
      const swing = (35 - 70 * p[0]) * Math.PI / 180;
      out.push(["horn", mm(palm, tr(HORN.x, HORN.y, HORN.z), rz(-swing))]);
      const tip = xf(palm, [HORN.x + HORN.arm * Math.sin(swing), HORN.y + HORN.arm * Math.cos(swing), HORN.z + 3.6]);
      const post = xf(thumb, [THUMB.crank[0], THUMB.crank[1], THUMB.crank[2]]);
      out.push(["rod", barBetween(tip, post, [0, 0, 1], ROD)]);
      return out;
    }

    function resize() {
      const r = figure.getBoundingClientRect(), dpr = Math.min(window.devicePixelRatio || 1, 2);
      const w = Math.max(2, Math.round(r.width * dpr)), h = Math.max(2, Math.round(r.height * dpr));
      if (canvas.width !== w || canvas.height !== h) { canvas.width = w; canvas.height = h; S.dirty = true; }
      S.shift = Number(getComputedStyle(figure).getPropertyValue("--hand-shift")) || 0;
    }

    function draw(ts) {
      const w = canvas.width, h = canvas.height, aspect = w / h;
      gl.viewport(0, 0, w, h);
      gl.clearStencil(0);
      gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT | gl.STENCIL_BUFFER_BIT);
      // The camera stands on the thumb side of the palm, a little above the table, and
      // drifts a few degrees so a held grip is seen to be live and still.
      const drift = still.matches ? 0 : Math.sin((ts - S.t0) / 1000 * 0.42) * 0.055;
      const yaw = BASE_YAW + drift + S.turn, pitch = BASE_PITCH;
      const fov = 0.36, at = [8, 112, 8];
      const fit = Math.max(125 / Math.tan(fov / 2), 104 / (Math.tan(fov / 2) * aspect));
      const eye = [at[0] + fit * Math.sin(yaw) * Math.cos(pitch), at[1] + fit * Math.sin(pitch), at[2] + fit * Math.cos(yaw) * Math.cos(pitch)];
      const vp = mul(persp(fov, aspect, fit * 0.3, fit * 3), look(eye, at, [0, 1, 0]));
      for (let c = 0; c < 4; c++) vp[c * 4] += S.shift * vp[c * 4 + 3];   // slide the hand across the canvas
      const key = norm([-0.5 * Math.cos(BASE_YAW) + 0.55 * Math.sin(BASE_YAW), 0.85, 0.5 * Math.sin(BASE_YAW) + 0.55 * Math.cos(BASE_YAW)]);
      // everything pressed flat onto the table along the light: the cast shadow
      const flat = [1, 0, 0, 0, -key[0] / key[1], 0, -key[2] / key[1], 0, 0, 0, 1, 0, 0, 0.05, 0, 1];
      gl.uniformMatrix4fv(loc.uViewProj, false, new Float32Array(vp));
      gl.uniformMatrix4fv(loc.uFlat, false, new Float32Array(flat));
      gl.uniform3fv(loc.uEye, eye); gl.uniform3fv(loc.uKey, key);
      gl.uniform3fv(loc.uKeyCol, light.key); gl.uniform3fv(loc.uSky, light.sky); gl.uniform3fv(loc.uGround, light.ground);
      gl.uniform3fv(loc.uDusk, light.dusk); gl.uniform3fv(loc.uShade, light.shade); gl.uniform1f(loc.uShadeA, light.shadeA);
      const placed = place();
      const pass = () => {
        for (const [name, m] of placed) {
          const b = bufs[name];
          gl.bindBuffer(gl.ARRAY_BUFFER, b.buf);
          gl.vertexAttribPointer(0, 3, gl.FLOAT, false, 44, 0);
          gl.vertexAttribPointer(1, 3, gl.FLOAT, false, 44, 12);
          gl.vertexAttribPointer(2, 3, gl.FLOAT, false, 44, 24);
          gl.vertexAttribPointer(3, 2, gl.FLOAT, false, 44, 36);
          gl.uniformMatrix4fv(loc.uModel, false, new Float32Array(m));
          gl.drawArrays(gl.TRIANGLES, 0, b.n);
        }
      };
      for (let i = 0; i < 4; i++) gl.enableVertexAttribArray(i);
      // shadow first: one flat tone, each pixel darkened once however many parts cover it
      gl.uniform1f(loc.uShadow, 1);
      gl.disable(gl.DEPTH_TEST); gl.disable(gl.CULL_FACE); gl.enable(gl.BLEND); gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
      gl.enable(gl.STENCIL_TEST); gl.stencilFunc(gl.EQUAL, 0, 0xff); gl.stencilOp(gl.KEEP, gl.KEEP, gl.INCR);
      pass();
      gl.disable(gl.STENCIL_TEST); gl.disable(gl.BLEND); gl.enable(gl.DEPTH_TEST); gl.enable(gl.CULL_FACE);
      gl.uniform1f(loc.uShadow, 0);
      pass();
    }

    /* each servo settles on its target with a small overshoot, like the page's other motion */
    function step(dt) {
      const W = 15, Z = 0.74;
      let moving = false;
      for (let n = Math.max(1, Math.ceil(dt / 0.008)), k = 0; k < n; k++) {
        const h = dt / n;
        for (let i = 0; i < 6; i++) {
          S.vel[i] += (W * W * (S.target[i] - S.pos[i]) - 2 * Z * W * S.vel[i]) * h;
          S.pos[i] += S.vel[i] * h;
        }
        if (!S.drag) { S.turnVel += (-90 * S.turn - 15 * S.turnVel) * h; S.turn += S.turnVel * h; }
      }
      for (let i = 0; i < 6; i++) {
        if (Math.abs(S.target[i] - S.pos[i]) > 0.0004 || Math.abs(S.vel[i]) > 0.002) moving = true;
        else { S.pos[i] = S.target[i]; S.vel[i] = 0; }
      }
      if (!S.drag && (Math.abs(S.turn) > 0.0005 || Math.abs(S.turnVel) > 0.002)) moving = true;
      return moving;
    }
    function frame(ts) {
      requestAnimationFrame(frame);
      if (S.lost || !S.ready) return;
      const dt = Math.min(0.05, S.lastTs ? (ts - S.lastTs) / 1000 : 0);
      S.lastTs = ts;
      const moving = step(dt);
      if (!S.seen) return;
      const busy = moving || S.dirty || S.drag;
      S.odd = !S.odd;
      // a held grip only drifts, so it is drawn every other frame; under reduced motion, not at all
      if (busy || (!still.matches && S.odd)) { resize(); draw(ts); S.dirty = false; }
    }

    function setGrip(grip, instant) {
      const pose = poseOf(grip);
      if (!pose) return;
      const first = S.grip == null;
      S.grip = grip;
      S.target = pose;
      if (instant || first || still.matches) { S.pos = pose.slice(); S.vel = [0, 0, 0, 0, 0, 0]; }
      canvas.setAttribute("aria-label", LABEL[grip] || `The servo hand in the ${grip} grip.`);
      S.dirty = true;
    }

    /* a small turn by dragging; let go and it comes back */
    canvas.addEventListener("pointerdown", (e) => {
      if (still.matches) return;
      S.drag = { x: e.clientX, turn: S.turn };
      S.turnVel = 0;
      canvas.setPointerCapture(e.pointerId);
      canvas.classList.add("turning");
    });
    canvas.addEventListener("pointermove", (e) => {
      if (!S.drag) return;
      S.turn = Math.max(-0.6, Math.min(0.6, S.drag.turn - (e.clientX - S.drag.x) * 0.006));
    });
    const drop = () => { S.drag = null; canvas.classList.remove("turning"); };
    canvas.addEventListener("pointerup", drop);
    canvas.addEventListener("pointercancel", drop);

    const show = (on) => { figure.classList.toggle("gl", on); if (opts.onChange) opts.onChange(on); };
    canvas.addEventListener("webglcontextlost", (e) => { e.preventDefault(); S.lost = true; show(false); });
    canvas.addEventListener("webglcontextrestored", () => {
      try { bufs = null; glInit(); S.lost = false; show(true); } catch (_) { show(false); }
    });

    try { glInit(); } catch (_) { return null; }
    figure.appendChild(canvas);
    S.ready = true;
    show(true);
    // the theme button and the system theme both change the tokens the materials are made of
    new MutationObserver(() => { if (!S.lost) upload(); }).observe(document.documentElement, { attributes: true, attributeFilter: ["data-theme"] });
    matchMedia("(prefers-color-scheme: dark)").addEventListener("change", () => { if (!S.lost) upload(); });
    still.addEventListener("change", () => { S.dirty = true; });
    if ("ResizeObserver" in window) new ResizeObserver(() => { S.dirty = true; }).observe(figure);
    if ("IntersectionObserver" in window) {
      new IntersectionObserver((es) => { S.seen = es[es.length - 1].isIntersecting; S.dirty = true; }).observe(figure);
    }
    S.t0 = performance.now();
    requestAnimationFrame(frame);
    // pose() is each servo's bend right now (thumb, four fingers, wrist): the page checks read it
    return (window.UnspiltHand.current = { setGrip, canvas, pose: () => S.pos.slice() });
  }

  window.UnspiltHand = { mount };
})();
