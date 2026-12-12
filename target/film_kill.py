"""For filming, on the Pi: wait for the hand to close into a fresh grip, let it hold for a
moment, then crash or hang the decoder, and report whether the grip stayed.

  sudo python3 film_kill.py crash|hang [grip=power] [hold_s=1.5] [watch_s=3]
"""
import json
import os
import signal
import sys
import time

mode = sys.argv[1]
want = sys.argv[2] if len(sys.argv) > 2 else "power"
hold = float(sys.argv[3]) if len(sys.argv) > 3 else 1.5
watch = float(sys.argv[4]) if len(sys.argv) > 4 else 3.0


def status():
    with open("/dev/hand") as f:
        return json.loads(f.read())


def wait_for(cond, limit):
    t0 = time.time()
    while time.time() - t0 < limit:
        s = status()
        if cond(s):
            return s
        time.sleep(0.05)
    return None


# a fresh grip: first see the hand out of it, then in it
if wait_for(lambda s: s["grip"] != want, 60) is None:
    print("the hand never left", want); sys.exit(1)
if wait_for(lambda s: s["grip"] == want, 120) is None:
    print("the hand never reached", want); sys.exit(1)
time.sleep(hold)
before = status()
if before["grip"] != want:
    print("the hand left", want, "before the kill; try again"); sys.exit(1)
os.kill(before["decoder_pid"], signal.SIGSEGV if mode == "crash" else signal.SIGSTOP)
t0 = time.time()
moved = False
alone = False
while time.time() - t0 < watch:
    s = status()
    moved = moved or s["grip"] != want
    alone = alone or s["holding_alone"]
    time.sleep(0.05)
after = status()
print(json.dumps({"mode": mode, "grip_before": before["grip"], "grip_after": after["grip"],
                  "moved": moved, "held_alone_seen": alone,
                  "decoder_starts": [before["decoder_starts"], after["decoder_starts"]],
                  "decoder_kills": [before["decoder_kills"], after["decoder_kills"]],
                  "cues": [before.get("cues"), after.get("cues")]}))
