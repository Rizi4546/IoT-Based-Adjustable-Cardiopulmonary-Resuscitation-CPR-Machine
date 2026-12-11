// Pin map, limits and tuning constants for the IoT-based automated CPR machine.
//
// Every value here matches Sheet 2 of the circuit design. This header is
// deliberately free of Arduino includes so that the control logic can be
// compiled and unit-tested on a normal PC (see host_test/).
#pragma once

#include <cstdint>

namespace cfg {

// ---------------------------------------------------------------- pin map
constexpr uint8_t PIN_SDA        = 21;
constexpr uint8_t PIN_SCL        = 22;
constexpr uint8_t PIN_ONEWIRE    = 4;   // reserved: DS18B20 probes
constexpr uint8_t PIN_HX_DT      = 16;
constexpr uint8_t PIN_HX_SCK     = 17;
constexpr uint8_t PIN_HALL_CRANK = 18;
constexpr uint8_t PIN_HALL_HOME  = 39;  // crank home mark, used to park for 30:2
constexpr uint8_t PIN_BTN_MODE   = 32;
constexpr uint8_t PIN_BTN_START  = 33;
constexpr uint8_t PIN_BTN_STOP   = 13;
constexpr uint8_t PIN_RPWM       = 25;
constexpr uint8_t PIN_LPWM       = 26;  // always driven LOW
constexpr uint8_t PIN_BUZZER     = 23;
constexpr uint8_t PIN_LED_OK     = 2;
constexpr uint8_t PIN_LED_FAULT  = 5;
constexpr uint8_t PIN_I_MOTOR    = 34;  // ADC1
constexpr uint8_t PIN_SAFETY_OK  = 35;  // ADC1

// ---------------------------------------------------------------- PWM
constexpr uint32_t PWM_FREQ_HZ    = 20000;
constexpr uint8_t  PWM_RES_BITS   = 10;
constexpr uint16_t PWM_MAX_COUNTS = (1u << PWM_RES_BITS) - 1;   // 1023

// Absolute ceiling - and it is NOT the current limit; the ACS758 trip is. It has
// to sit above the loaded operating point. At 550 N and r = 20 mm, 100 min^-1 is
// 11 N.m = 115 W of shaft power, so at 16 A the duty cannot physically be lower
// than ~80 %. Free-running on a bench the same rate needs only ~39 %, which is
// the trap: a 54 % ceiling looks fine unloaded and caps the crank near 65 min^-1
// on a chest. The ceiling is 98 %; the current trip protects the motor.
constexpr uint16_t DUTY_LIMIT      = 1000;
constexpr uint16_t DUTY_START      = 220;   // breakaway + feed-forward when a run starts
constexpr uint16_t KICK_STEP       = 40;    // open-loop boost if the crank has
// Breakaway needs ~11 N.m, about 19 A at standstill. 580 counts (7.1 V) reaches
// that and stays under the 22 A trip, so the ramp breaks the crank free instead
// of tripping the current limit first.
constexpr uint16_t KICK_MAX        = 580;   // not moved yet
constexpr uint32_t KICK_INTERVAL_MS = 250;
constexpr uint16_t DUTY_SLEW_PER_S = 220;   // counts per second

// ---------------------------------------------------------------- rate loop
constexpr float RATE_ADULT_CPM = 100.0f;
constexpr float RATE_MIN_VALID = 25.0f;    // below this a period is a glitch
constexpr float RATE_MAX_VALID = 150.0f;

// ---------------------------------------------------------------- 30:2
// 30 compressions, then 5 s of arrest for two ventilations. The crank parks at
// the home mark (top dead centre) before the pause so the pad is off the chest.
constexpr uint8_t  COMPRESSIONS_PER_CYCLE = 30;
constexpr uint32_t VENT_PAUSE_MS          = 5000;
constexpr uint32_t PARK_TIMEOUT_MS        = 2500;  // ~4 revs at 100 min^-1

// Starting values only, chosen so the loop is stable for a plant time constant
// of 0.2-1.5 s at one update per revolution; settle is about 15 s with ~10 %
// rate overshoot. Tune on the bench as described in README.md.
constexpr float PI_KP = 0.6f;              // counts per cpm of error
constexpr float PI_KI = 0.8f;              // counts per (cpm * second)

// ---------------------------------------------------------------- safety
constexpr float    FORCE_LIMIT_N        = 650.0f;
constexpr uint32_t FORCE_TRIP_MS        = 50;
constexpr float    CURRENT_LIMIT_A      = 22.0f;
constexpr uint32_t CURRENT_TRIP_MS      = 120;
constexpr uint32_t STALL_TIMEOUT_MS     = 1500;
constexpr float    SAFETY_OK_THRESHOLD_V = 1.2f;  // chain healthy is ~2.5 V
constexpr uint32_t SELFTEST_SETTLE_MS   = 300;
constexpr uint32_t FAULT_CLEAR_HOLD_MS  = 2000;

// ---------------------------------------------------------------- analogue
// analogReadMilliVolts() applies the eFuse calibration, so only the divider
// and sensor gains appear here. 1.25 V at 0 A, 40 mV/A divided by two.
constexpr float CURRENT_ZERO_V  = 1.25f;
constexpr float CURRENT_V_PER_A = 0.020f;

// Load cell: 4 x 50 kg half-bridge, 1.0 mV/V, 3.3 V excitation, gain 128.
// 200 kg (1961 N) spans ~25 % of the +-13.2 mV input range, i.e. about
// 2.1e6 counts, giving roughly 1.07e3 counts per newton.
// Replace with the value measured during calibration.
constexpr float FORCE_N_PER_COUNT = 0.00093f;

// ---------------------------------------------------------------- timing
constexpr uint32_t BUTTON_DEBOUNCE_MS = 30;
constexpr uint32_t UI_PERIOD_MS       = 200;
constexpr uint32_t TELEMETRY_PERIOD_MS = 100;
constexpr uint32_t PULSE_LOSS_MS      = 1000;  // display rate falls to zero

}  // namespace cfg
