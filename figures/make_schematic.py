"""Draw the schematic sheets for the IoT-based automated CPR machine.

Sheet 1: power distribution, safety chain, motor drive.
Sheet 2: controller and input/output.
"""
import os
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import FancyBboxPatch, Circle

OUT = os.path.dirname(os.path.abspath(__file__))
plt.rcParams.update({"font.family": "DejaVu Sans"})

NAVY = "#1F3864"
LIGHT = "#DEEAF6"
GREEN = "#E2EFDA"
ORANGE = "#FBE5D6"
GREY = "#F2F2F2"
RED = "#C00000"
PWR = "#C00000"
GNDC = "#404040"
SIG = "#2E75B6"
BUS = "#548235"
V33 = "#7030A0"


def sheet():
    fig, ax = plt.subplots(figsize=(16.54, 11.69))
    ax.set_xlim(0, 100)
    ax.set_ylim(0, 100)
    ax.axis("off")
    fig.subplots_adjust(left=0.008, right=0.992, top=0.992, bottom=0.008)
    return fig, ax


def box(ax, x, y, w, h, title, sub=None, fc=LIGHT, ec=NAVY, fs=8.2, subfs=6.6, lw=1.1):
    ax.add_patch(FancyBboxPatch((x, y), w, h, boxstyle="round,pad=0.10,rounding_size=0.5",
                                facecolor=fc, edgecolor=ec, linewidth=lw, zorder=2))
    if title:
        if sub:
            ax.text(x + w / 2, y + h * 0.63, title, ha="center", va="center", fontsize=fs,
                    color=NAVY, fontweight="bold", zorder=3)
            ax.text(x + w / 2, y + h * 0.27, sub, ha="center", va="center", fontsize=subfs,
                    color="#333333", zorder=3, linespacing=1.45)
        else:
            ax.text(x + w / 2, y + h / 2, title, ha="center", va="center", fontsize=fs,
                    color=NAVY, fontweight="bold", zorder=3)


def wire(ax, pts, color=NAVY, lw=1.15, ls="-"):
    ax.plot([p[0] for p in pts], [p[1] for p in pts], color=color, lw=lw, ls=ls,
            solid_capstyle="round", solid_joinstyle="round", zorder=1)


def dot(ax, x, y, color=NAVY, r=0.34):
    ax.add_patch(Circle((x, y), r, facecolor=color, edgecolor="none", zorder=4))


def gnd(ax, x, y, label=None, down=1.4):
    ax.plot([x, x], [y, y - down], color=GNDC, lw=1.1, zorder=1)
    for i, half in enumerate([1.3, 0.85, 0.4]):
        yy = y - down - i * 0.5
        ax.plot([x - half, x + half], [yy, yy], color=GNDC, lw=1.1, zorder=1)
    if label:
        ax.text(x + 1.9, y - down - 0.8, label, fontsize=6.2, color=GNDC, va="center")


def pin(ax, edge, y, name, side="left", color=NAVY, fs=6.8, stub=1.5):
    if side == "left":
        ax.text(edge + 0.7, y, name, fontsize=fs, color=color, ha="left", va="center", zorder=3)
        wire(ax, [(edge - stub, y), (edge, y)], color=color, lw=1.0)
        return edge - stub
    ax.text(edge - 0.7, y, name, fontsize=fs, color=color, ha="right", va="center", zorder=3)
    wire(ax, [(edge, y), (edge + stub, y)], color=color, lw=1.0)
    return edge + stub


def pin_v(ax, x, edge, name, side="bottom", color=NAVY, fs=6.6, stub=1.4):
    if side == "bottom":
        ax.text(x, edge - 0.55, name, fontsize=fs, color=color, ha="center", va="top", zorder=3)
        wire(ax, [(x, edge), (x, edge - stub)], color=color, lw=1.0)
        return edge - stub
    ax.text(x, edge + 0.55, name, fontsize=fs, color=color, ha="center", va="bottom", zorder=3)
    wire(ax, [(x, edge), (x, edge + stub)], color=color, lw=1.0)
    return edge + stub


def tag(ax, x, y, text, color=NAVY, fs=6.2, side="right"):
    w = 0.52 * len(text) + 1.0
    if side == "right":
        ax.add_patch(FancyBboxPatch((x, y - 1.05), w, 2.1,
                                    boxstyle="round,pad=0.04,rounding_size=0.45",
                                    facecolor="white", edgecolor=color, linewidth=0.9, zorder=3))
        ax.text(x + w / 2, y, text, fontsize=fs, color=color, ha="center", va="center", zorder=4)
        return x + w
    ax.add_patch(FancyBboxPatch((x - w, y - 1.05), w, 2.1,
                                boxstyle="round,pad=0.04,rounding_size=0.45",
                                facecolor="white", edgecolor=color, linewidth=0.9, zorder=3))
    ax.text(x - w / 2, y, text, fontsize=fs, color=color, ha="center", va="center", zorder=4)
    return x - w


# =====================================================================
# SHEET 1 — power, safety chain, motor drive
# =====================================================================
fig, ax = sheet()
ax.text(50, 97.6, "Sheet 1 — Power Distribution, Safety Chain and Motor Drive",
        ha="center", va="center", fontsize=13.5, fontweight="bold", color=NAVY)
ax.text(50, 94.8, "IoT-Based Automated CPR Machine · 12 V drill motor · every ground returns to one star point at the battery negative terminal",
        ha="center", va="center", fontsize=8.0, color="#555")

box(ax, 2.5, 84, 13, 8, "12 V 7 Ah SLA", "J1 · battery", fc=ORANGE, fs=8.0, subfs=6.6)
wire(ax, [(5.0, 84.0), (5.0, 82.6)], color=GNDC, lw=1.3)
gnd(ax, 5.0, 82.6, "star point", down=1.2)

wire(ax, [(15.5, 88.0), (17.4, 88.0)], color=PWR, lw=1.8)
box(ax, 17.4, 85.4, 5.6, 5.2, "F1", "30 A", fc="#FFF2CC", fs=8.0, subfs=7.0)
wire(ax, [(23.0, 88.0), (25.2, 88.0)], color=PWR, lw=1.8)
box(ax, 25.2, 85.4, 7.0, 5.2, "SW1", "main", fc="#FFF2CC", fs=8.0, subfs=7.0)
wire(ax, [(32.2, 88.0), (36.0, 88.0)], color=PWR, lw=1.8)
dot(ax, 33.4, 88.0, color=PWR, r=0.4)
ax.text(33.4, 91.4, "+12 V raw", fontsize=7.4, color=PWR, ha="center", fontweight="bold")

box(ax, 36.0, 84.4, 11.0, 7.2, "ACS758", "50 A hall sensor", fc=LIGHT, fs=8.2, subfs=6.4)
wire(ax, [(47.0, 88.0), (48.5, 88.0), (48.5, 78.0)], color=PWR, lw=1.8)
wire(ax, [(41.5, 84.4), (41.5, 82.0)], color=SIG, lw=1.0)
ax.text(41.9, 81.0, "VOUT → 2:1 divider", fontsize=6.2, color=SIG)
ax.text(41.9, 79.2, "→ GPIO34 (Sheet 2)", fontsize=6.2, color=SIG)

box(ax, 2.5, 68.0, 15.0, 8.0, "J2 charger", "12 V 1 A · fused\ncharges J1 directly", fc=GREY, fs=7.8, subfs=6.2)
wire(ax, [(5.0, 68.0), (5.0, 66.6)], color=GNDC, lw=1.2)
gnd(ax, 5.0, 66.6, down=1.1)
ax.text(18.4, 72.0, "→ J1 terminals\n    (bypasses SW1)", fontsize=6.2, color="#666", va="center")

box(ax, 50.0, 56.0, 28.0, 28.0, "", fc="#FFFFFF", ec=NAVY, lw=1.5)
ax.text(64.0, 80.6, "BTS7960  ·  43 A", fontsize=9.6, fontweight="bold", color=NAVY, ha="center")
ax.text(64.0, 77.8, "H-bridge module", fontsize=7.0, color="#555", ha="center")

pin(ax, 50.0, 78.0, "B+", "left")
pin(ax, 50.0, 73.0, "B−", "left", stub=2.4)
pin(ax, 50.0, 66.0, "RPWM", "left", stub=2.4)
pin(ax, 50.0, 61.0, "LPWM", "left", stub=2.4)
pin(ax, 78.0, 78.0, "M+", "right", color=PWR)
pin(ax, 78.0, 72.0, "M−", "right")
pin_v(ax, 56.0, 56.0, "VCC 5V", "bottom")
pin_v(ax, 61.0, 56.0, "GND", "bottom")
pin_v(ax, 67.0, 56.0, "R_EN", "bottom", color=RED)
pin_v(ax, 72.0, 56.0, "L_EN", "bottom", color=RED)

gnd(ax, 47.6, 73.0, down=1.0)
wire(ax, [(47.6, 66.0), (44.0, 66.0)], color=SIG, lw=1.0)
tag(ax, 44.0, 66.0, "GPIO25", color=SIG, side="left")
wire(ax, [(47.6, 61.0), (44.0, 61.0)], color=SIG, lw=1.0)
tag(ax, 44.0, 61.0, "GPIO26", color=SIG, side="left")

box(ax, 86.0, 66.0, 12.0, 14.0, "Drill motor", "M1 · 12 V brushed\nwith gearbox", fc=ORANGE, fs=8.4, subfs=6.4)
wire(ax, [(79.5, 78.0), (86.0, 78.0)], color=PWR, lw=1.8)
wire(ax, [(79.5, 72.0), (86.0, 72.0)], color=NAVY, lw=1.8)
ax.text(82.8, 79.6, "M+", fontsize=6.4, color=PWR, ha="center")
ax.text(82.8, 70.4, "M−", fontsize=6.4, color=NAVY, ha="center")
box(ax, 84.0, 57.5, 15.0, 5.5, "C7 100 nF ∥ C8 10 nF", "TVS1 SMBJ24A · motor can → GND", fc=GREY, fs=6.4, subfs=5.9)

wire(ax, [(33.4, 88.0), (33.4, 40.0), (10.5, 40.0)], color=PWR, lw=1.6)
ax.text(34.4, 62.0, "+12 V to converters", fontsize=6.2, color=PWR, rotation=90, va="center", ha="center")

box(ax, 4.0, 24.0, 13.0, 10.0, "LM2596 #1", "12 → 5 V · 3 A\nset 5.00 V before use", fc=LIGHT, fs=8.0, subfs=6.0)
ax.text(11.7, 34.7, "IN", fontsize=6.4, color=NAVY, ha="left", va="bottom")
ax.text(11.7, 23.2, "OUT", fontsize=6.4, color=NAVY, ha="left", va="top")
wire(ax, [(10.5, 40.0), (10.5, 34.0)], color=PWR, lw=1.4)
wire(ax, [(10.5, 24.0), (10.5, 21.0)], color=PWR, lw=1.4)
wire(ax, [(6.0, 24.0), (6.0, 22.6)], color=GNDC, lw=1.1)
gnd(ax, 6.0, 22.6, down=1.0)

wire(ax, [(10.5, 21.0), (88.0, 21.0)], color=PWR, lw=1.8)
ax.text(48.0, 19.3, "+5 V RAIL  ·  driver logic, ESP32, buzzer, A3144 supply",
        fontsize=7.0, color=PWR, ha="center", fontweight="bold")

box(ax, 4.0, 7.5, 13.0, 10.0, "LM2596 #2", "5 → 3.3 V · 3 A\nsensor rail, low noise", fc=LIGHT, fs=8.0, subfs=6.0)
ax.text(11.7, 18.2, "IN", fontsize=6.4, color=NAVY, ha="left", va="bottom")
ax.text(11.7, 6.7, "OUT", fontsize=6.4, color=NAVY, ha="left", va="top")
wire(ax, [(10.5, 21.0), (10.5, 17.5)], color=PWR, lw=1.2)
dot(ax, 10.5, 21.0, color=PWR)
wire(ax, [(6.0, 7.5), (6.0, 6.1)], color=GNDC, lw=1.1)
gnd(ax, 6.0, 6.1, down=1.0)
wire(ax, [(10.5, 7.5), (10.5, 4.6), (88.0, 4.6)], color=V33, lw=1.8)
ax.text(50.0, 3.0, "+3.3 V SENSOR RAIL  ·  I²C modules, OLED, DS18B20 pull-ups, A3144 pull-ups",
        fontsize=7.0, color=V33, ha="center", fontweight="bold")

wire(ax, [(56.0, 21.0), (56.0, 54.6)], color=PWR, lw=1.4)
dot(ax, 56.0, 21.0, color=PWR)
wire(ax, [(61.0, 54.6), (61.0, 53.2)], color=GNDC, lw=1.1)
gnd(ax, 61.0, 53.2, down=1.0)

# safety chain
ax.text(80.0, 52.0, "HARDWARE SAFETY CHAIN", fontsize=7.4, color=RED, fontweight="bold")
ax.text(80.0, 50.0, "NC contacts: opens = driver disabled", fontsize=6.2, color=RED)
box(ax, 80.5, 38.5, 16.0, 6.0, "E-STOP", "NC mushroom", fc="#FCE4E4", ec=RED, fs=7.4, subfs=6.2)
box(ax, 80.5, 29.5, 16.0, 6.0, "LS1", "NC over-travel", fc="#FCE4E4", ec=RED, fs=7.4, subfs=6.2)
ax.text(88.5, 46.0, "+5 V", fontsize=6.6, color=PWR, ha="center")
wire(ax, [(88.5, 45.4), (88.5, 44.5)], color=PWR, lw=1.2)
wire(ax, [(88.5, 38.5), (88.5, 35.5)], color=PWR, lw=1.2)
wire(ax, [(88.5, 29.5), (88.5, 26.5), (75.0, 26.5), (75.0, 54.6)], color=PWR, lw=1.4)
dot(ax, 75.0, 46.0, color=PWR)
wire(ax, [(75.0, 46.0), (67.0, 46.0), (67.0, 54.6)], color=PWR, lw=1.4)
ax.text(80.5, 24.0, "R27 / R28  10 kΩ pull-down on each EN\nEN sense: R5 / R6 10 kΩ divider → GPIO35",
        fontsize=6.0, color="#666", va="top", linespacing=1.5)

ax.text(20.0, 52.0, "PROTECTION", fontsize=7.2, color=NAVY, fontweight="bold")
ax.text(20.0, 50.3, "F1 30 A blade fuse in the battery positive lead\nC1 470 µF / 25 V and C2 100 nF across B+ / B−\nD1 TVS across the motor terminals",
        fontsize=6.2, color="#333", va="top", linespacing=1.5)

ax.text(83.0, 92.5, "CONDUCTORS", fontsize=7.2, color=NAVY, fontweight="bold")
ax.text(83.0, 90.8, "battery → F1 → driver → motor : 12 AWG\n5 V / 3.3 V distribution : 18 AWG\nsignal wiring : 24 AWG, twisted",
        fontsize=6.2, color="#333", va="top", linespacing=1.5)

ax.plot([4, 8], [1.2, 1.2], color=PWR, lw=1.8)
ax.text(8.8, 1.2, "+12 V", fontsize=6.8, va="center")
ax.plot([17, 21], [1.2, 1.2], color=V33, lw=1.8)
ax.text(21.8, 1.2, "+3.3 V", fontsize=6.8, va="center")
ax.plot([31, 35], [1.2, 1.2], color=SIG, lw=1.4)
ax.text(35.8, 1.2, "signal", fontsize=6.8, va="center")
ax.plot([45, 49], [1.2, 1.2], color=GNDC, lw=1.4)
ax.text(49.8, 1.2, "ground", fontsize=6.8, va="center")
dot(ax, 61, 1.2, r=0.42)
ax.text(62.4, 1.2, "connection", fontsize=6.8, va="center")
ax.text(73, 1.2, "no dot where lines cross = not connected", fontsize=6.8, va="center", color="#666")

fig.savefig(os.path.join(OUT, "sch1_power.png"), dpi=170, facecolor="white")
plt.close(fig)
print("wrote sch1_power.png")


# =====================================================================
# SHEET 2 — controller and I/O
# =====================================================================
fig, ax = sheet()
ax.text(50, 97.6, "Sheet 2 — Controller and Input / Output",
        ha="center", va="center", fontsize=13.5, fontweight="bold", color=NAVY)
ax.text(50, 95.0, "ESP32-WROOM-32 (38-pin) · each peripheral sits at the height of its pin · GPIO34/35/39 are ADC1-only",
        ha="center", va="center", fontsize=8.0, color="#555")

box(ax, 36.0, 20.0, 28.0, 72.0, "", fc="#FFF9E8", ec=NAVY, lw=1.6)
ax.text(50.0, 88.4, "ESP32-WROOM-32", fontsize=10.4, fontweight="bold", color=NAVY, ha="center")
ax.text(50.0, 85.6, "38-pin DevKit · 3.3 V logic · Wi-Fi", fontsize=7.0, color="#555", ha="center")
ax.text(50.0, 68.0, "firmware blocks", fontsize=6.4, color="#8a7a4a", ha="center", style="italic")
ax.text(50.0, 65.6, "crank-rate PI loop · depth and rate estimate\nforce limit from I_MOTOR · safety state machine\nMQTT session upload", fontsize=6.2, color="#8a7a4a", ha="center",
        va="top", linespacing=1.5, style="italic")

wire(ax, [(50.0, 92.0), (50.0, 92.9)], color=PWR, lw=1.0)
ax.text(51.2, 92.75, "5V IN  ← from +5 V rail (Sheet 1)", fontsize=6.3, color=PWR, va="center")
wire(ax, [(50.0, 20.0), (50.0, 18.8)], color=GNDC, lw=1.0)
ax.text(51.2, 20.35, "GND", fontsize=6.4, color=NAVY, va="center")
gnd(ax, 50.0, 18.8, down=1.2)

left_pins = [
    (80.0, "GPIO21  SDA"), (75.0, "GPIO22  SCL"),
    (60.0, "GPIO16  DT"), (55.0, "GPIO17  SCK"),
    (44.0, "GPIO4   1-Wire"),
    (34.0, "GPIO32  BTN_MODE"), (30.0, "GPIO33  BTN_START"), (26.0, "GPIO13  BTN_STOP"),
]
for y, name in left_pins:
    pin(ax, 36.0, y, name, "left")

right_pins = [
    (82.0, "GPIO25  RPWM"), (76.0, "GPIO26  LPWM"),
    (62.0, "GPIO18  HALL_CRANK"), (57.0, "GPIO39  HALL_HOME"),
    (46.0, "GPIO23  BUZZER"), (41.0, "GPIO2   LED_OK"), (37.0, "GPIO5   LED_FAULT"),
    (28.0, "GPIO34  I_MOTOR"), (24.0, "GPIO35  SAFETY_OK"),
]
for y, name in right_pins:
    pin(ax, 64.0, y, name, "right")

# I2C cluster
box(ax, 2.0, 62.0, 28.0, 30.0, "", fc="#F3F8EC", ec=BUS, lw=1.3)
ax.text(3.6, 90.4, "I²C SENSOR CLUSTER", fontsize=7.6, color=BUS, fontweight="bold")
for y, t, s in [
    (84.0, "MPU6050", "0x68 · pad accelerometer"),
    (77.0, "VL53L0X", "0x29 · depth reference"),
    (70.0, "OLED 0.96 in", "0x3C · SSD1306"),
    (64.2, "MAX30102", "0x57 · pulse oximeter"),
]:
    box(ax, 4.0, y, 20.0, 5.5, t, s, fc=GREEN, fs=7.2, subfs=5.9)

wire(ax, [(26.0, 64.0), (26.0, 86.7)], color=SIG, lw=1.3)
wire(ax, [(28.2, 63.5), (28.2, 85.0)], color=SIG, lw=1.3)
for y in (86.7, 79.7, 72.7, 66.2):
    dot(ax, 26.0, y, color=SIG)
    wire(ax, [(24.0, y), (26.0, y)], color=SIG, lw=1.1)
for y in (85.0, 78.0, 71.0, 64.6):
    dot(ax, 28.2, y, color=SIG)
    wire(ax, [(24.0, y), (28.2, y)], color=SIG, lw=1.1)
dot(ax, 26.0, 80.0, color=SIG)
dot(ax, 28.2, 75.0, color=SIG)
wire(ax, [(26.0, 80.0), (36.0, 80.0)], color=SIG, lw=1.2)
wire(ax, [(28.2, 75.0), (36.0, 75.0)], color=SIG, lw=1.2)
tag(ax, 11.0, 62.75, "3V3", color=V33, side="right")
wire(ax, [(23.0, 62.0), (23.0, 60.8)], color=GNDC, lw=1.0)
gnd(ax, 23.0, 60.8, down=1.0)

# HX711
box(ax, 2.0, 49.0, 28.0, 12.0, "HX711", "24-bit · gain 128 · 80 SPS · VCC 3.3 V", fc=GREEN, fs=8.0, subfs=6.1)
wire(ax, [(30.0, 60.0), (36.0, 60.0)], color=SIG, lw=1.1)
wire(ax, [(30.0, 55.0), (36.0, 55.0)], color=SIG, lw=1.1)
ax.text(3.6, 50.3, "E+  E−  A+  A−  →  4 × 50 kg half-bridge cells (200 kg)", fontsize=6.2, color="#375623")
tag(ax, 4.2, 58.0, "3V3", color=V33, side="right")
wire(ax, [(27.0, 49.0), (27.0, 47.6)], color=GNDC, lw=1.0)
gnd(ax, 27.0, 47.6, down=1.0)

# DS18B20
box(ax, 2.0, 40.0, 28.0, 8.0, "DS18B20 × 2", "patient pad + motor body · 1-Wire", fc=GREEN, fs=8.0, subfs=6.1)
wire(ax, [(30.0, 44.0), (36.0, 44.0)], color=BUS, lw=1.1)
ax.text(3.6, 40.6, "R11 4.7 kΩ from DQ to +3.3 V", fontsize=6.2, color="#375623")
tag(ax, 4.2, 46.2, "3V3", color=V33, side="right")
wire(ax, [(27.0, 40.0), (27.0, 38.6)], color=GNDC, lw=1.0)
gnd(ax, 27.0, 38.6, down=1.0)

# buttons
box(ax, 2.0, 17.0, 28.0, 19.0, "Push buttons × 3", "to GND · internal pull-up\n100 nF across each switch", fc=GREEN, fs=8.0, subfs=6.1)
for y, lab in ((34.0, "MODE"), (30.0, "START"), (26.0, "STOP")):
    wire(ax, [(30.0, y), (36.0, y)], color=SIG, lw=1.1)
    ax.text(28.3, y - 1.5, lab, fontsize=5.6, color="#375623", ha="right", va="center")
tag(ax, 4.2, 33.0, "3V3", color=V33, side="right")
wire(ax, [(23.0, 17.0), (23.0, 15.7)], color=GNDC, lw=1.0)
gnd(ax, 23.0, 15.7, down=1.0)

# J3 harness
box(ax, 68.0, 72.0, 29.0, 16.0, "J3 → driver (Sheet 1)", "8-pin harness: 5V, GND, R_EN, L_EN,\nRPWM, LPWM, IS, spare", fc=LIGHT, fs=7.6, subfs=6.0)
wire(ax, [(64.0, 82.0), (68.0, 82.0)], color=SIG, lw=1.1)
wire(ax, [(64.0, 76.0), (68.0, 76.0)], color=SIG, lw=1.1)
ax.text(69.4, 74.2, "RPWM = speed · LPWM held low", fontsize=5.9, color="#666")

# halls
box(ax, 68.0, 51.0, 29.0, 16.0, "A3144 × 2", "open collector · 10 kΩ pull-up to 3V3\nsupply 5 V · 1 pulse per crank rev", fc=GREEN, fs=7.8, subfs=5.9)
wire(ax, [(64.0, 62.0), (68.0, 62.0)], color=SIG, lw=1.1)
wire(ax, [(64.0, 57.0), (68.0, 57.0)], color=SIG, lw=1.1)
tag(ax, 90.5, 64.5, "5V", color=PWR, side="right")
ax.text(69.4, 52.4, "magnet on crank disc + home mark", fontsize=5.9, color="#375623")

# buzzer + LEDs
box(ax, 68.0, 33.0, 29.0, 14.0, "Buzzer + status LEDs", "Q1 2N2222 · R7 1 kΩ base\nLEDs with 220 Ω each", fc=GREEN, fs=7.8, subfs=5.9)
wire(ax, [(64.0, 46.0), (68.0, 46.0)], color=SIG, lw=1.1)
wire(ax, [(64.0, 41.0), (68.0, 41.0)], color=SIG, lw=1.1)
wire(ax, [(64.0, 37.0), (68.0, 37.0)], color=SIG, lw=1.1)
tag(ax, 90.5, 44.5, "5V", color=PWR, side="right")

# ADC front ends
box(ax, 68.0, 18.0, 29.0, 13.0, "ACS758 divider · safety sense", "R3/R4 10 kΩ → 2:1 (1.25 V at 0 A, 20 mV/A)\nR5/R6 10 kΩ → EN chain 5 V → 2.5 V", fc=LIGHT, fs=7.4, subfs=5.9)
wire(ax, [(64.0, 28.0), (68.0, 28.0)], color=SIG, lw=1.1)
wire(ax, [(64.0, 24.0), (68.0, 24.0)], color=SIG, lw=1.1)

# notes
ax.text(2.0, 11.6, "I²C NOTES", fontsize=7.0, color=NAVY, fontweight="bold")
ax.text(2.0, 10.0, "Four modules × 4.7 kΩ in parallel = 1.2 kΩ, still valid. Remove two sets\nif the bus errors. These runs are short, so no buffer is needed.",
        fontsize=6.1, color="#333", va="top", linespacing=1.45)
ax.text(68.0, 11.6, "CONVERSION NOTE", fontsize=7.0, color=NAVY, fontweight="bold")
ax.text(68.0, 10.0, "The ESP32 ADC is non-linear near the rails: calibrate I_MOTOR and\nSAFETY_OK against a meter and apply a two-point fit. The 2:1 divider\nkeeps every ADC input below 2.5 V.",
        fontsize=6.1, color="#333", va="top", linespacing=1.45)

ax.plot([4, 8], [1.2, 1.2], color=SIG, lw=1.4)
ax.text(8.8, 1.2, "signal", fontsize=6.8, va="center")
ax.plot([17, 21], [1.2, 1.2], color=BUS, lw=1.4)
ax.text(21.8, 1.2, "1-Wire / bus", fontsize=6.8, va="center")
ax.plot([35, 39], [1.2, 1.2], color=GNDC, lw=1.4)
ax.text(39.8, 1.2, "ground", fontsize=6.8, va="center")
ax.add_patch(FancyBboxPatch((50, 0.4), 6.2, 1.6, boxstyle="round,pad=0.04,rounding_size=0.4",
                            facecolor="white", edgecolor=V33, linewidth=0.9))
ax.text(53.1, 1.2, "3V3", fontsize=6.0, color=V33, ha="center", va="center")
ax.text(57.4, 1.2, "= net tag, wire continues on the other sheet", fontsize=6.8, va="center", color="#666")

fig.savefig(os.path.join(OUT, "sch2_controller.png"), dpi=170, facecolor="white")
plt.close(fig)
print("wrote sch2_controller.png")
