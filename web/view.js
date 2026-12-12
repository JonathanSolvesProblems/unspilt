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

  // The hand is drawn live in 3D (hand3d.js) from the same pulse widths the real hand is
  // sent. Without WebGL, or with ?gl=0, the page keeps the paintings, one per grip.
  let drawn = false;   // true while the 3D hand is on screen
  const hand3d = window.UnspiltHand && new URLSearchParams(location.search).get("gl") !== "0"
    ? window.UnspiltHand.mount($("hand"), { onChange: (on) => {
        drawn = on;
        $("scene").classList.toggle("live-hand", on);
        if (!on) paint(state.grip);   // the graphics context went away: back to the painting
      } }) : null;
  if (!hand3d) Object.values(ART).forEach((src) => { const i = new Image(); i.src = src; });

  /* ---------------- state ---------------- */
  const state = {
    data: null, idx: 0, playing: false, speed: 1, vt: 0, last: 0, live: false,
    history: [],               // {t, cls, conf, onTime, grip, changed, effort}
    grip: "power", quietSince: null, backAfter: null, backAt: 0, backFrom: null, backCause: null,
    norm: [], effortNorm: 1, events: [],
    counts: { decisions: 0, late: 0, quiet: 0 },
  };

  /* ---------------- the recording's own clocks: the arm, the prompt, the decoder's life ---------------- */
  // emg[i] is the muscle level over the 50 ms that end at (i + 1) * emg_step_ms
  function emgAt(t) {
    const d = state.data;
    if (!d || !d.emg || !d.emg.length) return null;
    return d.emg[Math.min(d.emg.length - 1, Math.max(0, Math.floor(t / d.emg_step_ms) - 1))];
  }
  function askedAt(t) {
    const a = state.data && state.data.asked;
    if (!a || !a.length) return 255;
    let lo = 0, hi = a.length - 1;
    while (lo < hi) { const m = (lo + hi + 1) >> 1; if (a[m][0] <= t) lo = m; else hi = m - 1; }
    return a[lo][1];
  }
  // What happened to the decoder between two moments: killed by the hand controller, and/or
  // started again by SLM. A start with no kill before it means the decoder died by itself.
  function causeIn(t0, t1) {
    let killed = false, started = false;
    for (const e of state.events) {
      if (e.t_stream > t0 && e.t_stream <= t1) {
        if (e.kind === "killed") killed = true; else started = true;
      }
    }
    return killed || started ? { killed, started } : null;
  }
  function restartsBy(t) { return state.events.filter((e) => e.kind === "decoder_start" && e.t_stream <= t).length; }
  const endOf = () => (state.data ? state.data.end_ms || state.data.rows[state.data.rows.length - 1][0] : 0);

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
    // muscles: the envelope of the arm's signal, mirrored about the row's middle. A replay
    // has the arm on its own clock, so it keeps moving while the decoder is silent.
    const arm = state.data && state.data.emg
      ? (() => {
          const st = state.data.emg_step_ms, pts = [];
          for (let t = Math.max(st, Math.ceil((now - WINDOW_MS) / st) * st); t <= now; t += st) pts.push({ t, effort: effortOf(emgAt(t)) });
          return pts;
        })()
      : h;
    if (arm.length > 1) {
      let top = "", bot = "";
      arm.forEach((p, i) => {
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
          // No durations here or in say(): a quiet spell's length is mostly SLM's restart time,
          // and the QNX licence (4.6(i)) excludes timing QNX-provided software.
          lab.textContent = "quiet";
        }
      }
      const cx = x(d.t), hgt = 6 + 30 * Math.max(0, Math.min(1, d.conf));
      el("line", { x1: cx, x2: cx, y1: 40, y2: 40 - hgt,
                   class: "tick" + (d.cls <= 0 ? " rest" : "") + (d.onTime ? "" : " late") }, stripDec);
      prev = d;
    }
    if (state.quietSince != null) {
      const x0 = h.length ? x(h[h.length - 1].t) : 0;   // silent for the whole window
      el("rect", { x: x0, y: 6, width: Math.max(0, W - x0 - 3), height: 32, class: "quiet-gap" }, stripDec);
    }
    // the decoder's life: a notch where the hand controller killed it or SLM started it again
    for (const e of state.events) {
      if (e.t_stream > now || now - e.t_stream > WINDOW_MS) continue;
      const ex = x(e.t_stream);
      el("path", { d: `M${(ex - 4).toFixed(1)} 0 L${(ex + 4).toFixed(1)} 0 L${ex.toFixed(1)} 6 Z`,
                   class: "life-mark" + (e.kind === "killed" ? " killed" : "") }, stripDec);
    }
    // hand: a flat bar per run of one grip, its name written above it. The grip held when the
    // window opens carries in from the left, so a hand holding through a long silence still shows.
    const carried = state.history.filter((d) => now - d.t > WINDOW_MS).pop();
    const hb = carried ? [{ t: now - WINDOW_MS, grip: carried.grip }, ...h] : h;
    let runStart = 0;
    for (let i = 1; i <= hb.length; i++) {
      if (i === hb.length || hb[i].grip !== hb[runStart].grip) {
        const g = hb[runStart].grip, x0 = Math.max(0, x(hb[runStart].t)), x1 = i === hb.length ? W : x(hb[i].t);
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
  function paint(g) {
    painting.classList.add("swap");
    painting.src = ART[g] || ART.open;
    painting.alt = ALT[g] || "";
    requestAnimationFrame(() => requestAnimationFrame(() => painting.classList.remove("swap")));
  }
  function showGrip(g, at) {
    if (g === state.grip) return;
    // a jump in the recording lands in its grip at once; a change while playing moves there
    if (hand3d) hand3d.setGrip(g, state.grip == null);
    state.grip = g;
    state.gripSince = at != null ? at : null;
    $("grip-name").textContent = g;
    if (!drawn) paint(g);
    level.classList.add("moving");
    setTimeout(() => level.classList.remove("moving"), 140);
  }
  function say(nowMs) {
    const held = state.grip !== "open";
    let s;
    if (state.quietSince != null) {
      const c = causeIn(state.quietSince, nowMs);
      s = held ? "Holding on its own. " : "Open on its own. ";
      if (c && c.killed && c.started) s += "Hung decoder killed and restarted.";
      else if (c && c.killed) s += "Hung decoder killed.";
      else if (c) s += "Decoder crashed; SLM restarted it.";
      else if (!state.live && nowMs - state.quietSince > 2000) s += "Decoder hung, and nothing restarts it.";
      else s += "The decoder is quiet.";
    } else if (state.backAfter != null && nowMs - state.backAt < 2500) {
      const still = state.backFrom === state.grip ? " The hand never moved." : "";
      s = `${state.backCause ? "New decoder" : "Decoder"} answering again.${still}`;
    } else {
      const last = state.history[state.history.length - 1];
      const since = state.gripSince != null ? (nowMs - state.gripSince) / 1000 : null;
      const sure = last ? Math.round(last.conf * 100) : null;
      const heldFor = since != null ? `Held for ${since.toFixed(1)} s.` : "Holding.";
      const said = last ? GRIPS[last.cls] || "nothing" : "nothing";
      const actsOnAll = !!state.data && state.data.mode === "raw";
      if (last && !last.onTime && last.changed) {
        s = `A late decision moved the hand to ${state.grip}.`;
      } else if (last && !last.onTime) {
        s = actsOnAll ? `A late decision. This comparison acts on it anyway.`
                      : `A late decision, ignored. ${held ? `Still holding ${state.grip}.` : "Still open."}`;
      } else if (last && said === "nothing" && last.conf >= 0.6) {
        s = `The decoder sent a grip that doesn’t exist. Ignored.`;
      } else if (!actsOnAll && held && last && said !== state.grip && said !== "open" && said !== "rest" && last.conf >= 0.6) {
        s = `${heldFor} Decoder says ${said} (${sure}%); only “open” lets go.`;
      } else s = held ? `${heldFor} The decoder is ${sure}% sure of ${said}.`
               : `Open for ${since != null ? since.toFixed(1) + " s" : "now"}. Nothing held.`;
    }
    $("say").textContent = s;
  }
  function tally(nowMs) {
    const c = state.counts;
    if (!c.decisions) { $("tally").textContent = "No decisions yet."; return; }
    let s = `${nf.format(c.decisions)} ${c.decisions === 1 ? "decision" : "decisions"} so far, ${c.late ? nf.format(c.late) + " too late" : "none late"}`;
    if (c.quiet) s += `, held on its own ${nf.format(c.quiet)} ${c.quiet === 1 ? "time" : "times"}`;
    const r = nowMs != null && !state.live ? restartsBy(nowMs) : 0;
    if (r) s += `, decoder restarted ${nf.format(r)} ${r === 1 ? "time" : "times"}`;
    $("tally").textContent = s + ".";
  }

  function decision(d, nowMs) {
    const prev = state.history[state.history.length - 1];
    if (prev && d.t - prev.t > 2.5 * STEP_MS) {
      state.counts.quiet += 1;
      state.backAfter = d.t - prev.t;
      state.backAt = nowMs;
      state.backFrom = prev.grip;
      state.backCause = causeIn(prev.t, d.t);
    }
    state.quietSince = null;
    state.history.push(d);
    while (state.history.length && d.t - state.history[0].t > WINDOW_MS + 500) state.history.shift();
    state.counts.decisions += 1;
    if (!d.onTime) state.counts.late += 1;
    showGrip(d.grip, d.t);
  }

  /* ---------------- replay ---------------- */
  const gripOf = (row) => (GRIPS[row[2]] === "rest" ? "open" : (GRIPS[row[2]] || "open"));
  const rowToDecision = (row, prev) => ({ t: row[0], cls: row[3], conf: row[4] / 100, onTime: !!row[5],
                                          grip: gripOf(row), changed: !!prev && gripOf(prev) !== gripOf(row),
                                          effort: effortOf(emgAt(row[0])) });
  async function loadRecording(name) {
    state.data = await (await fetch(`replay/${name}.json`)).json();
    const d = state.data;
    state.idx = 0; state.history = []; state.vt = 0;
    state.counts = { decisions: 0, late: 0, quiet: 0 };
    // the first start is the run's own; later ones are restarts
    state.events = (d.events || []).filter((e) => e.t_stream != null && e.t_wall > 0).sort((a, b) => a.t_stream - b.t_stream);
    // each channel's ceiling: its own 95th percentile across the recording
    state.fixedNorm = true;
    state.norm = Array.from({ length: d.channels }, (_, c) => {
      const v = d.emg.map((r) => r[c]).sort((a, b) => a - b);
      return Math.max(1, v[Math.floor(v.length * 0.95)]);
    });
    const eff = d.emg.map((r) => r.reduce((a, b) => a + b, 0) / r.length).sort((a, b) => a - b);
    state.effortNorm = Math.max(1, eff[Math.floor(eff.length * 0.95)]);
    buildRing(d.channels);
    $("recording-note").textContent = `Playing: ${d.source || d.label}.`;
    $("scrub").max = String(endOf());
    seekTo(0);
  }
  // Jump to a moment in the recording: replay every decision up to it, then stand there.
  function seekTo(t) {
    const rows = state.data.rows;
    t = Math.max(rows[0][0], Math.min(t, endOf()));
    let i = 0;
    while (i < rows.length - 1 && rows[i + 1][0] <= t) i++;
    state.history = [];
    state.counts = { decisions: 0, late: 0, quiet: 0 };
    for (let k = 0; k <= i; k++) {
      const d = rowToDecision(rows[k], rows[k - 1]);
      const prev = state.history[state.history.length - 1];
      if (prev && d.t - prev.t > 2.5 * STEP_MS) state.counts.quiet += 1;
      state.counts.decisions += 1;
      if (!d.onTime) state.counts.late += 1;
      state.history.push(d);
      if (state.history.length > WINDOW_MS / STEP_MS + 20) state.history.shift();
    }
    state.idx = i;
    state.vt = t;
    state.backAfter = null;
    const g = state.history[state.history.length - 1].grip;
    let k = i;
    while (k > 0 && gripOf(rows[k - 1]) === g) k--;
    state.grip = null;
    showGrip(g, rows[k][0]);
    setQuiet();
    drawPads(emgAt(t));
    paintRow(rows[i], t);
  }
  // Quiet: no decision for more than two and a half steps, and more are coming (or the
  // recording still has seconds to run, as when a hung decoder is never restarted).
  function setQuiet() {
    const rows = state.data.rows, lastT = rows[state.idx][0];
    const more = state.idx < rows.length - 1 || endOf() - lastT > 1000;
    state.quietSince = state.vt - lastT > 2.5 * STEP_MS && more ? lastT : null;
  }
  function paintRow(row, now) {
    now = now == null ? row[0] : now;
    const a = askedAt(now);
    const asked = a === 255 ? null : GRIPS[a];
    const hand = gripOf(row);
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
    tally(now);
    $("scrub").value = String(Math.round(now));
  }
  // Replays run on a clock (stream time), not row by row, so a quiet spell, when the
  // decoder sent nothing, plays out at its real length, with the arm still moving.
  function tick(ts) {
    if (state.playing && state.data) {
      const rows = state.data.rows, end = endOf();
      state.vt = Math.min(end, state.vt + (state.last ? ts - state.last : 0) * state.speed);
      while (state.idx < rows.length - 1 && rows[state.idx + 1][0] <= state.vt) {
        state.idx += 1;
        const d = rowToDecision(rows[state.idx], rows[state.idx - 1]);
        decision(d, d.t);
      }
      drawPads(emgAt(state.vt));
      setQuiet();
      paintRow(rows[state.idx], state.vt);
      if (state.vt >= end) setPlaying(false);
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
  // The target says what it is: its machine, and whether the arm is a replayed recording or
  // the sensors, so a QEMU replay never reads as the Pi with a real arm.
  function liveNote(info) {
    const where = `Live on QNX 8.0 (${info.machine || "unknown machine"})`;
    if (info.source === "replay") return `${where}: a recorded amputee's arm (Ninapro DB3), replayed through /dev/emg.`;
    if (info.source === "sensors") return `${where}: ${info.channels} sensors on the forearm.`;
    return `${where}.`;
  }
  function goLive(info) {
    state.live = true;
    $("recording-note").textContent = liveNote(info || {});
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
      if (h && h.calibrating) {
        // rest is shown as the open hand: the words tell the wearer which one it is
        $("grip-name").textContent = h.prompt === "rest" ? "relax" : state.grip;
        $("say").textContent = h.prompt === "rest" ? "Relax your arm. Let it go loose."
          : h.grip === "open" || h.grip === "rest" ? "Open your hand wide and hold it."
          : `Make a ${h.grip} grip with your arm and hold it.`;
      } else {
        if (state.grip) $("grip-name").textContent = state.grip;   // a last "relax" does not stay
        say(now);
      }
      $("asked").textContent = h && h.recalibrate_suggested ? "The fit is drifting. A two-minute calibration will help." : "";
      // The wearer's cue (handd -V): said on screen while the motor on the strap buzzes.
      if (h && h.cues != null) {
        if (state.cues != null && h.cues > state.cues) {
          state.cueAt = now;
          state.cueText = h.holding_alone ? " One buzz tells the wearer." : " Three buzzes ask for a recalibration.";
        }
        state.cues = h.cues;
      }
      if (state.cueAt != null && now - state.cueAt < 2500 && !(h && h.calibrating)) $("say").textContent += state.cueText;
      tally();
    };
  }

  /* ---------------- controls ---------------- */
  $("play").addEventListener("click", () => {
    if (state.data && state.vt >= endOf()) seekTo(0);
    setPlaying(!state.playing);
  });
  $("speed").addEventListener("click", () => {
    state.speed = state.speed === 1 ? 4 : state.speed === 4 ? 0.25 : 1;
    $("speed").textContent = "Speed " + (state.speed === 0.25 ? "¼×" : `${state.speed}×`);
  });
  $("scrub").addEventListener("input", (e) => { setPlaying(false); seekTo(Number(e.target.value)); });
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
    // A static copy (GitHub Pages) never has a target behind it: skip the probe and its 404.
    if (!location.hostname.endsWith(".github.io")) try {
      const probe = await fetch("live", { cache: "no-store" });
      const info = probe.ok ? await probe.json() : null;
      if (info && info.live) { goLive(info); requestAnimationFrame(tick); return; }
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
    if (at) seekTo(at);
    if (q.get("play") === "1") setPlaying(true);
    requestAnimationFrame(tick);
  }
  start();
})();
