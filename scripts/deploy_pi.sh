#!/usr/bin/env bash
# Build for the Raspberry Pi 4 (aarch64le) and install on QNX's Pi 4 quick start image
# (package com.qnx.qnx800.quickstart.rpi4, flashed to the SD card).
#
#   scripts/deploy_pi.sh <pi-ip-address>
#
# The quick start image allows SSH as qnxuser only (root login is disabled), so the files
# are staged in qnxuser's home and installed to /data/unspilt with one `su root -c`, which
# asks for the root password on the Pi. Copying your SSH key first saves typing qnxuser's:
#   ssh-copy-id qnxuser@<pi-ip-address>
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
pi="${1:?usage: deploy_pi.sh <pi-ip>}"
user="${PI_USER:-qnxuser}"
# shellcheck disable=SC1091
source "${QNX_SDP:-$HOME/qnx800}/qnxsdp-env.sh" >/dev/null
make -C "$root" qnx ARCH=aarch64le
t=(-o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR)
stage=/data/home/$user/unspilt-stage
ssh "${t[@]}" "$user@$pi" "rm -rf $stage && mkdir -p $stage/bin $stage/config $stage/web"
scp -q "${t[@]}" "$root"/build/qnx-aarch64le/* "$user@$pi:$stage/bin/"
scp -q "${t[@]}" "$root"/config/slm-live.xml "$root"/config/grips.conf "$user@$pi:$stage/config/"
scp -q "${t[@]}" "$root"/target/start_live.sh "$root"/target/secpol_check.sh "$user@$pi:$stage/"
scp -q -r "${t[@]}" "$root"/web/* "$user@$pi:$stage/web/"
# One root step: install, then check the two buses the drivers use are there.
ssh -t "${t[@]}" "$user@$pi" "su root -c 'mkdir -p /data/unspilt/logs /data/unspilt/calib && \
  cp -R $stage/bin $stage/config $stage/web $stage/start_live.sh $stage/secpol_check.sh /data/unspilt/ && \
  chmod +x /data/unspilt/*.sh /data/unspilt/bin/* && \
  ls -l /dev/io-spi/spi0/dev0 /dev/i2c1'"
echo "Installed in /data/unspilt. Start it with:"
echo "  ssh -t $user@$pi \"su root -c /data/unspilt/start_live.sh\""
echo "then open http://$pi:8080/"
