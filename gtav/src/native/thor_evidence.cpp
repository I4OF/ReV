#include "thor_evidence.h"
#include "paths.h"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>

namespace gtav::native::thor_evidence {
namespace {
std::mutex g_mutex;
bool g_active = false, g_written = false;
uint64_t g_presents = 0, g_ticks = 0, g_first_player = 0, g_last_player = 0;
std::string g_session;
std::filesystem::path g_path;

uint64_t Now() {
  return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::steady_clock::now().time_since_epoch()).count());
}

void MaybeWriteLocked() {
  const uint64_t now = Now();
  if (!g_active || g_written || !g_first_player || g_ticks < 90 || g_presents < 180 ||
      now - g_first_player < 5000 || now - g_last_player > 1000) return;
  g_written = true;
  const std::string text = "version=1\nsession=" + g_session + "\nmeaning=player_script_and_native_present\n" +
      "player_script_ticks=" + std::to_string(g_ticks) + "\nsuccessful_presents=" + std::to_string(g_presents) +
      "\nobserved_for_ms=" + std::to_string(now - g_first_player) + "\n";
  const auto path = g_path;
  // One tiny atomic write per process. No frame-thread filesystem stall or game-data export.
  std::thread([path, text] {
    auto stage = path;
    stage += ".tmp";
    {
      std::ofstream out(stage, std::ios::binary | std::ios::trunc);
      out << text;
      out.flush();
      if (!out) return;
    }
    std::error_code ec;
    std::filesystem::rename(stage, path, ec);
  }).detach();
}
}  // namespace

void Start() {
  const char* value = std::getenv("GTAV_SESSION_ID");
  const std::string session = value ? value : "";
  if (session.empty() || session.size() > 64 ||
      session.find_first_not_of("0123456789abcdefABCDEF-") != std::string::npos) return;
  std::lock_guard lock(g_mutex);
  g_session = session;
  g_path = ExeDir() / "thor_runtime_evidence.txt";
  g_presents = g_ticks = g_first_player = g_last_player = 0;
  g_written = false;
  g_active = true;
}

void PlayerScriptActive() {
  std::lock_guard lock(g_mutex);
  if (!g_active || g_written) return;
  g_last_player = Now();
  if (!g_first_player) {
    g_first_player = g_last_player;
    g_presents = 0;  // Loading-logo/menu frames never contribute to story-activity evidence.
  }
  ++g_ticks;
  MaybeWriteLocked();
}
void Presented() {
  std::lock_guard lock(g_mutex);
  if (!g_active || g_written) return;
  if (!g_first_player || Now() - g_last_player > 1000) return;
  ++g_presents;
  MaybeWriteLocked();
}
void Stop() { std::lock_guard lock(g_mutex); g_active = false; }
}  // namespace gtav::native::thor_evidence
