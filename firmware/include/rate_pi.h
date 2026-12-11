// Crank-rate PI controller.
//
// Velocity (incremental) form: the integrator only ever moves by the change
// required this cycle, so clamping the output at the duty ceiling cannot wind
// the integrator up. The loop runs once per crank revolution, using the
// measured revolution period as dt — the plant is slow, and one update per
// revolution is exactly the information available.
#pragma once

#include <cstdint>

class RatePI {
 public:
  RatePI(float kp, float ki) : kp_(kp), ki_(ki), u_(0.0f), e_prev_(0.0f), primed_(false) {}

  // Call when a run starts, with the duty that will break the mechanism away.
  void reset(float u0) {
    u_ = u0;
    primed_ = false;
  }

  // Returns the new duty command in counts, clamped to [0, u_max].
  float update(float setpoint, float measured, float dt_s, float u_max) {
    const float e = setpoint - measured;

    // First update after reset must not produce a derivative kick.
    if (!primed_) {
      e_prev_ = e;
      primed_ = true;
    }

    const float du = kp_ * (e - e_prev_) + ki_ * dt_s * e;
    e_prev_ = e;

    u_ += du;
    if (u_ > u_max) u_ = u_max;
    if (u_ < 0.0f) u_ = 0.0f;
    return u_;
  }

  float output() const { return u_; }

 private:
  float kp_;
  float ki_;
  float u_;
  float e_prev_;
  bool primed_;
};
