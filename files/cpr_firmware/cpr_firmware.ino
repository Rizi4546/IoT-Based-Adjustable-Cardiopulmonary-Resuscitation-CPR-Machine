// =====================================================================
//  IoT-based automated CPR machine - ESP32 firmware
//
//  Tasks
//    controlTask (core 1, prio 3, 50 Hz): motor PI loop, safety, state machine,
//                                          buttons, LEDs, buzzer. NO I2C here.
//    sensorTask  (core 1, prio 2)       : all I2C (IMU FIFO, ToF, MAX30102, OLED),
//                                          depth estimation, DS18B20.
//    netTask     (core 0, prio 1)       : Wi-Fi + MQTT telemetry/events.
//    loop()                              : serial commands (tare / cal / zero).
//
//  Fail-safe: every output pin is held low by external pull-downs until this
//  firmware drives it, and any fault calls motorOff() (PWM 0, EN low, K1 open).
// =====================================================================
#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <Preferences.h>
#include <HX711.h>
#include <VL53L0X.h>
#include <MAX30105.h>
#include <heartRate.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <esp_task_wdt.h>
#include "config.h"
#include "dsp.h"

#if MQTT_TLS
#include <WiFiClientSecure.h>
#endif

// ----------------------------------------------------------------- types
enum State : uint8_t { ST_BOOT, ST_READY, ST_HOMING, ST_COMPRESS, ST_STOPPING, ST_VENT, ST_COMPLETE, ST_FAULT };
static const char* STATE_NAME[] = {"BOOT", "READY", "HOMING", "RUNNING", "STOPPING", "VENT", "DONE", "FAULT"};

enum Fault : uint8_t { F_NONE, F_SELFTEST, F_ESTOP, F_COVER, F_HARDSTOP, F_OVERCURRENT, F_RELAY_OPEN,
                       F_RELAY_WELDED, F_FORCE, F_STALL, F_BATTERY, F_SENSOR, F_MOTOR_TEMP, F_HOMING };
static const char* FAULT_NAME[] = {"", "SELF-TEST", "E-STOP", "COVER OPEN", "HARD STOP", "OVERCURRENT", "K1 NOT CLOSING",
                                   "K1 WELDED", "OVER-FORCE", "MOTOR STALL", "BATTERY LOW", "SENSOR FAULT", "MOTOR HOT", "HOMING FAIL"};

enum Alert : uint8_t { A_NONE, A_PULSE, A_POOR_CONTACT, A_DEPTH_LOW, A_DEPTH_HIGH, A_RATE_LOW, A_RATE_HIGH,
                       A_FORCE_HIGH, A_BATT_LOW, A_DEGRADED, A_CONFIRM };
static const char* ALERT_NAME[] = {"", "PULSE?", "POOR CONTACT", "DEPTH LOW", "DEPTH HIGH", "RATE LOW", "RATE HIGH",
                                   "FORCE HIGH", "BATT LOW", "SENSOR DEGR", "PRESS START AGAIN"};

enum StopReason { SR_USER, SR_VENT, SR_COMPLETE };   // must be above all functions (Arduino auto-prototypes)

struct ModeCfg { const char* name; float rate; float dmin, dmax; bool vent; float fsoft, fhard; };
static const ModeCfg MODES[] = {
    {"adult",      110, 50, 60, false, FORCE_SOFT_N, FORCE_HARD_N},
    {"adult 30:2", 110, 50, 60, true,  FORCE_SOFT_N, FORCE_HARD_N},
    {"child",      100, 40, 50, false, FORCE_SOFT_N, FORCE_HARD_N},
    {"child 30:2", 100, 40, 50, true,  FORCE_SOFT_N, FORCE_HARD_N},
    {"training",   110, 50, 60, false, TRAIN_SOFT_N, TRAIN_HARD_N},
};
static const int N_MODES = 5;

struct Shared {
    volatile uint8_t state = ST_BOOT, mode = 0, fault = 0, alert = 0;
    volatile float rpm = 0, depthMm = 0, depthImu = 0, depthTof = 0, forceN = 0, recoil = 100, quality = 0;
    volatile float vBat = 0, curA = 0, tempPatient = NAN, tempMotor = NAN;
    volatile bool imuOk = false, tofOk = false, disagree = false, pulse = false, compressing = false, estop = false;
    volatile bool wifi = false, mqtt = false;
    volatile uint32_t compCount = 0, sessionStartMs = 0, elapsedS = 0;
    volatile uint8_t batPct = 0;
    volatile bool summaryReady = false;
    char sessionId[24] = "none";
    char summary[220] = "";
};
static Shared S;

struct Event { uint32_t t; char text[56]; };
static QueueHandle_t evQ;

// ---- Arduino-ESP32 core 2.x / 3.x compatibility (PWM + watchdog APIs changed in 3.x)
#ifndef ESP_ARDUINO_VERSION_MAJOR
#define ESP_ARDUINO_VERSION_MAJOR 2
#endif
static inline void pwmBegin() {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcAttach(PIN_RPWM, PWM_FREQ, PWM_BITS); ledcWrite(PIN_RPWM, 0);
    ledcAttach(PIN_LPWM, PWM_FREQ, PWM_BITS); ledcWrite(PIN_LPWM, 0);
#else
    ledcSetup(0, PWM_FREQ, PWM_BITS); ledcAttachPin(PIN_RPWM, 0); ledcWrite(0, 0);
    ledcSetup(1, PWM_FREQ, PWM_BITS); ledcAttachPin(PIN_LPWM, 1); ledcWrite(1, 0);
#endif
}
static inline void pwmWrite(int ch, uint32_t duty) {      // ch 0 = RPWM, ch 1 = LPWM
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcWrite(ch ? PIN_LPWM : PIN_RPWM, duty);
#else
    ledcWrite(ch, duty);
#endif
}
static inline void wdtBegin() {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    esp_task_wdt_config_t cfg;
    cfg.timeout_ms = 3000; cfg.idle_core_mask = 0; cfg.trigger_panic = true;
    esp_task_wdt_reconfigure(&cfg);
#else
    esp_task_wdt_init(3, true);
#endif
}

// ----------------------------------------------------------------- hardware objects
static Preferences prefs;
static HX711 hx;
static VL53L0X tof;
static MAX30105 maxSensor;
static OneWire oneWire(PIN_ONEWIRE);
static DallasTemperature ds(&oneWire);
static Adafruit_SSD1306 oled(128, 64, &Wire, -1);
static bool oledOk = false, maxOk = false;

static long hxOffset = 0;
static float hxScale = 0.0f;           // newtons per count; 0 = not calibrated
static float acsZeroMv = 1700.0f;      // mV at the pin with 0 A (measured at boot)
static volatile int calCmd = 0;        // 1 tare, 2 cal, 3 zero current
static volatile float calForce = 0;

// ----------------------------------------------------------------- hall ISRs
static volatile uint32_t revCount = 0, revLastUs = 0, revPer[3] = {0, 0, 0};
static void IRAM_ATTR isrRev() {
    uint32_t t = micros(), dt = t - revLastUs;
    if (dt < 150000) return;           // > 400 rpm = noise
    revPer[2] = revPer[1]; revPer[1] = revPer[0]; revPer[0] = dt;
    revLastUs = t; revCount++;
}

// ----------------------------------------------------------------- helpers
static void postEvent(const char* txt) {
    Event e; e.t = millis(); strlcpy(e.text, txt, sizeof(e.text));
    xQueueSend(evQ, &e, 0);
}
static float avgMv(int pin, int n) {
    uint32_t s = 0;
    for (int i = 0; i < n; i++) s += analogReadMilliVolts(pin);
    return (float)s / n;
}
static uint8_t batPercent(float v) {   // rough SLA map (use the resting voltage)
    static const float V[] = {11.5f, 12.0f, 12.2f, 12.4f, 12.7f};
    static const float P[] = {5, 25, 50, 75, 100};
    if (v <= V[0]) return 0;
    if (v >= V[4]) return 100;
    for (int i = 0; i < 4; i++)
        if (v < V[i + 1]) return (uint8_t)(P[i] + (P[i + 1] - P[i]) * (v - V[i]) / (V[i + 1] - V[i]));
    return 100;
}

// ----------------------------------------------------------------- motor / relay
static bool relayCmd = false; static uint32_t relayCmdMs = 0;
static void drive(float duty) {
    duty = constrain(duty, 0.0f, DUTY_MAX);
    pwmWrite(0, (uint32_t)(duty * ((1 << PWM_BITS) - 1)));
    pwmWrite(1, 0);
}
static void brake() { pwmWrite(0, 0); pwmWrite(1, 0); }      // with EN high: both low-sides on
static void setRelay(bool on) { digitalWrite(PIN_RELAY, on); relayCmd = on; relayCmdMs = millis(); }
static void motorOff() {
    pwmWrite(0, 0); pwmWrite(1, 0);
    digitalWrite(PIN_EN, LOW);
    digitalWrite(PIN_RELAY, LOW); relayCmd = false; relayCmdMs = millis();
}
static void raiseFault(uint8_t f) {
    motorOff();
    if (S.state != ST_FAULT) {
        S.fault = f; S.state = ST_FAULT; S.compressing = false;
        char b[56]; snprintf(b, sizeof(b), "FAULT %s", FAULT_NAME[f]); postEvent(b);
    }
}

// ----------------------------------------------------------------- buttons / buzzer / LEDs
struct Btn { uint8_t pin; bool raw, stable; uint32_t t; bool edge; };
static Btn btns[3] = {{PIN_BTN_START, 1, 1, 0, 0}, {PIN_BTN_MODE, 1, 1, 0, 0}, {PIN_BTN_ACK, 1, 1, 0, 0}};
static void readButtons(uint32_t now) {
    for (auto& b : btns) {
        bool r = digitalRead(b.pin);
        if (r != b.raw) { b.raw = r; b.t = now; }
        if (now - b.t > 25 && b.stable != b.raw) { b.stable = b.raw; if (!b.stable) b.edge = true; }
    }
}
static bool pressed(int i) { bool e = btns[i].edge; btns[i].edge = false; return e; }

static uint32_t buzzOffMs = 0;
static void beep(uint32_t ms) { digitalWrite(PIN_BUZZER, HIGH); buzzOffMs = millis() + ms; }
static void buzzerService(uint32_t now) { if (buzzOffMs && (int32_t)(now - buzzOffMs) >= 0) { digitalWrite(PIN_BUZZER, LOW); buzzOffMs = 0; } }

// ----------------------------------------------------------------- control state
static float vBatF = 0, rpmF = 0, forceF = 0, curF = 0, forceMaxRev = 0, forcePeak = 0, forcePeak1s = 0;
static uint32_t lastRevSeen = 0, rampStart = 0, stopStart = 0, ventStart = 0, compStartMs = 0, lastRevMs = 0;
static uint32_t overcurrentSince = 0, relayCheckMs = 0, alertUntil = 0, confirmUntil = 0;
static uint32_t compCycle = 0;
static StopReason stopReason = SR_USER;
static float integ = 0, qEma = 0;
static bool estopPressedIdle = false, selftestOk = false;
static char selftestMsg[40] = "";
// session statistics
static double sumDepth = 0, sumRate = 0; static uint32_t nStat = 0, nGood = 0, nAlerts = 0;

static const ModeCfg& M() { return MODES[S.mode]; }
static float sessionSeconds() { return S.sessionStartMs ? (millis() - S.sessionStartMs) / 1000.0f : 0; }

static void buildSummary() {
    float dur = sessionSeconds();
    snprintf((char*)S.summary, sizeof(S.summary),
             "{\"device_id\":\"%s\",\"session_id\":\"%s\",\"duration_s\":%.0f,\"compressions\":%lu,\"pct_in_range\":%.0f,"
             "\"mean_depth_mm\":%.1f,\"mean_rate_cpm\":%.1f,\"alerts\":%lu}",
             DEVICE_ID, S.sessionId, dur, (unsigned long)S.compCount, nStat ? 100.0 * nGood / nStat : 0.0,
             nStat ? sumDepth / nStat : 0.0, nStat ? sumRate / nStat : 0.0, (unsigned long)nAlerts);
    S.summaryReady = true;
}

static void beginSession() {
    S.sessionStartMs = millis(); S.compCount = 0; compCycle = 0;
    snprintf(S.sessionId, sizeof(S.sessionId), "S%lu", (unsigned long)millis());
    sumDepth = sumRate = 0; nStat = nGood = nAlerts = 0; qEma = 0; S.quality = 0; S.alert = A_NONE;
    postEvent("SESSION START");
}
static void beginCompress(uint32_t now) {
    integ = 0; rampStart = now; compStartMs = now; lastRevMs = now; compCycle = 0;
    S.state = ST_COMPRESS; S.compressing = true;
}
static void requestStop(StopReason r, uint32_t now) {
    stopReason = r; stopStart = now; S.state = ST_STOPPING; S.compressing = false;
}

// self-test: runs once from setup() (no tasks yet)
static bool selfTest() {
    float vb = avgMv(PIN_VBAT, 32) / 1000.0f / BAT_DIV;
    float acs = avgMv(PIN_ACS, 64);
    float vm = avgMv(PIN_VMOTOR, 32) / 1000.0f / MOTV_DIV;
    acsZeroMv = acs;
    if (!(S.imuOk)) { strlcpy(selftestMsg, "IMU not found", sizeof(selftestMsg)); return false; }
    if (!(S.tofOk)) { strlcpy(selftestMsg, "ToF not found", sizeof(selftestMsg)); return false; }
    if (!hx.is_ready()) { delay(300); if (!hx.is_ready()) { strlcpy(selftestMsg, "HX711 not ready", sizeof(selftestMsg)); return false; } }
    if (vb < 10.8f) { strlcpy(selftestMsg, "Battery low", sizeof(selftestMsg)); return false; }
    if (acs < 1450 || acs > 1950) { strlcpy(selftestMsg, "ACS758 offset bad", sizeof(selftestMsg)); return false; }
    if (vm > 3.0f) { strlcpy(selftestMsg, "K1 contacts stuck", sizeof(selftestMsg)); return false; }
    strlcpy(selftestMsg, "OK", sizeof(selftestMsg));
    return true;
}

// ----------------------------------------------------------------- control step (50 Hz)
static void sampleEstopIdle() {                 // pulse EN briefly to test blk 1 (relay is open)
    digitalWrite(PIN_EN, HIGH); delayMicroseconds(600);
    estopPressedIdle = (digitalRead(PIN_ESTOP_SENSE) == LOW);
    digitalWrite(PIN_EN, LOW);
    S.estop = estopPressedIdle;
}

static void handleCal() {
    if (!calCmd) return;
    if (S.state != ST_READY) { calCmd = 0; return; }
    if (calCmd == 1 || calCmd == 2) {
        double sum = 0; int n = 0;
        for (int i = 0; i < 20; i++) { if (hx.wait_ready_timeout(200)) { sum += hx.read(); n++; } }
        if (n) {
            long avg = (long)(sum / n);
            if (calCmd == 1) { hxOffset = avg; prefs.putLong("hxo", hxOffset); Serial.printf("tare offset %ld\n", hxOffset); }
            else if (avg != hxOffset) { hxScale = calForce / (float)(avg - hxOffset); prefs.putFloat("hxs", hxScale);
                Serial.printf("scale %.6f N/count\n", hxScale); }
        }
    } else if (calCmd == 3) {
        acsZeroMv = avgMv(PIN_ACS, 128); Serial.printf("ACS zero %.1f mV\n", acsZeroMv);
    }
    calCmd = 0;
}

static void controlStep(uint32_t now) {
    const float dt = 0.02f;
    // ---- inputs
    readButtons(now);
    float vBat = avgMv(PIN_VBAT, 8) / 1000.0f / BAT_DIV;
    float vMot = avgMv(PIN_VMOTOR, 8) / 1000.0f / MOTV_DIV;
    float iA = (avgMv(PIN_ACS, 8) / ACS_DIV - acsZeroMv / ACS_DIV) / ACS_MV_PER_A;   // sensor-side mV
    curF += 0.3f * (iA - curF);
    vBatF = (vBatF < 1) ? vBat : vBatF + 0.05f * (vBat - vBatF);            // loaded voltage (stop check)
    if (S.state == ST_READY || S.state == ST_BOOT || S.vBat < 1) S.vBat = vBatF;   // resting voltage (percent, warning)
    S.curA = curF;
    S.batPct = batPercent(S.vBat);
    if (hxScale != 0.0f) {                                   // drain the HX711 (80 SPS)
        while (hx.is_ready()) {
            float f = (hx.read() - hxOffset) * hxScale;
            forceF += 0.5f * (f - forceF);
            if (forceF > forceMaxRev) forceMaxRev = forceF;
            if (forceF > forcePeak1s) forcePeak1s = forceF;
        }
    }
    uint32_t p[3]; uint32_t lastUs; uint32_t rc;
    noInterrupts(); p[0] = revPer[0]; p[1] = revPer[1]; p[2] = revPer[2]; lastUs = revLastUs; rc = revCount; interrupts();
    if (micros() - lastUs > 1500000UL || p[0] == 0) rpmF = 0;
    else { uint32_t s = p[0] + (p[1] ? p[1] : p[0]) + (p[2] ? p[2] : p[0]); rpmF = 3.0f * 60e6f / (float)s; }
    S.rpm = rpmF;
    uint32_t newRevs = rc - lastRevSeen; lastRevSeen = rc;
    if (newRevs) {
        lastRevMs = now; forcePeak = forceMaxRev; forceMaxRev = 0;
        if (S.state == ST_COMPRESS) { S.compCount += newRevs; compCycle += newRevs; beep(12); }
    }
    S.forceN = forcePeak;
    bool atHome = (digitalRead(PIN_LS_HOME) == LOW);
    bool coverClosed = (digitalRead(PIN_LS_COVER) == LOW);
    bool hardStop = (digitalRead(PIN_HARDSTOP) == HARDSTOP_ACTIVE_LEVEL);
    bool driveOn = (S.state == ST_HOMING || S.state == ST_COMPRESS || S.state == ST_STOPPING || S.state == ST_VENT);
    float fsoft = M().fsoft, fhard = M().fhard;

#if SAFETY_ENABLED
    // ---- safety (only while the drive is powered)
    if (driveOn) {
        if (digitalRead(PIN_ESTOP_SENSE) == LOW) { S.estop = true; raiseFault(F_ESTOP); return; }
        if (!coverClosed) { raiseFault(F_COVER); return; }
        if (hardStop) { raiseFault(F_HARDSTOP); return; }
        if (curF > I_HARD_A) { if (!overcurrentSince) overcurrentSince = now; else if (now - overcurrentSince > 200) { raiseFault(F_OVERCURRENT); return; } }
        else overcurrentSince = 0;
        if (relayCmd && now - relayCmdMs > 300 && vMot < 8.0f) { raiseFault(F_RELAY_OPEN); return; }
        if (forceF > fhard) { raiseFault(F_FORCE); return; }
        if (vBatF < VBAT_STOP && S.state == ST_COMPRESS) { raiseFault(F_BATTERY); return; }
        if (S.tempMotor > MOTOR_TEMP_FAULT) { raiseFault(F_MOTOR_TEMP); return; }
        if (S.disagree && S.state == ST_COMPRESS) { raiseFault(F_SENSOR); return; }
        if (S.state == ST_COMPRESS && now - compStartMs > 2000 && now - lastRevMs > 2000) { raiseFault(F_STALL); return; }
    }
    // R20 (1k bleed across B+/B-) discharges C2 in ~3 s, so after 4 s the bus must be dead if K1 is open
    if (!relayCmd && now - relayCmdMs > 4000 && vMot > 6.0f && S.state != ST_FAULT) {   // welded contacts
        raiseFault(F_RELAY_WELDED); return;
    }
#endif   // SAFETY_ENABLED

    // ---- state machine
    switch (S.state) {
    case ST_READY: {
        handleCal();
        static uint32_t lastEst = 0;
#if SAFETY_ENABLED
        if (now - lastEst > 200) { lastEst = now; sampleEstopIdle(); }
#else
        (void)lastEst;
#endif
        if (pressed(1)) { S.mode = (S.mode + 1) % N_MODES; }
        if (confirmUntil && now > confirmUntil) { confirmUntil = 0; if (S.alert == A_CONFIRM) S.alert = A_NONE; }
        if (pressed(0)) {
#if SAFETY_ENABLED
            if (estopPressedIdle || !coverClosed || S.vBat < VBAT_WARN || (!S.imuOk && !S.tofOk)) { beep(300); break; }
#endif
            if (S.pulse && !confirmUntil) { S.alert = A_CONFIRM; confirmUntil = now + 5000; beep(150); break; }   // advisory only
            confirmUntil = 0; S.alert = A_NONE;
            beginSession();
            setRelay(true);
            digitalWrite(PIN_EN, HIGH);
            brake();
            S.state = ST_HOMING; compStartMs = now;
        }
        break;
    }
    case ST_HOMING:
        if (pressed(0)) { requestStop(SR_USER, now); break; }
        if (atHome) { brake(); beginCompress(now); break; }
#if SAFETY_ENABLED
        if (now - compStartMs > 4000) { raiseFault(F_HOMING); break; }
#else
        if (now - compStartMs > 4000) { brake(); beginCompress(now); break; }   // test mode: no home switch needed
#endif
        if (now - relayCmdMs > 300) drive(HOME_DUTY);
        break;
    case ST_COMPRESS: {
        if (pressed(0)) { requestStop(SR_USER, now); break; }
        if (sessionSeconds() >= SESSION_MAX_S) { requestStop(SR_COMPLETE, now); break; }
        if (M().vent && compCycle >= 30) { requestStop(SR_VENT, now); break; }
        float ramp = constrain((now - rampStart) / 1000.0f, 0.0f, 1.0f);
        float sp = M().rate * ramp;
        float e = sp - rpmF;
        integ = constrain(integ + e * dt, -60.0f, 60.0f);
        float duty = FF_DUTY_PER_RPM * sp + KP * e + KI * integ;
#if SAFETY_ENABLED
        float scale = constrain((I_HARD_A - curF) / (I_HARD_A - I_SOFT_A), 0.0f, 1.0f);       // current limit
        if (forceF > fsoft) scale = fminf(scale, constrain((fhard - forceF) / (fhard - fsoft), 0.0f, 1.0f));
#else
        float scale = 1.0f;                                                                    // test mode: no limiting
#endif
        drive(duty * scale);
        break;
    }
    case ST_STOPPING:
        drive(0);
        if (atHome || now - stopStart > 700) {
            brake();
            if (stopReason == SR_VENT) { S.state = ST_VENT; ventStart = now; beep(120); }
            else {
                buildSummary(); postEvent(stopReason == SR_COMPLETE ? "SESSION COMPLETE" : "SESSION STOP");
                motorOff(); S.state = (stopReason == SR_COMPLETE) ? ST_COMPLETE : ST_READY; S.alert = A_NONE;
            }
        }
        break;
    case ST_VENT:
        brake();
        if (pressed(0)) { requestStop(SR_USER, now); break; }
        if (now - ventStart > (uint32_t)VENT_PAUSE_S * 1000UL) { beginCompress(now); }
        break;
    case ST_COMPLETE:
        if (pressed(0) || pressed(2)) { S.state = ST_READY; S.compressing = false; }
        break;
    case ST_FAULT:
        S.compressing = false;
        if (pressed(2)) {                                   // ACK clears only when the cause is gone
            sampleEstopIdle();
            if (!estopPressedIdle && coverClosed && !hardStop && vMot < 3.0f) {
                bool ok = (S.fault == F_SELFTEST) ? selfTest() : true;
                if (ok) { S.fault = F_NONE; S.state = ST_READY; S.disagree = false; overcurrentSince = 0; }
            } else beep(300);
        }
        break;
    default: break;
    }

    // ---- indicators + buzzer
    bool blink = (now / 300) & 1;
    digitalWrite(PIN_LED_GREEN, (S.state == ST_COMPRESS) ? blink : (S.state == ST_READY || S.state == ST_COMPLETE));
    digitalWrite(PIN_LED_RED, (S.state == ST_FAULT) ? HIGH : (S.alert != A_NONE ? blink : LOW));
    static uint32_t lastAlertBeep = 0;
    if ((S.state == ST_FAULT || (S.alert != A_NONE && S.alert != A_CONFIRM)) && now - lastAlertBeep > 1500) { lastAlertBeep = now; beep(150); }
    buzzerService(now);
}

// once per second while a session runs: quality score, alerts, statistics
static void secondTick() {
    float f1 = forcePeak1s; forcePeak1s = 0;
    if (S.state != ST_COMPRESS) return;
    if (millis() - compStartMs < 4000) return;               // let the ramp and the 3 s window settle
    const ModeCfg& m = M();
    float d = S.depthMm, r = S.rpm;
    bool dOk = d >= m.dmin && d <= m.dmax, rOk = r >= 100 && r <= 120;
    bool recOk = S.recoil >= 90, fOk = f1 <= m.fsoft;
    float q = 25.0f * (dOk + rOk + recOk + fOk);
    qEma = qEma == 0 ? q : 0.7f * qEma + 0.3f * q;
    S.quality = qEma;
    sumDepth += d; sumRate += r; nStat++; if (dOk && rOk) nGood++;
    uint8_t a = A_NONE;
    if (S.vBat < VBAT_WARN) a = A_BATT_LOW;
    else if (!S.imuOk || !S.tofOk) a = A_DEGRADED;
    else if (d < DEPTH_SET_MM - 8.0f && S.depthTof > 0) a = A_POOR_CONTACT;
    else if (d < m.dmin) a = A_DEPTH_LOW;
    else if (d > m.dmax) a = A_DEPTH_HIGH;
    else if (r < 100) a = A_RATE_LOW;
    else if (r > 120) a = A_RATE_HIGH;
    else if (!fOk) a = A_FORCE_HIGH;
    else if (S.pulse) a = A_PULSE;
    if (a != S.alert) { S.alert = a; if (a) { nAlerts++; char b[56]; snprintf(b, sizeof(b), "ALERT %s", ALERT_NAME[a]); postEvent(b); } }
}

static void controlTask(void*) {
    esp_task_wdt_add(NULL);
    TickType_t last = xTaskGetTickCount();
    uint32_t lastSec = millis();
    for (;;) {
        uint32_t now = millis();
        controlStep(now);
        if (now - lastSec >= 1000) { lastSec += 1000; secondTick(); }
        S.elapsedS = (uint32_t)sessionSeconds();
        esp_task_wdt_reset();
        vTaskDelayUntil(&last, pdMS_TO_TICKS(20));
    }
}

// ----------------------------------------------------------------- MPU6050 (raw I2C, FIFO @ 200 Hz)
#define MPU 0x68
static void mpuWrite(uint8_t r, uint8_t v) { Wire.beginTransmission(MPU); Wire.write(r); Wire.write(v); Wire.endTransmission(); }
static bool mpuBegin() {
    Wire.beginTransmission(MPU); Wire.write(0x75); if (Wire.endTransmission(false)) return false;
    Wire.requestFrom(MPU, 1); uint8_t who = Wire.available() ? Wire.read() : 0xFF;
    if (who != 0x68 && who != 0x70 && who != 0x72 && who != 0x98) return false;
    mpuWrite(0x6B, 0x80); delay(100);          // reset
    mpuWrite(0x6B, 0x01);                      // PLL clock, wake
    mpuWrite(0x1A, 0x03);                      // DLPF 44 Hz, 1 kHz base
    mpuWrite(0x19, 4);                         // 1 kHz / 5 = 200 Hz
    mpuWrite(0x1C, 0x10);                      // +-8 g -> 4096 LSB/g
    mpuWrite(0x6A, 0x04); delay(5);            // FIFO reset
    mpuWrite(0x23, 0x08);                      // accel into FIFO
    mpuWrite(0x6A, 0x40);                      // FIFO enable
    return true;
}
static float accBuf[IMU_WIN]; static int accN = 0;
static void imuService() {
    Wire.beginTransmission(MPU); Wire.write(0x72);
    if (Wire.endTransmission(false)) { S.imuOk = false; return; }
    if (Wire.requestFrom(MPU, 2) != 2) { S.imuOk = false; return; }
    uint16_t cnt = (Wire.read() << 8) | Wire.read();
    if (cnt >= 1000 || cnt % 6) { mpuWrite(0x6A, 0x44); mpuWrite(0x6A, 0x40); return; }   // overflow / misaligned
    S.imuOk = true;
    while (cnt >= 6) {
        int chunk = (cnt > 30 ? 30 : cnt) / 6 * 6;
        Wire.beginTransmission(MPU); Wire.write(0x74); Wire.endTransmission(false);
        Wire.requestFrom(MPU, chunk);
        for (int i = 0; i < chunk / 6; i++) {
            int16_t v[3];
            for (int k = 0; k < 3; k++) { uint8_t h = Wire.read(), l = Wire.read(); v[k] = (int16_t)((h << 8) | l); }
            float a = IMU_SIGN * v[IMU_AXIS] / 4096.0f * 9.80665f;
            if (accN < IMU_WIN) accBuf[accN++] = a;
            else { memmove(accBuf, accBuf + 1, (IMU_WIN - 1) * sizeof(float)); accBuf[IMU_WIN - 1] = a; }
        }
        cnt -= chunk;
    }
}

// ----------------------------------------------------------------- sensor task
static bool imuPresent = false, tofPresent = false;     // sensors found at boot (test mode runs without them)
static float tofVal[160]; static uint32_t tofT[160]; static int tofHead = 0, tofCount = 0;
static float tofBase = 0; static int disagreeCnt = 0, contactCnt = 0;
static uint32_t lastBeat = 0;
static float tofLast = 0;

static void tofService() {
    if (!(tof.readReg(0x13) & 0x07)) return;
    uint16_t mm = tof.readRangeContinuousMillimeters();
    if (tof.timeoutOccurred() || mm > 1200) { S.tofOk = false; return; }
    S.tofOk = true; tofLast = mm * TOF_SCALE;
    tofVal[tofHead] = tofLast; tofT[tofHead] = millis();
    tofHead = (tofHead + 1) % 160; if (tofCount < 160) tofCount++;
}
static void maxService() {
    if (!maxOk) return;
    maxSensor.check();
    while (maxSensor.available()) {
        long ir = maxSensor.getFIFOIR(); maxSensor.nextSample();
        if (ir > 50000 && checkForBeat(ir)) lastBeat = millis();
    }
    S.pulse = (lastBeat && millis() - lastBeat < 2500);
}
static void analyse() {
    // ToF peak-to-peak over the last 3 s
    float tmp[160]; int n = 0; uint32_t now = millis();
    for (int i = 0; i < tofCount; i++) { int idx = (tofHead - 1 - i + 160) % 160; if (now - tofT[idx] > 3000) break; tmp[n++] = tofVal[idx]; }
    float dTof = S.tofOk ? robustP2P(tmp, n) : 0;
    bool run = S.compressing && S.rpm > 60.0f;
    float dImu = 0; bool imuGood = false;
    if (run && S.imuOk) { DepthResult r = estimateDepth(accBuf, accN, IMU_FS, S.rpm / 60.0f); dImu = r.depth_mm; imuGood = r.ok; }
    S.depthImu = dImu; S.depthTof = dTof;
    if (!run) { contactCnt = disagreeCnt = 0; S.disagree = false; return; }
    float fused = imuGood ? dImu : dTof;                       // IMU primary, ToF fallback
    S.depthMm = fused;
    if (imuGood && S.tofOk && dTof > 5) {
        if (fabsf(dImu - dTof) > DISAGREE_MM) { if (++disagreeCnt >= DISAGREE_WINDOWS) S.disagree = true; } else disagreeCnt = 0;
    }
    // mechanical retraction: pad should return to the same level each cycle (baseline = rest position)
    if (tofBase > 0 && dTof > 5) {
        float lo = tmp[(int)(0.03f * (n - 1))], hi = tmp[(int)(0.97f * (n - 1))];   // tmp is sorted by robustP2P
        float rest = fabsf(hi - tofBase) < fabsf(lo - tofBase) ? hi : lo;
        S.recoil = constrain(100.0f * (1.0f - fabsf(rest - tofBase) / dTof), 0.0f, 100.0f);
    }
}

static void drawOled() {
    if (!oledOk) return;
    oled.clearDisplay(); oled.setTextColor(SSD1306_WHITE); oled.setTextSize(1);
    oled.setCursor(0, 0); oled.printf("%s  %s", STATE_NAME[S.state], MODES[S.mode].name);
    oled.setCursor(0, 11); oled.printf("Depth %3.0f mm  Rate %3.0f", (float)S.depthMm, (float)S.rpm);
    oled.setCursor(0, 22); oled.printf("Force %3.0f N   Q %3.0f", (float)S.forceN, (float)S.quality);
    oled.setCursor(0, 33); oled.printf("Bat %.1fV %d%%  %.1fA", (float)S.vBat, S.batPct, (float)S.curA);
    oled.setCursor(0, 44);
    if (S.state == ST_FAULT) oled.printf("FAULT: %s", FAULT_NAME[S.fault]);
    else if (S.state == ST_BOOT) oled.printf("%s", selftestMsg);
#if SAFETY_ENABLED
    else if (S.state == ST_READY && S.estop) oled.printf("RELEASE E-STOP");
#else
    else if (!S.alert) oled.printf("TEST MODE: NO SAFETY");
#endif
    else if (S.alert) oled.printf("%s", ALERT_NAME[S.alert]);
    oled.setCursor(0, 55); oled.printf("%s %s  %lus", S.wifi ? "WiFi" : "----", S.mqtt ? "MQTT" : "----", (unsigned long)S.elapsedS);
    oled.display();
}

static void sensorTask(void*) {
    uint32_t lastAn = 0, lastOled = 0, lastTemp = 0; bool tempReq = false;
    for (;;) {
        uint32_t now = millis();
        if (imuPresent) imuService();
        if (tofPresent) tofService();
        maxService();
        if (S.state == ST_READY && tofCount > 10 && !S.compressing) tofBase = tofLast;   // rest level
        if (now - lastAn >= 1000) { lastAn = now; analyse(); }
        if (now - lastTemp >= 2000) {
            if (!tempReq) { ds.requestTemperatures(); tempReq = true; lastTemp = now - 1200; }
            else { float t0 = ds.getTempCByIndex(0), t1 = ds.getTempCByIndex(1);
                   S.tempPatient = (t0 > -100) ? t0 : NAN; S.tempMotor = (t1 > -100) ? t1 : NAN; tempReq = false; lastTemp = now; }
        }
        if (now - lastOled >= 250) { lastOled = now; drawOled(); }
        vTaskDelay(pdMS_TO_TICKS(4));
    }
}

// ----------------------------------------------------------------- network task
#if MQTT_TLS
static WiFiClientSecure netClient;
#else
static WiFiClient netClient;
#endif
static PubSubClient mqtt(netClient);
#define TEL_LEN 240
#define OFFBUF_N 300
static char (*offBuf)[TEL_LEN] = NULL;      // allocated from the heap in netTask (saves 72 KB of static RAM)
static int offHead = 0, offTail = 0;

static void buildTelemetry(char* out, size_t n) {
    snprintf(out, n, "{\"device_id\":\"%s\",\"session_id\":\"%s\",\"t_ms\":%lu,\"mode\":\"%s\",\"depth_mm\":%.0f,\"rate_cpm\":%.0f,"
             "\"force_n\":%.0f,\"recoil_pct\":%.0f,\"quality\":%.0f,\"battery_pct\":%d,\"alert\":\"%s\"}",
             DEVICE_ID, S.sessionId, (unsigned long)(S.sessionStartMs ? millis() - S.sessionStartMs : 0), MODES[S.mode].name,
             (float)S.depthMm, (float)S.rpm, (float)S.forceN, (float)S.recoil, (float)S.quality, S.batPct,
             S.state == ST_FAULT ? FAULT_NAME[S.fault] : ALERT_NAME[S.alert]);
}
static String topic(const char* leaf) { return String("cpr/") + DEVICE_ID + "/" + leaf; }

static void netTask(void*) {
    offBuf = (char (*)[TEL_LEN])malloc((size_t)OFFBUF_N * TEL_LEN);   // NULL = offline buffering disabled
    WiFi.mode(WIFI_STA); WiFi.setAutoReconnect(true); WiFi.begin(WIFI_SSID, WIFI_PASS);
    mqtt.setServer(MQTT_HOST, MQTT_PORT); mqtt.setBufferSize(512);
    uint32_t lastTel = 0, lastTry = 0;
    for (;;) {
        uint32_t now = millis();
        S.wifi = (WiFi.status() == WL_CONNECTED);
        if (S.wifi && !mqtt.connected() && now - lastTry > 3000) {
            lastTry = now;
            String st = topic("status"); String cid = String("cpr-") + DEVICE_ID;
            bool ok = strlen(MQTT_USER) ? mqtt.connect(cid.c_str(), MQTT_USER, MQTT_PASS, st.c_str(), 1, true, "offline")
                                        : mqtt.connect(cid.c_str(), st.c_str(), 1, true, "offline");
            if (ok) mqtt.publish(st.c_str(), "online", true);
        }
        S.mqtt = mqtt.connected();
        if (S.mqtt) mqtt.loop();
        bool active = S.state == ST_HOMING || S.state == ST_COMPRESS || S.state == ST_STOPPING || S.state == ST_VENT;
        if (now - lastTel >= (active ? 200u : 1000u)) {
            lastTel = now;
            char buf[TEL_LEN]; buildTelemetry(buf, sizeof(buf));
            if (S.mqtt) mqtt.publish(topic("telemetry").c_str(), buf);
            else if (active && offBuf) { strlcpy(offBuf[offHead], buf, TEL_LEN); offHead = (offHead + 1) % OFFBUF_N; if (offHead == offTail) offTail = (offTail + 1) % OFFBUF_N; }
        }
        if (S.mqtt && offBuf && offTail != offHead) {                       // flush buffered samples gradually
            for (int i = 0; i < 4 && offTail != offHead; i++) { mqtt.publish(topic("telemetry").c_str(), offBuf[offTail]); offTail = (offTail + 1) % OFFBUF_N; }
        }
        Event e;
        while (xQueueReceive(evQ, &e, 0) == pdTRUE) {
            char j[120]; snprintf(j, sizeof(j), "{\"t_ms\":%lu,\"event\":\"%s\"}", (unsigned long)e.t, e.text);
            if (S.mqtt) mqtt.publish(topic("event").c_str(), j);
        }
        if (S.summaryReady && S.mqtt) { mqtt.publish(topic("summary").c_str(), (const char*)S.summary); S.summaryReady = false; }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

// ----------------------------------------------------------------- setup / loop
void setup() {
    // outputs first: low, then the external pull-downs and these agree
    pinMode(PIN_EN, OUTPUT); digitalWrite(PIN_EN, LOW);
    pinMode(PIN_RELAY, OUTPUT); digitalWrite(PIN_RELAY, LOW);
    pinMode(PIN_BUZZER, OUTPUT); digitalWrite(PIN_BUZZER, LOW);
    pinMode(PIN_LED_GREEN, OUTPUT); pinMode(PIN_LED_RED, OUTPUT);
    pwmBegin();
    Serial.begin(115200);
    pinMode(PIN_BTN_START, INPUT_PULLUP); pinMode(PIN_BTN_MODE, INPUT_PULLUP); pinMode(PIN_BTN_ACK, INPUT_PULLUP);
    pinMode(PIN_LS_HOME, INPUT_PULLUP); pinMode(PIN_LS_COVER, INPUT_PULLUP); pinMode(PIN_HARDSTOP, INPUT_PULLUP);
    pinMode(PIN_HALL_REV, INPUT); pinMode(PIN_HALL_HOME, INPUT); pinMode(PIN_ESTOP_SENSE, INPUT);
    analogReadResolution(12);
    analogSetPinAttenuation(PIN_ACS, ADC_11db); analogSetPinAttenuation(PIN_VBAT, ADC_11db); analogSetPinAttenuation(PIN_VMOTOR, ADC_11db);

    wdtBegin();
    prefs.begin("cpr", false); hxOffset = prefs.getLong("hxo", 0); hxScale = prefs.getFloat("hxs", 0.0f);
    evQ = xQueueCreate(16, sizeof(Event));

    Wire.begin(PIN_SDA, PIN_SCL, I2C_HZ);
    oledOk = oled.begin(SSD1306_SWITCHCAPVCC, 0x3C);
    S.imuOk = mpuBegin();
    tof.setTimeout(200);
    S.tofOk = tof.init();
    if (S.tofOk) { tof.setMeasurementTimingBudget(20000); tof.startContinuous(20); }
    imuPresent = S.imuOk; tofPresent = S.tofOk;
    maxOk = maxSensor.begin(Wire, I2C_SPEED_STANDARD);
    if (maxOk) maxSensor.setup(0x1F, 4, 2, 100, 411, 4096);
    hx.begin(PIN_HX_DT, PIN_HX_SCK); hx.set_gain(128);
    ds.begin(); ds.setWaitForConversion(false);
    attachInterrupt(digitalPinToInterrupt(PIN_HALL_REV), isrRev, HALL_EDGE);

    delay(300);
    selftestOk = selfTest();
    Serial.printf("self-test: %s\n", selftestMsg);
#if SAFETY_ENABLED
    if (selftestOk) { sampleEstopIdle(); S.state = ST_READY; } else { S.state = ST_FAULT; S.fault = F_SELFTEST; }
#else
    Serial.println("*** SAFETY_ENABLED = 0: TEST MODE. All fault checks and limits are OFF. ***");
    S.state = ST_READY;   // run even if sensors are missing; the self-test result above is informational
#endif

    xTaskCreatePinnedToCore(controlTask, "control", 6144, NULL, 3, NULL, 1);
    xTaskCreatePinnedToCore(sensorTask, "sensor", 6144, NULL, 2, NULL, 1);
    xTaskCreatePinnedToCore(netTask, "net", 8192, NULL, 1, NULL, 0);
}

void loop() {
    if (Serial.available()) {
        String s = Serial.readStringUntil('\n'); s.trim();
        if (s == "tare") calCmd = 1;
        else if (s.startsWith("cal ")) { calForce = s.substring(4).toFloat(); if (calForce > 0) calCmd = 2; }
        else if (s == "zero") calCmd = 3;
        else if (s == "status") Serial.printf("%s mode=%s rpm=%.0f depth=%.0f(imu %.0f tof %.0f) F=%.0f I=%.1fA Vbat=%.2f hxScale=%.6f\n",
                 STATE_NAME[S.state], MODES[S.mode].name, (float)S.rpm, (float)S.depthMm, (float)S.depthImu, (float)S.depthTof,
                 (float)S.forceN, (float)S.curA, (float)S.vBat, hxScale);
        else Serial.println("commands: tare | cal <newtons> | zero | status   (only in READY)");
    }
    delay(20);
}
