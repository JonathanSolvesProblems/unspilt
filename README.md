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

The view plays recorded runs in a browser. Locally:

```bash
python3 -m http.server 8765 --directory web    # then open http://localhost:8765/
```

On the Pi, `unspilt-web` serves the same page and it follows the live hand.

### 2. QNX in QEMU

Status: written, not yet run (the QNX SDP is being installed). This section will carry
the exact commands from the first clean run.

```bash
source ~/qnx800/qnxsdp-env.sh
mkdir ~/unspilt-image && cd ~/unspilt-image
mkqnximage --type=qemu --ssh-ident=$HOME/.ssh/id_ed25519.pub --run=-h
cd - && scripts/qemu_eval.sh             # builds, deploys, replays all 11 subjects, scores
```

### 3. Raspberry Pi 4 with sensors and a hand

See [HARDWARE.md](HARDWARE.md). Not yet run.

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
| Security policy | [config/unspilt.secpol](config/unspilt.secpol): the decoder has no path to the I2C bus |
| Hardware drivers | MCP3208 ADC over io-spi ([src/emgd/source_mcp3208.c](src/emgd/source_mcp3208.c)); PCA9685 over the I2C resource manager ([src/handd/hand_output.c](src/handd/hand_output.c)) |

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
on every decision (`make test`). QNX runs on QEMU and the Pi: not yet.

## Data

Ninapro DB3 is downloaded by `scripts/fetch_ninapro.sh` from ninapro.hevs.ch and never
committed. Please cite Atzori et al., "Electromyography data for non-invasive
naturally-controlled robotic hand prostheses", Scientific Data 1, 140053 (2014).

## License

MIT, see [LICENSE](LICENSE).
