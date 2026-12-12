#!/bin/sh
# Boot straight into Unspilt on the Raspberry Pi (QNX 8.0 quick start image).
#
# The image's own startup script, /system/etc/startup/post_startup.sh, runs this in the
# background at the end of every boot, but only while /data/unspilt/boot.on exists
# (boot_hook.sh install adds that one guarded line, once). So:
#   sudo touch /data/unspilt/boot.on   the next boot starts the hand, the screen and the web view
#   sudo rm /data/unspilt/boot.on      the next boot starts nothing of Unspilt's
#
# /data/unspilt/boot.mode picks what starts: "replay" (default: amputee 3's recording on a
# loop, start_replay.sh) or "live" (the sensors, start_live.sh, only if a calibrated
# model.ulda exists; sensor settings such as UNSPILT_CH=4 go in /data/unspilt/boot.env).
BASE=/data/unspilt
mkdir -p $BASE/logs
exec >> $BASE/logs/boot.log 2>&1
echo "boot.sh: $(date)"
export PATH=/proc/boot:/system/bin:/system/sbin:/usr/bin:/usr/sbin:/bin:/sbin:$PATH

# post_startup.sh has started these by now; wait a little in case one is slow
for p in /dev/i2c1 /dev/gpio /dev/io-spi; do
  waitfor $p 20 >/dev/null 2>&1 || echo "boot.sh: $p is not there"
done
if waitfor /dev/screen 20 >/dev/null 2>&1; then
  # The quick start image opens its demolauncher a little after Screen comes up, and the
  # newest window goes on top: wait for it, so Unspilt's screen opens over it, not under it.
  i=0
  while [ $i -lt 30 ] && ! pidin -f N | grep -q demolauncher; do
    sleep 1
    i=$((i + 1))
  done
  sleep 3
else
  echo "boot.sh: no display, starting without the screen"
fi

MODE=$(cat $BASE/boot.mode 2>/dev/null || echo replay)
if [ "$MODE" = live ] && [ -f $BASE/model.ulda ]; then
  if [ -f $BASE/boot.env ]; then
    set -a
    . $BASE/boot.env
    set +a
  fi
  echo "boot.sh: live hand"
  exec $BASE/start_live.sh
fi
echo "boot.sh: replay of ${UNSPILT_BOOT_SUBJECT:-s3}"
exec $BASE/start_replay.sh ${UNSPILT_BOOT_SUBJECT:-s3}
