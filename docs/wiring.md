# Wiring (Raspberry Pi 4, QNX 8.0)

Everything goes on the breadboards. No soldering. Whenever the sensors are on skin, the Pi
runs from the USB power bank and the servos from the 4 x AA pack (see HARDWARE.md, Safety).

## Rails

| Breadboard rail | From |
|---|---|
| 3.3 V | Pi pin 1 (3V3) |
| GND | Pi pin 6 (GND), and pin 9 as a second ground |
| +9 V | battery A's red lead |
| -9 V | battery B's black lead |

The two 9 V batteries sit in series: battery A's black lead and battery B's red lead both
go to the GND rail, which is the sensors' ground and the Pi's ground. Measure +9 V and
-9 V against GND with the multimeter before any sensor goes on.

## MCP3008 (8-channel, 10-bit ADC) on SPI0, chip select CE0 -> `/dev/io-spi/spi0/dev0`

The chip has a notch at one end; pin 1 is left of the notch, counting down that side to
pin 8, then back up the other side from pin 9 to 16. Put a 0.1 uF capacitor from pin 16
to GND, close to the chip.

| MCP3008 pin | Name | Goes to |
|---|---|---|
| 1 to 8 | CH0 to CH7 | sensor 1 to 8, through its divider (below) |
| 9 | DGND | GND rail |
| 10 | CS/SHDN | Pi pin 24 (GPIO8, SPI0 CE0) |
| 11 | DIN | Pi pin 19 (GPIO10, SPI0 MOSI) |
| 12 | DOUT | Pi pin 21 (GPIO9, SPI0 MISO) |
| 13 | CLK | Pi pin 23 (GPIO11, SPI0 SCLK) |
| 14 | AGND | GND rail |
| 15 | VREF | 3.3 V rail |
| 16 | VDD | 3.3 V rail |

emgd runs with `-A 3008 -E` (already in `config/slm-live.xml` and `target/start_live.sh`).
A 12-bit MCP3208 has the same pins and needs `-A 3208` instead.

## EMG sensors (Muscle Sensor V3 type: TL084, pins SIG GND and +VS GND -VS), eight of them

Each board:

| Board pin | Goes to |
|---|---|
| +VS | +9 V rail |
| GND (either) | GND rail |
| -VS | -9 V rail |
| SIG | its divider: 15 k from SIG to the channel node, 10 k from the node to GND, 0.1 uF from the node to GND; the node goes to the MCP3008 channel |

The board outputs the muscle envelope, from 0 V at rest up to several volts. The divider
(x0.4) keeps it under the ADC's 3.3 V, and with the 0.1 uF it is also a 265 Hz low-pass
ahead of the 1 kHz sampling. Check one board with the multimeter before wiring all eight:
SIG at rest near 0 V, rising when you clench.

Electrodes (snap gel pads), per sensor: the cable's two signal snaps on the muscle, about
2 cm apart along the forearm; the reference snap on bone (the elbow, or the back of the
wrist). The eight sensors go round the forearm about a hand's width below the elbow crease,
sensor 1 on top (thumb side up, palm down), then clockwise, as in Ninapro. With 4 cm pads
they will not all fit in one ring: stagger them, odd sensors a little higher than even ones.
Clean the skin with rubbing alcohol first; bundle the cables with the strap ties.

## PCA9685 servo board on I2C1 (address 0x40) -> `/dev/i2c1`

For the hand on its own (no sensors yet), skip the breadboard: four female-to-female
jumpers go straight from the Pi's header to the board's header row.

![The Pi-side jumpers: PCA9685 and vibration module](wiring-pi.svg)

![The PCA9685 end of the four jumpers, close up](wiring-pca9685.svg)

![Servo power: the 5 V 6 A supply and the six servos](wiring-servo-power.svg)

All three as tabs, one per step: open `docs/wiring.html` in a browser.

(Drawn by `scripts/wiring_diagram.py` from the tables below.)

| PCA9685 pin | Goes to |
|---|---|
| VCC | 3.3 V rail, or Pi pin 1 (3V3) directly (logic only) |
| GND | GND rail, or Pi pin 6 directly |
| SDA | Pi pin 3 (GPIO2, SDA1) |
| SCL | Pi pin 5 (GPIO3, SCL1) |
| V+ / GND screw terminal | On the bench: the 5 V 6 A supply (through the barrel adapter). Electrodes on skin: the 4 x AA NiMH holder's red lead to V+, black to GND. Never the Pi's 5 V pin. |

The ACEIRMC boards come with a 1000 uF capacitor already soldered on (the black can beside
the 6-pin end), so six servos starting together do not pull the supply down. Only a board
without one needs a 1000 uF electrolytic from the kit across the V+ / GND terminal (long
leg to V+). Only the end with that capacitor has pins; the far end carries the same six
names on bare holes.

Servo channels: 0 thumb flex, 1 index, 2 middle, 3 ring, 4 little, 5 thumb rotation.
On the Hiwonder uHand UNO the leads are labelled 1 to 6 in that order (lead 1 on channel 0),
and its sixth servo turns the wrist, so `config/grips.conf` holds it at 1500 us in every grip.
Plug each servo with the brown or black wire towards the board's edge (GND row).

## Vibration motor (the wearer's cue) on GPIO17

handd buzzes it once when the hand starts holding on its own, and three times when it
suggests recalibrating (`-V 17`, already in `config/slm-live.xml` and
`target/start_replay.sh`). The module has its own MOS driver, so the Pi pin only switches it.
It buzzes only when the hand has had no decision for 150 ms (the watchdog), as when the
decoder hangs. A crash that SLM repairs faster than that, or the decoder's start-up, does
not buzz: the new decoder's hello restarts the count, and the grip never changed.

| Module pin | Goes to |
|---|---|
| VCC (or +) | Pi pin 2 (5 V) |
| GND (or -) | Pi pin 14 (GND) |
| IN (or S, SIG) | Pi pin 11 (GPIO17) |

Tape it to the inside of the forearm strap, where the wearer feels it and nobody hears it.

## First check on the Pi

```sh
ls /dev/io-spi/spi0/dev0 /dev/i2c1                  # both must exist on the QNX quick start image
/data/unspilt/bin/emgd -a -A 3008 -E -c 8 -r 1000 &  # live source; /dev/emg appears
/data/unspilt/bin/emgctl info                        # frames should be counting up
```
