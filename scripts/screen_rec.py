#!/usr/bin/env python3
"""Record the Pi's own screen (unspilt-screen) to a video, from the frames it posted.

  python scripts/screen_rec.py --host <pi-ip> out.mp4 [--secs 12] [--div 1] [--step 1]
        [--at "4:python3 /data/unspilt/demo_kill.py"] ...

unspilt-screen starts recording when it finds /dev/shmem/unspilt-screen.rec (see rec_frame in
src/screen/unspilt_screen.c) and writes the frames it draws to RAM on the Pi. This script asks
for a recording, runs each --at command on the Pi at its offset in seconds (the kill, for the
demo), then streams the frames back and encodes them with ffmpeg at a steady frame rate, using
each frame's own timestamp. Needs paramiko, ffmpeg and key login as qnxuser; set PI_PASS for
the sudo steps (the --at commands run as root).

Full size at every frame is about 125 MB of the Pi's RAM per second: keep --secs short.
"""
import argparse
import os
import pathlib
import struct
import subprocess
import sys
import threading
import time

import paramiko

ap = argparse.ArgumentParser()
ap.add_argument("out")
ap.add_argument("--host", default=os.environ.get("PI_HOST"), required="PI_HOST" not in os.environ)
ap.add_argument("--user", default="qnxuser")
ap.add_argument("--secs", type=int, default=12)
ap.add_argument("--div", type=int, default=1, choices=(1, 2), help="1 full size, 2 half size")
ap.add_argument("--step", type=int, default=1, help="keep every n-th drawn frame")
ap.add_argument("--fps", type=int, default=30, help="frame rate of the video")
ap.add_argument("--at", action="append", default=[], help="seconds:command, run as root on the Pi")
a = ap.parse_args()

pw = os.environ.get("PI_PASS")


def root(cmd):
    q = cmd.replace("'", "'\\''")
    return f"echo {pw} | sudo -S -p '' sh -c '{q}'" if pw else cmd


cli = paramiko.SSHClient()
cli.load_host_keys(str(pathlib.Path.home() / ".ssh" / "known_hosts"))
cli.set_missing_host_key_policy(paramiko.RejectPolicy())
cli.connect(a.host, username=a.user, timeout=15)


def run(cmd, log=None):
    _, o, e = cli.exec_command(cmd)
    text = o.read().decode(errors="replace") + e.read().decode(errors="replace")
    if log:
        log.append(text)
    return text


out = pathlib.Path(a.out)
out.parent.mkdir(parents=True, exist_ok=True)
run(root("rm -f /dev/shmem/unspilt-screen.raw"))
run(root(f"echo {a.secs} {a.div} {a.step} > /dev/shmem/unspilt-screen.rec"))
t0 = time.time()
logs, threads = [], []
for spec in a.at:
    when, cmd = spec.split(":", 1)

    def later(when=float(when), cmd=cmd):
        time.sleep(max(0.0, t0 + when - time.time()))
        run(root(cmd), logs)

    th = threading.Thread(target=later)
    th.start()
    threads.append(th)
time.sleep(max(0.0, t0 + a.secs + 1.5 - time.time()))
for th in threads:
    th.join()
if logs:
    out.with_suffix(".txt").write_text("\n".join(logs), encoding="utf-8")

# Stream the records back (gzip on the Pi if it has one: flat colour compresses well).
gz = "gzip" in run("command -v gzip")
chan = cli.get_transport().open_session()
chan.exec_command("gzip -1 -c /dev/shmem/unspilt-screen.raw" if gz else "cat /dev/shmem/unspilt-screen.raw")
src = chan.makefile("rb", 1 << 20)
if gz:
    import gzip
    src = gzip.GzipFile(fileobj=src)


def need(n):
    parts = []
    while n:
        b = src.read(n)
        if not b:
            return None
        parts.append(b)
        n -= len(b)
    return b"".join(parts)


ff = None
first = prev = None
written = frames = 0
while True:
    head = need(16)
    if head is None:
        break
    ms, w, h = struct.unpack("<QII", head)
    px = need(w * h * 3)
    if px is None:
        break                                  # a record cut short at the end
    if ff is None:
        ff = subprocess.Popen(
            ["ffmpeg", "-y", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgb24",
             "-s", f"{w}x{h}", "-r", str(a.fps), "-i", "-", "-c:v", "libx264", "-preset", "slow",
             "-crf", "14", "-pix_fmt", "yuv420p", "-movflags", "+faststart", str(out)],
            stdin=subprocess.PIPE)
        first = ms
    # Hold the previous frame until this one's time, so the video keeps the screen's own timing.
    due = round((ms - first) * a.fps / 1000)
    while prev is not None and written < due:
        ff.stdin.write(prev)
        written += 1
    prev = px
    frames += 1
if ff is None:
    sys.exit("no frames came back: is unspilt-screen running (start_replay.sh or start_live.sh)?")
ff.stdin.write(prev)
ff.stdin.close()
ff.wait()
run(root("rm -f /dev/shmem/unspilt-screen.raw"))
cli.close()
print(f"{out}: {frames} frames from the screen, {(written + 1) / a.fps:.1f} s at {a.fps} per second")
