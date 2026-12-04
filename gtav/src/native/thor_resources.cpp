#include "thor_resources.h"
#include "paths.h"
#include <rex/cvar.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <locale>
#include <mutex>
#include <sstream>
#include <thread>

namespace gtav::native::thor_resources {
namespace {
std::mutex g_mutex;
Sample g_sample;
Policy g_policy;
Targets g_requested{}, g_effective{};
bool g_initialized = false;
uint64_t g_last_tick = 0;
uint64_t g_started_ms = 0, g_last_log_ms = 0;
std::mutex g_present_mutex;
uint64_t g_present_count = 0, g_interval_count = 0, g_interval_sum_us = 0, g_last_present_us = 0;
std::atomic<bool> g_log_busy{false};

uint64_t Now() {
  return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::steady_clock::now().time_since_epoch()).count());
}
int* Field(Targets& values, const std::string& name) {
  if (name == "gtav_fps_limit") return &values.fps;
  if (name == "gtav_native_texture_budget_mb") return &values.texture_mib;
  if (name == "gtav_native_buffer_budget_mb") return &values.buffer_mib;
  return nullptr;
}

void LogLocked(uint64_t now) {
  if (now - g_last_log_ms < 5000) return;
  const uint64_t window_ms = now - g_last_log_ms;
  g_last_log_ms = now;
  uint64_t presents = 0, intervals = 0, interval_sum = 0;
  {
    std::lock_guard lock(g_present_mutex);
    presents = g_present_count;
    intervals = g_interval_count;
    interval_sum = g_interval_sum_us;
    g_present_count = g_interval_count = g_interval_sum_us = 0;
  }
  if (g_log_busy.exchange(true)) return;  // At most one pending write, never an unbounded queue.
  const char* session = std::getenv("GTAV_SESSION_ID");
  std::string safe_session = session ? session : "";
  if (safe_session.size() > 64 || safe_session.find_first_not_of("0123456789abcdefABCDEF-") != std::string::npos)
    safe_session.clear();
  std::ostringstream row;
  row.imbue(std::locale::classic());
  row << std::fixed << std::setprecision(3) << now - g_started_ms << ',' << safe_session << ',';
  if (g_sample.observed_ms) row << now - g_sample.observed_ms;
  row << ',';
  if (g_sample.thermal_status >= 0) row << g_sample.thermal_status;
  row << ',';
  if (std::isfinite(g_sample.thermal_headroom)) row << g_sample.thermal_headroom;
  row << ',';
  if (g_sample.pss_kib > 0) row << double(g_sample.pss_kib) / 1024;
  row << ',' << window_ms << ',' << presents << ',' << (1000. * presents / window_ms) << ',';
  if (intervals) row << double(interval_sum) / intervals / 1000;
  row << ',' << (g_sample.enabled ? 1 : 0) << ',' << g_policy.level() << ','
      << g_requested.fps << ',' << g_effective.fps << ',' << g_requested.texture_mib << ','
      << g_effective.texture_mib << ',' << g_requested.buffer_mib << ',' << g_effective.buffer_mib << '\n';
  const auto path = ExeDir() / "logs" / "thor_resources.csv";
  try {
    std::thread([path, line = row.str()] {
      struct ClearBusy { ~ClearBusy() { g_log_busy = false; } } clear;
      std::error_code error;
      std::filesystem::create_directories(path.parent_path(), error);
      if (error) return;
      uintmax_t size = 0;
      if (std::filesystem::exists(path, error)) size = std::filesystem::file_size(path, error);
      if (error) return;
      if (size + line.size() > 2 * 1024 * 1024) {
        const auto previous = path.parent_path() / "thor_resources.previous.csv";
        std::filesystem::remove(previous, error);
        if (error) return;
        std::filesystem::rename(path, previous, error);
        if (error) return;
        size = 0;
      }
      std::ofstream out(path, std::ios::app | std::ios::binary);
      if (!out) return;
      if (!size)
        out << "elapsed_ms,session_id,sample_age_ms,thermal_status,thermal_headroom,process_pss_mib,"
               "presentation_window_ms,successful_presents,present_calls_per_second,mean_present_interval_ms,"
               "protection_enabled,pressure_level,requested_fps_cap,effective_fps_cap,requested_texture_mib,"
               "effective_texture_mib,requested_geometry_mib,effective_geometry_mib\n";
      out << line;
    }).detach();
  } catch (...) {
    g_log_busy = false;
  }
}
void ApplyLocked() {
  const Targets next = Effective(g_requested, g_policy.level());
  if (g_effective.fps != next.fps)
    rex::cvar::SetFlagByName("gtav_fps_limit", std::to_string(next.fps));
  if (g_effective.texture_mib != next.texture_mib)
    rex::cvar::SetFlagByName("gtav_native_texture_budget_mb", std::to_string(next.texture_mib));
  if (g_effective.buffer_mib != next.buffer_mib)
    rex::cvar::SetFlagByName("gtav_native_buffer_budget_mb", std::to_string(next.buffer_mib));
  g_effective = next;
}
}  // namespace

void CaptureRequestedSettings() {
  std::lock_guard lock(g_mutex);
  if (g_initialized) return;
  g_requested = {
    std::atoi(rex::cvar::GetFlagByName("gtav_fps_limit").c_str()),
    std::atoi(rex::cvar::GetFlagByName("gtav_native_texture_budget_mb").c_str()),
    std::atoi(rex::cvar::GetFlagByName("gtav_native_buffer_budget_mb").c_str())};
  g_effective = g_requested;
  g_started_ms = g_last_log_ms = Now();
  g_initialized = true;
}
std::string RequestedValue(const std::string& name) {
  std::lock_guard lock(g_mutex);
  if (g_initialized) if (const int* value = Field(g_requested, name)) return std::to_string(*value);
  return rex::cvar::GetFlagByName(name);
}
bool SetRequestedValue(const std::string& name, const std::string& value) {
  std::lock_guard lock(g_mutex);
  if (!rex::cvar::SetFlagByName(name, value)) return false;
  if (g_initialized) if (int* field = Field(g_requested, name)) {
    *field = std::atoi(rex::cvar::GetFlagByName(name).c_str());
    // The direct setter above changed the real flag; make sure any active pressure ceiling
    // is reapplied even when its numeric value did not change.
    if (int* actual = Field(g_effective, name)) *actual = *field;
    ApplyLocked();
  }
  return true;
}
void Tick() {
  std::lock_guard lock(g_mutex);
  const uint64_t now = Now();
  if (!g_initialized || now - g_last_tick < 1000) return;
  g_last_tick = now;
  g_policy.Update(now, g_sample);
  ApplyLocked();
  LogLocked(now);
}
void Presented() {
  const uint64_t now = uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(
      std::chrono::steady_clock::now().time_since_epoch()).count());
  std::lock_guard lock(g_present_mutex);
  ++g_present_count;
  if (g_last_present_us && now >= g_last_present_us) {
    ++g_interval_count;
    g_interval_sum_us += now - g_last_present_us;
  }
  g_last_present_us = now;
}
Status GetStatus() {
  std::lock_guard lock(g_mutex);
  const uint64_t now = Now();
  return {g_sample, g_requested, g_effective, g_policy.level(), g_initialized,
      !g_sample.observed_ms || now - g_sample.observed_ms > 15000};
}

void Report(int thermal_status, float headroom, int64_t pss_kib, bool enabled) {
  std::lock_guard lock(g_mutex);
  if ((thermal_status < 0 || thermal_status > 6) && !std::isfinite(headroom) && pss_kib <= 0) {
    g_sample.enabled = enabled;
    return;  // Failed readings never count as fresh evidence that pressure disappeared.
  }
  g_sample = {thermal_status >= 0 && thermal_status <= 6 ? thermal_status : -1,
      std::isfinite(headroom) && headroom >= 0 ? headroom : NAN,
      std::max(int64_t(0), pss_kib), Now(), enabled};
}
}  // namespace gtav::native::thor_resources

// libmain.so is loaded by Java, while this runtime is in its RTLD_LOCAL game dependency
// tree. android_main_shim.cpp resolves this explicit C ABI from that tree and forwards JNI.
extern "C" __attribute__((visibility("default"))) void gtav_thor_report_resources(
    int thermal_status, float headroom, int64_t pss_kib, int enabled) {
  gtav::native::thor_resources::Report(thermal_status, headroom, pss_kib, enabled != 0);
}
