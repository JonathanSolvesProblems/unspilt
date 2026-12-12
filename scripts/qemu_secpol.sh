#!/usr/bin/env bash
# Check the security policy's promise on a QNX QEMU target: the decoder's type has no path
# to the bus the servo board sits on. Two steps, each on the image in $QNX_IMAGE_SP
# (default ~/unspilt-image-sp, separate from the evaluation image):
#
#   scripts/qemu_secpol.sh record    build and boot with --secpol=develop, so QNX's
#                                    secpolgenerate records what every process uses; replay
#                                    amputee 1 with each component in its type, run
#                                    target/secpol_check.sh, save the recording to
#                                    config/secpol/qemu-recorded.secpol
#   scripts/qemu_secpol.sh enforce   write config/secpol/qemu-enforced.secpol (the recording
#                                    minus the decoder's grant to the bus, host/secpol_enforce.py),
#                                    rebuild with --secpol=secure, replay and check again
#   scripts/qemu_secpol.sh tune      boot recording with the enforced policy as the base, replay
#                                    and check again, and list what that policy would have
#                                    refused (none means it covers the whole run)
#
# Logs land in results/qnx-secpol-<step>/. Needs what scripts/qemu_eval.sh needs.
set -euo pipefail
step="${1:?usage: $0 record|enforce|tune}"
root="$(cd "$(dirname "$0")/.." && pwd)"
sdp="${QNX_SDP:-$HOME/qnx800}"
image="${QNX_IMAGE_SP:-$HOME/unspilt-image-sp}"
# shellcheck disable=SC1091
source "$sdp/qnxsdp-env.sh" >/dev/null
opts=(--type=qemu --ssh-ident="$HOME/.ssh/id_ed25519.pub" --hostname=unspilt-sp --data-size=1024)
# mkqnximage remembers options between builds: name --policy every time, or a record run
# would start secpolgenerate from the enforced policy and record only its differences
case "$step" in
  record) opts+=(--secpol=develop --policy=none); mode=develop ;;
  enforce) python3 "$root/host/secpol_enforce.py"
           opts+=(--secpol=secure --policy="$root/config/secpol/qemu-enforced.secpol"); mode=secure ;;
  # the enforced policy as secpolgenerate's base: it then lists only what that policy would
  # have refused, so an empty list means the policy covers the whole run
  tune) opts+=(--secpol=develop --policy="$root/config/secpol/qemu-enforced.secpol"); mode=tune ;;
  *) echo "usage: $0 record|enforce|tune"; exit 2 ;;
esac

mkdir -p "$image"
cd "$image"
if [ -f output/qemu.pid ] && kill -0 "$(cat output/qemu.pid)" 2>/dev/null; then
  kill "$(cat output/qemu.pid)"; sleep 3
fi
rm -f output/qemu.pid
log="$(mktemp)"
# its own session, so QEMU keeps running after this script (and a wsl.exe call) ends
setsid -f bash -c 'mkqnximage "$@" --run=-h > "'"$log"'" 2>&1 < /dev/null' _ "${opts[@]}"
ip=""
for _ in $(seq 1 100); do
  sleep 5
  pid="$(cat output/qemu.pid 2>/dev/null || true)"
  [ -n "$pid" ] && kill -0 "$pid" 2>/dev/null || continue
  ip="$(mkqnximage --getip 2>/dev/null || true)"
  [ -n "$ip" ] && ssh -o BatchMode=yes -o ConnectTimeout=3 -o StrictHostKeyChecking=no \
      -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR root@"$ip" true 2>/dev/null && break
  ip=""
done
[ -n "$ip" ] || { cat "$log"; echo "the $mode image did not come up"; exit 1; }
echo "$mode image up at $ip"
cd "$root"

out="$root/results/qnx-secpol-$mode"
ssh_t=(ssh -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR root@"$ip")
QNX_IMAGE="$image" RESULTS="$out" UNSPILT_TYPES=1 MODES="clean faults" scripts/qemu_eval.sh s1
"${ssh_t[@]}" "/data/unspilt/secpol_check.sh" | tee "$out/secpol-check.txt" || true
if [ "$mode" = develop ]; then
  rec="$(mktemp)"
  "${ssh_t[@]}" "cat /dev/secpolgenerate/policy" > "$rec"
  # a whole-system recording, with the decoder's rules in it, or nothing is replaced
  if grep -q "^allow decoder_t self:ability" "$rec" && grep -q "^type sshd_t;" "$rec"; then
    mv "$rec" "$root/config/secpol/qemu-recorded.secpol"
    echo "recorded policy: config/secpol/qemu-recorded.secpol ($(wc -l < "$root/config/secpol/qemu-recorded.secpol") lines)"
  else
    echo "the recording is not a whole-system policy; config/secpol/qemu-recorded.secpol left as it was:"
    head -5 "$rec"; exit 1
  fi
fi
if [ "$mode" = tune ]; then
  "${ssh_t[@]}" "cat /dev/secpolgenerate/policy" > "$out/policy-updates.txt"
  n="$(grep -c -E '^(allow|allow_attach|type|derive_type) ' "$out/policy-updates.txt" || true)"
  echo "rules the enforced policy lacks for this run: $n (results/qnx-secpol-tune/policy-updates.txt)"
fi
