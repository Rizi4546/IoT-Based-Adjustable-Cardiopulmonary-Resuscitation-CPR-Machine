#include "safety.h"

#include "config.h"

using cfg::COMPRESSIONS_PER_CYCLE;
using cfg::CURRENT_LIMIT_A;
using cfg::CURRENT_TRIP_MS;
using cfg::FAULT_CLEAR_HOLD_MS;
using cfg::FORCE_LIMIT_N;
using cfg::FORCE_TRIP_MS;
using cfg::PARK_TIMEOUT_MS;
using cfg::SELFTEST_SETTLE_MS;
using cfg::STALL_TIMEOUT_MS;
using cfg::VENT_PAUSE_MS;

void SafetyMachine::begin(uint32_t now) {
  state_ = State::Boot;
  fault_ = Fault::None;
  tState_ = now;
  tForce_ = 0;
  tCurrent_ = 0;
  cForce_ = false;
  cCurrent_ = false;
  tClear_ = 0;
  clearing_ = false;
  compressions_ = 0;
  pauseArmed_ = false;
  tPause_ = 0;
}

bool SafetyMachine::persist(bool cond, uint32_t now, uint32_t& since,
                            bool& counting, uint32_t ms) {
  if (!cond) {
    counting = false;
    return false;
  }
  if (!counting) {
    counting = true;
    since = now;
    return false;
  }
  return (now - since) >= ms;
}

bool SafetyMachine::causeGone(const Inputs& in) const {
  // A stall or a load-cell fault has no separate "cause" signal: the operator's
  // acknowledgement plus a second run is the test.
  return in.chainOk && in.forceN < FORCE_LIMIT_N && in.currentA < CURRENT_LIMIT_A;
}

uint32_t SafetyMachine::pauseRemainingMs(uint32_t now) const {
  if (state_ != State::Pause || !pauseArmed_) return 0;
  const uint32_t elapsed = now - tPause_;
  return elapsed >= VENT_PAUSE_MS ? 0 : (VENT_PAUSE_MS - elapsed);
}

void SafetyMachine::latch(Fault f, uint32_t now) {
  fault_ = f;
  state_ = State::Fault;
  tState_ = now;
  tForce_ = 0;
  tCurrent_ = 0;
  cForce_ = false;
  cCurrent_ = false;
  clearing_ = false;
  tClear_ = 0;
  compressions_ = 0;
  pauseArmed_ = false;
}

void SafetyMachine::step(const Inputs& in) {
  switch (state_) {
    case State::Boot:
      state_ = State::SelfTest;
      tState_ = in.now;
      break;

    case State::SelfTest:
      if (!in.chainOk) {
        latch(Fault::Chain, in.now);
        break;
      }
      if (!in.loadCellOk) {
        latch(Fault::LoadCell, in.now);
        break;
      }
      // Let the input filters settle before claiming the system is ready.
      if ((in.now - tState_) >= SELFTEST_SETTLE_MS) {
        state_ = State::Idle;
        tState_ = in.now;
      }
      break;

    case State::Idle:
      if (!in.chainOk) {
        latch(Fault::Chain, in.now);
        break;
      }
      if (in.startPressed) {
        state_ = State::Running;
        tState_ = in.now;
        tForce_ = 0;
        tCurrent_ = 0;
        cForce_ = false;
        cCurrent_ = false;
        compressions_ = 0;
        pauseArmed_ = false;
      }
      break;

    case State::Running:
      // Chain first: it is the only limit that must act within one cycle.
      if (!in.chainOk) {
        latch(Fault::Chain, in.now);
        break;
      }
      if (persist(in.forceN > FORCE_LIMIT_N, in.now, tForce_, cForce_, FORCE_TRIP_MS)) {
        latch(Fault::OverForce, in.now);
        break;
      }
      if (persist(in.currentA > CURRENT_LIMIT_A, in.now, tCurrent_, cCurrent_,
                  CURRENT_TRIP_MS)) {
        latch(Fault::OverCurrent, in.now);
        break;
      }
      if (in.msSincePulse > STALL_TIMEOUT_MS) {
        latch(Fault::Stall, in.now);
        break;
      }
      if (in.stopPressed) {
        state_ = State::Stopping;
        tState_ = in.now;
        break;
      }
      if (in.crankPulse) {
        if (compressions_ < 0xFFFF) compressions_++;
      }
      if (in.mode == Mode::Ratio30_2 && compressions_ >= COMPRESSIONS_PER_CYCLE) {
        // Do not stop here: drive on to the home mark so the pad comes off the
        // chest before the pause. Stopping mid-stroke would block ventilation.
        state_ = State::Parking;
        tState_ = in.now;
      }
      break;

    case State::Parking:
      // The motor is still turning and still compressing, so the limits stay
      // armed exactly as in Running. Stall detection is replaced by the park
      // timeout, because we are waiting for one specific edge, not for rate.
      if (!in.chainOk) {
        latch(Fault::Chain, in.now);
        break;
      }
      if (persist(in.forceN > FORCE_LIMIT_N, in.now, tForce_, cForce_, FORCE_TRIP_MS)) {
        latch(Fault::OverForce, in.now);
        break;
      }
      if (persist(in.currentA > CURRENT_LIMIT_A, in.now, tCurrent_, cCurrent_,
                  CURRENT_TRIP_MS)) {
        latch(Fault::OverCurrent, in.now);
        break;
      }
      // Pulses but no home means a sensor problem; no pulses at all means the
      // crank has jammed. Report the two differently.
      if (in.msSincePulse > STALL_TIMEOUT_MS) {
        latch(Fault::Stall, in.now);
        break;
      }
      if (in.stopPressed) {
        state_ = State::Stopping;
        tState_ = in.now;
        break;
      }
      if (in.homePulse) {
        state_ = State::Pause;
        tState_ = in.now;
        pauseArmed_ = false;
        break;
      }
      if ((in.now - tState_) > PARK_TIMEOUT_MS) {
        latch(Fault::Home, in.now);
      }
      break;

    case State::Pause:
      if (!in.chainOk) {
        latch(Fault::Chain, in.now);
        break;
      }
      if (in.stopPressed) {
        state_ = State::Stopping;
        tState_ = in.now;
        break;
      }
      // The pause is counted from the moment the crank has actually stopped, so
      // the rescuer always gets the full ventilation window.
      if (in.duty == 0) {
        if (!pauseArmed_) {
          pauseArmed_ = true;
          tPause_ = in.now;
        } else if ((in.now - tPause_) >= VENT_PAUSE_MS) {
          state_ = State::Running;
          tState_ = in.now;
          compressions_ = 0;
          pauseArmed_ = false;
          tForce_ = 0;
          tCurrent_ = 0;
          cForce_ = false;
          cCurrent_ = false;
        }
      }
      break;

    case State::Stopping:
      if (!in.chainOk) {
        latch(Fault::Chain, in.now);
        break;
      }
      // The output stage ramps to zero; only then is the run over.
      if (in.duty == 0) {
        state_ = State::Idle;
        tState_ = in.now;
      }
      break;

    case State::Fault:
      // Clearing is a deliberate two-handed act: the cause must be gone and the
      // operator must hold STOP. Releasing the button aborts the acknowledgement.
      if (in.stopHeld && causeGone(in)) {
        if (!clearing_) {
          clearing_ = true;
          tClear_ = in.now;
        } else if ((in.now - tClear_) >= FAULT_CLEAR_HOLD_MS) {
          fault_ = Fault::None;
          state_ = State::Idle;
          tState_ = in.now;
          clearing_ = false;
        }
      } else {
        clearing_ = false;
      }
      break;
  }
}

const char* SafetyMachine::stateName(State s) {
  switch (s) {
    case State::Boot:     return "BOOT";
    case State::SelfTest: return "SELFTEST";
    case State::Idle:     return "READY";
    case State::Running:  return "RUN";
    case State::Parking:  return "PARK";
    case State::Pause:    return "PAUSE";
    case State::Stopping: return "STOPPING";
    case State::Fault:    return "FAULT";
  }
  return "?";
}

const char* SafetyMachine::faultName(Fault f) {
  switch (f) {
    case Fault::None:        return "none";
    case Fault::Chain:       return "chain open";
    case Fault::OverForce:   return "over force";
    case Fault::OverCurrent: return "over current";
    case Fault::Stall:       return "crank stalled";
    case Fault::LoadCell:    return "load cell";
    case Fault::Home:        return "no home mark";
  }
  return "?";
}

const char* SafetyMachine::modeName(Mode m) {
  return (m == Mode::Ratio30_2) ? "30:2" : "CONT";
}
