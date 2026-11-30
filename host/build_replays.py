"""Write the web view's recordings (web/replay/) from the QNX runs in results/qnx/.

Every amputee's run with the planted decoder failures, plus amputee 1 in the other three
modes for comparison, and web/replay/index.json listing them in that order.

  python host/build_replays.py
"""
from __future__ import annotations

import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from make_replay import build, write  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
LOGS = ROOT / "results" / "qnx"
OUT = ROOT / "web" / "replay"
SOURCE = "Ninapro DB3 amputee {n}, held-out grips, replayed on QNX 8.0"
TITLES = {
    "faults": "Amputee {n} on QNX, with planted decoder failures",
    "clean": "Amputee {n} on QNX, no failures",
    "raw": "Amputee {n}, acting on every decision (comparison)",
    "nowatchdog": "Amputee {n}, watchdog off (comparison)",
}
FIRST = 1   # the default: 58 s, and its four failures all land in a closed grip by 50 s


def main() -> None:
    picks = [(FIRST, "faults")] + [(n, "faults") for n in range(1, 12) if n != FIRST]
    picks += [(FIRST, m) for m in ("clean", "raw", "nowatchdog")]
    index = []
    for n, mode in picks:
        name = f"s{n}-{mode}"
        log = LOGS / f"{name}.csv"
        if not log.exists():
            print("missing", log)
            continue
        title = TITLES[mode].format(n=n)
        out = build(log, ROOT / "streams" / f"s{n}.unsp", title, SOURCE.format(n=n))
        out["mode"] = mode   # the view words "ignored" differently when the hand acts on everything
        write(out, OUT / f"{name}.json")
        index.append({"file": name, "title": title})
    (OUT / "index.json").write_text(json.dumps({"recordings": index}, indent=1))
    print(len(index), "recordings")


if __name__ == "__main__":
    main()
