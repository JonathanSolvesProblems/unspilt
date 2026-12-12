# Hardware for Unspilt

Everything hangs off one Raspberry Pi 4 running QNX 8.0 (the quick start image). Nothing is
soldered: the chips and sensors sit on breadboards, and the drawings in
[docs/wiring.html](docs/wiring.html) show every wire.

| Part | On the Pi | Driven from |
|---|---|---|
| Hiwonder uHand UNO, a five-finger servo hand (six servos) | PCA9685 servo board on I2C1, address 0x40 (pins 1, 3, 5, 6) | [src/handd/hand_output.c](src/handd/hand_output.c) |
| Muscle sensors on the forearm (Muscle Sensor V3 type, envelope output), two for the demo, up to eight | MCP3008 ADC on SPI0 CE0 (pins 17, 19, 21, 23, 24, 25), a 15 k / 10 k divider on each sensor output | [src/emgd/source_mcp3208.c](src/emgd/source_mcp3208.c) |
| Vibration motor module, the wearer's cue | GPIO17 (pin 11), 5 V and ground | [src/handd/cue.c](src/handd/cue.c) |
| HDMI display | micro-HDMI | [src/screen/](src/screen/), through QNX Screen |
| Laptop, for SSH and the web view | Ethernet | [src/tools/unspilt_web.c](src/tools/unspilt_web.c) |

## Parts

| Part | For |
|---|---|
| Raspberry Pi 4 Model B (4 GB), 64 GB microSD, its USB-C supply | QNX 8.0 quick start image |
| Hiwonder five-finger right hand (uHand UNO) | The hand |
| PCA9685 16-channel PWM board | The servo driver on I2C1 |
| 15 cm servo extension leads | Reach from the hand's servos to the PCA9685 |
| 5 V 6 A supply with a screw-terminal adapter | Servo power on the bench (mains) |
| 4 x AA NiMH in a holder with leads | Servo power whenever electrodes are on skin |
| 1000 uF electrolytic capacitor | Across the servo supply |
| Vibration motor module (5 V, MOS driver) | The wearer's cue when the hand holds on its own |
| MCP3008-I/P | The 8-channel ADC on SPI0 (the code also takes a 12-bit MCP3208, `-A 3208`) |
| Muscle Sensor V3-type EMG modules, each with a cable and 3 electrodes | The live arm |
| Two 9 V batteries with snap leads | The sensors' +9 V and -9 V rails |
| 15 k and 10 k resistors (1%), 0.1 uF ceramic capacitors | The divider and filter on each sensor output, and the ADC's decoupling |
| Breadboards (one half-size for the chip, one full-size for the sensors), jumper wires | No soldering anywhere |
| USB power bank | The Pi's supply whenever electrodes are on skin |
| Multimeter | Checking the rails before anything touches skin |
| micro-HDMI cable, Ethernet cable, microSD reader | Display, network, flashing |

The demo needs only the first four rows and a supply: with no sensors attached, `emgd`
replays an amputee's recording into `/dev/emg` at its real rate, and the decoder and the
hand controller cannot tell it from a live arm.

## What it is for

```
  replay:     Ninapro DB3 amputee recording ──────────► Raspberry Pi 4 (QNX 8.0) ──I2C──► PCA9685 ──► servo hand
              (replayed in real time by emgd)            /dev/emg  decoder  /dev/hand     (16-ch PWM)   (5 fingers)

  live arm:   forearm ── 2 to 8 sensors ──► MCP3008 ADC ──SPI──► (same Pi, same programs)
                       (envelope, 1 kHz)   (8 channels)
```

The replay demo needs no sensors: emgd replays an amputee's recording into `/dev/emg` at its
real rate, exactly as in the QNX runs in the README, and the decoder and hand controller
cannot tell it from a live arm. With the sensors on: the V3 boards output the muscle
envelope rather than raw EMG, so emgd runs with `-E`, which skips the DC-bias tracker (it
would otherwise erase a held grip), and the live model comes from the wearer's own
calibration (step 6).

QNX's own Pi samples (gitlab.com/qnx/projects/hardware-component-samples, tested on a Pi 4B
with the QNX 8.0 quick start image) already cover SPI ADCs (MCP3008), I2C, and PWM servos,
so every part has a known path on QNX.

## Safety (read before the sensors touch skin)

Anything with electrodes on the body must have no path to mains power while they are on.
With these sensors that matters more than usual: each board's reference electrode is on
circuit ground, and circuit ground is shared by the ADC, the Pi and the servo board.

While electrodes are on skin:

- Sensors: the two 9 V batteries only.
- Pi: the USB power bank, not plugged in to charge.
- Servos: the 4 x AA NiMH pack in the PCA9685 screw terminal, not the 5 V 6 A adapter.
- Laptop: on battery. Unplug the HDMI display.
- The Pi's Ethernet cable may stay in: Ethernet ports are isolated by transformers.

The two mains adapters (the Pi's USB-C supply and the 5 V 6 A servo supply) are for bench
work with no electrodes on. Check the rails with the multimeter before any sensor goes on
(`docs/wiring.md`). This is a research demo, not a medical device.

## Setting it up

After step 4 the hand runs from a replayed amputee recording. Steps 5 and 6 add the live
sensors, step 7 the wearer's cue.

0. Update the Pi's firmware first, as QNX's guide asks: boot Raspberry Pi OS from the spare
   card once and run its firmware update. Then put the QNX card in.
1. Flash the QNX 8.0 Pi 4 quick start image (`com.qnx.qnx800.quickstart.rpi4` from the QNX
   Software Center, which installs it under `~/qnx80x/images`) with Raspberry Pi Imager
   ("Use custom", then "No" to OS customisation). Log in over SSH as `qnxuser` (password
   `qnxuser`); qnxuser is in the sudo group. From Windows' own ssh add `-m hmac-sha2-256`.
   I use Ethernet (I did not get Wi-Fi going on this Pi and did not need it). QNX 8.0 boots
   on the 4 GB Pi and sees all 4 GB; `/dev/io-spi/spi0/dev0`, `/dev/i2c1` and `/dev/gpio`
   are there.
2. Wire per `docs/wiring.md`: MCP3008 on SPI0 CE0; PCA9685 on I2C1 (address 0x40);
   sensors to ADC channels 0 to 7 around the forearm; servos on PCA9685 channels 0 to 5.
   The quick start image already starts both buses at boot (`/dev/io-spi/spi0/dev0`,
   `/dev/i2c1`), and it has `slm`.
3. Run `scripts/deploy_pi.sh <pi-ip>`: builds for aarch64le, stages the files as qnxuser,
   installs them to `/data/unspilt` with one `sudo` (it asks for qnxuser's password).
   `scripts/pi_eval.sh <pi-ip>` runs the full amputee evaluation on the Pi, as
   `qemu_eval.sh` does in QEMU. `sudo /data/unspilt/start_replay.sh s3` starts the main demo;
   `sudo /data/unspilt/stop_demo.sh` stops it and opens the hand. Never `slay slm`: the
   board's boot SLM runs sshd and Wi-Fi, and that stops it too.
4. The hand on its own, before any sensor, on the 5 V 6 A supply: `handtest cycle` shows
   every grip in turn. Then for each finger, `handtest sweep <servo> [from] [to]` steps it
   (1000 to 2000 us unless told otherwise); note where it is straight and where fully curled, copy `config/grips.conf` to
   the Pi, adjust the rows, and check each with
   `handtest -G /data/unspilt/config/grips.conf grip power` (and so on). handd reads the same
   file. Servos: 0 thumb, 1 index, 2 middle, 3 ring, 4 little, 5 the sixth axis (thumb
   rotation or the wrist, depending on the hand).
   For the Hiwonder uHand UNO: channels confirmed in that order (its sixth
   servo turns the wrist), fingers straight at 2300 us and curled at 700, the thumb the other
   way round, most folded at 2500 and quiet there; `config/grips.conf` holds the six grips
   for it. Its thumb bends on one axis and never reaches the palm or the index tip, so pinch
   and lateral are the nearest shapes, not contact grips (checked by eye from the side).
5. The sensors, two for the demo (`docs/wiring.md`, "EMG sensors"). Stop anything running
   first (`sudo /data/unspilt/stop_demo.sh`).
   - The ADC alone, no electrodes, Pi on its own supply: wire the MCP3008, then
     `sudo /data/unspilt/bin/emgd -a -A 3008 -E -c 2 -r 1000 &` and
     `/data/unspilt/bin/emgctl levels 20`. Put one jumper from MCP3008 pin 1 (CH0) to the
     3.3 V rail and one from pin 2 (CH1) to GND: sensor 1 reads about 3300 and sensor 2 about
     0. Check both: with no chip answering, every channel reads about 3300, so the 0 is the
     one that proves the chip is there. `sudo slay -f emgd` when done.
   - One sensor board on channel 0, electrodes on, **battery power** (Safety): the same two
     commands. Relax, then clench: the reading says whether the board gives an envelope or
     raw EMG (`docs/wiring.md`). Then the second board on channel 1. Sensor 1 sits on top of
     the forearm, over the muscles that open the hand; sensor 2 underneath, over the ones
     that make a fist. Each should show a change when its muscle works.
6. Calibration, then the live hand, in one command (the hand shows each grip; hold the same
   grip for 3 seconds, relax for 2, twice; about 20 seconds for two grips):
   `sudo env UNSPILT_CH=2 UNSPILT_GRIPS=power,open /data/unspilt/start_live.sh`
   (add `UNSPILT_RAW=1` for raw boards). It prints a fit check, then runs the hand from the
   wearer's arm; the web view at `http://<pi>:8080/` shows each decision. Calibrate again from
   a second SSH session with the same line plus `calibrate` at the end. Stop with
   `sudo /data/unspilt/stop_demo.sh`. Two sensors separate a fist from an open hand; more
   grips need more sensors around the forearm (up to eight on this ADC, `UNSPILT_CH=8`). A
   wearer who is not an amputee is a demonstration of the live path, not a result: the
   graded numbers stay the amputee recordings.
7. The wearer's cue: the vibration module on GPIO17 (`docs/wiring.md`). With the Pi on,
   `sudo sh -c 'printf out > /dev/gpio/17; printf on > /dev/gpio/17; sleep 1; printf off > /dev/gpio/17'`
   buzzes it for a second (the same text handd writes). In the demos, handd buzzes once when the hand starts holding
   on its own.
