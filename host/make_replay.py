"""Build the replay timelines the web view plays back (web/replay/sN-MODE.json).

From a decision log (the QNX hand controller's, or the Python reference) and the replay
stream it ran on: one row per decision, with the hand's grip, the decoder's choice and
confidence, whether it arrived on time, the movement the person was asked for, and the
muscle level per channel over the last 50 ms (RMS, microvolts). Events (harness resets,
silences, decoder restarts) come from the QNX log's #event lines.

Only derived values leave the repository this way, never the raw recordings.

  python host/make_replay.py results/qnx/s3-faults.csv --stream streams/s3.unsp --out web/replay/s3-faults.json
"""
from __future__ import annotations

import argparse
import csv
import json
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).parent))
from ninapro import GRIP_NAMES  # noqa: E402
from stream import Stream  # noqa: E402


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("log")
    ap.add_argument("--stream", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--label", default="")
    ap.add_argument("--source", default="", help="the one short line shown under the wordmark")
    a = ap.parse_args()
    st = Stream.load(Path(a.stream))
    emg = st.emg
    block = st.fs // 20
    rows, events = [], []
    t0 = None
    with open(a.log, newline="") as f:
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
            seg = emg[max(0, end - block + 1): end + 1]
            rms = np.sqrt(np.mean(seg ** 2, axis=0)) * 1e6
            rows.append([
                round(end * 1000 / st.fs),                      # stream time, ms
                (rx - t0) if rx is not None else None,           # wall time on the target, ms
                int(r[4]),                                       # hand grip after
                int(r[1]),                                       # decoder's class
                round(float(r[2]) * 100),                        # confidence, percent
                int(r[3]),                                       # on time
                int(st.truth[end]),                              # asked for (255 other)
                [round(float(x), 1) for x in rms],               # muscle level per channel
            ])
    for e in events:
        if e["rx_ms"] and t0 is not None:
            e["t_wall"] = e["rx_ms"] - t0
    out = {
        "label": a.label or Path(a.log).stem,
        "source": a.source,
        "grips": GRIP_NAMES,
        "fs": st.fs,
        "channels": int(st.q.shape[1]),
        "columns": ["t_stream_ms", "t_wall_ms", "grip", "cls", "conf_pct", "on_time", "asked", "emg_uv"],
        "rows": rows,
        "events": events,
    }
    Path(a.out).parent.mkdir(parents=True, exist_ok=True)
    Path(a.out).write_text(json.dumps(out, separators=(",", ":")))
    print(a.out, len(rows), "rows", len(events), "events", f"{Path(a.out).stat().st_size/1024:.0f} KB")


if __name__ == "__main__":
    main()
