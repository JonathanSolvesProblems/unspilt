# Hardware for Unspilt

Order by **Dec 1** so it is on the bench by Dec 4. Digi-Key ships to Canada in one to two
business days with duties included; RobotShop ships from Quebec. Stock pages change by the
hour, so check each listing when ordering and take the fallback if the first choice is out.

## What it is for

```
  forearm ── 8 EMG sensors ──► MCP3208 ADC ──SPI──► Raspberry Pi 4 (QNX 8.0) ──I2C──► PCA9685 ──► servo hand
            (raw EMG, 1 kHz)    (8 channels)          /dev/emg  decoder  /dev/hand     (16-ch PWM)   (5 fingers)
```

QNX's own Pi samples (gitlab.com/qnx/projects/hardware-component-samples, tested on a Pi 4B
with the QNX 8.0 quick start image) already cover SPI ADCs (MCP3008), I2C, and PWM servos,
so every part below has a known path on QNX.

## The list

| # | Part | Qty | First choice | Fallback | Why |
|---|------|-----|--------------|----------|-----|
| 1 | Raspberry Pi 4 Model B, **8 GB** | 1 | Yours, if it is the 8 GB model | Buy a Pi 4 8 GB (PiShop.ca, Canada Robotix, Digi-Key) | QNX's Pi guide: "Get a model with 8GB of RAM or more." The Pi 4 is the board QNX's samples were tested on. Check the RAM on yours first (it is printed on the board's RAM chip, or tell me and I will check once QNX boots). |
| 2 | microSD card, 64 GB, A2 (SanDisk Extreme or Samsung Pro Plus) | 2 | Digi-Key, Best Buy, Amazon.ca | any 32 GB+ brand-name card | QNX asks for 32 GB or more from a known brand. Two: one for the demo image, one spare. |
| 3 | Gravity Analog EMG Sensor by OYMotion (DFRobot **SEN0240**) | **8** | Digi-Key (1738-1367-ND, ships from the US stock) | RobotShop.ca (restocking), DFRobot.com with express shipping | Raw amplified EMG with dry electrodes on a strap: no gel, no soldering, on and off in a minute. Raw signal means the live arm uses the same features as the amputee recordings. |
| 3b | (only if 3 is unavailable) SparkFun MyoWare 2.0 Muscle Sensor, current version **DEV-27924**, plus snap electrodes (50 pack) | 8 | Digi-Key, SparkFun | RobotShop.ca | Works too, but needs gel electrodes and gives an envelope by default. |
| 4 | Microchip **MCP3208**-CI/P (8 channels, 12-bit, SPI, DIP) | 2 | Digi-Key | MCP3008-I/P (10-bit, same pinout family; QNX has a sample for it). Buy 2 of these too as a backup. | Eight analog inputs to the Pi over SPI. |
| 5 | Adafruit 16-channel 12-bit PWM/servo driver, PCA9685 (Adafruit **815**) | 1 | Digi-Key | PiShop.ca, Canada Robotix | Drives up to 16 servos from the Pi over I2C. |
| 6 | Five-finger servo hand: **Hiwonder uHand UNO, right hand, starter kit** | 1 | RobotShop.ca | Hiwonder uHand 2.0 (RobotShop), or print an InMoov hand on the Neptune (slow: about 20 h of printing plus tendons) | A ready-made hand with standard PWM servos (LFD-01). I drive the servos from the PCA9685 and leave its Arduino board out. |
| 7 | 5 V 4 A DC power supply with 2.1 mm barrel (Adafruit **1466**) and a barrel-to-screw-terminal adapter (Adafruit **368**) | 1 each | Digi-Key | any 5 to 6 V, 4 A+ supply | Servo power, kept off the Pi's 5 V rail. |
| 8 | Full-size breadboard (Adafruit 239) and jumper wires: female-female, male-female, male-male (Adafruit 1950, 1954, 1956 or similar) | 1 + 3 packs | Digi-Key | Amazon.ca | No soldering anywhere. |
| 9 | USB-C power bank, 5 V 3 A out (e.g. Anker 10,000 mAh PD) | 1 | Best Buy, Amazon.ca | | Runs the Pi from a battery whenever sensors are on your skin (see Safety). |
| 10 | USB keyboard, HDMI display, micro-HDMI to HDMI cable | 1 | What you have | | QNX's Pi guide lists them for first boot; after that I work over the network. |
| 11 | A mug and a small plastic bottle | 1 | Kitchen | | The demo's objects. |

Optional, only if you want a spare board: a Raspberry Pi 5 8 GB with its 27 W supply
(QNX supports it too; its samples are less tested on it).

## Safety (read before the sensors touch skin)

Anything with electrodes on the body must not be connected to mains power while it is on
you. When the EMG sensors are strapped on: the Pi runs from the power bank (item 9), the
laptop talks to it over Wi-Fi or Ethernet only if the laptop itself is on battery, and the
servo supply (item 7) powers only the hand, which shares ground with the Pi but not with you.
The OYMotion sensors' dry electrodes touch skin; their board is powered from the Pi's 3.3 V.
This is a research demo, not a medical device.

## What happens when it arrives (I write all of this before then)

0. Update the Pi's firmware first, as QNX's guide asks: boot Raspberry Pi OS from the spare
   card once and run its firmware update. Then put the QNX card in.
1. Flash the QNX 8.0 Pi 4 quick start image (`com.qnx.qnx800.quickstart.rpi4` from the QNX
   Software Center, which installs it under `~/qnx80x/images`) with Raspberry Pi Imager
   ("Use custom", then "No" to OS customisation). Add your Wi-Fi to `wpa_supplicant.conf` on
   the boot partition before ejecting. Log in over SSH as `qnxuser`; root is `su root -c`.
2. Wire per `docs/wiring.md`: MCP3208 on SPI0 CE0; PCA9685 on I2C1 (address 0x40);
   sensors to ADC channels 0 to 7 around the forearm; servos on PCA9685 channels 0 to 5.
   The quick start image already starts both buses at boot (`/dev/io-spi/spi0/dev0`,
   `/dev/i2c1`), and it has `slm`.
3. Run `scripts/deploy_pi.sh <pi-ip>`: builds for aarch64le, stages the files as qnxuser,
   installs them to `/data/unspilt` with one `su root -c` (it asks for the root password).
4. The hand on its own, before any sensor: `handtest cycle` shows every grip in turn. Then
   for each finger, `handtest sweep <servo>` steps it from 1000 to 2000 us; note where it is
   straight and where fully curled, copy `config/grips.conf` to the Pi, adjust the rows, and
   check each with `handtest -G /data/unspilt/config/grips.conf grip power` (and so on).
   handd reads the same file. Servos: 0 thumb, 1 index, 2 middle, 3 ring, 4 little,
   5 thumb rotation.
5. The sensors, before the hand moves on them: `emgd -a -c 8 -r 1000 &` and
   `emgctl info` (frames counting up); the web view's forearm ring shows each sensor's level,
   which helps place them.
6. Ten-minute calibration: the hand shows each grip, you hold it for 3 seconds, twice.
