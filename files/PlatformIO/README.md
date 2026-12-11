# CPR machine firmware (ESP32, PlatformIO)

Matches the wiring PDF (`CPR_Machine_Circuit_Wiring.pdf`) pin for pin. Pins and limits are in `include/config.h`.

## Build
1. Install PlatformIO (VS Code extension or `pip install platformio`).
2. Edit `include/config.h`: Wi-Fi, MQTT host, and anything you changed in the wiring.
3. Flash with the machine's SW1 OFF (USB powers the ESP32 alone): `pio run -t upload`, then `pio device monitor`.
   `platformio.ini` pins Arduino-ESP32 core 2.0.x on purpose. The LEDC and watchdog calls use the 2.x API.

## Test the maths on a PC (no hardware)
`cd test && g++ -O2 -I../include host_dsp_test.cpp -o t && ./t`

## First power-up, in this order
1. Serial commands only work in READY: `status`, `zero` (re-zero the current sensor with K1 open),
   `tare` (empty pad), `cal <newtons>` (put a known load on the pad, e.g. `cal 98.1` for 10 kg).
2. Check the OLED self-test. Fix whatever it names before going on.
3. Safety chain with F1 removed: START closes K1 (click). E-stop, cover switch, LS_OT must each drop it.
4. First motor run: 10 A fuse for F1, crank disc unloaded. Tune `FF_DUTY_PER_RPM`, `KP`, `KI` in config.h
   until the rate settles at 110 rpm without overshoot.
5. Set `IMU_AXIS` / `IMU_SIGN` so depth reads positive and sensible, and `TOF_SCALE` against a ruler.

## Buttons
START/STOP (GPIO5) · MODE (GPIO0): adult, adult 30:2, child, child 30:2, training · ACK (GPIO12): clears a fault once its cause is gone.

## MQTT topics (`cpr/<DEVICE_ID>/...`)
`telemetry` 5 Hz while running (1 Hz idle), `event`, `summary` (end of session), `status` (retained online/offline).

## Known limits
- Not run on hardware. The depth maths is tested on simulated data only; everything else was syntax-checked only.
- "recoil_pct" measures whether the pad returns to its rest level. The machine always retracts mechanically, so this
  cannot see the chest failing to recoil. Treat it as a mechanical-health check.
- Offline buffering is in RAM (about 300 samples), not flash. A reboot loses it.
- The pulse check (MAX30102) is advisory: it asks for a second START press and never blocks compressions.
- Training mode lowers the force limits to 300 / 350 N.
