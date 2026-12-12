#!/usr/bin/env bash
# The QEMU evaluation (qemu_eval.sh), on the Raspberry Pi 4 itself: build for aarch64le,
# copy everything to the Pi, replay all 11 amputees in real time under each mode, fetch the
# logs and score them.
#
#   scripts/pi_eval.sh <pi-ip> [s1 s2 ...]
#
# MODES picks the runs (default "clean faults nowatchdog raw"); RESULTS the folder the logs
# land in (default results/pi); UNSPILT_OUTPUT the hand (sim, default, or pca9685 for the
# real servo board on I2C1); UNSPILT_CUE the wearer's cue (unset, sim to count only, or the
# vibration motor's GPIO number). Root login is disabled on the quick start image, so every run
# goes through one sudo as qnxuser (set PI_PASS to pass the password non-interactively).
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
pi="${1:?usage: pi_eval.sh <pi-ip> [s1 s2 ...]}"
shift
subjects=("$@")
[ ${#subjects[@]} -gt 0 ] || subjects=(s1 s2 s3 s4 s5 s6 s7 s8 s9 s10 s11)
modes="${MODES:-clean faults nowatchdog raw}"
results="${RESULTS:-$root/results/pi}"
output="${UNSPILT_OUTPUT:-sim}"
cue="${UNSPILT_CUE:-}"
user="${PI_USER:-qnxuser}"
# shellcheck disable=SC1091
source "${QNX_SDP:-$HOME/qnx800}/qnxsdp-env.sh" >/dev/null
make -C "$root" qnx ARCH=aarch64le

t=(-o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR)
stage=/data/home/$user/unspilt-eval
ssh "${t[@]}" "$user@$pi" "rm -rf $stage && mkdir -p $stage/bin $stage/models $stage/streams $stage/faults $stage/config"
scp -q "${t[@]}" "$root"/build/qnx-aarch64le/* "$user@$pi:$stage/bin/"
scp -q "${t[@]}" "$root"/target/run_eval.sh "$user@$pi:$stage/"
scp -q "${t[@]}" "$root"/config/slm-eval.xml.in "$root"/config/grips.conf "$user@$pi:$stage/config/"
for s in "${subjects[@]}"; do
  scp -q "${t[@]}" "$root/models/$s.ulda" "$user@$pi:$stage/models/"
  scp -q "${t[@]}" "$root/streams/$s.unsp" "$user@$pi:$stage/streams/"
  scp -q "${t[@]}" "$root/faults/$s.txt" "$user@$pi:$stage/faults/"
done

# Everything as root runs from one script, so there is one password prompt for all runs.
runner=$(mktemp)
cat > "$runner" <<EOF
set -e
export PATH=/proc/boot:/system/bin:/system/sbin:/usr/bin:/usr/sbin:\$PATH
B=/data/unspilt
mkdir -p \$B/bin \$B/models \$B/streams \$B/faults \$B/config \$B/logs
cp $stage/bin/* \$B/bin/
cp $stage/models/* \$B/models/
cp $stage/streams/* \$B/streams/
cp $stage/faults/* \$B/faults/
cp $stage/config/* \$B/config/
cp $stage/run_eval.sh \$B/
chmod +x \$B/*.sh \$B/bin/*
for mode in $modes; do
  for s in ${subjects[*]}; do
    UNSPILT_OUTPUT=$output UNSPILT_CUE=$cue \$B/run_eval.sh \$s \$mode
  done
done
chmod a+r \$B/logs/*
EOF
scp -q "${t[@]}" "$runner" "$user@$pi:$stage/run_all.sh"
rm -f "$runner"
if [ -n "${PI_PASS:-}" ]; then
  printf '%s\n' "$PI_PASS" | ssh "${t[@]}" "$user@$pi" "sudo -S -p '' sh $stage/run_all.sh"
else
  ssh -t "${t[@]}" "$user@$pi" "sudo sh $stage/run_all.sh"
fi

mkdir -p "$results"
for mode in $modes; do
  for s in "${subjects[@]}"; do
    scp -q "${t[@]}" "$user@$pi:/data/unspilt/logs/$s-$mode.*" "$results/"
  done
done
python3 "$root/host/score_qnx.py" --logs "$results"
