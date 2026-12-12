#!/bin/sh
# Calibration mechanics on a QNX target with no arm attached: emgd replays an amputee's
# calibration recording, handd shows each prompt (output sim), calibrate records against
# its prompt schedule, trains the decoder on the target and runs its fit check. Nobody is
# following the prompts, so the model's quality means nothing here; the check is that every
# step runs, the hand is told each grip, and the files are written.
#
#   calibrate_smoke.sh <calibration stream .unsp> [grips, e.g. power,point,open]
BASE=${UNSPILT_BASE:-/data/unspilt}
STREAM=${1:?usage: calibrate_smoke.sh <calibration stream> [grips]}
GRIPS=${2:+-g $2}
OUT=$BASE/calib-smoke
rm -rf $OUT
mkdir -p $OUT
$BASE/bin/handd -C -o sim -L $OUT/hand.csv 2> $OUT/handd.err &
H=$!
$BASE/bin/emgd -s $STREAM -l 2> $OUT/emgd.err &
E=$!
waitfor /dev/hand 5 && waitfor /dev/emg 5 || { echo "handd or emgd did not start"; kill $H $E; exit 4; }
# 2 repetitions, 2 s holds, 1 s rests: 6 grips x 2 x 3 s + 1 s, about 37 s
$BASE/bin/calibrate -o $OUT/calib.unsp -m $OUT/model.ulda -r 2 -t 2000 -z 1000 -R 300 $GRIPS > $OUT/calibrate.txt 2>&1 &
CP=$!
# what the hand shows, once a second, while calibration runs
while kill -0 $CP 2>/dev/null; do
  cat /dev/hand | sed 's/.*"grip":"\([a-z]*\)".*"calibrating":\([a-z]*\),"prompt":"\([a-z]*\)".*/\1 \2 \3/' >> $OUT/shown.txt
  sleep 1
done
wait $CP
C=$?
echo "the hand showed, in order (rest shows as open, and its prompt says rest):"
uniq $OUT/shown.txt | grep true | cut -d' ' -f1,3 | tr ' \n' '/ '; echo
cat /dev/hand > $OUT/status.json
kill $H $E 2>/dev/null
cat $OUT/calibrate.txt
ls -l $OUT
echo "calibrate exit $C"
exit $C
