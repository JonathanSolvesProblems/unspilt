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
C0 = 13                            # the chip's first row on the breadboard (pin 1 in e13, as built)
ADC_PI = {
    17: (WIRE["3v3"], "3.3 V", "the + rail (red line)"),
    19: (SPI["mosi"], "MOSI", f"hole j{C0 + 5}: chip pin 11"),
    21: (SPI["miso"], "MISO", f"hole j{C0 + 4}: chip pin 12"),
    23: (SPI["sclk"], "SCLK", f"hole j{C0 + 3}: chip pin 13"),
    24: (SPI["ce0"], "CE0", f"hole j{C0 + 6}: chip pin 10"),
    25: (WIRE["gnd"], "GND", "the − rail (blue line)"),
}

svg.clear()
add(f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" '
    f'viewBox="0 0 {W} {H}" font-family="{FONT}">')
rect(0, 0, W, H, BG)
text(48, 66, "Unspilt: the MCP3008 for the live sensors", 30, INK, 700)
text(48, 98, "Six jumpers from the Pi, four short ones on the board, one capacitor. The Pi's pins "
     "1 to 14 stay as they are.", 16, MUTED)
text(48, 990, "Wire with the Pi off. The chip straddles the breadboard's middle gap, its dot "
     f"(pin 1) at the top left, in e{C0}.", 16, INK)
text(48, 1018, "If the chip ever feels warm, unplug the Pi: it is in backwards or a rail is "
     "swapped.", 16, PLUM, 700)

# panel 1: the six Pi pins, turned as in step 1 (pin 1 nearest you, numbers climb away)
panel(40, 560, "1. The Pi end", "The Pi's own header, all 40 pins, held as in tab 1.")
text(60, 236, "Pin 1 is the bottom corner here, nearest you.", 14, INK, 700)
text(60, 256, "Count pairs up from it (the numbers on the left):", 14, INK)
text(60, 276, "17 is pair 9, 25 is pair 13. 19 and 21 sit either side of the middle.", 14, INK)
XE2, XI2 = 300, 364
PCA_IN = {1, 3, 5, 6}


def row_y2(r):                     # pair r (pins 2r-1 inner, 2r edge); pair 1 nearest you
    return 900 - (r - 1) * 29


text((XE2 + XI2) / 2, 322, "USB end", 12, MUTED, 400, "middle")
text(78, 322, "pair", 12, MUTED, 700, "middle")
for r in (5, 10, 15):              # guide lines every five pairs, for counting
    gy = row_y2(r) - 14.5
    add(f'<line x1="62" y1="{gy}" x2="388" y2="{gy}" stroke="#4a453e" stroke-width="1" '
        f'stroke-dasharray="4 4"/>')
for r in range(1, 21):
    y = row_y2(r)
    five = r % 5 == 0
    text(78, y + 4, str(r), 12 if five else 11, INK if five else MUTED, 700 if five else 400, "middle")
    for n, x in ((2 * r, XE2), (2 * r - 1, XI2)):
        used = n in ADC_PI
        if used:
            fill, op = ADC_PI[n][0], 1
        elif n in PCA_IN:
            fill, op = WIRE[PI[n][0]], 0.4
        else:
            fill, op = PIN_OFF, 1
        circle(x, y, 12, fill, opacity=op)
        text(x, y + 4, str(n), 11, BG if used else (INK if n in PCA_IN else PIN_OFF_TXT), 700,
             "middle")
# tags: the five inner pins fan out to the right, CE0 (edge) to the left
FAN = {25: 470, 23: 526, 21: 582, 19: 638, 17: 694}
for n, ty in FAN.items():
    col, sig, to = ADC_PI[n]
    y = row_y2((n + 1) // 2)
    add(f'<path d="M {XI2 + 12} {y} L 394 {y} L 410 {ty}" fill="none" stroke="{col}" '
        f'stroke-width="3" stroke-linejoin="round"/>')
    rect(410, ty - 23, 176, 46, BG, rx=8, stroke=col, sw=2)
    text(422, ty - 4, f"{n}: {sig}", 16, col, 700)
    text(422, ty + 15, "to " + ("breadboard " + to.split(":")[0] if ":" in to else to), 12, INK)
col, sig, to = ADC_PI[24]
y = row_y2(12)
rect(104, y - 23, 164, 46, BG, rx=8, stroke=col, sw=2)
line(268, y, XE2 - 12, y, col, 3)
text(256, y - 4, f"24: {sig}", 16, col, 700, "end")
text(256, y + 15, "to breadboard " + to.split(":")[0], 12, INK, 400, "end")
text(392, 862, "1, 3, 5, 6: PCA9685, in already", 12, MUTED)
text(392, 882, "2, 11, 14: vibration, Dec 12", 12, MUTED)
text(XE2, 934, "edge", 13, MUTED, 400, "middle")
text(XI2, 934, "inner", 13, MUTED, 400, "middle")

# panel 2: the half-size breadboard from above, turned so row 1 is at the top and a is on the left
panel(620, 940, "2. On the breadboard (the half-size one)",
      "Turn it so row 1 is at the top and hole a is on the left. Match the printed numbers.")
P = 21
COLX = {c: 830 + k * P for k, c in enumerate("abcde")}
COLX.update({c: 830 + (k + 7) * P for k, c in enumerate("fghij")})     # 3 pitches across the gap
L_PLUS, L_MINUS = COLX["a"] - 3 * P, COLX["a"] - 2 * P
R_PLUS, R_MINUS = COLX["j"] + 2 * P, COLX["j"] + 3 * P      # as printed on the kit's board: red inside


def ry(r):                                 # breadboard row r (1 to 30) -> y
    return 282 + (r - 1) * P


def hole(x, y, col="#5d574d"):
    rect(x - 4, y - 4, 8, 8, col, rx=1)


rect(L_PLUS - 22, 244, R_MINUS - L_PLUS + 44, ry(30) - 244 + 18, "#e6e0d3", rx=10)
# shade each rail column in its own colour: the + and - columns sit one hole apart, and a wire
# one column off is a short
for x, tint in ((L_PLUS, "#f2c4c4"), (R_PLUS, "#f2c4c4"), (L_MINUS, "#c4d3f2"), (R_MINUS, "#c4d3f2")):
    rect(x - 9, ry(1) - 12, 18, ry(30) - ry(1) + 24, tint, rx=4)
add(f'<line x1="{(COLX["e"] + COLX["f"]) / 2}" y1="250" x2="{(COLX["e"] + COLX["f"]) / 2}" '
    f'y2="{ry(30) + 10}" stroke="#cfc8b8" stroke-width="10"/>')                  # the middle gap
for x, col in ((L_PLUS - 12, "#d33"), (L_MINUS + 12, "#36c"), (R_PLUS - 12, "#d33"),
               (R_MINUS + 12, "#36c")):
    line(x, 256, x, ry(30) + 6, col, 2)
for x, s, col in ((L_PLUS, "+", "#d33"), (L_MINUS, "−", "#36c"), (R_MINUS, "−", "#36c"),
                  (R_PLUS, "+", "#d33")):
    text(x, 236, s, 20, col, 700, "middle")
for c, x in COLX.items():
    text(x, 266, c, 11, "#6b6458", 700, "middle")
for r in range(1, 31):
    y = ry(r) + 4
    text(COLX["a"] - 12, y, str(r), 9, "#6b6458", 700, "end")
    text(COLX["j"] + 12, y, str(r), 9, "#6b6458", 700)
    for x in list(COLX.values()) + [L_PLUS, L_MINUS, R_MINUS, R_PLUS]:
        hole(x, ry(r))

# the chip: pin 1 in e{C0}, pins 1 to 8 down column e, 9 to 16 back up column f (16 in f{C0});
# this chip has no end notch, only the round dot over pin 1, so that is what is drawn
cx0, cx1 = COLX["e"] + 7, COLX["f"] - 7
rect(cx0, ry(C0) - 13, cx1 - cx0, ry(C0 + 7) - ry(C0) + 26, "#151515", rx=4)
circle(cx0 + 22, ry(C0) - 1, 5, "#e6e0d3")
add(f'<text transform="rotate(90 {(cx0 + cx1) / 2} {ry(C0 + 3) + 10})" x="{(cx0 + cx1) / 2}" '
    f'y="{ry(C0 + 3) + 14}" font-size="11" font-weight="700" fill="#8f887b" text-anchor="middle">'
    f'MCP3008</text>')
for i in range(8):
    y = ry(C0 + i)
    rect(COLX["e"] - 5, y - 3, 12, 6, METAL, rx=1)
    rect(COLX["f"] - 7, y - 3, 12, 6, METAL, rx=1)
    text(cx0 + 3, y + 4, str(i + 1), 9, INK, 700)
    text(cx1 - 3, y + 4, str(16 - i), 9, INK, 700, "end")


def jump(x1, y1, x2, y2, col, lift=16):
    """A short jumper on the board, drawn as an arc with its two ends in holes (dark-edged, so
    the pale GND colour still reads on the beige board)."""
    d = f'M {x1} {y1} Q {(x1 + x2) / 2} {min(y1, y2) - lift} {x2} {y2}'
    add(f'<path d="{d}" fill="none" stroke="#2b2722" stroke-width="7" stroke-linecap="round"/>')
    add(f'<path d="{d}" fill="none" stroke="{col}" stroke-width="4" stroke-linecap="round"/>')
    circle(x1, y1, 5, "#2b2722")
    circle(x2, y2, 5, "#2b2722")
    circle(x1, y1, 3.5, col)
    circle(x2, y2, 3.5, col)


jump(COLX["j"], ry(C0), R_PLUS, ry(C0), WIRE["3v3"])              # pin 16 VDD -> +
jump(COLX["j"], ry(C0 + 1), R_PLUS, ry(C0 + 1), WIRE["3v3"])      # pin 15 VREF -> +
jump(COLX["j"], ry(C0 + 2), R_MINUS, ry(C0 + 2), WIRE["gnd"])     # pin 14 AGND -> -
jump(COLX["j"], ry(C0 + 7), R_MINUS, ry(C0 + 7), WIRE["gnd"])     # pin 9 DGND -> -
# the 0.1 uF (104) from VDD's row to the - rail, legs in h{C0} and the - rail two rows up
hx, hy, mx, my = COLX["h"], ry(C0), R_MINUS, ry(C0 - 2)
add(f'<path d="M {hx} {hy} L {(hx + mx) / 2 - 6} {(hy + my) / 2 + 4} M {(hx + mx) / 2 + 6} '
    f'{(hy + my) / 2 - 4} L {mx} {my}" stroke="#d9b26a" stroke-width="2.5"/>')
circle((hx + mx) / 2, (hy + my) / 2, 9, "#d9b26a")
circle(hx, hy, 3, "#d9b26a")
circle(mx, my, 3, "#d9b26a")

# the six Pi jumpers arrive from the right, each tag pointing at its hole
PI_IN = [(17, R_PLUS, 3, 300), (25, R_MINUS, 5, 360), (23, COLX["j"], C0 + 3, 470),
         (21, COLX["j"], C0 + 4, 530), (19, COLX["j"], C0 + 5, 590), (24, COLX["j"], C0 + 6, 650)]
for pin, hx, r, ty in PI_IN:
    col, sig, to = ADC_PI[pin]
    add(f'<path d="M 1214 {ty} L 1180 {ty} L {hx} {ry(r)}" fill="none" stroke="{col}" '
        f'stroke-width="4" stroke-linejoin="round" stroke-linecap="round"/>')
    circle(hx, ry(r), 5, col)
    rect(1214, ty - 24, 326, 48, BG, rx=8, stroke=col, sw=2)
    text(1226, ty - 3, f"Pi pin {pin}: {sig}", 16, col, 700)
    text(1226, ty + 16, "into " + to, 13, INK)

ON_BOARD = [(WIRE["3v3"], f"j{C0} to the + rail, j{C0 + 1} to the + rail (chip pins 16, 15)"),
            (WIRE["gnd"], f"j{C0 + 2} to the − rail, j{C0 + 7} to the − rail (chip pins 14, 9)"),
            ("#d9b26a", f"the 0.1 µF (104): one leg in h{C0}, one in the − rail")]
text(1214, 730, "Short ones on the board", 16, INK, 700)
for i, (col, s) in enumerate(ON_BOARD):
    line(1216, 758 + i * 28, 1236, 758 + i * 28, col, 5)
    text(1246, 763 + i * 28, s, 13, INK)
text(1214, 862, "Pink column = + (3.3 V), next to the red line.", 13, INK, 700)
text(1214, 882, "Blue column = − (GND), next to the blue line.", 13, INK, 700)
text(1214, 900, "They are one hole apart: check every rail end twice.", 13, MUTED)
text(640, 930, f"Left half, rows {C0} to {C0 + 3}, holes a to d: the four sensor inputs (tab 6). "
     "Leave the left rails free.", 14, SPI["sig"])

add("</svg>")
OUT_ADC.write_text("\n".join(svg) + "\n", encoding="utf-8", newline="\n")
print(OUT_ADC)


# ---- shared by the two sensor drawings ---------------------------------------------------
BOARD, TEAL, GOOD = "#7a2e3b", SPI["sig"], "#5cc47a"
P9, N9, G_, V33 = "#e5484d", "#7c9cf5", WIRE["gnd"], WIRE["3v3"]
SNAPS = (("red", "#e5484d"), ("yellow", "#e8c547"), ("green", "#2fa39a"))   # the kit's cable


def sensor_board(x, y, w, h, pins, title):
    """A generic muscle-sensor board from above: the cable jack on its left edge and its pins
    along the bottom edge with their printed names. Returns the pins' x positions."""
    rect(x, y, w, h, BOARD, rx=8)
    rect(x - 14, y + 22, 30, 26, "#151413", rx=3)                              # 3.5 mm jack
    text(x + 26, y + 40, title, 16, "#f1eee6", 700)
    step = w / (len(pins) + 1)
    xs = [x + step * (i + 1) for i in range(len(pins))]
    for px, name in zip(xs, pins):
        text(px, y + h - 26, name, 15, "#f1eee6", 700, "middle")
        rect(px - 7, y + h - 16, 14, 14, GOLD, rx=2)
    return xs


def v3_board(x, y, w, h, title="V3 type"):
    """The kit's board as photographed on Dec 10, headers down: a 3-pin header (+VS GND -VS)
    and a 2-pin header (SIG GND) on one edge, the electrode jack on the opposite edge, no gain
    trimmer. Returns the five pins' x positions in that order."""
    rect(x, y, w, h, BOARD, rx=8)
    for hx, hy in ((x + 14, y + 14), (x + w - 14, y + 14), (x + 14, y + h - 14),
                   (x + w - 14, y + h - 14)):
        circle(hx, hy, 8, BG, METAL, 1.5)
    rect(x + 34, y - 12, 44, 30, "#151413", rx=3)                              # 3.5 mm jack
    rect(x + w - 96, y + 18, 46, 26, "#151413", rx=2)                          # TL084
    text(x + w - 73, y + 35, "TL084", 10, MUTED, 700, "middle")
    text(x + 92, y + 40, title, 16, "#f1eee6", 700)
    xs = [x + w * f for f in (0.17, 0.29, 0.41, 0.63, 0.75)]
    rect(xs[0] - 16, y + h - 22, xs[2] - xs[0] + 32, 20, "#151413", rx=3)    # 3-pin header
    rect(xs[3] - 16, y + h - 22, xs[4] - xs[3] + 32, 20, "#151413", rx=3)    # 2-pin header
    for px, name in zip(xs, ("+VS", "GND", "-VS", "SIG", "GND")):
        text(px, y + h - 30, name, 14, "#f1eee6", 700, "middle")
        rect(px - 6, y + h - 18, 12, 12, GOLD, rx=2)
    return xs


def resistor(x1, y1, x2, y2, col):
    """A 1% metal-film resistor (blue body, bands) on a straight lead."""
    line(x1, y1, x2, y2, col, 3)
    mx, my = (x1 + x2) / 2, (y1 + y2) / 2
    across = y1 == y2
    w, h = (64, 22) if across else (22, 64)
    rect(mx - w / 2, my - h / 2, w, h, "#6f9bd1", rx=8)
    for k in range(4):
        if across:
            rect(mx - 20 + k * 11, my - h / 2, 4, h, "#2a2724")
        else:
            rect(mx - w / 2, my - 20 + k * 11, w, 4, "#2a2724")


def capacitor(x, y1, y2, plates, col_top, col_bottom):
    """A 0.1 uF ceramic, drawn as two plates at height `plates` on a vertical lead."""
    line(x, y1, x, plates - 6, col_top, 3)
    line(x, plates + 6, x, y2, col_bottom, 3)
    line(x - 16, plates - 6, x + 16, plates - 6, "#d9b26a", 4)
    line(x - 16, plates + 6, x + 16, plates + 6, "#d9b26a", 4)


def dot(x, y, col):
    circle(x, y, 6, col)


def tick_box(x, y):
    rect(x, y - 16, 20, 20, "none", rx=4, stroke=INK, sw=2)


# ---- docs/wiring-sensor-kit.svg: the sensor kit, what is left before any wiring ---------
OUT_KIT = OUT.with_name("wiring-sensor-kit.svg")
svg.clear()
add(f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" '
    f'viewBox="0 0 {W} {H}" font-family="{FONT}">')
rect(0, 0, W, H, BG)
text(48, 66, "Unspilt: the sensor kit, before any wiring", 30, INK, 700)
text(48, 98, "REF is decided and the replay shots are filmed. One check left: the bench list. "
     "Then tab 5, the ADC, rebuilt with a beep test after every step.", 16, MUTED)
text(48, 990, "Tell me anything missing from the bench list. Then tab 5, the ADC, and the sensors "
     "onto it.", 16, INK)
text(48, 1018, "The electrodes stay in their packet until both 9 V rails read right in tab 6.",
     16, PLUM, 700)


def tick(x, y, col=GOOD):
    poly([(x, y), (x + 7, y + 7), (x + 20, y - 8)], col, 4)


# what is done: one strip
rect(40, 116, 1520, 56, PANEL, rx=12)
text(60, 151, "Done", 17, GOOD, 700)
for x, s in ((130, "10 boards: 4 + 6 spare"), (400, "labels: +VS GND -VS, SIG GND"),
             (760, "pins soldered"), (960, "two GND pins joined"),
             (1220, "REF: the green snap")):
    tick(x, 143)
    text(x + 30, 151, s, 16, INK)

# panel 1: REF, decided (the meter checks were done on Dec 10)
rect(40, 190, 960, 760, PANEL, rx=14)
text(60, 230, "1. REF: the green snap (decided)", 22, INK, 700)
tick(420, 222)
text(60, 258, "Nothing left to do here. The arm confirms it in tab 6.", 15, MUTED)

# the sensor board with its cable plugged in
BX, BY, BW, BH = 200, 360, 340, 150
xs = v3_board(BX, BY, BW, BH, "red sensor board")
gnd_x = xs[1]
rect(BX + 46, BY - 52, 20, 44, "#bdb9b0", rx=4)                                # the plug
add(f'<path d="M {BX + 56} {BY - 52} C {BX + 56} {BY - 90}, 600 {BY - 70}, 700 {BY - 10} '
    f'S 780 {BY + 60}, 800 {BY + 60}" fill="none" stroke="#bdb9b0" stroke-width="6"/>')
SNAP_X = 870
snap_y = [BY - 20, BY + 60, BY + 140]
for (name, col), sy, n in zip(SNAPS, snap_y, (1, 2, 3)):
    add(f'<path d="M 800 {BY + 60} C 820 {BY + 60}, 830 {sy}, {SNAP_X - 18} {sy}" fill="none" '
        f'stroke="#bdb9b0" stroke-width="3"/>')
    circle(SNAP_X, sy, 18, col, "#ece8de", 1.5)
    circle(SNAP_X, sy, 6, METAL)
    text(SNAP_X + 30, sy + 6, f"{n}  {name}", 16, INK, 700)
text(BX - 8, BY - 34, "cable in", 13, MUTED, 400, "end")
text(BX - 8, BY - 16, "the jack", 13, MUTED, 400, "end")

# green marked as REF
circle(SNAP_X, snap_y[2], 27, "none", TEAL, 3)
text(SNAP_X - 40, snap_y[2] + 6, "REF", 18, TEAL, 700, "end")
text(SNAP_X + 30, snap_y[0] + 26, "muscle", 13, MUTED)
text(SNAP_X + 30, snap_y[1] + 26, "muscle", 13, MUTED)

FOUND = [("What the meter showed (Dec 10)", 700, INK),
         ("Black probe on the board's GND, red probe on each snap: no beep on any of them.", 400, INK),
         ("These boards do not tie REF straight to GND, so that test cannot find it.", 400, MUTED),
         ("Each snap beeps to its own part of the plug (tip, ring, sleeve): the cable is fine.", 400,
          INK),
         ("", 400, INK),
         ("The decision", 700, INK),
         ("Green is REF: it goes on the bony point of the elbow, red and yellow on the muscle.", 400,
          INK),
         ("Tab 6 confirms it on the arm. If a clench barely moves the level, swap green with", 400,
          INK),
         ("red or yellow and look again.", 400, INK)]
for i, (s, wt, col) in enumerate(FOUND):
    text(60, 680 + i * 28, s, 16, col, wt)

# panel 2: the bench list
rect(1020, 190, 540, 760, PANEL, rx=14)
text(1040, 230, "2. Check the bench list", 22, INK, 700)
text(1040, 258, "For tab 6: one sensor and the meter. Tick each one you find.", 15, MUTED)
KIT = ["1 red sensor board and its cable",
       "3 electrode pads",
       "1 empty breadboard (no Pi jumpers on it)",
       "5 female-to-male jumpers",
       "2 × 9 V batteries and 2 snap leads",
       "Multimeter and its two probes",
       "2 male-to-male jumpers, for the meter's battery check",
       "Tape, to hold the probes on the jumper pins",
       "Rubbing alcohol and a tissue",
       "The phone on its tripod, to film the meter"]
for i, item in enumerate(KIT):
    y = 304 + i * 40
    tick_box(1040, y)
    text(1074, y, item, 16, INK)
text(1040, 934, "Missing something? Tell me which.", 15, PLUM, 700)

add("</svg>")
OUT_KIT.write_text("\n".join(svg) + "\n", encoding="utf-8", newline="\n")
print(OUT_KIT)


# ---- docs/wiring-sensor.svg: one sensor on the arm, read with the multimeter -------------
# A stand-alone check (written while tab 5 was skipped on Dec 11; the ADC is back since that
# evening): the board on the two 9 V batteries, the meter on SIG, nothing joined to the Pi.
OUT_ONE = OUT.with_name("wiring-sensor.svg")
svg.clear()
add(f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" '
    f'viewBox="0 0 {W} {H}" font-family="{FONT}">')
rect(0, 0, W, H, BG)
text(48, 66, "Unspilt: one sensor on the arm, read with the meter", 30, INK, 700)
text(48, 98, "Optional, on its own: nothing here touches the Pi. Two 9 V batteries, the board and "
     "the multimeter.", 16, MUTED)
text(48, 990, "Nothing in this step is joined to the Pi or the mains, so the pads can go on as soon "
     "as the two battery rows read right.", 16, INK)
text(48, 1018, "Use an empty breadboard (not tab 5's), rows 1, 5 and 9 on its left half. The +9 V "
     "and -9 V rows must never touch.", 16, PLUM, 700)

# panel 1: the V3 board on the two 9 V batteries, the meter on SIG
rect(40, 130, 1000, 820, PANEL, rx=14)
text(60, 170, "1. Wire it: three pins to the batteries, the meter on SIG", 22, INK, 700)
text(60, 200, "A female-to-male jumper on each of the five pins: three into the rows, two left free "
     "for the probes (keep those two apart).", 15, MUTED)
text(60, 232, "Batteries first, board jumpers out: about +9 V from row 1 to row 5, about -9 V from "
     "row 9 to row 5 (probes on M-M jumpers).", 14, INK)
pvs, pg, pnv, psig, pg2 = v3_board(300, 262, 420, 120, "Muscle Sensor V3")
PB = 382                                                                       # pins' lower edge
RP, RG, RN = 720, 770, 820                                                     # the three rails
for y, lab, col in ((RP, "+9 V: row 1", P9), (RG, "GND: row 5", G_), (RN, "-9 V: row 9", N9)):
    line(230, y, 1010, y, col, 7)
    text(240, y - 12, lab, 15, col, 700)
text(1010, RP - 12, "each row: holes a to e, joined", 14, MUTED, 400, "end")
line(pvs, PB, pvs, RP, P9, 4)
dot(pvs, RP, P9)
line(pg, PB, pg, RG, G_, 4)
dot(pg, RG, G_)
line(pnv, PB, pnv, RN, N9, 4)
dot(pnv, RN, N9)

# SIG and the spare GND pin: a short jumper on each, a probe taped to its free pin
BLACK_LEAD = "#8f887b"
TIP = 470
for px, col, lead, lab, side in ((psig, TEAL, P9, "red probe", "end"),
                                 (pg2, G_, BLACK_LEAD, "black probe", "start")):
    line(px, PB, px, TIP, col, 4)
    rect(px - 4, TIP, 8, 16, METAL, rx=2)                                      # jumper's pin
    line(px, TIP + 20, px, TIP + 58, lead, 10)                                 # the probe
    text(px - 16 if side == "end" else px + 16, TIP + 44, lab, 13, lead, 700, side)
text(psig - 16, TIP - 30, "SIG", 13, TEAL, 700, "end")
text(pg2 + 16, TIP - 30, "GND (the spare)", 13, INK, 700)

# the multimeter
MX, MY, MW, MH = 780, 290, 220, 380
rect(MX, MY, MW, MH, "#2f2b26", rx=16, stroke="#e8a13a", sw=3)
rect(MX + 25, MY + 25, MW - 50, 70, "#a9b89a", rx=6)                           # the display
text(MX + MW / 2, MY + 72, "DC V", 30, "#2a2724", 700, "middle")
DCX, DCY = MX + MW / 2, MY + 180
circle(DCX, DCY, 52, BG, METAL, 2)
line(DCX, DCY, DCX - 34, DCY - 34, "#e8a13a", 6)
text(DCX - 62, DCY - 46, "V⎓", 18, INK, 700, "end")
text(DCX, DCY + 82, "DC volts, 20 V range", 13, INK, 700, "middle")
COM_X, VO_X, JY = MX + 80, MX + 160, MY + 340
for jx, lab, col in ((COM_X, "COM", BLACK_LEAD), (VO_X, "VΩ", P9)):
    circle(jx, JY, 12, "#151413", col, 3)
    text(jx, JY - 22, lab, 13, INK, 700, "middle")
add(f'<path d="M {psig:.1f} {TIP + 58} C {psig:.1f} 690, {VO_X} 690, {VO_X} {JY + 12}" '
    f'fill="none" stroke="{P9}" stroke-width="4"/>')
add(f'<path d="M {pg2:.1f} {TIP + 58} C {pg2:.1f} 660, {COM_X} 660, {COM_X} {JY + 12}" '
    f'fill="none" stroke="{BLACK_LEAD}" stroke-width="4"/>')

# the electrode cable leaves the jack
add('<path d="M 356 250 C 330 236, 170 290, 150 392" fill="none" stroke="#5d574d" '
    'stroke-width="6"/>')
for k, ((_, col), lab) in enumerate(zip(SNAPS, ("muscle", "muscle", "REF"))):
    sx = 90 + k * 60
    line(150, 392, sx, 432, col, 3)
    circle(sx, 440, 12, col, "#ece8de", 1.5)
    text(sx, 476, lab, 13, INK, 700, "middle")
text(60, 510, "to the electrodes:", 14, MUTED)
text(60, 530, "panel 3", 14, MUTED)

# the two 9 V batteries in series
for y0, name in ((600, "A"), (836, "B")):
    text(60, y0 - 10, f"9 V battery {name}", 15, INK, 700)
    rect(60, y0, 110, 60, "#2a2724", rx=6, stroke="#5d574d", sw=1.5)
    rect(60, y0, 22, 60, "#c8a650", rx=4)
    text(116, y0 + 37, "9 V", 16, MUTED, 700, "middle")
    text(156, y0 + 21, "+", 17, P9, 700, "middle")
    text(156, y0 + 52, "−", 17, INK, 700, "middle")
poly([(170, 615), (200, 615), (200, RP), (230, RP)], P9, 4)                   # A red: +9 V
poly([(170, 645), (215, 645), (215, RG), (230, RG)], "#8f887b", 4)            # A black: GND
poly([(170, 851), (215, 851), (215, RG)], P9, 4)                              # B red: GND
poly([(170, 881), (200, 881), (200, RN), (230, RN)], "#8f887b", 4)            # B black: -9 V
dot(215, RG, G_)
text(60, 920, "A's black and B's red", 14, MUTED)
text(60, 940, "both go to GND.", 14, MUTED)
text(1010, RG + 30, "not joined to the Pi in this step", 14, MUTED, 400, "end")

# panel 2: what the meter should do
rect(1060, 130, 500, 370, PANEL, rx=14)
text(1080, 170, "2. Read it", 22, INK, 700)
text(1080, 198, "DC volts (the V with a straight line), 20 V if the dial has ranges.", 15, MUTED)
for x0, top, lcd in ((1080, "relaxed", "low, < 1 V"), (1320, "hard fist", "clearly up")):
    text(x0, 232, top, 15, INK, 700)
    rect(x0, 244, 220, 70, "#a9b89a", rx=6)
    text(x0 + 110, 290, lcd, 24, "#2a2724", 700, "middle")
READ = [("A good fist lifts it by a volt or more; it falls back on letting go.", INK, 400),
        ("A minus sign: the two probes are swapped.", INK, 400),
        ("High even relaxed: a pad is loose, or the plug is half in.", INK, 400),
        ("Barely moves: swap green with red or yellow, press the pads.", INK, 400),
        ("Film it: the meter and the fist in one shot.", PLUM, 700),
        ("That clip shows the sensor reading a real arm.", MUTED, 400)]
for i, (s, col, wt) in enumerate(READ):
    text(1080, 344 + i * 24 + (8 if i >= 4 else 0), s, 15, col, wt)

# panel 3: on the arm
rect(1060, 520, 500, 430, PANEL, rx=14)
text(1080, 560, "3. On the arm", 22, INK, 700)
text(1080, 588, "Right forearm, palm up, as you look down it.", 15, MUTED)
add('<path d="M 1090 640 C 1150 612, 1300 622, 1540 650 L 1540 705 C 1300 728, 1150 738, '
    '1090 712 Z" fill="#3a3129" stroke="#5d574d" stroke-width="2"/>')
text(1092, 612, "elbow", 13, MUTED)
text(1538, 640, "wrist", 13, MUTED, 400, "end")
for ex, lab, col in ((1112, "REF", SNAPS[2][1]), (1240, "red", SNAPS[0][1]),
                     (1300, "yellow", SNAPS[1][1])):
    circle(ex, 668, 16, "#e8e3d8", col, 3)
    circle(ex, 668, 5, METAL)
    text(ex, 704, lab, 12, INK, 700, "middle")
ARM = [("Red and yellow on the palm side, a hand's width below the", INK),
       ("elbow crease, 2 cm apart along the arm, either way round:", INK),
       ("the muscle that makes the fist. REF (green) on the elbow point.", INK),
       ("", INK),
       ("Wipe the skin with alcohol, snap the cable onto the pads,", INK),
       ("then stick them on and press them down.", INK),
       ("", INK),
       ("One sensor is enough. The other boards: the same check,", MUTED),
       ("one at a time.", MUTED)]
for i, (s, col) in enumerate(ARM):
    text(1080, 764 + i * 21, s, 14, col)

add("</svg>")
OUT_ONE.write_text("\n".join(svg) + "\n", encoding="utf-8", newline="\n")
print(OUT_ONE)
