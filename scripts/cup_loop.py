"""The recording behind the cup shot: one held-out power attempt, then the same person's own
"open" attempt, cut from streams/sN.unsp and played on a loop by start_replay.sh.

The replay's "the wearer opens the hand before this attempt" mark stays on the power attempt
only, so the hand lets go of the cup only when the person's own open signal says so.

Before writing the loop, it checks it with the Python reference: the loop played three times
back to back, at 20 window alignments (the decoder's 50 ms windows can start anywhere in the
recording, for example after a restart). It prints how often every pass goes
open -> power -> open and nothing else.

  python scripts/cup_loop.py 9 0 0 streams/s9cup.unsp
      (amputee, which held-out power attempt, which held-out open attempt)
  ssh -t qnxuser@<pi> "sudo UNSPILT_STREAM=/data/unspilt/streams/s9cup.unsp /data/unspilt/start_replay.sh s9 pca9685"
"""
from __future__ import annotations

import json
import sys
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "host"))
import export  # noqa: E402
from model import Model  # noqa: E402
from stream import Stream  # noqa: E402

POWER, OPEN = 2, 1


def attempts(st: Stream, grip: int) -> list[tuple[int, int]]:
    marks = list(np.flatnonzero(st.event)) + [len(st.truth)]
    return [(a, b) for a, b in zip(marks[:-1], marks[1:])
            if sorted({int(x) for x in st.truth[a:b] if x not in (0, 255)}) == [grip]]


def clean_passes(st: Stream, loop: np.ndarray, ev: np.ndarray, model: Model) -> int:
    fs, ok = st.fs, 0
    for off in range(0, 100, 5):
        lead = loop[-(2 * fs + off):]                       # the end of the loop, as after a wrap
        idx = np.concatenate([lead] + [loop] * 3)
        e = np.concatenate([np.zeros(len(lead), dtype=ev.dtype)] + [ev] * 3)
        rows = export.reference_log(model, Stream(st.q[idx], st.volts_per_lsb, fs, st.truth[idx], e, st.rep[idx]))
        g = rows[rows[:, 0] >= len(lead), 4].astype(int)
        seq = [int(g[0])] + [int(x) for i, x in enumerate(g[1:], 1) if x != g[i - 1]]
        ok += seq[:6] == [OPEN, POWER, OPEN, POWER, OPEN, POWER]
    return ok


def main() -> None:
    s, pi, oi, dst = int(sys.argv[1]), int(sys.argv[2]), int(sys.argv[3]), Path(sys.argv[4])
    best = json.loads((ROOT / "results" / "tuning.json").read_text())["best"]
    export.CTRL.update({k: best[k] for k in export.CTRL if k in best})
    st = Stream.load(ROOT / "streams" / f"s{s}.unsp")
    model = Model.load(ROOT / "models" / f"s{s}.ulda")
    pa, pb = attempts(st, POWER)[pi]
    oa, ob = attempts(st, OPEN)[oi]
    loop = np.concatenate([np.arange(pa, pb), np.arange(oa, ob)])
    ev = st.event[loop].copy()
    ev[pb - pa:] = 0
    ok = clean_passes(st, loop, ev, model)
    print(f"amputee {s}: power {pa / st.fs:.1f}-{pb / st.fs:.1f} s + open {oa / st.fs:.1f}-{ob / st.fs:.1f} s, "
          f"loop {len(loop) / st.fs:.1f} s; open -> power -> open on every pass at {ok} of 20 alignments")
    Stream(st.q[loop], st.volts_per_lsb, st.fs, st.truth[loop], ev, st.rep[loop]).save(dst)
    print("wrote", dst)


if __name__ == "__main__":
    main()
