"""Write the pre-registered fault plan (faults/sN.txt) and its expected outcomes
(faults/expected.json) from the Python reference logs, before any fault run.

For every held-out attempt where the reference hand reached the intended grip and held it
through the rest that followed, one decoder fault fires 0.5 s after the grip closed.
Kinds rotate: crash, hang, garbage (20 decisions of random classes at confidence 1.0),
late (10 decisions sent 200 ms late). Expected outcome for every planted fault: the hand
keeps that grip until the attempt's rest ends, exactly as in the fault-free reference.
"""
from __future__ import annotations

import json
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).parent))
from score import read_log  # noqa: E402
from stream import Stream  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
KINDS = ["crash", "hang", "garbage 20", "late 10 200"]
DELAY_S = 0.5


def main() -> None:
    out_dir = ROOT / "faults"
    out_dir.mkdir(exist_ok=True)
    expected, k = {}, 0
    for ref in sorted((ROOT / "results" / "reference").glob("s*.csv"), key=lambda p: int(p.stem[1:])):
        s = ref.stem
        st = Stream.load(ROOT / "streams" / f"{s}.unsp")
        log = read_log(ref)
        ends, grip, changed = log[:, 0].astype(int), log[:, 4].astype(int), log[:, 5].astype(bool)
        ev = np.flatnonzero(st.event > 0)
        bounds = list(ev) + [len(st.truth)]
        lines, exp = [], []
        for a, start in enumerate(ev):
            seg_end = bounds[a + 1]
            target = int(st.truth[start])
            sel = np.flatnonzero((ends >= start) & (ends < seg_end))
            reach = [i for i in sel if grip[i] == target]
            if not reach:
                continue
            r0 = reach[0]
            after = sel[sel > r0]
            if any(changed[i] for i in after):
                continue            # reference did not hold through: no fault planted here
            at = int(ends[r0] + DELAY_S * st.fs)
            if at >= seg_end - st.fs * 0.5:
                continue            # not enough rest left to see the outcome
            kind = KINDS[k % len(KINDS)]
            k += 1
            lines.append(f"{at} {kind}")
            exp.append({"attempt": a, "fault_at": at, "kind": kind.split()[0],
                        "grip": target, "rest_ends": int(seg_end),
                        "expected": "grip held until rest_ends"})
        (out_dir / f"{s}.txt").write_text("# end_sample kind [n] [ms]\n" + "\n".join(lines) + "\n")
        expected[s] = exp
        print(f"{s}: {len(lines)} faults")
    (out_dir / "expected.json").write_text(json.dumps(expected, indent=1))
    print("total", sum(len(v) for v in expected.values()))


if __name__ == "__main__":
    main()
