#!/bin/sh
# Start the live hand on the Raspberry Pi under a private SLM instance.
#   start_live.sh            start (calibrate first if there is no model yet)
#   start_live.sh calibrate  run calibration now, then restart the decoder on the new model
#
# The sensors, set in the environment (sudo env UNSPILT_CH=4 UNSPILT_GRIPS=power,point,open ...):
#   UNSPILT_CH     how many sensors, on MCP3008 channels 0 up (default 8)
#   UNSPILT_RAW=1  boards that output raw EMG centred at half their supply (single-supply,
#                  MyoWare style), so emgd tracks and removes that offset; the default is the
#                  envelope boards (Muscle Sensor V3 type, +-9 V), read as they are (-E)
#   UNSPILT_GRIPS  the grips calibration teaches (calibrate -g), default all six
#   UNSPILT_REACT_MS  the start of each prompt calibration does not use (calibrate -R), default
#                  1000: the wearer reads "relax" or "open" on a screen, which takes longer than
#                  seeing the hand move
BASE=/data/unspilt
mkdir -p $BASE/logs $BASE/calib

CH=${UNSPILT_CH:-8}
ENV=-E
[ "${UNSPILT_RAW:-0}" = 1 ] && ENV=
EMG_ARGS="-a -A 3008 $ENV -b 0 -d 0 -c $CH -r 1000"
GRIPS=
[ -n "$UNSPILT_GRIPS" ] && GRIPS="-g $UNSPILT_GRIPS"

if [ "$1" = calibrate ] || [ ! -f $BASE/model.ulda ]; then
  HELPERS=0
  if [ ! -e /dev/emg ]; then
    HELPERS=1
    # emgd and handd are needed for calibration; start them without a decoder
    $BASE/bin/handd -C -o pca9685 -L $BASE/logs/calib-hand.csv -G $BASE/config/grips.conf &
    $BASE/bin/emgd $EMG_ARGS &
    # the Pi's own screen and the web view (a laptop, when the display is unplugged) show
    # each prompt to copy while calibrate runs: a grip, or "relax"
    [ -d /dev/screen ] && [ -d $BASE/screen/fonts ] && $BASE/bin/unspilt-screen -d $BASE/screen &
    $BASE/bin/unspilt-web -p 8080 -r $BASE/web &
    sleep 1
  fi
  OK=1
  $BASE/bin/calibrate -o $BASE/calib/$(date +%Y%m%d-%H%M).unsp -m $BASE/model.ulda -R ${UNSPILT_REACT_MS:-1000} $GRIPS || OK=0
  # the helpers this script started go; SLM's own (a running demo) stay
  [ $HELPERS = 1 ] && { slay -f handd emgd unspilt-screen unspilt-web 2>/dev/null; sleep 1; }
  [ $OK = 1 ] || exit 1
  # a running decoder picks the new model up when SLM restarts it
  slay -f decoder 2>/dev/null
  [ "$1" = calibrate ] && exit 0
fi

# The SLM file with this session's sensor arguments in emgd's line.
CFG=/tmp/slm-live.xml
sed "s|<SLM:args>-a -A 3008 [^<]*</SLM:args>|<SLM:args>$EMG_ARGS</SLM:args>|" $BASE/config/slm-live.xml > $CFG
grep -q "<SLM:args>$EMG_ARGS</SLM:args>" $CFG || { echo "start_live: emgd's line not found in slm-live.xml"; exit 1; }
# no display, no assets, or UNSPILT_SCREEN=0: leave the screen out, so it never uses up
# SLM's restart budget, which the decoder's restarts need
if [ "${UNSPILT_SCREEN:-1}" != 1 ] || [ ! -d /dev/screen ] || [ ! -d $BASE/screen/fonts ]; then
  sed '/<SLM:component name="unspilt_screen">/,/<\/SLM:component>/d' $CFG > $CFG.tmp && mv $CFG.tmp $CFG
fi
echo "start_live: emgd $EMG_ARGS"

# Stop with stop_demo.sh, never `slay slm` (that also stops the board's boot SLM and sshd).
echo $$ > /tmp/unspilt-slm.pid   # exec keeps this PID: stop_demo.sh stops this SLM only
exec slm -n /dev/slm-unspilt -R 30/min $CFG
