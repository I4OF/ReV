# Thor native Android implementation

This fork extends Andrewnakas `v0.5.0-android`, pinned to
[`0b0850623c7f24cefd6081a18d1df3996ee167cf`](https://github.com/andrewnakas/gtav-recomp/tree/0b0850623c7f24cefd6081a18d1df3996ee167cf).
It uses the upstream Android runtime and on-device toolchain. The APK's native host contains
application and renderer code; the user's game library and game shaders are generated from
their own files on Android. No game executable, recompiled game function body, disc content or
translated game shader is supplied by these changes.

## Pause and controller input

`thor_pause.cpp` adds a synthetic SDK input device which joins guest controller slot 0 without
displacing a physical controller. The same-controller **RB + B** chord is edge triggered;
duplicate events do not retrigger, and both chord buttons must be released before the next
chord. Different controllers' buttons cannot combine. Disconnect and focus loss clear held
button tracking. The touchscreen Menu button and Android menu shortcut use the same protocol.

The protocol is:

1. Read the existing TU27 pause acknowledgement used by upstream `pc_controls.cpp`.
2. If the game is already paused, open settings and remember that this overlay does not own
   the pause.
3. Otherwise neutralize ordinary gamepad/touch input, wait 80 ms for a release edge, and send
   an ordinary START press through the synthetic input device. Its 120 ms pulse begins when
   guest input is polled.
4. Open the overlay only after the game reports pause. The 3-second timeout leaves it closed
   and displays a failure notice.
5. Closing settings sends a fresh START pulse only when the overlay initiated the pause.
   A preexisting player pause stays open. Failure to acknowledge resume reopens the settings
   overlay and reports the failure; another close action can retry.

The acknowledgement bytes are `0x839F64F1` and `0x839F64DB`, the existing upstream observations
for `IS_PAUSE_MENU_ACTIVE` (`sub_82C835F0` → `sub_82265E60`). They are read with the project's
safe memory reader, never written. No guest thread is suspended and no game clock is altered.
The game executes its normal pause path, which is responsible for simulation, timers and
audio; the native renderer and settings interface continue running. A detected loss of pause
closes the overlay instead of continuing to claim that gameplay is paused.

The deterministic handshake and input rules have host tests. Actual pause acknowledgement,
mission timers, cutscene/audio behavior and controller mappings still require testing with
the user's TU27 game on the target device. The source does not claim those hardware tests
have happened. Upstream provenance:
[`pc_controls.cpp`](https://github.com/andrewnakas/gtav-recomp/blob/0b0850623c7f24cefd6081a18d1df3996ee167cf/gtav/src/pc_controls.cpp).

## Real ambient pedestrian and traffic controls

The existing `PLAYER_PED_ID` script-handler hook supplies a known game script context. The
fork calls native handlers through its established `Call()` implementation, which constructs
the native argument block on guest stack scratch space and restores the caller's PPC context.
Density calls run before the existing 30 ms keyboard-context throttle and are gated by the
game's `GET_FRAME_COUNT`, once per game frame that reaches this hook with a nonzero player.
There is no host-thread timer making calls into guest script handlers.

| TU27 native handler | Address | Use |
| --- | --- | --- |
| `GET_FRAME_COUNT` | `0x82C876A8` | Per-game-frame gate |
| `GET_MISSION_FLAG` | `0x82C86F70` | Preserve mission spawn policy |
| `IS_CUTSCENE_ACTIVE` | `0x82C78A68` | Preserve cutscene spawn policy |
| `SET_PED_DENSITY_MULTIPLIER_THIS_FRAME` | `0x82CE6270` | Ambient pedestrians |
| `SET_SCENARIO_PED_DENSITY_MULTIPLIER_THIS_FRAME` | `0x82CE6280` | Both scenario density arguments |
| `SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME` | `0x82D315C0` | Ambient vehicle density |
| `SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME` | `0x82D315F8` | Random traffic |
| `SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME` | `0x82D31618` | Ambient parked vehicles |

All eight addresses match the pinned upstream `tools/scripttools/fn2name.txt` registration
map; no addresses or hashes were inferred from a different GTA edition. Only this small
binding description is included here, not the raw address tables. Float parameters are
passed as IEEE-754 float32 bits using the existing native ABI. User multipliers are finite
and clamped to 0–1; an invalid nonfinite value becomes the normal 1.0 density. Documentation
of the native contracts and per-frame usage is available in the primary
[CitizenFX pedestrian native reference](https://github.com/citizenfx/natives/blob/master/PED/SetPedDensityMultiplierThisFrame.md),
[vehicle reference](https://github.com/citizenfx/natives/blob/master/VEHICLE/SetVehicleDensityMultiplierThisFrame.md),
and [CitizenFX's population-control code](https://github.com/citizenfx/fivem/blob/master/code/components/lovely-script/src/Lovely.cpp).
Those sources describe the native contract; the TU27 address provenance is the pinned
upstream map.

`gtav_thor_ped_density` and `gtav_thor_traffic_density` are live 0–1 controls. They change
future ambient spawns; they never delete existing entities. The fork skips its calls while
the mission flag or cutscene flag is active, preserving mission-authored lower density and
other spawn policies. Free-roam scripts can still override density later in the frame, and
frames without the player hook cannot receive this override. This is an ambient free-roam
feature, not a promise to remove every person or car, alter mission actors, or change model
variety. Its visible effect and mission compatibility need on-device acceptance testing.

## Requested quality profiles

The Java launcher and native menu use these same requested settings. The native definitions
are in `thor_profiles.h`. Performance is the launcher's default. FPS values are caps and
targets, not measured Thor benchmarks.

| Setting / native cvar | High visuals | Balanced | Performance |
| --- | ---: | ---: | ---: |
| 3D scale, `gtav_native_render_scale` | 1.0 | 0.75 | 0.5 |
| Nominal main 3D resolution | 1280×720 | 960×540 | 640×360 |
| Mip levels skipped, `gtav_native_texture_min_lod` | 0 | 0 | 1 |
| Anisotropy ceiling, `gtav_native_max_anisotropy` | 8 | 4 | 2 |
| Texture-cache MiB, `gtav_native_texture_budget_mb` | 512 | 384 | 256 |
| Geometry-cache MiB, `gtav_native_buffer_budget_mb` | 96 | 96 | 64 |
| Cube reflection interval, `gtav_native_cube_every` | 1 | 2 | 2 |
| FPS cap, `gtav_fps_limit` | 30 | 30 | 40 |
| Pedestrians, `gtav_thor_ped_density` | 1.0 | 0.65 | 0.35 |
| Traffic, `gtav_thor_traffic_density` | 1.0 | 0.60 | 0.35 |

Common values are `gtav_native_vsync=true`, `gtav_native_async_pipelines=true`,
`gtav_native_tile_penumbra_all=true`, `gpu_skip_rendering_lag_ms=6`,
`gtav_vehicle_30fps=true`, **`gtav_vehicle_fps=30`**, and `gtav_native_record_workers=0`.
Setting only the vehicle boolean is insufficient because upstream's vehicle-FPS cvar has a
different default. The native checkbox sets both values.

Native UI ranges are 50–100% resolution, 0–3 mip levels, 1–16 anisotropy, 128–768 MiB texture
cache, 32–192 MiB geometry cache, 1–4 reflection frames, 0–100% density, and 0.7–1.4 touch
button size. Render scale is read at backend initialization and needs a game restart;
`LoadSettings()` runs in `OnPreSetup` and again before backend target creation. The menu
captures the startup scale so a changed profile correctly reports that restart requirement.
Other listed renderer settings are live. Mip bias changes sampling detail, not necessarily
all texture allocations. Cache budgets are eviction targets, not a limit on total process
memory. Reflection interval changes cube-map refresh cadence, not all reflections.

Settings use `ExeDir()/gtav_settings.ini`; Android `ExeDir()` honors the Java-validated
`GTAV_HOME`. Android menu saves use a staged file and rename. Requested settings are saved
even while resource protection applies lower temporary effective ceilings.

### Remaining graphics limits

The implementation does not advertise global shadow removal, grass removal, ambient
occlusion disable, draw-distance/LOD changes, anti-aliasing selection, model variety, or
dynamic resolution as implemented controls. The native renderer's per-pixel sun toggle
selects an existing shadow algorithm; turning it off is not “no shadows” and can expose
upstream blocky tile artifacts. All profiles keep it enabled.

The upstream map includes `RENDER_SHADOWED_LIGHTS_WITH_NO_SHADOWS`, cascade-shadow controls
and `PROCGRASS_ENABLE_CULLSPHERE`, but names alone do not establish a verified global quality
switch. A cull-sphere API has limited indexed slots and needs safe ownership and teardown;
the available source does not provide a verified TU27 global grass-disable lifecycle.
Without the user's executable analysis and visual tests, invoking guessed parameters or
dropping arbitrary shader hashes would not justify a working global toggle.

## Resource protection and telemetry

`GameActivity.nativeReportResources(int, float, long, boolean)` reports Android thermal
status, thermal headroom, process PSS in KiB, and the user's enabled setting. The Java-loaded
`libmain.so` exports JNI and explicitly resolves `gtav_thor_report_resources` through the
`libgtav_game.so` dependency handle. This works with the runtime's `RTLD_LOCAL` loading;
it does not assume the JVM can discover JNI in an indirectly opened library. Calls before
the game dependency is ready are ignored and the next sample is used.

| Pressure level | Any qualifying observation | FPS ceiling | Texture / geometry MiB |
| --- | --- | ---: | ---: |
| 1 | Thermal status ≥2, headroom ≥0.75, or PSS ≥4200 MiB | 40 | 384 / 96 |
| 2 | Thermal status ≥3, headroom ≥1.0, or PSS ≥4500 MiB | 30 | 256 / 64 |
| 3 | Thermal status ≥4, headroom ≥1.25, or PSS ≥4700 MiB | 24 | 128 / 48 |

The highest applicable level wins. Ceilings never raise a lower requested FPS/cache target.
Pressure increases take effect promptly; recovery lowers one level after each 30 seconds
of fresh lower-pressure observations. Telemetry older than 15 seconds holds the current
ceiling and resets the recovery timer. Disabling protection restores requested values.
The policy runs on native rendering updates, changes actual live cvars, and preserves saved
preferences. It cannot guarantee total memory under 5 GB or temperature within 50–70°C.
Android thermal severity/headroom are not CPU temperatures; any separately displayed
battery temperature must retain that label. The app does not control clocks, fans or the
operating system's thermal protections.

Actual measurements are appended approximately every 5 seconds to
`ExeDir()/logs/thor_resources.csv`. At 2 MiB it rotates to
`thor_resources.previous.csv`, keeping at most two files. Only one asynchronous write can
be pending. CSV includes session nonce, monotonic elapsed time, sample age, thermal values,
PSS MiB, presentation window/count/rate, mean presentation interval, pressure, and requested
versus effective FPS/cache values. Unavailable sensor fields stay empty.

`present_calls_per_second` counts successful native swapchain presentation returns divided
by the real sampling window. `mean_present_interval_ms` is the arithmetic mean of intervals
between consecutive successful returns ending in that window. These measure host
presentation cadence, including menus; they are not GPU execution time, display scanout
latency, a measured gameplay-only rate, or a 1% low. No fabricated measurements are bundled.

## Runtime evidence and installation-source cleanup

`thor_evidence.cpp` writes `ExeDir()/thor_runtime_evidence.txt` atomically, once per process,
only with a valid `GTAV_SESSION_ID`. It requires at least 90 observations of the existing
nonzero `PLAYER_PED_ID` hook, at least 5 seconds since the first, and at least 180 successful
native presents after the first player observation. A presentation counts only while a
player observation is at most 1 second old. Loading-logo frames before a player observation
never count.

Fields are `version=1`, `session`, `meaning=player_script_and_native_present`,
`player_script_ticks`, `successful_presents`, and `observed_for_ms`. This is evidence of
engine/player-script and presentation activity. It cannot prove a correctly drawn story
scene, mission completion, stable FPS, correct audio, or a complete installation. It must
not independently authorize deleting Disc 1. The launcher's separate installation checks,
distinct-session/build checks, and the user's explicit successful-story-load confirmation
remain required. The marker itself contains no game data or screenshot.

## Cache identity

Upstream loads `ExeDir()/shader_cache/vk_pipelines.bin` and retries an empty cache if
`vkCreatePipelineCache` fails. This fork additionally bounds the file at 256 MiB and checks
the standard cache header size/version, GPU vendor/device IDs and pipeline-cache UUID
against the device actually selected by Vulkan. A native fallback from imported Turnip to
the system driver therefore cannot reuse the imported driver's opaque cache merely because
Java's selected-package record stayed unchanged.

`ShaderCaches.java` also hashes the local renderer, XenosRecomp, DXC, shader header, compiled
game receipt, selected driver identity, storage location and Android build fingerprint.
When that identity changes, it clears `ExeDir()/spirv` and `ExeDir()/shader_cache` before
launch and records the new identity only after both removals succeed. Game-shader reuse in
the native compiler otherwise tests file/variant existence, so translator/header identity
is material. This is distinct from rebuilding the user's game code, which depends on the
native ABI and codegen inputs.

## Verification performed and reproducible checks

The two deterministic test programs were compiled with a host C++ compiler using
`-std=c++17 -Wall -Wextra -Werror` and passed:

```bash
c++ -std=c++17 -Wall -Wextra -Werror tests/thor_pause_state_test.cpp -o /tmp/thor_pause_test
/tmp/thor_pause_test
c++ -std=c++17 -Wall -Wextra -Werror tests/thor_resource_policy_test.cpp -o /tmp/thor_resource_test
/tmp/thor_resource_test
```

Observed outputs:

```text
Thor pause handshake and same-controller chord tests passed
Thor resource pressure, recovery and profile tests passed
```

Coverage includes acknowledgement before overlay display, timeout paths, preexisting pause,
controller separation/release/disconnect, resource thresholds and ceilings, cooldown,
stale observations, profile structure and finite density bounds. A separate source audit
confirmed all eight density/frame/mission bindings against the pinned map.

The native Android targets are cross-built by `tools/thor/build_native.sh` with NDK r29.
`tools/thor/verify_native.py` checks ARM64 ELF dependencies/symbol closure, allowing only the
explicit generated-game imports until the user's game is compiled. The packager checks that
those imports exist in the codegen partition and records final build/signature results in
the distribution's verification transcript. See `tools/thor/README.md` for exact developer
inputs and commands. JNI forwarding symbols were verified in the built `libmain.so` and
`libgtav_fast.so`.

Host tests, successful cross-compilation and static packaging checks do not replace an
on-device install, game compilation, gameplay, pause/audio/timer, density, driver, thermal,
RAM or sustained-performance acceptance test. No such physical Thor result is claimed here.
