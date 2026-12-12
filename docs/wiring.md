# Wiring (Raspberry Pi 4, QNX 8.0)

Everything goes on the breadboards. No soldering. Whenever the sensors are on skin, the Pi
runs from the USB power bank and the servos from the 4 x AA pack (see HARDWARE.md, Safety).

## Rails

| Breadboard rail | From |
|---|---|
| 3.3 V | Pi pin 17 (3V3); pin 1 already feeds the PCA9685 |
| GND | Pi pin 25 (GND), next to the SPI pins; pin 6 already grounds the PCA9685, pin 14 the vibration module |
| +9 V | battery A's red lead (only for boards with +VS and -VS pins, below) |
| -9 V | battery B's black lead (same) |

The two 9 V batteries sit in series: battery A's black lead and battery B's red lead both
go to the GND rail, which is the sensors' ground and the Pi's ground. Measure +9 V and
-9 V against GND with the multimeter before any sensor goes on. Boards with a single VCC
pin need no batteries at all.

## MCP3008 (8-channel, 10-bit ADC) on SPI0, chip select CE0 -> `/dev/io-spi/spi0/dev0`

The chip has a notch at one end; pin 1 is left of the notch, counting down that side to
pin 8, then back up the other side from pin 9 to 16. Put a 0.1 uF capacitor from pin 16
to GND, close to the chip.

| MCP3008 pin | Name | Goes to |
|---|---|---|
| 1 to 8 | CH0 to CH7 | sensor 1 to 8 (its divider first, for +VS / -VS boards) |
| 9 | DGND | GND rail |
| 10 | CS/SHDN | Pi pin 24 (GPIO8, SPI0 CE0) |
| 11 | DIN | Pi pin 19 (GPIO10, SPI0 MOSI) |
| 12 | DOUT | Pi pin 21 (GPIO9, SPI0 MISO) |
| 13 | CLK | Pi pin 23 (GPIO11, SPI0 SCLK) |
| 14 | AGND | GND rail |
| 15 | VREF | 3.3 V rail |
| 16 | VDD | 3.3 V rail |

emgd runs with `-A 3008 -E` (`config/slm-live.xml`; `target/start_live.sh` drops `-E` for raw boards with `UNSPILT_RAW=1`).
A 12-bit MCP3208 has the same pins and needs `-A 3208` instead.

## Building the ADC board, with a test after every step

A short between 3.3 V and GND on the chip's breadboard stops the Pi from starting. So the
chip board goes on its own half-size breadboard, with the meter on beep between the 3.3 V
and GND columns after every part goes in (each chip alone first: pin 16 to pins 9 and 14
must be silent), and the Pi's 3.3 V wire goes on last. The sensors get their own full-size
board with the two 9 V batteries; only the divided signals (row 6 to a13 for CH0, row 16 to
a14 for CH1) and one GND wire cross to the chip board. Two sensors: one on top of the
forearm (opening the hand), one underneath (the fist).

## One sensor, checked with the multimeter

Tab 6 checks one sensor on the arm with the multimeter, before
anything from it goes to the Pi: the board on the two 9 V batteries, the red probe on SIG, the black
probe on the board's spare GND pin, on an empty breadboard with nothing from the Pi on it.
The supplies go in three rows of its left half, apart from each other: row 1 is +9 V, row 5
GND, row 9 -9 V (the rail columns sit one hole apart, which is easy to miss). The pads go
on the palm side of the forearm, over the muscle that closes the hand, with the reference on
the elbow point. Relaxed, it reads low (under about 1 V); a hard fist lifts it clearly,
usually by a volt or more, and it falls back on letting go.

## EMG sensors: read the board's pins first

Boards sold as "muscle sensor" come in two kinds, and the pin labels say which:

- **+VS, GND, -VS and SIG** (Muscle Sensor V3 type, a TL084 chip): powered from the two 9 V
  batteries, and its output needs the divider below.
- **Only VCC (or +), GND (or -) and SIG (or OUT, S)**: a single supply. Power it from the
  3.3 V rail, never 5 V (at 5 V its output can go above the ADC's 3.3 V), and SIG goes
  straight to the ADC.

Start with **four sensors on channels 0 to 3** and three grips (power, point, open). Eight
sensors and six grips are the same steps, four more times. Wire and check one board fully
before the other three.

### +VS / -VS boards

The kit's boards (photographed Dec 10) are this kind: a 3-pin header `+VS GND -VS` and a
2-pin header `SIG GND`, pins already soldered, a TL084, no gain trimmer. The two GND pins
are joined on the board; wire the 3-pin header's and leave the other empty.

| Board pin | Goes to |
|---|---|
| +VS | +9 V rail |
| GND (the 3-pin header's) | GND rail |
| -VS | -9 V rail |
| SIG | its divider: 15 k from SIG to the channel node, 10 k from the node to GND, 0.1 uF from the node to GND; the node goes to the MCP3008 channel |

The board outputs the muscle envelope, from 0 V at rest up to several volts. The divider
(x0.4) keeps it under the ADC's 3.3 V, and with the 0.1 uF it is also a 265 Hz low-pass
ahead of the 1 kHz sampling.

### Single-supply boards

| Board pin | Goes to |
|---|---|
| VCC (or +) | 3.3 V rail |
| GND (or -) | GND rail |
| SIG (or OUT, S) | the MCP3008 channel, with 0.1 uF from the channel to GND |

No divider, no 9 V batteries.

### Which output it gives, and the start command

`emgctl levels` tells you (HARDWARE.md step 5): relax, then clench.

- The mean sits near 0 at rest and rises when you clench: an **envelope**. Start as is.
- The mean sits near half the supply (about 1650 mV) and the peak-to-peak grows when you
  clench: **raw EMG**. Start with `UNSPILT_RAW=1`, and emgd removes the offset itself.

Electrodes (snap gel pads), per sensor: the cable's two signal snaps on the muscle, about
2 cm apart along the forearm; the reference snap on bone (the point of the elbow; all the
references can sit there side by side). Clean the skin with rubbing alcohol first.

The kit's cables have red, yellow and green snaps; green is the reference. A continuity
check from each snap to the board's GND pin cannot find it on these boards: none of the
three beeps, because the board does not tie the reference straight to GND. Each snap does
beep to its own part of the 3.5 mm plug (tip, ring, sleeve), which shows the cable is whole.
The arm confirms the choice: with green on the elbow, a clench should move the level
clearly (tab 6); if it barely moves, swap green with red or yellow and look again. Red and
yellow go on the muscle, either way round (the board rectifies the difference).

Four sensors go round the forearm at its thickest, about a hand's width below the elbow
crease, evenly spaced, with the palm down: sensor 1 on top (the back of the forearm),
sensor 2 on the thumb side, sensor 3 underneath (the palm side), sensor 4 on the
little-finger side. Eight go in the same ring, sensor 1 on top then round towards the
thumb, as in Ninapro; with 4 cm pads they will not all fit in one ring, so stagger them,
odd sensors a little higher than even ones. Bundle the cables with the strap ties.

## PCA9685 servo board on I2C1 (address 0x40) -> `/dev/i2c1`

For the hand on its own (no sensors yet), skip the breadboard: four female-to-female
jumpers go straight from the Pi's header to the board's header row.

![The Pi-side jumpers: PCA9685 and vibration module](wiring-pi.svg)

![The PCA9685 end of the four jumpers, close up](wiring-pca9685.svg)

![Servo power: the 5 V 6 A supply and the six servos](wiring-servo-power.svg)

All of them as tabs, one per step: open `docs/wiring.html` in a browser. Tabs 4 to 6 are
the sensors: the kit check before any wiring, the MCP3008, then one sensor on the arm,
read with the multimeter.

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
