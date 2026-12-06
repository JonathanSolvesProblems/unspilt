# Unspilt

A controller for a myoelectric prosthetic hand, on QNX 8.0. It reads forearm muscle
signals, picks the grip the wearer means, and never lets go on its own: the grip decoder
runs as its own process and is allowed to fail, while the hand controller, a separate
real-time process, only acts on decisions that arrive inside a deadline and keeps holding
when the decoder is late, wrong or dead.

Tested on Ninapro DB3, recordings of 11 transradial amputees (Atzori et al., Scientific
Data 2014), replayed in real time through the controller and scored against the movement
each person was asked to make.

> Research demo. Not a medical device.

## How to run it

QNX version: QNX SDP 8.0 (QNX Everywhere, non-commercial licence). Targets: QEMU x86_64
(QNX quick start image built with `mkqnximage`) and Raspberry Pi 4 (aarch64le).
Toolchain: `qcc` (gcc 12 backend) from SDP 8.0 for the target; gcc and Python 3 on a
Linux host (Ubuntu 24.04, also under WSL2) for the host tools and tests.

### 1. Host: data, models, and the checks that need no QNX

```bash
python3 -m venv .venv && .venv/bin/pip install -r requirements.txt
scripts/fetch_ninapro.sh                 # Ninapro DB3, 11 subjects, about 3.9 GB
.venv/bin/python host/validate_db3.py    # results/validation_db3.json
.venv/bin/python host/export.py          # models/, streams/, results/reference/
.venv/bin/python host/make_fault_plan.py # faults/ (already committed: the pre-registered plan)
make test                                # C rule tests, fault-plan tests, C == Python on every decision
```

### See it without anything installed

The view plays the QNX runs in a browser: every amputee with the planted failures, and
amputee 1 with no failures, with the watchdog off, and acting on every decision. It says
when the decoder crashed, hung, was killed or came back, and what the hand did meanwhile.
Locally:

```bash
python3 -m http.server 8765 --directory web    # then open http://localhost:8765/
.venv/bin/python host/build_replays.py         # rebuilds web/replay/ from results/qnx/
```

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
rebuild. Not yet run on the Pi.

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

| QNX feature | Where |
|---|---|
| Resource managers | `/dev/emg` in [src/emgd/emgd.c](src/emgd/emgd.c) (per-client read position, `io_notify` so `poll()` works, devctl); `/dev/hand` in [src/handd/status.c](src/handd/status.c) |
| Native message passing | decoder to handd: `name_attach()` / `name_open()` / `MsgSend()` / `MsgReceive()` in [src/handd/handd.c](src/handd/handd.c) and [src/decoder/decoder.c](src/decoder/decoder.c) |
| Pulses and kernel timers | 1 ms acquisition tick in emgd; 50 ms watchdog pulse in handd (`timer_create` with `SIGEV_PULSE`) |
| Real-time scheduling | handd SCHED_FIFO 60, emgd 50, decoder 20; status and logger threads at 10 and 5; mutex priority inheritance on the status lock |
| Microkernel isolation and SLM | decoder in its own process, restarted by SLM ([config/slm-eval.xml.in](config/slm-eval.xml.in)); handd kills a hung decoder |
| Security policy | [config/secpol/](config/secpol/): recorded by `secpolgenerate`, enforced with `--secpol=secure`; each component starts in its own type from SLM; the decoder's type is refused the I2C bus ([target/secpol_check.sh](target/secpol_check.sh)) |
| Startup and boot | [scripts/qemu_boot.sh](scripts/qemu_boot.sh): mkqnximage snippets ([image/qemu/](image/qemu/)) make the system's own SLM start Unspilt at boot, typed, under its enforced policy |
| System logging | handd posts each decoder silence, kill and restart to slog2 (`slog2info -b unspilt_hand`) from its lowest-priority thread ([src/handd/status.c](src/handd/status.c)) |
| Hardware drivers | MCP3008 or MCP3208 ADC over io-spi, raw or envelope sensors ([src/emgd/source_mcp3208.c](src/emgd/source_mcp3208.c)); PCA9685 over the I2C resource manager ([src/handd/hand_output.c](src/handd/hand_output.c)) |

## Results so far

Ninapro DB3, held-out repetitions 2 and 5, 126 grip attempts by 11 amputees, replayed
through the controller and scored against the movement each person was asked to make
([results/reference/summary.json](results/reference/summary.json)). Same decoders, three
rules for when the hand moves:

| | Unspilt's rule | Acting on every decoder output |
|---|---|---|
| Held from grip to the end of the rest after it | 77 | 5 |
| Let go during the attempt | 6 | 113 |
| Moved on its own in the rest | 13 | 114 |
| Right grip on the first try | 93 | 71 |

The rule (close after 4 agreeing decisions, let go after 6 clear "open" decisions) was
chosen on the training repetitions only, by a rule written before the run
([host/tune.py](host/tune.py), [results/tuning.json](results/tuning.json)). Its cost is
speed: a median 514 ms from the start of the movement to the grip.

The C code on the device reproduces the Python reference on all 25,000 decisions, and the
decoder trained on the device from a calibration stream reproduces the scikit-learn model
on every decision (`make test`). On the QNX target itself, for all 11 amputees, the decoder
trained there gives the reference's decisions row for row
([scripts/qemu_trainer.sh](scripts/qemu_trainer.sh), [results/qnx-trainer/](results/qnx-trainer/)).
The fitting flow runs on QNX too: `calibrate` showed each of the six grips on the hand twice,
recorded, trained a model on the target and ran its fit check
([target/calibrate_smoke.sh](target/calibrate_smoke.sh); with no arm following the prompts,
the model itself means nothing).

### On QNX 8.0 (QEMU, Nov 30)

All 11 recordings replayed in real time through `/dev/emg`, the decoder and the hand
controller, each as its own process ([results/qnx/report.json](results/qnx/report.json),
scored by [host/score_qnx.py](host/score_qnx.py)):

- **Clean:** 24,400 decisions, identical to the Python reference on every one, in all 11
  runs. Same 77, 6, 13 and 93 as the table above. None missed the 25 ms deadline.
- **79 planned decoder faults**, one 0.5 s into every grip that held in the reference
  ([faults/](faults/), written before the first run). The grip held through all 79, and the
  grip results are the same 77, 6, 13 and 93 as without faults:

| Fault | Grip held |
|---|---|
| Crash (SIGSEGV), SLM restarts the decoder | 20 of 20 |
| Hang, the hand controller kills it after 400 ms, SLM restarts it | 20 of 20 |
| Garbage: 20 decisions of random grips at full confidence | 20 of 20 |
| Late: 10 decisions sent 200 ms late, all ignored | 19 of 19 |

Restart times are left out on purpose: they would time SLM, which is QNX middleware, and
the QNX Everywhere licence (section 4.6(i)) excludes performance evaluations of QNX-provided
software.

Two more runs with the same 79 faults: one with the hand controller's watchdog off, one
with the hand acting on every decoder output as it arrives (no deadline, no grip rules):

| | Unspilt | Watchdog off | Acting on every decoder output |
|---|---|---|---|
| Held from grip to the end of the rest after it | 77 | 25 | 3 |
| Let go during the attempt | 6 | 5 | 116 |
| Right grip on the first try | 93 | 40 | 71 |
| Decisions made | 24,097 | 8,588 | 24,088 |

With the watchdog off, the first hang never ends: the hand keeps its grip, but the decoder
never decides again, so the hand stays in that grip for the rest of the recording. Acting
on every output, the grip held through 5 of the 79 faults.

**On the Raspberry Pi 4 (Dec 6)**, QNX 8.0 quick start image: the same 44 runs
([scripts/pi_eval.sh](scripts/pi_eval.sh), [results/pi/report.json](results/pi/report.json))
give the same grip results in every mode, and the clean runs match the Python reference
decision for decision in all 11.

**Under an enforced security policy** (a second QEMU image, `--secpol=secure`): the policy
is the one QNX's `secpolgenerate` recorded while Unspilt ran, minus one grant, the
decoder's connection to the I2C bus ([config/secpol/](config/secpol/)). The hand
controller's type opens the bus; the decoder's type is refused with EPERM; amputee 1's
replay is still identical to the reference, with all four planted faults held
([results/qnx-secpol-secure/](results/qnx-secpol-secure/)). QEMU has no I2C hardware, so a
stand-in driver serves `/dev/i2c1`. The image that boots straight into Unspilt passes the
same check under its own enforced policy, with the web view working and a hand-triggered
crash and hang recovered ([results/qnx-boot-enforce/](results/qnx-boot-enforce/)).

Decision timings come from my software in an emulator on a laptop, and say nothing about
QNX's own performance. Not yet run on the Pi.

## Data

Ninapro DB3 is downloaded by `scripts/fetch_ninapro.sh` from ninapro.hevs.ch and never
committed. Please cite Atzori et al., "Electromyography data for non-invasive
naturally-controlled robotic hand prostheses", Scientific Data 1, 140053 (2014).

## License

MIT, see [LICENSE](LICENSE).
