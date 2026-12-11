// Safety state machine.
//
// The hardware chain (E-stop -> over-travel -> R_EN/L_EN) already removes drive
// without firmware. This machine exists to (a) know that it happened, (b) trip
// on the limits the hardware cannot see - force, current, a stalled crank - and
// (c) refuse to re-enable until the operator has acknowledged the fault.
//
// 30:2 mode adds two states: Parking (drive on until the crank reaches the home
// mark at top dead centre, so the pad is off the chest) and Pause (motor off
// while the rescuer ventilates). Stopping anywhere else would leave the pad
// pressing on the chest and defeat the ventilation.
#pragma once

#include <cstdint>

enum class State : uint8_t {
  Boot,
  SelfTest,
  Idle,
  Running,
  Parking,
  Pause,
  Stopping,
  Fault,
};

enum class Fault : uint8_t {
  None,
  Chain,        // safety chain open (E-stop, over-travel, broken wire)
  OverForce,
  OverCurrent,
  Stall,        // no crank pulse while running
  LoadCell,     // sensor disconnected or saturated
  Home,         // home mark not seen while parking the crank
};

enum class Mode : uint8_t {
  Continuous,
  Ratio30_2,
};

struct Inputs {
  uint32_t now;            // millis()
  bool     chainOk;        // GPIO35 above threshold
  bool     loadCellOk;     // HX711 returned a plausible raw value
  float    forceN;         // tared force
  float    currentA;       // motor current, positive
  float    rateCpm;        // measured crank rate
  uint16_t duty;           // duty actually applied, for the stopping test
  uint32_t msSincePulse;   // age of the last crank pulse
  bool     crankPulse;     // one revolution completed since the last step
  bool     homePulse;      // home mark passed since the last step
  Mode     mode;
  bool     startPressed;   // edge events, already debounced
  bool     stopPressed;
  bool     stopHeld;       // STOP held continuously for FAULT_CLEAR_HOLD_MS
};

class SafetyMachine {
 public:
  void begin(uint32_t now);
  void step(const Inputs& in);

  State state() const { return state_; }
  Fault fault() const { return fault_; }

  // Compressions delivered in this cycle; resets on every new run and every
  // ventilation pause.
  uint16_t compressions() const { return compressions_; }

  // Milliseconds left in the ventilation pause, 0 when not pausing or when the
  // motor has not yet come to rest.
  uint32_t pauseRemainingMs(uint32_t now) const;

  // True while the motor may be driven. The pause is deliberately excluded:
  // drive is removed so the chest can recoil and be ventilated.
  bool motorEnabled() const {
    return state_ == State::Running || state_ == State::Parking ||
           state_ == State::Stopping;
  }

  static const char* stateName(State s);
  static const char* faultName(Fault f);
  static const char* modeName(Mode m);

 private:
  // True once cond has held continuously for ms milliseconds.
  static bool persist(bool cond, uint32_t now, uint32_t& since, bool& counting,
                      uint32_t ms);
  bool causeGone(const Inputs& in) const;
  void latch(Fault f, uint32_t now);

  State    state_  = State::Boot;
  Fault    fault_  = Fault::None;
  uint32_t tState_ = 0;

  uint32_t tForce_   = 0;
  uint32_t tCurrent_ = 0;
  bool     cForce_   = false;
  bool     cCurrent_ = false;

  uint32_t tClear_   = 0;
  bool     clearing_ = false;

  uint16_t compressions_ = 0;
  bool     pauseArmed_   = false;  // motor has reached zero, pause timer running
  uint32_t tPause_       = 0;
};
