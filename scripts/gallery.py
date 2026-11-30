"""The submission gallery: 3:2 slides (1500 x 1000) in the demo's story order, one caption
each (140 characters at most), rendered from the results files and from the web view, so a
changed number re-renders every slide and caption.

    python scripts/gallery.py        -> build/gallery/N-name.png and build/gallery/captions.md

Slides from results and replays exist now. The real hand holding a full cup, the fitting,
and the kill on the Pi come after the hardware (the promise slide uses the painting until
then). Each slide: the wordmark, one tracked source line naming where the data comes from,
a headline, the result or a capture, and the file it came from.

The caption's length is checked here and printed to the terminal only; captions.md holds
the captions and nothing else, one fenced block per image.
"""
from __future__ import annotations

import functools
import html
import http.server
import json
import re
import socketserver
import threading
from pathlib import Path

from PIL import Image
from playwright.sync_api import sync_playwright

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "build" / "gallery"
W, H = 1500, 1000


# ------------------------------------------------------------------ the numbers
def numbers() -> dict:
    r = json.loads((ROOT / "results" / "qnx" / "report.json").read_text())
    f, raw, nw = r["faults_totals"], r["raw_totals"], r["nowatchdog_totals"]
    fs = r["faults_summary"]
    check = (ROOT / "results" / "qnx-secpol-secure" / "secpol-check.txt").read_text()
    enforced = (ROOT / "config" / "secpol" / "qemu-enforced.secpol").read_text().splitlines()
    pick = lambda tag: next(l for l in enforced if l.startswith(f"#   {tag}:")).split(":", 1)[1].strip()
    line = lambda who: next(l for l in check.splitlines() if l.startswith(who))
    return {
        "attempts": f["attempts"], "held": f["held_through_rest"], "let_go": f["let_go_during_attempt"],
        "first": f["reached_first_try"], "raw_held": raw["held_through_rest"],
        "raw_let_go": raw["let_go_during_attempt"], "raw_first": raw["reached_first_try"],
        "nw_first": nw["reached_first_try"], "decisions": f["decisions"], "nw_decisions": nw["decisions"],
        "subjects": f["subjects"],
        "planted": sum(v["planted"] for v in fs.values()), "held_f": sum(v["held"] for v in fs.values()),
        "faults": fs,
        "handd_line": re.sub(r" \(pid \d+\)", "", line("handd_t")),
        "decoder_line": re.sub(r" \(pid \d+\)", "", line("decoder_t")),
        "recorded": pick("recorded"), "enforced": pick("enforced"),
    }


# ------------------------------------------------------------------ the page around each slide
WORDMARK = re.search(r'<svg[^>]*class="wordmark".*?</svg>', (ROOT / "web" / "index.html").read_text(), re.S).group(0)

STYLE = """
html, body { margin: 0; width: 1500px; height: 1000px; overflow: hidden; background: var(--paper); }
body { color: var(--ink); font-family: var(--font-ui); }
.top { position: absolute; left: 72px; right: 72px; top: 52px; display: flex; align-items: center; gap: 28px; }
.wordmark { width: 150px; height: auto; display: block; color: var(--ink); }
.wordmark .wm-level { fill: var(--plum); }
.src { font-size: 15px; letter-spacing: 0.14em; text-transform: uppercase; color: var(--ink-2); }
h1 { position: absolute; left: 72px; right: 72px; top: 118px; margin: 0; font-family: var(--font-display);
     font-weight: 650; font-size: 58px; line-height: 1.06; letter-spacing: -0.012em; text-wrap: balance;
     font-variant-numeric: lining-nums; hyphens: manual; }
.from { position: absolute; left: 72px; bottom: 40px; font-size: 16px; color: var(--ink-2); }
.num { font-variant-numeric: tabular-nums lining-nums; }
.unit { font-size: 0.6em; margin-left: 0.15em; color: var(--ink-2); }
.cap { position: absolute; left: 72px; top: 262px; border-radius: 14px; overflow: hidden;
       box-shadow: 0 1px 0 var(--rule), 0 18px 40px -24px rgba(34, 29, 25, 0.45); }
.cap img { display: block; }
"""


def page(src_line: str, title: str, body: str, from_file: str, extra_css: str = "") -> str:
    return f"""<!doctype html><html lang="en"><head><meta charset="utf-8">
<link rel="stylesheet" href="/web/brand.css"><style>{STYLE}{extra_css}</style></head><body>
<div class="top">{WORDMARK}<span class="src">{html.escape(src_line)}</span></div>
<h1>{html.escape(title)}</h1>
{body}
<p class="from">{html.escape(from_file)}</p>
</body></html>"""


# ------------------------------------------------------------------ the slides, in story order
def slides(n: dict) -> list[tuple[str, str, str]]:
    """(name, html, caption)"""
    s = []

    # 1. the promise (provisional: the painting until the real hand is photographed)
    s.append(("1-promise", page(
        "Myoelectric hand controller on QNX 8.0",
        "A prosthetic hand that picks the grip you meant and never lets go on its own",
        f"""<div class="band"></div><div class="level"></div>
        <img class="paint" src="/web/art/power.webp" alt="">
        <p class="lede">Tested on recordings of {n['subjects']} transradial amputees, replayed in real time on QNX.
        The decoder is allowed to fail. The hand is not.</p>""",
        "Painting until the hand is photographed on the Pi",
        """.band { position: absolute; left: 0; right: 0; top: 430px; height: 400px; background: var(--paper-lift); }
           .level { position: absolute; left: 0; right: 0; top: 560px; height: 3px; background: var(--plum); }
           .paint { position: absolute; right: 40px; top: 300px; width: 640px; height: 640px; object-fit: contain; }
           .lede { position: absolute; left: 72px; top: 610px; width: 640px; margin: 0; font-size: 30px; line-height: 1.3; color: var(--on-table-ink); }"""),
        "Unspilt: a myoelectric hand controller on QNX 8.0 that picks the grip you meant and never lets go on its own."))

    # 2. a crash in the replay (capture from the web view)
    s.append(("2-crash", page(
        "Ninapro DB3 amputee 1 · replayed on QNX 8.0",
        "The decoder crashes and the hand keeps holding",
        '<div class="cap"><img src="/build/gallery/cap/crash.png" width="1356"></div>',
        "web view replaying results/qnx/s1-faults.csv",
        ".cap { top: 214px; }"),
        "Replay on QNX: the grip decoder crashes, the hand holds point on its own, and SLM starts a new decoder."))

    # 3. the headline
    s.append(("3-headline", page(
        f"Ninapro DB3 · {n['subjects']} amputees · {n['planted']} planted failures · QNX 8.0",
        f"{n['held']} of {n['attempts']} grips held to the end",
        f"""<div class="cols">
          <div class="col"><p class="who">Unspilt</p><p class="big plum num">{n['held']}</p>
            <p class="row num">let go during a grip <b>{n['let_go']}</b></p>
            <p class="row num">right grip on the first try <b>{n['first']}</b></p></div>
          <div class="col"><p class="who">Acting on every decoder output</p><p class="big num">{n['raw_held']}</p>
            <p class="row num">let go during a grip <b>{n['raw_let_go']}</b></p>
            <p class="row num">right grip on the first try <b>{n['raw_first']}</b></p></div>
        </div>
        <p class="note">Held from the grip to the end of the rest after it, out of {n['attempts']} held-out attempts,
        with the same {n['planted']} decoder failures planted in both runs.</p>""",
        "results/qnx/report.json",
        """.cols { position: absolute; left: 72px; right: 72px; top: 290px; display: grid; grid-template-columns: 1fr 1fr; gap: 72px; }
           .who { margin: 0 0 4px; font-size: 26px; color: var(--ink-2); }
           .big { margin: 0; font-family: var(--font-display); font-weight: 700; font-size: 220px; line-height: 0.95;
                  font-variant-numeric: lining-nums; }
           .plum { color: var(--plum); }
           .row { margin: 14px 0 0; font-size: 26px; border-top: 1px solid var(--rule); padding-top: 12px;
                  display: flex; justify-content: space-between; max-width: 560px; }
           .note { position: absolute; left: 72px; bottom: 96px; width: 1100px; margin: 0; font-size: 22px; color: var(--ink-2); }"""),
        f"{n['held']} of {n['attempts']} grips held to the end through {n['planted']} planted decoder failures, "
        f"against {n['raw_held']} when the hand acts on every output."))

    # 4. the failures, one row per kind
    fs = n["faults"]
    def ms(v):
        return "" if v is None else (f'{v / 1000:.2f}<span class="unit">s</span>' if v >= 1000 else f'{v:.0f}<span class="unit">ms</span>')
    rows = [
        ("crash", "the decoder dies; SLM starts a new one", fs["crash"]),
        ("hang", "the hand controller kills it; SLM restarts it", fs["hang"]),
        ("garbage", "20 random grips at full confidence", fs["garbage"]),
        ("late", "10 decisions 200 ms late, all ignored", fs["late"]),
    ]
    trs = "".join(
        f'<tr><td class="k">{k}</td><td class="d">{html.escape(d)}</td><td class="num h">{v["held"]} of {v["planted"]}</td>'
        f'<td class="num a">{ms(v["median_alone_ms"])}</td></tr>' for k, d, v in rows)
    s.append(("4-failures", page(
        "Pre-registered fault plan · Ninapro DB3 · QNX 8.0",
        f"{n['planted']} failures planted before the first run and the grip held through all of them",
        f"""<table><thead><tr><th>failure</th><th></th><th>grip held</th><th>hand alone, median</th></tr></thead>
        <tbody>{trs}</tbody></table>""",
        "faults/expected.json · results/qnx/report.json",
        """table { position: absolute; left: 72px; right: 72px; top: 330px; border-collapse: collapse; font-size: 30px; }
           th { text-align: left; font-weight: 500; font-size: 19px; color: var(--ink-2); padding: 0 0 14px; }
           td { padding: 26px 0; border-top: 1px solid var(--rule); vertical-align: baseline; }
           .k { font-family: var(--font-display); font-weight: 700; font-size: 40px; width: 200px; }
           .d { color: var(--ink-2); font-size: 25px; padding-right: 40px; }
           .h { width: 180px; white-space: nowrap; } .a { width: 240px; text-align: right; white-space: nowrap; }"""),
        f"{n['planted']} failures planted before the first run: crashes, hangs, random grips, late decisions. "
        f"The grip held through all {n['held_f']}."))

    # 5. the refusal
    s.append(("5-refusal", page(
        "QNX security policy · enforced (--secpol=secure) · QEMU",
        "The decoder cannot reach the motors",
        f"""<div class="panel">
          <p class="ok">{html.escape(n['handd_line'])}</p>
          <p class="no">{html.escape(n['decoder_line'])}</p>
        </div>
        <div class="why"><p class="lab">The policy is the one secpolgenerate recorded while Unspilt ran, with one grant removed</p>
          <p class="ln num">recorded&nbsp; decoder_t {html.escape(n['recorded'])}</p>
          <p class="ln num">enforced&nbsp; decoder_t {html.escape(n['enforced'])}</p>
          <p class="lab small">QEMU has no I2C hardware, so a stand-in driver serves /dev/i2c1 as i2c_t.</p></div>""",
        "results/qnx-secpol-secure/secpol-check.txt · config/secpol/",
        """.panel { position: absolute; left: 72px; right: 72px; top: 300px; background: var(--chalk); border-radius: 16px; padding: 30px 40px; }
           .panel p { margin: 10px 0; font-size: 34px; }
           .no { font-weight: 650; }
           .why { position: absolute; left: 72px; right: 72px; top: 560px; }
           .lab { margin: 0 0 18px; font-size: 24px; color: var(--ink-2); }
           .ln { margin: 8px 0; font-size: 26px; }
           .small { margin-top: 34px; font-size: 19px; }"""),
        "QNX security policy, enforced: the decoder's process type is refused the servo board's bus (EPERM). The hand controller's opens it."))

    # 6. the watchdog off (capture plus the number it costs)
    s.append(("6-watchdog-off", page(
        "Ablation · Ninapro DB3 · QNX 8.0",
        "Without the watchdog one hang freezes the decoder for good",
        f"""<div class="cap small"><img src="/build/gallery/cap/nowatchdog.png" width="900"></div>
        <div class="side"><p class="lab">right grip on the first try</p>
          <p class="pair num"><span class="was">{n['first']}</span><span class="to">{n['nw_first']}</span></p>
          <p class="lab">decisions made</p>
          <p class="pair2 num">{n['decisions']:,} <span class="arrow">to</span> {n['nw_decisions']:,}</p>
          <p class="lab small">Same {n['planted']} planted failures, watchdog off: the first hang is never killed, so SLM never restarts the decoder.</p></div>""",
        "results/qnx/report.json · web view replaying results/qnx/s1-nowatchdog.csv",
        """.cap.small { top: 282px; }
           .side { position: absolute; left: 1010px; right: 60px; top: 290px; }
           .lab { margin: 0; font-size: 22px; color: var(--ink-2); }
           .pair { margin: 6px 0 36px; font-family: var(--font-display); font-weight: 700; font-size: 110px; line-height: 1; }
           .pair .was { margin-right: 28px; } .pair .to::before { content: "to "; font-size: 0.3em; font-weight: 500; color: var(--ink-2); margin-right: 14px; }
           .pair2 { margin: 6px 0 36px; font-size: 40px; font-weight: 600; }
           .arrow { font-size: 0.55em; font-weight: 500; color: var(--ink-2); }
           .small { margin-top: 10px; font-size: 19px; line-height: 1.4; }"""),
        f"With the watchdog off, one hang freezes the decoder for good: right grips on the first try fall from {n['first']} to {n['nw_first']}."))
    return s


# ------------------------------------------------------------------ render
class Quiet(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *a):
        pass


def main() -> None:
    n = numbers()
    s = slides(n)
    for name, _, cap in s:
        assert len(cap) <= 140, f"{name}: caption is {len(cap)} characters, the limit is 140"
    assert len(s) <= 8
    (OUT / "cap").mkdir(parents=True, exist_ok=True)
    (OUT / "html").mkdir(parents=True, exist_ok=True)
    for name, page_html, _ in s:
        (OUT / "html" / f"{name}.html").write_text(page_html, encoding="utf-8")

    handler = functools.partial(Quiet, directory=str(ROOT))
    with socketserver.TCPServer(("127.0.0.1", 0), handler) as srv:
        port = srv.server_address[1]
        threading.Thread(target=srv.serve_forever, daemon=True).start()
        base = f"http://127.0.0.1:{port}"
        with sync_playwright() as p:
            b = p.chromium.launch()
            # captures from the web view: the view below its own header, at the moment named
            view = b.new_page(viewport={"width": 1280, "height": 800})
            for cap, rec, t, clip in (("crash", "s1-faults", 21600, (0, 108, 1280, 640)),
                                      ("nowatchdog", "s1-nowatchdog", 45000, (0, 108, 1280, 640))):
                view.goto(f"{base}/web/index.html?r={rec}&t={t}")
                view.wait_for_function("document.getElementById('tally').textContent !== 'No decisions yet.'")
                view.evaluate("document.fonts.ready")
                view.wait_for_timeout(500)
                x, y, w, h = clip
                view.screenshot(path=str(OUT / "cap" / f"{cap}.png"), clip={"x": x, "y": y, "width": w, "height": h})
            pg = b.new_page(viewport={"width": W, "height": H})
            for name, _, _ in s:
                pg.goto(f"{base}/build/gallery/html/{name}.html")
                pg.evaluate("document.fonts.ready")
                pg.wait_for_timeout(300)
                pg.screenshot(path=str(OUT / f"{name}.png"))
            b.close()
        srv.shutdown()

    lines = ["# Image gallery, upload in this order", "", "One caption per image. Copy the block contents only.", ""]
    for name, _, cap in s:
        lines += [f"## {name}.png", "", "```", cap, "```", ""]
    (OUT / "captions.md").write_text("\n".join(lines), encoding="utf-8")

    for name, _, cap in s:
        f = OUT / f"{name}.png"
        im = Image.open(f)
        ok = "ok " if abs(im.width / im.height - 1.5) < 0.01 and f.stat().st_size < 5_000_000 else "BAD"
        print(f"  {ok} {f.name:<22} {im.width}x{im.height}  {f.stat().st_size // 1024:>4} KB   caption {len(cap):>3}/140")
    print(f"\n{len(s)} images + captions.md in {OUT.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
