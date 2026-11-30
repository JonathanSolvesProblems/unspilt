"""Compare two decision logs row by row: the same window ends, classes and grips, and
confidences within 1e-9. Prints one line; exit status 1 on any difference."""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from score import read_log  # noqa: E402


def main(ref_path: str, got_path: str, tol: float = 1e-9) -> int:
    ref, got = read_log(Path(ref_path)), read_log(Path(got_path))
    name = Path(got_path).name
    if ref.shape != got.shape:
        print(f"{name}: MISMATCH rows {len(ref)} vs {len(got)}")
        return 1
    bad_int = (ref[:, [0, 1, 3, 4, 5]] != got[:, [0, 1, 3, 4, 5]]).any(axis=1)
    dconf = abs(ref[:, 2] - got[:, 2])
    bad = bad_int | (dconf > tol)
    if bad.any():
        i = int(bad.argmax())
        print(f"{name}: MISMATCH {int(bad.sum())} of {len(ref)} rows; first at row {i}: ref {ref[i].tolist()} got {got[i].tolist()}")
        return 1
    print(f"{name}: identical ({len(ref)} decisions, max conf difference {dconf.max():.2e})")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1], sys.argv[2], float(sys.argv[3]) if len(sys.argv) > 3 else 1e-9))
