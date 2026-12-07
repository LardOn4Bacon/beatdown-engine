#pragma once

#include <algorithm>
#include <cmath>

namespace bd {

inline float ApplyDeadzone(float value, float deadzone) {
  const float magnitude = std::fabs(value);
  if (!(deadzone < 1.f) || magnitude <= deadzone) {
    return 0.f;
  }
  const float scaled = (magnitude - deadzone) / (1.f - deadzone);
  return std::copysign(scaled, value);
}

inline float CursorFactor(float held_seconds, float accel, float cap) {
  float factor = 1.f + accel * held_seconds;
  if (factor < 1.f) {
    factor = 1.f;
  }
  if (factor > cap) {
    factor = cap;
  }
  return factor;
}

// Virtual cursor in logical pixels. Axis values are already deadzoned, in
// [-1, 1]. Speed ramps with how long the stick stays deflected.
struct Cursor {
  float x = 0.f;
  float y = 0.f;
  float hold = 0.f;
  float speed = 280.f;
  float accel = 3.f;
  float cap = 4.f;
  float min_x = 0.f;
  float min_y = 0.f;
  float max_x = 0.f;
  float max_y = 0.f;

  void Integrate(float axis_x, float axis_y, float dt) {
    const float factor = CursorFactor(hold, accel, cap);
    x = std::clamp(x + axis_x * speed * factor * dt, min_x, max_x);
    y = std::clamp(y + axis_y * speed * factor * dt, min_y, max_y);
    if (axis_x == 0.f && axis_y == 0.f) {
      hold = 0.f;
    } else {
      hold += dt;
    }
  }
};

} // namespace bd
