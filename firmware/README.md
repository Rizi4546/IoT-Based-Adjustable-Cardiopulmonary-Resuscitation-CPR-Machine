# CPR machine controller firmware

ESP32 firmware for the automated CPR machine: it drives the BTS7960 through the
single PWM channel, closes the crank-rate loop on the hall sensor, and enforces
the force and current limits inside a latching safety state machine.

The pin map, sensor scaling and limits are taken from the circuit design
(Sheet 1 and Sheet 2) and the harness checklist. If you change a wire, change it
in all three documents.

---

## What this firmware does

| Area | Behaviour |
|---|---|
| Rate control | PI loop, one update per crank revolution, using the measured revolution period as `dt` |
| Start-up | Applies `DUTY_START`, then raises duty in 40-count steps until the first pulse arrives (open-loop kick) |
| Output stage | Slew-limited to 220 counts/s so the drill never sees a step input |
| Safety chain | Monitors GPIO35; a trip latches `FAULT` immediately (the hardware has already cut drive) |
| Over-force | > 650 N for 50 ms → latch |
| Over-current | > 22 A for 120 ms → latch |
| Stall | No crank pulse for 1.5 s while running → latch |
| Load cell | Saturated or absent reading at self-test → latch |
| Clearing a fault | Cause gone **and** STOP held for 2 s; releasing STOP aborts the acknowledgement |
| 30:2 mode | 30 compressions, park the crank at the home mark, 5 s ventilation pause, repeat |
| HMI | OLED status, three-beep fault pattern, one status LED per state |

## What it deliberately does **not** do

- **No I²C quality sensors.** MPU6050, VL53L0X, MAX30102 and the two DS18B20
  probes are untouched. They belong to the telemetry layer: the MAX30102 pulse
  check must eventually inhibit compression, and the 24-bit depth estimate from
  the IMU is not needed to hold a rate. Read them from a second task so a slow
  or failed I²C transfer can never stall the control loop.
- **No Wi-Fi / MQTT.** The IoT layer is a separate concern; `telemetryStep()`
  is the hook — it currently prints CSV to USB serial.
- **No battery monitoring.** The circuit has no divider on the battery. If you
  want it, add 100 kΩ / 10 kΩ to a spare ADC1 pin and read it in
  `readSensors()`. Do not use an ADC2 pin.

---

## Build and flash

```bash
cd firmware
pio run -t upload
pio device monitor -b 115200
```

`platformio.ini` pins **espressif32 6.5.0** (Arduino core 2.0.14) as the
validated build. `src/main.cpp` selects the LEDC API at compile time, so the
same source also builds on core 3.x, where `ledcAttach(pin, freq, res)` replaces
`ledcSetup()` + `ledcAttachPin()` and `ledcWrite(pin, duty)` replaces
`ledcWrite(channel, duty)`.

Dependencies: Adafruit SSD1306 + GFX, and bogde/HX711.

## Host test

The safety machine and the PI controller have no Arduino dependencies, so they
build and run on a PC:

```bash
cd firmware
g++ -std=c++14 -Wall -Wextra -I include src/safety.cpp host_test/fsm_test.cpp -o fsm_test
./fsm_test
```

It covers boot-to-ready, start/stop, chain trip, force persistence, over-current,
stall timeout, load-cell fault, both fault-clearing paths, and PI convergence
over a range of plant gains and time constants. Run it after any change to
`config.h` or `safety.cpp`.

---

## Pin map

| Function | GPIO | Notes |
|---|---|---|
| RPWM | 25 | LEDC channel 0, 20 kHz, 10-bit |
| LPWM | 26 | driven LOW, forward only |
| HALL_CRANK | 18 | falling-edge interrupt, 1 pulse/rev |
| HALL_HOME | 39 | falling-edge interrupt, 1 pulse/rev at top dead centre |
| HX711 DT / SCK | 16 / 17 | |
| I_MOTOR | 34 | ADC1, ACS758 through 2:1 divider |
| SAFETY_OK | 35 | ADC1, EN chain through 2:1 divider |
| BTN_MODE / START / STOP | 32 / 33 / 13 | to GND, internal pull-up |
| BUZZER | 23 | via Q1 |
| LED_OK / LED_FAULT | 2 / 5 | |

GPIO34/35/39 are input-only and on ADC1 — ADC2 stops working when Wi-Fi runs.

---

## Calibration

Do these in order, with the mechanism uncoupled from anything.

1. **Current zero.** With the driver disabled, read GPIO34. It should be 1.25 V.
   If not, trim `CURRENT_ZERO_V` to the measured value.
2. **Current span.** Apply a known load (a 12 V lamp drawing ~5 A is enough) and
   confirm 20 mV per amp after the divider. Adjust `CURRENT_V_PER_A`.
3. **Force.** Put known masses on the pad: 10 kg and 40 kg. `forceN` should read
   98 N and 392 N. `FORCE_N_PER_COUNT = 9.81 × 40 / (raw40 − raw10) × 10`.
   The default is derived from the datasheet and is **not** a calibration.
4. **Chain threshold.** `SAFETY_OK_THRESHOLD_V` is 1.2 V; healthy is ~2.5 V and
   tripped is 0 V, so the exact value is not critical — verify both states.
5. **Home mark.** Turn the crank to top dead centre — the pad fully clear of the
   chest — and rotate the home magnet until the A3144 on GPIO39 just switches.
   The 30:2 pause is only safe if this phase is right: set the mark anywhere
   else and the machine will park with the pad still on the chest.

## Tuning the rate loop

The gains in `config.h` come from a first-order model of the drill (0.2–1.5 s
time constant, one update per revolution). They are a starting point, not a
result.

1. Raise the machine on blocks so the crank turns free.
2. Start a run and log `rate_cpm` at 10 Hz. It should reach 100 ± 3 min⁻¹ in
   roughly 15 s with about 10 % overshoot.

   Expect the duty to sit near **38 % free-running and 85–95 % on a chest**.
   That is not a fault: 115 W of shaft power at 16 A cannot be delivered below
   ~80 % duty, whatever the bench tells you. `DUTY_LIMIT` is 98 % for this
   reason; if the PI pins at the ceiling on a real chest, the crank pin is
   asking for more torque than the motor has, not for a higher limit.
3. **Sluggish, no overshoot** → raise `PI_KI` by 50 %.
4. **Oscillates or hunts** → halve `PI_KI`, then reduce `PI_KP`.
5. **Never starts turning** → raise `DUTY_START` and `KICK_MAX`; a cold gearbox
   needs more breakaway duty.
6. Repeat on the manikin, where the chest load is real and the settling time
   will be longer.

The CSV header is printed at boot:
`# t_ms,state,rate_cpm,force_N,current_A,duty,chain,fault,comp,mode`

---

## 30:2 mode

MODE selects `30:2` (the default) or `CONT`. In 30:2 the machine counts
compressions from the crank pulses; after the 30th it keeps driving until GPIO39
sees the home mark, then removes drive and waits 5 s before resuming.

The pause clock starts only once the duty has reached zero, so the rescuer always
gets the full 5 s with the chest released — not 5 s minus the spin-down. STOP
during a pause ends the run; otherwise the pause resumes itself.

Check it on the bench: run one cycle and watch the crank settle at top dead
centre, then confirm the pad is clear of the manikin for the whole pause.

---

## Safety

The firmware is **not** the safety layer. `R_EN`/`L_EN` are driven from the
hardware chain, so the motor stops even if this code hangs, crashes or is
reflashed mid-run. Everything here is a second line of defence:

- Never raise `FORCE_LIMIT_N` or `CURRENT_LIMIT_A` to make a test pass.
- The force limit is the only protection against excessive compression once the
  crank radius is fixed — if it trips repeatedly, the crank pin is too long for
  this motor, not the limit too low.
- `DUTY_LIMIT` is an absolute ceiling; the PI cannot exceed it.

## Known limitations

- Gains are model-derived, not tuned on hardware.
- The park revolution can deliver **one extra compression** (31 instead of 30):
  the crank still has to travel from wherever the 30th stroke ended to top dead
  centre. Stopping immediately would leave the pad on the chest, which is the
  worse error.
- 30:2 mode needs the home sensor. Without it the machine faults with
  `no home mark` after 2.5 s of parking rather than pausing with the pad down.
- No test covers the ISR, the HX711 driver or the OLED path — those need a board.
- The stall timeout assumes the crank makes at least one revolution in 1.5 s; a
  much slower neonatal rate would need this raised.
