#!/bin/sh
# The main demo: the real hand on the Raspberry Pi, driven by one amputee's recording
# (Ninapro DB3) replayed through /dev/emg at its real rate, looping, with the web view on
# port 8080 and Unspilt's own screen on the Pi's HDMI display. Same programs and priorities
# as the live hand; only emgd's source differs.
#
#   start_replay.sh [sN] [pca9685|sim]      default: s3 on the PCA9685 servo board
#
# Kill the decoder at any moment (`slay decoder`) to show the hand holding on its own: SLM
# restarts it, and the wearer's cue (vibration motor on GPIO $UNSPILT_CUE, default 17)
# buzzes once. Stop it with stop_demo.sh, never `slay slm`: that also stops the board's
# boot SLM, and sshd and Wi-Fi with it.
BASE=/data/unspilt
S=${1:-s3}
OUT=${2:-pca9685}
CUE=${UNSPILT_CUE:-17}
mkdir -p $BASE/logs
# UNSPILT_STREAM replays another stream file with the same person's decoder, for example
# only some of their attempts.
STREAM=${UNSPILT_STREAM:-$BASE/streams/$S.unsp}
for f in $STREAM $BASE/models/$S.ulda; do
  [ -f "$f" ] || { echo "missing $f: run scripts/deploy_pi.sh with DEMO_SUBJECTS=$S"; exit 1; }
done

# The Pi's own screen (unspilt-screen, QNX Screen) when a display is attached; lowest
# priority, so it can never delay the hand. UNSPILT_SCREEN=0 leaves it out.
SCREEN_XML=
if [ "${UNSPILT_SCREEN:-1}" = 1 ] && [ -d /dev/screen ] && [ -x $BASE/bin/unspilt-screen ] && [ -d $BASE/screen/fonts ]; then
  SCREEN_XML="  <SLM:component name=\"unspilt_screen\">
    <SLM:command>$BASE/bin/unspilt-screen</SLM:command>
    <SLM:args>-d $BASE/screen -s ${S#s}</SLM:args>
    <SLM:priority>8r</SLM:priority>
    <SLM:repair>restart</SLM:repair>
    <SLM:stderr iomode=\"a\">$BASE/logs/screen.err</SLM:stderr>
  </SLM:component>"
fi

cat > /tmp/slm-unspilt-replay.xml <<EOF
<SLM:system>
  <SLM:component name="unspilt_hand">
    <SLM:command>$BASE/bin/handd</SLM:command>
    <SLM:args>-H -o $OUT -b 1 -a 0x40 -D 25 -W 150 -K 400 -L $BASE/logs/replay-$S.csv -G $BASE/config/grips.conf -V $CUE</SLM:args>
    <SLM:priority>60f</SLM:priority>
    <SLM:repair>restart</SLM:repair>
    <SLM:stderr iomode="a">$BASE/logs/handd.err</SLM:stderr>
    <SLM:waitfor wait="pathname">/dev/hand</SLM:waitfor>
  </SLM:component>
  <SLM:component name="unspilt_emg">
    <SLM:command>$BASE/bin/emgd</SLM:command>
    <SLM:args>-s $STREAM -l</SLM:args>
    <SLM:priority>50f</SLM:priority>
    <SLM:repair>restart</SLM:repair>
    <SLM:stderr iomode="a">$BASE/logs/emgd.err</SLM:stderr>
    <SLM:waitfor wait="pathname">/dev/emg</SLM:waitfor>
  </SLM:component>
  <SLM:component name="unspilt_decoder">
    <SLM:command>$BASE/bin/decoder</SLM:command>
    <SLM:args>-m $BASE/models/$S.ulda</SLM:args>
    <SLM:priority>20r</SLM:priority>
    <SLM:depend>unspilt_emg</SLM:depend>
    <SLM:depend>unspilt_hand</SLM:depend>
    <SLM:repair>restart</SLM:repair>
    <SLM:stderr iomode="a">$BASE/logs/decoder.err</SLM:stderr>
  </SLM:component>
  <SLM:component name="unspilt_web">
    <SLM:command>$BASE/bin/unspilt-web</SLM:command>
    <SLM:args>-p 8080 -r $BASE/web</SLM:args>
    <SLM:priority>10r</SLM:priority>
    <SLM:depend>unspilt_hand</SLM:depend>
    <SLM:repair>restart</SLM:repair>
  </SLM:component>
$SCREEN_XML
</SLM:system>
EOF

SLM=$(command -v slm || echo /proc/boot/slm)
echo $$ > /tmp/unspilt-slm.pid   # exec keeps this PID: stop_demo.sh stops this SLM only
exec $SLM -n /dev/slm-unspilt -R 30/min /tmp/slm-unspilt-replay.xml
