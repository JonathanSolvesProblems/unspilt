#!/usr/bin/env python3
"""Draw the wiring diagrams in docs/: the Pi-side jumpers (PCA9685, vibration module), the PCA9685 end,
servo power, and the MCP3008 for the live sensors.

The pins come from docs/wiring.md. Run `py scripts/wiring_diagram.py` after changing that table.
"""
from pathlib import Path
from xml.sax.saxutils import escape

OUT = Path(__file__).resolve().parent.parent / "docs" / "wiring-pi.svg"

W, H = 1600, 1040
BG, PANEL, INK, MUTED, PLUM = "#1d1b18", "#26231f", "#ece8de", "#a39c8f", "#d08ac6"
PIN_OFF, PIN_OFF_TXT, PLASTIC, GOLD, METAL = "#3a3631", "#8f887b", "#141210", "#c8a650", "#bdb9b0"
FONT = "'Ysabeau Office', 'Segoe UI', Arial, sans-serif"

WIRE = {"3v3": "#f08c3a", "5v": "#e5484d", "gnd": "#c9c3b6",
        "sda": "#4ea3f0", "scl": "#f2d04b", "gpio": "#5cc47a"}

# Pi header pin -> (wire key, what the Pi pin is, the device, the device's pin)
PI = {
    1: ("3v3", "3.3 V", "PCA9685", "VCC"),
    3: ("sda", "SDA", "PCA9685", "SDA"),
    5: ("scl", "SCL", "PCA9685", "SCL"),
    6: ("gnd", "GND", "PCA9685", "GND"),
    2: ("5v", "5 V", "vibration", "VCC"),
    11: ("gpio", "GPIO17", "vibration", "IN"),
    14: ("gnd", "GND", "vibration", "GND"),
}
FROM_PI = {(dev, p): n for n, (_, _, dev, p) in PI.items()}

svg = []


def add(s):
    svg.append(s)


def text(x, y, s, size=16, fill=INK, weight=400, anchor="start", opacity=1.0):
    op = f' opacity="{opacity}"' if opacity != 1 else ""
    add(f'<text x="{x:.1f}" y="{y:.1f}" font-size="{size}" font-weight="{weight}" '
        f'fill="{fill}" text-anchor="{anchor}"{op}>{escape(s)}</text>')


def rect(x, y, w, h, fill="none", rx=0, stroke=None, sw=0, opacity=1.0):
    st = f' stroke="{stroke}" stroke-width="{sw}"' if stroke else ""
    op = f' opacity="{opacity}"' if opacity != 1 else ""
    add(f'<rect x="{x:.1f}" y="{y:.1f}" width="{w:.1f}" height="{h:.1f}" rx="{rx}" '
        f'fill="{fill}"{st}{op}/>')


def circle(cx, cy, r, fill="none", stroke=None, sw=0, opacity=1.0):
    st = f' stroke="{stroke}" stroke-width="{sw}"' if stroke else ""
    op = f' opacity="{opacity}"' if opacity != 1 else ""
    add(f'<circle cx="{cx:.1f}" cy="{cy:.1f}" r="{r}" fill="{fill}"{st}{op}/>')


def line(x1, y1, x2, y2, stroke, sw=4):
    add(f'<line x1="{x1:.1f}" y1="{y1:.1f}" x2="{x2:.1f}" y2="{y2:.1f}" stroke="{stroke}" '
        f'stroke-width="{sw}" stroke-linecap="round"/>')


def panel(x, w, heading, sub):
    rect(x, 130, w, 820, PANEL, rx=14)
    text(x + 20, 170, heading, 22, INK, 700)
    text(x + 20, 200, sub, 15, MUTED)


# ---- title and footer -------------------------------------------------------------------
add(f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" '
    f'viewBox="0 0 {W} {H}" font-family="{FONT}">')
add('<defs><linearGradient id="fade" x1="0" y1="0" x2="0" y2="1">'
    f'<stop offset="0" stop-color="{PLASTIC}" stop-opacity="0"/>'
    f'<stop offset="0.3" stop-color="{PLASTIC}" stop-opacity="1"/></linearGradient></defs>')
rect(0, 0, W, H, BG)
text(48, 66, "Unspilt: the Pi-side wiring", 30, INK, 700)
text(48, 98, "Seven female-to-female jumpers. The colours here are a key only: "
     "any jumper colour works.", 16, MUTED)
text(48, 990, "Wire with the Pi off and its USB-C unplugged. First power-up: the Pi alone, "
     "Ethernet in, servo supply off. Servo power comes after the board check.", 16, INK)
text(48, 1018, "Nothing from the Pi goes to the PCA9685's V+. OE stays empty.", 16, PLUM, 700)

# ---- panel 1: how to hold the Pi --------------------------------------------------------
panel(40, 360, "1. Turn the Pi like this", "USB and Ethernet away from you,")
text(60, 222, "the pin header down your left side.", 15, MUTED)

S, X0, YB = 3.4, 110, 600          # px per mm; board's left edge; board's microSD end


def bx(mm):
    return X0 + mm * S


def by(mm):                        # mm measured from the microSD end
    return YB - mm * S


rect(X0, by(85), 56 * S, 85 * S, "#2e5d3a", rx=10)
for hx, hy in ((3.5, 3.5), (52.5, 3.5), (3.5, 61.5), (52.5, 61.5)):
    circle(bx(hx), by(hy), 4.8, BG, GOLD, 1.5)
rect(bx(22), by(42), 15 * S, 15 * S, "#9a9690", rx=3)                       # the SoC lid
for x1, x2 in ((2.25, 18.25), (21.5, 36.5), (39.5, 54.5)):                  # Ethernet, USB, USB
    rect(bx(x1), by(88), (x2 - x1) * S, 24 * S, METAL, rx=2)
text(bx(28), by(88) - 10, "USB + Ethernet", 15, INK, 700, "middle")
for c, h in ((11.2, 9), (26, 7), (39.5, 7), (54, 6)):                       # USB-C, HDMI x2, audio
    rect(bx(49), by(c + h / 2), 8.5 * S, h * S, METAL, rx=2)
text(bx(57.5) + 8, by(11.2) + 5, "USB-C power", 14, MUTED)
rect(bx(22), by(0), 12 * S, 2.5 * S, PIN_OFF, rx=2)                         # the microSD card
text(bx(28), 632, "microSD end, toward you", 14, MUTED, 400, "middle")

rect(bx(0.95), by(57.7), 5.1 * S, 50.9 * S, PLASTIC, rx=2)                  # the 40-pin header
for r in range(20):
    for col in (2.23, 4.77):
        circle(bx(col), by(8.1 + r * 2.54), 2.4, GOLD)
rect(bx(0.4), by(24.9), 6.2 * S, 18.3 * S, "none", rx=4, stroke=PLUM, sw=2.5)
text(bx(7.6), by(16) + 5, "pins 1 to 14", 14, PLUM, 700)
circle(bx(4.77), by(8.1), 6, "none", INK, 2)
line(94, by(8.1), bx(4.77) - 7, by(8.1), INK, 2)
text(54, by(8.1) + 5, "pin 1", 15, INK, 700)

notes = ["Pin 1 is in the inner row, at the end", "nearest you. Pin 2 sits beside it, on",
         "the board's edge.", "",
         "Numbers climb in pairs away from you:", "1 and 2, then 3 and 4, then 5 and 6.", "",
         "Pin 1 also has a square solder pad", "on the underside of the board."]
for i, s in enumerate(notes):
    text(60, 700 + i * 22, s, 15, INK if i < 3 else MUTED)

# ---- panel 2: the header, zoomed --------------------------------------------------------
panel(420, 520, "2. The seven pins, zoomed", "Turned as in step 1: pin 1 is nearest you.")
XE, XI = 648, 712                  # edge row, inner row


def row_y(r):
    return 860 - (r - 1) * 64


text(680, 236, "pins 15 to 40: unused, toward the USB ports", 14, MUTED, 400, "middle")
rect(XE - 34, 250, XI - XE + 68, 644, "url(#fade)", rx=6)
for r in range(1, 11):
    op = 1 if r <= 8 else (0.45 if r == 9 else 0.2)
    for n, x in ((2 * r, XE), (2 * r - 1, XI)):
        y = row_y(r)
        used = n in PI
        fill = WIRE[PI[n][0]] if used else PIN_OFF
        if n == 1:
            rect(x - 20, y - 20, 40, 40, fill, rx=4, opacity=op)
        else:
            circle(x, y, 20, fill, opacity=op)
        text(x, y + 6, str(n), 16, BG if used else PIN_OFF_TXT, 700, "middle", op)
        if not used:
            continue
        key, sig, dev, dpin = PI[n]
        col = WIRE[key]
        if x == XE:                # edge row: tag on the left
            rect(436, y - 26, 162, 52, BG, rx=8, stroke=col, sw=2)
            line(598, y, XE - 20, y, col)
            text(586, y - 4, sig, 18, col, 700, "end")
            text(586, y + 17, f"to {dev} {dpin}", 14, INK, 400, "end")
        else:                      # inner row: tag on the right
            rect(762, y - 26, 162, 52, BG, rx=8, stroke=col, sw=2)
            line(XI + 20, y, 762, y, col)
            text(774, y - 4, sig, 18, col, 700)
            text(774, y + 17, f"to {dev} {dpin}", 14, INK)
text(XE, 918, "edge", 13, MUTED, 400, "middle")
text(XI, 918, "inner", 13, MUTED, 400, "middle")


# ---- panel 3: the other ends ------------------------------------------------------------
panel(960, 600, "3. The other ends", "Go by the names printed on each board.")


def header(x, ys, names, dev, notes=None):
    """A vertical pin header at x; a jumper tag on the left of every pin wired from the Pi."""
    rect(x - 16, ys[0] - 22, 32, ys[-1] - ys[0] + 44, PLASTIC, rx=3)
    for y, name in zip(ys, names):
        n = FROM_PI.get((dev, name))
        if n is None:
            rect(x - 7, y - 7, 14, 14, GOLD, rx=2)
        else:
            col = WIRE[PI[n][0]]
            rect(972, y - 18, 124, 36, BG, rx=8, stroke=col, sw=2)
            text(984, y + 6, f"Pi pin {n}", 16, col, 700)
            line(1096, y, x, y, col)
            rect(x - 9, y - 9, 18, 18, col, rx=2)
        text(x + 26, y + 6, name, 18, INK, 700)
        if notes and name in notes:
            text(x + 78, y + 6, notes[name][0], 15, notes[name][1], notes[name][2])


text(975, 236, "PCA9685 servo board", 17, PLUM, 700)
rect(1115, 250, 425, 385, "#24406b", rx=10)
pca_y = [295 + i * 54 for i in range(6)]
header(1144, pca_y, ["GND", "OE", "SCL", "SDA", "VCC", "V+"], "PCA9685",
       {"OE": ("leave empty", PLUM, 700), "V+": ("leave empty (servo power)", PLUM, 700)})
for y in pca_y:                                     # the far end: the same names, bare holes
    circle(1510, y, 7, "#1a2f50", GOLD, 2, opacity=0.6)
rect(1330, 380, 60, 60, "#151515", rx=4)                                    # the PCA9685 chip
rect(1370, 236, 92, 36, "#2f7d4a", rx=4)                                    # screw terminal
for sx in (1393, 1439):
    circle(sx, 254, 10, METAL, "#8d8a84", 1.5)
text(1416, 292, "V+    GND", 12, INK, 700, "middle")
text(1472, 252, "servo", 13, MUTED)
text(1472, 268, "supply", 13, MUTED)
for k in range(16):                                                         # servo channels
    sx = 1180 + k * 20 + (k // 4) * 10
    for j, c in enumerate(("#e2c044", "#c0392b", "#2a2724")):
        rect(sx, 594 + j * 12, 9, 9, c, rx=1)
text(975, 662, "Use the end with pins, beside the big capacitor. The far end is bare holes.",
     14, MUTED)

text(975, 700, "Vibration module", 17, PLUM, 700)
rect(1115, 715, 380, 150, "#353a44", rx=10)
header(1144, [750, 790, 830], ["GND", "VCC", "IN"], "vibration",   # the Garosa module's order
       {"IN": ("(or S, SIG)", MUTED, 400), "VCC": ("(or +)", MUTED, 400),
        "GND": ("(or -)", MUTED, 400)})
circle(1420, 790, 44, METAL, "#8d8a84", 2)
circle(1420, 790, 30, "none", "#8d8a84", 1.5)
text(1420, 795, "motor", 13, BG, 700, "middle")
text(975, 892, "The pin order varies between modules: go by the names.", 14, MUTED)

add("</svg>")
OUT.write_text("\n".join(svg) + "\n", encoding="utf-8", newline="\n")
print(OUT)


# ---- docs/wiring-pca9685.svg: the board end of the four jumpers, close up ----------------
OUT_PCA = OUT.with_name("wiring-pca9685.svg")
MEANING = {"GND": "ground", "OE": "output enable", "SCL": "I2C clock", "SDA": "I2C data",
           "VCC": "logic power, 3.3 V", "V+": "servo power"}
PI_SAYS = {1: "the Pi's 3.3 V", 3: "the Pi's I2C data", 5: "the Pi's I2C clock",
           6: "the Pi's ground"}
NAMES = ["GND", "OE", "SCL", "SDA", "VCC", "V+"]

svg.clear()
add(f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" '
    f'viewBox="0 0 {W} {H}" font-family="{FONT}">')
add('<defs><linearGradient id="cut" x1="0" y1="0" x2="1" y2="0">'
    '<stop offset="0.6" stop-color="#24406b" stop-opacity="1"/>'
    '<stop offset="1" stop-color="#24406b" stop-opacity="0"/></linearGradient></defs>')
rect(0, 0, W, H, BG)
text(48, 66, "Unspilt: the PCA9685 end of the four jumpers", 30, INK, 700)
text(48, 98, "The Pi ends are on. Follow each wire from its Pi pin to its free end, then push "
     "that end onto the pin named here.", 16, MUTED)
text(48, 1000, "Nothing from the Pi goes to V+. OE stays empty.", 18, PLUM, 700)

# the close-up
rect(40, 130, 920, 820, PANEL, rx=14)
text(60, 170, "The board's 6-pin end, close up", 22, INK, 700)
text(60, 200, "Seen from above, screw terminal at the top: GND is the pin nearest the big "
     "capacitor, V+ the one nearest the servo plugs.", 15, MUTED)
rect(560, 220, 380, 680, "url(#cut)", rx=10)
big_y = [270 + i * 110 for i in range(6)]
rect(548, 222, 40, 646, PLASTIC, rx=4)
for y, name in zip(big_y, NAMES):
    rect(448, y - 6, 100, 12, GOLD, rx=2)                                     # right-angle pin
    text(612, y + 11, name, 32, "#f1eee6", 700)
    text(712, y + 9, MEANING[name], 16, "#b8c4d8")
    n = FROM_PI.get(("PCA9685", name))
    if n is None:
        add(f'<rect x="70" y="{y - 34}" width="270" height="68" rx="10" fill="none" '
            f'stroke="{PLUM}" stroke-width="2" stroke-dasharray="8 6"/>')
        text(90, y - 4, "nothing here", 22, PLUM, 700)
        text(90, y + 22, "servo power: never the Pi" if name == "V+" else "leave the pin bare",
             16, MUTED)
        continue
    col = WIRE[PI[n][0]]
    line(340, y, 446, y, col, 8)                                              # the wire
    rect(440, y - 22, 90, 44, "#151413", rx=4, stroke=col, sw=2)              # jumper housing
    rect(70, y - 34, 270, 68, BG, rx=10, stroke=col, sw=3)
    text(90, y - 4, f"from Pi pin {n}", 24, col, 700)
    text(90, y + 22, PI_SAYS[n], 16, INK)

# which end of the board
rect(980, 130, 580, 330, PANEL, rx=14)
text(1000, 170, "Which end", 22, INK, 700)
text(1000, 200, "The end with pins, beside the big capacitor. The far end has the", 15, MUTED)
text(1000, 222, "same six names on bare holes: leave it alone.", 15, MUTED)
s, bx0, by0 = 6, 1090, 270
rect(bx0, by0, 62.5 * s, 25.4 * s, "#24406b", rx=6)
rect(1245, by0 - 12, 60, 26, "#2f7d4a", rx=3)                                # screw terminal
for sx in (1260, 1290):
    circle(sx, by0 + 1, 7, METAL, "#8d8a84", 1)
text(1312, by0 - 2, "screw terminal (servo supply)", 13, MUTED)
circle(1170, by0 + 30, 22, "#151515", "#8d8a84", 1.5)                         # 1000 uF capacitor
circle(1170, by0 + 30, 9, "#2a2724")
text(1100, by0 - 2, "capacitor", 13, MUTED)
rect(1250, by0 + 50, 40, 40, "#151515", rx=3)                                 # the chip
for k in range(16):
    sx = 1132 + k * 17 + (k // 4) * 8
    for j, c in enumerate(("#e2c044", "#c0392b", "#2a2724")):
        rect(sx, by0 + 112 + j * 10, 7, 7, c, rx=1)
rect(bx0 + 2, by0 + 32, 10, 92, PLASTIC, rx=2)                                # pins: this end
for i in range(6):
    rect(bx0 - 12, by0 + 36 + i * 15.2, 12, 4, GOLD, rx=1)
for i in range(6):                                                            # holes: far end
    circle(bx0 + 62.5 * s - 9, by0 + 38 + i * 15.2, 4, "#1a2f50", GOLD, 1.5)
rect(bx0 - 22, by0 + 22, 42, 112, "none", rx=6, stroke=PLUM, sw=2.5)
text(bx0 - 22, by0 + 172, "the close-up shows this end", 14, PLUM, 700)

# the checklist
rect(980, 480, 580, 470, PANEL, rx=14)
text(1000, 520, "Check before power", 22, INK, 700)
rows = [(f"Pi pin {n}", WIRE[PI[n][0]], f"→  {p}")
        for n, p in ((1, "VCC"), (3, "SDA"), (5, "SCL"), (6, "GND"))]
rows += [("OE", PLUM, "nothing"), ("V+", PLUM, "nothing from the Pi")]
for i, (a, col, b) in enumerate(rows):
    y = 568 + i * 44
    rect(1000, y - 18, 22, 22, "none", rx=4, stroke=INK, sw=2)
    text(1038, y, a, 20, col, 700)
    text(1140, y, b, 20, INK)
for i, s_ in enumerate(["On the Pi, pins 1, 3 and 5 sit in a line on the inner",
                        "row, and pin 6 is across from 5 on the edge row."]):
    text(1000, 856 + i * 22, s_, 15, MUTED)
text(1000, 916, "Then: the Pi alone first, servo supply off.", 16, INK, 700)

add("</svg>")
OUT_PCA.write_text("\n".join(svg) + "\n", encoding="utf-8", newline="\n")
print(OUT_PCA)


# ---- docs/wiring-servo-power.svg: the 5 V 6 A supply and the six servos ------------------
OUT_PWR = OUT.with_name("wiring-servo-power.svg")
PLUS, MINUS = WIRE["5v"], WIRE["gnd"]


def poly(points, col, sw=6):
    pts = " ".join(f"{x:.1f},{y:.1f}" for x, y in points)
    add(f'<polyline points="{pts}" fill="none" stroke="{col}" stroke-width="{sw}" '
        f'stroke-linejoin="round" stroke-linecap="round"/>')


svg.clear()
add(f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" '
    f'viewBox="0 0 {W} {H}" font-family="{FONT}">')
rect(0, 0, W, H, BG)
text(48, 66, "Unspilt: servo power and the six servos", 30, INK, 700)
text(48, 98, "Only the PCA9685's green screw terminal gets the 5 V 6 A supply. The Pi keeps its "
     "own USB-C power.", 16, MUTED)
rect(40, 130, 1520, 820, PANEL, rx=14)
text(48, 990, "The supply never touches the Pi. If a servo keeps buzzing or straining, unplug the "
     "supply from the wall.", 16, INK)
text(48, 1018, "Use one PCA9685, the one already wired. The other two are spares.", 16, PLUM, 700)

# the supply and its cable
rect(90, 200, 170, 150, "#151413", rx=14, stroke="#3a3631", sw=2)
rect(70, 245, 22, 14, METAL, rx=2)
rect(70, 290, 22, 14, METAL, rx=2)
text(175, 270, "BTF", 18, MUTED, 700, "middle")
text(175, 294, "5 V 6 A", 18, MUTED, 700, "middle")
text(175, 385, "the supply (into the wall last)", 15, MUTED, 400, "middle")
add('<path d="M 260 320 C 330 330, 300 445, 372 445" fill="none" stroke="#151413" '
    'stroke-width="9" stroke-linecap="round"/>')
rect(352, 433, 24, 24, "#151413", rx=3)                                       # the round plug

# the green barrel adapter: jack body, then the terminal block with + over -
rect(376, 420, 70, 50, "#1a1a1a", rx=8, stroke="#3a3631", sw=2)
rect(446, 405, 84, 80, "#3fa35a", rx=6)
for y, lab, col in ((425, "+", PLUS), (465, "-", MINUS)):
    circle(488, y, 12, METAL, "#8d8a84", 1.5)
    text(510, y + 7, lab, 22, "#10301a", 700)
text(453, 520, "the green adapter", 15, MUTED, 400, "middle")
text(453, 540, "that came with it", 15, MUTED, 400, "middle")

# the two jumpers, adapter to the PCA9685's terminal
poly([(530, 425), (560, 425), (560, 230), (1058, 230), (1058, 300)], PLUS)
poly([(530, 465), (585, 465), (585, 255), (1112, 255), (1112, 300)], MINUS)
rect(610, 160, 330, 56, BG, rx=10, stroke=INK, sw=1.5)
text(626, 184, "two male-to-male jumpers", 17, INK, 700)
text(626, 205, "the pin clamps under each screw", 14, MUTED)
text(1180, 236, "+  to  V+", 20, PLUS, 700)
text(1180, 262, "-  to  GND", 20, MINUS, 700)
text(1180, 288, "V+ is printed beside the screw on the capacitor side", 14, MUTED)

# the PCA9685
rect(770, 330, 660, 310, "#24406b", rx=12)
add(f'<rect x="1030" y="292" width="110" height="56" rx="5" fill="#3fa35a"/>')  # screw terminal
for sx in (1058, 1112):
    circle(sx, 318, 14, METAL, "#8d8a84", 1.5)
text(1058, 372, "V+", 15, "#f1eee6", 700, "middle")
text(1112, 372, "GND", 15, "#f1eee6", 700, "middle")
circle(850, 395, 32, "#151515", "#8d8a84", 1.5)                               # 1000 uF on board
circle(850, 395, 13, "#2a2724")
text(850, 452, "capacitor", 13, "#b8c4d8", 400, "middle")
rect(1050, 410, 90, 70, "#151515", rx=4)                                      # the chip
rect(776, 380, 14, 160, PLASTIC, rx=2)                                        # the 6-pin end
for i in range(6):
    rect(760, 388 + i * 26, 16, 6, GOLD, rx=1)
for i in (0, 2, 3, 4):                                                        # Pi jumpers: done
    line(735, 391 + i * 26, 760, 391 + i * 26, "#5d574d", 5)
rect(600, 420, 135, 70, BG, rx=10, stroke="#5d574d", sw=1.5)
text(614, 448, "to the Pi", 16, MUTED, 700)
text(614, 470, "done, step 1", 14, MUTED)

cols = [820 + k * 34 + (k // 4) * 22 for k in range(16)]
for k, cx in enumerate(cols):
    text(cx + 6, 548, str(k), 12, "#b8c4d8", 400, "middle")
    for j, c in enumerate(("#e2c044", "#c0392b", "#2a2724")):
        rect(cx, 556 + j * 20, 12, 12, c, rx=2)
rect(cols[0] - 12, 532, cols[5] - cols[0] + 36, 84, "none", rx=8, stroke=PLUM, sw=2.5)
text(cols[0] - 10, 522, "channels 0 to 5", 16, PLUM, 700)

# six servos and their leads, brown on the outer edge
centres = [660 + i * 118 for i in range(6)]
for k, sx in enumerate(centres):
    cx = cols[k] + 6
    for dx, c in ((-5, "#e98b2a"), (0, "#c0392b"), (5, "#6b4a2e")):         # signal, +, brown
        add(f'<path d="M {cx + dx} 616 C {cx + dx} 690, {sx + dx} 700, {sx + dx} 770" '
            f'fill="none" stroke="{c}" stroke-width="3"/>')
    rect(sx - 34, 770, 68, 40, "#2b6cb0", rx=5)
    circle(sx - 12, 790, 9, "#f1eee6")
    text(sx, 832, "servo", 13, MUTED, 400, "middle")
text(1395, 720, "brown or black wire", 16, INK, 700)
text(1395, 742, "on the outer edge", 16, INK, 700)
text(1395, 764, "(the black row)", 14, MUTED)
text(1395, 796, "rows, board inward:", 14, MUTED)
text(1395, 816, "signal, +, ground", 14, MUTED)
text(660, 868, "Any six servos, any order for now: I map each channel to its finger next.",
     15, MUTED)

# the order to do it in
steps = ["1. Supply's round plug into the green adapter.",
         "2. Supply into the wall. Measure + to -: about +5 V",
         "    (-5 V means the two leads are swapped).",
         "3. Unplug the supply from the wall.",
         "4. Adapter + to V+, - to GND.",
         "5. Six servos on channels 0 to 5.",
         "6. Supply back into the wall: each servo turns",
         "    to its centre once and stops."]
text(70, 600, "In this order", 20, INK, 700)
for i, s_ in enumerate(steps):
    text(70, 634 + i * 26, s_, 16, INK if not s_.startswith("    ") else MUTED)

add("</svg>")
OUT_PWR.write_text("\n".join(svg) + "\n", encoding="utf-8", newline="\n")
print(OUT_PWR)


# ---- docs/wiring-mcp3008.svg: the ADC for the live sensors ------------------------------
OUT_ADC = OUT.with_name("wiring-mcp3008.svg")
SPI = {"mosi": "#4ea3f0", "miso": "#b48ef0", "sclk": "#f2d04b", "ce0": "#5cc47a", "sig": "#5fd0c9"}
# Pi header pin -> (colour, what the Pi pin is, where it goes)
ADC_PI = {
    17: (WIRE["3v3"], "3.3 V", "the breadboard's 3.3 V rail"),
    19: (SPI["mosi"], "MOSI", "MCP3008 pin 11 (DIN)"),
    21: (SPI["miso"], "MISO", "MCP3008 pin 12 (DOUT)"),
    23: (SPI["sclk"], "SCLK", "MCP3008 pin 13 (CLK)"),
    24: (SPI["ce0"], "CE0", "MCP3008 pin 10 (CS)"),
    25: (WIRE["gnd"], "GND", "the breadboard's GND rail"),
}
# MCP3008 pins, notch at the top: 1 to 8 down the left, 9 to 16 up the right
RIGHT = {16: ("VDD", WIRE["3v3"], "3.3 V rail"), 15: ("VREF", WIRE["3v3"], "3.3 V rail"),
         14: ("AGND", WIRE["gnd"], "GND rail"), 13: ("CLK", SPI["sclk"], "Pi pin 23"),
         12: ("DOUT", SPI["miso"], "Pi pin 21"), 11: ("DIN", SPI["mosi"], "Pi pin 19"),
         10: ("CS", SPI["ce0"], "Pi pin 24"), 9: ("DGND", WIRE["gnd"], "GND rail")}

svg.clear()
add(f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" '
    f'viewBox="0 0 {W} {H}" font-family="{FONT}">')
rect(0, 0, W, H, BG)
text(48, 66, "Unspilt: the MCP3008 for the live sensors", 30, INK, 700)
text(48, 98, "Six more jumpers from the Pi to the breadboard. Pins 1 to 14 keep the PCA9685 "
     "and vibration jumpers as they are.", 16, MUTED)
text(48, 990, "Wire with the Pi off. The chip straddles the breadboard's middle gap, notch "
     "(or dot) at the top.", 16, INK)
text(48, 1018, "If the chip ever feels warm, unplug the Pi: it is in backwards or a rail is "
     "swapped.", 16, PLUM, 700)

# panel 1: the six Pi pins, turned as in step 1 (pin 1 nearest you, numbers climb away)
panel(40, 560, "1. The Pi end", "Turned as in step 1: pin 1 nearest you.")
text(60, 236, "pins 27 to 40: unused, toward the USB ports", 14, MUTED)
XE2, XI2 = 300, 364


def row_y2(r):                     # rows 7 to 14 (pins 13 to 28), nearest you at the bottom
    return 880 - (r - 7) * 76


for r in range(7, 15):
    for n, x in ((2 * r, XE2), (2 * r - 1, XI2)):
        y = row_y2(r)
        used = n in ADC_PI
        fill = ADC_PI[n][0] if used else PIN_OFF
        circle(x, y, 22, fill, opacity=1 if used or r > 7 else 0.5)
        text(x, y + 6, str(n), 16, BG if used else PIN_OFF_TXT, 700, "middle")
        if not used:
            continue
        col, sig, to = ADC_PI[n]
        if x == XE2:               # edge row: tag on the left
            rect(64, y - 26, 190, 52, BG, rx=8, stroke=col, sw=2)
            line(254, y, XE2 - 22, y, col)
            text(242, y - 4, sig, 18, col, 700, "end")
            text(242, y + 17, "to " + to.replace("MCP3008 ", ""), 13, INK, 400, "end")
        else:                      # inner row: tag on the right
            rect(410, y - 26, 176, 52, BG, rx=8, stroke=col, sw=2)
            line(XI2 + 22, y, 410, y, col)
            text(422, y - 4, sig, 18, col, 700)
            text(422, y + 17, "to " + to.replace("MCP3008 ", "").replace("the breadboard's ", ""), 13, INK)
text(XE2, 932, "edge", 13, MUTED, 400, "middle")
text(XI2, 932, "inner", 13, MUTED, 400, "middle")
text(60, 300, "Pin 14 here already grounds the vibration module;", 14, MUTED)
text(60, 320, "pins 1 to 12, below, hold the PCA9685 jumpers.", 14, MUTED)

# panel 2: the chip, from above
panel(620, 940, "2. The chip, from above", "Notch at the top. Go by the pin numbers.")
CX, CW, Y1, DY = 1010, 150, 290, 70
rect(CX, Y1 - 50, CW, 8 * DY + 30, "#151515", rx=8)
add(f'<path d="M {CX + CW / 2 - 22} {Y1 - 50} a 22 22 0 0 0 44 0" fill="{PANEL}"/>')   # the notch
circle(CX + 22, Y1 - 22, 6, "#3a3631")                                                # the dot
text(CX + CW / 2, Y1 + 4 * DY - 20, "MCP3008", 18, MUTED, 700, "middle")
for i in range(8):                                     # left side: pins 1 to 8, the inputs
    y, pin = Y1 + i * DY, i + 1
    rect(CX - 26, y - 7, 26, 14, METAL, rx=2)
    text(CX + 14, y + 6, str(pin), 15, INK, 700)
    if pin <= 4:
        col = SPI["sig"]
        line(CX - 26, y, 870, y, col)
        rect(660, y - 22, 210, 44, BG, rx=8, stroke=col, sw=2)
        text(672, y - 2, f"CH{pin - 1}: sensor {pin}", 16, col, 700)
        text(672, y + 16, "its SIG (divider first, if +VS/-VS)", 11, INK)
    else:
        text(CX - 40, y + 6, f"CH{pin - 1}: empty for now", 14, MUTED, 400, "end")
for pin, (name, col, to) in RIGHT.items():             # right side: 16 at the top down to 9
    y = Y1 + (16 - pin) * DY
    rect(CX + CW, y - 7, 26, 14, METAL, rx=2)
    text(CX + CW - 14, y + 6, str(pin), 15, INK, 700, "end")
    line(CX + CW + 26, y, 1290, y, col)
    rect(1290, y - 22, 250, 44, BG, rx=8, stroke=col, sw=2)
    text(1302, y + 6, f"{name}: {to}", 17, col, 700)
# the 0.1 uF from VDD to GND, close to the chip
cy = Y1 - 8
add(f'<path d="M {CX + CW + 60} {Y1} v -54 h 36" fill="none" stroke="{WIRE["3v3"]}" stroke-width="3"/>')
rect(CX + CW + 96, Y1 - 66, 8, 24, "#d9b26a", rx=2)
rect(CX + CW + 108, Y1 - 66, 8, 24, "#d9b26a", rx=2)
add(f'<path d="M {CX + CW + 116} {Y1 - 54} h 30" fill="none" stroke="{WIRE["gnd"]}" stroke-width="3"/>')
text(CX + CW + 150, Y1 - 48, "0.1 uF: pin 16 to GND", 14, INK, 700)
text(660, 880, "Sensor boards: VCC and GND to the rails for single-supply boards; +VS / -VS",
     15, MUTED)
text(660, 902, "boards go to the 9 V batteries instead (docs/wiring.md). Channels 4 to 7 are for "
     "sensors 5 to 8.", 15, MUTED)

add("</svg>")
OUT_ADC.write_text("\n".join(svg) + "\n", encoding="utf-8", newline="\n")
print(OUT_ADC)
