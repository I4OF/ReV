#pragma once
#include <algorithm>
#include <cmath>

namespace gtav::native::thor_density {
// The native multiplier ABI is float. Invalid configuration means the game's normal
// density; a valid reduction stays in the documented 0..1 interval.
inline float Multiplier(double value) {
  return std::isfinite(value) ? float(std::clamp(value, 0.0, 1.0)) : 1.0f;
}
}  // namespace gtav::native::thor_density
