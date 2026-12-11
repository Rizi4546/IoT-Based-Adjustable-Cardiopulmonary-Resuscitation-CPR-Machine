// Host-side test for the safety state machine and the rate loop.
// No Arduino required: safety.cpp and rate_pi.h depend only on config.h.
//
//   g++ -std=c++14 -Wall -Wextra -I include src/safety.cpp host_test/fsm_test.cpp -o fsm_test
//   ./fsm_test
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "config.h"
#include "rate_pi.h"
#include "safety.h"

static int g_failures = 0;

#define CHECK(cond)                                                     \
  do {                                                                  \
    if (!(cond)) {                                                      \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);       \
      ++g_failures;                                                     \
    }                                                                   \
  } while (0)

static Inputs healthy(uint32_t now) {
  Inputs in{};
  in.now = now;
  in.chainOk = true;
  in.loadCellOk = true;
  in.forceN = 200.0f;
  in.currentA = 10.0f;
  in.rateCpm = 100.0f;
  in.duty = 0;
  in.msSincePulse = 100;
  return in;
}

// Run the machine from boot to READY.
static void bootToReady(SafetyMachine& sm) {
  sm.begin(0);
  Inputs in = healthy(0);
  sm.step(in);                                   // Boot -> SelfTest
  in.now = 10;
  sm.step(in);
  in.now = cfg::SELFTEST_SETTLE_MS + 20;
  sm.step(in);
  CHECK(sm.state() == State::Idle);
}

static void test_boot_and_ready() {
  SafetyMachine sm;
  bootToReady(sm);
  CHECK(sm.fault() == Fault::None);
  CHECK(!sm.motorEnabled());
}

static void test_start_and_stop() {
  SafetyMachine sm;
  bootToReady(sm);

  Inputs in = healthy(1000);
  in.startPressed = true;
  sm.step(in);
  CHECK(sm.state() == State::Running);
  CHECK(sm.motorEnabled());

  in = healthy(1500);
  in.stopPressed = true;
  sm.step(in);
  CHECK(sm.state() == State::Stopping);
  CHECK(sm.motorEnabled());

  in = healthy(1600);
  in.duty = 0;                                   // output stage has reached zero
  sm.step(in);
  CHECK(sm.state() == State::Idle);
}

static void test_chain_open_latches() {
  SafetyMachine sm;
  bootToReady(sm);

  Inputs in = healthy(1000);
  in.chainOk = false;
  sm.step(in);
  CHECK(sm.state() == State::Fault);
  CHECK(sm.fault() == Fault::Chain);
  CHECK(!sm.motorEnabled());
}

static void test_over_force_needs_persistence() {
  SafetyMachine sm;
  bootToReady(sm);

  Inputs in = healthy(1000);
  in.startPressed = true;
  sm.step(in);
  CHECK(sm.state() == State::Running);

  // A single spike shorter than FORCE_TRIP_MS must not trip.
  in = healthy(1100);
  in.forceN = 700.0f;
  sm.step(in);                                   // starts the trip timer at 1100
  CHECK(sm.state() == State::Running);

  in.now = 1120;                                 // 20 ms in
  sm.step(in);
  CHECK(sm.state() == State::Running);

  // Held past the trip time, it must.
  in.now = 1100 + cfg::FORCE_TRIP_MS + 10;
  sm.step(in);
  CHECK(sm.state() == State::Fault);
  CHECK(sm.fault() == Fault::OverForce);
}

static void test_over_current_trips() {
  SafetyMachine sm;
  bootToReady(sm);
  Inputs in = healthy(1000);
  in.startPressed = true;
  sm.step(in);

  in = healthy(1100);
  in.currentA = 25.0f;
  sm.step(in);
  in.now = 1100 + cfg::CURRENT_TRIP_MS + 10;
  sm.step(in);
  CHECK(sm.state() == State::Fault);
  CHECK(sm.fault() == Fault::OverCurrent);
}

static void test_stall_timeout() {
  SafetyMachine sm;
  bootToReady(sm);
  Inputs in = healthy(1000);
  in.startPressed = true;
  sm.step(in);

  in = healthy(1000 + cfg::STALL_TIMEOUT_MS - 10);
  in.msSincePulse = cfg::STALL_TIMEOUT_MS - 10;
  sm.step(in);
  CHECK(sm.state() == State::Running);

  in.now = 1000 + cfg::STALL_TIMEOUT_MS + 10;
  in.msSincePulse = cfg::STALL_TIMEOUT_MS + 10;  // no edge since the start
  sm.step(in);
  CHECK(sm.state() == State::Fault);
  CHECK(sm.fault() == Fault::Stall);
}

static void test_load_cell_fault() {
  SafetyMachine sm;
  sm.begin(0);
  Inputs in = healthy(0);
  in.loadCellOk = false;
  sm.step(in);                                   // Boot -> SelfTest
  in.now = 10;
  sm.step(in);
  CHECK(sm.state() == State::Fault);
  CHECK(sm.fault() == Fault::LoadCell);
}

static void test_fault_clear_requires_hold() {
  SafetyMachine sm;
  bootToReady(sm);

  Inputs in = healthy(1000);
  in.chainOk = false;
  sm.step(in);
  CHECK(sm.state() == State::Fault);

  // Cause removed but STOP not held: stays latched.
  in = healthy(2000);
  in.stopHeld = false;
  sm.step(in);
  CHECK(sm.state() == State::Fault);

  // Held, but not yet for long enough.
  in.now = 2100;
  in.stopHeld = true;
  sm.step(in);
  CHECK(sm.state() == State::Fault);

  // Held long enough.
  in.now = 2100 + cfg::FAULT_CLEAR_HOLD_MS + 50;
  sm.step(in);
  CHECK(sm.state() == State::Idle);
  CHECK(sm.fault() == Fault::None);
}

static void test_clear_aborts_when_released() {
  SafetyMachine sm;
  bootToReady(sm);

  Inputs in = healthy(1000);
  in.chainOk = false;
  sm.step(in);
  CHECK(sm.state() == State::Fault);

  in = healthy(2000);
  in.stopHeld = true;
  sm.step(in);                                   // start the acknowledgement
  CHECK(sm.state() == State::Fault);

  in = healthy(2100);
  in.stopHeld = false;                           // released early
  sm.step(in);
  in.now = 4000;
  in.stopHeld = true;                            // and pressed again
  sm.step(in);
  CHECK(sm.state() == State::Fault);

  in.now = 4000 + cfg::FAULT_CLEAR_HOLD_MS + 10;
  sm.step(in);
  CHECK(sm.state() == State::Idle);
}

// One compression per revolution at 100 min^-1 is a pulse every 600 ms.
static void compress(SafetyMachine& sm, uint32_t& t, int n, Mode mode) {
  for (int i = 0; i < n; ++i) {
    t += 600;
    Inputs in = healthy(t);
    in.mode = mode;
    in.crankPulse = true;
    in.msSincePulse = 600;
    in.duty = 400;
    sm.step(in);
  }
}

static void test_30_2_parks_then_pauses() {
  SafetyMachine sm;
  bootToReady(sm);

  Inputs in = healthy(1000);
  in.mode = Mode::Ratio30_2;
  in.startPressed = true;
  sm.step(in);
  CHECK(sm.state() == State::Running);
  CHECK(sm.compressions() == 0);

  uint32_t t = 1100;
  compress(sm, t, cfg::COMPRESSIONS_PER_CYCLE - 1, Mode::Ratio30_2);
  CHECK(sm.state() == State::Running);
  CHECK(sm.compressions() == cfg::COMPRESSIONS_PER_CYCLE - 1);

  // The 30th compression ends the cycle: park, do not stop here.
  compress(sm, t, 1, Mode::Ratio30_2);
  CHECK(sm.state() == State::Parking);
  CHECK(sm.motorEnabled());       // still driving towards top dead centre
  CHECK(sm.compressions() == cfg::COMPRESSIONS_PER_CYCLE);

  // Home mark reached: drive removed so the chest can recoil.
  t += 300;
  in = healthy(t);
  in.mode = Mode::Ratio30_2;
  in.duty = 400;
  in.msSincePulse = 900;
  in.homePulse = true;
  sm.step(in);
  CHECK(sm.state() == State::Pause);
  CHECK(!sm.motorEnabled());
  CHECK(sm.pauseRemainingMs(t) == 0);  // crank still coasting, clock not started

  // Crank at rest: the full ventilation window begins now.
  t += 400;
  in.now = t;
  in.duty = 0;
  sm.step(in);
  CHECK(sm.state() == State::Pause);
  CHECK(sm.pauseRemainingMs(t) == cfg::VENT_PAUSE_MS);

  // Halfway through.
  t += 2500;
  in.now = t;
  sm.step(in);
  CHECK(sm.state() == State::Pause);
  CHECK(sm.pauseRemainingMs(t) == cfg::VENT_PAUSE_MS - 2500);

  // Window over: compressions resume with a fresh count.
  t += 2600;
  in.now = t;
  in.msSincePulse = 600;
  sm.step(in);
  CHECK(sm.state() == State::Running);
  CHECK(sm.motorEnabled());
  CHECK(sm.compressions() == 0);
  CHECK(sm.pauseRemainingMs(t) == 0);
}

static void test_park_timeout_latches() {
  SafetyMachine sm;
  bootToReady(sm);

  Inputs in = healthy(1000);
  in.mode = Mode::Ratio30_2;
  in.startPressed = true;
  sm.step(in);

  uint32_t t = 1100;
  compress(sm, t, cfg::COMPRESSIONS_PER_CYCLE, Mode::Ratio30_2);
  CHECK(sm.state() == State::Parking);

  // No home pulse: the pad may still be on the chest, so this is a fault, not
  // a pause. A missing home sensor must never look like a successful park.
  in = healthy(t + cfg::PARK_TIMEOUT_MS - 100);
  in.mode = Mode::Ratio30_2;
  in.duty = 400;
  sm.step(in);
  CHECK(sm.state() == State::Parking);

  in.now = t + cfg::PARK_TIMEOUT_MS + 100;
  sm.step(in);
  CHECK(sm.state() == State::Fault);
  CHECK(sm.fault() == Fault::Home);
  CHECK(!sm.motorEnabled());
}

static void test_jam_while_parking_reports_stall() {
  SafetyMachine sm;
  bootToReady(sm);

  Inputs in = healthy(1000);
  in.mode = Mode::Ratio30_2;
  in.startPressed = true;
  sm.step(in);

  uint32_t t = 1100;
  compress(sm, t, cfg::COMPRESSIONS_PER_CYCLE, Mode::Ratio30_2);
  CHECK(sm.state() == State::Parking);

  // The crank stops turning on the way to top dead centre. That is a stall, not
  // a missing sensor, and the two faults need to be distinguishable.
  in = healthy(t + 100);
  in.mode = Mode::Ratio30_2;
  in.duty = 400;
  in.msSincePulse = cfg::STALL_TIMEOUT_MS + 10;
  sm.step(in);
  CHECK(sm.state() == State::Fault);
  CHECK(sm.fault() == Fault::Stall);
}

static void test_continuous_ignores_the_cycle_count() {
  SafetyMachine sm;
  bootToReady(sm);

  Inputs in = healthy(1000);
  in.mode = Mode::Continuous;
  in.startPressed = true;
  sm.step(in);

  uint32_t t = 1100;
  compress(sm, t, 45, Mode::Continuous);
  CHECK(sm.state() == State::Running);
  CHECK(sm.compressions() == 45);
  CHECK(sm.motorEnabled());
}

static void test_stop_during_pause() {
  SafetyMachine sm;
  bootToReady(sm);

  Inputs in = healthy(1000);
  in.mode = Mode::Ratio30_2;
  in.startPressed = true;
  sm.step(in);

  uint32_t t = 1100;
  compress(sm, t, cfg::COMPRESSIONS_PER_CYCLE, Mode::Ratio30_2);
  t += 300;
  in = healthy(t);
  in.mode = Mode::Ratio30_2;
  in.homePulse = true;
  in.duty = 0;
  sm.step(in);
  CHECK(sm.state() == State::Pause);

  t += 1000;
  in.now = t;
  in.stopPressed = true;
  sm.step(in);
  CHECK(sm.state() == State::Stopping);

  t += 100;
  in.now = t;
  in.duty = 0;
  sm.step(in);
  CHECK(sm.state() == State::Idle);
}

// First-order plant, exact discretisation: at 100 min^-1 a revolution is 0.6 s,
// and the drill reaches a new speed with roughly a 0.4 s time constant. The
// steady gain of 4 min^-1 per duty count means 100 min^-1 needs 400 counts.
static void runPlant(float gain, float tau_s, float duty_start, float* rate,
                     float* duty, int revs) {
  RatePI pi(cfg::PI_KP, cfg::PI_KI);
  pi.reset(duty_start);

  const float dt = 0.6f;
  const float a = 1.0f - expf(-dt / tau_s);  // exact first-order step

  float r = 0.0f;
  float u = duty_start;
  for (int i = 0; i < revs; ++i) {
    r += (u * gain - r) * a;
    u = pi.update(cfg::RATE_ADULT_CPM, r, dt, cfg::DUTY_LIMIT);
  }
  *rate = r;
  *duty = u;
}

static void test_pi_converges() {
  static const float TAUS[]  = {0.2f, 0.4f, 0.8f, 1.5f};
  static const float GAINS[] = {0.25f, 0.35f, 0.50f};

  for (float tau : TAUS) {
    for (float gain : GAINS) {
      float rate = 0.0f;
      float duty = 0.0f;
      runPlant(gain, tau, cfg::DUTY_START, &rate, &duty, 150);
      CHECK(rate > 95.0f && rate < 105.0f);
      CHECK(duty > 0.0f);
      CHECK(duty < static_cast<float>(cfg::DUTY_LIMIT));
    }
  }
}

static void test_pi_never_leaves_bounds() {
  RatePI pi(cfg::PI_KP, cfg::PI_KI);
  pi.reset(0.0f);
  for (int i = 0; i < 50; ++i) {
    const float u = pi.update(200.0f, 0.0f, 1.0f, cfg::DUTY_LIMIT);
    CHECK(u >= 0.0f);
    CHECK(u <= static_cast<float>(cfg::DUTY_LIMIT));
  }
}

int main() {
  test_boot_and_ready();
  test_start_and_stop();
  test_chain_open_latches();
  test_over_force_needs_persistence();
  test_over_current_trips();
  test_stall_timeout();
  test_load_cell_fault();
  test_fault_clear_requires_hold();
  test_clear_aborts_when_released();
  test_30_2_parks_then_pauses();
  test_park_timeout_latches();
  test_jam_while_parking_reports_stall();
  test_continuous_ignores_the_cycle_count();
  test_stop_during_pause();
  test_pi_converges();
  test_pi_never_leaves_bounds();

  if (g_failures == 0) {
    std::printf("all tests passed\n");
    return EXIT_SUCCESS;
  }
  std::printf("%d check(s) failed\n", g_failures);
  return EXIT_FAILURE;
}
