#!/bin/sh
# Run one evaluation on the QNX target: replay one amputee's held-out stream through
# emgd -> decoder -> handd under a private SLM instance, in real time, and leave the
# hand's decision log in $BASE/logs.
#
#   run_eval.sh s3 clean        no faults
#   run_eval.sh s3 faults       with the pre-registered fault plan $BASE/faults/s3.txt
#   run_eval.sh s3 nowatchdog   faults, with handd's hang watchdog disabled (ablation)
#   run_eval.sh s3 raw          faults, handd acting on every decision as it arrives (ablation)
set -e
BASE=${UNSPILT_BASE:-/data/unspilt}
S=$1
MODE=${2:-clean}
[ -n "$S" ] || { echo "usage: $0 sN [clean|faults|nowatchdog|raw]"; exit 2; }
mkdir -p $BASE/logs
LOG=$BASE/logs/$S-$MODE.csv
rm -f $BASE/faults.fired $LOG

FAULTARGS=""
KILL=400
EXTRA=""
case $MODE in
  clean) ;;
  faults) FAULTARGS="--faults $BASE/faults/$S.txt --fired $BASE/faults.fired" ;;
  nowatchdog) FAULTARGS="--faults $BASE/faults/$S.txt --fired $BASE/faults.fired"; KILL=86400000 ;;
  raw) FAULTARGS="--faults $BASE/faults/$S.txt --fired $BASE/faults.fired"; EXTRA="-X" ;;
  *) echo "unknown mode $MODE"; exit 2 ;;
esac
# On the real hand, the servo positions measured on it (they change no decision or log).
[ -f $BASE/config/grips.conf ] && EXTRA="$EXTRA -G $BASE/config/grips.conf"
# The wearer's cue: UNSPILT_CUE=17 buzzes the motor on that GPIO, UNSPILT_CUE=sim only counts.
[ -n "$UNSPILT_CUE" ] && EXTRA="$EXTRA -V $UNSPILT_CUE"

# Security policy types for each component, only on an image that runs a policy.
if [ "${UNSPILT_TYPES:-0}" = 1 ]; then
  T_HAND="<SLM:type>handd_t</SLM:type>"; T_EMG="<SLM:type>emgd_t</SLM:type>"
  T_DEC="<SLM:type>decoder_t</SLM:type>"
else
  T_HAND=""; T_EMG=""; T_DEC=""
fi

sed -e "s|@BASE@|$BASE|g" \
    -e "s|@TYPE_HAND@|$T_HAND|" \
    -e "s|@TYPE_EMG@|$T_EMG|" \
    -e "s|@TYPE_DECODER@|$T_DEC|" \
    -e "s|@OUTPUT@|${UNSPILT_OUTPUT:-sim}|" \
    -e "s|@DEADLINE@|${UNSPILT_DEADLINE_MS:-25}|" \
    -e "s|@WATCHDOG@|150|" \
    -e "s|@KILL@|$KILL|" \
    -e "s|@LOG@|$LOG $EXTRA|" \
    -e "s|@EMGARGS@|-s $BASE/streams/$S.unsp -P|" \
    -e "s|@MODEL@|$BASE/models/$S.ulda|" \
    -e "s|@FAULTARGS@|$FAULTARGS|" \
    $BASE/config/slm-eval.xml.in > /tmp/slm-unspilt-$S.xml

# Every recording starts with the hand open, and so does the reference. A hand controller
# that finds the servo board already running takes over the grip the board shows (that is
# how a restarted one keeps holding), so on the real hand, open it before each run.
if [ "${UNSPILT_OUTPUT:-sim}" = pca9685 ]; then
  G=""
  [ -f $BASE/config/grips.conf ] && G="-G $BASE/config/grips.conf"
  $BASE/bin/handtest $G grip open
fi

# A private SLM instance (its own /dev path), allowed to restart the decoder often.
# The mkqnximage QEMU image has no slm; qemu_eval.sh copies the SDP's into $BASE/bin.
SLM=$(command -v slm || echo $BASE/bin/slm)
$SLM -n /dev/slm-unspilt -R 120/min /tmp/slm-unspilt-$S.xml &
SLM_PID=$!
trap 'kill $SLM_PID 2>/dev/null' EXIT

$BASE/bin/emgctl wait-decoder 20
$BASE/bin/emgctl start
$BASE/bin/emgctl wait-finished 600
sleep 1
cat /dev/hand > $BASE/logs/$S-$MODE.status.json
$BASE/bin/emgctl info > $BASE/logs/$S-$MODE.emg.json
kill $SLM_PID
wait $SLM_PID 2>/dev/null || true
trap - EXIT
echo "$S $MODE done: $(cat $BASE/logs/$S-$MODE.status.json)"
