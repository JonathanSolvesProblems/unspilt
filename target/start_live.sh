#!/bin/sh
# Start the live hand on the Raspberry Pi under a private SLM instance.
#   start_live.sh            start (calibrate first if there is no model yet)
#   start_live.sh calibrate  run calibration now, then restart the decoder on the new model
BASE=/data/unspilt
mkdir -p $BASE/logs $BASE/calib

if [ "$1" = calibrate ] || [ ! -f $BASE/model.ulda ]; then
  if [ ! -e /dev/emg ]; then
    # emgd and handd are needed for calibration; start them without a decoder
    $BASE/bin/handd -o pca9685 -L $BASE/logs/calib-hand.csv -G $BASE/config/grips.conf &
    $BASE/bin/emgd -a -A 3008 -E -c 8 -r 1000 &
    sleep 1
  fi
  $BASE/bin/calibrate -o $BASE/calib/$(date +%Y%m%d-%H%M).unsp -m $BASE/model.ulda || exit 1
  # a running decoder picks the new model up when SLM restarts it
  slay -f decoder 2>/dev/null
  [ "$1" = calibrate ] && exit 0
  slay -f handd emgd 2>/dev/null
  sleep 1
fi

# Stop with stop_demo.sh, never `slay slm` (that also stops the board's boot SLM and sshd).
echo $$ > /tmp/unspilt-slm.pid   # exec keeps this PID: stop_demo.sh stops this SLM only
exec slm -n /dev/slm-unspilt -R 30/min $BASE/config/slm-live.xml
