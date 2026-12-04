#pragma once
// Thor quality profiles. Values are renderer/runtime settings, not measured performance claims.
#include <array>

namespace gtav::native::thor_profiles {
struct Setting { const char* name; const char* value; };
struct Profile {
  const char* name;
  std::array<Setting, 9> settings;
};
inline constexpr Setting kCommon[] = {
  {"gtav_native_vsync", "true"},
  {"gtav_native_async_pipelines", "true"},
  {"gtav_native_tile_penumbra_all", "true"},
  {"gpu_skip_rendering_lag_ms", "6"},
  {"gtav_vehicle_30fps", "true"},
  {"gtav_vehicle_fps", "30"},
  {"gtav_native_record_workers", "0"},
};
inline constexpr Profile kProfiles[] = {
  {"High visuals", {{{"gtav_native_render_scale", "1.0"}, {"gtav_native_texture_min_lod", "0"},
    {"gtav_native_max_anisotropy", "8"}, {"gtav_native_texture_budget_mb", "512"},
    {"gtav_native_buffer_budget_mb", "96"}, {"gtav_native_cube_every", "1"}, {"gtav_fps_limit", "30"},
    {"gtav_thor_ped_density", "1.0"}, {"gtav_thor_traffic_density", "1.0"}}}},
  {"Balanced", {{{"gtav_native_render_scale", "0.75"}, {"gtav_native_texture_min_lod", "0"},
    {"gtav_native_max_anisotropy", "4"}, {"gtav_native_texture_budget_mb", "384"},
    {"gtav_native_buffer_budget_mb", "96"}, {"gtav_native_cube_every", "2"}, {"gtav_fps_limit", "30"},
    {"gtav_thor_ped_density", "0.65"}, {"gtav_thor_traffic_density", "0.60"}}}},
  {"Performance", {{{"gtav_native_render_scale", "0.5"}, {"gtav_native_texture_min_lod", "1"},
    {"gtav_native_max_anisotropy", "2"}, {"gtav_native_texture_budget_mb", "256"},
    {"gtav_native_buffer_budget_mb", "64"}, {"gtav_native_cube_every", "2"}, {"gtav_fps_limit", "40"},
    {"gtav_thor_ped_density", "0.35"}, {"gtav_thor_traffic_density", "0.35"}}}},
};
inline constexpr int kDefaultProfile = 2;
}  // namespace gtav::native::thor_profiles
