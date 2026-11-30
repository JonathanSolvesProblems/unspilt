#!/usr/bin/env bash
# The on-device trainer, run on QNX: for each amputee, train the decoder on the QEMU target
# from the calibration stream (train_model, the code calibrate uses), replay the held-out
# stream through it there (offline_replay), and require the Python reference's decisions
# (the scikit-learn model) row for row. scripts/check_trainer.sh does the same on the host.
#
#   QNX_IMAGE=~/unspilt-image scripts/qemu_trainer.sh [s1 s2 ...]
#
# Needs the evaluation image running (see scripts/qemu_eval.sh). Logs: results/qnx-trainer/.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
sdp="${QNX_SDP:-$HOME/qnx800}"
image="${QNX_IMAGE:-$HOME/unspilt-image}"
# shellcheck disable=SC1091
source "$sdp/qnxsdp-env.sh" >/dev/null
subjects=("$@")
[ ${#subjects[@]} -gt 0 ] || subjects=(s1 s2 s3 s4 s5 s6 s7 s8 s9 s10 s11)
make -C "$root" qnx ARCH=x86_64
ip="$(cd "$image" && mkqnximage --getip)"
o=(-o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR)
ssh_t=(ssh "${o[@]}" root@"$ip")
read -r win step < <(python3 -c "import json;b=json.load(open('$root/results/tuning.json'))['best'];print(b['win_ms']*2, b['step_ms']*2)")
t=/data/unspilt/trainer
out="$root/results/qnx-trainer"
mkdir -p "$out"
rm -f "$out/summary.txt"
"${ssh_t[@]}" "mkdir -p $t /data/unspilt/bin /data/unspilt/streams"
scp -q "${o[@]}" "$root/build/qnx-x86_64/train_model" "$root/build/qnx-x86_64/offline_replay" root@"$ip":/data/unspilt/bin/
fail=0
for s in "${subjects[@]}"; do
  scp -q "${o[@]}" "$root/streams/${s}_train.unsp" "$root/streams/$s.unsp" root@"$ip":"$t/"
  "${ssh_t[@]}" "/data/unspilt/bin/train_model $t/${s}_train.unsp $t/$s.ulda $win $step > $t/$s.train.txt && \
                 /data/unspilt/bin/offline_replay $t/$s.ulda $t/$s.unsp $t/$s.csv && \
                 rm $t/${s}_train.unsp $t/$s.unsp"
  scp -q "${o[@]}" root@"$ip":"$t/$s.csv" root@"$ip":"$t/$s.train.txt" "$out/"
  python3 "$root/host/compare_logs.py" "$root/results/reference/$s.csv" "$out/$s.csv" 1e-6 \
    | tee -a "$out/summary.txt" || fail=1
done
exit $fail
