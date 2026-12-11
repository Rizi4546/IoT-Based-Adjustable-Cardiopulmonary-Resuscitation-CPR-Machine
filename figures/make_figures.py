"""Generate the figures used in the IoT-based CPR machine proposal."""
import os
import numpy as np
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import FancyBboxPatch, FancyArrowPatch, Polygon, Ellipse, Rectangle
from matplotlib.lines import Line2D

OUT = os.path.dirname(os.path.abspath(__file__))
plt.rcParams.update({
    "font.family": "DejaVu Sans",
    "font.size": 9,
    "axes.titlesize": 10,
})
NAVY = "#1F3864"
BLUE = "#2E75B6"
LIGHT = "#DEEAF6"
GREEN = "#E2EFDA"
ORANGE = "#FBE5D6"
GREY = "#F2F2F2"
RED = "#C00000"


def new_ax(w, h):
    fig, ax = plt.subplots(figsize=(w, h))
    ax.set_xlim(0, 100)
    ax.set_ylim(0, 100)
    ax.axis("off")
    return fig, ax


def box(ax, x, y, w, h, text, fc=LIGHT, ec=NAVY, fs=8.5, bold=False, rounded=1.2, tc=NAVY):
    p = FancyBboxPatch((x, y), w, h, boxstyle=f"round,pad=0.25,rounding_size={rounded}",
                       linewidth=1.1, edgecolor=ec, facecolor=fc, zorder=2)
    ax.add_patch(p)
    ax.text(x + w / 2, y + h / 2, text, ha="center", va="center", fontsize=fs,
            color=tc, zorder=3, fontweight="bold" if bold else "normal", linespacing=1.25)


def arrow(ax, x1, y1, x2, y2, style="-|>", color=BLUE, lw=1.2, ls="-", rad=0.0):
    a = FancyArrowPatch((x1, y1), (x2, y2), arrowstyle=style, mutation_scale=11,
                        linewidth=lw, color=color, linestyle=ls, zorder=1,
                        connectionstyle=f"arc3,rad={rad}")
    ax.add_patch(a)


def diamond(ax, cx, cy, w, h, text, fc=ORANGE, fs=8):
    pts = [(cx, cy + h / 2), (cx + w / 2, cy), (cx, cy - h / 2), (cx - w / 2, cy)]
    ax.add_patch(Polygon(pts, closed=True, facecolor=fc, edgecolor=NAVY, lw=1.1, zorder=2))
    ax.text(cx, cy, text, ha="center", va="center", fontsize=fs, color=NAVY, zorder=3, linespacing=1.15)


def save(fig, name, font_scale=1.0):
    if font_scale != 1.0:
        for t in fig.findobj(match=plt.Text):
            t.set_fontsize(t.get_fontsize() * font_scale)
    fig.savefig(os.path.join(OUT, name), dpi=220, bbox_inches="tight", facecolor="white")
    plt.close(fig)
    print("wrote", name)


# ---------------------------------------------------------------- Fig 1 block
fig, ax = new_ax(11, 7)
ax.text(50, 97, "IoT-Based Automated CPR Machine — System Block Diagram",
        ha="center", va="center", fontsize=12, fontweight="bold", color=NAVY)

# power column
box(ax, 2, 76, 17, 9, "12 V 7 Ah\nBattery", fc=ORANGE)
box(ax, 2, 62, 17, 8, "Fuse + E-stop", fc=ORANGE, fs=8.5)
box(ax, 2, 48, 17, 8, "Buck converters\n12→5 V, 3.3 V", fc=ORANGE, fs=7.8)

# controller
box(ax, 26, 58, 26, 20, "ESP32-WROOM-32\nController\n\nPI speed control\nspectral depth estimate\nsafety and MQTT",
    fc="#FFF2CC", fs=8.6)

# actuation column
box(ax, 58, 82, 17, 9, "BTS7960\nmotor driver", fc=LIGHT, fs=8.5)
box(ax, 58, 67, 17, 9, "Worm-gear DC\nmotor + encoder", fc=LIGHT, fs=8.2)
box(ax, 58, 52, 17, 9, "Crank-slider\n+ linear guide", fc=LIGHT, fs=8.5)
box(ax, 58, 37, 17, 9, "Sternal pad\n(80 mm PUCK)", fc=LIGHT, fs=8.5)
box(ax, 81, 37, 15, 9, "Patient\nchest", fc=GREY, fs=8.5)

# sensors
box(ax, 26, 44, 13, 8, "IMU\n(MPU6050)", fc=GREEN, fs=8.4)
box(ax, 26, 33, 13, 8, "ToF sensor\n(VL53L0X)", fc=GREEN, fs=8.4)
box(ax, 26, 22, 13, 8, "Load cell\n+ HX711", fc=GREEN, fs=8.4)
box(ax, 46, 33, 13, 8, "Temperature\n(DS18B20)", fc=GREEN, fs=8.4)
box(ax, 46, 22, 13, 8, "Pulse oximeter\n(MAX30102)", fc=GREEN, fs=8.0)

# UI and safety
box(ax, 2, 25, 17, 8, "OLED, buzzer,\nbuttons, LEDs", fc=LIGHT, fs=8)
box(ax, 2, 11, 17, 8, "Limit switches,\ncurrent sensor", fc=LIGHT, fs=8)

# cloud
box(ax, 81, 82, 15, 9, "Wi-Fi", fc="#E4DFEC", fs=8.5)
box(ax, 81, 67, 15, 9, "MQTT broker\n+ database", fc="#E4DFEC", fs=8)
box(ax, 81, 52, 15, 9, "Dashboard &\nsession review", fc="#E4DFEC", fs=8)

# power arrows
arrow(ax, 10.5, 76, 10.5, 70, color="#C55A11")
arrow(ax, 10.5, 62, 10.5, 56, color="#C55A11")
arrow(ax, 19, 84, 58, 87.5, color="#C55A11")           # battery -> driver
arrow(ax, 19, 52, 26, 64, color="#C55A11")             # 5 V -> controller
arrow(ax, 19, 50, 26, 26, color="#C55A11", ls="--")    # 5 V -> sensors
ax.text(22.6, 38, "5 V", fontsize=7, color="#C55A11", rotation=64)

# control and actuation chain
arrow(ax, 51, 76, 58, 86.5)
arrow(ax, 66.5, 82, 66.5, 76)
arrow(ax, 66.5, 67, 66.5, 61)
arrow(ax, 66.5, 52, 66.5, 46)
arrow(ax, 75, 41.5, 81, 41.5)

# sensors -> controller
arrow(ax, 32.5, 52, 32.5, 58, color="#548235")
arrow(ax, 39, 37, 43, 58, color="#548235")
arrow(ax, 39, 26, 45, 58, color="#548235")
arrow(ax, 52.5, 41, 50, 58, color="#548235")
arrow(ax, 52.5, 30, 48, 58, color="#548235")

# controller -> UI
arrow(ax, 26, 64, 19, 29)
arrow(ax, 26, 62, 19, 15)

# cloud (routed above the actuation column)
ax.plot([51, 55], [78, 94], color="#7030A0", lw=1.2, zorder=1)
ax.plot([55, 88.5], [94, 94], color="#7030A0", lw=1.2, zorder=1)
arrow(ax, 88.5, 94, 88.5, 91, color="#7030A0")
arrow(ax, 88.5, 82, 88.5, 76, color="#7030A0")
arrow(ax, 88.5, 67, 88.5, 61, color="#7030A0")

# legend
handles = [Rectangle((0, 0), 1, 1, fc=ORANGE, ec=NAVY),
           Rectangle((0, 0), 1, 1, fc="#FFF2CC", ec=NAVY),
           Rectangle((0, 0), 1, 1, fc=LIGHT, ec=NAVY),
           Rectangle((0, 0), 1, 1, fc=GREEN, ec=NAVY),
           Rectangle((0, 0), 1, 1, fc="#E4DFEC", ec=NAVY)]
ax.legend(handles, ["Power", "Processing", "Actuation / UI", "Sensing", "Cloud"],
          loc="lower right", ncol=5, fontsize=7.4, frameon=False,
          bbox_to_anchor=(1.0, -0.02))
save(fig, "fig1_block.png", 1.25)


# ---------------------------------------------------------------- Fig 2 layers
fig, ax = new_ax(9.5, 6.2)
ax.text(50, 96, "Four-Layer IoT Architecture", ha="center", va="center",
        fontsize=12, fontweight="bold", color=NAVY)
layers = [
    (75, "Application layer", "Node-RED dashboard · InfluxDB sessions · supervisor review · cloud relay", "#E4DFEC"),
    (57, "Network layer", "Wi-Fi · MQTT publish/subscribe · TLS · offline buffering", "#DDEBF7"),
    (39, "Edge layer", "Sampling · filtering · depth/rate estimation · quality score · safety logic", "#FFF2CC"),
    (21, "Sensing layer", "IMU · ToF · load cell · pulse oximeter · temperature · limit switches", "#E2EFDA"),
]
for y, title, detail, colour in layers:
    ax.add_patch(FancyBboxPatch((6, y), 88, 14, boxstyle="round,pad=0.3,rounding_size=1.5",
                                facecolor=colour, edgecolor=NAVY, lw=1.2))
    ax.text(9, y + 9.5, title, fontsize=10.5, fontweight="bold", color=NAVY, va="center")
    ax.text(9, y + 4.5, detail, fontsize=8.2, color="#333333", va="center")

for y0, y1 in [(35, 39), (53, 57), (71, 75)]:
    arrow(ax, 50, y0, 50, y1, color=NAVY, lw=1.4)
    arrow(ax, 54, y1, 54, y0, color=NAVY, lw=1.4, ls="--")
ax.set_ylim(14, 100)
save(fig, "fig2_arch.png", 1.2)


# ---------------------------------------------------------------- Fig 3 use case
fig, ax = new_ax(9.5, 7)
ax.text(50, 96, "Use-Case Diagram", ha="center", va="center", fontsize=12,
        fontweight="bold", color=NAVY)

# system boundary
ax.add_patch(FancyBboxPatch((25, 10), 50, 76, boxstyle="round,pad=0.4,rounding_size=1.5",
                            facecolor="white", edgecolor=GREY, lw=1.2, ls="--"))
ax.text(50, 88, "CPR Machine", ha="center", fontsize=9.5, color="#666666")

use_cases = [
    (50, 78, "Select mode and\nstart compression"),
    (50, 66, "Monitor depth, rate,\nforce and quality"),
    (50, 54, "Respond to\nalerts"),
    (50, 42, "Stop / emergency\nrelease"),
    (50, 30, "Review session\nhistory"),
    (50, 18, "Configure device\nand users"),
]
for x, y, t in use_cases:
    ax.add_patch(Ellipse((x, y), 34, 9.5, facecolor=LIGHT, edgecolor=NAVY, lw=1.0))
    ax.text(x, y, t, ha="center", va="center", fontsize=8.2, color=NAVY)

# actors
def actor(x, y, label):
    ax.add_patch(plt.Circle((x, y), 1.6, fill=False, lw=1.2))
    ax.plot([x, x], [y - 1.6, y - 9], color="black", lw=1.2)
    ax.plot([x - 3, x + 3], [y - 4.5, y - 4.5], color="black", lw=1.2)
    ax.plot([x, x - 2.5], [y - 9, y - 13], color="black", lw=1.2)
    ax.plot([x, x + 2.5], [y - 9, y - 13], color="black", lw=1.2)
    ax.text(x, y - 16.5, label, ha="center", va="center", fontsize=8.6,
            fontweight="bold", color=NAVY)

actor(9, 60, "Rescuer /\noperator")
actor(91, 70, "Remote\nsupervisor")
actor(91, 32, "Device\n(safety actor)")
actor(9, 20, "Administrator")

for y in [78, 66, 54, 42]:
    ax.plot([12, 33], [58, y], color="#888888", lw=0.9)
ax.plot([12, 33], [22, 18], color="#888888", lw=0.9)
for y in [66, 30]:
    ax.plot([88, 67], [70, y], color="#888888", lw=0.9)
for y in [54, 42]:
    ax.plot([88, 67], [32, y], color="#888888", lw=0.9, ls="--")
save(fig, "fig3_usecase.png", 1.2)


# ---------------------------------------------------------------- Fig 4 ER
fig, ax = new_ax(10, 6.8)
ax.text(50, 97, "Entity-Relationship Diagram of the Session Database",
        ha="center", va="center", fontsize=12, fontweight="bold", color=NAVY)

def entity(x, y, w, h, title, rows, fc=LIGHT):
    ax.add_patch(Rectangle((x, y), w, h, facecolor="white", edgecolor=NAVY, lw=1.2, zorder=2))
    ax.add_patch(Rectangle((x, y + h - 6), w, 6, facecolor=fc, edgecolor=NAVY, lw=1.2, zorder=3))
    ax.text(x + w / 2, y + h - 3, title, ha="center", va="center", fontsize=9,
            fontweight="bold", color=NAVY, zorder=4)
    for i, r in enumerate(rows):
        ax.text(x + 1.5, y + h - 9.5 - i * 4.2, r, fontsize=7.0, color="#333333", va="center", zorder=4)

entity(4, 60, 26, 29, "DEVICE",
       ["PK  device_id", "      model", "      firmware", "      calibration_date"])
entity(37, 58, 26, 34, "SESSION",
       ["PK  session_id", "FK  device_id", "FK  patient_id", "FK  operator_id", "      start_time", "      mode"])
entity(70, 60, 26, 29, "OPERATOR",
       ["PK  operator_id", "      role", "      training_level"])
entity(4, 22, 26, 27, "PATIENT (anonymous)",
       ["PK  patient_id", "      age_band", "      sex", "      chest_size"])
entity(37, 8, 26, 42, "COMPRESSION_CYCLE",
       ["PK  cycle_id", "FK  session_id", "      t_ms", "      depth_mm", "      rate_cpm", "      force_n", "      recoil_pct"])
entity(70, 22, 26, 27, "ALERT",
       ["PK  alert_id", "FK  session_id", "      type", "      severity", "      t_ms"])

def rel(x1, y1, x2, y2, l1, l2, rad=0.0):
    arrow(ax, x1, y1, x2, y2, color="#666666", lw=1.0, style="-", rad=rad)
    ax.text((x1 + x2) / 2, (y1 + y2) / 2 + 1.5, f"{l1}   {l2}", fontsize=7,
            color="#666666", ha="center")

rel(30, 74, 37, 74, "1", "N")
rel(63, 74, 70, 74, "N", "1")
rel(17, 60, 17, 49, "N", "1")
rel(63, 58, 50, 50, "1", "N")
rel(70, 35, 63, 38, "1", "N", rad=0.05)
ax.text(50, 2.5, "A session belongs to one anonymised patient and one operator and contains many compression cycles.\n"
                "No patient identifiers are stored; session data are retained for debriefing and quality audit.",
        ha="center", fontsize=7.6, color="#555555")
save(fig, "fig4_er.png", 1.3)


# ---------------------------------------------------------------- Fig 5 flow
fig, ax = new_ax(8.2, 11)
ax.text(50, 98, "Operational Flowchart", ha="center", va="center",
        fontsize=12, fontweight="bold", color=NAVY)

box(ax, 33, 88, 34, 5.5, "Power on", fc=GREY, fs=8.5, rounded=2.5)
box(ax, 33, 79, 34, 6, "Self-test: sensors, driver,\nbattery", fs=8.2)
diamond(ax, 50, 69, 34, 10, "Self-test\npassed?")
box(ax, 75, 66, 22, 6, "Fault state:\ndisplay + alarm", fc=ORANGE, fs=8)
box(ax, 33, 56, 34, 6, "Select mode\n(adult / child, continuous / 30:2)", fs=7.8)
box(ax, 33, 47, 34, 5.5, "Position device and\nfasten straps", fs=8)
diamond(ax, 50, 37, 34, 10, "Pulse\ndetected?")
box(ax, 75, 34, 22, 6, "Inhibit compression,\nalert operator", fc=ORANGE, fs=8)
box(ax, 31, 24, 38, 6, "Start motor: PI rate control,\nforce limit active", fs=8.2)
box(ax, 31, 14.5, 38, 6, "Estimate depth and rate,\nscore quality, publish", fs=8)
diamond(ax, 50, 6, 26, 8, "30:2 mode?", fs=7.6)
box(ax, 80, 3, 17, 6, "5 s ventilation\npause", fc=GREEN, fs=8)

arrow(ax, 50, 88, 50, 85)
arrow(ax, 50, 79, 50, 74)
arrow(ax, 50, 64, 50, 62)
arrow(ax, 67, 69, 75, 69, color=RED)
ax.text(69.5, 70.5, "No", fontsize=7.5, color=RED)
ax.text(51.5, 65.5, "Yes", fontsize=7.5, color="#548235")
arrow(ax, 50, 56, 50, 52.5)
arrow(ax, 50, 47, 50, 42)
arrow(ax, 50, 32, 50, 30)
arrow(ax, 67, 37, 75, 37, color=RED)
ax.text(69.5, 38.6, "Yes", fontsize=7.5, color=RED)
ax.text(51.5, 33.5, "No", fontsize=7.5, color="#548235")
arrow(ax, 50, 24, 50, 20.5)
arrow(ax, 50, 14.5, 50, 10)
arrow(ax, 63, 6, 80, 6, color="#548235")
ax.text(68, 7.5, "Yes", fontsize=7.5, color="#548235")
arrow(ax, 80, 9, 69, 20, color=BLUE, rad=0.18, ls="--")
# No branch loops back to the estimation block
ax.plot([37, 24], [6, 6], color="#548235", lw=1.2, zorder=1)
ax.plot([24, 24], [6, 17.5], color="#548235", lw=1.2, zorder=1)
arrow(ax, 24, 17.5, 31, 17.5, color="#548235")
ax.text(38.5, 7.5, "No: continue", fontsize=7.2, color="#548235")
save(fig, "fig5_flow.png", 1.2)


# ---------------------------------------------------------------- Fig 6 waveform
fig, ax = plt.subplots(figsize=(9, 4.6))
rate = 110.0
period = 60.0 / rate
t = np.linspace(0, 40, 8000)
depth = np.zeros_like(t)
force = np.zeros_like(t)
cycle = 30
cycle_dur = cycle * period
pause = 5.0
for i, ti in enumerate(t):
    tc = ti % (cycle_dur + pause)
    if tc < cycle_dur:
        ph = (tc % period) / period
        if ph < 0.5:
            s = np.sin(np.pi * ph / 0.5)
            depth[i] = 50 * s
            force[i] = 550 * s
ax.plot(t, depth, color=NAVY, lw=1.3, label="Compression depth (mm)")
ax.plot(t, force / 11.0, color="#C55A11", lw=1.1, alpha=0.85,
        label="Sternal force (N, scaled ÷11)")
ax.axhline(50, color=NAVY, ls=":", lw=0.9)
ax.text(0.5, 52, "target depth 50 mm", fontsize=7.5, color=NAVY)
ax.axhline(60, color=RED, ls="--", lw=0.8)
ax.text(0.5, 61.5, "upper guideline limit 60 mm", fontsize=7.5, color=RED)
ax.axvspan(cycle_dur, cycle_dur + pause, color="#E2EFDA", alpha=0.8)
ax.text(cycle_dur + pause / 2, 25, "ventilation\npause", ha="center", fontsize=7.5, color="#375623")
ax.set_xlim(0, 40)
ax.set_ylim(0, 66)
ax.set_xlabel("Time (s)")
ax.set_ylabel("Depth (mm) / scaled force")
ax.set_title("Expected compression profile in 30:2 mode at 110 min$^{-1}$ (design target)")
ax.grid(alpha=0.25, lw=0.6)
ax.legend(loc="upper right", fontsize=7.6, frameon=False)
fig.tight_layout()
save(fig, "fig6_waveform.png", 1.1)


# ---------------------------------------------------------------- Fig 7 gantt
tasks = [
    ("Literature review and requirements", 1, 2.5),
    ("Mechanical CAD and analysis", 2.5, 2.0),
    ("Procurement of components", 3, 2.0),
    ("Fabrication and assembly", 4.5, 2.5),
    ("Electronics integration", 5.5, 2.5),
    ("Firmware and control loops", 6.5, 3.0),
    ("Calibration and bench testing", 8, 2.0),
    ("IoT dashboard and database", 8.5, 2.5),
    ("Manikin validation", 10.5, 2.0),
    ("Analysis, report and demonstration", 12, 3.0),
]
fig, ax = plt.subplots(figsize=(9.6, 5.0))
colours = [BLUE, "#8FAADC", "#FFC000", "#C55A11", "#70AD47", "#548235", "#7030A0", "#2E75B6", "#C00000", NAVY]
for i, (name, start, dur) in enumerate(tasks):
    y = len(tasks) - 1 - i
    ax.barh(y, dur, left=start - 0.5, height=0.55, color=colours[i], alpha=0.9,
            edgecolor="white")
    ax.text(start - 0.4, y + 0.02, f" {dur:.1f} wk", va="center", fontsize=7.2, color="white")
ax.set_yticks(range(len(tasks)))
ax.set_yticklabels([t[0] for t in reversed(tasks)], fontsize=8.2)
ax.set_xticks(range(1, 15))
ax.set_xticklabels([f"W{k}" for k in range(1, 15)], fontsize=7.6)
ax.set_xlim(0.5, 14.5)
ax.set_xlabel("Project week (14-week semester)", fontsize=8.5)
ax.set_title("Gantt Chart of the Project Plan", fontsize=11, fontweight="bold", color=NAVY)
ax.grid(axis="x", alpha=0.3, lw=0.6)
ax.set_axisbelow(True)
milestones = [(2.5, "M1"), (4.5, "M2"), (7, "M3"), (9, "M4"),
              (10.5, "M5"), (12.5, "M6"), (14, "M7")]
for x, label in milestones:
    ax.axvline(x, color=RED, lw=0.8, ls=":", alpha=0.65, zorder=0)
    ax.text(x, len(tasks) - 0.25, label, ha="center", va="bottom", fontsize=7.2,
            color=RED, fontweight="bold")
ax.set_ylim(-0.6, len(tasks) + 0.1)
fig.tight_layout()
save(fig, "fig7_gantt.png", 1.35)


# ---------------------------------------------------------------- Fig 8 budget
labels = ["Actuation and\nmechanism", "Sensing", "Power", "Control and UI",
          "Enclosure and\npad", "PCB", "Consumables"]
values = [8400, 2500, 3000, 2000, 2200, 1200, 1000]
fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(9.6, 4.2), gridspec_kw={"width_ratios": [1.35, 1]})
colours = [NAVY, "#548235", "#C55A11", BLUE, "#7030A0", "#8FAADC", "#A6A6A6"]
bars = ax1.barh(range(len(labels)), values, color=colours, alpha=0.9, height=0.6)
ax1.set_yticks(range(len(labels)))
ax1.set_yticklabels(labels, fontsize=7.8)
for b, v in zip(bars, values):
    ax1.text(v + 120, b.get_y() + b.get_height() / 2, f"{v:,}", va="center", fontsize=7.4)
ax1.set_xlabel("Cost (BDT)", fontsize=8.2)
ax1.set_xlim(0, 10200)
ax1.set_title("Bill of materials by subsystem (BDT 20,300)", fontsize=9.2, color=NAVY)
ax1.grid(axis="x", alpha=0.25, lw=0.6)
ax1.set_axisbelow(True)

ax2.pie(values, labels=None, colors=colours, autopct="%1.0f%%", startangle=110,
        textprops={"fontsize": 7.4, "color": "white"}, wedgeprops={"edgecolor": "white", "lw": 1})
ax2.set_title("Share of total cost", fontsize=9.2, color=NAVY)
fig.suptitle("Estimated Project Cost Distribution", fontsize=11, fontweight="bold", color=NAVY, y=1.02)
fig.tight_layout()
save(fig, "fig8_budget.png", 1.35)
