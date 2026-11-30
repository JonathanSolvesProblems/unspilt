"""Score a decision log against a replay stream's truth. Used for the Python reference run
and for the logs the QNX hand controller writes, so both are judged by the same code.

Log format (CSV, one row per decoder decision the hand controller handled):
  end_sample,cls,conf,on_time,grip,changed
end_sample: stream sample index at the end of the decision's window; cls: grip index the
decoder chose (-1 if none arrived); on_time: 1 if it arrived inside the deadline; grip: the
hand's grip after handling it; changed: 1 if the hand moved.
"""
from __future__ import annotations

import csv
import json
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).parent))
from ninapro import GRIP_NAMES  # noqa: E402
from stream import Stream  # noqa: E402


def read_log(path: Path) -> np.ndarray:
    rows = []
    with open(path, newline="") as f:
        for r in csv.reader(f):
            if not r or not r[0].strip().lstrip("-").isdigit():
                continue
            rows.append([int(r[0]), int(r[1]), float(r[2]), int(r[3]), int(r[4]), int(r[5])])
    return np.array(rows, dtype=np.float64).reshape(-1, 6)


def score(stream: Stream, log: np.ndarray) -> dict:
    ends = log[:, 0].astype(np.int64)
    grip = log[:, 4].astype(np.int64)
    changed = log[:, 5].astype(bool)
    on_time = log[:, 3].astype(bool)
    ev_idx = np.flatnonzero(stream.event > 0)
    bounds = list(ev_idx) + [len(stream.truth)]
    attempts = []
    for k, s in enumerate(ev_idx):
        seg_end = bounds[k + 1]
        target = int(stream.truth[s])
        # attempt runs while truth stays on the target from the event onward
        run = np.flatnonzero(stream.truth[s:seg_end] != target)
        e = s + (run[0] if run.size else seg_end - s)
        sel = (ends >= s) & (ends < seg_end)
        reached_at, left, wrong_first, self_moves = None, False, False, 0
        for i in np.flatnonzero(sel):
            if ends[i] < e:
                if reached_at is None:
                    if grip[i] == target:
                        reached_at = ends[i]
                    elif changed[i]:
                        wrong_first = True
                elif grip[i] != target:
                    left = True
            elif changed[i]:
                self_moves += 1
        attempts.append({
            "grip": GRIP_NAMES[target],
            "reached": reached_at is not None,
            "first_try": reached_at is not None and not wrong_first,
            "latency_ms": None if reached_at is None else (reached_at - s) * 1000.0 / stream.fs,
            "let_go": left,
            "rest_self_moves": self_moves,
            "held_through_rest": reached_at is not None and not left and self_moves == 0,
        })
    lat = [a["latency_ms"] for a in attempts if a["latency_ms"] is not None]
    return {
        "attempts": len(attempts),
        "reached": sum(a["reached"] for a in attempts),
        "reached_first_try": sum(a["first_try"] for a in attempts),
        "let_go_during_attempt": sum(a["let_go"] for a in attempts),
        "moved_on_its_own_in_rest": sum(a["rest_self_moves"] > 0 for a in attempts),
        "held_through_rest": sum(a["held_through_rest"] for a in attempts),
        "median_latency_ms": float(np.median(lat)) if lat else None,
        "decisions": int(len(log)),
        "late_or_missing": int((~on_time).sum()),
        "per_attempt": attempts,
    }


if __name__ == "__main__":
    st = Stream.load(Path(sys.argv[1]))
    r = score(st, read_log(Path(sys.argv[2])))
    r.pop("per_attempt")
    print(json.dumps(r))
