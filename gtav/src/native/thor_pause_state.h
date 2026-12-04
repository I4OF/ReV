#pragma once
// Thor extension, GPL-3.0. Deterministic pause handshake, independent of SDL and game memory.
// The real game receives an ordinary START pulse; only observed frontend state acknowledges it.

#include <cstdint>
#include <unordered_map>

namespace gtav::native::thor_pause {

enum class Observation { kUnknown, kRunning, kPaused };
enum class Phase { kIdle, kEntering, kOpen, kLeaving };
enum class Result { kNone, kUnavailable, kEnterTimeout, kLeaveTimeout, kLostPause };

class Session {
 public:
  void Toggle(uint64_t now, Observation observation) {
    result_ = Result::kNone;
    if (phase_ == Phase::kEntering || phase_ == Phase::kLeaving) return;
    if (phase_ == Phase::kOpen) {
      if (owns_pause_ && observation != Observation::kRunning) Begin(Phase::kLeaving, now);
      else Reset();
      return;
    }
    if (observation == Observation::kUnknown) {
      result_ = Result::kUnavailable;
    } else if (observation == Observation::kPaused) {
      phase_ = Phase::kOpen;
      owns_pause_ = false;  // Preserve a pause the player already opened.
    } else {
      owns_pause_ = false;
      Begin(Phase::kEntering, now);
    }
  }

  void Update(uint64_t now, Observation observation) {
    if (phase_ == Phase::kEntering && observation == Observation::kPaused) {
      phase_ = Phase::kOpen;
      owns_pause_ = pulse_seen_;  // Do not take ownership before the guest saw our START.
    } else if (phase_ == Phase::kLeaving && observation == Observation::kRunning) {
      Reset();
    } else if ((phase_ == Phase::kEntering || phase_ == Phase::kLeaving) && now >= deadline_) {
      if (phase_ == Phase::kEntering) {
        Reset();
        result_ = Result::kEnterTimeout;
      } else {
        // Keep controls blocked and allow another close attempt. Never claim resumed.
        phase_ = Phase::kOpen;
        result_ = Result::kLeaveTimeout;
      }
    } else if (phase_ == Phase::kOpen && observation == Observation::kRunning) {
      Reset();
      result_ = Result::kLostPause;
    }
  }

  // Called when the game polls this synthetic controller. The pulse is bounded in wall time,
  // but starts only once a guest poll actually sees it. Normal input remains neutral meanwhile.
  bool StartDown(uint64_t now) {
    if (phase_ != Phase::kEntering && phase_ != Phase::kLeaving) return false;
    if (now < neutral_until_ || now >= deadline_) return false;
    if (!pulse_seen_) {
      pulse_seen_ = true;
      pulse_until_ = now + 120;
    }
    return now < pulse_until_;
  }

  Phase phase() const { return phase_; }
  bool open() const { return phase_ == Phase::kOpen; }
  bool blocks_input() const { return phase_ != Phase::kIdle; }
  bool owns_pause() const { return owns_pause_; }
  Result TakeResult() { const Result r = result_; result_ = Result::kNone; return r; }
  void Reset() { phase_ = Phase::kIdle; owns_pause_ = false; pulse_seen_ = false; }

 private:
  void Begin(Phase phase, uint64_t now) {
    phase_ = phase;
    neutral_until_ = now + 80;  // Release a physically held START before a new rising edge.
    deadline_ = now + 3000;
    pulse_seen_ = false;
  }
  Phase phase_ = Phase::kIdle;
  Result result_ = Result::kNone;
  bool owns_pause_ = false, pulse_seen_ = false;
  uint64_t neutral_until_ = 0, pulse_until_ = 0, deadline_ = 0;
};

// Each controller owns its own chord. Duplicate down events and a release/repress of only one
// component do not retrigger; both RB and B must be released to arm the next chord.
class Chords {
 public:
  static constexpr uint32_t kB = 1u << 1, kRB = 1u << 10;
  bool Button(uint32_t device, uint32_t button_bit, bool down) {
    auto& s = controllers_[device];
    const uint32_t old = s.held;
    s.held = down ? s.held | button_bit : s.held & ~button_bit;
    if (!(s.held & (kB | kRB))) s.latched = false;
    if (down && !(old & button_bit) && !s.latched && (s.held & (kB | kRB)) == (kB | kRB)) {
      s.latched = true;
      return true;
    }
    return false;
  }
  void Latch(uint32_t device) { controllers_[device].latched = true; }
  bool Held(uint32_t device, uint32_t bit) const {
    auto it = controllers_.find(device);
    return it != controllers_.end() && (it->second.held & bit);
  }
  bool Latched(uint32_t device) const {
    auto it = controllers_.find(device);
    return it != controllers_.end() && it->second.latched;
  }
  bool AnyHeld() const {
    for (const auto& [id, s] : controllers_) if (s.held) return true;
    return false;
  }
  void Remove(uint32_t device) { controllers_.erase(device); }
  void Clear() { controllers_.clear(); }
 private:
  struct State { uint32_t held = 0; bool latched = false; };
  std::unordered_map<uint32_t, State> controllers_;
};

}  // namespace gtav::native::thor_pause
