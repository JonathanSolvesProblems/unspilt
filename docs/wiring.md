# Wiring (Raspberry Pi 4, QNX 8.0)

Everything goes on one full-size breadboard. No soldering. Power the Pi from the USB
power bank whenever the sensors are on skin (see HARDWARE.md, Safety).

## Rails

| Breadboard rail | From the Pi header |
|---|---|
| 3.3 V | pin 1 (3V3) |
| GND | pin 6 (GND), and pin 9 as a second ground |

## MCP3208 (8-channel ADC) on SPI0, chip select CE0 -> `/dev/io-spi/spi0/dev0`

The chip has a notch at one end; pin 1 is left of the notch, counting down that side to
pin 8, then back up the other side from pin 9 to 16.

| MCP3208 pin | Name | Goes to |
|---|---|---|
| 1 to 8 | CH0 to CH7 | EMG sensor 1 to 8 signal wires |
| 9 | DGND | GND rail |
| 10 | CS/SHDN | Pi pin 24 (GPIO8, SPI0 CE0) |
| 11 | DIN | Pi pin 19 (GPIO10, SPI0 MOSI) |
| 12 | DOUT | Pi pin 21 (GPIO9, SPI0 MISO) |
| 13 | CLK | Pi pin 23 (GPIO11, SPI0 SCLK) |
| 14 | AGND | GND rail |
| 15 | VREF | 3.3 V rail |
| 16 | VDD | 3.3 V rail |

An MCP3008 has the same pins; start emgd with `UNSPILT_MCP3008=1` set.

## EMG sensors (DFRobot SEN0240), eight of them

Each sensor's 3-wire cable: red to the 3.3 V rail, black to the GND rail, the signal wire
to its MCP3208 channel (sensor 1 to CH0, and so on round the arm).

Placement, following Ninapro: the eight electrode pads equally spaced around the forearm,
about a hand's width below the elbow crease, sensor 1 on top of the forearm (thumb side
up, palm down), then clockwise. The straps keep them on; the dry pads need clean, dry skin.

## PCA9685 servo board on I2C1 (address 0x40) -> `/dev/i2c1`

| PCA9685 pin | Goes to |
|---|---|
| VCC | 3.3 V rail (logic only) |
| GND | GND rail |
| SDA | Pi pin 3 (GPIO2, SDA1) |
| SCL | Pi pin 5 (GPIO3, SCL1) |
| V+ / GND screw terminal | 5 V 4 A servo supply (through the barrel adapter). Never the Pi's 5 V pin. |

Servo channels: 0 thumb flex, 1 index, 2 middle, 3 ring, 4 little, 5 thumb rotation.
Plug each servo with the brown or black wire towards the board's edge (GND row).

## First check on the Pi

```sh
ls /dev/io-spi/spi0/dev0 /dev/i2c1     # both must exist on the QNX quick start image
/data/unspilt/bin/emgd -a -c 8 -r 1000 &  # live source; /dev/emg appears
/data/unspilt/bin/emgctl info             # frames should be counting up
```
