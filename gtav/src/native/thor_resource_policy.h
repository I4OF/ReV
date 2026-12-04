#pragma once
// Deterministic policy only: Android provides thermal severity and process PSS. No clock,
// fan, sensor, or Android thermal controls are overridden by this application.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace gtav::native::thor_resources {
struct Sample {
  int thermal_status = -1;
  float thermal_headroom = NAN;
  int64_t pss_kib = 0;
  uint64_t observed_ms = 0;
  bool enabled = true;
};

inline int Pressure(const Sample& s) {
  int result = s.thermal_status >= 4 ? 3 : s.thermal_status >= 3 ? 2 : s.thermal_status >= 2 ? 1 : 0;
  if (std::isfinite(s.thermal_headroom)) {
    if (s.thermal_headroom >= 1.25f) result = std::max(result, 3);
    else if (s.thermal_headroom >= 1.f) result = std::max(result, 2);
    else if (s.thermal_headroom >= .75f) result = std::max(result, 1);
  }
  // Leave headroom below 5 decimal GB. PSS is OS accounting, not a hard allocation limit
  // and not a measurement of all driver-private GPU memory.
  if (s.pss_kib >= int64_t(4700) * 1024) result = std::max(result, 3);
  else if (s.pss_kib >= int64_t(4500) * 1024) result = std::max(result, 2);
  else if (s.pss_kib >= int64_t(4200) * 1024) result = std::max(result, 1);
  return result;
}

class Policy {
 public:
  int Update(uint64_t now, const Sample& sample) {
    if (!sample.enabled) {
      level_ = 0;
      lower_since_ = 0;
      return level_;
    }
    // A stopped Java sampler is not evidence that pressure went away. Hold the last
    // effective ceiling until a fresh observation arrives; expose stale telemetry in UI.
    if (!sample.observed_ms || now < sample.observed_ms || now - sample.observed_ms > 15000) {
      lower_since_ = 0;
      return level_;
    }
    const int target = Pressure(sample);
    if (target >= level_) {
      level_ = target;
      lower_since_ = 0;
    } else {
      if (!lower_since_) lower_since_ = now;
      if (now - lower_since_ >= 30000) {
        --level_;
        lower_since_ = now;
      }
    }
    return level_;
  }
  int level() const { return level_; }
 private:
  int level_ = 0;
  uint64_t lower_since_ = 0;
};

struct Targets { int fps, texture_mib, buffer_mib; };
inline Targets Effective(Targets requested, int pressure) {
  if (pressure <= 0) return requested;
  const int fps_cap = pressure >= 3 ? 24 : pressure >= 2 ? 30 : 40;
  const int texture_cap = pressure >= 3 ? 128 : pressure >= 2 ? 256 : 384;
  const int buffer_cap = pressure >= 3 ? 48 : pressure >= 2 ? 64 : 96;
  if (requested.fps <= 0 || requested.fps > fps_cap) requested.fps = fps_cap;
  // Renderer accepts 0 as an uncapped buffer cache; thermal protection gives it a ceiling.
  requested.texture_mib = std::min(std::max(64, requested.texture_mib), texture_cap);
  if (requested.buffer_mib <= 0 || requested.buffer_mib > buffer_cap) requested.buffer_mib = buffer_cap;
  return requested;
}
}  // namespace gtav::native::thor_resources
