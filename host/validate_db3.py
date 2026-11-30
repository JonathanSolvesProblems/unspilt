"""Validate the grip decoder and controller on Ninapro DB3 (11 transradial amputees).

Protocol (Atzori et al. 2014): per subject, train on repetitions 1, 3, 4, 6 and test on
2 and 5. Decoder: per-channel time-domain features, shrinkage LDA. Controller: the hold
rule in controller.py. Everything is scored against the movement the amputee was asked
to make (Ninapro's relabelled "restimulus"), which I did not author.

Per held-out attempt we record whether the hand reached the intended grip, how long that
took from movement onset, and whether it let go or switched before the attempt ended.
In the rest that follows a grip, any grip change is the hand moving on its own.
"""
from __future__ import annotations

import argparse
import json
import sys
import time
from pathlib import Path

import numpy as np
from sklearn.discriminant_analysis import LinearDiscriminantAnalysis
from sklearn.preprocessing import StandardScaler

sys.path.insert(0, str(Path(__file__).parent))
from controller import GripController, RawController  # noqa: E402
from features import extract, rest_threshold, window_starts  # noqa: E402
from ninapro import FS, GRIP_NAMES, GRIP_ORDER, TEST_REPS, TRAIN_REPS, load_subject  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
OPEN, POWER = 1, 2  # indices into GRIP_ORDER


def segments(mask: np.ndarray):
    """Yield (start, end) of runs where mask is True; end is exclusive."""
    d = np.diff(np.concatenate(([0], mask.astype(np.int8), [0])))
    return list(zip(np.flatnonzero(d == 1), np.flatnonzero(d == -1)))


def run_subject(path: Path, subject: int, win_ms: int, step_ms: int, ctrl_kw: dict,
                rest_cap: float, ar: bool = False, seed: int = 0) -> dict:
    rec = load_subject(path, subject)
    emg, lab, rep = rec.emg, rec.label, rec.rep
    win, step = win_ms * FS // 1000, step_ms * FS // 1000
    present = [m for m in GRIP_ORDER if m == 0 or np.any(lab == m)]
    cls_of = {m: GRIP_ORDER.index(m) for m in present}

    # Rest noise threshold from training-repetition rest only.
    train_any = np.isin(rep, TRAIN_REPS)
    rest_train_idx = np.flatnonzero((lab == 0))[: FS * 60]  # first minute of rest
    thr = rest_threshold(emg[rest_train_idx])

    starts = window_starts(len(lab), win, step)
    ends = starts + win - 1
    y_end = lab[ends]
    r_end = rep[ends]
    pure = lab[starts] == y_end  # window lies inside one segment

    sel_cls = np.isin(y_end, present)
    # Rest windows have rerepetition 0; assign them to train or test by the repetition
    # of the movement that preceded them.
    prev_rep = np.maximum.accumulate(np.where(rep > 0, rep, 0))  # last nonzero rep seen
    owner = np.where(r_end > 0, r_end, prev_rep[ends])
    is_train = np.isin(owner, TRAIN_REPS) & sel_cls & pure
    is_test = np.isin(owner, TEST_REPS)

    rng = np.random.default_rng(seed)
    tr = np.flatnonzero(is_train)
    rest_tr = tr[y_end[tr] == 0]
    move_tr = tr[y_end[tr] != 0]
    n_rest = int(rest_cap * len(move_tr) / max(1, len(present) - 1))
    if len(rest_tr) > n_rest:
        rest_tr = rng.choice(rest_tr, n_rest, replace=False)
    tr = np.sort(np.concatenate([rest_tr, move_tr]))

    t0 = time.perf_counter()
    X_tr = extract(emg, starts[tr], win, thr, ar)
    y_tr = np.array([cls_of[m] for m in y_end[tr]])
    scaler = StandardScaler().fit(X_tr)
    lda = LinearDiscriminantAnalysis(solver="lsqr", shrinkage="auto").fit(scaler.transform(X_tr), y_tr)

    # Decode every window of the whole recording (the stream the hand would see).
    X_all = extract(emg, starts, win, thr, ar)
    proba = lda.predict_proba(scaler.transform(X_all))
    pred = lda.classes_[np.argmax(proba, axis=1)]
    conf = np.max(proba, axis=1)
    decode_s = time.perf_counter() - t0

    # Per-window accuracy on held-out windows of the grip vocabulary.
    te_w = is_test & sel_cls & pure
    y_te = np.array([cls_of[m] for m in y_end[te_w]])
    win_acc = float(np.mean(pred[te_w] == y_te)) if y_te.size else float("nan")

    # Controller over held-out attempts.
    attempts, rest_after = [], []
    for g in present:
        if g == 0:
            continue
        for s, e in segments((lab == g) & np.isin(rep, TEST_REPS)):
            target = cls_of[g]
            ctrl_hold = GripController(**ctrl_kw)
            ctrl_raw = RawController()
            start_grip = POWER if target == OPEN else OPEN
            ctrl_hold.reset(start_grip)
            ctrl_raw.reset(start_grip)
            # Decisions whose window ends inside the attempt, then the following rest.
            nxt = np.flatnonzero(lab[e:] != 0)
            rest_end = e + (nxt[0] if nxt.size else len(lab) - e)
            idx = np.flatnonzero((ends >= s) & (ends < rest_end))
            res = {}
            for name, c in (("hold", ctrl_hold), ("raw", ctrl_raw)):
                reached_at, left, wrong_first, self_moves = None, False, False, 0
                for i in idx:
                    changed = c.step(int(pred[i]), float(conf[i]))
                    in_attempt = ends[i] < e
                    if in_attempt:
                        if reached_at is None:
                            if c.grip == target:
                                reached_at = ends[i]
                            elif changed:
                                wrong_first = True
                        elif c.grip != target:
                            left = True
                    elif changed:
                        self_moves += 1
                res[name] = {
                    "reached": reached_at is not None,
                    "latency_ms": None if reached_at is None else (reached_at - s) * 1000.0 / FS,
                    "wrong_first": wrong_first,
                    "let_go": left,
                    "rest_self_moves": self_moves,
                    "held_through_rest": reached_at is not None and not left and self_moves == 0,
                }
            attempts.append({"grip": GRIP_NAMES[target], **res})

    def summarise(key: str) -> dict:
        a = [x[key] for x in attempts]
        lat = [x["latency_ms"] for x in a if x["latency_ms"] is not None]
        return {
            "attempts": len(a),
            "reached": sum(x["reached"] for x in a),
            "reached_first_try": sum(x["reached"] and not x["wrong_first"] for x in a),
            "let_go_during_attempt": sum(x["let_go"] for x in a),
            "moved_on_its_own_in_rest": sum(x["rest_self_moves"] > 0 for x in a),
            "held_through_rest": sum(x["held_through_rest"] for x in a),
            "median_latency_ms": float(np.median(lat)) if lat else None,
        }

    return {
        "subject": subject,
        "channels": rec.channels,
        "grips_scored": [GRIP_NAMES[cls_of[m]] for m in present],
        "train_windows": int(len(tr)),
        "window_accuracy": win_acc,
        "hold": summarise("hold"),
        "raw": summarise("raw"),
        "decode_seconds_host": decode_s,
        "attempts": attempts,
    }


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--data", default=str(ROOT / "data" / "ninapro_db3"))
    ap.add_argument("--subjects", default="1-11")
    ap.add_argument("--win-ms", type=int, default=150)
    ap.add_argument("--step-ms", type=int, default=50)
    ap.add_argument("--k-close", type=int, default=2)
    ap.add_argument("--k-open", type=int, default=4)
    ap.add_argument("--theta-close", type=float, default=0.6)
    ap.add_argument("--theta-open", type=float, default=0.7)
    ap.add_argument("--ar", action="store_true")
    ap.add_argument("--rest-cap", type=float, default=1.0)
    ap.add_argument("--out", default=str(ROOT / "results" / "validation_db3.json"))
    a = ap.parse_args()
    lo, hi = (int(x) for x in a.subjects.split("-")) if "-" in a.subjects else (int(a.subjects),) * 2
    # paths relative to the repository: absolute ones carry the builder's folders
    def rel(p: str) -> str:
        q = Path(p).resolve()
        return q.relative_to(ROOT).as_posix() if q.is_relative_to(ROOT) else q.name
    out = {"config": {**vars(a), "data": rel(a.data), "out": rel(a.out)}, "subjects": []}
    for s in range(lo, hi + 1):
        ctrl_kw = dict(k_close=a.k_close, k_open=a.k_open, theta_close=a.theta_close, theta_open=a.theta_open)
        r = run_subject(Path(a.data) / f"s{s}_0.zip", s, a.win_ms, a.step_ms, ctrl_kw, a.rest_cap, a.ar)
        out["subjects"].append(r)
        h, w = r["hold"], r["raw"]
        print(f"s{s:2d} ch={r['channels']:2d} win_acc={r['window_accuracy']:.3f} | hold: reached "
              f"{h['reached']}/{h['attempts']} first-try {h['reached_first_try']} let-go {h['let_go_during_attempt']} "
              f"self-move {h['moved_on_its_own_in_rest']} held {h['held_through_rest']} med {h['median_latency_ms']} ms"
              f" | raw: reached {w['reached']} let-go {w['let_go_during_attempt']} self-move {w['moved_on_its_own_in_rest']}"
              f" held {w['held_through_rest']}", flush=True)
    tot = lambda key, f: sum(r[key][f] for r in out["subjects"])  # noqa: E731
    out["total"] = {key: {f: tot(key, f) for f in ("attempts", "reached", "reached_first_try",
                                                    "let_go_during_attempt", "moved_on_its_own_in_rest",
                                                    "held_through_rest")} for key in ("hold", "raw")}
    lats = [x["hold"]["latency_ms"] for r in out["subjects"] for x in r["attempts"] if x["hold"]["latency_ms"] is not None]
    out["total"]["hold"]["median_latency_ms"] = float(np.median(lats)) if lats else None
    out["total"]["mean_window_accuracy"] = float(np.mean([r["window_accuracy"] for r in out["subjects"]]))
    print("TOTAL", json.dumps(out["total"]))
    Path(a.out).parent.mkdir(parents=True, exist_ok=True)
    Path(a.out).write_text(json.dumps(out, indent=1))


if __name__ == "__main__":
    main()
