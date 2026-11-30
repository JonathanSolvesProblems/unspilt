#!/usr/bin/env bash
# Build for the Raspberry Pi 4 (aarch64le) and copy everything to the QNX quick start
# image over ssh.   scripts/deploy_pi.sh <pi-ip-address>
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
pi="${1:?usage: deploy_pi.sh <pi-ip>}"
# shellcheck disable=SC1091
source "${QNX_SDP:-$HOME/qnx800}/qnxsdp-env.sh" >/dev/null
make -C "$root" qnx ARCH=aarch64le
t=(-o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null)
ssh "${t[@]}" root@"$pi" "mkdir -p /data/unspilt/bin /data/unspilt/config /data/unspilt/web /data/unspilt/logs /data/unspilt/calib"
scp -q "${t[@]}" "$root"/build/qnx-aarch64le/* root@"$pi":/data/unspilt/bin/
scp -q "${t[@]}" "$root"/config/slm-live.xml root@"$pi":/data/unspilt/config/
scp -q "${t[@]}" "$root"/target/start_live.sh root@"$pi":/data/unspilt/
[ -d "$root/web" ] && scp -q -r "${t[@]}" "$root"/web/* root@"$pi":/data/unspilt/web/
ssh "${t[@]}" root@"$pi" "chmod +x /data/unspilt/start_live.sh /data/unspilt/bin/*; ls /dev/io-spi/spi0/dev0 /dev/i2c1"
echo "deployed. On the Pi: /data/unspilt/start_live.sh   then open http://$pi:8080/"
