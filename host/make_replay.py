"""Build the replay timelines the web view plays back (web/replay/sN-MODE.json).

From a decision log (the QNX hand controller's, or the Python reference) and the replay
stream it ran on: one row per decision, with the hand's grip, the decoder's choice and
confidence and whether it arrived on time; on their own clocks, the muscle level per
channel every 50 ms (RMS, microvolts) and the movement the person was asked for, so both
keep going while the decoder is silent; and the decoder kills and restarts from the QNX
log's #event lines, placed on the stream's clock.

Only derived values leave the repository this way, never the raw recordings.

  python host/make_replay.py results/qnx/s3-faults.csv --stream streams/s3.unsp --out web/replay/s3-faults.json
"""
from __future__ import annotations

import argparse
import bisect
import csv
import json
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).parent))
from ninapro import GRIP_NAMES  # noqa: E402
from stream import Stream  # noqa: E402


def build(log: Path, stream: Path, label: str = "", source: str = "") -> dict:
    st = Stream.load(Path(stream))
    emg = st.emg
    block = st.fs // 20
    rows, events = [], []
    t0 = None
    with open(log, newline="") as f:
        for r in csv.reader(f):
            if not r:
                continue
            if r[0] == "#event":
                kv = dict(x.split("=") for x in r[2:] if "=" in x)
                events.append({"kind": {"1": "silent", "2": "killed", "3": "decoder_start", "4": "reset"}.get(r[1], r[1]),
                               "end_sample": int(kv.get("end_sample", 0)), "rx_ms": int(kv.get("rx_ms", 0))})
                continue
            if not r[0].isdigit():
                continue
            end = int(r[0])
            rx = int(r[7]) if len(r) > 7 else None
            if t0 is None:
                t0 = rx if rx is not None else 0
            rows.append([
                round(end * 1000 / st.fs),                      # stream time, ms
                (rx - t0) if rx is not None else None,           # wall time on the target, ms
                int(r[4]),                                       # hand grip after
                int(r[1]),                                       # decoder's class
                round(float(r[2]) * 100),                        # confidence, percent
                int(r[3]),                                       # on time
            ])
    # The arm and the prompt run on their own clocks, decoder or not: muscle level per channel
    # every 50 ms (RMS, microvolts), and each change in the movement the person was asked for.
    n = emg.shape[0] // block
    rms = np.sqrt(np.mean(emg[: n * block].reshape(n, block, -1) ** 2, axis=1)) * 1e6
    emg_track = [[round(float(x), 1) for x in r] for r in rms]
    truth = np.asarray(st.truth)
    change = np.flatnonzero(np.r_[True, truth[1:] != truth[:-1]])
    asked = [[round(i * 1000 / st.fs), int(truth[i])] for i in change]
    # Events carry only the target's clock. Place each on the stream's clock too, from the
    # last decision before it, so the view can show a kill or a restart where it happened.
    walls = [r[1] for r in rows]
    for e in events:
        if e["rx_ms"] and t0 is not None:
            e["t_wall"] = e["rx_ms"] - t0
            if walls and None not in walls:
                k = bisect.bisect_right(walls, e["t_wall"]) - 1
                e["t_stream"] = rows[k][0] + (e["t_wall"] - rows[k][1]) if k >= 0 else 0
    return {
        "label": label or Path(log).stem,
        "source": source,
        "grips": GRIP_NAMES,
        "fs": st.fs,
        "channels": int(st.q.shape[1]),
        "end_ms": round(emg.shape[0] * 1000 / st.fs),
        "columns": ["t_stream_ms", "t_wall_ms", "grip", "cls", "conf_pct", "on_time"],
        "rows": rows,
        "emg_step_ms": round(block * 1000 / st.fs),   # emg[i] covers the 50 ms ending at (i+1) * step
        "emg": emg_track,
        "asked": asked,                               # [t_ms, grip index from then on], 255 other
        "events": [e for e in events if e["kind"] in ("killed", "decoder_start")],
    }


def write(out: dict, path: Path) -> None:
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(out, separators=(",", ":")))
    print(path, len(out["rows"]), "rows", len(out["events"]), "events", f"{path.stat().st_size/1024:.0f} KB")


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("log")
    ap.add_argument("--stream", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--label", default="")
    ap.add_argument("--source", default="", help="the one short line shown under the wordmark")
    a = ap.parse_args()
    write(build(Path(a.log), Path(a.stream), a.label, a.source), Path(a.out))


if __name__ == "__main__":
    main()
