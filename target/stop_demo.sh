#!/bin/sh
# Stop the demo that start_replay.sh or start_live.sh started, then open the hand.
#   stop_demo.sh [pca9685|sim]
# Only the demo's own SLM instance is stopped (its PID is in /tmp/unspilt-slm.pid), and the
# components under it with it. Never `slay slm`: the board's boot SLM runs sshd and Wi-Fi.
BASE=/data/unspilt
PIDF=/tmp/unspilt-slm.pid
if [ -f $PIDF ] && kill -0 "$(cat $PIDF)" 2>/dev/null; then
  kill "$(cat $PIDF)"
  sleep 1
fi
rm -f $PIDF
slay -f handd emgd decoder unspilt-web 2>/dev/null   # anything started outside SLM
$BASE/bin/handtest -o ${1:-pca9685} -G $BASE/config/grips.conf grip open
