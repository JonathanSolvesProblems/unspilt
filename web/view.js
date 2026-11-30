/* The Unspilt view: plays a recorded run (web/replay/*.json) or, when served by
 * unspilt-web on the target, follows the live hand through /events. */
(() => {
  "use strict";

  const GRIPS = ["rest", "open", "power", "tripod", "pinch", "lateral", "point"];
  const ART = { open: "art/open.webp", power: "art/power.webp", tripod: "art/tripod.webp",
                pinch: "art/pinch.webp", lateral: "art/lateral.webp", point: "art/point.webp" };
  const ALT = {
    open: "A painted open hand, fingers straight, holding nothing.",
    power: "A painted hand holding a full mug of tea in a power grip.",
    tripod: "A painted hand holding a pencil between thumb, index and middle finger.",
    pinch: "A painted hand holding a small button between thumb and index fingertip.",
    lateral: "A painted hand holding a key against the side of the index finger.",
    point: "A painted hand pointing with the index finger.",
  };
  // lead collars: the colour bands on the clinic's electrode leads, then two-band combinations
  const LEADS = [["--lead-red"], ["--lead-green"], ["--lead-brown"], ["--lead-black"], ["--lead-white"],
                 ["--lead-yellow"], ["--lead-red", "--lead-white"], ["--lead-green", "--lead-white"],
                 ["--lead-brown", "--lead-white"], ["--lead-black", "--lead-white"],
                 ["--lead-yellow", "--lead-white"], ["--lead-red", "--lead-black"]];
  const STEP_MS = 50, WINDOW_MS = 3000;
  const $ = (id) => document.getElementById(id);
  const nf = new Intl.NumberFormat("en-CA");
  const css = (v) => getComputedStyle(document.documentElement).getPropertyValue(v).trim();
  const SVGNS = "http://www.w3.org/2000/svg";
  const el = (tag, attrs, parent) => {
    const n = document.createElementNS(SVGNS, tag);
    for (const k in attrs) n.setAttribute(k, attrs[k]);
    if (parent) parent.appendChild(n);
    return n;
  };

  Object.values(ART).forEach((src) => { const i = new Image(); i.src = src; });

  /* ---------------- state ---------------- */
  const state = {
    data: null, idx: 0, playing: false, speed: 1, vt: 0, last: 0, live: false,
    history: [],               // {t, cls, conf, onTime, grip, effort}
    grip: "power", quietSince: null, backAfter: null, backAt: 0,
    norm: [], effortNorm: 1,
    counts: { decisions: 0, late: 0, quiet: 0 },
  };

  /* ---------------- the forearm, in cross-section ---------------- */
  const ring = $("ring");
  let pads = [];
  function buildRing(n) {
    ring.replaceChildren();
    const title = el("title", { id: "ring-title" }, ring);
    title.textContent = "Sensors around the forearm, seen in cross-section";
    const defs = el("defs", {}, ring);
    const f = el("filter", { id: "soft", x: "-60%", y: "-60%", width: "220%", height: "220%" }, defs);
    el("feGaussianBlur", { stdDeviation: 7 }, f);
    const cx = 170, cy = 125, rx = 100, ry = 100;
    el("ellipse", { cx, cy, rx, ry, class: "forearm" }, ring);
    pads = [];
    for (let i = 0; i < n; i++) {
      const a = -Math.PI / 2 + (i * 2 * Math.PI) / n;   // sensor 1 on top, then round the arm
      const ox = Math.cos(a), oy = Math.sin(a);
      const px = cx + rx * ox, py = cy + ry * oy;
      // warmth: the muscle under the pad, drawn inside the forearm
      const warm = el("circle", { cx: (cx + rx * 0.62 * ox).toFixed(1), cy: (cy + ry * 0.62 * oy).toFixed(1),
                                   r: 0, class: "warmth", filter: "url(#soft)", opacity: 0 }, ring);
      const g = el("g", { transform: `translate(${px.toFixed(1)} ${py.toFixed(1)})` }, ring);
      el("circle", { r: 13, class: "pad-foam" }, g);
      el("circle", { r: 13, class: "pad-rim" }, g);
      for (let d = 0; d < 10; d++) {   // the Red Dot print
        const b = (d * 2 * Math.PI) / 10;
        el("circle", { cx: (9 * Math.cos(b)).toFixed(1), cy: (9 * Math.sin(b)).toFixed(1), r: 0.9, class: "pad-print" }, g);
      }
      el("circle", { r: 3.2, class: "pad-snap" }, g);
      const num = el("text", { x: (ox * 28).toFixed(1), y: (oy * 28 + 5).toFixed(1), "text-anchor": "middle", class: "pad-num" }, g);
      num.textContent = String(i + 1);
      pads.push(warm);
    }
  }
  function drawPads(uv) {
    // The decoder reads the pattern across the arm, not the loudness of one muscle, so the
    // warmth shows each muscle against the others: the busiest pads glow, the rest stay cool.
    const rel = pads.map((_, i) => {
      const v = uv && uv[i] != null ? uv[i] : 0;
      if (!state.fixedNorm) state.norm[i] = Math.max(v, (state.norm[i] || 1) * 0.9995, 1);
      return Math.min(1, v / (state.norm[i] || 1));
    });
    const lo = Math.min(...rel), hi = Math.max(...rel), span = Math.max(hi - lo, 0.08);
    const loud = Math.min(1, hi * 1.4);   // nothing glows when the whole arm is at rest
    for (let i = 0; i < pads.length; i++) {
      const w = Math.pow((rel[i] - lo) / span, 1.6) * loud;
      pads[i].setAttribute("r", (4 + 16 * Math.sqrt(w)).toFixed(1));
      pads[i].setAttribute("opacity", (0.85 * w).toFixed(2));
    }
  }
  function effortOf(uv) {
    if (!uv || !uv.length) return 0;
    const s = uv.reduce((a, b) => a + b, 0) / uv.length;
    if (!state.fixedNorm) state.effortNorm = Math.max(s, state.effortNorm * 0.9995, 1);
    return Math.min(1, s / state.effortNorm);
  }

  /* ---------------- the trace along the level, and the strip ---------------- */
  const tracePath = $("trace-path");
  function drawTrace(now) {
    tracePath.setAttribute("d", "");
    return;
    const h = state.history.filter((d) => now - d.t <= WINDOW_MS);
    if (h.length < 2) { tracePath.setAttribute("d", ""); return; }
    // the muscle signal's envelope: how hard the arm works, mirrored above and below the level
    const pts = h.map((p) => [1000 - ((now - p.t) / WINDOW_MS) * 1000, 2 + p.effort * 34]);
    let d = "M" + pts[0][0].toFixed(1) + " " + (40 - pts[0][1]).toFixed(1);
    for (let i = 1; i < pts.length; i++) d += "L" + pts[i][0].toFixed(1) + " " + (40 - pts[i][1]).toFixed(1);
    for (let i = pts.length - 1; i >= 0; i--) d += "L" + pts[i][0].toFixed(1) + " " + (40 + pts[i][1]).toFixed(1);
    tracePath.setAttribute("d", d + "Z");
  }
  const rowMuscle = $("row-muscle"), stripDec = $("strip-decoder"), stripHand = $("strip-hand");
  function drawStrip(now) {
    [rowMuscle, stripDec, stripHand].forEach((r) => r.replaceChildren());
    const W = Math.max(200, Math.round(stripDec.getBoundingClientRect().width));
    rowMuscle.setAttribute("viewBox", `0 0 ${W} 40`);
    stripDec.setAttribute("viewBox", `0 0 ${W} 44`);
    stripHand.setAttribute("viewBox", `0 0 ${W} 44`);
    const x = (t) => W - ((now - t) / WINDOW_MS) * W;
    const h = state.history.filter((d) => now - d.t <= WINDOW_MS);
    for (const [row, hh] of [[rowMuscle, 40], [stripDec, 44], [stripHand, 44]]) {
      for (let k = 1; k < 6; k++) el("line", { x1: (W * k) / 6, x2: (W * k) / 6, y1: 2, y2: hh - 2, class: "grid" }, row);
      el("line", { x1: W - 0.5, x2: W - 0.5, y1: 0, y2: hh, class: "now-edge" }, row);
    }
    // muscles: the envelope of the arm's signal, mirrored about the row's middle
    if (h.length > 1) {
      let top = "", bot = "";
      h.forEach((p, i) => {
        const xx = Math.max(0, x(p.t)).toFixed(1), a = 1 + p.effort * 18;
        top += (i ? "L" : "M") + xx + " " + (20 - a).toFixed(1);
        bot = "L" + xx + " " + (20 + a).toFixed(1) + bot;
      });
      el("path", { d: top + bot + "Z", class: "muscle-env" }, rowMuscle);
    }
    // decoder: one tick per decision, taller when surer; a dashed box where it went quiet
    let prev = null;
    for (const d of h) {
      if (prev && d.t - prev.t > 2.5 * STEP_MS) {
        const x0 = x(prev.t), x1 = x(d.t);
        el("rect", { x: x0 + 3, y: 6, width: Math.max(0, x1 - x0 - 6), height: 32, class: "quiet-gap" }, stripDec);
        if (x1 - x0 > 90) {
          const lab = el("text", { x: (x0 + x1) / 2, y: 27, "text-anchor": "middle", class: "quiet-label" }, stripDec);
          lab.textContent = `quiet ${nf.format(Math.round(d.t - prev.t))} ms`;
        }
      }
      const cx = x(d.t), hgt = 6 + 30 * Math.max(0, Math.min(1, d.conf));
      el("line", { x1: cx, x2: cx, y1: 40, y2: 40 - hgt,
                   class: "tick" + (d.cls <= 0 ? " rest" : "") + (d.onTime ? "" : " late") }, stripDec);
      prev = d;
    }
    // hand: a flat bar per run of one grip, its name written above it
    if (state.quietSince != null && h.length) {
      const x0 = x(h[h.length - 1].t);
      el("rect", { x: x0, y: 6, width: Math.max(0, W - x0 - 3), height: 32, class: "quiet-gap" }, stripDec);
    }
    let runStart = 0;
    for (let i = 1; i <= h.length; i++) {
      if (i === h.length || h[i].grip !== h[runStart].grip) {
        const g = h[runStart].grip, x0 = Math.max(0, x(h[runStart].t)), x1 = i === h.length ? W : x(h[i].t);
        el("rect", { x: x0, y: 26, width: Math.max(0, x1 - x0 - 2), height: 12, class: "bar" + (g === "open" ? " open" : "") }, stripHand);
        if (x1 - x0 > 46) {
          const t = el("text", { x: x0 + 2, y: 19, class: "bar-label" }, stripHand);
          t.textContent = g;
        }
        runStart = i;
      }
    }
  }

  /* ---------------- the narrator ---------------- */
  const painting = $("painting"), level = $("level");
  function showGrip(g, at) {
    if (g === state.grip) return;
    state.grip = g;
    state.gripSince = at != null ? at : null;
    $("grip-name").textContent = g;
    painting.classList.add("swap");
    painting.src = ART[g] || ART.open;
    painting.alt = ALT[g] || "";
    requestAnimationFrame(() => requestAnimationFrame(() => painting.classList.remove("swap")));
    level.classList.add("moving");
    setTimeout(() => level.classList.remove("moving"), 140);
  }
  function say(nowMs) {
    const held = state.grip !== "open";
    let s;
    if (state.quietSince != null) {
      const q = nf.format(Math.round(nowMs - state.quietSince));
      s = held ? `Holding on its own. The decoder has been quiet for ${q} ms.`
               : `Staying open. The decoder has been quiet for ${q} ms.`;
    } else if (state.backAfter != null && nowMs - state.backAt < 2500) {
      s = `Decoder back after ${nf.format(Math.round(state.backAfter))} ms. Nothing moved.`;
    } else {
      const last = state.history[state.history.length - 1];
      const since = state.gripSince != null ? (nowMs - state.gripSince) / 1000 : null;
      const sure = last ? Math.round(last.conf * 100) : null;
      const heldFor = since != null ? `Held for ${since.toFixed(1)} s.` : "Holding.";
      s = held ? `${heldFor} The decoder is ${sure}% sure of ${GRIPS[last.cls] === "rest" ? "rest" : GRIPS[last.cls]}.`
               : `Open for ${since != null ? since.toFixed(1) + " s" : "now"}. Nothing held.`;
    }
    $("say").textContent = s;
  }
  function tally() {
    const c = state.counts;
    if (!c.decisions) { $("tally").textContent = "No decisions yet."; return; }
    let s = `${nf.format(c.decisions)} decisions so far, ${c.late ? nf.format(c.late) + " too late" : "none late"}`;
    if (c.quiet) s += `, held on its own ${nf.format(c.quiet)} ${c.quiet === 1 ? "time" : "times"}`;
    $("tally").textContent = s + ".";
  }

  function decision(d, nowMs) {
    const prev = state.history[state.history.length - 1];
    if (prev && d.t - prev.t > 2.5 * STEP_MS) {
      state.counts.quiet += 1;
      state.backAfter = d.t - prev.t;
      state.backAt = nowMs;
    }
    state.quietSince = null;
    state.history.push(d);
    while (state.history.length && d.t - state.history[0].t > WINDOW_MS + 500) state.history.shift();
    state.counts.decisions += 1;
    if (!d.onTime) state.counts.late += 1;
    showGrip(d.grip, d.t);
  }

  /* ---------------- replay ---------------- */
  const rowToDecision = (row) => ({ t: row[0], cls: row[3], conf: row[4] / 100, onTime: !!row[5],
                                    grip: GRIPS[row[2]] === "rest" ? "open" : (GRIPS[row[2]] || "open"),
                                    effort: effortOf(row[7]) });
  async function loadRecording(name) {
    state.data = await (await fetch(`replay/${name}.json`)).json();
    state.idx = 0; state.history = []; state.vt = 0;
    state.counts = { decisions: 0, late: 0, quiet: 0 };
    // each channel's ceiling: its own 95th percentile across the recording
    state.fixedNorm = true;
    state.norm = Array.from({ length: state.data.channels }, (_, c) => {
      const v = state.data.rows.map((r) => r[7][c]).sort((a, b) => a - b);
      return Math.max(1, v[Math.floor(v.length * 0.95)]);
    });
    const eff = state.data.rows.map((r) => r[7].reduce((a, b) => a + b, 0) / r[7].length).sort((a, b) => a - b);
    state.effortNorm = Math.max(1, eff[Math.floor(eff.length * 0.95)]);
    buildRing(state.data.channels);
    $("recording-note").textContent = `Playing: ${state.data.source || state.data.label}.`;
    $("scrub").max = String(state.data.rows.length - 1);
    stepTo(0);
  }
  function stepTo(i) {
    const rows = state.data.rows;
    state.history = [];
    state.counts = { decisions: 0, late: 0, quiet: 0 };
    for (let k = 0; k <= i; k++) {
      const d = rowToDecision(rows[k]);
      const prev = state.history[state.history.length - 1];
      if (prev && d.t - prev.t > 2.5 * STEP_MS) state.counts.quiet += 1;
      state.counts.decisions += 1;
      if (!d.onTime) state.counts.late += 1;
      state.history.push(d);
      if (state.history.length > WINDOW_MS / STEP_MS + 20) state.history.shift();
    }
    state.idx = i;
    state.vt = rows[i][0];
    state.quietSince = null;
    const g = state.history[state.history.length - 1].grip;
    let k = i;
    while (k > 0 && (GRIPS[rows[k - 1][2]] === "rest" ? "open" : GRIPS[rows[k - 1][2]]) === g) k--;
    state.grip = null;
    showGrip(g, rows[k][0]);
    drawPads(rows[i][7]);
    paintRow(rows[i]);
  }
  function paintRow(row, now) {
    now = now == null ? row[0] : now;
    const asked = row[6] === 255 ? null : GRIPS[row[6]];
    const hand = GRIPS[row[2]] === "rest" ? "open" : GRIPS[row[2]];
    let line = "";
    if (asked === "rest") line = hand === "open" ? "Asked to relax." : `Asked to relax. The ${hand} grip stays.`;
    else if (asked === hand) line = `Asked for ${asked}, and in it.`;
    else if (asked === "open") line = `Asked for open. Still in ${hand}.`;
    else if (asked) line = hand === "open" ? `Asked for ${asked}. Not closed yet.` : `Asked for ${asked}. Still in ${hand}.`;
    $("asked").textContent = line;
    $("asked").classList.toggle("off-target", !!asked && asked !== "rest" && asked !== hand);
    drawStrip(now);
    drawTrace(now);
    say(now);
    tally();
    $("scrub").value = String(state.idx);
  }
  // Replays run on a clock (stream time), not row by row, so a quiet spell, when the
  // decoder sent nothing, plays out at its real length.
  function tick(ts) {
    if (state.playing && state.data) {
      const rows = state.data.rows;
      state.vt += (state.last ? ts - state.last : 0) * state.speed;
      while (state.idx < rows.length - 1 && rows[state.idx + 1][0] <= state.vt) {
        state.idx += 1;
        const d = rowToDecision(rows[state.idx]);
        decision(d, d.t);
        drawPads(rows[state.idx][7]);
      }
      const lastT = rows[state.idx][0];
      state.quietSince = state.vt - lastT > 2.5 * STEP_MS && state.idx < rows.length - 1 ? lastT : null;
      paintRow(rows[state.idx], state.vt);
      if (state.idx >= rows.length - 1) setPlaying(false);
    }
    state.last = ts;
    requestAnimationFrame(tick);
  }
  function setPlaying(on) {
    state.playing = on;
    $("play").setAttribute("aria-pressed", String(on));
    $("play").textContent = on ? "Pause" : "Play";
  }

  /* ---------------- live ---------------- */
  function goLive() {
    state.live = true;
    $("recording-note").textContent = "Live from the hand: Raspberry Pi 4 on QNX 8.0.";
    ["play", "speed", "scrub"].forEach((id) => ($(id).hidden = true));
    $("recording").closest(".pick").hidden = true;
    let lastEnd = null;
    const es = new EventSource("events");
    es.onmessage = (m) => {
      const msg = JSON.parse(m.data), h = msg.hand, now = msg.t;
      if (!pads.length) buildRing(msg.emg_uv.length);
      drawPads(msg.emg_uv);
      if (h) {
        if (h.last_end_sample !== lastEnd) {
          lastEnd = h.last_end_sample;
          decision({ t: now, cls: GRIPS.indexOf(h.last_cls), conf: h.last_conf, onTime: true,
                     grip: h.grip === "rest" ? "open" : h.grip, effort: effortOf(msg.emg_uv) }, now);
          state.counts.decisions = h.decisions;
          state.counts.late = h.late;
          state.counts.quiet = h.silences;
        }
        if (h.holding_alone && state.quietSince == null) state.quietSince = now - h.ms_since_decision;
        showGrip(h.grip === "rest" ? "open" : h.grip);
      }
      drawStrip(now);
      drawTrace(now);
      if (h && h.calibrating) $("say").textContent = `Make a ${h.grip} grip with your arm and hold it.`;
      else say(now);
      $("asked").textContent = h && h.recalibrate_suggested ? "The fit is drifting. A two-minute calibration will help." : "";
      tally();
    };
  }

  /* ---------------- controls ---------------- */
  $("play").addEventListener("click", () => {
    if (state.data && state.idx >= state.data.rows.length - 1) stepTo(0);
    setPlaying(!state.playing);
  });
  $("speed").addEventListener("click", () => {
    state.speed = state.speed === 1 ? 4 : state.speed === 4 ? 0.25 : 1;
    $("speed").textContent = "Speed " + (state.speed === 0.25 ? "¼×" : `${state.speed}×`);
  });
  $("scrub").addEventListener("input", (e) => { setPlaying(false); stepTo(Number(e.target.value)); });
  $("recording").addEventListener("change", (e) => { setPlaying(false); loadRecording(e.target.value); });
  $("theme").addEventListener("click", () => {
    const root = document.documentElement;
    const dark = root.dataset.theme ? root.dataset.theme === "dark" : matchMedia("(prefers-color-scheme: dark)").matches;
    root.dataset.theme = dark ? "light" : "dark";
    $("theme").textContent = dark ? "Dark" : "Light";
    try { localStorage.setItem("unspilt-theme", root.dataset.theme); } catch (_) { /* private mode */ }
    buildRing(pads.length || (state.data ? state.data.channels : 8));
  });
  try { const t = localStorage.getItem("unspilt-theme"); if (t) document.documentElement.dataset.theme = t; } catch (_) { /* ignore */ }
  {
    const root = document.documentElement;
    const dark = root.dataset.theme ? root.dataset.theme === "dark" : matchMedia("(prefers-color-scheme: dark)").matches;
    $("theme").textContent = dark ? "Light" : "Dark";
  }

  /* ---------------- start ---------------- */
  async function start() {
    try {
      const probe = await fetch("live", { cache: "no-store" });
      if (probe.ok && (await probe.json()).live) { goLive(); requestAnimationFrame(tick); return; }
    } catch (_) { /* not on the target */ }
    const idx = await (await fetch("replay/index.json")).json();
    const sel = $("recording");
    for (const r of idx.recordings) {
      const o = document.createElement("option");
      o.value = r.file; o.textContent = r.title;
      sel.appendChild(o);
    }
    const q = new URLSearchParams(location.search);
    const want = q.get("r") || idx.recordings[0].file;
    if (![...sel.options].some((o) => o.value === want)) {
      const o = document.createElement("option");
      o.value = want; o.textContent = want;
      sel.appendChild(o);
    }
    sel.value = want;
    await loadRecording(want);
    const at = Number(q.get("t") || 0);
    if (at) {
      const rows = state.data.rows;
      let i = 0;
      while (i < rows.length - 1 && rows[i + 1][0] <= at) i++;
      stepTo(i);
    }
    if (q.get("play") === "1") setPlaying(true);
    requestAnimationFrame(tick);
  }
  start();
})();
