#!/bin/sh
# Adds, removes or shows the one line that lets the Pi boot into Unspilt.
#   sudo /data/unspilt/boot_hook.sh install   back up post_startup.sh, add the guarded line
#   sudo /data/unspilt/boot_hook.sh remove    put the backed-up post_startup.sh back
#   /data/unspilt/boot_hook.sh status
#
# The line runs /data/unspilt/boot.sh at the end of QNX's own startup, only while
# /data/unspilt/boot.on exists, so turning it on and off needs no edit:
#   sudo touch /data/unspilt/boot.on   /   sudo rm /data/unspilt/boot.on
PS=/system/etc/startup/post_startup.sh
BACKUP=/data/unspilt/post_startup.sh.orig
MARK="# Unspilt: boot into the hand controller"
LINE='[ -f /data/unspilt/boot.on ] && [ -x /data/unspilt/boot.sh ] && /data/unspilt/boot.sh &'

case "$1" in
install)
  if grep -q "$MARK" $PS; then
    echo "boot_hook: already installed"
    exit 0
  fi
  [ -f $BACKUP ] || cp -p $PS $BACKUP
  [ -d /data/home/qnxuser ] && [ ! -f /data/home/qnxuser/post_startup.sh.orig ] && cp -p $PS /data/home/qnxuser/post_startup.sh.orig
  # the script ends with "exit 0": the line goes just before that last line
  last=$(grep -n '^exit 0' $PS | tail -1 | cut -d: -f1)
  [ -n "$last" ] || { echo "boot_hook: no final 'exit 0' in $PS, not changed"; exit 1; }
  head -n $((last - 1)) $PS > /tmp/post_startup.new
  printf '%s (only while /data/unspilt/boot.on exists)\n%s\n' "$MARK" "$LINE" >> /tmp/post_startup.new
  tail -n +$last $PS >> /tmp/post_startup.new
  sh -n /tmp/post_startup.new || { echo "boot_hook: the new script does not parse, not changed"; exit 1; }
  chmod u+w $PS
  cat /tmp/post_startup.new > $PS
  chmod 555 $PS
  rm -f /tmp/post_startup.new
  echo "boot_hook: installed; boots start Unspilt while /data/unspilt/boot.on exists"
  ;;
remove)
  [ -f $BACKUP ] || { echo "boot_hook: no backup at $BACKUP"; exit 1; }
  chmod u+w $PS
  cat $BACKUP > $PS
  chmod 555 $PS
  echo "boot_hook: post_startup.sh restored"
  ;;
status|"")
  if grep -q "$MARK" $PS; then echo "hook: installed"; else echo "hook: not installed"; fi
  if [ -f /data/unspilt/boot.on ]; then echo "boot.on: yes (the next boot starts Unspilt)"; else echo "boot.on: no"; fi
  echo "mode: $(cat /data/unspilt/boot.mode 2>/dev/null || echo replay)"
  ;;
*)
  echo "usage: boot_hook.sh install|remove|status"
  exit 2
  ;;
esac
