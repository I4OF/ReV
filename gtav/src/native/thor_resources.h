#pragma once
#include "thor_resource_policy.h"
#include <string>

namespace gtav::native::thor_resources {
// Menu and persistence operate on requested values; live renderer cvars carry the effective
// ceilings. Temporary resource protection never overwrites the user's saved quality profile.
void CaptureRequestedSettings();
std::string RequestedValue(const std::string& name);
bool SetRequestedValue(const std::string& name, const std::string& value);
void Tick();
// Call only after a successful native swapchain presentation call.
void Presented();
struct Status {
  Sample sample;
  Targets requested{}, effective{};
  int pressure = 0;
  bool initialized = false, stale = true;
};
Status GetStatus();
}  // namespace gtav::native::thor_resources
