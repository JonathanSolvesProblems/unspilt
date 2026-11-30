"""Export, per Ninapro DB3 amputee: the trained decoder (models/sN.ulda), the held-out
replay stream (streams/sN.unsp), and the Python reference decision log
(results/reference/sN.csv) that the C code and the QNX run must reproduce.

Training uses repetitions 1, 3, 4, 6 of the six grips plus rest; the stream holds every
held-out attempt (repetitions 2 and 5) with 1 s of the rest before it and the rest after it.
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).parent))
from controller import OPEN, GripController  # noqa: E402
from features import extract, window_starts  # noqa: E402
from model import Model, train_from_stream  # noqa: E402
from ninapro import FS, GRIP_ORDER, TEST_REPS, TRAIN_REPS, load_subject  # noqa: E402
from score import score  # noqa: E402
from stream import OTHER, Stream, quantize  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
POWER = 2
CTRL = dict(k_close=2, k_open=4, theta_close=0.6, theta_open=0.7)


def runs(mask: np.ndarray):
    d = np.diff(np.concatenate(([0], mask.astype(np.int8), [0])))
    return list(zip(np.flatnonzero(d == 1), np.flatnonzero(d == -1)))


def segment_stream(q, vpl, lab, rep, gidx, reps, with_events: bool) -> Stream:
    """Every attempt of the grip vocabulary in the given repetitions, with 1 s of the rest
    before it and the rest after it, in recording order."""
    pieces = []
    for g, gi in gidx.items():
        if g == 0:
            continue
        for s, e in runs((lab == g) & np.isin(rep, reps)):
            lead = max(0, s - FS)
            nxt = np.flatnonzero(lab[e:] != 0)
            tail = e + (nxt[0] if nxt.size else len(lab) - e)
            pieces.append((s, lead, tail, gi))
    pieces.sort()
    qs, tr_l, ev_l, rp_l = [], [], [], []
    for s, lead, tail, gi in pieces:
        seg_lab = lab[lead:tail]
        truth = np.full(tail - lead, OTHER, np.uint8)
        for m, k in gidx.items():
            truth[seg_lab == m] = k
        ev = np.zeros(tail - lead, np.uint8)
        if with_events:
            ev[s - lead] = 1 + (POWER if gi == OPEN else OPEN)
        qs.append(q[lead:tail]); tr_l.append(truth); ev_l.append(ev)
        rp_l.append(rep[lead:tail].astype(np.uint8))
    return Stream(np.concatenate(qs), vpl, FS, np.concatenate(tr_l), np.concatenate(ev_l), np.concatenate(rp_l))


def build(subject: int, data: Path, win_ms: int, step_ms: int):
    rec = load_subject(data / f"s{subject}_0.zip", subject)
    q, vpl = quantize(rec.emg)
    lab, rep = rec.label, rec.rep
    win, step = win_ms * FS // 1000, step_ms * FS // 1000
    present = [m for m in GRIP_ORDER if m == 0 or np.any(lab == m)]
    gidx = {m: GRIP_ORDER.index(m) for m in present}
    # The calibration session (training repetitions) and the held-out test session.
    train_st = segment_stream(q, vpl, lab, rep, gidx, TRAIN_REPS, with_events=False)
    test_st = segment_stream(q, vpl, lab, rep, gidx, TEST_REPS, with_events=True)
    model, _ = train_from_stream(train_st, win, step)
    return model, test_st, train_st


def reference_log(model: Model, st: Stream) -> np.ndarray:
    """Decide every step over the stream, exactly as decoder + handd do on QNX."""
    emg = st.emg
    starts = window_starts(len(st.truth), model.win, model.step)
    ends = starts + model.win - 1
    X = extract(emg, starts, model.win, model.thr)
    cls, conf = model.decide(X)
    ctrl = GripController(**CTRL)
    rows, prev = [], -1
    ev_idx = np.flatnonzero(st.event > 0)
    for i, e in enumerate(ends):
        hit = ev_idx[(ev_idx > prev) & (ev_idx <= e)]
        if hit.size:
            ctrl.reset(int(st.event[hit[-1]]) - 1)
        changed = ctrl.step(int(cls[i]), float(conf[i]), True)
        rows.append((int(e), int(cls[i]), float(conf[i]), 1, ctrl.grip, int(changed)))
        prev = e
    return np.array(rows, dtype=np.float64)


def write_log(rows: np.ndarray, path: Path) -> None:
    with open(path, "w", newline="\n") as f:
        f.write("end_sample,cls,conf,on_time,grip,changed\n")
        for r in rows:
            f.write(f"{int(r[0])},{int(r[1])},{r[2]:.12f},{int(r[3])},{int(r[4])},{int(r[5])}\n")


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--data", default=str(ROOT / "data" / "ninapro_db3"))
    ap.add_argument("--subjects", default="1-11")
    ap.add_argument("--win-ms", type=int, default=None)
    ap.add_argument("--step-ms", type=int, default=None)
    ap.add_argument("--untuned", action="store_true", help="ignore results/tuning.json")
    a = ap.parse_args()
    tuning = ROOT / "results" / "tuning.json"
    best = json.loads(tuning.read_text())["best"] if tuning.exists() and not a.untuned else {}
    a.win_ms = a.win_ms or best.get("win_ms", 150)
    a.step_ms = a.step_ms or best.get("step_ms", 50)
    for k in CTRL:
        CTRL[k] = best.get(k, CTRL[k])
    lo, hi = (int(x) for x in a.subjects.split("-")) if "-" in a.subjects else (int(a.subjects),) * 2
    for d in ("models", "streams", "results/reference"):
        (ROOT / d).mkdir(parents=True, exist_ok=True)
    # the data path relative to the repository: an absolute one carries the builder's folders
    data = Path(a.data).resolve()
    data_rel = data.relative_to(ROOT).as_posix() if data.is_relative_to(ROOT) else data.name
    summary = {"config": {**vars(a), "data": data_rel, "controller": CTRL}, "subjects": {}}
    for s in range(lo, hi + 1):
        model, st, train_st = build(s, Path(a.data), a.win_ms, a.step_ms)
        model.save(ROOT / "models" / f"s{s}.ulda")
        st.save(ROOT / "streams" / f"s{s}.unsp")
        train_st.save(ROOT / "streams" / f"s{s}_train.unsp")
        rows = reference_log(Model.load(ROOT / "models" / f"s{s}.ulda"), Stream.load(ROOT / "streams" / f"s{s}.unsp"))
        write_log(rows, ROOT / "results" / "reference" / f"s{s}.csv")
        r = score(st, rows)
        r.pop("per_attempt")
        summary["subjects"][s] = r
        print(f"s{s:2d} {len(st.truth)/FS:6.1f} s stream, {json.dumps(r)}", flush=True)
    keys = ("attempts", "reached", "reached_first_try", "let_go_during_attempt",
            "moved_on_its_own_in_rest", "held_through_rest")
    summary["total"] = {k: sum(v[k] for v in summary["subjects"].values()) for k in keys}
    print("TOTAL", json.dumps(summary["total"]))
    (ROOT / "results" / "reference" / "summary.json").write_text(json.dumps(summary, indent=1))


if __name__ == "__main__":
    main()
