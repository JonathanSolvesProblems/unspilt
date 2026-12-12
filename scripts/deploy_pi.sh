#!/usr/bin/env bash
# Build for the Raspberry Pi 4 (aarch64le) and install on QNX's Pi 4 quick start image
# (package com.qnx.qnx800.quickstart.rpi4, flashed to the SD card).
#
#   scripts/deploy_pi.sh <pi-ip-address>
#
# The quick start image allows SSH as qnxuser only (root login is disabled), and qnxuser is
# in the sudo group, so the files are staged in qnxuser's home and installed to
# /data/unspilt with one sudo, which asks for qnxuser's password on the Pi (set PI_PASS to
# pass it non-interactively). Copying your SSH key first saves typing it for the copies:
#   ssh-copy-id qnxuser@<pi-ip-address>
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
pi="${1:?usage: deploy_pi.sh <pi-ip>}"
user="${PI_USER:-qnxuser}"
# shellcheck disable=SC1091
source "${QNX_SDP:-$HOME/qnx800}/qnxsdp-env.sh" >/dev/null
make -C "$root" qnx ARCH=aarch64le
# The on-device screen's fonts and pictograms (fontTools and Pillow, from web/fonts and web/art)
python3 "$root"/host/screen_assets.py
t=(-o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR)
stage=/data/home/$user/unspilt-stage
ssh "${t[@]}" "$user@$pi" "rm -rf $stage && mkdir -p $stage/bin $stage/config $stage/web $stage/models $stage/streams $stage/faults"
scp -q "${t[@]}" "$root"/build/qnx-aarch64le/* "$user@$pi:$stage/bin/"
scp -q "${t[@]}" "$root"/config/slm-live.xml "$root"/config/slm-eval.xml.in "$root"/config/grips.conf "$user@$pi:$stage/config/"
scp -q "${t[@]}" "$root"/target/start_live.sh "$root"/target/start_replay.sh "$root"/target/stop_demo.sh "$root"/target/demo_kill.py "$root"/target/secpol_check.sh "$root"/target/run_eval.sh "$root"/target/boot.sh "$root"/target/boot_hook.sh "$user@$pi:$stage/"
scp -q -r "${t[@]}" "$root"/web/* "$user@$pi:$stage/web/"
scp -q -r "${t[@]}" "$root"/build/screen "$user@$pi:$stage/screen"
# The replay demo (start_replay.sh): the amputees' models, and the streams for DEMO_SUBJECTS.
scp -q "${t[@]}" "$root"/models/*.ulda "$user@$pi:$stage/models/"
for s in ${DEMO_SUBJECTS:-s3}; do
  scp -q "${t[@]}" "$root/streams/$s.unsp" "$user@$pi:$stage/streams/"
  scp -q "${t[@]}" "$root/faults/$s.txt" "$user@$pi:$stage/faults/"   # the drop shot: run_eval.sh $s raw
done
# One root step: install, then check the two buses the drivers use are there.
install="mkdir -p /data/unspilt/logs /data/unspilt/calib /data/unspilt/models /data/unspilt/streams /data/unspilt/faults && \
  cp -R $stage/bin $stage/config $stage/web $stage/screen $stage/start_live.sh $stage/start_replay.sh $stage/stop_demo.sh $stage/demo_kill.py $stage/secpol_check.sh $stage/run_eval.sh $stage/boot.sh $stage/boot_hook.sh /data/unspilt/ && \
  cp $stage/models/* /data/unspilt/models/ && cp $stage/streams/* /data/unspilt/streams/ && cp $stage/faults/* /data/unspilt/faults/ && \
  chmod +x /data/unspilt/*.sh /data/unspilt/bin/* && \
  ls -l /dev/io-spi/spi0 /dev/i2c1"
if [ -n "${PI_PASS:-}" ]; then
  printf '%s\n' "$PI_PASS" | ssh "${t[@]}" "$user@$pi" "sudo -S -p '' sh -c '$install'"
else
  ssh -t "${t[@]}" "$user@$pi" "sudo sh -c '$install'"
fi
echo "Installed in /data/unspilt. Start the replay demo (an amputee's recording drives the hand):"
echo "  ssh -t $user@$pi \"sudo /data/unspilt/start_replay.sh s3\""
echo "or the live sensors:"
echo "  ssh -t $user@$pi \"sudo /data/unspilt/start_live.sh\""
echo "then open http://$pi:8080/. Stop it with (never slay slm, which takes sshd down too):"
echo "  ssh -t $user@$pi \"sudo /data/unspilt/stop_demo.sh\""
echo "To boot straight into the replay demo (once: boot_hook.sh install; then boot.on turns it on and off):"
echo "  ssh -t $user@$pi \"sudo /data/unspilt/boot_hook.sh install && sudo touch /data/unspilt/boot.on\""
