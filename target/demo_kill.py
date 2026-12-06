#!/usr/bin/env python3
"""The demo's key moment, on the Pi: kill the decoder mid-grip and print what the hand does.

  python3 /data/unspilt/demo_kill.py [--hang] [--seconds 3]

Prints one line every 100 ms from /dev/hand: the grip, the decoder's pid and start count,
and whether the hand is holding on its own. Then kills the decoder (SIGKILL, like a crash;
--hang stops it with SIGSTOP instead, so handd's watchdog has to notice and kill it), and
keeps printing while SLM restarts it. Run as root, with start_replay.sh or start_live.sh up.
"""
import argparse
import json
import os
import signal
import time

ap = argparse.ArgumentParser()
ap.add_argument("--hang", action="store_true", help="freeze the decoder instead of killing it")
ap.add_argument("--seconds", type=float, default=3.0)
ap.add_argument("--before", type=float, default=1.0)
a = ap.parse_args()


def status():
    with open("/dev/hand") as f:
        return json.loads(f.read())


def alive(pid):
    try:
        os.kill(pid, 0)
        return True
    except OSError:
        return False


def line(t0, s, note=""):
    pid = s["decoder_pid"]
    up = pid > 0 and alive(pid)
    dec = f"decoder pid {pid:<8} (start {s['decoder_starts']})" if up else "decoder gone"
    # With no decoder process there is nothing to follow, even before handd's watchdog
    # (150 ms) marks the silence.
    state = "HOLDING ON ITS OWN" if s["holding_alone"] or not up else "following the decoder"
    print(f"{time.monotonic() - t0:6.2f} s   grip {s['grip']:<9} {dec:<32} {state}  {note}",
          flush=True)


t0 = time.monotonic()
s = status()
end = time.monotonic() + a.before
while time.monotonic() < end:
    s = status()
    line(t0, s)
    time.sleep(0.1)

s = status()   # fresh, so the message names the grip held at the moment of the kill
pid = s["decoder_pid"]
if pid <= 0:
    raise SystemExit("no decoder running")
os.kill(pid, signal.SIGSTOP if a.hang else signal.SIGKILL)
print(f"{time.monotonic() - t0:6.2f} s   >>> decoder {pid} {'frozen (hang)' if a.hang else 'killed (crash)'} "
      f"while holding {s['grip']}", flush=True)

end = time.monotonic() + a.seconds
starts = s["decoder_starts"]
while time.monotonic() < end:
    s = status()
    note = "<<< SLM restarted it" if s["decoder_starts"] > starts else ""
    starts = s["decoder_starts"]
    line(t0, s, note)
    time.sleep(0.1)
