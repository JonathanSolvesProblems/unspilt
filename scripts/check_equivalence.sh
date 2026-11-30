#!/usr/bin/env bash
# Run a C decision log generator over every exported stream and compare it with the
# Python reference log (results/reference/sN.csv). Exit 1 on any mismatch.
#   scripts/check_equivalence.sh build/host/offline_replay [out_dir]
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
bin="$1"
out="${2:-$root/build/equivalence}"
mkdir -p "$out"
py="${PYTHON:-python3}"
fail=0
for m in "$root"/models/s*.ulda; do
  s="$(basename "$m" .ulda)"
  "$bin" "$m" "$root/streams/$s.unsp" "$out/$s.csv"
  if ! "$py" "$root/host/compare_logs.py" "$root/results/reference/$s.csv" "$out/$s.csv"; then
    fail=1
  fi
done
exit $fail
