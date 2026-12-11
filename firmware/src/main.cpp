// ESP32 firmware for the IoT-based automated CPR machine.
//
// Scope: drive the harness. It closes the crank-rate loop, enforces the force
// and current limits, and runs the safety state machine, including the 30:2
// compression/ventilation mode. The I2C quality sensors (MPU6050, VL53L0X,
// MAX30102) and the DS18B20 probes are deliberately not touched here - they
// belong to the telemetry layer, which reads the same bus and must not perturb
// the control loop. See README.md.
//
// Control timeline: one PI update per crank revolution, using the measured
// revolution period as dt. Between revolutions the duty slews smoothly.

#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Arduino.h>
#include <HX711.h>
#include <Wire.h>
#include <esp_arduino_version.h>

#include <stdarg.h>

#include "config.h"
#include "rate_pi.h"
#include "safety.h"

using namespace cfg;

namespace {

// ---------------------------------------------------------------- objects
Adafruit_SSD1306 oled(128, 64, &Wire, -1);
bool    oledOk = false;
HX711   scale;
RatePI  pi(PI_KP, PI_KI);
SafetyMachine sm;

// ---------------------------------------------------------------- hall inputs
volatile uint32_t g_pulseSeq    = 0;
volatile uint32_t g_periodUs    = 0;
volatile bool     g_periodValid = false;
volatile uint32_t g_lastPulseUs = 0;
volatile uint32_t g_homeSeq     = 0;

// Longest revolution that still counts as a revolution (2.5 s = 24 min^-1);
// anything longer means the crank has just started from rest.
constexpr uint32_t MAX_PERIOD_US = 2500000UL;

void IRAM_ATTR onCrankPulse() {
  const uint32_t now = micros();
  const uint32_t dt  = now - g_lastPulseUs;

  if (g_lastPulseUs != 0 && dt > 20000UL && dt < MAX_PERIOD_US) {
    g_periodUs    = dt;
    g_periodValid = true;
  } else {
    g_periodValid = false;  // first pulse after a stop, or contact bounce
  }

  g_lastPulseUs = now;
  g_pulseSeq++;
}

// The home mark sits at top dead centre. One pulse per revolution; it is used
// only to park the crank before a 30:2 ventilation pause.
void IRAM_ATTR onHomeMark() { g_homeSeq++; }

// ---------------------------------------------------------------- buttons
struct Button {
  uint8_t  pin;
  bool     level;      // debounced: true = pressed
  bool     lastRaw;
  uint32_t tRaw;       // when the raw level last changed
  uint32_t tPress;     // when the press was accepted
  bool     event;      // press edge, cleared by the consumer
};

Button bMode  = {PIN_BTN_MODE,  false, false, 0, 0, false};
Button bStart = {PIN_BTN_START, false, false, 0, 0, false};
Button bStop  = {PIN_BTN_STOP,  false, false, 0, 0, false};

void buttonBegin(Button& b) {
  pinMode(b.pin, INPUT_PULLUP);
  b.level   = false;
  b.lastRaw = false;
  b.tRaw    = millis();
  b.tPress  = 0;
  b.event   = false;
}

void buttonUpdate(Button& b, uint32_t now) {
  const bool raw = (digitalRead(b.pin) == LOW);

  if (raw != b.lastRaw) {  // trailing-edge debounce
    b.lastRaw = raw;
    b.tRaw    = now;
  }
  if (b.level != raw && (now - b.tRaw) >= BUTTON_DEBOUNCE_MS) {
    b.level = raw;
    if (raw) {
      b.event  = true;
      b.tPress = now;
    }
  }
}

// ---------------------------------------------------------------- state
uint32_t s_seqSeen     = 0;
uint32_t s_homeSeqSeen = 0;
uint32_t s_lastPulseMs = 0;
uint32_t s_lastOutMs   = 0;
uint32_t s_lastUiMs    = 0;
uint32_t s_lastTelMs   = 0;

uint16_t s_duty       = 0;
uint16_t s_dutyTarget = 0;
float    s_rate       = 0.0f;
float    s_forceN     = 0.0f;
float    s_currentA   = 0.0f;
float    s_setpoint   = RATE_ADULT_CPM;

long  s_raw        = 0;
long  s_tare       = 0;
bool  s_loadCellOk = false;
bool  s_chainOk    = false;

bool     s_kick      = false;
uint32_t s_kickMs    = 0;
Mode     s_mode      = Mode::Ratio30_2;  // 30:2 is the adult default
State    s_prevState = State::Boot;

// ---------------------------------------------------------------- motor out
// Core 2.x uses ledcSetup()/ledcAttachPin()/ledcWrite(channel, ...).
// Core 3.x removed those and uses ledcAttach(pin, ...)/ledcWrite(pin, ...).
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
#define LEDC_PIN_API 1
#else
#define LEDC_PIN_API 0
#endif

void motorBegin() {
#if LEDC_PIN_API
  ledcAttach(PIN_RPWM, PWM_FREQ_HZ, PWM_RES_BITS);
  ledcWrite(PIN_RPWM, 0);
#else
  ledcSetup(0, PWM_FREQ_HZ, PWM_RES_BITS);
  ledcAttachPin(PIN_RPWM, 0);
  ledcWrite(0, 0);
#endif

  pinMode(PIN_LPWM, OUTPUT);
  digitalWrite(PIN_LPWM, LOW);  // forward only: never drive both sides
}

void motorWrite(uint16_t duty) {
  const uint16_t d = duty > PWM_MAX_COUNTS ? PWM_MAX_COUNTS : duty;
#if LEDC_PIN_API
  ledcWrite(PIN_RPWM, d);
#else
  ledcWrite(0, d);
#endif
}

// ---------------------------------------------------------------- sensors
void readSensors() {
  if (scale.is_ready()) {
    const long raw = scale.read();
    const bool saturated = (raw == 0L) || (raw >= 8388607L) || (raw <= -8388608L);
    s_loadCellOk = !saturated;
    if (!saturated) s_raw = raw;
  }

  s_forceN = (s_raw - s_tare) * FORCE_N_PER_COUNT;

  // ACS758 through a 2:1 divider: 1.25 V at 0 A, 20 mV per amp.
  const float v = analogReadMilliVolts(PIN_I_MOTOR) / 1000.0f;
  s_currentA = (v - CURRENT_ZERO_V) / CURRENT_V_PER_A;
  if (s_currentA < 0.0f) s_currentA = 0.0f;

  // Safety chain sense: ~2.5 V healthy, 0 V when the loop is open.
  s_chainOk = analogReadMilliVolts(PIN_SAFETY_OK) >
              static_cast<int>(SAFETY_OK_THRESHOLD_V * 1000.0f);
}

long readTare(uint8_t samples) {
  long sum = 0;
  uint8_t got = 0;
  const uint32_t t0 = millis();
  while (got < samples && (millis() - t0) < 600) {
    if (scale.is_ready()) {
      sum += scale.read();
      got++;
    } else {
      delay(2);
    }
  }
  return got ? (sum / got) : 0;
}

// ---------------------------------------------------------------- control
void controlStep(uint32_t now, bool newPulse) {
  if (!newPulse) return;

  // A pulse proves the mechanism is turning, so the open-loop kick is over
  // even if this particular period is unusable.
  s_kick = false;

  if (!g_periodValid) return;

  const float dt = static_cast<float>(g_periodUs) / 1e6f;
  if (dt < 0.30f || dt > 2.50f) return;  // outside 24-200 min^-1

  const float rate = 60.0f / dt;  // rev/min
  if (rate > RATE_MAX_VALID) return;
  s_rate = rate;

  s_dutyTarget = static_cast<uint16_t>(pi.update(s_setpoint, rate, dt, DUTY_LIMIT));
  (void)now;
}

void kickStep(uint32_t now) {
  // Until the crank turns there is no rate to close a loop on: walk the duty up
  // in steps until the first pulse arrives or the kick ceiling is reached.
  if (!s_kick) return;
  if ((now - s_kickMs) < KICK_INTERVAL_MS) return;

  s_kickMs = now;
  uint16_t next = s_dutyTarget + KICK_STEP;
  if (next > KICK_MAX) next = KICK_MAX;
  s_dutyTarget = next;
  pi.reset(static_cast<float>(next));
}

void outputStep(uint32_t now) {
  const uint32_t elapsed = now - s_lastOutMs;
  s_lastOutMs = now;

  if (sm.state() == State::Fault) {
    // A fault cuts instantly; there is no controlled ramp out of a fault.
    s_duty = 0;
    s_dutyTarget = 0;
    motorWrite(0);
    return;
  }

  const uint16_t target = sm.motorEnabled() ? s_dutyTarget : 0;

  int32_t step = static_cast<int32_t>(DUTY_SLEW_PER_S) *
                 static_cast<int32_t>(elapsed) / 1000;
  if (step < 1) step = 1;

  if (s_duty < target) {
    const int32_t next = static_cast<int32_t>(s_duty) + step;
    s_duty = static_cast<uint16_t>(next > target ? target : next);
  } else if (s_duty > target) {
    const int32_t next = static_cast<int32_t>(s_duty) - step;
    s_duty = next < 0 ? 0 : static_cast<uint16_t>(next);
  }

  motorWrite(s_duty);
}

// ---------------------------------------------------------------- UI
void buzzerStep(uint32_t now) {
  if (sm.state() != State::Fault) {
    digitalWrite(PIN_BUZZER, LOW);
    return;
  }
  // Three short beeps every two seconds, derived from the clock so nothing blocks.
  const uint32_t p = now % 2000UL;
  const bool on = (p < 80UL) || (p >= 200UL && p < 280UL) || (p >= 400UL && p < 480UL);
  digitalWrite(PIN_BUZZER, on ? HIGH : LOW);
}

// Draw one line with an explicit font scale. The default 6x8 font is doubled
// (textSize 2 -> 12x16 px) so the screen is readable on the 0.96" panel.
void oledText(uint8_t size, int y, const char* fmt, ...) {
  if (!oledOk) return;
  char buf[32];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  oled.setTextSize(size);
  oled.setCursor(0, y);
  oled.print(buf);
}

// Short labels that fit a 10-character line at textSize 2 (128 px / 12 px).
const char* stateShort(State s) {
  switch (s) {
    case State::Boot:     return "BOOT";
    case State::SelfTest: return "TEST";
    case State::Idle:     return "READY";
    case State::Running:  return "RUN";
    case State::Parking:  return "PARK";
    case State::Pause:    return "PAUSE";
    case State::Stopping: return "STOP";
    case State::Fault:    return "FAULT";
  }
  return "?";
}

const char* faultShort(Fault f) {
  switch (f) {
    case Fault::None:        return "NONE";
    case Fault::Chain:       return "CHAIN";
    case Fault::OverForce:   return "FORCE";
    case Fault::OverCurrent: return "CURRENT";
    case Fault::Stall:       return "STALL";
    case Fault::LoadCell:    return "LOADCELL";
    case Fault::Home:        return "NO HOME";
  }
  return "?";
}

void uiStep(uint32_t now) {
  digitalWrite(PIN_LED_OK, (sm.state() != State::Fault) ? HIGH : LOW);
  digitalWrite(PIN_LED_FAULT, (sm.state() == State::Fault) ? HIGH : LOW);

  if (!oledOk) return;

  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);

  if (sm.state() == State::Fault) {
    oledText(2, 0, "FAULT");
    oledText(2, 16, "%s", faultShort(sm.fault()));
    oledText(2, 32, "HOLD STOP");
    oledText(1, 52, "2s reset / E-stop");
    oled.display();
    return;
  }

  // Four double-height rows at y = 0, 16, 32, 48 fill the 64 px panel.
  oledText(2, 0, "%s %s", stateShort(sm.state()),
           SafetyMachine::modeName(s_mode));
  oledText(2, 16, "RATE %3.0f", s_rate);

  if (sm.state() == State::Pause) {
    const uint32_t rem = sm.pauseRemainingMs(now);
    if (rem > 0) {
      oledText(2, 32, "VENT %us", static_cast<unsigned>((rem + 999) / 1000));
    } else {
      oledText(2, 32, "VENT");
    }
  } else if (s_mode == Mode::Ratio30_2 && sm.state() != State::Idle &&
             sm.state() != State::Stopping) {
    oledText(2, 32, "COMP %2u/%u", static_cast<unsigned>(sm.compressions()),
             static_cast<unsigned>(COMPRESSIONS_PER_CYCLE));
  } else {
    oledText(2, 32, "COMP %3u", static_cast<unsigned>(sm.compressions()));
  }

  oledText(2, 48, "%3.0fN %3.1fA", s_forceN, s_currentA);
  oled.display();
}

void telemetryStep(uint32_t now) {
  Serial.printf("%lu,%s,%.1f,%.1f,%.1f,%u,%d,%s,%u,%s\n",
                static_cast<unsigned long>(now),
                SafetyMachine::stateName(sm.state()),
                s_rate, s_forceN, s_currentA,
                static_cast<unsigned>(s_duty),
                s_chainOk ? 1 : 0,
                SafetyMachine::faultName(sm.fault()),
                static_cast<unsigned>(sm.compressions()),
                SafetyMachine::modeName(s_mode));
}

}  // namespace

// setup() and loop() must stay outside the anonymous namespace: the Arduino
// core calls them from main.cpp, so they need external linkage.
// ---------------------------------------------------------------- setup
void setup() {
  Serial.begin(115200);

  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_LED_OK, OUTPUT);
  pinMode(PIN_LED_FAULT, OUTPUT);
  digitalWrite(PIN_BUZZER, LOW);

  motorBegin();

  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);  // ~0-3.1 V on every ADC pin

  buttonBegin(bMode);
  buttonBegin(bStart);
  buttonBegin(bStop);

  scale.begin(PIN_HX_DT, PIN_HX_SCK);

  Wire.begin(PIN_SDA, PIN_SCL);
  oledOk = oled.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  if (oledOk) {
    oled.clearDisplay();
    oled.setTextSize(1);
    oled.setTextColor(SSD1306_WHITE);
    oledText(2, 8, "CPR");
    oledText(1, 36, "self test...");
    oledText(1, 50, "ESP32 controller");
    oled.display();
  }

  pinMode(PIN_HALL_CRANK, INPUT_PULLUP);
  pinMode(PIN_HALL_HOME, INPUT_PULLUP);  // GPIO39 has no internal pull-up; J7 fits one
  attachInterrupt(digitalPinToInterrupt(PIN_HALL_CRANK), onCrankPulse, FALLING);
  attachInterrupt(digitalPinToInterrupt(PIN_HALL_HOME), onHomeMark, FALLING);

  s_tare = readTare(12);
  s_raw = s_tare;

  s_lastOutMs = millis();
  s_prevState = State::Boot;
  sm.begin(millis());

  Serial.println("# t_ms,state,rate_cpm,force_N,current_A,duty,chain,fault,comp,mode");
}

// ---------------------------------------------------------------- loop
void loop() {
  const uint32_t now = millis();

  buttonUpdate(bMode, now);
  buttonUpdate(bStart, now);
  buttonUpdate(bStop, now);

  readSensors();

  if (bMode.event) {
    bMode.event = false;
    // Ratio only. The 100/110 min^-1 toggle was dropped: depth is set by the
    // crank pin, so a rate-only "child mode" would not be a child mode.
    s_mode = (s_mode == Mode::Ratio30_2) ? Mode::Continuous : Mode::Ratio30_2;
  }

  const bool newCrank = (g_pulseSeq != s_seqSeen);
  const bool newHome  = (g_homeSeq != s_homeSeqSeen);
  if (newCrank) s_lastPulseMs = now;

  Inputs in{};
  in.now           = now;
  in.chainOk       = s_chainOk;
  in.loadCellOk    = s_loadCellOk;
  in.forceN        = s_forceN;
  in.currentA      = s_currentA;
  in.rateCpm       = s_rate;
  in.duty          = s_duty;
  in.msSincePulse  = now - s_lastPulseMs;
  in.crankPulse    = newCrank;
  in.homePulse     = newHome;
  in.mode          = s_mode;
  in.startPressed  = bStart.event;
  in.stopPressed   = bStop.event;
  in.stopHeld      = bStop.level && (now - bStop.tPress) >= FAULT_CLEAR_HOLD_MS;

  sm.step(in);

  // Consume the edges whatever the state, so a pulse seen while paused cannot be
  // recounted as a compression on the next run.
  s_seqSeen     = g_pulseSeq;
  s_homeSeqSeen = g_homeSeq;
  bStart.event  = false;
  bStop.event   = false;

  // Entering a run: arm the open-loop kick and start the stall clock now, not
  // at the last pulse of the previous run.
  if (s_prevState != sm.state()) {
    if (sm.state() == State::Running) {
      s_kick        = true;
      s_kickMs      = now;
      s_dutyTarget  = DUTY_START;
      s_lastPulseMs = now;
      s_rate        = 0.0f;
      pi.reset(static_cast<float>(DUTY_START));
    }
    // STOP: the output stage must ramp down. Without this the held duty keeps
    // the motor turning and the Stopping state can never reach zero.
    if (sm.state() == State::Stopping) {
      s_dutyTarget = 0;
    }
    if (sm.state() == State::Idle) {
      s_kick       = false;
      s_dutyTarget = 0;
      s_rate       = 0.0f;
    }
    s_prevState = sm.state();
  }

  if (sm.state() == State::Running) {
    controlStep(now, newCrank);
    kickStep(now);
  }

  outputStep(now);

  if ((now - s_lastPulseMs) > PULSE_LOSS_MS && sm.state() != State::Running) {
    s_rate = 0.0f;
  }

  if ((now - s_lastUiMs) >= UI_PERIOD_MS) {
    s_lastUiMs = now;
    uiStep(now);
    buzzerStep(now);
  }

  if ((now - s_lastTelMs) >= TELEMETRY_PERIOD_MS) {
    s_lastTelMs = now;
    telemetryStep(now);
  }
}
