#!/bin/sh
# Check the security policy's promise on a QNX target that runs it: a process of the
# decoder's type cannot open the bus the servo board sits on, and the hand controller's
# type can.
#
#   secpol_check.sh [bus]        bus defaults to /dev/i2c1 (the Raspberry Pi's I2C1)
#
# Where the bus does not exist (QEMU has no I2C hardware), secprobe stands in for the
# I2C driver at that path, running as i2c_t. Results go to $LOGS/secpol-check.txt
# (UNSPILT_LOGS, default $BASE/logs).
# Exit 0 only if handd_t opened the bus and decoder_t was refused.
BASE=${UNSPILT_BASE:-/data/unspilt}
BUS=${1:-/dev/i2c1}
LOGS=${UNSPILT_LOGS:-$BASE/logs}   # separate when $BASE is read-only (the boot image's /system)
OUT=$LOGS/secpol-check.txt
mkdir -p $LOGS
rm -f $OUT

STANDIN=""
if [ ! -e "$BUS" ]; then
  on -T i2c_t $BASE/bin/secprobe serve "$BUS" &
  STANDIN=$!
  waitfor "$BUS" 5 || { echo "stand-in bus did not appear at $BUS"; exit 4; }
  echo "no I2C hardware: secprobe serves $BUS as type i2c_t" >> $OUT
fi

on -T handd_t $BASE/bin/secprobe open "$BUS" $OUT handd_t > /dev/null
on -T decoder_t $BASE/bin/secprobe open "$BUS" $OUT decoder_t > /dev/null
sleep 1
[ -n "$STANDIN" ] && kill $STANDIN 2>/dev/null

cat $OUT
grep -q "^handd_t .*: ok$" $OUT && grep -q "^decoder_t .*: refused" $OUT
