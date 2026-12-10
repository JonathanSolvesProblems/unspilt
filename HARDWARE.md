# Hardware for Unspilt

Ordered on Amazon.ca on Dec 3 (32 units, $860.04 with tax). Everything except the EMG
sensors arrives Dec 4 to 6.

**The plan that follows from it:** the main demo is the real hand on the Pi, driven by the
Ninapro DB3 amputee recordings replayed through `/dev/emg` on QNX. The EMG sensors went on
standard shipping (Amazon's estimate: Dec 24 to Jan 15, after the Dec 15 deadline; the $60
option for Dec 9 to 11 was declined). If they arrive by about Dec 12, the live arm is added
on top. If not, the sensor-only parts (9 V batteries, snap leads, and the sensors when they
come) go back unopened. Dec 10: Amazon moved the sensors to Dec 10, so the live arm is on.

## What was ordered

| Part | Qty | Arrives | For |
|---|---|---|---|
| Hiwonder five-finger right hand (sold by Hiwonder) | 1 | Dec 6 | The hand. |
| ACEIRMC PCA9685 boards, 3 | 1 | Dec 4 | The servo driver on I2C1, and two spares. |
| Miuzei MG90S servos, 10 | 1 | Dec 4 | Servo tests before the hand arrives, and spares. |
| RGBZONE 15 cm servo extension leads, 10 | 1 | Dec 4 | Reach from the hand's servos to the PCA9685 (chain two for 30 cm). |
| BTF-LIGHTING 5 V 6 A supply with screw-terminal adapter | 1 | Dec 6 | Servo power on the bench (mains). |
| POWEROWL AA NiMH 2800 mAh, 8, with charger | 1 | Dec 4 | Servo power whenever electrodes are on skin. |
| QTEATAK AA holder set (includes two 4 x AA holders with leads) | 1 | Dec 4 | 4 x AA, about 4.8 V, into the PCA9685 screw terminal. |
| ALLECIN electrolytic capacitor kit | 1 | Dec 5 to 6 | 1000 uF across the servo supply. |
| Vibration motor modules (5 V, MOS driver), 3 | 1 | Dec 5 | The wearer's cue when the hand holds on its own (PHASE0 field 5). |
| Silkland micro-HDMI to HDMI cable | 1 | Dec 4 | First boot on a display. |
| UGREEN Cat6, 16 ft | 1 | Dec 4 | SSH and the web view from the laptop, on the bench. |
| Acer USB-A/USB-C microSD reader | 1 | Dec 4 | Flashing the cards. |
| SunFounder breadboards (3 full, 2 half) | 1 | Dec 5 | No soldering anywhere. |
| ELEGOO jumper wires, 120 (M-M, M-F, F-F) | 2 | Dec 4 | |
| BOJACK 1% resistor kit | 1 | Dec 4 | The 15 k / 10 k divider on each sensor output. |
| BOJACK ceramic capacitor set | 1 | Dec 4 | 0.1 uF filter on each channel, and the ADC's decoupling. |
| AstroAI multimeter | 1 | Dec 4 | The rails, before anything touches skin. |
| Bridgold MCP3008-I/P, 2 | 1 | Dec 6 | The 8-channel ADC on SPI0, and a spare (live sensors only). |
| Muscle Sensor V3-type EMG module (FengParts), each with a cable and 3 electrodes | 10 | Dec 24 to Jan 15 (estimate) | Bonus: eight around the forearm, two spare. |
| Amazon Basics 9 V, 8 | 1 | Dec 5 | The sensors' +9 V and -9 V rails (live sensors only). |
| LampVPath 9 V snap leads, 20 | 1 | Dec 6 | Batteries to the breadboard (live sensors only). |
| Nettbe cable ties, 60 | 1 | Dec 6 | Cables along the arm or the hand's stand. |

Already owned, so not ordered: a Raspberry Pi 4 Model B **4 GB** (PiShop, 2023) with its
5.1 V 3 A USB-C supply and heatsinks; a 64 GB microSD (QNX) and a 32 GB microSD with
Raspberry Pi OS (the firmware update in step 0); a USB power bank; a DSLR and a tripod
(the demo video); a keyboard and a display. QNX's quick start guide asks for an 8 GB Pi,
while its Pi 4 BSP lists 2, 4 and 8 GB as supported; the first boot settles it.

Not ordered: an electrode case (the sensor kits bring 30, enough for the sessions left if
they arrive), a 12-bit MCP3208 (none on Amazon before Dec 18; the code takes either chip
with `-A 3008` or `-A 3208`). Still to find at home: a light plastic cup for the demo (the
small servos may not hold a full mug) and, if the sensors come, rubbing alcohol. The hand
needs a stand: printed on the Neptune once the hand is here to measure.

## What it is for

```
  main demo:  Ninapro DB3 amputee recording ──────────► Raspberry Pi 4 (QNX 8.0) ──I2C──► PCA9685 ──► servo hand
              (replayed in real time by emgd)            /dev/emg  decoder  /dev/hand     (16-ch PWM)   (5 fingers)

  bonus:      forearm ── 8 EMG sensors ──► MCP3008 ADC ──SPI──► (same Pi, same programs)
                       (envelope, 1 kHz)   (8 channels)
```

The main demo needs no sensors: emgd replays an amputee's recording into `/dev/emg` at its
real rate, exactly as in the QNX runs in the README, and the decoder and hand controller
cannot tell it from a live arm. If the sensors arrive: the V3 boards output the muscle
envelope rather than raw EMG, so emgd runs with `-E`, which skips the DC-bias tracker (it
would otherwise erase a held grip), and the live model comes from the wearer's own
calibration (step 6).

QNX's own Pi samples (gitlab.com/qnx/projects/hardware-component-samples, tested on a Pi 4B
with the QNX 8.0 quick start image) already cover SPI ADCs (MCP3008), I2C, and PWM servos,
so every part has a known path on QNX.

## Safety (read before the sensors touch skin)

Anything with electrodes on the body must have no path to mains power while it is on you.
With these sensors that matters more than usual: each board's reference electrode is on
circuit ground, and circuit ground is shared by the ADC, the Pi and the servo board.

While electrodes are on skin:

- Sensors: the two 9 V batteries only.
- Pi: the USB power bank, not plugged in to charge.
- Servos: the 4 x AA NiMH pack in the PCA9685 screw terminal, not the 5 V 6 A adapter.
- Laptop: Wi-Fi, or Ethernet only if the laptop is on battery. Unplug the HDMI display.

The two mains adapters (the Pi's USB-C supply and the 5 V 6 A servo supply) are for bench
work with no electrodes on. Check the rails with the multimeter before any sensor goes on
(`docs/wiring.md`). This is a research demo, not a medical device.

## What happens when it arrives (I write all of this before then)

Steps 0 to 4 need only what you own and the parts arriving Dec 4 to 6; steps 0 and 1 need
nothing but your Pi and cards, so they can happen first. After step 4, the main demo is the
hand driven by a replayed amputee recording. Steps 5 and 6 are for the live sensors, only if
they arrive in time.

0. Update the Pi's firmware first, as QNX's guide asks: boot Raspberry Pi OS from the spare
   card once and run its firmware update. Then put the QNX card in.
1. Flash the QNX 8.0 Pi 4 quick start image (`com.qnx.qnx800.quickstart.rpi4` from the QNX
   Software Center, which installs it under `~/qnx80x/images`) with Raspberry Pi Imager
   ("Use custom", then "No" to OS customisation). Log in over SSH as `qnxuser` (password
   `qnxuser`); qnxuser is in the sudo group. From Windows' own ssh add `-m hmac-sha2-256`.
   Use Ethernet: on this Pi (4B rev 1.5) the image's Wi-Fi joins the network but its
   transmissions fail (driver log: 515 `WLC event 20`, TX failures; authentication
   time-outs at -35 dBm), so it never gets an address. Done Dec 6: QNX 8.0 boots on the
   4 GB Pi and sees all 4 GB; `/dev/io-spi/spi0/dev0`, `/dev/i2c1` and `/dev/gpio` are there.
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
   every grip in turn. Then for each finger, `handtest sweep <servo>` steps it from 1000 to
   2000 us; note where it is straight and where fully curled, copy `config/grips.conf` to
   the Pi, adjust the rows, and check each with
   `handtest -G /data/unspilt/config/grips.conf grip power` (and so on). handd reads the same
   file. Servos: 0 thumb, 1 index, 2 middle, 3 ring, 4 little, 5 thumb rotation.
   Done on Dec 7 for the Hiwonder uHand UNO: channels confirmed in that order (its sixth
   servo turns the wrist), fingers straight at 2300 us and curled at 700, the thumb the other
   way round, most folded at 2500 and quiet there; `config/grips.conf` holds the six grips
   for it. Its thumb bends on one axis and never reaches the palm or the index tip, so pinch
   and lateral are the nearest shapes, not contact grips (checked by eye from the side).
5. The sensors, four first (`docs/wiring.md`, "EMG sensors"). Stop anything running first
   (`sudo /data/unspilt/stop_demo.sh`).
   - The ADC alone, no electrodes, Pi on its own supply: wire the MCP3008, then
     `sudo /data/unspilt/bin/emgd -a -A 3008 -E -c 4 -r 1000 &` and
     `/data/unspilt/bin/emgctl levels 20`. A jumper from MCP3008 pin 1 (CH0) to the 3.3 V
     rail makes sensor 1 read about 3300; to GND, about 0. Pins 2 to 4 are sensors 2 to 4.
     `sudo slay -f emgd` when done.
   - One sensor board on channel 0, electrodes on, **battery power** (Safety): the same two
     commands. Relax, then clench: the reading says whether the board gives an envelope or
     raw EMG (`docs/wiring.md`). Then the other three, one at a time, each showing a change
     when its muscle works (sensor 3, underneath, for a fist; sensor 1, on top, for opening
     the hand wide).
6. Calibration, then the live hand, in one command (the hand shows each grip; hold the same
   grip for 3 seconds, relax for 2, twice; about 30 seconds for three grips):
   `sudo env UNSPILT_CH=4 UNSPILT_GRIPS=power,point,open /data/unspilt/start_live.sh`
   (add `UNSPILT_RAW=1` for raw boards). It prints a fit check, then runs the hand from your
   arm; the web view at `http://<pi>:8080/` shows each decision. Calibrate again from a second
   SSH session with the same line plus `calibrate` at the end. Stop with
   `sudo /data/unspilt/stop_demo.sh`. A wearer who is not an amputee, with four sensors,
   is a demonstration of the live path, not a result: the graded numbers stay the amputee
   recordings.
7. The wearer's cue: the vibration module on GPIO17 (`docs/wiring.md`). With the Pi on,
   `sudo sh -c 'printf out > /dev/gpio/17; printf on > /dev/gpio/17; sleep 1; printf off > /dev/gpio/17'`
   buzzes it for a second (the same text handd writes). In the demos, handd buzzes once when the hand starts holding
   on its own.
