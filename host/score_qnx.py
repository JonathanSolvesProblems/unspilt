"""Score the logs the QNX hand controller wrote (results/qnx/sN-MODE.csv).

clean   : the decisions must equal the Python reference exactly (same windows, classes,
          grips); reports the same grip metrics.
faults  : for every pre-registered fault (faults/expected.json), was the grip held until
          the attempt's rest ended, and did the decoder answer on time again afterwards.

report.json holds counts only. How long a restart or a decision took is a measurement of QNX
itself, which its licence does not let me publish, so those go to timing.json beside it,
which .gitignore keeps out of the repository.
"""
from __future__ import annotations

import argparse
import csv
import json
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).parent))
from score import read_log, score  # noqa: E402
from stream import Stream  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]


def read_full(path: Path):
    """Decision rows with age_us and rx_ms, plus event rows."""
    rows, events = [], []
    with open(path, newline="") as f:
        for r in csv.reader(f):
            if not r:
                continue
            if r[0] == "#event":
                kv = dict(x.split("=") for x in r[2:] if "=" in x)
                events.append({"kind": int(r[1]), **{k: int(v) for k, v in kv.items()}})
            elif r[0].isdigit():
                rows.append([float(x) for x in r[:8]])
    return np.array(rows).reshape(-1, 8), events


def check_faults(s: str, rows: np.ndarray, expected: list) -> list:
    end, grip, changed, on_time, rx = rows[:, 0], rows[:, 4], rows[:, 5], rows[:, 3], rows[:, 7]
    out = []
    for e in expected:
        win = (end >= e["fault_at"]) & (end < e["rest_ends"])
        held = bool(np.all(grip[win] == e["grip"]) and not np.any(changed[win]))
        before = np.flatnonzero(end < e["fault_at"])
        after = np.flatnonzero((end >= e["fault_at"]) & (on_time == 1))
        alone_ms = None
        if before.size and after.size:
            if e["kind"] in ("crash", "hang"):
                alone_ms = float(rx[after[0]] - rx[before[-1]])
            elif e["kind"] == "late":
                # only this fault's late decisions: a later fault in the same run has its own
                late_after = np.flatnonzero(win & (on_time == 0))
                if late_after.size:
                    nxt = after[after > late_after[-1]]
                    alone_ms = float(rx[nxt[0]] - rx[before[-1]]) if nxt.size else None
        out.append({**e, "held": held, "decisions_in_window": int(win.sum()),
                    "decoder_back": bool(after.size), "hand_alone_ms": alone_ms})
    return out


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--logs", default=str(ROOT / "results" / "qnx"))
    a = ap.parse_args()
    logs = Path(a.logs)
    expected = json.loads((ROOT / "faults" / "expected.json").read_text())
    report = {"clean": {}, "faults": {}, "nowatchdog": {}, "raw": {}}
    timing = {"clean": {}, "faults": {}, "nowatchdog": {}, "raw": {}}   # not published
    for path in sorted(logs.glob("s*-*.csv"), key=lambda p: (p.stem.split("-")[1], int(p.stem[1:].split("-")[0]))):
        s, mode = path.stem.split("-")
        st = Stream.load(ROOT / "streams" / f"{s}.unsp")
        rows, events = read_full(path)
        metrics = score(st, rows[:, :6])
        metrics.pop("per_attempt")
        ages = rows[rows[:, 3] == 1, 6]
        timing[mode][s] = {"decision_age_us": {"median": float(np.median(ages)) if ages.size else None,
                                               "p99": float(np.percentile(ages, 99)) if ages.size else None,
                                               "max": float(ages.max()) if ages.size else None}}
        entry = {"metrics": metrics,
                 "events": {k: sum(1 for e in events if e["kind"] == k) for k in (1, 2, 3)}}
        if mode == "clean":
            ref = read_log(ROOT / "results" / "reference" / f"{s}.csv")
            same = ref.shape == rows[:, :6].shape and np.array_equal(ref[:, [0, 1, 4, 5]], rows[:, [0, 1, 4, 5]])
            entry["identical_to_reference"] = bool(same)
        else:
            checked = check_faults(s, rows, expected.get(s, []))
            timing[mode][s]["hand_alone_ms"] = [f.pop("hand_alone_ms") for f in checked]
            entry["faults"] = checked
        report[mode][s] = entry
        print(s, mode, json.dumps({k: v for k, v in entry.items() if k != "faults"}))
    keys = ("attempts", "reached_first_try", "held_through_rest", "let_go_during_attempt",
            "moved_on_its_own_in_rest", "decisions", "late_or_missing")
    for mode in ("clean", "faults", "nowatchdog", "raw"):
        if report[mode]:
            tot = {k: sum(v["metrics"][k] for v in report[mode].values()) for k in keys}
            tot["subjects"] = len(report[mode])
            tot["decoder_kills"] = sum(v["events"][2] for v in report[mode].values())
            if mode == "clean":
                tot["identical_to_reference"] = sum(v["identical_to_reference"] for v in report[mode].values())
            report[mode + "_totals"] = tot
            print(mode, "totals", json.dumps(tot))
    for mode in ("faults", "nowatchdog", "raw"):
        fl = [f for v in report[mode].values() for f in v.get("faults", [])]
        if fl:
            by = {}
            for f in fl:
                d = by.setdefault(f["kind"], {"planted": 0, "held": 0, "decoder_back": 0})
                d["planted"] += 1
                d["held"] += f["held"]
                d["decoder_back"] += f["decoder_back"]
            report[mode + "_summary"] = by
            print(mode, json.dumps(by))
    (logs / "report.json").write_text(json.dumps(report, indent=1))
    (logs / "timing.json").write_text(json.dumps(timing, indent=1))


if __name__ == "__main__":
    main()
