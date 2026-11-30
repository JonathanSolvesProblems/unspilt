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

  // Preload every painting so a grip change never waits on the network.
  Object.values(ART).forEach((src) => { const i = new Image(); i.src = src; });

  /* ---------------- state ---------------- */
  const state = {
    mode: "replay", data: null, idx: 0, playing: false, speed: 1, acc: 0, last: 0,
    history: [],                 // decisions in the window: {t, cls, conf, onTime, grip}
    grip: "power", quietSince: null, quietMs: 0, backAfter: null, backAt: 0,
    norm: [], counts: { decisions: 0, late: 0, quiet: 0, starts: 0 },
  };

  /* ---------------- the ring of pads ---------------- */
  const ring = $("ring");
  let pads = [];
  function buildRing(n) {
    ring.querySelectorAll("g.pad, ellipse").forEach((x) => x.remove());
    el("ellipse", { cx: 180, cy: 130, rx: 128, ry: 92, class: "ring-forearm" }, ring);
    pads = [];
    for (let i = 0; i < n; i++) {
      // sensor 1 on top of the forearm, then round it
      const a = -Math.PI / 2 + (i * 2 * Math.PI) / n;
      const x = 180 + 128 * Math.cos(a), y = 130 + 92 * Math.sin(a);
      const g = el("g", { class: "pad", transform: `translate(${x.toFixed(1)} ${y.toFixed(1)})` }, ring);
      // the lead collar, pointing outward
      const ox = Math.cos(a), oy = Math.sin(a);
      LEADS[i % LEADS.length].forEach((c, k) => {
        el("line", { x1: (ox * (22 + k * 6)).toFixed(1), y1: (oy * (22 + k * 6)).toFixed(1),
                     x2: (ox * (27 + k * 6)).toFixed(1), y2: (oy * (27 + k * 6)).toFixed(1),
                     stroke: css(c), "stroke-width": 7, "stroke-linecap": "butt" }, g);
      });
      el("circle", { r: 19, class: "pad-foam" }, g);
      el("circle", { r: 19, class: "pad-rim" }, g);
      for (let d = 0; d < 14; d++) {   // the Red Dot print ring
        const b = (d * 2 * Math.PI) / 14;
        el("circle", { cx: (14 * Math.cos(b)).toFixed(1), cy: (14 * Math.sin(b)).toFixed(1), r: 1.1, class: "pad-print" }, g);
      }
      const load = el("circle", { r: 0, class: "pad-load" }, g);
      const num = el("text", { x: (ox * 44).toFixed(1), y: (oy * 44 + 4).toFixed(1), "text-anchor": "middle", class: "pad-num" }, g);
      num.textContent = String(i + 1);
      pads.push(load);
    }
  }
  function drawPads(uv) {
    for (let i = 0; i < pads.length; i++) {
      const v = uv && uv[i] != null ? uv[i] : 0;
      // normalise per channel to a slowly decaying ceiling, so every muscle uses its pad
      state.norm[i] = Math.max(v, (state.norm[i] || 1) * 0.9995, 1);
      const f = Math.min(1, v / state.norm[i]);
      pads[i].setAttribute("r", (11 * Math.sqrt(f)).toFixed(2));
      pads[i].setAttribute("opacity", (0.18 + 0.7 * f).toFixed(2));
    }
  }

  /* ---------------- the strip ---------------- */
  const stripDec = $("strip-decoder"), stripHand = $("strip-hand");
  function drawStrip(now) {
    stripDec.replaceChildren();
    stripHand.replaceChildren();
    const W = 600, x = (t) => W - ((now - t) / WINDOW_MS) * W;
    const h = state.history.filter((d) => now - d.t <= WINDOW_MS);
    let prev = null;
    for (const d of h) {
      if (prev && d.t - prev.t > 2.5 * STEP_MS) {      // the decoder went quiet here
        const x0 = x(prev.t), x1 = x(d.t);
        el("rect", { x: x0 + 3, y: 6, width: Math.max(0, x1 - x0 - 6), height: 28, rx: 6, class: "quiet-gap" }, stripDec);
        if (x1 - x0 > 70) {
          const lab = el("text", { x: (x0 + x1) / 2, y: 24, "text-anchor": "middle", class: "quiet-label" }, stripDec);
          lab.textContent = `quiet ${Math.round(d.t - prev.t)} ms`;
        }
      }
      const cx = x(d.t), hgt = 6 + 26 * Math.max(0, Math.min(1, d.conf));
      el("line", { x1: cx, x2: cx, y1: 37, y2: 37 - hgt,
                   class: "tick" + (d.cls <= 0 ? " rest" : "") + (d.onTime ? "" : " late") }, stripDec);
      prev = d;
    }
    // the hand: one bar per run of the same grip
    let runStart = 0;
    for (let i = 1; i <= h.length; i++) {
      if (i === h.length || h[i].grip !== h[runStart].grip) {
        const g = h[runStart].grip, x0 = Math.max(0, x(h[runStart].t)), x1 = i === h.length ? W : x(h[i].t);
        el("rect", { x: x0, y: 9, width: Math.max(0, x1 - x0 - 2), height: 22, rx: 11,
                     class: "bar" + (g === "open" ? " open" : "") }, stripHand);
        if (x1 - x0 > 52) {
          const t = el("text", { x: x0 + 12, y: 24.5, class: "bar-label" + (g === "open" ? " on-open" : "") }, stripHand);
          t.textContent = g;
        }
        runStart = i;
      }
    }
  }

  /* ---------------- the narrator ---------------- */
  const painting = $("painting"), level = $("level");
  function showGrip(g) {
    if (g === state.grip) return;
    state.grip = g;
    $("grip-name").textContent = g;
    painting.classList.add("swap");
    painting.src = ART[g] || ART.open;
    painting.alt = ALT[g] || "";
    requestAnimationFrame(() => requestAnimationFrame(() => painting.classList.remove("swap")));
    level.classList.add("moving");
    setTimeout(() => level.classList.remove("moving"), 160);
  }
  function say(nowMs) {
    const held = state.grip !== "open";
    $("ratchet").classList.toggle("off", !held);
    let s;
    if (state.quietSince != null) {
      const q = Math.round(nowMs - state.quietSince);
      s = held ? `Holding on its own. The decoder has been quiet for ${nf.format(q)} ms.`
               : `Staying open. The decoder has been quiet for ${nf.format(q)} ms.`;
    } else if (state.backAfter != null && nowMs - state.backAt < 2500) {
      s = `Decoder back after ${nf.format(Math.round(state.backAfter))} ms. Nothing moved.`;
    } else {
      s = held ? `Holding the ${state.grip} grip.` : "Open, waiting for a grip.";
    }
    $("say-text").textContent = s;
  }
  function setCounts() {
    const c = state.counts, f = (v) => (v ? nf.format(v) : "none yet");
    $("c-decisions").textContent = f(c.decisions);
    $("c-late").textContent = f(c.late);
    $("c-quiet").textContent = c.quiet ? `${nf.format(c.quiet)}×` : "none yet";
    $("c-starts").textContent = c.starts ? `${nf.format(c.starts)}×` : "none yet";
  }

  /* one decision arrives (from a recording or live) */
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
    showGrip(d.grip);
  }

  /* ---------------- replay ---------------- */
  async function loadRecording(name) {
    const r = await fetch(`replay/${name}.json`);
    state.data = await r.json();
    state.idx = 0; state.history = []; state.norm = []; state.acc = 0;
    state.counts = { decisions: 0, late: 0, quiet: 0, starts: (state.data.events || []).filter((e) => e.kind === "decoder_start").length };
    buildRing(state.data.channels);
    $("source").textContent = state.data.source || state.data.label || "Replay";
    $("scrub").max = String(state.data.rows.length - 1);
    $("scrub").value = "0";
    stepTo(0);
  }
  function rowToDecision(row) {
    const [tStream, , grip, cls, confPct, onTime] = row;
    return { t: tStream, cls, conf: confPct / 100, onTime: !!onTime, grip: GRIPS[grip] || "open" };
  }
  function stepTo(i) {
    const rows = state.data.rows;
    if (!rows.length) return;
    // rebuild the window up to row i so scrubbing shows a true history
    state.history = [];
    const start = Math.max(0, i - Math.ceil(WINDOW_MS / STEP_MS) - 5);
    for (let k = start; k <= i; k++) state.history.push(rowToDecision(rows[k]));
    state.counts.decisions = i + 1;
    state.counts.late = rows.slice(0, i + 1).reduce((a, r) => a + (r[5] ? 0 : 1), 0);
    state.idx = i;
    const row = rows[i];
    showGrip(GRIPS[row[2]] || "open");
    drawPads(row[7]);
    paintRow(row);
  }
  function paintRow(row) {
    const asked = row[6];
    const askedName = asked === 255 ? null : GRIPS[asked];
    $("asked").textContent = askedName && askedName !== "rest"
      ? `Asked for ${askedName}.` + (GRIPS[row[2]] === askedName ? " The hand is in it." : "")
      : "Asked to relax.";
    drawStrip(row[0]);
    say(row[0]);
    setCounts();
    $("scrub").value = String(state.idx);
  }
  function tick(ts) {
    if (state.playing && state.data) {
      const dt = state.last ? ts - state.last : 0;
      state.acc += dt * state.speed;
      const rows = state.data.rows;
      while (state.acc >= STEP_MS && state.idx < rows.length - 1) {
        state.acc -= STEP_MS;
        state.idx += 1;
        const row = rows[state.idx];
        const d = rowToDecision(row);
        decision(d, d.t);
        drawPads(row[7]);
      }
      if (state.idx < rows.length) paintRow(rows[state.idx]);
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
    state.mode = "live";
    $("source").textContent = "Live · Raspberry Pi 4 · QNX 8.0";
    ["play", "speed"].forEach((id) => ($(id).hidden = true));
    $("scrub").hidden = true;
    $("recording").closest(".pick").hidden = true;
    let lastEnd = null, n = 0;
    const es = new EventSource("events");
    es.onmessage = (m) => {
      const msg = JSON.parse(m.data), h = msg.hand, now = msg.t;
      if (!pads.length) buildRing(msg.emg_uv.length);
      drawPads(msg.emg_uv);
      if (h) {
        state.counts.starts = h.decoder_starts;
        if (h.last_end_sample !== lastEnd) {
          lastEnd = h.last_end_sample;
          decision({ t: now, cls: GRIPS.indexOf(h.last_cls), conf: h.last_conf, onTime: true, grip: h.grip }, now);
          state.counts.decisions = h.decisions; state.counts.late = h.late;
        }
        if (h.holding_alone && state.quietSince == null) state.quietSince = now - h.ms_since_decision;
        if (!h.holding_alone && h.ms_since_decision < 100) state.quietSince = null;
        if (h.calibrating) {
          $("say-text").textContent = `Make a ${h.grip} grip with your arm and hold it.`;
        }
        showGrip(h.grip === "rest" ? "open" : h.grip);
      }
      drawStrip(now);
      if (!h || !h.calibrating) say(now);
      setCounts();
      n++;
    };
  }

  /* ---------------- controls ---------------- */
  $("play").addEventListener("click", () => {
    if (state.data && state.idx >= state.data.rows.length - 1) stepTo(0);
    setPlaying(!state.playing);
  });
  $("speed").addEventListener("click", () => {
    state.speed = state.speed === 1 ? 4 : state.speed === 4 ? 0.25 : 1;
    $("speed").textContent = state.speed === 0.25 ? "¼×" : `${state.speed}×`;
  });
  $("scrub").addEventListener("input", (e) => { setPlaying(false); stepTo(Number(e.target.value)); });
  $("recording").addEventListener("change", (e) => { setPlaying(false); loadRecording(e.target.value); });
  $("theme").addEventListener("click", () => {
    const root = document.documentElement;
    const dark = root.dataset.theme ? root.dataset.theme === "dark" : matchMedia("(prefers-color-scheme: dark)").matches;
    root.dataset.theme = dark ? "light" : "dark";
    try { localStorage.setItem("unspilt-theme", root.dataset.theme); } catch (_) { /* private mode */ }
    if (state.data) buildRing(state.data.channels); else if (pads.length) buildRing(pads.length);
  });
  try { const t = localStorage.getItem("unspilt-theme"); if (t) document.documentElement.dataset.theme = t; } catch (_) { /* ignore */ }

  /* ---------------- start ---------------- */
  async function start() {
    // On the target, /events exists and the view follows the live hand.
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
    const want = new URLSearchParams(location.search).get("r") || idx.recordings[0].file;
    sel.value = want;
    await loadRecording(want);
    const at = Number(new URLSearchParams(location.search).get("t") || 0);
    if (at) stepTo(Math.min(state.data.rows.length - 1, Math.round(at / STEP_MS)));
    requestAnimationFrame(tick);
  }
  start();
})();
