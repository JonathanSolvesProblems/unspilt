"""The exact odds that one planted "garbage" failure moves the hand.

The garbage failure (src/decoder/decoder.c) sends n decisions whose class is drawn uniformly
from -1 to GRIP_COUNT (nine values, two of them out of range) at confidence 1.0. The grip rule
(src/common/grip_controller.c, grip_ctrl_step) sees each one:

  - out of range, rest, or (for an open hand) open: the agreeing count starts over;
  - an open hand closes after k_close agreeing grips in a row;
  - a held grip lets go after k_open "open" decisions in a row.

So random garbage can close an open hand by chance, and it can open a held grip with far
smaller odds. This walks every sequence exactly (a small state machine, no sampling).

  python host/garbage_odds.py            # the tuned rule in results/tuning.json, n = 20
"""
from __future__ import annotations

import json
from fractions import Fraction
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GRIP_COUNT = 7                     # rest, open, power, tripod, pinch, lateral, point
VALUES = list(range(-1, GRIP_COUNT + 1))
REST, OPEN = 0, 1


def p_open_hand_closes(n: int, k_close: int) -> Fraction:
    """Starting open with no pending grip: chance that n garbage decisions close the hand."""
    p = Fraction(1, len(VALUES))
    states = {(-1, 0): Fraction(1)}            # (pending grip, agreeing count) -> probability
    closed = Fraction(0)
    for _ in range(n):
        nxt: dict[tuple[int, int], Fraction] = {}
        for (pend, cnt), w in states.items():
            for c in VALUES:
                if c < 0 or c >= GRIP_COUNT or c in (REST, OPEN):
                    key = (-1, 0)
                elif c == pend:
                    key = (c, cnt + 1)
                else:
                    key = (c, 1)
                if key[1] >= k_close:
                    closed += w * p
                else:
                    nxt[key] = nxt.get(key, 0) + w * p
        states = nxt
    return closed


def p_held_grip_lets_go(n: int, k_open: int) -> Fraction:
    """Holding a grip: chance that n garbage decisions open it (k_open "open" in a row)."""
    p = Fraction(1, len(VALUES))
    states = {0: Fraction(1)}
    opened = Fraction(0)
    for _ in range(n):
        nxt: dict[int, Fraction] = {}
        for cnt, w in states.items():
            # one value of the nine is "open"; every other one starts the count over
            if cnt + 1 >= k_open:
                opened += w * p
            else:
                nxt[cnt + 1] = nxt.get(cnt + 1, 0) + w * p
            nxt[0] = nxt.get(0, 0) + w * (1 - p)
        states = nxt
    return opened


def main() -> None:
    best = json.loads((ROOT / "results" / "tuning.json").read_text())["best"]
    n = 20
    close = p_open_hand_closes(n, best["k_close"])
    let_go = p_held_grip_lets_go(n, best["k_open"])
    print(f"rule: close after {best['k_close']} agreeing, let go after {best['k_open']} open; {n} garbage decisions")
    print(f"open hand closes:  {float(close):.4f}  (about 1 in {round(1 / float(close))})")
    print(f"held grip lets go: {float(let_go):.7f}  (about 1 in {round(1 / float(let_go)):,})")


if __name__ == "__main__":
    main()
