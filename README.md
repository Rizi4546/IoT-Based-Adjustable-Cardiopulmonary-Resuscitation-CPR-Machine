<div align="center">

# IoT-Based Automated CPR Machine

**A mechatronic chest-compression device that holds a 100 min⁻¹ rhythm, watches force and current, and steps aside for ventilation.**

![PlatformIO](https://img.shields.io/badge/PlatformIO-espressif32%206.5.0-FF7F00?logo=platformio&logoColor=white)
![ESP32](https://img.shields.io/badge/MCU-ESP32--WROOM--32-E7352C?logo=espressif&logoColor=white)
![C++](https://img.shields.io/badge/C%2B%2B-14-00599C?logo=cplusplus&logoColor=white)
![Status](https://img.shields.io/badge/status-research%20prototype-8B5CF6)

</div>

![The CPR machine running a 30:2 cycle: crank-slider mechanism, live force trace and the ventilation pause](assets/cpr-cycle.gif)

> **Not a medical device.** This is a final-year engineering prototype. It has no regulatory approval, no clinical validation and no redundancy equivalent to a certified mechanical CPR system. Do not use it on a person.

Manual CPR quality decays within minutes even for trained rescuers: rate drifts, depth varies, recoil is incomplete. This project replaces the rescuer's arms with a crank-slider driven by a worm-gear drill motor, closes a rate loop on a hall sensor, and enforces force, current and stall limits in firmware. The rescuer is left free to ventilate — which is exactly what the 30:2 mode is built around.

---

## At a glance

| | |
|---|---|
| **Compression rate** | 100 min⁻¹, closed-loop (guideline band 100–120) |
| **Depth** | Set mechanically by the crank pin; 50 mm design target |
| **Modes** | Continuous · 30:2 (30 compressions, park, 5 s ventilation) |
| **Force limit** | > 650 N sustained 50 ms → latch fault |
| **Current limit** | > 22 A sustained 120 ms → latch fault |
| **Stall** | No crank pulse for 1.5 s while running → latch fault |
| **Controller** | ESP32-WROOM-32, Arduino core 2.0.14 |
| **Drive** | BTS7960 H-bridge, 20 kHz PWM, single direction |
| **Sensors** | 4 × 50 kg load cell + HX711, ACS758 current, 2 hall switches |
| **Power** | 12 V 7 Ah battery |
| **UI / telemetry** | SSD1306 OLED, buzzer, status LEDs, 10 Hz CSV over USB |

---

## How the loop works

One crank revolution is one compression, and one hall pulse. The PI controller updates **once per revolution**, using the measured revolution period as `dt` — the plant is slow, and that is the only rate information available. Between pulses the duty is slew-limited so the gearbox never sees a step input.

```mermaid
flowchart LR
    HALL["Hall sensor<br/>1 pulse / rev"] -->|"period → dt"| PI["PI rate controller<br/>velocity form"]
    PI --> SLEW["Duty slew limiter<br/>220 counts/s"]
    SLEW --> DRV["BTS7960<br/>20 kHz PWM"]
    DRV --> MOTOR["Worm-gear<br/>drill motor"]
    MOTOR --> CRANK["Crank-slider"]
    CRANK --> PAD["Sternal pad / chest"]
    CRANK -->|"1 pulse / rev"| HALL

    FORCE["Load cell + HX711"] --> FSM
    CURRENT["ACS758 current"] --> FSM
    CHAIN["Hardware safety chain"] --> FSM
    FSM["Safety state machine<br/>(latching)"] -->|"run enable"| SLEW
    FSM -->|"FAULT"| CUT["Drive = 0"]
```

The controller uses the **velocity (incremental) form**, so clamping the output at the duty ceiling cannot wind the integrator up. On start there is no rate to close a loop on, so it applies `DUTY_START`, then walks duty up in 40-count steps until the first pulse arrives (open-loop kick, capped at 580 counts — enough to break a cold gearbox free without tripping the 22 A limit).

---

## The 30:2 cycle

This is what the animation above shows, and where most of the design thinking went.

1. **30 compressions** are counted from crank pulses.
2. On the 30th the machine does **not** stop where it is. It keeps driving to the **home mark at top dead centre**, so the pad leaves the chest.
3. Drive is removed and the crank comes to rest.
4. The **5 s pause clock starts only after duty has reached zero**, so the rescuer always gets the full window with the chest released.
5. The cycle resumes by itself with a fresh count. STOP during the pause ends the run.

```mermaid
stateDiagram-v2
    [*] --> Boot
    Boot --> SelfTest
    SelfTest --> Idle: chain + load cell OK
    SelfTest --> Fault: chain open / bad load cell
    Idle --> Running: START
    Running --> Stopping: STOP
    Running --> Parking: 30th compression (30:2)
    Running --> Fault: force / current / stall / chain
    Parking --> Pause: home mark reached
    Parking --> Fault: no home in 2.5 s, stall, force, current
    Pause --> Running: 5 s at duty 0
    Pause --> Stopping: STOP
    Pause --> Fault: chain open
    Stopping --> Idle: duty = 0
    Fault --> Idle: cause gone + STOP held 2 s
```

**Honest caveat:** parking can deliver **one extra compression** (31 instead of 30), because the crank still has to travel from wherever the 30th stroke ended to top dead centre. Stopping immediately would leave the pad pressing on the chest — the worse error.

---

## Safety: two independent layers

The firmware is deliberately **not** the primary safety layer.

| Layer | Responsibility | Acts even if firmware hangs? |
|---|---|---|
| **Hardware chain** | E-stop and over-travel wired directly to `R_EN` / `L_EN` | ✅ Yes |
| **Firmware FSM** | Chain sense, over-force, over-current, stall, load-cell, home timeout | ❌ No |

The hardware chain cuts drive on its own. Firmware knows it happened, latches `FAULT`, stops the crank and refuses to re-enable until acknowledged.

**Clearing a fault is a two-handed act:** the cause must be gone *and* STOP held for 2 s. Releasing STOP aborts the acknowledgement. Over-force needs 50 ms of persistence and over-current 120 ms, so a single noisy sample cannot end a run.

> Never raise `FORCE_LIMIT_N` or `CURRENT_LIMIT_A` to make a test pass. The force limit is the only protection against excessive compression once the crank radius is fixed.

Fault feedback on the panel: state + fault name on the OLED, three short beeps every 2 s, and a dedicated red LED. Healthy states light the green LED instead.

---

## Hardware

<div align="center">
<img src="hardware/Side-Stand_CPR_Machine_CAD_Diagram.png" alt="Side-stand CAD diagram of the CPR machine" width="620">
</div>

- **Mechanism:** side-stand frame, worm-gear DC motor, crank-slider on a linear guide, 80 mm sternal pad.
- **Electronics:** ESP32, BTS7960, HX711 + load cell, ACS758 current sensor, two hall switches, OLED, buttons.
- **Design documents:** [master wiring diagram](hardware/CPR_Master_Wiring_Diagram.pdf) · [circuit wiring](hardware/CPR_Machine_Circuit_Wiring.pdf) · [bill of materials](hardware/Automated_CPR_Machine_BOM.xlsx) · [wiring checklist](docs/IoT_CPR_Machine_Wiring_Checklist.pdf)

### Pin map

| Function | GPIO | Notes |
|---|---|---|
| RPWM | 25 | LEDC, 20 kHz, 10-bit |
| LPWM | 26 | driven LOW — forward only |
| HALL_CRANK | 18 | falling-edge interrupt, 1 pulse/rev |
| HALL_HOME | 39 | falling-edge interrupt, top dead centre |
| HX711 DT / SCK | 16 / 17 | load cell |
| I_MOTOR | 34 | ADC1, ACS758 via 2:1 divider |
| SAFETY_OK | 35 | ADC1, chain sense via 2:1 divider |
| BTN_MODE / START / STOP | 32 / 33 / 13 | to GND, internal pull-up |
| BUZZER | 23 | via Q1 |
| LED_OK / LED_FAULT | 2 / 5 | |
| OLED SDA / SCL | 21 / 22 | SSD1306 at 0x3C |

GPIO34/35/39 are input-only and on **ADC1** — ADC2 stops working when Wi-Fi runs.

---

## Repository layout

```
.
├── firmware/            ESP32 controller (PlatformIO)
│   ├── include/         config.h, rate_pi.h, safety.h
│   ├── src/             main.cpp, safety.cpp
│   └── host_test/       PC-runnable FSM + PI tests
├── hardware/            CAD, wiring diagrams, BOM
├── figures/             proposal figures + README animation generator
├── docs/                proposal, circuit design, parts list, checklist
├── papers/              literature reviewed for the design
└── assets/              generated animations used by this README
```

---

## Build, flash, test

```bash
cd firmware
pio run -t upload
pio device monitor -b 115200
```

Dependencies: Adafruit SSD1306 + GFX, bogde/HX711. The validated build pins **espressif32 6.5.0** (Arduino core 2.0.14). `src/main.cpp` selects the LEDC API at compile time, so the same source builds on core 3.x too.

The safety machine and PI controller have no Arduino dependencies, so they run on a PC:

```bash
cd firmware
g++ -std=c++14 -Wall -Wextra -I include src/safety.cpp host_test/fsm_test.cpp -o fsm_test
./fsm_test
```

The host test covers boot-to-ready, start/stop, chain trip, force persistence, over-current, stall, load-cell fault, both fault-clearing paths, parking, park timeout, jams while parking, STOP during a pause, and PI convergence across plant gains and time constants. Run it after any change to `config.h` or `safety.cpp`.

---

## Calibration

With the mechanism uncoupled from anything:

1. **Current zero** — driver disabled, GPIO34 should read 1.25 V; trim `CURRENT_ZERO_V`.
2. **Current span** — known load (~5 A lamp); confirm 20 mV/A after the divider; adjust `CURRENT_V_PER_A`.
3. **Force** — 10 kg and 40 kg masses; `forceN` should read 98 N and 392 N; recompute `FORCE_N_PER_COUNT`.
4. **Chain threshold** — verify ~2.5 V healthy and 0 V tripped against `SAFETY_OK_THRESHOLD_V = 1.2 V`.
5. **Home mark** — at top dead centre with the pad fully clear, rotate the home magnet until the GPIO39 sensor just switches.

Then tune the rate loop on the bench, first free-running and then on a manikin. Expect ~38 % duty free-running and 85–95 % on a chest — that is physics, not a fault. Full procedure and tuning rules are in [`firmware/README.md`](firmware/README.md).

---

## Telemetry and the IoT layer

What the firmware actually does today: prints a 10 Hz CSV stream over USB serial.

```
# t_ms,state,rate_cpm,force_N,current_A,duty,chain,fault,comp,mode
```

What the wider project designs for — but the controller deliberately does **not** do yet:

- **Quality sensors:** MPU6050, VL53L0X, MAX30102 and DS18B20 sit on the I²C bus. They belong to a telemetry task, not the control loop; a slow or failed I²C transfer must never stall the rate loop. The MAX30102 pulse check is intended to inhibit compression.
- **Cloud:** Wi-Fi/MQTT, session database, and a Node-RED dashboard for supervisor review, built on the four-layer architecture in [`figures/fig2_arch.png`](figures/fig2_arch.png).

`telemetryStep()` is the single hook where that layer attaches.

---

## Status and known limitations

- Gains in `config.h` are **model-derived**, not tuned on hardware; treat 100 min⁻¹ settling as a starting point, not a result.
- 30:2 mode requires the home sensor. Without it the machine faults with `no home mark` after 2.5 s rather than pausing with the pad on the chest.
- Parking may add one extra compression (see above).
- No host test covers the ISR, HX711 driver or OLED path — those need a board.
- The stall timeout assumes ≥ 1 revolution per 1.5 s; a much slower neonatal rate would need it raised.
- IoT dashboard, MQTT and the quality-sensor layer are designed, not implemented in this firmware.
- **No license has been chosen for this repository yet.** Add one before reusing the code or design files.

## Documentation

- [Project proposal (PDF)](docs/IoT_Based_CPR_Machine_Proposal.pdf)
- [Circuit design](docs/IoT_CPR_Machine_Circuit_Design.pdf)
- [Parts list](docs/IoT_CPR_Machine_Parts_List_Drill_Motor.pdf)
- [System block diagram](figures/fig1_block.png) · [operational flowchart](figures/fig5_flow.png) · [expected 30:2 waveform](figures/fig6_waveform.png)
- [Firmware README — pin map, calibration, tuning](firmware/README.md)
- Literature reviewed (mechanical vs manual CPR, CPR feedback sensors, low-cost CPR devices) is indexed in [`papers/`](papers).

---

<div align="center">
<sub>The README animation is generated by <code>figures/make_readme_animation.py</code> — Pillow only, no dependencies beyond the figure toolchain.</sub>
</div>
