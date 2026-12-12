"""The submission gallery: 3:2 slides (1500 x 1000) in the demo's story order, one caption
each (140 characters at most), rendered from the results files, the photos of the real hand
and captures of the product, so a changed number or a new photo re-renders every slide.

    python scripts/gallery.py [--results results/qnx] [--pi results/pi] [--out broll/preview]
                              [--skip 13-live-arm] [--only 07-headline]

Writes NN-name.png, thumbnail.png, captions.md, contact.jpg and TO-SWAP.md into the output
folder. Each slide: the wordmark, one tracked line naming where the data comes from, a
headline, the photo, capture or result, and the file it came from.

Inputs:
  results/*/report.json        every number on a slide (host/score_qnx.py writes it). Both the
                               older layout and the counts-only one are read. No slide states
                               a restart time or a latency: those would time QNX itself.
  assets/hand/*.jpg            photos of the real hand. A slide that is waiting for a photo
                               takes a stand-in and is listed in TO-SWAP.md; drop the photo
                               in under the name given there and run this again.
  broll/pi-screen/*.mp4        the Pi's own screen, recorded by scripts/screen_rec.py
  web/                         the web view, captured here while it replays a QNX run

The caption's length is checked here and printed to the terminal only; captions.md holds
the captions and nothing else, one fenced block per image.
"""
from __future__ import annotations

import argparse
import functools
import html
import http.server
import json
import re
import socketserver
import subprocess
import threading
from pathlib import Path

from PIL import Image
from playwright.sync_api import sync_playwright

ROOT = Path(__file__).resolve().parent.parent
W, H = 1500, 1000

TAGLINE = "A prosthetic hand that keeps its grip when its own software fails"
LONG_LINE = ("Unspilt: a myoelectric hand controller on QNX 8.0 that keeps its grip when its "
             "own grip decoder crashes, hangs or talks nonsense.")

ap = argparse.ArgumentParser()
ap.add_argument("--results", default="results/qnx", help="the QEMU runs (report.json)")
ap.add_argument("--pi", default="results/pi", help="the Raspberry Pi runs (report.json)")
ap.add_argument("--out", default="broll/preview")
ap.add_argument("--skip", action="append", default=[], help="leave a slide out, by name")
ap.add_argument("--only", action="append", default=[], help="render only these slides, by name")
ARGS = ap.parse_args()
RES = (ROOT / ARGS.results).resolve()
PI = (ROOT / ARGS.pi).resolve()
OUT = (ROOT / ARGS.out).resolve()
RES_REL = RES.relative_to(ROOT).as_posix()
OUT_URL = "/" + OUT.relative_to(ROOT).as_posix()

SWAPS: list[tuple[str, str, str, str]] = []   # (slide, wanted file, stand-in, what the photo should show)


def photo(slide: str, wanted: str, stand_in: str, shows: str) -> str:
    """The photo a slide wants if it has been taken, or else its stand-in (noted for TO-SWAP.md)."""
    if (ROOT / wanted).exists():
        return "/" + wanted
    SWAPS.append((slide, wanted, stand_in, shows))
    return "/" + stand_in


def still(video: str, t: float, name: str) -> str:
    """One frame of a recording, as a PNG under the output folder."""
    src = ROOT / video
    if not src.exists():
        raise SystemExit(f"{video} is missing: record it with scripts/screen_rec.py (see its docstring)")
    dst = OUT / "cap" / f"{name}.png"
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-ss", str(t), "-i", str(src), "-frames:v", "1", str(dst)],
                   check=True)
    return f"{OUT_URL}/cap/{name}.png"


# ------------------------------------------------------------------ the numbers
def held_planted(summary: dict) -> tuple[int, int]:
    return sum(v["held"] for v in summary.values()), sum(v["planted"] for v in summary.values())


def held_closed(report: dict, mode: str, open_hand: bool = False) -> tuple[int, int]:
    """Held and planted, counting only the failures planted while the hand held a grip
    (or, with open_hand, only those planted while it was open: the fault's grip is 1)."""
    fl = [f for s in report[mode].values() for f in s.get("faults", []) if (f["grip"] == 1) == open_hand]
    return sum(f["held"] for f in fl), len(fl)


def numbers() -> dict:
    r = json.loads((RES / "report.json").read_text())
    f, raw, nw = r["faults_totals"], r["raw_totals"], r["nowatchdog_totals"]
    fs = r["faults_summary"]
    check = (ROOT / "results" / "qnx-secpol-secure" / "secpol-check.txt").read_text()
    enforced = (ROOT / "config" / "secpol" / "qemu-enforced.secpol").read_text().splitlines()
    pick = lambda tag: next(l for l in enforced if l.startswith(f"#   {tag}:")).split(":", 1)[1].strip()
    line = lambda who: next(l for l in check.splitlines() if l.startswith(who))
    per = []
    for sid in sorted(r["faults"], key=lambda s: int(s[1:])):
        m, w = r["faults"][sid]["metrics"], r["raw"][sid]["metrics"]
        per.append({"sid": sid, "attempts": m["attempts"], "held": m["held_through_rest"],
                    "raw_held": w["held_through_rest"], "reached": m["reached"],
                    "moved": m["moved_on_its_own_in_rest"], "let_go": m["let_go_during_attempt"],
                    "raw_let_go": w["let_go_during_attempt"], "raw_moved": w["moved_on_its_own_in_rest"]})
    held_f, planted = held_planted(fs)
    n = {
        "per": per,
        "attempts": f["attempts"], "held": f["held_through_rest"], "let_go": f["let_go_during_attempt"],
        "first": f["reached_first_try"], "moved": f["moved_on_its_own_in_rest"],
        "raw_held": raw["held_through_rest"], "raw_let_go": raw["let_go_during_attempt"],
        "raw_first": raw["reached_first_try"], "raw_moved": raw["moved_on_its_own_in_rest"],
        "raw_decisions": raw["decisions"],
        "nw_held": nw["held_through_rest"], "nw_let_go": nw["let_go_during_attempt"],
        "nw_first": nw["reached_first_try"], "nw_decisions": nw["decisions"],
        "decisions": f["decisions"], "subjects": f["subjects"],
        "clean_decisions": r["clean_totals"]["decisions"],
        "clean_identical": r["clean_totals"].get("identical_to_reference"),
        "planted": planted, "held_f": held_f, "faults": fs,
        "raw_held_f": held_planted(r["raw_summary"])[0],
        "nw_held_f": held_planted(r["nowatchdog_summary"])[0],
        "closed_held": held_closed(r, "faults")[0], "closed_planted": held_closed(r, "faults")[1],
        "nw_closed_held": held_closed(r, "nowatchdog")[0], "raw_closed_held": held_closed(r, "raw")[0],
        "open_held": held_closed(r, "faults", True)[0], "open_planted": held_closed(r, "faults", True)[1],
        "handd_line": re.sub(r" \(pid \d+\)", "", line("handd_t")),
        "decoder_line": re.sub(r" \(pid \d+\)", "", line("decoder_t")),
        "recorded": pick("recorded"), "enforced": pick("enforced"),
    }
    # The same runs on the Raspberry Pi 4, when they are there: stated only as far as they agree.
    n["pi"] = None
    if (PI / "report.json").exists():
        p = json.loads((PI / "report.json").read_text())
        if "faults_summary" in p:
            ph, pp = held_planted(p["faults_summary"])
            outputs = {json.loads(s.read_text()).get("output") for s in PI.glob("s*-faults.status.json")}
            keys = ("held_through_rest", "let_go_during_attempt", "reached_first_try", "moved_on_its_own_in_rest")
            n["pi"] = {"held_f": ph, "planted": pp, "same_grips": all(p["faults_totals"][k] == f[k] for k in keys),
                       "closed_held": held_closed(p, "faults")[0], "closed_planted": held_closed(p, "faults")[1],
                       "real_board": outputs == {"pca9685"}, "by_kind": p["faults_summary"]}
    # An earlier QEMU run of the same plan on Dec 12, kept in the repo with its one miss.
    n["earlier_miss"] = 0
    early = ROOT / "results" / "qnx-dec12-first" / "report.json"
    if early.exists():
        e = json.loads(early.read_text())
        oh, op = held_closed(e, "faults", True)
        ch, cp = held_closed(e, "faults")
        assert ch == cp, "the earlier run let go of a held grip, and slide 09 would hide it"
        n["earlier_miss"] = op - oh
    # The hand controller's own settings, from the file SLM starts it with.
    slm = (ROOT / "config" / "slm-live.xml").read_text()
    n["prio"] = dict(re.findall(r'component name="unspilt_(\w+)">.*?<SLM:priority>(\d+)[fr]</SLM:priority>', slm, re.S))
    args = re.search(r"<SLM:command>[^<]*handd</SLM:command>\s*<SLM:args>([^<]*)</SLM:args>", slm).group(1)
    n["deadline_ms"], n["watchdog_ms"], n["kill_ms"] = (int(re.search(rf"-{k} (\d+)", args).group(1)) for k in "DWK")
    return n


# ------------------------------------------------------------------ the page around each slide
WORDMARK = re.search(r'<svg[^>]*class="wordmark".*?</svg>', (ROOT / "web" / "index.html").read_text(encoding="utf-8"),
                     re.S).group(0)

STYLE = """
html, body { margin: 0; width: 1500px; height: 1000px; overflow: hidden; background: var(--paper); }
body { color: var(--ink); font-family: var(--font-ui); }
.top { position: absolute; left: 72px; right: 72px; top: 52px; display: flex; align-items: center; gap: 28px; }
.wordmark { width: 150px; height: auto; display: block; color: var(--ink); flex: none; }
.wordmark .wm-level { fill: var(--plum); }
.src { font-size: 15px; letter-spacing: 0.14em; text-transform: uppercase; color: var(--ink-2); }
h1 { position: absolute; left: 72px; right: 72px; top: 118px; margin: 0; font-family: var(--font-display);
     font-weight: 650; font-size: 58px; line-height: 1.06; letter-spacing: -0.012em; text-wrap: balance;
     font-variant-numeric: lining-nums; hyphens: manual; }
.from { position: absolute; left: 72px; right: 72px; bottom: 36px; margin: 0; font-size: 16px; color: var(--ink-2); }
.num { font-variant-numeric: tabular-nums lining-nums; }
.cap { position: absolute; left: 72px; top: 262px; border-radius: 14px; overflow: hidden;
       box-shadow: 0 1px 0 var(--rule), 0 18px 40px -24px rgba(34, 29, 25, 0.45); }
.cap img { display: block; }
.shot { position: absolute; object-fit: cover; border-radius: 14px; }
.steps { position: absolute; left: 72px; right: 72px; display: grid; grid-template-columns: repeat(3, 1fr); gap: 40px; }
.steps p { margin: 0; font-size: 22px; line-height: 1.36; padding-top: 14px; border-top: 2px solid var(--ink); }
.steps b { font-family: var(--font-display); font-weight: 700; }
"""


def page(src_line: str, title: str, body: str, from_file: str, extra_css: str = "") -> str:
    return f"""<!doctype html><html lang="en"><head><meta charset="utf-8">
<link rel="stylesheet" href="/web/brand.css"><style>{STYLE}{extra_css}</style></head><body>
<div class="top">{WORDMARK}<span class="src">{html.escape(src_line)}</span></div>
<h1>{html.escape(title)}</h1>
{body}
<p class="from">{html.escape(from_file)}</p>
</body></html>"""


def where_to_look() -> list[tuple[str, str, str]]:
    """(file, function, what it does), each checked against the source so a rename fails here."""
    rows = [
        ("src/emgd/emgd.c", "on_tick", "the 1 ms timer pulse: reads the sensors into /dev/emg"),
        ("src/emgd/emgd.c", "io_notify", "resource manager: each reader's own position, poll() works"),
        ("src/decoder/decoder.c", "MsgSend", "each grip decision to handd, as a native QNX message"),
        ("src/handd/handd.c", "MsgReceive", "the control loop, the watchdog pulse, the kill of a hung decoder"),
        ("src/common/decision_gate.c", "gate_check", "the deadline: late, stale or malformed decisions move nothing"),
        ("src/common/grip_controller.c", "grip_ctrl_step", "the grip rules: what closes the hand, and that only \"open\" lets go"),
        ("src/handd/hand_output.c", "hand_out_set_grip", "the servo positions, to the PCA9685 over I2C"),
        ("src/handd/cue.c", "cue_thread", "one buzz when the hand starts holding on its own"),
        ("src/handd/status.c", "status_thread", "/dev/hand, and the slog2 record of every silence and restart"),
        ("src/screen/unspilt_screen.c", "screen_post_window", "the Pi's own screen: a native QNX Screen window"),
    ]
    for path, fn, _ in rows:
        text = (ROOT / path).read_text(encoding="utf-8")
        assert re.search(rf"\b{fn}\s*\(", text), f"{fn}() is no longer in {path}: update where_to_look()"
    return rows


# ------------------------------------------------------------------ the slides, in story order
def slides(n: dict) -> list[tuple[str, str, str]]:
    """(name, html, caption)"""
    s = []
    fs = n["faults"]

    # 01. the promise, on the real hand
    hero = photo("01-promise", "assets/hand/hero-cup.jpg", "assets/hand/replay-closed.jpg",
                 "the real hand holding the full cup, upright (portrait works best: it is cropped to 740 x 1000)")
    s.append(("01-promise", page(
        "Myoelectric hand controller · QNX 8.0 · Raspberry Pi 4",
        TAGLINE,
        f"""<img class="photo" src="{hero}" alt="">
        <p class="lede">If the program that reads the muscles crashes, hangs or talks nonsense, the hand keeps the grip it has.</p>
        <p class="lede two">On QNX 8.0, with recordings of all {n['subjects']} amputees in Ninapro DB3, no grip it
        held let go in any of <b class="num">{n['closed_planted']}</b> planted decoder failures.</p>""",
        "The real hand on a Raspberry Pi 4 · " + hero.lstrip("/"),
        """.top { right: 790px; } h1 { right: 790px; }
           .photo { position: absolute; right: 0; top: 0; width: 740px; height: 1000px; object-fit: cover; }
           .lede { position: absolute; left: 72px; top: 440px; width: 610px; margin: 0; font-size: 30px; line-height: 1.33; }
           .lede.two { top: 580px; color: var(--ink-2); font-size: 27px; }
           .lede b { color: var(--plum); font-weight: 700; }
           .from { right: 790px; }"""),
        LONG_LINE))

    # 02. the rig: the real hand on the Pi, and the six grips it holds
    rig = photo("02-the-hand", "assets/hand/rig-finished.jpg", "assets/hand/replay-open.jpg",
                "the finished product on the bench: Pi, servo board, hand, sensors and buzzer (landscape, 3:2)")
    grips = ["open", "power", "tripod", "pinch", "lateral", "point"]
    figs = "".join(f'<figure><img src="/assets/hand/grip-{g}.jpg" alt=""><figcaption>{g}</figcaption></figure>'
                   for g in grips)
    s.append(("02-the-hand", page(
        "Raspberry Pi 4 · QNX 8.0 · PCA9685 servo board · real servo hand",
        "A real hand with six servos, run from a Raspberry Pi 4",
        f"""<img class="rig" src="{rig}" alt="">
        <p class="legend">The Pi runs everything on QNX 8.0: the sensor driver, the grip decoder and the hand
        controller, each its own process. A PCA9685 board drives the six servos over I2C.</p>
        <div class="grips">{figs}</div>
        <p class="gnote">Each grip is one position per servo, measured on this hand. Its thumb moves on one
        axis, so pinch and lateral are the nearest shapes, not fingertip contact.</p>""",
        "assets/hand/ · grips from config/grips.conf, servo positions measured on this hand",
        """.rig { position: absolute; left: 72px; top: 214px; width: 792px; height: 528px; object-fit: cover; border-radius: 14px; }
           .legend { position: absolute; left: 72px; top: 770px; width: 792px; margin: 0; font-size: 22px; line-height: 1.4; color: var(--ink-2); }
           .grips { position: absolute; left: 904px; right: 72px; top: 214px; display: grid; grid-template-columns: repeat(3, 1fr); gap: 18px 14px; }
           .grips figure { margin: 0; }
           .grips img { display: block; width: 100%; aspect-ratio: 1; object-fit: cover; border-radius: 10px; }
           .grips figcaption { margin-top: 8px; font-size: 20px; color: var(--ink); }
           .gnote { position: absolute; left: 904px; right: 72px; top: 676px; margin: 0; font-size: 19px; line-height: 1.45; color: var(--ink-2); }"""),
        "The real thing: a six-servo hand on a Raspberry Pi 4 under QNX 8.0, each grip measured on this hand."))

    # 03. the kill, on the Pi
    kill = photo("03-kill", "assets/hand/kill-cup.jpg", "assets/hand/grip-power.jpg",
                 "the hand holding the cup at the moment of the kill, the Pi's screen behind it if it fits")
    crash = still("broll/pi-screen/crash-a.mp4", 3.5, "screen-crash")
    s.append(("03-kill", page(
        "Raspberry Pi 4 · QNX 8.0 · real servo hand · the Pi's own screen",
        "The decoder is killed while the hand holds, and the hand never moves",
        f"""<img class="shot" style="left:72px;top:214px;width:440px;height:520px" src="{kill}" alt="">
        <div class="cap" style="left:536px;top:214px"><img src="{crash}" width="892"></div>
        <div class="steps" style="top:772px">
          <p><b>Killed.</b> The grip decoder dies with SIGKILL while the hand holds a grip.</p>
          <p><b>Held.</b> The hand controller is another process. It keeps the servos where they are.</p>
          <p><b>Back.</b> QNX's SLM starts a new decoder, and the hand follows it again.</p>
        </div>""",
        "target/demo_kill.py on the Pi · screen recorded by scripts/screen_rec.py · " + kill.lstrip("/"),
        ".cap { box-shadow: 0 1px 0 var(--rule); }"),
        "On the Pi the decoder is killed while the hand holds. The hand controller holds, QNX's SLM starts a new decoder, and the hand never moved."))

    # 04. the hang, and the buzz
    buzz = photo("04-hang", "assets/hand/buzz.jpg", "assets/hand/grip-tripod.jpg",
                 "the vibration module wired to the Pi (pin 11), close enough to read as a small motor")
    hang = still("broll/pi-screen/hang-a.mp4", 3.15, "screen-hang")
    s.append(("04-hang", page(
        "Raspberry Pi 4 · QNX 8.0 · real servo hand · the Pi's own screen",
        "A hung decoder is noticed, killed and replaced",
        f"""<div class="cap" style="left:72px;top:214px"><img src="{hang}" width="892"></div>
        <img class="shot" style="left:988px;top:214px;width:440px;height:520px" src="{buzz}" alt="">
        <div class="steps" style="top:772px">
          <p><b>Hung.</b> A frozen decoder never exits, so nothing would ever restart it.</p>
          <p><b>Watchdog.</b> A kernel timer pulse in the hand controller sees {n['kill_ms']} ms of silence and kills it.</p>
          <p><b>One buzz.</b> A vibration motor tells the wearer the hand is holding on its own.</p>
        </div>""",
        "target/demo_kill.py --hang on the Pi · src/handd/handd.c, src/handd/cue.c · " + buzz.lstrip("/"),
        ".cap { box-shadow: 0 1px 0 var(--rule); }"),
        "A hung decoder never exits. The hand controller's watchdog kills it, SLM restarts it, and one buzz tells the wearer."))

    # 05. the Pi's own screen
    grip = still("broll/pi-screen/crash-a.mp4", 2.0, "screen-grip")
    s.append(("05-pi-screen", page(
        "QNX Screen · Raspberry Pi 4 · drawn from /dev/hand and /dev/emg",
        "On the Pi's own monitor: a native QNX Screen app",
        f"""<div class="cap" style="left:150px;top:206px"><img src="{grip}" width="1200"></div>""",
        "src/screen/unspilt_screen.c: a full-screen QNX Screen window, drawn in software · amputee 3's recording driving the hand",
        ""),
        "Unspilt's own screen on the Pi, a native QNX Screen window: the grip held, the decoder's decisions and each muscle sensor."))

    # 06. the web view, with the hand in 3D
    s.append(("06-web-view", page(
        "Web view · replays the QNX runs in any browser · served by the Pi too",
        "Every run replays in a browser, with the hand in 3D",
        f"""<div class="cap" style="left:175px;top:206px"><img src="{OUT_URL}/cap/web.png" width="1150"></div>""",
        "web/ replaying web/replay/s3-faults.json (amputee 3, QNX run with planted failures) · the 3D hand takes its servo positions from config/grips.conf",
        ""),
        "No hardware needed: the QNX runs replay in a browser with the hand in 3D. On the Pi the same page follows the live hand."))

    # 07. the headline
    s.append(("07-headline", page(
        f"Ninapro DB3 · {n['subjects']} amputees · {n['planted']} planted failures · replayed on QNX 8.0",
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
        f"{RES_REL}/report.json",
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

    # 08. every amputee, one row each, so nobody reads the headline as a picked subset
    per = n["per"]
    weak = min(per, key=lambda p: p["held"] / p["attempts"])
    rows8 = "".join(
        f'<tr><td class="k">Amputee {p["sid"][1:]}</td>'
        f'<td class="dots">{"<i class=on></i>" * p["held"]}{"<i></i>" * (p["attempts"] - p["held"])}</td>'
        f'<td class="num v"><b>{p["held"]}</b> of {p["attempts"]}</td>'
        f'<td class="num v raw">{p["raw_held"]}</td></tr>' for p in per)
    s.append(("08-every-amputee", page(
        f"Ninapro DB3 · held-out repetitions · {n['planted']} planted failures · replayed on QNX 8.0",
        f"All {n['subjects']} amputees in the dataset, one row each",
        f"""<table><thead><tr><th>recording</th><th>one dot per grip attempt, filled when held to the end of the rest</th>
        <th class="v">Unspilt</th><th class="v">acting on every output</th></tr></thead><tbody>{rows8}</tbody></table>
        <p class="note">Amputee {weak['sid'][1:]}'s decoder is the weakest: the hand closed {weak['reached']} time{'' if weak['reached'] == 1 else 's'} in {weak['attempts']}
        and moved on its own {weak['moved']} time{'' if weak['moved'] == 1 else 's'}. Acting on every output, it let go in {weak['raw_let_go']} and moved on its own in {weak['raw_moved']}.</p>""",
        f"{RES_REL}/report.json",
        """table { position: absolute; left: 72px; width: calc(100% - 144px); top: 232px; border-collapse: collapse; font-size: 22px; }
           th { text-align: left; font-weight: 500; font-size: 17px; color: var(--ink-2); padding: 0 0 10px; }
           td { padding: 9px 0; border-top: 1px solid var(--rule); vertical-align: middle; }
           .k { width: 170px; font-weight: 600; }
           .dots { white-space: nowrap; }
           .dots i { display: inline-block; width: 22px; height: 22px; margin-right: 10px; border-radius: 50%;
                     box-sizing: border-box; border: 2px solid var(--ink-2); vertical-align: middle; }
           .dots i.on { background: var(--plum); border-color: var(--plum); }
           .v { text-align: right; width: 230px; white-space: nowrap; }
           .raw { color: var(--ink-2); }
           .note { position: absolute; left: 72px; bottom: 84px; width: 1250px; margin: 0; font-size: 21px; line-height: 1.4; color: var(--ink-2); }"""),
        f"All {n['subjects']} amputees in Ninapro DB3, one row each: grips held to the end with Unspilt, "
        f"and with the hand acting on every output."))

    # 09. the failures, one row per kind. Counts only: a restart time would time SLM, which is
    # QNX middleware, and the licence (4.6(i)) does not let me publish that.
    kinds = [
        ("crash", "the decoder dies; SLM starts a new one"),
        ("hang", "the hand controller kills it; SLM restarts it"),
        ("garbage", "20 random grips at full confidence"),
        ("late", f"10 decisions sent 200 ms late, past the {n['deadline_ms']} ms deadline, all ignored"),
    ]
    pi = n["pi"]
    pi_col = pi is not None and all(k in pi["by_kind"] for k, _ in kinds)
    trs = "".join(
        f'<tr><td class="k">{k}</td><td class="d">{html.escape(d)}</td>'
        f'<td class="num h">{fs[k]["held"]} of {fs[k]["planted"]}</td>'
        + (f'<td class="num h">{pi["by_kind"][k]["held"]} of {pi["by_kind"][k]["planted"]}</td>' if pi_col else "")
        + "</tr>" for k, d in kinds)
    pi_head = "<th>on the Raspberry Pi 4</th>" if pi_col else ""
    miss = n["open_planted"] - n["open_held"]
    note = (f"{n['closed_planted']} of the {n['planted']} came while the hand held a grip, and none let go"
            + (", in QEMU or on the Pi" if pi_col else "") + ". ")
    if miss:
        note += (f"The other {n['open_planted']} came while it was open, and in QEMU {'one of them' if miss == 1 else miss} closed it: random grips "
                 "that happened to agree four times in a row, about 1 in 87 per burst (host/garbage_odds.py). ")
    elif n["earlier_miss"]:
        note += (f"The other {n['open_planted']} came while it was open, and it stayed open. In an earlier QEMU run that morning, "
                 f"{'one open hand' if n['earlier_miss'] == 1 else str(n['earlier_miss']) + ' open hands'} closed: random grips "
                 "that agreed four times in a row, about 1 in 87 per burst (host/garbage_odds.py). ")
    if pi_col:
        board = "driving the real servo board" if pi["real_board"] else "with the servo output simulated"
        note += f"The Pi runs are the same {pi['planted']} failures on the Pi itself, {board}."
    pi_note = f'<p class="note">{html.escape(note)}</p>'
    s.append(("09-failures", page(
        "Pre-registered fault plan · Ninapro DB3 · QNX 8.0 in QEMU and on the Raspberry Pi 4" if pi_col
        else "Pre-registered fault plan · Ninapro DB3 · QNX 8.0",
        f"{n['planted']} failures planted before the first run. No grip it held let go",
        f"""<table><thead><tr><th>failure</th><th></th><th>grip held, in QEMU</th>{pi_head}</tr></thead>
        <tbody>{trs}</tbody></table>{pi_note}""",
        f"faults/expected.json · {RES_REL}/report.json" + (f" · {PI.relative_to(ROOT).as_posix()}/report.json" if pi_col else ""),
        """table { position: absolute; left: 72px; width: calc(100% - 144px); top: 300px; border-collapse: collapse; font-size: 30px; }
           th { text-align: left; font-weight: 500; font-size: 19px; color: var(--ink-2); padding: 0 0 14px; }
           th:nth-child(n+3), .h { text-align: right; }
           td { padding: 24px 0; border-top: 1px solid var(--rule); vertical-align: baseline; }
           .k { font-family: var(--font-display); font-weight: 700; font-size: 40px; width: 200px; }
           .d { color: var(--ink-2); font-size: 24px; padding-right: 30px; }
           .h { width: 250px; white-space: nowrap; }
           .note { position: absolute; left: 72px; bottom: 84px; width: 1250px; margin: 0; font-size: 21px; color: var(--ink-2); }"""),
        f"{n['planted']} failures planted before the first run. Of the {n['closed_planted']} that hit a held grip, "
        f"none let go."))
    assert n["closed_held"] == n["closed_planted"], "slide 09 says no held grip let go, and the QEMU report disagrees"
    assert pi is None or pi["closed_held"] == pi["closed_planted"], "slide 09 says no held grip let go, and the Pi report disagrees"

    # 10. the ablations: the same failures with one part taken away
    def col(*v):
        return "".join(f'<td class="num v">{x}</td>' for x in v)
    rows10 = (
        f'<tr><td>A held grip kept through a planted failure</td>{col(f"{n["closed_held"]} of {n["closed_planted"]}", f"{n["nw_closed_held"]} of {n["closed_planted"]}", f"{n["raw_closed_held"]} of {n["closed_planted"]}")}</tr>'
        f'<tr><td>Held to the end of the rest</td>{col(n["held"], n["nw_held"], n["raw_held"])}</tr>'
        f'<tr><td>Let go during a grip</td>{col(n["let_go"], n["nw_let_go"], n["raw_let_go"])}</tr>'
        f'<tr><td>Right grip on the first try</td>{col(n["first"], n["nw_first"], n["raw_first"])}</tr>'
        f'<tr><td>Decisions the decoder made</td>{col(f"{n["decisions"]:,}", f"{n["nw_decisions"]:,}", f"{n["raw_decisions"]:,}")}</tr>')
    s.append(("10-ablations", page(
        f"Ablations · Ninapro DB3 · the same {n['planted']} planted failures · replayed on QNX 8.0",
        "The same failures, with one part taken away",
        f"""<table><thead><tr><th></th><th class="v u">Unspilt</th><th class="v">Watchdog off</th>
        <th class="v">Acting on every output</th></tr></thead><tbody>{rows10}</tbody></table>
        <div class="notes"><p><b>Watchdog off.</b> The grip still holds, but the first hang is never killed, so the
        decoder never decides again and the hand stays shut for the rest of the recording.</p>
        <p><b>Acting on every output.</b> No deadline and no grip rules: the hand does whatever arrives,
        whenever it arrives.</p></div>""",
        f"{RES_REL}/report.json · of {n['attempts']} held-out grip attempts",
        """table { position: absolute; left: 72px; width: calc(100% - 144px); top: 214px; border-collapse: collapse; font-size: 28px; }
           th { font-weight: 600; font-size: 22px; color: var(--ink-2); padding: 0 0 14px; }
           th.u { color: var(--plum); }
           td { padding: 19px 0; border-top: 1px solid var(--rule); }
           .v { text-align: right; width: 270px; white-space: nowrap; }
           td.v { font-family: var(--font-display); font-weight: 700; font-size: 36px; }
           td.v:nth-child(2) { color: var(--plum); }
           .notes { position: absolute; left: 72px; right: 72px; top: 770px; display: grid; grid-template-columns: 1fr 1fr; gap: 56px; }
           .notes p { margin: 0; font-size: 21px; line-height: 1.4; color: var(--ink-2); }
           .notes b { color: var(--ink); }"""),
        f"Same failures, one part removed: without the watchdog right grips fall from {n['first']} to {n['nw_first']}; "
        f"acting on every output, {n['raw_closed_held']} of {n['closed_planted']} held grips hold."))

    # 11. the refusal
    s.append(("11-refusal", page(
        "QNX security policy · enforced (--secpol=secure) · QEMU",
        "The decoder is refused the servo bus",
        f"""<div class="panel">
          <p class="ok">{html.escape(n['handd_line'])}</p>
          <p class="no">{html.escape(n['decoder_line'])}</p>
        </div>
        <div class="why"><p class="lab">The policy is the one secpolgenerate recorded while Unspilt ran, with one grant removed</p>
          <p class="ln num">recorded&nbsp; decoder_t {html.escape(n['recorded'])}</p>
          <p class="ln num">enforced&nbsp; decoder_t {html.escape(n['enforced'])}</p>
          <p class="lab small">QEMU has no I2C hardware, so a stand-in driver serves /dev/i2c1 as i2c_t. This check ran in QEMU, not on the Pi.</p></div>""",
        "results/qnx-secpol-secure/secpol-check.txt · config/secpol/",
        """.panel { position: absolute; left: 72px; right: 72px; top: 300px; background: var(--chalk); border-radius: 16px; padding: 30px 40px; }
           .panel p { margin: 10px 0; font-size: 34px; }
           .no { font-weight: 650; }
           .why { position: absolute; left: 72px; right: 72px; top: 560px; }
           .lab { margin: 0 0 18px; font-size: 24px; color: var(--ink-2); }
           .ln { margin: 8px 0; font-size: 26px; }
           .small { margin-top: 34px; font-size: 19px; }"""),
        "QNX security policy, enforced: the decoder's process type is refused the servo board's bus (EPERM). The hand controller's opens it."))

    # 12. how it is built, and where to look
    pr = n["prio"]
    look = "".join(f'<tr><td class="f">{html.escape(p)}</td><td class="fn">{html.escape(fn)}()</td>'
                   f'<td class="w">{html.escape(w)}</td></tr>' for p, fn, w in where_to_look())
    s.append(("12-architecture", page(
        "QNX 8.0 · three processes · resource managers, message passing, pulses, SLM",
        "Three processes, and only one of them may move the hand",
        f"""<div class="flow">
          <div class="box"><p class="nm">emgd</p><p class="pr">priority {pr['emg']}</p>
            <p>Resource manager for <b>/dev/emg</b>. A 1 ms kernel timer pulse samples the muscle sensors.</p></div>
          <i class="arr">read</i>
          <div class="box weak"><p class="nm">decoder</p><p class="pr">priority {pr['decoder']} · may crash or hang</p>
            <p>Picks a grip from the muscles 20 times a second and sends it with <b>MsgSend</b>.</p></div>
          <i class="arr">MsgSend</i>
          <div class="box strong"><p class="nm">handd</p><p class="pr">priority {pr['hand']}, SCHED_FIFO · the only process on the servo bus</p>
            <p>Acts only on a decision inside its {n['deadline_ms']} ms deadline. A <b>watchdog pulse</b> kills a silent decoder.</p></div>
        </div>
        <p class="slm">QNX's <b>SLM</b> starts all of them and restarts whichever dies. Under the enforced <b>security policy</b>,
        only handd's type may open the servo bus.</p>
        <table><tbody>{look}</tbody></table>""",
        "The QNX code, file by file · priorities and the deadline from config/slm-live.xml",
        """h1 { font-size: 52px; }
           .flow { position: absolute; left: 72px; right: 72px; top: 196px; display: grid;
                   grid-template-columns: 1fr 86px 1fr 86px 1fr; align-items: center; }
           .box { background: var(--chalk); border-radius: 14px; padding: 16px 22px 18px; height: 176px; box-sizing: border-box; }
           .box p { margin: 0; font-size: 18.5px; line-height: 1.32; }
           .box .nm { font-family: var(--font-display); font-weight: 700; font-size: 32px; line-height: 1.1; }
           .box .pr { font-size: 15px; letter-spacing: 0.04em; color: var(--ink-2); margin: 2px 0 8px; }
           .box.weak { background: transparent; border: 2px dashed var(--ink-2); }
           .box.strong { background: var(--plum); color: var(--chalk); }
           .box.strong .pr { color: var(--chalk); opacity: 0.85; }
           .arr { font-style: normal; text-align: center; font-size: 15px; color: var(--ink-2); position: relative; padding-bottom: 14px; }
           .arr::after { content: ""; position: absolute; left: 10px; right: 10px; bottom: 6px; border-top: 2px solid var(--ink); }
           .arr::before { content: ""; position: absolute; right: 10px; bottom: 1px; border: 6px solid transparent; border-left-color: var(--ink); border-right: 0; }
           .slm { position: absolute; left: 72px; right: 72px; top: 390px; margin: 0; font-size: 20px; color: var(--ink-2); }
           .slm b { color: var(--ink); }
           table { position: absolute; left: 72px; width: calc(100% - 144px); top: 440px; border-collapse: collapse; font-size: 19.5px; }
           td { padding: 8.5px 0; border-top: 1px solid var(--rule); vertical-align: baseline; }
           .f { width: 330px; color: var(--ink-2); }
           .fn { width: 250px; font-weight: 700; }"""),
        "Three QNX processes carry the hand. Only the hand controller moves it, and only on decisions inside its deadline."))

    # 13. the live arm (needs tomorrow's photo: leave it out with --skip until the live arm has run)
    arm = photo("13-live-arm", "assets/hand/arm-electrodes.jpg", "assets/hand/grip-power.jpg",
                "my forearm with the two sensors' electrodes on, the hand in frame if possible. "
                "DO NOT UPLOAD this slide before the live arm has worked: its words describe it as done")
    s.append(("13-live-arm", page(
        "Raspberry Pi 4 · QNX 8.0 · two muscle sensors · MCP3008 on SPI · real servo hand",
        "Two muscle sensors on a forearm drive the hand live",
        f"""<img class="shot" style="left:72px;top:214px;width:760px;height:570px" src="{arm}" alt="">
        <div class="side">
          <p><b>Sensor 1</b> sits on top of the forearm, over the muscles that open the hand. <b>Sensor 2</b> sits
          underneath, over the ones that make a fist.</p>
          <p><b>emgd</b> samples both through an MCP3008 on the Pi's SPI bus, 1000 times a second.</p>
          <p><b>calibrate</b> shows each grip on the hand, records the arm and trains the decoder on the Pi itself.</p>
          <p>Then a fist closes the hand, and only a clear "open" lets go.</p>
        </div>""",
        "target/start_live.sh · src/tools/calibrate.c · src/emgd/source_mcp3208.c · " + arm.lstrip("/"),
        """.side { position: absolute; left: 872px; right: 72px; top: 214px; }
           .side p { margin: 0 0 20px; font-size: 23px; line-height: 1.4; }
           .side b { font-family: var(--font-display); font-weight: 700; }"""),
        "Live: two muscle sensors on my forearm, sampled on the Pi 1000 times a second. A fist closes the hand; only a clear \"open\" lets go."))

    # 14. what is wired to the Pi
    wiring = photo("14-wiring", "assets/hand/wiring.jpg", "assets/hand/replay-open.jpg",
                   "the finished wiring from above: the Pi's header, the chip board, the sensor board, the buzzer")
    parts = [
        ("2 muscle sensors", "analog", "MCP3008 ADC", "SPI0", "/dev/io-spi/spi0/dev0, read by emgd"),
        ("Vibration motor", "", "", "GPIO17", "/dev/gpio/17, buzzed by handd"),
        ("6 hand servos", "PWM", "PCA9685", "I2C1", "/dev/i2c1, written by handd only"),
        ("HDMI monitor", "", "", "Screen", "unspilt-screen, a QNX Screen window"),
    ]
    prow = "".join(
        f'<tr><td class="dev">{html.escape(a)}</td><td class="via">{html.escape(" · ".join(x for x in (b, c) if x))}</td>'
        f'<td class="bus">{html.escape(d)}</td><td class="path">{html.escape(e)}</td></tr>' for a, b, c, d, e in parts)
    s.append(("14-wiring", page(
        "Raspberry Pi 4 · QNX 8.0 quick start image · QNX's own SPI, I2C and GPIO drivers",
        "Everything is wired to the Pi, and QNX drives all of it",
        f"""<img class="shot" style="left:72px;top:214px;width:640px;height:560px" src="{wiring}" alt="">
        <table><thead><tr><th>on the bench</th><th>through</th><th>Pi</th><th>on QNX</th></tr></thead><tbody>{prow}</tbody></table>
        <p class="note">The sensors run from two 9 V batteries and the servos from four AA cells. With electrodes on
        skin, nothing is on mains power: the Pi is on a USB power bank and the monitor is unplugged.</p>""",
        "HARDWARE.md · docs/wiring.md · " + wiring.lstrip("/"),
        """table { position: absolute; left: 752px; right: 72px; width: 676px; top: 214px; border-collapse: collapse; font-size: 21px; }
           th { text-align: left; font-weight: 500; font-size: 16px; color: var(--ink-2); padding: 0 0 10px; }
           td { padding: 16px 8px 16px 0; border-top: 1px solid var(--rule); vertical-align: top; line-height: 1.3; }
           .dev { font-family: var(--font-display); font-weight: 700; width: 150px; }
           .via { color: var(--ink-2); width: 120px; } .bus { font-weight: 700; width: 86px; color: var(--plum); }
           .note { position: absolute; left: 752px; right: 72px; top: 610px; margin: 0; font-size: 20px; line-height: 1.42; color: var(--ink-2); }"""),
        "Sensors on SPI, servos on I2C, a buzzer on GPIO, a monitor on Screen: all on one Raspberry Pi 4, all driven from QNX 8.0."))

    keep = [x for x in s if x[0] not in ARGS.skip and (not ARGS.only or x[0] in ARGS.only)]
    SWAPS[:] = [w for w in SWAPS if w[0] in {x[0] for x in keep} | {"thumbnail"}]
    return keep


def thumbnail(n: dict) -> str:
    hero = "/assets/hand/hero-cup.jpg" if (ROOT / "assets/hand/hero-cup.jpg").exists() else "/assets/hand/replay-closed.jpg"
    return f"""<!doctype html><html lang="en"><head><meta charset="utf-8">
<link rel="stylesheet" href="/web/brand.css"><style>
html, body {{ margin: 0; width: 1500px; height: 1000px; overflow: hidden; background: var(--paper); color: var(--ink); }}
.photo {{ position: absolute; right: 0; top: 0; width: 660px; height: 1000px; object-fit: cover; }}
.wordmark {{ position: absolute; left: 76px; top: 150px; width: 640px; height: auto; color: var(--ink); }}
.wordmark .wm-level {{ fill: var(--plum); }}
.line {{ position: absolute; left: 0; width: 840px; top: 468px; border-top: 10px solid var(--plum); }}
p {{ position: absolute; left: 80px; top: 520px; width: 720px; margin: 0; font-family: var(--font-display); font-weight: 700;
     font-size: 86px; line-height: 1.04; letter-spacing: -0.012em; }}
</style></head><body>
<img class="photo" src="{hero}" alt="">{WORDMARK}<div class="line"></div>
<p>The hand that keeps its grip when its software fails</p>
</body></html>"""


# ------------------------------------------------------------------ render
class Quiet(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *a):
        pass


def main() -> None:
    (OUT / "cap").mkdir(parents=True, exist_ok=True)
    (OUT / "html").mkdir(parents=True, exist_ok=True)
    n = numbers()
    s = slides(n)
    for name, _, cap in s:
        assert len(cap) <= 140, f"{name}: caption is {len(cap)} characters, the limit is 140"
        assert "—" not in cap and " – " not in cap, f"{name}: no dashes in captions"
    assert len(s) <= 15, "Devpost takes 15 images at most"
    if not ARGS.only:
        for old in list(OUT.glob("[0-9]*-*.png")) + list((OUT / "html").glob("*.html")):
            old.unlink()  # a renamed or dropped slide must not linger beside the new set
    for name, page_html, _ in s:
        (OUT / "html" / f"{name}.html").write_text(page_html, encoding="utf-8")
    (OUT / "html" / "thumbnail.html").write_text(thumbnail(n), encoding="utf-8")

    handler = functools.partial(Quiet, directory=str(ROOT))
    with socketserver.TCPServer(("127.0.0.1", 0), handler) as srv:
        port = srv.server_address[1]
        threading.Thread(target=srv.serve_forever, daemon=True).start()
        base = f"http://127.0.0.1:{port}"
        with sync_playwright() as p:
            b = p.chromium.launch()
            # the web view while it replays a QNX run: amputee 3, the decoder just killed for hanging
            view = b.new_page(viewport={"width": 1280, "height": 760})
            view.goto(f"{base}/web/index.html?r=s3-faults&t=51600")
            view.wait_for_function("document.getElementById('tally').textContent !== 'No decisions yet.'")
            view.evaluate("document.fonts.ready")
            view.wait_for_timeout(1500)   # the 3D hand settles into the grip
            view.screenshot(path=str(OUT / "cap" / "web.png"))
            pg = b.new_page(viewport={"width": W, "height": H})
            for name in [x[0] for x in s] + ["thumbnail"]:
                pg.goto(f"{base}{OUT_URL}/html/{name}.html")
                pg.evaluate("document.fonts.ready")
                pg.wait_for_timeout(300)
                pg.screenshot(path=str(OUT / f"{name}.png"))
            b.close()
        srv.shutdown()

    if not ARGS.only:
        lines = ["# Image gallery, upload in this order", "", "One caption per image. Copy the block contents only.", ""]
        for name, _, cap in s:
            lines += [f"## {name}.png", "", "```", cap, "```", ""]
        (OUT / "captions.md").write_text("\n".join(lines), encoding="utf-8")
        swap = ["# Photos still to take", "",
                "Save each photo under the name on the left and run `python scripts/gallery.py` again.", ""]
        for slide, wanted, stand_in, shows in SWAPS:
            swap += [f"- `{wanted}` for slide {slide}: {shows}. Until then it shows `{stand_in}`."]
        if not SWAPS:
            swap += ["Nothing: every slide has its own photo."]
        (OUT / "TO-SWAP.md").write_text("\n".join(swap) + "\n", encoding="utf-8")

    bad = 0
    names = [x[0] for x in s]
    for name, cap in [(x[0], x[2]) for x in s] + [("thumbnail", "")]:
        f = OUT / f"{name}.png"
        im = Image.open(f)
        ok = abs(im.width / im.height - 1.5) < 0.01 and f.stat().st_size < 5_000_000
        bad += not ok
        tail = f"caption {len(cap):>3}/140" if cap else ""
        print(f"  {'ok ' if ok else 'BAD'} {f.name:<24} {im.width}x{im.height}  {f.stat().st_size // 1024:>4} KB   {tail}")
    # one sheet to read the whole set at a glance
    cols = 3
    tw, th = 750, 500
    sheet = Image.new("RGB", (cols * tw, -(-len(names) // cols) * th), "#221d19")
    for i, name in enumerate(names):
        sheet.paste(Image.open(OUT / f"{name}.png").convert("RGB").resize((tw, th), Image.LANCZOS),
                    ((i % cols) * tw, (i // cols) * th))
    sheet.save(OUT / "contact.jpg", quality=88)
    print(f"\n{len(s)} images, thumbnail.png, captions.md and contact.jpg in {OUT.relative_to(ROOT).as_posix()}"
          f" (numbers from {RES_REL})")
    for slide, wanted, stand_in, shows in SWAPS:
        print(f"  TO SWAP  {wanted:<32} slide {slide}  (now {stand_in})")
    if bad:
        raise SystemExit(f"{bad} image(s) are not 3:2 or are over 5 MB")


if __name__ == "__main__":
    main()
