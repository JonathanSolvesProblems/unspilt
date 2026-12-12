#!/bin/sh
# Stop the demo that start_replay.sh or start_live.sh started, then open the hand.
#   stop_demo.sh [pca9685|sim]
# Only the demo's own SLM instance is stopped (its PID is in /tmp/unspilt-slm.pid), and the
# components under it with it. Never `slay slm`: the board's boot SLM runs sshd and Wi-Fi.
BASE=/data/unspilt
PIDF=/tmp/unspilt-slm.pid
# only if that PID is still an slm: a stale file must not stop some other process
if [ -f $PIDF ] && pidin -p "$(cat $PIDF)" -F '%N' 2>/dev/null | grep -q slm; then
  kill "$(cat $PIDF)"
  sleep 1
fi
rm -f $PIDF
slay -f calibrate handd emgd decoder unspilt-web unspilt-screen 2>/dev/null   # anything started outside SLM
G=
[ -f $BASE/config/grips.conf ] && G="-G $BASE/config/grips.conf"
$BASE/bin/handtest -o ${1:-pca9685} $G grip open
