#!/usr/bin/env bash
# The on-device trainer must produce the decoder the laptop produces: train each subject's
# model in C from its calibration stream, run it over the held-out stream, and require the
# same decisions as the Python reference (scikit-learn model).
#   scripts/check_trainer.sh build/host
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
bin="${1:-$root/build/host}"
out="$root/build/trainer"
mkdir -p "$out"
py="${PYTHON:-python3}"
read -r win step < <("$py" -c "import json;b=json.load(open('$root/results/tuning.json'))['best'];print(b['win_ms']*2, b['step_ms']*2)")
fail=0
for t in "$root"/streams/s*_train.unsp; do
  s="$(basename "$t" _train.unsp)"
  "$bin/train_model" "$t" "$out/$s.ulda" "$win" "$step" >/dev/null
  "$bin/offline_replay" "$out/$s.ulda" "$root/streams/$s.unsp" "$out/$s.csv"
  if ! "$py" "$root/host/compare_logs.py" "$root/results/reference/$s.csv" "$out/$s.csv" 1e-6; then
    fail=1
  fi
done
exit $fail
