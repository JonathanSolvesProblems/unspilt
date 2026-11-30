#!/usr/bin/env bash
# Build for QNX x86_64, copy everything to the QEMU target, replay all 11 amputees in real
# time (clean, then with the pre-registered faults), fetch the logs and score them.
#
#   QNX_SDP=~/qnx800 QNX_IMAGE=~/unspilt-image scripts/qemu_eval.sh [s1 s2 ...]
#
# MODES picks the runs (default "clean faults"); RESULTS the folder the logs land in
# (default results/qnx); UNSPILT_TYPES=1 starts each component in its security policy type,
# for an image built with --secpol (see config/unspilt.secpol).
#
# Needs: QNX SDP 8.0 (qnxsdp-env.sh), an image built with mkqnximage --type=qemu
# --ssh-ident=..., running (mkqnximage --run=-h in $QNX_IMAGE).
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
sdp="${QNX_SDP:-$HOME/qnx800}"
image="${QNX_IMAGE:-$HOME/unspilt-image}"
# shellcheck disable=SC1091
source "$sdp/qnxsdp-env.sh" >/dev/null
subjects=("$@")
[ ${#subjects[@]} -gt 0 ] || subjects=(s1 s2 s3 s4 s5 s6 s7 s8 s9 s10 s11)
modes=(${MODES:-clean faults})
results="${RESULTS:-$root/results/qnx}"
types="${UNSPILT_TYPES:-0}"

make -C "$root" qnx ARCH=x86_64
ip="$(cd "$image" && mkqnximage --getip)"
ssh_t=(ssh -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null root@"$ip")
scp_t=(scp -q -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null)

"${ssh_t[@]}" "mkdir -p /data/unspilt/bin /data/unspilt/models /data/unspilt/streams /data/unspilt/faults /data/unspilt/config /data/unspilt/logs"
"${scp_t[@]}" "$root"/build/qnx-x86_64/* root@"$ip":/data/unspilt/bin/
# The default mkqnximage image has no slm; the SDP's runs there with the image's libraries.
"${scp_t[@]}" "$QNX_TARGET/x86_64/usr/sbin/slm" root@"$ip":/data/unspilt/bin/
"${scp_t[@]}" "$root"/target/run_eval.sh "$root"/target/secpol_check.sh root@"$ip":/data/unspilt/
"${scp_t[@]}" "$root"/config/slm-eval.xml.in root@"$ip":/data/unspilt/config/
for s in "${subjects[@]}"; do
  "${scp_t[@]}" "$root/models/$s.ulda" root@"$ip":/data/unspilt/models/
  "${scp_t[@]}" "$root/streams/$s.unsp" root@"$ip":/data/unspilt/streams/
  "${scp_t[@]}" "$root/faults/$s.txt" root@"$ip":/data/unspilt/faults/
done
"${ssh_t[@]}" "chmod +x /data/unspilt/*.sh /data/unspilt/bin/*"

mkdir -p "$results"
for mode in "${modes[@]}"; do
  for s in "${subjects[@]}"; do
    "${ssh_t[@]}" "UNSPILT_TYPES=$types /data/unspilt/run_eval.sh $s $mode"
    "${scp_t[@]}" root@"$ip":"/data/unspilt/logs/$s-$mode.*" "$results/"
  done
done
"${scp_t[@]}" root@"$ip":"/data/unspilt/logs/*.err" "$results/" || true
python3 "$root/host/score_qnx.py" --logs "$results"
