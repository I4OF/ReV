#include "thor_pause.h"
#include "thor_pause_state.h"
#include "menu.h"
#include "safe_read.h"

#include <SDL3/SDL.h>
#include <rex/input/input_driver.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>
#include <rex/logging.h>

#include <atomic>
#include <chrono>
#include <cstring>
#include <mutex>

namespace gtav::native::thor_pause {
namespace {
using rex::X_RESULT;
using rex::X_STATUS;
std::mutex g_mutex;
Session g_session;
Chords g_chords;
bool g_release_gate = false;
std::atomic<bool> g_block{false};
std::atomic<Phase> g_phase{Phase::kIdle};
std::atomic<bool> g_shutdown{false};

uint64_t Now() {
  return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::steady_clock::now().time_since_epoch()).count());
}

Observation Observe() {
  if (g_shutdown.load()) return Observation::kUnknown;
  auto* kernel = rex::system::KernelState::shared();
  if (!kernel || !kernel->memory()) return Observation::kUnknown;
  const auto* base = kernel->memory()->TranslateVirtual<const uint8_t*>(0);
  uint8_t a = 0, b = 0;
  // TU27 IS_PAUSE_MENU_ACTIVE, already used by upstream pc_controls.cpp. Read-only.
  if (!SafeReadMemory(&a, base + 0x839F64F1, 1) || !SafeReadMemory(&b, base + 0x839F64DB, 1))
    return Observation::kUnknown;
  return a || b ? Observation::kPaused : Observation::kRunning;
}

void PublishLocked() {
  if (!g_chords.AnyHeld()) g_release_gate = false;
  g_phase = g_session.phase();
  g_block = g_session.blocks_input() || g_release_gate;
  menu::SetOpenFromPause(g_session.open());
  switch (g_session.TakeResult()) {
    case Result::kUnavailable:
      menu::SetNotice("Pause is not ready. Wait for the game to finish loading, then press RB + B.", 8);
      break;
    case Result::kEnterTimeout:
      menu::SetNotice("The game did not acknowledge pause. Settings stayed closed. Use the game's START button.", 10);
      REXLOG_WARN("[thor] pause request timed out; no simulation-pause claim");
      break;
    case Result::kLeaveTimeout:
      menu::SetNotice("The game did not acknowledge resume. Close settings again to retry.", 10);
      REXLOG_WARN("[thor] resume request timed out; keeping the pause overlay open");
      break;
    case Result::kLostPause:
      menu::SetNotice("The game resumed. Settings closed so gameplay remains under your control.", 7);
      break;
    default: break;
  }
}

void ToggleLocked(uint64_t now) {
  g_session.Toggle(now, Observe());
  g_release_gate = true;
  PublishLocked();
}

constexpr rex::input::DeviceId kDevice = static_cast<rex::input::DeviceId>(0x54485041);  // THPA

class PauseDriver final : public rex::input::InputDriver {
 public:
  PauseDriver() : InputDriver(nullptr, 0) { g_shutdown = false; }
  rex::X_STATUS Setup() override { return X_STATUS_SUCCESS; }
  void EnumerateDevices(std::vector<rex::input::DeviceInfo>& out) override {
    rex::input::DeviceInfo info;
    info.id = kDevice;
    info.name = "Thor pause control";
    info.synthetic = true;  // Joins guest user 0 without displacing the player's controller.
    out.push_back(info);
  }
  rex::X_RESULT GetDeviceState(rex::input::DeviceId id, rex::input::X_INPUT_STATE* out) override {
    if (id != kDevice) return X_ERROR_DEVICE_NOT_CONNECTED;
    bool down = false;
    {
      std::lock_guard lock(g_mutex);
      if (g_session.blocks_input()) g_session.Update(Now(), Observe());
      down = g_session.StartDown(Now());
      PublishLocked();
    }
    if (out) {
      std::memset(out, 0, sizeof(*out));
      // Deliberately bypass is_active(): normal pads are neutral during our handshake, while
      // this synthetic device must still deliver the requested native START edge.
      out->packet_number = packet_.fetch_add(1);
      out->gamepad.buttons = down ? rex::input::X_INPUT_GAMEPAD_START : 0;
    }
    return X_ERROR_SUCCESS;
  }
  rex::X_RESULT GetDeviceCapabilities(rex::input::DeviceId id, uint32_t,
                                      rex::input::X_INPUT_CAPABILITIES* out) override {
    if (id != kDevice) return X_ERROR_DEVICE_NOT_CONNECTED;
    if (out) {
      std::memset(out, 0, sizeof(*out));
      out->type = out->sub_type = 1;
      out->gamepad.buttons = rex::input::X_INPUT_GAMEPAD_START;
    }
    return X_ERROR_SUCCESS;
  }
  rex::X_RESULT SetDeviceVibration(rex::input::DeviceId id, rex::input::X_INPUT_VIBRATION*) override {
    return id == kDevice ? X_ERROR_SUCCESS : X_ERROR_DEVICE_NOT_CONNECTED;
  }
  rex::X_RESULT GetDeviceKeystroke(rex::input::DeviceId id, uint32_t,
                                  rex::input::X_INPUT_KEYSTROKE*) override {
    return id == kDevice ? X_ERROR_EMPTY : X_ERROR_DEVICE_NOT_CONNECTED;
  }
 private:
  std::atomic<uint32_t> packet_{0};
};
}  // namespace

std::unique_ptr<rex::input::InputDriver> CreateDriver() { return std::make_unique<PauseDriver>(); }
void Toggle() { std::lock_guard lock(g_mutex); ToggleLocked(Now()); }
void Tick() {
  std::lock_guard lock(g_mutex);
  if (g_session.blocks_input()) g_session.Update(Now(), Observe());
  PublishLocked();
}
bool BlocksGameInput() { return g_block.load(); }
const char* StatusText() {
  switch (g_phase.load()) {
    case Phase::kEntering: return "Requesting game pause...";
    case Phase::kLeaving: return "Waiting for the game to resume...";
    default: return "";
  }
}

bool GamepadButton(uint32_t device, int button, bool down) {
  if (button < 0 || button >= 32) return false;
  static_assert(SDL_GAMEPAD_BUTTON_EAST == 1 && SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER == 10);
  std::lock_guard lock(g_mutex);
  const uint32_t bit = uint32_t(1) << button;
  const bool was_down = g_chords.Held(device, bit);
  const bool was_latched = g_chords.Latched(device);
  const bool chord = g_chords.Button(device, bit, down);
  if (chord) {
    ToggleLocked(Now());
    return true;
  }
  // Repeated key-downs never close/reopen, and B in the opening chord is not also "close".
  if (button == SDL_GAMEPAD_BUTTON_EAST && down && !was_down && !was_latched && g_session.open()) {
    g_chords.Latch(device);
    ToggleLocked(Now());
    return true;
  }
  PublishLocked();
  return (button == SDL_GAMEPAD_BUTTON_EAST || button == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) && g_block.load();
}

void GamepadRemoved(uint32_t device) {
  std::lock_guard lock(g_mutex);
  g_chords.Remove(device);
  PublishLocked();
}
void ResetControllerInput() {
  std::lock_guard lock(g_mutex);
  g_chords.Clear();
  PublishLocked();
}
void Shutdown() {
  g_shutdown = true;
  std::lock_guard lock(g_mutex);
  g_session.Reset();
  g_chords.Clear();
  g_release_gate = false;
  PublishLocked();
}
}  // namespace gtav::native::thor_pause
