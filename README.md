# Unspilt

A controller for a myoelectric prosthetic hand, on QNX 8.0. It reads forearm muscle
signals, picks a grip, and keeps that grip when its own software fails:
the grip decoder runs as its own process and is allowed to crash, hang or talk nonsense,
while the hand controller, a separate real-time process, only acts on decisions that arrive
inside a deadline and keeps holding otherwise.

It runs on a Raspberry Pi 4 with QNX 8.0 and moves a six-servo hand. It replays forearm
muscle recordings at their real rate (a driver for live sensors, an MCP3008 ADC on SPI, is
written but has not run on an arm yet); a vibration
motor tells the wearer when the hand is holding on its own; and it has its own screen on
the Pi's display. Tested on Ninapro DB3, recordings of 11 transradial amputees
(Atzori et al., Scientific Data 2014), replayed in real time through the controller and
scored against the movement each person was asked to make.

**Watch** the [demo video (2:47)](https://www.youtube.com/watch?v=-TAf9Hq4uQk) or the [Short (0:52)](https://www.youtube.com/shorts/T46MI0Vw6_M). **Read** [how I built it](https://jonathanandrei.com/blog/unspilt-prosthetic-hand-controller-qnx-keeps-grip/).

![The Pi's own screen, a moment after the decoder crashed mid-grip: the grip is still power](assets/screen/pi-screen-crash.jpg)

*The Pi's display (a native QNX Screen window), just after I killed the decoder in the middle
of a grip. The recording is amputee 3's forearm, replayed through `/dev/emg`.*

> Research demo. Not a medical device.

## For the judges

| To | Go to |
|---|---|
| Watch the demo | [The demo video on YouTube](https://www.youtube.com/watch?v=-TAf9Hq4uQk), 2:47 |
| See it with nothing installed | The replay page, https://jonathansolvesproblems.github.io/unspilt/ : the QNX runs in the browser (every amputee with the planted failures, amputee 1 in every mode), with a 3D model of the hand. Locally: `python3 -m http.server 8765 --directory web` |
| Check that it builds and its rules hold | `make test-unit` needs only a C compiler; `make qnx ARCH=aarch64le` and `ARCH=x86_64` build with `-Wall -Wextra -Werror` |
| Read where QNX is used | [The QNX code, file by file](#the-qnx-code-file-by-file): each QNX feature with its file and function |
| Check a number | [Results](#results): each one names the file it came from; [devpost/sources.md](devpost/sources.md) lists every outside source |
| Know what it does not do | [Limits](#limits) |

Five-minute path: this page's first screen, [src/handd/handd.c](src/handd/handd.c) (the
loop that owns the hand, 400 lines), [src/common/decision_gate.c](src/common/decision_gate.c)
(what a decision needs to be allowed to move the hand), then
[results/pi/report.json](results/pi/report.json).

## Gallery

The same story as the video, as stills, in order. Photos are from the Pi rig; the result slides are rendered from the files in `results/` by [scripts/gallery.py](scripts/gallery.py).

<table>
<tr>
<td width="50%"><img src="docs/gallery/1-promise.jpg" alt="Unspilt: a myoelectric hand controller on QNX 8.0 that keeps its grip when its own grip decoder crashes, hangs or talks nonsense."><br><sub>Unspilt: a myoelectric hand controller on QNX 8.0 that keeps its grip when its own grip decoder crashes, hangs or talks nonsense.</sub></td>
<td width="50%"><img src="docs/gallery/2-kill.jpg" alt="On the Pi the decoder is killed mid-grip. The hand controller keeps holding, QNX's SLM starts a new decoder, and the hand never moves."><br><sub>On the Pi the decoder is killed mid-grip. The hand controller keeps holding, QNX's SLM starts a new decoder, and the hand never moves.</sub></td>
</tr>
<tr>
<td width="50%"><img src="docs/gallery/3-architecture.jpg" alt="Three QNX processes carry the hand. Only the hand controller moves it, and only on decisions inside its deadline."><br><sub>Three QNX processes carry the hand. Only the hand controller moves it, and only on decisions inside its deadline.</sub></td>
<td width="50%"><img src="docs/gallery/4-hang.jpg" alt="A hung decoder never exits. The hand controller's watchdog kills it, SLM restarts it, and one buzz tells the wearer."><br><sub>A hung decoder never exits. The hand controller's watchdog kills it, SLM restarts it, and one buzz tells the wearer.</sub></td>
</tr>
<tr>
<td width="50%"><img src="docs/gallery/5-every-amputee.jpg" alt="All 11 amputees in Ninapro DB3, one row each: grips held to the end with Unspilt, and with the hand acting on every output."><br><sub>All 11 amputees in Ninapro DB3, one row each: grips held to the end with Unspilt, and with the hand acting on every output.</sub></td>
<td width="50%"><img src="docs/gallery/6-failures.jpg" alt="79 failures written down, with what each must do, before the first run. Of the 74 that hit a held grip, none let go, in QEMU or on the Pi."><br><sub>79 failures written down, with what each must do, before the first run. Of the 74 that hit a held grip, none let go, in QEMU or on the Pi.</sub></td>
</tr>
<tr>
<td width="50%"><img src="docs/gallery/7-ablations.jpg" alt="Same 79 failures, one part removed. Acting on every output: 3 grips held to the end, not 77. Watchdog off: right grips fall from 93 to 40."><br><sub>Same 79 failures, one part removed. Acting on every output: 3 grips held to the end, not 77. Watchdog off: right grips fall from 93 to 40.</sub></td>
<td width="50%"><img src="docs/gallery/8-refusal.jpg" alt="QNX security policy, enforced in QEMU: the decoder's process type is refused the servo bus (EPERM), while the hand controller's opens it."><br><sub>QNX security policy, enforced in QEMU: the decoder's process type is refused the servo bus (EPERM), while the hand controller's opens it.</sub></td>
</tr>
</table>

## How to run it

QNX version: QNX SDP 8.0 (QNX Everywhere, non-commercial licence). Targets: QEMU x86_64
(an image built with `mkqnximage`) and Raspberry Pi 4 (aarch64le, QNX's Pi 4 quick start image).
Toolchain: `qcc` (gcc 12 backend) from SDP 8.0 for the target; gcc, make and Python 3 on a
Linux host (Ubuntu 24.04, also under WSL2) for the host tools and tests. Keep the venv from step 1
active for every step: the QEMU and Pi scripts call `python3` to score runs (numpy) and to make
the screen's fonts (fontTools, Pillow).

### 1. Host: data, models, and the checks that need no QNX

```bash
sudo apt install build-essential python3-venv      # gcc, make, venv (stock Ubuntu lacks the last two)
make test-unit                                     # the C rule tests: needs only a C compiler, no data
python3 -m venv .venv && . .venv/bin/activate && pip install -r requirements.txt
scripts/fetch_ninapro.sh                 # Ninapro DB3, 11 subjects, about 3.9 GB
python host/export.py                    # models/, streams/, results/reference/
python host/make_fault_plan.py           # faults/ (already committed: the pre-registered plan)
make test                                # C rule tests, fault-plan tests, C == Python on every decision
```

`host/export.py` retrains the committed models; they can come back different in the 12th
decimal of a few confidences, which `make test` allows for.

### See it without anything installed

The view plays the QNX runs in a browser, at https://jonathansolvesproblems.github.io/unspilt/ or locally: every amputee with the
planted failures, and amputee 1 with no failures, with the watchdog off, and acting on every
decision. It says
when the decoder crashed, hung, was killed or came back, and what the hand did meanwhile.
Locally:

```bash
python3 -m http.server 8765 --directory web    # then open http://localhost:8765/
```

`python host/build_replays.py` rebuilds `web/replay/` from `results/qnx/`; it needs step 1's
streams, so it is not part of seeing it.

On the Pi, `unspilt-web` serves the same page and it follows the live hand.

### 2. QNX in QEMU

Needs QEMU with KVM and libvirt's `virbr0` bridge on the host
(`sudo apt install qemu-system-x86 libvirt-daemon-system bridge-utils`), and the SDP base
package `com.qnx.qnx800` (nothing else). The first `mkqnximage --run` asks for sudo once to
let QEMU use `virbr0` (it makes `qemu-bridge-helper` setuid and adds `allow virbr0` to
`/etc/qemu/bridge.conf`).

```bash
source ~/qnx800/qnxsdp-env.sh
[ -f ~/.ssh/id_ed25519 ] || ssh-keygen -q -t ed25519 -N '' -f ~/.ssh/id_ed25519
mkdir -p ~/unspilt-image && cd ~/unspilt-image
mkqnximage --type=qemu --ssh-ident=$HOME/.ssh/id_ed25519.pub --hostname=unspilt \
           --data-size=1024 --run=-h      # builds the image and boots it in the background
mkqnximage --getip                        # the VM's address on virbr0
cd -                                      # back to this repository
make qnx ARCH=x86_64 && make qnx ARCH=aarch64le     # qcc, -Wall -Wextra -Werror
MODES="clean faults nowatchdog raw" scripts/qemu_eval.sh   # deploy, replay 11 subjects, score
```

`qemu_eval.sh` copies the binaries, models, streams, fault plans and the SDP's `slm` (the
default image has none) to `/data/unspilt` on the VM, replays each amputee in real time
under a private SLM instance, fetches the logs to `results/qnx/` and runs
`host/score_qnx.py`. Each subject takes one to two minutes per mode.

To see it run on its own, build an image that boots straight into Unspilt: the image's
own SLM starts the hand controller, the EMG resource manager replaying amputee 1 on a
loop, the decoder and the web view on port 8080
([image/qemu/slm.custom](image/qemu/slm.custom)).

```bash
scripts/qemu_boot.sh plain                    # image in ~/unspilt-boot, no security policy
ssh root@$(cd ~/unspilt-boot && mkqnximage --getip)
cat /dev/hand                                 # the hand's status, live
slay -s SEGV decoder                          # a crash: SLM restarts it, the grip holds
slay -s STOP decoder                          # a hang: the hand controller kills it after 400 ms
```

The live view is at `http://<that address>:8080/` from the machine running QEMU.

The security policy check uses a second image in `~/unspilt-image-sp`:

```bash
scripts/qemu_secpol.sh record    # --secpol=develop: replay typed, record the policy
scripts/qemu_secpol.sh enforce   # --secpol=secure with the recording minus the decoder's bus grant
```

### 3. Raspberry Pi 4 with sensors and a hand

See [HARDWARE.md](HARDWARE.md). Uses QNX's Pi 4 quick start image
(`com.qnx.qnx800.quickstart.rpi4`), which already starts the SPI and I2C drivers the code
opens. `scripts/deploy_pi.sh <pi-ip>` builds and installs. `handtest` moves the servos
with handd stopped (a grip, one servo, a sweep), and the hand's pulse widths live in
[config/grips.conf](config/grips.conf), which handd reads, so tuning a new hand needs no
rebuild. The grips in that file were measured on the hand with `handtest`.

With an HDMI monitor attached, `start_replay.sh` and `start_live.sh` also open Unspilt's
own screen on the Pi: the grip the hand holds, what the person was asked for, whether the
hand is holding on its own, and the muscle levels per sensor, big enough to film beside the
hand. To have the Pi boot straight into the replay demo:

```bash
sudo /data/unspilt/boot_hook.sh install     # once: one guarded line in post_startup.sh
sudo touch /data/unspilt/boot.on            # on; sudo rm /data/unspilt/boot.on turns it off
```

`/data/unspilt/boot.mode` set to `live` boots the sensors instead, once a calibrated model
exists.

## How it is built

```
   forearm EMG                                                        servo hand
       |                                                                  ^
  emgd (priority 50)        decoder (priority 20)        handd (priority 60, SCHED_FIFO)
  /dev/emg resource  --->   features + LDA every   --->  deadline check, grip rules,
  manager, 1 ms timer       50 ms, MsgSend to            watchdog, PCA9685 on I2C,
  pulse, io_notify          handd's named channel        /dev/hand status
                            (may crash: SLM restarts it; may hang: handd kills it)
```

### The QNX code, file by file

| QNX feature | File and function | What it does there |
|---|---|---|
| Resource manager, `/dev/emg` | [src/emgd/emgd.c](src/emgd/emgd.c): `io_read()`, `io_notify()`, `io_devctl()`, `main()` | Hands out sample frames with a read position per client; `io_notify()` makes `poll()` work; devctl starts, pauses and reports |
| Kernel timer and pulse, 1 ms | [src/emgd/emgd.c](src/emgd/emgd.c): `on_tick()`, set up with `pulse_attach()` and `timer_create()` in `main()` | Samples the ADC (or steps the replay) once a millisecond at priority 50 and stamps each frame with the time it became readable |
| SPI driver client | [src/emgd/source_mcp3208.c](src/emgd/source_mcp3208.c): `mcp_read_channel()` | Reads the MCP3008 or MCP3208 through io-spi (`DCMD_SPI_DATA_XCHNG`) |
| Native message passing | [src/decoder/decoder.c](src/decoder/decoder.c): `connect_hand()` (`name_open()`), `MsgSend()` in `main()`; [src/handd/handd.c](src/handd/handd.c): `ChannelCreate()`, `name_attach()`, `MsgReceive()` in `main()` | Each decision goes to the hand controller as one message, and the reply says what the hand did with it |
| Fixed-priority channel, SCHED_FIFO | [src/handd/handd.c](src/handd/handd.c): `main()`, the `ChannelCreate(_NTO_CHF_FIXED_PRIORITY ...)` call | The hand's loop stays at priority 60 while it handles a message from the priority-20 decoder, instead of dropping to the sender's priority |
| The deadline | [src/common/decision_gate.c](src/common/decision_gate.c): `gate_check()` | A decision may move the hand only if it is newer than the last one and arrived within 25 ms of its last sample becoming readable; tested in [tests/test_gate.c](tests/test_gate.c) |
| The grip rules | [src/common/grip_controller.c](src/common/grip_controller.c): `grip_ctrl_step()` | Four agreeing decisions close the hand, six clear "open" decisions let go, everything else keeps the grip; tested in [tests/test_controller.c](tests/test_controller.c) |
| Watchdog pulse, killing a hung decoder | [src/handd/handd.c](src/handd/handd.c): the `PULSE_WATCHDOG` branch of `main()` | A 50 ms kernel timer pulse notices a silent decoder (the hand is then holding on its own) and kills one that has stopped answering, so SLM can restart it |
| SLM (System Launch and Monitor) | [config/slm-live.xml](config/slm-live.xml), [target/start_replay.sh](target/start_replay.sh), [config/slm-eval.xml.in](config/slm-eval.xml.in) | Starts every component at its priority, restarts the decoder when it dies, restarts the screen without touching the hand |
| Resource manager, `/dev/hand` | [src/handd/status.c](src/handd/status.c): `status_thread()`, `io_read()`, `format_status()` | One line of JSON per read, from a thread that starts at priority 10 and takes each reader's priority while it serves it; the status lock has priority inheritance (`main()` in handd.c) |
| slog2 | [src/handd/status.c](src/handd/status.c): `slog_open()`, `slog_event()`, `logger_thread()` | Every decoder silence, kill and restart goes to the system log (`slog2info -b unspilt_hand`) from the lowest-priority thread |
| I2C driver client | [src/handd/hand_output.c](src/handd/hand_output.c): `hand_out_set_grip()`, `i2c_write()` | Sets the PCA9685's six servo channels in one `DCMD_I2C_SEND`; a write the board does not acknowledge is counted and retried every 50 ms |
| GPIO resource manager | [src/handd/cue.c](src/handd/cue.c): `cue_thread()`, `gpio_cmd()` | Buzzes the vibration motor on GPIO17 through `/dev/gpio/17` when the hand starts holding on its own |
| Screen (graphics) | [src/screen/unspilt_screen.c](src/screen/unspilt_screen.c): `main()`; [src/screen/render.c](src/screen/render.c): `scr_draw()`; [src/screen/narrate.c](src/screen/narrate.c): `narrator_say()` | A full-screen native Screen window on the Pi's display, drawn in software from `/dev/hand` and `/dev/emg`; an SLM component at priority 8, below the hand's own processes |
| Security policy | [config/secpol/](config/secpol/), [target/secpol_check.sh](target/secpol_check.sh), [src/tools/secprobe.c](src/tools/secprobe.c): `probe()` | Recorded with `secpolgenerate`, enforced with `--secpol=secure`; each component starts in its own type and the decoder's type is refused the I2C bus |
| Boot | [scripts/qemu_boot.sh](scripts/qemu_boot.sh), [image/qemu/](image/qemu/); [target/boot_hook.sh](target/boot_hook.sh), [target/boot.sh](target/boot.sh) | In QEMU the image's own SLM starts Unspilt at boot, typed, under the enforced policy. On the Pi one guarded line in the quick start image's `post_startup.sh` starts it while `/data/unspilt/boot.on` exists |
| Fitting on the target | [src/tools/calibrate.c](src/tools/calibrate.c): `main()`, `fit_check()`; [src/common/lda_train.c](src/common/lda_train.c): `lda_train_stream()` | Shows each grip on the hand, records the wearer's muscles, trains the decoder on the device and checks it on the repetition it did not see |

Only these may move the hand: a decision from the decoder that said hello, that passed
`gate_check()` and `grip_ctrl_step()`;
the calibration prompt (`UNSPILT_MSG_SHOW`), which handd refuses unless it was started with
`-C`, refuses from the decoder, and ends when the calibration tool exits or dies; and, in
the replays only (`-H`), the recording's "the wearer opens the hand before this attempt"
marks.

## Results

Ninapro DB3, held-out repetitions 2 and 5: 126 grip attempts by 11 amputees. Each recording
is replayed in real time on QNX 8.0 through `/dev/emg`, the decoder and the hand controller,
each its own process, and scored against the movement the person was asked to make
([host/score_qnx.py](host/score_qnx.py)). Four modes per amputee, 44 runs per target.

| | Unspilt | Unspilt, 79 planted failures | Watchdog off, same failures | Acting on every decoder output, same failures |
|---|---|---|---|---|
| Held from grip to the end of the rest after it | 77 | 77 | 25 | 3 |
| Let go during the attempt | 6 | 6 | 5 | 116 |
| Moved on its own in the rest | 13 | 13 | 10 | 114 |
| Right grip on the first try | 93 | 93 | 40 | 71 |
| Decisions made | 24,400 | 24,090 | 8,585 | 24,092 |

Source: [results/qnx/report.json](results/qnx/report.json) (QEMU x86_64, the build in this
repository) and [results/pi/report.json](results/pi/report.json) (Raspberry Pi 4, the build
of the same morning, before the last fixes to failure paths a replay does not reach: a servo
board that never answers, a closed `/dev/emg`, a decision from a process other than the
decoder), all run on Dec 12. The table is the QEMU run. The Pi gives the same grip results in
every mode. Decision counts in the failure runs differ by a few between runs, with how many
decisions each restart costs.

- **No failures planted:** all 24,400 decisions are identical to the Python reference
  ([results/reference/](results/reference/)), in 11 of 11 runs on each target, and none
  missed the 25 ms deadline.
- **79 planted decoder failures**, one 0.5 s after the hand closed, in every attempt where
  the reference hand closed into the intended grip and kept it to the end of the rest
  after it. That is 79 attempts: the 77 in the table count only grips reached while the
  person was still making the movement, and in 2 more the hand closed just after. Failures
  are planted only where the hand already held without them, so each one tests whether a
  failure can take a grip away. The plan and the expected outcome of each were committed
  before the first run ([faults/expected.json](faults/expected.json)).

  In 74 of the 79 the hand was holding a grip, and **it held through all 74, on both
  targets**. In the other 5 the intended grip was "open", and the hand stayed open in all 5.

  The garbage is random in every run, and an earlier QEMU run of the same plan that morning
  (same hand controller and decoder, the previous night's `emgd`) had one miss: on an open
  hand, a burst of random grips named lateral four times in a row, which is exactly what the
  rule takes to close a hand, so the open hand closed (amputee 3, attempt 1,
  [results/qnx-dec12-first/](results/qnx-dec12-first/)). For one burst of 20 random decisions
  the exact odds are about 1 in 87 of closing an open hand, and about 1 in 40,000 of opening
  a held grip ([host/garbage_odds.py](host/garbage_odds.py)).

| Planted failure | Grip held, QEMU | Grip held, Pi |
|---|---|---|
| Crash (SIGSEGV): SLM restarts the decoder | 20 of 20 | 20 of 20 |
| Hang: the hand controller kills it after 400 ms, SLM restarts it | 20 of 20 | 20 of 20 |
| Garbage: 20 decisions of random grips at full confidence | 20 of 20 | 20 of 20 |
| Late: 10 decisions sent 200 ms late, all ignored | 19 of 19 | 19 of 19 |

- **Watchdog off:** the grip still holds through each failure, but the first hang never
  ends. The decoder never decides again, so the hand stays in that grip for the rest of the
  recording and right grips on the first try fall from 93 to 40. That is what the kill and
  SLM's restart are worth.
- **Acting on every decoder output** (no deadline, no grip rules): a held grip survived 5
  of the 74 failures planted while it held one, and the hand let go during 116 of 126
  attempts.

**On the Raspberry Pi 4** the 44 runs moved the real hand: every run reports the PCA9685
servo board as its output and no failed I2C write
([scripts/pi_eval.sh](scripts/pi_eval.sh), the `*.status.json` files in
[results/pi/](results/pi/)).

**The cup shot in the video** loops one held-out power attempt by amputee 9 and then their
own "open" attempt, with no reset mark before the open, so the hand lets go of the cup only
when their open signal says so ([scripts/cup_loop.py](scripts/cup_loop.py), which also checks
the loop against the Python reference at 20 window alignments: clean at all 20).

**The rule** (close after 4 agreeing decisions, let go after 6 clear "open" decisions) was
chosen on the training repetitions only, by a rule written before the run
([host/tune.py](host/tune.py), [results/tuning.json](results/tuning.json)).

**The C code against the reference.** The C decoder and controller reproduce the Python
reference on all 24,400 decisions, and the decoder trained in C from a calibration stream
reproduces the scikit-learn model on every decision (`make test`). On the QNX target itself,
for all 11 amputees, the decoder trained there gives the reference's decisions row for row
([scripts/qemu_trainer.sh](scripts/qemu_trainer.sh), [results/qnx-trainer/](results/qnx-trainer/)).

**What a decision needs to move the hand** is tested without QNX, in
[tests/test_gate.c](tests/test_gate.c) and [tests/test_controller.c](tests/test_controller.c)
(`make test-unit`): a repeated or out-of-order decision, one with no timestamp or one from
the future, one whose confidence is not a number, and one that arrives late cannot move the
hand.

**Under an enforced security policy** (a second QEMU image, `--secpol=secure`): the policy
is the one QNX's `secpolgenerate` recorded while Unspilt ran, minus one grant, the
decoder's connection to the I2C bus ([config/secpol/](config/secpol/)). The hand
controller's type opens the bus; the decoder's type is refused with EPERM; amputee 1's
replay is still identical to the reference, with all four planted failures held
([results/qnx-secpol-secure/](results/qnx-secpol-secure/)). QEMU has no I2C hardware, so a
stand-in driver serves `/dev/i2c1`. The image that boots straight into Unspilt passes the
same check under its own enforced policy, with the web view working and a hand-triggered
crash and hang recovered ([results/qnx-boot-enforce/](results/qnx-boot-enforce/)). Both
checks were run again on Dec 12 on the build in this repository.

Every number here is a count from my own software's runs. Restart times and other timings
of QNX services are left out on purpose: the QNX Everywhere licence (section 4.6(i))
excludes performance evaluations of QNX-provided software.

## Limits

- **It does not make the decoder right.** 33 of 126 attempts never reached the intended
  grip while the person made the movement. Of the 93 that did, 16 did not hold to the end:
  the hand let go during 6 and moved in the rest after 10. It also moved in the rest after
  3 of the attempts it never completed, 13 in all. Amputee 7 (10 electrodes,
  the hardest recording) reached a grip once in 12 attempts.
- **The hand closes slowly.** Four agreeing decisions come first. Per amputee, the median
  time from the start of the movement to the grip runs from 350 ms to 1.1 s for ten of
  them ([results/reference/summary.json](results/reference/summary.json)). A fitting would
  trade this against the let-go rate.
- **Garbage can pass for a choice.** A decoder that names the same grip four times in a
  row at high confidence looks exactly like a wearer choosing it, so random garbage can
  close an open hand: it happened once in my runs of Dec 12, and the odds are about 1 in 87
  per burst. Letting go of a held grip
  takes six clear "open" decisions, so garbage almost never opens one.
- **The graded numbers are recordings, not wearers.** Amputees' recordings replayed in real
  time, not people wearing the hand.
- **The demo hand is a hobby hand.** A Hiwonder uHand UNO: its thumb bends on one axis and
  never reaches the index tip, so its pinch and lateral are the nearest shapes, not contact
  grips. The controller sends the same six grips to any hand; only
  [config/grips.conf](config/grips.conf) changes.
- **Nothing notices a hung hand controller.** SLM restarts any component that dies, and a
  restarted hand controller leaves the servos where they were, but nothing watches the hand
  controller or `/dev/emg` for a hang, and an I2C transfer that never returns would stop the
  hand controller. They are the small parts that must not fail.
- **Holding is the only safe state.** If the decoder never comes back (SLM's restart budget
  spent), the hand stays in its grip, and nothing lets the wearer force it open.
- **The deadline trusts the time stamp.** emgd stamps each sample frame with the time it
  became readable, and the decoder relays that stamp with its decision. A decoder that lied
  about it would pass the deadline check; the grip rules would still apply. No decision
  missed the deadline in the clean runs on either target, so the late-decision failures are
  what exercise it.
- **The replays reset the hand before each attempt.** In the graded runs (`-H`), the
  recording's "the wearer opens or closes the hand before this attempt" marks set the hand
  directly, outside the gate, as the person would.
- **The security policy ran in QEMU, not on the Pi.** The Pi's quick start image runs
  without one.
- A research demo, not a medical device.

## Data

Ninapro DB3 is downloaded by `scripts/fetch_ninapro.sh` from ninapro.hevs.ch and never
committed. Please cite Atzori et al., "Electromyography data for non-invasive
naturally-controlled robotic hand prostheses", Scientific Data 1, 140053 (2014).

## License

MIT, see [LICENSE](LICENSE). The Pi screen includes stb_truetype by Sean Barrett (public
domain or MIT, [third_party/stb/](third_party/stb/)) and draws with the Ysabeau fonts (The
Ysabeau Project Authors, SIL Open Font License, [web/fonts/OFL.txt](web/fonts/OFL.txt)).
