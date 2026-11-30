"""Choose decoder timing and controller thresholds without touching the test repetitions.

Inner split per subject: train on repetitions 1, 3, 4; validate on repetition 6. The
grid and the selection rule are fixed here, before the test repetitions (2, 5) are used:
maximise attempts held through attempt and rest, summed over all 11 subjects; ties go to
the lower median onset-to-grip time. The winner is written to results/tuning.json and
then evaluated once on the test repetitions by validate_db3.py.
"""
from __future__ import annotations

import itertools
import json
import sys
import time
from pathlib import Path

import numpy as np
from sklearn.discriminant_analysis import LinearDiscriminantAnalysis
from sklearn.preprocessing import StandardScaler

sys.path.insert(0, str(Path(__file__).parent))
from controller import GripController  # noqa: E402
from features import extract, rest_threshold, window_starts  # noqa: E402
from ninapro import FS, GRIP_ORDER, load_subject  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
INNER_TRAIN, INNER_VAL = (1, 3, 4), (6,)
WINDOWS_MS = (150, 200)
STEPS_MS = (25, 50)
K_CLOSE = (2, 3, 4)
K_OPEN = (3, 4, 6)
THETA_CLOSE = (0.5, 0.6, 0.7)
THETA_OPEN = (0.6, 0.7, 0.8)
OPEN, POWER = 1, 2


def runs(mask):
    d = np.diff(np.concatenate(([0], mask.astype(np.int8), [0])))
    return list(zip(np.flatnonzero(d == 1), np.flatnonzero(d == -1)))


def decode(rec, win_ms, step_ms, train_reps):
    emg, lab, rep = rec.emg, rec.label, rec.rep
    win, step = win_ms * FS // 1000, step_ms * FS // 1000
    present = [m for m in GRIP_ORDER if m == 0 or np.any(lab == m)]
    gidx = {m: GRIP_ORDER.index(m) for m in present}
    starts = window_starts(len(lab), win, step)
    ends = starts + win - 1
    y_end, r_end = lab[ends], rep[ends]
    pure = lab[starts] == y_end
    prev_rep = np.maximum.accumulate(np.where(rep > 0, rep, 0))
    owner = np.where(r_end > 0, r_end, prev_rep[ends])
    tr = np.flatnonzero(np.isin(owner, train_reps) & np.isin(y_end, present) & pure)
    rest_tr, move_tr = tr[y_end[tr] == 0], tr[y_end[tr] != 0]
    n_rest = int(len(move_tr) / max(1, len(present) - 1))
    if len(rest_tr) > n_rest:
        rest_tr = np.random.default_rng(0).choice(rest_tr, n_rest, replace=False)
    tr = np.sort(np.concatenate([rest_tr, move_tr]))
    thr = rest_threshold(emg[np.flatnonzero(lab == 0)[: FS * 60]])
    # Only windows that the controller will see in the scored segments, plus training.
    X_all = extract(emg, starts, win, thr)
    sc = StandardScaler().fit(X_all[tr])
    lda = LinearDiscriminantAnalysis(solver="lsqr", shrinkage="auto").fit(
        sc.transform(X_all[tr]), np.array([gidx[m] for m in y_end[tr]]))
    p = lda.predict_proba(sc.transform(X_all))
    return ends, lda.classes_[p.argmax(1)], p.max(1), present, gidx


def simulate(rec, ends, pred, conf, present, gidx, reps, kw):
    lab, rep = rec.label, rec.rep
    held = reached = let_go = self_moved = 0
    lats = []
    for g in present:
        if g == 0:
            continue
        for s, e in runs((lab == g) & np.isin(rep, reps)):
            target = gidx[g]
            c = GripController(**kw)
            c.reset(POWER if target == OPEN else OPEN)
            nxt = np.flatnonzero(lab[e:] != 0)
            rest_end = e + (nxt[0] if nxt.size else len(lab) - e)
            idx = np.flatnonzero((ends >= s) & (ends < rest_end))
            r_at, left, moves = None, False, 0
            for i in idx:
                ch = c.step(int(pred[i]), float(conf[i]))
                if ends[i] < e:
                    if r_at is None and c.grip == target:
                        r_at = ends[i]
                    elif r_at is not None and c.grip != target:
                        left = True
                elif ch:
                    moves += 1
            reached += r_at is not None
            let_go += left
            self_moved += moves > 0
            held += r_at is not None and not left and moves == 0
            if r_at is not None:
                lats.append((r_at - s) * 1000 / FS)
    return held, reached, let_go, self_moved, lats


def main():
    grid = list(itertools.product(K_CLOSE, K_OPEN, THETA_CLOSE, THETA_OPEN))
    acc = {}
    for s in range(1, 12):
        t0 = time.time()
        rec = load_subject(ROOT / "data" / "ninapro_db3" / f"s{s}_0.zip", s)
        for win_ms, step_ms in itertools.product(WINDOWS_MS, STEPS_MS):
            ends, pred, conf, present, gidx = decode(rec, win_ms, step_ms, INNER_TRAIN)
            for kc, ko, tc, to in grid:
                kw = dict(k_close=kc, k_open=ko, theta_close=tc, theta_open=to)
                h, rc, lg, sm, la = simulate(rec, ends, pred, conf, present, gidx, INNER_VAL, kw)
                key = (win_ms, step_ms, kc, ko, tc, to)
                a = acc.setdefault(key, {"held": 0, "reached": 0, "let_go": 0, "self_moved": 0, "lats": []})
                a["held"] += h
                a["reached"] += rc
                a["let_go"] += lg
                a["self_moved"] += sm
                a["lats"] += la
        del rec
        print(f"s{s}: {time.time()-t0:.0f}s", flush=True)
    results = []
    for (win_ms, step_ms, kc, ko, tc, to), a in acc.items():
        results.append({"win_ms": win_ms, "step_ms": step_ms, "k_close": kc, "k_open": ko,
                        "theta_close": tc, "theta_open": to, "held": a["held"],
                        "reached": a["reached"], "let_go": a["let_go"], "self_moved": a["self_moved"],
                        "median_latency_ms": float(np.median(a["lats"])) if a["lats"] else 1e9})
    best = max(results, key=lambda r: (r["held"], -r["median_latency_ms"]))
    out = {"rule": "max held on inner validation (rep 6), tie -> lower median latency",
           "inner_train": INNER_TRAIN, "inner_val": INNER_VAL, "best": best, "all": results}
    (ROOT / "results" / "tuning.json").write_text(json.dumps(out, indent=1))
    print("BEST", json.dumps(best))


if __name__ == "__main__":
    main()
